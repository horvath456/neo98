// SPDX-License-Identifier: GPL-2.0-or-later
// The sound of a DOS machine on its way to the loudspeaker (src/x86_dos_vm.cpp).
//
// The machine makes its sound by its own clock, a frame of the picture at a
// time, now and then two at once; the sound card takes it by its clock, a
// block at a time. Neither may cut the sound: every frame thrown away or
// missing is a crack. The pacer stands between them as a generator of the
// mixer (Sound::Mixer::OpenGenerator):
//
// - It plays the machine's sound a little faster or slower, at most 0.5
//   percent (not heard), so that what waits, smoothed over about a second,
//   stays at its target: a sound card whose clock runs apart from the
//   machine's is followed without a cut (the rate control of emulators'
//   frontends). A part of the speed follows how far it is off the target
//   now, a part builds up over seconds: the difference of the two clocks.
// - The target is what the bursts of both sides need, and no more: 50 ms,
//   more each time the sound runs dry while the machine was giving it (its
//   sound came again within 100 ms: it was late, not standing), by as long
//   as twice it was dry and 5 ms, up to 120 ms, and a
//   millisecond less after each 30 seconds without, down to 50 ms.
// - When it runs dry, the last sound fades out instead of breaking off, and
//   the sound comes back once the target waits again, from where the fade
//   left it.
// - Only after a stall that left more than 200 ms waiting is the oldest of it
//   dropped, down to the target, and the step between the old sound and the
//   new is smoothed over a few milliseconds.
//
// Push runs on the thread of the DOS window and Render on the audio thread;
// the caller holds Sound::Lock around Push and the readers (Render runs
// under it).
#pragma once
#include <cmath>
#include <vector>

namespace DosVm
{
class SoundPacer
{
  public:
    static constexpr unsigned Rate = 44100;
    static constexpr unsigned Capacity = Rate / 2;
    static constexpr unsigned Limit = Rate * 200 / 1000;
    static constexpr unsigned FirstTarget = Rate * 50 / 1000;
    static constexpr unsigned MaxTarget = Rate * 120 / 1000;
    static constexpr unsigned Step = Rate * 5 / 1000;
    static constexpr double MaxAdjust = 0.005;
    // The proportional part is at full speed 20 ms off the target.
    static constexpr double Span = Rate * 20 / 1000;

    SoundPacer() : ring(Capacity * 2) {}

    void Push(const short *in, unsigned frames)
    {
        // Dry, and the machine's sound comes soon after: it was late, and
        // the target was too short.
        if (dry && dry_pending && since_dry < Rate / 10)
        {
            ++underruns;
            target += 2 * (unsigned)since_dry + Step;
            if (target > MaxTarget) target = MaxTarget;
            quiet = 0;
        }
        dry_pending = false;
        for (unsigned i = 0; i < frames; ++i)
        {
            if (count == Capacity) Drop(1);
            const unsigned at = (head + count) % Capacity;
            ring[at * 2] = in[i * 2];
            ring[at * 2 + 1] = in[i * 2 + 1];
            ++count;
        }
        if (count > Limit)
        {
            Drop(count - target);
            smooth = true;
            level = count;
            ++cuts;
        }
    }

    void Render(short *out, unsigned frames)
    {
        if (!dry)
        {
            // What waits, smoothed over about a second; the lasting part of
            // the speed follows it.
            const double weight = (double)frames / Rate;
            level += (count - level) * (weight > 1 ? 1 : weight);
            base += 0.1 * MaxAdjust * Error() * weight;
            if (base > MaxAdjust) base = MaxAdjust;
            if (base < -MaxAdjust) base = -MaxAdjust;
        }
        const double speed = Speed();
        for (unsigned f = 0; f < frames; ++f)
        {
            if (dry && count >= target)
            {
                dry = false;
                smooth = true;
                phase = 0;
                level = count;
            }
            if (!dry && count < 2)
            {
                dry = true;
                dry_pending = started;
                since_dry = 0;
            }
            if (dry)
            {
                ++since_dry;
                ++dry_frames;
                // The last sound fades out, in 2 ms to a tenth.
                last[0] *= 0.974;
                last[1] *= 0.974;
                Write(out + f * 2);
                continue;
            }
            started = true;
            double value[2];
            const unsigned a = head, b = (head + 1) % Capacity;
            for (unsigned c = 0; c < 2; ++c)
                value[c] = ring[a * 2 + c] + (ring[b * 2 + c] - ring[a * 2 + c]) * phase;
            if (smooth)
            {
                offset[0] = last[0] - value[0];
                offset[1] = last[1] - value[1];
                smooth = false;
            }
            for (unsigned c = 0; c < 2; ++c)
            {
                last[c] = value[c] + offset[c];
                offset[c] *= 0.995;
            }
            Write(out + f * 2);
            phase += speed;
            while (phase >= 1.0 && count >= 2)
            {
                Drop(1);
                phase -= 1.0;
            }
        }
        quiet += frames;
        if (quiet >= Rate * 30)
        {
            quiet = 0;
            if (target > FirstTarget) target -= Rate / 1000;
        }
    }

    unsigned Queued() const { return count; }
    unsigned Target() const { return target; }
    double Level() const { return level; }
    unsigned Underruns() const { return underruns; }
    unsigned Cuts() const { return cuts; }
    // Frames played while dry (faded out or silent).
    unsigned long long DryFrames() const { return dry_frames; }
    // How fast the sound plays now, 1.0 at the machine's rate.
    double Speed() const
    {
        const double adjust = base + MaxAdjust * Error();
        return 1.0 + (adjust > MaxAdjust ? MaxAdjust : adjust < -MaxAdjust ? -MaxAdjust : adjust);
    }

  private:
    // How far what waits is off the target: 1 at 20 ms over, at most 1.
    double Error() const
    {
        const double e = (level - target) / Span;
        return e > 1 ? 1 : e < -1 ? -1 : e;
    }
    void Drop(unsigned frames)
    {
        if (frames > count) frames = count;
        head = (head + frames) % Capacity;
        count -= frames;
    }
    void Write(short *to) const
    {
        for (unsigned c = 0; c < 2; ++c)
        {
            const long v = std::lround(last[c]);
            to[c] = (short)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
        }
    }

    std::vector<short> ring;
    unsigned head = 0, count = 0;
    unsigned target = FirstTarget;
    double level = 0, base = 0, phase = 0;
    double last[2] = {}, offset[2] = {};
    bool dry = true, smooth = false, started = false, dry_pending = false;
    unsigned long long since_dry = 0, quiet = 0, dry_frames = 0;
    unsigned underruns = 0, cuts = 0;
};
} // namespace DosVm
