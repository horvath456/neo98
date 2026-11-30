// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// WidenPath as GDI.EXE does it: the path family's widener (segment 33) with
// the 32-bit helpers it calls (segment 36: a floating point of its own,
// the pen's vertices, the offsets, the miter) and the Bezier stage of
// segment 32 in its 28.4 form.
//
// Everything is in 28.4 device units. The pen is a convex polygon kept as a
// half: n points from a point below the x axis through (rx, 0) round to
// (-rx, 0), the other half being their negation; a pen narrower than 6.5
// pixels comes from tables, a wider one from two flattened Bezier quarters.
// For every segment the vertex farthest along the segment's normal is found
// by a binary search over the edges, the offset is interpolated on the
// edge and put on the grid of half pixels. Each figure is walked once; the
// right side goes into one outline, the left into another, joins and caps
// add the pen's vertices, and at the figure's end the left side is appended
// to the right one backwards. A closed figure gives two figures, the outer
// and the inner side; an open one a single figure that starts with the
// start cap on the left of its first point.
#include "win98_gdi_path.h"
#include <stdint.h>
#include <string.h>
#include <vector>
namespace Win98GdiWiden {
using U = unsigned;
struct P { int x, y; };

// --- GDI's floating point (segment 36) -------------------------------------
// A value is m * 2^(e-32), m normalized so that its top bit is bit 30 (or 0).
struct Real { int m = 0, e = 0; };
inline unsigned Clz(uint32_t v) { unsigned n = 0; while (!(v & 0x80000000u)) { v <<= 1; ++n; } return n; }
// Normalize: the shift count, or zero for zero.
struct Norm { int m; int shift; bool zero; };
inline Norm Normalize(int v)
{
    if (!v) return {0, 0, true};
    const bool negative = v < 0;
    uint32_t a = negative ? 0u - uint32_t(v) : uint32_t(v);
    if (a & 0x80000000u) return {int(0xc0000000u), -1, false}; // only -2^31
    const unsigned shift = Clz(a) - 1;
    a <<= shift;
    return {negative ? -int(a) : int(a), int(shift), false};
}
inline Real FromInt(int v) { const Norm n = Normalize(v); if (n.zero) return {0, 0}; return {n.m, 32 - n.shift}; }
inline Real FromFixed(int v) { const Norm n = Normalize(v); if (n.zero) return {0, 0}; return {n.m, 28 - n.shift}; }
inline Real FromIeee(uint32_t bits)
{
    const int exponent = int((bits >> 23) & 0xff);
    if (!exponent) return {0, 0};
    int m = int(((bits & 0x7fffffu) << 7) | 0x40000000u);
    if (bits & 0x80000000u) m = -m;
    return {m, exponent - 0x7d};
}
// To 28.4, rounding half up; overflow for a value of 2^27 pixels and more.
struct Fixed { int value; bool overflow; };
inline Fixed ToFixed(Real r)
{
    const int c = r.e + 4;
    if (c < 1) return {0, false};
    if (c > 32) return {r.m, true};
    if (c == 32) return {r.m, false};
    const int shifted = r.m >> (31 - c);
    if (shifted == 0x7fffffff) return {0x40000000, false};
    return {(shifted + 1) >> 1, false};
}
inline Real Add(Real a, Real b)
{
    if (!b.m) return a;
    if (!a.m) return b;
    if (a.e < b.e) { const Real t = a; a = b; b = t; }
    const unsigned d = unsigned(a.e - b.e);
    if (d > 30) return a;
    const int sum = (a.m >> 1) + ((b.m >> d) >> 1);
    const Norm n = Normalize(sum);
    if (n.zero) return {0, 0};
    return {n.m, a.e - n.shift + 1};
}
inline Real Mul(Real a, Real b)
{
    const int e = a.e + b.e;
    int64_t product = int64_t(a.m) * b.m;
    if (!(product >> 32)) return {int(uint32_t(product)), 0};
    static const unsigned char shifts[16] = {0, 2, 1, 1, 3, 217, 112, 42, 51, 201, 247, 234, 11, 210, 116, 34};
    const bool negative = product < 0;
    uint64_t q = negative ? uint64_t(0) - uint64_t(product) : uint64_t(product);
    int shift = shifts[(q >> 60) & 15];
    q <<= (shift & 63);
    q += 0x80000000u;
    uint32_t high = uint32_t(q >> 32);
    if (high & 0x80000000u) { high >>= 1; --shift; }
    return {negative ? -int(high) : int(high), e - shift};
}
// dividend / divisor, the quotient truncated.
inline Real Div(Real dividend, Real divisor)
{
    if (!divisor.m) return {0, 0};
    const int e = dividend.e - divisor.e;
    const int64_t q = (int64_t(dividend.m) * (int64_t(1) << 30)) / divisor.m;
    const Norm n = Normalize(int(q));
    if (n.zero) return {0, 0};
    return {n.m, e - n.shift + 2};
}
inline Real Sqrt(Real r)
{
    if (r.m <= 0) return r;
    if (r.e == 2 && r.m == 0x40000000) return r;
    const bool odd = r.e & 1;
    const int exponent = (r.e >> 1) + 1;
    const unsigned cl = odd ? 1 : 2;
    uint32_t edi = uint32_t(r.m);
    const uint32_t esi = edi << (32 - cl);
    edi >>= cl;
    // Two Newton steps in 16 bits, then one in 32.
    uint32_t bx = ((edi >> 16) + 0x4000u) & 0xffffu;
    for (unsigned i = 0; i < 2; ++i)
    {
        const uint32_t quotient = bx ? (edi / bx) & 0xffffu : 0xffffu;
        bx = ((bx + quotient) >> 1) & 0xffffu;
    }
    uint32_t ebx = bx << 16;
    const uint64_t dividend = (uint64_t(edi) << 32 | esi) + (ebx >> 1);
    const uint32_t quotient = ebx ? uint32_t(dividend / ebx) : 0;
    ebx = uint32_t((uint64_t(ebx) + quotient) >> 1);
    int e = exponent;
    if (ebx & 0x80000000u) { ebx >>= 1; ++e; }
    return {int(ebx), e};
}
inline bool Greater(Real a, Real b)
{
    const int sa = a.m >> 31, sb = b.m >> 31;
    if (sa > sb) return true;
    if (sa < sb) return false;
    if (a.e == b.e) return a.m > b.m;
    if (!sa)
    {
        if (!b.m) return true;
        if (!a.m) return false;
        return a.e > b.e;
    }
    return a.e < b.e;
}
// An integer times a value, rounded half up; false when it does not fit.
inline bool Scale(Real r, int v, int &out)
{
    const int64_t product = int64_t(r.m) * v;
    const int c = 32 - r.e;
    if (r.e == 32) { out = int(uint32_t(product)); return true; }
    if (r.e > 32) return false;
    if (c >= 63) { out = 0; return true; }
    const int64_t shifted = product >> c;
    const int round = int((product >> (c - 1)) & 1);
    const int64_t value = shifted + round;
    if (value > 0x7fffffff || value < -0x7fffffffll - 1) return false;
    out = int(value);
    return true;
}

// --- the Bezier stage of segment 32 with 28.4 output -----------------------
template <class Emit> bool FixedBezier(const int *c, Emit emit, unsigned depth = 0)
{
    using namespace Win98GdiPath;
    Forward f{};
    int x[4] = {c[0], c[2], c[4], c[6]}, y[4] = {c[1], c[3], c[5], c[7]};
    int minimum_x = x[0], minimum_y = y[0];
    for (unsigned i = 1; i < 4; ++i) { if (x[i] < minimum_x) minimum_x = x[i]; if (y[i] < minimum_y) minimum_y = y[i]; }
    int merged = 0;
    for (unsigned i = 0; i < 4; ++i) { merged |= int(unsigned(x[i]) - unsigned(minimum_x)) | int(unsigned(y[i]) - unsigned(minimum_y)); }
    if (!(unsigned(merged) & 0xffffc000u) && Setup(f, c))
    {
        // The 28.4 form keeps the origin as it is.
        f.origin_x = minimum_x;
        f.origin_y = minimum_y;
        Step(f);
        --f.steps;
        for (;;)
        {
            if (!emit(P{Sar(int(unsigned(f.ax) + 0x1000u), 13) + f.origin_x, Sar(int(unsigned(f.ay) + 0x1000u), 13) + f.origin_y}))
                return false;
            if (f.steps <= 0) return true;
            Adapt(f);
            Step(f);
            --f.steps;
        }
    }
    if (depth >= 32) return true;
    int left[8], right[8];
    for (unsigned axis = 0; axis < 2; ++axis)
    {
        const int p0 = c[axis], p1 = c[2 + axis], p2 = c[4 + axis], p3 = c[6 + axis];
        const int h1 = Sar(int(unsigned(p0) + unsigned(p1)), 1);
        const int h2 = Sar(int(unsigned(p0) + 2u * unsigned(p1) + unsigned(p2)), 2);
        const int h3 = Sar(int(unsigned(p0) + 3u * unsigned(p1) + 3u * unsigned(p2) + unsigned(p3)), 3);
        const int g1 = Sar(int(unsigned(p1) + 2u * unsigned(p2) + unsigned(p3)), 2);
        const int g2 = Sar(int(unsigned(p2) + unsigned(p3)), 1);
        left[axis] = p0; left[2 + axis] = h1; left[4 + axis] = h2; left[6 + axis] = h3;
        right[axis] = h3; right[2 + axis] = g1; right[4 + axis] = g2; right[6 + axis] = p3;
    }
    return FixedBezier(left, emit, depth + 1) && FixedBezier(right, emit, depth + 1);
}

// --- the input and output paths ---------------------------------------------
// GDI keeps a path as blocks: a block of lines or of Bezier points (flag 1),
// the first of a figure flagged 2, the last of a closed figure 4.
struct Block { U flags = 0; std::vector<P> points; };
struct Figure { std::vector<P> points; bool closed = false; };
struct Outline
{
    std::vector<Figure> figures;
    bool start = true; // the next point opens a figure
    void Add(P p)
    {
        if (start || figures.empty()) { figures.emplace_back(); start = false; }
        figures.back().points.push_back(p);
    }
    void Close() { if (!figures.empty()) figures.back().closed = true; }
};

// The pen flags of GDI's pen object, as Neo98 keeps them.
enum : U { CapFlat = 1, CapRound = 2, CapSquare = 4, JoinBevel = 8, JoinMiter = 0x10, JoinRound = 0x20 };
// GDI's own bits of the widener's flags.
enum : U { Identity = 0x40, MoreBlocks = 0x80, RoundPen = 0x100, StaticPen = 0x200, Failed = 0x400 };

struct Record
{
    U flags = 0;          // 1 the negated half, 2 square, 4 offset, 8 vertex
    int vertex = 0, dot1 = 0, dot2 = 0;
    P vector{}, tangent{}, square{}, offset{}, pen{};
};

class Widener
{
public:
    // flags: the pen's flags; width: its width in logical units; miter: the
    // DC's miter limit as IEEE bits; scale: window and viewport extents
    // (used when the mapping is not the identity).
    U flags;
    int width;
    uint32_t miter;
    int window_x = 1, window_y = 1, viewport_x = 1, viewport_y = 1;
    std::vector<Block> blocks;
    Outline left, right;

