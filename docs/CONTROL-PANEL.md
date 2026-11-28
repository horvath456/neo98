# The Control Panel of Windows 98

The applets of the Control Panel are Windows' own files and run as ordinary
x86 code. What they set ends in a few calls of USER, KERNEL32 and the
registry, and those are Neo98's. This page says what each applet does on
Windows 98 SE, where the value is kept, and what Neo98 does with it. The
measure is the installed `USER.EXE` and `KERNEL32.DLL` of Windows 98 SE
(4.10.2222), and the real Windows 98 SE measured in QEMU with the same
programs the tests run.

## Mouse

### Pointer schemes

The Pointers page writes the file of each cursor under its name in
`HKEY_CURRENT_USER\Control Panel\Cursors` (the scheme's own name is the
default value there, its list of files is under `Cursors\Schemes`) and calls
`SystemParametersInfo` with `SPI_SETCURSORS` and `SPIF_SENDCHANGE`. USER
then goes through its sixteen cursors, in this order and under these names:

| Name | Cursor | Name | Cursor |
| --- | --- | --- | --- |
| `Arrow` | `IDC_ARROW` | `SizeNS` | `IDC_SIZENS` |
| `IBeam` | `IDC_IBEAM` | `SizeAll` | `IDC_SIZEALL` |
| `Wait` | `IDC_WAIT` | `No` | `IDC_NO` |
| `Crosshair` | `IDC_CROSS` | `AppStarting` | `IDC_APPSTARTING` |
| `UpArrow` | `IDC_UPARROW` | `Help` | `IDC_HELP` |
| `SizeNWSE` | `IDC_SIZENWSE` | `NWPen` | `IDC_PEN` |
| `SizeNESW` | `IDC_SIZENESW` | `Hand` | `IDC_HAND` |
| `SizeWE` | `IDC_SIZEWE` | `Icon` | `IDC_ICON` |

It loads each file it finds with `LoadImage`, `LR_LOADFROMFILE` and
`LR_DEFAULTSIZE`, a `.cur` or an animated `.ani`, and takes its own cursor
again where there is no value, an empty one, or a file that does not load.
What it loaded goes into the cursor itself, not beside it:

- `LoadCursor(NULL, IDC_*)` hands out the same handle as before, to 32-bit
  and 16-bit programs alike, and that handle now draws the scheme's cursor
  (`DrawIcon`, `DrawIconEx` with the steps of an animated one), answers
  `GetIconInfo` with its hot spot and bitmaps, and is what the pointer
  shows. A cursor on the screen changes at once, without a move of the
  mouse. `GetCursor` and `GetCursorInfo` answer the same handle as before.
- `SetSystemCursor(cursor, id)` copies a cursor into one of the sixteen the
  same way; the cursor passed in stays valid and the caller's. An `id` that
  is not one of them answers `FALSE`. The next `SPI_SETCURSORS` takes the
  copy back like any other change.
- `SPI_SETCURSORS` answers `TRUE` and stores nothing; with
  `SPIF_SENDCHANGE` it broadcasts `WM_SETTINGCHANGE` with wParam 87.
- USER reads the stored scheme at its start, so a new session starts with
  it.

`SPI_SETICONS` does the same for the six system icons (`Application`,
`Hand`, `Question`, `Exclamation`, `Asterisk`, `Winlogo` under
`Control Panel\Icons`), with one difference: an icon without a file keeps
the picture it has; it gets USER's own back only at the next start.

An animated cursor (a RIFF form `ACON`: a header, one icon or cursor file
per frame, optionally a rate per step and the frame of each step) shows
each step for its rate in 1/60 s and starts over after the last.
`DrawIconEx` draws the frame of the step it is given, and answers `FALSE`
for a step the cursor does not have, without setting an error. A cursor
that is not animated is drawn whatever the step. `CopyImage` of an animated
cursor makes a plain cursor of its first frame, and `GetIconInfo` describes
that frame.

Measured in Windows 98 SE, all of it the same in Neo98
(`src/x86_cursor.cpp`, `src/win98_animated_cursor.h`,
`tools/test_pointer_scheme_host.py`). Windows 98 brings one scheme besides
"Windows Standard": "Animated Hourglasses", which takes `HOURGLAS.ANI` and
`APPSTART.ANI` for the busy and the working-in-background pointer. The
other schemes and their cursor files come with the Windows component
"Mouse Pointers" and are not on a drive that was set up without it.

