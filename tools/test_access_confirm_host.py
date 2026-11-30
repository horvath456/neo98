#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
r"""The confirmation box of the accessibility hot keys.

With CONFIRMHOTKEY beside HOTKEYACTIVE (as Setup leaves the flags), the hot
key of StickyKeys, FilterKeys, MouseKeys, High Contrast and ToggleKeys asks
first, in the box of the accessibility helper ENABLE3.DLL; the feature goes
on only when the box is answered with OK. Neo98 turned the feature on at
once.

tools/access_confirm_fixture.c sets the flags of a feature, asks for its hot
key, writes what the box holds, asks for the keys that answer it and writes
what the answer did, on the desktop of the first logon. The keys come from
this script as real key events once the fixture asks for them
(C:\ACCONF\Kn.REQ), and a picture of the screen when it asks for one
(C:\ACCONF\name.SHT). EXPECTED holds the lines of Windows 98 SE under QEMU
(30 November 2026). The picture of each box has to show it as Windows drew
it: the rows of its black pixels as Windows 98 SE's.

    build/analysis-venv/bin/python tools/test_access_confirm_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: the script of keys runs on the Linux host')
        _sys.exit(77)
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
import first_logon  # noqa: E402
import plain_fixture  # noqa: E402
import win98_c  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402

EXPECTED = r"""
acconf.start
flags=sticky:1fa,filter:7a,mouse:3a,contrast:5a,toggle:1a,numlock:0
device=1
sticky.cancel.before=1fe
sticky.cancel.after=flags:1fe;msgs:;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,0;numlock:0;accstat:0;held:1
sticky.ok.before=1ee
sticky.ok.after=flags:1ef;msgs:0/1 2/1;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:1,1;numlock:0;accstat:1;held:1
sticky.offkey.before=1ef
sticky.offkey.after=flags:1ee;msgs:1/9 1/201 1/0 1/9 1/201 1/0 0/1c000;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,1;numlock:0;accstat:0;held:0
sticky.check.before=1fe
sticky.check.after=flags:1fa;msgs:;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,0;numlock:0;accstat:0;held:1
sticky.checkcancel.before=1fe
sticky.checkcancel.after=flags:1fa;msgs:;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,0;numlock:0;accstat:0;held:1
sticky.settings.before=1fe
sticky.settings.after=flags:1fe;msgs:;settings:;fg:RUNDLL32.EXE/#32770/Accessibility Properties;reg:0,0;numlock:0;accstat:0;held:1
sticky.settings.sheet=0
sticky.direct.before=1f6
sticky.direct.after=flags:1f7;msgs:0/8001 2/1;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:1,1;numlock:0;accstat:1;held:0
sticky.directoff.before=1f7
sticky.directoff.after=flags:1f6;msgs:1/9 1/201 1/0 1/9 1/201 1/0 0/1c000;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,1;numlock:0;accstat:0;held:0
sticky.inactive.before=1fa
sticky.inactive.after=flags:1fa;msgs:;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,1;numlock:0;accstat:0;held:0
filter.ok.before=7e
filter.ok.after=flags:7e;msgs:;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,0;numlock:0;accstat:0;held:0
filter.offkey.before=7e
filter.offkey.after=flags:7e;msgs:;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,0;numlock:0;accstat:0;held:0
mouse.ok.before=3e
mouse.ok.after=flags:3f;msgs:0/8040 2/1;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:1,1;numlock:0;accstat:1;held:1
mouse.offkey.before=3f
mouse.offkey.after=flags:3e;msgs:0/1c000;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,1;numlock:1;accstat:0;held:0
contrast.ok.before=5e
contrast.ok.after=flags:5f;msgs:0/8800;settings:2f 2f 2a;fg:fixture/AccessConfirm/AccessConfirm;reg:1,1;numlock:1;accstat:0;held:1
contrast.colours=0,ffffff
contrast.offkey.before=5f
contrast.offkey.after=flags:5e;msgs:0/8000;settings:2f 2a;fg:fixture/AccessConfirm/AccessConfirm;reg:0,1;numlock:1;accstat:0;held:0
contrast.colours2=ffffff,0
toggle.ok.before=1e
toggle.ok.after=flags:1e;msgs:;settings:;fg:fixture/AccessConfirm/AccessConfirm;reg:0,0;numlock:0;accstat:0;held:0
MEASURE_DONE
"""
# Where Neo98 differs, and why:
# - FilterKeys and ToggleKeys: their hot keys act at the repeats of the held
#   key, and QEMU's keyboard does not repeat: under QEMU Windows did nothing
#   for Right Shift held ten seconds or Num Lock held seven. Here the host
#   repeats the held key as a keyboard does, and the box comes.
# - Settings: Windows names the process RUNDLL32.EXE, as the 16-bit WinExec
#   of the helper finds it; Neo98 rundll32.exe, as the command line has it.
KNOWN_PREFIX = ('filter.', 'toggle.', 'sticky.settings.after=')
# The box in the pictures of a desktop of 640x480: its place, and the black
# pixels of each of its rows in the pictures of Windows 98 SE, but for the
# mouse pointer QEMU drew over it and the outline of the focus rectangle,
# which the 8 bits per pixel of Windows under QEMU draw solid and Neo98's
# desktop dotted (left, top, right, bottom, in the box).
BOX = (115, 135, 410, 163)
POINTER = (204, 105, 218, 124)
FOCUS = {'sticky': (330, 37, 396, 51), 'checked': (34, 136, 289, 151), 'mouse': (330, 37, 396, 51),
         'contrast': (330, 37, 396, 51)}
BOX_ROWS = {
    'sticky': [int(n) for n in '''
        1 1 1 1 1 2 2 2 6 6 6 4 6 6 6 2 2 2 17 1 1 1 1 1 1 1 1 1 1 1 1 1 1 76 4 33 23 22 119 109 114 80 92
        110 13 19 8 10 23 25 25 121 93 110 152 163 108 5 7 2 2 55 27 26 92 91 89 71 94 115 20 14 13 19 9 11
        11 85 59 76 54 130 73 2 3 2 2 2 2 2 2 6 6 5 20 17 16 12 15 22 23 35 23 115 86 92 72 156 101 2 3 1 1
        10 8 7 42 29 40 24 32 46 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 11 22 19 19 119 82 93 71 85 106 3 12 1 1 1
        1 1 1 1 1 1 1 1 1 410
    '''.split()],
    'checked': [int(n) for n in '''
        1 1 1 1 1 2 2 2 6 6 6 4 6 6 6 2 2 2 17 1 1 1 1 1 1 1 1 1 1 1 1 1 1 76 4 33 23 22 119 109 114 80 92
        110 13 19 8 10 23 25 25 121 93 110 152 163 108 5 7 2 2 55 27 26 92 91 89 71 94 115 20 14 13 19 9 11
        11 85 59 76 54 130 73 2 3 2 2 2 2 2 2 6 6 5 20 17 16 12 15 22 23 35 23 115 86 92 72 156 101 2 3 1 1
        10 8 7 42 29 40 24 32 46 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 11 22 20 21 123 87 98 74 86 106 3 12 1 1 1
        1 1 1 1 1 1 1 1 1 410
    '''.split()],
    'mouse': [int(n) for n in '''
        1 1 1 1 1 2 2 2 6 6 6 4 6 6 6 2 2 2 17 1 1 1 1 1 1 1 1 1 1 1 1 1 1 76 4 56 40 41 104 101 100 80 88
        117 16 19 8 10 19 23 26 126 95 123 152 166 110 4 5 2 2 9 12 12 129 97 120 77 106 127 18 13 13 19 3 5
        5 35 26 26 22 101 32 1 1 2 2 2 2 2 2 6 6 5 20 17 16 12 15 22 23 35 23 115 86 92 72 156 101 2 3 1 1
        10 8 7 42 29 40 24 32 46 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 11 22 19 19 119 82 93 71 85 106 3 12 1 1 1
        1 1 1 1 1 1 1 1 1 410
    '''.split()],
    'contrast': [int(n) for n in '''
        1 1 1 1 1 2 2 2 6 6 6 4 6 6 6 2 2 2 17 1 1 1 1 1 1 1 1 1 1 1 1 1 1 76 4 80 45 43 91 107 86 71 77 106
        13 15 8 10 23 25 25 123 97 110 152 162 108 5 9 2 2 18 15 15 127 90 115 76 101 129 21 19 13 19 2 2 2
        2 2 2 2 76 1 1 1 2 2 22 24 23 115 90 100 79 104 122 17 14 15 22 12 20 8 43 30 41 25 107 46 2 1 1 1 1
        1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 11 22 19 19 119 82 93 71 85 106 3 12 1 1 1 1 1 1 1 1
        1 1 1 1 410
    '''.split()],
}
# The pictures without a box: its bottom edge, a black row, is not there.
NO_BOX = ('stickyoff', 'inactive', 'mouseoff', 'contrastoff')

# The rows of keys the fixture asks for, in their order, in QEMU's key names
# as it writes them: NAME:MS is held for MS milliseconds, sleep:MS a pause,
# shot:NAME a picture of the screen.
FIVE = 'shift shift shift shift shift'
KEYS = [f'{FIVE} sleep:3000 shot:sticky esc', f'{FIVE} sleep:3000 ret', f'{FIVE} sleep:3000 shot:stickyoff esc',
        f'{FIVE} sleep:3000 alt-t sleep:1000 shot:checked ret', f'{FIVE} sleep:3000 alt-t sleep:500 esc',
        f'{FIVE} sleep:3000 alt-s', FIVE, FIVE, f'{FIVE} sleep:3000 shot:inactive esc',
        'shift_r:10000 sleep:9000 shot:filterheld sleep:3000 shot:filter ret',
        'shift_r:10000 sleep:12000 shot:filteroff esc', 'alt-shift-num_lock sleep:3000 shot:mouse ret',
        'alt-shift-num_lock sleep:3000 shot:mouseoff esc', 'alt-shift-print sleep:3000 shot:contrast ret',
        'alt-shift-print sleep:3000 shot:contrastoff esc',
        'num_lock:7000 sleep:6000 shot:toggleheld sleep:3000 shot:toggle ret']
# QEMU's key names as virtual keys of the host's script.
VK = {'shift': 'a0', 'shift_r': 'a1', 'alt': 'a4', 'ctrl': 'a2', 'esc': '1b', 'ret': '0d', 'num_lock': '90',
      'print': '2c', 't': '54', 's': '53'}
# A held key repeats as a keyboard repeats it, twice a second.
REPEAT = 0.5


def key_steps(row: str, at: float, out: Path):
    """The host's steps for one row from `at` on. As in QEMU, the keys after
    a held one wait for its release, while pauses and pictures do not."""
    steps = []
    keys_at = at
    for name in row.split():
        name, _, value = name.partition(':')
        if name == 'sleep':
            at += int(value) / 1000
            continue
        if name == 'shot':
            steps.append(f'{at:.1f}:shot={out}/{value}.ppm')
            continue
        at = max(at, keys_at)
        chord = [VK[part] for part in name.split('-')]
        for vk in chord:
            steps.append(f'{at:.1f}:keydown={vk}')
            at += 0.1
        release = at
        if value:
            held = REPEAT
            while held < int(value) / 1000:
                steps.append(f'{at + held:.1f}:keydown={chord[-1]}')
                held += REPEAT
            release = at + int(value) / 1000
        for vk in reversed(chord):
            steps.append(f'{release:.1f}:keyup={vk}')
            release += 0.1
        keys_at = release + 0.2
        at += 0.2
    # The host takes its steps in order of their times.
    return sorted(steps, key=lambda step: float(step.split(':', 1)[0]))


def picture(path: Path):
    """The width, height and pixels of a PPM picture the host took."""
    data = path.read_bytes()
    parts = data.split(b'\n', 3)
    width, height = map(int, parts[1].split())
    return width, height, parts[3]


def box_rows(path: Path, focus=(0, 0, -1, -1)):
    """The black pixels of each row of the box, without the pointer and the
    outline of the focus rectangle."""
    width, _, pixels = picture(path)
    left, top, w, h = BOX
    l, t, r, b = focus
    rows = []
    for y in range(h):
        count = 0
        for x in range(w):
            if POINTER[0] <= x <= POINTER[2] and POINTER[1] <= y <= POINTER[3]:
                continue
            if (l <= x <= r and y in (t, b)) or (t <= y <= b and x in (l, r)):
                continue
            at = ((top + y) * width + left + x) * 3
            count += pixels[at:at + 3] == b'\0\0\0'
        rows.append(count)
    return rows


def main():
    out = neo98.output_directory('access-confirm')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive, registry = first_logon.clone(out / 'session')
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    plain_fixture.build('access_confirm_fixture.c', drive / 'ACCONF.EXE', ('kernel32', 'user32', 'advapi32'))
    folder = drive / 'ACCONF'
    steps = ['0:wait=Shell_TrayWnd', '3:guestopen=C:\\ACCONF.EXE']
    for request, keys in enumerate(KEYS):
        steps.append(f'0:waitfile={folder}/K{request + 1}.REQ')
        steps += key_steps(keys, 0.3, out)
    steps += [f'0:waitfile={folder}/END.REQ', '2:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US',
               NEO98_HOST_INPUT=';'.join(steps), NEO98_HOST_DEADLINE='600', NEO98_SETTINGS_DIR=str(out / 'settings'),
               NEO98_LOG_DIR=str(out / 'logs'), NEO98_TEST_CAMERA='none')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_TRACE_CALLS_FROM', 'NEO98_TRACE_PAINT', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    with (out / 'host.log').open('w') as log:
        subprocess.run([str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'), '--system-tree',
                        '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--drive-c', str(drive), '--registry', str(registry),
                        '--desktop', '640x480', '--crash-report-dir', str(out / 'reports')], cwd=ROOT, env=env,
                       stdout=log, stderr=subprocess.STDOUT, timeout=800)
    written = win98_c.path('C:\\ACCONF\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    expected = EXPECTED.strip('\n').split('\n')
    failed = gaps = 0
    for index, line in enumerate(expected):
        have = got[index] if index < len(got) else None
        okay = have == line
        known = not okay and line.startswith(KNOWN_PREFIX)
        failed += not okay and not known
        gaps += known
        print(f"{'ok  ' if okay else 'gap ' if known else 'FAIL'} {line}")
        if not okay:
            print(f'     Neo98: {have}')
    pictures = 0
    for name, want in BOX_ROWS.items():
        path = out / f'{name}.ppm'
        have = box_rows(path, FOCUS[name]) if path.is_file() else None
        okay = have == want
        failed += not okay
        pictures += 1
        print(f"{'ok  ' if okay else 'FAIL'} the box of {name} as Windows drew it")
        if not okay and have:
            print('     rows that differ (row: Windows, Neo98):',
                  [(row, w, h) for row, (w, h) in enumerate(zip(want, have)) if w != h][:12])
    for name in NO_BOX:
        path = out / f'{name}.ppm'
        edge = box_rows(path)[-1] if path.is_file() else None
        okay = edge is not None and edge < BOX[2]
        failed += not okay
        pictures += 1
        print(f"{'ok  ' if okay else 'FAIL'} no box in {name}")
    print(f'{len(expected) - gaps + pictures - failed} checks as Windows 98 SE, {gaps} known gaps, {failed} failed; '
          f'log {out / "host.log"}')
    subprocess.run(['rm', '-rf', str(out / 'session')])
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
