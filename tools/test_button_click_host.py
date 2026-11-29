#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What a button does with BM_CLICK, compared with Windows 98 SE.

tools/button_click_fixture.c sends BM_CLICK to an automatic check box (twice,
then posted, then disabled), a check box, a three-state box, a radio button
and a push button, and writes the messages the button and its parent got
while the call ran, the state afterwards, and the dark pixels of the check
square read from the screen before any paint and after UpdateWindow.
Windows 98 SE under QEMU: the button sends itself WM_LBUTTONDOWN and
WM_LBUTTONUP at 0,0; the press takes the focus (WM_SETFOCUS, not for a
disabled button) and is drawn pushed (BM_SETSTATE, the parent's
WM_CTLCOLORSTATIC), the release draws it released, changes an automatic
check (BM_SETCHECK, drawn at once), lets the capture go (WM_CAPTURECHANGED)
and then tells the parent BN_CLICKED; a disabled one changes its check and
tells the parent too. Neo98 changed the check without drawing it, without
the focus, the pushed state and the messages, so an unchecked box stayed
drawn checked, also after UpdateWindow (System Properties > Hardware
Profiles, tools/test_hardware_profile_remove_host.py).

The handles in the lines (the window that had the focus, the device
context) are the machine's own and are not compared.

    build/analysis-venv/bin/python tools/test_button_click_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

PRESS = 'b:f5(0,0) b:201(0,0) b:7(*,0) p:138(*) b:f3(1,0) p:138(*) b:202(0,0) b:f3(0,0) p:138(*)'
WINDOWS98 = {
    'auto.first': PRESS + ' b:f1(1,0) p:138(*) b:215(0,0) p:111(64)',
    'auto.first.after': 'check=1 state=9 focus=1 capture=0 update=0 dark=42,63 painted=63',
    'auto.second': PRESS + ' b:f1(0,0) p:138(*) b:215(0,0) p:111(64)',
    'auto.second.after': 'check=0 state=8 focus=1 capture=0 update=0 dark=63,42 painted=42',
    'auto.posted': PRESS + ' b:f1(1,0) p:138(*) b:215(0,0) p:111(64)',
    'auto.posted.after': 'check=1 state=9 focus=1 capture=0 update=0 dark=42,63 painted=63',
    'auto.disabled': 'b:f5(0,0) b:201(0,0) b:f3(1,0) p:138(*) b:202(0,0) b:f3(0,0) p:138(*) b:f1(0,0) p:138(*) '
                     'b:215(0,0) p:111(64)',
    'auto.disabled.after': 'check=0 state=0 focus=0 capture=0 update=0 dark=63,42 painted=42',
    'plain.first': PRESS + ' b:215(0,0) p:111(64)',
    'plain.first.after': 'check=0 state=8 focus=1 capture=0 update=0 dark=42,42 painted=42',
    'three.first': PRESS + ' b:f1(1,0) p:138(*) b:215(0,0) p:111(64)',
    'three.first.after': 'check=1 state=9 focus=1 capture=0 update=0 dark=42,63 painted=63',
    'three.second': PRESS + ' b:f1(2,0) p:138(*) b:215(0,0) p:111(64)',
    'three.second.after': 'check=2 state=a focus=1 capture=0 update=0 dark=63,63 painted=63',
    'radio.first': PRESS + ' b:87(0,0) b:f1(1,0) p:138(*) b:215(0,0) p:111(64)',
    'radio.first.after': 'check=1 state=9 focus=1 capture=0 update=0 dark=30,42 painted=42',
    'push.first': PRESS.replace('p:138', 'p:135') + ' b:215(0,0) p:111(64)',
    # The pixels of a push button with the focus are a matter of its frame,
    # not of BM_CLICK; only the state is compared.
    'push.first.after': 'check=0 state=8 focus=1 capture=0 update=0',
}


def normal(line):
    """The handles in a line of messages replaced by *."""
    line = re.sub(r'b:7\([0-9a-f]+,0\)', 'b:7(*,0)', line.strip())
    return re.sub(r'p:(13[0-9a-f])\([0-9a-f]+\)', r'p:\1(*)', line)


def main():
    out = neo98.output_directory('button-click')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    (drive / 'MEAS').mkdir(exist_ok=True)
    plain_fixture.build('button_click_fixture.c', drive / 'MEAS' / 'CLICK.EXE')
    lines, log = plain_fixture.run(out, binary, drive, 'C:\\MEAS\\CLICK.EXE', 'C:\\MEAS\\CLICK.TXT', 90)
    shutil.rmtree(drive, ignore_errors=True)
    got = {}
    for line in lines:
        name, _, value = line.partition('=')
        got[name] = normal(value)
    checks = {}
    for name, wanted in WINDOWS98.items():
        have = got.get(name)
        if name == 'push.first.after' and have:
            have = ' '.join(have.split()[:5])
        checks[f'{name}: {wanted}' + ('' if have == wanted else f'\n      got {have}')] = have == wanted
    checks['the program ends'] = lines[-1:] == ['done']
    checks['no fault box'] = 'FAULT BOX' not in log
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'button click host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
