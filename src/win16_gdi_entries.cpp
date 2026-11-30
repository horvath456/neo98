// SPDX-License-Identifier: GPL-2.0-or-later
// Entries of the 16-bit GDI that Windows 95 added beside the 32-bit ones, or
// that USER.EXE and NetMeeting's NMASWIN.DLL call: EnumObjects, GetClipRgn,
// GetTextExtentEx, RealizeDefaultPalette, CreateDIBPatternBrush, the enhanced
// metafiles (490 to 506), GetPath, GetRegionData, ExtCreateRegion and
// GetCharacterPlacement. Each goes to GDI32's entry of this port with the
// 16-bit shapes translated: POINT and RECT of words, the arrays of words of
// GCP_RESULTS, the HANDLETABLE of words; the GDI handles are one space on
// both sides. The frames are those of GDI.EXE (`retf` of each body); the
// counts of the metafile entries are dwords there.
#include "gdi.h"
#include "win16_machine.h"
#include <stdio.h>
#include <string.h>
namespace X86
{
namespace
{
unsigned Signed(unsigned word) { return unsigned(int(short(word))); }
} // namespace

// The callback of GDI.71 EnumObjects: the native enumeration hands its
// Win32 LOGPEN or LOGBRUSH to the gate GDI32.__NEO98_Win16EnumObjects, which
// keeps it; the program's procedure sees them afterwards (Win16GdiEntryCall).
unsigned Application::Win16EnumObjectsGate(const unsigned *a)
{
    if (!win16.state)
        return 0;
    auto &machine = *win16.state;
    if (machine.enum_count >= Win16Machine::EnumRecords)
        return 0;
    for (unsigned i = 0; i < 4; ++i)
        machine.enum_records[machine.enum_count][i] = Read32(a[0] + i * 4);
    ++machine.enum_count;
    return 1;
}

// The word of a native enhanced metafile, made at its first sight, and the
// native handle of a word (zero for none; `release` lets the word go, at
// DeleteEnhMetaFile).
unsigned Application::Win16EnhancedWord(unsigned native)
{
    if (!native || !win16.state)
        return 0;
    auto &table = win16.state->enhanced_metafiles;
    for (unsigned i = 0; i < Win16Machine::EnhancedWords; ++i)
        if (table[i] == native)
            return Win16Machine::EnhancedWordBase + i;
    for (unsigned i = 0; i < Win16Machine::EnhancedWords; ++i)
        if (!table[i])
        {
            table[i] = native;
            return Win16Machine::EnhancedWordBase + i;
        }
    Fail("The table of the 16-bit enhanced metafiles is full (64)");
    return 0;
}
unsigned Application::Win16EnhancedNative(unsigned word, bool release)
{
    word &= 0xffff;
    if (!win16.state || word < Win16Machine::EnhancedWordBase ||
        word >= Win16Machine::EnhancedWordBase + Win16Machine::EnhancedWords)
        return 0;
    unsigned &slot = win16.state->enhanced_metafiles[word - Win16Machine::EnhancedWordBase];
    const unsigned native = slot;
    if (release)
        slot = 0;
    return native;
}

bool Application::Win16GdiEntryCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    auto &machine = *win16.state;
    result = 0;
    const auto scratch = [&]() { return Win16Scratch(); };
    // A POINT array of words as dwords in the scratch block.
    const auto points_in = [&](unsigned source, unsigned count, unsigned target) {
        for (unsigned i = 0; i < count * 2; ++i)
            Write32(target + i * 4, Signed(Win16Word(source + i * 2)));
    };
    switch (ordinal)
    {
    case 71: // EnumObjects(hdc, nObjectType, lpObjectFunc, lpData): the
             // objects of the native enumeration, then the program's
             // procedure for each on the stack of the task, as GDI calls it,
             // with the ten-byte LOGPEN or eight-byte LOGBRUSH of this side:
             // EnumObjectsProc(lpLogObject, lpData), Pascal, until it answers 0.
    {
        words = 6;
        const unsigned procedure = frame.Long(2), type = frame.Word(4), data = frame.Long(0);
        // Another type than OBJ_PEN and OBJ_BRUSH answers 1 without a call
        // (measured with 7).
        if (type != 1 && type != 2)
        {
            result = 1;
            return true;
        }
        if (!machine.enum_gate)
            machine.enum_gate = NewImport("GDI32.DLL", "__NEO98_Win16EnumObjects", 2);
        machine.enum_count = 0;
        const unsigned a[] = {frame.Word(5), Signed(type), procedure ? machine.enum_gate : 0, data};
        result = GdiApi("EnumObjects", a);
        const unsigned count = machine.enum_count;
        machine.enum_count = 0;
        if (!result || !count)
            return true;
        if (!machine.enum_block)
        {
            const unsigned handle = Win16GlobalAlloc(0x42, 16);
            Win16Block *block = handle ? Win16GlobalBlock(handle) : nullptr;
            if (!block)
                return true;
            machine.enum_block = handle;
            machine.enum_selector = block->selector;
        }
        const unsigned record = Win16Linear(machine.enum_selector, 0);
        unsigned records[Win16Machine::EnumRecords][4];
        memcpy(records, machine.enum_records, sizeof records);
        for (unsigned n = 0; n < count && state != Failed; ++n)
        {
            unsigned char out[10] = {};
            const auto put16 = [&](unsigned at, unsigned value) {
                out[at] = value & 0xff;
                out[at + 1] = (value >> 8) & 0xff;
            };
            if (type == 1)
            {
                put16(0, records[n][0]);
                put16(2, records[n][1]);
                put16(4, records[n][2]);
                memcpy(out + 6, &records[n][3], 4);
            }
            else
            {
                put16(0, records[n][0]);
                memcpy(out + 2, &records[n][1], 4);
                put16(6, records[n][2]);
            }
            Store(record, out, sizeof out);
            const unsigned push[] = {machine.enum_selector, 0, data >> 16, data & 0xffff};
            bool returned = false;
            result = Win16HostedCall(procedure, push, 4, 0, nullptr, &returned) & 0xffff;
            if (!returned || !result)
                break;
        }
        result = Signed(result);
        return true;
    }
    // The visible region, the state and the hook of a context, which
    // USER.EXE calls in Windows and 16-bit programs may (NetMeeting's
    // NMASWIN.DLL imports them): src/gdi.cpp, measured with a memory context.
    case 131: // InquireVisRgn(hdc)
        words = 1;
        result = Gdi::InquireVisRgn(frame.Word(0)) & 0xffff;
        return true;
    case 98: // IntersectVisRect(hdc, left, top, right, bottom)
    case 73: // ExcludeVisRect(hdc, left, top, right, bottom)
        words = 5;
        result = unsigned(Gdi::VisibleRectangle(frame.Word(4), short(frame.Word(3)), short(frame.Word(2)),
                                                short(frame.Word(1)), short(frame.Word(0)), ordinal == 73));
        return true;
    case 102: // OffsetVisRgn(hdc, x, y)
        words = 3;
        result = unsigned(Gdi::OffsetVisRgn(frame.Word(2), short(frame.Word(1)), short(frame.Word(0))));
        return true;
    case 105: // SelectVisRgn(hdc, hrgn)
        words = 2;
        result = unsigned(Gdi::SelectVisRgn(frame.Word(1), frame.Word(0)));
        return true;
    case 129: // SaveVisRgn(hdc): the handle of the region it keeps
        words = 1;
        result = Gdi::SaveVisRgn(frame.Word(0)) & 0xffff;
        return true;
    case 130: // RestoreVisRgn(hdc)
        words = 1;
        result = unsigned(Gdi::RestoreVisRgn(frame.Word(0)));
        return true;
    case 179: // GetDCState(hdc): a context that holds the state
        words = 1;
        result = Gdi::GetDCState(frame.Word(0)) & 0xffff;
        return true;
    case 180: // SetDCState(hdc, hdcState)
        words = 2;
        result = Gdi::SetDCState(frame.Word(1), frame.Word(0)) ? 1 : 0;
        return true;
    case 190: // SetDCHook(hdc, lpfnHook, dwData): TRUE for a procedure
        words = 5;
        result = Gdi::SetDCHook(frame.Word(4), frame.Long(2), frame.Long(0)) ? 1 : 0;
        return true;
    case 191: // GetDCHook(hdc, lpdwData): the procedure in DX:AX
    {
        words = 3;
        unsigned data = 0;
        result = Gdi::GetDCHook(frame.Word(2), data);
        if (const unsigned target = frame.Pointer(0))
            Write32(target, data);
        return true;
    }
    case 192: // SetHookFlags(hdc, wFlags): the flag before
        words = 2;
        result = Gdi::SetHookFlags(frame.Word(1), frame.Word(0));
        return true;
    case 173: // GetClipRgn(hdc): the region of the context's clip itself.
              // GDI answers its own handle; here a region of the gate that
              // follows the clip, the same one for the same context.
    {
        words = 1;
        const unsigned dc = frame.Word(0);
        Win16Machine::ClipRegion *slot = nullptr, *empty = nullptr;
        for (auto &entry : machine.clip_regions)
        {
            if (entry.dc == dc && entry.region)
                slot = &entry;
            else if (!entry.region && !empty)
                empty = &entry;
        }
        if (!slot)
        {
            slot = empty ? empty : &machine.clip_regions[0];
            if (slot->region)
            {
                const unsigned del[] = {slot->region};
                GdiApi("DeleteObject", del);
            }
            const unsigned make[] = {0, 0, 0, 0};
            *slot = {dc, GdiApi("CreateRectRgn", make)};
        }
        const unsigned get[] = {dc, slot->region};
        result = GdiApi("GetClipRgn", get) == 1 ? slot->region : 0;
        return true;
    }
    case 188: // GetTextExtentEx(hdc, lpsz, cch, nMaxExtent, lpnFit, alpDx, wFlags):
              // measured in Windows 98 SE: the extent of the characters that
              // fit, in DX:AX, their number, and the width of each character
              // (not the running sum of the 32-bit entry); -1 for no limit.
    {
        words = 10;
        const unsigned dc = frame.Word(9), text = frame.Pointer(7), count = frame.Word(6);
        const int maximum = int(short(frame.Word(5)));
        const unsigned fit16 = frame.Pointer(3), widths16 = frame.Pointer(1);
        const unsigned block = scratch();
        if (!block)
            return false;
        const unsigned size = block, fit = block + 8, sums = block + 16;
        const unsigned limit = count < 900 ? count : 900;
        const unsigned a[] = {dc, text, limit, unsigned(maximum < 0 ? 0x7fffffff : maximum), fit, sums, size};
        if (!GdiApi("GetTextExtentExPointA", a))
            return true;
        const unsigned fitted = Read32(fit) < limit ? Read32(fit) : limit;
        const unsigned width = fitted ? Read32(sums + (fitted - 1) * 4) : 0;
        result = (width & 0xffff) | (Read32(size + 4) & 0xffff) << 16;
        if (fit16)
            Win16Word(fit16, fitted);
        if (widths16)
            for (unsigned i = 0, before = 0; i < fitted; ++i)
            {
                const unsigned sum = Read32(sums + i * 4);
                Win16Word(widths16 + i * 2, sum - before);
                before = sum;
            }
        return true;
    }
    case 365: // RealizeDefaultPalette(hdc): the default palette back into a
              // context of a palette device; nothing on one without.
        words = 1;
        result = 0;
        return true;
    case 445: // CreateDIBPatternBrush(hPackedDIB, wUsage): the global block of
              // this side.
    {
        words = 2;
        const unsigned handle = frame.Word(1);
        Win16Block *block = handle ? Win16GlobalBlock(handle) : nullptr;
        if (!block)
            return true;
        const unsigned a[] = {Win16Linear(block->selector, 0), frame.Word(0)};
        result = GdiApi("CreateDIBPatternBrushPt", a);
        if (result)
        {
            auto *slot = &machine.dib_brushes[0];
            for (auto &entry : machine.dib_brushes)
                if (!entry.brush || entry.brush == result || !Gdi::GetObjectType(entry.brush))
                {
                    slot = &entry;
                    break;
                }
            *slot = {result, handle};
        }
        return true;
    }
    case 490: // CloseEnhMetaFile(hdc)
    {
        words = 1;
        const unsigned a[] = {frame.Word(0)};
        result = Win16EnhancedWord(GdiApi("CloseEnhMetaFile", a));
        return true;
    }
    case 491: // CopyEnhMetaFile(hemf, lpszFile)
    {
        words = 3;
        const unsigned a[] = {Win16EnhancedNative(frame.Word(2)), frame.Pointer(0)};
        result = Win16EnhancedWord(GdiApi("CopyEnhMetaFileA", a));
        return true;
    }
    case 492: // CreateEnhMetaFile(hdcRef, lpszFile, lprc, lpszDesc)
    {
        words = 7;
        const unsigned rect16 = frame.Pointer(2);
        const unsigned block = scratch();
        if (!block)
            return false;
        if (rect16)
            points_in(rect16, 2, block);
        const unsigned a[] = {frame.Word(6), frame.Pointer(4), rect16 ? block : 0, frame.Pointer(0)};
        result = GdiApi("CreateEnhMetaFileA", a);
        return true;
    }
    case 495: // GdiComment(hdc, cbSize, lpData)
    {
        words = 5;
        const unsigned a[] = {frame.Word(4), frame.Long(2), frame.Pointer(0)};
        result = GdiApi("GdiComment", a);
        return true;
    }
    case 496: // GetEnhMetaFile(lpszFile)
    {
        words = 2;
        const unsigned a[] = {frame.Pointer(0)};
        result = Win16EnhancedWord(GdiApi("GetEnhMetaFileA", a));
        return true;
    }
    case 497: // GetEnhMetaFileBits(hemf, cbBuffer, lpbBuffer)
    case 498: // GetEnhMetaFileDescription(hemf, cchBuffer, lpszDesc)
    case 499: // GetEnhMetaFileHeader(hemf, cbBuffer, lpemh): the 88 bytes of
              // the header of Windows 95, without the pixel format and the
              // size in micrometres (measured: 88 of a header of 108)
    {
        words = 5;
        const unsigned bytes = ordinal == 499 && frame.Long(2) > 88 ? 88 : frame.Long(2);
        const unsigned a[] = {Win16EnhancedNative(frame.Word(4)), bytes, frame.Pointer(0)};
        result = GdiApi(ordinal == 497   ? "GetEnhMetaFileBits"
                     : ordinal == 498 ? "GetEnhMetaFileDescriptionA"
                                      : "GetEnhMetaFileHeader",
                     a);
        if (ordinal == 499 && result > 88)
            result = 88;
        return true;
    }
    case 501: // GetEnhMetaFilePaletteEntries(hemf, cEntries, lppe)
    {
        words = 4;
        const unsigned a[] = {Win16EnhancedNative(frame.Word(3)), frame.Word(2), frame.Pointer(0)};
        result = GdiApi("GetEnhMetaFilePaletteEntries", a);
        // A metafile without a palette answers the error of the thunk, -1
        // (measured with and without a buffer).
        if (!result)
            result = ~0u;
        return true;
    }
    case 502: // PolyBezier(hdc, lppt, cPoints)
    case 503: // PolyBezierTo(hdc, lppt, cPoints)
    {
        words = 4;
        const unsigned count = frame.Word(0), points = frame.Pointer(1);
        const unsigned block = scratch();
        if (!block)
            return false;
        if (count > 500 || !points)
            return true;
        points_in(points, count, block);
        const unsigned a[] = {frame.Word(3), block, count};
        result = GdiApi(ordinal == 502 ? "PolyBezier" : "PolyBezierTo", a);
        return true;
    }
    case 504: // PlayEnhMetaFileRecord(hdc, lpHandletable, lpEnhMetaRecord, nHandles):
              // GDI.EXE checks four bytes a handle, the table of GDI32
    {
        words = 7;
        const unsigned a[] = {frame.Word(6), frame.Pointer(4), frame.Pointer(2), frame.Long(0)};
        result = GdiApi("PlayEnhMetaFileRecord", a);
        return true;
    }
    case 505: // SetEnhMetaFileBits(cbBuffer, lpData)
    {
        words = 4;
        const unsigned a[] = {frame.Long(2), frame.Pointer(0)};
        result = Win16EnhancedWord(GdiApi("SetEnhMetaFileBits", a));
        return true;
    }
    case 506: // SetMetaRgn(hdc)
    {
        words = 1;
        const unsigned a[] = {frame.Word(0)};
        result = GdiApi("SetMetaRgn", a);
        return true;
    }
    case 517: // GetPath(hdc, lppt, lpbTypes, nSize): the points as POINTL,
              // as GDI.EXE checks eight bytes of them per point
    {
        words = 7;
        const unsigned a[] = {frame.Word(6), frame.Pointer(4), frame.Pointer(2), frame.Long(0)};
        result = GdiApi("GetPath", a);
        return true;
    }
    case 607: // GetRegionData(hrgn, dwCount, lpRgnData)
    {
        words = 5;
        const unsigned a[] = {frame.Word(4), frame.Long(2), frame.Pointer(0)};
        result = GdiApi("GetRegionData", a);
        return true;
    }
    case 608: // ExtCreateRegion(lpXform, dwCount, lpRgnData)
    {
        words = 6;
        const unsigned a[] = {frame.Pointer(4), frame.Long(2), frame.Pointer(0)};
        result = GdiApi("ExtCreateRegion", a);
        return true;
    }
    case 615: // GetCharacterPlacement(hdc, lpString, nCount, nMaxExtent,
              // lpResults, dwFlags): GCP_RESULTS of far pointers and arrays
              // of words, 32 bytes
    {
        words = 9;
        const unsigned results16 = frame.Pointer(2);
        const unsigned count = frame.Word(5);
        const unsigned block = scratch();
        if (!block || count > 200)
            return true;
        const auto flat = [&](unsigned at) {
            const unsigned far = Read32(results16 + at);
            return far >> 16 ? Win16Linear(far >> 16, far & 0xffff) : 0;
        };
        // GCP_RESULTSA at block, the arrays of dwords behind it.
        const unsigned order = block + 64, widths = order + 4 * 200, carets = widths + 4 * 200;
        unsigned glyphs = 0, maximum = count;
        if (results16)
        {
            Write32(block, 36);
            Write32(block + 4, flat(4));
            Write32(block + 8, flat(8) ? order : 0);
            Write32(block + 12, flat(12) ? widths : 0);
            Write32(block + 16, flat(16) ? carets : 0);
            Write32(block + 20, flat(20));
            Write32(block + 24, flat(24));
            glyphs = Win16Word(results16 + 28);
            Write32(block + 28, glyphs);
            Write32(block + 32, 0);
            maximum = glyphs < count ? glyphs : count;
        }
        const unsigned a[] = {frame.Word(8), frame.Pointer(6), count, Signed(frame.Word(4)),
                              results16 ? block : 0, frame.Long(0)};
        result = GdiApi("GetCharacterPlacementA", a);
        if (results16 && result)
        {
            const unsigned made = Read32(block + 28);
            for (unsigned i = 0; i < maximum; ++i)
            {
                if (flat(8))
                    Win16Word(flat(8) + i * 2, Read32(order + i * 4));
                if (flat(12))
                    Win16Word(flat(12) + i * 2, Read32(widths + i * 4));
                if (flat(16))
                    Win16Word(flat(16) + i * 2, Read32(carets + i * 4));
            }
            Win16Word(results16 + 28, made);
            Win16Word(results16 + 30, Read32(block + 32));
        }
        result = (result & 0xffff) | (result >> 16 & 0xffff) << 16;
        return true;
    }
    default:
        break;
    }
    return false;
}
} // namespace X86
