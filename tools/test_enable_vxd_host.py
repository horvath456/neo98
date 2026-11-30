#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
r"""\\.\enable and the status indicators of the accessibility features.

ACCSTAT.EXE shows StickyKeys, MouseKeys and FilterKeys in the tray. Windows'
accessibility VxD starts it when one of them goes on with its
ShowStatusIndicator flag, and ACCSTAT reads the modifiers and the buttons
through \\.\enable (control codes 103h and 104h). Neo98 had no such device:
nothing started ACCSTAT, and ACCSTAT started by hand showed its error box.

tools/enable_vxd_fixture.c registers a window as ACCSTAT does and writes the
messages the device posts and its answers while the features go on and off
and keys are pressed, on the desktop of the first logon. The keys come from
this script as real key events once the fixture asks for them (C:\ENVXD\Kn.REQ),
and pictures of the screen when it asks for them (C:\ENVXD\name.SHT).
EXPECTED holds the lines of Windows 98 SE under QEMU (tools/enable_vxd_fixture.c,
30 November 2026); the width of the notification area is compared as its
growth over the first line. The tray of each picture has to show the small
picture of ACCSTAT.EXE (read from the drive) for that moment.

    build/analysis-venv/bin/python tools/test_enable_vxd_host.py [--no-build]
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
import re
import struct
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
envxd.start
flags=sticky:1fa,mouse:3a,filter:7a,numlock:0
open.enable=1
open.ENABLE=1
open.ENABLE.VXD=error 2
open.ENABLE2=error 2
short103=1,0,61166,0,0
start=msgs:;q103:1,61166,0,0;accstat:0;tray:81
register=1,61166,eeeeeeee,other,other
sticky.on=msgs:0/1 2/1;q103:1,61166,0,c001;accstat:0;tray:81
sticky.indicator=msgs:0/c001;q103:1,61166,0,1c001;accstat:1;tray:98
sticky.shift=msgs:1/9;q103:1,61166,9,1c001;accstat:1;tray:98
sticky.shift2=msgs:1/201;q103:1,61166,201,1c001;accstat:1;tray:98
sticky.shift3=msgs:1/0;q103:1,61166,0,1c001;accstat:1;tray:98
sticky.rshift=msgs:1/41;q103:1,61166,41,1c001;accstat:1;tray:98
sticky.a=msgs:1/0;q103:1,61166,0,1c001;accstat:1;tray:98
sticky.ctrl=msgs:1/12;q103:1,61166,12,1c001;accstat:1;tray:98
sticky.alt=msgs:1/36;q103:1,61166,36,1c001;accstat:1;tray:98
sticky.ctrl_alt_a=msgs:1/0;q103:1,61166,0,1c001;accstat:1;tray:98
sticky.rctrl=msgs:1/2002;q103:1,61166,2002,1c001;accstat:1;tray:98
sticky.rctrl_a=msgs:1/0;q103:1,61166,0,1c001;accstat:1;tray:98
sticky.ralt=msgs:1/4004;q103:1,61166,4004,1c001;accstat:1;tray:98
sticky.ralt_a=msgs:1/0;q103:1,61166,0,1c001;accstat:1;tray:98
sticky.off=msgs:0/1c000;q103:1,61166,0,8000;accstat:0;tray:81
sticky.later=msgs:;q103:1,61166,0,8000;accstat:0;tray:81
mouse.numlock=0
mouse.on=msgs:0/8040 2/1;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.right=msgs:2/2;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.both=msgs:2/3;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.left=msgs:2/1;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.hold=msgs:2/9;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.release=msgs:2/1;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.right2=msgs:2/2;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.hold_right=msgs:2/6;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.release_right=msgs:2/2;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.left2=msgs:2/1;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.numlock=msgs:2/1;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.numlock2=msgs:2/11;q103:1,61166,0,1c040;accstat:1;tray:98
mouse.no_indicator=msgs:2/11 0/1c040;q103:1,61166,0,1c040;accstat:0;tray:81
mouse.off=msgs:0/1c000;q103:1,61166,0,8000;accstat:0;tray:81
filter.on=msgs:0/8100 2/1;q103:1,61166,0,1c100;accstat:1;tray:98
filter.off=msgs:0/1c000;q103:1,61166,0,8000;accstat:0;tray:81
filter.later=msgs:;q103:1,61166,0,8000;accstat:0;tray:81
hotkey.ready=msgs:0/8000;q103:1,61166,0,8000;accstat:0;tray:81
hotkey.on=msgs:;q103:1,61166,0,8000;accstat:0;tray:81
hotkey.accstat=msgs:;q103:1,61166,0,8000;accstat:0;tray:81
hotkey.off=msgs:;q103:1,61166,0,8000;accstat:0;tray:81
hotkey.later=msgs:;q103:1,61166,0,8000;accstat:0;tray:81
unregister=1,61166,eeeeeeee,other,other
unregistered.on=msgs:;q103:1,61166,0,1c001;accstat:1;tray:98
unregistered.shift=msgs:;q103:1,61166,0,1c001;accstat:1;tray:98
unregistered.off=msgs:;q103:1,61166,0,8000;accstat:0;tray:81
code100=1,0,61166,400,eeeeeeee,eeeeeeee,eeeeeeee
code101=1,0,61166,30,2,2,1f4
code102=1,0,61166,8000,eeeeeeee,eeeeeeee,eeeeeeee
code103=1,0,61166,0,8000,eeeeeeee,eeeeeeee
code105=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code106=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code107=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code108=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code109=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code10a=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code10b=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code10c=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code10d=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code10e=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
code10f=1,0,61166,eeeeeeee,eeeeeeee,eeeeeeee,eeeeeeee
MEASURE_DONE
"""
# Where Neo98 differs, and why:
# - the hot key of StickyKeys shows its confirmation box (SKF_CONFIRMHOTKEY,
#   docs/ACCESSIBILITY.md), and StickyKeys stays off unless it is answered
#   with OK. Here Esc answers it three seconds after the five presses of
#   each hot key;
#   under QEMU nothing answered it, and the box was still open when the
#   fixture pressed Shift without its registration: Windows latched nothing
#   then, while Neo98 latches Shift.
# - Windows posts the state of MouseKeys once more, a second or more later,
#   when Num Lock makes it inactive (2/11 before the features of the next
#   step); Neo98 posts it once.
# - control code 101h answers four numbers in Windows (30h, 2, 2, 1F4h) whose
#   meaning was not found; Neo98 writes nothing.
KNOWN_PREFIX = ('unregistered.shift=', 'mouse.no_indicator=', 'code101=')

