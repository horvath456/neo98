/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * When the window in front loses the foreground to another process while
 * its thread waits for the answer of a SendMessage
 * (tools/test_foreground_deferred_host.py, docs/ACTIVATION-QUEUES.md).
 *
 * Process A has its window in front with an edit field that has the focus,
 * and takes a key (keybd_event of Shift). It starts B, a copy of itself,
 * which makes a window without showing it and waits. A then sends a message
 * to a window of its second thread; that thread lets B go and waits until B
 * has shown its window (ShowWindow(SW_SHOWNORMAL), which takes the
 * foreground with B's start permission) before it answers. Then A sets the
 * focus to its field again, as Explorer's Run box does, and reads its
 * messages for a second and a half.
 *
 *   b=foreground                     B's window in front when its ShowWindow
 *                                    returned (1) or not (0)
 *   send=active,foreground,nc,app    after the SendMessage: GetActiveWindow
 *                                    of A is A's window (1/0), who is in
 *                                    front (1 A, 2 B, 0 none), and the
 *                                    WM_NCACTIVATE(FALSE) and
 *                                    WM_ACTIVATEAPP(FALSE) A's window heard
 *                                    during the send
 *   focus=activeapp,active,focus     after SetFocus: the WM_ACTIVATEAPP(TRUE)
 *                                    A heard, GetActiveWindow of A is A's
 *                                    window, GetFocus is the field
 *   read=nc,app,active,foreground    after A read its messages: the
 *                                    WM_NCACTIVATE(FALSE) and
 *                                    WM_ACTIVATEAPP(FALSE) heard while
 *                                    reading, GetActiveWindow of A is A's
 *                                    window, who is in front
 *
 * C:\FGDEF\RESULT.TXT and COM1 get the lines, the last on COM1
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

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[200];
    lstrcpyA(row, text);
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

/* ---- B ---- */
static void run_b(void)
{
    WNDCLASSA c;
    HWND w;
    HANDLE ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, "ForegroundDeferredReady");
    HANDLE go = OpenEventA(SYNCHRONIZE, FALSE, "ForegroundDeferredGo");
    HANDLE shown = OpenEventA(EVENT_MODIFY_STATE, FALSE, "ForegroundDeferredShown");
    HANDLE note;
    DWORD n;
    char text[32];
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundDeferredB";
    RegisterClassA(&c);
    w = CreateWindowExA(0, c.lpszClassName, "B", WS_OVERLAPPEDWINDOW, 360, 80, 260, 180, 0, 0, c.hInstance, 0);
    SetEvent(ready);
    WaitForSingleObject(go, 10000);
    ShowWindow(w, SW_SHOWNORMAL);
    wsprintfA(text, "b=%d", GetForegroundWindow() == w);
    note = CreateFileA("C:\\FGDEF\\B.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    if (note != INVALID_HANDLE_VALUE)
    {
        WriteFile(note, text, lstrlenA(text), &n, 0);
        CloseHandle(note);
    }
    SetEvent(shown);
    pump(20000);
    ExitProcess(0);
}

/* ---- A ---- */
static HWND window, field, second_window, b_window;
static int phase, nc_false[4], app_false[4], app_true[4];
static HANDLE go, shown;
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (w == window && message == WM_NCACTIVATE && !wp)
        ++nc_false[phase];
    if (w == window && message == WM_ACTIVATEAPP)
        ++(wp ? app_true : app_false)[phase];
    return DefWindowProcA(w, message, wp, lp);
}
static LRESULT CALLBACK second_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_USER)
    {
        SetEvent(go);
        WaitForSingleObject(shown, 10000);
        return 1;
    }
    return DefWindowProcA(w, message, wp, lp);
}
static DWORD WINAPI second_thread(void *ready)
{
    WNDCLASSA c;
    MSG m;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = second_procedure;
    c.hInstance = GetModuleHandleA(0);
    c.lpszClassName = "ForegroundDeferredSecond";
    RegisterClassA(&c);
    second_window = CreateWindowExA(0, c.lpszClassName, "", WS_POPUP, 0, 0, 10, 10, 0, 0, c.hInstance, 0);
    SetEvent((HANDLE)ready);
    while (GetMessageA(&m, 0, 0, 0) > 0)
        DispatchMessageA(&m);
    return 0;
}
static int who(HWND h)
{
    return !h ? 0 : h == window ? 1 : h == b_window ? 2 : 3;
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    char command[MAX_PATH + 8], text[160];
    const char *p;
    HANDLE ready, b_ready;
    for (p = GetCommandLineA(); *p; ++p)
        if (!lstrcmpA(p, " b"))
            run_b();
    CreateDirectoryA("C:\\FGDEF", 0);
    DeleteFileA("C:\\FGDEF\\B.TXT");
    out = CreateFileA("C:\\FGDEF\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    go = CreateEventA(0, TRUE, FALSE, "ForegroundDeferredGo");
    shown = CreateEventA(0, TRUE, FALSE, "ForegroundDeferredShown");
    b_ready = CreateEventA(0, TRUE, FALSE, "ForegroundDeferredReady");
    ready = CreateEventA(0, TRUE, FALSE, 0);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundDeferredA";
    RegisterClassA(&c);
    window = CreateWindowExA(0, c.lpszClassName, "A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200, 0, 0,
                             c.hInstance, 0);
    field = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE, 10, 10, 200, 24, window, 0,
                            c.hInstance, 0);
    CreateThread(0, 0, second_thread, ready, 0, 0);
    WaitForSingleObject(ready, 5000);
    SetForegroundWindow(window);
    SetFocus(field);
    pump(500);
    keybd_event(VK_SHIFT, 0x2a, 0, 0);
    keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
    pump(500);
    ZeroMemory(&start, sizeof start);
    start.cb = sizeof start;
    GetModuleFileNameA(0, command, MAX_PATH);
    lstrcatA(command, " b");
    if (!CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &start, &process))
    {
        line("started=0");
        goto done;
    }
    /* B made its window; A goes on only now, without reading its messages. */
    WaitForSingleObject(b_ready, 10000);
    b_window = FindWindowA("ForegroundDeferredB", 0);
    phase = 1;
    SendMessageA(second_window, WM_USER, 0, 0);
    phase = 2;
    {
        HANDLE note = CreateFileA("C:\\FGDEF\\B.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0,
                                  OPEN_EXISTING, 0, 0);
        DWORD n = 0;
        char b[32];
        lstrcpyA(b, "b=none");
        if (note != INVALID_HANDLE_VALUE)
        {
            ReadFile(note, b, sizeof b - 1, &n, 0);
            b[n] = 0;
            CloseHandle(note);
        }
        line(b);
    }
    wsprintfA(text, "send=%d,%d,%d,%d", GetActiveWindow() == window, who(GetForegroundWindow()), nc_false[1],
              app_false[1]);
    line(text);
    SetFocus(field);
    wsprintfA(text, "focus=%d,%d,%d", app_true[1] + app_true[2], GetActiveWindow() == window, GetFocus() == field);
    line(text);
    phase = 3;
    pump(1500);
    wsprintfA(text, "read=%d,%d,%d,%d", nc_false[3], app_false[3], GetActiveWindow() == window,
              who(GetForegroundWindow()));
    line(text);
    TerminateProcess(process.hProcess, 0);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
done:
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
