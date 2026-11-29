// SPDX-License-Identifier: GPL-2.0-or-later
// tools/host_keymap.h: the names of layouts, the system's files and the order
// in which the host decides its keyboard map. tools/test_host_keymap.py.
#include "host_keymap.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>

static unsigned failures = 0;
static void Check(bool okay, const char *what)
{
    if (!okay) { printf("FAIL %s\n", what); ++failures; }
}
static bool Is(const char *got, const char *expected)
{
    return (!got && !expected) || (got && expected && !strcmp(got, expected));
}
static void Write(const std::string &path, const char *text)
{
    for (size_t at = path.find('/', 1); at != std::string::npos; at = path.find('/', at + 1))
        mkdir(path.substr(0, at).c_str(), 0755);
    FILE *file = fopen(path.c_str(), "wb");
    if (!file) { printf("FAIL cannot write %s\n", path.c_str()); exit(1); }
    fputs(text, file);
    fclose(file);
}

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: test-host-keymap FOLDER\n"); return 2; }
    const std::string folder = argv[1];
    using namespace HostKeymap;

    Check(Is(Named("DE"), "DE") && Is(Named("us"), "US") && Is(Named(" De "), "DE"), "NEO98_KEYMAP names in either case");
    Check(Is(Named("FR"), nullptr) && Is(Named(""), nullptr) && Is(Named(nullptr), nullptr), "other names are none");

    Check(Is(FromXkb("de"), "DE") && Is(FromXkb("at"), "DE") && Is(FromXkb("at,us"), "DE"), "German and Austrian XKB");
    Check(Is(FromXkb("us"), "US") && Is(FromXkb("us,de"), "US"), "US XKB, the first layout counts");
    Check(Is(FromXkb("de", "nodeadkeys"), "DE") && Is(FromXkb("us", "intl"), "US"), "dead-key variants keep the layout");
    Check(Is(FromXkb("de", "neo"), nullptr) && Is(FromXkb("us", "dvorak"), nullptr), "other variants are none");
    Check(Is(FromXkb("ch"), nullptr) && Is(FromXkb("fr"), nullptr) && Is(FromXkb(""), nullptr), "other layouts are none");

    Check(Is(FromConsole("de-latin1-nodeadkeys"), "DE") && Is(FromConsole("at"), "DE") && Is(FromConsole("us"), "US"),
          "console keymaps");
    Check(Is(FromConsole("de_CH-latin1"), nullptr) && Is(FromConsole("fr"), nullptr), "Swiss and French console keymaps");

    Check(Is(FromWindows("00000407"), "DE") && Is(FromWindows("00000409"), "US"), "Windows layout names");
    Check(Is(FromWindows("00010407"), nullptr) && Is(FromWindows("0000040C"), nullptr), "other Windows layouts");
    Check(!strcmp(WindowsId("DE"), "00000407") && !strcmp(WindowsId("US"), "00000409"), "Windows names of the maps");

    Check(Is(FromKeys('z', 0xdf, 0xf6), "DE") && Is(FromKeys('y', '-', ';'), "US"), "the keys of a session");
    Check(Is(FromKeys('z', '\'', 0xf6), nullptr) && Is(FromKeys('y', ')', 'm'), nullptr), "Swiss and French keys");

    Check(Field("A=1\nXKBLAYOUT=\"at\"\nXKBVARIANT=\"\"\n", "XKBLAYOUT") == "at", "a quoted field");
    Check(Field("KEYMAP=de-latin1\n", "KEYMAP") == "de-latin1" && Field("XKBLAYOUTS=x\n", "XKBLAYOUT").empty(), "a plain field");
    Check(XorgOption("Section \"InputClass\"\n        Option \"XkbLayout\" \"de\"\n        Option \"XkbVariant\" \"nodeadkeys\"\nEndSection\n",
                     "XkbLayout") == "de", "an xorg.conf option");

    std::string detail;
    const std::string debian = folder + "/debian", xorg = folder + "/xorg", console = folder + "/console",
                      keymap = folder + "/keymap", empty = folder + "/empty";
    Write(debian + "/etc/default/keyboard", "XKBMODEL=\"pc105\"\nXKBLAYOUT=\"at\"\nXKBVARIANT=\"\"\n");
    Write(debian + "/etc/vconsole.conf", "KEYMAP=us\n");
    Check(Is(FromSystem(debian, detail), "DE") && detail == "/etc/default/keyboard at", "Debian's file comes first");
    Write(xorg + "/etc/X11/xorg.conf.d/00-keyboard.conf",
          "Section \"InputClass\"\n        Identifier \"system-keyboard\"\n        Option \"XkbLayout\" \"us,de\"\nEndSection\n");
    Check(Is(FromSystem(xorg, detail), "US") && detail == "/etc/X11/xorg.conf.d/00-keyboard.conf us,de", "localectl's X11 file");
    Write(console + "/etc/vconsole.conf", "XKBLAYOUT=de\nXKBVARIANT=neo\n");
    Check(Is(FromSystem(console, detail), nullptr) && detail == "/etc/vconsole.conf de", "vconsole's XKB layout with its variant");
    Write(keymap + "/etc/vconsole.conf", "KEYMAP=de-latin1-nodeadkeys\n");
    Check(Is(FromSystem(keymap, detail), "DE"), "vconsole's console keymap");
    mkdir(empty.c_str(), 0755);
    Check(Is(FromSystem(empty, detail), nullptr) && detail.empty(), "no files");

    Choice c = Decide("US", "DE", "x11", "DE", "", "DE", "");
    Check(!strcmp(c.map, "US") && !strcmp(c.source, "NEO98_KEYMAP"), "the named map wins");
    c = Decide(nullptr, "DE", "x11 keys", "US", "sys", "US", "win");
    Check(!strcmp(c.map, "DE") && !strcmp(c.source, "session") && c.detail == "x11 keys", "the session before the system");
    c = Decide(nullptr, nullptr, "x11 keys 7a 27 f6", "DE", "/etc/default/keyboard de", "US", "Preload 00000409");
    Check(!strcmp(c.map, "DE") && !strcmp(c.source, "system"), "the system when the session's layout is neither");
    c = Decide(nullptr, nullptr, "", nullptr, "/etc/default/keyboard fr", "DE", "Preload 00000407");
    Check(!strcmp(c.map, "DE") && !strcmp(c.source, "Windows"), "Windows' layout after the host's");
    c = Decide(nullptr, nullptr, "", nullptr, "/etc/default/keyboard fr", nullptr, "Preload 0000040c");
    Check(!strcmp(c.map, "US") && !strcmp(c.source, "default") && c.detail == "/etc/default/keyboard fr; Preload 0000040c",
          "US English at last");
    Check(Decide(nullptr, "DE", "", nullptr, "", nullptr, "").German() && !Decide(nullptr, "US", "", nullptr, "", nullptr, "").German(),
          "German()");

    if (failures) { printf("HOST KEYMAP FAIL %u\n", failures); return 1; }
    printf("HOST KEYMAP PASS\n");
    return 0;
}
