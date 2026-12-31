// SPDX-License-Identifier: GPL-2.0-or-later
// The keyboard map of the running machine (tools/host_keymap.h decides): the
// layout of the session from SDL, the system's keyboard, the layout Windows
// has installed. Machine() decides once, after HostRegistry::Start and with
// SDL's video started where the host has a window; every place of the host
// that turns keys into Windows keys asks Language() afterwards, so they all use
// the one map. docs/KEYBOARD-MAP.md.
#pragma once
#include "host_keymap.h"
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
// The layout of the session as SDL keeps it: on X11 and Wayland the XKB
// keymap of the session with its active group, on macOS the current input
// source. A driver with no keyboard of its own (dummy, offscreen) and a host
// without a window (the console host starts SDL for sound only) say nothing.
inline const char *FromSdl(std::string &detail)
{
    detail.clear();
#ifndef NEO98_KEYMAP_FROM_SDL
    return nullptr;
#else
    if (!SDL_WasInit(SDL_INIT_VIDEO)) return nullptr;
    const char *driver = SDL_GetCurrentVideoDriver();
    if (!driver || !strcmp(driver, "dummy") || !strcmp(driver, "offscreen") || !strcmp(driver, "evdev")) return nullptr;
    const unsigned right_of_t = unsigned(SDL_GetKeyFromScancode(SDL_SCANCODE_Y));
    const unsigned right_of_zero = unsigned(SDL_GetKeyFromScancode(SDL_SCANCODE_MINUS));
    const unsigned right_of_l = unsigned(SDL_GetKeyFromScancode(SDL_SCANCODE_SEMICOLON));
    const unsigned left_of_backspace = unsigned(SDL_GetKeyFromScancode(SDL_SCANCODE_EQUALS));
    const unsigned left_of_return = unsigned(SDL_GetKeyFromScancode(SDL_SCANCODE_BACKSLASH));
    char text[96];
    snprintf(text, sizeof text, "%s keys %x %x %x %x %x", driver, right_of_t, right_of_zero, right_of_l, left_of_backspace, left_of_return);
    detail = text;
    return FromKeys(right_of_t, right_of_zero, right_of_l, left_of_backspace, left_of_return);
#endif
}

// HKCU\Keyboard Layout\Preload\1, the layout Windows starts its session with
// (Setup and the Keyboard applet write it: MULTILNG.INF, KeyReg_GR and
// KeyReg_US). HKCU is HKEY_USERS\.Default in the registry of the runtime.
inline std::string WindowsLayout(unsigned number = 1)
{
    if (Registry::SystemInitializationError()) return "";
    auto &store = Registry::System();
    unsigned key = 0;
    bool created = false;
    if (store.Open(store.roots[1], ("Keyboard Layout\\Preload\\" + std::to_string(number)).c_str(), false, key, created)) return "";
    const Registry::Value *value = nullptr;
    if (store.Query(key, "", value) || !value || value->type != 1 || !value->data) return "";
    return std::string(reinterpret_cast<const char *>(value->data), strnlen(reinterpret_cast<const char *>(value->data), value->size));
}

// The machine runs with the layouts the host decided, and Windows names them
// where its programs and the Keyboard applet read them.
inline bool Publish(const char *map, unsigned number = 1)
{
    if (Registry::SystemInitializationError()) return false;
    const char *id = WindowsId(map);
    if (Lower(WindowsLayout(number)) == Lower(id)) return true;
    auto &store = Registry::System();
    unsigned key = 0;
    bool created = false;
    if (store.Open(store.roots[1], ("Keyboard Layout\\Preload\\" + std::to_string(number)).c_str(), true, key, created)) return false;
    return !store.Set(key, "", 1, id, unsigned(strlen(id)) + 1);
}

inline Choice &Chosen()
{
    static Choice choice;
    return choice;
}

// The layouts of the machine as ConfigureKeyboardLayout takes them, "DE" or
// "RU,US".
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

inline Choice Ask(bool registry)
{
    const char *named_text = getenv("NEO98_KEYMAP");
    const char *named = Named(named_text);
    if (named_text && *named_text && !named)
        fprintf(stderr, "NEO98 HOST keyboard map %s is not one of DE, US, ES, LA, NO, FR and RU; the host's layout decides\n", named_text);
    std::string session_detail, system_detail, windows_detail;
    const char *session = FromSdl(session_detail);
    const char *system = FromSystem("", system_detail);
    std::string installed = registry ? WindowsLayout() : "";
    // A Windows of another script has no letters for the Russian layout: the
    // next source decides, unless a person named it.
    if (Win98CodePages::session.ansi->number != 1251)
    {
        if (session && !strcmp(session, "RU")) session = nullptr;
        if (system && !strcmp(system, "RU")) system = nullptr;
        if (Lower(installed) == "00000419") installed.clear();
    }
    if (!installed.empty()) windows_detail = "Preload " + installed;
    return Decide(named, session, session_detail, system, system_detail, FromWindows(installed), windows_detail);
}

// Once per machine, after the registry started and before the application
// is configured; the map is then also the one Windows names.
inline const Choice &Machine(FILE *log = stdout)
{
    if (Decided() < 2)
    {
        Chosen() = Ask(true);
        Decided() = 2;
        std::vector<std::string> preload;
        for (unsigned number = 1; number <= 9; ++number)
        {
            preload.push_back(WindowsLayout(number));
            if (preload.back().empty()) { preload.pop_back(); break; }
        }
        if (Win98CodePages::session.ansi->number != 1251 && strcmp(Chosen().map, "RU")) preload.clear();
        const auto layouts = Layouts(Chosen().map, preload);
        // Programs start with the layout of the host's session; without one
        // with the first of Windows.
        const bool named = !strcmp(Chosen().source, "session") || !strcmp(Chosen().source, "NEO98_KEYMAP");
        Installed() = Joined(layouts, named ? Chosen().map : layouts[0]);
        for (unsigned i = 0; i < layouts.size(); ++i) Publish(layouts[i], i + 1);
        fprintf(log, "NEO98 HOST keyboard map %s from %s%s%s\n", Chosen().map, Chosen().source,
                Chosen().detail.empty() ? "" : ": ", Chosen().detail.c_str());
        fflush(log);
    }
    if (Installed().size() == 2) Publish(Chosen().map);
    return Chosen();
}

// The language of the layout the next key goes by. With several it is the one
// of the program that has the focus.
inline unsigned Language()
{
    if (!Decided()) { Chosen() = Ask(false); Decided() = 1; }
    return Installed().size() > 2 ? User::KeyboardLanguage() : Chosen().Language();
}

// The host's keyboard changed to another layout (SDL_KEYMAPCHANGED): with
// several in Windows the program that has the focus follows.
inline void Follow()
{
    std::string detail;
    if (Decided() < 2 || Installed().size() <= 2) return;
    if (const char *map = FromSdl(detail)) User::RequestKeyboardLanguage(unsigned(strtoul(WindowsId(map), nullptr, 16)));
}
} // namespace HostKeymap
