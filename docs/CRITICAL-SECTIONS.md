# Critical sections shared between processes

A critical section of Windows 9x is a small client record in the program's
memory (its type byte, 4, and a pointer) and a record of KERNEL32 in the
shared kernel heap. Neo98 keeps the second in a record arena that every
process maps at the same address (`src/x86_critical.cpp`). A section whose
client record lies in a session block, the pages of a DLL's shared data
that are the same pages in every process, is one object for the whole
session (`PromoteCritical`): COMCTL32, SHELL32 and COMDLG32 of Windows 95
keep sections there.

## The process list

KERNEL32 keeps a list of processes with each section:

- `InitializeCriticalSection` makes the record and puts the caller in its
  list.
- `ReinitializeCriticalSection`, on a section that is one already, adds the
  caller to the list if it is not there; on anything else it calls
  `InitializeCriticalSection`.
- `UninitializeCriticalSection` raises the same access fault as
  `DeleteCriticalSection` for a record that is no section; otherwise it takes
  the caller out of the list and deletes the section only when no process is
  left in it.
- `MakeCriticalSectionGlobal` removes the list.

A DLL that keeps a section in shared data calls the two as each process
attaches and detaches; COMDLG32 of Windows 95 does it with a count of its
attaches in per-process data (`.instanc`) and the section in shared `.data`.
Neo98 answered `UninitializeCriticalSection` as `DeleteCriticalSection`, so
the first program to end took the section from the others, and the next one
to end met a dead section: "Unhandled critical-section exception c0000005"
at its `ExitProcess`, seen on Windows 95 with WordPad and other programs
that load the common dialogs.

Neo98 keeps the list as the session identities of the processes in each
record (`Critical::members`, `JoinCritical`, `LeaveCritical`). A process
that ends leaves the lists of the session's sections; the section itself
stays until the last `UninitializeCriticalSection`, as before.
`tools/test_critical_shared_host.py` runs `tools/critical_shared_fixture.c`,
a DLL that does what COMDLG32 does, in a parent and a child: the parent
leaves first, the child enters the section afterwards and leaves last.
