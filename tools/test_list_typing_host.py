#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The list view's search by typing (WM_CHAR).

tools/list_typing_fixture.c makes a list view of eight items (Apple,
Banana, Generic, gamma, Golf, Hello, Generic Two, Zeta), the first focused
and selected, posts it 40 characters, each after a pause of its own, and
writes the focused and the selected items after each. Measured with the
same program in Windows 98 SE under QEMU, with COMCTL32's list view
(4.72): a character continues the search when its message's time
(GetMessageTime) is at most 1000 ms after the last one's, else it begins a
new one; a new search looks after the focused item, a longer one from it
on, through the end and on from the top, at the beginning of each label
without regard to case; one letter typed again and again goes from item to
item that begins with it; the item found gets the focus and the selection
alone, nothing found leaves both; a space alone selects the focused item; a
control character ends the search.

Neo98's own list view, which serves the class SysListView of the 16-bit
COMMCTRL (the Add Printer wizard's lists) and SysListView32 where no
COMCTL32 is loaded, had no search by typing: the fixture with "native"
creates the class without COMCTL32. The 16-bit COMMCTRL keeps one search
for all of its list views and, where 4.72 searches a repeated letter alone,
first tries the letters together; src/x86_list.cpp does both as each does.
The run with COMCTL32 checks that its list view answers alike under the
host (the time of a posted message).

    build/analysis-venv/bin/python tools/test_list_typing_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: this test requires the Linux host')
        _sys.exit(77)
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE: the focused item and the selected ones after each step.
WINDOWS98 = [
    '2/2',
    '3/3',
    '4/4',
    '6/6',
    '2/2',
    '5/5',
    '5/5',
    '5/5',
    '6/6',
    '6/6',
    '6/6',
    '6/6',
    '6/6',
    '6/6',
    '6/6',
    '6/6',
    '6/6',
    '6/6',
    '6/6',
    '2/2',
    '3/3',
    '0/0',
    '1/1',
    '1/1',
    '5/5',
    '5/5',
    '6/6',
    '4/4',
    '7/7',
    '7/7',
    '7/7',
    '1/1',
    '1/1',
    '0/0',
    '0/0',
    '0/0',
    '0/0',
    '2/2',
    '2/2',
    '2/2',
]


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('list-typing')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/list_typing_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'LVTYPE.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    checks = {}
    try:
        for mode in ('native', 'comctl32'):
            with (out / f'{mode}.txt').open('wb') as log:
                subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\LVTYPE.EXE',
                                '--command', f'C:\\LVTYPE.EXE {mode if mode == "native" else ""}'.rstrip(),
                                '--quiet', '--desktop', '640x480', '--system-tree', str(drive), '--drive-c',
                                str(drive), '--registry', str(out / 'c.registry'), '--crash-report-dir',
                                str(out / 'reports')], cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT,
                               stdin=subprocess.DEVNULL, timeout=200)
            written = win98_c.path('C:\\LVTYPE\\OUT.TXT', drive)
            lines = written.read_text(errors='replace').splitlines() if written else []
            (out / f'{mode}-OUT.TXT').write_text('\n'.join(lines) + '\n')
            checks[f'{mode}: the list view was made ({lines[0] if lines else "nothing"})'] = \
                bool(lines) and lines[0] == f'list {mode} 1'
            have = {}
            for line in lines:
                m = re.match(r"step (\d+) (.+) after=(\d+) focus=(-?\d+) selected=(.*)$", line)
                if m:
                    have[int(m.group(1))] = (m.group(2), m.group(3), f'{m.group(4)}/{m.group(5)}')
            wrong = [f'step {n} {have.get(n, ("?", "?", "none"))[0]} after {have.get(n, ("?", "?", ""))[1]} ms: '
                     f'{have.get(n, ("", "", "none"))[2]} (Windows: {want})'
                     for n, want in enumerate(WINDOWS98) if have.get(n, ("", "", ""))[2] != want]
            for line in wrong:
                print(f'  {mode}: {line}', flush=True)
            checks[f'{mode}: {len(WINDOWS98) - len(wrong)} of {len(WINDOWS98)} steps as in Windows 98 SE'] = not wrong
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'Lines in {out}', flush=True)
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
