// SPDX-License-Identifier: GPL-2.0-or-later
// SoundFont 2 files for the MIDI synthesizer, played by TinySoundFont (MIT),
// which the pinned tree of DOSBox Pure carries.
//
// One file is loaded for the whole process. Every synthesizer gets a player of
// its own on it, and the samples stay in memory until the last player of an
// old file is gone. TinySoundFont believes the tables of a file; Check reads
// them first, so a damaged file is refused instead of read out of bounds.
#include "host_soundfont.h"
#include "host_settings.h"
#include "../src/sound.h"
#include "../src/sound_synth.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>
#define TSF_IMPLEMENTATION
#define TSF_STATIC
#define TSF_NO_STDIO
// A sample that ends with the last one of the file is blended with the one
// behind it: the memory goes on a little, with silence.
#define TSF_MALLOC(bytes) calloc(1, size_t(bytes) + 16)
#define TSF_REALLOC realloc
#define TSF_FREE free
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include "../third_party/dosbox-pure/src/gui/tsf.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace HostSoundFont
{
namespace
{
using U = unsigned;
// Enough for a dense piece on instruments of several layers. The voices are
// made when the player is, so no note allocates memory.
constexpr int Voices = 160;
constexpr long Largest = 1024L * 1024 * 1024;

std::mutex font_lock; // the fonts and the counts of their players
tsf *font = nullptr, *extra_font = nullptr;

constexpr int Percussion = 128; // the bank of the drum kits

// The preset of a font closest to a program that it does not have: one of the
// same General MIDI family (eight programs of one kind) before any other, the
// lower of two at the same distance.
int Nearest(const tsf *of, int program, bool any_bank)
{
    int best = -1, least = 0;
    for (int i = 0; i < of->presetNum; ++i)
    {
        const int bank = of->presets[i].bank, have = of->presets[i].preset;
        if (any_bank ? bank == Percussion : bank != 0) continue;
        const int far = (have / 8 != program / 8 ? 0x100000 : 0) + abs(have - program) * 2 + (have > program);
        if (best < 0 || far < least) { best = i; least = far; }
    }
    return best;
}
// What a font without an instrument plays in its place: the program of bank 0
// for a variation, the standard kit for a kit, else the closest one. -1 is
// only for a font with nothing but percussion.
int Find(const tsf *of, bool drums, int bank, int program)
{
    int index = -1;
    if (drums)
    {
        index = tsf_get_presetindex(of, Percussion, program);
        if (index < 0) index = tsf_get_presetindex(of, Percussion, 0);
    }
    if (index < 0) index = tsf_get_presetindex(of, bank, program);
    if (index < 0) index = tsf_get_presetindex(of, 0, program);
    if (index < 0) index = Nearest(of, program, false);
    if (index < 0) index = Nearest(of, program, true);
    return index;
}

// Both fonts hear all of a channel but its notes, which go to the one that has
// the instrument.
struct Player final : Sound::Instruments
{
    tsf *sound, *extra;
    struct Part
    {
        int bank[2] = {0, 0}, program = 0; // the bank of controllers 0 and 32
        tsf *plays = nullptr;
    } parts[Sound::MidiChannels];
    Player(tsf *of, tsf *more) : sound(of), extra(more) {}
    ~Player() override
    {
        std::lock_guard<std::mutex> hold(font_lock);
        tsf_close(extra);
        tsf_close(sound);
    }
    // Controller 0 names the bank on an AWE32 and a Roland GS; Yamaha XG
    // leaves it 0 and uses 32.
    static int Bank(const Part &part) { return part.bank[0] ? part.bank[0] : part.bank[1]; }
    bool SelectExtra(int channel)
    {
        Part &part = parts[channel];
        const int bank = Bank(part);
        if (!extra || !bank) return false;
        if (channel == 9 && bank != 1) return false;
        const int index = tsf_get_presetindex(extra, channel == 9 ? Percussion : bank - 1, part.program);
        if (index < 0) return false;
        tsf_channel_set_presetindex(extra, channel, index);
        part.plays = extra;
        return true;
    }
    void Select(int channel)
    {
        if (SelectExtra(channel)) return;
        Part &part = parts[channel];
        const int index = Find(sound, channel == 9, Bank(part), part.program);
        part.plays = index < 0 ? nullptr : sound;
        if (index >= 0) tsf_channel_set_presetindex(sound, channel, index);
    }
    void Message(U status, U data1, U data2) override
    {
        const int channel = int(status & 0xf);
        Part &part = parts[channel];
        const auto both = [&](auto &&tell) { tell(sound); if (extra) tell(extra); };
        switch (status & 0xf0)
        {
        case 0x80: both([&](tsf *to) { tsf_channel_note_off(to, channel, int(data1)); }); break;
        case 0x90:
            if (part.plays) tsf_channel_note_on(part.plays, channel, int(data1), float(data2) / 127.0f);
            break;
        case 0xb0:
            both([&](tsf *to) { tsf_channel_midi_control(to, channel, int(data1), int(data2)); });
            if (data1 == 121) part.bank[0] = part.bank[1] = 0;
            if (data1 != 0 && data1 != 32) break;
            part.bank[data1 / 32] = int(data2);
            if (!data1) part.bank[1] = 0;
            // A bank counts from the next program on. The AWE32 took a user
            // bank at once, and music written for it depends on that.
            SelectExtra(channel);
            break;
        case 0xc0: part.program = int(data1); Select(channel); break;
        case 0xe0: both([&](tsf *to) { tsf_channel_set_pitchwheel(to, channel, int(data2 << 7 | data1)); }); break;
        default: break;
        }
    }
    void AllNotesOff() override { tsf_note_off_all(sound); if (extra) tsf_note_off_all(extra); }
    void Render(short *out, U frames) override
    {
        tsf_render_short(sound, out, int(frames), 0);
        if (extra) tsf_render_short(extra, out, int(frames), 1);
    }
    bool Sounding() const override { return tsf_active_voice_count(sound) || (extra && tsf_active_voice_count(extra)); }
};
// Under font_lock.
tsf *Copy(tsf *of)
{
    tsf *copy = of ? tsf_copy(of) : nullptr;
    if (copy && !tsf_set_max_voices(copy, Voices)) { tsf_close(copy); return nullptr; }
    return copy;
}
Sound::Instruments *Create()
{
    std::lock_guard<std::mutex> hold(font_lock);
    tsf *copy = Copy(font);
    return copy ? new Player(copy, Copy(extra_font)) : nullptr;
}

U Word(const unsigned char *at) { return U(at[0]) | U(at[1]) << 8; }
U Long(const unsigned char *at) { return Word(at) | Word(at + 2) << 16; }
struct Table { const unsigned char *data = nullptr; U count = 0; };

// The structure of the file: the chunks lie inside each other, every index
// points into the table it is for, and the samples into the sample data.
bool Check(const std::vector<unsigned char> &file, std::string &error)
{
    const size_t size = file.size();
    const unsigned char *bytes = file.data();
    if (size < 12 || memcmp(bytes, "RIFF", 4) || memcmp(bytes + 8, "sfbk", 4))
    { error = "This is not a SoundFont file."; return false; }
    static const struct { const char *name; U bytes; } kinds[] = {{"phdr", 38}, {"pbag", 4}, {"pmod", 10}, {"pgen", 4}, {"inst", 22},
                                                                  {"ibag", 4}, {"imod", 10}, {"igen", 4}, {"shdr", 46}};
    Table tables[9];
    enum { Phdr, Pbag, Pmod, Pgen, Inst, Ibag, Imod, Igen, Shdr };
    U version = 0, samples = 0;
    error = "The SoundFont file is damaged or incomplete.";
    if (Long(bytes + 4) > size - 8) return false;
    const size_t riff = 8 + size_t(Long(bytes + 4));
    for (size_t at = 12; at + 8 <= riff;)
    {
        const size_t length = Long(bytes + at + 4), body = at + 8;
        if (length > riff - body) return false;
        if (memcmp(bytes + at, "LIST", 4) || length < 4) return false;
        for (size_t in = body + 4; in + 8 <= body + length;)
        {
            const size_t part = Long(bytes + in + 4), data = in + 8;
            if (part > body + length - data) return false;
            if (!memcmp(bytes + in, "ifil", 4) && part >= 4) version = Word(bytes + data);
            else if (!memcmp(bytes + in, "smpl", 4)) samples = U(part / 2);
            for (U kind = 0; kind < 9; ++kind)
                if (!memcmp(bytes + in, kinds[kind].name, 4))
                {
                    if (part % kinds[kind].bytes || tables[kind].data) return false;
                    tables[kind] = {bytes + data, U(part / kinds[kind].bytes)};
                }
            in = data + part;
        }
        at = body + length;
    }
    if (version == 1) { error = "This is a SoundFont 1 file (SBK). Only SoundFont 2 files (SF2) can be played."; return false; }
    if (version > 2) { error = "This SoundFont has compressed samples (SF3). Only SoundFont 2 files (SF2) can be played."; return false; }
    if (version != 2 || !samples) return false;
    // The last entry of every table only marks its end.
    for (const auto &table : tables)
        if (!table.data || !table.count) return false;
    if (tables[Phdr].count < 2 || tables[Inst].count < 2 || tables[Shdr].count < 2) return false;
    // The start of each entry in the next table, in order and inside it.
    const auto ordered = [&](const Table &from, U entry, U offset, const Table &to) {
        U before = 0;
        for (U i = 0; i < from.count; ++i)
        {
            const U index = Word(from.data + size_t(i) * entry + offset);
            if (index < before || index >= to.count) return false;
            before = index;
        }
        return true;
    };
    if (!ordered(tables[Phdr], 38, 24, tables[Pbag]) || !ordered(tables[Pbag], 4, 0, tables[Pgen]) ||
        !ordered(tables[Pbag], 4, 2, tables[Pmod]) || !ordered(tables[Inst], 22, 20, tables[Ibag]) ||
        !ordered(tables[Ibag], 4, 0, tables[Igen]) || !ordered(tables[Ibag], 4, 2, tables[Imod]))
        return false;
    const auto refers = [](const Table &generators, U kind, const Table &to) {
        for (U i = 0; i + 1 < generators.count; ++i)
            if (Word(generators.data + size_t(i) * 4) == kind && Word(generators.data + size_t(i) * 4 + 2) + 1 >= to.count) return false;
        return true;
    };
    if (!refers(tables[Pgen], 41, tables[Inst]) || !refers(tables[Igen], 53, tables[Shdr])) return false;
    for (U i = 0; i + 1 < tables[Shdr].count; ++i)
    {
        const unsigned char *sample = tables[Shdr].data + size_t(i) * 46;
        if (Word(sample + 44) & 0x8000) continue; // in the ROM of a sound card
        const U start = Long(sample + 20), end = Long(sample + 24), loop = Long(sample + 28), loop_end = Long(sample + 32);
        if (start > end || end > samples || loop > samples || loop_end > samples) return false;
    }
    error.clear();
    return true;
}
// The font of a file, null with a sentence in `error` when it cannot be used.
tsf *Load(const std::string &path, std::string &error)
{
    std::vector<unsigned char> file;
    {
        const std::unique_ptr<FILE, int (*)(FILE *)> in(fopen(path.c_str(), "rb"), fclose);
        long size = -1;
        if (in && !fseek(in.get(), 0, SEEK_END)) size = ftell(in.get());
        if (size < 0 || fseek(in.get(), 0, SEEK_SET)) { error = "The SoundFont file could not be read."; return nullptr; }
        if (size > Largest) { error = "The SoundFont file is larger than 1 GB."; return nullptr; }
        file.resize(size_t(size));
        if (size && fread(file.data(), 1, file.size(), in.get()) != file.size()) { error = "The SoundFont file could not be read."; return nullptr; }
    }
    if (!Check(file, error)) return nullptr;
    tsf *next = tsf_load_memory(file.data(), int(file.size()));
    if (!next || !tsf_get_presetcount(next))
    {
        tsf_close(next);
        error = "The SoundFont file is damaged or incomplete.";
        return nullptr;
    }
    tsf_set_output(next, TSF_STEREO_INTERLEAVED, int(Sound::OutputRate), 0.0f);
    return next;
}
bool Put(tsf *&place, const std::string &path, std::string &error)
{
    error.clear();
    tsf *next = path.empty() ? nullptr : Load(path, error);
    if (!next && !path.empty()) return false;
    bool sounds;
    {
        std::lock_guard<std::mutex> hold(font_lock);
        std::swap(place, next);
        tsf_close(next);
        sounds = font != nullptr;
    }
    // Without a main font there is nothing an extra one changes.
    if (&place == &font || sounds) Sound::SetInstruments(sounds ? Create : nullptr);
    return true;
}
} // namespace

std::string Included()
{
    if (const char *other = getenv("NEO98_INCLUDED_SOUNDFONT")) return HostSettings::Exists(other) ? other : std::string();
    const std::string contents = HostSettings::BundleContents();
    const std::string prefix = HostSettings::Parent(HostSettings::Parent(HostSettings::Executable()));
    // The Mac app, the Linux package, a checkout (the program is build/native-app/neo98-host).
    const std::string folders[] = {contents.empty() ? prefix + "/share/neo98" : contents + "/Resources",
                                   contents.empty() ? prefix : contents + "/Resources"};
    for (const auto &folder : folders)
        if (const std::string path = folder + "/soundfonts/TimGM6mb.sf2"; HostSettings::Exists(path)) return path;
    return {};
}
bool Choose(const std::string &path, std::string &error)
{
    if (path != IncludedName) return Put(font, path, error);
    const std::string included = Included();
    if (!included.empty()) return Put(font, included, error);
    error = "This build of Neo98 comes without a SoundFont.";
    return false;
}
bool ChooseExtra(const std::string &path, std::string &error) { return Put(extra_font, path, error); }
} // namespace HostSoundFont
