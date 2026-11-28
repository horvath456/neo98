/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GetDIBits from a true-colour bitmap into a DIB of 8, 4 and 1 bit
 * (tools/test_dib_depth_host.py). Paint saves a picture as a 256-colour,
 * 16-colour or monochrome bitmap this way: it asks GetDIBits for the
 * colour table with a null pixel buffer, then for the pixels. Windows makes
 * up the table of the depth (MSDN: black and white for 1 bit, the colours of
 * the VGA palette for 4, a general mix of 256 colours defined by GDI for 8)
 * and maps each pixel to an entry of it. The source is a 24-bit DIB section
 * and a bitmap compatible with the display, 256 pixels of colours chosen to
 * cover the cube and its corners. C:\DIBDEPTH.TXT (and COM1, when it opens)
 * gets name=value lines; tables and pixels as hexadecimal runs.
 */
#include <windows.h>

static void clear(void *p, int n) { volatile unsigned char *b = p; while (n--) *b++ = 0; }

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;

static void line(const char *text)
{
    DWORD n;
    WriteFile(out, text, lstrlenA(text), &n, 0);
    WriteFile(out, "\r\n", 2, &n, 0);
    if (com != INVALID_HANDLE_VALUE)
    {
        WriteFile(com, text, lstrlenA(text), &n, 0);
        WriteFile(com, "\r\n", 2, &n, 0);
    }
}
static void put(const char *name, DWORD value)
{
    char text[120];
    wsprintfA(text, "%s=%lx", name, value);
    line(text);
}
static void hex(const char *name, const unsigned char *bytes, int count)
{
    char text[200];
    int at, i;
    for (at = 0; at < count; at += 64)
    {
        int n = wsprintfA(text, "%s.%d=", name, at);
        for (i = at; i < count && i < at + 64; ++i)
            n += wsprintfA(text + n, "%02x", bytes[i]);
        line(text);
    }
}

struct Info { BITMAPINFOHEADER h; RGBQUAD colors[256]; };

static void colour(int i, unsigned char rgb[3])
{
    /* The corners and edges of the cube first, then a spread over it. */
    static const unsigned char fixed[][3] = {
        {0,0,0},{255,255,255},{255,0,0},{0,255,0},{0,0,255},{255,255,0},{0,255,255},{255,0,255},
        {128,0,0},{0,128,0},{0,0,128},{128,128,0},{0,128,128},{128,0,128},{128,128,128},{192,192,192},
        {192,220,192},{166,202,240},{255,251,240},{160,160,164},{64,64,64},{32,32,32},{224,224,224},{96,96,96}};
    if (i < (int)(sizeof fixed / sizeof fixed[0]))
    {
        rgb[0] = fixed[i][0]; rgb[1] = fixed[i][1]; rgb[2] = fixed[i][2];
        return;
    }
    rgb[0] = (unsigned char)(i * 37 + 11);
    rgb[1] = (unsigned char)(i * 91 + 13);
    rgb[2] = (unsigned char)(i * 53 + 101);
}

static void convert(const char *prefix, HDC dc, HBITMAP source, int depth)
{
    struct Info info;
    static unsigned char bits[16 * 16 * 4];
    char name[64];
    int got, table;
    clear(&info, sizeof info);
    clear(bits, sizeof bits);
    info.h.biSize = sizeof info.h;
    info.h.biWidth = 16;
    info.h.biHeight = 16;
    info.h.biPlanes = 1;
    info.h.biBitCount = (WORD)depth;
    info.h.biCompression = BI_RGB;
    got = GetDIBits(dc, source, 0, 16, 0, (BITMAPINFO *)&info, DIB_RGB_COLORS);
    wsprintfA(name, "%s.%d.query", prefix, depth); put(name, got);
    wsprintfA(name, "%s.%d.size", prefix, depth); put(name, info.h.biSizeImage);
    wsprintfA(name, "%s.%d.used", prefix, depth); put(name, info.h.biClrUsed);
    table = depth == 8 ? 256 : depth == 4 ? 16 : 2;
    wsprintfA(name, "%s.%d.table", prefix, depth);
    hex(name, (unsigned char *)info.colors, table * 4);
    got = GetDIBits(dc, source, 0, 16, bits, (BITMAPINFO *)&info, DIB_RGB_COLORS);
    wsprintfA(name, "%s.%d.lines", prefix, depth); put(name, got);
    wsprintfA(name, "%s.%d.error", prefix, depth); put(name, got ? 0 : GetLastError());
    wsprintfA(name, "%s.%d.after", prefix, depth);
    hex(name, (unsigned char *)info.colors, table * 4);
    wsprintfA(name, "%s.%d.bits", prefix, depth);
    hex(name, bits, (16 * depth + 31) / 32 * 4 * 16);
}