    Widener(U pen_flags, int pen_width, uint32_t miter_limit, bool identity)
        : flags(pen_flags | (identity ? Identity : 0)), width(pen_width), miter(miter_limit) {}

    bool Run()
    {
        if (blocks.empty()) return true;
        if (!Prepare()) return false;
        // the reader starts at the first point of the first block.
        block = 0;
        if (blocks.size() > 1) flags |= MoreBlocks;
        current = blocks[0].points.empty() ? P{0, 0} : blocks[0].points[0];
        index = 1;
        first = current;
        state = 1;
        if ((flags & JoinRound) && (flags & (CapRound | CapSquare))) flags |= RoundPen;
        if (!PenPolygon()) return false;
        return Walk();
    }

private:
    int wx = 0, wy = 0;
    Real sx, sy, half, limit;
    std::vector<P> pen;
    size_t block = 0, index = 0;
    std::vector<P> flat;
    size_t flat_index = 0;
    int event = 0, state = 0;
    P previous{}, current{}, first{}, end_tangent{};
    Record records[3];         // the figure's first segment, and two that alternate
    Record *before = nullptr, *now = nullptr;

    // GDI: the pen's extent in 28.4 and the check that
    // the path widened by it stays within 2^15 pixels.
    bool Prepare()
    {
        int w = width < 0 ? -width : width;
        width = w;
        if (!(flags & Identity))
        {
            sx = Div(FromInt(viewport_x << 4), FromInt(window_x));
            sy = Div(FromInt(viewport_y << 4), FromInt(window_y));
            int ex = 0, ey = 0;
            if (!Scale(sx, w, ex) || !Scale(sy, w, ey)) return false;
            wx = ex < 0 ? -ex : ex;
            wy = ey < 0 ? -ey : ey;
            const Real one{0x40000000, 2};
            sx = Div(one, sx);
            sy = Div(one, sy);
        }
        else
            wx = wy = w << 4;
        P extent{(wx >> 1) + 0x10, (wy >> 1) + 0x10};
        if (flags & (JoinMiter | CapSquare))
        {
            half = FromFixed(w << 3);
            if (flags & JoinMiter)
            {
                const Real l = FromIeee(miter);
                const Fixed x = ToFixed(Mul(FromFixed(extent.x), l));
                if (x.overflow) return false;
                extent.x = x.value;
                const Fixed y = ToFixed(Mul(FromFixed(extent.y), l));
                if (y.overflow) return false;
                extent.y = y.value;
                const Real lh = Mul(l, half);
                limit = Mul(lh, lh);
            }
        }
        if (extent.x < -0x80000 || extent.x > 0x7fff0 || extent.y < -0x80000 || extent.y > 0x7fff0) return false;
        bool any = false;
        P low{0, 0}, high{0, 0};
        for (const auto &b : blocks)
            for (const auto &p : b.points)
            {
                if (!any) { low = high = p; any = true; continue; }
                if (p.x < low.x) low.x = p.x;
                if (p.y < low.y) low.y = p.y;
                if (p.x > high.x) high.x = p.x;
                if (p.y > high.y) high.y = p.y;
            }
        const long long checks[4] = {(long long)low.x - extent.x, (long long)high.x + extent.x,
                                     (long long)low.y - extent.y, (long long)high.y + extent.y};
        for (long long c : checks)
            if (c < -0x80000 || c > 0x7fff0) return false;
        return true;
    }

