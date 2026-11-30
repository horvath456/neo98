# The Control Panel of Windows 98

The applets of the Control Panel are Windows' own files and run as ordinary
x86 code. What they set ends in a few calls of USER, KERNEL32 and the
registry, and those are Neo98's. This page says, applet by applet, what
each one does on Windows 98 SE, where the value is kept, and what Neo98 does
with it. The measure is the installed `USER.EXE` and `KERNEL32.DLL` of
Windows 98 SE (4.10.2222), and the real Windows 98 SE measured in QEMU with
the same programs the tests run. Regional Settings, Sounds and Network have
pages of their own: [REGIONAL-SETTINGS.md](REGIONAL-SETTINGS.md) and
[LOCALES.md](LOCALES.md), [EVENT-SOUNDS.md](EVENT-SOUNDS.md) and
[SOUND-MAPPER.md](SOUND-MAPPER.md), [NETWORK-APPLET.md](NETWORK-APPLET.md).

## The plain numbers of USER

USER reads these once, in its start-up code, each as an integer (a `REG_SZ`
of some length, then its digits) or as a string, under
`HKEY_CURRENT_USER` and nowhere else: there is no `WIN.INI` behind these
settings. `SystemParametersInfo` stores a value as a `REG_SZ` of `"%d"` when
`SPIF_UPDATEINIFILE` is given, and broadcasts `WM_SETTINGCHANGE` with the
action when that write succeeded and `SPIF_SENDCHANGE` is given.

| Value | Key under `HKCU\Control Panel` | Actions | Default without a value |
| --- | --- | --- | --- |
| the 29 colours, `"red green blue"` | `Colors`, under the name of each | none: the Appearance page stores them and calls `SetSysColors` | the built-in table |
| `KeyboardSpeed`, `KeyboardDelay` | `Keyboard` | 10/11, 22/23 | 15 and 0, and the keyboard is left alone |
| `DoubleClickSpeed` | `Mouse` | 32, `SetDoubleClickTime` | 500 ms |
| `MouseThreshold1`, `MouseThreshold2`, `MouseSpeed` | `Mouse` | 3/4 | 2, 0, 1 |
| `SwapMouseButtons` | `Mouse` | 33, `SwapMouseButton` | not swapped |
| `MouseSensitivity` | `Mouse` | 112/113 | 10 |
| `MouseTrails` | `HKEY_CURRENT_CONFIG\Display\Settings` | 93/94 | 0 |
| `CursorBlinkRate` | `Desktop` | none: the Keyboard page stores it and calls `SetCaretBlinkTime` | 500 ms |
| `DoubleClickWidth`, `DoubleClickHeight` | `Desktop` | 29, 30 (system metrics 36, 37) | 4 |
| `DragWidth`, `DragHeight` | `Desktop` | 76, 77 (system metrics 68, 69) | Neo98 keeps its 4 |
| `MenuDropAlignment` | `Desktop` | 27/28 | 0 |
| `MenuShowDelay` | `Desktop` | 106/107 | 400 ms |
| `WheelScrollLines` | `Desktop` | 104/105 | 3 |
| `DragFullWindows` | `Desktop` | 37/38, `FALSE` without the Plus module | 0 |
| `UserPreferencemask`, four bytes | `Desktop` | 1000h to 100Fh: an even action answers bit (action - 1000h) / 2, the odd one sets it | what Setup wrote (BEh) |
| `ForegroundLockTimeout`, `ActiveWndTrkTimeout`, `ForegroundFlashCount`, four bytes each | `Desktop` | 2000h/2001h, 2002h/2003h, 2004h/2005h: the get action writes the value, the set action takes `pvParam` itself (not `uiParam`) and writes it as `REG_BINARY`, as the preferences mask | 15000 ms, 0, 3 |
| `IconSpacing`, `IconVerticalSpacing`, twips when negative | `Desktop\WindowMetrics` | 13, 24 | 75 pixels at 96 dots per inch |
| `MinAnimate` | `Desktop\WindowMetrics` | 72/73 (`ANIMATIONINFO`) | 1 |
| `Beep`, `"Yes"` or `"No"` | `Sound` | 1/2 | on |
| the pointer scheme | `Cursors`, `Icons` | 87, 88, `SetSystemCursor` | USER's own cursors and icons |

