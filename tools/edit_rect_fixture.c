/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The formatting rectangle of an edit control (tools/test_edit_rect_host.py).
 *
 * For multi-line and single-line edits without a border, with WS_BORDER,
 * with WS_EX_CLIENTEDGE and with both, of three heights (a few lines, less than a line
 * and its edges, one line and its edges), in the system font and in
 * DEFAULT_GUI_FONT, one line each:
 *
 *   <case>=client w,h|line h|style s|across ...|down ...|init l,t,r,b|
 *          margins m|set a:l,t,r,b|null0 l,t,r,b|set a:l,t,r,b|
 *          np a:l,t,r,b|small a:l,t,r,b|wide a:l,t,r,b|margin l,t,r,b|
 *          again a:l,t,r,b|null l,t,r,b
 *
 * style is GetWindowLong(GWL_STYLE) after the creation; across and down
 * the pixels of the window from its left and top edge, through its middle;
 * init is EM_GETRECT of the new control, margins EM_GETMARGINS; null0
 * EM_GETRECT after EM_SETRECT with no rectangle while the margins are 0; set,
 * np, small and wide are the answer of EM_SETRECT, EM_SETRECTNP, EM_SETRECT
 * of a rectangle lower than a line and EM_SETRECT of one larger than the
 * window, and EM_GETRECT after each; margin is EM_GETRECT after
 * EM_SETMARGINS (4 and 6) and again EM_SETRECT once more after it; null
 * EM_GETRECT after EM_SETRECT with no rectangle.
 *
 * The first line is the logical size of the display (LOGPIXELSY). At 96 dots
 * per inch the program then stores 144 the way Display Properties does
 * (tools/font_size_fixture.c) and restarts Windows; started again at 144 it
 * measures once more. Every line goes into C:\EDRECT\RESULT.TXT (at 144
 * after the lines of 96) and to COM1, the last "MEASURE_DONE": the same
 * program measures the real Windows under QEMU.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static char line[1024];
static void addf(const char *format, ...)
{
    char piece[256];
    va_list list;
    va_start(list, format);
    wvsprintfA(piece, format, list);
    va_end(list);
    if (lstrlenA(line) + lstrlenA(piece) < (int)sizeof line - 3)
        lstrcatA(line, piece);
}
static void flush(void)
{
    DWORD n;
    lstrcatA(line, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, line, lstrlenA(line), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, line, lstrlenA(line), &n, 0);
    line[0] = 0;
}
static void add_rect(const char *name, HWND e)
{
    RECT r;
    memset(&r, 0x77, sizeof r);
    SendMessageA(e, EM_GETRECT, 0, (LPARAM)&r);
    addf("|%s %d,%d,%d,%d", name, (int)r.left, (int)r.top, (int)r.right, (int)r.bottom);
}
static void set_rect(const char *name, HWND e, UINT message, int l, int t, int r, int b)
{
    RECT set;
    LRESULT answer;
    RECT got;
    set.left = l, set.top = t, set.right = r, set.bottom = b;
    answer = SendMessageA(e, message, 0, (LPARAM)&set);
    memset(&got, 0x77, sizeof got);
    SendMessageA(e, EM_GETRECT, 0, (LPARAM)&got);
    addf("|%s %d:%d,%d,%d,%d", name, (int)answer, (int)got.left, (int)got.top, (int)got.right, (int)got.bottom);
}

static int number(const char *text)
{
    int n = 0;
    while (*text >= '0' && *text <= '9')
        n = n * 10 + *text++ - '0';
    return n;
}
/* The font size as the Settings page of Display Properties stores it:
   tools/font_size_fixture.c. */