    // GDI: the pen polygon.
    bool PenPolygon()
    {
        static const P t4[] = {{0, 8}, {8, 0}, {0, -8}, {-8, 0}};
        static const P t5[] = {{8, 16}, {16, 0}, {8, -16}, {-8, -16}, {-16, 0}};
        static const P t6[] = {{24, 8}, {24, -8}, {8, -24}, {-8, -24}, {-24, -8}, {-24, 8}};
        static const P t8[] = {{32, 8}, {32, -8}, {24, -24}, {8, -32}, {-8, -32}, {-24, -24}, {-32, -8}, {-32, 8}};
        static const P t10a[] = {{40, 8}, {40, -8}, {32, -24}, {24, -32}, {8, -40},
                                 {-8, -40}, {-24, -32}, {-32, -24}, {-40, -8}, {-40, 8}};
        static const P t10b[] = {{48, 8}, {48, -8}, {40, -24}, {24, -40}, {8, -48},
                                 {-8, -48}, {-24, -40}, {-40, -24}, {-48, -8}, {-48, 8}};
        if (wx == wy && wx < 0x68)
        {
            flags |= StaticPen;
            if (wx < 0x18) pen.assign(t4, t4 + 4);
            else if (wx < 0x28) pen.assign(t5, t5 + 5);
            else if (wx < 0x38) pen.assign(t6, t6 + 6);
            else if (wx < 0x48) pen.assign(t8, t8 + 8);
            else if (wx < 0x58) pen.assign(t10a, t10a + 10);
            else pen.assign(t10b, t10b + 10);
            return true;
        }
        const int rx = (wx + 1) >> 1, ry = (wy + 1) >> 1;
        const bool small_x = rx < 8, small_y = ry < 8;
        if (small_x || small_y)
        {
            pen.assign(t4, t4 + 4);
            if (small_x && small_y) { flags |= StaticPen; return true; }
            if (small_x) { pen[0].y = ry; pen[2].y = -ry; }
            else { pen[1].x = rx; pen[3].x = -rx; }
            return true;
        }
        const uint32_t k = 0x73fd2be2u;
        const int kx = int((uint64_t(uint32_t(rx)) * k) >> 32), ky = int((uint64_t(uint32_t(ry)) * k) >> 32);
        const int c[14] = {rx, 0, rx, ky - ry, rx - kx, -ry, 0, -ry, kx - rx, -ry, -rx, ky - ry, -rx, 0};
        pen.assign(2, P{0, 0});
        auto emit = [&](P q) { if (pen.size() >= 0x2000) return false; pen.push_back(q); return true; };
        if (!FixedBezier(c, emit) || !FixedBezier(c + 6, emit)) return false;
        const size_t n = pen.size();
        pen[0] = {-pen[n - 2].x, -pen[n - 2].y};
        pen[1] = {rx, 0};
        if (pen[n - 1].x + pen[1].x) pen[n - 1].x = -rx;
        if (pen[n - 1].y + pen[1].y) pen[n - 1].y = 0;
        return true;
    }

