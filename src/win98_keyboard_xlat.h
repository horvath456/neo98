// SPDX-License-Identifier: GPL-2.0-or-later
// The ANSI and OEM translation tables of KEYBOARD.DRV.
//
// Windows 95 and 98 translate between the ANSI and the OEM code page in two
// ways. The 32-bit CharToOem and OemToChar go through Unicode and the NLS
// tables of KERNEL32. The 16-bit AnsiToOem, OemToAnsi, AnsiToOemBuff and
// OemToAnsiBuff of KEYBOARD.DRV (ordinals 5, 6, 134 and 135) look the
// characters from 80h up in two tables of the driver's code and keep those
// below 80h; USER makes CF_OEMTEXT out of CF_TEXT on the clipboard, and back,
// with them. The two ways differ: the driver keeps 80h, 81h, 8Dh to 90h, 9Dh
// and 9Eh as they are, makes 95h (the bullet) F9h and A0h (the no-break
// space) a space, where CharToOem gives "?" and FFh. Paste of the MS-DOS
// window types CF_OEMTEXT, so a DOS program gets the driver's characters.
//
// The tables are found the way the driver uses them: AnsiToOemBuff and
// OemToAnsiBuff load the address of their table with `mov bx, imm16`
// (BBh) before the loop that translates a byte from 80h up with it.
#pragma once

namespace Win98KeyboardXlat
{
struct Tables
{
    unsigned char to_oem[128];  // ANSI 80h-FFh
    unsigned char to_ansi[128]; // OEM 80h-FFh
};

namespace Detail
{
inline unsigned Word(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
inline unsigned Dword(const unsigned char *p) { return Word(p) | Word(p + 2) << 16; }

// The segment and offset of an exported ordinal, from the NE entry table.
inline bool Entry(const unsigned char *image, unsigned size, unsigned ne, unsigned ordinal, unsigned &segment,
                  unsigned &offset)
{
    unsigned p = ne + Word(image + ne + 4), n = 1;
    while (p < size)
    {
        const unsigned count = image[p], kind = p + 1 < size ? image[p + 1] : 0;
        if (!count) return false;
        p += 2;
        for (unsigned i = 0; i < count; ++i, ++n)
        {
            if (kind == 0) continue;
            const unsigned bytes = kind == 0xff ? 6 : 3;
            if (p + bytes > size) return false;
            if (n == ordinal)
            {
                segment = kind == 0xff ? image[p + 3] : kind;
                offset = Word(image + p + (kind == 0xff ? 4 : 1));
                return true;
            }
            p += bytes;
        }
    }
    return false;
}

// The 128 bytes of the table the ordinal's code loads into BX, from 80h on.
inline bool Table(const unsigned char *image, unsigned size, unsigned ne, unsigned ordinal, unsigned char (&out)[128])
{
    unsigned segment = 0, offset = 0;
    if (!Entry(image, size, ne, ordinal, segment, offset)) return false;
    const unsigned segments = Word(image + ne + 0x1c), table = ne + Word(image + ne + 0x22),
                   shift = Word(image + ne + 0x32);
    if (!segment || segment > segments || table + segment * 8 > size || shift > 16) return false;
    const unsigned char *record = image + table + (segment - 1) * 8;
    const unsigned start = Word(record) << shift, length = Word(record + 2) ? Word(record + 2) : 0x10000;
    if (start >= size || start + length > size || offset >= length) return false;
    const unsigned char *code = image + start;
    for (unsigned i = offset; i + 3 <= length && i < offset + 48; ++i)
        if (code[i] == 0xbb)
        {
            const unsigned base = Word(code + i + 1);
            if (base + 0x100 > length) return false;
            for (unsigned c = 0; c < 128; ++c) out[c] = code[base + 0x80 + c];
            return true;
        }
    return false;
}
} // namespace Detail

// The tables of the driver's file, false when it has none that can be found.
inline bool Read(const unsigned char *image, unsigned size, Tables &out)
{
    using namespace Detail;
    if (size < 0x40 || image[0] != 'M' || image[1] != 'Z') return false;
    const unsigned ne = Dword(image + 0x3c);
    if (ne + 0x40 > size || image[ne] != 'N' || image[ne + 1] != 'E') return false;
    return Table(image, size, ne, 134, out.to_oem) && Table(image, size, ne, 135, out.to_ansi);
}

// A NUL-terminated text through a table, the terminator included.
inline void Translate(const Tables &tables, const unsigned char *from, unsigned char *to, bool to_oem)
{
    const unsigned char *table = to_oem ? tables.to_oem : tables.to_ansi;
    do *to++ = *from < 0x80 ? *from : table[*from - 0x80];
    while (*from++);
}
} // namespace Win98KeyboardXlat
