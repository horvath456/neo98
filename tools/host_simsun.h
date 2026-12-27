// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../src/win98_simsun.h"
#include <cstddef>
#include <utility>
#include <vector>

// Read the Win98 SE Simplified Chinese SimSun font's embedded 1-bit
// bitmaps. Other font formats continue through the regular GDI driver.
namespace HostSimSun {
using namespace Win98SimSun;
using Bytes = std::vector<unsigned char>;
struct Span {
    const unsigned char *p = nullptr;
    size_t n = 0;
    Span part(size_t at, size_t size) const {
        return p && at <= n && size <= n - at ? Span{p + at, size} : Span{};
    }
    U word(size_t at) const {
        return at < n && n - at >= 2 ? (U(p[at]) << 8) | p[at + 1] : 0;
    }
    U dword(size_t at) const { return (word(at) << 16) | word(at + 2); }
    Span table(U tag) const {
        for (size_t i = 0, at = 12; i < word(4) && at + 16 <= n; ++i, at += 16)
            if (dword(at) == tag) return part(dword(at + 8), dword(at + 12));
        return {};
    }
};
struct Strike {
    U first, last, size, stride;
    Span pixels;
};
inline Bytes nls, font;
inline unsigned short glyphIds[65536];
inline std::vector<Strike> strikes;

inline Glyph Lookup(U code, U height)
{
    const U id = glyphIds[code & 65535];
    Glyph best;
    for (const auto &s : strikes)
        if (id >= s.first && id <= s.last && s.size <= height && s.size > best.size)
            best = {s.pixels.p + (id - s.first) * s.stride, s.size};
    return best;
}

inline bool Load(Bytes bytes, Bytes ttf)
{
    nls = std::move(bytes);
    font = std::move(ttf);
    strikes.clear();
    lookup = nullptr;
    page = {nls.data(), U(nls.size())};
    if (!page.Valid() || !page.Multibyte()) return false;
    const Span file{font.data(), font.size()};
    const Span cmap = file.table(0x636d6170), loc = file.table(0x45424c43), data = file.table(0x45424454);
    Span map;
    for (size_t i = 0, p = 4; i < cmap.word(2) && p + 8 <= cmap.n; ++i, p += 8) {
        const size_t at = cmap.dword(p + 4);
        if (cmap.dword(p) == 0x00030001 && cmap.word(at) == 4)
            map = cmap.part(at, cmap.word(at + 2));
    }
    // Format 4 maps BMP characters to glyph IDs using segments. Translate
    // guest codes once, so painting has no dependency on the guest heap.
    const U count = map.word(6) / 2;
    if (!count || 16 + 8 * count > map.n) return false;
    unsigned short ids[65536]{};
    U previous = 0;
    for (U i = 0; i < count; ++i) {
        const U start = map.word(16 + 2 * (count + i)), end = map.word(14 + 2 * i);
        if (start > end || (i && start <= previous)) return false;
        previous = end;
        const U delta = map.word(16 + 2 * (2 * count + i)), at = 16 + 2 * (3 * count + i);
        const U offset = map.word(at);
        for (U c = start; c <= end; ++c) {
            const U id = offset ? map.word(at + offset + 2 * (c - start)) : c;
            if (id || !offset) ids[c] = (id + delta) & 0xffff;
        }
    }
    for (U code = 256; code < 65536; ++code)
        glyphIds[code] = page.Lead(code >> 8) ? ids[page.Wide(code)] : 0;
    if (loc.dword(4) > 64) return false;
    for (U i = 0; i < loc.dword(4); ++i) {
        const Span record = loc.part(8 + 48 * i, 48);
        if (!record.p || record.dword(8) > 256) return false;
        const U size = record.p[44];
        if (size < 8 || size > 32 || record.p[45] != size || record.p[46] != 1) continue;
        const Span array = loc.part(record.dword(0), record.dword(4));
        for (U j = 0; j < record.dword(8); ++j) {
            const U at = j * 8, first = array.word(at), last = array.word(at + 2);
            const Span index = array.part(array.dword(at + 4), 20);
            // Index format 2, image format 5: fixed metrics, tightly packed bits.
            if (last < first || index.dword(0) != 0x00020005 || index.word(12) != 257 * size) continue;
            const U stride = index.dword(8);
            if (stride != (size * size + 7) / 8) continue;
            const Span pixels = data.part(index.dword(4), (last - first + 1) * stride);
            if (!pixels.p) return false;
            strikes.push_back({first, last, size, stride, pixels});
        }
    }
    if (!Lookup(0xd6d0, 12).bits) return false;
    lookup = Lookup;
    return true;
}
}
