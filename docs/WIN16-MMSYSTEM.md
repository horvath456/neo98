# The 16-bit MMSYSTEM

`MMSYSTEM.DLL` is the 16-bit half of the multimedia layer. In Windows 98 it
is the device layer itself, and the 32-bit `WINMM.DLL` thunks down to it;
in Neo98 WINMM is native and MMSYSTEM is Neo98's own, so its entries go the
other way: each translates the 16-bit shapes at the edge and calls the
native WINMM entry (`src/win16_shell.cpp`, `src/win16_sound.cpp`,
`src/win16_mmio.cpp`, `src/win16_mmsystem.cpp`). The order of the checks
of an entry is that of the body of the original where it
answers before the device. `tools/mmsystem_win16_fixture.asm` compares the
answers with Windows 98 SE under QEMU (`tools/test_mmsystem_win16_host.py`,
measured 30 November 2026; QEMU has no sound card, so the answers of an
open device come from Neo98's own devices and are checked for what its
32-bit side answers).

Two things hold for the whole module, measured:

- `IsBadWritePtr` of KRNL386 passes a null pointer, so a null buffer gets
  the device's answer (`MMSYSERR_BADDEVICEID` without the device), not
  `MMSYSERR_INVALPARAM`, and an error text into a null buffer answers 0.
- The error texts begin with "MMSYSTEMnnn ", the number of the error, and
  their own text ends after 111 characters: "MMSYSTEM000 The specified
  command was carried out.".

What is 16-bit about the entries:

- A handle is a word. The wave handles count from 1, the MIDI handles from
  40h, the mixers from 60h; MMSYSTEM's handles are local handles of its data
  segment and share one space, so one family never takes another's handle
  for its own (`MMSYSERR_INVALHANDLE`).
- The capability blocks have a word where WINMM has a UINT: the driver's
  version in `AUXCAPS`, `MIDIOUTCAPS`, `MIDIINCAPS` and `MIXERCAPS`, every
  UINT of `JOYCAPS` (366 bytes against 404). A size of zero answers zero,
  a buffer `IsBadWritePtr` refuses `MMSYSERR_INVALPARAM`, and the copy is as
  long as the caller asked.
- `MIDIHDR` has the fields of the 32-bit one with a far `lpData`; the
  program's header keeps its identity until it is unprepared, and
  `MOM_DONE` names it (as `WAVEHDR` does, `src/win16_sound.cpp`).
- `MIXERLINE` has the word version in its target (166 bytes against 168);
  `MIXERLINECONTROLS` and `MIXERCONTROLDETAILS` carry a far pointer to their
  array, whose elements are the same on both sides. A mixer object is
  translated by the type in the high nibble of the flags: a handle of a
  mixer, a wave or a MIDI device of this side becomes the native one.
- `MMTIME` is eight bytes (the type a word), `JOYINFO` four words.

## The timer: 601 to 606

In Windows 98 the timer entries call the protected-mode entry of the timer
VxD (VTD) with the function in AX; Neo98's VTD is the multimedia timer of
`src/x86_mm_timer.cpp`, which the 32-bit `timeSetEvent` uses as well.

- `timeGetSystemTime(lpTime, wSize)`: a size below 6 answers
  `TIMERR_STRUCT` (129) and writes nothing; otherwise `wType` 1
  (`TIME_MS`) and the milliseconds of `timeGetTime`.
- `timeGetDevCaps(lpCaps, wSize)`: a size below 4 answers 129, a buffer
  `IsBadWritePtr` refuses 11, then `wPeriodMin` 1 and `wPeriodMax` FFFFh.
- `timeBeginPeriod` and `timeEndPeriod` are the 32-bit ones.
- `timeSetEvent(wDelay, wResolution, lpFunction, dwUser, wFlags)` checks
  the procedure with `LAR` and `LSL` (a present, readable code segment, the
  offset inside it) and allows no flag but `TIME_PERIODIC`; anything else
  answers 0, the event flags of the 32-bit side included. The timer is the
  VTD's small number, counted with the 32-bit event timers. The callback,
  `timeFunc(wID, 0, dwUser, 0, 0)`, Pascal, runs from the multimedia thread
  of the process as VTD calls it at interrupt time: the procedure loads its
  own data segment.
- `timeKillEvent(wID)`: 0, `TIMERR_NOCANDO` (97) for a number that is not
  a timer (a one-shot is gone once it has fired), `MMSYSERR_NODRIVER` for
  zero.
- The timers run on the multimedia thread of the process. A 16-bit task
  starts that thread from one of its gates; it begins in the flat segments
  and calls the 16-bit callbacks on a 16-bit stack of its own
  (`src/x86_mm_timer.cpp`); before, it inherited the task's segments and
  built the callback's frame in the program's data segment.

