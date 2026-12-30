# Console programs of Windows in an MS-DOS window

A console program of Windows (`ping`, `ipconfig`, a compiler) has no window
of its own. Windows 98 shows its console in an MS-DOS window: that of the
MS-DOS Prompt it is started at, or a new one.

## At the MS-DOS Prompt

DOS runs the file, finds a PE image of subsystem 3 behind the DOS stub and
hands it to the window's process (`patch_execute` in
`tools/build_dosbox_pure.py`, `Application::DosVmRunWindowsProgram`), which
starts it and lets DOS wait for its end.

- **The screen.** The console starts as the text screen of the box, with its
  cursor, and each change goes back to it (`DosConsoleOpen`, `DosConsoleShow`).
  What DOS wrote stays above, and DOS goes on below.
- **The keys** of the window go to the console while the program runs. What
  it has not read when it ends goes to DOS: a line typed ahead is the next
  command.
- **The standard handles** are those of the DOS program that starts it
  (`DBP_Neo98StandardHandles`). A handle of DOS that is a file is opened by
  its name at the position DOS has reached, and DOS goes on where the program
  stopped, so `>`, `>>`, `<` and `|` of COMMAND.COM work, and several programs
  write into the file of one batch file. NUL is NUL.
- **Ctrl+C and Break** call the program's handlers (`SetConsoleCtrlHandler`)
  on a thread of its own with 0 and 1; a program without one ends with
  C000013Ah. Ctrl+C is a character for a program that has taken
  ENABLE_PROCESSED_INPUT away. When the program ends by the key, also a moment
  later as `ping -t` does after its statistics, DOS gets a Ctrl+C at the next
  call COMMAND.COM makes, which asks whether the batch file ends.
- **The exit code** is the error level (its low 8 bits).

A program with windows (subsystem 2) is not waited for, as in Windows 98.

## Started from Windows

A console program started with CREATE_NEW_CONSOLE gets an MS-DOS window of its
own (`Application::StartsConsoleWindow`). SHELL32 starts everything the user
runs that way (Start > Run, a double click, a shortcut), and so does `start`.
The DOS machine of the window runs the program's file, and the way above does
the rest. The program gets the command line it was given, not one that went
through DOS, the STARTUPINFO its creator gave, and a console of 80 columns and
24 rows as in Windows 98; the 25th line of the window stays empty. The window
goes when the program ends; its close button calls the
handlers with 2 (CTRL_CLOSE_EVENT) and then ends the program.

The process the creator knows is that of the window. It ends with the exit
code of the program.

A program without a console that starts one without the flag, such as a Setup
its helper, gets the process it asked for, and no window shows: Windows 98
opens one.

While such a window is open, the state of the session cannot be saved.

## Tests

- `tools/test_dos_console_host.py`: the prompt, with
  `tools/dos_console_fixture.c`: handles, redirection, keys, Ctrl+C, exit code.
- `tools/test_startup_flags_host.py`: STARTUPINFO and the size of the console.
- `tools/test_console_from_explorer_host.py`: Start > Run.
- `tools/test_dos_break_host.py`: Ctrl+C and Break in DOS programs.
