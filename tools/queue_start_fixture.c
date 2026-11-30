/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The queue of a process's first thread (tools/test_queue_start_host.py).

   QSTART.EXE: a second thread makes a window visible, which takes the
   foreground with the permission a started process has once. The first
   thread, which has called no USER function but RegisterClassA, then reads
   its messages and makes a window visible: if its first message read
   renewed the permission, as the first use of a queue does for a thread the
   program starts, the window comes to the front. Then a third thread, new
   to USER, makes a window visible.

   Lines, to C:\QSTART\OUT.TXT and to COM1:

     second foreground=N                 the second thread's window
     first foreground=N active=N         the first thread's window
     third foreground=N                  the third thread's window
   (N 1 when the window is the foreground or the active window of its
   thread.) The same program measures the real Windows under QEMU. */
#include <windows.h>
#include <stdarg.h>

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[300];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, lstrlenA(text), &n, 0);
}
static void pump(DWORD ms)
{
    MSG m;
    DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
        MsgWaitForMultipleObjects(0, 0, FALSE, 20, QS_ALLINPUT);
    }
}

static HWND second, third;
static HANDLE ready, done;
static DWORD WINAPI second_thread(LPVOID unused)
{
    MSG m;
    (void)unused;
    second = CreateWindowExA(0, "QueueStart", "Second", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300, 40, 240, 160, 0, 0,
                             GetModuleHandleA(0), 0);
    SetEvent(ready);
    while (GetMessageA(&m, 0, 0, 0) > 0)
        DispatchMessageA(&m);
    return 0;
}
static DWORD WINAPI third_thread(LPVOID unused)
{
    (void)unused;
    third = CreateWindowExA(0, "QueueStart", "Third", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 200, 260, 240, 160, 0, 0,
                            GetModuleHandleA(0), 0);
    pump(1500);
    say("third foreground=%d", GetForegroundWindow() == third);
    DestroyWindow(third);
    SetEvent(done);
    return 0;
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND first;
    DWORD n;
    int i;
    CreateDirectoryA("C:\\QSTART", 0);
    out = CreateFileA("C:\\QSTART\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    for (i = 0; i < (int)sizeof c; ++i)
        ((char *)&c)[i] = 0;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpfnWndProc = DefWindowProcA;
    c.lpszClassName = "QueueStart";
    RegisterClassA(&c);
    ready = CreateEventA(0, TRUE, FALSE, 0);
    done = CreateEventA(0, TRUE, FALSE, 0);
    CloseHandle(CreateThread(0, 0, second_thread, 0, 0, &n));
    WaitForSingleObject(ready, 10000);
    Sleep(1500);
    say("second foreground=%d", GetForegroundWindow() == second);
    pump(500);
    first = CreateWindowExA(0, "QueueStart", "First", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 240, 160, 0, 0,
                            c.hInstance, 0);
    pump(1500);
    say("first foreground=%d active=%d", GetForegroundWindow() == first, GetActiveWindow() == first);
    CloseHandle(CreateThread(0, 0, third_thread, 0, 0, &n));
    WaitForSingleObject(done, 10000);
    pump(500);
    DestroyWindow(first);
    PostMessageA(second, WM_CLOSE, 0, 0);
    pump(500);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
    {
        say("MEASURE_DONE");
        CloseHandle(com);
    }
    CloseHandle(out);
    ExitProcess(0);
}
