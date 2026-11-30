/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Which windows of a process behind the one in front may take the foreground
 * (tools/test_foreground_system_host.py, docs/ACTIVATION-QUEUES.md).
 *
 * Process A has its window in front and takes a key (keybd_event of Shift)
 * before every case, so that the last input is A's and no process holds its
 * start permission any more. B, a copy of A started at the beginning, has
 * three threads besides its main thread that made their queues then
 * (PeekMessage) and wait for A's commands. In each case one thread of B
 * shows a window, A waits and writes who is in front:
 *
 *   CASE=foreground,answer   foreground 1 A, 2 the case's window of B,
 *                            3 another window; answer: what the call of
 *                            the case returned (SetForegroundWindow), else -
 *
 *   set       B's main thread: a window shown without the activation, then
 *             SetForegroundWindow on it
 *   dialog    B's main thread: a dialog with DS_SETFOREGROUND
 *   show      B's main thread: ShowWindow(SW_SHOWNORMAL)
 *   sys2dlg   thread 2 calls RegisterSystemThread(2, 0) (as MPREXE's thread
 *             for a request), then a dialog with DS_SETFOREGROUND
 *   sys2show  thread 3, RegisterSystemThread(2, 0), ShowWindow
 *   sys2set   thread 3 again: a window shown without the activation, then
 *             SetForegroundWindow on it
 *   sys4show  thread 4, RegisterSystemThread(4, 0), ShowWindow
 *   sys4again thread 4 again, ShowWindow of another window
 *   newshow   a thread B starts after A's key shows a window
 *   newquiet  a thread B starts after A's key ends without a call of USER;
 *             then B's main thread shows a window
 *
 * C:\FGSYS\RESULT.TXT and COM1 get the lines, the last on COM1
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

#define COMMAND (WM_APP + 1)
#define ANSWER (WM_APP + 2)
#define CLEAN (WM_APP + 3)

/* ---- B ---- */
typedef VOID(WINAPI *RegisterSystemThreadProc)(DWORD, DWORD);
static RegisterSystemThreadProc register_system;
static HWND a_window;
static DWORD worker_ids[5];
static HWND made[64];
static int made_count;

