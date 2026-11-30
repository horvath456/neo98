/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The colours of a 16-colour image list and of the GDI calls below it
 * (tools/test_image_list_colors_host.py, docs/DIB-DEPTHS.md).
 *
 * The source is a 24-bit DIB section of 352x16 pixels, one colour per
 * column: the sixteen VGA colours, each of them moved by 10h and 30h up and
 * down in one channel at a time, the greens 00h to FFh in steps of 10h, and
 * a grid of 0, 40h, 80h, C0h and FFh in each channel. Every way below turns
 * it into fewer colours, and a line NAME.N=... gives 32 pixels of row 0 from
 * pixel N on: six hexadecimal digits RRGGBB each, or one digit, the index
 * into the VGA table, for a DIB section of 4 bits.
 *
 *   il, il4, ilddb  ImageList_Add of the source into an image list of
 *                   ILC_COLOR, ILC_COLOR4, ILC_COLORDDB (22 images of 16x16),
 *                   read back with GetDIBits of its bitmap at 32 bits;
 *                   NAME.info= its bits per pixel, whether it is a DIB
 *                   section, and NAME.table= its colour table
 *   draw            ImageList_Draw of each image of il into a window
 *   drag, move      COMCTL32's drag image of each image of il at 50,50 of
 *                   a window (ImageList_BeginDrag, DragEnter), and after
 *                   ImageList_DragMove to 80,60, read from the window;
 *                   drag.info= the depth of the list COMCTL32 drags
 *   blt4, str4      BitBlt and StretchBlt into a 4-bit DIB section with the
 *                   VGA table
 *   set4            SetDIBits of the source's bits into that DIB section
 *   get4            GetDIBits of the source at 4 bits
 *   ddb             BitBlt into a bitmap compatible with the display
 *   pix4            SetPixelV of each colour into the 4-bit DIB section
 *   cells.T.W       every cell of five bits per channel (low bits 0 or 7)
 *                   into DIB sections of 4 and 8 bits with the VGA table,
 *                   sixteen odd colours (two pairs alike), Windows' halftone
 *                   palette and 256 odd colours, by BitBlt and SetDIBits:
 *                   a checksum; the indices in C:\ILCOLOR\CELLS.BIN
 *   fresh           GetPixel of three new bitmaps compatible with the display
 *   bgRRGGBB        the drag image of the VGA colours over a window of that
 *                   colour, and after ImageList_DragMove
 *
 * depth= is the display's BITSPIXEL. The way of the display (il, ilddb,
 * draw, drag, move, ddb, fresh, bg) is then measured again at every depth
 * ChangeDisplaySettings takes (8, 16, 24, 32 bits), the lines' names after
 * "dNN.". A depth Windows changes only with a restart (DISP_CHANGE_RESTART)
 * goes into the registry, Windows restarts, and the program, started again
 * by WIN.INI's run=, goes on from C:\ILCOLOR\PHASE.
 * C:\ILCOLOR\RESULT.TXT and COM1 get the lines, the last
 * "MEASURE_DONE" (not when C:\ILCOLOR\NODONE exists).
 */
#include <windows.h>
#include <commctrl.h>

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

#define WIDTH 352
#define HEIGHT 16
#define IMAGES (WIDTH / 16)

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static char prefix[8];
static void line(const char *text)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
    {
        WriteFile(out, text, lstrlenA(text), &n, 0);
        WriteFile(out, "\r\n", 2, &n, 0);
    }
    if (serial != INVALID_HANDLE_VALUE)
    {
        WriteFile(serial, text, lstrlenA(text), &n, 0);
        WriteFile(serial, "\r\n", 2, &n, 0);
    }
}
static void rgb_line(const char *name, const DWORD *pixels)
{
    char text[400];
    int at, i, n;
    for (at = 0; at < WIDTH; at += 32)
    {
        n = wsprintfA(text, "%s%s.%d=", prefix, name, at);
        for (i = at; i < at + 32 && i < WIDTH; ++i)
            n += wsprintfA(text + n, "%06lx ", pixels[i] & 0xffffff);
        text[n - 1] = 0;
        line(text);
    }
}
static void index_line(const char *name, const BYTE *bits)
{
    char text[400];
    int i, n = wsprintfA(text, "%s%s=", prefix, name);
    for (i = 0; i < WIDTH; ++i)
        n += wsprintfA(text + n, "%x", (bits[i / 2] >> (i & 1 ? 0 : 4)) & 15);
    line(text);
}

