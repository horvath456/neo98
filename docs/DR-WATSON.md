# Dr. Watson

Dr. Watson (`C:\WINDOWS\DRWATSON.EXE`, System Information > Tools) sits in
the tray, takes a snapshot of the system when asked and keeps a log of the
faults of programs (`C:\WINDOWS\DRWATSON\WATSONxx.WLG`). At its start it
writes its VxD from its resources (type 20) into `C:\WINDOWS\SYSTEM`, opens
`\\.\DRWATSON.VXD` and ends without a word when that fails, which it did in
Neo98. `src/x86_drwatson.cpp` is that VxD.

## The VxD

Read in the VxD's code and measured in Windows 98 SE
(`tools/shell_walk_fixture.c`); every control code answers with no bytes
counted as returned.

| Code | In, out | What it does |
| --- | --- | --- |
| 1 | 18h bytes (the window, three addresses in KERNEL, `GetCommandLineA`, `UnhandledExceptionFilter`), 8 bytes | registers the window; a second caller gets `ERROR_BUSY`. Answers two addresses inside VMM (the system VM's memory, VMM's DDB, the start of the list of the kernel's drivers) |
| 2, and closing the handle | | ends the registration |
| 3 | 4 bytes | frees a fault record |
| 4 | 4 bytes out | VXDLDR's list of the dynamically loaded VxDs |
| 5 | 4 bytes, 4 bytes | the linear base of a selector, FFFFFFFFh for one that is not |

When a program faults, the VxD takes ECh bytes of its heap and posts
`WM_USER+1` with them to the window:

| Offset | Windows 98 SE |
| --- | --- |
| 0 | A8h |
| 4 | the processor's exception (0Eh for a page fault) |
| 8 | 0 |
| 0Ch | the thread's `CONTEXT`, CCh bytes |
| D8h, DCh | the process and the thread |
| E0h | FS, the selector of the thread's TIB (Dr. Watson asks code 5 for its base) |
| E4h | the program's command line (KERNEL32's, in the shared memory of Windows 9x) |
| E8h | the `EXCEPTION_RECORD` in the program's memory |

Dr. Watson then shows a box of its own with the program's command line as
caption, KERNEL32's text and the buttons Close and Details... ; it finds
KERNEL32's fault box (a topmost dialog of the process Toolhelp names
`KERNEL32.DLL`), copies its text, hides it and enables its Close. It writes
the log and frees the record. Windows' own box is never seen.

## In Neo98

Neo98 has no VMM to hand out: the two addresses of code 1 and the list of
code 4 are 0, and Dr. Watson's lists of the kernel's drivers are empty. The
fault box of a 32-bit program (`src/x86_fault_box.inc`) gives the record to
the registered window (in Dr. Watson's memory, the command line copied
beside it) instead of showing Windows' box, puts the box's text into Dr.
Watson's box, enables its Close and brings it to the front, as Dr. Watson
does with KERNEL32's box in Windows 98, and the program ends when that box
is closed. Without Dr. Watson's box within ten seconds the program shows
Windows' box as before.

What is not the same: Windows 98 left the program running at least ten
seconds after Dr. Watson's box was closed (measured); its log is larger
(the kernel's drivers, the VxDs); a 16-bit program's fault goes to Windows'
box.

## Tests

`tools/test_shell_walk_host.py`: the VxD's answers and the fault record of a
program that sets known registers, Dr. Watson started with a program that
faults, its box, the log it writes, against Windows 98 SE.
