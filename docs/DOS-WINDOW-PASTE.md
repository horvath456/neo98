# Paste into the MS-DOS window

Paste of the MS-DOS window (the system menu's Edit > Paste, the Paste
button of its toolbar) types the text of the clipboard into the DOS program.
What the program gets was measured in Windows 95 OSR2 and Windows 98 SE with
`tools/dos_paste_fixture.c` and `tools/dos_paste_fixture.asm`: a Windows
program puts a text on the clipboard, starts PASTEDOS.COM with WinExec and
sends WINOLDAP's Paste; PASTEDOS reads the keys with INT 16h (AH=00h and
10h), INT 21h (AH=08h and 3Fh), with an IRQ1 handler of its own, or slowly,
and writes down every character with its scan code, the BIOS shift flags and
the BIOS ticks the paste took. The two versions agree in every point:

- The text is the clipboard's **CF_OEMTEXT**. USER makes it from CF_TEXT with
  AnsiToOem of KEYBOARD.DRV, whose table differs from `CharToOem`: 80h, 81h,
  8Dh to 90h, 9Dh, 9Eh and 98h stay as they are, 95h (the bullet) is F9h,
  A0h (the no-break space) a space, where `CharToOem` gives "?" and FFh
  (`src/win98_keyboard_xlat.h`). "€" (80h) comes to DOS as 80h, "©" as "c",
  "§" as 15h.
- Every character comes with the scan code of its key in the layout
  (OemKeyScan), "C" with 2Eh, ":" with 27h; a control character with the
  letter's key (15h with 16h, the U); a character no key types with 0. No
  shift key is pressed: the BIOS shift flags are 0 while the program reads,
  whatever keys are held.
- CR LF is one Enter (0Dh, scan 1Ch), a lone CR too; a lone LF is
  Ctrl+Enter (0Ah, scan 1Ch). A tab is the Tab key.
- With "Allow fast pasting" of the PIF (the default) the characters go into
  the BIOS keyboard buffer as the program asks INT 16h for keys: an IRQ1
  handler of the program sees no interrupt, and 5926 characters arrived in
  three BIOS ticks. The program reads at its own pace; a slow one gets one
  key at a time.
- While the paste types, the title says "Paste - " ("Paste - PASTEDOS") and
  the toolbar's Paste button is down; the title goes back when the program
  has read the last key.
- Paste after Alt+Space, Edit, Paste typed with the keyboard gets the same
  text: the Alt of Alt+Space is not held for the program.
- EDIT gets the pasted lines (Windows 98's screen shows them).

A program that ends at the very last key of a paste leaves its window as it
is: Windows ends a paste when the program asks INT 16h for a key after it
has read the last one, and a program that stopped before that leaves it
unended. Measured with `tools/dos_clipboard_fixture.c` (PASTEDOS.COM, which
ends at "~", and the MS-DOS prompt with "exit" pasted): the window keeps its
title ("PASTEDOS", "MS-DOS Prompt"), neither closed nor "Finished -", eight
seconds later and after a key typed; Close closes it at once, without a
question. A program that asks for one more key, or a slow one, ends the
paste and its window closes ([DOS-WINDOW-START.md](DOS-WINDOW-START.md)).

## In Neo98

The window (`src/x86_dos_vm.cpp`, `DosVmPaste`) reads the whole CF_OEMTEXT,
lets go of the keys it holds down for the machine and gives the text to the
DOS machine (`PasteText` of `src/dos_vm.h`). The host keeps the text in a
queue of any length and moves it, before every frame, into a ring of the core
(`tools/host_dos_vm.cpp`); CR LF becomes one CR there. The core
(`tools/dosbox_pure_paste.inc`) types it:

- fast pasting: into the BIOS keyboard buffer, the character with the scan
  code of its key in the session's layout, 0 without one, LF as 0Ah with 1Ch.
  It fills the buffer at every frame and whenever INT 16h is asked for a key
  (AH=00h, 01h, 10h, 11h; the patch of `src/ints/bios_keyboard.cpp` in
  `tools/build_dosbox_pure.py`), so the text comes at the pace the program
  reads it;
- without fast pasting: make and break events through the keyboard
  controller, the shift keys of the layout included, Alt and the keypad for a
  character without a key, a character a frame, for programs that take the
  keys from the port.

The paste lasts while text is queued or pasted keys wait in the BIOS buffer
or the controller (`Pasting`); the window says "Paste - " meanwhile. The
core also notes when the last key of the text is in the BIOS buffer or the
controller, until the program asks INT 16h for a key with both empty
(`paste_unended`, `DBP_Neo98PasteAsked`): when the machine stops with the
paste unended, the window keeps its title and stays (`PasteUnended`,
`DosVmService`); before, it closed or said "Finished -" as after any end.
Windows 98 kept the window also after a paste without fast pasting
(`tools/dos_settings_effect_fixture.c`, case "fast").
"Fast pasting" changed in the sheet of the running window takes effect at
the next paste, as in Windows 98 (`PasteMode`).

Before, the window gave the text in a buffer of 4096 bytes (a longer text was
cut), dropped a lone CR, typed every character as key presses with the shift
keys, and gave the Alt of Alt+Space to the machine without its release: the
system menu took the release, the machine kept Alt down, and a paste through
the menu typed Alt and the letter, so that only characters typed with AltGr
arrived ("\>" of "C:\>echo abc" on a German keyboard). The window now lets go
of the keys it holds when its menu opens (`WM_ENTERMENULOOP`) and before a
paste, as it did when it loses the keyboard.

Keys typed into the window go the same way at their own pace: the core
gives every key event of a frame to the keyboard controller, whose buffer
of 32 bytes dropped what did not fit, so keys that came faster than the
frames (a touch keyboard, keybd_event, a macro) were lost. The host gives
the machine at most eight key events a frame and keeps the rest
(`KeyEventsPerFrame` in `tools/host_dos_vm.cpp`).

`tools/test_dos_paste_host.py` compares the cases with Windows (with the US
layout of the measuring machine), the long text, the pace, EDIT, and the
text with the German layout, and forty keys typed at once.
