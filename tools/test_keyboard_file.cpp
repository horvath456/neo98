// SPDX-License-Identifier: GPL-2.0-or-later
// src/win98_keyboard_file.h: the reader of the .KBD files. It gives back the
// seven layouts of the runtime from files made of them, refuses broken files
// without a wild read (the test runs with AddressSanitizer), and with the
// files of an installation it finds the layout of every keyboard Linux has a
// name for. tools/test_keyboard_file.py.
#include "host_keymap.h"
#include "../src/win98_keyboard_file.h"
#include <cstdio>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace Win98KeyboardTranslate;
using Bytes = std::vector<unsigned char>;
static unsigned failures = 0;
static void Check(bool okay, const std::string &what)
{
    if (!okay) { printf("FAIL %s\n", what.c_str()); ++failures; }
}

static bool Same(const char *got, const char *wanted) { return got && wanted && !strcmp(got, wanted); }

// A file of the original's form with the tables of a layout.
static Bytes File(const Layout &layout, bool caps_state)
{
    Bytes record(0x28), file(28);
    const auto put = [](Bytes &to, size_t at, unsigned value) { to[at] = (unsigned char)value; to[at + 1] = (unsigned char)(value >> 8); };
    const auto add = [&](unsigned field, const void *data, size_t size) {
        const size_t at = record.size();
        const auto *bytes = static_cast<const unsigned char *>(data);
        record.insert(record.end(), bytes, bytes + size);
        if (field != ~0u) put(record, field, unsigned(at));
        return unsigned(at);
    };
    put(file, 0, 0x5344); put(file, 2, layout.language); put(file, 8, unsigned(file.size()));
    put(record, 0x00, layout.flags); put(record, 0x02, caps_state ? 4 : 3); put(record, 0x04, layout.states - 1u); put(record, 0x06, layout.deads);
    const unsigned char modifiers[] = {0x12, 0x80, 0x10, 0x80, 0x11, 0x80, 0x14, 0x01};
    add(0x0a, modifiers, caps_state ? 8 : 6);
    Bytes masks, counts, results, characters(layout.states * 2u), keys(layout.states * 2u);
    for (unsigned i = 0; i < layout.states; ++i)
    {
        if (i) masks.push_back(layout.state[i].mask);
        counts.push_back(layout.state[i].count);
        results.push_back(layout.state[i].result);
        put(characters, i * 2, add(~0u, layout.state[i].chars, layout.state[i].count));
        put(keys, i * 2, add(~0u, layout.state[i].keys, layout.state[i].count));
    }
    add(0x0c, masks.data(), masks.size()); add(0x0e, characters.data(), characters.size()); add(0x10, keys.data(), keys.size());
    add(0x12, counts.data(), counts.size()); add(0x14, results.data(), results.size());
    Bytes scans, virtual_keys;
    for (unsigned usage = 4; usage < 256; ++usage)
        if (const unsigned scan = UsbKeys::CharacterScan(usage); scan && usage != 0x32)
            if (const unsigned key = UsbKeys::Map(usage, layout.language, true).vk) { scans.push_back((unsigned char)scan); virtual_keys.push_back((unsigned char)key); }
    add(0x16, scans.data(), scans.size()); add(0x18, virtual_keys.data(), virtual_keys.size()); put(record, 0x1a, unsigned(scans.size()));
    if (layout.deads) add(0x1e, layout.dead, layout.deads * (layout.flags & FlagWideDeadKeys ? 4u : 1u));
    if (layout.composes)
    {
        Bytes compose(2);
        put(compose, 0, layout.composes);
        for (unsigned i = 0; i < layout.composes; ++i) { compose.push_back(layout.compose[i].dead); compose.push_back(layout.compose[i].base); }
        for (unsigned i = 0; i < layout.composes; ++i) compose.push_back(layout.compose[i].result);
        add(0x20, compose.data(), compose.size());
    }
    add(0x24, layout.caps, 32);
    file.insert(file.end(), record.begin(), record.end());
    return file;
}

