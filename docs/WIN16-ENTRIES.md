# Entries of the 16-bit system modules

The 16-bit KERNEL, USER, GDI, SHELL, KEYBOARD, MMSYSTEM and the others are
Neo98's own: each ordinal a 16-bit program calls is answered by the port,
and one it does not carry stops the run and names itself. This page lists
the entries added because Windows 98's own 16-bit programs and libraries
reach them (`src/win16_windows_entries.inc`); `docs/KNOWN-GAPS.md` lists
the ones still missing. Each follows the code of the original module, and
`tools/windows_entries_win16_fixture.asm` compares the answers with Windows
98 SE under QEMU (`tools/test_windows_entries_win16_host.py`); the third
set, `tools/windows_entries3_win16_fixture.asm` with its 32-bit driver
`tools/windows_entries3_fixture.c`, measured twice in Windows 98 SE on 29
November 2026, is `tools/test_windows_entries3_host.py`. The fourth,
`tools/windows_entries4_win16_fixture.asm` (ENT16.EXE) with
`tools/windows_entries4_fixture.c` (ENT32.EXE), measured in Windows 98 SE in
two boots on 29 and 30 November 2026 (the second for System Information's
report alone), is `tools/test_windows_entries4_host.py`: the entries of the
sections below from "GetCodeInfo" on, TOOLHELP's (WIN16-TOOLHELP.md) and a
32-bit program started by WinExec (PROGRAM-START-ERRORS.md).
The entries of the 16-bit MMSYSTEM have a page of their own,
[WIN16-MMSYSTEM.md](WIN16-MMSYSTEM.md), and so do the interrupts a 16-bit
program raises (DOS, the BIOS clock, MSCDEX, DPMI),
[WIN16-INTERRUPTS.md](WIN16-INTERRUPTS.md).

## Dropped files: SHELL.11, 12 and 13

Program Manager, the display properties (DESKCP16), MSVIDEO and the 16-bit
rich edit control take a drop with `DragQueryFile`, `DragQueryPoint` and
`DragFinish`. The handle is a global block that begins with the offset of
its names, either the 16-bit `DROPFILESTRUCT` (wSize 8, the point as two
words, fInNonClientArea) or the 32-bit `DROPFILES` (pFiles 20, the point as
two longs, fNC, fWide) a drop of a 32-bit program brings; SHELL.DLL reads
both.

- `DragQueryFile(h, 0FFFFh, ...)` answers the number of names.
- A name comes in its short form when the file exists (SHELL.DLL asks DOS
  for it, INT 21h 7160h), as it is otherwise:
  `C:\Program Files\Accessories\WORDPAD.EXE` gives
  `C:\PROGRA~1\ACCESS~1\WORDPAD.EXE`.
- The answer is the whole length of the name, also when the buffer cuts the
  copy (32 for a copy of 5 characters), and 0 past the last name, with the
  buffer left alone.
- `DragQueryPoint` writes the point and answers `TRUE` when the drop was in
  the client area.
- `DragFinish` frees the block.

