/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The WM_NCPAINT of SetWindowPos, the children of a resized window and what
 * an idle window with a caret reads (tools/test_frame_region_host.py,
 * docs/FRAME-PAINT.md).
 *
 * Part "pos": window A (360 by 240 at 100,100, a menu bar, no CS_HREDRAW)
 * writes for each step "pos.<step>=<regions>": the wParam of each
 * WM_NCPAINT it heard, 1 or the box of the region in window coordinates
 * (of the window after the step), with "/x" for a complex region and "+"
 * or "-" for each probe point the step names (in the region or not). The
 * steps:
 *
 *   framechanged  SetWindowPos SWP_FRAMECHANGED
 *   drawmenubar   DrawMenuBar
 *   narrow        40 pixels narrower; widen back
 *   narrowleft    the left edge 40 pixels in; widenleft back
 *   grow          40 pixels wider and taller; shrink back
 *   cover.*       popup B of A's thread over A's right part: framechanged,
 *                 narrow, widen with probes under B and outside it, then
 *                 uncover (B hidden)
 *   top.same      B over A, SetWindowPos(A, HWND_TOP, SWP_NOACTIVATE)
 *   top.other     the same with a window of a second thread over A
 *   fore.self     that window in front, A's thread SetForegroundWindow(A)
 *   fore.remote   the same, the second thread calls SetForegroundWindow(A)
 *   offscreen     A moved 50 pixels left of the screen, SWP_FRAMECHANGED
 *
 * Part "kids": four parents (plain; CS_HREDRAW|CS_VREDRAW; WS_CLIPCHILDREN;
 * both) with child K inside and K2 across the right edge of the client
 * area, each with WS_BORDER; for "narrow" (40 pixels) and "widen" back:
 * "kids.<parent>.<step>=Kn Kp K2n K2p Pn Pp", the WM_NCPAINT and WM_PAINT
 * of K, K2 and the parent.
 *
 * Part "idle": a window with the focus in an edit field (edit), on itself
 * with a caret of CreateCaret shown (caret), not shown (hidden), without a
 * caret (none): for 2 s, what a PeekMessage loop reads,
 * "idle.<case>=<count>:<message>/<wParam>/<window>,..." (window E the
 * field, W the window, 0 none), the same message and wParam counted once;
 * idle.filter= what PeekMessage with the range WM_TIMER alone and with
 * 118h alone reads in 2 s with the field focused, and blink.dispatch= /
 * blink.read= how often the pixel under the caret changed in 2 s while
 * the loop dispatches what it reads, and while it only reads.
 *
 * C:\FRAMEREG\RESULT.TXT and COM1 get the lines, the last on COM1
 * "MEASURE_DONE"; when C:\WPCLOSE\WPCLOSE.EXE is there
 * (tools/wordpad_close_fixture.c) it is started at the end instead and
 * waited for, and it writes "MEASURE_DONE": both measure the real Windows
 * under QEMU in one boot.
 */
#include <windows.h>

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

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[400];
    lstrcpynA(row, text, 396);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}
static void pump(DWORD milliseconds)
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
static void add(char *to, const char *text)
{
    if (lstrlenA(to) + lstrlenA(text) < 300)
        lstrcatA(to, text);
}

/* Windows' welcome box shows over the place of the windows at the first
   logon: closed, and waited for. */
static void clear_screen(void)
{
    int tries;
    HWND welcome;
    for (tries = 0; tries < 300; ++tries)
    {
        welcome = FindWindowA(0, "Welcome to Windows 98");
        if (!welcome)
            welcome = FindWindowA(0, "Welcome to Windows 95");
        if (!welcome)
            welcome = FindWindowA(0, "Welcome");
        if (!welcome || !IsWindowVisible(welcome))
        {
            if (tries > 25)
                break;
        }
        else
            PostMessageA(welcome, WM_CLOSE, 0, 0);
        pump(200);
    }
}
static HWND over_of;
static char over[200];
static BOOL CALLBACK overlapping(HWND w, LPARAM unused)
{
    RECT r, mine, both;
    char title[40];
    (void)unused;
    if (w == over_of)
        return FALSE; /* the windows above it come first */
    if (!IsWindowVisible(w))
        return TRUE;
    GetWindowRect(w, &r);
    GetWindowRect(over_of, &mine);
    if (IntersectRect(&both, &r, &mine))
    {
        GetWindowTextA(w, title, sizeof title);
        if (lstrlenA(over) + lstrlenA(title) < 180)
        {
            lstrcatA(over, "[");
            lstrcatA(over, title);
            lstrcatA(over, "]");
        }
    }
    return TRUE;
}
static void above(const char *name, HWND w)
{
    char text[260];
    over_of = w;
    over[0] = 0;
    EnumWindows(overlapping, 0);
    wsprintfA(text, "%s=%s", name, over[0] ? over : "none");
    line(text);
}

