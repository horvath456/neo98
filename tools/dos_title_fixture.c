/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The settings and the title of a DOS program without a PIF of its own
 * (tools/test_dos_title_host.py), measured with the same program in Windows
 * 95 OSR2 and Windows 98 SE.
 *
 * - PIFMGR's answer for C:\WINDOWS\COMMAND.COM, C:\WINDOWS\COMMAND\EDIT.COM
 *   (both have a line in APPS.INF) and C:\PASTEDOS.COM (none), through
 *   SHELL32's PifMgr_OpenProperties (ordinal 9), PifMgr_GetProperties (10)
 *   and PifMgr_CloseProperties (13): the PRG group, its flags, title,
 *   command line, working folder and icon.
 * - The same programs started with WinExec from a program whose current
 *   folder is C:\WINDOWS\SYSTEM: the window's title; for COMMAND.COM the
 *   folder it starts in (Paste of "cd>C:\CWD.TXT"), and whether the window
 *   closes after "exit" typed.
 *
 * - The same program under a name APPS.INF knows, and with a PIF of its own
 *   made through PifMgr_SetProperties (11) with "Close on exit" off and on:
 *   their properties, and whether the window closes when the program, which
 *   waits for a key, ends after "~" typed.
 *
 * C:\DOSTITLE.TXT (and COM1, when it opens) gets name=value lines.
 */
#include <windows.h>
#include <shellapi.h>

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
    int i;
    for (i = 0; i < milliseconds / 50; ++i)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
        Sleep(50);
    }
}
static void quoted(const char *text, int n)
{
    int i;
    add("\"");
    for (i = 0; i < n && text[i]; ++i)
    {
        char one[2] = {text[i], 0};
        add(one);
    }
    add("\"");
}
static void title(const char *name, HWND w)
{
    char text[128];
    const int n = IsWindow(w) ? GetWindowTextA(w, text, sizeof text) : 0;
    begin(name);
    quoted(text, n > 0 ? n : 0);
    flush();
}

typedef HANDLE(WINAPI *OpenProperties)(LPCSTR, LPCSTR, UINT, UINT);
typedef int(WINAPI *GetProperties)(HANDLE, LPCSTR, LPVOID, int, UINT);
typedef HANDLE(WINAPI *CloseProperties)(HANDLE, UINT);
typedef int(WINAPI *SetProperties)(HANDLE, LPCSTR, const VOID *, int, UINT);

/* A PIF of the program's own through PIFMGR: "Close on exit" on or off. */
static void make_pif(const char *program, int close_on_exit)
{
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    OpenProperties open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    GetProperties get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    SetProperties set = (SetProperties)GetProcAddress(shell, (LPCSTR)11);
    CloseProperties close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    static unsigned char prg[0x300];
    HANDLE h;
    if (!open || !get || !set || !close)
        return;
    h = open(program, 0, 0, 0);
    if (!h)
        return;
    if (get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        /* A title of its own, so that PIFMGR writes the PIF. */
        static const char title[] = "Own PIF";
        int k;
        for (k = 0; k < 30; ++k)
            prg[4 + k] = k < (int)sizeof title ? (unsigned char)title[k] : 0;
        prg[0] = (unsigned char)((prg[0] & ~1) | (close_on_exit ? 1 : 0));
        set(h, (LPCSTR)1, prg, 0x292, 0);
    }
    close(h, 0);
}