A drop of another process arrives in a block of the receiving task. Windows
98 copies the drop a 32-bit program posts or sends to a 16-bit window into
a global block of the 16-bit side, which the window frees with
`DragFinish`, and frees the sender's handle (measured: `GlobalSize` of the
32-bit handle is 0 after `PostMessage` and `SendMessage`, `GlobalFlags`
8000h). The block holds the `DROPFILES` as it was (pFiles 14h, the point,
fNC, fWide), its size rounded up to 32 bytes; wide names stay wide, and
SHELL.DLL then reads their bytes as names ("C", ":", "C:\", ...). Here every
program is a process, also a 16-bit one: `PostMessage` and `SendMessage` of
`WM_DROPFILES` to a 16-bit window of another process carry the bytes of the
sender's block (32-bit or 16-bit) and free it; the receiving task makes the
block when it reads or is sent the message (`CarryDrop`,
`Win16CarriedDrop`). A name of the drop that is a file comes back whole with
its drive, as INT 21h 7160h gives it: "\\" is "C:\\".

The other way, a 16-bit program's drop to a 32-bit window of another
process, Windows 98 copies the 16-bit block byte for byte into a global
block of the 32-bit side of the same size (128 bytes for a block of 128)
and frees the 16-bit handle; the 32-bit window gets a 32-bit handle, and
SHELL32's `DragQueryFile` and `DragQueryPoint` read the 16-bit
`DROPFILESTRUCT` in it as well as a `DROPFILES` the 16-bit program built
(measured: posted, sent and outside the client area, the names and points
as given). Neo98 carries it the same way: the receiving process makes the
block when it reads or is sent the message (`Win32CarriedDrop`).

## SHELL.38 FindEnvironmentString

The far pointer of a variable's value in the DOS environment of the task,
null when there is none. The name is compared without regard to case;
SHELL.DLL copies at most 27h characters of each name, so a longer name is
never found. The drive tools (DSKMAINT.DLL) ask for it.

## Icons: SHELL.39 InternalExtractIcon, USER.372 GetInternalIconHeader

Program Manager takes the icons of a program with `InternalExtractIcon`: a
zero-filled fixed block of a word per icon asked for, filled with the icons
from the given index on as far as the file has them; with the index -1 the
first word is the number of icons the file holds (46 for PROGMAN.EXE).
`GetInternalIconHeader` copies the 12 bytes of an icon's header and answers
`TRUE`, or `FALSE` for an animated one ("anih").

## Monitors: USER.295 to 298

`MonitorFromPoint`, `MonitorFromRect`, `MonitorFromWindow` and
`GetMonitorInfo` of USER.EXE are the 32-bit functions with 16-bit handles:
USER.EXE names a monitor by the offset of its record (11A2h for the first)
and fills the 32-bit `MONITORINFO` (28h bytes) or `MONITORINFOEX` (48h, with
the device name) and nothing for another size. The display properties
(DESKCP16) and WINOLDAP ask for them.

## USER.828 SystemParametersInfo32, USER.831 TranslateCharsetInfo

`SystemParametersInfo32` takes the action as a long and the structures of
the 32-bit side (`SPI_GETWORKAREA` writes four longs); for
`SPI_SETMOUSESPEED` and the set actions from 1000h to 3FFFh pvParam is the
value. `TranslateCharsetInfo` fills the 32-bit `CHARSETINFO` from a
character set, a code page or a locale. DESKCP16 and the keyboard
properties (MAINCP16) call them. From a locale (`TCI_SRCLOCALE`) the
character set and code page are those of the default ANSI bit of the
locale's `LOCALE_FONTSIGNATURE` and fsCsb[0] is the locale's supported
code pages ([LOCALES.md](LOCALES.md)): Russian answers 204 and 1251, US
English 0, 1252 and 003F00FFh.

## SHELL.300 SHGetFileInfo

SYSDM's 16-bit side asks it. SHELL.DLL hands the call to SHELL32's
`SHGetFileInfoA` and narrows the `SHFILEINFO` (348 bytes): the icon as a
16-bit handle, iIcon a word, the attributes and both names. It does not look
at cbFileInfo (a cb of 10 still gets the name). The answer is SHELL32's:
TRUE, the system image list for `SHGFI_SYSICONINDEX`, 4004550h ("PE", 4.0)
for `SHGFI_EXETYPE` of NOTEPAD.EXE.

The type of a name whose extension has no type in the registry is SHELL32's
own text: "XYZ File" for `NOFILE.XYZ` (the extension in capitals) and "File"
for a name without an extension, with `SHGFI_USEFILEATTRIBUTES` or for a file
that is there. SHELL32 4.72 builds it from two strings of its resources
("%s File", "File") that it keeps in its shared data section, which every
process sees; it loads them once, when DefView first asks whether an
extension is to be hidden or the File Types page opens, and nothing else
loads them. Under Explorer the desktop's view has done that before any
program runs; without a shell (a test that starts one program alone) the
type of such a name is empty in Windows 98 as in Neo98, which runs the
original SHELL32 with its shared section. Measured in Windows 98 SE under
Explorer (`tools/shell_type_name_fixture.c`,
`tools/test_shell_type_name_host.py`, which runs the fixture under Explorer
and alone); in Neo98 the Type column of a folder window in Details shows
"QQQ File" for a file `A.QQQ` as well.

## SHELL.263 SH16To32DriveIoctl, SHELL.264 SH16To32Int2526

The drive tools (DSKMAINT.DLL) make their disk calls through these:
SH16To32DriveIoctl(drive from 0, function, buffer) is the generic IOCTL of
the drive (INT 21h 440Dh, BL the drive from 1, CX the function) through
VWIN32 and answers TRUE without carry; SH16To32Int2526(drive, 25 or 26,
buffer, count, sector) reads or writes absolute sectors (INT 21h 7305h)
and answers 0 or the error in AX. Measured in Windows 98 SE: C: answers
Get Drive Map Info (086Fh) with 10h 10h 03h 80h, no associated drive and
the start of its partition, Get Device Parameters and Get Media ID, and
reads its boot sector; a drive that is not there answers FALSE and 0207h.
The drives here are folders of the host without a block driver: only
086Fh succeeds (with no partition), every other function answers FALSE, and
absolute sectors 0207h.

## Below the drives: INT 13h, INT 25h and the memory of DOS

A virus scanner looks at the boot sectors and at the memory of DOS. The
Personal Edition of AntiVir 6 does both at every start and did not get through.

- **Memory.** AVEWIN32.DLL, a Win32 module, copies the first 640 KB with
  `PUSH CS`, `POP DS`, `REP MOVSB` from address 0 on. In Windows 98 the first
  megabyte is there in every process; a null pointer faults because of the
  flat data selector, not of the page. Neo98 maps nothing at 0 and makes such
  a copy itself (`Application::CopyLowMemory`), out of the first megabyte the
  16-bit side sees. Any other instruction that reads there through `CS` still
  faults.
- **Exception handlers.** KERNEL32 loads DS and ES with the flat selector of
  the stack before it calls the handlers of a thread, whatever the code had
  there. Neo98 left AntiVir's `CS` in them, and the first handler that wrote a
  variable faulted again.
- **Disks.** SYS_RW16.DLL asks INT 13h through DPMI 0300h. The drives of Neo98
  are folders without sectors: function 08h counts no disk, the others fail
  with 01h, and INT 25h and 26h with 0207h as SHELL.264 above. AntiVir says
  once that it cannot read the boot sector of C: and goes on.

Tests: `tools/test_win16_ordinals_host.py`,
`tools/test_kernel_exceptions_guest.py`.

## SHELL.400 SHFormatDrive

File Manager's Disk > Format Disk, and SHELL32's `SHFormatDrive` thunks to
it. SHELL.DLL asks DSKMAINT.DLL what the drive allows and shows its Format
dialog only for a drive it can format; otherwise the reason, under the
caption "Format" with `MB_ICONINFORMATION`, and the answer
`SHFMT_NOFORMAT` (-3). Measured: C: "Windows cannot format this drive
because it contains files in use by Windows." (string 10279), a drive that
is not there "This drive cannot be formatted." (10276). The drives here are
folders of the host: the drive of Windows answers as C:, every other one as
a drive that is not there. The dialog itself (dialog 401 of SHELL.DLL, for
a floppy) is not ported.

## GDI.175 EnumMetaFile, 176 PlayMetaFileRecord, 100 LineDDA, 308, 412, 493

OLECLI and RICHED enumerate 16-bit metafiles: the callback gets (hdc, the
handle table, the record in the metafile's own block, the number of
objects, lParam) for each record but the empty last one, and
`EnumMetaFile` answers 0 as soon as it does, 1 otherwise;
`PlayMetaFileRecord` plays a record with the table of 16-bit handles.
Measured with a pen, a rectangle, a line and a text colour: six records
(CreatePenIndirect, SelectObject, Rectangle, MoveTo, LineTo, SetTextColor),
one object, and the picture they play. `SelectObject`, `SetTextColor` and
`SetBkColor` of a 16-bit program now reach the metafile recorder; before,
a 16-bit metafile lost them. `LineDDA` (PKPD) calls the procedure (x, y,
lParam) for each point but the last. `GetOutlineTextMetrics` (RICHED)
answers the 16-bit `OUTLINETEXTMETRIC`: words where the 32-bit one has
longs, `otmsUnderscorePosition` before `otmsUnderscoreSize`, the strings
after 72h bytes (182 bytes for Arial), 0 for a font without outlines.
`IsDCCurrentPalette` (MSVIDEO) answers whether the DC holds the foreground
palette, `DeleteEnhMetaFile` (DDEML) of no handle 0.

## GDI.71, 173, 188, 365, 445, 490 to 506, 517, 607, 608, 615

The entries Windows 95 added to the 16-bit GDI beside the 32-bit ones, and
those USER.EXE and NetMeeting's NMASWIN.DLL call
(`src/win16_gdi_entries.cpp`, `tools/gdi_entries_win16_fixture.asm`,
`tools/test_gdi_entries_win16_host.py`). Each goes to GDI32's entry with
the 16-bit shapes translated; the GDI handles are one space on both sides.
The frames are those of GDI.EXE, whose metafile entries take their counts
as dwords:

- `EnumObjects` gets the objects of the native enumeration and calls the
  program's procedure for each on the stack of the task with the ten-byte
  `LOGPEN` or eight-byte `LOGBRUSH`, until it answers 0.
- `GetClipRgn(hdc)` answers a region of the context's clip (GDI its own
  handle), the same one for the same context, or 0 without a clip.
