// SPDX-License-Identifier: GPL-2.0-or-later
// The sort orders of Spanish, French and Danish out of CP_1252.NLS: what
// CompareStringA answers for two strings, their sort keys (LCMapStringA with
// LCMAP_SORTKEY) say too. Run by tools/test_sort_order_native.py.
#include "../src/win98_compare_string.h"
#include "../src/win98_lcmap_sort.h"
#include "../src/win98_sort_order.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
struct Provider {
    Win98SortOrder::Order order;
    std::string left, right;
    std::vector<unsigned char> key;
    bool failed = false;
    // The left string at 1000h, the right one at 2000h, the key at 3000h.
    unsigned Read8(unsigned p) { const auto &s = p < 0x2000 ? left : right; p &= 0xfff; return p < s.size() ? (unsigned char)s[p] : 0; }
    void Write8(unsigned p, unsigned c) { key.resize(p - 0x3000 + 1); key.back() = (unsigned char)c; }
    unsigned Weight(unsigned, unsigned c) { return order.Weight(c); }
    unsigned SystemWeight(unsigned c) { return order.Weight(c); }
    unsigned Expansion(unsigned, unsigned i, unsigned part) { return order.table->Half(order.table->Offset(14) + i * 4 + part * 2) & 255; }
    bool Backward(unsigned) { return order.backwards; }
    bool Compressions(unsigned) { return order.compressing; }
    unsigned Compressed(unsigned, unsigned a, unsigned b, unsigned c) { return order.Compressed(a, b, c); }
    unsigned SystemLocale() { return 1; }
    unsigned UserLocale() { return 1; }
    unsigned SystemTable() { return 1; }
    unsigned LookupLocale(unsigned) { return 0; }
    bool FastTable(unsigned) { return true; }
    bool Aborted() const { return failed; }
    void Error(unsigned) { failed = true; }
    void Unsupported(const char *) { failed = true; }
};
// The letters are bytes of code page 1252, which the runners do not read.
std::string Shown(const char *text)
{
    std::string shown;
    for (; *text; ++text) {
        char byte[5];
        snprintf(byte, sizeof byte, (unsigned char)*text < 0x7f ? "%c" : "\\x%02x", (unsigned char)*text);
        shown += byte;
    }
    return shown;
}
int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    std::ifstream file(argv[1], std::ios::binary);
    const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)), {});
    const Win98Nls::Table table{bytes.data(), unsigned(bytes.size())};
    if (!table.Valid()) { puts("FAIL not a code page table"); return 1; }
    int failures = 0;
    auto check = [&](unsigned locale, const char *left, const char *right, unsigned want) {
        Provider e;
        if (!e.order.Load(&table, locale)) e.failed = true;
        e.left = left; e.right = right;
        const unsigned compared = Win98CompareString::Compare(e, 1, 0, 0x1000, ~0u, 0x2000, ~0u);
        Win98LcMapSort::Sort(e, 1, 0x400, 0x1000, unsigned(e.left.size()), 0x3000, 256);
        const auto first = e.key;
        e.key.clear();
        Win98LcMapSort::Sort(e, 1, 0x400, 0x2000, unsigned(e.right.size()), 0x3000, 256);
        const unsigned keyed = first < e.key ? 1 : first == e.key ? 2 : 3;
        const bool good = !e.failed && compared == want && keyed == want;
        printf("%s %04x \"%s\" \"%s\": compared %u, by key %u, expected %u\n", good ? "ok  " : "FAIL", locale, Shown(left).c_str(), Shown(right).c_str(), compared, keyed, want);
        failures += !good;
    };
    for (unsigned locale : {0x080au, 0x0c0au, 0x340au, 0x040au}) {
        check(locale, "\xf1", "nz", 3);      // n with tilde is a letter after n
        check(locale, "\xf1", "o", 1);
        check(locale, "\xd1" "a", "\xf1" "a", 3);
        check(locale, "papa", "pap\xe1", 1); // an accent only decides between equals
        check(locale, "pap\xe1", "papas", 1);
    }
    check(0x0409, "\xf1", "nz", 1); // in English it is an n
    check(0x080a, "chico", "cobre", 1);
    check(0x040a, "chico", "cobre", 3); // traditional: ch after c, ll after l
    check(0x040a, "chico", "dado", 1);
    check(0x040a, "llama", "luna", 3);
    check(0x0406, "aa", "zz", 3); // Danish: aa as a with ring
    check(0x040c, "cot\xe9", "c\xf4te", 3); // French: the last accent decides
    check(0x0409, "cot\xe9", "c\xf4te", 1);
    printf("sort order: %d failures\n", failures);
    return failures != 0;
}
