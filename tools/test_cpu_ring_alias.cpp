// SPDX-License-Identifier: GPL-2.0-or-later
// One block of host memory at two guest addresses, as \\.\QUARTZ.VXD maps
// its rings (src/x86_memory.cpp, src/host_shared_memory.h): a guest write
// through either half shows in the other, a write of the host in both, and
// the second half goes without the first. Runs under the engine NEO98_CPU
// selects. Build: tools/test_cpu_ring_alias.py.
#include "../src/host_shared_memory.h"
#include "../src/x86_cpu.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using X86::CpuError;
using X86::Prot;
static void okay(unsigned value) { assert(value == CpuError::Ok); }
static constexpr unsigned Code = 0x10000, Ring = 0x400000; // above mmap_min_addr of Linux
// mov eax,[address] (A1) or mov [address],eax (A3) run by the guest.
static unsigned Access(X86::Cpu *cpu, bool write, unsigned address, unsigned &eax)
{
    unsigned char code[5] = {(unsigned char)(write ? 0xa3 : 0xa1)};
    memcpy(code + 1, &address, 4);
    okay(cpu->Write(Code, code, sizeof code));
    okay(cpu->InvalidateCode(Code, 0x1000));
    okay(cpu->Set(X86::Reg::Eax, eax));
    const unsigned error = cpu->Run(Code, Code + 5, 100);
    cpu->Get(X86::Reg::Eax, eax);
    return error;
}
static const char *Name(X86::CpuBackend backend)
{
    return backend == X86::CpuBackend::Fex ? "fex" : backend == X86::CpuBackend::Native ? "native" : "unicorn";
}
// A ring of `pages` pages: true when the engine mapped both halves, and then
// every check passed.
static bool RingOf(X86::Cpu *cpu, unsigned pages, unsigned &checks)
{
    const unsigned bytes = pages * 4096;
    auto *host = static_cast<unsigned char *>(HostSharedMemory::Allocate(bytes));
    assert(host && !(reinterpret_cast<uintptr_t>(host) % HostSharedMemory::PageBytes()));
    for (unsigned i = 0; i < bytes; ++i)
        assert(!host[i]);
    if (cpu->MapHost(Ring, bytes, Prot::Read | Prot::Write, host) != CpuError::Ok)
    {
        HostSharedMemory::Free(host);
        return false;
    }
    if (cpu->MapHost(Ring + bytes, bytes, Prot::Read | Prot::Write, host) != CpuError::Ok)
    {
        okay(cpu->Unmap(Ring, bytes));
        HostSharedMemory::Free(host);
        return false;
    }
    unsigned eax = 0x5a5a1234;
    // The guest writes the first half and reads the second, and back.
    okay(Access(cpu, true, Ring + 100, eax));
    eax = 0;
    okay(Access(cpu, false, Ring + bytes + 100, eax));
    assert(eax == 0x5a5a1234);
    eax = 0xa5a54321;
    okay(Access(cpu, true, Ring + 2 * bytes - 8, eax));
    eax = 0;
    okay(Access(cpu, false, Ring + bytes - 8, eax));
    assert(eax == 0xa5a54321);
    // A block that wraps reads in one piece from the end of the first half.
    eax = 0x11223344;
    okay(Access(cpu, true, Ring, eax));
    eax = 0x55667788;
    okay(Access(cpu, true, Ring + bytes - 4, eax));
    eax = 0;
    okay(Access(cpu, false, Ring + bytes - 2, eax));
    assert(eax == 0x33445566);
    checks += 3;
    // The host's bytes are the guest's in both halves.
    unsigned value = 0;
    memcpy(&value, host + 100, 4);
    assert(value == 0x5a5a1234);
    const unsigned mark = 0x0badf00d;
    memcpy(host + 200, &mark, 4);
    eax = 0;
    okay(Access(cpu, false, Ring + 200, eax));
    assert(eax == mark);
    eax = 0;
    okay(Access(cpu, false, Ring + bytes + 200, eax));
    assert(eax == mark);
    checks += 2;
    // The second half goes; the first stays with its bytes.
    okay(cpu->Unmap(Ring + bytes, bytes));
    eax = 0;
    okay(Access(cpu, false, Ring + 200, eax));
    assert(eax == mark);
    assert(Access(cpu, false, Ring + bytes + 200, eax) != CpuError::Ok);
    okay(cpu->Unmap(Ring, bytes));
    checks += 2;
    HostSharedMemory::Free(host);
    return true;
}
int main()
{
    X86::Cpu *cpu = nullptr;
    okay(X86::CreateCpu(X86::ProcessCpuBackend(), cpu));
    okay(cpu->Map(Code, 0x1000, Prot::All));
    unsigned checks = 0;
    // A ring of 64 KiB, what QUARTZ.DLL asks for, maps on every engine.
    const bool large = RingOf(cpu, 16, checks);
    assert(large);
    // Four pages are one host page of 16 KiB, before and after one that cannot be.
    const bool whole = RingOf(cpu, 4, checks);
    assert(whole);
    // One page maps where the host's page is 4 KiB or the engine maps
    // 4 KiB pages itself; FEXCore shares whole host pages only.
    const bool small = RingOf(cpu, 1, checks);
    assert(small || (cpu->Backend() == X86::CpuBackend::Fex && HostSharedMemory::PageBytes() > 4096));
    const bool again = RingOf(cpu, 4, checks);
    assert(again);
#ifdef NEO98_SHARED_MEMORY_FILE
    const char *way = "file";
#else
    const char *way = "allocator";
#endif
    printf("CPU RING ALIAS PASS engine=%s memory=%s page=%u small=%d checks=%u\n", Name(cpu->Backend()), way,
           HostSharedMemory::PageBytes(), small ? 1 : 0, checks);
    delete cpu;
    return 0;
}