- `GetTextExtentEx(hdc, lpsz, cch, nMaxExtent, lpnFit, alpDx, wFlags)`
  answers the extent in DX:AX, the fit and the widths as words.
- `CreateDIBPatternBrush` takes the global block of the packed DIB.
- The enhanced metafiles: `CreateEnhMetaFile` with a `RECT` of words,
  `PolyBezier` and `PolyBezierTo` with points of words,
  `PlayEnhMetaFileRecord` with a handle table of words, the rest as GDI32.
- `GetPath` takes `POINTL`s: GDI.EXE checks eight bytes of them per point.
- Measured: `GetTextExtentEx` answers the extent of the characters that fit
  and the width of each (10, 8, 4, 4 for "Hell" in 30 pixels, not the
  running sums of the 32-bit entry), -1 is no limit;
  `GetEnhMetaFileHeader` copies the 88 bytes of the header of Windows 95
  and answers 88; `GetEnhMetaFilePaletteEntries` of a metafile without a
  palette answers -1; `PlayEnhMetaFileRecord` takes the handle table of
  GDI32, a dword a handle; `EnumObjects` of another type than pens and
  brushes answers 1 without a call; `GetObject` of the brush names the
  program's global block in lbHatch. The enhanced metafiles get words of
  this side for the native handles, which are wider.

