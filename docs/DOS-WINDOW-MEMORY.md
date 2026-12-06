# The memory of a DOS program in an MS-DOS window

What Windows 98 SE and Windows 95 OSR2 give a DOS program in their DOS
boxes, measured in both with the same programs: `tools/dos_memory_fixture.c`
starts `tools/dos_dpmi_fixture.asm` without a PIF and with PIFs it writes
through PIFMGR (conventional memory 256, 512 and 640 KB, EMS 1024 KB and
none, XMS 2048 KB, 1024 KB and none, an environment of 1024 and 512 bytes,
DPMI 2048 and 1024 KB), and the program writes what it was given into
`C:\DPMI.OUT`. `tools/test_dos_memory_host.py` compares Neo98 with the
answers of Windows 98.

## Conventional memory

Windows ends the memory of the DOS box where the PIF says, counted from
the memory its MS-DOS keeps below a program: with 256 KB INT 12h answered
300 KB and the program's block (a .COM keeps 64 KB and gives the rest
back) ended at paragraph 4B00h; with 512 KB, 556 KB and 8B00h. So the end is
paragraph B00h plus the PIF's size (Windows 95: 1000h, 320 KB for 256).
Without a PIF, or with 640 KB, INT 12h says 640 KB and the block ends at
A000h. The largest free block left was 2DFBh paragraphs with 256 KB
(Windows 95: 2DFDh).

Neo98's machine ends its last free block of DOS at the same paragraph
(`conventional_top` of `tools/dosbox_pure_neo98.h`, the patch of
DOS_SetupMemory in `tools/build_dosbox_pure.py`) and INT 12h with it; the
rest of the 640 KB is a block of DOS. Before, the program was loaded higher
by `LOADFIX` and INT 12h said 640 KB. The machine's own DOS is smaller than
Windows', so the program loads lower and its block is somewhat larger. A
block without a limit ends at A000h, as Windows' does: the machine has no
upper memory blocks, as a DOS box of Windows without EMM386 has none
(`umb=false`). Before, the paragraph below 640 KB linked the upper memory
of DOSBox, and such a block ended at 9FFFh.

## XMS

The XMS driver of the DOS box is version 3.00, driver revision 35Fh, with
the HMA, which DOS has (allocating it answers 91h). With a PIF of 2048 KB
it reports 2048 KB free and as the largest block (function 08h, and 88h
with the highest address 30FFFFh), and gives one block of all of it; with
1024 KB, 1024 KB and 20FFFFh. XMS "None" leaves the driver there with
nothing to give (0 KB, the highest address 10FFFFh). With Auto Windows 98
reported 2048 KB as the largest block and 65535 KB in all (88h: 129756 KB).

Neo98's driver answers the same version, revision and HMA, limits its free
memory and its blocks to the PIF's size (`xms_kb`) and keeps the driver
with nothing for None; Auto gives what the machine has. Before, the
machine's memory was the PIF's size rounded up to megabytes with one more,
2624 KB free for 2048, and None had no driver.

## The environment

The environment of a program in a DOS box of Windows 98 has TMP, TEMP,
PROMPT, winbootdir, PATH, COMSPEC and windir in this order
(TMP=C:\WINDOWS\TEMP, PROMPT=$p$g, PATH=C:\WINDOWS;C:\WINDOWS\COMMAND,
COMSPEC=C:\WINDOWS\COMMAND.COM, winbootdir and windir C:\WINDOWS). The
program's block of it is as large as its strings with their two zeros,
the word before the name and the name: 160 bytes of strings and
C:\MEMPLAIN.COM made 192. A PIF that sets the environment's size has the
program started by COMMAND.COM, which adds CMDLINE with the command line
(CMDLINE=C:\MEMLOW.COM D; 208 bytes then); that is also why the title of
such a window names the program after the PIF's title
(`docs/DOS-WINDOW-START.md`).

Neo98's shell starts with the session's variables in their order and
spelling (`docs/ENVIRONMENT.md`), COMSPEC and PATH as they are (before,
COMSPEC named the machine's own shell, Z:\COMMAND.COM, and PATH
ended with its drive Z:), and the Sound Blaster of its machine adds
BLASTER after them; a program's copy is as large as
MS-DOS makes it, and a program of such a PIF gets CMDLINE. Before, the
environment had COMSPEC, BLASTER and PATH and the program's copy at least
256 bytes.

## DPMI

