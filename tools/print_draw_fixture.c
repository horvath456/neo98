/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Prints two pages to a printer with every drawing call of GDI32, for the
   comparison of what the printer driver writes in Windows 98 and in Neo98.

   PRDRAW.EXE driver|device|output|variant|log

   The arguments are separated by '|' (the device names have spaces). The DC
   is CreateDCA(driver, device, NULL, devmode) with the printer's default
   DEVMODE from DocumentPropertiesA, changed by the variant: "letter" keeps
   it, "landscape" asks for landscape, A4 and two collated copies, "fonts"
   prints one page in TrueType faces the printer has no font for. The job
   goes to `output`, a plain file name, which GDI writes itself without the
   Print To File dialog. Page 1 has a row of shapes, a row of lines and
   curves, a row of regions and pixels, a row of paths and a row of bitmaps;
   page 2 has text in device and TrueType fonts, aligned, opaque, clipped.
   Every call's answer goes into `log`, one line each, and to COM1 when it
   can be opened (under QEMU, where tools/measure_original.py reads it). */
#include <windows.h>
#include <winspool.h>

static HANDLE out_log, com;
static void put(const char *text)
{
    DWORD n;
    if (out_log != INVALID_HANDLE_VALUE)
        WriteFile(out_log, text, lstrlenA(text), &n, 0), WriteFile(out_log, "\r\n", 2, &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, lstrlenA(text), &n, 0), WriteFile(com, "\r\n", 2, &n, 0);
}
static void say(const char *fmt, ...)
{
    char line[512];
    va_list a;
    va_start(a, fmt);
    wvsprintfA(line, fmt, a);
    va_end(a);
    put(line);
}

static int dpi_x, dpi_y, page_w, page_h;
/* A point in tenths of an inch from the top left of the printable area. */
static int X(int tenths) { return MulDiv(tenths, dpi_x, 10); }
static int Y(int tenths) { return MulDiv(tenths, dpi_y, 10); }

static void shapes(HDC dc)
{
    HPEN pen = CreatePen(PS_SOLID, MulDiv(dpi_x, 2, 100), RGB(0, 0, 0));
    HBRUSH grey = CreateSolidBrush(RGB(128, 128, 128));
    HGDIOBJ old_pen = SelectObject(dc, pen), old_brush = SelectObject(dc, grey);
    POINT poly[5] = {{X(5), Y(28)}, {X(13), Y(20)}, {X(21), Y(28)}, {X(17), Y(36)}, {X(9), Y(36)}};
    POINT bez[7] = {{X(25), Y(28)}, {X(28), Y(18)}, {X(32), Y(38)}, {X(35), Y(28)},
                    {X(38), Y(18)}, {X(41), Y(38)}, {X(44), Y(28)}};
    POINT line[4] = {{X(47), Y(20)}, {X(53), Y(36)}, {X(59), Y(20)}, {X(65), Y(36)}};
    POINT poly_poly[6] = {{X(68), Y(20)}, {X(76), Y(20)}, {X(72), Y(28)}, {X(68), Y(30)}, {X(76), Y(30)}, {X(72), Y(37)}};
    DWORD counts[2] = {3, 3};
    say("Rectangle %d", Rectangle(dc, X(5), Y(5), X(15), Y(15)));
    say("Ellipse %d", Ellipse(dc, X(18), Y(5), X(28), Y(15)));
    say("RoundRect %d", RoundRect(dc, X(31), Y(5), X(41), Y(15), X(3), Y(3)));
    say("Arc %d", Arc(dc, X(44), Y(5), X(54), Y(15), X(54), Y(10), X(44), Y(10)));
    say("Pie %d", Pie(dc, X(57), Y(5), X(67), Y(15), X(67), Y(10), X(62), Y(5)));
    say("Chord %d", Chord(dc, X(70), Y(5), X(80), Y(15), X(80), Y(10), X(70), Y(10)));
    say("Polygon %d", Polygon(dc, poly, 5));
    say("PolyBezier %d", PolyBezier(dc, bez, 7));
    MoveToEx(dc, X(47), Y(28), 0);
    say("PolylineTo %d", PolylineTo(dc, line, 4));
    MoveToEx(dc, X(25), Y(40), 0);
    say("PolyBezierTo %d", PolyBezierTo(dc, bez + 1, 6));
    say("PolyPolyline %d", PolyPolyline(dc, poly_poly, counts, 2));
    say("Polyline %d", Polyline(dc, line, 4));
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(pen);
    DeleteObject(grey);
}

