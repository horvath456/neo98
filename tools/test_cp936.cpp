// SPDX-License-Identifier: GPL-2.0-or-later
// Run through test_cp936.py with a private, installed Simplified Chinese C:.
#include "host_volume.h"
#include "host_simsun.h"
#ifdef __APPLE__
#include "host_simsun_mac.h"
#endif
#include "../src/text_edit.h"
#include "../src/win98_compare_string.h"
#include <cassert>
#include <fstream>
#include <iterator>

using U = unsigned;
struct Memory final : Win98Nls::Environment
{
    unsigned char bytes[256]{};
    U error = 0;
    Win98Nls::Table table;
    U Ansi() override { return 936; }
    U Oem() override { return 936; }
    const Win98Nls::Table *CodePage(U page) override { return page == 936 ? &table : nullptr; }
    void Error(U code) override { error = code; }
    void Unsupported(const char *) override { assert(false); }
    bool Read(U p, void *out, U n) override {
        assert(p < sizeof bytes && n <= sizeof bytes - p);
        memcpy(out, bytes + p, n);
        return true;
    }
    bool Write(U p, const void *data, U n) override {
        assert(p < sizeof bytes && n <= sizeof bytes - p);
        memcpy(bytes + p, data, n);
        return true;
    }
    U Resize(U, U, U) override { assert(false); return 0; }
    bool Free(U, U) override { assert(false); return false; }
    int Compare(U, U, U, U) override { assert(false); return 0; }
    bool Aborted() { return false; }
    U Read8(U p) { assert(p < sizeof bytes); return bytes[p]; }
    bool SortLead(U, U c) { return table.Lead(c); }
    U Weight(U, U c) {
        const U at = table.Offset(13) + 4 * c;
        return table.Half(at) | table.Half(at + 2) << 16;
    }
    U Expansion(U, U, U) { assert(false); return 0; }
};

int main(int argc, char **argv)
{
    assert(argc == 2);
    const std::string root = argv[1];
    assert(HostVolume::LoadNamePage(root));
    Memory m;
    m.table = HostVolume::namePage;
    assert(m.table.Valid() && m.table.Multibyte());
    assert(m.table.Lead(0x81) && m.table.Lead(0xfe) && !m.table.Lead(0x80));
    assert(m.table.Wide(0xd6d0) == 0x4e2d && m.table.Narrow(0x6587) == 0xcec4);
    auto truncated = m.table;
    truncated.size = 2048;
    assert(!truncated.Valid());
    const char gbk[] = "A\xd6\xd0\xce\xc4";
    const unsigned short utf16[] = {65, 0x4e2d, 0x6587, 0};
    assert(HostVolume::ToHost(gbk) == "A中文" && HostVolume::ToGuest("A中文") == gbk);
    // Neither ASCII folding nor a slash search may consume a trail byte.
    assert(!HostVolume::Same("\x81\x61", "\x81\x41"));
    const char *path = "\x81\x5c\\file";
    assert(HostVolume::Part(path).size() == 2 && *path == '\\');
    memcpy(m.bytes + 8, gbk, sizeof gbk);
    U decode[] = {0, 8, 8, ~0u, 32, 0};
    assert(Win98Nls::Call(m, 594, decode) == 4);
    decode[5] = 4;
    assert(Win98Nls::Call(m, 594, decode) == 4 && !memcmp(m.bytes + 32, utf16, sizeof utf16));
    U encode[] = {1, 0, 32, ~0u, 64, 0, 0, 96};
    assert(Win98Nls::Call(m, 811, encode) == 6 && !m.Word(96));
    encode[5] = 2;
    m.bytes[65] = 0xaa;
    assert(!Win98Nls::Call(m, 811, encode) && m.error == 122 && m.bytes[65] == 0xaa);
    encode[5] = 6;
    assert(Win98Nls::Call(m, 811, encode) == 6 && !memcmp(m.bytes + 64, gbk, sizeof gbk));
    m.bytes[8] = 0x81;
    decode[3] = 1;
    assert(!Win98Nls::Call(m, 594, decode) && m.error == 1113);
    // IEUINIT.INF must keep its empty CAB field distinct from SHORTCUT_CHANNEL.
    memcpy(m.bytes + 8, "\xc6\xb5\xb5\xc0\xc0\xb8", 7);
    assert(Win98CompareString::General(m, 1, 0, 8, ~0u, 14, ~0u) == 3);
    assert(Win98CompareString::General(m, 1, 0, 8, 2, 8, 2) == 2);
    assert(Win98CompareString::General(m, 1, 0, 8, 2, 10, 2) != 2);
    std::ifstream in(root + "/WINDOWS/FONTS/SIMSUN.TTF", std::ios::binary);
    HostSimSun::Bytes font{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    assert(HostSimSun::Load({m.table.data, m.table.data + m.table.size}, std::move(font)));
    assert(HostSimSun::Lookup(0xd6d0, 12).size == 12);
    assert(HostSimSun::Lookup(0xcec4, 16).size == 16);
#ifdef __APPLE__
    for (U height : {10u, 12u, 13u, 16u, 20u, 24u, 32u, 48u, 96u}) {
        const auto g = HostSimSunMac::LookupAtSize(0xd6d0, height);
        assert(g.size == height && g.bits);
        U ink = 0;
        for (U bit = 0; bit < height * height; ++bit)
            ink += (g.bits[bit / 8] >> (7 - bit % 8)) & 1;
        assert(ink && ink < height * height / 2);
    }
#endif
    int widths[256];
    for (auto &width : widths) width = 8;
    TextEdit edit;
    edit.Metrics(widths, 16, 200, 100);
    edit.Reset(gbk);
    edit.Move(TextEdit::End);
    assert(edit.Cursor() == 5 && edit.CursorX() == 40);
    edit.Move(TextEdit::Left);
    assert(edit.Cursor() == 3 && edit.CursorX() == 24);
    assert(edit.Erase(false) && !strcmp(edit.Data(), "A\xce\xc4"));
    assert(edit.Cursor() == 1 && edit.Undo() && !strcmp(edit.Data(), gbk));
    assert(edit.Erase(true) && !strcmp(edit.Data(), "A\xd6\xd0"));
    assert(edit.Undo());
    edit.SetSelection(2, 4);
    assert(edit.SelectionStart() == 1 && edit.SelectionEnd() == 3);
    edit.SelectAt(11, 0, false);
    assert(edit.Cursor() == 1);
    edit.SelectAt(20, 0, false);
    assert(edit.Cursor() == 3);
    edit.Metrics(widths, 16, 23, 100);
    assert(edit.LineCount() == 3 && edit.GetLine(1).length == 2 && edit.GetLine(2).start == 3);
    edit.Reset("");
    assert(edit.FitInsertion(gbk, 5, false, false, false) == 1);
    edit.SetLimit(4);
    edit.Reset(gbk);
    assert(edit.Length() == 3);
    edit.Reset("\x81\x5c\x81\x61");
    edit.Move(TextEdit::Right);
    assert(edit.Cursor() == 2 && edit.Erase(true) && edit.Length() == 2);
    assert(!HostSimSun::Load({m.table.data, m.table.data + m.table.size}, {0, 1, 2, 3}));
}
