/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Guest side of tools/test_opengl_window_mode_host.py.

   The demo of Descent 3 makes a popup window of the size of the desktop, sets
   another mode with ChangeDisplaySettings, never sizes the window itself, and
   draws with glViewport(0, 0, width, height) of the mode. This program does
   the same with a smaller mode, the desktop's again and a larger one: each
   quarter of the mode gets a colour, and a pixel near each corner is read from
   the screen, from the top left one row by row. Then the same with a window
   smaller than the screen, which keeps its own bottom. */
#include <windows.h>
#include <GL/gl.h>
int _fltused = 1;
void *memset(void *at, int value, size_t bytes)
{
    volatile char *p = at;
    while (bytes--) *p++ = (char)value;
    return at;
}
static HANDLE file;
static char line[256];
static void end(void)
{
    DWORD done;
    lstrcatA(line, "\r\n");
    WriteFile(file, line, lstrlenA(line), &done, 0);
}
static void pump(void)
{
    MSG m;
    while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
}
static void quarters(HDC dc, HGLRC gl, int width, int height)
{
    static const float colours[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 0}};
    int i, frame;
    /* The size of the buffers may follow the window at a swap only. */
    for (frame = 0; frame < 3; ++frame)
    {
        glViewport(0, 0, width, height);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        for (i = 0; i < 4; ++i)
        {
            /* The first two are the upper ones. */
            glScissor(i % 2 * width / 2, i < 2 ? height / 2 : 0, width / 2, height / 2);
            glClearColor(colours[i][0], colours[i][1], colours[i][2], 0);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        SwapBuffers(dc);
        pump();
        Sleep(50);
    }
    /* A picture that covers the screen in 32 bits is shown from the memory of
       the GPU. GetPixel finds it once the context is selected anew. */
    wglMakeCurrent(0, 0);
    wglMakeCurrent(dc, gl);
}
static void look(const char *name, HWND window, int width, int height)
{
    HDC screen = GetDC(0);
    RECT r;
    char text[40];
    int i;
    /* Windows leaves the window as it was when the screen gets smaller, and
       gives it the size of the screen when that gets larger. */
    GetWindowRect(window, &r);
    wsprintfA(line, "%s %ld %ld %ld %ld on %d %d", name, r.left, r.top, r.right, r.bottom, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    for (i = 0; i < 4; ++i)
    {
        wsprintfA(text, " %06lx", GetPixel(screen, i % 2 ? width - 40 : 40, i < 2 ? 40 : height - 40));
        lstrcatA(line, text);
    }
    ReleaseDC(0, screen);
    end();
}
static HGLRC context(HDC dc)
{
    PIXELFORMATDESCRIPTOR p;
    HGLRC gl;
    ZeroMemory(&p, sizeof p);
    p.nSize = sizeof p;
    p.nVersion = 1;
    p.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    p.cColorBits = 16;
    p.cDepthBits = 16;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &p), &p);
    gl = wglCreateContext(dc);
    wglMakeCurrent(dc, gl);
    return gl;
}
void mainCRTStartup(void)
{
    WNDCLASSA c;
    DEVMODEA mode;
    HWND window, small;
    HDC dc;
    HGLRC gl;
    int width = GetSystemMetrics(SM_CXSCREEN), height = GetSystemMetrics(SM_CYSCREEN);
    file = CreateFileA("C:\\GLMODE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    ZeroMemory(&c, sizeof c);
    c.style = CS_OWNDC;
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.lpszClassName = "GLMODE";
    RegisterClassA(&c);
    window = CreateWindowExA(0, "GLMODE", "GLMODE", WS_POPUP | WS_VISIBLE, 0, 0, width, height, 0, 0, c.hInstance, 0);
    pump();
    ZeroMemory(&mode, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 640;
    mode.dmPelsHeight = 480;
    mode.dmBitsPerPel = DEPTH;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    wsprintfA(line, "change %ld", ChangeDisplaySettingsA(&mode, 0));
    end();
    pump();
    dc = GetDC(window);
    gl = context(dc);
    quarters(dc, gl, 640, 480);
    look("mode", window, 640, 480);
    ChangeDisplaySettingsA(0, 0);
    pump();
    quarters(dc, gl, width, height);
    look("desktop", window, width, height);
    mode.dmPelsWidth = 1024;
    mode.dmPelsHeight = 768;
    ChangeDisplaySettingsA(&mode, 0);
    pump();
    quarters(dc, gl, 1024, 768);
    look("large", window, 1024, 768);
    ChangeDisplaySettingsA(0, 0);
    pump();
    wglMakeCurrent(0, 0);
    wglDeleteContext(gl);
    small = CreateWindowExA(0, "GLMODE", "GLMODE", WS_POPUP | WS_VISIBLE, 0, 0, 400, 300, 0, 0, c.hInstance, 0);
    pump();
    dc = GetDC(small);
    gl = context(dc);
    quarters(dc, gl, 400, 300);
    look("small", small, 400, 300);
    wglMakeCurrent(0, 0);
    wglDeleteContext(gl);
    lstrcpyA(line, "end");
    end();
    CloseHandle(file);
    ExitProcess(0);
}
