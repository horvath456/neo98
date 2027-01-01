// SPDX-License-Identifier: GPL-2.0-or-later
// The check of a CP_*.NLS file at import (HostWindowsData::codePage), with a
// code page made here: 256 characters, each its own byte value.
#include "host_windows_data.h"
#include "../src/win98_nls.h"
#include "../src/win98_character_type.h"
#include "../src/win98_code_pages.h"
#include <cstdio>
#include <cstring>
#include <functional>

using HostWindowsData::Bytes;

static void Put(Bytes &file, unsigned at, unsigned value)
{
    if (file.size() < at + 2) file.resize(at + 2);
    file[at] = (unsigned char)value;
    file[at + 1] = (unsigned char)(value >> 8);
}

// The layout of the files of Windows: sixteen offsets in words, the
// description, the characters, the way back in three steps, upper and lower
// case and the character types, then the best-fit entries.
static Bytes Page(unsigned best_fit)
{
    Bytes file;
    const unsigned info = 76, wide = 98, back = 610, upper = back + 512 + 32 + 17 * 32, lower = upper + 256,
                   types = lower + 256, fit = types + 512;
    const unsigned offsets[16] = {0, info, wide, 0, 0, back, upper, lower, 0, 0, 0, 0, types, types, types, types};
    for (unsigned i = 0; i < 16; ++i) Put(file, i * 4, offsets[i] / 2);
    Put(file, info, 1);
    for (unsigned i = 1; i < 5; ++i) Put(file, info + i * 2, '?');
    for (unsigned i = 0; i < 256; ++i) Put(file, wide + i * 2, i);
    // Words from `back`: 256 for the high byte, 16 for the row, then the
    // rows. Everything but the first page leads to a row of question marks.
    const unsigned first_row = 256 + 16 + 16, marks = 256 + 16;
    for (unsigned i = 0; i < 256; ++i) Put(file, back + i * 2, 256);
    for (unsigned i = 0; i < 16; ++i) Put(file, back + (256 + i) * 2, first_row + i * 16);
    for (unsigned i = 0; i < 16; ++i) Put(file, back + (marks + i) * 2, '?');
    for (unsigned i = 0; i < 256; ++i) Put(file, back + (first_row + i) * 2, i);
    file.resize(fit + best_fit);
    return file;
}

static Bytes DbcsPage()
{
    Bytes file = Page(0);
    constexpr unsigned info = 76, lead = 4096;
    Put(file, 0, 1);
    Put(file, info, 2);
    Put(file, 16, lead / 2);
    file.resize(lead + 512);
    file[info + 10] = 0x81;
    file[info + 11] = 0xfe;
    for (unsigned byte = 0x81; byte <= 0xfe; ++byte)
        Put(file, lead + byte * 2, 1);
    return file;
}

class NlsEnvironment final : public Win98Nls::Environment
{
    using U = Win98Nls::U;
    Bytes memory = Bytes(256);
    Bytes page = DbcsPage();
    Win98Nls::Table table{page.data(), unsigned(page.size()), 936};

