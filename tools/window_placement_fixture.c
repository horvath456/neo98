/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * GetWindowPlacement and SetWindowPlacement (tools/test_window_placement_host.py).
 *
 * Programs keep the place of their window in the registry and hand it back at
 * the next start, flags and all. Every line goes into C:\PLACE.TXT.
 */
#include <windows.h>

static HANDLE out;
static HWND window;
static int sized;

static void put(const char *format, ...)
{
    char line[256];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(line, format, list);
    va_end(list);
    WriteFile(out, line, lstrlenA(line), &n, 0);
    WriteFile(out, "\r\n", 2, &n, 0);
}
static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_SIZE && hwnd == window) ++sized;
    return DefWindowProcA(hwnd, message, w, l);
}
static void show(const char *what)
{
    WINDOWPLACEMENT p;
    RECT r;
    p.length = sizeof p;
    GetWindowPlacement(window, &p);
    GetWindowRect(window, &r);
    put("%s: flags=%d show=%d normal=%d,%d,%d,%d visible=%d iconic=%d zoomed=%d sized=%d", what, p.flags, p.showCmd,
        p.rcNormalPosition.left, p.rcNormalPosition.top, p.rcNormalPosition.right, p.rcNormalPosition.bottom,
        IsWindowVisible(window) != 0, IsIconic(window) != 0, IsZoomed(window) != 0, sized != 0);
    if (!IsIconic(window) && !IsZoomed(window) &&
        (r.left != p.rcNormalPosition.left || r.top != p.rcNormalPosition.top || r.right != p.rcNormalPosition.right ||
         r.bottom != p.rcNormalPosition.bottom))
        put(" but at %d,%d,%d,%d", r.left, r.top, r.right, r.bottom);
    sized = 0;
}
static int place(UINT flags, UINT command, int left, int top, int right, int bottom)
{
    WINDOWPLACEMENT p = {sizeof p, flags, command, {-1, -1}, {-1, -1}, {left, top, right, bottom}};
    return SetWindowPlacement(window, &p);
}
static HWND create(DWORD style, DWORD extended)
{
    window = CreateWindowExA(extended, "Placement", "Placement", style, 20, 30, 300, 200, 0, 0, GetModuleHandleA(0), 0);
    sized = 0;
    return window;
}
void mainCRTStartup(void)
{
    WNDCLASSA type = {0};
    out = CreateFileA("C:\\PLACE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    type.lpfnWndProc = procedure;
    type.hInstance = GetModuleHandleA(0);
    type.lpszClassName = "Placement";
    type.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassA(&type);

    /* the first show of a window, as Outlook Express does it */
    create(WS_OVERLAPPEDWINDOW, 0);
    show("created");
    put("answer=%d", place(WPF_RESTORETOMAXIMIZED, SW_SHOWMAXIMIZED, 50, 60, 450, 360));
    show("maximized");
    ShowWindow(window, SW_MINIMIZE);
    show("minimized");
    ShowWindow(window, SW_RESTORE);
    show("restored");
    ShowWindow(window, SW_SHOWNORMAL);
    show("normal");

    put("answer=%d", place(WPF_RESTORETOMAXIMIZED, SW_SHOWNORMAL, 70, 80, 370, 280));
    show("moved");
    put("answer=%d", place(WPF_RESTORETOMAXIMIZED, SW_SHOWMINIMIZED, 70, 80, 370, 280));
    show("icon of a maximized window");
    ShowWindow(window, SW_RESTORE);
    show("restored");
    put("answer=%d", place(0, SW_SHOWMINIMIZED, 90, 100, 390, 300));
    show("icon of a normal window");
    ShowWindow(window, SW_RESTORE);
    show("restored");

    /* a place from a larger screen */
    put("answer=%d", place(0, SW_SHOWNORMAL, 1000, 700, 1300, 900));
    show("beyond right and bottom");
    place(0, SW_SHOWNORMAL, -400, -300, -100, -100);
    show("beyond left and top");
    place(0, SW_SHOWNORMAL, 700, 500, 1000, 700);
    show("partly outside");
    place(WPF_SETMINPOSITION, SW_SHOWNORMAL, 10, 1000, 310, 1200);
    show("below");
    put("answer=%d", place(0, 77, 40, 50, 340, 250));
    show("unknown command");
    put("answer=%d", place(0, SW_HIDE, 40, 50, 340, 250));
    show("hidden");
    DestroyWindow(window);

    create(WS_OVERLAPPEDWINDOW, WS_EX_TOOLWINDOW);
    place(0, SW_SHOWNORMAL, 1000, 700, 1300, 900);
    show("tool window beyond");
    DestroyWindow(window);
    put("no window=%d", place(0, SW_SHOWNORMAL, 0, 0, 100, 100));
    put("done");
    CloseHandle(out);
    ExitProcess(0);
}
