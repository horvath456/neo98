# Entries of the 16-bit system modules

The 16-bit KERNEL, USER, GDI, SHELL, KEYBOARD, MMSYSTEM and the others are
Neo98's own: each ordinal a 16-bit program calls is answered by the port,
and one it does not carry stops the run and names itself. This page lists
the entries added because Windows 98's own 16-bit programs and libraries
reach them (`src/win16_windows_entries.inc`); `docs/KNOWN-GAPS.md` lists
the ones still missing. Each follows the code of the original module, and
`tools/windows_entries_win16_fixture.asm` compares the answers with Windows
98 SE under QEMU (`tools/test_windows_entries_win16_host.py`).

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

The conversion of a drop of another process into such a block is not done
(`docs/KNOWN-GAPS.md`).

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
properties (MAINCP16) call them.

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