`src/x86_control_panel.inc` reads them when USER starts
(`Application::LoadControlPanelSettings`) and serves the actions
(`ControlPanelParameters`); the numbers live in `User::Settings`
(`src/user_settings.h`). The name of the preferences mask is
`UserPreferencemask`. An action USER does not have answers `FALSE` and
leaves the last error as it was. The three actions from 2000h are Windows
98's (Windows 95 answers `FALSE` for them, `tools/test_spi_answers_host.py`);
the first of them is the time after the user's last key or click in which
no other program may take the foreground
([ACTIVATION-QUEUES.md](ACTIVATION-QUEUES.md)). They are read with the
others (`Application::LoadUserStartSettings`, `src/x86_user.cpp`) and
served in `Application::SystemParametersService`; Neo98 answered `FALSE`
for them before.

`NEO98_TRACE_SETTINGS=1` logs every call of `SystemParametersInfo` with its
answer (`SETTINGS SystemParametersInfo action=... result=...`); the actions
each applet uses below were found with it.

### The repeat of a held key

A PC keyboard repeats the key that went down last while it is held: after
the delay, at the rate Windows programs into its controller, from 30
characters a second to 2. Without a stored speed USER starts with 15 and
does not program the keyboard. The host's keyboard repeats by the host's
settings; until Windows has set the keyboard Neo98 lets those repeats pass.
Once a speed is stored or set, `Application::TypematicKey` drops the
repeats the host sends and `TypematicPulse` makes its own on the clock of
the machine. Injected keys (`keybd_event`, `SendInput`) are not touched.

### Colours

`SetSysColors` writes nothing; the Appearance page writes each colour under
its name and USER reads them at the next start. Popup menus take
`COLOR_MENU`, `COLOR_MENUTEXT`, `COLOR_HIGHLIGHT`, `COLOR_HIGHLIGHTTEXT`
and `COLOR_GRAYTEXT` ([POPUP-MENUS.md](POPUP-MENUS.md)).

## Date/Time

A PC keeps what `SetLocalTime` and `SetSystemTime` set in its battery
clock. Neo98 never sets the host's clock: it keeps the distance between the
guest clock and the host's local clock, in milliseconds, in a small text
file beside drive C:, `<drive>.clock` (`tools/clock_file.h`; `--clock FILE`
names another), and adds it to the host's time at the next start. Removing
the file, or starting once with `--host-clock`, gives the host's time
again. The time zone and its daylight state are kept in
`HKLM\System\CurrentControlSet\Control\TimeZoneInformation`. The page
sets the clock with every Apply, also when only the zone changed.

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
A mode that goes converted into the host's frame (another size or depth,
a DirectDraw mode of a program's) gets its trail as well: each picture is
drawn into a patch of the mode with the older ones it overlaps
(`MoveModePointer`); before, such a mode had the pointer alone. In the
seamless view the host's own pointer shows the cursor: Neo98 keeps the
trail there by the same rule without drawing it (`AdvanceHostTrail`,
`HostPointerTrail` in `src/user_cursor.inc`), and the host shows it:

- The X11 host (also under XWayland, the default in a Wayland session)
  shows each picture as a small window of its own over everything, shaped
  to the cursor's opaque pixels and transparent to the mouse
  (`tools/host_seamless_linux.h`).
- The native Wayland host (`SDL_VIDEODRIVER=wayland`) may not put a window
  of its own at a place of the screen, nor does it know where its windows
  lie. The pointer's picture is its own to draw, though, and may be larger
  than a cursor: the pictures of the trail go into it around the hot spot,
  oldest lowest, the pointer over them (`tools/host_seamless_wayland.h`).
  The compositor shows it over everything and the mouse passes through it.
  Between a move and the next picture the compositor carries the trail
  along with the pointer for a frame, and a picture farther than 512 pixels
  from the pointer is left out. As the trail is placed from the pointer in
  the guest's coordinates, a trail that crosses from one window into
  another lies where the guest has those windows, not where the compositor
  put them.
- The macOS host shows each picture as a small borderless window over the
  guest's windows, transparent to the mouse, with the Mac cursor the
  pointer had there, as the pointer itself shows it (`Trail` in
  `tools/host_seamless.mm`, `seamless_trail` in `tools/neo98_host.cpp`).
  This is written after the X11 host and has not yet been built or seen on
  a Mac.