static void properties(const char *name, const char *program)
{
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    OpenProperties open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    GetProperties get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    CloseProperties close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    static unsigned char prg[0x300];
    char key[64];
    HANDLE h;
    int n, i;
    if (!open || !get || !close)
    {
        wsprintfA(key, "%s.pifmgr", name);
        begin(key);
        add("missing");
        flush();
        return;
    }
    h = open(program, 0, 0, 0);
    wsprintfA(key, "%s.open", name);
    begin(key);
    addf("%d", h != 0);
    flush();
    if (!h)
        return;
    for (i = 0; i < (int)sizeof prg; ++i)
        prg[i] = 0;
    n = get(h, (LPCSTR)1, prg, sizeof prg, 0); /* GROUP_PRG */
    wsprintfA(key, "%s.prg", name);
    begin(key);
    addf("%d", n);
    addf(",flags=%04x", prg[0] | prg[1] << 8);
    addf(",init=%04x", prg[2] | prg[3] << 8);
    flush();
    wsprintfA(key, "%s.title", name);
    begin(key);
    quoted((const char *)prg + 4, 30);
    flush();
    wsprintfA(key, "%s.command", name);
    begin(key);
    quoted((const char *)prg + 0x22, 128);
    flush();
    wsprintfA(key, "%s.folder", name);
    begin(key);
    quoted((const char *)prg + 0xa2, 64);
    flush();
    wsprintfA(key, "%s.icon", name);
    begin(key);
    quoted((const char *)prg + 0xe4, 80);
    addf(",%d", prg[0x134] | prg[0x135] << 8);
    flush();
    wsprintfA(key, "%s.other", name);
    begin(key);
    quoted((const char *)prg + 0x13e, 80);
    flush();
    wsprintfA(key, "%s.pif", name);
    begin(key);
    quoted((const char *)prg + 0x18e, 260);
    flush();
    close(h, 0);
}

static HWND window_before;
static HWND find_tty(void)
{
    HWND w = FindWindowA("tty", 0);
    return w && w != window_before ? w : 0;
}

static HWND start(const char *name, const char *program)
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
    if (tty)
    {
        SetForegroundWindow(tty);
        wait(4000);
        wsprintfA(key, "%s.window", name);
        title(key, tty);
    }
    return tty;
}

