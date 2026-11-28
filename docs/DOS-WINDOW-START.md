# How the window of a DOS program starts

What Windows 95 OSR2 and Windows 98 SE do when a Windows program starts a DOS
program, measured with `tools/dos_title_fixture.c` (PIFMGR's answers through
SHELL32's PifMgr_OpenProperties, GetProperties and SetProperties, and the
windows of programs started by WinExec, ShellExecute and CreateProcess):

- **The settings.** PIFMGR takes the PIF beside the program, then the one of
  WINDOWS\PIF; without one, the program's line of WINDOWS\INF\APPS.INF
  (`src/win98_apps_inf.h`): its title from [Strings], its icon (PROGMAN.EXE
  when the line names no file), the other file of the line, the program's
  folder as working folder unless the line's fourth field is 1, and the
  record says PRGINIT_INFSETTINGS (4000h). So C:\WINDOWS\COMMAND.COM is
  "MS-DOS Prompt", EDIT.COM "MS-DOS Editor" (pifmgr.dll,12, ATTRIB.EXE),
  BASIC.COM "Microsoft Basic" (PROGMAN.EXE,6, its own folder). A program in
  neither gets PIFMGR's defaults (PRGINIT_NOPIF, 1000h), "Close on exit" only
  for the command interpreter. Windows also found C:\COMMAND.PIF of the boot
  drive for COMMAND.COM when the starting program lay in C:\ (a search
  Neo98 does not make; the title is the same).
- **The working folder.** Where the PIF names none, the program starts in the
  current folder its process got from CreateProcess: a COMMAND.COM started by
  WinExec from a program in C:\WINDOWS\SYSTEM shows that folder. Neo98 does
  the same for a program started by another process; a DOS program the host
  starts itself starts in its own folder.
- **The parameters.** A program started by its own name with parameters gets
  them, also with a PIF of its own beside it.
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
- **The text area.** The window shows the text in its child "ttyGrab"
  below the toolbar, four pixels wider and higher than the cells, which
  lie at its top left; the rest is black: 80 x 25 cells of 6 x 8 in 484 x
  204 (Windows 95), of 6 x 10 in 484 x 254 (Windows 98, the same program at
  640 x 480). Neo98's window has the same margin now (`TextMargin` in
  `src/x86_dos_vm.cpp`); before, the text filled it exactly. The font
  "Auto" takes differs: both versions take a smaller one at 640 x 480
  (Windows 98 a TrueType size) than Neo98's rule, the largest raster size
  whose window fits the work area (7 x 12 there); Windows' rule needs
  measurements at other screen sizes.
- **Closing.** Close of the window while a program runs asks the program
  when it asked for Close itself (INT 2Fh AX=168Fh, as EDIT), otherwise
  WINOLDAP's question (`docs/DOS-WINDOW-MENU.md`).

`tools/test_dos_title_host.py` compares Neo98 with these answers.
