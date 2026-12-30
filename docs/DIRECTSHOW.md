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
the N pages in one block of host memory and maps it into the guest twice,
behind each other, so the two halves are one memory. Each processor maps
host bytes into the guest by itself (`X86::Cpu::MapHost`), and
`src/host_shared_memory.h` gives the block each of them can map twice:

| Processor | How the second half is the first | The block |
| --- | --- | --- |
| native, Linux x86-64 | the guest's pages are mappings of one memory file | a memory file (`linux_shared_memory.h`) |
| Unicorn | two regions on the same host bytes | pages of the allocator (a memory file on Linux x86-64) |
| FEXCore, macOS | its window remaps the host pages (`mach_vm_remap`) | pages of the allocator, aligned to the host's page |
| FEXCore, Linux ARM64 | its window maps the pages again (`mremap`), which become pages of a memory file first | pages of the allocator, aligned to the host's page |
| ARM64 processes | its page tables point at the same host pages | pages of the allocator |

FEXCore shares whole host pages, 16 KiB on Apple Silicon and on a Raspberry Pi 5: there a ring whose
half is not a multiple of four pages cannot be made and code 1 answers -1,
as the VxD does for what it cannot reserve. QUARTZ.DLL asks only for rings of
a multiple of the allocation granularity, 64 KiB (it checks the size with
`GetSystemInfo` first). `tools/test_cpu_ring_alias.py` maps a ring of 64 KiB
and one of a page under every processor the host has and checks that a
write through either half shows in the other.

How large a ring is depends on the stream. The MPEG-1 splitter sizes the
ring it reads the file through from the mux rate of the stream (the rate
in the pack header, in units of 50 bytes per second): a hundred times the
number in bytes, two seconds of the stream, in buffers of 32 KiB. ffmpeg writes an MPEG-1 video of no given maximum rate
with the bit rate of "unknown" (3FFFFh) in its sequence header, and its
muxer then puts a mux rate of 2202035 units, about 110 MB/s, into the
headers: the splitter's allocator makes that 6726 buffers of 32 KiB, a
ring of 53808 pages, 210 MB, and 420 MB of address space for both halves. Windows 98 SE
gives it under QEMU with 128 MB of memory (`tools/quartz_vxd_fixture.c`:
reserved below 80000000h, zeroed, one memory, freed); the pages are only
touched as the file is read.

Neo98's device refused every ring above 64 MB with -1. QUARTZ does not
check the answer: the splitter read into FFFFFFFFh, `CAsyncIo::
SyncReadAligned` found the buffer not aligned to the sector (512 bytes) and
the graph stopped with `VFW_E_BADALIGN` (8004020Eh): Windows Media Player
said "An invalid alignment was specified" and showed no picture, for the
MPEG files of ffmpeg with a picture and no given maximum rate. An MPEG file with sound only has a small
mux rate and played.

The device now has no limit of its own. A ring is bounded by what bounds
any commit: the private arena for its 2N pages, and the commit limit of the
process for its N pages (`VirtualMemory::Space::CommitMapping` with the
attached pages, which count once: the second half is the first half's
memory again, as `_PageAttach` makes it). The 64 MB of video memory the display
driver maps into every process that uses DirectDraw are the card's and do
not count; with them the ring did not fit beside the renderer. The block of host memory is a
memory file or allocator pages that the host fills only where the guest
touches them.

A saved state writes the block of a ring once, as an object of the state,
and the load maps the new block into both halves again: the ring is one
memory afterwards and code 2 frees it. Before, a machine with a ring could
not be saved at all (the block was nobody's object).

Measured in Windows 98 SE under QEMU with `tools/quartz_vxd_fixture.c`:
rings of one and of four pages below 80000000h, zeroed, a byte written into
either half seen in the other, freed (the address then free), the answers
for an unknown code and a short output as in the table. Test:
`tools/test_quartz_vxd_host.py`, which also saves a machine with a ring of
sixteen pages, loads it in a new host and checks the ring there.

## Films through DirectShow and MCI

Measured in Windows 98 SE under QEMU (256 colours) with
`tools/directshow_mpeg_fixture.c`, which builds a filter graph for each of
four films of ffmpeg's `testsrc` (eight colour bars along the top): MPEG-1
with a picture of 352 by 240 and of 320 by 240, MPEG-1 with MPEG audio, and
Cinepak with PCM sound. Each renders, pauses on its first frame, runs to
`EC_COMPLETE` and its renderer draws frames; the colours of the eight bars
of the paused first frame, read through the renderer's window, are the
same in Neo98 at 256 colours (where QUARTZ's decoder dithers to its palette,
and yellow reads as near-white, in Windows as in Neo98), and at 32 bits
they are those of ffmpeg's own decoding of the frame. MCI plays the MPEG
film (the ActiveMovie MCI driver) and the AVI film (AVIVIDEO) to their
ends. The measured machine has no sound card; there a film with sound
renders its picture only (`VFW_S_PARTIAL_RENDER`, 40258h). Test:
`tools/test_directshow_mpeg_host.py` (it writes the films with ffmpeg and is
skipped without it), at 256 colours against the lines of Windows and at 32
bits against ffmpeg's frames.

## What was gone through

Windows Media Player 6.4 with a Cinepak AVI (sound and picture), an MPEG-1
file with sound only and MPEG-1 files of ffmpeg with a picture (352 by 240,
with and without sound, played to their ends), the old Media Player (`MPLAYER.EXE`, MCI) with the same AVI,
Sound Recorder (playing, recording), Volume Control and CD Player (without a
CD drive it says so, as Windows 98 does).
