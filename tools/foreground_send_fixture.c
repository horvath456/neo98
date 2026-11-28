/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The foreground while the window asked for waits in a SendMessage
 * (tools/test_foreground_send_host.py).
 *
 * Process A has its window in front and starts a copy of itself, B, which
 * shows its window without the activation and then sends A's window a
 * message: B's thread waits in SendMessage. In its answer A calls
 * SetForegroundWindow on B's window and writes what came back and what
 * GetForegroundWindow says then; after the answer, A reads its messages for
 * a moment and writes GetForegroundWindow again. B writes whether its window
 * heard WM_ACTIVATE while its SendMessage waited, or after it.
 *
 *   answer=SetForegroundWindow       now=B,A   (GetForegroundWindow at once)
 *   later=B,A                        (half a second after the answer)
 *   b.during=WM_ACTIVATE while B waited       b.after=WM_ACTIVATE after it
 *
 * C:\FGSEND\RESULT.TXT and COM1 get the lines, the last on COM1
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

static HWND mine, other;
static int sending, heard_during, heard_after;
static char result[256];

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
static void append(const char *text)
{
    lstrcatA(result, text);
}
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_USER + 1)
    {
        /* A, inside its answer to B's SendMessage. */
        char line[96];
        const BOOL answer = SetForegroundWindow((HWND)lp);
        const HWND front = GetForegroundWindow();
        wsprintfA(line, "answer=%d\r\nnow=%d,%d\r\n", answer != 0, front == (HWND)lp, front == w);
        append(line);
        other = (HWND)lp;
        return 1;
    }
    if (message == WM_ACTIVATE && LOWORD(wp) != WA_INACTIVE)
    {
        if (sending)
            heard_during = 1;
        else
            heard_after = 1;
    }
    return DefWindowProcA(w, message, wp, lp);
}
static HWND make(const char *klass, int x)
{
    WNDCLASSA c;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = klass;
    RegisterClassA(&c);
    return CreateWindowExA(0, klass, klass, WS_OVERLAPPEDWINDOW, x, 60, 260, 160, 0, 0, c.hInstance, 0);
}
static void write_out(const char *text)
{
    DWORD n;
    HANDLE out = CreateFileA("C:\\FGSEND\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
    if (out != INVALID_HANDLE_VALUE)
    {
        SetFilePointer(out, 0, 0, FILE_END);
        WriteFile(out, text, lstrlenA(text), &n, 0);
        CloseHandle(out);
    }
}

static void process_b(void)
{
    HWND a;
    char line[96];
    mine = make("FgSendB", 340);
    ShowWindow(mine, SW_SHOWNOACTIVATE);
    UpdateWindow(mine);
    a = FindWindowA("FgSendA", 0);
    sending = 1;
    SendMessageA(a, WM_USER + 1, 0, (LPARAM)mine);
    sending = 0;
    pump(1500);
    wsprintfA(line, "b.during=%d\r\nb.after=%d\r\n", heard_during, heard_after);
    write_out(line);
    DestroyWindow(mine);
}

void mainCRTStartup(void)
{
    const char *p;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char self[MAX_PATH], command[MAX_PATH + 8], line[96];
    HWND front;
    int i;
    for (p = GetCommandLineA(); *p; ++p)
        if (!lstrcmpA(p, " b"))
        {
            process_b();
            ExitProcess(0);
        }
    CreateDirectoryA("C:\\FGSEND", 0);
    DeleteFileA("C:\\FGSEND\\RESULT.TXT");
    mine = make("FgSendA", 40);
    ShowWindow(mine, SW_SHOWNORMAL);
    UpdateWindow(mine);
    SetForegroundWindow(mine);
    pump(1500);
    /* A window in front that stays in front: the Welcome box of a fresh
       Windows comes up meanwhile. */
    for (i = 0; i < 20 && GetForegroundWindow() != mine; ++i)
    {
        SetForegroundWindow(mine);
        pump(500);
    }
    wsprintfA(line, "a.front=%d\r\n", GetForegroundWindow() == mine);
    append(line);
    GetModuleFileNameA(0, self, sizeof self);
    wsprintfA(command, "%s b", self);
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &si, &pi);
    for (i = 0; i < 200 && !other; ++i)
        pump(50);
    pump(500);
    front = GetForegroundWindow();
    wsprintfA(line, "later=%d,%d\r\n", other && front == other, front == mine);
    append(line);
    if (pi.hProcess)
        WaitForSingleObject(pi.hProcess, 10000);
    append("done=1\r\n");
    write_out(result);
    {
        /* B's lines and A's, on COM1 as well. */
        char text[1024];
        DWORD n = 0;
        HANDLE in = CreateFileA("C:\\FGSEND\\RESULT.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0,
                                OPEN_EXISTING, 0, 0);
        HANDLE com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
        if (in != INVALID_HANDLE_VALUE)
        {
            ReadFile(in, text, sizeof text - 1, &n, 0);
            CloseHandle(in);
        }
        if (com != INVALID_HANDLE_VALUE)
        {
            WriteFile(com, text, n, &n, 0);
            WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
            CloseHandle(com);
        }
    }
    ExitProcess(0);
}
