/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How a display of 16 bits per pixel fills with a solid brush
   (tools/test_brush_dither_host.py).

   DITHER.EXE puts the display at 800 by 600 pixels and 16 bits per pixel and
   fills with solid brushes of colours that display can and cannot show, on
   the screen (a window), into a bitmap compatible with the screen and into
   DIB sections of 16 bits, 5-5-5 and 5-6-5, and reads the pixels back as
   they are stored. Lines, to C:\DITHER\OUT.TXT and to COM1:

     mode WxHxBITS masks=RED,GREEN,BLUE      the screen's layout of a pixel
     fill SURFACE RRGGBB P0 ... P15         the 4 by 4 pixels at the top left
                                            corner of a filled square, row by
                                            row, as stored (hex); "same" when
                                            the 8 by 8 square repeats them
     origin SURFACE X,Y BX,BY RRGGBB P0 ... P15
                                            the same with the window's client
                                            area at X,Y of the screen and the
                                            brush origin BX,BY
     pen SURFACE RRGGBB P                   a pixel of a line in that colour
     setpixel RRGGBB P ANSWER               SetPixel's pixel and its answer
     nearest RRGGBB ANSWER                  GetNearestColor
     getpixel RRGGBB ANSWER ...             GetPixel of the 4 by 4 pixels of a
                                            filled square
     syscolor N RRGGBB P0 ... P15           FillRect with GetSysColorBrush(N)

   SURFACE is screen, bitmap, dib555 or dib565. The same program measures
   the real Windows under QEMU. */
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
    char text[600];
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

typedef struct
{
    BITMAPINFOHEADER h;
    DWORD masks[3];
} Info16;
static DWORD masks[3];
static HWND window;

/* A DIB section of 16 bits, 5-5-5 or 5-6-5, 8 by 8. */
static HBITMAP section(int six, WORD **bits)
{
    Info16 info;
    memset(&info, 0, sizeof info);
    info.h.biSize = sizeof info.h, info.h.biWidth = 8, info.h.biHeight = -8, info.h.biPlanes = 1;
    info.h.biBitCount = 16;
    if (six)
    {
        info.h.biCompression = BI_BITFIELDS;
        info.masks[0] = 0xf800, info.masks[1] = 0x07e0, info.masks[2] = 0x001f;
    }
    return CreateDIBSection(0, (BITMAPINFO *)&info, DIB_RGB_COLORS, (void **)bits, 0, 0);
}

/* The 8 by 8 pixels at x,y of a DC of the screen's format, as stored. */
static void read_screen(HDC dc, int x, int y, WORD *pixels)
{
    Info16 info;
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, 8, 8);
    HGDIOBJ old = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, 8, 8, dc, x, y, SRCCOPY);
    SelectObject(memory, old);
    memset(&info, 0, sizeof info);
    info.h.biSize = sizeof info.h, info.h.biWidth = 8, info.h.biHeight = -8, info.h.biPlanes = 1;
    info.h.biBitCount = 16, info.h.biCompression = BI_BITFIELDS;
    info.masks[0] = masks[0], info.masks[1] = masks[1], info.masks[2] = masks[2];
    GetDIBits(memory, bitmap, 0, 8, pixels, (BITMAPINFO *)&info, DIB_RGB_COLORS);
    DeleteObject(bitmap);
    DeleteDC(memory);
}

static void pattern_text(const WORD *p, char *text)
{
    int i, same = 1;
    for (i = 0; i < 64; ++i)
        if (p[i] != p[(i / 8 % 4) * 8 + i % 4])
            same = 0;
    text[0] = 0;
    for (i = 0; i < 16; ++i)
        wsprintfA(text + lstrlenA(text), " %04x", p[i / 4 * 8 + i % 4]);
    lstrcatA(text, same ? " same" : " differs");
    if (!same)
        for (i = 0; i < 64; ++i)
            wsprintfA(text + lstrlenA(text), "%s%04x", i % 8 ? "," : " ", p[i]);
}

static void fill(HDC dc, COLORREF colour)
{
    RECT r = {0, 0, 8, 8};
    HBRUSH brush = CreateSolidBrush(colour);
    FillRect(dc, &r, brush);
    DeleteObject(brush);
}

