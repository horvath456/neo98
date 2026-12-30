/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The preview of the Appearance page of Display Properties, scheme by scheme
   (tools/test_appearance_preview_host.py).

   APPEAR.EXE puts the display at 800 by 600 pixels and 16 bits per pixel,
   opens Display Properties at its Appearance page, finds the preview (the
   child of class LookPreview) and its rectangle, and for every scheme of the
   scheme box selects it as a click would (CB_SETCURSEL and CBN_SELCHANGE)
   and saves the screen within exactly that rectangle as a picture of 24
   bits, C:\APPEAR\P<dpi>_<NN>.BMP. Lines, to C:\APPEAR\OUT.TXT and to COM1:

     mode WxHxBITS dpi=N
     preview id=N rect=LEFT,TOP,RIGHT,BOTTOM
     scheme NN name WxH

   With the argument "set 120" it stores the font size of 120 dots per inch
   the way the Settings page does (as tools/font_size_fixture.c) and ends;
   Neo98 starts it again in a new session with "capture". Without an
   argument, under QEMU, the first start captures at the size Windows has,
   stores 120, writes C:\APPEAR\STAGE2 and restarts Windows; the second
   start captures at 120 and ends with MEASURE_DONE. */
#include <windows.h>
#include <stdarg.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *to, const void *from, unsigned n)
{
    unsigned char *q = to;
    const unsigned char *r = from;
    while (n--)
        *q++ = *r++;
    return to;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[400];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, lstrlenA(text), &n, 0);
}
static void rest(DWORD ms)
{
    MSG m;
    DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        /* The time may be over by now: a negative wait would never end. */
        long left = (long)(until - GetTickCount());
        MsgWaitForMultipleObjects(0, 0, FALSE, left > 0 ? left : 0, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
}

/* The screen within a rectangle, into a BMP of 24 bits, bottom-up. */
static void capture(const RECT *r, const char *name)
{
    BITMAPINFOHEADER info;
    BITMAPFILEHEADER file;
    HDC screen = GetDC(0), memory = CreateCompatibleDC(screen);
    const int width = r->right - r->left, height = r->bottom - r->top, stride = (width * 3 + 3) & ~3;
    void *bits = 0;
    HBITMAP bitmap;
    char path[64];
    DWORD n;
    HANDLE f;
    memset(&info, 0, sizeof info);
    info.biSize = sizeof info, info.biWidth = width, info.biHeight = height, info.biPlanes = 1, info.biBitCount = 24;
    bitmap = CreateDIBSection(screen, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, 0, 0);
    if (bitmap && bits)
    {
        HGDIOBJ old = SelectObject(memory, bitmap);
        BitBlt(memory, 0, 0, width, height, screen, r->left, r->top, SRCCOPY);
        SelectObject(memory, old);
        GdiFlush();
        wsprintfA(path, "C:\\APPEAR\\%s.BMP", name);
        f = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            memset(&file, 0, sizeof file);
            file.bfType = 0x4d42, file.bfOffBits = sizeof file + sizeof info;
            file.bfSize = file.bfOffBits + stride * height;
            WriteFile(f, &file, sizeof file, &n, 0);
            WriteFile(f, &info, sizeof info, &n, 0);
            WriteFile(f, bits, stride * height, &n, 0);
            CloseHandle(f);
        }
    }
    if (bitmap)
        DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(0, screen);
}

typedef struct
{
    HWND scheme, preview;
} Found;
static BOOL CALLBACK find_children(HWND h, LPARAM l)
{
    Found *f = (Found *)l;
    char klass[32];
    GetClassNameA(h, klass, sizeof klass);
    if (!lstrcmpiA(klass, "LookPreview"))
        f->preview = h;
    else if (!f->scheme && !lstrcmpiA(klass, "ComboBox") && IsWindowVisible(h) && SendMessageA(h, CB_GETCOUNT, 0, 0) > 10)
        f->scheme = h;
    return TRUE;
}

static void display_mode(void)
{
    DEVMODEA mode;
    HDC dc;
    memset(&mode, 0, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 800, mode.dmPelsHeight = 600, mode.dmBitsPerPel = 16;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    ChangeDisplaySettingsA(&mode, 0);
    rest(2500);
    dc = GetDC(0);
    say("mode %dx%dx%d dpi=%d", GetDeviceCaps(dc, HORZRES), GetDeviceCaps(dc, VERTRES),
        GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES), GetDeviceCaps(dc, LOGPIXELSY));
    ReleaseDC(0, dc);
}

