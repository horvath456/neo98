/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * What going through Windows 98's own programs left to measure, one program
 * for one boot of the real Windows 98 SE under QEMU and the same program in
 * Neo98 (tools/test_program_walk_host.py).
 *
 * list       an owner-drawn list box of fixed height in a dialog of MS Sans
 *            Serif 8 whose procedure leaves WM_MEASUREITEM alone (Disk
 *            Cleanup's list): the height WM_MEASUREITEM offered and the item
 *            height after the creation and after WM_SETFONT; list boxes with
 *            WS_HSCROLL and no horizontal extent: whether the bar is there
 *            (the style bit, the client height), with and without
 *            LBS_DISABLENOSCROLL; the same list made by CreateWindow.
 * dib        an 8-bit DIB whose header is a BITMAPV4HEADER (108 bytes) or a
 *            BITMAPV5HEADER (124 bytes), its colour table after the header
 *            (Kodak Imaging draws its pictures so): StretchDIBits,
 *            SetDIBitsToDevice and SetDIBits into a 24-bit DIB section,
 *            CreateDIBSection's colour table, and where GetDIBits writes the
 *            table for such a header.
 * font       EnumFontFamiliesA, EnumFontsA and EnumFontFamiliesExA for a
 *            face of WIN.INI's [FontSubstitutes] (MS Shell Dlg, Helv, Tms
 *            Rmn, Helvetica, Times) and for MS Sans Serif: how many calls,
 *            the first face name and type; GetTextFaceA of a font made with
 *            that name (Internet Explorer's HTML dialogs ask so).
 * wall       the registry's wallpaper written as Windows' RUNONCE.EXE writes
 *            it after setup (REG_SZ of no bytes) while WIN.INI names
 *            setup's picture: what the registry and the profile functions
 *            answer, also after SPI_SETDESKWALLPAPER with (LPVOID)-1.
 *
 * map        a named mapping of a file that is still open when the file has
 *            grown and the same name is asked for with the larger size
 *            (Outlook Express's DIRECTDB.DLL remaps its stores so): the
 *            answer, the error, views of the old and of the new size.
 *
 * Every line goes into C:\MEAS\WALK.TXT and to COM1, the last
 * "MEASURE_DONE".
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *q = d;
    const unsigned char *r = s;
    while (n--)
        *q++ = *r++;
    return d;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void put(const char *s)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}
static char line[1024];
static void addf(const char *format, ...)
{
    char piece[512];
    va_list list;
    va_start(list, format);
    wvsprintfA(piece, format, list);
    va_end(list);
    if (lstrlenA(line) + lstrlenA(piece) < (int)sizeof line - 3)
        lstrcatA(line, piece);
}
static void flush(void)
{
    lstrcatA(line, "\r\n");
    put(line);
    line[0] = 0;
}

static HINSTANCE instance;

/* ---- list boxes ---- */

static WORD *word_align(WORD *p) { return (WORD *)(((ULONG_PTR)p + 3) & ~3); }
static WORD *wide(WORD *p, const char *s)
{
    while (*s)
        *p++ = (WORD)(unsigned char)*s++;
    *p++ = 0;
    return p;
}
static WORD *control(WORD *p, DWORD style, short x, short y, short cx, short cy, WORD id, WORD klass)
{
    DLGITEMTEMPLATE *t;
    p = word_align(p);
    t = (DLGITEMTEMPLATE *)p;
    t->style = style;
    t->dwExtendedStyle = 0;
    t->x = x;
    t->y = y;
    t->cx = cx;
    t->cy = cy;
    t->id = id;
    p = (WORD *)(t + 1);
    *p++ = 0xffff;
    *p++ = klass;
    *p++ = 0; /* no text */
    *p++ = 0; /* no creation data */
    return p;
}

static int measured = -1, measured_calls = 0;
static void list_report(HWND dialog, int id, const char *name)
{
    HWND list = GetDlgItem(dialog, id);
    RECT client;
    LONG style = GetWindowLongA(list, GWL_STYLE);
    GetClientRect(list, &client);
    addf("list.%s=height:%d,hscroll:%d,vscroll:%d,client:%dx%d", name,
         (int)SendMessageA(list, LB_GETITEMHEIGHT, 0, 0), (style & WS_HSCROLL) != 0, (style & WS_VSCROLL) != 0,
         client.right, client.bottom);
    flush();
}
static BOOL CALLBACK list_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_MEASUREITEM)
    {
        ++measured_calls;
        measured = (int)((MEASUREITEMSTRUCT *)lp)->itemHeight;
        return FALSE;
    }
    if (message == WM_INITDIALOG)
    {
        int i;
        addf("list.measure=calls:%d,offered:%d", measured_calls, measured);
        flush();
        list_report(dialog, 100, "owner");
        list_report(dialog, 101, "plain");
        list_report(dialog, 102, "disable");
        for (i = 0; i < 3; ++i)
        {
            SendDlgItemMessageA(dialog, 100, LB_ADDSTRING, 0, (LPARAM) "Temporary Internet Files");
            SendDlgItemMessageA(dialog, 101, LB_ADDSTRING, 0, (LPARAM) "Temporary Internet Files");
            SendDlgItemMessageA(dialog, 102, LB_ADDSTRING, 0, (LPARAM) "Temporary Internet Files");
        }
        list_report(dialog, 100, "owner3");
        list_report(dialog, 101, "plain3");
        list_report(dialog, 102, "disable3");
        PostMessageA(dialog, WM_COMMAND, IDCANCEL, 0);
        return TRUE;
    }
    if (message == WM_DRAWITEM)
        return TRUE;
    if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL)
    {
        EndDialog(dialog, 0);
        return TRUE;
    }
    return FALSE;
}
static LRESULT CALLBACK plain_window(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_MEASUREITEM)
    {
        ++measured_calls;
        measured = (int)((MEASUREITEMSTRUCT *)lp)->itemHeight;
        return 0;
    }
    return DefWindowProcA(window, message, wp, lp);
}
static void lists(void)
{
    static WORD data[1024];
    WORD *p = data;
    DLGTEMPLATE *t = (DLGTEMPLATE *)p;
    WNDCLASSA wc;
    HWND parent, list;
    memset(data, 0, sizeof data);
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT;
    t->cdit = 3;
    t->x = 10;
    t->y = 10;
    t->cx = 235;
    t->cy = 215;
    p = (WORD *)(t + 1);
    *p++ = 0; /* menu */
    *p++ = 0; /* class */
    p = wide(p, "Lists");
    *p++ = 8;
    p = wide(p, "MS Sans Serif");
    /* Disk Cleanup's list (CLEANMGR.EXE, dialog 101, control 1000). */
    p = control(p, 0x50b10151, 7, 43, 221, 53, 100, 0x83);
    p = control(p, 0x50b10101, 7, 100, 221, 53, 101, 0x83);
    p = control(p, 0x50b11101, 7, 157, 221, 53, 102, 0x83);
    measured = -1;
    measured_calls = 0;
    DialogBoxIndirectParamA(instance, (DLGTEMPLATE *)data, 0, list_dialog, 0);

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = plain_window;
    wc.hInstance = instance;
    wc.lpszClassName = "WalkListParent";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassA(&wc);
    parent = CreateWindowExA(0, "WalkListParent", "Parent", WS_OVERLAPPEDWINDOW, 0, 0, 300, 300, 0, 0, instance, 0);
    measured = -1;
    measured_calls = 0;
    list = CreateWindowExA(0, "LISTBOX", "", 0x50b10151, 10, 10, 200, 100, parent, (HMENU)100, instance, 0);
    addf("list.window=calls:%d,offered:%d,height:%d,hscroll:%d", measured_calls, measured,
         (int)SendMessageA(list, LB_GETITEMHEIGHT, 0, 0), (GetWindowLongA(list, GWL_STYLE) & WS_HSCROLL) != 0);
    SendMessageA(list, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), 0);
    addf(",after_font:%d", (int)SendMessageA(list, LB_GETITEMHEIGHT, 0, 0));
    flush();
    DestroyWindow(parent);
}

