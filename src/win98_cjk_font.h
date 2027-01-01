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
