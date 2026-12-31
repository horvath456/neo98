// SPDX-License-Identifier: GPL-2.0-or-later
// The INT 21h functions of DOS a 16-bit Windows program calls in protected
// mode beyond the file functions of src/ne_loader.cpp (Win16DosCall), the
// BIOS clock of INT 1Ah, and the parts of the DPMI host and INT 2Fh that
// Windows 98 SE offers it. docs/WIN16-INTERRUPTS.md says what each answers;
// tools/dos_interrupts_win16_fixture.asm measured the answers in Windows 98
// SE under QEMU (tools/test_dos_interrupts_win16_host.py).
#include "system_vm.h"
#include "win16_machine.h"
#include "win98_ne_task.h"
#include "x86_app.h"
#include <stdio.h>
#include <string.h>
namespace X86
{
namespace
{
// The paragraph of DOS's data in the first megabyte (SysVars at 26h, a
// drive parameter block at 200h), and the places of the tables INT 21h
// answers far pointers to.
constexpr unsigned DosData = 0x0080;
constexpr unsigned InDosOffset = 0x0321, MediaOffset = 0x0330, DbcsOffset = 0x0340;
constexpr unsigned TerminatorOffset = 0x0350;
bool Letter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
char Upper(char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; }
unsigned Bcd(unsigned value) { return (value / 10) << 4 | value % 10; }
unsigned FromBcd(unsigned value) { return (value >> 4) * 10 + (value & 15); }
// The characters that end a name in an FCB (29h, the FCB functions).
bool Terminator(unsigned char c)
{
    return c <= ' ' || strchr(".\"/\\[]:|<>+=;,", c) != nullptr;
}
} // namespace

// Whether the drives are FAT32 to DOS's calls: 1Fh and 32h then have no
// drive parameter block to give (src/ne_loader.cpp).
bool Application::Win16DosDrivesFat32() { return true; }

// INT 21h functions Win16DosCall does not carry itself. False when the
// function is not one of them either.
bool Application::Win16DosMore(unsigned &result)
{
    auto &machine = *win16.state;
    const unsigned ax = Register(Reg::Eax) & 0xffff, function = ax >> 8, al = ax & 0xff;
    const unsigned flags = Register(Reg::Eflags);
    auto ok = [&](unsigned value) {
        Register(Reg::Eflags, flags & ~1u);
        result = value;
        return true;
    };
    auto fail = [&](unsigned error) {
        Register(Reg::Eflags, flags | 1u);
        result = error;
        machine.RememberDosError(error);
        return true;
    };
    auto low = [&](int reg, unsigned value) { Register(reg, (Register(reg) & 0xffff0000u) | (value & 0xffff)); };
    auto byte = [&](int reg, unsigned value) { Register(reg, (Register(reg) & 0xffffff00u) | (value & 0xff)); };
    const unsigned dl = Register(Reg::Edx) & 0xff;
    switch (function)
    {
    case 0x00: // Terminate: the task ends as with 4Ch and code 0 (KRNL386
               // takes both the same way; not measured, the measuring program
               // would have ended).
        Register(Reg::Eax, (Register(Reg::Eax) & 0xffff0000u) | 0x4c00u);
        return Win16DosCall(result);
    // ------------------------------------------------------- the console
    case 0x01: // Read the keyboard with echo, 07h and 08h without. A task's
    case 0x07: // standard input is CON of the system VM, whose keyboard the
    case 0x08: // port never has (Win16StandardHandle): it reads as a file at
               // its end does, the character 1Ah.
    case 0x03: // AUX input, the same.
        return ok((ax & 0xff00) | 0x1a);
    case 0x02: // Display the character in DL, AUX output, printer output:
    case 0x04: // the output of the standard devices goes nowhere here
    case 0x05: // (Win16StandardHandle); AL is the character.
        return ok((ax & 0xff00) | dl);
    case 0x06: // Direct console I/O: DL = FFh reads, nothing is there (ZF and
               // AL 0); any other DL is written, AL the character.
        if (dl == 0xff)
        {
            Register(Reg::Eflags, (flags & ~1u) | 0x40u);
            result = ax & 0xff00;
            return true;
        }
        return ok((ax & 0xff00) | dl);
    case 0x09: // Display the string at DS:DX up to '$': AL 0 (measured).
        return ok(ax & 0xff00);
    case 0x0a: // Buffered input into DS:DX: an empty line.
    {
        const unsigned buffer = Win16Linear(Register(Reg::Ds), Register(Reg::Edx) & 0xffff);
        if (buffer)
        {
            const unsigned char line[2] = {0, 13};
            Store(buffer + 1, line, 2);
        }
        return ok(ax);
    }
    case 0x0b: // The state of standard input: nothing waits, AL 0.
        return ok(ax & 0xff00);
    case 0x0c: // Flush the input, then the input function in AL.
        if (al == 0x01 || al == 0x07 || al == 0x08)
            return ok((ax & 0xff00) | 0x1a);
        if (al == 0x06 && dl == 0xff)
        {
            Register(Reg::Eflags, (flags & ~1u) | 0x40u);
            result = ax & 0xff00;
            return true;
        }
        return ok(ax & 0xff00);
    // ------------------------------------------- the functions without a job
    case 0x18: case 0x1d: case 0x1e: case 0x20: // CP/M's numbers
    case 0x61: case 0x6b: case 0x6d: case 0x6e: case 0x6f:
        return ok(ax & 0xff00);
    // --------------------------------------------------------- the FCBs
    case 0x0f: case 0x10: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
    case 0x21: case 0x22: case 0x23: case 0x24: case 0x27: case 0x28:
        return Win16DosFcb(function, result);
    case 0x29:
        return Win16DosParse(result);
    // ------------------------------------------------------------- disks
    case 0x1b: // Allocation information of the default drive (1Bh) or of
    case 0x1c: // the drive in DL (1Ch): AL sectors per cluster, CX bytes per
    case 0x1f: // sector, DX clusters, DS:BX the media byte. 1Fh: the drive
               // parameter block of the default drive, as 32h.
    {
        const char letter = function == 0x1c && dl ? char('A' + dl - 1) : files.current[0];
        if (function == 0x1f)
        {
            Register(Reg::Edx, (Register(Reg::Edx) & 0xffffff00u));
            Register(Reg::Eax, 0x3200);
            const bool answered = Win16DosCall(result);
            result = (result & 0xff) | 0x1f00;
            return answered;
        }
        const unsigned scratch = Win16Scratch();
        const unsigned selector = Win16RealModeSelector(DosData);
        if (!scratch || !selector)
            return false;
        const char root[4] = {letter, ':', '\\', 0};
        Store(scratch, root, sizeof root);
        const unsigned a[] = {scratch, scratch + 8, scratch + 12, scratch + 16, scratch + 20};
        if (letter < 'A' || letter > 'Z' || !files.store.Drive(letter) || !Api("GetDiskFreeSpaceA", a))
        {
            machine.RememberDosError(15);
            return ok((ax & 0xff00) | 0xff);
        }
        const unsigned per_cluster = Read32(scratch + 8), bytes = Read32(scratch + 12), clusters = Read32(scratch + 20);
        const unsigned char media = letter <= 'B' ? 0xf0 : 0xf8;
        Store(Win16RealModeImage() + DosData * 16 + MediaOffset, &media, 1);
        low(Reg::Ecx, bytes);
        low(Reg::Edx, clusters > 0xffff ? 0xffff : clusters);
        Register(Reg::Ds, selector);
        low(Reg::Ebx, MediaOffset);
        return ok((ax & 0xff00) | (per_cluster & 0xff));
    }
    case 0x53: // Translate the BIOS parameter block at DS:SI into the drive
               // parameter block at ES:BP.
    {
        const unsigned bpb = Win16Linear(Register(Reg::Ds), Register(Reg::Esi) & 0xffff);
        const unsigned dpb = Win16Linear(Register(Reg::Es), Register(Reg::Ebp) & 0xffff);
        if (!bpb || !dpb)
            return ok(ax);
        unsigned char in[25] = {}, out[0x21] = {};
        Read(bpb, in, sizeof in);
        auto word = [&](unsigned at) { return unsigned(in[at] | in[at + 1] << 8); };
        auto put = [&](unsigned at, unsigned v) { out[at] = v & 0xff; out[at + 1] = (v >> 8) & 0xff; };
        Read(dpb, out, 2); // the drive and the unit stay
        const unsigned bytes = word(0), per_cluster = in[2] ? in[2] : 1, reserved = word(3), fats = in[5];
        const unsigned roots = word(6), fat_size = word(11);
        unsigned sectors = word(8);
        if (!sectors)
            sectors = word(21) | word(23) << 16;
        unsigned shift = 0;
        while ((1u << shift) < per_cluster) ++shift;
        const unsigned directory = reserved + fats * fat_size;
        const unsigned first = directory + (roots * 32 + (bytes ? bytes : 512) - 1) / (bytes ? bytes : 512);
        put(2, bytes);
        out[4] = (unsigned char)(per_cluster - 1);
        out[5] = (unsigned char)shift;
        put(6, reserved);
        out[8] = (unsigned char)fats;
        put(9, roots);
        put(0x0b, first);
        const unsigned clusters = sectors > first ? (sectors - first) / per_cluster + 1 : 0;
        put(0x0d, clusters > 0xffff ? 0xffff : clusters);
        put(0x0f, fat_size);
        put(0x11, directory);
        out[0x17] = in[10];
        out[0x18] = 0xff;
        put(0x1d, 0xffff);
        put(0x1f, 0xffff);
        Store(dpb, out, sizeof out);
        return ok(ax);
    }
    case 0x69: // The volume serial number: 6900h fills the block at DS:DX
               // (info level, serial, label, the name of the file system),
               // 6901h sets it.
    {
        const unsigned bl = Register(Reg::Ebx) & 0xff;
        const char letter = bl ? char('A' + bl - 1) : files.current[0];
        const unsigned block = Win16Linear(Register(Reg::Ds), Register(Reg::Edx) & 0xffff);
        if (!files.store.Drive(letter))
            return fail(15);
        if (al != 0 && al != 1)
            return fail(1);
        if (!block)
            return fail(1);
        if (al == 1)
            return ok(ax);
        unsigned char info[23] = {};
        Win16DosVolumeInfo(letter, info);
        Store(block + 2, info, sizeof info); // the info level word stays
        return ok(ax);
    }
    // ------------------------------------------------------ the settings
    case 0x2e: // Set the verify flag from AL.
        machine.dos_verify = al & 1;
        return ok(ax);
    case 0x54: // The verify flag in AL.
        return ok((ax & 0xff00) | machine.dos_verify);
    case 0x33:
        if (al == 0x02) // Get and set the extended break flag in DL.
        {
            const unsigned previous = machine.dos_break;
            machine.dos_break = dl & 1;
            byte(Reg::Edx, previous);
            return ok(ax);
        }
        return ok(ax); // another subfunction (33FFh measured): nothing changes
    case 0x34: // The InDOS flag: ES:BX, a byte of DOS's data segment.
    {
        const unsigned selector = Win16RealModeSelector(DosData);
        if (!selector)
            return false;
        const unsigned char zero = 0;
        Store(Win16RealModeImage() + DosData * 16 + InDosOffset, &zero, 1);
        Register(Reg::Es, selector);
        low(Reg::Ebx, InDosOffset);
        return ok(ax);
    }
    case 0x37: // The switch character: 00h answers '/' in DL, 01h is taken
               // and 02h, the availability of /DEV, answers FFh in DL; AX
               // stays (measured).
        if (al == 0)
            byte(Reg::Edx, '/');
        if (al == 2)
            byte(Reg::Edx, 0xff);
        return ok(ax);
    case 0x38: // The country information into DS:DX (00h, the current
               // country), BX the country; DX = FFFFh sets the country in AL
               // (or BX for AL = FFh).
    {
        if (!Win16DosCountry())
            return fail(2);
        if ((Register(Reg::Edx) & 0xffff) == 0xffff)
        {
            const unsigned wanted = al == 0xff ? Register(Reg::Ebx) & 0xffff : al;
            return wanted == DosCountryNumber() || wanted == 0 ? ok(DosCountryNumber()) : fail(2); // AX the country
        }
        const unsigned country = DosCountryNumber();
        if (al != 0 && (al == 0xff ? Register(Reg::Ebx) & 0xffff : al) != country)
            return fail(2);
        const unsigned buffer = Win16Linear(Register(Reg::Ds), Register(Reg::Edx) & 0xffff);
        if (buffer)
            Store(buffer, machine.country_info + 4, 0x18); // 24 bytes (measured)
        low(Reg::Ebx, country);
        return ok(country);
    }
    case 0x58: // The allocation strategy (00h, 01h) and the link of the upper
               // memory blocks (02h, 03h); there are none to link.
        if (al == 0x00)
            return ok(machine.dos_strategy);
        if (al == 0x01)
        {
            const unsigned strategy = Register(Reg::Ebx) & 0xffff;
            if ((strategy & 0x3f) > 2 || (strategy & ~0xc3u))
                return fail(1);
            machine.dos_strategy = strategy;
            return ok(ax);
        }
        if (al == 0x02)
            return ok(ax & 0xff00);
        // 03h fails also for BX 0 (measured): there are no upper blocks.
        return fail(1);
    case 0x5d: // 0Ah, set the extended error from the list at DS:DX: Windows
               // 98 does not translate the pointer for a program in protected
               // mode, and DOS takes the list from the real mode address the
               // selector makes (measured: nothing the list said arrived).
               // The port leaves the error as it is.
        if (al == 0x0a)
            return ok(ax);
        return fail(1);
    case 0x5e: // 00h, the machine's name of the network: none is set (CH 0).
        if (al == 0x00)
        {
            const unsigned buffer = Win16Linear(Register(Reg::Ds), Register(Reg::Edx) & 0xffff);
            if (buffer)
            {
                char name[16];
                memset(name, ' ', 15);
                name[15] = 0;
                Store(buffer, name, 16);
            }
            low(Reg::Ecx, 0);
            return ok(0);
        }
        return fail(1);
    case 0x5f: // Network redirection without a redirector: the mode 00h, the
               // drives enabled again (07h) or not (08h).
        if (al == 0x00 || al == 0x01)
            return fail(1);
        if (al == 0x07 || al == 0x08)
        {
            const char letter = char('A' + dl);
            return dl < 26 && files.store.Drive(letter) ? ok(ax) : fail(15);
        }
        return fail(1);
    case 0x63: // 00h, the table of lead bytes of double-byte characters: empty
               // for code page 437, DS:SI on its two zero bytes.
        if (al == 0x00)
        {
            const unsigned selector = Win16RealModeSelector(DosData);
            if (!selector)
                return false;
            const unsigned char none[2] = {0, 0};
            Store(Win16RealModeImage() + DosData * 16 + DbcsOffset, none, 2);
            Register(Reg::Ds, selector);
            low(Reg::Esi, DbcsOffset);
            return ok(ax & 0xff00);
        }
        // 01h and 02h, the interim console flag: AX stays, DL 0 (measured).
        if (al == 0x02)
            byte(Reg::Edx, 0);
        return ok(ax);
    case 0x65:
        return Win16DosCountryMore(result);
    case 0x66: // The global code page: 437 in BX and DX. Setting it (02h)
               // fails with 1 for any page without NLSFUNC (measured with
               // 437 and 850).
        if (al == 0x01)
        {
            low(Reg::Ebx, DosCountryPage());
            low(Reg::Edx, DosCountryPage());
            return ok(ax);
        }
        return fail(1);
    case 0x67: // Set the handle count: refused for a Windows task with 8,
               // not enough memory (measured with 40); KERNEL's
               // SetHandleCount is the Windows way.
        return fail(8);
    case 0x6c: // Extended open or create, DS:SI the name (Win16DosOpen).
        return Win16DosOpen(Win16Linear(Register(Reg::Ds), Register(Reg::Esi) & 0xffff), Register(Reg::Ebx) & 0xffff,
                            Register(Reg::Ecx) & 0xffff, Register(Reg::Edx) & 0xffff, result);
    case 0x45: // Duplicate the handle in BX.
    case 0x46: // Make CX a duplicate of BX.
    {
        const unsigned word = Register(Reg::Ebx) & 0xffff;
        unsigned source = Win16FileNative(word), copy = 0;
        if (!source && !Win16StandardHandle(word))
            return fail(6);
        if (function == 0x46)
        {
            const unsigned target = Register(Reg::Ecx) & 0xffff;
            // A task's table has 20 handles (46h to 20 fails, measured).
            if (target < 5 || target >= 20)
                return fail(6);
            if (target == word)
                return ok(ax);
            if (const unsigned open = Win16FileNative(target))
            {
                files.Close(open);
                Win16FileRelease(target);
            }
            if (source ? files.Duplicate(source, files, 0, true, false, copy) : files.OpenNull(3, copy))
                return fail(4);
            machine.files[target - 5] = copy;
            return ok(ax);
        }
        if (source ? files.Duplicate(source, files, 0, true, false, copy) : files.OpenNull(3, copy))
            return fail(4);
        const unsigned handle = Win16FileWord(copy);
        if (handle == 0xffff)
        {
            files.Close(copy);
            return fail(4);
        }
        return ok(handle);
    }
    case 0x48: // Allocate BX paragraphs: KERNEL gives a Windows program a
               // fixed block of the global heap, above the first megabyte
               // (measured: 10h paragraphs gave a selector of limit FFh); AX
               // its selector, 8 and the largest in BX when it cannot.
    {
        const unsigned paragraphs = Register(Reg::Ebx) & 0xffff;
        const unsigned handle = paragraphs && paragraphs < 0xf000 ? Win16GlobalAlloc(0, paragraphs * 16, 0) : 0;
        auto *block = handle ? Win16GlobalBlock(handle) : nullptr;
        if (!block)
        {
            low(Reg::Ebx, 0xefff);
            return fail(8);
        }
        return ok(block->selector);
    }
    case 0x49: // Free the block of ES.
    {
        const unsigned selector = Register(Reg::Es) & 0xffff;
        if (!Win16GlobalBlock(selector) || !Win16GlobalFree(selector))
            return fail(9);
        return ok(ax);
    }
    case 0x4a: // Resize the block of ES to BX paragraphs.
    {
        const unsigned selector = Register(Reg::Es) & 0xffff;
        const unsigned paragraphs = Register(Reg::Ebx) & 0xffff;
        if (!Win16GlobalBlock(selector))
            return fail(9);
        if (!paragraphs || paragraphs >= 0xf000 || !Win16GlobalReAlloc(selector, paragraphs * 16, 0))
        {
            low(Reg::Ebx, 0xefff);
            return fail(8);
        }
        return ok(ax);
    }
    case 0x4b: // EXEC. 00h starts the program at DS:DX with the block at
               // ES:BX as LoadModule does; the task runs on its own, so the
               // answer has nothing to wait for. 01h and 03h, loading
               // without starting, are not offered to a Windows program.
    {
        const unsigned name = Win16Linear(Register(Reg::Ds), Register(Reg::Edx) & 0xffff);
        const unsigned block = Win16Linear(Register(Reg::Es), Register(Reg::Ebx) & 0xffff);
        if (al != 0x00)
        {
            // A program that is not there answers as for 00h (3 for a
            // folder that is not there, measured); loading one is refused.
            const unsigned a[] = {name};
            if (!name || Api("GetFileAttributesA", a) == 0xffffffffu)
                return fail(last_error == 3 ? 3u : 2u);
            return fail(1);
        }
        const unsigned answer = Win16LoadModule(name, block);
        if (state == Failed)
            return false;
        if (answer < 32)
            return fail(answer ? answer : 8);
        return ok(answer);
    }
    case 0x4d: // The return code of the last child: none.
        return ok(0);
    case 0x50: // Set the current PSP to BX.
        machine.prefix = Register(Reg::Ebx) & 0xffff;
        return ok(ax);
    case 0x57: // The other times of a handle: 04h the last access (DX, CX 0),
               // 05h sets it, 06h the creation (CX, DX, SI hundredths), 07h
               // sets it. 02h and 03h, the extended attributes of OS/2, are
               // refused.
    {
        const unsigned handle = Win16FileNative(Register(Reg::Ebx) & 0xffff);
        if (al < 4 || al > 7)
            return fail(1);
        if (!handle)
            return fail(6);
        Files::TimeStamp stamp;
        const unsigned index = al <= 5 ? 1 : 0;
        if (al == 4 || al == 6)
        {
            if (const unsigned error = files.GetTime(handle, index, stamp))
                return fail(error);
            low(Reg::Ecx, al == 4 ? 0 : stamp.time);
            low(Reg::Edx, stamp.date);
            if (al == 6)
                low(Reg::Esi, stamp.hundredths);
            return ok(ax);
        }
        stamp.date = Register(Reg::Edx) & 0xffff;
        stamp.time = al == 5 ? 0 : Register(Reg::Ecx) & 0xffff;
        stamp.hundredths = al == 5 ? 0 : Register(Reg::Esi) & 0xffff;
        if (const unsigned error = files.SetTime(handle, index, stamp))
            return fail(error);
        return ok(ax);
    }
    case 0x60: // Truename: the canonical name of DS:SI into ES:DI.
    {
        const unsigned name = Win16Linear(Register(Reg::Ds), Register(Reg::Esi) & 0xffff);
        const unsigned target = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
        char full[260];
        const unsigned error = Win16DosTruename(name, full);
        if (error)
            return fail(error);
        if (target)
            PutString(target, full, 128);
        return ok(ax);
    }
    case 0x2b: // Set the date: CX the year, DH the month, DL the day; AL 0, or
               // FFh for a date DOS does not take.
    {
        const unsigned year = Register(Reg::Ecx) & 0xffff, month = (Register(Reg::Edx) >> 8) & 0xff;
        static const unsigned char days[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        if (year < 1980 || year > 2099 || month < 1 || month > 12 || dl < 1 || dl > days[month - 1] ||
            (month == 2 && dl == 29 && !leap))
            return ok((ax & 0xff00) | 0xff);
        return Win16DosSetClock(true, result);
    }
    case 0x2d: // Set the time: CH, CL, DH, DL; AL 0 or FFh.
    {
        const unsigned cx = Register(Reg::Ecx) & 0xffff;
        if ((cx >> 8) > 23 || (cx & 0xff) > 59 || ((Register(Reg::Edx) >> 8) & 0xff) > 59 || dl > 99)
            return ok((ax & 0xff00) | 0xff);
        return Win16DosSetClock(false, result);
    }
    case 0x44: // The device control group beyond Win16DosCall's subfunctions.
    {
        const unsigned word = Register(Reg::Ebx) & 0xffff;
        const unsigned native = Win16FileNative(word);
        const bool standard = Win16StandardHandle(word);
        switch (al)
        {
        case 0x01: // Set the device information of a handle: a device takes
                   // it, a file refuses it with 1 (measured with DX 0, 100h
                   // and 20h).
            if (!native && !standard)
                return fail(6);
            if (native)
                return fail(1);
            return ok(ax);
        case 0x06: // Input status: FFh ready (a file before its end), 0 not.
        case 0x07: // Output status: FFh ready.
        {
            if (!native && !standard)
                return fail(6);
            unsigned ready = 0xff;
            if (al == 0x06 && native)
            {
                unsigned size = 0, position = 0;
                files.Size(native, size);
                files.Seek(native, 0, 1, position);
                ready = position < size ? 0xff : 0;
            }
            else if (al == 0x06 && standard)
                ready = 0;
            return ok((ax & 0xff00) | ready);
        }
        case 0x0a: // Whether the handle is remote: DX the device word, 0 for a local file.
            if (!native && !standard)
                return fail(6);
            low(Reg::Edx, native ? Win16FileInfo(word) & 0x3f : 0x80d3u);
            return ok(0); // AX 0, DX the drive of a local file (measured)
        case 0x0b: // The retries of sharing: taken.
            return ok(ax);
        case 0x0c: // The generic control of a character device: a file is none.
            return fail(native || standard ? 1 : 6);
        case 0x0f: // Set the drive a letter maps to: one letter per drive, AL 0.
        {
            const char letter = (Register(Reg::Ebx) & 0xff) ? char('A' + (Register(Reg::Ebx) & 0xff) - 1)
                                                            : files.current[0];
            if (!files.store.Drive(letter))
                return fail(15);
            return ok(0);
        }
        default:
            return fail(1);
        }
    }
    case 0x72: // Answered as a long name function DOS does not know: carry,
               // AX as it was (measured).
        Register(Reg::Eflags, flags | 1u);
        result = ax;
        return true;
    case 0x70: // Windows 95's international functions: 7000h answers 3Ah in
               // AX (measured with CX 0); the others are not offered.
        if (al == 0x00)
            return ok(0x003a);
        return fail(1);
    case 0x73:
        return Win16DosFat32(result);
    default:
        break;
    }
    // DOS 7's functions end at 73h; above that DOS without network software
    // leaves AL 0.
    if (function > 0x73)
        return ok(ax); // 74h, 7Fh, 80h, EAh, FFh measured: AX stays
    return false;
}

// The clock of 2Bh and 2Dh: SetLocalTime with the new date or time and the
// rest as it is.
bool Application::Win16DosSetClock(bool date, unsigned &result)
{
    const unsigned ax = Register(Reg::Eax) & 0xffff;
    const unsigned scratch = Win16Scratch();
    if (!scratch)
        return false;
    const unsigned a[] = {scratch};
    Api("GetLocalTime", a);
    const unsigned cx = Register(Reg::Ecx) & 0xffff, dx = Register(Reg::Edx) & 0xffff;
    if (date)
    {
        Win16Word(scratch, cx);
        Win16Word(scratch + 2, dx >> 8);
        Win16Word(scratch + 6, dx & 0xff);
    }
    else
    {
        Win16Word(scratch + 8, cx >> 8);
        Win16Word(scratch + 10, cx & 0xff);
        Win16Word(scratch + 12, dx >> 8);
        Win16Word(scratch + 14, (dx & 0xff) * 10);
    }
    Api("SetLocalTime", a);
    Register(Reg::Eflags, Register(Reg::Eflags) & ~1u);
    result = ax & 0xff00;
    return true;
}

// The label, the serial number and the name of the file system of a drive
// as 6900h and 440Dh 0866h give them: the serial (4 bytes), the label (11,
// blank filled) and the name (8, blank filled).
void Application::Win16DosVolumeInfo(char letter, unsigned char *out)
{
    const unsigned serial = files.store.DriveSerial(letter);
    memcpy(out, &serial, 4);
    memset(out + 4, ' ', 19);
    const char *label = files.store.DriveLabel(letter);
    for (unsigned i = 0; label && label[i] && i < 11; ++i)
        out[4 + i] = (unsigned char)Upper(label[i]);
    const char *system = files.store.DriveType(letter) == 5 ? "CDFS" : "FAT32";
    memcpy(out + 15, system, strlen(system));
}

// 60h's canonical name, as DOS makes it without looking at the disk: the
// drive, the current directory of the drive for a relative name (in its
// short form), "." and ".." taken out, and every component in capitals cut
// to eight and three letters at its first dot, "*" filled up with "?" (so
// "Long Name File.text" is "LONG NAM.TEX"). A device is "C:/CON"; a drive
// that is not there and an empty name answer 3 (measured).
unsigned Application::Win16DosTruename(unsigned name, char (&full)[260])
{
    if (!name)
        return 3;
    const char *given = ReadString(name);
    if (!given || !*given)
        return 3;
    char device[16] = {};
    unsigned n = 0;
    for (const char *p = given; *p && n < 15; ++p)
        device[n++] = Upper(*p);
    if (Files::IsDeviceName(device))
    {
        snprintf(full, sizeof full, "%c:/%s", Upper(files.current[0]), device);
        return 0;
    }
    char letter = Upper(files.current[0]);
    const char *rest = given;
    if (given[0] && given[1] == ':')
    {
        letter = Upper(given[0]);
        rest = given + 2;
    }
    if (letter < 'A' || letter > 'Z' || !files.store.Drive(letter))
        return 3;
    char path[520] = {};
    if (*rest == '\\' || *rest == '/')
        snprintf(path, sizeof path, "%c:%s", letter, rest);
    else
    {
        char directory[260];
        files.Directory(letter, directory);
        // The current directory in the short form DOS keeps it in.
        if (const unsigned scratch = Win16Scratch())
        {
            PutString(scratch, directory, 260);
            const unsigned a[] = {scratch, scratch + 264, 260};
            if (Api("GetShortPathNameA", a))
                snprintf(directory, sizeof directory, "%s", ReadString(scratch + 264));
        }
        snprintf(path, sizeof path, "%s\\%s", directory, rest);
    }
    // The components after the drive.
    char parts[64][13];
    unsigned count = 0;
    for (const char *p = path + 2; *p;)
    {
        while (*p == '\\' || *p == '/') ++p;
        if (!*p) break;
        char component[260];
        unsigned k = 0;
        while (*p && *p != '\\' && *p != '/')
        {
            if (k + 1 < sizeof component) component[k++] = *p;
            ++p;
        }
        component[k] = 0;
        if (!strcmp(component, "."))
            continue;
        if (!strcmp(component, ".."))
        {
            if (count) --count;
            continue;
        }
        if (count == 64)
            return 3;
        char *out = parts[count++];
        unsigned o = 0, i = 0;
        bool star = false;
        for (; component[i] && component[i] != '.'; ++i)
        {
            if (component[i] == '*') star = true;
            if (o < 8 && !star) out[o++] = Upper(component[i]);
        }
        if (star) while (o < 8) out[o++] = '?';
        if (component[i] == '.')
        {
            const unsigned dot = o;
            out[o++] = '.';
            star = false;
            for (++i; component[i] && component[i] != '.'; ++i)
            {
                if (component[i] == '*') star = true;
                if (o < dot + 4 && !star) out[o++] = Upper(component[i]);
            }
            if (star) while (o < dot + 4) out[o++] = '?';
            if (o == dot + 1) --o; // "NAME." is "NAME"
        }
        out[o] = 0;
    }
    unsigned length = (unsigned)snprintf(full, sizeof full, "%c:", letter);
    if (!count)
        snprintf(full + length, sizeof full - length, "\\");
    for (unsigned i = 0; i < count && length < sizeof full - 14; ++i)
        length += (unsigned)snprintf(full + length, sizeof full - length, "\\%s", parts[i]);
    return 0;
}

// INT 21h 29h: the name at DS:SI into the FCB at ES:DI, AL the flags (1 skip
// leading separators, 2 keep the drive, 4 keep the name, 8 keep the
// extension when the text has none). AL 0, 1 for wildcards, FFh for a drive
// that is not there; SI behind what was parsed.
bool Application::Win16DosParse(unsigned &result)
{
    const unsigned ax = Register(Reg::Eax) & 0xffff, how = ax & 0xff;
    const unsigned ds = Register(Reg::Ds) & 0xffff, si = Register(Reg::Esi) & 0xffff;
    const unsigned text = Win16Linear(ds, si), block = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
    if (!text || !block)
        return false;
    unsigned char s[160] = {};
    Read(text, s, sizeof s - 1);
    unsigned char fcb[12];
    Read(block, fcb, sizeof fcb);
    unsigned at = 0, answer = 0;
    auto blank = [](unsigned char c) { return c == ' ' || c == '\t'; };
    if (how & 1)
    {
        while (blank(s[at])) ++at;
        if (s[at] && strchr(":.;,=+", s[at])) ++at;
        while (blank(s[at])) ++at;
    }
    else
        while (blank(s[at])) ++at;
    if (s[at] && s[at + 1] == ':' && Letter(char(s[at])))
    {
        const char letter = Upper(char(s[at]));
        fcb[0] = (unsigned char)(letter - 'A' + 1);
        if (!files.store.Drive(letter))
            answer = 0xff;
        at += 2;
    }
    else if (!(how & 2))
        fcb[0] = 0;
    auto field = [&](unsigned offset, unsigned size, bool keep) {
        unsigned n = 0;
        bool star = false, any = false;
        unsigned char out[8];
        memset(out, ' ', sizeof out);
        while (s[at] && !Terminator(s[at]) && s[at] != '.')
        {
            any = true;
            if (s[at] == '*')
                star = true;
            if (n < size)
            {
                if (star)
                    out[n++] = '?';
                else
                    out[n++] = (unsigned char)Upper(char(s[at]));
            }
            ++at;
        }
        if (star)
            while (n < size) out[n++] = '?';
        if (!any && keep)
            return;
        memcpy(fcb + offset, out, size);
        for (unsigned i = 0; i < size; ++i)
            if (out[i] == '?' && answer != 0xff)
                answer = 1;
    };
    field(1, 8, (how & 4) != 0);
    if (s[at] == '.')
    {
        ++at;
        field(9, 3, false);
    }
    else if (!(how & 8))
        memset(fcb + 9, ' ', 3);
    for (unsigned i = 1; i < 12; ++i)
        if (fcb[i] == '?' && answer != 0xff)
            answer = 1;
    Store(block, fcb, sizeof fcb);
    Register(Reg::Esi, (Register(Reg::Esi) & 0xffff0000u) | ((si + at) & 0xffff));
    result = (ax & 0xff00) | answer;
    return true;
}

// The FCB functions beyond the searches (11h, 12h, Win16DosFileControlFind):
// Windows 98 does not translate the block's pointer for a program in
// protected mode, and DOS reads a block of real mode that is not the
// program's (measured: create 16h answered FFh, the sequential write 15h
// 01h, and a close, 10h, of the block hung the machine). The answers are
// those of a block that names nothing: FFh for open, close, create, delete,
// rename and the size, 01h (no data, disk full) for the reads and writes;
// 24h, which answers nothing, changes nothing.
bool Application::Win16DosFcb(unsigned function, unsigned &result)
{
    auto &machine = *win16.state;
    const unsigned ax = Register(Reg::Eax) & 0xffff;
    Register(Reg::Eflags, Register(Reg::Eflags) & ~1u);
    switch (function)
    {
    case 0x14: case 0x15: case 0x21: case 0x22: case 0x27: case 0x28:
        result = (ax & 0xff00) | 0x01;
        return true;
    case 0x24:
        result = ax;
        return true;
    default:
        result = (ax & 0xff00) | 0xff;
        machine.RememberDosError(2);
        return true;
    }
}

// 6Ch and 716Ch: open or create the file at `name`. BX the access and
// sharing mode, CX the attributes, DX the action (low nibble when the file
// is there: 0 fail, 1 open, 2 replace; high nibble when not: 0 fail, 1
// create). The handle in AX, CX 1 opened, 2 created, 3 replaced.
bool Application::Win16DosOpen(unsigned name, unsigned mode, unsigned attributes, unsigned action, unsigned &result)
{
    auto &machine = *win16.state;
    const unsigned flags = Register(Reg::Eflags);
    auto fail = [&](unsigned error) {
        Register(Reg::Eflags, flags | 1u);
        Register(Reg::Ecx, Register(Reg::Ecx) & 0xffff0000u); // CX 0 (measured)
        result = error;
        machine.RememberDosError(error);
        return true;
    };
    if (!name)
        return fail(3);
    const unsigned exists_action = action & 15, missing_action = (action >> 4) & 15;
    if (exists_action > 2 || missing_action > 1 || (action & 0xff00) || (!exists_action && !missing_action))
        return fail(1);
    if ((mode & 7) == 3 || (mode & 7) > 4)
        return fail(0x0c); // ERROR_INVALID_ACCESS (mode 7 measured)
    const unsigned probe[] = {name};
    const unsigned attributes_now = Api("GetFileAttributesA", probe);
    const bool exists = attributes_now != 0xffffffffu;
    if (exists && (attributes_now & 0x10))
        return fail(5);
    if (exists && !exists_action)
        return fail(0x50);
    if (!exists && !missing_action)
        return fail(last_error == 3 ? 3u : 2u);
    const bool create = !exists || exists_action == 2;
    last_error = 0;
    const unsigned access = (mode & 7) == 4 ? 0 : mode & 0x73;
    const unsigned a[] = {name, attributes & 0x27}, b[] = {name, access};
    const unsigned handle = create ? Api("_lcreat", a) : Api("_lopen", b);
    if (handle == 0xffffffffu)
        return fail(last_error ? last_error & 0xffff : 5u);
    const unsigned word = Win16FileWord(handle);
    if (word == 0xffff)
    {
        const unsigned close[] = {handle};
        Api("_lclose", close);
        return fail(4);
    }
    Win16FileOpened(word, name);
    Register(Reg::Ecx, (Register(Reg::Ecx) & 0xffff0000u) | (!exists ? 2u : create ? 3u : 1u));
    Register(Reg::Eflags, flags & ~1u);
    result = word;
    return true;
}

// The largest block 48h could give, in bytes.
unsigned Application::Win16DosLargest()
{
    auto &machine = *win16.state;
    unsigned largest = 0;
    for (unsigned base = 0x10000; base < 0xa0000;)
    {
        unsigned end = 0xa0000, next = 0xa0000;
        if (base < SystemVm::KernelEnd && SystemVm::KernelFirst < end)
        {
            if (base >= SystemVm::KernelFirst)
            {
                base = SystemVm::KernelEnd;
                continue;
            }
            end = SystemVm::KernelFirst;
        }
        for (const auto &dos : machine.dos_blocks)
            if (dos.size)
            {
                if (dos.base <= base && base < dos.base + dos.size)
                {
                    end = base;
                    next = (dos.base + dos.size + 15) & ~15u;
                }
                else if (dos.base > base && dos.base < end)
                    end = dos.base;
            }
        if (end > base && end - base > largest)
            largest = end - base;
        base = end > base ? end : next;
        if (end != base && next == 0xa0000 && end == 0xa0000)
            break;
    }
    return largest & ~15u;
}

// 4Ah and DPMI 0102h: the DOS block of `selector` to `size` bytes in place;
// false with the largest size it could have.
bool Application::Win16DosResize(unsigned selector, unsigned size, unsigned &largest)
{
    auto &machine = *win16.state;
    auto *block = Win16GlobalBlock(selector);
    if (!block || !block->dos)
        return false;
    Win16Machine::DosBlock *own = nullptr;
    for (auto &dos : machine.dos_blocks)
        if (dos.size && dos.base == block->memory)
            own = &dos;
    if (!own)
        return false;
    unsigned end = 0xa0000;
    if (own->base < SystemVm::KernelFirst && SystemVm::KernelFirst < end)
        end = SystemVm::KernelFirst;
    for (const auto &dos : machine.dos_blocks)
        if (dos.size && dos.base > own->base && dos.base < end)
            end = dos.base;
    largest = end - own->base;
    size = (size + 15) & ~15u;
    if (!size || size > largest)
        return false;
    const unsigned first = own->base & ~0xfffu, last = (own->base + size + 0xfff) & ~0xfffu;
    for (unsigned page = first; page < last; page += 0x1000)
        if (!virtual_memory.Access(page, 1, true))
        {
            if (!Map(page, 0x1000, 3))
                return false;
            if (!EnsureSystemVmMemory() || !Check(cpu->Unmap(page, 0x1000)) ||
                !Check(cpu->MapHost(page, 0x1000, Prot::All, system_vm_memory + page)))
                return false;
        }
    own->size = size;
    block->size = size;
    if (auto *entry = selectors.Find(selector << 16))
    {
        entry->limit = size - 1;
        Win16Descriptor(selector);
    }
    return true;
}

// 65h beyond 01h and 06h (Win16DosCall): the tables of the country as far
// pointers (02h upper case, 04h upper case of names, 05h the characters a
// name ends with, 07h the lead bytes), the capitals of a character (20h), a
// counted string (21h) and a zero-ended one (22h), the yes or no answer of
// a character (23h), and A0h to A2h the same for names.
bool Application::Win16DosCountryMore(unsigned &result)
{
    auto &machine = *win16.state;
    const unsigned ax = Register(Reg::Eax) & 0xffff, al = ax & 0xff;
    const unsigned flags = Register(Reg::Eflags);
    auto ok = [&](unsigned value) {
        Register(Reg::Eflags, flags & ~1u);
        result = value;
        return true;
    };
    auto fail = [&](unsigned error) {
        Register(Reg::Eflags, flags | 1u);
        result = error;
        machine.RememberDosError(error);
        return true;
    };
    if (!Win16DosCountry())
        return fail(2);
    const unsigned image = Win16RealModeImage();
    auto upper = [&](unsigned char c) -> unsigned char {
        if (c >= 'a' && c <= 'z')
            return (unsigned char)(c - 32);
        if (c >= 0x80)
            return (unsigned char)Win16Word(image + DosUpperAddress + 2 + (c - 0x80));
        return c;
    };
    if (al == 0x02 || al == 0x04 || al == 0x05 || al == 0x07)
    {
        const unsigned buffer = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
        if (!buffer || (Register(Reg::Ecx) & 0xffff) < 5)
            return fail(1);
        unsigned address = DosUpperAddress;
        if (al == 0x05)
        {
            // The terminators: the size, a byte 1, the lowest and highest
            // character of a name, a byte 0, the excluded range 00h-20h, a
            // byte 2 and the 14 characters that end a name.
            static const unsigned char table[] = {0x16, 0x00, 0x01, 0x00, 0xff, 0x00, 0x00, 0x20, 0x02, 0x0e,
                                                  '.', '"', '/', '\\', '[', ']', ':', '|', '<', '>', '+', '=', ';', ','};
            address = DosData * 16 + TerminatorOffset;
            Store(image + address, table, sizeof table);
        }
        if (al == 0x07)
        {
            const unsigned char none[4] = {0, 0, 0, 0};
            address = DosData * 16 + DbcsOffset;
            Store(image + address, none, sizeof none);
        }
        const unsigned char answer[5] = {(unsigned char)al, (unsigned char)(address & 15), 0,
                                         (unsigned char)(address >> 4), (unsigned char)(address >> 12)};
        Store(buffer, answer, sizeof answer);
        Register(Reg::Ecx, (Register(Reg::Ecx) & 0xffff0000u) | 5u);
        return ok(DosCountryPage()); // AX the code page (measured)
    }
    // AL is the last character the capitals were made of (measured: 6520h
    // of 'a' 6541h, 6521h of "ab\x84z" 655Ah, 6522h 6500h); the functions of
    // names, A0h to A2h, are not offered in protected mode (1, measured).
    if (al == 0x20)
    {
        const unsigned c = upper(Register(Reg::Edx) & 0xff);
        Register(Reg::Edx, (Register(Reg::Edx) & 0xffffff00u) | c);
        return ok((ax & 0xff00) | c);
    }
    if (al == 0x21 || al == 0x22)
    {
        const unsigned text = Win16Linear(Register(Reg::Ds), Register(Reg::Edx) & 0xffff);
        if (!text)
            return fail(1);
        const bool counted = al == 0x21;
        const unsigned count = counted ? Register(Reg::Ecx) & 0xffff : 0xffff;
        unsigned char c = 0;
        for (unsigned i = 0; i < count; ++i)
        {
            Read(text + i, &c, 1);
            if (!counted && !c)
                break;
            c = upper(c);
            Store(text + i, &c, 1);
        }
        return ok((ax & 0xff00) | c);
    }
    if (al == 0x23)
    {
        const unsigned c = upper(Register(Reg::Edx) & 0xff);
        return ok(c == 'Y' ? 1 : c == 'N' ? 0 : 2);
    }
    return fail(1);
}

// 73h, DOS 7.10's functions of FAT32 beyond 03h (Win16DosCall): 00h the lock
// state of a drive, 02h its extended drive parameter block, 04h the block to
// format with and 05h absolute sectors. The drives here are folders of the
// host without sectors: 02h answers the figures of 32h in the larger block,
// 04h and 05h are refused as the drive refuses them.
bool Application::Win16DosFat32(unsigned &result)
{
    auto &machine = *win16.state;
    const unsigned ax = Register(Reg::Eax) & 0xffff, al = ax & 0xff;
    const unsigned flags = Register(Reg::Eflags);
    auto fail = [&](unsigned error) {
        Register(Reg::Eflags, flags | 1u);
        result = error;
        machine.RememberDosError(error);
        return true;
    };
    const unsigned dl = Register(Reg::Edx) & 0xff;
    const char letter = dl ? char('A' + dl - 1) : files.current[0];
    if (al == 0x02)
    {
        const unsigned buffer = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
        if (!buffer || !files.store.Drive(letter))
            return fail(15);
        if ((Register(Reg::Ecx) & 0xffff) < 0x3f)
            return fail(0x18);
        // The extended drive parameter block: its size (3Dh), then the
        // drive and the unit (both the drive's number, as C: answered 2
        // and 2), the figures of the drive, and those of FAT32.
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        const char root[4] = {letter, ':', '\\', 0};
        Store(scratch, root, sizeof root);
        const unsigned g[] = {scratch, scratch + 8, scratch + 12, scratch + 16, scratch + 20};
        unsigned per_cluster = 8, bytes = 512, free_clusters = 0, clusters = 0;
        if (Api("GetDiskFreeSpaceA", g))
        {
            per_cluster = Read32(scratch + 8) ? Read32(scratch + 8) : 8;
            bytes = Read32(scratch + 12) ? Read32(scratch + 12) : 512;
            free_clusters = Read32(scratch + 16);
            clusters = Read32(scratch + 20);
        }
        unsigned shift = 0;
        while ((1u << shift) < per_cluster) ++shift;
        unsigned char block[0x3d] = {};
        auto put = [&](unsigned at, unsigned value, unsigned size) {
            for (unsigned i = 0; i < size; ++i) block[2 + at + i] = (unsigned char)(value >> (8 * i));
        };
        const unsigned fat = (clusters + 2) * 4 / bytes + 1;
        put(0x00, unsigned(letter - 'A'), 1);
        put(0x01, unsigned(letter - 'A'), 1);
        put(0x02, bytes, 2);
        put(0x04, per_cluster - 1, 1);
        put(0x05, shift, 1);
        put(0x06, 32, 2);
        put(0x08, 2, 1);
        put(0x0d, 0, 2);
        put(0x17, 0xf8, 1);
        put(0x18, 0xff, 1);
        put(0x19, 0xffffffffu, 4);
        put(0x1d, 0, 2);
        put(0x1f, 0xffff, 2);
        put(0x21, free_clusters >> 16, 2);
        put(0x23, 0, 2);
        put(0x25, 1, 2);
        put(0x27, 6, 2);
        put(0x29, 32 + 2 * fat, 4);
        put(0x2d, clusters + 1, 4);
        put(0x31, fat, 4);
        put(0x35, 2, 4);
        put(0x39, 0xffffffffu, 4);
        block[0] = 0x3d;
        Store(buffer, block, sizeof block);
        Register(Reg::Eflags, flags & ~1u);
        result = ax;
        return true;
    }
    if (al == 0x00)
    {
        // The lock state of the drive: no lock, AX and CX 0600h (measured
        // for C:).
        if (!files.store.Drive(letter))
            return fail(15);
        Register(Reg::Ecx, (Register(Reg::Ecx) & 0xffff0000u) | 0x0600u);
        Register(Reg::Eflags, flags & ~1u);
        result = 0x0600;
        return true;
    }
    if (al == 0x05)
        return fail(0x0207); // no sectors here; a drive that is not there answers the same (measured)
    if (al == 0x01 || al == 0x04)
        return files.store.Drive(letter) ? fail(1) : fail(15);
    return fail(0x7300);
}

// INT 1Ah: the BIOS clock beyond the tick count of subfunction 0 (in
// src/ne_loader.cpp): 01h sets the count (kept as a difference to the time
// of day), 02h to 05h read and set the time and date of the real time clock
// in BCD, 06h and 07h set and cancel its alarm. Anything else answers as a
// BIOS without the function: carry, AH 86h.
bool Application::Win16BiosClock()
{
    auto &machine = *win16.state;
    const unsigned ah = (Register(Reg::Eax) >> 8) & 0xff;
    const unsigned flags = Register(Reg::Eflags);
    const unsigned scratch = Win16Scratch();
    if (!scratch)
        return false;
    const unsigned a[] = {scratch};
    Api("GetLocalTime", a);
    const unsigned year = Win16Word(scratch), month = Win16Word(scratch + 2), day = Win16Word(scratch + 6),
                   hour = Win16Word(scratch + 8), minute = Win16Word(scratch + 10), second = Win16Word(scratch + 12);
    auto low = [&](int reg, unsigned value) { Register(reg, (Register(reg) & 0xffff0000u) | (value & 0xffff)); };
    auto clear = [&]() { Register(Reg::Eflags, flags & ~1u); };
    switch (ah)
    {
    case 0x00:
    {
        // The tick count of the day in CX:DX, the ticks since midnight of the
        // local time, and AL nonzero once when midnight has passed since the
        // last read; a 16-bit program seeds its random numbers with it and
        // times its animations by it. One tick of the timer chip is
        // 65536/1193182 of a second, 18.2 ticks a second and 1573040 a day.
        // The count 01h set goes on from there.
        const unsigned long long ms = ((hour * 60ull + minute) * 60ull + second) * 1000ull + Win16Word(scratch + 14);
        const unsigned ticks = unsigned(ms * 1193182ull / 65536000ull + machine.bios_tick_offset) % 1573040u;
        const bool midnight = machine.bios_day && machine.bios_day != day + 1;
        machine.bios_day = day + 1;
        low(Reg::Ecx, ticks >> 16);
        low(Reg::Edx, ticks & 0xffff);
        Register(Reg::Eax, midnight ? 1u : 0u);
        return true;
    }
    case 0x01: // set the tick count to CX:DX
    {
        const unsigned long long ms = ((hour * 60ull + minute) * 60ull + second) * 1000ull + Win16Word(scratch + 14);
        const unsigned now = unsigned(ms * 1193182ull / 65536000ull);
        const unsigned wanted = (Register(Reg::Ecx) & 0xffff) << 16 | (Register(Reg::Edx) & 0xffff);
        machine.bios_tick_offset = wanted - now;
        clear();
        return true;
    }
    case 0x02: // the time: CH hours, CL minutes, DH seconds in BCD, DL 0
        low(Reg::Ecx, Bcd(hour) << 8 | Bcd(minute));
        low(Reg::Edx, Bcd(second) << 8);
        clear();
        return true;
    case 0x04: // the date: CH century, CL year, DH month, DL day in BCD
        low(Reg::Ecx, Bcd(year / 100) << 8 | Bcd(year % 100));
        low(Reg::Edx, Bcd(month) << 8 | Bcd(day));
        clear();
        return true;
    case 0x03: // set the time, 05h the date: the clock of the run stays; AX
    case 0x05: // the clock's status register B, 02h (24 hours) (measured)
        low(Reg::Eax, machine.bios_alarm ? 0x22 : 0x02);
        clear();
        return true;
    case 0x06: // set the alarm, AX 0; carry when one is set already
        low(Reg::Eax, 0);
        if (machine.bios_alarm)
        {
            Register(Reg::Eflags, flags | 1u);
            return true;
        }
        machine.bios_alarm = 1 + (FromBcd((Register(Reg::Ecx) >> 8) & 0xff) * 60 + FromBcd(Register(Reg::Ecx) & 0xff));
        clear();
        return true;
    case 0x07: // cancel the alarm: AX the status register before, 22h with
               // the alarm's interrupt, else 02h
        low(Reg::Eax, machine.bios_alarm ? 0x22 : 0x02);
        machine.bios_alarm = 0;
        clear();
        return true;
    case 0xb1: // The PCI BIOS: B101h, present, 2.10, configuration mechanism
               // 1, bus 0 the last, EDX "PCI " (measured under QEMU). No
               // device of this machine is on its bus: a search answers 86h,
               // the configuration space 87h, anything else 81h.
    {
        const unsigned al = Register(Reg::Eax) & 0xff;
        if (al == 0x01)
        {
            low(Reg::Eax, 0x0001);
            low(Reg::Ebx, 0x0210);
            low(Reg::Ecx, 0x0000);
            Register(Reg::Edx, 0x20494350u);
            clear();
            return true;
        }
        const unsigned error = al == 0x02 || al == 0x03 ? 0x86 : al >= 0x08 && al <= 0x0d ? 0x87 : 0x81;
        low(Reg::Eax, error << 8 | al);
        Register(Reg::Eflags, flags | 1u);
        return true;
    }
    default: // a function this BIOS does not have: carry, AX as it was
        Register(Reg::Eflags, flags | 1u);
        return true;
    }
}

// The vectors of protected mode a program set (INT 21h 25h, DPMI 0205h). An
// INT n of the program goes to its handler as through the interrupt
// descriptor table: the flags, CS and IP on its stack, the interrupt flag
// and the trap flag cleared. False when no handler of the program is set.
bool Application::Win16ReflectInterrupt(unsigned number)
{
    auto &machine = *win16.state;
    unsigned target = machine.pm_vectors[number & 0xff];
    // EXEC starts a program with WinExec, which waits for it as only a gate
    // can: INT 21h 4Bh goes to the port's handler of INT 21h, a gate, when
    // the program did not set one of its own.
    if (!target && number == 0x21 && (Register(Reg::Eax) & 0xff00) == 0x4b00)
        target = Win16VectorOf(0x21);
    if (!target || machine.vector_bypass)
        return false;
    const unsigned ss = Register(Reg::Ss) & 0xffff, sp = (Register(Reg::Esp) - 6) & 0xffff;
    const unsigned stack = Win16Linear(ss, sp);
    if (!stack)
        return false;
    const unsigned flags = Register(Reg::Eflags);
    Win16Word(stack, Register(Reg::Eip) & 0xffff);
    Win16Word(stack + 2, Register(Reg::Cs) & 0xffff);
    Win16Word(stack + 4, flags & 0xffff);
    Register(Reg::Esp, (Register(Reg::Esp) & 0xffff0000u) | sp);
    Register(Reg::Eflags, flags & ~0x300u);
    Register(Reg::Cs, target >> 16);
    Register(Reg::Eip, target & 0xffff);
    return true;
}
// The vector of protected mode an INT 21h 35h or DPMI 0204h answers: the
// program's own, or the port's handler for the number, a gate that does
// what INT n does without a handler of the program and returns with the
// flags it set (Win16InterruptGate). A program that chains to the vector
// it found reaches it.
unsigned Application::Win16VectorOf(unsigned number)
{
    auto &machine = *win16.state;
    if (machine.pm_vectors[number & 0xff])
        return machine.pm_vectors[number & 0xff];
    const unsigned gate = Win16Gate("NEO98INT", nullptr, 0x100 + (number & 0xff));
    return gate ? Win16GatePointer(gate) : 0;
}
bool Application::Win16SetVector(unsigned number, unsigned pointer)
{
    auto &machine = *win16.state;
    const unsigned gate = Win16Gate("NEO98INT", nullptr, 0x100 + (number & 0xff));
    machine.pm_vectors[number & 0xff] = gate && pointer == Win16GatePointer(gate) ? 0u : pointer;
    return true;
}
// The port's handler of interrupt `number` reached by a far jump or call
// from the program's handler, with the frame of the interrupt (IP, CS,
// flags) on the stack: the interrupt as Win16Interrupt carries it out, the
// registers as it leaves them, and back past the flags word.
bool Application::Win16InterruptGate(unsigned number, unsigned &result, unsigned &words)
{
    auto &machine = *win16.state;
    words = 1;
    ++machine.vector_bypass;
    Win16Interrupt(*cpu, number, this);
    --machine.vector_bypass;
    result = (Register(Reg::Eax) & 0xffff) | (Register(Reg::Edx) & 0xffff) << 16;
    return state != Failed && state != Exited;
}

// DPMI functions beyond those of src/ne_loader.cpp, as Windows 98's host
// answers a 16-bit Windows program. False when the function is not one of
// them; the answer of an error is carry and the error code in AX.
bool Application::Win16DpmiMore(unsigned function)
{
    auto &machine = *win16.state;
    const unsigned flags = Register(Reg::Eflags);
    // Windows 98's host is one of DPMI 0.9, which has no error codes: a call
    // that fails sets the carry and leaves AX as it was (measured for
    // 0001h, 0101h, 0203h, 0502h, 0602h, 0801h, 0A00h, 0B01h and functions
    // it does not have). The DOS memory functions answer DOS's errors.
    auto answer = [&](unsigned error) {
        if (error && error < 0x100)
            Register(Reg::Eax, (Register(Reg::Eax) & 0xffff0000u) | error);
        Register(Reg::Eflags, error ? flags | 1u : flags & ~1u);
        return true;
    };
    auto low = [&](int reg, unsigned value) { Register(reg, (Register(reg) & 0xffff0000u) | (value & 0xffff)); };
    const unsigned bx = Register(Reg::Ebx) & 0xffff, cx = Register(Reg::Ecx) & 0xffff, dx = Register(Reg::Edx) & 0xffff;
    const unsigned si = Register(Reg::Esi) & 0xffff, di = Register(Reg::Edi) & 0xffff;
    const unsigned image = Win16RealModeImage();
    switch (function)
    {
    case 0x0000: // CX descriptors in a row, data of base and limit 0
    {
        if (!cx)
            return answer(0x8021);
        const unsigned first = selectors.CreateRun(cx);
        if (!first)
            return answer(0x8011);
        for (unsigned i = 0; i < cx; ++i)
        {
            if (auto *entry = selectors.Find((first + i * 8) << 16))
                entry->limit = 0;
            Win16Descriptor(first + i * 8);
        }
        low(Reg::Eax, first);
        return answer(0);
    }
    case 0x0002: // a selector of the real mode segment BX, one per segment
    {
        for (const auto &known : machine.dpmi_segments)
            if (known.selector && known.segment == bx)
            {
                low(Reg::Eax, known.selector);
                return answer(0);
            }
        if (!image)
            return answer(0x8011);
        const unsigned physical = bx * 16;
        if (physical >= 0xa0000 && physical < 0xc0000 && !EnsureVga())
            return answer(0x8011);
        const unsigned base = physical >= 0xa0000 && physical < 0xc0000 ? physical : image + physical;
        const unsigned selector = Win16Segment(base, 0xffff, false, false);
        if (!selector)
            return answer(0x8011);
        for (auto &known : machine.dpmi_segments)
            if (!known.selector)
            {
                known = {bx, selector};
                break;
            }
        low(Reg::Eax, selector);
        return answer(0);
    }
    case 0x0003: // the increment between the selectors of a run
        low(Reg::Eax, 8);
        return answer(0);
    case 0x0004: // lock and unlock a selector's memory: nothing pages here
    case 0x0005:
        return answer(0);
    case 0x0100: // DOS memory: a Windows program gets its conventional memory
    case 0x0101: // from GlobalDOSAlloc; the host refuses it 0100h with 8 and
    case 0x0102: // the largest block 0 in BX, 0101h, and 0102h with 7
                 // (measured).
        if (function == 0x0100)
        {
            low(Reg::Ebx, 0);
            return answer(8);
        }
        // 0102h answered 7 for 20h paragraphs and left AX for FFF0h.
        return answer(function == 0x0102 && bx < 0x1000 ? 7 : 0x100);
    case 0x0200: // the real mode vector BL: CX:DX
    case 0x0201: // set it
    {
        if (!image)
            return answer(0x8001);
        const unsigned at = image + (bx & 0xff) * 4;
        if (function == 0x0200)
        {
            const unsigned vector = Read32(at);
            low(Reg::Ecx, vector >> 16);
            low(Reg::Edx, vector & 0xffff);
            return answer(0);
        }
        Write32(at, cx << 16 | dx);
        return answer(0);
    }
    case 0x0202: // the handler of processor exception BL: CX:DX, KERNEL's
    {
        const unsigned number = bx & 0xff;
        if (number >= 0x20)
            return answer(0x8021);
        const unsigned handler = Win16VectorOf(number);
        low(Reg::Ecx, handler >> 16);
        low(Reg::Edx, handler & 0xffff);
        return answer(0);
    }
    case 0x0203: // setting one is refused: the faults of a Windows program
                 // are KERNEL's (TOOLHELP's InterruptRegister is the way)
        return answer(0x8021);
    case 0x0204: // the vector of protected mode BL: CX:DX
    {
        const unsigned vector = Win16VectorOf(bx & 0xff);
        low(Reg::Ecx, vector >> 16);
        low(Reg::Edx, vector & 0xffff);
        return answer(0);
    }
    case 0x0205: // set it (a null selector is taken too, measured)
        Win16SetVector(bx & 0xff, cx << 16 | dx);
        return answer(0);
    case 0x0400: // the version: 0.90, a 32-bit host without virtual 8086
                 // reflection of its own, the processor, the controllers' bases
        low(Reg::Eax, 0x005a);
        low(Reg::Ebx, 0x000d);
        low(Reg::Ecx, 0x0104); // measured as Windows 98 SE answers it
        low(Reg::Edx, 0x0870);
        return answer(0);
    case 0x0501: // BX:CX bytes of linear memory: BX:CX the address, SI:DI the handle
    case 0x0503: // resize the block SI:DI to BX:CX
    {
        const unsigned size = bx << 16 | cx;
        if (!size)
            return answer(0x8021);
        Win16Machine::LinearBlock *slot = nullptr;
        if (function == 0x0503)
        {
            for (auto &block : machine.linear_blocks)
                if (block.address && block.address == (si << 16 | di))
                    slot = &block;
            if (!slot)
                return answer(0x8023);
        }
        else
            for (auto &block : machine.linear_blocks)
                if (!block.address)
                {
                    slot = &block;
                    break;
                }
        if (!slot)
            return answer(0x8012);
        const unsigned a[] = {0, (size + 0xfff) & ~0xfffu, 0x3000, 4};
        const unsigned address = Api("VirtualAlloc", a);
        if (!address)
            return answer(0x8012);
        if (function == 0x0503)
        {
            const unsigned keep = slot->size < size ? slot->size : size;
            unsigned char chunk[4096];
            for (unsigned at = 0; at < keep; at += sizeof chunk)
            {
                const unsigned n = keep - at < sizeof chunk ? keep - at : unsigned(sizeof chunk);
                Read(slot->address + at, chunk, n);
                Store(address + at, chunk, n);
            }
            const unsigned b[] = {slot->address, 0, 0x8000};
            Api("VirtualFree", b);
        }
        *slot = {address, size};
        low(Reg::Ebx, address >> 16);
        low(Reg::Ecx, address & 0xffff);
        low(Reg::Esi, address >> 16);
        low(Reg::Edi, address & 0xffff);
        return answer(0);
    }
    case 0x0502: // free the block SI:DI
        for (auto &block : machine.linear_blocks)
            if (block.address && block.address == (si << 16 | di))
            {
                const unsigned b[] = {block.address, 0, 0x8000};
                Api("VirtualFree", b);
                block = {};
                return answer(0);
            }
        return answer(0x8023);
    case 0x0600: // lock and unlock linear regions: nothing pages here
    case 0x0601:
        return answer(0);
    case 0x0602: // real mode regions pageable and not: refused (measured)
    case 0x0603:
        return answer(0x8025);
    case 0x0700: // pages as candidates for paging: taken (measured)
        return answer(0);
    case 0x0604: // the page size: 4 KB
        low(Reg::Ebx, 0);
        low(Reg::Ecx, 0x1000);
        return answer(0);
    case 0x0702: // a page as a candidate for paging, discarded pages: of a
    case 0x0703: // block of the program, else refused
    {
        const unsigned address = bx << 16 | cx;
        for (const auto &block : machine.linear_blocks)
            if (block.address && address >= block.address && address - block.address < block.size)
                return answer(0);
        return answer(0x8025);
    }
    case 0x0800: // a linear address of the physical BX:CX, SI:DI bytes: the
                 // first megabyte and the 64 KB above it are the machine's
                 // own (the video memory the adapter's); there is nothing
                 // physical beyond
    {
        const unsigned physical = bx << 16 | cx, size = si << 16 | di;
        if (!size)
            return answer(0x8021);
        if (physical >= 0xa0000 && physical + size <= 0xc0000 && EnsureVga())
        {
            low(Reg::Ebx, physical >> 16);
            low(Reg::Ecx, physical & 0xffff);
            return answer(0);
        }
        if (physical + size < physical)
            return answer(0x8021);
        if (physical + size > 0x110000)
        {
            // Beyond the machine's memory: nothing is there, a block that
            // reads zeros (at most 16 MB) stands in for the device's.
            if (size > 0x1000000)
                return answer(0x8021);
            const unsigned a[] = {0, (size + 0xfff) & ~0xfffu, 0x3000, 4};
            const unsigned address = Api("VirtualAlloc", a);
            if (!address)
                return answer(0x8021);
            low(Reg::Ebx, address >> 16);
            low(Reg::Ecx, address & 0xffff);
            return answer(0);
        }
        if (!image)
            return answer(0x8021);
        low(Reg::Ebx, (image + physical) >> 16);
        low(Reg::Ecx, (image + physical) & 0xffff);
        return answer(0);
    }
    case 0x0801: // freeing a mapping is refused (DPMI 1.0's, measured)
        return answer(0x8025);
    case 0x0305: // the state save: 24h bytes; the addresses of the routines,
    case 0x0306: // and of the raw switch, are the port's gates, which stop
                 // the program when called (no real mode runs here)
    {
        const unsigned gate = Win16Gate("NEO98INT", nullptr, 0x1ff);
        const unsigned pointer = gate ? Win16GatePointer(gate) : 0;
        if (function == 0x0305)
            low(Reg::Eax, 0x0024);
        low(Reg::Ebx, pointer >> 16);
        low(Reg::Ecx, pointer & 0xffff);
        low(Reg::Esi, pointer >> 16);
        low(Reg::Edi, pointer & 0xffff);
        return answer(0);
    }
    case 0x000d: // a descriptor of the program's choosing: refused here (see
                 // docs/KNOWN-GAPS.md)
        return answer(0x8011);
    case 0x0e00: // the coprocessor: 34h and the program's bits of 0E01h
        low(Reg::Eax, 0x34 | (machine.fpu_bits ^ 1));
        return answer(0);
    case 0x0e01:
        machine.fpu_bits = (bx & 3) ^ 1;
        return answer(0);
    case 0x0900: // the virtual interrupt flag: off, on, asked; AL the old state
    case 0x0901:
    case 0x0902:
    {
        const unsigned state_now = machine.virtual_interrupts_off ? 0 : 1;
        if (function != 0x0902)
            machine.virtual_interrupts_off = function == 0x0900;
        Register(Reg::Eax, (Register(Reg::Eax) & 0xffffff00u) | state_now);
        Register(Reg::Eflags, flags & ~1u);
        return true;
    }
    case 0x0b00: // a debug watchpoint: BX its handle; none ever fires here
    {
        for (unsigned i = 0; i < 4; ++i)
            if (!(machine.watchpoints & (1u << i)))
            {
                machine.watchpoints |= 1u << i;
                low(Reg::Ebx, i);
                return answer(0);
            }
        return answer(0x8016);
    }
    case 0x0b01: // clear it
    case 0x0b02: // its state: AX 0, not reached
    case 0x0b03: // reset it
        if (bx >= 4 || !(machine.watchpoints & (1u << bx)))
            return answer(0x8023);
        if (function == 0x0b01)
            machine.watchpoints &= ~(1u << bx);
        if (function == 0x0b02)
            low(Reg::Eax, 0);
        return answer(0);
    default: // a function of DPMI 1.0 or none: carry, AX as it was (measured
             // for 000Eh, 000Fh, 0210h, 0401h, 0504h, 0A00h, 0C00h, 0D00h, FFFFh)
        if (function == 0x0300 || function == 0x0301 || function == 0x0302)
            return false;
        return answer(0x8001);
    }
}

// INT 21h 71xxh, the long file names of Windows 98, AL the function. A
// function that worked answers AX as Windows 98 SE does (measured): AH the
// short function's number and AL 0 (7139h 3900h, 7160h 6000h), 0 for 3Bh
// and 47h, 43xxh with AL the subfunction for 7143h, a handle for 4Eh. One
// DOS without the extension refuses answers carry and AX 7100h.
bool Application::Win16DosLongName(unsigned ax, unsigned &result, unsigned flags)
{
    auto &machine = *win16.state;
    const unsigned sub = ax & 0xff;
    auto refuse = [&]() {
        Register(Reg::Eflags, flags | 1u);
        result = 0x7100;
        return true;
    };
    auto ok = [&](unsigned value) {
        Register(Reg::Eflags, flags & ~1u);
        result = value;
        return true;
    };
    auto fail = [&](unsigned error) {
        Register(Reg::Eflags, flags | 1u);
        result = error;
        machine.RememberDosError(error);
        return true;
    };
    auto low = [&](int reg, unsigned value) { Register(reg, (Register(reg) & 0xffff0000u) | (value & 0xffff)); };
    const unsigned source = Win16Linear(Register(Reg::Ds), Register(Reg::Edx) & 0xffff);
    const unsigned bx = Register(Reg::Ebx) & 0xffff;
    switch (sub)
    {
    case 0x0d: // Reset the drive: every write is through already.
        return ok(0x0d00);
    case 0x39: // Create a directory.
    case 0x3a: // Remove a directory.
    {
        const unsigned error = Win16DosDirectory(sub == 0x39, source);
        return error ? fail(error) : ok(sub << 8);
    }
    case 0x3b: // Set the current directory.
    {
        const unsigned a[] = {source};
        return source && Api("SetCurrentDirectoryA", a) ? ok(0) : fail(3);
    }
    case 0x41: // Delete a file; SI 1 allows wildcards with CX the attributes.
    {
        if (!source)
            return fail(2);
        const unsigned a[] = {source};
        if (!(Register(Reg::Esi) & 1))
            return Api("DeleteFileA", a) ? ok(0x4100) : fail(2);
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        const unsigned data = scratch + 512;
        const unsigned f[] = {source, data};
        const unsigned find = Api("FindFirstFileA", f);
        if (find == 0xffffffffu)
            return fail(2);
        char folder[260];
        snprintf(folder, sizeof folder, "%s", ReadString(source));
        if (char *slash = strrchr(folder, '\\'))
            slash[1] = 0;
        else
            folder[0] = 0;
        bool any = false;
        for (bool more = true; more;)
        {
            if (!(Read32(data) & 0x10))
            {
                char name[520];
                snprintf(name, sizeof name, "%s%s", folder, ReadString(data + 0x2c));
                const unsigned d[] = {String(name)};
                if (d[0] && Api("DeleteFileA", d))
                    any = true;
                Free(d[0]);
            }
            const unsigned n[] = {find, data};
            more = Api("FindNextFileA", n) != 0;
        }
        const unsigned c[] = {find};
        Api("FindClose", c);
        return any ? ok(0x4100) : fail(2);
    }
    case 0x43: // Attributes and times: BL 0 get, 1 set the attributes; 2 the
               // size on the disk; 3, 5, 7 set, 4, 6, 8 get the last write,
               // the last access and the creation (CX the time, DI the date,
               // SI the hundredths of the creation).
    {
        const unsigned which = bx & 0xff;
        if (!source)
            return fail(2);
        const unsigned a[] = {source};
        const unsigned attributes = Api("GetFileAttributesA", a);
        if (attributes == 0xffffffffu)
            return fail(last_error == 3 ? 3u : 2u);
        if (which == 0)
        {
            low(Reg::Ecx, attributes);
            return ok(attributes & 0xffff);
        }
        if (which == 1)
        {
            const unsigned b[] = {source, Register(Reg::Ecx) & 0xffff};
            return Api("SetFileAttributesA", b) ? ok(0x4301) : fail(5);
        }
        if (which < 2 || which > 8)
            return fail(1);
        if (which == 2)
        {
            // The size rounded up to whole clusters (a file of five bytes on
            // C: answered 1000h).
            const unsigned scratch = Win16Scratch();
            if (!scratch)
                return false;
            char root[4] = {files.current[0], ':', '\\', 0};
            const char *name = ReadString(source);
            if (name && name[0] && name[1] == ':')
                root[0] = name[0];
            unsigned size = 0, cluster = 4096;
            const unsigned f[] = {source, scratch + 64};
            const unsigned find = Api("FindFirstFileA", f);
            if (find != 0xffffffffu)
            {
                size = Read32(scratch + 64 + 0x20);
                const unsigned c[] = {find};
                Api("FindClose", c);
            }
            Store(scratch, root, sizeof root);
            const unsigned g[] = {scratch, scratch + 8, scratch + 12, scratch + 16, scratch + 20};
            if (Api("GetDiskFreeSpaceA", g) && Read32(scratch + 8) * Read32(scratch + 12))
                cluster = Read32(scratch + 8) * Read32(scratch + 12);
            const unsigned physical = (size + cluster - 1) / cluster * cluster;
            low(Reg::Edx, physical >> 16);
            return ok(physical & 0xffff);
        }
        unsigned handle = 0, status = 0;
        const unsigned index = which <= 4 ? 2 : which <= 6 ? 1 : 0;
        const bool set = which & 1;
        if (files.Open(ReadString(source), set ? 3 : 1, 3, 3, 0x80, handle, status) &&
            files.Open(ReadString(source), 0, 3, 3, 0x80, handle, status))
            return fail(5);
        Files::TimeStamp stamp;
        unsigned error = 0;
        if (set)
        {
            stamp.time = index == 1 ? 0 : Register(Reg::Ecx) & 0xffff;
            stamp.date = Register(Reg::Edi) & 0xffff;
            stamp.hundredths = index == 0 ? Register(Reg::Esi) & 0xffff : 0;
            error = files.SetTime(handle, index, stamp);
        }
        else if (!(error = files.GetTime(handle, index, stamp)))
        {
            low(Reg::Ecx, index == 1 ? 0 : stamp.time);
            low(Reg::Edi, stamp.date);
            if (index == 0)
                low(Reg::Esi, stamp.hundredths);
        }
        files.Close(handle);
        return error ? fail(error) : ok(0x4300 | which);
    }
    case 0x47: // The current directory into DS:SI, without the drive letter.
    {
        const unsigned at = Win16Linear(Register(Reg::Ds), Register(Reg::Esi) & 0xffff);
        const unsigned drive = Register(Reg::Edx) & 0xff;
        if (drive && !files.store.Drive((char)('A' + drive - 1)))
            return fail(15);
        char directory[260] = {};
        files.Directory(drive ? (char)('A' + drive - 1) : files.current[0], directory);
        const char *tail = directory;
        if (tail[0] && tail[1] == ':')
            tail += 2;
        if (*tail == '\\')
            ++tail;
        if (at)
            PutString(at, tail, 260);
        return ok(0);
    }
    case 0x4e: // Find first: DS:DX the pattern, CL the attributes allowed, CH
               // those required, SI the form of the times (0 FILETIME, 1 DOS),
               // ES:DI the WIN32_FIND_DATA. AX the handle of the search.
    case 0x4f: // Find next with the handle in BX.
    {
        const unsigned buffer = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
        if (!buffer)
            return fail(3);
        Win16Machine::LongFind *search = nullptr;
        if (sub == 0x4e)
        {
            for (auto &slot : machine.long_finds)
                if (!slot.handle)
                {
                    search = &slot;
                    break;
                }
            if (!search)
                return fail(4);
            if (!source)
                return fail(3);
            const unsigned f[] = {source, buffer};
            const unsigned find = Api("FindFirstFileA", f);
            if (find == 0xffffffffu)
                return fail(last_error == 3 ? 3u : 2u);
            search->find = find;
            search->allowed = Register(Reg::Ecx) & 0xff;
            search->required = (Register(Reg::Ecx) >> 8) & 0xff;
            search->handle = machine.next_long_find++;
            if (machine.next_long_find > 0xfff0)
                machine.next_long_find = 0x0262;
        }
        else
        {
            for (auto &slot : machine.long_finds)
                if (slot.handle && slot.handle == bx)
                    search = &slot;
            if (!search)
                return fail(6);
            const unsigned n[] = {search->find, buffer};
            if (!Api("FindNextFileA", n))
                return fail(18);
        }
        // Entries the attributes leave out are skipped.
        for (;;)
        {
            const unsigned attributes = Read32(buffer) & 0x3f;
            const bool shown = !(attributes & 0x16 & ~search->allowed) && (attributes & search->required) == search->required;
            if (shown)
                break;
            const unsigned n[] = {search->find, buffer};
            if (!Api("FindNextFileA", n))
            {
                if (sub == 0x4e)
                {
                    const unsigned c[] = {search->find};
                    Api("FindClose", c);
                    *search = {};
                    return fail(2);
                }
                return fail(18);
            }
        }
        if (Register(Reg::Esi) & 1)
        {
            // The three times as DOS values: the time in the low word, the
            // date in the high one, of the local time.
            const unsigned scratch = Win16Scratch();
            for (unsigned i = 0; scratch && i < 3; ++i)
            {
                const unsigned at = buffer + 4 + i * 8;
                const unsigned a[] = {at, scratch};
                Api("FileTimeToLocalFileTime", a);
                const unsigned b[] = {scratch, scratch + 8, scratch + 10};
                unsigned dos = 0;
                if (Api("FileTimeToDosDateTime", b))
                    dos = Win16Word(scratch + 10) | Win16Word(scratch + 8) << 16;
                Write32(at, dos);
                Write32(at + 4, 0);
            }
        }
        low(Reg::Ecx, 0);
        return ok(sub == 0x4e ? search->handle : ax);
    }
    case 0xa1: // End a search.
        for (auto &slot : machine.long_finds)
            if (slot.handle && slot.handle == bx)
            {
                const unsigned c[] = {slot.find};
                Api("FindClose", c);
                slot = {};
                return ok(ax);
            }
        return fail(6);
    case 0x56: // Rename, the new name in ES:DI.
    {
        const unsigned target = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
        const unsigned a[] = {source, target};
        return source && target && Api("MoveFileA", a) ? ok(0x5600) : fail(2);
    }
    case 0x60: // The name at DS:SI into ES:DI: CL 0 the full name as it is
               // written, 1 the short form, 2 the long form; a name that is
               // not there answers 3 for the two forms.
    {
        const unsigned name = Win16Linear(Register(Reg::Ds), Register(Reg::Esi) & 0xffff);
        const unsigned target = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
        const unsigned form = Register(Reg::Ecx) & 0xff;
        if (!name || !target)
            return fail(2);
        if (form > 2)
            return fail(1);
        char full[260];
        if (files.FullPath(ReadString(name), full))
            return fail(3);
        if (form)
        {
            const unsigned text = String(full);
            const unsigned a[] = {text, target, 260};
            const unsigned length = text ? Api(form == 1 ? "GetShortPathNameA" : "GetLongPathNameA", a) : 0;
            Free(text);
            if (!length || length >= 260)
                return fail(3);
            return ok(0x6000);
        }
        PutString(target, full, 260);
        return ok(0x6000);
    }
    case 0x6c: // Extended open or create, DS:SI the name (Win16DosOpen).
        return Win16DosOpen(Win16Linear(Register(Reg::Ds), Register(Reg::Esi) & 0xffff), bx,
                            Register(Reg::Ecx) & 0xffff, Register(Reg::Edx) & 0xffff, result);
    case 0xa0: // The volume of the root at DS:DX: ES:DI the name of its file
               // system (CX bytes), BX the flags, CX the longest name, DX the
               // longest path; AX 0200h (measured).
    {
        const char *root = source ? ReadString(source) : nullptr;
        const char letter = root && root[0] && root[1] == ':' ? Upper(root[0]) : Upper(files.current[0]);
        if (!files.store.Drive(letter))
            return fail(15);
        const unsigned buffer = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
        const unsigned capacity = Register(Reg::Ecx) & 0xffff;
        const char *system = files.store.DriveType(letter) == 5 ? "CDFS" : "FAT32";
        if (buffer && capacity)
            PutString(buffer, system, capacity);
        low(Reg::Ebx, 0x4006);
        low(Reg::Ecx, 255);
        low(Reg::Edx, 260);
        return ok(0x0200);
    }
    case 0xa6: // The information of the handle in BX into DS:DX (the
               // BY_HANDLE_FILE_INFORMATION of Win32); a handle that is not
               // one answers 7100h.
    {
        const unsigned native = Win16FileNative(bx);
        if (!native || !source)
            return refuse();
        const unsigned a[] = {native, source};
        return Api("GetFileInformationByHandle", a) ? ok(ax) : refuse();
    }
    case 0xa7: // Times: BL 0 the FILETIME at DS:SI into the local DOS time
               // (CX, DX, BH the 10 ms past the two seconds), BL 1 the
               // other way into ES:DI.
    {
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        if ((bx & 0xff) == 0)
        {
            const unsigned at = Win16Linear(Register(Reg::Ds), Register(Reg::Esi) & 0xffff);
            if (!at)
                return fail(1);
            const unsigned a[] = {at, scratch};
            Api("FileTimeToLocalFileTime", a);
            const unsigned b[] = {scratch, scratch + 8, scratch + 10};
            if (!Api("FileTimeToDosDateTime", b))
                return fail(1);
            const unsigned long long local = Read32(scratch) | (unsigned long long)Read32(scratch + 4) << 32;
            low(Reg::Ecx, Win16Word(scratch + 10));
            low(Reg::Edx, Win16Word(scratch + 8));
            low(Reg::Ebx, unsigned(local % 20000000ull / 100000ull) << 8 | (bx & 0xff));
            return ok(ax);
        }
        if ((bx & 0xff) == 1)
        {
            const unsigned out = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
            if (!out)
                return fail(1);
            const unsigned a[] = {Register(Reg::Edx) & 0xffff, Register(Reg::Ecx) & 0xffff, scratch};
            if (!Api("DosDateTimeToFileTime", a))
                return fail(1);
            unsigned long long local = Read32(scratch) | (unsigned long long)Read32(scratch + 4) << 32;
            local += (unsigned long long)(bx >> 8) * 100000ull;
            Write32(scratch, unsigned(local));
            Write32(scratch + 4, unsigned(local >> 32));
            const unsigned b[] = {scratch, out};
            Api("LocalFileTimeToFileTime", b);
            return ok(ax);
        }
        return fail(1);
    }
    case 0xa8: // The short name of the long name at DS:SI into ES:DI: DH 0
               // the eleven bytes of a directory entry, 1 "NAME.EXT".
    {
        const unsigned name = Win16Linear(Register(Reg::Ds), Register(Reg::Esi) & 0xffff);
        const unsigned out = Win16Linear(Register(Reg::Es), Register(Reg::Edi) & 0xffff);
        if (!name || !out)
            return fail(1);
        const char *text = ReadString(name);
        const char *dot = strrchr(text, '.');
        char base[9] = {}, extension[4] = {};
        unsigned b = 0, e = 0;
        auto take = [](char c) -> char {
            if (c == ' ' || c == '.')
                return 0;
            if (strchr("+,;=[]", c))
                return '_';
            return Upper(c);
        };
        for (const char *p = text; *p && (!dot || p < dot) && b < 8; ++p)
            if (const char c = take(*p))
                base[b++] = c;
        for (const char *p = dot ? dot + 1 : ""; *p && e < 3; ++p)
            if (const char c = take(*p))
                extension[e++] = c;
        if ((Register(Reg::Edx) >> 8 & 0xff) == 0)
        {
            char entry[11];
            memset(entry, ' ', sizeof entry);
            memcpy(entry, base, b);
            memcpy(entry + 8, extension, e);
            Store(out, entry, sizeof entry);
        }
        else
        {
            // Without a terminating zero (measured: the byte behind stayed).
            char shortname[13];
            const int length = snprintf(shortname, sizeof shortname, e ? "%s.%s" : "%s", base, extension);
            Store(out, shortname, unsigned(length));
        }
        return ok(ax);
    }
    case 0xa9: // The server's create or open: not offered to a Windows
               // program (1, CX 0, measured).
        low(Reg::Ecx, 0);
        return fail(1);
    case 0xaa: // SUBST: no drive is substituted (15, measured for a query).
        return fail(15);
    default:
        break;
    }
    return refuse();
}
} // namespace X86
