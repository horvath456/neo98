# Printing to FILE:

A printer whose port is `FILE:` writes each job into a file the user names
when the job starts. The printer driver (PSCRIPT.DRV) does not open the
port itself: it calls OpenJob of GDI.EXE with the port, and GDI asks for
the name (`PrintOpenJob`, `src/x86_print_spool.cpp`).

## What GDI.EXE does

Windows 98's OpenJob looks at the port: for `FILE:` it clears a buffer of
the name and calls a routine of its own, which loads COMMDLG.DLL and calls
its `GetSaveFileName` (ordinal 2) with an `OPENFILENAME` of its own: the
title its string 108 gives ("Print To File"), a filter of its strings 109
and 114 ("Printer Files", `*.prn`), the buffer of 260 bytes, the flags
`20880Eh` (`OFN_OVERWRITEPROMPT`, `OFN_HIDEREADONLY`, `OFN_NOCHANGEDIR`,
`OFN_PATHMUSTEXIST`, `OFN_NOREADONLYRETURN` and `OFN_LONGNAMES`, but not
`OFN_EXPLORER`, so the dialog has the older look), the window that prints
as owner, disabled while the dialog is up, no hook and no template. Cancel
frees the job and OpenJob answers `SP_USERABORT`; a name is created with
`_lcreat`, as the name of a port that is a file of its own is. (GDI.EXE of Windows 98 SE, segment 8 at 285Bh
and 29A4h to 2A80h.)

Neo98 stopped the program there ("OpenJob to FILE: needs the print-to-file
dialog of GDI, which is not built yet"): the printer test page of a printer
on `FILE:` and every program printing to it ended with a fault box.
`Win16PrintToFileName` (`src/win16_commdlg.cpp`) now builds the same
`OPENFILENAME` in a 16-bit block, with GDI.EXE's strings from the file in
the tree, and runs the native 16-bit `GetSaveFileName` of COMMDLG with it;
the owner is the active window of the printing thread.

Measured on Windows 98 SE with Apple LaserWriter Plus on `FILE:`: Notepad
and WordPad printing a file of two lines show the same dialog, owned by
their window; Cancel ends the job without a message. The files they wrote
and the files Neo98 writes for the same document differ in the creation
date only. Before each line of Notepad's text Windows clips to the line's
box (`178 294 924 53 rc`), the clip GDI gives every string
([PRINTER-DRAWING.md](PRINTER-DRAWING.md)); Neo98 clipped to the whole page until that
was built.

`tools/test_print_to_file_host.py` installs Apple LaserWriter Plus on
`FILE:` (`tools/install_printer.py --port FILE:`), prints the test page of
MSPRINT2.DLL, answers the dialog with a name and checks the dialog, the
PostScript job of one page in the file, with "Port name: FILE:" on it, and
the box at the end of the test page: 7 of 7 checks; 1 of 5 before.
