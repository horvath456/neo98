# How the window of a DOS program starts

What Windows 95 OSR2 and Windows 98 SE do when a Windows program starts a DOS
program, measured with `tools/dos_title_fixture.c` (PIFMGR's answers through
SHELL32's PifMgr_OpenProperties, GetProperties and SetProperties, and the
windows of programs started by WinExec, ShellExecute and CreateProcess):

- **The settings.** PIFMGR takes the program's PIF where it finds it first
  (below); without one, the program's line of WINDOWS\INF\APPS.INF
  (`src/win98_apps_inf.h`): its title from [Strings], its icon (PROGMAN.EXE
  when the line names no file), the other file of the line, the program's
  folder as working folder unless the line's fourth field is 1, and the
  record says PRGINIT_INFSETTINGS (4000h). So C:\WINDOWS\COMMAND.COM is
  "MS-DOS Prompt", EDIT.COM "MS-DOS Editor" (pifmgr.dll,12, ATTRIB.EXE),
  BASIC.COM "Microsoft Basic" (PROGMAN.EXE,6, its own folder). A program in
  neither gets PIFMGR's defaults (PRGINIT_NOPIF, 1000h), "Close on exit" only
  for the command interpreter.
- **Where the PIF is.** Measured with `tools/dos_pif_search_fixture.c`
  (PIFs of their own titles in eight folders, the program started again
  each time the PIF it took was taken away): `<name>.PIF` in the current
  folder of the starting process, beside the program, in WINDOWS\PIF, in
  the Windows folder, in WINDOWS\SYSTEM, in the folders of PATH, in this
  order; never beside the program that starts it, nor in C:\ but as the
  current folder (which is how a program in C:\ found C:\COMMAND.PIF for
  COMMAND.COM). Started by its name alone ("COMMAND.COM", found on PATH),
  Windows looked in the current folder, WINDOWS\PIF, WINDOWS\SYSTEM and
  then the Windows folder, nowhere else. Neo98's PIFMGR (`Win98PifMgr::Open`)
  looks in these orders, the PATH of the process from its environment
  (Neo98's has C:\WINDOWS\SYSTEM where Windows' has C:\WINDOWS\COMMAND);
  its DOS process tells the name alone by the command line it was started
  with. Before, Neo98 looked beside the program and in WINDOWS\PIF only,
  and later in the order of a full path also for the name alone.
- **The working folder.** Where the PIF names none, the program starts in the
  current folder its process got from CreateProcess: a COMMAND.COM started by
  WinExec from a program in C:\WINDOWS\SYSTEM shows that folder. Neo98 does
  the same for a program started by another process; a DOS program the host
  starts itself starts in its own folder.
- **The parameters.** A program started by its own name with parameters gets
  them, also with a PIF of its own beside it.
- **The title.** The PIF's title, or the program's name without one, with
  parameters or without, by WinExec, ShellExecute or CreateProcess, also
  by its name alone (measured with `tools/dos_resize_fixture.c`). A PIF
  of the program's own that sets the size of the environment (Memory page)
  has Windows start the program through COMMAND.COM, as its environment
  shows (CMDLINE, `docs/DOS-WINDOW-MEMORY.md`): the title is then the PIF's
  title and the program's name, "TENV - TENV", for as long as it runs, with
  or without parameters; conventional, XMS and "Close on exit" alone do not
  do that. (dos_settings_effect_fixture's PIF with all of these was
  "SETPIF - SETPIF"; its parameters had nothing to do with it.) Neo98
  names it so (`via_shell` in `src/x86_dos_vm.cpp`) and sets CMDLINE.