The pointer shows the picture of the cursor in every host. In the window of
the desktop, USER draws it into the frame, animated ones step by step; in
the seamless view of the Linux and the macOS host, the host's own pointer
takes the picture of the cursor, and of an animated cursor the frame due
now. A cursor the scheme replaced is never shown as the host's own pointer
of the same kind.

Before, `SPI_SETCURSORS` and `SPI_SETICONS` answered `FALSE`, a scheme
chosen on the Pointers page did nothing, `LoadImage` refused animated
cursors, and `SetSystemCursor` changed the cursor of the calling process
only.

### Pointer trails

"Show pointer trails" on the Motion page is greyed unless
`SPI_GETMOUSETRAILS` answers `TRUE`, and USER answers `TRUE` when the
display driver draws trails; the driver of Windows 98 in QEMU does, and so
does Neo98 now. `SPI_SETMOUSETRAILS` gives the driver the count, one byte,
and with `SPIF_UPDATEINIFILE` stores it as `MouseTrails`, a `REG_SZ` of the
number, in `HKEY_CURRENT_CONFIG\Display\Settings`, where USER reads it at its
start; with `SPIF_SENDCHANGE` it broadcasts `WM_SETTINGCHANGE` after the
write. `SPI_GETMOUSETRAILS` answers the count. A count of 0 or 1 is no
trail. The page sets the count of its slider at once when the box is
ticked, 0 when it is cleared, and stores it with OK; with none stored its
slider stands at 7.

How the driver draws them, measured frame by frame in QEMU: at every move
of the pointer the picture where it was stays behind, up to the count less
one; at every tick of the PC timer, 55 ms, that finds the pointer where it
was at the tick before, the oldest picture goes. A pointer moving quickly
draws the whole trail, a slow one a shorter one, and a resting pointer is
alone again after a few ticks. Neo98 draws the trail the same way over the
picture of the desktop (`src/user_cursor.inc`), with the pointer's own
picture at each place, including animated cursors and those of a scheme.
In a DirectDraw mode of another size and in the seamless view, where the
host's own pointer shows the cursor, there is no trail.

Before, `SPI_GETMOUSETRAILS` and `SPI_SETMOUSETRAILS` answered `FALSE`
and the trail could not be switched on.

### Pointer speed and acceleration

The Motion page's "Pointer speed" sets `MouseSensitivity` with
`SPI_SETMOUSESPEED` (1 to 20, 10 without a value), and the thresholds and
the speed of the acceleration are `MouseThreshold1`, `MouseThreshold2` and
`MouseSpeed` (`SPI_SETMOUSE`), all under `HKCU\Control Panel\Mouse`.
Measured in Windows 98 SE under QEMU with `mouse_event` and a relative
movement, Windows applies them so, each axis on its own:

1. a movement larger than the first threshold is doubled when the speed is
   1 or 2, one larger than the second threshold doubled again when the
   speed is 2; both compared with the mickeys before any doubling;
2. the pointer speed scales the result: 1/32 at 1, 1/16 at 2, 1/8 at 3 and
   an eighth more for each step up to 1 at 10, then a quarter more for each
   step up to 3 1/2 at 20;
3. what is left below a pixel stays for the next movement of that axis, and
   the pixels are rounded towards minus infinity.

A movement of more than 127 pixels after the scale wraps around in
Windows 98, whose driver keeps it in a byte; Neo98 moves the whole way.
Windows 95 has the doubling alone and answers `FALSE` for
`SPI_GETMOUSESPEED`.

Neo98 applies this where the guest owns the motion: `mouse_event` without
`MOUSEEVENTF_ABSOLUTE`, and the relative mode of the Linux and the macOS
host, which a program gets that puts the pointer back to the middle again
and again or that holds DirectInput's mouse exclusively: the pointer then
moves by the hand's distance accelerated, while DirectInput's own data keep
the mickeys as they came (`src/win98_mouse_acceleration.h`). Everywhere
else the pointer is the host's and absolute: it stands where the host's
pointer stands, accelerated already by the host's own settings, and
Neo98 does not move it a second time, so the two never drift apart. The
settings are still kept and answered there, and a program that asks for
them gets them.

