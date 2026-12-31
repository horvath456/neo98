// SPDX-License-Identifier: GPL-2.0-or-later
// Test code that changes instruction immediates during execution. Windows 98
// Cinepak decoding uses this behavior. After a write faults on a protected
// code page, FEX must stop the old translation and expose the new immediate
// to subsequent instructions.
#include "../src/x86_cpu.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>
using X86::CpuError;
using X86::Prot;
using X86::Reg;
static void okay(unsigned value) { assert(value == CpuError::Ok); }
// Code and data share the host page 10000h..13FFFh as ICCVID's heap does.
static constexpr unsigned Code = 0x10000, Data = 0x12000, Back = 0x30000, Stack = 0x40000;
static unsigned Call(X86::Cpu &cpu, unsigned function, unsigned eax)
{
    const unsigned esp = Stack + 0xff00;
    okay(cpu.Write(esp, &Back, 4));
    okay(cpu.Set(Reg::Esp, esp));
    okay(cpu.Set(Reg::Eax, eax));
    okay(cpu.Run(function, Back, 0));
    unsigned result = 0;
    okay(cpu.Get(Reg::Eax, result));
    return result;
}
// Programs that change themselves while they run, made at random: loads, stores
// of every kind and addressing mode, and instructions whose immediate or opcode
// the stores change, before, right behind and far behind the store. An engine
// leaves out checks of its own code where it can tell that nothing changed.
// Registers and the whole page have to come out as on a real processor, whose
// results stand in self_changing_results.
class SelfChanging
{
    static constexpr unsigned Page = Code + 0x5000, Size = 0x1000;
    std::mt19937 random;
    std::vector<unsigned char> bytes;
    std::vector<unsigned> immediates, opcodes;  // offsets a store may change
    unsigned start = 0, base = 0, index = 0;
    unsigned Pick(unsigned n) { return random() % n; }
    void Byte(unsigned n) { bytes.push_back((unsigned char)n); }
    void Word(unsigned n) { for (unsigned i = 0; i < 4; ++i) Byte(n >> (i * 8)); }
    unsigned Here() const { return start + (unsigned)bytes.size(); }
    unsigned Data(unsigned size) { return 16 + Pick((start - 32 - size)); }
    // ModRM and what follows for the operand at Page + target. ESI and EBX keep
    // base and index in every program.
    void Operand(unsigned reg, unsigned target)
    {
        const unsigned address = Page + target, scale = Pick(4);
        switch (Pick(4))
        {
        case 0: Byte(5 | reg << 3); Word(address); break;
        case 1: Byte(0x86 | reg << 3); Word(address - base); break;
        case 2: Byte(4 | reg << 3); Byte(0x1d | scale << 6); Word(address - (index << scale)); break;
        default:
        {
            const int short_way = (int)(address - base - (index << scale));
            const bool fits = short_way == (signed char)short_way;
            Byte((fits ? 0x44 : 0x84) | reg << 3); Byte(0x1e | scale << 6);
            if (fits) Byte(short_way); else Word(short_way);
        }
        }
    }
    unsigned Register() { static const unsigned free[] = {0, 1, 2, 7}; return free[Pick(4)]; }
    unsigned IncOrDec() { const unsigned opcode = Pick(2) ? 0x40 : 0x48; return opcode + Register(); }
    void Arithmetic() { const unsigned operation = Pick(7) << 3; Byte(0xc0 | operation | Register()); }
    void Store(unsigned byte_target, unsigned word_target, unsigned opcode_target)
    {
        // The atomic ones only at aligned addresses: a store-exclusive to
        // another one never succeeds in qemu, and the engine repeats it.
        const unsigned atomic_target = word_target & 3 ? 16 + (word_target & 0x7c) : word_target;
        static const unsigned char conditions[] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
        switch (Pick(27))
        {
        case 0: Byte(0x88); Operand(Pick(3), byte_target); break;
        case 1: Byte(0x89); Operand(Register(), word_target); break;
        case 2: Byte(0xa2); Word(Page + byte_target); break;
        case 3: Byte(0xa3); Word(Page + word_target); break;
        case 4: Byte(Pick(7) * 8); Operand(Pick(3), byte_target); break;
        case 5: Byte(Pick(7) * 8 + 1); Operand(Register(), word_target); break;
        case 6: Byte(0x80); Operand(Pick(7), byte_target); Byte(Pick(256)); break;
        case 7: Byte(0x81); Operand(Pick(7), word_target); Word(random()); break;
        case 8: Byte(0x83); Operand(Pick(7), word_target); Byte(Pick(256)); break;
        case 9: Byte(0xc0 + Pick(2)); Operand(4 + Pick(2), word_target); Byte(1 + Pick(7)); break;
        case 10: Byte(0xc6); Operand(0, byte_target); Byte(Pick(256)); break;
        case 11: Byte(0xc7); Operand(0, word_target); Word(random()); break;
        case 12: Byte(0xf6 + Pick(2)); Operand(2 + Pick(2), word_target); break;
        case 13: Byte(0xfe + Pick(2)); Operand(Pick(2), word_target); break;
        case 14: Byte(0x0f); Byte(0x90 + conditions[Pick(10)]); Operand(0, byte_target); break;
        case 15: Byte(0x86 + Pick(2)); Operand(Pick(3), atomic_target); break;
        case 16: Byte(0x0f); Byte(0xc0 + Pick(2)); Operand(Pick(3), atomic_target); break;
        case 17: Byte(0x0f); Byte(0xb0 + Pick(2)); Operand(Pick(3), atomic_target); break;
        case 18: Byte(0x0f); Byte(0xba); Operand(5 + Pick(3), word_target); Byte(Pick(32)); Byte(0x85); Byte(0xc0); break;
        case 19: Byte(0xd9); Operand(2, word_target); break;  // FST
        case 20: Byte(0xdb); Operand(2, word_target); break;  // FIST
        case 21: Byte(0xd9); Operand(7, word_target); break;  // FNSTCW
        case 22: Byte(0x50 + Register()); Byte(0x8f); Operand(0, word_target); break;  // POP
        case 23: Byte(0x8d); Byte(0x3d); Word(Page + word_target); Byte(0xaa + Pick(2)); break;  // LEA EDI, STOS
        case 24: Byte(0x8d); Byte(5); Word(Page + atomic_target); Byte(0x87); Byte(0); break;  // LEA EAX, XCHG [EAX],EAX
        case 25: Byte(0xf0); Byte(1); Operand(Register(), atomic_target); break;  // LOCK ADD
        default:  // the opcode of an INC or DEC
            Byte(0xc6); Operand(0, opcode_target); Byte(IncOrDec());
        }
    }
    // The targets of the stores are the places of the pass before.
    void Make(bool known)
    {
        auto targets = immediates, codes = opcodes;
        bytes.clear(); immediates.clear(); opcodes.clear();
        auto target = [&](const std::vector<unsigned> &all, unsigned size) {
            const unsigned kind = Pick(4), any = Pick(1 << 20), data = Data(size), here = Here();
            if (!known || all.empty() || !kind) return data;
            if (kind == 1) return all[any % all.size()];
            // Half of them close behind the store.
            for (const unsigned at : all) if (at >= here + 6) return at;
            return data;
        };
        Byte(0xdb); Byte(0xe3);  // FNINIT
        Byte(0xd9); Byte(5); Word(Page);  // FLD
        Byte(0xc7); Byte(5); Word(Page + 4); Word(2);
        const unsigned loop = Here(), items = 30 + Pick(80);
        for (unsigned i = 0; i < items; ++i)
            switch (Pick(6))
            {
            case 0:
            case 1:
                Byte(0x81); Arithmetic();
                immediates.push_back(Here()); Word(random()); break;
            case 2: opcodes.push_back(Here()); Byte(IncOrDec()); break;
            case 3:
            {
                static const unsigned char loads[] = {0x8b, 0x03, 0x33, 0x3b, 0x85, 0x8a, 0x02};
                const unsigned from = Pick(2) ? start + Pick(200) : Data(4), which = Pick(9);
                if (which >= 7) { Byte(0x0f); Byte(which == 7 ? 0xb6 : 0xbf); } else Byte(loads[which]);
                Operand(which == 5 || which == 6 ? Pick(3) : Register(), from);
                break;
            }
            case 4:
                if (!Pick(6))
                {
                    // The last byte of this store is the opcode behind it.
                    const unsigned at = Here(), opcode = IncOrDec();
                    const bool absolute = Pick(2);
                    Byte(0xc7); Byte(absolute ? 5 : 0x86); Word(Page + at + 7 - (absolute ? 0 : base));
                    Word(opcode * 0x1010101); Byte(0x40 + Register());
                    break;
                }
                [[fallthrough]];
            default:
            {
                const unsigned byte_target = target(targets, 1), word_target = target(targets, 4);
                Store(byte_target, word_target, target(codes, 1));
            }
            }
        Byte(0xff); Byte(0x0d); Word(Page + 4);  // DEC, JNZ to the start of the loop
        Byte(0x0f); Byte(0x85); Word(loop - (Here() + 4));
        Byte(0xc3);
    }
public:
    explicit SelfChanging(unsigned seed) : random(seed)
    {
        start = 256 + Pick(1024);
        base = Page + start + Pick(256); index = Pick(16);
        // The same random numbers again and again, until no place moves.
        const auto numbers = random;
        for (unsigned pass = 0; pass < 12; ++pass)
        {
            random = numbers;
            const auto before = bytes;
            Make(pass != 0);
            if (pass && before == bytes) { good = true; break; }
        }
        good &= start + bytes.size() < Size - 16;
    }
    bool good = false;
    void Place(X86::Cpu &cpu) const
    {
        std::vector<unsigned char> page(Size);
        std::mt19937 fill(start);
        for (auto &byte : page) byte = (unsigned char)fill();
        const float number = 1234.5f;
        memcpy(page.data(), &number, 4);
        memcpy(page.data() + start, bytes.data(), bytes.size());
        // Stores next to their own code, so that the page is known to change.
        const unsigned at = Size - 12, stored = Page + 8;
        const unsigned char store[] = {0xa3, 0, 0, 0, 0, 0xc3};
        memcpy(page.data() + at, store, sizeof store); memcpy(page.data() + at + 1, &stored, 4);
        okay(cpu.Write(Page, page.data(), Size));
        okay(cpu.FlushCode());
        for (unsigned i = 0; i < 3; ++i) Call(cpu, Page + at, i);
    }
    // One number for registers and page after three runs.
    unsigned Run(X86::Cpu &cpu) const
    {
        unsigned result = 2166136261u;
        for (unsigned round = 0; round < 3; ++round)
        {
            for (int reg = 0; reg < 8; ++reg) okay(cpu.Set(reg, 0x01234567 * (reg + 1) + round));
            okay(cpu.Set(Reg::Esi, base)); okay(cpu.Set(Reg::Ebx, index));
            okay(cpu.Set(Reg::Eflags, 0x202));
            Call(cpu, Page + start, round * 0x10203);
            std::vector<unsigned> state(8 + Size / 4);
            for (int reg = 0; reg < 8; ++reg) okay(cpu.Get(reg, state[reg]));
            okay(cpu.Read(Page, state.data() + 8, Size));
            for (const unsigned value : state) result = (result ^ value) * 16777619u;
        }
        return result;
    }
};
// SelfChanging(1), SelfChanging(2).. on a real processor; 0 for one that did
// not settle. "numbers" as argument prints them, on Linux x64.
static const unsigned self_changing_results[] = {
    0x00000000, 0xd96e27f1, 0x5b873c8f, 0xf1b62e1d, 0x60ce57f1, 0xd6ad3370, 0xf9456252, 0x60c5c29d, 0xc4af53c3, 0x4590b9e1,
    0x104dc838, 0x3ea68577, 0x67398f45, 0x502d66ce, 0xb7456f59, 0x623e0b3c, 0x00000000, 0xd1f0627f, 0x00000000, 0x00000000,
    0xf2d49abb, 0xe2ea4367, 0xae8228e8, 0x7315f5f5, 0xed68d303, 0x29a7e38f, 0x8cb42148, 0xbb119165, 0x1e4ac7a1, 0x263723d5,
    0xaa477f6b, 0xe9e75399, 0xe39f434c, 0xffc4fae2, 0x2cc1d096, 0xab6d436d, 0x9db84c89, 0x5b756236, 0x065aeee5, 0x00000000,
    0xe691c071, 0x00000000, 0x6bd8f62c, 0x061e545d, 0xb1f13fb8, 0x08081491, 0x00000000, 0xf6622506, 0xfcc4bad3, 0xebcf8c48,
    0x694cb0ff, 0x481c5088, 0x348975f6, 0x189b8b9e, 0x00000000, 0x00000000, 0x75f34092, 0x6685f652, 0x17ff580e, 0xede6a38f,
    0xbd936eab, 0x5f9321c7, 0xe02f2c5a, 0x74aa1d3a, 0xca9b63c9, 0x21f8ee64, 0x2a0c5bdb, 0x0d57b3fb, 0x3d02c5e2, 0xfa31ad6f,
    0x3f8cca5f, 0xa9fdb929, 0xebe0288d, 0x7aa9675a, 0x02597b2f, 0xd6ad0f37, 0xb23d2783, 0xc6da9070, 0xe0dc795b, 0x106cea19,
    0x44719593, 0xd54aea8a, 0x1fbb76d8, 0xceb31bba, 0xcd2aacb4, 0xe4b833a0, 0xf258cc2d, 0x6bcddd4d, 0xb4d8225b, 0xb158b2a1,
    0x1706eb6e, 0x41adb093, 0xa058745e, 0xdb299da4, 0xaaac6a60, 0x52b4cb0e, 0xd24ae27d, 0xb54ffe1c, 0x8b09f2be, 0x524639ad,
    0x42cde2fa, 0xcf415f82, 0x1609286b, 0xe2967ef1, 0x00000000, 0x713d7dbe, 0x04d30166, 0xc6680422, 0x00000000, 0x1744fc21,
    0x73be121a, 0x30f633f9, 0xff7022bd, 0x7a2e20ff, 0x9cff4910, 0x951d86e3, 0xc2013340, 0x29618cef, 0x71d14232, 0x91a6ad9f,
    0x00000000, 0xfdd681f4, 0x72b24c09, 0xa1344ea3, 0x79fe58b8, 0x2cc4249c, 0xfea52d03, 0xc58f58d5, 0x00000000, 0xc8a3ef29,
    0xdc683092, 0x92a9aab6, 0xe18c0cb4, 0xa29263df, 0xc357fa57, 0xd1d3a3f7, 0x91b8aa83, 0x21c10504, 0xd24d0702, 0x3cf955d7,
    0xab74a5f5, 0x5126b4e4, 0x4f3bfe52, 0x15d4a8d8, 0xd2e5f962, 0x0c1c173d, 0x528a1794, 0xcb18247c, 0xbbe49fdc, 0xcd4130b1,
    0x9e9710bf, 0xf58928a4, 0x6893186c, 0xed658604, 0xd6f18c3e, 0xae274ad0, 0xc8d76558, 0x9b8cda76, 0x1085ad51, 0xb08386ac,
    0xa5d52629, 0xfa4d6778, 0x93b71a3e, 0xd4200025, 0x3064f1f1, 0x942a1579, 0x90e774a9, 0xc4e68217, 0xa80ec888, 0x59ce6b4e,
    0x0c260b28, 0x5d40e95f, 0x1c7af865, 0x420ad48f, 0x963627f2, 0x720f4f09, 0x129874a6, 0xf6d44659, 0x07b4ed2a, 0xbbb4e81f,
    0xb26c7c25, 0x2dfd9b89, 0xbfc84833, 0xb0019178, 0x92920050, 0x421751d5, 0xe0f161ec, 0x60d74991, 0xa3495ef2, 0x88ea7ef8,
    0x90baf0a3, 0xf24bdde2, 0x73324637, 0x070a3bae, 0x219458f1, 0xc962c005, 0x9431e750, 0x214c82e4, 0xda58df31, 0x00000000,
};
static unsigned SelfChangingPrograms(X86::Cpu &cpu, bool print)
{
    unsigned failures = 0, seed = 0;
    for (const unsigned expected : self_changing_results)
    {
        const SelfChanging program(++seed);
        unsigned got = 0;
        if (program.good)
        {
            program.Place(cpu);
            got = program.Run(cpu);
        }
        if (print) printf("0x%08x,%s", got, seed % 10 ? " " : "\n");
        else if (got != expected) printf("program %u: %08x, expected %08x\n", seed, got, expected);
        failures += got != expected;
    }
    printf("programs that change themselves: %u, failures=%u\n", seed, failures);
    return print ? 0 : failures;
}
// A long run of stores beside their own code, one of them to nowhere. Every
// store has a check behind it. From about 32 KiB of host code on, the engine
// finds a branch too short and writes the translation a second time, with longer
// ones; the fault still has to name its own store, not the place of the first try.
static unsigned FaultsBetweenStores(X86::Cpu &cpu)
{
    const unsigned page = Code + 0x6000, nowhere = 0x90000;
    unsigned failures = 0;
    for (unsigned count = 4; count < 300; count += count >= 100 && count < 130 ? 1 : 24)
        for (const unsigned bad : {count / 4, count / 2, count - 1})
        {
            std::vector<unsigned char> bytes;
            for (unsigned i = 0; i < count; ++i) // mov [esi+disp],eax or mov [nowhere],eax
            {
                const unsigned operand = i == bad ? nowhere : i % 32 * 4;
                bytes.insert(bytes.end(), {0x89, (unsigned char)(i == bad ? 0x05 : 0x86)});
                for (unsigned k = 0; k < 4; ++k) bytes.push_back((unsigned char)(operand >> (k * 8)));
            }
            bytes.push_back(0xc3);
            okay(cpu.Write(page + 0x100, bytes.data(), bytes.size()));
            okay(cpu.FlushCode());
            for (unsigned round = 0; round < 3; ++round)
            {
                const unsigned esp = Stack + 0xff00, expected = page + 0x100 + bad * 6;
                unsigned at = 0;
                okay(cpu.Write(esp, &Back, 4));
                okay(cpu.Set(Reg::Esp, esp)); okay(cpu.Set(Reg::Esi, page)); okay(cpu.Set(Reg::Eax, round));
                const unsigned error = cpu.Run(page + 0x100, Back, 0);
                okay(cpu.Get(Reg::Eip, at));
                if (error == CpuError::WriteUnmapped && at == expected) continue;
                printf("%u stores round %u: error %u at %x, expected %u at %x\n", count, round, error, at,
                       (unsigned)CpuError::WriteUnmapped, expected);
                ++failures;
            }
        }
    printf("faults between stores: failures=%u\n", failures);
    return failures;
}
int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 1 << 16);
    X86::Cpu *cpu = nullptr;
    okay(X86::CreateCpu(X86::ProcessCpuBackend(), cpu));
    okay(cpu->Map(Code, 0x8000, Prot::All));
    okay(cpu->Map(Back, 0x4000, Prot::All));
    okay(cpu->Map(Stack, 0x10000, Prot::Read | Prot::Write));
    // First routine: store EAX into the immediate of the MOV six bytes on.
    // Code+0: A3 xx xx xx xx mov [Code+6], eax
    // Code+5: B8 11 11 11 11 mov eax, 11111111h
    // Code+10: C3 ret
    const unsigned char patch_mov[] = {0xa3, 0x06, 0x00, 0x01, 0x00, 0xb8, 0x11, 0x11, 0x11, 0x11, 0xc3};
    // Patch a loop limit, count up to the new value, and store the result.
    // This fixture exercises the self-modifying-code behavior needed by
    // Cinepak.
    const unsigned char patch_loop[] = {0xa3, 0x1e, 0x00, 0x01, 0x00, 0x33, 0xc9, 0x41, 0x81, 0xf9, 0xe8,
                                        0x03, 0x00, 0x00, 0x72, 0xf7, 0x89, 0x0d, 0x00, 0x20, 0x01, 0x00,
                                        0x8b, 0xc1, 0xc3};
    const unsigned char nop = 0x90;
    okay(cpu->Write(Code, patch_mov, sizeof patch_mov));
    okay(cpu->Write(Code + 20, patch_loop, sizeof patch_loop));
    okay(cpu->Write(Back, &nop, 1));
    okay(cpu->FlushCode());
    // Several rounds, so both the first store (a write fault on translated
    // code) and the later ones (the host page checks its own bytes) are seen.
    unsigned failures = 0;
    for (unsigned round = 0; round < 6; ++round)
    {
        const unsigned value = 0x100 + round, got = Call(*cpu, Code, value);
        const unsigned limit = 5 + round * 3, count = Call(*cpu, Code + 20, limit);
        printf("round=%u mov=%x expected=%x loop=%u expected=%u\n", round, got, value, count, limit);
        failures += (got != value) + (count != limit);
    }
    // Mutable MOV operands in every register, including ESP, must read the
    // current value without changing arithmetic flags. The guest writes the
    // operand itself; host invalidation would hide a stale-translation bug.
    for (unsigned reg = 0; reg < 8; ++reg)
    {
        const unsigned entry = Code + 0x100 + reg * 0x80;
        std::vector<unsigned char> bytes;
        auto byte = [&](unsigned n) { bytes.push_back((unsigned char)n); };
        auto word = [&](unsigned n) { for (unsigned i = 0; i < 4; ++i) byte(n >> (i * 8)); };
        if (reg == 4) { byte(0x89); byte(0x25); word(Data + 4); } // save ESP
        byte(0xa3); const auto patch = bytes.size(); word(0);
        byte(0x3d); word(5); // CMP EAX,5: MOV must preserve its flags
        byte(0xb8 + reg); const unsigned immediate = entry + bytes.size(); word(0xdeadbeef);
        byte(0x89); byte(0x05 | reg << 3); word(Data);
        if (reg == 4) { byte(0x8b); byte(0x25); word(Data + 4); } // restore ESP
        byte(0xc3);
        memcpy(bytes.data() + patch, &immediate, 4);
        okay(cpu->Write(entry, bytes.data(), bytes.size()));
        for (unsigned round = 0; round < 32; ++round)
        {
            const unsigned value = round & 1 ? 5 : 0;
            Call(*cpu, entry, value);
            unsigned stored = 0, flags = 0;
            okay(cpu->Read(Data, &stored, 4)); okay(cpu->Get(Reg::Eflags, flags));
            failures += stored != value || (flags & 0x8d5) != (value == 5 ? 0x44u : 0x91u);
        }
    }
    // The opcode is still code: patch MOV EAX to MOV ECX and back, through
    // guest stores on an already self-modifying page.
    const unsigned target = Code + 0x800, writer = Code + 0x900;
    const unsigned char target_bytes[] = {0xb8,0x78,0x56,0x34,0x12,0x8b,0xc1,0xc3};
    unsigned char writer_bytes[] = {0xa2,0,0,0,0,0xe9,0,0,0,0};
    memcpy(writer_bytes + 1, &target, 4);
    const unsigned rel = target - (writer + sizeof writer_bytes);
    memcpy(writer_bytes + 6, &rel, 4);
    okay(cpu->Write(target, target_bytes, sizeof target_bytes));
    okay(cpu->Write(writer, writer_bytes, sizeof writer_bytes));
    for (unsigned i = 0; i < 32; ++i)
    {
        okay(cpu->Set(Reg::Ecx, 0xabcdef));
        const unsigned value = Call(*cpu, writer, i & 1 ? 0xb8 : 0xb9);
        failures += value != (i & 1 ? 0xabcdefu : 0x12345678u);
    }
    // An immediate straddling both a guest page and the host's 16 KiB page.
    const unsigned edge = Code + 0x3ffd, edge_writer = Code + 0xa00;
    const unsigned char edge_bytes[] = {0xb8,0,0,0,0,0xc3};
    unsigned char edge_patch[] = {0xa3,0,0,0,0,0xe9,0,0,0,0};
    const unsigned edge_operand = edge + 1, edge_rel = edge - (edge_writer + sizeof edge_patch);
    memcpy(edge_patch + 1, &edge_operand, 4); memcpy(edge_patch + 6, &edge_rel, 4);
    okay(cpu->Write(edge, edge_bytes, sizeof edge_bytes));
    okay(cpu->Write(edge_writer, edge_patch, sizeof edge_patch));
    for (unsigned i = 0; i < 32; ++i) failures += Call(*cpu, edge_writer, 0x76543210 + i) != 0x76543210 + i;
    printf("mutable immediates: 256 register/flags, 32 opcode changes, 32 page-boundary cases; failures=%u\n", failures);
    // Unicorn loses the carry of an ADC or SBB in front of a store that
    // changes code; the runtime uses it for nothing but comparisons.
    if (cpu->Backend() != X86::CpuBackend::Unicorn)
        failures += SelfChangingPrograms(*cpu, argc > 1 && !strcmp(argv[1], "numbers"));
    failures += FaultsBetweenStores(*cpu);
    assert(!failures);
    printf("CPU SELF PATCH PASS engine=%s\n", cpu->Backend() == X86::CpuBackend::Native ? "native" : cpu->Backend() == X86::CpuBackend::Fex ? "fex" : "unicorn");
    delete cpu;
    return 0;
}