Every DOS box has a DPMI host 0.9, Windows' VMM. INT 2Fh AX=1687h answers
AX=0, BX=1 (32-bit programs too), CL the processor, DX=005Ah, SI=29h
paragraphs for the host and the entry of the switch in ES:DI. Measured with
a client of 16 and one of 32 bits (`tools/dos_dpmi_fixture.asm`), the same
in Windows 95 and 98:

- **The switch.** A 16-bit client gets CS 0097h, DS and SS 008Fh, ES 009Fh
  (its PSP, limit FFh) and the environment's selector 00A7h in the PSP; a
  32-bit client 008Fh, 0087h, 0097h and 009Fh, its data selectors with the B
  bit. 0087h is the host's for a 16-bit client and 00AFh the host's in both;
  the first free selectors are 00B7h and 00BFh.
- **Descriptors.** 0000h-000Dh as the specification says; a new descriptor
  is data of ring 3 with base and limit 0; a limit above 1 MB must end in
  FFFh; freeing a descriptor twice succeeds; 0002h gives one selector per
  segment (0040h: base 400h, limit FFFFh); an alias of CS is data with its
  base and limit. A failing call leaves AX as it was.
- **DOS memory.** 0100h gives the segment and a selector with the block's
  limit (16 paragraphs: FFh); 0102h answers the segment; freeing a block
  twice fails; too much answers 8 and the largest block in BX.
- **Vectors and exceptions.** 0200h-0205h; the host's handlers are in its
  own code selector 003Bh; an exception handler is called with the frame
  of DPMI 0.9 (the return to the host, the error code, the faulting CS:IP,
  the flags, SS:SP), and an invalid opcode and a selector beyond the table
  came as exceptions 06h and 0Dh (error code FFFCh).
- **Translation.** 0300h-0302h with words of the client's stack copied, a
  host stack when SS:SP is zero; a real-mode callback (0303h) with the real
  mode registers in the structure and DS:(E)SI at the real-mode stack; 0305h
  a buffer of 24h bytes; 0306h the raw switch.
- **Memory.** 0500h, 0501h-0503h (Windows' linear addresses lie above
  80000000h, the handle the same number), the PIF's DPMI size the largest
  block (2048 KB: 200000h); 0600h, 0601h and 0604h (pages of 4 KB) succeed,
  0602h, 0603h, 0702h, 0703h fail; 0800h maps a physical address; 0900h-0902h
  the virtual interrupt flag; 0A00h fails for "MS-DOS"; 0B00h-0B03h are
  accepted; 0E00h answers 0034h.
- **In protected mode** INT 21h with pointers works as in real mode: a file
  named at DS:DX was created, 35h answers the vector of protected mode, 62h
  the PSP's selector, 09h prints; INT 10h and the timer reach the client.

Neo98's host (`tools/dosbox_pure_dpmi.inc`) gives the same answers, the
same selectors included. The client runs in ring 3 with selectors of an
LDT; the host's code, tables, locked stack and LDT lie in 80 KB of extended
memory of their own, its entries are callbacks of the core, and every
switch between the modes is made inside one of them and undone by the
entry the other mode returns to, so a saved state holds the host as it is.
Interrupts the client did not take go to the vectors of real mode;
hardware interrupts and INT 1Ch, 23h and 24h of real mode go to a handler
the client set; an exception without a handler goes to real mode (00h-05h,
07h) or ends the DOS box (below); INT 21h translates the functions of files,
directories, reads and writes of any size (in pieces through a buffer of
4 KB), the DTA, the vectors and the PSP, and the functions of the next
section. Addresses are physical ones (no paging), so 0501h gives addresses
in the machine's memory, and 0800h the address it was given.

What DOS extenders found, checked in the core alone by
`tools/test_dos_dpmi_client_native.py` (`tools/dos_dpmi_client_fixture.asm`,
a client of 16 and one of 32 bits); none of it was measured in Windows:

- 0300h-0302h answer only through the registers structure, as the
  specification says: every register of the client comes back as it was,
  AX the function. DJGPP's `__dpmi_int` leaves its frame through EBP right
  after INT 31h; while the host returned the registers of real mode, a
  DJGPP program ran into its startup again after its first DOS call and
  ended with exception 06h.
- 0501h gives blocks as long as there is memory (room for 4096, the PIF's
  64 MB in pieces of 16 KB). A heap grows in pieces: Watcom's runtime
  under DOS/4GW, PMODE/W and DOS32/A by 64 KB, DJGPP's sbrk one block for
  each; with room for 64 blocks malloc failed after 4 MB.
