// SPDX-License-Identifier: GPL-2.0-or-later
// GDI32 metafiles: recording DCs, record serialization and playback through
// the native GDI calls.
#include "x86_app.h"
#include "win98_metafile.h"
#include "win98_metafile_emf.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
namespace X86
{
namespace
{
// GDI's growing object table reserves the E... tag from its generations.
// Metafile identities keep their separate slot and generation encoding.
constexpr unsigned MetafileTag = 0xe0000000u, MetafileTagMask = 0xf0000000u;
constexpr unsigned MetafileSlots = 32, MetafileObjects = 64, MetafileLimit = 4u << 20;
unsigned NameId(const char *text) { return ApiId(text); }
void Put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
void Put32(unsigned char *p, unsigned v) { Put16(p, v & 65535); Put16(p + 2, v >> 16); }
unsigned Get16(const unsigned char *p) { return p[0] | (unsigned(p[1]) << 8); }
unsigned Get32(const unsigned char *p) { return Get16(p) | (Get16(p + 2) << 16); }
int Signed16(unsigned v) { return int(v & 32767) - int(v & 32768); }
} // namespace

// A metafile owns a DC while recording. After CloseMetaFile, bits contains
// the complete header and record image.
struct Application::MetafileSlot
{
    bool used = false, recording = false, enhanced = false;
    // A recording on a DC of its own owner, the page of a banding printer DC
    // (EnhancedAttach): closing it leaves that DC alone.
    bool attached = false;
    unsigned generation = 1;
    unsigned dc = 0;
    unsigned char *bits = nullptr;
    unsigned bytes = 0, capacity = 0;
    unsigned objects = 0, max_record = 0;
    unsigned object_handles[MetafileObjects] = {};
    // The pen, brush, font, palette and region (clip) last selected: GDI
    // does not delete an object selected into the recording DC, and writes no
    // META_DELETEOBJECT for it (measured, tools/gdi_compare_fixture.c).
    unsigned selected[5] = {};
    char file[260] = {};
    // For enhanced metafiles, create the header when closing.
    unsigned records = 0, device[2] = {}, millimeters[2] = {};
    unsigned saved_depth = 0;
    int bounds[4] = {0, 0, -1, -1}, frame[4] = {0, 0, -1, -1};
    bool framed = false, bounded = false;
    unsigned char description[512] = {};
    unsigned description_bytes = 0;
};
// Each active enumeration has its own logical mapping. The destination DC
// exposes the composed mapping only once an output record realizes it.
struct EnhancedPlayback
{
    EnhancedPlayback *previous = nullptr;
    unsigned dc = 0, handles = 0, logical = 0, scratch = 0;
    double scale[2] = {1,1}, offset[2] = {};
};
struct Application::MetafileState
{
    EnhancedPlayback *playback = nullptr;
    MetafileSlot entries[MetafileSlots];
    unsigned recording_count = 0;
};

Application::MetafileState &Application::Metafiles()
{
    if (!metafiles)
        metafiles = new MetafileState();
    return *metafiles;
}

void Application::FreeMetafiles()
{
    if (!metafiles)
        return;
    for (auto &e : metafiles->entries)
        free(e.bits);
    delete metafiles;
    metafiles = nullptr;
}

Application::MetafileSlot *Application::MetafileEntry(unsigned handle)
{
    if (!metafiles || (handle & MetafileTagMask) != MetafileTag || (handle & 0xfff))
        return nullptr;
    const unsigned index = (handle >> 12) & 255;
    if (!index || index > MetafileSlots)
        return nullptr;
    auto &e = metafiles->entries[index - 1];
    return e.used && e.generation == ((handle >> 20) & 255) ? &e : nullptr;
}

Application::MetafileSlot *Application::RecordingMetafile(unsigned dc)
{
    if (!metafiles || !metafiles->recording_count || !dc)
        return nullptr;
    for (auto &e : metafiles->entries)
        if (e.used && e.recording && e.dc == dc)
            return &e;
    return nullptr;
}

unsigned Application::MetafileHandleOf(const MetafileSlot *entry) const
{
    const unsigned index = unsigned(entry - metafiles->entries);
    return MetafileTag | (entry->generation << 20) | ((index + 1) << 12);
}

// Append rdSize (DWORD), rdFunction (WORD) and parameter words. rdSize counts
// words including the record header.
bool Application::MetafileWrite(MetafileSlot &e, unsigned function,
                                const unsigned short *parameters, unsigned words)
{
    const unsigned size = 3 + words;
    const unsigned extra = size * 2;
    if (e.bytes + extra > MetafileLimit)
    {
        last_error = 8;
        return false;
    }
    if (e.bytes + extra > e.capacity)
    {
        unsigned capacity = e.capacity ? e.capacity * 2 : 1024;
        while (capacity < e.bytes + extra)
            capacity *= 2;
        auto *grown = static_cast<unsigned char *>(realloc(e.bits, capacity));
        if (!grown)
        {
            last_error = 8;
            return false;
        }
        e.bits = grown;
        e.capacity = capacity;
    }
    unsigned char *at = e.bits + e.bytes;
    Put32(at, size);
    Put16(at + 4, function);
    for (unsigned i = 0; i < words; ++i)
        Put16(at + 6 + i * 2, parameters[i]);
    e.bytes += size * 2;
    if (size > e.max_record)
        e.max_record = size;
    return true;
}

namespace
{
// shape describes Win32 arguments after HDC. Store the last argument first in
// rdParm to match the 16-bit Pascal playback layout.
unsigned PackShape(const char *shape, const unsigned *a, unsigned short *parm)
{
    unsigned words = 0;
    const unsigned length = unsigned(strlen(shape));
    for (unsigned i = length; i-- > 0;)
    {
        const unsigned value = a[1 + i];
        if (shape[i] == '0')
            continue;
        if (shape[i] == 'd')
        {
            parm[words++] = (unsigned short)value;
            parm[words++] = (unsigned short)(value >> 16);
        }
        else
            parm[words++] = (unsigned short)value;
    }
    return words;
}
bool UnpackShape(const char *shape, const unsigned char *parm, unsigned words, unsigned *a)
{
    unsigned used = 0;
    const unsigned length = unsigned(strlen(shape));
    for (unsigned i = length; i-- > 0;)
    {
        if (shape[i] == '0')
        {
            a[1 + i] = 0;
            continue;
        }
        const unsigned need = shape[i] == 'd' ? 2u : 1u;
        if (used + need > words)
            return false;
        if (shape[i] == 'd')
            a[1 + i] = Get32(parm + used * 2);
        else if (shape[i] == 'w')
            a[1 + i] = unsigned(Signed16(Get16(parm + used * 2)));
        else
            a[1 + i] = Get16(parm + used * 2);
        used += need;
    }
    return used == words;
}
// These four table records have no native provider. Playback fails instead of
// reporting success.
bool Playable(unsigned function)
{
    return function != 0x0105 && function != 0x0419 && function != 0x0548 && function != 0x0231;
}
// Windows 98 records surface changes and device-state calls. If an
// unsupported call reaches a recording DC, stop with a diagnostic rather than
// silently dropping it.
constexpr const char *MustRecordNames[] = {
    "BitBlt",         "StretchBlt",      "StretchDIBits",   "SetDIBitsToDevice",
    "MaskBlt",        "PlgBlt",          "FillRect",        "FrameRect",
    "InvertRect",     "DrawFocusRect",   "TextOutW",        "ExtTextOutW",
    "FillRgn",        "FrameRgn",        "InvertRgn",       "PaintRgn",
    "SelectClipRgn",  "ExtSelectClipRgn","SetPixel",        "SetPixelV",
    "SelectPalette",  "RealizePalette",  "PolyBezier",      "PolyBezierTo",    "PolylineTo",
    "PolyPolyline",   "PolyPolygon",     "Polygon",         "Polyline",
    "TextOutA",       "ExtTextOutA",     "SetWorldTransform","ModifyWorldTransform",
    "SetGraphicsMode","SetTextJustification","SetTextCharacterExtra","LineTo",
    "Rectangle",      "Ellipse",         "RoundRect",       "Arc",
    "Chord",          "Pie",             "PatBlt",          "SelectObject"};
constexpr ApiIdTable MustRecordIds(MustRecordNames);
} // namespace

// Return true when the call belongs to a metafile DC and has been recorded.
// Recording does not draw to the surface.
bool Application::MetafileRecord(ApiName name, const unsigned *a, unsigned &result)
{
    if (!metafiles || !metafiles->recording_count)
        return false;
    // DeleteObject identifies an object rather than a DC. Emit a deletion
    // record for every open metafile containing it, then delete the object
    // normally.
    if (API_IS(name, "DeleteObject"))
    {
        for (auto &open : metafiles->entries)
            if (open.used && open.recording)
                for (unsigned i = 0; i < MetafileObjects; ++i)
                {
                    if (!open.enhanced && a[0] &&
                        (open.selected[0] == a[0] || open.selected[1] == a[0] || open.selected[2] == a[0] ||
                         open.selected[3] == a[0] || open.selected[4] == a[0]))
                        break;
                    if (open.object_handles[i] == a[0])
                    {
                        const unsigned short index = (unsigned short)i;
                        if (open.enhanced)
                        {
                            unsigned char payload[4]; Put32(payload, i);
                            EnhancedWrite(open, Win98MetafileEmf::DeleteObject, payload, 4);
                        }
                        else MetafileWrite(open, Win98Metafile::DeleteObject, &index, 1);
                        open.object_handles[i] = 0;
                    }
                }
        return false;
    }
    auto *entry = RecordingMetafile(a[0]);
    if (!entry)
        return false;
    if (API_IS(name,"TextOutW") || API_IS(name,"ExtTextOutW"))
    {
        result = WideTextApi(name, a);
        return true;
    }
    MetafileSlot &e = *entry;
    if (API_IS(name,"FillRect"))
    {
        int rect[4];
        if(!a[1] || !Read(a[1],rect,sizeof rect)){result=0;return true;}
        unsigned brush=a[2];
        if(brush && brush<=32) { const unsigned color[]={brush-1};brush=Api("GetSysColorBrush",color); }
        const unsigned select[]={a[0],brush};
        const unsigned old=GdiApi("SelectObject",select);
        if(!old){result=0;return true;}
        const unsigned fill[]={a[0],unsigned(rect[0]),unsigned(rect[1]),unsigned(rect[2]-rect[0]),unsigned(rect[3]-rect[1]),Gdi::PATCOPY};
        result=GdiApi("PatBlt",fill);
        const unsigned restore[]={a[0],old};GdiApi("SelectObject",restore);
        return true;
    }
    if (e.enhanced)
        return EnhancedRecord(e, name, a, result);
    if(API_IS(name,"BeginPath") || API_IS(name,"EndPath") || API_IS(name,"AbortPath") ||
       API_IS(name,"CloseFigure") || API_IS(name,"FillPath") || API_IS(name,"StrokePath"))
    { result=0;return true; }
    if (MetafileRecordMore(e, name, a, result))
        return true;
    // Records with fixed parameter lists.
    for (unsigned i = 0; i < Win98Metafile::TableCount; ++i)
    {
        const auto &table = Win98Metafile::Table[i];
        if (NameId(table.api) != name.id)
            continue;
        unsigned short parm[16];
        const unsigned words = PackShape(table.shape, a, parm);
        result = MetafileWrite(e, table.function, parm, words);
        return true;
    }
    switch (name.id)
    {
    case API_ID("BitBlt"):
    case API_ID("StretchBlt"):
    {
        // GDI : META_DIBSTRETCHBLT (StretchBlt) and META_DIBBITBLT (BitBlt)
        // embed the entire source bitmap as a DIB, omitting its HDC from the
        // reversed WORD arguments; without a source the HDC's WORD stays and
        // there is no DIB. GDI rounds the DDB depth to 1/4/8/24 and builds
        // BI_RGB (measured in Windows 98 SE, tools/metafile_bitmap_fixture.c:
        // a bitmap of the display of 16 bits per pixel goes as 24 bits).
        result = 0;
        const bool stretch = API_IS(name, "StretchBlt");
        const unsigned function = stretch ? 0x0b41 : 0x0940;
        const unsigned source = a[5], rop = stretch ? a[10] : a[8];
        unsigned short parameters[11];
        unsigned count = 0;
        parameters[count++] = (unsigned short)rop;
        parameters[count++] = (unsigned short)(rop >> 16);
        if (stretch)
            parameters[count++] = (unsigned short)a[9], parameters[count++] = (unsigned short)a[8];
        parameters[count++] = (unsigned short)a[7];
        parameters[count++] = (unsigned short)a[6];
        const unsigned source_word = count;
        parameters[count++] = (unsigned short)source;
        parameters[count++] = (unsigned short)a[4];
        parameters[count++] = (unsigned short)a[3];
        parameters[count++] = (unsigned short)a[2];
        parameters[count++] = (unsigned short)a[1];
        if (!source || source == a[0]) {
            result = MetafileWrite(e, function, parameters, count);
            return true;
        }
        const unsigned bitmap = Gdi::GetCurrentObject(source, 7);
        if (Gdi::GetObjectType(source) != 10) return true;
        unsigned object[6] = {};
        const unsigned query_buffer = Allocate(sizeof object);
        if (!query_buffer) return true;
        const unsigned query[] = {bitmap, sizeof object, query_buffer};
        const bool queried = GdiApi("GetObjectA", query) == sizeof object &&
                             Read(query_buffer, object, sizeof object);
        Free(query_buffer);
        if (!queried) return true;
        const unsigned width = object[1], height = object[2];
        const unsigned source_depth = (object[4] & 65535) * (object[4] >> 16);
        const unsigned depth = source_depth <= 1 ? 1 : source_depth <= 4 ? 4 : source_depth <= 8 ? 8 : 24;
        const unsigned colors = depth <= 8 ? 1u << depth : 0;
        const unsigned info = 40 + colors * 4;
        const unsigned long long pixel_bytes = ((static_cast<unsigned long long>(width) * depth + 31) / 32) * 4 * height;
        if (!width || !height || pixel_bytes + info + 26 > MetafileLimit) {
            last_error = 8;
            return true;
        }
        const unsigned head = (count - 1) * 2;  // the parameters without the source's WORD
        const unsigned bytes = info + unsigned(pixel_bytes);
        const unsigned scratch = Allocate(bytes);
        auto *payload = static_cast<unsigned char *>(calloc(1, head + bytes));
        if (!scratch || !payload) {
            if (scratch) Free(scratch);
            free(payload);
            last_error = 8;
            return true;
        }
        memcpy(payload, parameters, source_word * 2);
        memcpy(payload + source_word * 2, parameters + source_word + 1, (count - source_word - 1) * 2);
        Put32(payload + head, 40); Put32(payload + head + 4, width);
        Put32(payload + head + 8, height); Put16(payload + head + 12, 1); Put16(payload + head + 14, depth);
        const unsigned extract[] = {source, bitmap, 0, height, scratch + info, scratch, 0};
        if (Store(scratch, payload + head, bytes) &&
            GdiApi("GetDIBits", extract) == height && Read(scratch, payload + head, bytes))
            result = MetafileWrite(e, function, reinterpret_cast<unsigned short *>(payload), (head + bytes) / 2);
        free(payload);
        Free(scratch);
        return true;
    }
    case API_ID("StretchDIBits"):
    case API_ID("SetDIBitsToDevice"):
    {
        // GDI : META_STRETCHDIB and META_SETDIBTODEV carry the DIB as the
        // program gave it, its header, colour table and bits (of every row
        // for StretchDIBits, of the scan lines given for SetDIBitsToDevice),
        // after the reversed WORD arguments. A DIB of BI_BITFIELDS is not
        // recorded, and of 32 bits a DWORD more follows its bits (measured in
        // Windows 98 SE, tools/metafile_bitmap_fixture.c).
        result = 0;
        const bool stretch = API_IS(name, "StretchDIBits");
        const unsigned header_at = stretch ? a[10] : a[10], bits_at = a[9];
        unsigned header[10] = {};
        if (!header_at || !Read(header_at, header, sizeof header)) return true;
        const unsigned header_size = header[0], depth = header[3] >> 16, compression = header[4];
        const int dib_height = int(header[2]);
        if (header_size != 40 || (header[3] & 65535) != 1 || compression ||
            (depth != 1 && depth != 4 && depth != 8 && depth != 16 && depth != 24 && depth != 32))
            return true;
        const unsigned usage = stretch ? a[11] : a[11];
        const unsigned used = header[8];
        const unsigned colors = depth <= 8 ? (used ? used : 1u << depth) : 0;
        const unsigned entry = usage == 1 ? 2 : 4;
        const unsigned rows = stretch ? unsigned(dib_height < 0 ? -dib_height : dib_height) : a[8];
        const unsigned long long stride = ((static_cast<unsigned long long>(header[1]) * depth + 31) / 32) * 4;
        const unsigned long long pixel_bytes = stride * rows;
        const unsigned table = (colors * entry + 3) & ~3u;
        const unsigned extra = depth == 32 ? 4 : 0;
        if (!header[1] || !rows || !bits_at || pixel_bytes + 40 + table + extra + 40 > MetafileLimit) {
            last_error = 8;
            return true;
        }
        unsigned short parameters[11];
        unsigned count = 0;
        if (stretch)
        {
            parameters[count++] = (unsigned short)a[12];
            parameters[count++] = (unsigned short)(a[12] >> 16);
            parameters[count++] = (unsigned short)usage;
            parameters[count++] = (unsigned short)a[8];
            parameters[count++] = (unsigned short)a[7];
            parameters[count++] = (unsigned short)a[6];
            parameters[count++] = (unsigned short)a[5];
        }
        else
        {
            parameters[count++] = (unsigned short)usage;
            parameters[count++] = (unsigned short)a[8];
            parameters[count++] = (unsigned short)a[7];
            parameters[count++] = (unsigned short)a[6];
            parameters[count++] = (unsigned short)a[5];
        }
        parameters[count++] = (unsigned short)a[4];
        parameters[count++] = (unsigned short)a[3];
        parameters[count++] = (unsigned short)a[2];
        parameters[count++] = (unsigned short)a[1];
        const unsigned head = count * 2, bytes = 40 + table + unsigned(pixel_bytes) + extra;
        auto *payload = static_cast<unsigned char *>(calloc(1, head + bytes));
        if (!payload) { last_error = 8; return true; }
        memcpy(payload, parameters, head);
        if (Read(header_at, payload + head, 40 + table) && Read(bits_at, payload + head + 40 + table, unsigned(pixel_bytes)))
            result = MetafileWrite(e, stretch ? 0x0f43 : 0x0d33, reinterpret_cast<unsigned short *>(payload),
                                   (head + bytes) / 2);
        free(payload);
        if (result && !stretch)
            result = rows;
        return true;
    }
    case API_ID("SelectObject"):
        result = MetafileSelect(e, a[0], a[1]);
        return true;
    case API_ID("Polygon"):
    case API_ID("Polyline"):
        result = MetafilePoly(e, name, a);
        return true;
    case API_ID("PolyPolygon"):
        result = MetafilePolyPolygon(e, a);
        return true;
    case API_ID("TextOutA"):
    case API_ID("ExtTextOutA"):
        result = MetafileText(e, name, a);
        return true;
    default:
        break;
    }
    if (MustRecordIds.Has(name.id))
    {
        MetafileUnsupported(name, false);
        result = 0;
        return true;
    }
    return false;
}

// Win98 DrawIcon records each plane as a DIB stretch blit, bracketed by
// background/text colour and stretch-mode changes. Keeping these records
// also preserves EnumMetaFile's callback and cancellation opportunities.
bool Application::MetafileIcon(unsigned dc, int x, int y,
                                const WinImage::Image &image, unsigned flags,
                                unsigned &result)
{
    auto *entry = RecordingMetafile(dc);
    if (!entry) return false;
    result = 0;
    if (entry->enhanced) {
        MetafileUnsupported("DrawIcon", true);
        return true;
    }
    if (!image.color || !image.mask || !(flags & 3)) return true;
    auto state_record = [&](unsigned function, unsigned value, unsigned words) {
        const unsigned short parameters[] = {(unsigned short)value, (unsigned short)(value >> 16)};
        return MetafileWrite(*entry, function, parameters, words);
    };
    // Setters on a WMF DC return the recording success value (1), which
    // USER passes back as the old state. The original icon WMF confirms it.
    for (unsigned plane = 1; plane <= 2; ++plane) {
        if (!(flags & plane)) continue;
        const unsigned depth = plane == 1 ? 1 : 24;
        const unsigned stride = ((image.width * depth + 31) / 32) * 4;
        const unsigned info = 40 + (plane == 1 ? 8 : 0);
        const unsigned bytes = 20 + info + stride * image.height;
        auto *payload = static_cast<unsigned char *>(calloc(1, bytes));
        if (!payload) { last_error = 8; return true; }
        const unsigned rop = (flags & 3) == 3 ? (plane == 1 ? Gdi::SRCAND : Gdi::SRCINVERT) : Gdi::SRCCOPY;
        Put32(payload, rop);
        Put16(payload + 4, image.height); Put16(payload + 6, image.width);
        Put16(payload + 12, image.height); Put16(payload + 14, image.width);
        Put16(payload + 16, unsigned(y)); Put16(payload + 18, unsigned(x));
        Put32(payload + 20, 40); Put32(payload + 24, image.width);
        Put32(payload + 28, image.height); Put16(payload + 32, 1); Put16(payload + 34, depth);
        if (plane == 1) Put32(payload + 64, 0x00ffffff);
        for (unsigned row = 0; row < image.height; ++row) {
            auto *out = payload + 20 + info + (image.height - 1 - row) * stride;
            for (unsigned column = 0; column < image.width; ++column) {
                const unsigned index = row * image.width + column;
                if (plane == 1) {
                    if (image.mask[index]) out[column / 8] |= 128 >> (column & 7);
                } else {
                    const unsigned color = image.color[index];
                    out[column * 3] = (unsigned char)color;
                    out[column * 3 + 1] = (unsigned char)(color >> 8);
                    out[column * 3 + 2] = (unsigned char)(color >> 16);
                }
            }
        }
        const bool written = state_record(0x0201, 0xffffff, 2) &&
            state_record(0x0209, 0, 2) && state_record(0x0107, plane == 1 ? 1 : 3, 1) &&
            MetafileWrite(*entry, 0x0b41, reinterpret_cast<unsigned short *>(payload), bytes / 2) &&
            state_record(0x0107, 1, 1) && state_record(0x0209, 1, 2) && state_record(0x0201, 1, 2);
        free(payload);
        if (!written) return true;
    }
    result = 1;
    return true;
}

// Stop execution and identify the call with no supported record.
void Application::MetafileUnsupported(ApiName name, bool enhanced)
{
    static char why[160] = {};
    const char *prefix = enhanced ? "This GDI call has no enhanced metafile record in NEO98: "
                                  : "This GDI call has no metafile record in NEO98: ";
    unsigned i = 0;
    for (; prefix[i] && i < sizeof why - 1; ++i)
        why[i] = prefix[i];
    for (unsigned j = 0; name.text && name.text[j] && i < sizeof why - 1; ++j, ++i)
        why[i] = name.text[j];
    why[i] = 0;
    Fail(why);
}

// SelectObject assigns a metafile object-table slot, emits its creation
// record if needed, then META_SELECTOBJECT. Keep the backing DC state
// synchronized so the return value identifies the actual previously selected
// object.
unsigned Application::MetafileSelect(MetafileSlot &e, unsigned dc, unsigned object)
{
    const unsigned type = Gdi::GetObjectType(object);
    if (!type)
        return 0; // no object: nothing recorded
    if (type != 1 && type != 2 && type != 6 && type != 8)
    {
        Fail("SelectObject on a metafile DC supports pens, brushes, fonts and regions only");
        return 0;
    }
    const int slot = MetafileObjectSlot(e, object, type);
    if (slot < 0)
        return 0;
    const unsigned index = unsigned(slot);
    const unsigned short word = (unsigned short)index;
    if (!MetafileWrite(e, Win98Metafile::SelectObject, &word, 1))
        return 0;
    e.selected[type == 1 ? 0 : type == 2 ? 1 : type == 6 ? 2 : 4] = object;
    if (type == 8)
        return 2; // SIMPLEREGION; the region stays the recording's
    const unsigned previous = Gdi::SelectObject(dc, object);
    // A caller may keep the initial stock object after CloseMetaFile destroys
    // this private recording DC. Return the process stock brush, whose lifetime
    // does not depend on that DC.
    return type == 2 && Gdi::IsPrivateDefault(previous) ? stock[0] : previous;
}

// The slot of an object in the recording's object table, its creation
// record written the first time (the lowest free slot, as GDI takes it).
int Application::MetafileObjectSlot(MetafileSlot &e, unsigned object, unsigned type)
{
    for (unsigned i = 0; i < MetafileObjects; ++i)
        if (e.object_handles[i] == object)
            return int(i);
    unsigned index = MetafileObjects;
    for (unsigned i = 0; i < MetafileObjects; ++i)
        if (!e.object_handles[i])
        {
            index = i;
            break;
        }
    if (index == MetafileObjects)
    {
        last_error = 8;
        return -1;
    }
    if (!MetafileCreateRecord(e, object, type))
        return -1;
    e.object_handles[index] = object;
    if (index + 1 > e.objects)
        e.objects = index + 1;
    return int(index);
}

// META_CREATEREGION: GDI's region object as the file keeps it, a header of
// eleven words (next, type 6, the object's count, its size in bytes, the
// scans, the largest scan, the box) and the scans (count of edges, top,
// bottom, the edges, the count again). The size counts eight bytes after the
// scans that Windows copies from beyond its object; here they are zero.
bool Application::MetafileRegionRecord(MetafileSlot &e, unsigned region)
{
    const unsigned query[] = {region, 0, 0};
    const unsigned bytes = GdiApi("GetRegionData", query);
    if (!bytes || bytes > 0x10000)
        return false;
    const unsigned scratch = Allocate(bytes);
    if (!scratch)
        return false;
    const unsigned fetch[] = {region, bytes, scratch};
    auto *data = static_cast<unsigned char *>(malloc(bytes));
    const bool ok = data && GdiApi("GetRegionData", fetch) == bytes && Read(scratch, data, bytes);
    Free(scratch);
    if (!ok)
    {
        free(data);
        return false;
    }
    const unsigned count = Get32(data + 8);
    auto *parm = new unsigned short[11 + count * 6 + 4]();
    unsigned words = 11, scans = 0, widest = 0;
    for (unsigned i = 0; i < count;)
    {
        const unsigned char *r = data + 32 + i * 16;
        const unsigned top = Get32(r + 4), bottom = Get32(r + 12);
        const unsigned start = words++;
        parm[words++] = (unsigned short)top;
        parm[words++] = (unsigned short)bottom;
        unsigned edges = 0;
        for (; i < count && Get32(data + 32 + i * 16 + 4) == top && Get32(data + 32 + i * 16 + 12) == bottom; ++i)
        {
            parm[words++] = (unsigned short)Get32(data + 32 + i * 16);
            parm[words++] = (unsigned short)Get32(data + 32 + i * 16 + 8);
            edges += 2;
        }
        parm[start] = (unsigned short)edges;
        parm[words++] = (unsigned short)edges;
        if (edges > widest)
            widest = edges;
        ++scans;
    }
    words += 4;
    parm[1] = 6;
    parm[4] = (unsigned short)(words * 2);
    parm[5] = (unsigned short)scans;
    parm[6] = (unsigned short)widest;
    for (unsigned i = 0; i < 4; ++i)
        parm[7 + i] = (unsigned short)Get32(data + 16 + i * 4);
    free(data);
    const bool written = MetafileWrite(e, 0x06ff, parm, words);
    delete[] parm;
    return written;
}

// A packed DIB of the program's BITMAPINFO and `rows` scan lines of its
// bits, as META_STRETCHDIB and META_SETDIBTODEV carry it.
unsigned Application::MetafilePackedDib(unsigned info, unsigned bits, unsigned rows, unsigned usage,
                                        unsigned char *&out)
{
    out = nullptr;
    unsigned char header[40] = {};
    if (!info || !Read(info, header, 16))
        return 0;
    const unsigned size = Get32(header);
    if (size < 12 || size > 124 || !Read(info, header, size < 40 ? size : 40))
        return 0;
    const bool core = size == 12;
    const unsigned width = core ? Get16(header + 4) : Get32(header + 4);
    const unsigned depth = core ? Get16(header + 10) : Get16(header + 14);
    const unsigned compression = core ? 0 : Get32(header + 16);
    const unsigned used = core ? 0 : Get32(header + 32);
    const unsigned colors = used ? used : depth <= 8 ? 1u << depth : 0;
    const unsigned table = colors * (usage == 1 ? 2 : core ? 3 : 4) + (compression == 3 ? 12 : 0);
    const unsigned long long stride = ((unsigned long long)width * depth + 31) / 32 * 4;
    const unsigned long long pixels = compression == 1 || compression == 2 ? Get32(header + 20) : stride * rows;
    if (pixels > MetafileLimit || size + table + pixels > MetafileLimit)
        return 0;
    const unsigned total = size + table + unsigned(pixels);
    out = static_cast<unsigned char *>(calloc(1, total + 1));
    if (!out || !Read(info, out, size + table) || (pixels && !Read(bits, out + size + table, unsigned(pixels))))
    {
        free(out);
        out = nullptr;
        return 0;
    }
    return total;
}

// The bitmap of a memory DC as a DIB of 1, 4, 8 or 24 bits per pixel, as
// META_DIBBITBLT and META_DIBSTRETCHBLT carry it.
unsigned Application::MetafileSourceDib(unsigned source, unsigned char *&out)
{
    out = nullptr;
    if (Gdi::GetObjectType(source) != 10)
        return 0;
    const unsigned bitmap = Gdi::GetCurrentObject(source, 7);
    unsigned object[6] = {};
    const unsigned query_buffer = Allocate(sizeof object);
    if (!query_buffer)
        return 0;
    const unsigned query[] = {bitmap, sizeof object, query_buffer};
    const bool queried = GdiApi("GetObjectA", query) == sizeof object && Read(query_buffer, object, sizeof object);
    Free(query_buffer);
    if (!queried)
        return 0;
    const unsigned width = object[1], height = object[2];
    const unsigned source_depth = (object[4] & 65535) * (object[4] >> 16);
    const unsigned depth = source_depth <= 1 ? 1 : source_depth <= 4 ? 4 : source_depth <= 8 ? 8 : 24;
    const unsigned colors = depth <= 8 ? 1u << depth : 0;
    const unsigned info = 40 + colors * 4;
    const unsigned long long pixel_bytes = ((static_cast<unsigned long long>(width) * depth + 31) / 32) * 4 * height;
    if (!width || !height || pixel_bytes + info + 26 > MetafileLimit)
    {
        last_error = 8;
        return 0;
    }
    const unsigned bytes = info + unsigned(pixel_bytes);
    const unsigned scratch = Allocate(bytes);
    out = static_cast<unsigned char *>(calloc(1, bytes));
    if (!scratch || !out)
    {
        if (scratch)
            Free(scratch);
        free(out);
        out = nullptr;
        last_error = 8;
        return 0;
    }
    Put32(out, 40);
    Put32(out + 4, width);
    Put32(out + 8, height);
    Put16(out + 12, 1);
    Put16(out + 14, depth);
    const unsigned extract[] = {source, bitmap, 0, height, scratch + info, scratch, 0};
    const bool ok = Store(scratch, out, bytes) && GdiApi("GetDIBits", extract) == height && Read(scratch, out, bytes);
    Free(scratch);
    if (!ok)
    {
        free(out);
        out = nullptr;
        return 0;
    }
    return bytes;
}

// Records Windows 98 writes beyond the fixed table, and the calls it does not
// record (all measured, tools/gdi_compare_fixture.c).
bool Application::MetafileRecordMore(MetafileSlot &e, ApiName name, const unsigned *a, unsigned &result)
{
    const auto word = [](unsigned v) { return (unsigned short)v; };
    switch (name.id)
    {
    case API_ID("FloodFill"):
    {
        // FloodFill is ExtFloodFill with FLOODFILLBORDER.
        const unsigned short parm[] = {0, word(a[3]), word(a[3] >> 16), word(a[2]), word(a[1])};
        result = MetafileWrite(e, 0x0548, parm, 5);
        return true;
    }
    case API_ID("Escape"):
    {
        // META_ESCAPE: the escape, the byte count and the bytes (MFCOMMENT,
        // NEWFRAME and every other escape alike).
        const unsigned count = a[2] & 0xffff;
        auto *parm = new unsigned short[2 + (count + 1) / 2]();
        parm[0] = word(a[1]);
        parm[1] = word(count);
        bool ok = !count || (a[3] && Read(a[3], parm + 2, count));
        result = ok && MetafileWrite(e, 0x0626, parm, 2 + (count + 1) / 2);
        delete[] parm;
        return true;
    }
    case API_ID("FrameRgn"):
    case API_ID("PolyPolyline"):
    case API_ID("PolyBezier"):
    case API_ID("PolyBezierTo"):
    case API_ID("PolylineTo"):
        // No record: Windows 98 leaves the metafile as it was.
        result = 0;
        return true;
    case API_ID("FillRgn"):
    case API_ID("InvertRgn"):
    case API_ID("PaintRgn"):
    {
        const int region = MetafileObjectSlot(e, a[1], 8);
        if (region < 0)
        {
            result = 0;
            return true;
        }
        if (API_IS(name, "FillRgn"))
        {
            const int brush = MetafileObjectSlot(e, a[2], 2);
            const unsigned short parm[] = {word(unsigned(region)), word(unsigned(brush))};
            result = brush >= 0 && MetafileWrite(e, 0x0228, parm, 2);
            return true;
        }
        const unsigned short parm[] = {word(unsigned(region))};
        result = MetafileWrite(e, API_IS(name, "InvertRgn") ? 0x012a : 0x012b, parm, 1);
        return true;
    }
    case API_ID("SelectClipRgn"):
    case API_ID("ExtSelectClipRgn"):
    {
        // The region becomes the selected one (META_SELECTOBJECT); no
        // region selects nothing.
        if (API_IS(name, "ExtSelectClipRgn") && a[2] != 5)
        {
            result = 0;
            return true;
        }
        if (!a[1])
        {
            result = 1;
            return true;
        }
        result = MetafileSelect(e, a[0], a[1]);
        return true;
    }
    case API_ID("SelectPalette"):
    {
        const int slot = MetafileObjectSlot(e, a[1], 5);
        if (slot < 0)
        {
            result = 0;
            return true;
        }
        const unsigned short parm[] = {word(unsigned(slot))};
        const unsigned previous = e.selected[3];
        if (!MetafileWrite(e, 0x0234, parm, 1))
        {
            result = 0;
            return true;
        }
        e.selected[3] = a[1];
        const unsigned stock[] = {15};
        result = previous ? previous : GdiApi("GetStockObject", stock);
        return true;
    }
    case API_ID("RealizePalette"):
        result = MetafileWrite(e, 0x0035, nullptr, 0) ? 0 : ~0u;
        return true;
    case API_ID("BitBlt"):
    {
        // BitBlt(dc, x, y, width, height, source, x, y, rop) as META_DIBBITBLT:
        // with a source its bitmap as a DIB, without one the raster operation
        // alone and a reserved word.
        if (!a[5] || a[5] == a[0])
        {
            const unsigned short parm[] = {word(a[8]), word(a[8] >> 16), word(a[7]), word(a[6]), 0,
                                           word(a[4]), word(a[3]), word(a[2]), word(a[1])};
            result = MetafileWrite(e, 0x0940, parm, 9);
            return true;
        }
        unsigned char *dib = nullptr;
        const unsigned bytes = MetafileSourceDib(a[5], dib);
        result = 0;
        if (!bytes)
            return true;
        auto *parm = new unsigned short[8 + (bytes + 1) / 2]();
        const unsigned short head[] = {word(a[8]), word(a[8] >> 16), word(a[7]), word(a[6]),
                                       word(a[4]), word(a[3]), word(a[2]), word(a[1])};
        memcpy(parm, head, sizeof head);
        memcpy(parm + 8, dib, bytes);
        result = MetafileWrite(e, 0x0940, parm, 8 + (bytes + 1) / 2);
        delete[] parm;
        free(dib);
        return true;
    }
    case API_ID("StretchDIBits"):
    case API_ID("SetDIBitsToDevice"):
    {
        // StretchDIBits(dc, x, y, width, height, x, y, width, height, bits,
        // info, usage, rop) as META_STRETCHDIB with every scan line of the
        // DIB; SetDIBitsToDevice(dc, x, y, width, height, x, y, start,
        // lines, bits, info, usage) as META_SETDIBTODEV with its lines.
        const bool stretch = API_IS(name, "StretchDIBits");
        unsigned rows = a[8];
        if (stretch)
        {
            unsigned char header[12] = {};
            int height = 0;
            if (Read(a[10], header, 12))
                height = Get32(header) == 12 ? int(Get16(header + 6)) : int(Get32(header + 8));
            rows = unsigned(height < 0 ? -height : height);
        }
        unsigned char *dib = nullptr;
        const unsigned bytes = MetafilePackedDib(a[10], a[9], rows, a[11], dib);
        result = 0;
        if (!bytes)
            return true;
        unsigned short head[11];
        unsigned count;
        if (stretch)
        {
            const unsigned short values[] = {word(a[12]), word(a[12] >> 16), word(a[11]), word(a[8]), word(a[7]),
                                             word(a[6]), word(a[5]), word(a[4]), word(a[3]), word(a[2]), word(a[1])};
            memcpy(head, values, sizeof values);
            count = 11;
        }
        else
        {
            const unsigned short values[] = {word(a[11]), word(a[8]), word(a[7]), word(a[6]), word(a[5]),
                                             word(a[4]), word(a[3]), word(a[2]), word(a[1])};
            memcpy(head, values, sizeof values);
            count = 9;
        }
        auto *parm = new unsigned short[count + (bytes + 1) / 2]();
        memcpy(parm, head, count * 2);
        memcpy(parm + count, dib, bytes);
        result = MetafileWrite(e, stretch ? 0x0f43 : 0x0d33, parm, count + (bytes + 1) / 2) ? a[8] : 0;
        delete[] parm;
        free(dib);
        return true;
    }
    default:
        return false;
    }
}

// Creation records use LOGPEN16 (10 bytes), LOGBRUSH16 (8 bytes) and
// LOGFONT16 (50 bytes). GetObjectA supplies the native 32-bit form.
bool Application::MetafileCreateRecord(MetafileSlot &e, unsigned object, unsigned type)
{
    if(type==2)
    {
        // A pattern brush and a DIB pattern brush both go out as
        // META_DIBCREATEPATTERNBRUSH: BS_PATTERN with the bitmap as a DIB
        // (biSizeImage 0), BS_DIBPATTERN with the program's packed DIB.
        unsigned usage=0;
        unsigned bytes=Gdi::PatternBrushDib(object,nullptr,0),style=3;
        if(!bytes&&(bytes=Gdi::DibPatternBrushData(object,nullptr,0,usage))!=0)style=5;
        if(bytes)
        {
            auto *payload=new unsigned short[(bytes+5)/2]();
            payload[0]=(unsigned short)style;payload[1]=(unsigned short)usage;
            auto *dib=reinterpret_cast<unsigned char *>(payload+2);
            const bool copied=style==3?Gdi::PatternBrushDib(object,dib,bytes)==bytes
                                       :Gdi::DibPatternBrushData(object,dib,bytes,usage)==bytes;
            if(style==3)Put32(dib+20,0);
            const bool ok=copied&&MetafileWrite(e,0x142,payload,(bytes+5)/2);
            delete[] payload;return ok;
        }
    }
    if(type==8)return MetafileRegionRecord(e,object);
    if(type==5)
    {
        // META_CREATEPALETTE: version 300h, the count, the entries.
        const unsigned scratch=Allocate(256*4+4);
        if(!scratch){last_error=8;return false;}
        const unsigned count_query[]={object,2,scratch};
        unsigned short count=0;
        bool ok=GdiApi("GetObjectA",count_query)==2&&Read(scratch,&count,2)&&count<=256;
        unsigned short parm[2+512]={0x300,count};
        const unsigned entries[]={object,0,count,scratch};
        ok=ok&&(!count||(GdiApi("GetPaletteEntries",entries)==count&&Read(scratch,parm+2,count*4u)));
        Free(scratch);
        return ok&&MetafileWrite(e,0x00f7,parm,2+count*2u);
    }
    const unsigned scratch = Allocate(64);
    if (!scratch)
    {
        last_error = 8;
        return false;
    }
    unsigned char raw[64] = {};
    const unsigned request[] = {object, 64, scratch};
    const unsigned copied = GdiApi("GetObjectA", request);
    bool ok = copied && Read(scratch, raw, copied <= 64 ? copied : 64);
    Free(scratch);
    if (!ok)
    {
        last_error = 6;
        return false;
    }
    unsigned short parm[32] = {};
    unsigned words = 0, function = 0;
    if (type == 1) // LOGPEN32: style, POINT width, color
    {
        function = Win98Metafile::CreatePenIndirect;
        parm[0] = (unsigned short)Get32(raw);
        parm[1] = (unsigned short)Get32(raw + 4);
        parm[2] = (unsigned short)Get32(raw + 8);
        parm[3] = (unsigned short)Get32(raw + 12);
        parm[4] = (unsigned short)(Get32(raw + 12) >> 16);
        // GDI writes the pen's record from its object, one word longer
        // than LOGPEN16: 0022h for a cosmetic pen, the join and the end cap
        // for a geometric one (bevel and square 000Ch; measured).
        parm[5] = (unsigned short)Gdi::PenRecordWord(object);
        words = 6;
    }
    else if (type == 2) // LOGBRUSH32: style, color, hatch
    {
        function = Win98Metafile::CreateBrushIndirect;
        parm[0] = (unsigned short)Get32(raw);
        parm[1] = (unsigned short)Get32(raw + 4);
        parm[2] = (unsigned short)(Get32(raw + 4) >> 16);
        parm[3] = (unsigned short)Get32(raw + 8);
        words = 4;
    }
    else // LOGFONTA: fuenf LONGs, acht BYTEs, 32 Byte Name
    {
        function = Win98Metafile::CreateFontIndirect;
        auto *out = reinterpret_cast<unsigned char *>(parm);
        for (unsigned i = 0; i < 5; ++i)
            Put16(out + i * 2, Get32(raw + i * 4) & 65535);
        for (unsigned i = 0; i < 8; ++i)
            out[10 + i] = raw[20 + i];
        memcpy(out + 18, raw + 28, 32);
        // The face takes its length and a terminator, rounded up to a word,
        // and one word more (Arial: 8 bytes; Windows leaves what its buffer
        // held after the terminator, here zero).
        unsigned length = 0;
        while (length < 31 && out[18 + length])
            ++length;
        for (unsigned i = 18 + length; i < 50; ++i)
            out[i] = 0;
        words = 9 + ((length + 3) & ~1u) / 2;
    }
    return MetafileWrite(e, function, parm, words);
}

// META_POLYGON and META_POLYLINE contain a point count followed by POINT16
// entries.
unsigned Application::MetafilePoly(MetafileSlot &e, ApiName name, const unsigned *a)
{
    const unsigned count = a[2];
    if (!count || count > 4096)
    {
        last_error = 87;
        return 0;
    }
    auto *parm = new unsigned short[count * 2 + 1];
    parm[0] = (unsigned short)count;
    bool ok = true;
    for (unsigned i = 0; ok && i < count; ++i)
    {
        int point[2];
        ok = Read(a[1] + i * 8, point, sizeof point);
        parm[1 + i * 2] = (unsigned short)point[0];
        parm[2 + i * 2] = (unsigned short)point[1];
    }
    const unsigned function = API_IS(name, "Polygon") ? Win98Metafile::Polygon : Win98Metafile::Polyline;
    const unsigned result = ok && MetafileWrite(e, function, parm, count * 2 + 1);
    delete[] parm;
    return result;
}

// META_POLYPOLYGON: ring count, point counts, then all points.
unsigned Application::MetafilePolyPolygon(MetafileSlot &e, const unsigned *a)
{
    const unsigned polygons = a[3];
    if (!polygons || polygons > 256)
    {
        last_error = 87;
        return 0;
    }
    unsigned counts[256], total = 0;
    for (unsigned i = 0; i < polygons; ++i)
    {
        if (!Read(a[2] + i * 4, &counts[i], 4) || counts[i] > 4096)
        {
            last_error = 87;
            return 0;
        }
        total += counts[i];
    }
    // GDI32 packs the polygons as for CreatePolyPolygonRgn: a polygon whose
    // last point is not its first gets the first once more (measured).
    const unsigned words = 1 + polygons + (total + polygons) * 2;
    auto *parm = new unsigned short[words];
    parm[0] = (unsigned short)polygons;
    bool ok = true;
    unsigned packed = 0, source = 0;
    for (unsigned k = 0; ok && k < polygons; ++k)
    {
        int first[2] = {}, point[2] = {};
        for (unsigned i = 0; ok && i < counts[k]; ++i, ++source)
        {
            ok = Read(a[1] + source * 8, point, sizeof point);
            if (!i)
                memcpy(first, point, sizeof first);
            parm[1 + polygons + packed * 2] = (unsigned short)point[0];
            parm[2 + polygons + packed * 2] = (unsigned short)point[1];
            ++packed;
        }
        unsigned count = counts[k];
        if (ok && count && (point[0] != first[0] || point[1] != first[1]))
        {
            parm[1 + polygons + packed * 2] = (unsigned short)first[0];
            parm[2 + polygons + packed * 2] = (unsigned short)first[1];
            ++packed;
            ++count;
        }
        parm[1 + k] = (unsigned short)count;
    }
    const unsigned result = ok && MetafileWrite(e, Win98Metafile::PolyPolygon, parm, 1 + polygons + packed * 2);
    delete[] parm;
    return result;
}

// META_TEXTOUT stores character count, text, then y and x. META_EXTTEXTOUT
// starts with y and x.
unsigned Application::MetafileText(MetafileSlot &e, ApiName name, const unsigned *a)
{
    const bool extended = API_IS(name, "ExtTextOutA");
    const unsigned text = extended ? a[5] : a[3], length = extended ? a[6] : a[4];
    if (length > 4096 || (length && !text))
    {
        last_error = 87;
        return 0;
    }
    char data[4096] = {};
    if (length && !Read(text, data, length))
        return 0;
    const unsigned padded = (length + 1) & ~1u;
    unsigned short parm[8 + 2048 + 4096] = {}; // rect, 4096 bytes, optional WORD advances
    unsigned words = 0;
    if (!extended)
    {
        parm[0] = (unsigned short)length;
        memcpy(parm + 1, data, length);
        words = 1 + padded / 2;
        parm[words++] = (unsigned short)a[2];
        parm[words++] = (unsigned short)a[1];
        return MetafileWrite(e, Win98Metafile::TextOut, parm, words);
    }
    const bool rectangle = (a[3] & (Gdi::ETO_OPAQUE | Gdi::ETO_CLIPPED)) && a[4];
    parm[words++] = (unsigned short)a[2];
    parm[words++] = (unsigned short)a[1];
    parm[words++] = (unsigned short)length;
    parm[words++] = (unsigned short)a[3];
    if (rectangle)
    {
        int rect[4];
        if (!Read(a[4], rect, sizeof rect))
            return 0;
        for (unsigned i = 0; i < 4; ++i)
            parm[words++] = (unsigned short)rect[i];
    }
    memcpy(parm + words, data, length);
    words += padded / 2;
    if (a[7] && length)
    {
        for (unsigned i = 0; i < length; ++i)
        {
            int advance = 0;
            if (!Read(a[7] + i * 4, &advance, 4))
                return 0;
            parm[words++] = (unsigned short)advance;
        }
    }
    return MetafileWrite(e, Win98Metafile::ExtTextOut, parm, words);
}

// CLOSEMETAFILE writes a header of nine WORDs.
void Application::MetafileHeader(unsigned char *out, const MetafileSlot &e,
                                 unsigned type, unsigned record_bytes)
{
    Put16(out, type);
    Put16(out + 2, Win98Metafile::HeaderWords);
    Put16(out + 4, Win98Metafile::Version);
    Put32(out + 6, Win98Metafile::HeaderWords + record_bytes / 2);
    Put16(out + 10, e.objects);
    Put32(out + 12, e.max_record);
    Put16(out + 16, 0);
}

// CloseMetaFile appends the end record, prepends the header and writes the
// image if a filename was supplied.
unsigned Application::MetafileClose(MetafileSlot &e)
{
    if (!MetafileWrite(e, Win98Metafile::Eof, nullptr, 0))
        return 0;
    const unsigned records = e.bytes;
    auto *image = static_cast<unsigned char *>(malloc(Win98Metafile::HeaderBytes + records));
    if (!image)
    {
        last_error = 8;
        return 0;
    }
    MetafileHeader(image, e, e.file[0] ? Win98Metafile::FileType : Win98Metafile::MemoryType, records);
    memcpy(image + Win98Metafile::HeaderBytes, e.bits, records);
    free(e.bits);
    e.bits = image;
    e.bytes = Win98Metafile::HeaderBytes + records;
    e.capacity = e.bytes;
    e.recording = false;
    metafiles->recording_count--;
    const unsigned dc = e.attached ? 0 : e.dc;
    e.dc = 0;
    if (dc)
    {
        const unsigned request[] = {dc};
        GdiApi("DeleteDC", request);
    }
    if (e.file[0] && !MetafileStore(e.file, e.bits, e.bytes))
    {
        MetafileRelease(e);
        return 0;
    }
    return MetafileHandleOf(&e);
}

// Release a slot and advance its generation.
void Application::MetafileRelease(MetafileSlot &e)
{
    free(e.bits);
    const unsigned generation = e.generation == 255 ? 1 : e.generation + 1;
    e = MetafileSlot{};
    e.generation = generation;
}

// Use the KERNEL32 file layer so metafiles share ordinary guest path mapping.
bool Application::MetafileStore(const char *path, const unsigned char *data, unsigned bytes)
{
    const unsigned scratch = Allocate(bytes + 272);
    if (!scratch)
    {
        last_error = 8;
        return false;
    }
    bool ok = Store(scratch, path, unsigned(strlen(path)) + 1) && Store(scratch + 264, data, bytes);
    const unsigned create[] = {scratch, 0x40000000u, 0, 0, 2, 0x80, 0};
    const unsigned file = ok ? Api("CreateFileA", create) : ~0u;
    if (file == ~0u)
        ok = false;
    if (ok)
    {
        const unsigned write[] = {file, scratch + 264, bytes, scratch + 260, 0};
        unsigned written = 0;
        ok = Api("WriteFile", write) != 0 && Read(scratch + 260, &written, 4) && written == bytes;
        const unsigned close[] = {file};
        Api("CloseHandle", close);
    }
    Free(scratch);
    return ok;
}
unsigned char *Application::MetafileLoad(unsigned path, unsigned &bytes)
{
    const unsigned create[] = {path, 0x80000000u, 1, 0, 3, 0x80, 0};
    const unsigned file = Api("CreateFileA", create);
    if (file == ~0u)
        return nullptr;
    const unsigned query[] = {file, 0};
    const unsigned size = Api("GetFileSize", query);
    unsigned char *data = nullptr;
    if (size != ~0u && size >= Win98Metafile::HeaderBytes && size <= MetafileLimit)
    {
        const unsigned scratch = Allocate(size + 8);
        if (scratch)
        {
            const unsigned read[] = {file, scratch, size, scratch + size, 0};
            unsigned got = 0;
            if (Api("ReadFile", read) && Read(scratch + size, &got, 4) && got == size)
            {
                data = static_cast<unsigned char *>(malloc(size));
                if (data && !Read(scratch, data, size))
                {
                    free(data);
                    data = nullptr;
                }
            }
            Free(scratch);
        }
    }
    const unsigned close[] = {file};
    Api("CloseHandle", close);
    bytes = data ? size : 0;
    return data;
}

// Accept a complete metafile image after validating its header. Remove an
// optional placeable header identified by D7CDC69Ah.
unsigned Application::MetafileAdopt(const unsigned char *data, unsigned bytes)
{
    unsigned skip = 0;
    if (bytes >= 22 && Get32(data) == Win98Metafile::Placeable)
        skip = 22;
    if (bytes - skip < Win98Metafile::HeaderBytes || Get16(data + skip + 2) != Win98Metafile::HeaderWords ||
        (Get16(data + skip + 4) != Win98Metafile::Version && Get16(data + skip + 4) != 0x0100))
    {
        last_error = 87;
        return 0;
    }
    auto &store = Metafiles();
    for (auto &e : store.entries)
        if (!e.used)
        {
            e.bits = static_cast<unsigned char *>(malloc(bytes - skip));
            if (!e.bits)
            {
                last_error = 8;
                return 0;
            }
            memcpy(e.bits, data + skip, bytes - skip);
            e.used = true;
            e.enhanced = false;
            e.recording = false;
            e.bytes = e.capacity = bytes - skip;
            e.objects = Get16(e.bits + 10);
            e.max_record = Get32(e.bits + 12);
            e.file[0] = 0;
            return MetafileHandleOf(&e);
        }
    last_error = 8;
    return 0;
}

// Play one record into the target DC. Table records use native API calls;
// object records use native constructors. Return FALSE for records without a
// player.
unsigned Application::MetafilePlayRecord(unsigned dc, unsigned handles, unsigned count,
                                         const unsigned char *record, unsigned bytes)
{
    if (bytes < 6)
        return 0;
    const unsigned size = Get32(record), function = Get16(record + 4);
    if (size < 3 || size * 2 > bytes)
        return 0;
    const unsigned words = size - 3;
    const unsigned char *parm = record + 6;
    if (!function)
        return 1;
    auto slot = [&](unsigned index) { return handles + index * 4; };
    auto object = [&](unsigned index) {
        unsigned handle = 0;
        return index < count && Read(slot(index), &handle, 4) ? handle : 0;
    };
    if (const auto *table = Win98Metafile::Find(function))
    {
        if (!Playable(function))
            return 0;
        unsigned args[10] = {dc};
        if (!UnpackShape(table->shape, parm, words, args))
            return 0;
        // Do not interpret these GDI return values as success flags. Many
        // report the previous state, which may legitimately be zero.
        GdiApi(ApiName(table->api), args);
        return state == Failed ? 0 : 1;
    }
    switch (function)
    {
    case Win98Metafile::SelectObject:
    {
        if (words < 1)
            return 0;
        const unsigned handle = object(Get16(parm));
        if (!handle)
            return 0;
        const unsigned args[] = {dc, handle};
        return GdiApi("SelectObject", args) ? 1 : 0;
    }
    case Win98Metafile::DeleteObject:
    {
        if (words < 1)
            return 0;
        const unsigned index = Get16(parm), handle = object(index);
        if (!handle)
            return 0;
        const unsigned args[] = {handle};
        const unsigned result = GdiApi("DeleteObject", args);
        const unsigned empty = 0;
        Store(slot(index), &empty, 4);
        return result ? 1 : 0;
    }
    case Win98Metafile::CreatePenIndirect:
    case Win98Metafile::CreateBrushIndirect:
    case Win98Metafile::CreateFontIndirect:
        return MetafileCreateObject(function, parm, words, handles, count);
    case 0x0b41: // META_DIBSTRETCHBLT
    {
        // Without an embedded DIB the original record retains its source-DC
        // WORD; the operation uses only the destination and pattern.
        if (words == 11) {
            const unsigned args[] = {dc, unsigned(Signed16(Get16(parm + 20))),
                unsigned(Signed16(Get16(parm + 18))), unsigned(Signed16(Get16(parm + 16))),
                unsigned(Signed16(Get16(parm + 14))), Get32(parm)};
            return GdiApi("PatBlt", args);
        }
        if (words < 30) return 0;
        const unsigned char *dib = parm + 20;
        const unsigned header = Get32(dib), depth = Get16(dib + 14);
        if (header != 40 || Get16(dib + 12) != 1 || Get32(dib + 16) != 0 ||
            (depth != 1 && depth != 4 && depth != 8 && depth != 16 && depth != 24 && depth != 32)) return 0;
        const unsigned colors = depth <= 8 ? (Get32(dib + 32) ? Get32(dib + 32) : 1u << depth) : 0;
        if (colors > 256) return 0;
        const unsigned info = header + colors * 4, bytes = words * 2 - 20;
        if (info > bytes) return 0;
        const unsigned scratch = Allocate(bytes);
        if (!scratch) return 0;
        unsigned result = 0;
        if (Store(scratch, dib, bytes)) {
            const unsigned args[] = {dc, unsigned(Signed16(Get16(parm + 18))), unsigned(Signed16(Get16(parm + 16))),
                unsigned(Signed16(Get16(parm + 14))), unsigned(Signed16(Get16(parm + 12))),
                unsigned(Signed16(Get16(parm + 10))),
                // WMF blits retain bitmap coordinates ('s DDB path).
                // StretchDIBits measures y from the bottom of that bitmap.
                unsigned(int(Get32(dib + 8)) - Signed16(Get16(parm + 8)) - Signed16(Get16(parm + 4))),
                unsigned(Signed16(Get16(parm + 6))), unsigned(Signed16(Get16(parm + 4))),
                scratch + info, scratch, 0, Get32(parm)};
            result = GdiApi("StretchDIBits", args);
        }
        Free(scratch);
        return result && result != ~0u;
    }
    case 0x0940: // META_DIBBITBLT
    case 0x0f43: // META_STRETCHDIB
    case 0x0d33: // META_SETDIBTODEV
    {
        // The DIB after the reversed WORD arguments: its header, the colour
        // table (indices with DIB_PAL_COLORS) and the bits.
        const unsigned arguments = function == 0x0940 ? 8 : function == 0x0f43 ? 11 : 9;
        if (function == 0x0940 && words == 9) {
            // No source: the operation of the pattern alone.
            const unsigned args[] = {dc, unsigned(Signed16(Get16(parm + 16))), unsigned(Signed16(Get16(parm + 14))),
                unsigned(Signed16(Get16(parm + 12))), unsigned(Signed16(Get16(parm + 10))), Get32(parm)};
            return GdiApi("PatBlt", args);
        }
        if (words < arguments + 20) return 0;
        const unsigned char *dib = parm + arguments * 2;
        const unsigned header = Get32(dib), depth = Get16(dib + 14);
        if (header != 40 || Get16(dib + 12) != 1 || Get32(dib + 16) != 0 ||
            (depth != 1 && depth != 4 && depth != 8 && depth != 16 && depth != 24 && depth != 32)) return 0;
        const unsigned usage = function == 0x0f43 ? Get16(parm + 4) : function == 0x0d33 ? Get16(parm) : 0;
        const unsigned colors = depth <= 8 ? (Get32(dib + 32) ? Get32(dib + 32) : 1u << depth) : 0;
        if (colors > 256) return 0;
        const unsigned info = header + ((colors * (usage == 1 ? 2 : 4) + 3) & ~3u), bytes = (words - arguments) * 2;
        if (info > bytes) return 0;
        const unsigned scratch = Allocate(bytes);
        if (!scratch) return 0;
        unsigned result = 0;
        if (Store(scratch, dib, bytes)) {
            auto at = [&](unsigned offset) { return unsigned(Signed16(Get16(parm + offset))); };
            if (function == 0x0d33) {
                const unsigned args[] = {dc, at(16), at(14), at(12), at(10), at(8), at(6), Get16(parm + 4),
                                         Get16(parm + 2), scratch + info, scratch, usage};
                result = GdiApi("SetDIBitsToDevice", args);
            } else if (function == 0x0f43) {
                const unsigned args[] = {dc, at(20), at(18), at(16), at(14), at(12), at(10), at(8), at(6),
                                         scratch + info, scratch, usage, Get32(parm)};
                result = GdiApi("StretchDIBits", args);
            } else {
                // WMF blits keep bitmap coordinates: StretchDIBits measures
                // y from the bottom of that bitmap.
                const unsigned args[] = {dc, at(14), at(12), at(10), at(8), at(6),
                    unsigned(int(Get32(dib + 8)) - Signed16(Get16(parm + 4)) - Signed16(Get16(parm + 8))),
                    at(10), at(8), scratch + info, scratch, 0, Get32(parm)};
                result = GdiApi("StretchDIBits", args);
            }
        }
        Free(scratch);
        return result && result != ~0u;
    }
    case 0x142: // META_DIBCREATEPATTERNBRUSH
    {
        if(words<22)return 0;
        const unsigned scratch=Allocate(words*2-4);
        if(!scratch)return 0;
        const unsigned args[]={scratch,Get16(parm+2)};
        const unsigned handle=Store(scratch,parm+4,words*2-4)?GdiApi("CreateDIBPatternBrushPt",args):0;
        Free(scratch);if(!handle)return 0;
        for(unsigned i=0;i<count;++i)
        {
            unsigned existing=0;
            if(Read(slot(i),&existing,4) && !existing)return Store(slot(i),&handle,4);
        }
        const unsigned dead[]={handle};GdiApi("DeleteObject",dead);return 0;
    }
    case Win98Metafile::Polygon:
    case Win98Metafile::Polyline:
    case Win98Metafile::PolyPolygon:
        return MetafilePlayPoly(dc, function, parm, words);
    case Win98Metafile::TextOut:
    case Win98Metafile::ExtTextOut:
        return MetafilePlayText(dc, function, parm, words);
    case Win98Metafile::Escape:
    {
        // Ignore MFCOMMENT; pass other escape records and their data to
        // Escape(hdc, n, count, data, 0).
        if (words < 2)
            return 0;
        const unsigned escape = Get16(parm), length = Get16(parm + 2);
        if (escape == Win98Metafile::MfComment)
            return 1;
        if (words < 2 + (length + 1) / 2)
            return 0;
        const unsigned scratch = Allocate(length + 4);
        if (!scratch)
            return 0;
        unsigned result = 0;
        if (!length || Store(scratch, parm + 4, length))
        {
            const unsigned args[] = {dc, escape, length, scratch, 0};
            result = GdiApi("Escape", args);
        }
        Free(scratch);
        return int(result) > 0 ? 1 : 0;
    }
    default:
        break;
    }
    return 0;
}

// Widen creation-record structures to their 32-bit form and call the native
// constructor. Store the result in the first free object-table slot.
unsigned Application::MetafileCreateObject(unsigned function, const unsigned char *parm,
                                           unsigned words, unsigned handles, unsigned count)
{
    unsigned char wide[64] = {};
    unsigned size = 0;
    const char *api = nullptr;
    if (function == Win98Metafile::CreatePenIndirect)
    {
        if (words < 5)
            return 0;
        Put32(wide, Get16(parm));
        Put32(wide + 4, unsigned(Signed16(Get16(parm + 2))));
        Put32(wide + 8, unsigned(Signed16(Get16(parm + 4))));
        Put32(wide + 12, Get32(parm + 6));
        size = 16;
        api = "CreatePenIndirect";
    }
    else if (function == Win98Metafile::CreateBrushIndirect)
    {
        if (words < 4)
            return 0;
        Put32(wide, Get16(parm));
        Put32(wide + 4, Get32(parm + 2));
        Put32(wide + 8, unsigned(Signed16(Get16(parm + 6))));
        size = 12;
        api = "CreateBrushIndirect";
    }
    else
    {
        if (words < 25)
            return 0;
        for (unsigned i = 0; i < 5; ++i)
            Put32(wide + i * 4, unsigned(Signed16(Get16(parm + i * 2))));
        for (unsigned i = 0; i < 8; ++i)
            wide[20 + i] = parm[10 + i];
        memcpy(wide + 28, parm + 18, 32);
        wide[59] = 0;
        size = 60;
        api = "CreateFontIndirectA";
    }
    const unsigned scratch = Allocate(size);
    if (!scratch)
        return 0;
    const unsigned args[] = {scratch};
    const unsigned handle = Store(scratch, wide, size) ? GdiApi(ApiName(api), args) : 0;
    Free(scratch);
    if (!handle)
        return 0;
    for (unsigned i = 0; i < count; ++i)
    {
        unsigned present = 0;
        if (Read(handles + i * 4, &present, 4) && !present)
            return Store(handles + i * 4, &handle, 4) ? 1 : 0;
    }
    const unsigned dead[] = {handle};
    GdiApi("DeleteObject", dead);
    return 0;
}

unsigned Application::MetafilePlayPoly(unsigned dc, unsigned function, const unsigned char *parm,
                                       unsigned words)
{
    if (!words)
        return 0;
    const unsigned first = Get16(parm);
    unsigned polygons = 1, total = first, offset = 1;
    unsigned counts[256];
    if (function == Win98Metafile::PolyPolygon)
    {
        polygons = first;
        if (!polygons || polygons > 256 || words < 1 + polygons)
            return 0;
        total = 0;
        for (unsigned i = 0; i < polygons; ++i)
        {
            counts[i] = Get16(parm + 2 + i * 2);
            total += counts[i];
        }
        offset = 1 + polygons;
    }
    else
        counts[0] = first;
    if (!total || total > 8192 || words < offset + total * 2)
        return 0;
    const unsigned points_bytes = total * 8, counts_bytes = polygons * 4;
    const unsigned scratch = Allocate(points_bytes + counts_bytes);
    if (!scratch)
        return 0;
    bool ok = true;
    for (unsigned i = 0; ok && i < total; ++i)
    {
        const int point[2] = {Signed16(Get16(parm + (offset + i * 2) * 2)),
                              Signed16(Get16(parm + (offset + i * 2 + 1) * 2))};
        ok = Store(scratch + i * 8, point, sizeof point);
    }
    for (unsigned i = 0; ok && i < polygons; ++i)
        ok = Store(scratch + points_bytes + i * 4, &counts[i], 4);
    unsigned result = 0;
    if (ok)
    {
        if (function == Win98Metafile::PolyPolygon)
        {
            const unsigned args[] = {dc, scratch, scratch + points_bytes, polygons};
            result = GdiApi("PolyPolygon", args);
        }
        else
        {
            const unsigned args[] = {dc, scratch, total};
            result = GdiApi(function == Win98Metafile::Polygon ? ApiName("Polygon") : ApiName("Polyline"), args);
        }
    }
    Free(scratch);
    return result ? 1 : 0;
}

unsigned Application::MetafilePlayText(unsigned dc, unsigned function, const unsigned char *parm,
                                       unsigned words)
{
    unsigned length = 0, x = 0, y = 0, options = 0, offset = 0;
    bool rectangle = false;
    if (function == Win98Metafile::TextOut)
    {
        if (words < 3)
            return 0;
        length = Get16(parm);
        const unsigned padded = (length + 1) / 2;
        if (words < 1 + padded + 2)
            return 0;
        offset = 1;
        y = unsigned(Signed16(Get16(parm + (1 + padded) * 2)));
        x = unsigned(Signed16(Get16(parm + (2 + padded) * 2)));
    }
    else
    {
        if (words < 4)
            return 0;
        y = unsigned(Signed16(Get16(parm)));
        x = unsigned(Signed16(Get16(parm + 2)));
        length = Get16(parm + 4);
        options = Get16(parm + 6);
        rectangle = (options & (Gdi::ETO_OPAQUE | Gdi::ETO_CLIPPED)) != 0;
        offset = rectangle ? 8u : 4u;
        if (words < offset + (length + 1) / 2)
            return 0;
    }
    if (length > 4096)
        return 0;
    const unsigned scratch = Allocate(length + 24);
    if (!scratch)
        return 0;
    bool ok = !length || Store(scratch, parm + offset * 2, length);
    unsigned result = 0;
    if (ok && function == Win98Metafile::TextOut)
    {
        const unsigned args[] = {dc, x, y, scratch, length};
        result = GdiApi("TextOutA", args);
    }
    else if (ok)
    {
        unsigned rect = 0;
        if (rectangle)
        {
            const int box[4] = {Signed16(Get16(parm + 8)), Signed16(Get16(parm + 10)),
                                Signed16(Get16(parm + 12)), Signed16(Get16(parm + 14))};
            rect = scratch + length + 8;
            ok = Store(rect, box, sizeof box);
        }
        const unsigned args[] = {dc, x, y, options, rect, scratch, length, 0};
        result = ok && GdiApi("ExtTextOutA", args);
    }
    Free(scratch);
    return result ? 1 : 0;
}

// PlayMetaFile allocates a guest object table and plays each record without
// interpreting its result. Stop at the end record or when QUERYABORT rejects
// playback on an ordinary DC. Preserve the target's brush, pen, font, palette
// and clipping region; restore them before deleting table objects, even after
// early termination.
unsigned Application::MetafilePlay(unsigned dc, MetafileSlot &e)
{
    const unsigned count = e.objects ? e.objects : 1;
    const unsigned handles = Allocate(count * 4);
    if (!handles)
    {
        last_error = 8;
        return 0;
    }
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned empty = 0;
        Store(handles + i * 4, &empty, 4);
    }
    // Object order: OBJ_PEN, OBJ_BRUSH, OBJ_PAL, OBJ_FONT.
    static constexpr unsigned kinds[] = {2, 1, 5, 6};
    unsigned saved[4] = {};
    for (unsigned i = 0; i < 4; ++i)
    {
        const unsigned query[] = {dc, kinds[i]};
        saved[i] = GdiApi("GetCurrentObject", query);
    }
    const unsigned empty_rect[] = {0, 0, 0, 0};
    unsigned clip = GdiApi("CreateRectRgn", empty_rect);
    if (clip)
    {
        const unsigned query[] = {dc, clip};
        if (int(GdiApi("GetClipRgn", query)) != 1)
        {
            const unsigned dead[] = {clip};
            GdiApi("DeleteObject", dead);
            clip = 0;
        }
    }
    unsigned at = Win98Metafile::HeaderBytes, result = 1;
    while (at + 6 <= e.bytes)
    {
        const unsigned size = Get32(e.bits + at);
        if (size < 3 || at + size * 2 > e.bytes)
        {
            result = 0;
            break;
        }
        if (!Get16(e.bits + at + 4))
            break;
        if (PrintFind(dc) && !PrintQueryAbort(dc))
        {
            result = 0;
            break;
        }
        MetafilePlayRecord(dc, handles, count, e.bits + at, size * 2);
        at += size * 2;
        if (state == Failed)
        {
            result = 0;
            break;
        }
    }
    for (unsigned i = 0; i < 4; ++i)
    {
        const unsigned query[] = {dc, kinds[i]};
        if (saved[i] && GdiApi("GetCurrentObject", query) != saved[i])
        {
            if (kinds[i] == 5)
            {
                const unsigned args[] = {dc, saved[i], 0};
                GdiApi("SelectPalette", args);
            }
            else
            {
                const unsigned args[] = {dc, saved[i]};
                GdiApi("SelectObject", args);
            }
        }
    }
    {
        const unsigned args[] = {dc, clip};
        GdiApi("SelectClipRgn", args);
    }
    if (clip)
    {
        const unsigned dead[] = {clip};
        GdiApi("DeleteObject", dead);
    }
    for (unsigned i = 0; i < count; ++i)
    {
        unsigned handle = 0;
        if (Read(handles + i * 4, &handle, 4) && handle)
        {
            const unsigned dead[] = {handle};
            GdiApi("DeleteObject", dead);
        }
    }
    Free(handles);
    return result;
}

