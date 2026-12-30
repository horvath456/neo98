/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The hook types of SetWindowsHookEx and what three of them do
 * (tools/test_hook_types_host.py).
 *
 * types      SetWindowsHookExA for every type from -1 to 14 for the
 *            program's thread, and the journal types for all threads with
 *            the program's module: the handle (made or 0) and the error.
 * ret        WH_CALLWNDPROC and WH_CALLWNDPROCRET together on one window:
 *            the order of the two hooks and the window procedure for a
 *            SendMessage of the thread, the code and wParam of each hook,
 *            the CWPRETSTRUCT the second one gets, the answer SendMessage
 *            gives after the hook wrote another lResult into it; a message
 *            posted and dispatched, one called by CallWindowProc, one sent
 *            by a second thread; the messages of CreateWindowEx and the
 *            WM_INITDIALOG of a dialog, whose caption the hook changes
 *            (as Windows Media Player's control names its property frame).
 * shell      WH_SHELL for the thread: the codes and windows it gets while a
 *            window of the top level is made, shown, activated and
 *            destroyed.
 * record     WH_JOURNALRECORD for all threads: the events it gets for a
 *            key and a mouse movement made with keybd_event and mouse_event.
 * playback   WH_JOURNALPLAYBACK for all threads: the order of HC_GETNEXT
 *            and HC_SKIP, and the keys and characters an edit control gets
 *            for an "A" and a "b" played back.
 * record2    the events of a click and of the extended Right key; which
 *            thread runs a record hook while the thread that set it waits
 *            for an event and another thread reads the input
 *            (record.thread), the same for playback (playback.thread), and
 *            a click played back on a button (playback.mouse).
 * input      WH_KEYBOARD and WH_MOUSE of the thread for messages posted by
 *            the thread, by a second thread and by another process (the
 *            program started again with "receiver", whose trace comes in
 *            C:\HOOKTYPE\RECEIVE.TXT), and for keybd_event, mouse_event and
 *            SendInput.
 * spi        SystemParametersInfoA 2000h to 2005h.
 * format     FormatMessageA with a line width and with flags it does not
 *            know.
 * nodata     a list box with LBS_NODATA.
 *
 * Every line goes into C:\HOOKTYPE\RESULT.TXT and to COM1, the last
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
int memcmp(const void *a, const void *b, unsigned n)
{
    const unsigned char *p = a, *q = b;
    for (; n; --n, ++p, ++q)
        if (*p != *q)
            return *p - *q;
    return 0;
}
void *memcpy(void *to, const void *from, unsigned n)
{
    unsigned char *q = to;
    const unsigned char *p = from;
    while (n--)
        *q++ = *p++;
    return to;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void put(const char *s)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}
static char line[1024];
static void addf(const char *format, ...)
{
    char piece[512];
    va_list list;
    va_start(list, format);
    wvsprintfA(piece, format, list);
    va_end(list);
    if (lstrlenA(line) + lstrlenA(piece) < (int)sizeof line - 3)
        lstrcatA(line, piece);
}
static void flush(void)
{
    lstrcatA(line, "\r\n");
    put(line);
    line[0] = 0;
}

static void pump(DWORD ms)
{
    const DWORD end = GetTickCount() + ms;
    MSG m;
    while ((int)(end - GetTickCount()) > 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        MsgWaitForMultipleObjects(0, 0, FALSE, 10, QS_ALLINPUT);
    }
}

static HINSTANCE instance;
static LRESULT CALLBACK nothing(int code, WPARAM wp, LPARAM lp)
{
    return CallNextHookEx(0, code, wp, lp);
}

/* ---------------------------------------------------------------- types */

static void types(void)
{
    int type;
    addf("types");
    for (type = -2; type <= 15; ++type)
    {
        HHOOK h;
        SetLastError(0);
        h = SetWindowsHookExA(type, nothing, 0, GetCurrentThreadId());
        addf(" %d=%s/%u", type, h ? "made" : "0", (unsigned)GetLastError());
        if (h)
            UnhookWindowsHookEx(h);
    }
    flush();
    addf("global");
    for (type = 0; type <= 1; ++type)
    {
        HHOOK h;
        SetLastError(0);
        h = SetWindowsHookExA(type, nothing, instance, 0);
        addf(" %d=%s/%u", type, h ? "made" : "0", (unsigned)GetLastError());
        if (h)
            UnhookWindowsHookEx(h);
    }
    SetLastError(0);
    {
        HHOOK h = SetWindowsHookExA(100, nothing, 0, GetCurrentThreadId());
        addf(" 100=%s/%u", h ? "made" : "0", (unsigned)GetLastError());
        if (h)
            UnhookWindowsHookEx(h);
    }
    SetLastError(0);
    {
        HHOOK h = SetWindowsHookExA(WH_JOURNALRECORD, nothing, 0, GetCurrentThreadId());
        addf(" record-thread=%s/%u", h ? "made" : "0", (unsigned)GetLastError());
        if (h)
            UnhookWindowsHookEx(h);
    }
    SetLastError(0);
    {
        HHOOK h = SetWindowsHookExA(WH_CALLWNDPROCRET, nothing, instance, 0);
        addf(" 12=%s/%u", h ? "made" : "0", (unsigned)GetLastError());
        if (h)
            UnhookWindowsHookEx(h);
    }
    flush();
}

/* ------------------------------------------------------------------ ret */

static HHOOK before_hook, after_hook;
static HWND target;
static int logging, rewrite;
static char trace[900];
static void note(const char *format, ...)
{
    char piece[200];
    va_list list;
    va_start(list, format);
    wvsprintfA(piece, format, list);
    va_end(list);
    if (lstrlenA(trace) + lstrlenA(piece) < (int)sizeof trace - 2)
        lstrcatA(trace, piece);
}
static LRESULT CALLBACK before(int code, WPARAM wp, LPARAM lp)
{
    const CWPSTRUCT *c = (const CWPSTRUCT *)lp;
    if (logging && c->hwnd == target && c->message >= WM_USER)
        note(" cwp(%d,%u,%x,%u,%u)", code, (unsigned)wp, c->message, (unsigned)c->wParam, (unsigned)c->lParam);
    return CallNextHookEx(before_hook, code, wp, lp);
}
static unsigned seen_messages[64], seen_count;
static int capture_all;
static LRESULT CALLBACK after(int code, WPARAM wp, LPARAM lp)
{
    CWPRETSTRUCT *c = (CWPRETSTRUCT *)lp;
    if (capture_all && seen_count < 64)
        seen_messages[seen_count++] = c->message;
    if (logging && c->hwnd == target && c->message >= WM_USER)
    {
        note(" ret(%d,%u,%x,%u,%u,%d)", code, (unsigned)wp, c->message, (unsigned)c->wParam, (unsigned)c->lParam,
             (int)c->lResult);
        if (rewrite)
            c->lResult = 99;
    }
    if (c->message == WM_INITDIALOG)
    {
        char name[32];
        GetClassNameA(c->hwnd, name, sizeof name);
        note(" initdialog(%s,%d)", name, (int)c->lResult);
        SetWindowTextA(c->hwnd, "Renamed by the hook");
    }
    return CallNextHookEx(after_hook, code, wp, lp);
}
static LRESULT CALLBACK target_procedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    if (logging && message >= WM_USER && message < WM_USER + 16)
    {
        note(" proc(%x,%u,%u)", message, (unsigned)wp, (unsigned)lp);
        return 33;
    }
    return DefWindowProcA(hwnd, message, wp, lp);
}
static HHOOK sender_before, sender_after;
static LRESULT CALLBACK sender_cwp(int code, WPARAM wp, LPARAM lp)
{
    const CWPSTRUCT *c = (const CWPSTRUCT *)lp;
    if (c->hwnd == target && c->message >= WM_USER)
        note(" scwp(%d,%u,%x)", code, (unsigned)wp, c->message);
    return CallNextHookEx(sender_before, code, wp, lp);
}
static LRESULT CALLBACK sender_ret(int code, WPARAM wp, LPARAM lp)
{
    const CWPRETSTRUCT *c = (const CWPRETSTRUCT *)lp;
    if (c->hwnd == target && c->message >= WM_USER)
        note(" sret(%d,%u,%x,%d)", code, (unsigned)wp, c->message, (int)c->lResult);
    return CallNextHookEx(sender_after, code, wp, lp);
}
static DWORD WINAPI sender(void *parameter)
{
    if (parameter)
    {
        sender_before = SetWindowsHookExA(WH_CALLWNDPROC, sender_cwp, 0, GetCurrentThreadId());
        sender_after = SetWindowsHookExA(WH_CALLWNDPROCRET, sender_ret, 0, GetCurrentThreadId());
    }
    note(" sent=%d", (int)SendMessageA(target, WM_USER + 4, 4, 44));
    if (parameter)
    {
        UnhookWindowsHookEx(sender_after);
        UnhookWindowsHookEx(sender_before);
    }
    return 0;
}
static BOOL CALLBACK dialog_procedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    (void)wp;
    (void)lp;
    if (message == WM_INITDIALOG)
    {
        SetTimer(hwnd, 1, 300, 0);
        return TRUE;
    }
    if (message == WM_TIMER)
    {
        char text[64];
        GetWindowTextA(hwnd, text, sizeof text);
        note(" caption=\"%s\"", text);
        KillTimer(hwnd, 1);
        EndDialog(hwnd, 7);
        return TRUE;
    }
    return FALSE;
}
static void ret(void)
{
    WNDCLASSA c;
    MSG m;
    struct
    {
        DLGTEMPLATE t;
        WORD menu, klass, title[8];
    } dialog;
    HANDLE thread;
    unsigned i;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = target_procedure;
    c.hInstance = instance;
    c.lpszClassName = "HookTarget";
    RegisterClassA(&c);
    target = CreateWindowExA(0, "HookTarget", "Target", WS_OVERLAPPEDWINDOW, 10, 10, 200, 100, 0, 0, instance, 0);
    before_hook = SetWindowsHookExA(WH_CALLWNDPROC, before, 0, GetCurrentThreadId());
    after_hook = SetWindowsHookExA(WH_CALLWNDPROCRET, after, 0, GetCurrentThreadId());
    addf("ret.hooks=%s,%s", before_hook ? "made" : "0", after_hook ? "made" : "0");
    flush();
    if (!after_hook)
        return;
    logging = 1;
    trace[0] = 0;
    note(" answer=%d", (int)SendMessageA(target, WM_USER + 1, 1, 11));
    addf("ret.send=%s", trace);
    flush();
    trace[0] = 0;
    rewrite = 1;
    note(" answer=%d", (int)SendMessageA(target, WM_USER + 1, 2, 22));
    rewrite = 0;
    addf("ret.rewrite=%s", trace);
    flush();
    trace[0] = 0;
    PostMessageA(target, WM_USER + 2, 3, 33);
    while (PeekMessageA(&m, target, WM_USER + 2, WM_USER + 2, PM_REMOVE))
        note(" dispatch=%d", (int)DispatchMessageA(&m));
    addf("ret.post=%s", trace);
    flush();
    trace[0] = 0;
    note(" call=%d", (int)CallWindowProcA(target_procedure, target, WM_USER + 3, 5, 55));
    addf("ret.callwindowproc=%s", trace);
    flush();
    trace[0] = 0;
    {
        DWORD id;
        thread = CreateThread(0, 0, sender, 0, 0, &id);
        while (MsgWaitForMultipleObjects(1, &thread, FALSE, 2000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
            while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
                DispatchMessageA(&m);
        CloseHandle(thread);
    }
    addf("ret.thread=%s", trace);
    flush();
    trace[0] = 0;
    {
        DWORD id;
        thread = CreateThread(0, 0, sender, (void *)1, 0, &id);
        while (MsgWaitForMultipleObjects(1, &thread, FALSE, 2000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
            while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
                DispatchMessageA(&m);
        CloseHandle(thread);
    }
    addf("ret.senderhooks=%s", trace);
    flush();
    logging = 0;
    seen_count = 0;
    capture_all = 1;
    {
        HWND child = CreateWindowExA(0, "HookTarget", "Child", WS_CHILD, 0, 0, 20, 20, target, 0, instance, 0);
        capture_all = 0;
        addf("ret.create=");
        for (i = 0; i < seen_count; ++i)
            addf("%s%x", i ? "," : "", seen_messages[i]);
        flush();
        DestroyWindow(child);
    }
    trace[0] = 0;
    memset(&dialog, 0, sizeof dialog);
    dialog.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    dialog.t.cx = 120;
    dialog.t.cy = 40;
    dialog.title[0] = 'D';
    dialog.title[1] = 'l';
    dialog.title[2] = 'g';
    note(" result=%d", (int)DialogBoxIndirectParamA(instance, &dialog.t, target, dialog_procedure, 0));
    addf("ret.dialog=%s", trace);
    flush();
    UnhookWindowsHookEx(after_hook);
    UnhookWindowsHookEx(before_hook);
    DestroyWindow(target);
    target = 0;
}

/* ---------------------------------------------------------------- shell */

static HHOOK shell_hook;
static HWND shell_window;
static const char *phase = "";
static LRESULT CALLBACK shell(int code, WPARAM wp, LPARAM lp)
{
    if (logging)
        note(" %d:%s:%x@%s", code, (HWND)wp == shell_window && shell_window ? "own" : wp ? "other" : "0", (unsigned)lp,
             phase);
    return CallNextHookEx(shell_hook, code, wp, lp);
}
static void step(const char *name, DWORD ms)
{
    phase = "pump";
    pump(ms);
    phase = name;
}
static void shell_window_events(const char *label, DWORD style, DWORD ex, HWND owner, int visible)
{
    trace[0] = 0;
    phase = "create";
    shell_window = CreateWindowExA(ex, "ShellHooked", "Shell hooked", style | (visible ? WS_VISIBLE : 0), 30, 30, 200,
                                   100, owner, 0, instance, 0);
    step("show", 150);
    ShowWindow(shell_window, SW_SHOWNORMAL);
    step("foreground", 150);
    SetForegroundWindow(shell_window);
    step("text", 150);
    SetWindowTextA(shell_window, "Shell hooked again");
    step("hide", 150);
    ShowWindow(shell_window, SW_HIDE);
    step("destroy", 150);
    DestroyWindow(shell_window);
    step("end", 150);
    shell_window = 0;
    addf("shell.%s=%s", label, trace);
    flush();
}
static void shell_events(void)
{
    WNDCLASSA c;
    HWND owner;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = instance;
    c.lpszClassName = "ShellHooked";
    RegisterClassA(&c);
    SetLastError(0);
    shell_hook = SetWindowsHookExA(WH_SHELL, shell, 0, GetCurrentThreadId());
    addf("shell.hook=%s/%u", shell_hook ? "made" : "0", (unsigned)GetLastError());
    flush();
    if (!shell_hook)
        return;
    logging = 1;
    shell_window_events("overlapped", WS_OVERLAPPEDWINDOW, 0, 0, 0);
    shell_window_events("visible", WS_OVERLAPPEDWINDOW, 0, 0, 1);
    shell_window_events("tool", WS_OVERLAPPEDWINDOW, WS_EX_TOOLWINDOW, 0, 0);
    shell_window_events("popup", WS_POPUP | WS_CAPTION, 0, 0, 0);
    owner = CreateWindowExA(0, "ShellHooked", "Owner", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, 0, 0, instance, 0);
    shell_window_events("owned", WS_OVERLAPPEDWINDOW, 0, owner, 0);
    DestroyWindow(owner);
    logging = 0;
    UnhookWindowsHookEx(shell_hook);
    SetLastError(0);
    shell_hook = SetWindowsHookExA(WH_SHELL, shell, instance, 0);
    addf("shell.global=%s/%u", shell_hook ? "made" : "0", (unsigned)GetLastError());
    flush();
    if (shell_hook)
    {
        logging = 1;
        shell_window_events("globalhook", WS_OVERLAPPEDWINDOW, 0, 0, 0);
        logging = 0;
        UnhookWindowsHookEx(shell_hook);
    }
}

/* --------------------------------------------------------------- record */

static HHOOK record_hook;
static unsigned recorded;
static HWND record_frame, record_edit;
static LRESULT CALLBACK record(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION && recorded < 12)
    {
        const EVENTMSG *e = (const EVENTMSG *)lp;
        ++recorded;
        if (e->message == WM_MOUSEMOVE)
            note(" %x:%s", e->message, e->hwnd == record_edit ? "edit" : e->hwnd == record_frame ? "frame" : e->hwnd ? "other" : "0");
        else
            note(" %x:%x:%x:%s:%s", e->message, e->paramL, e->paramH, e->time ? "t" : "0",
                 e->hwnd == record_edit ? "edit" : e->hwnd == record_frame ? "frame" : e->hwnd ? "other" : "0");
    }
    else if (code != HC_ACTION)
        note(" code%d", code);
    return CallNextHookEx(record_hook, code, wp, lp);
}
static void journal_record(void)
{
    WNDCLASSA c;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = instance;
    c.lpszClassName = "RecordFrame";
    RegisterClassA(&c);
    record_frame = CreateWindowExA(0, "RecordFrame", "Record", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 60, 300, 120, 0, 0,
                                   instance, 0);
    record_edit = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER, 10, 10, 200, 24, record_frame, 0,
                                  instance, 0);
    SetForegroundWindow(record_frame);
    SetFocus(record_edit);
    pump(300);
    addf("record.foreground=%d,focus=%d", GetForegroundWindow() == record_frame, GetFocus() == record_edit);
    flush();
    SetLastError(0);
    record_hook = SetWindowsHookExA(WH_JOURNALRECORD, record, instance, 0);
    addf("record.hook=%s/%u", record_hook ? "made" : "0", (unsigned)GetLastError());
    flush();
    if (!record_hook)
    {
        DestroyWindow(record_frame);
        return;
    }
    trace[0] = 0;
    recorded = 0;
    keybd_event(VK_F13, 0x64, 0, 0);
    keybd_event(VK_F13, 0x64, KEYEVENTF_KEYUP, 0);
    pump(300);
    note(" |keys");
    mouse_event(MOUSEEVENTF_MOVE, 3, 2, 0, 0);
    pump(300);
    note(" |mouse");
    PostMessageA(record_edit, WM_KEYDOWN, VK_F14, 0x00650001);
    pump(200);
    note(" |posted");
    UnhookWindowsHookEx(record_hook);
    addf("record.events=%s", trace);
    flush();
    DestroyWindow(record_frame);
}
/* ------------------------------------------------------------- playback */

static HHOOK playback_hook;
static unsigned played, getnext, calls;
static EVENTMSG events[4];
static WNDPROC edit_procedure;
static char keys[300];
static LRESULT CALLBACK playback(int code, WPARAM wp, LPARAM lp)
{
    (void)wp;
    if (calls < 40)
    {
        ++calls;
        note(" %c%u", code == HC_GETNEXT ? 'g' : code == HC_SKIP ? 's' : '0' + code, played);
    }
    if (code == HC_GETNEXT)
    {
        EVENTMSG *e = (EVENTMSG *)lp;
        ++getnext;
        if (played < 4)
        {
            *e = events[played];
            e->time = GetTickCount();
        }
        return 0;
    }
    if (code == HC_SKIP)
    {
        ++played;
        if (played >= 4)
        {
            UnhookWindowsHookEx(playback_hook);
            playback_hook = 0;
        }
        return 0;
    }
    return CallNextHookEx(playback_hook, code, wp, lp);
}
static LRESULT CALLBACK edit_spy(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_CHAR)
    {
        char piece[48];
        wsprintfA(piece, " %x:%x:%x", message, (unsigned)wp, (unsigned)lp);
        if (lstrlenA(keys) + lstrlenA(piece) < (int)sizeof keys - 2)
            lstrcatA(keys, piece);
    }
    return CallWindowProcA(edit_procedure, hwnd, message, wp, lp);
}
static void journal_playback(void)
{
    HWND frame, edit;
    char text[32];
    WNDCLASSA c;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = instance;
    c.lpszClassName = "PlaybackFrame";
    RegisterClassA(&c);
    frame = CreateWindowExA(0, "PlaybackFrame", "Playback", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 120, 0, 0,
                            instance, 0);
    edit = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER, 10, 10, 200, 24, frame, 0, instance, 0);
    edit_procedure = (WNDPROC)SetWindowLongA(edit, GWL_WNDPROC, (LONG)edit_spy);
    SetForegroundWindow(frame);
    SetFocus(edit);
    pump(300);
    addf("playback.foreground=%d,focus=%d", GetForegroundWindow() == frame, GetFocus() == edit);
    flush();
    events[0].message = WM_KEYDOWN;
    events[0].paramL = 0x1e41;
    events[0].paramH = 1;
    events[1].message = WM_KEYUP;
    events[1].paramL = 0x1e41;
    events[1].paramH = 1;
    events[2].message = WM_KEYDOWN;
    events[2].paramL = 0x3042;
    events[2].paramH = 1;
    events[3].message = WM_KEYUP;
    events[3].paramL = 0x3042;
    events[3].paramH = 1;
    trace[0] = 0;
    keys[0] = 0;
    played = getnext = calls = 0;
    SetLastError(0);
    playback_hook = SetWindowsHookExA(WH_JOURNALPLAYBACK, playback, instance, 0);
    addf("playback.hook=%s/%u", playback_hook ? "made" : "0", (unsigned)GetLastError());
    flush();
    if (playback_hook)
    {
        const DWORD end = GetTickCount() + 3000;
        while (playback_hook && (int)(end - GetTickCount()) > 0)
            pump(50);
        if (playback_hook)
        {
            UnhookWindowsHookEx(playback_hook);
            playback_hook = 0;
            note(" |timeout");
        }
        pump(200);
    }
    GetWindowTextA(edit, text, sizeof text);
    addf("playback.calls=%s", trace);
    flush();
    addf("playback.keys=%s", keys);
    flush();
    addf("playback.text=\"%s\",played=%u", text, played);
    flush();
    DestroyWindow(frame);
}

