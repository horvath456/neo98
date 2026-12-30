// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_kms/mode.h"
#include <cassert>
#include <cstdio>
using HostKms::PickMode;
using HostKms::ScreenMode;
int main()
{
    // A television on a Raspberry Pi 5, as kmsprint lists it.
    std::vector<ScreenMode> tv{{3840, 2160, 30, true}, {3840, 2160, 25}, {2560, 1440, 59.95}, {1920, 1080, 60, false, true},
                               {1920, 1080, 60}, {1920, 1080, 60, false, false, true}, {1920, 1080, 30}, {640, 480, 60}};
    assert(PickMode(tv) == 3); // the configured one
    tv[3].configured = false;
    assert(PickMode(tv) == 2); // the largest fluent one
    assert(PickMode(tv, 3840, 2160) == 0); // a wish counts, also a slow one
    assert(PickMode(tv, 640, 480) == 7);
    assert(PickMode(tv, 123, 45) == 2); // no such mode: as without a wish
    // Of a wanted size the fastest progressive one, wherever it stands.
    assert(PickMode({{1920, 1080, 60, false, false, true}, {1920, 1080, 24, true}, {1920, 1080, 50}}, 1920, 1080) == 2);
    // With a rate the nearest one to it.
    const std::vector<ScreenMode> rates{{1024, 768, 75.03}, {800, 600, 75}, {800, 600, 72.19}, {800, 600, 60.32}, {800, 600, 56.25}};
    assert(PickMode(rates, 800, 600) == 1);
    assert(PickMode(rates, 800, 600, 60) == 3);
    assert(PickMode(rates, 1024, 768, 60) == 0);
    // The usual screen keeps what it prefers, also with a larger or a configured mode beside it.
    assert(PickMode({{2560, 1440, 60}, {1920, 1080, 60, true}, {1280, 720, 60, false, true}}) == 1);
    // Only slow or interlaced modes: the preferred one; none preferred: the first.
    assert(PickMode({{1920, 1080, 60, false, false, true}, {3840, 2160, 30, true}}) == 1);
    assert(PickMode({{800, 600, 60}, {1024, 768, 60}}) == 0);
    printf("KMS MODE PASS\n");
}
