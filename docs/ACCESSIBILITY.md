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
