# The font size of the display

Windows has one setting for how large everything is: the font size of the
display, in dots per inch. "Small Fonts" is 96, "Large Fonts" 120, and
"Other..." takes any size from 20 to 500 percent of the small one. Neo98
reads the setting like Windows does, so the fonts, the dialogs and the parts
of a window are as large as on a PC with the same setting.

## Setting it

In Windows 98: Display Properties, page Settings, Advanced..., page General,
"Font Size". In Windows 95 the list is on the page Settings itself. Windows
asks for a restart, and so does Neo98: the size holds from the next start.

## What Windows stores

| Place | Value |
| --- | --- |
| `HKEY_CURRENT_CONFIG\Display\Settings` | `DPILogicalX`, `DPILogicalY`, `DPIPhysicalX`, `DPIPhysicalY`: the size, four times; `fonts.fon`, `fixedfon.fon`, `oemfonts.fon`: the System, Fixedsys and Terminal fonts of the size |
| `HKEY_CURRENT_CONFIG\Display\Fonts` | the raster fonts of the size: MS Sans Serif, MS Serif, Courier, Symbol, Small Fonts |
| `SYSTEM.INI` | the three system fonts once more in `[boot]`, `aspect=100,size,size` in `[boot.description]` |

Windows has two sets of raster fonts, listed under
`HKLM\Software\Microsoft\Windows\CurrentVersion\FontSize`: one drawn for 96
dots per inch (`VGASYS.FON`, `SSERIFE.FON`...) and one for 120 (`8514SYS.FON`,
`SSERIFF.FON`...). Display Properties installs the set whose number is nearer
to the size, so every size above 108 uses the fonts of 120.

## What follows the size

- `GetDeviceCaps`: `LOGPIXELSX` and `LOGPIXELSY` are the logical size,
  `HORZSIZE` and `VERTSIZE` the pixels of the screen over the physical size
  in millimetres. An inch of the metric and English mapping modes
  (`MM_LOMETRIC`, `MM_TWIPS`...) is that many pixels. `dmLogPixels` of
  `EnumDisplaySettings` is the size too.
- Every font asked for in points: a dialog's font
  (`-MulDiv(points, size, 72)`), `DEFAULT_GUI_FONT`, TrueType fonts.
  A dialog measures its units from its font, so a dialog in 8 point MS Sans
  Serif has units of 6 by 13 pixels at 96 dots per inch, 8 by 16 at 120 and
  10 by 20 at 144. `GetDialogBaseUnits` is the cell of the System font, 8 by
  16 or 10 by 20.
- The parts of a window. Windows keeps their sizes in twips and their fonts
  in points under `HKCU\Control Panel\Desktop\WindowMetrics` and turns them
  into pixels at its start: a caption of -270 twips is 18 pixels at 96 dots
  per inch and 23 at 120. `SystemParametersInfo` with
  `SPI_SETNONCLIENTMETRICS` or `SPI_SETICONMETRICS` and `SPIF_UPDATEINIFILE`
  stores them there the same way. A caption, a small caption and a menu bar
  are never lower than their font and one edge. The windows that are open
  get the new sizes at once: every window is given its frame anew
  (`SetWindowPos` with `SWP_FRAMECHANGED`, so it gets `WM_NCCALCSIZE` and
  `WM_WINDOWPOSCHANGED`), one with a sizing border grows by the change of
  the border on every side, and a window gets taller by the change of its
  caption and of its menu bar, so the client area keeps its size
  (`tools/test_frame_metrics_host.py`). Measured in Windows 98 SE under QEMU
  with `tools/frame_metrics_fixture.c` (`log`), the messages while
  `SystemParametersInfo` runs, and Neo98 sends the same ones in the same
  order: the top-level windows top to bottom, each child after its parent;
  a window with a sizing border gets `WM_WINDOWPOSCHANGING`,
  `WM_GETMINMAXINFO`, `WM_NCCALCSIZE`, `WM_WINDOWPOSCHANGED`, `WM_MOVE`,
  `WM_SIZE` only when its client area changed (wider scroll bars make it
  smaller), then `WM_SETICON` with 2 when the caption height changed; a
  window without one gets `WM_SETICON` first, then the same with
  `SWP_NOMOVE` (and 0,0 as its place in `WM_WINDOWPOSCHANGING`). Every
  `SetWindowPos` of the walk has `SWP_NOREDRAW`: nothing is painted until
  all frames are done. Then USER invalidates the whole screen and sends each
  visible top-level window `WM_SYNCPAINT`, top to bottom, whose
  `DefWindowProc` sends it and its children `WM_NCPAINT` with 1 and
  `WM_ERASEBKGND`; with `SPIF_SENDCHANGE` the top-level windows get
  `WM_SETTINGCHANGE` last, with `SPI_SETNONCLIENTMETRICS` and "Windows",
  USER's string 0, the section name of every action that names none.
  `WM_PAINT` comes later from the queue. Neo98 painted each window at the
  end of its own `SetWindowPos` (the part it uncovered of itself), sent no
  `WM_SYNCPAINT`, passed the window's place with `SWP_NOMOVE` and an empty
  section name. Under QEMU Explorer's taskbar grew with the caption as
  well: it set the work area while the call ran (a `WM_SETTINGCHANGE` with
  `SPI_SETWORKAREA` came first) and moved two windows that reached below
  its new top or past the right edge into the work area afterwards.
- Minimized windows: `MinWidth`, `MinHorzGap` and `MinVertGap` of the same
  key, in twips, and `MinArrange`, where `SPI_SETMINIMIZEDMETRICS` stores
  them; 154 pixels wide without them.
- The spacing of icons, 75 pixels at 96 dots per inch.
- Scroll bars, and with them the button of a drop-down combo box, which is
  as wide as a scroll bar.

