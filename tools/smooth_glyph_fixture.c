/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The grey pixels of smoothed text, pixel by pixel
   (tools/test_smooth_glyph_host.py).

   SMGLYPH.EXE switches "Smooth edges of screen fonts" on for the session
   (SPI_SETFONTSMOOTHING without storing it), at 16 bits per pixel, draws
   "Agw Smooth" black on white on the screen in Arial, Times New Roman and
   Courier New at heights of 8, 9 and 18 pixels and writes each row of it,
   a digit a pixel: how dark it is in sixteenths (0 white, f black). Then the
   glyphs of the text at 8 pixels as GetGlyphOutline gives them in grey
   levels (GGO_GRAY4_BITMAP, 0 to 16, g for 16) and in two colours
   (GGO_BITMAP), with their box. It switches smoothing off again. Lines, to
   C:\SMGLYPH\OUT.TXT and to COM1:

     text FACE HEIGHT ROW: DIGITS
     glyph FACE HEIGHT C KIND WxH at X,Y advance A: ROW|ROW|...

   The same program measures the real Windows under QEMU. */
#include <windows.h>
#include <stdarg.h>

#ifndef SPI_SETFONTSMOOTHING
#define SPI_SETFONTSMOOTHING 75
#endif
#ifndef GGO_GRAY4_BITMAP
#define GGO_GRAY4_BITMAP 5
#endif

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    static char text[4096];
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

static const char *const faces[3] = {"Arial", "Times New Roman", "Courier New"};
static const int heights[] = {8, 9, 18};
static const char sample[] = "Agw Smooth";
enum { Width = 160, Height = 30 };
static HWND canvas;

static HFONT font_of(const char *face, int height)
{
    LOGFONTA lf;
    memset(&lf, 0, sizeof lf);
    lf.lfHeight = -height;
    lstrcpyA(lf.lfFaceName, face);
    return CreateFontIndirectA(&lf);
}

static void text_rows(const char *face, int height)
{
    BITMAPINFOHEADER info;
    HDC dc = GetDC(canvas), copy = CreateCompatibleDC(dc);
    RECT all = {0, 0, Width, Height};
    HFONT font = font_of(face, height);
    HGDIOBJ old;
    void *bits = 0;
    HBITMAP bitmap;
    int x, y;
    FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    old = SelectObject(dc, font);
    SetTextColor(dc, RGB(0, 0, 0));
    SetBkMode(dc, TRANSPARENT);
    TextOutA(dc, 2, 2, sample, lstrlenA(sample));
    SelectObject(dc, old);
    DeleteObject(font);
    GdiFlush();
    memset(&info, 0, sizeof info);
    info.biSize = sizeof info, info.biWidth = Width, info.biHeight = -Height, info.biPlanes = 1, info.biBitCount = 32;
    bitmap = CreateDIBSection(dc, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, 0, 0);
    if (bitmap && bits)
    {
        HGDIOBJ kept = SelectObject(copy, bitmap);
        const DWORD *p = bits;
        int top = Height, bottom = -1, right = 0;
        BitBlt(copy, 0, 0, Width, Height, dc, 0, 0, SRCCOPY);
        GdiFlush();
        for (y = 0; y < Height; ++y)
            for (x = 0; x < Width; ++x)
                if ((p[y * Width + x] & 0xffffff) != 0xffffff)
                {
                    if (y < top)
                        top = y;
                    bottom = y;
                    if (x > right)
                        right = x;
                }
        for (y = top; y <= bottom; ++y)
        {
            char row[Width + 1];
            for (x = 0; x <= right && x < Width; ++x)
            {
                const int v = 255 - (int)(p[y * Width + x] & 0xff);
                row[x] = "0123456789abcdef"[v >= 255 ? 15 : v / 16];
            }
            row[x] = 0;
            say("text %s %d %02d: %s", face, height, y, row);
        }
        SelectObject(copy, kept);
    }
    if (bitmap)
        DeleteObject(bitmap);
    DeleteDC(copy);
    ReleaseDC(canvas, dc);
}

