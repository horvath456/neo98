// SPDX-License-Identifier: GPL-2.0-or-later
// Included by the patched libretro adapter: the DPMI host of an MS-DOS
// window. Windows 95 and 98 give every DOS box the DPMI 0.9 interface of
// their VMM (docs/DOS-WINDOW-MEMORY.md, measured with
// tools/dos_dpmi_fixture.asm): INT 2Fh AX=1687h answers AX=0, BX=1 (32-bit
// programs too), the processor in CL, DX=005Ah (0.90), SI=29h paragraphs of
// the host's data and the entry of the mode switch in ES:DI; INT 31h then
// serves the functions a DOS extender calls. This host does the same in the
// machine of DOSBox:
//
// - the client runs in ring 3 with selectors of the LDT (RPL 3), IOPL 3;
//   the host's code (callbacks of the core, selector 3Bh as in Windows),
//   its tables, a locked stack and the LDT lie in a block of extended
//   memory of their own; the interrupts of protected mode go through gates
//   of ring 3 to the host's entries, or straight to a handler the client
//   set (0205h), so no task state segment is needed;
// - every switch between the modes is made inside a callback, never by a
//   nested run of the machine: the host leaves a frame of what to undo
//   (DpmiFrame) and the code of the other mode returns to an entry of the
//   host, which undoes it. A state saved at any time holds all of it
//   (DBP_Neo98DpmiSerialize);
// - interrupts and exceptions of protected mode the client did not take go
//   to real mode (the vectors of the real-mode table), hardware interrupts
//   and 1Ch, 23h, 24h of real mode go to the client's handler when it set
//   one; INT 21h with pointers is translated for the functions of files,
//   directories and the DTA, as Windows' host does (it created a file named
//   in protected mode, and answered 35h and 62h with selectors), and for
//   the others Windows 98 translated (DpmiXlatInt21: IOCTL, country, EXEC,
//   the FCB search, the long file names), INT 10h for the palette and the
//   DAC, INT 33h for its buffers (tools/dos_dpmi_api_fixture.asm);
// - memory: DOS memory with selectors (0100h-0102h), blocks of extended
//   memory (0501h-0503h) up to the PIF's DPMI size, linear addresses equal
//   to physical ones (no paging), 0500h counted as Windows counts with
//   virtual memory (the pages its clients locked).
//
// Not served: debug watchpoints are accepted and never fire; 0E01h keeps
// the coprocessor bits without emulating; INT 20h, INT 21h AH=00h and a
// fault without a handler end the machine, as Windows ends the DOS box,
// without its dialog.
#include "include/mem.h"
#include "include/regs.h"
#include "include/cpu.h"
#include "include/callback.h"
#include "include/dos_inc.h"
#include "include/paging.h"

extern Bitu neo98_last_int_type; // NEO98: src/cpu/cpu.cpp, the type of the last CPU_Interrupt
extern Bit16u dos_memseg;        // src/dos/dos_tables.cpp
void DBP_Crash(const char *msg);  // dosbox_pure_libretro.cpp: the machine ends as crashed

