# The clipboard for DOS programs

WINOLDAP, the part of Windows 95 and 98 that runs an MS-DOS program in a
window, gives DOS programs the Windows clipboard through INT 2Fh with
AH=17h. A program that knows Windows (an editor, a terminal) copies and
pastes text this way. What the functions answer was measured in Windows 95
OSR2 and Windows 98 SE with `tools/dos_clipboard_fixture.c` and the DOS
program `tools/dos_clipboard_fixture.asm`: the Windows program puts a text on
the clipboard, starts the DOS program, which calls every function and writes
the answers down, and reads what the DOS program left on the clipboard. The
two versions answer alike:

| AX | Function | Answer |
| --- | --- | --- |
| 1700h | version | AX=0002h (2.00); AX=1700h would say there is none |
| 1701h | open | AX=1; a second open of the program answers 1 as well |
| 1702h | empty | AX=1 |
| 1703h | set data: DX the format, ES:BX the data, SI:CX its size | AX=1; AX=0 when the clipboard is not open |
| 1704h | the size of format DX | DX:AX; 0 without that format, and 0 when the clipboard is not open |
| 1705h | the data of format DX to ES:BX | AX=1 and the whole block; AX=0 and nothing when the clipboard is not open |
| 1708h | close | AX=1; AX=0 when it is not open |
| 1709h | compact | DX:AX=00FF0000h |
| 170Ah | GetDeviceCaps of the display, the index in DX | AX: 1 for TECHNOLOGY (2), 640 and 480 for HORZRES and VERTRES (8, 10), 1 for PLANES (14) |

- A size is the size of the block in the global heap of Windows, a multiple
  of 32 bytes: a text of 14 bytes with its zero has 0020h. 1705h copies the
  whole block, so the bytes after the text come with it.
- The data is the clipboard's as USER gives it: CF_OEMTEXT made of a
  CF_TEXT a Windows program set, CF_TEXT made of the CF_OEMTEXT a DOS
  program set, with the tables of the keyboard driver (the ANSI bytes E4h
  F6h FCh DFh 20h A7h 80h of the Windows program, a, o and u with
  diaeresis, sharp s, a space, the section sign and the euro sign, come to
  the DOS program as 84h 94h 81h E1h 20h 15h 80h in CF_OEMTEXT; a box line
  C4h CDh of the DOS program is "--" in CF_TEXT).
- The formats after the DOS program set CF_OEMTEXT: CF_OEMTEXT and CF_TEXT;
  after it set CF_TEXT: CF_TEXT, CF_LOCALE and CF_OEMTEXT.
- After open, empty and close the clipboard is empty.

## In Neo98

The DOS machine (`tools/dosbox_pure_clipboard.inc`, a handler of INT 2Fh in
the patched core) answers 1700h itself and hands every other call to the
window of the DOS program (`src/x86_dos_vm.cpp`, `DosVmClipboardCall`), which
makes it with USER's clipboard functions in the window's name, as WINOLDAP
does: OpenClipboard at 1701h, kept open until 1708h, EmptyClipboard,
SetClipboardData with a block of GMEM_MOVEABLE | GMEM_DDESHARE,
GetClipboardData and GlobalSize, GetDeviceCaps of the screen. The program
waits for the answer while the machine goes on (`clip_request` and
`clip_answered` of `tools/dosbox_pure_neo98.h`); the data of 1703h and 1705h
goes through a buffer of a megabyte the host gives the machine. Neo98's
GlobalSize is the size asked for, so the window rounds it up to 32 and
fills the rest of the block with zeros. A clipboard the program left open
is closed at its end. Before, Neo98 answered none of these functions.

Compact is KERNEL's GlobalCompact with SI:CX in WINOLDAP: the largest
free block of the global heap, at most KRNL386's limit of a block,
00FF0000h, which is what Windows answers with memory to spare. Neo98
answers its own GlobalCompact the same way (before, the constant whatever
its memory). The display of the device capabilities is Neo98's (its
colours and bits of a pixel).

INT 2Fh AX=1600h, which asks whether Windows runs and which version, stays
unanswered: games and other programs that refuse to run in a DOS box of
Windows (or that change what they do there) keep running as in plain DOS,
which is what Neo98's DOS machine is. The clipboard functions are asked for
only by programs that want to use them.

`tools/test_dos_clipboard_host.py` compares the answers, the bytes and the
formats with Windows (59 checks), and the end of a paste
([DOS-WINDOW-PASTE.md](DOS-WINDOW-PASTE.md)).