unsigned Application::MetafileApi(ApiName name, const unsigned *a)
{
    auto &store = Metafiles();
    switch (name.id)
    {
    case API_ID("CreateMetaFileA"):
    case API_ID("CreateMetaFileW"):
    {
        const bool wide = API_IS(name, "CreateMetaFileW");
        for (auto &e : store.entries)
            if (!e.used)
            {
                // Advance the slot generation so stale handles cannot
                // identify a new metafile.
                const unsigned generation = e.generation;
                e = MetafileSlot{};
                e.generation = generation;
                if (a[0])
                {
                    if (wide)
                    {
                        unsigned short unit = 0;
                        unsigned i = 0;
                        while (i < 259 && Read(a[0] + i * 2, &unit, 2) && unit)
                            e.file[i++] = char(unit);
                        e.file[i] = 0;
                    }
                    else
                    {
                        const char *path = ReadString(a[0]);
                        if (!path)
                            return 0;
                        unsigned i = 0;
                        while (i < 259 && path[i])
                        {
                            e.file[i] = path[i];
                            ++i;
                        }
                        e.file[i] = 0;
                    }
                }
                const unsigned dc = OwnGdi(Gdi::CreateCompatibleDC(0), 2);
                if (!dc)
                {
                    last_error = 8;
                    return 0;
                }
                e.used = e.recording = true;
                e.dc = dc;
                store.recording_count++;
                return dc;
            }
        last_error = 8;
        return 0;
    }
    case API_ID("CloseMetaFile"):
    {
        auto *e = RecordingMetafile(a[0]);
        if (!e || e->enhanced)
        {
            last_error = 6;
            return 0;
        }
        return MetafileClose(*e);
    }
    case API_ID("DeleteMetaFile"):
    {
        auto *e = MetafileEntry(a[0]);
        if (!e || e->enhanced)
        {
            last_error = 6;
            return 0;
        }
        MetafileRelease(*e);
        return 1;
    }
    case API_ID("GetMetaFileBitsEx"):
    {
        auto *e = MetafileEntry(a[0]);
        if (!e || e->enhanced || e->recording)
        {
            last_error = 6;
            return 0;
        }
        if (!a[2])
            return e->bytes;
        if (a[1] < e->bytes)
            return 0;
        return Store(a[2], e->bits, e->bytes) ? e->bytes : 0;
    }
    case API_ID("SetMetaFileBitsEx"):
    {
        if (!a[0] || !a[1] || a[0] > MetafileLimit)
        {
            last_error = 87;
            return 0;
        }
        auto *data = static_cast<unsigned char *>(malloc(a[0]));
        if (!data)
        {
            last_error = 8;
            return 0;
        }
        const unsigned handle = Read(a[1], data, a[0]) ? MetafileAdopt(data, a[0]) : 0;
        free(data);
        return handle;
    }
    case API_ID("GetMetaFileA"):
    {
        unsigned bytes = 0;
        auto *data = MetafileLoad(a[0], bytes);
        if (!data)
        {
            last_error = 2;
            return 0;
        }
        const unsigned handle = MetafileAdopt(data, bytes);
        free(data);
        return handle;
    }
    case API_ID("CopyMetaFileA"):
    {
        auto *e = MetafileEntry(a[0]);
        if (!e || e->enhanced || e->recording)
        {
            last_error = 6;
            return 0;
        }
        const unsigned handle = MetafileAdopt(e->bits, e->bytes);
        auto *copy = MetafileEntry(handle);
        if (handle && a[1])
        {
            const char *path = ReadString(a[1]);
            if (!path)
                return 0;
            unsigned i = 0;
            while (i < 259 && path[i])
            {
                copy->file[i] = path[i];
                ++i;
            }
            copy->file[i] = 0;
            Put16(copy->bits, Win98Metafile::FileType);
            if (!MetafileStore(copy->file, copy->bits, copy->bytes))
                return 0;
        }
        return handle;
    }
    case API_ID("PlayMetaFile"):
    {
        auto *e = MetafileEntry(a[1]);
        if (!e || e->enhanced || e->recording || !Gdi::ValidDC(a[0]))
        {
            last_error = 6;
            return 0;
        }
        return MetafilePlay(a[0], *e);
    }
    case API_ID("PlayMetaFileRecord"):
    {
        // The caller supplies the handle table and record memory. The record
        // contains its own size.
        unsigned char head[6];
        if (!a[2] || !Read(a[2], head, sizeof head))
            return 0;
        const unsigned size = Get32(head);
        if (size < 3 || size > 65536)
            return 0;
        auto *record = static_cast<unsigned char *>(malloc(size * 2));
        if (!record)
        {
            last_error = 8;
            return 0;
        }
        const unsigned result =
            Read(a[2], record, size * 2) ? MetafilePlayRecord(a[0], a[1], a[3], record, size * 2) : 0;
        free(record);
        return result;
    }
    case API_ID("EnumMetaFile"):
    {
        auto *e = MetafileEntry(a[1]);
        if (!e || e->enhanced || e->recording || !a[2])
        {
            last_error = 6;
            return 0;
        }
        const unsigned count = e->objects ? e->objects : 1;
        // Enumerate a snapshot: guest callbacks may delete this metafile and
        // free bits. The loop must not read the released storage.
        const unsigned bytes = e->bytes;
        auto *image = static_cast<unsigned char *>(malloc(bytes ? bytes : 1));
        if (!image)
        {
            last_error = 8;
            return 0;
        }
        memcpy(image, e->bits, bytes);
        const unsigned handles = Allocate(count * 4 + 65536);
        if (!handles)
        {
            free(image);
            last_error = 8;
            return 0;
        }
        const unsigned record = handles + count * 4;

        for (unsigned i = 0; i < count; ++i)
        {
            const unsigned empty = 0;
            Store(handles + i * 4, &empty, 4);
        }
        unsigned at = Win98Metafile::HeaderBytes, result = 1;
        while (at + 6 <= bytes)
        {
            const unsigned size = Get32(image + at);
            if (size < 3 || at + size * 2 > bytes || size * 2 > 65536)
            {
                result = 0;
                break;
            }
            if (!Get16(image + at + 4)) break;
            if (!Store(record, image + at, size * 2))
            {
                result = 0;
                break;
            }
            const unsigned arguments[] = {a[0], handles, record, count, a[3]};
            if (!Call(a[2], arguments, 5) || state == Failed) {
                result = 0;
                break;
            }
            at += size * 2;
        }
        Free(handles);
        free(image);
        return result;

    }
    default:
        break;
    }
    last_error = 120;
    return 0;
}

