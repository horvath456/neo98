/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The activation another process asks for while the window's own process
 * is still activating it (tools/test_foreground_event_host.py).
 *
 * Process A shows "Event A" in front and starts a copy of itself with the
 * argument "B". B makes a pop-up window, shows it and calls
 * SetForegroundWindow on it, as a program does when it starts. B's
 * activation deactivates A's window; when A hears WM_NCACTIVATE(FALSE) for
 * it, A brings B's window to the front itself (FindWindow,
 * SetForegroundWindow), the way a shell does that puts the window of a
 * program it started in front. Windows posts the activation of a window of
 * another queue into that queue (USER's queue event), and the queue carries
 * it out when its thread next reads messages: B finds its window active
 * already, and the window gets WM_ACTIVATEAPP(TRUE), WM_NCACTIVATE(TRUE),
 * WM_ACTIVATE(WA_ACTIVE) once, and no WM_ACTIVATE(WA_INACTIVE) while it is
 * the foreground window.
 *
 * Both write what their windows hear; B hands its lines to A with
 * WM_COPYDATA. A writes all of them into C:\FGEV\RESULT.TXT and to COM1,
 * the last line "MEASURE_DONE": the same program measures the real Windows
 * under QEMU, booted by a harness that reads COM1.
 *
 *   b-msg <name> <wParam> fg=<GetForegroundWindow()==window>
 *   b-show fg=..     b-sfw <answer> fg=..    b-end fg=.. active=..
 *   a-msg <name> <wParam> fg=..              a-sfw found=.. <answer>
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
    const unsigned char *p = from;
    while (n--)
        *q++ = *p++;
    return to;
}

static char log_text[8192];
static int log_length;
static void add(const char *s)
{
    while (*s && log_length < (int)sizeof log_text - 1)
        log_text[log_length++] = *s++;
    log_text[log_length] = 0;
}
static void add_hex(unsigned v)
{
    char b[9];
    int i = 8;
    b[8] = 0;
    do
        b[--i] = "0123456789abcdef"[v & 15];
    while ((v >>= 4) && i);
    add(b + i);
}
static const char *name_of(UINT m)
{
    switch (m)
    {
    case WM_ACTIVATEAPP: return "WM_ACTIVATEAPP";
    case WM_NCACTIVATE: return "WM_NCACTIVATE";
    case WM_ACTIVATE: return "WM_ACTIVATE";
    case WM_SETFOCUS: return "WM_SETFOCUS";
    case WM_KILLFOCUS: return "WM_KILLFOCUS";
    }
    return 0;
}
static void note(const char *who, HWND h, UINT m, WPARAM wp)
{
    const char *name = name_of(m);
    if (!name)
        return;
    add(who);
    add("-msg ");
    add(name);
    add(" ");
    /* WM_ACTIVATE: the state; the minimized word differs between versions. */
    add_hex(m == WM_ACTIVATE ? LOWORD(wp) : m == WM_SETFOCUS || m == WM_KILLFOCUS ? (wp != 0) : (unsigned)wp);
    add(" fg=");
    add(GetForegroundWindow() == h ? "1" : "0");
    add("\r\n");
}

static HWND window_a, window_b;
static int b_started, a_asked, b_reported;

static LRESULT CALLBACK procedure_a(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (h == window_a)
        note("a", h, m, wp);
    if (m == WM_NCACTIVATE && !wp && h == window_a && b_started && !a_asked)
    {
        HWND b = FindWindowA("FgEventB", 0);
        BOOL r;
        a_asked = 1;
        r = b ? SetForegroundWindow(b) : 0;
        add("a-sfw found=");
        add(b ? "1 " : "0 ");
        add_hex(r != 0);
        add("\r\n");
    }
    if (m == WM_COPYDATA && lp)
    {
        const COPYDATASTRUCT *data = (const COPYDATASTRUCT *)lp;
        const char *p = data->lpData;
        DWORD i;
        for (i = 0; i < data->cbData && p[i] && log_length < (int)sizeof log_text - 1; ++i)
            log_text[log_length++] = p[i];
        log_text[log_length] = 0;
        b_reported = 1;
        return 1;
    }
    return DefWindowProcA(h, m, wp, lp);
}
static LRESULT CALLBACK procedure_b(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (h == window_b)
        note("b", h, m, wp);
    return DefWindowProcA(h, m, wp, lp);
}
static void pump(DWORD milliseconds, int *until)
{
    DWORD end = GetTickCount() + milliseconds;
    MSG msg;
    for (;;)
    {
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if ((until && *until) || (int)(GetTickCount() - end) >= 0)
            return;
        /* The time may be over by now: a negative wait would never end. */
        long left = (long)(end - GetTickCount());
        MsgWaitForMultipleObjects(0, 0, FALSE, left > 50 ? 50 : left > 0 ? left : 0, QS_ALLINPUT);
    }
}
static void register_class(const char *name, WNDPROC procedure)
{
    WNDCLASSA c;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpszClassName = name;
    RegisterClassA(&c);
}

