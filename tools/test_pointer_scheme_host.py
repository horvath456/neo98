#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A pointer scheme changes the pointer of every program, at once and at the next start.

The Pointers page of the Mouse applet writes the file of each cursor under
its name in HKCU\\Control Panel\\Cursors and calls SystemParametersInfo with
SPI_SETCURSORS; USER loads every file (.cur, animated .ani) and shows it in
place of its own cursor of that name. LoadCursor(NULL, IDC_*) keeps handing
out the same handles, and the pointer shows the scheme's picture for them,
also for a cursor that is already on the screen. SetSystemCursor puts a
cursor in the same place. USER reads the stored scheme again at its start.

tools/pointer_scheme_fixture.c in sessions of neo98-kms over one private
copy of drive C:, the pointer drawn into the picture of the screen:

  scheme   the arrow of the window's class, then S: the red cursor of the
           scheme in its place at once, without a move, and the handles the
           program loaded before draw the scheme's cursors; over the right half
           the animated wait cursor, green and blue in turn; Y:
           SetSystemCursor makes the arrow yellow; R: the originals again;
           S once more to keep the scheme
  again    a new session starts with the stored scheme, red and animated
  win16    Program Manager, a 16-bit program, shows the red arrow too
  applet   Mouse, Pointers, the scheme "Animated Hourglasses" (HOURGLAS.ANI and
           APPSTART.ANI, the scheme Windows 98 brings) and OK: the files are
           stored, and the busy pointer of the next session is the animated
           hourglass, a different picture every few tenths of a second

    build/analysis-venv/bin/python tools/test_pointer_scheme_host.py [--no-build] [--keep]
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
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402
from PIL import Image  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/pointer-scheme'
LEFT, RIGHT = (100, 100), (300, 100)  # the pointer over each half of the fixture's window

# 16 colours: black, red, green, blue, yellow
PALETTE = [(0, 0, 0), (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0)] + [(0, 0, 0)] * 11


def cursor_image(colour):
    """32 by 32, four bits: a square of 16 in one colour at the top left, the rest transparent."""
    head = struct.pack('<IiiHHIIiiII', 40, 32, 64, 1, 4, 0, 0, 0, 0, 16, 0)
    palette = b''.join(bytes((b, g, r, 0)) for r, g, b in PALETTE)
    xor = mask = b''
    for row in range(31, -1, -1):
        inside = [row < 16 and column < 16 for column in range(32)]
        xor += bytes(((colour if inside[i] else 0) << 4) | (colour if inside[i + 1] else 0) for i in range(0, 32, 2))
        mask += struct.pack('>I', sum(1 << (31 - column) for column in range(32) if not inside[column]))
    return head + palette + xor + mask


def cursor_file(colour, hot):
    body = cursor_image(colour)
    return struct.pack('<HHH', 0, 2, 1) + struct.pack('<BBBBHHII', 32, 32, 16, 0, hot[0], hot[1], len(body), 22) + body


def chunk(tag, body):
    return tag + struct.pack('<I', len(body)) + body + (b'\0' if len(body) & 1 else b'')


def animated_file():
    """Two frames, green and blue, in three steps of 10, 20 and 30 jiffies: green, blue, blue."""
    frames = [cursor_file(2, (2, 3)), cursor_file(3, (4, 5))]
    sequence, rates = [0, 1, 1], [10, 20, 30]
    head = struct.pack('<9I', 36, len(frames), len(sequence), 0, 0, 0, 0, rates[0], 3)
    body = b'ACON' + chunk(b'anih', head) + chunk(b'rate', struct.pack('<3I', *rates))
    body += chunk(b'seq ', struct.pack('<3I', *sequence))
    body += chunk(b'LIST', b'fram' + b''.join(chunk(b'icon', frame) for frame in frames))
    return b'RIFF' + struct.pack('<I', len(body)) + body


