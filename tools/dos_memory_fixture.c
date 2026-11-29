/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The memory a DOS program is given in an MS-DOS window, by the settings of
 * its PIF, and the DPMI host behind it (tools/test_dos_memory_host.py,
 * docs/DOS-WINDOW-MEMORY.md), measured with the same program in Windows 98 SE
 * and Windows 95 OSR2. The DOS program is tools/dos_dpmi_fixture.asm
 * (C:\DPMIT.COM), copied under a name of its own for each case; a case with
 * a PIF writes it through PIFMGR (SHELL32's PifMgr_OpenProperties,
 * SetProperties) before the start:
 *
 *   auto    no PIF, a 16-bit DPMI client
 *   wide    no PIF, a 32-bit DPMI client
 *   low     conventional 256 KB, EMS 1024 KB, XMS 2048 KB, environment
 *           1024 bytes, DPMI 2048 KB
 *   mid     conventional 512 KB, EMS none, XMS 1024 KB, environment 512
 *           bytes, DPMI 1024 KB
 *   none    conventional 640 KB, EMS none, XMS none, environment and DPMI
 *           Auto
 *   plain   no PIF, the memory alone (no DPMI client)
 *
 * C:\DOSMEM.TXT (and COM1, when it opens) gets name=value lines: for each
 * case the PIF's groups as PIFMGR gives them and every line of the file
 * the DOS program wrote (C:\MEMAUTO.OUT for the case auto).
 * The program ends with the window closed; "only=NAME" on the command line,
 * or NAME in C:\DOSMEM.ONE, runs one case.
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
static char line[2600];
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
static void begin(const char *prefix, const char *name)
{
    length = 0;
    add(prefix);
    add(".");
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
            DispatchMessageA(&m);
        Sleep(20);
    } while ((int)(until - GetTickCount()) > 0);
}

typedef HANDLE(WINAPI *OpenProperties)(LPCSTR, LPCSTR, UINT, UINT);
typedef int(WINAPI *GetProperties)(HANDLE, LPCSTR, LPVOID, int, UINT);
typedef int(WINAPI *SetProperties)(HANDLE, LPCSTR, const VOID *, int, UINT);
typedef HANDLE(WINAPI *CloseProperties)(HANDLE, UINT);
static OpenProperties pif_open;
static GetProperties pif_get;
static SetProperties pif_set;
static CloseProperties pif_close;

static void put_word(unsigned char *p, unsigned value)
{
    p[0] = (unsigned char)value;
    p[1] = (unsigned char)(value >> 8);
}
static unsigned word(const unsigned char *p)
{
    return p[0] | p[1] << 8;
}

/* The memory settings of the PIF PIFMGR makes for the program; low 0 keeps
   them as they are. */
static void make_pif(const char *program, unsigned low, unsigned ems, unsigned xms, unsigned env, unsigned dpmi)
{
    unsigned char mem[16], envg[0x58];
    HANDLE h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (!h)
        return;
    if (pif_get(h, (LPCSTR)4, mem, sizeof mem, 0) > 0)
    {
        put_word(mem + 4, low);
        put_word(mem + 6, low);
        put_word(mem + 8, ems);
        put_word(mem + 10, ems);
        put_word(mem + 12, xms);
        put_word(mem + 14, xms);
        pif_set(h, (LPCSTR)4, mem, sizeof mem, 0);
    }
    if (pif_get(h, (LPCSTR)10, envg, sizeof envg, 0) > 0)
    {
        put_word(envg + 0x54, env);
        put_word(envg + 0x56, dpmi);
        pif_set(h, (LPCSTR)10, envg, sizeof envg, 0);
    }
    pif_close(h, 0);
}

static void groups(const char *prefix, const char *program)
{
    unsigned char mem[16], env[0x58], prg[0x292];
    HANDLE h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (!h)
        return;
    if (pif_get(h, (LPCSTR)4, mem, sizeof mem, 0) > 0)
    {
        int k;
        begin(prefix, "pif.mem");
        for (k = 0; k < 16; k += 2)
            addf(k ? ",%x" : "%x", word(mem + k));
        flush();
    }
    if (pif_get(h, (LPCSTR)10, env, sizeof env, 0) > 0)
    {
        begin(prefix, "pif.env");
        addf("%x", word(env + 0x54));
        addf(",%x", word(env + 0x56));
        flush();
    }
    if (pif_get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        begin(prefix, "pif.prg");
        addf("%x", word(prg));
        addf(",%x", word(prg + 2));
        flush();
    }
    pif_close(h, 0);
}

static HWND window_before;
static HWND find_tty(void)
{
    HWND w = FindWindowA("tty", 0);
    return w && w != window_before ? w : 0;
}

