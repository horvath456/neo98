# Drives that are folders of the host

Drive C: and every other hard disk of Neo98 is a folder of the host. Windows
programs see it as a FAT32 drive; programs of the host may read and write
the same folder while Windows runs. This page says how the two stay in
agreement. The code is `tools/host_volume.h` (the folders) and
`src/files.cpp` (the drive as Windows programs see it). A CD-ROM is separate:
an ISO image, a CUE sheet, or a folder mounted read-only
(`tools/host_cd_image.h`). The host can insert or eject that disc while
Windows is running.

## What a folder holds

A host folder cannot hold everything a FAT32 directory holds, so every
folder of a drive carries a small file `.neo98-index` beside its entries:
one line per entry with the DOS attribute byte, the creation time FAT
keeps and the 8.3 alias. Access and write times and the size come from the
host file itself. A file put into the folder by hand has no line yet; it
gets one the next time Windows looks into the folder.

## Names on the disk

Windows names a file in the bytes of the ANSI code page (1252), the host in
UTF-8. Neo98 writes each byte above 127 as the code point of the same number.
A file that came from elsewhere may be spelled in two other ways:

- macOS keeps an umlaut as the letter and a combining mark in many of the
  names it copies or unpacks: `u` and U+0308 for FCh.
- The quotes, dashes and the euro sign of the code page lie elsewhere in
  Unicode: 93h is U+201C.

Both become the byte Windows knows. Neo98 took the mark for a character of its
own before: in a German Windows copied off an old PC on a Mac the folder of
the Start menu, whose name ends in FCh, was not found under its name. The menu
Programs was empty and the programs of the Startup folder did not start.
A character with no byte in the code page becomes `_`.

The file keeps its name on the disk. Each folder remembers which of its
entries are spelled otherwise there (`Drive::Folder::spelled`), and every way
from a Windows path to a host file goes through it (`Drive::HostFile`). When a
folder of Linux holds both spellings of one name, Windows sees the one Neo98
writes itself. An index an older version wrote with the wrong name is put
right at the next look.

## Drive C: over another folder

Drive C: is normally the Windows folder itself. It can also be a folder of
its own above the Windows folder (`--drive-c` beside `--system-tree`, and
the hard disk of a game machine): the Windows folder below is then never
written, and everything Windows changes lands in the folder above, the
layer. A file of the folder below that Windows deletes stays there; the
layer's `.neo98-index` keeps a line for it marked as removed (a tombstone),
so it stays deleted after a restart as well.

## Changes made by the host

Neo98 does not watch the folders. It remembers what it read of a folder
together with the folder's inode and the time its entries last changed,
and compares the two whenever Windows asks for a name that is not there and
whenever a program starts to list a directory. A file the host added,
removed or renamed in the meantime changes that time, and the folder is
read again. A name Windows finds is checked against the host file as well,
so a file the host deleted is gone for Windows at once.

This holds for the folder below a layer and for the layer's own folder:

| The host... | Windows sees, at its next look |
| --- | --- |
| puts a new file into the drive's folder | the file |
| writes a file under a name Windows deleted before | the new file, also when the deleted file was one of the folder below a layer: the file in the layer's folder ends the tombstone |
| deletes a file | that the file is gone |
| changes a file | the new size, times and contents |

The folder's time changes as well when Windows itself writes there (a file
it makes, the folder's `.neo98-index`); Neo98 then takes the new time as
the one of what it knows only when the folder holds just the entries it
knows, by name. The DOS machine of an MS-DOS window writes drive C: through
the same host folder, beside the provider: a DOS program that made
`NAME.TMP` and renamed it `NAME.OUT` while Windows was writing the index of
that folder left a time that Neo98 took for its own, and `NAME.OUT` was
never found by Windows (about one MS-DOS window in two runs of
`tools/test_dos_memory_host.py`). Now no time is taken then, and the next
look reads the folder again (`tools/test_host_volume_outside.py`).

The time alone says nothing while it is fresh. Linux stamps a folder with the
clock of its timer tick, so two changes within 1 to 10 ms may leave the same
time, and a file made right after Neo98 had read the folder stayed unseen
until the folder changed again (Linux 6.12, on overlayfs and tmpfs). A folder
that changed less than 20 ms before it was read, or 2 s where the time is a
whole second (HFS+, ext3, FAT), therefore counts as not settled: the next look
compares its names and its `.neo98-index` with what was read, and reads it
again when they differ. From the first look after that time on, the `stat` is
enough again. The folder of a layer and the one below it are treated alike.

A look costs one `stat` of the folder per name that is not found, the same
as before the layer's own folder was compared too:
`tools/test_host_recreated_file.py` measures 2000 calls of
`GetFileAttributes` on a missing file at about 100 ms on a Linux PC.

## File handles in 16 bits

A file handle of Windows 98 is a small number, so a program that keeps it in
16 bits loses nothing. Acrobat Reader 5 does: it opens a file with
`CreateFile` and calls `_llseek` with the low word of the handle, and its
WebPDF plug-in "could not be initialized" while Neo98 knew only the whole
number (40000201h). The low word of a handle, sign-extended or not, now names
the same file (`Session::Handle`, `src/files.cpp`). Below 100h stand the DOS
handles of `_lopen` and `_lcreat` (5 to 255).

## Tests

`tools/test_host_recreated_file.py` writes files on the host while a
program of its own looks for them: a name asked for in vain, a file Windows
wrote and deleted, a file of the start Windows deleted (in C:\ and in
C:\WINDOWS) and a deleted file in a folder Windows made, each found by
`GetFileAttributes`, `FindFirstFile` by name and by a pattern, and read
through `CreateFile`; once with drive C: as the Windows folder and once
with a layer above it.
`tools/test_legacy_files_host.py` seeks, reads and closes with such handles.
`tools/test_host_volume_names.py` opens, lists, writes, renames and deletes
files whose names are spelled with combining marks or with the quotes and
dashes of the code page.
`tools/test_host_volume_outside.py` makes and renames files in a folder
beside the provider and then has Windows write a file there: the files made
beside it are found afterwards.
It also gives the folder the same time after two changes, as Linux may, with
and without a layer, and checks that a settled folder is not read again.

## The drives of an MS-DOS session

An MS-DOS session has the drives Windows has: drive C:, the folders of the
host, and the CD-ROMs, a folder or an image, which it finds through MSCDEX.
The music of a CUE sheet or an NRG image plays there too: the host reads the
tracks for the DOS machine with the reader the Windows side has
(`HostDosVm::Drive::tracks`, `tools/host_cd_image.h`). A folder mounted
read-only is read-only there as well. A session sees the drives there are
when it starts; a CD put in later is there for the next one.

Tests: `tools/test_dos_cdrom_host.py` (a batch file reads and writes every
kind of drive), `tools/test_dos_drive_refresh.py`, `tools/test_dos_cd_music.py`
(a program on a CUE sheet's disc plays a track, and the sound of the session
is that track).