static const DWORD vga[16] = {0x000000, 0x800000, 0x008000, 0x808000, 0x000080, 0x800080, 0x008080, 0xc0c0c0,
                              0x808080, 0xff0000, 0x00ff00, 0xffff00, 0x0000ff, 0xff00ff, 0x00ffff, 0xffffff};
static DWORD colours[WIDTH];
static int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static void make_colours(void)
{
    static const int moves[] = {0x10, -0x10, 0x30, -0x30};
    static const int grid[] = {0, 0x40, 0x80, 0xc0, 0xff};
    int n = 0, i, c, m, r, g, b;
    for (i = 0; i < 16; ++i)
        colours[n++] = vga[i];
    for (i = 0; i < 16; ++i)
        for (c = 0; c < 3; ++c)
            for (m = 0; m < 4; ++m)
            {
                int ch[3] = {(int)(vga[i] >> 16) & 255, (int)(vga[i] >> 8) & 255, (int)vga[i] & 255};
                ch[c] = clamp(ch[c] + moves[m]);
                colours[n++] = (DWORD)ch[0] << 16 | (DWORD)ch[1] << 8 | (DWORD)ch[2];
            }
    for (g = 0; g < 256; g += 16)
        colours[n++] = (DWORD)g << 8;
    colours[n++] = 0x00ff00;
    for (r = 0; r < 5; ++r)
        for (g = 0; g < 5; ++g)
            for (b = 0; b < 5; ++b)
                colours[n++] = (DWORD)grid[r] << 16 | (DWORD)grid[g] << 8 | (DWORD)grid[b];
    while (n < WIDTH)
        colours[n++] = 0x808080;
}

struct Info { BITMAPINFOHEADER h; RGBQUAD table[256]; };
static HBITMAP source;
static BYTE *source_bits;
static struct Info source_info;
static HWND window;

static void make_source(void)
{
    int x, y;
    ZeroMemory(&source_info, sizeof source_info);
    source_info.h.biSize = sizeof source_info.h;
    source_info.h.biWidth = WIDTH;
    source_info.h.biHeight = HEIGHT;
    source_info.h.biPlanes = 1;
    source_info.h.biBitCount = 24;
    source = CreateDIBSection(0, (BITMAPINFO *)&source_info, DIB_RGB_COLORS, (void **)&source_bits, 0, 0);
    for (y = 0; y < HEIGHT; ++y)
        for (x = 0; x < WIDTH; ++x)
        {
            BYTE *p = source_bits + y * WIDTH * 3 + x * 3;
            p[0] = (BYTE)colours[x];
            p[1] = (BYTE)(colours[x] >> 8);
            p[2] = (BYTE)(colours[x] >> 16);
        }
}

/* Row 0 of a bitmap as RRGGBB, through GetDIBits at 32 bits. */
static void read_bitmap(HBITMAP bitmap, int width, int height, int left, int top, DWORD *row, int count)
{
    static struct Info info;
    HDC dc = GetDC(0);
    DWORD *all = (DWORD *)GlobalAlloc(GPTR, width * height * 4);
    int i;
    ZeroMemory(&info, sizeof info);
    info.h.biSize = sizeof info.h;
    info.h.biWidth = width;
    info.h.biHeight = height; /* bottom-up: row y is all[(height - 1 - y) * width] */
    info.h.biPlanes = 1;
    info.h.biBitCount = 32;
    GetDIBits(dc, bitmap, 0, height, all, (BITMAPINFO *)&info, DIB_RGB_COLORS);
    ReleaseDC(0, dc);
    for (i = 0; i < count; ++i)
        row[i] = all[(height - 1 - top) * width + left + i] & 0xffffff;
    GlobalFree(all);
}

