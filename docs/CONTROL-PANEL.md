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

## Tests

| Test | What it holds |
| --- | --- |
| `tools/test_pointer_scheme_host.py` | a scheme of the fixture: the arrow already shown turns into the scheme's cursor, the handles loaded before draw it, the animated busy cursor steps; `SetSystemCursor`; the originals back without values; the scheme in a new session and in a 16-bit program; the Pointers page with "Animated Hourglasses" |
| `tools/test_animated_cursor.py` | the chunks, frames, sequence and rates of an animated cursor file, the step shown at a time, the files USER refuses |
