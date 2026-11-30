# DirectShow: Windows Media Player and ActiveMovie

DirectShow (`QUARTZ.DLL` and its filters) is the installation's own code,
DirectX 6.1's in Windows 98 SE and DirectX 9.0c's where that is installed.
Windows Media Player 6 (`MPLAYER2.EXE`), ActiveMovie and every program that
builds a filter graph run through it. Two things below it are Neo98's.

## The samples of the video renderer

The video renderer draws each frame into a DIB section that lies in a
mapping of the paging file: `CreateFileMapping(INVALID_HANDLE_VALUE, ...)`
and `CreateDIBSection(..., hSection, dwOffset)`. GDI32 maps a view of the
section for writing at the offset rounded down to 64 KB, and the bits are
that view's bytes (`Win98DibPublic::CreateSection`). Neo98 answered no bitmap
for any section (error 50), the renderer turned the error code 0 it then
found into `HRESULT_FROM_WIN32(0)`, 80070000h, and Windows Media Player
stopped every video with "An unknown error has occurred".

GDI now maps the view (`Gdi::DibIO::MapSection`) and the bitmap's bits are
the bytes of that view in its block of the session arena
([FILE-MAPPINGS.md](FILE-MAPPINGS.md)), the same in every process; what the
section held stays (no clearing), what a program writes through its own view
of the mapping shows in the bitmap and the other way round, and
`DeleteObject` gives GDI's view back. A view larger than a block of the
arena (64 MB) has no such bytes, and GDI answers no bitmap for it.

Measured in Windows 98 SE under QEMU with
`tools/dib_section_mapping_fixture.c`: sections at the offsets 0, 8, 4096
and 10010h, the bits at the program's own view of the offset, both ways
visible, an offset that is not a multiple of four refused with no error
code, a section too small for the bits accepted, a handle that is no
mapping refused with error 6. `GetObject` answers 0 for `dshSection` and
`dsOffset` there; Neo98 does the same. Test:
`tools/test_dib_section_mapping_host.py`.

## QUARTZ.VXD and the ring buffers

`QUARTZ.DLL` reads the stream of an MPEG file through ring buffers: an
address range whose end continues at its start, so a block that wraps can be
read in one piece. On Windows 95 and 98 it opens `\\.\QUARTZ.VXD` for them;
only when the device does not open does it take the way of Windows NT, two
views of one paging-file mapping side by side (`MapViewOfFileEx` at an
address of its own choosing). Windows 98 refuses that, because its views
lie in the shared arena and one object has one address there
([FILE-MAPPINGS.md](FILE-MAPPINGS.md)); QUARTZ tries twenty times and gives
up with `ERROR_INVALID_ADDRESS`. In Neo98, which had no such device, an
MPEG file played no picture ("Unable to download an appropriate
decompressor") and its graph did not run (80070487h).

The device of the VxD, read out of DirectX 9.0c's `QUARTZ.VXD` (the same
file as Windows 98 SE's):

| Control code | Input | Output | What the VxD does |
| --- | --- | --- | --- |
| 1 | a page count N | the address | `_PageReserve(PR_PRIVATE, 2N)`, `_PageCommit` of the first N pages (zeroed, user, writable), `_PageAttach` of them to the second N; -1 when nothing could be reserved; nothing written for an output of less than 4 bytes |
| 2 | the address | — | `_PageFree`; needs an input of 4 bytes |
| 0 | — | 100h | KERNEL32 refuses control code 0 itself (error 87) |
| any other | | | error 1 |

Neo98's device (`Application::QuartzVxdControl`, `src/x86_memory.cpp`) keeps
the N pages in one block of shared memory and maps it into the guest twice,
behind each other, so the two halves are one memory. It exists where the
host can do that: on the processor of Linux, where the block is a memory
file. Elsewhere `\\.\QUARTZ.VXD` does not open, and MPEG files do not play
([KNOWN-GAPS.md](KNOWN-GAPS.md)). A saved state keeps the bytes of a ring;
after loading it, its halves are two memories.

Measured in Windows 98 SE under QEMU with `tools/quartz_vxd_fixture.c`:
rings of one and of four pages below 80000000h, zeroed, a byte written into
either half seen in the other, freed (the address then free), the answers
for an unknown code and a short output as in the table. Test:
`tools/test_quartz_vxd_host.py`.

## What was gone through

Windows Media Player 6.4 with a Cinepak AVI (sound and picture) and an
MPEG-1 file, the old Media Player (`MPLAYER.EXE`, MCI) with the same AVI,
Sound Recorder (playing, recording), Volume Control and CD Player (without a
CD drive it says so, as Windows 98 does).
