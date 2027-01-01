// SPDX-License-Identifier: GPL-2.0-or-later
#include "win98_nls.h"
#include "win98_nls_composite.h"
#include "win98_nls_decompose.h"
namespace Win98Nls
{
U Table::Half(U offset) const
{
    return data && offset <= size && size - offset >= 2 ? data[offset] | U(data[offset + 1]) << 8 : 0;
}
U Table::Offset(U index) const { return (Half(index * 4) | Half(index * 4 + 2) << 16) * 2; }
U Table::Wide(U byte, bool glyphs) const
{
    if (Multibyte() && byte > 255)
    {
        const U lead_table = Offset(4), slot = lead_table ? Half(lead_table + ((byte >> 8) & 255) * 2) : 0;
        if (!slot)
            return Half(Offset(1) + 4);
        return Half(lead_table + (slot + (byte & 255)) * 2);
    }
    U table = glyphs && Offset(3) ? Offset(3) : Offset(2);
    return Half(table + (byte & 255) * 2);
}
U Table::Narrow(U character) const
{
    U table = Offset(5), first = Half(table + (character >> 8) * 2);
    U second = Half(table + (first + ((character >> 4) & 15)) * 2);
    const U value = Half(table + (second + (character & 15)) * 2);
    return Multibyte() ? value : (value & 255);
}
bool Table::Valid() const
{
    if (!data || size < 512 || Half(2))
        return false;
    const U header = Half(0);
    if (header != 0 && header != 1)
        return false;
    for (U i = 1; i <= 5; ++i)
        if ((i == 1 || i == 2 || i == 5 || (header == 1 && i == 4)) && (!Offset(i) || Offset(i) >= size))
            return false;
    if (Offset(1) > size - 22 || Offset(2) > size - 512)
        return false;
    if (header == 1)
        return Offset(4) <= size - 512 && Half(Offset(1)) == 2;
    return Half(Offset(1)) == 1;
}
namespace
{
constexpr U Limit = 1048576;
U Error(Environment &e, U code)
{
    e.Error(code);
    return 0;
}
U Half(Environment &e, U p)
{
    unsigned short value = 0;
    e.Read(p, &value, 2);
    return value;
}
U Byte(Environment &e, U p)
{
    unsigned char value = 0;
    e.Read(p, &value, 1);
    return value;
}
void PutHalf(Environment &e, U p, U value)
{
    unsigned short word = value;
    e.Write(p, &word, 2);
}
void PutByte(Environment &e, U p, U value)
{
    unsigned char byte = value;
    e.Write(p, &byte, 1);
}
const Table *Lookup(Environment &e, U page)
{
    if (!page)
        page = e.Ansi();
    else if (page == 1)
        page = e.Oem();
    return e.CodePage(page);
}
U Length(Environment &e, U p, U count, bool wide)
{
    if (!(count & 0x80000000u))
        return count <= Limit ? count : 0;
    for (U i = 0; i < Limit; ++i)
        if (!(wide ? Half(e, p + i * 2) : Byte(e, p + i)))
            return i + 1;
    return 0;
}
U Info(Environment &e, U page, U out)
{
    if (!out)
        return Error(e, 87);
    if (page >= 60000)
    {
        if (page != 65000 && page != 65001)
            return Error(e, 87);
        e.Word(out, page == 65000 ? 5 : 3);
        PutHalf(e, out + 4, '?');
        for (U i = 6; i < 18; ++i)
            PutByte(e, out + i, 0);
        return 1;
    }
    const auto *table = Lookup(e, page);
    if (!table)
        return Error(e, 87);
    U info = table->Offset(1), fallback = table->Half(info + 2);
    e.Word(out, table->Half(info));
    PutByte(e, out + 4, fallback >> 8 ? fallback >> 8 : fallback);
    PutByte(e, out + 5, fallback >> 8 ? fallback : 0);
    for (U i = 0; i < 12; ++i)
        PutByte(e, out + 6 + i, table->data[info + 10 + i]);
    return 1; // CPINFO's two padding bytes remain untouched, as in Win98.
}
U Utf8Decode(Environment &e, U input, U count, U output, U capacity)
{
    U produced = 0, pending = 0, consumed = 0;
    // Preserve the original Win98 decoder, including partial writes and malformed-byte behavior.
    for (; consumed < count && (!capacity || produced < capacity); ++consumed)
    {
        U byte = Byte(e, input + consumed);
        if (!(byte & 128))
        {
            if (capacity)
                PutHalf(e, output + produced * 2, byte);
            ++produced;
        }
        else if (!(byte & 64))
        {
            if (pending)
            {
                --pending;
                if (capacity)
                    PutHalf(e, output + produced * 2, (Half(e, output + produced * 2) << 6) | (byte & 63));
                if (!pending)
                    ++produced;
            }
        }
        else if (!pending)
        {
            while (byte & 128)
            {
                byte = (byte * 2) & 255;
                ++pending;
            }
            if (capacity)
                PutHalf(e, output + produced * 2, byte >> pending);
            --pending;
        }
        else
        {
            pending = 0;
            ++produced;
        }
    }
    return capacity && consumed < count ? Error(e, 122) : produced;
}
U Utf8Encode(Environment &e, U input, U count, U output, U capacity)
{
    U produced = 0;
    for (U i = 0; i < count; ++i)
    {
        U ch = Half(e, input + i * 2), width = ch < 128 ? 1 : ch < 2048 ? 2 : 3;
        if (capacity && width > capacity - produced)
            return Error(e, 122);
        if (capacity)
        {
            if (width == 1)
                PutByte(e, output + produced, ch);
            else if (width == 2)
            {
                PutByte(e, output + produced, 0xc0 | ch >> 6);
                PutByte(e, output + produced + 1, 0x80 | (ch & 63));
            }
            else
            {
                PutByte(e, output + produced, 0xe0 | ch >> 12);
                PutByte(e, output + produced + 1, 0x80 | ((ch >> 6) & 63));
                PutByte(e, output + produced + 2, 0x80 | (ch & 63));
            }
        }
        produced += width;
    }
    return produced;
}
// UTF-7 (code page 65000) as KERNEL32 of Windows 98 SE converts it,
// measured under QEMU. The decoder takes a character outside base64 as a
// signed byte (80h becomes FF80h), "+-" as "+", ends base64 at any other
// character, dropping the bits that make no character; a "-" that ends it
// goes, any other character is a character of its own ("+!" is "!").
int Base64Digit(U byte)
{
    if (byte >= 'A' && byte <= 'Z') return int(byte - 'A');
    if (byte >= 'a' && byte <= 'z') return int(byte - 'a' + 26);
    if (byte >= '0' && byte <= '9') return int(byte - '0' + 52);
    return byte == '+' ? 62 : byte == '/' ? 63 : -1;
}
U Utf7Decode(Environment &e, U input, U count, U output, U capacity)
{
    U produced = 0, bits = 0, held = 0;
    bool shifted = false;
    auto put = [&](U ch) {
        if (capacity && produced >= capacity)
            return false;
        if (capacity)
            PutHalf(e, output + produced * 2, ch);
        ++produced;
        return true;
    };
    for (U i = 0; i < count; ++i)
    {
        const U byte = Byte(e, input + i);
        if (shifted)
        {
            const int digit = Base64Digit(byte);
            if (digit >= 0)
            {
                held = (held << 6 | U(digit)) & 0xffffff;
                bits += 6;
                if (bits >= 16)
                {
                    bits -= 16;
                    if (!put((held >> bits) & 0xffff))
                        return Error(e, 122);
                }
                continue;
            }
            shifted = false;
            bits = held = 0;
            if (byte == '-')
                continue;
        }
        else if (byte == '+')
        {
            if (i + 1 < count && Byte(e, input + i + 1) == '-')
            {
                ++i;
                if (!put('+'))
                    return Error(e, 122);
                continue;
            }
            shifted = true;
            continue;
        }
        if (!put(U(int(static_cast<signed char>(byte))) & 0xffff))
            return Error(e, 122);
    }
    return produced;
}
// The encoder writes the characters of RFC 2152's set D, space, tab, CR, LF
// and the terminator as themselves, "+" as "+-", and every other character
// in base64 ("!" and "~" too), closing each run with "-".
bool Utf7Direct(U ch)
{
    if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))
        return true;
    switch (ch)
    {
    case 0: case '\t': case '\n': case '\r': case ' ': case '\'': case '(': case ')': case ',': case '-': case '.':
    case '/': case ':': case '?':
        return true;
    default:
        return false;
    }
}
U Utf7Encode(Environment &e, U input, U count, U output, U capacity)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    U produced = 0, bits = 0, held = 0;
    bool shifted = false, full = false;
    auto put = [&](U byte) {
        if (capacity && produced >= capacity)
            full = true;
        else if (capacity)
            PutByte(e, output + produced, byte);
        ++produced;
    };
    auto close = [&] {
        if (bits)
            put(digits[(held << (6 - bits)) & 63]);
        put('-');
        shifted = false;
        bits = held = 0;
    };
    for (U i = 0; i < count; ++i)
    {
        const U ch = Half(e, input + i * 2);
        if (Utf7Direct(ch))
        {
            if (shifted)
                close();
            put(ch);
            continue;
        }
        if (ch == '+' && !shifted)
        {
            put('+');
            put('-');
            continue;
        }
        if (!shifted)
        {
            put('+');
            shifted = true;
        }
        held = (held << 16 | ch) & 0xffffff;
        bits += 16;
        while (bits >= 6)
        {
            bits -= 6;
            put(digits[(held >> bits) & 63]);
        }
    }
    if (shifted)
        close();
    return full ? Error(e, 122) : produced;
}
U Convert(Environment &e, const U *a, bool wide)
{
    U page = a[0], flags = a[1], input = a[2], count = a[3], output = a[4], capacity = a[5];
    bool unicode = page >= 60000;
    const Table *table = unicode ? nullptr : Lookup(e, page);
    if ((!unicode && !table) || (unicode && page != 65000 && page != 65001) || !count ||
        (capacity & 0x80000000u) || !input || (capacity && !output) ||
        (input == output && (!unicode || capacity)) || (wide && unicode && (a[6] || a[7])))
        return Error(e, 87);
    if ((unicode && flags) ||
        (!unicode && (wide ? ((!(flags & 0x200) && (flags & 0x70)) || (flags & 0xfffff98fu))
                           : ((flags & 0xfffffff0u) || ((flags & 1) && (flags & 2))))))
        return Error(e, 1004);
    count = Length(e, input, count, wide);
    if (!count)
        return Error(e, 87);
    // the SBCS-to-UTF16 path computes an end pointer in
    // DWORD arithmetic. Its plain loop halves the signed byte capacity;
    // the decomposition loop instead compares unsigned end pointers.
    if (!unicode && !wide && capacity &&
        ((!(flags & 2) && (capacity & 0x40000000u)) ||
         ((flags & 2) && output + capacity * 2 <= output)))
        return Error(e, 122);
    if (unicode && page == 65000)
        return wide ? Utf7Encode(e, input, count, output, capacity)
                    : Utf7Decode(e, input, count, output, capacity);
    if (unicode)
        return wide ? Utf8Encode(e, input, count, output, capacity)
                    : Utf8Decode(e, input, count, output, capacity);
    if (table->Multibyte())
    {
        const U info = table->Offset(1);
        U produced = 0;
        if (!wide)
        {
            const U fallback = table->Half(info + 4), original = table->Half(info + 8);
            for (U i = 0; i < count; ++i)
            {
                if (capacity && produced == capacity)
                    return Error(e, 122);
                U code = Byte(e, input + i);
                const bool lead = table->Lead(code);
                if (lead && i + 1 < count && Byte(e, input + i + 1))
                    code = (code << 8) | Byte(e, input + ++i);
                const U ch = lead && code < 256 ? fallback : table->Wide(code, flags & 4);
                if ((flags & 8) && ((ch == fallback && code != original) || (ch >= 0xe000 && ch < 0xf900)))
                    return Error(e, 1113);
                if (capacity)
                    PutHalf(e, output + produced * 2, ch);
                ++produced;
            }
            return produced;
        }
        const U fallback = table->Half(info + 2), original = table->Half(info + 6);
        U replacement = a[6] ? Byte(e, a[6]) : fallback;
        if (a[6] && table->Lead(replacement))
            replacement = (replacement << 8) | Byte(e, a[6] + 1);
        if (a[7])
            e.Word(a[7], 0);
        for (U i = 0; i < count; ++i)
        {
            const U ch = Half(e, input + i * 2);
            U code = table->Narrow(ch);
            if ((code == fallback && ch != original) || ((flags & 0x400) && table->Wide(code) != ch))
            {
                if (a[7])
                    e.Word(a[7], 1);
                code = replacement;
            }
            const U bytes = code > 255 ? 2 : 1;
            if (capacity && bytes > capacity - produced)
                return Error(e, 122);
            if (capacity)
            {
                if (bytes == 2)
                    PutByte(e, output + produced, code >> 8);
                PutByte(e, output + produced + bytes - 1, code);
            }
            produced += bytes;
        }
        return produced;
    }
    if (wide && (flags & 0x200))
    {
        const auto *composition = e.Unicode();
        if (!composition || !composition->Valid())
        {
            e.Unsupported("NLS Unicode composition data unavailable");
            return 0;
        }
        return Win98NlsComposite::Convert(e, *table, *composition, flags, input, count, output,
                                          capacity, a[6], a[7]);
    }
    if (!wide && (flags & 2))
    {
        const auto *decomposition = e.Decomposition();
        if (!decomposition || !decomposition->Valid())
        {
            e.Unsupported("NLS Unicode decomposition data unavailable");
            return 0;
        }
        return Win98NlsDecompose::Convert(e, *table, *decomposition, flags, input, count, output, capacity);
    }
    U amount = !capacity || count <= capacity ? count : capacity;
    if (!wide)
    {
        U info = table->Offset(1), fallback = table->Half(info + 4), fallback_byte = table->Half(info + 8);
        for (U i = 0; i < amount; ++i)
        {
            U byte = Byte(e, input + i), ch = table->Wide(byte, flags & 4);
            if (capacity)
                PutHalf(e, output + i * 2, ch);
            if ((flags & 8) && ((ch == fallback && Byte(e, input + i) != fallback_byte) ||
                                (ch > 0xdfff && ch < 0xf900)))
                return Error(e, 1113);
        }
    }
    else
    {
        U info = table->Offset(1), fallback = table->Half(info + 2), original = table->Half(info + 6);
        U replacement = a[6] ? Byte(e, a[6]) : fallback;
        if (a[7])
            e.Word(a[7], 0);
        if (capacity || a[6] || a[7])
            for (U i = 0; i < amount; ++i)
            {
                U ch = Half(e, input + i * 2), byte = table->Narrow(ch);
                if ((flags & 0x400) && table->Wide(byte) != ch)
                    byte = fallback;
                if (byte == (fallback & 255) && ch != original)
                {
                    if (a[7])
                        e.Word(a[7], 1);
                    if (capacity)
                        byte = replacement;
                }
                if (capacity)
                    PutByte(e, output + i, byte);
            }
    }
    return amount < count ? Error(e, 122) : amount;
}
} // namespace
U Call(Environment &e, U ordinal, const U *a)
{
    if (ordinal == 312)
        return e.Ansi();
    if (ordinal == 406)
        return e.Oem();
    if (ordinal == 318)
        return Info(e, a[0], a[1]);
    if (ordinal == 537 || ordinal == 538)
    {
        // / : classify the low byte through the optional lead-byte table.
        const auto *table = Lookup(e, ordinal == 537 ? 0 : a[0]);
        if (!table) return Error(e, ordinal == 537 ? 2 : 87);
        return table->Lead(a[ordinal == 537 ? 0 : 1]);
    }
    if (ordinal == 594 || ordinal == 811)
        return Convert(e, a, ordinal == 811);
    return 0;
}
} // namespace Win98Nls