The visible region, the state and the hook of a context (GDI.73, 98, 102,
105, 129 to 131, 179, 180, 190 to 192), which USER.EXE calls in Windows and
NetMeeting's NMASWIN.DLL imports, work on the context's system region
(`src/gdi.cpp`), as measured on a memory context of 64 by 32:
`InquireVisRgn` answers the region of the bitmap; `IntersectVisRect` (2, 3,
20, 12) answers 2, `ExcludeVisRect` 3, `OffsetVisRgn` (1, 1) 3 and leaves the
box (3, 4, 21, 13), which a fill through it keeps to; `RestoreVisRgn` after
`SaveVisRgn` brings the bitmap's back; `SelectVisRgn` takes a region and
answers 1; `GetDCState` answers a context holding the state and
`SetDCState` 1; `GetDCHook` of a memory context answers none, `SetDCHook`
keeps the procedure and its data (TRUE, FALSE without a procedure), and
`SetHookFlags` answers the flag before. GDI never calls the hook here;
`GetDCHook` answers the program's own procedure and data, where Windows
answers others (a wrapper of its own).

## COMMCTRL.16 CreateUpDownControl

DINDI.DLL makes its up-down with it: `CreateWindowEx` of the up-down class,
then `UDM_SETBUDDY`, `UDM_SETRANGE` and `UDM_SETPOS`, as COMCTL32's
function. The window is Neo98's up-down control; `GetClassName` of a
16-bit program names one a 16-bit module made "msctls_updown", the class of
COMMCTRL.DLL. The control now takes `UDS_ALIGNLEFT` and `UDS_ALIGNRIGHT`
([CONTROLS.md](CONTROLS.md)) and answers 0 to a message of its range it
does not know.

## COMMCTRL.3, 5, 7, 13 to 15 and the 16-bit list and tree views

The old entries of COMMCTRL.DLL, after its code
(`tools/commctrl_win16_fixture.asm`, `tools/test_commctrl_win16_host.py`):

- `CreateToolbar` (7) is the worker of `CreateToolbarEx` with
  `CCS_NODIVIDER` added, no sizes and the eight-byte `TBBUTTON` of Windows
  3.1 (iBitmap, idCommand, fsState, fsStyle, idsHelp).
- `DrawStatusText` (5) draws nothing without a text; otherwise the colours
  of the buttons (opaque where the device has the face colour itself, a
  brush otherwise), the edge of a pane (`SBT_POPOUT` raised, `SBT_NOBORDERS`
  none, the rectangle one border in instead) and up to three parts of the
  text split at tabs, left, centred and right, each `ExtTextOut` clipped to
  the rectangle and centred in its height.
- `ShowHideMenuCtl` (3) walks the pairs of `lpInfo` from the first on until
  a first word of zero; the first pair holds the menu in its second word,
  and a match on it (uFlags 0) puts the menu on the window or takes it off,
  any other shows or hides the control of the pair. The new state is the
  opposite of the item's check mark, which it sets in the menu and in the
  first popup of the system menu; when nothing matches, or the control is
  not there, the item is unchecked and the answer FALSE. A first pair whose
  first word is zero therefore ends every search but that of uFlags 0.
