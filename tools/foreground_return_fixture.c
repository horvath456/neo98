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
static int activeapp;
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_ACTIVATEAPP && wp && w == window)
        ++activeapp;
    return DefWindowProcA(w, message, wp, lp);
}
static int who(HWND h)
{
    return !h ? 0 : h == window || h == other ? 1 : h == b_window ? 2 : 3;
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
        if (!lstrcmpA(p, " b"))
            run_b();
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