static void remember(HWND h)
{
    if (made_count < 64)
        made[made_count++] = h;
}
static HWND plain(const char *title, int x)
{
    HWND h = CreateWindowExA(0, "ForegroundSystemB", title, WS_OVERLAPPEDWINDOW, x, 300, 200, 120, 0, 0,
                             GetModuleHandleA(0), 0);
    remember(h);
    return h;
}
static INT_PTR CALLBACK dialog_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    (void)w, (void)wp, (void)lp;
    return message == WM_INITDIALOG;
}
static HWND dialog(void)
{
    /* A template in memory: DS_SETFOREGROUND, visible, no controls. */
    static WORD words[64];
    DLGTEMPLATE *t = (DLGTEMPLATE *)words;
    HWND h;
    memset(words, 0, sizeof words);
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE | DS_MODALFRAME | DS_SETFOREGROUND;
    t->x = 160;
    t->y = 150;
    t->cx = 120;
    t->cy = 50;
    h = CreateDialogIndirectParamA(GetModuleHandleA(0), t, 0, dialog_procedure, 0);
    remember(h);
    return h;
}
static void answer(int which, int value)
{
    PostMessageA(a_window, ANSWER, which, value);
}
static void run_case(int which)
{
    HWND h;
    int value = -1;
    switch (which)
    {
    case 1: /* set */
    case 6: /* sys2set */
        h = plain("set", 40);
        ShowWindow(h, SW_SHOWNA);
        value = SetForegroundWindow(h) != 0;
        break;
    case 2: /* dialog */
    case 4: /* sys2dlg */
        if (which == 4)
            register_system(2, 0);
        dialog();
        break;
    case 3: /* show */
    case 5: /* sys2show */
    case 7: /* sys4show */
    case 8: /* sys4again */
    case 9: /* newshow */
    case 10: /* newquiet, on the main thread */
        if (which == 5)
            register_system(2, 0);
        if (which == 7)
            register_system(4, 0);
        h = plain("show", 260);
        ShowWindow(h, SW_SHOWNORMAL);
        break;
    }
    answer(which, value);
}
static void clean(void)
{
    int i;
    for (i = 0; i < made_count; ++i)
        if (IsWindow(made[i]) && GetWindowThreadProcessId(made[i], 0) == GetCurrentThreadId())
            DestroyWindow(made[i]);
}
static DWORD WINAPI worker(void *ready)
{
    MSG m;
    PeekMessageA(&m, 0, 0, 0, PM_NOREMOVE); /* the thread's queue, now */
    SetEvent((HANDLE)ready);
    while (GetMessageA(&m, 0, 0, 0) > 0)
    {
        if (m.message == COMMAND)
            run_case((int)m.wParam);
        else if (m.message == CLEAN)
            clean();
        else
            DispatchMessageA(&m);
    }
    return 0;
}
static DWORD WINAPI new_shows(void *unused)
{
    MSG m;
    (void)unused;
    run_case(9);
    while (GetMessageA(&m, 0, 0, 0) > 0)
    {
        if (m.message == CLEAN)
        {
            clean();
            break;
        }
        DispatchMessageA(&m);
    }
    return 0;
}
static DWORD WINAPI new_quiet(void *unused)
{
    (void)unused;
    Sleep(100);
    return 0;
}
static LRESULT CALLBACK control_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == COMMAND)
    {
        const int which = (int)wp;
        if (which == 4)
            PostThreadMessageA(worker_ids[0], COMMAND, which, 0);
        else if (which == 5 || which == 6)
            PostThreadMessageA(worker_ids[1], COMMAND, which, 0);
        else if (which == 7 || which == 8)
            PostThreadMessageA(worker_ids[2], COMMAND, which, 0);
        else if (which == 9)
            CreateThread(0, 0, new_shows, 0, 0, &worker_ids[3]);
        else if (which == 10)
        {
            HANDLE t = CreateThread(0, 0, new_quiet, 0, 0, 0);
            WaitForSingleObject(t, 5000);
            CloseHandle(t);
            run_case(10);
        }
        else
            run_case(which);
        return 0;
    }
    if (message == CLEAN)
    {
        int i;
        for (i = 0; i < 4; ++i)
            if (worker_ids[i])
                PostThreadMessageA(worker_ids[i], CLEAN, 0, 0);
        clean();
        return 0;
    }
    return DefWindowProcA(w, message, wp, lp);
}
static void run_b(void)
{
    WNDCLASSA c;
    HANDLE ready = CreateEventA(0, FALSE, FALSE, 0);
    HWND control;
    MSG m;
    int i;
    register_system = (RegisterSystemThreadProc)GetProcAddress(GetModuleHandleA("USER32.DLL"),
                                                               "RegisterSystemThread");
    a_window = FindWindowA("ForegroundSystemA", "A");
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundSystemB";
    RegisterClassA(&c);
    c.lpfnWndProc = control_procedure;
    c.lpszClassName = "ForegroundSystemControl";
    RegisterClassA(&c);
    for (i = 0; i < 3; ++i)
    {
        CreateThread(0, 0, worker, ready, 0, &worker_ids[i]);
        WaitForSingleObject(ready, 5000);
    }
    control = CreateWindowExA(0, "ForegroundSystemControl", "", WS_POPUP, 0, 0, 1, 1, 0, 0, c.hInstance, 0);
    (void)control;
    while (GetMessageA(&m, 0, 0, 0) > 0)
    {
        if (!IsDialogMessageA(GetActiveWindow(), &m))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
    ExitProcess(0);
}

/* ---- A ---- */
static HWND window, field, control;
static int answered = -1, answered_value;
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == ANSWER)
    {
        answered = (int)wp;
        answered_value = (int)lp;
        return 0;
    }
    return DefWindowProcA(w, message, wp, lp);
}
static int who(HWND h)
{
    char name[64];
    if (!h)
        return 0;
    if (h == window)
        return 1;
    GetClassNameA(h, name, sizeof name);
    if (!lstrcmpA(name, "ForegroundSystemB") || !lstrcmpA(name, "#32770"))
        return GetWindowThreadProcessId(h, 0) != GetCurrentThreadId() ? 2 : 3;
    return 3;
}
static void own_the_front(void)
{
    SetForegroundWindow(window);
    SetFocus(field);
    pump(300);
    keybd_event(VK_SHIFT, 0x2a, 0, 0);
    keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
    pump(400);
}
static void measure(const char *name, int which)
{
    char text[120];
    int i;
    PostMessageA(control, CLEAN, 0, 0);
    pump(400);
    own_the_front();
    answered = -1;
    PostMessageA(control, COMMAND, which, 0);
    for (i = 0; i < 60 && answered != which; ++i)
        pump(50);
    pump(800);
    if (answered != which)
        wsprintfA(text, "%s=none", name);
    else if (answered_value < 0)
        wsprintfA(text, "%s=%d,-", name, who(GetForegroundWindow()));
    else
        wsprintfA(text, "%s=%d,%d", name, who(GetForegroundWindow()), answered_value);
    line(text);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    char command[MAX_PATH + 8];
    const char *p;
    int i;
    for (p = GetCommandLineA(); *p; ++p)
        if (!lstrcmpA(p, " b"))
            run_b();
    CreateDirectoryA("C:\\FGSYS", 0);
    out = CreateFileA("C:\\FGSYS\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundSystemA";
    RegisterClassA(&c);
    window = CreateWindowExA(0, c.lpszClassName, "A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200, 0, 0,
                             c.hInstance, 0);
    field = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE, 10, 10, 200, 24, window, 0,
                            c.hInstance, 0);
    SetForegroundWindow(window);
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
    for (i = 0; i < 100 && !(control = FindWindowA("ForegroundSystemControl", 0)); ++i)
        pump(100);
    pump(1000);
    line(control ? "started=1" : "started=0");
    if (!control)
        goto done;
    measure("set", 1);
    measure("dialog", 2);
    measure("show", 3);
    measure("sys2dlg", 4);
    measure("sys2show", 5);
    measure("sys2set", 6);
    measure("sys4show", 7);
    measure("sys4again", 8);
    measure("newshow", 9);
    measure("newquiet", 10);
    PostMessageA(control, CLEAN, 0, 0);
    pump(500);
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