// The answer of the driver to every key in every state of the modifiers, and
// to every character asked back.
static std::string Behaviour(const Layout &layout)
{
    std::string text;
    for (unsigned vk = 1; vk < 256; ++vk)
        for (unsigned held = 0; held < 16; ++held)
            for (unsigned waiting = 0; waiting <= layout.deads; ++waiting)
            {
                Pending pending;
                if (waiting) pending.dead = layout.dead[(waiting - 1) * (layout.flags & FlagWideDeadKeys ? 4u : 1u)];
                unsigned char state[256] = {}, out[2] = {};
                state[0x12] = held & 1 ? 0x80 : 0; state[0x10] = held & 2 ? 0x80 : 0; state[0x11] = held & 4 ? 0x80 : 0; state[0x14] = held >> 3;
                const int count = ToAscii(layout, pending, vk, 0, state, 0, out);
                text += char(count); text += char(out[0]); text += char(out[1]); text += char(pending.dead);
            }
    for (unsigned character = 0; character < 256; ++character)
    {
        const unsigned scan = VkKeyScan(layout, character);
        text += char(scan); text += char(scan >> 8);
    }
    return text;
}

static unsigned Types(const Layout &layout, unsigned usage, unsigned held = 0, bool caps = false, unsigned next = 0)
{
    Pending pending;
    unsigned char state[256] = {}, out[2] = {};
    state[0x12] = held & 1 ? 0x80 : 0; state[0x10] = held & 2 ? 0x80 : 0; state[0x11] = held & 4 ? 0x80 : 0; state[0x14] = caps;
    const auto key = [&](unsigned of) { return layout.scans ? layout.scans[UsbKeys::CharacterScan(of)] : UsbKeys::Map(of, layout.language, true).vk; };
    int count = ToAscii(layout, pending, key(usage), UsbKeys::CharacterScan(usage), state, 0, out);
    if (count < 0 && next)
    {
        const unsigned char plain[256] = {};
        count = ToAscii(layout, pending, key(next), UsbKeys::CharacterScan(next), plain, 0, out);
    }
    return count == 1 ? out[0] : 0;
}

// ---- The files of an installation ----
static std::map<unsigned, std::unique_ptr<LayoutFile>> installed;
static const Layout *FindInstalled(unsigned number)
{
    if (const Layout *layout = BuiltLayout(number)) return layout;
    const auto at = installed.find(number);
    return at == installed.end() ? nullptr : &at->second->layout;
}
static unsigned HandleInstalled(unsigned language, unsigned number) { return language | (number >> 16 ? 0xf000 | number >> 16 : number) << 16; }
static const Layout *FromHandle(unsigned handle)
{
    const unsigned high = handle >> 16;
    return FindInstalled(high < 0xf000 ? (high ? high : handle) : (high & 0xfff) << 16 | (handle & 0xffff));
}
static bool ReadAll(const std::string &path, Bytes &bytes)
{
    FILE *file = fopen(path.c_str(), "rb");
    if (!file) return false;
    unsigned char buffer[4096];
    for (size_t got; (got = fread(buffer, 1, sizeof buffer, file)) > 0;) bytes.insert(bytes.end(), buffer, buffer + got);
    fclose(file);
    return true;
}
static const Win98CodePages::Page &Page(unsigned number)
{
    for (const auto &page : Win98CodePages::Pages)
        if (page.number == number) return page;
    return Win98CodePages::Pages[2];
}