    // --- the vertices (segment 36) ---
    // The cross product of the tangent with the pen's edge i.
    void Cross(const Record &r, int i, int &sign, int &low) const
    {
        const int64_t dx = int64_t(int(unsigned(pen[i + 1].x) - unsigned(pen[i].x)));
        const int64_t dy = int64_t(int(unsigned(pen[i + 1].y) - unsigned(pen[i].y)));
        const int64_t c = int64_t(r.tangent.x) * dy - int64_t(r.tangent.y) * dx;
        sign = c < 0;
        low = int(uint32_t(uint64_t(c)));
    }
    // The vertex where the edges turn against the tangent.
    void Vertex(Record &r)
    {
        int hi = int(pen.size()) - 2, lo = 0, s0 = 0, d = 0, edi = 0;
        Cross(r, 0, s0, d);
        r.flags = (r.flags & ~1u) | U(s0);
        r.dot1 = d;
        r.dot2 = int(0u - unsigned(d));
        for (;;)
        {
            const int mid = lo + ((hi - lo) >> 1);
            int s = 0;
            Cross(r, mid, s, d);
            if (!(s ^ s0))
            {
                r.dot1 = d; lo = mid; edi = mid + 1;
                if (edi != hi) continue;
                break;
            }
            r.dot2 = d; hi = mid; edi = mid - 1;
            if (edi != lo) continue;
            edi = mid;
            break;
        }
        r.dot1 = r.dot1 < 0 ? int(0u - unsigned(r.dot1)) : r.dot1;
        r.dot2 = r.dot2 < 0 ? int(0u - unsigned(r.dot2)) : r.dot2;
        r.vertex = edi;
        r.flags |= 8;
        int x = pen[edi].x, y = pen[edi].y;
        if (s0 & 1) { x = -x; y = -y; }
        if (x >= 0) ++x;
        r.pen.x = (x + 3) & ~7;
        if (y >= 0) ++y;
        r.pen.y = (y + 3) & ~7;
    }
    // The offset, interpolated on the vertex's edge.
    void Offset(Record &r)
    {
        if (!(r.flags & 8)) Vertex(r);
        const P v = pen[r.vertex];
        P d;
        if (r.dot1 > r.dot2) d = {pen[r.vertex + 1].x - v.x, pen[r.vertex + 1].y - v.y};
        else d = {v.x - pen[r.vertex - 1].x, v.y - pen[r.vertex - 1].y};
        const P middle{v.x - (d.x >> 1), v.y - (d.y >> 1)};
        const uint32_t t = uint32_t(r.dot1), den = uint32_t(r.dot2) + t;
        auto part = [&](int component) {
            const uint32_t magnitude = component < 0 ? 0u - uint32_t(component) : uint32_t(component);
            const uint64_t product = uint64_t(magnitude) * t;
            uint32_t q = den ? uint32_t(product / den) : 0, rem = den ? uint32_t(product % den) : 0;
            if (int(rem) >= int(den >> 1)) ++q;
            return component < 0 ? -int(q) : int(q);
        };
        int x = part(d.x) + middle.x, y = part(d.y) + middle.y;
        if (r.flags & 1) { x = -x; y = -y; }
        if (x < 0) ++x;
        r.offset.x = (x + 3) & ~7;
        if (y >= 0) ++y;
        r.offset.y = (y + 3) & ~7;
        r.flags |= 4;
    }
    // Half the width along the tangent, for the square cap.
    void Square(Record &r)
    {
        const Real tx = FromFixed(r.tangent.x), ty = FromFixed(r.tangent.y);
        int ax = r.tangent.x, ay = r.tangent.y;
        if (!(flags & Identity)) { Scale(sx, r.tangent.x, ax); Scale(sy, r.tangent.y, ay); }
        else { ax = (ax + 8) >> 4; ay = (ay + 8) >> 4; }
        const Real fx = FromInt(ax), fy = FromInt(ay);
        Real length = Sqrt(Add(Mul(fy, fy), Mul(fx, fx)));
        if (length.m) length = Div(half, length);
        r.square = {ToFixed(Mul(length, tx)).value, ToFixed(Mul(length, ty)).value};
        r.flags |= 2;
    }
    void EnsureOffset(Record &r) { if (!(r.flags & 4)) Offset(r); }
    void EnsurePen(Record &r) { if (!(r.flags & 8)) Vertex(r); }
    void EnsureSquare(Record &r) { if (!(r.flags & 2)) Square(r); }
    // 1 when the turn from a to b is clockwise in device space.
    static int Turn(P a, P b)
    {
        if ((a.x ^ a.y ^ b.y ^ b.x) < 0) return (a.x ^ b.y) < 0 ? 1 : 0;
        const int64_t p1 = int64_t(a.x) * b.y, p2 = int64_t(a.y) * b.x;
        const int h1 = int(p1 >> 32), h2 = int(p2 >> 32);
        if (h1 == h2) return int(uint32_t(p1)) < int(uint32_t(p2)) ? 1 : 0;
        return h1 < h2 ? 1 : 0;
    }
    // Where the two offset lines meet, relative to the vertex.
    bool Intersect(P &out, const Record &a, const Record &b) const
    {
        const Real A = FromFixed(-b.vector.y), B = FromFixed(a.vector.x);
        const Real t1 = Mul(B, A);
        const Real C = FromFixed(b.vector.x), D = FromFixed(a.vector.y);
        const Real t2 = Mul(D, C);
        const Real det = Add(t2, t1);
        if (!det.m && !det.e) return false;
        const Real u1 = Mul(FromFixed(b.offset.y - a.offset.y), C);
        const Real u2 = Mul(FromFixed(b.offset.x - a.offset.x), A);
        const Real s = Div(Add(u2, u1), det);
        auto within = [](int v) { return v < 0x3ffff && v > -0x40000; };
        const Fixed x = ToFixed(Mul(s, B));
        if (x.overflow || !within(x.value) || !within(x.value + a.offset.x)) return false;
        const Fixed y = ToFixed(Mul(s, D));
        if (y.overflow || !within(y.value) || !within(y.value + a.offset.y)) return false;
        out = {x.value + a.offset.x, y.value + a.offset.y};
        return true;
    }
    // A miter point within the limit.
    bool WithinLimit(P m) const
    {
        int x = m.x, y = m.y;
        if (!(flags & Identity)) { Scale(sx, m.x, x); Scale(sy, m.y, y); }
        else { x = (x + 8) >> 4; y = (y + 8) >> 4; }
        const Real fx = FromInt(x), fy = FromInt(y);
        return !Greater(Add(Mul(fy, fy), Mul(fx, fx)), limit);
    }

