# Interrupts of 16-bit Windows programs

A 16-bit Windows program calls DOS, the BIOS and the DPMI host directly:
`INT 21h` (or KERNEL's `DOS3Call`, the same DOS), `INT 1Ah` for the clock,
`INT 2Fh` for the multiplex interrupt and MSCDEX, `INT 31h` for DPMI.
Windows 98 answers them in protected mode through KRNL386, its DOS extender
and the virtual machine manager. Neo98 answers them in `src/ne_loader.cpp`
(`Win16Interrupt`, `Win16DosCall`, the file functions) and
`src/win16_dos.cpp` (the rest), MSCDEX in `src/x86_mscdex.cpp`.

## Measured

`tools/dos_interrupts_win16_fixture.asm` (INTS16.EXE) raises every case and
writes one line each: the registers it names, the carry flag, and bytes of
the buffer or the far pointer it answered. It ran in Windows 98 SE under
QEMU on 30 November 2026, in three boots with the file `C:\INTS16.SKP`
leaving out cases: two calls hang or stop Windows itself (below), so the
second and third boots began where the one before had stopped.
`tools/test_dos_interrupts_win16_host.py` runs the program in Neo98 the
same three ways and compares 514 lines: 478 are the same, 13 are values of
the machine (handles of searches, the sizes of the disk, the clock), 23 are
known differences, each with its reason in the test and the gaps in
[KNOWN-GAPS.md](KNOWN-GAPS.md).

Two calls of the documented set are not usable from a Windows program:

- `INT 21h 5E03h` (the printer setup of the network, BX 0) ended Windows 98
  SE with a fatal exception 0E in IFSMGR.
- The FCB functions other than the searches (11h, 12h): Windows does not
  translate the block's pointer in protected mode. Create (16h) answered FFh,
  the sequential write (15h) 01h, and a close (10h) of the block hung the
  machine; the label of a drive cannot be made, renamed or deleted this way.
  Neo98 answers them as a block that names nothing: FFh for open, close,
  create, delete, rename and the size, 01h for the reads and writes.

## INT 21h

Every function of DOS 7.10 a Windows program can reach is answered; what is
not obvious from the DOS documentation, as Windows 98 SE answered it:

- **Version and flags.** 3000h: 0A07h, BX FF00h, CX 0; 3001h BX 0; 3306h BX
  0A07h, DX 1000h; 3302h answers the old extended break flag; 33FFh and 37h
  leave AX (37h: DL '/' for 00h, FFh for 02h); 2Eh and 54h keep the verify
  flag; 0Eh answers 26 drives (LASTDRIVE, the byte of SysVars 52h shows).
- **Without a job.** 18h, 1Dh, 1Eh, 20h, 61h, 6Bh, 6Dh to 6Fh leave AX; so do
  74h and above (EAh, the NetWare shell, as well); 72h answers carry and AX
  7200h; 7000h answers 3Ah.
- **The console.** Standard input is CON of the system VM, which never gets
  a key: 0Bh AL 0, 06h with DL FFh ZF and AL 0, 01h/07h/08h the character
  1Ah of a file at its end (not measured: Windows would wait for a key that
  never comes). 02h answers the character in AL, 09h AL 0.
- **Disks.** 1Bh and 1Ch answer the clamped figures of FAT32 (C: 64 sectors
  a cluster, 512 bytes a sector), FFh for a drive that is not there; 1Fh and
  32h answer FFh for a FAT32 drive, and every drive of Neo98 is FAT32 to DOS
  (`Win16DosDrivesFat32`); 36h, 7302h (the extended block, 3Dh bytes, 18h
  for a buffer too small), 7303h (FFFFh for a drive that is not there),
  7300h (AX and CX 0600h). 69h gives the serial number, the label and
  "FAT32"; 440Dh 0866h the same; 4409h DX 0840h; 440Eh and 440Fh AX 0;
  4411h says 0866h is carried. Absolute sectors (7305h) answer 0207h: the
  drives here have none.
- **Names.** 60h makes the name without looking at the disk: capitals, every
  component cut to eight and three letters at its first dot (`Long Name
  File.text` is `LONG NAM.TEX`), `*` filled with `?`, `C:/CON` for a device,
  3 for a drive that is not there. 29h parses into an FCB as DOS does (SI
  past the name, FFh for a drive that is not there, the fields kept that AL
  says).
- **Handles.** A task has 20 (46h to 20 answers 6); 4400h of a file gives the
  drive and 40h until the handle wrote (0042h, then 0002h), of CON 80D3h and
  of PRN A0C0h, in AX as well; 4401h of a file is refused with 1; 440Ah
  answers the drive's word in DX; 4406h and 4407h the input and output
  state; 42h takes a position before the start (16 back from 10 is
  FFFF:FFFAh) and refuses an origin above 2 with 1; 57h 04h to 07h the last
  access and the creation; 67h is refused with 8 (KERNEL's SetHandleCount
  is the way); 6Ch with its actions (1, 2, 3 in CX; 50h for a file that is
  there, 0Ch for access 7, 1 for action 0, CX 0 then).
- **AX after success.** 3Bh, 47h, 4Eh and 4Fh answer 0; 47h gives the short
  form of the directory.
- **Memory.** 48h gives a fixed block of the global heap above the first
  megabyte (its selector; 10h paragraphs have a limit of FFh), 4Ah resizes
  it, 49h frees it; 8 and a largest size when there is no room.
- **Programs.** 4B00h starts the program as LoadModule does (an INT 21h of
  the program goes through the port's handler of INT 21h, a gate, because
  WinExec waits); 4B01h and 4B03h of a program that is not there answer as
  4B00h. 50h sets the PSP 51h and 62h answer.
- **Country.** 38h writes 24 bytes (the date separated by '-', DOS's own
  table) and answers 1; 6501h to 6507h answer AX 437 (6501h's size word the
  bytes written less three, 1 for a country other than 001); 6520h to 6522h
  answer the last character in AL; A0h to A2h are refused with 1; 6601h 437
  twice, 6602h refused with 1; 6300h an empty table of lead bytes.
- **Not translated.** 5D0Ah takes its list from the real mode address the
  selector makes; Neo98 leaves the error as it is.
- **Long names (71xxh).** AX after success is the short function's (7139h
  3900h, 7160h 6000h, 7143h 43xxh with AL the subfunction, 710Dh 0D00h, 71A0h
  0200h); 7143h BL 2 to 8 (the size on the disk, the three times); 714Eh,
  714Fh and 71A1h with their handles (2 when nothing matches, 12h at the
  end); 71A6h (7100h for a handle that is none); 71A7h both ways through the
  local time; 71A8h without a terminating zero; 71A9h refused with 1; 71AAh
  15 (no SUBST).

