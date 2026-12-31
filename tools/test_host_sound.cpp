// SPDX-License-Identifier: GPL-2.0-or-later
// Sound from its sources to the audio device of the host, without Windows:
// tools/host_audio.h opens SDL's device, its callback takes the frames out of
// the mixer, and NEO98_AUDIO_TAP keeps a copy. Every part plays a known tone;
// its pitch and its level are measured in that copy.
#include "host_audio.h"
#include "../src/cd_audio.h"
#include "../src/sound_synth.h"
#include <chrono>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

namespace
{
const char *tap_path;
unsigned failed;
void Wait(unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
long TapBytes()
{
    FILE *f = fopen(tap_path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fclose(f);
    return size / 4 * 4;
}
struct Heard { double hertz[2] = {}; int peak[2] = {}; unsigned frames = 0; };
// What the device was given from now on. The first two blocks may still hold
// what was there before.
Heard Listen(unsigned ms = 350)
{
    const long from = TapBytes() + 2 * 1024 * 4;
    Wait(ms);
    // A disk that is busy with something else holds the device's copy up.
    for (unsigned i = 0; i < 500 && TapBytes() < from + 4500 * 4; ++i) Wait(20);
    const long to = TapBytes();
    Heard heard;
    if (to <= from) return heard;
    std::vector<short> pcm(size_t(to - from) / 2);
    FILE *f = fopen(tap_path, "rb");
    fseek(f, from, SEEK_SET);
    pcm.resize(fread(pcm.data(), 2, pcm.size(), f));
    fclose(f);
    heard.frames = unsigned(pcm.size() / 2);
    for (unsigned side = 0; side < 2; ++side)
    {
        // Upward crossings of zero, armed only below it by a quarter of the peak.
        for (size_t i = side; i < pcm.size(); i += 2) heard.peak[side] = std::max(heard.peak[side], std::abs(int(pcm[i])));
        bool armed = false;
        long first = -1, last = -1, crossings = 0;
        for (size_t i = side; i < pcm.size(); i += 2)
            if (pcm[i] < -heard.peak[side] / 4) armed = true;
            else if (armed && pcm[i] > 0)
            {
                armed = false;
                if (first < 0) first = long(i / 2);
                last = long(i / 2);
                ++crossings;
            }
        if (crossings > 1) heard.hertz[side] = double(crossings - 1) * Sound::OutputRate / double(last - first);
    }
    return heard;
}
void Check(const char *what, const Heard &h, double hertz, int left, int right, double tolerance = .05)
{
    const int want[2] = {left, right};
    bool ok = h.frames > 4000;
    for (unsigned side = 0; side < 2; ++side)
        ok = ok && std::abs(h.peak[side] - want[side]) <= want[side] * tolerance + 2 &&
             (!want[side] || std::fabs(h.hertz[side] - hertz) <= hertz * .01);
    printf("%s %s: %.1f/%.1f Hz, peak %d/%d in %u frames\n", ok ? "ok  " : "FAIL", what, h.hertz[0], h.hertz[1],
           h.peak[0], h.peak[1], h.frames);
    failed += !ok;
}
std::vector<unsigned char> Tone(const Sound::Format &format, double hertz, double level, unsigned frames)
{
    std::vector<unsigned char> bytes;
    for (unsigned i = 0; i < frames; ++i)
        for (unsigned c = 0; c < format.channels; ++c)
        {
            const double v = level * std::sin(2 * 3.14159265358979 * hertz * i / format.rate);
            if (format.bits == 8) bytes.push_back((unsigned char)(128 + std::lround(v * 127)));
            else
            {
                const short s = short(std::lround(v * 32767));
                bytes.push_back((unsigned char)(s & 255));
                bytes.push_back((unsigned char)(s >> 8 & 255));
            }
        }
    return bytes;
}
// A disc of one audio track, 441 Hz: a hundred frames a period.
struct TestDisc final : CdAudio::Disc
{
    unsigned Tracks() const override { return 1; }
    bool TrackAt(unsigned index, CdAudio::Track &out) const override
    {
        out = {1, true, 0, 7500};
        return !index;
    }
    unsigned LeadOut() const override { return 7500; }
    unsigned ReadAudio(unsigned lba, unsigned sectors, unsigned char *out) override
    {
        for (unsigned i = 0; i < sectors * CdAudio::FramesPerSector; ++i)
        {
            const unsigned at = lba * CdAudio::FramesPerSector + i;
            const short s = short(std::lround(16000 * std::sin(2 * 3.14159265358979 * (at % 100) / 100)));
            for (unsigned c = 0; c < 2; ++c) memcpy(out + (i * 2 + c) * 2, &s, 2);
        }
        return sectors;
    }
};
} // namespace

int main(int argc, char **argv)
{
    // "clock": with a listener and no sound card, the clock of the device.
    const bool clock = argc == 3 && std::string(argv[2]) == "clock";
    if (argc != 2 && !clock) return 2;
    tap_path = argv[1];
    remove(tap_path);
    setenv("NEO98_AUDIO_TAP", tap_path, 1);
    static HostAudio::Device device;
    static std::atomic<unsigned long> listened{0};
    if (clock) device.listener = [](const short *, unsigned frames) { listened += frames; };
    device.Install();
    auto &mixer = Sound::Shared();
    if (!mixer.StartOutput()) { puts("FAIL the audio device did not open"); return 1; }
    // A sound server first fills its own buffer at once and then takes nothing
    // for a while: wait until frames go out steadily.
    for (unsigned i = 0, steady = 0; i < 100 && steady < 5; ++i)
    {
        const long before = TapBytes();
        Wait(60);
        steady = TapBytes() > before ? steady + 1 : 0;
    }

    if (clock)
    {
        const auto start = std::chrono::steady_clock::now();
        const unsigned long before = listened;
        Wait(3000);
        const double due = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * Sound::OutputRate;
        const double made = double(listened - before);
        const bool good = std::abs(made - due) < 4096;
        printf("%s clock: %.0f frames of %.0f\n", good ? "PASS" : "FAIL", made, due);
        failed += !good;
    }

    // waveOut: the formats of Windows 98 programs, at their own rates.
    for (const Sound::Format format : {Sound::Format{11025, 1, 8}, Sound::Format{22050, 2, 8}, Sound::Format{8000, 1, 16},
                                       Sound::Format{44100, 2, 16}, Sound::Format{48000, 2, 16}})
    {
        const unsigned source = mixer.Open(format);
        const auto pcm = Tone(format, 440, .5, format.rate);
        if (mixer.Submit(source, pcm.data(), unsigned(pcm.size()), 1, 0, 0)) ++failed;
        const std::string name = "wave " + std::to_string(format.rate) + " Hz, " + std::to_string(format.bits) + " bits, " +
                                 std::to_string(format.channels) + (format.channels == 1 ? " channel" : " channels");
        Check(name.c_str(), Listen(), 440, 16384, 16384);
        mixer.Close(source);
    }
    // Two sources at once, each on its own side, and the volume controls.
    {
        const Sound::Format format;
        const auto low = Tone(format, 300, .5, 44100), high = Tone(format, 900, .5, 44100);
        const unsigned a = mixer.OpenRing(low.data(), unsigned(low.size()), format);
        const unsigned b = mixer.OpenRing(high.data(), unsigned(high.size()), format);
        mixer.SetVolume(a, 0x0000ffff);
        mixer.SetVolume(b, 0xffff0000);
        mixer.PlayRing(a, true);
        mixer.PlayRing(b, true);
        const Heard both = Listen();
        Heard left = both, right = both;
        left.hertz[1] = left.hertz[0], left.peak[1] = left.peak[0];
        right.hertz[0] = right.hertz[1], right.peak[0] = right.peak[1];
        Check("two DirectSound buffers, the left side", left, 300, 16384, 16384);
        Check("two DirectSound buffers, the right side", right, 900, 16384, 16384);
        mixer.StopRing(b);
        mixer.SetVolume(a, 0xffffffff);
        mixer.SetMasterVolume(0x80008000);
        Check("half the master volume", Listen(), 300, 8192, 8192);
        mixer.SetMasterMute(true);
        Check("mute", Listen(), 0, 0, 0);
        mixer.SetMasterMute(false);
        mixer.SetMasterVolume(0xffffffff);
        mixer.SetRingRate(a, 22050);
        Check("a buffer at half its rate", Listen(), 150, 16384, 16384);
        mixer.Hold(true);
        Check("pause", Listen(), 0, 0, 0);
        mixer.Hold(false);
        Check("after the pause", Listen(), 150, 16384, 16384);
        mixer.Close(a);
        mixer.Close(b);
    }
    // MIDI: the note A above middle C, and silence once it has died away.
    {
        static Sound::Synth synth;
        const unsigned source = mixer.OpenGenerator(
            [](void *owner, short *out, unsigned frames) { ((Sound::Synth *)owner)->Render(out, frames); }, &synth);
        Sound::Lock();
        synth.ShortMessage(0x50c0);      // program 80, a square lead
        synth.ShortMessage(0x7f4590);    // note on, key 69
        Sound::Unlock();
        const Heard note = Listen();
        Check("MIDI note 69", note, 440, note.peak[0], note.peak[0], .3);
        if (note.peak[0] < 500) { puts("FAIL the MIDI note is hardly there"); ++failed; }
        Sound::Lock();
        synth.ShortMessage(0x004580);
        Sound::Unlock();
        Wait(1500);
        Check("MIDI note off", Listen(), 0, 0, 0);
        mixer.Close(source);
    }
    // CD audio.
    {
        static TestDisc disc;
        CdAudio::Insert('D', &disc);
        if (!CdAudio::Play('D', 0, 750)) { puts("FAIL PLAY AUDIO"); ++failed; }
        Check("CD audio", Listen(), 441, 16000, 16000);
        if (!CdAudio::State('D').position) { puts("FAIL the CD does not move"); ++failed; }
        CdAudio::SetVolume('D', 255, 0);
        Heard left = Listen();
        if (left.peak[1] > 2) { puts("FAIL the right channel of the CD is not off"); ++failed; }
        CdAudio::Stop('D');
        Check("CD stopped", Listen(), 0, 0, 0);
        CdAudio::ResetAll();
    }
    // PC speaker: 8253 channel 2 as a program sets it, a square of 1000 Hz.
    {
        Sound::Speaker::Write(0x43, 0xb6);
        Sound::Speaker::Write(0x42, 1193 & 255);
        Sound::Speaker::Write(0x42, 1193 >> 8);
        Sound::Speaker::Write(0x61, 3);
        const Heard beep = Listen();
        Check("PC speaker", beep, 1000, beep.peak[0], beep.peak[0], .3);
        if (beep.peak[0] < 500) { puts("FAIL the speaker is hardly there"); ++failed; }
        Sound::Speaker::Write(0x61, 0);
        Check("PC speaker off", Listen(), 0, 0, 0);
        Sound::Speaker::Reset();
    }
    // Recording from SDL's capture device; the dummy one hears silence.
    {
        const unsigned stream = Sound::Microphone::Open();
        const unsigned long long before = Sound::Microphone::Received();
        Sound::Microphone::Start(stream, 0);
        Wait(400);
        const unsigned long long frames = Sound::Microphone::Received() - before;
        std::vector<unsigned char> bytes(8000);
        const unsigned read = Sound::Microphone::Read(stream, bytes.data(), unsigned(bytes.size()), {11025, 1, 16});
        const bool ok = Sound::Microphone::State() == Sound::InputRunning && frames > 8000 && read > 3000;
        printf("%s recording: %llu frames from the host, %u bytes at 11025 Hz\n", ok ? "ok  " : "FAIL", frames, read);
        failed += !ok;
        Sound::Microphone::ResetAll();
    }
    Sound::ResetAll();
    printf("HOST SOUND %s: SDL %s driver\n", failed ? "FAIL" : "PASS", SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "no");
    return failed ? 1 : 0;
}
