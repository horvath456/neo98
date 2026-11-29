/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where GDI puts the glyphs of a TrueType font (tools/test_text_metrics_host.py).

   TXTMET.EXE realizes Arial, Times New Roman and Courier New at every em
   (negative lfHeight) and every cell height (positive lfHeight) from 6 to 50
   pixels and writes for each, one line:

     tm FACE HEIGHT h=H a=A d=D il=I el=E av=V mx=M H=T,B g=G A=C base=S box=F,L ggo=Y,N ink=X

   the TEXTMETRIC (height, ascent, descent, internal and external leading,
   average and largest width); the first and last row of ink of "H" drawn
   with TA_TOP, the last row of "g" and the first of A with a ring
   (C5h), all relative to the reference point; the first row of "H" drawn
   with TA_BASELINE, relative to the baseline; the first and last row an
   opaque "H" fills with its background; the glyph origin and the black box
   height of "H" from GetGlyphOutline (GGO_METRICS); and a hash of every
   pixel of "Hg" plus A ring drawn with TA_TOP, so that two systems can be
   compared pixel for pixel.

   Then the same with "Smooth edges of screen fonts" on (SPI_SETFONTSMOOTHING,
   given back at the end): for Arial at the ems of 6 to 40 and a few cell
   heights, black on white and red on blue,

     smooth FACE HEIGHT COLOURS grey=N levels=L ink=X

   the number of pixels that are neither colour, the number of colours seen,
   and the hash of the picture; and for Arial at an em of 24 every colour
   that occurs with its count ("shade C=N ...").

   The pictures are drawn into a DIB section of 32 bits and, for the smoothed
   text, onto the screen as well (a window of its own), since USER and the
   display driver decide there. C:\TXTMET.TXT (and COM1, when it opens) gets
   the lines; the last on COM1 is MEASURE_DONE. */
#include <windows.h>
#include <stdarg.h>

#ifndef SPI_GETFONTSMOOTHING
#define SPI_GETFONTSMOOTHING 0x004A
#define SPI_SETFONTSMOOTHING 0x004B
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

enum { Width = 200, Height = 160, Top = 40, Base = 110 };
static HDC memory;
static HBITMAP section;
static DWORD *bits;

static void clear(DWORD colour)
{
    int i;
    for (i = 0; i < Width * Height; ++i)
        bits[i] = colour;
}
static DWORD pixel(int x, int y) { return bits[y * Width + x] & 0xffffff; }
/* The first or last row (relative to at) that has a pixel other than the
   background, or -999. */
static int row_of(DWORD background, int at, int last)
{
    int x, y, found = -999;
    for (y = 0; y < Height; ++y)
        for (x = 0; x < Width; ++x)
            if (pixel(x, y) != background)
            {
                if (!last)
                    return y - at;
                found = y - at;
                break;
            }
    return found;
}
static DWORD hash(DWORD background)
{
    DWORD h = 2166136261u;
    int x, y;
    for (y = 0; y < Height; ++y)
        for (x = 0; x < Width; ++x)
        {
            const DWORD p = pixel(x, y);
            if (p != background)
            {
                h = (h ^ (DWORD)(y * Width + x)) * 16777619u;
                h = (h ^ p) * 16777619u;
            }
        }
    return h;
}
/* GDI keeps a realized font for a LOGFONT it has seen; each phase of the
   smoothing asks with a precision or quality of its own, so that every
   phase realizes its fonts afresh. */
static int precision = OUT_DEFAULT_PRECIS, quality = DEFAULT_QUALITY;
static HFONT make(const char *face, int height)
{
    return CreateFontA(height, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, precision, CLIP_DEFAULT_PRECIS, quality,
                       DEFAULT_PITCH, face);
}
static void draw(const char *text, int y, UINT align, int opaque, COLORREF ink, COLORREF paper)
{
    SetTextAlign(memory, align);
    SetBkMode(memory, opaque ? OPAQUE : TRANSPARENT);
    SetTextColor(memory, ink);
    SetBkColor(memory, paper);
    TextOutA(memory, 20, y, text, lstrlenA(text));
    GdiFlush();
}