// Enhanced metafiles. Record layouts, headers and playback are defined in
// src/win98_metafile_emf.h.
namespace
{
unsigned EmfGeometry(unsigned type)
{
    // Number of leading LONG coordinates that extend rclBounds.
    switch (type)
    {
    case 27: case 54: return 2;
    case 42: case 43: case 44: case 45: case 46: case 47: return 4;
    default: return 0;
    }
}
} // namespace

// A record contains iType, nSize and payload. nSize includes the header and
// is a multiple of four.
bool Application::EnhancedWrite(MetafileSlot &e, unsigned type, const unsigned char *payload,
                                unsigned bytes)
{
    const unsigned size = 8 + ((bytes + 3) & ~3u);
    if (e.bytes + size > MetafileLimit)
    {
        last_error = 8;
        return false;
    }
    if (e.bytes + size > e.capacity)
    {
        unsigned capacity = e.capacity ? e.capacity * 2 : 1024;
        while (capacity < e.bytes + size)
            capacity *= 2;
        auto *grown = static_cast<unsigned char *>(realloc(e.bits, capacity));
        if (!grown)
        {
            last_error = 8;
            return false;
        }
        e.bits = grown;
        e.capacity = capacity;
    }
    unsigned char *at = e.bits + e.bytes;
    Put32(at, type);
    Put32(at + 4, size);
    memset(at + 8, 0, size - 8);
    if (bytes)
        memcpy(at + 8, payload, bytes);
    e.bytes += size;
    ++e.records;
    return true;
}