- A client that ends by INT 21h AH=4Ch in protected mode leaves no high
  words to real mode. A DOS/4GW program started after another one (WCC386
  twice, or WCL386 calling WCC386 and then WLINK) found the high word of
  the other's EBP, ran its kernel on a stack beyond its segment and ended
  with a general protection fault (exit code FFh). Windows gives a DPMI
  client its memory above 80000000h, so the same high words there would
  break the second program as well; that it did not is why the host is
  taken to leave none.

Open Watcom 1.9's compiler and linker (DOS/4GW) and one program linked
for DOS/4GW, PMODE/W, CauseWay and DOS32/A, and a DJGPP program (its
exceptions through signals, a real-mode callback, the timer through its
wrapper, 150 blocks of sbrk) ran with these; CauseWay took the VCPI of the
EMS driver, not the host (below).

Not served: watchpoints never fire; 0E01h keeps the coprocessor bits it is
given without emulating anything (Windows answers them in 0E00h the same).

The DPMI size of the PIF limits the host's blocks; Neo98's machine has the
XMS size, the DPMI size and two megabytes more, at most 64 MB, which is
also what it has when either is Auto: Windows' host gives Auto all the
computer has, so a DOS extender that asks for 32 MB gets them without a
PIF. Before, Auto counted 14 MB, and a box with both on Auto had a machine
of 16 MB. The Memory page lists sizes up to 16384 KB as Windows' does; a
larger size up to 65535 KB is typed into the box.

## What the host translates beyond files

Measured in Windows 98 SE with `tools/dos_dpmi_api_fixture.asm`, started
in its own MS-DOS windows by `tools/dos_dpmi_api_fixture.c`, as a client of
16 bits and one of 32 bits. Every pointer pointed into a block of extended
memory (0501h, at offset 9000h for the 16-bit client and 19000h for the
32-bit one), where the client's own segment has nothing of it, so that a
call reflected untranslated finds other bytes; the mouse handler was given
as a code selector one paragraph above the program's.
`tools/test_dos_dpmi_api_host.py` compares Neo98 with Windows' answers,
with those of the sections below (205 checks).

