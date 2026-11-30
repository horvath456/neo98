/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A read that starts with a posted message and the deactivation of another
 * thread's switch both waiting (tools/test_post_deactivation_host.py,
 * docs/ACTIVATION-QUEUES.md).
 *
 * Process A has its window in front and starts B, a copy of itself, which
 * shows a window of its own without the activation. For each case A stops
 * reading its messages (it waits for an event) and lets B go; B posts
 * WM_APP to A's window and calls SetForegroundWindow on its own window, in
 * this order ("before") or the other ("after"), and lets A read again. A
 * reads with GetMessage, or with PeekMessage(PM_REMOVE) and
 * MsgWaitForMultipleObjects ("peek"), for 700 ms; with "paint" A's client
 * area was invalidated before it stopped reading. A writes what its window
 * heard, in this order:
 *
 *   P  the posted WM_APP            N  WM_NCACTIVATE(FALSE)
 *   A  WM_ACTIVATE(WA_INACTIVE)      W  WM_PAINT
 *
 * as "<case>=<letters>,<front>" with front 2 when B's window is in front at
 * the end, 1 when A's is. Then A takes the foreground back for the next
 * case. "start=1" says A was in front before the first case.
 *
 * C:\POSTDEA\RESULT.TXT and COM1 get the lines, the last on COM1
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

static volatile LONG *mode; /* shared with B: 0 before, 1 after, 2 end */

/* ---- B ---- */
static void run_b(void)
{
    WNDCLASSA c;
    HWND w, a;
    HANDLE ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, "PostDeactivationReady");
    HANDLE b_go = OpenEventA(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, "PostDeactivationGo");
    HANDLE b_done = OpenEventA(EVENT_MODIFY_STATE, FALSE, "PostDeactivationDone");
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "PostDeactivationB";
    RegisterClassA(&c);
    w = CreateWindowExA(0, c.lpszClassName, "B", WS_OVERLAPPEDWINDOW, 420, 60, 260, 180, 0, 0, c.hInstance, 0);
    ShowWindow(w, SW_SHOWNOACTIVATE);
    pump(300);
    SetEvent(ready);
    for (;;)
    {
        while (WaitForSingleObject(b_go, 0) == WAIT_TIMEOUT)
            pump(20);
        ResetEvent(b_go);
        if (*mode == 2)
            break;
        a = FindWindowA("PostDeactivationA", 0);
        if (*mode == 0)
        {
            PostMessageA(a, WM_APP, 0, 0);
            SetForegroundWindow(w);
        }
        else
        {
            SetForegroundWindow(w);
            PostMessageA(a, WM_APP, 0, 0);
        }
        SetEvent(b_done);
    }
    ExitProcess(0);
}

/* ---- A ---- */
static HWND window, b_window;
static int listening;
static char order[32];
static int heard;
static void hear(char c)
{
    if (listening && heard < (int)sizeof order - 1)
        order[heard++] = c;
}
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_NCACTIVATE && !wp)
        hear('N');
    if (message == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE)
        hear('A');
    if (message == WM_APP)
    {
        hear('P');
        return 0;
    }
    if (message == WM_PAINT)
    {
        PAINTSTRUCT ps;
        hear('W');
        BeginPaint(w, &ps);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcA(w, message, wp, lp);
}
static int who(HWND h)
{
    return !h ? 0 : h == window ? 1 : h == b_window ? 2 : 3;
}
static void front(void)
{
    int tries, steady;
    for (tries = 0, steady = 0; tries < 960 && steady < 3; ++tries)
    {
        HWND now = GetForegroundWindow();
        if (now == window)
        {
            ++steady;
            pump(300);
            continue;
        }
        steady = 0;
        if (now && now != b_window)
        {
            DWORD other = GetWindowThreadProcessId(now, 0);
            AttachThreadInput(GetCurrentThreadId(), other, TRUE);
            SetForegroundWindow(window);
            AttachThreadInput(GetCurrentThreadId(), other, FALSE);
        }
        else
            SetForegroundWindow(window);
        pump(300);
    }
}

