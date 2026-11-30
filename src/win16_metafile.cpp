// SPDX-License-Identifier: GPL-2.0-or-later
// 16-bit metafiles. On Windows 98, an HMETAFILE is a global-heap handle
// containing the metafile image. SetMetaFileBits returns that handle
// unchanged; GetMetaFileBits validates and returns it or zero. Validation
// checks mtType (1 or 2), mtHeaderSize (9), and mtVersion (0x0300 or 0x0100).
// DeleteMetaFile frees the block without validation. PlayMetaFile locks and
// reads the block, while SetMetaFileBitsBetter copies it and leaves ownership
// with the caller.
// Use the same global block as the 16-bit handle. When native playback is
// needed, import its bytes through SetMetaFileBitsEx and release the
// temporary native handle afterwards. Recording, playback and record formats
// are implemented in src/x86_gdi_metafile.cpp.
#include "win16_machine.h"
#include "win98_ne_task.h"
#include "win98_win16_user.h"
#include "x86_app.h"
#include "gdi.h"
#include <string.h>

namespace X86
{
namespace
{
// The three header words checked by Windows 98 metafile validation and their
// offsets in the image.
constexpr unsigned TypeWord = 0, HeaderWord = 2, VersionWord = 4;
} // namespace

// Read and validate the metafile header.
bool Application::Win16MetafileValid(unsigned handle)
{
    if (!handle || !win16.state)
        return false;
    auto *block = Win16GlobalBlock(handle);
    if (!block || !block->memory || block->size < 18)
        return false;
    const unsigned type = Win16Word(block->memory + TypeWord);
    const unsigned header = Win16Word(block->memory + HeaderWord);
    const unsigned version = Win16Word(block->memory + VersionWord);
    return (type == 1 || type == 2) && header == 9 && (version == 0x300 || version == 0x100);
}
// Create a native metafile from a global block. The caller releases it with
// Win16MetafileRelease.
unsigned Application::Win16MetafileNative(unsigned handle)
{
    if (!Win16MetafileValid(handle))
        return 0;
    auto *block = Win16GlobalBlock(handle);
    // mtSize counts words and gives the image length. GlobalAlloc rounds to
    // sixteen bytes, so the block can be larger.
    const unsigned words = Win16Word(block->memory + 6) | (Win16Word(block->memory + 8) << 16);
    unsigned bytes = words * 2;
    if (!bytes || bytes > block->size)
        bytes = block->size;
    const unsigned a[] = {bytes, block->memory};
    return Api("SetMetaFileBitsEx", a);
}
void Application::Win16MetafileRelease(unsigned native)
{
    if (!native)
        return;
    const unsigned a[] = {native};
    Api("DeleteMetaFile", a);
}
// Convert a native metafile into a 16-bit global-heap block containing its
// image. The native metafile is no longer needed afterwards.
unsigned Application::Win16MetafileWrap(unsigned native)
{
    if (!native)
        return 0;
    const unsigned measure[] = {native, 0, 0};
    const unsigned bytes = Api("GetMetaFileBitsEx", measure);
    if (!bytes)
    {
        Win16MetafileRelease(native);
        return 0;
    }
    const unsigned handle = Win16GlobalAlloc(Win98NeTask::Moveable, bytes);
    auto *block = handle ? Win16GlobalBlock(handle) : nullptr;
    if (!block || !block->memory)
    {
        if (handle)
            Win16GlobalFree(handle);
        Win16MetafileRelease(native);
        return 0;
    }
    const unsigned copy[] = {native, block->size, block->memory};
    const unsigned written = Api("GetMetaFileBitsEx", copy);
    Win16MetafileRelease(native);
    if (written != bytes)
    {
        Win16GlobalFree(handle);
        return 0;
    }
    return handle;
}
bool Application::Win16MetafileCall(unsigned ordinal, const Win16Frame &frame, unsigned &result,
                                    unsigned words)
{
    auto arg = [&](unsigned position) { return frame.Word(words - 1 - position); };
    auto pointer = [&](unsigned position) { return frame.Pointer(words - 2 - position); };
    result = 0;
    switch (ordinal)
    {
    case 125: // CreateMetaFile(name): a recording device context, GDI.
    {
        const unsigned a[] = {pointer(0)};
        result = Api("CreateMetaFileA", a);
        return true;
    }
    case 126: // CloseMetaFile(hdc), GDI.
    {
        const unsigned a[] = {arg(0)};
        result = Win16MetafileWrap(Api("CloseMetaFile", a));
        return true;
    }
    case 124: // GetMetaFile(name), GDI.
    {
        const unsigned a[] = {pointer(0)};
        result = Win16MetafileWrap(Api("GetMetaFileA", a));
        return true;
    }
    case 151: // CopyMetaFile(metafile, name), GDI.
    {
        const unsigned native = Win16MetafileNative(arg(0));
        if (!native)
            return true;
        const unsigned a[] = {native, pointer(1)};
        const unsigned copy = Api("CopyMetaFileA", a);
        Win16MetafileRelease(native);
        result = Win16MetafileWrap(copy);
        return true;
    }
    case 123: // PlayMetaFile(hdc, metafile), GDI.
    {
        const unsigned native = Win16MetafileNative(arg(1));
        if (!native)
            return true;
        const unsigned a[] = {arg(0), native};
        result = Api("PlayMetaFile", a);
        Win16MetafileRelease(native);
        return true;
    }
    case 127: // DeleteMetaFile(metafile), GDI.
    {
        const unsigned handle = arg(0);
        if (!handle)
            return true;
        Win16GlobalFree(handle);
        result = 1;
        return true;
    }
    case 159: // GetMetaFileBits(metafile), GDI.
        result = Win16MetafileValid(arg(0)) ? arg(0) : 0;
        return true;
    case 160: // SetMetaFileBits(memory), GDI: the handle is the answer.
        result = arg(0);
        return true;
    case 196: // SetMetaFileBitsBetter(memory), GDI: GDI keeps a copy.
    {
        const unsigned handle = arg(0);
        auto *block = handle ? Win16GlobalBlock(handle) : nullptr;
        if (!block || !block->memory || !block->size)
            return true;
        // Allocation can move the block table. Save the address and size
        // first.
        const unsigned source = block->memory, size = block->size;
        const unsigned copy = Win16GlobalAlloc(Win98NeTask::Moveable, size);
        auto *target = copy ? Win16GlobalBlock(copy) : nullptr;
        if (!target || !target->memory)
        {
            if (copy)
                Win16GlobalFree(copy);
            return true;
        }
        const unsigned destination = target->memory;
        auto *bytes = new unsigned char[size];
        const bool copied = Read(source, bytes, size) && Store(destination, bytes, size);
        delete[] bytes;
        if (!copied)
        {
            Win16GlobalFree(copy);
            return true;
        }
        result = copy;
        return true;
    }
    case 410: // IsValidMetaFile(metafile), GDI.
        result = Win16MetafileValid(arg(0)) ? 1 : 0;
        return true;
    default:
        return false;
    }
}
} // namespace X86
namespace X86
{
// GDI.EXE's entries for the records of a metafile, LineDDA, the outline
// metrics, the current palette and enhanced metafiles, as Windows 98 SE
// answers them (tools/windows_entries3_win16_fixture.asm):
// - EnumMetaFile hands the callback (hdc, the handle table, the record in
//   the metafile's own block, the number of objects, lParam) for each record
//   but the last, empty one, and answers 0 as soon as the callback does, 1
//   otherwise; the objects the records made go with the table.
// - PlayMetaFileRecord plays one record with the table of 16-bit handles.
// - LineDDA calls the procedure (x, y, lParam) for each point of the line
//   but the last, as GDI32's LineDDA does.
// - GetOutlineTextMetrics answers the 16-bit OUTLINETEXTMETRIC: words where
//   the 32-bit one has DWORDs, its strings after 72h bytes; the size without
//   a buffer, TRUE with one, 0 for a font without outlines.
// - IsDCCurrentPalette: the DC holds the palette of the foreground.
// - DeleteEnhMetaFile of no enhanced metafile answers 0.
bool Application::Win16GdiRecordCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    switch (ordinal)
    {
    case 175: // EnumMetaFile(hdc, hmf, lpfn, lParam), retf 0Ch
    {
        words = 6;
        result = 0;
        const unsigned hdc = frame.Word(5), metafile = frame.Word(4), procedure = frame.Long(2),
                       parameter = frame.Long(0);
        if (!procedure || !Win16MetafileValid(metafile))
            return true;
        auto *block = Win16GlobalBlock(metafile);
        const unsigned header = Win16Word(block->memory + 2) * 2, objects = Win16Word(block->memory + 10);
        const unsigned table = Win16GlobalAlloc(0x42, (objects ? objects : 1) * 2);
        auto *handles = table ? Win16GlobalBlock(table) : nullptr;
        if (!handles || !handles->memory)
            return true;
        const unsigned image = block->handle, table_selector = handles->selector;
        result = 1;
        for (unsigned at = header; state != Failed && state != Exited;)
        {
            block = Win16GlobalBlock(image);
            if (!block || !block->memory || at + 6 > block->size)
                break;
            const unsigned size = Read32(block->memory + at), function = Win16Word(block->memory + at + 4);
            if (!function || size < 3 || at + size * 2 > block->size)
                break;
            const unsigned arguments[] = {hdc, table_selector, 0, block->selector, at, objects,
                                          parameter >> 16, parameter & 0xffff};
            if (!(Win16CallPascal(procedure, arguments, 8, ~0u) & 0xffff))
            {
                result = 0;
                break;
            }
            at += size * 2;
        }
        if (state == Failed)
            return false;
        if ((handles = Win16GlobalBlock(table)) && handles->memory)
            for (unsigned i = 0; i < objects; ++i)
                if (const unsigned object = Win16Word(handles->memory + i * 2))
                {
                    const unsigned a[] = {object};
                    GdiApi("DeleteObject", a);
                }
        Win16GlobalFree(table);
        return true;
    }
    case 176: // PlayMetaFileRecord(hdc, lpHandleTable, lpRecord, nObjects), retf 0Ch
    {
        words = 6;
        result = 0;
        const unsigned hdc = frame.Word(5), table = frame.Pointer(3), record = frame.Pointer(1),
                       objects = frame.Word(0);
        if (!record || (objects && !table))
            return true;
        const unsigned wide = Allocate((objects ? objects : 1) * 4);
        if (!wide)
            return true;
        for (unsigned i = 0; i < objects; ++i)
            Write32(wide + i * 4, Win16Word(table + i * 2));
        const unsigned a[] = {hdc, wide, record, objects};
        result = GdiApi("PlayMetaFileRecord", a);
        for (unsigned i = 0; i < objects && state != Failed; ++i)
            Win16Word(table + i * 2, Read32(wide + i * 4) & 0xffff);
        Free(wide);
        return true;
    }
    case 100: // LineDDA(x1, y1, x2, y2, lpfn, lParam), retf 10h
    {
        words = 8;
        result = 0;
        const int x1 = short(frame.Word(7)), y1 = short(frame.Word(6)), x2 = short(frame.Word(5)),
                  y2 = short(frame.Word(4));
        const unsigned procedure = frame.Long(2), parameter = frame.Long(0);
        if (!procedure)
            return true;
        // The analyser of GDI32's LineDDA (src/x86_gdi32_gates.cpp).
        const int dx = x2 - x1, dy = y2 - y1;
        const int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
        const int adx = short(dx < 0 ? -dx : dx), ady = short(dy < 0 ? -dy : dy);
        const bool y_major = ady >= adx;
        const int major = y_major ? ady : adx, minor = y_major ? adx : ady;
        int e = y2 >= y1 ? major >> 1 : (major + 1) >> 1;
        int x = x1, y = y1;
        for (int i = 0; i < major && state != Failed && state != Exited; ++i)
        {
            const unsigned arguments[] = {unsigned(x) & 0xffff, unsigned(y) & 0xffff, parameter >> 16,
                                          parameter & 0xffff};
            Win16CallPascal(procedure, arguments, 4, ~0u);
            if (y_major) y = short(y + sy); else x = short(x + sx);
            e = short(e - minor);
            if (y2 >= y1 ? e < 0 : e <= 0)
            {
                e = short(e + major);
                if (y_major) x = short(x + sx); else y = short(y + sy);
            }
        }
        return state != Failed;
    }
    case 308: // GetOutlineTextMetrics(hdc, cbData, lpOTM), retf 8
    {
        words = 4;
        result = 0;
        const unsigned hdc = frame.Word(3), capacity = frame.Word(2), out = frame.Pointer(0);
        const unsigned measure[] = {hdc, 0, 0};
        const unsigned wide_size = GdiApi("GetOutlineTextMetricsA", measure);
        if (!wide_size || wide_size < 212 || wide_size > 4096)
            return true;
        const unsigned wide = Allocate(wide_size);
        if (!wide)
            return true;
        const unsigned fill[] = {hdc, wide_size, wide};
        unsigned char m[4096] = {}, n[4096] = {};
        if (!GdiApi("GetOutlineTextMetricsA", fill) || !Read(wide, m, wide_size))
        {
            Free(wide);
            return true;
        }
        Free(wide);
        const auto get = [&](unsigned at) { unsigned v; memcpy(&v, m + at, 4); return v; };
        const auto put16 = [&](unsigned at, unsigned v) { n[at] = v & 0xff; n[at + 1] = (v >> 8) & 0xff; };
        constexpr unsigned Head = 0x72, Strings32 = 212;
        const unsigned size = wide_size - Strings32 + Head;
        put16(0, size);
        // TEXTMETRIC of the 16-bit side: eight words, the nine bytes from
        // tmItalic on, then tmOverhang and the two aspects.
        for (unsigned i = 0; i < 8; ++i) put16(2 + i * 2, get(4 + i * 4));
        const unsigned char bytes[9] = {m[4 + 48], m[4 + 49], m[4 + 50], m[4 + 44], m[4 + 45],
                                        m[4 + 46], m[4 + 47], m[4 + 51], m[4 + 52]};
        memcpy(n + 18, bytes, 9);
        for (unsigned i = 0; i < 3; ++i) put16(27 + i * 2, get(4 + 32 + i * 4));
        n[33] = m[60];               // otmFiller
        memcpy(n + 34, m + 61, 10);  // PANOSE
        // From otmfsSelection on: DWORDs at 72 become words at 2Ch, the
        // string offsets at 196 those at 6Ah.
        for (unsigned i = 0; i < 31; ++i) put16(44 + i * 2, get(72 + i * 4));
        // GDI.EXE puts otmsUnderscorePosition before otmsUnderscoreSize
        // (measured: -2 at 66h and 1 at 68h for Arial, which GDI32 answers
        // as size 1 and position -2).
        put16(102, get(192));
        put16(104, get(188));
        for (unsigned i = 0; i < 4; ++i)
        {
            const unsigned offset = get(196 + i * 4);
            put16(106 + i * 2, offset >= Strings32 ? offset - Strings32 + Head : 0);
        }
        memcpy(n + Head, m + Strings32, wide_size - Strings32);
        if (!capacity || !out)
        {
            result = size;
            return true;
        }
        Store(out, n, capacity < size ? capacity : size);
        result = 1;
        return true;
    }
    case 412: // IsDCCurrentPalette(hdc), retf 2
        words = 1;
        result = Gdi::IsDCCurrentPalette(frame.Word(0)) ? 1 : 0;
        return true;
    case 493: // DeleteEnhMetaFile(hemf), retf 2
    {
        words = 1;
        result = 0;
        // The words of src/win16_gdi_entries.cpp stand for the native handles.
        if (const unsigned handle = Win16EnhancedNative(frame.Word(0), true))
        {
            const unsigned a[] = {handle};
            result = GdiApi("DeleteEnhMetaFile", a) ? 1 : 0;
        }
        return true;
    }
    default:
        return false;
    }
}
} // namespace X86
