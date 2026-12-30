// SPDX-License-Identifier: GPL-2.0-or-later
// The synthesizer with and without a SoundFont (tools/test_soundfont.py).
// argv: the good file, an SF1 and an SF3 one, a scratch file, the extra one.
#include "../src/sound.h"
#include "../src/sound_synth.h"
#include "host_soundfont.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

static int failures;
static void Expect(bool okay, const char *what, double got = 0)
{
    printf("%s %s", okay ? "ok  " : "FAIL", what);
    if (!okay) printf(" (%g)", got);
    puts("");
    failures += !okay;
}
struct Heard { double pitch, left, right; };
// A quarter of a second, the first tenth left out: the pitch of the left
// channel by its zero crossings, and the level of both.
static Heard Listen(Sound::Synth &synth)
{
    constexpr unsigned skip = 4410, frames = 11025;
    std::vector<short> out(2 * (skip + frames));
    for (unsigned at = 0; at < skip + frames; at += 441) synth.Render(out.data() + 2 * at, 441);
    unsigned turns = 0;
    double left = 0, right = 0;
    for (unsigned i = skip; i < skip + frames; ++i)
    {
        if (i > skip && (out[2 * i] < 0) != (out[2 * i - 2] < 0)) ++turns;
        left += std::abs(out[2 * i]);
        right += std::abs(out[2 * i + 1]);
    }
    return {turns / 2.0 * Sound::OutputRate / frames, left / frames, right / frames};
}
static bool Near(double a, double b, double part = 0.01) { return std::fabs(a - b) <= b * part; }
static void On(Sound::Synth &s, unsigned channel, unsigned key = 69, unsigned velocity = 127) { s.ShortMessage(0x90 | channel | key << 8 | velocity << 16); }
static void Off(Sound::Synth &s, unsigned channel, unsigned key = 69) { s.ShortMessage(0x80 | channel | key << 8); }
static void Control(Sound::Synth &s, unsigned channel, unsigned number, unsigned value) { s.ShortMessage(0xb0 | channel | number << 8 | value << 16); }
static void Program(Sound::Synth &s, unsigned channel, unsigned program) { s.ShortMessage(0xc0 | channel | program << 8); }