## INT 1Ah

00h the ticks of the day, and from the count 01h set; 02h and 04h the time
and date in BCD; 03h and 05h are taken (AX 0002h, the clock's status
register B) and leave the clock of the run alone; 06h sets the alarm (carry
when one is set), 07h cancels it (AX 0022h, 0002h without one). B101h is the
PCI BIOS 2.10 ("PCI " in EDX); no device is on its bus. Any other function:
carry, AX as it was.

## INT 2Fh

1600h 0A04h; 1680h and 1683h AL 0 (BX 1, the system VM); 1686h AX 0;
1100h AL FFh (the redirector of Windows); 1684h the entry of a VxD
(CONFIGMG and SHELL are Neo98's); 1687h is not answered in protected mode;
every other installation check leaves AX. MSCDEX (15xxh): 1500h sets AL to
FFh with the number and the first of the CD-ROM drives, 150Bh answers 1 for
one and BX ADADh, 150Ch version 2.95; the functions with a buffer at ES:BX
write nothing in protected mode (Windows does not translate them; MCICDA
reaches them through DPMI 0300h); 02h to 06h, 08h, 09h, 0Eh and 0Fh answer
15 for a drive that is not a CD-ROM, 1Eh and 15h for a drive without a
disc; any other function 1.

## INT 31h, DPMI

Windows 98's host is one of DPMI 0.9 (0400h: 0.90, BX 000Dh, CX 0104h, DX
0870h). A call that fails sets the carry and leaves AX as it was, except
the DOS memory functions, which answer DOS's errors. For a Windows program:

- descriptors: 0000h to 000Ch (any count, freeing a free selector succeeds,
  the null one fails), 0002h one selector per segment;
- DOS memory: 0100h fails with 8 (a Windows program uses GlobalDOSAlloc),
  0101h fails, 0102h with 7;
- vectors: 0200h/0201h the table of real mode, 0204h/0205h the vectors of
  protected mode (below), 0202h KERNEL's handlers, 0203h refused;
- 0300h for INT 21h, 1Ah and 2Fh (the flags come back 3002h), 0301h for
  DOS's case map routine, 0303h/0304h, 0305h (24h bytes), 0306h;
- memory: 0500h, 0501h to 0503h (blocks of the process), 0600h, 0601h,
  0700h, 0702h and 0703h taken, 0602h and 0603h refused, 0604h 4 KB;
- 0800h maps a physical address (the first megabyte is the machine's own,
  beyond it a block of zeros), 0801h refused;
- 0900h to 0902h the virtual interrupt flag; 0A00h refused; 0B00h to 0B03h
  watchpoints that never fire; 0E00h/0E01h (35h at first);
- everything else (DPMI 1.0's 000Eh, 000Fh, 0210h, 0401h, 0504h, 0C00h,
  0D00h...) carry, AX as it was.

## The vectors of protected mode

INT 21h 25h and DPMI 0205h set a vector; an `INT n` of the program then goes
to its handler as through the interrupt descriptor table (flags, CS and IP
on its stack). 35h and 0204h answer the program's handler or the port's, a
gate that does what INT n does without one and returns past the flags; a
handler that chains to the vector it found reaches it. KERNEL's `DOS3Call`
does not pass a handler of the program.

## Finding what is not carried

`NEO98_WIN16_REFUSED=1` lets a program go on past a call the port does not
carry, refused with carry and AX 1, and logs `WIN16 REFUSED ...`; without it
the program stops and names the call. A walk of the 16-bit programs of the
drive with it (File Manager, Program Manager, Help, Dialer, Control,
DEFRAG, DRVSPACE, ScanDisk, SYSEDIT, NETDDE, TWUNK_16, the installers of
Plus!, AT&T, Wonderland and Sierra, Windows' setup) met no refused
interrupt; Windows' own setup (W98SETUP.BIN) stops at its start at a real
mode routine of SETUPX that is not recognized (KNOWN-GAPS.md), and the
installers of AT&T and Wonderland jump to a selector of nothing as they do
without this change. The static view, the AH or AX loaded before each INT and
DOS3Call of the NE modules on the drive (not those Neo98 stands in for):
111 kinds of INT 21h call (66 functions), 34 of INT 2Fh, 18 of INT 31h and
INT 1Ah 00h; every one is answered.
