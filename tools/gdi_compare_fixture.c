/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * GDI geometry and records, compared with Windows 98 SE
 * (tools/test_gdi_compare_host.py). The same program runs in the real
 * Windows under QEMU and in Neo98; every section writes lines that the test
 * compares with what Windows wrote.
 *
 * R  regions    CreateEllipticRgn, CreateRoundRectRgn, CreatePolygonRgn and
 *               CreatePolyPolygonRgn of many sizes: the rectangles of
 *               GetRegionData.
 * D  drawing    Ellipse, RoundRect, Pie and Chord into an 8-bit DIB: the runs
 *               of the pen and the brush on every row.
 * P  paths      WidenPath with geometric pens of every join and end cap: the
 *               points and types of GetPath; StrokePath, StrokeAndFillPath
 *               and Polyline with wide pens: the runs of every row;
 *               PathToRegion of a widened path.
 * M  metafiles  one memory metafile per drawing call: its words.
 * F  fonts      EnumFontsA and EnumFontFamiliesA with and without a face.
 * G  gray       GrayString with an output procedure and DrawState with
 *               DST_COMPLEX: what the procedure gets, what it leaves.
 * C  magic      SetMagicColors on the display, and on a palette display.
 *
 * C:\MEAS\SKIP.TXT may name sections and single cases to leave out
 * (separated by spaces: "C M17"). Every line goes into C:\MEAS\GDICMP.TXT;
 * COM1 gets each section's count of lines and a checksum, then
 * "MEASURE_DONE".
 */
#include <windows.h>
#ifndef DSS_DEFAULT
#define DSS_DEFAULT 0x0040
#endif

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *a = d;
    const unsigned char *b = s;
    while (n--)
        *a++ = *b++;
    return d;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static unsigned sum, lines;