static void metrics(const char *face, int height)
{
    HFONT font = make(face, height), old = SelectObject(memory, font);
    TEXTMETRICA tm;
    GLYPHMETRICS gm;
    MAT2 identity = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    int h0, h1, g, a, base, b0, b1;
    DWORD ink;
    GetTextMetricsA(memory, &tm);
    if (GetGlyphOutlineA(memory, 'H', GGO_METRICS, &gm, 0, 0, &identity) == GDI_ERROR)
        gm.gmptGlyphOrigin.y = gm.gmBlackBoxY = -1;
    clear(0xffffff);
    draw("H", Top, TA_TOP, 0, 0, 0xffffff);
    h0 = row_of(0xffffff, Top, 0);
    h1 = row_of(0xffffff, Top, 1);
    clear(0xffffff);
    draw("g", Top, TA_TOP, 0, 0, 0xffffff);
    g = row_of(0xffffff, Top, 1);
    clear(0xffffff);
    draw("\xc5", Top, TA_TOP, 0, 0, 0xffffff);
    a = row_of(0xffffff, Top, 0);
    clear(0xffffff);
    draw("H", Base, TA_BASELINE, 0, 0, 0xffffff);
    base = row_of(0xffffff, Base, 0);
    clear(0xffffff);
    draw(" ", Top, TA_TOP, 1, 0, 0x000000);
    b0 = row_of(0xffffff, Top, 0);
    b1 = row_of(0xffffff, Top, 1);
    clear(0xffffff);
    draw("Hg\xc5", Top, TA_TOP, 0, 0, 0xffffff);
    ink = hash(0xffffff);
    say("tm %s %d h=%d a=%d d=%d il=%d el=%d av=%d mx=%d H=%d,%d g=%d A=%d base=%d box=%d,%d ggo=%d,%d ink=%08x",
        face, height, tm.tmHeight, tm.tmAscent, tm.tmDescent, tm.tmInternalLeading, tm.tmExternalLeading,
        tm.tmAveCharWidth, tm.tmMaxCharWidth, h0, h1, g, a, base, b0, b1, (int)gm.gmptGlyphOrigin.y,
        (int)gm.gmBlackBoxY, ink);
    SelectObject(memory, old);
    DeleteObject(font);
}

/* The colours of a picture: how many pixels are neither colour, how many
   colours there are. */
static void census(DWORD ink, DWORD paper, int *grey, int *levels)
{
    DWORD seen[64];
    int count = 0, i, x, y;
    *grey = 0;
    for (y = 0; y < Height; ++y)
        for (x = 0; x < Width; ++x)
        {
            const DWORD p = pixel(x, y);
            if (p != ink && p != paper)
                ++*grey;
            for (i = 0; i < count && seen[i] != p; ++i)
                ;
            if (i == count && count < 64)
                seen[count++] = p;
        }
    *levels = count;
}
static void shades(const char *where)
{
    DWORD seen[64], counts[64];
    int count = 0, i, x, y;
    char line[600], part[40];
    for (y = 0; y < Height; ++y)
        for (x = 0; x < Width; ++x)
        {
            const DWORD p = pixel(x, y);
            for (i = 0; i < count && seen[i] != p; ++i)
                ;
            if (i == count && count < 64)
            {
                seen[count] = p;
                counts[count++] = 0;
            }
            if (i < 64)
                ++counts[i];
        }
    wsprintfA(line, "shade %s", where);
    for (i = 0; i < count && lstrlenA(line) < 560; ++i)
    {
        wsprintfA(part, " %06x=%d", seen[i], counts[i]);
        lstrcatA(line, part);
    }
    say("%s", line);
}
/* The picture of the glyph of "a" of Arial at an em of 24, black on white,
   as rows of levels 0 (paper) .. F (ink), so that the grey scale can be read. */
