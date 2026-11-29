/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Where Windows looks for the PIF of a DOS program it starts
 * (tools/test_dos_pif_search_host.py), measured with the same program in
 * Windows 95 OSR2 and Windows 98 SE.
 *
 * The program lies in C:\MEAS\START, its current folder is C:\MEAS\CWD. It
 * makes PIFs through PIFMGR (SHELL32's PifMgr_OpenProperties,
 * PifMgr_SetProperties, PifMgr_CloseProperties) that all name the program
 * to be started, each with a title of its own, and puts them into folders:
 *
 *   for C:\MEAS\DOSP\WAITKEY.COM (tools/dos_probe_fixture.asm), in
 *   DOSP, START, CWD, C:\WINDOWS, C:\WINDOWS\PIF, C:\, C:\WINDOWS\SYSTEM and
 *   C:\WINDOWS\COMMAND (a folder of PATH);
 *
 *   for C:\WINDOWS\COMMAND.COM, which has its line in APPS.INF, in
 *   C:\WINDOWS, START, CWD, C:\, C:\WINDOWS\PIF and C:\WINDOWS\SYSTEM.
 *
 * Then it starts the program with WinExec, writes the window's title (the
 * title of the PIF Windows took), ends the program, deletes that PIF and
 * starts again, until a window shows the title of no PIF: the order in
 * which Windows looks.
 *
 * C:\PIFSRCH.TXT (and COM1, when it opens) gets name=value lines.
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
static char line[512];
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
            DispatchMessageA(&m);
        Sleep(20);
    } while ((int)(until - GetTickCount()) > 0);
}

struct place
{
    const char *title, *path;
};

typedef HANDLE(WINAPI *OpenProperties)(LPCSTR, LPCSTR, UINT, UINT);
typedef int(WINAPI *GetProperties)(HANDLE, LPCSTR, LPVOID, int, UINT);
typedef HANDLE(WINAPI *CloseProperties)(HANDLE, UINT);
typedef int(WINAPI *SetProperties)(HANDLE, LPCSTR, const VOID *, int, UINT);

/* A PIF made through PIFMGR for a copy of the program in C:\MEAS\STAGE, its
   title and its command line the program's. PIFMGR writes it beside the
   copy, or in C:\WINDOWS\PIF where it may not; it is kept as
   C:\MEAS\STAGE\P<n>.PIF until every PIF is made, so that PIFMGR never
   finds one made before. */
static void make_pif(const char *stage_program, const char *base, const char *program, const char *title, int n)
{
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    OpenProperties open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    GetProperties get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    SetProperties set = (SetProperties)GetProcAddress(shell, (LPCSTR)11);
    CloseProperties close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    static unsigned char prg[0x300];
    static const char *const folders[] = {"C:\\MEAS\\STAGE\\", "C:\\WINDOWS\\PIF\\", "C:\\WINDOWS\\"};
    char made[MAX_PATH], kept[MAX_PATH];
    HANDLE h;
    int k;
    unsigned f;
    if (!open || !get || !set || !close)
        return;
    h = open(stage_program, 0, 0, 0);
    if (!h)
        return;
    if (get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        for (k = 0; k < 30; ++k)
            prg[4 + k] = 0;
        for (k = 0; title[k] && k < 29; ++k)
            prg[4 + k] = (unsigned char)title[k];
        for (k = 0; k < 128; ++k)
            prg[0x22 + k] = 0;
        for (k = 0; program[k] && k < 127; ++k)
            prg[0x22 + k] = (unsigned char)program[k];
        set(h, (LPCSTR)1, prg, 0x292, 0);
    }
    close(h, 0);
    begin("made");
    add(title);
    wsprintfA(kept, "C:\\MEAS\\STAGE\\P%d.PIF", n);
    DeleteFileA(kept);
    for (f = 0; f < sizeof folders / sizeof *folders; ++f)
    {
        wsprintfA(made, "%s%s.PIF", folders[f], base);
        if (GetFileAttributesA(made) != 0xffffffffu && MoveFileA(made, kept))
        {
            add(" in ");
            add(folders[f]);
            break;
        }
    }
    flush();
}

static void place_pifs(const struct place *places, int count)
{
    char kept[MAX_PATH];
    int k;
    for (k = 0; k < count; ++k)
    {
        wsprintfA(kept, "C:\\MEAS\\STAGE\\P%d.PIF", k);
        DeleteFileA(places[k].path);
        MoveFileA(kept, places[k].path);
    }
}

static HWND window_before;
static HWND find_tty(void)
{
    HWND w = FindWindowA("tty", 0);
    return w && w != window_before ? w : 0;
}

static void type_text(const char *text)
{
    for (; *text; ++text)
    {
        const SHORT scan = VkKeyScanA(*text);
        const BYTE vk = (BYTE)(scan & 0xff), code = (BYTE)MapVirtualKeyA(vk, 0);
        if (scan & 0x100)
            keybd_event(VK_SHIFT, 0x2a, 0, 0);
        keybd_event(vk, code, 0, 0);
        wait(50);
        keybd_event(vk, code, KEYEVENTF_KEYUP, 0);
        if (scan & 0x100)
            keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
        wait(150);
    }
}