static char skip[512];
static void raw(const char *s)
{
    DWORD n;
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}
static void put(const char *s)
{
    DWORD n;
    for (const char *p = s; *p; ++p)
        sum = sum * 31 + (unsigned char)*p;
    ++lines;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
}
static char line[8192];
static void addf(const char *format, ...)
{
    char piece[1024];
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
static int skipped(const char *tag)
{
    int n = lstrlenA(tag);
    for (const char *p = skip; *p; ++p)
    {
        if (p != skip && p[-1] != ' ' && p[-1] != '\n' && p[-1] != '\r')
            continue;
        int i = 0;
        while (i < n && p[i] == tag[i])
            ++i;
        if (i == n && (p[n] == 0 || p[n] == ' ' || p[n] == '\r' || p[n] == '\n'))
            return 1;
    }
    return 0;
}
static void section(const char *name)
{
    char text[128];
    wsprintfA(text, "SECTION %s lines=%u sum=%08x\r\n", name, lines, sum);
    raw(text);
    lines = 0;
    sum = 0;
}

/* ---- regions ------------------------------------------------------------ */
static void region(const char *what, HRGN rgn)
{
    if (!rgn)
    {
        addf("%s none err=%u", what, GetLastError());
        flush();
        return;
    }
    DWORD size = GetRegionData(rgn, 0, 0);
    RGNDATA *data = (RGNDATA *)GlobalAlloc(GMEM_FIXED, size + 64);
    if (!data || GetRegionData(rgn, size, data) != size)
    {
        addf("%s data-failed size=%u", what, size);
        flush();
        if (data)
            GlobalFree(data);
        return;
    }
    RECT *r = (RECT *)data->Buffer;
    addf("%s n=%u box=%d,%d,%d,%d", what, data->rdh.nCount, data->rdh.rcBound.left, data->rdh.rcBound.top,
         data->rdh.rcBound.right, data->rdh.rcBound.bottom);
    flush();
    for (DWORD i = 0; i < data->rdh.nCount;)
    {
        DWORD j = i;
        addf(" %d,%d:", r[i].top, r[i].bottom);
        while (j < data->rdh.nCount && r[j].top == r[i].top && r[j].bottom == r[i].bottom)
        {
            addf(" %d-%d", r[j].left, r[j].right);
            ++j;
        }
        flush();
        i = j;
    }
    GlobalFree(data);
}

static const int sizes[][2] = {
    {1, 1},   {2, 2},   {3, 3},   {4, 4},   {5, 5},   {6, 6},   {7, 7},   {8, 8},   {9, 9},     {10, 10},
    {11, 11}, {12, 12}, {13, 13}, {16, 16}, {17, 17}, {20, 20}, {21, 21}, {31, 31}, {32, 32},   {33, 33},
    {64, 64}, {65, 65}, {100, 100}, {101, 101}, {150, 150}, {151, 151}, {300, 300}, {301, 301},
    {2, 1},   {1, 2},   {3, 2},   {2, 5},   {10, 20}, {21, 10}, {40, 15}, {15, 41}, {7, 30},    {300, 100},
    {299, 301}, {100, 33}};
#define SIZES (sizeof sizes / sizeof sizes[0])

static void regions(void)
{
    char what[96];
    for (unsigned i = 0; i < SIZES; ++i)
    {
        const int w = sizes[i][0], h = sizes[i][1];
        wsprintfA(what, "ell %dx%d", w, h);
        HRGN r = CreateEllipticRgn(10, 20, 10 + w, 20 + h);
        region(what, r);
        DeleteObject(r);
    }
    static const int boxes[][4] = {{150, 1350, 450, 1650}, {-10, -20, 30, 25}, {30, 25, -10, -20}, {5, 5, 5, 9},
                                   {0, 0, 0, 0}, {7, 3, 8, 4}};
    for (unsigned i = 0; i < sizeof boxes / sizeof boxes[0]; ++i)
    {
        const int *b = boxes[i];
        wsprintfA(what, "ell (%d,%d,%d,%d)", b[0], b[1], b[2], b[3]);
        HRGN r = CreateEllipticRgn(b[0], b[1], b[2], b[3]);
        region(what, r);
        DeleteObject(r);
        wsprintfA(what, "rr (%d,%d,%d,%d) 40,30", b[0], b[1], b[2], b[3]);
        r = CreateRoundRectRgn(b[0], b[1], b[2], b[3], 40, 30);
        region(what, r);
        DeleteObject(r);
    }
    static const int corners[][2] = {{1, 1}, {2, 2}, {3, 5}, {4, 4}, {10, 10}, {20, 20}, {9, 15}, {0, 5}, {-6, 6}};
    for (unsigned i = 0; i < SIZES; ++i)
    {
        const int w = sizes[i][0], h = sizes[i][1];
        if (w < 3 && h < 3)
            continue;
        for (unsigned c = 0; c < sizeof corners / sizeof corners[0]; ++c)
        {
            wsprintfA(what, "rr %dx%d %d,%d", w, h, corners[c][0], corners[c][1]);
            HRGN r = CreateRoundRectRgn(10, 20, 10 + w, 20 + h, corners[c][0], corners[c][1]);
            region(what, r);
            DeleteObject(r);
        }
        wsprintfA(what, "rr %dx%d full", w, h);
        HRGN r = CreateRoundRectRgn(10, 20, 10 + w, 20 + h, w, h);
        region(what, r);
        DeleteObject(r);
        wsprintfA(what, "rr %dx%d over", w, h);
        r = CreateRoundRectRgn(10, 20, 10 + w, 20 + h, 2 * w + 5, 2 * h + 5);
        region(what, r);
        DeleteObject(r);
    }
    static const POINT triangle[] = {{10, 10}, {50, 10}, {30, 40}};
    static const POINT diamond[] = {{30, 0}, {60, 30}, {30, 60}, {0, 30}};
    static const POINT square[] = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
    static const POINT slant[] = {{3, 1}, {40, 7}, {33, 29}, {1, 22}};
    static const POINT star[] = {{50, 0}, {79, 90}, {2, 35}, {97, 35}, {21, 90}};
    static const POINT thin[] = {{0, 0}, {100, 1}, {0, 2}};
    static const POINT hook[] = {{0, 0}, {20, 0}, {20, 20}, {10, 20}, {10, 10}, {5, 10}, {5, 30}, {0, 30}};
    static const POINT line[] = {{0, 0}, {10, 10}};
    static const POINT dot[] = {{5, 5}, {5, 5}, {5, 5}};
    static const POINT flat[] = {{0, 5}, {20, 5}, {10, 5}};
    static const POINT negative[] = {{-20, -10}, {15, -30}, {25, 12}, {-5, 20}};
    static const POINT backward[] = {{0, 10}, {0, 0}, {10, 0}, {10, 10}};
    static const struct
    {
        const char *name;
        const POINT *p;
        int n;
    } polygons[] = {{"triangle", triangle, 3}, {"diamond", diamond, 4}, {"square", square, 4},
                    {"slant", slant, 4},       {"star", star, 5},       {"thin", thin, 3},
                    {"hook", hook, 8},         {"line", line, 2},       {"dot", dot, 3},
                    {"flat", flat, 3},         {"negative", negative, 4}, {"backward", backward, 4}};
    for (unsigned i = 0; i < sizeof polygons / sizeof polygons[0]; ++i)
        for (int mode = 1; mode <= 2; ++mode)
        {
            wsprintfA(what, "poly %s %d", polygons[i].name, mode);
            HRGN r = CreatePolygonRgn(polygons[i].p, polygons[i].n, mode);
            region(what, r);
            DeleteObject(r);
        }
    static const POINT two[] = {{0, 0}, {30, 0}, {30, 30}, {0, 30}, {10, 10}, {40, 10}, {40, 40}, {10, 40}};
    static const POINT nest[] = {{0, 0}, {40, 0}, {40, 40}, {0, 40}, {10, 10}, {10, 30}, {30, 30}, {30, 10}};
    static const POINT same[] = {{0, 0}, {40, 0}, {40, 40}, {0, 40}, {10, 10}, {30, 10}, {30, 30}, {10, 30}};
    static const INT counts[] = {4, 4};
    for (int mode = 1; mode <= 2; ++mode)
    {
        wsprintfA(what, "polypoly two %d", mode);
        HRGN r = CreatePolyPolygonRgn(two, counts, 2, mode);
        region(what, r);
        DeleteObject(r);
        wsprintfA(what, "polypoly nest %d", mode);
        r = CreatePolyPolygonRgn(nest, counts, 2, mode);
        region(what, r);
        DeleteObject(r);
        wsprintfA(what, "polypoly same %d", mode);
        r = CreatePolyPolygonRgn(same, counts, 2, mode);
        region(what, r);
        DeleteObject(r);
    }
}

/* ---- an 8-bit DIB to draw into ------------------------------------------ */
#define DW 640
#define DH 480
#define SCAN 340 /* every shape lies in the top left corner */
static HDC mem;
static HBITMAP dib, old_dib;
static unsigned char *bits;
static void make_dib(void)
{
    struct
    {
        BITMAPINFOHEADER h;
        RGBQUAD c[256];
    } info;
    memset(&info, 0, sizeof info);
    info.h.biSize = sizeof info.h;
    info.h.biWidth = DW;
    info.h.biHeight = -DH;
    info.h.biPlanes = 1;
    info.h.biBitCount = 8;
    info.h.biClrUsed = 256;
    for (int i = 0; i < 256; ++i)
    {
        info.c[i].rgbRed = (BYTE)(64 + i / 4);
        info.c[i].rgbGreen = (BYTE)(100 + i / 8);
        info.c[i].rgbBlue = (BYTE)(160 + i / 8);
    }
    info.c[0].rgbRed = info.c[0].rgbGreen = info.c[0].rgbBlue = 255; /* background */
    info.c[1].rgbRed = info.c[1].rgbGreen = info.c[1].rgbBlue = 0;   /* pen */
    info.c[2].rgbRed = 255, info.c[2].rgbGreen = 0, info.c[2].rgbBlue = 0;   /* brush */
    info.c[3].rgbRed = 0, info.c[3].rgbGreen = 0, info.c[3].rgbBlue = 255;   /* second pen */
    info.c[4].rgbRed = 0, info.c[4].rgbGreen = 255, info.c[4].rgbBlue = 0;   /* procedures */
    HDC screen = GetDC(0);
    mem = CreateCompatibleDC(screen);
    ReleaseDC(0, screen);
    void *p = 0;
    dib = CreateDIBSection(mem, (BITMAPINFO *)&info, DIB_RGB_COLORS, &p, 0, 0);
    bits = p;
    old_dib = SelectObject(mem, dib);
}
static void clear(void)
{
    GdiFlush();
    memset(bits, 0, DW * DH);
}
static void dump_pixels(const char *what)
{
    GdiFlush();
    int top = -1, bottom = -1, left = DW, right = -1;
    for (int y = 0; y < SCAN; ++y)
        for (int x = 0; x < SCAN; ++x)
            if (bits[y * DW + x])
            {
                if (top < 0)
                    top = y;
                bottom = y;
                if (x < left)
                    left = x;
                if (x > right)
                    right = x;
            }
    if (top < 0)
    {
        addf("%s empty", what);
        flush();
        return;
    }
    addf("%s box=%d,%d,%d,%d", what, left, top, right + 1, bottom + 1);
    flush();
    for (int y = top; y <= bottom; ++y)
    {
        const unsigned char *row = bits + y * DW;
        addf(" %d:", y);
        for (int x = 0; x < SCAN;)
        {
            int e = x;
            while (e < SCAN && row[e] == row[x])
                ++e;
            if (row[x])
                addf(" %d-%d=%d", x, e, row[x]);
            x = e;
        }
        flush();
    }
}

static void drawing(void)
{
    char what[96];
    make_dib();
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(0, 0, 0));
    HBRUSH brush = CreateSolidBrush(RGB(255, 0, 0));
    SelectObject(mem, pen);
    SelectObject(mem, brush);
    for (unsigned i = 0; i < SIZES; ++i)
    {
        const int w = sizes[i][0], h = sizes[i][1];
        if (w > 300 || h > 300)
            continue;
        const int l = 5, t = 5, r = 5 + w, b = 5 + h;
        clear();
        Ellipse(mem, l, t, r, b);
        wsprintfA(what, "Ellipse %dx%d", w, h);
        dump_pixels(what);
        SelectObject(mem, GetStockObject(NULL_PEN));
        clear();
        Ellipse(mem, l, t, r, b);
        wsprintfA(what, "Ellipse-nopen %dx%d", w, h);
        dump_pixels(what);
        clear();
        RoundRect(mem, l, t, r, b, 10, 6);
        wsprintfA(what, "RoundRect-nopen %dx%d", w, h);
        dump_pixels(what);
        SelectObject(mem, pen);
        clear();
        HRGN rgn = CreateEllipticRgn(l, t, r, b);
        FillRgn(mem, rgn, brush);
        DeleteObject(rgn);
        wsprintfA(what, "FillRgn-ell %dx%d", w, h);
        dump_pixels(what);
        if (w < 3 || h < 3)
            continue;
        clear();
        RoundRect(mem, l, t, r, b, 10, 6);
        wsprintfA(what, "RoundRect %dx%d", w, h);
        dump_pixels(what);
        clear();
        RoundRect(mem, l, t, r, b, w, h);
        wsprintfA(what, "RoundRect-full %dx%d", w, h);
        dump_pixels(what);
        const int cx = (l + r) / 2, cy = (t + b) / 2;
        clear();
        Pie(mem, l, t, r, b, r, t, l, b);
        wsprintfA(what, "Pie %dx%d", w, h);
        dump_pixels(what);
        clear();
        Pie(mem, l, t, r, b, cx, t - 10, r + 10, cy);
        wsprintfA(what, "Pie2 %dx%d", w, h);
        dump_pixels(what);
        clear();
        Chord(mem, l, t, r, b, r, t, l, b);
        wsprintfA(what, "Chord %dx%d", w, h);
        dump_pixels(what);
        clear();
        Chord(mem, l, t, r, b, l, cy, r, cy + 1);
        wsprintfA(what, "Chord2 %dx%d", w, h);
        dump_pixels(what);
        clear();
        Arc(mem, l, t, r, b, r, t, l, b);
        wsprintfA(what, "Arc %dx%d", w, h);
        dump_pixels(what);
    }
    /* wide pens on the shapes */
    static const int widths[] = {2, 3, 7};
    for (unsigned k = 0; k < 3; ++k)
    {
        HPEN wide = CreatePen(PS_SOLID, widths[k], RGB(0, 0, 0));
        HPEN inside = CreatePen(PS_INSIDEFRAME, widths[k], RGB(0, 0, 0));
        static const int shapes[][2] = {{20, 20}, {21, 21}, {40, 25}, {101, 101}};
        for (unsigned i = 0; i < 4; ++i)
        {
            const int l = 15, t = 15, r = 15 + shapes[i][0], b = 15 + shapes[i][1];
            SelectObject(mem, wide);
            clear();
            Ellipse(mem, l, t, r, b);
            wsprintfA(what, "Ellipse-w%d %dx%d", widths[k], shapes[i][0], shapes[i][1]);
            dump_pixels(what);
            clear();
            RoundRect(mem, l, t, r, b, 12, 8);
            wsprintfA(what, "RoundRect-w%d %dx%d", widths[k], shapes[i][0], shapes[i][1]);
            dump_pixels(what);
            clear();
            Pie(mem, l, t, r, b, r, t, l, b);
            wsprintfA(what, "Pie-w%d %dx%d", widths[k], shapes[i][0], shapes[i][1]);
            dump_pixels(what);
            SelectObject(mem, inside);
            clear();
            Ellipse(mem, l, t, r, b);
            wsprintfA(what, "Ellipse-in%d %dx%d", widths[k], shapes[i][0], shapes[i][1]);
            dump_pixels(what);
        }
        SelectObject(mem, pen);
        DeleteObject(wide);
        DeleteObject(inside);
    }
}

