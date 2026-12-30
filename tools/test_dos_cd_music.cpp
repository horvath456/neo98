// SPDX-License-Identifier: GPL-2.0-or-later
// Starts MUSIC.COM from the CD image argv[1] and writes the sound of the DOS
// session to argv[2] (tools/test_dos_cd_music.py).
#include "host_dos_vm.h"
#include "host_volume.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

int main(int argc, char **argv)
{
    assert(argc == 3);
    const auto format = HostVolume::DiscFormat(argv[1]);
    assert(HostVolume::DosCdrom(argv[1], format) && HostVolume::DosTracks(format));
    HostDosVm::Drive drive{'D', argv[1], false, nullptr, nullptr, true, true};
    HostDosVm::Install(nullptr, &drive, 1);
    const auto *p = DosVm::Current();
    DosVm::Launch launch;
    snprintf(launch.directory, sizeof launch.directory, "D:\\WIN98");
    snprintf(launch.command, sizeof launch.command, "MUSIC.COM");
    char error[512]{};
    auto *session = p->Start(p->owner, launch, error, sizeof error);
    if (!session) fprintf(stderr, "%s\n", error);
    assert(session);
    FILE *sound = fopen(argv[2], "wb");
    assert(sound);
    unsigned code = 0;
    bool crashed = false, finished = false;
    bool ejected = false;
    unsigned long long heard = 0;
    std::vector<short> samples(2 * DosVm::AudioRate);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!finished && std::chrono::steady_clock::now() < deadline)
    {
        finished = p->Finished(p->owner, session, code, crashed, error, sizeof error);
        const unsigned got = p->Audio(p->owner, session, samples.data(), DosVm::AudioRate);
        fwrite(samples.data(), 4, got, sound);
        for (unsigned i = 0; i < got; ++i) heard += samples[2 * i] > 2000;
        // The CD leaves the list while the program plays from it: the
        // session keeps the disc it has.
        if (heard > 5000 && !ejected)
        {
            HostDosVm::Install(nullptr, &drive, 0);
            ejected = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    fclose(sound);
    printf("DOS CD MUSIC exit=%u finished=%u crashed=%u %s\n", code, finished, crashed, error);
    p->Stop(p->owner, session);
    HostDosVm::Uninstall();
    return finished && !crashed && code == 42 && ejected ? 0 : 1;
}
