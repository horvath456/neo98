/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Paste of the MS-DOS window (tools/test_dos_paste_host.py), measured with
 * the same program in Windows 95 OSR2 and Windows 98 SE. For each case the
 * program puts a text on the clipboard as CF_TEXT, starts a DOS program with
 * WinExec, waits for its window (class "tty"), sends WINOLDAP's Paste
 * (WM_SYSCOMMAND of the system menu's item) and reads what the program got:
 *
 * - C:\PASTEDOS.COM (tools/dos_paste_fixture.asm) reads the keys by
 *   INT 16h, INT 21h or with an IRQ1 handler of its own and writes them to
 *   C:\PASTE.OUT: the characters, their scan codes, the BIOS ticks the
 *   paste took;
 * - C:\WINDOWS\COMMAND.COM gets "echo abc>C:\ECHO.OUT" and "exit": the
 *   file, the window's title before and after the exit, whether the window
 *   stays.
 *
 * C:\DOSPASTE.TXT (and COM1, when it opens) gets name=value lines; the
 * test compares them with the lines of Windows. The first argument picks
 * cases by their first letters (all without one).
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static char line[1024];
static int length;
static unsigned char got[0xf000];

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
    int i;
    for (i = 0; i < milliseconds / 50; ++i)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
        Sleep(50);
    }
}

/* A character as the lines show it: printable ASCII as it is, others and
   the backslash and quote as \xNN. */
static void character(unsigned c)
{
    if (c >= 0x20 && c < 0x7f && c != '\\' && c != '"')
    {
        char one[2] = {(char)c, 0};
        add(one);
    }
    else
        addf("\\x%02x", (int)c);
}

static void title(const char *name, HWND w)
{
    char text[128];
    const int n = IsWindow(w) ? GetWindowTextA(w, text, sizeof text) : 0;
    begin(name);
    add("\"");
    if (n > 0)
        add(text);
    add("\"");
    flush();
}

static void clipboard(const char *text, int n)
{
    HGLOBAL memory;
    if (!OpenClipboard(0))
        return;
    EmptyClipboard();
    memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, n + 1);
    if (memory)
    {
        char *p = (char *)GlobalLock(memory);
        int i;
        for (i = 0; i < n; ++i)
            p[i] = text[i];
        p[n] = 0;
        GlobalUnlock(memory);
        SetClipboardData(CF_TEXT, memory);
    }
    CloseClipboard();
}

static HWND window_before;
static HWND find_tty(void)
{
    HWND w = FindWindowA("tty", 0);
    /* a window of an earlier case that is still closing does not count */
    return w && w != window_before ? w : 0;
}

