# Changing the display mode

Programs change the mode with `ChangeDisplaySettings`; Display Properties
does it on its Settings page. Neo98 has one display adapter of its own
(`src/neo98_hardware.h`): the registry the host starts from names it, with
`framebuf.drv` as its driver (`Class\Display\0000\DEFAULT`, "drv"), and its
modes are those of `src/win98_display_modes.h`.

## The refresh rate

The display of Neo98 has 60 pictures a second. A game that draws as fast as
it can waits for the next picture at its flip, as on a card of the time, and
two of them need that: the menu of Moorhuhn moves by the picture and raced
at several hundred a second, and the menu of Expendable counts a thousand
pictures until its demo begins, which was over after one second. So 60 stays
the rate of a machine nobody changed.

**View > Refresh rate** gives Windows another one: 75, 85, 100, 120 or
144 Hz, as far as the monitor goes, or the monitor's own. It works at once
and is kept in `settings.ini` as `display.refresh`, a rate from 60 to 240 or
`monitor`; `--refresh-rate` takes the same for one start. A game machine is
made with the rate of the machine it comes from and keeps its own, so a game
that counts pictures can stay at 60 beside one that does not.

What the rate changes in Windows (`RefreshHertz`, `src/x86_app.h`):

- a flip, a whole-frame `Unlock` and DCI wait for the next picture of that
  rate (`PaceFrame`, `src/x86_ddraw_driver.cpp`), and so do Glide's buffer
  swaps;
- `WaitForVerticalBlank`, the scan line, the retrace bit of port 3DAh and
  Glide's `grSstVRetraceOn` follow the same raster; the retrace takes
  1.2 ms at every rate, so that a program which waits for its begin and then
  for its end wakes in time for both;
- `GetMonitorFrequency` and the display mode of Direct3D 8 and 9 name it.

The list of display modes names no rates, as before: a program that asks for
60 Hz or for the chosen rate gets the mode, and the rate stays the person's.

The window shows as many pictures as Windows makes, and never more than the
monitor can. On a monitor of 60 Hz a machine of 120 Hz therefore runs at
120, and every second picture is seen. `monitor` follows the window to
another monitor; a monitor of 59.94 Hz is one of 60, and one below 60 leaves
Windows at 60. `neo98-kms` takes the rate of the screen it drives.

`tools/test_ddraw_flip_pace_host.py` measures flips and vertical blanks at
60 and 120 Hz, `tools/test_refresh_rate.py` the choice, the menu's rates and
the setting, `tools/test_refresh_rate_host.py` the menu and the restart.
`NEO98_HOST_REFRESH=N` names the rate of the monitor for a test.

## The flags of ChangeDisplaySettings

USER takes the flags of `ChangeDisplaySettingsA` (USER.620) and of
`ChangeDisplaySettingsExA` alike: one in `0FFFFFC0h` is
`DISP_CHANGE_BADFLAGS`, `CDS_VIDEOPARAMETERS` (20h) without the parameter of
the Ex entry `DISP_CHANGE_BADPARAM`, and `CDS_TEST` drops
`CDS_UPDATEREGISTRY`. `CDS_RESET` (40000000h), `CDS_NORESET`, 20000000h
and 80000000h are taken. Windows 95 refuses more: any flag in `3FFFFFF8h`,
`CDS_NORESET` and `CDS_GLOBAL` among them, and `CDS_TEST` together with
`CDS_UPDATEREGISTRY`. Neo98's `ChangeDisplaySettingsA` refused every flag
outside `1000001Fh`, `CDS_RESET` with them.
`tools/display_change_flags_fixture.c` asks with `CDS_TEST` and each flag;
`tools/test_display_change_host.py` compares with what Windows 98 SE and 95
OSR2 answered under QEMU.

## The mode of the registry