- `MakeDragList` (13), `LBItemFromPt` (14, the point by value) and
  `DrawInsert` (15) are Neo98's drag list of COMCTL32
  (`src/x86_listbox.cpp`); a parent of a 16-bit program gets the
  `DRAGLISTINFO` of four words behind a far pointer.

The list view and the tree view of the 16-bit COMMCTRL are Neo98's native
ones (`src/win16_common_controls.cpp`). A compare procedure of
`LVM_SORTITEMS` and `TVM_SORTCHILDRENCB` is called on the stack of the task,
as COMMCTRL calls it from the message, before the native control sorts by
the order it gave: a procedure of Microsoft C may take SS for its data
segment.

## KERNEL.700, 104 GetCodeInfo, 138 GetHeapSpaces, 47 GetModuleHandle, 167 GetExpWinVer

KERNEL.700 (COMPOBJ.DLL, 16-bit OLE 2): the first call of a thread gives it
a selector of 64 KB for the stack of a thunk and answers FFFFh, every later
one the caller's AX with bit 0 set (measured FFFFh, 1235h,
2223h). `GetCodeInfo` fills the `SEGINFO` of a procedure of a loaded
module from its segment table and answers the alignment shift (4 for
KERNEL, 5 for USER), not 1. A module of our side, or one of another
process's program, answers from its file, with its own handle in place of
the segment's: MSISYS.OCX of MSINFO32 lists a module in "16-bit Modules
Loaded" only when that handle is there. The segment's flags are those of
the file; KRNL386 keeps its own bits of a loaded segment there (C146h for
KERNEL's first, whose file says D40h). `GetExpWinVer` of a module of our
side answers its file's version, 4.03 for KERNEL as KRNL386's module
database has it.
`GetHeapSpaces` of USER and GDI answers a heap of F000h bytes with the free
share `GetFreeSystemResources` reports (Windows: EC0Fh with C564h free for
USER), which resource meters show; of a program's module DX FFFFh less the
place of its heap's header and AX the free bytes of the heap (each free
arena less ten) and the room its segment has to grow to 64 KB, as KRNL386
counts them (measured C78Eh of C7CFh). `GetModuleHandle` of an instance or
a segment (the high word zero) answers the module that owns it, as
`GetExePtr` does, and by name it finds the modules Windows 98 loads when it
starts (SOUND, COMM, VER, SHELL, COMMCTRL and COMMDLG besides KERNEL, USER,
GDI, MMSYSTEM and the drivers). The files of those modules are named as
KRNL386 names them: KRNL386.EXE, user.exe, gdi.exe, system.drv,
keyboard.drv, mouse.drv, mmsound.drv, comm.drv, mmsystem.dll.

## KERNEL's entries of its own components

Measured in Windows 98 SE and carried out as KRNL386's code does:

- 26 `GlobalFreeAll(owner)` frees every block of the owner, the task's own
  for zero; the segments of the modules and the resources stay. It answers
  FFFFh.
- 28 `GlobalMasterHandle` answers DX:AX, the handle and selector of a block
  that heads the global heap; its word at 4 is the number of blocks.
- 30 `WaitEvent` takes an event `PostEvent` left and answers 0; 31
  `PostEvent(hTask)` counts one at 6 of the task database and answers the
  task.
- 32 `SetPriority(hTask, delta)` moves the byte at 8 of the task database
  by the delta and keeps it within -32 and 15; the answer is the new
  priority sign-extended (1, -2, -100, 0, 100 and -15 from 0 answer 1,
  FFFFh, FFE0h, FFE0h, Fh, 0).
- 35 `GetTaskQueue` answers FFFFh for a task with a queue: Windows 98 keeps
  the queues on the 32-bit side.
- 66 `AllocResource(hInstance, hResInfo, dwSize)` gives a moveable block of
  the module of the resource's size or larger (32 bytes for a resource of
  ten, 128 for a size of 100); 168 `DirectResAlloc(hInstance, flags, size)`
  is `GlobalAlloc` for the module.
- 67 `SetResourceHandler(hInstance, lpType, lpLoadFunc)` answers the
  procedure before, KERNEL's `DefResourceHandler` (456) at first, and
  `LoadResource` of that type then calls the program's procedure with the
  block, the module and the resource, which may call `DefResourceHandler`
  for KERNEL's own load (measured: called once, the block of 32 bytes).