void Application::EnhancedBounds(MetafileSlot &e, int left, int top, int right, int bottom)
{
    Gdi::RECT device = {left,top,right,bottom};
    if(Gdi::DeviceRect(e.dc,device))
    { left=device.left;top=device.top;right=device.right;bottom=device.bottom; }
    if (left > right)
    {
        const int swap = left;
        left = right;
        right = swap;
    }
    if (top > bottom)
    {
        const int swap = top;
        top = bottom;
        bottom = swap;
    }
    if (!e.bounded)
    {
        e.bounds[0] = left;
        e.bounds[1] = top;
        e.bounds[2] = right;
        e.bounds[3] = bottom;
        e.bounded = true;
        return;
    }
    if (left < e.bounds[0]) e.bounds[0] = left;
    if (top < e.bounds[1]) e.bounds[1] = top;
    if (right > e.bounds[2]) e.bounds[2] = right;
    if (bottom > e.bounds[3]) e.bounds[3] = bottom;
}

bool Application::EnhancedRecord(MetafileSlot &e, ApiName name, const unsigned *a, unsigned &result)
{
    if (API_IS(name, "SetPixel")) name = ApiName("SetPixelV");
    for (unsigned i = 0; i < Win98MetafileEmf::TableCount; ++i)
    {
        const auto &table = Win98MetafileEmf::Table[i];
        if (NameId(table.api) != name.id)
            continue;
        unsigned char payload[64];
        unsigned bytes = 0;
        for (const char *p = table.shape; *p; ++p)
        {
            if (*p == '0')
                continue;
            Put32(payload + bytes, a[1 + unsigned(p - table.shape)]);
            bytes += 4;
        }
        int restore_relative = 0;
        if(table.type==34)
        {
            restore_relative=int(a[1])<0?int(a[1]):int(a[1])-int(e.saved_depth)-1;
            if(!a[1] || restore_relative>=0 || unsigned(-restore_relative)>e.saved_depth)
            { result=0;return true; }
            Put32(payload,unsigned(restore_relative));
        }
        const unsigned geometry = EmfGeometry(table.type);
        if (table.type == 54)
        {
            Gdi::POINT previous;
            if(Gdi::CurrentPosition(a[0],previous))EnhancedBounds(e,previous.x,previous.y,previous.x,previous.y);
        }
        if ((geometry == 2 && table.type != 27) || table.type == 15)
            EnhancedBounds(e, int(a[1]), int(a[2]), int(a[1]), int(a[2]));
        else if (geometry == 4)
            EnhancedBounds(e, int(a[1]), int(a[2]), int(a[3]), int(a[4]));
        result = EnhancedWrite(e, table.type, payload, bytes);
        if(result && geometry && Gdi::PathRecording(a[0]))
        {
            // Keep the recording DC's path in step with the EMF stream.
            // Merely moving its cursor for LineTo leaves no figure for a
            // following CloseFigure (native emf_path probe).
            e.recording=false;
            result=GdiApi(name,a);
            e.recording=true;
        }
        else if(result && (table.type==27 || table.type==54))
        {
            e.recording=false;
            const unsigned move[]={a[0],a[1],a[2],0};GdiApi("MoveToEx",move);
            e.recording=true;
        }
        if (result && !geometry && table.type != 15)
        {
            // State setters affect queries on the recording DC as well.
            e.recording = false;
            result = GdiApi(name, a);
            e.recording = true;
            if(result && table.type==33)++e.saved_depth;
            if(result && table.type==34)e.saved_depth=unsigned(int(e.saved_depth)+restore_relative);
        }
        return true;
    }
    switch (name.id)
    {
    case API_ID("PatBlt"):
    {
        unsigned char payload[92] = {};
        Gdi::RECT bounds={(int)a[1],(int)a[2],int(a[1]+a[3]),int(a[2]+a[4])};
        Gdi::DeviceRect(a[0],bounds); memcpy(payload,&bounds,16);
        for(unsigned i=0;i<5;++i)Put32(payload+16+i*4,a[i+1]);
        Put32(payload+44,0x3f800000);Put32(payload+56,0x3f800000);
        EnhancedBounds(e,int(a[1]),int(a[2]),int(a[1]+a[3]),int(a[2]+a[4]));
        result=EnhancedWrite(e,76,payload,sizeof payload);return true;
    }
    case API_ID("SelectObject"):
        result = EnhancedSelect(e, a[0], a[1]);
        return true;
    case API_ID("SelectClipRgn"):
    case API_ID("ExtSelectClipRgn"):
    {
        const unsigned mode = API_IS(name, "SelectClipRgn") ? 5 : a[2];
        unsigned request[] = {a[1], 0, 0};
        const unsigned bytes = a[1] ? GdiApi("GetRegionData", request) : 0;
        if ((a[1] && !bytes) || (!a[1] && mode != 5) || bytes > MetafileLimit - 16)
        { result = 0; return true; }
        const unsigned scratch = Allocate(bytes + 16);
        if (!scratch) { result = 0; last_error = 8; return true; }
        auto *payload = new unsigned char[bytes + 8];
        Put32(payload, bytes); Put32(payload + 4, mode);
        request[1] = bytes; request[2] = scratch;
        bool ok = !bytes || (GdiApi("GetRegionData", request) && Read(scratch, payload + 8, bytes));
        if (ok) ok = EnhancedWrite(e, 75, payload, bytes + 8);
        delete[] payload;
        e.recording = false;
        result = ok ? GdiApi(name, a) : 0;
        e.recording = true;
        if (result && a[1])
        {
            const unsigned box[] = {a[1], scratch}; result = GdiApi("GetRgnBox", box);
        }
        Free(scratch); return true;
    }
    case API_ID("Polygon"):
    case API_ID("Polyline"):
        result = EnhancedPoly(e, name, a);
        return true;
    case API_ID("TextOutA"):
    case API_ID("ExtTextOutA"):
        result = EnhancedText(e, name, a);
        return true;
    default:
        break;
    }
    if (EnhancedRecordMore(e, name, a, result))
        return true;
    if (MustRecordIds.Has(name.id))
    {
        MetafileUnsupported(name, true);
        result = 0;
        return true;
    }
    return false;
}