/* ---- paths ---------------------------------------------------------------- */
static void dump_path(const char *what)
{
    static POINT p[2048];
    static BYTE t[2048];
    int n = GetPath(mem, 0, 0, 0);
    if (n < 0 || n > 2048)
    {
        addf("%s path n=%d err=%u", what, n, GetLastError());
        flush();
        return;
    }
    n = GetPath(mem, p, t, n);
    addf("%s path n=%d", what, n);
    flush();
    for (int i = 0; i < n; ++i)
    {
        addf(" %d,%d/%d", p[i].x, p[i].y, t[i]);
        if (i % 12 == 11 || i == n - 1)
            flush();
    }
}
static void figure(int which)
{
    switch (which)
    {
    case 0: /* an open polyline with a right angle and an obtuse one */
        MoveToEx(mem, 20, 20, 0);
        LineTo(mem, 80, 20);
        LineTo(mem, 80, 80);
        LineTo(mem, 30, 60);
        break;
    case 1: /* an acute angle */
        MoveToEx(mem, 20, 60, 0);
        LineTo(mem, 110, 45);
        LineTo(mem, 20, 30);
        break;
    case 2: /* a closed triangle */
        MoveToEx(mem, 30, 30, 0);
        LineTo(mem, 100, 40);
        LineTo(mem, 50, 90);
        CloseFigure(mem);
        break;
    case 3: /* one segment */
        MoveToEx(mem, 25, 33, 0);
        LineTo(mem, 90, 70);
        break;
    case 4: /* a rectangle */
        Rectangle(mem, 30, 30, 90, 70);
        break;
    case 5: /* a Bezier */
    {
        POINT b[] = {{20, 80}, {40, 10}, {90, 10}, {110, 80}};
        PolyBezier(mem, b, 4);
        break;
    }
    case 6: /* two figures, the second closed */
        MoveToEx(mem, 20, 20, 0);
        LineTo(mem, 60, 25);
        MoveToEx(mem, 40, 60, 0);
        LineTo(mem, 90, 60);
        LineTo(mem, 90, 100);
        CloseFigure(mem);
        break;
    case 7: /* a zero-length segment */
        MoveToEx(mem, 50, 50, 0);
        LineTo(mem, 50, 50);
        break;
    }
}
#define FIGURES 8
static void paths(void)
{
    char what[128];
    if (!mem)
        make_dib();
    static const int widths[] = {1, 2, 3, 10, 15};
    static const DWORD joins[] = {PS_JOIN_ROUND, PS_JOIN_BEVEL, PS_JOIN_MITER};
    static const DWORD caps[] = {PS_ENDCAP_ROUND, PS_ENDCAP_SQUARE, PS_ENDCAP_FLAT};
    static const char *jn[] = {"round", "bevel", "miter"}, *cn[] = {"round", "square", "flat"};
    LOGBRUSH lb = {BS_SOLID, RGB(0, 0, 0), 0};
    HBRUSH brush = CreateSolidBrush(RGB(255, 0, 0));
    SelectObject(mem, brush);
    for (unsigned w = 0; w < 5; ++w)
        for (unsigned j = 0; j < 3; ++j)
            for (unsigned c = 0; c < 3; ++c)
            {
                HPEN pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | joins[j] | caps[c], widths[w], &lb, 0, 0);
                HPEN old = SelectObject(mem, pen);
                for (int f = 0; f < FIGURES; ++f)
                {
                    wsprintfA(what, "widen w%d %s %s f%d", widths[w], jn[j], cn[c], f);
                    BeginPath(mem);
                    figure(f);
                    EndPath(mem);
                    BOOL ok = WidenPath(mem);
                    if (!ok)
                    {
                        addf("%s failed err=%u", what, GetLastError());
                        flush();
                        AbortPath(mem);
                        continue;
                    }
                    dump_path(what);
                    AbortPath(mem);
                }
                /* drawn: the stroke, stroke and fill, the plain polyline */
                if (widths[w] == 3 || widths[w] == 10)
                    for (int f = 0; f < FIGURES; ++f)
                    {
                        clear();
                        BeginPath(mem);
                        figure(f);
                        EndPath(mem);
                        StrokePath(mem);
                        wsprintfA(what, "stroke w%d %s %s f%d", widths[w], jn[j], cn[c], f);
                        dump_pixels(what);
                        clear();
                        BeginPath(mem);
                        figure(f);
                        EndPath(mem);
                        StrokeAndFillPath(mem);
                        wsprintfA(what, "strokefill w%d %s %s f%d", widths[w], jn[j], cn[c], f);
                        dump_pixels(what);
                        clear();
                        figure(f);
                        wsprintfA(what, "direct w%d %s %s f%d", widths[w], jn[j], cn[c], f);
                        dump_pixels(what);
                        BeginPath(mem);
                        figure(f);
                        EndPath(mem);
                        WidenPath(mem);
                        HRGN r = PathToRegion(mem);
                        wsprintfA(what, "widenrgn w%d %s %s f%d", widths[w], jn[j], cn[c], f);
                        region(what, r);
                        if (r)
                            DeleteObject(r);
                    }
                SelectObject(mem, old);
                DeleteObject(pen);
            }
    /* the miter limit */
    HPEN pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_JOIN_MITER | PS_ENDCAP_FLAT, 10, &lb, 0, 0);
    HPEN old = SelectObject(mem, pen);
    static const int limits[] = {1, 2, 4};
    for (unsigned i = 0; i < 3; ++i)
    {
        FLOAT previous;
        SetMiterLimit(mem, (FLOAT)limits[i], &previous);
        for (int f = 0; f < 3; ++f)
        {
            wsprintfA(what, "miter%d f%d", limits[i], f);
            BeginPath(mem);
            figure(f);
            EndPath(mem);
            WidenPath(mem);
            dump_path(what);
            AbortPath(mem);
        }
    }
    SetMiterLimit(mem, 10.0f, 0);
    SelectObject(mem, old);
    DeleteObject(pen);
    /* cosmetic and old wide pens */
    static const int cosmetic[] = {PS_SOLID, PS_DASH, PS_INSIDEFRAME};
    for (unsigned i = 0; i < 3; ++i)
        for (int width = 0; width <= 6; width += 3)
        {
            HPEN p2 = CreatePen(cosmetic[i], width, RGB(0, 0, 0));
            old = SelectObject(mem, p2);
            for (int f = 0; f < FIGURES; ++f)
            {
                wsprintfA(what, "widen-pen%d w%d f%d", cosmetic[i], width, f);
                BeginPath(mem);
                figure(f);
                EndPath(mem);
                if (WidenPath(mem))
                    dump_path(what);
                else
                {
                    addf("%s failed err=%u", what, GetLastError());
                    flush();
                }
                AbortPath(mem);
                clear();
                BeginPath(mem);
                figure(f);
                EndPath(mem);
                StrokePath(mem);
                wsprintfA(what, "stroke-pen%d w%d f%d", cosmetic[i], width, f);
                dump_pixels(what);
                clear();
                figure(f);
                wsprintfA(what, "direct-pen%d w%d f%d", cosmetic[i], width, f);
                dump_pixels(what);
            }
            SelectObject(mem, old);
            DeleteObject(p2);
        }
    /* PathToRegion of plain figures, both fill modes */
    for (int mode = 1; mode <= 2; ++mode)
    {
        SetPolyFillMode(mem, mode);
        for (int f = 0; f < FIGURES; ++f)
        {
            BeginPath(mem);
            figure(f);
            EndPath(mem);
            HRGN r = PathToRegion(mem);
            wsprintfA(what, "pathrgn%d f%d", mode, f);
            region(what, r);
            if (r)
                DeleteObject(r);
        }
    }
    SetPolyFillMode(mem, ALTERNATE);
}

