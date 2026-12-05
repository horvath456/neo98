/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * "Warn before entering MS-DOS mode" (tools/test_dos_mode_warn_host.py,
 * docs/DOS-WINDOW-START.md). The program makes C:\MEAS\WARNRUN.PIF through
 * PIFMGR (SHELL32's PifMgr_OpenProperties, PifMgr_SetProperties,
 * PifMgr_CloseProperties) for C:\MEAS\WARNRUN.BAT, set to MS-DOS mode
 * (PRGINIT_REALMODE, flPrgInit 8) without PRGINIT_REALMODESILENT (100h), and
 * starts it twice. C:\MEAS\DOSWARN.PH holds the phase; the program is
 * started again each time Windows starts (Neo98: its host starts it, as
 * Windows 98 does from run= of WIN.INI):
 *
 *   0  the first start: the question's text and buttons, then No, and
 *      whether the batch file ran or a DOS window opened; the second start:
 *      the question again, then Yes, and Windows goes
 *   1  Windows came back after the batch file (which writes
 *      C:\MEAS\WARNRAN.TXT and ends, and MS-DOS mode with it): what it wrote,
 *      and the end
 *
 * C:\MEAS\DOSWARN.TXT (and COM1, when it opens) gets name=value lines.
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
static char line[1024];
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
static int read_file(const char *name, char *text, int capacity)
{
    DWORD n = 0;
    HANDLE f = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    text[0] = 0;
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    ReadFile(f, text, capacity - 1, &n, 0);
    CloseHandle(f);
    text[n] = 0;
    return 1;
}
/* Text with its line ends as "|", for one line of the output. */
static void add_flat(const char *text)
{
    char one[2] = {0, 0};
    for (; *text; ++text)
    {
        if (*text == '\r')
            continue;
        one[0] = *text == '\n' ? '|' : *text;
        add(one);
    }
}

typedef HANDLE(WINAPI *OpenProperties)(LPCSTR, LPCSTR, UINT, UINT);
typedef int(WINAPI *GetProperties)(HANDLE, LPCSTR, LPVOID, int, UINT);
typedef HANDLE(WINAPI *CloseProperties)(HANDLE, UINT);
typedef int(WINAPI *SetProperties)(HANDLE, LPCSTR, const VOID *, int, UINT);

/* PROPPRG (group 1): flPrg, flPrgInit, the title at 4. */
static void make_pif(void)
{
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    OpenProperties open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    GetProperties get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    SetProperties set = (SetProperties)GetProcAddress(shell, (LPCSTR)11);
    CloseProperties close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    static unsigned char prg[0x300];
    HANDLE h;
    begin("pif");
    if (!open || !get || !set || !close)
    {
        add("no pifmgr");
        flush();
        return;
    }
    h = open("C:\\MEAS\\WARNRUN.BAT", 0, 0, 0);
    if (!h)
    {
        add("not opened");
        flush();
        return;
    }
    if (get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        unsigned init = prg[2] | prg[3] << 8;
        init = (init | 0x0008) & ~0x0100u;
        prg[2] = (unsigned char)init;
        prg[3] = (unsigned char)(init >> 8);
        set(h, (LPCSTR)1, prg, 0x292, 0);
    }
    close(h, 0);
    addf("%d", GetFileAttributesA("C:\\MEAS\\WARNRUN.PIF") != 0xffffffffu);
    flush();
}

static HWND question;
static BOOL CALLBACK find_question(HWND w, LPARAM unused)
{
    char klass[32];
    DWORD process = 0;
    (void)unused;
    GetWindowThreadProcessId(w, &process);
    if (process == GetCurrentProcessId() || !IsWindowVisible(w))
        return TRUE;
    GetClassNameA(w, klass, sizeof klass);
    if (lstrcmpA(klass, "#32770"))
        return TRUE;
    question = w;
    return FALSE;
}
static char longest[512];
static BOOL CALLBACK find_text(HWND w, LPARAM unused)
{
    char klass[32], text[512];
    (void)unused;
    GetClassNameA(w, klass, sizeof klass);
    if (lstrcmpiA(klass, "Static"))
        return TRUE;
    GetWindowTextA(w, text, sizeof text);
    if (lstrlenA(text) > lstrlenA(longest))
        lstrcpyA(longest, text);
    return TRUE;
}

/* Starts the PIF and answers its question with `button` (IDYES, IDNO). */
static int start_and_answer(const char *name, int button)
{
    int i;
    char text[128];
    HWND item;
    begin(name);
    if (WinExec("C:\\MEAS\\WARNRUN.PIF", SW_SHOWNORMAL) <= 31)
    {
        add("not started");
        flush();
        return 0;
    }
    question = 0;
    for (i = 0; i < 300 && !question; ++i)
    {
        wait(100);
        EnumWindows(find_question, 0);
    }
    if (!question)
    {
        add("no question");
        flush();
        return 0;
    }
    longest[0] = 0;
    EnumChildWindows(question, find_text, 0);
    add_flat(longest);
    flush();
    begin("buttons");
    for (i = IDOK; i <= IDNO; ++i)
        if ((item = GetDlgItem(question, i)) != 0)
        {
            GetWindowTextA(item, text, sizeof text);
            addf("%d:", i);
            add(text);
            add(" ");
        }
    flush();
    item = GetDlgItem(question, button);
    if (!item)
        return 0;
    SendMessageA(item, BM_CLICK, 0, 0);
    return 1;
}

static int phase_now(void)
{
    char text[8];
    if (!read_file("C:\\MEAS\\DOSWARN.PH", text, sizeof text))
        return 0;
    return text[0] >= '0' && text[0] <= '9' ? text[0] - '0' : 0;
}

void mainCRTStartup(void)
{
    char text[256];
    const int phase = phase_now();
    out = CreateFileA("C:\\MEAS\\DOSWARN.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
    SetFilePointer(out, 0, 0, FILE_END);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wait(5000);
    begin("start");
    addf("%d", phase);
    flush();
    if (phase == 0)
    {
        DeleteFileA("C:\\MEAS\\WARNRAN.TXT");
        write_file("C:\\MEAS\\WARNRUN.BAT", "@echo ran>C:\\MEAS\\WARNRAN.TXT\r\n");
        make_pif();
        if (start_and_answer("ask1", IDNO))
        {
            wait(5000);
            begin("no");
            addf("alive 1 dos %d", FindWindowA("tty", 0) != 0);
            addf(" ran %d", GetFileAttributesA("C:\\MEAS\\WARNRAN.TXT") != 0xffffffffu);
            flush();
        }
        write_file("C:\\MEAS\\DOSWARN.PH", "1");
        if (start_and_answer("ask2", IDYES))
        {
            /* Windows goes, and this program with it. */
            wait(60000);
            begin("yes");
            add("windows stayed");
            flush();
        }
    }
    else if (phase == 1)
    {
        begin("back");
        add("1");
        flush();
        begin("ran");
        if (read_file("C:\\MEAS\\WARNRAN.TXT", text, sizeof text))
            add_flat(text);
        else
            add("nofile");
        flush();
        write_file("C:\\MEAS\\DOSWARN.PH", "2");
        begin("done");
        add("1");
        flush();
    }
    if (com != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
        CloseHandle(com);
    }
    CloseHandle(out);
    ExitProcess(0);
}
