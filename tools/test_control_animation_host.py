#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The combo box and list box animations of "Animate windows, menus and lists".

tools/control_animation_fixture.c switches the combo box animation and the
smooth scrolling of list boxes on and then off, and samples the screen from
a second thread while a drop-down list opens below and above its box, a
list box scrolls by a page, by a line and to an item, and AnimateWindow
slides a popup in. Then, with the combo box animation on, it opens the list
with a journal record and a journal playback hook installed and after they
went. WINDOWS98 is Windows 98 SE under QEMU (docs/CONTROL-PANEL.md,
Display, Effects).

Compared: the switches, and every case with them off, which opens and
scrolls in one step in Windows and in Neo98, the list of a combo box near
the bottom of the screen above the box included (Neo98 opened it below
before). With the switches on, the list slides in for about 175 ms from
the box, down or up, and CB_SHOWDROPDOWN returns once it is down; a page
and a line of the list box scroll in steps for about 200 ms (Neo98 opened
and scrolled at once). Windows 98's sampler, a second thread of the same
program, waits while USER animates and sees the list once, whole, about
170 ms late; Neo98's sees the steps. With the journal hooks: a record hook
changes nothing, a playback hook makes the list open at once while it is
set, right after it went and a second later; two and a half seconds later
it slides again (Neo98 refused the journal hooks before).

    build/analysis-venv/bin/python tools/test_control_animation_host.py [--no-build]
"""
import sys as _sys
from test_support import skip as _skip
if _sys.platform != 'linux':
    _skip('this test requires the Linux host')
if __name__ == '__main__':
    import shutil as _shutil
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/control-animation'
# What Windows 98 SE wrote: the answers of the switches, and with them off
# the one change each case makes on the screen (the box of what differs).
WINDOWS98 = {
    'was': 'combo=1 list=1',
    'pass on': 'combo=1 list=1',
    'pass off': 'combo=0 list=0',
    'off combo-below': '43,86,192,215',
    'off combo-above': '453,298,602,427',
    'off list-page': '260,71,370,219',
    'off list-line': '260,71,273,219',
    'off list-top': '260,67,370,219',
    'animate': 'answer=1 visible=1',
    'journal record hook': '1',
    'journal playback hook': '1',
}
KNOWN = set()
# Windows 95 OSR2, the same fixture: SystemParametersInfo answers neither
# switch (the BOOLs keep what the fixture set), USER32 has no AnimateWindow,
# and every case opens and scrolls in one step as in Windows 98.
WINDOWS95 = dict(WINDOWS98, **{'was': 'combo=0 list=0', 'pass on': 'combo=-1 list=-1',
                               'pass off': 'combo=-1 list=-1', 'animate': 'missing'})


def summary(lines):
    got, state = {}, ''
    for line in lines:
        m = re.match(r'(was|pass on|pass off) (.*)', line)
        if m:
            got[m.group(1)] = m.group(2)
            state = 'on' if m.group(1) == 'pass on' else 'off' if m.group(1) == 'pass off' else state
            continue
        m = re.match(r'frame (combo-below|combo-above|list-page|list-line|list-top) t=\d+ box=([-\d,]+) count=(\d+)', line)
        if m and int(m.group(3)):
            key = f'{state} {m.group(1)}'
            got[key] = m.group(2)
            got.setdefault(key + ' first', m.group(2))
            got[key + ' frames'] = got.get(key + ' frames', 0) + 1
            continue
        m = re.match(r'case (combo-below|combo-above|list-page|list-line|list-top) took=(\d+)', line)
        if m:
            got[f'{state} {m.group(1)} took'] = int(m.group(2))
            continue
        m = re.match(r'case animate took=\d+ (answer=\d visible=\d)', line)
        if m:
            got['animate'] = m.group(1)
        if line == 'case animate missing':
            got['animate'] = 'missing'
        m = re.match(r'(journal record hook|journal playback hook)=(\d)', line)
        if m:
            got[m.group(1)] = m.group(2)
        m = re.match(r'case (journal-[a-z0-9.-]+) took=(\d+)', line)
        if m:
            got[f'{m.group(1)} took'] = int(m.group(2))
    return got


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--kms', type=Path, default=BINARY)
    args = parser.parse_args()
    if not native_app.native_x64():
        raise SystemExit('neo98-kms is a Linux x64 host.')
    if not args.no_build:
        native_app.build_kms_host(vulkan=False)
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    drive = WORK / 'c'
    pristine = win98_c.use_pristine()
    windows95 = win98_c.kernel_version(pristine) < (4, 10)
    subprocess.run(['cp', '-a', '--reflink=auto', str(pristine), str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/control_animation_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-luser32', '-lkernel32', '-lgdi32', '-o', str(drive / 'CTLANIM.EXE')], check=True)
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KMS_OUTPUT='image:640x480')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '640x480', '--exe',
                                 'C:\\CTLANIM.EXE', '--time-limit', '120'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=180)
        (WORK / 'log.txt').write_text(result.stdout + result.stderr)
        report = win98_c.path('C:\\CTLANIM.TXT', drive)
        lines = report.read_text(errors='replace').splitlines() if report else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)
    (WORK / 'CTLANIM.TXT').write_text('\n'.join(lines) + '\n')
    got = summary(lines)
    checks = {f'the host ran: {result.returncode}': result.returncode == 0 and 'done' in lines}
    for key, want in (WINDOWS95 if windows95 else WINDOWS98).items():
        if key in KNOWN:
            print(f'known {key}: {got.get(key)} (Windows 98: {want})', flush=True)
            continue
        checks[f'{key}: {got.get(key)} (Windows 98: {want})'] = got.get(key) == want
    for key in ('off list-page', 'off list-line'):
        checks[f'{key} in one step: {got.get(key + " frames")}'] = got.get(key + ' frames') == 1
    if not windows95:
        # With the switches on: the list slides in for about 175 ms and
        # CB_SHOWDROPDOWN returns once it is down; its first steps show a
        # part of it at the box (the top below the box, the bottom above
        # it), its last step the whole list as with the switch off. A page
        # and a line of the list box scroll in steps for about 200 ms.
        def box(key):
            value = got.get(key) or ''
            return [int(v) for v in value.split(',')] if value.count(',') == 3 else None
        for name, edge in (('combo-below', 1), ('combo-above', 3)):
            whole, first, last = box(f'off {name}'), box(f'on {name} first'), box(f'on {name}')
            took = got.get(f'on {name} took', 0)
            partial = bool(whole and first and first[edge] == whole[edge] and
                           (first[3] < whole[3] if edge == 1 else first[1] > whole[1]))
            checks[f'on {name}: {got.get(f"on {name} frames")} steps in {took} ms, first {first}, '
                   f'last {last} (whole {whole})'] = 150 <= took <= 260 and partial and last == whole
        for name in ('list-page', 'list-line'):
            took, frames = got.get(f'on {name} took', 0), got.get(f'on {name} frames', 0)
            checks[f'on {name}: {frames} steps in {took} ms'] = 150 <= took <= 300 and frames >= 3
        # USER skips its animations while a playback hook is set and for
        # 2048 ms after it went; a record hook changes nothing.
        for name, slides in (('journal-record', True), ('journal-record-after', True), ('journal-playback', False),
                             ('journal-playback-after', False), ('journal-playback-1s', False),
                             ('journal-playback-2.5s', True)):
            took = got.get(f'{name} took')
            checks[f'{name}: {"slides" if slides else "at once"}, took {took} ms'] = took is not None and (
                took >= 120 if slides else took < 60)
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Lines in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'control animation host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
