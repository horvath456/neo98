// SPDX-License-Identifier: GPL-2.0-or-later
// tools/host_keymap.h: the names of layouts, the system's files and the order
// in which the host decides its keyboard map. tools/test_host_keymap.py.
#include "host_keymap.h"
#include "../src/usb_keys.h"
#include "../src/win98_keyboard_layouts.h"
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

// What a physical key types: usb_keys.h, then the layout's table. A dead key
// waits for `next`.
static unsigned Types(unsigned language, unsigned usage, unsigned modifiers = 0, unsigned next = 0, bool caps = false)
{
    using namespace Win98KeyboardTranslate;
    Pending pending;
    unsigned char state[256] = {}, out[2] = {};
    if (caps) state[0x14] = 1;
    state[0x90] = 1; // num lock, as UsbKeys::Map gets it
    if (modifiers & ModifierShift) state[0x10] = 0x80;
    if (modifiers & ModifierControl) state[0x11] = 0x80;
    if (modifiers & ModifierAlt) state[0x12] = 0x80;
    auto key = UsbKeys::Map(usage, language, true);
    int count = ToAscii(*FindLayout(language), pending, key.vk, key.scan, state, 0, out);
    if (count < 0 && next)
    {
        const unsigned char plain[256] = {};
        key = UsbKeys::Map(next, language, true);
        count = ToAscii(*FindLayout(language), pending, key.vk, key.scan, plain, 0, out);
    }
    return count == 1 ? out[0] : 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: test-host-keymap FOLDER\n"); return 2; }
    const std::string folder = argv[1];
    using namespace HostKeymap;

    Check(Is(Named("DE"), "DE") && Is(Named("us"), "US") && Is(Named(" De "), "DE"), "NEO98_KEYMAP names in either case");
    Check(Is(Named("BE"), nullptr) && Is(Named(""), nullptr) && Is(Named(nullptr), nullptr), "other names are none");

    Check(Is(FromXkb("de"), "DE") && Is(FromXkb("at"), "DE") && Is(FromXkb("at,us"), "DE"), "German and Austrian XKB");
    Check(Is(FromXkb("us"), "US") && Is(FromXkb("us,de"), "US"), "US XKB, the first layout counts");
    Check(Is(Named("es"), "ES") && Is(Named("LA"), "LA") && Is(FromXkb("es"), "ES") && Is(FromXkb("latam,us"), "LA"),
          "Spanish and Latin American names");
    Check(Is(FromXkb("es", "dvorak"), nullptr) && Is(FromConsole("es"), "ES") && Is(FromConsole("la-latin1"), "LA"),
          "Spanish and Latin American console keymaps");
    Check(Is(FromWindows("0000040A"), "ES") && Is(FromWindows("0000080a"), "LA") &&
          !strcmp(WindowsId("ES"), "0000040A") && !strcmp(WindowsId("LA"), "0000080A"), "Spanish Windows names");
    Check(Is(FromKeys('y', '\'', 0xf1, 0xbf, 0), "LA") && Is(FromKeys('y', '\'', 0xf1, 0xa1, 0), "ES") &&
          Is(FromKeys('y', '\'', 0xf1, '=', 0), nullptr), "the keys of a Spanish session");
    {
        using namespace Win98KeyboardTranslate;
        const unsigned altgr = ModifierControl | ModifierAlt;
        for (const unsigned language : {0x40au, 0x80au})
        {
            Check(Types(language, 0x33) == 0xf1 && Types(language, 0x33, ModifierShift) == 0xd1, "n tilde");
            Check(Types(language, 0x1c) == 'y' && Types(language, 0x1d) == 'z', "Y and Z stay");
            Check(Types(language, 0x2d) == '\'' && Types(language, 0x2d, ModifierShift) == '?', "the key right of 0");
        }
        Check(Types(0x80a, 0x2e) == 0xbf && Types(0x80a, 0x2f, 0, 0x04) == 0xe1 &&
              Types(0x80a, 0x2f, ModifierShift, 0x18) == 0xfc && Types(0x80a, 0x14, altgr) == '@', "KBDLA");
        Check(Types(0x40a, 0x2e) == 0xa1 && Types(0x40a, 0x34, 0, 0x04) == 0xe1 &&
              Types(0x40a, 0x34, ModifierShift, 0x18) == 0xfc && Types(0x40a, 0x1f, altgr) == '@' &&
              Types(0x40a, 0x31) == 0xe7, "KBDSP");
        Check(Types(0x407, 0x1c) == 'z' && Types(0x407, 0x33) == 0xf6 && Types(0x409, 0x33) == ';', "KBDGR and KBDUS");
    }
    Check(Is(Named(" no "), "NO") && Is(FromXkb("no,us", "nodeadkeys,"), "NO") &&
          !FromXkb("no", "dvorak") && Is(FromConsole("no-latin1"), "NO"), "Norwegian host names");
    Check(Is(FromWindows("00000414"), "NO") && !strcmp(WindowsId("NO"), "00000414") &&
          Decide(nullptr, nullptr, "", nullptr, "", FromWindows("00000414"), "").Language() == 0x414,
          "Norwegian Preload and session language");
    Check(Is(FromKeys('y', '+', 0xf8, '\\', 0), "NO") && !FromKeys('y', '+', 0xe6, 0xb4, 0) &&
          !FromKeys('y', '+', 0xf6, 0xb4, 0), "Norwegian, not Danish or Swedish");
    {
        using namespace Win98KeyboardTranslate;
        const unsigned no = 0x414, shift = ModifierShift, altgr = ModifierControl | ModifierAlt;
        const auto *layout = FindLayout(no);
        Check(layout, "Norwegian layout");
        if (layout)
        {
            Check(Types(no, 0x34) == 0xe6 && Types(no, 0x33) == 0xf8 && Types(no, 0x2f) == 0xe5, "ae, o stroke, a ring");
            Check(Types(no, 0x34, shift) == 0xc6 && Types(no, 0x33, 0, 0, true) == 0xd8 &&
                  Types(no, 0x2f, shift, 0, true) == 0xe5 && Types(no, 0x1e, 0, 0, true) == '1', "Norwegian caps");
            Check(Types(no, 0x35) == '|' && Types(no, 0x2e) == '\\' && Types(no, 0x64) == '<' &&
                  Types(no, 0x2d) == '+' && Types(no, 0x63) == ',', "Norwegian punctuation and decimal comma");
            Check(Types(no, 0x1f, altgr) == '@' && Types(no, 0x24, altgr) == '{' && Types(no, 0x25, altgr) == '[' &&
                  Types(no, 0x26, altgr) == ']' && Types(no, 0x27, altgr) == '}' && Types(no, 0x08, altgr) == 0x80,
                  "Norwegian AltGr");
            Check(Types(no, 0x2e, altgr, 8) == 0xe9 && Types(no, 0x2e, shift, 4) == 0xe0 &&
                  Types(no, 0x30, 0, 0x18) == 0xfc && Types(no, 0x30, shift, 0x12) == 0xf4 &&
                  Types(no, 0x30, altgr, 0x11) == 0xf1 && Types(no, 0x30, altgr, 0x2c) == '~', "Norwegian dead keys");
            Check(VkKeyScan(*layout, 0xc5) == 0x1dd && VkKeyScan(*layout, '@') == 0x632 &&
                  UsbKeys::Map(0x2f, no, true).scan == 0x1a, "Norwegian reverse mapping and scan code");
        }
    }
    Check(Is(Named("fr"), "FR") && Is(FromXkb("fr"), "FR") && Is(FromXkb("fr,us", "oss_latin9,"), "FR") &&
          Is(FromXkb("fr", "mac"), "FR") && !FromXkb("fr", "bepo") && !FromXkb("fr", "afnor") && !FromXkb("de", "oss") &&
          Is(FromConsole("fr-latin9"), "FR") && !FromConsole("fr-bepo-latin9"), "French host names");
    Check(Is(FromWindows("0000040C"), "FR") && !strcmp(WindowsId("FR"), "0000040C") &&
          Decide(nullptr, "FR", "", nullptr, "", nullptr, "").Language() == 0x40c, "French Preload and session language");
    Check(Is(FromKeys('y', ')', 'm', '=', '*'), "FR") && Is(FromKeys('y', ')', 'm', '-', '`'), "FR"),
          "the keys of a French session on a PC and on a Mac");
    {
        using namespace Win98KeyboardTranslate;
        const unsigned fr = 0x40c, shift = ModifierShift, altgr = ModifierControl | ModifierAlt;
        const auto *layout = FindLayout(fr);
        Check(layout, "French layout");
        if (layout)
        {
            Check(Types(fr, 0x04) == 'q' && Types(fr, 0x14) == 'a' && Types(fr, 0x1a) == 'z' && Types(fr, 0x1d) == 'w' &&
                  Types(fr, 0x33) == 'm' && Types(fr, 0x10) == ',' && Types(fr, 0x10, shift) == '?', "French letters");
            Check(Types(fr, 0x1e) == '&' && Types(fr, 0x1f) == 0xe9 && Types(fr, 0x24) == 0xe8 && Types(fr, 0x26) == 0xe7 &&
                  Types(fr, 0x27) == 0xe0 && Types(fr, 0x27, shift) == '0' && Types(fr, 0x34) == 0xf9, "French digits and accents");
            Check(Types(fr, 0x2d) == ')' && Types(fr, 0x2e) == '=' && Types(fr, 0x30) == '$' && Types(fr, 0x32) == '*' &&
                  Types(fr, 0x35) == 0xb2 && Types(fr, 0x36) == ';' && Types(fr, 0x37) == ':' && Types(fr, 0x38) == '!' &&
                  Types(fr, 0x64) == '<' && Types(fr, 0x63) == '.', "French punctuation");
            // Caps lock is a shift lock for every key, and SHIFT does not take it back.
            Check(Types(fr, 0x1f, 0, 0, true) == '2' && Types(fr, 0x04, 0, 0, true) == 'Q' &&
                  Types(fr, 0x04, shift, 0, true) == 'Q' && Types(fr, 0x59, 0, 0, true) == '1', "French caps");
            Check(Types(fr, 0x27, altgr) == '@' && Types(fr, 0x22, altgr) == '[' && Types(fr, 0x25, altgr) == '\\' &&
                  Types(fr, 0x26, altgr) == '^' && Types(fr, 0x08, altgr) == 0x80, "French AltGr");
            // The grave accent of AltGr+7 waits; the circumflex of AltGr+9 above does not.
            Check(Types(fr, 0x2f, 0, 0x08) == 0xea && Types(fr, 0x2f, shift, 0x0c) == 0xef &&
                  Types(fr, 0x24, altgr, 0x14) == 0xe0 && Types(fr, 0x1f, altgr, 0x11) == 0xf1 &&
                  Types(fr, 0x2f, 0, 0x2c) == '^', "French dead keys");
            Check(VkKeyScan(*layout, '1') == 0x131 && VkKeyScan(*layout, '@') == 0x630 && VkKeyScan(*layout, 0xe9) == 0x32 &&
                  UsbKeys::Map(0x33, fr, true).scan == 0x27 && UsbKeys::Map(0x10, fr, true).scan == 0x32,
                  "French reverse mapping and scan codes");
        }
    }
    Check(Is(Named("ru"), "RU") && Is(FromXkb("ru"), "RU") && Is(FromXkb("ru,us", ","), "RU") && Is(FromXkb("us,ru"), "US") &&
          !FromXkb("ru", "phonetic") && Is(FromConsole("ru"), "RU"), "Russian host names");
    Check(Is(FromWindows("00000419"), "RU") && !strcmp(WindowsId("RU"), "00000419") &&
          Decide(nullptr, "RU", "", nullptr, "", nullptr, "").Language() == 0x419, "Russian Preload and session language");
    {
        using namespace Win98KeyboardTranslate;
        const unsigned ru = 0x419, shift = ModifierShift;
        const auto *layout = FindLayout(ru);
        Check(layout, "Russian layout");
        if (layout)
        {
            Check(Types(ru, 0x14) == 0xe9 && Types(ru, 0x04) == 0xf4 && Types(ru, 0x1d) == 0xff && Types(ru, 0x30) == 0xfa &&
                  Types(ru, 0x34) == 0xfd && Types(ru, 0x37) == 0xfe && Types(ru, 0x35) == 0xb8, "Russian letters");
            Check(Types(ru, 0x14, shift) == 0xc9 && Types(ru, 0x14, 0, 0, true) == 0xc9 && Types(ru, 0x14, shift, 0, true) == 0xe9 &&
                  Types(ru, 0x35, shift) == 0xa8, "Russian capitals");
            Check(Types(ru, 0x38) == '.' && Types(ru, 0x38, shift) == ',' && Types(ru, 0x1f, shift) == '"' &&
                  Types(ru, 0x20, shift) == 0xb9 && Types(ru, 0x21, shift) == ';' && Types(ru, 0x23, shift) == ':' &&
                  Types(ru, 0x24, shift) == '?' && Types(ru, 0x31) == '\\' && Types(ru, 0x31, shift) == '/' &&
                  Types(ru, 0x63) == ',', "Russian punctuation and decimal comma");
            Check(VkKeyScan(*layout, 0xf4) == 0x41 && VkKeyScan(*layout, 0xd4) == 0x141 && VkKeyScan(*layout, 'a') == 0xffff,
                  "Russian reverse mapping");
        }
    }
    {
        // Only a machine with a Russian layout has several.
        const auto are = [](const std::vector<const char *> &got, const char *wanted) { return Joined(got, got[0]) == wanted; };
        Check(are(Layouts("DE", {"00000407"}), "DE") && are(Layouts("US", {"00000407", "00000409"}), "US") &&
              are(Layouts("FR", {}), "FR"), "one layout for a Western machine");
        Check(are(Layouts("US", {"00000419", "00000409"}), "RU,US") && are(Layouts("RU", {"00000419", "00000409"}), "RU,US"),
              "the two layouts of a Russian installation");
        Check(are(Layouts("DE", {"00000419", "00000409"}), "RU,DE") && are(Layouts("RU", {"00000407"}), "RU,DE") &&
              are(Layouts("RU", {}), "RU,US") && are(Layouts("US", {"00000419"}), "RU,US"), "the host's layout beside the Russian one");
        Check(Joined(Layouts("US", {"00000419", "00000409"}), "US") == "US,RU", "the layout programs start with is first");
    }
    Check(Is(FromXkb("de", "nodeadkeys"), "DE") && Is(FromXkb("us", "intl"), "US"), "dead-key variants keep the layout");
    Check(Is(FromXkb("de", "neo"), nullptr) && Is(FromXkb("us", "dvorak"), nullptr), "other variants are none");
    Check(Is(FromXkb("ch"), nullptr) && Is(FromXkb("be"), nullptr) && Is(FromXkb(""), nullptr), "other layouts are none");

    Check(Is(FromConsole("de-latin1-nodeadkeys"), "DE") && Is(FromConsole("at"), "DE") && Is(FromConsole("us"), "US"),
          "console keymaps");
    Check(Is(FromConsole("de_CH-latin1"), nullptr) && Is(FromConsole("fr_CH-latin1"), nullptr) &&
          Is(FromConsole("be-latin1"), nullptr), "Swiss and Belgian console keymaps");

    Check(Is(FromWindows("00000407"), "DE") && Is(FromWindows("00000409"), "US"), "Windows layout names");
    Check(Is(FromWindows("00010407"), nullptr) && Is(FromWindows("0000080C"), nullptr), "other Windows layouts");
    Check(!strcmp(WindowsId("DE"), "00000407") && !strcmp(WindowsId("US"), "00000409"), "Windows names of the maps");

    Check(Is(FromKeys('z', 0xdf, 0xf6, 0xb4, '#'), "DE") && Is(FromKeys('y', '-', ';', '=', '\\'), "US"), "the keys of a session");
    Check(Is(FromKeys('z', '\'', 0xf6, '^', '$'), nullptr) && Is(FromKeys('y', ')', 'm', '-', 0xb5), nullptr), "Swiss and Belgian keys");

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
    c = Decide(nullptr, nullptr, "", nullptr, "/etc/default/keyboard be", "DE", "Preload 00000407");
    Check(!strcmp(c.map, "DE") && !strcmp(c.source, "Windows"), "Windows' layout after the host's");
    c = Decide(nullptr, nullptr, "", nullptr, "/etc/default/keyboard be", nullptr, "Preload 0000080c");
    Check(!strcmp(c.map, "US") && !strcmp(c.source, "default") && c.detail == "/etc/default/keyboard be; Preload 0000080c",
          "US English at last");
    Check(Decide(nullptr, "DE", "", nullptr, "", nullptr, "").Language() == 0x407 &&
          Decide(nullptr, "LA", "", nullptr, "", nullptr, "").Language() == 0x80a,
          "Language()");

    if (failures) { printf("HOST KEYMAP FAIL %u\n", failures); return 1; }
    printf("HOST KEYMAP PASS\n");
    return 0;
}
