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
  never grew beyond 652 x 359. Dragging an edge chooses in the same way;
  Windows' frame tracking keeps the rectangle WM_SIZING gave back for the
  next step, so a narrower window keeps narrowing the font while the
  bottom edge goes up. Neo98 asks the same of its window
  (`DosVmAsk`, `DosVmFit`, `DosVmLayout` in `src/x86_dos_vm.cpp`; the
  child is `DosVmGrabMessage`, which scrolls by its bars, and Scroll of
  the system menu moves the view with the keys). Its frame tracking starts
  every step from the rectangle the drag began with, so the narrowing of
  the last case does not happen there. A size chosen in the toolbar's box,
  Auto too, makes Neo98's window as large as its text (no larger than the
  work area), Auto chosen for the window USER makes, as before the sizing
  frame; what Windows does then is not measured
  (`tools/dos_font_fixture.c` ended in Windows 98 with an illegal
  operation).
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
  the toolbar added, at most 348 high, less the
  toolbar and the four pixels of the margin. The 348 is no constant of
  WINOLDAP or PIFMGR (15Ch occurs in WINOA386.MOD only as the number of a
  message): WINOLDAP creates its window with CW_USEDEFAULT for all four
  values (style 02CF0000h, WS_EX_WINDOWEDGE) and its text area with both
  scroll bars, and its handler of WM_WINDOWPOSCHANGING limits every size
  to the text in the cell it holds at that moment, as described below for a
  size asked of the window. 348 is what that rule gives for 25 rows of a
  12-pixel cell with a horizontal scroll bar: 300 + 4 + 16 + 28. That the
  opening window is limited by the cells of the PIF's FNT group could not
  be shown: PIFs made for the measurement opened at the size WINOLDAP had
  written into their WIN group when the window closed before. Then the window shrinks to the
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

`tools/test_dos_title_host.py` compares Neo98 with these answers;
`tools/test_dos_pif_search_host.py`, `tools/test_dos_auto_font_host.py`,
`tools/test_dos_settings_effect_host.py` and `tools/test_dos_resize_host.py`
the search, the font, the settings, and the sizes, titles and size lists.