def colours(path, at):
    """How many pixels of the box the pointer at `at` covers are red, green,
    blue, yellow, black or white, and a key of the whole box."""
    image = Image.open(path).convert('RGB')
    found = {'red': 0, 'green': 0, 'blue': 0, 'yellow': 0, 'black': 0, 'white': 0}
    pixels = []
    for y in range(at[1] - 4, at[1] + 20):
        for x in range(at[0] - 4, at[0] + 20):
            r, g, b = image.getpixel((x, y))
            pixels.append((r, g, b))
            name = {(255, 0, 0): 'red', (0, 255, 0): 'green', (0, 0, 255): 'blue', (255, 255, 0): 'yellow',
                    (0, 0, 0): 'black', (255, 255, 255): 'white'}.get((r, g, b))
            if name:
                found[name] += 1
    found['key'] = hash(tuple(pixels))
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--keep', action='store_true', help='keep the copy of the drive')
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
    subprocess.run(['cp', '-a', '--reflink=auto', str(pristine), str(drive)], check=True)
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/pointer_scheme_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32', '-ladvapi32',
                    '-lgdi32', '-o', str(drive / 'POINTER.EXE')], check=True)
    (drive / 'RED.CUR').write_bytes(cursor_file(1, (1, 1)))
    (drive / 'YELLOW.CUR').write_bytes(cursor_file(4, (1, 1)))
    (drive / 'TWO.ANI').write_bytes(animated_file())
    logs = []

    def session(name, exe, command, steps):
        env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_KMS_OUTPUT='image:800x600',
                   NEO98_HOST_INPUT=';'.join(steps))
        for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD'):
            env.pop(variable, None)
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '800x600', '--exe', exe,
                                 '--command', command, '--time-limit', '90'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=150)
        logs.append(f'---- {name}: {result.returncode}\n{result.stdout}{result.stderr}')
        return result.returncode

    def shot(name):
        return f'0.3:shot={WORK / name}.png'

    ready = 'wait=|PointerScheme ready'
    steps = ['0:' + ready, '0:idle=300', f'0:move={RIGHT[0]},{RIGHT[1]}', '0:idle=300', shot('wait'),
             f'0.3:move={LEFT[0]},{LEFT[1]}', '0.3:idle=300', '0.3:' + shot('arrow')[4:],
             '0.4:key=53', '0.4:wait=|PointerScheme S r=1 changes=1 action=87 same=1', '0.4:idle=200', shot('red'),
             f'0.4:move={RIGHT[0]},{RIGHT[1]}', '0.4:idle=200']
    animation = []
    at = 0.4
    for index in range(16):
        animation.append(f'anim-{index:02d}')
        steps.append(f'{at:.2f}:shot={WORK / animation[-1]}.png')
        at += 0.07
    steps += [f'{at:.2f}:move={LEFT[0]},{LEFT[1]}', f'{at:.2f}:key=59',
              f'{at:.2f}:wait=|PointerScheme Y r=1 changes=0 action=0 same=1', f'{at:.2f}:idle=200',
              f'{at + 0.3:.2f}:shot={WORK / "yellow"}.png', f'{at + 0.3:.2f}:key=52',
              f'{at + 0.3:.2f}:wait=|PointerScheme R r=1 changes=1 action=87 same=1', f'{at + 0.3:.2f}:idle=200',
              f'{at + 0.6:.2f}:shot={WORK / "reset"}.png', f'{at + 0.6:.2f}:key=53',
              f'{at + 0.6:.2f}:wait=|PointerScheme S r=1 changes=1 action=87 same=1', f'{at + 0.6:.2f}:key=51']
    try:
        codes = [session('scheme', 'C:\\POINTER.EXE', 'POINTER.EXE', steps)]
        report = win98_c.path('C:\\POINTER.TXT', drive)
        drawn = {line.split()[1]: line.split()[2:] for line in (report.read_text(errors='replace') if report else '').splitlines()
                 if line.startswith('drawn ')}
        again = ['0:' + ready, '0:idle=300', f'0:move={LEFT[0]},{LEFT[1]}', '0:idle=300', shot('again-red'),
                 f'0.3:move={RIGHT[0]},{RIGHT[1]}', '0.3:idle=200']
        at = 0.3
        for index in range(16):
            again.append(f'{at:.2f}:shot={WORK / f"again-anim-{index:02d}"}.png')
            at += 0.07
        again.append(f'{at:.2f}:key=51')
        codes.append(session('again', 'C:\\POINTER.EXE', 'POINTER.EXE', again))
        codes.append(session('win16', 'C:\\WINDOWS\\PROGMAN.EXE', 'PROGMAN.EXE',
                             ['0:wait=Progman', '0:idle=500', '0:move=400,300', '0:idle=300', shot('win16'),
                              '0.6:quit=1']))
        # Mouse, Pointers (the second page), the first scheme with A, OK.
        codes.append(session('applet', 'C:\\WINDOWS\\CONTROL.EXE', 'CONTROL.EXE MAIN.CPL',
                             ['0:wait=#32770|Mouse Properties', '0:idle=500', '0.3:ctrl=09', '0.3:idle=500',
                              '0.4:key=41', '0.4:idle=500', '0.6:key=0d', '0.6:idle=800', '1:quit=1']))
        stored = win98_c.journal(drive).read_bytes() if win98_c.journal(drive).is_file() else b''
        busy = ['0:' + ready, '0:idle=300', f'0:move={RIGHT[0]},{RIGHT[1]}', '0:idle=300']
        at = 0.3
        for index in range(16):
            busy.append(f'{at:.2f}:shot={WORK / f"hourglass-{index:02d}"}.png')
            at += 0.1
        busy.append(f'{at:.2f}:key=51')
        codes.append(session('busy', 'C:\\POINTER.EXE', 'POINTER.EXE', busy))
    finally:
        (WORK / 'log.txt').write_text('\n'.join(logs))
        if not args.keep:
            shutil.rmtree(drive, ignore_errors=True)
            win98_c.journal(drive).unlink(missing_ok=True)
            Path(str(drive) + '.clock').unlink(missing_ok=True)

    def picture(name, at):
        path = WORK / f'{name}.png'
        return colours(path, at) if path.is_file() else {}

    arrow, red, yellow, reset = (picture(n, LEFT) for n in ('arrow', 'red', 'yellow', 'reset'))
    wait = picture('wait', RIGHT)
    hourglass = [picture(f'hourglass-{i:02d}', RIGHT) for i in range(16)]
    hourglass_keys = {f.get('key') for f in hourglass if f}
    frames = [picture(n, RIGHT) for n in animation]
    again_red = picture('again-red', LEFT)
    again_frames = [picture(f'again-anim-{i:02d}', RIGHT) for i in range(16)]
    win16 = picture('win16', (400, 300))
    stops = [line for line in '\n'.join(logs).splitlines()
             if 'no native provider' in line or 'CRASHREPORT' in line or 'not ported' in line or 'timed out' in line]

    def is_arrow(found):
        return found.get('black', 0) >= 20 and found.get('white', 0) >= 20 and not found.get('red')

    def animated(found_frames):
        greens = sum(1 for f in found_frames if f.get('green', 0) >= 100)
        blues = sum(1 for f in found_frames if f.get('blue', 0) >= 100)
        return greens, blues

    checks = {
        f'the sessions ran without a stop or a missed wait: {codes} {stops[:2]}': codes == [0] * 5 and not stops,
        f'before the scheme the pointer is the arrow of USER: {arrow}': is_arrow(arrow),
        f'SPI_SETCURSORS: the arrow already shown turns into the red cursor of the scheme: {red}':
            red.get('red', 0) >= 200,
        'the animated wait cursor of the scheme shows its frames in turn, green and blue: %s' % (animated(frames),):
            all(animated(frames)),
        f'the handles LoadCursor handed out before draw the cursors of the scheme (DrawIconEx): {drawn}':
            drawn.get('S') == ['arrow=ff0000', 'wait1=0000ff'] and drawn.get('Y', [''])[0] == 'arrow=ffff00'
            and drawn.get('R') == drawn.get('-') and drawn.get('-', [''])[0] != 'arrow=ff0000',
        f'SetSystemCursor makes the arrow yellow: {yellow}': yellow.get('yellow', 0) >= 200,
        f'without the values SPI_SETCURSORS gives the original arrow back: {reset}': is_arrow(reset),
        f'a new session starts with the stored scheme: {again_red}': again_red.get('red', 0) >= 200,
        'and its animated cursor: %s' % (animated(again_frames),): all(animated(again_frames)),
        f'a 16-bit program shows the cursor of the scheme too: {win16}': win16.get('red', 0) >= 200,
        'the Pointers page stores the files of "Animated Hourglasses" under HKCU\\Control Panel\\Cursors':
            b'Cursors\x04\x00Wait' in stored and b'hourglas.ani' in stored and b'appstart.ani' in stored,
        f'and the busy pointer is its hourglass, in {len(hourglass_keys)} pictures over 1.6 s':
            len(hourglass) == 16 and all(hourglass) and wait.get('key') not in hourglass_keys
            and len(hourglass_keys) >= 3,
    }
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Pictures and log in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'pointer scheme host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