static void Installation(const std::string &folder)
{
    // The numbers MULTILNG.INF gives the files, and the code page of each.
    static const struct { unsigned number; const char *file; unsigned page; } files[] = {
        {0x402, "kbdbul", 1251}, {0x10402, "kbdbll", 1251}, {0x405, "kbdcz", 1250}, {0x10405, "kbdcz1", 1250}, {0x20405, "kbdcz2", 1250},
        {0x406, "kbdda", 1252}, {0x408, "kbdgk", 1253}, {0x40b, "kbdfi", 1252}, {0x40e, "kbdhu", 1250}, {0x1040e, "kbdhu1", 1250},
        {0x40f, "kbdic", 1252}, {0x410, "kbdit", 1252}, {0x10410, "kbdit1", 1252}, {0x413, "kbdne", 1252}, {0x415, "kbdpl", 1250},
        {0x10415, "kbdpl1", 1250}, {0x416, "kbdusx", 1252}, {0x10416, "kbdbr", 1252}, {0x418, "kbdro", 1250}, {0x41a, "kbdcr", 1250},
        {0x41b, "kbdsl", 1250}, {0x1041b, "kbdsl1", 1250}, {0x41c, "kbdal", 1250}, {0x41d, "kbdsw", 1252}, {0x41f, "kbdtuq", 1254},
        {0x1041f, "kbdtuf", 1254}, {0x422, "kbdur", 1251}, {0x423, "kbdblr", 1251}, {0x424, "kbdsv", 1250}, {0x425, "kbdes", 1257},
        {0x426, "kbdlv", 1257}, {0x427, "kbdlt", 1257}, {0x42f, "kbdmac", 1251}, {0x438, "kbdfo", 1252}, {0x807, "kbdsg", 1252},
        {0x809, "kbduk", 1252}, {0x80c, "kbdbe", 1252}, {0x816, "kbdpo", 1252}, {0xc0c, "kbdca", 1252}, {0xc1a, "kbdycc", 1251},
        {0x10c1a, "kbdycl", 1250}, {0x1009, "kbdfc", 1252}, {0x11009, "kbdcan", 1252}, {0x100c, "kbdsf", 1252}, {0x1809, "kbdir", 1252},
        {0x20409, "kbddv", 1252}, {0x30409, "kbddvl", 1252}, {0x40409, "kbddvr", 1252}, {0x10407, "kbdgr1", 1252},
        {0x409, "kbdus", 1252}, {0x407, "kbdgr", 1252}, {0x40a, "kbdsp", 1252}, {0x80a, "kbdla", 1252}, {0x414, "kbdno", 1252},
        {0x40c, "kbdfr", 1252}, {0x419, "kbdru", 1251}, {0x10409, "kbdusx", 1252}};
    std::vector<HostKeymap::Candidate> candidates;
    static const HostKeymap::WindowsLayouts layouts = {FindInstalled, HandleInstalled};
    HostKeymap::Installation() = &layouts;
    LayoutFromFile = FromHandle;
    unsigned read = 0;
    for (const auto &built : HostKeymap::BuiltMaps) candidates.push_back({built.map, &Page(built.number == 0x419 ? 1251 : 1252)});
    for (const auto &one : files)
    {
        Bytes bytes;
        auto file = std::make_unique<LayoutFile>();
        if (!ReadAll(folder + "/" + one.file + ".kbd", bytes) || !file->Read(bytes)) { Check(false, std::string("cannot read ") + one.file); continue; }
        ++read;
        if (const Layout *own = BuiltLayout(one.number))
        {
            // The last state of KBDLA.KBD (SHIFT and ALT GR) has six keys and says 141.
            if (one.number == 0x80a)
            {
                Check(file->states[7].count == 141 && own->state[7].count == 6, "the count of KBDLA.KBD");
                file->states[7].count = 6;
            }
            Check(Behaviour(*own) == Behaviour(file->layout), std::string(one.file) + " is the layout of the runtime");
            for (unsigned usage = 4; usage < 256; ++usage)
                if (const unsigned scan = UsbKeys::CharacterScan(usage); scan && scan < 0x70)
                    Check(UsbKeys::Map(usage, one.number, true).vk == file->layout.scans[scan], std::string(one.file) + " has the same virtual keys");
        }
        else installed[one.number] = std::move(file);
        if (!BuiltLayout(one.number)) candidates.push_back({HostKeymap::MapOf(one.number), &Page(one.page)});
    }
    printf("%u layout files\n", read);

    const auto of = [&](unsigned number) -> const Layout & { return *FindInstalled(number); };
    Check(Types(of(0x41d), 0x2f) == 0xe5 && Types(of(0x41d), 0x33) == 0xf6 && Types(of(0x41d), 0x34) == 0xe4 && Types(of(0x41d), 0x1f, 5) == '@' &&
          Types(of(0x41d), 0x2f, 2) == 0xc5 && Types(of(0x41d), 0x2e, 0, false, 0x08) == 0xe9, "Swedish");
    Check(Types(of(0x809), 0x20, 2) == 0xa3 && Types(of(0x809), 0x31) == '#' && Types(of(0x809), 0x64) == '\\' && Types(of(0x809), 0x1f, 2) == '"', "British");
    // Caps Lock is a modifier of its own in the Swiss file and the Czech one.
    Check(Types(of(0x807), 0x2f) == 0xfc && Types(of(0x807), 0x2f, 2) == 0xe8 && Types(of(0x807), 0x2f, 0, true) == 0xdc &&
          Types(of(0x807), 0x2f, 2, true) == 0xc8 && Types(of(0x807), 0x04, 0, true) == 'A' && Types(of(0x807), 0x04, 1, true) == 'A', "Swiss German");
    Check(Types(of(0x405), 0x1f) == 0xec && Types(of(0x405), 0x1f, 0, true) == 0xcc && Types(of(0x405), 0x1f, 2) == '2' && Types(of(0x405), 0x1f, 2, true) == '2' &&
          Types(of(0x405), 0x04, 0, true) == 'A' && Types(of(0x405), 0x04, 2, true) == 'a', "Czech");
    Check(Types(of(0x10415), 0x04, 5) == 0xb9 && Types(of(0x10415), 0x1d, 5) == 0xbf && Types(of(0x10415), 0x04) == 'a', "Polish letters on ALT GR");
    Check(HasAltGr(0x41d) && HasAltGr(0x04150415) && !HasAltGr(0x409) && HasAltGr(0x407) && !HasAltGr(0xf0020409), "ALT GR");
    Check(UsbKeys::Map(0x87, 0xf0010416, true).scan == 0x73 && UsbKeys::Map(0x87, 0xf0010416, true).vk && !UsbKeys::Map(0x87, 0x416, true).vk &&
          !UsbKeys::Map(0x87, 0x409, true).vk, "the key a Brazilian keyboard has more");
    Check(UsbKeys::Map(0x3a, 0x41d, true).vk == 0x70 && UsbKeys::Map(0x28, 0x41d, true).vk == 13 && UsbKeys::Map(0x59, 0x41d, true).vk == 0x61, "the other keys");

    // What the keys give under X11 and Wayland, by the names of XKB: the
    // usages 04h to 27h, 2Dh to 38h, 64h, 85h and 87h; "_" where SDL gets no character.
    static const struct { const char *layout, *variant, *map; const char32_t *keys; } sessions[] = {
        {"us", "", "US", U"abcdefghijklmnopqrstuvwxyz1234567890-=[]\\\\;'`,./<._"},
        {"de", "", "DE", U"abcdefghijklmnopqrstuvwxzy1234567890\u00df_\u00fc+##\u00f6\u00e4_,.-<._"},
        {"es", "", "ES", U"abcdefghijklmnopqrstuvwxyz1234567890'\u00a1_+\u00e7\u00e7\u00f1_\u00ba,.-<._"},
        {"latam", "", "LA", U"abcdefghijklmnopqrstuvwxyz1234567890'\u00bf_+}}\u00f1{|,.-<._"},
        {"no", "", "NO", U"abcdefghijklmnopqrstuvwxyz1234567890+\\\u00e5_''\u00f8\u00e6|,.-<._"},
        {"fr", "", "FR", U"qbcdefghijkl,noparstuvzxyw&\u00e9\"'(-\u00e8_\u00e7\u00e0)=_$**m\u00f9\u00b2;:!<._"},
        {"ru", "", "RU", U"\u0444\u0438\u0441\u0432\u0443\u0430\u043f\u0440\u0448\u043e\u043b\u0434\u044c\u0442\u0449\u0437\u0439\u043a\u044b\u0435\u0433\u043c\u0446\u0447\u043d\u044f1234567890-=\u0445\u044a\\\\\u0436\u044d\u0451\u0431\u044e./._"},
        {"gb", "", "00000809", U"abcdefghijklmnopqrstuvwxyz1234567890-=[]##;'`,./\\._"},
        // Finnish has the same caps and comes first in the list of this test.
        {"fi", "", "0000040B", U"abcdefghijklmnopqrstuvwxyz1234567890+_\u00e5_''\u00f6\u00e4\u00a7,.-<._"},
        {"dk", "", "00000406", U"abcdefghijklmnopqrstuvwxyz1234567890+_\u00e5_''\u00e6\u00f8\u00bd,.-<._"},
        {"is", "", "0000040F", U"abcdefghijklmnopqrstuvwxyz1234567890\u00f6-\u00f0'++\u00e6__,.\u00fe<._"},
        {"it", "", "00000410", U"abcdefghijklmnopqrstuvwxyz1234567890'\u00ec\u00e8+\u00f9\u00f9\u00f2\u00e0\\,.-<._"},
        {"pt", "", "00000816", U"abcdefghijklmnopqrstuvwxyz1234567890'\u00ab+___\u00e7\u00ba\\,.-<._"},
        {"br", "", "00000416=00010416", U"abcdefghijklmnopqrstuvwxyz1234567890-=_[]]\u00e7_',.;\\./"},
        {"be", "", "0000080C", U"qbcdefghijkl,noparstuvzxyw&\u00e9\"'(\u00a7\u00e8!\u00e7\u00e0)-_$\u00b5\u00b5m\u00f9\u00b2;:=<._"},
        {"ch", "", "00000807", U"abcdefghijklmnopqrstuvwxzy1234567890'_\u00fc_$$\u00f6\u00e4\u00a7,.-<._"},
        {"ch", "fr", "0000100C", U"abcdefghijklmnopqrstuvwxzy1234567890'_\u00e8_$$\u00e9\u00e0\u00a7,.-<._"},
        {"cz", "", "00000405", U"abcdefghijklmnopqrstuvwxzy+\u011b\u0161\u010d\u0159\u017e\u00fd\u00e1\u00ed\u00e9=_\u00fa)__\u016f\u00a7;,.-\\._"},
        {"cz", "qwerty", "00000405=00010405", U"abcdefghijklmnopqrstuvwxyz+\u011b\u0161\u010d\u0159\u017e\u00fd\u00e1\u00ed\u00e9=_\u00fa)__\u016f\u00a7;,.-\\._"},
        {"sk", "", "0000041B", U"abcdefghijklmnopqrstuvwxzy+\u013e\u0161\u010d\u0165\u017e\u00fd\u00e1\u00ed\u00e9=_\u00fa\u00e4\u0148\u0148\u00f4\u00a7;,.-\\._"},
        {"hu", "", "0000040E", U"abcdefghijklmnopqrstuvwxzy123456789\u00f6\u00fc\u00f3\u0151\u00fa\u0171\u0171\u00e9\u00e10,.-\u00ed._"},
        {"hr", "", "0000041A", U"abcdefghijklmnopqrstuvwxzy1234567890'+\u0161\u0111\u017e\u017e\u010d\u0107`,.-<._"},
        {"tr", "", "0000041F", U"abcdefgh\u0131jklmnopqrstuvwxyz1234567890*-\u011f\u00fc,,\u015fi\"\u00f6\u00e7.<._"},
        {"tr", "f", "0000041F=0001041F", U"u\u00e7ve\u011fa\u00fctnkmlszhpf\u0131iorcg\u00f6dj1234567890/-qwxxy\u015f+b.,<._"},
        {"ee", "", "00000425", U"abcdefghijklmnopqrstuvwxyz1234567890+_\u00fc\u00f5''\u00f6\u00e4_,.-<._"},
        {"by", "", "00000423", U"\u0444\u0456\u0441\u0432\u0443\u0430\u043f\u0440\u0448\u043e\u043b\u0434\u044c\u0442\u045e\u0437\u0439\u043a\u044b\u0435\u0433\u043c\u0446\u0447\u043d\u044f1234567890-=\u0445'\\\\\u0436\u044d\u0451\u0431\u044e./._"},
        {"us", "dvorak", "00000409=00020409", U"axje.uidchtnmbrl'poygk,qf;1234567890[]/=\\\\s-`wvz<._"},
        {"us", "colemak", nullptr, U"abcsftdhuneimky;qprglvwxjz1234567890-=[]\\\\o'`,./-._"}};
    const auto session_of = [](const char32_t *keys, unsigned (&session)[256]) {
        unsigned usages[64], count = 0;
        for (unsigned usage = 4; usage < 0x28; ++usage) usages[count++] = usage;
        for (unsigned usage = 0x2d; usage < 0x39; ++usage) usages[count++] = usage;
        for (const unsigned usage : {0x64u, 0x85u, 0x87u}) usages[count++] = usage;
        for (auto &character : session) character = 0;
        for (unsigned i = 0; i < count && keys[i]; ++i) session[usages[i]] = keys[i] == U'_' ? 0 : unsigned(keys[i]);
    };
    Check(HostKeymap::MapOf(0x41d) && Same(HostKeymap::FromXkb("se"), "0000041D") && Same(HostKeymap::FromXkb("SE"), "0000041D"), "the name se");
    for (const auto &one : sessions)
    {
        unsigned session[256];
        session_of(one.keys, session);
        const char *got = HostKeymap::FromSession(session, candidates);
        const std::string name = std::string(one.layout) + (*one.variant ? std::string("(") + one.variant + ")" : "");
        Check((!got && !one.map) || (got && one.map && !strcmp(got, one.map)), "the keys of " + name + " are " + (got ? got : "none") + ", not " + (one.map ? one.map : "none"));
        if (one.map)
        {
            const char *by_name = HostKeymap::FromXkb(one.layout, one.variant);
            Check(by_name && !strcmp(by_name, one.map), "the name " + name + " is " + (by_name ? by_name : "none"));
        }
    }
    {
        // The layout Windows is set to stays when its caps are the session's.
        unsigned session[256];
        session_of(sessions[0].keys, session);
        auto polish = candidates;
        polish.insert(polish.begin(), {HostKeymap::MapOf(0x10415), &Page(1250)});
        const char *got = HostKeymap::FromSession(session, polish);
        Check(got && !strcmp(got, "00000415=00010415"), "a Polish Windows with a US keyboard stays Polish");
        // The Dutch Setup puts US International in the place of the Dutch layout.
        const char *international = HostKeymap::FromWindows("00000413=00010409");
        Check(Same(international, "00000413=00010409") && HostKeymap::WindowsId(international) == "00000413" &&
              HostKeymap::HandleOf(international) == 0xf0010413, "the layout of a Dutch Windows");
        auto dutch = candidates;
        dutch.insert(dutch.begin(), {international, &Page(1252)});
        Check(Same(HostKeymap::FromSession(session, dutch), "00000413=00010409"), "a Dutch Windows with a US keyboard keeps US International");
        Check(Types(of(0x10409), 0x34, 0, false, 0x08) == 0xe9 && Types(of(0x10409), 0x34, 2, false, 0x08) == 0xeb &&
              Types(of(0x10409), 0x22, 5) == 0x80, "accents and the euro of US International");
        auto swedish = candidates;
        swedish.insert(swedish.begin(), {HostKeymap::MapOf(0x41d), &Page(1252)});
        got = HostKeymap::FromSession(session, swedish);
        Check(got && !strcmp(got, "US"), "a Swedish Windows with a US keyboard gets the US layout");
        // The French keyboard of a Mac, which is no layout of Windows.
        session_of(U"qbcdefghijkl,noparstuvzxyw&\u00e9\"'(\u00a7\u00e8!\u00e7\u00e0)-^$``m\u00f9<;:=@._", session);
        got = HostKeymap::FromSession(session, candidates);
        Check(got && !strcmp(got, "FR"), "the French keyboard of a Mac");
    }
    using HostKeymap::Layouts;
    const auto are = [](const std::vector<const char *> &got, const char *wanted) { return HostKeymap::Joined(got, got[0]) == wanted; };
    Check(are(Layouts("0000041D", {"00000409"}), "0000041D") && are(Layouts("0000041D", {"00000409", "0000041d"}), "US,0000041D") &&
          are(Layouts("0000041D", {"00000409", "00000407"}), "0000041D,DE"), "a Swedish keyboard");
    Check(are(Layouts("US", {"00000408", "00000409"}), "00000408,US") && are(Layouts("00000408", {}), "00000408,US") &&
          are(Layouts("DE", {"00000408", "00000409"}), "00000408,DE"), "the Greek layout has a Latin one beside it");
    Check(are(Layouts("00000416=00010416", {"00000416"}), "00000416=00010416") && are(Layouts("US", {"00000409=00020409", "00000407"}), "US,DE"),
          "one layout for a language");
    Check(HostKeymap::WindowsId("00000416=00010416") == "00000416" && HostKeymap::NumbersOf("00000416=00010416").number == 0x10416 &&
          HostKeymap::HandleOf("00000416=00010416") == 0xf0010416 && HostKeymap::HandleOf("0000041D") == 0x041d041d, "names and handles");
}

