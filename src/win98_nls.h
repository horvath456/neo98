// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "win98_arrays.h"
namespace Win98NlsComposite { class UnicodeTable; }
namespace Win98NlsDecompose { class UnicodeTable; }
namespace Win98Nls
{
using U = unsigned;
struct Table
{
    const unsigned char *data = nullptr;
    U size = 0;
    U Half(U offset) const;
    U Offset(U index) const;
    bool Multibyte() const { return Half(0) == 1; }
    bool Lead(U byte) const { return Offset(4) && Half(Offset(4) + (byte & 255) * 2); }
    U Wide(U byte, bool glyphs = false) const;
    U Narrow(U character) const;
    bool Valid() const;
};
inline U Table::Half(U offset) const
{
    return data && offset <= size && size - offset >= 2 ? data[offset] | U(data[offset + 1]) << 8 : 0;
}
inline U Table::Offset(U index) const { return (Half(index * 4) | Half(index * 4 + 2) << 16) * 2; }
inline U Table::Wide(U byte, bool glyphs) const
{
    if (byte > 255 && Multibyte())
    {
        const U base = Offset(4), row = Half(base + (byte >> 8) * 2);
        return row ? Half(base + (row + (byte & 255)) * 2) : Half(Offset(1) + 4);
    }
    U table = glyphs && Offset(3) ? Offset(3) : Offset(2);
    return Half(table + byte * 2);
}
inline U Table::Narrow(U character) const
{
    U table = Offset(5), first = Half(table + (character >> 8) * 2);
    U second = Half(table + (first + ((character >> 4) & 15)) * 2);
    return Half(table + (second + (character & 15)) * 2) & (Multibyte() ? 65535 : 255);
}
inline bool Table::Valid() const
{
    if (!data || size < 512 || Half(0) > 1 || Half(2))
        return false;
    for (U i = 1; i <= 5; ++i)
        if ((i == 1 || i == 2 || i == 5) && (!Offset(i) || Offset(i) >= size))
            return false;
    if (Offset(1) > size - 22 || Offset(2) > size - 512 || Half(Offset(1)) != 1 + Half(0))
        return false;
    if (!Multibyte())
        return true;
    // A DBCS page has a row of 256 WORDs for every nonzero lead entry.
    const U base = Offset(4);
    if (!base || base > size - 512 || Offset(5) > size - 512)
        return false;
    for (U i = 0; i < 256; ++i)
        if (Half(base + i * 2) > (size - 512 - base) / 2)
            return false;
    return true;
}
struct Environment : Win98Arrays::Memory
{
    virtual U Ansi() = 0;
    virtual U Oem() = 0;
    virtual const Table *CodePage(U) = 0;
    virtual const Win98NlsComposite::UnicodeTable *Unicode() { return nullptr; }
    virtual const Win98NlsDecompose::UnicodeTable *Decomposition() { return nullptr; }
    virtual void Error(U) = 0;
    virtual void Unsupported(const char *) = 0;
};
// Native KERNEL32 code page and historical Win98 UTF conversion paths.
U Call(Environment &, U ordinal, const U *args);
} // namespace Win98Nls