static void schemes(const char *dpi)
{
    HWND sheet = 0, page;
    Found found;
    RECT r;
    char text[80], name[16];
    int i, n, tries;
    WinExec("CONTROL.EXE DESK.CPL,,2", SW_SHOWNORMAL);
    for (tries = 0; tries < 120 && !sheet; ++tries)
    {
        rest(500);
        sheet = FindWindowA("#32770", "Display Properties");
    }
    if (!sheet)
    {
        say("no sheet");
        return;
    }
    rest(3000);
    page = FindWindowExA(sheet, 0, "#32770", 0);
    while (page && !IsWindowVisible(page))
        page = FindWindowExA(sheet, page, "#32770", 0);
    memset(&found, 0, sizeof found);
    if (page)
        EnumChildWindows(page, find_children, (LPARAM)&found);
    if (!found.preview || !found.scheme)
    {
        say("no preview %d %d", found.preview != 0, found.scheme != 0);
        return;
    }
    GetWindowRect(found.preview, &r);
    say("preview id=%d rect=%ld,%ld,%ld,%ld", GetDlgCtrlID(found.preview), r.left, r.top, r.right, r.bottom);
    n = (int)SendMessageA(found.scheme, CB_GETCOUNT, 0, 0);
    for (i = 0; i < n; ++i)
    {
        SendMessageA(found.scheme, CB_SETCURSEL, i, 0);
        SendMessageA(page, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(found.scheme), CBN_SELCHANGE), (LPARAM)found.scheme);
        rest(1500);
        text[0] = 0;
        SendMessageA(found.scheme, CB_GETLBTEXT, i, (LPARAM)text);
        GetWindowRect(found.preview, &r);
        wsprintfA(name, "P%s_%02d", dpi, i);
        capture(&r, name);
        say("scheme %02d %s %ldx%ld", i, text, r.right - r.left, r.bottom - r.top);
    }
    PostMessageA(sheet, WM_COMMAND, IDCANCEL, 0);
    rest(1500);
    if (IsWindow(sheet))
        PostMessageA(sheet, WM_CLOSE, 0, 0);
    rest(1500);
}

/* The font size of `size` dots per inch for the next start, as the Settings
   page stores it (tools/font_size_fixture.c). */
static int number(const char *text)
{
    int value = 0;
    while (*text >= '0' && *text <= '9')
        value = value * 10 + (*text++ - '0');
    return value;
}
static void set_size(const char *size)
{
    static const char sizes[] = "Software\\Microsoft\\Windows\\CurrentVersion\\FontSize";
    HKEY root, settings, fonts, from;
    char chosen[32] = "", name[128], data[128], path[200];
    int wanted = number(size), best = 0;
    DWORD index, name_size, data_size;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, sizes, 0, KEY_READ, &root))
    {
        say("no FontSize");
        return;
    }
    for (index = 0; name_size = sizeof name, !RegEnumKeyExA(root, index, name, &name_size, 0, 0, 0, 0); ++index)
    {
        int this_one = number(name), a = best - wanted, b = this_one - wanted;
        if (a < 0)
            a = -a;
        if (b < 0)
            b = -b;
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
            !RegEnumValueA(from, index, name, &name_size, 0, 0, (BYTE *)data, &data_size);
             ++index)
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
                !RegEnumValueA(from, index, name, &name_size, 0, 0, (BYTE *)data, &data_size);
                 ++index)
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
    say("size %s from %s", size, chosen);
}

static const char *argument(void)
{
    const char *line = GetCommandLineA();
    if (*line == '"')
    {
        ++line;
        while (*line && *line != '"')
            ++line;
        if (*line)
            ++line;
    }
    else
        while (*line && *line != ' ')
            ++line;
    while (*line == ' ')
        ++line;
    return line;
}

void mainCRTStartup(void)
{
    const char *arg = argument();
    char dpi[8];
    int stage2;
    HDC dc;
    CreateDirectoryA("C:\\APPEAR", 0);
    stage2 = GetFileAttributesA("C:\\APPEAR\\STAGE2") != INVALID_FILE_ATTRIBUTES;
    if (!lstrcmpA(arg, "set 120"))
    {
        out = CreateFileA("C:\\APPEAR\\SET.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
        set_size("120");
        say("done");
        CloseHandle(out);
        ExitProcess(0);
    }
    out = CreateFileA(stage2 ? "C:\\APPEAR\\OUT2.TXT" : "C:\\APPEAR\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0,
                      CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    SetCursorPos(799, 599);
    rest(1500);
    {
        HWND welcome = FindWindowA("#32770", "Welcome");
        if (welcome)
            PostMessageA(welcome, WM_CLOSE, 0, 0);
    }
    display_mode();
    SetCursorPos(799, 599);
    dc = GetDC(0);
    wsprintfA(dpi, "%d", GetDeviceCaps(dc, LOGPIXELSY));
    ReleaseDC(0, dc);
    schemes(dpi);
    if (!lstrcmpA(arg, "capture") || stage2 || com == INVALID_HANDLE_VALUE)
    {
        say("done");
        say("MEASURE_DONE");
        CloseHandle(out);
        ExitProcess(0);
    }
    /* Under QEMU: 120 dots per inch for the next start. */
    set_size("120");
    CloseHandle(CreateFileA("C:\\APPEAR\\STAGE2", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    say("restarting for 120");
    CloseHandle(out);
    ExitWindowsEx(EWX_REBOOT | EWX_FORCE, 0);
    Sleep(60000);
    ExitProcess(0);
}