/* ---- metafiles ------------------------------------------------------------ */
static HBITMAP pattern;
static BITMAPINFO *packed;
static void metafile(int number, const char *name, void (*draw)(HDC))
{
    char tag[16];
    wsprintfA(tag, "M%d", number);
    if (skipped(tag))
        return;
    HDC dc = CreateMetaFileA(0);
    if (!dc)
    {
        addf("%s %s no-dc err=%u", tag, name, GetLastError());
        flush();
        return;
    }
    draw(dc);
    HMETAFILE mf = CloseMetaFile(dc);
    if (!mf)
    {
        addf("%s %s close-failed", tag, name);
        flush();
        return;
    }
    UINT size = GetMetaFileBitsEx(mf, 0, 0);
    WORD *w = (WORD *)GlobalAlloc(GMEM_FIXED, size + 16);
    GetMetaFileBitsEx(mf, size, w);
    addf("%s %s bytes=%u", tag, name, size);
    flush();
    /* the header, then one line per record */
    addf(" hdr");
    for (unsigned i = 0; i < 9 && i < size / 2; ++i)
        addf(" %04x", w[i]);
    flush();
    for (unsigned at = 9; at + 3 <= size / 2;)
    {
        DWORD length = w[at] | ((DWORD)w[at + 1] << 16);
        addf(" rec");
        for (DWORD i = 0; i < length && at + i < size / 2 && i < 600; ++i)
            addf(" %04x", w[at + i]);
        flush();
        if (length < 3)
            break;
        at += length;
    }
    GlobalFree(w);
    DeleteMetaFile(mf);
}
static void m_pen(HDC dc)
{
    HPEN p = CreatePen(PS_SOLID, 3, RGB(1, 2, 3));
    SelectObject(dc, p);
    LineTo(dc, 10, 10);
    DeleteObject(p);
}
static void m_pen_dash(HDC dc)
{
    HPEN p = CreatePen(PS_DASH, 0, RGB(0x10, 0x20, 0x30));
    SelectObject(dc, p);
    HPEN q = CreatePen(PS_NULL, 0, 0);
    SelectObject(dc, q);
    SelectObject(dc, GetStockObject(BLACK_PEN));
    DeleteObject(p);
    DeleteObject(q);
}
static void m_pen_ext(HDC dc)
{
    LOGBRUSH lb = {BS_SOLID, RGB(9, 8, 7), 0};
    HPEN p = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_JOIN_BEVEL | PS_ENDCAP_SQUARE, 6, &lb, 0, 0);
    SelectObject(dc, p);
    LineTo(dc, 5, 5);
    DeleteObject(p);
}
static void m_brush(HDC dc)
{
    HBRUSH b = CreateSolidBrush(RGB(4, 5, 6));
    SelectObject(dc, b);
    HBRUSH h = CreateHatchBrush(HS_DIAGCROSS, RGB(7, 8, 9));
    SelectObject(dc, h);
    SelectObject(dc, GetStockObject(NULL_BRUSH));
    DeleteObject(b);
    DeleteObject(h);
}
static void m_brush_pattern(HDC dc)
{
    HBRUSH b = CreatePatternBrush(pattern);
    SelectObject(dc, b);
    DeleteObject(b);
}
static void m_brush_dib(HDC dc)
{
    HBRUSH b = CreateDIBPatternBrushPt(packed, DIB_RGB_COLORS);
    SelectObject(dc, b);
    DeleteObject(b);
}
static void m_font(HDC dc)
{
    HFONT f = CreateFontA(-13, 0, 0, 0, 700, 1, 0, 0, ANSI_CHARSET, 0, 0, 0, FF_SWISS, "Arial");
    SelectObject(dc, f);
    DeleteObject(f);
}
static void m_font_variants(HDC dc)
{
    HFONT f = CreateFontA(20, 8, 900, 450, 400, 0, 1, 1, SYMBOL_CHARSET, OUT_TT_PRECIS, CLIP_LH_ANGLES,
                          PROOF_QUALITY, FIXED_PITCH | FF_MODERN, "Courier New");
    SelectObject(dc, f);
    HFONT g = CreateFontA(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "");
    SelectObject(dc, g);
    SelectObject(dc, GetStockObject(SYSTEM_FONT));
    DeleteObject(f);
    DeleteObject(g);
}
static HRGN two_rects(void)
{
    HRGN r = CreateRectRgn(1, 2, 30, 40), s = CreateRectRgn(20, 30, 50, 60);
    CombineRgn(r, r, s, RGN_OR);
    DeleteObject(s);
    return r;
}
static void m_fillrgn(HDC dc)
{
    HRGN r = two_rects();
    HBRUSH b = CreateSolidBrush(RGB(1, 1, 1));
    FillRgn(dc, r, b);
    DeleteObject(r);
    DeleteObject(b);
}
static void m_framergn(HDC dc)
{
    HRGN r = two_rects();
    HBRUSH b = CreateSolidBrush(RGB(1, 1, 1));
    FrameRgn(dc, r, b, 2, 3);
    DeleteObject(r);
    DeleteObject(b);
}
static void m_invertrgn(HDC dc)
{
    HRGN r = two_rects();
    InvertRgn(dc, r);
    DeleteObject(r);
}
static void m_paintrgn(HDC dc)
{
    HRGN r = two_rects();
    PaintRgn(dc, r);
    DeleteObject(r);
}
static void m_selectcliprgn(HDC dc)
{
    HRGN r = two_rects();
    SelectClipRgn(dc, r);
    SelectClipRgn(dc, 0);
    DeleteObject(r);
}
static void m_selectobject_rgn(HDC dc)
{
    HRGN r = CreateRectRgn(1, 2, 30, 40);
    SelectObject(dc, r);
    DeleteObject(r);
}
static HPALETTE make_palette(void)
{
    struct
    {
        WORD v, n;
        PALETTEENTRY e[4];
    } lp = {0x300, 4, {{1, 2, 3, 0}, {4, 5, 6, PC_RESERVED}, {7, 8, 9, 0}, {10, 11, 12, 0}}};
    return CreatePalette((LOGPALETTE *)&lp);
}
static void m_selectpalette(HDC dc)
{
    HPALETTE p = make_palette();
    SelectPalette(dc, p, FALSE);
    SelectPalette(dc, GetStockObject(DEFAULT_PALETTE), TRUE);
    DeleteObject(p);
}
static void m_realizepalette(HDC dc)
{
    HPALETTE p = make_palette();
    SelectPalette(dc, p, FALSE);
    RealizePalette(dc);
    DeleteObject(p);
}
static void m_animatepalette(HDC dc)
{
    HPALETTE p = make_palette();
    SelectPalette(dc, p, FALSE);
    PALETTEENTRY e[2] = {{20, 21, 22, PC_RESERVED}, {23, 24, 25, 0}};
    AnimatePalette(p, 1, 1, e);
    DeleteObject(p);
}
static void m_setpaletteentries(HDC dc)
{
    HPALETTE p = make_palette();
    SelectPalette(dc, p, FALSE);
    PALETTEENTRY e[2] = {{20, 21, 22, PC_RESERVED}, {23, 24, 25, 0}};
    SetPaletteEntries(p, 2, 2, e);
    DeleteObject(p);
}
static void m_resizepalette(HDC dc)
{
    HPALETTE p = make_palette();
    SelectPalette(dc, p, FALSE);
    ResizePalette(p, 6);
    DeleteObject(p);
}
static const POINT pts[] = {{1, 2}, {3, 4}, {5, 6}, {10, 10}, {20, 10}, {20, 20}, {10, 20}};
static void m_lineto(HDC dc)
{
    MoveToEx(dc, 1, 2, 0);
    LineTo(dc, 3, 4);
}
static void m_polyline(HDC dc) { Polyline(dc, pts, 3); }
static void m_polygon(HDC dc) { Polygon(dc, pts, 3); }
static void m_polypolygon(HDC dc)
{
    INT c[] = {3, 4};
    PolyPolygon(dc, pts, c, 2);
}
static void m_polypolyline(HDC dc)
{
    DWORD c[] = {3, 4};
    PolyPolyline(dc, pts, c, 2);
}
static void m_polybezier(HDC dc)
{
    POINT b[] = {{0, 0}, {5, 9}, {10, 9}, {15, 0}};
    PolyBezier(dc, b, 4);
}
static void m_polylineto(HDC dc) { PolylineTo(dc, pts, 3); }
static void m_rectangle(HDC dc) { Rectangle(dc, 1, 2, 30, 40); }
static void m_roundrect(HDC dc) { RoundRect(dc, 1, 2, 30, 40, 5, 6); }
static void m_ellipse(HDC dc) { Ellipse(dc, 1, 2, 30, 40); }
static void m_arc(HDC dc) { Arc(dc, 1, 2, 30, 40, 5, 6, 7, 8); }
static void m_pie(HDC dc) { Pie(dc, 1, 2, 30, 40, 5, 6, 7, 8); }
static void m_chord(HDC dc) { Chord(dc, 1, 2, 30, 40, 5, 6, 7, 8); }
static void m_setpixel(HDC dc) { SetPixel(dc, 3, 4, RGB(1, 2, 3)); }
static void m_floodfill(HDC dc) { FloodFill(dc, 5, 6, RGB(7, 8, 9)); }
static void m_extfloodfill(HDC dc) { ExtFloodFill(dc, 5, 6, RGB(7, 8, 9), FLOODFILLSURFACE); }
static void m_patblt(HDC dc) { PatBlt(dc, 1, 2, 3, 4, PATINVERT); }
static void m_textout(HDC dc)
{
    TextOutA(dc, 1, 2, "abc", 3);
    TextOutA(dc, 1, 2, "abcd", 4);
}
static void m_exttextout(HDC dc)
{
    RECT r = {1, 2, 30, 40};
    INT dx[] = {5, 6, 7};
    ExtTextOutA(dc, 3, 4, ETO_OPAQUE | ETO_CLIPPED, &r, "xyz", 3, dx);
}
static void m_exttextout_plain(HDC dc) { ExtTextOutA(dc, 3, 4, 0, 0, "xy", 2, 0); }
static void m_exttextout_opaque(HDC dc)
{
    RECT r = {1, 2, 30, 40};
    ExtTextOutA(dc, 3, 4, ETO_OPAQUE, &r, 0, 0, 0);
}
static void m_state(HDC dc)
{
    SetBkColor(dc, RGB(1, 2, 3));
    SetTextColor(dc, RGB(4, 5, 6));
    SetBkMode(dc, TRANSPARENT);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetROP2(dc, R2_XORPEN);
    SetPolyFillMode(dc, WINDING);
    SetStretchBltMode(dc, STRETCH_DELETESCANS);
    SetTextAlign(dc, TA_BASELINE | TA_CENTER);
    SetMapperFlags(dc, 1);
}
static void m_text_spacing(HDC dc)
{
    SetTextCharacterExtra(dc, 2);
    SetTextJustification(dc, 7, 2);
}
static void m_mapping(HDC dc)
{
    SetWindowOrgEx(dc, 1, 2, 0);
    SetWindowExtEx(dc, 3, 4, 0);
    SetViewportOrgEx(dc, 5, 6, 0);
    SetViewportExtEx(dc, 7, 8, 0);
    OffsetWindowOrgEx(dc, 9, 10, 0);
    OffsetViewportOrgEx(dc, 11, 12, 0);
    ScaleWindowExtEx(dc, 1, 2, 3, 4, 0);
    ScaleViewportExtEx(dc, 5, 6, 7, 8, 0);
}
static void m_cliprects(HDC dc)
{
    IntersectClipRect(dc, 1, 2, 3, 4);
    ExcludeClipRect(dc, 5, 6, 7, 8);
    OffsetClipRgn(dc, 9, 10);
}
static void m_savedc(HDC dc)
{
    SaveDC(dc);
    RestoreDC(dc, -1);
}
static void m_escape(HDC dc)
{
    static const char comment[] = "note";
    Escape(dc, MFCOMMENT, 5, comment, 0);
}
static void m_newframe(HDC dc) { Escape(dc, 1 /* NEWFRAME */, 0, 0, 0); }
static HDC source(HBITMAP *b, HBITMAP *o)
{
    HDC src = CreateCompatibleDC(0);
    *b = CreateBitmap(8, 8, 1, 1, 0);
    *o = SelectObject(src, *b);
    PatBlt(src, 0, 0, 8, 8, WHITENESS);
    return src;
}
static void unsource(HDC src, HBITMAP b, HBITMAP o)
{
    SelectObject(src, o);
    DeleteObject(b);
    DeleteDC(src);
}
static void m_bitblt(HDC dc)
{
    HBITMAP b, o;
    HDC src = source(&b, &o);
    BitBlt(dc, 1, 2, 8, 8, src, 0, 0, SRCCOPY);
    unsource(src, b, o);
}
static void m_stretchblt(HDC dc)
{
    HBITMAP b, o;
    HDC src = source(&b, &o);
    StretchBlt(dc, 1, 2, 16, 16, src, 0, 0, 8, 8, SRCCOPY);
    unsource(src, b, o);
}
static void m_bitblt_nosource(HDC dc) { BitBlt(dc, 1, 2, 3, 4, 0, 0, 0, BLACKNESS); }
static void m_stretchdibits(HDC dc)
{
    unsigned char *dib_bits = (unsigned char *)packed + packed->bmiHeader.biSize + 2 * sizeof(RGBQUAD);
    StretchDIBits(dc, 1, 2, 16, 16, 0, 0, 8, 8, dib_bits, packed, DIB_RGB_COLORS, SRCCOPY);
}
static void m_setdibitstodevice(HDC dc)
{
    unsigned char *dib_bits = (unsigned char *)packed + packed->bmiHeader.biSize + 2 * sizeof(RGBQUAD);
    SetDIBitsToDevice(dc, 1, 2, 8, 8, 0, 0, 0, 8, dib_bits, packed, DIB_RGB_COLORS);
}
static void m_delete_selected(HDC dc)
{
    HPEN p = CreatePen(PS_SOLID, 1, RGB(1, 2, 3));
    HBRUSH b = CreateSolidBrush(RGB(4, 5, 6));
    SelectObject(dc, p);
    SelectObject(dc, b);
    SelectObject(dc, GetStockObject(BLACK_PEN));
    DeleteObject(p);
    HPEN p2 = CreatePen(PS_SOLID, 2, RGB(7, 8, 9));
    SelectObject(dc, p2);
    SelectObject(dc, p2);
    DeleteObject(b);
    DeleteObject(p2);
}
static void m_empty(HDC dc) { (void)dc; }
static void m_fillrect(HDC dc)
{
    RECT r = {1, 2, 30, 40};
    FillRect(dc, &r, GetStockObject(GRAY_BRUSH));
}