Before, the seamless view had no trail.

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
Windows 98, which keeps the scaled value in a signed byte (-12 mickeys at
speed 20 with both doublings are -168 pixels, and the pointer goes 88 to
the right); at the speed of 10, which scales by 1, nothing wraps (40
mickeys doubled twice move 160). Neo98 does the same; it moved the whole
way before. The pointer then stays on the screen: the two numbers of the
fixture that came out -100 in Windows, where the wrap gives -116 and -102,
are movements from x 100 that stop at the left edge. Neo98 let a pointer
that `mouse_event` moved leave the screen; it keeps it there now, as
`SetCursorPos` does.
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

## Display, the monitors' layout

`AlignRects(rects, count, primary, flags)` of USER32 lays out the
rectangles of the monitors for the Settings page. Measured in Windows 98 SE
with `tools/align_rects_fixture.c` (sixteen layouts of one to four
rectangles, seven flag values): no rectangle and more than nine answer
`FALSE`; one only moves to 0,0. Several snap their left and top edges to
multiples of eight, `(x + 3) & ~7`, unless flag 1; unless flag 2, those
that overlap are pushed apart, the later one along the axis on which their
centres lie further apart for their size (along x when even), and unless
flag 2 or 4 the gaps close: of the rectangles not yet joined to the first
(edges or corners that meet), the nearest moves straight to a joined one,
diagonally beside a corner, and one not joined yet makes way when that
makes an overlap. At last the first rectangle moves to 0,0; the primary
index is never read, and other flags change nothing. Neo98 stopped the
program for two or more; test: `tools/test_align_rects_host.py` (all 119
lines).

## Display, Appearance

The page stores a scheme's colours under `HKCU\Control Panel\Colors` and
its sizes and fonts with `SPI_SETNONCLIENTMETRICS`, `SPI_SETICONMETRICS` and
the icon spacing; USER keeps the fonts as `LOGFONT16` of fifty bytes under
`Desktop\WindowMetrics` (`tools/test_appearance_scheme_host.py`). A program
started after Apply takes the new colours, menus included.

Its preview is a window of the page's own class: it draws two windows, a
menu bar, a message box and the desktop with the scheme's colours and
fonts, the bar with `DrawMenuBarTemp` and the scheme's menu font, the
captions with `DrawCaptionTemp`. The preview of every scheme and of every
item of Windows Standard was taken in Windows 98 SE under QEMU and in
Neo98, at 96 and at 120 dots per inch, and compared pixel by pixel
(51 pictures each). Before, none of them was the same: the bar's labels
stood two pixels too far right and the selected item was blue
(2442 pixels at 96, 3028 at 120 dots per inch in Windows Standard, up to
5959 in the large schemes), the bar of a large font ran together, and a
grey ring framed the whole preview where Windows has the dialog's face.
Now 42 of the 51 pictures at 96 and 50 at 120 dots per inch are the same to
the pixel ([POPUP-MENUS.md](POPUP-MENUS.md), The menu bar;
[FRAME-PAINT.md](FRAME-PAINT.md), The colour of a thin border).