- **The command interpreter.** A PIF of COMMAND.COM (the MS-DOS Prompt's
  C:\WINDOWS\COMMAND.COM) has the DOS machine run that file, as MS-DOS mode
  does (below): its banner, its prompt and its answers are Windows 98's
  ("Bad command or file name", "Invalid drive specification", `ver`:
  "Windows 98 [Version 4.10.2222]"; `tools/test_dos_prompt_shell_host.py`).
  Before, the machine ran its own shell for it, whose answers were DOSBox's
  ("Illegal command", "Drive D does not exist! You must mount it first").
  A batch file runs in the same COMMAND.COM (`COMMAND.COM /C`, as Windows
  98 starts one), and COMSPEC and PATH are the session's, so a program that
  runs COMMAND.COM by COMSPEC gets Windows' own too
  (`docs/DOS-WINDOW-MEMORY.md`). The window ends with the code of the
  batch file's last program, as before; a batch file of ECHO on ends with
  COMMAND.COM's prompt line, which keeps the window as "Finished - ". What
  the machine's shell still runs, the autoexec with the PIF's batch file and
  the batch file of a game machine (its states start it over through that
  shell), answers in Windows' words. Before, a
  batch file ran in the machine's shell, COMSPEC named it
  (Z:\COMMAND.COM) and PATH ended with its drive Z:, so `mount` worked in
  a batch file or a program's "DOS shell".
- **Drives that come later.** A drive mounted while a DOS window is open (a
  folder the Mac's Finder mounts as D:, a folder of the host's menu) is
  there in that window from its next frame on, as in a DOS box of Windows
  98. A letter the window has already stays as it is, also when the host
  puts another folder behind it (a program may run from it): only windows
  started after that see the new folder, unless the Windows side keeps the
  drive's files (a game machine's layers), which follow the medium. Before,
  a window had only the drives there were when it started.
- **The end.** When the program ends, the window closes if "Close on exit"
  is set; otherwise it stays as "Finished - " only when the program has put
  something on the screen. A program that never wrote to it closes its
  window all the same: a program without a PIF that reads keys and ends, and
  one whose own PIF has "Close on exit" off, started by WinExec,
  ShellExecute of the program or of its PIF, or CreateProcess, went; the
  same PIF with a program that prints a line, and a batch file of its own
  PIF that echoes one, stayed as "Finished - Own PIF". Neo98 keeps the same
  rule: a window whose text screen has had nothing but blanks, and no
  graphics mode, closes at the end. A program that ends at the last key of a
  paste is a case of its own (`docs/DOS-WINDOW-PASTE.md`).
