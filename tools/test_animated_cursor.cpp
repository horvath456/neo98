// SPDX-License-Identifier: GPL-2.0-or-later
// src/win98_animated_cursor.h: the chunks of an animated cursor file and the
// step shown at a time (tools/test_animated_cursor.py).
#include "../src/win98_animated_cursor.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
using Bytes = std::vector<unsigned char>;
void Put32(Bytes &b, unsigned v)
{
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<unsigned char>(v >> (8 * i)));
}
void Chunk(Bytes &b, const char *tag, const Bytes &body)
{
    b.insert(b.end(), tag, tag + 4);
    Put32(b, unsigned(body.size()));
    b.insert(b.end(), body.begin(), body.end());
    if (body.size() & 1) b.push_back(0);
}
Bytes Words(std::initializer_list<unsigned> values)
{
    Bytes b;
    for (unsigned v : values) Put32(b, v);
    return b;
}
// frames: the bytes of each icon chunk; sequence and rates may be empty.
Bytes File(const std::vector<Bytes> &frames, unsigned steps, unsigned rate, unsigned flags,
           std::initializer_list<unsigned> sequence, std::initializer_list<unsigned> rates, bool info = false,
           unsigned declared = 0)
{
    Bytes form = {'A', 'C', 'O', 'N'};
    if (info)
    {
        Bytes list = {'I', 'N', 'F', 'O'};
        Chunk(list, "INAM", Bytes{'b', 'u', 's', 'y', 0});
        Chunk(form, "LIST", list);
    }
    Chunk(form, "anih", Words({36, declared ? declared : unsigned(frames.size()), steps, 0, 0, 0, 0, rate, flags}));
    if (rates.size()) Chunk(form, "rate", Words(rates));
    if (sequence.size()) Chunk(form, "seq ", Words(sequence));
    Bytes list = {'f', 'r', 'a', 'm'};
    for (const auto &frame : frames) Chunk(list, "icon", frame);
    Chunk(form, "LIST", list);
    Bytes file = {'R', 'I', 'F', 'F'};
    Put32(file, unsigned(form.size()));
    file.insert(file.end(), form.begin(), form.end());
    return file;
}
} // namespace

int main()
{
    namespace AC = Win98AnimatedCursor;
    const Bytes one = {1, 2, 3}, two = {4, 5, 6, 7};
    // Two frames in three steps, a sequence and rates of its own; an odd
    // frame is padded, an INFO list before the header is skipped.
    {
        const Bytes file = File({one, two}, 3, 10, 3, {0, 1, 1}, {10, 20, 30}, true);
        AC::Header header;
        assert(AC::IsRiff(file.data(), unsigned(file.size())));
        assert(AC::Parse(file.data(), unsigned(file.size()), header));
        assert(header.frames == 2 && header.steps == 3 && header.rate == 10 && header.flags == 3);
        AC::Frame frames[2];
        unsigned sequence[3], rates[3];
        assert(AC::Parse(file.data(), unsigned(file.size()), header, frames, sequence, rates));
        assert(frames[0].size == 3 && !memcmp(frames[0].bytes, one.data(), 3));
        assert(frames[1].size == 4 && !memcmp(frames[1].bytes, two.data(), 4));
        assert(sequence[0] == 0 && sequence[1] == 1 && sequence[2] == 1);
        assert(rates[0] == 10 && rates[1] == 20 && rates[2] == 30);
        // 60 jiffies a cycle: 0..9 the first step, 10..29 the second, 30..59 the third, then again.
        auto at = [&](double jiffies) { return AC::StepAt(rates, 3, (unsigned long long)(jiffies * 1000000 / 60)); };
        assert(at(0) == 0 && at(9.5) == 0 && at(10.5) == 1 && at(29.5) == 1 && at(30.5) == 2 && at(59.5) == 2);
        assert(at(60.5) == 0 && at(70.5) == 1);
    }
    // Without a sequence chunk the steps show the frames in order, at the
    // default rate when there is no rate chunk either.
    {
        const Bytes file = File({one, two}, 2, 7, 1, {}, {});
        AC::Header header;
        AC::Frame frames[2];
        unsigned sequence[2], rates[2];
        assert(AC::Parse(file.data(), unsigned(file.size()), header, frames, sequence, rates));
        assert(sequence[0] == 0 && sequence[1] == 1 && rates[0] == 7 && rates[1] == 7);
    }
    // What is refused: more steps than frames without a sequence, a sequence
    // that names a frame that is not there, frames that are not icons, fewer
    // icon chunks than the header says, a chunk longer than the file, and a
    // form that is not ACON.
    {
        AC::Frame frames[4];
        unsigned sequence[4], rates[4];
        AC::Header header;
        Bytes file = File({one, two}, 3, 7, 1, {}, {});
        assert(!AC::Parse(file.data(), unsigned(file.size()), header, frames, sequence, rates));
        file = File({one, two}, 2, 7, 3, {0, 2}, {});
        assert(!AC::Parse(file.data(), unsigned(file.size()), header, frames, sequence, rates));
        file = File({one, two}, 2, 7, 2, {0, 1}, {});
        assert(!AC::Parse(file.data(), unsigned(file.size()), header, frames, sequence, rates));
        file = File({one}, 1, 7, 1, {}, {}, false, 2);
        assert(AC::Parse(file.data(), unsigned(file.size()), header) && header.frames == 2);
        assert(!AC::Parse(file.data(), unsigned(file.size()), header, frames, sequence, rates));
        Bytes broken = File({one, two}, 2, 7, 1, {}, {});
        for (unsigned i = 0; i + 8 < broken.size(); ++i)
            if (!memcmp(broken.data() + i, "anih", 4)) broken[i + 5] = 0x7f; // its length
        assert(!AC::Parse(broken.data(), unsigned(broken.size()), header));
        Bytes other = File({one}, 1, 7, 1, {}, {});
        memcpy(other.data() + 8, "AVI ", 4);
        assert(!AC::IsRiff(other.data(), unsigned(other.size())) && !AC::Parse(other.data(), unsigned(other.size()), header));
        Bytes truncated = File({one, two}, 2, 7, 1, {}, {});
        truncated.resize(truncated.size() - 6);
        assert(!AC::Parse(truncated.data(), unsigned(truncated.size()), header, frames, sequence, rates));
    }
    puts("ANIMATED CURSOR PASS: header, frames, sequence, rates, steps in time, broken files");
    return 0;
}
