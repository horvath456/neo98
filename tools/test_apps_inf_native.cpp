// SPDX-License-Identifier: GPL-2.0-or-later
// The programs of APPS.INF: titles with comments, commas and semicolons.
// Run by tools/test_apps_inf_native.py.
#include "../src/win98_apps_inf.h"
#include <cstdio>
#include <cstring>

static int failures = 0;

static void Check(const char *what, const char *got, const char *wanted)
{
    if (!std::strcmp(got, wanted)) return;
    std::printf("FAIL %s: \"%s\" instead of \"%s\"\n", what, got, wanted);
    ++failures;
}

int main()
{
    // The first two lines of [Strings] are those of the Spanish and of the
    // English Windows 98 SE.
    static const char text[] =
        "[PIF95]\r\n"
        "COMMAND.COM=%COMMAND.COM%,pifmgr.dll,0,1,COMMAND.COM\r\n"
        "EDIT.COM=%EDIT.COM%,pifmgr.dll,12,1,EDIT.COM,ATTRIB.EXE,1\r\n"
        "GAME.EXE=%GAME%,,3,,GAME.EXE ; the one with the sound\r\n"
        "TWO.EXE=%TWO%\r\n"
        "BARE.EXE=%BARE%\r\n"
        "[Strings]\r\n"
        "COMMAND.COM = \"MS-DOS\"\t; Keep like this. Bug #3323. (t-hlopez)\r\n"
        "EDIT.COM=\"MS-DOS Editor\"\r\n"
        "; GAME=\"not this one\"\r\n"
        "GAME=\"Ready, steady; go\" ; a \"title\"\r\n"
        "TWO=\"\"\r\n"
        "BARE=No quotes ;comment\r\n";
    auto find = [&](const char *name) {
        Win98AppsInf::Entry entry = {};
        if (!Win98AppsInf::Find(text, sizeof text - 1, name, [](const char *) { return true; }, entry))
            std::snprintf(entry.title, sizeof entry.title, "(not found)");
        return entry;
    };
    const auto command = find("command.com");
    Check("COMMAND.COM", command.title, "MS-DOS");
    Check("icon file of COMMAND.COM", command.icon_file, "pifmgr.dll");
    const auto edit = find("EDIT.COM");
    Check("EDIT.COM", edit.title, "MS-DOS Editor");
    Check("other file of EDIT.COM", edit.other_file, "ATTRIB.EXE");
    const auto game = find("GAME.EXE");
    Check("GAME.EXE", game.title, "Ready, steady; go");
    Check("section of GAME.EXE", game.section, "GAME.EXE");
    Check("TWO.EXE", find("TWO.EXE").title, "");
    Check("BARE.EXE", find("BARE.EXE").title, "No quotes");
    Check("NONE.EXE", find("NONE.EXE").title, "(not found)");
    if (!failures) std::printf("APPS.INF: all passed\n");
    return failures != 0;
}
