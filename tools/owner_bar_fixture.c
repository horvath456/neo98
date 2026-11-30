/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * When a menu bar drawn by its owner gets WM_MEASUREITEM and WM_DRAWITEM
 * (tools/test_owner_bar_host.py, docs/FRAME-PAINT.md).
 *
 * Process A has a window in front with a menu bar of three owner-drawn
 * items (MF_OWNERDRAW; WM_MEASUREITEM measures with a window DC,
 * WM_DRAWITEM writes with DrawText, as shells that restyle menus do) and an
 * edit field it subclassed, with the focus. Its window procedure counts, for
 * each step:
 *
 *   m  WM_MEASUREITEM of the menu      d  WM_DRAWITEM of the menu
 *   n  WM_NCPAINT                      c  WM_NCCALCSIZE
 *   e  WM_NCPAINT of the edit field
 *
 * and writes "<round>.<step>=m d n c e", then, when the window heard any,
 * the order of its messages ("<round>.<step>.order=", M D P C and A1 A0 for
 * WM_NCACTIVATE) and the wParam of each WM_NCPAINT, 1 or the box of the
 * region in window coordinates ("<round>.<step>.ncpaint="). The steps, each
 * followed by 400 ms of reading messages:
 *
 *   idle         nothing (2 s), and how many messages A's loop read
 *                (idle.reads=)
 *   client       InvalidateRect of the client area, UpdateWindow
 *   frame        RedrawWindow RDW_FRAME|RDW_INVALIDATE|RDW_UPDATENOW
 *   caption      the same for the caption alone
 *   bar          the same for the menu bar alone
 *   drawmenubar  DrawMenuBar
 *   settext      SetWindowText of the window
 *   edittext     SetWindowText of the field
 *   type         a key typed into the field (keybd_event)
 *   hilite       HiliteMenuItem of the first item on, then off (unhilite)
 *   gray         EnableMenuItem of the third item, MF_GRAYED
 *   deact        SetForegroundWindow of a second window of A, which does
 *                not overlap the first; act: back
 *   cover        a popup of A shown without the activation over the menu
 *                bar; uncover: hidden again
 *   coverclient  the same over the client area only; uncoverclient
 *   move         SetWindowPos by 8 pixels
 *   narrow       SetWindowPos 40 pixels narrower; widen: back
 *   setmenu      SetMenu with a second owner-drawn menu of two items
 *
 * and otherpaint: 2.5 s while process H, a copy of A, paints a small window
 * of its own 40 times every 50 ms (and how many messages A read,
 * otherpaint.reads=), as a clock of a shell does.
 *
 * Round "plain" runs without other hooks, round "hook" after H set WH_CBT,
 * WH_CALLWNDPROC and WH_GETMESSAGE for the whole session out of OWNBARHK.DLL (tools/owner_bar_hook_fixture.c), which counts
 * per process what passes: "hook.passed=calls draws measures ncpaints gets"
 * over the steps of the round. "create=m d n c e" is the window's creation
 * and first show.
 *
 * Then Notepad, with the DLL in its "adopt" mode, which turns its menu bar
 * into owner-drawn items it draws itself and subclasses its edit field, as
 * a shell that restyles other programs does: what passes through Notepad's
 * hooks while it waits in front for 3 s (notepad.idle=), while A takes the
 * foreground (notepad.deact=) and gives it back (notepad.act=), and while H
 * paints its window (notepad.otherpaint=), as "calls
 * draws measures ncpaints gets", and the order of the frame's messages
 * (".order=", tools/owner_bar_hook_fixture.c).
 *
 * C:\OWNBAR\RESULT.TXT and COM1 get the lines, the last on COM1
 * "MEASURE_DONE"; when C:\OWNBAR\POSTDEA.EXE is there
 * (tools/post_deactivation_fixture.c) it is started at the end instead and
 * waited for, and it writes "MEASURE_DONE": the same programs measure the
 * real Windows under QEMU in one boot.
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
    char row[300];
    lstrcpynA(row, text, 290);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}
static LONG reads;
static void pump(DWORD milliseconds)
{
    MSG m;
    DWORD end = GetTickCount() + milliseconds;
    while ((int)(GetTickCount() - end) < 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            ++reads;
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        MsgWaitForMultipleObjects(0, 0, FALSE, 20, QS_ALLINPUT);
    }
}

