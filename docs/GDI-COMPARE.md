# GDI against Windows 98, item by item

`tools/gdi_compare_fixture.c` draws, records and enumerates the same things in
Windows 98 SE under QEMU and in Neo98, and `tools/test_gdi_compare_host.py`
compares what it writes, item by item, with what Windows wrote (one boot, 29
November 2026, 640 by 480 at 8 bits per pixel). `tools/gdi_compare_windows98.txt`
keeps a digest of every item of Windows' answer; the test names the items that
may still differ (KNOWN) and why. The state: 2179 of the 2212 items are the same;
the rest are the cases below.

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

Ellipse, RoundRect, Pie, Chord and Arc with a thin or a wide pen (a
`PS_INSIDEFRAME` one too), lines and polylines with a wide pen, and FillRgn
of the regions are the same to the pixel (the 252 items of wide pens drawn
directly among them). `WidenPath`, `StrokePath` and `StrokeAndFillPath` are too: all
360 widened paths have Windows' points, all 144 regions of them, and the
432 strokes of the comparison are Windows' pixels.

`src/win98_gdi_widen.h` is GDI.EXE's widener (the path segment, with the
32-bit helpers of the next segments), on the path in 28.4 device units:

- The pen is a convex polygon kept as a half: from a point below the x
  axis through (rx, 0) round to (-rx, 0), the other half their negation. A
  pen narrower than 6.5 pixels comes from tables of 4 to 10 points; a wider
  one from two Bezier quarters (control points 0.453 of the radius in from
  the corner) flattened by GDI's Bezier stage in 28.4. A pen under half a
  pixel in one direction is a diamond stretched in the other.
- For each segment a binary search over the pen's edges finds the vertex
  where the edges turn against the segment's tangent; the offset is
  interpolated on that edge by the two cross products and put on the grid
  of half pixels (with a rounding of its own on each axis).
- Each figure is walked once: the right side goes into one outline, the
  left into another; joins add the outer offset, the inner side gets the
  vertex itself; a miter point comes from the intersection of the two
  offset lines, kept when its distance squared is within the miter
  limit squared times the half width squared; a round join walks the pen's
  vertices between the two; inside a curve every join is round. At the end
  the left side is appended to the right one backwards. A closed figure
  gives two figures, the outer and the inner side; an open one a single
  figure that starts with the start cap on the left of its first point. A
  point on a whole pixel moves a sixteenth towards the pen's centre before
  a vertex is added there.
- The arithmetic is GDI's floating point of its own (a 32-bit mantissa with
  a separate exponent, the product rounded, the quotient truncated, the
  root by Newton steps), the curves flattened in 28.4 by the reader with
  the control points' tangents at the ends.
- The outline comes back to logical units as GetPath rounds it. A pen
  without a width (a cosmetic pen) answers FALSE with error 87; GetPath of
  an empty closed path answers 0, not -1.

`StrokePath` with a pen wider than a pixel widens the path and fills the
outline in WINDING mode with a brush of the pen's colour; `StrokeAndFillPath`
fills the interior first, closes every figure, flattens the curves (in 28.4)
and strokes the same way, its thin pen also along the closing edges.

A wide pen drawn directly (Polyline, LineTo, PolylineTo, PolyPolyline,
PolyBezier and the outlines of Arc, Pie and Chord) does not go through the
widened path: GDI.EXE has a wide line of its own
(`src/win98_gdi_wide_line.h`), the same for every cap and join of the pen:

- The pen is a polygon of 16 vertices: up to 5 pixels wide a square (four
  vertices at each corner, the bottom right one at half the width rounded,
  the top left one the width before it), wider a 16-gon of radius w/2 with
  its vertices at 11.25 + 22.5k degrees (a table of radius 10000 scaled by
  w/20000, rounded half away from zero; the opposite vertices on the axes
  lie exactly the width apart).
- Each segment gets one of 16 directions: from the signs of its offsets,
  whether x or y is the larger, and whether the smaller is more than half
  the larger. A segment without length goes down.
- The polyline is swept into one polygon: at each point the outline turns
  from the direction before to the one after. On the side the turn goes to
  (up to half a circle) it takes the pen's vertices between the two
  directions, on the other side the opposite vertices of the two only. The
  start and the end turn half a circle, which makes round (or, for the
  square, square) caps. The second side is appended backwards.
- The polygon is filled in WINDING mode with the pen's colour (a
  `PS_INSIDEFRAME` pen with a brush of its colour, which may dither) and the
  ROP2, so every pixel of one call is written once; two LineTo calls that
  meet are two polygons.

A PolyBezier is flattened and drawn as one polyline (Neo98 drew every
flattened segment as a line of its own, so a dashed pen started its pattern
again on each and a wide pen got caps at every step). An Arc, Pie or Chord
with a wide `PS_INSIDEFRAME` pen shrinks its rectangle by half the pen
(rounded down) on every side first; Neo98 refused those with error 50.