void mainCRTStartup(void)
{
    static const struct
    {
        const char *name;
        int after, paint, peek;
    } cases[] = {
        {"before", 0, 0, 0},       {"after", 1, 0, 0},       {"before.paint", 0, 1, 0},
        {"after.paint", 1, 1, 0},  {"before.peek", 0, 0, 1}, {"after.peek", 1, 0, 1},
        {"before.paint.peek", 0, 1, 1}, {"after.paint.peek", 1, 1, 1},
    };
    WNDCLASSA c;
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    char command[MAX_PATH + 8], text[160];
    const char *p;
    HANDLE b_ready, go, done, map;
    MSG m;
    DWORD old_timeout = 0;
    unsigned i;
    map = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 64, "PostDeactivationMode");
    mode = map ? (volatile LONG *)MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, 64) : 0;
    for (p = GetCommandLineA(); *p; ++p)
        if (!lstrcmpA(p, " b") && mode)
            run_b();
    CreateDirectoryA("C:\\POSTDEA", 0);
    out = CreateFileA("C:\\POSTDEA\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (!mode)
    {
        line("mapping=0");
        goto end;
    }
    SystemParametersInfoA(0x2000, 0, &old_timeout, 0);
    SystemParametersInfoA(0x2001, 0, 0, 0);
    go = CreateEventA(0, TRUE, FALSE, "PostDeactivationGo");
    done = CreateEventA(0, TRUE, FALSE, "PostDeactivationDone");
    b_ready = CreateEventA(0, TRUE, FALSE, "PostDeactivationReady");
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "PostDeactivationA";
    RegisterClassA(&c);
    window = CreateWindowExA(0, c.lpszClassName, "A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200, 0, 0,
                             c.hInstance, 0);
    front();
    wsprintfA(text, "start=%d", who(GetForegroundWindow()));
    line(text);
    ZeroMemory(&start, sizeof start);
    start.cb = sizeof start;
    GetModuleFileNameA(0, command, MAX_PATH);
    lstrcatA(command, " b");
    if (!CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &start, &process))
    {
        line("started=0");
        goto end;
    }
    WaitForSingleObject(b_ready, 10000);
    b_window = FindWindowA("PostDeactivationB", 0);
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i)
    {
        front();
        pump(300);
        heard = 0;
        if (cases[i].paint)
            InvalidateRect(window, 0, TRUE);
        listening = 1;
        *mode = cases[i].after;
        ResetEvent(done);
        SetEvent(go);
        WaitForSingleObject(done, 10000);
        /* A reads again, as a program's message loop does. */
        SetTimer(window, 7, 700, 0);
        if (!cases[i].peek)
        {
            while (GetMessageA(&m, 0, 0, 0) > 0)
            {
                if (m.message == WM_TIMER && m.hwnd == window && m.wParam == 7)
                    break;
                TranslateMessage(&m);
                DispatchMessageA(&m);
            }
        }
        else
        {
            for (;;)
            {
                if (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
                {
                    if (m.message == WM_TIMER && m.hwnd == window && m.wParam == 7)
                        break;
                    TranslateMessage(&m);
                    DispatchMessageA(&m);
                    continue;
                }
                MsgWaitForMultipleObjects(0, 0, FALSE, 50, QS_ALLINPUT);
            }
        }
        KillTimer(window, 7);
        listening = 0;
        order[heard] = 0;
        wsprintfA(text, "%s=%s,%d", cases[i].name, order, who(GetForegroundWindow()));
        line(text);
    }
    *mode = 2;
    SetEvent(go);
    WaitForSingleObject(process.hProcess, 5000);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    SystemParametersInfoA(0x2001, 0, (void *)old_timeout, 0);
end:
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
