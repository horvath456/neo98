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
 * scroll and sbctl: the scroll bars of a window and a SCROLLBAR control
 * with a border, described at scroll_bars below.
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
void *memcpy(void *to, const void *from, unsigned n)
{
    unsigned char *q = to;
    const unsigned char *r = from;
    while (n--)
        *q++ = *r++;
    return to;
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

/* ------------------------------------------------------- scroll bars */
/* For this part the program gives the colours of a scroll bar values of
   their own, all of the 20 static colours of a palette display, and puts
   them back at the end:

     k 3DDKSHADOW 000000   s 3DSHADOW 808080   f 3DFACE c0c0c0
     l 3DLIGHT 00ffff      h 3DHILIGHT ffffff  w WINDOW ffff00
     b SCROLLBAR ff00ff    d WINDOWFRAME 800000 t BTNTEXT 000080

   scroll.*: a window with a vertical bar that paints a red bar into its
   caption after DefWindowProc, as the caption window above. Each line is
   the WM_NCPAINT the window got for the step, then what the screen showed:
   set: SetScrollPos with redraw (the bar changed at once, before any
   message was dispatched); quiet: SetScrollPos without redraw (changed at
   once, changed after the messages); enable: EnableScrollBar off (changed
   at once) and on again (as before); arrow, page, thumb: the lower arrow,
   the track above the thumb and the thumb (dragged down) held with
   mouse_event, the window answering WM_VSCROLL without moving anything: for
   each SB_LINEDOWN, SB_PAGEUP or SB_THUMBTRACK a 1 when a part of the bar
   differed from before the press at that moment (for the page two parts,
   above the pointer and below it to the thumb), then whether it was as
   before at SB_ENDSCROLL. The last number is whether the caption is still
   red. scroll.depth: the bits per pixel of the screen for this part; a
   palette display is switched to 16 where Windows can do it at once.

   bar.xNN: column NN of that window's vertical bar, top to bottom, a letter
   for each pixel as above (another colour a digit, its value in
   bar.colours), before the steps.

   sbctl.STEP.yNN: the pixels of row NN of a SCROLLBAR control with
   WS_BORDER (SBS_HORZ, 120 by 20, as tools/control_frame_fixture.c makes
   it), in window coordinates, as the control shows first painted, after
   SetScrollPos(50) with redraw at its range of 0 to 0, after
   SetScrollRange(0, 100) with redraw and after SetScrollPos(50) with
   redraw, each read at once. */
static HWND scrolled;
static int scroll_ncpaints, scroll_part;
static unsigned scroll_before, scroll_before2, scroll_hash_end;
static char scroll_trace[16], scroll_trace2[16];
static RECT scroll_sample, scroll_sample2;
static unsigned hash_of(const RECT *r)
{
    HDC screen = GetDC(0);
    unsigned h = 2166136261u;
    int x, y;
    for (y = r->top; y < r->bottom; ++y)
        for (x = r->left; x < r->right; ++x)
            h = (h ^ (unsigned)GetPixel(screen, x, y)) * 16777619u;
    ReleaseDC(0, screen);
    return h;
}
static void red_caption(HWND h)
{
    HDC dc = GetWindowDC(h);
    RECT r;
    HBRUSH red = CreateSolidBrush(RGB(255, 0, 0));
    int frame = GetSystemMetrics(SM_CXFRAME);
    r.left = frame + 30, r.top = GetSystemMetrics(SM_CYFRAME) + 3, r.right = frame + 90;
    r.bottom = r.top + GetSystemMetrics(SM_CYCAPTION) - 7;
    FillRect(dc, &r, red);
    DeleteObject(red);
    ReleaseDC(h, dc);
}
static int red_caption_shown(HWND h)
{
    RECT r;
    HDC screen = GetDC(0);
    COLORREF c;
    GetWindowRect(h, &r);
    c = GetPixel(screen, r.left + GetSystemMetrics(SM_CXFRAME) + 60,
                 r.top + GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CYCAPTION) / 2);
    ReleaseDC(0, screen);
    return c == RGB(255, 0, 0);
}
static LRESULT CALLBACK scroll_procedure(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    LRESULT result;
    if (m == WM_VSCROLL)
    {
        const int code = LOWORD(wp), n = lstrlenA(scroll_trace);
        if (code == scroll_part && n < 12)
        {
            scroll_trace[n] = hash_of(&scroll_sample) != scroll_before ? '1' : '0';
            scroll_trace[n + 1] = 0;
            if (scroll_sample2.bottom > scroll_sample2.top)
            {
                scroll_trace2[n] = hash_of(&scroll_sample2) != scroll_before2 ? '1' : '0';
                scroll_trace2[n + 1] = 0;
            }
        }
        if (code == SB_ENDSCROLL)
            scroll_hash_end = hash_of(&scroll_sample);
        return 0;
    }
    result = DefWindowProcA(h, m, wp, lp);
    if (m == WM_NCPAINT || m == WM_NCACTIVATE)
    {
        if (m == WM_NCPAINT)
            ++scroll_ncpaints;
        red_caption(h);
    }
    return result;
}
/* The vertical bar in screen coordinates. */
static void bar_rect(RECT *bar)
{
    RECT c;
    POINT o = {0, 0};
    GetClientRect(scrolled, &c);
    ClientToScreen(scrolled, &o);
    bar->left = o.x + c.right;
    bar->right = bar->left + GetSystemMetrics(SM_CXVSCROLL);
    bar->top = o.y;
    bar->bottom = o.y + c.bottom;
}
/* The thumb's place, found on the screen: the first and last row of the
   track whose middle two pixels are the face colour. */
