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
to the caller. StickyKeys, FilterKeys and MouseKeys act on the keys,
ToggleKeys sounds a tone for the lock keys, ShowSounds is the metric
`SM_SHOWSOUNDS`.

## High Contrast and the appearance schemes

Turned on, High Contrast puts the scheme it names into effect, and the
scheme that was current (`Control Panel\Appearance`, "Current") is kept;
turned off, that one comes back. A scheme is a binary value under
`HKEY_CURRENT_USER\Control Panel\Appearance\Schemes`, the record Display
Properties writes there: the colours, the metrics of the frame
(`NONCLIENTMETRICS`, 340 bytes) and the font of the icon titles. The
version in front of the record says its layout:

| | version 1 | version 4 |
| --- | --- | --- |
| written by | Display Properties of Windows 95 | Display Properties of Windows 98 |
| version | word at 0 | dword at 0 |
| `NONCLIENTMETRICS` | at 2 | at 4 |
| icon title font | 16-bit `LOGFONT` at 342: five words, eight bytes, the face name (50 bytes) | `LOGFONT` at 344 (60 bytes) |
| colours | 25 at 392 (492 bytes in all) | 29 at 404 (520 bytes in all) |

The port read every record as version 4. The schemes of Windows 95 are 492
bytes, shorter than that layout needs, so none was put into effect and High
Contrast changed nothing there. Both layouts are read now
(`Application::ApplyAppearanceScheme`); the words of the 16-bit `LOGFONT`
are widened with their sign.

`tools/test_accessibility_host.py` reads and sets every structure from
`tools/accessibility_fixture.c` over two starts and looks at Accessibility
Options; the fixture also writes a scheme of version 1 with its own window
colours, caption height and icon title font, names it, turns High Contrast
on and off, and the test checks each of them.
