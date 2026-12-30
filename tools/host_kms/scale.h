// SPDX-License-Identifier: GPL-2.0-or-later
// The guest's picture enlarged for the screen (tools/host_kms/output.h).
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
namespace HostKms
{
// Where the pixels of a line of `to` come from in one of `from`. A pixel that
// lies across the edge of two is a mixture of both, by the part each has of
// it: without that 800 pixels on 1440 are one and two wide by turns, and the
// strokes of the letters with them. A whole factor mixes nothing, and a
// picture made smaller takes the pixel at each place. linux_present.frag
// counts the same way, to the last bit.
struct Step { unsigned first, second, part; }; // part: 0 to 256 of the second
inline Step StepAt(unsigned x, unsigned from, unsigned to)
{
    const unsigned first = x * from / to;
    if (from >= to) return {first, first, 0};
    const unsigned end = (x + 1) * from, second = (end - 1) / to;
    if (second == first) return {first, first, 0};
    return {first, second, (end - second * to) * 256 / from};
}
inline uint32_t Mix(uint32_t a, uint32_t b, uint32_t c, uint32_t d, unsigned right, unsigned below)
{
    uint32_t mixed = 0;
    for (unsigned shift = 0; shift < 24; shift += 8)
    {
        const unsigned upper = (a >> shift & 255) * (256 - right) + (b >> shift & 255) * right;
        const unsigned lower = (c >> shift & 255) * (256 - right) + (d >> shift & 255) * right;
        mixed |= (upper * (256 - below) + lower * below + 32768) >> 16 << shift;
    }
    return mixed;
}
// `from_width` x `from_height` pixels at `source` as `width` x `height` at
// `target`. exact: each pixel is one of the source, for a picture with a key
// colour in it.
inline void Enlarge(uint32_t *target, size_t stride, unsigned width, unsigned height, const uint32_t *source, unsigned from_width,
                    unsigned from_height, bool exact = false)
{
    std::vector<Step> columns(width);
    for (unsigned x = 0; x < width; ++x)
    {
        columns[x] = StepAt(x, from_width, width);
        if (exact) columns[x].part = 0;
    }
    unsigned last = ~0u; // the row of the source the line above shows as it is
    for (unsigned y = 0; y < height; ++y)
    {
        uint32_t *row = target + size_t(y) * stride;
        const Step line = StepAt(y, from_height, height);
        const unsigned below = exact ? 0 : line.part;
        if (!below && last == line.first) { memcpy(row, row - stride, size_t(width) * 4); continue; }
        const uint32_t *a = source + size_t(line.first) * from_width, *b = source + size_t(line.second) * from_width;
        if (below)
            for (unsigned x = 0; x < width; ++x)
            {
                const Step &c = columns[x];
                row[x] = Mix(a[c.first], a[c.second], b[c.first], b[c.second], c.part, below);
            }
        else if (width == from_width)
            for (unsigned x = 0; x < width; ++x) row[x] = a[x] & 0xffffff; // several pixels at a time
        else
            for (unsigned x = 0; x < width; ++x)
            {
                const Step &c = columns[x];
                row[x] = c.part ? Mix(a[c.first], a[c.second], a[c.first], a[c.second], c.part, 0) : a[c.first] & 0xffffff;
            }
        last = below ? ~0u : line.first;
    }
}
}
