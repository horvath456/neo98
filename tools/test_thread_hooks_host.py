#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""SetWindowsHookExA for one thread of another process, as Windows 98 SE does it.

tools/thread_hook_fixture.c and its hook DLL write one line per measurement;
EXPECTED is the same program in Windows 98 SE under QEMU.

- The hook is set for a live thread of any process, with the DLL, without a
  module and with the program as the module (the second process runs the same
  program). Neo98 answered 0 and error 87 for every thread of another process.
- The DLL comes into the process with the first event of the thread, and only
  that thread hears the hook, before the hooks of the session, the latest
  first.
- A hook handle is the same in every process: the DLL calls the next hook with
  the handle it keeps in shared memory, and the other process can take the
  hook away. In Neo98 each process counted its own handles.
- The hook stays when the program that set it ends, and goes with the thread;
  a hook of the session ends with its program. Any process can take either
  away with the handle.
- A thread that does not exist: 0, and the last error stays.

    build/analysis-venv/bin/python tools/test_thread_hooks_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = r'''
ready=1,1
one.before= dll(R1,0)
module.none=made/0
module.wrongthread=0/77
module.programnone=made/0
module.programnone.heard= x(R1,8001) got(R1,1)
module.program=made/0
module.program.heard= x(R1,8001) got(R1,1)
types -2=0/77 -1=made/0 0=0/77 1=0/77 2=made/0 3=made/0 4=made/0 5=made/0 6=0/77 7=made/0 8=made/0 9=made/0 10=made/0 11=made/0 12=made/0 13=0/77 14=0/77 15=0/77
one.hook=made/0
one.r1= a(R1,8001) got(R1,1)
one.r2= got(R2,1)
one.s= got(S,1)
one.after= a(R1,8005) dll(R1,1)
one.rewrite= a(R1,8001) got(R1,99)
order.threadtwice= b(R1,8001) a(R1,8001) got(R1,1)
order.threadtwice.zero= b(R1,8001) got(R1,1)
order.threadtwice.none= b(R1,8001) got(R1,1)
order.session=made/0
order.both.r1= a(R1,8001) b(R1,8001) got(R1,1)
order.both.r2= b(R2,8001) got(R2,1)
order.both.s= b(S,8001) got(S,1)
order.both.zero= a(R1,8001) got(R1,1)
unhook.setter=1
unhook.after= got(R1,1)
unhook.twice=0/77
unhook.receiver= a(R1,8007) unhook(R1,1/0)
unhook.receiver.after= got(R1,1)
unhook.receiver.setter=0
sent.hook=made/0
sent.from.s= got(R1,1)
sent.self= sent0(R1,8001) got(R1,2)
sent.other= sent1(R1,8001) got(R2,3)
sent.r2.self= got(R2,2)
cbt.hook=made/0
cbt.r1= cbt(R1,3) cbt(R1,4)
cbt.r2=
session.heard= a(R1,8001) got(R1,1)
session.receiver= a(R1,8007) unhook(R1,1/0)
session.receiver.r1= got(R1,1)
session.receiver.s= got(S,1)
session.receiver.setter=0
session.receiver.setter.s= got(S,1)
session.setter.lives= a(R1,8001) got(R1,1)
session.setter.ended= got(R1,1)
setter.lives= a(R1,8001) got(R1,1)
setter.ended= a(R1,8001) got(R1,1)
setter.unhook=1/0
setter.unhook.after= got(R1,1)
ended.before= a(R2,8001) got(R2,1)
ended.unhook=0/77
ended.other= got(R1,1)
'''


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('thread-hooks')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    folder = drive / 'THRHOOK'
    folder.mkdir(exist_ok=True)
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    common = ['i686-w64-mingw32-gcc', '-Os', '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib',
              '-march=pentium', '-mno-sse', '-mno-mmx', '-mno-stack-arg-probe', '-Wl,--major-subsystem-version,4']
    libraries = ['-lkernel32', '-luser32']
    subprocess.run([*common, str(ROOT / 'tools/thread_hook_fixture.c'), '-Wl,-e,_mainCRTStartup', '-mwindows', *libraries,
                    '-o', str(folder / 'THRHOOK.EXE')], check=True)
    subprocess.run([*common, '-shared', str(ROOT / 'tools/thread_hook_dll_fixture.c'),
                    '-Wl,-e,_DllEntry@12,--kill-at,--image-base,0x71200000', *libraries,
                    '-o', str(folder / 'THRHOOK.DLL')], check=True)
    # No shell runs here: the fixture need not wait for the desktop.
    (folder / 'NOWAIT').write_bytes(b'')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='180',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\THRHOOK\\THRHOOK.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
    written = win98_c.path('C:\\THRHOOK\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').replace('\r', '').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    name = lambda line: line.split('=')[0].split(' ')[0]  # noqa: E731
    have = {name(line): line for line in got}
    expected = EXPECTED.strip().splitlines()
    failed = 0
    for line in expected:
        okay = have.get(name(line)) == line
        print(f"{'ok  ' if okay else 'FAIL'} {line}")
        if not okay:
            print(f'     Neo98: {have.get(name(line))}')
            failed += 1
    if failed:
        print(f'thread hooks: {failed} of {len(expected)} lines differ; log: {out / "log.txt"}')
        return 1
    print(f'thread hooks: all {len(expected)} lines as Windows 98 SE answers them')
    return 0


if __name__ == '__main__':
    sys.exit(main())
