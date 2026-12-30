/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The animations of the combo box and the list box
   (tools/test_control_animation_host.py).

   CTLANIM.EXE switches the combo box animation and the smooth scrolling of
   list boxes on (SPI_SETCOMBOBOXANIMATION, SPI_SETLISTBOXSMOOTHSCROLLING)
   and then off, and in each pass samples the screen from a second thread
   while

     - a drop-down list combo box opens its list below it (CB_SHOWDROPDOWN),
       and one near the bottom of the screen above it;
     - a list box of 200 items scrolls by a page (WM_VSCROLL SB_PAGEDOWN), by
       a line (SB_LINEDOWN) and to item 100 (LB_SETTOPINDEX);
     - AnimateWindow slides a popup in from the top (AW_SLIDE |
       AW_VER_POSITIVE, 200 ms), for comparison.

   Then, with the combo box animation on, the same drop-down with a journal
   record hook installed, right after it is removed, while a journal
   playback hook plays mouse moves, right after that is removed, 1 and 2.5
   seconds after ("journal" lines with "hook=" the answer of
   SetWindowsHookEx): USER skips its animations while a journal hook is in
   place and for 2048 ms after a playback hook went.

   C:\CTLANIM.TXT gets "pass on|off" and for each case "case NAME took=MS"
   and "frame NAME t=MS box=L,T,R,B count=N" lines: every change of the
   sampled area that differs from the picture before, with its time after
   the start, the box of what differs from the picture before the case
   (inclusive, screen coordinates; -1 when nothing differs) and the number
   of such pixels. */
#include <windows.h>
#include <stdarg.h>