/* ---------------------------------------------------------- journal more */

/* record2: what a record hook gets for a click and an extended key, the
   point relative to the place the pointer was put. record.thread: which
   thread runs the record hook while the thread that set it waits outside
   a message wait and a second thread reads the input. playback.thread and
   playback.mouse: the same for playback, and a click played back on a
   button. */
static HWND more_frame, more_edit, more_button;
static POINT more_at;
static DWORD main_thread, second_thread;
static volatile LONG more_calls, more_clicked, second_ready, second_done, hook_set;
static HHOOK more_hook;
static char threads[200], second_text[64];
static void thread_letter(void)
{
    const DWORD id = GetCurrentThreadId();
    const int n = lstrlenA(threads);
    if (n < (int)sizeof threads - 2)
    {
        threads[n] = id == main_thread ? 'm' : id == second_thread ? 's' : 'o';
        threads[n + 1] = 0;
    }
}
static LRESULT CALLBACK record_more(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION && more_calls < 16)
    {
        const EVENTMSG *e = (const EVENTMSG *)lp;
        ++more_calls;
        thread_letter();
        if (e->message >= WM_MOUSEFIRST && e->message <= WM_MOUSELAST)
            note(" %x:%d,%d:%s", e->message, (int)e->paramL - more_at.x, (int)e->paramH - more_at.y,
                 e->hwnd == more_frame ? "frame" : e->hwnd == more_button ? "button" : e->hwnd ? "other" : "0");
        else
            note(" %x:%x:%x:%s", e->message, e->paramL, e->paramH, e->hwnd ? "w" : "0");
    }
    else if (code != HC_ACTION)
        note(" code%d", code);
    return CallNextHookEx(more_hook, code, wp, lp);
}
static LRESULT CALLBACK more_procedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_COMMAND && (HWND)lp == more_button && HIWORD(wp) == BN_CLICKED)
        ++more_clicked;
    return DefWindowProcA(hwnd, message, wp, lp);
}
static void more_windows(int x, int y)
{
    WNDCLASSA c;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = more_procedure;
    c.hInstance = instance;
    c.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "JournalMore";
    RegisterClassA(&c);
    more_frame = CreateWindowExA(0, "JournalMore", "More", WS_OVERLAPPEDWINDOW | WS_VISIBLE, x, y, 320, 160, 0, 0,
                                 instance, 0);
    more_edit = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER, 10, 10, 200, 24, more_frame, 0,
                                instance, 0);
    more_button = CreateWindowExA(0, "BUTTON", "Press", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 10, 50, 100, 30,
                                  more_frame, (HMENU)5, instance, 0);
    SetForegroundWindow(more_frame);
    SetFocus(more_edit);
}
static DWORD WINAPI second_reader(LPVOID parameter)
{
    MSG m;
    const DWORD end = GetTickCount() + 6000;
    (void)parameter;
    more_windows(80, 260);
    pump(300);
    second_ready = 1;
    if (parameter == (LPVOID)1)
    {
        keybd_event(VK_F13, 0x64, 0, 0);
        keybd_event(VK_F13, 0x64, KEYEVENTF_KEYUP, 0);
    }
    while (!second_done && (int)(end - GetTickCount()) > 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        MsgWaitForMultipleObjects(0, 0, FALSE, 10, QS_ALLINPUT);
        if (parameter == (LPVOID)1 && (int)(end - GetTickCount()) < 5300)
            break;
        if (parameter == (LPVOID)2 && hook_set && !more_hook)
            break;
    }
    pump(200);
    GetWindowTextA(more_edit, second_text, sizeof second_text);
    DestroyWindow(more_frame);
    return 0;
}
static EVENTMSG play[6];
static unsigned play_count, play_at;
static LRESULT CALLBACK playback_more(int code, WPARAM wp, LPARAM lp)
{
    (void)wp;
    if (more_calls < 40)
    {
        ++more_calls;
        thread_letter();
        note(" %c%u", code == HC_GETNEXT ? 'g' : code == HC_SKIP ? 's' : '0' + code, play_at);
    }
    if (code == HC_GETNEXT)
    {
        EVENTMSG *e = (EVENTMSG *)lp;
        if (play_at < play_count)
        {
            *e = play[play_at];
            e->time = GetTickCount();
        }
        return 0;
    }
    if (code == HC_SKIP)
    {
        if (++play_at >= play_count)
        {
            UnhookWindowsHookEx(more_hook);
            more_hook = 0;
        }
        return 0;
    }
    return CallNextHookEx(more_hook, code, wp, lp);
}
static void journal_more(void)
{
    HANDLE thread;
    RECT r;
    POINT p;
    DWORD id;
    main_thread = GetCurrentThreadId();
    /* record2: a click on the button and the extended Right key */
    more_windows(60, 60);
    pump(300);
    GetWindowRect(more_button, &r);
    more_at.x = (r.left + r.right) / 2;
    more_at.y = (r.top + r.bottom) / 2;
    SetCursorPos(more_at.x, more_at.y);
    pump(200);
    trace[0] = 0;
    more_calls = 0;
    more_clicked = 0;
    SetLastError(0);
    more_hook = SetWindowsHookExA(WH_JOURNALRECORD, record_more, instance, 0);
    addf("record2.hook=%s/%u", more_hook ? "made" : "0", (unsigned)GetLastError());
    flush();
    if (more_hook)
    {
        pump(300);
        note(" |set");
        mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
        mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
        pump(300);
        note(" |click");
        keybd_event(VK_RIGHT, 0x4d, KEYEVENTF_EXTENDEDKEY, 0);
        keybd_event(VK_RIGHT, 0x4d, KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);
        pump(300);
        note(" |right");
        UnhookWindowsHookEx(more_hook);
        more_hook = 0;
    }
    addf("record2.events=%s,clicked=%d", trace, (int)more_clicked);
    flush();
    DestroyWindow(more_frame);
    pump(200);

    /* record.thread: the second thread reads, the first waits for an event */
    trace[0] = threads[0] = 0;
    more_calls = 0;
    second_ready = second_done = 0;
    more_hook = SetWindowsHookExA(WH_JOURNALRECORD, record_more, instance, 0);
    if (more_hook)
    {
        LONG waited;
        thread = CreateThread(0, 0, second_reader, (LPVOID)1, 0, &id);
        second_thread = id;
        WaitForSingleObject(thread, 3000);
        waited = more_calls;
        pump(500);
        UnhookWindowsHookEx(more_hook);
        more_hook = 0;
        CloseHandle(thread);
        addf("record.thread=waiting:%d,after:%d,threads=%s,events=%s", (int)waited, (int)more_calls, threads, trace);
    }
    else
        addf("record.thread=0");
    flush();

    /* playback.thread: "C" played back while the first thread waits */
    trace[0] = threads[0] = second_text[0] = 0;
    more_calls = 0;
    second_ready = second_done = 0;
    play_count = 2;
    play_at = 0;
    memset(play, 0, sizeof play);
    play[0].message = WM_KEYDOWN;
    play[0].paramL = 0x2e43;
    play[0].paramH = 1;
    play[1].message = WM_KEYUP;
    play[1].paramL = 0x2e43;
    play[1].paramH = 1;
    hook_set = 0;
    thread = CreateThread(0, 0, second_reader, (LPVOID)2, 0, &id);
    second_thread = id;
    while (!second_ready)
        Sleep(20);
    more_hook = SetWindowsHookExA(WH_JOURNALPLAYBACK, playback_more, instance, 0);
    hook_set = 1;
    if (more_hook)
    {
        LONG waited;
        DWORD result = WaitForSingleObject(thread, 2500);
        waited = more_calls;
        if (result == WAIT_TIMEOUT)
        {
            pump(1500);
            second_done = 1;
            WaitForSingleObject(thread, 3000);
        }
        if (more_hook)
        {
            UnhookWindowsHookEx(more_hook);
            more_hook = 0;
        }
        addf("playback.thread=waiting:%d,after:%d,played=%u,threads=%s,text=\"%s\",calls=%s", (int)waited,
             (int)more_calls, play_at, threads, second_text, trace);
    }
    else
    {
        second_done = 1;
        WaitForSingleObject(thread, 3000);
        addf("playback.thread=0");
    }
    CloseHandle(thread);
    flush();

    /* playback.mouse: a move to the button and a click there */
    more_windows(60, 60);
    pump(300);
    GetWindowRect(more_button, &r);
    more_at.x = (r.left + r.right) / 2;
    more_at.y = (r.top + r.bottom) / 2;
    SetCursorPos(5, 5);
    pump(200);
    threads[0] = 0;
    trace[0] = 0;
    more_calls = 0;
    more_clicked = 0;
    play_count = 3;
    play_at = 0;
    memset(play, 0, sizeof play);
    play[0].message = WM_MOUSEMOVE;
    play[1].message = WM_LBUTTONDOWN;
    play[2].message = WM_LBUTTONUP;
    for (id = 0; id < 3; ++id)
    {
        play[id].paramL = more_at.x;
        play[id].paramH = more_at.y;
    }
    more_hook = SetWindowsHookExA(WH_JOURNALPLAYBACK, playback_more, instance, 0);
    if (more_hook)
    {
        const DWORD end = GetTickCount() + 3000;
        while (more_hook && (int)(end - GetTickCount()) > 0)
            pump(50);
        if (more_hook)
        {
            UnhookWindowsHookEx(more_hook);
            more_hook = 0;
        }
        pump(200);
    }
    GetCursorPos(&p);
    addf("playback.mouse=played:%u,clicked:%d,cursor:%d,%d,calls=%d:%s", play_at, (int)more_clicked,
         (int)(p.x - more_at.x), (int)(p.y - more_at.y), (int)more_calls, trace);
    flush();
    DestroyWindow(more_frame);
    pump(200);
}

