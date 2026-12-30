// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_dos_vm.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <initializer_list>
#include <thread>

int main(int argc, char **argv)
{
    assert(argc == 2);
    HostDosVm::Drive drive{'D', argv[1], false};
    HostDosVm::Install(nullptr, &drive, 1);
    const auto *p = DosVm::Current();
    for (const char *program : {"DEFAULT.COM", "PIXELS.COM", "XONLY.COM", "YONLY.COM", "CELLS.COM"})
    {
        DosVm::Launch launch;
        snprintf(launch.directory, sizeof launch.directory, "D:\\");
        snprintf(launch.command, sizeof launch.command, "%s", program);
        char error[256]{};
        auto *session = p->Start(p->owner, launch, error, sizeof error);
        assert(session);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        unsigned code = 0, step = 0;
        bool crashed = false, finished = false;
        while (std::chrono::steady_clock::now() < deadline)
        {
            if (p->Finished(p->owner, session, code, crashed, error, sizeof error)) { finished = true; break; }
            // Stay inside the last cell, not at 65535. Alternate two nearby
            // points and click until the program sees the button after reset.
            const unsigned offset = step++ % 2;
            p->Mouse(p->owner, session, 0, 0, 159 * 65536 / 160 + offset, 49 * 65536 / 50 + offset, offset);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        p->Stop(p->owner, session);
        printf("%s exit=%u crashed=%u\n", program, code, crashed);
        fflush(stdout);
        assert(finished && !crashed && code == 42);
    }
    HostDosVm::Uninstall();
    puts("DOS TEXT MOUSE PASS");
}