  public:
    unsigned error = 0;
    U Ansi() override { return 936; }
    U Oem() override { return 936; }
    const Win98Nls::Table *CodePage(U number) override { return number == 936 ? &table : nullptr; }
    void Error(U code) override { error = code; }
    void Unsupported(const char *) override { error = 120; }
    bool Read(U address, void *out, U bytes) override
    {
        if (address > memory.size() || bytes > memory.size() - address) return false;
        std::memcpy(out, memory.data() + address, bytes);
        return true;
    }
    bool Write(U address, const void *input, U bytes) override
    {
        if (address > memory.size() || bytes > memory.size() - address) return false;
        std::memcpy(memory.data() + address, input, bytes);
        return true;
    }
    U Resize(U, U, U) override { return 0; }
    bool Free(U, U) override { return false; }
    int Compare(U, U, U, U) override { return 0; }
    void Set(U address, const void *input, U bytes) { Write(address, input, bytes); }
    U Get(U address, U bytes)
    {
        U value = 0;
        Read(address, &value, bytes);
        return value;
    }
    unsigned SystemLocale() { return 0x804; }
    unsigned UserLocale() { return 0x804; }
    unsigned SystemTable() { return 1; }
    unsigned LookupLocale(unsigned) { return 0; }
    const Win98Nls::Table *Table(unsigned descriptor) { return descriptor == 1 ? &table : nullptr; }
    bool Multibyte(unsigned descriptor) { return descriptor == 1 && table.Half(table.Offset(1)) == 2; }
    bool LocaleLead(unsigned descriptor, unsigned byte) {
        return descriptor == 1 && table.Offset(4) && table.Half(table.Offset(4) + byte * 2);
    }
    bool SystemLead(unsigned byte) { return LocaleLead(1, byte); }
    unsigned Read8(unsigned address) { return Get(address, 1); }
    void Write16(unsigned address, unsigned value) { Set(address, &value, 2); }
    unsigned Length(unsigned source) {
        for (unsigned i = 0; i < memory.size(); ++i)
            if (!Read8(source + i)) return i;
        return 0;
    }
    unsigned TypeWord(unsigned descriptor, unsigned type, unsigned index) {
        const auto *page_table = Table(descriptor);
        return page_table ? page_table->Half(page_table->Offset(type == 1 ? 15 : type == 2 ? 16 : 17) + index * 2) : 0;
    }
};