/* ---------------------------------------------------------------- input */

/* WH_KEYBOARD and WH_MOUSE of the thread: what they hear for key and mouse
   messages posted to a window of the thread (by the thread, by a second
   thread, and by another process to a window of its own), and for the
   input of keybd_event, mouse_event and SendInput. k: the keyboard hook
   (code, virtual key), m: the mouse hook (code, message, f the frame or o
   another window), w: what the window procedure got. */
static HHOOK key_hook, mouse_hook;
static HWND input_frame;
static LRESULT CALLBACK key_spy(int code, WPARAM wp, LPARAM lp)
{
    if (code >= 0)
        note(" k%d:%x", code, (unsigned)wp);
    return CallNextHookEx(key_hook, code, wp, lp);
}
static LRESULT CALLBACK mouse_spy(int code, WPARAM wp, LPARAM lp)
{
    if (code >= 0)
    {
        const MOUSEHOOKSTRUCT *m = (const MOUSEHOOKSTRUCT *)lp;
        note(" m%d:%x:%c", code, (unsigned)wp, m->hwnd && m->hwnd == input_frame ? 'f' : 'o');
    }
    return CallNextHookEx(mouse_hook, code, wp, lp);
}
static LRESULT CALLBACK input_procedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    if ((message >= WM_KEYDOWN && message <= WM_KEYUP) || message == WM_SYSKEYDOWN || message == WM_SYSKEYUP ||
        message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_NCMOUSEMOVE)
        note(" w%x", message);
    if (message == WM_USER + 9)
        PostQuitMessage(0);
    return DefWindowProcA(hwnd, message, wp, lp);
}
static void input_hooks_set(void)
{
    key_hook = SetWindowsHookExA(WH_KEYBOARD, key_spy, 0, GetCurrentThreadId());
    mouse_hook = SetWindowsHookExA(WH_MOUSE, mouse_spy, 0, GetCurrentThreadId());
}
static void post_input(HWND to)
{
    PostMessageA(to, WM_KEYDOWN, VK_F14, 0x00650001);
    PostMessageA(to, WM_KEYUP, VK_F14, 0xc0650001);
    PostMessageA(to, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(5, 5));
    PostMessageA(to, WM_LBUTTONUP, 0, MAKELPARAM(5, 5));
    PostMessageA(to, WM_NCMOUSEMOVE, HTCAPTION, MAKELPARAM(5, 5));
}
static DWORD WINAPI input_poster(LPVOID parameter)
{
    post_input((HWND)parameter);
    return 0;
}
static void input_class(const char *name)
{
    WNDCLASSA c;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = input_procedure;
    c.hInstance = instance;
    c.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = name;
    RegisterClassA(&c);
}
/* The program started again with "receiver": a hidden window of another
   process with the two hooks; its trace goes into C:\HOOKTYPE\RECEIVE.TXT. */
