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
spelling (`docs/ENVIRONMENT.md`), its own shell in COMSPEC
(Z:\COMMAND.COM) and its drive Z: last in PATH, and the Sound Blaster of
its machine adds BLASTER after them; a program's copy is as large as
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
07h) or ends the program; INT 21h translates the functions of files,
directories, reads and writes of any size (in pieces through a buffer of
4 KB), the DTA, the vectors and the PSP. Addresses are physical ones (no
paging), so 0501h gives addresses in the machine's memory, and 0800h the
address it was given.

Not served: the functions of DPMI 1.0 beyond 0604h, 0E00h and 0E01h;
virtual memory (the functions answer as Windows does without doing
anything); watchpoints never fire; INT 21h functions with pointers other
than those of files and directories (4Bh EXEC, 44h IOCTL with buffers, the
long file names of 71xxh), INT 10h and INT 33h go to real mode untranslated;
a client that ends without INT 21h AH=4Ch in protected mode is cleaned up
when DOS ends its program.

The DPMI size of the PIF limits the host's blocks; Neo98's machine has the
XMS size, the DPMI size (14 MB for Auto) and two megabytes more.