static void regions(HDC dc)
{
    HRGN a = CreateEllipticRgn(X(5), Y(45), X(15), Y(55)), b = CreateRectRgn(X(18), Y(45), X(28), Y(55));
    HRGN c = CreateRoundRectRgn(X(31), Y(45), X(41), Y(55), X(4), Y(4));
    HBRUSH hatch = CreateHatchBrush(HS_DIAGCROSS, RGB(0, 0, 0)), dark = CreateSolidBrush(RGB(64, 64, 64));
    HGDIOBJ old = SelectObject(dc, hatch);
    int i;
    say("FillRgn %d", FillRgn(dc, a, dark));
    say("PaintRgn %d", PaintRgn(dc, b));
    say("FrameRgn %d", FrameRgn(dc, c, dark, MulDiv(dpi_x, 3, 100), MulDiv(dpi_y, 3, 100)));
    for (i = 0; i < 20; ++i)
        SetPixel(dc, X(44) + i * MulDiv(dpi_x, 2, 100), Y(50), RGB(0, 0, 0));
    say("SetPixel %u", (unsigned)SetPixel(dc, X(44), Y(52), RGB(0, 0, 0)));
    say("SetPixelV %d", SetPixelV(dc, X(46), Y(52), RGB(0, 0, 0)));
    say("FloodFill %d", FloodFill(dc, X(60), Y(50), RGB(0, 0, 0)));
    say("ExtFloodFill %d", ExtFloodFill(dc, X(62), Y(50), RGB(255, 255, 255), FLOODFILLSURFACE));
    say("PatBlt %d", PatBlt(dc, X(66), Y(45), X(10), Y(10), PATCOPY));
    {
        /* The regions themselves: their box and first and last rectangles. */
        HRGN shapes[2];
        int k;
        shapes[0] = a;
        shapes[1] = c;
        for (k = 0; k < 2; ++k)
        {
            RECT box;
            DWORD bytes = GetRegionData(shapes[k], 0, 0);
            RGNDATA *data = (RGNDATA *)GlobalAlloc(GPTR, bytes);
            int kind = GetRgnBox(shapes[k], &box);
            if (data && GetRegionData(shapes[k], bytes, data))
            {
                RECT *r = (RECT *)data->Buffer;
                DWORD n = data->rdh.nCount;
                say("region %d kind %d box %d,%d,%d,%d rects %u first %d,%d,%d,%d last %d,%d,%d,%d", k, kind,
                    (int)box.left, (int)box.top, (int)box.right, (int)box.bottom, (unsigned)n, (int)r[0].left,
                    (int)r[0].top, (int)r[0].right, (int)r[0].bottom, (int)r[n - 1].left, (int)r[n - 1].top,
                    (int)r[n - 1].right, (int)r[n - 1].bottom);
            }
            if (data)
                GlobalFree(data);
        }
    }
    SelectObject(dc, old);
    DeleteObject(hatch);
    DeleteObject(dark);
    DeleteObject(a);
    DeleteObject(b);
    DeleteObject(c);
}

static void paths(HDC dc)
{
    HPEN pen = CreatePen(PS_SOLID, MulDiv(dpi_x, 3, 100), RGB(0, 0, 0));
    HBRUSH light = CreateSolidBrush(RGB(192, 192, 192));
    HGDIOBJ old_pen = SelectObject(dc, pen), old_brush = SelectObject(dc, light);
    BeginPath(dc);
    MoveToEx(dc, X(5), Y(60), 0);
    LineTo(dc, X(15), Y(70));
    LineTo(dc, X(5), Y(70));
    CloseFigure(dc);
    EndPath(dc);
    say("StrokePath %d", StrokePath(dc));
    BeginPath(dc);
    Ellipse(dc, X(18), Y(60), X(28), Y(70));
    EndPath(dc);
    say("FillPath %d", FillPath(dc));
    BeginPath(dc);
    Rectangle(dc, X(31), Y(60), X(41), Y(70));
    EndPath(dc);
    say("StrokeAndFillPath %d", StrokeAndFillPath(dc));
    say("DrawEscape %d", DrawEscape(dc, 0x7fff, 0, 0));
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(pen);
    DeleteObject(light);
}

/* A DIB of 16 by 16 pixels: four colour quarters and a diagonal. */
static struct
{
    BITMAPINFOHEADER h;
    RGBQUAD colors[256];
} info;
static unsigned char pixels[16 * 16 * 3];
static void make_dib(void)
{
    int x, y;
    info.h.biSize = sizeof info.h;
    info.h.biWidth = 16;
    info.h.biHeight = 16;
    info.h.biPlanes = 1;
    info.h.biBitCount = 24;
    for (y = 0; y < 16; ++y)
        for (x = 0; x < 16; ++x)
        {
            unsigned char *p = pixels + (y * 16 + x) * 3;
            p[0] = (unsigned char)(x < 8 ? 255 : 0);
            p[1] = (unsigned char)(y < 8 ? 255 : 0);
            p[2] = (unsigned char)((x + y) & 8 ? 255 : 0);
            if (x == y)
                p[0] = p[1] = p[2] = 0;
        }
}

