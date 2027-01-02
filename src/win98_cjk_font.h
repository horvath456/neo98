// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "win98_code_pages.h"
#include "win98_nls.h"

// Shared runtime access to the installed East Asian DBCS bitmap font
// (e.g. MINGLIU.TTC for CP950 or SIMSUN.TTC for CP936). The host loads the
// NLS table and font bytes from drive C: at startup (tools/host_cjk_font.h).
namespace Win98CjkFont {
using U = unsigned;
struct Glyph {
    const unsigned char *bits = nullptr;
    U width = 0, height = 0, cell = 0, advance = 0, row_bytes = 0;
    int bearing_x = 0, bearing_y = 0;
    bool byte_aligned = false;
};
using Lookup = Glyph (*)(U code, U height);
inline Win98Nls::Table page;
inline Lookup lookup = nullptr;

inline bool Pair(unsigned char lead, unsigned char trail) {
    return page.Multibyte() && page.Lead(lead) && trail != 0;
}

// Snap a truncation length down by 1 byte if cutting at count would split a
// DBCS (lead, trail) pair present in text[0..total).
inline U SnapDbcsCut(const char *text, U count, U total) {
    if (!text || !count || count >= total || !page.Multibyte()) return count;
    U i = 0;
    while (i < count) {
        if (Pair(static_cast<unsigned char>(text[i]),
                 static_cast<unsigned char>(text[i + 1]))) {
            if (i + 2 > count) return i;
            i += 2;
        } else {
            ++i;
        }
    }
    return count;
}

// Convert one UTF-16 code unit into the guest ANSI code page, emitting two
// bytes for DBCS characters when a CJK NLS table is active.
inline bool AppendAnsi(char *out, U &written, U capacity, U code) {
    if (page.Multibyte() && code >= 0x80) {
        const U mb = page.Narrow(code);
        if (mb > 255) {
            if (written + 2 >= capacity) return false;
            out[written++] = char(mb >> 8);
            out[written++] = char(mb & 255);
            return true;
        }
        if (mb) {
            if (written + 1 >= capacity) return false;
            out[written++] = char(mb);
            return true;
        }
        if (written + 1 >= capacity) return false;
        out[written++] = '?';
        return true;
    }
    if (written + 1 >= capacity) return false;
    out[written++] = Win98CodePages::AnsiByte(code);
    return true;
}
} // namespace Win98CjkFont