static void metafiles(void)
{
    pattern = CreateBitmap(8, 8, 1, 1, "\xaa\0\x55\0\xaa\0\x55\0\xaa\0\x55\0\xaa\0\x55\0");
    packed = (BITMAPINFO *)GlobalAlloc(GPTR, sizeof(BITMAPINFOHEADER) + 2 * sizeof(RGBQUAD) + 32);
    packed->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    packed->bmiHeader.biWidth = 8;
    packed->bmiHeader.biHeight = 8;
    packed->bmiHeader.biPlanes = 1;
    packed->bmiHeader.biBitCount = 1;
    packed->bmiColors[1].rgbRed = 255;
    unsigned char *pb = (unsigned char *)packed + sizeof(BITMAPINFOHEADER) + 2 * sizeof(RGBQUAD);
    for (int i = 0; i < 8; ++i)
        pb[i * 4] = (unsigned char)(i & 1 ? 0xaa : 0x55);
    static const struct
    {
        const char *name;
        void (*draw)(HDC);
    } records[] = {
        {"pen", m_pen},
        {"pen-dash-null-stock", m_pen_dash},
        {"pen-ext", m_pen_ext},
        {"brush", m_brush},
        {"brush-pattern", m_brush_pattern},
        {"brush-dib", m_brush_dib},
        {"font", m_font},
        {"font-variants", m_font_variants},
        {"fillrgn", m_fillrgn},
        {"framergn", m_framergn},
        {"invertrgn", m_invertrgn},
        {"paintrgn", m_paintrgn},
        {"selectcliprgn", m_selectcliprgn},
        {"selectobject-rgn", m_selectobject_rgn},
        {"selectpalette", m_selectpalette},
        {"realizepalette", m_realizepalette},
        {"animatepalette", m_animatepalette},
        {"setpaletteentries", m_setpaletteentries},
        {"resizepalette", m_resizepalette},
        {"lineto", m_lineto},
        {"polyline", m_polyline},
        {"polygon", m_polygon},
        {"polypolygon", m_polypolygon},
        {"polypolyline", m_polypolyline},
        {"polybezier", m_polybezier},
        {"polylineto", m_polylineto},
        {"rectangle", m_rectangle},
        {"roundrect", m_roundrect},
        {"ellipse", m_ellipse},
        {"arc", m_arc},
        {"pie", m_pie},
        {"chord", m_chord},
        {"setpixel", m_setpixel},
        {"floodfill", m_floodfill},
        {"extfloodfill", m_extfloodfill},
        {"patblt", m_patblt},
        {"textout", m_textout},
        {"exttextout", m_exttextout},
        {"exttextout-plain", m_exttextout_plain},
        {"exttextout-opaque", m_exttextout_opaque},
        {"state", m_state},
        {"text-spacing", m_text_spacing},
        {"mapping", m_mapping},
        {"cliprects", m_cliprects},
        {"savedc", m_savedc},
        {"escape", m_escape},
        {"newframe", m_newframe},
        {"bitblt", m_bitblt},
        {"stretchblt", m_stretchblt},
        {"bitblt-nosource", m_bitblt_nosource},
        {"stretchdibits", m_stretchdibits},
        {"setdibitstodevice", m_setdibitstodevice},
        {"delete-selected", m_delete_selected},
        {"empty", m_empty},
        {"fillrect", m_fillrect},
    };
    for (unsigned i = 0; i < sizeof records / sizeof records[0]; ++i)
        metafile((int)i + 1, records[i].name, records[i].draw);
}