/* ---- part pos ---- */
static HWND a, b, other;
static char regions[320];
static POINT probes[2];
static int probe_count;
static LRESULT CALLBACK a_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (w == a && message == WM_NCPAINT)
    {
        char text[60];
        RECT box, r;
        int i;
        if (wp == 1)
            lstrcpyA(text, " 1");
        else
        {
            int kind = GetRgnBox((HRGN)wp, &box);
            /* the window as it is when the step is over */
            text[0] = 0;
            GetWindowRect(w, &r);
            if (kind == NULLREGION || kind == ERROR)
                wsprintfA(text, " empty%d", kind);
            else
                wsprintfA(text, " %d,%d,%d,%d%s", box.left - r.left, box.top - r.top, box.right - r.left,
                          box.bottom - r.top, kind == COMPLEXREGION ? "/x" : "");
            for (i = 0; i < probe_count; ++i)
                add(text, PtInRegion((HRGN)wp, probes[i].x, probes[i].y) ? "+" : "-");
        }
        add(regions, text);
    }
    return DefWindowProcA(w, message, wp, lp);
}
static void report(const char *step)
{
    char text[400];
    wsprintfA(text, "pos.%s=%s", step, regions[0] ? regions + 1 : "none");
    line(text);
    regions[0] = 0;
}
static void step_pos(const char *name, int x, int y, int cx, int cy, UINT flags)
{
    regions[0] = 0;
    SetWindowPos(a, 0, x, y, cx, cy, flags | SWP_NOZORDER | SWP_NOACTIVATE);
    pump(400);
    report(name);
}
static void probe(int count, int x0, int y0, int x1, int y1)
{
    probe_count = count;
    probes[0].x = x0;
    probes[0].y = y0;
    probes[1].x = x1;
    probes[1].y = y1;
}
static void front(HWND h)
{
    int tries;
    for (tries = 0; tries < 20 && GetForegroundWindow() != h; ++tries)
    {
        HWND now = GetForegroundWindow();
        DWORD them = now ? GetWindowThreadProcessId(now, 0) : 0;
        if (them && them != GetCurrentThreadId())
            AttachThreadInput(GetCurrentThreadId(), them, TRUE);
        SetForegroundWindow(h);
        if (them && them != GetCurrentThreadId())
            AttachThreadInput(GetCurrentThreadId(), them, FALSE);
        pump(200);
    }
}

static HANDLE other_ready;
static LRESULT CALLBACK other_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_APP)
    {
        SetForegroundWindow((HWND)wp);
        return 0;
    }
    return DefWindowProcA(w, message, wp, lp);
}
static DWORD WINAPI other_thread(void *unused)
{
    MSG m;
    (void)unused;
    other = CreateWindowExA(0, "FrameRegionOther", "Other", WS_OVERLAPPEDWINDOW, 380, 140, 200, 160, 0, 0,
                            GetModuleHandleA(0), 0);
    SetEvent(other_ready);
    while (GetMessageA(&m, 0, 0, 0) > 0)
        DispatchMessageA(&m);
    return 0;
}

