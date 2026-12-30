// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_dos_vm.h"
#include "host_volume.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <unistd.h>

static DosVm::Session *start(const char *directory, const char *command)
{
    const auto *p = DosVm::Current();
    DosVm::Launch launch;
    snprintf(launch.directory, sizeof launch.directory, "%s", directory);
    snprintf(launch.command, sizeof launch.command, "%s", command);
    char error[512]{};
    auto *session = p->Start(p->owner, launch, error, sizeof error);
    if (!session) fprintf(stderr, "%s\n", error);
    assert(session);
    return session;
}

static void ended(DosVm::Session *session, unsigned expected)
{
    const auto *p = DosVm::Current();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    unsigned code = 0;
    bool crashed = false, finished = false;
    char message[512]{};
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (p->Finished(p->owner, session, code, crashed, message, sizeof message)) { finished = true; break; }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    fprintf(stderr, "DOS DRIVE exit=%u expected=%u finished=%u crashed=%u %s\n", code, expected, finished, crashed, message);
    assert(finished && !crashed && code == expected);
    p->Stop(p->owner, session);
}

// A fixed disk between the first two free letters used to put the CDs
// on D: and F:. MSCDEX accepted D: but refused F: in the DOS machine.
static void consecutive(char *iso, char *folder)
{
    char host[] = "host", cd[] = "--cdrom", disk[] = "--drive-readonly", fixed[] = "E=fixed";
    char *args[] = {host, cd, iso, disk, fixed, cd, folder};
    const auto pair = HostVolume::Scan(7, args);
    assert(pair.count == 3 && pair.extra[1].letter == 'E' && pair.extra[1].readonly);
    assert(pair.extra[0].letter == 'F' && pair.extra[2].letter == 'G');
    HostDosVm::Drive discs[2]{};
    for (unsigned i = 0; i < 2; ++i)
    {
        const auto &d = pair.extra[i * 2];
        assert(d.cdrom && d.directory == (i ? folder : iso));
        discs[i] = {d.letter, d.directory, false, nullptr, nullptr, true};
    }
    HostDosVm::Install(nullptr, discs, 2);
    ended(start("F:\\WIN98", "PAIR.COM"), 46);
    ended(start("G:\\WIN98", "PAIR.COM"), 46);
    // A single CD still takes the first available letter. So does a pair
    // when the next letter is free too.
    assert(HostVolume::Scan(5, args).extra[0].letter == 'D');
    fixed[0] = 'F';
    const auto adjacent = HostVolume::Scan(7, args);
    assert(adjacent.extra[0].letter == 'D' && adjacent.extra[2].letter == 'E');
}