`tools/test_appearance_preview_host.py` repeats the comparison for every
scheme with a program of its own (`tools/appearance_preview_fixture.c`),
which cuts the picture at the preview control's own rectangle, read from
the dialog, at 800 by 600 pixels and 16 bits per pixel, the mode Windows 98
under QEMU offers, at 96 and 120 dots per inch: 62 of the 66 previews are
the same to the pixel in the 5, 6 and 5 bits of that mode. The page makes
the brushes it hands `SetSysColorsTemp` of the nearest colours the display
shows (`GetNearestColor`), all but those of `COLOR_SCROLLBAR`,
`COLOR_BACKGROUND`, the two border colours, `COLOR_APPWORKSPACE`,
`COLOR_INFOBK` and 25, and hands its colours as they are: USER fills the
faces with the brushes, flat, and draws the captions' gradients from the
colours, a dither of two levels where 16 bits cannot show them
([DISPLAY-MODE.md](DISPLAY-MODE.md), Colours at 16 bits per pixel). Neo98
drew every colour flat, and 25 previews were the same only averaged over 3
by 3 pixels. The large High Contrast
schemes showed a second sunken line under the bar: the preview draws the
client edge of its window first and the bar over it, and where the scheme's
menu font does not let the items fit in one row, USER wraps them into rows
below, fills and draws every row and answers the strip's height
(`DrawMenuBarTemp`, measured with `tools/menu_bar_look_fixture.c`); Neo98
drew the first row alone. In High Contrast White the items Disabled and
Selected stood one and two pixels left of Windows': the scheme's menu font
is MS Sans Serif made bold by GDI, and the extent of such a text has the
overhang of one pixel more than its characters ("Normal" 40, not 39;
`tools/test_menu_temp_host.py`). Left, and listed by the test: the three
extra large High Contrast schemes and High Contrast White extra large at 96
dots per inch, where the client edge still shows a few rows above where the
wrapped bar covers it in Windows; `DrawMenuBarTemp` draws and answers as
Windows for their font (Arial of 30 pixels), so the cause lies elsewhere.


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
| combo box | the drop-down list slides down (or up, when it opens above the box) for 175 ms, as `AnimateWindow` with `AW_SLIDE` does; `CB_SHOWDROPDOWN` shows it whole about 170 ms later than without the switch, and USER keeps the thread of a program that samples the screen meanwhile waiting until it is down (`tools/control_animation_fixture.c`) | the same (`SlideWindowIn`, `src/x86_animation.cpp`): the list is shown and paints as always, and USER lays the step of each moment over it at every composition (`ShowScreenOverlay`, `src/user.cpp`); a sampling thread of the same program sees the steps |
| list box | `WM_VSCROLL` by a page or a line scrolls with `ScrollWindowEx` and `SW_SMOOTHSCROLL`: USER prints the window's new picture (`WM_PRINT`), scrolls a tenth of the distance first, at least a pixel, and then sizes each step by the time the first one took so that the whole scroll lasts 200 ms (the high word of the flags, 0 for that); a page of 11 rows took about 210 ms in 11 steps, a line of 13 rows about 150 ms in steps of a pixel. `LB_SETTOPINDEX` jumps | a tenth first and the whole in 200 ms (`SmoothScroll`): the list paints whole rows only, so the steps between are made of its picture before and after the scroll, laid over it as for the combo box; `LB_SETTOPINDEX` jumps |

USER skips the animations of menus, combo boxes and list boxes, and
`DrawAnimatedRects`, and draws captions without their gradient, while a
journal playback hook (`WH_JOURNALPLAYBACK`) is installed and for 2048 ms
after one was removed: unhooking one notes the time. Measured with the
combo box: with a journal record hook installed the list still slides; with
a playback hook installed, right after it is removed and a second after,
it opens at once; two and a half seconds after, it slides again. Neo98
follows the rule (`User::JournalPlaybackQuiet`): the slide of menus and
combo boxes, the smooth scrolling of list boxes, `DrawAnimatedRects` (which
answers `FALSE` as without "MinAnimate"), the flight of a
caption on a minimize and the gradient of the captions wait for it
([HOOK-TYPES.md](HOOK-TYPES.md)). (This page called it a two-second rule of
a busy system before.)

"Smooth edges of screen fonts" stores `FontSmoothing` (WIN.INI, section
`TrueType`) and calls `SPI_SETFONTSMOOTHING`; `SPI_GETFONTSMOOTHING` answers 16
for the switch on, in Windows 98 as in Neo98. Measured in Windows 98 SE under
QEMU with `tools/font_smoothing_fixture.c`, the display at 16 bits per pixel:
TrueType text is drawn in grey levels on the display, at once after the
switch (no restart), and with `ANTIALIASED_QUALITY` also without it, never
into a DIB section, at the sizes the font's `gasp` table gives grey (Arial
and Times New Roman at 8 pixels and from 18, Courier New at 8 and 40 of the
heights tried); black on white the levels between are bf, 9f and 7f, 4, 6
and 8 sixteenths of the text colour. (The earlier run that found none had a
display of 8 bits per pixel.) Neo98 draws the same now
(`src/gdi_truetype.cpp`, `Draw`): the driver's grey image of the glyph
(`GGO_GRAY4_BITMAP`) rounded to those five levels, blended into the target;
from 18 pixels on the text has as many grey pixels as in Windows 98. At 8
pixels the `gasp` tables of the three faces ask for grey without grid
fitting: Windows scales the glyph from the outline alone, without the font
program, and advances each glyph by its unhinted width. Neo98 drew the
hinted glyph there, with about half Windows' grey pixels; it asks the
driver for the glyph without the font program now (flag 1000h), and of the
23 rows of "Agw Smooth" in the three faces at 8 pixels all are as in Windows
but three pixels of Arial where two glyphs overlap
(`tools/test_smooth_glyph_host.py`, measured with
`tools/smooth_glyph_fixture.c`). Windows 95 OSR2 without Plus! answers 0.

