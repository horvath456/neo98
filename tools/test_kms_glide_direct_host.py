#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""neo98-kms shows the picture of a full-screen Glide program as the GPU drew
it, without reading it back.

tools/glide_fixture.c draws twelve patches, each with another part of the
pixel pipeline, again and again. It runs with the buffers of the GPU
(NEO98_KMS_OUTPUT=gpu-image) and through memory (image), without a gamma of
the card and with one. The program is in the middle of its next picture
whenever one goes to the screen: a patch that is missing was drawn after that.

The copy has the 16 bits of the display mode, the GPU's picture all of its
colours, and the gamma comes before the enlargement there and after it here.
So the pictures may differ by the steps of 16 bits, and a little more along
the edges of the patches.

Needs a GPU with a Vulkan driver that hands out dmabufs.

    build/analysis-venv/bin/python tools/test_kms_glide_direct_host.py [--no-build] [--binary KMS]
"""
import sys as _sys
from test_support import skip as _skip
if _sys.platform != 'linux':
    _skip('this test requires the Linux host')
import shutil as _shutil
if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
    _skip('needs i686-w64-mingw32-gcc')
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
import neo98  # noqa: E402
import plain_fixture  # noqa: E402
from test_media_center_host import read_png  # noqa: E402


def run(binary, out, drive, name, output, exe):
    picture = out / f'{name}.png'
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_GLIDE_SCALE='1',
               NEO98_HOST_INPUT=f'6:shot={picture};7:quit=1')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_KMS_LAYOUT', 'NEO98_TEST_KODI', 'NEO98_VULKAN_PRESENT', 'NEO98_GPU'):
        env.pop(variable, None)
    env.update(NEO98_KMS_OUTPUT=output, NEO98_WIN98_ROOT=str(drive))
    result = subprocess.run([str(binary), '--ram-drive', '--no-registry-file', '--drive', f'D={out}', '--exe', 'D:\\' + exe,
                             '--command', exe, '--time-limit', '40'],
                            cwd=ROOT, env=env, capture_output=True, text=True, errors='replace', timeout=100)
    text = result.stdout + result.stderr
    (out / f'{name}.txt').write_text(text)
    found = re.findall(r'shown without a copy: (\d+)', text)
    return result.returncode, int(found[-1]) if found else 0, read_png(picture) if picture.is_file() else None, text


def far_apart(a, b):
    """The share of the pixels that differ by more than a step of 16 bits."""
    if not a or not b or a[:2] != b[:2]:
        return 1.0
    x, y = a[2], b[2]
    return sum(max(abs(x[i + k] - y[i + k]) for k in range(3)) > 8 for i in range(0, len(x), 3)) / (len(x) / 3)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    if not args.no_build and not args.binary:
        native_app.build_kms_host()
    binary = args.binary or ROOT / 'build/native-app/neo98-kms'
    out = neo98.output_directory('kms-glide-direct')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = plain_fixture.drive_for(out)
    failed = []
    usual = list(plain_fixture.FLAGS)
    for name, gamma in (('PLAIN', '1.0f'), ('GAMMA', '1.3f')):
        plain_fixture.FLAGS = [*usual, '-DINTERACTIVE', '-DDIRECT', f'-DGAMMA={gamma}']
        plain_fixture.build('glide_fixture.c', out / f'{name}.EXE')
        code, shown, direct, text = run(binary, out, drive, f'{name}-direct', 'gpu-image:1280x800', f'{name}.EXE')
        if 'no GPU' in text or 'Vulkan direct presentation' not in text:
            _skip('no Vulkan driver here hands out buffers for the screen')
        copy_code, copied, copy, _ = run(binary, out, drive, f'{name}-copy', 'image:1280x800', f'{name}.EXE')
        share = far_apart(direct, copy)
        # Twelve patches in the picture, or the program never drew.
        colours = len({copy[2][i:i + 3] for i in range(0, len(copy[2]), 3)}) if copy else 0
        good = code == copy_code == 0 and shown > 100 and not copied and share < 0.01 and colours > 8
        print(f'{"PASS" if good else "FAIL"} {name}: {shown} pictures without a copy, {share:.2%} of the pixels differ, {colours} colours')
        if not good:
            failed.append(name)
    if failed:
        raise SystemExit(f'KMS GLIDE DIRECT FAIL: {", ".join(failed)}, see {out}')
    print('KMS GLIDE DIRECT PASS')


if __name__ == '__main__':
    main()
