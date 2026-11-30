// SPDX-License-Identifier: GPL-2.0-or-later
// The mmio entries of the 16-bit MMSYSTEM (ordinals 1210 to 1226) over the
// mmio of WINMM this port already has (src/x86_mmio.cpp). MCIAVI.DRV reads
// its AVI file through them, AVICAP.DLL writes one. MMSYSTEM is ours by the DLL rule; its 16-bit
// shapes differ from the 32-bit ones only in MMIOINFO (words where WINMM has
// UINTs and HANDLEs, far pointers) and in the handle, which is a word here.
// MMCKINFO has the same five dwords on both sides.
// MMIOINFO of the 16-bit side, 42h bytes: dwFlags, fccIOProc, pIOProc (far),
// wErrorRet (word), htask (word), cchBuffer, pchBuffer, pchNext, pchEndRead,
// pchEndWrite (huge far pointers), lBufOffset, lDiskOffset, adwInfo[3],
// dwReserved1, dwReserved2, hmmio (word).
//
// The buffer of a file is the native one in flat memory; mmioGetInfo shows
// it to this side behind a selector of its own, or behind the caller's far
// pointer when the caller gave the buffer (mmioOpen, mmioSetBuffer), so a
// program that writes through pchNext and hands the MMIOINFO back with
// mmioSetInfo or mmioAdvance moves the native pointers by as much.
//
// An IO procedure of a 16-bit program (mmioInstallIOProc, or pIOProc of
// mmioOpen) stands in the native MMIOINFO as the gate
// WINMM.__NEO98_Win16MmioIoProc; the native mmio calls it like any IO
// procedure, and the gate calls the far procedure with a 16-bit MMIOINFO of
// its own (a block of the global heap) and the buffer or the name of the
// message behind a selector made for the call. The procedure's lDiskOffset,
// adwInfo and wErrorRet go back into the native MMIOINFO.
#include "win16_machine.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
namespace X86
{
namespace
{
constexpr unsigned InvalidHandle = 5, InvalidParameter = 11;
// The native MMIOINFO (src/x86_mmio.cpp).
enum : unsigned
{
    Flags = 0, IoProcCode = 4, IoProc = 8, ErrorRet = 0xc, Task = 0x10, BufferSize = 0x14, Buffer = 0x18,
    Next = 0x1c, EndRead = 0x20, EndWrite = 0x24, BufferOffset = 0x28, DiskOffset = 0x2c, Info0 = 0x30,
    Reserved = 0x3c, Self = 0x44, InfoBytes = 0x48
};
constexpr unsigned Info16Bytes = 0x42;
} // namespace

// The far pointer of a byte of the buffer of the native MMIOINFO at `native`
// for the 16-bit handle `slot`.
unsigned Application::Win16MmioFar(unsigned slot, unsigned flat)
{
    const unsigned native = Win16MmioNative(slot);
    if (!flat || !native)
        return 0;
    auto &mapping = win16.state->mmio_buffers[slot - 1];
    const unsigned buffer = Read32(native + Buffer), bytes = Read32(native + BufferSize);
    if (!buffer)
        return 0;
    if (mapping.flat != buffer || mapping.bytes != bytes || !mapping.selector)
    {
        if (mapping.own && mapping.selector)
            Win16FreeSelector(mapping.selector);
        mapping.flat = buffer;
        mapping.bytes = bytes;
        mapping.own = false;
        if (mapping.given_flat == buffer)
        {
            mapping.selector = mapping.given_far >> 16;
            mapping.offset = mapping.given_far & 0xffff;
        }
        else
        {
            mapping.selector = Win16Segment(buffer, bytes ? bytes - 1 : 0, false, false);
            mapping.offset = 0;
            mapping.own = mapping.selector != 0;
        }
    }
    return mapping.selector << 16 | ((mapping.offset + flat - buffer) & 0xffff);
}

// The native MMIOINFO at `native` as the 16-bit one at `info16`.
void Application::Win16MmioInfoOut(unsigned slot, unsigned native, unsigned info16)
{
    unsigned char out[Info16Bytes] = {};
    const auto put32 = [&](unsigned at, unsigned value) { memcpy(out + at, &value, 4); };
    const auto put16 = [&](unsigned at, unsigned value) {
        out[at] = value & 0xff;
        out[at + 1] = (value >> 8) & 0xff;
    };
    put32(0x00, Read32(native + Flags));
    put32(0x04, Read32(native + IoProcCode));
    unsigned procedure = Read32(native + IoProc);
    if (Win16MmioBridged(procedure))
        for (const auto &bridge : win16.state->mmio_bridges)
            if (bridge.native && bridge.native == Read32(native + Self))
                procedure = bridge.procedure;
    put32(0x08, procedure);
    put16(0x0c, Read32(native + ErrorRet));
    put16(0x0e, 0); // measured: not the task of the program
    put32(0x10, Read32(native + BufferSize));
    put32(0x14, Win16MmioFar(slot, Read32(native + Buffer)));
    put32(0x18, Win16MmioFar(slot, Read32(native + Next)));
    put32(0x1c, Win16MmioFar(slot, Read32(native + EndRead)));
    put32(0x20, Win16MmioFar(slot, Read32(native + EndWrite)));
    put32(0x24, Read32(native + BufferOffset));
    put32(0x28, Read32(native + DiskOffset));
    for (unsigned at = 0; at < 20; at += 4)
        put32(0x2c + at, Read32(native + Info0 + at));
    put16(0x40, slot);
    Store(info16, out, sizeof out);
}

// The 16-bit MMIOINFO at `info16` into the native one at `native`: the
// pointers as flat addresses; the procedure, the task and the handle stay
// the native ones.
void Application::Win16MmioInfoIn(unsigned, unsigned info16, unsigned native)
{
    const auto flat = [&](unsigned far) { return far >> 16 ? Win16Linear(far >> 16, far & 0xffff) : 0; };
    Write32(native + Flags, Read32(info16 + 0x00));
    Write32(native + ErrorRet, Win16Word(info16 + 0x0c));
    Write32(native + BufferSize, Read32(info16 + 0x10));
    Write32(native + Buffer, flat(Read32(info16 + 0x14)));
    Write32(native + Next, flat(Read32(info16 + 0x18)));
    Write32(native + EndRead, flat(Read32(info16 + 0x1c)));
    Write32(native + EndWrite, flat(Read32(info16 + 0x20)));
    Write32(native + BufferOffset, Read32(info16 + 0x24));
    Write32(native + DiskOffset, Read32(info16 + 0x28));
    for (unsigned at = 0; at < 20; at += 4)
        Write32(native + Info0 + at, Read32(info16 + 0x2c + at));
}

bool Application::Win16MmioBridged(unsigned procedure)
{
    return procedure && win16.state && procedure == win16.state->mmio_bridge_gate;
}

// The gate of a 16-bit IO procedure: IOProc(lpmmioinfo, wMsg, lParam1,
// lParam2), Pascal, with the 16-bit MMIOINFO of the file.
unsigned Application::Win16MmioBridgeCall(unsigned info, unsigned message, unsigned first, unsigned second)
{
    if (!win16.state)
        return ~0u;
    auto &machine = *win16.state;
    Win16Machine::MmioBridge *bridge = nullptr;
    for (auto &candidate : machine.mmio_bridges)
        if (candidate.native && candidate.native == info)
            bridge = &candidate;
    if (!bridge && machine.mmio_opening)
        for (auto &candidate : machine.mmio_bridges)
            if (!candidate.native)
            {
                bridge = &candidate;
                *bridge = Win16Machine::MmioBridge{info, machine.mmio_opening};
                machine.mmio_opening = 0;
                break;
            }
    if (!bridge)
        return ~0u;
    if (!bridge->selector)
    {
        bridge->block = Win16GlobalAlloc(0x40, Info16Bytes);
        Win16Block *block = bridge->block ? Win16GlobalBlock(bridge->block) : nullptr;
        if (!block)
            return ~0u;
        bridge->selector = block->selector;
    }
    const unsigned info16 = Win16Linear(bridge->selector, 0);
    if (bridge->word)
        Win16MmioInfoOut(bridge->word, info, info16);
    else
    {
        // During mmioOpen the file has no handle and no buffer of this side.
        unsigned char out[Info16Bytes] = {};
        Store(info16, out, sizeof out);
        Write32(info16 + 0x00, Read32(info + Flags));
        Write32(info16 + 0x04, Read32(info + IoProcCode));
        Write32(info16 + 0x08, bridge->procedure);
        Win16Word(info16 + 0x0e, machine.task);
        Write32(info16 + 0x10, Read32(info + BufferSize));
        Write32(info16 + 0x24, Read32(info + BufferOffset));
        Write32(info16 + 0x28, Read32(info + DiskOffset));
        for (unsigned at = 0; at < 20; at += 4)
            Write32(info16 + 0x2c + at, Read32(info + Info0 + at));
    }
    // The buffer of MMIOM_READ, MMIOM_WRITE and MMIOM_WRITEFLUSH, the names
    // of MMIOM_OPEN and MMIOM_RENAME behind selectors of their own.
    unsigned made[2] = {};
    const auto far = [&](unsigned flat, unsigned bytes, unsigned index) -> unsigned {
        if (!flat)
            return 0;
        made[index] = Win16Segment(flat, bytes ? bytes - 1 : 0, false, false);
        return made[index] << 16;
    };
    if (message == 0 || message == 1 || message == 5)
        first = far(first, second, 0);
    else if (message == 3)
        first = far(first, first ? (unsigned)strlen(ReadString(first)) + 1 : 0, 0);
    else if (message == 6)
    {
        first = far(first, first ? (unsigned)strlen(ReadString(first)) + 1 : 0, 0);
        second = far(second, second ? (unsigned)strlen(ReadString(second)) + 1 : 0, 1);
    }
    const unsigned push[] = {bridge->selector, 0, message & 0xffff, first >> 16, first & 0xffff, second >> 16,
                             second & 0xffff};
    bool returned = false;
    const unsigned result = Win16HostedCall(bridge->procedure, push, 7, 0, nullptr, &returned);
    for (const unsigned selector : made)
        if (selector)
            Win16FreeSelector(selector);
    Write32(info + ErrorRet, Win16Word(info16 + 0x0c));
    Write32(info + DiskOffset, Read32(info16 + 0x28));
    for (unsigned at = 0; at < 12; at += 4)
        Write32(info + Info0 + at, Read32(info16 + 0x2c + at));
    return returned ? result : ~0u;
}

void Application::Win16FreeMmio()
{
    if (!win16.state)
        return;
    for (auto &mapping : win16.state->mmio_buffers)
    {
        if (mapping.own && mapping.selector)
            Win16FreeSelector(mapping.selector);
        mapping = Win16Machine::MmioBuffer{};
    }
    for (auto &bridge : win16.state->mmio_bridges)
        bridge = Win16Machine::MmioBridge{};
    for (auto &procedure : win16.state->mmio_procedures)
        procedure = Win16Machine::MmioProcedure{};
}

unsigned Application::Win16MmioNative(unsigned handle)
{
    return handle && handle <= sizeof win16_mmio / sizeof win16_mmio[0] ? win16_mmio[handle - 1] : 0;
}

bool Application::Win16MmioCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    result = 0;
    switch (ordinal)
    {
    case 1210: // mmioOpen(szFilename, lpmmioinfo, dwOpenFlags)
    {
        words = 6;
        const unsigned name = frame.Pointer(4), info16 = frame.Pointer(2), flags = frame.Long(0);
        unsigned slot = 0;
        for (unsigned i = 0; i < sizeof win16_mmio / sizeof win16_mmio[0]; ++i)
            if (!win16_mmio[i])
            {
                slot = i + 1;
                break;
            }
        if (!slot)
        {
            Fail("The 16-bit mmio handle table is full (32 files)");
            return false;
        }
        auto &machine = *win16.state;
        // The IO procedure of this side the file goes to: the caller's
        // pIOProc, or the one installed for fccIOProc or for the extension
        // in front of a '+' in the name, as the native mmio finds its own.
        unsigned procedure16 = info16 ? Read32(info16 + 8) : 0, fcc = info16 ? Read32(info16 + 4) : 0;
        if (!procedure16 && !fcc && name)
        {
            const char *text = ReadString(name);
            const char *plus = strrchr(text, '+');
            if (plus)
            {
                const char *dot = plus;
                while (dot > text && *dot != '.' && *dot != ':' && *dot != '\\')
                    --dot;
                if (*dot == '.')
                {
                    char code[5] = {' ', ' ', ' ', ' ', 0};
                    for (unsigned i = 0; i < 4 && dot + 1 + i < plus; ++i)
                        code[i] = (char)toupper((unsigned char)dot[1 + i]);
                    memcpy(&fcc, code, 4);
                }
            }
        }
        if (!procedure16 && fcc)
            for (const auto &entry : machine.mmio_procedures)
                if (entry.fcc == fcc && entry.procedure)
                {
                    procedure16 = entry.procedure;
                    break;
                }
        unsigned info = 0;
        if (info16 || procedure16)
        {
            info = Allocate(0x48);
            if (!info)
                return true;
            unsigned char zero[0x48] = {};
            Store(info, zero, sizeof zero);
        }
        unsigned buffer = 0;
        if (info16)
        {
            Write32(info + 0x00, Read32(info16 + 0x00));             // dwFlags
            Write32(info + 0x04, Read32(info16 + 0x04));             // fccIOProc
            Write32(info + 0x10, Win16Word(info16 + 0x0e));          // htask
            Write32(info + 0x14, Read32(info16 + 0x10));             // cchBuffer
            buffer = Read32(info16 + 0x14);
            Write32(info + 0x18, buffer >> 16 ? selectors.Linear(buffer) : 0); // pchBuffer
            for (unsigned k = 0; k < 3; ++k)
                Write32(info + 0x30 + k * 4, Read32(info16 + 0x2c + k * 4)); // adwInfo
        }
        if (procedure16)
        {
            if (!machine.mmio_bridge_gate)
                machine.mmio_bridge_gate = NewImport("WINMM.DLL", "__NEO98_Win16MmioIoProc", 4);
            Write32(info + 0x04, fcc);
            Write32(info + 0x08, machine.mmio_bridge_gate);
            machine.mmio_opening = procedure16;
        }
        const unsigned open[] = {name, info, flags};
        const unsigned native = Api("mmioOpenA", open);
        machine.mmio_opening = 0;
        if (info)
        {
            if (info16)
                Win16Word(info16 + 0x0c, Read32(info + 0x0c) & 0xffff); // wErrorRet
            Free(info);
        }
        // MMIO_PARSE and MMIO_EXIST answer TRUE instead of a handle.
        if (flags & 0x4100)
        {
            result = native;
            return true;
        }
        if (!native)
            return true;
        win16_mmio[slot - 1] = native;
        auto &mapping = machine.mmio_buffers[slot - 1];
        if (mapping.own && mapping.selector)
            Win16FreeSelector(mapping.selector);
        mapping = Win16Machine::MmioBuffer{};
        if (buffer >> 16)
        {
            mapping.given_flat = selectors.Linear(buffer);
            mapping.given_far = buffer;
        }
        for (auto &bridge : machine.mmio_bridges)
            if (bridge.native == native)
                bridge.word = slot;
        if (info16)
            Win16Word(info16 + 0x40, slot);
        result = slot;
        return true;
    }
    case 1211: // mmioClose(hmmio, wFlags)
    {
        words = 2;
        const unsigned handle = frame.Word(1), native = Win16MmioNative(handle);
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned close[] = {native, frame.Word(0)};
        result = Api("mmioClose", close);
        win16_mmio[handle - 1] = 0;
        auto &mapping = win16.state->mmio_buffers[handle - 1];
        if (mapping.own && mapping.selector)
            Win16FreeSelector(mapping.selector);
        mapping = Win16Machine::MmioBuffer{};
        for (auto &bridge : win16.state->mmio_bridges)
            if (bridge.native == native)
            {
                if (bridge.block)
                    Win16GlobalFree(bridge.block);
                bridge = Win16Machine::MmioBridge{};
            }
        return true;
    }
    case 1212: // mmioRead(hmmio, pch, cch)
    case 1213: // mmioWrite(hmmio, pch, cch)
    {
        words = 5;
        const unsigned native = Win16MmioNative(frame.Word(4));
        if (!native)
        {
            result = ~0u;
            return true;
        }
        const unsigned far = frame.Long(2);
        const unsigned io[] = {native, far >> 16 ? selectors.Linear(far) : 0, frame.Long(0)};
        result = Api(ordinal == 1212 ? "mmioRead" : "mmioWrite", io);
        return true;
    }
    case 1214: // mmioSeek(hmmio, lOffset, iOrigin)
    {
        words = 4;
        const unsigned native = Win16MmioNative(frame.Word(3));
        if (!native)
        {
            result = ~0u;
            return true;
        }
        const unsigned seek[] = {native, frame.Long(1), (unsigned)(int)(short)frame.Word(0)};
        result = Api("mmioSeek", seek);
        return true;
    }
    case 1223: // mmioDescend(hmmio, lpck, lpckParent, wFlags)
    {
        words = 6;
        const unsigned native = Win16MmioNative(frame.Word(5));
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned descend[] = {native, frame.Pointer(3), frame.Pointer(1), frame.Word(0)};
        result = Api("mmioDescend", descend);
        return true;
    }
    case 1224: // mmioAscend(hmmio, lpck, wFlags)
    {
        words = 4;
        const unsigned native = Win16MmioNative(frame.Word(3));
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned ascend[] = {native, frame.Pointer(1), frame.Word(0)};
        result = Api("mmioAscend", ascend);
        return true;
    }
    case 1215: // mmioGetInfo(hmmio, lpmmioinfo, wFlags)
    case 1216: // mmioSetInfo(hmmio, lpmmioinfo, wFlags)
    case 1219: // mmioAdvance(hmmio, lpmmioinfo, wFlags)
    {
        words = 4;
        const unsigned handle = frame.Word(3), native = Win16MmioNative(handle);
        const unsigned info16 = frame.Pointer(1), flags = frame.Word(0);
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        if (ordinal == 1219 && !info16)
        {
            const unsigned advance[] = {native, 0, flags};
            result = Api("mmioAdvance", advance);
            return true;
        }
        if (!info16 || !virtual_memory.Access(info16, Info16Bytes, ordinal != 1216))
        {
            result = InvalidParameter;
            return true;
        }
        const unsigned scratch = Win16Scratch();
        if (!scratch)
            return false;
        const unsigned get[] = {native, scratch, 0};
        result = Api("mmioGetInfo", get);
        if (result)
            return true;
        if (ordinal == 1215)
        {
            Win16MmioInfoOut(handle, scratch, info16);
            return true;
        }
        Win16MmioInfoIn(handle, info16, scratch);
        const unsigned call[] = {native, scratch, flags};
        result = Api(ordinal == 1216 ? "mmioSetInfo" : "mmioAdvance", call);
        if (ordinal == 1219)
            Win16MmioInfoOut(handle, scratch, info16);
        return true;
    }
    case 1217: // mmioSetBuffer(hmmio, pchBuffer, cchBuffer, wFlags)
    {
        words = 6;
        const unsigned handle = frame.Word(5), native = Win16MmioNative(handle);
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned far = frame.Long(3), flat = frame.Pointer(3);
        if (far >> 16)
        {
            auto &mapping = win16.state->mmio_buffers[handle - 1];
            mapping.given_flat = flat;
            mapping.given_far = far;
        }
        const unsigned set[] = {native, flat, frame.Long(1), frame.Word(0)};
        result = Api("mmioSetBuffer", set);
        return true;
    }
    case 1218: // mmioFlush(hmmio, wFlags)
    {
        words = 2;
        const unsigned native = Win16MmioNative(frame.Word(1));
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned flush[] = {native, frame.Word(0)};
        result = Api("mmioFlush", flush);
        return true;
    }
    case 1220: // mmioStringToFOURCC(sz, wFlags): four characters, blanks
               // past the end; MMIO_TOUPPER makes a character from 80h up
               // zero (measured: "a\xe4b" gives 'A', 0, 'B', ' '), the
               // others upper case.
    {
        words = 3;
        const unsigned text = frame.Pointer(1), flags = frame.Word(0);
        if (!text)
            return true;
        unsigned value = 0;
        bool ended = false;
        for (unsigned i = 0; i < 4; ++i)
        {
            unsigned char ch = 0x20;
            if (!ended)
            {
                Read(text + i, &ch, 1);
                if (!ch)
                {
                    ended = true;
                    ch = 0x20;
                }
                else if (flags & 0x10)
                    ch = ch >= 0x80 ? 0 : (unsigned char)toupper(ch);
            }
            value |= unsigned(ch) << (8 * i);
        }
        result = value;
        return true;
    }
    case 1221: // mmioInstallIOProc(fccIOProc, pIOProc, dwFlags): the list of
               // this side, the native one for the built-in procedures.
    {
        words = 6;
        auto &list = win16.state->mmio_procedures;
        const unsigned fcc = frame.Long(4), procedure = frame.Long(2), flags = frame.Long(0);
        if ((flags & 0xeff8ffffu) || !fcc)
            return true;
        if (flags & 0x10000) // MMIO_INSTALLPROC
        {
            if (!procedure || Win16CallbackCheck(3, procedure))
                return true;
            if (list[Win16Machine::MmioProcedures - 1].procedure)
            {
                Fail("mmioInstallIOProc: the IO procedure list of the 16-bit side is full");
                return false;
            }
            for (unsigned i = Win16Machine::MmioProcedures - 1; i > 0; --i)
                list[i] = list[i - 1];
            list[0] = {fcc, procedure};
            result = procedure;
            return true;
        }
        if (procedure)
            return true;
        if (flags & 0x20000) // MMIO_REMOVEPROC
        {
            for (unsigned i = 0; i < Win16Machine::MmioProcedures; ++i)
                if (list[i].procedure && list[i].fcc == fcc)
                {
                    result = list[i].procedure;
                    for (unsigned j = i; j + 1 < Win16Machine::MmioProcedures; ++j)
                        list[j] = list[j + 1];
                    list[Win16Machine::MmioProcedures - 1] = {};
                    return true;
                }
            return true;
        }
        if (flags & 0x40000) // MMIO_FINDPROC
        {
            for (const auto &entry : list)
                if (entry.procedure && entry.fcc == fcc)
                {
                    result = entry.procedure;
                    return true;
                }
            const unsigned find[] = {fcc, 0, flags};
            result = Api("mmioInstallIOProcA", find);
        }
        return true;
    }
    case 1222: // mmioSendMessage(hmmio, wMsg, lParam1, lParam2)
    {
        words = 6;
        const unsigned native = Win16MmioNative(frame.Word(5));
        const unsigned message = frame.Word(4);
        // MMSYSTEM hands the IO procedure only the messages from 8000h up and
        // answers zero to every other (measured: MMIOM_USER and MMIOM_SEEK
        // answer 0).
        if (!native || message < 0x8000)
            return true;
        unsigned first = frame.Long(2), second = frame.Long(0);
        // The pointers of the messages the native procedures read.
        if (message == 0 || message == 1 || message == 3 || message == 5 || message == 6)
            first = frame.Pointer(2);
        if (message == 6)
            second = frame.Pointer(0);
        const unsigned send[] = {native, message, first, second};
        result = Api("mmioSendMessage", send);
        return true;
    }
    case 1225: // mmioCreateChunk(hmmio, lpck, wFlags): MMCKINFO is the same
    {
        words = 4;
        const unsigned native = Win16MmioNative(frame.Word(3));
        if (!native)
        {
            result = InvalidHandle;
            return true;
        }
        const unsigned create[] = {native, frame.Pointer(1), frame.Word(0)};
        result = Api("mmioCreateChunk", create);
        return true;
    }
    case 1226: // mmioRename(szFilename, szNewFilename, lpmmioinfo, dwFlags)
    {
        words = 8;
        const unsigned info16 = frame.Pointer(2);
        unsigned info = 0;
        if (info16)
        {
            info = Allocate(0x48);
            if (!info)
            {
                result = 0x102;
                return true;
            }
            unsigned char zero[0x48] = {};
            Store(info, zero, sizeof zero);
            Write32(info + 0x04, Read32(info16 + 0x04));
        }
        const unsigned rename[] = {frame.Pointer(6), frame.Pointer(4), info, frame.Long(0)};
        result = Api("mmioRenameA", rename);
        // The DOS procedure of the 16-bit side answers the error of DOS: a
        // file that is not there is 2 (measured), not MMIOERR_FILENOTFOUND.
        if (result == 0x101)
            result = 2;
        if (info)
            Free(info);
        return true;
    }
    default:
        break;
    }
    (void)InvalidParameter;
    return false;
}
} // namespace X86
