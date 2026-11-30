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
| TOOLHELP 56 to 58, 66 to 70, 77 to 86 (the local heap walks, the stack traces, `ClassFirst`, `ClassNext`, `TerminateApp`, `MemoryRead`, `MemoryWrite`, `TimerCount`, `TaskSwitch`, the 32-bit local heap walks) | `src/win16_toolhelp.cpp` | answers them | debuggers and system tools of Windows 3.1 | 2 |
| TOOLHELP's task list has no task database and stack for the tasks of other processes, the global heap walk the blocks of this process only | WIN16-TOOLHELP.md | every task and block of the session | task managers of Windows 3.1 | 3 |
| MSINFO32's "16-bit Modules Loaded" is empty: MSISYS.OCX walks the global heap for module databases, ModuleFirst and ModuleNext and GetCodeInfo of each module, which all answer now, and reads more of each module (not found yet; its "System Hooks" page reads USER's data segment through MapSL and faults) | WIN16-TOOLHELP.md | the 35 modules of the session with their versions | MSINFO32 | 1 |
| KERNEL 26, 28, 31, 32, 35, 66, 67, 168, 196, 201, 311 answer zero (`GlobalFreeAll`, `GlobalMasterHandle`, `PostEvent`, `SetPriority`, `GetTaskQueue`, `AllocResource`, `SetResourceHandler`, `DirectResAlloc`, `SelectorAccessRights`, `ReplaceInst`, `GetSetKernelDOSProc`); `GetHeapSpaces` of a program's module and `GetCodeInfo` of a module of our side answer zero | `src/ne_loader.cpp` | carries them out (measured: a queue and a master handle) | programs of Windows 3.1 | 2 |
| USER 184 `QuerySendMessage`, 226 `LockInput`, 280 `SetSystemMenu`, 289 `keybd_event`, 299 `mouse_event`, 317 `EnumDisplayMonitors`, 369 `CopyCursor`, 392/393 `SetMenuInfo`/`GetMenuInfo`, 396 `TrackMouseEvent`, 408 `CreateCursorIconIndirect`, 455 `GetIconID`, 456 `LoadIconHandler`, 460/461 the internal window position, 462/463 the child scrolling, 610 `DestroyIcon32`, 622 `ChangeDisplaySettingsEx`, 670 to 676 (`BlockInput`, `SendInput`, the event hooks, `GetWindowModuleFileName`, `GetCursorInfo`, `GetGUIThreadInfo`) | `src/win16_user.cpp` | carries them out | 16-bit programs; no caller on the drive besides WINOLDAP | 2 |
| GDI 73, 98, 102, 105, 129 to 131 (the visible region of a context), 179, 180 (its state), 190 to 192 (its hook), which USER.EXE calls | `src/win16_gdi_entries.cpp` | carries them out (measured on a memory context, WIN16-ENTRIES.md: InquireVisRgn the bitmap, IntersectVisRect, ExcludeVisRect and OffsetVisRgn change it, SaveVisRgn and RestoreVisRgn, SetDCHook keeps the procedure and its data, SetHookFlags answers the flags before) | 16-bit programs; DDRAW16 and DCIMAN are ours | 2 |
| GDI 201 to 220 (the `dm` calls of the device-independent bitmap driver; PSCRIPT.DRV imports 201, 202, 206 to 210, 212), 230 to 235 (priority queues), 242 `WriteDialog` (UNIDRV, a message box of the spooler on an error), 248, 250, 254, 266 to 274 (the 16-bit spooler calls), 306 to 314 (`GetFontData`, which PSCRIPT and UNIDRV import, `EngineExtTextOut` of UNIDRV for TrueType in its bands) | `src/win16_print.cpp` | serves 16-bit printer drivers | PSCRIPT.DRV and UNIDRV.DLL import some; printing with Notepad, WordPad, Paint and the test page reaches none (PRINTER-DRAWING.md) | 3 |
| KEYBOARD 1 to 4, 9 to 13, 100, 126 to 137 but 132 (the driver interface, `ToAscii`, `OemKeyScan`, `GetKeyboardType`) | `src/win16_shell.cpp` | the keyboard driver | WINOLDAP; 16-bit programs that call the driver | 2 |
| SHELL 166 `PickIconDlg`, 402 | `src/win16_shell.cpp` | the shell dialogs | no caller on the drive | 3 |
| COMMDLG 9, 16 | `src/win16_commdlg.cpp` | internal entries | no caller | 3 |
| WIN87EM 2 to 5 | `src/win16_shell.cpp` | the emulator's entries other than `__FPMATH` | no caller on the drive | 3 |
| KERNEL, the Windows 95 additions without a name in KRNL386's tables: 362, 365, 408 to 410, 423, 434 to 451, 456 to 485, 487 to 495, 501, 531 to 543, 560 to 568, 600 to 626, 630, 652, 653, 701 to 705, 750, 802 to 864 | `src/ne_loader.cpp` | thunk and thread support for the 32-bit side | SYSTHUNK.DLL, WIN32S16.DLL, PSCRIPT.DRV, AVICAP.DLL; WINOLDAP | 2 |
| KERNEL 2, 53, 75, 108 to 110, 116, 208 to 237, 316, 327, 329, 339, 340 (`ExitKernel`, `CallProcInstance`, `OpenPathname`, `SwitchStackTo`, `SwitchStackBack`, `PatchCodeHandle`, `InitLib`, KERNEL's own entries for USER and GDI, the debug output) | `src/ne_loader.cpp` | carries them out | programs of Windows 3.0 and 3.1 | 3 |
| `GrayString` with an output procedure, `DrawState` with `DST_COMPLEX` | `src/win16_user_more.inc` | calls the procedure to draw | 16-bit programs | 2 |
| `FormatMessage` (USER.606) with `FORMAT_MESSAGE_FROM_SYSTEM` | `src/win16_user.cpp` | the system's message table | 16-bit programs | 3 |
| `LocalShrink` of another segment than DS | `src/ne_loader.cpp` | shrinks that heap | 16-bit programs | 3 |
| An unmasked floating-point exception at `FWAIT` | `src/ne_loader.cpp` | delivers it to the program's handler | 16-bit programs | 3 |
| INT 1Ah functions other than the clock, INT 21h functions, MSCDEX and DPMI calls the port does not carry | `src/ne_loader.cpp` | DOS and the DPMI host answer | 16-bit programs | 2 |
| A `WM_DROPFILES` of a 16-bit program to a 32-bit window of another process keeps the 16-bit handle (the other way is carried, WIN16-ENTRIES.md) | `src/win16_windows_entries.inc` (`CarryDrop`) | gives the 32-bit window a block of its own (not measured) | File Manager dragging to Explorer or a 32-bit program | 1 |
| SHELL.400 shows the Format dialog of a drive it can format | `src/win16_shell.cpp` | dialog 401 of SHELL.DLL with DSKMAINT's options | no drive here can be formatted (a floppy could) | 3 |
| `META_CREATEPENINDIRECT` of a metafile is 8 words | `src/x86_gdi_metafile.cpp` | 9, the last 0022h (16-bit and 32-bit, measured) | programs that read the records | 3 |
| `EnumObjects` enumerates the colours of a memory context's bitmap (two of a monochrome one) and none on a display deeper than 8 bits | `src/x86_census_imports.cpp` | the colours of the display device for every context of it: 16 at 8 bits per pixel, five pen styles each (measured from a 16-bit program) | programs that list pens and brushes | 3 |
| A path begun with a 16-bit `MoveTo` inside `BeginPath` starts at that point | `src/x86_gdi_paths.cpp` | at the position the context had at `BeginPath` (measured: (0,0)) | 16-bit programs drawing paths | 3 |
| The recorder of an enhanced metafile writes `EMR_MOVETOEX` where the program called it | `src/x86_gdi_metafile.cpp` | after a following `PolyBezier`, which does not use it (measured: Rectangle, PolyBezier16, MoveToEx, PolyBezierTo16) | programs that read the records | 3 |
| `PlayEnhMetaFileRecord` outside an enumeration of the metafile draws | `src/x86_gdi_metafile.cpp` | fails (measured from a 16-bit program) | none found | 3 |
| The list view lays out every view as the rows of a report: an icon view has no item positions of its own, `LVM_SETITEMPOSITION` and `LVM_ARRANGE` answer 0, no drag image of an item (also of the tree view), no label editing in place, no search by typing | `src/x86_list.cpp` | the icon view (measured with the 16-bit COMMCTRL: items at 21, 64 and 107 on one row, spacing 43, a drag image of the item) | programs with icon views | 2 |
| The toolbar of `CreateToolbar` (COMMCTRL.7) is 24 pixels high | `src/user.cpp` | 26 (measured) | 16-bit programs | 3 |
| MCI opens no "new" element: "open new type waveaudio" answers "Cannot find the specified file"; `mciGetYieldProc` of an open device answers no procedure | `src/x86_mci.cpp` | a new recording without a wave device, MMSYSTEM's own yield procedure with the data 3 (measured from a 16-bit program) | Sound Recorder, 16-bit recorders | 2 |
| The string `sysinfo` of MCI answers without a return buffer, so `mciExecute` of it succeeds | `src/x86_mci.cpp` | fails (measured: mciExecute FALSE) | none found | 3 |
| 16-bit timers are numbered from 1 up | `src/x86_mm_timer.cpp` | VTD's numbers (measured: 321, then 65 apart) | none found | 3 |
| The MMIOINFO of a 16-bit file of the DOS procedure has the native file handle in `adwInfo[0]`; `MMIO_FINDPROC` of DOS or MEM from a 16-bit program answers the native gate, a flat address; `mmioRename` from a 16-bit program does not find its own IO procedures | `src/win16_mmio.cpp` | a DOS file handle; MMSYSTEM's procedures (WIN16-MMSYSTEM.md) | 16-bit programs that read adwInfo | 3 |

## 32-bit programs

| Gap | Where | Windows 98 SE | Who | Rank |
| --- | --- | --- | --- | --- |
| No lock of the foreground behind `SPI_GETFOREGROUNDLOCKTIMEOUT` (the actions 2000h to 2005h are answered) | `src/x86_user.cpp` | `SetForegroundWindow` of a background process waits for the time without input | programs that bring themselves to the front | 2 |
| `AlignRects` with more than one rectangle | `src/x86_user32_imports.cpp` | arranges the rectangles (measured: two to four monitors side by side snap together, the first at 0,0; with flag 0 to a grid of eighths) | none found | 3 |
| `EnumFontsA` and `EnumFontFamiliesA` without a face | `src/x86_font_query.cpp` | measured: the TrueType Symbol beside the raster one (21 faces on the drive, Neo98 20), the TrueType faces in the order of their registration (Marlett first), each at the size of an em of 32 units (Arial 36 pixels high, Neo98 18), the full name and the style empty for `EnumFontsA` | font lists of programs | 2 |
| `SHGetFileInfoA` with `SHGFI_USEFILEATTRIBUTES` and `SHGFI_TYPENAME` of an extension without a type answers an empty type (SHELL32's own code) | not found yet | "XYZ File" (measured) | SYSDM through SHELL.300; Explorer's Type column (not checked) | 1 |
| A journal record hook also hears the move USER makes at the pointer when a window of the top level appears elsewhere | `src/x86_app.cpp` (`PointerMoveInPlace`) | records the move after a window goes, not this one (HOOK-TYPES.md) | NetMeeting's whiteboard | 3 |
| Overlapping sibling windows without `WS_CLIPSIBLINGS`: an up-down aligned with its buddy, where Windows paints the up-down over the edit, is sometimes covered by the edit | `src/user.cpp` | paints the lower sibling last (measured with three alignments, CONTROLS.md) | dialogs with up-downs (DINDI, Date/Time) | 2 |
| `SetMagicColors` on a device with a palette | `src/x86_gdi32_gates.cpp` | rewrites the system palette | none found | 3 |
| An NT system call through INT 2Eh, other interrupts from 32-bit code | `src/x86_interrupts.cpp` | the fault or the VxD's answer | none found | 3 |

## Behaviour the pages name

| Gap | Where | Windows 98 SE | Rank |
| --- | --- | --- | --- |
| Pointer trails in the seamless view, where the host's own pointer shows | CONTROL-PANEL.md | draws them | 2 |
| The password of a screen saver was not tried | CONTROL-PANEL.md | asks for it on the way back | 1 |
| The Appearance preview: the client edge in the four extra-large High Contrast schemes at 96 dpi, the Disabled and Selected menu items of High Contrast White (2 pixels further right in Windows) | CONTROL-PANEL.md | as measured | 3 |
| The formatting rectangle of an edit is two points narrower; `EM_SETRECT` from another process | CONTROLS.md | insets the rectangle, cuts it to whole lines, answers 1 | 3 |
| The table of loaded locales has no limit | LOCALES.md | about 64 locales per process, then `GetLocaleInfoA` answers nothing for a new one | 3 |
| A registry value a program wrote is answered at once by the locale functions | LOCALES.md | keeps the values it read (measured: `sDecimal` written into the registry leaves `GetLocaleInfoA` and `GetNumberFormatA` at "."; `SetLocaleInfoA` writes the registry and its own value) | 3 |
| A 32-bit program started by a 16-bit one gets an instance word that is no module | PROGRAM-START-ERRORS.md | the instance of the program's 16-bit module | 2 |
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
| CreateEllipticRgn and CreateRoundRectRgn of an even size are a pixel larger on the right and at the bottom: (150, 1350, 450, 1650) gives the box (150, 1350, 450, 1650), on Windows 98 (150, 1350, 449, 1649); a printed FillRgn shows it | PRINTER-DRAWING.md | the region of Windows 98 | 2 |
| WidenPath's outline differs at the corners (a stroked path of a wide pen on a printer) | PRINTER-DRAWING.md | the outline of Windows 98 | 3 |
| A stop inside an MFC program's window procedure (Paint printing to a printer DC whose call was not built) gives no fault box: creating it runs MFC's CBT hook, whose first API call is not serviced ("Callback interrupted procedure=5f4042dc") | src/x86_fault_box.inc | the fault box | 2 |
| RUNDLL_PrintTestPage with the printer's name prints at once; Windows 98 first shows "Printer Test Page" with the list of printers | PRINTER-DRAWING.md | asks which printer | 3 |
| TrueType text downloaded to a PostScript printer: Neo98 gives PSCRIPT character codes, Windows 98 glyph indices (C1_GLYPH_INDEX), and the font is named otherwise (`MSTT31c437` against `MSTT31c18c00`); the glyphs are the same | PRINTER-DRAWING.md | glyph indices | 3 |
| Paint prints its picture 200 device units high on Apple LaserWriter II NT, Windows 98 201 (Paint's own computation from what it reads of the DC) | PRINTER-DRAWING.md | 201 | 3 |
| DI_APPBANDING, ResetDC of a printer DC, the escapes of a printer DC whose data GDI32 converts | `src/x86_print_document.cpp` | carries them out | 2 |
| The list view has no search by typing (the 16-bit `SysListView` of the Add Printer wizard: G does not go to "Generic") | `src/x86_list.cpp` | goes to the first item that begins so | 2 |
| Windows Help: the Contents tree draws a grey background with white boxes behind its items; after Index, the Search page keeps two rows of the Index list | `src/x86_tree.cpp` | draws the tree in the window colour; repaints the page | 2 |
| An embedded Paint picture in WordPad shows an empty box when it is not active | OLE | shows its picture | 2 |
| WordPad: the lines of Print Preview at Zoom In overlap; Page Setup's sample stays upright in Landscape (not measured) | — | to measure | 3 |
| `GetLargestConsoleWindowSize` answers 80 by 25 | `src/x86_console.inc` | the columns and rows of the console's font that fit the screen: 102 by 37 at 640 by 480 | 3 |
| A console program's console has no window a program can find by its title (`SetConsoleTitle`, `FindWindow`) | `src/x86_console.inc` | a window of class tty with the title | 3 |
| A bordered scroll bar control that `SetScrollPos` or `SetScrollRange` redraws is drawn in place | FRAME-PAINT.md | draws the track and thumb through the window DC at client coordinates, one border up and left, until the next paint | 3 |
| Brushes on a display of 16 bits per pixel are one flat colour | CONTROL-PANEL.md | dithers colours the display cannot show between neighbouring levels | 2 |
| Font smoothing at 8 pixels has about half Windows' grey pixels (from 18 pixels they match) | CONTROL-PANEL.md | as measured | 3 |