/* ---- fonts ---------------------------------------------------------------- */
static int CALLBACK font_proc(const LOGFONTA *lf, const TEXTMETRICA *tm, DWORD type, LPARAM kind)
{
    const ENUMLOGFONTA *e = (const ENUMLOGFONTA *)lf;
    addf(" '%s' t=%u lf=%d,%d,%d,%d,%d,%d%d%d,cs%d,%d,%d,%d,%02x", lf->lfFaceName, type, lf->lfHeight, lf->lfWidth,
         lf->lfEscapement, lf->lfOrientation, lf->lfWeight, lf->lfItalic, lf->lfUnderline, lf->lfStrikeOut,
         lf->lfCharSet, lf->lfOutPrecision, lf->lfClipPrecision, lf->lfQuality, lf->lfPitchAndFamily);
    addf(" tm=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%02x,%d", tm->tmHeight, tm->tmAscent,
         tm->tmDescent, tm->tmInternalLeading, tm->tmExternalLeading, tm->tmAveCharWidth, tm->tmMaxCharWidth,
         tm->tmWeight, tm->tmOverhang, tm->tmDigitizedAspectX, tm->tmDigitizedAspectY, (BYTE)tm->tmFirstChar,
         (BYTE)tm->tmLastChar, (BYTE)tm->tmDefaultChar, (BYTE)tm->tmBreakChar, tm->tmItalic, tm->tmUnderlined,
         tm->tmStruckOut, tm->tmPitchAndFamily, tm->tmCharSet);
    if (type & TRUETYPE_FONTTYPE)
    {
        const NEWTEXTMETRICA *n = (const NEWTEXTMETRICA *)tm;
        addf(" ntm=%08x,%u,%u,%u", n->ntmFlags, n->ntmSizeEM, n->ntmCellHeight, n->ntmAvgWidth);
    }
    if (kind)
    {
        char full[LF_FULLFACESIZE + 1], style[LF_FACESIZE + 1];
        memcpy(full, e->elfFullName, LF_FULLFACESIZE);
        full[LF_FULLFACESIZE] = 0;
        memcpy(style, e->elfStyle, LF_FACESIZE);
        style[LF_FACESIZE] = 0;
        addf(" full='%s' style='%s'", full, style);
    }
    flush();
    return 1;
}
static void fonts(void)
{
    HDC screen = GetDC(0);
    static const char *faces[] = {0, "Arial", "Symbol", "System", "MS Sans Serif", "Marlett", "Courier",
                                  "Times New Roman", "Wingdings", "Small Fonts", "Nothing"};
    for (unsigned i = 0; i < sizeof faces / sizeof faces[0]; ++i)
    {
        addf("EnumFontsA %s", faces[i] ? faces[i] : "(null)");
        flush();
        int r = EnumFontsA(screen, faces[i], (FONTENUMPROCA)font_proc, 0);
        addf(" = %d", r);
        flush();
        addf("EnumFontFamiliesA %s", faces[i] ? faces[i] : "(null)");
        flush();
        r = EnumFontFamiliesA(screen, faces[i], (FONTENUMPROCA)font_proc, 1);
        addf(" = %d", r);
        flush();
    }
    LOGFONTA lf;
    memset(&lf, 0, sizeof lf);
    lf.lfCharSet = DEFAULT_CHARSET;
    addf("EnumFontFamiliesExA default");
    flush();
    int r = EnumFontFamiliesExA(screen, &lf, (FONTENUMPROCA)font_proc, 1, 0);
    addf(" = %d", r);
    flush();
    ReleaseDC(0, screen);
}

