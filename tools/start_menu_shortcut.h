// SPDX-License-Identifier: GPL-2.0-or-later
// The shortcuts the host puts into the accessories group of the Start menu:
// Camera (tools/host_devices/service.h) and Media Center 98
// (tools/host_media/seed.h). English: C:\WINDOWS\Start Menu\Programs\Accessories.
// A Windows in another language names these folders itself: HKCU
// ...\Explorer\Shell Folders, Programs, holds the path of the programs folder,
// and HKLM ...\CurrentVersion, SM_AccessoriesName, the name of its accessories
// group. `place` is the group and the file below it, "Multimedia\Camera.lnk".
// tools/test_start_menu_shortcut.py.
#pragma once
#include "../src/files.h"
#include "../src/registry.h"
#include <cstring>
#include <string>
#include <vector>
namespace StartMenuShortcut
{
inline constexpr char EnglishPrograms[] = "C:\\WINDOWS\\Start Menu\\Programs";
// The shortcuts still to come, each a value with the name of its file.
inline constexpr char Waiting[] = "Software\\NEO98\\StartMenu";
inline std::string English(const std::string &place) { return std::string(EnglishPrograms) + "\\Accessories\\" + place; }
inline bool Same(const std::string &a, const char *b)
{
    const auto fold = [](char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; };
    if (a.size() != strlen(b)) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (fold(a[i]) != fold(b[i])) return false;
    return true;
}
inline bool Exists(const std::string &path)
{
    unsigned node = 0;
    return !Files::System().Lookup(path.c_str(), node);
}
inline std::string Text(unsigned root, const char *path, const char *name)
{
    auto &store = Registry::System();
    unsigned key = 0;
    bool created = false;
    const Registry::Value *value = nullptr;
    if (store.Open(store.roots[root], path, false, key, created) || store.Query(key, name, value) || !value ||
        value->type != 1 || !value->data)
        return {};
    const auto *text = reinterpret_cast<const char *>(value->data);
    size_t size = 0;
    while (size < value->size && text[size]) ++size;
    return std::string(text, size);
}
// Empty while this Windows has not named its folders yet, and for a programs
// folder that is not two folders below C:\WINDOWS (a user profile): the
// relative path in the shortcut climbs five folders (tools/build_host_devices.py).
inline std::string Target(const std::string &place)
{
    std::string programs = Text(1, "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders", "Programs");
    std::string accessories = Text(2, "Software\\Microsoft\\Windows\\CurrentVersion", "SM_AccessoriesName");
    while (!programs.empty() && programs.back() == '\\') programs.pop_back();
    if (accessories.find_first_of("\\/:*?\"<>|") != std::string::npos) accessories.clear();
    static constexpr char windows[] = "C:\\WINDOWS\\";
    const size_t base = sizeof windows - 1, menu = programs.find('\\', base);
    const bool fits = programs.size() > base && Same(programs.substr(0, base), windows) && menu != std::string::npos &&
                      menu > base && programs.find('\\', menu + 1) == std::string::npos;
    if (!fits) return Exists(EnglishPrograms) ? English(place) : "";
    if (Same(programs, EnglishPrograms) && (accessories.empty() || Same(accessories, "Accessories"))) return English(place);
    if (accessories.empty()) return {};
    const std::string target = programs + "\\" + accessories + "\\" + place;
    return target.size() < 260 ? target : std::string();
}
// The folders on the way to the shortcut. Setup may have another name for the
// group, or the user may have removed it: an installer creates its own.
inline bool MakeFolders(const std::string &path)
{
    for (size_t end = path.find('\\', 3); end != std::string::npos; end = path.find('\\', end + 1))
    {
        const auto error = Files::System().MakeDirectory(path.substr(0, end).c_str());
        if (error && error != 183) return false;
    }
    return true;
}
// Earlier versions put the shortcut into the English folders on every
// Windows. It moves as it is, with what the user changed in it, and the
// folders it leaves go when nothing else is in them: Remove refuses a folder
// with anything in it.
inline void MoveEnglish(const std::string &english, const std::string &target)
{
    if (!Exists(english) || Exists(target) || !MakeFolders(target) ||
        Files::System().Rename(english.c_str(), target.c_str())) return;
    std::string folder = english;
    for (unsigned i = 0; i < 4; ++i)
    {
        folder.resize(folder.rfind('\\'));
        if (Files::System().Remove(folder.c_str(), true)) return;
    }
}
inline bool Waits(const std::string &place)
{
    auto &store = Registry::System();
    unsigned key = 0;
    bool created = false;
    const Registry::Value *value = nullptr;
    return !store.Open(store.roots[2], Waiting, false, key, created) &&
           !store.Query(key, place.substr(place.rfind('\\') + 1).c_str(), value);
}
inline void SetWaits(const std::string &place, bool waits)
{
    auto &store = Registry::System();
    unsigned key = 0;
    bool created = false;
    if (store.Open(store.roots[2], Waiting, waits, key, created)) return;
    const std::string name = place.substr(place.rfind('\\') + 1);
    const unsigned one = 1;
    if (waits) store.Set(key, name.c_str(), 4, &one, sizeof one);
    else store.DeleteValue(key, name.c_str());
}
// The shortcut comes once, with the program (`fresh`), as Setup leaves one: a
// shortcut the user deleted stays deleted. When Windows has not named its
// folders by then, the registry notes that the shortcut is still to come, and
// a later call puts it there. False when its folders cannot be made.
inline bool Update(const std::string &place, const std::vector<unsigned char> &link, bool fresh)
{
    const std::string target = Target(place), english = English(place);
    if (!target.empty() && !Same(target, english.c_str())) MoveEnglish(english, target);
    const bool waits = Waits(place);
    if (!fresh && !waits) return true;
    if (target.empty())
    {
        if (!waits) SetWaits(place, true);
        return true;
    }
    if (!Exists(target))
    {
        if (!MakeFolders(target)) return false;
        if (Files::System().Seed(target.c_str(), link.data(), unsigned(link.size()))) return true;
    }
    if (waits) SetWaits(place, false);
    return true;
}
}