typedef struct
{
    DWORD process;
    LONG calls, draws, measures, ncpaints, gets, cbts;
    LONG length;
    char log[244];
} Counts;
typedef struct
{
    LONG adopt;
    HHOOK cbt, call, get;
    Counts slot[16];
} Shared;
static Shared *shared;
static Counts *counts_of(DWORD process)
{
    int i;
    for (i = 0; i < 16; ++i)
        if (shared->slot[i].process == process) return &shared->slot[i];
    return 0;
}

/* ---- H: another process, its hooks and a window that keeps painting ---- */
static HWND ticker;
static int ticks;
static LRESULT CALLBACK h_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_APP + 1)
    {
        HMODULE dll = LoadLibraryA("C:\\OWNBAR\\OWNBARHK.DLL");
        if (!dll) return 0;
        shared->cbt = SetWindowsHookExA(WH_CBT, (HOOKPROC)GetProcAddress(dll, "OwnBarCbt@12"), dll, 0);
        shared->call = SetWindowsHookExA(WH_CALLWNDPROC, (HOOKPROC)GetProcAddress(dll, "OwnBarCall@12"), dll, 0);
        shared->get = SetWindowsHookExA(WH_GETMESSAGE, (HOOKPROC)GetProcAddress(dll, "OwnBarGet@12"), dll, 0);
        return 1;
    }
    if (message == WM_APP)
    {
        ticks = 0;
        SetTimer(ticker, 1, 50, 0);
        return 0;
    }
    if (message == WM_TIMER && w == ticker)
    {
        if (++ticks >= 40) KillTimer(ticker, 1);
        InvalidateRect(ticker, 0, TRUE);
        return 0;
    }
    if (message == WM_PAINT && w == ticker)
    {
        PAINTSTRUCT ps;
        char text[16];
        HDC dc = BeginPaint(w, &ps);
        wsprintfA(text, "%d", ticks);
        TextOutA(dc, 2, 2, text, lstrlenA(text));
        EndPaint(w, &ps);
        return 0;
    }
    if (message == WM_CLOSE && w != ticker)
    {
        DestroyWindow(w);
        return 0;
    }
    if (message == WM_DESTROY && w != ticker)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, message, wp, lp);
}
static void run_h(void)
{
    WNDCLASSA c;
    MSG m;
    HANDLE ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, "OwnBarHooked");
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = h_procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "OwnBarHooks";
    RegisterClassA(&c);
    CreateWindowExA(WS_EX_TOOLWINDOW, c.lpszClassName, "", WS_POPUP, 0, 0, 1, 1, 0, 0, c.hInstance, 0);
    ticker = CreateWindowExA(WS_EX_TOOLWINDOW, c.lpszClassName, "ticker", WS_POPUP | WS_BORDER, 700, 8, 60, 24, 0, 0,
                             c.hInstance, 0);
    ShowWindow(ticker, SW_SHOWNOACTIVATE);
    UpdateWindow(ticker);
    SetEvent(ready);
    while (GetMessageA(&m, 0, 0, 0) > 0)
        DispatchMessageA(&m);
    if (shared->get) UnhookWindowsHookEx(shared->get);
    if (shared->call) UnhookWindowsHookEx(shared->call);
    if (shared->cbt) UnhookWindowsHookEx(shared->cbt);
    ExitProcess(0);
}

/* ---- A ---- */
static HWND window, field, second, cover;
static WNDPROC field_original;
static LONG measures, draws, ncpaints, calcs, field_ncpaints;
static char order[200], regions[200];
static void add(char *to, const char *text)
{
    if (lstrlenA(to) + lstrlenA(text) < 190)
        lstrcatA(to, text);
}
static const char *names[] = {"File", "Edit", "Help", "One", "Two"};

