/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The capture of a thread that loses the foreground
 * (tools/test_foreground_capture_host.py, docs/ACTIVATION-QUEUES.md).
 *
 * The first thread has its window in front; a child window of it holds the
 * mouse capture with no button down, as Explorer's Start menu does. Then
 *
 *   other    the second thread shows its window, which takes the foreground,
 *            as a folder window does that finished loading
 *   own      the first thread itself gives the second thread's window the
 *            foreground (SetForegroundWindow)
 *   queue    the first thread activates another window of its own queue
 *
 * Each line has the messages the first thread's windows heard, in order, and
 * whether the child still has the capture (GetCapture of the first thread):
 *
 *   C WM_CANCELMODE   c WM_CAPTURECHANGED   n WM_NCACTIVATE(FALSE)
 *   a WM_ACTIVATE(WA_INACTIVE)   k WM_KILLFOCUS
 *
 * C:\FGCAP\RESULT.TXT gets the lines.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, ready, show, hide, done;
static HWND window, holder, second, other;
static char heard[64];
static volatile int count, recording;

static void line(const char *text)
{
    DWORD n;
    char row[200];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    WriteFile(out, row, lstrlenA(row), &n, 0);
}
static void note(char c)
{
    if (recording && count < (int)sizeof heard - 1)
    {
        heard[count++] = c;
        heard[count] = 0;
    }
}
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (w == holder && message == WM_CANCELMODE) note('C');
    if (w == holder && message == WM_CAPTURECHANGED) note('c');
    if (w == window && message == WM_NCACTIVATE && !wp) note('n');
    if (w == window && message == WM_ACTIVATE && !LOWORD(wp)) note('a');
    if (w == window && message == WM_KILLFOCUS) note('k');
    return DefWindowProcA(w, message, wp, lp);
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
static DWORD WINAPI second_thread(void *unused)
{
    MSG m;
    HANDLE events[2];
    (void)unused;
    events[0] = show;
    events[1] = hide;
    second = CreateWindowExA(0, "ForegroundCapture", "second", WS_OVERLAPPEDWINDOW, 360, 40, 200, 150, 0, 0,
                             GetModuleHandleA(0), 0);
    SetEvent(ready);
    for (;;)
    {
        const DWORD r = MsgWaitForMultipleObjects(2, events, FALSE, INFINITE, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0)
        {
            ShowWindow(second, SW_SHOWNORMAL);
            SetForegroundWindow(second);
            SetEvent(done);
        }
        if (r == WAIT_OBJECT_0 + 1)
        {
            ShowWindow(second, SW_HIDE);
            SetEvent(done);
        }
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
    }
}
/* The first thread's window in front with the last input, its child holds the
 * capture, and the recording starts. */
static void begin(void)
{
    SetForegroundWindow(window);
    SetFocus(window);
    pump(200);
    keybd_event(VK_SHIFT, 0x2a, 0, 0);
    keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
    pump(200);
    SetCapture(holder);
    count = 0;
    heard[0] = 0;
    recording = 1;
}
static void end(const char *name, HWND front)
{
    char text[160];
    pump(500);
    recording = 0;
    wsprintfA(text, "%s=%s,capture=%d,front=%d", name, heard, GetCapture() == holder, GetForegroundWindow() == front);
    line(text);
    ReleaseCapture();
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    DWORD id;
    CreateDirectoryA("C:\\FGCAP", 0);
    out = CreateFileA("C:\\FGCAP\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    ready = CreateEventA(0, FALSE, FALSE, 0);
    show = CreateEventA(0, FALSE, FALSE, 0);
    hide = CreateEventA(0, FALSE, FALSE, 0);
    done = CreateEventA(0, FALSE, FALSE, 0);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ForegroundCapture";
    RegisterClassA(&c);
    other = CreateWindowExA(0, c.lpszClassName, "other", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 240, 200, 150, 0, 0,
                            c.hInstance, 0);
    window = CreateWindowExA(0, c.lpszClassName, "first", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 180, 0, 0,
                             c.hInstance, 0);
    holder = CreateWindowExA(0, c.lpszClassName, "", WS_CHILD | WS_VISIBLE, 10, 10, 100, 60, window, 0, c.hInstance, 0);
    CreateThread(0, 0, second_thread, 0, 0, &id);
    WaitForSingleObject(ready, 5000);

    begin();
    SetEvent(show);
    WaitForSingleObject(done, 5000);
    end("other", second);

    begin();
    SetForegroundWindow(second);
    end("own", second);

    SetEvent(hide);
    WaitForSingleObject(done, 5000);
    begin();
    SetForegroundWindow(other);
    end("queue", other);
    line("done=1");
    CloseHandle(out);
    ExitProcess(0);
}