## Wave, aux, MIDI, joystick, mixer

- `waveOutGetErrorText` and the MIDI texts: a size of zero answers zero,
  then `IsBadWritePtr`, then the text of MMSYSTEM's string table, cut to the
  buffer.
- `waveOutGetID`: the handle, then `IsBadWritePtr` of two bytes, then the
  word. The pitch, the playback rate, `waveOutBreakLoop` and
  `waveOutSetVolume` (a device number or a handle) go to WINMM.
- The aux entries take device numbers only, FFFFh among them (no mapper);
  Neo98 has no aux device.
- A failed `midiOutOpen`, `midiStreamOpen` or `mixerOpen` leaves the
  handle zero. `midiOutUnprepareHeader` and `midiOutLongMsg` look at the
  header before a handle that is not zero (0 and `MIDIERR_UNPREPARED` for
  an unprepared one). `mixerGetLineControls` and the control details refuse
  a structure below 24 bytes, a `MIXERCONTROL` below 148 or details of no
  size before they look at the mixer.
- The joystick of QEMU's Windows has no driver (`MMSYSERR_NODRIVER`);
  Neo98 has the host's joystick driver.
- MIDI output and its streams are the synthesizer of `src/x86_midi_out.cpp`;
  a callback of the program (a window, a task, a far procedure) gets
  `MOM_OPEN`, `MOM_DONE` with the far address of its header, `MOM_CLOSE`.
  MIDI input has no device in Neo98.
- The joystick entries are those of WINMM with `JOYINFO` and `JOYCAPS`
  narrowed; `JOYINFOEX` is the same on both sides.
- The mixer is Neo98's one mixer (`src/x86_mixer.cpp`).

## mmio: 1215 to 1222, 1225, 1226

The buffer of a file is the native one in flat memory. `mmioGetInfo`
shows it to the program behind a selector of its own, or behind the
caller's far pointer when the caller gave the buffer (`mmioOpen`,
`mmioSetBuffer`), so a program that writes through `pchNext` and hands the
`MMIOINFO` back with `mmioSetInfo` or `mmioAdvance` moves the native
pointers by as much (AVICAP.DLL writes its AVI file this way). `htask` is
zero, `hmmio` the program's word (measured), `adwInfo[0]` of a DOS file the
native file handle (Windows has the DOS one).

- `mmioStringToFOURCC` with `MMIO_TOUPPER` makes a character from 80h up
  zero ("a\xE4b" gives 'A', 0, 'B', ' ').
- `mmioSendMessage` hands only messages from 8000h up to the IO procedure
  and answers zero to every other, `MMIOM_USER` among them.
- `mmioRename` of a file that is not there answers DOS's 2.

An IO procedure of a 16-bit program (`mmioInstallIOProc`, or `pIOProc`
of `mmioOpen`, or the extension in front of a "+" in the name) stands in the
native `MMIOINFO` as the gate `WINMM.__NEO98_Win16MmioIoProc`. The native
mmio calls it like any IO procedure; the gate calls the far procedure on the
stack of the task with a 16-bit `MMIOINFO` of its own and the buffer or the
names of the message behind selectors made for the call, and takes its
`lDiskOffset`, `adwInfo` and `wErrorRet` back. The list of the 16-bit
procedures is the program's own: `MMIO_INSTALLPROC` answers the procedure,
`MMIO_FINDPROC` the procedure or 0, and 0 when a procedure is given with it
(measured); `MMIO_FINDPROC` of a built-in code (DOS, MEM) answers the native
gate, a flat address a 16-bit program cannot call. Windows 98 SE under QEMU
stopped in the `mmioOpen` of the fixture's file of its own IO procedure in
two boots, so the messages the procedure gets are not measured.

## MCI and the drivers

- `mciGetDeviceID` ("all" is FFFFh, measured), `mciExecute` and
  `mciGetCreatorTask` (the task of the program for a device it opened) are
  the native ones.
- `mciSetYieldProc` and `mciGetYieldProc` keep the far procedure and its
  data per device for the program; the native MCI never calls it. Windows
  answers MMSYSTEM's own procedure with the data 3 for a device nobody set
  one for; Neo98 none (docs/KNOWN-GAPS.md).
- `DrvOpen`, `DrvClose`, `DrvSendMessage` and `DrvGetModuleHandle` are far
  jumps to USER's `OpenDriver`, `CloseDriver`, `SendDriverMessage` and
  `GetDriverModuleHandle` (`src/win16_driver.cpp`); `DrvDefDriverProc` and
  `DefDriverProc` answer 0 for the driver handle zero (measured).
- `OutputDebugStr` is `retf 4` in the retail MMSYSTEM; `StackEnter` and
  `StackLeave` are `stc` and `retf`.