static void set_size(const char *size)
{
    static const char sizes[] = "Software\\Microsoft\\Windows\\CurrentVersion\\FontSize";
    HKEY root, settings, fonts, from;
    char chosen[32] = "", name[128], data[128], path[200];
    int wanted = number(size), best = 0;
    DWORD index, name_size, data_size;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, sizes, 0, KEY_READ, &root))
        return;
    for (index = 0; name_size = sizeof name, !RegEnumKeyExA(root, index, name, &name_size, 0, 0, 0, 0); ++index)
    {
        int this_one = number(name), a = best - wanted, b = this_one - wanted;
        if (a < 0) a = -a;
        if (b < 0) b = -b;
        if (!best || a > b)
        {
            best = this_one;
            lstrcpyA(chosen, name);
        }
    }
    if (!best || RegCreateKeyA(HKEY_CURRENT_CONFIG, "Display\\Settings", &settings))
        return;
    wsprintfA(path, "%s\\System", chosen);
    if (!RegOpenKeyExA(root, path, 0, KEY_READ, &from))
    {
        for (index = 0; name_size = sizeof name, data_size = sizeof data,
             !RegEnumValueA(from, index, name, &name_size, 0, 0, (BYTE *)data, &data_size); ++index)
        {
            RegSetValueExA(settings, data, 0, REG_SZ, (const BYTE *)name, lstrlenA(name));
            WritePrivateProfileStringA("boot", data, name, "system.ini");
        }
        RegCloseKey(from);
    }
    wsprintfA(path, "%s\\User", chosen);
    if (!RegOpenKeyExA(root, path, 0, KEY_READ, &from))
    {
        RegDeleteKeyA(HKEY_CURRENT_CONFIG, "Display\\Fonts");
        if (!RegCreateKeyA(HKEY_CURRENT_CONFIG, "Display\\Fonts", &fonts))
        {
            for (index = 0; name_size = sizeof name, data_size = sizeof data,
                 !RegEnumValueA(from, index, name, &name_size, 0, 0, (BYTE *)data, &data_size); ++index)
            {
                RegSetValueExA(fonts, data, 0, REG_SZ, (const BYTE *)name, lstrlenA(name));
                WriteProfileStringA("fonts", data, NULL);
            }
            RegCloseKey(fonts);
        }
        RegCloseKey(from);
    }
    RegSetValueExA(settings, "DPILogicalX", 0, REG_SZ, (const BYTE *)size, lstrlenA(size));
    RegSetValueExA(settings, "DPILogicalY", 0, REG_SZ, (const BYTE *)size, lstrlenA(size));
    RegSetValueExA(settings, "DPIPhysicalX", 0, REG_SZ, (const BYTE *)size, lstrlenA(size));
    RegSetValueExA(settings, "DPIPhysicalY", 0, REG_SZ, (const BYTE *)size, lstrlenA(size));
    wsprintfA(path, "100,%s,%s", size, size);
    WritePrivateProfileStringA("boot.description", "aspect", path, "system.ini");
    RegCloseKey(settings);
    RegCloseKey(root);
}

static HWND parent;
static void measure(const char *name, DWORD style, DWORD ex, int height, HFONT font)
{
    HWND e = CreateWindowExA(ex, "EDIT", "Text", WS_CHILD | WS_VISIBLE | style, 10, 10, 200, height, parent, 0,
                             GetModuleHandleA(0), 0);
    RECT client;
    TEXTMETRICA tm;
    HDC dc;
    HGDIOBJ old;
    if (!e)
    {
        addf("%s=failed", name);
        flush();
        return;
    }
    if (font)
        SendMessageA(e, WM_SETFONT, (WPARAM)font, 0);
    dc = GetDC(e);
    old = SelectObject(dc, font ? (HGDIOBJ)font : GetStockObject(SYSTEM_FONT));
    GetTextMetricsA(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(e, dc);
    GetClientRect(e, &client);
    addf("%s=client %d,%d|line %d|style %08x", name, (int)client.right, (int)client.bottom, (int)tm.tmHeight,
         (unsigned)GetWindowLongA(e, GWL_STYLE));
    {
        /* The pixels of the window: across its middle from the left edge,
           down its middle from the top. */
        MSG msg;
        HDC wdc;
        RECT wr;
        int i;
        UpdateWindow(parent);
        UpdateWindow(e);
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&msg);
        GetWindowRect(e, &wr);
        wdc = GetWindowDC(e);
        addf("|across");
        for (i = 0; i < 4; ++i)
            addf(" %06x", (unsigned)GetPixel(wdc, i, (wr.bottom - wr.top) / 2) & 0xffffff);
        addf("|down");
        for (i = 0; i < 4; ++i)
            addf(" %06x", (unsigned)GetPixel(wdc, (wr.right - wr.left) / 2, i) & 0xffffff);
        ReleaseDC(e, wdc);
    }
    add_rect("init", e);
    addf("|margins %08x", (unsigned)SendMessageA(e, EM_GETMARGINS, 0, 0));
    set_rect("set", e, EM_SETRECT, 10, 7, 150, 57);
    SendMessageA(e, EM_SETRECT, 0, 0);
    add_rect("null0", e);
    set_rect("set", e, EM_SETRECT, 10, 7, 150, 57);
    set_rect("np", e, EM_SETRECTNP, 5, 3, 120, 41);
    set_rect("small", e, EM_SETRECT, 20, 4, 60, 9);
    set_rect("wide", e, EM_SETRECT, -5, -6, 500, 400);
    SendMessageA(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELONG(4, 6));
    add_rect("margin", e);
    set_rect("again", e, EM_SETRECT, 10, 7, 150, 57);
    SendMessageA(e, EM_SETRECT, 0, 0);
    add_rect("null", e);
    flush();
    DestroyWindow(e);
}