static void input_receiver(void)
{
    MSG m;
    HANDLE file;
    DWORD n;
    const DWORD end = GetTickCount() + 8000;
    input_class("HookReceiver");
    input_frame = CreateWindowExA(0, "HookReceiver", "Receiver", WS_OVERLAPPEDWINDOW, 0, 0, 100, 60, 0, 0, instance, 0);
    input_hooks_set();
    trace[0] = 0;
    while ((int)(end - GetTickCount()) > 0)
    {
        if (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            if (m.message == WM_QUIT)
                break;
            DispatchMessageA(&m);
        }
        else
            MsgWaitForMultipleObjects(0, 0, FALSE, 10, QS_ALLINPUT);
    }
    if (!trace[0])
        lstrcpyA(trace, " none");
    file = CreateFileA("C:\\HOOKTYPE\\RECEIVE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(file, trace, lstrlenA(trace), &n, 0);
    CloseHandle(file);
}
static void input_hooks(void)
{
    MSG m;
    HANDLE thread;
    DWORD id;
    RECT r;
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    char path[MAX_PATH + 16];
    input_class("InputFrame");
    input_frame = CreateWindowExA(0, "InputFrame", "Input", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 200, 200, 240, 140, 0, 0,
                                  instance, 0);
    SetForegroundWindow(input_frame);
    SetFocus(input_frame);
    pump(300);
    SetLastError(0);
    input_hooks_set();
    addf("input.hooks=%s,%s,foreground=%d", key_hook ? "made" : "0", mouse_hook ? "made" : "0",
         GetForegroundWindow() == input_frame);
    flush();

    trace[0] = 0;
    post_input(input_frame);
    pump(300);
    addf("input.posted=%s", trace);
    flush();

    trace[0] = 0;
    PostMessageA(input_frame, WM_KEYDOWN, VK_F14, 0x00650001);
    PostMessageA(input_frame, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(5, 5));
    PeekMessageA(&m, 0, 0, 0, PM_NOREMOVE);
    note(" |peek");
    pump(300);
    addf("input.peek=%s", trace);
    flush();

    trace[0] = 0;
    thread = CreateThread(0, 0, input_poster, input_frame, 0, &id);
    if (thread)
    {
        WaitForSingleObject(thread, 3000);
        CloseHandle(thread);
    }
    pump(300);
    addf("input.thread=%s", trace);
    flush();

    trace[0] = 0;
    GetModuleFileNameA(0, path, MAX_PATH);
    lstrcatA(path, " receiver");
    memset(&start, 0, sizeof start);
    start.cb = sizeof start;
    DeleteFileA("C:\\HOOKTYPE\\RECEIVE.TXT");
    if (CreateProcessA(0, path, 0, 0, FALSE, 0, 0, 0, &start, &process))
    {
        HWND receiver = 0;
        const DWORD end = GetTickCount() + 5000;
        while (!(receiver = FindWindowA("HookReceiver", 0)) && (int)(end - GetTickCount()) > 0)
            pump(50);
        pump(300);
        if (receiver)
        {
            post_input(receiver);
            PostMessageA(receiver, WM_USER + 9, 0, 0);
        }
        WaitForSingleObject(process.hProcess, 10000);
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
        {
            HANDLE file = CreateFileA("C:\\HOOKTYPE\\RECEIVE.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
            DWORD n = 0;
            if (file != INVALID_HANDLE_VALUE)
            {
                ReadFile(file, trace, sizeof trace - 1, &n, 0);
                CloseHandle(file);
            }
            trace[n] = 0;
        }
        addf("input.process=%s%s", receiver ? "" : " nowindow", trace);
    }
    else
        addf("input.process= nostart");
    flush();
    SetForegroundWindow(input_frame);
    SetFocus(input_frame);
    pump(300);

    trace[0] = 0;
    keybd_event(VK_F13, 0x64, 0, 0);
    keybd_event(VK_F13, 0x64, KEYEVENTF_KEYUP, 0);
    pump(300);
    addf("input.keys=%s", trace);
    flush();

    GetWindowRect(input_frame, &r);
    SetCursorPos((r.left + r.right) / 2, (r.top + r.bottom) / 2 + 10);
    pump(300);
    trace[0] = 0;
    mouse_event(MOUSEEVENTF_MOVE, 3, 2, 0, 0);
    pump(300);
    note(" |move");
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    pump(300);
    addf("input.mouse=%s", trace);
    flush();

    trace[0] = 0;
    {
        typedef UINT(WINAPI * SendInputType)(UINT, INPUT *, int);
        SendInputType send = (SendInputType)GetProcAddress(GetModuleHandleA("USER32.DLL"), "SendInput");
        INPUT input[3];
        memset(input, 0, sizeof input);
        input[0].type = INPUT_KEYBOARD;
        input[0].ki.wVk = VK_F13;
        input[0].ki.wScan = 0x64;
        input[1] = input[0];
        input[1].ki.dwFlags = KEYEVENTF_KEYUP;
        input[2].type = INPUT_MOUSE;
        input[2].mi.dx = -3;
        input[2].mi.dy = -2;
        input[2].mi.dwFlags = MOUSEEVENTF_MOVE;
        if (send)
            addf("input.sendinput=%u", send(3, input, sizeof *input));
        else
            addf("input.sendinput=none");
        pump(300);
        addf(",%s", trace);
        flush();
    }
    UnhookWindowsHookEx(key_hook);
    UnhookWindowsHookEx(mouse_hook);
    DestroyWindow(input_frame);
}

/* ------------------------------------------------------------------ spi */

static void spi(void)
{
    UINT action;
    addf("spi");
    for (action = 0x2000; action <= 0x2005; ++action)
    {
        DWORD value = 0xabcd;
        BOOL ok;
        SetLastError(0);
        ok = SystemParametersInfoA(action, 0, &value, 0);
        addf(" %x=%d/%u/%u", action, ok, (unsigned)value, (unsigned)GetLastError());
    }
    flush();
    {
        DWORD value = 0, back = 0;
        BOOL set;
        SetLastError(0);
        set = SystemParametersInfoA(0x2001, 0, (void *)2500, 0);
        SystemParametersInfoA(0x2000, 0, &value, 0);
        addf("spi.set=%d/%u,%u", set, (unsigned)GetLastError(), (unsigned)value);
        SystemParametersInfoA(0x2001, 0, (void *)15000, 0);
        SystemParametersInfoA(0x2000, 0, &back, 0);
        addf(",back=%u", (unsigned)back);
        flush();
    }
}

/* --------------------------------------------------------------- format */

static void show(const char *label, const char *text, DWORD answer)
{
    const char *p;
    addf("%s=%u:\"", label, (unsigned)answer);
    for (p = text; *p; ++p)
    {
        if (*p == '\r')
            addf("\\r");
        else if (*p == '\n')
            addf("\\n");
        else
        {
            char one[2] = {*p, 0};
            addf("%s", one);
        }
    }
    addf("\"");
    flush();
}
static void format(void)
{
    static const char *texts[] = {
        "The quick brown fox jumps over the lazy dog and runs away into the deep forest",
        "Short words: a bb ccc dddd eeeee ffffff ggggggg hhhhhhhh",
        "Averyveryverylongwordwithoutanyspaceinit and then some",
        "Line one%nLine two%r%nwith    many   spaces   and%ttabs",
        "Trailing space here ",
        "One\r\ntwo three four five six\nseven\reight",
        "a\r\n\r\nb  c%n%nd %0e",
    };
    static const DWORD widths[] = {10, 20, 1, 255, 0};
    unsigned t, w;
    char buffer[400];
    for (t = 0; t < sizeof texts / sizeof *texts; ++t)
        for (w = 0; w < sizeof widths / sizeof *widths; ++w)
        {
            char label[32];
            DWORD answer;
            memset(buffer, 0, sizeof buffer);
            SetLastError(0);
            answer = FormatMessageA(FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_IGNORE_INSERTS | widths[w], texts[t], 0, 0,
                                    buffer, sizeof buffer, 0);
            wsprintfA(label, "format.%u.%u", t, (unsigned)widths[w]);
            show(label, buffer, answer);
        }
    {
        DWORD answer;
        memset(buffer, 0, sizeof buffer);
        SetLastError(0);
        answer = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | 12, 0, 2, 0, buffer, sizeof buffer, 0);
        show("format.system2.12", buffer, answer);
    }
    {
        static const DWORD flags[] = {0x4000, 0x8000, 0x10000, 0x40000};
        addf("format.flags");
        for (w = 0; w < 4; ++w)
        {
            DWORD answer;
            memset(buffer, 0, sizeof buffer);
            SetLastError(0);
            answer = FormatMessageA(FORMAT_MESSAGE_FROM_STRING | flags[w], "abc", 0, 0, buffer, sizeof buffer, 0);
            addf(" %x=%u/%u/\"%s\"", (unsigned)flags[w], (unsigned)answer, (unsigned)GetLastError(), buffer);
        }
        flush();
    }
}

/* --------------------------------------------------------------- nodata */

static unsigned drawn[8], drawn_count, drawn_data[8], measured;
static const char y_text[] = "y";
static LRESULT CALLBACK nodata_parent(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_DRAWITEM)
    {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        if (drawn_count < 8 && d->itemID != (UINT)-1)
        {
            drawn_data[drawn_count] = d->itemData;
            drawn[drawn_count++] = d->itemID;
        }
        return TRUE;
    }
    if (message == WM_MEASUREITEM)
    {
        ++measured;
        ((MEASUREITEMSTRUCT *)lp)->itemHeight = 16;
        return TRUE;
    }
    return DefWindowProcA(hwnd, message, wp, lp);
}
static void nodata(void)
{
    WNDCLASSA c;
    HWND frame, list;
    char text[32];
    unsigned i;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = nodata_parent;
    c.hInstance = instance;
    c.lpszClassName = "NodataFrame";
    RegisterClassA(&c);
    frame = CreateWindowExA(0, "NodataFrame", "Nodata", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, 0, 0, instance,
                            0);
    SetLastError(0);
    list = CreateWindowExA(0, "LISTBOX", "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NODATA | LBS_OWNERDRAWFIXED, 10,
                           10, 200, 120, frame, (HMENU)5, instance, 0);
    addf("nodata.create=%s/%u,style=%x,measured=%u", list ? "made" : "0", (unsigned)GetLastError(),
         list ? (unsigned)GetWindowLongA(list, GWL_STYLE) : 0, measured);
    if (list)
    {
        /* One message a call: the order in which a call's arguments are worked out
           is the compiler's. */
        addf(",setcount=%d", (int)SendMessageA(list, LB_SETCOUNT, 100, 0));
        addf(",count=%d", (int)SendMessageA(list, LB_GETCOUNT, 0, 0));
        addf(",add=%d", (int)SendMessageA(list, LB_ADDSTRING, 0, (LPARAM) "x"));
        addf(",insert=%d", (int)SendMessageA(list, LB_INSERTSTRING, 2, (LPARAM)y_text));
        addf(",count=%d", (int)SendMessageA(list, LB_GETCOUNT, 0, 0));
        addf(",delete=%d", (int)SendMessageA(list, LB_DELETESTRING, 0, 0));
        addf(",count=%d", (int)SendMessageA(list, LB_GETCOUNT, 0, 0));
        text[0] = 'q';
        text[1] = 0;
        addf(",textlen=%d", (int)SendMessageA(list, LB_GETTEXTLEN, 3, 0));
        addf(",text=%d", (int)SendMessageA(list, LB_GETTEXT, 3, (LPARAM)text));
        addf(",%x", (unsigned char)text[0]);
        addf(",data=%d", (int)SendMessageA(list, LB_GETITEMDATA, 3, 0));
        addf(",setdata=%d", (int)SendMessageA(list, LB_SETITEMDATA, 3, 77));
        addf(",data=%d", (int)SendMessageA(list, LB_GETITEMDATA, 3, 0));
        addf(",select=%d", (int)SendMessageA(list, LB_SETCURSEL, 50, 0));
        addf(",cur=%d", (int)SendMessageA(list, LB_GETCURSEL, 0, 0));
        addf(",find=%d", (int)SendMessageA(list, LB_FINDSTRING, (WPARAM)-1, (LPARAM) "x"));
        drawn_count = 0;
        SendMessageA(list, LB_SETTOPINDEX, 0, 0);
        InvalidateRect(list, 0, TRUE);
        UpdateWindow(list);
        addf(",drawn=");
        for (i = 0; i < drawn_count && i < 7; ++i)
            if (drawn_data[i] == (unsigned)(LPARAM)y_text)
                addf("%s%u/y", i ? "," : "", drawn[i]);
            else
                addf("%s%u/%u", i ? "," : "", drawn[i], drawn_data[i]);
        flush();
        addf("nodata.reset=%d", (int)SendMessageA(list, LB_RESETCONTENT, 0, 0));
        addf(",count=%d", (int)SendMessageA(list, LB_GETCOUNT, 0, 0));
        flush();
    }
    else
        flush();
    SetLastError(0);
    list = CreateWindowExA(0, "LISTBOX", "", WS_CHILD | WS_VISIBLE | LBS_NODATA | LBS_HASSTRINGS, 10, 140, 200, 40, frame,
                           (HMENU)6, instance, 0);
    addf("nodata.strings=%s/%u", list ? "made" : "0", (unsigned)GetLastError());
    if (list)
    {
        addf(",setcount=%d", (int)SendMessageA(list, LB_SETCOUNT, 10, 0));
        addf(",add=%d", (int)SendMessageA(list, LB_ADDSTRING, 0, (LPARAM) "z"));
        addf(",count=%d", (int)SendMessageA(list, LB_GETCOUNT, 0, 0));
    }
    flush();
    {
        static const struct
        {
            const char *label;
            DWORD style;
        } variants[] = {
            {"ownerdraw", LBS_OWNERDRAWFIXED},
            {"plain", 0},
            {"alone", LBS_NODATA},
            {"sorted", LBS_NODATA | LBS_OWNERDRAWFIXED | LBS_SORT},
            {"variable", LBS_NODATA | LBS_OWNERDRAWVARIABLE},
            {"multiple", LBS_NODATA | LBS_OWNERDRAWFIXED | LBS_EXTENDEDSEL},
        };
        for (i = 0; i < sizeof variants / sizeof *variants; ++i)
        {
            measured = 0;
            SetLastError(0);
            list = CreateWindowExA(0, "LISTBOX", "", WS_CHILD | WS_VISIBLE | variants[i].style, 220, 10, 60, 100, frame,
                                   (HMENU)(7 + i), instance, 0);
            addf("nodata.%s=%s/%u", variants[i].label, list ? "made" : "0", (unsigned)GetLastError());
            if (list)
            {
                addf(",style=%x", (unsigned)GetWindowLongA(list, GWL_STYLE));
                addf(",setcount=%d", (int)SendMessageA(list, LB_SETCOUNT, 5, 0));
                addf(",count=%d", (int)SendMessageA(list, LB_GETCOUNT, 0, 0));
                addf(",add=%d", (int)SendMessageA(list, LB_ADDSTRING, 0, variants[i].style & (LBS_OWNERDRAWFIXED | LBS_OWNERDRAWVARIABLE) ? 12345 : (LPARAM) "item"));
                addf(",count=%d", (int)SendMessageA(list, LB_GETCOUNT, 0, 0));
                addf(",data=%d", (int)SendMessageA(list, LB_GETITEMDATA, 0, 0));
                addf(",measured=%u", measured);
                if (!variants[i].style)
                {
                    addf(",reset=%d", (int)SendMessageA(list, LB_RESETCONTENT, 0, 0));
                    addf(",count=%d", (int)SendMessageA(list, LB_GETCOUNT, 0, 0));
                }
                if (variants[i].style & LBS_EXTENDEDSEL)
                {
                    addf(",selrange=%d", (int)SendMessageA(list, LB_SELITEMRANGEEX, 1, 3));
                    addf(",selcount=%d", (int)SendMessageA(list, LB_GETSELCOUNT, 0, 0));
                }
                DestroyWindow(list);
            }
            flush();
        }
    }
    DestroyWindow(frame);
}

void WINAPI mainCRTStartup(void)
{
    instance = GetModuleHandleA(0);
    {
        /* started again by input_hooks */
        const char *command = GetCommandLineA();
        int i, n = lstrlenA(command);
        for (i = 0; i + 8 <= n; ++i)
            if (!memcmp(command + i, "receiver", 8))
            {
                input_receiver();
                ExitProcess(0);
            }
    }
    CreateDirectoryA("C:\\HOOKTYPE", 0);
    out = CreateFileA("C:\\HOOKTYPE\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (GetFileAttributesA("C:\\HOOKTYPE\\NOWAIT") == (DWORD)-1)
    {
        /* The shell starts the program early; the journal hooks want the
           desktop up and nothing else taking the keyboard. A run without a
           shell (the test, C:\HOOKTYPE\NOWAIT) goes on at once. */
        const DWORD end = GetTickCount() + 60000;
        while (!FindWindowA("Shell_TrayWnd", 0) && (int)(end - GetTickCount()) > 0)
            pump(200);
        pump(5000);
    }
    types();
    ret();
    shell_events();
    journal_record();
    journal_playback();
    journal_more();
    input_hooks();
    spi();
    format();
    nodata();
    put("MEASURE_DONE\r\n");
    CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
