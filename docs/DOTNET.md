# .NET programs

Programs for the .NET Framework run with Microsoft's own runtime, installed
on the Windows 98 drive as on a PC. Neo98 has no code of the framework and
brings none. Tested are the versions 2.0 (2.0.50727.42), the last one but its
service packs that Windows 98 can have, and 1.1 (1.1.4322.573) beside it.

## Installing it

`dotnetfx.exe` of version 2.0 wants two things a Windows 98 SE from the CD
does not have, on a PC as in Neo98:

- Internet Explorer 5.01 or newer (the CD has 5.00);
- Windows Installer 2.0 for Windows 95, 98 and ME (`InstMsiA.exe`).

Setup then runs as it does in Windows 98. It puts `NDPHLPR.VXD` into
`C:\WINDOWS\SYSTEM`; without that file no .NET program starts.

## NDPHLPR.VXD

Windows 98 cannot always tell the registers of a stopped thread: it may
stand in an interrupt or in 16-bit code. The runtime needs them for every
collection of garbage and for `Thread.Abort`, and asks this VxD instead of
`GetThreadContext`. `src/x86_ndphlpr.cpp` answers for it. Read in the code of
the VxD (4.10.1998, 6178 bytes) and of `MSCORWKS.DLL`:

| Code | In, out | What it does |
| --- | --- | --- |
| 86427531h | 4 bytes (the process ID), 4 bytes | the version, 40h; it counts no bytes as returned |
| 86421357h | one buffer of D8h bytes or more: the VxD's own field at 4, the thread ID at 8, a `CONTEXT` at 0Ch | the registers of the thread; CCh bytes returned |
| 8642135Ah | the same buffer | sets them |

A size or a pointer that does not fit, another code, and a thread that has
ended answer error 87. Error 4647h is the VxD's own: the thread stands where
its registers are not those of the program, and the runtime lets it go on and
asks again.

The runtime sets bits in `ContextFlags` that `GetThreadContext` refuses
(40010007h, 4001003Fh). VWIN32 looks at five of them: control, integer,
segments, x87 and debug registers.

## What else the runtime leans on

- **A signal ends the waits for its object at once** (`SatisfyWaits`,
  `src/x86_multiwait.cpp`). The end of a collection is a `SetEvent`, and the
  next one begins with a `ResetEvent`. In between no other thread may have
  run. The services of VWIN32 behind `SetEvent`, `PulseEvent`,
  `ReleaseSemaphore` and `ReleaseMutex` go through the waiting threads, the
  highest priority first, then the one that has waited longest, and give each
  what it waited for.
- **The turn of a thread ends where its time or its blocks are used up**
  (`Slice`, `src/x86_app.cpp`), not at its next call of the system. A thread
  that allocates calls only while it collects, with the locks of the heap
  held; the others never found them open. On a Mac 200 collections against
  seven threads took up to 17 seconds this way, and take 0.1 now.
- **An exception handler may go on with every register**, those of the x87
  and the debug registers too (`ContinueContext`, `src/x86_exceptions.inc`).
  A thread stopped in managed code is sent on this way.
- **SGDT** answers on processors that forbid it to programs (UMIP). The
  thread pool tells the processors of a PC apart by what it stores.

## Tests

`tools/test_ndphlpr_host.py` and `tools/test_thread_wake_host.py` need no
.NET. `tools/test_dotnet_host.py` needs a drive with the framework: its C#
compiler makes two programs in the guest, one for the threads (200
collections against seven threads, `Thread.Abort`, the thread pool, faults)
and one with a window of Windows Forms.

Version 1.1 was tried by hand: a program made by its own compiler, with 100
collections, `Thread.Abort`, the thread pool and a window. Not tested: version
1.0 and ASP.NET.
