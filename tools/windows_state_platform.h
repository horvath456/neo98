// SPDX-License-Identifier: GPL-2.0-or-later
// PE image bounds and heap sizes for a saved state on Windows ARM64.
// The implementation lives in src/win32/neo98_win32.cpp so this header
// does not pull windows.h into the Win98 core.
#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>

extern "C" size_t neo98_malloc_size(const void *block);
extern "C" int neo98_image_identity(unsigned char out[16]);
extern "C" void neo98_image_bounds(uint64_t *slide, uint64_t *begin, uint64_t *end, uint64_t *writable);
extern "C" unsigned neo98_writable_runs(uint64_t begin, uint64_t bytes, uint64_t *out, unsigned capacity);

namespace WindowsStatePlatform
{
struct Image
{
    uint64_t slide = 0, begin = 0, end = 0, writable = 0;
};
struct Run
{
    uint64_t begin, end;
};
inline Image MainImage()
{
    Image image;
    neo98_image_bounds(&image.slide, &image.begin, &image.end, &image.writable);
    return image;
}
inline std::vector<Run> WritableRuns(uint64_t begin, uint64_t bytes)
{
    uint64_t raw[256];
    const unsigned count = neo98_writable_runs(begin, bytes, raw, 128);
    std::vector<Run> runs;
    for (unsigned i = 0; i < count; ++i)
        runs.push_back({raw[i * 2], raw[i * 2 + 1]});
    return runs;
}
inline bool Identity(unsigned char out[16])
{
    return neo98_image_identity(out) != 0;
}
inline size_t AllocationSize(const void *block)
{
    return neo98_malloc_size(block);
}
inline size_t GoodSize(size_t bytes)
{
    return bytes;
}
}
