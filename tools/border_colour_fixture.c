/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The colour of WS_BORDER (tools/test_border_colour_host.py).

   BORDERS.EXE gives ten system colours a frame could take a colour of their
   own with SetSysColors, opens windows with WS_BORDER alone, with
   WS_EX_CLIENTEDGE, with both (also set in WM_NCCREATE, as the preview of
   the Appearance page does), with WS_EX_STATICEDGE, as children and as
   popups, and writes for each the size of its client area and the system
   colour of the four outermost pixels of its left side and of its bottom:

     border CASE: client=WxH window=WxH left=A,B,C,D bottom=A,B,C,D

   to C:\BORDERS.TXT, then gives the colours back. */
#include <windows.h>
#include <stdarg.h>

static HANDLE out = INVALID_HANDLE_VALUE;

static void say(const char *format, ...)
{
    char text[400];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
}
static void rest(DWORD ms)
{
    MSG m;
    DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        MsgWaitForMultipleObjects(0, 0, FALSE, until - GetTickCount(), QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
}
static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_NCCREATE && GetWindowLongA(w, GWL_ID) == 3)
    {
        SetWindowLongA(w, GWL_STYLE, GetWindowLongA(w, GWL_STYLE) | WS_BORDER);
        SetWindowLongA(w, GWL_EXSTYLE, GetWindowLongA(w, GWL_EXSTYLE) | WS_EX_CLIENTEDGE);
        return 1;
    }
    return DefWindowProcA(w, m, wp, lp);
}
static const int indices[] = {COLOR_WINDOWFRAME, COLOR_ACTIVEBORDER, COLOR_INACTIVEBORDER, COLOR_3DFACE,
                              COLOR_3DSHADOW, COLOR_3DDKSHADOW, COLOR_3DLIGHT, COLOR_3DHILIGHT, COLOR_WINDOW,
                              COLOR_APPWORKSPACE};
static const char *const names[] = {"WINDOWFRAME", "ACTIVEBORDER", "INACTIVEBORDER", "3DFACE", "3DSHADOW",
                                    "3DDKSHADOW", "3DLIGHT", "3DHILIGHT", "WINDOW", "APPWORKSPACE"};
static const char *name_of(COLORREF c)
{
    static char other[16];
    int i;
    for (i = 0; i < 10; ++i)
        if (GetSysColor(indices[i]) == c) return names[i];
    wsprintfA(other, "%06lx", (unsigned long)c);
    return other;
}

void mainCRTStartup(void)
{
    static const COLORREF mark[] = {RGB(255, 0, 0), RGB(0, 255, 0), RGB(0, 0, 255), RGB(255, 255, 0),
                                    RGB(255, 0, 255), RGB(0, 255, 255), RGB(128, 0, 0), RGB(0, 128, 0),
                                    RGB(0, 0, 128), RGB(128, 128, 0)};
    static const struct { DWORD style, ex; const char *what; } kinds[] = {
        {WS_CHILD | WS_VISIBLE | WS_BORDER, 0, "child border"},
        {WS_CHILD | WS_VISIBLE | WS_BORDER, WS_EX_CLIENTEDGE, "child border clientedge"},
        {WS_CHILD | WS_VISIBLE, 0, "child border clientedge in WM_NCCREATE"},
        {WS_CHILD | WS_VISIBLE, WS_EX_CLIENTEDGE, "child clientedge"},
        {WS_CHILD | WS_VISIBLE | WS_BORDER, WS_EX_STATICEDGE, "child border staticedge"},
        {WS_POPUP | WS_VISIBLE | WS_BORDER, 0, "popup border"},
        {WS_POPUP | WS_VISIBLE | WS_BORDER, WS_EX_CLIENTEDGE, "popup border clientedge"}};
    COLORREF saved[10];
    WNDCLASSA k = {0};
    HWND host, made[7];
    int i, n;
    HINSTANCE instance = GetModuleHandleA(0);
    out = CreateFileA("C:\\BORDERS.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    k.lpfnWndProc = procedure;
    k.hInstance = instance;
    k.hbrBackground = (HBRUSH)(COLOR_APPWORKSPACE + 1);
    k.lpszClassName = "Borders";
    RegisterClassA(&k);
    for (i = 0; i < 10; ++i) saved[i] = GetSysColor(indices[i]);
    SetSysColors(10, indices, mark);
    rest(800);
    host = CreateWindowA("Borders", "Border host", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 10, 10, 600, 300, 0, 0,
                         instance, 0);
    for (n = 0; n < 7; ++n)
    {
        int child = (kinds[n].style & WS_CHILD) != 0;
        made[n] = CreateWindowExA(kinds[n].ex, "Borders", "", kinds[n].style, child ? 10 + n * 80 : 20 + n * 80,
                                  child ? 20 : 340, 60, 60, child ? host : 0, (HMENU)(INT_PTR)(child ? n + 1 : 0),
                                  instance, 0);
    }
    SetForegroundWindow(host);
    rest(1200);
    for (n = 0; n < 7; ++n)
    {
        RECT r, c;
        HDC screen = GetDC(0);
        char line[300];
        int y, x;
        GetWindowRect(made[n], &r);
        GetClientRect(made[n], &c);
        y = (r.top + r.bottom) / 2;
        x = (r.left + r.right) / 2;
        wsprintfA(line, "border %s: client=%ldx%ld window=%ldx%ld left=", kinds[n].what, c.right, c.bottom,
                  r.right - r.left, r.bottom - r.top);
        for (i = 0; i < 4; ++i)
        {
            lstrcatA(line, name_of(GetPixel(screen, r.left + i, y)));
            lstrcatA(line, i < 3 ? "," : " bottom=");
        }
        for (i = 0; i < 4; ++i)
        {
            lstrcatA(line, name_of(GetPixel(screen, x, r.bottom - 1 - i)));
            if (i < 3) lstrcatA(line, ",");
        }
        ReleaseDC(0, screen);
        say("%s", line);
    }
    for (n = 0; n < 7; ++n) DestroyWindow(made[n]);
    DestroyWindow(host);
    SetSysColors(10, indices, saved);
    rest(500);
    say("done");
    CloseHandle(out);
    ExitProcess(0);
}
