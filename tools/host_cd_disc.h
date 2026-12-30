// SPDX-License-Identifier: GPL-2.0-or-later
// The audio tracks of a CD in a real drive: the provider of src/cd_audio.h for
// a CD-ROM that is a folder. The files of the disc come from the folder macOS
// mounts; its music does not, so the table of contents and the audio sectors
// are read from the device below it. Linux has no such provider yet: the disc
// is a data track there.
//
// A drive needs up to seconds for a sector and the player runs on the audio
// thread, so a thread of the disc reads ahead and Ready says whether a sector
// is there. The device is open only while it reads, or macOS could not eject
// the disc.
#pragma once
#include "../src/cd_audio.h"
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifdef __APPLE__
#include <IOKit/storage/IOCDMediaBSDClient.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <unistd.h>
#endif
namespace HostCdDisc
{
using U = unsigned;
class Disc final : public CdAudio::Disc
{
  public:
    // Reads `count` audio sectors from `lba` on. False when the drive cannot.
    using Reader = std::function<bool(U lba, U count, unsigned char *out)>;
    // Opens the device for a run of reads (true) and closes it again (false).
    using Session = std::function<void(bool)>;
    static constexpr U Piece = 25;     // sectors of one read, a third of a second
    static constexpr U Start = 75;     // a second, before the music starts: the drive spins up
    static constexpr U Ahead = 750;    // ten seconds
    static constexpr U Refill = 375;   // read again when less than this is left

    Disc(std::vector<CdAudio::Track> list, U end, Reader read, Session run)
        : tracks(std::move(list)), lead_out(end), reader(std::move(read)), session(std::move(run)),
          worker([this] { Work(); })
    {
    }
    ~Disc() override
    {
        {
            std::lock_guard<std::mutex> hold(lock);
            stop = true;
        }
        wake.notify_one();
        worker.join();
    }
    U Tracks() const override { return U(tracks.size()); }
    bool TrackAt(U index, CdAudio::Track &out) const override
    {
        if (index >= tracks.size())
            return false;
        out = tracks[index];
        return true;
    }
    U LeadOut() const override { return lead_out; }
    bool Ready(U lba) override
    {
        std::lock_guard<std::mutex> hold(lock);
        if (lba >= lead_out)
            return true;
        const bool here = lba >= first && lba < first + Held();
        const U left = here ? first + Held() - lba : 0;
        wanted = lba;
        if (!asked && left < Refill && lba + left < lead_out)
        {
            asked = true;
            wake.notify_one();
        }
        if (!here)
            starting = true;
        else if (left >= Start || lba + left >= lead_out)
            starting = false;
        return !starting;
    }
    U ReadAudio(U lba, U sectors, unsigned char *out) override
    {
        std::lock_guard<std::mutex> hold(lock);
        U done = 0;
        for (; done < sectors && lba + done >= first && lba + done < first + Held(); ++done)
            memcpy(out + size_t(done) * CdAudio::SectorBytes,
                   data.data() + size_t(lba + done - first) * CdAudio::SectorBytes, CdAudio::SectorBytes);
        return done;
    }

