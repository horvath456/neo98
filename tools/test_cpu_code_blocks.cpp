// SPDX-License-Identifier: GPL-2.0-or-later
// InvalidateCode over a range of several mapped blocks forgets the code of all
// of them. Unicorn turns the start of a range into a RAM address once and
// counts on from there; the blocks of neighbouring guest pages are no
// neighbours in RAM, so the code behind the first block stayed. A 16-bit DLL
// that was freed and loaded again at the same place ran the far calls of its
// earlier copy: SETUPX.DLL with LZEXPAND.DLL ended with a protection fault.
// Build: tools/test_cpu_code_blocks.py.
#include "../src/x86_cpu.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using X86::CpuError;
using X86::Prot;
using X86::Reg;
static void okay(unsigned value) { assert(value == CpuError::Ok); }
int main()
{
    X86::Cpu *cpu = nullptr;
    okay(X86::CreateCpu(X86::ProcessCpuBackend(), cpu));
    // Host pages of 16 KB: every block is one of them. The one mapped between
    // the two neighbours keeps them apart in RAM.
    constexpr unsigned Block = 0x4000, First = 0x20000, Second = First + Block, Other = 0x80000;
    unsigned char *host[3] = {};
    const unsigned order[3] = {First, Other, Second};
    for (unsigned i = 0; i < 3; ++i)
    {
        host[i] = static_cast<unsigned char *>(aligned_alloc(Block, Block));
        memset(host[i], 0x90, Block);
        okay(cpu->MapHost(order[i], Block, Prot::All, host[i]));
    }
    // mov eax, N and a jump out of the block, written by the host. The run
    // ends elsewhere: Unicorn forgets the code around the end of a run itself.
    const auto run = [&](unsigned char *memory, unsigned address, unsigned char number)
    {
        const unsigned away = Other + 0x100 - (address + 10);
        const unsigned char code[] = {0xb8, number, 0, 0, 0, 0xe9, (unsigned char)away, (unsigned char)(away >> 8),
                                      (unsigned char)(away >> 16), (unsigned char)(away >> 24)};
        memcpy(memory, code, sizeof code);
        okay(cpu->InvalidateCode(First, 2 * Block));
        okay(cpu->Set(Reg::Eax, 0));
        okay(cpu->Run(address, Other + 0x100, 0));
        unsigned eax = 0;
        okay(cpu->Get(Reg::Eax, eax));
        printf("%05x: wrote %u, ran %u\n", address, number, eax);
        return eax == number;
    };
    bool good = true;
    for (unsigned char number = 1; number <= 3; ++number)
    {
        good &= run(host[0], First, number);
        good &= run(host[2], Second, number + 10);
    }
    printf("CPU CODE BLOCKS %s engine=%s\n", good ? "PASS" : "FAILED", cpu->Backend() == X86::CpuBackend::Fex ? "fex" : "unicorn");
    delete cpu;
    return good ? 0 : 1;
}
