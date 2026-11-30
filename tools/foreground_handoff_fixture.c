/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The window in front that hands the foreground to a window of another
 * thread itself, as Explorer's Run box hands it to the desktop before it
 * starts the program (tools/test_foreground_handoff_host.py,
 * docs/ACTIVATION-QUEUES.md).
 *
 * A has its window in front with an edit field that has the focus and takes
 * a key (keybd_event of Shift). Twice: A calls SetForegroundWindow on a
 * window of its second thread (own) or of B, a copy of A (other), and then,
 * without reading its messages, sets the focus to its field again and reads
 * its messages for a second.
 *
 *   CASE.call=answer,active,nc,act,app   SetForegroundWindow's answer;
 *                       after it GetActiveWindow of A is A's window (1/0),
 *                       and what A's window heard during the call:
 *                       WM_NCACTIVATE(FALSE), WM_ACTIVATE(WA_INACTIVE),
 *                       WM_ACTIVATEAPP(FALSE)
 *   CASE.focus=app,active                after SetFocus: WM_ACTIVATEAPP(TRUE)
 *                       A heard, GetActiveWindow of A is A's window
 *   CASE.read=nc,app,active,foreground   after A read its messages: the
 *                       WM_NCACTIVATE(FALSE) and WM_ACTIVATEAPP(FALSE) heard
 *                       while reading, GetActiveWindow of A is A's window,
 *                       who is in front (1 A, 2 the other window, 0 none)
 *
 * C:\FGHAND\RESULT.TXT and COM1 get the lines, the last on COM1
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

static void run_b(void)
{
    WNDCLASSA c;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundHandoffB";
    RegisterClassA(&c);
    ShowWindow(CreateWindowExA(0, c.lpszClassName, "B", WS_OVERLAPPEDWINDOW, 360, 300, 220, 140, 0, 0, c.hInstance,
                               0),
               SW_SHOWNOACTIVATE);
    pump(60000);
    ExitProcess(0);
}

static HWND window, field, second_window;
static int phase, nc_false[4], act_inactive[4], app_false[4], app_true[4];
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (w == window && message == WM_NCACTIVATE && !wp)
        ++nc_false[phase];
    if (w == window && message == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE)
        ++act_inactive[phase];
    if (w == window && message == WM_ACTIVATEAPP)
        ++(wp ? app_true : app_false)[phase];
    return DefWindowProcA(w, message, wp, lp);
}
static DWORD WINAPI second_thread(void *ready)
{
    WNDCLASSA c;
    MSG m;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundHandoffSecond";
    RegisterClassA(&c);
    second_window = CreateWindowExA(0, c.lpszClassName, "second", WS_OVERLAPPEDWINDOW, 360, 40, 220, 140, 0, 0,
                                    c.hInstance, 0);
    ShowWindow(second_window, SW_SHOWNOACTIVATE);
    SetEvent((HANDLE)ready);
    while (GetMessageA(&m, 0, 0, 0) > 0)
        DispatchMessageA(&m);
    return 0;
}
static void own_the_front(void)
{
    SetForegroundWindow(window);
    SetFocus(field);
    pump(400);
    keybd_event(VK_SHIFT, 0x2a, 0, 0);
    keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
    pump(400);
}
static void handoff(const char *name, HWND other)
{
    char text[160];
    BOOL answer;
    int i;
    own_the_front();
    for (i = 0; i < 4; ++i)
        nc_false[i] = act_inactive[i] = app_false[i] = app_true[i] = 0;
    phase = 1;
    answer = SetForegroundWindow(other);
    wsprintfA(text, "%s.call=%d,%d,%d,%d,%d", name, answer != 0, GetActiveWindow() == window, nc_false[1],
              act_inactive[1], app_false[1]);
    line(text);
    phase = 2;
    SetFocus(field);
    wsprintfA(text, "%s.focus=%d,%d", name, app_true[1] + app_true[2], GetActiveWindow() == window);
    line(text);
    phase = 3;
    pump(1000);
    {
        HWND front = GetForegroundWindow();
        wsprintfA(text, "%s.read=%d,%d,%d,%d", name, nc_false[3], app_false[3], GetActiveWindow() == window,
                  !front ? 0 : front == window ? 1 : front == other ? 2 : 3);
    }
    line(text);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    char command[MAX_PATH + 8];
    const char *p;
    HANDLE ready;
    HWND b = 0;
    int i;
    for (p = GetCommandLineA(); *p; ++p)
        if (!lstrcmpA(p, " b"))
            run_b();
    CreateDirectoryA("C:\\FGHAND", 0);
    out = CreateFileA("C:\\FGHAND\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    ready = CreateEventA(0, TRUE, FALSE, 0);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundHandoffA";
    RegisterClassA(&c);
    window = CreateWindowExA(0, c.lpszClassName, "A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200, 0, 0,
                             c.hInstance, 0);
    field = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE, 10, 10, 200, 24, window, 0,
                            c.hInstance, 0);
    CreateThread(0, 0, second_thread, ready, 0, 0);
    WaitForSingleObject(ready, 5000);
    ZeroMemory(&start, sizeof start);
    start.cb = sizeof start;
    GetModuleFileNameA(0, command, MAX_PATH);
    lstrcatA(command, " b");
    if (CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &start, &process))
        for (i = 0; i < 100 && !(b = FindWindowA("ForegroundHandoffB", 0)); ++i)
            pump(100);
    pump(500);
    handoff("own", second_window);
    if (b)
        handoff("other", b);
    else
        line("other=none");
    if (b)
    {
        TerminateProcess(process.hProcess, 0);
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
    }
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
