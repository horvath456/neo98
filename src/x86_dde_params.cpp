// SPDX-License-Identifier: GPL-2.0-or-later
// The four USER32 exports that pack and unpack a DDE message lParam:
// PackDDElParam, UnpackDDElParam, FreeDDElParam and ReuseDDElParam. All four
// are flat thunks into USER.EXE's DDE code, which keeps the packed pairs in
// one system wide pool, because a DDE message travels between processes. The
// store below is that pool: one table for the whole native runtime, not one
// per Application.
#include "win16_machine.h"
#include "x86_app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
namespace X86 {
namespace {
// The DDE messages. Only four of them carry a packed pair; WM_DDE_EXECUTE
// carries the data handle itself and the remaining three carry two words.
constexpr unsigned DdeInitiate = 0x3e0, DdeTerminate = 0x3e1, DdeAdvise = 0x3e2;
constexpr unsigned DdeUnadvise = 0x3e3, DdeAck = 0x3e4, DdeData = 0x3e5;
constexpr unsigned DdeRequest = 0x3e6, DdePoke = 0x3e7, DdeExecute = 0x3e8;
bool Packed(unsigned message)
{
    return message == DdeAck || message == DdeAdvise || message == DdeData || message == DdePoke;
}
// The pool. A handle is the tag 'DD' in the high word and the slot index plus
// one in the low word, so a freed slot is never mistaken for a live one and a
// packed lParam never looks like the MAKELONG form of a small window handle.
constexpr unsigned PoolTag = 0x44440000, PoolCapacity = 256;
struct Entry { bool used = false; unsigned low = 0, high = 0; };
Entry pool[PoolCapacity];
unsigned Handle(unsigned index) { return PoolTag | (index + 1); }
Entry *Find(unsigned parameter)
{
    if ((parameter & 0xffff0000u) != PoolTag) return nullptr;
    const unsigned index = (parameter & 65535) - 1;
    if (index >= PoolCapacity || !pool[index].used) return nullptr;
    return &pool[index];
}
unsigned AllocatePair(unsigned low, unsigned high)
{
    for (unsigned i = 0; i < PoolCapacity; ++i)
        if (!pool[i].used)
        {
            pool[i] = {true, low, high};
            return Handle(i);
        }
    return 0;
}
// A posted DDE message on its way into another process or into the other
// packing. A 16-bit window has no packed pairs: MAKELONG(handle or status,
// item), and WM_DDE_EXECUTE names its commands in the high word. Under
// Windows 98 the global blocks behind the handles are visible to both sides;
// here every process has its own, so the bytes travel with the message and
// the receiver gets a block of its own when it takes the message.
constexpr unsigned CarriedDdeMark = 0x44450000;
struct CarriedDde
{
    unsigned token = 0, process = 0, message = 0, item = 0, size = 0;
    unsigned char *bytes = nullptr;
    unsigned picture = 0; // the bytes of a metafile picture (DdePictureBytes) behind the block's
    unsigned handle = 0, lparam = 0;                // the receiver's block and the lParam that names it
    unsigned source_process = 0, source_handle = 0; // the sender's, for the acknowledgement
} carried_dde[64];
unsigned carried_dde_next = 0, carried_dde_serial = 0;
CarriedDde *CarriedDdeOf(unsigned process, unsigned message, unsigned token)
{
    if ((token & 0xffff0000u) == CarriedDdeMark)
        for (auto &slot : carried_dde)
            if (slot.token == token && slot.process == process && slot.message == message)
                return &slot;
    return nullptr;
}
constexpr unsigned DdeRelease = 0x2000; // fRelease of DDEDATA and DDEPOKE
// DDEDATA and DDEPOKE of CF_METAFILEPICT hold the handle of a METAFILEPICT,
// which names the metafile, at 4 instead of the data itself.
constexpr unsigned MetafilePicture = 3, PictureAt = 4;
bool NamesPicture(unsigned message, const unsigned char *bytes, unsigned size)
{
    return (message == DdeData || message == DdePoke) && size >= 8 && (bytes[2] | bytes[3] << 8) == MetafilePicture;
}
} // namespace

bool Application::DdeBlockBytes(unsigned handle, unsigned char *&bytes, unsigned &size)
{
    bytes = nullptr;
    size = 0;
    if (!handle)
        return false;
    if (win16.state && handle < 0x10000)
    {
        auto *block = Win16GlobalBlock(handle);
        if (!block || !block->memory)
            return false;
        size = block->size;
        bytes = static_cast<unsigned char *>(malloc(size ? size : 1));
        if (bytes && Read(block->memory, bytes, size))
            return true;
    }
    else
    {
        size = Api("GlobalSize", &handle);
        const unsigned at = size ? Api("GlobalLock", &handle) : 0;
        if (!at)
            return false;
        bytes = static_cast<unsigned char *>(malloc(size));
        const bool read = bytes && Read(at, bytes, size);
        Api("GlobalUnlock", &handle);
        if (read)
            return true;
    }
    free(bytes);
    bytes = nullptr;
    return false;
}
void Application::DdeBlockFree(unsigned handle)
{
    if (win16.state && handle < 0x10000)
        Win16GlobalFree(handle);
    else
        Api("GlobalFree", &handle);
}
// A METAFILEPICT as bytes: the map mode and the two extents as DWORDs, then
// the metafile itself.
bool Application::DdePictureBytes(unsigned handle, unsigned char *&bytes, unsigned &size)
{
    const bool narrow = win16.state && handle < 0x10000;
    unsigned char *block = nullptr, *bits = nullptr;
    unsigned length = 0, count = 0;
    int picture[4] = {}; // mm, xExt, yExt, hMF
    bytes = nullptr;
    size = 0;
    if (!DdeBlockBytes(handle, block, length))
        return false;
    if (narrow && length >= 8)
        for (unsigned i = 0; i < 4; ++i)
            picture[i] = (short)(block[i * 2] | block[i * 2 + 1] << 8);
    else if (!narrow && length >= sizeof picture)
        memcpy(picture, block, sizeof picture);
    free(block);
    if (narrow)
    {
        // The block is rounded up; mtSize counts the words of the metafile.
        unsigned words = 0;
        if (DdeBlockBytes(picture[3] & 0xffff, bits, count) && count >= 18)
            memcpy(&words, bits + 6, sizeof words);
        if (words >= 9 && words < count / 2)
            count = words * 2;
    }
    else
    {
        const unsigned measure[] = {(unsigned)picture[3], 0, 0};
        count = picture[3] ? Api("GetMetaFileBitsEx", measure) : 0;
        const unsigned at = count ? Allocate(count) : 0;
        const unsigned copy[] = {(unsigned)picture[3], count, at};
        bits = static_cast<unsigned char *>(at && Api("GetMetaFileBitsEx", copy) ? malloc(count) : nullptr);
        if (bits && !Read(at, bits, count))
        {
            free(bits);
            bits = nullptr;
        }
        if (at)
            Free(at);
    }
    bytes = bits ? static_cast<unsigned char *>(malloc(12 + count)) : nullptr;
    if (bytes)
    {
        size = 12 + count;
        memcpy(bytes, picture, 12);
        memcpy(bytes + 12, bits, count);
    }
    free(bits);
    return bytes != nullptr;
}
// The handle of a METAFILEPICT of this process made of those bytes, or 0.
unsigned Application::DdePictureHandle(const unsigned char *bytes, unsigned size, bool to16)
{
    const unsigned count = size - 12;
    int picture[4] = {};
    memcpy(picture, bytes, 12);
    if (to16)
    {
        const unsigned metafile = Win16GlobalAlloc(2, count), handle = metafile ? Win16GlobalAlloc(2, 8) : 0;
        if (!handle)
        {
            if (metafile)
                Win16GlobalFree(metafile);
            return 0;
        }
        picture[3] = metafile;
        Store(Win16GlobalBlock(metafile)->memory, bytes + 12, count);
        for (unsigned i = 0; i < 4; ++i)
            Win16Word(Win16GlobalBlock(handle)->memory + i * 2, picture[i]);
        return handle;
    }
    const unsigned scratch = Allocate(count);
    if (!scratch)
        return 0;
    Store(scratch, bytes + 12, count);
    const unsigned bits[] = {count, scratch}, block[] = {0x2042, sizeof picture};
    const unsigned metafile = Api("SetMetaFileBitsEx", bits), handle = metafile ? Api("GlobalAlloc", block) : 0;
    Free(scratch);
    if (!handle)
    {
        if (metafile)
            Api("DeleteMetaFile", &metafile);
        return 0;
    }
    picture[3] = metafile;
    Store(Api("GlobalLock", &handle), picture, sizeof picture);
    Api("GlobalUnlock", &handle);
    return handle;
}
// Frees a METAFILEPICT of this process with its metafile.
void Application::DdePictureFree(unsigned handle)
{
    unsigned char *block = nullptr;
    unsigned size = 0;
    if (!DdeBlockBytes(handle, block, size))
        return;
    if (win16.state && handle < 0x10000)
    {
        if (size >= 8)
            Win16GlobalFree(block[6] | block[7] << 8);
    }
    else if (size >= 16)
    {
        unsigned metafile = 0;
        memcpy(&metafile, block + 12, sizeof metafile);
        Api("DeleteMetaFile", &metafile);
    }
    free(block);
    DdeBlockFree(handle);
}

// The lParam of a DDE message this process posts to `hwnd`, for the queue.
// `from16` says that 16-bit code packed it.
unsigned Application::CarryDde(unsigned hwnd, unsigned message, unsigned lparam, bool from16)
{
    const unsigned process = User::WindowProcess(hwnd);
    const bool to16 = Win16IsMark(User::Procedure(hwnd));
    // WM_DDE_UNADVISE and WM_DDE_REQUEST carry a format and an atom on both
    // sides, WM_DDE_INITIATE two atoms and WM_DDE_TERMINATE nothing.
    if (!process || (!Packed(message) && message != DdeExecute) || (process == process_id && from16 == to16) ||
        CarriedDdeOf(process, message, lparam))
        return lparam;
    unsigned low = lparam & 0xffff, high = lparam >> 16;
    if (!from16)
    {
        low = 0;
        high = lparam;
        if (message != DdeExecute)
        {
            auto *entry = Find(lparam);
            if (!entry)
                return lparam;
            low = entry->low;
            high = entry->high;
            *entry = {};
        }
    }
    if (message == DdeAck)
    {
        // The answer to WM_DDE_EXECUTE names the command block the receiver
        // got: its sender takes its own one back, and the copy goes.
        for (auto &slot : carried_dde)
            if (slot.token && slot.message == DdeExecute && slot.process == process_id && slot.handle &&
                slot.handle == high && slot.source_process == process)
            {
                high = slot.source_handle;
                DdeBlockFree(slot.handle);
                slot = {};
                break;
            }
        return to16 ? (low & 0xffff) | (high << 16) : AllocatePair(low, high);
    }
    const unsigned handle = message == DdeExecute ? high : low, item = message == DdeExecute ? 0 : high;
    unsigned char *bytes = nullptr;
    unsigned size = 0;
    const bool block = DdeBlockBytes(handle, bytes, size);
    const bool release = block && size >= 2 && (message == DdeData || message == DdePoke) &&
                         ((bytes[0] | bytes[1] << 8) & DdeRelease);
    unsigned picture = 0;
    if (block && NamesPicture(message, bytes, size))
    {
        unsigned named = 0;
        memcpy(&named, bytes + PictureAt, from16 ? 2 : 4);
        unsigned char *data = nullptr;
        if (DdePictureBytes(named, data, picture))
        {
            if (auto *grown = static_cast<unsigned char *>(realloc(bytes, size + picture)))
            {
                bytes = grown;
                memcpy(bytes + size, data, picture);
            }
            else
                picture = 0;
            free(data);
        }
        if (release && picture)
            DdePictureFree(named);
    }
    // The receiver frees what is released to it; that is its own block now.
    if (release)
        DdeBlockFree(handle);
    auto &slot = carried_dde[carried_dde_next++ % (sizeof carried_dde / sizeof *carried_dde)];
    free(slot.bytes);
    slot = {};
    slot.token = CarriedDdeMark | (++carried_dde_serial & 0xffff);
    slot.process = process;
    slot.message = message;
    slot.item = item;
    slot.size = size;
    slot.bytes = bytes;
    slot.picture = picture;
    slot.source_process = process_id;
    slot.source_handle = handle;
    if (log)
    {
        char text[160];
        snprintf(text, sizeof text, "DDE message %x to window %08x carries %u bytes of block %08x, item %04x", message,
                 hwnd, size, handle, item);
        log(text);
    }
    return slot.token;
}
// The lParam a window of this process sees, the same for a message peeked
// before it is taken. Any other value is its own.
unsigned Application::CarriedDdeParameter(unsigned message, unsigned lparam, bool to16)
{
    auto *slot = CarriedDdeOf(process_id, message, lparam);
    if (!slot)
        return lparam;
    if (slot->lparam)
        return slot->lparam;
    if (slot->bytes)
    {
        // A handle of the sender names nothing here.
        if (NamesPicture(message, slot->bytes, slot->size))
        {
            const unsigned named = slot->picture ? DdePictureHandle(slot->bytes + slot->size, slot->picture, to16) : 0;
            memcpy(slot->bytes + PictureAt, &named, sizeof named);
        }
        unsigned at = 0;
        if (to16)
        {
            slot->handle = Win16GlobalAlloc(2, slot->size);
            auto *block = slot->handle ? Win16GlobalBlock(slot->handle) : nullptr;
            at = block ? block->memory : 0;
        }
        else
        {
            const unsigned a[] = {0x2042, slot->size}; // GMEM_MOVEABLE | GMEM_DDESHARE | GMEM_ZEROINIT
            slot->handle = Api("GlobalAlloc", a);
            at = slot->handle ? Api("GlobalLock", &slot->handle) : 0;
        }
        if (at)
            Store(at, slot->bytes, slot->size);
        if (at && !to16)
            Api("GlobalUnlock", &slot->handle);
        free(slot->bytes);
        slot->bytes = nullptr;
    }
    if (to16)
        slot->lparam = message == DdeExecute ? slot->handle << 16 : (slot->handle & 0xffff) | (slot->item << 16);
    else
        slot->lparam = message == DdeExecute ? slot->handle : AllocatePair(slot->handle, slot->item);
    return slot->lparam;
}
// Whether `handle` is the block a carried message brought into this process.
bool Application::CarriedDdeHandle(unsigned handle) const
{
    for (const auto &slot : carried_dde)
        if (slot.token && slot.process == process_id && slot.handle && slot.handle == handle)
            return true;
    return false;
}

unsigned Application::DdeParameterApi(ApiName name, const unsigned *a)
{
    switch (name.id)
    {
    API_CASE("PackDDElParam")
    {
        if (a[0] == DdeExecute) return a[2];
        if (!Packed(a[0]))
        {
            if (a[0] != DdeInitiate && a[0] != DdeTerminate && a[0] != DdeUnadvise &&
                a[0] != DdeRequest)
            {
                // The original pool only knows the DDE messages. A foreign
                // message would silently get the MAKELONG form; say so instead.
                last_error = 87;
                return 0;
            }
            return (a[1] & 65535) | (a[2] << 16);
        }
        const unsigned handle = AllocatePair(a[1], a[2]);
        if (!handle) last_error = 8;
        return handle;
    }
    API_CASE("UnpackDDElParam")
    {
        unsigned low = 0, high = 0;
        bool okay = true;
        if (a[0] == DdeExecute) high = a[1];
        else if (!Packed(a[0])) { low = a[1] & 65535; high = a[1] >> 16; }
        else if (const auto *entry = Find(a[1])) { low = entry->low; high = entry->high; }
        else okay = false;
        if (a[2] && !Store(a[2], &low, 4)) return 0;
        if (a[3] && !Store(a[3], &high, 4)) return 0;
        return okay ? 1u : 0u;
    }
    API_CASE("FreeDDElParam")
    {
        if (!Packed(a[0])) return 1;
        auto *entry = Find(a[1]);
        if (!entry) return 0;
        *entry = {};
        return 1;
    }
    API_CASE("ReuseDDElParam")
    {
        // The pair travels from the incoming message to the outgoing one. When
        // both messages pack, the slot stays where it is; otherwise the old
        // slot goes back into the pool and the new form is built from scratch.
        auto *entry = Find(a[0]);
        if (Packed(a[1]) && Packed(a[2]))
        {
            if (!entry) return 0;
            entry->low = a[3];
            entry->high = a[4];
            return a[0];
        }
        if (Packed(a[1]))
        {
            if (!entry) return 0;
            *entry = {};
        }
        const unsigned arguments[] = {a[2], a[3], a[4]};
        return DdeParameterApi("PackDDElParam", arguments);
    }
    default:
        break;
    }
    Fail(name);
    return 0;
}
} // namespace X86
