/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The client area of a popup menu (tools/test_popup_client_host.py).

   POPCLI.EXE opens a popup menu of three items with TrackPopupMenu at
   100,80 and, from a second thread while the menu is open, writes what
   USER answers about its window of class #32768:

     popup window=L,T,R,B client=W,H origin=X,Y style=S ex=E
     popup item=L,T,R,B dc=X,Y hit=FRAME,CLIENT from=FRAME,CLIENT

   the window rectangle, the size of the client area, where ClientToScreen
   puts the client's 0,0, the styles, the screen rectangle of the first
   item (GetMenuItemRect), the origin of the DC GetDC gives, what
   WM_NCHITTEST answers for a point on the frame (one pixel in from the top
   left corner) and one in the middle, and whether WindowFromPoint finds the
   menu at both, and the rows of ink of the labels, relative to the top of
   the window ("popup bands=T-B,..." and the first column of ink). Then the
   menu is ended with Esc. The same for a menu opened by the keyboard from a
   menu bar ("bar" lines). C:\POPCLI.TXT gets the lines. */
#include <windows.h>
#include <stdarg.h>

static HANDLE out = INVALID_HANDLE_VALUE;
static HWND owner;
static HMENU popup;
static const char *label;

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
        /* The time may be over by now: a negative wait would never end. */
        long left = (long)(until - GetTickCount());
        MsgWaitForMultipleObjects(0, 0, FALSE, left > 0 ? left : 0, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
}
/* The bands of rows inside the frame that hold something other than the
   menu colour, and the first column of such pixels. */
static void bands(HWND menu, const RECT *w)
{
    HDC screen = GetDC(0);
    COLORREF face = GetSysColor(COLOR_MENU);
    char line[300], part[24];
    int x, y, start = -1, left = 9999;
    wsprintfA(line, "%s bands=", label);
    for (y = w->top + 3; y <= w->bottom - 3; ++y)
    {
        int ink = 0;
        if (y < w->bottom - 3)
            for (x = w->left + 3; x < w->right - 3; ++x)
                if (GetPixel(screen, x, y) != face)
                {
                    ink = 1;
                    if (x - w->left < left) left = x - w->left;
                }
        if (ink && start < 0) start = y - w->top;
        if (!ink && start >= 0)
        {
            wsprintfA(part, "%d-%d,", start, y - 1 - w->top);
            if (lstrlenA(line) < 270) lstrcatA(line, part);
            start = -1;
        }
    }
    wsprintfA(part, " left=%d", left);
    lstrcatA(line, part);
    ReleaseDC(0, screen);
    say("%s", line);
    (void)menu;
}
static void describe(void)
{
    HWND menu = FindWindowA("#32768", 0);
    RECT w, c, item;
    POINT origin = {0, 0}, dc_origin = {-1, -1}, frame, middle;
    LRESULT hit_frame, hit_middle;
    HDC dc;
    if (!menu || !IsWindowVisible(menu))
    {
        say("%s none", label);
        return;
    }
    GetWindowRect(menu, &w);
    GetClientRect(menu, &c);
    ClientToScreen(menu, &origin);
    say("%s window=%ld,%ld,%ld,%ld client=%ld,%ld origin=%ld,%ld style=%08lx ex=%08lx", label, w.left, w.top,
        w.right, w.bottom, c.right, c.bottom, origin.x, origin.y, (unsigned long)GetWindowLongA(menu, GWL_STYLE),
        (unsigned long)GetWindowLongA(menu, GWL_EXSTYLE));
    if (!GetMenuItemRect(0, popup, 0, &item))
        item.left = item.top = item.right = item.bottom = -1;
    dc = GetDC(menu);
    if (dc)
    {
        GetDCOrgEx(dc, &dc_origin);
        ReleaseDC(menu, dc);
    }
    frame.x = w.left + 1;
    frame.y = w.top + 1;
    middle.x = (w.left + w.right) / 2;
    middle.y = (w.top + w.bottom) / 2;
    hit_frame = SendMessageA(menu, WM_NCHITTEST, 0, MAKELPARAM(frame.x, frame.y));
    hit_middle = SendMessageA(menu, WM_NCHITTEST, 0, MAKELPARAM(middle.x, middle.y));
    say("%s item=%ld,%ld,%ld,%ld dc=%ld,%ld hit=%ld,%ld from=%d,%d", label, item.left, item.top, item.right,
        item.bottom, dc_origin.x, dc_origin.y, (long)hit_frame, (long)hit_middle, WindowFromPoint(frame) == menu,
        WindowFromPoint(middle) == menu);
    bands(menu, &w);
}
static DWORD WINAPI watcher(LPVOID unused)
{
    int tries;
    (void)unused;
    Sleep(900);
    describe();
    for (tries = 0; tries < 3; ++tries)
    {
        keybd_event(VK_ESCAPE, 0, 0, 0);
        keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
        Sleep(250);
    }
    return 0;
}
static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    return DefWindowProcA(w, m, wp, lp);
}

static void open_both(const char *popup_name, const char *bar_name)
{
    HANDLE thread;
    DWORD id;
    label = popup_name;
    SetForegroundWindow(owner);
    rest(500);
    thread = CreateThread(0, 0, watcher, 0, 0, &id);
    TrackPopupMenu(popup, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, 100, 80, 0, owner, 0);
    WaitForSingleObject(thread, 5000);
    CloseHandle(thread);
    rest(500);
    label = bar_name;
    SetForegroundWindow(owner);
    rest(300);
    thread = CreateThread(0, 0, watcher, 0, 0, &id);
    keybd_event(VK_MENU, 0, 0, 0);
    keybd_event('F', 0, 0, 0);
    keybd_event('F', 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
    rest(2200);
    WaitForSingleObject(thread, 5000);
    CloseHandle(thread);
    rest(300);
}

void mainCRTStartup(void)
{
    WNDCLASSA k = {0};
    HMENU bar = CreateMenu();

    out = CreateFileA("C:\\POPCLI.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    k.lpfnWndProc = procedure;
    k.hInstance = GetModuleHandleA(0);
    k.hCursor = LoadCursorA(0, IDC_ARROW);
    k.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    k.lpszClassName = "PopupClient";
    RegisterClassA(&k);
    popup = CreatePopupMenu();
    AppendMenuA(popup, MF_STRING, 1, "First item");
    AppendMenuA(popup, MF_STRING, 2, "Second item");
    AppendMenuA(popup, MF_STRING, 3, "Third item");
    AppendMenuA(bar, MF_POPUP, (UINT_PTR)popup, "&File");
    owner = CreateWindowA("PopupClient", "Popup client", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300, 200, 300, 200, 0, bar,
                          k.hInstance, 0);
    SetCursorPos(630, 470);
    SetForegroundWindow(owner);
    rest(1000);
    open_both("popup", "bar");
    say("done");
    DestroyWindow(owner);
    CloseHandle(out);
    ExitProcess(0);
}
