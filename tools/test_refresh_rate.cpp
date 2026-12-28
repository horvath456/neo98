// SPDX-License-Identifier: GPL-2.0-or-later
// tools/host_refresh.h and `display.refresh` of settings.ini;
// tools/test_refresh_rate.py.
#include "host_settings.h"
#include <cstdio>

static unsigned checks = 0, failed = 0;
static void Check(bool okay, const char *what)
{
    ++checks;
    if (!okay) { ++failed; printf("FAIL %s\n", what); }
}
static std::string Labels(unsigned choice, unsigned monitor)
{
    std::string text;
    for (const auto &entry : HostRefresh::Menu(choice, monitor)) text += (text.empty() ? "" : "|") + entry.label;
    return text;
}

int main(int argc, char **argv)
{
    using namespace HostRefresh;
    unsigned choice = 77;
    for (const char *wrong : {"", "59", "241", "0", "-60", "+75", "120x", " 75", "Monitor", "99999999999999999999"})
        Check(!Parse(wrong, choice) && choice == 77, wrong);
    Check(Parse("60", choice) && choice == 60, "60");
    Check(Parse("165", choice) && choice == 165 && Text(choice) == "165", "165");
    Check(Parse("monitor", choice) && choice == Monitor && Text(choice) == "monitor", "monitor");

    // What nobody chose stays what it was: 60 Hz and a picture every 16 ms.
    Check(HostSettings::Settings().refresh == 60, "the default is 60");
    for (const unsigned monitor : {30u, 50u, 59u, 60u, 120u, 144u, 240u})
        Check(Guest(60, monitor) == 60 && Shown(60, monitor) == 60 && Interval(Shown(60, monitor)).count() == 16000, "60 on any monitor");
    // The rate of the monitor, 59.94 Hz being 60.
    Check(Guest(Monitor, 59) == 60 && Guest(Monitor, 60) == 60 && Guest(Monitor, 61) == 60 && Guest(Monitor, 30) == 60, "a monitor of 60");
    Check(Guest(Monitor, 75) == 75 && Guest(Monitor, 144) == 144 && Guest(Monitor, 500) == 240, "a faster monitor");
    // Windows gets the chosen rate, the window no more than the monitor shows.
    Check(Guest(120, 60) == 120 && Shown(120, 60) == 60 && Shown(120, 144) == 120 && Shown(144, 120) == 120, "the window's rate");
    Check(Interval(120).count() == 8000 && Interval(240).count() == 4000, "a picture of the window");

    Check(Labels(60, 60) == "60 Hz (Windows 98)|Same as the monitor (60 Hz)", "the menu at 60 Hz");
    Check(Labels(Monitor, 144) == "60 Hz (Windows 98)|75 Hz|85 Hz|100 Hz|120 Hz|144 Hz|Same as the monitor (144 Hz)", "the menu at 144 Hz");
    Check(Labels(60, 119) == "60 Hz (Windows 98)|75 Hz|85 Hz|100 Hz|120 Hz|Same as the monitor (119 Hz)", "the menu at 119.88 Hz");
    Check(Labels(165, 60) == "60 Hz (Windows 98)|165 Hz|Same as the monitor (60 Hz)", "a rate of settings.ini");

    if (argc < 2) return 2;
    HostSettings::FileOverride() = std::string(argv[1]) + "/settings.ini";
    auto stored = [] {
        HostSettings::Settings read;
        HostSettings::Load(read);
        return read.refresh;
    };
    HostSettings::Settings settings;
    for (const unsigned wanted : {120u, Monitor, 60u})
    {
        settings.refresh = wanted;
        Check(HostSettings::Save(settings) && stored() == wanted, "saved and read");
    }
    if (FILE *file = fopen(HostSettings::File().c_str(), "w"))
    {
        fputs("display.refresh = 1000\n", file);
        fclose(file);
    }
    Check(stored() == 60, "a rate that is none is 60");
    printf("REFRESH RATE %u checks, %u failed\n", checks, failed);
    return failed ? 1 : 0;
}
