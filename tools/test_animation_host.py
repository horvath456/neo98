#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The caption that flies and the menu that slides, with "Animate windows, menus and lists" on and off.

Measured in Windows 98 SE under QEMU, frame by frame (docs/CONTROL-PANEL.md,
Display, Effects):

  - DrawAnimatedRects with IDANI_CAPTION draws the window's caption, one
    pixel lower than SM_CYCAPTION, at the caption of the first rectangle
    (inside its border) and moves it for 250 ms in a straight line, its
    width with it, to the second; it answers TRUE. IDANI_OPEN and
    IDANI_CLOSE answer TRUE and draw nothing. Without "MinAnimate"
    (SPI_SETANIMATION) all three answer FALSE and nothing moves.
  - A popup menu slides in for 175 ms from its top left corner, the far
    corner of the menu first, when the menu animation of the preferences
    mask is on, and appears at once when it is off.

tools/animation_fixture.c samples the screen from a second thread while
both run, in neo98-kms at 800 by 600.

    build/analysis-venv/bin/python tools/test_animation_host.py [--no-build]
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
WORK = ROOT / 'build/animation'
FIRST_CAPTION = (154, 124, 445, 141)   # inside the border of 150,120-450,320, eighteen rows
FULL_MENU = (310, 210, 453, 351)


def parse(lines):
    """For each pass: the answers of DrawAnimatedRects and the frames of each sample."""
    passes, current = {}, None
    for line in lines:
        if line.startswith('pass '):
            current = passes.setdefault(line.split()[1], {'rects': {}, 'caption': [], 'menu': []})
        elif current is None:
            continue
        elif line.startswith('rects '):
            idani, r, took = (int(v) for v in re.findall(r'=(-?\d+)', line))
            current['rects'][idani] = (r, took)
        elif line.startswith('frame '):
            name = line.split()[1]
            t, l, top, right, bottom, count = (int(v) for v in re.findall(r'-?\d+', line.split(' ', 2)[2]))
            current[name].append((t, (l, top, right, bottom), count))
    return passes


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
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/animation_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32', '-lgdi32',
                    '-o', str(drive / 'ANIMATE.EXE')], check=True)
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KMS_OUTPUT='image:800x600')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '800x600', '--exe',
                                 'C:\\ANIMATE.EXE', '--time-limit', '90'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=150)
        (WORK / 'log.txt').write_text(result.stdout + result.stderr)
        report = win98_c.path('C:\\ANIMATE.TXT', drive)
        lines = report.read_text(errors='replace').splitlines() if report else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)
    (WORK / 'ANIMATE.TXT').write_text('\n'.join(lines) + '\n')
    passes = parse(lines)
    on, off = passes.get('on', {}), passes.get('off', {})
    rects_on, rects_off = on.get('rects', {}), off.get('rects', {})
    caption = [frame for frame in on.get('caption', []) if frame[2]]
    caption_tops = [box[1] for _, box, _ in caption]
    caption_widths = [box[2] - box[0] for _, box, _ in caption]
    menu = [frame for frame in on.get('menu', []) if frame[2]]
    menu_off = [frame for frame in off.get('menu', []) if frame[2]]
    checks = {
        f'the host ran: {result.returncode}': result.returncode == 0,
        f'with MinAnimate IDANI_OPEN and IDANI_CLOSE answer TRUE at once: {rects_on.get(1)} {rects_on.get(2)}':
            rects_on.get(1, (0, 999))[0] == 1 and rects_on.get(2, (0, 999))[0] == 1
            and rects_on[1][1] < 100 and rects_on[2][1] < 100,
        f'IDANI_CAPTION answers TRUE after 250 ms: {rects_on.get(3)}':
            rects_on.get(3, (0, 0))[0] == 1 and 240 <= rects_on[3][1] <= 600,
        f'the caption starts at the window\'s caption, eighteen rows high: {caption[:1]}':
            bool(caption) and all(box[3] - box[1] == 17 for _, box, _ in caption)
            and caption[0][1][1] < 160 and abs(caption[0][1][0] - FIRST_CAPTION[0]) < 8,
        f'it moves down and narrows in {len(caption)} pictures: tops {caption_tops} widths {caption_widths}':
            len(caption) >= 4 and caption_tops == sorted(caption_tops) and caption_widths == sorted(caption_widths, reverse=True)
            and caption_tops[-1] > 400,
        f'and nothing of it stays: {on.get("caption", [])[-1:]}':
            bool(on.get('caption')) and on['caption'][-1][2] == 0,
        f'without MinAnimate DrawAnimatedRects answers FALSE at once for all three: {rects_off}':
            all(rects_off.get(i, (1, 999))[0] == 0 and rects_off[i][1] < 100 for i in (1, 2, 3)),
        f'and draws nothing: {[f for f in off.get("caption", []) if f[2]][:2]}':
            not [f for f in off.get('caption', []) if f[2]],
        f'the menu slides in from its top left corner in {len(menu)} pictures: {[b for _, b, _ in menu[:4]]}':
            len(menu) >= 3 and all(b[0] == 310 and b[1] == 210 for _, b, _ in menu) and menu[0][1] != FULL_MENU
            and menu[-1][1] == FULL_MENU,
        f'without the menu animation it is there at once: {[b for _, b, _ in menu_off[:2]]}':
            bool(menu_off) and menu_off[0][1] == FULL_MENU,
    }
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Log in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'animation host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
