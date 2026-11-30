# GDI against Windows 98, item by item

`tools/gdi_compare_fixture.c` draws, records and enumerates the same things in
Windows 98 SE under QEMU and in Neo98, and `tools/test_gdi_compare_host.py`
compares what it writes, item by item, with what Windows wrote (one boot, 29
November 2026, 640 by 480 at 8 bits per pixel). `tools/gdi_compare_windows98.txt`
keeps a digest of every item of Windows' answer; the test names the items that
may still differ (KNOWN) and why. The state: 1100 and more of the 2212 items
are the same; the rest are the cases below.

## Regions

GDI.EXE builds the region of `CreatePolygonRgn`, `CreatePolyPolygonRgn`,
`CreateEllipticRgn`, `CreateRoundRectRgn`, `PathToRegion` and
`SelectClipPath` with the edge walk of its Polygon fill: the ring of vertices
of the shape (GDI's own ellipse and round-rectangle generators, already
ported for Ellipse and RoundRect) is walked scan line by scan line, the
spans go into the region (`EdgeRegion` in `src/gdi_region_api.inc`). Neo98
sampled every scan line at its pixel centre before and took the outline
pixels of an ellipse into the region; its regions were a pixel larger on the
right and at the bottom (the printer's FillRgn showed it,
[PRINTER-DRAWING.md](PRINTER-DRAWING.md)), and half the polygons differed.

What the measurements show besides:

- The region of the ellipse in (0, 0, 300, 300) ends at 299: one pixel
  inside what Ellipse draws, whose drawing was the same already.
- The bounding box of such a region is the box of the vertices, not of the
  spans: a pointed top vertex leaves an empty first scan line inside it
  (the diamond (30, 0), (60, 30), (30, 60), (0, 30) has the box (0, 0, 60,
  60) and its first span on line 1).
- An ellipse or round rectangle under two pixels either way has no region:
  `CreateEllipticRgn(10, 20, 11, 21)` answers NULL, so do empty and
  reversed-empty rectangles. A zero corner extent gives the rectangle.
- A negative corner extent is not made positive: the corners stand outside
  the rectangle (`-6, 6` widens a 20-pixel round rectangle to 32). Where the
  corner is also higher than the rectangle, Windows makes it lower in a way
  not found yet (four cases, KNOWN-GAPS.md).
- A `MoveToEx` inside an open path starts a new figure at the next line
  (`GetPath` lists the move); Neo98 joined the next line to the figure
  before, so `PathToRegion` of two figures got a wrong region.
- `PathToRegion` of an empty path (a `Rectangle` in a path records nothing)
  answers NULL with error 87; `WidenPath` of it succeeds and leaves it empty.

The 448 measured regions are the same but four.

## Wide pens and WidenPath

Ellipse, RoundRect, Pie, Chord and Arc with a thin pen, Ellipse and
Rectangle with a wide solid pen, and FillRgn of the regions are the same to
the pixel. What is not:

- `WidenPath`. Windows widens in 28.4 fixed point with polygons of the pen
  (round ones from flattened Beziers, small widths from tables), in GDI.EXE's
  path segment and two 32-bit segments; the outline starts on the left side
  of the first point, has no closing point and rounds the offsets its own
  way. Neo98's outline (`src/win98_gdi_widen.h`) is near and not the same:
  none of the 360 widened paths has Windows' points. `StrokePath`,
  `StrokeAndFillPath` and `Polyline` with wide geometric pens fill the
  widened path in Windows, so they differ where it does (some 50 of 432
  drawings are the same).
- RoundRect, Pie, Chord and Arc with a wide pen drew nothing in Neo98; they
  draw the outline wide around the brush's interior now, within a pixel of
  Windows. A `PS_INSIDEFRAME` pen of more than one pixel (nothing before)
  shrinks the rectangle by the part of the pen that would stand outside.

## Metafile records

One memory metafile per drawing call, its words compared with Windows':

- `META_CREATEPENINDIRECT` is GDI's twelve-byte pen record, nine words: the
  last is the end cap and join of the pen, 0022h for a pen of CreatePen,
  000Ch for a geometric pen with a bevel join and a square cap.
- An object selected into the recording DC is not deleted: `DeleteObject`
  writes no `META_DELETEOBJECT` for it.
- `META_CREATEFONTINDIRECT` carries the face name, its terminator and one
  word more (Windows leaves what its buffer held there).
- `PolyPolygon` closes every polygon with its first point, `FloodFill` is
  `META_EXTFLOODFILL` with `FLOODFILLBORDER`, `Escape` is `META_ESCAPE` with
  its bytes (`MFCOMMENT`, `NEWFRAME`).
- A pattern brush is `META_DIBCREATEPATTERNBRUSH` with `biSizeImage` 0, a
  DIB pattern brush the same with style 5 and the program's packed DIB.
- `FillRgn`, `InvertRgn`, `PaintRgn`, `SelectClipRgn` and `SelectObject` of a
  region write `META_CREATEREGION` (GDI's region object: next, type 6, its
  count, its size, the scans, the largest scan, the box, the scans), then
  `META_FILLREGION` with region and brush, `META_INVERTREGION`,
  `META_PAINTREGION` or `META_SELECTOBJECT`. `FrameRgn` records nothing.
- `SelectPalette` writes `META_CREATEPALETTE` and `META_SELECTPALETTE`,
  `RealizePalette` `META_REALIZEPALETTE`; `AnimatePalette`,
  `SetPaletteEntries` and `ResizePalette` act on the palette and record
  nothing. `PolyPolyline`, `PolyBezier`, `PolyBezierTo` and `PolylineTo`
  record nothing.
