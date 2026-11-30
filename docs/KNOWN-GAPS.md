# Known gaps

What Windows 98 SE does and Neo98 does not, as far as the sources and the
other pages say so. Each line is one gap: where it is written, what Windows
98 SE does, and who meets it. A line goes when the gap is closed; the page
is the list of what is left.

## How the list is made

- **Exports of the native DLLs.** `src/interface_export_contract.h` holds
  the whole export directory of KERNEL32, USER32, GDI32, ADVAPI32 and
  WINMM. Every export is bound either to a body of Neo98's or to the error
  Windows 98 itself answers. The 721 exports of the second kind were
  checked against the bytes of the originals on the drive: each is the
  error stub of its DLL (`xor eax,eax`, the number of argument bytes and a
  jump to the routine that sets error 120, or `push 78h; call
  SetLastError`). No export of these five DLLs is unbound.
- **Imports of the drive.** `tools/unimplemented_imports.py` over
  `C:\WINDOWS`, `C:\Program Files` and the other folders of programs on the
  drive (244 32-bit programs, 451 modules): no import of a native DLL is
  missing. LoadLibrary and GetProcAddress at run time are not in the import
  tables; `tools/import_census.py` measures them.
- **16-bit modules.** The 16-bit KERNEL, USER, GDI, KEYBOARD, SHELL, SOUND,
  WIN87EM, COMMDLG, MMSYSTEM, COMMCTRL, VER, TOOLHELP and DCIMAN are
  Neo98's own. An ordinal a program reaches that Neo98 does not carry stops
  the run and names itself ("Win16 gate USER.27 has no native provider
  yet", "Win16 SHELL ordinal 400 is not ported yet"). The ordinals of the
  entry tables of the originals were compared with the cases of the
  dispatchers (`src/ne_loader.cpp`, `src/win16_*.cpp`), and the import
  tables of the 231 NE files on the drive say who calls which. Only callers
  whose code runs in Neo98 count: the imports of a module Neo98 replaces
  (USER.EXE, MMSYSTEM.DLL, the drivers) do not.
- **Stops in native bodies.** The messages of `Fail` and `Unsupported` in
  `src/` that say "not ported", "not implemented" or "not supported".
- **Limits in the pages.** The sections "Limits", "What is left" and "Not
  the same in Neo98" of the pages in this folder.
- **Hook types.** Which programs on the drive set which hooks: the
  arguments of their calls of `SetWindowsHookExA`, read from their code.

**Rank.** 1: a program of Windows 98 SE itself reaches it. 2: programs of
the time reach it (the programs on the drive, the run-times of Visual
Basic and MFC, 16-bit programs of Windows 3.1). 3: no caller found.

## Hooks

| Gap | Where | Windows 98 SE | Who | Rank |
| --- | --- | --- | --- | --- |
| `WH_DEBUG` and `WH_FOREGROUNDIDLE` are set and never called | `src/x86_hooks.cpp` | calls the debug hook before every other one, the idle hook when the foreground thread waits for messages | no caller on the drive | 3 |
| `SendMessageTimeout` to another thread calls none of the sender's window procedure hooks | `src/x86_windows.cpp` | (not measured; `SendMessage` calls them) | | 3 |

## 16-bit programs

| Gap | Where | Windows 98 SE | Who | Rank |
| --- | --- | --- | --- | --- |
| TOOLHELP's task list has no task database and stack for the tasks of other processes (`StackTraceFirst`, `TaskGetCSIP` and `TaskSwitch` of them answer 0), the global heap walk the blocks of this process only | WIN16-TOOLHELP.md | every task and block of the session | task managers and debuggers of Windows 3.1 | 3 |
| USER has no data segment: USER's handle is no selector a 16-bit program can read (the table of hook chains `UserSeeUserDo` 16 points into, `LocalInfo` of USER's heap answers FALSE); MSINFO32 reads a view of it through `MapSL` | WIN16-ENTRIES.md | USER's heap and data | heap walkers of Windows 3.1 | 3 |
| `GetCodeInfo` gives the flags of a segment as the file has them | `src/ne_loader.cpp` | the flags KRNL386 keeps for a loaded segment (C146h for KERNEL's first, D40h in the file) | none found | 3 |
| KERNEL's own DOS calls (`_lopen` and the other file entries) do not go through a procedure `GetSetKernelDOSProc` set | `src/ne_loader.cpp` | calls the procedure for them (measured with `_lopen`) | debuggers and tools of Windows 3.1 that watch DOS | 3 |
| `SetWinEventHook` of a 16-bit program answers a handle and never calls its procedure; `LockInput` does not hold the host's input; the keyboard driver's `Enable` keeps no procedure keys reach | `src/win16_user_more.inc`, `src/win16_shell.cpp` | calls the procedure for events; locks the input to the window; reports keys to the procedure | no caller on the drive besides USER and WINOLDAP | 3 |
| KERNEL 630 (a register entry of Windows 95) | `src/ne_loader.cpp` | carries it out | PKPD.DLL of Pen Windows | 3 |
| MSINFO32's "16-bit Modules Loaded" lacks TOOLHELP when MSISYS.OCX loaded it for itself, and the modules Windows loads at its start that are not of our side here (DIBENG, DDEML, POWER, LZEXPAND, SYSTHUNK, OLECLI, OLESVR, PIFMGR, MSGSRV32) | WIN16-TOOLHELP.md | lists them | MSINFO32 | 3 |
| MMSYSTEM 601 to 606, the timer functions (`timeSetEvent`, `timeKillEvent`, `timeBeginPeriod`, `timeEndPeriod`, `timeGetDevCaps`, `timeGetSystemTime`) | `src/win16_shell.cpp` | the multimedia timer for 16-bit callers | 16-bit games and players | 2 |
| MMSYSTEM 102 to 111, the joystick functions | `src/win16_shell.cpp` | `joyGetPos`, `joyGetDevCaps`, the capture | 16-bit games | 2 |
| MMSYSTEM 202 to 216, 250, 257, MIDI output; 302 to 313, MIDI input | `src/win16_shell.cpp` | the MIDI devices for 16-bit callers | 16-bit games and sequencers; MSMIXMGR.DLL | 2 |
| MMSYSTEM 351 to 354 (aux), 403, 416 to 420 (`waveOutGetErrorText`, `waveOutSetVolume`, the playback rate, `waveOutBreakLoop`, `waveOutGetID`) | `src/win16_shell.cpp` | as WINMM | 16-bit players and games | 2 |
| MMSYSTEM 800 to 809, the mixer | `src/win16_shell.cpp` | the mixer for 16-bit callers | MSMIXMGR.DLL (installed with games) | 2 |
| MMSYSTEM 1215 to 1222, 1225, 1226 (`mmioGetInfo`, `mmioSetInfo`, `mmioSetBuffer`, `mmioFlush`, `mmioAdvance`, `mmioStringToFOURCC`, `mmioInstallIOProc`, `mmioSendMessage`, `mmioCreateChunk`, `mmioRename`) | `src/win16_shell.cpp` | the buffered file I/O of MMSYSTEM | AVICAP.DLL; 16-bit programs that read and write RIFF files | 2 |
| MMSYSTEM 703, 712, 714 to 717 (`mciGetDeviceID`, `mciExecute`, the yield procedures, `mciGetCreatorTask`), 1100 to 1103 (`DrvOpen` and the other driver calls), 30, 32, 33 | `src/win16_shell.cpp` | as WINMM | 16-bit MCI programs | 2 |
| GDI 71 `EnumObjects`, 173 `GetClipRgn`, 188 `GetTextExtentEx`, 365 `RealizeDefaultPalette`, 445 `CreateDIBPatternBrush`, 490 to 506 (enhanced metafiles), 517 `GetPath`, 607 `GetRegionData`, 608 `ExtCreateRegion`, 615 `GetCharacterPlacement`, the vis-region and DC-state calls of USER (73, 98, 102, 105, 129 to 131, 179, 180, 190 to 192) | `src/win16_user.cpp` | carries them out | 16-bit programs; NMASWIN.DLL of NetMeeting | 2 |
| GDI 201 to 220 (the `dm` calls of the device-independent bitmap driver; PSCRIPT.DRV imports 201, 202, 206 to 210, 212), 230 to 235 (priority queues), 242 `WriteDialog` (UNIDRV, a message box of the spooler on an error), 248, 250, 254, 266 to 274 (the 16-bit spooler calls), 306 to 314 (`GetFontData`, which PSCRIPT and UNIDRV import, `EngineExtTextOut` of UNIDRV for TrueType in its bands) | `src/win16_print.cpp` | serves 16-bit printer drivers | PSCRIPT.DRV and UNIDRV.DLL import some; printing with Notepad, WordPad, Paint and the test page reaches none (PRINTER-DRAWING.md) | 3 |
| SHELL 166 `PickIconDlg`, 402 | `src/win16_shell.cpp` | the shell dialogs | no caller on the drive | 3 |
| COMMCTRL 3, 5, 7, 13 to 15 (`ShowHideMenuCtl`, `DrawStatusText`, `CreateToolbar`, the drag list) | `src/win16_shell.cpp` | the old common controls | 16-bit programs | 2 |
| COMMDLG 9, 16 | `src/win16_commdlg.cpp` | internal entries | no caller | 3 |
| WIN87EM 2 to 5 | `src/win16_shell.cpp` | the emulator's entries other than `__FPMATH` | no caller on the drive | 3 |
| KERNEL 2, 53, 75, 108 to 110, 116, 208 to 237, 316, 327, 329, 339, 340 (`ExitKernel`, `CallProcInstance`, `OpenPathname`, `SwitchStackTo`, `SwitchStackBack`, `PatchCodeHandle`, `InitLib`, KERNEL's own entries for USER and GDI, the debug output) | `src/ne_loader.cpp` | carries them out | programs of Windows 3.0 and 3.1 | 3 |
| `FormatMessage` (USER.606) with `FORMAT_MESSAGE_FROM_SYSTEM` | `src/win16_user.cpp` | the system's message table | 16-bit programs | 3 |
| `LocalShrink` of another segment than DS | `src/ne_loader.cpp` | shrinks that heap | 16-bit programs | 3 |
| An unmasked floating-point exception at `FWAIT` | `src/ne_loader.cpp` | delivers it to the program's handler | 16-bit programs | 3 |
| INT 1Ah functions other than the clock, INT 21h functions, MSCDEX and DPMI calls the port does not carry | `src/ne_loader.cpp` | DOS and the DPMI host answer | 16-bit programs | 2 |
| Image lists, tree views and list views of the 16-bit COMMCTRL | `src/win16_common_controls.cpp` | the Windows 95 controls for 16-bit callers | 16-bit programs of 1995 and later | 2 |
| SHELL.400 shows the Format dialog of a drive it can format | `src/win16_shell.cpp` | dialog 401 of SHELL.DLL with DSKMAINT's options | no drive here can be formatted (a floppy could) | 3 |

## 32-bit programs

| Gap | Where | Windows 98 SE | Who | Rank |
| --- | --- | --- | --- | --- |
| No lock of the foreground behind `SPI_GETFOREGROUNDLOCKTIMEOUT` (the actions 2000h to 2005h are answered) | `src/x86_user.cpp` | `SetForegroundWindow` of a background process waits for the time without input | programs that bring themselves to the front | 2 |
| `AlignRects` with more than one rectangle | `src/x86_user32_imports.cpp` | arranges the rectangles (measured: two to four monitors side by side snap together, the first at 0,0; with flag 0 to a grid of eighths) | none found | 3 |
| `WidenPath`, and the wide pens of `StrokePath`, `StrokeAndFillPath`, `Polyline`, `LineTo`, `RoundRect`, `Pie`, `Chord`, `Arc` and of a `PS_INSIDEFRAME` `Ellipse`: Neo98's outline is near GDI's, not the same (0 of 360 widened paths of the comparison have Windows' points; wide curves within a pixel) | GDI-COMPARE.md | widens in 28.4 fixed point with pen polygons of its own | programs that draw with wide pens; printing (a printer gets the widened path) | 2 |
| `EnumFontFamiliesExA` with `DEFAULT_CHARSET` and no face lists each TrueType face once | `src/x86_font_query.cpp` | once per character set the face covers (Tahoma nine times, measured) | the Font dialog's script list | 2 |
| GrayString and DrawState with DSS_DISABLED, DSS_UNION or DSS_MONO hand the output procedure a colour bitmap of the item's size | `src/x86_user_draw_state.cpp` | USER's monochrome bitmap of 320 by 18 pixels, and the result in the box differs (GDI-COMPARE.md) | programs that gray their own drawing | 3 |
| CreateRoundRectRgn with a negative corner width and a corner higher than the rectangle | `src/gdi_region_brush.inc` | makes the corner lower (measured with -6, 6 at heights 2 to 5) | none found | 3 |
| `SHGetFileInfoA` with `SHGFI_USEFILEATTRIBUTES` and `SHGFI_TYPENAME` of an extension without a type answers an empty type (SHELL32's own code) | not found yet | "XYZ File" (measured) | SYSDM through SHELL.300; Explorer's Type column (not checked) | 1 |
| A journal record hook also hears the move USER makes at the pointer when a window of the top level appears elsewhere | `src/x86_app.cpp` (`PointerMoveInPlace`) | records the move after a window goes, not this one (HOOK-TYPES.md) | NetMeeting's whiteboard | 3 |
| Overlapping sibling windows without `WS_CLIPSIBLINGS`: an up-down aligned with its buddy, where Windows paints the up-down over the edit, is sometimes covered by the edit | `src/user.cpp` | paints the lower sibling last (measured with three alignments, CONTROLS.md) | dialogs with up-downs (DINDI, Date/Time) | 2 |
| An NT system call through INT 2Eh, other interrupts from 32-bit code | `src/x86_interrupts.cpp` | the fault or the VxD's answer | none found | 3 |

## Behaviour the pages name

| Gap | Where | Windows 98 SE | Rank |
| --- | --- | --- | --- |
| Pointer trails in the seamless view, where the host's own pointer shows | CONTROL-PANEL.md | draws them | 2 |
| `SPI_GETSCREENSAVERRUNNING` answers 1 while a saver started with `/s` runs | CONTROL-PANEL.md | answered 0 while Flying Windows ran (`tools/saver_password_fixture.c`) | 3 |
| The Appearance preview: the client edge in the four extra-large High Contrast schemes at 96 dpi (`DrawMenuBarTemp` already draws as Windows there) | CONTROL-PANEL.md | as measured | 3 |
| A metafile handle is valid only in the process that made it: `GetMetaFileBitsEx` refuses the presentation `IDataObject::GetData` answers from a running OLE server (error 6) | METAFILES.md | GDI's handles serve every process | 2 |
| The formatting rectangle of an edit is two points narrower; `EM_SETRECT` from another process | CONTROLS.md | insets the rectangle, cuts it to whole lines, answers 1 | 3 |
| The table of loaded locales has no limit | LOCALES.md | about 64 locales per process, then `GetLocaleInfoA` answers nothing for a new one | 3 |
| A registry value a program wrote is answered at once by the locale functions | LOCALES.md | keeps the values it read (measured: `sDecimal` written into the registry leaves `GetLocaleInfoA` and `GetNumberFormatA` at "."; `SetLocaleInfoA` writes the registry and its own value) | 3 |
| A 32-bit program started by a 16-bit one: the word that stands for its module is no selector of a module database, which cannot be read | PROGRAM-START-ERRORS.md | the selector of the 16-bit module database ("NE", the flags 8030h, the version at 3Eh) | 3 |
| DirectX 3's DSOUND.DLL plays through its own emulation | DIRECTX-VERSIONS.md | the VxD interface of DSOUND 4.03 with a card's driver | 3 |
| MS-DOS window: `compact` of the clipboard answers 00FF0000h; the property sheet opens from the system menu; a field's `WM_SETFOCUS` passes no `WH_CALLWNDPROC`; marking works with posted clicks; the bottom edge taken up by the keys of Size does not narrow the window; a PIF of 43 lines opens at another size; the place of a window closed while maximized is not kept; a WIN group written through `PifMgr_SetProperties` is kept | DOS-WINDOW-CLIPBOARD.md, DOS-WINDOW-HOOKS.md, DOS-WINDOW-START.md, DOS-WINDOW-MENU.md | as the page says | 2 |
| The gates of a process are not shared between processes (2 MB each) | HOST-MEMORY.md | (a cost of the host, not a behaviour) | 3 |

## Found by going through Windows 98's own programs

| Gap | Where | Windows 98 SE | Rank |
| --- | --- | --- | --- |
| A `SetForegroundWindow` the lock refuses flashes nothing | ACTIVATION-QUEUES.md | flashes the taskbar button of the window's top owner (or the window and its button) `ForegroundFlashCount` times, until it comes to the front | 3 |
| A program started from Start > Run that shows its window before the Run box has ended loses the foreground to the desktop and has no active window in its thread (`GetActiveWindow` 0); its Print To File dialog then has no owner. Seen on a busy host; the new process waits for the Run thread half a second at most, and Windows' order rests on time as well (measured) | ACTIVATION-QUEUES.md | the started program's window is active | 2 |
| Captions shown in the wrong state, seen in a walk under Explorer: the Maintenance Wizard half active after Reschedule, Paint's caption active under its Print dialog, message boxes of Registry Checker and Find People inactive under an active owner. Not reproduced with the programs started alone (Paint's Print dialog by Ctrl+P, the menu and the mouse, Registry Checker's box: one active caption); the deactivation of the old foreground during a wait for a `SendMessage`, one cause of mixed captions, is gone | FRAME-PAINT.md | one active caption | 2 |
| A printer whose spool data type is EMF (Generic / Text Only and the other UNIDRV printers) on LPT1: or COM1: bands in the program; SPOOL32 does not get the pages as metafiles | PRINTER-DRAWING.md | spools EMF, SPOOL32 plays it | 2 |
| RUNDLL_PrintTestPage with the printer's name prints at once; Windows 98 first shows "Printer Test Page" with the list of printers | PRINTER-DRAWING.md | asks which printer | 3 |
| TrueType text downloaded to a PostScript printer: Neo98 gives PSCRIPT character codes, Windows 98 glyph indices (C1_GLYPH_INDEX), and the font is named otherwise (`MSTT31c437` against `MSTT31c18c00`); the glyphs are the same | PRINTER-DRAWING.md | glyph indices | 3 |
| Paint prints its picture 200 device units high on Apple LaserWriter II NT, Windows 98 201 (Paint's own computation from what it reads of the DC) | PRINTER-DRAWING.md | 201 | 3 |
| DI_APPBANDING, ResetDC of a printer DC, the escapes of a printer DC whose data GDI32 converts | `src/x86_print_document.cpp` | carries them out | 2 |
| Windows Help: after Index, the Search page keeps two rows of the Index list. The list has no `WS_CLIPSIBLINGS` and lies over the tab control, which has it; hiding the list invalidates nothing under it in `SettleGeometry`, and invalidating the siblings there makes native controls (the Search page's edit and button) vanish, as they are painted at once | `src/x86_position.cpp` | repaints the page | 2 |
| An embedded Paint picture in WordPad shows an empty box when it is not active. Not reproduced: a picture embedded through OLE is drawn from the cache as in Windows (`tools/test_ole_picture_host.py`), and the bitmap records of a metafile play as Windows' now (METAFILES.md); how WordPad came to it is not known | OLE | shows its picture | 2 |
| WordPad's Print Preview after Zoom In: Windows draws the text in a smaller font and the margins as dashed lines, Neo98 neither (the fonts it selects through its mapping answer as in Windows, `tools/test_mapped_font_host.py`); Page Setup's sample turns in Landscape as in Windows, its greeked text differs (`tools/wordpad_preview_fixture.c` measures both) | — | as measured | 3 |
| `GetLargestConsoleWindowSize` answers 80 by 25 | `src/x86_console.inc` | the columns and rows of the console's font that fit the screen: 102 by 37 at 640 by 480 | 3 |
| A console program's console has no window a program can find by its title (`SetConsoleTitle`, `FindWindow`) | `src/x86_console.inc` | a window of class tty with the title | 3 |
| Font smoothing at 8 pixels: three pixels of Arial where two glyphs overlap are a level off (`tools/test_smooth_glyph_host.py`) | CONTROL-PANEL.md | as measured | 3 |
| Dr. Watson (DRWATSON.EXE) ends at its start without a word: it writes its VxD into SYSTEM, opens `\\.\DRWATSON.VXD` and leaves when that fails; Neo98 has no such VxD | `src/x86_kernel_pipes.cpp` (CreateFileA of a VxD) | sits in the tray and keeps a log of the faults of programs | 1 |
| C:\WINDOWS\TASKS opened by its path is a plain folder (DESKTOP.INI and the .job file shown as files); through My Computer or the Start menu it is the Scheduled Tasks view. MSTASK.EXE marks the folder, and the cleanup of the drive takes its RunServices entry out on purpose (`tools/win98_folder.py`) | `tools/win98_folder.py` | the Scheduled Tasks view by either way | 3 |
| `GetTextFaceA` of a font made as "Helv" or "Tms Rmn" answers MS Sans Serif and MS Serif; the other names of GDI.EXE's own alias table (ArialPS, Arial MT, TimesNewRomanPS, Times Roman, Bookman, Palatino, ...) are not known to `CreateFont` and the enumeration, only WIN.INI's `[FontSubstitutes]` | GDI-COMPARE.md | answers "Helv" and "Tms Rmn" (measured); the table (not measured) | 3 |
| `GetScrollInfo` of the hidden horizontal bar of a list box without an extent answers 0 to 100 and page 0 | CONTROLS.md | 0 to 0, page 1 (measured) | 3 |