// EMR_SELECTOBJECT names a handle-table slot. Slot zero belongs to the
// metafile; objects start at one.
unsigned Application::EnhancedSelect(MetafileSlot &e, unsigned dc, unsigned object)
{
    const unsigned type = Gdi::GetObjectType(object);
    if (type != 1 && type != 2 && type != 6)
    {
        last_error = 6;
        return 0;
    }
    // A pattern brush carries its bits (EMR_CREATEMONOBRUSH,
    // EMR_CREATEDIBPATTERNBRUSHPT); EnhancedObjectIndex writes them.
    if (type == 2 && Gdi::PatternBrushDib(object, nullptr, 0))
    {
        const unsigned slot = EnhancedObjectIndex(e, object);
        if (!slot)
            return 0;
        unsigned char select[4];
        Put32(select, slot);
        if (!EnhancedWrite(e, Win98MetafileEmf::SelectObject, select, 4))
            return 0;
        return Gdi::SelectObject(dc, object);
    }
    unsigned index = 0;
    for (unsigned i = 1; i < MetafileObjects; ++i)
        if (e.object_handles[i] == object)
        {
            index = i;
            break;
        }
    if (!index)
    {
        for (unsigned i = 1; i < MetafileObjects; ++i)
            if (!e.object_handles[i])
            {
                index = i;
                break;
            }
        if (!index)
        {
            last_error = 8;
            return 0;
        }
        const unsigned scratch = Allocate(64);
        if (!scratch)
        {
            last_error = 8;
            return 0;
        }
        unsigned char raw[64] = {};
        const unsigned request[] = {object, 64, scratch};
        const unsigned copied = GdiApi("GetObjectA", request);
        const bool ok = copied && Read(scratch, raw, copied <= 64 ? copied : 64);
        Free(scratch);
        if (!ok)
        {
            last_error = 6;
            return 0;
        }
        unsigned char payload[324] = {};
        Put32(payload, index);
        unsigned record = Win98MetafileEmf::CreatePen, bytes = 20;
        if (type == 6)
        {
            // EXTLOGFONTW contains LOGFONTW followed by optional font metadata.
            // Convert the ANSI face using the process code page, not byte casts.
            record = Win98MetafileEmf::ExtCreateFontIndirectW;
            bytes = sizeof payload;
            memcpy(payload + 4, raw, 28);
            for (unsigned i = 0; i < 31 && raw[28 + i]; ++i)
                Put16(payload + 32 + i * 2, AnsiWide(raw[28 + i]));
        }
        else
        {
            if (type == 2) { record = Win98MetafileEmf::CreateBrushIndirect; bytes = 16; }
            memcpy(payload + 4, raw, bytes - 4);
        }
        if (!EnhancedWrite(e, record, payload, bytes))
            return 0;
        e.object_handles[index] = object;
        if (index + 1 > e.objects)
            e.objects = index + 1;
    }
    unsigned char payload[4];
    Put32(payload, index);
    if (!EnhancedWrite(e, Win98MetafileEmf::SelectObject, payload, 4))
        return 0;
    return Gdi::SelectObject(dc, object);
}

// EMR_POLYGON16 and EMR_POLYLINE16 contain bounds, point count and pairs of
// 16-bit coordinates.
unsigned Application::EnhancedPoly(MetafileSlot &e, ApiName name, const unsigned *a)
{
    const unsigned count = a[2];
    if (!count || count > 4096)
    {
        last_error = 87;
        return 0;
    }
    const unsigned bytes = 20 + count * 4;
    auto *payload = new unsigned char[bytes];
    bool ok = true;
    int left = 0, top = 0, right = 0, bottom = 0;
    for (unsigned i = 0; ok && i < count; ++i)
    {
        int point[2];
        ok = Read(a[1] + i * 8, point, sizeof point);
        Put16(payload + 20 + i * 4, unsigned(point[0]) & 65535);
        Put16(payload + 22 + i * 4, unsigned(point[1]) & 65535);
        if (!i)
        {
            left = right = point[0];
            top = bottom = point[1];
        }
        if (point[0] < left) left = point[0];
        if (point[0] > right) right = point[0];
        if (point[1] < top) top = point[1];
        if (point[1] > bottom) bottom = point[1];
    }
    Put32(payload, unsigned(left));
    Put32(payload + 4, unsigned(top));
    Put32(payload + 8, unsigned(right));
    Put32(payload + 12, unsigned(bottom));
    Put32(payload + 16, count);
    unsigned result = 0;
    if (ok)
    {
        EnhancedBounds(e, left, top, right, bottom);
        result = EnhancedWrite(e,
                               API_IS(name, "Polygon") ? Win98MetafileEmf::Polygon16
                                                       : Win98MetafileEmf::Polyline16,
                               payload, bytes);
    }
    delete[] payload;
    return result;
}

// EMR_EXTTEXTOUTA contains bounds, mapping mode, two scales and EMRTEXT, with
// its text at the end of the record.
unsigned Application::EnhancedText(MetafileSlot &e, ApiName name, const unsigned *a)
{
    const bool extended = API_IS(name, "ExtTextOutA");
    const unsigned text = extended ? a[5] : a[3], length = extended ? a[6] : a[4];
    if (length > 4096 || (length && !text))
    {
        last_error = 87;
        return 0;
    }
    const unsigned x = a[1], y = a[2], options = extended ? a[3] : 0;
    char data[4096] = {};
    if (length && !Read(text, data, length))
        return 0;
    int box[4] = {0, 0, 0, 0};
    if (extended && a[4] && (options & (Gdi::ETO_OPAQUE | Gdi::ETO_CLIPPED)) &&
        !Read(a[4], box, sizeof box))
        return 0;
    // The payload contains rclBounds, iGraphicsMode, both scales and EMRTEXT,
    // followed by text. offString is relative to the record start, including
    // the eight-byte header.
    const unsigned prefix = 68, dx_offset = prefix + ((length * 2 + 3) & ~3u);
    const unsigned bytes = dx_offset + length * 4;
    auto *payload = new unsigned char[bytes];
    memset(payload, 0, bytes);
    const bool boxed = box[0] != box[2] || box[1] != box[3];
    Put32(payload, unsigned(boxed ? box[0] : int(x)));
    Put32(payload + 4, unsigned(boxed ? box[1] : int(y)));
    Put32(payload + 8, unsigned(boxed ? box[2] : int(x)));
    Put32(payload + 12, unsigned(boxed ? box[3] : int(y)));
    Put32(payload + 16, 1);          // iGraphicsMode GM_COMPATIBLE
    Put32(payload + 20, 0x3f800000); // exScale 1.0
    Put32(payload + 24, 0x3f800000); // eyScale 1.0
    Put32(payload + 28, x);
    Put32(payload + 32, y);
    Put32(payload + 36, length);
    Put32(payload + 40, prefix + 8); // offString
    Put32(payload + 44, options);
    for (unsigned i = 0; i < 4; ++i)
        Put32(payload + 48 + i * 4, unsigned(box[i]));
    Put32(payload + 64, dx_offset + 8);
    for(unsigned i=0;i<length;++i)Put16(payload+prefix+i*2,AnsiWide((unsigned char)data[i]));
    if (length && extended && a[7])
    {
        if (!Read(a[7], payload + dx_offset, length * 4)) { delete[] payload; return 0; }
    }
    else if (length)
    {
        const unsigned scratch = Allocate(4);
        if (!scratch) { delete[] payload; last_error = 8; return 0; }
        bool ok = true;
        for (unsigned i = 0; i < length && ok; ++i)
        {
            const unsigned args[] = {a[0], (unsigned char)data[i], (unsigned char)data[i], scratch};
            ok = GdiApi("GetCharWidthA", args) && Read(scratch, payload + dx_offset + i * 4, 4);
        }
        Free(scratch);
        if (!ok) { delete[] payload; return 0; }
    }
    if(!boxed && length)
    {
        Gdi::SIZE size={};
        if(Gdi::GetTextExtentPoint32A(a[0],data,int(length),&size))
        {
            long long width=0;
            for(unsigned i=0;i<length;++i)width+=int(Get32(payload+dx_offset+i*4));
            if(width>=-2147483647 && width<=2147483647)
            {
                Put32(payload+8,x+unsigned(width));Put32(payload+12,y+unsigned(size.cy));
            }
        }
    }
    EnhancedBounds(e, int(Get32(payload)), int(Get32(payload + 4)), int(Get32(payload + 8)),
                   int(Get32(payload + 12)));
    const unsigned result = EnhancedWrite(e, Win98MetafileEmf::ExtTextOutW, payload, bytes);
    delete[] payload;
    return result;
}

// CloseEnhMetaFile appends the end record and prepends the header. The header
// is a type-1 record with the description after its 88 fixed bytes.
unsigned Application::EnhancedClose(MetafileSlot &e)
{
    if(e.saved_depth)
    {
        unsigned char restore[4];Put32(restore,unsigned(-int(e.saved_depth)));
        if(!EnhancedWrite(e,34,restore,4))return 0;
        e.saved_depth=0;
    }
    unsigned char eof[12];
    Put32(eof, 0);       // nPalEntries
    Put32(eof + 4, 16);  // offPalEntries, relative to the record start
    Put32(eof + 8, 20);  // nSizeLast
    if (!EnhancedWrite(e, Win98MetafileEmf::Eof, eof, sizeof eof))
        return 0;
    const unsigned description = (e.description_bytes + 3) & ~3u;
    const unsigned head = Win98MetafileEmf::HeaderBytes + description;
    const unsigned total = head + e.bytes;
    auto *image = static_cast<unsigned char *>(malloc(total));
    if (!image)
    {
        last_error = 8;
        return 0;
    }
    memset(image, 0, head);
    Put32(image, Win98MetafileEmf::Header);
    Put32(image + 4, head);
    for (unsigned i = 0; i < 4; ++i)
        Put32(image + 8 + i * 4, unsigned(e.bounds[i]));
    if (!e.framed)
    {
        // Without an explicit frame, convert bounds to hundredths of a
        // millimeter as required by the format.
        for (unsigned i = 0; i < 4; ++i)
        {
            const unsigned axis = i & 1;
            const int value = e.bounds[i];
            const int pixels = int(e.device[axis] ? e.device[axis] : 1);
            const int size = int(e.millimeters[axis] ? e.millimeters[axis] : 1);
            e.frame[i] = int((long long)value * size * 100 / pixels);
        }
    }
    for (unsigned i = 0; i < 4; ++i)
        Put32(image + 24 + i * 4, unsigned(e.frame[i]));
    Put32(image + 40, Win98MetafileEmf::Signature);
    Put32(image + 44, Win98MetafileEmf::VersionValue);
    Put32(image + 48, total);
    Put32(image + 52, e.records + 1);
    Put16(image + 56, e.objects ? e.objects : 1);
    Put16(image + 58, 0);
    Put32(image + 60, e.description_bytes / 2);
    Put32(image + 64, e.description_bytes ? Win98MetafileEmf::HeaderBytes : 0);
    Put32(image + 68, 0);
    Put32(image + 72, e.device[0]);
    Put32(image + 76, e.device[1]);
    Put32(image + 80, e.millimeters[0]);
    Put32(image + 84, e.millimeters[1]);
    if (e.description_bytes)
        memcpy(image + Win98MetafileEmf::HeaderBytes, e.description, e.description_bytes);
    memcpy(image + head, e.bits, e.bytes);
    free(e.bits);
    e.bits = image;
    e.bytes = e.capacity = total;
    e.recording = false;
    metafiles->recording_count--;
    const unsigned dc = e.attached ? 0 : e.dc;
    e.dc = 0;
    if (dc)
    {
        const unsigned request[] = {dc};
        GdiApi("DeleteDC", request);
    }
    if (e.file[0] && !MetafileStore(e.file, e.bits, e.bytes))
    {
        MetafileRelease(e);
        return 0;
    }
    return MetafileHandleOf(&e);
}

// Accept a complete EMF image.
unsigned Application::EnhancedAdopt(const unsigned char *data, unsigned bytes)
{
    if (bytes < Win98MetafileEmf::HeaderBytes || Get32(data) != Win98MetafileEmf::Header ||
        Get32(data + 40) != Win98MetafileEmf::Signature || Get32(data + 4) > bytes ||
        Get32(data + 48) != bytes)
    {
        last_error = 87;
        return 0;
    }
    auto &store = Metafiles();
    for (auto &e : store.entries)
        if (!e.used)
        {
            e.bits = static_cast<unsigned char *>(malloc(bytes));
            if (!e.bits)
            {
                last_error = 8;
                return 0;
            }
            memcpy(e.bits, data, bytes);
            e.used = true;
            e.enhanced = true;
            e.recording = false;
            e.bytes = e.capacity = bytes;
            e.objects = Get16(e.bits + 56);
            e.records = Get32(e.bits + 52);
            return MetafileHandleOf(&e);
        }
    last_error = 8;
    return 0;
}

