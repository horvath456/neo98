// SPDX-License-Identifier: GPL-2.0-or-later
// src/win98_dos_country.h: COUNTRY= lines of CONFIG.SYS, and the tables of a
// COUNTRY.SYS made here (tools/test_dos_country.py).
#include "win98_dos_country.h"
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
static int failures;
static void Check(bool ok, const char *what) { if (!ok) { printf("DOS COUNTRY FAIL %s\n", what); ++failures; } }
static void Line(const char *text, bool found, unsigned number, unsigned page)
{
    unsigned n = 0, p = 0;
    const bool got = Win98DosCountry::Line(text, unsigned(strlen(text)), n, p);
    Check(got == found && (!found || (n == number && p == page)), text);
}
using Bytes = std::vector<unsigned char>;
static void Word(Bytes &b, unsigned v) { b.push_back(v & 0xff); b.push_back(v >> 8 & 0xff); }
static void Dword(Bytes &b, unsigned v) { Word(b, v & 0xffff); Word(b, v >> 16); }
static void Put(Bytes &b, size_t at, unsigned v) { for (int i = 0; i < 4; ++i) b[at + i] = v >> (8 * i) & 0xff; }
// Two entries, 007/866 and 007/850, with the three tables each.
static Bytes File()
{
    Bytes b{0xff, 'C', 'O', 'U', 'N', 'T', 'R', 'Y'};
    b.resize(0x13);
    Dword(b, 0x17);
    Word(b, 2);
    size_t info[2];
    for (unsigned page : {866u, 850u})
    {
        Word(b, 12); Word(b, 7); Word(b, page); Word(b, 0); Word(b, 0);
        info[page == 850] = b.size();
        Dword(b, 0);
    }
    for (unsigned page : {866u, 850u})
    {
        Put(b, info[page == 850], unsigned(b.size()));
        Word(b, 3);
        size_t place[3];
        const unsigned ids[] = {1, 6, 2}, sizes[] = {0x26, 256, 128};
        for (unsigned i = 0; i < 3; ++i) { Word(b, 6); Word(b, ids[i]); place[i] = b.size(); Dword(b, 0); }
        for (unsigned i = 0; i < 3; ++i)
        {
            Put(b, place[i], unsigned(b.size()));
            b.push_back(0xff);
            for (unsigned k = 0; k < 7; ++k) b.push_back('X');
            Word(b, sizes[i]);
            for (unsigned k = 0; k < sizes[i]; ++k) b.push_back((unsigned char)(k + page + i));
        }
    }
    return b;
}
int main(int argc, char **argv)
{
    Line("device=C:\\WINDOWS\\COMMAND\\display.sys con=(ega,,1)\r\nCountry=007,866,C:\\WINDOWS\\COMMAND\\country.sys\r\n", true, 7, 866);
    Line("COUNTRY = 49 , 850", true, 49, 850);
    Line("country=33\n", true, 33, 0);
    Line("country=034,,C:\\COUNTRY.SYS\n", true, 34, 0);
    Line("REM COUNTRY=049,850\nFILES=40\n", false, 0, 0);
    Line("COUNTRYX=049\n", false, 0, 0);
    Line("COUNTRY=\n", false, 0, 0);
    Line("", false, 0, 0);
    const Bytes file = File();
    Win98DosCountry::Table t;
    Check(Win98DosCountry::Read(file.data(), unsigned(file.size()), 7, 850, t) && t.number == 7 && t.page == 850 &&
          t.info[1] == (unsigned char)(851) && t.order[0] == (unsigned char)(851) && t.upper[127] == (unsigned char)(850 + 2 + 127), "entry with its page");
    Win98DosCountry::Table first;
    Check(Win98DosCountry::Read(file.data(), unsigned(file.size()), 7, 0, first) && first.page == 866, "first page of a country");
    Win98DosCountry::Table none;
    Check(!Win98DosCountry::Read(file.data(), unsigned(file.size()), 49, 850, none) && !none.number, "a country it does not have");
    // A file cut off anywhere is refused or whole, never read past its end.
    for (unsigned size = 0; size < file.size(); ++size)
    {
        const Bytes cut(file.begin(), file.begin() + size);
        Win98DosCountry::Table part;
        if (Win98DosCountry::Read(cut.data(), size, 7, 850, part)) Check(false, "a cut file");
    }
    // A COUNTRY.SYS of a drive C:, with the country and the page to show.
    if (argc == 4)
    {
        Bytes real;
        if (FILE *f = fopen(argv[1], "rb")) { for (int c; (c = fgetc(f)) >= 0;) real.push_back((unsigned char)c); fclose(f); }
        Win98DosCountry::Table r;
        const bool ok = Win98DosCountry::Read(real.data(), unsigned(real.size()), unsigned(atoi(argv[2])), unsigned(atoi(argv[3])), r);
        printf("%d %u %u date %u '%c' thousands '%c' decimal '%c' upper(a0)=%02x\n", ok, r.number, r.page, r.info[4], r.info[0x0f], r.info[0x0b], r.info[0x0d], r.upper[0x20]);
    }
    if (!failures) printf("DOS COUNTRY PASS\n");
    return failures != 0;
}