static void stop(HWND tty)
{
    int i;
    PostMessageA(tty, WM_CLOSE, 0, 0);
    for (i = 0; i < 50 && IsWindow(tty) && IsWindowVisible(tty); ++i)
        wait(100);
    window_before = IsWindow(tty) ? tty : 0;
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

/* The first visible dialog box of the screen other than `not`. */
static HWND found_box, box_not;
static BOOL CALLBACK find_box(HWND w, LPARAM unused)
{
    char klass[32];
    (void)unused;
    GetClassNameA(w, klass, sizeof klass);
    if (!lstrcmpA(klass, "#32770") && IsWindowVisible(w) && w != box_not)
    {
        found_box = w;
        return FALSE;
    }
    return TRUE;
}
static int box_index;
static char box_name[32];
static BOOL CALLBACK box_child(HWND w, LPARAM no)
{
    char text[200], klass[32], key[64];
    const int n = GetWindowTextA(w, text, sizeof text);
    int k;
    GetClassNameA(w, klass, sizeof klass);
    for (k = 0; k < n; ++k)
        if (text[k] == '\r' || text[k] == '\n')
            text[k] = '|';
    wsprintfA(key, "%s.box.%d", box_name, box_index++);
    begin(key);
    add(klass);
    add(",");
    quoted(text, n > 0 ? n : 0);
    flush();
    if (!lstrcmpA(klass, "Button") && n >= 2 && (text[0] == 'N' || text[1] == 'N') && !*(HWND *)no)
        *(HWND *)no = w;
    return TRUE;
}

/* Close of the window of a program that runs: what the title says, whether
   a box asks, and how the program ends. `cancel` types "~" afterwards for
   a program that kept running. */
static void close_case(const char *name, const char *program, int keep_running)
{
    char key[64];
    HWND w, no = 0;
    int i;
    DeleteFileA("C:\\PASTE.OUT");
    w = start(name, program);
    if (!w)
        return;
    box_not = 0;
    found_box = 0;
    PostMessageA(w, WM_CLOSE, 0, 0);
    wait(500);
    wsprintfA(key, "%s.closing", name);
    title(key, w);
    for (i = 0; i < 20 && !found_box; ++i)
    {
        EnumWindows(find_box, 0);
        if (!found_box)
            wait(100);
    }
    wsprintfA(key, "%s.box", name);
    begin(key);
    addf("%d", found_box != 0);
    flush();
    if (found_box)
    {
        wsprintfA(key, "%s.box.title", name);
        title(key, found_box);
        lstrcpyA(box_name, name);
        box_index = 0;
        EnumChildWindows(found_box, box_child, (LPARAM)&no);
        if (no)
        {
            PostMessageA(no, BM_CLICK, 0, 0);
            wait(1000);
        }
        wsprintfA(key, "%s.answered", name);
        title(key, w);
    }
    if (keep_running || found_box)
    {
        wait(1500);
        wsprintfA(key, "%s.running", name);
        title(key, w);
        SetForegroundWindow(w);
        wait(500);
        type_text("~");
    }
    for (i = 0; i < 100 && GetFileAttributesA("C:\\PASTE.OUT") == 0xffffffff; ++i)
        wait(100);
    {
        HANDLE f = CreateFileA("C:\\PASTE.OUT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        unsigned char v[16];
        DWORD got = 0;
        if (f != INVALID_HANDLE_VALUE)
        {
            ReadFile(f, v, sizeof v, &got, 0);
            CloseHandle(f);
        }
        if (got == 16 && program[lstrlenA(program) - 1] != 'K')
        {
            wsprintfA(key, "%s.values", name);
            begin(key);
            for (i = 0; i < 8; ++i)
                addf(i ? " %04x" : "%04x", v[2 * i] | v[2 * i + 1] << 8);
            flush();
        }
    }
    for (i = 0; i < 100 && IsWindow(w) && IsWindowVisible(w); ++i)
    {
        char text[64];
        if (GetWindowTextA(w, text, sizeof text) > 8 && text[0] == 'F' && text[1] == 'i')
            break;
        wait(100);
    }
    wsprintfA(key, "%s.closed", name);
    begin(key);
    addf("%d", !IsWindow(w) || !IsWindowVisible(w));
    flush();
    if (IsWindow(w) && IsWindowVisible(w))
    {
        wsprintfA(key, "%s.after", name);
        title(key, w);
        stop(w);
    }
}

/* Where the window draws the text of a screen filled white: the bounds of
   the white pixels in the text area, the area's place in the client. */
static void margin_case(void)
{
    HWND w = start("margin", "C:\\PASTEDOS.COM F"), area;
    RECT client, r;
    POINT origin = {0, 0};
    HDC dc;
    COLORREF white;
    int x, y, left = -1, right = -1, top = -1, bottom = -1, width, height;
    if (!w)
        return;
    wait(2000);
    area = FindWindowExA(w, 0, "ttyGrab", 0);
    GetClientRect(w, &client);
    begin("margin.client");
    addf("%d", client.right);
    addf(",%d", client.bottom);
    flush();
    if (area)
    {
        GetWindowRect(area, &r);
        ClientToScreen(w, &origin);
        width = r.right - r.left;
        height = r.bottom - r.top;
        origin.x = r.left - origin.x;
        origin.y = r.top - origin.y;
    }
    else
    {
        area = w;
        origin.y = 28;
        width = client.right;
        height = client.bottom - 28;
    }
    begin("margin.area");
    addf("%d", origin.x);
    addf(",%d", origin.y);
    addf(",%d", width);
    addf(",%d", height);
    flush();
    dc = GetDC(area);
    {
        const int dy = area == w ? 28 : 0;
        white = GetPixel(dc, width / 2, dy + height / 2);
        for (x = 0; x < width; ++x)
            if (GetPixel(dc, x, dy + height / 2) == white)
            {
                if (left < 0)
                    left = x;
                right = x;
            }
        for (y = 0; y < height; ++y)
            if (GetPixel(dc, width / 2, dy + y) == white)
            {
                if (top < 0)
                    top = y;
                bottom = y;
            }
        begin("margin.white");
        addf("%d", left);
        addf(",%d", top);
        addf(",%d", right);
        addf(",%d", bottom);
        addf(",color=%06x", (int)white);
        addf(",corner=%06x", (int)GetPixel(dc, 0, dy));
        flush();
    }
    ReleaseDC(area, dc);
    SetForegroundWindow(w);
    wait(500);
    type_text("~");
    for (x = 0; x < 100 && IsWindow(w) && IsWindowVisible(w); ++x)
        wait(100);
    if (IsWindow(w) && IsWindowVisible(w))
        stop(w);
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
    DWORD n;
    HWND tty;
    int i;
    out = CreateFileA("C:\\DOSTITLE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    for (i = 0; i < 6; ++i)
    {
        EnumWindows(close_welcome, 0);
        wait(500);
    }
    SetCurrentDirectoryA("C:\\");
    properties("command", "C:\\WINDOWS\\COMMAND.COM");
    properties("edit", "C:\\WINDOWS\\COMMAND\\EDIT.COM");
    properties("plain", "C:\\PASTEDOS.COM");
    SetCurrentDirectoryA("C:\\WINDOWS\\SYSTEM");
    properties("system.command", "C:\\WINDOWS\\COMMAND.COM");
    /* COMMAND.COM: its title, the folder it starts in, "exit". */
    DeleteFileA("C:\\CWD.TXT");
    tty = start("prompt", "C:\\WINDOWS\\COMMAND.COM");
    if (tty)
    {
        HANDLE f;
        char text[128];
        DWORD got = 0;
        type_text("cd>C:\\CWD.TXT\r");
        wait(3000);
        f = CreateFileA("C:\\CWD.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            ReadFile(f, text, sizeof text, &got, 0);
            CloseHandle(f);
        }
        while (got && (text[got - 1] == '\r' || text[got - 1] == '\n'))
            --got;
        begin("prompt.folder");
        quoted(text, (int)got);
        flush();
        type_text("exit\r");
        for (i = 0; i < 100 && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
        begin("prompt.closed");
        addf("%d", !IsWindow(tty) || !IsWindowVisible(tty));
        flush();
        if (IsWindow(tty) && IsWindowVisible(tty))
        {
            title("prompt.after", tty);
            stop(tty);
        }
    }
    /* EDIT: its title; F10, F and X end it: whether its window closes. */
    tty = start("editor", "C:\\WINDOWS\\COMMAND\\EDIT.COM");
    if (tty)
    {
        keybd_event(VK_F10, 0x44, 0, 0);
        wait(50);
        keybd_event(VK_F10, 0x44, KEYEVENTF_KEYUP, 0);
        wait(1000);
        type_text("fx");
        for (i = 0; i < 100 && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
        begin("editor.closed");
        addf("%d", !IsWindow(tty) || !IsWindowVisible(tty));
        flush();
        if (IsWindow(tty) && IsWindowVisible(tty))
        {
            title("editor.after", tty);
            /* Close: EDIT knows it and asks whether to save its text. */
            box_not = 0;
            found_box = 0;
            PostMessageA(tty, WM_CLOSE, 0, 0);
            wait(1500);
            title("editor.closing", tty);
            EnumWindows(find_box, 0);
            begin("editor.box");
            addf("%d", found_box != 0);
            flush();
            SetForegroundWindow(tty);
            wait(500);
            type_text("n");
            for (i = 0; i < 100 && IsWindow(tty) && IsWindowVisible(tty); ++i)
                wait(100);
            begin("editor.ended");
            addf("%d", !IsWindow(tty) || !IsWindowVisible(tty));
            flush();
            if (IsWindow(tty) && IsWindowVisible(tty))
            {
                title("editor.left", tty);
                stop(tty);
            }
        }
    }
    /* A program APPS.INF does not know: the folder it starts in, whether
       its window closes at its end. */
    DeleteFileA("C:\\PASTE.OUT");
    tty = start("plain", "C:\\PASTEDOS.COM C");
    {
        HANDLE f = INVALID_HANDLE_VALUE;
        char text[128];
        DWORD got = 0;
        for (i = 0; i < 100 && f == INVALID_HANDLE_VALUE; ++i)
        {
            f = CreateFileA("C:\\PASTE.OUT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
            if (f == INVALID_HANDLE_VALUE)
                wait(100);
        }
        if (f != INVALID_HANDLE_VALUE)
        {
            ReadFile(f, text, sizeof text, &got, 0);
            CloseHandle(f);
        }
        begin("plain.folder");
        quoted(text, (int)got);
        flush();
        for (i = 0; i < 100 && tty && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
        begin("plain.closed");
        addf("%d", !tty || !IsWindow(tty) || !IsWindowVisible(tty));
        flush();
        if (tty && IsWindow(tty) && IsWindowVisible(tty))
        {
            title("plain.after", tty);
            stop(tty);
        }
    }
    /* The same program under a name APPS.INF knows (BASIC.COM, a line
       without another file), and with PIFs of its own. */
    CreateDirectoryA("C:\\TEST", 0);
    CopyFileA("C:\\PASTEDOS.COM", "C:\\TEST\\BASIC.COM", FALSE);
    CopyFileA("C:\\PASTEDOS.COM", "C:\\TEST\\KEEP.COM", FALSE);
    CopyFileA("C:\\PASTEDOS.COM", "C:\\TEST\\CLOSE.COM", FALSE);
    make_pif("C:\\TEST\\KEEP.COM", 0);
    make_pif("C:\\TEST\\CLOSE.COM", 1);
    properties("inf", "C:\\TEST\\BASIC.COM");
    properties("keep", "C:\\TEST\\KEEP.COM");
    properties("close", "C:\\TEST\\CLOSE.COM");
    {
        static const char *const names[] = {"inf", "keep", "close"};
        static const char *const programs[] = {"C:\\TEST\\BASIC.COM K", "C:\\TEST\\KEEP.COM K",
                                               "C:\\TEST\\CLOSE.COM K"};
        int k;
        for (k = 0; k < 3; ++k)
        {
            char key[32];
            DeleteFileA("C:\\PASTE.OUT");
            /* The program waits for a key, so its window is found; "~"
               typed ends it. */
            tty = start(names[k], programs[k]);
            if (tty)
                type_text("~");
            for (i = 0; i < 100 && GetFileAttributesA("C:\\PASTE.OUT") == 0xffffffff; ++i)
                wait(100);
            for (i = 0; i < 100 && tty && IsWindow(tty) && IsWindowVisible(tty); ++i)
            {
                char text[64];
                if (GetWindowTextA(tty, text, sizeof text) > 8 && text[0] == 'F' && text[1] == 'i')
                    break;
                wait(100);
            }
            wsprintfA(key, "%s.closed", names[k]);
            begin(key);
            addf("%d", !tty || !IsWindow(tty) || !IsWindowVisible(tty));
            flush();
            if (tty && IsWindow(tty) && IsWindowVisible(tty))
            {
                wsprintfA(key, "%s.after", names[k]);
                title(key, tty);
                stop(tty);
            }
        }
    }
    /* KEEP.COM, whose PIF has "Close on exit" off, started in the other
       ways: ShellExecute of the program and of its PIF, CreateProcess. */
    {
        static const char *const names[] = {"shell", "pif", "create"};
        int k;
        for (k = 0; k < 3; ++k)
        {
            char key[32];
            HWND w;
            DeleteFileA("C:\\PASTE.OUT");
            wsprintfA(key, "%s.started", names[k]);
            begin(key);
            if (k == 0)
                addf("%d", (int)ShellExecuteA(0, "open", "C:\\TEST\\KEEP.COM", "K", "C:\\TEST", SW_SHOWNORMAL) > 32);
            else if (k == 1)
                addf("%d", (int)ShellExecuteA(0, "open", "C:\\TEST\\KEEP.PIF", 0, "C:\\TEST", SW_SHOWNORMAL) > 32);
            else
            {
                STARTUPINFOA si;
                PROCESS_INFORMATION pi;
                static char command[] = "C:\\TEST\\KEEP.COM K";
                int z;
                for (z = 0; z < (int)sizeof si; ++z)
                    ((char *)&si)[z] = 0;
                si.cb = sizeof si;
                addf("%d", CreateProcessA(0, command, 0, 0, FALSE, 0, 0, "C:\\TEST", &si, &pi) != 0);
            }
            flush();
            w = 0;
            for (i = 0; i < 300 && !w; ++i)
            {
                wait(100);
                w = find_tty();
            }
            if (!w)
                continue;
            SetForegroundWindow(w);
            wait(4000);
            wsprintfA(key, "%s.window", names[k]);
            title(key, w);
            type_text("~");
            for (i = 0; i < 100 && GetFileAttributesA("C:\\PASTE.OUT") == 0xffffffff; ++i)
                wait(100);
            for (i = 0; i < 100 && IsWindow(w) && IsWindowVisible(w); ++i)
            {
                char text[64];
                if (GetWindowTextA(w, text, sizeof text) > 8 && text[0] == 'F' && text[1] == 'i')
                    break;
                wait(100);
            }
            wsprintfA(key, "%s.closed", names[k]);
            begin(key);
            addf("%d", !IsWindow(w) || !IsWindowVisible(w));
            flush();
            if (IsWindow(w) && IsWindowVisible(w))
            {
                wsprintfA(key, "%s.after", names[k]);
                title(key, w);
                stop(w);
            }
        }
    }
    /* With text on the screen: a program that prints a line, and a batch
       file that echoes one, each with a PIF of its own with "Close on exit"
       off. */
    {
        HANDLE f;
        DWORD n;
        HWND w2;
        CopyFileA("C:\\PASTEDOS.COM", "C:\\TEST\\SHOW.COM", FALSE);
        make_pif("C:\\TEST\\SHOW.COM", 0);
        f = CreateFileA("C:\\TEST\\ECHO.BAT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        WriteFile(f, "@echo PASTEDOS was here\r\n", 25, &n, 0);
        CloseHandle(f);
        make_pif("C:\\TEST\\ECHO.BAT", 0);
        properties("echo", "C:\\TEST\\ECHO.BAT");
        w2 = start("show", "C:\\TEST\\SHOW.COM P");
        if (w2)
        {
            type_text("~");
            for (i = 0; i < 50 && IsWindow(w2) && IsWindowVisible(w2); ++i)
            {
                char text[64];
                if (GetWindowTextA(w2, text, sizeof text) > 8 && text[0] == 'F' && text[1] == 'i')
                    break;
                wait(100);
            }
            begin("show.closed");
            addf("%d", !IsWindow(w2) || !IsWindowVisible(w2));
            flush();
            if (IsWindow(w2) && IsWindowVisible(w2))
            {
                title("show.after", w2);
                stop(w2);
            }
        }
        begin("echo.started");
        addf("%d", WinExec("C:\\TEST\\ECHO.BAT", SW_SHOWNORMAL) > 31);
        flush();
        w2 = 0;
        for (i = 0; i < 100 && !w2; ++i)
        {
            w2 = find_tty();
            if (!w2)
                wait(50);
        }
        for (i = 0; i < 60 && w2 && IsWindow(w2) && IsWindowVisible(w2); ++i)
        {
            char text[64];
            if (GetWindowTextA(w2, text, sizeof text) > 8 && text[0] == 'F' && text[1] == 'i')
                break;
            wait(100);
        }
        begin("echo.closed");
        addf("%d", !w2 || !IsWindow(w2) || !IsWindowVisible(w2));
        addf(",%d", w2 != 0);
        flush();
        if (w2 && IsWindow(w2) && IsWindowVisible(w2))
        {
            title("echo.after", w2);
            stop(w2);
        }
    }
    /* The Close of the window: a program that knows it and acknowledges
       it, one that cancels it, one that does not know it. */
    close_case("aware", "C:\\PASTEDOS.COM Q", 0);
    close_case("cancel", "C:\\PASTEDOS.COM QC", 1);
    close_case("unaware", "C:\\PASTEDOS.COM K", 0);
    margin_case();
    lstrcpyA(line, "done=1");
    length = lstrlenA(line);
    flush();
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    CloseHandle(out);
    ExitProcess(0);
}