"Use large icons" stores `Shell Icon Size` and sets the icon
spacing (`SPI_ICONHORIZONTALSPACING`, `SPI_ICONVERTICALSPACING`), "Show
icons using all possible colors" stores `Shell Icon BPP`; Explorer reads
both, in Neo98 as on Windows.

## Display, Screen Saver

The page stores its choice as `SCRNSAVE.EXE` of `[boot]` in `SYSTEM.INI`
and the wait with `SPI_SETSCREENSAVETIMEOUT` (`ScreenSaveTimeOut`, seconds)
and `SPI_SETSCREENSAVEACTIVE` (`ScreenSaveActive`), both under
`HKCU\Control Panel\Desktop`; "Password protected" is
`ScreenSaveUsePassword` there, and the password itself is set through
`PASSWORD.CPL`. The power settings of the page are
`SPI_SETLOWPOWERTIMEOUT`, `SPI_SETPOWEROFFTIMEOUT` and their switches.

What Windows 98 does and Neo98 does the same way
(`src/x86_screen_saver.cpp`):

- When no key and no mouse has come for the wait and a saver is chosen,
  USER posts `WM_SYSCOMMAND` with `SC_SCREENSAVE` to the active window (the
  desktop window when there is none); `DefWindowProc` starts the saver
  with `/s`. A program that answers the message itself keeps the saver
  away. The saver says it runs with `SPI_SETSCREENSAVERRUNNING` (61h),
  which answers the flag's previous state. `SPI_GETSCREENSAVERRUNNING`
  (72h) does not read that flag: Windows 98 SE answers TRUE and 0 before
  and after 61h set it and while Flying Windows runs, started by
  `DefWindowProc` for `SC_SCREENSAVE`, with `/s` or by USER after the wait
  (`tools/saver_running_fixture.c`, `tools/test_saver_running_host.py`).
  Neo98 answers the same; it answered 1 once 61h had set the flag.
- The preview of the page starts the saver with `/p` and the handle of the
  little screen; the saver draws into it as a child window. "Settings"
  starts it with `/c` and the page's handle, "Preview" with `/s`.
- The power timeouts put the display to low power and off; in Neo98 the
  host shows a black picture then, until the next key or movement.

The password, measured in Windows 98 SE under QEMU with Flying Windows and
`tools/saver_password_fixture.c` (`tools/test_saver_password_host.py`):

- "Change" on the page starts the saver with `/a` and the handle of the
  sheet; the saver opens MPR's dialog "Change Password" (new password and
  its confirmation), owned by that window, and after OK the box "The
  password has been successfully changed." The password is stored as
  `ScreenSave_Data` under `HKCU\Control Panel\Desktop`, binary data
  holding text: the hex of the password in capitals in the saver's cipher
  and a zero ("ABC" gives `09AC35`).
- With `ScreenSaveUsePassword` 1, the saver asks on its way out with the
  dialog "Windows Screen Saver" of `PASSWORD.CPL`
  (`VerifyScreenSavePwd`), owned by the saver's window. Its field has
  `ES_PASSWORD` and `ES_UPPERCASE`; a wrong password brings the box
  "Passwords": "The password that you typed is not correct. Try typing it
  again." and the dialog stays; the right one is taken.
- An edit with `ES_UPPERCASE` turns every text it takes in to capitals:
  typed, pasted, set with `WM_SETTEXT` or `EM_REPLACESEL`, and the text it
  is created with (USER's insertion of text does it; `ES_LOWERCASE` takes
  the same path to small letters, not measured). Neo98's edit ignored
  the style, so the password typed in small letters was refused and the
  saver never let the user back; it folds the text now with the guest's
  `CharUpperBuff` (`EditCaseFold`, `src/user.cpp`).


## The context menu of an edit control