namespace {

// The block of the host: code, tables, locked stack, LDT.
enum : Bit32u {
    DpmiStubs = 0x0000,      // 256 entries of 4 bytes: where the gates of the IDT lead
    DpmiDefaults = 0x0400,   // 256: the host's handlers of the interrupts, as 0204h names them
    DpmiExcDefaults = 0x0800, // 32: the host's handlers of the exceptions, as 0202h names them
    DpmiIret16 = 0x0880,     // CF
    DpmiIret32 = 0x0882,     // 66 CF
    DpmiRetf16 = 0x0884,     // CB
    DpmiRetf32 = 0x0886,     // 66 CB
    DpmiExcReturn = 0x0888,  // callback: an exception handler returns (RETF)
    DpmiCbReturn = 0x088c,   // callback: the procedure of a real-mode callback returns (IRET)
    DpmiIrqReturn = 0x0890,  // callback: a handler called from real mode returns (IRET)
    DpmiRawPm = 0x0894,      // callback: the raw switch to real mode (0306h)
    DpmiMouseReturn = 0x0898, // callback: the client's mouse event handler returns (RETF)
    DpmiCodeEnd = 0x089c,
    DpmiGdt = 0x1000,        // 16 descriptors
    DpmiIdt = 0x1100,        // 256 gates
    DpmiLocked = 0x2000,     // the locked stack, to 4000h
    DpmiLockedTop = 0x4000,
    DpmiLdt = 0x4000,        // 8192 descriptors
    DpmiBlockBytes = 0x14000,
};
enum : Bit16u {
    DpmiSelLdt = 0x28,       // GDT 5
    DpmiSelCode = 0x3b,      // GDT 7, ring 3: the host's code, 003Bh as in Windows
    DpmiSelBios = 0x40,      // GDT 8: the BIOS data at 400h, 0040h as in Windows
    DpmiSelData32 = 0x4b,    // GDT 9: the locked stack, 32-bit
    DpmiSelData16 = 0x53,    // GDT 10: the locked stack, 16-bit
    DpmiSelOld16 = 0x43,     // GDT 8 up to 0.2.39: the locked stack, 16-bit
    DpmiSelReserved = 0xaf,  // LDT 21: the host's own, as in Windows (the real-mode stack of callbacks)
    DpmiFirstClient = 16,    // the first LDT entry of a client: 0087h
    DpmiLdtEntries = 8192,
};
// The entries of real mode: four bytes each at the host's segment.
enum : Bit16u {
    RmSwitch = 0, RmReflect = 1, RmTranslate = 2, RmRaw = 3, RmSave = 4, RmIret = 5, RmInt21 = 6,
    RmXlat = 7, RmMouse = 43,
    RmCallbacks = 8, RmCallbackCount = 16, RmHooks = 24, RmStubCount = 48,
};
// The vectors of real mode a client's handler takes when it set one: the
// hardware interrupts, the timer tick, Ctrl+C and the critical error.
const Bit8u dpmi_hooked[] = {0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x70, 0x71, 0x72, 0x73,
                             0x74, 0x75, 0x76, 0x77, 0x1c, 0x23, 0x24};
const unsigned DpmiHookedCount = sizeof dpmi_hooked;

enum : Bit8u { FrReflect = 1, FrTranslate, FrInt21, FrRmIrq, FrRmCallback, FrException, FrXlat, FrRmMouse };

// One pointer of a translated call: where the client's data is, where its
// copy lies in the transfer buffer, and which way it is copied.
enum : Bit8u { XIn = 1, XOut = 2, XString = 4, XDollar = 8, XAnswer = 16 }; // XAnswer: the register is an answer too
enum : Bit8u { XDx, XSi, XDi, XBx, XBp };
struct DpmiXArg
{
    Bit32u off;
    Bit16u sel, xoff, size;
    Bit8u reg, flags;
};

// What the host undoes when the code of the other mode comes back.
struct DpmiFrame
{
    Bit8u kind, client, function, pad;
    // Protected mode as it was.
    Bit32u eip, esp, eflags;
    Bit16u cs, ss, ds, es, fs, gs;
    // The registers structure of 0300h-0302h, or the pointers of INT 21h.
    Bit16u data_sel, data2_sel;
    Bit32u data_off, data2_off, count;
    // Real mode as it was.
    Bit16u r_ip, r_cs, r_flags, r_sp, r_ss, r_ds, r_es, r_fs, r_gs;
    Bit32u r_eax, r_ebx, r_ecx, r_edx, r_esi, r_edi, r_ebp;
    Bit16u rm_sp, vector;    // the host's stack of real mode before
    Bit32u locked_esp;       // the locked stack before
    // INT 21h: the registers of the client's pointers, the DTA of DOS
    // before, how much of a read or write is done.
    Bit32u x_edx, x_esi, x_edi, done;
    Bit32u dta;
    // A translated call (FrXlat): its pointers, the registers as the client
    // gave them. 0300h-0302h keep the client's registers in x_eax-x_ebp too.
    DpmiXArg args[4];
    Bit8u nargs, pad5[3];
    Bit32u x_ebx, x_ebp, x_eax, x_ecx;
};

struct DpmiCallback
{
    Bit8u used, pad;
    Bit16u proc_sel, regs_sel, pad2;
    Bit32u proc_off, regs_off;
};

struct DpmiClient
{
    Bit8u used, bits32, vif, pad;
    Bit16u psp, host_data, env_seg, base_depth;
    Bit16u sel_cs, sel_ds, sel_ss, sel_psp, sel_env, sel_extra;
    Bit16u rm_sp;            // the free top of the host's stack of real mode (in host_data)
    Bit16u dta_sel;
    Bit32u dta_off;
    Bit16u vec_sel[256];     // 0: the host's
    Bit32u vec_off[256];
    Bit16u exc_sel[32];      // 0: the host's
    Bit32u exc_off[32];
    Bit32u rm_saved[DpmiHookedCount]; // the real-mode vectors before the client's handlers took them
    Bit8u rm_hooked[DpmiHookedCount];
    Bit8u pad3[1];
    DpmiCallback callbacks[RmCallbackCount];
    // INT 33h: the event handler of protected mode the driver calls through
    // the host's entry of real mode (000Ch, 0014h).
    Bit16u mouse_sel, mouse_mask;
    Bit32u mouse_off;
    // 0600h-0601h: the pages this client keeps locked; 0E01h: its
    // coprocessor bits (MP, EM).
    Bit32u locked_pages;
    Bit8u copro, pad4;
    Bit16u sel_flat;         // base 0, 4 GB: pointers of real mode given to a 32-bit client
};

struct DpmiState
{
    Bit8u ready, current, pad[2];   // current: index + 1 of the running client
    Bit32u host;                    // linear address of the block
    Bit32s host_handle;
    Bit16u rm_stubs, xfer;          // segments of real mode: the entries, the transfer buffer
    Bit16u cb_pm, cb_rm;            // the core's callbacks
    Bit32u limit_kb;                // the PIF's DPMI memory, 0 for Auto
    Bit16u depth, pad2;
    DpmiClient clients[4];
    DpmiFrame frames[32];
    // 0501h's blocks: as many as the PIF's 64 MB in pieces of 16 KB. A
    // heap grows in pieces of 64 KB (Watcom's runtime under DOS/4GW,
    // PMODE/W and DOS32/A; DJGPP's sbrk keeps 256 blocks); with 64 here
    // malloc failed after 4 MB with the memory still free.
    struct { Bit32u linear, bytes; Bit32s handle; Bit8u owner, pad[3]; } blocks[4096];
    struct { Bit16u sel, seg, count; Bit8u owner, pad; } dos_blocks[32];
    struct { Bit16u seg, sel; } segments[32]; // 0002h: one selector per segment
    Bit8u ldt_owner[DpmiLdtEntries];        // 0 free, 1-4 a client, 0xff the host
};
DpmiState dpmi;

const Bit32u DpmiFlagIopl = 0x3000;

DpmiClient &DpmiCurrent() { return dpmi.clients[(dpmi.current ? dpmi.current : 1) - 1]; }
bool DpmiWide() { return dpmi.current && DpmiCurrent().bits32; }
// Where the real-mode vector of hooked vector `h` went before the host took
// it: `target` while it is not the host's entry, else the vector the current
// client found there, and when that was the host's entry too (a client below
// it, its parent, hooked the vector first: DJGPP's start takes INT 9 for
// Ctrl+C in every program), the vector that client found, down to the one
// before them all. Without it a child's keyboard interrupt went from its
// handler to real mode and straight back to its handler, round and round
// (HOLLER.EXE starting HOLLERC.EXE, a key pressed while it ran).
RealPt DpmiRmBefore(unsigned h, RealPt target);

// ---------------------------------------------------------------- tables
PhysPt DpmiDescriptorAt(Bit16u sel)
{
    return dpmi.host + ((sel & 4) ? DpmiLdt : DpmiGdt) + (sel & 0xfff8);
}
void DpmiWriteDescriptor(Bit16u sel, Bit32u base, Bit32u limit, Bit8u access, Bit8u flags)
{
    if (limit > 0xfffff) { flags |= 0x80; limit >>= 12; }
    const PhysPt a = DpmiDescriptorAt(sel);
    mem_writew(a, (Bit16u)limit);
    mem_writew(a + 2, (Bit16u)base);
    mem_writeb(a + 4, (Bit8u)(base >> 16));
    mem_writeb(a + 5, access);
    mem_writeb(a + 6, (Bit8u)(((limit >> 16) & 0x0f) | (flags & 0xf0)));
    mem_writeb(a + 7, (Bit8u)(base >> 24));
}
Bit32u DpmiBase(Bit16u sel)
{
    const PhysPt a = DpmiDescriptorAt(sel);
    return mem_readw(a + 2) | (Bit32u)mem_readb(a + 4) << 16 | (Bit32u)mem_readb(a + 7) << 24;
}
void DpmiSetBase(Bit16u sel, Bit32u base)
{
    const PhysPt a = DpmiDescriptorAt(sel);
    mem_writew(a + 2, (Bit16u)base);
    mem_writeb(a + 4, (Bit8u)(base >> 16));
    mem_writeb(a + 7, (Bit8u)(base >> 24));
}
bool DpmiValid(Bit16u sel)
{
    const unsigned index = sel >> 3;
    return (sel & 4) && (sel & 3) == 3 && index < DpmiLdtEntries && dpmi.ldt_owner[index];
}
// Count consecutive free entries of the LDT, from 0087h on.
Bit16u DpmiAllocate(unsigned count, Bit8u owner)
{
    if (!count) return 0;
    for (unsigned first = DpmiFirstClient; first + count <= DpmiLdtEntries; ++first)
    {
        unsigned n = 0;
        while (n < count && !dpmi.ldt_owner[first + n]) ++n;
        if (n < count) { first += n; continue; }
        for (n = 0; n < count; ++n)
        {
            dpmi.ldt_owner[first + n] = owner;
            DpmiWriteDescriptor((Bit16u)((first + n) << 3 | 7), 0, 0, 0xf2, 0);
        }
        return (Bit16u)(first << 3 | 7);
    }
    return 0;
}
void DpmiFree(Bit16u sel)
{
    const unsigned index = sel >> 3;
    if (index < DpmiLdtEntries && index != (DpmiSelReserved >> 3))
    {
        dpmi.ldt_owner[index] = 0;
        mem_writed(DpmiDescriptorAt(sel), 0);
        mem_writed(DpmiDescriptorAt(sel) + 4, 0);
    }
}
// A gate of the IDT: the host's entry of the vector, or the client's handler.
void DpmiGate(unsigned vector, Bit16u sel, Bit32u off, bool wide)
{
    const PhysPt a = dpmi.host + DpmiIdt + vector * 8;
    mem_writew(a, (Bit16u)off);
    mem_writew(a + 2, sel);
    mem_writeb(a + 4, 0);
    mem_writeb(a + 5, wide ? 0xee : 0xe6); // present, DPL 3, 386 or 286 interrupt gate
    mem_writew(a + 6, (Bit16u)(off >> 16));
}
// Vectors 00h-0Fh always reach the host: an exception and an interrupt of
// the same number are told apart there.
void DpmiGates(const DpmiClient &c)
{
    for (unsigned v = 0; v < 256; ++v)
        if (c.vec_sel[v] && v >= 0x10) DpmiGate(v, c.vec_sel[v], c.vec_off[v], c.bits32 != 0);
        else DpmiGate(v, DpmiSelCode, DpmiStubs + v * 4, c.bits32 != 0);
}

void DpmiWriteCallback(PhysPt at, Bit16u cb)
{
    mem_writeb(at, 0xfe);
    mem_writeb(at + 1, 0x38);
    mem_writew(at + 2, cb);
}

// A state of 0.2.39 or before has the 16-bit locked stack at 0043h, where the
// BIOS data is now. Its programs may hold that selector, on the stack or in
// a variable, so it stays theirs until the last of them has ended.
bool DpmiOldTable() { return dpmi.ready && DpmiBase(DpmiSelOld16) == dpmi.host; }
void DpmiWriteStack16() { DpmiWriteDescriptor(DpmiSelData16, dpmi.host, DpmiBlockBytes - 1, 0xf2, 0); }
// Programs read the BIOS data through 0040h without asking for it: DOS/4GW
// answers INT 21h AH=2Ch from the timer ticks there (SETUP.EXE of Warcraft
// II waits for its seconds to change).
void DpmiWriteBios() { DpmiWriteDescriptor(DpmiSelBios, 0x400, 0x2ff, 0xf2, 0); }
// The selector of the locked stack for a client of this width.
Bit16u DpmiLockedStack(bool wide)
{
    if (wide) return DpmiSelData32;
    if (DpmiOldTable()) DpmiWriteStack16();
    return DpmiSelData16;
}
bool DpmiOnLocked(Bit16u sel)
{
    return sel == DpmiSelData16 || sel == DpmiSelData32 || (sel == DpmiSelOld16 && DpmiOldTable());
}

bool DpmiInit()
{
    if (dpmi.ready)
    {
        bool used = false;
        for (const DpmiClient &c : dpmi.clients) used |= c.used != 0;
        if (!used && DpmiOldTable()) { DpmiWriteStack16(); DpmiWriteBios(); }
        return true;
    }
    const Bitu pages = DpmiBlockBytes / 4096;
    MemHandle handle = MEM_AllocatePages(pages, true);
    if (handle <= 0) return false;
    if ((Bitu)dos_memseg + RmStubCount / 4 + 0x100 + 2 >= DOS_PRIVATE_SEGMENT_END) { MEM_ReleasePages(handle); return false; }
    dpmi.host_handle = (Bit32s)handle;
    dpmi.host = (Bit32u)handle * 4096;
    for (Bit32u i = 0; i < DpmiBlockBytes; i += 4) mem_writed(dpmi.host + i, 0);
    // The host's code: the interrupt entries, its handlers and the returns.
    for (unsigned v = 0; v < 256; ++v) DpmiWriteCallback(dpmi.host + DpmiStubs + v * 4, dpmi.cb_pm);
    for (unsigned v = 0; v < 256; ++v) DpmiWriteCallback(dpmi.host + DpmiDefaults + v * 4, dpmi.cb_pm);
    for (unsigned v = 0; v < 32; ++v) DpmiWriteCallback(dpmi.host + DpmiExcDefaults + v * 4, dpmi.cb_pm);
    mem_writeb(dpmi.host + DpmiIret16, 0xcf);
    mem_writew(dpmi.host + DpmiIret32, 0xcf66);
    mem_writeb(dpmi.host + DpmiRetf16, 0xcb);
    mem_writew(dpmi.host + DpmiRetf32, 0xcb66);
    for (Bit32u at = DpmiExcReturn; at < DpmiCodeEnd; at += 4) DpmiWriteCallback(dpmi.host + at, dpmi.cb_pm);
    // The GDT: the LDT, the host's code, its two stack selectors, the BIOS data.
    dpmi.ready = 1; // DpmiWriteDescriptor reads the base
    {
        const PhysPt a = dpmi.host + DpmiGdt + (DpmiSelLdt & 0xfff8);
        const Bit32u base = dpmi.host + DpmiLdt, limit = DpmiLdtEntries * 8 - 1;
        mem_writew(a, (Bit16u)limit);
        mem_writew(a + 2, (Bit16u)base);
        mem_writeb(a + 4, (Bit8u)(base >> 16));
        mem_writeb(a + 5, 0x82); // present, DPL 0, LDT
        mem_writeb(a + 6, 0);
        mem_writeb(a + 7, (Bit8u)(base >> 24));
    }
    DpmiWriteDescriptor(DpmiSelCode, dpmi.host, 0xffff, 0xfa, 0);
    DpmiWriteStack16();
    DpmiWriteBios();
    DpmiWriteDescriptor(DpmiSelData32, dpmi.host, DpmiBlockBytes - 1, 0xf2, 0x40);
    for (unsigned i = 0; i < DpmiFirstClient; ++i) dpmi.ldt_owner[i] = 0;
    dpmi.ldt_owner[DpmiSelReserved >> 3] = 0xff;
    DpmiWriteDescriptor(DpmiSelReserved, 0, 0xffff, 0xf2, 0);
    // The entries of real mode and the buffer the translation copies through.
    dpmi.rm_stubs = DOS_GetMemory(RmStubCount / 4);
    dpmi.xfer = DOS_GetMemory(0x100);
    for (unsigned i = 0; i < RmStubCount; ++i) DpmiWriteCallback(PhysMake(dpmi.rm_stubs, (Bit16u)(i * 4)), dpmi.cb_rm);
    real_writeb(dpmi.rm_stubs, RmSave * 4, 0xcb); // 0305h: nothing to save
    real_writeb(dpmi.rm_stubs, RmIret * 4, 0xcf);
    return true;
}

// ------------------------------------------------------------ the modes
void DpmiEnterPm()
{
    if (!cpu.pmode) CPU_SET_CRX(0, cpu.cr0 | 1);
    CPU_LGDT(0x7f, dpmi.host + DpmiGdt);
    CPU_LIDT(0x7ff, dpmi.host + DpmiIdt);
    CPU_LLDT(DpmiSelLdt);
    CPU_SetCPL(3);
    if (!MEM_A20_Enabled()) MEM_A20_Enable(true);
    // NT of real mode stays behind: there it does nothing, in protected
    // mode the next IRET would return to a task (HOLLER.EXE's test for a
    // 286 set it, and its game's interrupt handler ended in "Task switch
    // CS Type" once an interrupt came in real mode, as the mouse's does).
    reg_flags = (reg_flags & ~FLAG_NT) | DpmiFlagIopl;
}
void DpmiEnterRm()
{
    CPU_LIDT(0x3ff, 0);
    if (cpu.pmode) CPU_SET_CRX(0, cpu.cr0 & ~1u);
    CPU_SetCPL(0);
}
void DpmiLoadCs(Bit16u sel)
{
    if (!cpu.pmode)
    {
        Segs.val[cs] = sel;
        Segs.phys[cs] = (PhysPt)sel << 4;
        cpu.code.big = false;
        return;
    }
    Descriptor d;
    if (!cpu.gdt.GetDescriptor(sel, d)) return;
    Segs.val[cs] = sel;
    Segs.phys[cs] = d.GetBase();
    cpu.code.big = d.Big() != 0;
}
void DpmiLoad(SegNames seg, Bit16u sel)
{
    if (cpu.pmode && sel && !(sel & 4) && sel != DpmiSelData16 && sel != DpmiSelData32 && sel != DpmiSelCode &&
        (sel & ~3) != DpmiSelBios) sel = 0;
    if (CPU_SetSegGeneral(seg, sel))
    {
        // A selector the client freed meanwhile: the register is null then.
        cpu.exception.which = 0;
        CPU_SetSegGeneral(seg, 0);
    }
}
// Real mode registers from the host's side.
void DpmiRmSeg(SegNames seg, Bit16u value) { CPU_SetSegGeneral(seg, value); }

// The words of a stack: the client's in protected mode by its size.
PhysPt DpmiStack(Bit32u offset) { return SegPhys(ss) + (offset & cpu.stack.mask); }
void DpmiPush(Bit32u value, bool wide)
{
    if (wide) { reg_esp = (reg_esp & cpu.stack.notmask) | ((reg_esp - 4) & cpu.stack.mask); mem_writed(DpmiStack(reg_esp), value); }
    else { reg_esp = (reg_esp & cpu.stack.notmask) | ((reg_esp - 2) & cpu.stack.mask); mem_writew(DpmiStack(reg_esp), (Bit16u)value); }
}
Bit32u DpmiPop(bool wide)
{
    Bit32u v;
    if (wide) { v = mem_readd(DpmiStack(reg_esp)); reg_esp = (reg_esp & cpu.stack.notmask) | ((reg_esp + 4) & cpu.stack.mask); }
    else { v = mem_readw(DpmiStack(reg_esp)); reg_esp = (reg_esp & cpu.stack.notmask) | ((reg_esp + 2) & cpu.stack.mask); }
    return v;
}

DpmiFrame &DpmiPushFrame(Bit8u kind)
{
    if (dpmi.depth >= sizeof dpmi.frames / sizeof *dpmi.frames) dpmi.depth = sizeof dpmi.frames / sizeof *dpmi.frames - 1;
    DpmiFrame &f = dpmi.frames[dpmi.depth++];
    memset(&f, 0, sizeof f);
    f.kind = kind;
    f.client = dpmi.current;
    return f;
}
// Protected mode as it is now, the interrupt's frame taken off.
void DpmiSavePm(DpmiFrame &f, Bit32u eip, Bit16u code, Bit32u eflags)
{
    f.eip = eip; f.cs = code; f.eflags = eflags;
    f.esp = reg_esp; f.ss = SegValue(ss);
    f.ds = SegValue(ds); f.es = SegValue(es); f.fs = SegValue(fs); f.gs = SegValue(gs);
    // On the locked stack: what is used of it stays below a handler that
    // real mode calls meanwhile (DpmiRmToPm).
    if (DpmiOnLocked(f.ss)) f.locked_esp = reg_esp;
}
void DpmiRestorePm(const DpmiFrame &f, Bit32u flags_from)
{
    DpmiEnterPm();
    DpmiLoad(ss, f.ss);
    reg_esp = f.esp;
    DpmiLoad(ds, f.ds); DpmiLoad(es, f.es); DpmiLoad(fs, f.fs); DpmiLoad(gs, f.gs);
    DpmiLoadCs(f.cs);
    reg_eip = f.eip;
    // The flags of the result, the rest as they were.
    const Bit32u result = FLAG_CF | FLAG_PF | FLAG_AF | FLAG_ZF | FLAG_SF | FLAG_OF;
    reg_flags = (f.eflags & ~result) | (flags_from & result) | DpmiFlagIopl;
}
// Real mode on the host's stack of the client: SP below what the client's
// real mode already uses there.
void DpmiRmStack(DpmiFrame &f, Bit16u ss_value, Bit16u sp_value)
{
    DpmiClient &c = DpmiCurrent();
    f.rm_sp = c.rm_sp;
    if (ss_value || sp_value)
    {
        DpmiRmSeg(ss, ss_value);
        reg_esp = sp_value;
    }
    else
    {
        DpmiRmSeg(ss, c.host_data);
        reg_esp = c.rm_sp;
    }
}
void DpmiRmPush(Bit16u v) { reg_sp -= 2; real_writew(SegValue(ss), reg_sp, v); }
Bit16u DpmiRmPop() { const Bit16u v = real_readw(SegValue(ss), reg_sp); reg_sp += 2; return v; }

// ---------------------------------------------------------------- clients
void DpmiReleaseClient(unsigned index);

// Termination of a program: a client it was is gone with it.
void DpmiTerminated(Bit16u psp)
{
    if (!dpmi.ready) return;
    for (unsigned i = 4; i-- > 0;)
        if (dpmi.clients[i].used && dpmi.clients[i].psp == psp) DpmiReleaseClient(i);
}

void DpmiReleaseClient(unsigned index)
{
    DpmiClient &c = dpmi.clients[index];
    const Bit8u owner = (Bit8u)(index + 1);
    // Its real-mode vectors, memory, descriptors; the PSP gets its segment back.
    for (unsigned h = 0; h < DpmiHookedCount; ++h)
        if (c.rm_hooked[h]) RealSetVec(dpmi_hooked[h], c.rm_saved[h]);
    for (auto &b : dpmi.blocks)
        if (b.owner == owner) { MEM_ReleasePages(b.handle); memset(&b, 0, sizeof b); }
    for (auto &b : dpmi.dos_blocks)
        if (b.owner == owner) memset(&b, 0, sizeof b); // DOS frees the program's memory itself
    for (unsigned i = DpmiFirstClient; i < DpmiLdtEntries; ++i)
        if (dpmi.ldt_owner[i] == owner) DpmiFree((Bit16u)(i << 3 | 7));
    for (auto &s : dpmi.segments)
        if (s.sel && !dpmi.ldt_owner[s.sel >> 3]) memset(&s, 0, sizeof s);
    if (c.env_seg) real_writew(c.psp, 0x2c, c.env_seg);
    if (dpmi.depth > c.base_depth) dpmi.depth = c.base_depth;
    memset(&c, 0, sizeof c);
    // The client below it runs on.
    dpmi.current = 0;
    for (unsigned i = 0; i < 4; ++i)
        if (dpmi.clients[i].used) dpmi.current = (Bit8u)(i + 1);
    if (dpmi.current) DpmiGates(DpmiCurrent());
}

Bit16u DpmiSegmentSelector(Bit16u seg, Bit8u access, Bit8u flags, Bit32u limit, Bit8u owner)
{
    const Bit16u sel = DpmiAllocate(1, owner);
    if (sel) DpmiWriteDescriptor(sel, (Bit32u)seg << 4, limit, access, flags);
    return sel;
}

// 0002h: the one selector of a segment of real mode.
Bit16u DpmiSegmentAlias(Bit16u seg)
{
    for (const auto &s : dpmi.segments)
        if (s.sel && s.seg == seg) return s.sel;
    const Bit16u sel = DpmiSegmentSelector(seg, 0xf2, 0, 0xffff, dpmi.current);
    if (!sel) return 0;
    for (auto &s : dpmi.segments)
        if (!s.sel) { s.sel = sel; s.seg = seg; break; }
    return sel;
}

// INT 2Fh AX=1687h: the entry of real mode switches the program.
void DpmiSwitch()
{
    unsigned index = 0;
    while (index < 4 && dpmi.clients[index].used) ++index;
    const Bit16u ret_ip = DpmiRmPop(), ret_cs = DpmiRmPop();
    if (index == 4 || !DpmiInit())
    {
        reg_ip = ret_ip; DpmiLoadCs(ret_cs);
        reg_ax = 0x8011; // descriptor unavailable
        SETFLAGBIT(CF, true);
        return;
    }
    DpmiClient &c = dpmi.clients[index];
    memset(&c, 0, sizeof c);
    c.used = 1;
    c.bits32 = (reg_ax & 1) ? 1 : 0;
    c.vif = GETFLAG(IF) ? 1 : 0;
    c.psp = dos.psp();
    c.host_data = SegValue(es);
    c.rm_sp = 0x290;
    c.base_depth = dpmi.depth;
    const Bit8u owner = (Bit8u)(index + 1);
    const Bit8u data_flags = c.bits32 ? 0x40 : 0;
    // The selectors as Windows hands them: for a 16-bit program one of the
    // host's data first, then DS (and SS), CS, the PSP and the environment.
    if (!c.bits32) c.sel_extra = DpmiSegmentSelector(c.host_data, 0xf2, 0, 0x28f, owner);
    c.sel_ds = DpmiSegmentSelector(SegValue(ds), 0xf3, data_flags, 0xffff, owner);
    c.sel_ss = SegValue(ss) == SegValue(ds) ? c.sel_ds : DpmiSegmentSelector(SegValue(ss), 0xf3, data_flags, 0xffff, owner);
    c.sel_cs = DpmiSegmentSelector(ret_cs, 0xfa, 0, 0xffff, owner);
    c.sel_psp = DpmiSegmentSelector(c.psp, 0xf3, data_flags, 0xff, owner);
    c.env_seg = real_readw(c.psp, 0x2c);
    c.dta_sel = 0; // PSP:80h until the client sets one (AH=1Ah)
    if (c.env_seg)
    {
        DOS_MCB env(c.env_seg - 1);
        const Bit32u bytes = (Bit32u)env.GetSize() * 16;
        c.sel_env = DpmiSegmentSelector(c.env_seg, 0xf2, data_flags, bytes ? bytes - 1 : 0, owner);
        real_writew(c.psp, 0x2c, c.sel_env);
    }
    const Bit16u ds_value = c.sel_ds, ss_value = c.sel_ss, es_value = c.sel_psp;
    dpmi.current = owner;
    DpmiGates(c);
    DpmiEnterPm();
    DpmiLoad(ss, ss_value);
    DpmiLoad(ds, ds_value);
    DpmiLoad(es, es_value);
    DpmiLoad(fs, 0);
    DpmiLoad(gs, 0);
    reg_esp &= 0xffff;
    DpmiLoadCs(c.sel_cs);
    reg_eip = ret_ip;
    SETFLAGBIT(CF, false);
}

// ------------------------------------------------- returning to the client
// The interrupt's frame on the client's stack: CF of its flags, then the
// IRET of the host's code returns.
void DpmiIretWith(bool carry)
{
    const bool wide = DpmiWide();
    const PhysPt flags_at = DpmiStack(reg_esp + (wide ? 8 : 4));
    Bit32u flags = wide ? mem_readd(flags_at) : mem_readw(flags_at);
    flags = carry ? (flags | FLAG_CF) : (flags & ~FLAG_CF);
    if (wide) mem_writed(flags_at, flags); else mem_writew(flags_at, (Bit16u)flags);
    DpmiLoadCs(DpmiSelCode);
    reg_eip = wide ? DpmiIret32 : DpmiIret16;
}
// A failure of INT 31h: AX as it was (as Windows answers DPMI 0.9 calls) or
// an error code of DPMI 1.0.
void DpmiFail() { DpmiIretWith(true); }
void DpmiDone() { DpmiIretWith(false); }
// The virtual interrupt flag of 0900h-0902h is the IF of that frame.
bool DpmiFrameIf()
{
    const bool wide = DpmiWide();
    return (mem_readw(DpmiStack(reg_esp + (wide ? 8 : 4))) & FLAG_IF) != 0;
}
void DpmiSetFrameIf(bool on)
{
    const bool wide = DpmiWide();
    const PhysPt at = DpmiStack(reg_esp + (wide ? 8 : 4));
    Bit16u flags = mem_readw(at);
    mem_writew(at, on ? (Bit16u)(flags | FLAG_IF) : (Bit16u)(flags & ~FLAG_IF));
}

RealPt DpmiRmBefore(unsigned h, RealPt target)
{
    const RealPt entry = RealMake(dpmi.rm_stubs, (Bit16u)((RmHooks + h) * 4));
    // The current client, then the ones below it, the newest first.
    const unsigned first = dpmi.current ? dpmi.current - 1u : 0u;
    for (unsigned n = 0; n < 4 && target == entry; ++n)
    {
        const DpmiClient &c = dpmi.clients[(first + 4 - n) % 4];
        if (c.used && c.rm_hooked[h]) target = c.rm_saved[h];
    }
    return target;
}

// ------------------------------------------------------------ reflection
// The interrupt `vector` of protected mode goes to the vector of real mode;
// its frame comes off the client's stack and the host's frame remembers
// where to return.
void DpmiReflect(Bit8u vector, Bit8u kind = FrReflect)
{
    const bool wide = DpmiWide();
    const Bit32u eip = DpmiPop(wide);
    const Bit16u code = (Bit16u)DpmiPop(wide);
    const Bit32u eflags = DpmiPop(wide);
    DpmiFrame &f = DpmiPushFrame(kind);
    DpmiSavePm(f, eip, code, eflags);
    f.vector = vector;
    DpmiEnterRm();
    DpmiRmStack(f, 0, 0);
    const Bit16u data = DpmiCurrent().psp;
    DpmiRmSeg(ds, data); DpmiRmSeg(es, data); DpmiRmSeg(fs, 0); DpmiRmSeg(gs, 0);
    DpmiRmPush((Bit16u)eflags);
    DpmiRmPush(dpmi.rm_stubs);
    DpmiRmPush((Bit16u)((kind == FrInt21 ? RmInt21 : RmReflect) * 4));
    DpmiCurrent().rm_sp = reg_sp;
    // The vector of real mode; where the host took it for the client's
    // handler, the one before (the handler passed the interrupt on).
    RealPt target = RealGetVec(vector);
    for (unsigned h = 0; h < DpmiHookedCount; ++h)
        if (dpmi_hooked[h] == vector) target = DpmiRmBefore(h, target);
    DpmiLoadCs(RealSeg(target));
    reg_eip = RealOff(target);
    SETFLAGBIT(IF, false);
    SETFLAGBIT(TF, false);
}

// ------------------------------------------------- translation services
// The registers structure of 0300h-0302h at ES:(E)DI.
PhysPt DpmiPointer(Bit16u sel, Bit32u off) { return DpmiBase(sel) + (DpmiWide() ? off : (off & 0xffff)); }

void DpmiTranslate(Bit8u function)
{
    const bool wide = DpmiWide();
    const PhysPt rm = DpmiPointer(SegValue(es), reg_edi);
    const Bit16u words = reg_cx;
    const Bit8u vector = reg_bl;
    // The return goes to the IRET of the host after the frame of INT 31h.
    const Bit32u eip = wide ? mem_readd(DpmiStack(reg_esp)) : mem_readw(DpmiStack(reg_esp));
    const Bit16u code = wide ? (Bit16u)mem_readd(DpmiStack(reg_esp + 4)) : mem_readw(DpmiStack(reg_esp + 2));
    const Bit32u eflags = wide ? mem_readd(DpmiStack(reg_esp + 8)) : mem_readw(DpmiStack(reg_esp + 4));
    const Bit32u frame = wide ? 12 : 6;
    // Words of the client's stack for the procedure: above the frame.
    Bit16u copied[64];
    const unsigned n = words < 64 ? words : 64;
    for (unsigned i = 0; i < n; ++i) copied[i] = mem_readw(DpmiStack(reg_esp + frame + i * 2));
    reg_esp = (reg_esp & cpu.stack.notmask) | ((reg_esp + frame) & cpu.stack.mask);
    DpmiFrame &f = DpmiPushFrame(FrTranslate);
    DpmiSavePm(f, eip, code, eflags);
    // The client's registers come back as they were: only the structure
    // carries the answer of real mode (DJGPP's __dpmi_int leaves its frame
    // through EBP right after INT 31h).
    f.x_eax = reg_eax; f.x_ebx = reg_ebx; f.x_ecx = reg_ecx; f.x_edx = reg_edx;
    f.x_esi = reg_esi; f.x_edi = reg_edi; f.x_ebp = reg_ebp;
    f.function = function;
    f.data_sel = SegValue(es);
    f.data_off = wide ? reg_edi : reg_di;
    DpmiEnterRm();
    DpmiRmStack(f, mem_readw(rm + 0x30), mem_readw(rm + 0x2e));
    for (unsigned i = n; i-- > 0;) DpmiRmPush(copied[i]);
    reg_edi = mem_readd(rm + 0x00); reg_esi = mem_readd(rm + 0x04); reg_ebp = mem_readd(rm + 0x08);
    reg_ebx = mem_readd(rm + 0x10); reg_edx = mem_readd(rm + 0x14); reg_ecx = mem_readd(rm + 0x18);
    reg_eax = mem_readd(rm + 0x1c);
    const Bit16u rm_flags = mem_readw(rm + 0x20);
    DpmiRmSeg(es, mem_readw(rm + 0x22)); DpmiRmSeg(ds, mem_readw(rm + 0x24));
    DpmiRmSeg(fs, mem_readw(rm + 0x26)); DpmiRmSeg(gs, mem_readw(rm + 0x28));
    if (function != 1) DpmiRmPush(rm_flags);   // 0300h and 0302h: an IRET frame
    DpmiRmPush(dpmi.rm_stubs);
    DpmiRmPush(RmTranslate * 4);
    if (f.rm_sp == DpmiCurrent().rm_sp && SegValue(ss) == DpmiCurrent().host_data) DpmiCurrent().rm_sp = reg_sp;
    Bit16u target_cs, target_ip;
    if (function == 0) { const RealPt v = RealGetVec(vector); target_cs = RealSeg(v); target_ip = RealOff(v); }
    else { target_cs = mem_readw(rm + 0x2c); target_ip = mem_readw(rm + 0x2a); }
    reg_flags = (reg_flags & ~0xffffu) | (rm_flags & ~(FLAG_IF | FLAG_TF)) | 2;
    if (function == 1) reg_flags = (reg_flags & ~0xffffu) | rm_flags | 2;
    DpmiLoadCs(target_cs);
    reg_eip = target_ip;
}

void DpmiTranslated(DpmiFrame &f)
{
    const Bit32u flags = reg_flags;
    const Bit32u eax = reg_eax, ebx = reg_ebx, ecx = reg_ecx, edx = reg_edx, esi = reg_esi, edi = reg_edi, ebp = reg_ebp;
    const Bit16u r_ds = SegValue(ds), r_es = SegValue(es), r_fs = SegValue(fs), r_gs = SegValue(gs), r_ss = SegValue(ss), r_sp = reg_sp;
    DpmiCurrent().rm_sp = f.rm_sp;
    DpmiRestorePm(f, f.eflags);
    const PhysPt rm = DpmiPointer(f.data_sel, f.data_off);
    mem_writed(rm + 0x00, edi); mem_writed(rm + 0x04, esi); mem_writed(rm + 0x08, ebp);
    mem_writed(rm + 0x10, ebx); mem_writed(rm + 0x14, edx); mem_writed(rm + 0x18, ecx); mem_writed(rm + 0x1c, eax);
    mem_writew(rm + 0x20, (Bit16u)flags);
    mem_writew(rm + 0x22, r_es); mem_writew(rm + 0x24, r_ds); mem_writew(rm + 0x26, r_fs); mem_writew(rm + 0x28, r_gs);
    // The client's own SS:SP of the structure stays; a host stack is not his.
    if (mem_readw(rm + 0x30) || mem_readw(rm + 0x2e)) { mem_writew(rm + 0x30, r_ss); mem_writew(rm + 0x2e, r_sp); }
    // Back after INT 31h: all registers are the client's, AX the function.
    reg_eax = f.x_eax; reg_ebx = f.x_ebx; reg_ecx = f.x_ecx; reg_edx = f.x_edx;
    reg_esi = f.x_esi; reg_edi = f.x_edi; reg_ebp = f.x_ebp;
    reg_flags &= ~FLAG_CF;
    --dpmi.depth;
}

// ------------------------------------------------- INT 31h: the functions
Bit32u DpmiFreeBytes()
{
    Bit32u free_bytes = (Bit32u)MEM_FreeLargest() * 4096;
    if (dpmi.limit_kb)
    {
        Bit32u used = 0;
        for (const auto &b : dpmi.blocks) if (b.owner) used += b.bytes;
        const Bit32u left = dpmi.limit_kb * 1024 > used ? dpmi.limit_kb * 1024 - used : 0;
        if (free_bytes > left) free_bytes = left;
    }
    return free_bytes;
}

unsigned DpmiProcessor()
{
    if (CPU_ArchitectureType >= CPU_ARCHTYPE_PENTIUMSLOW) return 5;
    if (CPU_ArchitectureType >= CPU_ARCHTYPE_486OLDSLOW) return 4;
    return 3;
}

void DpmiReload(Bit16u sel)
{
    // A descriptor in a segment register now: the register takes it again.
    const SegNames regs[] = {ds, es, fs, gs};
    for (SegNames s : regs)
        if (SegValue(s) == sel) DpmiLoad(s, sel);
}

void DpmiInt31()
{
    DpmiClient &c = DpmiCurrent();
    const Bit8u owner = dpmi.current;
    const bool wide = c.bits32 != 0;
    switch (reg_ax)
    {
    case 0x0000: // allocate LDT descriptors
    {
        const Bit16u sel = reg_cx ? DpmiAllocate(reg_cx, owner) : 0;
        if (!sel) { DpmiFail(); return; }
        reg_ax = sel;
        DpmiDone();
        return;
    }
    case 0x0001: // free a descriptor: Windows answers success also a second time
        if (!(reg_bx & 4) || (reg_bx >> 3) < DpmiFirstClient) { DpmiFail(); return; }
        DpmiFree(reg_bx);
        DpmiDone();
        return;
    case 0x0002: // segment to descriptor: one selector per segment
    {
        const Bit16u sel = DpmiSegmentAlias(reg_bx);
        if (!sel) { DpmiFail(); return; }
        reg_ax = sel;
        DpmiDone();
        return;
    }
    case 0x0003: reg_ax = 8; DpmiDone(); return;
    case 0x0004: case 0x0005: DpmiDone(); return; // lock and unlock a selector
    case 0x0006:
        if (!DpmiValid(reg_bx)) { DpmiFail(); return; }
        { const Bit32u base = DpmiBase(reg_bx); reg_cx = (Bit16u)(base >> 16); reg_dx = (Bit16u)base; }
        DpmiDone();
        return;
    case 0x0007:
        if (!DpmiValid(reg_bx)) { DpmiFail(); return; }
        DpmiSetBase(reg_bx, (Bit32u)reg_cx << 16 | reg_dx);
        DpmiReload(reg_bx);
        DpmiDone();
        return;
    case 0x0008: // set the limit: above 1 MB in pages
    {
        if (!DpmiValid(reg_bx)) { DpmiFail(); return; }
        Bit32u limit = (Bit32u)reg_cx << 16 | reg_dx;
        const PhysPt a = DpmiDescriptorAt(reg_bx);
        Bit8u flags = mem_readb(a + 6) & 0x70;
        if (limit > 0xfffff)
        {
            if ((limit & 0xfff) != 0xfff) { DpmiFail(); return; }
            limit >>= 12;
            flags |= 0x80;
        }
        mem_writew(a, (Bit16u)limit);
        mem_writeb(a + 6, (Bit8u)(flags | ((limit >> 16) & 0x0f)));
        DpmiReload(reg_bx);
        DpmiDone();
        return;
    }
    case 0x0009: // access rights: ring 3, code or data
    {
        if (!DpmiValid(reg_bx) || (reg_cl & 0x70) != 0x70) { DpmiFail(); return; }
        const PhysPt a = DpmiDescriptorAt(reg_bx);
        mem_writeb(a + 5, reg_cl);
        mem_writeb(a + 6, (Bit8u)((mem_readb(a + 6) & 0x0f) | (reg_ch & 0xd0)));
        DpmiReload(reg_bx);
        DpmiDone();
        return;
    }
    case 0x000a: // a data alias of a code descriptor
    {
        if (!DpmiValid(reg_bx)) { DpmiFail(); return; }
        const Bit16u sel = DpmiAllocate(1, owner);
        if (!sel) { DpmiFail(); return; }
        const PhysPt from = DpmiDescriptorAt(reg_bx), to = DpmiDescriptorAt(sel);
        mem_writed(to, mem_readd(from));
        mem_writed(to + 4, mem_readd(from + 4));
        mem_writeb(to + 5, 0xf2);
        reg_ax = sel;
        DpmiDone();
        return;
    }
    case 0x000b: // get a descriptor to ES:(E)DI
    {
        if (!DpmiValid(reg_bx)) { DpmiFail(); return; }
        const PhysPt from = DpmiDescriptorAt(reg_bx), to = DpmiPointer(SegValue(es), reg_edi);
        mem_writed(to, mem_readd(from));
        mem_writed(to + 4, mem_readd(from + 4));
        DpmiDone();
        return;
    }
    case 0x000c: // set a descriptor from ES:(E)DI
    {
        const PhysPt from = DpmiPointer(SegValue(es), reg_edi);
        const Bit8u access = mem_readb(from + 5);
        if (!DpmiValid(reg_bx) || (access & 0x70) != 0x70) { DpmiFail(); return; }
        const PhysPt to = DpmiDescriptorAt(reg_bx);
        mem_writed(to, mem_readd(from));
        mem_writed(to + 4, mem_readd(from + 4));
        DpmiReload(reg_bx);
        DpmiDone();
        return;
    }
    case 0x000d: // a specific descriptor of the first sixteen
    {
        const unsigned index = reg_bx >> 3;
        if (!(reg_bx & 4) || index >= DpmiFirstClient || dpmi.ldt_owner[index]) { DpmiFail(); return; }
        dpmi.ldt_owner[index] = owner;
        DpmiWriteDescriptor(reg_bx | 7, 0, 0, 0xf2, 0);
        DpmiDone();
        return;
    }
    case 0x0100: // DOS memory with selectors
    {
        Bit16u blocks = reg_bx, seg = 0;
        if (!DOS_AllocateMemory(&seg, &blocks)) { reg_ax = dos.errorcode ? dos.errorcode : 8; reg_bx = blocks; DpmiFail(); return; }
        const Bit32u bytes = (Bit32u)reg_bx * 16;
        const unsigned count = bytes > 0x10000 ? (bytes + 0xffff) / 0x10000 : 1;
        const Bit16u sel = DpmiAllocate(count, owner);
        if (!sel) { DOS_FreeMemory(seg); reg_ax = 8; reg_bx = 0; DpmiFail(); return; }
        for (unsigned i = 0; i < count; ++i)
        {
            const Bit32u left = bytes - i * 0x10000;
            DpmiWriteDescriptor((Bit16u)(sel + i * 8), ((Bit32u)seg << 4) + i * 0x10000,
                                left > 0x10000 ? 0xffff : (left ? left - 1 : 0), 0xf2, wide ? 0x40 : 0);
        }
        for (auto &b : dpmi.dos_blocks)
            if (!b.sel) { b.sel = sel; b.seg = seg; b.count = (Bit16u)count; b.owner = owner; break; }
        reg_ax = seg;
        reg_dx = sel;
        DpmiDone();
        return;
    }
    case 0x0101: case 0x0102:
    {
        for (auto &b : dpmi.dos_blocks)
            if (b.sel && b.sel == reg_dx)
            {
                if (reg_ax == 0x0101)
                {
                    if (!DOS_FreeMemory(b.seg)) { DpmiFail(); return; }
                    for (unsigned i = 0; i < b.count; ++i) DpmiFree((Bit16u)(b.sel + i * 8));
                    memset(&b, 0, sizeof b);
                    DpmiDone();
                    return;
                }
                Bit16u blocks = reg_bx;
                const Bit32u bytes = (Bit32u)reg_bx * 16;
                const unsigned count = bytes > 0x10000 ? (bytes + 0xffff) / 0x10000 : 1;
                if (count > b.count) { reg_ax = 8; DpmiFail(); return; }
                if (!DOS_ResizeMemory(b.seg, &blocks)) { reg_ax = 8; reg_bx = blocks; DpmiFail(); return; }
                for (unsigned i = 0; i < count; ++i)
                {
                    const Bit32u left = bytes - i * 0x10000;
                    DpmiWriteDescriptor((Bit16u)(b.sel + i * 8), ((Bit32u)b.seg << 4) + i * 0x10000,
                                        left > 0x10000 ? 0xffff : (left ? left - 1 : 0), 0xf2, wide ? 0x40 : 0);
                }
                for (unsigned i = count; i < b.count; ++i) DpmiFree((Bit16u)(b.sel + i * 8));
                b.count = (Bit16u)count;
                reg_ax = b.seg; // as Windows answers it, the block's segment
                DpmiDone();
                return;
            }
        // Not a block of 0100h: AX as it was, as Windows leaves it.
        DpmiFail();
        return;
    }
    case 0x0200: // real-mode vector
    {
        const RealPt v = RealGetVec(reg_bl);
        reg_cx = RealSeg(v);
        reg_dx = RealOff(v);
        DpmiDone();
        return;
    }
    case 0x0201:
        RealSetVec(reg_bl, RealMake(reg_cx, reg_dx));
        DpmiDone();
        return;
    case 0x0202: // exception handler
        if (reg_bl >= 0x20) { DpmiFail(); return; }
        reg_cx = c.exc_sel[reg_bl] ? c.exc_sel[reg_bl] : DpmiSelCode;
        reg_edx = c.exc_sel[reg_bl] ? c.exc_off[reg_bl] : DpmiExcDefaults + reg_bl * 4u;
        if (!wide) reg_edx &= 0xffff;
        DpmiDone();
        return;
    case 0x0203:
        if (reg_bl >= 0x20) { DpmiFail(); return; }
        if (reg_cx == DpmiSelCode && (wide ? reg_edx : reg_dx) == DpmiExcDefaults + reg_bl * 4u) { c.exc_sel[reg_bl] = 0; c.exc_off[reg_bl] = 0; }
        else { c.exc_sel[reg_bl] = reg_cx; c.exc_off[reg_bl] = wide ? reg_edx : reg_dx; }
        DpmiDone();
        return;
    case 0x0204: // protected-mode vector
        reg_cx = c.vec_sel[reg_bl] ? c.vec_sel[reg_bl] : DpmiSelCode;
        reg_edx = c.vec_sel[reg_bl] ? c.vec_off[reg_bl] : DpmiDefaults + reg_bl * 4u;
        if (!wide) reg_edx &= 0xffff;
        DpmiDone();
        return;
    case 0x0205:
    {
        const Bit8u v = reg_bl;
        if (reg_cx == DpmiSelCode && (wide ? reg_edx : reg_dx) == DpmiDefaults + v * 4u) { c.vec_sel[v] = 0; c.vec_off[v] = 0; }
        else { c.vec_sel[v] = reg_cx; c.vec_off[v] = wide ? reg_edx : reg_dx; }
        if (v >= 0x10) DpmiGate(v, c.vec_sel[v] ? c.vec_sel[v] : DpmiSelCode, c.vec_sel[v] ? c.vec_off[v] : DpmiStubs + v * 4u, wide);
        // The same vector of real mode reaches the handler too.
        for (unsigned h = 0; h < DpmiHookedCount; ++h)
            if (dpmi_hooked[h] == v)
            {
                if (c.vec_sel[v] && !c.rm_hooked[h])
                {
                    c.rm_saved[h] = RealGetVec(v);
                    c.rm_hooked[h] = 1;
                    RealSetVec(v, RealMake(dpmi.rm_stubs, (Bit16u)((RmHooks + h) * 4)));
                }
                else if (!c.vec_sel[v] && c.rm_hooked[h])
                {
                    RealSetVec(v, c.rm_saved[h]);
                    c.rm_hooked[h] = 0;
                }
            }
        DpmiDone();
        return;
    }
    case 0x0300: case 0x0301: case 0x0302:
        DpmiTranslate((Bit8u)(reg_ax & 0xff));
        return;
    case 0x0303: // a real-mode callback
        for (unsigned i = 0; i < RmCallbackCount; ++i)
            if (!c.callbacks[i].used)
            {
                DpmiCallback &cb = c.callbacks[i];
                cb.used = 1;
                cb.proc_sel = SegValue(ds);
                cb.proc_off = wide ? reg_esi : reg_si;
                cb.regs_sel = SegValue(es);
                cb.regs_off = wide ? reg_edi : reg_di;
                reg_cx = dpmi.rm_stubs;
                reg_dx = (Bit16u)((RmCallbacks + i) * 4);
                DpmiDone();
                return;
            }
        DpmiFail();
        return;
    case 0x0304:
        if (reg_cx == dpmi.rm_stubs && reg_dx >= RmCallbacks * 4 && reg_dx < (RmCallbacks + RmCallbackCount) * 4 && !(reg_dx & 3))
        {
            c.callbacks[reg_dx / 4 - RmCallbacks].used = 0;
            DpmiDone();
            return;
        }
        DpmiFail();
        return;
    case 0x0305: // state save and restore: nothing to keep, 24h bytes as Windows asks
        reg_ax = 0x24;
        reg_bx = dpmi.rm_stubs;
        reg_cx = RmSave * 4;
        reg_si = DpmiSelCode;
        reg_edi = wide ? DpmiRetf32 : DpmiRetf16;
        DpmiDone();
        return;
    case 0x0306: // the raw switch
        reg_bx = dpmi.rm_stubs;
        reg_cx = RmRaw * 4;
        reg_si = DpmiSelCode;
        reg_edi = DpmiRawPm;
        DpmiDone();
        return;
    case 0x0400: // the version: 0.90, 32-bit, V86 mode, virtual memory; the PICs at 08h and 70h
        reg_ax = 0x005a;
        reg_bx = 0x000d;
        reg_cl = (Bit8u)DpmiProcessor();
        reg_dx = 0x0870;
        DpmiDone();
        return;
    case 0x0500: // free memory: twelve doublewords
    {
        // As Windows counts: a block takes linear space (the largest
        // block, the free linear pages) but no memory until it is locked;
        // locked pages are gone from the free, the unlocked and the
        // lockable pages. 0500h before and after a block of 4 MB, written
        // and locked, in Windows 98 (docs/DOS-WINDOW-MEMORY.md).
        const PhysPt to = DpmiPointer(SegValue(es), reg_edi);
        const Bit32u largest = DpmiFreeBytes(), pages = largest / 4096;
        const Bit32u total = (Bit32u)MEM_TotalPages();
        Bit32u blocks = 0, locked = 0;
        for (const auto &b : dpmi.blocks) if (b.owner) blocks += b.bytes / 4096;
        for (const auto &k : dpmi.clients) if (k.used) locked += k.locked_pages;
        Bit32u physical = (Bit32u)MEM_FreeTotal() + blocks;
        if (physical > total) physical = total;
        physical = physical > locked ? physical - locked : 0;
        mem_writed(to + 0x00, largest);
        mem_writed(to + 0x04, pages);
        mem_writed(to + 0x08, physical);
        mem_writed(to + 0x0c, dpmi.limit_kb ? dpmi.limit_kb / 4 : total);
        mem_writed(to + 0x10, physical);
        mem_writed(to + 0x14, physical);
        mem_writed(to + 0x18, total);
        mem_writed(to + 0x1c, pages);
        mem_writed(to + 0x20, total);
        for (unsigned i = 0x24; i < 0x30; i += 4) mem_writed(to + i, 0xffffffff);
        DpmiDone();
        return;
    }
    case 0x0501: case 0x0503: // a block of memory, BX:CX bytes; 0503h SI:DI its handle
    {
        const Bit32u bytes = (Bit32u)reg_bx << 16 | reg_cx;
        if (!bytes) { DpmiFail(); return; }
        const Bitu pages = (bytes + 4095) / 4096;
        auto *found = (decltype(&dpmi.blocks[0]))nullptr;
        if (reg_ax == 0x0503)
        {
            const Bit32u handle = (Bit32u)reg_si << 16 | reg_di;
            for (auto &b : dpmi.blocks) if (b.owner && b.linear == handle) found = &b;
            if (!found) { DpmiFail(); return; }
        }
        else
            for (auto &b : dpmi.blocks) if (!b.owner) { found = &b; break; }
        const Bit32u before = (reg_ax == 0x0503) ? found->bytes : 0;
        if (!found || (dpmi.limit_kb && pages * 4096 > DpmiFreeBytes() + before)) { DpmiFail(); return; }
        MemHandle handle = reg_ax == 0x0503 ? (MemHandle)found->handle : 0;
        if (reg_ax == 0x0503 ? !MEM_ReAllocatePages(handle, pages, true) : (handle = MEM_AllocatePages(pages, true)) <= 0)
        {
            DpmiFail();
            return;
        }
        found->handle = (Bit32s)handle;
        found->linear = (Bit32u)handle * 4096;
        found->bytes = (Bit32u)pages * 4096;
        found->owner = owner;
        reg_bx = (Bit16u)(found->linear >> 16);
        reg_cx = (Bit16u)found->linear;
        reg_si = reg_bx;
        reg_di = reg_cx;
        DpmiDone();
        return;
    }
    case 0x0502:
    {
        const Bit32u handle = (Bit32u)reg_si << 16 | reg_di;
        for (auto &b : dpmi.blocks)
            if (b.owner && b.linear == handle)
            {
                MEM_ReleasePages(b.handle);
                memset(&b, 0, sizeof b);
                DpmiDone();
                return;
            }
        DpmiFail();
        return;
    }
    case 0x0600: case 0x0601: // lock, unlock SI:DI bytes at BX:CX: memory is always there, the count is kept
    {
        const Bit32u start = (Bit32u)reg_bx << 16 | reg_cx, bytes = (Bit32u)reg_si << 16 | reg_di;
        const Bit32u count = bytes ? ((start + bytes - 1) >> 12) - (start >> 12) + 1 : 0;
        if (reg_ax == 0x0600) c.locked_pages += count;
        else c.locked_pages = c.locked_pages > count ? c.locked_pages - count : 0;
        DpmiDone();
        return;
    }
    case 0x0702: case 0x0703: // paging candidates, discarded pages: within a block of the client
    {
        const Bit32u start = (Bit32u)reg_bx << 16 | reg_cx, bytes = (Bit32u)reg_si << 16 | reg_di;
        for (const auto &b : dpmi.blocks)
            if (b.owner == owner && start >= b.linear && start - b.linear + bytes <= b.bytes) { DpmiDone(); return; }
        DpmiFail();
        return;
    }
    case 0x0604: reg_bx = 0; reg_cx = 0x1000; DpmiDone(); return; // the page size
    case 0x0800: DpmiDone(); return;               // physical addresses are linear ones here
    case 0x0900: case 0x0901: case 0x0902: // the virtual interrupt flag
    {
        const bool before = DpmiFrameIf();
        if (reg_ax != 0x0902) DpmiSetFrameIf(reg_ax == 0x0901);
        reg_al = before ? 1 : 0;
        DpmiDone();
        return;
    }
    case 0x0b00: reg_bx = 0; DpmiDone(); return; // a watchpoint: accepted, never fires
    case 0x0b01: case 0x0b03: DpmiDone(); return;
    case 0x0b02: reg_ax = 0; DpmiDone(); return;
    // The coprocessor: there, of the 387 kind, as Windows answers, with the
    // client's MP and EM bits that 0E01h set (0034h, then 0037h after 3).
    case 0x0e00: reg_ax = (Bit16u)(0x0034 | c.copro); DpmiDone(); return;
    case 0x0e01: c.copro = (Bit8u)(reg_bx & 3); DpmiDone(); return;
    default:
        DpmiFail();
        return;
    }
}

// ----------------------------------------------------------------- INT 21h
bool DpmiXlatInt21();
// Copies between the client's memory and the transfer buffer.
PhysPt DpmiXfer(Bit16u off = 0) { return PhysMake(dpmi.xfer, off); }
unsigned DpmiCopyString(PhysPt from, PhysPt to, unsigned capacity, Bit8u end = 0)
{
    unsigned n = 0;
    for (; n + 1 < capacity; ++n)
    {
        const Bit8u b = mem_readb(from + n);
        mem_writeb(to + n, b);
        if (b == end) return n + 1;
    }
    mem_writeb(to + n, end);
    return n + 1;
}

// The client's DTA in protected mode: its own after AH=1Ah, PSP:80h before.
PhysPt DpmiDta()
{
    const DpmiClient &c = DpmiCurrent();
    return c.dta_sel ? DpmiPointer(c.dta_sel, c.dta_off) : DpmiBase(c.sel_psp) + 0x80;
}

// One call of DOS for a translated INT 21h: real mode with the transfer
// buffer in DS and ES, back to DpmiInt21Done through the host's entry.
void DpmiInt21Call(DpmiFrame &f, Bit16u flags)
{
    DpmiRmSeg(ds, dpmi.xfer);
    DpmiRmSeg(es, dpmi.xfer);
    DpmiRmPush(flags);
    DpmiRmPush(dpmi.rm_stubs);
    DpmiRmPush(RmInt21 * 4);
    if (SegValue(ss) == DpmiCurrent().host_data) DpmiCurrent().rm_sp = reg_sp;
    const RealPt target = RealGetVec(0x21);
    DpmiLoadCs(RealSeg(target));
    reg_eip = RealOff(target);
    SETFLAGBIT(IF, false);
    SETFLAGBIT(TF, false);
    (void)f;
}

// INT 21h in protected mode: the functions with pointers go through the
// transfer buffer of real mode, as the host of Windows translates them;
// AH=1Ah, 2Fh, 25h, 35h, 51h and 62h are answered in protected mode. A read
// or write larger than the buffer takes several calls of DOS.
void DpmiInt21()
{
    DpmiClient &c = DpmiCurrent();
    const bool wide = c.bits32 != 0;
    const Bit32u dx_off = wide ? reg_edx : reg_dx, si_off = wide ? reg_esi : reg_si, di_off = wide ? reg_edi : reg_di;
    switch (reg_ah)
    {
    case 0x1a: // the DTA: the client's; DOS gets the transfer buffer's when it needs one
        c.dta_sel = SegValue(ds);
        c.dta_off = dx_off;
        DpmiIretWith(false);
        return;
    case 0x2f:
        DpmiLoad(es, c.dta_sel ? c.dta_sel : c.sel_psp);
        if (wide) reg_ebx = c.dta_sel ? c.dta_off : 0x80; else reg_bx = (Bit16u)(c.dta_sel ? c.dta_off : 0x80);
        DpmiIretWith(false);
        return;
    case 0x25: // the vector of protected mode, as 0205h
    {
        const Bit8u v = reg_al;
        if (SegValue(ds) == DpmiSelCode && dx_off == DpmiDefaults + v * 4u) { c.vec_sel[v] = 0; c.vec_off[v] = 0; }
        else { c.vec_sel[v] = SegValue(ds); c.vec_off[v] = dx_off; }
        if (v >= 0x10) DpmiGate(v, c.vec_sel[v] ? c.vec_sel[v] : DpmiSelCode, c.vec_sel[v] ? c.vec_off[v] : DpmiStubs + v * 4u, wide);
        DpmiIretWith(false);
        return;
    }
    case 0x35:
    {
        const Bit8u v = reg_al;
        DpmiLoad(es, c.vec_sel[v] ? c.vec_sel[v] : DpmiSelCode);
        const Bit32u off = c.vec_sel[v] ? c.vec_off[v] : DpmiDefaults + v * 4u;
        if (wide) reg_ebx = off; else reg_bx = (Bit16u)off;
        DpmiIretWith(false);
        return;
    }
    case 0x51: case 0x62: // the PSP, as its selector
    {
        // Another program's as well: under Borland's RTM.EXE the client is
        // RTM, and the program it loads for the DOS stub has the PSP.
        const Bit16u sel = dos.psp() == c.psp ? c.sel_psp : DpmiSegmentAlias(dos.psp());
        if (!sel) break;
        reg_bx = sel;
        DpmiIretWith(false);
        return;
    }
    case 0x50: // the PSP to go on with, by the selector 51h gave
    {
        // Borland's RTM.EXE keeps the answer of 51h around a call of DOS.
        // With the selector taken for a segment DOS had a PSP in the middle
        // of its own data, and the end of the program (Tyrian) went from
        // there to an address that was none.
        const Bit32u base = reg_bx == c.sel_psp ? c.psp * 16u : DpmiValid(reg_bx) ? DpmiBase(reg_bx) : 1;
        if (base >= 0x100000 || (base & 15)) break;
        dos.psp((Bit16u)(base >> 4));
        DpmiIretWith(false);
        return;
    }
    default: break;
    }
    if (DpmiXlatInt21()) return;
    // What goes into the transfer buffer: 1 a name at DS:DX, 2 also one at
    // ES:DI, 3 a text to "$" at DS:DX, 4 a read to DS:DX, 5 a write from it,
    // 6 a buffer at DS:SI filled by DOS, 7 a name at DS:SI, 8 the DTA only.
    unsigned how = 0;
    switch (reg_ah)
    {
    case 0x09: how = 3; break;
    case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x41: case 0x43: case 0x5a: case 0x5b: case 0x4e: how = 1; break;
    case 0x4f: how = 8; break;
    case 0x56: how = 2; break;
    case 0x3f: how = 4; break;
    case 0x40: how = 5; break;
    case 0x47: how = 6; break;
    case 0x6c: how = 7; break;
    default: break;
    }
    if (!how) { DpmiReflect(0x21); return; }
    const Bit8u function = reg_ah;
    const Bit16u ds_sel = SegValue(ds), es_sel = SegValue(es);
    const Bit32u count = wide ? reg_ecx : reg_cx;
    switch (how)
    {
    case 1: DpmiCopyString(DpmiPointer(ds_sel, dx_off), DpmiXfer(0), 0x200); break;
    case 2:
        DpmiCopyString(DpmiPointer(ds_sel, dx_off), DpmiXfer(0), 0x200);
        DpmiCopyString(DpmiPointer(es_sel, di_off), DpmiXfer(0x200), 0x200);
        break;
    case 3: DpmiCopyString(DpmiPointer(ds_sel, dx_off), DpmiXfer(0), 0x1000, '$'); break;
    case 7: DpmiCopyString(DpmiPointer(ds_sel, si_off), DpmiXfer(0), 0x200); break;
    default: break;
    }
    const Bit32u eip = DpmiPop(wide);
    const Bit16u code = (Bit16u)DpmiPop(wide);
    const Bit32u eflags = DpmiPop(wide);
    DpmiFrame &f = DpmiPushFrame(FrInt21);
    DpmiSavePm(f, eip, code, eflags);
    f.function = function;
    f.data_sel = ds_sel;
    f.data_off = how == 6 ? si_off : dx_off;
    f.x_edx = reg_edx; f.x_esi = reg_esi; f.x_edi = reg_edi;
    f.count = count;
    f.done = 0;
    f.vector = 0x21;
    f.dta = dos.dta();
    // Find first and next: DOS's DTA is the transfer buffer's, the
    // client's contents in it for the next.
    if (how == 1 && function == 0x4e) dos.dta(RealMake(dpmi.xfer, 0x400));
    if (how == 8)
    {
        for (unsigned i = 0; i < 0x2b; ++i) mem_writeb(DpmiXfer((Bit16u)(0x400 + i)), mem_readb(DpmiDta() + i));
        dos.dta(RealMake(dpmi.xfer, 0x400));
    }
    DpmiEnterRm();
    DpmiRmStack(f, 0, 0);
    reg_edx &= 0xffff; reg_esi &= 0xffff; reg_edi &= 0xffff;
    if (how == 2) reg_di = 0x200;
    reg_dx = 0;
    if (how == 6 || how == 7) reg_si = 0;
    if (how == 4 || how == 5)
    {
        const Bit32u chunk = count > 0x1000 ? 0x1000 : count;
        for (Bit32u i = 0; how == 5 && i < chunk; ++i) mem_writeb(DpmiXfer((Bit16u)i), mem_readb(DpmiPointer(ds_sel, dx_off + i)));
        reg_ecx = chunk;
    }
    DpmiInt21Call(f, (Bit16u)eflags);
}

void DpmiInt21Done(DpmiFrame &f)
{
    const Bit32u flags = reg_flags;
    const bool failed = (flags & FLAG_CF) != 0;
    // A read or write goes on in chunks while DOS takes all of the last one.
    if ((f.function == 0x3f || f.function == 0x40) && !failed)
    {
        const Bit32u chunk = f.count - f.done > 0x1000 ? 0x1000 : f.count - f.done;
        const Bit32u got = reg_ax;
        if (f.function == 0x3f)
            for (Bit32u i = 0; i < got && i < chunk; ++i)
                mem_writeb(DpmiPointer(f.data_sel, f.data_off + f.done + i), mem_readb(DpmiXfer((Bit16u)i)));
        f.done += got < chunk ? got : chunk;
        if (got == chunk && f.done < f.count && chunk)
        {
            const Bit32u next = f.count - f.done > 0x1000 ? 0x1000 : f.count - f.done;
            if (f.function == 0x40)
                for (Bit32u i = 0; i < next; ++i) mem_writeb(DpmiXfer((Bit16u)i), mem_readb(DpmiPointer(f.data_sel, f.data_off + f.done + i)));
            reg_ah = f.function;
            reg_cx = (Bit16u)next;
            reg_dx = 0;
            DpmiInt21Call(f, (Bit16u)f.eflags);
            return;
        }
    }
    DpmiCurrent().rm_sp = f.rm_sp;
    switch (f.function)
    {
    case 0x47:
        if (!failed) DpmiCopyString(DpmiXfer(0), DpmiPointer(f.data_sel, f.data_off), 64);
        break;
    case 0x5a: // the name of the temporary file comes back
        if (!failed) DpmiCopyString(DpmiXfer(0), DpmiPointer(f.data_sel, f.data_off), 0x80);
        break;
    case 0x4e: case 0x4f:
        for (unsigned i = 0; i < 0x2b; ++i) mem_writeb(DpmiDta() + i, mem_readb(DpmiXfer((Bit16u)(0x400 + i))));
        dos.dta(f.dta);
        break;
    default: break;
    }
    const Bit32u done = f.done;
    DpmiRestorePm(f, flags);
    // The registers of the pointers come back as the client gave them.
    reg_edx = DpmiWide() ? f.x_edx : (reg_edx & 0xffff0000) | (f.x_edx & 0xffff);
    reg_esi = DpmiWide() ? f.x_esi : (reg_esi & 0xffff0000) | (f.x_esi & 0xffff);
    reg_edi = DpmiWide() ? f.x_edi : (reg_edi & 0xffff0000) | (f.x_edi & 0xffff);
    if ((f.function == 0x3f || f.function == 0x40) && !failed)
    {
        if (DpmiWide()) reg_eax = done; else reg_ax = (Bit16u)done;
        reg_ecx = DpmiWide() ? f.count : (reg_ecx & 0xffff0000) | (f.count & 0xffff);
    }
    --dpmi.depth;
}

// ------------------------------------------------- translated interrupts
// INT 10h, 21h and 33h functions with pointers that DpmiInt21 does not
// handle itself: each pointer (a segment register and an offset register)
// is copied into the transfer buffer and out again, as the host of Windows
// translates them; real mode gets the buffer's segment and offsets.
struct DpmiXSpec
{
    Bit8u es, reg, flags;
    Bit16u size;
};
Bit32u DpmiRegValue(Bit8u reg)
{
    switch (reg)
    {
    case XDx: return reg_edx;
    case XSi: return reg_esi;
    case XDi: return reg_edi;
    case XBx: return reg_ebx;
    default: return reg_ebp;
    }
}
void DpmiSetReg(Bit8u reg, Bit32u value)
{
    switch (reg)
    {
    case XDx: reg_edx = value; break;
    case XSi: reg_esi = value; break;
    case XDi: reg_edi = value; break;
    case XBx: reg_ebx = value; break;
    default: reg_ebp = value; break;
    }
}
// The offset of a pointer register as the client's size reads it.
Bit32u DpmiRegOffset(Bit8u reg) { return DpmiWide() ? DpmiRegValue(reg) : DpmiRegValue(reg) & 0xffff; }

void DpmiXCopyIn(const DpmiXArg &a)
{
    const PhysPt from = DpmiPointer(a.sel, a.off), to = DpmiXfer(a.xoff);
    if (a.flags & (XString | XDollar))
    {
        DpmiCopyString(from, to, a.size, (a.flags & XDollar) ? '$' : 0);
        return;
    }
    for (unsigned i = 0; i < a.size; ++i) mem_writeb(to + i, mem_readb(from + i));
}
void DpmiXCopyOut(const DpmiXArg &a)
{
    const PhysPt from = DpmiXfer(a.xoff), to = DpmiPointer(a.sel, a.off);
    if (a.flags & XString)
    {
        DpmiCopyString(from, to, a.size);
        return;
    }
    for (unsigned i = 0; i < a.size; ++i) mem_writeb(to + i, mem_readb(from + i));
}

// The interrupt goes to real mode with its pointers in the transfer buffer;
// DpmiXlatDone copies back what real mode wrote. `prepare` may change the
// registers of real mode before the call.
void DpmiXlat(Bit8u vector, const DpmiXSpec *specs, unsigned count, void (*prepare)(DpmiFrame &) = nullptr)
{
    const bool wide = DpmiWide();
    DpmiXArg args[4];
    if (count > 4) count = 4;
    Bit16u at = 0;
    for (unsigned i = 0; i < count; ++i)
    {
        DpmiXArg &a = args[i];
        a.sel = specs[i].es ? SegValue(es) : SegValue(ds);
        a.off = DpmiRegOffset(specs[i].reg);
        a.reg = specs[i].reg;
        a.flags = specs[i].flags;
        a.size = specs[i].size;
        if (at + a.size > 0x1000) a.size = (Bit16u)(0x1000 - at);
        a.xoff = at;
        at = (Bit16u)((at + a.size + 15) & ~15u);
        if (a.flags & XIn) DpmiXCopyIn(a);
        else if (!(a.flags & XString)) for (unsigned k = 0; k < a.size; ++k) mem_writeb(DpmiXfer((Bit16u)(a.xoff + k)), 0);
    }
    const Bit32u eip = DpmiPop(wide);
    const Bit16u code = (Bit16u)DpmiPop(wide);
    const Bit32u eflags = DpmiPop(wide);
    DpmiFrame &f = DpmiPushFrame(FrXlat);
    DpmiSavePm(f, eip, code, eflags);
    f.function = reg_ah;
    f.vector = vector;
    f.x_edx = reg_edx; f.x_esi = reg_esi; f.x_edi = reg_edi; f.x_ebx = reg_ebx; f.x_ebp = reg_ebp; f.x_eax = reg_eax;
    f.nargs = (Bit8u)count;
    for (unsigned i = 0; i < count; ++i) f.args[i] = args[i];
    const Bit32u eax = reg_eax;
    DpmiEnterRm();
    DpmiRmStack(f, 0, 0);
    const Bit16u data = DpmiCurrent().psp;
    DpmiRmSeg(ds, data); DpmiRmSeg(es, data); DpmiRmSeg(fs, 0); DpmiRmSeg(gs, 0);
    for (unsigned i = 0; i < count; ++i)
    {
        DpmiRmSeg(specs[i].es ? es : ds, dpmi.xfer);
        DpmiSetReg(args[i].reg, (DpmiRegValue(args[i].reg) & 0xffff0000) | args[i].xoff);
    }
    reg_eax = eax;
    if (prepare) prepare(f);
    DpmiRmPush((Bit16u)eflags);
    DpmiRmPush(dpmi.rm_stubs);
    DpmiRmPush(RmXlat * 4);
    if (SegValue(ss) == DpmiCurrent().host_data) DpmiCurrent().rm_sp = reg_sp;
    const RealPt target = RealGetVec(vector);
    DpmiLoadCs(RealSeg(target));
    reg_eip = RealOff(target);
    SETFLAGBIT(IF, false);
    SETFLAGBIT(TF, false);
}

// What real mode answered, for DpmiXlatFinish.
struct DpmiRmResult
{
    Bit16u ds, es;
    Bit32u regs[5]; // XDx, XSi, XDi, XBx, XBp
};

// A pointer of real mode given back to the client in a segment register
// and BX, as Windows answers 34h, 52h and 32h: a 16-bit client gets the
// segment's selector (0002h) and the offset, a 32-bit one a selector of
// base 0 and the linear address.
void DpmiReturnPointer(SegNames seg, Bit16u rm_seg, Bit16u off, Bit8u reg)
{
    DpmiClient &c = DpmiCurrent();
    if (c.bits32)
    {
        if (!c.sel_flat)
        {
            c.sel_flat = DpmiAllocate(1, dpmi.current);
            if (c.sel_flat) DpmiWriteDescriptor(c.sel_flat, 0, 0xffffffff, 0xf2, 0x40);
        }
        DpmiLoad(seg, c.sel_flat);
        DpmiSetReg(reg, ((Bit32u)rm_seg << 4) + off);
        return;
    }
    DpmiLoad(seg, DpmiSegmentAlias(rm_seg));
    DpmiSetReg(reg, (DpmiRegValue(reg) & 0xffff0000) | off);
}

void DpmiXlatFinish(DpmiFrame &f, const DpmiRmResult &rm);

void DpmiXlatDone(DpmiFrame &f)
{
    const Bit32u flags = reg_flags;
    DpmiRmResult rm;
    rm.ds = SegValue(ds); rm.es = SegValue(es);
    for (Bit8u r = 0; r < 5; ++r) rm.regs[r] = DpmiRegValue(r);
    // A call of DOS that failed (the carry) wrote nothing the client gets.
    const bool failed = f.vector == 0x21 && (flags & FLAG_CF);
    for (unsigned i = 0; i < f.nargs; ++i)
        if ((f.args[i].flags & XOut) && !failed) DpmiXCopyOut(f.args[i]);
    DpmiCurrent().rm_sp = f.rm_sp;
    DpmiRestorePm(f, flags);
    // The pointer registers come back as the client gave them.
    const Bit32u given[5] = {f.x_edx, f.x_esi, f.x_edi, f.x_ebx, f.x_ebp};
    for (unsigned i = 0; i < f.nargs; ++i)
    {
        const Bit8u r = f.args[i].reg;
        if (f.args[i].flags & XAnswer) continue;
        DpmiSetReg(r, DpmiWide() ? given[r] : (rm.regs[r] & 0xffff0000) | (given[r] & 0xffff));
    }
    DpmiXlatFinish(f, rm);
    --dpmi.depth;
}

// EXEC (4Bh): the parameter block of protected mode becomes one of real
// mode in the transfer buffer: the environment's selector its segment (0,
// the parent's: Windows 98 gave the child the parent's environment, though
// the PSP holds its selector), the command tail copied, the two FCBs blank
// (Windows' child found blank FCBs where the client gave named ones). A
// 16-bit client gives selectors and offsets of 16 bits, a 32-bit one
// offsets of 32 bits before each selector. (Windows 98's DOSMGR faulted on
// an EXEC of a 32-bit client in either layout; this host carries it out.)
enum : Bit16u { XExecBlock = 0x200, XExecTail = 0x220, XExecFcb1 = 0x2a0, XExecFcb2 = 0x2d0 };
Bit16u DpmiEnvSegment(Bit16u sel)
{
    if (!sel) return 0;
    if (sel == DpmiCurrent().sel_env) return DpmiCurrent().env_seg;
    if (!DpmiValid(sel)) return sel;
    const Bit32u base = DpmiBase(sel);
    return (base < 0x100000 && !(base & 15)) ? (Bit16u)(base >> 4) : 0;
}
void DpmiExecPrepare(DpmiFrame &f)
{
    const bool wide = DpmiCurrent().bits32 != 0;
    const PhysPt block = DpmiBase(f.es) + (wide ? f.x_ebx : (f.x_ebx & 0xffff));
    const PhysPt to = DpmiXfer(XExecBlock);
    if (f.function == 0x4b && (reg_al == 0 || reg_al == 1))
    {
        const Bit16u env = mem_readw(block);
        Bit32u off[3]; Bit16u sel[3];
        for (unsigned i = 0; i < 3; ++i)
        {
            if (wide) { off[i] = mem_readd(block + 2 + i * 6); sel[i] = mem_readw(block + 6 + i * 6); }
            else { off[i] = mem_readw(block + 2 + i * 4); sel[i] = mem_readw(block + 4 + i * 4); }
        }
        mem_writew(to, env ? DpmiEnvSegment(env) : DpmiCurrent().env_seg);
        const Bit16u where[3] = {XExecTail, XExecFcb1, XExecFcb2};
        for (unsigned i = 0; i < 3; ++i)
        {
            mem_writew(to + 2 + i * 4, where[i]);
            mem_writew(to + 4 + i * 4, dpmi.xfer);
            if (i)
            {
                // A blank FCB: no drive, eleven spaces.
                for (unsigned k = 0; k < 0x25; ++k) mem_writeb(DpmiXfer((Bit16u)(where[i] + k)), (k >= 1 && k <= 11) ? ' ' : 0);
                continue;
            }
            const PhysPt from = (sel[i] && DpmiValid(sel[i])) ? DpmiBase(sel[i]) + (wide ? off[i] : (off[i] & 0xffff)) : 0;
            for (unsigned k = 0; k < 0x80; ++k) mem_writeb(DpmiXfer((Bit16u)(where[i] + k)), from ? mem_readb(from + k) : 0);
        }
        for (unsigned k = 0x0e; k < 0x16; ++k) mem_writeb(to + k, 0);
    }
    else // 03h: the overlay's load segment and relocation factor
        for (unsigned k = 0; k < 4; ++k) mem_writeb(to + k, mem_readb(block + k));
    DpmiRmSeg(es, dpmi.xfer);
    reg_bx = XExecBlock;
}
// 4B01h: SS:SP and CS:IP of the loaded program come back into the block.
void DpmiExecFinish(DpmiFrame &f)
{
    if (f.function != 0x4b || (reg_al != 1)) return;
    const bool wide = DpmiCurrent().bits32 != 0;
    const PhysPt block = DpmiBase(f.es) + (wide ? f.x_ebx : (f.x_ebx & 0xffff));
    const unsigned at = wide ? 0x14 : 0x0e;
    for (unsigned k = 0; k < 8; ++k) mem_writeb(block + at + k, mem_readb(DpmiXfer((Bit16u)(XExecBlock + 0x0e + k))));
}

// FCB find (11h, 12h): DOS writes the result into its DTA, the transfer
// buffer's, and the client's DTA gets it; 12h starts from the client's.
enum : Bit16u { XFcbDta = 0x800 };
void DpmiFcbFindPrepare(DpmiFrame &f)
{
    f.dta = dos.dta();
    if (f.function == 0x12)
        for (unsigned i = 0; i < 0x2c; ++i) mem_writeb(DpmiXfer((Bit16u)(XFcbDta + i)), mem_readb(DpmiDta() + i));
    dos.dta(RealMake(dpmi.xfer, XFcbDta));
}

// INT 33h 0018h: the driver keeps the client's selector and offset as they
// are, and 0019h gives them back (Windows 98: 00BF:2126, m0018).
Bit16u dpmi_alt_sel;
void DpmiMouseAltPrepare(DpmiFrame &f)
{
    (void)f;
    DpmiRmSeg(es, dpmi_alt_sel);
}

// INT 33h 000Ch, 0014h: the host's entry of real mode in ES:DX.
void DpmiMousePrepare(DpmiFrame &f)
{
    const DpmiClient &c = DpmiCurrent();
    (void)f;
    if (c.mouse_sel) { DpmiRmSeg(es, dpmi.rm_stubs); reg_dx = RmMouse * 4; }
    else { DpmiRmSeg(es, 0); reg_dx = 0; }
}

void DpmiXlatFinish(DpmiFrame &f, const DpmiRmResult &rm)
{
    const bool failed = (reg_flags & FLAG_CF) != 0;
    if (f.vector == 0x21)
        switch (f.function)
        {
        case 0x34: case 0x52: DpmiReturnPointer(es, rm.es, (Bit16u)rm.regs[XBx], XBx); break;
        case 0x1f: case 0x32: DpmiReturnPointer(ds, rm.ds, (Bit16u)rm.regs[XBx], XBx); break;
        case 0x29: // SI moved past the name
        {
            const Bit32u moved = (rm.regs[XSi] & 0xffff) - f.args[0].xoff;
            if (DpmiWide()) reg_esi = f.x_esi + moved; else reg_si = (Bit16u)(f.x_esi + moved);
            break;
        }
        case 0x11: case 0x12:
            for (unsigned i = 0; i < 0x2c; ++i) mem_writeb(DpmiDta() + i, mem_readb(DpmiXfer((Bit16u)(XFcbDta + i))));
            dos.dta(f.dta);
            break;
        case 0x4b: DpmiExecFinish(f); break;
        default: break;
        }
    if (f.vector == 0x33 && f.function == 0x14)
    {
        // 0014h: the handler before, the client's own where real mode had
        // the host's entry; one of real mode through its segment's selector.
        if (rm.es == dpmi.rm_stubs && (rm.regs[XDx] & 0xffff) == RmMouse * 4u)
        {
            DpmiLoad(es, f.data_sel);
            if (DpmiWide()) reg_edx = f.data_off; else reg_dx = (Bit16u)f.data_off;
        }
        else if (!rm.es) { DpmiLoad(es, 0); if (DpmiWide()) reg_edx = rm.regs[XDx] & 0xffff; else reg_dx = (Bit16u)rm.regs[XDx]; }
        else DpmiReturnPointer(es, rm.es, (Bit16u)rm.regs[XDx], XDx);
    }
}

// The functions of INT 21h with pointers beyond DpmiInt21's own; false
// leaves the call to it.
bool DpmiXlatInt21()
{
    const Bit16u ax = reg_ax, cx = reg_cx;
    DpmiXSpec x[3];
    unsigned n = 0;
    auto add = [&](Bit8u on_es, Bit8u reg, Bit8u flags, Bit16u size) { x[n].es = on_es; x[n].reg = reg; x[n].flags = flags; x[n].size = size; ++n; };
    void (*prepare)(DpmiFrame &) = nullptr;
    switch (reg_ah)
    {
    // FCBs: Windows 98 found a file by FCB in protected mode (11h) but did
    // not open one (0Fh failed where real mode opened it); the others go
    // to DOS untranslated.
    case 0x11: case 0x12:
        add(0, XDx, XIn | XOut, mem_readb(DpmiPointer(SegValue(ds), DpmiRegOffset(XDx))) == 0xff ? 0x2c : 0x25);
        prepare = DpmiFcbFindPrepare;
        break;
    case 0x1f: case 0x32: case 0x34: case 0x52: break; // pointers back
    case 0x60: add(0, XSi, XIn | XString, 0x80); add(1, XDi, XOut | XString, 0x80); break;
    case 0x29: add(0, XSi, XIn | XString, 0x80); add(1, XDi, XIn | XOut, 0x25); break;
    case 0x38: if (reg_dx != 0xffff) add(0, XDx, XOut, 0x22); break;
    case 0x44:
        switch (reg_al)
        {
        case 0x02: case 0x04: add(0, XDx, XOut, cx); break;
        case 0x03: case 0x05: add(0, XDx, XIn, cx); break;
        case 0x0c: case 0x0d: add(0, XDx, XIn | XOut, 0x100); break;
        default: return false;
        }
        break;
    case 0x4b:
        if (reg_al != 0 && reg_al != 1 && reg_al != 3) return false;
        add(0, XDx, XIn | XString, 0x80);
        add(1, XBx, 0, 0);
        prepare = DpmiExecPrepare;
        break;
    case 0x5e: if (reg_al != 0) return false; add(0, XDx, XOut, 0x10); break;
    case 0x65:
        if (reg_al >= 1 && reg_al <= 7) add(1, XDi, XOut, cx);
        else if (reg_al == 0x21) add(0, XDx, XIn | XOut, cx);
        else if (reg_al == 0x22) add(0, XDx, XIn | XOut | XString, 0x400);
        else return false;
        break;
    case 0x71: // long file names
        switch (reg_al)
        {
        case 0x39: case 0x3a: case 0x3b: case 0x41: case 0x43: add(0, XDx, XIn | XString, 0x104); break;
        case 0x47: add(0, XSi, XOut | XString, 0x104); break;
        case 0x4e: add(0, XDx, XIn | XString, 0x104); add(1, XDi, XOut, 0x13e); break;
        case 0x4f: add(1, XDi, XOut, 0x13e); break;
        case 0x56: add(0, XDx, XIn | XString, 0x104); add(1, XDi, XIn | XString, 0x104); break;
        case 0x60: add(0, XSi, XIn | XString, 0x104); add(1, XDi, XOut | XString, 0x104); break;
        case 0x6c: case 0xa9: add(0, XSi, XIn | XString, 0x104); break;
        case 0xa0: add(0, XDx, XIn | XString | XAnswer, 0x104); add(1, XDi, XOut, cx > 0x100 ? 0x100 : cx); break; // DX: the longest path
        case 0xa6: add(0, XDx, XOut, 0x34); break;
        case 0xa7: if (reg_bl == 0) add(0, XSi, XIn, 8); else add(1, XDi, XOut, 8); break;
        case 0xa8: add(0, XSi, XIn | XString, 0x104); add(1, XDi, XOut, 13); break;
        default: return false;
        }
        break;
    default: return false;
    }
    (void)ax;
    DpmiXlat(0x21, x, n, prepare);
    return true;
}

// INT 10h with pointers: Windows 98 translated the palette and DAC
// blocks (1002h, 1009h, 1012h, 1017h); 13h, 1Bh, 1Ch and 4F00h-4F01h went
// to real mode as they were (the BIOS wrote into the client's segment
// numbers, not its buffer), and 1130h kept the client's ES.
bool DpmiXlatInt10()
{
    if (reg_ah != 0x10) return false;
    DpmiXSpec x[1];
    x[0].es = 1; x[0].reg = XDx;
    const unsigned dac = (unsigned)reg_cx * 3 > 0x300 ? 0x300 : (unsigned)reg_cx * 3;
    switch (reg_al)
    {
    case 0x02: x[0].flags = XIn; x[0].size = 17; break;
    case 0x09: x[0].flags = XOut; x[0].size = 17; break;
    case 0x12: x[0].flags = XIn; x[0].size = (Bit16u)dac; break;
    case 0x17: x[0].flags = XOut; x[0].size = (Bit16u)dac; break;
    default: return false;
    }
    DpmiXlat(0x10, x, 1);
    return true;
}

// INT 33h with pointers: the cursor's masks, the driver's state, and the
// event handler, which real mode calls through the host (RmMouse).
bool DpmiXlatInt33()
{
    DpmiClient &c = DpmiCurrent();
    DpmiXSpec x[1];
    unsigned n = 0;
    auto add = [&](Bit8u flags, Bit16u size) { x[0].es = 1; x[0].reg = XDx; x[0].flags = flags; x[0].size = size; n = 1; };
    switch (reg_ax)
    {
    case 0x09: add(XIn, 64); break;
    case 0x16: add(XOut, reg_bx > 0x1000 ? 0x1000 : reg_bx); break;
    case 0x17: add(XIn, reg_bx > 0x1000 ? 0x1000 : reg_bx); break;
    case 0x18:
        dpmi_alt_sel = SegValue(es);
        DpmiXlat(0x33, x, 0, DpmiMouseAltPrepare); // DX as it is
        return true;
    case 0x0c: case 0x14:
    {
        const Bit16u sel = SegValue(es);
        const Bit32u off = DpmiRegOffset(XDx);
        // 0014h gives back the handler before: the client's own.
        const Bit16u old_sel = c.mouse_sel;
        const Bit32u old_off = c.mouse_off;
        const Bit16u old_mask = c.mouse_mask;
        c.mouse_sel = (reg_cx || sel || off) ? sel : 0;
        c.mouse_off = off;
        c.mouse_mask = reg_cx;
        x[0].es = 1; x[0].reg = XDx; x[0].flags = 0; x[0].size = 0; n = 1;
        DpmiXlat(0x33, x, n, DpmiMousePrepare);
        DpmiFrame &f = dpmi.frames[dpmi.depth - 1];
        f.data_sel = old_sel;
        f.data_off = old_off;
        f.count = old_mask;
        f.function = (Bit8u)reg_al;
        return true;
    }
    default: return false;
    }
    DpmiXlat(0x33, x, n);
    return true;
}

// ----------------------------------------------------- the mouse handler
// A handler of protected mode the client gave INT 33h (000Ch, 0014h): the
// driver calls the host's entry of real mode, which calls the handler
// with the driver's registers by a far call on the locked stack; its RETF
// returns to the host (DpmiMouseReturn), which returns to the driver.
void DpmiMouseCall()
{
    DpmiClient &c = DpmiCurrent();
    const bool wide = c.bits32 != 0;
    DpmiFrame &f = DpmiPushFrame(FrRmMouse);
    f.r_ds = SegValue(ds); f.r_es = SegValue(es); f.r_fs = SegValue(fs); f.r_gs = SegValue(gs);
    f.r_ss = SegValue(ss); f.r_sp = reg_sp; f.r_flags = (Bit16u)reg_flags;
    f.rm_sp = c.rm_sp;
    if (SegValue(ss) == c.host_data && reg_sp < c.rm_sp) c.rm_sp = (Bit16u)(reg_sp & ~1u);
    DpmiEnterPm();
    DpmiLoad(ss, DpmiLockedStack(wide));
    Bit32u esp = DpmiLockedTop;
    for (unsigned i = 0; i + 1 < dpmi.depth; ++i)
        if (dpmi.frames[i].locked_esp && dpmi.frames[i].locked_esp < esp) esp = dpmi.frames[i].locked_esp;
    reg_esp = esp - 0x20;
    f.locked_esp = reg_esp;
    DpmiLoad(ds, c.sel_ds); DpmiLoad(es, c.sel_ds); DpmiLoad(fs, 0); DpmiLoad(gs, 0);
    DpmiPush(DpmiSelCode, wide);
    DpmiPush(DpmiMouseReturn, wide);
    DpmiLoadCs(c.mouse_sel);
    reg_eip = c.mouse_off;
    reg_flags &= ~(FLAG_IF | FLAG_TF);
}
void DpmiMouseDone()
{
    if (!dpmi.depth || dpmi.frames[dpmi.depth - 1].kind != FrRmMouse) return;
    DpmiFrame &f = dpmi.frames[--dpmi.depth];
    DpmiEnterRm();
    DpmiCurrent().rm_sp = f.rm_sp;
    DpmiRmSeg(ds, f.r_ds); DpmiRmSeg(es, f.r_es); DpmiRmSeg(fs, f.r_fs); DpmiRmSeg(gs, f.r_gs);
    DpmiRmSeg(ss, f.r_ss);
    reg_esp = f.r_sp;
    reg_flags = (reg_flags & ~0xffffu) | f.r_flags;
    // The driver called the handler with a far call: back to it.
    const Bit16u ip = DpmiRmPop(), cs_value = DpmiRmPop();
    DpmiLoadCs(cs_value);
    reg_eip = ip;
}

// -------------------------------------------------------- the PM entries
// An exception the client has a handler for: the frame of DPMI 0.9 on the
// locked stack, the handler returns to the host with RETF.
void DpmiException(Bit8u vector, Bit32u error, Bit32u eip, Bit16u code, Bit32u eflags)
{
    DpmiClient &c = DpmiCurrent();
    const bool wide = c.bits32 != 0;
    DpmiFrame &f = DpmiPushFrame(FrException);
    DpmiSavePm(f, eip, code, eflags);
    f.vector = vector;
    const Bit16u locked = DpmiLockedStack(wide);
    const bool on_locked = DpmiOnLocked(SegValue(ss));
    f.locked_esp = on_locked ? reg_esp : DpmiLockedTop;
    const Bit32u fault_esp = reg_esp;
    const Bit16u fault_ss = SegValue(ss);
    DpmiLoad(ss, locked);
    reg_esp = f.locked_esp;
    DpmiPush(fault_ss, wide);
    DpmiPush(fault_esp, wide);
    DpmiPush(eflags, wide);
    DpmiPush(code, wide);
    DpmiPush(eip, wide);
    DpmiPush(error, wide);
    DpmiPush(DpmiSelCode, wide);
    DpmiPush(DpmiExcReturn, wide);
    f.locked_esp = reg_esp;
    DpmiLoadCs(c.exc_sel[vector]);
    reg_eip = c.exc_off[vector];
    reg_flags &= ~(FLAG_IF | FLAG_TF);
}

void DpmiExceptionReturn()
{
    DpmiClient &c = DpmiCurrent();
    const bool wide = c.bits32 != 0;
    // The handler returned with RETF: the error code, then where to go on.
    DpmiPop(wide);
    const Bit32u eip = DpmiPop(wide);
    const Bit16u code = (Bit16u)DpmiPop(wide);
    const Bit32u eflags = DpmiPop(wide);
    const Bit32u esp = DpmiPop(wide);
    const Bit16u stack = (Bit16u)DpmiPop(wide);
    if (dpmi.depth) --dpmi.depth;
    DpmiLoad(ss, stack);
    reg_esp = esp;
    DpmiLoadCs(code);
    reg_eip = eip;
    reg_flags = (eflags & 0xffff7fff) | DpmiFlagIopl;
}

// The end of a client that faulted and had no handler for it: Windows 98 ended the whole DOS box with "This program has performed an
// illegal operation" for a general protection fault without a handler
// (tools/dos_dpmi_api_fixture.asm, endF); the machine ends the same way.
void DpmiIllegal(const char *what, unsigned reason, unsigned code, Bit32u offset);
void DpmiTerminateFault(Bit8u vector)
{
    // The fault's frame is on the stack: the faulting instruction, then its
    // code selector.
    const bool wide = DpmiWide();
    const Bit32u eip = wide ? mem_readd(DpmiStack(reg_esp)) : mem_readw(DpmiStack(reg_esp));
    const Bit16u code = mem_readw(DpmiStack(reg_esp + (wide ? 4 : 2)));
    char what[64];
    snprintf(what, sizeof what, "exception %02x at %04x:%08x", vector, (unsigned)code, (unsigned)eip);
    // The box names the reason by the exception: an invalid instruction
    // (06h), a page fault (0Eh), a general protection fault (0Dh, also for
    // a stack or segment fault, 0Ch and 0Bh), and the place it happened.
    const unsigned reason = vector == 6 ? 306 : vector == 0x0e ? 307 : (vector >= 0x0b && vector <= 0x0d) ? 308 : 309;
    DpmiIllegal(what, reason, code, eip);
}

// INT 20h and INT 21h AH=00h in protected mode end the program by the code
// segment, which is no PSP there: Windows 98 ended the whole DOS box with
// "This program has performed an illegal operation" (an invalid instruction
// in real mode, a general protection fault). The machine ends the same way.
void DpmiIllegal(const char *what, unsigned reason, unsigned code, Bit32u offset)
{
    if (DBP_Neo98.active) fprintf(stderr, "DOSVM dpmi %s ends the DOS box\n", what);
    DBP_Neo98.illegal = reason;
    if (offset > 0xffff) snprintf(DBP_Neo98.illegal_at, sizeof DBP_Neo98.illegal_at, "%04X:%08X", code, (unsigned)offset);
    else snprintf(DBP_Neo98.illegal_at, sizeof DBP_Neo98.illegal_at, "%04X:%04X", code, (unsigned)offset);
    DBP_Crash("This program has performed an illegal operation and will be terminated.");
}

// INT 20h or INT 21h AH=00h in protected mode, at the host's gate with the
// client's frame on its stack. AH=00h: DOS took the client's code selector
// for its PSP, and Windows named a general protection fault at the return
// address of the client's INT 21h. INT 20h: DOS went on at the address of termination of that "PSP"
// (the dword at its offset 0Ah, read as real mode reads it) and ran into an
// invalid instruction there (tools/dos_dpmi_api_fixture.asm, endZ and endT).
void DpmiIllegalEnd(Bit8u vector)
{
    const bool wide = DpmiWide();
    const Bit32u eip = wide ? mem_readd(DpmiStack(reg_esp)) : mem_readw(DpmiStack(reg_esp));
    const Bit16u code = mem_readw(DpmiStack(reg_esp + (wide ? 4 : 2)));
    if (vector == 0x21)
    {
        DpmiIllegal("INT 21h AH=00h in protected mode", 308, code, eip);
        return;
    }
    const Bit32u target = mem_readd((PhysPt)code * 16 + 0x0a);
    DpmiIllegal("INT 20h in protected mode", 306, target >> 16, target & 0xffff);
}

// NEO98_DPMI_TRACE=1 writes every entry of the host to the log.
bool DpmiTracing()
{
    static const bool on = getenv("NEO98_DPMI_TRACE") != NULL;
    return on;
}

Bitu DpmiPmEntry()
{
    const Bit32u at = reg_eip - 4;
    if (DpmiTracing())
        fprintf(stderr, "DPMI pm entry %03x type=%x eax=%08x ebx=%08x ecx=%08x edx=%08x ss:esp=%04x:%08x depth=%u\n", (unsigned)at,
                (unsigned)neo98_last_int_type, (unsigned)reg_eax, (unsigned)reg_ebx, (unsigned)reg_ecx, (unsigned)reg_edx,
                (unsigned)SegValue(ss), (unsigned)reg_esp, (unsigned)dpmi.depth);
    if (SegValue(cs) != DpmiSelCode || !dpmi.current) return CBRET_NONE;
    DpmiClient &c = DpmiCurrent();
    const bool wide = c.bits32 != 0;
    if (at < DpmiDefaults)
    {
        // Through a gate of the IDT.
        const Bit8u vector = (Bit8u)(at / 4);
        const Bitu type = neo98_last_int_type;
        neo98_last_int_type = 0;
        if ((type & CPU_INT_EXCEPTION) && vector < 0x20)
        {
            const Bit32u error = (type & CPU_INT_HAS_ERROR) ? DpmiPop(wide) : 0;
            if (c.exc_sel[vector])
            {
                const Bit32u eip = DpmiPop(wide);
                const Bit16u code = (Bit16u)DpmiPop(wide);
                const Bit32u eflags = DpmiPop(wide);
                DpmiException(vector, error, eip, code, eflags);
                return CBRET_NONE;
            }
            // Without a handler: 0-5 and 7 to real mode, the others end it.
            if (vector <= 5 || vector == 7) { DpmiReflect(vector); return CBRET_NONE; }
            DpmiTerminateFault(vector);
            return CBRET_NONE;
        }
        // An interrupt of 00h-0Fh the client takes itself.
        if (vector < 0x10 && c.vec_sel[vector])
        {
            DpmiLoadCs(c.vec_sel[vector]);
            reg_eip = c.vec_off[vector];
            return CBRET_NONE;
        }
    }
    if (at < DpmiExcDefaults)
    {
        // The host's handling of an interrupt: through the gate, or a
        // client's handler that passes it on.
        const Bit8u vector = (Bit8u)((at & 0x3ff) / 4);
        switch (vector)
        {
        case 0x31: DpmiInt31(); return CBRET_NONE;
        case 0x21:
            if (reg_ah == 0x4c)
            {
                // DOS ends the client in real mode, and what runs after it
                // finds no 32-bit values of the client in the high words: a
                // DOS/4GW program started after another one found the high
                // word of the other's EBP, ran its kernel on a stack beyond
                // its segment and ended with a general protection fault.
                reg_eax &= 0xffff; reg_ebx &= 0xffff; reg_ecx &= 0xffff; reg_edx &= 0xffff;
                reg_esi &= 0xffff; reg_edi &= 0xffff; reg_ebp &= 0xffff;
                DpmiReflect(0x21);
                return CBRET_NONE;
            }
            if (reg_ah == 0x00) { DpmiIllegalEnd(0x21); return CBRET_NONE; }
            DpmiInt21();
            return CBRET_NONE;
        case 0x20: DpmiIllegalEnd(0x20); return CBRET_NONE;
        case 0x10: if (DpmiXlatInt10()) return CBRET_NONE; break;
        case 0x33: if (DpmiXlatInt33()) return CBRET_NONE; break;
        case 0x2f:
            if (reg_ax == 0x1686) { reg_ax = 0; DpmiIretWith(false); return CBRET_NONE; } // protected mode
            break;
        default: break;
        }
        DpmiReflect(vector);
        return CBRET_NONE;
    }
    if (at < DpmiIret16)
    {
        // A client's exception handler passes the exception on to the host:
        // the frame of DPMI on the stack, the fault as it came.
        const Bit8u vector = (Bit8u)((at - DpmiExcDefaults) / 4);
        DpmiPop(wide); DpmiPop(wide); // the return to the host
        DpmiPop(wide);                // the error code
        const Bit32u eip = DpmiPop(wide);
        const Bit16u code = (Bit16u)DpmiPop(wide);
        const Bit32u eflags = DpmiPop(wide);
        const Bit32u esp = DpmiPop(wide);
        const Bit16u stack = (Bit16u)DpmiPop(wide);
        if (dpmi.depth && dpmi.frames[dpmi.depth - 1].kind == FrException) --dpmi.depth;
        DpmiLoad(ss, stack);
        reg_esp = esp;
        DpmiLoadCs(code);
        reg_eip = eip;
        reg_flags = (eflags & 0xffff7fff) | DpmiFlagIopl;
        // As the interrupt would have come: its frame on the client's stack.
        DpmiPush(eflags, wide);
        DpmiPush(code, wide);
        DpmiPush(eip, wide);
        if (vector <= 5 || vector == 7) DpmiReflect(vector);
        else DpmiTerminateFault(vector);
        return CBRET_NONE;
    }
    switch (at)
    {
    case DpmiExcReturn: DpmiExceptionReturn(); return CBRET_NONE;
    case DpmiMouseReturn: DpmiMouseDone(); return CBRET_NONE;
    case DpmiCbReturn: // the procedure of a real-mode callback returned
    {
        if (!dpmi.depth) return CBRET_NONE;
        DpmiFrame &f = dpmi.frames[--dpmi.depth];
        const PhysPt regs = DpmiPointer(f.data_sel, f.data_off);
        DpmiEnterRm();
        DpmiCurrent().rm_sp = f.rm_sp;
        reg_edi = mem_readd(regs + 0x00); reg_esi = mem_readd(regs + 0x04); reg_ebp = mem_readd(regs + 0x08);
        reg_ebx = mem_readd(regs + 0x10); reg_edx = mem_readd(regs + 0x14); reg_ecx = mem_readd(regs + 0x18);
        reg_eax = mem_readd(regs + 0x1c);
        reg_flags = (reg_flags & ~0xffffu) | mem_readw(regs + 0x20) | 2;
        DpmiRmSeg(es, mem_readw(regs + 0x22)); DpmiRmSeg(ds, mem_readw(regs + 0x24));
        DpmiRmSeg(fs, mem_readw(regs + 0x26)); DpmiRmSeg(gs, mem_readw(regs + 0x28));
        DpmiRmSeg(ss, mem_readw(regs + 0x30));
        reg_esp = mem_readw(regs + 0x2e);
        DpmiLoadCs(mem_readw(regs + 0x2c));
        reg_eip = mem_readw(regs + 0x2a);
        return CBRET_NONE;
    }
    case DpmiIrqReturn: // a handler of the client called from real mode returned
    {
        if (!dpmi.depth) return CBRET_NONE;
        DpmiFrame &f = dpmi.frames[--dpmi.depth];
        const Bit32u eax = reg_eax, ebx = reg_ebx, ecx = reg_ecx, edx = reg_edx, esi = reg_esi, edi = reg_edi, ebp = reg_ebp;
        const Bit32u flags = reg_flags;
        DpmiEnterRm();
        DpmiCurrent().rm_sp = f.rm_sp;
        reg_eax = eax; reg_ebx = ebx; reg_ecx = ecx; reg_edx = edx; reg_esi = esi; reg_edi = edi; reg_ebp = ebp;
        DpmiRmSeg(ds, f.r_ds); DpmiRmSeg(es, f.r_es); DpmiRmSeg(fs, f.r_fs); DpmiRmSeg(gs, f.r_gs);
        DpmiRmSeg(ss, f.r_ss);
        reg_esp = f.r_sp;
        // The IRET of real mode takes the frame of the interrupt; the
        // flags of the result go into it for 23h and 24h.
        if (f.vector == 0x23 || f.vector == 0x24)
            real_writew(SegValue(ss), reg_sp + 4, (Bit16u)((real_readw(SegValue(ss), reg_sp + 4) & ~FLAG_CF) | (flags & FLAG_CF)));
        DpmiLoadCs(dpmi.rm_stubs);
        reg_eip = RmIret * 4;
        return CBRET_NONE;
    }
    case DpmiRawPm: // the raw switch to real mode
    {
        const Bit16u new_ds = reg_ax, new_es = reg_cx, new_ss = reg_dx, new_cs = reg_si;
        const Bit32u new_sp = reg_bx, new_ip = wide ? reg_edi : reg_di;
        DpmiEnterRm();
        DpmiRmSeg(ds, new_ds); DpmiRmSeg(es, new_es); DpmiRmSeg(fs, 0); DpmiRmSeg(gs, 0);
        DpmiRmSeg(ss, new_ss);
        reg_esp = new_sp & 0xffff;
        DpmiLoadCs(new_cs);
        reg_eip = new_ip & 0xffff;
        return CBRET_NONE;
    }
    default: return CBRET_NONE;
    }
}

// --------------------------------------------------------- the RM entries
// A real-mode interrupt the client's handler takes: real mode as it is
// stays in a frame, the handler runs on the locked stack and returns with
// IRET to the host.
void DpmiRmToPm(Bit8u kind, Bit16u sel, Bit32u off, Bit8u vector)
{
    DpmiClient &c = DpmiCurrent();
    const bool wide = c.bits32 != 0;
    DpmiFrame &f = DpmiPushFrame(kind);
    f.r_ds = SegValue(ds); f.r_es = SegValue(es); f.r_fs = SegValue(fs); f.r_gs = SegValue(gs);
    f.r_ss = SegValue(ss); f.r_sp = reg_sp; f.r_flags = (Bit16u)reg_flags;
    f.rm_sp = c.rm_sp;
    f.vector = vector;
    if (SegValue(ss) == c.host_data && reg_sp < c.rm_sp) c.rm_sp = (Bit16u)(reg_sp & ~1u);
    const Bit32u flags = reg_flags;
    DpmiEnterPm();
    const Bit16u locked = DpmiLockedStack(wide);
    DpmiLoad(ss, locked);
    // Below a locked stack already in use by a frame further down.
    Bit32u esp = DpmiLockedTop;
    for (unsigned i = 0; i + 1 < dpmi.depth; ++i)
        if (dpmi.frames[i].locked_esp && dpmi.frames[i].locked_esp < esp) esp = dpmi.frames[i].locked_esp;
    reg_esp = esp - 0x20;
    f.locked_esp = reg_esp;
    DpmiLoad(ds, c.sel_ds); DpmiLoad(es, c.sel_ds); DpmiLoad(fs, 0); DpmiLoad(gs, 0);
    DpmiPush((flags & ~(FLAG_IF | FLAG_TF | FLAG_NT)) | DpmiFlagIopl, wide);
    DpmiPush(DpmiSelCode, wide);
    DpmiPush(kind == FrRmCallback ? DpmiCbReturn : DpmiIrqReturn, wide);
    DpmiLoadCs(sel);
    reg_eip = off;
    reg_flags &= ~(FLAG_IF | FLAG_TF);
}

Bitu DpmiRmEntry()
{
    if (SegValue(cs) != dpmi.rm_stubs) return CBRET_NONE;
    const unsigned index = (reg_ip - 4) / 4;
    if (DpmiTracing())
        fprintf(stderr, "DPMI rm entry %u eax=%08x flags=%04x ss:sp=%04x:%04x depth=%u\n", index, (unsigned)reg_eax,
                (unsigned)reg_flags, (unsigned)SegValue(ss), (unsigned)reg_sp, (unsigned)dpmi.depth);
    switch (index)
    {
    case RmSwitch: DpmiSwitch(); return CBRET_NONE;
    case RmReflect: case RmInt21: case RmTranslate: case RmXlat:
    {
        if (!dpmi.depth) return CBRET_NONE;
        DpmiFrame &f = dpmi.frames[dpmi.depth - 1];
        if (f.kind == FrTranslate) { DpmiTranslated(f); return CBRET_NONE; }
        if (f.kind == FrInt21) { DpmiInt21Done(f); return CBRET_NONE; }
        if (f.kind == FrXlat) { DpmiXlatDone(f); return CBRET_NONE; }
        if (f.kind != FrReflect) return CBRET_NONE;
        // A reflected interrupt is back: protected mode goes on after it.
        const Bit32u flags = reg_flags;
        DpmiCurrent().rm_sp = f.rm_sp;
        DpmiRestorePm(f, flags);
        --dpmi.depth;
        return CBRET_NONE;
    }
    case RmRaw: // the raw switch to protected mode
    {
        if (!dpmi.current) return CBRET_NONE;
        const Bit16u new_ds = reg_ax, new_es = reg_cx, new_ss = reg_dx, new_cs = reg_si;
        const Bit32u new_esp = DpmiWide() ? reg_ebx : reg_bx, new_eip = DpmiWide() ? reg_edi : reg_di;
        DpmiEnterPm();
        DpmiLoad(ds, new_ds); DpmiLoad(es, new_es); DpmiLoad(fs, 0); DpmiLoad(gs, 0);
        DpmiLoad(ss, new_ss);
        reg_esp = new_esp;
        DpmiLoadCs(new_cs);
        reg_eip = new_eip;
        return CBRET_NONE;
    }
    case RmMouse:
    {
        // The mouse driver calls the client's event handler; with none
        // (the client ended without taking it back) straight back.
        if (dpmi.current && DpmiCurrent().mouse_sel) { DpmiMouseCall(); return CBRET_NONE; }
        const Bit16u ip = DpmiRmPop(), cs_value = DpmiRmPop();
        DpmiLoadCs(cs_value);
        reg_eip = ip;
        return CBRET_NONE;
    }
    default: break;
    }
    if (!dpmi.current) return CBRET_NONE;
    DpmiClient &c = DpmiCurrent();
    if (index >= RmCallbacks && index < RmCallbacks + RmCallbackCount)
    {
        // A real-mode callback: the registers into the client's structure,
        // DS:(E)SI the real-mode stack, ES:(E)DI the structure.
        const DpmiCallback &cb = c.callbacks[index - RmCallbacks];
        if (!cb.used) return CBRET_NONE;
        const PhysPt regs = DpmiPointer(cb.regs_sel, cb.regs_off);
        mem_writed(regs + 0x00, reg_edi); mem_writed(regs + 0x04, reg_esi); mem_writed(regs + 0x08, reg_ebp);
        mem_writed(regs + 0x0c, 0);
        mem_writed(regs + 0x10, reg_ebx); mem_writed(regs + 0x14, reg_edx); mem_writed(regs + 0x18, reg_ecx);
        mem_writed(regs + 0x1c, reg_eax);
        mem_writew(regs + 0x20, (Bit16u)reg_flags);
        mem_writew(regs + 0x22, SegValue(es)); mem_writew(regs + 0x24, SegValue(ds));
        mem_writew(regs + 0x26, SegValue(fs)); mem_writew(regs + 0x28, SegValue(gs));
        mem_writew(regs + 0x2a, reg_ip); mem_writew(regs + 0x2c, SegValue(cs));
        mem_writew(regs + 0x2e, reg_sp); mem_writew(regs + 0x30, SegValue(ss));
        const Bit16u rm_ss = SegValue(ss), rm_sp = reg_sp;
        DpmiSetBase(DpmiSelReserved, (Bit32u)rm_ss << 4);
        DpmiRmToPm(FrRmCallback, cb.proc_sel, cb.proc_off, 0);
        DpmiFrame &f = dpmi.frames[dpmi.depth - 1];
        f.data_sel = cb.regs_sel;
        f.data_off = cb.regs_off;
        DpmiLoad(ds, DpmiSelReserved);
        if (c.bits32) reg_esi = rm_sp; else reg_si = rm_sp;
        DpmiLoad(es, cb.regs_sel);
        if (c.bits32) reg_edi = cb.regs_off; else reg_di = (Bit16u)cb.regs_off;
        return CBRET_NONE;
    }
    if (index >= RmHooks && index < RmHooks + DpmiHookedCount)
    {
        const Bit8u vector = dpmi_hooked[index - RmHooks];
        if (!c.vec_sel[vector])
        {
            // Not taken any more: the vector before.
            const unsigned h = index - RmHooks;
            const RealPt before = DpmiRmBefore(h, RealMake(dpmi.rm_stubs, (Bit16u)((RmHooks + h) * 4)));
            DpmiLoadCs(RealSeg(before));
            reg_eip = RealOff(before);
            return CBRET_NONE;
        }
        DpmiRmToPm(FrRmIrq, c.vec_sel[vector], c.vec_off[vector], vector);
        return CBRET_NONE;
    }
    return CBRET_NONE;
}

// INT 2Fh AX=1687h in real mode: the host is there.
bool DpmiMultiplex()
{
    if (reg_ax != 0x1687 || !DBP_Neo98.dpmi) return false;
    if (!dpmi.cb_rm) return false;
    reg_ax = 0;
    reg_bx = 1;
    reg_cl = (Bit8u)DpmiProcessor();
    reg_dx = 0x005a;
    reg_si = 0x29;
    if (!dpmi.rm_stubs && !DpmiInit()) { reg_ax = 0x1687; return true; }
    SegSet16(es, dpmi.rm_stubs);
    reg_di = RmSwitch * 4;
    return true;
}

} // namespace