int main(int argc, char **argv)
{
    if (argc != 6) return 2;
    const std::string good = argv[1];
    std::string error;
    static Sound::Synth synth;
    On(synth, 0);
    Heard h = Listen(synth);
    Expect(Near(h.pitch, 440) && h.left > 100, "without a SoundFont the built-in tone plays", h.pitch);
    const double tone = h.left;
    Program(synth, 1, 40);
    Control(synth, 1, 10, 127);

    Expect(HostSoundFont::Choose(good, error), "the SoundFont loads");
    On(synth, 1);
    h = Listen(synth);
    Expect(Near(h.pitch, 440) || Near(h.pitch, 880), "the new instruments play in a running program", h.pitch);
    Expect(h.right > 100 && h.left < h.right / 10, "the channel kept its pan", h.left);
    Control(synth, 1, 10, 0);
    h = Listen(synth);
    Expect(Near(h.pitch, 880), "the channel kept its program, and the old note ended", h.pitch);
    Off(synth, 1);
    Listen(synth);
    Expect(!synth.Sounding(), "a released note ends");

    synth.Reset();
    On(synth, 0);
    h = Listen(synth);
    Expect(Near(h.pitch, 440) && Near(h.left, h.right), "program 0", h.pitch);
    printf("     level: SoundFont %.0f, built-in %.0f\n", h.left, tone);
    const double full = h.left;
    const unsigned char half[] = {0xf0, 0x7f, 0x7f, 4, 1, 0, 0x40, 0xf7};
    synth.LongMessage(half, sizeof half);
    h = Listen(synth);
    Expect(Near(h.left, full / 2, 0.02), "the master volume", h.left / full);
    synth.ShortMessage(0xe0 | 0x7f << 8 | 0x7f << 16);
    h = Listen(synth);
    Expect(Near(h.pitch, 493.9), "the pitch wheel, two semitones", h.pitch);
    Control(synth, 0, 121, 0);
    h = Listen(synth);
    Expect(Near(h.pitch, 440), "reset of the controllers lets the wheel go", h.pitch);
    synth.ShortMessage(0x90 | 69 << 8);
    Listen(synth);
    Expect(!synth.Sounding(), "a note on without velocity is a note off");

    Control(synth, 0, 64, 127);
    On(synth, 0);
    Off(synth, 0);
    h = Listen(synth);
    Expect(Near(h.pitch, 440) && h.left > 100, "the pedal holds a note", h.left);
    Control(synth, 0, 64, 0);
    Listen(synth);
    Expect(!synth.Sounding(), "and lets it go");
    On(synth, 0);
    Control(synth, 0, 126, 0);
    Listen(synth);
    Expect(!synth.Sounding(), "controller 126 ends the notes");

    Control(synth, 2, 0, 8);
    Program(synth, 2, 40);
    On(synth, 2);
    h = Listen(synth);
    Expect(Near(h.pitch, 1760), "a variation by its bank", h.pitch);
    synth.AllNotesOff();
    Listen(synth);
    Expect(!synth.Sounding(), "all notes off");
    Program(synth, 9, 25);
    On(synth, 9);
    h = Listen(synth);
    Expect(Near(h.pitch, 3520), "channel 10 is the percussion", h.pitch);
    synth.Reset();
    Expect(!synth.Sounding(), "a reset ends everything");

    // Instruments the file does not have.
    const auto plays = [&](unsigned channel, double pitch, const char *what) {
        On(synth, channel);
        const Heard heard = Listen(synth);
        Expect(Near(heard.pitch, pitch), what, heard.pitch);
        Off(synth, channel);
        Listen(synth);
        Expect(!synth.Sounding(), "  and its note ends");
    };
    Program(synth, 3, 41);
    plays(3, 880, "a missing program is one of its family");
    Program(synth, 3, 5);
    plays(3, 440, "also below another that is there");
    Program(synth, 3, 36);
    plays(3, 880, "without a family the closest program");
    Control(synth, 3, 0, 8);
    Control(synth, 3, 32, 0);
    Program(synth, 3, 40);
    plays(3, 1760, "a variation whose bank comes in both controllers");
    Program(synth, 3, 41);
    plays(3, 880, "a missing variation is the program of bank 0");
    Program(synth, 9, 48);
    plays(9, 3520, "a missing kit is the standard one");
    synth.Reset();

    // The extra file, User Bank 1.
    Control(synth, 4, 0, 1);
    Program(synth, 4, 0);
    plays(4, 440, "without an extra file User Bank 1 is the main one");
    Expect(HostSoundFont::ChooseExtra(argv[5], error), "the extra SoundFont loads");
    plays(4, 660, "its bank 0 is User Bank 1, in a running program");
    Program(synth, 4, 40);
    plays(4, 880, "what it does not have comes from the main one");
    Control(synth, 4, 0, 2);
    Program(synth, 4, 3);
    plays(4, 1100, "its bank 1 is bank 2");
    Control(synth, 4, 0, 0);
    Program(synth, 4, 0);
    plays(4, 440, "bank 0 stays the main one");
    Control(synth, 4, 0, 1);
    plays(4, 660, "a user bank counts at once");
    Control(synth, 4, 0, 0);
    Control(synth, 4, 32, 1);
    Program(synth, 4, 0);
    plays(4, 660, "a bank in controller 32");
    Program(synth, 9, 0);
    plays(9, 3520, "the percussion stays the main one");
    Control(synth, 9, 0, 1);
    Program(synth, 9, 0);
    plays(9, 2200, "until its channel takes User Bank 1");
    On(synth, 4);
    On(synth, 0);
    Control(synth, 0, 7, 0);
    h = Listen(synth);
    Expect(Near(h.pitch, 660), "both sound together, each channel with its volume", h.pitch);
    synth.AllNotesOff();
    Listen(synth);
    Expect(!synth.Sounding(), "all notes off in both");
    Expect(!HostSoundFont::ChooseExtra(argv[2], error) && error.find("SBK") != std::string::npos, "an SF1 file is refused there too");
    plays(4, 660, "and the extra one stays");
    Expect(HostSoundFont::Choose("", error), "the built-in tones");
    plays(4, 440, "have no User Bank 1");
    Expect(HostSoundFont::Choose(good, error), "the main file again");
    plays(4, 660, "finds the extra one still there");
    Expect(HostSoundFont::ChooseExtra("", error), "the extra one goes");
    plays(4, 440, "and User Bank 1 is the main one again");
    synth.Reset();

    // The owners put a new state over an old one.
    On(synth, 0);
    synth = Sound::Synth{};
    Expect(!synth.Sounding(), "a new synthesizer over one that plays");

    Expect(!HostSoundFont::Choose(argv[2], error) && error.find("SBK") != std::string::npos, "an SF1 file is refused");
    Expect(!HostSoundFont::Choose(argv[3], error) && error.find("SF3") != std::string::npos, "an SF3 file is refused");
    Expect(!HostSoundFont::Choose("/nowhere.sf2", error) && !error.empty(), "a missing file is refused");
    On(synth, 0);
    Program(synth, 1, 40);
    On(synth, 1);
    Listen(synth);
    Off(synth, 0);
    h = Listen(synth);
    Expect(Near(h.pitch, 880), "after a refusal the old instruments go on", h.pitch);
    synth.Reset();

    // Damaged files: refused or playable, never a read outside of them.
    std::vector<unsigned char> file;
    if (FILE *in = fopen(argv[1], "rb"))
    {
        for (int c; (c = fgetc(in)) != EOF;) file.push_back((unsigned char)c);
        fclose(in);
    }
    unsigned random = 98, taken = 0, refused = 0;
    const auto next = [&] { random ^= random << 13; random ^= random >> 17; return random ^= random << 5; };
    const size_t tables = file.size() - 900; // where the structure lies; the rest is sound
    for (unsigned round = 0; round < 3000; ++round)
    {
        auto bad = file;
        if (round % 4 == 0) bad.resize(next() % file.size());
        else
            for (unsigned n = 1 + next() % 4; n; --n)
            {
                const size_t at = round % 4 == 1 ? next() % 120 : tables + next() % 900;
                bad[at] = next() % 3 ? (unsigned char)next() : 0xff;
            }
        FILE *out = fopen(argv[4], "wb");
        if (!out) return 2;
        fwrite(bad.data(), 1, bad.size(), out);
        fclose(out);
        if (!HostSoundFont::Choose(argv[4], error)) { ++refused; continue; }
        ++taken;
        for (unsigned channel : {0u, 1u, 9u})
        {
            Program(synth, channel, channel * 40);
            On(synth, channel);
            On(synth, channel, 0);
            On(synth, channel, 127);
        }
        short sound[2 * 441];
        for (unsigned i = 0; i < 30; ++i) synth.Render(sound, 441);
        synth.Reset();
    }
    printf("     damaged files: %u refused, %u played\n", refused, taken);
    Expect(refused > 1000 && taken > 50, "damaged files do no harm");

    // The menu changes the instruments while another thread plays.
    std::mutex lock;
    std::atomic<bool> stop{false};
    std::thread audio([&] {
        short sound[2 * 441];
        while (!stop) { std::lock_guard<std::mutex> hold(lock); synth.Render(sound, 441); }
    });
    for (unsigned i = 0; i < 100; ++i)
    {
        HostSoundFont::Choose(i & 1 ? good : std::string(), error);
        HostSoundFont::ChooseExtra(i & 2 ? argv[5] : "", error);
        std::lock_guard<std::mutex> hold(lock);
        On(synth, i & 15, 40 + i % 60);
    }
    stop = true;
    audio.join();
    Expect(HostSoundFont::Choose("", error), "back to the built-in tones");
    synth.Reset();
    On(synth, 0);
    h = Listen(synth);
    Expect(Near(h.pitch, 440) && Near(h.left, tone), "which sound as before", h.left);
    printf("SOUNDFONT %s\n", failures ? "FAIL" : "PASS");
    return failures != 0;
}