// Play an EMF record into the target DC. Return FALSE for types without a
// player.
unsigned Application::EnhancedPlayRecord(unsigned dc, unsigned handles, unsigned count,
                                         const unsigned char *record, unsigned bytes)
{
    if (bytes < 8)
        return 0;
    const unsigned type = Get32(record), size = Get32(record + 4);
    if (size < 8 || size > bytes)
        return 0;
    const unsigned char *payload = record + 8;
    const unsigned payload_bytes = size - 8;
    if (type == Win98MetafileEmf::Header || type == Win98MetafileEmf::Eof)
        return 1;
    EnhancedPlayback *playback = metafiles ? metafiles->playback : nullptr;
    while (playback && (playback->dc != dc || playback->handles != handles)) playback = playback->previous;
    // Realize at output, as GDI does. State records retain the logical
    // extents in the playback context, rather than multiplying target scaling
    // repeatedly into already transformed extents.
    if (playback && playback->logical &&
        (type == 15 || type == 29 || type == 30 || (type >= 42 && type <= 47) ||
         type == 54 || type == 76 || type == 83 || type == 84 || type == 86 || type == 87 ||
         (type >= 2 && type <= 8) || type == 53 || (type >= 62 && type <= 64) || (type >= 71 && type <= 74) ||
         type == 77 || type == 80 || type == 81 || type == 85 || (type >= 88 && type <= 91)))
    {
        const char *queries[] = {"GetWindowOrgEx", "GetViewportOrgEx", "GetWindowExtEx", "GetViewportExtEx"};
        int values[8];
        for (unsigned i = 0; i < 4; ++i)
        {
            const unsigned args[] = {playback->logical, playback->scratch + i * 8};
            GdiApi(ApiName(queries[i]), args);
        }
        if (!Read(playback->scratch, values, sizeof values)) return 0;
        int window[2], viewport[2], origin[2];
        for (unsigned axis = 0; axis < 2; ++axis)
        {
            if (!values[4 + axis]) return 0;
            double scale = playback->scale[axis] * values[6 + axis] / values[4 + axis];
            // A scale a hair from a whole number is that number: a page
            // played onto the page it was recorded from (the bands of a
            // printer) has frame and target in a ratio that doubles make
            // 0.99999999, and 1 - 1e-16 would take the branch below 1.
            if (fabs(scale - double(lround(scale))) < 1e-9)
                scale = double(lround(scale));
            const double absolute = scale < 0 ? -scale : scale;
            if (!(absolute >= 1.0 / 32768 && absolute < 32768)) return 0;
            // GDI normalizes an EFLOAT into signed 16-bit viewport
            // and window extents. Subunit scales use the maximum denominator.
            unsigned denominator = 32767;
            if (absolute >= 1)
            {
                denominator = 16384;
                while (absolute * denominator >= 32768 && denominator > 1) denominator >>= 1;
            }
            const double numerator = scale * (absolute < 1 ? 32768 : denominator);
            viewport[axis] = int(numerator);
            if (numerator < viewport[axis]) --viewport[axis];
            window[axis] = int(denominator);
            const double translated = playback->offset[axis] + playback->scale[axis] * values[2 + axis];
            if (!(translated >= -32768 && translated <= 32767)) return 0;
            origin[axis] = int(translated < 0 ? translated - .5 : translated + .5);
        }
        if (getenv("NEO98_TRACE_PRINT") && log)
        {
            char line[300];
            snprintf(line, sizeof line, "EMF realize type %u values %d,%d %d,%d %d,%d %d,%d -> window %d,%d viewport %d,%d origin %d,%d",
                     type, values[0], values[1], values[2], values[3], values[4], values[5], values[6], values[7],
                     window[0], window[1], viewport[0], viewport[1], origin[0], origin[1]);
            log(line);
        }
        const unsigned mode[] = {dc, 8}; GdiApi("SetMapMode", mode);
        const unsigned wo[] = {dc, unsigned(values[0]), unsigned(values[1]), 0};
        const unsigned vo[] = {dc, unsigned(origin[0]), unsigned(origin[1]), 0};
        const unsigned we[] = {dc, unsigned(window[0]), unsigned(window[1]), 0};
        const unsigned ve[] = {dc, unsigned(viewport[0]), unsigned(viewport[1]), 0};
        GdiApi("SetWindowOrgEx", wo); GdiApi("SetViewportOrgEx", vo);
        GdiApi("SetWindowExtEx", we); GdiApi("SetViewportExtEx", ve);
    }
    if (const auto *table = Win98MetafileEmf::Find(type))
    {
        unsigned args[10] = {dc};
        unsigned used = 0;
        for (const char *p = table->shape; *p; ++p)
        {
            const unsigned index = 1 + unsigned(p - table->shape);
            if (*p == '0')
            {
                args[index] = 0;
                continue;
            }
            if (used + 4 > payload_bytes)
                return 0;
            args[index] = Get32(payload + used);
            used += 4;
        }
        if (playback && playback->logical)
        {
            if ((type >= 9 && type <= 12) || type == 17 || type == 31 || type == 32)
            {
                args[0] = playback->logical;
                GdiApi(ApiName(table->api), args);
                return state == Failed ? 0 : 1;
            }
            if (type == 33 || type == 34)
            {
                args[0] = playback->logical; GdiApi(ApiName(table->api), args); args[0] = dc;
            }
        }
        // As with WMF, these calls usually return previous state, not a
        // success flag.
        GdiApi(ApiName(table->api), args);
        return state == Failed ? 0 : 1;
    }
    if (type == 76 && payload_bytes >= 92 && Get32(payload + 80))
    {
        unsigned played = 0;
        EnhancedPlayMore(dc, handles, count, type, payload, payload_bytes, played);
        return state == Failed ? 0 : 1;
    }
    {
        unsigned played = 0;
        if (type != 76 && EnhancedPlayMore(dc, handles, count, type, payload, payload_bytes, played))
            return state == Failed ? 0 : 1;
    }
    switch (type)
    {
    case 76: // EMR_BITBLT without a source bitmap (PatBlt)
    {
        if(payload_bytes<92 || Get32(payload+80) || Get32(payload+88))return 0;
        const unsigned args[]={dc,Get32(payload+16),Get32(payload+20),Get32(payload+24),Get32(payload+28),Get32(payload+32)};
        return GdiApi("PatBlt",args);
    }
    case 75: // EMR_EXTSELECTCLIPRGN
    {
        if (payload_bytes < 8) return 0;
        const unsigned length = Get32(payload), mode = Get32(payload + 4);
        if (length > payload_bytes - 8) return 0;
        unsigned region = 0;
        if (length)
        {
            const unsigned scratch = Allocate(length);
            if (!scratch) return 0;
            const unsigned create[] = {0, length, scratch};
            if (Store(scratch, payload + 8, length)) region = GdiApi("ExtCreateRegion", create);
            Free(scratch); if (!region) return 0;
        }
        const unsigned select[] = {dc, region, mode};
        const unsigned result = GdiApi("ExtSelectClipRgn", select);
        if (region) { const unsigned dead[] = {region}; GdiApi("DeleteObject", dead); }
        return result != 0;
    }
    case Win98MetafileEmf::SelectObject:
    {
        if (payload_bytes < 4)
            return 0;
        const unsigned index = Get32(payload);
        unsigned handle = 0;
        if (index & Win98MetafileEmf::StockObject)
        {
            const unsigned stock[] = {index & 0x7fffffffu};
            handle = Api("GetStockObject", stock);
        }
        else if (index < count)
            Read(handles + index * 4, &handle, 4);
        if (!handle)
            return 0;
        const unsigned args[] = {dc, handle};
        return GdiApi("SelectObject", args) ? 1 : 0;
    }
    case Win98MetafileEmf::DeleteObject:
    {
        if (payload_bytes < 4)
            return 0;
        const unsigned index = Get32(payload);
        unsigned handle = 0;
        if (index >= count || !Read(handles + index * 4, &handle, 4) || !handle)
            return 0;
        const unsigned args[] = {handle};
        const unsigned result = GdiApi("DeleteObject", args);
        const unsigned empty = 0;
        Store(handles + index * 4, &empty, 4);
        return result ? 1 : 0;
    }
    case Win98MetafileEmf::CreatePen:
    case Win98MetafileEmf::CreateBrushIndirect:
    {
        const unsigned structure = type == Win98MetafileEmf::CreatePen ? 16u : 12u;
        if (payload_bytes < 4 + structure)
            return 0;
        const unsigned index = Get32(payload);
        if (!index || index >= count)
            return 0;
        const unsigned scratch = Allocate(structure);
        if (!scratch)
            return 0;
        const unsigned args[] = {scratch};
        const unsigned handle =
            Store(scratch, payload + 4, structure)
                ? GdiApi(type == Win98MetafileEmf::CreatePen ? ApiName("CreatePenIndirect")
                                                             : ApiName("CreateBrushIndirect"),
                         args)
                : 0;
        Free(scratch);
        if (!handle)
            return 0;
        return Store(handles + index * 4, &handle, 4) ? 1 : 0;
    }
    case Win98MetafileEmf::ExtCreateFontIndirectW:
    {
        if (payload_bytes < 324) return 0;
        const unsigned index = Get32(payload);
        if (!index || index >= count) return 0;
        unsigned char font[60] = {};
        memcpy(font, payload + 4, 28);
        for (unsigned i = 0; i < 31; ++i)
        {
            const unsigned character = Get16(payload + 32 + i * 2);
            if (!character) break;
            font[28 + i] = (unsigned char)AnsiNarrow(character);
        }
        const unsigned scratch = Allocate(sizeof font);
        if (!scratch) return 0;
        const unsigned args[] = {scratch};
        const unsigned handle = Store(scratch, font, sizeof font)
                                  ? GdiApi("CreateFontIndirectA", args) : 0;
        Free(scratch);
        if (!handle) return 0;
        return Store(handles + index * 4, &handle, 4) ? 1 : 0;
    }
    case Win98MetafileEmf::Polygon16:
    case Win98MetafileEmf::Polyline16:
    {
        if (payload_bytes < 20)
            return 0;
        const unsigned count16 = Get32(payload + 16);
        if (!count16 || count16 > 8192 || payload_bytes < 20 + count16 * 4)
            return 0;
        const unsigned scratch = Allocate(count16 * 8);
        if (!scratch)
            return 0;
        bool ok = true;
        for (unsigned i = 0; ok && i < count16; ++i)
        {
            const int point[2] = {Signed16(Get16(payload + 20 + i * 4)),
                                  Signed16(Get16(payload + 22 + i * 4))};
            ok = Store(scratch + i * 8, point, sizeof point);
        }
        const unsigned args[] = {dc, scratch, count16};
        const unsigned result =
            ok ? GdiApi(type == Win98MetafileEmf::Polygon16 ? ApiName("Polygon") : ApiName("Polyline"),
                        args)
               : 0;
        Free(scratch);
        return result ? 1 : 0;
    }
    case Win98MetafileEmf::ExtTextOutA:
    case Win98MetafileEmf::ExtTextOutW:
    {
        if (payload_bytes < 68)
            return 0;
        const unsigned x = Get32(payload + 28), y = Get32(payload + 32);
        const unsigned length = Get32(payload + 36), offset = Get32(payload + 40);
        const unsigned options = Get32(payload + 44);
        const unsigned text_bytes=length*(type==Win98MetafileEmf::ExtTextOutW?2:1);
        if (length > 4096 || offset < 8 || offset - 8 > payload_bytes || text_bytes > payload_bytes-(offset-8))
            return 0;
        const bool boxed = (options & (Gdi::ETO_OPAQUE | Gdi::ETO_CLIPPED)) != 0;
        const unsigned dx_offset = Get32(payload + 64);
        if (dx_offset && (dx_offset < 8 || dx_offset - 8 > payload_bytes ||
                          length > (payload_bytes - (dx_offset - 8)) / 4)) return 0;
        const unsigned scratch = Allocate(length + 24 + length * 4);
        if (!scratch)
            return 0;
        char text[4096];
        for(unsigned i=0;i<length;++i)text[i]=type==Win98MetafileEmf::ExtTextOutW
            ?char(AnsiNarrow(Get16(payload+offset-8+i*2))):char(payload[offset-8+i]);
        bool ok = !length || Store(scratch, text, length);
        unsigned rect = 0;
        if (ok && boxed)
        {
            rect = scratch + length + 8;
            ok = Store(rect, payload + 48, 16);
        }
        const unsigned dx = dx_offset ? scratch + length + 24 : 0;
        if (ok && dx) ok = Store(dx, payload + dx_offset - 8, length * 4);
        const unsigned args[] = {dc, x, y, options, rect, scratch, length, dx};
        const unsigned result = ok ? GdiApi("ExtTextOutA", args) : 0;
        Free(scratch);
        return result ? 1 : 0;
    }
    default:
        break;
    }
    return 0;
}

// PlayEnhMetaFile maps the metafile frame to the target rectangle.
// SaveDC/RestoreDC preserves the previous mapping mode.
unsigned Application::EnhancedPlay(unsigned dc, MetafileSlot &e, unsigned rectangle,
                                   unsigned procedure, unsigned data)
{
    const unsigned header = Get32(e.bits + 4);
    if (header < Win98MetafileEmf::HeaderBytes || header > e.bytes)
        return 0;
    const unsigned count = Get16(e.bits + 56) ? Get16(e.bits + 56) : 1u;
    const unsigned handles = Allocate(count * 4 + (procedure ? 65536u : 0u));
    if (!handles)
    {
        last_error = 8;
        return 0;
    }
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned empty = 0;
        Store(handles + i * 4, &empty, 4);
    }
    const unsigned save_args[] = {dc};
    const unsigned saved = dc ? GdiApi("SaveDC", save_args) : 0;
    if (dc && !saved) { Free(handles); return 0; }
    if (saved)
    {
        const struct { const char *api; unsigned value; } defaults[] = {
            {"SetTextAlign",0},{"SetBkColor",0xffffff},{"SetTextColor",0},
            {"SetROP2",13},{"SetArcDirection",1},{"SetPolyFillMode",1},{"SetStretchBltMode",1}
        };
        for (const auto &setting : defaults)
        {
            const unsigned args[] = {dc, setting.value}; GdiApi(ApiName(setting.api), args);
        }
    }
    const unsigned copy = handles + count * 4;
    // Callbacks may delete the enumerated metafile and free bits. Use a copy
    // for callback enumeration; direct playback can read the original
    // storage.
    const unsigned bytes = e.bytes;
    unsigned char *owned = nullptr;
    if (procedure)
    {
        owned = static_cast<unsigned char *>(malloc(bytes ? bytes : 1));
        if (!owned)
        {
            last_error = 8;
            if (saved) { const unsigned restore[] = {dc, saved}; GdiApi("RestoreDC", restore); }
            Free(handles);
            return 0;
        }
        memcpy(owned, e.bits, bytes);
    }
    const unsigned char *image = owned ? owned : e.bits;
    EnhancedPlayback playback;
    playback.dc = dc; playback.handles = handles;
    int target[4];
    if (saved && rectangle && Read(rectangle, target, sizeof target))
    {
        playback.logical = Gdi::CreateCompatibleDC(dc);
        playback.scratch = Allocate(32);
        if (!playback.logical || !playback.scratch)
        {
            if (playback.logical) Gdi::DeleteDC(playback.logical);
            if (playback.scratch) Free(playback.scratch);
            const unsigned restore[] = {dc, saved}; GdiApi("RestoreDC", restore);
            free(owned); Free(handles); last_error = 8; return 0;
        }
        // GDI: physical frame -> requested logical rectangle ->
        // destination device coordinates. rclBounds is not the playback frame.
        int destination[4]; memcpy(destination, target, sizeof target);
        Store(playback.scratch, destination, sizeof destination);
        const unsigned convert[] = {dc, playback.scratch, 2};
        GdiApi("LPtoDP", convert); Read(playback.scratch, destination, sizeof destination);
        for (unsigned axis = 0; axis < 2; ++axis)
        {
            const int start = int(Get32(image + 24 + axis * 4));
            const int finish = int(Get32(image + 32 + axis * 4));
            const unsigned pixels = Get32(image + 72 + axis * 4);
            const unsigned mm = Get32(image + 80 + axis * 4);
            const double span = double(finish) - start;
            const double target_span = double(destination[axis + 2]) - destination[axis];
            const double physical = span ? target_span / span : target_span + 1;
            playback.scale[axis] = pixels ? physical * (double(mm) * 100 / pixels) : 1;
            playback.offset[axis] = destination[axis] - physical * start;
        }
        if (getenv("NEO98_TRACE_PRINT") && log)
        {
            char line[300];
            snprintf(line, sizeof line, "EMF play frame %d,%d,%d,%d device %u,%u mm %u,%u target %d,%d,%d,%d scale %f,%f offset %f,%f",
                     int(Get32(image + 24)), int(Get32(image + 28)), int(Get32(image + 32)), int(Get32(image + 36)),
                     Get32(image + 72), Get32(image + 76), Get32(image + 80), Get32(image + 84), destination[0],
                     destination[1], destination[2], destination[3], playback.scale[0], playback.scale[1],
                     playback.offset[0], playback.offset[1]);
            log(line);
        }
        const unsigned mode[] = {dc, 8}, origin[] = {dc, 0, 0, 0}, extent[] = {dc, 1, 1, 0};
        GdiApi("SetMapMode", mode);
        GdiApi("SetWindowOrgEx", origin); GdiApi("SetViewportOrgEx", origin);
        GdiApi("SetWindowExtEx", extent); GdiApi("SetViewportExtEx", extent);
    }
    playback.previous = Metafiles().playback;
    Metafiles().playback = &playback;

    // Enumeration includes the header; playback starts after it.
    unsigned at = procedure ? 0 : header, result = 1;
    while (at + 8 <= bytes)
    {
        const unsigned size = Get32(image + at + 4);
        if (size < 8 || (size & 3) || at + size > bytes)
        {
            result = 0;
            break;
        }
        if (procedure)
        {
            if (size > 65536 || !Store(copy, image + at, size))
            {
                result = 0;
                break;
            }
            const unsigned arguments[] = {dc, handles, copy, count, data};
            if (!Call(procedure, arguments, 5) || state == Failed)
                break;
        }
        else if (!EnhancedPlayRecord(dc, handles, count, image + at, size) || state == Failed)
        {
            if(log)
            {
                char message[]="EMF playback: record 0x00000000 failed";
                const unsigned type=Get32(image+at);
                for(unsigned i=0;i<8;++i)message[23+i]="0123456789abcdef"[(type>>(28-i*4))&15];
                log(message);
            }
            result = 0;
            // The page of a banding printer plays on past a drawing the
            // driver cannot do (the text-only printer has no pen).
            if (!emf_play_continue || state == Failed)
                break;
        }
        if (Get32(image + at) == Win98MetafileEmf::Eof)
            break;
        at += size;
    }
    Metafiles().playback = playback.previous;
    if (playback.logical) Gdi::DeleteDC(playback.logical);
    if (playback.scratch) Free(playback.scratch);
    free(owned);
    if (saved)
    {
        const unsigned restore[] = {dc, saved};
        GdiApi("RestoreDC", restore);
    }

    for (unsigned i = 0; i < count; ++i)
    {
        unsigned handle = 0;
        if (Read(handles + i * 4, &handle, 4) && handle)
        {
            const unsigned dead[] = {handle};
            GdiApi("DeleteObject", dead);
        }
    }
    Free(handles);
    return result;
}

unsigned Application::EnhancedApi(ApiName name, const unsigned *a)
{
    auto &store = Metafiles();
    switch (name.id)
    {
    case API_ID("CreateEnhMetaFileA"):
    {
        for (auto &e : store.entries)
            if (!e.used)
            {
                // Advance the slot generation so stale handles cannot
                // identify a new metafile.
                const unsigned generation = e.generation;
                e = MetafileSlot{};
                e.generation = generation;
                if (a[1])
                {
                    const char *path = ReadString(a[1]);
                    if (!path)
                        return 0;
                    unsigned i = 0;
                    while (i < 259 && path[i])
                    {
                        e.file[i] = path[i];
                        ++i;
                    }
                    e.file[i] = 0;
                }
                if (a[2])
                {
                    int frame[4];
                    if (!Read(a[2], frame, sizeof frame))
                        return 0;
                    for (unsigned i = 0; i < 4; ++i)
                        e.frame[i] = frame[i];
                    e.framed = true;
                }
                if (a[3])
                {
                    // Descriptions are double-null-terminated UTF-16. Widen
                    // ANSI bytes directly from guest memory; ReadString would
                    // stop at the first null and truncate the description.
                    unsigned char text[252] = {};
                    if (!Read(a[3], text, sizeof text - 2))
                    {
                        unsigned i = 0;
                        while (i < sizeof text - 2 && Read(a[3] + i, text + i, 1) && text[i])
                            ++i;
                    }
                    unsigned i = 0;
                    while (i < 250 && (text[i] || text[i + 1]))
                    {
                        Put16(e.description + i * 2, text[i]);
                        ++i;
                    }
                    Put16(e.description + i * 2, 0);
                    Put16(e.description + i * 2 + 2, 0);
                    e.description_bytes = i * 2 + 4;
                }
                const unsigned dc = OwnGdi(Gdi::CreateCompatibleDC(0), 2);
                if (!dc)
                {
                    last_error = 8;
                    return 0;
                }
                const unsigned reference = a[0] && Gdi::ValidDC(a[0]) ? a[0] : dc;
                e.device[0] = Gdi::DeviceCaps(reference, 8);   // HORZRES
                e.device[1] = Gdi::DeviceCaps(reference, 10);  // VERTRES
                e.millimeters[0] = Gdi::DeviceCaps(reference, 4);  // HORZSIZE
                e.millimeters[1] = Gdi::DeviceCaps(reference, 6);  // VERTSIZE
                e.used = e.recording = e.enhanced = true;
                e.dc = dc;
                store.recording_count++;
                return dc;
            }
        last_error = 8;
        return 0;
    }
    case API_ID("CloseEnhMetaFile"):
    {
        auto *e = RecordingMetafile(a[0]);
        if (!e || !e->enhanced || e->attached)
        {
            last_error = 6;
            return 0;
        }
        return EnhancedClose(*e);
    }
    case API_ID("DeleteEnhMetaFile"):
    {
        auto *e = MetafileEntry(a[0]);
        if (!e || !e->enhanced)
        {
            last_error = 6;
            return 0;
        }
        MetafileRelease(*e);
        return 1;
    }
    case API_ID("GetEnhMetaFileBits"):
    {
        auto *e = MetafileEntry(a[0]);
        if (!e || !e->enhanced || e->recording)
        {
            last_error = 6;
            return 0;
        }
        if (!a[2])
            return e->bytes;
        if (a[1] < e->bytes)
            return 0;
        return Store(a[2], e->bits, e->bytes) ? e->bytes : 0;
    }
    case API_ID("GetWinMetaFileBits"):
    {
        // GetWinMetaFileBits(hemf, cbBuffer, lpbBuffer, fnMapMode, hdcRef):
        // the records of an enhanced metafile as a Windows metafile. GDI32
        // plays the enhanced records into an old-format recording and hands
        // out its bits; with a null buffer it answers the size. The scaling
        // the original derives from fnMapMode and the reference device is not
        // implemented: the records arrive in the units they were recorded in.
        auto *source = MetafileEntry(a[0]);
        if (!source || !source->enhanced || source->recording) { last_error = 6; return 0; }
        if (a[2] && (!a[1] || !virtual_memory.Access(a[2], a[1], true))) { last_error = 87; return 0; }
        const unsigned none[] = {0};
        const unsigned recording = MetafileApi("CreateMetaFileA", none);
        if (!recording) return 0;
        const unsigned play[] = {recording, a[0], 0};
        EnhancedApi("PlayEnhMetaFile", play);
        const unsigned close[] = {recording};
        const unsigned old_format = MetafileApi("CloseMetaFile", close);
        if (!old_format) return 0;
        const unsigned bits[] = {old_format, a[2] ? a[1] : 0, a[2]};
        const unsigned result = MetafileApi("GetMetaFileBitsEx", bits);
        const unsigned drop[] = {old_format};
        MetafileApi("DeleteMetaFile", drop);
        return result;
    }
    case API_ID("SetWinMetaFileBits"):
    {
        // Positive anisotropic/isotropic extents specify a frame in 0.01 mm.
        // Otherwise the reference device supplies the initial viewport. WMF
        // window extents then determine how much of that surface is drawn.
        if (!a[0] || !a[1] || !virtual_memory.Access(a[1], a[0], false)) { last_error = 87; return 0; }
        if (a[3] && !virtual_memory.Access(a[3], 16, false)) { last_error = 87; return 0; }
        const unsigned bits[] = {a[0], a[1]};
        const unsigned old_format = MetafileApi("SetMetaFileBitsEx", bits);
        if (!old_format) return 0;
        unsigned frame = 0;
        if (a[3])
        {
            const unsigned mode = Read32(a[3]);
            const int width = (int)Read32(a[3] + 4), height = (int)Read32(a[3] + 8);
            if ((mode == 7 || mode == 8) && width > 0 && height > 0)
            {
                frame = Allocate(16);
                if (frame) { const unsigned rectangle[4] = {0, 0, (unsigned)width, (unsigned)height}; Store(frame, rectangle, sizeof rectangle); }
            }
        }
        const unsigned create[] = {a[2], 0, frame, 0};
        const unsigned recording = EnhancedApi("CreateEnhMetaFileA", create);
        if (frame) Free(frame);
        unsigned result = 0;
        if (recording)
        {
            const unsigned mode = a[3] ? Read32(a[3]) : 8;
            if (mode == 7 || mode == 8)
            {
                const auto *entry = RecordingMetafile(recording);
                int width = entry->device[0], height = entry->device[1];
                const int x = a[3] ? int(Read32(a[3] + 4)) : 0;
                const int y = a[3] ? int(Read32(a[3] + 8)) : 0;
                if (x > 0 && y > 0)
                {
                    width = int((static_cast<long long>(x) * width) / (entry->millimeters[0] * 100));
                    height = int((static_cast<long long>(y) * height) / (entry->millimeters[1] * 100));
                }
                if (!width) width = 1;
                if (!height) height = 1;
                const unsigned mapping[] = {recording, mode};
                const unsigned extent[] = {recording, unsigned(width), unsigned(height), 0};
                GdiApi("SetMapMode", mapping);
                GdiApi("SetWindowExtEx", extent);
                GdiApi("SetViewportExtEx", extent);
            }
            const unsigned play[] = {recording, old_format};
            MetafileApi("PlayMetaFile", play);
            const unsigned close[] = {recording};
            result = EnhancedApi("CloseEnhMetaFile", close);
        }
        const unsigned drop[] = {old_format};
        MetafileApi("DeleteMetaFile", drop);
        return result;
    }
    case API_ID("SetEnhMetaFileBits"):
    {
        if (!a[0] || !a[1] || a[0] > MetafileLimit)
        {
            last_error = 87;
            return 0;
        }
        auto *data = static_cast<unsigned char *>(malloc(a[0]));
        if (!data)
        {
            last_error = 8;
            return 0;
        }
        const unsigned handle = Read(a[1], data, a[0]) ? EnhancedAdopt(data, a[0]) : 0;
        free(data);
        return handle;
    }
    case API_ID("GetEnhMetaFileHeader"):
    {
        auto *e = MetafileEntry(a[0]);
        if (!e || !e->enhanced || e->recording)
        {
            last_error = 6;
            return 0;
        }
        const unsigned header = Get32(e->bits + 4);
        if (!a[2])
            return header;
        const unsigned length = a[1] < header ? a[1] : header;
        return length && Store(a[2], e->bits, length) ? length : 0;
    }
    case API_ID("GetEnhMetaFilePaletteEntries"):
    {
        auto *e = MetafileEntry(a[0]);
        if (!e || !e->enhanced || e->recording)
        {
            last_error = 6;
            return ~0u;
        }
        // This recorder emits no palette records, so nPalEntries is zero.
        return Get32(e->bits + 68);
    }
    case API_ID("GetEnhMetaFileDescriptionA"):
    {
        auto *e = MetafileEntry(a[0]);
        if (!e || !e->enhanced || e->recording)
        {
            last_error = 6;
            return ~0u;
        }
        const unsigned characters = Get32(e->bits + 60), offset = Get32(e->bits + 64);
        if (!characters || !offset || offset + characters * 2 > e->bytes)
            return 0;
        if (!a[2])
            return characters;
        const unsigned length = a[1] < characters ? a[1] : characters;
        char text[256];
        const unsigned copied = length < sizeof text ? length : unsigned(sizeof text);
        for (unsigned i = 0; i < copied; ++i)
            text[i] = char(Get16(e->bits + offset + i * 2));
        return Store(a[2], text, copied) ? copied : 0;
    }
    case API_ID("CopyEnhMetaFileA"):
    {
        auto *e = MetafileEntry(a[0]);
        if (!e || !e->enhanced || e->recording)
        {
            last_error = 6;
            return 0;
        }
        const unsigned handle = EnhancedAdopt(e->bits, e->bytes);
        auto *copy = MetafileEntry(handle);
        if (handle && a[1])
        {
            const char *path = ReadString(a[1]);
            if (!path)
                return 0;
            unsigned i = 0;
            while (i < 259 && path[i])
            {
                copy->file[i] = path[i];
                ++i;
            }
            copy->file[i] = 0;
            if (!MetafileStore(copy->file, copy->bits, copy->bytes))
                return 0;
        }
        return handle;
    }
    case API_ID("PlayEnhMetaFile"):
    {
        auto *e = MetafileEntry(a[1]);
        if (!e || !e->enhanced || e->recording || !Gdi::ValidDC(a[0]))
        {
            last_error = 6;
            return 0;
        }
        return EnhancedPlay(a[0], *e, a[2], 0, 0);
    }
    case API_ID("PlayEnhMetaFileRecord"):
    {
        unsigned char head[8];
        if (!a[2] || !Read(a[2], head, sizeof head))
            return 0;
        const unsigned size = Get32(head + 4);
        if (size < 8 || (size & 3) || size > 65536)
            return 0;
        auto *record = static_cast<unsigned char *>(malloc(size));
        if (!record)
        {
            last_error = 8;
            return 0;
        }
        const unsigned result =
            Read(a[2], record, size) ? EnhancedPlayRecord(a[0], a[1], a[3], record, size) : 0;
        free(record);
        return result;
    }
    case API_ID("EnumEnhMetaFile"):
    {
        auto *e = MetafileEntry(a[1]);
        if (!e || !e->enhanced || e->recording || !a[2] || (a[0] && !a[4]))
        {
            last_error = 6;
            return 0;
        }
        return EnhancedPlay(a[0], *e, a[4], a[2], a[3]);
    }
    case API_ID("gdiPlaySpoolStream"):
        // Printing is not implemented. Without a spooler there is no stream
        // for this call to play.
        last_error = 50;
        return 0;
    default:
        break;
    }
    last_error = 120;
    return 0;
}

