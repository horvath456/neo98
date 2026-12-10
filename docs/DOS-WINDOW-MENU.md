# The system menu of the MS-DOS window

WINOLDAP, the part of Windows 95 and 98 that shows an MS-DOS program in a
window, gives the window's system menu items of its own when it makes the
window. The texts come from WINOA386.MOD: its string tables and its menu 500.

| Position | Item | Command |
| --- | --- | --- |
| 0 to 4 | USER's Restore, Move, Size, Minimize, Maximize | F120h, F010h, F000h, F020h, F030h |
| 5 | separator | |
| 6 | "&Close", WINOLDAP's text in place of USER's, without "Alt+F4" (the keys go to the program) | F060h |
| 7 | "&Edit", the popup of menu 500: "Mar&k", "Cop&y" with "Enter", "&Paste", "Scro&ll" | E002h, E000h, E001h, E004h |
| 8 | "&Toolbar", checked while the strip shows | E00Eh |
| 9 | separator | |
| 10 | "&Properties" | E005h |

Before the menu opens WINOLDAP sets the items: Copy only with a marked block,
Paste only with text on the clipboard and the window in a text mode, Mark only
in a text mode, Scroll only while the window shows less than the whole
screen. Its table of commands also takes the ids of the strip's buttons:
E003h (Mark), E00Ah (Font), E00Dh (Properties), E00Fh (Full screen), E011h
(Background).

What the commands do, measured in Windows 95 OSR2 and Windows 98 SE with
`tools/dos_system_menu_fixture.c`:

- Toolbar shows or hides the strip; the client area of the window keeps its
  picture, so the window grows or shrinks by the strip's 28 pixels, and the
  item is checked or not. WINOLDAP changes the bit of its settings in memory;
  the PIF stays as it is.
- Mark puts "Mark - " before the title and shows a block cursor in the top
  left cell. The arrows move it, with Shift they mark a block from where it
  stood; the mouse marks a block of text cells instead of reaching the
  program, and the title says "Select - " then (WINOLDAP's string E006h).
  Enter copies the block (Copy) and ends it, Escape ends it; Enter without a
  block copies nothing. The copied text has every row of the block without
  its trailing blanks, each followed by CR LF, the last one too.
- Scroll puts "Scroll - " before the title; the keys move the view instead of
  reaching the program, until Escape or Enter. Neo98's window always shows
  the whole screen, so there is nothing to move.
- Paste types the clipboard's text into the program, with "Paste - " in
  the title while it types ([DOS-WINDOW-PASTE.md](DOS-WINDOW-PASTE.md)).
- Properties opens the window's property sheet ("MS-DOS Prompt Properties").

Alt+Space opens the menu, as the menu key of any window, unless the Misc
page of the properties leaves the key to the program (`KBD_NOALTSPACE`,
80h). Neo98 gave the key to the program, so where the window's caption has no
system menu box, the menu could not be reached.

## The keys around a menu

While a menu of the window is open, the keys go to the menu, not to the DOS
program: WINOLDAP hands the keyboard of the DOS machine to the system at
`WM_ENTERMENULOOP` and back at `WM_EXITMENULOOP`, also for a menu another
program's hook opens with `TrackPopupMenu` in the window's process (as a
shell does). Measured in Windows 95 OSR2 and Windows 98 SE with
`tools/dos_menu_keys_fixture.c` and its hook `tools/dos_menu_keys_dll_fixture.c`
(keybd_event into `tools/dos_probe_fixture.asm`, which writes down the keys
it reads), the two versions agree:

- Alt+Space, Alt let go while the system menu is open, Escape twice (the
  first closes the popup, the second ends USER's menu mode), then B: the
  program reads "b", without Alt;
- Alt held while the hook's menu opens, let go while it is open, Escape,
  then C: "c", without Alt;
- Shift held while the hook's menu opens and closes, then D with Shift still
  down: "D". The machine gets the shift keys held when the menu ends.

Neo98's window lets go of the keys it holds for the machine at
`WM_ENTERMENULOOP` (`DosVmReleaseKeys`) and gives it the Shift, Ctrl and Alt
keys held down at `WM_EXITMENULOOP` (`DosVmHoldShiftKeys`); before, the
machine got nothing at the end of the menu, and "d" came in place of "D".
Windows gives the machine each key with the shift state it was typed with,
so the BIOS shift flags never showed a shift key alone; Neo98 gives the
machine the shift keys as they go down and up, and a program that reads the
flags sees them (`tools/test_dos_menu_keys_host.py` compares the keys).

## In Neo98

In Neo98 the MS-DOS window (`src/x86_dos_vm.cpp`) builds the same menu from
the same module (`DosVmSystemMenu`), sets its items on `WM_INITMENU`
(`DosVmMenuStates`) and takes the commands with `WM_SYSCOMMAND`
(`DosVmSystemCommand`), through the same actions as the buttons of the strip.
Before, the window had USER's system menu only. Its titles ("Mark - ",
"Scroll - ", "Finished - ", the name of the program that runs) go through
`SetWindowText` as WINOLDAP's do (`DosVmTitle`), so `WM_SETTEXT` passes the
window's procedure, and a procedure put before the window's own sees each
new title. Before, Neo98 set the text without the message.

WINOLDAP's text area is a window of its own (`ttyGrab`): a drag posted to
the MS-DOS window itself, over the text, marks nothing in Windows
(`tools/dos_system_menu_fixture.c`), one posted to the text area marks as
the mouse does (`tools/dos_mark_fixture.c`, measured in Windows 98 SE on
30 November 2026). Measured with real input (`tools/dos_mark_fixture.c`,
keybd_event and mouse_event) the two versions answer alike, and
`tools/test_dos_mark_host.py` compares Neo98 with them: the titles of Mark,
Select and Scroll, the text copied by the keys, by the mouse and by the
toolbar's Mark and Copy buttons, a drag without Mark (with QuickEdit off it
does nothing), and the posted drag to the text area. Neo98's text area hands
the mouse on to the window, which marks only with what came that way;
before, a drag posted to the window itself marked a block as well.

