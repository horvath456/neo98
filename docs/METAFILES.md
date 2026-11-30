# Bitmaps in a metafile

A Windows metafile (`CreateMetaFile`, the 16-bit format) is how a program
hands a picture on: OLE keeps the presentation of an embedded object as one
(`CF_METAFILEPICT`), and plays it with `PlayMetaFile` into a DC whose mapping
fits it into the place of the object (`MM_ANISOTROPIC`). Neo98 records and
plays metafiles itself (`src/x86_gdi_metafile.cpp`).

## What Windows 98 records and plays

Measured with `tools/metafile_bitmap_fixture.c` in Windows 98 SE under QEMU,
the display at 16 bits per pixel (`tools/test_metafile_bitmap_host.py`):

| Call into the metafile DC | Record | Parameters, in the order of the record |
| --- | --- | --- |
| `BitBlt` from a bitmap | `META_DIBBITBLT` (0940h) | raster operation, source y and x, height, width, destination y and x, then the bitmap as a DIB of 24 bits |
| `StretchBlt` from a bitmap | `META_DIBSTRETCHBLT` (0B41h) | raster operation, source height and width, source y and x, destination height, width, y and x, then the DIB of 24 bits |
| `StretchDIBits` | `META_STRETCHDIB` (0F43h) | raster operation, colour use, source height, width, y and x, destination height, width, y and x, then the DIB as given (after bits of 32, a DWORD more) |
| `SetDIBitsToDevice` | `META_SETDIBTODEV` (0D33h) | colour use, lines, first line, source y and x, height, width, destination y and x, then the DIB as given |

A DIB of `BI_BITFIELDS` is not recorded. All four play back at the size
recorded and stretched by the DC's mapping; `SetDIBitsToDevice` draws
unscaled at the point the mapping gives its origin.

Neo98 recorded `StretchBlt` alone and stopped the program at `BitBlt` ("no
metafile record"), played none of the three other records, refused a DIB of
16 bits, and drew no DIB into a DC whose mapping scales. It records and
plays all four now, and draws `StretchDIBits` through a mapping that
scales at the size the mapping gives (`DrawDib`, `src/gdi_dib_api.inc`;
a mapping that mirrors is still refused, error 50, not measured in
Windows).

## An embedded Paint picture

`tools/ole_picture_fixture.c` embeds a bitmap file with `OleCreateFromFile`
(Paint is the server) and draws it with `OleDraw` before it runs, while it
runs and after it closed (`tools/test_ole_picture_host.py`). Paint's
presentation in Windows 98 SE is a metafile of `MM_ANISOTROPIC` that sets
its window extent and origin, selects and realises a palette, and holds the
picture as one `META_DIBSTRETCHBLT` of 24 bits. Neo98 draws it as Windows at
every step.

In Windows 9x GDI's handles serve every process, metafiles too: the handle
`IDataObject::GetData` answers for the presentation of a running Paint was
made by Paint, and the client reads its 7408 bytes with
`GetMetaFileBitsEx`. Neo98 keeps the metafiles of each process in a table of
the process, and a handle carries the table's number in its low twelve bits
(`MetafileState::owner`); a handle of another process is found in that
process's table, as long as the process lives. Neo98 refused such a handle
(error 6) before.

Paint selects and realises a palette in its presentation only on a display
with a palette (`RASTERCAPS` has `RC_PALETTE`); Windows 98 SE under QEMU was
measured at 256 colours, and the fixture sets 8 bits per pixel for its run.