# The keys of each request of the fixture: the modifiers by their left or
# right virtual key (keydown, keyup: the host gives them so from the state of
# its modifiers), the others as SDL scancodes (USB usages), the way of a real
# key, so that the keypad's keys come as the keypad's.
SHIFT, RSHIFT, CTRL, RCTRL, ALT, RALT, ESC = 'a0', 'a1', 'a2', 'a3', 'a4', 'a5', '1b'
A, KP_DIVIDE, KP_MULTIPLY, KP_MINUS, NUM_LOCK, KP_0, KP_PERIOD = 4, 84, 85, 86, 83, 98, 99
KEYS = [[SHIFT], [SHIFT], [SHIFT], [RSHIFT], [A], [CTRL], [ALT], [A], [RCTRL], [A], [RALT], [A],
        [KP_MINUS], [KP_MULTIPLY], [KP_DIVIDE], [KP_0], [KP_PERIOD], [KP_MINUS], [KP_0], [KP_PERIOD],
        [KP_DIVIDE], [NUM_LOCK], [NUM_LOCK], [SHIFT] * 5 + [None, ESC], [SHIFT] * 5 + [None, ESC], [SHIFT]]
# The pictures the fixture asks for, after which request, and the small
# bitmap of ACCSTAT.EXE the tray shows then: StickyKeys with nothing held,
# Shift latched and locked (the indicator shows the two alike), MouseKeys
# with the left button chosen, held, after Num Lock, FilterKeys.
SHOTS = {'sticky': (0, 200), 'shift': (1, 201), 'locked': (2, 201), 'mouse': (12, 209), 'held': (16, 211),
         'numlock': (22, 209), 'filter': (23, 222)}


