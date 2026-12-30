// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_kms/scale.h"
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdio>
using namespace HostKms;
int main()
{
    // Black lines of one pixel, four apart, on white: 800x600 on a 1920x1080
    // television is 1440x1080. Every line has the same 1.8 pixels of black.
    std::vector<uint32_t> guest(800 * 600), screen(1440 * 1080);
    for (unsigned i = 0; i < guest.size(); ++i) guest[i] = i % 800 % 4 == 1 ? 0xff000000 : 0xffffffff;
    Enlarge(screen.data(), 1440, 1440, 1080, guest.data(), 800, 600);
    for (unsigned y : {0u, 1u, 539u, 1079u})
        for (unsigned line = 1; line < 800; line += 4)
        {
            unsigned black = 0;
            for (unsigned x = line * 9 / 5 ? line * 9 / 5 - 1 : 0; x < line * 9 / 5 + 4 && x < 1440; ++x) black += 255 - (screen[y * 1440 + x] & 255);
            assert(black >= 455 && black <= 463); // 1.8 * 255 = 459
        }
    // The same across: lines of one row.
    for (unsigned i = 0; i < guest.size(); ++i) guest[i] = i / 800 % 4 == 1 ? 0 : 0xffffff;
    Enlarge(screen.data(), 1440, 1440, 1080, guest.data(), 800, 600);
    for (unsigned line = 1; line < 600; line += 4)
    {
        unsigned black = 0;
        for (unsigned y = line * 9 / 5 ? line * 9 / 5 - 1 : 0; y < line * 9 / 5 + 4 && y < 1080; ++y) black += 255 - (screen[y * 1440 + 700] & 255);
        assert(black >= 455 && black <= 463);
    }
    // One colour stays that colour; a whole factor and `exact` make no new ones.
    const std::vector<uint32_t> plain(800 * 600, 0x12ab7f);
    Enlarge(screen.data(), 1440, 1440, 1080, plain.data(), 800, 600);
    for (auto p : screen) assert(p == 0x12ab7f);
    for (unsigned i = 0; i < guest.size(); ++i) guest[i] = (i * 2654435761u) & 0xffffff;
    std::vector<uint32_t> twice(1600 * 1200);
    Enlarge(twice.data(), 1600, 1600, 1200, guest.data(), 800, 600);
    for (unsigned y = 0; y < 1200; ++y) for (unsigned x = 0; x < 1600; ++x) assert(twice[y * 1600 + x] == guest[y / 2 * 800 + x / 2]);
    Enlarge(screen.data(), 1440, 1440, 1080, guest.data(), 800, 600, true);
    for (unsigned y = 0; y < 1080; ++y) for (unsigned x = 0; x < 1440; ++x) assert(screen[y * 1440 + x] == guest[y * 600 / 1080 * 800 + x * 800 / 1440]);
    // Smaller than the guest: the pixel at each place.
    std::vector<uint32_t> small(640 * 480);
    Enlarge(small.data(), 640, 640, 480, guest.data(), 800, 600);
    for (unsigned y = 0; y < 480; ++y) for (unsigned x = 0; x < 640; ++x) assert(small[y * 640 + x] == guest[y * 600 / 480 * 800 + x * 800 / 640]);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) Enlarge(screen.data(), 1440, 1440, 1080, guest.data(), 800, 600);
    printf("KMS SCALE PASS, %.1f ms a picture\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 20);
}