static LRESULT CALLBACK field_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_NCPAINT) ++field_ncpaints;
    return CallWindowProcA(field_original, w, message, wp, lp);
}
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    /* The first window of the class is the one with the menu bar; it
       measures the bar while CreateWindowEx makes it. */
    if (!window && message == WM_NCCREATE)
        window = w;
    if (w == window && message == WM_MEASUREITEM && ((MEASUREITEMSTRUCT *)lp)->CtlType == ODT_MENU)
    {
        MEASUREITEMSTRUCT *m = (MEASUREITEMSTRUCT *)lp;
        HDC dc = GetDC(w);
        SIZE size;
        const char *text = names[m->itemData % 5];
        GetTextExtentPoint32A(dc, text, lstrlenA(text), &size);
        ReleaseDC(w, dc);
        ++measures;
        add(order, "M");
        m->itemWidth = size.cx + 12;
        m->itemHeight = 17;
        return TRUE;
    }
    if (w == window && message == WM_DRAWITEM && ((DRAWITEMSTRUCT *)lp)->CtlType == ODT_MENU)
    {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp;
        ++draws;
        add(order, "D");
        FillRect(d->hDC, &d->rcItem, (HBRUSH)(d->itemState & ODS_SELECTED ? COLOR_HIGHLIGHT + 1 : COLOR_MENU + 1));
        SetBkMode(d->hDC, TRANSPARENT);
        DrawTextA(d->hDC, names[d->itemData % 5], -1, &d->rcItem, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        return TRUE;
    }
    if (w == window && message == WM_NCPAINT)
    {
        RECT box, r;
        char text[40];
        ++ncpaints;
        add(order, "P");
        GetWindowRect(w, &r);
        if (wp == 1 || !GetRgnBox((HRGN)wp, &box))
            lstrcpyA(text, " 1");
        else
            wsprintfA(text, " %d,%d,%d,%d", box.left - r.left, box.top - r.top, box.right - r.left, box.bottom - r.top);
        add(regions, text);
    }
    if (w == window && message == WM_NCACTIVATE)
        add(order, wp ? "A1" : "A0");
    if (w == window && message == WM_NCCALCSIZE)
    {
        ++calcs;
        add(order, "C");
    }
    return DefWindowProcA(w, message, wp, lp);
}
static void zero(void)
{
    measures = draws = ncpaints = calcs = field_ncpaints = 0;
    order[0] = regions[0] = 0;
}
static void report(const char *round, const char *step)
{
    char text[300];
    wsprintfA(text, "%s.%s=%d %d %d %d %d", round, step, (int)measures, (int)draws, (int)ncpaints, (int)calcs,
              (int)field_ncpaints);
    line(text);
    if (order[0])
    {
        wsprintfA(text, "%s.%s.order=%s", round, step, order);
        line(text);
    }
    if (regions[0])
    {
        wsprintfA(text, "%s.%s.ncpaint=%s", round, step, regions + 1);
        line(text);
    }
    zero();
}
static void front(HWND h)
{
    int tries, steady;
    for (tries = 0, steady = 0; tries < 960 && steady < 3; ++tries)
    {
        HWND now = GetForegroundWindow();
        if (now == h)
        {
            ++steady;
            pump(300);
            continue;
        }
        steady = 0;
        if (now && GetWindowThreadProcessId(now, 0) != GetCurrentThreadId())
        {
            DWORD other = GetWindowThreadProcessId(now, 0);
            AttachThreadInput(GetCurrentThreadId(), other, TRUE);
            SetForegroundWindow(h);
            AttachThreadInput(GetCurrentThreadId(), other, FALSE);
        }
        else
            SetForegroundWindow(h);
        pump(300);
    }
}
static void redraw_part(int top, int bottom)
{
    /* top and bottom in window coordinates, the rectangle in client ones */
    RECT r, c;
    POINT origin = {0, 0};
    GetWindowRect(window, &r);
    ClientToScreen(window, &origin);
    GetClientRect(window, &c);
    c.left = r.left - origin.x;
    c.right = r.right - origin.x;
    c.top = r.top + top - origin.y;
    c.bottom = r.top + bottom - origin.y;
    RedrawWindow(window, &c, 0, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
}
static HMENU bar_menu(int first, int count)
{
    HMENU menu = CreateMenu();
    int i;
    for (i = 0; i < count; ++i)
        AppendMenuA(menu, MF_OWNERDRAW, 1 + first + i, (LPCSTR)(first + i));
    return menu;
}
static void steps(const char *round)
{
    char text[200];
    RECT r;
    POINT origin = {0, 0};
    int caption_bottom, bar_top, bar_bottom;
    MSG m;
    front(window);
    SetFocus(field);
    pump(600);
    zero();
    reads = 0;
    pump(2000);
    wsprintfA(text, "%s.idle.reads=%d", round, (int)reads);
    report(round, "idle");
    line(text);
    reads = 0;
    PostMessageA(FindWindowA("OwnBarHooks", ""), WM_APP, 0, 0);
    pump(2500);
    wsprintfA(text, "%s.otherpaint.reads=%d", round, (int)reads);
    report(round, "otherpaint");
    line(text);
    InvalidateRect(window, 0, TRUE);
    UpdateWindow(window);
    pump(400);
    report(round, "client");
    RedrawWindow(window, 0, 0, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
    pump(400);
    report(round, "frame");
    GetWindowRect(window, &r);
    ClientToScreen(window, &origin);
    caption_bottom = GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CYCAPTION) - 1;
    bar_bottom = origin.y - r.top;
    bar_top = bar_bottom - GetSystemMetrics(SM_CYMENU);
    redraw_part(2, caption_bottom - 1);
    pump(400);
    report(round, "caption");
    redraw_part(bar_top + 2, bar_bottom - 2);
    pump(400);
    report(round, "bar");
    DrawMenuBar(window);
    pump(400);
    report(round, "drawmenubar");
    SetWindowTextA(window, round);
    pump(400);
    report(round, "settext");
    SetWindowTextA(field, round);
    pump(400);
    report(round, "edittext");
    keybd_event('X', 0x2d, 0, 0);
    keybd_event('X', 0x2d, KEYEVENTF_KEYUP, 0);
    pump(400);
    report(round, "type");
    HiliteMenuItem(window, GetMenu(window), 0, MF_BYPOSITION | MF_HILITE);
    pump(400);
    report(round, "hilite");
    HiliteMenuItem(window, GetMenu(window), 0, MF_BYPOSITION | MF_UNHILITE);
    pump(400);
    report(round, "unhilite");
    EnableMenuItem(GetMenu(window), 2, MF_BYPOSITION | MF_GRAYED);
    pump(400);
    report(round, "gray");
    EnableMenuItem(GetMenu(window), 2, MF_BYPOSITION | MF_ENABLED);
    SetForegroundWindow(second);
    pump(400);
    report(round, "deact");
    SetForegroundWindow(window);
    pump(400);
    report(round, "act");
    GetWindowRect(window, &r);
    SetWindowPos(cover, HWND_TOP, r.left + 60, r.top + bar_top - 6, 120, 30, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    pump(400);
    report(round, "cover");
    ShowWindow(cover, SW_HIDE);
    pump(400);
    report(round, "uncover");
    SetWindowPos(cover, HWND_TOP, r.left + 60, r.bottom - 50, 120, 30, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    pump(400);
    report(round, "coverclient");
    ShowWindow(cover, SW_HIDE);
    pump(400);
    report(round, "uncoverclient");
    SetWindowPos(window, 0, r.left + 8, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    pump(400);
    report(round, "move");
    SetWindowPos(window, 0, 0, 0, r.right - r.left - 40, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    pump(400);
    report(round, "narrow");
    SetWindowPos(window, 0, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
    pump(400);
    report(round, "widen");
    {
        HMENU old = GetMenu(window);
        SetMenu(window, bar_menu(3, 2));
        pump(400);
        report(round, "setmenu");
        DestroyMenu(GetMenu(window));
        SetMenu(window, old);
        pump(400);
        zero();
    }
    while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        DispatchMessageA(&m);
}
static void passed(const char *name, Counts *c, const Counts *before)
{
    char text[400];
    if (!c)
    {
        wsprintfA(text, "%s=none", name);
        line(text);
        return;
    }
    wsprintfA(text, "%s=%d %d %d %d %d", name, (int)(c->calls - before->calls), (int)(c->draws - before->draws),
              (int)(c->measures - before->measures), (int)(c->ncpaints - before->ncpaints),
              (int)(c->gets - before->gets));
    line(text);
    if (c->length > before->length)
    {
        wsprintfA(text, "%s.order=", name);
        lstrcpynA(text + lstrlenA(text), c->log + before->length, c->length - before->length + 1);
        line(text);
    }
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    STARTUPINFOA start;
    PROCESS_INFORMATION hooks, chained;
    char command[MAX_PATH + 8], text[200];
    const char *p, *chain = "C:\\OWNBAR\\POSTDEA.EXE";
    HANDLE hooked, map;
    Counts before, *mine;
    DWORD old_timeout = 0;
    int i;
    map = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Shared), "OwnBarCounts");
    shared = map ? (Shared *)MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, sizeof(Shared)) : 0;
    for (p = GetCommandLineA(); *p; ++p)
    {
        if (!lstrcmpA(p, " h") && shared)
            run_h();
    }
    if (GetFileAttributesA(chain) == 0xffffffff)
        chain = 0;
    CreateDirectoryA("C:\\OWNBAR", 0);
    out = CreateFileA("C:\\OWNBAR\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (!shared)
    {
        line("mapping=0");
        goto end;
    }
    /* SetForegroundWindow of A's own windows in every step, whoever had the
       last input (Windows 98; Windows 95 has no lock). */
    SystemParametersInfoA(0x2000, 0, &old_timeout, 0);
    SystemParametersInfoA(0x2001, 0, 0, 0);
    hooked = CreateEventA(0, TRUE, FALSE, "OwnBarHooked");
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "OwnBarA";
    RegisterClassA(&c);
    zero();
    CreateWindowExA(0, c.lpszClassName, "A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 360, 240, 0, bar_menu(0, 3),
                    c.hInstance, 0);
    UpdateWindow(window);
    report("first", "create");
    field = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "text", WS_CHILD | WS_VISIBLE, 10, 10, 200, 24, window, 0,
                            c.hInstance, 0);
    field_original = (WNDPROC)SetWindowLongA(field, GWL_WNDPROC, (LONG)field_procedure);
    second = CreateWindowExA(0, c.lpszClassName, "second", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 450, 340, 200, 120, 0, 0,
                             c.hInstance, 0);
    cover = CreateWindowExA(WS_EX_TOOLWINDOW, c.lpszClassName, "", WS_POPUP | WS_BORDER, 0, 0, 120, 30, window, 0,
                            c.hInstance, 0);
    ZeroMemory(&start, sizeof start);
    start.cb = sizeof start;
    GetModuleFileNameA(0, command, MAX_PATH);
    lstrcatA(command, " h");
    if (!CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &start, &hooks))
    {
        line("other=0");
        goto end;
    }
    WaitForSingleObject(hooked, 10000);
    steps("plain");
    SendMessageA(FindWindowA("OwnBarHooks", ""), WM_APP + 1, 0, 0);
    wsprintfA(text, "hooks=%d,%d,%d", shared->cbt != 0, shared->call != 0, shared->get != 0);
    line(text);
    /* The DLL comes into A with the next message a hook sees. */
    for (i = 0; i < 50 && !counts_of(GetCurrentProcessId()); ++i)
    {
        PostMessageA(window, WM_NULL, 0, 0);
        pump(100);
    }
    mine = counts_of(GetCurrentProcessId());
    wsprintfA(text, "hook.loaded=%d", mine != 0);
    line(text);
    ZeroMemory(&before, sizeof before);
    if (mine) before = *mine;
    steps("hook");
    passed("hook.passed", mine, &before);

    /* Notepad with its menu bar drawn by the DLL. */
    shared->adopt = 1;
    {
        HWND notepad = 0;
        DWORD process = 0;
        Counts *theirs = 0;
        WinExec("NOTEPAD.EXE", SW_SHOWNORMAL);
        for (i = 0; i < 100 && !notepad; ++i)
        {
            pump(100);
            notepad = FindWindowA("Notepad", 0);
        }
        if (notepad)
        {
            front(notepad);
            pump(1500);
            GetWindowThreadProcessId(notepad, &process);
            theirs = counts_of(process);
        }
        wsprintfA(text, "notepad=%d,%d", notepad != 0, theirs != 0);
        line(text);
        if (theirs)
        {
            before = *theirs;
            pump(3000);
            passed("notepad.idle", theirs, &before);
            before = *theirs;
            PostMessageA(FindWindowA("OwnBarHooks", ""), WM_APP, 0, 0);
            pump(2500);
            passed("notepad.otherpaint", theirs, &before);
            before = *theirs;
            SetForegroundWindow(window);
            pump(600);
            passed("notepad.deact", theirs, &before);
            before = *theirs;
            SetForegroundWindow(notepad);
            pump(600);
            passed("notepad.act", theirs, &before);
        }
        if (notepad)
        {
            PostMessageA(notepad, WM_CLOSE, 0, 0);
            pump(1000);
        }
    }
    shared->adopt = 0;
    PostMessageA(FindWindowA("OwnBarHooks", ""), WM_CLOSE, 0, 0);
    WaitForSingleObject(hooks.hProcess, 5000);
    CloseHandle(hooks.hProcess);
    CloseHandle(hooks.hThread);
    SystemParametersInfoA(0x2001, 0, (void *)old_timeout, 0);
end:
    line("done=1");
    DestroyWindow(cover);
    DestroyWindow(second);
    DestroyWindow(window);
    if (serial != INVALID_HANDLE_VALUE) CloseHandle(serial);
    serial = INVALID_HANDLE_VALUE;
    if (chain)
    {
        ZeroMemory(&start, sizeof start);
        start.cb = sizeof start;
        lstrcpynA(command, chain, MAX_PATH);
        if (CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &start, &chained))
            WaitForSingleObject(chained.hProcess, 600000);
    }
    else
    {
        serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
        if (serial != INVALID_HANDLE_VALUE)
        {
            DWORD n;
            WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
        }
    }
    CloseHandle(out);
    ExitProcess(0);
}