static void picture(const char *where)
{
    int x, y, x0 = Width, x1 = -1, y0 = Height, y1 = -1;
    char line[2 * Width + 64];
    for (y = 0; y < Height; ++y)
        for (x = 0; x < Width; ++x)
            if (pixel(x, y) != 0xffffff)
            {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    for (y = y0; y <= y1 && y1 >= 0; ++y)
    {
        int n = wsprintfA(line, "glyph %s %d ", where, y - Top);
        for (x = x0; x <= x1; ++x)
        {
            const DWORD p = pixel(x, y);
            n += wsprintfA(line + n, "%02x", (int)(p & 0xff));
        }
        say("%s", line);
    }
}

static HWND window;
static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    return DefWindowProcA(w, m, wp, lp);
}
/* The same text on the screen: drawn into the window and read back. */
static void screen(const char *face, int height, COLORREF ink, COLORREF paper)
{
    HDC dc = GetDC(window);
    HFONT font = make(face, height), old = SelectObject(dc, font);
    HBRUSH brush = CreateSolidBrush(paper);
    RECT r = {0, 0, Width, Height};
    int x, y;
    FillRect(dc, &r, brush);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    SetTextAlign(dc, TA_TOP);
    TextOutA(dc, 20, Top, "Hamburg", 7);
    GdiFlush();
    for (y = 0; y < Height; ++y)
        for (x = 0; x < Width; ++x)
        {
            const COLORREF c = GetPixel(dc, x, y);
            bits[y * Width + x] = (GetRValue(c) << 16) | (GetGValue(c) << 8) | GetBValue(c);
        }
    SelectObject(dc, old);
    DeleteObject(font);
    DeleteObject(brush);
    ReleaseDC(window, dc);
}
static void smooth(const char *face, int height, int on_screen, COLORREF ink, COLORREF paper, const char *name)
{
    const DWORD ink_rgb = (GetRValue(ink) << 16) | (GetGValue(ink) << 8) | GetBValue(ink);
    const DWORD paper_rgb = (GetRValue(paper) << 16) | (GetGValue(paper) << 8) | GetBValue(paper);
    int grey, levels;
    if (on_screen)
        screen(face, height, ink, paper);
    else
    {
        HFONT font = make(face, height), old = SelectObject(memory, font);
        clear(paper_rgb);
        draw("Hamburg", Top, TA_TOP, 0, ink, paper);
        SelectObject(memory, old);
        DeleteObject(font);
    }
    census(ink_rgb, paper_rgb, &grey, &levels);
    say("smooth %s %d %s %s grey=%d levels=%d ink=%08x", face, height, on_screen ? "screen" : "dib", name, grey, levels,
        hash(paper_rgb));
}

static void smoothing_pass(int depth)
{
    int i, h;
    for (i = 0; i < 4; ++i)
    {
        /* off; on; on with NONANTIALIASED_QUALITY; off with ANTIALIASED_QUALITY */
        static const char *const states[] = {"off", "on", "on-nonantialiased", "off-antialiased"};
        static const int switches[] = {0, 1, 1, 0}, precisions[] = {OUT_TT_PRECIS, OUT_TT_ONLY_PRECIS, OUT_TT_PRECIS,
                                                                    OUT_TT_PRECIS};
        static const int qualities[] = {DEFAULT_QUALITY, DEFAULT_QUALITY, 3, 4};
        const char *state = states[i];
        BOOL now = FALSE;
        precision = precisions[i];
        quality = qualities[i];
        SystemParametersInfoA(SPI_SETFONTSMOOTHING, switches[i], 0, 0);
        SystemParametersInfoA(SPI_GETFONTSMOOTHING, 0, &now, 0);
        say("smoothing %s depth=%d answer=%d", state, depth, now);
        for (h = 6; h <= 40; ++h)
        {
            smooth("Arial", -h, 0, RGB(0, 0, 0), RGB(255, 255, 255), "black");
            smooth("Arial", -h, 1, RGB(0, 0, 0), RGB(255, 255, 255), "black");
        }
        for (h = 0; h < 6; ++h)
        {
            static const int heights[] = {-12, -16, -18, -24, -32, 24};
            smooth("Times New Roman", heights[h], 1, RGB(0, 0, 0), RGB(255, 255, 255), "black");
            smooth("Courier New", heights[h], 1, RGB(0, 0, 0), RGB(255, 255, 255), "black");
            smooth("Arial", heights[h], 1, RGB(255, 0, 0), RGB(0, 0, 255), "red-blue");
            smooth("Arial", heights[h], 0, RGB(255, 0, 0), RGB(0, 0, 255), "red-blue");
        }
        {
            char where[60];
            HFONT font;
            HGDIOBJ old;
            screen("Arial", -24, RGB(0, 0, 0), RGB(255, 255, 255));
            wsprintfA(where, "%s screen black", state);
            shades(where);
            if (i == 1)
                picture("screen");
            screen("Arial", -24, RGB(255, 0, 0), RGB(0, 0, 255));
            wsprintfA(where, "%s screen red-blue", state);
            shades(where);
            screen("Arial", -24, RGB(0, 128, 0), RGB(255, 255, 0));
            wsprintfA(where, "%s screen green-yellow", state);
            shades(where);
            font = make("Arial", -24);
            old = SelectObject(memory, font);
            clear(0xffffff);
            draw("Hamburg", Top, TA_TOP, 0, 0, 0xffffff);
            SelectObject(memory, old);
            DeleteObject(font);
            wsprintfA(where, "%s dib black", state);
            shades(where);
            if (i == 1)
                picture("dib");
        }
    }
}

