# The accessibility settings and High Contrast

## The settings

`SystemParametersInfo` answers and sets the accessibility structures
(`FILTERKEYS`, `TOGGLEKEYS`, `MOUSEKEYS`, `STICKYKEYS`, `ACCESSTIMEOUT`,
`SERIALKEYS`, `SOUNDSENTRY`, `HIGHCONTRAST`) and the switches ShowSounds,
the keyboard preference and the screen reader, actions 32h to 47h
(`src/x86_accessibility.inc`). USER keeps them for the whole machine;
`SPIF_UPDATEINIFILE` writes them under
`HKEY_CURRENT_USER\Control Panel\Accessibility`, one string value per flag
and per number, as Setup leaves them, and `SPIF_SENDCHANGE` sends
`WM_SETTINGCHANGE` with the action. A structure of another `cbSize` is
refused, and whether a feature is available belongs to the machine, not
to the caller. StickyKeys, FilterKeys and MouseKeys act on the keys and
show their status indicators (below), ToggleKeys sounds a tone for the lock
keys, ShowSounds is the metric `SM_SHOWSOUNDS`. Those four and High
Contrast go on and off by their hot keys, after a confirmation box (below).

## High Contrast and the appearance schemes

Turned on, High Contrast puts a scheme into effect and keeps the one that
was current; turned off, that one comes back. A scheme is a binary value
under `HKEY_CURRENT_USER\Control Panel\Appearance\Schemes`, the record
Display Properties writes there: the colours, the metrics of the frame
(`NONCLIENTMETRICS`, 340 bytes) and the font of the icon titles. The
version in front of the record says its layout:

| | version 1 | version 4 |
| --- | --- | --- |
| written by | Display Properties of Windows 95 | Display Properties of Windows 98 |
| version | word at 0 | dword at 0 |
| `NONCLIENTMETRICS` | at 2 | at 4 |
| icon title font | 16-bit `LOGFONT` at 342: five words, eight bytes, the face name (50 bytes) | `LOGFONT` at 344 (60 bytes) |
| colours | 25 at 392 (492 bytes in all) | 29 at 404 (520 bytes in all) |

The helper below also writes version 1, with 29 colours (508 bytes).

The port read every record as version 4. The schemes of Windows 95 are 492
bytes, shorter than that layout needs, so none was put into effect and High
Contrast changed nothing there. Both layouts are read now
(`Application::ApplyAppearanceScheme`); the words of the 16-bit `LOGFONT`
are widened with their sign.

### Who chooses the scheme

USER does not. `SPI_SETHIGHCONTRAST` keeps the pointer in
`lpszDefaultScheme`, not the text, and writes no name into the registry;
`SPI_GETHIGHCONTRAST` answers that pointer, none before the first set, and
leaves the caller's buffer as it was. The scheme is chosen by the helper
`ENABLE3.DLL` (`HELPER_SETHIGHCONTRAST`, `HELPER_CLEARHIGHCONTRAST`), a
moment after the call has returned:

- It acts only when "Enabled" of
  `HKCU\Control Panel\Accessibility\HighContrast` says it has not done so
  already, and sets it to 1 when it turned High Contrast on, to 0 when off.
- On: the current scheme is "Current" of `Control Panel\Appearance`; without
  one, the screen's appearance is saved as the scheme "Pre-High Contrast
  Scheme". Its name is kept as "Pre-HighContrast Scheme" (no space). The
  scheme put into effect is "High Contrast Black (large)", unless "High
  Contrast Scheme" of the HighContrast key names another, unless "Volital HC
  Scheme" of `Control Panel\Appearance` names yet another.
- Off: the kept scheme comes back; when it was the saved one, that scheme
  and "Current" are deleted.

The port did as if USER chose: it copied the name into the caller's
buffer, put the structure's scheme into effect, wrote it as "High Contrast
Scheme" and kept the old one as "Pre-High Contrast Scheme". It does as the
helper does now (`Application::HighContrastScheme`), before the call
returns. `tools/high_contrast_fixture.c` was measured in Windows 98 SE and
95 OSR2 under QEMU, and `tools/test_high_contrast_host.py` compares the
port with what they wrote, by the Windows on the drive. Not followed:

- the moment: Windows changes the colours about a third of a second after
  the call (Windows 95) or later;
- the pointers of `SERIALKEYS`: Windows copies the port names into the
  caller's buffers and points the structure at its own copies; the port
  copies the same text and leaves the caller's pointers;
