// SPDX-License-Identifier: GPL-2.0-or-later
// The check of a CP_*.NLS file at import (HostWindowsData::codePage), with a
// code page made here: 256 characters, each its own byte value.
#include "host_windows_data.h"
#include "../src/win98_nls.h"
#include <cstdio>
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
