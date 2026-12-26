// SPDX-License-Identifier: GPL-2.0-or-later
// Raw Deflate (RFC 1951) for the pages of a program packed with Shrinker
// (src/x86_shrinker_vxd.cpp). The input comes out of a file, so every read,
// table and distance is checked.
#pragma once
namespace Shrinker
{
class Inflater
{
    const unsigned char *in, *end;
    unsigned char *out;
    unsigned capacity, done = 0, bits = 0, held = 0;
    bool bad = false;
    struct Codes
    {
        unsigned short count[16], symbol[288];
        // False when the lengths claim more codes than there are.
        bool Build(const unsigned char *length, unsigned n)
        {
            unsigned short at[16];
            for (auto &c : count) c = 0;
            for (unsigned i = 0; i < n; ++i) ++count[length[i]];
            count[0] = 0;
            int left = 1;
            for (unsigned i = 1; i < 16; ++i)
                if ((left = left * 2 - count[i]) < 0) return false;
            at[1] = 0;
            for (unsigned i = 1; i < 15; ++i) at[i + 1] = (unsigned short)(at[i] + count[i]);
            for (unsigned i = 0; i < n; ++i)
                if (length[i]) symbol[at[length[i]]++] = (unsigned short)i;
            return true;
        }
    } literals, distances;
    unsigned Bits(unsigned n)
    {
        while (held < n)
        {
            if (in == end) { bad = true; return 0; }
            bits |= (unsigned)*in++ << held;
            held += 8;
        }
        const unsigned value = bits & ((1u << n) - 1);
        bits >>= n;
        held -= n;
        return value;
    }
    unsigned Symbol(const Codes &codes)
    {
        int code = 0, first = 0, index = 0;
        for (unsigned length = 1; length < 16 && !bad; ++length)
        {
            code |= (int)Bits(1);
            const int count = codes.count[length];
            if (code - first < count) return codes.symbol[index + code - first];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        bad = true;
        return 0;
    }
    void Stored()
    {
        bits = held = 0;
        if (end - in < 4) { bad = true; return; }
        const unsigned size = in[0] | in[1] << 8, check = in[2] | in[3] << 8;
        in += 4;
        if ((size ^ check) != 0xffff || (unsigned)(end - in) < size || capacity - done < size) { bad = true; return; }
        for (unsigned i = 0; i < size; ++i) out[done++] = *in++;
    }
    bool Tables(bool fixed)
    {
        unsigned char length[320] = {};
        if (fixed)
        {
            for (unsigned i = 0; i < 288; ++i) length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            for (unsigned i = 0; i < 30; ++i) length[288 + i] = 5;
            return literals.Build(length, 288) && distances.Build(length + 288, 30);
        }
        static const unsigned char order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        const unsigned nl = Bits(5) + 257, nd = Bits(5) + 1, nc = Bits(4) + 4;
        if (bad || nl > 286 || nd > 30) return false;
        for (unsigned i = 0; i < nc; ++i) length[order[i]] = (unsigned char)Bits(3);
        if (bad || !literals.Build(length, 19)) return false;
        for (auto &l : length) l = 0;
        for (unsigned i = 0; i < nl + nd;)
        {
            const unsigned symbol = Symbol(literals);
            if (bad) return false;
            if (symbol < 16) { length[i++] = (unsigned char)symbol; continue; }
            if (symbol == 16 && !i) return false;
            const unsigned char value = symbol == 16 ? length[i - 1] : 0;
            unsigned repeat = symbol == 16 ? 3 + Bits(2) : symbol == 17 ? 3 + Bits(3) : 11 + Bits(7);
            if (bad || i + repeat > nl + nd) return false;
            while (repeat--) length[i++] = value;
        }
        return length[256] && literals.Build(length, nl) && distances.Build(length + nl, nd);
    }
    void Block()
    {
        static const unsigned short base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51,
                                                59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const unsigned char extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4,
                                                5, 5, 5, 5, 0};
        static const unsigned short far[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513,
                                               769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        while (!bad)
        {
            unsigned symbol = Symbol(literals);
            if (bad || symbol == 256) return;
            if (symbol < 256)
            {
                if (done == capacity) { bad = true; return; }
                out[done++] = (unsigned char)symbol;
                continue;
            }
            symbol -= 257;
            if (symbol >= 29) { bad = true; return; }
            unsigned size = base[symbol] + Bits(extra[symbol]);
            symbol = Symbol(distances);
            if (bad || symbol >= 30) { bad = true; return; }
            const unsigned distance = far[symbol] + Bits(symbol < 2 ? 0 : symbol / 2 - 1);
            if (bad || distance > done || size > capacity - done) { bad = true; return; }
            for (; size; --size, ++done) out[done] = out[done - distance];
        }
    }

  public:
    // True when the stream is whole and gives exactly `size` bytes.
    bool Run(const unsigned char *source, unsigned bytes, unsigned char *target, unsigned size)
    {
        in = source; end = source + bytes; out = target; capacity = size;
        done = bits = held = 0;
        bad = false;
        for (bool last = false; !last && !bad;)
        {
            last = Bits(1) != 0;
            const unsigned kind = Bits(2);
            if (bad || kind == 3) return false;
            if (!kind) Stored();
            else if (!Tables(kind == 1)) return false;
            else Block();
        }
        return !bad && done == size;
    }
};
}