static void bitmaps(HDC dc)
{
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, 16, 16);
    HGDIOBJ old = memory && bitmap ? SelectObject(memory, bitmap) : 0;
    make_dib();
    say("memory dc %d bitmap %d", memory != 0, bitmap != 0);
    if (old)
    {
        PatBlt(memory, 0, 0, 16, 16, WHITENESS);
        PatBlt(memory, 4, 4, 8, 8, BLACKNESS);
        say("BitBlt %d", BitBlt(dc, X(5), Y(75), 16, 16, memory, 0, 0, SRCCOPY));
        say("StretchBlt %d", StretchBlt(dc, X(10), Y(75), X(8), Y(8), memory, 0, 0, 16, 16, SRCCOPY));
        SelectObject(memory, old);
    }
    say("StretchDIBits %d", StretchDIBits(dc, X(20), Y(75), X(8), Y(8), 0, 0, 16, 16, pixels,
                                           (BITMAPINFO *)&info, DIB_RGB_COLORS, SRCCOPY));
    say("SetDIBitsToDevice %d", SetDIBitsToDevice(dc, X(30), Y(75), 16, 16, 0, 0, 0, 16, pixels,
                                                   (BITMAPINFO *)&info, DIB_RGB_COLORS));
    if (bitmap)
    {
        HBRUSH pattern = CreatePatternBrush(bitmap);
        HGDIOBJ previous = SelectObject(dc, pattern);
        say("PatBlt pattern %d", PatBlt(dc, X(40), Y(75), X(8), Y(8), PATCOPY));
        SelectObject(dc, previous);
        DeleteObject(pattern);
    }
    if (bitmap)
        DeleteObject(bitmap);
    if (memory)
        DeleteDC(memory);
}

static void text(HDC dc)
{
    static const char *faces[] = {"Courier New", "Arial", "Times New Roman"};
    RECT box = {X(5), Y(40), X(40), Y(45)};
    int i;
    say("TextOut %d", TextOutA(dc, X(5), Y(5), "Page two: the default font", 26));
    for (i = 0; i < 3; ++i)
    {
        LOGFONTA lf;
        HFONT font;
        HGDIOBJ old;
        char face[64] = "";
        ZeroMemory(&lf, sizeof lf);
        lf.lfHeight = -MulDiv(12, dpi_y, 72);
        lf.lfWeight = i == 2 ? FW_BOLD : FW_NORMAL;
        lstrcpyA(lf.lfFaceName, faces[i]);
        font = CreateFontIndirectA(&lf);
        old = SelectObject(dc, font);
        GetTextFaceA(dc, sizeof face, face);
        say("face %s -> %s", faces[i], face);
        say("TextOut %d", TextOutA(dc, X(5), Y(10 + i * 5), faces[i], lstrlenA(faces[i])));
        SelectObject(dc, old);
        DeleteObject(font);
    }
    SetTextAlign(dc, TA_RIGHT | TA_BOTTOM);
    say("TextOut right %d", TextOutA(dc, X(70), Y(30), "Right and bottom", 16));
    SetTextAlign(dc, TA_CENTER | TA_TOP);
    say("TextOut centre %d", TextOutA(dc, X(40), Y(32), "Centred", 7));
    SetTextAlign(dc, TA_LEFT | TA_TOP);
    SetBkColor(dc, RGB(192, 192, 192));
    say("ExtTextOut opaque %d", ExtTextOutA(dc, X(5), Y(40), ETO_OPAQUE | ETO_CLIPPED, &box,
                                             "Opaque and clipped to its box, longer than the box", 51, 0));
    IntersectClipRect(dc, X(5), Y(50), X(25), Y(55));
    say("TextOut clipped %d", TextOutA(dc, X(5), Y(50), "Clipped by IntersectClipRect, longer still", 42));
    SelectClipRgn(dc, 0);
}

/* The "fonts" variant: TrueType faces the printer has no font of its own for,
   which a PostScript driver downloads (GetFontData of GDI). */
static void fonts(HDC dc)
{
    static const char *faces[] = {"Tahoma", "Wingdings", "Comic Sans MS", "Verdana"};
    int i;
    for (i = 0; i < 4; ++i)
    {
        LOGFONTA lf;
        HFONT font;
        HGDIOBJ old;
        char face[64] = "";
        ZeroMemory(&lf, sizeof lf);
        lf.lfHeight = -MulDiv(14, dpi_y, 72);
        lf.lfCharSet = i == 1 ? SYMBOL_CHARSET : ANSI_CHARSET;
        lstrcpyA(lf.lfFaceName, faces[i]);
        font = CreateFontIndirectA(&lf);
        old = SelectObject(dc, font);
        GetTextFaceA(dc, sizeof face, face);
        say("face %s -> %s", faces[i], face);
        say("TextOut %d", TextOutA(dc, X(5), Y(10 + i * 5), "TrueType ABC abc 123", 20));
        SelectObject(dc, old);
        DeleteObject(font);
    }
}