## Display, Effects

"Animate windows, menus and lists" stands for four switches at once:
`MinAnimate` of `HKCU\Control Panel\Desktop\WindowMetrics`
(`SPI_SETANIMATION`) and bits 1, 2 and 3 of `UserPreferencemask`, the menu,
the combo box and the list box (`SPI_SETMENUANIMATION`,
`SPI_SETCOMBOBOXANIMATION`, `SPI_SETLISTBOXSMOOTHSCROLLING`); the box shows
greyed when they differ. Without a stored `MinAnimate` USER starts with 1,
the animation on, as Windows 98 SE does on a display that is not slow; the
port started with 0.

What each one does, measured in Windows 98 SE under QEMU frame by frame,
and what Neo98 does:

| Switch | Windows 98 SE | Neo98 |
| --- | --- | --- |
| `MinAnimate` | `DrawAnimatedRects` with `IDANI_CAPTION` draws the window's caption (active, icon, text, the gradient when the captions have one), one pixel lower than `SM_CYCAPTION`, over a saved piece of the screen and moves it for 250 ms in a straight line from the first rectangle to the second, its left, its top and its width by the time gone by; a rectangle taller than a caption stands for a window and its caption begins inside the border. It answers `TRUE`; `IDANI_OPEN` and `IDANI_CLOSE` answer `TRUE` and draw nothing. A minimize lets the caption fly to the window's button on the taskbar (`HSHELL_GETMINRECT`) before the window goes, a restore out of the minimized state from the button before it comes. Without the switch `DrawAnimatedRects` answers `FALSE` and nothing flies | the same (`src/x86_animation.cpp`); without a taskbar that answers `HSHELL_GETMINRECT` nothing flies on a minimize |
| menu | a popup slides in for 175 ms from the side the placement chose, the far edge first: the menu is printed into a bitmap and a growing part of it blitted, width and height by the time gone by. A menu wider than 300 pixels or with an owner-drawn item opens at once | the same (`src/user_menu_tracking.inc`) |
| combo box | the drop-down list slides down (or up, when it opens above the box) for 175 ms, as `AnimateWindow` with `AW_SLIDE` does | not done: the list opens at once |
| list box | scrolling goes in steps over about 200 ms (`ScrollWindowEx` with `SW_SMOOTHSCROLL`, a tenth of the distance a step) | not done: the list scrolls at once |

USER also skips these animations within two seconds of a moment it notes
(a busy system); Neo98 does not.

"Smooth edges of screen fonts" stores `FontSmoothing` and calls
`SPI_SETFONTSMOOTHING`; Windows 98 then draws TrueType text in grey levels
at the sizes the font's `gasp` table allows (Arial at 8 pixels and from 18
on, not between). Neo98 keeps and answers the setting but draws no grey
levels. "Use large icons" stores `Shell Icon Size` and sets the icon
spacing (`SPI_ICONHORIZONTALSPACING`, `SPI_ICONVERTICALSPACING`), "Show
icons using all possible colors" stores `Shell Icon BPP`; Explorer reads
both, in Neo98 as on Windows.

## Tests

| Test | What it holds |
| --- | --- |
| `tools/test_pointer_scheme_host.py` | a scheme of the fixture: the arrow already shown turns into the scheme's cursor, the handles loaded before draw it, the animated busy cursor steps; `SetSystemCursor`; the originals back without values; the scheme in a new session and in a 16-bit program; the Pointers page with "Animated Hourglasses" |
| `tools/test_mouse_trails_host.py` | `SPI_GETMOUSETRAILS` and `SPI_SETMOUSETRAILS`, the broadcast, the stored value, a new session; five arrows behind a moving pointer and one at rest; the Motion page switching the trail off and on |
| `tools/test_mouse_acceleration_host.py` | `mouse_event` with relative movements for five settings of the thresholds and six of the pointer speed: every movement as Windows 98 and 95 made it, what is left below a pixel included |
| `tools/test_animation_host.py` | `DrawAnimatedRects` with "MinAnimate" on and off: the answers, the time, the caption's path sampled from a second thread; a popup menu sliding in and opening at once |
| `tools/test_animated_cursor.py` | the chunks, frames, sequence and rates of an animated cursor file, the step shown at a time, the files USER refuses |
