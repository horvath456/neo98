/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The erase SetWindowPos sends at once, and the children it reaches
   (tools/test_sync_erase_host.py).

   SYNCER.EXE makes a top-level window P whose WM_PAINT fills its client grey
   itself (as a tab control paints its page) and a child C inside it whose
   class brush is white and whose WM_PAINT draws only a black square, so that
   its background comes from WM_ERASEBKGND alone. It notes the order of
   WM_ERASEBKGND (E) and WM_PAINT (P) of both, with fErase of each
   BeginPaint, and the colour of C's client away from the square at the end:

     STEP CLIP: ORDER pixel=RRGGBB

   STEP is "show" (ShowWindow of P) and "uncover" (a window over both moved
   away with SetWindowPos); CLIP is "noclip" for P without WS_CLIPCHILDREN
   and "clip" with it. ORDER lists the messages as they came, e.g.
   "pE pP cE cP" (p for P, c for C; P with the fErase of BeginPaint in
   brackets). Lines to C:\SYNCER\OUT.TXT and to COM1. The same program
   measures the real Windows under QEMU. */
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

static char order[256];
static HWND parent, child;
static void note(const char *what)
{
    if (lstrlenA(order) < 200)
    {
        if (order[0])
            lstrcatA(order, " ");
        lstrcatA(order, what);
    }
}

static LRESULT CALLBACK parent_procedure(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_ERASEBKGND)
        note("pE");
    if (m == WM_PAINT)
    {
        PAINTSTRUCT ps;
        RECT r;
        BeginPaint(h, &ps);
        note(ps.fErase ? "pP[1]" : "pP[0]");
        GetClientRect(h, &r);
        FillRect(ps.hdc, &r, GetSysColorBrush(COLOR_BTNFACE));
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h, m, wp, lp);
}
static LRESULT CALLBACK child_procedure(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_ERASEBKGND)
        note("cE");
    if (m == WM_PAINT)
    {
        PAINTSTRUCT ps;
        RECT r = {2, 2, 6, 6};
        BeginPaint(h, &ps);
        note(ps.fErase ? "cP[1]" : "cP[0]");
        FillRect(ps.hdc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h, m, wp, lp);
}

static void result(const char *step, const char *clip)
{
    POINT at = {20, 20};
    HDC screen;
    COLORREF c;
    rest(1500);
    ClientToScreen(child, &at);
    screen = GetDC(0);
    c = GetPixel(screen, at.x, at.y);
    ReleaseDC(0, screen);
    say("%s %s: %s pixel=%02x%02x%02x", step, clip, order, GetRValue(c), GetGValue(c), GetBValue(c));
}

static void run(HINSTANCE instance, int clip)
{
    const char *name = clip ? "clip" : "noclip";
    HWND cover;
    parent = CreateWindowExA(WS_EX_TOPMOST, "SyncParent", "", WS_POPUP | (clip ? WS_CLIPCHILDREN : 0), 100, 100,
                             200, 150, 0, 0, instance, 0);
    child = CreateWindowExA(0, "SyncChild", "", WS_CHILD | WS_VISIBLE, 20, 20, 120, 80, parent, 0, instance, 0);
    rest(300);
    order[0] = 0;
    ShowWindow(parent, SW_SHOW);
    note("|");
    result("show", name);
    /* A window over both, moved away. */
    cover = CreateWindowExA(WS_EX_TOPMOST, "SyncCover", "", WS_POPUP | WS_VISIBLE, 90, 90, 220, 170, 0, 0, instance,
                            0);
    rest(800);
    order[0] = 0;
    SetWindowPos(cover, 0, 500, 400, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    note("|");
    result("uncover", name);
    DestroyWindow(cover);
    DestroyWindow(parent);
    rest(500);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HINSTANCE instance = GetModuleHandleA(0);
    CreateDirectoryA("C:\\SYNCER", 0);
    out = CreateFileA("C:\\SYNCER\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    SetCursorPos(799, 599);
    memset(&c, 0, sizeof c);
    c.hInstance = instance;
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.lpfnWndProc = parent_procedure;
    c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    c.lpszClassName = "SyncParent";
    RegisterClassA(&c);
    c.lpfnWndProc = child_procedure;
    c.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpszClassName = "SyncChild";
    RegisterClassA(&c);
    c.lpfnWndProc = DefWindowProcA;
    c.hbrBackground = (HBRUSH)GetStockObject(DKGRAY_BRUSH);
    c.lpszClassName = "SyncCover";
    RegisterClassA(&c);
    run(instance, 0);
    run(instance, 1);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
