/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * How deep window procedures may stand in each other
 * (tools/test_callback_depth_host.py).
 *
 * Fourteen windows, each the child of the one before. A window sizes its
 * child at every WM_SIZE, one time with SetWindowPos, one time with
 * DeferWindowPos, and both WM_WINDOWPOSCHANGED and WM_SIZE of all of them
 * stand in each other then: the panes of nested splitters do that. Then a
 * window sends itself a message a hundred times from within, by each of the
 * ways a program has, and the innermost one draws text. Every line goes into
 * C:\DEPTH.TXT. With "endless" on the command line the window sends itself
 * the message without end.
 */
#include <windows.h>

#define PANES 14
#define ROUNDS 100

static HANDLE out;
static HWND pane[PANES];
static int inside, deepest, sized, bottom, way;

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
static int index_of(HWND window)
{
    int i;
    for (i = 0; i < PANES; ++i)
        if (pane[i] == window)
            return i;
    return -1;
}
static void size_child(HWND window, int width, int height)
{
    const int i = index_of(window);
    if (i < 0 || i + 1 >= PANES || !pane[i + 1])
        return;
    if (i & 1)
    {
        HDWP list = BeginDeferWindowPos(1);
        list = DeferWindowPos(list, pane[i + 1], 0, 0, 0, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
        EndDeferWindowPos(list);
    }
    else
        SetWindowPos(pane[i + 1], 0, 0, 0, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}
static LRESULT CALLBACK pane_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    LRESULT answer;
    if (++inside > deepest)
        deepest = inside;
    if (message == WM_SIZE)
    {
        ++sized;
        size_child(window, LOWORD(lp), HIWORD(lp));
        answer = 0;
    }
    else
        answer = DefWindowProcA(window, message, wp, lp);
    --inside;
    return answer;
}
static LRESULT CALLBACK round_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message != WM_USER)
        return DefWindowProcA(window, message, wp, lp);
    if (!wp)
    {
        HDC dc = GetDC(window);
        RECT box = {0, 0, 200, 60};
        bottom = DrawTextA(dc, "The innermost window procedure", -1, &box, DT_WORDBREAK) > 0;
        ReleaseDC(window, dc);
        return 1;
    }
    switch (way)
    {
    case 0:
        return 1 + SendMessageA(window, WM_USER, wp - 1, lp);
    case 1:
        return 1 + CallWindowProcA(round_proc, window, WM_USER, wp - 1, lp);
    case 2:
    {
        MSG record;
        record.hwnd = window;
        record.message = WM_USER;
        record.wParam = wp - 1;
        record.lParam = lp;
        record.time = 0;
        record.pt.x = record.pt.y = 0;
        return 1 + DispatchMessageA(&record);
    }
    default:
    {
        DWORD answer = 0;
        SendMessageTimeoutA(window, WM_USER, wp - 1, lp, SMTO_NORMAL, 5000, &answer);
        return 1 + answer;
    }
    }
}
static int endless(void)
{
    const char *line = GetCommandLineA();
    while (line[0] && line[1])
        ++line;
    return line[0] == 's';
}
void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND window;
    int i;
    out = CreateFileA("C:\\DEPTH.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    c.style = 0;
    c.lpfnWndProc = pane_proc;
    c.cbClsExtra = c.cbWndExtra = 0;
    c.hInstance = GetModuleHandleA(0);
    c.hIcon = 0;
    c.hCursor = 0;
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszMenuName = 0;
    c.lpszClassName = "DepthPane";
    RegisterClassA(&c);
    c.lpfnWndProc = round_proc;
    c.lpszClassName = "DepthRound";
    RegisterClassA(&c);
    for (i = 0; i < PANES; ++i)
        pane[i] = CreateWindowExA(0, "DepthPane", "Depth", i ? WS_CHILD | WS_VISIBLE : WS_POPUP | WS_VISIBLE, 0, 0, 20,
                                  20, i ? pane[i - 1] : 0, 0, c.hInstance, 0);
    sized = deepest = 0;
    SetWindowPos(pane[0], 0, 0, 0, 300, 200, SWP_NOZORDER | SWP_NOACTIVATE);
    {
        RECT inner;
        GetWindowRect(pane[PANES - 1], &inner);
        put("panes.sized=%d,deepest=%d,inner=%dx%d", sized, deepest, inner.right - inner.left, inner.bottom - inner.top);
    }
    DestroyWindow(pane[0]);
    window = CreateWindowExA(0, "DepthRound", "Depth", WS_POPUP | WS_VISIBLE, 0, 0, 200, 60, 0, 0, c.hInstance, 0);
    way = 0;
    if (endless())
    {
        put("endless");
        SendMessageA(window, WM_USER, 0x7fffffff, 0);
        put("came back");
    }
    for (way = 0; way < 4; ++way)
    {
        bottom = 0;
        i = (int)SendMessageA(window, WM_USER, ROUNDS, 0);
        put("way%d=%d,bottom=%d", way, i, bottom);
    }
    DestroyWindow(window);
    put("done");
    CloseHandle(out);
    ExitProcess(0);
}
