// SPDX-License-Identifier: GPL-2.0-or-later
// The refresh rate of Windows 98 and of its window, docs/DISPLAY-MODE.md, "The
// refresh rate": the choice of View > Refresh rate, of the option
// --refresh-rate and of `display.refresh` in settings.ini.
//
// 60 Hz is the rate of a machine nobody changed. Some games count pictures
// instead of time and run faster at a higher one: the menu of Moorhuhn, the
// demo of Expendable. Nobody gets that without having asked for it.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace HostRefresh
{
constexpr unsigned Usual = 60, Highest = 240;
// The choice "Same as the monitor"; every other choice is a rate in Hz.
constexpr unsigned Monitor = 0;
// The rates of the menu, those of the monitors of the time and of today.
constexpr unsigned Offered[] = {60, 75, 85, 100, 120, 144};

// "monitor" or a rate from 60 to 240; false for anything else.
inline bool Parse(const char *text, unsigned &choice)
{
    if (!strcmp(text, "monitor")) { choice = Monitor; return true; }
    char *end = nullptr;
    const unsigned long hertz = strtoul(text, &end, 10);
    if (*text < '0' || *text > '9' || *end || hertz < Usual || hertz > Highest) return false;
    choice = unsigned(hertz);
    return true;
}
inline std::string Text(unsigned choice)
{
    return choice == Monitor ? "monitor" : std::to_string(choice);
}
// The rate Windows gets. A monitor of 59.94 Hz is one of 60, and below 60
// Windows keeps 60: its window then shows fewer pictures.
inline unsigned Guest(unsigned choice, unsigned monitor)
{
    if (choice != Monitor) return choice;
    return monitor <= Usual + 1 ? Usual : std::min(monitor, Highest);
}
// The pictures a second the window shows: those of Windows, and no more than
// the monitor can.
inline unsigned Shown(unsigned guest, unsigned monitor)
{
    return std::min(guest, std::max(monitor, Usual));
}
// How long a picture of the window stands: a little less than its share of the
// second (16 ms at 60 Hz), so that a loop which comes late does not leave one
// picture out each time.
inline std::chrono::microseconds Interval(unsigned shown)
{
    return std::chrono::microseconds(960000 / shown);
}
// The items of View > Refresh rate: the rates the monitor can show, the chosen
// one in any case (settings.ini may name one that is not of the list), and
// the one of the monitor.
struct Entry
{
    unsigned choice;
    std::string label;
};
inline std::vector<Entry> Menu(unsigned choice, unsigned monitor)
{
    std::vector<unsigned> rates;
    for (const unsigned hertz : Offered)
        if (hertz == Usual || hertz <= monitor + 1) rates.push_back(hertz);
    if (choice != Monitor && std::find(rates.begin(), rates.end(), choice) == rates.end()) rates.push_back(choice);
    std::sort(rates.begin(), rates.end());
    std::vector<Entry> entries;
    for (const unsigned hertz : rates)
        entries.push_back({hertz, std::to_string(hertz) + (hertz == Usual ? " Hz (Windows 98)" : " Hz")});
    entries.push_back({Monitor, "Same as the monitor (" + std::to_string(Guest(Monitor, monitor)) + " Hz)"});
    return entries;
}
// NEO98_HOST_REFRESH=N names the rate of the monitor for a test.
inline unsigned MonitorOr(int reported)
{
    static const char *const test = getenv("NEO98_HOST_REFRESH");
    if (test && atoi(test) > 0) return unsigned(atoi(test));
    return reported > 0 ? unsigned(reported) : Usual;
}
} // namespace HostRefresh
