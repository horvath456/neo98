// SPDX-License-Identifier: GPL-2.0-or-later
// The rest of the 16-bit MMSYSTEM: the timer, the auxiliary devices, the
// entries of the wave output beside src/win16_sound.cpp, MIDI output and
// input, the joystick, the mixer, the MCI entries beside src/win16_shell.cpp
// and the driver calls.
//
// In Windows 98 MMSYSTEM.DLL is the device layer itself and WINMM.DLL thunks
// down to it; here WINMM is native (src/x86_mm_devices.cpp,
// src/x86_midi_out.cpp, src/x86_mixer.cpp, src/x86_mm_timer.cpp) and these
// entries go the other way. What is 16-bit about them is translated at the
// edge, as for the wave devices:
//
// - A handle is a word on this side. The words of MIDI handles count from
//   40h, those of mixers from 60h, so that neither is taken for a wave
//   handle (1 to 8, src/win16_sound.cpp); MMSYSTEM's handles are local
//   handles of its data segment and share one space.
// - The capability blocks have a word where WINMM has a UINT (the driver's
//   version, and every UINT of JOYCAPS); the rest is the same bytes.
// - MIDIHDR has the same fields on both sides, lpData being a far pointer
//   here; the program's header keeps its identity until it is unprepared,
//   and MOM_DONE names it.
// - MIXERLINE has the word version in its target; MIXERLINECONTROLS and
//   MIXERCONTROLDETAILS carry a far pointer to their array.
//
// The order of the checks is that of the entries of the
// original MMSYSTEM.DLL where it answers before the device: a size of zero
// answers zero, IsBadWritePtr of the buffer MMSYSERR_INVALPARAM, a handle
// that is none MMSYSERR_INVALHANDLE.
#include "win16_machine.h"
#include "user.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
namespace X86
{
namespace
{
constexpr unsigned BadDeviceId = 2, Allocated = 4, InvalidHandle = 5, NoMemory = 7, InvalidParameter = 11;
constexpr unsigned TimerStruct = 129; // TIMERR_STRUCT
constexpr unsigned CallbackMask = 0x70000, CallbackWindow = 0x10000, CallbackTask = 0x20000,
                   CallbackFunction = 0x30000;
constexpr unsigned MidiWordBase = 0x40, MixerWordBase = 0x60;
// MM_MOM_OPEN, MM_MIM_OPEN; the CLOSE and DONE messages follow each.
constexpr unsigned MomOpen = 0x3c7, MimOpen = 0x3c1;
// A device number of the 16-bit side: the mappers are the word FFFFh.
unsigned Device(unsigned word)
{
    word &= 0xffff;
    return word == 0xffff ? 0xffffffffu : word;
}
// The copies from a native capability block to the 16-bit one: native
// offset, 16-bit offset, bytes.
constexpr unsigned short AuxCaps[][3] = {{0, 0, 6}, {8, 6, 32}, {40, 38, 2}, {44, 40, 4}};
constexpr unsigned short MidiOutCaps[][3] = {{0, 0, 6}, {8, 6, 32}, {40, 38, 8}, {48, 46, 4}};
constexpr unsigned short MidiInCaps[][3] = {{0, 0, 6}, {8, 6, 32}, {40, 38, 4}};
constexpr unsigned short MixerCaps[][3] = {{0, 0, 6}, {8, 6, 32}, {40, 38, 8}};
// JOYCAPS: the name, then nineteen UINTs as words, the two key names.
constexpr unsigned short JoyCaps[][3] = {
    {0, 0, 36},    {36, 36, 2},   {40, 38, 2},   {44, 40, 2},   {48, 42, 2},   {52, 44, 2},   {56, 46, 2},
    {60, 48, 2},   {64, 50, 2},   {68, 52, 2},   {72, 54, 2},   {76, 56, 2},   {80, 58, 2},   {84, 60, 2},
    {88, 62, 2},   {92, 64, 2},   {96, 66, 2},   {100, 68, 2},  {104, 70, 2},  {108, 72, 2},  {112, 74, 32},
    {144, 106, 260}};
} // namespace

// A capability query: zero for a size of zero, MMSYSERR_INVALPARAM for a
// buffer IsBadWritePtr refuses, then the native entry into a block of its
// own and as much of the 16-bit form as the caller asked for.
unsigned Application::Win16Caps(const char *native, unsigned device, unsigned target, unsigned bytes,
                                unsigned native_bytes, const unsigned short (*map)[3], unsigned count)
{
    if (!bytes)
        return 0;
    // IsBadWritePtr of KRNL386 passes a null pointer (measured: a device
    // that is not there answers MMSYSERR_BADDEVICEID for a null buffer).
    if (target && !virtual_memory.Access(target, bytes, true))
        return InvalidParameter;
    const unsigned scratch = Win16Scratch();
    if (!scratch)
        return NoMemory;
    unsigned char wide[404] = {}, narrow[404] = {};
    Store(scratch, wide, native_bytes);
    const unsigned a[] = {device, scratch, native_bytes};
    const unsigned result = Api(native, a);
    if (result)
        return result;
    Read(scratch, wide, native_bytes);
    unsigned size = 0;
    for (unsigned i = 0; i < count; ++i)
    {
        memcpy(narrow + map[i][1], wide + map[i][0], map[i][2]);
        if (map[i][1] + map[i][2] > size)
            size = map[i][1] + map[i][2];
    }
    if (target)
        Store(target, narrow, bytes < size ? bytes : size);
    return 0;
}

// The error texts of MMSYSTEM: a size of zero answers zero, a null buffer
// too (IsBadWritePtr of a null pointer is FALSE in KRNL386, and nothing is
// written), then the text of the native entry behind "MMSYSTEMnnn ", the
// number the 16-bit MMSYSTEM puts in front of each, cut to the buffer
// (measured: "MMSYSTEM000 The specified command was carried out.").
unsigned Application::Win16ErrorText(const char *native, unsigned error, unsigned target, unsigned bytes)
{
    if (!bytes || !target)
        return 0;
    if (!virtual_memory.Access(target, bytes, true))
        return InvalidParameter;
    const unsigned scratch = Win16Scratch();
    if (!scratch)
        return NoMemory;
    const unsigned a[] = {error, scratch, 512};
    const unsigned result = Api(native, a);
    if (result)
        return result;
    // The text itself is at most 111 characters (measured: the texts of
    // WAVERR_BADFORMAT and MIDIERR_NOMAP end there in a buffer of 128).
    char text[600], body[112];
    snprintf(body, sizeof body, "%s", ReadString(scratch));
    snprintf(text, sizeof text, "MMSYSTEM%03u %s", error & 0xffff, body);
    const unsigned length = (unsigned)strlen(text) < bytes - 1 ? (unsigned)strlen(text) : bytes - 1;
    text[length] = 0;
    Store(target, text, length + 1);
    return 0;
}

bool Application::Win16MultimediaMoreCall(unsigned ordinal, const Win16Frame &frame, unsigned &result,
                                          unsigned &words)
{
    auto &machine = *win16.state;
    result = 0;
    if ((ordinal >= 102 && ordinal <= 111))
        return Win16JoystickCall(ordinal, frame, result, words);
    if ((ordinal >= 202 && ordinal <= 216) || (ordinal >= 250 && ordinal <= 257) || (ordinal >= 302 && ordinal <= 313))
        return Win16MidiCall(ordinal, frame, result, words);
    if (ordinal >= 800 && ordinal <= 809)
        return Win16MixerCall(ordinal, frame, result, words);
    const auto wave_native = [&](unsigned word) -> unsigned {
        for (const auto &stream : machine.wave_streams)
            if (word && stream.word == word)
                return stream.native;
        return 0;
    };
    switch (ordinal)
    {
    case 30: // OutputDebugStr(lpsz): `retf 4` and nothing else in the retail
             // MMSYSTEM, so AX and DX stay as they were.
        words = 2;
        result = (Register(Reg::Eax) & 0xffff) | (Register(Reg::Edx) & 0xffff) << 16;
        return true;
    case 32: // StackEnter and StackLeave: `stc` and `retf` at the same
    case 33: // address. A driver's interrupt code is not asked to switch here.
        words = 0;
        result = (Register(Reg::Eax) & 0xffff) | (Register(Reg::Edx) & 0xffff) << 16;
        Register(Reg::Eflags, Register(Reg::Eflags) | 1);
        return true;

    // ------------------------------------------------------------- aux
    // The aux entries take device numbers only, FFFFh among them (no
    // mapper: measured MMSYSERR_BADDEVICEID), and a null buffer passes
    // IsBadWritePtr of KRNL386 (measured: the device's error, not
    // MMSYSERR_INVALPARAM).
    case 351: // auxGetDevCaps(device, caps, bytes)
    {
        words = 4;
        result = Win16Caps("auxGetDevCapsA", frame.Word(3), frame.Pointer(1), frame.Word(0), 48, AuxCaps,
                           sizeof AuxCaps / sizeof AuxCaps[0]);
        return true;
    }
    case 352: // auxGetVolume(device, lpdwVolume)
    {
        words = 3;
        const unsigned target = frame.Pointer(0);
        if (target && !virtual_memory.Access(target, 4, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = target ? 0 : Win16Scratch();
        const unsigned a[] = {frame.Word(2), target ? target : scratch};
        result = Api("auxGetVolume", a);
        return true;
    }
    case 353: // auxSetVolume(device, dwVolume)
    {
        words = 3;
        const unsigned a[] = {frame.Word(2), frame.Long(0)};
        result = Api("auxSetVolume", a);
        return true;
    }
    case 354: // auxOutMessage(device, message, dw1, dw2)
    {
        words = 6;
        const unsigned a[] = {frame.Word(5), frame.Word(4), frame.Long(2), frame.Long(0)};
        result = Api("auxOutMessage", a);
        return true;
    }

    // ------------------------------------------------------------- wave
    case 403: // waveOutGetErrorText(error, text, bytes)
        words = 4;
        result = Win16ErrorText("waveOutGetErrorTextA", frame.Word(3), frame.Pointer(1), frame.Word(0));
        return true;
    case 413: // waveOutGetPitch(hWaveOut, lpdw)
    case 417: // waveOutGetPlaybackRate(hWaveOut, lpdw)
    {
        words = 3;
        const unsigned native = wave_native(frame.Word(2));
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned target = frame.Pointer(0);
        if (!target || !virtual_memory.Access(target, 4, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned a[] = {native, target};
        result = Api(ordinal == 413 ? "waveOutGetPitch" : "waveOutGetPlaybackRate", a);
        return true;
    }
    case 414: // waveOutSetPitch(hWaveOut, dw)
    case 418: // waveOutSetPlaybackRate(hWaveOut, dw)
    {
        words = 3;
        const unsigned native = wave_native(frame.Word(2));
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned a[] = {native, frame.Long(0)};
        result = Api(ordinal == 414 ? "waveOutSetPitch" : "waveOutSetPlaybackRate", a);
        return true;
    }
    case 416: // waveOutSetVolume(device or handle, dwVolume)
    {
        words = 3;
        const unsigned given = frame.Word(2), native = wave_native(given);
        const unsigned a[] = {native ? native : Device(given), frame.Long(0)};
        result = Api("waveOutSetVolume", a);
        return true;
    }
    case 419: // waveOutBreakLoop(hWaveOut)
    {
        words = 1;
        const unsigned native = wave_native(frame.Word(0));
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned a[] = {native};
        result = Api("waveOutBreakLoop", a);
        return true;
    }
    case 420: // waveOutGetID(hWaveOut, lpuDeviceID): the handle, then
              // IsBadWritePtr of two bytes, then the word.
    {
        words = 3;
        const unsigned native = wave_native(frame.Word(2));
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned target = frame.Pointer(0);
        if (!target || !virtual_memory.Access(target, 2, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        const unsigned a[] = {native, scratch};
        result = Api("waveOutGetID", a);
        if (!result)
            Win16Word(target, Read32(scratch));
        return true;
    }

    // ------------------------------------------------------------- timer
    case 601: // timeGetSystemTime(lpTime, wSize): VTD's clock (function 4)
              // as TIME_MS; a size below six answers TIMERR_STRUCT and
              // writes nothing.
    {
        words = 3;
        if (frame.Word(0) < 6)
        {
            result = TimerStruct;
            return true;
        }
        const unsigned target = frame.Pointer(1);
        const unsigned now = Api("timeGetTime", nullptr);
        Win16Word(target, 1);
        Win16Word(target + 2, now);
        Win16Word(target + 4, now >> 16);
        return true;
    }
    case 602: // timeSetEvent(wDelay, wResolution, lpFunction, dwUser, wFlags)
    {
        // MMSYSTEM checks the procedure with LAR and LSL (a present,
        // readable code segment, the offset inside it) and allows no flag
        // but TIME_PERIODIC; anything else answers zero.
        words = 7;
        const unsigned procedure = frame.Long(3), flags = frame.Word(0);
        if (Win16CallbackCheck(3, procedure) || (flags & ~1u))
            return true;
        result = Win16TimeSetEvent(frame.Word(6), frame.Word(5), procedure, frame.Long(1), flags);
        return true;
    }
    case 603: // timeKillEvent(wID)
        words = 1;
        result = Win16TimeKillEvent(frame.Word(0));
        return true;
    case 604: // timeGetDevCaps(lpCaps, wSize): a size below four answers
              // TIMERR_STRUCT, a buffer IsBadWritePtr refuses
              // MMSYSERR_INVALPARAM (a null one passes, and nothing is
              // written), then wPeriodMin and wPeriodMax as words: 1 and
              // FFFFh (measured).
    {
        words = 3;
        const unsigned bytes = frame.Word(0), target = frame.Pointer(1);
        if (bytes < 4)
        {
            result = TimerStruct;
            return true;
        }
        if (!target)
            return true;
        if (!virtual_memory.Access(target, bytes, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        const unsigned a[] = {scratch, 8};
        result = Api("timeGetDevCaps", a);
        if (!result)
        {
            Win16Word(target, Read32(scratch));
            Win16Word(target + 2, 0xffff);
        }
        return true;
    }
    case 605: // timeBeginPeriod(wPeriod)
    case 606: // timeEndPeriod(wPeriod)
    {
        words = 1;
        const unsigned a[] = {frame.Word(0)};
        result = Api(ordinal == 605 ? "timeBeginPeriod" : "timeEndPeriod", a);
        return true;
    }

    // ------------------------------------------------------------- MCI
    case 703: // mciGetDeviceID(lpstrName)
    {
        words = 2;
        // "all" is MCI_ALL_DEVICE_ID (measured: FFFFh).
        const unsigned name = frame.Pointer(0);
        if (name && !strcasecmp(ReadString(name), "all"))
        {
            result = 0xffff;
            return true;
        }
        const unsigned a[] = {name};
        result = Api("mciGetDeviceIDA", a) & 0xffff;
        return true;
    }
    case 712: // mciExecute(lpstrCommand)
    {
        words = 2;
        const unsigned a[] = {frame.Pointer(0)};
        result = Api("mciExecute", a);
        return true;
    }
    case 714: // mciSetYieldProc(wDeviceID, fpYieldProc, dwYieldData)
    case 716: // mciGetYieldProc(wDeviceID, lpdwYieldData)
    {
        words = ordinal == 714 ? 5 : 3;
        const unsigned device = frame.Word(words - 1);
        const unsigned creator[] = {device};
        // A device that is not open has no yield procedure to set or read.
        if (!device || !Api("mciGetCreatorTask", creator))
            return true;
        Win16Machine::MciYield *found = nullptr, *empty = nullptr;
        for (auto &yield : machine.mci_yields)
        {
            if (yield.device == device)
                found = &yield;
            else if (!yield.device && !empty)
                empty = &yield;
        }
        if (ordinal == 714)
        {
            if (!found)
                found = empty;
            if (!found)
                return true;
            *found = {frame.Long(2) ? device : 0, frame.Long(2), frame.Long(0)};
            result = 1;
            return true;
        }
        if (const unsigned target = frame.Pointer(0); target && virtual_memory.Access(target, 4, true))
            Write32(target, found ? found->data : 0);
        result = found ? found->procedure : 0;
        return true;
    }
    case 715: // mciGetDeviceIDFromElementID(dwElementID, lpstrType)
    {
        words = 4;
        result = 0;
        return true;
    }
    case 717: // mciGetCreatorTask(wDeviceID): the task of this program for
              // a device it opened.
    {
        words = 1;
        const unsigned a[] = {frame.Word(0)};
        result = Api("mciGetCreatorTask", a) ? machine.task : 0;
        return true;
    }

    // ------------------------------------------------------------- drivers
    // DrvOpen, DrvClose, DrvGetModuleHandle and DrvSendMessage are far jumps
    // to USER's OpenDriver (252), CloseDriver (253), GetDriverModuleHandle
    // (254) and SendDriverMessage (251), with the same frames.
    case 1100:
        return Win16DriverCall(252, frame, result, words);
    case 1101:
        return Win16DriverCall(253, frame, result, words);
    case 1102:
        return Win16DriverCall(251, frame, result, words);
    case 1103:
        return Win16DriverCall(254, frame, result, words);
    case 1215: case 1216: case 1217: case 1218: case 1219: case 1220: case 1221: case 1222: case 1225: case 1226:
        return Win16MmioCall(ordinal, frame, result, words);
    default:
        break;
    }
    return false;
}

// ----------------------------------------------------------------- MIDI
// The output (202 to 216), the stream (250 to 257) and the input (302 to
// 313), on the native midiOut, midiStream and midiIn entries.
bool Application::Win16MidiCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    auto &machine = *win16.state;
    result = 0;
    const bool input = ordinal >= 300;
    const auto name = [&](const char *output, const char *recording) { return input ? recording : output; };
    const auto stream_of = [&](unsigned word) -> Win16Machine::MidiStream * {
        word &= 0xffff;
        for (auto &stream : machine.midi_streams)
            if (word && stream.word == word && stream.input == input)
                return &stream;
        return nullptr;
    };
    // The native handle of a device word that may also be a handle.
    const auto device_or_handle = [&](unsigned word) {
        if (auto *stream = stream_of(word))
            return stream->native;
        return Device(word);
    };
    switch (ordinal)
    {
    case 202: // midiOutGetDevCaps(device, caps, bytes)
        words = 4;
        result = Win16Caps("midiOutGetDevCapsA", device_or_handle(frame.Word(3)), frame.Pointer(1), frame.Word(0),
                           52, MidiOutCaps, sizeof MidiOutCaps / sizeof MidiOutCaps[0]);
        return true;
    case 302: // midiInGetDevCaps(device, caps, bytes)
        words = 4;
        result = Win16Caps("midiInGetDevCapsA", device_or_handle(frame.Word(3)), frame.Pointer(1), frame.Word(0), 44,
                           MidiInCaps, sizeof MidiInCaps / sizeof MidiInCaps[0]);
        return true;
    case 203: // midiOutGetErrorText(error, text, bytes)
    case 303: // midiInGetErrorText
        words = 4;
        result = Win16ErrorText(name("midiOutGetErrorTextA", "midiInGetErrorTextA"), frame.Word(3), frame.Pointer(1),
                                frame.Word(0));
        return true;
    case 204: // midiOutOpen(lphMidiOut, device, dwCallback, dwInstance, dwFlags)
    case 304: // midiInOpen
    case 251: // midiStreamOpen(lphStream, lpuDeviceID, cMidi, dwCallback, dwInstance, fdwOpen)
    {
        const bool stream = ordinal == 251;
        words = stream ? 12 : 9;
        const unsigned flags = frame.Long(0), callback = frame.Long(4), instance = frame.Long(2);
        const unsigned output = frame.Pointer(stream ? 10 : 7);
        const unsigned checked = Win16CallbackCheck(flags >> 16, callback);
        if (checked == 1)
        {
            result = InvalidParameter;
            return true;
        }
        if (checked == 2)
        {
            char text[160];
            snprintf(text, sizeof text, "Win16 MIDI open with callback kind %u, a bridge of the 32-bit side of WINMM",
                     (flags >> 16) & 7);
            Fail(text);
            return false;
        }
        // A null handle pointer passes IsBadWritePtr; a failed open leaves
        // the handle zero (measured).
        if (output && !virtual_memory.Access(output, 2, true))
        {
            result = InvalidParameter;
            return true;
        }
        if (output)
            Win16Word(output, 0);
        Win16Machine::MidiStream *slot = nullptr;
        unsigned index = 0;
        for (unsigned i = 0; i < Win16Machine::MidiStreams && !slot; ++i)
            if (!machine.midi_streams[i].word)
            {
                slot = &machine.midi_streams[i];
                index = i;
            }
        if (!slot)
        {
            result = Allocated;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        Write32(scratch, 0);
        // The callback stays with this side: the native device answers
        // none, and Win16MidiNotify hands its messages on.
        if (stream)
        {
            const unsigned device = frame.Pointer(8);
            if (!device || !virtual_memory.Access(device, 2, true))
            {
                result = InvalidParameter;
                return true;
            }
            Write32(scratch + 4, Device(Win16Word(device)));
            const unsigned a[] = {scratch, scratch + 4, frame.Long(6), 0, instance, flags & ~CallbackMask};
            result = Api("midiStreamOpen", a);
        }
        else
        {
            const unsigned a[] = {scratch, Device(frame.Word(6)), 0, instance, flags & ~CallbackMask};
            result = Api(name("midiOutOpen", "midiInOpen"), a);
        }
        if (result)
            return true;
        if (!output)
        {
            // Opened with nowhere to put the handle: the device goes again.
            const unsigned close[] = {Read32(scratch)};
            Api(stream ? "midiStreamClose" : name("midiOutClose", "midiInClose"), close);
            result = InvalidParameter;
            return true;
        }
        *slot = Win16Machine::MidiStream{MidiWordBase + index, Read32(scratch), callback, instance,
                                         flags & CallbackMask, input, stream};
        Win16Word(output, slot->word);
        const unsigned opened = input ? MimOpen : MomOpen;
        if (slot->kind == CallbackWindow || slot->kind == CallbackTask)
            Win16PostCallback(slot->kind, slot->callback, opened, slot->word, 0);
        else if (slot->kind == CallbackFunction)
            Win16WaveOutCallback(slot->callback, slot->word, slot->instance, opened, 0);
        return state != Failed;
    }
    default:
        break;
    }

    // Every other entry names its handle first.
    unsigned first = 0;
    switch (ordinal)
    {
    case 205: case 210: case 252: case 255: case 256: case 257: case 305: case 309: case 310: case 311:
        words = 1;
        break;
    case 208: case 211: case 212: case 215: case 312:
        words = 3;
        break;
    case 206: case 207: case 209: case 250: case 253: case 254: case 306: case 307: case 308:
        words = ordinal == 250 ? 5 : 4;
        break;
    case 213: case 214:
        words = 5;
        break;
    case 216: case 313:
        words = 6;
        break;
    default:
    {
        char text[120];
        snprintf(text, sizeof text, "Win16 MMSYSTEM ordinal %u is not a MIDI entry", ordinal);
        Fail(text);
        return false;
    }
    }
    first = frame.Word(words - 1);
    // The volume entries also take a device number.
    if (ordinal == 211 || ordinal == 212)
    {
        const unsigned native = device_or_handle(first);
        if (ordinal == 211)
        {
            const unsigned target = frame.Pointer(0);
            if (!target || !virtual_memory.Access(target, 4, true))
            {
                result = InvalidParameter;
                return true;
            }
            const unsigned a[] = {native, target};
            result = Api("midiOutGetVolume", a);
        }
        else
        {
            const unsigned a[] = {native, frame.Long(0)};
            result = Api("midiOutSetVolume", a);
        }
        return true;
    }
    auto *stream = stream_of(first);
    // midiOutUnprepareHeader and midiOutLongMsg look at the header before a
    // handle that is not zero: an unprepared one answers 0 and
    // MIDIERR_UNPREPARED (measured with the handle 1234h).
    if (!stream && (first & 0xffff) && (ordinal == 207 || ordinal == 307 || ordinal == 209))
        if (const unsigned header = frame.Pointer(1); header && virtual_memory.Access(header, 0x1c, false) &&
                                                       !(Read32(header + 16) & 2))
        {
            result = ordinal == 209 ? 0x40 : 0;
            return true;
        }
    if (!stream)
    {
        result = InvalidHandle;
        return true;
    }
    const unsigned native = stream->native;
    switch (ordinal)
    {
    case 205: case 252: case 305: // midiOutClose, midiStreamClose, midiInClose
    {
        const unsigned a[] = {native};
        result = Api(ordinal == 252 ? "midiStreamClose" : name("midiOutClose", "midiInClose"), a);
        if (!result)
        {
            for (auto &header : machine.midi_headers)
                if (header.stream == stream->word)
                {
                    Free(header.native);
                    header = Win16Machine::MidiHeader{};
                }
            *stream = Win16Machine::MidiStream{};
        }
        return true;
    }
    case 210: case 255: case 256: case 257: case 309: case 310: case 311:
    {
        const char *entry = ordinal == 210   ? "midiOutReset"
                            : ordinal == 255 ? "midiStreamPause"
                            : ordinal == 256 ? "midiStreamRestart"
                            : ordinal == 257 ? "midiStreamStop"
                            : ordinal == 309 ? "midiInStart"
                            : ordinal == 310 ? "midiInStop"
                                             : "midiInReset";
        const unsigned a[] = {native};
        result = Api(entry, a);
        return true;
    }
    case 208: // midiOutShortMsg(hMidiOut, dwMsg)
    {
        const unsigned a[] = {native, frame.Long(0)};
        result = Api("midiOutShortMsg", a);
        return true;
    }
    case 215: case 312: // midiOutGetID, midiInGetID: a word on this side
    {
        const unsigned target = frame.Pointer(0);
        if (!target || !virtual_memory.Access(target, 2, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        const unsigned a[] = {native, scratch};
        result = Api(name("midiOutGetID", "midiInGetID"), a);
        if (!result)
            Win16Word(target, Read32(scratch));
        return true;
    }
    case 213: case 214: // midiOutCachePatches(h, bank, lpwPatchArray, flags): the same 128 words
    {
        const unsigned a[] = {native, frame.Word(3), frame.Pointer(1), frame.Word(0)};
        result = Api(ordinal == 213 ? "midiOutCachePatches" : "midiOutCacheDrumPatches", a);
        return true;
    }
    case 216: case 313: // midiOutMessage, midiInMessage: the values as they are
    {
        const unsigned a[] = {native, frame.Word(4), frame.Long(2), frame.Long(0)};
        result = Api(name("midiOutMessage", "midiInMessage"), a);
        return true;
    }
    case 250: // midiStreamProperty(h, lppropdata, dwProperty): dwords only
    {
        const unsigned a[] = {native, frame.Pointer(2), frame.Long(0)};
        result = Api("midiStreamProperty", a);
        return true;
    }
    case 253: // midiStreamPosition(h, lpmmt, cbmmt): MMTIME of eight bytes
              // here, twelve there
    {
        const unsigned target = frame.Pointer(1), bytes = frame.Word(0);
        if (!target || bytes < 8 || !virtual_memory.Access(target, 8, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        unsigned char wide[12] = {}, narrow[8] = {};
        Read(target, narrow, sizeof narrow);
        wide[0] = narrow[0];
        wide[1] = narrow[1];
        Store(scratch, wide, sizeof wide);
        const unsigned a[] = {native, scratch, 12};
        result = Api("midiStreamPosition", a);
        if (!result)
        {
            Read(scratch, wide, sizeof wide);
            narrow[0] = wide[0];
            narrow[1] = wide[1];
            memcpy(narrow + 2, wide + 4, 6);
            Store(target, narrow, sizeof narrow);
        }
        return true;
    }
    default:
        break;
    }

    // The headers: 206/306 prepare, 207/307 unprepare, 209 midiOutLongMsg,
    // 254 midiStreamOut, 308 midiInAddBuffer.
    const unsigned flat = frame.Pointer(1), far_pointer = frame.Long(1), bytes = frame.Word(0);
    if (!flat || bytes < 0x1c || !virtual_memory.Access(flat, bytes < 0x40 ? 0x1c : 0x40, true))
    {
        result = InvalidParameter;
        return true;
    }
    Win16Machine::MidiHeader *header = nullptr;
    for (auto &candidate : machine.midi_headers)
        if (candidate.stream == stream->word && candidate.flat == flat)
            header = &candidate;
    const bool prepare = ordinal == 206 || ordinal == 306;
    bool created = false;
    const unsigned span = bytes < 0x40 ? 0x1c : 0x40;
    if (prepare && !header)
    {
        for (auto &candidate : machine.midi_headers)
            if (!candidate.stream)
            {
                header = &candidate;
                break;
            }
        if (!header)
        {
            result = NoMemory;
            return true;
        }
        const unsigned block = Allocate(0x40);
        if (!block)
        {
            result = NoMemory;
            return true;
        }
        unsigned char zero[0x40] = {};
        Store(block, zero, sizeof zero);
        *header = Win16Machine::MidiHeader{stream->word, far_pointer, flat, block};
        created = true;
    }
    if (!header)
    {
        // Unprepare of a header never prepared answers zero; a write of one
        // MIDIERR_UNPREPARED.
        result = ordinal == 207 || ordinal == 307 ? 0 : 0x40;
        return true;
    }
    // The program's fields in, lpData as a flat address.
    const unsigned data = Read32(flat);
    Write32(header->native, data >> 16 ? Win16Linear(data >> 16, data & 0xffff) : 0);
    for (unsigned at = 4; at < span; at += 4)
        if (at != 0x14 && at != 0x18)
            Write32(header->native + at, Read32(flat + at));
    if (!created)
    {
        // The flags the device keeps stay the device's.
        const unsigned managed = 1 | 2 | 4;
        Write32(header->native + 16,
                (Read32(flat + 16) & ~managed) | (Read32(header->native + 16) & managed));
    }
    const char *entry = ordinal == 206   ? "midiOutPrepareHeader"
                        : ordinal == 306 ? "midiInPrepareHeader"
                        : ordinal == 207 ? "midiOutUnprepareHeader"
                        : ordinal == 307 ? "midiInUnprepareHeader"
                        : ordinal == 209 ? "midiOutLongMsg"
                        : ordinal == 254 ? "midiStreamOut"
                                         : "midiInAddBuffer";
    const unsigned a[] = {native, header->native, span};
    result = Api(entry, a);
    Write32(flat + 8, Read32(header->native + 8));
    Write32(flat + 16, Read32(header->native + 16));
    if (span == 0x40)
        Write32(flat + 0x1c, Read32(header->native + 0x1c));
    if ((created && result) || ((ordinal == 207 || ordinal == 307) && !result))
    {
        Free(header->native);
        *header = Win16Machine::MidiHeader{};
    }
    return true;
}

// A message of a native MIDI device a 16-bit program opened, to its
// callback: MOM_DONE, MOM_POSITIONCB and MIM_LONGDATA name the program's own
// header, whose fields come back first.
bool Application::Win16MidiNotify(unsigned handle, unsigned message, unsigned parameter)
{
    if (!win16.state)
        return false;
    auto &machine = *win16.state;
    Win16Machine::MidiStream *stream = nullptr;
    for (auto &candidate : machine.midi_streams)
        if (candidate.word && candidate.native == handle)
            stream = &candidate;
    if (!stream)
        return false;
    unsigned translated = parameter;
    if (message == 0x3c9 || message == 0x3ca || message == 0x3c4 || message == 0x3c6)
        for (auto &header : machine.midi_headers)
            if (header.stream == stream->word && header.native == parameter)
            {
                Write32(header.flat + 8, Read32(header.native + 8));
                Write32(header.flat + 16, Read32(header.native + 16));
                translated = header.far_pointer;
            }
    // MOM_CLOSE and MIM_CLOSE carry nothing.
    if (message == 0x3c8 || message == 0x3c2)
        translated = 0;
    if (stream->kind == CallbackWindow || stream->kind == CallbackTask)
        Win16PostCallback(stream->kind, stream->callback, message, stream->word, translated);
    else if (stream->kind == CallbackFunction)
        Win16WaveOutCallback(stream->callback, stream->word, stream->instance, message, translated);
    return true;
}

void Application::Win16FreeMidi()
{
    if (!win16.state)
        return;
    for (auto &header : win16.state->midi_headers)
    {
        if (header.native)
            Free(header.native);
        header = Win16Machine::MidiHeader{};
    }
    for (auto &stream : win16.state->midi_streams)
        stream = Win16Machine::MidiStream{};
    for (auto &mixer : win16.state->mixer_handles)
        mixer = Win16Machine::MixerHandle{};
}

// ----------------------------------------------------------------- joystick
bool Application::Win16JoystickCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    result = 0;
    switch (ordinal)
    {
    case 102: // joyGetDevCaps(id, caps, bytes)
        words = 4;
        result = Win16Caps("joyGetDevCapsA", Device(frame.Word(3)), frame.Pointer(1), frame.Word(0), 404, JoyCaps,
                           sizeof JoyCaps / sizeof JoyCaps[0]);
        return true;
    case 103: // joyGetPos(id, lpInfo): four words here, four UINTs there
    {
        words = 3;
        const unsigned target = frame.Pointer(0);
        if (!target || !virtual_memory.Access(target, 8, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        const unsigned a[] = {frame.Word(2), scratch};
        result = Api("joyGetPos", a);
        if (!result)
            for (unsigned i = 0; i < 4; ++i)
                Win16Word(target + i * 2, Read32(scratch + i * 4));
        return true;
    }
    case 104: // joyGetThreshold(id, lpuThreshold): a word
    {
        words = 3;
        const unsigned target = frame.Pointer(0);
        if (!target || !virtual_memory.Access(target, 2, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        const unsigned a[] = {frame.Word(2), scratch};
        result = Api("joyGetThreshold", a);
        if (!result)
            Win16Word(target, Read32(scratch));
        return true;
    }
    case 105: // joyReleaseCapture(id)
    {
        words = 1;
        const unsigned a[] = {frame.Word(0)};
        result = Api("joyReleaseCapture", a);
        return true;
    }
    case 106: // joySetCapture(hwnd, id, period, changed)
    {
        words = 4;
        const unsigned a[] = {frame.Word(3), frame.Word(2), frame.Word(1), frame.Word(0)};
        result = Api("joySetCapture", a);
        return true;
    }
    case 107: // joySetThreshold(id, threshold)
    {
        words = 2;
        const unsigned a[] = {frame.Word(1), frame.Word(0)};
        result = Api("joySetThreshold", a);
        return true;
    }
    case 110: // joyGetPosEx(id, lpInfo): JOYINFOEX has dwords on both sides
    {
        words = 3;
        const unsigned a[] = {frame.Word(2), frame.Pointer(0)};
        result = Api("joyGetPosEx", a);
        return true;
    }
    case 111: // joyConfigChanged(dwFlags)
    {
        words = 2;
        const unsigned a[] = {frame.Long(0)};
        result = Api("joyConfigChanged", a);
        return true;
    }
    default:
        break;
    }
    char text[120];
    snprintf(text, sizeof text, "Win16 MMSYSTEM ordinal %u is not a joystick entry", ordinal);
    Fail(text);
    return false;
}

// ----------------------------------------------------------------- mixer
bool Application::Win16MixerCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    auto &machine = *win16.state;
    result = 0;
    const auto mixer_of = [&](unsigned word) -> Win16Machine::MixerHandle * {
        word &= 0xffff;
        for (auto &mixer : machine.mixer_handles)
            if (word && mixer.word == word)
                return &mixer;
        return nullptr;
    };
    // An HMIXEROBJ by the type in the high nibble of the flags: a handle of
    // this side becomes the native one, a device number stays one.
    const auto object = [&](unsigned word, unsigned flags) -> unsigned {
        word &= 0xffff;
        if (!(flags & 0x80000000u))
            return Device(word);
        switch (flags & 0x70000000u)
        {
        case 0x00000000u:
            if (auto *mixer = mixer_of(word))
                return mixer->native;
            return 0;
        case 0x10000000u:
        case 0x20000000u:
            for (const auto &stream : machine.wave_streams)
                if (stream.word && stream.word == word)
                    return stream.native;
            return 0;
        case 0x30000000u:
        case 0x40000000u:
            for (const auto &stream : machine.midi_streams)
                if (stream.word && stream.word == word && stream.input == ((flags & 0x70000000u) == 0x40000000u))
                    return stream.native;
            return 0;
        default:
            return word;
        }
    };
    switch (ordinal)
    {
    case 800: // mixerGetNumDevs
        words = 0;
        result = Api("mixerGetNumDevs", nullptr);
        return true;
    case 801: // mixerGetDevCaps(id, caps, bytes): a device or a mixer handle
    {
        words = 4;
        const unsigned given = frame.Word(3);
        const auto *mixer = mixer_of(given);
        result = Win16Caps("mixerGetDevCapsA", mixer ? mixer->native : Device(given), frame.Pointer(1),
                           frame.Word(0), 48, MixerCaps, sizeof MixerCaps / sizeof MixerCaps[0]);
        return true;
    }
    case 802: // mixerOpen(lphmx, id, dwCallback, dwInstance, fdwOpen)
    {
        words = 9;
        const unsigned output = frame.Pointer(7), flags = frame.Long(0);
        if (!output || !virtual_memory.Access(output, 2, true))
        {
            result = InvalidParameter;
            return true;
        }
        Win16Word(output, 0); // measured: zero after a failed open
        Win16Machine::MixerHandle *slot = nullptr;
        unsigned index = 0;
        for (unsigned i = 0; i < Win16Machine::MixerHandles && !slot; ++i)
            if (!machine.mixer_handles[i].word)
            {
                slot = &machine.mixer_handles[i];
                index = i;
            }
        if (!slot)
        {
            result = Allocated;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        Write32(scratch, 0);
        // The id may name a device or a handle of another kind by the flags.
        const unsigned id = object(frame.Word(6), flags);
        // CALLBACK_WINDOW is the only callback of a mixer; the window is the
        // same handle on both sides, and no far procedure goes to WINMM.
        const bool window = (flags & CallbackMask) == CallbackWindow;
        const unsigned a[] = {scratch, id, window ? frame.Long(4) & 0xffff : 0, frame.Long(2),
                              window ? flags : flags & ~CallbackMask};
        result = Api("mixerOpen", a);
        if (result)
            return true;
        *slot = Win16Machine::MixerHandle{MixerWordBase + index, Read32(scratch)};
        Win16Word(output, slot->word);
        return true;
    }
    case 803: // mixerClose(hmx)
    {
        words = 1;
        auto *mixer = mixer_of(frame.Word(0));
        if (!mixer)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned a[] = {mixer->native};
        result = Api("mixerClose", a);
        if (!result)
            *mixer = Win16Machine::MixerHandle{};
        return true;
    }
    case 804: // mixerMessage(hmx, message, dw1, dw2)
    {
        words = 6;
        auto *mixer = mixer_of(frame.Word(5));
        if (!mixer)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned a[] = {mixer->native, frame.Word(4), frame.Long(2), frame.Long(0)};
        result = Api("mixerMessage", a);
        return true;
    }
    case 806: // mixerGetID(hmxobj, lpuMxId, fdwId): a word
    {
        words = 5;
        const unsigned target = frame.Pointer(2), flags = frame.Long(0);
        if (!target || !virtual_memory.Access(target, 2, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        const unsigned a[] = {object(frame.Word(4), flags), scratch, flags};
        result = Api("mixerGetID", a);
        if (!result)
            Win16Word(target, Read32(scratch));
        return true;
    }
    case 805: // mixerGetLineInfo(hmxobj, lpmxl, fdwInfo)
    {
        words = 5;
        const unsigned line = frame.Pointer(2), flags = frame.Long(0);
        if (!line || !virtual_memory.Access(line, 4, false))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned size = Read32(line);
        if (size < 166 || !virtual_memory.Access(line, size, true))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        unsigned char narrow[166] = {}, wide[168] = {};
        Read(line, narrow, sizeof narrow);
        memcpy(wide, narrow, 132);
        wide[132] = narrow[132];
        wide[133] = narrow[133];
        memcpy(wide + 136, narrow + 134, 32);
        wide[0] = 168;
        wide[1] = wide[2] = wide[3] = 0;
        Store(scratch, wide, sizeof wide);
        const unsigned a[] = {object(frame.Word(4), flags), scratch, flags};
        result = Api("mixerGetLineInfoA", a);
        if (!result)
        {
            Read(scratch, wide, sizeof wide);
            memcpy(narrow + 4, wide + 4, 128);
            narrow[132] = wide[132];
            narrow[133] = wide[133];
            memcpy(narrow + 134, wide + 136, 32);
            Store(line, narrow, sizeof narrow);
        }
        return true;
    }
    case 807: // mixerGetLineControls(hmxobj, lpmxlc, fdwControls)
    case 808: // mixerGetControlDetails(hmxobj, lpmcd, fdwDetails)
    case 809: // mixerSetControlDetails(hmxobj, lpmcd, fdwDetails)
    {
        // Both structures are 24 bytes with the far pointer of their array
        // at 14h on this side; the array has the same shape on both.
        words = 5;
        const unsigned block = frame.Pointer(2), flags = frame.Long(0);
        if (!block || !virtual_memory.Access(block, 24, true))
        {
            result = InvalidParameter;
            return true;
        }
        // The sizes come before the object: a structure below 24 bytes, a
        // MIXERCONTROL below 148 or details of no size answer
        // MMSYSERR_INVALPARAM also for a mixer that is not there (measured).
        if (Read32(block) < 24 || (ordinal == 807 ? Read32(block + 16) < 148 : !Read32(block + 16)))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        unsigned char copy[24] = {};
        Read(block, copy, sizeof copy);
        Store(scratch, copy, sizeof copy);
        const unsigned array = Read32(block + 20);
        Write32(scratch + 20, array >> 16 ? Win16Linear(array >> 16, array & 0xffff) : 0);
        const unsigned a[] = {object(frame.Word(4), flags), scratch, flags};
        result = Api(ordinal == 807   ? "mixerGetLineControlsA"
                     : ordinal == 808 ? "mixerGetControlDetailsA"
                                      : "mixerSetControlDetails",
                     a);
        if (!result)
        {
            for (unsigned at = 0; at < 20; at += 4)
                Write32(block + at, Read32(scratch + at));
        }
        return true;
    }
    default:
        break;
    }
    return false;
}
} // namespace X86
namespace X86
{
// The callback of a 16-bit timer, from the multimedia thread as VTD calls
// it at interrupt time: timeFunc(wID, wMsg, dwUser, dw1, dw2), Pascal, with
// zero for the message and the two dwords. The procedure loads its own data
// segment, as one of an interrupt has to.
void Application::Win16TimeCallback(unsigned procedure, unsigned number, unsigned user)
{
    const unsigned push[] = {number, 0, user >> 16, user & 0xffff, 0, 0, 0, 0};
    bool returned = false;
    Win16HostedCall(procedure, push, 8, 0, nullptr, &returned);
}
} // namespace X86