#ifndef SPI_SETCOMBOBOXANIMATION
#define SPI_GETCOMBOBOXANIMATION 0x1004
#define SPI_SETCOMBOBOXANIMATION 0x1005
#define SPI_GETLISTBOXSMOOTHSCROLLING 0x1006
#define SPI_SETLISTBOXSMOOTHSCROLLING 0x1007
#endif
#ifndef AW_SLIDE
#define AW_VER_POSITIVE 0x00000004
#define AW_SLIDE 0x00040000
#endif

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *q = d;
    const unsigned char *r = s;
    while (n--)
        *q++ = *r++;
    return d;
}
int memcmp(const void *a, const void *b, unsigned n)
{
    const unsigned char *p = a, *q = b;
    for (; n; --n, ++p, ++q)
        if (*p != *q) return *p - *q;
    return 0;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static volatile LONG stop;
static RECT area;
static const char *label;

static void say(const char *format, ...)
{
    char text[300];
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
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
}
typedef struct { int w, h, stride; BYTE *bits; HBITMAP bmp; HDC dc; HGDIOBJ old; } Cap;
static int cap_init(Cap *c, int w, int h)
{
    BITMAPINFO info;
    ZeroMemory(&info, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 24;
    c->w = w; c->h = h; c->stride = (w * 3 + 3) & ~3;
    c->dc = CreateCompatibleDC(0);
    c->bmp = CreateDIBSection(c->dc, &info, DIB_RGB_COLORS, (void **)&c->bits, 0, 0);
    if (!c->bmp || !c->bits) return 0;
    c->old = SelectObject(c->dc, c->bmp);
    return 1;
}
static void cap_free(Cap *c)
{
    SelectObject(c->dc, c->old);
    DeleteDC(c->dc);
    DeleteObject(c->bmp);
}
static void cap_take(Cap *c)
{
    HDC screen = GetDC(0);
    BitBlt(c->dc, 0, 0, c->w, c->h, screen, area.left, area.top, SRCCOPY);
    ReleaseDC(0, screen);
    GdiFlush();
}
static int same(const Cap *a, const Cap *b)
{
    int y;
    for (y = 0; y < a->h; ++y)
        if (memcmp(a->bits + y * a->stride, b->bits + y * b->stride, a->w * 3)) return 0;
    return 1;
}
static DWORD WINAPI sampler(LPVOID unused)
{
    Cap reference, frame, last;
    int w = area.right - area.left, h = area.bottom - area.top, first = 1;
    DWORD start;
    (void)unused;
    if (!cap_init(&reference, w, h) || !cap_init(&frame, w, h) || !cap_init(&last, w, h)) return 0;
    cap_take(&reference);
    cap_take(&last);
    start = GetTickCount();
    InterlockedExchange((LONG *)&stop, 0);
    while (!stop && GetTickCount() - start < 3000)
    {
        int x, y, count = 0;
        RECT box = {9999, 9999, -1, -1};
        cap_take(&frame);
        if (!first && same(&frame, &last))
        {
            Sleep(1);
            continue;
        }
        first = 0;
        for (y = 0; y < h; ++y)
        {
            const BYTE *a = reference.bits + y * reference.stride, *b = frame.bits + y * frame.stride;
            for (x = 0; x < w; ++x, a += 3, b += 3)
                if (a[0] != b[0] || a[1] != b[1] || a[2] != b[2])
                {
                    ++count;
                    if (x < box.left) box.left = x;
                    if (y < box.top) box.top = y;
                    if (x > box.right) box.right = x;
                    if (y > box.bottom) box.bottom = y;
                }
        }
        say("frame %s t=%lu box=%ld,%ld,%ld,%ld count=%d", label, GetTickCount() - start,
            count ? box.left + area.left : -1, count ? box.top + area.top : -1,
            count ? box.right + area.left : -1, count ? box.bottom + area.top : -1, count);
        for (y = 0; y < h; ++y) memcpy(last.bits + y * last.stride, frame.bits + y * frame.stride, w * 3);
        Sleep(1);
    }
    cap_free(&reference);
    cap_free(&frame);
    cap_free(&last);
    return 0;
}
static HANDLE sample(const char *name, int l, int t, int r, int b)
{
    DWORD id;
    HANDLE thread;
    area.left = l < 0 ? 0 : l;
    area.top = t < 0 ? 0 : t;
    area.right = r > GetSystemMetrics(SM_CXSCREEN) ? GetSystemMetrics(SM_CXSCREEN) : r;
    area.bottom = b > GetSystemMetrics(SM_CYSCREEN) ? GetSystemMetrics(SM_CYSCREEN) : b;
    label = name;
    stop = 0;
    thread = CreateThread(0, 0, sampler, 0, 0, &id);
    Sleep(200);
    return thread;
}
static void finish(HANDLE thread, DWORD ms)
{
    rest(ms);
    InterlockedExchange((LONG *)&stop, 1);
    while (MsgWaitForMultipleObjects(1, &thread, FALSE, 50, QS_ALLINPUT) != WAIT_OBJECT_0)
    {
        MSG m;
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
    CloseHandle(thread);
}
static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    return DefWindowProcA(w, m, wp, lp);
}
static HHOOK journal;
static LRESULT CALLBACK record(int code, WPARAM wp, LPARAM lp)
{
    return CallNextHookEx(journal, code, wp, lp);
}
/* Plays mouse moves to where the pointer is, one every 10 ms. */
static LRESULT CALLBACK playback(int code, WPARAM wp, LPARAM lp)
{
    static DWORD next;
    if (code == HC_GETNEXT)
    {
        EVENTMSG *e = (EVENTMSG *)lp;
        POINT p;
        DWORD now = GetTickCount();
        GetCursorPos(&p);
        e->message = WM_MOUSEMOVE;
        e->paramL = p.x;
        e->paramH = p.y;
        e->time = now;
        e->hwnd = 0;
        if (!next || (long)(next - now) <= 0)
        {
            next = now + 10;
            return 0;
        }
        return next - now;
    }
    return code < 0 ? CallNextHookEx(journal, code, wp, lp) : 0;
}
static HWND make_combo(HWND parent, int x, int y)
{
    HWND combo = CreateWindowA("COMBOBOX", "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWNLIST, x, y, 150, 160,
                               parent, (HMENU)10, GetModuleHandleA(0), 0);
    int i;
    for (i = 0; i < 10; ++i)
    {
        char text[20];
        wsprintfA(text, "Choice %d", i + 1);
        SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)text);
    }
    SendMessageA(combo, CB_SETCURSEL, 0, 0);
    return combo;
}
static void drop(const char *name, HWND combo, int above)
{
    RECT r;
    HANDLE thread;
    DWORD start;
    GetWindowRect(combo, &r);
    thread = sample(name, r.left - 4, above ? r.top - 170 : r.top, r.right + 4, above ? r.bottom : r.bottom + 170);
    start = GetTickCount();
    SendMessageA(combo, CB_SHOWDROPDOWN, TRUE, 0);
    say("case %s took=%lu", name, GetTickCount() - start);
    finish(thread, 600);
    SendMessageA(combo, CB_SHOWDROPDOWN, FALSE, 0);
    rest(400);
}
static void scroll(const char *name, HWND list, UINT message, WPARAM wp, LPARAM lp)
{
    RECT r;
    HANDLE thread;
    DWORD start;
    GetWindowRect(list, &r);
    thread = sample(name, r.left, r.top, r.right, r.bottom);
    start = GetTickCount();
    SendMessageA(list, message, wp, lp);
    say("case %s took=%lu", name, GetTickCount() - start);
    finish(thread, 600);
}

