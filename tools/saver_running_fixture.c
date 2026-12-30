/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What SPI_GETSCREENSAVERRUNNING (72h) answers (tools/test_saver_running_host.py).

   SAVERUN.EXE asks it, without a saver, around SPI_SCREENSAVERRUNNING
   (61h, the action a saver calls to say it runs), and while Flying Windows
   runs, started in three ways: by DefWindowProc for WM_SYSCOMMAND with
   SC_SCREENSAVE, directly with /s, and by USER itself after the wait of
   the screen saver (60 seconds without input). Each saver is ended by
   moving the pointer.

   Lines, to C:\SAVERUN\OUT.TXT and to COM1:

     start get=RESULT,VALUE
     set1 RESULT previous=N get=RESULT,VALUE
     set0 RESULT previous=N get=RESULT,VALUE
     STEP saver=N get=RESULT,VALUE           while it runs
     STEP ended=N get=RESULT,VALUE           after the pointer moved
   The same program measures the real Windows under QEMU. */
#include <windows.h>
#include <stdarg.h>

#define SAVER "C:\\WINDOWS\\SYSTEM\\FLYING~1.SCR"

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[600];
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
static void rest(DWORD ms)
{
    MSG m;
    DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        /* The time may be over by now: a negative wait would never end. */
        long left = (long)(until - GetTickCount());
        MsgWaitForMultipleObjects(0, 0, FALSE, left > 0 ? left : 0, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
}
static char get_text[32];
static const char *get(void)
{
    BOOL value = 77;
    BOOL result = SystemParametersInfoA(114, 0, &value, 0);
    wsprintfA(get_text, "%d,%d", result, value);
    return get_text;
}
static BOOL CALLBACK find_saver(HWND h, LPARAM l)
{
    char klass[64];
    GetClassNameA(h, klass, sizeof klass);
    if (IsWindowVisible(h) && !lstrcmpA(klass, "WindowsScreenSaverClass"))
    {
        *(HWND *)l = h;
        return FALSE;
    }
    return TRUE;
}
static HWND saver_window(void)
{
    HWND h = 0;
    EnumWindows(find_saver, (LPARAM)&h);
    return h;
}
/* The saver ends at the pointer's movement; whether its window went. */
static int end_saver(void)
{
    int i;
    for (i = 0; i < 8; ++i)
    {
        POINT p;
        GetCursorPos(&p);
        mouse_event(MOUSEEVENTF_MOVE, 20, 20, 0, 0);
        SetCursorPos(p.x + 40 > 600 ? 100 : p.x + 40, p.y + 30 > 400 ? 100 : p.y + 30);
        rest(250);
    }
    rest(2000);
    return !saver_window();
}
static LRESULT CALLBACK procedure(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return DefWindowProcA(h, m, w, l);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND own;
    BOOL previous = 77;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    static char line[] = SAVER " /s";
    int wait = 0;
    CreateDirectoryA("C:\\SAVERUN", 0);
    out = CreateFileA("C:\\SAVERUN\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.hInstance = GetModuleHandleA(0);
    c.lpfnWndProc = procedure;
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "SaverRunning";
    RegisterClassA(&c);
    own = CreateWindowExA(0, "SaverRunning", "Saver running", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, 0, 0,
                          c.hInstance, 0);
    SetForegroundWindow(own);
    rest(1000);

    say("start get=%s", get());
    {
        BOOL r = SystemParametersInfoA(SPI_SCREENSAVERRUNNING, 1, &previous, 0);
        say("set1 %d previous=%d get=%s", r, previous, get());
        previous = 77;
        r = SystemParametersInfoA(SPI_SCREENSAVERRUNNING, 0, &previous, 0);
        say("set0 %d previous=%d get=%s", r, previous, get());
    }

    /* The saver Display Properties would choose, without a password. */
    WritePrivateProfileStringA("boot", "SCRNSAVE.EXE", SAVER, "SYSTEM.INI");
    SystemParametersInfoA(SPI_SETSCREENSAVEACTIVE, 1, 0, SPIF_SENDCHANGE);

    DefWindowProcA(own, WM_SYSCOMMAND, SC_SCREENSAVE, 0);
    rest(4000);
    say("syscommand saver=%d get=%s", saver_window() != 0, get());
    say("syscommand ended=%d get=%s", end_saver(), get());

    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (CreateProcessA(0, line, 0, 0, FALSE, 0, 0, 0, &si, &pi))
    {
        rest(4000);
        say("direct saver=%d get=%s", saver_window() != 0, get());
        say("direct ended=%d get=%s", end_saver(), get());
        WaitForSingleObject(pi.hProcess, 5000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    else
        say("direct start failed %lu", GetLastError());

    /* USER's own start: a minute without input. */
    SetForegroundWindow(own);
    SystemParametersInfoA(SPI_SETSCREENSAVETIMEOUT, 60, 0, SPIF_SENDCHANGE);
    rest(1000);
    while (!saver_window() && wait < 120)
    {
        rest(1000);
        ++wait;
    }
    rest(3000);
    say("idle saver=%d get=%s", saver_window() != 0, get());
    say("idle ended=%d get=%s", end_saver(), get());
    SystemParametersInfoA(SPI_SETSCREENSAVEACTIVE, 0, 0, SPIF_SENDCHANGE);
    WritePrivateProfileStringA("boot", "SCRNSAVE.EXE", 0, "SYSTEM.INI");

    DestroyWindow(own);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
    {
        say("MEASURE_DONE");
        CloseHandle(com);
    }
    CloseHandle(out);
    ExitProcess(0);
}
