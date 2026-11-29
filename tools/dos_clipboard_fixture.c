/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The clipboard of WINOLDAP for DOS programs, INT 2Fh AX=1700h to 170Ah
 * (tools/test_dos_clipboard_host.py), measured with the same programs in
 * Windows 95 OSR2 and Windows 98 SE: this program puts a text on the
 * clipboard, starts CLIPDOS.COM (tools/dos_clipboard_fixture.asm) with
 * WinExec, copies its answers (C:\CLIP.OUT) and reads what the DOS program
 * left on the clipboard: the formats, the bytes and sizes of CF_TEXT and
 * CF_OEMTEXT.
 *
 * Then the end of a paste: PASTEDOS.COM (tools/dos_paste_fixture.asm) reads
 * the pasted keys until "~" and ends at that last key, and the MS-DOS prompt
 * gets "exit" pasted. The window's title and whether it is there, two and
 * eight seconds later, after a key typed, and after Close.
 *
 * C:\DOSCLIP.TXT (and COM1, when it opens) gets name=value lines.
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
static void begin(const char *prefix, const char *name)
{
    length = 0;
    add(prefix);
    if (name)
    {
        add(".");
        add(name);
    }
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

static void put_text(const char *text)
{
    const int n = lstrlenA(text);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE | GMEM_ZEROINIT, n + 1);
    if (!OpenClipboard(0))
        return;
    EmptyClipboard();
    if (memory)
    {
        char *p = (char *)GlobalLock(memory);
        int i;
        for (i = 0; i <= n; ++i)
            p[i] = text[i];
        GlobalUnlock(memory);
        SetClipboardData(CF_TEXT, memory);
    }
    CloseClipboard();
}

