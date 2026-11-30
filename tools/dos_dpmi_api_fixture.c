/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Starts tools/dos_dpmi_api_fixture.asm (C:\DPMIAPI.COM) in MS-DOS windows,
 * one window for each case, and collects what it writes
 * (tools/test_dos_dpmi_api_host.py, docs/DOS-WINDOW-MEMORY.md). The same
 * program ran in Windows 98 SE:
 *
 *   ems     the EMS driver of the box
 *   emspif  the same with a PIF that asks for 1024 KB of EMS
 *   api16   a 16-bit DPMI client: what the host translates and answers
 *   api32   the same as a 32-bit client
 *   exec16w a 32-bit client that gives EXEC the parameter block of a 16-bit one
 *   lfnC, lfnD  the long file names in real mode on C: and on D: (when there
 *           is one): a folder and a file made, found, named, renamed, gone
 *   dosrm   DOS's own answers in real mode (country, machine name, IOCTL,
 *           FAT32 space, the volume, handles of searches by long name) and
 *           the mouse's alternate handlers
 *   endN, endR, endS, endZ, endT
 *           a client that ends by INT 21h AH=4Ch in protected mode, by
 *           AH=4Ch in real mode through 0300h, after the raw switch, by
 *           AH=00h and by INT 20h, as a child of a DOS program that reports
 *           what is left afterwards; endF a client that loads a selector
 *           that is not there, endU one that runs an invalid instruction,
 *           both without an exception handler
 *
 * C:\DOSAPI.TXT (and COM1, when it opens) gets the lines of each case after
 * its name, the title of its window, and the title and texts of a message
 * box that appeared meanwhile (which is closed); for Windows' box of a program
 * it ends ("&Details>>") also where it stands, its owner, the window of the
 * program then, and the box after Details>>. When the DOS program
 * creates C:\MOUSEGO.TMP, the mouse is moved over its window for three
 * seconds. "MEASURE_DONE" is the last line. "only=NAME" on the command line
 * runs one case, as does C:\DOSAPI.ONE with the name in it; with C:\DOSAPI.TWO
 * only the mouse's handler and EXEC run (mx16, mx32, exec16w).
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

/* The windows of DOS programs there before a case: its own is a new one. */
static HWND ttys_before[32];
static int ttys_count;
static HWND tty_found;
static BOOL CALLBACK note_tty(HWND w, LPARAM finding)
{
    char cls[16];
    int i;
    if (!GetClassNameA(w, cls, sizeof cls) || lstrcmpA(cls, "tty"))
        return TRUE;
    if (!finding)
    {
        if (ttys_count < 32)
            ttys_before[ttys_count++] = w;
        return TRUE;
    }
    for (i = 0; i < ttys_count; ++i)
        if (ttys_before[i] == w)
            return TRUE;
    tty_found = w;
    return FALSE;
}
static HWND find_tty(void)
{
    tty_found = 0;
    EnumWindows(note_tty, 1);
    return tty_found;
}

/* The mouse over the window, moved around its middle. */
static void move_mouse(HWND tty)
{
    RECT r;
    int i;
    if (!tty)
        return;
    SetForegroundWindow(tty);
    GetWindowRect(tty, &r);
    for (i = 0; i < 30; ++i)
    {
        int x = (r.left + r.right) / 2 + (i % 2 ? 20 : -20) + i;
        int y = (r.top + r.bottom) / 2 + (i % 3) * 8;
        SetCursorPos(x, y);
        mouse_event(MOUSEEVENTF_MOVE, i % 2 ? 4 : -4, 2, 0, 0);
        wait(100);
    }
}

/* Every line of C:\NAME.OUT once the program has written it; the mouse
   moved when the program asks for it. */
static int report(const char *prefix, const char *name, int seconds, HWND *tty)
{
    static char got[16384];
    char path[64];
    DWORD n = 0;
    int i, start;
    HANDLE f = INVALID_HANDLE_VALUE;
    wsprintfA(path, "C:\\%s.OUT", name);
    for (i = 0; i < seconds * 10 && f == INVALID_HANDLE_VALUE; ++i)
    {
        if (!*tty)
            *tty = find_tty();
        if (GetFileAttributesA("C:\\MOUSEGO.TMP") != 0xffffffffu)
        {
            DeleteFileA("C:\\MOUSEGO.TMP");
            begin(prefix, "mouse_moved");
            addf("%d", *tty != 0);
            flush();
            move_mouse(*tty);
        }
        f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f == INVALID_HANDLE_VALUE)
        {
            WIN32_FIND_DATAA data;
            HANDLE find = FindFirstFileA("C:\\*.*", &data);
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
                length--;
                flush();
            }
            start = i + 1;
        }
    return 1;
}

