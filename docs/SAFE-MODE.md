# The safe mode

**Machine > Restart in safe mode** starts Windows with the least it needs, as
the entry of Windows 98's boot menu does: for a program in the StartUp folder
that stops the desktop, a setting of the display that shows nothing, or a
program that hooks into Windows and has to be removed. The next restart,
from Start or from the menu, is an ordinary one again. A host started with
`--safe-mode` starts in it, too; the option holds for that start only.

What tells Windows is one number. USER asks VMM at its start how Windows was
booted and keeps the answer as `GetSystemMetrics(SM_CLEANBOOT)` (67): 0 for
an ordinary start, 1 for the safe mode (`User::SetSafeMode`,
`src/user_desktop.inc`). The rest follows from it as on Windows 98:

- The original EXPLORER.EXE asks for it, shows "Windows is running in safe
  mode", and starts neither the StartUp folder nor the programs of the Run
  keys and of WIN.INI.
- USER writes "Safe mode" into the four corners of the desktop, over the
  background: in the font of a new DC, black, and white two pixels up and to
  the left of it. The text is string 521 of USER.EXE, so it is in the
  language of the drive (`PaintSafeMode`).
- Programs that ask for it stay off by themselves (KernelEx).

What Windows 98 gets from loading none of its drivers, the hosts do:

- The screen has 640 by 480 pixels. The size of the registry and of
  `--desktop`, and the seamless view, are back with the next start.
- There is no network. No provider for the sockets is installed, so
  Winsock finds no network card, and nobody logs on at the start.
- The devices of the host's computer (the tray icon of Neo98's hardware
  program) are not offered.

Not as in Windows 98: the colours stay those of the display's setting instead
of the 16 of the VGA driver, sound and CD drives keep working, and "Safe mode
with network support" (SM_CLEANBOOT 2) and the step-by-step confirmation of
the boot menu do not exist.

Test: `tools/test_safe_mode_host.py` (`tools/safe_mode_fixture.c`) goes from
an ordinary start into the safe mode and back.
