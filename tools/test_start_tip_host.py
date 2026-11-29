#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The tooltip of the Start button and the open Start menu.

tools/start_tip_fixture.c, under Explorer, hovers over the Start button
until its tooltip ("Click here to begin.") shows and presses the button,
then presses it again at once, before the tip has shown. Windows 98 SE
(the same program under QEMU, with screenshots): with the tip shown first,
the open menu has no tip over it; the tip's window stays visible, but the
taskbar, which Explorer brings to the front with the menu, covers it. With
the press at once, the tip shows over the open menu. Windows 95 OSR2 hides
the tip while its menu is open.

Neo98 left the tip over the menu in the first case too: the taskbar's
raise was lost in the owner pass of the order (docs/WINDOW-ORDER.md).
The test compares whether the tip is on the screen (its colour at most of
its points) and which window WindowFromPoint finds at its middle; the
coordinates are those of the host's screen.

    build/analysis-venv/bin/python tools/test_start_tip_host.py [--no-build]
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

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE: the step, the tip shown on the screen, and (where there is
# a visible tip at the button) whether it stands in front at its middle.
WINDOWS98 = {
    'hover': ('1,1,0', True, True),
    'open': ('1,1,1', False, False),
    'later': ('1,1,1', False, False),
    'quick': ('1,1,1', True, True),
}
# Windows 95 OSR2: no visible tip while its menu (#32768) is open.
WINDOWS95 = {
    'hover': ('1,1,0', True, True),
    'open': ('0,0,1', None, None),
    'later': ('0,0,1', None, None),
    'quick': ('0,0,1', None, None),
}


def main():
    out = neo98.output_directory('start-tip')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    windows95 = win98_c.kernel_version(win98_c.use_pristine()) < (4, 10)
    got, log = shell_fixture.run(out, binary, 'start_tip_fixture.c', 'STARTTIP.EXE', 'STARTTIP')
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    checks = {}
    for step, (counts, drawn, front) in (WINDOWS95 if windows95 else WINDOWS98).items():
        tip = lines.get(f'{step}.tip', '').split(',')
        checks[f'{step}: tips, at the button, menu: {lines.get(step)} (Windows {counts})'] = lines.get(step) == counts
        if drawn is None:
            continue
        checks[f'{step}: the tip is {"" if drawn else "not "}on the screen: {tip[:2]}'] = \
            len(tip) > 1 and (tip[0] == '1') == drawn and (tip[1] == 'tooltips_class32') == front
    checks['the fixture ran to its end'] = lines.get('done') == '1'
    checks['no fault box'] = 'FAULT BOX' not in log
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'host.log')
    print(f'start tip host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