static void part_pos(void)
{
    WNDCLASSA c;
    HMENU menu = CreateMenu(), second_menu = CreateMenu();
    DWORD id;
    AppendMenuA(menu, MF_STRING, 1, "File");
    AppendMenuA(menu, MF_STRING, 2, "Edit");
    AppendMenuA(second_menu, MF_STRING, 3, "One");
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = a_procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    c.lpszClassName = "FrameRegionA";
    RegisterClassA(&c);
    c.lpfnWndProc = DefWindowProcA;
    c.lpszClassName = "FrameRegionB";
    RegisterClassA(&c);
    c.lpfnWndProc = other_procedure;
    c.lpszClassName = "FrameRegionOther";
    RegisterClassA(&c);
    a = CreateWindowExA(0, "FrameRegionA", "A", WS_OVERLAPPEDWINDOW, 100, 100, 360, 240, 0, menu, c.hInstance, 0);
    b = CreateWindowExA(WS_EX_TOOLWINDOW, "FrameRegionB", "", WS_POPUP | WS_BORDER, 360, 150, 150, 100, 0, 0,
                        c.hInstance, 0);
    ShowWindow(a, SW_SHOW);
    front(a);
    pump(600);
    above("pos.above", a);
    probe(0, 0, 0, 0, 0);
    regions[0] = 0;
    step_pos("framechanged", 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
    DrawMenuBar(a);
    pump(400);
    report("drawmenubar");
    step_pos("narrow", 0, 0, 320, 240, SWP_NOMOVE);
    step_pos("widen", 0, 0, 360, 240, SWP_NOMOVE);
    step_pos("narrowleft", 140, 100, 320, 240, 0);
    step_pos("widenleft", 100, 100, 360, 240, 0);
    step_pos("grow", 0, 0, 400, 280, SWP_NOMOVE);
    step_pos("shrink", 0, 0, 360, 240, SWP_NOMOVE);
    SetMenu(a, second_menu);
    pump(400);
    report("setmenu");
    SetMenu(a, menu);
    pump(400);
    regions[0] = 0;
    /* B over A's right part: 360..510 by 150..250 on the screen */
    SetWindowPos(b, HWND_TOP, 360, 150, 150, 100, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    pump(400);
    regions[0] = 0;
    probe(2, 400, 200, 150, 200);
    step_pos("cover.framechanged", 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
    step_pos("cover.narrow", 0, 0, 320, 240, SWP_NOMOVE);
    step_pos("cover.widen", 0, 0, 360, 240, SWP_NOMOVE);
    probe(2, 400, 200, 150, 200);
    ShowWindow(b, SW_HIDE);
    pump(400);
    report("uncover");
    /* top: B shown over A, then A to the top */
    SetWindowPos(b, HWND_TOP, 360, 150, 150, 100, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    pump(400);
    regions[0] = 0;
    SetWindowPos(a, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    pump(400);
    report("top.same");
    ShowWindow(b, SW_HIDE);
    pump(300);
    other_ready = CreateEventA(0, TRUE, FALSE, 0);
    CreateThread(0, 0, other_thread, 0, 0, &id);
    WaitForSingleObject(other_ready, 5000);
    SetWindowPos(other, HWND_TOP, 380, 140, 200, 160, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    pump(500);
    regions[0] = 0;
    probe(2, 420, 200, 150, 200);
    SetWindowPos(a, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    pump(400);
    report("top.other");
    front(other);
    pump(400);
    regions[0] = 0;
    SetForegroundWindow(a);
    pump(500);
    report("fore.self");
    front(other);
    pump(400);
    regions[0] = 0;
    PostMessageA(other, WM_APP, (WPARAM)a, 0);
    pump(600);
    report("fore.remote");
    ShowWindow(other, SW_HIDE);
    pump(400);
    front(a);
    pump(300);
    probe(0, 0, 0, 0, 0);
    SetWindowPos(a, 0, -50, 100, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    pump(400);
    regions[0] = 0;
    probe(2, -20, 200, 20, 200);
    step_pos("offscreen", 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
    probe(0, 0, 0, 0, 0);
    PostMessageA(other, WM_CLOSE, 0, 0);
    DestroyWindow(a);
    DestroyWindow(b);
    pump(400);
}

/* ---- part kids ---- */
static HWND parent, kid, kid2;
static LONG counts[6];
static LRESULT CALLBACK kid_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    int base = w == kid ? 0 : w == kid2 ? 2 : w == parent ? 4 : -1;
    if (base >= 0 && message == WM_NCPAINT)
        ++counts[base];
    if (base >= 0 && message == WM_PAINT)
        ++counts[base + 1];
    return DefWindowProcA(w, message, wp, lp);
}
static void kids_report(const char *name, const char *step)
{
    char text[200];
    wsprintfA(text, "kids.%s.%s=%d %d %d %d %d %d", name, step, (int)counts[0], (int)counts[1], (int)counts[2],
              (int)counts[3], (int)counts[4], (int)counts[5]);
    line(text);
    ZeroMemory(counts, sizeof counts);
}
static void part_kids(void)
{
    static const struct
    {
        const char *name;
        UINT style;
        DWORD window;
    } parents[] = {
        {"plain", 0, 0},
        {"redraw", CS_HREDRAW | CS_VREDRAW, 0},
        {"clip", 0, WS_CLIPCHILDREN},
        {"redrawclip", CS_HREDRAW | CS_VREDRAW, WS_CLIPCHILDREN},
    };
    WNDCLASSA c;
    unsigned i;
    char name[40];
    RECT client;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = kid_procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    c.lpszClassName = "FrameRegionKid";
    RegisterClassA(&c);
    for (i = 0; i < 4; ++i)
    {
        wsprintfA(name, "FrameRegionParent%u", i);
        c.style = parents[i].style;
        c.lpszClassName = name;
        RegisterClassA(&c);
        parent = CreateWindowExA(0, name, parents[i].name, WS_OVERLAPPEDWINDOW | parents[i].window, 100, 100, 360, 240,
                                 0, 0, c.hInstance, 0);
        GetClientRect(parent, &client);
        kid = CreateWindowExA(0, "FrameRegionKid", "", WS_CHILD | WS_VISIBLE | WS_BORDER, 10, 10, 100, 60, parent, 0,
                              c.hInstance, 0);
        kid2 = CreateWindowExA(0, "FrameRegionKid", "", WS_CHILD | WS_VISIBLE | WS_BORDER, client.right - 60, 10, 100,
                               60, parent, 0, c.hInstance, 0);
        ShowWindow(parent, SW_SHOW);
        front(parent);
        pump(500);
        ZeroMemory(counts, sizeof counts);
        SetWindowPos(parent, 0, 0, 0, 320, 240, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        pump(400);
        kids_report(parents[i].name, "narrow");
        SetWindowPos(parent, 0, 0, 0, 360, 240, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        pump(400);
        kids_report(parents[i].name, "widen");
        DestroyWindow(parent);
        pump(300);
    }
}

/* ---- part idle ---- */
static HWND idle_window, field;
typedef struct
{
    UINT message;
    WPARAM wp;
    LPARAM lp;
    char who;
    int count;
} Seen;
static char who(HWND h)
{
    return !h ? '0' : h == field ? 'E' : h == idle_window ? 'W' : 'O';
}
static void hear(const char *name, int dispatch, UINT first, UINT last, int sample)
{
    Seen seen[12];
    int kinds = 0, total = 0, changes = 0, i, gaps = 0;
    DWORD previous = 0, gap[4];
    COLORREF before = CLR_INVALID;
    char text[400], part[60];
    MSG m;
    DWORD end = GetTickCount() + 2000;
    while ((int)(GetTickCount() - end) < 0)
    {
        while (PeekMessageA(&m, 0, first, last, PM_REMOVE))
        {
            ++total;
            if (m.message == 0x118 && previous && gaps < 4)
                gap[gaps++] = m.time - previous;
            if (m.message == 0x118)
                previous = m.time;
            for (i = 0; i < kinds; ++i)
                if (seen[i].message == m.message && seen[i].wp == m.wParam && seen[i].who == who(m.hwnd))
                    break;
            if (i == kinds && kinds < 12)
            {
                seen[kinds].message = m.message;
                seen[kinds].wp = m.wParam;
                seen[kinds].lp = m.lParam;
                seen[kinds].who = who(m.hwnd);
                seen[kinds++].count = 0;
            }
            if (i < kinds)
                ++seen[i].count;
            if (dispatch)
            {
                TranslateMessage(&m);
                DispatchMessageA(&m);
            }
        }
        if (sample)
        {
            POINT p;
            HWND focus = GetFocus();
            HDC dc = GetDC(focus);
            COLORREF now;
            GetCaretPos(&p);
            now = GetPixel(dc, p.x, p.y + 2);
            ReleaseDC(focus, dc);
            if (before != CLR_INVALID && now != before)
                ++changes;
            before = now;
        }
        MsgWaitForMultipleObjects(0, 0, FALSE, 20, QS_ALLINPUT);
    }
    if (sample)
        wsprintfA(text, "%s=%d", name, changes);
    else
    {
        wsprintfA(text, "%s=%d:", name, total);
        for (i = 0; i < kinds; ++i)
        {
            wsprintfA(part, "%s%X/%X/%c*%d", i ? "," : "", seen[i].message, (unsigned)seen[i].wp, seen[i].who,
                      seen[i].count);
            add(text, part);
            if (seen[i].message == 0x118)
            {
                wsprintfA(part, "/lp%s", seen[i].lp ? "set" : "0");
                add(text, part);
            }
        }
        for (i = 0; i < gaps; ++i)
        {
            wsprintfA(part, "%s%u", i ? "," : " gaps=", (unsigned)gap[i]);
            add(text, part);
        }
    }
    line(text);
}
static void part_idle(void)
{
    WNDCLASSA c;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    c.lpszClassName = "FrameRegionIdle";
    RegisterClassA(&c);
    idle_window = CreateWindowExA(0, "FrameRegionIdle", "Idle", WS_OVERLAPPEDWINDOW, 100, 100, 360, 240, 0, 0,
                                  c.hInstance, 0);
    field = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "text", WS_CHILD | WS_VISIBLE, 10, 10, 200, 24, idle_window, 0,
                            c.hInstance, 0);
    ShowWindow(idle_window, SW_SHOW);
    front(idle_window);
    SetFocus(field);
    SendMessageA(field, EM_SETSEL, 4, 4);
    pump(800);
    hear("idle.edit", 1, 0, 0, 0);
    hear("idle.filter.timer", 1, WM_TIMER, WM_TIMER, 0);
    hear("idle.filter.118", 1, 0x118, 0x118, 0);
    pump(300);
    hear("blink.dispatch", 1, 0, 0, 1);
    hear("blink.read", 0, 0, 0, 1);
    pump(300);
    SetFocus(idle_window);
    pump(300);
    hear("idle.none", 1, 0, 0, 0);
    CreateCaret(idle_window, 0, 2, 16);
    SetCaretPos(40, 40);
    pump(300);
    hear("idle.hidden", 1, 0, 0, 0);
    ShowCaret(idle_window);
    pump(300);
    hear("idle.caret", 1, 0, 0, 0);
    DestroyCaret();
    DestroyWindow(idle_window);
    pump(300);
}

void mainCRTStartup(void)
{
    DWORD n;
    HANDLE marker;
    CreateDirectoryA("C:\\FRAMEREG", 0);
    out = CreateFileA("C:\\FRAMEREG\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    SystemParametersInfoA(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, 0, 0);
    clear_screen();
    line("start=1");
    part_pos();
    part_kids();
    part_idle();
    line("done=1");
    CloseHandle(out);
    marker = CreateFileA("C:\\FRAMEREG\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    CloseHandle(marker);
    if (GetFileAttributesA("C:\\WPCLOSE\\WPCLOSE.EXE") != INVALID_FILE_ATTRIBUTES)
    {
        STARTUPINFOA start;
        PROCESS_INFORMATION process;
        char command[] = "C:\\WPCLOSE\\WPCLOSE.EXE";
        if (serial != INVALID_HANDLE_VALUE)
            CloseHandle(serial);
        ZeroMemory(&start, sizeof start);
        start.cb = sizeof start;
        if (CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &start, &process))
            WaitForSingleObject(process.hProcess, INFINITE);
        ExitProcess(0);
    }
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    ExitProcess(0);
}