static void page(HDC dc, int n)
{
    char head[64];
    say("StartPage %d", StartPage(dc));
    wsprintfA(head, "Neo98 drawing page %d", n);
    say("TextOut head %d", TextOutA(dc, X(5), Y(1), head, lstrlenA(head)));
    if (n == 1)
    {
        shapes(dc);
        regions(dc);
        paths(dc);
        bitmaps(dc);
    }
    else if (n == 2)
        text(dc);
    else
        fonts(dc);
    say("EndPage %d", EndPage(dc));
}

static char *field(char **at)
{
    char *start = *at, *p = start;
    while (*p && *p != '|')
        ++p;
    if (*p)
        *p++ = 0;
    *at = p;
    return start;
}

int main_entry(void)
{
    char *line = GetCommandLineA(), *args, *driver, *device, *output, *variant, *log;
    HANDLE printer = 0;
    DEVMODEA *mode = 0;
    HDC dc;
    DOCINFOA doc;
    LONG bytes;
    /* Skip the program name. */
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
    args = line;
    driver = field(&args);
    device = field(&args);
    output = field(&args);
    variant = field(&args);
    log = field(&args);
    out_log = CreateFileA(log, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    say("PRDRAW %s|%s|%s|%s", driver, device, output, variant);
    if (OpenPrinterA(device, &printer, 0))
    {
        bytes = DocumentPropertiesA(0, printer, device, 0, 0, 0);
        say("DocumentProperties size %d", (int)bytes);
        if (bytes > 0)
        {
            mode = (DEVMODEA *)GlobalAlloc(GPTR, bytes);
            say("DocumentProperties out %d", (int)DocumentPropertiesA(0, printer, device, mode, 0, DM_OUT_BUFFER));
            if (!lstrcmpA(variant, "landscape"))
            {
                mode->dmFields |= DM_ORIENTATION | DM_PAPERSIZE | DM_COPIES | DM_COLLATE;
                mode->dmOrientation = DMORIENT_LANDSCAPE;
                mode->dmPaperSize = DMPAPER_A4;
                mode->dmCopies = 2;
                mode->dmCollate = DMCOLLATE_TRUE;
                say("DocumentProperties merge %d",
                    (int)DocumentPropertiesA(0, printer, device, mode, mode, DM_IN_BUFFER | DM_OUT_BUFFER));
            }
            say("devmode fields %08x orientation %d paper %d copies %d collate %d", (unsigned)mode->dmFields,
                mode->dmOrientation, mode->dmPaperSize, mode->dmCopies, mode->dmCollate);
        }
        ClosePrinter(printer);
    }
    else
        say("OpenPrinter failed %u", (unsigned)GetLastError());
    dc = CreateDCA(driver, device, 0, mode);
    say("CreateDC %d", dc != 0);
    if (!dc)
        ExitProcess(1);
    dpi_x = GetDeviceCaps(dc, LOGPIXELSX);
    dpi_y = GetDeviceCaps(dc, LOGPIXELSY);
    page_w = GetDeviceCaps(dc, HORZRES);
    page_h = GetDeviceCaps(dc, VERTRES);
    say("caps dpi %d %d page %d %d raster %04x curves %04x lines %04x polygons %04x text %04x", dpi_x, dpi_y,
        page_w, page_h, GetDeviceCaps(dc, RASTERCAPS), GetDeviceCaps(dc, CURVECAPS), GetDeviceCaps(dc, LINECAPS),
        GetDeviceCaps(dc, POLYGONALCAPS), GetDeviceCaps(dc, TEXTCAPS));
    say("SaveDC %d", SaveDC(dc));
    say("RestoreDC %d", RestoreDC(dc, -1));
    ZeroMemory(&doc, sizeof doc);
    doc.cbSize = sizeof doc;
    doc.lpszDocName = "Neo98 drawing calls";
    doc.lpszOutput = output;
    say("StartDoc %d", StartDocA(dc, &doc));
    if (!lstrcmpA(variant, "fonts"))
        page(dc, 3);
    else
    {
        page(dc, 1);
        page(dc, 2);
    }
    say("EndDoc %d", EndDoc(dc));
    say("DeleteDC %d", DeleteDC(dc));
    say("PRDRAW done");
    if (mode)
        GlobalFree(mode);
    CloseHandle(out_log);
    if (com != INVALID_HANDLE_VALUE)
        CloseHandle(com);
    return 0;
}

void mainCRTStartup(void) { ExitProcess(main_entry()); }