## The toolbar

WINOLDAP's toolbar is a window of its own ("ToolbarWindow", 28 pixels high)
with the size box ("ComboBox") at the left edge, 92 wide and 19 high from
y 5, and the buttons of 23 x 22 pixels from x 100 at y 4: Mark, Copy, Paste,
a gap of 8, Full screen, a gap, Properties, Background, a gap, Font
(measured at 640 x 480 in both versions). Neo98 draws the strip in the
window itself at the same places; before, the box was 62 wide from x 4, the
buttons began at x 74 at y 3 and only Full screen had a gap before it.

## Close

Close of the window (its button, the menu, WM_CLOSE) while a program runs:

- A program that asked for it through INT 2Fh AX=168Fh (DH=0, DL=1), as
  EDIT does, is asked: the title says "Closing - " ("Closing - MS-DOS
  Editor"), no box shows, the program learns of it with DH=1 (AX=0) and
  acknowledges (DH=2), after which the window goes with the program, or
  cancels (DH=3), after which the title is as before. EDIT asks whether to
  save its text.
- Any other program: a Yes/No box with the window's title and an
  exclamation mark, the strings 260, 1284 and 2308 of WINOA386.MOD:
  "Windows cannot shut down this program automatically. ...", the advice to
  look in the troubleshooter, "Do you wish to terminate this program now
  ...". No keeps it running.

Measured in both versions with `tools/dos_title_fixture.c`
(`tools/test_dos_title_host.py`). Before, Neo98 always showed the box, with
the first and the last string only, and the box ended the DOS process: its
event sound asked for the multimedia thread, which a process without a
processor cannot have, so the window vanished and the program was ended
unasked. The core answers INT 2Fh AX=168Fh now
(`tools/build_dosbox_pure.py`), the window asks such a program
(`DosVmWindowMessage`), and the multimedia thread is not asked for in that
process (`src/x86_mm_timer.cpp`).

Windows 98's COMMAND.COM takes Close around each line it reads: it
enables it (DX=0001h), asks before and after the line (DX=0100h) and
disables it once it runs the line (DX=0000h), all from its resident part;
it does not ask while it waits for the line in INT 21h AH=0Ah. A Close at
its prompt therefore ends that line, empty, through an Enter put into the
BIOS buffer at the next INT 16h poll; what was typed on it is dropped and
does not run (`tools/dosbox_pure_paste.inc`, `DBP_Neo98CloseLine`).
COMMAND.COM then sees the Close, acknowledges it and ends, and the window
goes at once, as in Windows 98. Before, the window stayed at "Closing -
MS-DOS Prompt" until the next Enter (`tools/test_dos_prompt_close_host.py`).

## DOSKEY

The MS-DOS Prompt (COMMAND.COM that stays, not `/C`, not MS-DOS mode) has
DOSKEY: `C:\WINDOWS\COMMAND\DOSKEY.COM >NUL` runs before COMMAND.COM, as
AUTOEXEC.BAT would load it, so the arrows bring back the lines typed before
and F7 lists them. Windows 98 has it only where AUTOEXEC.BAT loads it; a DOS
window of Neo98 runs no AUTOEXEC.BAT of the session (`src/x86_dos_vm.cpp`).

`tools/test_dos_system_menu_host.py` compares the menu and the commands with
Windows. The window of `C:\WINDOWS\COMMAND.COM` started by WinExec is
"MS-DOS Prompt" in both, from APPS.INF
([DOS-WINDOW-START.md](DOS-WINDOW-START.md)).