    // --- adding points ---
    void Put(Outline &o, P base, const P *v, bool subtract)
    {
        if (!v) { o.Add(base); return; }
        o.Add(subtract ? P{base.x - v->x, base.y - v->y} : P{base.x + v->x, base.y + v->y});
    }
    // A vertex of the pen around the base point. On a whole pixel the
    // vertex moves a sixteenth towards the centre first.
    void PutVertex(Outline &o, P base, P v, int negate)
    {
        if ((base.x | base.y) & 0xf) { Put(o, base, &v, negate != 0); return; }
        if (negate) { v.x = -v.x; v.y = -v.y; }
        if (v.x > 0) --v.x; else if (v.x < 0) ++v.x;
        if (v.y > 0) --v.y; else if (v.x < 0) ++v.y;
        Put(o, base, &v, false);
    }

    // --- the reader: points, blocks, flattened curves, segments, events ---
    bool ReadPoint(P &out)
    {
        if (index < blocks[block].points.size()) { out = blocks[block].points[index++]; return true; }
        if (block + 1 >= blocks.size() || (blocks[block + 1].flags & 2)) return false;
        ++block;
        if (block + 1 >= blocks.size()) flags &= ~MoreBlocks;
        out = blocks[block].points[0];
        index = 1;
        return true;
    }
    bool NextBlock()
    {
        if (!(flags & MoreBlocks)) return false;
        ++block;
        if (block + 1 >= blocks.size()) flags &= ~MoreBlocks;
        index = 0;
        return true;
    }
    bool ReadFlat(P &out)
    {
        out = flat_index < flat.size() ? flat[flat_index] : out;
        ++flat_index;
        if (flat_index >= flat.size()) { flat.clear(); return false; }
        return true;
    }
    static void Segment(Record &r, P to, P from)
    {
        r = Record{};
        r.vector = {to.x - from.x, to.y - from.y};
        r.tangent = r.vector;
    }
    void Advance()
    {
        now = before == &records[1] ? &records[2] : &records[1];
        switch (state)
        {
        case 0:
        case 1:
        {
            if (!state) event = 3;
            else { event = 0; state = 0; }
            if (ReadPoint(current))
            {
                if (blocks[block].flags & 1)
                {
                    const P c0 = previous, c1 = current;
                    P c2 = c1, c3 = c1;
                    ReadPoint(c2);
                    ReadPoint(c3);
                    const int c[8] = {c0.x, c0.y, c1.x, c1.y, c2.x, c2.y, c3.x, c3.y};
                    flat.clear();
                    flat_index = 0;
                    FixedBezier(c, [&](P q) { if (flat.size() >= 0x2000) return false; flat.push_back(q); return true; });
                    if (!ReadFlat(current)) { Segment(*now, current, previous); state = 0; return; }
                    Segment(*now, current, previous);
                    now->tangent = {c1.x - c0.x, c1.y - c0.y};
                    end_tangent = {c3.x - c2.x, c3.y - c2.y};
                    state = 3;
                    return;
                }
                Segment(*now, current, previous);
                return;
            }
            state = 2;
            current = first;
            if (blocks[block].flags & 4) { event = 3; Segment(*now, current, previous); return; }
            event = 1;
            return;
        }
        case 2:
            event = (blocks[block].flags & 4) ? 2 : 6;
            now = &records[0];
            if (!NextBlock()) { state = 4; return; }
            ReadPoint(current);
            first = current;
            state = 1;
            return;
        case 3:
            event = 4;
            if (ReadFlat(current)) { Segment(*now, current, previous); return; }
            state = 0;
            Segment(*now, current, previous);
            now->tangent = end_tangent;
            return;
        case 4:
            event = 7;
            return;
        default:
            Segment(*now, current, previous);
            return;
        }
    }
    void Next()
    {
        previous = current;
        before = now;
        Advance();
        const int started = event;
        while (!now->vector.x && !now->vector.y && (event == 0 || event == 3 || event == 4)) Advance();
        if (!now->tangent.x && !now->tangent.y) now->tangent = now->vector;
        if (started) return;
        if (event != 2 && event != 1)
        {
            records[0] = *now;
            now = &records[0];
            event = 0;
            return;
        }
        if (event == 1) Advance();
        records[0] = Record{};
        records[0].vector = {16, 0};
        records[0].tangent = {16, 0};
        before = now = &records[0];
        event = 5;
    }