static void image_list(const char *name, UINT flags)
{
    HIMAGELIST list = ImageList_Create(16, 16, flags, IMAGES, 0);
    IMAGEINFO info;
    DIBSECTION section;
    BITMAP bitmap;
    static DWORD row[WIDTH];
    char text[300];
    int i, added, dib;
    added = ImageList_Add(list, source, 0);
    ZeroMemory(&info, sizeof info);
    ImageList_GetImageInfo(list, 0, &info);
    ZeroMemory(&bitmap, sizeof bitmap);
    GetObjectA(info.hbmImage, sizeof bitmap, &bitmap);
    dib = GetObjectA(info.hbmImage, sizeof section, &section) == sizeof section;
    wsprintfA(text, "%s%s.info=added:%d,count:%d,bpp:%d,dib:%d,size:%dx%d", prefix, name, added,
              ImageList_GetImageCount(list), bitmap.bmBitsPixel, dib, bitmap.bmWidth, bitmap.bmHeight);
    line(text);
    if (dib && bitmap.bmBitsPixel <= 8)
    {
        static RGBQUAD table[256];
        HDC dc = CreateCompatibleDC(0);
        HGDIOBJ old = SelectObject(dc, info.hbmImage);
        int n = GetDIBColorTable(dc, 0, 256, table), at;
        SelectObject(dc, old);
        DeleteDC(dc);
        at = wsprintfA(text, "%s%s.table=%d:", prefix, name, n);
        for (i = 0; i < n && i < 16; ++i)
            at += wsprintfA(text + at, " %02x%02x%02x", table[i].rgbRed, table[i].rgbGreen, table[i].rgbBlue);
        line(text);
    }
    for (i = 0; i < IMAGES; ++i)
    {
        ImageList_GetImageInfo(list, i, &info);
        read_bitmap(info.hbmImage, bitmap.bmWidth, bitmap.bmHeight, info.rcImage.left, info.rcImage.top,
                    row + i * 16, 16);
    }
    rgb_line(name, row);
    if (!lstrcmpA(name, "il"))
    {
        /* ImageList_Draw into the window, and the drag image */
        static DWORD drawn[WIDTH], dragged[WIDTH], moved[WIDTH];
        HDC dc = GetDC(window);
        MSG msg;
        int x;
        for (i = 0; i < IMAGES; ++i)
        {
            ImageList_Draw(list, i, dc, 10, 10, ILD_NORMAL);
            for (x = 0; x < 16; ++x)
                drawn[i * 16 + x] = GetPixel(dc, 10 + x, 10);
        }
        ReleaseDC(window, dc);
        for (i = 0; i < IMAGES; ++i)
        {
            ImageList_BeginDrag(list, i, 0, 0);
            if (i == 0)
            {
                /* the list COMCTL32 drags: its bitmap's depth */
                HIMAGELIST drag = ImageList_GetDragImage(0, 0);
                IMAGEINFO drag_info;
                BITMAP drag_bitmap;
                ZeroMemory(&drag_info, sizeof drag_info);
                ZeroMemory(&drag_bitmap, sizeof drag_bitmap);
                ImageList_GetImageInfo(drag, 0, &drag_info);
                GetObjectA(drag_info.hbmImage, sizeof drag_bitmap, &drag_bitmap);
                wsprintfA(text, "%sdrag.info=bpp:%d,mask:%d", prefix, drag_bitmap.bmBitsPixel,
                          drag_info.hbmMask != 0);
                line(text);
            }
            ImageList_DragEnter(window, 50, 50);
            while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
                DispatchMessageA(&msg);
            dc = GetDC(window);
            for (x = 0; x < 16; ++x)
                dragged[i * 16 + x] = GetPixel(dc, 50 + x, 55);
            ReleaseDC(window, dc);
            ImageList_DragMove(80, 60);
            dc = GetDC(window);
            for (x = 0; x < 16; ++x)
                moved[i * 16 + x] = GetPixel(dc, 80 + x, 65);
            ReleaseDC(window, dc);
            ImageList_DragLeave(window);
            ImageList_EndDrag();
        }
        for (i = 0; i < WIDTH; ++i)
        {
            /* COLORREF is 00BBGGRR */
            drawn[i] = (drawn[i] & 0xff) << 16 | (drawn[i] & 0xff00) | (drawn[i] >> 16 & 0xff);
            dragged[i] = (dragged[i] & 0xff) << 16 | (dragged[i] & 0xff00) | (dragged[i] >> 16 & 0xff);
            moved[i] = (moved[i] & 0xff) << 16 | (moved[i] & 0xff00) | (moved[i] >> 16 & 0xff);
        }
        rgb_line("draw", drawn);
        rgb_line("drag", dragged);
        rgb_line("move", moved);
    }
    ImageList_Destroy(list);
}