/* Fill and read back on each surface. */
static void measure(const char *surface, COLORREF colour)
{
    WORD pixels[64];
    char text[600];
    HDC screen = GetDC(window);
    if (!lstrcmpA(surface, "screen"))
    {
        fill(screen, colour);
        read_screen(screen, 0, 0, pixels);
    }
    else if (!lstrcmpA(surface, "bitmap"))
    {
        HDC memory = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, 8, 8);
        HGDIOBJ old = SelectObject(memory, bitmap);
        fill(memory, colour);
        read_screen(memory, 0, 0, pixels);
        SelectObject(memory, old);
        DeleteObject(bitmap);
        DeleteDC(memory);
    }
    else
    {
        WORD *bits = 0;
        HDC memory = CreateCompatibleDC(screen);
        HBITMAP bitmap = section(!lstrcmpA(surface, "dib565"), &bits);
        HGDIOBJ old = SelectObject(memory, bitmap);
        fill(memory, colour);
        GdiFlush();
        memcpy(pixels, bits, sizeof pixels);
        SelectObject(memory, old);
        DeleteObject(bitmap);
        DeleteDC(memory);
    }
    ReleaseDC(window, screen);
    pattern_text(pixels, text);
    say("fill %s %06x%s", surface, (unsigned)colour, text);
}