  private:
    U Held() const { return U(data.size() / CdAudio::SectorBytes); }
    void Work()
    {
        std::vector<unsigned char> piece(size_t(Piece) * CdAudio::SectorBytes);
        std::unique_lock<std::mutex> hold(lock);
        for (;;)
        {
            wake.wait(hold, [this] { return stop || asked; });
            if (stop)
                return;
            hold.unlock();
            session(true);
            hold.lock();
            while (!stop)
            {
                // A jump of the player leaves what is held behind.
                if (wanted < first || wanted > first + Held())
                {
                    data.clear();
                    first = wanted;
                }
                const U next = first + Held();
                if (next >= lead_out || next - wanted >= Ahead)
                    break;
                const U count = std::min(Piece, lead_out - next);
                hold.unlock();
                // What cannot be read is silence, and the music goes on.
                if (!reader(next, count, piece.data()))
                    std::fill(piece.begin(), piece.end(), 0);
                hold.lock();
                if (next != first + Held())
                    continue;
                if (wanted > first)
                {
                    const U behind = std::min(wanted - first, Held());
                    data.erase(data.begin(), data.begin() + size_t(behind) * CdAudio::SectorBytes);
                    first += behind;
                }
                data.insert(data.end(), piece.begin(), piece.begin() + size_t(count) * CdAudio::SectorBytes);
            }
            asked = false;
            hold.unlock();
            session(false);
            hold.lock();
        }
    }
    const std::vector<CdAudio::Track> tracks;
    const U lead_out;
    const Reader reader;
    const Session session;
    std::mutex lock;
    std::condition_variable wake;
    std::vector<unsigned char> data; // the sectors from `first` on
    U first = 0, wanted = 0;
    bool asked = false, starting = true, stop = false;
    std::thread worker; // last: it uses everything above
};

#ifdef __APPLE__
// The tracks of a full table of contents (READ TOC format 2).
inline bool ParseToc(const unsigned char *bytes, size_t size, std::vector<CdAudio::Track> &tracks, U &lead_out)
{
    tracks.clear();
    lead_out = 0;
    for (size_t at = sizeof(CDTOC); at + sizeof(CDTOCDescriptor) <= size; at += sizeof(CDTOCDescriptor))
    {
        CDTOCDescriptor entry;
        memcpy(&entry, bytes + at, sizeof entry);
        const U frames = (entry.p.minute * 60u + entry.p.second) * CdAudio::SectorsPerSecond + entry.p.frame;
        if (entry.adr != 1 || frames < CdAudio::Pregap)
            continue;
        if (entry.point >= 1 && entry.point <= 99)
            tracks.push_back({entry.point, !(entry.control & 4), frames - CdAudio::Pregap, 0});
        else if (entry.point == 0xa2)
            lead_out = std::max(lead_out, frames - CdAudio::Pregap);
    }
    std::sort(tracks.begin(), tracks.end(), [](const auto &a, const auto &b) { return a.start < b.start; });
    for (size_t i = 0; i < tracks.size(); ++i)
    {
        const U end = i + 1 < tracks.size() ? tracks[i + 1].start : lead_out;
        if (end <= tracks[i].start)
            return false;
        tracks[i].length = end - tracks[i].start;
    }
    return !tracks.empty();
}
// The disc whose volume is mounted at `folder`; null when that is no CD or has
// no music.
inline Disc *Open(const std::string &folder)
{
    struct statfs volume;
    if (statfs(folder.c_str(), &volume) || strcmp(folder.c_str(), volume.f_mntonname))
        return nullptr;
    unsigned unit = 0;
    if (sscanf(volume.f_mntfromname, "/dev/disk%u", &unit) != 1)
        return nullptr;
    const std::string device = "/dev/rdisk" + std::to_string(unit);
    const int file = open(device.c_str(), O_RDONLY | O_NONBLOCK);
    if (file < 0)
        return nullptr;
    unsigned char toc[2048] = {};
    dk_cd_read_toc_t request = {};
    request.format = kCDTOCFormatTOC;
    request.formatAsTime = 1;
    request.address.session = 1;
    request.bufferLength = sizeof toc;
    request.buffer = toc;
    const bool read = !ioctl(file, DKIOCCDREADTOC, &request);
    close(file);
    std::vector<CdAudio::Track> tracks;
    U lead_out = 0;
    if (!read || !ParseToc(toc, std::min<size_t>(request.bufferLength, sizeof toc), tracks, lead_out) ||
        std::none_of(tracks.begin(), tracks.end(), [](const auto &t) { return t.audio; }))
        return nullptr;
    // Both functions run on the thread of the disc only.
    auto handle = std::make_shared<int>(-1);
    return new Disc(
        std::move(tracks), lead_out,
        [handle](U lba, U count, unsigned char *out) {
            dk_cd_read_t sectors = {};
            sectors.offset = uint64_t(lba) * kCDSectorSizeCDDA;
            sectors.sectorArea = kCDSectorAreaUser;
            sectors.sectorType = kCDSectorTypeCDDA;
            sectors.bufferLength = count * kCDSectorSizeCDDA;
            sectors.buffer = out;
            return *handle >= 0 && !ioctl(*handle, DKIOCCDREAD, &sectors) &&
                   sectors.bufferLength == count * kCDSectorSizeCDDA;
        },
        [handle, device](bool begin) {
            if (begin)
                *handle = open(device.c_str(), O_RDONLY | O_NONBLOCK);
            else if (*handle >= 0)
            {
                close(*handle);
                *handle = -1;
            }
        });
}
#else
inline Disc *Open(const std::string &) { return nullptr; }
#endif
// Puts the music of the CD mounted at `folder` into the drive, or none. The
// disc before it is no longer used by the player when Insert returns.
inline void Insert(char letter, const std::string &folder)
{
    static Disc *discs[26];
    Disc *&here = discs[letter - 'A'], *before = here;
    here = Open(folder);
    CdAudio::Insert(letter, here);
    delete before;
}
} // namespace HostCdDisc
