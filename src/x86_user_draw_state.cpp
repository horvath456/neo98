// SPDX-License-Identifier: GPL-2.0-or-later
// USER32 DrawStateA, GrayStringA and the tabbed text pair. All four are word
// thunks of USER.EXE, and all four do their work with nothing but public GDI
// calls, so they stay out of the GDI files: DrawState paints into a
// monochrome bitmap and folds it onto the target with two raster operations,
// and the tabbed text routines need the average character width that
// GetTextMetrics already reports.
#include "x86_app.h"
#include <string.h>
namespace X86 {
namespace {
// DrawState flags. USER reads the low three bits as the type and
// turns the pattern bits into the internal "go through the monochrome
// bitmap" bit 80h.
constexpr unsigned TypeMask = 7;
constexpr unsigned TypeComplex = 0, TypeText = 1, TypePrefixText = 2;
constexpr unsigned TypeIcon = 3, TypeBitmap = 4;
constexpr unsigned CallbackBit = 8;      // a callback replaces the type
constexpr unsigned StateUnion = 0x10, StateDisabled = 0x20, StateDefault = 0x40;
constexpr unsigned StateMono = 0x80, StateShadowOnly = 0x100, StateRight = 0x8000;
constexpr unsigned PatternBits = 0x170;  //
// The two raster operations of the technique. ORs the gray pattern
// into the monochrome image, so every second pixel turns into background, and
// folds that image onto the target through the foreground brush.
constexpr unsigned RopWhiteness = 0x00ff0062, RopPatternOr = 0x00fa0089;
constexpr unsigned RopMaskThroughBrush = 0x00b8074a;
// COLOR_3DSHADOW and COLOR_3DHILIGHT, the two brushes and Windows 98 take
// for the embossed look of a disabled item.
constexpr unsigned ColorShadow = 16, ColorHilight = 20;
} // namespace

// The monochrome image becomes foreground where it is black: USER sets the
// target's text colour to black and its background to white around the
// blit, which turn the image's two values into the target's format, the
// brush (none: the target's own) supplies the colour, and 00B8074Ah is
// PSDPxax: the brush where the image is black, the target where it is white.
// On a target with a palette the operation works on the indices, as GDI's.
bool Application::DrawStateBlit(unsigned hdc, unsigned brush, unsigned mono,
                                int x, int y, int cx, int cy)
{
    const unsigned old_text = Gdi::SetTextColor(hdc, 0);
    const unsigned old_background = Gdi::SetBkColor(hdc, 0xffffff);
    const unsigned old_brush = brush ? Gdi::SelectObject(hdc, brush) : 0;
    const bool drawn = Gdi::BitBlt(hdc, x, y, cx, cy, mono, 0, 0, RopMaskThroughBrush);
    if (brush) Gdi::SelectObject(hdc, old_brush);
    Gdi::SetTextColor(hdc, old_text);
    Gdi::SetBkColor(hdc, old_background);
    return drawn;
}

// Windows 98 keeps one 50 percent pattern brush in USER data 0AC8h. NEO98 builds
// the same eight by eight checkerboard for the one blit that needs it and
// gives it back afterwards, so nothing of it outlives the call.
unsigned Application::HalftoneBrush(unsigned &pattern)
{
    // USER's rows: 55h, then AAh (55h shifted by the row's lowest bit).
    const unsigned char bits[16] = {0x55, 0, 0xaa, 0, 0x55, 0, 0xaa, 0,
                                    0x55, 0, 0xaa, 0, 0x55, 0, 0xaa, 0};
    const unsigned memory = Allocate(sizeof bits);
    if (!memory) return 0;
    Store(memory, bits, sizeof bits);
    const unsigned arguments[] = {8, 8, 1, 1, memory};
    pattern = GdiApi("CreateBitmap", arguments);
    Free(memory);
    if (!pattern) return 0;
    const unsigned brush = Gdi::CreatePatternBrush(pattern);
    if (!brush) { Api("DeleteObject", &pattern); pattern = 0; }
    return brush;
}

unsigned Application::DrawStateApi(ApiName name, const unsigned *a)
{
    // USER is the whole of GrayString: it pushes 19h as the tenth
    // argument and jumps into DrawState. 19h is DST_TEXT, the callback bit and
    // DSS_UNION, so a null callback draws the text itself, a callback takes
    // over, and either way the result goes through the gray pattern.
    unsigned widened[10];
    if (API_IS(name, "GrayStringA"))
    {
        for (unsigned i = 0; i < 9; ++i) widened[i] = a[i];
        widened[9] = 0x19;
        a = widened;
    }
    const unsigned hdc = a[0], brush = a[1], callback = a[2], data = a[3];
    unsigned parameter = a[4], flags = a[9];
    int x = int(a[5]), y = int(a[6]), cx = int(a[7]), cy = int(a[8]);
    if (!Gdi::ValidDC(hdc)) { last_error = 1400; return 0; }
    // Any of the pattern bits routes the drawing through the
    // monochrome bitmap, because only there do the two raster operations work.
    if (flags & PatternBits) flags |= StateMono;
    unsigned type = flags & TypeMask;
    if (type > 5) return 0;                       //
    Gdi::SIZE extent = {0, 0};
    const char *text = nullptr;
    if (type == TypeText || type == TypePrefixText)
    {
        // a length of zero means the caller passed a C string. With an
        // output procedure lData is the procedure's own, and USER reads it
        // as a string only for a missing length or extent; Windows 98 then
        // measures whatever lies there, Neo98 an empty string where nothing
        // can be read.
        const bool own = (flags & CallbackBit) && callback;
        if (!own || ((!parameter || !cx || !cy) && data && virtual_memory.Access(data, 1, false)))
            text = ReadString(data);
        if (!text && own)
            text = "";
        if (!text) { last_error = 87; return 0; }
        if (!parameter) parameter = unsigned(strlen(text));
        // a missing extent comes from the text itself.
        if (!cx || !cy)
        {
            if (!Gdi::GetTextExtentPoint32A(hdc, text, int(parameter), &extent)) return 0;
            if (!cx) cx = extent.cx;
            if (!cy) cy = extent.cy;
        }
        // with the callback bit set and a callback present the type
        // becomes DST_COMPLEX and the caller draws.
        if ((flags & CallbackBit) && callback) type = TypeComplex;
    }
    else if (type == TypeIcon || type == TypeBitmap)
    {
        // and Windows 98 take the object out of lData and ask it for the
        // extent the caller left at zero.
        parameter = data;
        if (!parameter) return 0;
        if (!cx || !cy)
        {
            unsigned width = 0, height = 0;
            if (type == TypeIcon)
            {
                auto *icon = FindIcon(parameter);
                if (!icon || !icon->data) { last_error = 6; return 0; }
                width = icon->data->width;
                height = icon->data->height;
            }
            else
            {
                unsigned bitmap[6] = {};
                if (!Gdi::BitmapInfo(parameter, bitmap)) { last_error = 6; return 0; }
                width = bitmap[1];
                height = bitmap[2];
            }
            if (!cx) cx = int(width);
            if (!cy) cy = int(height);
        }
    }
    else if (type == TypeComplex && !callback)
    {
        last_error = 87;                          // measured
        return 0;
    }
    else if (type == 5)
        return 0;                                 // no public form reaches it
    // without an extent there is nothing to draw unless the callback
    // measures for itself.
    if ((!cx || !cy) && !(flags & CallbackBit)) return 1;
    auto draw = [&](unsigned target, int at_x, int at_y) -> unsigned {
        switch (type)
        {
        case TypeComplex:
        {
            // The procedure draws at (0, 0); on the target itself USER has
            // moved the viewport origin to (x, y) (measured).
            const unsigned arguments[] = {target, data, parameter,
                                          unsigned(cx), unsigned(cy)};
            return Call(callback, arguments, 5);
        }
        case TypeText:
        case TypePrefixText:
        {
            int offset = 0;
            // DSS_RIGHT puts the text at the right edge of the box.
            if (flags & StateRight)
            {
                if (!extent.cx)
                    Gdi::GetTextExtentPoint32A(target, text, int(parameter), &extent);
                offset = cx - extent.cx;
            }
            if (type == TypePrefixText)
            {
                // The prefix form uses DrawText.
                Gdi::RECT box = {at_x + offset, at_y, at_x + cx, at_y + cy};
                unsigned rect = Allocate(16);
                if (!rect) return 0;
                const int values[4] = {box.left, box.top, box.right, box.bottom};
                Store(rect, values, 16);
                const unsigned arguments[] = {target, data, parameter, rect, 0};
                const unsigned drawn = Api("DrawTextA", arguments);
                Free(rect);
                return drawn;
            }
            return Gdi::TextOutA(target, at_x + offset, at_y, text, int(parameter)) ? 1u : 0u;
        }
        case TypeIcon:
        {
            const unsigned arguments[] = {target, unsigned(at_x), unsigned(at_y), parameter};
            return Api("DrawIcon", arguments);
        }
        default:
        {
            // Windows 98 selects the bitmap into a memory DC and copies it over.
            const unsigned memory = Gdi::CreateCompatibleDC(target);
            if (!memory) return 0;
            const unsigned keep = Gdi::SelectObject(memory, parameter);
            const bool copied = Gdi::BitBlt(target, at_x, at_y, cx, cy, memory, 0, 0, 0x00cc0020);
            Gdi::SelectObject(memory, keep);
            Gdi::DeleteDC(memory);
            return copied ? 1u : 0u;
        }
        }
    };
    // Without a pattern the item goes onto the target with the viewport
    // origin moved by (x, y) in device units, and the item is drawn at
    // (0, 0); the answer is TRUE whatever the drawing answered (USER.EXE,
    // and measured for DST_COMPLEX).
    if (!(flags & StateMono))
    {
        const unsigned move[] = {hdc, unsigned(x), unsigned(y), 0};
        const unsigned back[] = {hdc, unsigned(-x), unsigned(-y), 0};
        GdiApi("OffsetViewportOrgEx", move);
        draw(hdc, 0, 0);
        GdiApi("OffsetViewportOrgEx", back);
        return 1;
    }
    // Through a pattern USER draws the item into its own monochrome DC: a
    // bitmap it makes at its start 40 average characters of the system font
    // wide and two pixels higher than the font (320 by 18 at 96 dots per
    // inch), and makes larger, never smaller, for an item that does not fit
    // with one column to spare. When the larger one cannot be made the item
    // is cut to the bitmap. The whole bitmap is cleared to white first, the
    // DC gets the target's character extra and, for text and DST_COMPLEX,
    // its font; black text on white, opaque. Windows keeps one such DC for
    // the system; Neo98 one per process.
    if (!GrayDC(cx + 1, cy))
    {
        if (!gray_dc) { last_error = 8; return 0; }
        cx = gray_width - 1;
        cy = gray_height;
    }
    const unsigned gray = gray_dc;
    Gdi::PatBlt(gray, 0, 0, gray_width, gray_height, RopWhiteness);
    Gdi::SetTextCharacterExtra(gray, Gdi::GetTextCharacterExtra(hdc));
    unsigned keep_font = 0;
    if (type <= TypePrefixText)
        if (const unsigned font = Gdi::GetCurrentObject(hdc, 6))
            keep_font = Gdi::SelectObject(gray, font);
    const unsigned drawn = draw(gray, 0, 0);
    // An output procedure may change the DC; USER puts back white
    // background, black text, the black brush and the opaque mode after it.
    if (type == TypeComplex)
        GrayDefaults();
    if (keep_font)
        Gdi::SelectObject(gray, keep_font);
    // DSS_UNION ORs the checkerboard into the image, which drops every
    // second pixel of it.
    if (flags & StateUnion)
    {
        unsigned pattern = 0;
        if (const unsigned halftone = HalftoneBrush(pattern))
        {
            const unsigned keep_brush = Gdi::SelectObject(gray, halftone);
            Gdi::PatBlt(gray, 0, 0, cx, cy, RopPatternOr);
            Gdi::SelectObject(gray, keep_brush);
            Gdi::DeleteObject(halftone);
            Api("DeleteObject", &pattern);
        }
    }
    const unsigned hilight = ColorHilight, shadow = ColorShadow;
    if (flags & StateShadowOnly)
        DrawStateBlit(hdc, Api("GetSysColorBrush", &shadow), gray, x, y, cx, cy);
    else if (flags & StateDisabled)
    {
        // The highlight one pixel down and right, the shadow on the spot:
        // the embossed grey of a disabled item.
        DrawStateBlit(hdc, Api("GetSysColorBrush", &hilight), gray, x + 1, y + 1, cx, cy);
        DrawStateBlit(hdc, Api("GetSysColorBrush", &shadow), gray, x, y, cx, cy);
    }
    else if (flags & StateDefault)
    {
        // DSS_DEFAULT makes the item bold: the image twice, the second a
        // pixel to the right.
        DrawStateBlit(hdc, brush, gray, x, y, cx, cy);
        DrawStateBlit(hdc, brush, gray, x + 1, y, cx, cy);
    }
    else
        DrawStateBlit(hdc, brush, gray, x, y, cx, cy);
    // The answer is what the drawing answered.
    return drawn;
}

// USER's monochrome DC for DrawState, made at the first need and grown to
// width by height when it is smaller. Answers false when the bitmap is
// smaller and a larger one could not be made (or there is no DC at all).
bool Application::GrayDC(int width, int height)
{
    if (!gray_dc)
    {
        const unsigned none[1] = {0};
        const unsigned units = Api("GetDialogBaseUnits", none);
        const unsigned screen = 0;
        const unsigned dc = Gdi::CreateCompatibleDC(screen);
        if (!dc) return false;
        const unsigned arguments[] = {(units & 0xffff) * 40, (units >> 16) + 2, 1, 1, 0};
        const unsigned bitmap = GdiApi("CreateBitmap", arguments);
        if (!bitmap) { Gdi::DeleteDC(dc); return false; }
        Gdi::SelectObject(dc, bitmap);
        gray_dc = dc;
        gray_bitmap = bitmap;
        gray_width = int(arguments[0]);
        gray_height = int(arguments[1]);
        GrayDefaults();
    }
    if (width <= gray_width && height <= gray_height)
        return true;
    const unsigned arguments[] = {unsigned(width > gray_width ? width : gray_width),
                                  unsigned(height > gray_height ? height : gray_height), 1, 1, 0};
    const unsigned bitmap = GdiApi("CreateBitmap", arguments);
    if (!bitmap) return false;
    Gdi::SelectObject(gray_dc, bitmap);
    Api("DeleteObject", &gray_bitmap);
    gray_bitmap = bitmap;
    gray_width = int(arguments[0]);
    gray_height = int(arguments[1]);
    return true;
}

// White background, black text, the black stock brush, opaque.
void Application::GrayDefaults()
{
    const unsigned black_brush = 4;
    Gdi::SetBkColor(gray_dc, 0xffffff);
    Gdi::SetTextColor(gray_dc, 0);
    Gdi::SelectObject(gray_dc, GdiApi("GetStockObject", &black_brush));
    Gdi::SetBkMode(gray_dc, 2);
}

// USER is the kernel of TabbedTextOutA and GetTabbedTextExtentA. It
// splits the string at every tab, advances to the next stop and either draws
// the piece or only measures it. USER.EXE (segment 13, 704h) draws every
// piece, an empty one too, with ExtTextOut and a rectangle from where the
// previous piece ended (the first starts at x) to where this one ends, as tall
// as the text and growing upward when the y axes of window and viewport
// differ in sign; it is opaque (ETO_OPAQUE) when the background mode is, so
// the gap a tab leaves takes the background colour, and a printer driver
// clips the piece to it.
unsigned Application::TabbedTextApi(ApiName name, const unsigned *a)
{
    const bool draw = API_IS(name, "TabbedTextOutA");
    const unsigned hdc = a[0];
    int x = draw ? int(a[1]) : 0, y = draw ? int(a[2]) : 0;
    const unsigned text_pointer = draw ? a[3] : a[1];
    int count = draw ? int(a[4]) : int(a[2]);
    const int stop_count = draw ? int(a[5]) : int(a[3]);
    const unsigned stops = draw ? a[6] : a[4];
    const int origin = draw ? int(a[7]) : 0;
    if (!Gdi::ValidDC(hdc)) { last_error = 1400; return 0; }
    const char *source = ReadString(text_pointer);
    if (!source) { last_error = 87; return 0; }
    if (count < 0) count = int(strlen(source));
    // ReadString hands out a buffer the next string read reuses; the metrics
    // and text calls below can reach code that reads strings (the 16-bit
    // driver of a printer DC), so the text is copied first.
    if (count > 4096) count = 4096;
    char text[4097];
    memcpy(text, source, unsigned(count));
    text[count] = 0;
    Gdi::TEXTMETRICA metrics = {};
    if (!Gdi::GetTextMetricsA(hdc, &metrics)) return 0;
    // USER13 operates on signed WORD coordinates and tab positions. A
    // negative stop right-aligns the following piece, not the preceding one.
    auto word = [](int value) { return int(short(unsigned(value) & 65535)); };
    int fixed = stops ? 0 : word(metrics.tmAveCharWidth * 8);
    int *table = nullptr;
    if (stop_count > 0 && stops)
    {
        if (stop_count > 32767) { last_error = 87; return 0; }
        table = new int[unsigned(stop_count)];
        if (!Read(stops, table, unsigned(stop_count) * 4)) { delete[] table; last_error = 87; return 0; }
        for (int i = 0; i < stop_count; ++i) table[i] = word(table[i]);
        if (stop_count == 1) fixed = table[0] ? table[0] : 1;
    }
    const int start = word(x), tab_origin = word(origin);
    int pen = start, height = metrics.tmHeight;
    int piece = 0;
    bool ok = true, first = true;
    unsigned options = 0;
    Gdi::RECT box = {start, y, start, y + metrics.tmHeight};
    if (draw)
    {
        options = Gdi::GetBkMode(hdc) == Gdi::OPAQUE ? Gdi::ETO_OPAQUE : 0;
        if (const unsigned extents = Allocate(16))
        {
            const unsigned viewport[] = {hdc, extents}, window[] = {hdc, extents + 8};
            GdiApi("GetViewportExtEx", viewport);
            GdiApi("GetWindowExtEx", window);
            if ((int(Read32(extents + 4)) < 0) != (int(Read32(extents + 12)) < 0))
                box.bottom = y - metrics.tmHeight;
            Free(extents);
        }
    }
    for (int i = 0; i <= count && ok; ++i)
    {
        if (i < count && text[i] != '\t') { ++piece; continue; }
        Gdi::SIZE size = {0, metrics.tmHeight};
        if (piece && !Gdi::GetTextExtentPoint32A(hdc, text + i - piece, piece, &size)) { ok = false; break; }
        size.cx = word(size.cx);
        if (!first)
        {
            if (!fixed)
            {
                int stop = 0;
                for (; table && stop < stop_count; ++stop)
                {
                    const int position = word(tab_origin + (table[stop] < 0 ? -table[stop] - size.cx : table[stop]));
                    if (position > pen) { pen = position; break; }
                }
                // after exhausting the list, use eight average
                // character widths for this and all subsequent tabs.
                if (!table || stop == stop_count) fixed = word(metrics.tmAveCharWidth * 8);
            }
            if (fixed > 0)
                pen = word(tab_origin + (word(pen - tab_origin) / fixed + 1) * fixed);
            else if (fixed < 0)
                pen = word(tab_origin + (word(size.cx - tab_origin + pen) / fixed - 1) * fixed - size.cx);
        }
        first = false;
        if (draw)
        {
            box.right = word(pen + size.cx);
            if (!Gdi::ExtTextOutA(hdc, pen, y, options, &box, text + i - piece, unsigned(piece))) { ok = false; break; }
            box.left = box.right;
        }
        pen = word(pen + size.cx);
        height = size.cy;
        piece = 0;
    }
    delete[] table;
    if (!ok) return 0;
    return (unsigned(height) << 16) | (unsigned(pen - start) & 0xffff);
}
} // namespace X86