int main(int argc, char **argv)
{
    std::mt19937 random(98);
    for (const auto &layout : Tables::Layouts)
        for (const bool caps_state : {false, true})
        {
            const Bytes bytes = File(layout, caps_state);
            LayoutFile file;
            Check(file.Read(bytes) && file.layout.language == layout.language && file.layout.caps_state == caps_state, "a file of a built layout");
            Layout own = layout;
            own.caps_state = caps_state;
            Check(Behaviour(own) == Behaviour(file.layout), "the file gives the same characters");
            // The last list of the file is the bitmap of Caps Lock, so every shorter file is broken.
            for (size_t size = 0; size < bytes.size(); ++size)
            {
                LayoutFile part;
                Check(!part.Read(Bytes(bytes.begin(), bytes.begin() + long(size))), "a file cut short");
            }
            for (unsigned round = 0; round < 1500; ++round)
            {
                Bytes broken = bytes;
                for (unsigned i = 0; i < 1 + round % 4; ++i) broken[random() % (round & 1 ? 0x44 : broken.size())] = (unsigned char)random();
                LayoutFile part;
                if (part.Read(broken) && round % 16 == 0) Behaviour(part.layout);
            }
        }
    if (argc > 1) Installation(argv[1]);
    if (failures) { printf("KEYBOARD FILE FAIL %u\n", failures); return 1; }
    printf("KEYBOARD FILE PASS\n");
    return 0;
}
