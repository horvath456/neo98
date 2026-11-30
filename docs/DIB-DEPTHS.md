# Bitmaps into DIBs of fewer colours

`GetDIBits` hands out the pixels of a bitmap in the format the caller's
`BITMAPINFO` asks for. When that is not the bitmap's own depth and the
requested depth has a colour table, GDI makes the table up: MSDN names black
and white for 1 bit, "a mix of colors identical to the standard VGA palette"
for 4 and "a general mix of 256 colors defined by GDI" for 8 bits. Paint
needs it: it saves a picture as a monochrome, 16-colour or 256-colour bitmap
by asking `GetDIBits` first with a null pixel buffer, for the table, then
for the pixels. Neo98 answered error 50 for 8 and 4 bits, and Paint
reported "There is not enough memory or resources to complete operation"
and wrote no file.

## What Windows 98 does

Measured with `tools/dib_depth_fixture.c` in Windows 98 SE under QEMU: a
16x16 DIB section of 24 bits holding 256 colours spread over the cube (its
corners, the twenty colours of the default palette and a spread of others),
the same picture in a bitmap of the display, and DIB sections of 8 and 4
bits with tables of their own, each turned into the depths it is not.

- 8 bits: the table is a cube of eight reds and eight greens (0, 32, 64,
  96, 128, 160, 192, 255) and four blues (0, 64, 128, 255); entry
  `r/32*32 + g/32*4 + b/64`. A pixel is the entry of the cell its colour
  falls into, the top bits of each channel. No colour is rounded to the
  nearest entry: (23, 1, 49) is black, not (32, 0, 64).
- 4 bits: the sixteen VGA colours in the order of the default palette
  (black, the six dark colours, light grey, dark grey, the six bright ones,
  white). A pixel is the nearest of them, by the sum of the squared
  differences, to its colour cut to five bits per channel; of two entries
  as near, the later one.
- 1 bit: black and white; a pixel is white when
  `((blue + red) / 2 + green) / 2 >= 127` (Neo98 had this already).
- `biClrUsed` stays 0 in every one of them, and the second call writes the
  same table again.
- A DIB section of 8 bits into 4: the VGA table; each pixel is the VGA
  colour nearest to its entry's colour at full precision (not cut to five
  bits), the earlier entry on a tie. Into 1 bit: white when red + green +
  blue >= 383 (as Neo98 did already).
- A DIB section of 4 bits into 8: the section's own sixteen entries come
  first and every pixel keeps its index. Windows 98 fills the rest of the
  256 entries with whatever its buffer held (different between the two
  calls); Neo98 writes zeros there.

All 256 pixels of every conversion agreed with these rules. The colours of
a palette display's bitmap go through the system palette first; that case
is not part of this (`TransferDib`, `src/gdi_dib_api.inc`, keeps its paths
for the palettized display).

Neo98 does it in `TransferDib` (`src/gdi_dib_api.inc`) with
`Win98DibRaster::CubeIndex` and `VgaIndex` (`src/win98_dib_raster.h`).
`SelectObject` of a 24-bit bitmap from `CreateBitmap` into a memory DC
fails in Windows 98 as in Neo98; Paint does it before the calls above and
does not look at the answer.

## Blits into a DIB of a colour table

`GetDIBits` is not the only way true colour goes into a DIB of 4 or 8 bits.
`BitBlt`, `StretchBlt` and `SetDIBits` into a DIB section with a colour
table go through DIBENG, which looks every colour up in an inverse table of
five bits per channel (32768 cells). Each cell holds the entry nearest, by
the sum of the squared differences, to the cell's centre (`(c & F8h) + 4`
in each channel), the earlier entry on a tie; the low three bits of a
colour change nothing. That is not `GetDIBits`' rule, which takes the
cell's lower edge and the later entry: 0080FFh goes to cyan by a blit and
to teal by `GetDIBits`.

Measured with `tools/image_list_colors_fixture.c` in Windows 98 SE under
QEMU: every cell, with the low bits 0 and 7, into 4-bit sections with the
VGA table and with sixteen odd colours (two pairs alike), and into 8-bit
sections with Windows' halftone palette and with 256 odd colours, by
`BitBlt` and `SetDIBits`; and 352 colours by `StretchBlt` and `SetPixel` as
well. All 393216 answers but three follow the rule; the three are cells of
the 256 odd colours where Windows holds an entry a little farther away.

COMCTL32 adds a picture to an image list of `ILC_COLOR` or `ILC_COLOR4` (a
4-bit DIB section with the VGA table) by `BitBlt`. Neo98 took the nearest
entry of the exact colour, so 404040h became black instead of dark grey,
400000h black instead of dark red and 80FF00h dark yellow instead of
yellow: 41 of the 352 colours of the fixture came out otherwise
(`BlitDib`, `src/gdi_dib_api.inc`).

On a display of 256 colours with the default palette, a picture of more
than eight bits blitted into a bitmap of the display takes only the
sixteen VGA colours, never the four Windows adds to them (C0DCC0h, A6CAF0h,
FFFBF0h, A0A0A4h), by `GetDIBits`' rule: the cell's lower edge, the later
on a tie. Neo98 took the nearest of all twenty, 39 of the 352 colours
otherwise (`DeviceTranslation::Inverse`, `src/gdi_dib_api.inc`). Another
palette selected into the DC keeps Neo98's search over its entries (not
measured).

## Tests

- `tools/test_dib_depth_host.py`: the fixture's conversions against the
  rules, and Paint saving its picture as a 256-colour and then a 16-colour
  bitmap through its Save As box.
- `tools/test_image_list_colors_host.py`: the blits, `SetPixel`, the image
  lists, `ImageList_Draw` and the drag image of
  `tools/image_list_colors_fixture.c` against the lines of Windows 98 SE, at
  8, 16 and 24 bits of the display, and the checksums of every cell.
