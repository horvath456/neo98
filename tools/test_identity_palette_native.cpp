// SPDX-License-Identifier: GPL-2.0-or-later
// A picture drawn while the palette is black keeps its indices when its color
// table repeats the palette (src/gdi_dib_api.inc, DeviceTranslation): the
// colors come in with AnimatePalette afterwards. Titanic: Adventure Out of
// Time fades in its screens this way.
#define main EarlierDibNativeTest
#include "test_dib_api_native.cpp"
#undef main
#include "runner_windows_fonts.h"
static unsigned Palette(Memory &m, const char *name, std::initializer_list<unsigned> values)
{
    unsigned a[13]{}, i = 0;
    for (unsigned n : values) a[i++] = n;
    return Gdi::PaletteApi(name, a, m);
}
constexpr unsigned Count = 256, Reserved = 0x05000000; // PC_RESERVED | PC_NOCOLLAPSE
// The color of entry i, as COLORREF: no two are alike and none is black.
static unsigned Shade(unsigned i) { return (i + 1) & 255 ? ((i + 1) & 255) | (255 - i) << 8 | 0x400000 : 0x7f7f7f; }
static unsigned Swap(unsigned v) { return (v & 255) << 16 | (v & 0xff00) | ((v >> 16) & 255); }
int main()
{
    using namespace Gdi;
    static Memory m;
    // The tables and fonts of setup's drive C: (tools/runner_windows_fonts.h).
    if (!RunnerWindowsData::LoadWithFonts()) return 1;
    SetDisplayCaps(640, 480, 8);
    const unsigned screen = CreateCompatibleDC(), memory = CreateCompatibleDC();
    CHECK(screen && memory);
    const unsigned shape[] = {Count, 1, 1, 8, 0}, surface = BitmapApi("CreateBitmap", shape, m);
    CHECK(surface);
    auto *display = Find(surface, BitmapObject);
    if (!display->dib) AttachDisplayColors(surface);
    CHECK(display->bitmap.depth == 8 && display->dib && display->dib->colours_only);
    const unsigned first = SelectObject(screen, surface);
    CHECK(first);
    CHECK(Palette(m, "SetSystemPaletteUse", {screen, 2}));

    // A palette of 256 reserved entries, all black.
    m.W(0x10800, 0x300 | Count << 16);
    for (unsigned i = 0; i < Count; ++i) m.W(0x10804 + i * 4, Reserved);
    const unsigned palette = Palette(m, "CreatePalette", {0x10800});
    CHECK(palette);
    CHECK(Palette(m, "SelectPalette", {screen, palette, 0}));
    CHECK(Palette(m, "RealizePalette", {screen}));

    // The picture: one pixel of every index, its color table black as well.
    m.Header(8, Count, -1);
    for (unsigned i = 0; i < Count; ++i) m.W(0x10028 + i * 4, 0);
    const unsigned picture = m.Call("CreateDIBSection", {0, 0x10000, 0, 0x10480, 0, 0});
    CHECK(picture);
    const unsigned previous = SelectObject(memory, picture);
    CHECK(previous);
    auto *source = Find(picture, BitmapObject);
    for (unsigned i = 0; i < Count; ++i) source->bitmap.bits[i] = (unsigned char)i;
    CHECK(BitBlt(screen, 0, 0, Count, 1, memory, 0, 0, SRCCOPY));

    // The fade: the colors reach the picture that is there already.
    for (unsigned i = 0; i < Count; ++i) m.W(0x11000 + i * 4, Reserved | Shade(i));
    CHECK(Palette(m, "AnimatePalette", {palette, 0, Count, 0x11000}));
    unsigned right = 0;
    for (unsigned i = 0; i < Count; ++i)
        right += system_palette.color[display->bitmap.bits[i]] == Shade(i);
    // SYSPAL_NOSTATIC keeps black and white for the system.
    CHECK(right >= Count - 2);

    // A table in another order is looked up by color.
    for (unsigned i = 0; i < Count; ++i) source->dib->format.Write32(0x100 + source->dib->format.palette + i * 4, Swap(Shade(255 - i)));
    CHECK(BitBlt(screen, 0, 0, Count, 1, memory, 0, 0, SRCCOPY));
    for (unsigned i = 2; i < Count - 2; ++i)
        CHECK(system_palette.color[display->bitmap.bits[i]] == Shade(255 - i));

    CHECK(SelectObject(memory, previous) == picture && SelectObject(screen, first) == surface);
    puts("IDENTITY PALETTE PASS");
    return 0;
}
