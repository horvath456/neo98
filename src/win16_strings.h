// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "win16_string_code.h"

// USER's character tables of the system locale 409h, which the 16-bit string
// functions of tools/win16_string_code.asm carry (docs/WIN16-STRINGS.md),
// for the gates of the same ordinals (src/win16_user.cpp). The code begins
// with a directory: "N98S", then the offsets of its entries, of its fault
// ranges and of the tables upper, lower, weights and caseflag.
namespace Win16Strings
{
inline unsigned Word(unsigned at) { return Win16StringCode::Bytes[at] | Win16StringCode::Bytes[at + 1] << 8; }
inline unsigned char Upper(unsigned char c) { return Win16StringCode::Bytes[Word(8) + c]; }
inline unsigned char Lower(unsigned char c) { return Win16StringCode::Bytes[Word(10) + c]; }
inline unsigned Weight(unsigned char c) { return Word(Word(12) + 2 * c); }
inline unsigned char Case(unsigned char c) { return Win16StringCode::Bytes[Word(14) + c]; }
// lstrcmp (exact) and lstrcmpi as USER compares with those tables: 1, -1 or
// 0. `first` and `second` give the byte at an index.
template <class First, class Second> int Compare(First first, Second second, bool exact)
{
    unsigned char decided[2] = {};
    for (unsigned i = 0;; ++i)
    {
        const unsigned char a = first(i), b = second(i);
        if (!a || !b)
        {
            if (a)
                return 1;
            if (b)
                return -1;
            return decided[0] > decided[1] ? 1 : decided[0] < decided[1] ? -1 : 0;
        }
        if (a == b)
            continue;
        const unsigned wa = Weight(a), wb = Weight(b);
        if (wb < wa)
            return 1;
        if (wb > wa)
            return -1;
        const unsigned char ca = Case(a), cb = Case(b);
        if (exact && ca != cb && !(decided[0] | decided[1]))
        {
            decided[0] = ca;
            decided[1] = cb;
        }
    }
}
}
