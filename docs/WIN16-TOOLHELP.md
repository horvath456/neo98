# TOOLHELP for 16-bit programs

TOOLHELP.DLL is the 16-bit library through which a program looks into
KERNEL: its tasks, modules, global and local heaps, classes, stacks and
memory, and the notifications of task and module events and of faults. Its
16-bit side is the port's own (`src/win16_toolhelp.cpp`); every entry of
TOOLHELP.DLL is carried. The answers are measured in Windows 98 SE
(`tools/test_windows_entries3_host.py`, `tools/test_windows_entries4_host.py`)
and follow the code of TOOLHELP.DLL.

## The registrations

NotifyRegister, NotifyUnregister, InterruptRegister and InterruptUnregister
keep one record per task, as TOOLHELP does: a second registration of the
same task answers FALSE, a task of zero is the current one, and Unregister
answers whether it found one. A task that ends through INT 21h function 4Ch
first calls its NFY_EXITTASK procedures; a fault calls the first interrupt
procedure, which handles it or passes it to the next one.

## The task list

TaskFirst, TaskNext and TaskFindHandle (ordinals 63, 64 and 65) fill a
TASKENTRY of 28h bytes: the task, its parent, the instance, the module,
SS:SP of the task database, the three stack words of the data segment, the
events, the queue, the module name (nine characters and a zero), the place
of the program segment prefix (100h, where Windows keeps it in the task
database) and the next task. A dwSize of another value is refused with
FALSE, as by TOOLHELP; TaskNext takes the task to go on with from hNext.

Windows walks KERNEL's chain of task databases, which holds every task of
the session (measured in Windows 98 SE: "Systray Taskmon Welcome Gaps32
Explorer Spool32 Mstask Mprexe MSGSRV32 KERNEL32 GAPS16"): a Win32 process
under the name of its file with only the first letter a capital, KERNEL32,
the 16-bit programs under their module names. Here every program is a
process: the list holds the Win32 processes of the session, the newest
first, then KERNEL32, the 16-bit programs of other processes and the task of
this process. Only that task has a task database and a stack to show; the
others carry a word of their own process as hTask (8006h and up), which
TaskNext and TaskFindHandle know and which `GetWindowTask` answers for the
process's windows (a window of this process answers the task
`GetCurrentTask` does). The task of a Win32 process names as hModule the
module word its instance stands for (measured: `TaskFindHandle` of
Notepad's task, which a 16-bit program started, has the module `WinExec`
answered, PROGRAM-START-ERRORS.md). Measured with `tools/task_list_win16_fixture.asm` on
Windows 95 OSR2 and Windows 98 SE, the walk finds the program's task with
its instance, its module handle and its module name, TaskFindHandle with
GetCurrentTask gives the same entry, and a TASKENTRY of 39 bytes is refused
(`tools/test_task_list_host.py`).

## The module list

ModuleFirst, ModuleNext, ModuleFindName and ModuleFindHandle (59 to 62)
fill a MODULEENTRY of 114h bytes: the name at 4, hModule at 0Eh, the use
count at 10h, the file at 12h and the place of the next at 112h. Windows
walks KERNEL's chain of module databases: the modules it loaded when it
started first (KERNEL, SYSTEM, KEYBOARD, MOUSE, DISPLAY, DIBENG, SOUND,
COMM, GDI, the fonts, USER, ...), then those the programs loaded, 35 in the
measured session, the program and TOOLHELP the last. Here the modules of
Windows are those of our side the port stands in for, with the files they
stand for (KERNEL is KRNL386.EXE, SOUND MMSOUND.DRV, DISPLAY the driver of
the display adapter), then the modules this process loaded, then the
modules of our side they import (TOOLHELP after the program).
ModuleFindName and ModuleFindHandle walk the list in the entry, which holds
the last module when none is found.

The modules of the 16-bit programs of other processes follow those of this
process, under handles of this process that name their files, with the
modules of our side they import. `ModuleFindHandle` of the word of a
32-bit program's module (what `WinExec` answers for it) gives the module,
which the walk does not list: NOTEPAD with a use count of 1 and its file
(measured).

MSINFO32's "16-bit Modules Loaded" (MSISYS.OCX, through KERNEL32's ordinals
35 to 37 and `QT_Thunk`) walks ModuleFirst and ModuleNext, asks
`GetCodeInfo` for segment 1 of each module and `GetExpWinVer`, and lists a
module only when the `SEGINFO` has a handle; then it reads the version of
each file. Windows 98 SE listed 26 modules (KERNEL with 4.3, the drivers,
GDI, USER, MMSYSTEM, SHELL, COMMCTRL, COMMDLG, the program and TOOLHELP;
the fonts, which have no segment, not). A module of our side answered
`GetCodeInfo` without a handle and the section stayed empty; it answers its
own handle now, and the section lists the modules
(`tools/test_msinfo_export_host.py`, `tools/test_windows_entries4_host.py`).

