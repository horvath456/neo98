/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Restart in MS-DOS mode, as a person chooses it in the Shut Down dialog
 * (tools/test_dos_mode_host.py, docs/DOS-WINDOW-START.md). The same program
 * measures Windows 98 SE under QEMU and Neo98. Windows starts it from run=
 * of WIN.INI each time it starts; C:\MEAS\DOSMODE.PH holds the phase:
 *
 *   0  (with C:\MEAS\DOSMODE.CHN) C:\DOSWIN.EXE only=rows first, its lines
 *      passed on; then DOSSTART.BAT of phase 1 in the Windows folder, and
 *      Restart in MS-DOS mode
 *   1  Windows came back after `exit` was typed at the prompt: the lines of
 *      C:\MEAS\DOSMODE.OUT (tools/dos_mode_fixture.asm, C:\MEAS\DOSMODE.COM,
 *      which DOSSTART.BAT runs), "Exit To Dos.pif" as Windows left it; then
 *      DOSSTART.BAT of phase 2 and MS-DOS mode again
 *   2  Windows came back after `win`: the lines of phase 2, and the end
 *
 * DOSSTART.BAT ends with a line that asks for the command ("TYPE EXIT NOW",
 * "TYPE WIN NOW"): the machine that measures Windows reads the screen and
 * types it (in Neo98 the script of its host). Where this program outlives
 * the restart, it types the command itself once DOSMODE.COM has written its
 * lines, waits for the MS-DOS mode to end and goes on with the next phase.
 *
 * C:\MEAS\DOSMODE.TXT (and COM1, when it opens) gets name=value lines.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static char line[2048];
static int length;

static void add(const char *text)
{
    while (*text && length < (int)sizeof line - 3)
        line[length++] = *text++;
}
static void addf(const char *format, int value)
{
    char text[64];
    wsprintfA(text, format, value);
    add(text);
}
static void flush(void)
{
    DWORD n;
    add("\r\n");
    WriteFile(out, line, length, &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, line, length, &n, 0);
    length = 0;
}
static void begin(const char *name)
{
    length = 0;
    add(name);
    add("=");
}
static void wait(int milliseconds)
{
    MSG m;
    DWORD until = GetTickCount() + milliseconds;
    do
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        Sleep(20);
    } while ((int)(until - GetTickCount()) > 0);
}
static void write_file(const char *name, const char *text)
{
    DWORD n;
    HANDLE f = CreateFileA(name, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
        return;
    WriteFile(f, text, lstrlenA(text), &n, 0);
    CloseHandle(f);
}
/* The lines of a file passed on with `prefix` before them. */
static void pass_on(const char *file, const char *prefix)
{
    static char text[32768];
    DWORD n = 0;
    HANDLE f;
    int i, start;
    f = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
    {
        begin(prefix);
        add("nofile");
        flush();
        return;
    }
    ReadFile(f, text, sizeof text - 1, &n, 0);
    CloseHandle(f);
    text[n] = 0;
    for (i = start = 0; i <= (int)n; ++i)
        if (i == (int)n || text[i] == '\r' || text[i] == '\n')
        {
            if (i > start)
            {
                text[i] = 0;
                length = 0;
                add(prefix);
                add(text + start);
                flush();
            }
            start = i + 1;
        }
}
/* A file's bytes as hexadecimal, 32 to a line. */
static void file_bytes(const char *name, const char *file)
{
    unsigned char data[2048];
    DWORD n = 0;
    int i;
    HANDLE f = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
    {
        begin(name);
        add("nofile");
        flush();
        return;
    }
    ReadFile(f, data, sizeof data, &n, 0);
    CloseHandle(f);
    begin(name);
    addf("size %d", (int)n);
    flush();
    for (i = 0; i < (int)n; i += 32)
    {
        int k;
        length = 0;
        add(name);
        addf(".%03x=", i);
        for (k = i; k < i + 32 && k < (int)n; ++k)
            addf("%02x", data[k]);
        flush();
    }
}
/* Another fixture run to its end, its lines passed on. */
static void chain(const char *part, const char *command_line, const char *file)
{
    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    char command[96], prefix[32];
    int i;
    lstrcpyA(command, command_line);
    ZeroMemory(&info, sizeof info);
    info.cb = sizeof info;
    if (!CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &info, &process))
    {
        begin(part);
        add("notstarted");
        flush();
        return;
    }
    for (i = 0; i < 36000 && WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT; ++i)
        wait(100);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    wsprintfA(prefix, "%s.", part);
    pass_on(file, prefix);
}