/* ---- DIBs with the headers of version 4 and 5 ---- */

static const RGBQUAD table4[4] = {{0, 0, 255, 0}, {0, 255, 0, 0}, {255, 0, 0, 0}, {255, 255, 255, 0}};
static unsigned char packed[124 + 256 * 4];
static void make_header(unsigned size, unsigned colors)
{
    BITMAPINFOHEADER *h = (BITMAPINFOHEADER *)packed;
    memset(packed, 0, sizeof packed);
    h->biSize = size;
    h->biWidth = 4;
    h->biHeight = 1;
    h->biPlanes = 1;
    h->biBitCount = 8;
    h->biCompression = BI_RGB;
    h->biClrUsed = colors;
    if (size >= 108)
    {
        /* bV4CSType / bV5CSType: LCS_sRGB, as Kodak Imaging gives it. */
        DWORD cs = 0x73524742;
        memcpy(packed + 56, &cs, 4);
        /* What lies at 40 in a short header would be the first colours. */
        memset(packed + 40, 0x80, 16);
    }
    memcpy(packed + size, table4, sizeof table4);
}
static HDC target_dc;
static unsigned char *target_bits;
static HBITMAP target, previous;
static void target_make(void)
{
    BITMAPINFO info;
    memset(&info, 0, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = 4;
    info.bmiHeader.biHeight = 1;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 24;
    target_dc = CreateCompatibleDC(0);
    target = CreateDIBSection(target_dc, &info, DIB_RGB_COLORS, (void **)&target_bits, 0, 0);
    previous = SelectObject(target_dc, target);
}
static void target_report(const char *name, int answer)
{
    int i;
    GdiFlush();
    addf("dib.%s=%d", name, answer);
    for (i = 0; i < 4; ++i)
        addf(",%02x%02x%02x", target_bits[i * 3 + 2], target_bits[i * 3 + 1], target_bits[i * 3]);
    flush();
    memset(target_bits, 0x11, 12);
}
static void dibs(void)
{
    static const unsigned char pixels[4] = {0, 1, 2, 3};
    static const unsigned sizes[2] = {108, 124};
    int s;
    target_make();
    memset(target_bits, 0x11, 12);
    for (s = 0; s < 2; ++s)
    {
        char name[64];
        BITMAPINFO *bi = (BITMAPINFO *)packed;
        HBITMAP section;
        unsigned char *bits;
        RGBQUAD got[4];
        HDC dc;
        int n, i;
        make_header(sizes[s], 4);
        wsprintfA(name, "stretch%u", sizes[s]);
        target_report(name, StretchDIBits(target_dc, 0, 0, 4, 1, 0, 0, 4, 1, pixels, bi, DIB_RGB_COLORS, SRCCOPY));
        wsprintfA(name, "todevice%u", sizes[s]);
        target_report(name, SetDIBitsToDevice(target_dc, 0, 0, 4, 1, 0, 0, 0, 1, pixels, bi, DIB_RGB_COLORS));
        SelectObject(target_dc, previous);
        wsprintfA(name, "setbits%u", sizes[s]);
        n = SetDIBits(target_dc, target, 0, 1, pixels, bi, DIB_RGB_COLORS);
        SelectObject(target_dc, target);
        target_report(name, n);
        make_header(sizes[s], 4);
        bits = 0;
        section = CreateDIBSection(0, bi, DIB_RGB_COLORS, (void **)&bits, 0, 0);
        dc = CreateCompatibleDC(0);
        SelectObject(dc, section);
        memset(got, 0x22, sizeof got);
        n = GetDIBColorTable(dc, 0, 4, got);
        addf("dib.section%u=%d,%d", sizes[s], section != 0, n);
        for (i = 0; i < 4; ++i)
            addf(",%02x%02x%02x", got[i].rgbRed, got[i].rgbGreen, got[i].rgbBlue);
        flush();
        DeleteDC(dc);
        /* GetDIBits of the 8-bit section into a header of this size: where
           the table lands (each byte AAh before). */
        memset(packed, 0xaa, sizeof packed);
        {
            BITMAPINFOHEADER *h = (BITMAPINFOHEADER *)packed;
            unsigned char back[4];
            h->biSize = sizes[s];
            h->biWidth = 4;
            h->biHeight = 1;
            h->biPlanes = 1;
            h->biBitCount = 8;
            h->biCompression = BI_RGB;
            h->biSizeImage = 0;
            h->biXPelsPerMeter = h->biYPelsPerMeter = 0;
            h->biClrUsed = h->biClrImportant = 0;
            memset(back, 0x33, sizeof back);
            n = GetDIBits(target_dc, section, 0, 1, back, (BITMAPINFO *)packed, DIB_RGB_COLORS);
            /* The section's own bits were never written: Windows 98 hands
               out its memory as it was, so they are not compared. */
            addf("dib.getbits%u=%d,at40:%02x%02x%02x%02x,at%u:%02x%02x%02x%02x", sizes[s], n,
                 packed[40], packed[41], packed[42], packed[43], sizes[s], packed[sizes[s]], packed[sizes[s] + 1],
                 packed[sizes[s] + 2], packed[sizes[s] + 3]);
            flush();
        }
        DeleteObject(section);
    }
    SelectObject(target_dc, previous);
    DeleteObject(target);
    DeleteDC(target_dc);
}

/* ---- fonts of WIN.INI's [FontSubstitutes] ---- */

static int font_calls;
static char font_face[LF_FACESIZE + 1], font_full[LF_FULLFACESIZE + 1];
static DWORD font_type;
static int CALLBACK font_proc(const LOGFONTA *lf, const TEXTMETRICA *tm, DWORD type, LPARAM full)
{
    (void)tm;
    if (!font_calls++)
    {
        lstrcpynA(font_face, lf->lfFaceName, sizeof font_face);
        font_full[0] = 0;
        /* A raster face has no full name: Windows 98 leaves what was in its
           buffer there. */
        if (full && (type & TRUETYPE_FONTTYPE))
            lstrcpynA(font_full, (const char *)((const ENUMLOGFONTA *)lf)->elfFullName, sizeof font_full);
        font_type = type;
    }
    return 1;
}
static void fonts(void)
{
    static const char *const names[] = {"MS Shell Dlg", "Helv", "Tms Rmn", "Helvetica", "Times", "MS Sans Serif"};
    HDC dc = GetDC(0);
    unsigned i;
    for (i = 0; i < sizeof names / sizeof *names; ++i)
    {
        LOGFONTA lf;
        HFONT font, old;
        char face[64];
        font_calls = 0;
        font_face[0] = font_full[0] = 0;
        font_type = 0;
        EnumFontFamiliesA(dc, names[i], (FONTENUMPROCA)font_proc, 1);
        addf("font.%s=families:%d,%s,%s,%lu", names[i], font_calls, font_face, font_full, font_type);
        font_calls = 0;
        font_face[0] = 0;
        EnumFontsA(dc, names[i], (FONTENUMPROCA)font_proc, 0);
        addf(";fonts:%d,%s", font_calls, font_face);
        memset(&lf, 0, sizeof lf);
        lstrcpynA(lf.lfFaceName, names[i], LF_FACESIZE);
        lf.lfCharSet = DEFAULT_CHARSET;
        font_calls = 0;
        font_face[0] = 0;
        EnumFontFamiliesExA(dc, &lf, (FONTENUMPROCA)font_proc, 1, 0);
        addf(";ex:%d,%s,%s", font_calls, font_face, font_full);
        lf.lfHeight = -11;
        lf.lfCharSet = ANSI_CHARSET;
        font = CreateFontIndirectA(&lf);
        old = SelectObject(dc, font);
        face[0] = 0;
        GetTextFaceA(dc, sizeof face, face);
        SelectObject(dc, old);
        DeleteObject(font);
        addf(";face:%s", face);
        flush();
    }
    ReleaseDC(0, dc);
}

/* ---- the wallpaper ---- */

static void wall_state(const char *name)
{
    HKEY key;
    char value[260], profile[260], file[260];
    DWORD type = 0, size = sizeof value;
    LONG answer = -1;
    value[0] = 0;
    if (!RegOpenKeyA(HKEY_CURRENT_USER, "Control Panel\\Desktop", &key))
    {
        answer = RegQueryValueExA(key, "Wallpaper", 0, &type, (BYTE *)value, &size);
        RegCloseKey(key);
    }
    GetProfileStringA("Desktop", "Wallpaper", "<none>", profile, sizeof profile);
    GetPrivateProfileStringA("Desktop", "Wallpaper", "<none>", file, sizeof file, "C:\\WINDOWS\\WIN.INI");
    if (name)
    {
        addf("wall.%s=reg:%ld,%lu,%lu,%s;profile:%s;file:%s", name, answer, type, answer ? 0 : size, value, profile,
             file);
        flush();
    }
}
static void wall_set(const char *registry, int delete_value, const char *ini)
{
    HKEY key;
    if (!RegOpenKeyA(HKEY_CURRENT_USER, "Control Panel\\Desktop", &key))
    {
        if (delete_value)
            RegDeleteValueA(key, "Wallpaper");
        else
            RegSetValueExA(key, "Wallpaper", 0, REG_SZ, (const BYTE *)registry, lstrlenA(registry));
        RegCloseKey(key);
    }
    WritePrivateProfileStringA("Desktop", "Wallpaper", ini, "C:\\WINDOWS\\WIN.INI");
}
static void walls(void)
{
    HKEY key;
    char saved[260], ini[260];
    DWORD size = sizeof saved;
    saved[0] = 0;
    if (!RegOpenKeyA(HKEY_CURRENT_USER, "Control Panel\\Desktop", &key))
    {
        RegQueryValueExA(key, "Wallpaper", 0, 0, (BYTE *)saved, &size);
        RegCloseKey(key);
    }
    GetPrivateProfileStringA("Desktop", "Wallpaper", "(None)", ini, sizeof ini, "C:\\WINDOWS\\WIN.INI");
    /* RUNONCE.EXE: HKCU (HKU\\.Default) "Wallpaper" with lstrlen bytes of
       the empty string of HKLM\\...\\Setup "WallPaper"; WIN.INI still
       names setup's picture. The registry keeps a value of one byte, and the
       profile functions read WIN.INI, not the registry. */
    wall_set("", 0, "C:\\WINDOWS\\1STBOOT.BMP");
    wall_state("empty_set");
    SystemParametersInfoA(SPI_SETDESKWALLPAPER, 0, (void *)-1, 0);
    wall_state("empty_reload");
    wall_set("C:\\WINDOWS\\1STBOOT.BMP", 0, "(None)");
    SystemParametersInfoA(SPI_SETDESKWALLPAPER, 0, (void *)-1, 0);
    wall_state("reg_reload");
    wall_set(0, 1, "C:\\WINDOWS\\1STBOOT.BMP");
    SystemParametersInfoA(SPI_SETDESKWALLPAPER, 0, (void *)-1, 0);
    wall_state("missing_reload");
    wall_set(saved, 0, ini);
    SystemParametersInfoA(SPI_SETDESKWALLPAPER, 0, (void *)-1, 0);
}

/* ---- a named mapping of a file that grew ---- */

static void maps(void)
{
    HANDLE file = CreateFileA("C:\\MEAS\\WALKMAP.DAT", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0,
                              CREATE_ALWAYS, 0, 0);
    HANDLE first, second;
    void *a, *b, *c;
    DWORD error, size;
    first = CreateFileMappingA(file, 0, PAGE_READWRITE, 0, 0x3000, "walk98 grown map");
    error = GetLastError();
    size = GetFileSize(file, 0);
    a = MapViewOfFile(first, FILE_MAP_ALL_ACCESS, 0, 0, 0x3000);
    addf("map.first=%d,%lu,size:%lx,view:%d", first != 0, first ? 0 : error, size, a != 0);
    flush();
    SetFilePointer(file, 0x13000, 0, FILE_BEGIN);
    SetEndOfFile(file);
    SetLastError(0);
    second = CreateFileMappingA(file, 0, PAGE_READWRITE, 0, 0x13000, "walk98 grown map");
    error = GetLastError();
    SetLastError(0);
    b = second ? MapViewOfFile(second, FILE_MAP_ALL_ACCESS, 0, 0, 0x3000) : 0;
    addf("map.second=%d,%lu,small:%d,%lu,same:%d", second != 0, error, b != 0, b ? 0 : GetLastError(), a && a == b);
    SetLastError(0);
    c = second ? MapViewOfFile(second, FILE_MAP_ALL_ACCESS, 0, 0, 0x13000) : 0;
    addf(",large:%d,%lu", c != 0, c ? 0 : GetLastError());
    flush();
    if (c) UnmapViewOfFile(c);
    if (b) UnmapViewOfFile(b);
    if (a) UnmapViewOfFile(a);
    /* Every view and handle of the small object gone: the name again. */
    CloseHandle(second);
    CloseHandle(first);
    SetLastError(0);
    second = CreateFileMappingA(file, 0, PAGE_READWRITE, 0, 0x13000, "walk98 grown map");
    error = GetLastError();
    c = second ? MapViewOfFile(second, FILE_MAP_ALL_ACCESS, 0, 0, 0x13000) : 0;
    addf("map.again=%d,%lu,large:%d", second != 0, error, c != 0);
    flush();
    if (c) UnmapViewOfFile(c);
    CloseHandle(second);
    {
        /* Outlook Express's stores: a view under the name, gone, the file
           grown and the name mapped again with the new size, while other
           processes run (Explorer in a session). */
        char path[MAX_PATH + 16];
        STARTUPINFOA info;
        PROCESS_INFORMATION process;
        HANDLE event = CreateEventA(0, TRUE, FALSE, "walk98 bystander"), ready = CreateEventA(0, TRUE, FALSE, "walk98 ready");
        int started;
        GetModuleFileNameA(0, path, MAX_PATH);
        lstrcatA(path, " -wait");
        memset(&info, 0, sizeof info);
        info.cb = sizeof info;
        started = CreateProcessA(0, path, 0, 0, FALSE, 0, 0, 0, &info, &process);
        if (started)
            WaitForSingleObject(ready, 20000);
        SetFilePointer(file, 0x3000, 0, FILE_BEGIN);
        SetEndOfFile(file);
        first = CreateFileMappingA(file, 0, PAGE_READWRITE, 0, 0x3000, "walk98 regrown map");
        a = first ? MapViewOfFile(first, FILE_MAP_ALL_ACCESS, 0, 0, 0x3000) : 0;
        if (a) UnmapViewOfFile(a);
        CloseHandle(first);
        SetFilePointer(file, 0x13000, 0, FILE_BEGIN);
        SetEndOfFile(file);
        second = CreateFileMappingA(file, 0, PAGE_READWRITE, 0, 0x13000, "walk98 regrown map");
        b = second ? MapViewOfFile(second, FILE_MAP_ALL_ACCESS, 0, 0, 0x13000) : 0;
        addf("map.regrow=%d,%d,%d,large:%d", started != 0, first != 0, a != 0, b != 0);
        flush();
        if (b) UnmapViewOfFile(b);
        CloseHandle(second);
        SetEvent(event);
        if (started)
        {
            WaitForSingleObject(process.hProcess, 20000);
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
        CloseHandle(event);
        CloseHandle(ready);
    }
    CloseHandle(file);
    DeleteFileA("C:\\MEAS\\WALKMAP.DAT");
    {
        static char name[160];
        static HANDLE handles[150];
        static void *views[150];
        HANDLE again;
        DWORD *p, *q;
        int i, made = 0, mapped = 0;
        lstrcpyA(name, "C:\\WINDOWS\\Application Data\\Identities\\{00000000-0000-0000-0000-000000000000}\\Microsoft\\");
        lstrcatA(name, "Outlook Express\\Folders.dbx_DirectDBFileMap");
        first = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 0x1000, name);
        p = first ? MapViewOfFile(first, FILE_MAP_ALL_ACCESS, 0, 0, 0) : 0;
        if (p) *p = 0x12345678;
        again = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, name);
        q = again ? MapViewOfFile(again, FILE_MAP_ALL_ACCESS, 0, 0, 0) : 0;
        addf("map.long=%d,%d,open:%d,same:%d,word:%lx", lstrlenA(name), p != 0, again != 0, p && p == q,
             q ? *q : 0);
        flush();
        if (q) UnmapViewOfFile(q);
        if (p) UnmapViewOfFile(p);
        if (again) CloseHandle(again);
        CloseHandle(first);
        for (i = 0; i < 150; ++i)
        {
            wsprintfA(name, "walk98 many %03d", i);
            handles[i] = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 0x1000, name);
            views[i] = handles[i] ? MapViewOfFile(handles[i], FILE_MAP_ALL_ACCESS, 0, 0, 0) : 0;
            made += handles[i] != 0;
            mapped += views[i] != 0;
        }
        addf("map.many=%d,%d", made, mapped);
        flush();
        for (i = 0; i < 150; ++i)
        {
            if (views[i]) UnmapViewOfFile(views[i]);
            if (handles[i]) CloseHandle(handles[i]);
        }
    }
}

void WINAPI mainCRTStartup(void)
{
    const char *command = GetCommandLineA(), *p;
    instance = GetModuleHandleA(0);
    for (p = command; *p; ++p)
        if (p[0] == ' ' && p[1] == '-' && p[2] == 'w' && p[3] == 'a')
        {
            HANDLE event = OpenEventA(SYNCHRONIZE, FALSE, "walk98 bystander");
            HANDLE ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, "walk98 ready");
            if (ready)
                SetEvent(ready);
            if (event)
                WaitForSingleObject(event, 30000);
            ExitProcess(0);
        }
    CreateDirectoryA("C:\\MEAS", 0);
    out = CreateFileA("C:\\MEAS\\WALK.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    put("walk.start\r\n");
    lists();
    dibs();
    fonts();
    maps();
    walls();
    put("MEASURE_DONE\r\n");
    CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