/* Every line of C:\NAME.OUT, once the program has written it. */
static int report(const char *prefix, const char *name, int seconds)
{
    static char got[8192];
    char path[64];
    DWORD n = 0;
    int i, start;
    HANDLE f = INVALID_HANDLE_VALUE;
    wsprintfA(path, "C:\\%s.OUT", name);
    for (i = 0; i < seconds * 10 && f == INVALID_HANDLE_VALUE; ++i)
    {
        f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f == INVALID_HANDLE_VALUE)
        {
            /* The folder listed: a file the DOS side made is known then. */
            WIN32_FIND_DATAA data;
            HANDLE find = FindFirstFileA("C:\\*.OUT", &data);
            if (find != INVALID_HANDLE_VALUE)
            {
                while (FindNextFileA(find, &data))
                    ;
                FindClose(find);
            }
            wait(100);
        }
    }
    if (f == INVALID_HANDLE_VALUE)
    {
        /* What the program wrote before it stopped. */
        wsprintfA(path, "C:\\%s.TMP", name);
        f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
        begin(prefix, "complete");
        add("0");
        flush();
        if (f == INVALID_HANDLE_VALUE)
            return 0;
    }
    ReadFile(f, got, sizeof got - 1, &n, 0);
    CloseHandle(f);
    got[n] = 0;
    for (i = start = 0; i <= (int)n; ++i)
        if (i == (int)n || got[i] == '\r' || got[i] == '\n')
        {
            if (i > start)
            {
                got[i] = 0;
                begin(prefix, got + start);
                length--; /* the "=" of begin: the line has its own */
                flush();
            }
            start = i + 1;
        }
    return 1;
}

static void close_window(HWND tty)
{
    int i;
    if (!tty)
        return;
    for (i = 0; i < 50 && IsWindow(tty) && IsWindowVisible(tty); ++i)
    {
        char text[64];
        if (GetWindowTextA(tty, text, sizeof text) > 9 && text[0] == 'F' && text[1] == 'i')
            break;
        wait(100);
    }
    if (IsWindow(tty) && IsWindowVisible(tty))
    {
        PostMessageA(tty, WM_CLOSE, 0, 0);
        for (i = 0; i < 50 && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
    }
    window_before = IsWindow(tty) ? tty : 0;
    wait(1000);
}

static const char *only;
static void run_case(const char *prefix, const char *name, const char *tail, int pif, unsigned low, unsigned ems,
                     unsigned xms, unsigned env, unsigned dpmi)
{
    char program[64], command[96], title[128] = "";
    HWND tty = 0;
    int i;
    if (only && lstrcmpiA(only, prefix))
        return;
    wsprintfA(program, "C:\\%s.COM", name);
    CopyFileA("C:\\DPMIT.COM", program, FALSE);
    if (pif)
        make_pif(program, low, ems, xms, env, dpmi);
    groups(prefix, program);
    DeleteFileA("C:\\XLAT.TMP");
    /* The program writes C:\NAME.OUT: a name of its own for each case. */
    wsprintfA(command, "%s %s %s", program, tail, name);
    begin(prefix, "started");
    addf("%d", WinExec(command, SW_SHOWNORMAL) > 31);
    flush();
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    report(prefix, name, 60);
    if (tty)
        GetWindowTextA(tty, title, sizeof title);
    begin(prefix, "title");
    add(title);
    flush();
    begin(prefix, "xlat");
    addf("%d", GetFileAttributesA("C:\\XLAT.TMP") != 0xffffffffu);
    flush();
    close_window(tty);
}

static BOOL CALLBACK close_welcome(HWND w, LPARAM unused)
{
    char text[64];
    (void)unused;
    if (IsWindowVisible(w) && GetWindowTextA(w, text, sizeof text) >= 7 && text[0] == 'W' && text[1] == 'e' &&
        text[2] == 'l' && text[3] == 'c' && text[4] == 'o' && text[5] == 'm' && text[6] == 'e')
        PostMessageA(w, WM_CLOSE, 0, 0);
    return TRUE;
}

void mainCRTStartup(void)
{
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    const char *command = GetCommandLineA();
    int i;
    static char only_name[16];
    for (i = 0; command[i]; ++i)
        if (command[i] == 'o' && command[i + 1] == 'n' && command[i + 2] == 'l' && command[i + 3] == 'y' &&
            command[i + 4] == '=')
        {
            int k = 0;
            for (i += 5; command[i] && command[i] != ' ' && k < 15; ++i)
                only_name[k++] = command[i];
            only_name[k] = 0;
            only = only_name;
            break;
        }
    if (!only)
    {
        /* C:\DOSMEM.ONE names one case too. */
        HANDLE f = CreateFileA("C:\\DOSMEM.ONE", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            DWORD n = 0;
            ReadFile(f, only_name, sizeof only_name - 1, &n, 0);
            CloseHandle(f);
            only_name[n] = 0;
            only = only_name;
        }
    }
    pif_open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    pif_get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    pif_set = (SetProperties)GetProcAddress(shell, (LPCSTR)11);
    pif_close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    out = CreateFileA("C:\\DOSMEM.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wait(2000);
    EnumWindows(close_welcome, 0);
    wait(1000);
    run_case("plain", "MEMPLAIN", "M", 0, 0, 0, 0, 0, 0);
    run_case("auto", "MEMAUTO", "D", 0, 0, 0, 0, 0, 0);
    run_case("wide", "MEMWIDE", "X", 0, 0, 0, 0, 0, 0);
    run_case("low", "MEMLOW", "D", 1, 256, 1024, 2048, 1024, 2048);
    run_case("mid", "MEMMID", "D", 1, 512, 0, 1024, 512, 1024);
    run_case("none", "MEMNONE", "D", 1, 640, 0, 0, 0, 0);
    length = 0;
    add("done=1");
    flush();
    CloseHandle(out);
    if (com != INVALID_HANDLE_VALUE)
        CloseHandle(com);
    ExitProcess(0);
}