static const char batch_head[] = "@echo off\r\n"
                                 "C:\\MEAS\\DOSMODE.COM %d\r\n"
                                 "ver>C:\\MEAS\\VER%d.TXT\r\n"
                                 "set>C:\\MEAS\\SET%d.TXT\r\n"
                                 "C:\\MEAS\\DOSMODE.COM %d\r\n"
                                 "echo PLEASE TYPE %s NOW\r\n";
/* DOSSTART.BAT of a phase, in the Windows folder. */
static void dosstart(int phase, const char *command)
{
    char text[512], path[MAX_PATH];
    GetWindowsDirectoryA(path, sizeof path);
    lstrcatA(path, "\\DOSSTART.BAT");
    wsprintfA(text, batch_head, phase, phase, phase, phase + 2, command);
    write_file(path, text);
}

/* The Shut Down dialog (SHELL32 ordinal 60) in a thread of its own. */
static DWORD WINAPI shutdown_thread(LPVOID unused)
{
    typedef void(WINAPI * ExitDialog)(HWND);
    ExitDialog dialog = (ExitDialog)GetProcAddress(LoadLibraryA("SHELL32.DLL"), (LPCSTR)60);
    (void)unused;
    if (dialog)
        dialog(0);
    return 0;
}
static HWND dos_button;
static BOOL CALLBACK find_dos_button(HWND w, LPARAM unused)
{
    char text[64];
    int i;
    (void)unused;
    GetWindowTextA(w, text, sizeof text);
    for (i = 0; text[i] && text[i + 1] && text[i + 2] && text[i + 3]; ++i)
        if (text[i] == 'D' && text[i + 1] == 'O' && text[i + 2] == 'S' && text[i + 3] == ' ')
            dos_button = w;
    return TRUE;
}
static HWND shutdown_dialog;
static BOOL CALLBACK find_dialog(HWND w, LPARAM unused)
{
    char text[64];
    (void)unused;
    if (IsWindowVisible(w) && GetWindowTextA(w, text, sizeof text) && !lstrcmpA(text, "Shut Down Windows"))
        shutdown_dialog = w;
    return TRUE;
}
static void type_text(const char *text)
{
    for (; *text; ++text)
    {
        const SHORT scan = VkKeyScanA(*text);
        const BYTE vk = (BYTE)(scan & 0xff), code = (BYTE)MapVirtualKeyA(vk, 0);
        keybd_event(vk, code, 0, 0);
        wait(60);
        keybd_event(vk, code, KEYEVENTF_KEYUP, 0);
        wait(150);
    }
}
static int has_text(const char *file, const char *text)
{
    static char data[16384];
    DWORD n = 0;
    int i, k;
    HANDLE f = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    ReadFile(f, data, sizeof data - 1, &n, 0);
    CloseHandle(f);
    data[n] = 0;
    for (i = 0; data[i]; ++i)
    {
        for (k = 0; text[k] && data[i + k] == text[k]; ++k)
            ;
        if (!text[k])
            return 1;
    }
    return 0;
}
static HWND find_tty(void)
{
    HWND w = 0;
    while ((w = FindWindowExA(0, w, "tty", 0)) != 0)
        if (IsWindowVisible(w))
            return w;
    return 0;
}
/* Restart in MS-DOS mode, as a person chooses it; `command` is what is
   typed at its prompt where this program is still there to type it. */
