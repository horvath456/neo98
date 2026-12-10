// SPDX-License-Identifier: GPL-2.0-or-later
// The pacer of a DOS machine's sound (src/dos_vm_sound.h): a sine of the
// machine through it to a sound card, by both clocks, never cracks.
//
// A crack is a step in the sound: two neighbouring samples further apart than
// the sine itself goes (its steepest step is about 630 at 440 Hz and 10000).
// The machine gives its sound a frame of the picture at a time (630 frames at
// 70 Hz), now and then two at once; the card takes 1024 at a time.
#include "dos_vm_sound.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
constexpr double Rate = 44100;

struct Run
{
    double card_speed = 1.0;      // the card's clock against the machine's
    double machine_stop = -1;     // the machine stands from then ...
    double machine_stop_for = 0;  // ... this long (s)
    double card_stop = -1;        // the card stands from then ...
    double card_stop_for = 0;
    bool bursts = true;           // two frames at once every fifth time
    double jitter = 0;            // each frame of the machine up to this late (s)
    double hiccup_every = 0;      // the host late by hiccup_for now and then
    double hiccup_for = 0;
    double seconds = 60;
};

struct Result
{
    int steepest = 0;             // the largest step after the first second
    unsigned underruns = 0, cuts = 0, target = 0;
    unsigned late_underruns = 0;  // after the first five seconds
    double queued_ms = 0;         // what waits at the end
    unsigned silent_blocks = 0;   // card blocks after the first second all silent
};

Result Play(const Run &run)
{
    DosVm::SoundPacer pacer;
    Result r;
    double phase = 0;
    unsigned long long made = 0;
    double next_machine = 0, next_card = 0;
    const double frame_time = 630 / Rate, card_time = 1024 / Rate / run.card_speed;
    std::vector<short> block(1024 * 2), frame(1260 * 2);
    short prev[2] = {0, 0};
    bool have_prev = false;
    unsigned ticks = 0, pending = 0;
    double traced = 0, held_back = 0;
    srand(98);
    while (next_machine < run.seconds || next_card < run.seconds)
    {
        if (next_machine <= next_card)
        {
            double now = next_machine;
            next_machine += frame_time;
            // A frame given late goes in with the frames after it.
            if (run.jitter) now += run.jitter * (double)(rand() % 1000) / 1000;
            if (run.hiccup_every && std::fmod(now, run.hiccup_every) < frame_time) held_back += run.hiccup_for;
            if (held_back > 0)
            {
                held_back -= frame_time;
                pending += 630;
                continue;
            }
            if (now >= run.machine_stop && now < run.machine_stop + run.machine_stop_for) continue;
            // Two frames at once now and then: the first is held back.
            ++ticks;
            unsigned frames = 630;
            if (run.bursts && ticks % 5 == 4) continue;
            if (run.bursts && ticks % 5 == 0) frames = 1260;
            frames += pending;
            pending = 0;
            if (frame.size() < frames * 2) frame.resize(frames * 2);
            for (unsigned i = 0; i < frames; ++i, ++made)
            {
                const short v = (short)std::lround(10000 * std::sin(phase));
                phase += 2 * M_PI * 440 / Rate;
                frame[i * 2] = v;
                frame[i * 2 + 1] = (short)-v;
            }
            pacer.Push(frame.data(), frames);
        }
        else
        {
            const double now = next_card;
            next_card += card_time;
            if (now >= run.card_stop && now < run.card_stop + run.card_stop_for) continue;
            // The mixer asks a generator for 128 frames at a time.
            for (unsigned at = 0; at < 1024; at += 128) pacer.Render(block.data() + at * 2, 128);
            bool silent = true;
            for (unsigned i = 0; i < 1024; ++i)
            {
                if (block[i * 2]) silent = false;
                if (have_prev && now > 1.0)
                    for (unsigned c = 0; c < 2; ++c)
                    {
                        const int step = std::abs(block[i * 2 + c] - prev[c]);
                        if (step > r.steepest) r.steepest = step;
                    }
                prev[0] = block[i * 2];
                prev[1] = block[i * 2 + 1];
                have_prev = true;
            }
            if (silent && now > 1.0) ++r.silent_blocks;
            if (now < 5.0) r.late_underruns = pacer.Underruns();
            const bool trace = getenv("NEO98_PACER_TRACE") && run.seconds == 40;
            if (trace && now >= traced)
            {
                traced = now + 0.25;
                printf("  t=%5.1f queued=%5.1f ms speed=%.5f target=%.1f level=%.1f underruns=%u dry=%llu\n", now, pacer.Queued() * 1000.0 / Rate,
                       pacer.Speed(), pacer.Target() * 1000.0 / Rate, pacer.Level() * 1000.0 / Rate, pacer.Underruns(), pacer.DryFrames());
            }
        }
    }
    r.underruns = pacer.Underruns();
    r.late_underruns = r.underruns - r.late_underruns;
    r.cuts = pacer.Cuts();
    r.target = pacer.Target();
    r.queued_ms = pacer.Queued() * 1000.0 / Rate;
    return r;
}

void Print(const char *name, const Result &r)
{
    printf("%-44s steepest=%4d underruns=%u (late %u) cuts=%u target=%.1f ms queued=%.1f ms silent=%u\n", name, r.steepest,
           r.underruns, r.late_underruns, r.cuts, r.target * 1000.0 / Rate, r.queued_ms, r.silent_blocks);
}
} // namespace

int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    constexpr int Crack = 700;
    {
        Run run;
        const Result r = Play(run);
        Print("bursts of two frames, the same clock", r);
        assert(r.steepest < Crack && !r.cuts && !r.silent_blocks && !r.underruns);
        assert(r.target <= DosVm::SoundPacer::Rate * 50 / 1000);
    }
    if (getenv("NEO98_PACER_TRACE"))
    {
        Run run;
        run.card_speed = atof(getenv("NEO98_PACER_TRACE"));
        run.seconds = 40;
        Print("trace", Play(run));
        return 0;
    }
    for (double speed : {1.003, 0.997})
    {
        Run run;
        run.card_speed = speed;
        const Result r = Play(run);
        Print(speed > 1 ? "the card's clock 0.3 percent fast" : "the card's clock 0.3 percent slow", r);
        assert(r.steepest < Crack && !r.cuts && !r.silent_blocks && !r.underruns);
        assert(r.queued_ms < 100);
    }
    {
        Run run;
        run.machine_stop = 20;
        run.machine_stop_for = 0.5;
        const Result r = Play(run);
        Print("the machine stands for half a second", r);
        assert(r.steepest < Crack && !r.cuts && !r.underruns);
    }
    {
        Run run;
        run.card_stop = 20;
        run.card_stop_for = 0.4;
        const Result r = Play(run);
        Print("the card stands for 0.4 seconds", r);
        assert(r.steepest < Crack && r.cuts >= 1 && r.queued_ms < 100);
    }
    {
        Run run;
        run.jitter = 0.008;
        const Result r = Play(run);
        Print("each frame up to 8 ms late", r);
        assert(r.steepest < Crack && !r.cuts && !r.silent_blocks && !r.underruns);
    }
    {
        Run run;
        run.hiccup_every = 7;
        run.hiccup_for = 0.06;
        const Result r = Play(run);
        Print("the host 60 ms late every 7 seconds", r);
        // Dry once or twice, then the target has grown for it.
        assert(r.steepest < Crack && !r.cuts && r.underruns <= 2);
        assert(r.target <= DosVm::SoundPacer::MaxTarget);
    }
    puts("DOS SOUND PACER PASS");
}