- **The window and its text area.** WINOLDAP's window has the styles of
  WS_OVERLAPPEDWINDOW and WS_CLIPCHILDREN (16CF0000h once visible) and
  WS_EX_ACCEPTFILES (110h with USER's WS_EX_WINDOWEDGE), so its frame
  sizes it like any window, four pixels wide; a file dropped on it has its
  name typed into the program (the first one, in the OEM characters). The
  text lies in its child "ttyGrab" (WS_CHILD, WS_EX_CLIENTEDGE) below the
  toolbar, which fills the rest of the client area: four pixels wider and
  higher than the cells, the sunken edge of two pixels on every side, the
  cells at the top left of its client area, black beside and below them:
  80 x 25 cells of 6 x 8 in 484 x 204 (Windows 95), of 6 x 10 in 484 x 254
  (Windows 98, the same program at 640 x 480). The scroll bars are the
  child's. Before, Neo98's window had neither the sizing frame nor the
  child and drew a black margin of four pixels.
- **A size asked of the window.** Measured with
  `tools/dos_resize_fixture.c` (SetWindowPos larger, smaller by steps, very
  small, back, maximized and restored; the font Auto and the raster font
  8 x 12; then the keys of Size): every new size chooses the font Auto
  again for the area it asks (as below, the area of the window asked, not
  of the window it becomes), and the window is then no larger in either
  direction than the text with the edge, the toolbar and the scroll bars
  that direction needs. A direction smaller than the text keeps the size
  asked and the text area shows a scroll bar for it; with one bar the
  other direction loses the bar's 16 pixels, and may need its bar too. At
  640 x 480 in Windows 98 the window of Auto opened 492 x 309 (6 x 10),
  became 572 x 359 asked 612 x 399 (7 x 12), 412 x 259 asked 442 x 278
  (5 x 8), 188 x 154 asked 246 x 154 (2 x 4 with a vertical bar), stayed
  492 x 154 with both bars (6 x 8); the window of 8 x 12 opened at the size
  USER gives CW_USEDEFAULT with the toolbar, 492 x 349, with both bars, and
  never grew beyond 652 x 359. Dragging an edge chooses in the same way.
  USER's frame tracking proposes, at every step, the rectangle the drag
  began with moved by the whole way of the pointer, whatever WM_SIZING
  gave back before (measured in Windows 98 SE and 95 OSR2 with
  `tools/dos_window_fixture.c`, "track": a window that cut its width to
  whole 50 pixels was proposed 420, 440, 460, 480, 500 and 490 for the
  mouse); an arrow key of Size moves the edge by 9 pixels (409, 418, then
  409 for Left), as Neo98 does now (`src/user_frame_track.inc`; before, 8).
  The keys of Size on the MS-DOS window (`tools/dos_resize_fixture.c`,
  "key"): the hooks of `tools/dos_size_hook_fixture.c` saw every
  WM_SIZING in Windows 98 SE ("dossize" of `tools/dos_window_fixture.c`).
  WINOLDAP chooses Auto for every rectangle it is given and gives back
  the text's size where that is smaller: taking the bottom edge up, 332 x
  207 came back 252 x 184 (3 x 5), 332 x 180 came back 172 x 159 (2 x 4).
  USER proposes the edge that moves where the drag began moved by the
  whole way, and the other edges where the window's last answer put them:
  the next proposal was 252 x 207, then 172 x 180 (for the left edge, the
  height 284 the window had given back). So the window ends 172 x 126 with
  2 x 4; an area with nothing in one direction keeps the cell chosen
  before (the right edge taken out from 172 x 27 ended 188 x 27, 2 x 4 with
  the vertical bar). Windows 95 keeps the width (332 x 101 there). Neo98
  does the same now (`TrackTo` in `src/user_frame_track.inc`,
  `DosVmAutoChoice`); before, USER proposed the edges the drag began with,
  and the window stayed 332 x 126 with 4 x 6. Neo98 asks
  the same of its window as the rest of this paragraph says (`DosVmAsk`,
  `DosVmFit`, `DosVmLayout` in `src/x86_dos_vm.cpp`; the child is
  `DosVmGrabMessage`, which scrolls by its bars, and Scroll of the system
  menu moves the view with the keys). The scroll bars of a text area with
  no height: WINOLDAP takes the text area from the window's size less the
  frame, the toolbar and the edge, without a floor (a window 27 high has
  one 32 pixels less than nothing), decides the bars (the horizontal one
  where the text is wider, the area then 16 lower; the vertical one where
  it is higher, the area then 16 narrower and the width asked again),
  writes them into the text area's style and gives SetScrollInfo the area
  as the page of each bar the style has (`WINOA386.MOD`, its handler of
  WM_WINDOWPOSCHANGED). USER takes a page below nothing as the whole range
  and hides the bar, but only where the bar's record changed: the bottom
  edge taken up to nothing (172 x 27) showed the horizontal bar alone in
  Windows 98 SE and 95 OSR2, the vertical bar's page going from 51 to the
  range, and the right edge then taken out (188 x 27) the vertical bar
  alone, its page staying the range. Neo98 does the same now
  (`DosVmLayout`, again only for a new size); before, it took the area
  from the client area, no less than nothing, and showed both bars for
  172 x 27.
- **A size chosen in the toolbar's box.** Measured in Windows 98 SE and 95
  OSR2 with `tools/dos_window_fixture.c` ("box", "more"), at 640 x 480:
  WINOLDAP takes the item of the box when its list closes (CBN_CLOSEUP);
  sent by another program, CBN_SELCHANGE, CBN_SELENDOK, CBN_SELENDCANCEL
  and CBN_DBLCLK changed nothing (the box showed the item, the font
  stayed). The window then becomes as large as the text in the new size,
  no larger than the work area with six pixels more on each side, and is
  moved into that area: 4 x 6 from 22,22 made it 332 x 209 there, 8 x 12
  -6,22 652 x 359, 10 x 18 and 12 x 16 -6,-6 652 x 464 with both scroll
  bars, 7 x 12 after them 572 x 359. A window smaller than its text, with
  scroll bars, keeps its size as the limit (8 x 12 or 10 x 18 in a window
  sized 300 x 200 stayed 300 x 200). SetWindowPos may make the window
  larger than the screen afterwards, up to the whole text: 2000 x 2000
  asked after 10 x 18 gave 812 x 509 at -6,-6. Maximized, the window is
  as large as the text up to the maximized size (4 x 6 at -4,-4 332 x 209,
  10 x 18 648 x 460) and stays maximized. Auto chosen in a window that
  showed 4 x 6 kept it. Neo98 does the same (`DosVmChooseFont`, and
  WM_GETMINMAXINFO of the window, which lets it be as large as its text);
  Auto is chosen for the window as it is. Before, Neo98 took the item at
  every CBN_SELCHANGE (so at every arrow key in the open list), made the
  window as large as its text but no larger than the work area, chose
  Auto for the window USER makes, and kept SetWindowPos within USER's
  largest tracking size (652 x 492).
- **Where it opens.** Every MS-DOS window takes the place USER gives
  CW_USEDEFAULT, in the one sequence of default places all windows of the
  top level take: windows of a program and MS-DOS windows started between
  them opened at 0, 22, 44, 66, 88 and from 0 again in Windows 98 and 95
  ("place"). Before, Neo98's second MS-DOS window cascaded from 64,55 by a
  place of its own. A program with a PIF of its own keeps the window's
  place in the PIF's WIN group when the window goes: a window moved to
  40,30 and sized 412 x 259 whose program ended with "Close on exit" left
  its cells (80, 25), the text area (400 x 200), the window (412 x 259),
  the length 22, flags 0, SW_SHOWNORMAL, -1,-1, -1,-1 and the normal place
  40,30,452,289; the next start opened there at that size, Auto chosen for
  it. A program without a PIF of its own keeps nothing. A new PIF of
  PIFMGR has only the flags 3 and the length 22 in the group (Neo98's had
  80, 25, 560, 300, 572 and 359, from the MS-DOS Prompt's PIF of the
  drive). The group holds what GetWindowPlacement answers, the 22 bytes of
  a WINDOWPLACEMENT of 16 bits ("maxplace", a PIF of its own that PIFMGR
  wrote for a changed Program group): a window closed as it opened kept
  80 25 480 250 492 309 22 0 1 -1 -1 -1 -1 0 0 492 309; one moved to
  40,30, sized 412 x 259 and closed maximized kept 80 25 640 350 412 259
  22 2 3 -1 -1 -4 -4 40 30 452 289 (the maximized text area, the normal
  size, WPF_RESTORETOMAXIMIZED, SW_SHOWMAXIMIZED, the maximized place) and
  opened maximized again, restored to 40,30 412 x 259; closed restored it
  kept flags 0, SW_SHOWNORMAL and the maximized place -4,-4. Neo98 keeps
  and takes the place the same way (`DosVmKeepPlace`, from
  GetWindowPlacement; only with "Restore settings on startup", flWinInit
  bit 0 clear, which was not varied); before, it kept nothing of a window
  closed maximized and opened it normal. PIFMGR of Windows answered 38 to a
  program that wrote the WIN group through PifMgr_SetProperties and kept
  nothing of it, not even a new PIF ("more": WSET.PIF; the PIFs of the
  "win" part were never made for that reason, and those windows kept
  nothing); Neo98's PIFMGR does the same now (it kept the group before).
- **The sizes of the Font page.** PIFMGR's list, and the box of the
  toolbar with the same items: Auto first (item data FFFEh, its string
  begins with a byte 01h), then the sizes by width and height, the text
  "\t 8\tx\t12" (tabs for the columns of the owner drawn list). PIFMGR
  enumerates the family "Terminal": the system's OEM font first
  (oemfonts.fon, VGAOEM.FON's 8 x 12), then the WOAFont's sizes in the
  order of its file (DOSAPP.FON: 4 x 6, 5 x 12, 6 x 8, 7 x 12, 10 x 18,
  12 x 16, 8 x 8; its 8 x 12 is a size already there), then the TrueType
  sizes; a raster size's item data is eight times its place in that table
  (8 x 12 is 0, 4 x 6 8, 8 x 8 38h), a TrueType size's its height in the
  high word and eight times its place after the raster ones in the low
  word (2 x 4 is 40040h, 13 x 22 1600B8h). A TrueType size with the cell
  of a raster size is not listed (4 x 6 and 7 x 12 in Windows 98, 5 x 12
  and 10 x 18 in Windows 95), so Windows 98 lists 22 sizes and Auto,
  Windows 95 14 and Auto. Neo98 builds the same table (`DosVmFontSizes`)
  for both lists; before, it listed the raster sizes and then all
  TrueType ones (25) with the cell in the item data.
- **The font "Auto".** WINOLDAP asks PIFMGR (its ordinals 32 to 37, which
  it loads by number) for the font of the window; for Auto PIFMGR scores
  every size of the list, the raster sizes of WOAFont and the TrueType sizes
  of TTInitialSizes, by how its text of 80 x 25 cells fills an area, in each
  direction 1000 - 1000 x text / area where it fits and 6000 - 1000 x area /
  text where it does not, a TrueType size one more, and takes the least (the
  same code in both versions). The area, measured with
  `tools/dos_auto_font_fixture.c` at 640 x 480, 800 x 600, 1024 x 768 and
  1280 x 1024 and a hook that saw every size WINOLDAP gave the window:
  maximized, the work area below the caption and the toolbar; a window that
  opens, the client area of the window USER makes for CW_USEDEFAULT (three
  quarters of the work area's width, at least 492, and three quarters of its
  height less 18; a work area 300 pixels high made the window 207 high) with
  the toolbar added, at most 348 high for 25 rows, less the
  toolbar and the four pixels of the margin. The 348 is no constant of
  WINOLDAP or PIFMGR (15Ch occurs in WINOA386.MOD only as the number of a
  message): WINOLDAP creates its window with CW_USEDEFAULT for all four
  values (style 02CF0000h, WS_EX_WINDOWEDGE) and its text area with both
  scroll bars, and its handler of WM_WINDOWPOSCHANGING limits every size
  to the text in the cell it holds at that moment, as described below for a
  size asked of the window. 348 is what that rule gives for the rows of
  the text in the 12-pixel cell of the OEM font, before a font of the PIF
  is chosen, with a horizontal scroll bar: 25 x 12 + 4 + 16 + 28. Measured
  in Windows 98 SE and 95 OSR2 with `tools/dos_window_fixture.c` ("cap",
  "lines") at 1024 x 768 with fresh PIFs: whether the FNT group held
  4 x 6, 10 x 18 or 12 x 16 or the default, the window opened alike, 8 x
  12 in 652 x 359; a PIF of 50 lines opened 8 x 8 in 652 x 459, past 348
  (Neo98 takes rows x 12 + 4 + 16 + 28 now, `DosVmAutoArea`; before, 348
  for every number of lines, and a first picture of 640 x 400 left the
  window at the size it opened with). A PIF of 43 lines opened 572 x 609
  in Windows 98: its program has 50 rows, not 43 (the "rows" part of
  `tools/dos_window_fixture.c` with the probe's "R", 30 November 2026: the
  BIOS said 50 rows of 8-pixel characters, INT 10h AX=1130h 50 x 8, for 43
  lines as for 50, with Auto and with the raster sizes 8 x 12 and 6 x 8;
  the VGA's 8x8 font on 400 scan lines makes 50). WINOLDAP opens the window
  for the PIF's 43 rows: the hooks saw it limit the window USER made (768 x
  565) to 668 x 565, then Auto chose TrueType 7 x 11 for 43 rows (the cell
  of 560 wide and 43 x 11 high, as the WIN group confirms) and the window
  became 572 x 532 (43 x 11 + 59); when the screen had 50 rows, a
  SetWindowPos of its own made it as large as 50 rows of the cell it held,
  572 x 609 (the text area 560 x 550, kept in the PIF as 80, 50, 560, 550),
  moved up into the work area with six pixels more (176,176 became
  176,137). A fixed 8 x 12 kept the size it opened with, 668 x 565 with a
  vertical bar; 6 x 8 492 x 459; 50 lines with Auto 8 x 8 in 652 x 459.
  Neo98 does the same now: its machine gives 43 lines 50 rows
  (`Z:NEO98LIN`), Auto is chosen for the PIF's rows until a size is asked
  of the window (`auto_rows` in `DosVmAutoChoice`), and such a window of
  Auto grows to the text (`DosVmScale`); before, the machine had 43 rows on
  350 scan lines and the window stayed 572 x 532. At 640 x 480 Windows 98
  opened the windows of 43 and of 50 lines with Auto 492 x 459 (6 x 8, the
  50 rows' full size, larger than the window USER makes), which the scores
  above do not give for the area of an opening window (3 x 5 there); that
  is not modelled. The PIFs of the first measurement
  "opened at the size WINOLDAP had written into their WIN group when the
  window closed before": that is the place a window keeps in its PIF
  (below). Then the window shrinks to the
  text. Windows 95 took 6 x 8, 7 x 12, 8 x 12, 8 x 12 (maximized TrueType
  8 x 16, 10 x 20, 12 x 22, 12 x 22), Windows 98, with more TrueType sizes,
  TrueType 6 x 10, 7 x 12, 8 x 12, 8 x 12 (maximized TrueType 8 x 14,
  10 x 18, TrueType 12 x 20 and 13 x 22). A window given another size
  scores the sizes again for it (above). Neo98 chooses the same way (`DosVmAutoArea`,
  `DosVmAutoCell`, `DosVmAutoChoice`), TrueType sizes included; before, it
  took the largest raster size whose window fitted the work area (7 x 12 at
  640 x 480). On a tall screen of 720 x 1560 with a work area of the whole
  screen an opening window takes the area 528 x 316, on one of 1560 x 720
  the area 1158 x 316. WINOLDAP's own window came 492 x 240 in the work area
  300 high, where a window of a program came 480 x 207; the font is the same
  for both there.
- **Graphics modes.** In the measuring machine (Cirrus Logic display)
  Windows 95 and 98 switch the window to the full screen when the program
  sets mode 13h or 12h (the window is minimized), so there is no margin
  around a graphics picture to measure; Neo98 shows these modes in the
  window's text area, 13h at twice its size.
- **Closing.** Close of the window while a program runs asks the program
  when it asked for Close itself (INT 2Fh AX=168Fh, as EDIT), otherwise
  WINOLDAP's question (`docs/DOS-WINDOW-MENU.md`).

- **Settings changed while the program runs.** Measured with
  `tools/dos_settings_effect_fixture.c` in the window's own property sheet:
  "Close on exit", a font size, "Display toolbar", Full-screen or Window,
  and "Fast pasting" take effect at once (the program's end closes the
  window, the window changes, the next paste comes through the keyboard
  interrupt); the memory sizes wait for the next start, with PIFMGR's box
  "The changes made to Memory setting(s) will not take effect until you
  restart the program."; Alt+Enter left to the program does not change the
  running window (the key still switched it to the full screen). Neo98
  applies the sheet the same way (`DosVmReloadSettings`, `DosVmLiveSettings`);
  before, "Close on exit", Full-screen and "Fast pasting" waited for the
  next start and the shortcut keys changed at once.
- **The memory a program gets.** With 256 KB of conventional memory in the
  PIF the program found a free block of 11771 (Windows 98) or 11773
  (Windows 95) paragraphs; INT 12h, XMS, EMS, the DPMI host and the
  environment of the DOS box are in `docs/DOS-WINDOW-MEMORY.md`, which
  Neo98's machine now follows.

- **Windows for a program that asks.** In a DOS box of Windows 98 SE INT
  2Fh AX=1600h answered AX=0A04h (enhanced mode, Windows 4.10) and AX=160Ah
  AX=0, BX=040Ah, CX=3 (the probe's "R", every PIF of the "rows" part);
  WIN.COM run in an MS-DOS window says "You are already running Windows."
  with its three hints and returns. In MS-DOS mode neither call is
  answered. Neo98's machine answers them the same way, not in MS-DOS mode
  and not with "Prevent MS-DOS-based programs from detecting Windows"
  (flPrgInit 4, Advanced of the Program page; not measured, it is what the
  setting is for) (`DBP_Neo98WindowsThere` of `tools/build_dosbox_pure.py`).
  Before, neither was answered, and since its DOS said 7.10, `win` in an
  MS-DOS window started VMM32.VXD inside the machine ("Registry File was
  not found") and never came back.
- **Restart in MS-DOS mode.** Measured in Windows 98 SE with
  `tools/dos_mode_fixture.c` (30 November 2026): Restart in MS-DOS mode of
  the Shut Down dialog (SHELL32), twice, with a DOSSTART.BAT in the Windows
  folder that runs `tools/dos_mode_fixture.asm`, `ver` and `set`; the
  measuring machine read the screen and typed `exit` the first time and
  `win` the second. SHELL32 runs "Exit To Dos.pif" of the Windows folder (a
  PIF of COMMAND.COM set to MS-DOS mode, which it makes when there is
  none). DOSSTART.BAT runs first, on a cleared screen (mode 3, 80 x 25, the
  cursor at the top), in C:\, with the environment of Windows' MS-DOS
  itself (the drive's AUTOEXEC.BAT and CONFIG.SYS were empty): TMP and
  TEMP C:\WINDOWS\TEMP, PROMPT=$p$g, winbootdir=C:\WINDOWS,
  PATH=C:\WINDOWS;C:\WINDOWS\COMMAND, COMSPEC=C:\WINDOWS\COMMAND.COM, no
  windir; DOS is 7.10 (3000h and 3306h), INT 2Fh AX=1600h and 160Ah are not
  answered. Then COMMAND.COM shows its banner below what the batch file
  wrote, "Microsoft(R) Windows 98" and "   (C)Copyright Microsoft Corp
  1981-1999.", and the prompt C:\WINDOWS>; `ver` says "Windows 98 [Version
  4.10.2222]". Both `exit` and `win` start Windows again. Neo98 runs the
  drive's COMMAND.COM in its machine for such a PIF: DOSSTART.BAT by
  `COMMAND.COM /C` in C:\, then COMMAND.COM itself in the Windows folder,
  with that environment (and BLASTER for its Sound Blaster); `exit` ends
  the machine, and so does `win`, as DOS is asked to run WIN.COM in MS-DOS
  mode (`DBP_Neo98WindowsAgain`). Windows goes for it as for any end of
  the session: the program that chose MS-DOS mode ends the session the way
  ExitWindowsEx does (WM_QUERYENDSESSION and WM_ENDSESSION, lParam 0,
  "SystemExit"; a program that refuses keeps Windows and nothing runs), with
  USER's code EW_EXITANDEXECAPP (44h, `Application::SessionExitToDos`); the
  host starts again with that program alone, without Windows' sound and
  logon, and when it has ended, with Windows, which starts as at any start:
  the startup sound, run=, StartUp. A PIF set to MS-DOS mode with
  "Warn before entering MS-DOS mode" (PRGINIT_REALMODESILENT, flPrgInit
  100h, clear) asks first, as WINOLDAP does, with string 318 of
  WINOA386.MOD ("This program is set to run in MS-DOS mode and cannot run
  while other programs are running. All other programs will close if you
  choose to continue." and "Do you want to continue?"), Yes and No; No
  leaves Windows as it is and runs nothing. A program that does not close
  keeps Windows, with string 319 ("One or more programs did not close. Quit
  your other programs, and then try again."). The box has the program's
  title and the exclamation mark, as WINOLDAP's question of Close (not
  measured). "Exit To Dos.pif" of SHELL32 has the bit and does not ask
  (`tools/test_dos_mode_warn_host.py`). Before, Neo98's session stayed: the
  programs that ran kept running, and nothing of Windows' start ran again;
  and before that, the machine ran its own shell in the folder of the
  program that chose it, `ver` named DOSBox and DOS 5.00, and `win`
  answered "This version of Windows does not run on MS-DOS 7.00 or
  earlier."

`tools/test_dos_title_host.py` compares Neo98 with these answers;
`tools/test_dos_pif_search_host.py`, `tools/test_dos_auto_font_host.py`,
`tools/test_dos_settings_effect_host.py` and `tools/test_dos_resize_host.py`
the search, the font, the settings, and the sizes, titles and size lists;
`tools/test_dos_window_host.py` the places, the box, the place a PIF keeps
(also of a window closed maximized), the opening limit, the keys of Size,
USER's frame tracking and the PIFs of 25, 43 and 50 lines (88 lines of
Windows 98); `tools/test_dos_mode_host.py` Restart in MS-DOS mode (68 lines
of Windows 98).
