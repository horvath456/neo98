// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
// An animated cursor file (.ani): a RIFF form of type ACON. USER loads one
// with LoadImage and LR_LOADFROMFILE, LoadCursorFromFile and the cursors of
// a pointer scheme. Its chunks:
//
//   anih  the header, 36 bytes: its own size, the number of frames, the
//         number of steps, width, height, bit count, planes, the default
//         rate in jiffies (1/60 s) and the flags (1: the frames are icon or
//         cursor files, 2: a sequence chunk orders the steps)
//   rate  one rate in jiffies per step
//   seq   one frame index per step
//   LIST  of type fram, holding one icon chunk per frame, each a whole
//         .ico or .cur file
//
// Chunks are padded to an even length; other chunks (LIST INFO with the
// title and the author) are skipped. Without a sequence the steps show the
// frames in order, so there are no more steps than frames.
namespace Win98AnimatedCursor
{
inline unsigned Read32(const unsigned char *p)
{
    return unsigned(p[0]) | unsigned(p[1]) << 8 | unsigned(p[2]) << 16 | unsigned(p[3]) << 24;
}
inline bool Tag(const unsigned char *p, const char *tag)
{
    return p[0] == uint8_t(tag[0]) && p[1] == uint8_t(tag[1]) && p[2] == uint8_t(tag[2]) && p[3] == uint8_t(tag[3]);
}
constexpr unsigned IconFrames = 1, Sequenced = 2;
// The most frames and steps a file may have here; the cursors of Windows 98
// have up to 30.
constexpr unsigned Limit = 1024;
struct Header
{
    unsigned frames = 0, steps = 0, width = 0, height = 0, bits = 0, planes = 0, rate = 0, flags = 0;
};
// One frame: the bytes of its icon chunk.
struct Frame
{
    const unsigned char *bytes = nullptr;
    unsigned size = 0;
};
// True when the bytes start an animated cursor file.
inline bool IsRiff(const unsigned char *p, unsigned size)
{
    return p && size >= 12 && Tag(p, "RIFF") && Tag(p + 8, "ACON");
}
// Walks the chunks of the form. `frames` (header.frames entries) gets the
// icon chunks, `sequence` and `rates` (header.steps entries each) the frame
// and the time of every step. With null arrays only the header is read,
// so that the caller can size the arrays from it. False for a file that is
// not a complete animated cursor.
inline bool Parse(const unsigned char *p, unsigned size, Header &header, Frame *frames = nullptr,
                  unsigned *sequence = nullptr, unsigned *rates = nullptr)
{
    header = Header{};
    if (!IsRiff(p, size))
        return false;
    unsigned end = Read32(p + 4);
    end = end > size - 8 ? size : end + 8;
    bool have_header = false, have_rate = false, have_sequence = false;
    unsigned found = 0;
    auto walk = [&](unsigned from, unsigned to, auto &&self, bool in_frames) -> bool {
        while (from + 8 <= to)
        {
            const unsigned char *chunk = p + from;
            const unsigned length = Read32(chunk + 4);
            if (length > to - from - 8)
                return false;
            const unsigned char *body = chunk + 8;
            if (in_frames)
            {
                if (Tag(chunk, "icon"))
                {
                    if (found < header.frames && frames)
                        frames[found] = {body, length};
                    ++found;
                }
            }
            else if (Tag(chunk, "anih"))
            {
                if (length < 36 || Read32(body) < 36)
                    return false;
                header.frames = Read32(body + 4);
                header.steps = Read32(body + 8);
                header.width = Read32(body + 12);
                header.height = Read32(body + 16);
                header.bits = Read32(body + 20);
                header.planes = Read32(body + 24);
                header.rate = Read32(body + 28);
                header.flags = Read32(body + 32);
                if (!header.frames || !header.steps || header.frames > Limit || header.steps > Limit)
                    return false;
                have_header = true;
                // Only the header is wanted.
                if (!frames)
                    return true;
            }
            else if (Tag(chunk, "rate") && have_header)
            {
                if (length < header.steps * 4)
                    return false;
                if (rates)
                    for (unsigned i = 0; i < header.steps; ++i)
                        rates[i] = Read32(body + i * 4);
                have_rate = true;
            }
            else if (Tag(chunk, "seq ") && have_header)
            {
                if (length < header.steps * 4)
                    return false;
                if (sequence)
                    for (unsigned i = 0; i < header.steps; ++i)
                        sequence[i] = Read32(body + i * 4);
                have_sequence = true;
            }
            else if (Tag(chunk, "LIST") && length >= 4 && Tag(body, "fram"))
            {
                if (!have_header || !self(from + 12, from + 8 + length, self, true))
                    return false;
            }
            from += 8 + length + (length & 1);
        }
        return true;
    };
    if (!walk(12, end, walk, false) || !have_header)
        return false;
    if (!frames)
        return true;
    if (!(header.flags & IconFrames) || found < header.frames)
        return false;
    if (!have_sequence || !(header.flags & Sequenced))
    {
        if (header.steps > header.frames)
            return false;
        for (unsigned i = 0; i < header.steps; ++i)
            sequence[i] = i;
    }
    for (unsigned i = 0; i < header.steps; ++i)
        if (sequence[i] >= header.frames)
            return false;
    if (!have_rate)
        for (unsigned i = 0; i < header.steps; ++i)
            rates[i] = header.rate;
    return true;
}
// The step shown `elapsed` microseconds after the animation began: the
// steps take their rates in turn and start over after the last.
inline unsigned StepAt(const unsigned *rates, unsigned steps, unsigned long long elapsed)
{
    if (!steps)
        return 0;
    unsigned long long cycle = 0;
    for (unsigned i = 0; i < steps; ++i)
        cycle += rates[i] ? rates[i] : 1;
    unsigned long long jiffy = elapsed * 60 / 1000000 % cycle;
    for (unsigned i = 0; i < steps; ++i)
    {
        const unsigned rate = rates[i] ? rates[i] : 1;
        if (jiffy < rate)
            return i;
        jiffy -= rate;
    }
    return steps - 1;
}
} // namespace Win98AnimatedCursor