void mainCRTStartup(void)
{
    BITMAPINFOHEADER h;
    unsigned char *pixels = 0, rgb[3];
    HDC screen, dc, other;
    HBITMAP section, ddb, odd, previous;
    int i;
    out = CreateFileA("C:\\DIBDEPTH.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    screen = GetDC(0);
    put("display.bits", GetDeviceCaps(screen, BITSPIXEL) * GetDeviceCaps(screen, PLANES));
    put("display.palette", (GetDeviceCaps(screen, RASTERCAPS) & RC_PALETTE) != 0);
    clear(&h, sizeof h);
    h.biSize = sizeof h;
    h.biWidth = 16;
    h.biHeight = 16;
    h.biPlanes = 1;
    h.biBitCount = 24;
    section = CreateDIBSection(screen, (BITMAPINFO *)&h, DIB_RGB_COLORS, (void **)&pixels, 0, 0);
    put("section", section != 0);
    for (i = 0; i < 256 && pixels; ++i)
    {
        /* Row 0 of the DIB is the bottom line: pixel i is at x = i % 16,
           line 15 - i / 16 from the top, stored in row i / 16. */
        colour(i, rgb);
        pixels[(i / 16) * 48 + (i % 16) * 3 + 0] = rgb[2];
        pixels[(i / 16) * 48 + (i % 16) * 3 + 1] = rgb[1];
        pixels[(i / 16) * 48 + (i % 16) * 3 + 2] = rgb[0];
    }
    GdiFlush();
    dc = CreateCompatibleDC(screen);
    convert("section", dc, section, 8);
    convert("section", dc, section, 4);
    convert("section", dc, section, 1);

    /* The same picture in a bitmap of the display. */
    ddb = CreateCompatibleBitmap(screen, 16, 16);
    other = CreateCompatibleDC(screen);
    previous = (HBITMAP)SelectObject(other, ddb);
    for (i = 0; i < 256; ++i)
    {
        colour(i, rgb);
        SetPixel(other, i % 16, 15 - i / 16, RGB(rgb[0], rgb[1], rgb[2]));
    }
    SelectObject(other, previous);
    convert("ddb", dc, ddb, 8);
    convert("ddb", dc, ddb, 4);
    convert("ddb", dc, ddb, 1);

    /* DIB sections of 8 and 4 bits with tables of their own: GetDIBits into
       another depth goes by the colour of each pixel's entry. */
    {
        struct Info info;
        unsigned char *indexed = 0;
        HBITMAP eight, four;
        clear(&info, sizeof info);
        info.h.biSize = sizeof info.h;
        info.h.biWidth = 16;
        info.h.biHeight = 16;
        info.h.biPlanes = 1;
        info.h.biBitCount = 8;
        for (i = 0; i < 256; ++i)
        {
            colour(i, rgb);
            info.colors[i].rgbRed = rgb[0];
            info.colors[i].rgbGreen = rgb[1];
            info.colors[i].rgbBlue = rgb[2];
        }
        eight = CreateDIBSection(screen, (BITMAPINFO *)&info, DIB_RGB_COLORS, (void **)&indexed, 0, 0);
        for (i = 0; i < 256 && indexed; ++i)
            indexed[i] = (unsigned char)i;
        GdiFlush();
        convert("pal8", dc, eight, 4);
        convert("pal8", dc, eight, 1);
        info.h.biBitCount = 4;
        for (i = 0; i < 16; ++i)
        {
            colour(i * 15 + 7, rgb);
            info.colors[i].rgbRed = rgb[0];
            info.colors[i].rgbGreen = rgb[1];
            info.colors[i].rgbBlue = rgb[2];
        }
        four = CreateDIBSection(screen, (BITMAPINFO *)&info, DIB_RGB_COLORS, (void **)&indexed, 0, 0);
        for (i = 0; i < 128 && indexed; ++i)
            indexed[i] = (unsigned char)(((i * 2) & 15) << 4 | ((i * 2 + 1) & 15));
        GdiFlush();
        convert("pal4", dc, four, 8);
        convert("pal4", dc, four, 1);
    }

    /* Paint selects a 2x2 bitmap of 24 bits made by CreateBitmap into a
       memory DC before it asks GetDIBits. */
    odd = CreateBitmap(2, 2, 1, 24, 0);
    put("createbitmap24", odd != 0);
    put("select24", SelectObject(other, odd) != 0);
    put("done", 1);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, (DWORD *)&i, 0);
    CloseHandle(out);
    ExitProcess(0);
}