    // --- caps ---
    void RoundWalk(Record &r, int direction)
    {
        const bool whole = flags & RoundPen;
        int s = direction ? !(r.flags & 1) : int(r.flags & 1);
        const int n = int(pen.size());
        if (!whole && r.dot1 <= r.dot2) PutVertex(right, previous, pen[r.vertex], s);
        for (int i = r.vertex + 1; i < n; ++i) PutVertex(right, previous, pen[i], s);
        s = !s;
        for (int i = 1; i < r.vertex; ++i) PutVertex(right, previous, pen[i], s);
        if (!whole && r.dot1 > r.dot2) PutVertex(right, previous, pen[r.vertex], s);
    }
    const P *CapVertex(Record &r)
    {
        if (flags & RoundPen) { EnsurePen(r); return &r.pen; }
        EnsureOffset(r);
        return &r.offset;
    }
    void StartCap()
    {
        Record &r = *now;
        if (flags & CapSquare)
        {
            EnsureSquare(r);
            EnsureOffset(r);
            const P a{-r.square.x + r.offset.x, -r.square.y + r.offset.y}, b{-r.square.x - r.offset.x, -r.square.y - r.offset.y};
            Put(right, previous, &b, false);
            Put(right, previous, &a, false);
        }
        else if (flags & CapFlat)
        {
            EnsureOffset(r);
            Put(right, previous, &r.offset, true);
            Put(right, previous, &r.offset, false);
        }
        else if (flags & CapRound)
        {
            const P v = *CapVertex(r);
            Put(right, previous, &v, true);
            RoundWalk(r, 1);
            Put(right, previous, &v, false);
        }
    }
    void EndCap()
    {
        Record &r = *before;
        if (flags & CapSquare)
        {
            EnsureSquare(r);
            EnsureOffset(r);
            const P a{r.square.x + r.offset.x, r.square.y + r.offset.y}, b{r.square.x - r.offset.x, r.square.y - r.offset.y};
            Put(right, previous, &a, false);
            Put(right, previous, &b, false);
        }
        else if (flags & CapFlat)
        {
            EnsureOffset(r);
            Put(right, previous, &r.offset, false);
            Put(right, previous, &r.offset, true);
        }
        else if (flags & CapRound)
        {
            const P v = *CapVertex(r);
            Put(right, previous, &v, false);
            RoundWalk(r, 0);
            Put(right, previous, &v, true);
        }
    }

