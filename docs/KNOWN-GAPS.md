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
| `WH_JOURNALRECORD` and `WH_JOURNALPLAYBACK` are refused | `src/x86_hooks.cpp`, HOOK-TYPES.md | records the input of the system queue, or plays input back instead of the devices, in the thread that set the hook (measured, HOOK-TYPES.md) | NetMeeting's whiteboard records; the run-times of Visual Basic 4 and 5 play back (`SendKeys`), EXPSRV.DLL | 1 |
| `WH_DEBUG` and `WH_FOREGROUNDIDLE` are set and never called | `src/x86_hooks.cpp` | calls the debug hook before every other one, the idle hook when the foreground thread waits for messages | no caller on the drive | 3 |
| `SendMessageTimeout` to another thread calls none of the sender's window procedure hooks | `src/x86_windows.cpp` | (not measured; `SendMessage` calls them) | | 3 |

## 16-bit programs

| Gap | Where | Windows 98 SE | Who | Rank |
| --- | --- | --- | --- | --- |
| A `WM_DROPFILES` of a 32-bit program to a 16-bit window keeps the 32-bit handle | `src/win16_user.cpp` (`Win16Deliver`) | copies the drop into a 16-bit block, which SHELL.11 to 13 read (WIN16-ENTRIES.md) | Program Manager, DESKCP16, MSVIDEO, RICHED; needs the memory of the dropping process | 1 |
| SHELL.400 `SHFormatDrive` | `src/win16_shell.cpp` | the Format dialog of the shell | File Manager, Disk > Format Disk | 1 |
| SHELL.300 `SHGetFileInfoA` | `src/win16_shell.cpp` | SHELL32's `SHGetFileInfoA` through the thunk | SYSDM.CPL | 1 |
| SHELL.263 and 264 (drive IOCTL and absolute sectors for 16-bit code) | `src/win16_shell.cpp` | the disk calls through VWIN32 | DSKMAINT.DLL (drive tools) | 1 |
| GDI.175 `EnumMetaFile`, GDI.176 `PlayMetaFileRecord` | `src/win16_user.cpp` | the records of a 16-bit metafile | OLECLI.DLL, RICHED.DLL | 1 |
| GDI.308 `GetOutlineTextMetrics`, GDI.412 `IsDCCurrentPalette`, GDI.100 `LineDDA`, GDI.493 `DeleteEnhMetaFile` | `src/win16_user.cpp` | as their 32-bit counterparts | RICHED.DLL, MSVIDEO.DLL (DrawDib), PKPD.DLL, DDEML.DLL | 1 |
| COMMCTRL.16 `CreateUpDownControl` stops the run | `src/win16_shell.cpp`, `src/x86_updown.cpp` | an up-down control of the 16-bit class `msctls_updown`; the port's own up-down control knows neither the alignment styles nor the `UDM_` messages | DINDI.DLL | 1 |
| KERNEL.700 | `src/ne_loader.cpp` | the stack of a thunked call | COMPOBJ.DLL (16-bit OLE 2) | 1 |
| USER.831 `TranslateCharsetInfo` and GDI32's `TranslateCharsetInfo` from a locale (`TCI_SRCLOCALE`) answer 0 | `src/win98_font_charset.h` | the character set of the locale (Russian: 204), from `LOCALE_FONTSIGNATURE`, which Neo98's locale tables do not carry | MAINCP16 (Keyboard properties) | 1 |
| TOOLHELP `GlobalFirst`, `GlobalNext`, `GlobalEntryHandle`, `ModuleFirst`, `ModuleNext` answer `FALSE`; `TaskFirst` lists the program's own task only | WIN16-TOOLHELP.md | walks KERNEL's global heap, its modules and every task of the session | MSINFO32 (MSISYS.OCX): "16-bit Modules Loaded" is empty | 1 |
| TOOLHELP 50, 53, 55 to 58, 61, 62, 66 to 72, 77 to 86 (`GlobalInfo`, the local heap walks, `ModuleFindName`, the stack traces, `ClassFirst`, `SystemHeapInfo`, `MemManInfo`, `TerminateApp`, `MemoryRead`, `TimerCount`, `TaskSwitch` and the others) | `src/win16_toolhelp.cpp` | answers them | debuggers and system tools of Windows 3.1 | 2 |
| KERNEL 26, 28, 31, 32, 35, 66, 67, 104, 138, 168, 196, 201, 311 answer zero (`GlobalFreeAll`, `GlobalMasterHandle`, `PostEvent`, `SetPriority`, `GetTaskQueue`, `AllocResource`, `SetResourceHandler`, `GetCodeInfo`, `GetHeapSpaces`, `DirectResAlloc`, `SelectorAccessRights`, `ReplaceInst`, `GetSetKernelDOSProc`) | `src/ne_loader.cpp` | carries them out | programs of Windows 3.1 (resource meters ask `GetHeapSpaces`) | 2 |
| MMSYSTEM 601 to 606, the timer functions (`timeSetEvent`, `timeKillEvent`, `timeBeginPeriod`, `timeEndPeriod`, `timeGetDevCaps`, `timeGetSystemTime`) | `src/win16_shell.cpp` | the multimedia timer for 16-bit callers | 16-bit games and players | 2 |
| MMSYSTEM 102 to 111, the joystick functions | `src/win16_shell.cpp` | `joyGetPos`, `joyGetDevCaps`, the capture | 16-bit games | 2 |
| MMSYSTEM 202 to 216, 250, 257, MIDI output; 302 to 313, MIDI input | `src/win16_shell.cpp` | the MIDI devices for 16-bit callers | 16-bit games and sequencers; MSMIXMGR.DLL | 2 |
| MMSYSTEM 351 to 354 (aux), 403, 416 to 420 (`waveOutGetErrorText`, `waveOutSetVolume`, the playback rate, `waveOutBreakLoop`, `waveOutGetID`) | `src/win16_shell.cpp` | as WINMM | 16-bit players and games | 2 |
| MMSYSTEM 800 to 809, the mixer | `src/win16_shell.cpp` | the mixer for 16-bit callers | MSMIXMGR.DLL (installed with games) | 2 |
| MMSYSTEM 1215 to 1222, 1225, 1226 (`mmioGetInfo`, `mmioSetInfo`, `mmioSetBuffer`, `mmioFlush`, `mmioAdvance`, `mmioStringToFOURCC`, `mmioInstallIOProc`, `mmioSendMessage`, `mmioCreateChunk`, `mmioRename`) | `src/win16_shell.cpp` | the buffered file I/O of MMSYSTEM | AVICAP.DLL; 16-bit programs that read and write RIFF files | 2 |
| MMSYSTEM 703, 712, 714 to 717 (`mciGetDeviceID`, `mciExecute`, the yield procedures, `mciGetCreatorTask`), 1100 to 1103 (`DrvOpen` and the other driver calls), 30, 32, 33 | `src/win16_shell.cpp` | as WINMM | 16-bit MCI programs | 2 |
| USER 184 `QuerySendMessage`, 226 `LockInput`, 280 `SetSystemMenu`, 289 `keybd_event`, 299 `mouse_event`, 317 `EnumDisplayMonitors`, 369 `CopyCursor`, 392/393 `SetMenuInfo`/`GetMenuInfo`, 396 `TrackMouseEvent`, 408 `CreateCursorIconIndirect`, 455 `GetIconID`, 456 `LoadIconHandler`, 460/461 the internal window position, 462/463 the child scrolling, 610 `DestroyIcon32`, 622 `ChangeDisplaySettingsEx`, 670 to 676 (`BlockInput`, `SendInput`, the event hooks, `GetWindowModuleFileName`, `GetCursorInfo`, `GetGUIThreadInfo`) | `src/win16_user.cpp` | carries them out | 16-bit programs; no caller on the drive besides WINOLDAP | 2 |
| GDI 71 `EnumObjects`, 173 `GetClipRgn`, 188 `GetTextExtentEx`, 365 `RealizeDefaultPalette`, 445 `CreateDIBPatternBrush`, 490 to 506 (enhanced metafiles), 517 `GetPath`, 607 `GetRegionData`, 608 `ExtCreateRegion`, 615 `GetCharacterPlacement`, the vis-region and DC-state calls of USER (73, 98, 102, 105, 129 to 131, 179, 180, 190 to 192) | `src/win16_user.cpp` | carries them out | 16-bit programs; NMASWIN.DLL of NetMeeting | 2 |
| GDI 201 to 220 (the `dm` calls of the device-independent bitmap driver; PSCRIPT.DRV imports 201, 202, 206 to 210, 212), 230 to 235 (priority queues), 242 `WriteDialog` (UNIDRV, a message box of the spooler on an error), 248, 250, 254, 266 to 274 (the 16-bit spooler calls), 306 to 314 (`GetFontData`, which PSCRIPT and UNIDRV import, `EngineExtTextOut` of UNIDRV for TrueType in its bands) | `src/win16_print.cpp` | serves 16-bit printer drivers | PSCRIPT.DRV and UNIDRV.DLL import some; printing with Notepad, WordPad, Paint and the test page reaches none (PRINTER-DRAWING.md) | 3 |
| KEYBOARD 1 to 4, 9 to 13, 100, 126 to 137 but 132 (the driver interface, `ToAscii`, `OemKeyScan`, `GetKeyboardType`) | `src/win16_shell.cpp` | the keyboard driver | WINOLDAP; 16-bit programs that call the driver | 2 |
| SHELL 166 `PickIconDlg`, 402 | `src/win16_shell.cpp` | the shell dialogs | no caller on the drive | 3 |
| COMMCTRL 3, 5, 7, 13 to 15 (`ShowHideMenuCtl`, `DrawStatusText`, `CreateToolbar`, the drag list) | `src/win16_shell.cpp` | the old common controls | 16-bit programs | 2 |
| COMMDLG 9, 16 | `src/win16_commdlg.cpp` | internal entries | no caller | 3 |
| WIN87EM 2 to 5 | `src/win16_shell.cpp` | the emulator's entries other than `__FPMATH` | no caller on the drive | 3 |
| KERNEL, the Windows 95 additions without a name in KRNL386's tables: 362, 365, 408 to 410, 423, 434 to 451, 456 to 485, 487 to 495, 501, 531 to 543, 560 to 568, 600 to 626, 630, 652, 653, 701 to 705, 750, 802 to 864 | `src/ne_loader.cpp` | thunk and thread support for the 32-bit side | SYSTHUNK.DLL, WIN32S16.DLL, PSCRIPT.DRV, AVICAP.DLL; WINOLDAP | 2 |
| KERNEL 2, 53, 75, 108 to 110, 116, 208 to 237, 316, 327, 329, 339, 340 (`ExitKernel`, `CallProcInstance`, `OpenPathname`, `SwitchStackTo`, `SwitchStackBack`, `PatchCodeHandle`, `InitLib`, KERNEL's own entries for USER and GDI, the debug output) | `src/ne_loader.cpp` | carries them out | programs of Windows 3.0 and 3.1 | 3 |
| `GrayString` with an output procedure, `DrawState` with `DST_COMPLEX` | `src/win16_user_more.inc` | calls the procedure to draw | 16-bit programs | 2 |
| `FormatMessage` (USER.606) with `FORMAT_MESSAGE_FROM_SYSTEM` | `src/win16_user.cpp` | the system's message table | 16-bit programs | 3 |
| `LocalShrink` of another segment than DS | `src/ne_loader.cpp` | shrinks that heap | 16-bit programs | 3 |
| An unmasked floating-point exception at `FWAIT` | `src/ne_loader.cpp` | delivers it to the program's handler | 16-bit programs | 3 |
| INT 1Ah functions other than the clock, INT 21h functions, MSCDEX and DPMI calls the port does not carry | `src/ne_loader.cpp` | DOS and the DPMI host answer | 16-bit programs | 2 |
| Image lists, tree views and list views of the 16-bit COMMCTRL | `src/win16_common_controls.cpp` | the Windows 95 controls for 16-bit callers | 16-bit programs of 1995 and later | 2 |

## 32-bit programs

| Gap | Where | Windows 98 SE | Who | Rank |
| --- | --- | --- | --- | --- |
| `GetLocaleInfoA` has no `LOCALE_FONTSIGNATURE` (58h) | `src/x86_font_charset.cpp`, `src/win98_crt_locale.cpp` | the font signature of the locale | `TranslateCharsetInfo` with `TCI_SRCLOCALE` (MAINCP16) | 1 |
| No lock of the foreground behind `SPI_GETFOREGROUNDLOCKTIMEOUT`; the actions 2000h to 2005h are answered (CONTROL-PANEL.md says otherwise, an earlier state) | `src/x86_user.cpp` | `SetForegroundWindow` of a background process waits for the time without input | programs that bring themselves to the front | 2 |
| `SendInput` with `INPUT_HARDWARE` | `src/x86_user32_gates.cpp` | posts the hardware message | none found | 3 |
| `AlignRects` with more than one rectangle | `src/x86_user32_imports.cpp` | arranges the rectangles | none found | 3 |
| `SetMagicColors` on a device with a palette | `src/x86_gdi32_gates.cpp` | rewrites the system palette | none found | 3 |
| `MultiByteToWideChar` and `WideCharToMultiByte` with UTF-7 | `src/win98_nls.cpp` | converts | none found | 3 |
| `GetDriveTypeA` after `SetFileApisToOEM` with a name outside ASCII | `src/x86_volume_information.inc` | converts the name from the OEM code page | none found | 3 |
| An NT system call through INT 2Eh, other interrupts from 32-bit code | `src/x86_interrupts.cpp` | the fault or the VxD's answer | none found | 3 |

## Behaviour the pages name

| Gap | Where | Windows 98 SE | Rank |
| --- | --- | --- | --- |
| Minimized windows have no width setting (`MinWidth`) | FONT-SIZE.md | takes it from the registry | 2 |
| Pointer trails in the seamless view, where the host's own pointer shows | CONTROL-PANEL.md | draws them | 2 |
| The password of a screen saver was not tried | CONTROL-PANEL.md | asks for it on the way back | 1 |
| The Appearance preview: the client edge in the four extra-large High Contrast schemes at 96 dpi, the Disabled and Selected menu items of High Contrast White (2 pixels further right in Windows) | CONTROL-PANEL.md | as measured | 3 |
| The formatting rectangle of an edit is two points narrower; `EM_SETRECT` from another process | CONTROLS.md | insets the rectangle, cuts it to whole lines, answers 1 | 3 |
| The table of loaded locales has no limit | LOCALES.md | about 64 locales per process, then `GetLocaleInfoA` answers nothing for a new one | 3 |
| A registry value a program wrote is answered at once by the locale functions | LOCALES.md | keeps the values it read | 3 |
| A 32-bit program started by a 16-bit one gets an instance word that is no module | PROGRAM-START-ERRORS.md | the instance of the program's 16-bit module | 2 |
| DirectX 3's DSOUND.DLL plays through its own emulation | DIRECTX-VERSIONS.md | the VxD interface of DSOUND 4.03 with a card's driver | 3 |
| MS-DOS window: `compact` of the clipboard answers 00FF0000h; the property sheet opens from the system menu; a field's `WM_SETFOCUS` passes no `WH_CALLWNDPROC`; the window's frame cannot make it smaller; INT 12h, XMS and the DPMI host of the machine are not those of Windows; marking works with posted clicks | DOS-WINDOW-CLIPBOARD.md, DOS-WINDOW-HOOKS.md, DOS-WINDOW-START.md, DOS-WINDOW-MENU.md | as the page says | 2 |
| The gates of a process are not shared between processes (2 MB each) | HOST-MEMORY.md | (a cost of the host, not a behaviour) | 3 |

## Found by going through Windows 98's own programs

| Gap | Where | Windows 98 SE | Rank |
| --- | --- | --- | --- |
| A printer whose spool data type is EMF (Generic / Text Only and the other UNIDRV printers) on LPT1: or COM1: bands in the program; SPOOL32 does not get the pages as metafiles | PRINTER-DRAWING.md | spools EMF, SPOOL32 plays it | 2 |
| CreateEllipticRgn and CreateRoundRectRgn of an even size are a pixel larger on the right and at the bottom: (150, 1350, 450, 1650) gives the box (150, 1350, 450, 1650), on Windows 98 (150, 1350, 449, 1649); a printed FillRgn shows it | PRINTER-DRAWING.md | the region of Windows 98 | 2 |
| WidenPath's outline differs at the corners (a stroked path of a wide pen on a printer) | PRINTER-DRAWING.md | the outline of Windows 98 | 3 |
| A stop inside an MFC program's window procedure (Paint printing to a printer DC whose call was not built) gives no fault box: creating it runs MFC's CBT hook, whose first API call is not serviced ("Callback interrupted procedure=5f4042dc") | src/x86_fault_box.inc | the fault box | 2 |
| RUNDLL_PrintTestPage with the printer's name prints at once; Windows 98 first shows "Printer Test Page" with the list of printers | PRINTER-DRAWING.md | asks which printer | 3 |
| TrueType text downloaded to a PostScript printer: Neo98 gives PSCRIPT character codes, Windows 98 glyph indices (C1_GLYPH_INDEX), and the font is named otherwise (`MSTT31c437` against `MSTT31c18c00`); the glyphs are the same | PRINTER-DRAWING.md | glyph indices | 3 |
| Paint prints its picture 200 device units high on Apple LaserWriter II NT, Windows 98 201 (Paint's own computation from what it reads of the DC) | PRINTER-DRAWING.md | 201 | 3 |
| DI_APPBANDING, ResetDC of a printer DC, the escapes of a printer DC whose data GDI32 converts | `src/x86_print_document.cpp` | carries them out | 2 |
| The change-password dialog of Passwords (MPREXE.EXE, owned by the sheet in RUNDLL32) is refused the foreground: it opens inactive and takes no keys | `src/x86_activation.cpp` | becomes the foreground window | 1 |
| A program started from Start > Run has no active window in its thread (`GetActiveWindow` 0) while it gets keys; its Print To File dialog then has no owner | ACTIVATION-QUEUES.md | the started program's window is active | 1 |
| Captions shown in the wrong state: the Maintenance Wizard half active after Reschedule, Paint's caption active under its Print dialog, message boxes of Registry Checker and Find People inactive under an active owner | FRAME-PAINT.md | one active caption | 2 |
| Taskbar buttons of their own for Disk Defragmenter's "Scheduled Settings" and Calculator's "Statistics Box" (not measured) | ACTIVATION-QUEUES.md | to measure | 3 |
| The list view has no search by typing (the 16-bit `SysListView` of the Add Printer wizard: G does not go to "Generic") | `src/x86_list.cpp` | goes to the first item that begins so | 2 |
| Windows Help: the Contents tree draws a grey background with white boxes behind its items; after Index, the Search page keeps two rows of the Index list | `src/x86_tree.cpp` | draws the tree in the window colour; repaints the page | 2 |
| An embedded Paint picture in WordPad shows an empty box when it is not active | OLE | shows its picture | 2 |
| WordPad: the lines of Print Preview at Zoom In overlap; Page Setup's sample stays upright in Landscape (not measured) | — | to measure | 3 |
| After Enter pressed a page's button, a property sheet still reports OK as its default | PROPERTY-SHEET-KEYS.md | reports the page's button | 3 |
| A process has 64 USER timers | USER-TIMERS.md | 1000 and more | 2 |
| `STARTUPINFO` flags 8, 10h, 20h, 1000h and 80000000h are refused (error 50) | `src/x86_process_children.inc` | accepts them all, passes them to `GetStartupInfo`, applies none; the console is 80 by 24, the largest window 102 by 37 | 2 |
| `SetWindowLong(GWL_STYLE)` leaves `WS_EX_WINDOWEDGE` as it was | WINDOW-CREATION.md | recomputes it from the new style before `WM_STYLECHANGED` | 3 |
| COMMCTRL's `CreateMappedBitmap` without `CMB_MASKED` | FIRST-START.md | a bitmap twice as wide, the right half the mask | 3 |
| The first start's jobs cost about 35 s of the host's processor: each INF section makes some 115,000 16-bit string calls (`lstrcmpi`, `lstrcpy`, `AnsiUpper`), each a trap into the host | FIRST-START.md | runs them as 16-bit code | 3 |
| A bordered scroll bar control that `SetScrollPos` or `SetScrollRange` redraws is drawn in place | FRAME-PAINT.md | draws the track and thumb through the window DC at client coordinates, one border up and left, until the next paint | 3 |
| Brushes on a display of 16 bits per pixel are one flat colour | CONTROL-PANEL.md | dithers colours the display cannot show between neighbouring levels | 2 |
| Font smoothing at 8 pixels has about half Windows' grey pixels (from 18 pixels they match) | CONTROL-PANEL.md | as measured | 3 |
