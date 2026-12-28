// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_dos_vm.h"
#include "host_volume.h"
#include <cassert>
#include <chrono>
#include <cstdio>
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

int main(int argc, char **argv)
{
    assert(argc == 6);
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
    // A second Finder-open mounts H: while the first DOS game still runs.
    drives[1] = {'H', argv[1], false};
    HostDosVm::Install(nullptr, drives, 2);
    ended(start("H:\\", "DONE.COM"), 42);
    // An unreadable disc must not leave an MSCDEX registration behind.
    drives[2] = {'D', argv[5], false, nullptr, nullptr, true};
    HostDosVm::Install(nullptr, drives, 3);
    ended(start("G:\\", "DISC.COM"), 1);
    // A new session sees both an ISO and a CD folder as read-only CDs.
    for (int i = 3; i <= 4; ++i)
    {
        drives[2] = {'D', argv[i], false, nullptr, nullptr, true};
        HostDosVm::Install(nullptr, drives, 3);
        ended(start("D:\\WIN98", "DISC.COM"), 44);
        ended(start("G:\\", "FIND.COM"), 45);
        ended(start("D:\\WIN98", "WRITE.COM"), 5);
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
    HostDosVm::Uninstall();
    puts("DOS DRIVE REFRESH PASS");
}