Ellipse and RoundRect with a wide pen are a ring of two contours of GDI's
own shape vertices: the inner one the rectangle shrunk by half the pen (the
larger half at the top left), filled with the brush (where the corner
ellipse vanishes but the straight parts do not, the rectangle is filled),
the outer one that rectangle grown by the whole pen, the two filled as one
polygon in ALTERNATE mode with the pen's nearest colour. A
`PS_INSIDEFRAME` pen shrinks the rectangle by the whole pen for the inner
contour, moves the vertices of both contours by a pixel quarter by quarter
and inserts two points into each (the outer contour stays inside the
rectangle), and fills with a brush of its colour. Neo98 drew the RoundRect
with its wide line around the brush and the `PS_INSIDEFRAME` Ellipse as a
solid one in a shrunk rectangle, a pixel off in places.

Paint, where people meet these, draws with the widths 1 to 5 of its box
exactly as in Windows 98 SE: `tools/test_paint_wide_host.py` drives its
Line, Rectangle, Ellipse and Rounded rectangle tools with the mouse and
compares the picture with Windows' (`tools/paint_wide_windows98.txt`,
measured under QEMU at 640 x 480 and 256 colours); main's Neo98 differed in
133 of its rows, mostly the rounded rectangles and the edges of the
ellipses. Paint's sizing handles around the picture are black in Neo98 and
navy in Windows (KNOWN-GAPS.md).

What is still not the same: a path in a mapping that is not the identity is
widened from the whole device pixels of its points, where Windows keeps
their fractions. GDI's wide line takes a pen width in x and one in y from
the DC; Neo98 takes the one in x for both, the same where the mapping
scales x and y alike.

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

`EnumFontFamiliesExA` lists a TrueType face once per character set it
covers, as Windows does: the sets are the bits of the code page ranges in
the face's OS/2 table, in the order of GDI32's table of character sets (the
one `TranslateCharsetInfo` reads): ANSI, the four East Asian sets, Hebrew,
Arabic, Greek, Turkish, Baltic, Central European, Cyrillic, Thai. Tahoma
comes nine times, Arial eight, Lucida Console five, a symbol font once with
its own set; each record carries the set in `lfCharSet` and `tmCharSet` and
its script name. A face given by name is listed the same way, each of its TrueType files
(regular, bold, italic, bold italic) per character set, a raster face once;
a set other than `DEFAULT_CHARSET` picks its records. A set without a script name of its
own (Thai) has an empty `elfScript`, and the Font dialog leaves it out of its
Script list (Tahoma has eight scripts there; `tools/font_script_fixture.c`).
In the comparison Windows reports the largest width of these records wider
than `EnumFontFamiliesA`'s (Tahoma 75 for 62): that comes from its font
cache after the fixture's italic fonts; in a process of its own the width
is the same (62), as Neo98 answers.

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
another type and a procedure (USER.449) call the program's procedure,
Pascal, with its own lData (`Win16DrawStateToken`, `src/x86_app.cpp`;
`tools/test_win16_draw_state_host.py`). The 32-bit side, which USER32 hands
to the same USER code, is drawn as USER.EXE draws it
(`src/x86_user_draw_state.cpp`), and every case of the comparison is
Windows' but where Windows reads lData 1234h as a string:

- Without a pattern bit the item goes onto the target with the viewport
  origin moved by (x, y), drawn at (0, 0); the answer is TRUE whatever the
  drawing answered. `DST_COMPLEX` without a procedure answers FALSE with
  error 87.
- With a procedure lData is read as a string only where the length or the
  extent is missing (Windows measures what lies there; Neo98 an empty
  string where nothing can be read).
- Through a pattern bit (`DSS_UNION`, `DSS_DISABLED`, `DSS_DEFAULT`,
  `DSS_MONO`) the item is drawn into USER's monochrome DC: a bitmap made 40
  average characters of the system font wide and two pixels higher than the
  font (320 by 18 at 96 dots per inch), made larger for an item that does
  not fit with a column to spare, never smaller; cleared to white whole,
  black text on white, opaque, the target's font (for text and
  `DST_COMPLEX`) and character extra. After a procedure USER puts back the
  colours, the black stock brush and the mode. Windows keeps one such DC
  for the system, Neo98 one per process.
- `DSS_UNION` ORs USER's checkerboard into the image (rows 55h, AAh).
- The image goes onto the target through `PSDPxax` with the target's text
  colour black and background white: the brush (none: the target's
  selected brush) where the image is black. `DSS_DISABLED` draws the
  highlight brush one pixel down and right, then the shadow brush on the
  spot; `DSS_DEFAULT` the brush twice, the second a pixel to the right. On
  a target with a palette the operation works on the palette indices, so a
  red brush on the comparison's DIB fills the whole box.

## SetMagicColors

On a display with a palette (`src/gdi.cpp`, `SetMagicColor`) only the
entries 8, 9 and 246 of the system palette change: a colour whose top byte
is 1 puts the static colour back. A changed entry answers the blue of its
new colour, an unchanged entry and any other index the index itself; a bad
DC answers 0 without an error. Neo98's display starts at 32 bits per
pixel, the fixture switches it to 8; Windows' display under QEMU had 8 bits
and another system palette from the start, so the test does not compare
these lines.