- Windows 98 with no scheme named: its `DESK.CPL` (`DeskSetCurrentSchemeA`,
  which the helper of Windows 98 calls; Windows 95's goes through
  `DESKCP16.DLL`) put only the metrics of "High Contrast Black (large)"
  into effect under QEMU, a caption of 31 pixels, and kept the colours and
  "Current", although it reported success. The port puts the whole scheme
  into effect, as Windows 95 does and as Windows 98 does for a scheme the
  registry names. Why Windows 98 left the colours was not found.

`tools/test_accessibility_host.py` reads and sets every structure from
`tools/accessibility_fixture.c` over two starts and looks at Accessibility
Options; the fixture also writes a scheme of version 1 with its own window
colours, caption height and icon title font, names it as "High Contrast
Scheme", turns High Contrast on and off, and the test checks each of them.

## The status indicators and `\\.\enable`

With its `ShowStatusIndicator` flag (`SKF_INDICATOR`, `MKF_INDICATOR`,
`FKF_INDICATOR`, 20h each), StickyKeys, MouseKeys and FilterKeys show an
indicator in the tray. The indicators are `ACCSTAT.EXE`, a program of the
Windows folder, and it lives on the device `\\.\enable` of Windows'
accessibility VxD (ENABLE, extended by `ENABLE2.VXD`). Neo98 had no such
device: nothing started ACCSTAT, and ACCSTAT started by hand showed its
"Enable.vxd could not be found" box. The device now lives in
`src/x86_accessibility.inc` (`Application::EnableVxdControl`), built on the
state the keys already keep, measured in Windows 98 SE under QEMU with
`tools/enable_vxd_fixture.c` and read out of `ENABLE2.VXD` and `ACCSTAT.EXE`.

The device opens as `\\.\enable` in any case of letters, not as
`ENABLE.VXD` or `ENABLE2`. Its control codes write no count of bytes:

| Code | Input | Output |
| --- | --- | --- |
| 100h | — | 400h |
| 102h | — | the features (below) |
| 103h | — | the modifiers and the features, eight bytes whatever the output's size |
| 104h | {1, window, message} registers, {0, window, message} lets go | — |
| other | — | nothing, success |

A registered window gets the message it named (ACCSTAT's is
`RegisterWindowMessage("AccessStatusChange")`), posted:

| wParam | When | lParam |
| --- | --- | --- |
| 0 | at every `SPI_SET` of StickyKeys, MouseKeys or FilterKeys, and when a hot key turns one of them or High Contrast on or off (below) | the features: 1 StickyKeys, 40h MouseKeys, 100h FilterKeys on, 800h High Contrast turned on by its hot key; with the other bits as they were before |
| 1 | when the modifiers StickyKeys holds change | Shift 1, Ctrl 2, Alt 4; beside each its side: Shift 8 (left) or 40h (right), Ctrl 10h or 80h, Alt 20h or 100h, six bits higher when locked; a right Ctrl or Alt stands six bits higher latched too (2002h, 4004h) |
| 2 | when the button MouseKeys clicks or holds changes, after the first feature goes on, at each Num Lock | the button (1 left, 2 right, 3 both), 8 when it holds the left one, 4 the right one, 10h while MouseKeys is off by Num Lock |

The other bits of the features: 4000h while a feature is on, 8000h once one
was on since Windows started (a set with all of them off leaves it out),
10000h once ACCSTAT was started, until none is on. When a feature goes on with its indicator and ACCSTAT was not started,
Windows starts it; Neo98 does so at the next message request of a program
(`Application::ServeAccessibilityStart`), with `WinExec`. ACCSTAT reads the
three structures at each message of wParam 0 and ends itself when no feature
with its indicator is left. In the tray it shows its small pictures: the
three keys of StickyKeys with the held ones hatched (latched and locked
alike), the mouse of MouseKeys with the chosen button hatched and a held one
black, a crossed-out mouse while Num Lock keeps the keypad digits, the
stopwatch of FilterKeys.

Turning StickyKeys off through `SystemParametersInfo` lets the modifiers it
holds go at once; before, they stayed until the next key.

Not followed (docs/KNOWN-GAPS.md):

- 103h is all the indicators need; 101h answers four numbers in Windows
  (30h, 2, 2, 1F4h) whose meaning was not found, and nothing here;
