/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * What a setting of the MS-DOS window's properties does, changed in the
 * property sheet of a running window and in the PIF before the start
 * (tools/test_dos_settings_effect_host.py), measured with the same program
 * in Windows 95 OSR2 and Windows 98 SE. The DOS program is
 * tools/dos_probe_fixture.asm (a copy under a name of its own for each case,
 * without a PIF of its own before).
 *
 * The sheet is the window's own (WINOLDAP's Properties, E005h); a page is
 * chosen by PSM_SETCURSEL (Program 0, Font 1, Memory 2, Screen 3, Misc 4),
 * a control is set as a click or a choice of the user sets it, and OK
 * applies it. Cases:
 *
 *   exit       Program: "Close on exit" on; the program ends after it
 *   toolbar    Screen: "Display toolbar" off
 *   font       Font: the third size of the list
 *   memory     Memory: the fourth conventional size; the box that comes,
 *              and what the program is given now and after a new start
 *   usage      Screen: Full-screen, then Alt+Enter back
 *   altenter   Misc: Alt+Enter off, then Alt+Enter typed
 *   fast       Misc: "Fast pasting" off, then a paste into PASTEDOS.COM
 *              (tools/dos_paste_fixture.asm) with an IRQ1 handler of its own
 *   pif        the PIF before the start: conventional 256 KB, EMS 1024 KB,
 *              XMS 2048 KB, environment 1024 bytes, DPMI 2048 KB, the
 *              toolbar off, the raster font 8 x 12, "Close on exit" on
 *
 * C:\DOSSET.TXT (and COM1, when it opens) gets name=value lines.
 */
#include <windows.h>
#include <prsht.h>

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

static HWND window_before;
static HWND find_tty(void)
{
    HWND w = FindWindowA("tty", 0);
    return w && w != window_before ? w : 0;
}

static HWND found, found_skip;
static DWORD found_thread;
static BOOL CALLBACK find_dialog(HWND w, LPARAM unused)
{
    char klass[16];
    (void)unused;
    if (!found && w != found_skip && IsWindowVisible(w) && GetClassNameA(w, klass, sizeof klass) &&
        !lstrcmpA(klass, "#32770") && GetWindowThreadProcessId(w, 0) == found_thread)
        found = w;
    return TRUE;
}
/* A dialog of the window's thread other than `other_than`: the sheet, or a
   box over it. */
static HWND dialog_of(HWND tty, HWND other_than, int seconds)
{
    int i;
    found_thread = GetWindowThreadProcessId(tty, 0);
    found_skip = other_than;
    for (i = 0; i < seconds * 10; ++i)
    {
        found = 0;
        EnumWindows(find_dialog, 0);
        if (found)
            return found;
        wait(100);
    }
    return 0;
}

/* The texts of a box's statics, then OK. */
static void box_text(const char *prefix, const char *name, HWND box)
{
    HWND child = 0;
    char text[300];
    begin(prefix, name);
    while ((child = FindWindowExA(box, child, "Static", 0)) != 0)
        if (GetWindowTextA(child, text, sizeof text) > 0)
        {
            add("\"");
            add(text);
            add("\" ");
        }
    flush();
    PostMessageA(box, WM_COMMAND, IDOK, 0);
    wait(1500);
}

/* The property sheet of the window, the page chosen. */
static HWND open_page(const char *prefix, HWND tty, int page, HWND *sheet)
{
    HWND current;
    *sheet = 0;
    PostMessageA(tty, WM_SYSCOMMAND, 0xe005, 0);
    *sheet = dialog_of(tty, 0, 30);
    begin(prefix, "sheet");
    addf("%d", *sheet != 0);
    flush();
    if (!*sheet)
        return 0;
    wait(2000);
    SendMessageA(*sheet, PSM_SETCURSEL, page, 0);
    wait(1000);
    current = (HWND)SendMessageA(*sheet, PSM_GETCURRENTPAGEHWND, 0, 0);
    return current;
}

/* OK of the sheet; a box that comes then is written down and closed. */
static void apply(const char *prefix, HWND tty, HWND sheet)
{
    HWND box;
    PostMessageA(sheet, WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), (LPARAM)GetDlgItem(sheet, IDOK));
    wait(2500);
    box = dialog_of(tty, sheet, 2);
    if (box)
    {
        box_text(prefix, "box", box);
        wait(1500);
    }
    if (IsWindow(sheet) && IsWindowVisible(sheet))
    {
        begin(prefix, "sheet.stays");
        add("1");
        flush();
        PostMessageA(sheet, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), (LPARAM)GetDlgItem(sheet, IDCANCEL));
        wait(1500);
    }
}