/* Starts the program, answers its title, ends it. */
static int run(const char *name, int round, const char *program, const char *ending, char *title, int capacity)
{
    HWND tty = 0;
    int i;
    char key[64];
    title[0] = 0;
    wsprintfA(key, "%s.%d", name, round);
    begin(key);
    if (WinExec(program, SW_SHOWNORMAL) <= 31)
    {
        add("not started");
        flush();
        return 0;
    }
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    if (!tty)
    {
        add("no window");
        flush();
        return 0;
    }
    wait(3000);
    GetWindowTextA(tty, title, capacity);
    add("\"");
    add(title);
    add("\"");
    flush();
    SetForegroundWindow(tty);
    wait(500);
    type_text(ending);
    for (i = 0; i < 100 && IsWindow(tty) && IsWindowVisible(tty); ++i)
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
    return 1;
}

/* The rounds of one program: start, take away the PIF it took, again. */
static void search(const char *name, const char *program, const char *ending, const struct place *places, int count)
{
    int round, k;
    char title[128];
    for (round = 0; round <= count; ++round)
    {
        int taken = -1;
        if (!run(name, round, program, ending, title, sizeof title))
            break;
        for (k = 0; k < count; ++k)
            if (!lstrcmpA(title, places[k].title))
                taken = k;
        if (taken < 0)
            break;
        DeleteFileA(places[taken].path);
    }
    for (k = 0; k < count; ++k)
        DeleteFileA(places[k].path);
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
    static const struct place waitkey[] = {
        {"PIF beside", "C:\\MEAS\\DOSP\\WAITKEY.PIF"},
        {"PIF starter", "C:\\MEAS\\START\\WAITKEY.PIF"},
        {"PIF current", "C:\\MEAS\\CWD\\WAITKEY.PIF"},
        {"PIF windows", "C:\\WINDOWS\\WAITKEY.PIF"},
        {"PIF pif", "C:\\WINDOWS\\PIF\\WAITKEY.PIF"},
        {"PIF root", "C:\\WAITKEY.PIF"},
        {"PIF system", "C:\\WINDOWS\\SYSTEM\\WAITKEY.PIF"},
        {"PIF path", "C:\\WINDOWS\\COMMAND\\WAITKEY.PIF"},
    };
    static const struct place command[] = {
        {"PIF windows", "C:\\WINDOWS\\COMMAND.PIF"},
        {"PIF starter", "C:\\MEAS\\START\\COMMAND.PIF"},
        {"PIF current", "C:\\MEAS\\CWD\\COMMAND.PIF"},
        {"PIF root", "C:\\COMMAND.PIF"},
        {"PIF pif", "C:\\WINDOWS\\PIF\\COMMAND.PIF"},
        {"PIF system", "C:\\WINDOWS\\SYSTEM\\COMMAND.PIF"},
    };
    unsigned k;
    out = CreateFileA("C:\\PIFSRCH.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wait(3000);
    EnumWindows(close_welcome, 0);
    CreateDirectoryA("C:\\MEAS", 0);
    CreateDirectoryA("C:\\MEAS\\STAGE", 0);
    CreateDirectoryA("C:\\MEAS\\DOSP", 0);
    CreateDirectoryA("C:\\MEAS\\CWD", 0);
    CreateDirectoryA("C:\\WINDOWS\\PIF", 0);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\MEAS\\DOSP\\WAITKEY.COM", FALSE);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\MEAS\\STAGE\\WAITKEY.COM", FALSE);
    CopyFileA("C:\\WINDOWS\\COMMAND.COM", "C:\\MEAS\\STAGE\\COMMAND.COM", FALSE);
    for (k = 0; k < sizeof waitkey / sizeof *waitkey; ++k)
        make_pif("C:\\MEAS\\STAGE\\WAITKEY.COM", "WAITKEY", "C:\\MEAS\\DOSP\\WAITKEY.COM", waitkey[k].title, k);
    place_pifs(waitkey, sizeof waitkey / sizeof *waitkey);
    SetCurrentDirectoryA("C:\\MEAS\\CWD");
    search("waitkey", "C:\\MEAS\\DOSP\\WAITKEY.COM", "~", waitkey, sizeof waitkey / sizeof *waitkey);
    for (k = 0; k < sizeof command / sizeof *command; ++k)
        make_pif("C:\\MEAS\\STAGE\\COMMAND.COM", "COMMAND", "C:\\WINDOWS\\COMMAND.COM", command[k].title, k);
    place_pifs(command, sizeof command / sizeof *command);
    search("command", "C:\\WINDOWS\\COMMAND.COM", "exit\r", command, sizeof command / sizeof *command);
    /* The same program by its name alone, found on PATH by WinExec. */
    for (k = 0; k < sizeof command / sizeof *command; ++k)
        make_pif("C:\\MEAS\\STAGE\\COMMAND.COM", "COMMAND", "C:\\WINDOWS\\COMMAND.COM", command[k].title, k);
    place_pifs(command, sizeof command / sizeof *command);
    search("bare", "COMMAND.COM", "exit\r", command, sizeof command / sizeof *command);
    length = 0;
    add("done=1");
    flush();
    CloseHandle(out);
    ExitProcess(0);
}
