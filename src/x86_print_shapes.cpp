// SPDX-License-Identifier: GPL-2.0-or-later
// The shapes of a printer DC that src/x86_print_draw.cpp leaves: the curves
// RoundRect, Arc, Pie and Chord, the poly-line family PolylineTo,
// PolyPolyline, PolyBezier and PolyBezierTo, the regions FillRgn, PaintRgn,
// FrameRgn and InvertRgn, the pixels SetPixel and SetPixelV, the flood fills,
// the paths StrokePath, FillPath and StrokeAndFillPath, and DrawEscape.
// GDI.EXE gives a curve to the driver as one Output call of its own style when
// dpCurves of the GDIINFO says the driver draws it, and otherwise turns it
// into line segments and scan lines itself; lines and polygons go out as
// OS_POLYLINE and as scan lines of the brush (OS_BEGINNSCAN, OS_SCANLINES,
// OS_ENDNSCAN), regions as the driver's BitBlt without a source, one call per
// rectangle, and a pixel through the driver's Pixel entry.
#include "x86_print.h"
#include "gdi.h"
#include "win98_gdi_path.h"
#include "win98_gdi_shapes.h"
#include <new>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
namespace X86
{
using namespace Print;
namespace
{
// Output styles of the DDK.
enum : unsigned
{
    OsArc = 3, OsScanlines = 4, OsPolyline = 18, OsWindPolygon = 20, OsAltPolygon = 22, OsPie = 23, OsChord = 39,
    OsRoundRect = 72, OsBeginNScan = 80, OsEndNScan = 81
};
// dpCurves of GDIINFO (+1Ch).
constexpr unsigned CcCircles = 1, CcPie = 2, CcChord = 4, CcEllipses = 8, CcRoundRect = 0x100;
constexpr unsigned PcPolygon = 1;
constexpr unsigned RcFloodFill = 0x1000;
constexpr unsigned WorkPoints = 0x100, MaxPoints = 0xf00 / 4, WorkLogical = 0;
constexpr double Pi = 3.14159265358979323846;
// The ternary raster operation that paints with the brush as ROP2 `mode`
// paints with the pen (R2_BLACK to R2_WHITE).
constexpr unsigned PatternRops[16] = {0x00000042, 0x000500a9, 0x000a0329, 0x000f0001, 0x00500325, 0x00550009,
                                      0x005a0049, 0x005f00e9, 0x00a000c9, 0x00a50065, 0x00aa0029, 0x00af0229,
                                      0x00f00021, 0x00f50225, 0x00fa0089, 0x00ff0062};
} // namespace

unsigned Application::PrintCaps(PrintDc &dc, unsigned offset)
{
    unsigned char word[2] = {};
    Read(dc.gdiinfo.memory + offset, word, 2);
    return word[0] | word[1] << 8;
}

// One OS_POLYLINE of any length: GDI hands a long line to the driver in pieces
// that share their end points.
bool Application::PrintPolyline(PrintDc &dc, const Gdi::POINT *points, unsigned count)
{
    bool drawn = false;
    for (unsigned at = 0; at + 1 < count;)
    {
        const unsigned n = count - at < MaxPoints ? count - at : MaxPoints;
        drawn |= PrintOutput(dc, OsPolyline, points + at, n, true, false);
        at += n - 1;
    }
    return drawn;
}

// The interior of polygons with the brush, as GDI fills them for a driver
// that has no PC_POLYPOLYGON: GDI's own edge walk (segment 37, the scan
// conversion the display's fill uses too) gives the spans of each scan line,
// cut by the clip region; each line goes to the driver as one
// Output(OS_SCANLINES) between OS_BEGINNSCAN and OS_ENDNSCAN, the first POINT
// (0, y), then one (left, right) per span.
// GDI fills every figure closed with its first point; a path's figures and
// the widened outline (which has no closing point) do not repeat it.
namespace
{
unsigned CloseFigures(const Gdi::POINT *points, const unsigned *counts, unsigned polygons, Gdi::POINT *closed,
                      unsigned *closed_counts)
{
    unsigned at = 0, used = 0;
    for (unsigned i = 0; i < polygons; ++i)
    {
        const unsigned n = counts[i], first = used;
        for (unsigned k = 0; k < n; ++k)
            closed[used++] = points[at + k];
        if (n > 1 && (closed[first].x != closed[used - 1].x || closed[first].y != closed[used - 1].y))
            closed[used++] = closed[first];
        closed_counts[i] = used - first;
        at += n;
    }
    return used;
}
} // namespace

bool Application::PrintFillPolygons(PrintDc &dc, const Gdi::POINT *points, const unsigned *counts,
                                    unsigned polygons, unsigned fill_mode)
{
    unsigned total = 0;
    for (unsigned i = 0; i < polygons; ++i)
        total += counts[i];
    if (!total)
        return false;
    auto *p = static_cast<Win98GdiShapes::Point *>(malloc(total * sizeof(Win98GdiShapes::Point)));
    auto *edges = static_cast<Win98GdiShapes::Edge *>(malloc((total + polygons) * sizeof(Win98GdiShapes::Edge)));
    if (!p || !edges)
    {
        free(p);
        free(edges);
        return false;
    }
    int bottom = -32768;
    for (unsigned i = 0; i < total; ++i)
    {
        p[i] = {points[i].x, points[i].y};
        if (p[i].y > bottom)
            bottom = p[i].y;
    }
    unsigned edge_count = 0, base = 0;
    for (unsigned i = 0; i < polygons; ++i)
    {
        for (unsigned k = 0; k < counts[i]; ++k)
            new (edges + edge_count + k) Win98GdiShapes::Edge();
        edge_count += Win98GdiShapes::BuildEdges(edges + edge_count, p, base, counts[i]);
        base += counts[i];
    }
    Gdi::RECT clips[64];
    const unsigned rects = PrintClipRects(dc, clips, 64);
    const unsigned brush_far = dc.brush.Far(), mode = dc.drawmode.Far();
    auto output = [&](unsigned style, unsigned count, unsigned points_far) {
        bool ok = false;
        const unsigned push[] = {dc.pdevice.selector, 0, style, count, points_far >> 16, points_far & 0xffff,
                                 0, 0, brush_far >> 16, brush_far & 0xffff, mode >> 16, mode & 0xffff, 0, 0};
        const int answer = short(PrintCall(*dc.driver, DdiOutput, push, 14, ok) & 0xffff);
        return ok ? answer : 0;
    };
    struct Line
    {
        Application &app;
        PrintDc &dc;
        const Gdi::RECT *clips;
        unsigned rects;
        decltype(output) &emit;
        int y = 0x7fffffff;
        unsigned pairs = 0;
        bool drawn = false, begun = false;
        void Flush()
        {
            if (!pairs)
                return;
            const unsigned base = dc.work.memory + WorkPoints;
            app.Win16Word(base, 0);
            app.Win16Word(base + 2, unsigned(y));
            if (emit(OsScanlines, pairs + 1, dc.work.Far(WorkPoints)) > 0)
                drawn = true;
            pairs = 0;
        }
        bool Span(int at, int left, int right)
        {
            if (at != y)
            {
                Flush();
                y = at;
            }
            if (!begun)
            {
                emit(OsBeginNScan, 0, 0);
                begun = true;
            }
            for (unsigned i = 0; i < rects; ++i)
            {
                if (at < clips[i].top || at >= clips[i].bottom)
                    continue;
                const int l = left > clips[i].left ? left : clips[i].left;
                const int r = right < clips[i].right ? right : clips[i].right;
                if (l >= r || pairs >= MaxPoints - 1)
                    continue;
                const unsigned base = dc.work.memory + WorkPoints + 4 + pairs * 4;
                app.Win16Word(base, unsigned(l));
                app.Win16Word(base + 2, unsigned(r));
                ++pairs;
            }
            return true;
        }
    } line{*this, dc, clips, rects, output};
    Win98GdiShapes::PolygonSpans(line, edges, edge_count, p, bottom, fill_mode == 2 ? 0u : 1u);
    line.Flush();
    if (line.begun)
        output(OsEndNScan, 0, 0);
    free(p);
    free(edges);
    return line.drawn;
}

// A device region, cut by the clip region, painted with the brush in scan
// lines.
bool Application::PrintFillScanlines(PrintDc &dc, Gdi::HGDIOBJ region)
{
    const auto shape = region;
    const auto clip = PrintClipRegion(dc);
    const unsigned make[] = {0, 0, 0, 0};
    const unsigned cut = GdiApi("CreateRectRgn", make);
    if (cut && clip)
        Gdi::CombineRegions(Gdi::HGDIOBJ(cut), shape, clip, 1);
    if (clip)
        Gdi::DeleteObject(clip);
    if (!cut)
        return false;
    unsigned rect_count = Gdi::RegionRectangles(Gdi::HGDIOBJ(cut), nullptr, 0, 0, 0);
    Gdi::RECT *rects = rect_count ? static_cast<Gdi::RECT *>(malloc(rect_count * sizeof(Gdi::RECT))) : nullptr;
    if (rects)
        rect_count = Gdi::RegionRectangles(Gdi::HGDIOBJ(cut), rects, rect_count, 0, 0);
    const unsigned dead[] = {cut};
    GdiApi("DeleteObject", dead);
    bool drawn = false;
    if (rects && rect_count)
    {
        const unsigned brush_far = dc.brush.Far(), mode = dc.drawmode.Far();
        auto output = [&](unsigned style, unsigned count, unsigned points_far) {
            bool ok = false;
            const unsigned push[] = {dc.pdevice.selector, 0, style, count, points_far >> 16, points_far & 0xffff,
                                     0, 0, brush_far >> 16, brush_far & 0xffff, mode >> 16, mode & 0xffff, 0, 0};
            const int answer = short(PrintCall(*dc.driver, DdiOutput, push, 14, ok) & 0xffff);
            return ok ? answer : 0;
        };
        output(OsBeginNScan, 0, 0);
        const unsigned base = dc.work.memory + WorkPoints;
        for (unsigned i = 0; i < rect_count;)
        {
            unsigned j = i;
            while (j < rect_count && rects[j].top == rects[i].top && rects[j].bottom == rects[i].bottom)
                ++j;
            const unsigned pairs = j - i < MaxPoints - 1 ? j - i : MaxPoints - 1;
            for (unsigned k = 0; k < pairs; ++k)
            {
                Win16Word(base + 4 + k * 4, unsigned(rects[i + k].left));
                Win16Word(base + 6 + k * 4, unsigned(rects[i + k].right));
            }
            for (int y = rects[i].top; y < rects[i].bottom; ++y)
            {
                Win16Word(base, 0);
                Win16Word(base + 2, unsigned(y));
                if (output(OsScanlines, pairs + 1, dc.work.Far(WorkPoints)) > 0)
                    drawn = true;
            }
            i = j;
        }
        output(OsEndNScan, 0, 0);
    }
    free(rects);
    return drawn;
}

// A filled and outlined closed shape GDI simulates for a driver without the
// curve: the interior in scan lines with the brush, the outline as a polyline
// with the pen.
bool Application::PrintSimulatedShape(PrintDc &dc, const Gdi::POINT *points, unsigned count, bool fill,
                                      bool outline)
{
    bool drawn = false;
    if (fill && count >= 3 && PrintPrepare(dc, false, true, false))
    {
        const unsigned query[] = {dc.hdc};
        const unsigned mode = GdiApi("GetPolyFillMode", query);
        drawn |= PrintFillPolygons(dc, points, &count, 1, mode);
    }
    if (outline && count >= 2 && PrintPrepare(dc, true, false, false))
        drawn |= PrintPolyline(dc, points, count);
    return drawn;
}

// The points of an elliptic curve in device units, counterclockwise on the
// page from angle `from` over `sweep` (radians, y down), at least one point per
// two device units of its length.
static unsigned EllipsePoints(const Gdi::RECT &r, double from, double sweep, Gdi::POINT *out, unsigned capacity)
{
    const double cx = (r.left + r.right) / 2.0, cy = (r.top + r.bottom) / 2.0;
    const double rx = (r.right - r.left) / 2.0, ry = (r.bottom - r.top) / 2.0;
    const double length = fabs(sweep) * (fabs(rx) + fabs(ry)) / 2;
    unsigned steps = unsigned(length / 2) + 8;
    if (steps + 1 > capacity)
        steps = capacity - 1;
    for (unsigned i = 0; i <= steps; ++i)
    {
        const double angle = from + sweep * i / steps;
        out[i] = {int(lround(cx + rx * cos(angle))), int(lround(cy - ry * sin(angle)))};
    }
    return steps + 1;
}

// RoundRect, Arc, Pie and Chord of a printer DC.
bool Application::PrinterCurve(PrintDc &dc, ApiName name, const unsigned *a, unsigned &result)
{
    result = 0;
    if (dc.information)
        return true;
    const unsigned hdc = dc.hdc;
    const bool round = API_IS(name, "RoundRect"), arc = API_IS(name, "Arc"), pie = API_IS(name, "Pie");
    Gdi::RECT r = {int(a[1]), int(a[2]), int(a[3]), int(a[4])};
    Gdi::DeviceRect(hdc, r);
    if (r.left > r.right)
    {
        const int t = r.left;
        r.left = r.right;
        r.right = t;
    }
    if (r.top > r.bottom)
    {
        const int t = r.top;
        r.top = r.bottom;
        r.bottom = t;
    }
    const unsigned curves = PrintCaps(dc, 0x1c);
    if (round)
    {
        const int width = PrintDeviceSize(hdc, int(a[5]), false), height = PrintDeviceSize(hdc, int(a[6]), true);
        if (!PrintPrepare(dc, true, true, false))
            return true;
        if (curves & CcRoundRect)
        {
            const Gdi::POINT points[3] = {{r.left, r.top}, {r.right - 1, r.bottom - 1}, {width, height}};
            result = PrintOutput(dc, OsRoundRect, points, 3, true, true);
            return true;
        }
        // Four quarter ellipses joined by the straight sides.
        Gdi::POINT outline[MaxPoints];
        unsigned n = 0;
        const int w = width < r.right - r.left ? width : r.right - r.left;
        const int h = height < r.bottom - r.top ? height : r.bottom - r.top;
        const Gdi::RECT corners[4] = {{r.right - w, r.top, r.right, r.top + h},
                                      {r.left, r.top, r.left + w, r.top + h},
                                      {r.left, r.bottom - h, r.left + w, r.bottom},
                                      {r.right - w, r.bottom - h, r.right, r.bottom}};
        for (unsigned q = 0; q < 4; ++q)
            n += EllipsePoints(corners[q], q * Pi / 2, Pi / 2, outline + n, (MaxPoints - 1 - n) / (4 - q));
        outline[n++] = outline[0];
        result = PrintSimulatedShape(dc, outline, n, true, true);
        return true;
    }
    // The radials of the start and end point; GDI hands the driver a
    // counterclockwise curve, so a clockwise one has them swapped.
    Gdi::RECT radials = {int(a[5]), int(a[6]), int(a[7]), int(a[8])};
    Gdi::DeviceRect(hdc, radials);
    const unsigned query[] = {hdc};
    if (GdiApi("GetArcDirection", query) == 2)
    {
        const Gdi::RECT swapped = {radials.right, radials.bottom, radials.left, radials.top};
        radials = swapped;
    }
    const unsigned needed = arc ? CcEllipses : pie ? CcPie : CcChord;
    if (!PrintPrepare(dc, true, !arc, false))
        return true;
    if (curves & needed)
    {
        // Five points (segment 15 at 76Ch): the rectangle, the start and the
        // end point, and (0, 0).
        const Gdi::POINT points[5] = {{r.left, r.top}, {r.right - 1, r.bottom - 1}, {radials.left, radials.top},
                                      {radials.right, radials.bottom}, {0, 0}};
        result = PrintOutput(dc, arc ? OsArc : pie ? OsPie : OsChord, points, 5, true, !arc);
        return true;
    }
    const double cx = (r.left + r.right) / 2.0, cy = (r.top + r.bottom) / 2.0;
    const double from = atan2(cy - radials.top, radials.left - cx), to = atan2(cy - radials.bottom, radials.right - cx);
    double sweep = to - from;
    while (sweep <= 0)
        sweep += 2 * Pi;
    Gdi::POINT outline[MaxPoints];
    unsigned n = EllipsePoints(r, from, sweep, outline, MaxPoints - 3);
    if (pie)
        outline[n++] = {int(lround(cx)), int(lround(cy))};
    if (!arc)
        outline[n++] = outline[0];
    result = PrintSimulatedShape(dc, outline, n, !arc, true);
    return true;
}

// PolylineTo, PolyPolyline, PolyBezier and PolyBezierTo of a printer DC. A
// Bezier goes through GDI's own flattener (segment 32) in device units and out
// as one polyline.
bool Application::PrinterPolyLines(PrintDc &dc, ApiName name, const unsigned *a, unsigned &result)
{
    result = 0;
    if (dc.information)
        return true;
    const unsigned hdc = dc.hdc;
    const bool to = API_IS(name, "PolylineTo") || API_IS(name, "PolyBezierTo");
    const bool bezier = API_IS(name, "PolyBezier") || API_IS(name, "PolyBezierTo");
    if (API_IS(name, "PolyPolyline"))
    {
        const unsigned lines = a[3];
        if (!lines || lines > 0x3ffd)
            return true;
        if (!PrintPrepare(dc, true, false, false))
            return true;
        unsigned at = 0;
        bool drawn = false;
        for (unsigned i = 0; i < lines; ++i)
        {
            const unsigned n = Read32(a[2] + i * 4);
            if (n < 2 || n > MaxPoints * 16)
                return true;
            Gdi::POINT *points = static_cast<Gdi::POINT *>(malloc(n * sizeof(Gdi::POINT)));
            if (!points)
                return true;
            if (PrintDevicePoints(hdc, a[1] + at * 8, n, points))
                drawn |= PrintPolyline(dc, points, n);
            free(points);
            at += n;
        }
        result = drawn || lines;
        return true;
    }
    const unsigned count = a[2] & 0xffff;
    if (bezier)
    {
        const unsigned rest = to ? count : (count ? count - 1 : 0);
        if ((count & 0xc000) || !rest || rest % 3)
        {
            last_error = 87;
            return true;
        }
    }
    else if (!count || (count & 0xc000))
    {
        last_error = 87;
        return true;
    }
    Gdi::POINT *device = static_cast<Gdi::POINT *>(malloc((count + 1) * sizeof(Gdi::POINT)));
    if (!device)
        return true;
    unsigned first = 0;
    if (to)
    {
        Gdi::POINT cp = {};
        Gdi::CurrentPosition(hdc, cp);
        Gdi::RECT r = {cp.x, cp.y, cp.x, cp.y};
        Gdi::DeviceRect(hdc, r);
        device[first++] = {r.left, r.top};
    }
    if (!PrintDevicePoints(hdc, a[1], count, device + first) || !PrintPrepare(dc, true, false, false))
    {
        free(device);
        return true;
    }
    const unsigned total = first + count;
    bool drawn = false;
    // GDI hands a Bezier to a driver with the curve bit 200h of dpCurves and
    // CP_RECTANGLE of dpClip as OS_POLYBEZIER (segment 32 at 164h), when the
    // driver also draws the pen: wide (CC_WIDE) for a width above one, styled
    // (CC_STYLED, CC_WIDESTYLED) for a style other than solid and null.
    if (bezier && (PrintCaps(dc, 0x1c) & 0x200) && (PrintCaps(dc, 0x24) & 1) && total <= MaxPoints)
    {
        unsigned need = int(dc.pen_key[2]) > 1 ? 0x10 : 0;
        const unsigned style = dc.pen_key[1];
        if (style != 0 && style != 5 && style != 6)
            need |= need ? 0x60 : 0x20;
        if (!(need & ~PrintCaps(dc, 0x1c)))
        {
            drawn = PrintOutput(dc, 1, device, total, true, false);
            free(device);
            if (to)
            {
                const unsigned last = a[1] + (count - 1) * 8;
                const unsigned move[] = {hdc, Read32(last), Read32(last + 4), 0};
                GdiApi("MoveToEx", move);
            }
            result = 1;
            (void)drawn;
            return true;
        }
    }
    if (bezier)
    {
        unsigned capacity = 1024, n = 0;
        Gdi::POINT *line = static_cast<Gdi::POINT *>(malloc(capacity * sizeof(Gdi::POINT)));
        bool ok = line != nullptr;
        if (ok)
            line[n++] = device[0];
        for (unsigned base = 0; ok && base + 3 < total; base += 3)
        {
            const Win98GdiPath::Point c[4] = {{device[base].x, device[base].y},
                                              {device[base + 1].x, device[base + 1].y},
                                              {device[base + 2].x, device[base + 2].y},
                                              {device[base + 3].x, device[base + 3].y}};
            ok = Win98GdiPath::Curve(c, [&](Win98GdiPath::Point q) {
                if (n == capacity)
                {
                    auto *grown = static_cast<Gdi::POINT *>(realloc(line, 2 * capacity * sizeof(Gdi::POINT)));
                    if (!grown)
                        return false;
                    line = grown;
                    capacity *= 2;
                }
                line[n++] = {q.x, q.y};
                return true;
            });
        }
        if (ok && n >= 2)
            drawn = PrintPolyline(dc, line, n);
        free(line);
    }
    else
        drawn = PrintPolyline(dc, device, total);
    free(device);
    if (to)
    {
        const unsigned last = a[1] + (count - 1) * 8;
        const unsigned move[] = {hdc, Read32(last), Read32(last + 4), 0};
        GdiApi("MoveToEx", move);
    }
    result = drawn || total >= 2;
    return true;
}

// A region in logical units of the DC as a new region in device units.
unsigned Application::PrintDeviceRegion(PrintDc &dc, unsigned region)
{
    const unsigned size_query[] = {region, 0, 0};
    const unsigned bytes = GdiApi("GetRegionData", size_query);
    if (!bytes)
        return 0;
    const unsigned data = Allocate(bytes);
    if (!data)
        return 0;
    const unsigned read[] = {region, bytes, data};
    unsigned made = 0;
    if (GdiApi("GetRegionData", read))
    {
        const unsigned count = Read32(data + 8);
        const unsigned make[] = {0, 0, 0, 0};
        made = GdiApi("CreateRectRgn", make);
        for (unsigned i = 0; made && i < count; ++i)
        {
            const unsigned at = data + 32 + i * 16;
            Gdi::RECT r = {int(Read32(at)), int(Read32(at + 4)), int(Read32(at + 8)), int(Read32(at + 12))};
            Gdi::DeviceRect(dc.hdc, r);
            const unsigned box[] = {unsigned(r.left < r.right ? r.left : r.right),
                                    unsigned(r.top < r.bottom ? r.top : r.bottom),
                                    unsigned(r.left < r.right ? r.right : r.left),
                                    unsigned(r.top < r.bottom ? r.bottom : r.top)};
            if (const unsigned piece = GdiApi("CreateRectRgn", box))
            {
                Gdi::CombineRegions(Gdi::HGDIOBJ(made), Gdi::HGDIOBJ(made), Gdi::HGDIOBJ(piece), 2);
                const unsigned dead[] = {piece};
                GdiApi("DeleteObject", dead);
            }
        }
    }
    Free(data);
    return made;
}

// A device region painted with the selected brush through the driver's BitBlt
// without a source, one rectangle at a time, cut by the clip region.
bool Application::PrintPaintRegion(PrintDc &dc, unsigned device_region, unsigned rop)
{
    if (!PrintPrepare(dc, false, true, false))
        return false;
    const auto clip = PrintClipRegion(dc);
    if (clip)
    {
        Gdi::CombineRegions(Gdi::HGDIOBJ(device_region), Gdi::HGDIOBJ(device_region), clip, 1);
        Gdi::DeleteObject(clip);
    }
    unsigned count = Gdi::RegionRectangles(Gdi::HGDIOBJ(device_region), nullptr, 0, 0, 0);
    Gdi::RECT *rects = count ? static_cast<Gdi::RECT *>(malloc(count * sizeof(Gdi::RECT))) : nullptr;
    if (rects)
        count = Gdi::RegionRectangles(Gdi::HGDIOBJ(device_region), rects, count, 0, 0);
    bool ok = true;
    for (unsigned i = 0; rects && i < count && ok; ++i)
    {
        const Gdi::RECT &r = rects[i];
        if (r.left >= r.right || r.top >= r.bottom)
            continue;
        const unsigned brush = dc.brush.Far(), mode = dc.drawmode.Far();
        const unsigned push[] = {dc.pdevice.selector, 0, unsigned(r.left) & 0xffff, unsigned(r.top) & 0xffff, 0, 0, 0,
                                 0, unsigned(r.right - r.left), unsigned(r.bottom - r.top), rop >> 16, rop & 0xffff,
                                 brush >> 16, brush & 0xffff, mode >> 16, mode & 0xffff};
        PrintCall(*dc.driver, DdiBitBlt, push, 16, ok);
    }
    free(rects);
    return ok;
}

// FillRgn, PaintRgn, FrameRgn and InvertRgn of a printer DC.
bool Application::PrinterRegion(PrintDc &dc, ApiName name, const unsigned *a, unsigned &result)
{
    result = 0;
    if (dc.information)
        return true;
    const unsigned hdc = dc.hdc;
    unsigned region = PrintDeviceRegion(dc, a[1]);
    if (!region)
        return true;
    const unsigned rop2_query[] = {hdc};
    const unsigned rop2 = GdiApi("GetROP2", rop2_query);
    unsigned rop = PatternRops[(rop2 - 1) & 15];
    unsigned brush = 0;
    if (API_IS(name, "FillRgn"))
        brush = a[2];
    else if (API_IS(name, "FrameRgn"))
    {
        brush = a[2];
        // The frame is the region less what of it stays when it moves by the
        // frame's width and height to each of the four corners (GDI, as for
        // the display: src/gdi_region_brush.inc).
        const int w = PrintDeviceSize(hdc, int(a[3]), false), h = PrintDeviceSize(hdc, int(a[4]), true);
        const unsigned copy[] = {0, 0, 0, 0};
        const unsigned inner = GdiApi("CreateRectRgn", copy), moved = GdiApi("CreateRectRgn", copy);
        if (inner && moved)
        {
            Gdi::CombineRegions(Gdi::HGDIOBJ(inner), Gdi::HGDIOBJ(region), Gdi::HGDIOBJ(region), 1);
            const int shifts[4][2] = {{w, h}, {-w, h}, {-w, -h}, {w, -h}};
            for (const auto &shift : shifts)
            {
                Gdi::CombineRegions(Gdi::HGDIOBJ(moved), Gdi::HGDIOBJ(region), Gdi::HGDIOBJ(region), 1);
                const unsigned offset[] = {moved, unsigned(shift[0]), unsigned(shift[1])};
                GdiApi("OffsetRgn", offset);
                Gdi::CombineRegions(Gdi::HGDIOBJ(inner), Gdi::HGDIOBJ(inner), Gdi::HGDIOBJ(moved), 1);
            }
            Gdi::CombineRegions(Gdi::HGDIOBJ(region), Gdi::HGDIOBJ(region), Gdi::HGDIOBJ(inner), 4);
        }
        const unsigned made[2] = {inner, moved};
        for (const unsigned dead_region : made)
            if (dead_region)
            {
                const unsigned dead[] = {dead_region};
                GdiApi("DeleteObject", dead);
            }
    }
    else if (API_IS(name, "InvertRgn"))
        rop = Gdi::DSTINVERT;
    unsigned previous = 0;
    if (brush)
    {
        const unsigned select[] = {hdc, brush};
        previous = GdiApi("SelectObject", select);
        if (!previous)
        {
            const unsigned dead[] = {region};
            GdiApi("DeleteObject", dead);
            return true;
        }
    }
    result = PrintPaintRegion(dc, region, rop);
    if (previous)
    {
        const unsigned restore[] = {hdc, previous};
        GdiApi("SelectObject", restore);
    }
    const unsigned dead[] = {region};
    GdiApi("DeleteObject", dead);
    return true;
}

// SetPixel and SetPixelV of a printer DC: the driver's Pixel(lpDestDev, X, Y,
// dwPhysColor, lpDrawMode) inside the clip region. SetPixel answers the colour
// the driver set, as ColorInfo turns its physical colour back into an RGB;
// a point outside the clip answers -1.
bool Application::PrinterPixel(PrintDc &dc, ApiName name, const unsigned *a, unsigned &result)
{
    result = API_IS(name, "SetPixel") ? ~0u : 0;
    if (dc.information || !PrintPrepare(dc, false, false, false))
        return true;
    Gdi::RECT r = {int(a[1]), int(a[2]), int(a[1]), int(a[2])};
    Gdi::DeviceRect(dc.hdc, r);
    Gdi::RECT clips[64];
    const unsigned rects = PrintClipRects(dc, clips, 64);
    bool inside = false;
    for (unsigned i = 0; i < rects && !inside; ++i)
        inside = r.left >= clips[i].left && r.left < clips[i].right && r.top >= clips[i].top && r.top < clips[i].bottom;
    if (!inside)
        return true;
    const unsigned physical = PrintPhysicalColor(dc, a[3]);
    bool ok = false;
    const unsigned mode = dc.drawmode.Far();
    const unsigned push[] = {dc.pdevice.selector, 0, unsigned(r.left) & 0xffff, unsigned(r.top) & 0xffff,
                             physical >> 16, physical & 0xffff, mode >> 16, mode & 0xffff};
    PrintCall(*dc.driver, DdiPixel, push, 8, ok);
    if (!ok)
        return true;
    if (API_IS(name, "SetPixelV"))
    {
        result = 1;
        return true;
    }
    // ColorInfo with a null lpPhysBits answers the RGB of a physical colour.
    const unsigned back[] = {dc.pdevice.selector, 0, physical >> 16, physical & 0xffff, 0, 0};
    result = PrintCall(*dc.driver, DdiColorInfo, back, 6, ok);
    if (!ok)
        result = a[3] & 0xffffff;
    return true;
}

// StrokePath, FillPath and StrokeAndFillPath of a printer DC: GDI flattens the
// path, fills its figures with the brush in scan lines and strokes each figure
// as a polyline with the pen; the path is gone afterwards.
bool Application::PrinterPath(PrintDc &dc, ApiName name, const unsigned *a, unsigned &result)
{
    result = 0;
    const unsigned hdc = dc.hdc;
    const unsigned flatten[] = {hdc};
    if (!GdiApi("FlattenPath", flatten))
    {
        // An empty closed path (its figures were calls a path does not
        // record, such as Ellipse): Windows 98 answers TRUE and drops it.
        if (Gdi::PathClosed(hdc))
        {
            GdiApi("AbortPath", flatten);
            result = 1;
        }
        return true;
    }
    // A pen wider than one pixel: GDI widens the path and fills the outline
    // with the pen's colour in scan lines (StrokePath, and the stroke of
    // StrokeAndFillPath after its fill), measured with PSCRIPT.
    const bool wide_stroke = !API_IS(name, "FillPath") && PrintPrepare(dc, true, false, false) &&
                             int(dc.pen_key[2]) > 1 && dc.pen_key[1] != 5;
    const unsigned size_query[] = {hdc, 0, 0, 0};
    const unsigned count = GdiApi("GetPath", size_query);
    if (count == ~0u || !count || count > 0x10000)
    {
        GdiApi("AbortPath", flatten);
        return true;
    }
    const unsigned buffer = Allocate(count * 9);
    if (!buffer)
        return true;
    const unsigned read[] = {hdc, buffer, buffer + count * 8, count};
    if (GdiApi("GetPath", read) != count)
    {
        Free(buffer);
        GdiApi("AbortPath", flatten);
        return true;
    }
    print_path_points = buffer;
    print_path_count = count;
    Gdi::POINT *points = static_cast<Gdi::POINT *>(malloc((count + 1) * sizeof(Gdi::POINT)));
    unsigned *figures = static_cast<unsigned *>(malloc((count + 1) * sizeof(unsigned)));
    unsigned char *closed = static_cast<unsigned char *>(malloc(count + 1));
    unsigned polygons = 0;
    if (points && figures && closed && PrintDevicePoints(hdc, buffer, count, points))
    {
        for (unsigned i = 0; i < count; ++i)
        {
            unsigned char type = 0;
            Read(buffer + count * 8 + i, &type, 1);
            if ((type & 6) == Win98GdiPath::MoveToType || !polygons)
            {
                figures[polygons] = 0;
                closed[polygons++] = 0;
            }
            ++figures[polygons - 1];
            if (type & Win98GdiPath::CloseFigureType)
                closed[polygons - 1] = 1;
        }
        const bool fill = !API_IS(name, "StrokePath"), stroke = !API_IS(name, "FillPath") && !wide_stroke;
        bool drawn = false;
        if (fill && !dc.information && PrintPrepare(dc, false, true, false))
        {
            const unsigned mode_query[] = {hdc};
            Gdi::POINT *closed_points = static_cast<Gdi::POINT *>(malloc((count + polygons) * sizeof(Gdi::POINT)));
            unsigned *closed_counts = static_cast<unsigned *>(malloc((polygons + 1) * sizeof(unsigned)));
            if (closed_points && closed_counts)
            {
                CloseFigures(points, figures, polygons, closed_points, closed_counts);
                drawn |= PrintFillPolygons(dc, closed_points, closed_counts, polygons, GdiApi("GetPolyFillMode", mode_query));
            }
            free(closed_points);
            free(closed_counts);
        }
        if (wide_stroke && !dc.information)
            drawn |= PrintWideStroke(dc);
        if (stroke && !dc.information && PrintPrepare(dc, true, false, false))
        {
            unsigned at = 0;
            for (unsigned i = 0; i < polygons; ++i)
            {
                const unsigned n = figures[i];
                Gdi::POINT *figure = static_cast<Gdi::POINT *>(malloc((n + 1) * sizeof(Gdi::POINT)));
                if (figure)
                {
                    memcpy(figure, points + at, n * sizeof(Gdi::POINT));
                    unsigned m = n;
                    if (closed[i] || fill)
                        figure[m++] = figure[0];
                    drawn |= PrintPolyline(dc, figure, m);
                    free(figure);
                }
                at += n;
            }
        }
        result = 1;
        (void)drawn;
    }
    free(points);
    free(figures);
    free(closed);
    print_path_points = 0;
    print_path_count = 0;
    Free(buffer);
    GdiApi("AbortPath", flatten);
    return true;
}

// The stroke of the DC's path with a wide pen: the path is widened (WidenPath)
// and its outline filled in scan lines with a solid brush of the pen's colour.
// The path was read before; it is rebuilt from the points kept for it.
bool Application::PrintWideStroke(PrintDc &dc)
{
    const unsigned hdc = dc.hdc;
    if (!print_path_points || !print_path_count)
        return false;
    // Put the path back, widen it and read the outline.
    const unsigned begin[] = {hdc};
    GdiApi("BeginPath", begin);
    for (unsigned i = 0; i < print_path_count; ++i)
    {
        unsigned char type = 0;
        Read(print_path_points + print_path_count * 8 + i, &type, 1);
        const unsigned x = Read32(print_path_points + i * 8), y = Read32(print_path_points + i * 8 + 4);
        if ((type & 6) == Win98GdiPath::MoveToType)
        {
            const unsigned move[] = {hdc, x, y, 0};
            GdiApi("MoveToEx", move);
        }
        else
        {
            const unsigned line[] = {hdc, x, y};
            GdiApi("LineTo", line);
        }
        if (type & Win98GdiPath::CloseFigureType)
            GdiApi("CloseFigure", begin);
    }
    GdiApi("EndPath", begin);
    bool drawn = false;
    if (GdiApi("WidenPath", begin))
    {
        const unsigned size_query[] = {hdc, 0, 0, 0};
        const unsigned count = GdiApi("GetPath", size_query);
        const unsigned buffer = count && count != ~0u && count < 0x10000 ? Allocate(count * 9) : 0;
        if (buffer)
        {
            const unsigned read[] = {hdc, buffer, buffer + count * 8, count};
            Gdi::POINT *points = static_cast<Gdi::POINT *>(malloc(count * sizeof(Gdi::POINT)));
            unsigned *figures = static_cast<unsigned *>(malloc(count * sizeof(unsigned)));
            unsigned polygons = 0;
            if (points && figures && GdiApi("GetPath", read) == count && PrintDevicePoints(hdc, buffer, count, points))
            {
                for (unsigned i = 0; i < count; ++i)
                {
                    unsigned char type = 0;
                    Read(buffer + count * 8 + i, &type, 1);
                    if ((type & 6) == Win98GdiPath::MoveToType || !polygons)
                        figures[polygons++] = 0;
                    ++figures[polygons - 1];
                }
                const unsigned solid[] = {dc.pen_key[3]};
                const unsigned brush = GdiApi("CreateSolidBrush", solid);
                const unsigned select[] = {hdc, brush};
                const unsigned previous = brush ? GdiApi("SelectObject", select) : 0;
                Gdi::POINT *closed_points = static_cast<Gdi::POINT *>(malloc((count + polygons) * sizeof(Gdi::POINT)));
                unsigned *closed_counts = static_cast<unsigned *>(malloc((polygons + 1) * sizeof(unsigned)));
                if (previous && closed_points && closed_counts && PrintPrepare(dc, false, true, false))
                {
                    CloseFigures(points, figures, polygons, closed_points, closed_counts);
                    drawn = PrintFillPolygons(dc, closed_points, closed_counts, polygons, 2);
                }
                free(closed_points);
                free(closed_counts);
                if (previous)
                {
                    const unsigned restore[] = {hdc, previous};
                    GdiApi("SelectObject", restore);
                }
                if (brush)
                {
                    const unsigned dead[] = {brush};
                    GdiApi("DeleteObject", dead);
                }
            }
            free(points);
            free(figures);
            Free(buffer);
        }
    }
    GdiApi("AbortPath", begin);
    return drawn;
}

// FloodFill and ExtFloodFill: a driver without RC_FLOODFILL cannot read back
// what it drew, and GDI answers FALSE.
bool Application::PrinterFloodFill(PrintDc &dc, const unsigned *a, unsigned &result)
{
    (void)a;
    result = 0;
    if (dc.information || !(PrintCaps(dc, 0x26) & RcFloodFill))
        return true;
    // No driver of Windows 98 that has RC_FLOODFILL is known to Neo98.
    result = 0;
    return true;
}

// DrawEscape(hdc, nEscape, cbInput, lpszInData): the escape goes to the
// driver's Control when QUERYESCSUPPORT says it knows it; 0 otherwise.
bool Application::PrinterDrawEscape(PrintDc &dc, const unsigned *a, unsigned &result)
{
    result = 0;
    if (!PrintWork(dc))
        return true;
    Win16Word(dc.scratch.memory + 0x200, a[1] & 0xffff);
    dc.in_call = true;
    if (PrintControl(dc, 8, dc.scratch.Far(0x200), 0) > 0)
    {
        const unsigned in_far = PrintMapFlat(a[3]);
        result = unsigned(PrintControl(dc, a[1] & 0xffff, in_far, 0));
        PrintUnmapFar(in_far);
    }
    dc.in_call = false;
    return true;
}
} // namespace X86
