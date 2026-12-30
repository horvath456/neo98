// SPDX-License-Identifier: GPL-2.0-or-later
// Machine > Send key: the keys a program of the time asks for and a Mac or a
// notebook does not have, or that the host keeps for itself (F11, F12).
#pragma once
#include <cstring>
namespace HostSendKey
{
struct Key
{
    const char *action, *title;
    unsigned modifiers; // the bits of Application::KeyboardModifiers
    unsigned vk, scan;
    bool extended;
};
inline constexpr Key keys[] = {
    {"send-ctrl-break", "Ctrl+Break", 1, 0x13, 0x45, false}, // Ctrl+Pause is Break (Application::RawKey)
    {"send-pause", "Pause", 0, 0x13, 0x45, false},
    {"send-insert", "Insert", 0, 0x2d, 0x52, true},
    {"send-scroll-lock", "Scroll Lock", 0, 0x91, 0x46, false},
    {"send-f11", "F11", 0, 0x7a, 0x57, false},
    {"send-f12", "F12", 0, 0x7b, 0x58, false},
};
inline constexpr int Count = sizeof keys / sizeof *keys;
// The number of the key of a menu action, or -1.
inline int Find(const char *action)
{
    for (int i = 0; i < Count; ++i)
        if (!strcmp(keys[i].action, action))
            return i;
    return -1;
}
// The key goes down and up as on a keyboard; no modifier stays down.
template <typename App> void Send(App &app, int index)
{
    if (index < 0 || index >= Count)
        return;
    const Key &key = keys[index];
    app.KeyboardModifiers(key.modifiers);
    app.RawKey(key.vk, 0, true, key.scan, key.extended);
    app.RawKey(key.vk, 0, false, key.scan, key.extended);
    app.KeyboardModifiers(0);
}
} // namespace HostSendKey