void mainCRTStartup(void)
{
    static const struct { const char *name; DWORD style, ex; } kinds[] = {
        {"plain", 0, 0}, {"border", WS_BORDER, 0}, {"edge", 0, WS_EX_CLIENTEDGE},
        {"both", WS_BORDER, WS_EX_CLIENTEDGE}};
    static const int heights[] = {100, 12, 26};
    WNDCLASSA c;
    HDC screen;
    int k, h, f, m;
    int dpi;
    CreateDirectoryA("C:\\EDRECT", 0);
    screen = GetDC(0);
    dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(0, screen);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (dpi == 96)
        out = CreateFileA("C:\\EDRECT\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    else
    {
        /* The lines of 96 once more: the log of the serial port starts anew
           with the restart. */
        static char before[16384];
        DWORD n = 0;
        out = CreateFileA("C:\\EDRECT\\RESULT.TXT", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
        if (out != INVALID_HANDLE_VALUE && ReadFile(out, before, sizeof before - 1, &n, 0) && n &&
            serial != INVALID_HANDLE_VALUE)
            WriteFile(serial, before, n, &n, 0);
        SetFilePointer(out, 0, 0, FILE_END);
    }
    addf("dpi=%d", dpi);
    flush();
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpszClassName = "EdRect";
    RegisterClassA(&c);
    parent = CreateWindowExA(WS_EX_TOPMOST, "EdRect", "Edit rectangles", WS_POPUP | WS_VISIBLE, 20, 20, 300, 200, 0, 0,
                             GetModuleHandleA(0), 0);
    SetForegroundWindow(parent);
    for (m = 0; m < 2; ++m)
        for (k = 0; k < 4; ++k)
            for (h = 0; h < 3; ++h)
                for (f = 0; f < 2; ++f)
                {
                    char name[64];
                    wsprintfA(name, "%s.%s.%d.%s", m ? "single" : "multi", kinds[k].name, heights[h], f ? "gui" : "system");
                    measure(name, kinds[k].style | (m ? ES_AUTOHSCROLL : ES_MULTILINE | ES_AUTOVSCROLL), kinds[k].ex,
                            heights[h], f ? (HFONT)GetStockObject(DEFAULT_GUI_FONT) : 0);
                }
    /* EM_SETRECT with no rectangle: of a control that wraps its lines and of
       one that scrolls them sideways (ES_AUTOHSCROLL). */
    for (m = 0; m < 2; ++m)
    {
        HWND e = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | (m ? ES_AUTOHSCROLL : 0),
                                 10, 10, 240, 120, parent, 0, GetModuleHandleA(0), 0);
        SendMessageA(e, WM_SETTEXT, 0, (LPARAM)"abcdef");
        addf("%s=", m ? "nullh" : "nullw");
        add_rect("init", e);
        set_rect("set", e, EM_SETRECT, 30, 20, 100, 50);
        SendMessageA(e, EM_SETRECT, 0, 0);
        add_rect("null", e);
        flush();
        DestroyWindow(e);
    }
    lstrcpyA(line, "done");
    flush();
    if (dpi == 96)
    {
        CloseHandle(out);
        set_size("144");
        /* A host that starts the program again itself leaves this file;
           then the program ends here, after 96 only. */
        if (GetFileAttributesA("C:\\EDRECT\\NOREBOOT.TXT") == INVALID_FILE_ATTRIBUTES)
            ExitWindowsEx(EWX_REBOOT, 0);
        else if (serial != INVALID_HANDLE_VALUE)
        {
            DWORD n;
            WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
        }
        ExitProcess(0);
    }
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    ExitProcess(0);
}
