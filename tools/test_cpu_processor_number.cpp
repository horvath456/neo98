// SPDX-License-Identifier: GPL-2.0-or-later
// The guest's machine has one processor, number 0, on whichever core of the
// host the thread happens to run. FEX asked Linux for the core and looked up
// its name behind the end of a list of one: Max Payne's demo, which asks for
// the processor's name (CPUID 80000002h), crashed on cores 1 to 3 of a
// Raspberry Pi 5.
#include "../src/x86_cpu.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#ifdef __linux__
#include <sched.h>
#endif
using namespace X86;
static void okay(unsigned e) { assert(e == CpuError::Ok); }
int main()
{
    Cpu *cpu = nullptr;
    okay(CreateCpu(ProcessCpuBackend(), cpu));
    okay(cpu->Map(0x400000, 0x1000, Prot::All));
    okay(cpu->Map(0x600000, 0x1000, Prot::Read | Prot::Write));
    const unsigned char cpuid[] = {0x0f, 0xa2}, rdtscp[] = {0x0f, 0x01, 0xf9};
    okay(cpu->Write(0x400000, cpuid, sizeof cpuid));
    okay(cpu->Write(0x400100, rdtscp, sizeof rdtscp));
    okay(cpu->InvalidateCode(0x400000, 0x1000));
    okay(cpu->Set(Reg::Esp, 0x600800));
    auto ask = [&](unsigned leaf, unsigned (&out)[4]) {
        okay(cpu->Set(Reg::Eax, leaf));
        okay(cpu->Set(Reg::Ecx, 0));
        okay(cpu->Run(0x400000, 0x400002, 100));
        okay(cpu->Get(Reg::Eax, out[0])); okay(cpu->Get(Reg::Ebx, out[1]));
        okay(cpu->Get(Reg::Ecx, out[2])); okay(cpu->Get(Reg::Edx, out[3]));
    };
    char first[49] = {};
    unsigned cores = 0;
    auto check = [&](unsigned core) {
        char name[49] = {};
        unsigned out[4];
        for (unsigned leaf = 0; leaf < 3; ++leaf)
        {
            ask(0x80000002 + leaf, out);
            memcpy(name + leaf * 16, out, 16);
        }
        ask(1, out);
        const unsigned apic = out[1] >> 24;
        okay(cpu->Set(Reg::Ecx, 0xffffffff));
        okay(cpu->Run(0x400100, 0x400103, 100));
        unsigned aux = 0;
        okay(cpu->Get(Reg::Ecx, aux));
        printf("host core %u: name \"%s\" apic=%u tsc_aux=%u\n", core, name, apic, aux);
        fflush(stdout);
        if (!cores++)
            memcpy(first, name, sizeof first);
        assert(name[0] && !strcmp(name, first));
        assert(apic == 0 && aux == 0);
    };
#ifdef __linux__
    cpu_set_t allowed;
    assert(!sched_getaffinity(0, sizeof allowed, &allowed));
    for (unsigned core = 0; core < CPU_SETSIZE; ++core)
        if (CPU_ISSET(core, &allowed))
        {
            cpu_set_t one;
            CPU_ZERO(&one);
            CPU_SET(core, &one);
            assert(!sched_setaffinity(0, sizeof one, &one));
            check(core);
        }
#else
    check(0);
#endif
    printf("CPU PROCESSOR NUMBER PASS cores=%u\n", cores);
    delete cpu;
}