- `BitBlt` is `META_DIBBITBLT` (with a source its bitmap as a DIB, without
  one the raster operation and a reserved word), `StretchDIBits`
  `META_STRETCHDIB`, `SetDIBitsToDevice` `META_SETDIBTODEV`.

Neo98 stopped on most of the region, palette and bitmap calls before. What
still differs is not Neo98's to know: the padding bytes of DIB rows,
bytes after a face name or a packed DIB that Windows copies from beyond its
buffer, and the object counter in a region record.

A font with an orientation other than its escapement is made (Windows 9x
ignores lfOrientation); Neo98 refused it. A stock font's LOGFONT has the
average width, `OUT_STRING_PRECIS`, `CLIP_STROKE_PRECIS`, `PROOF_QUALITY`
and the pitch of a LOGFONT (`SYSTEM_FONT`, measured).

## Font enumeration

`EnumFontsA` and `EnumFontFamiliesA` (`src/x86_font_query.cpp`) as Windows
answers them, all 11 cases of `EnumFontsA` the same:

- the raster faces first, then the TrueType faces in the order they were
  loaded: Marlett first (USER loads it for the caption buttons before the
  registry's list), the TrueType Symbol beside the raster one;
- a TrueType face at an em of 32 units: Arial 36 pixels high, ascent and
  descent each rounded from font units; the character range 1Eh to FFh,
  default 1Fh, break 20h for a text font, from 1Fh for a symbol font (Marlett
  to 79h); `NTM_REGULAR` only for weight 400 (Marlett, 500, has no flag);
  `ntmSizeEM`, `ntmCellHeight` and `ntmAvgWidth` in font units;
- LOGFONT with `OUT_STRING_PRECIS` (raster) or `OUT_STROKE_PRECIS`
  (TrueType), `CLIP_STROKE_PRECIS`, `DRAFT_QUALITY` and the pitch of a
  LOGFONT; a raster face with its first character as the break character;
- the full name and the style empty for `EnumFontsA`; for a raster face in
  `EnumFontFamiliesA` Windows leaves what was in its buffer (the test does
  not compare those bytes).

`EnumFontFamiliesExA` with `DEFAULT_CHARSET` lists a face once per character
set it covers in Windows; Neo98 once (KNOWN-GAPS.md).

A name of WIN.INI's `[FontSubstitutes]` that no installed face has
(`tools/program_walk_fixture.c`, measured in Windows 98 SE): "MS Shell Dlg"
and "Helv" enumerate MS Sans Serif, "Tms Rmn" MS Serif, under the name
asked for, every size in `EnumFontsA` and `EnumFontFamiliesA` (6 and 8
calls) and once in `EnumFontFamiliesExA`; "Helvetica" and "Times" enumerate
Arial and Times New Roman under their own names (4 calls each) and nothing
in `EnumFontFamiliesExA`. A raster face named in `EnumFontFamiliesExA`
comes once (MS Sans Serif: one call), not once per size. Neo98 enumerated
nothing for such a name, and Internet Explorer's HTML dialogs (Organize
Favorites, which asks for "MS Shell Dlg" through SHLWAPI's
`EnumFontFamiliesA`) wrote their text in Times New Roman.
`GetTextFaceA` of a font made as "Helv" or "Tms Rmn" answers that name in
Windows, whose GDI.EXE keeps its own table of such aliases; Neo98 answers
MS Sans Serif and MS Serif (KNOWN-GAPS.md).

## Headers of version 4 and 5

A BITMAPINFO whose header is a `BITMAPV4HEADER` (108 bytes) or a
`BITMAPV5HEADER` (124 bytes) has its colour table after the whole header,
at `biSize`; the three masks of `BI_BITFIELDS` are the header's bytes 40 to
51. `StretchDIBits`, `SetDIBitsToDevice`, `SetDIBits` and
`CreateDIBSection` take the table there, and `GetDIBits` writes it there
(`tools/program_walk_fixture.c`, measured in Windows 98 SE). Neo98 read it
at 40, among the header's colour space fields: Kodak Imaging, which draws
its pictures with a `BITMAPV5HEADER`, showed SETUP.BMP in orange and pink
(`ReadDibFormat` and `WriteDibInfo`, `src/gdi_dib_api.inc`).

## GrayString and DrawState with an output procedure

The 16-bit `GrayString` (USER.185) and `DrawState` with `DST_COMPLEX` or
another type and a procedure (USER.449) call the program's procedure now,
Pascal, with its own lData (`Win16DrawStateToken`, `src/x86_app.cpp`); they
stopped before (`tools/test_win16_draw_state_host.py`). Measured on the 32-bit side, which USER32 hands to the same
USER code:

- `DST_COMPLEX` straight onto the target calls the procedure with the
  viewport origin moved to (x, y), and answers TRUE whatever the procedure
  answers; without a procedure it answers FALSE with error 87.
- With a procedure lData is read as a string only where the length or the
  extent is missing (Windows measures what lies there; Neo98 an empty
  string where nothing can be read).
- Through the gray pattern the procedure gets USER's monochrome bitmap of
  320 by 18 pixels, black on white, opaque, the target's font. Neo98's is a
  colour bitmap of the item's size, its text provider draws on no
  monochrome bitmap; the grayed result differs (KNOWN-GAPS.md).

## SetMagicColors

On a display with a palette (`src/gdi.cpp`, `SetMagicColor`) only the
entries 8, 9 and 246 of the system palette change: a colour whose top byte
is 1 puts the static colour back. A changed entry answers the blue of its
new colour, an unchanged entry and any other index the index itself; a bad
DC answers 0 without an error. Neo98's display starts at 32 bits per
pixel, the fixture switches it to 8; Windows' display under QEMU had 8 bits
and another system palette from the start, so the test does not compare
these lines.
