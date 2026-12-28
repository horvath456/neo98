// SPDX-License-Identifier: GPL-2.0-or-later
// NDPHLPR.VXD, the helper of the .NET Framework 1.x and 2.0 on Windows 95 to
// ME. Setup puts it into the system folder. The runtime opens
// \\.\NDPHLPR.VXD when it starts and ends with E_FAIL when that fails.
//
// The runtime stops the other threads of its program for a garbage collection
// and for Thread.Abort, reads their registers, and sends a thread that runs
// managed code elsewhere by changing them. GetThreadContext of Windows 98 may
// answer the registers of a thread in the middle of an interrupt or of 16-bit
// code; the VxD says when that is so, and the runtime lets the thread go on
// and tries again.
//
// DeviceIoControl, read in the code of the VxD that comes with .NET 2.0
// (4.10.1998, 6178 bytes) and of the runtime, which calls it:
//   86427531h  4 bytes in (GetCurrentProcessId, from which the VxD learns how
//              thread IDs name threads), 4 bytes out: 40h, the version;
//   86421357h  the registers of a thread: one buffer for in and out, of D8h
//              bytes or more, whose ID and CONTEXT lie at 8 and at 0Ch;
//   8642135ah  sets them, with the same buffer.
// The DWORD at 4 is the VxD's own: the thread for which a change waits until
// it leaves the interrupt it is in. A stopped thread of Neo98 is in none, so
// every change is made at once.
//
// What does not fit answers ERROR_INVALID_PARAMETER, and so does a thread
// that has ended. The runtime sets bits in ContextFlags that GetThreadContext
// refuses (4001003Fh); VWIN32, which does the work, looks at five of them.
#include "x86_app.h"
namespace X86
{
namespace
{
constexpr unsigned NdphlprVersion = 0x40, NdphlprBuffer = 0xd8, NdphlprContext = 0xcc;
constexpr unsigned NdphlprTryAgain = 0x4647; // the VxD's own error
}

bool Application::NdphlprVxdOpen()
{
    unsigned handle = 0, status = 0;
    if (files.Open("C:\\WINDOWS\\SYSTEM\\NDPHLPR.VXD", 1, 1, 3, 0, handle, status)) return false;
    files.Close(handle);
    return true;
}

unsigned Application::NdphlprVxdControl(const unsigned *a)
{
    // a: handle, code, in, in bytes, out, out bytes, returned, overlapped
    constexpr unsigned Invalid = 87;
    const unsigned in = a[2], in_bytes = a[3], out = a[4], out_bytes = a[5], returned = a[6];
    switch (a[1])
    {
    case 0: // DIOC_OPEN
    case ~0u:
        return 0;
    case 0x86427531:
        if (in_bytes != 4 || out_bytes != 4 || !virtual_memory.Access(out, 4, true)) return Invalid;
        Write32(out, NdphlprVersion);
        return virtual_memory.Access(in, 4, false) ? 0 : Invalid;
    case 0x86421357:
    case 0x8642135a:
    {
        const bool set = a[1] == 0x8642135a;
        if (in_bytes < NdphlprBuffer || !virtual_memory.Access(in, NdphlprBuffer, true) ||
            !virtual_memory.Access(returned, 4, true) || (!set && (out != in || out_bytes < NdphlprBuffer)))
            return Invalid;
        const unsigned id = Read32(in + 8), context = in + 0xc, flags = Read32(context);
        unsigned index = 0;
        while (index < ThreadCapacity && (threads[index].id != id || threads[index].done)) ++index;
        if (!id || index == ThreadCapacity) return Invalid;
        if (const unsigned error = ThreadContext(index, context, flags, set)) return error;
        if (set)
        {
            Write32(in + 4, 0);
            return 0;
        }
        // Registers of 16-bit code or of the virtual 8086 mode are not those
        // of the program: its own code runs in the segment of the caller.
        unsigned code = 0;
        cpu->Get(Reg::Cs, code);
        if ((flags & 1) && ((Read32(context + 0xbc) ^ code) & 0xffff || Read32(context + 0xc0) & 0x20000))
            return NdphlprTryAgain;
        Write32(returned, NdphlprContext);
        return 0;
    }
    default:
        return Invalid;
    }
}
}
