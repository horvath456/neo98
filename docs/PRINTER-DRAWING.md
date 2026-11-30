# Printing

A program prints through a DC of the printer. GDI.EXE loads the printer's
16-bit driver (PSCRIPT.DRV, or a minidriver such as TTY.DRV over UNIDRV.DLL)
into the program's process and hands it every drawing call; the driver writes
its output through the job API of GDI.EXE (`src/x86_print_spool.cpp`), into a
file the user names for `FILE:` ([PRINT-TO-FILE.md](PRINT-TO-FILE.md)), into a
file the port names, or to the spooler. The drivers are the originals of the
Windows 98 SE CD; Neo98 is GDI.EXE and GDI32 around them
(`src/x86_print_driver.cpp`, `src/x86_print_document.cpp`,
`src/x86_print_draw.cpp`, `src/x86_print_shapes.cpp`,
`src/x86_print_bitmaps.cpp`). `tools/install_printer.py --model` installs
Apple LaserWriter Plus, Apple LaserWriter II NT or Generic / Text Only the way
the Add Printer wizard leaves them, into WIN.INI and the system folder in
whatever case the drive has them (`tools/test_install_printer.py`).

## Banding

A driver whose GDIINFO has RC_BANDING (UNIDRV and its minidrivers) draws a
page in bands. GDI.EXE (segment 8) does it so:

- CreateDC saves the printer DC once (1216h) and notes whether the printer's
  spool data type is EMF.
- StartPage resets the DC to that saved state for a program of Windows 4.0
  (RestoreDC to level 1, SaveDC) and records the page into an enhanced
  metafile in a temporary file, on the printer DC itself (1336h).
- EndPage plays the page back band by band (4E0h): Control(NEXTBAND) names a
  band and the graphics shifts, the band becomes the visible region, the
  metafile plays into (0, 0, dpHorzRes, dpVertRes), the DC is reset between
  bands, an empty band ends the page; the metafile goes. A program of Windows
  3.10 finds its DC reset after EndPage.

The page records in Neo98's enhanced metafile recorder
(`src/x86_gdi_metafile.cpp`, `EnhancedAttach`), which carries the records a
page of a printer needs; the player plays a page on past a record the driver
cannot draw.

## EMF spooling

A printer whose spool data type is EMF (Generic / Text Only and the other
UNIDRV printers, as the Add Printer wizard leaves them) on a port the spooler
serves (LPT1:, COM1:) does not band in the program. StartDoc (segment 8,
113Ah) takes this path when the data type is EMF, the output is such a port,
fwType has neither DI_ROPS_READ_DESTINATION nor GDI's own bits, the driver
is C1_EMF_COMPLIANT and a program of Windows 3.10 is not one that scales.
On `FILE:`, on a port that is a file name, with lpszDatatype other than
"EMF" (fwType 20000h), and for a printer whose data type is RAW, the
document goes to the driver in the program as before (PSCRIPT's printers
are RAW).

The program's side (`src/x86_print_document.cpp`, GDI.EXE segment 8):

- CreateDC keeps the printer's whole DEVMODE (1216h): for a driver of
  Windows 4.0 or later, or an EMF printer's C1_EMF_COMPLIANT driver, it asks
  the driver's ExtDeviceMode for the size and then for the DEVMODE made
  from the program's (DM_COPY | DM_MODIFY), and keeps it at DC+DAh.
- StartDoc (23B8h) calls OpenJob with the data type "EMF" instead of the
  driver's STARTDOC: an image of Windows 4.0 gets AddJob and writes the
  spooler's `SPOOL\PRINTERS\NNNNN.SPL` itself. Into it goes the journal: the
  signature `1A 1B 1B "Spool"`, the DEVMODE record, and `STD`. A document
  without a name is "Untitled". Any failure answers SP_ERROR.