int main(int argc, char **argv)
{
    assert(argc == 7);
    // As on the Mac, keep the resolved path but use the selected name
    // for the format: game.IsO points at disc.img, tracks.cue at broken.iso.
    char image[PATH_MAX], cue[PATH_MAX];
    assert(realpath(argv[3], image) && realpath(argv[6], cue));
    assert(HostVolume::DosCdrom(image, HostVolume::DiscFormat(argv[3])));
    assert(HostVolume::DosCdrom(cue, HostVolume::DiscFormat(argv[6])));
    assert(HostVolume::DosTracks(HostVolume::DiscFormat(argv[6])) && !HostVolume::DosTracks(HostVolume::DiscFormat(argv[3])));
    // The Linux folder picker accepts directories regardless of suffix.
    assert(HostVolume::DosCdrom(argv[4], HostVolume::CdFormat::Folder));
    assert(HostVolume::DosCdrom(argv[4]));
    assert(HostVolume::DosCdrom(argv[3]));
    assert(HostVolume::DosCdrom(argv[6]));
    assert(HostVolume::DosTracks(std::string(argv[6])) && !HostVolume::DosTracks(std::string(argv[3])) && !HostVolume::DosTracks(std::string(argv[4])));
    assert(!HostVolume::DosCdrom(argv[4], HostVolume::CdFormat::Iso));
    HostDosVm::Drive drives[26]{};
    drives[0] = {'G', argv[1], false};
    HostDosVm::Install(nullptr, drives, 1);
    auto *waiting = start("G:\\", "WAIT.COM");
    const auto *p = DosVm::Current();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    char program[16]{};
    while (std::chrono::steady_clock::now() < deadline)
    {
        p->Program(p->owner, waiting, program, sizeof program);
        if (!strcmp(program, "WAIT")) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    assert(!strcmp(program, "WAIT"));
    ended(start("G:\\", "EXTERR.COM"), 47);
    // A second Finder-open mounts H: while the first DOS game still runs.
    drives[1] = {'H', argv[1], false};
    HostDosVm::Install(nullptr, drives, 2);
    ended(start("H:\\", "DONE.COM"), 42);
    // An unreadable disc must not leave an MSCDEX registration behind.
    drives[2] = {'D', argv[5], false, nullptr, nullptr, true};
    HostDosVm::Install(nullptr, drives, 3);
    ended(start("G:\\", "DISC.COM"), 1);
    // Nor does a CUE sheet that cannot be read.
    drives[2] = {'D', argv[6], false, nullptr, nullptr, true, true};
    HostDosVm::Install(nullptr, drives, 3);
    ended(start("G:\\", "DISC.COM"), 1);
    // A new session sees both an ISO and a CD folder as read-only CDs.
    for (int i = 3; i <= 4; ++i)
    {
        drives[2] = {'D', i == 3 ? image : argv[i], false, nullptr, nullptr, true};
        HostDosVm::Install(nullptr, drives, 3);
        ended(start("D:\\WIN98", "DISC.COM"), 44);
        ended(start("G:\\", "FIND.COM"), 45);
        ended(start("D:\\WIN98", "WRITE.COM"), 5);
        ended(start("G:\\", "EXACT.COM"), 5);
        ended(start("G:\\", "MATCH.COM"), 5);
        ended(start("G:\\", "NOMATCH.COM"), 2);
    }
    HostDosVm::Install(nullptr, drives, 2);
    ended(start("G:\\", "DISC.COM"), 1);
    // A reused core slot takes the new directory, including clearing an
    // overlay that belonged to the previous configuration.
    drives[1] = {'H', argv[2], false};
    HostDosVm::Install(nullptr, drives, 2);
    ended(start("H:\\", "DONE.COM"), 43);
    // DOS may create a file on a read-only folder drive, but only in
    // memory. The next writable mount must not inherit the overlay.
    HostVolume::Drive folder;
    assert(folder.Open(argv[2], false, "TEST"));
    const std::string marker = std::string(argv[2]) + "/MARK.TXT";
    assert(access(marker.c_str(), F_OK) != 0);
    Volume::Mount('H', &folder, Volume::Fixed, false);
    HostDosVm::Install(nullptr, drives, 2);
    ended(start("H:\\", "CREATE.COM"), 0);
    assert(access(marker.c_str(), F_OK) != 0);
    HostVolume::Drive writable;
    assert(writable.Open(argv[2], true, "TEST"));
    Volume::Mount('H', &writable, Volume::Fixed, true);
    HostDosVm::Install(nullptr, drives, 2);
    ended(start("H:\\", "CREATE.COM"), 0);
    assert(remove(marker.c_str()) == 0);
    Volume::Mount('H', nullptr);
    for (unsigned i = 0; i < 26; ++i) drives[i] = {char('A' + i), argv[2], false};
    HostDosVm::Install(nullptr, drives, 26);
    ended(start("Y:\\", "DONE.COM"), 43);
    // Updating later sessions did not disturb the first session's machine.
    p->Key(p->owner, waiting, 0x0d, 0x1c, false, true);
    p->Key(p->owner, waiting, 0x0d, 0x1c, false, false);
    ended(waiting, 7);
    consecutive(argv[3], argv[4]);
    HostDosVm::Uninstall();
    puts("DOS DRIVE REFRESH PASS");
}
