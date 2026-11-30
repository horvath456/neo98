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
November 2026, is `tools/test_windows_entries3_host.py`.
The entries of the 16-bit MMSYSTEM have a page of their own,
[WIN16-MMSYSTEM.md](WIN16-MMSYSTEM.md).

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
105, 129 to 131, 179, 180, 190 to 192) have no entries in Neo98 yet. Measured
on a memory context of 64 by 32: `InquireVisRgn` answers the region of the
bitmap; `IntersectVisRect` (2, 3, 20, 12) answers 2, `ExcludeVisRect` 3,
`OffsetVisRgn` (1, 1) 3 and leaves the box (3, 4, 21, 13), which a fill
through it keeps to; `RestoreVisRgn` after `SaveVisRgn` brings the bitmap's
back; `SelectVisRgn` takes a region; `GetDCState` answers a context and
`SetDCState` 1; `GetDCHook` of a memory context answers none, `SetDCHook`
keeps the procedure and its data, and `SetHookFlags` answers the flag
before.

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

## KERNEL.700, 104 GetCodeInfo, 138 GetHeapSpaces, 47 GetModuleHandle

KERNEL.700 (COMPOBJ.DLL, 16-bit OLE 2): the first call of a thread gives it
a selector of 64 KB for the stack of a thunk and answers FFFFh, every later
one the caller's AX with bit 0 set (measured FFFFh, 1235h,
2223h). `GetCodeInfo` fills the `SEGINFO` of a procedure of a loaded
module from its segment table; one of our side answers FALSE.
`GetHeapSpaces` of USER and GDI answers a heap of F000h bytes with the free
share `GetFreeSystemResources` reports (Windows: EC0Fh with C564h free for
USER), which resource meters show. `GetModuleHandle` of an instance or a
segment (the high word zero) answers the module that owns it, as
`GetExePtr` does.

## KEYBOARD.132 GetKBCodePage

The code page of the keyboard driver, the OEM code page (437 on the
English Windows). DDEML asks for it.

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

## GlobalSize

KRNL386 rounds every global block up to 32 bytes: `GlobalSize` answers 32
for a block of 1 to 32 bytes, 64 for 33, 1024 for 1000 and 70016 for 70000,
moveable or fixed (`src/win98_ne_task.h`). Neo98 rounded to 16.
