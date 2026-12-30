// SPDX-License-Identifier: GPL-2.0-or-later
// Which of a screen's modes the KMS host sets (tools/host_kms/output.h).
#pragma once
#include <cmath>
#include <vector>
namespace HostKms
{
struct ScreenMode
{
    unsigned width = 0, height = 0;
    double hertz = 0;
    bool preferred = false; // the one the screen asks for
    bool configured = false; // the one the computer's settings name (video= on the kernel's command line)
    bool interlaced = false;
};
// The mode of the wanted size, the progressive one nearest to the wanted rate,
// without a rate the fastest; without a wish the screen's preferred one. A
// television may prefer 3840x2160 at 30 Hz, all the cable or the connector
// carries, where no program would show more than 30 pictures in a second: then
// the configured mode, if there is one of 50 Hz or more, or the largest such
// mode.
inline unsigned PickMode(const std::vector<ScreenMode> &modes, unsigned width = 0, unsigned height = 0,
                         double hertz = 0)
{
    const double fluent = 49.5;
    int pick = -1;
    if (width)
    {
        const auto better = [hertz](double a, double b)
        { return hertz > 0 ? std::abs(a - hertz) < std::abs(b - hertz) - 0.01 : a > b + 0.01; };
        for (unsigned i = 0; i < modes.size(); ++i)
        {
            const auto &m = modes[i];
            if (m.width != width || m.height != height) continue;
            if (pick < 0 || (modes[pick].interlaced && !m.interlaced) ||
                (modes[pick].interlaced == m.interlaced && better(m.hertz, modes[pick].hertz)))
                pick = int(i);
        }
        if (pick >= 0) return unsigned(pick);
    }
    unsigned preferred = 0;
    for (unsigned i = 0; i < modes.size(); ++i)
        if (modes[i].preferred) { preferred = i; break; }
    if (modes.empty() || modes[preferred].hertz >= fluent) return preferred;
    for (unsigned i = 0; i < modes.size(); ++i)
    {
        const auto &m = modes[i];
        if (m.interlaced || m.hertz < fluent) continue;
        if (m.configured) return i;
        if (pick < 0 || m.width * m.height > modes[pick].width * modes[pick].height) pick = int(i);
    }
    return pick < 0 ? preferred : unsigned(pick);
}
}