static void origin(int x, int y, int bx, int by, COLORREF colour)
{
    WORD pixels[64];
    char text[600];
    HDC dc;
    RECT w, c;
    POINT o = {0, 0};
    /* The client area's top left corner at x,y of the screen. */
    GetWindowRect(window, &w);
    ClientToScreen(window, &o);
    SetWindowPos(window, 0, x - (o.x - w.left), y - (o.y - w.top), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    rest(200);
    dc = GetDC(window);
    SetBrushOrgEx(dc, bx, by, 0);
    fill(dc, colour);
    read_screen(dc, 0, 0, pixels);
    ReleaseDC(window, dc);
    GetClientRect(window, &c);
    o.x = o.y = 0;
    ClientToScreen(window, &o);
    pattern_text(pixels, text);
    say("origin screen %d,%d %d,%d %06x%s", o.x, o.y, bx, by, (unsigned)colour, text);
}

static void pen(const char *surface, COLORREF colour)
{
    WORD pixels[64];
    HDC dc = GetDC(window);
    HPEN p = CreatePen(PS_SOLID, 1, colour);
    HGDIOBJ old = SelectObject(dc, p);
    (void)surface;
    MoveToEx(dc, 0, 1, 0);
    LineTo(dc, 8, 1);
    SelectObject(dc, old);
    DeleteObject(p);
    read_screen(dc, 0, 0, pixels);
    say("pen screen %06x %04x %04x", (unsigned)colour, pixels[8], pixels[9]);
    {
        WORD raw[64];
        COLORREF answer = SetPixel(dc, 3, 3, colour);
        read_screen(dc, 0, 0, raw);
        say("setpixel %06x %04x %06x", (unsigned)colour, raw[3 * 8 + 3], (unsigned)answer);
    }
    say("nearest %06x %06x", (unsigned)colour, (unsigned)GetNearestColor(dc, colour));
    {
        char text[300];
        int i;
        fill(dc, colour);
        text[0] = 0;
        for (i = 0; i < 16; ++i)
            wsprintfA(text + lstrlenA(text), " %06x", (unsigned)GetPixel(dc, i % 4, i / 4));
        say("getpixel %06x%s", (unsigned)colour, text);
    }
    ReleaseDC(window, dc);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    DEVMODEA mode;
    HDC dc;
    int v, i;
    static const COLORREF mixed[] = {
        RGB(128, 128, 128), RGB(192, 192, 192), RGB(255, 251, 240), RGB(160, 160, 164), RGB(212, 208, 200),
        RGB(128, 0, 0),     RGB(194, 181, 155), RGB(0, 128, 128),   RGB(64, 128, 128),  RGB(100, 150, 200),
        RGB(1, 2, 3),       RGB(250, 251, 252), RGB(4, 2, 4),       RGB(7, 3, 9),       RGB(253, 254, 247)};
    static const char *const surfaces[] = {"screen", "bitmap", "dib555", "dib565"};
    CreateDirectoryA("C:\\DITHER", 0);
    out = CreateFileA("C:\\DITHER\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&mode, 0, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 800, mode.dmPelsHeight = 600, mode.dmBitsPerPel = 16;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    ChangeDisplaySettingsA(&mode, 0);
    rest(2500);
    dc = GetDC(0);
    {
        /* The layout of a pixel of the screen: the masks GetDIBits answers
           for a bitmap compatible with it. */
        Info16 info;
        HBITMAP bitmap = CreateCompatibleBitmap(dc, 1, 1);
        memset(&info, 0, sizeof info);
        info.h.biSize = sizeof info.h;
        GetDIBits(dc, bitmap, 0, 1, 0, (BITMAPINFO *)&info, DIB_RGB_COLORS);
        if (info.h.biCompression == BI_BITFIELDS)
            GetDIBits(dc, bitmap, 0, 1, 0, (BITMAPINFO *)&info, DIB_RGB_COLORS);
        if (info.h.biCompression == BI_BITFIELDS)
            masks[0] = info.masks[0], masks[1] = info.masks[1], masks[2] = info.masks[2];
        else
            masks[0] = 0x7c00, masks[1] = 0x03e0, masks[2] = 0x001f;
        DeleteObject(bitmap);
    }
    say("mode %dx%dx%d masks=%04x,%04x,%04x", GetDeviceCaps(dc, HORZRES), GetDeviceCaps(dc, VERTRES),
        GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES), (unsigned)masks[0], (unsigned)masks[1],
        (unsigned)masks[2]);
    ReleaseDC(0, dc);

    memset(&c, 0, sizeof c);
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpfnWndProc = DefWindowProcA;
    c.lpszClassName = "DitherWindow";
    RegisterClassA(&c);
    window = CreateWindowExA(WS_EX_TOPMOST, "DitherWindow", "Dither", WS_POPUP | WS_VISIBLE, 96, 64, 64, 64, 0, 0,
                             c.hInstance, 0);
    SetCursorPos(799, 599);
    rest(1000);

    /* Every grey on the screen, each channel alike. */
    for (v = 0; v < 256; ++v)
        measure("screen", RGB(v, v, v));
    /* The channels alone, every fourth value. */
    for (v = 0; v < 256; v += 4)
    {
        measure("screen", RGB(v + 1, 0, 0));
        measure("screen", RGB(0, v + 2, 0));
        measure("screen", RGB(0, 0, v + 3));
    }
    for (i = 0; i < (int)(sizeof mixed / sizeof mixed[0]); ++i)
    {
        int s;
        for (s = 0; s < 4; ++s)
            measure(surfaces[s], mixed[i]);
    }
    for (v = 0; v < 256; v += 5)
    {
        int s;
        for (s = 1; s < 4; ++s)
            measure(surfaces[s], RGB(v, 255 - v, v / 2 + 7));
    }
    /* Where the pattern starts: the client area at other places of the
       screen, and other brush origins. */
    origin(97, 65, 0, 0, RGB(100, 150, 200));
    origin(98, 67, 0, 0, RGB(100, 150, 200));
    origin(101, 66, 0, 0, RGB(100, 150, 200));
    origin(96, 64, 1, 0, RGB(100, 150, 200));
    origin(96, 64, 0, 2, RGB(100, 150, 200));
    origin(96, 64, 3, 1, RGB(100, 150, 200));
    origin(96, 64, 0, 0, RGB(100, 150, 200));
    for (i = 0; i < (int)(sizeof mixed / sizeof mixed[0]); ++i)
        pen("screen", mixed[i]);
    /* The scheme's own brushes. */
    for (i = 0; i <= COLOR_GRADIENTINACTIVECAPTION; ++i)
    {
        WORD pixels[64];
        char text[600];
        RECT r = {0, 0, 8, 8};
        HDC d = GetDC(window);
        FillRect(d, &r, GetSysColorBrush(i));
        read_screen(d, 0, 0, pixels);
        ReleaseDC(window, d);
        pattern_text(pixels, text);
        say("syscolor %d %06x%s", i, (unsigned)GetSysColor(i), text);
    }
    DestroyWindow(window);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
