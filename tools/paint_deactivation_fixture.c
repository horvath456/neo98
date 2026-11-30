/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A message posted to the window in front just before another program takes
 * the foreground, while the window paints an edit control
 * (tools/test_paint_deactivation_host.py, docs/ACTIVATION-QUEUES.md).
 *
 * Process A has its window in front, with the last input and an edit field
 * that has the focus, and a menu bar it draws itself (MF_OWNERDRAW, as
 * the menus of some programs and of shells that restyle them). It starts B,
 * a copy of itself, which makes a window without showing it and waits. A
 * invalidates the field, redraws its menu bar and reads its messages with
 * GetMessage. When the field paints it asks A's window for its colours
 * (WM_CTLCOLOREDIT); there A lets B go and waits until B is done.
 * B posts WM_APP to A's window and shows its own (ShowWindow(SW_SHOWNORMAL),
 * which takes the foreground with B's start permission): the posted message
 * and the deactivation of A's queue wait together for A's next message read.
 * Windows 98 SE and 95 OSR2 answer order=PNA.
 *
 *   start=1,1           A in front and its field with the focus before
 *   paint=1             B went during the field's paint
 *   switch=1            B's window in front when its ShowWindow returned
 *   order=...           what A's window heard afterwards, in this order:
 *                       N WM_NCACTIVATE(FALSE), A WM_ACTIVATE(WA_INACTIVE),
 *                       P the posted WM_APP
 *   front=2             who is in front at the end (1 A, 2 B's window,
 *                       0 none)
 *
 * C:\PAINTDEA\RESULT.TXT and COM1 get the lines, the last on COM1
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

static HWND window, field, b_window;
static HANDLE go, done;
static volatile LONG armed, painted;
static char order[16];
static int heard;
static void hear(char c)
{
    if (heard < (int)sizeof order - 1)
        order[heard++] = c;
}

/* ---- B ---- */
static void run_b(void)
{
    WNDCLASSA c;
    HWND w, a;
    HANDLE ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, "PaintDeactivationReady");
    HANDLE b_go = OpenEventA(SYNCHRONIZE, FALSE, "PaintDeactivationGo");
    HANDLE b_done = OpenEventA(EVENT_MODIFY_STATE, FALSE, "PaintDeactivationDone");
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "PaintDeactivationB";
    RegisterClassA(&c);
    w = CreateWindowExA(0, c.lpszClassName, "B", WS_OVERLAPPEDWINDOW, 380, 60, 260, 180, 0, 0, c.hInstance, 0);
    SetEvent(ready);
    WaitForSingleObject(b_go, 60000);
    a = FindWindowA("PaintDeactivationA", 0);
    PostMessageA(a, WM_APP, GetForegroundWindow() == a, 0);
    ShowWindow(w, SW_SHOWNORMAL);
    PostMessageA(a, WM_APP + 1, GetForegroundWindow() == w, 0);
    SetEvent(b_done);
    pump(20000);
    ExitProcess(0);
}

/* ---- A ---- */
static LONG switched = -1;
static void let_b_go(void)
{
    armed = 0;
    painted = 1;
    SetEvent(go);
    WaitForSingleObject(done, 10000);
}
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_CTLCOLOREDIT && (HWND)lp == field && armed)
        let_b_go();
    if (message == WM_MEASUREITEM && ((MEASUREITEMSTRUCT *)lp)->CtlType == ODT_MENU)
    {
        ((MEASUREITEMSTRUCT *)lp)->itemWidth = 40;
        ((MEASUREITEMSTRUCT *)lp)->itemHeight = 16;
        return TRUE;
    }
    if (message == WM_DRAWITEM && ((DRAWITEMSTRUCT *)lp)->CtlType == ODT_MENU)
    {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp;
        FillRect(d->hDC, &d->rcItem, (HBRUSH)(COLOR_MENU + 1));
        TextOutA(d->hDC, d->rcItem.left + 4, d->rcItem.top + 1, "File", 4);
        return TRUE;
    }
    if (painted && message == WM_NCACTIVATE && !wp)
        hear('N');
    if (painted && message == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE)
        hear('A');
    if (message == WM_APP)
    {
        hear('P');
        return 0;
    }
    if (message == WM_APP + 1)
    {
        switched = (LONG)wp;
        return 0;
    }
    return DefWindowProcA(w, message, wp, lp);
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
    HANDLE b_ready;
    MSG m;
    HMENU menu;
    int tries, steady;
    for (p = GetCommandLineA(); *p; ++p)
        if (!lstrcmpA(p, " b"))
            run_b();
    CreateDirectoryA("C:\\PAINTDEA", 0);
    out = CreateFileA("C:\\PAINTDEA\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    go = CreateEventA(0, TRUE, FALSE, "PaintDeactivationGo");
    done = CreateEventA(0, TRUE, FALSE, "PaintDeactivationDone");
    b_ready = CreateEventA(0, TRUE, FALSE, "PaintDeactivationReady");
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "PaintDeactivationA";
    RegisterClassA(&c);
    menu = CreateMenu();
    AppendMenuA(menu, MF_OWNERDRAW, 1, 0);
    window = CreateWindowExA(0, c.lpszClassName, "A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200, 0, menu,
                             c.hInstance, 0);
    field = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "text", WS_CHILD | WS_VISIBLE, 10, 10, 200, 24, window, 0,
                            c.hInstance, 0);
    /* Under QEMU the Welcome box of Windows comes after A and is closed by
       the measuring tool: A takes the foreground back when it is gone. */
    for (tries = 0, steady = 0; tries < 960 && steady < 4; ++tries)
    {
        HWND front = GetForegroundWindow();
        if (front == window)
        {
            ++steady;
            pump(500);
            continue;
        }
        steady = 0;
        if (front)
        {
            DWORD other = GetWindowThreadProcessId(front, 0);
            AttachThreadInput(GetCurrentThreadId(), other, TRUE);
            SetForegroundWindow(window);
            AttachThreadInput(GetCurrentThreadId(), other, FALSE);
        }
        else
            SetForegroundWindow(window);
        pump(500);
    }
    SetFocus(field);
    pump(500);
    keybd_event(VK_SHIFT, 0x2a, 0, 0);
    keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
    pump(500);
    wsprintfA(text, "start=%d,%d", who(GetForegroundWindow()), GetFocus() == field);
    if (who(GetForegroundWindow()) == 3)
    {
        lstrcatA(text, ",");
        GetClassNameA(GetForegroundWindow(), text + lstrlenA(text), 64);
    }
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
    b_window = FindWindowA("PaintDeactivationB", 0);
    /* A waits in GetMessage, as a program's message loop does. */
    armed = 1;
    InvalidateRect(field, 0, TRUE);
    DrawMenuBar(window);
    SetTimer(window, 7, 1500, 0);
    while (GetMessageA(&m, 0, 0, 0) > 0)
    {
        if (m.message == WM_TIMER && m.hwnd == window && m.wParam == 7)
            break;
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    KillTimer(window, 7);
    wsprintfA(text, "paint=%d", (int)painted);
    line(text);
    wsprintfA(text, "switch=%d", (int)switched);
    line(text);
    order[heard] = 0;
    wsprintfA(text, "order=%s", order);
    line(text);
    wsprintfA(text, "front=%d", who(GetForegroundWindow()));
    line(text);
    TerminateProcess(process.hProcess, 0);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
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
