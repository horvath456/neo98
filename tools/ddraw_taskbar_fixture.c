/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The taskbar's buttons around a full-screen DirectDraw window
 * (tools/test_ddraw_taskbar_host.py).
 *
 * DxDiag's DirectDraw test in full-screen mode: a captioned main window, and
 * a window of the test without a style and without a size, owned by the
 * main window. DirectDraw takes it for the exclusive full-screen level,
 * switches to 640 x 480, the test draws, restores the mode, leaves the
 * level and destroys the window. Windows 98 has no button for the test
 * window afterwards; the program writes the number of the taskbar's
 * buttons and the test window's styles at each step:
 *
 *   start=buttons                 with the main window
 *   created=buttons,style,exstyle the test window made
 *   exclusive=buttons,style,exstyle,visible,left,top,right,bottom
 *                                 after SetCooperativeLevel and SetDisplayMode
 *   restored=buttons,style,exstyle,visible
 *                                 after RestoreDisplayMode and the normal level
 *   destroyed=buttons             after DestroyWindow
 *   hidden=buttons,visible        a second test window, hidden while it still
 *                                 covers the screen at 640 x 480, as DxDiag's
 *                                 window goes; then the mode is restored
 *   gone=buttons                  after its DestroyWindow
 *   area=left,top,right,bottom    the desktop's work area at the end
 *
 * Every line goes into C:\DDTASK\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 * C:\DDTASK\DONE.TXT marks the end.
 */
#include <windows.h>
#include <ddraw.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

#define TCM_GETITEMCOUNT 0x1304

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[300];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static HWND found;
static BOOL CALLBACK child(HWND h, LPARAM lp)
{
    char name[64];
    GetClassNameA(h, name, sizeof name);
    if (!lstrcmpiA(name, (const char *)lp))
    {
        found = h;
        return FALSE;
    }
    return TRUE;
}
static HWND descendant(HWND parent, const char *klass)
{
    found = 0;
    EnumChildWindows(parent, child, (LPARAM)klass);
    return found;
}

static void pump(DWORD milliseconds)
{
    MSG m;
    const DWORD end = GetTickCount() + milliseconds;
    while ((int)(GetTickCount() - end) < 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        MsgWaitForMultipleObjects(0, 0, FALSE, 20, QS_ALLINPUT);
    }
}

static HWND tabs;
static int buttons(void)
{
    return tabs ? (int)SendMessageA(tabs, TCM_GETITEMCOUNT, 0, 0) : -1;
}

static LRESULT CALLBACK procedure(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return DefWindowProcA(h, m, w, l);
}

void mainCRTStartup(void)
{
    char text[200];
    WNDCLASSA c;
    HWND main, test;
    LPDIRECTDRAW draw = 0;
    HRESULT result = E_FAIL;
    RECT r, area;
    CreateDirectoryA("C:\\DDTASK", 0);
    out = CreateFileA("C:\\DDTASK\\RESULT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    tabs = descendant(FindWindowA("Shell_TrayWnd", 0), "SysTabControl32");

    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    c.lpszClassName = "DDTaskMain";
    RegisterClassA(&c);
    c.lpszClassName = "DDTaskTest";
    c.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassA(&c);
    main = CreateWindowExA(0, "DDTaskMain", "DirectDraw Taskbar", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 400,
                           300, 0, 0, c.hInstance, 0);
    pump(1500);
    wsprintfA(text, "start=%d", buttons());
    line(text);

    test = CreateWindowExA(0, "DDTaskTest", "", 0, 0, 0, 0, 0, main, 0, c.hInstance, 0);
    pump(800);
    wsprintfA(text, "created=%d,%08lx,%08lx", buttons(), GetWindowLongA(test, GWL_STYLE),
              GetWindowLongA(test, GWL_EXSTYLE));
    line(text);

    if (SUCCEEDED(DirectDrawCreate(0, &draw, 0)))
    {
        result = IDirectDraw_SetCooperativeLevel(draw, test, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
        if (SUCCEEDED(result))
            result = IDirectDraw_SetDisplayMode(draw, 640, 480, 16);
    }
    pump(2000);
    GetWindowRect(test, &r);
    wsprintfA(text, "exclusive=%d,%08lx,%08lx,%d,%d,%d,%d,%d,%08lx", buttons(), GetWindowLongA(test, GWL_STYLE),
              GetWindowLongA(test, GWL_EXSTYLE), IsWindowVisible(test) ? 1 : 0, r.left, r.top, r.right, r.bottom,
              (unsigned long)result);
    line(text);

    if (draw)
    {
        IDirectDraw_RestoreDisplayMode(draw);
        IDirectDraw_SetCooperativeLevel(draw, test, DDSCL_NORMAL);
        IDirectDraw_Release(draw);
    }
    pump(1500);
    wsprintfA(text, "restored=%d,%08lx,%08lx,%d", buttons(), GetWindowLongA(test, GWL_STYLE),
              GetWindowLongA(test, GWL_EXSTYLE), IsWindowVisible(test) ? 1 : 0);
    line(text);

    DestroyWindow(test);
    pump(2000);
    wsprintfA(text, "destroyed=%d", buttons());
    line(text);

    test = CreateWindowExA(0, "DDTaskTest", "", 0, 0, 0, 0, 0, main, 0, c.hInstance, 0);
    draw = 0;
    if (SUCCEEDED(DirectDrawCreate(0, &draw, 0)) &&
        SUCCEEDED(IDirectDraw_SetCooperativeLevel(draw, test, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN)))
        IDirectDraw_SetDisplayMode(draw, 640, 480, 16);
    pump(1500);
    ShowWindow(test, SW_HIDE);
    pump(1000);
    wsprintfA(text, "hidden=%d,%d", buttons(), IsWindowVisible(test) ? 1 : 0);
    line(text);
    if (draw)
    {
        IDirectDraw_RestoreDisplayMode(draw);
        IDirectDraw_SetCooperativeLevel(draw, test, DDSCL_NORMAL);
        IDirectDraw_Release(draw);
    }
    DestroyWindow(test);
    pump(2000);
    wsprintfA(text, "gone=%d", buttons());
    line(text);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &area, 0);
    wsprintfA(text, "area=%d,%d,%d,%d", area.left, area.top, area.right, area.bottom);
    line(text);

    line("MEASURE_DONE");
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    DestroyWindow(main);
    CloseHandle(CreateFileA("C:\\DDTASK\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    ExitProcess(0);
}
