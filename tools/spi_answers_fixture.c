/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What SystemParametersInfo answers for the actions Windows 98 added
   (tools/test_spi_answers_host.py).

   SPIANS.EXE asks each action with a buffer of CDh bytes and the last error
   set to 0, and writes "W get N r=R err=E value=V" to C:\SPIANS.TXT, then
   sets 105 and 107 to their own values ("W set N r=R err=E"), and on
   Windows 95 the set actions of the preferences mask and 113 as well. The
   same lines the program wrote in Windows 98 SE and 95 OSR2 under QEMU. */
#include <windows.h>
#include <stdarg.h>

static HANDLE out = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[200];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
}

void mainCRTStartup(void)
{
    static const UINT gets[] = {74, 94, 98, 100, 102, 104, 106, 108, 110, 112, 114, 0x1000, 0x1002, 0x1004, 0x1006,
                                0x1008, 0x100A, 0x100C, 0x100E, 0x1010, 0x1012, 0x1014, 0x2000, 0x2002, 0x2004};
    DWORD version = GetVersion(), lines = 0, delay = 0;
    int i, r, windows98 = LOBYTE(LOWORD(version)) == 4 && HIBYTE(LOWORD(version)) >= 10;
    out = CreateFileA("C:\\SPIANS.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    for (i = 0; i < (int)(sizeof gets / sizeof *gets); ++i)
    {
        DWORD value[16];
        FillMemory(value, sizeof value, 0xcd);
        SetLastError(0);
        r = SystemParametersInfoA(gets[i], 0, value, 0);
        say("W get %u r=%d err=%lu value=%08lx", gets[i], r, GetLastError(), value[0]);
    }
    SystemParametersInfoA(104, 0, &lines, 0);
    SystemParametersInfoA(106, 0, &delay, 0);
    SetLastError(0);
    r = SystemParametersInfoA(105, lines ? lines : 3, 0, 0);
    say("W set 105 r=%d err=%lu", r, GetLastError());
    SetLastError(0);
    r = SystemParametersInfoA(107, delay ? delay : 400, 0, 0);
    say("W set 107 r=%d err=%lu", r, GetLastError());
    if (!windows98)
    {
        static const UINT sets[] = {0x1001, 0x1003, 0x1005, 0x1007, 0x1009, 0x100B, 0x2001, 113};
        for (i = 0; i < (int)(sizeof sets / sizeof *sets); ++i)
        {
            SetLastError(0);
            r = SystemParametersInfoA(sets[i], 0, 0, 0);
            say("W set %u r=%d err=%lu", sets[i], r, GetLastError());
        }
    }
    CloseHandle(out);
    ExitProcess(0);
}
