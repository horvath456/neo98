// SPDX-License-Identifier: GPL-2.0-or-later
// The TrueType size of the MS-DOS window's text mode: Lucida Console of the
// tree (C:\\WINDOWS\\FONTS\\LUCON.TTF) through Win98's own font driver
// (src/gdi_truetype.cpp), realized with the cell height as lfHeight and the
// cell width as lfWidth, the glyphs of the OEM code page (850 on the Western
// machines, the page of APP850.FON, the raster face beside it) in black and white at their origin on
// the baseline, the way Win98 draws a DOS box without font smoothing.
//
#include "dos_vm_truetype.h"
#include "gdi_truetype.h"
#include "win98_code_pages.h"
#include <stdlib.h>
#include <string.h>

namespace DosVmTrueType
{
namespace
{
// The pictures of the characters below 20h and of 7Fh, on every OEM page.
static const unsigned short Pictures[32] = {
    0x0000, 0x263a, 0x263b, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022, 0x25d8, 0x25cb, 0x25d9, 0x2642,
    0x2640, 0x266a, 0x266b, 0x263c, 0x25ba, 0x25c4, 0x2195, 0x203c, 0x00b6, 0x00a7, 0x25ac, 0x21a8,
    0x2191, 0x2193, 0x2192, 0x2190, 0x221f, 0x2194, 0x25b2, 0x25bc};
static unsigned Codepoint(unsigned character)
{
    return character < 32 ? Pictures[character] : character == 0x7f ? 0x2302u
                                                                    : Win98CodePages::Wide(*Win98CodePages::session.oem, character);
}
} // namespace

Face::~Face()
{
    delete[] cache;
    delete[] cached;
}

bool Face::Open(const char *file)
{
    face = GdiTrueType::Available() ? GdiTrueType::Install(file) : nullptr;
    return face != nullptr;
}

bool Face::OpenFamily(const char *family)
{
    if (!GdiTrueType::Available() || !family || !*family) return false;
    auto same = [](const char *a, const char *b) {
        while (*a && (*a | 32) == (*b | 32)) ++a, ++b;
        return !*a && !*b;
    };
    auto regular = [&]() -> const GdiTrueType::Face * {
        for (unsigned i = 0; i < GdiTrueType::FaceCount(); ++i)
        {
            const auto *candidate = GdiTrueType::FaceAt(i);
            if (candidate && same(candidate->family, family) && !candidate->italic && candidate->weight <= 500)
                return candidate;
        }
        return nullptr;
    };
    face = regular();
    if (!face)
    {
        // Not installed in this process yet: the files Windows has the two
        // faces of MS-DOS windows in.
        static const struct { const char *family, *file; } files[] = {
            {"Courier New", "COUR.TTF"}, {"Lucida Console", "LUCON.TTF"}};
        for (const auto &known : files)
            if (same(known.family, family))
            {
                const auto *installed = GdiTrueType::Install(known.file);
                if (installed && same(installed->family, family)) face = installed;
            }
    }
    return face != nullptr;
}

// A cell of `width` x `height`: the font realized for that cell, the glyph
// at its own origin from the left edge of the cell on the baseline.
const unsigned char *Face::Glyph(unsigned character, unsigned width, unsigned height)
{
    if (!face || !width || !height || width > 64 || height > 64) return nullptr;
    if (width != cell_width || height != cell_height || !cache)
    {
        delete[] cache;
        delete[] cached;
        cache = new unsigned char[256u * width * height];
        cached = new bool[256];
        if (!cache || !cached) return nullptr;
        memset(cached, 0, 256);
        cell_width = width;
        cell_height = height;
    }
    character &= 0xff;
    unsigned char *cell = cache + (size_t)character * width * height;
    if (cached[character]) return cell;
    cached[character] = true;
    memset(cell, 0, (size_t)width * height);
    const int codepoint = int(Codepoint(character));
    if (!codepoint || codepoint == 0x20) return cell;
    const auto *font = GdiTrueType::Realize(face, int(height), int(width), 400, false, false, false);
    GdiTrueType::GlyphImage g;
    if (!font || !GdiTrueType::IndexGlyph(*font, GdiTrueType::UnicodeIndex(*font, unsigned(codepoint)), g))
        return cell;
    for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width; ++x)
        {
            const int cx = g.origin_x + x, cy = font->ascent - g.origin_y + y;
            if (cx < 0 || cy < 0 || cx >= (int)width || cy >= (int)height) continue;
            if (g.bits[y * g.stride + x / 8] & (0x80 >> (x & 7))) cell[cy * width + cx] = 1;
        }
    return cell;
}
} // namespace DosVmTrueType