- **INT 21h.** Windows translated 29h (the name at DS:SI parsed into the FCB
  at ES:DI, SI moved past it), 3800h (the country's table), 44h with
  buffers (440Dh 0860h and 0866h filled the client's buffer), 5E00h, 60h,
  6501h and 6502h (the buffer filled; a pointer of real mode in it stays
  one), the FCB search 11h (into the client's DTA), and every function of
  the long file names (71xxh, below). 34h, 52h and 32h give the pointer
  of real mode back as a selector: a 16-bit client gets a selector of the
  segment with the offset of real mode (`00CF:0321` for the InDOS flag),
  a 32-bit one a selector of base 0 and the linear address (`00CF:0FB1`).
  Opening a file by FCB (0Fh) failed in protected mode where the same FCB
  opened in real mode: the other FCB functions are not translated.
- **EXEC (4Bh).** A 16-bit client's EXEC ran the child with its pointers
  below 1 MB or in extended memory alike: the command tail arrived, the two
  FCBs arrived blank (no drive, eleven spaces) where the client's were
  named, and the child got the parent's environment also when the block
  gave none (the PSP holds the environment's selector). A 32-bit client's
  EXEC made Windows' DOSMGR fault ("invalid page exception", the DOS box
  ended) with a block of 32-bit offsets and selectors and with one of a
  16-bit client alike. Neo98's host gives a 16-bit client the same and
  carries out a 32-bit client's EXEC with the block of 32-bit offsets.
- **INT 10h.** Only the palette and the DAC: 1002h, 1009h, 1012h and 1017h
  took and filled the client's buffer. 1130h leaves the client's ES as it
  was (BP is the offset of real mode); 13h, 1B00h, 1C01h, 1C02h, 4F00h and
  4F01h went to the BIOS untranslated: the buffer stayed as it was, the
  string of 1301h never reached the screen.
- **INT 33h.** 0016h filled the client's buffer (0009h and 0017h take one
  the same way); 000Ch, 0014h and 0018h pass ES:DX to the driver as they
  are: real mode's 0014h then answered the selector and offset the client
  gave (`00BF:2126`). For real mouse events (QEMU's PS/2 mouse; moves of
  `SetCursorPos` gave the DOS box none) Windows called the handler in
  protected mode, three times in the test, with the driver's registers, the
  client's DS and a far return to the host's code selector 003Bh (a 32-bit
  return for a 32-bit client). Neo98's host gives the driver an entry of
  its own and calls the handler the same way; real mode's 0014h answers
  the client's selector and offset where the driver has that entry, as
  Windows'. 0018h keeps the client's selector and offset as they are, and
  0019h gives them back; 0024h says version 8.30 (DOSBox's driver: 8.05).

Neo98's host translates the same functions through its buffer of real mode
(`DpmiXlat`); a call of DOS that fails copies nothing back.

## DOS's own answers

Measured in Windows 98 SE in real mode (`tools/dos_dpmi_api_fixture.asm`,
"R"), the same as in protected mode where both were measured. Neo98's DOS
gives the same (`DBP_Neo98Dos21` of `tools/dosbox_pure_files.inc`, the
driver of the mouse in `tools/build_dosbox_pure.py`); what it answered
before is in brackets.

- **The version.** 3000h answers 0A07h, MS-DOS 7.10, with BX FF00h; 3306h
  BX 0A07h and DX 1000h (5.00 before).
- **Country information.** 6501h, 6502h and 6504h-6507h leave AX the code
  page, 437 (AX as it was); 6503h fails with AX 1 and 6520h leaves AL the
  character in capitals (6541h for 'a'); 6523h answers 1 for 'Y', 0 for
  'N', 2 for neither (DOSBox's DOS stopped the whole machine for 6523h and
  any other unknown subfunction, which fail with AX 1 now). 6601h answers
  437 twice.
- **The machine's name.** 5E00h answers AX 0, CX 0 (no name) and 15
  spaces with a zero (failed).
- **IOCTL.** 4409h of a drive answers AX 0 and DX 0840h (0300h, 0802h);
  440Dh 0866h leaves AX 440Dh and gives the volume's serial number and
  label, as the Windows side has them, and "FAT32" (AX 0, 1234h, no label
  and "FAT16"); 440Dh 0860h and 4860h give the BPB of FAT32 Windows 98
  formats such a medium with: 512 bytes a sector, 8 a cluster, 32
  reserved, two FATs, 63 sectors a track, 128 heads, 2048 hidden, the
  sectors of the volume and of a FAT from its size, 512 entries of the root
  in the old category and the fields of FAT32 in 4860h (only the first
  bytes before). 7303h gives the free space of FAT32 with AX 7303h (no answer).
- **Long file names.** 71A0h answers "FAT32" and AX 0200h ("FAT").
- **The mouse.** Alternate event handlers (0018h, 0019h): one for Shift
  (20h), one for Ctrl (40h), one for Alt (80h), a later one of the same key
  in its place, a mask without one of them or with all three refused with
  AX FFFFh; 0019h finds the handler of the key in CX and answers its mask
  in CX and its address in BX:DX (24h found 22h), or AX FFFFh and zeros; a
  reset keeps them; an event with that key down calls its handler where
  its mask takes the event (the driver had none).
  No handler is set when the box starts: 0014h answers 0000:0000
  (6362:0000).

## DPMI 1.0 and virtual memory

Of the functions of DPMI 1.0 Windows 98 answers 0702h and 0703h (paging
candidates, discarded pages) for pages of a block of the client and fails
them elsewhere, and 0E00h with the client's coprocessor bits of 0E01h
(0034h at first, 0037h after 0E01h with 3, 0035h with 1); 0401h, 0504h to
050Bh, 0700h, 0701h, 0801h, 0C00h, 0D00h to 0D03h, 000Eh, 000Fh, 0210h and
0211h fail with AX as it was. Neo98 answers the same.

0500h counts as a host with virtual memory: a block of 4 MB took 4 MB of
the largest block and 1024 of the free linear pages but no free pages,
also after its first megabyte was written; locking it (0600h) took its
pages from the free, the unlocked and the lockable pages (1026 of them),
and freed, everything was as before. The last three doublewords are -1.
Neo98's host keeps the pages its clients locked and answers by the same
rules (its blocks are in memory all the time, so nothing is ever paged).

## A client that ends otherwise

A client that ended by INT 21h AH=4Ch through 0300h in real mode, or after
the raw switch to real mode, was cleaned up as one that ends in protected
mode: its parent found its vectors back (a real-mode vector it set by 0201h
stays set), all of DOS memory free again, and a client started after it got
the same selectors with no descriptor left over. INT 20h and INT 21h
AH=00h in protected mode end a program by its code segment, which is no
PSP there: Windows 98 ended the whole DOS box with "This program has
performed an illegal operation and will be terminated" (an invalid
instruction, a general protection fault), and so did a general protection
fault without an exception handler. Neo98's machine ends the same way;
before, INT 20h and AH=00h hung the machine and a fault ended the program
with code FFh.

The box is WINOLDAP's dialog 5 of WINOA386.MOD, its title the program's,
"This program has performed an illegal operation and will be terminated."
and "  Quit all programs, and then restart your computer." (strings 299 and
300) above its help text, OK and Details>>. It is owned by the window of
the DOS box, which stays as it is, disabled, and stands where the template
puts it, 32 by 32 dialog units from the window's client area (52 and 75
pixels from the window at 22,22). Details>> makes it 256 pixels high
instead of 171 (down to control 11 of the template) and stays: the reason
(string 306 "The program tried to execute an invalid instruction.", 307
an invalid page, 308 "The program encountered a general protection
exception.", 309 another), the fault location and "None" for the
interrupts in service; the line of the faulting component stays empty
(Windows filled it only for a fault of its own DOSMGR). The place: after
INT 21h AH=00h the return address of the INT 21h with a general protection
fault, after INT 20h an invalid instruction where DOS went on at the
address of termination of the "PSP" the code selector names, after a
fault the faulting instruction. OK closes the box and the window. Neo98
shows the same box from the module of the drive (`DosVmIllegalBox` in
`src/x86_dos_vm.cpp`); before, the window closed without one.

## EMS

Without EMM386 in CONFIG.SYS, Windows 98 SE gives a DOS box no EMS at all
(no EMMXXXX0, also with a PIF that asks for 1024 KB). With
`DEVICE=C:\WINDOWS\EMM386.EXE RAM` its EMS is version 4.0 with the page
frame at D800h (in QEMU; the first free 64 KB), 1024 pages (16 MB) free for
Auto and 64 pages in all and free for a PIF of 1024 KB. Neo98's machine
has EMS like the box with EMM386 (its frame at E000h) and limits it the
same way: the PIF's size, and for Auto at most 1024 pages free (DOSBox
gave all the machine's memory and ignored the PIF). The details of EMS 4.0
differ (KNOWN-GAPS.md): Windows lists 28 mappable pages (24 of
conventional memory) where Neo98 lists the 4 of the frame, has 15
alternate map register sets (5Bh), saves 58h bytes for a map (4E03h) and 11
for one page (4F02h), allows 255 handles, answers 5Ch and 5D00h, and gives
no data for the IOCTL read of EMMXXXX0; Neo98's driver answers as DOSBox's.
Of the programs of the drive DEBUG.EXE asks for two of these (its XS
command: 5402h, the handles, and 5800h, the mappable pages); answering 28
pages would need DOSBox's driver to map pages into conventional memory.
A program that asked for VCPI (INT 67h DE00h) made Windows offer to run it
in MS-DOS mode. Neo98's machine answers VCPI with DOSBox's EMS driver (KNOWN-GAPS.md):
CauseWay uses it there instead of the DPMI host.

## Long file names

A DOS box of Windows 98 has the long file names of INT 21h AX=71xxh, in
real mode and translated in protected mode: on the drive of the test
71A0h answered flags 4006h, 255 and 260 and "FAT32"; 7139h, 716Ch (created,
action 2), 714Eh found "A Long File Name.text" with "ALONGF~1.TEX", 7160h
gave `C:\LONGFO~1\ALONGF~1.TEX`, `C:\Long Folder Name\A Long File Name.text`
and for CL=0 `C:\LONG FOLDER NAME\A Long File Name.text` (the folders in
capitals, the name as written); 71A7h turned 1 January 2000 0:00 UTC into
1:00 local time.

Neo98's DOS answers them on every drive of the session: on the drives the
host keeps (C: with its own folder above the Windows tree,
`tools/dosbox_pure_files.inc`) a long name
is resolved by the host's volume one component at a time, the call is
carried out with the 8.3 path, and a new name (7139h, 716Ch, 7156h) is made
with its long name, the volume giving it its alias. On a drive DOSBox keeps itself, a
host directory (D: and the others, and C: without a folder of its own), the
long names are the names of the host's files and the 8.3 names the ones
its drive gives them: a long name is found by a search of DOS in its
directory, and a new name (7139h, 716Ch, 7156h) is made under its long
name and then used by the 8.3 name the drive gave it (`LfnListed`); D: gave
the same answers as C: in real mode ("lfnC", "lfnD"; before, 71xxh
answered 7100h there). AX after a call is what Windows left (3900h, 4100h,
5600h, 6000h, the attributes for 7143h). Searches (714Eh) have handles
that count on, one more for each search, none used again after 71A1h
ended it (Windows 98: 029Ah, 029Bh, 029Ch, then 029Dh with 029Bh ended; a
box's first was between 0262h and 02A1h, Neo98's is 0262h; before, the
handles were 1 and up and used again); a saved state keeps the searches.
Not served: 71A8h and 71AAh.