    // --- joins ---
    // The pen's vertices from a's to b's: forward onto the right side for a
    // clockwise turn, backward onto the left side otherwise.
    int Between(Record &a, Record &b, int first_too, int last_too, int clockwise)
    {
        int count = 0, s = int(a.flags & 1), i = a.vertex;
        const int n = int(pen.size());
        if (a.vertex == b.vertex && int(b.flags & 1) == s) return 0;
        if (clockwise)
        {
            if (last_too && a.dot1 <= a.dot2) PutVertex(right, previous, pen[i], s);
            ++i;
            for (;;)
            {
                if (!(b.vertex >= i && int(b.flags & 1) == s))
                {
                    while (n - 1 > i) { PutVertex(right, previous, pen[i], s); ++count; ++i; }
                    s = !s;
                    i = 1;
                    continue;
                }
                while (b.vertex > i) { PutVertex(right, previous, pen[i], s); ++count; ++i; }
                if (first_too && b.dot1 > b.dot2) PutVertex(right, previous, pen[i], s);
                return count;
            }
        }
        if (last_too && a.dot1 > a.dot2) PutVertex(left, previous, pen[i], !s);
        --i;
        for (;;)
        {
            if (!(b.vertex <= i && int(b.flags & 1) == s))
            {
                if (i > 0)
                {
                    count += i;
                    for (; i > 0; --i) PutVertex(left, previous, pen[i], !s);
                }
                s = !s;
                i = n - 2;
                continue;
            }
            while (i > b.vertex) { PutVertex(left, previous, pen[i], !s); ++count; --i; }
            if (first_too && b.dot1 <= b.dot2) PutVertex(left, previous, pen[i], !s);
            return count;
        }
    }
    void RoundJoin(int force, int turn)
    {
        Record &a = *before, &b = *now;
        const bool offsets = !(flags & RoundPen) && !force;
        const int words = offsets ? 1 : 0;
        P va, vb;
        if (offsets) { EnsureOffset(a); va = a.offset; EnsureOffset(b); vb = b.offset; }
        else { EnsurePen(a); va = a.pen; EnsurePen(b); vb = b.pen; }
        Put(right, previous, &va, false);
        Put(left, previous, &va, true);
        if (va.x == vb.x && va.y == vb.y) return;
        if (turn)
        {
            const int count = Between(a, b, words, words, turn);
            Put(left, previous, nullptr, true);
            if (!(flags & RoundPen))
            {
                Put(left, previous, &vb, true);
                if (count > 0) Between(b, a, words, words, !turn);
                Put(left, previous, &va, true);
                Put(left, previous, nullptr, true);
            }
        }
        else
        {
            const int count = Between(a, b, words, words, turn);
            Put(right, previous, nullptr, false);
            if (!(flags & RoundPen))
            {
                Put(right, previous, &vb, false);
                if (count > 0) Between(b, a, words, words, !turn);
                Put(right, previous, &va, false);
                Put(right, previous, nullptr, false);
            }
        }
        Put(right, previous, &vb, false);
        Put(left, previous, &vb, true);
    }
    void Join(int force)
    {
        Record &a = *before, &b = *now;
        const int turn = Turn(a.tangent, b.tangent);
        if ((flags & JoinRound) || force) { RoundJoin(force, turn); return; }
        EnsureOffset(a);
        EnsureOffset(b);
        Put(left, previous, &a.offset, true);
        Put(right, previous, &a.offset, false);
        if (b.offset.x == a.offset.x && b.offset.y == a.offset.y) return;
        if (!(flags & JoinBevel))
        {
            P m;
            if (Intersect(m, a, b) && WithinLimit(m))
            {
                if (turn) Put(right, previous, &m, false);
                else Put(left, previous, &m, true);
            }
        }
        if (turn) Put(left, previous, nullptr, true);
        else Put(right, previous, nullptr, false);
        Put(left, previous, &b.offset, true);
        Put(right, previous, &b.offset, false);
    }

