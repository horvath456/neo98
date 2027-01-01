// SPDX-License-Identifier: GPL-2.0-or-later
// The keyboard map of the running machine (tools/host_keymap.h decides): the
// layout of the session from SDL, the system's keyboard, the layout Windows
// has installed. Machine() decides once, after HostRegistry::Start and with
// SDL's video started where the host has a window; every place of the host
// that turns keys into Windows keys asks Language() afterwards, so they all use
// the one map. docs/KEYBOARD-MAP.md.
#pragma once
#include "host_keymap.h"
#include "../src/keyboard_files.h"
#include "../src/registry.h"
#include "../src/user.h"
#include "../src/win98_code_pages.h"
// The command-line host (tools/neo98_cli.cpp) is built without SDL; it has
// no session of its own and takes the system's keyboard files.
#if __has_include(<SDL.h>)
#include <SDL.h>
#define NEO98_KEYMAP_FROM_SDL 1
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace HostKeymap
{
// The layouts of the installation from now on (src/keyboard_files.h).
inline void UseInstallation()
{
    static const WindowsLayouts layouts = {KeyboardFiles::Find, KeyboardFiles::Handle};
    KeyboardFiles::Install();
    Installation() = &layouts;
}

inline const Win98CodePages::Page &PageOf(const Win98KeyboardTranslate::Layout &layout)
{
    const unsigned number = KeyboardFiles::ScriptOf(layout.language).page;
    for (const auto &page : Win98CodePages::Pages)
        if (page.number == number) return page;
    return *Win98CodePages::session.ansi;
}

// Whether a map is of use to this Windows. The Latin ones of the seven always
// are; another one may have up to three letters Windows writes differently.
inline bool Usable(const char *map)
{
    const auto *layout = map ? LayoutOf(map) : nullptr;
    if (!layout) return false;
    const unsigned foreign = ForeignLetters(*layout, PageOf(*layout), *Win98CodePages::session.ansi);
    return Latin(map) ? !layout->scans || foreign <= 3 : !foreign;
}

// Every layout the keyboard of the session can have: the ones Windows is set
// to, the seven, the `likely` ones and all others with a file, each table
// once. Of two with the same caps (Swedish and Finnish) the first counts.
inline std::vector<Candidate> Candidates(const std::vector<std::string> &preload, const std::vector<const char *> &likely)
{
    std::vector<Candidate> maps;
    std::set<const Win98KeyboardTranslate::Layout *> seen;
    const auto add = [&](const char *map) {
        const auto *layout = map ? LayoutOf(map) : nullptr;
        if (layout && seen.insert(layout).second) maps.push_back({map, &PageOf(*layout)});
    };
    for (const auto &id : preload) add(FromWindows(id));
    for (const auto &built : BuiltMaps) add(built.map);
    for (const char *map : likely) add(map);
    if (Installation())
        for (const unsigned number : KeyboardFiles::Numbers()) add(MapOf(number));
    return maps;
}

// The layout of the session as SDL keeps it: on X11 and Wayland the XKB
// keymap of the session with its active group, on macOS the current input
// source. A driver with no keyboard of its own (dummy, offscreen) and a host
// without a window (the console host starts SDL for sound only) say nothing.
inline const char *FromSdl(std::string &detail, const std::vector<std::string> &preload)
{
    detail.clear();
#ifndef NEO98_KEYMAP_FROM_SDL
    (void)preload;
    return nullptr;
#else
    if (!SDL_WasInit(SDL_INIT_VIDEO)) return nullptr;
    const char *driver = SDL_GetCurrentVideoDriver();
    if (!driver || !strcmp(driver, "dummy") || !strcmp(driver, "offscreen") || !strcmp(driver, "evdev")) return nullptr;
    // SDL's scan codes are the USB usages; the keys that give no character
    // have a number above the ones of Unicode.
    unsigned session[256] = {};
    for (unsigned usage = 4; usage < 256; ++usage)
        if (UsbKeys::CharacterScan(usage))
        {
            const unsigned key = unsigned(SDL_GetKeyFromScancode(SDL_Scancode(usage)));
            session[usage] = key >= 0x20 && key < 0x110000 ? key : 0;
        }
    char text[96];
    snprintf(text, sizeof text, "%s keys %x %x %x %x %x", driver, session[0x1c], session[0x2d], session[0x33], session[0x2e], session[0x31]);
    detail = text;
    // The keyboard of the system and the countries of the person, whose codes
    // are the names of most layouts in XKB.
    std::string file;
    std::vector<const char *> likely = {FromSystem("", file)};
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (SDL_Locale *locales = SDL_GetPreferredLocales())
    {
        for (const SDL_Locale *one = locales; one->language; ++one)
            if (one->country) likely.push_back(FromXkb(one->country));
        SDL_free(locales);
    }
#endif
    // Swedish before Finnish where nothing says which of the two it is.
    likely.push_back(FromXkb("se"));
    return FromSession(session, Candidates(preload, likely));
#endif
}

// A text in HKCU\Keyboard Layout or a key below it. HKCU is
// HKEY_USERS\.Default in the registry of the runtime.
inline std::string WindowsText(const std::string &path, const char *name)
{
    if (Registry::SystemInitializationError()) return "";
    auto &store = Registry::System();
    unsigned key = 0;
    bool created = false;
    if (store.Open(store.roots[1], ("Keyboard Layout" + path).c_str(), false, key, created)) return "";
    const Registry::Value *value = nullptr;
    if (store.Query(key, name, value) || !value || value->type != 1 || !value->data) return "";
    return std::string(reinterpret_cast<const char *>(value->data), strnlen(reinterpret_cast<const char *>(value->data), value->size));
}
inline bool SetWindowsText(const std::string &path, const char *name, const std::string &text)
{
    if (Registry::SystemInitializationError()) return false;
    if (WindowsText(path, name) == text) return true;
    auto &store = Registry::System();
    unsigned key = 0;
    bool created = false;
    if (store.Open(store.roots[1], ("Keyboard Layout" + path).c_str(), true, key, created)) return false;
    return !store.Set(key, name, 1, text.c_str(), unsigned(text.size()) + 1);
}

// Substitutes names another layout for the same language. As in Preload, each
// one is a key with the layout as its default value, where USER looks for it
// and where the Dutch Setup writes one (MULTILNG.INF, KeyReg_NE). Earlier
// versions of the host wrote a value of Substitutes itself.
inline std::string WindowsSubstitute(const std::string &id)
{
    const std::string own = WindowsText("\\Substitutes\\" + id, "");
    return own.empty() ? WindowsText("\\Substitutes", id.c_str()) : own;
}

// Preload\1, the layout Windows starts its session with, and the others
// behind it (Setup and the Keyboard applet write them: MULTILNG.INF, KeyReg_GR
// and KeyReg_US).
inline std::string WindowsLayout(unsigned number = 1)
{
    const std::string id = WindowsText("\\Preload\\" + std::to_string(number), "");
    const std::string other = id.empty() ? "" : WindowsSubstitute(id);
    return other.empty() || Lower(other) == Lower(id) ? id : id + "=" + other;
}
inline std::vector<std::string> WindowsLayoutList()
{
    std::vector<std::string> list;
    for (unsigned number = 1; number <= 16; ++number)
    {
        const std::string id = WindowsLayout(number);
        if (id.empty()) break;
        list.push_back(id);
    }
    return list;
}

// The machine runs with the layouts the host decided, and Windows names them
// where its programs and the Keyboard applet read them.
inline bool Publish(const char *map, unsigned number = 1)
{
    const Numbers numbers = NumbersOf(map);
    const std::string id = WindowsId(map);
    if (Lower(WindowsLayout(number)) == Lower(numbers.number == numbers.language ? id : std::string(map))) return true;
    if (!SetWindowsText("\\Preload\\" + std::to_string(number), "", id)) return false;
    char own[12];
    snprintf(own, sizeof own, "%08X", numbers.number);
    return (numbers.number == numbers.language && WindowsSubstitute(id).empty()) ||
           SetWindowsText("\\Substitutes\\" + id, "", own);
}

inline Choice &Chosen()
{
    static Choice choice;
    return choice;
}

// The layouts of the machine as ConfigureKeyboardLayout takes them, "DE" or
// "RU,0000041D".
inline std::string &Installed()
{
    static std::string layouts = "US";
    return layouts;
}

// 0 not yet, 1 without the registry of Windows (a key before the machine
// started), 2 for the machine.
inline unsigned &Decided()
{
    static unsigned decided = 0;
    return decided;
}

inline Choice Ask(const std::vector<std::string> &preload)
{
    const char *named_text = getenv("NEO98_KEYMAP");
    const char *named = Named(named_text);
    if (named_text && *named_text && !named)
        fprintf(stderr, "NEO98 HOST keyboard map %s is not one of DE, US, ES, LA, NO, FR and RU or the eight digits of a layout "
                        "this Windows has the file and the letters for; the host's layout decides\n", named_text);
    std::string session_detail, system_detail, windows_detail;
    const char *session = FromSdl(session_detail, preload);
    const char *system = FromSystem("", system_detail);
    const char *installed = preload.empty() ? nullptr : FromWindows(preload[0]);
    // A Windows of another script has no letters for the Russian layout: the
    // next source decides, unless a person named it.
    if (!Usable(session)) session = nullptr;
    if (!Usable(system)) system = nullptr;
    if (!Usable(installed)) installed = nullptr;
    if (!preload.empty()) windows_detail = "Preload " + preload[0];
    return Decide(named, session, session_detail, system, system_detail, installed, windows_detail);
}

// Once per machine, after the registry started and before the application
// is configured; the map is then also the one Windows names.
//
// The host's keyboard decides, until a person chooses another layout in the
// Keyboard applet: "Neo98" in HKCU\Keyboard Layout has the map of the host
// and the list Windows had when the last machine started. A list that is
// another one now is the person's, and it stays for as long as the host has
// the same keyboard.
inline const Choice &Machine(FILE *log = stdout)
{
    if (Decided() < 2)
    {
        UseInstallation();
        const auto preload = WindowsLayoutList();
        Chosen() = Ask(preload);
        Decided() = 2;
        const std::string host = Chosen().map;
        const auto line = [&](const char *who, const std::vector<std::string> &list) {
            std::string text = host + " " + who;
            for (const auto &id : list) text += " " + Lower(id);
            return text;
        };
        std::vector<const char *> own;
        for (const auto &id : preload)
            if (const char *map = FromWindows(id)) own.push_back(map);
        const std::string before = WindowsText("", "Neo98");
        const size_t space = before.find(' '), after = space == std::string::npos ? space : before.find(' ', space + 1);
        const bool named = !strcmp(Chosen().source, "NEO98_KEYMAP");
        bool person = false;
        if (after != std::string::npos && !own.empty() && !named)
        {
            const bool same = line("", preload).substr(host.size() + 1) == before.substr(after);
            person = !same || (before.substr(space + 1, after - space - 1) == "person" && before.substr(0, space) == host);
        }
        const auto layouts = person ? own : Layouts(host.c_str(), preload);
        if (person)
        {
            Chosen().map = layouts[0];
            Chosen().source = "Windows";
            Chosen().detail = "Preload " + preload[0] + ", chosen there";
        }
        // Programs start with the layout of the host's session; without one
        // with the first of Windows.
        const bool first = named || (!person && !strcmp(Chosen().source, "session"));
        Installed() = Joined(layouts, first ? Chosen().map : layouts[0]);
        if (!person)
            for (unsigned i = 0; i < layouts.size(); ++i) Publish(layouts[i], i + 1);
        SetWindowsText("", "Neo98", line(person ? "person" : "host", WindowsLayoutList()));
        fprintf(log, "NEO98 HOST keyboard map %s from %s%s%s\n", Chosen().map, Chosen().source,
                Chosen().detail.empty() ? "" : ": ", Chosen().detail.c_str());
        if (layouts.size() > 1) fprintf(log, "NEO98 HOST keyboard layouts %s\n", Installed().c_str());
        fflush(log);
    }
    return Chosen();
}

// The layout the next key goes by, for src/usb_keys.h: the one of the program
// that has the focus when Windows has several or has changed to another.
inline unsigned Language()
{
    if (!Decided()) { Chosen() = Ask({}); Decided() = 1; }
    return Decided() == 2 && User::OwnKeyboardLayout() ? User::KeyboardLanguage() : Chosen().Language();
}

// The host's keyboard changed to another layout (SDL_KEYMAPCHANGED): with
// several in Windows the program that has the focus follows.
inline void Follow()
{
    std::string detail;
    if (Decided() < 2) return;
    if (const char *map = FromSdl(detail, WindowsLayoutList())) User::RequestKeyboardLanguage(NumbersOf(map).language);
}
} // namespace HostKeymap