The stock fonts `ANSI_VAR_FONT`, `ANSI_FIXED_FONT` and `OEM_FIXED_FONT` ask
for 12 pixels at every size; they get larger only because the fonts of 120
dots per inch start at 16 pixels. Check boxes and radio buttons stay 13
pixels, and toolbar pictures keep their size, as on Windows.

## Check boxes and radio buttons

USER of Windows 95 and 98 draws the cells of check boxes and radio buttons
once at its start, with the other pictures of buttons, captions, menus and
scroll bars, into one bitmap, and sizes each kind there: the caption
buttons and scroll arrows from the metrics of their parts, the check marks
of menus from the menu font, and the check box and radio button cells as a
constant, 13 by 13 pixels. So they keep 13 pixels at every font size, 1.2 mm
at 144 dots per inch, and so does `LoadBitmap(OBM_CHECKBOXES)`. Neo98 does
the same (`Win98Oem::Size` in `src/win98_oem_bitmaps.h`).

Neo98 has a setting for screens where that is too small:

| Place | Value |
| --- | --- |
| `HKEY_LOCAL_MACHINE\Software\NEO98` | `CheckBoxesFollowFontSize`: `"1"` (or the DWORD 1) for a cell of 13 x dpi / 96 pixels, rounded; absent or anything else for 13 |

It is read at the start with the font size. With it the cell is 16 pixels at
120 dots per inch and 20 at 144, for every button style that draws one
(check box, radio button, three-state box, their automatic forms, checked,
indeterminate, disabled, pressed, `BS_FLAT`) and for the cells of
`OBM_CHECKBOXES`. `DrawFrameControl` draws them at that size from the cells
of the Marlett font, so they are as sharp as the small ones, not stretched.
The caption follows the cell where it belongs (after it, before it with
`BS_LEFTTEXT`), and the focus rectangle frames the caption as before. The
check marks of menus already follow the menu font; nothing else changes.
`tools/test_check_cell_host.py` measures the cells at 96 and 144 dots per
inch with and without the setting.

## Fonts between two sizes

A raster font has only the sizes of its file. The mapper weighs them with
the penalties GDI's own table has for the height: a size above the request
costs 600 and 150 for every pixel, one below it 150 for every pixel missing.
A request between two sizes therefore takes the lower one. GDI also enlarges
a raster size by a whole factor, at the price of 50 and 20 times the factor:
24 point MS Sans Serif at 144 dots per inch, 48 pixels, is the 14 point size
of the 120 set drawn twice as large. `PROOF_QUALITY` in the `LOGFONT` asks
for the sizes of the file only. The other penalties of GDI's table (family,
pitch, width) are not weighed: a face is found by its name.

## TrueType sizes

A TrueType font is realized at the em its request comes to, and the
TrueType driver of Windows 98 hints by the em; a point size at 144 dots per
inch is the same em as a larger point size at 96 (12 points at 144 is 24
pixels, 18 points at 96). Measured in Windows 98 SE and Windows 95 OSR2
under QEMU with `tools/text_metrics_fixture.c`: Arial, Times New Roman and
Courier New at every em and every cell height from 6 to 50 pixels, their
`TEXTMETRIC`, the rows of ink of "H", "g" and A ring drawn with `TA_TOP` and
of "H" with `TA_BASELINE`, the rows an opaque run fills, the glyph origin
of `GetGlyphOutline` and every pixel of the three letters. Neo98 gave every
line as Windows 98 (Arial of 24 pixels: height 27, ascent 21, descent 6, the
"H" four rows below the reference point, in both). Windows 95 gives the
same but for `tmMaxCharWidth`, which both take from the width of the font's
bounding box: the font files of Windows 95 are older and their boxes
narrower.

Neo98 kept every TrueType font it had realized, in a table of 256, and
refused the next: from the 257th size of a session on, `CreateFont` gave a
raster font instead (Courier New of 44 pixels and more, after Arial and
Times New Roman at every size). A GDI font object holds its realization
now, and when the table is full the oldest one no object holds makes room
(`src/gdi_truetype.cpp`). `tools/test_text_metrics_host.py`: 256 of 270
before, 270 of 270 now.

"Smooth edges of screen fonts" draws TrueType text in grey levels on the
display at 16 bits per pixel and more, at the sizes the font's `gasp` table
gives grey, also with `ANTIALIASED_QUALITY` alone, never into a DIB section
([CONTROL-PANEL.md](CONTROL-PANEL.md), Display, Effects).

## In the source

| File | What it does |
| --- | --- |
| `src/gdi_display_dpi.h` | the four numbers, and points and twips in pixels |
| `src/x86_font_catalog.cpp` | reads the numbers and the system fonts at the start, the stock fonts |
| `src/gdi_font_catalog.cpp` | the mapper's choice of a raster size, the enlarged font |
| `src/x86_user.cpp`, `LoadWindowMetrics` | the sizes and fonts of a window's parts at the start |
| `src/x86_parameters_write.inc` | stores them for `SystemParametersInfo` |
| `src/user.cpp`, `ApplyNonClientMetrics` | makes the caption and menu fonts and holds the sizes to them |
| `src/gdi_truetype.cpp` | realizes a TrueType font through the driver of Windows 98, keeps the realizations a GDI font object holds |

`tools/test_font_size_host.py` sets 120 and 144 the way Display Properties
does and compares what Windows programs are told at each size;
`tools/test_text_metrics_host.py` compares 270 TrueType realizations with
Windows 98 and 95. Both need an installed Windows.

## Limits

Minimized windows have no width setting (`MinWidth`). Windows 98 moved two
windows into the work area after its taskbar grew with the caption (see
above); whether Neo98 moves windows into a work area that `SPI_SETWORKAREA`
makes smaller was not tried.
