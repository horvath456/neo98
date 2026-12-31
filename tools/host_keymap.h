// SPDX-License-Identifier: GPL-2.0-or-later
// Which keyboard map a machine runs with. The runtime translates keys with
// the tables of seven layouts of Windows 98: German (KBDGR.KBD, 00000407), US
// English (KBDUS.KBD, 00000409), Spanish (KBDSP.KBD, 0000040A), Latin
// American (KBDLA.KBD, 0000080A), Norwegian (KBDNO.KBD, 00000414), French
// (KBDFR.KBD, 0000040C) and Russian (KBDRU.KBD, 00000419). The host
// turns the physical key into a Windows key by the same layout
// (src/usb_keys.h), so a key types what its cap shows when the map is the
// layout of the keyboard in front of the host. This header decides the map
// from what it is given; tools/host_keymap_machine.h asks SDL, the system
// and the registry of Windows. docs/KEYBOARD-MAP.md.
#pragma once
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace HostKeymap
{
inline std::string Lower(std::string text)
{
    for (auto &c : text) c = char(tolower((unsigned char)c));
    return text;
}

inline std::string Trim(const std::string &text)
{
    size_t first = 0, last = text.size();
    while (first < last && isspace((unsigned char)text[first])) ++first;
    while (last > first && isspace((unsigned char)text[last - 1])) --last;
    return text.substr(first, last - first);
}

// The map a person names (NEO98_KEYMAP): DE, US, ES, LA, NO, FR or RU, in either case.
inline const char *Named(const char *name)
{
    if (!name) return nullptr;
    const std::string text = Lower(Trim(name));
    if (text == "de") return "DE";
    if (text == "us") return "US";
    if (text == "es") return "ES";
    if (text == "no") return "NO";
    if (text == "la") return "LA";
    if (text == "fr") return "FR";
    if (text == "ru") return "RU";
    return nullptr;
}

// An XKB layout list ("at,us") with its variants ("nodeadkeys,"): the first
// layout is the one a session starts with. German and Austrian are the
// German layout; a variant that only changes the dead keys keeps it. Any
// other variant (Neo, Dvorak, ...) puts other characters on the keys. The
// variants of the French layout add characters to AltGr and keep the rest.
inline const char *FromXkb(const std::string &layouts, const std::string &variants = "")
{
    const std::string layout = Lower(Trim(layouts.substr(0, layouts.find(','))));
    const std::string variant = Lower(Trim(variants.substr(0, variants.find(','))));
    static const char *const same[] = {"", "basic", "nodeadkeys", "deadacute", "deadgraveacute", "deadtilde",
                                       "mac", "mac_nodeadkeys", "intl", "alt-intl", "euro"};
    bool plain = false;
    for (const char *name : same) plain = plain || variant == name;
    if (layout == "fr" && (plain || variant == "azerty" || variant == "latin9" || variant == "latin9_nodeadkeys" ||
                           variant == "oss" || variant == "oss_latin9" || variant == "oss_nodeadkeys")) return "FR";
    // The variants of the Russian layout for PC keyboards differ in some signs.
    if (layout == "ru" && (plain || variant == "winkeys" || variant == "legacy")) return "RU";
    if (!plain) return nullptr;
    if (layout == "de" || layout == "at") return "DE";
    if (layout == "us") return "US";
    if (layout == "es") return "ES";
    if (layout == "no") return "NO";
    if (layout == "latam") return "LA";
    return nullptr;
}

// A keymap of the Linux console (KEYMAP= of /etc/vconsole.conf): "de",
// "de-latin1-nodeadkeys", "at-nodeadkeys" are German, "us" is US English,
// "es" Spanish, "la-latin1" Latin American, "fr-latin9" French ("fr-bepo" is
// another layout); "de_CH-latin1" is Swiss and none of them.
inline const char *FromConsole(const std::string &keymap)
{
    const std::string name = Lower(Trim(keymap));
    const std::string base = name.substr(0, name.find('-'));
    if (base == "de" || base == "at") return "DE";
    if (base == "us") return "US";
    if (base == "es") return "ES";
    if (base == "no") return "NO";
    if (base == "la") return "LA";
    if (base == "ru" || base == "ruwin_alt" || base == "ruwin_cplk" || base == "ruwin_ct_sh") return "RU";
    if (base == "fr" && name.find("bepo") == std::string::npos && name.find("dvorak") == std::string::npos) return "FR";
    return nullptr;
}

// The layout name Windows keeps (HKCU\Keyboard Layout\Preload\1).
inline const char *FromWindows(const std::string &id)
{
    const std::string name = Lower(Trim(id));
    if (name == "00000407") return "DE";
    if (name == "00000409") return "US";
    if (name == "0000040a") return "ES";
    if (name == "00000414") return "NO";
    if (name == "0000080a") return "LA";
    if (name == "0000040c") return "FR";
    if (name == "00000419") return "RU";
    return nullptr;
}

inline const char *WindowsId(const char *map)
{
    if (map && !strcmp(map, "DE")) return "00000407";
    if (map && !strcmp(map, "ES")) return "0000040A";
    if (map && !strcmp(map, "NO")) return "00000414";
    if (map && !strcmp(map, "LA")) return "0000080A";
    if (map && !strcmp(map, "FR")) return "0000040C";
    if (map && !strcmp(map, "RU")) return "00000419";
    return "00000409";
}

// What the layout of the session puts on five keys without a modifier, as
// characters: the key right of T, right of 0, right of L, left of Backspace
// and left of Return (above it on a keyboard with a wide Return). German gives z, sharp s and o umlaut, US English y, minus and
// semicolon. Both Spanish layouts give y, apostrophe and n tilde; the fourth
// key is an inverted question mark in Latin America and an inverted
// exclamation mark in Spain. French gives y, a closing parenthesis, m and an
// equals sign. A Mac's French keyboard has a minus there, as a Belgian PC's has,
// and is told from it by the fifth key: a grave accent, not a micro sign.
// Russian gives the letters en and zhe, and a minus.
inline const char *FromKeys(unsigned right_of_t, unsigned right_of_zero, unsigned right_of_l, unsigned left_of_backspace,
                            unsigned left_of_return)
{
    if (right_of_t == 'y' && right_of_zero == ')' && right_of_l == 'm' &&
        (left_of_backspace == '=' || (left_of_backspace == '-' && left_of_return == '`'))) return "FR";
    if (right_of_t == 0x43d && right_of_zero == '-' && right_of_l == 0x436) return "RU";
    if (right_of_t == 'y' && right_of_zero == '+' && right_of_l == 0xf8) return "NO";
    if (right_of_t == 'z' && right_of_zero == 0xdf && right_of_l == 0xf6) return "DE";
    if (right_of_t == 'y' && right_of_zero == '-' && right_of_l == ';') return "US";
    if (right_of_t == 'y' && right_of_zero == '\'' && right_of_l == 0xf1)
    {
        if (left_of_backspace == 0xbf) return "LA";
        if (left_of_backspace == 0xa1) return "ES";
    }
    return nullptr;
}

// NAME=value or NAME="value" of a shell-style file.
inline std::string Field(const std::string &text, const char *name)
{
    const size_t length = strlen(name);
    size_t at = 0;
    while (at < text.size())
    {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = Trim(text.substr(at, end - at));
        if (line.size() > length && !line.compare(0, length, name) && line[length] == '=')
        {
            std::string value = Trim(line.substr(length + 1));
            if (value.size() >= 2 && (value[0] == '"' || value[0] == '\'') && value.back() == value[0])
                value = value.substr(1, value.size() - 2);
            return value;
        }
        at = end + 1;
    }
    return "";
}

// Option "XkbLayout" "de" of an InputClass of xorg.conf.d (localectl writes
// /etc/X11/xorg.conf.d/00-keyboard.conf so).
inline std::string XorgOption(const std::string &text, const char *option)
{
    const std::string lower = Lower(text), wanted = "\"" + Lower(option) + "\"";
    size_t at = 0;
    while ((at = lower.find(wanted, at)) != std::string::npos)
    {
        const size_t line = lower.rfind('\n', at) + 1;
        if (Trim(lower.substr(line, at - line)) == "option")
        {
            const size_t open = text.find('"', at + wanted.size());
            const size_t close = open == std::string::npos ? open : text.find('"', open + 1);
            const size_t end = text.find('\n', at);
            if (close != std::string::npos && (end == std::string::npos || close < end))
                return text.substr(open + 1, close - open - 1);
        }
        at += wanted.size();
    }
    return "";
}

inline std::string ReadText(const std::string &path)
{
    std::string text;
    if (FILE *file = fopen(path.c_str(), "rb"))
    {
        char buffer[4096];
        size_t got = 0;
        while ((got = fread(buffer, 1, sizeof buffer, file)) > 0 && text.size() < 65536) text.append(buffer, got);
        fclose(file);
    }
    return text;
}

// The keyboard of the system, as localectl shows it, from its files below
// `root` ("" for this machine): /etc/default/keyboard (Debian, Ubuntu),
// /etc/X11/xorg.conf.d/00-keyboard.conf and /etc/vconsole.conf (systemd's
// localed). `detail` says which file named which layout.
inline const char *FromSystem(const std::string &root, std::string &detail)
{
    detail.clear();
    const std::string debian = ReadText(root + "/etc/default/keyboard");
    if (const std::string layout = Field(debian, "XKBLAYOUT"); !layout.empty())
    {
        detail = "/etc/default/keyboard " + layout;
        return FromXkb(layout, Field(debian, "XKBVARIANT"));
    }
    const std::string xorg = ReadText(root + "/etc/X11/xorg.conf.d/00-keyboard.conf");
    if (const std::string layout = XorgOption(xorg, "XkbLayout"); !layout.empty())
    {
        detail = "/etc/X11/xorg.conf.d/00-keyboard.conf " + layout;
        return FromXkb(layout, XorgOption(xorg, "XkbVariant"));
    }
    const std::string console = ReadText(root + "/etc/vconsole.conf");
    if (const std::string layout = Field(console, "XKBLAYOUT"); !layout.empty())
    {
        detail = "/etc/vconsole.conf " + layout;
        return FromXkb(layout, Field(console, "XKBVARIANT"));
    }
    if (const std::string keymap = Field(console, "KEYMAP"); !keymap.empty())
    {
        detail = "/etc/vconsole.conf " + keymap;
        return FromConsole(keymap);
    }
    return nullptr;
}

// The layouts a session has, by the map of the keyboard and the ones Windows
// has in HKCU\Keyboard Layout\Preload\1, 2 and so on. A machine of a Latin
// script has the one of the map. The Russian layout has no Latin letters, so
// Windows has another beside it and changes between them (left ALT and
// SHIFT): both stay. A map Windows does not have yet takes the place of the
// Latin layout; with Russian as the only one, US English is the other.
inline std::vector<const char *> Layouts(const char *map, const std::vector<std::string> &preload)
{
    const auto russian = [](const char *name) { return !strcmp(name, "RU"); };
    std::vector<const char *> list;
    bool several = russian(map), has_map = false;
    for (const auto &id : preload)
        if (const char *name = FromWindows(id))
        {
            bool known = false;
            for (const char *other : list) known = known || !strcmp(other, name);
            if (known) continue;
            list.push_back(name);
            several = several || russian(name);
            has_map = has_map || !strcmp(name, map);
        }
    if (!several) return {map};
    if (!has_map)
    {
        size_t at = 0;
        while (at < list.size() && (russian(map) || russian(list[at]))) ++at;
        if (russian(map)) list.insert(list.begin(), map);
        else if (at < list.size()) list[at] = map;
        else list.push_back(map);
    }
    if (list.size() == 1) list.push_back("US");
    return list;
}
// The same as one text for ConfigureKeyboardLayout, the layout programs start
// with first.
inline std::string Joined(const std::vector<const char *> &layouts, const char *first)
{
    std::string text;
    for (const char *name : layouts)
        if (!strcmp(name, first)) text = name;
    for (const char *name : layouts)
        if (text != name && strcmp(name, first)) text += (text.empty() ? "" : ",") + std::string(name);
    return text;
}

struct Choice
{
    const char *map = "US";
    const char *source = "default";
    std::string detail;
    unsigned Language() const { return unsigned(strtoul(WindowsId(map), nullptr, 16)); }
};

// In this order: the map a person named (NEO98_KEYMAP), the layout of the
// session the host has its window in, the keyboard configured for the
// system, the layout installed in Windows, US English. A source that names
// a layout no table has (Belgian, Swiss, Dvorak) gives way to the next.
inline Choice Decide(const char *named, const char *session, const std::string &session_detail, const char *system,
                     const std::string &system_detail, const char *windows, const std::string &windows_detail)
{
    Choice choice;
    if (named) { choice.map = named; choice.source = "NEO98_KEYMAP"; }
    else if (session) { choice.map = session; choice.source = "session"; choice.detail = session_detail; }
    else if (system) { choice.map = system; choice.source = "system"; choice.detail = system_detail; }
    else if (windows) { choice.map = windows; choice.source = "Windows"; choice.detail = windows_detail; }
    else
    {
        choice.detail = session_detail;
        if (!system_detail.empty()) choice.detail += (choice.detail.empty() ? "" : "; ") + system_detail;
        if (!windows_detail.empty()) choice.detail += (choice.detail.empty() ? "" : "; ") + windows_detail;
    }
    return choice;
}
} // namespace HostKeymap
