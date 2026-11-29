/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The foreground after a program started by the one in front showed its
 * window before the starter was done (tools/test_foreground_return_host.py).
 *
 * Process A has its window in front with an edit field that has the focus,
 * takes a key (keybd_event of Shift, so that the last input is A's) and
 * activates its two windows in turn.
 * It starts a copy of itself, B, which shows its window, and waits until
 * B's window is the foreground. Then A does what Explorer's Run box does
 * when it ends late: it sets the focus to its field again (SetFocus in a
 * queue that is not the foreground), and its window, hearing
 * WM_ACTIVATEAPP(TRUE), asks SetForegroundWindow for another window of A.
 *
 *   start=B in front after its start       (B's window is the foreground)
 *   focus=foreground,activeapp,active        after SetFocus: 1 A, 2 B; the
 *                                            WM_ACTIVATEAPP(TRUE) A heard;
 *                                            GetActiveWindow of A is A's window
 *   asked=answer,foreground                  SetForegroundWindow of A's
 *                                            other window, and who is in
 *                                            front then (1 A, 2 B)
 *
 * Then the order of the Run box itself, without anything to slow it down: A
 * in front again, its window now asking SetForegroundWindow for its other
 * window whenever it hears WM_ACTIVATEAPP(TRUE), as Explorer's does. A
 * starts C, a copy that sets an event at its entry and shows its window at
 * once, and right after CreateProcess sends a message to a window of
 * A's second thread (Explorer's Run thread to the taskbar), then sets the
 * focus in its field again; after three seconds it writes who is in front.
 * Then C again, while A computes for two seconds without waiting: when C's
 * window shows.
 *
 *   race=entered,shown at the return of CreateProcess, shown while the
 *        second thread handles the message, shown after SetFocus, the
 *        foreground three seconds later (1 A, 2 C), WM_ACTIVATEAPP(TRUE)
 *        A heard
 *   busy=milliseconds after CreateProcess when C's window showed while A
 *        computed (-1: not within two seconds), the foreground then
 *
 * C:\FGRET\RESULT.TXT and COM1 get the lines, the last on COM1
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

static HWND window, other, field, b_window;
static int activeapp, explorer_like;
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_ACTIVATEAPP && wp && w == window)
    {
        ++activeapp;
        if (explorer_like)
            SetForegroundWindow(other);
    }
    return DefWindowProcA(w, message, wp, lp);
}
static int who(HWND h)
{
    return !h ? 0 : h == window || h == other ? 1 : h == b_window ? 2 : 3;
}

/* C: an event at its entry, its window at once. */
static void run_c(void)
{
    WNDCLASSA c;
    HWND w;
    HANDLE entered = OpenEventA(EVENT_MODIFY_STATE, FALSE, "ForegroundReturnEntered");
    if (entered)
        SetEvent(entered);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundReturnC";
    RegisterClassA(&c);
    w = CreateWindowExA(0, c.lpszClassName, "C", WS_OVERLAPPEDWINDOW, 330, 80, 260, 180, 0, 0, c.hInstance, 0);
    ShowWindow(w, SW_SHOWNORMAL);
    UpdateWindow(w);
    pump(20000);
    ExitProcess(0);
}

