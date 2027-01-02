/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The scroll bars of an MDI client (tools/test_mdi_scroll_host.py).

   MDISCROL.EXE shows a frame whose MDICLIENT has WS_HSCROLL and WS_VSCROLL,
   moves MDI children past its edges and scrolls. Lines, to C:\MDISCROL.TXT
   and to COM1, for every step:

     step NAME
     WINDOW MESSAGE of the children, as they get them
     client WIDTH HEIGHT, which of its two styles it has
     across and down: MIN MAX PAGE POSITION of each bar that is there
     CHILD RECT in the client area
     the child on top and the active one

   The same program measures the real Windows under QEMU. */
#include <windows.h>
#include <stdarg.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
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
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, lstrlenA(text), &n, 0);
}

#define LINES 200
static char kept[LINES][60];
static LONG used;
static BOOL noting;
static void keep(const char *format, ...)
{
    va_list list;
    const LONG at = InterlockedIncrement(&used) - 1;
    if (at >= LINES)
        return;
    va_start(list, format);
    wvsprintfA(kept[at], format, list);
    va_end(list);
}

static HWND frame, client, kid[5];
static const char *const names[5] = {"one", "two", "three", "four", "five"};
static DWORD bars = WS_HSCROLL | WS_VSCROLL;
static WNDPROC client_procedure;
static LRESULT CALLBACK ClientProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (noting)
        switch (m)
        {
        case WM_SIZE: keep("client size %d %d", LOWORD(l), HIWORD(l)); break;
        case WM_HSCROLL: keep("client hscroll %04x", w & 0xffff); break;
        case WM_VSCROLL: keep("client vscroll %04x", w & 0xffff); break;
#ifdef EXPLORE
        default:
            if (m < 0x400 && m != WM_NCHITTEST && m != WM_SETCURSOR && m != WM_MOUSEMOVE)
                keep("client message %03x %x %x", m, w, l);
#endif
        }
    return CallWindowProcA(client_procedure, h, m, w, l);
}
static LRESULT CALLBACK FrameProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_CREATE)
    {
        CLIENTCREATESTRUCT c = {0, 100};
        client = CreateWindowA("MDICLIENT", "", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | bars, 0, 0, 0, 0, h, 0, 0, &c);
        client_procedure = (WNDPROC)SetWindowLongA(client, GWL_WNDPROC, (LONG)ClientProc);
    }
    return DefFrameProcA(h, client, m, w, l);
}
static const char *name_of(HWND h)
{
    int i;
    for (i = 0; i < 5; ++i)
        if (h && h == kid[i])
            return names[i];
    return h ? "new" : "none";
}
static LRESULT CALLBACK ChildProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (noting && m == WM_MOVE)
        keep("%s move %d %d", name_of(h), (short)LOWORD(l), (short)HIWORD(l));
    return DefMDIChildProcA(h, m, w, l);
}

