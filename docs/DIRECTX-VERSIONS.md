# The DirectX of the installed Windows

The user-mode parts of DirectX (`DDRAW.DLL`, `DSOUND.DLL` and the rest) are
the installation's own files and run as x86 code; the port has only what
lies below them (the display driver with its DCI and DirectDraw entries,
`DDRAW16.DLL`, the DirectSound VxD). Which DirectX a program meets is the one
of the drive:

| Windows | DirectX | `DDRAW.DLL`, `DSOUND.DLL` |
| --- | --- | --- |
| Windows 98 SE as setup installs it | 6.1 | 4.06.03.0518 |
| Windows 98 SE with DirectX 9.0c | 9.0c | 4.09.00.0904 |
| Windows 95 OSR2 | 3 | 4.03.00.1096 |

The tests that start the original DLLs run against any of these drives. What
they have to know of the oldest one (`DDRAW.DLL` and `DSOUND.DLL`
4.03.00.1096) is read out of its code and was measured twice: in Windows 95
OSR2 under QEMU, which has a Cirrus display with its DirectDraw driver and no
sound card, and with the same DLLs on this port.

- **`DDCAPS`.** `IDirectDraw::GetCaps` of DirectX 3 takes only the size of
  its own structure, 316 bytes, or that of DirectX 1, 172 (DDRAW 0x3c09 and
  0x3c3f), and answers `DDERR_INVALIDPARAMS` (80070057h) for the 380 bytes a
  later SDK declares. Measured: 380 bytes 80070057h, 316 bytes `DD_OK`.
  `tools/ddraw_video_memory_fixture.c` asks again with `DDCAPS_DX3`.
- **`DSBUFFERDESC`.** `IDirectSound::CreateSoundBuffer` of DirectX 3 takes
  only its 20-byte descriptor (DSOUND 0x4a2c) and answers
  `DSERR_INVALIDPARAM` (80070057h) for the 36 bytes of a later SDK; its
  flags may be `DSBCAPS_PRIMARYBUFFER`, `STATIC`, `LOCHARDWARE`, `LOCSOFTWARE`, the three
  controls, `STICKYFOCUS` and `GETCURRENTPOSITION2` (the mask at 0x4a4c).
  `tools/dsound_voice_capacity_fixture.c` falls back to `DSBUFFERDESC1`.
- **DirectSoundCapture** came with DirectX 5. `DSOUND.DLL` 4.03 exports
  `DirectSoundCreate`, the two enumerations and the COM entries, nothing
  else; `tools/test_dsound_capture_guest.py` skips on such a drive.
- **The DirectSound driver.** `DSOUND.DLL` 4.03 opens `\\.\DSOUND.VXD` and
  speaks to a driver through the codes 1 to 1Bh, without the mixer in the VxD
  (22h to 36h) and without the version handshake (3Fh) of 4.06 and later. The
  port's DirectSound driver serves the later interface only, so DirectX 3
  plays through its own emulation on the wave device, as on a card without a
  DirectSound driver: `GetCaps` answers `DSCAPS_EMULDRIVER` with the four
  primary formats (2Fh) and no hardware voices, a buffer asked for in
  hardware is `DSERR_INVALIDCALL`, buffers in software work.
  `tools/test_dsound_voice_capacity_host.py` checks exactly that there.

## A card without bump mapping

The 3D card of this port offers environment bump mapping, which few cards of
1998 and 1999 did, and a program can fail on the ability alone. The demo of
Descent 3 (Demo 2) with Direct3D is one: with such a card it draws with a bump
map it never loaded, and ends with an access violation. The value
`BumpMapping` in `HKEY_LOCAL_MACHINE\Software\NEO98`, a string `0` (or a
DWORD 0), takes the two bump operations and the formats of bump maps from
what the card says it can do:

    REGEDIT4

    [HKEY_LOCAL_MACHINE\Software\NEO98]
    "BumpMapping"="0"

It counts for every program of the drive C: and from the next start of Neo98
on, because the display driver tells its abilities once for the whole
session. Without the value, or with any other, bump mapping is there. Test:
`tools/test_bump_mapping_setting_host.py`.

## The pitch of a display mode

`IDirectDraw::GetDisplayMode` answers the `lPitch` of the mode table, and
without a DirectDraw driver of the display that table is DirectDraw's own:
it builds it from `EnumDisplaySettingsA` and writes the width in pixels into
the pitch field (DDRAW 4.09 at 0x489bd; DirectX 3 answers the same). So on
this port's display, which has no DirectDraw driver without a GPU backend,
the pitch of 800 x 600 x 32 is 800; a locked primary surface has the real
one, 3200. A display driver with a DirectDraw HAL hands in its own table:
Windows 95 OSR2 with the Cirrus driver under QEMU answers 1280 for
640 x 480 x 16 and 1920 for 24 bits, the locked primary the same.

## The DirectX Files page of DxDiag

DxDiag lists the version and the language of every DirectX file, read with
`GetFileVersionInfo` and `VerQueryValue("\VarFileInfo\Translation")`. The
files of DirectX 9.0c (`DDRAW.DLL`, `D3D8.DLL`, `D3D9.DLL`, `DPMODEMX.DLL`
and others) carry seventeen version resources, one per language, and list
Chinese (Taiwan) first. `VERSION.DLL` hands a PE file to its 32-bit half,
which finds the resource with `FindResource`: LANG_NEUTRAL, then English,
then the first language of the directory, so Windows 98 shows "English".
Neo98 answers that lookup without entering the guest
(`src/win98_version_info.h`, `PeResource`) and took the first language,
"Chinese"; it takes FindResource's order now, as `src/x86_resources.cpp`
does. The Version page of a file's properties shows the same language.
Measured in Windows 98 SE under QEMU with three libraries of version
resources in the languages 404h, 407h and 409h (English taken), 0, 407h and
409h (the neutral one) and 407h and 40Ch (the first), through
`GetFileVersionInfo` and through `FindResource` alike. Test:
`tools/test_version_language_native.py`.

A DirectX 9.0c whose files were copied into `WINDOWS\SYSTEM` without its
setup, as `tools/dx9_tree.py` does for the driver tests, has none of the
COM registrations of DirectPlay 8, DirectMusic's script and wave objects and
DirectInput 8. DxDiag then starts with "Problem getting network info,
result code = 0x80040154 (Class not registered)" and its Music, Input and
Network pages report registry errors; the setup (or `regsvr32` of the DLLs
that export `DllRegisterServer`) registers them, and DxDiag finds no
problem after that.

## DirectDraw's blits through the DIB engine

DirectDraw's own (HEL) code hands some blits to DDRAW16, which passes them
to the DIB engine's BitBlt or StretchBlt (DDRAW16's entry 41,
`src/win98_ddraw16_blit.h`): among them the stretch of a palettized picture
into a texture with which Plus! 98's Organic Art screen saver loads its
scenes. The 16-bit routine is a Pascal function, so the last of its sixteen
argument words lies lowest; each of its two blocks, the source first, holds
from its lowest word the height, the width, the y, the x, the depth, the
stride and the address. Neo98 read the width before the height and the x
before the y, so a 640 x 480 picture became one of 480 x 640: the blit read
past the end of the surface and failed, and Organic Art ended with "This
program has performed an illegal operation" (its exception C0000002h)
before it drew anything. Read out of DDRAW16.DLL (the routine hands the
words to DIBENG's BitBlt as xExt, yExt, SrcX and SrcY) and DDRAW.DLL 4.09
(its wrapper pushes them). Test: `tools/test_organic_art_host.py`, which
runs the installed screen saver and skips without Plus! 98.
