// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../src/win98_cjk_font.h"
#include <cstddef>
#include <cstdio>
#include <utility>
#include <vector>

// Load embedded 1-bit CJK bitmaps from a Windows 98 SE TrueType/TTC font
// (MINGLIU.TTC for Traditional Chinese CP950, SIMSUN.TTC for Simplified CP936).
// Supports EBLC index format 2 / image format 5 (fixed metrics, tightly packed)
// and index format 3 / image format 1 (variable small metrics, byte-aligned).
namespace HostCjkFont {
using namespace Win98CjkFont;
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
    Span table(const Span &file, size_t sfnt, U tag) const {
        const Span header = file.part(sfnt, 12);
        if (!header.p) return {};
        const U count = header.word(4);
        for (size_t i = 0, at = sfnt + 12; i < count && at + 16 <= file.n; ++i, at += 16)
            if (file.dword(at) == tag) return file.part(file.dword(at + 8), file.dword(at + 12));
        return {};
    }
};

struct FixedStrike {
    U first = 0, last = 0, size = 0, stride = 0;
    Span pixels;
};

struct VarStrike {
    U first = 0, last = 0, size = 0, image_offset = 0;
    int ascender = 0;
    Span offsets; // uint16 array of length (last - first + 2)
};

inline Bytes nls, font;
inline unsigned short glyphIds[65536];
inline std::vector<FixedStrike> fixed_strikes;
inline std::vector<VarStrike> var_strikes;
inline Span ebdt_span;

inline Glyph LookupAt(U id, U wanted) {
    if (!id) return {};
    Glyph best;
    for (const auto &s : fixed_strikes)
        if (id >= s.first && id <= s.last && s.size <= wanted && s.size > best.cell) {
            best = {};
            best.bits = s.pixels.p + size_t(id - s.first) * s.stride;
            best.width = s.size;
            best.height = s.size;
            best.cell = s.size;
            best.advance = s.size;
            best.byte_aligned = false;
        }
    for (const auto &s : var_strikes)
        if (id >= s.first && id <= s.last && s.size <= wanted && s.size > best.cell) {
            const U idx = id - s.first;
            const U a = s.offsets.word(idx * 2), b = s.offsets.word(idx * 2 + 2);
            if (b < a || b - a < 5) continue;
            const Span g = ebdt_span.part(s.image_offset + a, b - a);
            if (!g.p) continue;
            const U h = g.p[0], w = g.p[1];
            const int bx = int(static_cast<signed char>(g.p[2]));
            const int by = int(static_cast<signed char>(g.p[3]));
            const U adv = g.p[4];
            const U row_bytes = (w + 7) / 8;
            if (5 + h * row_bytes > g.n) continue;
            best = {};
            best.bits = g.p + 5;
            best.width = w;
            best.height = h;
            best.cell = s.size;
            best.advance = adv ? adv : s.size;
            best.row_bytes = row_bytes;
            best.bearing_x = bx;
            best.bearing_y = s.ascender - by;
            best.byte_aligned = true;
        }
    return best;
}

inline Glyph Lookup(U code, U height) {
    const U id = glyphIds[code & 65535];
    // MS Sans Serif / standard Win98 UI fonts report a 13px cell height that
    // includes leading; picking 12x12 keeps CJK balanced with Latin glyphs
    // and prevents dialog/desktop labels from overflowing.
    const U wanted = (height == 13 || height == 14) ? 12 : height;
    Glyph g = LookupAt(id, wanted);
    // If requested height is smaller than the smallest embedded strike (e.g. 10px),
    // fall back to the smallest strike available so CJK glyphs never disappear.
    if (!g.bits && id) {
        U min_cell = 64;
        for (const auto &s : fixed_strikes)
            if (id >= s.first && id <= s.last && s.size < min_cell) min_cell = s.size;
        for (const auto &s : var_strikes)
            if (id >= s.first && id <= s.last && s.size < min_cell) min_cell = s.size;
        if (min_cell < 64) g = LookupAt(id, min_cell);
    }
    return g;
}