// For the gates of src/x86_gdi32_gates.cpp, which see only the DC: 0 when
// it records nothing, 1 for a WMF DC, 2 for an EMF DC.
unsigned Application::MetafileKindOf(unsigned dc)
{
    const auto *e = RecordingMetafile(dc);
    return !e ? 0 : e->enhanced ? 2 : 1;
}
unsigned Application::MetafileObjectType(unsigned handle)
{
    if(const auto *e=MetafileEntry(handle))return e->recording?0:e->enhanced?13:9;
    if(const auto *e=RecordingMetafile(handle))return e->attached?0:e->enhanced?12:4;
    return 0;
}
// GDI.EXE's banding: the page of a printer DC is recorded into an enhanced
// metafile while the DC stays the printer's (segment 8, 1336h with segment 34,
// 04C6h: the reference device is the DC itself, the frame the page in
// hundredths of a millimetre, the file a temporary one). Answers the slot's
// handle; EnhancedClose of it gives the metafile.
unsigned Application::EnhancedAttach(unsigned dc, const char *file, const int *frame)
{
    auto &store = Metafiles();
    for (auto &e : store.entries)
        if (!e.used)
        {
            const unsigned generation = e.generation;
            e = MetafileSlot{};
            e.generation = generation;
            if (file)
                snprintf(e.file, sizeof e.file, "%s", file);
            if (frame)
            {
                for (unsigned i = 0; i < 4; ++i)
                    e.frame[i] = frame[i];
                e.framed = true;
            }
            e.device[0] = Gdi::DeviceCaps(dc, 8);
            e.device[1] = Gdi::DeviceCaps(dc, 10);
            e.millimeters[0] = Gdi::DeviceCaps(dc, 4);
            e.millimeters[1] = Gdi::DeviceCaps(dc, 6);
            e.used = e.recording = e.enhanced = e.attached = true;
            e.dc = dc;
            store.recording_count++;
            return MetafileHandleOf(&e);
        }
    last_error = 8;
    return 0;
}
// The metafile of an attached recording, closed; 0 when the DC records none.
unsigned Application::EnhancedDetach(unsigned dc)
{
    auto *e = RecordingMetafile(dc);
    return e && e->attached ? EnhancedClose(*e) : 0;
}
bool Application::EnhancedAttached(unsigned dc)
{
    const auto *e = RecordingMetafile(dc);
    return e && e->attached;
}
// Playing a metafile handle and deleting it, for the band loop.
unsigned Application::EnhancedPlayHandle(unsigned dc, unsigned handle, unsigned rectangle)
{
    auto *e = MetafileEntry(handle);
    if (!e || !e->enhanced || e->recording)
        return 0;
    return EnhancedPlay(dc, *e, rectangle, 0, 0);
}
void Application::EnhancedDelete(unsigned handle)
{
    if (auto *e = MetafileEntry(handle))
        MetafileRelease(*e);
}
bool Application::EnhancedRecordRaw(unsigned dc, unsigned type, const unsigned char *payload, unsigned bytes)
{
    auto *e = RecordingMetafile(dc);
    return e && e->enhanced && EnhancedWrite(*e, type, payload, bytes);
}
void Application::EnhancedBoundsRaw(unsigned dc, int left, int top, int right, int bottom)
{
    if (auto *e = RecordingMetafile(dc); e && e->enhanced)
        EnhancedBounds(*e, left, top, right, bottom);
}
// GetEnhMetaFileA, GDI over the helper : the file must hold a
// header of 58h bytes with iType 1, the signature " EMF", a nonzero handle
// count and a byte count that is a multiple of four. The original keeps the
// file open and reads records on demand; the port takes the nBytes bytes at
// once, so a file shorter than its own byte count is refused here.
unsigned Application::EnhancedOpenFile(unsigned path)
{
    if (!path || !virtual_memory.Access(path, 1, false))
        return 0;
    unsigned bytes = 0;
    unsigned char *data = MetafileLoad(path, bytes);
    if (!data)
        return 0;
    unsigned handle = 0;
    if (bytes >= 0x58 && Get32(data) == 1 && Get32(data + 40) == Win98MetafileEmf::Signature &&
        Get16(data + 56) && !(Get32(data + 48) & 3) && Get32(data + 48) <= bytes)
        handle = EnhancedAdopt(data, Get32(data + 48));
    free(data);
    return handle;
}
} // namespace X86


