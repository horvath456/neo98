#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Mouse trails: offered, stored where Windows 98 keeps them, and drawn.

"Pointer trail" on the Motion page of the Mouse applet is greyed unless
SPI_GETMOUSETRAILS answers TRUE, which USER does when the display driver
draws trails; the driver of Windows 98 in QEMU does. SPI_SETMOUSETRAILS
gives the driver the count and, with SPIF_UPDATEINIFILE, stores it as
"MouseTrails" in HKEY_CURRENT_CONFIG\\Display\\Settings, where USER reads it
at its start. The driver leaves the pointer's picture behind at every move,
up to the count less one, and takes the oldest away at each tick of the PC
timer (55 ms) that finds the pointer where it was at the tick before: a
moving pointer draws a trail, a resting one is alone again within a few
ticks. Measured in Windows 98 SE under QEMU.

tools/mouse_trails_fixture.c in two sessions of neo98-kms:

  set 5  the answers before and after, the broadcast, the stored value; then
         the pointer moves in steps of 14 pixels every 30 ms over a grey
         window: a picture during the moves shows five arrows, one half a
         second after the last move a single one
  get    a new session answers 5
  depth16 set 5  the walk again in a mode of 16 bits per pixel, which the
         display converts into the host's frame, as it does a DirectDraw
         mode of a program's: the same five arrows and one (Neo98 drew no
         trail in such a mode)
  applet Mouse, Motion: "Show pointer trails" is offered; ticked, the page
         sets the trail of its slider (7) at once, and OK stores it

    build/analysis-venv/bin/python tools/test_mouse_trails_host.py [--no-build]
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
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402
from PIL import Image  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/mouse-trails'
Y, STEP, MOVES = 300, 14, 16
POSITIONS = [100 + STEP * i for i in range(MOVES)]


