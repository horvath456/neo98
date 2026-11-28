/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The frame work USER does without WM_PAINT (tools/test_frame_direct_host.py).
 *
 * sync.cross: a window of a second thread, half covered by a popup of the
 * first thread, which moves the popup away with SetWindowPos. The window
 * writes the messages it gets of WM_SYNCPAINT (88h), WM_NCPAINT (85h,
 * ":1" for the whole frame, ":r" for a region), WM_ERASEBKGND (14h) and
 * WM_PAINT (0Fh), in their order. sync.same: the same with a popup of the
 * window's own thread, moved by that thread.
 *
 * caption: a window that paints a red bar into its caption after
 * DefWindowProc (WM_NCPAINT, WM_NCACTIVATE). A thread of the program presses
 * the close button with mouse_event, moves off it and lets go; the program
 * writes the WM_NCPAINT the window got from the press to the end, whether
 * the bar is still red and the hit code of the press. menu: the same
 * window's menu bar is clicked and the menu closed with Esc twice; the
 * WM_NCPAINT, the bar, and how often the menu loop began.
 *
 * Lines "name=value" go into C:\FRMDIR.TXT and to COM1, the last on COM1
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void put(const char *name, const char *value)
{
    char text[400];
    DWORD n;
    wsprintfA(text, "%s=%s\r\n", name, value);
    WriteFile(out, text, lstrlenA(text), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, lstrlenA(text), &n, 0);
}
static void pump(int milliseconds)
{
    MSG m;
    DWORD end = GetTickCount() + milliseconds;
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

/* ------------------------------------------------------- WM_SYNCPAINT */
static char trail[400];
static int tracing;
static HWND watched, own_popup;
static LRESULT CALLBACK watched_procedure(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (tracing && h == watched && (m == 0x88 || m == WM_NCPAINT || m == WM_ERASEBKGND || m == WM_PAINT) &&
        lstrlenA(trail) < (int)sizeof trail - 8)
    {
        char piece[8];
        wsprintfA(piece, "%s%02x%s", trail[0] ? "," : "", m, m == WM_NCPAINT ? (wp == 1 ? ":1" : ":r") : "");
        lstrcatA(trail, piece);
    }
    if (m == WM_USER + 1)
    {
        /* The window's own thread lays its popup over it. */
        own_popup = CreateWindowExA(WS_EX_TOPMOST, "FrameDirect", "", WS_POPUP | WS_BORDER | WS_VISIBLE, 60, 30, 200, 80,
                                    0, 0, GetModuleHandleA(0), 0);
        return 0;
    }
    if (m == WM_USER + 2)
    {
        SetWindowPos(own_popup, 0, 500, 380, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    if (m == WM_PAINT)
    {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h, m, wp, lp);
}
static DWORD WINAPI watched_thread(LPVOID ready)
{
    MSG m;
    watched = CreateWindowExA(WS_EX_TOPMOST, "FrameWatched", "Watched", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200, 0, 0,
                              GetModuleHandleA(0), 0);
    UpdateWindow(watched);
    SetEvent((HANDLE)ready);
    while (GetMessageA(&m, 0, 0, 0) > 0)
        DispatchMessageA(&m);
    return 0;
}

/* -------------------------------------------- caption button, menu bar */
static HWND framed;
static int ncpaints, nc_down, menu_loops;
static LRESULT CALLBACK framed_procedure(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    LRESULT result;
    if (m == WM_NCLBUTTONDOWN)
        nc_down = (int)wp;
    if (m == WM_ENTERMENULOOP)
        ++menu_loops;
    if (m == WM_SYSCOMMAND && (wp & 0xfff0) == SC_CLOSE)
        return 0; /* the close button must not close the window */
    result = DefWindowProcA(h, m, wp, lp);
    if (h == framed && (m == WM_NCPAINT || m == WM_NCACTIVATE))
    {
        /* A red bar in the caption, left of the buttons. */
        HDC dc = GetWindowDC(h);
        RECT r;
        HBRUSH red = CreateSolidBrush(RGB(255, 0, 0));
        int frame = GetSystemMetrics(SM_CXFRAME);
        if (m == WM_NCPAINT)
            ++ncpaints;
        r.left = frame + 30, r.top = GetSystemMetrics(SM_CYFRAME) + 3, r.right = frame + 90;
        r.bottom = r.top + GetSystemMetrics(SM_CYCAPTION) - 7;
        FillRect(dc, &r, red);
        DeleteObject(red);
        ReleaseDC(h, dc);
    }
    return result;
}
static int red_bar(void)
{
    RECT r;
    HDC screen = GetDC(0);
    COLORREF c;
    GetWindowRect(framed, &r);
    c = GetPixel(screen, r.left + GetSystemMetrics(SM_CXFRAME) + 60,
                 r.top + GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CYCAPTION) / 2);
    ReleaseDC(0, screen);
    return c == RGB(255, 0, 0);
}
static void move_to(int x, int y)
{
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, x * 65535 / (GetSystemMetrics(SM_CXSCREEN) - 1),
                y * 65535 / (GetSystemMetrics(SM_CYSCREEN) - 1), 0, 0);
}
static int input_step;
static DWORD WINAPI input_thread(LPVOID unused)
{
    RECT r, item;
    (void)unused;
    GetWindowRect(framed, &r);
    /* The close button: the last of the caption, a button wide. */
    {
        int x = r.right - GetSystemMetrics(SM_CXFRAME) - 2 - GetSystemMetrics(SM_CXSIZE) / 2;
        int y = r.top + GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CYCAPTION) / 2;
        move_to(x, y);
        Sleep(300);
        mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
        Sleep(600);
        move_to(x - 120, y + 60);
        Sleep(600);
        mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
        Sleep(800);
    }
    input_step = 1;
    while (input_step != 2)
        Sleep(50);
    GetMenuItemRect(framed, GetMenu(framed), 0, &item);
    move_to((item.left + item.right) / 2, (item.top + item.bottom) / 2);
    Sleep(300);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(100);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    Sleep(800);
    keybd_event(VK_ESCAPE, 0, 0, 0);
    keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
    Sleep(500);
    keybd_event(VK_ESCAPE, 0, 0, 0);
    keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
    Sleep(800);
    move_to(GetSystemMetrics(SM_CXSCREEN) - 1, GetSystemMetrics(SM_CYSCREEN) - 1);
    input_step = 3;
    return 0;
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HANDLE ready;
    DWORD n;
    HWND popup;
    HMENU bar, file;
    char text[64];
    out = CreateFileA("C:\\FRMDIR.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    SetCursorPos(639, 479);
    memset(&c, 0, sizeof c);
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpfnWndProc = DefWindowProcA;
    c.lpszClassName = "FrameDirect";
    RegisterClassA(&c);
    c.lpfnWndProc = watched_procedure;
    c.lpszClassName = "FrameWatched";
    RegisterClassA(&c);
    c.lpfnWndProc = framed_procedure;
    c.lpszClassName = "FrameRed";
    RegisterClassA(&c);

    /* WM_SYNCPAINT across threads. */
    ready = CreateEventA(0, TRUE, FALSE, 0);
    CloseHandle(CreateThread(0, 0, watched_thread, ready, 0, &n));
    WaitForSingleObject(ready, 10000);
    SetForegroundWindow(watched);
    pump(1500);
    popup = CreateWindowExA(WS_EX_TOPMOST, "FrameDirect", "", WS_POPUP | WS_BORDER | WS_VISIBLE, 60, 30, 200, 80, 0, 0,
                            c.hInstance, 0);
    pump(1000);
    trail[0] = 0;
    tracing = 1;
    SetWindowPos(popup, 0, 500, 380, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    pump(1500);
    tracing = 0;
    put("sync.cross", trail);
    DestroyWindow(popup);
    pump(500);
    /* The same with a popup of the window's own thread. */
    SendMessageA(watched, WM_USER + 1, 0, 0);
    pump(1000);
    trail[0] = 0;
    tracing = 1;
    SendMessageA(watched, WM_USER + 2, 0, 0);
    pump(1500);
    tracing = 0;
    put("sync.same", trail);
    PostMessageA(watched, WM_CLOSE, 0, 0);
    pump(500);

    /* The caption button and the menu bar of a window that paints over its
       caption. */
    bar = CreateMenu();
    file = CreatePopupMenu();
    AppendMenuA(file, MF_STRING, 100, "Item");
    AppendMenuA(bar, MF_POPUP, (UINT_PTR)file, "File");
    framed = CreateWindowExA(WS_EX_TOPMOST, "FrameRed", "Framed", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200, 0, bar,
                             c.hInstance, 0);
    SetForegroundWindow(framed);
    pump(1500);
    wsprintfA(text, "%d", red_bar());
    put("caption.before", text);
    ncpaints = 0;
    CloseHandle(CreateThread(0, 0, input_thread, 0, 0, &n));
    while (input_step != 1)
        pump(50);
    pump(300);
    wsprintfA(text, "%d,%d,%d,hit=%d", ncpaints, red_bar(), IsWindow(framed), nc_down);
    put("caption.after", text);
    ncpaints = 0;
    input_step = 2;
    while (input_step != 3)
        pump(50);
    pump(500);
    wsprintfA(text, "%d,%d,loops=%d", ncpaints, red_bar(), menu_loops);
    put("menu.after", text);
    put("done", "1");
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    DestroyWindow(framed);
    CloseHandle(out);
    ExitProcess(0);
}
