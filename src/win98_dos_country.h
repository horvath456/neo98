// SPDX-License-Identifier: GPL-2.0-or-later
// The country of DOS: COUNTRY= of CONFIG.SYS names it with its code page
// ("Country=007,866,C:\WINDOWS\COMMAND\country.sys"), and COUNTRY.SYS has
// how that country writes dates, times and numbers, its capitals and its
// order of the characters. Without the line DOS has country 001 with page
// 437. COUNTRY.SYS: the header "\xFFCOUNTRY", the entry table at the
// doubleword +13h (a word count, then records of a word length, country,
// code page, two words and the doubleword offset of the information table),
// the information table (a word count, then records of a word length, the
// identifier and a doubleword offset), each table behind an eight byte name
// and a word size.
#pragma once
#include <string.h>
namespace Win98DosCountry
{
struct Table
{
    unsigned number = 0, page = 0;    // 0: not known
    unsigned char info[0x26] = {};    // INT 21h 6501h: country, code page, then what 38h answers
    unsigned char upper[128] = {};    // the capitals of the characters from 80h
    unsigned char order[256] = {};    // the collating table
};
// The first COUNTRY= of a CONFIG.SYS; `page` is 0 when the line has none.
inline bool Line(const char *text, unsigned size, unsigned &number, unsigned &page)
{
    for (unsigned at = 0; at < size;)
    {
        unsigned end = at;
        while (end < size && text[end] != '\n' && text[end] != '\r') ++end;
        while (at < end && (text[at] == ' ' || text[at] == '\t')) ++at;
        static const char word[] = "COUNTRY";
        unsigned i = 0;
        while (i < 7 && at + i < end && (text[at + i] & 0xdf) == word[i]) ++i;
        at += i;
        while (i == 7 && at < end && (text[at] == ' ' || text[at] == '\t')) ++at;
        if (i == 7 && at < end && text[at] == '=')
        {
            unsigned value[2] = {};
            ++at;
            for (unsigned k = 0; k < 2; ++k)
            {
                while (at < end && (text[at] == ' ' || text[at] == '\t')) ++at;
                while (at < end && text[at] >= '0' && text[at] <= '9' && value[k] < 100000) value[k] = value[k] * 10 + unsigned(text[at++] - '0');
                while (at < end && (text[at] == ' ' || text[at] == '\t')) ++at;
                if (at >= end || text[at] != ',') break;
                ++at;
            }
            number = value[0];
            page = value[1];
            return number != 0;
        }
        at = end + 1;
    }
    return false;
}
// The entry of `number` with `page` (0: its first one) in a COUNTRY.SYS.
inline bool Read(const unsigned char *data, unsigned size, unsigned number, unsigned page, Table &out)
{
    auto word = [&](unsigned at) { return at < size && size - at >= 2 ? unsigned(data[at] | data[at + 1] << 8) : 0u; };
    auto dword = [&](unsigned at) { return at < size && size - at >= 4 ? word(at) | word(at + 2) << 16 : 0u; };
    if (size < 0x17 || memcmp(data, "\xff" "COUNTRY", 8)) return false;
    const unsigned entries = dword(0x13), count = word(entries);
    for (unsigned i = 0, at = entries + 2; i < count && at < size && size - at >= 14; ++i, at += word(at) + 2)
    {
        if (word(at + 2) != number || (page && word(at + 4) != page)) continue;
        unsigned found[8] = {};
        const unsigned info = dword(at + 10);
        if (info >= size) return false;
        for (unsigned j = 0, n = word(info); j < n && size - info >= 10 && j * 8 <= size - info - 10; ++j)
        {
            const unsigned id = word(info + 2 + j * 8 + 2), where = dword(info + 2 + j * 8 + 4);
            if (id < 8 && where < size && size - where >= 10 && data[where] == 0xff) found[id] = where + 8;
        }
        auto whole = [&](unsigned id, unsigned bytes) {
            return found[id] && word(found[id]) == bytes && size - found[id] >= 2 + bytes;
        };
        if (!whole(1, sizeof out.info) || !whole(2, sizeof out.upper) || !whole(6, sizeof out.order)) return false;
        out.number = number;
        out.page = word(at + 4);
        memcpy(out.info, data + found[1] + 2, sizeof out.info);
        memcpy(out.upper, data + found[2] + 2, sizeof out.upper);
        memcpy(out.order, data + found[6] + 2, sizeof out.order);
        return true;
    }
    return false;
}
} // namespace Win98DosCountry