static void thumb_rect(RECT *thumb)
{
    RECT bar;
    HDC screen = GetDC(0);
    int y, x, arrow = GetSystemMetrics(SM_CYVSCROLL), first = -1, last = -1;
    COLORREF face = GetSysColor(COLOR_3DFACE);
    bar_rect(&bar);
    x = (bar.left + bar.right) / 2;
    for (y = bar.top + arrow; y < bar.bottom - arrow; ++y)
        if (GetPixel(screen, x, y) == face && GetPixel(screen, x + 1, y) == face)
        {
            if (first < 0)
                first = y;
            last = y;
        }
    ReleaseDC(0, screen);
    thumb->left = bar.left, thumb->right = bar.right, thumb->top = first, thumb->bottom = last + 1;
}
static int scroll_input;
static POINT scroll_press, scroll_drag;
static DWORD WINAPI scroll_thread(LPVOID unused)
{
    int i;
    (void)unused;
    move_to(scroll_press.x, scroll_press.y);
    Sleep(300);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(150);
    for (i = 1; i <= 4 && scroll_drag.y; ++i)
    {
        move_to(scroll_press.x, scroll_press.y + scroll_drag.y * i / 4);
        Sleep(120);
    }
    Sleep(scroll_drag.y ? 300 : 800);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    Sleep(500);
    move_to(GetSystemMetrics(SM_CXSCREEN) - 1, GetSystemMetrics(SM_CYSCREEN) - 1);
    Sleep(300);
    scroll_input = 1;
    return 0;
}
static void hold(int part, POINT at, int drag, const RECT *sample, const RECT *sample2, const char *name)
{
    char text[96];
    DWORD n;
    pump(300);
    scroll_sample = *sample;
    scroll_before = hash_of(sample);
    if (sample2)
        scroll_sample2 = *sample2, scroll_before2 = hash_of(sample2);
    else
        SetRectEmpty(&scroll_sample2);
    scroll_ncpaints = 0, scroll_part = part, scroll_trace[0] = scroll_trace2[0] = 0;
    scroll_hash_end = scroll_before ^ 1;
    scroll_press = at, scroll_drag.y = drag, scroll_input = 0;
    CloseHandle(CreateThread(0, 0, scroll_thread, 0, 0, &n));
    while (!scroll_input)
        pump(50);
    pump(300);
    scroll_part = 0;
    if (sample2)
        wsprintfA(text, "%d,%s,%s,%d,%d", scroll_ncpaints, scroll_trace, scroll_trace2, scroll_hash_end == scroll_before,
                  red_caption_shown(scrolled));
    else
        wsprintfA(text, "%d,%s,%d,%d", scroll_ncpaints, scroll_trace, scroll_hash_end == scroll_before,
                  red_caption_shown(scrolled));
    put(name, text);
}
enum { Marked = 9 };
static const int marked[Marked] = {COLOR_3DDKSHADOW, COLOR_3DSHADOW, COLOR_3DFACE, COLOR_3DLIGHT, COLOR_3DHILIGHT,
                                   COLOR_WINDOW, COLOR_SCROLLBAR, COLOR_WINDOWFRAME, COLOR_BTNTEXT};
