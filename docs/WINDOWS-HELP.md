# Windows Help

Windows Help (WINHLP32.EXE, the help files `.HLP` with their contents
`.CNT`) is Windows' own program and runs as it is. `WinHelpA` starts it with
the topic a program asks for (`src/x86_winhelp.cpp`,
`tools/test_winhelp_host.py`). The help of Windows 98 itself is HTML Help
(HH.EXE with `.CHM` files); it is not this page's subject.

## The Find tab

The first time the Find tab of a file is chosen, the Find Setup Wizard
builds the file's word list (`.FTS` beside the file) with FTSRCH.DLL.
FTSRCH names a lexicon `ftlx%04lx.dll` for the language, FTLX0409.DLL for
English; setup of Windows 98 SE installs none (the drive under QEMU has
FTSRCH.DLL alone, as Neo98's has), and Find works without it, in Windows and
in Neo98.

Measured with `tools/help_find_fixture.c` in Windows 98 SE under QEMU
(`tools/test_help_find_host.py`): the wizard's two pages and the Find page
with the 24 matching words of IMGHELP.HLP are what Neo98 shows, control by
control.

FTSRCH builds the word list in memory it reserves and commits in its
exception handler, when an access to a page that is not there faults.
LCMapStringA, which Windows' KERNEL32 runs in the program's ring, writes
its result into such a page; the access violation goes down the thread's
chain, FTSRCH commits the page and continues, and the store runs again.
Neo98 makes the call in the host. Its LCMapStringA stopped WINHLP32 at the
first such page ("Guest write violates page protection", and the box of an
illegal operation) while it built the word list of MPLAYER2.HLP. It raises
the access violation now with the registers of the call's gate
(`Application::GateAccessViolation`, `src/x86_fault_exceptions.inc`); when
a handler continues, the thread takes up the call again at the gate. Only
LCMapStringA does so; another call that writes into memory that is not
there still stops the program.

## Known differences

- The hint above the Contents tree says "Click a book, and then click Open"
  where Windows says "Click a topic, and then click Display": for files whose
  first item is a topic (IMGHELP.HLP, MPLAYER2.HLP). Not traced.

HTML Help's Search page kept two rows of the Index list after the Index page;
it repaints as in Windows now (WINDOW-ORDER.md,
`tools/test_help_search_page_host.py`).
