/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The acceleration of a relative mouse_event (tools/test_mouse_acceleration_host.py).

   ACCEL.EXE sets the thresholds and the speed of SPI_SETMOUSE and the
   pointer speed of SPI_SETMOUSESPEED, case by case, and moves the pointer
   with mouse_event: single movements from SetCursorPos(100, 240), three on
   both axes from SetCursorPos(300, 200), ten single mickeys in a row, and
   an absolute movement to the middle of the screen. C:\ACCEL.TXT gets one
   line per case, "K name t=T1,T2,SPEED sens=S: mickeys>pixels ...", and the
   lines of the other movements, the same lines the measurement in Windows
   98 SE and 95 OSR2 wrote. */
#include <windows.h>
#include <stdarg.h>

#ifndef SPI_GETMOUSESPEED
#define SPI_GETMOUSESPEED 112
#define SPI_SETMOUSESPEED 113
#endif

static HANDLE out = INVALID_HANDLE_VALUE;

static void say(const char *format, ...)
{
    char text[400];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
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
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
}
static void accel_case(const char *label, int t1, int t2, int speed, int sensitivity)
{
    static const int moves[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 20, 30, 40};
    int mouse[3] = {t1, t2, speed}, i, used;
    char line[400];
    POINT p;
    SystemParametersInfoA(SPI_SETMOUSE, 0, mouse, 0);
    if (sensitivity) SystemParametersInfoA(SPI_SETMOUSESPEED, 0, (void *)(INT_PTR)sensitivity, 0);
    used = wsprintfA(line, "K %s t=%d,%d,%d sens=%d:", label, t1, t2, speed, sensitivity);
    for (i = 0; i < (int)(sizeof moves / sizeof *moves); ++i)
    {
        SetCursorPos(100, 240);
        mouse_event(MOUSEEVENTF_MOVE, moves[i], 0, 0, 0);
        rest(20);
        GetCursorPos(&p);
        used += wsprintfA(line + used, " %d>%d", moves[i], p.x - 100);
    }
    say("%s", line);
    SetCursorPos(300, 200);
    mouse_event(MOUSEEVENTF_MOVE, 8, 1, 0, 0);
    rest(20);
    GetCursorPos(&p);
    say("K %s diag 8,1 > %d,%d", label, p.x - 300, p.y - 200);
    SetCursorPos(300, 200);
    mouse_event(MOUSEEVENTF_MOVE, 1, 8, 0, 0);
    rest(20);
    GetCursorPos(&p);
    say("K %s diag 1,8 > %d,%d", label, p.x - 300, p.y - 200);
    SetCursorPos(300, 200);
    mouse_event(MOUSEEVENTF_MOVE, -12, -3, 0, 0);
    rest(20);
    GetCursorPos(&p);
    say("K %s diag -12,-3 > %d,%d", label, p.x - 300, p.y - 200);
    SetCursorPos(100, 240);
    used = wsprintfA(line, "K %s singles:", label);
    for (i = 0; i < 10; ++i)
    {
        mouse_event(MOUSEEVENTF_MOVE, 1, 0, 0, 0);
        rest(10);
        GetCursorPos(&p);
        used += wsprintfA(line + used, " %d", p.x - 100);
    }
    say("%s", line);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, 32768, 32768, 0, 0);
    rest(20);
    GetCursorPos(&p);
    say("K %s absolute centre > %d,%d", label, p.x, p.y);
}

void mainCRTStartup(void)
{
    int sensitivity = -1, windows98;
    DWORD version = GetVersion();
    out = CreateFileA("C:\\ACCEL.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    windows98 = LOBYTE(LOWORD(version)) == 4 && HIBYTE(LOWORD(version)) >= 10;
    /* The thresholds the measured installations start with. */
    accel_case("default", 2, 0, 1, 0);
    accel_case("off", 0, 0, 0, 0);
    accel_case("one", 6, 10, 1, 0);
    accel_case("two", 6, 10, 2, 0);
    accel_case("low", 4, 12, 2, 0);
    if (windows98)
    {
        SystemParametersInfoA(SPI_GETMOUSESPEED, 0, &sensitivity, 0);
        accel_case("s1", 0, 0, 0, 1);
        accel_case("s5", 0, 0, 0, 5);
        accel_case("s15", 0, 0, 0, 15);
        accel_case("s20", 0, 0, 0, 20);
        accel_case("s5two", 6, 10, 2, 5);
        accel_case("s20two", 6, 10, 2, 20);
        SystemParametersInfoA(SPI_SETMOUSESPEED, 0, (void *)(INT_PTR)(sensitivity > 0 ? sensitivity : 10), 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
