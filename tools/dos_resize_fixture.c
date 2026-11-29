/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The MS-DOS window made larger and smaller, the title of a program with a
 * PIF of its own started with parameters, and the size list of the Font
 * page (tools/test_dos_resize_host.py, docs/DOS-WINDOW-START.md), measured
 * with the same program in Windows 98 SE and Windows 95 OSR2. The DOS
 * program is tools/dos_probe_fixture.asm (C:\DOSPROBE.COM), copied under a
 * name of its own for each case; "W" shows a line of text and waits for "~".
 *
 *   size.auto   no PIF (the font Auto): the window as it opens, its styles,
 *               then made larger, smaller by steps, very small, its size
 *               again, maximized and restored; each time the window, its
 *               client area, the text area, the size box of the toolbar,
 *               the scroll bars
 *   size.fixed  a PIF with the raster font 8 x 12: the same
 *   key         the frame moved by the keys (SC_SIZE, the left edge, then
 *               the bottom edge), as a person sizes it
 *   title.*     the caption of programs started with and without
 *               parameters: with a PIF of their own (its title the
 *               program's name, or one of its own, or parameters in the
 *               PIF, or memory settings, an environment size, "Close on
 *               exit"), without one, the PIF itself started
 *   cap         at 800 x 600 and 1024 x 768, the window of Auto as it opens
 *               without a PIF, with PIFs whose FNT group keeps other cells
 *               (4 x 6, 10 x 18, 8 x 12) beside Auto, and without the
 *               toolbar: where its height ends
 *   font        the size list of the Font page of the running window's
 *               property sheet and the box of its toolbar: every item's
 *               data and text
 *
 * C:\DOSSIZE.TXT (and COM1, when it opens) gets name=value lines;
 * "only=NAME" on the command line, or NAME in C:\DOSSIZE.ONE, runs one part
 * (size, key, title, font, cap).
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
static void begin(const char *prefix, const char *name)
{
    length = 0;
    add(prefix);
    add(".");
    add(name);
    add("=");
}
static void addrect(const RECT *r)
{
    addf("%d", r->left);
    addf(",%d", r->top);
    addf(",%d", r->right);
    addf(",%d", r->bottom);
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

static HWND window_before;
static HWND find_tty(void)
{
    HWND w = FindWindowA("tty", 0);
    return w && w != window_before ? w : 0;
}

static HWND found_grab, found_bar, found_box;
static BOOL CALLBACK children(HWND w, LPARAM unused)
{
    char klass[32];
    (void)unused;
    GetClassNameA(w, klass, sizeof klass);
    if (!lstrcmpiA(klass, "ttyGrab"))
        found_grab = w;
    else if (!lstrcmpiA(klass, "ToolbarWindow") || !lstrcmpiA(klass, "ToolbarWindow32"))
        found_bar = w;
    else if (!lstrcmpiA(klass, "ComboBox"))
        found_box = w;
    return TRUE;
}

/* The window as it is: its rectangle, client area, text area (in the client
   area), styles, the font of the toolbar's box, its scroll bars. */
static void window_state(const char *prefix, const char *name, HWND tty)
{
    RECT window, client, r;
    POINT origin = {0, 0};
    char text[64];
    int min, max;
    found_grab = found_bar = found_box = 0;
    EnumChildWindows(tty, children, 0);
    GetWindowRect(tty, &window);
    GetClientRect(tty, &client);
    ClientToScreen(tty, &origin);
    begin(prefix, name);
    addrect(&window);
    addf(" client %d", client.right);
    addf("x%d", client.bottom);
    if (found_grab)
    {
        GetWindowRect(found_grab, &r);
        OffsetRect(&r, -origin.x, -origin.y);
        add(" grab ");
        addrect(&r);
    }
    addf(" style %x", (int)GetWindowLongA(tty, GWL_STYLE));
    addf(" ex %x", (int)GetWindowLongA(tty, GWL_EXSTYLE));
    if (found_box)
    {
        const int at = (int)SendMessageA(found_box, CB_GETCURSEL, 0, 0);
        text[0] = 0;
        if (at >= 0 && SendMessageA(found_box, CB_GETLBTEXTLEN, at, 0) < (LRESULT)sizeof text)
            SendMessageA(found_box, CB_GETLBTEXT, at, (LPARAM)text);
        add(" box \"");
        add(text);
        add("\"");
        addf(",%x", at >= 0 ? (int)SendMessageA(found_box, CB_GETITEMDATA, at, 0) : -1);
    }
    min = max = -1;
    GetScrollRange(tty, SB_HORZ, &min, &max);
    addf(" hscroll %d", min);
    addf(",%d", max);
    addf(",%d", GetScrollPos(tty, SB_HORZ));
    min = max = -1;
    GetScrollRange(tty, SB_VERT, &min, &max);
    addf(" vscroll %d", min);
    addf(",%d", max);
    addf(",%d", GetScrollPos(tty, SB_VERT));
    if (found_grab)
    {
        min = max = -1;
        GetScrollRange(found_grab, SB_HORZ, &min, &max);
        addf(" grabh %d", min);
        addf(",%d", max);
        min = max = -1;
        GetScrollRange(found_grab, SB_VERT, &min, &max);
        addf(" grabv %d", min);
        addf(",%d", max);
        addf(" grabstyle %x", (int)GetWindowLongA(found_grab, GWL_STYLE));
        addf(" grabex %x", (int)GetWindowLongA(found_grab, GWL_EXSTYLE));
    }
    addf(" zoomed %d", IsZoomed(tty));
    flush();
}

static void type_key(BYTE vk)
{
    keybd_event(vk, (BYTE)MapVirtualKeyA(vk, 0), 0, 0);
    wait(60);
    keybd_event(vk, (BYTE)MapVirtualKeyA(vk, 0), KEYEVENTF_KEYUP, 0);
    wait(120);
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

static HWND start(const char *command, int seconds)
{
    HWND tty = 0;
    int i;
    WinExec(command, SW_SHOWNORMAL);
    for (i = 0; i < seconds * 10 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    if (tty)
    {
        SetForegroundWindow(tty);
        wait(3000);
    }
    return tty;
}

/* "~" to the program, then the window closed. */
static void finish(HWND tty)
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
    if (IsWindow(tty) && IsWindowVisible(tty))
    {
        PostMessageA(tty, WM_CLOSE, 0, 0);
        for (i = 0; i < 50 && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
    }
    window_before = IsWindow(tty) ? tty : 0;
    wait(1000);
}

/* A line for the machine that measures Windows: it takes screendumps for a
   while (BURST name milliseconds); elsewhere nothing reads it. */
static void burst(const char *name)
{
    DWORD n;
    char text[64];
    const int k = wsprintfA(text, "BURST %s 400\r\n", name);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, k, &n, 0);
    wait(1500);
}

static void resize(const char *prefix, const char *name, HWND tty, int width, int height)
{
    SetWindowPos(tty, 0, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    wait(2500);
    window_state(prefix, name, tty);
}

static void size_case(const char *prefix, const char *program)
{
    char command[64];
    HWND tty;
    RECT r;
    int w, h;
    CopyFileA("C:\\DOSPROBE.COM", program, FALSE);
    wsprintfA(command, "%s W", program);
    tty = start(command, 30);
    begin(prefix, "started");
    addf("%d", tty != 0);
    flush();
    if (!tty)
        return;
    window_state(prefix, "open", tty);
    burst(prefix[5] == 'a' ? "auto-open" : "fixed-open");
    GetWindowRect(tty, &r);
    w = r.right - r.left;
    h = r.bottom - r.top;
    begin(prefix, "metrics");
    addf("frame %d", GetSystemMetrics(SM_CXFRAME));
    addf(",%d", GetSystemMetrics(SM_CYFRAME));
    addf(" caption %d", GetSystemMetrics(SM_CYCAPTION));
    addf(" scroll %d", GetSystemMetrics(SM_CXVSCROLL));
    addf(",%d", GetSystemMetrics(SM_CYHSCROLL));
    addf(" mintrack %d", GetSystemMetrics(SM_CXMINTRACK));
    addf(",%d", GetSystemMetrics(SM_CYMINTRACK));
    flush();
    resize(prefix, "larger", tty, w + 120, h + 90);
    resize(prefix, "wider", tty, w + 120, h);
    resize(prefix, "w90", tty, w * 9 / 10, h * 9 / 10);
    resize(prefix, "w75", tty, w * 3 / 4, h * 3 / 4);
    resize(prefix, "w66", tty, w * 2 / 3, h * 2 / 3);
    burst(prefix[5] == 'a' ? "auto-w66" : "fixed-w66");
    resize(prefix, "w50", tty, w / 2, h / 2);
    resize(prefix, "narrow", tty, w / 2, h);
    resize(prefix, "short", tty, w, h / 2);
    resize(prefix, "tiny", tty, 160, 100);
    resize(prefix, "again", tty, w, h);
    resize(prefix, "larger2", tty, w + 200, h + 150);
    PostMessageA(tty, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    wait(2500);
    window_state(prefix, "max", tty);
    PostMessageA(tty, WM_SYSCOMMAND, SC_RESTORE, 0);
    wait(2500);
    window_state(prefix, "restored", tty);
    finish(tty);
}

/* The frame moved by the keys: Size of the system menu, an arrow to take
   the edge, arrows to move it, Enter. */
static void key_size(const char *prefix, const char *name, HWND tty, BYTE edge, BYTE move, int steps)
{
    int i;
    SetForegroundWindow(tty);
    wait(500);
    PostMessageA(tty, WM_SYSCOMMAND, SC_SIZE, 0);
    wait(800);
    type_key(edge);
    for (i = 0; i < steps; ++i)
        type_key(move);
    type_key(VK_RETURN);
    wait(2500);
    window_state(prefix, name, tty);
}
static void key_case(void)
{
    HWND tty;
    CopyFileA("C:\\DOSPROBE.COM", "C:\\SIZEKEY.COM", FALSE);
    tty = start("C:\\SIZEKEY.COM W", 30);
    begin("key", "started");
    addf("%d", tty != 0);
    flush();
    if (!tty)
        return;
    window_state("key", "open", tty);
    key_size("key", "left", tty, VK_LEFT, VK_RIGHT, 12);
    key_size("key", "bottom", tty, VK_DOWN, VK_UP, 12);
    key_size("key", "bottom2", tty, VK_DOWN, VK_UP, 12);
    key_size("key", "grow", tty, VK_RIGHT, VK_RIGHT, 30);
    key_size("key", "growdown", tty, VK_DOWN, VK_DOWN, 30);
    finish(tty);
}

/* A PIF for the program: its title, its parameters, the font 8 x 12. */
static void make_pif(const char *program, const char *title, const char *parameters, int fixed)
{
    unsigned char prg[0x292], fnt[0x50];
    HANDLE h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (!h)
        return;
    if (pif_get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        if (title)
            lstrcpyA((char *)prg + 4, title);
        if (parameters)
        {
            /* The command line at +0x22: the program, a space, them. */
            char *cmd = (char *)prg + 0x22;
            int n = lstrlenA(cmd);
            cmd[n] = ' ';
            lstrcpyA(cmd + n + 1, parameters);
        }
        pif_set(h, (LPCSTR)1, prg, 0x292, 0);
    }
    if (fixed && pif_get(h, (LPCSTR)8, fnt, sizeof fnt, 0) > 0)
    {
        fnt[0] &= ~0x10;
        fnt[1] &= ~0x08;
        put_word(fnt + 8, 8);
        put_word(fnt + 10, 12);
        put_word(fnt + 4, 8);
        put_word(fnt + 6, 12);
        pif_set(h, (LPCSTR)8, fnt, 0x4e, 0);
    }
    pif_close(h, 0);
}

/* A PIF with memory settings: conventional and XMS memory (KB, 0 keeps
   them), the environment's size, "Close on exit". */
static void make_memory_pif(const char *program, unsigned low, unsigned xms, unsigned env, int close)
{
    unsigned char mem[16], envg[0x58], prg[0x292];
    HANDLE h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (!h)
        return;
    if ((low || xms) && pif_get(h, (LPCSTR)4, mem, sizeof mem, 0) > 0)
    {
        if (low)
        {
            put_word(mem + 4, low);
            put_word(mem + 6, low);
        }
        if (xms)
        {
            put_word(mem + 12, xms);
            put_word(mem + 14, xms);
        }
        pif_set(h, (LPCSTR)4, mem, sizeof mem, 0);
    }
    if (env && pif_get(h, (LPCSTR)10, envg, sizeof envg, 0) > 0)
    {
        put_word(envg + 0x54, env);
        pif_set(h, (LPCSTR)10, envg, sizeof envg, 0);
    }
    if (close && pif_get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        prg[0] |= 1;
        pif_set(h, (LPCSTR)1, prg, 0x292, 0);
    }
    pif_close(h, 0);
}

static void pif_title(const char *prefix, const char *program)
{
    unsigned char prg[0x292];
    HANDLE h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (!h)
        return;
    if (pif_get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        begin(prefix, "pif");
        addf("%x", prg[0] | prg[1] << 8);
        add(",\"");
        add((char *)prg + 4);
        add("\",\"");
        add((char *)prg + 0x22);
        add("\"");
        flush();
    }
    pif_close(h, 0);
}

static void title_case(const char *prefix, const char *command, int shell)
{
    HWND tty = 0;
    char text[128] = "";
    int i;
    if (shell)
    {
        /* ShellExecute of the file before the first space, the rest its
           parameters. */
        char file[64];
        const char *p = command;
        int k = 0;
        while (*p && *p != ' ' && k < 63)
            file[k++] = *p++;
        file[k] = 0;
        while (*p == ' ')
            ++p;
        ShellExecuteA(0, 0, file, *p ? p : 0, 0, SW_SHOWNORMAL);
    }
    else if (shell == 0)
        WinExec(command, SW_SHOWNORMAL);
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    if (tty)
    {
        wait(3000);
        GetWindowTextA(tty, text, sizeof text);
    }
    begin(prefix, "title");
    add("\"");
    add(text);
    add("\"");
    flush();
    if (tty)
    {
        SetForegroundWindow(tty);
        finish(tty);
    }
}

static void process_case(const char *prefix, const char *command)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HWND tty = 0;
    char text[128] = "", line_copy[128];
    int i;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    lstrcpyA(line_copy, command);
    if (CreateProcessA(0, line_copy, 0, 0, FALSE, 0, 0, 0, &si, &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    if (tty)
    {
        wait(3000);
        GetWindowTextA(tty, text, sizeof text);
    }
    begin(prefix, "title");
    add("\"");
    add(text);
    add("\"");
    flush();
    if (tty)
        finish(tty);
}

static void title_cases(void)
{
    CreateDirectoryA("C:\\T", 0);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\T\\SETPIF.COM", FALSE);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\T\\OWNT.COM", FALSE);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\T\\PARMS.COM", FALSE);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\T\\NOPIF.COM", FALSE);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\T\\LONGNAME.COM", FALSE);
    make_pif("C:\\T\\SETPIF.COM", 0, 0, 0);
    make_pif("C:\\T\\OWNT.COM", "Own Title", 0, 0);
    make_pif("C:\\T\\PARMS.COM", 0, "W", 0);
    make_pif("C:\\T\\LONGNAME.COM", "LONGNAME", 0, 0);
    pif_title("title.setpif", "C:\\T\\SETPIF.COM");
    pif_title("title.ownt", "C:\\T\\OWNT.COM");
    pif_title("title.parms", "C:\\T\\PARMS.COM");
    title_case("title.setpif.args", "C:\\T\\SETPIF.COM W", 0);
    title_case("title.setpif.none", "C:\\T\\SETPIF.COM", 0);
    title_case("title.setpif.two", "C:\\T\\SETPIF.COM W X", 0);
    title_case("title.ownt.args", "C:\\T\\OWNT.COM W", 0);
    title_case("title.ownt.none", "C:\\T\\OWNT.COM", 0);
    title_case("title.parms.none", "C:\\T\\PARMS.COM", 0);
    title_case("title.parms.args", "C:\\T\\PARMS.COM W", 0);
    title_case("title.long.args", "C:\\T\\LONGNAME.COM W", 0);
    title_case("title.nopif.args", "C:\\T\\NOPIF.COM W", 0);
    title_case("title.nopif.none", "C:\\T\\NOPIF.COM", 0);
    title_case("title.pif.none", "C:\\T\\SETPIF.PIF", 0);
    title_case("title.pif.args", "C:\\T\\SETPIF.PIF W", 0);
    title_case("title.shell.args", "C:\\T\\SETPIF.COM W", 1);
    title_case("title.shellpif.args", "C:\\T\\SETPIF.PIF W", 1);
    process_case("title.process.args", "C:\\T\\SETPIF.COM W");
    process_case("title.process.none", "C:\\T\\SETPIF.COM");
    {
        static const struct
        {
            const char *name, *program;
            unsigned low, xms, env;
            int close;
        } memory[] = {{"conv", "C:\\T\\TCONV.COM", 256, 0, 0, 0},
                      {"xms", "C:\\T\\TXMS.COM", 0, 2048, 0, 0},
                      {"env", "C:\\T\\TENV.COM", 0, 0, 1024, 0},
                      {"close", "C:\\T\\TCLOSE.COM", 0, 0, 0, 1},
                      {"all", "C:\\T\\TALL.COM", 256, 2048, 1024, 1}};
        int k;
        for (k = 0; k < (int)(sizeof memory / sizeof *memory); ++k)
        {
            char prefix[48], command[64];
            CopyFileA("C:\\DOSPROBE.COM", memory[k].program, FALSE);
            make_memory_pif(memory[k].program, memory[k].low, memory[k].xms, memory[k].env, memory[k].close);
            wsprintfA(prefix, "title.%s.args", memory[k].name);
            wsprintfA(command, "%s W", memory[k].program);
            title_case(prefix, command, 0);
            wsprintfA(prefix, "title.%s.none", memory[k].name);
            title_case(prefix, memory[k].program, 0);
        }
    }
    {
        char current[MAX_PATH];
        GetCurrentDirectoryA(sizeof current, current);
        SetCurrentDirectoryA("C:\\T");
        title_case("title.bare.args", "SETPIF.COM W", 0);
        title_case("title.bare.none", "SETPIF W", 0);
        SetCurrentDirectoryA(current);
    }
}

static HWND found_sheet;
static DWORD sheet_thread;
static BOOL CALLBACK find_sheet(HWND w, LPARAM unused)
{
    char klass[16];
    (void)unused;
    if (!found_sheet && IsWindowVisible(w) && GetClassNameA(w, klass, sizeof klass) && !lstrcmpA(klass, "#32770") &&
        GetWindowThreadProcessId(w, 0) == sheet_thread)
        found_sheet = w;
    return TRUE;
}

static void list_items(const char *prefix, HWND list, int combo)
{
    const int count = (int)SendMessageA(list, combo ? CB_GETCOUNT : LB_GETCOUNT, 0, 0);
    int i;
    begin(prefix, "count");
    addf("%d", count);
    addf(",%d", (int)SendMessageA(list, combo ? CB_GETCURSEL : LB_GETCURSEL, 0, 0));
    addf(" style %x", (int)GetWindowLongA(list, GWL_STYLE));
    flush();
    for (i = 0; i < count && i < 64; ++i)
    {
        char text[64] = "", name[16];
        const int n = (int)SendMessageA(list, combo ? CB_GETLBTEXTLEN : LB_GETTEXTLEN, i, 0);
        if (n >= 0 && n < (int)sizeof text)
            SendMessageA(list, combo ? CB_GETLBTEXT : LB_GETTEXT, i, (LPARAM)text);
        wsprintfA(name, "item%d", i);
        begin(prefix, name);
        addf("%x", (int)SendMessageA(list, combo ? CB_GETITEMDATA : LB_GETITEMDATA, i, 0));
        addf(",%d,\"", n);
        {
            int k;
            for (k = 0; text[k]; ++k)
                if (text[k] == '\t')
                    text[k] = '|';
        }
        add(text);
        add("\"");
        flush();
    }
}

static void font_case(void)
{
    HWND tty, page;
    int i;
    CopyFileA("C:\\DOSPROBE.COM", "C:\\FONTLIST.COM", FALSE);
    tty = start("C:\\FONTLIST.COM W", 30);
    begin("font", "started");
    addf("%d", tty != 0);
    flush();
    if (!tty)
        return;
    found_grab = found_bar = found_box = 0;
    EnumChildWindows(tty, children, 0);
    if (found_box)
        list_items("font.box", found_box, 1);
    PostMessageA(tty, WM_SYSCOMMAND, 0xe005, 0);
    sheet_thread = GetWindowThreadProcessId(tty, 0);
    found_sheet = 0;
    for (i = 0; i < 300 && !found_sheet; ++i)
    {
        wait(100);
        EnumWindows(find_sheet, 0);
    }
    begin("font", "sheet");
    addf("%d", found_sheet != 0);
    flush();
    if (found_sheet)
    {
        wait(2000);
        SendMessageA(found_sheet, PSM_SETCURSEL, 1, 0);
        wait(1500);
        page = (HWND)SendMessageA(found_sheet, PSM_GETCURRENTPAGEHWND, 0, 0);
        if (page)
        {
            list_items("font.list", GetDlgItem(page, 1055), 0);
            /* The kinds of fonts: bitmap, TrueType, both. */
            begin("font", "kinds");
            addf("%d", (int)SendMessageA(GetDlgItem(page, 1057), BM_GETCHECK, 0, 0));
            addf(",%d", (int)SendMessageA(GetDlgItem(page, 1058), BM_GETCHECK, 0, 0));
            addf(",%d", (int)SendMessageA(GetDlgItem(page, 1059), BM_GETCHECK, 0, 0));
            flush();
        }
        PostMessageA(found_sheet, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED),
                     (LPARAM)GetDlgItem(found_sheet, IDCANCEL));
        wait(1500);
    }
    finish(tty);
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

/* Auto as the window opens at 800 x 600, without a PIF and with the FNT
   group's cells set to other sizes beside Auto. */
static void cap_case(void)
{
    static const struct
    {
        const char *name, *program;
        int width, height;
    } cases[] = {{"auto", "C:\\CAPAUTO.COM", 0, 0}, {"c46", "C:\\CAP46.COM", 4, 6}, {"c1018", "C:\\CAP1018.COM", 10, 18},
                 {"c812", "C:\\CAP812.COM", 8, 12}, {"bare", "C:\\CAPBARE.COM", -1, 0}};
    static const int screens[][2] = {{800, 600}, {1024, 768}};
    DEVMODEA mode;
    int k, s;
    for (s = 0; s < 2; ++s)
    {
    ZeroMemory(&mode, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = screens[s][0];
    mode.dmPelsHeight = screens[s][1];
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    begin("cap", "change");
    addf("%d", (int)ChangeDisplaySettingsA(&mode, 0));
    flush();
    wait(5000);
    {
        RECT work;
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        if (work.bottom == GetSystemMetrics(SM_CYSCREEN))
        {
            work.bottom -= 28;
            SystemParametersInfoA(SPI_SETWORKAREA, 0, &work, 0);
        }
        begin("cap", "work");
        addrect(&work);
        flush();
    }
    for (k = 0; k < (int)(sizeof cases / sizeof *cases); ++k)
    {
        char prefix[32], command[64];
        HWND tty;
        CopyFileA("C:\\DOSPROBE.COM", cases[k].program, FALSE);
        if (cases[k].width < 0)
        {
            /* Auto without the toolbar (WIN group, bit 1). */
            unsigned char win[0x40];
            HANDLE h = pif_open ? pif_open(cases[k].program, 0, 0, 0) : 0;
            if (h && pif_get(h, (LPCSTR)9, win, sizeof win, 0) > 0)
            {
                win[0] &= ~2;
                pif_set(h, (LPCSTR)9, win, 0x26, 0);
            }
            if (h)
                pif_close(h, 0);
        }
        else if (cases[k].width)
        {
            unsigned char fnt[0x50];
            HANDLE h = pif_open ? pif_open(cases[k].program, 0, 0, 0) : 0;
            if (h && pif_get(h, (LPCSTR)8, fnt, sizeof fnt, 0) > 0)
            {
                fnt[0] |= 0x10;
                put_word(fnt + 4, cases[k].width);
                put_word(fnt + 6, cases[k].height);
                put_word(fnt + 8, cases[k].width);
                put_word(fnt + 10, cases[k].height);
                pif_set(h, (LPCSTR)8, fnt, 0x4e, 0);
            }
            if (h)
                pif_close(h, 0);
        }
        wsprintfA(prefix, "cap%d.%s", screens[s][0], cases[k].name);
        wsprintfA(command, "%s W", cases[k].program);
        tty = start(command, 30);
        begin(prefix, "started");
        addf("%d", tty != 0);
        flush();
        if (!tty)
            continue;
        window_state(prefix, "open", tty);
        finish(tty);
    }
    }
    ChangeDisplaySettingsA(0, 0);
    wait(3000);
}

static int wanted(const char *command, const char *part)
{
    int i, k;
    static char one[16];
    HANDLE f = CreateFileA("C:\\DOSSIZE.ONE", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f != INVALID_HANDLE_VALUE)
    {
        DWORD n = 0;
        ReadFile(f, one, sizeof one - 1, &n, 0);
        CloseHandle(f);
        one[n] = 0;
        for (k = 0; part[k] && one[k] == part[k]; ++k)
            ;
        return !part[k] && (!one[k] || one[k] == '\r' || one[k] == '\n');
    }
    for (i = 0; command[i]; ++i)
        if (command[i] == 'o' && command[i + 1] == 'n' && command[i + 2] == 'l' && command[i + 3] == 'y' &&
            command[i + 4] == '=')
        {
            const char *p = command + i + 5;
            for (k = 0; part[k] && p[k] == part[k]; ++k)
                ;
            return !part[k] && (!p[k] || p[k] == ' ');
        }
    return 1;
}

void mainCRTStartup(void)
{
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    const char *command = GetCommandLineA();
    pif_open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    pif_get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    pif_set = (SetProperties)GetProcAddress(shell, (LPCSTR)11);
    pif_close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    out = CreateFileA("C:\\DOSSIZE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wait(2000);
    EnumWindows(close_welcome, 0);
    wait(1000);
    /* A session without a taskbar gets the band of one at the bottom, 28
       pixels, as the work area of the measuring machine has it. */
    {
        RECT work;
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        if (work.bottom == GetSystemMetrics(SM_CYSCREEN))
        {
            work.bottom -= 28;
            SystemParametersInfoA(SPI_SETWORKAREA, 0, &work, 0);
        }
    }
    {
        RECT work;
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        begin("screen", "work");
        addrect(&work);
        addf(" screen %d", GetSystemMetrics(SM_CXSCREEN));
        addf("x%d", GetSystemMetrics(SM_CYSCREEN));
        flush();
    }
    if (wanted(command, "size"))
    {
        size_case("size.auto", "C:\\SIZEAUTO.COM");
        CopyFileA("C:\\DOSPROBE.COM", "C:\\SIZEFIX.COM", FALSE);
        make_pif("C:\\SIZEFIX.COM", 0, 0, 1);
        size_case("size.fixed", "C:\\SIZEFIX.COM");
    }
    if (wanted(command, "key"))
        key_case();
    if (wanted(command, "font"))
        font_case();
    if (wanted(command, "title"))
        title_cases();
    if (wanted(command, "cap"))
        cap_case();
    length = 0;
    add("done=1");
    flush();
    CloseHandle(out);
    if (com != INVALID_HANDLE_VALUE)
        CloseHandle(com);
    ExitProcess(0);
}