/* ---- GrayString and DrawState with a procedure ---------------------------- */
static int answer = 1;
static void describe_dc(HDC dc)
{
    BITMAP bm;
    memset(&bm, 0, sizeof bm);
    HGDIOBJ b = GetCurrentObject(dc, OBJ_BITMAP);
    GetObjectA(b, sizeof bm, &bm);
    POINT vo, wo;
    GetViewportOrgEx(dc, &vo);
    GetWindowOrgEx(dc, &wo);
    RECT clip;
    int ct = GetClipBox(dc, &clip);
    addf(" dc=%s,%d bm=%dx%dx%d vo=%d,%d wo=%d,%d clip=%d:%d,%d,%d,%d fg=%06x bg=%06x mode=%d rop=%d",
         dc == mem ? "same" : "other", GetObjectType(dc), bm.bmWidth, bm.bmHeight, bm.bmBitsPixel, vo.x, vo.y,
         wo.x, wo.y, ct, clip.left, clip.top, clip.right, clip.bottom, GetTextColor(dc), GetBkColor(dc),
         GetBkMode(dc), GetROP2(dc));
    addf(" font=%s brush=%s", GetCurrentObject(dc, OBJ_FONT) == GetCurrentObject(mem, OBJ_FONT) ? "same" : "other",
         GetCurrentObject(dc, OBJ_BRUSH) == GetCurrentObject(mem, OBJ_BRUSH) ? "same" : "other");
}
static BOOL CALLBACK gray_proc(HDC dc, LPARAM data, int count)
{
    addf(" gray(data=%x,count=%d", (unsigned)data, count);
    describe_dc(dc);
    addf(")");
    PatBlt(dc, 0, 0, 6, 4, BLACKNESS);
    TextOutA(dc, 2, 1, "Ab", 2);
    return answer;
}
static BOOL CALLBACK state_proc(HDC dc, LPARAM data, WPARAM word, int cx, int cy)
{
    addf(" state(data=%x,word=%x,cx=%d,cy=%d", (unsigned)data, (unsigned)word, cx, cy);
    describe_dc(dc);
    addf(")");
    PatBlt(dc, 0, 0, 6, 4, BLACKNESS);
    TextOutA(dc, 2, 1, "Ab", 2);
    return answer;
}
static void gray(void)
{
    char what[96];
    if (!mem)
        make_dib();
    SelectObject(mem, GetStockObject(DEFAULT_GUI_FONT));
    SetTextColor(mem, RGB(0, 0, 255));
    SetBkColor(mem, RGB(0, 255, 0));
    HBRUSH red = CreateSolidBrush(RGB(255, 0, 0));
    SelectObject(mem, red);
    static const struct
    {
        HBRUSH brush;
        int count, cx, cy, answer;
    } gs[] = {{0, 5, 30, 12, 1}, {0, 5, 0, 0, 1}, {0, 0, 0, 0, 1}, {0, 2, 30, 12, 0}, {(HBRUSH)1, 5, 30, 12, 1},
              {(HBRUSH)2, 5, 30, 12, 1}, {0, -1, 30, 12, 1}};
    for (unsigned i = 0; i < sizeof gs / sizeof gs[0]; ++i)
    {
        HBRUSH b = gs[i].brush == (HBRUSH)1 ? GetStockObject(BLACK_BRUSH) : gs[i].brush == (HBRUSH)2 ? red : 0;
        clear();
        answer = gs[i].answer;
        addf("GrayString%u", i);
        BOOL r = GrayStringA(mem, b, gray_proc, 0x1234, gs[i].count, 10, 10, gs[i].cx, gs[i].cy);
        addf(" = %d", r);
        flush();
        wsprintfA(what, "GrayString%u-pixels", i);
        dump_pixels(what);
    }
    clear();
    addf("GrayString-text");
    BOOL r = GrayStringA(mem, 0, 0, (LPARAM) "Gray", 4, 10, 10, 0, 0);
    addf(" = %d", r);
    flush();
    dump_pixels("GrayString-text-pixels");
    static const struct
    {
        UINT flags;
        int cx, cy, answer, brush;
    } ds[] = {{DST_COMPLEX, 30, 12, 1, 0},
              {DST_COMPLEX | DSS_DISABLED, 30, 12, 1, 0},
              {DST_COMPLEX | DSS_UNION, 30, 12, 1, 0},
              {DST_COMPLEX | DSS_MONO, 30, 12, 1, 1},
              {DST_COMPLEX | DSS_MONO, 30, 12, 1, 0},
              {DST_COMPLEX, 0, 0, 1, 0},
              {DST_COMPLEX | DSS_DEFAULT, 30, 12, 1, 0},
              {DST_COMPLEX, 30, 12, 0, 0},
              {DST_COMPLEX | DSS_DISABLED, 30, 12, 0, 0},
              {DST_COMPLEX | 0x8000 /* DSS_RIGHT */, 30, 12, 1, 0},
              {DST_COMPLEX | DSS_DISABLED | DSS_MONO, 30, 12, 1, 1}};
    for (unsigned i = 0; i < sizeof ds / sizeof ds[0]; ++i)
    {
        clear();
        answer = ds[i].answer;
        addf("DrawState%u", i);
        r = DrawStateA(mem, ds[i].brush ? red : 0, state_proc, 0x5678, 7, 10, 10, ds[i].cx, ds[i].cy, ds[i].flags);
        addf(" = %d", r);
        flush();
        wsprintfA(what, "DrawState%u-pixels", i);
        dump_pixels(what);
    }
    clear();
    r = DrawStateA(mem, 0, 0, 0x5678, 7, 10, 10, 30, 12, DST_COMPLEX);
    addf("DrawState-noproc = %d err=%u", r, GetLastError());
    flush();
    dump_pixels("DrawState-noproc-pixels");
    SelectObject(mem, GetStockObject(SYSTEM_FONT));
    SelectObject(mem, GetStockObject(WHITE_BRUSH));
    DeleteObject(red);
}