void mainCRTStartup(void)
{
    typedef BOOL(WINAPI * Animate)(HWND, DWORD, DWORD);
    Animate animate = (Animate)GetProcAddress(GetModuleHandleA("USER32.DLL"), "AnimateWindow");
    WNDCLASSA k = {0};
    HWND owner, low, combo, combo_low, list;
    int pass, i, height = GetSystemMetrics(SM_CYSCREEN);
    BOOL combo_was = FALSE, list_was = FALSE;
    out = CreateFileA("C:\\CTLANIM.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    k.lpfnWndProc = procedure;
    k.hInstance = GetModuleHandleA(0);
    k.hCursor = LoadCursorA(0, IDC_ARROW);
    k.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    k.lpszClassName = "CtlAnim";
    RegisterClassA(&k);
    owner = CreateWindowA("CtlAnim", "Control animation", WS_POPUP | WS_CAPTION | WS_VISIBLE, 20, 20, 400, 300, 0, 0,
                          k.hInstance, 0);
    low = CreateWindowA("CtlAnim", "Low", WS_POPUP | WS_CAPTION | WS_VISIBLE, 440, height - 80, 180, 60, 0, 0,
                        k.hInstance, 0);
    combo = make_combo(owner, 20, 20);
    combo_low = make_combo(low, 10, 6);
    list = CreateWindowExA(WS_EX_CLIENTEDGE, "LISTBOX", "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOINTEGRALHEIGHT,
                           200, 20, 150, 160, owner, (HMENU)11, k.hInstance, 0);
    for (i = 0; i < 200; ++i)
    {
        char text[20];
        wsprintfA(text, "Item %d", i);
        SendMessageA(list, LB_ADDSTRING, 0, (LPARAM)text);
    }
    SetCursorPos(GetSystemMetrics(SM_CXSCREEN) - 2, 2);
    SetForegroundWindow(owner);
    rest(1000);
    SystemParametersInfoA(SPI_GETCOMBOBOXANIMATION, 0, &combo_was, 0);
    SystemParametersInfoA(SPI_GETLISTBOXSMOOTHSCROLLING, 0, &list_was, 0);
    say("was combo=%d list=%d", combo_was, list_was);
    for (pass = 1; pass >= 0; --pass)
    {
        BOOL c = -1, l = -1;
        SystemParametersInfoA(SPI_SETCOMBOBOXANIMATION, 0, (void *)(INT_PTR)pass, 0);
        SystemParametersInfoA(SPI_SETLISTBOXSMOOTHSCROLLING, 0, (void *)(INT_PTR)pass, 0);
        SystemParametersInfoA(SPI_GETCOMBOBOXANIMATION, 0, &c, 0);
        SystemParametersInfoA(SPI_GETLISTBOXSMOOTHSCROLLING, 0, &l, 0);
        say("pass %s combo=%d list=%d", pass ? "on" : "off", c, l);
        SetForegroundWindow(owner);
        rest(400);
        drop("combo-below", combo, 0);
        SetForegroundWindow(low);
        rest(400);
        drop("combo-above", combo_low, 1);
        SetForegroundWindow(owner);
        rest(400);
        SendMessageA(list, LB_SETTOPINDEX, 0, 0);
        rest(400);
        scroll("list-page", list, WM_VSCROLL, SB_PAGEDOWN, 0);
        scroll("list-line", list, WM_VSCROLL, SB_LINEDOWN, 0);
        scroll("list-top", list, LB_SETTOPINDEX, 100, 0);
        SendMessageA(list, LB_SETTOPINDEX, 0, 0);
        rest(400);
        if (animate)
        {
            HWND slide = CreateWindowA("CtlAnim", "", WS_POPUP | WS_BORDER, 60, 330, 160, 100, 0, 0, k.hInstance, 0);
            HANDLE thread = sample("animate", 50, 320, 230, 440);
            DWORD start = GetTickCount();
            BOOL answer = animate(slide, 200, AW_SLIDE | AW_VER_POSITIVE);
            say("case animate took=%lu answer=%d visible=%d", GetTickCount() - start, answer, IsWindowVisible(slide));
            finish(thread, 500);
            DestroyWindow(slide);
            rest(300);
        }
        else
            say("case animate missing");
    }
    SystemParametersInfoA(SPI_SETCOMBOBOXANIMATION, 0, (void *)(INT_PTR)1, 0);
    SetForegroundWindow(owner);
    rest(500);
    say("journal baseline");
    drop("journal-none", combo, 0);
    journal = SetWindowsHookExA(WH_JOURNALRECORD, record, GetModuleHandleA(0), 0);
    say("journal record hook=%d", journal != 0);
    rest(300);
    drop("journal-record", combo, 0);
    if (journal) UnhookWindowsHookEx(journal);
    drop("journal-record-after", combo, 0);
    rest(2500);
    journal = SetWindowsHookExA(WH_JOURNALPLAYBACK, playback, GetModuleHandleA(0), 0);
    say("journal playback hook=%d", journal != 0);
    rest(300);
    drop("journal-playback", combo, 0);
    if (journal) UnhookWindowsHookEx(journal);
    drop("journal-playback-after", combo, 0);
    rest(400);
    drop("journal-playback-1s", combo, 0);
    rest(1500);
    drop("journal-playback-2.5s", combo, 0);
    SystemParametersInfoA(SPI_SETCOMBOBOXANIMATION, 0, (void *)(INT_PTR)combo_was, 0);
    SystemParametersInfoA(SPI_SETLISTBOXSMOOTHSCROLLING, 0, (void *)(INT_PTR)list_was, 0);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    DestroyWindow(low);
    DestroyWindow(owner);
    CloseHandle(out);
    ExitProcess(0);
}