inline bool Load(Bytes bytes, Bytes ttf) {
    nls = std::move(bytes);
    font = std::move(ttf);
    fixed_strikes.clear();
    var_strikes.clear();
    ebdt_span = {};
    lookup = nullptr;
    page = {nls.data(), U(nls.size())};
    if (!page.Valid() || !page.Multibyte()) return false;
    const Span file{font.data(), font.size()};
    if (file.n < 16) return false;
    size_t sfnt = 0;
    if (file.dword(0) == 0x74746366u) { // 'ttcf' TrueType Collection
        if (file.dword(8) == 0) return false;
        sfnt = file.dword(12);
    }
    Span helper;
    const Span cmap = helper.table(file, sfnt, 0x636d6170u);
    const Span loc = helper.table(file, sfnt, 0x45424c43u);
    const Span data = helper.table(file, sfnt, 0x45424454u);
    if (!cmap.p || !loc.p || !data.p) return false;
    ebdt_span = data;
    Span map;
    for (size_t i = 0, p = 4; i < cmap.word(2) && p + 8 <= cmap.n; ++i, p += 8) {
        const size_t at = cmap.dword(p + 4);
        if (cmap.dword(p) == 0x00030001u && cmap.word(at) == 4) {
            map = cmap.part(at, cmap.word(at + 2));
            break;
        }
    }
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
            if (id || !offset) ids[c] = (unsigned short)((id + delta) & 0xffff);
        }
    }
    for (U code = 256; code < 65536; ++code)
        glyphIds[code] = page.Lead(code >> 8) ? ids[page.Wide(code)] : 0;
    if (loc.dword(4) > 64) return false;
    for (U i = 0; i < loc.dword(4); ++i) {
        const Span record = loc.part(8 + 48 * i, 48);
        if (!record.p || record.dword(8) > 256) continue;
        const U size = record.p[44];
        if (size < 8 || size > 32 || record.p[45] != size || record.p[46] != 1) continue;
        const int ascender = int(static_cast<signed char>(record.p[20]));
        const Span array = loc.part(record.dword(0), loc.n - record.dword(0));
        for (U j = 0; j < record.dword(8); ++j) {
            const U at = j * 8, first = array.word(at), last = array.word(at + 2);
            if (last < first) continue;
            const U sub_off = array.dword(at + 4);
            const Span header = array.part(sub_off, 8);
            if (!header.p) continue;
            const U fmt = header.dword(0), image_offset = header.dword(4);
            if (fmt == 0x00020005u) {
                const Span index = array.part(sub_off, 20);
                if (!index.p) continue;
                const U stride = index.dword(8);
                if (stride != (size * size + 7) / 8) continue;
                const Span pixels = data.part(image_offset, size_t(last - first + 1) * stride);
                if (!pixels.p) continue;
                fixed_strikes.push_back({first, last, size, stride, pixels});
            } else if (fmt == 0x00030001u) {
                const Span offs = array.part(sub_off + 8, size_t(last - first + 2) * 2);
                if (!offs.p) continue;
                var_strikes.push_back({first, last, size, image_offset, ascender, offs});
            }
        }
    }
    if (fixed_strikes.empty() && var_strikes.empty()) return false;
    lookup = Lookup;
    return true;
}

template <class Reader> inline bool LoadFromDrive(Reader &&read, unsigned acp, FILE *log = nullptr) {
    const char *nls_path = nullptr;
    const char *font_path = nullptr;
    if (acp == 950) {
        nls_path = "C:\\WINDOWS\\SYSTEM\\CP_950.NLS";
        font_path = "C:\\WINDOWS\\FONTS\\MINGLIU.TTC";
    } else if (acp == 936) {
        nls_path = "C:\\WINDOWS\\SYSTEM\\CP_936.NLS";
        font_path = "C:\\WINDOWS\\FONTS\\SIMSUN.TTC";
    } else {
        return false;
    }
    Bytes nls_bytes, font_bytes;
    if (!read(nls_path, nls_bytes) || !read(font_path, font_bytes)) return false;
    if (!Load(std::move(nls_bytes), std::move(font_bytes))) return false;
    if (log)
        fprintf(log, "NEO98 HOST CJK bitmap font loaded: %s (CP%u, %zu fixed / %zu variable strikes)\n",
                font_path, acp, fixed_strikes.size(), var_strikes.size());
    return true;
}
} // namespace HostCjkFont