static void click(HWND page, int id)
{
    HWND control = GetDlgItem(page, id);
    if (control)
        SendMessageA(control, BM_CLICK, 0, 0);
    wait(500);
}

static HWND found_grab, found_bar;
static BOOL CALLBACK children(HWND w, LPARAM unused)
{
    char klass[32];
    (void)unused;
    GetClassNameA(w, klass, sizeof klass);
    if (!lstrcmpiA(klass, "ttyGrab"))
        found_grab = w;
    else if (!lstrcmpiA(klass, "ToolbarWindow") || !lstrcmpiA(klass, "ToolbarWindow32"))
        found_bar = w;
    return TRUE;
}

/* The window: there, its title, client, text area, toolbar, maximized. */
static void window_state(const char *prefix, const char *name, HWND tty)
{
    RECT client = {0}, grab = {0};
    char text[128] = "";
    found_grab = found_bar = 0;
    if (IsWindow(tty))
    {
        EnumChildWindows(tty, children, 0);
        GetClientRect(tty, &client);
        if (found_grab)
            GetClientRect(found_grab, &grab);
        GetWindowTextA(tty, text, sizeof text);
    }
    begin(prefix, name);
    addf("%d", IsWindow(tty) && IsWindowVisible(tty));
    add(",\"");
    add(text);
    add("\"");
    addf(",client %d", client.right);
    addf("x%d", client.bottom);
    addf(",grab %d", grab.right);
    addf("x%d", grab.bottom);
    addf(",toolbar %d", found_bar && IsWindowVisible(found_bar));
    addf(",iconic %d", IsIconic(tty));
    addf(",zoomed %d", IsZoomed(tty));
    flush();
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

static HWND start(const char *prefix, const char *name, const char *mode)
{
    char program[64];
    HWND tty = 0;
    int i;
    wsprintfA(program, "C:\\%s.COM", name);
    CopyFileA("C:\\DOSPROBE.COM", program, FALSE);
    wsprintfA(program, "C:\\%s.COM %s", name, mode);
    DeleteFileA("C:\\MEMORY.OUT");
    DeleteFileA("C:\\SHIFT.OUT");
    WinExec(program, SW_SHOWNORMAL);
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    if (tty)
    {
        SetForegroundWindow(tty);
        wait(4000);
    }
    window_state(prefix, "start", tty);
    return tty;
}

/* "~" to the program; the window goes, stays "Finished -", or is closed. */
static void finish(const char *prefix, HWND tty)
{
    int i;
    if (!tty)
        return;
    SetForegroundWindow(tty);
    wait(500);
    type_text("~");
    for (i = 0; i < 60 && IsWindow(tty) && IsWindowVisible(tty); ++i)
    {
        char text[64];
        if (GetWindowTextA(tty, text, sizeof text) > 9 && text[0] == 'F' && text[1] == 'i')
            break;
        wait(100);
    }
    wait(1000);
    window_state(prefix, "end", tty);
    if (IsWindow(tty) && IsWindowVisible(tty))
    {
        HWND box;
        PostMessageA(tty, WM_CLOSE, 0, 0);
        wait(1500);
        /* Windows' question about a program that still runs: Yes. */
        if (IsWindow(tty) && (box = dialog_of(tty, 0, 1)) != 0)
        {
            box_text(prefix, "question", box);
            PostMessageA(box, WM_COMMAND, IDYES, 0);
        }
        for (i = 0; i < 50 && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
    }
    window_before = IsWindow(tty) ? tty : 0;
    wait(1000);
}

static void memory_report(const char *prefix, const char *name)
{
    char got[512];
    DWORD n = 0;
    int i;
    HANDLE f = INVALID_HANDLE_VALUE;
    for (i = 0; i < 100 && f == INVALID_HANDLE_VALUE; ++i)
    {
        f = CreateFileA("C:\\MEMORY.OUT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f == INVALID_HANDLE_VALUE)
            wait(100);
    }
    if (f != INVALID_HANDLE_VALUE)
    {
        ReadFile(f, got, sizeof got - 1, &n, 0);
        CloseHandle(f);
    }
    got[n] = 0;
    for (i = 0; i < (int)n; ++i)
        if (got[i] == '\r' || got[i] == '\n')
            got[i] = ' ';
    begin(prefix, name);
    add(got);
    flush();
}

typedef HANDLE(WINAPI *OpenProperties)(LPCSTR, LPCSTR, UINT, UINT);
typedef int(WINAPI *GetProperties)(HANDLE, LPCSTR, LPVOID, int, UINT);
typedef HANDLE(WINAPI *CloseProperties)(HANDLE, UINT);
typedef int(WINAPI *SetProperties)(HANDLE, LPCSTR, const VOID *, int, UINT);
static OpenProperties pif_open;
static GetProperties pif_get;
static SetProperties pif_set;
static CloseProperties pif_close;

static void put_word(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

/* The groups of a program's PIF as the case writes them down. */
static void pif_groups(const char *prefix, const char *program)
{
    unsigned char mem[16], env[0x58], prg[0x292];
    HANDLE h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (!h)
        return;
    if (pif_get(h, (LPCSTR)4, mem, sizeof mem, 0) > 0)
    {
        begin(prefix, "pif.mem");
        addf("%d", mem[4] | mem[5] << 8);
        addf(",%d", mem[6] | mem[7] << 8);
        addf(" ems %d", mem[8] | mem[9] << 8);
        addf(",%d", mem[10] | mem[11] << 8);
        addf(" xms %d", mem[12] | mem[13] << 8);
        addf(",%d", mem[14] | mem[15] << 8);
        flush();
    }
    if (pif_get(h, (LPCSTR)10, env, sizeof env, 0) > 0)
    {
        begin(prefix, "pif.env");
        addf("%d", env[0x54] | env[0x55] << 8);
        addf(" dpmi %d", env[0x56] | env[0x57] << 8);
        flush();
    }
    if (pif_get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        begin(prefix, "pif.prg");
        addf("%x", prg[0] | prg[1] << 8);
        flush();
    }
    pif_close(h, 0);
}

static void sheet_case_exit(void)
{
    HWND sheet, page, tty = start("exit", "SETEXIT", "W");
    if (!tty)
        return;
    page = open_page("exit", tty, 0, &sheet);
    if (page)
    {
        begin("exit", "before");
        addf("%d", (int)SendMessageA(GetDlgItem(page, 4015), BM_GETCHECK, 0, 0));
        flush();
        click(page, 4015);
        apply("exit", tty, sheet);
    }
    window_state("exit", "applied", tty);
    finish("exit", tty);
    begin("exit", "pif");
    addf("%d", GetFileAttributesA("C:\\SETEXIT.PIF") != 0xffffffffu);
    flush();
}

static void sheet_case_toolbar(void)
{
    HWND sheet, page, tty = start("toolbar", "SETBAR", "W");
    if (!tty)
        return;
    page = open_page("toolbar", tty, 3, &sheet);
    if (page)
    {
        begin("toolbar", "before");
        addf("%d", (int)SendMessageA(GetDlgItem(page, 1049), BM_GETCHECK, 0, 0));
        flush();
        click(page, 1049);
        apply("toolbar", tty, sheet);
    }
    wait(1000);
    window_state("toolbar", "applied", tty);
    finish("toolbar", tty);
}

static void sheet_case_font(void)
{
    HWND sheet, page, tty = start("font", "SETFONT", "W");
    if (!tty)
        return;
    page = open_page("font", tty, 1, &sheet);
    if (page)
    {
        HWND list = GetDlgItem(page, 1055);
        begin("font", "list");
        addf("%d", (int)SendMessageA(list, LB_GETCOUNT, 0, 0));
        addf(",%d", (int)SendMessageA(list, LB_GETCURSEL, 0, 0));
        addf(",%x", (int)SendMessageA(list, LB_GETITEMDATA, 2, 0));
        flush();
        SendMessageA(list, LB_SETCURSEL, 2, 0);
        SendMessageA(page, WM_COMMAND, MAKEWPARAM(1055, LBN_SELCHANGE), (LPARAM)list);
        wait(500);
        apply("font", tty, sheet);
    }
    wait(1500);
    window_state("font", "applied", tty);
    finish("font", tty);
}

static void sheet_case_memory(void)
{
    HWND sheet, page, tty = start("memory", "SETMEM", "M");
    if (!tty)
        return;
    memory_report("memory", "first");
    page = open_page("memory", tty, 2, &sheet);
    if (page)
    {
        HWND list = GetDlgItem(page, 1016);
        begin("memory", "list");
        addf("%d", (int)SendMessageA(list, CB_GETCOUNT, 0, 0));
        addf(",%d", (int)SendMessageA(list, CB_GETCURSEL, 0, 0));
        flush();
        SendMessageA(list, CB_SETCURSEL, 3, 0);
        SendMessageA(page, WM_COMMAND, MAKEWPARAM(1016, CBN_SELCHANGE), (LPARAM)list);
        wait(500);
        apply("memory", tty, sheet);
    }
    pif_groups("memory", "C:\\SETMEM.COM");
    finish("memory", tty);
    tty = start("memory.again", "SETMEM", "M");
    memory_report("memory", "again");
    finish("memory.again", tty);
}

static void sheet_case_usage(void)
{
    HWND sheet, page, tty = start("usage", "SETUSE", "W");
    if (!tty)
        return;
    page = open_page("usage", tty, 3, &sheet);
    if (page)
    {
        click(page, 1044);
        apply("usage", tty, sheet);
    }
    wait(3000);
    window_state("usage", "applied", tty);
    keybd_event(VK_MENU, 0x38, 0, 0);
    wait(100);
    keybd_event(VK_RETURN, 0x1c, 0, 0);
    wait(100);
    keybd_event(VK_RETURN, 0x1c, KEYEVENTF_KEYUP, 0);
    wait(100);
    keybd_event(VK_MENU, 0x38, KEYEVENTF_KEYUP, 0);
    wait(4000);
    window_state("usage", "back", tty);
    finish("usage", tty);
}

static void sheet_case_alt_enter(void)
{
    HWND sheet, page, tty = start("altenter", "SETALT", "S");
    if (!tty)
        return;
    page = open_page("altenter", tty, 4, &sheet);
    if (page)
    {
        begin("altenter", "before");
        addf("%d", (int)SendMessageA(GetDlgItem(page, 1076), BM_GETCHECK, 0, 0));
        addf(",fast %d", (int)SendMessageA(GetDlgItem(page, 1081), BM_GETCHECK, 0, 0));
        flush();
        click(page, 1076);
        apply("altenter", tty, sheet);
    }
    SetForegroundWindow(tty);
    wait(1000);
    keybd_event(VK_MENU, 0x38, 0, 0);
    wait(100);
    keybd_event(VK_RETURN, 0x1c, 0, 0);
    wait(100);
    keybd_event(VK_RETURN, 0x1c, KEYEVENTF_KEYUP, 0);
    wait(100);
    keybd_event(VK_MENU, 0x38, KEYEVENTF_KEYUP, 0);
    wait(3000);
    window_state("altenter", "typed", tty);
    finish("altenter", tty);
    {
        char got[64];
        DWORD n = 0;
        HANDLE f = CreateFileA("C:\\SHIFT.OUT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            ReadFile(f, got, sizeof got, &n, 0);
            CloseHandle(f);
        }
        begin("altenter", "keys");
        if (n >= 6)
        {
            DWORD k;
            for (k = 6; k + 3 < n; k += 4)
                if (got[k] == 2)
                    addf(" %02x", (unsigned char)got[k + 2]), addf(":%02x", (unsigned char)got[k + 3]);
        }
        flush();
    }
}

static UINT menu_command(HMENU menu, const char *wanted, UINT otherwise)
{
    int count = GetMenuItemCount(menu), i;
    char text[64];
    for (i = 0; i < count; ++i)
    {
        const UINT id = GetMenuItemID(menu, i);
        if (id == 0xffffffffu && GetSubMenu(menu, i))
        {
            const UINT inner = menu_command(GetSubMenu(menu, i), wanted, 0);
            if (inner)
                return inner;
        }
        else if (GetMenuStringA(menu, i, text, sizeof text, MF_BYPOSITION) > 0)
        {
            int k = 0;
            while (wanted[k] && text[k] == wanted[k])
                ++k;
            if (!wanted[k])
                return id;
        }
    }
    return otherwise;
}

/* Misc: "Fast pasting" off, then a paste into PASTEDOS.COM with an IRQ1
   handler of its own (tools/dos_paste_fixture.asm, H): the keyboard
   interrupts it sees. */
static void sheet_case_fast(void)
{
    HWND sheet, page, tty = 0;
    HGLOBAL memory;
    int i;
    char got[32];
    DWORD n = 0;
    HANDLE f;
    if (OpenClipboard(0))
    {
        EmptyClipboard();
        memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE | GMEM_ZEROINIT, 8);
        if (memory)
        {
            char *p = (char *)GlobalLock(memory);
            lstrcpyA(p, "abc~");
            GlobalUnlock(memory);
            SetClipboardData(CF_TEXT, memory);
        }
        CloseClipboard();
    }
    DeleteFileA("C:\\PASTE.OUT");
    CopyFileA("C:\\PASTEDOS.COM", "C:\\SETFAST.COM", FALSE);
    WinExec("C:\\SETFAST.COM H", SW_SHOWNORMAL);
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    if (!tty)
        return;
    SetForegroundWindow(tty);
    wait(4000);
    page = open_page("fast", tty, 4, &sheet);
    if (page)
    {
        begin("fast", "before");
        addf("%d", (int)SendMessageA(GetDlgItem(page, 1081), BM_GETCHECK, 0, 0));
        flush();
        click(page, 1081);
        apply("fast", tty, sheet);
    }
    SetForegroundWindow(tty);
    wait(1000);
    PostMessageA(tty, WM_SYSCOMMAND, menu_command(GetSystemMenu(tty, FALSE), "&Paste", 0xe001), 0);
    for (i = 0; i < 300 && GetFileAttributesA("C:\\PASTE.OUT") == 0xffffffffu; ++i)
        wait(100);
    f = CreateFileA("C:\\PASTE.OUT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f != INVALID_HANDLE_VALUE)
    {
        ReadFile(f, got, sizeof got, &n, 0);
        CloseHandle(f);
    }
    begin("fast", "paste");
    if (n >= 16)
    {
        addf("count %d", (unsigned char)got[6] | (unsigned char)got[7] << 8);
        addf(" irq1 %d", (unsigned char)got[8] | (unsigned char)got[9] << 8);
    }
    flush();
    finish("fast", tty);
}

static void pif_case(void)
{
    unsigned char mem[16], env[0x58], prg[0x292], win[0x40], fnt[0x50];
    HANDLE h;
    HWND tty;
    CopyFileA("C:\\DOSPROBE.COM", "C:\\SETPIF.COM", FALSE);
    h = pif_open ? pif_open("C:\\SETPIF.COM", 0, 0, 0) : 0;
    if (!h)
        return;
    if (pif_get(h, (LPCSTR)4, mem, sizeof mem, 0) > 0)
    {
        put_word(mem + 4, 256);
        put_word(mem + 6, 256);
        put_word(mem + 8, 1024);
        put_word(mem + 10, 1024);
        put_word(mem + 12, 2048);
        put_word(mem + 14, 2048);
        pif_set(h, (LPCSTR)4, mem, sizeof mem, 0);
    }
    if (pif_get(h, (LPCSTR)10, env, sizeof env, 0) > 0)
    {
        put_word(env + 0x54, 1024);
        put_word(env + 0x56, 2048);
        pif_set(h, (LPCSTR)10, env, sizeof env, 0);
    }
    if (pif_get(h, (LPCSTR)9, win, sizeof win, 0) > 0)
    {
        win[0] &= ~2;
        pif_set(h, (LPCSTR)9, win, 0x26, 0);
    }
    if (pif_get(h, (LPCSTR)8, fnt, sizeof fnt, 0) > 0)
    {
        fnt[0] &= ~0x10;
        fnt[1] &= ~0x08;
        put_word(fnt + 8, 8);
        put_word(fnt + 10, 12);
        put_word(fnt + 4, 8);
        put_word(fnt + 6, 12);
        pif_set(h, (LPCSTR)8, fnt, 0x4e, 0);
    }
    if (pif_get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        prg[0] |= 1;
        pif_set(h, (LPCSTR)1, prg, 0x292, 0);
    }
    pif_close(h, 0);
    pif_groups("pif", "C:\\SETPIF.COM");
    tty = start("pif", "SETPIF", "M");
    memory_report("pif", "memory");
    finish("pif", tty);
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
    pif_open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    pif_get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    pif_set = (SetProperties)GetProcAddress(shell, (LPCSTR)11);
    pif_close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    out = CreateFileA("C:\\DOSSET.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wait(3000);
    EnumWindows(close_welcome, 0);
    sheet_case_exit();
    sheet_case_toolbar();
    sheet_case_font();
    sheet_case_memory();
    sheet_case_alt_enter();
    sheet_case_fast();
    pif_case();
    sheet_case_usage();
    length = 0;
    add("done=1");
    flush();
    CloseHandle(out);
    ExitProcess(0);
}