static void run_b(void)
{
    BOOL r;
    HWND a;
    COPYDATASTRUCT data;
    register_class("FgEventB", procedure_b);
    window_b = CreateWindowExA(0, "FgEventB", "Event B", WS_POPUP | WS_CLIPCHILDREN | WS_BORDER, 360, 40, 300, 200, 0, 0,
                               GetModuleHandleA(0), 0);
    ShowWindow(window_b, SW_SHOW);
    add("b-show fg=");
    add(GetForegroundWindow() == window_b ? "1\r\n" : "0\r\n");
    r = SetForegroundWindow(window_b);
    add("b-sfw ");
    add_hex(r != 0);
    add(GetForegroundWindow() == window_b ? " fg=1\r\n" : " fg=0\r\n");
    pump(1500, 0);
    add("b-end fg=");
    add(GetForegroundWindow() == window_b ? "1" : "0");
    add(" active=");
    add(GetActiveWindow() == window_b ? "1\r\n" : "0\r\n");
    a = FindWindowA("FgEventA", 0);
    data.dwData = 1;
    data.cbData = log_length + 1;
    data.lpData = log_text;
    if (a)
        SendMessageA(a, WM_COPYDATA, (WPARAM)window_b, (LPARAM)&data);
    DestroyWindow(window_b);
    ExitProcess(0);
}

void mainCRTStartup(void)
{
    const char *command = GetCommandLineA();
    const char *end = command + lstrlenA(command);
    char self[MAX_PATH], line[MAX_PATH + 8];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HANDLE out, serial;
    DWORD n;
    while (end > command && end[-1] == ' ')
        end--;
    if (end - command >= 2 && end[-1] == 'B' && end[-2] == ' ')
        run_b();
    register_class("FgEventA", procedure_a);
    window_a = CreateWindowExA(0, "FgEventA", "Event A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200, 0, 0,
                               GetModuleHandleA(0), 0);
    UpdateWindow(window_a);
    /* In front for a second and a half: the shell and its Welcome box may
       take the foreground while it starts, under the real Windows. */
    {
        DWORD start = GetTickCount();
        int held = 0;
        while (held < 3 && GetTickCount() - start < 90000)
        {
            if (GetForegroundWindow() != window_a)
            {
                held = 0;
                SetForegroundWindow(window_a);
            }
            pump(500, 0);
            held = GetForegroundWindow() == window_a ? held + 1 : 0;
        }
    }
    add("a-front fg=");
    add(GetForegroundWindow() == window_a ? "1\r\n" : "0\r\n");
    GetModuleFileNameA(0, self, sizeof self);
    lstrcpyA(line, "\"");
    lstrcatA(line, self);
    lstrcatA(line, "\" B");
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    b_started = 1;
    if (!CreateProcessA(self, line, 0, 0, FALSE, 0, 0, 0, &si, &pi))
        add("a-start failed\r\n");
    pump(20000, &b_reported);
    add(b_reported ? "done\r\n" : "b did not report\r\n");
    CreateDirectoryA("C:\\FGEV", 0);
    out = CreateFileA("C:\\FGEV\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, log_text, log_length, &n, 0), CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
    {
        WriteFile(serial, log_text, log_length, &n, 0);
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
        CloseHandle(serial);
    }
    ExitProcess(0);
}