/* A message box of the system: its title and texts, then closed. */
static const char *box_prefix;
static BOOL CALLBACK box_text(HWND w, LPARAM unused)
{
    char text[256];
    (void)unused;
    if (GetWindowTextA(w, text, sizeof text) > 0)
    {
        add("|");
        add(text);
    }
    return TRUE;
}
static void add_rect(HWND w)
{
    RECT r;
    GetWindowRect(w, &r);
    addf("%d", r.left);
    addf(",%d", r.top);
    addf(",%d", r.right - r.left);
    addf("x%d", r.bottom - r.top);
}
/* The controls of the box that show, by their numbers. */
static BOOL CALLBACK box_shown(HWND w, LPARAM unused)
{
    (void)unused;
    if (IsWindowVisible(w))
        addf(" %d", GetDlgCtrlID(w));
    return TRUE;
}
static HWND box_tty;
static void box_geometry(HWND w)
{
    HWND details = GetDlgItem(w, 5), owner = GetWindow(w, GW_OWNER);
    char text[64];
    int i;
    if (!details || !GetWindowTextA(details, text, sizeof text) || lstrcmpA(text, "&Details>>"))
        return;
    begin(box_prefix, "box_rect");
    add_rect(w);
    addf(" style %x", (int)GetWindowLongA(w, GWL_STYLE));
    addf(" ex %x", (int)GetWindowLongA(w, GWL_EXSTYLE));
    addf(" owned %d", owner != 0);
    addf(" by_tty %d", owner && owner == box_tty);
    addf(" parent %d", GetParent(w) != 0);
    addf(" fg %d", GetForegroundWindow() == w);
    add(" shown");
    EnumChildWindows(w, box_shown, 0);
    flush();
    begin(box_prefix, "box_tty");
    if (box_tty && IsWindow(box_tty))
    {
        add_rect(box_tty);
        addf(" visible %d", IsWindowVisible(box_tty));
        addf(" iconic %d", IsIconic(box_tty));
        addf(" enabled %d", IsWindowEnabled(box_tty));
        GetWindowTextA(box_tty, text, sizeof text);
        add(" title ");
        add(text);
    }
    else
        add("gone");
    flush();
    if (owner && owner != box_tty)
    {
        begin(box_prefix, "box_owner");
        GetClassNameA(owner, text, sizeof text);
        add(text);
        add(",");
        add_rect(owner);
        addf(" visible %d", IsWindowVisible(owner));
        flush();
    }
    SendMessageA(details, BM_CLICK, 0, 0);
    for (i = 0; i < 10; ++i)
        wait(100);
    begin(box_prefix, "box_details");
    add_rect(w);
    add(" shown");
    EnumChildWindows(w, box_shown, 0);
    GetWindowTextA(details, text, sizeof text);
    add(" button ");
    add(text);
    flush();
}
static BOOL CALLBACK close_box(HWND w, LPARAM unused)
{
    char cls[32], text[128];
    (void)unused;
    if (!IsWindowVisible(w) || !GetClassNameA(w, cls, sizeof cls) || lstrcmpA(cls, "#32770"))
        return TRUE;
    GetWindowTextA(w, text, sizeof text);
    begin(box_prefix, "box");
    add(text);
    EnumChildWindows(w, box_text, 0);
    flush();
    box_geometry(w);
    /* Yes ends a program Windows cannot shut down; OK closes the others. */
    PostMessageA(w, WM_COMMAND, IDYES, 0);
    PostMessageA(w, WM_COMMAND, IDOK, 0);
    PostMessageA(w, WM_CLOSE, 0, 0);
    return TRUE;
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
    wait(1000);
}

/* A PIF that asks for EMS: SHELL32's PIFMGR, the memory group (4). */
typedef HANDLE(WINAPI *OpenProperties)(LPCSTR, LPCSTR, UINT, UINT);
typedef int(WINAPI *GetProperties)(HANDLE, LPCSTR, LPVOID, int, UINT);
typedef int(WINAPI *SetProperties)(HANDLE, LPCSTR, const VOID *, int, UINT);
typedef HANDLE(WINAPI *CloseProperties)(HANDLE, UINT);
static void ems_pif(const char *program, unsigned kb)
{
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    OpenProperties pif_open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    GetProperties pif_get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    SetProperties pif_set = (SetProperties)GetProcAddress(shell, (LPCSTR)11);
    CloseProperties pif_close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    unsigned char mem[16];
    HANDLE h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (!h)
        return;
    if (pif_get(h, (LPCSTR)4, mem, sizeof mem, 0) > 0)
    {
        mem[8] = mem[10] = (unsigned char)kb;
        mem[9] = mem[11] = (unsigned char)(kb >> 8);
        pif_set(h, (LPCSTR)4, mem, sizeof mem, 0);
    }
    pif_close(h, 0);
}