/* A's second thread, with a window that answers a sent message. */
static HWND second_window;
static int shown_in_send = -1;
static LRESULT CALLBACK second_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_USER)
    {
        shown_in_send = FindWindowA("ForegroundReturnC", 0) != 0;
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
    c.lpszClassName = "ForegroundReturnSecond";
    RegisterClassA(&c);
    second_window = CreateWindowExA(0, c.lpszClassName, "", WS_POPUP, 0, 0, 10, 10, 0, 0, c.hInstance, 0);
    SetEvent((HANDLE)ready);
    while (GetMessageA(&m, 0, 0, 0) > 0)
        DispatchMessageA(&m);
    return 0;
}
static HANDLE start_c(PROCESS_INFORMATION *process)
{
    STARTUPINFOA start;
    char command[MAX_PATH + 8];
    ZeroMemory(&start, sizeof start);
    start.cb = sizeof start;
    GetModuleFileNameA(0, command, MAX_PATH);
    lstrcatA(command, " c");
    return CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &start, process) ? process->hProcess : 0;
}
static void own_the_front(void)
{
    SetForegroundWindow(window);
    SetFocus(field);
    pump(500);
    keybd_event(VK_SHIFT, 0x2a, 0, 0);
    keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
    pump(500);
    SetActiveWindow(other);
    SetActiveWindow(window);
    SetFocus(field);
    pump(500);
}
static void race(void)
{
    char text[160];
    PROCESS_INFORMATION process;
    HANDLE ready = CreateEventA(0, TRUE, FALSE, 0);
    HANDLE entered = CreateEventA(0, TRUE, FALSE, "ForegroundReturnEntered");
    int entered_at_return, shown_at_return, shown_after_focus, i;
    DWORD began;
    CreateThread(0, 0, second_thread, ready, 0, 0);
    WaitForSingleObject(ready, 5000);
    own_the_front();
    explorer_like = 1;
    activeapp = 0;
    if (!start_c(&process))
    {
        line("race=failed");
        return;
    }
    entered_at_return = WaitForSingleObject(entered, 0) == WAIT_OBJECT_0;
    shown_at_return = FindWindowA("ForegroundReturnC", 0) != 0;
    SendMessageA(second_window, WM_USER, 0, 0);
    SetFocus(field);
    shown_after_focus = FindWindowA("ForegroundReturnC", 0) != 0;
    pump(3000);
    b_window = FindWindowA("ForegroundReturnC", 0);
    wsprintfA(text, "race=%d,%d,%d,%d,%d,%d", entered_at_return, shown_at_return, shown_in_send, shown_after_focus,
              who(GetForegroundWindow()), activeapp);
    line(text);
    explorer_like = 0;
    TerminateProcess(process.hProcess, 0);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    pump(1000);

    own_the_front();
    if (!start_c(&process))
    {
        line("busy=failed");
        return;
    }
    began = GetTickCount();
    for (i = -1; GetTickCount() - began < 2000;)
        if (i < 0 && FindWindowA("ForegroundReturnC", 0) && IsWindowVisible(FindWindowA("ForegroundReturnC", 0)))
            i = (int)(GetTickCount() - began);
    pump(1000);
    b_window = FindWindowA("ForegroundReturnC", 0);
    wsprintfA(text, "busy=%d,%d", i < 0 ? -1 : (i + 50) / 100 * 100, who(GetForegroundWindow()));
    line(text);
    TerminateProcess(process.hProcess, 0);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
}

static void run_b(void)
{
    WNDCLASSA c;
    HWND w;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundReturnB";
    RegisterClassA(&c);
    w = CreateWindowExA(0, c.lpszClassName, "B", WS_OVERLAPPEDWINDOW, 330, 80, 260, 180, 0, 0, c.hInstance, 0);
    ShowWindow(w, SW_SHOWNORMAL);
    UpdateWindow(w);
    pump(20000);
    ExitProcess(0);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    char command[MAX_PATH + 8], text[160];
    const char *p;
    int i;
    for (p = GetCommandLineA(); *p; ++p)
    {
        if (!lstrcmpA(p, " b"))
            run_b();
        if (!lstrcmpA(p, " c"))
            run_c();
    }
    CreateDirectoryA("C:\\FGRET", 0);
    out = CreateFileA("C:\\FGRET\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundReturnA";
    RegisterClassA(&c);
    other = CreateWindowExA(0, c.lpszClassName, "A other", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 260, 220, 120, 0, 0,
                            c.hInstance, 0);
    window = CreateWindowExA(0, c.lpszClassName, "A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 260, 180, 0, 0,
                             c.hInstance, 0);
    field = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE, 10, 10, 200, 24, window, 0,
                            c.hInstance, 0);
    SetForegroundWindow(window);
    SetFocus(field);
    pump(1000);
    /* The last input is A's, and A uses the right to the foreground that
       the key gave its queue up, the way Explorer's Run box does with its
       own activations before it starts the program. */
    keybd_event(VK_SHIFT, 0x2a, 0, 0);
    keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
    pump(500);
    SetActiveWindow(other);
    SetActiveWindow(window);
    SetFocus(field);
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
    for (i = 0; i < 100; ++i)
    {
        pump(100);
        b_window = FindWindowA("ForegroundReturnB", 0);
        if (b_window && GetForegroundWindow() == b_window)
            break;
    }
    pump(500);
    wsprintfA(text, "start=%d", who(GetForegroundWindow()) == 2);
    line(text);
    activeapp = 0;
    SetFocus(field);
    pump(500);
    wsprintfA(text, "focus=%d,%d,%d", who(GetForegroundWindow()), activeapp, GetActiveWindow() == window);
    line(text);
    {
        const BOOL answer = SetForegroundWindow(other);
        pump(800);
        wsprintfA(text, "asked=%d,%d", answer != 0, who(GetForegroundWindow()));
        line(text);
    }
    TerminateProcess(process.hProcess, 0);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    pump(1000);
    race();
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
