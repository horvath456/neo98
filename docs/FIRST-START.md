# The first start after setup

Setup's drive has not seen a user yet: Setup leaves jobs under
`HKLM\Software\Microsoft\Windows\CurrentVersion\RunOnce` and the per-user
stubs of Active Setup, and the first start of EXPLORER.EXE runs them before
the desktop is there (RUNONCE.EXE for each INF section of the user, then
the RunOnce list: the Control Panel's cache, GRPCONV, the index of Windows
Help, PIFMGR's registry entries, ...). `tools/first_logon.py` runs this
once for the tests that need a finished desktop; `neo98.py run` without
`--drive-c` meets it on setup's own drive.

RUNONCE.EXE starts its jobs with `STARTF_USEPOSITION` in `STARTUPINFO`.
`CreateProcess` refused that flag (error 50) until it took the place for the
first default window of the program (`docs/WINDOW-CREATION.md`, "Where a
window goes by default"); until then every one of these jobs failed without
a word.

## Setup's wallpaper

Setup shows its own picture on the desktop while it works (SUBASE.INF sets
`HKU\.Default\Control Panel\Desktop` "Wallpaper" to 1STBOOT.BMP, a blue
tile, and WIN.INI's `[Desktop]` names it too), and leaves
`HKLM\...\CurrentVersion\Setup` "WallPaperRestore" "1" with the wallpaper
from before in "WallPaper" (empty after a new installation). RUNONCE.EXE
puts it back at the end of the first boot's RunOnce pass, after "Windows is
now setting up the following items" (RUNONCE.EXE 401917h to 401A8Eh): it
deletes "HWSetup" and "WallPaperRestore", writes Setup's "WallPaper" and
"TileWallpaper" ("1" when there is none) into the user's Desktop key and
deletes RunOnce\Setup. The installation in QEMU ends before that pass, so
every desktop started from setup's drive was blue. Windows 98 SE under QEMU,
started on the same disk, shows the teal desktop after its first boot, with
an empty "Wallpaper" in the registry and `(None)` in WIN.INI.

`tools/win98_first_boot.py` writes what RUNONCE writes into the registry's
journal (`wallpaper_records`) when setup copies the folder, and
`neo98.py setup` adds it to a folder of an earlier setup unless the journal
sets a wallpaper of the user's (`apply_wallpaper`). The deletion of
RunOnce\Setup is left out: the first start of the shell runs its programs.
USER of Neo98 reads the registry's value first, so WIN.INI stays as it is.
Test: `tools/test_first_boot_wallpaper_host.py`.

Measured as well (`tools/program_walk_fixture.c`): RUNONCE's
`RegSetValueExA` of the empty string with no bytes reads back as one byte,
and `GetProfileStringA` of `[Desktop]` reads WIN.INI, not the registry.

## PIFMGR's job

`RUNDLL.EXE PIFMGR.DLL,InitPIFRegEntries` fills
`HKLM\Software\Microsoft\Windows\CurrentVersion\MS-DOS Emulation\AppCompat`
from APPS.INF. It loads the original 16-bit PIFMGR.DLL, and PIFMGR's
LibEntry needs two things of the port:

- COMMCTRL's `CreateMappedBitmap` (16-bit ordinal 8, `src/win16_shell.cpp`
  with `Application::Win16LoadBitmap`), for the picture of its sheets
  (bitmap 100). COMMCTRL.DLL copies the header and colour table of
  the resource, compares the first 16 entries of the table, the reserved byte
  cleared, with the "from" colours of the caller's COLORMAP (at most 16
  pairs) or, without one, of its own table of six (black, grey, light grey,
  white, blue and magenta to COLOR_BTNTEXT, COLOR_BTNSHADOW, COLOR_BTNFACE,
  COLOR_BTNHIGHLIGHT, COLOR_HIGHLIGHT and COLOR_WINDOW), writes the first
  match's "to" colour over the entry and makes a bitmap of the display from
  it. With `CMB_MASKED` it makes the bitmap twice as wide: the mapped
  picture in its left half, and in its right half the same bits with a
  table of its own, white for the colours of the first 16 that were magenta
  (FF00FFh) before the mapping and black for the others (StretchDIBits into
  each half). Neo98 stopped the program there; it does the same now
  (`tools/test_win16_default_window_host.py`: PIFMGR's bitmap 100 gives
  40 by 24, 72 black, 62 grey, 173 white and 173 navy on the left, 173
  white and 307 black on the right).
- The protected-mode entry of the SHELL VxD, which `int 2Fh` AX=1684h BX=17h
  hands out and PIFMGR calls without a test for 0:0. The port answered 0:0
  for every VxD but CONFIGMG, and the far call went to 0:0. Function 104h
  (DX), ECX a handle (0 at first), ES:EDI a buffer of 100 bytes, walks the
  property hooks of the VxDs; PIFMGR loads the library named at 14h of each
  answer (none has one) and stops when ECX comes back 0, refusing to load on
  a carry. `Application::Win16ShellVxdCall` (`src/ne_loader.cpp`) answers as
  Windows does; any other function stops with its number. PIFMGR's Screen
  page of a program's Properties calls function 107h with AX 0Ch, the VDD,
  and leaves options on only for an answer above 300h: function 107h answers
  the version of the VxD with the ID in AX, the ID in the high word of EAX
  (Windows 98 SE: 40Ah for the VDD, VKD, VCD, SHELL and VPOWERD, 400h for
  VTD, the bare 400h for ID 0, 0 for VMM), carry clear and EDX still 107h.
  It stopped the program until now.

Measured in Windows 98 SE and 95 OSR2 under QEMU, which answer alike, with
`tools/shell_vxd_win16_fixture.asm`: seven answers with the word 5, 3, 2, 4,
0Ah, 1 and 0 at the start of the buffer (the PIF groups keyboard, video,
tasks, memory, environment and program), nothing else in its first 14h bytes
and no name, carry clear, EDX still 104h, ECX the next handle (an address in
the VxD's ring 0) and 0 after the seventh. Bitmap 100 of PIFMGR, 20 by 24:
LoadBitmap gives 72 black, 62 grey, 173 blue and 173 magenta pixels,
CreateMappedBitmap 72 black, 62 grey, 173 white and 173 navy (the window
colour and the highlight of the standard scheme). Without the two, PIFMGR's
job stopped with a fault box at the first start, and the box stayed over the
desktop.

Test: `tools/test_shell_vxd_host.py` (the fixture's lines, and the job on a
copy of setup's drive).

## How long it takes, and the restart it does not ask for

The jobs of the first start are some 30 INF sections of SETUPX through
RUNDLL.EXE, RUNONCE.EXE and GRPCONV.EXE after each, and a dozen programs.
SETUPX's `InstallHinfSection` looks up SHELL.DLL's `RestartDialog` with
`GetProcAddress` before every section, whether a restart will come or not,
and calls it only for the flags 2 and 4 of its command line (3 and 1 restart
without asking); the first start's sections all pass 64 and never restart.
`GetProcAddress` did not know the name, although the ordinal (157, handed to
SHELL32's `RestartDialog`) was served, and logged a missing export for every
section (`Application::Win16SystemOrdinal`).

The real Windows 98 SE under QEMU (no hardware help, on a busy machine)
showed its "Windows is now setting up the following items" list for about
30 seconds before its restart, and the desktop with its icons 32 seconds
after the restart's logo (`GetTickCount` 38 s when the first program
started).

Neo98 needed about 38 seconds of its processor for the same jobs (20 s in
the process, 18 s in the kernel) and showed the taskbar of `neo98-kms`
after 75 seconds. The jobs made 3.05 million calls into the 16-bit KERNEL
and USER, nearly all of SETUPX: `lstrcmpi` 1.20 million, `lstrcpy` 1.16
million, `AnsiUpper` 0.50 million, `lstrcpyn` 86,000. Each was a trip
into the host of about 10 microseconds, a fault and a signal of the host,
while the work of the call took half a microsecond. Those string functions
are 16-bit code of Neo98's own now (docs/WIN16-STRINGS.md), which runs in
the guest without a trip: 79,000 calls of the 16-bit modules are left. The
taskbar comes after 17 to 26 seconds (with the load of the machine), with
10 seconds of the processor (6.8 s in the process, 2.9 s in the kernel), on
Linux x64 with the same drive; about 40 per cent of the time is then
waiting of the programs. The files and the registry the jobs leave are the
same as before, but for times and the numbers of temporary files. What is left
of the processor is spread thin: the far calls of the 32-bit gates (1.4
million), the starts of the programs (each section starts RUNDLL and
RUNONCE and binds their modules), the change of the processor's state at
each entry, and the scheduler's look at every thread of every process
(docs/PERFORMANCE.md).

Two costs of the gates are gone since. Each call read the host's clock for
the turn of its thread, a `clock_gettime` system call while the guest's TSC
is trapped; the turns read the coarse clock of the vDSO now
(`Application::TurnNow`). And the gates of 16-bit code were a fault of
their `hlt` and a signal of the host each, 94,000 in the first logon; they
are a far jump into the host now like those of 32-bit code, after a
first call of each that faults (`LearnGate16` in
`tools/host_direct_cpu.inc`), and 3,000 signals are left. The first logon
of setup's drive takes about 9.8 s of the processor instead of 10.9 s.

The numbers come from counting the calls of each gate in a build of the
host made for that (an object of static storage cannot stay in the host:
a saved state takes every such object of `src/` with it), and from
`NEO98_NATIVE_STATS=1`, with which the Linux x64 host writes the entries
into the guest, the gates and the signals of each process when it ends.

On a busy disk it took far longer: every change of a folder rewrote the
folder's `.neo98-index` beside it, through a new file renamed over the old
one, and ext4 writes the new file out before such a rename (`auto_da_alloc`),
which waited a third of a second each time for the disk; the first start
changes folders some 190 times, and the taskbar had not come after 150
seconds. The volume now takes the old index away first, so the rename
replaces nothing (`tools/host_volume.h`); the taskbar came after 63 seconds
on the same disk. Tests that need a finished desktop start from the kept
first logon (`tools/first_logon.py`), not from setup's drive.

## A Windows folder with updated system files

A folder copied off a PC can carry newer system files than the CD:
GDI32.DLL 4.10.2227 and KERNEL32.DLL 4.10.2225 from the updates, MSVCRT.DLL
6.00.9782 from Internet Explorer or Office. Their code and tables lie a few
bytes to a few pages away from those of the CD. Neo98 called the font driver
in GDI32.DLL at the addresses of the CD's version, so no TrueType text
appeared at all: desktop icons without names, a black Start button, an empty
taskbar. It also refused an MSVCRT.DLL of another date. It now finds the
driver through the table of GDI32's font thunks (`FindEntries` in
`src/truetype_machine.cpp`), and the tables of KERNEL32, GDI32 and MSVCRT
through their exports and the code that reads them (`tools/host_windows_data.h`,
`tools/host_windows_locale.h`). A GDI32.DLL whose font thunks have another
interface is refused with a message.

The import (`tools/win98_import.py`) gives the root of such a folder its
`.neo98-index`, which the host opens the drive by; without it the start
ended with "Could not open drive C:". It also takes a copy whose names are
not in capitals (`Windows/Explorer.exe`), which Linux tells apart from
`WINDOWS/EXPLORER.EXE` (`tools/test_linux_setup.py`).

Both setup assistants run it. The one of the Mac app only took drives with
the marker of setup (`.neo98-setup.json`) before and said "No Windows 98
installation found in" of every folder off a PC. "Use existing
installation..." now takes a folder with EXPLORER.EXE, the two registry
files and VGAFIX.FON in its Windows folder, or the folder above the only one
of that kind, and imports it. The import works on a copy, because the folder
may be all that is left of the PC; on APFS the copy is a clone, which takes
seconds and no space. It goes to the install location of the form, or to a
free `~/Neo98` or `~/Windows 98` when that location is the old drive itself or
has a drive C: already. The same happens when such a folder is chosen as the
machine folder in the settings (`tools/test_setup_assistant_host.py`).

Such a copy may also spell its umlauts as a letter and a combining mark
([HOST-DRIVES.md](HOST-DRIVES.md), "Names on the disk").

What a Mac copies off a FAT disk keeps two DOS attributes as flags of macOS:
read-only as "locked" and hidden as "hidden". Nobody can write, rename or
delete a locked file, so Windows could not have emptied its own Recycle Bin.
The import takes the lock away and leaves the file read-only for Windows, and
the volume reads the hidden flag of an entry it has no record of
(`tools/host_volume.h`, `tools/test_host_volume.cpp`).

### Short names of an old PC

A FAT disk keeps an 8.3 name beside every long one, and Windows writes that
name into many places: the registry of one German PC names
`C:\PROGRA~1` about a thousand times. A copy of the disk on a Mac or a PC has
the long names only. The host then gave the short ones anew, in the order of
the alphabet, but on the PC the number went to the file that was there first.
Beside a `C:\Program Files` the folder `C:\Programme` became PROGRA~2; a game
started from its shortcut in a folder that did not exist and ended with a
memory access violation, and Ulead Photo Explorer did not find its MPEG
driver. Microsoft Games stood before Microsoft Office in the same way.

`tools/win98_short_names.py` finds the old names, and the import writes them
into the sidecars of the new drive. It looks, in this order,

- at the disk itself, when the folder is a mounted FAT disk and the host finds
  files by their short names: Linux does, macOS 27 does not;
- otherwise at what the files of the PC say. A shortcut holds the long and the
  short name of every folder on the way to its target. A path in SYSTEM.DAT,
  USER.DAT, an .INI file, a PIF, a batch file or the log of an installer gives
  a name to a folder when only one can be meant:
  `C:\PROGRA~1\MICROS~1\OFFICE` means the one of two folders that holds an
  OFFICE. A path two folders fit says nothing. Where two witnesses differ, the
  one whose path goes on into the folder counts more than one that ends there.

A name without a witness gets the first free number, as before; no file that
was read names it. A folder that has a sidecar keeps it, and with it a machine
of Neo98. Run on a folder, the tool prints what it finds and writes nothing.

Measured: on the installation of setup, whose sidecars hold the names of the
FAT directories, all 25 names found this way were right; mounted read-only on
Linux, the disk of that installation gave all 177 of its 177. The copy of the
German PC (40,000 files) gave 165 names in under a second, 17 of them others
than the host would have chosen. Two witnesses differed once: 982 paths went on
into Programme as PROGRA~1, three led nowhere as PROGRA~2.

A machine imported by an earlier version keeps the names it got.
Tests: `tools/test_short_name_import.py`, `tools/test_linux_setup.py`.