static const char *only;
/* Whether `list` ("a,b,c") names `item`. */
static int listed(const char *list, const char *item)
{
    while (*list)
    {
        int k;
        for (k = 0; item[k] && list[k] && (list[k] | 32) == (item[k] | 32); ++k)
            ;
        if (!item[k] && (!list[k] || list[k] == ','))
            return 1;
        while (*list && *list != ',')
            ++list;
        if (*list == ',')
            ++list;
    }
    return 0;
}
static void run_case(const char *prefix, const char *name, const char *tail)
{
    char command[96], path[64], title[128] = "";
    HWND tty = 0;
    int i;
    if (only && !listed(only, prefix))
        return;
    wsprintfA(path, "C:\\%s.OUT", name);
    DeleteFileA(path);
    DeleteFileA("C:\\XCHILD.OUT");
    DeleteFileA("C:\\MOUSEGO.TMP");
    ttys_count = 0;
    EnumWindows(note_tty, 0);
    if (!lstrcmpA(prefix, "emspif"))
    {
        /* The same program under a name of its own, its PIF asking for 1 MB of EMS. */
        CopyFileA("C:\\DPMIAPI.COM", "C:\\EMSPIF.COM", FALSE);
        ems_pif("C:\\EMSPIF.COM", 1024);
        wsprintfA(command, "C:\\EMSPIF.COM %s %s", tail, name);
    }
    else
        wsprintfA(command, "C:\\DPMIAPI.COM %s %s", tail, name);
    begin(prefix, "started");
    addf("%d", WinExec(command, SW_SHOWNORMAL) > 31);
    flush();
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    report(prefix, name, 90, &tty);
    wait(1500);
    box_prefix = prefix;
    box_tty = tty;
    EnumWindows(close_box, 0);
    if (tty)
        GetWindowTextA(tty, title, sizeof title);
    begin(prefix, "title");
    add(title);
    flush();
    close_window(tty);
    wait(1000);
    EnumWindows(close_box, 0);
    wait(1000);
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
    const char *command = GetCommandLineA();
    int i;
    static char only_name[96];
    for (i = 0; command[i]; ++i)
        if (command[i] == 'o' && command[i + 1] == 'n' && command[i + 2] == 'l' && command[i + 3] == 'y' &&
            command[i + 4] == '=')
        {
            int k = 0;
            for (i += 5; command[i] && command[i] != ' ' && k < 95; ++i)
                only_name[k++] = command[i];
            only_name[k] = 0;
            only = only_name;
            break;
        }
    if (!only)
    {
        /* C:\DOSAPI.ONE names one case too. */
        HANDLE f = CreateFileA("C:\\DOSAPI.ONE", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            DWORD n = 0;
            ReadFile(f, only_name, sizeof only_name - 1, &n, 0);
            CloseHandle(f);
            only_name[n] = 0;
            only = only_name;
        }
    }
    out = CreateFileA("C:\\DOSAPI.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wait(2000);
    EnumWindows(close_welcome, 0);
    wait(1000);
    if (GetFileAttributesA("C:\\DOSAPI.TWO") != 0xffffffffu)
    {
        /* The mouse's handler and EXEC alone. */
        run_case("mx16", "MX16", "AX");
        run_case("mx32", "MX32", "BX");
        run_case("exec16w", "EXEC16W", "BS");
        only = "-";
    }
    run_case("ems", "APIEMS", "M");
    run_case("emspif", "EMSPIF", "M");
    run_case("api16", "API16", "A");
    run_case("api32", "API32", "B");
    run_case("dosrm", "DOSRM", "R");
    run_case("lfnC", "LFNC", "LC");
    if (GetFileAttributesA("D:\\") != 0xffffffffu)
        run_case("lfnD", "LFND", "LD");
    run_case("exec16w", "EXEC16W", "BS");
    run_case("endN", "ENDN", "EN");
    run_case("endR", "ENDR", "ER");
    run_case("endS", "ENDS", "ES");
    run_case("endZ", "ENDZ", "EZ");
    run_case("endT", "ENDT", "ET");
    run_case("endF", "ENDF", "EF");
    run_case("endU", "ENDU", "EU");
    length = 0;
    add("MEASURE_DONE");
    flush();
    CloseHandle(out);
    if (com != INVALID_HANDLE_VALUE)
        CloseHandle(com);
    ExitProcess(0);
}