static void glyphs(const char *face, int height)
{
    static BYTE buffer[8192];
    static char line[4096];
    static const MAT2 identity = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    HDC dc = GetDC(canvas);
    HFONT font = font_of(face, height);
    HGDIOBJ old = SelectObject(dc, font);
    int i, kind;
    for (i = 0; sample[i]; ++i)
        for (kind = 0; kind < 2; ++kind)
        {
            GLYPHMETRICS m;
            const UINT format = kind ? GGO_BITMAP : GGO_GRAY4_BITMAP;
            DWORD size;
            int x, y, pitch;
            if (sample[i] == ' ')
                continue;
            memset(&m, 0, sizeof m);
            size = GetGlyphOutlineA(dc, (unsigned char)sample[i], format, &m, sizeof buffer, buffer, &identity);
            line[0] = 0;
            if (size != GDI_ERROR)
            {
                pitch = kind ? ((m.gmBlackBoxX + 31) / 32) * 4 : ((m.gmBlackBoxX + 3) & ~3);
                for (y = 0; y < (int)m.gmBlackBoxY; ++y)
                {
                    char *at = line + lstrlenA(line);
                    if (y)
                        *at++ = '|';
                    for (x = 0; x < (int)m.gmBlackBoxX; ++x)
                    {
                        int v = kind ? (buffer[y * pitch + x / 8] >> (7 - x % 8)) & 1 : buffer[y * pitch + x];
                        *at++ = kind ? (char)('0' + v) : "0123456789abcdefg"[v > 16 ? 16 : v];
                    }
                    *at = 0;
                }
            }
            say("glyph %s %d %c %s %dx%d at %d,%d advance %d: %s", face, height, sample[i], kind ? "mono" : "gray4",
                m.gmBlackBoxX, m.gmBlackBoxY, m.gmptGlyphOrigin.x, m.gmptGlyphOrigin.y, m.gmCellIncX, line);
        }
    SelectObject(dc, old);
    DeleteObject(font);
    ReleaseDC(canvas, dc);
}

void mainCRTStartup(void)
{
    WNDCLASSA k;
    DEVMODEA mode;
    int f, h, before = 0;
    CreateDirectoryA("C:\\SMGLYPH", 0);
    out = CreateFileA("C:\\SMGLYPH\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&mode, 0, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 800, mode.dmPelsHeight = 600, mode.dmBitsPerPel = 16;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    ChangeDisplaySettingsA(&mode, 0);
    memset(&k, 0, sizeof k);
    k.lpfnWndProc = DefWindowProcA;
    k.hInstance = GetModuleHandleA(0);
    k.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    k.lpszClassName = "SmoothGlyph";
    RegisterClassA(&k);
    canvas = CreateWindowExA(WS_EX_TOPMOST, "SmoothGlyph", "", WS_POPUP | WS_VISIBLE, 20, 20, Width, Height, 0, 0,
                             k.hInstance, 0);
    SystemParametersInfoA(74 /* SPI_GETFONTSMOOTHING */, 0, &before, 0);
    SystemParametersInfoA(SPI_SETFONTSMOOTHING, TRUE, 0, 0);
    rest(1500);
    {
        HDC dc = GetDC(0);
        int now = 0;
        SystemParametersInfoA(74, 0, &now, 0);
        say("state depth=%d smoothing=%d before=%d", GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES), now,
            before);
        ReleaseDC(0, dc);
    }
    for (f = 0; f < 3; ++f)
        for (h = 0; h < (int)(sizeof heights / sizeof heights[0]); ++h)
            text_rows(faces[f], heights[h]);
    for (f = 0; f < 2; ++f)
        glyphs(faces[f], 8);
    SystemParametersInfoA(SPI_SETFONTSMOOTHING, before ? TRUE : FALSE, 0, 0);
    DestroyWindow(canvas);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