    // --- the figures ---
    void AppendLeftBackwards()
    {
        for (size_t f = left.figures.size(); f-- > 0;)
            for (size_t i = left.figures[f].points.size(); i-- > 0;) right.Add(left.figures[f].points[i]);
        left = Outline{};
    }
    // The start cap's figure goes in front of the figure it belongs to.
    void CapInFront()
    {
        const size_t n = right.figures.size();
        if (n < 2) return;
        Figure cap = right.figures[n - 1], &body = right.figures[n - 2];
        cap.points.insert(cap.points.end(), body.points.begin(), body.points.end());
        cap.closed = body.closed;
        body = cap;
        right.figures.pop_back();
    }
    bool Walk()
    {
        for (;;)
        {
            Next();
            switch (event)
            {
            case 0: left.start = true; right.start = true; break;
            case 1: EndCap(); AppendLeftBackwards(); right.Close(); break;
            case 2:
                Join(0);
                right.Close();
                right.start = true;
                AppendLeftBackwards();
                right.Close();
                break;
            case 3: Join(0); break;
            case 4: Join(1); break;
            case 5:
                if (flags & CapRound)
                {
                    right.start = true;
                    StartCap();
                    EndCap();
                    right.Close();
                }
                break;
            case 6: right.start = true; StartCap(); CapInFront(); break;
            case 7: return !(flags & Failed);
            default: return false;
            }
        }
    }
};
} // namespace Win98GdiWiden