namespace X86
{
namespace
{
// The records of src/x86_gdi_metafile.cpp's second half (EnhancedRecordMore).
enum : unsigned
{
    EmrPolyBezier = 2, EmrPolygon = 3, EmrPolyline = 4, EmrPolyBezierTo = 5, EmrPolylineTo = 6, EmrPolyPolyline = 7,
    EmrPolyPolygon = 8, EmrSelectPalette = 48, EmrCreatePalette = 49, EmrRealizePalette = 52, EmrExtFloodFill = 53,
    EmrFillPath = 62, EmrStrokeAndFillPath = 63, EmrStrokePath = 64, EmrFillRgn = 71, EmrFrameRgn = 72,
    EmrInvertRgn = 73, EmrPaintRgn = 74, EmrBitBlt = 76, EmrStretchBlt = 77, EmrSetDIBitsToDevice = 80,
    EmrStretchDIBits = 81, EmrPolyBezier16 = 85, EmrPolyBezierTo16 = 88, EmrPolylineTo16 = 89,
    EmrPolyPolyline16 = 90, EmrPolyPolygon16 = 91
};
bool Fits16(int v) { return v >= -32768 && v <= 32767; }
} // namespace

// The handle-table slot of a pen, brush, font or palette in the recording,
// written with its creation record the first time.
unsigned Application::EnhancedObjectIndex(MetafileSlot &e, unsigned object)
{
    const unsigned type = Gdi::GetObjectType(object);
    if (type != 1 && type != 2 && type != 5 && type != 6)
    {
        last_error = 6;
        return 0;
    }
    for (unsigned i = 1; i < MetafileObjects; ++i)
        if (e.object_handles[i] == object)
            return i;
    unsigned index = 0;
    for (unsigned i = 1; i < MetafileObjects && !index; ++i)
        if (!e.object_handles[i])
            index = i;
    if (!index)
    {
        last_error = 8;
        return 0;
    }
    if (type == 2)
        if (const unsigned dib_bytes = Gdi::PatternBrushDib(object, nullptr, 0))
        {
            // EMR_CREATEMONOBRUSH (93) for a monochrome pattern, otherwise
            // EMR_CREATEDIBPATTERNBRUSHPT (94): ihBrush, iUsage, offBmi, cbBmi,
            // offBits, cbBits, then the BITMAPINFO and the bits.
            auto *dib = static_cast<unsigned char *>(malloc(dib_bytes));
            if (!dib || Gdi::PatternBrushDib(object, dib, dib_bytes) != dib_bytes)
            {
                free(dib);
                return 0;
            }
            const unsigned bits = Get16(dib + 14), info = 40 + (bits == 1 ? 8 : 0);
            auto *payload = static_cast<unsigned char *>(calloc(1, 24 + dib_bytes));
            bool ok = payload != nullptr;
            if (ok)
            {
                Put32(payload, index);
                Put32(payload + 4, 0);
                Put32(payload + 8, 32);
                Put32(payload + 12, info);
                Put32(payload + 16, 32 + info);
                Put32(payload + 20, dib_bytes - info);
                memcpy(payload + 24, dib, dib_bytes);
                ok = EnhancedWrite(e, bits == 1 ? 93u : 94u, payload, 24 + dib_bytes);
            }
            free(payload);
            free(dib);
            if (!ok)
                return 0;
            e.object_handles[index] = object;
            if (index + 1 > e.objects)
                e.objects = index + 1;
            return index;
        }
    if (type == 5)
    {
        // EMR_CREATEPALETTE: ihPal and a LOGPALETTE (version 300h).
        const unsigned count_query[] = {object, 0, 0, 0};
        const unsigned entries = GdiApi("GetPaletteEntries", count_query);
        const unsigned scratch = Allocate(entries * 4 + 4);
        if (!scratch)
            return 0;
        const unsigned read[] = {object, 0, entries, scratch};
        GdiApi("GetPaletteEntries", read);
        auto *payload = new unsigned char[8 + entries * 4];
        Put32(payload, index);
        Put16(payload + 4, 0x300);
        Put16(payload + 6, entries);
        Read(scratch, payload + 8, entries * 4);
        Free(scratch);
        const bool ok = EnhancedWrite(e, EmrCreatePalette, payload, 8 + entries * 4);
        delete[] payload;
        if (!ok)
            return 0;
    }
    else
    {
        // A pen, a brush or a font, as EnhancedSelect writes them.
        const unsigned none = 0;
        const unsigned saved = e.object_handles[index];
        (void)none;
        const unsigned scratch = Allocate(64);
        if (!scratch)
            return 0;
        unsigned char raw[64] = {};
        const unsigned request[] = {object, 64, scratch};
        const unsigned copied = GdiApi("GetObjectA", request);
        const bool read = copied && Read(scratch, raw, copied <= 64 ? copied : 64);
        Free(scratch);
        if (!read)
            return 0;
        unsigned char payload[324] = {};
        Put32(payload, index);
        unsigned record = Win98MetafileEmf::CreatePen, bytes = 20;
        if (type == 6)
        {
            record = Win98MetafileEmf::ExtCreateFontIndirectW;
            bytes = sizeof payload;
            memcpy(payload + 4, raw, 28);
            for (unsigned i = 0; i < 31 && raw[28 + i]; ++i)
                Put16(payload + 32 + i * 2, AnsiWide(raw[28 + i]));
        }
        else
        {
            if (type == 2)
            {
                record = Win98MetafileEmf::CreateBrushIndirect;
                bytes = 16;
            }
            memcpy(payload + 4, raw, bytes - 4);
        }
        (void)saved;
        if (!EnhancedWrite(e, record, payload, bytes))
            return 0;
    }
    e.object_handles[index] = object;
    if (index + 1 > e.objects)
        e.objects = index + 1;
    return index;
}

// The points of a call, bounded, as POINTS when every one fits 16 bits and
// as POINTL otherwise; `prefix` DWORDs (counts) go before them. Answers the
// record written, or 0.
unsigned Application::EnhancedPoints(MetafileSlot &e, unsigned type16, unsigned type32, const int *points,
                                     unsigned count, const unsigned *prefix, unsigned prefix_count,
                                     const int *extra_point)
{
    bool small = true;
    int left = 0, top = 0, right = 0, bottom = 0;
    bool first = true;
    auto grow = [&](int x, int y) {
        if (first)
        {
            left = right = x;
            top = bottom = y;
            first = false;
        }
        if (x < left) left = x;
        if (x > right) right = x;
        if (y < top) top = y;
        if (y > bottom) bottom = y;
    };
    if (extra_point)
        grow(extra_point[0], extra_point[1]);
    for (unsigned i = 0; i < count; ++i)
    {
        small &= Fits16(points[i * 2]) && Fits16(points[i * 2 + 1]);
        grow(points[i * 2], points[i * 2 + 1]);
    }
    const unsigned head = 16 + (prefix_count ? 4 + 4 * prefix_count : 4);
    const unsigned bytes = head + count * (small ? 4 : 8);
    auto *payload = new unsigned char[bytes];
    memset(payload, 0, bytes);
    Put32(payload, unsigned(left));
    Put32(payload + 4, unsigned(top));
    Put32(payload + 8, unsigned(right));
    Put32(payload + 12, unsigned(bottom));
    if (prefix_count)
    {
        Put32(payload + 16, prefix_count);
        Put32(payload + 20, count);
        for (unsigned i = 0; i < prefix_count; ++i)
            Put32(payload + 24 + i * 4, prefix[i]);
    }
    else
        Put32(payload + 16, count);
    for (unsigned i = 0; i < count; ++i)
    {
        if (small)
        {
            Put16(payload + head + i * 4, unsigned(points[i * 2]) & 0xffff);
            Put16(payload + head + i * 4 + 2, unsigned(points[i * 2 + 1]) & 0xffff);
        }
        else
        {
            Put32(payload + head + i * 8, unsigned(points[i * 2]));
            Put32(payload + head + i * 8 + 4, unsigned(points[i * 2 + 1]));
        }
    }
    if (!first)
        EnhancedBounds(e, left, top, right, bottom);
    const unsigned result = EnhancedWrite(e, small ? type16 : type32, payload, bytes);
    delete[] payload;
    return result;
}

// A DIB of a recording: BITMAPINFO and bits as the record carries them after
// its fixed part. Answers the bytes of the BITMAPINFO and of the bits.
bool Application::EnhancedDibSizes(unsigned info, unsigned usage, unsigned scans, unsigned &info_bytes,
                                   unsigned &bits_bytes)
{
    const unsigned header = Read32(info);
    if (header < 12 || header > 0x100)
        return false;
    unsigned bit_count = 0, compression = 0, image = 0, used = 0;
    int width = 0, height = 0;
    if (header == 12)
    {
        unsigned short w[4] = {};
        Read(info + 4, w, sizeof w);
        width = short(w[0]);
        height = short(w[1]);
        bit_count = w[3];
    }
    else
    {
        width = int(Read32(info + 4));
        height = int(Read32(info + 8));
        bit_count = Read32(info + 12) >> 16;
        compression = Read32(info + 16);
        image = Read32(info + 20);
        used = Read32(info + 32);
    }
    unsigned colors = used ? used : bit_count <= 8 ? 1u << bit_count : 0;
    unsigned table = colors * (usage == 1 ? 2 : header == 12 ? 3 : 4);
    if (compression == 3 && header == 40)
        table = 12;
    info_bytes = header + table;
    const unsigned stride = ((unsigned(width < 0 ? -width : width) * bit_count + 31) / 32) * 4;
    const unsigned rows = scans ? scans : unsigned(height < 0 ? -height : height);
    bits_bytes = compression == 1 || compression == 2 ? image : stride * rows;
    return bits_bytes && bits_bytes < (4u << 20);
}

// The calls of a page a banding printer records that the first half of
// EnhancedRecord has no record for. Answers false when the call is not one of
// them.
bool Application::EnhancedRecordMore(MetafileSlot &e, ApiName name, const unsigned *a, unsigned &result)
{
    result = 0;
    const unsigned dc = a[0];
    auto native = [&](ApiName call, const unsigned *args) {
        e.recording = false;
        const unsigned answer = GdiApi(call, args);
        e.recording = true;
        return answer;
    };
    switch (name.id)
    {
    case API_ID("PolyBezier"):
    case API_ID("PolyBezierTo"):
    case API_ID("PolylineTo"):
    {
        const unsigned count = a[2] & 0xffff;
        const bool to = !API_IS(name, "PolyBezier");
        const bool bezier = !API_IS(name, "PolylineTo");
        const unsigned rest = bezier && !to ? (count ? count - 1 : 0) : count;
        if (!count || (count & 0xc000) || (bezier && (!rest || rest % 3)))
        {
            last_error = 87;
            return true;
        }
        int *points = static_cast<int *>(malloc(count * 8));
        if (!points || !Read(a[1], points, count * 8))
        {
            free(points);
            return true;
        }
        Gdi::POINT cp = {};
        Gdi::CurrentPosition(dc, cp);
        const int start[2] = {cp.x, cp.y};
        const unsigned type16 = API_IS(name, "PolyBezier") ? EmrPolyBezier16
                                : API_IS(name, "PolyBezierTo") ? EmrPolyBezierTo16 : EmrPolylineTo16;
        const unsigned type32 = API_IS(name, "PolyBezier") ? EmrPolyBezier
                                : API_IS(name, "PolyBezierTo") ? EmrPolyBezierTo : EmrPolylineTo;
        result = EnhancedPoints(e, type16, type32, points, count, nullptr, 0, to ? start : nullptr);
        if (result && (to || Gdi::PathRecording(dc)))
        {
            if (Gdi::PathRecording(dc))
                native(name, a);
            else
            {
                const unsigned move[] = {dc, unsigned(points[(count - 1) * 2]), unsigned(points[(count - 1) * 2 + 1]), 0};
                native("MoveToEx", move);
            }
        }
        free(points);
        return true;
    }
    case API_ID("PolyPolyline"):
    case API_ID("PolyPolygon"):
    {
        const unsigned polys = a[3];
        if (!polys || polys > 0x3ffd)
        {
            last_error = 87;
            return true;
        }
        unsigned *counts = static_cast<unsigned *>(malloc(polys * 4));
        if (!counts || !Read(a[2], counts, polys * 4))
        {
            free(counts);
            return true;
        }
        unsigned total = 0;
        for (unsigned i = 0; i < polys; ++i)
            total += counts[i];
        int *points = total && total < 0x100000 ? static_cast<int *>(malloc(total * 8)) : nullptr;
        if (points && Read(a[1], points, total * 8))
        {
            const bool polygon = API_IS(name, "PolyPolygon");
            result = EnhancedPoints(e, polygon ? EmrPolyPolygon16 : EmrPolyPolyline16,
                                    polygon ? EmrPolyPolygon : EmrPolyPolyline, points, total, counts, polys, nullptr);
            if (result && Gdi::PathRecording(dc))
                native(name, a);
        }
        free(points);
        free(counts);
        return true;
    }
    case API_ID("FillRgn"):
    case API_ID("PaintRgn"):
    case API_ID("FrameRgn"):
    case API_ID("InvertRgn"):
    {
        const unsigned query[] = {a[1], 0, 0};
        const unsigned bytes = GdiApi("GetRegionData", query);
        if (!bytes || bytes > (1u << 20))
            return true;
        const bool fill = API_IS(name, "FillRgn"), frame = API_IS(name, "FrameRgn");
        unsigned brush = 0;
        if (fill || frame)
        {
            brush = EnhancedObjectIndex(e, a[2]);
            if (!brush)
                return true;
        }
        const unsigned fixed = 20 + (fill ? 4 : frame ? 12 : 0);
        const unsigned scratch = Allocate(bytes);
        if (!scratch)
            return true;
        auto *payload = new unsigned char[fixed + bytes];
        memset(payload, 0, fixed);
        const unsigned read[] = {a[1], bytes, scratch};
        if (GdiApi("GetRegionData", read) && Read(scratch, payload + fixed, bytes))
        {
            // rclBounds is the region's box.
            memcpy(payload, payload + fixed + 16, 16);
            Put32(payload + 16, bytes);
            if (fill || frame)
                Put32(payload + 20, brush);
            if (frame)
            {
                Put32(payload + 24, a[3]);
                Put32(payload + 28, a[4]);
            }
            EnhancedBounds(e, int(Get32(payload)), int(Get32(payload + 4)), int(Get32(payload + 8)),
                           int(Get32(payload + 12)));
            result = EnhancedWrite(e, fill ? EmrFillRgn : frame ? EmrFrameRgn : API_IS(name, "PaintRgn") ? EmrPaintRgn
                                                                                                   : EmrInvertRgn,
                                   payload, fixed + bytes);
        }
        delete[] payload;
        Free(scratch);
        return true;
    }
    case API_ID("FloodFill"):
    case API_ID("ExtFloodFill"):
    {
        unsigned char payload[16];
        Put32(payload, a[1]);
        Put32(payload + 4, a[2]);
        Put32(payload + 8, a[3]);
        Put32(payload + 12, API_IS(name, "FloodFill") ? 0 : a[4]);
        result = EnhancedWrite(e, EmrExtFloodFill, payload, sizeof payload);
        return true;
    }
    case API_ID("FillPath"):
    case API_ID("StrokePath"):
    case API_ID("StrokeAndFillPath"):
    {
        // The path is the DC's own (BeginPath to EndPath went to it as
        // well); the record carries its bounds, and the DC drops it.
        const unsigned count_query[] = {dc, 0, 0, 0};
        const unsigned count = native("GetPath", count_query);
        if (!count || count == ~0u)
        {
            // An empty closed path: TRUE, and nothing to record (measured on
            // a printer page of Windows 98).
            if (Gdi::PathClosed(dc))
            {
                const unsigned drop[] = {dc};
                native("AbortPath", drop);
                result = 1;
            }
            return true;
        }
        int box[4] = {0, 0, 0, 0};
        const unsigned scratch = count < 0x10000 ? Allocate(count * 9) : 0;
        if (scratch)
        {
            const unsigned read[] = {dc, scratch, scratch + count * 8, count};
            if (native("GetPath", read) == count)
                for (unsigned i = 0; i < count; ++i)
                {
                    const int x = int(Read32(scratch + i * 8)), y = int(Read32(scratch + i * 8 + 4));
                    if (!i || x < box[0]) box[0] = x;
                    if (!i || y < box[1]) box[1] = y;
                    if (!i || x > box[2]) box[2] = x;
                    if (!i || y > box[3]) box[3] = y;
                }
            Free(scratch);
        }
        unsigned char payload[16];
        for (unsigned i = 0; i < 4; ++i)
            Put32(payload + i * 4, unsigned(box[i]));
        EnhancedBounds(e, box[0], box[1], box[2], box[3]);
        result = EnhancedWrite(e, API_IS(name, "FillPath") ? EmrFillPath : API_IS(name, "StrokePath") ? EmrStrokePath
                                                                                                      : EmrStrokeAndFillPath,
                               payload, sizeof payload);
        const unsigned drop[] = {dc};
        native("AbortPath", drop);
        return true;
    }
    case API_ID("StretchDIBits"):
    case API_ID("SetDIBitsToDevice"):
    {
        const bool stretch = API_IS(name, "StretchDIBits");
        unsigned info_bytes = 0, bits_bytes = 0;
        if (!a[10] || !a[9] || !EnhancedDibSizes(a[10], a[11], stretch ? 0 : a[8], info_bytes, bits_bytes))
            return true;
        const unsigned fixed = stretch ? 72 : 68;
        const unsigned info_at = fixed + 8, bits_at = info_at + ((info_bytes + 3) & ~3u);
        const unsigned bytes = bits_at - 8 + ((bits_bytes + 3) & ~3u);
        auto *payload = static_cast<unsigned char *>(calloc(1, bytes));
        if (!payload)
            return true;
        const int x = int(a[1]), y = int(a[2]), w = int(a[3]), h = int(a[4]);
        Put32(payload, unsigned(x));
        Put32(payload + 4, unsigned(y));
        Put32(payload + 8, unsigned(x + w - 1));
        Put32(payload + 12, unsigned(y + h - 1));
        Put32(payload + 16, unsigned(x));
        Put32(payload + 20, unsigned(y));
        Put32(payload + 24, a[5]);
        Put32(payload + 28, a[6]);
        Put32(payload + 32, stretch ? a[7] : a[3]);
        Put32(payload + 36, stretch ? a[8] : a[4]);
        Put32(payload + 40, info_at);
        Put32(payload + 44, info_bytes);
        Put32(payload + 48, bits_at);
        Put32(payload + 52, bits_bytes);
        Put32(payload + 56, a[11]);
        if (stretch)
        {
            Put32(payload + 60, a[12]);
            Put32(payload + 64, unsigned(w));
            Put32(payload + 68, unsigned(h));
        }
        else
        {
            Put32(payload + 60, a[7]);
            Put32(payload + 64, a[8]);
        }
        const bool ok = Read(a[10], payload + info_at - 8, info_bytes) && Read(a[9], payload + bits_at - 8, bits_bytes);
        if (ok)
        {
            EnhancedBounds(e, x, y, x + w - 1, y + h - 1);
            result = EnhancedWrite(e, stretch ? EmrStretchDIBits : EmrSetDIBitsToDevice, payload, bytes)
                         ? (stretch ? unsigned(int(a[8]) < 0 ? -int(a[8]) : int(a[8])) : a[8])
                         : 0;
        }
        free(payload);
        return true;
    }
    case API_ID("BitBlt"):
    case API_ID("StretchBlt"):
    {
        // A blit with a source carries the source rectangle as a DIB of 24
        // bits; EMR_STRETCHBLT adds the source extents.
        const bool stretch = API_IS(name, "StretchBlt");
        const unsigned rop = stretch ? a[10] : a[8], source = a[5];
        if (!source)
            return false;
        const unsigned bitmap = unsigned(Gdi::GetCurrentObject(source, 7));
        int width = 0, height = 0;
        if (!bitmap || !Gdi::BitmapDimensions(bitmap, width, height))
            return true;
        const unsigned stride = ((unsigned(width) * 24 + 31) / 32) * 4, bits_bytes = stride * unsigned(height);
        const unsigned fixed = stretch ? 100 : 92, info_at = fixed + 8, bits_at = info_at + 40;
        const unsigned bytes = bits_at - 8 + bits_bytes;
        if (bits_bytes > (8u << 20))
            return true;
        const unsigned scratch = Allocate(40 + bits_bytes);
        auto *payload = scratch ? static_cast<unsigned char *>(calloc(1, bytes)) : nullptr;
        if (!payload)
        {
            if (scratch)
                Free(scratch);
            return true;
        }
        const int header[3] = {40, width, height};
        Store(scratch, header, 12);
        const unsigned planes = 1 | 24 << 16;
        Write32(scratch + 12, planes);
        for (unsigned i = 16; i < 40; i += 4)
            Write32(scratch + i, 0);
        const unsigned get[] = {source, bitmap, 0, unsigned(height), scratch + 40, scratch, 0};
        if (GdiApi("GetDIBits", get) && Read(scratch, payload + info_at - 8, 40) &&
            Read(scratch + 40, payload + bits_at - 8, bits_bytes))
        {
            const int x = int(a[1]), y = int(a[2]), w = int(a[3]), h = int(a[4]);
            Put32(payload, unsigned(x));
            Put32(payload + 4, unsigned(y));
            Put32(payload + 8, unsigned(x + w - 1));
            Put32(payload + 12, unsigned(y + h - 1));
            Put32(payload + 16, unsigned(x));
            Put32(payload + 20, unsigned(y));
            Put32(payload + 24, unsigned(w));
            Put32(payload + 28, unsigned(h));
            Put32(payload + 32, rop);
            Put32(payload + 36, a[6]);
            Put32(payload + 40, a[7]);
            Put32(payload + 44, 0x3f800000); // xformSrc: identity
            Put32(payload + 56, 0x3f800000);
            Put32(payload + 68, Gdi::GetBkColor(source));
            Put32(payload + 72, 0);
            Put32(payload + 76, info_at);
            Put32(payload + 80, 40);
            Put32(payload + 84, bits_at);
            Put32(payload + 88, bits_bytes);
            if (stretch)
            {
                Put32(payload + 92, a[8]);
                Put32(payload + 96, a[9]);
            }
            EnhancedBounds(e, x, y, x + w - 1, y + h - 1);
            result = EnhancedWrite(e, stretch ? EmrStretchBlt : EmrBitBlt, payload, bytes);
        }
        free(payload);
        Free(scratch);
        return true;
    }
    case API_ID("SelectPalette"):
    {
        const unsigned index = EnhancedObjectIndex(e, a[1]);
        if (!index)
            return true;
        unsigned char payload[4];
        Put32(payload, index);
        if (EnhancedWrite(e, EmrSelectPalette, payload, 4))
            result = native(name, a);
        return true;
    }
    case API_ID("RealizePalette"):
        if (EnhancedWrite(e, EmrRealizePalette, nullptr, 0))
            result = native(name, a);
        return true;
    case API_ID("DrawEscape"):
        // Windows 98 records no escape into an enhanced metafile.
        return true;
    default:
        return false;
    }
}

// The records of EnhancedRecordMore played into `dc`.
bool Application::EnhancedPlayMore(unsigned dc, unsigned handles, unsigned count, unsigned type,
                                   const unsigned char *payload, unsigned bytes, unsigned &result)
{
    result = 0;
    auto handle = [&](unsigned index) {
        unsigned value = 0;
        if (index < count)
            Read(handles + index * 4, &value, 4);
        return value;
    };
    switch (type)
    {
    case EmrPolyBezier:
    case EmrPolygon:
    case EmrPolyline:
    case EmrPolyBezierTo:
    case EmrPolylineTo:
    case EmrPolyBezier16:
    case EmrPolyBezierTo16:
    case EmrPolylineTo16:
    case EmrPolyPolyline:
    case EmrPolyPolygon:
    case EmrPolyPolyline16:
    case EmrPolyPolygon16:
    {
        const bool poly = type == EmrPolyPolyline || type == EmrPolyPolygon || type == EmrPolyPolyline16 ||
                          type == EmrPolyPolygon16;
        const bool small = type >= EmrPolyBezier16;
        if (bytes < 20 + (poly ? 4u : 0u))
            return true;
        const unsigned polys = poly ? Get32(payload + 16) : 0, points = poly ? Get32(payload + 20) : Get32(payload + 16);
        const unsigned head = poly ? 24 + polys * 4 : 20;
        if (points > 0x100000 || polys > 0x10000 || head + points * (small ? 4 : 8) > bytes)
            return true;
        const unsigned scratch = Allocate(points * 8 + polys * 4 + 8);
        if (!scratch)
            return true;
        for (unsigned i = 0; i < points; ++i)
        {
            const int x = small ? Signed16(Get16(payload + head + i * 4)) : int(Get32(payload + head + i * 8));
            const int y = small ? Signed16(Get16(payload + head + i * 4 + 2)) : int(Get32(payload + head + i * 8 + 4));
            Write32(scratch + i * 8, unsigned(x));
            Write32(scratch + i * 8 + 4, unsigned(y));
        }
        if (poly)
        {
            Store(scratch + points * 8, payload + 24, polys * 4);
            const unsigned args[] = {dc, scratch, scratch + points * 8, polys};
            result = GdiApi(type == EmrPolyPolygon || type == EmrPolyPolygon16 ? ApiName("PolyPolygon")
                                                                                : ApiName("PolyPolyline"),
                            args);
        }
        else
        {
            const char *api = type == EmrPolyBezier || type == EmrPolyBezier16       ? "PolyBezier"
                              : type == EmrPolyBezierTo || type == EmrPolyBezierTo16 ? "PolyBezierTo"
                              : type == EmrPolylineTo || type == EmrPolylineTo16     ? "PolylineTo"
                              : type == EmrPolygon                                   ? "Polygon"
                                                                                     : "Polyline";
            const unsigned args[] = {dc, scratch, points};
            result = GdiApi(ApiName(api), args);
        }
        Free(scratch);
        result = 1;
        return true;
    }
    case EmrFillRgn:
    case EmrFrameRgn:
    case EmrInvertRgn:
    case EmrPaintRgn:
    {
        const unsigned fixed = 20 + (type == EmrFillRgn ? 4 : type == EmrFrameRgn ? 12 : 0);
        if (bytes < fixed)
            return true;
        const unsigned length = Get32(payload + 16);
        if (length > bytes - fixed)
            return true;
        const unsigned scratch = Allocate(length);
        if (!scratch)
            return true;
        Store(scratch, payload + fixed, length);
        const unsigned create[] = {0, length, scratch};
        const unsigned region = GdiApi("ExtCreateRegion", create);
        Free(scratch);
        if (!region)
            return true;
        if (type == EmrFillRgn)
        {
            const unsigned args[] = {dc, region, handle(Get32(payload + 20))};
            GdiApi("FillRgn", args);
        }
        else if (type == EmrFrameRgn)
        {
            const unsigned args[] = {dc, region, handle(Get32(payload + 20)), Get32(payload + 24), Get32(payload + 28)};
            GdiApi("FrameRgn", args);
        }
        else
        {
            const unsigned args[] = {dc, region};
            GdiApi(type == EmrPaintRgn ? ApiName("PaintRgn") : ApiName("InvertRgn"), args);
        }
        const unsigned dead[] = {region};
        GdiApi("DeleteObject", dead);
        result = 1;
        return true;
    }
    case EmrExtFloodFill:
    {
        if (bytes < 16)
            return true;
        const unsigned args[] = {dc, Get32(payload), Get32(payload + 4), Get32(payload + 8), Get32(payload + 12)};
        GdiApi("ExtFloodFill", args);
        result = 1;
        return true;
    }
    case EmrFillPath:
    case EmrStrokePath:
    case EmrStrokeAndFillPath:
    {
        const unsigned args[] = {dc};
        GdiApi(type == EmrFillPath ? ApiName("FillPath") : type == EmrStrokePath ? ApiName("StrokePath")
                                                                                 : ApiName("StrokeAndFillPath"),
               args);
        result = 1;
        return true;
    }
    case EmrStretchDIBits:
    case EmrSetDIBitsToDevice:
    case EmrBitBlt:
    case EmrStretchBlt:
    {
        const bool blit = type == EmrBitBlt || type == EmrStretchBlt;
        const unsigned fixed = type == EmrStretchDIBits ? 72 : type == EmrSetDIBitsToDevice ? 68
                                 : type == EmrBitBlt                                        ? 92
                                                                                            : 100;
        if (bytes < fixed)
            return true;
        const unsigned info_at = Get32(payload + (blit ? 76 : 40)), info_bytes = Get32(payload + (blit ? 80 : 44));
        const unsigned bits_at = Get32(payload + (blit ? 84 : 48)), bits_bytes = Get32(payload + (blit ? 88 : 52));
        if (blit && !info_bytes)
            return true; // a blit without a source is EMR_BITBLT of PatBlt, played before
        if (info_at < 8 || bits_at < 8 || info_at - 8 + info_bytes > bytes || bits_at - 8 + bits_bytes > bytes)
            return true;
        const unsigned scratch = Allocate(info_bytes + bits_bytes);
        if (!scratch)
            return true;
        Store(scratch, payload + info_at - 8, info_bytes);
        Store(scratch + info_bytes, payload + bits_at - 8, bits_bytes);
        if (type == EmrStretchDIBits)
        {
            const unsigned args[] = {dc, Get32(payload + 16), Get32(payload + 20), Get32(payload + 64), Get32(payload + 68),
                                     Get32(payload + 24), Get32(payload + 28), Get32(payload + 32), Get32(payload + 36),
                                     scratch + info_bytes, scratch, Get32(payload + 56), Get32(payload + 60)};
            GdiApi("StretchDIBits", args);
        }
        else if (type == EmrSetDIBitsToDevice)
        {
            const unsigned args[] = {dc, Get32(payload + 16), Get32(payload + 20), Get32(payload + 32), Get32(payload + 36),
                                     Get32(payload + 24), Get32(payload + 28), Get32(payload + 60), Get32(payload + 64),
                                     scratch + info_bytes, scratch, Get32(payload + 56)};
            GdiApi("SetDIBitsToDevice", args);
        }
        else
        {
            // The source DIB to the destination with the blit's raster
            // operation; a DIB counts its rows from the bottom.
            const int height = int(Get32(payload + info_at - 8 + 8));
            const int sx = int(Get32(payload + 36)), sy = int(Get32(payload + 40));
            const int sw = type == EmrStretchBlt ? int(Get32(payload + 92)) : int(Get32(payload + 24));
            const int sh = type == EmrStretchBlt ? int(Get32(payload + 96)) : int(Get32(payload + 28));
            const unsigned args[] = {dc, Get32(payload + 16), Get32(payload + 20), Get32(payload + 24), Get32(payload + 28),
                                     unsigned(sx), unsigned(height - sy - sh), unsigned(sw), unsigned(sh),
                                     scratch + info_bytes, scratch, Get32(payload + 72), Get32(payload + 32)};
            GdiApi("StretchDIBits", args);
        }
        Free(scratch);
        result = 1;
        return true;
    }
    case 93: // EMR_CREATEMONOBRUSH
    case 94: // EMR_CREATEDIBPATTERNBRUSHPT
    {
        if (bytes < 24)
            return true;
        const unsigned index = Get32(payload), usage = Get32(payload + 4);
        const unsigned info_at = Get32(payload + 8), info_bytes = Get32(payload + 12);
        const unsigned bits_at = Get32(payload + 16), bits_bytes = Get32(payload + 20);
        if (index >= count || info_at < 8 || bits_at < 8 || info_at - 8 + info_bytes > bytes ||
            bits_at - 8 + bits_bytes > bytes)
            return true;
        const unsigned scratch = Allocate(info_bytes + bits_bytes);
        if (!scratch)
            return true;
        Store(scratch, payload + info_at - 8, info_bytes);
        Store(scratch + info_bytes, payload + bits_at - 8, bits_bytes);
        const unsigned args[] = {scratch, usage};
        const unsigned brush = GdiApi("CreateDIBPatternBrushPt", args);
        Free(scratch);
        if (brush)
            Store(handles + index * 4, &brush, 4);
        result = 1;
        return true;
    }
    case EmrCreatePalette:
    {
        if (bytes < 8)
            return true;
        const unsigned index = Get32(payload), entries = Get16(payload + 6);
        if (index >= count || 8 + entries * 4 > bytes)
            return true;
        const unsigned scratch = Allocate(4 + entries * 4);
        if (!scratch)
            return true;
        Store(scratch, payload + 4, 4 + entries * 4);
        const unsigned args[] = {scratch};
        const unsigned palette = GdiApi("CreatePalette", args);
        Free(scratch);
        if (palette)
            Store(handles + index * 4, &palette, 4);
        result = 1;
        return true;
    }
    case EmrSelectPalette:
    {
        if (bytes < 4)
            return true;
        const unsigned index = Get32(payload);
        unsigned palette = index & Win98MetafileEmf::StockObject ? 0 : handle(index);
        if (!palette)
        {
            const unsigned stock[] = {15};
            palette = GdiApi("GetStockObject", stock);
        }
        const unsigned args[] = {dc, palette, 1};
        GdiApi("SelectPalette", args);
        result = 1;
        return true;
    }
    case EmrRealizePalette:
    {
        const unsigned args[] = {dc};
        GdiApi("RealizePalette", args);
        result = 1;
        return true;
    }
    default:
        return false;
    }
}
} // namespace X86
