/* SPDX-License-Identifier: GPL-2.0-or-later */
/* USER timers of destroyed windows and of ended threads leave their slots
   free (tools/test_timer_slots_host.py, docs/USER-TIMERS.md).

   A thread makes a window, sets four timers on it and a timer of the thread,
   destroys the window or leaves it to the end of the thread, and ends; sixty
   such threads in a row. Windows 98 then has as many timers to give as at
   the start, and a later thread does not receive WM_TIMER for a timer of an
   earlier one. Prints TIMER SLOTS PASS with OutputDebugStringA. */
#include <windows.h>

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }
static VOID CALLBACK thread_timer(HWND h, UINT m, UINT_PTR id, DWORD t) {}
static volatile LONG failures, foreign;

static DWORD WINAPI worker(LPVOID p)
{
    int i;
    HWND h = CreateWindowA("TSLOTS", "", WS_OVERLAPPED, 0, 0, 10, 10, 0, 0, 0, 0);
    for (i = 1; i <= 4; ++i)
        if (!SetTimer(h, i, 50, 0)) InterlockedIncrement(&failures);
    if (!SetTimer(0, 0, 50, thread_timer)) InterlockedIncrement(&failures);
    if (p) DestroyWindow(h);
    return 0;
}

/* A new thread pumps its messages for a while: a WM_TIMER for it can only
   come from a timer an ended thread left behind. */
static DWORD WINAPI listener(LPVOID p)
{
    MSG m; DWORD end = GetTickCount() + 400;
    while ((LONG)(GetTickCount() - end) < 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            if (m.message == WM_TIMER) InterlockedIncrement(&foreign);
        Sleep(10);
    }
    return 0;
}

static int capacity(HWND h)
{
    int n = 0, i;
    while (n < 1000 && SetTimer(h, 100 + n, 5000, 0)) ++n;
    for (i = 0; i < n; ++i) KillTimer(h, 100 + i);
    return n;
}

static void run(LPTHREAD_START_ROUTINE routine, LPVOID p)
{
    DWORD id; HANDLE t = CreateThread(0, 0, routine, p, 0, &id);
    WaitForSingleObject(t, 20000);
    CloseHandle(t);
}

void mainCRTStartup(void)
{
    WNDCLASSA c; HWND main; int i, before, destroyed, left; char text[200];
    ZeroMemory(&c, sizeof c); c.lpfnWndProc = proc; c.lpszClassName = "TSLOTS"; RegisterClassA(&c);
    main = CreateWindowA("TSLOTS", "", WS_OVERLAPPED, 0, 0, 10, 10, 0, 0, 0, 0);
    before = capacity(main);
    for (i = 0; i < 60; ++i) run(worker, (LPVOID)1);
    destroyed = capacity(main);
    for (i = 0; i < 60; ++i) run(worker, 0);
    left = capacity(main);
    for (i = 0; i < 4; ++i) run(listener, 0);
    wsprintfA(text, "TIMER SLOTS before=%d after-destroyed=%d after-thread-end=%d failures=%d foreign=%d",
              before, destroyed, left, (int)failures, (int)foreign);
    OutputDebugStringA(text);
    {   /* the same line in C:\TSLOTS.TXT, for Windows 98 itself */
        DWORD n; HANDLE f = CreateFileA("C:\\TSLOTS.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        WriteFile(f, text, lstrlenA(text), &n, 0); CloseHandle(f);
    }
    if (before >= 64 && destroyed == before && left == before && !failures && !foreign)
        OutputDebugStringA("TIMER SLOTS PASS");
    ExitProcess(0);
}