static void pump(DWORD ms)
{
    MSG m;
    const DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        MsgWaitForMultipleObjects(0, 0, FALSE, 50, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            if (!TranslateMDISysAccel(client, &m))
            {
                TranslateMessage(&m);
                DispatchMessageA(&m);
            }
    }
}
static void bar(const char *name, int which)
{
    SCROLLINFO s;
    memset(&s, 0, sizeof s);
    s.cbSize = sizeof s;
    s.fMask = SIF_ALL;
    if (GetScrollInfo(client, which, &s))
        say("%s %d %d %u %d", name, s.nMin, s.nMax, s.nPage, s.nPos);
    else
        say("%s none", name);
}
static void begin(void)
{
    used = 0;
    noting = TRUE;
}
static void finish(const char *name)
{
    RECT r;
    LONG style;
    int i;
    pump(400);
    noting = FALSE;
    say("step %s", name);
    for (i = 0; i < used && i < LINES; ++i)
        say("%s", kept[i]);
    GetClientRect(client, &r);
    style = GetWindowLongA(client, GWL_STYLE);
    say("client %d %d%s%s", r.right, r.bottom, style & WS_HSCROLL ? " across" : "", style & WS_VSCROLL ? " down" : "");
    bar("across", SB_HORZ);
    bar("down", SB_VERT);
    for (i = 0; i < 5; ++i)
        if (IsWindow(kid[i]))
        {
            GetWindowRect(kid[i], &r);
            MapWindowPoints(0, client, (POINT *)&r, 2);
            say("%s %d %d %d %d%s%s", names[i], r.left, r.top, r.right, r.bottom,
                IsIconic(kid[i]) ? " minimized" : "", IsZoomed(kid[i]) ? " maximized" : "");
        }
    say("top %s active %s", name_of(GetWindow(client, GW_CHILD)), name_of((HWND)SendMessageA(client, WM_MDIGETACTIVE, 0, 0)));
}
static void move(const char *name, int which, int x, int y)
{
    begin();
    SetWindowPos(kid[which], 0, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    finish(name);
}
static void scroll(const char *name, UINT message, UINT code, UINT position)
{
    begin();
    SendMessageA(client, message, MAKELONG(code, position), 0);
    SendMessageA(client, message, SB_ENDSCROLL, 0);
    finish(name);
}
static void part(const char *name, UINT message, UINT code, UINT position)
{
    begin();
    SendMessageA(client, message, MAKELONG(code, position), 0);
    finish(name);
}
static void show(const char *name, int which, int command)
{
    begin();
    ShowWindow(kid[which], command);
    finish(name);
}
static void size(const char *name, int cx, int cy)
{
    begin();
    SetWindowPos(frame, 0, 0, 0, cx, cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    finish(name);
}
static void make(void)
{
    frame = CreateWindowExA(WS_EX_TOPMOST, "ScrollFrame", "MDI", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0,
                            500, 400, 0, 0, GetModuleHandleA(0), 0);
    UpdateWindow(frame);
}
static void order(const char *name, UINT message, UINT how)
{
    begin();
    SendMessageA(client, message, how, 0);
    finish(name);
}
static void child(const char *name, int which, int x, int y)
{
    begin();
    kid[which] = CreateMDIWindowA("ScrollChild", name, WS_VISIBLE, x, y, 200, 150, client, GetModuleHandleA(0), 0);
    finish(name);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    const HINSTANCE me = GetModuleHandleA(0);
    out = CreateFileA("C:\\MDISCROL.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.hInstance = me;
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hIcon = LoadIconA(0, IDI_EXCLAMATION);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpfnWndProc = FrameProc, c.lpszClassName = "ScrollFrame", RegisterClassA(&c);
    c.lpfnWndProc = ChildProc, c.lpszClassName = "ScrollChild", RegisterClassA(&c);
    begin();
    make();
    finish("no child");
    child("one", 0, 20, 30);
    child("two", 1, 100, 80);
    move("past the right edge", 1, 400, 80);
    move("further", 1, 600, 80);
    scroll("a line to the right", WM_HSCROLL, SB_LINERIGHT, 0);
    scroll("a page to the right", WM_HSCROLL, SB_PAGERIGHT, 0);
    scroll("a page to the left", WM_HSCROLL, SB_PAGELEFT, 0);
    scroll("a line to the left", WM_HSCROLL, SB_LINELEFT, 0);
    scroll("the thumb at 100", WM_HSCROLL, SB_THUMBPOSITION, 100);
    scroll("the thumb dragged to 50", WM_HSCROLL, SB_THUMBTRACK, 50);
    scroll("to the end", WM_HSCROLL, SB_BOTTOM, 0);
    scroll("to the start", WM_HSCROLL, SB_TOP, 0);
    move("back inside", 1, 100, 80);
    move("past the left edge", 0, -50, 30);
    scroll("a line to the left there", WM_HSCROLL, SB_LINELEFT, 0);
    scroll("to the start there", WM_HSCROLL, SB_TOP, 0);
    move("past the lower edge", 0, 20, 300);
    scroll("a line down", WM_VSCROLL, SB_LINEDOWN, 0);
    scroll("a page down", WM_VSCROLL, SB_PAGEDOWN, 0);
    move("past both edges", 0, 400, 300);
    move("past all edges", 1, -30, -20);
    show("maximized", 0, SW_MAXIMIZE);
    show("restored", 0, SW_RESTORE);
    show("minimized", 0, SW_MINIMIZE);
    show("restored again", 0, SW_RESTORE);
    show("hidden", 0, SW_HIDE);
    show("shown", 0, SW_SHOWNA);
    move("one inside", 0, 20, 30);
    move("two inside", 1, 100, 80);
    size("a small frame", 250, 200);
    size("a large frame", 500, 400);
    move("just at the edge", 1, 292, 80);
    move("one pixel past it", 1, 293, 80);
    begin();
    SendMessageA(client, WM_MDICASCADE, 0, 0);
    finish("cascade");
    move("past the right edge again", 1, 400, 80);
    begin();
    SendMessageA(client, WM_MDIDESTROY, (WPARAM)kid[1], 0);
    finish("two goes");
    move("one inside again", 0, 20, 30);
    child("two again", 1, 1500, 900);
    scroll("far: a page to the right", WM_HSCROLL, SB_PAGERIGHT, 0);
    scroll("far: a second page to the right", WM_HSCROLL, SB_PAGERIGHT, 0);
    scroll("far: a page to the left", WM_HSCROLL, SB_PAGELEFT, 0);
    scroll("far: a line to the left", WM_HSCROLL, SB_LINELEFT, 0);
    scroll("far: the thumb at 20", WM_HSCROLL, SB_THUMBPOSITION, 20);
    scroll("far: the thumb at 0", WM_HSCROLL, SB_THUMBPOSITION, 0);
    scroll("far: the thumb dragged", WM_HSCROLL, SB_THUMBTRACK, 50);
    scroll("far: to the end", WM_HSCROLL, SB_RIGHT, 0);
    scroll("far: to the start", WM_HSCROLL, SB_LEFT, 0);
    scroll("far: a page down", WM_VSCROLL, SB_PAGEDOWN, 0);
    scroll("far: a second page down", WM_VSCROLL, SB_PAGEDOWN, 0);
    scroll("far: a page up", WM_VSCROLL, SB_PAGEUP, 0);
    scroll("far: a line up", WM_VSCROLL, SB_LINEUP, 0);
    scroll("far: the thumb at 9", WM_VSCROLL, SB_THUMBPOSITION, 9);
    part("without the end: a line to the right", WM_HSCROLL, SB_LINERIGHT, 0);
    part("without the end: another", WM_HSCROLL, SB_LINERIGHT, 0);
    part("without the end: a page to the right", WM_HSCROLL, SB_PAGERIGHT, 0);
    part("without the end: a line to the left", WM_HSCROLL, SB_LINELEFT, 0);
    part("the end", WM_HSCROLL, SB_ENDSCROLL, 0);
    show("far: hidden", 1, SW_HIDE);
    move("far: one moves", 0, 30, 40);
    show("far: shown", 1, SW_SHOWNA);
    move("far: one moves again", 0, 20, 30);
    begin();
    SendMessageA(client, WM_MDITILE, MDITILE_VERTICAL, 0);
    finish("tile");
    move("out again", 1, 700, 80);
    begin();
    SendMessageA(client, WM_MDIICONARRANGE, 0, 0);
    finish("arrange the icons");
    show("out: one minimized", 0, SW_MINIMIZE);
    scroll("out: a page to the right", WM_HSCROLL, SB_PAGERIGHT, 0);
    begin();
    SendMessageA(client, WM_MDIICONARRANGE, 0, 0);
    finish("out: arrange the icons");
    begin();
    SendMessageA(client, WM_MDINEXT, 0, 0);
    finish("out: the next");
    DestroyWindow(frame);
    kid[0] = kid[1] = 0;
    bars = WS_VSCROLL;
    begin();
    make();
    finish("one bar only");
    child("one", 0, 400, 300);
    move("one bar only: past the right edge", 0, 400, 30);
    move("one bar only: past the lower edge", 0, 20, 300);
    move("one bar only: inside", 0, 20, 30);
    DestroyWindow(frame);
    kid[0] = 0;
    bars = WS_HSCROLL;
    begin();
    make();
    finish("the other bar only");
    child("one", 0, 20, 300);
    move("the other bar only: past the right edge", 0, 400, 30);
    DestroyWindow(frame);
    kid[0] = 0;
    bars = 0;
    begin();
    make();
    finish("no bars");
    child("one", 0, 400, 300);
    DestroyWindow(frame);
    kid[0] = 0;
    bars = WS_HSCROLL | WS_VSCROLL;
    begin();
    make();
    finish("many");
    child("many: one", 0, 0, 0);
    child("many: two", 1, 20, 20);
    child("many: three", 2, 40, 40);
    order("three: side by side", WM_MDITILE, MDITILE_VERTICAL);
    order("three: one above the other", WM_MDITILE, MDITILE_HORIZONTAL);
    child("many: four", 3, 60, 60);
    child("many: five", 4, 600, 80);
    order("five: cascade", WM_MDICASCADE, 0);
    order("five: side by side", WM_MDITILE, MDITILE_VERTICAL);
    order("five: one above the other", WM_MDITILE, MDITILE_HORIZONTAL);
    move("five: one goes out", 0, 900, 700);
    show("five: two minimized", 1, SW_MINIMIZE);
    show("five: three minimized", 2, SW_MINIMIZE);
    show("five: four minimized", 3, SW_MINIMIZE);
    show("five: five minimized", 4, SW_MINIMIZE);
    order("five: the icons", WM_MDIICONARRANGE, 0);
    move("five: one comes back", 0, 10, 10);
    begin();
    TileWindows(client, MDITILE_VERTICAL, 0, 2, kid);
    finish("five: the function with a list");
    DestroyWindow(frame);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