- when Num Lock makes MouseKeys inactive, Windows posts its state a second
  time, a second or more later; Neo98 once. At each Num Lock, Windows posts
  MouseKeys as it was before the press (on, on, off over two presses from
  Num Lock off), and so does Neo98;

`tools/test_enable_vxd_host.py` runs the fixture on the desktop of the first
logon, presses the keys it asks for, compares its lines with those of
Windows 98 SE and finds ACCSTAT's small picture of each moment in the tray.

## The hot keys and their confirmation box

With its `HOTKEYACTIVE` flag a feature goes on and off by its hot key:

| Feature | Hot key | Bit of the helper | Strings | Page of Settings |
| --- | --- | --- | --- | --- |
| StickyKeys | Shift five times in a row, at the fifth release | 1 | 100 | 1 |
| FilterKeys | Right Shift held eight seconds, at a repeat of the key | 100h | 200 | 1 |
| MouseKeys | Left Alt + Left Shift + Num Lock | 40h | 300 | 4 |
| High Contrast | Left Alt + Left Shift + Print Screen | 800h | 400 | 3 |
| ToggleKeys | Num Lock held five seconds, at a repeat of the key | 200h | 500 | 1 |

Turning a feature off takes the hot key alone. Turning it on asks first
when its `CONFIRMHOTKEY` flag is set too, as Setup leaves the flags of all
five (with `HOTKEYACTIVE` off). The box is the accessibility helper's,
`HELPER_DISPLAYWARNING` of `ENABLE3.DLL`, which the VxD calls at
application time with the feature's bit; Neo98 shows it from a thread of
its own in the first process (`Application::AccessConfirmDialog`), with
dialog 1 and the strings of `ENABLE3.DLL` on the drive:

- the title is the feature's first string ("StickyKeys", "FilterKeys",
  "MouseKeys", "HighContrast", "ToggleKeys"), the text its next strings
  until one is missing, then string 800: two line breaks and "Click OK to
  turn this feature on.  If you do not want to use the feature, click
  Cancel.";
- OK (the default button, with the focus), Cancel, Settings... and the check
  box "Turn off keyboard shortcut for this accessibility feature";
- centred on the screen without the taskbar (`SM_CXFULLSCREEN`,
  `SM_CYFULLSCREEN`, halves rounded to zero), always on top, and in front:
  it takes the foreground although another program had the last input;
- while it is open no other program runs: the clock of the taskbar stands
  still, a program waiting for messages gets none, and the window that lost
  the foreground keeps its active caption until it runs again; the keys go
  to the box. Neo98 runs only the thread of the box meanwhile
  (`AccessConfirmThreadRunnable`) and posts the keys to the box's focus,
  past a mouse capture another thread of its process may hold.

The answer:

| Answer | What it does |
| --- | --- |
| OK (Enter) | the feature goes on |
| Cancel (Esc) | nothing |
| OK or Cancel with the check box ticked (Alt+T) | `HOTKEYACTIVE` goes off; the feature stays off |
| Settings... (Alt+S) | as Cancel, then `rundll32.exe Shell32.dll,Control_RunDLL access.cpl,,PAGE` opens Accessibility Options at the feature's page |

A feature turned on or off by its hot key or its box is written into the
registry as `SPIF_UPDATEINIFILE` writes it, with no `WM_SETTINGCHANGE`
(High Contrast's scheme sends its own: 2Fh, 2Fh, 2Ah on, 2Fh, 2Ah off), and
`\\.\enable` posts wParam 0. The Num Lock of the MouseKeys hot key goes no
further when it turns MouseKeys on or asks for the box, so that the keypad
moves the pointer at once; when it turns MouseKeys off, Num Lock goes on as
a key. With the `HOTKEYSOUND` flag the feature's change sounds a rising tone
for on and a falling one for off.

`tools/access_confirm_fixture.c` was measured in Windows 98 SE under QEMU,
with real keys; `tools/test_access_confirm_host.py` compares Neo98's lines
with those, and the box in its pictures with the black pixels of the box in
Windows' pictures. QEMU's keyboard does not repeat a held key, and the hot
keys of FilterKeys and ToggleKeys did nothing there; their boxes are the
same dialog with their own strings. Not measured: the sound (the PC speaker
of QEMU wrote nothing to compare), a click on the box with the mouse, and a
hot key while a box is open (Neo98 ignores it).