void mainCRTStartup(void)
{
    static const char *const faces[] = {"Arial", "Times New Roman", "Courier New"};
    BITMAPINFO bi;
    WNDCLASSA wc;
    BOOL was = FALSE;
    HDC screen_dc;
    int f, h, d;
    out = CreateFileA("C:\\TXTMET.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    screen_dc = GetDC(0);
    say("screen bits=%d logpixels=%d", GetDeviceCaps(screen_dc, BITSPIXEL) * GetDeviceCaps(screen_dc, PLANES),
        GetDeviceCaps(screen_dc, LOGPIXELSY));
    ReleaseDC(0, screen_dc);
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = Width;
    bi.bmiHeader.biHeight = -Height;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    memory = CreateCompatibleDC(0);
    section = CreateDIBSection(memory, &bi, DIB_RGB_COLORS, (void **)&bits, 0, 0);
    SelectObject(memory, section);
    SystemParametersInfoA(SPI_GETFONTSMOOTHING, 0, &was, 0);
    SystemParametersInfoA(SPI_SETFONTSMOOTHING, FALSE, 0, 0);
    precision = OUT_DEFAULT_PRECIS;
    quality = DEFAULT_QUALITY;
    for (f = 0; f < 3; ++f)
        for (h = 6; h <= 50; ++h)
        {
            metrics(faces[f], -h);
            metrics(faces[f], h);
        }
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = procedure;
    wc.hInstance = GetModuleHandleA(0);
    wc.lpszClassName = "TxtMet";
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    RegisterClassA(&wc);
    window = CreateWindowExA(WS_EX_TOPMOST, "TxtMet", "", WS_POPUP | WS_VISIBLE, 0, 0, Width, Height, 0, 0,
                             wc.hInstance, 0);
    UpdateWindow(window);
    smoothing_pass(0);
    for (d = 0; d < 3; ++d)
    {
        static const int depths[] = {16, 24, 32};
        DEVMODEA mode;
        LONG answer;
        ZeroMemory(&mode, sizeof mode);
        mode.dmSize = sizeof mode;
        mode.dmBitsPerPel = depths[d];
        mode.dmFields = DM_BITSPERPEL;
        answer = ChangeDisplaySettingsA(&mode, 0);
        screen_dc = GetDC(0);
        say("depth %d change=%ld bits=%d", depths[d], answer,
            GetDeviceCaps(screen_dc, BITSPIXEL) * GetDeviceCaps(screen_dc, PLANES));
        ReleaseDC(0, screen_dc);
        if (answer == DISP_CHANGE_SUCCESSFUL)
        {
            Sleep(1500);
            smoothing_pass(depths[d]);
        }
    }
    ChangeDisplaySettingsA(0, 0);
    SystemParametersInfoA(SPI_SETFONTSMOOTHING, was, 0, 0);
    DestroyWindow(window);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
