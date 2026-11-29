/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The environment of the session as programs of all three kinds see it, and
 * the default place of windows of a 16-bit program
 * (tools/test_session_environment_host.py,
 * tools/test_win16_default_window_host.py).
 *
 *   env=NAME=value      every string of GetEnvironmentStrings, in order
 *   dos.LINE            the lines of C:\MEAS\DOSENV.COM
 *                       (tools/session_environment_dos_fixture.asm) started
 *                       by WinExec after SetEnvironmentVariable(NEOSTART)
 *   dosblock.LINE       the same started by CreateProcess with an
 *                       environment block of its own (NEOBLOCK and PATH)
 *   w16.LINE            the lines of C:\MEAS\W16.EXE
 *                       (tools/session_win16_fixture.asm), started by WinExec
 *   win32.N=L,T,R,B zoomed=Z visible=V   the windows of the 16-bit program's
 *                       cases, made the same way here with CW_USEDEFAULT
 *
 * Every line goes into C:\MEAS\ENV.TXT and, when it opens, to COM1.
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
static void put(const char *text)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, text, lstrlenA(text), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, text, lstrlenA(text), &n, 0);
}
static void line(const char *text)
{
    put(text);
    put("\r\n");
}

/* The lines of FILE once its last line is "end", each behind PREFIX. */
static char text[65536];
static void relay(const char *file, const char *prefix, int seconds)
{
    char piece[2048];
    DWORD n = 0;
    int i, done = 0;
    for (i = 0; i < seconds * 10 && !done; ++i)
    {
        HANDLE h = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
        if (h != INVALID_HANDLE_VALUE)
        {
            n = 0;
            ReadFile(h, text, sizeof text - 1, &n, 0);
            CloseHandle(h);
            text[n] = 0;
            if (n >= 5 && !lstrcmpA(text + n - 5, "end\r\n"))
                done = 1;
        }
        if (!done)
            Sleep(100);
    }
    if (!done)
    {
        wsprintfA(piece, "%snothing", prefix);
        line(piece);
        return;
    }
    {
        char *p = text, *e;
        while (*p)
        {
            for (e = p; *e && *e != '\r' && *e != '\n'; ++e)
                ;
            if (e > p)
            {
                lstrcpyA(piece, prefix);
                lstrcpynA(piece + lstrlenA(piece), p, (int)(e - p) + 1 < 1500 ? (int)(e - p) + 1 : 1500);
                line(piece);
            }
            while (*e == '\r' || *e == '\n')
                ++e;
            p = e;
        }
    }
}

static const struct
{
    DWORD style;
    int x, y, cx, cy;
} cases[] = {
    {WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, 0, CW_USEDEFAULT, 0},
    {WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, 0, CW_USEDEFAULT, 0},
    {WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, 0, 300, 200},
    {WS_OVERLAPPEDWINDOW, 100, 100, CW_USEDEFAULT, 0},
    {WS_POPUP | WS_CAPTION, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT},
    {WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT},
    {WS_OVERLAPPEDWINDOW, 100, CW_USEDEFAULT, 300, CW_USEDEFAULT},
    {WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, SW_SHOWMAXIMIZED, CW_USEDEFAULT, 0},
    {WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, 0, CW_USEDEFAULT, 0},
    {WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 300, 200},
};

void WINAPI mainCRTStartup(void)
{
    char piece[2048];
    char *block, *s;
    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    static char own[] = "NEOBLOCK=only this\0PATH=C:\\NEOBLOCK\0";
    unsigned i;
    CreateDirectoryA("C:\\MEAS", 0);
    out = CreateFileA("C:\\MEAS\\ENV.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);

    block = GetEnvironmentStringsA();
    for (s = block; s && *s; s += lstrlenA(s) + 1)
    {
        lstrcpyA(piece, "env=");
        lstrcpynA(piece + 4, s, sizeof piece - 8);
        line(piece);
    }
    if (block)
        FreeEnvironmentStringsA(block);

    SetEnvironmentVariableA("NEOSTART", "set by the starter");
    DeleteFileA("C:\\MEAS\\DOSENV.TXT");
    WinExec("C:\\MEAS\\DOSENV.COM", SW_SHOWNORMAL);
    relay("C:\\MEAS\\DOSENV.TXT", "dos.", 60);
    Sleep(2000);
    DeleteFileA("C:\\MEAS\\DOSENV.TXT");
    memset(&info, 0, sizeof info);
    info.cb = sizeof info;
    if (CreateProcessA("C:\\MEAS\\DOSENV.COM", 0, 0, 0, FALSE, 0, own, "C:\\MEAS", &info, &process))
    {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        relay("C:\\MEAS\\DOSENV.TXT", "dosblock.", 60);
    }
    else
    {
        wsprintfA(piece, "dosblock.failed %lu", GetLastError());
        line(piece);
    }
    Sleep(2000);

    DeleteFileA("C:\\MEAS\\W16.TXT");
    WinExec("C:\\MEAS\\W16.EXE", SW_SHOWNORMAL);
    relay("C:\\MEAS\\W16.TXT", "w16.", 60);

    for (i = 0; i < sizeof cases / sizeof *cases; ++i)
    {
        RECT r = {0, 0, 0, 0};
        HWND h = CreateWindowExA(0, "STATIC", "W32", cases[i].style, cases[i].x, cases[i].y, cases[i].cx,
                                 cases[i].cy, 0, 0, GetModuleHandleA(0), 0);
        GetWindowRect(h, &r);
        wsprintfA(piece, "win32.%u=%d,%d,%d,%d zoomed=%d visible=%d", i + 1, r.left, r.top, r.right, r.bottom,
                  IsZoomed(h) != 0, IsWindowVisible(h) != 0);
        line(piece);
        DestroyWindow(h);
    }
    line("done");
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    ExitProcess(0);
}