/* The formats on the clipboard, and the bytes of CF_TEXT and CF_OEMTEXT. */
static void read_clipboard(const char *prefix)
{
    static const UINT formats[] = {CF_TEXT, CF_OEMTEXT, CF_UNICODETEXT, CF_LOCALE};
    static const char *const names[] = {"text", "oem", "unicode", "locale"};
    UINT format = 0;
    unsigned i;
    if (!OpenClipboard(0))
    {
        begin(prefix, "open");
        add("0");
        flush();
        return;
    }
    begin(prefix, "formats");
    while ((format = EnumClipboardFormats(format)) != 0)
        addf(" %x", format);
    flush();
    for (i = 0; i < sizeof formats / sizeof *formats; ++i)
    {
        HANDLE h = GetClipboardData(formats[i]);
        if (!h)
            continue;
        {
            const unsigned char *p = (const unsigned char *)GlobalLock(h);
            const DWORD size = GlobalSize(h);
            DWORD k;
            begin(prefix, names[i]);
            addf("%d:", size);
            for (k = 0; p && k < size && k < 48; ++k)
                addf("%02x", p[k]);
            flush();
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
}

static HWND window_before;
static HWND find_tty(void)
{
    HWND w = FindWindowA("tty", 0);
    return w && w != window_before ? w : 0;
}

/* The window goes, or is closed. */
static void end_window(HWND tty)
{
    int i;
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
}

static char got[8192];

/* CLIPDOS.COM with a mode letter; its answers as lines of the prefix. */
static void dos_case(const char *prefix, char mode)
{
    char program[32];
    HWND tty = 0;
    int i;
    DWORD n = 0;
    DeleteFileA("C:\\CLIP.OUT");
    wsprintfA(program, "C:\\CLIPDOS.COM %c", mode);
    if (WinExec(program, SW_SHOWNORMAL) <= 31)
    {
        begin(prefix, "started");
        add("0");
        flush();
        return;
    }
    for (i = 0; i < 300; ++i)
    {
        HANDLE f;
        if (!tty)
            tty = find_tty();
        f = CreateFileA("C:\\CLIP.OUT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            ReadFile(f, got, sizeof got - 1, &n, 0);
            CloseHandle(f);
            break;
        }
        wait(100);
    }
    got[n] = 0;
    {
        char *p = got;
        while (*p)
        {
            char *end = p;
            while (*end && *end != '\r' && *end != '\n')
                ++end;
            if (end > p)
            {
                const char saved = *end;
                *end = 0;
                begin(prefix, p);
                length--; /* the "=" of begin: the line has its own */
                flush();
                *end = saved;
            }
            p = end;
            while (*p == '\r' || *p == '\n')
                ++p;
        }
    }
    wait(1000);
    if (!tty)
        tty = find_tty();
    if (tty)
        end_window(tty);
    wait(500);
}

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

static void state(const char *prefix, const char *name, HWND tty)
{
    char text[128];
    begin(prefix, name);
    addf("%d", IsWindow(tty) && IsWindowVisible(tty));
    add(",\"");
    text[0] = 0;
    if (IsWindow(tty))
        GetWindowTextA(tty, text, sizeof text);
    add(text);
    add("\"");
    flush();
}

static HWND found_box;
static BOOL CALLBACK find_box(HWND w, LPARAM unused)
{
    char klass[16];
    (void)unused;
    if (IsWindowVisible(w) && GetClassNameA(w, klass, sizeof klass) && !lstrcmpA(klass, "#32770"))
        found_box = w;
    return TRUE;
}

/* A program that ends at the last key a paste types: PASTEDOS.COM, which
   ends at "~", and the MS-DOS prompt, which ends at the Enter of "exit". */
static void paste_end(const char *prefix, const char *program, const char *text)
{
    HWND tty = 0;
    int i;
    put_text(text);
    DeleteFileA("C:\\PASTE.OUT");
    WinExec(program, SW_SHOWNORMAL);
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    if (!tty)
        return;
    SetForegroundWindow(tty);
    wait(4000);
    state(prefix, "before", tty);
    PostMessageA(tty, WM_SYSCOMMAND, command(GetSystemMenu(tty, FALSE), "&Paste", 0xe001), 0);
    for (i = 0; i < 100 && GetFileAttributesA("C:\\PASTE.OUT") == 0xffffffffu && program[3] == 'P'; ++i)
        wait(100);
    begin(prefix, "read");
    addf("%d", GetFileAttributesA("C:\\PASTE.OUT") != 0xffffffffu);
    flush();
    wait(2000);
    state(prefix, "2s", tty);
    wait(6000);
    state(prefix, "8s", tty);
    SetForegroundWindow(tty);
    wait(300);
    keybd_event('A', 0x1e, 0, 0);
    wait(80);
    keybd_event('A', 0x1e, KEYEVENTF_KEYUP, 0);
    wait(3000);
    state(prefix, "key", tty);
    PostMessageA(tty, WM_CLOSE, 0, 0);
    wait(3000);
    state(prefix, "close", tty);
    found_box = 0;
    EnumWindows(find_box, 0);
    begin(prefix, "box");
    if (found_box)
    {
        char text[128];
        GetWindowTextA(found_box, text, sizeof text);
        add("\"");
        add(text);
        add("\"");
        PostMessageA(found_box, WM_COMMAND, IDYES, 0);
        wait(3000);
    }
    flush();
    state(prefix, "after", tty);
    if (IsWindow(tty))
        end_window(tty);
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
    out = CreateFileA("C:\\DOSCLIP.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wait(3000);
    EnumWindows(close_welcome, 0);
    /* "Win " and the ANSI letters a, o and u with diaeresis, sharp s, the
       section sign, the euro sign, a line end. */
    put_text("Win \xe4\xf6\xfc\xdf \xa7\x80\r\n");
    read_clipboard("before");
    dos_case("read", 'R');
    dos_case("oem", 'O');
    read_clipboard("oem.after");
    dos_case("ansi", 'A');
    read_clipboard("ansi.after");
    dos_case("both", 'B');
    read_clipboard("both.after");
    put_text("Win");
    dos_case("closed", 'N');
    read_clipboard("closed.after");
    dos_case("empty", 'E');
    read_clipboard("empty.after");
    paste_end("end", "C:\\PASTEDOS.COM K", "abc~");
    paste_end("exit", "C:\\WINDOWS\\COMMAND.COM", "exit\r\n");
    length = 0;
    add("done=1");
    flush();
    CloseHandle(out);
    ExitProcess(0);
}