- 196 `SelectorAccessRights(selector, 0, 0)` answers the rights of LAR
  masked with D01Eh (12h a data segment, 1Ah a code segment); another
  operation sets those bits and answers 0.
- 201 `ReplaceInst` returns at once with AX as it was (three words).
- 311 `GetSetKernelDOSProc(lpProc)` answers the procedure before, KERNEL's
  `DOS3Call` at first. KRNL386 then makes its own DOS calls (`_lopen`) through
  the program's procedure; Neo98's do not go through it
  ([KNOWN-GAPS.md](KNOWN-GAPS.md)).

The task database has KRNL386's places for these: SS:SP at 2, the events at
6, the priority at 8, the flags at 16h, the PDB at 60h (Neo98 had the stack
pointer at 6, the events at 8 and the PDB at 2).

## KERNEL, the additions of Windows 95

KRNL386's tables give no names to the entries Windows 95 added. The modules
of the drive whose code runs in Neo98 import these, and they are carried
out as KRNL386 does: 434 `UnicodeToAnsi` (NMASWIN of NetMeeting), 439 and
440 `_EnterSysLevel` and `_LeaveSysLevel`, 448 the count of a lock the
thread holds, 449 `GetpWin16Lock` (DDRAW16, TSP3216S of TAPI), 472
`MapHInstLS`, 480 and 481 `_EnterWin16Lock` and `_LeaveWin16Lock`, 488
`GetModuleHandle32` (NMASWIN; KERNEL32 answers BFF70000h), 484 and 485
`SetProcessDword` and `GetProcessDword` (PSCRIPT.DRV, NMASWIN), 475
`GetTEBSelectorFS`, 613 and 614, a row of selectors for a flat block and
its end (AVICAP, VIDX16, DMUSIC16). One 16-bit thread runs a process here,
so a lock of a subsystem is always free to take; its count and owner are
kept as KRNL386 keeps them. 462 `GetCurrentThreadId`, 471
`GetCurrentProcessId` and 491 `RegisterServiceProcess` were carried before.
The other additions are imported only by modules Neo98 replaces (USER.EXE,
GDI.EXE, MMSYSTEM.DLL, COMMDLG.DLL: 362, 435, 441, 442, 444 to 447, 450,
451, 457 to 460, 463 to 466, 473, 474, 476, 479, 482, 483, 487, 490, 495,
501, 533 to 537, 542, 561, 562, 566, 568, 600 to 602, 604, 605, 610, 612,
615 to 621, 623 to 625, 653) or whose code does not run here: SYSTHUNK.DLL
(365, 531, 532, 540, 541, 607, 608, 611), WIN32S16.DLL of Win32s (493,
494), WINOA386.MOD (467 to 470, 477, 478, 492: the MS-DOS window is
Neo98's own). 630 is imported by PKPD.DLL of Pen Windows as well and is not
carried ([KNOWN-GAPS.md](KNOWN-GAPS.md)); the rest of the additions is
imported by nothing on the drive.

## KEYBOARD.132 GetKBCodePage

The code page of the keyboard driver, the OEM code page (437 on the
English Windows). DDEML asks for it.

## KEYBOARD, the driver's entries

As KEYBOARD.DRV of Windows 98 answers them (measured with the US layout):
`Inquire` (1) and `InquireEx(1, ...)` (9) fill a KBINFO of six bytes, no
ranges of keys and a state of 4 bytes, and answer 6; `ToAscii` (4) and
`ToAsciiEx` (10) translate with the thread's layout or the one given;
`VkKeyScanEx` (11) and `MapVirtualKeyEx` (12) answer FFFFh and 0 for a
layout of zero; `OemKeyScan` (128) answers the scan code with the shift
state in twos in DX (2 Shift, 4 Ctrl: 2001Eh for "A", 4001Eh for 01h);
`GetKeyboardType` (130) 4, 0 and 12; `EnableKBSysReq` (136) keeps two flag
bits and answers them, 2 at first; `GetTableSeg` (126) the segment of the
driver's tables; `GetBiosKeyProc` (137) a far procedure; `Enable` (2),
`Disable` (3), `NewTable` (127), `NewTableEx` (13) and
`ScreenSwitchEnable` (100) take their arguments and leave the host's
keyboard as it is.

## USER's entries of the Windows 95 and 98 kind

Measured in Windows 98 SE: `QuerySendMessage` (184) answers TRUE and the
`MSG` of the message the task carries out for another task's
`SendMessage`, and 0 outside of one with the `MSG` untouched; `LockInput`
(226) answers TRUE; `SetSystemMenu` (280) sets the system menu;
`keybd_event` (289) and `mouse_event` (299) take their registers as the
drivers call them (AL the key, AH 80h a release, BL the scan code; AX the
flags, BX and CX the move, DX the wheel, SI:DI the extra word);
`EnumDisplayMonitors` (317) calls back once per monitor with its
rectangle; `CopyCursor` (369), `SetMenuInfo` and `GetMenuInfo` (392, 393,
the 32-bit `MENUINFO`), `TrackMouseEvent` (396, a 16-bit structure of 0Eh
bytes), `CreateCursorIconIndirect` (408), `GetIconID` (455),
`LoadIconHandler` (456), `DestroyIcon32` (610), `ChangeDisplaySettingsEx`
(622), `BlockInput` (670, FALSE), `SendInput` (671, `INPUT` of 1Ch bytes,
nothing for another size), `GetWindowModuleFileName` (674),
`GetCursorInfo` (675, 0Eh bytes) and `GetGUIThreadInfo` (676, 1Ch bytes)
as the 32-bit side; `GetInternalWindowPos` (460) answers 0 and fills
nothing for a window that was never minimized or maximized, and
`SetInternalWindowPos` (461) leaves such a window where it is;
`CalcChildScroll` and `ScrollChildren` (462, 463) return at once with AX as
it was. `SetWinEventHook` (672) answers a handle and `UnhookWinEvent` (673)
TRUE for it; the 16-bit procedure is not called here.

## USER.216 UserSeeUserDo and System Information's hooks

Request 16 answers DX 1 and AX 102Eh, where USER keeps its table of hook
chains (the heads of the chains of the hooks -1 to 12). The "System Hooks"
page of MSINFO32 (MSISYS.OCX) reads that table and each `HOOK` record
through `MapSL` of USER's handle, and request 14 for the name of a hook's
module. Neo98's USER has no data segment; `MapSL` of its handle answers a
view of one (`Win16UserDataPointer`) that request 16 fills with the hooks
of the whole session. The table holds only the hooks of the whole system:
a hook of a task or a thread is in its queue's own table (measured: two
hooks of a 16-bit task and one of a 32-bit thread, and the page lists
none; MSISYS itself leaves out Explorer's shell hook). A 16-bit program
that loads USER's handle into a segment register still faults here.

## USER.27 EnumProps

The properties of a window through a 16-bit callback `BOOL FAR PASCAL
(HWND, LPCSTR, HANDLE)`, in the order they were set; the name of a string
atom is spelled out in a block of the task, an atom below C000h comes as
itself. The answer is -1 for a window without properties and 0 otherwise,
also when every callback answered `TRUE`. The 16-bit OLE servers' library
(OLESVR.DLL) walks them.

## USER.499 WNetErrorText

The text of a network error (File Manager): string 113h plus the error of
USER.EXE's own table, which the port reads from the file of the drive; for
an error without a string the general text, string 113h, with the error's
number put in (`0x0003`). That text is written whole, whatever the buffer's
size says: 98 bytes into a buffer of 6, as in Windows 98 SE. The error
`WN_NET_ERROR` (2) asks the network driver, which without a network gives
nothing: the answer 0.

## KERNEL.403 FarSetOwner, 404 FarGetOwner

The owner of a global block (COMPOBJ.DLL of 16-bit OLE 2): the PDB of the
task for a block of the task, or the module that holds it.

## KERNEL.452, 453 and 486

`LoadLibrary32`, `GetProcAddress32` and `FreeLibrary32` load, look into and
free a 32-bit module from 16-bit code, as the generic thunks 513 to 515 do.
The Settings page of Windows 95's display properties (DESKCP16) calls
"DoAdvancedProperties" of DESK.CPL so.

## KERNEL.50 GetProcAddress, 95 LoadLibrary, 516 GetVDMPointer32W, 20 GlobalSize

What the 16-bit Wise installers stand on (ATTSETUP.EXE, whose engine
WISE0001.DLL hands its strings to KERNEL32 through the generic thunks):

- `GetProcAddress` turns the handle into its module with `GetExePtr` first,
  so a module handle, an instance or a code selector of the module all name
  it; WISE0001 looks up its own functions by its instance. By name it finds
  every entry of KERNEL that KRNL386.EXE names in its name tables and the
  port serves (`Application::Win16SystemOrdinal`), whatever the case of the
  name; before, it knew about a hundred of them and answered NULL for
  `GetVDMPointer32W`, and WISE0001 stopped with "Could not load the DLL
  library .".
- `LoadLibrary` answers the instance of the library, the selector of its
  automatic data segment (the module itself for a library without one);
  `GetModuleHandle` answers the module. The two differ, as in Windows 98 SE.
- `GetVDMPointer32W(vp, fMode)` takes three words (`retf 6`, fMode on top).
  fMode 0 makes a real mode address of vp, segment times 16 plus offset
  (FFFF:0010 is 100000h); otherwise the selector must name a present
  descriptor of the LDT and the answer is its base plus the offset, with no
  look at the limit, and 0 for a GDT selector, the null selector or a freed
  one. The port took four words and read the pointer one word too high.

- `GlobalSize` of an automatic data segment answers the size the header
  asks for, data, heap and stack, rounded up to 32 bytes (24E0h for 3C2h
  bytes of data, a heap of 100h and a stack of 2000h; 940h for CTL3DV2.DLL),
  and more once the local heap grew past it. Neo98 places the whole 64 KiB
  behind the descriptor so the heap can grow in place, and answered 10000h:
  the LibEntry of the AOL 2.5 setup's UNZIP.DLL keeps the low word as the
  end of its data, and its first copy faulted on a block of size 0.

`tools/test_win16_installer_entries_host.py`
(`tools/installer_entries_win16_fixture.asm`) asks all of it, measured in
Windows 98 SE under QEMU (Windows 95 OSR2 answers the same).

## GlobalSize

KRNL386 rounds every global block up to 32 bytes: `GlobalSize` answers 32
for a block of 1 to 32 bytes, 64 for 33, 1024 for 1000 and 70016 for 70000,
moveable or fixed (`src/win98_ne_task.h`). Neo98 rounded to 16.

## KERNEL.170 AllocCStoDSAlias and KERNEL.177 PrestoChangoSelector over system code

Windows keeps the code of KERNEL, USER and GDI in ordinary segments, and a
program that makes a data descriptor over one can write into it.
KB891711.EXE, a Windows update of 2005 that starts with every login, does:
it puts a far jump over the first five bytes of USER's `LoadImage`, checks
the cursor or icon in its own Q891711.DLL and puts the old bytes back for the
call of the original. Neo98 keeps the entries of the system modules in pages
that were only readable and executable, and the program ended with a page
fault at every start.

A data descriptor over these pages now makes them writable for the process
(`Application::Win16Descriptor`), and an entry whose first byte was changed
runs the bytes it holds instead of Neo98's function (`Application::Gate`).
The change stays in the process that made it; in Windows all programs share
the code of USER.

`PrestoChangoSelector(source, destination)` copies the eight bytes of the
source's descriptor and turns its code/data bit over (KRNL386 segment 1,
4D64h). Neo98 copied base and limit and left the destination the kind it was,
so a copy of a code selector stayed code and could not be written through.

