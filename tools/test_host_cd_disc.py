# SPDX-License-Identifier: GPL-2.0-or-later
"""The music of a CD in a real drive (tools/host_cd_disc.h), with a slow
imitation of the drive: the player waits for a sector instead of skipping it,
reads ahead, follows a jump, hears silence where the disc cannot be read, and
the device is closed when nothing is read. On macOS also the table of
contents. Needs no disc.

    python3 tools/test_host_cd_disc.py [FOLDER]

With the folder of a mounted CD (macOS) it also reads the music of that disc.
"""
import sys
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

CHECK = r'''
#include "host_cd_disc.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
using namespace std::chrono;
using HostCdDisc::Disc;
static bool Wait(CdAudio::Disc &disc, unsigned lba, int limit = 5000)
{
    const auto start = steady_clock::now();
    while (!disc.Ready(lba))
    {
        if (steady_clock::now() - start > milliseconds(limit)) return false;
        std::this_thread::sleep_for(milliseconds(1));
    }
    return true;
}
// The drive rests: a slow machine takes longer to read ahead.
static bool Rests(const std::atomic<int> &open, int limit = 10000)
{
    const auto start = steady_clock::now();
    while (open)
    {
        if (steady_clock::now() - start > milliseconds(limit)) return false;
        std::this_thread::sleep_for(milliseconds(1));
    }
    return true;
}
int main(int argc, char **argv)
{
    std::atomic<int> open{0}, reads{0};
    unsigned char sector[2352];
    {
        // One data track, one audio track from 1000 to 4000; 2000 to 2024 is
        // a scratch.
        Disc disc({{1, false, 0, 1000}, {2, true, 1000, 3000}}, 4000,
                  [&](unsigned lba, unsigned count, unsigned char *out) {
                      assert(open == 1 && lba + count <= 4000);
                      ++reads;
                      std::this_thread::sleep_for(milliseconds(5));
                      for (unsigned i = 0; i < count; ++i) memset(out + i * 2352, (lba + i) % 251 + 1, 2352);
                      return lba + count <= 2000 || lba >= 2025;
                  },
                  [&](bool begin) { open += begin ? 1 : -1; });
        CdAudio::Track t;
        assert(disc.Tracks() == 2 && disc.LeadOut() == 4000 && disc.TrackAt(1, t) && t.audio && !disc.TrackAt(2, t));
        std::this_thread::sleep_for(milliseconds(30));
        assert(!reads); // a disc nobody plays is left alone
        assert(!disc.Ready(1000) && !disc.ReadAudio(1000, 1, sector));
        for (unsigned lba = 1000; lba < 4000; ++lba)
        {
            if (lba == 1500) lba = 1900; // a jump forward
            assert(Wait(disc, lba) && disc.ReadAudio(lba, 1, sector) == 1);
            const bool scratch = sector[0] == 0;
            if (scratch) assert(lba >= 1976 && lba < 2049);
            else assert(sector[0] == lba % 251 + 1 && sector[2351] == sector[0]);
            if (lba == 2010) assert(scratch);
        }
        assert(disc.Ready(4000)); // behind the end there is nothing to wait for
        assert(Wait(disc, 1200) && disc.ReadAudio(1200, 1, sector) == 1 && sector[0] == 1200 % 251 + 1);
        // Ten seconds ahead, then the drive rests.
        assert(Rests(open));
        const int before = reads;
        assert(disc.Ready(1200 + 700) && !disc.ReadAudio(1200 + 800, 1, sector));
        // It reads on for the player, and rests again.
        assert(Wait(disc, 1200 + 700 + 745) && reads > before && Rests(open));
        disc.Ready(3000); // the end comes while the drive reads
    }
    assert(open == 0);
#ifdef __APPLE__
    // Entries of 11 bytes: session, control and ADR, 0, point, 4 bytes, and the
    // time of the track.
    const unsigned char toc[] = {0, 46, 1, 1,
        1, 0x14, 0, 0xa0, 0, 0, 0, 0, 1, 0, 0,
        1, 0x10, 0, 0xa2, 0, 0, 0, 0, 0, 10, 0,
        1, 0x14, 0, 1, 0, 0, 0, 0, 0, 2, 0,
        1, 0x10, 0, 2, 0, 0, 0, 0, 0, 6, 1};
    std::vector<CdAudio::Track> tracks;
    unsigned end = 0;
    assert(HostCdDisc::ParseToc(toc, sizeof toc, tracks, end) && tracks.size() == 2 && end == 600);
    assert(!tracks[0].audio && tracks[0].start == 0 && tracks[0].length == 301);
    assert(tracks[1].audio && tracks[1].start == 301 && tracks[1].length == 299);
    assert(!HostCdDisc::ParseToc(toc, 26, tracks, end));
#endif
    assert(!HostCdDisc::Open("/"));
    if (argc > 1)
    {
        CdAudio::Disc *disc = HostCdDisc::Open(argv[1]);
        assert(disc);
        CdAudio::Track t, song;
        for (unsigned i = 0; disc->TrackAt(i, t); ++i)
        {
            printf("track %u %s from %u, %u seconds\n", t.number, t.audio ? "audio" : "data", t.start, t.length / 75);
            if (t.audio && t.length > song.length) song = t;
        }
        const auto start = steady_clock::now();
        const bool first = Wait(*disc, song.start + 300, 20000);
        const auto waited = duration_cast<milliseconds>(steady_clock::now() - start).count();
        // Four seconds at the pace of the player.
        unsigned late = 0, loud = 0;
        for (unsigned i = 0; first && i < 300; ++i)
        {
            const bool ready = disc->Ready(song.start + 300 + i);
            late += !ready;
            if (ready && disc->ReadAudio(song.start + 300 + i, 1, sector))
                for (unsigned char b : sector) if (b) { ++loud; break; }
            std::this_thread::sleep_for(microseconds(13333));
        }
        printf("track %u: first sector after %d ms, %u of 300 sectors late, %u with sound\n", song.number,
               int(waited), late, loud);
        delete disc;
        assert(first && !late && loud > 100);
    }
    puts("HOST CD DISC PASS");
}
'''

if __name__ == '__main__':
    tools = Path(__file__).resolve().parent
    with TemporaryDirectory() as folder:
        source, program = Path(folder) / 'check.cpp', Path(folder) / 'check'
        source.write_text(CHECK)
        run(['c++', '-std=c++20', '-Wall', '-Wextra', '-pthread', '-I', str(tools), str(source), '-o', str(program)],
            check=True)
        raise SystemExit(run([str(program), *sys.argv[1:]], timeout=60).returncode)