static const COLORREF marks[Marked] = {RGB(0, 0, 0), RGB(128, 128, 128), RGB(192, 192, 192), RGB(0, 255, 255),
                                       RGB(255, 255, 255), RGB(255, 255, 0), RGB(255, 0, 255), RGB(128, 0, 0),
                                       RGB(0, 0, 128)};
/* At 16 bits per pixel the screen keeps 5, 6 and 5 bits of a colour. */
static int screen_depth;
static int same_colour(COLORREF a, COLORREF b)
{
    if (screen_depth == 16)
        return (a & 0xf8fcf8) == (b & 0xf8fcf8);
    return a == b;
}
/* Lines of letters for a rectangle of the screen: rows, or columns when
   columns is set. */
static void dump_rect(const RECT *r, int columns, const char *prefix)
{
    COLORREF other[10];
    int others = 0, i, a, b;
    char name[40], text[200];
    HDC screen = GetDC(0);
    const int outer = columns ? r->right - r->left : r->bottom - r->top;
    const int inner = columns ? r->bottom - r->top : r->right - r->left;
    for (a = 0; a < outer && a < 64; ++a)
    {
        for (b = 0; b < inner && b < 190; ++b)
        {
            COLORREF c = columns ? GetPixel(screen, r->left + a, r->top + b) : GetPixel(screen, r->left + b, r->top + a);
            char letter = '?';
            for (i = 0; i < Marked && letter == '?'; ++i)
                if (same_colour(c, marks[i]))
                    letter = "ksflhwbdt"[i];
            for (i = 0; i < others && letter == '?'; ++i)
                if (c == other[i])
                    letter = (char)('0' + i);
            if (letter == '?' && others < 10)
            {
                other[others] = c;
                letter = (char)('0' + others++);
            }
            text[b] = letter;
        }
        text[b] = 0;
        wsprintfA(name, "%s.%c%02d", prefix, columns ? 'x' : 'y', a);
        put(name, text);
    }
    text[0] = 0;
    for (i = 0; i < others; ++i)
        wsprintfA(text + lstrlenA(text), "%s%02x%02x%02x", i ? "," : "", GetRValue(other[i]), GetGValue(other[i]),
                  GetBValue(other[i]));
    wsprintfA(name, "%s.colours", prefix);
    put(name, text);
    ReleaseDC(0, screen);
}
static void dump_control(HWND control, const char *step)
{
    RECT r;
    char prefix[32];
    GetWindowRect(control, &r);
    wsprintfA(prefix, "sbctl.%s", step);
    dump_rect(&r, 0, prefix);
}
static void scroll_bars(HINSTANCE instance)
{
    /* (instance: the program's, for the windows below) */
    WNDCLASSA c;
    RECT bar, sample, thumb;
    unsigned before, now;
    char text[96];
    int arrow = GetSystemMetrics(SM_CYVSCROLL), n;
    COLORREF saved[Marked];
    POINT at;
    HWND host, control;
    DEVMODEA mode, before_mode;
    int changed_depth = 0;
    {
        HDC screen = GetDC(0);
        screen_depth = GetDeviceCaps(screen, BITSPIXEL) * GetDeviceCaps(screen, PLANES);
        ReleaseDC(0, screen);
    }
    /* At 16 bits per pixel, where the display can change without a restart:
       a palette display draws other things than a screen of true colours. */
    memset(&before_mode, 0, sizeof before_mode);
    before_mode.dmSize = sizeof before_mode;
    if (screen_depth < 16 && EnumDisplaySettingsA(0, ENUM_CURRENT_SETTINGS, &before_mode))
    {
        mode = before_mode;
        mode.dmBitsPerPel = 16;
        mode.dmFields = DM_BITSPERPEL;
        if (ChangeDisplaySettingsA(&mode, 0) == DISP_CHANGE_SUCCESSFUL)
        {
            HDC screen = GetDC(0);
            changed_depth = 1;
            pump(2000);
            screen_depth = GetDeviceCaps(screen, BITSPIXEL) * GetDeviceCaps(screen, PLANES);
            ReleaseDC(0, screen);
        }
    }
    wsprintfA(text, "%d", screen_depth);
    put("scroll.depth", text);
    for (n = 0; n < Marked; ++n)
        saved[n] = GetSysColor(marked[n]);
    SetSysColors(Marked, marked, marks);
    pump(800);
    memset(&c, 0, sizeof c);
    c.hInstance = instance;
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpfnWndProc = scroll_procedure;
    c.lpszClassName = "FrameScroll";
    RegisterClassA(&c);
    scrolled = CreateWindowExA(WS_EX_TOPMOST, "FrameScroll", "Scrolled", WS_OVERLAPPEDWINDOW | WS_VSCROLL | WS_VISIBLE, 40,
                               250, 300, 200, 0, 0, instance, 0);
    SetScrollRange(scrolled, SB_VERT, 0, 100, TRUE);
    SetForegroundWindow(scrolled);
    pump(1500);
    bar_rect(&bar);
    dump_rect(&bar, 1, "bar");
    /* SetScrollPos with redraw. */
    n = scroll_ncpaints;
    before = hash_of(&bar);
    SetScrollPos(scrolled, SB_VERT, 40, TRUE);
    now = hash_of(&bar);
    pump(500);
    wsprintfA(text, "%d,%d,%d", scroll_ncpaints - n, now != before, red_caption_shown(scrolled));
    put("scroll.set", text);
    /* Without. */
    n = scroll_ncpaints;
    before = hash_of(&bar);
    SetScrollPos(scrolled, SB_VERT, 70, FALSE);
    now = hash_of(&bar);
    pump(500);
    wsprintfA(text, "%d,%d,%d,%d", scroll_ncpaints - n, now != before, hash_of(&bar) != before,
              red_caption_shown(scrolled));
    put("scroll.quiet", text);
    SetScrollPos(scrolled, SB_VERT, 50, TRUE);
    pump(300);
    /* EnableScrollBar off and on. */
    n = scroll_ncpaints;
    before = hash_of(&bar);
    EnableScrollBar(scrolled, SB_VERT, ESB_DISABLE_BOTH);
    now = hash_of(&bar);
    pump(300);
    EnableScrollBar(scrolled, SB_VERT, ESB_ENABLE_BOTH);
    wsprintfA(text, "%d,%d,%d,%d", scroll_ncpaints - n, now != before, hash_of(&bar) == before,
              red_caption_shown(scrolled));
    pump(300);
    put("scroll.enable", text);
    /* The lower arrow held. The pointer covers what is right of and below
       its hot spot, which rests on the arrow's last pixels. */
    sample.left = bar.left, sample.right = bar.right - 3, sample.top = bar.bottom - arrow, sample.bottom = bar.bottom - 3;
    at.x = bar.right - 2, at.y = bar.bottom - 2;
    hold(SB_LINEDOWN, at, 0, &sample, 0, "scroll.arrow");
    /* The track above the thumb, pressed on its last column: the rows above
       the hot spot, then those below it to the thumb, but for the last
       column, which the pointer covers. */
    thumb_rect(&thumb);
    at.x = bar.right - 1, at.y = (bar.top + arrow + thumb.top) / 2;
    sample.left = bar.left, sample.right = bar.right, sample.top = bar.top + arrow, sample.bottom = at.y - 1;
    {
        RECT below;
        below.left = bar.left, below.right = bar.right - 1, below.top = at.y + 1, below.bottom = thumb.top;
        hold(SB_PAGEUP, at, 0, &sample, &below, "scroll.page");
    }
    /* The thumb dragged 40 pixels down: the bar above the hot spot's end. */
    at.x = bar.right - 2, at.y = (thumb.top + thumb.bottom) / 2;
    sample.left = bar.left, sample.right = bar.right, sample.top = bar.top + arrow, sample.bottom = at.y + 38;
    hold(SB_THUMBTRACK, at, 40, &sample, 0, "scroll.thumb");
    DestroyWindow(scrolled);
    scrolled = 0;
    pump(300);

    /* The SCROLLBAR control with WS_BORDER. */
    host = CreateWindowExA(WS_EX_TOPMOST, "FrameDirect", "", WS_POPUP | WS_VISIBLE, 360, 40, 160, 60, 0, 0, instance, 0);
    control = CreateWindowExA(0, "SCROLLBAR", "", WS_CHILD | WS_VISIBLE | SBS_HORZ | WS_BORDER, 10, 10, 120, 20, host,
                              (HMENU)5, instance, 0);
    pump(1000);
    dump_control(control, "first");
    SetScrollPos(control, SB_CTL, 50, TRUE);
    dump_control(control, "set");
    SetScrollRange(control, SB_CTL, 0, 100, TRUE);
    dump_control(control, "range");
    SetScrollPos(control, SB_CTL, 50, TRUE);
    dump_control(control, "range50");
    pump(300);
    DestroyWindow(host);
    /* The brush the bar's track is filled with when the owner answers
       WM_CTLCOLORSCROLLBAR with DefWindowProc, and COLOR_SCROLLBAR's:
       brush.KIND=style,colour,hatch,the letters of eight pixels of a row it
       filled, the next row. */
    {
        static const char *const kinds[2] = {"brush.ctlcolor", "brush.scrollbar"};
        int k;
        for (k = 0; k < 2; ++k)
        {
            HDC dc = GetDC(scrolled ? scrolled : GetDesktopWindow());
            HWND probe = CreateWindowExA(WS_EX_TOPMOST, "FrameDirect", "", WS_POPUP | WS_VISIBLE, 360, 140, 40, 20, 0, 0,
                                         instance, 0);
            HDC pd;
            HBRUSH b;
            LOGBRUSH lb;
            RECT fill = {0, 0, 40, 20}, rows;
            char line[80];
            ReleaseDC(scrolled ? scrolled : GetDesktopWindow(), dc);
            pump(300);
            pd = GetDC(probe);
            SetTextColor(pd, RGB(0, 0, 128));
            SetBkColor(pd, RGB(128, 0, 0));
            b = k ? GetSysColorBrush(COLOR_SCROLLBAR) : (HBRUSH)DefWindowProcA(probe, WM_CTLCOLORSCROLLBAR, (WPARAM)pd, (LPARAM)probe);
            memset(&lb, 0, sizeof lb);
            GetObjectA(b, sizeof lb, &lb);
            {
                char colours[80];
                wsprintfA(colours, "%06lx,%06lx", (unsigned long)GetTextColor(pd), (unsigned long)GetBkColor(pd));
                put(k ? "brush.scrollbar.dc" : "brush.ctlcolor.dc", colours);
            }
            FillRect(pd, &fill, b);
            if (!k)
            {
                /* The same brush with colours of the program's: red text,
                   blue background, in the right half. */
                RECT half = {20, 0, 40, 20};
                SetTextColor(pd, RGB(255, 0, 0));
                SetBkColor(pd, RGB(0, 0, 255));
                FillRect(pd, &half, b);
            }
            ReleaseDC(probe, pd);
            GetWindowRect(probe, &rows);
            rows.right = rows.left + 28, rows.bottom = rows.top + 2;
            wsprintfA(line, "%d,%06lx,%ld", (int)lb.lbStyle, (unsigned long)lb.lbColor, (long)lb.lbHatch);
            put(kinds[k], line);
            dump_rect(&rows, 0, kinds[k]);
            DestroyWindow(probe);
            pump(200);
        }
    }
    /* The display itself: a checkered pattern brush of the program's own
       filled on the screen and into a DIB section, and PatBlt with
       DSTINVERT on the screen. display.pattern=the letters of a row on the
       screen,the same in the DIB; display.invert=whether the pixels changed. */
    {
        static const WORD checker[8] = {0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa};
        HBITMAP mono = CreateBitmap(8, 8, 1, 1, checker);
        HBRUSH pattern = CreatePatternBrush(mono);
        HWND probe = CreateWindowExA(WS_EX_TOPMOST, "FrameDirect", "", WS_POPUP | WS_VISIBLE, 360, 140, 40, 20, 0, 0,
                                     instance, 0);
        RECT fill = {0, 0, 40, 20}, rows;
        HDC pd, memory;
        BITMAPINFOHEADER info;
        void *bits = 0;
        HBITMAP dib;
        char line[120], dibrow[16];
        unsigned before_invert, after_invert;
        int i;
        pump(300);
        pd = GetDC(probe);
        SetTextColor(pd, RGB(255, 255, 255));
        SetBkColor(pd, RGB(128, 128, 128));
        FillRect(pd, &fill, pattern);
        memset(&info, 0, sizeof info);
        info.biSize = sizeof info, info.biWidth = 8, info.biHeight = -1, info.biPlanes = 1, info.biBitCount = 32;
        memory = CreateCompatibleDC(pd);
        dib = CreateDIBSection(pd, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, 0, 0);
        if (dib && bits)
        {
            HGDIOBJ kept = SelectObject(memory, dib);
            RECT eight = {0, 0, 8, 1};
            SetTextColor(memory, RGB(255, 255, 255));
            SetBkColor(memory, RGB(128, 128, 128));
            FillRect(memory, &eight, pattern);
            GdiFlush();
            for (i = 0; i < 8; ++i)
                dibrow[i] = (((DWORD *)bits)[i] & 0xffffff) == 0xffffff ? 'h' : (((DWORD *)bits)[i] & 0xffffff) == 0x808080 ? 's' : '?';
            dibrow[8] = 0;
            SelectObject(memory, kept);
        }
        else
            lstrcpyA(dibrow, "none");
        ReleaseDC(probe, pd);
        GetWindowRect(probe, &rows);
        rows.right = rows.left + 8, rows.bottom = rows.top + 1;
        {
            HDC screen = GetDC(0);
            char row[16];
            for (i = 0; i < 8; ++i)
            {
                COLORREF c = GetPixel(screen, rows.left + i, rows.top);
                row[i] = same_colour(c, RGB(255, 255, 255)) ? 'h' : same_colour(c, RGB(128, 128, 128)) ? 's' : '?';
            }
            row[8] = 0;
            ReleaseDC(0, screen);
            wsprintfA(line, "%s,%s", row, dibrow);
            put("display.pattern", line);
        }
        GetWindowRect(probe, &rows);
        before_invert = hash_of(&rows);
        {
            HDC screen = GetDC(0);
            PatBlt(screen, rows.left, rows.top, rows.right - rows.left, rows.bottom - rows.top, DSTINVERT);
            ReleaseDC(0, screen);
        }
        after_invert = hash_of(&rows);
        wsprintfA(line, "%d", before_invert != after_invert);
        put("display.invert", line);
        DeleteDC(memory);
        if (dib)
            DeleteObject(dib);
        DestroyWindow(probe);
        DeleteObject(pattern);
        DeleteObject(mono);
        pump(200);
    }
    SetSysColors(Marked, marked, saved);
    pump(500);
    /* The track above the thumb held again in the standard colours: the
       rows below the pointer to the thumb. */
    scrolled = CreateWindowExA(WS_EX_TOPMOST, "FrameScroll", "Scrolled", WS_OVERLAPPEDWINDOW | WS_VSCROLL | WS_VISIBLE, 40,
                               250, 300, 200, 0, 0, instance, 0);
    SetScrollRange(scrolled, SB_VERT, 0, 100, TRUE);
    SetScrollPos(scrolled, SB_VERT, 50, TRUE);
    SetForegroundWindow(scrolled);
    pump(1500);
    bar_rect(&bar);
    thumb_rect(&thumb);
    at.x = bar.right - 1, at.y = (bar.top + arrow + thumb.top) / 2;
    sample.left = bar.left, sample.right = bar.right, sample.top = bar.top + arrow, sample.bottom = at.y - 1;
    {
        RECT below;
        below.left = bar.left, below.right = bar.right - 1, below.top = at.y + 1, below.bottom = thumb.top;
        hold(SB_PAGEUP, at, 0, &sample, &below, "scroll.page.standard");
    }
    DestroyWindow(scrolled);
    scrolled = 0;
    pump(300);
    if (changed_depth)
    {
        ChangeDisplaySettingsA(0, 0);
        pump(1500);
    }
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
    DestroyWindow(framed);
    framed = 0;
    pump(300);
    scroll_bars(c.hInstance);
    put("done", "1");
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    CloseHandle(out);
    ExitProcess(0);
}