static void four_bits(void)
{
    static struct Info info;
    BYTE *bits = 0;
    HBITMAP section;
    HDC from = CreateCompatibleDC(0), to = CreateCompatibleDC(0);
    HGDIOBJ old_from = SelectObject(from, source), old_to;
    int i, lines;
    ZeroMemory(&info, sizeof info);
    info.h.biSize = sizeof info.h;
    info.h.biWidth = WIDTH;
    info.h.biHeight = HEIGHT;
    info.h.biPlanes = 1;
    info.h.biBitCount = 4;
    for (i = 0; i < 16; ++i)
    {
        info.table[i].rgbRed = (BYTE)(vga[i] >> 16);
        info.table[i].rgbGreen = (BYTE)(vga[i] >> 8);
        info.table[i].rgbBlue = (BYTE)vga[i];
    }
    section = CreateDIBSection(0, (BITMAPINFO *)&info, DIB_RGB_COLORS, (void **)&bits, 0, 0);
    old_to = SelectObject(to, section);
    BitBlt(to, 0, 0, WIDTH, HEIGHT, from, 0, 0, SRCCOPY);
    GdiFlush();
    index_line("blt4", bits);
    ZeroMemory(bits, WIDTH * HEIGHT / 2);
    SetStretchBltMode(to, COLORONCOLOR);
    StretchBlt(to, 0, 0, WIDTH, HEIGHT, from, 0, 0, WIDTH, HEIGHT, SRCCOPY);
    GdiFlush();
    index_line("str4", bits);
    SelectObject(to, old_to);
    ZeroMemory(bits, WIDTH * HEIGHT / 2);
    lines = SetDIBits(to, section, 0, HEIGHT, source_bits, (BITMAPINFO *)&source_info, DIB_RGB_COLORS);
    GdiFlush();
    {
        char text[60];
        wsprintfA(text, "set4.lines=%d", lines);
        line(text);
    }
    index_line("set4", bits);
    {
        static BYTE got[WIDTH * HEIGHT / 2];
        static struct Info want;
        want = info;
        HDC dc = GetDC(0);
        ZeroMemory(got, sizeof got);
        GetDIBits(dc, source, 0, HEIGHT, got, (BITMAPINFO *)&want, DIB_RGB_COLORS);
        ReleaseDC(0, dc);
        /* row 0 of the DIB is its bottom row; all rows are the same */
        index_line("get4", got);
    }
    SelectObject(from, old_from);
    DeleteDC(from);
    DeleteDC(to);
    DeleteObject(section);
}

static void drag_backgrounds(void);
static void display_ways(void)
{
    HDC screen = GetDC(0), from = CreateCompatibleDC(0), to = CreateCompatibleDC(0);
    HBITMAP ddb = CreateCompatibleBitmap(screen, WIDTH, HEIGHT);
    HGDIOBJ old_from = SelectObject(from, source), old_to = SelectObject(to, ddb);
    static DWORD row[WIDTH];
    char text[80];
    wsprintfA(text, "%sdepth=%d", prefix, GetDeviceCaps(screen, BITSPIXEL) * GetDeviceCaps(screen, PLANES));
    line(text);
    ReleaseDC(0, screen);
    BitBlt(to, 0, 0, WIDTH, HEIGHT, from, 0, 0, SRCCOPY);
    SelectObject(to, old_to);
    SelectObject(from, old_from);
    DeleteDC(from);
    DeleteDC(to);
    read_bitmap(ddb, WIDTH, HEIGHT, 0, 0, row, WIDTH);
    rgb_line("ddb", row);
    DeleteObject(ddb);
    image_list("il", ILC_COLOR);
    image_list("ilddb", ILC_COLORDDB);
    drag_backgrounds();
}

/* Every cell of five bits per channel, with the low bits 0 and 7, into DIB
   sections of 4 and 8 bits with four tables, by BitBlt and SetDIBits. The
   indices go to C:\ILCOLOR\CELLS.BIN (32768 bytes per block, in the order
   of the lines), the tables to C:\ILCOLOR\TABLES.BIN, and a line
   cells.TABLE.WAY=SUM a checksum of each block. */
#define CELLS_W 256
#define CELLS_H 128
/* The halftone palette of Windows 98 SE on a display of 256 colours
   (CreateHalftonePalette and GetPaletteEntries under QEMU), RRGGBB. */