// Real mode's 0014h found the host's entry as the handler before: it answers
// the client's own selector and offset, which Windows gave the driver as they
// were (tools/dos_dpmi_api_fixture.asm, m0014_rm: 00BF:2126).
bool DBP_Neo98MouseOwner(Bit16u &segment, Bit16u &offset)
{
    if (!dpmi.current || segment != dpmi.rm_stubs || offset != RmMouse * 4) return false;
    // The host's own call for the client's 0014h takes the entry back itself.
    if (dpmi.depth && dpmi.frames[dpmi.depth - 1].kind == FrXlat) return false;
    const DpmiClient &c = DpmiCurrent();
    if (!c.mouse_sel) return false;
    segment = c.mouse_sel;
    offset = (Bit16u)c.mouse_off;
    return true;
}

// The callbacks of the host, set up when the machine starts.
static void DBP_Neo98DpmiInstall()
{
    memset(&dpmi, 0, sizeof dpmi);
    dpmi.limit_kb = DBP_Neo98.dpmi_kb;
    dpmi.cb_pm = (Bit16u)CALLBACK_Allocate();
    CALLBACK_Setup(dpmi.cb_pm, DpmiPmEntry, CB_RETF, "NEO98 DPMI protected mode");
    dpmi.cb_rm = (Bit16u)CALLBACK_Allocate();
    CALLBACK_Setup(dpmi.cb_rm, DpmiRmEntry, CB_RETF, "NEO98 DPMI real mode");
    DOS_DelMultiplexHandler(DpmiMultiplex);
    DOS_AddMultiplexHandler(DpmiMultiplex);
}

// Called by the patched DOS_Terminate with the PSP that ends.
// A packet driver's handles of the program go with it (neo98_packet.inc).
void DBP_Neo98DpmiTerminate(Bit16u psp)
{
    DpmiTerminated(psp);
    DBP_Neo98PacketTerminated(psp);
}

// A state of the machine holds the host as it is.
void DBP_Neo98DpmiSerialize(DBPArchive &ar)
{
    if (ar.mode == DBPArchive::MODE_ZERO) return;
    ar.SerializeBytes(&dpmi, sizeof dpmi);
}
