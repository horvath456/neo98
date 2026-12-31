# Original discs with SafeDisc

Many games of 1998 to 2000 check that their original CD is in the drive.
SafeDisc is the most common of these protections. NEO98 does not remove or
bypass it: it gives the check what it finds on Windows 98, and the check then
decides for itself. An image without the marks of the original disc is still
refused.

Tried with GTA2 (SafeDisc 1) from a BIN/CUE image of an original disc, on the
Mac: the start, the film, the menu and a game. Linux has what the check needs
from Neo98 0.2.45 on; our test program passes there, and no game has been tried
yet. Later versions of SafeDisc and other protections have not been tried.

## The disc

The disc has sectors that cannot be read. A raw image (`MODE1/2352` in the CUE
sheet) keeps the checksum (EDC) of every sector, and the data of such a sector
does not match it. `HostCdImage::Image` compares them and reports a read
error, for files and for the driver request READ LONG (`src/x86_mscdex.cpp`).
The BIN and CUE are enough; the other files of a dumping program are not
used. An ISO image has no checksums, so it cannot carry these marks. A
checksum of zero counts as good, since some programs write images that way.
Only a disc with `00000001.TMP` in its root, the file SafeDisc puts there, is
checked: an image that somebody changed often keeps its old checksums, and its
files have to stay readable.

## The system

- `SIDT` names an interrupt table in memory the program can change. A handler
  it changed is carried out by `src/x86_interrupt_table.inc`, which can lead to
  ring 0 and back. In ring 0 only `MOV` to and from debug registers is known.
  `fex/patches/0020-sidt-guest-table.patch` has FEX give the same address.
- TIB+20h is zero without a debugger. Windows NT has the process id there.
- A program starts with `ESP` at xxFFEE3Ch (Windows 98 has the same offset, E3Ch, in the page).
- `GetThreadContext` and `SetThreadContext` accept the first thread of a
  process the caller created.
- `ThunkConnect32` looks for the 16-bit DLL in the directories of `PATH` too.

Tests: `tools/test_ring0_table_host.py` (a program of our own does the same
things), `tools/test_host_cd_bad_sectors.py`. The second also sends READ LONG
from a 16-bit program.
