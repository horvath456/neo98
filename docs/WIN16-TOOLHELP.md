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
the session (MSGSRV32, the shell, every 16-bit program and every Win32
process). A 16-bit program is a process here, and the list a program sees is
the one of its process: its own task. What a program reads about itself is
what Windows gives it: measured with `tools/task_list_win16_fixture.asm` on
Windows 95 OSR2 and Windows 98 SE, the walk finds the program's task with
its instance, its module handle and its module name, TaskFindHandle with
GetCurrentTask gives the same entry, and a TASKENTRY of 39 bytes is refused
(`tools/test_task_list_host.py`). Before, such a program stopped with "Win16
TOOLHELP ordinal 63 is not ported yet".

## The walks that stay empty

GlobalFirst, GlobalNext and GlobalEntryHandle, ModuleFirst and ModuleNext
answer FALSE: the global heap here is not KRNL386's chain of arenas, and a
32-bit process has no list of 16-bit modules to show. MSINFO32's "16-bit
Modules Loaded" is empty for that reason.