USER answers `WM_CONTEXTMENU` of an edit control with menu 3 of its
resources (Undo, Cut, Copy, Paste, Delete, Select All; the identifiers are
the messages they send). `src/x86_edit_menu.cpp` has the routine of USER's
edit segment: which items are greyed, the place of a menu opened from the
keyboard, `TrackPopupMenuEx` with `TPM_RETURNCMD | TPM_NONOTIFY |
TPM_RIGHTBUTTON`. The menu is read from the installed `USER.EXE`, like the
system menus.

## More than twenty processes

The session keeps the processes that hold a session block, those that hold
a DIB section, and the processes of the session in arrays of 72: the 64
child processes Neo98 has records for, the first process, and a few that
are ending. `CreateProcess` asks whether there is room before it makes
anything of the child and fails with `ERROR_NOT_ENOUGH_MEMORY`; `WinExec`
answers 8. A process costs about 50 MB of the host's memory.

## Applet by applet

Driven with the input script of `neo98-kms` over private copies of the
drive, a change made, the host ended, started again and looked at. "Kept"
means the value was there after the restart.

| Applet | Windows 98 SE in Neo98 |
| --- | --- |
| Mouse | left-handed, double-click speed, pointer speed: applied and kept. A pointer scheme ("Animated Hourglasses"): applied at once, kept, and there in a new session. Pointer trails: offered, drawn, kept |
| Keyboard | repeat delay, repeat rate, cursor blink rate: applied and kept |
| Display, Appearance | a scheme (Brick): applied, kept, a new program starts in its colours, menus included; its fonts are stored as Windows stores them (`tools/test_appearance_scheme_host.py`). The preview: below |
| Display, Screen Saver | saver and its switch: kept; the saver starts after the wait, previews in the page and opens its settings (above) |
| Display, Effects | show window contents while dragging: applied and kept; "Animate windows, menus and lists": the caption and the menu animate, the combo box and the list box do not (above) |
| Display, Background, Web, Settings | open and draw; not changed in this pass |
| Date/Time | year, time zone: applied and kept, the clock runs on |
| Regional Settings | time style: applied and kept, and shown in the list when the page is opened again ([REGIONAL-SETTINGS.md](REGIONAL-SETTINGS.md)) |
| Sounds | a sound for Asterisk: kept, and it plays ([EVENT-SOUNDS.md](EVENT-SOUNDS.md)) |
| Accessibility Options | StickyKeys: applied and kept |
| Multimedia | volume control on the taskbar: kept ([SOUND-MAPPER.md](SOUND-MAPPER.md)) |
| Passwords | user profiles: kept; "You must restart your computer", as on Windows |
| Network | OK commits and copies from the cabinets on the drive without a disk; the primary logon is kept ([NETWORK-APPLET.md](NETWORK-APPLET.md)) |
| Power Management | opens and draws; not changed in this pass |
| System, Add/Remove Programs, Modems, Internet, ODBC, Scanners and Cameras, Telephony, Game Controllers | open, every page draws; nothing changed in this pass |

Ctrl+Tab in a property sheet goes to the next page when CONTROL is held
while the program handles the Tab: COMCTL32 asks
`GetAsyncKeyState(VK_CONTROL)`. The `ctrl=09` step of the input script
presses and releases CONTROL before the guest has the Tab, so the sheet
moves the focus instead; `keydown=11`, `key=09`, `keyup=11` switch the page.

## Limits

- "Smooth edges of screen fonts": at 8 pixels, where two glyphs of Arial
  overlap, three pixels are a level lighter or darker than in Windows; the
  extents of such text were not measured.
- Pointer trails in the seamless view of macOS are written but not yet
  built or seen on a Mac (above).
- Neo98 answers the actions 2000h to 2005h as Windows 98 does (above), but
  has no lock of the foreground behind `SPI_GETFOREGROUNDLOCKTIMEOUT`: a
  background process that calls `SetForegroundWindow` within the time after
  the user's last key or click gets the foreground all the same.
- The preview of the four extra large High Contrast schemes at 96 dots per
  inch differs in a few hundred pixels (Display, Appearance).


## Tests

