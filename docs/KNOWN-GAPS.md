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
| `SetDCHook` keeps a 16-bit program's hook; GDI never calls it, and `GetDCHook` answers the program's procedure and data | `src/gdi.cpp` | calls the hook when the visible region changes (DCHC_INVALIDVISRGN); GetDCHook answers a wrapper of its own | 16-bit programs | 3 |
| GDI 201 to 220 (the `dm` calls of the device-independent bitmap driver; PSCRIPT.DRV imports 201, 202, 206 to 210, 212), 230 to 235 (priority queues), 242 `WriteDialog` (UNIDRV, a message box of the spooler on an error), 248, 250, 254, 266 to 274 (the 16-bit spooler calls), 306 to 314 (`GetFontData`, which PSCRIPT and UNIDRV import, `EngineExtTextOut` of UNIDRV for TrueType in its bands) | `src/win16_print.cpp` | serves 16-bit printer drivers | PSCRIPT.DRV and UNIDRV.DLL import some; printing with Notepad, WordPad, Paint and the test page reaches none (PRINTER-DRAWING.md) | 3 |
| SHELL 166 `PickIconDlg`, 402 | `src/win16_shell.cpp` | the shell dialogs | no caller on the drive | 3 |
| COMMDLG 9, 16 | `src/win16_commdlg.cpp` | internal entries | no caller | 3 |
| WIN87EM 2 to 5 | `src/win16_shell.cpp` | the emulator's entries other than `__FPMATH` | no caller on the drive | 3 |
| KERNEL 2, 53, 75, 108, 109, 116, 208 to 237, 316, 327, 329, 339, 340 (`ExitKernel`, `CallProcInstance`, `OpenPathname`, `SwitchStackTo`, `SwitchStackBack`, `InitLib`, KERNEL's own entries for USER and GDI, the debug output) | `src/ne_loader.cpp` | carries them out | programs of Windows 3.0 and 3.1 | 3 |
| `FormatMessage` (USER.606) with `FORMAT_MESSAGE_FROM_SYSTEM` | `src/win16_user.cpp` | the system's message table | 16-bit programs | 3 |
| A library that loads itself (flag 0800h of the NE header) is refused with error 11 (`Win16Place`); a program of that kind starts (`src/win16_self_load.cpp`) | `src/ne_loader.cpp` | loads segment one and calls the library's loader | no such library seen | 3 |
| `GetProcAddress` (KERNEL.50) of a module that is not a library: KRNL386's code answers NULL after `GetExePtr` when bit 8000h of the module's flags is clear; Neo98 looks the entry up in a program's module as well (read from the code, not measured) | `src/ne_loader.cpp` | answers NULL | 16-bit programs that look up an export of a program | 3 |
| `LocalShrink` of another segment than DS | `src/ne_loader.cpp` | shrinks that heap | 16-bit programs | 3 |
| An unmasked floating-point exception at `FWAIT` | `src/ne_loader.cpp` | delivers it to the program's handler | 16-bit programs | 3 |
| INT 21h 26h (create a PSP), 31h (stay resident) and 55h (a child's PSP); DPMI 0300h to 0302h for real mode code other than DOS (INT 21h), the clock (1Ah), the multiplex interrupt (2Fh) and DOS's case map routine; DPMI 000Dh, a descriptor of the program's choosing, which is refused; INT 2Fh 168Ah "MS-DOS", the vendor entry with the LDT's selector, which is not offered (DSKAPI16 then does without) | `src/win16_dos.cpp` | carries them out (WIN16-INTERRUPTS.md) | 16-bit programs; of the drive's, DSKAPI16 asks for 168Ah and does without | 3 |
| SETUPX's real mode routine that raises INT 2Fh 1615h (bytes 06 1E 60 8C C8 8E D8 B8 15 16 CD 2F) is not recognized (`Win16SetupxRealModeCall`) | `src/ne_loader.cpp` | runs it in the virtual machine | Windows' own setup (W98SETUP.BIN, and WINSETUP.BIN of Windows 95) at its start | 3 |
| The interrupt table of real mode (DPMI 0200h, INT 21h 35h through 0300h) is empty, and DOS3Call does not pass a handler of INT 21h the program set | `src/win16_dos.cpp` | the vectors of DOS and the BIOS; DOS3Call goes through the program's handler | 16-bit programs that hook DOS | 3 |
| INT 21h 440Dh 0860h (the device's parameters), 7305h (absolute sectors) and 71A8h's AX; 1Ch's DS:BX names the media byte | `src/win16_dos.cpp` | answers the disk's geometry and sectors; 71A8h answers AX 5 or 6 (not understood); 1Ch's DS:BX names a 0 | 16-bit disk tools (the drives here are folders without sectors) | 3 |
| On Linux x64 the high word of ESP in 16-bit code on a 16-bit stack is what the host's stack pointer had: the direct engine enters the guest with IRETQ, which loads SP alone (`tools/host_direct_cpu.inc`, `neo98_direct_enter`); the 16-bit gates read SP alone | `tools/direct_bridge.S` | keeps the high word the program left there | 16-bit code that uses ESP on a 16-bit stack (none found that fails) | 3 |
| SHELL.400 shows the Format dialog of a drive it can format | `src/win16_shell.cpp` | dialog 401 of SHELL.DLL with DSKMAINT's options | no drive here can be formatted (a floppy could) | 3 |

## 32-bit programs

| Gap | Where | Windows 98 SE | Who | Rank |
| --- | --- | --- | --- | --- |
| CreateRoundRectRgn with a negative corner width and a corner higher than the rectangle | `src/gdi_region_brush.inc` | makes the corner lower (measured with -6, 6 at heights 2 to 5) | none found | 3 |
| A journal record hook also hears the move USER makes at the pointer when a window of the top level appears elsewhere | `src/x86_app.cpp` (`PointerMoveInPlace`) | records the move after a window goes, not this one (HOOK-TYPES.md) | NetMeeting's whiteboard | 3 |
| An NT system call through INT 2Eh, other interrupts from 32-bit code | `src/x86_interrupts.cpp` | the fault or the VxD's answer | none found | 3 |
| `AttachThreadInput` does not join the input state of two threads: after attaching to a thread of another process, `GetFocus` answers 0 instead of that thread's focus window | `src/x86_user32_imports.cpp` (`AttachThreadInput`), `src/x86_app.cpp` (`GetFocus`) | the attached thread's focus (Display Properties' box Colors, `tools/sheet_mnemonic_fixture.c`) | programs that read or set another program's focus (macro and accessibility tools) | 3 |
| `EnumThreadWindows` with a thread of another process enumerates nothing and answers 0 | `src/x86_windows.cpp` | (not measured; documented to enumerate that thread's windows) | none found | 3 |
| The sheet a 16-bit program gets from COMMCTRL, and the MS-DOS program pages, do not send `PSN_QUERYINITIALFOCUS` when a page becomes the current one | `src/x86_property_sheet.cpp` (`FocusPage`) | COMCTL32 sends it (PROPERTY-SHEET-KEYS.md); the 16-bit COMMCTRL does not | none found | 3 |
| DDEML: `XTYP_ADVSTART` is refused, so there are no advise links | `src/x86_dde.cpp` (`DdeClientTransaction`) | the server sends the item at every change | none found | 3 |
| `DdeConnectList` finds the servers of the process alone; `DdeConnect` finds those of other processes and servers without DDEML too | `src/x86_dde.cpp` | both ask every window | none found | 3 |
| KernelEx (4.5.2 and before) stays off: its DLL is refused at the start of MPREXE.EXE, as KernelEx refuses itself in the safe mode, its functions are not there, and its own check after the installation says that it "has not been properly installed" (`PatchesOriginalKernel`; `tools/test_kernelex_host.py`) | `src/x86_modules.cpp` | KernelEx searches the code of Microsoft's KERNEL32.DLL for instruction patterns, takes KERNEL32's internal tables and functions from them and changes KERNEL32 through a VxD; Neo98's KERNEL32 has neither that code nor those tables | programs for Windows 2000 and later that need KernelEx | 2 |

## Behaviour the pages name

| Gap | Where | Windows 98 SE | Rank |
| --- | --- | --- | --- |
| Pointer trails in the seamless view of macOS: written (`tools/host_seamless.mm`), not yet built or seen on a Mac; the X11 and the Wayland host show them | CONTROL-PANEL.md | draws them | 2 |
| Paint's sizing handles around the picture are black, Windows 98 draws them navy (000080h) at 256 colours | GDI-COMPARE.md | navy handles | 3 |
| The `WM_NCPAINT` of a window uncovered by a window that goes (`ShowWindow(SW_HIDE)`, `DestroyWindow`) passes the part of the window that came into view | FRAME-PAINT.md | the whole box of the window that went, also beyond the window uncovered (`tools/frame_region_fixture.c`, `pos.uncover`) | 3 |
| `WM_GETICON` with `ICON_SMALL` for a window that was given only a large icon of the system answers the small copy the caption draws | MDI-CHILDREN.md | answers none (`tools/child_icon_fixture.c`) | 1 |
| The Appearance preview: the client edge in the four extra-large High Contrast schemes at 96 dpi (`DrawMenuBarTemp` already draws as Windows there) | CONTROL-PANEL.md | as measured | 3 |
| The formatting rectangle of an edit is two points narrower; `EM_SETRECT` from another process | CONTROLS.md | insets the rectangle, cuts it to whole lines, answers 1 | 3 |
| The table of loaded locales has no limit | LOCALES.md | about 64 locales per process, then `GetLocaleInfoA` answers nothing for a new one | 3 |
| A 32-bit program started by a 16-bit one: the word that stands for its module is no selector of a module database, which cannot be read | PROGRAM-START-ERRORS.md | the selector of the 16-bit module database ("NE", the flags 8030h, the version at 3Eh) | 3 |
| DirectX 3's DSOUND.DLL plays through its own emulation | DIRECTX-VERSIONS.md | the VxD interface of DSOUND 4.03 with a card's driver | 3 |
| MS-DOS window: at 640 x 480 a PIF of 43 or 50 lines with the font Auto opens with Auto's choice for the opening area (3 x 5 or 4 x 6), where Windows 98 opened both 492 x 459 with 6 x 8 (the rule not found; the measuring boot kept no hook lines) | DOS-WINDOW-START.md ("The font Auto") | as the page says | 2 |
| MS-DOS window, the DOS machine: EMS 4.0 details, measured (DEBUG's XS shows the handles and the mappable pages) (28 mappable pages with 24 of conventional memory, 15 alternate map register sets of 5Bh, 58h bytes for a map and 11 for a page, 255 handles, 5Ch and 5D00h, no data from the IOCTL read of EMMXXXX0; Neo98's driver answers as DOSBox's); 71A8h and 71AAh; the state of the mouse driver (0015h: 0228h bytes, Windows 01A3h); the box of a DOS box ended for a fault of Windows' own DOSMGR (an invalid page with "Faulting component") | DOS-WINDOW-MEMORY.md | as the page says | 3 |
| MS-DOS window, the DOS machine: DOSBox's EMS driver answers VCPI (INT 67h DExxh), so a program that asks for it runs, and CauseWay takes VCPI instead of the DPMI host; a data access beyond a segment's limit raises no fault in DOSBox's processor cores (a DJGPP program's write beyond DS gets no SIGSEGV) | DOS-WINDOW-MEMORY.md | offers to run a VCPI program in MS-DOS mode; the processor faults | DOS extenders that try VCPI before DPMI; programs that count on the fault | 3 |
| Input typed ahead of a program that does not read it: the input queue of a process holds 256 packets (a key is two) and drops what comes on top without a sound (`EnqueueInput` in `src/x86_app.cpp`) | `tools/test_input_burst_host.py` | drops it too and beeps; the size of its system queue is not measured | 3 |
| The gates of a process are not shared between processes (2 MB each) | HOST-MEMORY.md | (a cost of the host, not a behaviour) | 3 |

## Found by going through Windows 98's own programs

| Gap | Where | Windows 98 SE | Rank |
| --- | --- | --- | --- |
| Captions shown in the wrong state, seen in a walk under Explorer: the Maintenance Wizard half active after Reschedule, Paint's caption active under its Print dialog, message boxes of Registry Checker and Find People inactive under an active owner. Not reproduced with the programs started alone (Paint's Print dialog by Ctrl+P, the menu and the mouse, Registry Checker's box: one active caption); the deactivation of the old foreground during a wait for a `SendMessage`, one cause of mixed captions, is gone; nor with Paint's Print dialog under Explorer with Paint's threads slowed by `NEO98_TEST_TURN_PAUSE` (100 ms a turn) | FRAME-PAINT.md | one active caption | 2 |
| A print job's user and computer name are empty: the spooler's shadow file `NNNNN.SHD` carries "" twice where Windows has the logon and the computer name (152 bytes against 162 on the machine of the measurement) | PRINTER-DRAWING.md | the names of the logon and of the computer | 3 |
| TrueType text downloaded to a PostScript printer: Neo98 gives PSCRIPT character codes, Windows 98 glyph indices (C1_GLYPH_INDEX); the glyphs are the same. The font's name (`MSTT31` and a number) is PSCRIPT's global atom of the font's description and differs from session to session | PRINTER-DRAWING.md | glyph indices | 3 |
| `ExtEscape(GETEXTENDEDTEXTMETRICS)` of a printer DC whose font is a TrueType font answers 0 | PRINTER-DRAWING.md | GDI.EXE fills EXTTEXTMETRIC from the font's outline metrics (EM square 2048, ascent, x-height, sub- and superscript, underline and strikeout) | 3 |
| Windows Help: the hint of the Contents page says "Click a book, and then click Open" for a file whose first item is a topic (IMGHELP.HLP, MPLAYER2.HLP) | WINDOWS-HELP.md | "Click a topic, and then click Display" | 3 |
| An embedded Paint picture in WordPad shows an empty box when it is not active. Not reproduced: a picture embedded through OLE is drawn from the cache as in Windows (`tools/test_ole_picture_host.py`), and the bitmap records of a metafile play as Windows' now (METAFILES.md); how WordPad came to it is not known | OLE | shows its picture | 2 |
| WordPad's Print Preview after Zoom In: Windows draws the text in a smaller font and the margins as dashed lines, Neo98 neither (the fonts it selects through its mapping answer as in Windows, `tools/test_mapped_font_host.py`); Page Setup's sample turns in Landscape as in Windows, its greeked text differs (`tools/wordpad_preview_fixture.c` measures both) | — | as measured | 3 |
| Siblings that overlap without `WS_CLIPSIBLINGS`: one that moves or is shown again sends the siblings it uncovers no `WM_PAINT`; at a parent's first show all children get `WM_ERASEBKGND` before the first `WM_PAINT`; the window under an EDIT gets one `WM_PAINT` more (the pixels are Windows') | WINDOW-ORDER.md | `WM_PAINT` for the uncovered part; erase and paint window by window | 3 |
| `GetLargestConsoleWindowSize` answers 80 by 25 | `src/x86_console.inc` | the columns and rows of the window's font that fit the screen: 102 by 37 at 640 by 480 with the first font; WINOLDAP's automatic font gets smaller as the window grows, and the answer with it (153 by 62, then 306 by 94; 386 by 124 at 800 by 600, 498 by 166 at 1024 by 768; measured, `tools/console_window_fixture.c`) | 3 |
| A console program started without CREATE_NEW_CONSOLE by a program that has no console shows no window. A console in an MS-DOS window (the prompt, Start > Run) has one, but it is of the DOS machine's process, not of the program's own | DOS-WINDOW-CONSOLE.md, `src/x86_console.inc` | a visible window of class tty with the console's title, of the program's own process, style 16CF0000h, extended 110h, 492 by 309 for 80 by 24 at 640 by 480 (measured, `tools/test_console_window_host.py`) | 3 |
| The shared folders of the network come from the host, not from the Client for Microsoft Networks: no `net use` and `net view`, no `\\server\share` inside a DOS program (it sees a share by its letter), no network printers, no sharing of its own folders; no NetBIOS and no IPX/SPX | NETWORK-AND-FILES.md | its redirector (VREDIR) and server over NetBIOS on TCP/IP, IPX or NetBEUI; file sharing with old computers and games that only know IPX need it | 3 |
| GetWindowText of a drop-down list combo box of another process answers the item it shows | `src/x86_combobox.cpp` | the text the box was created with: USER's combo box never changes its window text (measured, `tools/test_window_text_host.py`) | 3 |
| Font smoothing at 8 pixels: three pixels of Arial where two glyphs overlap are a level off (`tools/test_smooth_glyph_host.py`) | CONTROL-PANEL.md | as measured | 3 |
| A ring of `\\.\QUARTZ.VXD` whose half is not a multiple of four pages answers -1 on Apple Silicon (FEXCore shares host pages of 16 KiB); QUARTZ.DLL asks for multiples of 64 KiB | DIRECTSHOW.md | any number of pages | 3 |
| RDTSC counts nanoseconds, so a program that times the processor with it (DxDiag's System page) finds about 1 GHz | `tools/host_native_cpu.cpp` | the processor's own counter, at the machine's real clock rate | 3 |
| DxDiag's Input page lists no Input Related Devices ("n/a") | — | (not measured; a real machine lists its keyboard and mouse under PS/2 or USB Devices) | 3 |
| C:\WINDOWS\TASKS opened by its path is a plain folder (DESKTOP.INI and the .job file shown as files); through My Computer or the Start menu it is the Scheduled Tasks view. MSTASK.EXE marks the folder, and the cleanup of the drive takes its RunServices entry out on purpose (`tools/win98_folder.py`) | `tools/win98_folder.py` | the Scheduled Tasks view by either way | 3 |
| `GetTextFaceA` of a font made as "Helv" or "Tms Rmn" answers MS Sans Serif and MS Serif; the other names of GDI.EXE's own alias table (ArialPS, Arial MT, TimesNewRomanPS, Times Roman, Bookman, Palatino, ...) are not known to `CreateFont` and the enumeration, only WIN.INI's `[FontSubstitutes]` | GDI-COMPARE.md | answers "Helv" and "Tms Rmn" (measured); the table (not measured) | 3 |
| `GetScrollInfo` of the hidden horizontal bar of a list box without an extent answers 0 to 100 and page 0 | CONTROLS.md | 0 to 0, page 1 (measured) | 3 |
| A bitmap new from `CreateCompatibleBitmap` is black; COMCTL32's drag image of a 16-colour image list at 16 bits and more mixes with one, so the dragged image is darker than in Windows (`tools/test_shell_walk_host.py` at 32 bits: 007F00h for 00FF00h) | `src/gdi_bitmap.inc` | holds whatever its memory held before; the drag image differs from drag to drag (DRAG-AND-DROP.md) | Explorer's drag and drop of files at more than 256 colours | 3 |
| Three of the 32768 cells of DIBENG's inverse colour table differ for a table of 256 odd colours: Windows holds an entry a little farther from the cell's centre than the nearest (DIB-DEPTHS.md) | `src/gdi_dib_api.inc` (`BlitDib`) | 5078D8h, 881860h, A8E850h (`tools/test_image_list_colors_host.py`) | none found | 3 |
| `\\.\enable`: control code 101h writes nothing; when Num Lock makes MouseKeys inactive the state is posted once, not twice (ACCESSIBILITY.md) | `src/x86_accessibility.inc` | 30h, 2, 2, 1F4h; a second post a second or more later (measured) | 3 |
| The confirmation box of the accessibility hot keys: the process its Settings button starts is named rundll32.exe (Toolhelp's `szExeFile`) as the command line has it (ACCESSIBILITY.md) | `src/x86_accessibility.inc` | RUNDLL32.EXE, as the 16-bit `WinExec` of `ENABLE3.DLL` finds the file (measured) | 3 |
| WinEvents USER does not raise yet: `EVENT_OBJECT_CREATE` of a child window, `EVENT_OBJECT_VALUECHANGE` of an edit created with text, the caret's `HIDE` and `SHOW` around `EM_SETSEL` (HOOK-TYPES.md) | `src/x86_win_event.cpp` | as measured | 3 |
| Dr. Watson: the kernel's drivers and VxDs of its snapshot are empty (the VxD hands out no address inside VMM), a 16-bit program's fault goes to Windows' box, and the program ends when Dr. Watson's box is closed where Windows 98 left it running (DR-WATSON.md) | `src/x86_drwatson.cpp` | as measured | 3 |
| Restart in MS-DOS mode: the title and the icon of the question before MS-DOS mode and of the box of a program that did not close (not measured; Neo98 takes the program's title and the exclamation mark); in the machine its DPMI host, Close (168Fh) and the clipboard (17xxh) still answer, which Windows' MS-DOS mode would not (not measured); "Exit To Dos.pif" as Neo98's PIFMGR makes it has 512 and 128 KB in the memory words of its old and 386 sections (Windows 98: 640 and 0), "pifmgr.dll" for the icon ("PIFMGR.DLL") and the cell 7 x 12 in its FNT group (0 x 0) | DOS-WINDOW-START.md | as the page says | 3 |
