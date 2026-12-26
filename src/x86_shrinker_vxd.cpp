// SPDX-License-Identifier: GPL-2.0-or-later
// The VxD of Shrinker 3.3 (SHRINK33), a packer of programs and DLLs of the
// late 90s.
// On Windows 95 and 98 the start code of a packed file opens
// \\.\SHRINK33.LDR; when that is not loaded it writes the VxD out of itself
// into a temporary file of the Windows folder, opens that, and deletes the
// file. Without the device it shows "Pager initialisation error 2" and the
// program does without the DLL.
//
// DeviceIoControl, as the VxD answers it:
//   1  the version (31Eh), then the images and the processes it serves, as
//      far as the output has room;
//   2  registers an image: 10h bytes in (the path of the file, flags, the
//      header block of the original program, the load address), 4 bytes out,
//      a value that names the image;
//   3  ends that (4 bytes in).
//
// The original sections are missing in the packed file: .shrinkN sections
// without data hold their place. The VxD makes them pages of a pager of its
// own, which reads and unpacks a page at its first touch, or all of them at
// once when the file lies on a removable drive. Here code 2 always takes the
// second way: the pages have the same content, and no fault is needed.
//
// The header block is the file header and the optional header of the original
// program (F4h bytes), then the packer's own fields. The original sections
// are cut into clusters; each is one raw Deflate stream in the file, or the
// bytes themselves when they did not get smaller. The PointerToRawData of a
// section, less 100h, counts in clusters.
#include "x86_app.h"
#include "shrinker_inflate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
namespace X86
{
namespace
{
constexpr unsigned ShrinkerVersion = 0x31e, ShrinkerHeader = 0x134, ShrinkerSections = 96;
constexpr unsigned ShrinkerImageLimit = 0x4000000;
unsigned Get32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
void Put32(unsigned char *p, unsigned v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (unsigned char)(v >> i * 8);
}
struct Memory
{
    unsigned char *data;
    explicit Memory(unsigned size) : data(static_cast<unsigned char *>(calloc(size ? size : 1, 1))) {}
    ~Memory() { free(data); }
    Memory(const Memory &) = delete;
    Memory &operator=(const Memory &) = delete;
};
}

// The name after \\.\ is that of a temporary file, so the file says whether
// it is this VxD: a linear executable whose module name is SHRINK33.
bool Application::ShrinkerVxdOpen(const char *name)
{
    if (strlen(name) > 12 || strpbrk(name, "\\/:")) return false;
    char path[40];
    snprintf(path, sizeof path, "C:\\WINDOWS\\%s", name);
    unsigned handle = 0, status = 0, got = 0;
    if (files.Open(path, 1, 3, 3, 0, handle, status)) return false;
    unsigned char head[0x400] = {};
    const bool read = !files.Read(handle, head, sizeof head, got) && got == sizeof head;
    files.Close(handle);
    if (!read || head[0] != 'M' || head[1] != 'Z') return false;
    const unsigned le = Get32(head + 0x3c);
    if (le > sizeof head - 0xc4 || head[le] != 'L' || head[le + 1] != 'E') return false;
    const unsigned names = Get32(head + le + 0x58);
    return names <= sizeof head - le - 9 && !memcmp(head + le + names, "\10SHRINK33", 9);
}

// The answer is 0 or the error of DeviceIoControl. Nothing is written into
// the image before all of it is unpacked.
unsigned Application::ShrinkerUnpack(const char *path, unsigned block, unsigned base)
{
    constexpr unsigned Malformed = 0x78, NoMemory = 8;
    unsigned char header[ShrinkerHeader];
    if (!virtual_memory.Access(block, sizeof header, false) || !Read(block, header, sizeof header)) return 87;
    const auto field = [&](unsigned at) { return Get32(header + at); };
    const unsigned count = header[2] | header[3] << 8, size = field(0x4c), cluster = field(0x104);
    const unsigned table = field(0x114), offsets = field(0x118), data = field(0x12c);
    if (!count || count > ShrinkerSections || size < 0x1000 || size > ShrinkerImageLimit || (size & 0xfff) ||
        (base & 0xfff) || base > ~0u - size || cluster < 0x1000 || cluster > 0x100000 || (cluster & (cluster - 1)))
        return Malformed;
    unsigned char sections[ShrinkerSections * 40];
    if (!virtual_memory.Access(table, count * 40, false) || !Read(table, sections, count * 40)) return 87;

    // The packed image has to be there: one allocation, all of it committed.
    for (unsigned at = base; at < base + size;)
    {
        VirtualMemory::Info info{};
        if (!virtual_memory.Query(at, info) || info.allocation != base || info.state != 0x1000 || !info.size)
            return Malformed;
        const unsigned next = info.base + info.size;
        if (next <= at) return Malformed;
        at = next;
    }

    Memory image(size), packed(cluster);
    auto *inflater = static_cast<Shrinker::Inflater *>(malloc(sizeof(Shrinker::Inflater)));
    struct Free { void *p; ~Free() { free(p); } } release{inflater};
    if (!image.data || !packed.data || !inflater) return NoMemory;

    unsigned handle = 0, status = 0;
    if (const unsigned error = files.Open(path, 1, 1, 3, 0, handle, status)) return error;
    struct Closer { Application &app; unsigned handle; ~Closer() { app.files.Close(handle); } } closer{*this, handle};
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned char *s = sections + i * 40;
        const unsigned room = Get32(s + 8), at = Get32(s + 12), raw = Get32(s + 20);
        unsigned bytes = Get32(s + 16);
        if (!raw || !bytes || !room) continue;
        if (at > size || room > size - at || raw < 0x100 || ((raw - 0x100) & (cluster - 1))) return Malformed;
        const unsigned pages = (room + 0xfff) & ~0xfffu;
        if (bytes > pages) bytes = pages;
        if (bytes > size - at) return Malformed;
        for (unsigned done = 0; done < bytes; done += cluster)
        {
            const unsigned want = bytes - done < cluster ? bytes - done : cluster;
            const unsigned entry = offsets + (raw - 0x100 + done) / cluster * 4;
            if (!virtual_memory.Access(entry, 8, false)) return 87;
            const unsigned from = Read32(entry), to = Read32(entry + 4);
            if (to <= from || to - from > want) return Malformed;
            unsigned position = 0, got = 0;
            if (files.Seek(handle, (long long)data + from, 0, position) ||
                files.Read(handle, packed.data, to - from, got) || got != to - from)
                return 30; // ERROR_READ_FAULT
            if (to - from == want) memcpy(image.data + at + done, packed.data, want);
            else if (!inflater->Run(packed.data, to - from, image.data + at + done, want)) return Malformed;
        }
    }

