// SPDX-License-Identifier: GPL-2.0-or-later
// Map, MapHost, Protect and Unmap under X86::Cpu in random order, against a
// plain model: which guest pages exist, their rights and their bytes. The
// engine changes neighbouring host pages with one system call where it can;
// a run that is one page too long or too short shows here.
#include "../src/host_shared_memory.h"
#include "../src/x86_cpu.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
using namespace X86;
static void okay(unsigned error) { assert(error == CpuError::Ok); }
struct Page
{
    bool mapped = false;
    unsigned prot = 0;
    int shared = -1; // page of the shared block, or private
    unsigned value = 0;
};
static constexpr unsigned Base = 0x100000, Pages = 96, Code = 0x1000;
static Page model[Pages];
static unsigned block_value[Pages]; // of the shared block
static unsigned &Value(unsigned page) { return model[page].shared < 0 ? model[page].value : block_value[model[page].shared]; }
static unsigned Address(unsigned page) { return Base + page * 0x1000 + page * 4; }
static unsigned SharedAddress(unsigned page) { return page * 0x1000 + 0x800; }
static unsigned Where(unsigned page)
{ return model[page].shared < 0 ? Address(page) : Base + page * 0x1000 + (SharedAddress(model[page].shared) & 0xfff); }
static bool Refuse(Cpu &, unsigned, unsigned, unsigned, void *) { return false; }
static unsigned Access(Cpu &cpu, bool write, unsigned address, unsigned &eax)
{
    unsigned char code[5] = {(unsigned char)(write ? 0xa3 : 0xa1)};
    memcpy(code + 1, &address, 4);
    okay(cpu.Write(Code, code, sizeof code));
    okay(cpu.InvalidateCode(Code, 0x1000));
    okay(cpu.Set(Reg::Eax, eax));
    const unsigned error = cpu.Run(Code, Code + 5, 100);
    cpu.Get(Reg::Eax, eax);
    return error;
}
int main()
{
    Cpu *cpu = nullptr;
    okay(CreateCpu(ProcessCpuBackend(), cpu));
    okay(cpu->SetFaultHook(Refuse, nullptr));
    okay(cpu->Map(Code, 0x1000, Prot::All));
    auto *block = static_cast<unsigned char *>(HostSharedMemory::Allocate(Pages * 0x1000));
    assert(block);
    for (unsigned p = 0; p < Pages; ++p)
    {
        block_value[p] = 0xb0000000 + p;
        memcpy(block + SharedAddress(p), &block_value[p], 4);
    }
    // The same offset in a host page on both sides (Cpu::MapHost).
    const unsigned host_pages = unsigned(HostSharedMemory::PageBytes() / 0x1000);
    std::mt19937 random(98);
    const auto pick = [&](unsigned n) { return unsigned(random() % n); };
    const unsigned rights[] = {Prot::None, Prot::Read, Prot::Read | Prot::Write, Prot::All};
    unsigned operations[4] = {}, refused = 0, checks = 0, stamp = 1;
    for (unsigned step = 0; step < 4000; ++step)
    {
        const unsigned operation = pick(4), prot = rights[pick(4)];
        unsigned first = pick(Pages), count = 1 + pick(pick(3) ? 6 : Pages - first);
        // Protect and Unmap want pages that are all there, Map none: the
        // range ends where that ends, most of the time.
        if (pick(8))
        {
            while (first < Pages && model[first].mapped != (operation >= 2)) ++first;
            unsigned fits = 0;
            while (fits < count && first + fits < Pages && model[first + fits].mapped == (operation >= 2)) ++fits;
            count = fits;
        }
        if (!count) continue;
        const unsigned last = first + count - 1;
        if (last >= Pages) continue;
        const unsigned address = Base + first * 0x1000, size = count * 0x1000;
        unsigned mapped = 0;
        for (unsigned p = first; p <= last; ++p) mapped += model[p].mapped;
        if (operation == 0)
        {
            const unsigned error = cpu->Map(address, size, prot);
            assert((error == CpuError::Ok) == (mapped == 0));
            if (error) continue;
            for (unsigned p = first; p <= last; ++p) model[p] = {true, prot, -1, 0};
        }
        else if (operation == 1)
        {
            const unsigned from = (first % host_pages) + host_pages * pick((Pages - count) / host_pages);
            if (from + count > Pages) continue;
            const unsigned error = cpu->MapHost(address, size, prot, block + from * 0x1000);
            if (mapped) { assert(error); continue; }
            // A large host page shows one source only.
            if (error) { assert(host_pages > 1); ++refused; continue; }
            for (unsigned p = first; p <= last; ++p) model[p] = {true, prot, int(from + p - first), 0};
        }
        else if (operation == 2)
        {
            const unsigned error = cpu->Protect(address, size, prot);
            assert((error == CpuError::Ok) == (mapped == count));
            if (error) continue;
            for (unsigned p = first; p <= last; ++p) model[p].prot = prot;
        }
        else
        {
            const unsigned error = cpu->Unmap(address, size);
            assert((error == CpuError::Ok) == (mapped == count));
            if (error) continue;
            for (unsigned p = first; p <= last; ++p) model[p] = {};
        }
        ++operations[operation];
        // The changed pages and two neighbours on each side, with the bytes
        // the host sees; one of them with instructions too.
        const unsigned from = first < 2 ? 0 : first - 2, to = last + 2 < Pages ? last + 2 : Pages - 1;
        for (unsigned p = from; p <= to; ++p)
        {
            unsigned seen = 0;
            const unsigned error = cpu->Read(Where(p), &seen, 4);
            assert((error == CpuError::Ok) == model[p].mapped);
            if (error) continue;
            assert(seen == Value(p));
            ++checks;
        }
        for (const unsigned p : {from + pick(to - from + 1), first, last})
        {
            // Unicorn 2 lets an access through whose page refused one before,
            // until something else empties its table: only accesses that are
            // allowed say anything there.
            const bool fex = cpu->Backend() == CpuBackend::Fex;
            const bool readable = model[p].mapped && model[p].prot & Prot::Read;
            const bool writable = model[p].mapped && model[p].prot & Prot::Write;
            unsigned eax = 0x55555555;
            if (readable || fex)
            {
                const unsigned error = Access(*cpu, false, Where(p), eax);
                assert((error == CpuError::Ok) == readable);
                assert(!readable || eax == Value(p));
                ++checks;
            }
            eax = 0xc0000000 + stamp++;
            const unsigned written = eax;
            if (writable || fex)
            {
                const unsigned error = Access(*cpu, true, Where(p), eax);
                assert((error == CpuError::Ok) == writable);
                if (writable) Value(p) = written;
                ++checks;
            }
            if (!model[p].mapped) continue;
            unsigned seen = 0;
            okay(cpu->Read(Where(p), &seen, 4));
            assert(seen == Value(p));
        }
    }
    // Every shared byte in its place, whoever wrote it.
    for (unsigned p = 0; p < Pages; ++p) assert(!memcmp(block + SharedAddress(p), &block_value[p], 4));
    printf("CPU MEMORY RANDOM PASS engine=%s map=%u host=%u protect=%u unmap=%u refused=%u checks=%u\n",
           cpu->Backend() == CpuBackend::Fex ? "fex" : "unicorn", operations[0], operations[1], operations[2], operations[3],
           refused, checks);
    delete cpu;
    HostSharedMemory::Free(block);
    return 0;
}