/* The item of the system menu with this text, also in a popup. */
static UINT command(HMENU menu, const char *wanted, UINT otherwise)
{
    int count = GetMenuItemCount(menu), i;
    char text[64];
    for (i = 0; i < count; ++i)
    {
        const UINT id = GetMenuItemID(menu, i);
        if (id == 0xffffffffu && GetSubMenu(menu, i))
        {
            const UINT inner = command(GetSubMenu(menu, i), wanted, 0);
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

/* Starts the program, waits for its window and pastes. */
static void key(BYTE vk, BYTE scan)
{
    keybd_event(vk, scan, 0, 0);
    wait(100);
    keybd_event(vk, scan, KEYEVENTF_KEYUP, 0);
    wait(300);
}

/* Types the text with the keyboard (keybd_event), a key at a time. */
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

/* The same, all keys at once without a pause, as fast as a program or a
   touch keyboard sends them. */
static void type_burst(const char *text)
{
    for (; *text; ++text)
    {
        const SHORT scan = VkKeyScanA(*text);
        const BYTE vk = (BYTE)(scan & 0xff), code = (BYTE)MapVirtualKeyA(vk, 0);
        if (scan & 0x100)
            keybd_event(VK_SHIFT, 0x2a, 0, 0);
        keybd_event(vk, code, 0, 0);
        keybd_event(vk, code, KEYEVENTF_KEYUP, 0);
        if (scan & 0x100)
            keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
    }
}

/* Alt and a letter, as for a menu of EDIT. */
static void alt_key(BYTE vk, BYTE scan)
{
    keybd_event(VK_MENU, 0x38, 0, 0);
    wait(100);
    keybd_event(vk, scan, 0, 0);
    wait(100);
    keybd_event(vk, scan, KEYEVENTF_KEYUP, 0);
    wait(100);
    keybd_event(VK_MENU, 0x38, KEYEVENTF_KEYUP, 0);
    wait(1000);
}

/* Starts the program and waits for its window, in front. */
static HWND start_program(const char *name, const char *program)
{
    HWND tty = 0;
    int i;
    char key_name[64];
    wsprintfA(key_name, "%s.started", name);
    begin(key_name);
    addf("%d", WinExec(program, SW_SHOWNORMAL) > 31);
    flush();
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    wsprintfA(key_name, "%s.window", name);
    begin(key_name);
    addf("%d", tty != 0);
    flush();
    if (tty)
    {
        SetForegroundWindow(tty);
        wait(4000);
        wsprintfA(key_name, "%s.title", name);
        title(key_name, tty);
    }
    return tty;
}

/* Paste by the keyboard, as a person does it: Alt+Space opens the system
   menu, E its Edit, P Paste. */
static void keyboard_paste(const char *name, HWND tty)
{
    char key_name[64];
    HWND popup;
    SetForegroundWindow(tty);
    wait(1000);
    keybd_event(VK_MENU, 0x38, 0, 0);
    wait(100);
    keybd_event(VK_SPACE, 0x39, 0, 0);
    wait(100);
    keybd_event(VK_SPACE, 0x39, KEYEVENTF_KEYUP, 0);
    wait(100);
    keybd_event(VK_MENU, 0x38, KEYEVENTF_KEYUP, 0);
    wait(1500);
    popup = FindWindowA("#32768", 0);
    wsprintfA(key_name, "%s.menu", name);
    begin(key_name);
    addf("%d", popup != 0 && IsWindowVisible(popup));
    flush();
    key('E', 0x12);
    wait(500);
    key('P', 0x19);
}

static HWND start_and_paste(const char *name, const char *program, int by_keyboard)
{
    HWND tty = 0;
    int i;
    char key[64];
    wsprintfA(key, "%s.started", name);
    begin(key);
    addf("%d", WinExec(program, SW_SHOWNORMAL) > 31);
    flush();
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    wsprintfA(key, "%s.window", name);
    begin(key);
    addf("%d", tty != 0);
    flush();
    if (!tty)
        return 0;
    /* COMMAND.COM and the program have started and wait for keys; the
       window is in front, as after a start from the shell. */
    SetForegroundWindow(tty);
    wait(4000);
    wsprintfA(key, "%s.title", name);
    title(key, tty);
    if (by_keyboard)
        keyboard_paste(name, tty);
    else
        PostMessageA(tty, WM_SYSCOMMAND, command(GetSystemMenu(tty, FALSE), "&Paste", 0xe001), 0);
    wait(200);
    wsprintfA(key, "%s.pasting", name);
    title(key, tty);
    return tty;
}

/* The window closes, or stays as finished: then it is closed. */
static void end_window(const char *name, HWND tty, int seconds)
{
    char key[64], text[128];
    int i;
    for (i = 0; i < seconds * 10 && IsWindow(tty) && IsWindowVisible(tty); ++i)
    {
        if (GetWindowTextA(tty, text, sizeof text) > 9 && text[0] == 'F' && text[1] == 'i' &&
            text[2] == 'n' && text[8] == ' ')
            break;
        wait(100);
    }
    wsprintfA(key, "%s.closed", name);
    begin(key);
    addf("%d", !IsWindow(tty) || !IsWindowVisible(tty));
    addf(",%d", i / 10);
    flush();
    if (IsWindow(tty) && IsWindowVisible(tty))
    {
        wsprintfA(key, "%s.after", name);
        title(key, tty);
        PostMessageA(tty, WM_CLOSE, 0, 0);
        for (i = 0; i < 50 && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
    }
    window_before = IsWindow(tty) ? tty : 0;
}

static int read_file(const char *path, int seconds, int *size)
{
    int i;
    *size = 0;
    for (i = 0; i < seconds * 10; ++i)
    {
        HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            DWORD n = 0;
            ReadFile(f, got, sizeof got, &n, 0);
            CloseHandle(f);
            *size = (int)n;
            return 1;
        }
        wait(100);
    }
    return 0;
}

/* A case of PASTEDOS.COM: the mode letter, the text. */
static void dos_case(const char *name, char mode, const char *text, int n, int seconds, int by_keyboard)
{
    char program[32], key[64];
    HWND tty;
    int size, count, i, entry;
    DeleteFileA("C:\\PASTE.OUT");
    clipboard(text, n);
    if (mode == 'W' || mode == 'S')
    {
        wsprintfA(program, "C:\\PASTEDOS.COM K%c", mode);
        mode = 'K';
    }
    else
        wsprintfA(program, "C:\\PASTEDOS.COM %c", mode);
    tty = start_and_paste(name, program, by_keyboard);
    if (!tty)
        return;
    wsprintfA(key, "%s.file", name);
    begin(key);
    addf("%d", read_file("C:\\PASTE.OUT", seconds, &size));
    flush();
    if (size >= 16 && got[0] == 'P' && got[3] == '1')
    {
        entry = (mode == 'D' || mode == 'R') ? 1 : 2;
        count = got[6] | got[7] << 8;
        if (mode == 'R')
            count = (size - 16);
        wsprintfA(key, "%s.count", name);
        begin(key);
        addf("%d", count);
        flush();
        wsprintfA(key, "%s.ticks", name);
        begin(key);
        addf("%d", got[10] | got[11] << 8 | got[12] << 16);
        flush();
        wsprintfA(key, "%s.flags", name);
        begin(key);
        addf("%02x", got[14]);
        addf(",%02x", got[15]);
        flush();
        if (mode == 'H')
        {
            wsprintfA(key, "%s.irq1", name);
            begin(key);
            addf("%d", got[8] | got[9] << 8);
            flush();
        }
        /* The text in lines of 64 characters, then the scan codes. */
        for (i = 0; i < count && 16 + i * entry < size; i += 64)
        {
            int k;
            wsprintfA(key, "%s.text.%d", name, i / 64);
            begin(key);
            add("\"");
            for (k = i; k < i + 64 && k < count && 16 + k * entry < size; ++k)
                character(got[16 + k * entry]);
            add("\"");
            flush();
            if (entry == 2 && i < 256)
            {
                wsprintfA(key, "%s.scan.%d", name, i / 64);
                begin(key);
                for (k = i; k < i + 64 && k < count && 16 + k * 2 + 1 < size; ++k)
                    addf(k > i ? " %02x" : "%02x", got[16 + k * 2 + 1]);
                flush();
            }
        }
    }
    /* A program that ends at the last pasted key leaves its paste unended
       and its window as it is, in Windows and Neo98: ten seconds, then the
       window is closed. A window that closes does so at once. */
    end_window(name, tty, 10);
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

static char long_text[8000];

void mainCRTStartup(void)
{
    const char *args = GetCommandLineA(), *cases = "";
    DWORD n;
    int i, size;
    HWND tty;
    /* The cases named after the program's name. */
    if (*args == '"')
    {
        for (++args; *args && *args != '"'; ++args)
            ;
        if (*args)
            ++args;
    }
    else
        while (*args && *args != ' ')
            ++args;
    while (*args == ' ')
        ++args;
    cases = args;
    out = CreateFileA("C:\\DOSPASTE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    /* The Welcome box of the first start would lie over the windows. */
    for (i = 0; i < 6; ++i)
    {
        EnumWindows(close_welcome, 0);
        wait(500);
    }
#define WANTED(c) (!*cases || (cases[0] == (c) || cases[1] == (c) || cases[2] == (c) || cases[3] == (c) || \
                               cases[4] == (c) || cases[5] == (c) || cases[6] == (c) || cases[7] == (c)))
    /* k: the prompt line copied from the screen, read by INT 16h. */
    if (WANTED('k'))
        dos_case("keys", 'K', "C:\\>echo abc\r\n~", 15, 30, 0);
    /* e: the same by INT 16h AH=10h. */
    if (WANTED('e'))
        dos_case("enhanced", 'E', "C:\\>echo abc\r\n~", 15, 30, 0);
    /* d: by INT 21h AH=08h. */
    if (WANTED('d'))
        dos_case("dos", 'D', "C:\\>echo abc\r\n~", 15, 30, 0);
    /* r: by INT 21h AH=3Fh from the console. */
    if (WANTED('r'))
        dos_case("line", 'R', "first line\r\nsecond ~\r\n", 21, 30, 0);
    /* h: with an IRQ1 handler of the program. */
    if (WANTED('h'))
        dos_case("hook", 'H', "C:\\>echo abc\r\n~", 15, 30, 0);
    /* o: ends of lines, a tab and characters of the ANSI code page: a
       lone LF, a lone CR, CR LF; a umlaut, sharp s and e acute, which the
       OEM code page has, the euro sign and a copyright sign, which it has
       not, the section sign, which it has below 20h. */
    if (WANTED('o'))
        dos_case("oem", 'K', "a\tb\nc\rd\r\ne\xe4\xdf\xe9\x80\xa9\xa7~", 18, 30, 0);
    /* w: the prompt line again, read by a program that asks for keys two
       seconds more after the last one. */
    if (WANTED('w'))
        dos_case("linger", 'W', "C:\\>echo abc\r\n~", 15, 30, 0);
    /* s: the prompt line again, read by a slow program: the title says
       "Paste - " while the text is being typed. */
    if (WANTED('s'))
        dos_case("slow", 'S', "C:\\>echo abc\r\n~", 15, 30, 0);
    /* z: the characters 80h to FFh of the ANSI code page: what USER's
       CF_OEMTEXT and CharToOemBuff make of them, and what Paste types. */
    if (WANTED('z'))
    {
        static char ansi[130], oem[130];
        int k;
        for (k = 0; k < 128; ++k)
            ansi[k] = (char)(0x80 + k);
        ansi[128] = '~';
        ansi[129] = 0;
        clipboard(ansi, 129);
        for (k = 0; k < 128; k += 32)
        {
            char key_name[32];
            int j;
            wsprintfA(key_name, "ansi.charoem.%d", k / 32);
            CharToOemBuffA(ansi + k, oem, 32);
            begin(key_name);
            for (j = 0; j < 32; ++j)
                addf(j ? " %02x" : "%02x", (unsigned char)oem[j]);
            flush();
        }
        if (OpenClipboard(0))
        {
            HANDLE h = GetClipboardData(CF_OEMTEXT);
            const unsigned char *p = h ? (const unsigned char *)GlobalLock(h) : 0;
            for (k = 0; p && k < 128; k += 32)
            {
                char key_name[32];
                int j;
                wsprintfA(key_name, "ansi.oemtext.%d", k / 32);
                begin(key_name);
                for (j = 0; j < 32; ++j)
                    addf(j ? " %02x" : "%02x", p[k + j]);
                flush();
            }
            if (p)
                GlobalUnlock(h);
            CloseClipboard();
        }
        dos_case("ansi", 'K', ansi, 129, 30, 0);
    }
    /* a: the same pasted by the keyboard through the system menu: Alt,
       Space, E, P. */
    if (WANTED('a'))
        dos_case("alt", 'K', "C:\\>echo abc\r\n~", 15, 30, 1);
    /* l: a long text, 75 lines of 80 characters. */
    if (WANTED('l'))
    {
        int k = 0, row;
        for (row = 0; row < 75; ++row)
        {
            int c;
            wsprintfA(long_text + k, "%04d ", row);
            k += 5;
            for (c = 0; c < 73; ++c)
                long_text[k++] = (char)('a' + (row + c) % 26);
            long_text[k++] = '\r';
            long_text[k++] = '\n';
        }
        long_text[k++] = '~';
        dos_case("long", 'K', long_text, k, 240, 0);
    }
    /* b: forty keys typed at once, capitals and colons with Shift. */
    if (WANTED('b'))
    {
        static const char burst[] = "Burst: The Quick Brown Fox, 0123456789~";
        DeleteFileA("C:\\PASTE.OUT");
        window_before = 0;
        tty = start_program("burst", "C:\\PASTEDOS.COM K");
        if (tty)
        {
            type_burst(burst);
            begin("burst.file");
            addf("%d", read_file("C:\\PASTE.OUT", 30, &size));
            flush();
            if (size >= 16)
            {
                const int count = got[6] | got[7] << 8;
                begin("burst.text");
                add("\"");
                for (i = 0; i < count && 16 + 2 * i < size; ++i)
                    character(got[16 + 2 * i]);
                add("\"");
                flush();
            }
            end_window("burst", tty, 60);
        }
    }
    /* t: PASTEDOS.COM ended by typed keys, no paste: whether the window
       stays as finished. */
    if (WANTED('t'))
    {
        DeleteFileA("C:\\PASTE.OUT");
        window_before = 0;
        tty = start_program("typed", "C:\\PASTEDOS.COM K");
        if (tty)
        {
            type_text("ab~");
            begin("typed.file");
            addf("%d", read_file("C:\\PASTE.OUT", 30, &size));
            flush();
            end_window("typed", tty, 60);
        }
    }
    /* f: COMMAND.COM ended by "exit" typed. */
    if (WANTED('f'))
    {
        window_before = 0;
        tty = start_program("exit", "C:\\WINDOWS\\COMMAND.COM");
        if (tty)
        {
            type_text("exit\r");
            end_window("exit", tty, 60);
        }
    }
    /* x: EDIT: the paste, then File > Save and File > Exit typed. */
    if (WANTED('x'))
    {
        static const char text[] = "hello edit\r\nsecond line\r\n";
        DeleteFileA("C:\\EDITPST.TXT");
        clipboard(text, sizeof text - 1);
        window_before = 0;
        tty = start_program("edit", "C:\\WINDOWS\\COMMAND\\EDIT.COM C:\\EDITPST.TXT");
        if (tty)
        {
            PostMessageA(tty, WM_SYSCOMMAND, command(GetSystemMenu(tty, FALSE), "&Paste", 0xe001), 0);
            wait(4000);
            alt_key('F', 0x21);
            key('S', 0x1f);
            wait(2000);
            alt_key('F', 0x21);
            key('X', 0x2d);
            begin("edit.file");
            addf("%d", read_file("C:\\EDITPST.TXT", 20, &size));
            flush();
            begin("edit.text");
            add("\"");
            for (i = 0; i < size; ++i)
                character(got[i]);
            add("\"");
            flush();
            end_window("edit", tty, 60);
        }
    }
    /* c: COMMAND.COM started by WinExec, as Run starts "command". */
    if (WANTED('c'))
    {
        static const char text[] = "echo abc>C:\\ECHO.OUT\r\nexit\r\n";
        DeleteFileA("C:\\ECHO.OUT");
        clipboard(text, sizeof text - 1);
        window_before = 0;
        tty = start_and_paste("command", "C:\\WINDOWS\\COMMAND.COM", 0);
        if (tty)
        {
            begin("command.file");
            addf("%d", read_file("C:\\ECHO.OUT", 30, &size));
            flush();
            begin("command.echo");
            add("\"");
            for (i = 0; i < size; ++i)
                character(got[i]);
            add("\"");
            flush();
            end_window("command", tty, 10);
        }
    }
    lstrcpyA(line, "done=1");
    length = lstrlenA(line);
    flush();
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    CloseHandle(out);
    ExitProcess(0);
}
