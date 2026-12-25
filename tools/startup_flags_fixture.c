/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * CreateProcess with the flags of STARTUPINFO that ask for a console's size
 * (STARTF_USECOUNTCHARS, 8), its colours (STARTF_USEFILLATTRIBUTE, 10h) and
 * the full screen (STARTF_RUNFULLSCREEN, 20h), and with flags Windows does
 * not define, for a console program (C:\MEAS\CONSIZE.EXE,
 * tools/startup_console_fixture.c) and for a program with windows (this one,
 * started again with "-child"); tools/test_startup_flags_host.py.
 *
 *   start.KIND.CASE=ok | failed ERROR
 *   KIND.CASE.LINE      the child's lines: CONSIZE.TXT of the console program,
 *                       for this program its STARTUPINFO and the place, size
 *                       and show state of its first window (CW_USEDEFAULT,
 *                       ShowWindow(SW_SHOWDEFAULT))
 *
 * Every line goes into C:\MEAS\FLAGS.TXT and, when it opens, to COM1.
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
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, text, lstrlenA(text), &n, 0), WriteFile(out, "\r\n", 2, &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, text, lstrlenA(text), &n, 0), WriteFile(serial, "\r\n", 2, &n, 0);
}

static void child(void)
{
    char text[300];
    STARTUPINFOA info;
    HWND h;
    RECT r;
    out = CreateFileA("C:\\MEAS\\GUI.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    memset(&info, 0, sizeof info);
    info.cb = sizeof info;
    GetStartupInfoA(&info);
    wsprintfA(text, "startup=%lx xcount=%lu ycount=%lu fill=%lx show=%u", info.dwFlags, info.dwXCountChars,
              info.dwYCountChars, info.dwFillAttribute, info.wShowWindow);
    line(text);
    h = CreateWindowExA(0, "STATIC", "child", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, 0, 0,
                        GetModuleHandleA(0), 0);
    ShowWindow(h, SW_SHOWDEFAULT);
    GetWindowRect(h, &r);
    wsprintfA(text, "window=%d,%d,%d,%d iconic=%d zoomed=%d visible=%d", r.left, r.top, r.right, r.bottom,
              IsIconic(h) != 0, IsZoomed(h) != 0, IsWindowVisible(h) != 0);
    line(text);
    DestroyWindow(h);
    line("end");
    CloseHandle(out);
    ExitProcess(0);
}

static char text[16384];
static void relay(const char *file, const char *prefix)
{
    char piece[600];
    DWORD n = 0;
    HANDLE h = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    char *p, *e;
    if (h == INVALID_HANDLE_VALUE)
    {
        wsprintfA(piece, "%snothing", prefix);
        line(piece);
        return;
    }
    ReadFile(h, text, sizeof text - 1, &n, 0);
    CloseHandle(h);
    text[n] = 0;
    for (p = text; *p;)
    {
        for (e = p; *e && *e != '\r' && *e != '\n'; ++e)
            ;
        if (e > p)
        {
            lstrcpyA(piece, prefix);
            lstrcpynA(piece + lstrlenA(piece), p, (int)(e - p) + 1 < 500 ? (int)(e - p) + 1 : 500);
            line(piece);
        }
        while (*e == '\r' || *e == '\n')
            ++e;
        p = e;
    }
}

static DWORD size = sizeof(STARTUPINFOA);
static void start(const char *kind, const char *name, DWORD flags, DWORD x, DWORD y, DWORD fill)
{
    char command[MAX_PATH + 32], piece[200], prefix[64];
    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    const int console = kind[0] == 'c';
    const char *file = console ? "C:\\MEAS\\CONSIZE.TXT" : "C:\\MEAS\\GUI.TXT";
    DeleteFileA(file);
    if (console)
        lstrcpyA(command, "C:\\MEAS\\CONSIZE.EXE");
    else
    {
        GetModuleFileNameA(0, command, MAX_PATH);
        lstrcatA(command, " -child");
    }
    memset(&info, 0, sizeof info);
    info.cb = size;
    info.dwFlags = flags;
    info.dwXCountChars = x;
    info.dwYCountChars = y;
    info.dwFillAttribute = fill;
    if (!CreateProcessA(0, command, 0, 0, FALSE, console ? CREATE_NEW_CONSOLE : 0, 0, 0, &info, &process))
    {
        wsprintfA(piece, "start.%s.%s=failed %lu", kind, name, GetLastError());
        line(piece);
        return;
    }
    wsprintfA(piece, "start.%s.%s=ok", kind, name);
    line(piece);
    WaitForSingleObject(process.hProcess, 30000);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    Sleep(1000);
    wsprintfA(prefix, "%s.%s.", kind, name);
    relay(file, prefix);
}

void WINAPI mainCRTStartup(void)
{
    const char *p;
    for (p = GetCommandLineA(); *p; ++p)
        if (p[0] == '-' && p[1] == 'c' && p[2] == 'h')
            child();
    CreateDirectoryA("C:\\MEAS", 0);
    out = CreateFileA("C:\\MEAS\\FLAGS.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    start("gui", "count", STARTF_USECOUNTCHARS, 100, 50, 0);
    start("gui", "fill", STARTF_USEFILLATTRIBUTE, 0, 0, 0x1e);
    start("gui", "fullscreen", STARTF_RUNFULLSCREEN, 0, 0, 0);
    start("gui", "bit1000", 0x1000, 0, 0, 0);
    start("gui", "bit80000000", 0x80000000, 0, 0, 0);
    size = 0;
    start("gui", "size0", STARTF_USECOUNTCHARS, 100, 50, 0);
    size = sizeof(STARTUPINFOA);
    start("con", "none", 0, 0, 0, 0);
    start("con", "count100x50", STARTF_USECOUNTCHARS, 100, 50, 0);
    start("con", "count80x50", STARTF_USECOUNTCHARS, 80, 50, 0);
    start("con", "count80x43", STARTF_USECOUNTCHARS, 80, 43, 0);
    start("con", "count40x10", STARTF_USECOUNTCHARS, 40, 10, 0);
    start("con", "fill1e", STARTF_USEFILLATTRIBUTE, 0, 0, 0x1e);
    start("con", "fill1e9f", STARTF_USEFILLATTRIBUTE, 0, 0, 0x9f1e);
    start("con", "both", STARTF_USECOUNTCHARS | STARTF_USEFILLATTRIBUTE, 80, 50, 0x2f);
    start("con", "bit1000", 0x1000, 0, 0, 0);
    start("con", "bit80000000", 0x80000000, 0, 0, 0);
    start("con", "fullscreen", STARTF_RUNFULLSCREEN, 0, 0, 0);
    line("done");
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    CloseHandle(out);
    ExitProcess(0);
}
