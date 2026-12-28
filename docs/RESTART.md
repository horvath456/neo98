# Restarting Windows

`ExitWindowsEx` with `EWX_REBOOT` (Start > Shut Down > Restart, or a setup
program that asks for it) ends the session: every program hears
`WM_QUERYENDSESSION` and `WM_ENDSESSION`, USER plays the "SystemExit"
sound, and then the machine starts again. The menu's Restart of the hosts is
the reset button: no session ends, the machine just starts again.
"Restart in safe mode" below it is the same into the safe mode
([SAFE-MODE.md](SAFE-MODE.md)).

The hosts start Windows again by starting themselves again with the command
line they were started with (`execv`/`execvp`), so nothing of the old
machine's state survives into the new one: USER, GDI and the CPU backends
keep process-wide state that only a fresh process clears.

What Windows wrote survives, as it survives a restart of a real PC. The
files are on the host's drive already. The registry is a journal next to the
drive (`--registry`) that the host writes from memory; before it starts
again, the host writes it, and the file system's own records
(`Files::System().Flush()`, `Registry::Flush()`). A restart through
`ExitWindowsEx` is Windows' own end of the session, where VMM swaps a hive
that `RegReplaceKey` replaced (`Application::SystemExitHives`); the reset
button does not.

The Linux host wrote the journal only when it ended, in an `atexit`
handler, which `exec` does not run: after a restart every change to the
registry since the host had started was gone (a program that registered
itself and asked for the restart found nothing of it). It writes it before
the restart now, as the macOS host does (`tools/neo98_linux.cpp`).

Test: `tools/test_reboot_registry_host.py` (`tools/reboot_registry_fixture.c`
writes a value, restarts with `EWX_REBOOT`, and reads it back after the
restart).
