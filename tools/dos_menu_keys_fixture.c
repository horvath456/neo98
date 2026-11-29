/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The shift keys of the DOS machine around a menu of the MS-DOS window
 * (tools/test_dos_menu_keys_host.py), measured with the same programs in
 * Windows 95 OSR2 and Windows 98 SE. DOSPROBE.COM (tools/dos_probe_fixture.asm
 * with "S") writes down the BIOS shift flags whenever they change and the
 * keys it reads; this program types with keybd_event:
 *
 *   a           before anything
 *   system      Alt down, Space: the system menu of USER's menu mode;
 *               Alt up while it is open, Escape twice, then b
 *   hook        Alt down, the menu opened by TrackPopupMenu in the window's
 *               process (MENUHK.DLL, tools/dos_menu_keys_dll_fixture.c);
 *               Alt up while it is open, Escape, then c
 *   held        Shift down, the menu by the hook, Escape while Shift is
 *               still down, then d with it, Shift up, e
 *   ~           the end
 *
 * C:\DOSKEYS.TXT (and COM1, when it opens) gets name=value lines.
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
            DispatchMessageA(&m);
        Sleep(20);
    } while ((int)(until - GetTickCount()) > 0);
}

static void down(BYTE vk, BYTE scan)
{
    keybd_event(vk, scan, 0, 0);
    wait(150);
}
static void up(BYTE vk, BYTE scan)
{
    keybd_event(vk, scan, KEYEVENTF_KEYUP, 0);
    wait(150);
}
static void tap(BYTE vk, BYTE scan)
{
    down(vk, scan);
    up(vk, scan);
    wait(300);
}

static int menu_open(void)
{
    HWND popup = FindWindowA("#32768", 0);
    return popup && IsWindowVisible(popup);
}

static void menu_state(const char *name)
{
    begin(name);
    addf("%d", menu_open());
    flush();
}

/* Escape until no menu shows, at most three times. */
static void escape(void)
{
    int i;
    for (i = 0; i < 3 && menu_open(); ++i)
    {
        tap(VK_ESCAPE, 0x01);
        wait(700);
    }
}

static char got[8192];

void mainCRTStartup(void)
{
    HMODULE dll;
    void (*install)(void);
    HWND tty = 0;
    UINT message = RegisterWindowMessageA("MeasDosMenu");
    int i;
    DWORD n = 0;
    out = CreateFileA("C:\\DOSKEYS.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    DeleteFileA("C:\\SHIFT.OUT");
    DeleteFileA("C:\\MENUHK.TXT");
    dll = LoadLibraryA("C:\\MENUHK.DLL");
    install = dll ? (void (*)(void))GetProcAddress(dll, "Install") : 0;
    begin("dll");
    addf("%d", install != 0);
    flush();
    if (install)
        install();
    wait(2000);
    WinExec("C:\\DOSPROBE.COM S", SW_SHOWNORMAL);
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = FindWindowA("tty", 0);
    }
    begin("window");
    addf("%d", tty != 0);
    flush();
    if (!tty)
        goto end;
    SetForegroundWindow(tty);
    wait(5000);
    tap('A', 0x1e);

    SetForegroundWindow(tty);
    wait(500);
    down(VK_MENU, 0x38);
    tap(VK_SPACE, 0x39);
    wait(1500);
    menu_state("system.menu");
    up(VK_MENU, 0x38);
    wait(500);
    /* Escape closes the popup; USER's menu mode may stay with the system
       menu's box marked, and a second Escape ends it (or reaches the
       program, which writes it down). */
    tap(VK_ESCAPE, 0x01);
    wait(700);
    menu_state("system.popup");
    tap(VK_ESCAPE, 0x01);
    wait(700);
    menu_state("system.closed");
    wait(500);
    tap('B', 0x30);

    SetForegroundWindow(tty);
    wait(500);
    down(VK_MENU, 0x38);
    wait(300);
    PostMessageA(tty, message, 0, 0);
    wait(2000);
    menu_state("hook.menu");
    up(VK_MENU, 0x38);
    wait(500);
    escape();
    menu_state("hook.closed");
    wait(500);
    tap('C', 0x2e);

    SetForegroundWindow(tty);
    wait(500);
    down(VK_SHIFT, 0x2a);
    wait(300);
    PostMessageA(tty, message, 0, 0);
    wait(2000);
    menu_state("held.menu");
    escape();
    menu_state("held.closed");
    wait(800);
    tap('D', 0x20);
    up(VK_SHIFT, 0x2a);
    wait(500);
    tap('E', 0x12);

    SetForegroundWindow(tty);
    wait(500);
    down(VK_SHIFT, 0x2a);
    tap(0xc0, 0x29); /* ~ */
    up(VK_SHIFT, 0x2a);
    for (i = 0; i < 100 && GetFileAttributesA("C:\\SHIFT.OUT") == 0xffffffffu; ++i)
        wait(100);
    {
        HANDLE f = CreateFileA("C:\\SHIFT.OUT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            ReadFile(f, got, sizeof got, &n, 0);
            CloseHandle(f);
        }
    }
    begin("log");
    if (n >= 6 && got[0] == 'S' && got[3] == '1')
    {
        const unsigned count = (unsigned char)got[4] | (unsigned char)got[5] << 8;
        unsigned k;
        for (k = 0; k < count && 6 + k * 4 + 3 < n; ++k)
        {
            const unsigned char *e = (const unsigned char *)got + 6 + k * 4;
            if (e[0] == 1)
                addf(" f%02x", e[1]), addf("/%02x", e[2]);
            else
            {
                char c[2] = {(char)e[2], 0};
                add(" k");
                if (e[2] >= 0x20 && e[2] < 0x7f)
                    add(c);
                else
                    addf("<%02x>", e[2]);
                addf(":%02x", e[3]);
            }
        }
    }
    flush();
    {
        HANDLE f = CreateFileA("C:\\MENUHK.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
        n = 0;
        if (f != INVALID_HANDLE_VALUE)
        {
            ReadFile(f, got, sizeof got - 1, &n, 0);
            CloseHandle(f);
        }
        got[n] = 0;
        for (i = 0; i < (int)n; ++i)
            if (got[i] == '\r' || got[i] == '\n')
                got[i] = ' ';
        begin("hook");
        add(got);
        flush();
    }
    for (i = 0; i < 50 && IsWindow(tty) && IsWindowVisible(tty); ++i)
        wait(100);
    if (IsWindow(tty) && IsWindowVisible(tty))
        PostMessageA(tty, WM_CLOSE, 0, 0);
    wait(2000);
end:
    length = 0;
    add("done=1");
    flush();
    CloseHandle(out);
    ExitProcess(0);
}