`ChangeDisplaySettings` with no DEVMODE, or with one that names no size,
asks for the mode of `HKEY_CURRENT_CONFIG\Display\Settings` ("Resolution",
"BitsPerPixel"). While the host gives the desktop its own size (the
seamless view, `neo98-kms --desktop`), that size stands in for the
registry's. A size the program wrote into that key itself
(`RegSetValueEx`) since the host gave its size is the program's choice, and
the host's size gives way to it, as to one written by
`ChangeDisplaySettings` with `CDS_UPDATEREGISTRY`; the host's size written
back gives the desktop back to the host (`AskedRegistryDisplayMode`,
`src/x86_user_session.cpp`).

## The sizes of the host's screen

Besides its fixed modes the driver offers the size that fills the host's
screen in full screen, one pixel per point (`OfferHostScreen`), and the same
screen with larger pixels: one and a half and two points per pixel, rounded
down to even sizes, unless that is below 800 by 600. On a Mac with 1728 by
1117 points these are 1728 by 1117 and 1152 by 744; 864 by 558 is too small.
The picture is sharp where a pixel of the guest is a whole number of pixels
of the screen: three or four on most Retina screens. Otherwise it is
smoothed: at one and a half points on other screens, and where rounding down
makes neither side fit exactly, as 1194 by 746 on 1792 by 1120 points
(`Table`, `src/win98_display_modes.h`, `tools/test_host_screen_mode.py`).
The size the seamless view or `--desktop` gives the desktop comes without
them.

**View > Keep full screen below the notch** (`fullscreen.below-notch = 1`,
`--below-notch`) leaves the strip beside the camera housing of a MacBook
black. The height of the strip is the display's `safeAreaInsets`, and the
sizes offered are those of the rest: 1728 by 1085 and 1152 by 722 for a strip
of 32 points. A desktop that has one of the sizes of the whole screen gets the
same one of the rest at once, and back (`ResizeHostScreen`); another size
stays and is centred below the strip. The menu has the item only while a
display with a notch is there or the choice is on. The seamless view is below
the menu bar anyway. `NEO98_HOST_NOTCH=N` names the height for a test.

## Display Properties of Windows 95

Its Settings page (`DESKCP16.DLL`) changes a mode at once only when nothing
asks for a restart. `Display_SetMode` of SETUPX writes the new mode into
the registry and asks for one when the driver the registry names for the
adapter is not the file of the loaded DISPLAY module (it compares the names
without the path). The page then asks `ChangeDisplaySettings` with
`CDS_TEST | CDS_RESET`, offers the change without restarting ("Windows will
now adjust your display settings"; for other colours first the
Compatibility Warning of OSR2), changes the mode with `CDS_RESET` and a
DEVMODE that names only `dmDisplayFlags`, and asks whether to keep it.

Neo98 answered `C:\WINDOWS\SYSTEM\DISPLAY.DRV` for the DISPLAY module, a file
no Windows has, refused `CDS_RESET`, and took the host's size for the mode
of the registry, so the page asked for a restart for every new desktop area
or colour palette. The DISPLAY module is now the file of the adapter's
driver, `FRAMEBUF.DRV` (`Win16SystemModulePath`, `src/ne_loader.cpp`), and
the change happens as in Windows.

The page offers the modes listed under `MODES` of the adapter's driver key
(`MODES\<bits>\<width>,<height>`, each with an empty default value, as a
display INF writes them). The registry the host starts from had those of
the card the folder was installed on (for the installation under QEMU a
Cirrus Logic: 4, 8, 16 and 24 bits, 24 only up to 800 by 600), so from 32
bits at 1024 by 768 a smaller desktop area also went to 24 bits and the
Compatibility Warning came. The import of the hives now writes the port's
own modes there (`Neo98Hardware::DisplayModes`, the fixed modes of
`src/win98_display_modes.h`: 640 by 480, 800 by 600 and 1024 by 768 at 8,
16, 24 and 32 bits, 320 by 240 at 16 and 640 by 400 at 8) and takes away
those of the old card the port does not offer (`HardwareRemovals`,
`tools/hardware_setup.py`). A smaller desktop area keeps the colours, and
the page goes the way Windows 95 OSR2 goes for a change of the desktop area
alone (measured under QEMU, 640 by 480 to 800 by 600 at 8 bits): no
Compatibility Warning, "Windows will now adjust your display settings", the
new mode, "Do you want to keep this setting?", and `Resolution` in
`HKCC\Display\Settings` with the colours kept. Windows 98's page asks the
driver through `EnumDisplaySettings` and does not read `MODES`.