static const DWORD halftone[256] = {
    0x000000, 0x800000, 0x008000, 0x808000, 0x000080, 0x800080, 0x008080, 0xc0c0c0,
    0xc0dcc0, 0xa6caf0, 0x040404, 0x080808, 0x0c0c0c, 0x111111, 0x161616, 0x1c1c1c,
    0x222222, 0x292929, 0x555555, 0x4d4d4d, 0x424242, 0x393939, 0xff7c80, 0xff5050,
    0xd60093, 0xccecff, 0xefd6c6, 0xe7e7d6, 0xada990, 0x330000, 0x660000, 0x990000,
    0xcc0000, 0x003300, 0x333300, 0x663300, 0x993300, 0xcc3300, 0xff3300, 0x006600,
    0x336600, 0x666600, 0x996600, 0xcc6600, 0xff6600, 0x009900, 0x339900, 0x669900,
    0x999900, 0xcc9900, 0xff9900, 0x00cc00, 0x33cc00, 0x66cc00, 0x99cc00, 0xcccc00,
    0xffcc00, 0x66ff00, 0x99ff00, 0xccff00, 0x000033, 0x330033, 0x660033, 0x990033,
    0xcc0033, 0xff0033, 0x003333, 0x333333, 0x663333, 0x993333, 0xcc3333, 0xff3333,
    0x006633, 0x336633, 0x666633, 0x996633, 0xcc6633, 0xff6633, 0x009933, 0x339933,
    0x669933, 0x999933, 0xcc9933, 0xff9933, 0x00cc33, 0x33cc33, 0x66cc33, 0x99cc33,
    0xcccc33, 0xffcc33, 0x33ff33, 0x66ff33, 0x99ff33, 0xccff33, 0xffff33, 0x000066,
    0x330066, 0x660066, 0x990066, 0xcc0066, 0xff0066, 0x003366, 0x333366, 0x663366,
    0x993366, 0xcc3366, 0xff3366, 0x006666, 0x336666, 0x666666, 0x996666, 0xcc6666,
    0x009966, 0x339966, 0x669966, 0x999966, 0xcc9966, 0xff9966, 0x00cc66, 0x33cc66,
    0x99cc66, 0xcccc66, 0xffcc66, 0x00ff66, 0x33ff66, 0x99ff66, 0xccff66, 0xff00cc,
    0xcc00ff, 0x009999, 0x993399, 0x990099, 0xcc0099, 0x000099, 0x333399, 0x660099,
    0xcc3399, 0xff0099, 0x006699, 0x336699, 0x663399, 0x996699, 0xcc6699, 0xff3399,
    0x339999, 0x669999, 0x999999, 0xcc9999, 0xff9999, 0x00cc99, 0x33cc99, 0x66cc66,
    0x99cc99, 0xcccc99, 0xffcc99, 0x00ff99, 0x33ff99, 0x66cc99, 0x99ff99, 0xccff99,
    0xffff99, 0x0000cc, 0x330099, 0x6600cc, 0x9900cc, 0xcc00cc, 0x003399, 0x3333cc,
    0x6633cc, 0x9933cc, 0xcc33cc, 0xff33cc, 0x0066cc, 0x3366cc, 0x666699, 0x9966cc,
    0xcc66cc, 0xff6699, 0x0099cc, 0x3399cc, 0x6699cc, 0x9999cc, 0xcc99cc, 0xff99cc,
    0x00cccc, 0x33cccc, 0x66cccc, 0x99cccc, 0xcccccc, 0xffcccc, 0x00ffcc, 0x33ffcc,
    0x66ff99, 0x99ffcc, 0xccffcc, 0xffffcc, 0x3300cc, 0x6600ff, 0x9900ff, 0x0033cc,
    0x3333ff, 0x6633ff, 0x9933ff, 0xcc33ff, 0xff33ff, 0x0066ff, 0x3366ff, 0x6666cc,
    0x9966ff, 0xcc66ff, 0xff66cc, 0x0099ff, 0x3399ff, 0x6699ff, 0x9999ff, 0xcc99ff,
    0xff99ff, 0x00ccff, 0x33ccff, 0x66ccff, 0x99ccff, 0xccccff, 0xffccff, 0x33ffff,
    0x66ffcc, 0x99ffff, 0xccffff, 0xff6666, 0x66ff66, 0xffff66, 0x6666ff, 0xff66ff,
    0x66ffff, 0xa50021, 0x5f5f5f, 0x777777, 0x868686, 0x969696, 0xcbcbcb, 0xb2b2b2,
    0xd7d7d7, 0xdddddd, 0xe3e3e3, 0xeaeaea, 0xf1f1f1, 0xf8f8f8, 0xfffbf0, 0xa0a0a4,
    0x808080, 0xff0000, 0x00ff00, 0xffff00, 0x0000ff, 0xff00ff, 0x00ffff, 0xffffff
};
static DWORD tables[4][256];
static const char *table_names[4] = {"vga4", "odd4", "half8", "odd8"};
static void make_tables(void)
{
    static const DWORD odd4[16] = {0x000000, 0x102030, 0xf0e0d0, 0x808080, 0x3a9fc4, 0xc43a9f, 0x9fc43a, 0x202020,
                                   0x404040, 0x606060, 0xe0e0e0, 0xff8000, 0x808080, 0x0080ff, 0x80ff00, 0x000000};
    DWORD seed = 12345;
    int i;
    for (i = 0; i < 16; ++i)
        tables[0][i] = vga[i], tables[1][i] = odd4[i];
    for (i = 0; i < 256; ++i)
        tables[2][i] = halftone[i];
    for (i = 0; i < 256; ++i)
    {
        seed = seed * 1103515245 + 12345;
        tables[3][i] = (seed >> 8) & 0xffffff;
    }
    /* entries alike, to show which of them a tie takes */
    tables[3][200] = tables[3][20];
    tables[3][201] = 0x808080;
    tables[3][30] = 0x808080;
}
static void cells(void)
{
    static struct Info info, target_info;
    BYTE *source_cells = 0, *bits = 0;
    static BYTE indices[CELLS_W * CELLS_H];
    HBITMAP cell_source, section;
    HDC from = CreateCompatibleDC(0), to = CreateCompatibleDC(0);
    HANDLE file = CreateFileA("C:\\ILCOLOR\\CELLS.BIN", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    HANDLE table_file = CreateFileA("C:\\ILCOLOR\\TABLES.BIN", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    DWORD n;
    int t, way, i, x, y;
    make_tables();
    WriteFile(table_file, tables, sizeof tables, &n, 0);
    CloseHandle(table_file);
    ZeroMemory(&info, sizeof info);
    info.h.biSize = sizeof info.h;
    info.h.biWidth = CELLS_W;
    info.h.biHeight = -CELLS_H;
    info.h.biPlanes = 1;
    info.h.biBitCount = 24;
    cell_source = CreateDIBSection(0, (BITMAPINFO *)&info, DIB_RGB_COLORS, (void **)&source_cells, 0, 0);
    for (t = 0; t < 4; ++t)
        for (way = 0; way < 3; ++way)
        {
            /* way 0: BitBlt, low bits 0; 1: BitBlt, low bits 7; 2: SetDIBits, low bits 0 */
            const int low = way == 1 ? 7 : 0, depth = t < 2 ? 4 : 8;
            DWORD sum = 0;
            char text[80];
            for (i = 0; i < CELLS_W * CELLS_H; ++i)
            {
                BYTE *p = source_cells + i * 3;
                p[2] = (BYTE)(((i >> 10) & 31) * 8 + low);
                p[1] = (BYTE)(((i >> 5) & 31) * 8 + low);
                p[0] = (BYTE)((i & 31) * 8 + low);
            }
            ZeroMemory(&target_info, sizeof target_info);
            target_info.h.biSize = sizeof target_info.h;
            target_info.h.biWidth = CELLS_W;
            target_info.h.biHeight = -CELLS_H;
            target_info.h.biPlanes = 1;
            target_info.h.biBitCount = (WORD)depth;
            for (i = 0; i < (1 << depth); ++i)
            {
                target_info.table[i].rgbRed = (BYTE)(tables[t][i] >> 16);
                target_info.table[i].rgbGreen = (BYTE)(tables[t][i] >> 8);
                target_info.table[i].rgbBlue = (BYTE)tables[t][i];
            }
            section = CreateDIBSection(0, (BITMAPINFO *)&target_info, DIB_RGB_COLORS, (void **)&bits, 0, 0);
            if (way < 2)
            {
                HGDIOBJ old_from = SelectObject(from, cell_source), old_to = SelectObject(to, section);
                BitBlt(to, 0, 0, CELLS_W, CELLS_H, from, 0, 0, SRCCOPY);
                SelectObject(to, old_to);
                SelectObject(from, old_from);
            }
            else
                SetDIBits(to, section, 0, CELLS_H, source_cells, (BITMAPINFO *)&info, DIB_RGB_COLORS);
            GdiFlush();
            for (y = 0; y < CELLS_H; ++y)
                for (x = 0; x < CELLS_W; ++x)
                {
                    const BYTE *row = bits + y * (CELLS_W * depth / 8);
                    indices[y * CELLS_W + x] = depth == 8 ? row[x] : (BYTE)((row[x / 2] >> (x & 1 ? 0 : 4)) & 15);
                }
            for (i = 0; i < CELLS_W * CELLS_H; ++i)
                sum = sum * 31 + indices[i];
            WriteFile(file, indices, sizeof indices, &n, 0);
            DeleteObject(section);
            wsprintfA(text, "cells.%s.%s=%08lx", table_names[t], way == 0 ? "blt0" : way == 1 ? "blt7" : "set0", sum);
            line(text);
        }
    CloseHandle(file);
    DeleteObject(cell_source);
    DeleteDC(from);
    DeleteDC(to);
}

/* SetPixel of each colour of the row into the 4-bit DIB section with the
   VGA table, the index read from its bits. */
static void pixels4(void)
{
    static struct Info info;
    BYTE *bits = 0;
    HBITMAP section;
    HDC dc = CreateCompatibleDC(0);
    HGDIOBJ old;
    int i;
    ZeroMemory(&info, sizeof info);
    info.h.biSize = sizeof info.h;
    info.h.biWidth = WIDTH;
    info.h.biHeight = 1;
    info.h.biPlanes = 1;
    info.h.biBitCount = 4;
    for (i = 0; i < 16; ++i)
    {
        info.table[i].rgbRed = (BYTE)(vga[i] >> 16);
        info.table[i].rgbGreen = (BYTE)(vga[i] >> 8);
        info.table[i].rgbBlue = (BYTE)vga[i];
    }
    section = CreateDIBSection(0, (BITMAPINFO *)&info, DIB_RGB_COLORS, (void **)&bits, 0, 0);
    old = SelectObject(dc, section);
    for (i = 0; i < WIDTH; ++i)
        SetPixelV(dc, i, 0, RGB(colours[i] >> 16, (colours[i] >> 8) & 255, colours[i] & 255));
    GdiFlush();
    index_line("pix4", bits);
    SelectObject(dc, old);
    DeleteObject(section);
    DeleteDC(dc);
}

/* What a fresh bitmap compatible with the display holds, and the drag
   image of the VGA colours over three backgrounds of the window. */
static void drag_backgrounds(void)
{
    static const DWORD backgrounds[3] = {0xffffff, 0xff0000, 0x008080};
    HIMAGELIST list = ImageList_Create(16, 16, ILC_COLOR, IMAGES, 0);
    HDC screen = GetDC(0), memory = CreateCompatibleDC(screen);
    HBITMAP fresh[3];
    char text[400];
    int i, x, n;
    n = wsprintfA(text, "%sfresh=", prefix);
    for (i = 0; i < 3; ++i)
    {
        HGDIOBJ old;
        fresh[i] = CreateCompatibleBitmap(screen, 16, 16);
        old = SelectObject(memory, fresh[i]);
        n += wsprintfA(text + n, "%06lx/%06lx ", GetPixel(memory, 0, 0) & 0xffffff, GetPixel(memory, 15, 15) & 0xffffff);
        SelectObject(memory, old);
    }
    line(text);
    for (i = 0; i < 3; ++i)
        DeleteObject(fresh[i]);
    DeleteDC(memory);
    ReleaseDC(0, screen);
    ImageList_Add(list, source, 0);
    for (i = 0; i < 3; ++i)
    {
        DWORD c = backgrounds[i];
        HBRUSH brush = CreateSolidBrush(RGB(c >> 16, (c >> 8) & 255, c & 255));
        RECT r = {0, 0, 400, 200};
        HDC dc = GetDC(window);
        MSG msg;
        FillRect(dc, &r, brush);
        DeleteObject(brush);
        ReleaseDC(window, dc);
        ImageList_BeginDrag(list, 0, 0, 0);
        ImageList_DragEnter(window, 50, 50);
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&msg);
        dc = GetDC(window);
        n = wsprintfA(text, "%sbg%06lx=", prefix, c);
        for (x = 0; x < 16; ++x)
        {
            COLORREF p = GetPixel(dc, 50 + x, 55);
            n += wsprintfA(text + n, "%02x%02x%02x ", GetRValue(p), GetGValue(p), GetBValue(p));
        }
        ImageList_DragMove(80, 60);
        n += wsprintfA(text + n, "move");
        for (x = 0; x < 16; ++x)
        {
            COLORREF p = GetPixel(dc, 80 + x, 65);
            n += wsprintfA(text + n, " %02x%02x%02x", GetRValue(p), GetGValue(p), GetBValue(p));
        }
        ReleaseDC(window, dc);
        ImageList_DragLeave(window);
        ImageList_EndDrag();
        line(text);
    }
    ImageList_Destroy(list);
    RedrawWindow(window, 0, 0, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
}

static LRESULT CALLBACK window_procedure(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return DefWindowProcA(h, m, w, l);
}

/* C:\ILCOLOR\PHASE holds the index of the depth a restart was asked for. */
static int read_phase(void)
{
    char text[8] = {0};
    DWORD n = 0;
    HANDLE f = CreateFileA("C:\\ILCOLOR\\PHASE", GENERIC_READ, 0, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
        return -1;
    ReadFile(f, text, 1, &n, 0);
    CloseHandle(f);
    return n ? text[0] - '0' : -1;
}
static void write_phase(int phase)
{
    char text[2] = {(char)('0' + phase), 0};
    DWORD n;
    HANDLE f = CreateFileA("C:\\ILCOLOR\\PHASE", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(f, text, 1, &n, 0);
    CloseHandle(f);
}

void mainCRTStartup(void)
{
    static const int depths[] = {8, 16, 24, 32};
    WNDCLASSA wc;
    DEVMODEA mode;
    int i, phase;
    CreateDirectoryA("C:\\ILCOLOR", 0);
    phase = read_phase();
    out = CreateFileA("C:\\ILCOLOR\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0,
                      phase < 0 ? CREATE_ALWAYS : OPEN_ALWAYS, 0, 0);
    SetFilePointer(out, 0, 0, FILE_END);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    InitCommonControls();
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = window_procedure;
    wc.hInstance = GetModuleHandleA(0);
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.lpszClassName = "ImageListColors";
    RegisterClassA(&wc);
    window = CreateWindowExA(WS_EX_TOPMOST, "ImageListColors", "Image list colours", WS_POPUP | WS_VISIBLE, 0, 0, 400,
                             200, 0, 0, wc.hInstance, 0);
    UpdateWindow(window);
    make_colours();
    make_source();
    if (phase < 0)
    {
        four_bits();
        pixels4();
        cells();
        image_list("il4", ILC_COLOR4);
        display_ways();
    }
    else
    {
        /* after the restart a depth needed */
        wsprintfA(prefix, "d%d.", depths[phase]);
        display_ways();
        prefix[0] = 0;
    }
    ZeroMemory(&mode, sizeof mode);
    mode.dmSize = sizeof mode;
    EnumDisplaySettingsA(0, ENUM_CURRENT_SETTINGS, &mode);
    for (i = phase + 1; i < 4 && GetFileAttributesA("C:\\ILCOLOR\\NODEPTH") == (DWORD)-1; ++i)
    {
        DEVMODEA want = mode;
        LONG answer;
        char text[60];
        want.dmBitsPerPel = depths[i];
        want.dmFields = DM_BITSPERPEL;
        answer = ChangeDisplaySettingsA(&want, CDS_TEST);
        if (answer == DISP_CHANGE_SUCCESSFUL || answer == DISP_CHANGE_RESTART)
            answer = ChangeDisplaySettingsA(&want, 0);
        wsprintfA(text, "change%d=%ld", depths[i], answer);
        line(text);
        if (answer == DISP_CHANGE_RESTART && GetFileAttributesA("C:\\ILCOLOR\\NORESTART") == (DWORD)-1)
        {
            /* Windows changes this depth only with a restart: keep it in
               the registry, restart, and go on from here (WIN.INI's run=
               starts the program again) */
            answer = ChangeDisplaySettingsA(&want, CDS_UPDATEREGISTRY);
            wsprintfA(text, "restart%d=%ld", depths[i], answer);
            line(text);
            write_phase(i);
            CloseHandle(out);
            if (serial != INVALID_HANDLE_VALUE)
                CloseHandle(serial);
            ExitWindowsEx(EWX_REBOOT | EWX_FORCE, 0);
            ExitProcess(0);
        }
        if (answer != DISP_CHANGE_SUCCESSFUL)
            continue;
        Sleep(1000);
        RedrawWindow(window, 0, 0, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
        wsprintfA(prefix, "d%d.", depths[i]);
        display_ways();
        prefix[0] = 0;
    }
    ChangeDisplaySettingsA(0, 0);
    DestroyWindow(window);
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE && GetFileAttributesA("C:\\ILCOLOR\\NODONE") == (DWORD)-1)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
