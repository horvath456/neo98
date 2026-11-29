# The environment of a program

A program of Windows 98 that nobody hands an environment starts with the one
of the system (`Application::InitializeProcessEnvironment`,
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
`CreateProcess` look there by themselves, before `PATH`. A `SET` or `PATH`
line of AUTOEXEC.BAT puts its variable at the end (a `PATH` line moves `PATH`
there), and COMMAND.COM then starts WIN.COM with `CMDLINE=WIN`, which every
program inherits; a `SHELL=` line of CONFIG.SYS gives `COMSPEC` its value.
Neo98 reads neither file.

`ShellExecute` puts the `Path` value of the program's key under
`HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths` in front of `PATH`,
whether the program is named by its name or by its path; `WinExec` and
`CreateProcess` do not.

Measured in Windows 98 SE and 95 OSR2 under QEMU with
`tools/path_environment_fixture.c`, once without anything in AUTOEXEC.BAT and
once with `SET` and `PATH %PATH%;C:\NEOPATH` in it. Neo98's `PATH` was
`C:\WINDOWS;C:\WINDOWS\SYSTEM`, without `PROMPT` and `winbootdir`: a
program found no MEM.EXE, XCOPY.EXE or other program of the COMMAND folder
by its name. Test: `tools/test_path_environment_host.py`.