The monitor Setup found on its machine (`Enum\MONITOR\Default_Monitor\0001`,
"(Unknown Monitor)" on a card without DDC) gives way to the port's monitor
on the same driver key `Monitor\0000`, without the old INF and its modes, so
the Device Manager has one monitor.

## Colours at 16 bits per pixel

The display of 16 bits per pixel is 5-5-5, in Windows 98 SE under QEMU's
Cirrus as in Neo98. DIBENG, the DIB engine every display driver of Windows
98 and 95 builds on, draws the screen, the bitmaps compatible with it and
the DIB sections of 16 bits alike, and has its own idea of the levels: a
five-bit level stands for 0, then 16, 24 ... 248 for 1 to 30, and 255 for
31 (six bits: 0, 8, 12 ... 252, 255); the nearest pixel of a channel is
(value - 4) >> 3 ((value - 2) >> 2), and GetPixel, GetNearestColor and a pen
answer that level's value. Neo98 had all of that already.

A solid brush whose colour the layout cannot show is not the nearest colour
but a dither of the two neighbouring levels of each channel (DIBENG's brush
realization, `1EFC` for 5-5-5 and `1FEE` for 5-6-5): each channel takes the
level at or below its value, and where what is left over (twice that for
six bits) is above the threshold of the pixel's place in a 4x4 matrix

    0 6 1 7
    4 2 5 3
    1 7 0 6
    5 3 4 2

it takes the next level. The 4x4 pattern repeats over the brush's 8x8 and
is turned to the brush origin, which is the DC's (a window's client area),
not the screen's. A colour whose nearest pixel is black fills black: the
check answers the nearest pixel for a colour it cannot show and nothing for
an exact one, and its caller takes nothing, which black is, for exact.
Pens, text, `SetPixel` and the background of `ExtTextOut` take the nearest
colour. Neo98 filled every brush flat with the nearest colour
(`Win98DibDither::Pattern16`, `RealizeBrush` in `src/gdi.cpp`).

USER keeps the colours of `SetSysColors` at the nearest the display shows
(`GetNearestColor`), except `COLOR_BACKGROUND`, `COLOR_ACTIVEBORDER`,
`COLOR_INACTIVEBORDER`, `COLOR_APPWORKSPACE` and `COLOR_INFOBK`, whose
brushes dither: at 16 bits per pixel `COLOR_3DLIGHT` DFDFDF is E0E0E0 and
`COLOR_GRADIENTACTIVECAPTION` 1084D0 is 1088D0. Neo98 kept them at the
nearest only on a display with a palette (`src/user_draw.cpp`). Under
`SetSysColorsTemp` USER fills with the caller's brushes and answers the
caller's colours: the Appearance page makes its brushes of the nearest
colours, all but seven, and hands its scheme's colours as they are, so the
faces of the preview are flat and its gradients and some borders dither
([CONTROL-PANEL.md](CONTROL-PANEL.md), Display, Appearance). Neo98 put the
colours into its table and drew with them.

Measured with `tools/brush_dither_fixture.c` (`tools/test_brush_dither_host.py`)
on the screen, a compatible bitmap and DIB sections of 5-5-5 and 5-6-5, every
grey, the channels alone and a few colours of schemes. QEMU's Cirrus blitter
draws a pattern of 16 bits skewed on the screen (the left half of each of
its rows one row lower, the first row's left half not at all); the test
takes the screen's pictures back to the pattern, which DIBENG's own
drawing into the bitmaps and DIB sections shows unskewed. Windows 95 OSR2's
DIBENG has the same tables.
