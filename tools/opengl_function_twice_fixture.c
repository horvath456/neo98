/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Guest side of tools/test_opengl_function_twice_host.py.

   A game that changes its resolution makes a new context and asks
   wglGetProcAddress for its functions again. The addresses are the old ones,
   and they have to work on, the first call after that included. */
#include <windows.h>
#include <GL/gl.h>
int _fltused = 1;
void *memset(void *at, int value, size_t bytes)
{
    volatile char *p = at;
    while (bytes--) *p++ = (char)value;
    return at;
}
typedef void (APIENTRY *SelectTexture)(GLenum);
static HANDLE file;
static char line[256];
static void end(void)
{
    DWORD done;
    lstrcatA(line, "\r\n");
    WriteFile(file, line, lstrlenA(line), &done, 0);
}
void mainCRTStartup(void)
{
    WNDCLASSA c;
    PIXELFORMATDESCRIPTOR p;
    HWND window;
    HDC dc;
    int round, i;
    GLint unit;
    file = CreateFileA("C:\\GLTWICE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    ZeroMemory(&c, sizeof c);
    c.style = CS_OWNDC;
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.lpszClassName = "GLTWICE";
    RegisterClassA(&c);
    window = CreateWindowExA(0, "GLTWICE", "GLTWICE", WS_POPUP | WS_VISIBLE, 0, 0, 200, 200, 0, 0, c.hInstance, 0);
    dc = GetDC(window);
    ZeroMemory(&p, sizeof p);
    p.nSize = sizeof p;
    p.nVersion = 1;
    p.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    p.cColorBits = 16;
    p.cDepthBits = 16;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &p), &p);
    for (round = 0; round < 3; ++round)
    {
        HGLRC gl = wglCreateContext(dc);
        SelectTexture active;
        wglMakeCurrent(dc, gl);
        active = (SelectTexture)wglGetProcAddress("glActiveTextureARB");
        wsprintfA(line, "round %d %d", round, active != 0);
        /* The second call of a round takes the short way of the first. */
        for (i = 0; active && i < 4; ++i)
        {
            char text[16];
            active(0x84c0 + (i + 1) % 2);
            unit = -1;
            glGetIntegerv(0x84e0, &unit);
            wsprintfA(text, " %x", unit);
            lstrcatA(line, text);
        }
        end();
        wglMakeCurrent(0, 0);
        wglDeleteContext(gl);
    }
    lstrcpyA(line, "end");
    end();
    CloseHandle(file);
    ExitProcess(0);
}