int main()
{
    int failed = 0;
    auto check = [&](const char *what, bool good) {
        if (!good) { ++failed; printf("FAIL %s\n", what); }
    };
    auto taken = [](const std::function<void(Bytes &)> &edit) {
        Bytes file = Page(100);
        edit(file);
        return HostWindowsData::codePage(file);
    };
    const unsigned size = unsigned(Page(0).size());
    // Another edition of the file has other best-fit entries and with them
    // another length (Office XP brings one for CP_1252.NLS).
    for (unsigned more : {0u, 72u, 2000u})
        check("a whole file of any length is taken", HostWindowsData::codePage(Page(more)));
    check("the character types cut short", !taken([&](Bytes &b) { b.resize(size - 2); }));
    check("half a file", !taken([](Bytes &b) { b.resize(b.size() / 2); }));
    check("the header alone", !taken([](Bytes &b) { b.resize(64); }));
    check("an empty file", !taken([](Bytes &b) { b.clear(); }));
    check("a first word that is not zero", !taken([](Bytes &b) { b[0] = 1; }));
    check("an offset behind the end", !taken([](Bytes &b) { b[11] = 0x80; }));
    check("no table of the characters", !taken([](Bytes &b) { Put(b, 8, 0); }));
    check("two bytes for a character", !taken([](Bytes &b) { b[76] = 2; }));
    check("a page of the way back behind the end", !taken([](Bytes &b) { Put(b, 610 + 0x20 * 2, 0xfff0); }));
    check("a row of the way back behind the end", !taken([](Bytes &b) { Put(b, 610 + (256 + 3) * 2, 0xfff0); }));

    check("a structurally valid DBCS page is accepted", HostWindowsData::codePage(DbcsPage()));
    Bytes dbcs_bytes = DbcsPage();
    Win98Nls::Table dbcs{dbcs_bytes.data(), unsigned(dbcs_bytes.size()), 936};
    check("the DBCS NLS table is valid", dbcs.Valid());
    std::string utf8;
    check("CP936 host names decode to UTF-8",
          Win98CodePages::Convert936(std::string("\xd6\xd0", 2), utf8, true) && utf8 == "\xe4\xb8\xad");
    std::string cp936;
    check("UTF-8 host names encode to CP936",
          Win98CodePages::Convert936("\xe4\xb8\xad", cp936, false) && cp936 == std::string("\xd6\xd0", 2));
    check("the ANSI and OEM CP936 pair can be selected", Win98CodePages::Choose(936, 936));
    Win98CodePages::Choose(1252, 850);

    NlsEnvironment nls;
    const Win98Nls::U cp_info_args[] = {936, 80};
    check("GetCPInfo reports the DBCS width and lead-byte range",
          Win98Nls::Call(nls, 318, cp_info_args) == 1 && nls.Get(80, 4) == 2 &&
              nls.Get(86, 2) == 0xfe81 && nls.Get(88, 1) == 0);
    const Win98Nls::U lead_byte_args[] = {936, 0x81};
    const Win98Nls::U trail_byte_args[] = {936, 0x40};
    check("DBCS lead-byte queries use the NLS lead table",
          Win98Nls::Call(nls, 538, lead_byte_args) == 1 && Win98Nls::Call(nls, 538, trail_byte_args) == 0);
    const unsigned char multibyte[] = {0xd6, 0xd0, 0};
    nls.Set(16, multibyte, sizeof multibyte);
    const Win98Nls::U multibyte_to_wide[] = {936, 0, 16, 2, 64, 16, 0, 0};
    check("MultiByteToWideChar decodes a DBCS pair",
          Win98Nls::Call(nls, 594, multibyte_to_wide) == 1 && nls.Get(64, 2) == 0x4e2d && !nls.error);
    const unsigned short wide[] = {0x4e2d, 0};
    nls.Set(16, wide, sizeof wide);
    const Win98Nls::U wide_to_multibyte[] = {936, 0, 16, 1, 64, 16, 0, 0};
    check("WideCharToMultiByte encodes a DBCS pair",
          Win98Nls::Call(nls, 811, wide_to_multibyte) == 2 && nls.Get(64, 2) == 0xd0d6 && !nls.error);
    const Win98Nls::U wide_size_query[] = {936, 0, 16, 1, 0, 0, 0, 0};
    check("WideCharToMultiByte supports a size query",
          Win98Nls::Call(nls, 811, wide_size_query) == 2 && !nls.error);
    const Win98Nls::U multibyte_size_query[] = {936, 0, 64, 2, 0, 0, 0, 0};
    check("MultiByteToWideChar supports a size query",
          Win98Nls::Call(nls, 594, multibyte_size_query) == 1 && !nls.error);
    nls.Set(16, multibyte, 2);
    const unsigned short sentinel = 0xabcd;
    nls.Set(66, &sentinel, 2);
    check("GetStringTypeA classifies a DBCS pair as one character",
          Win98CharacterType::Query(nls, 0x804, 1, 16, 2, 64) == 1 && nls.Get(66, 2) == sentinel);
    const unsigned char dangling_lead = 0x81;
    nls.Set(16, &dangling_lead, 1);
    check("GetStringTypeA rejects a truncated DBCS character",
          Win98CharacterType::Query(nls, 0x804, 1, 16, 1, 64) == 0 && nls.error == 87);
    nls.error = 0;

    // The storage: the bytes behind the file are zero, also after a longer
    // one, and a table set up before the import reads the imported file.
    static const Win98Nls::Table table{OriginalCodePage1252, ResourceCapacity(OriginalCodePage1252)};
    check("no table before the import", !table.Valid());
    check("the longer file is stored", HostWindowsData::copy(OriginalCodePage1252, Page(500)));
    OriginalCodePage1252.bytes[size + 50] = 7;
    check("the shorter file is stored", HostWindowsData::copy(OriginalCodePage1252, Page(0)));
    check("its length is known", OriginalCodePage1252.size == size && !OriginalCodePage1252.bytes[size + 50]);
    check("the table reads it", table.Valid() && table.Wide(0xe4) == 0xe4 && table.Narrow(0xe4) == 0xe4);
    check("a file larger than the storage is refused",
          !HostWindowsData::copy(OriginalCodePage1252, Page(sizeof OriginalCodePage1252.bytes)));
    if (!failed) printf("CODE PAGE IMPORT PASS\n");
    return failed != 0;
}
