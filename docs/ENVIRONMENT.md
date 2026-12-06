# The environment of a program

A program of Windows 98 that nobody hands an environment starts with the one
of the session, which is this when CONFIG.SYS and AUTOEXEC.BAT set nothing
(`Application::InitializeProcessEnvironment`,
`src/x86_environment.cpp`):

    TMP=C:\WINDOWS\TEMP
    TEMP=C:\WINDOWS\TEMP
    PROMPT=$p$g
    winbootdir=C:\WINDOWS
    PATH=C:\WINDOWS;C:\WINDOWS\COMMAND
    COMSPEC=C:\WINDOWS\COMMAND.COM
    windir=C:\WINDOWS

IO.SYS sets the first five from the Windows folder (the TEMP folder Setup
creates, the Windows folder and its COMMAND folder on the path), COMSPEC
follows the shell, and Windows adds `windir`. Windows 95 OSR2 sets the same.
The system folder is no part of `PATH`: `LoadLibrary`, `SearchPath` and
`CreateProcess` look there by themselves, before `PATH`.

## CONFIG.SYS and AUTOEXEC.BAT

Windows reads both files when it starts, and every program that nobody
hands an environment starts with what they leave
(`Application::SessionEnvironment`, `src/win98_boot_environment.h`; read once,
a change waits for the next start):

- **CONFIG.SYS.** Its `SET` lines come first, in their order, the name in
  capitals, the value as written (a second `=` in it included, `%NAME%` not
  expanded). Then IO.SYS's own six, each unless a `SET` already made it.
  `SHELL=` names the command interpreter: COMSPEC is the folder its command
  line names (`SHELL=C:\NEOSHELL\COMMAND.COM C:\NEOSHELL /E:4096 /P` gives
  `C:\NEOSHELL\COMMAND.COM`), else the program.
- **AUTOEXEC.BAT.** COMMAND.COM runs it: `SET NAME=value` puts the variable
  at the end (an earlier one of the name goes), the name in capitals with
  any blank before the `=`, the value as written with its trailing blanks;
  `%NAME%` is the value (nothing when there is none), `%%` one `%`; an empty
  value takes the variable out; a second `=` in the line is COMMAND.COM's
  syntax error and sets nothing. `PATH x` and `PROMPT x` are `SET`s, `PATH`
  writing its path in capitals. When the file has lines, COMMAND.COM then
  starts WIN.COM and adds `CMDLINE=WIN`; an empty or missing file adds none.
- **Windows** adds `windir` last, and a `TEMP` whose folder does not exist
  becomes as many `x` as the string has characters, where it stands (`TMP`
  stays).

Not modelled, because they load or run something: `DEVICE=`, `INSTALL=`,
`DOS=`, `FILES=`, `BUFFERS=` and the other lines of CONFIG.SYS, its menu of
configurations, and a program, `CALL`, `IF`, `GOTO` or `FOR` in AUTOEXEC.BAT.
One case measured once and not modelled: a `PATH` set in CONFIG.SYS stood in
front of the path AUTOEXEC.BAT's `PATH` line set afterwards
(`C:\CFGPATH;C:\WINDOWS;C:\NEO` for `PATH c:\windows;c:\Neo`).

A 16-bit program gets the environment of the program that starts it, as a
32-bit one does. An MS-DOS window gets the session's, never its starter's,
also when `CreateProcess` hands it a block of its own; the program's copy is
just as large as its strings and its path; the DOS box has the session's
strings in their order and spelling (TMP, TEMP, PROMPT, winbootdir, PATH,
COMSPEC, windir as Setup leaves the files, also in
`tools/test_dos_memory_host.py`). The shell of Neo98's DOS machine starts
with the session's strings as its own environment, COMSPEC and PATH as the
session has them, and BLASTER after them; a string that does not fit its
block of 1088 bytes is left out with those after it. A program that runs
COMMAND.COM by COMSPEC (a "DOS shell" of its menu) gets Windows' own; before,
COMSPEC named the machine's own shell (`Z:\COMMAND.COM`), whose
commands (MOUNT) and answers were DOSBox's, and PATH ended with its drive
`Z:\`. Before, Neo98 read neither file,
and an MS-DOS window had only the machine's own three variables; then the
session's variables came as `SET` lines, which wrote the names in capitals
(WINBOOTDIR, WINDIR), dropped trailing blanks and put COMSPEC first.

`ShellExecute` puts the `Path` value of the program's key under
`HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths` in front of `PATH`,
whether the program is named by its name or by its path; `WinExec` and
`CreateProcess` do not.

Measured in Windows 98 SE and 95 OSR2 under QEMU with
`tools/path_environment_fixture.c`, once without anything in AUTOEXEC.BAT and
once with `SET` and `PATH %PATH%;C:\NEOPATH` in it, and with
`tools/session_environment_fixture.c` (with
`tools/session_environment_dos_fixture.asm` and `tools/session_win16_fixture.asm`)
over four drives: both files missing, chosen lines in both, AUTOEXEC.BAT
alone, and CONFIG.SYS setting TEMP and PATH; Windows 95 OSR2 answered the
same for the second. Neo98's `PATH` was `C:\WINDOWS;C:\WINDOWS\SYSTEM`,
without `PROMPT` and `winbootdir`: a program found no MEM.EXE, XCOPY.EXE or
other program of the COMMAND folder by its name. Tests:
`tools/test_path_environment_host.py`, `tools/test_session_environment_host.py`.
