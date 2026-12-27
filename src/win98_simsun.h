// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "win98_nls.h"

// Optional Simplified Chinese desktop font. The host owns the immutable
// data from CP_936.NLS and the bitmap strikes of the installed SIMSUN.TTF.
namespace Win98SimSun {
using U = unsigned;
struct Glyph {
    const unsigned char *bits = nullptr;
    U size = 0;
};
inline Win98Nls::Table page;
inline Glyph (*lookup)(U code, U height) = nullptr;
// EDIT stores ANSI byte offsets, even though the cursor, wrap and painting
// operate on whole characters. A trail byte may itself be a lead byte.
inline bool Pair(U first, U second)
{
    return page.data && first >= 0x81 && first <= 0xfe &&
           second >= 0x40 && second != 0x7f && second <= 0xfe;
}
inline U Step(const char *text, U remaining)
{
    return remaining >= 2 && Pair((unsigned char)text[0], (unsigned char)text[1]) ? 2 : 1;
}
inline U Prefix(const char *text, U length, U limit)
{
    if (limit >= length) return length;
    if (!page.data || !limit || (unsigned char)text[limit - 1] < 0x81) return limit;
    U i = 0;
    while (i < limit) i += Step(text + i, length - i);
    return i == limit ? limit : limit - 1;
}
inline U Narrow(U ch)
{
    return page.data ? page.Narrow(ch) : ch < 256 ? ch : '?';
}
}