def small_bitmaps(exe: Path):
    """The black pixels of each 16x16 bitmap of one bit in ACCSTAT.EXE."""
    data = exe.read_bytes()
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    sections = struct.unpack_from('<H', data, pe + 6)[0]
    optional = struct.unpack_from('<H', data, pe + 20)[0]
    table = pe + 24 + optional
    rva = struct.unpack_from('<I', data, pe + 24 + 112)[0]  # the resource directory

    def offset(address):
        for i in range(sections):
            size, virtual, raw_size, raw = struct.unpack_from('<IIII', data, table + 40 * i + 8)
            if virtual <= address < virtual + max(size, raw_size):
                return raw + address - virtual
        raise ValueError(address)

    base = offset(rva)

    def entries(at):
        named, ids = struct.unpack_from('<HH', data, base + at + 12)
        for i in range(named + ids):
            name, target = struct.unpack_from('<II', data, base + at + 16 + 8 * i)
            yield name, target

    result = {}
    for kind, types in entries(0):
        if kind != 2:
            continue
        for number, languages in entries(types & 0x7fffffff):
            _, leaf = next(entries(languages & 0x7fffffff))
            address, size = struct.unpack_from('<II', data, base + leaf)
            bitmap = data[offset(address):offset(address) + size]
            header, width, height, _, bits = struct.unpack_from('<IiiHH', bitmap, 0)
            if (width, height, bits) != (16, 16, 1):
                continue
            palette = [bitmap[header + 4 * i:header + 4 * i + 3] for i in range(2)]
            rows = bitmap[header + 8:]
            black = set()
            for y in range(16):
                row = rows[(15 - y) * 4:(15 - y) * 4 + 4]
                for x in range(16):
                    if palette[(row[x // 8] >> (7 - x % 8)) & 1] == b'\0\0\0':
                        black.add((x, y))
            result[number] = frozenset(black)
    return result


def tray_bitmaps(picture: Path, bitmaps):
    """The bitmaps whose black pixels stand in the taskbar of the picture."""
    data = picture.read_bytes()
    parts = data.split(b'\n', 3)
    width, height = map(int, parts[1].split())
    pixels = parts[3]
    black = {(x, y) for y in range(height - 32, height) for x in range(width // 2, width)
             if pixels[(y * width + x) * 3:(y * width + x) * 3 + 3] == b'\0\0\0'}
    found = []
    for number, shape in bitmaps.items():
        if not shape:
            continue
        ax, ay = min(shape)
        for x, y in black:
            ox, oy = x - ax, y - ay
            if {(i, j) for i in range(16) for j in range(16) if (ox + i, oy + j) in black} == shape:
                found.append(number)
                break
    return sorted(found)


def normal(line: str, start_tray: int) -> str:
    """The tray as its growth over the first line."""
    match = re.search(r';tray:(-?\d+)$', line)
    if not match:
        return line
    return line[:match.start()] + f';tray:+{int(match[1]) - start_tray}'


def main():
    out = neo98.output_directory('enable-vxd')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive, registry = first_logon.clone(out / 'session')
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    plain_fixture.build('enable_vxd_fixture.c', drive / 'ENVXD.EXE', ('kernel32', 'user32'))
    folder = drive / 'ENVXD'
    steps = ['0:wait=Shell_TrayWnd', '3:guestopen=C:\\ENVXD.EXE']
    shots = {after: name for name, (after, _) in SHOTS.items()}
    for request, keys in enumerate(KEYS):
        if request in shots:
            name = shots[request]
            steps += [f'0:waitfile={folder}/{name}.SHT', f'0.5:shot={out}/{name}.ppm']
        steps.append(f'0:waitfile={folder}/K{request + 1}.REQ')
        at = 0.3
        for key in keys:
            if key is None:  # a pause: the box of the hot key comes
                at += 3
                continue
            if isinstance(key, str):
                steps += [f'{at:.1f}:keydown={key}', f'{at + 0.1:.1f}:keyup={key}']
            else:
                steps += [f'{at:.1f}:sdlkey={key},1', f'{at + 0.1:.1f}:sdlkey={key},0']
            at += 0.3
    steps += [f'0:waitfile={folder}/END.REQ', '2:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US',
               NEO98_HOST_INPUT=';'.join(steps), NEO98_HOST_DEADLINE='420', NEO98_SETTINGS_DIR=str(out / 'settings'),
               NEO98_LOG_DIR=str(out / 'logs'), NEO98_TEST_CAMERA='none')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_TRACE_CALLS_FROM', 'NEO98_TRACE_PAINT', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    with (out / 'host.log').open('w') as log:
        subprocess.run([str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'), '--system-tree',
                        '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--drive-c', str(drive), '--registry', str(registry),
                        '--desktop', '800x600', '--crash-report-dir', str(out / 'reports')], cwd=ROOT, env=env,
                       stdout=log, stderr=subprocess.STDOUT, timeout=600)
    written = win98_c.path('C:\\ENVXD\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    expected = EXPECTED.strip('\n').split('\n')
    tray = lambda lines: int(next((re.search(r';tray:(-?\d+)$', l)[1] for l in lines if l.startswith('start=')), 0))
    failed = gaps = 0
    for index, line in enumerate(expected):
        have = got[index] if index < len(got) else None
        okay = have is not None and normal(have, tray(got)) == normal(line, tray(expected))
        known = not okay and line.startswith(KNOWN_PREFIX)
        failed += not okay and not known
        gaps += known
        print(f"{'ok  ' if okay else 'gap ' if known else 'FAIL'} {line}")
        if not okay:
            print(f'     Neo98: {have}')
    accstat = win98_c.path('C:\\WINDOWS\\ACCSTAT.EXE', win98_c.use_pristine())  # the Windows tree
    bitmaps = small_bitmaps(accstat) if accstat else {}
    for name, (_, number) in SHOTS.items():
        picture = out / f'{name}.ppm'
        found = tray_bitmaps(picture, bitmaps) if picture.is_file() and bitmaps else None
        okay = found == [number]
        failed += not okay
        print(f"{'ok  ' if okay else 'FAIL'} the tray shows ACCSTAT's bitmap {number} ({name}): {found}")
    print(f'{len(expected) - gaps - failed + len(SHOTS)} checks as Windows 98 SE, {gaps} known gaps, '
          f'{failed} failed; log {out / "host.log"}')
    subprocess.run(['rm', '-rf', str(out / 'session')])
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