static void restart_in_dos(const char *name, int phase, const char *command)
{
    DWORD id;
    int i;
    char text[64];
    CreateThread(0, 0, shutdown_thread, 0, 0, &id);
    shutdown_dialog = 0;
    for (i = 0; i < 300 && !shutdown_dialog; ++i)
    {
        wait(100);
        EnumWindows(find_dialog, 0);
    }
    begin(name);
    addf("dialog %d", shutdown_dialog != 0);
    dos_button = 0;
    if (shutdown_dialog)
        EnumChildWindows(shutdown_dialog, find_dos_button, 0);
    if (dos_button)
    {
        GetWindowTextA(dos_button, text, sizeof text);
        add(" button \"");
        add(text);
        add("\"");
    }
    flush();
    if (!shutdown_dialog || !dos_button)
        return;
    SendMessageA(dos_button, BM_CLICK, 0, 0);
    wait(500);
    CloseHandle(out);
    out = INVALID_HANDLE_VALUE;
    if (com != INVALID_HANDLE_VALUE)
        CloseHandle(com);
    com = INVALID_HANDLE_VALUE;
    PostMessageA(shutdown_dialog, WM_COMMAND, IDOK, 0);
    /* Windows goes, and this program with it. Where it stays: the lines of
       the batch file's second DOSMODE.COM, then the command typed. */
    {
        char marker[24];
        HWND tty = 0;
        wsprintfA(marker, "mode.p%d.version=", phase + 2);
        for (i = 0; i < 600 && !has_text("C:\\MEAS\\DOSMODE.OUT", marker); ++i)
            wait(100);
        wait(1500);
        for (i = 0; i < 50 && !(tty = find_tty()); ++i)
            wait(100);
        if (tty)
            SetForegroundWindow(tty);
        wait(500);
        type_text("cls\r");
        type_text(command);
        type_text("\r");
        for (i = 0; i < 300 && tty && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
        wait(2000);
    }
    out = CreateFileA("C:\\MEAS\\DOSMODE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
    SetFilePointer(out, 0, 0, FILE_END);
}

static int phase_now(void)
{
    char text[8] = {0};
    DWORD n = 0;
    HANDLE f = CreateFileA("C:\\MEAS\\DOSMODE.PH", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    ReadFile(f, text, sizeof text - 1, &n, 0);
    CloseHandle(f);
    return text[0] >= '0' && text[0] <= '9' ? text[0] - '0' : 0;
}

void mainCRTStartup(void)
{
    int phase = phase_now();
    out = CreateFileA("C:\\MEAS\\DOSMODE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
    SetFilePointer(out, 0, 0, FILE_END);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wait(5000);
    begin("mode.start");
    addf("%d", phase);
    flush();
    for (;; phase = phase_now())
    {
        if (phase == 0)
        {
            if (GetFileAttributesA("C:\\MEAS\\DOSMODE.CHN") != 0xffffffffu)
            {
                /* DOSWIN keeps away from COM1 while this program has it open. */
                chain("doswin", "C:\\DOSWIN.EXE only=rows", "C:\\DOSWIN.TXT");
                wait(3000);
            }
            DeleteFileA("C:\\MEAS\\DOSMODE.OUT");
            dosstart(1, "EXIT");
            write_file("C:\\MEAS\\DOSMODE.PH", "1");
            restart_in_dos("mode.p1.shutdown", 1, "exit");
        }
        else if (phase == 1)
        {
            begin("mode.p1.back");
            add("1");
            flush();
            pass_on("C:\\MEAS\\VER1.TXT", "mode.p1.ver=");
            pass_on("C:\\MEAS\\SET1.TXT", "mode.p1.set=");
            {
                char pif[MAX_PATH];
                GetWindowsDirectoryA(pif, sizeof pif);
                lstrcatA(pif, "\\Exit To Dos.pif");
                file_bytes("mode.pif", pif);
            }
            dosstart(2, "WIN");
            write_file("C:\\MEAS\\DOSMODE.PH", "2");
            restart_in_dos("mode.p2.shutdown", 2, "win");
        }
        else
            break;
    }
    begin("mode.p2.back");
    add("1");
    flush();
    pass_on("C:\\MEAS\\VER2.TXT", "mode.p2.ver=");
    pass_on("C:\\MEAS\\SET2.TXT", "mode.p2.set=");
    /* What DOSMODE.COM wrote in both phases (also to COM1 there). */
    pass_on("C:\\MEAS\\DOSMODE.OUT", "");
    write_file("C:\\MEAS\\DOSMODE.PH", "3");
    begin("done");
    add("1");
    flush();
    if (com != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    if (com != INVALID_HANDLE_VALUE)
        CloseHandle(com);
    ExitProcess(0);
}