def arrows(path):
    """The positions of the walk where an arrow is drawn: its tip black, a
    pixel inside it white, on the grey of the window."""
    image = Image.open(path).convert('RGB')
    return [x for x in POSITIONS
            if image.getpixel((x, Y)) == (0, 0, 0) and image.getpixel((x + 1, Y + 3)) == (255, 255, 255)]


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
    subprocess.run(['cp', '-a', '--reflink=auto', str(pristine), str(drive)], check=True)
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/mouse_trails_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32', '-lgdi32',
                    '-ladvapi32', '-o', str(drive / 'TRAILS.EXE')], check=True)
    logs, reports = [], {}

    def session(command, steps, exe='C:\\TRAILS.EXE', size='640x480', key=None):
        env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_KMS_OUTPUT='image:' + size,
                   NEO98_HOST_INPUT=';'.join(steps), NEO98_TRACE_SETTINGS='1')
        for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD'):
            env.pop(variable, None)
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', size, '--exe', exe,
                                 '--command', command, '--time-limit', '60'],
                                cwd=ROOT, env=env, capture_output=True, text=True, timeout=120)
        logs.append(f'---- {command}: {result.returncode}\n{result.stdout}{result.stderr}')
        if key:
            report = win98_c.path('C:\\TRAILS.TXT', drive)
            reports[key] = report.read_text(errors='replace').splitlines() if report else []
        return result.returncode

    steps = ['0:wait=|MouseTrails ready', '0:idle=300', f'0:move=40,{Y}', '0:idle=300']
    at = 0.0
    for x in POSITIONS:
        at += 0.03
        steps.append(f'{at:.2f}:move={x},{Y}')
    walk = steps[:]
    steps += [f'{at + 0.01:.2f}:shot={WORK / "moving.png"}', f'{at + 0.6:.2f}:shot={WORK / "resting.png"}',
              f'{at + 0.7:.2f}:key=51']
    # The same walk in a mode of 16 bits per pixel, which goes converted into
    # the host's frame (as a DirectDraw mode of a program's does).
    walk16 = walk + [f'{at + 0.01:.2f}:shot={WORK / "moving16.png"}', f'{at + 0.6:.2f}:shot={WORK / "resting16.png"}',
                     f'{at + 0.7:.2f}:key=51']
    try:
        codes = [session('TRAILS.EXE set 5', steps, key='set'), session('TRAILS.EXE get', [], key='get'),
                 session('TRAILS.EXE depth16 set 5', walk16, key='depth16')]
        # Mouse, Motion (the third page): "Show pointer trails" (at 104,186 in
        # the sheet, which opens where USER places a window by default) and
        # OK, twice: the box is ticked for the stored 5 and goes off, then on
        # again.
        page = ['0:wait=#32770|Mouse Properties', '0:idle=500', '0.3:ctrl=09', '0.3:idle=300', '0.4:ctrl=09',
                '0.4:idle=500', '0.5:click=104,186@#32770|Mouse Properties', '0.5:idle=300', '0.7:key=0d',
                '0.7:idle=500', '1:quit=1']
        for name in ('off', 'on'):
            codes.append(session('CONTROL.EXE MAIN.CPL', page, exe='C:\\WINDOWS\\CONTROL.EXE', size='800x600'))
            codes.append(session('TRAILS.EXE get', [], key=name))
    finally:
        (WORK / 'log.txt').write_text('\n'.join(logs))
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)
    moving = arrows(WORK / 'moving.png') if (WORK / 'moving.png').is_file() else []
    resting = arrows(WORK / 'resting.png') if (WORK / 'resting.png').is_file() else []
    moving16 = arrows(WORK / 'moving16.png') if (WORK / 'moving16.png').is_file() else []
    resting16 = arrows(WORK / 'resting16.png') if (WORK / 'resting16.png').is_file() else []
    stops = [line for line in '\n'.join(logs).splitlines() if 'timed out' in line or 'CRASHREPORT' in line]
    # The page switches the trail on at once when the box is ticked, and
    # stores it with OK.
    def page_sets(index):
        return [line.split('action=', 1)[1].replace('pointer=00000000 ', '') for line in logs[index].splitlines()
                if 'SystemParametersInfo action=93 ' in line] if len(logs) > index else []
    off, on = page_sets(3), page_sets(5)
    first = reports.get('set', [])
    checks = {
        f'the sessions ran without a stop or a missed wait: {codes} {stops[:2]}': codes == [0] * 7 and not stops,
        f'SPI_GETMOUSETRAILS answers TRUE, as for a display driver that draws trails: {first[:1]}':
            first[:1] == ['get r=1 value=0'],
        f'SPI_SETMOUSETRAILS answers TRUE and broadcasts its action: {first[1:2]}':
            first[1:2] == ['set r=1 changes=1 action=93'],
        f'and the count is answered at once and stored in HKEY_CURRENT_CONFIG: {first[2:4]}':
            first[2:4] == ['get r=1 value=5', 'stored=5'],
        f'a new session answers it: {reports.get("get")}': reports.get('get') == ['get r=1 value=5', 'stored=5'],
        f'a moving pointer draws five arrows, the newest at the pointer: {moving}':
            moving == POSITIONS[-5:],
        f'a resting one is alone again: {resting}': resting == POSITIONS[-1:],
        f'the same in a mode of 16 bits per pixel, shown converted: {moving16} {resting16} '
        f'{reports.get("depth16", [""])[:1]}': moving16 == POSITIONS[-5:] and resting16 == POSITIONS[-1:]
        and (reports.get('depth16') or [''])[0] == 'depth16 r=0',
        f'the Motion page shows the stored trail, switches it off at once and stores that: {off} {reports.get("off")}':
            off == ['93 param=0 flags=0 result=1', '93 param=0 flags=3 result=1']
            and reports.get('off') == ['get r=1 value=0', 'stored=0'],
        f'and on again with the length of its slider, 7 when none is stored: {on} {reports.get("on")}':
            on == ['93 param=7 flags=0 result=1', '93 param=7 flags=3 result=1']
            and reports.get('on') == ['get r=1 value=7', 'stored=7'],
    }
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Pictures and log in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'mouse trails host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