- StartPage (24F6h) writes the DEVMODE again if SETCOPYCOUNT changed it,
  calls STARTSPOOLPAGE and writes `STP`, then records the page into a
  metafile on the printer DC as the banding path does. The file is KERNEL's
  `GetTempFileName(GetTempDrive(0), "EMF", 0)` (1336h): `~EMFxxxx.TMP` in
  the temporary folder, four hexadecimal digits from the DOS time (the
  16-bit form, not GetTempFileNameA's).
- EndPage (25CAh) closes the page's metafile into that file, writes `FTM`
  with its name and `ENP`, and answers what ENDSPOOLPAGE answers (1): the
  spooler counts the page. The file stays for SPOOL32.
- EndDoc (26D4h) writes `END` and closes the job; the driver never sees the
  document in the program. AbortDoc (2678h) ends a page still recording,
  has `gdiPlaySpoolStream(NULL, NULL, journal, 0, NULL, NULL)` delete the
  page files the journal names, and deletes the job.

The journal: records of a tag of three letters, the version byte 2 and the
record's size, header included (a dword). The DEVMODE record is `05 00 00
02`, the size and the DEVMODE with the driver's extra bytes (DCh bytes for
the text-only printer, "MSUD" in them). `STD`: the offsets 10h of the name
and of the output after it, the document's name and the output if the
program named one. `STP`: the page's number from 0 (a word), the word 2 and
a dword 0. `FTM`: the page file's name. `ENP` and `END`: the header alone.

SPOOL32's side: SPOOLSS's print processor (WinPrint, in SPOOLSS.DLL) opens
the job with StartDocPrinter of level 2 and `dwMode` 3, reads it with
ReadPrinter in pieces of 4 KB and hands each to GDI32's
`gdiPlaySpoolStream(lpPrinter, lpPort, lpData, JobId, lpcbData, hdc)` (six
arguments, `ret 18h`), with the DC the previous call answered, starting
with none. The call (GDI32 73E1h, 7587h; `PrintPlaySpoolStream`) checks
the signature in the first piece, plays records until an `ENP`, `END`, a
record that does not fit or a failure, and gives back in `*lpcbData` the
bytes it took; SPOOLSS hands the rest over again with the next piece.

- DEVMODE: kept for the `STD` of the same call (ResetDC once there is a DC).
- `STD`: CreateDC(NULL, printer, NULL, DEVMODE), GDI.EXE's SetDCInfo(hdc,
  3, JobId) (DC+102h), StartDoc with fwType 30001h. The driver's OPENJOB
  sees fwType 10000h (DC+100h bit 4) and calls StartDocPrinter of level 2
  with `dwMode` 2 and that JobId: the driver's bytes go into the job being
  printed, to the port.
- `STP` and `ENP`: StartPage and EndPage. `FTM`: GetEnhMetaFile of the
  page file and GDI.EXE's band loop (4E0h) with the flag 1: the page bands
  in SPOOL32 exactly as in a program (the same NEXTBAND, the same
  playback), the abort procedure is GDI's own, and EndPage then answers 1
  without NEWFRAME.
- `END`: EndDoc and DeleteDC.
- After a call that played, the page files of the records it took are
  deleted (74C0h): a page's file goes once the page is printed. A failure
  aborts the document, deletes the DC and the page file of the record.
  Without `lpcbData` the data is a journal file; without
  `lpPrinter` the call only deletes the page files the journal names and
  answers TRUE (the cleanup of a cancelled job, which SPOOLSS and AbortDoc
  ask for).

Windows 95 OSR2's GDI32 has the same call and the same records.
`NEO98_TRACE_PRINT` is not needed for the log line `PRINT journal TAG size`
of each record SPOOL32 plays.

ResetDC between the pages of an EMF document makes the new DC write its
DEVMODE record before its first `STP` and number its pages from 0 again;
the job keeps the DC it was opened with, so the abort procedure is not
called any more in that document.

Measured on Windows 98 SE under QEMU (30 November 2026, one boot,
`tools/print_jobs_fixture.c` parts `spool` and `despool`, Generic / Text
Only on LPT1: as the Add Printer wizard leaves it), and so in Neo98
(`tools/test_print_jobs_host.py`, 31 of 31):

- With the printer paused, the document of two pages is a job of the data
  type EMF, two pages and 387 bytes; the journal is byte for byte Windows'
  (the page files' names masked), the DEVMODE record included. EndPage
  answers 1, the abort procedure is called at StartPage (STARTSPOOLPAGE and
  WRITESPOOL), for each record EndPage and EndDoc write, as Windows does
  (2, 5, 7, 10 and 11 calls). The same document with lpszDatatype "RAW"
  bands in the program, EndPage answers 2 and the job is the driver's 4
  bytes. The document with ResetDC between its pages is 607 bytes, with the
  second DEVMODE record.
- Printed, the job of the data type EMF stays in the queue while SPOOL32
  prints it and goes; the two pages in a device font reach LPT1: as 178
  bytes, the same bytes as the same document of the data type RAW, which
  bands in the program (EndPage answers 89 there, the driver's last NEXTBAND
  answer). Neo98 writes the same bytes, on LPT1: and on COM1:, as it did
  when it banded such a document in the program. No `~EMF` file is left in
  the temporary folder.
- Not compared: the spooler's shadow file `NNNNN.SHD` holds the logon and
  the computer name, which the machine of the measurement had and Neo98
  leaves empty (docs/KNOWN-GAPS.md).

## Drawing on a printer

Measured on Windows 98 SE with PSCRIPT.DRV and Generic / Text Only (the
fixture `tools/print_draw_fixture.c`), GDI gives the driver:

| Call | To the driver |
| --- | --- |
| Rectangle, Ellipse | Output styles 6 and 7; a curve's rectangle inclusive (right and bottom one less) |
| RoundRect, Arc, Pie, Chord | Output styles 72, 3, 23, 39 when dpCurves has the curve; the arcs as five points (rectangle, start, end, (0, 0)) |
| Polygon, PolyPolygon | the polygon closed with its first point; without PC_POLYGON or PC_POLYPOLYGON the interior in scan lines of GDI's own edge walk (OS_BEGINNSCAN, OS_SCANLINES, OS_ENDNSCAN), then the outline |
| Polyline, PolylineTo, PolyPolyline, LineTo | OS_POLYLINE |
| PolyBezier, PolyBezierTo | OS_POLYBEZIER (1) when dpCurves has 200h, dpClip CP_RECTANGLE and the pen fits the curve caps; otherwise flattened by GDI's segment 32 |
| FillRgn, PaintRgn, FrameRgn, InvertRgn | the driver's BitBlt without a source, one call per rectangle of the region |
| SetPixel, SetPixelV | Pixel |
| FloodFill, ExtFloodFill | FALSE without RC_FLOODFILL |
| StrokePath, FillPath, StrokeAndFillPath | the flattened path: the interior in scan lines, each figure closed, each figure a polyline; a wide pen's stroke as the widened path in scan lines of the pen's colour (WINDING) |
| StretchDIBits, SetDIBitsToDevice | StretchDIB (28), the clip cut by the destination |
| BitBlt, StretchBlt | a monochrome source as a GDI BITMAP to the driver's BitBlt and StretchBlt; another source as a DIB to StretchDIB |
| a pattern brush | tiles of its bitmap, aligned to the brush origin |
| text | ExtTextOut clipped to a box from one maximum character width before the string to (count + 1) of them after it, as tall as the font, or to the rectangle of ETO_CLIPPED |

A shape that lies inside the clip goes to the driver once with no clip
rectangle (GDI asks segment 1, 1821h); a Bezier always gets the clip.
CreateCompatibleBitmap of a printer gives a bitmap of the driver's format
(monochrome for PSCRIPT and the text-only printer). A driver without
RC_BITBLT (the text-only printer) has no pixels, memory DCs or DIBs: GDI
refuses SetPixel, SetPixelV, CreateCompatibleDC, StretchDIBits,
SetDIBitsToDevice and a PatBlt with a pattern brush before a page records
them. GetDeviceCaps(RASTERCAPS) of PSCRIPT's DC adds RC_GDI20_STATE (2A39h for
2A19h), that of the text-only printer does not (0012h).

USER's TabbedTextOut (Notepad prints with it) draws each piece with
ExtTextOut and a rectangle from where the previous piece ended to where this
one ends, opaque in the OPAQUE background mode (USER.EXE segment 13, 704h).

## Measured

Three runs of Windows 98 SE under QEMU (29 November 2026) printed to `FILE:`
with Apple LaserWriter II NT and Generic / Text Only: Notepad and WordPad a
text file of two lines, WordPad an RTF with a DIB and a metafile picture,
Paint a bitmap, MSPRINT2's printer test page, WordPad a long text through its
Print dialog, and the fixture in US Letter, in A4 landscape with two collated
copies and in TrueType faces the printer has no font for. Neo98 writes the
same bytes, but for the creation date of PostScript, for every job of
Notepad, WordPad and the test page on both printers, for the fixture on
both printers in letter and landscape, and for Paint on both printers
(`tools/test_print_programs_host.py`, 18 of 18;
`tools/test_print_drawing_host.py`, 14 of 14). The fixture's wide StrokePath
is GDI's widened outline filled in scan lines, each figure closed with its
first point ([GDI-COMPARE.md](GDI-COMPARE.md)), and its FrameRgn the region
less what stays of it when it moves by the frame's size to the four
corners. Paint scales its picture through the screen's size in
millimetres: its job is Windows' on the screen of the measurement (640 by
480), where 96 by 64 pixels come out 300 by 201 device units (200 on an
800 by 600 screen). What differs:

- TrueType text a PostScript printer gets as a downloaded Type 3 font: the
  same glyph bitmaps, but Windows 98 gives PSCRIPT glyph indices (its dpCaps1
  has C1_GLYPH_INDEX). The font's name differs too (`MSTT31c18c00` against
  `MSTT31c437`): PSCRIPT names it after the global atom it adds for the
  font's description (face, height, weight and the rest), which another
  session numbers otherwise.

RUNDLL_PrintTestPage takes no printer from its command line: MSPRINT2's own
code passes its worker none, and the worker's "Printer Test Page" dialog
("Please indicate which printer you want to use to print your test page")
lists the printers with the default one chosen; with a single printer the
dialog ends itself at once and takes that one (MSPRINT2.DLL's WM_INITDIALOG),
so the page prints straight away. Neo98 runs that code: the measurement had
two printers, the tests one. The Print dialog of WordPad, set by
messages to pages 2 to 3 and two collated copies, printed page 1 once on
Windows 98, and so it does in Neo98.

## Escapes, ResetDC and a program that bands

Measured on Windows 98 SE with both printers (`tools/print_jobs_fixture.c`,
`tools/test_print_jobs_host.py`: every answer and the bytes of every job are
Windows'):

- `Escape(QUERYESCSUPPORT)` asks the driver only about a number GDI32 lets
  through itself for the program's version, and answers 0 for the others
  (NEWFRAME, STARTDOC, GETTECHNOLOGY); `ExtEscape(QUERYESCSUPPORT)` asks
  about any.
- Every other escape goes to the driver's Control with the program's buffers
  as they are. The escapes of fonts (100h to BFFh) get a block of GDI's as
  lpInData: its size 12h, the program's lpInData, the realized font, the
  DRAWMODE and the TEXTXFORM; without a realized font GDI answers 0. GDI32
  hands `ExtEscape(GETEXTENDEDTEXTMETRICS)` the address of cbOutput as
  lpInData. GETPENWIDTH, SELECTPAPERSOURCE, GETSETPAPERBINS and
  GETSETPRINTORIENT through ExtEscape answer -1 with error 87.
- While the page of a banding printer records, PASSTHROUGH with data goes
  into the page's metafile and answers 1; its bytes do not reach the job.
- `ResetDC` fails inside a page and for a driver without RESETDEVICE;
  otherwise a new DC is made with the new DEVMODE, Control(RESETDEVICE)
  hands it the job, the program's handle takes it over with its defaults
  (MM_TEXT, the default font) and the new page size (landscape: 3229 by 2421
  on the LaserWriter), and the old one goes. Between pages the next page
  comes in the new orientation.
- `DI_APPBANDING`: the program asks for the bands itself with NEXTBAND inside
  a page; the band, shifted by the driver's scaling, becomes the visible
  region, an empty band ends the page, and EndPage answers 1 without
  NEWFRAME. PSCRIPT gives the whole sheet as one band, the text-only printer
  its page, then an empty band with the answer 2.
- GetDeviceCaps sign-extends GDI's WORD; after Enable GDI fixes the
  GDIINFO up: RC_DIBTODEV as the driver answers QUERYDIBSUPPORT, the words
  at 60h and 64h 0B505h when both are empty (the undefined indices 95 to
  101 read them).

Not the same: `GETEXTENDEDTEXTMETRICS` of a TrueType font, which GDI.EXE
answers itself from the font's outline metrics; Neo98 answers 0.

## Not built

- GDI.EXE's `dm` calls (201 to 220), WriteDialog (242), GetFontData (311)
  and EngineExtTextOut (314), which PSCRIPT and UNIDRV import; none of the
  printing above reaches them (docs/KNOWN-GAPS.md).

`NEO98_TRACE_PRINT=1` logs the Output, ExtTextOut and StretchDIB calls of a
printer DC and the mapping of a page's playback.
