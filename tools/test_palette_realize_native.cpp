// SPDX-License-Identifier: GPL-2.0-or-later
// A palette whose colors change after it was realized is realized again
// (src/win98_gdi_realize.h): 3D Movie Maker selects an all-black palette,
// fills it with SetPaletteEntries and realizes the same handle once more.
#undef NDEBUG
#include "../src/win98_gdi_realize.h"
#include <cassert>
#include <cstdio>
using namespace Win98GdiRealize;
using Win98GdiPalette::Entry;
using Win98GdiPalette::Palette;

static bool Shown(const System &s, U color)
{
    for (U i = 0; i < s.size; ++i)
        if ((s.flags[i] & 0x10) && s.color[i] == color) return true;
    return false;
}

int main()
{
    constexpr U Count = 4, Handle = 7;
    Entry entries[Count];
    for (auto &e : entries) e.color = 0x04000000; // PC_NOCOLLAPSE, black
    Palette p;
    p.entries = entries;
    p.count = Count;
    // Windows' own table is read at run time; any fixed colors do here.
    for (U i = 0; i < 20; ++i) Win98GdiPalette::DefaultColors[i] = i * 0x0c0c0c;
    System s;
    Reset(s, 256);

    Select(s, Handle, false);
    assert(RealizePalette(s, Handle, p, false).mapped == Count);
    // Nothing changed: the second call has nothing to do.
    assert(!RealizePalette(s, Handle, p, false).changed);

    U colors[Count] = {0x04112233, 0x04445566, 0x04778899, 0x04aabbcc};
    assert(Win98GdiPalette::Set(p, 0, Count, colors) == Count);
    assert(!Shown(s, 0x112233)); // only RealizePalette changes the display
    Select(s, Handle, false);
    assert(RealizePalette(s, Handle, p, false).changed == Count);
    for (U i = 0; i < Count; ++i) {
        assert(Shown(s, colors[i] & 0xffffff));
        assert(s.color[p.entries[i].mapping[1]] == (colors[i] & 0xffffff));
    }
    assert(!RealizePalette(s, Handle, p, false).changed);

    // The fixed colors stay where they are.
    for (U i = 0; i < 20; ++i) assert(s.color[StaticSlot(s, i)] == StaticColors[i]);
    puts("PALETTE REALIZE PASS");
}
