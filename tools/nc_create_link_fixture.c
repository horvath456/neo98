/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * When a new window joins the list of its parent
 * (tools/test_nc_create_link_host.py).
 *
 * A frame sizes its first child at every WM_SIZE, as an MFC frame does. A
 * pane takes WS_EX_CLIENTEDGE off the frame in its WM_NCCREATE, as MFC's
 * CSplitterWnd does, which sends the frame a WM_SIZE. The pane writes what
 * the frame's list holds in WM_NCCREATE and in WM_CREATE, and whether it was
 * sized before its WM_CREATE. Then a second pane, one that refuses its
 * WM_NCCREATE, and a window of the top level. Then a pane and a window of the
 * top level with a WH_CBT hook, which writes the same at HCBT_CREATEWND and
 * gives the second one another place and size. Every line goes into
 * C:\NCLINK.TXT.
 */
#include <windows.h>

static HANDLE out;
static HWND frame, first, creating;
static int refuse, early, stage;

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
static BOOL CALLBACK count(HWND window, LPARAM at)
{
    (void)window;
    ++*(int *)at;
    return TRUE;
}
static const char *who(HWND window, HWND self)
{
    return !window ? "none" : window == self ? "self" : window == first ? "first" : "other";
}
static void children(const char *when, HWND self)
{
    int n = 0;
    EnumChildWindows(frame, count, (LPARAM)&n);
    put("%s.top=%s,children=%d,parent=%d,sized=%d", when, who(GetTopWindow(frame), self), n,
        GetParent(self) == frame, early);
}
static LRESULT CALLBACK pane_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_SIZE && window == creating && !stage)
        ++early;
    if (message == WM_NCCREATE)
    {
        creating = window;
        stage = early = 0;
        SetWindowLongA(frame, GWL_EXSTYLE, GetWindowLongA(frame, GWL_EXSTYLE) ^ WS_EX_CLIENTEDGE);
        SetWindowPos(frame, 0, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        children("nccreate", window);
        if (refuse)
            return 0;
    }
    if (message == WM_CREATE)
    {
        children("create", window);
        stage = 1;
    }
    return DefWindowProcA(window, message, wp, lp);
}
static LRESULT CALLBACK frame_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_SIZE && GetTopWindow(window))
        SetWindowPos(GetTopWindow(window), 0, 0, 0, LOWORD(lp), HIWORD(lp), SWP_NOZORDER | SWP_NOACTIVATE);
    return DefWindowProcA(window, message, wp, lp);
}
static int threads_windows(void)
{
    int n = 0;
    EnumThreadWindows(GetCurrentThreadId(), count, (LPARAM)&n);
    return n;
}
static LRESULT CALLBACK top_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_NCCREATE || message == WM_CREATE)
        put("top.%s=%d", message == WM_CREATE ? "create" : "nccreate", threads_windows());
    return DefWindowProcA(window, message, wp, lp);
}
static LRESULT CALLBACK hook(int code, WPARAM wp, LPARAM lp)
{
    if (code == HCBT_CREATEWND)
    {
        CREATESTRUCTA *create = ((CBT_CREATEWNDA *)lp)->lpcs;
        int n = 0;
        if (create->hwndParent == frame)
        {
            EnumChildWindows(frame, count, (LPARAM)&n);
            put("hook.top=%s,children=%d", who(GetTopWindow(frame), (HWND)wp), n);
        }
        else
        {
            put("top.hook=%d,found=%d", threads_windows(), FindWindowA("LinkTop", "hooked") != 0);
            create->x = 21, create->y = 32, create->cx = 43, create->cy = 54;
        }
    }
    return CallNextHookEx(0, code, wp, lp);
}
static HWND pane(const char *name)
{
    HWND window = CreateWindowExA(0, "LinkPane", name, WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, frame, 0, GetModuleHandleA(0), 0);
    int n = 0;
    EnumChildWindows(frame, count, (LPARAM)&n);
    put("%s=%d,children=%d,top=%s", name, window != 0, n, who(GetTopWindow(frame), window));
    return window;
}
static void enter(const char *name, WNDPROC procedure)
{
    WNDCLASSA c;
    c.style = 0;
    c.lpfnWndProc = procedure;
    c.cbClsExtra = c.cbWndExtra = 0;
    c.hInstance = GetModuleHandleA(0);
    c.hIcon = 0;
    c.hCursor = 0;
    c.hbrBackground = 0;
    c.lpszMenuName = 0;
    c.lpszClassName = name;
    RegisterClassA(&c);
}
void mainCRTStartup(void)
{
    out = CreateFileA("C:\\NCLINK.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    enter("LinkPane", pane_proc);
    enter("LinkFrame", frame_proc);
    enter("LinkTop", top_proc);
    frame = CreateWindowExA(WS_EX_CLIENTEDGE, "LinkFrame", "", WS_OVERLAPPEDWINDOW, 20, 20, 300, 200, 0, 0,
                            GetModuleHandleA(0), 0);
    first = pane("one");
    pane("two");
    refuse = 1;
    pane("three");
    put("top.before=%d", threads_windows());
    CreateWindowExA(0, "LinkTop", "", WS_POPUP, 0, 0, 10, 10, 0, 0, GetModuleHandleA(0), 0);
    refuse = 0;
    {
        HHOOK cbt = SetWindowsHookExA(WH_CBT, hook, 0, GetCurrentThreadId());
        HWND window;
        RECT r;
        pane("four");
        window = CreateWindowExA(0, "LinkTop", "hooked", WS_POPUP, 0, 0, 10, 10, 0, 0, GetModuleHandleA(0), 0);
        GetWindowRect(window, &r);
        put("top.after=%d,found=%d,rect=%d,%d,%d,%d", threads_windows(), FindWindowA("LinkTop", "hooked") == window,
            (int)r.left, (int)r.top, (int)r.right, (int)r.bottom);
        UnhookWindowsHookEx(cbt);
    }
    put("done");
    CloseHandle(out);
    ExitProcess(0);
}