    // The relocations of the original program, which are packed as well.
    if (const unsigned delta = base - field(0x30))
    {
        const unsigned start = field(0x9c), length = field(0xa0);
        if (start > size || length > size - start) return Malformed;
        for (unsigned at = start; at + 8 <= start + length;)
        {
            const unsigned page = Get32(image.data + at), bytes = Get32(image.data + at + 4);
            if (!page) break;
            if (bytes < 8 || bytes > start + length - at) return Malformed;
            for (unsigned entry = at + 8; entry + 2 <= at + bytes; entry += 2)
            {
                const unsigned value = image.data[entry] | image.data[entry + 1] << 8;
                if (value >> 12 != 3) continue; // IMAGE_REL_BASED_HIGHLOW
                const unsigned place = page + (value & 0xfff);
                if (place < page || place > size - 4) return Malformed;
                Put32(image.data + place, Get32(image.data + place) + delta);
            }
            at += bytes;
        }
    }

    // Small sections the packer left in the file, such as the one with the
    // exports, are in place already and keep their pages.
    unsigned char keep[ShrinkerImageLimit >> 15] = {};
    const unsigned pe = Read32(base + 0x3c);
    if (pe > 0x800 || Read32(base + pe) != 0x4550) return Malformed;
    const unsigned file = Read32(base + pe + 4), outer = file >> 16;
    const unsigned first = pe + 24 + (Read32(base + pe + 20) & 0xffff);
    for (unsigned i = 0; i < outer && first + i * 40 + 40 <= 0x1000; ++i)
    {
        unsigned char s[40];
        if (!Read(base + first + i * 40, s, sizeof s)) return 87;
        const unsigned room = Get32(s + 8), at = Get32(s + 12);
        if (!memcmp(s, ".shrin", 6) || room >= 0x4000) continue;
        for (unsigned page = at >> 12; page < size >> 12 && page < (at + room + 0xfff) >> 12; ++page)
            keep[page >> 3] |= (unsigned char)(1 << (page & 7));
    }

    // The first page becomes the header of the original program.
    if (0x178 + count * 40 > 0x1000) return Malformed;
    memset(image.data, 0, 0x1000);
    image.data[0] = 'M'; image.data[1] = 'Z';
    Put32(image.data + 0x3c, 0x80);
    Put32(image.data + 0x80, 0x4550);
    memcpy(image.data + 0x84, header, 0xf4);
    memcpy(image.data + 0x178, sections, count * 40);

    // The VxD writes below the page rights of the program, as the loader does.
    for (unsigned page = 0; page < size >> 12; ++page)
        if (!(keep[page >> 3] & 1 << (page & 7)) &&
            cpu->Write(base + (page << 12), image.data + (page << 12), 0x1000) != CpuError::Ok)
            return 87;
    return cpu->InvalidateCode(base, size) == CpuError::Ok ? 0 : 87;
}

unsigned Application::ShrinkerVxdControl(const unsigned *a)
{
    // a: handle, code, in, in bytes, out, out bytes, returned, overlapped
    const unsigned in = a[2], in_bytes = a[3], out = a[4], out_bytes = a[5];
    const auto answer = [&](unsigned at, unsigned value)
    {
        if (!out || out_bytes < at + 4 || !virtual_memory.Access(out + at, 4, true)) return;
        Write32(out + at, value);
        if (a[6] && virtual_memory.Access(a[6], 4, true)) Write32(a[6], at + 4);
    };
    switch (a[1])
    {
    case 1:
        answer(0, ShrinkerVersion);
        answer(4, 0);
        answer(8, 1);
        return 0;
    case 2:
    {
        if (in_bytes < 0x10 || !virtual_memory.Access(in, 0x10, false)) return 50;
        // Before the image is touched: an error must not leave it unpacked.
        if (!out || out_bytes < 4 || !virtual_memory.Access(out, 4, true)) return 122;
        const unsigned name = Read32(in), block = Read32(in + 8), base = Read32(in + 12);
        const char *text = virtual_memory.Access(name, 1, false) ? ReadString(name) : nullptr;
        if (!text) return 87;
        char path[261];
        snprintf(path, sizeof path, "%s", text);
        const unsigned error = ShrinkerUnpack(path, block, base);
        if (log)
        {
            char line[340];
            snprintf(line, sizeof line, "SHRINK33 image %s base=%08x error=%u", path, base, error);
            log(line);
        }
        if (!error) answer(0, base);
        return error;
    }
    case 3:
        // The image goes with its DLL; there is no pager to take away.
        return in_bytes < 4 ? 50 : 0;
    default:
        return a[1] == ~0u ? 0 : 50;
    }
}
}