/* ---- SetMagicColors --------------------------------------------------------- */
typedef BOOL(WINAPI *MagicColors)(HDC, COLORREF, UINT);
static void palette_line(HDC dc, const char *what)
{
    PALETTEENTRY e[256];
    UINT n = GetSystemPaletteEntries(dc, 0, 256, e);
    addf("%s n=%u", what, n);
    for (UINT i = 0; i < n; ++i)
        if (i < 12 || i > 243)
            addf(" %u:%02x%02x%02x%02x", i, e[i].peRed, e[i].peGreen, e[i].peBlue, e[i].peFlags);
    flush();
}
static void magic(void)
{
    MagicColors set = (MagicColors)GetProcAddress(GetModuleHandleA("GDI32"), "SetMagicColors");
    HDC screen = GetDC(0);
    addf("display bits=%d planes=%d raster=%x sizepal=%d reserved=%d", GetDeviceCaps(screen, BITSPIXEL),
         GetDeviceCaps(screen, PLANES), GetDeviceCaps(screen, RASTERCAPS), GetDeviceCaps(screen, SIZEPALETTE),
         GetDeviceCaps(screen, NUMRESERVED));
    flush();
    if (!set)
    {
        addf("no SetMagicColors");
        flush();
        ReleaseDC(0, screen);
        return;
    }
    SetLastError(0);
    addf("magic screen = %d err=%u", set(screen, RGB(10, 20, 30), 8), GetLastError());
    flush();
    addf("magic bad-dc = %d err=%u", set((HDC)0x1234, RGB(10, 20, 30), 8), GetLastError());
    flush();
    if (!mem)
        make_dib();
    addf("magic dib = %d", set(mem, RGB(10, 20, 30), 8));
    flush();
    ReleaseDC(0, screen);
    DEVMODEA mode;
    memset(&mode, 0, sizeof mode);
    mode.dmSize = sizeof mode;
    EnumDisplaySettingsA(0, ENUM_CURRENT_SETTINGS, &mode);
    const DWORD bits = mode.dmBitsPerPel;
    if (bits != 8)
    {
        mode.dmBitsPerPel = 8;
        mode.dmFields = DM_BITSPERPEL;
        LONG c = ChangeDisplaySettingsA(&mode, 0);
        addf("to 8 bits = %d", c);
        flush();
        if (c != DISP_CHANGE_SUCCESSFUL)
            return;
        Sleep(2000);
    }
    screen = GetDC(0);
    addf("display bits=%d raster=%x sizepal=%d reserved=%d", GetDeviceCaps(screen, BITSPIXEL),
         GetDeviceCaps(screen, RASTERCAPS), GetDeviceCaps(screen, SIZEPALETTE), GetDeviceCaps(screen, NUMRESERVED));
    flush();
    palette_line(screen, "system before");
    static const struct
    {
        COLORREF c;
        UINT index;
    } cases[] = {{RGB(10, 20, 30), 8}, {RGB(40, 50, 60), 9}, {RGB(70, 80, 90), 246}, {RGB(100, 110, 120), 247},
                 {RGB(1, 2, 3), 10}, {RGB(4, 5, 6), 0}, {RGB(7, 8, 9), 255}, {RGB(11, 12, 13), 300},
                 {0x01020304, 8}};
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i)
    {
        SetLastError(0);
        BOOL r = set(screen, cases[i].c, cases[i].index);
        char what[64];
        wsprintfA(what, "magic %06x at %u = %d err=%u;", cases[i].c, cases[i].index, r, GetLastError());
        palette_line(screen, what);
        COLORREF n = GetNearestColor(screen, cases[i].c);
        addf(" nearest=%06x", n);
        flush();
    }
    ReleaseDC(0, screen);
    if (bits != 8)
    {
        mode.dmBitsPerPel = bits;
        addf("back = %d", ChangeDisplaySettingsA(&mode, 0));
        flush();
    }
}

void WINAPI mainCRTStartup(void)
{
    HANDLE s = CreateFileA("C:\\MEAS\\SKIP.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (s != INVALID_HANDLE_VALUE)
    {
        DWORD n = 0;
        ReadFile(s, skip, sizeof skip - 1, &n, 0);
        skip[n] = 0;
        CloseHandle(s);
    }
    CreateDirectoryA("C:\\MEAS", 0);
    out = CreateFileA("C:\\MEAS\\GDICMP.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    raw("GDICMP start\r\n");
    struct
    {
        const char *tag;
        void (*run)(void);
    } sections[] = {{"R", regions}, {"D", drawing}, {"P", paths}, {"M", metafiles},
                    {"F", fonts},   {"G", gray},    {"C", magic}};
    for (unsigned i = 0; i < sizeof sections / sizeof sections[0]; ++i)
    {
        if (skipped(sections[i].tag))
            continue;
        addf("== %s", sections[i].tag);
        flush();
        sections[i].run();
        FlushFileBuffers(out);
        section(sections[i].tag);
    }
    CloseHandle(out);
    raw("MEASURE_DONE\r\n");
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
