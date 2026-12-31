// SPDX-License-Identifier: GPL-2.0-or-later
// A DLL that is unloaded and loaded again at its address runs the translations
// the code buffer still has (NEO98CodeStore::Reuse), and never those of another
// DLL at that address, of patched code or of a page that is gone. Runs under
// the engine NEO98_CPU selects. Run: tools/test_linux_arm64_cpu.py.
#include "../src/x86_cpu.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace X86;
static void okay(unsigned error) { assert(error == CpuError::Ok); }
static constexpr unsigned Library = 0x100000, Program = 0x200000, Back = 0x20000, Stack = 0x30000;
static constexpr unsigned Code = Prot::Read | Prot::Exec;
static unsigned Run(Cpu &cpu, unsigned &value)
{
    const unsigned esp = Stack + 0x3ff0;
    okay(cpu.Write(esp, &Back, 4)); okay(cpu.Set(Reg::Esp, esp));
    const unsigned error = cpu.Run(Program, Back, 0);
    okay(cpu.Get(Reg::Eax, value)); return error;
}
static void Call(Cpu &cpu, unsigned expected)
{
    // Often enough that the blocks are linked to each other.
    for (unsigned n = 0; n < 4; ++n)
    {
        unsigned value = 0; okay(Run(cpu, value));
        if (value != expected) { printf("got %x, expected %x\n", value, expected); assert(false); }
    }
}
static void Put(Cpu &cpu, unsigned at, const void *bytes, unsigned size) { okay(cpu.Write(at, bytes, size)); }
// Two pages that call each other: EAX = first + 2 * second + 1.
static void Load(Cpu &cpu, unsigned first, unsigned second)
{
    okay(cpu.Map(Library, 0x3000, Prot::Read | Prot::Write));
    unsigned char one[] = {0xb8, 0, 0, 0, 0,                      // mov eax,first
                           0xb9, 2, 0, 0, 0,                      // mov ecx,2
                           0xe8, 0, 0, 0, 0,                      // again: call Library+0x1ffe
                           0x49, 0x75, 0xf8, 0x40, 0xc3};         // dec ecx; jnz again; inc eax; ret
    unsigned char two[] = {0x05, 0, 0, 0, 0, 0xc3};               // add eax,second; ret; crosses a page
    memcpy(one + 1, &first, 4); memcpy(two + 1, &second, 4);
    const unsigned from = Library + 0x10 + 15, distance = Library + 0x1ffe - from;
    memcpy(one + 11, &distance, 4);
    Put(cpu, Library + 0x10, one, sizeof one); Put(cpu, Library + 0x1ffe, two, sizeof two);
    okay(cpu.Protect(Library, 0x3000, Code));
}
int main()
{
    Cpu *cpu = nullptr; okay(CreateCpu(ProcessCpuBackend(), cpu));
    okay(cpu->Map(Back, 0x1000, Prot::All)); okay(cpu->Map(Stack, 0x4000, Prot::Read | Prot::Write));
    okay(cpu->Map(Program, 0x1000, Prot::Read | Prot::Write));
    const unsigned char nop = 0x90; Put(*cpu, Back, &nop, 1);
    // The program stays; its link into the library has to go with the library.
    unsigned char program[] = {0xe8, 0, 0, 0, 0, 0x05, 0, 0, 1, 0, 0xc3}; // call Library+0x10; add eax,0x10000; ret
    const unsigned distance = Library + 0x10 - (Program + 5); memcpy(program + 1, &distance, 4);
    Put(*cpu, Program, program, sizeof program); okay(cpu->Protect(Program, 0x1000, Code));
    const struct { unsigned first, second; } versions[] = {{0x1000, 0x10}, {0x1000, 0x10}, {0x2000, 0x10}, {0x1000, 0x10},
                                                           {0x1000, 0x30}, {0x2000, 0x10}, {0x1000, 0x30}, {0x1000, 0x10}};
    unsigned value = 0;
    for (const auto &v : versions)
    {
        const unsigned expected = v.first + 2 * v.second + 1 + 0x10000;
        Load(*cpu, v.first, v.second); Call(*cpu, expected);
        // Patched while it stays, and put back.
        const unsigned patched = v.second + 0x100;
        okay(cpu->Protect(Library + 0x1000, 0x2000, Prot::Read | Prot::Write));
        Put(*cpu, Library + 0x1fff, &patched, 4); okay(cpu->Protect(Library + 0x1000, 0x2000, Code));
        Call(*cpu, expected + 0x200);
        // The same from code that the guest may still write.
        okay(cpu->Protect(Library + 0x1000, 0x2000, Prot::All));
        Put(*cpu, Library + 0x1fff, &v.second, 4); okay(cpu->InvalidateCode(Library + 0x1000, 0x2000));
        Call(*cpu, expected); okay(cpu->Protect(Library + 0x1000, 0x2000, Code)); Call(*cpu, expected);
        okay(cpu->Unmap(Library, 0x3000));
        assert(Run(*cpu, value) == CpuError::FetchUnmapped);
    }
    // Only one of the two pages comes back: the block over both must not.
    Load(*cpu, 0x1000, 0x10); Call(*cpu, 0x11021);
    okay(cpu->Unmap(Library + 0x2000, 0x1000));
    // (FEXCore calls the missing half not executable, Unicorn not mapped.)
    unsigned eip = 0;
    assert(CpuMemoryError(Run(*cpu, value))); okay(cpu->Get(Reg::Eip, eip)); assert(eip == Library + 0x1ffe && value == 0x1000);
    delete cpu;
    printf("CPU CODE KEPT PASS: unloaded and loaded again, other code there, patched, half gone\n");
}
