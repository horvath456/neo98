// SPDX-License-Identifier: GPL-2.0-or-later
// The bitmaps of a printer DC: StretchDIBits, SetDIBitsToDevice, BitBlt and
// StretchBlt. A printer has no surface GDI could draw a bitmap into, so GDI
// gives the pixels to the driver: a driver with RC_STRETCHDIB takes a DIB and
// its BITMAPINFO in StretchDIB (DDI 28), once per rectangle of the clip
// region; SetDIBitsToDevice of a driver with RC_DIBTODEV and no stretch goes
// to DIBToDevice (DDI 21). A blit from a memory DC hands the driver the
// source's pixels the same way, as a DIB of the source rectangle; a
// monochrome source takes the text and background colours of the printer DC
// for its 0 and 1 bits, as a monochrome bitmap does on every colour device. A
// driver with neither entry (the text-only printer) draws no bitmap, and the
// call answers 0.
#include "x86_print.h"
#include "gdi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
namespace X86
{
using namespace Print;
namespace
{
constexpr unsigned RcDibToDev = 0x200, RcStretchDib = 0x2000;
constexpr unsigned WorkClip = 0x040;
// Whether a ternary raster operation reads its source.
bool UsesSource(unsigned rop) { return (((rop >> 2) ^ rop) & 0x330000) != 0; }
} // namespace

// The BITMAPINFO and the bits of a DIB copied into 16-bit blocks the driver
// can address, the bits in a huge block of tiled selectors.
bool Application::PrintDibBlocks(unsigned info, unsigned usage, unsigned bits, unsigned scans, PrintBlock &info_block,
                                 PrintBlock &bits_block)
{
    const unsigned header = Read32(info);
    if (header < 12 || header > 0x100)
        return false;
    int width = 0, height = 0;
    unsigned planes_bits = 0, compression = 0, used = 0, image = 0;
    if (header == 12)
    {
        width = short(Win16Word(info + 4));
        height = short(Win16Word(info + 6));
        planes_bits = Read32(info + 8) >> 16;
    }
    else
    {
        width = int(Read32(info + 4));
        height = int(Read32(info + 8));
        planes_bits = Read32(info + 12) >> 16;
        compression = Read32(info + 16);
        image = Read32(info + 20);
        used = Read32(info + 32);
    }
    const unsigned bit_count = planes_bits & 0xffff;
    unsigned colors = used ? used : bit_count <= 8 ? 1u << bit_count : 0;
    unsigned table = colors * (usage == 1 ? 2 : header == 12 ? 3 : 4);
    if (compression == 3 && header == 40)
        table = 12;
    const unsigned info_bytes = header + table;
    const unsigned stride = ((unsigned(width < 0 ? -width : width) * bit_count + 31) / 32) * 4;
    const unsigned rows = scans ? scans : unsigned(height < 0 ? -height : height);
    unsigned bits_bytes = compression == 1 || compression == 2 ? image : stride * rows;
    if (!info_bytes || !bits_bytes || bits_bytes > 0x4000000)
        return false;
    info_block = PrintAllocate(info_bytes);
    bits_block = PrintAllocate(bits_bytes);
    if (!info_block.selector || !bits_block.selector)
    {
        PrintRelease(info_block);
        PrintRelease(bits_block);
        return false;
    }
    unsigned char chunk[4096];
    for (unsigned done = 0; done < info_bytes;)
    {
        const unsigned n = info_bytes - done < sizeof chunk ? info_bytes - done : unsigned(sizeof chunk);
        Read(info + done, chunk, n);
        Store(info_block.memory + done, chunk, n);
        done += n;
    }
    for (unsigned done = 0; done < bits_bytes;)
    {
        const unsigned n = bits_bytes - done < sizeof chunk ? bits_bytes - done : unsigned(sizeof chunk);
        if (!Read(bits + done, chunk, n))
            memset(chunk, 0, n);
        Store(bits_block.memory + done, chunk, n);
        done += n;
    }
    return true;
}

// StretchDIB(lpPDevice, fGet, DestX, DestY, DestXE, DestYE, SrcX, SrcY,
// SrcXE, SrcYE, lpBits, lpBitmapInfo, lpConversionInfo, dwRop, lpBrush,
// lpDrawMode, lpClipRect) once per clip rectangle. Answers the driver's last
// answer, or 0.
int Application::PrintStretchDib(PrintDc &dc, const Gdi::RECT &dest, int sx, int sy, int sw, int sh,
                                 const PrintBlock &info, const PrintBlock &bits, unsigned rop)
{
    Gdi::RECT clips[64];
    const unsigned rects = PrintClipRects(dc, clips, 64);
    int answer = 0;
    const int left = dest.left < dest.right ? dest.left : dest.right, right = dest.left < dest.right ? dest.right : dest.left;
    const int top = dest.top < dest.bottom ? dest.top : dest.bottom, bottom = dest.top < dest.bottom ? dest.bottom : dest.top;
    for (unsigned i = 0; i < rects; ++i)
    {
        if (clips[i].right <= left || clips[i].left >= right || clips[i].bottom <= top || clips[i].top >= bottom)
            continue;
        // The clip the driver gets is cut by the destination, as GDI
        // passes it (PSCRIPT writes it as the image's clip).
        const unsigned clip = dc.work.memory + WorkClip;
        Win16Word(clip, unsigned(clips[i].left > left ? clips[i].left : left));
        Win16Word(clip + 2, unsigned(clips[i].top > top ? clips[i].top : top));
        Win16Word(clip + 4, unsigned(clips[i].right < right ? clips[i].right : right));
        Win16Word(clip + 6, unsigned(clips[i].bottom < bottom ? clips[i].bottom : bottom));
        bool ok = false;
        const unsigned bits_far = bits.Far(), info_far = info.Far(), brush = dc.brush.Far(), mode = dc.drawmode.Far(),
                       clip_far = dc.work.Far(WorkClip);
        const unsigned push[] = {dc.pdevice.selector, 0, 0, unsigned(dest.left) & 0xffff, unsigned(dest.top) & 0xffff,
                                 unsigned(dest.right - dest.left) & 0xffff, unsigned(dest.bottom - dest.top) & 0xffff,
                                 unsigned(sx) & 0xffff, unsigned(sy) & 0xffff, unsigned(sw) & 0xffff,
                                 unsigned(sh) & 0xffff, bits_far >> 16, bits_far & 0xffff, info_far >> 16,
                                 info_far & 0xffff, 0, 0, rop >> 16, rop & 0xffff, brush >> 16, brush & 0xffff,
                                 mode >> 16, mode & 0xffff, clip_far >> 16, clip_far & 0xffff};
        const int result = short(PrintCall(*dc.driver, DdiStretchDib, push, 25, ok) & 0xffff);
        if (!ok)
            return 0;
        answer = result;
    }
    return answer;
}

// StretchDIBits(hdc, x, y, w, h, xSrc, ySrc, wSrc, hSrc, lpBits, lpbmi,
// iUsage, dwRop) and SetDIBitsToDevice(hdc, x, y, w, h, xSrc, ySrc,
// uStartScan, cScanLines, lpBits, lpbmi, uUsage) of a printer DC.
bool Application::PrinterDibApi(PrintDc &dc, ApiName name, const unsigned *a, unsigned &result)
{
    result = 0;
    if (dc.information)
        return true;
    const bool stretch = API_IS(name, "StretchDIBits");
    const unsigned raster = PrintCaps(dc, 0x26);
    if (!(raster & (RcStretchDib | RcDibToDev)) || !a[10] || !a[9])
        return true;
    const unsigned rop = stretch ? a[12] : Gdi::SRCCOPY;
    if (!PrintPrepare(dc, false, true, false))
        return true;
    const int height = Read32(a[10]) == 12 ? short(Win16Word(a[10] + 6)) : int(Read32(a[10] + 8));
    const unsigned scans = stretch ? 0 : a[8];
    PrintBlock info, bits;
    if (!PrintDibBlocks(a[10], stretch ? a[11] : a[11], a[9], scans, info, bits))
        return true;
    Gdi::RECT dest = {int(a[1]), int(a[2]), int(a[1] + a[3]), int(a[2] + a[4])};
    Gdi::DeviceRect(dc.hdc, dest);
    if (getenv("NEO98_TRACE_PRINT") && log)
    {
        char line[200];
        const unsigned query[] = {dc.hdc};
        snprintf(line, sizeof line, "PRINT dib dest %d,%d %dx%d -> %d,%d,%d,%d src %d,%d %dx%d map %u", int(a[1]),
                 int(a[2]), int(a[3]), int(a[4]), dest.left, dest.top, dest.right, dest.bottom, int(a[5]), int(a[6]),
                 stretch ? int(a[7]) : int(a[3]), stretch ? int(a[8]) : int(a[4]), GdiApi("GetMapMode", query));
        log(line);
    }
    int sx = int(a[5]), sy = int(a[6]), sw = stretch ? int(a[7]) : int(a[3]), sh = stretch ? int(a[8]) : int(a[4]);
    if (!stretch)
    {
        // The scan lines from uStartScan on are the DIB the driver sees: the
        // source rectangle moves down by them, and the header says as many
        // lines as there are.
        const int start = int(a[7]), lines = int(a[8]);
        const int dib_height = height < 0 ? -height : height;
        sy = sy - start;
        if (Read32(info.memory) != 12)
            Write32(info.memory + 8, unsigned(height < 0 ? -lines : lines));
        (void)dib_height;
    }
    if (raster & RcStretchDib)
    {
        const int answer = PrintStretchDib(dc, dest, sx, sy, sw, sh, info, bits, rop);
        result = answer > 0 ? (stretch ? unsigned(abs(int(a[8]))) : a[8]) : 0;
    }
    PrintRelease(info);
    PrintRelease(bits);
    return true;
}

// A monochrome source goes to the driver as it is, a GDI BITMAP of 32 bytes
// (bmType 0, the width, height and bytes of a row in WORDs, one plane of one
// bit, the bits top down in a huge block): BitBlt(lpDestDev, DestX, DestY,
// lpSrcDev, SrcX, SrcY, XExt, YExt, Rop3, lpPBrush, lpDrawMode) for each
// rectangle of the clip region the destination meets, the source moved with
// it, and StretchBlt(lpDestDev, DestX, DestY, DestXE, DestYE, lpSrcDev, SrcX,
// SrcY, SrcXE, SrcYE, Rop3, lpPBrush, lpDrawMode, lpClipRect) once per
// rectangle. The driver takes the text and background colours of the DC for
// the 0 and 1 bits (PSCRIPT writes an imagemask).
bool Application::PrintMonoBlit(PrintDc &dc, bool stretch, const unsigned *a, unsigned bitmap, int width, int height)
{
    const unsigned source = a[5];
    const unsigned stride = ((unsigned(width) + 31) / 32) * 4, row = ((unsigned(width) + 15) / 16) * 2;
    const unsigned scratch = Allocate(48 + stride * unsigned(height));
    if (!scratch)
        return false;
    unsigned char header[48] = {};
    const int fields[3] = {40, width, height};
    memcpy(header, fields, 12);
    header[12] = 1;
    header[14] = 1;
    Store(scratch, header, 48);
    const unsigned get[] = {source, bitmap, 0, unsigned(height), scratch + 48, scratch, 0};
    bool ok = GdiApi("GetDIBits", get) != 0;
    // A DIB's colour table says which index is black; a DDB's 0 is black.
    unsigned first = 0;
    Read(scratch + 40, &first, 4);
    const bool flip = (first & 0xffffff) != 0;
    PrintBlock bits = ok ? PrintAllocate(row * unsigned(height)) : PrintBlock{};
    PrintBlock info = ok ? PrintAllocate(32) : PrintBlock{};
    ok = ok && bits.selector && info.selector && PrintPrepare(dc, false, true, false);
    if (ok)
    {
        unsigned char line[0x2000];
        for (int y = 0; y < height && row <= sizeof line; ++y)
        {
            Read(scratch + 48 + unsigned(height - 1 - y) * stride, line, row);
            if (flip)
                for (unsigned i = 0; i < row; ++i)
                    line[i] = (unsigned char)~line[i];
            Store(bits.memory + unsigned(y) * row, line, row);
        }
        unsigned char bm[32] = {};
        bm[2] = (unsigned char)width;
        bm[3] = (unsigned char)(width >> 8);
        bm[4] = (unsigned char)height;
        bm[5] = (unsigned char)(height >> 8);
        bm[6] = (unsigned char)row;
        bm[7] = (unsigned char)(row >> 8);
        bm[8] = 1;
        bm[9] = 1;
        const unsigned far_bits = bits.Far(), plane = row * unsigned(height);
        memcpy(bm + 10, &far_bits, 4);
        memcpy(bm + 14, &plane, 4);
        Store(info.memory, bm, sizeof bm);
        Gdi::RECT dest = {int(a[1]), int(a[2]), int(a[1] + a[3]), int(a[2] + a[4])};
        Gdi::DeviceRect(dc.hdc, dest);
        Gdi::RECT from = {int(a[6]), int(a[7]), int(a[6] + (stretch ? a[8] : a[3])), int(a[7] + (stretch ? a[9] : a[4]))};
        Gdi::DeviceRect(source, from);
        const unsigned rop = stretch ? a[10] : a[8];
        const unsigned src_far = info.Far(), brush = dc.brush.Far(), mode = dc.drawmode.Far();
        Gdi::RECT clips[64];
        const unsigned rects = PrintClipRects(dc, clips, 64);
        for (unsigned i = 0; i < rects && ok; ++i)
        {
            if (stretch)
            {
                // The clip cut by the destination, as for StretchDIB.
                const int dl = dest.left < dest.right ? dest.left : dest.right, dr = dest.left < dest.right ? dest.right : dest.left;
                const int dt = dest.top < dest.bottom ? dest.top : dest.bottom, db = dest.top < dest.bottom ? dest.bottom : dest.top;
                const int cl = clips[i].left > dl ? clips[i].left : dl, ct = clips[i].top > dt ? clips[i].top : dt;
                const int cr = clips[i].right < dr ? clips[i].right : dr, cb = clips[i].bottom < db ? clips[i].bottom : db;
                if (cl >= cr || ct >= cb)
                    continue;
                const unsigned clip = dc.work.memory + WorkClip;
                Win16Word(clip, unsigned(cl));
                Win16Word(clip + 2, unsigned(ct));
                Win16Word(clip + 4, unsigned(cr));
                Win16Word(clip + 6, unsigned(cb));
                const unsigned clip_far = dc.work.Far(WorkClip);
                const unsigned push[] = {dc.pdevice.selector, 0, unsigned(dest.left) & 0xffff, unsigned(dest.top) & 0xffff,
                                         unsigned(dest.right - dest.left) & 0xffff,
                                         unsigned(dest.bottom - dest.top) & 0xffff, src_far >> 16, src_far & 0xffff,
                                         unsigned(from.left) & 0xffff, unsigned(from.top) & 0xffff,
                                         unsigned(from.right - from.left) & 0xffff,
                                         unsigned(from.bottom - from.top) & 0xffff, rop >> 16, rop & 0xffff,
                                         brush >> 16, brush & 0xffff, mode >> 16, mode & 0xffff, clip_far >> 16,
                                         clip_far & 0xffff};
                PrintCall(*dc.driver, DdiStretchBlt, push, 20, ok);
                continue;
            }
            const int left = dest.left > clips[i].left ? dest.left : clips[i].left;
            const int top = dest.top > clips[i].top ? dest.top : clips[i].top;
            const int right = dest.right < clips[i].right ? dest.right : clips[i].right;
            const int bottom = dest.bottom < clips[i].bottom ? dest.bottom : clips[i].bottom;
            if (left >= right || top >= bottom)
                continue;
            const unsigned push[] = {dc.pdevice.selector, 0, unsigned(left) & 0xffff, unsigned(top) & 0xffff,
                                     src_far >> 16, src_far & 0xffff, unsigned(from.left + left - dest.left) & 0xffff,
                                     unsigned(from.top + top - dest.top) & 0xffff, unsigned(right - left),
                                     unsigned(bottom - top), rop >> 16, rop & 0xffff, brush >> 16, brush & 0xffff,
                                     mode >> 16, mode & 0xffff};
            PrintCall(*dc.driver, DdiBitBlt, push, 16, ok);
        }
    }
    PrintRelease(bits);
    PrintRelease(info);
    Free(scratch);
    return ok;
}

// A pattern brush on a printer: PSCRIPT realizes no BS_PATTERN brush, and
// GDI fills a PatBlt with it tile by tile, each tile a blit of the pattern's
// monochrome bitmap aligned to the brush origin and cut by the rectangle, row
// after row (16 by 16 for the bitmap of CreatePatternBrush; measured).
bool Application::PrintPatternFill(PrintDc &dc, unsigned brush, const Gdi::RECT &area)
{
    const unsigned bytes = Gdi::PatternBrushDib(brush, nullptr, 0);
    if (!bytes)
        return false;
    unsigned char *dib = static_cast<unsigned char *>(malloc(bytes));
    if (!dib || Gdi::PatternBrushDib(brush, dib, bytes) != bytes)
    {
        free(dib);
        return false;
    }
    int width = 0, height = 0;
    memcpy(&width, dib + 4, 4);
    memcpy(&height, dib + 8, 4);
    const unsigned depth = dib[14] | dib[15] << 8;
    if (depth != 1 || width <= 0 || height <= 0 || !PrintPrepare(dc, false, false, false))
    {
        free(dib);
        return false;
    }
    // The 1 bits of the brush's DIB are white (its colour table is black and
    // white), as in a monochrome bitmap.
    const unsigned stride = ((unsigned(width) + 31) / 32) * 4, row = ((unsigned(width) + 15) / 16) * 2;
    PrintBlock bits = PrintAllocate(row * unsigned(height)), info = PrintAllocate(32);
    bool ok = bits.selector && info.selector;
    if (ok)
    {
        for (int y = 0; y < height; ++y)
            Store(bits.memory + unsigned(y) * row, dib + 48 + unsigned(height - 1 - y) * stride, row);
        unsigned char bm[32] = {};
        bm[2] = (unsigned char)width;
        bm[3] = (unsigned char)(width >> 8);
        bm[4] = (unsigned char)height;
        bm[5] = (unsigned char)(height >> 8);
        bm[6] = (unsigned char)row;
        bm[7] = (unsigned char)(row >> 8);
        bm[8] = 1;
        bm[9] = 1;
        const unsigned far_bits = bits.Far(), plane = row * unsigned(height);
        memcpy(bm + 10, &far_bits, 4);
        memcpy(bm + 14, &plane, 4);
        Store(info.memory, bm, sizeof bm);
    }
    Gdi::POINT origin = {};
    Gdi::GetBrushOrgEx(dc.hdc, &origin);
    auto floor_to = [](int value, int base, int step) {
        int n = (value - base) / step;
        if ((value - base) % step < 0)
            --n;
        return base + n * step;
    };
    Gdi::RECT clips[64];
    const unsigned rects = PrintClipRects(dc, clips, 64);
    const unsigned src_far = info.Far(), mode = dc.drawmode.Far();
    for (int y = floor_to(area.top, origin.y, height); ok && y < area.bottom; y += height)
        for (int x = floor_to(area.left, origin.x, width); ok && x < area.right; x += width)
            for (unsigned i = 0; i < rects && ok; ++i)
            {
                int left = x > area.left ? x : area.left, top = y > area.top ? y : area.top;
                int right = x + width < area.right ? x + width : area.right;
                int bottom = y + height < area.bottom ? y + height : area.bottom;
                if (left < clips[i].left) left = clips[i].left;
                if (top < clips[i].top) top = clips[i].top;
                if (right > clips[i].right) right = clips[i].right;
                if (bottom > clips[i].bottom) bottom = clips[i].bottom;
                if (left >= right || top >= bottom)
                    continue;
                const unsigned rop = Gdi::SRCCOPY;
                const unsigned push[] = {dc.pdevice.selector, 0, unsigned(left) & 0xffff, unsigned(top) & 0xffff,
                                         src_far >> 16, src_far & 0xffff, unsigned(left - x), unsigned(top - y),
                                         unsigned(right - left), unsigned(bottom - top), rop >> 16, rop & 0xffff, 0, 0,
                                         mode >> 16, mode & 0xffff};
                PrintCall(*dc.driver, DdiBitBlt, push, 16, ok);
            }
    PrintRelease(bits);
    PrintRelease(info);
    free(dib);
    return ok;
}

// BitBlt(hdc, x, y, w, h, hdcSrc, xSrc, ySrc, rop) and StretchBlt(hdc, x, y,
// w, h, hdcSrc, xSrc, ySrc, wSrc, hSrc, rop) of a printer DC.
bool Application::PrinterBlitApi(PrintDc &dc, ApiName name, const unsigned *a, unsigned &result)
{
    result = 0;
    if (dc.information)
        return true;
    const bool stretch = API_IS(name, "StretchBlt");
    const unsigned rop = stretch ? a[10] : a[8];
    if (!UsesSource(rop))
    {
        result = PrinterPatBlt(dc, int(a[1]), int(a[2]), int(a[3]), int(a[4]), rop);
        return true;
    }
    const unsigned source = a[5];
    if (!source || PrinterDC(source) || !(PrintCaps(dc, 0x26) & RcStretchDib))
        return true;
    const unsigned bitmap = unsigned(Gdi::GetCurrentObject(source, 7));
    int bitmap_width = 0, bitmap_height = 0;
    if (!bitmap || !Gdi::BitmapDimensions(bitmap, bitmap_width, bitmap_height))
        return true;
    unsigned object[6] = {};
    if (!Gdi::BitmapInfo(bitmap, object))
        return true;
    const unsigned depth = (object[4] >> 16) * (object[4] & 0xffff) == 1 ? 1 : 24;
    if (depth == 1)
    {
        result = PrintMonoBlit(dc, stretch, a, bitmap, bitmap_width, bitmap_height);
        return true;
    }
    // The source rectangle in the source DC's device units.
    Gdi::RECT from = {int(a[6]), int(a[7]), int(a[6] + (stretch ? a[8] : a[3])), int(a[7] + (stretch ? a[9] : a[4]))};
    Gdi::DeviceRect(source, from);
    const unsigned stride = ((unsigned(bitmap_width) * depth + 31) / 32) * 4;
    const unsigned info_bytes = 40 + (depth == 1 ? 8 : 0), bits_bytes = stride * unsigned(bitmap_height);
    const unsigned scratch = Allocate(info_bytes + bits_bytes);
    if (!scratch)
        return true;
    unsigned char header[48] = {};
    const int fields[3] = {40, bitmap_width, bitmap_height};
    memcpy(header, fields, 12);
    header[12] = 1;
    header[14] = (unsigned char)depth;
    Store(scratch, header, 40);
    const unsigned get[] = {source, bitmap, 0, unsigned(bitmap_height), scratch + info_bytes, scratch, 0};
    if (!GdiApi("GetDIBits", get))
    {
        Free(scratch);
        return true;
    }
    if (depth == 1)
    {
        // 0 bits print in the text colour of the printer DC, 1 bits in its
        // background colour.
        const unsigned text = Gdi::GetTextColor(dc.hdc), back = Gdi::GetBkColor(dc.hdc);
        const unsigned quads[2] = {(text & 0xff) << 16 | (text & 0xff00) | (text >> 16 & 0xff),
                                   (back & 0xff) << 16 | (back & 0xff00) | (back >> 16 & 0xff)};
        Store(scratch + 40, quads, 8);
        Write32(scratch + 32, 2);
    }
    Write32(scratch + 8, unsigned(bitmap_height));
    unsigned brush_ok = PrintPrepare(dc, false, true, false);
    PrintBlock info, bits;
    if (brush_ok && PrintDibBlocks(scratch, 0, scratch + info_bytes, 0, info, bits))
    {
        Gdi::RECT dest = {int(a[1]), int(a[2]), int(a[1] + a[3]), int(a[2] + a[4])};
        Gdi::DeviceRect(dc.hdc, dest);
        // A DIB counts its rows from the bottom.
        const int sw = from.right - from.left, sh = from.bottom - from.top;
        const int sy = bitmap_height - from.top - sh;
        result = PrintStretchDib(dc, dest, from.left, sy, sw, sh, info, bits, rop) > 0;
        PrintRelease(info);
        PrintRelease(bits);
    }
    Free(scratch);
    return true;
}
} // namespace X86
