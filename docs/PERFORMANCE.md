# Performance where a user waits

How long the everyday actions take in Neo98, where the processor time goes,
and what was done about it. The first start after setup has a page of its
own (docs/FIRST-START.md).

## How it is measured

`tools/action_times.py` starts the shell in `neo98-host` on a copy of the
kept first logon (`tools/first_logon.py`) and plays a script of input steps,
as the tests do (`NEO98_HOST_INPUT`). Every action stands between two quiet
points of the machine (an `idle=` step: no thread of any process runnable for
300 ms):

- **wall**: from the input to the moment the machine went quiet, the quiet
  interval not counted. The host composes the screen at 60 frames a second,
  so the grain is about 16 ms.
- **processor**: the processor time of the host process, all its threads,
  over the same interval (`/proc/PID/task/*/schedstat`). It includes the
  300 ms of quiet at the end, in which the host costs what it costs at rest
  (below): about 0.05 s of every figure.

Each action runs three times in a session (the first time a program starts
in the session it maps its modules for the first time, the later times they
come again); two sessions each, the program before and after taking turns.
The medians are in the table, with the smallest and largest of the six.
Typing goes 50 characters at a time, as a fast hand types ahead (the whole
text in one step is 2,000 input packets at once); the 20 ms the script
waits after each 50 are not counted.

    build/analysis-venv/bin/python tools/action_times.py [--rounds 3] [--sessions 2] [--binary HOST]

The numbers below are from a Linux x64 PC (16 cores, AMD), with the dummy
video driver of SDL, on a machine that ran other work at the same time;
single runs vary by a factor of two or three, the medians much less.

## The everyday actions

Before: `neo98-host` of the main branch (with the message wait that ends for
a queue event of a foreground change, without which the machine never got
quiet after the Start menu opened). After: with the coarse clock of the
turns and the 16-bit gates as jumps (below). Seconds.

| Action | wall before | wall after | processor before | processor after |
| --- | ---: | ---: | ---: | ---: |
| Start menu (click on Start) | 0.02 | 0.02 | 0.07 | 0.07 |
| Start menu > Programs (key P) | 0.02 | 0.01 | 0.08 | 0.07 |
| start Notepad | 0.06 | 0.06 | 0.12 | 0.11 |
| Notepad: open the File menu (Alt+F) | 0.15 | 0.16 | 0.23 | 0.22 |
| Notepad: the Open dialog (File > Open) | 0.40 (0.03-0.68) | 0.19 (0.13-1.18) | 0.18 | 0.12 |
| Notepad: type 1000 characters | 0.17 | 0.07 | 0.27 | 0.25 |
| start WordPad | 0.10 | 0.09 | 0.16 | 0.16 |
| start Paint | 0.11 | 0.11 | 0.18 | 0.17 |
| Explorer: open C:\WINDOWS (264 entries) | 0.40 (0.21-0.83) | 0.19 (0.17-0.28) | 0.29 | 0.25 |
| Explorer: open C:\WINDOWS\SYSTEM (930 entries) | 0.16 | 0.15 | 0.22 | 0.20 |
| Explorer: View > Large Icons there | 0.09 | 0.07 | 0.15 | 0.13 |
| Explorer: View > Details there | 0.02 | 0.02 | 0.08 | 0.07 |
| Explorer: scroll 10 pages (Page Down) | 0.13 | 0.11 | 0.19 | 0.17 |
| Explorer: close the folder | 0.02 | 0.02 | 0.07 | 0.07 |
| Control Panel | 0.21 | 0.19 | 0.29 | 0.25 |
| Display Properties (Start > Run, `control desk.cpl`, Enter) | 0.11 | 0.10 | 0.18 | 0.17 |
| the desktop at rest, per second | | | 0.15 | 0.16 |

Every action is done in a fifth of a second or less but the Open dialog and
the folder of 264 entries, whose medians halved; the rest moved by a frame
or two, within the noise of a shared machine. The processor time went down
by 5 to 15 per cent for the actions that make many calls (Explorer, the
Control Panel, the Open dialog).