| Test | What it holds |
| --- | --- |
| `tools/test_font_smoothing_host.py` | grey levels of TrueType text with and without "Smooth edges of screen fonts" and `ANTIALIASED_QUALITY`, on the screen and in a DIB section, at the sizes of the fonts' `gasp` tables, the levels black on white, in a new session |
| `tools/test_control_settings_host.py` | the numbers of the table, set, read back, in a second process and in a new session; the repeat of a held key for two settings; the colours of a popup menu |
| `tools/test_spi_answers_host.py` | which actions `SystemParametersInfo` answers and with what, as Windows 98 SE answered them, the last error of an action USER lacks |
| `tools/test_guest_clock_host.py` | the clock over a restart, the zone, `--host-clock`, the removed file |
| `tools/test_locale_settings_host.py`, `tools/test_regional_typed_host.py` | Regional Settings: the values that follow from a time and a date picture, the first day of the week, a new locale; text typed into the real applet, read back in a new session |
| `tools/test_event_sounds_host.py`, `tools/test_sound_mapper_host.py` | the sounds of events; the wave mapper's names and the mixer's levels over a restart |
| `tools/test_network_identification_host.py` | Network: OK with and without a change, the copy without a disk, the restart question, the primary logon |
| `tools/test_edit_menu_host.py` | the context menu of a plain, a read-only and a password edit control, and from the keyboard |
| `tools/test_process_count_host.py` | 64 processes at once, the error beyond |
| `tools/test_screen_saver_host.py` | the saver started after the wait with `/s`, its window over the screen, the display off, the picture back after a movement |
| `tools/test_saver_password_host.py` | the password of Flying Windows set with `/a` and stored, asked for on the way out, a wrong one refused and the right one taken, as Windows 98 SE did |
| `tools/test_smooth_glyph_host.py` | smoothed text at 8, 9 and 18 pixels, row by row, and the glyphs of `GetGlyphOutline`, as Windows 98 SE drew them |
| `tools/test_appearance_scheme_host.py` | a scheme applied on the Appearance page, its fonts stored as Windows stores them |
| `tools/test_appearance_preview_host.py` | the preview of every scheme at 96 and 120 dots per inch, cut at the preview control's rectangle, against Windows 98 SE |
| `tools/test_menu_bar_look_host.py`, `tools/test_border_colour_host.py` | the menu bar and `DrawMenuBarTemp` as the preview draws them, and the ring of a thin border, as Windows 98 SE drew them |
| `tools/test_menu_temp_host.py` | `DrawMenuBarTemp` with the menu fonts of the High Contrast schemes: metrics, extents, answer and picture, as Windows 98 SE drew them |
| `tools/test_pointer_scheme_host.py` | a scheme of the fixture: the arrow already shown turns into the scheme's cursor, the handles loaded before draw it, the animated busy cursor steps; `SetSystemCursor`; the originals back without values; the scheme in a new session and in a 16-bit program; the Pointers page with "Animated Hourglasses" |
| `tools/test_mouse_trails_host.py` | `SPI_GETMOUSETRAILS` and `SPI_SETMOUSETRAILS`, the broadcast, the stored value, a new session; five arrows behind a moving pointer and one at rest, also in a mode of 16 bits per pixel; the Motion page switching the trail off and on |
| `tools/test_seamless_trails_host.py` | the seamless view of the X11 host (under xvfb-run): four arrows behind a pointer XTEST moves, at places it passed, none at rest |
| `tools/test_linux_wayland_trails.py` | the seamless view of the native Wayland host (in `tools/weston_session.py` under xvfb-run): the pointer's picture holds four arrows besides its own while XTEST moves the pointer, five arrows on Weston's screen at places it passed, one apart; at rest only the arrow; no X11 window |
| `tools/test_mouse_acceleration_host.py` | `mouse_event` with relative movements for five settings of the thresholds and six of the pointer speed: every movement as Windows 98 and 95 made it, what is left below a pixel included |
| `tools/test_control_animation_host.py` | the combo box's list sliding in down and up, the list box scrolling a page and a line in steps, each with the switches on, and at once with them off, as Windows 98 SE measured |
| `tools/test_animation_host.py` | `DrawAnimatedRects` with "MinAnimate" on and off: the answers, the time, the caption's path sampled from a second thread; a popup menu sliding in and opening at once |
| `tools/test_animated_cursor.py` | the chunks, frames, sequence and rates of an animated cursor file, the step shown at a time, the files USER refuses |