`tools/test_win16_ordinals_host.py` patches `GetTimerResolution` through
KERNEL.170 and `lstrlen` through KERNEL.177, calls both, puts the bytes back
and calls them again.

## What QuickTime 2.1 for Windows asks for

- `GetModuleHandle("TIMER")` answers the code segment of the caller and
  `GetModuleHandle("MSDOS")` 1. Windows 98 has neither module; KRNL386 keeps
  the two names of Windows 3.1 for programs that look for them (segment 2,
  1D3Ah). The timer callback of QTIM.DLL tests the handle with `VERR` and does
  nothing without one, so a movie opened and never moved.
- `SwitchStackTo(segment, bottom, top)` and `SwitchStackBack()` (KERNEL.108
  and 109): the caller goes on with a stack in a block of its own, with its
  local variables copied there, and comes back.
- DISPLAY.24 `SetPaletteTranslate`: QTIM.DLL calls the driver itself before it
  draws a frame. GDI is the driver here and has no such table.
- A library whose `LibEntry` answers zero ends the `LoadLibrary` that asked
  for it with 2, not the program. QTIM.DLL tries every component in the
  system directory this way.
- A task that asked TOOLHELP for notifications may end through DOS (INT 21h
  function 4Ch, KERNEL.102), as QTNOTIFY.EXE does.
- `CallNextHookEx` from one 16-bit hook to the next hands the 16-bit record
  on as it is, and a hook for all tasks is one for this process
  (HOOK-TYPES.md).

`tools/test_quicktime_win16_host.py` (`tools/quicktime_win16_fixture.asm`)
asks all of it; the answers of `GetModuleHandle` are those of the code of
KRNL386.EXE in Windows 98 SE.