## The global heap

GlobalFirst, GlobalNext, GlobalEntryHandle and GlobalEntryModule (51, 52,
54, 55) fill a GLOBALENTRY of 24h bytes. Windows walks KRNL386's arenas,
every block of the session (573 in the measured one, from its sentinel).
The heap here is the blocks of the task and its modules: the flat address,
the size, the handle, the lock counts, the owner (the module, or the task's
PDB) and the type (GT_DGROUP for a module's automatic data segment,
GT_CODE or GT_DATA with the segment number for its other segments,
GT_UNKNOWN for a block of GlobalAlloc). GLOBAL_LRU asks for the
discardable blocks, GLOBAL_FREE for free ones, of which this heap keeps
none. GlobalHandleToSel (50), GlobalInfo (53, the number of blocks),
SystemHeapInfo (71, the free shares of USER's and GDI's heaps as
`GetFreeSystemResources` answers them) and MemManInfo (72, from
`GlobalMemoryStatus`, pages of 4 KB) answer as TOOLHELP does
(`tools/test_windows_entries3_host.py`).

## The local heap

LocalInfo, LocalFirst and LocalNext (56 to 58) walk the heap of a data
segment as TOOLHELP walks KRNL386's: the word at 6 places the heap's header
('LH' at 28h of it, the count of arenas at 4, the first at 6), and each
arena is the place of the one before with two flag bits and the place of the
next. LOCALINFO (6 bytes) counts the arenas, the last one too; a
LOCALENTRY (16h bytes) is the handle (the address of a fixed block, the
handle of a moveable one, none of a free one), the address and size of the
bytes, LF_FIXED 1, LF_FREE 2 or LF_MOVEABLE 4, the lock count of a moveable
block, LT_FREE FFh for a free one, the heap and the next arena. LocalNext
answers FALSE for the last arena, whose next is itself. The heap of
Neo98's programs is KRNL386's, so the walk of a program's data segment
gives the places Windows gives (measured: six arenas from 3824h, the fixed
block of ten bytes at 3860h with 0Ch, the moveable of twenty at 38FAh with
1Ah and one lock, the free rest). USER and GDI have no local heap here
(LocalInfo of USER's handle answers FALSE; Windows TRUE). Local32Info,
Local32First and Local32Next (84 to 86) walk the 32-bit heaps of
KERNEL's Local32Init, which USER and GDI keep on the 32-bit side here:
none is found.

## Stack traces

StackTraceCSIPFirst (67) starts at the CS:IP and BP given, StackTraceFirst
(66) at the frame a task database keeps at its SS:SP (BP at 10h, IP at 12h
and CS at 14h of it), StackTraceNext (68) goes to the BP the frame saved: an
odd BP is a far frame (FRAME_FAR 0), as is a frame whose third word is a
code selector the IP fits in, otherwise a near one (FRAME_NEAR 1); the walk
ends at a BP not above the last one or outside the stack of the segment's
instance data. A STACKTRACEENTRY (14h bytes) names the module and the
segment number of CS (measured: two far frames of the program, then FALSE;
StackTraceFirst of the current task answers FALSE).

## Classes

ClassFirst and ClassNext (69, 70) walk USER's list of the classes of the
system, the newest first, which is what TOOLHELP gets from USER (measured:
"ToolTips #32771 Message #32769 MDIClient ComboBox ComboLBox ScrollBar
ListBox Edit #32770 Static Button #32768"); a program's own classes are in
lists of their own and are not walked. CLASSENTRY is 108h bytes: hInst, the
name, the place of the next.

## Memory, the timer and tasks

MemoryRead and MemoryWrite (78, 79) copy between a segment and a buffer
with 32-bit offsets from the selector's base, as far as there is memory
(measured: 16 bytes from three below the limit of the data segment), and
answer the count; selector 0 answers 0, and a code segment is written as
well. TimerCount (80) answers the milliseconds since Windows started and
those of the system's virtual machine, both `GetTickCount` here.
TaskGetCSIP, TaskSetCSIP and TaskSwitch (81 to 83) answer 0 for the current
task (measured) and for the tasks of other processes, which have no task
database here. TerminateApp (77) ends the current task or the process of
another one with the exit code FFh (measured: the window of a second 16-bit
program goes, and `GetModuleUsage` of its instance is 0).
