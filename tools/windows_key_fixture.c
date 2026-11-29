/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The Windows key with R, typed with keybd_event, opens the Run box of the
 * shell (tools/test_windows_key_host.py).
 *
 * The program presses the left Windows key, R, and lets both go, as
 * keybd_event, then waits up to eight seconds for a visible dialog box of
 * the shell's process titled "Run", writes whether it came and closes it
 * with Esc: once while no window of the program is there, and once with a
 * window of the program in front, whose thread then waits (Sleep) and reads
 * no messages:
 *
 *   desktop=found  desktop.closed=gone
 *   front=the program's window is the foreground
 *   window=found   window.closed=gone
 *
 * Every line goes into C:\WINKEY\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 * C:\WINKEY\DONE.TXT marks the end.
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
    char row[300];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}
static HWND run_box(void)
{
    DWORD shell = 0, owner = 0;
    HWND h = FindWindowA("#32770", "Run");
    GetWindowThreadProcessId(FindWindowA("Shell_TrayWnd", 0), &shell);
    if (h)
        GetWindowThreadProcessId(h, &owner);
    return h && IsWindowVisible(h) && owner == shell ? h : 0;
}

/* Windows key + R as keybd_event, then up to eight seconds for the Run box,
   which Esc closes again. */
static void press(const char *name)
{
    char text[100];
    const DWORD started = GetTickCount();
    HWND box = 0;
    keybd_event(VK_LWIN, 0x5b, KEYEVENTF_EXTENDEDKEY, 0);
    Sleep(50);
    keybd_event('R', 0x13, 0, 0);
    Sleep(50);
    keybd_event('R', 0x13, KEYEVENTF_KEYUP, 0);
    Sleep(50);
    keybd_event(VK_LWIN, 0x5b, KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);
    while (!(box = run_box()) && GetTickCount() - started < 8000)
        Sleep(100);
    wsprintfA(text, "%s=%d", name, box != 0);
    line(text);
    if (box)
    {
        SetForegroundWindow(box);
        Sleep(300);
        keybd_event(VK_ESCAPE, 1, 0, 0);
        keybd_event(VK_ESCAPE, 1, KEYEVENTF_KEYUP, 0);
        Sleep(1500);
        if (run_box())
            PostMessageA(box, WM_CLOSE, 0, 0);
        Sleep(500);
        wsprintfA(text, "%s.closed=%d", name, !IsWindowVisible(box));
        line(text);
    }
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND own;
    MSG m;
    DWORD started;
    char text[100];
    CreateDirectoryA("C:\\WINKEY", 0);
    out = CreateFileA("C:\\WINKEY\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    Sleep(500);
    press("desktop");
    /* A window of the program in front, whose thread then waits without
       reading its messages. */
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "WindowsKeyOwn";
    RegisterClassA(&c);
    own = CreateWindowExA(0, c.lpszClassName, "Own", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 300, 200, 0, 0,
                          c.hInstance, 0);
    SetForegroundWindow(own);
    for (started = GetTickCount(); GetTickCount() - started < 1000;)
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
    wsprintfA(text, "front=%d", GetForegroundWindow() == own);
    line(text);
    press("window");
    DestroyWindow(own);
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    /* The end, for a host that waits for it. */
    CloseHandle(CreateFileA("C:\\WINKEY\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    ExitProcess(0);
}
