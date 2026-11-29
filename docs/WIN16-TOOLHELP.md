# TOOLHELP for 16-bit programs

TOOLHELP.DLL is the 16-bit library through which a program looks into
KERNEL: its tasks, modules and global heap, and the notifications of task
and module events and of faults. Its 16-bit side is the port's own
(`src/win16_toolhelp.cpp`).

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
others carry a word of their own as hTask, which TaskNext and
TaskFindHandle know. Measured with `tools/task_list_win16_fixture.asm` on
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

MSINFO32's "16-bit Modules Loaded" (MSISYS.OCX, through KERNEL32's ordinals
35 to 37) walks the global heap for the module databases, then ModuleFirst
and ModuleNext with `GetCodeInfo` of segment 1 of each module; all of them
answer now, and the section still stays empty: MSISYS reads more of each
module than this, not found yet (`docs/KNOWN-GAPS.md`).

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
