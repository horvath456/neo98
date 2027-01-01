// SPDX-License-Identifier: GPL-2.0-or-later
// The steps of one case of tools/test_start_menu_shortcut.py: DRIVE LINK PLACE
// PROGRAM STEP..., with DRIVE as C:, LINK as the shortcut file of the host,
// PLACE as its group and name, and PROGRAM as what it opens in C:\WINDOWS.
//   programs=PATH, accessories=NAME   what Windows writes into its registry
//   fresh, known                      the host seeds; PROGRAM is new, or was there
//   remove=PATH                       the user deletes a file
//   link=PATH                         PATH is a shortcut that finds PROGRAM
#include "start_menu_shortcut.h"
#include "host_volume.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

static bool Write(unsigned root, const char *path, const char *name, const std::string &text)
{
    auto &store = Registry::System();
    unsigned key = 0;
    bool created = false;
    return !store.Open(store.roots[root], path, true, key, created) &&
           !store.Set(key, name, 1, text.c_str(), unsigned(text.size()) + 1);
}
// The relative path in the shortcut, from the folder of the shortcut.
static bool Finds(const std::string &path, const std::string &program)
{
    unsigned node = 0;
    if (Files::System().Lookup(path.c_str(), node) || Files::System().Materialize(node)) return false;
    const auto *bytes = Files::System().Bytes(node);
    const std::string link(reinterpret_cast<const char *>(bytes), Files::System().Get(node)->size);
    size_t at = link.find("..\\");
    if (at == std::string::npos) return false;
    std::string folder = path.substr(0, path.rfind('\\'));
    for (; !link.compare(at, 3, "..\\"); at += 3)
    {
        if (folder.find('\\') == std::string::npos) return false;
        folder.resize(folder.rfind('\\'));
    }
    return folder == "C:" && !link.compare(at, program.size(), program);
}
int main(int argc, char **argv)
{
    HostVolume::Drive drive;
    if (argc < 5 || !drive.Open(argv[1], true, "NEO98")) return 2;
    Volume::Mount('C', &drive, Volume::Fixed, true);
    std::ifstream input(argv[2], std::ios::binary);
    const std::vector<unsigned char> link{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    for (int i = 5; i < argc; ++i)
    {
        const std::string step = argv[i], value = step.substr(step.find('=') + 1);
        bool good = false;
        if (!step.compare(0, 9, "programs="))
            good = Write(1, "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders", "Programs", value);
        else if (!step.compare(0, 12, "accessories="))
            good = Write(2, "Software\\Microsoft\\Windows\\CurrentVersion", "SM_AccessoriesName", value);
        else if (step == "fresh" || step == "known")
            good = StartMenuShortcut::Update(argv[3], link, step == "fresh");
        else if (!step.compare(0, 7, "remove="))
            good = !Files::System().Remove(value.c_str(), false);
        else if (!step.compare(0, 5, "link="))
            good = Finds(value, std::string("WINDOWS\\") + argv[4]);
        if (!good) { printf("FAIL step %d: %s\n", i - 4, argv[i]); return 1; }
    }
    Files::System().Flush();
    return 0;
}
