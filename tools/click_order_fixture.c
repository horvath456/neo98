// SPDX-License-Identifier: GPL-2.0-or-later
/* A window reads the press of a click before its release, also when it lets the
   thread that delivers the press wait (tools/test_click_order_host.py).
   Three threads, as in Explorer with its desktop, a folder and the taskbar:
   the main thread with a window of its own, a second one with the foreground
   window, and a third one with the window that is clicked. Its answer to
   WM_MOUSEACTIVATE takes 300 ms, and it answers what others send meanwhile.
   click:   press and release on that window.
   drag:    the release is on the foreground window, which reads it.
   capture: the same, but the clicked window takes the mouse on the press
            (SetCapture), so the release is its own.
   In the other three the program makes the input itself, and the main thread
   looks for a release all the time (PeekMessage with a filter, which passes the
   events before it):
   both:    the left and the right button go down in one event. The window is
            asked for each of them, so the right press lies in the queue while
            the left one is still on its way.
   nested:  the thread that delivers the press reads a key meanwhile, in a
            message it answers.
   wait:    the same, but it waits for the key in GetMessage, and the key comes
            later.
   Exit code 0: press, then release, each at its window. 1: the release came
   first. 5: another window read the release. 6: the key took too long. */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API void ExitProcess(U); API U GetModuleHandleA(const char *); API void Sleep(U);
API U CreateThread(U, U, U(__stdcall *)(U), U, U, U *);
API U RegisterClassA(const U *); API U DefWindowProcA(U, U, U, U); API U DispatchMessageA(const U *);
API U CreateWindowExA(U, const char *, const char *, U, U, U, U, U, U, U, U, U);
API U PeekMessageA(U *, U, U, U, U); API U GetMessageA(U *, U, U, U); API U SetForegroundWindow(U);
API U SetWindowTextA(U, const char *); API U SetCapture(U);
API U SetCursorPos(U, U); API void mouse_event(U, U, U, U, U); API void keybd_event(U, U, U, U);
API U SendMessageA(U, U, U, U); API U GetTickCount(void); API char *GetCommandLineA(void);
enum { LeftDown = 2, LeftUp = 4, RightDown = 8 }; /* mouse_event */
enum { MouseActivate = 0x21, KeyDown = 0x100, ReadKey = 0x401, ButtonDown = 0x201, ButtonUp = 0x202, User = 0x400, NoRemove = 0 };
static U instance, clicked, drags, captures, both, nested, waits;
static volatile U ready, pressed, foreground, waiting, key_read, slow;
static U __stdcall procedure(U window, U message, U wp, U lp)
{
    if (message == MouseActivate && window == clicked)
    {
        U seen[7];
        if (nested || waits) SendMessageA(foreground, ReadKey, 0, 0);
        for (U n = 0; n < 30; ++n)
        {
            PeekMessageA(seen, 0, User, User, NoRemove); /* answers sent messages, takes nothing */
            Sleep(10);
        }
        return 1; /* MA_ACTIVATE */
    }
    if (message == ReadKey)
    {
        U key[7];
        const U begin = GetTickCount();
        waiting = 1;
        if (waits) GetMessageA(key, 0, KeyDown, KeyDown);
        else
            while (!PeekMessageA(key, 0, KeyDown, KeyDown, 1) && GetTickCount() - begin < 2500) Sleep(10);
        slow = GetTickCount() - begin >= 2500;
        key_read = 1;
        return 0;
    }
    return DefWindowProcA(window, message, wp, lp);
}
static U create(const char *title, U x, U style, U parent)
{
    const U window = CreateWindowExA(0, "ClickOrder", title, style, x, parent ? 0 : 20, 200, 200, parent, 0, instance, 0);
    if (!window) ExitProcess(3);
    return window;
}
static void released(U right) { ExitProcess(slow ? 6 : !pressed ? 1 : right ? 0 : 5); }
static U __stdcall box(U unused)
{
    U message[7];
    const U top = create("Click order box", 20, 0x10cf0000, 0);
    clicked = create("", 0, 0x50000000, top);
    (void)unused;
    ready = 1;
    while (GetMessageA(message, 0, 0, 0))
    {
        if (message[0] == clicked && message[1] == ButtonDown)
        {
            pressed = 1;
            if (captures) SetCapture(clicked);
        }
        if (message[0] == clicked && message[1] == ButtonUp) released(!drags || captures);
        DispatchMessageA(message);
    }
    return 0;
}
static U __stdcall front(U unused)
{
    U message[7];
    const U window = create("Click order front", 240, 0x10cf0000, 0);
    (void)unused;
    SetForegroundWindow(window);
    SetWindowTextA(window, "Click order ready");
    foreground = window;
    while (GetMessageA(message, 0, 0, 0))
    {
        if (message[1] == ButtonUp) released(drags && !captures);
        DispatchMessageA(message);
    }
    return 0;
}
static void rest(U milliseconds)
{
    U message[7];
    for (const U begin = GetTickCount(); GetTickCount() - begin < milliseconds; Sleep(10))
        while (PeekMessageA(message, 0, 0, 0, 1)) DispatchMessageA(message);
}
static void play(void)
{
    U message[7];
    while (!foreground) rest(10);
    SetCursorPos(100, 120);
    rest(500);
    mouse_event(both ? LeftDown | RightDown : LeftDown, 0, 0, 0, 0);
    if (waits)
    {
        while (!waiting) Sleep(10);
        Sleep(200);
    }
    if (nested || waits) keybd_event('A', 0x1e, 0, 0);
    while (waits && !key_read) Sleep(10);
    mouse_event(LeftUp, 0, 0, 0, 0);
    for (;;)
    {
        PeekMessageA(message, 0, ButtonUp, ButtonUp, 1);
        Sleep(10);
    }
}
void mainCRTStartup(void)
{
    U message[7], id, type[10] = {0, (U)procedure, 0, 0, 0, 0, 0, 6, 0, (U)"ClickOrder"};
    for (const char *line = GetCommandLineA(); *line; ++line)
        if (line[0] == ' ')
        {
            if (line[1] == 'd') drags = 1;
            if (line[1] == 'c' && line[2] == 'a') drags = captures = 1;
            if (line[1] == 'b') both = 1;
            if (line[1] == 'n') nested = 1;
            if (line[1] == 'w') waits = 1;
        }
    type[4] = instance = GetModuleHandleA(0);
    if (!RegisterClassA(type)) ExitProcess(2);
    create("Click order main", 460, 0x10cf0000, 0);
    if (!CreateThread(0, 0, box, 0, 0, &id)) ExitProcess(4);
    while (!ready)
    {
        while (PeekMessageA(message, 0, 0, 0, 1)) DispatchMessageA(message);
        Sleep(10);
    }
    if (!CreateThread(0, 0, front, 0, 0, &id)) ExitProcess(4);
    if (both || nested || waits) play();
    while (GetMessageA(message, 0, 0, 0)) DispatchMessageA(message);
}