## The first logon

The first logon of setup's drive (`tools/first_logon.py`'s recipe: the
RunOnce jobs, SETUPX through RUNDLL, the taskbar, 20 seconds of the desktop),
processor time of the host, user and system:

| | processor | signals of the host | gates through the bridge |
| --- | ---: | ---: | ---: |
| before | 10.9 s (10.6-11.2) | 97,300 | 1.44 million |
| coarse clock of the turns | 10.2 s (9.6-10.6) | 97,300 | 1.44 million |
| and 16-bit gates as jumps | 9.8 s (9.5-10.3) | 2,980 | 1.53 million |

The files of drive C: and the registry it leaves are the same in all three.

## Where the time goes

A sampling profile of the host while Explorer opens C:\WINDOWS and
C:\WINDOWS\SYSTEM, changes the view twice, and the Control Panel, Notepad and
WordPad open and close (after the changes): half of the time the host sleeps
between frames; of the other half

- 38 per cent serve API calls of the programs (`Dispatch`), window
  procedures and messages most of it;
- 20 per cent are the scheduler's look at every thread of every process
  (`Runnable`, from `AnyRunnable` and `SystemRunnable` at every frame and every
  wait): `PendingControlPaint` and `PendingOwnerBars` walk all 1,022 window
  slots for each thread that waits for messages, and the owner-drawn menu
  bars (`OwnerBarDue`) are the largest part of it. At rest this walk is half
  of the host's processor time (0.15 s per second above);
- 10 per cent are program starts: loading and binding modules
  (`LoadModule`, `BindImports`, `CreateModuleHeader`).

Before the changes the host's clock was a further 9 per cent of the busy
time: 3 per cent of all samples were `clock_gettime` system calls, nine
tenths of them for the turns of the threads.

## What was done

- **The turns read the coarse clock** (`Application::TurnNow`,
  `src/x86_threads.cpp`). Every API call measured the 4 ms turn of its
  thread with the clock of the machine. On Linux x64 the processor traps
  RDTSC while a guest runs on the thread, so the vDSO cannot read the TSC,
  and each reading was a system call. The turns read
  `CLOCK_MONOTONIC_COARSE` now, which the vDSO serves from its data page;
  `clock_gettime` of the host (`tools/host_native_cpu.cpp`) lets the coarse
  clocks through to the vDSO while the TSC is trapped. No program sees this
  clock: GetTickCount, timeGetTime, QueryPerformanceCounter, the times of
  messages and RDTSC read the clock of the machine as before.
- **The gates of 16-bit code are a far jump into the host** after their
  first call (`LearnGate16`, `tools/host_direct_cpu.inc`, and the stubs of
  `tools/direct_bridge.S`). They were the fault of a HLT and a signal of the
  host each. A far call cannot replace the HLT for 16-bit code: into a 64-bit
  code segment the processor pushes through ESP as a linear address, not
  through SS:SP. A jump pushes nothing; each gate slot has a stub of its
  own in the bridge, which names the slot.
- **A full input queue drops the keys on top** instead of ending the
  program (`EnqueueInput`, `src/x86_app.cpp`): 128 keys typed ahead of a busy
  program ended it before.

## How to look further

`perf` needs `kernel.perf_event_paranoid` below 3. Without it, a small
ptrace sampler does: it starts the host as its child, interrupts the main
thread every millisecond (`PTRACE_INTERRUPT`), reads RIP, the system call
it stands in, and the chain of frame pointers (the fast builds keep them),
and symbolizes against `/proc/PID/maps` with `llvm-symbolizer`. It slows a
guest that faults a lot, since every signal of the host is a stop of the
tracer. `NEO98_NATIVE_STATS=1` makes the Linux x64 host write the entries
into the guest, the gates through the bridge and the signals of each
process when it ends; `NEO98_RENDER_PROFILE=1` the times of the changes of
the processor's state. A counter of calls in the host is for a build made
for it alone: every object of static storage in `src/` is part of a saved
state.
