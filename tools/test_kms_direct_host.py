#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""neo98-kms shows the picture of a full-screen Direct3D program as the GPU
drew it, without reading it back.

DEMO3D.EXE (tools/d3d_demo.c) draws one fixed picture. It runs twice, with the
buffers of the GPU (NEO98_KMS_OUTPUT=gpu-image) and through memory (image);
both screens have the same pixels but the line with the frame rate.

  direct    nearly every picture is shown without a copy, and the screen is
            the one of the copy, with bars, in 16 and in 32 bits
  gamma     with a gamma ramp (key G) the pictures go through memory, and
            are the same again
  switch    NEO98_VULKAN_PRESENT=copy takes the copy on any output

Needs a GPU with a Vulkan driver that hands out dmabufs, and DirectX 7 or
later: the DirectX 9 copy of the Win98 folder (tools/dx9_tree.py) or
--system-tree. Nothing is written there (--ram-drive).

    build/analysis-venv/bin/python tools/test_kms_direct_host.py [--no-build] [--system-tree FOLDER]
"""
import sys as _sys
from test_support import skip as _skip
if _sys.platform != 'linux':
    _skip('this test requires the Linux host')
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import d3d_demo  # noqa: E402
import dx9_tree  # noqa: E402
import native_app  # noqa: E402
from test_media_center_host import read_png  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
OUT = ROOT / 'build/kms-direct-host'


def run(tree, name, output, mode, environment=None):
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob('*.png'):
        old.unlink()
    steps = [f'6:shot={folder}/plain.png', '7:key=47', f'8:shot={folder}/gamma.png', '9:quit=1']
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_GPU_STATS='1', NEO98_HOST_INPUT=';'.join(steps))
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_KMS_LAYOUT', 'NEO98_TEST_KODI', 'NEO98_VULKAN_PRESENT', 'NEO98_GPU'):
        env.pop(variable, None)
    env.update(environment or {}, NEO98_KMS_OUTPUT=output, NEO98_WIN98_ROOT=str(tree))
    result = subprocess.run([str(BINARY), '--ram-drive', '--no-registry-file', '--drive', f'D={d3d_demo.OUT}', '--exe', r'D:\DEMO3D.EXE',
                             '--command', f'DEMO3D.EXE still {mode}', '--time-limit', '40'],
                            cwd=ROOT, env=env, capture_output=True, text=True, errors='replace', timeout=100)
    text = result.stdout + result.stderr
    (folder / 'log.txt').write_text(text)

    def count(pattern):
        found = re.findall(pattern, text)
        return int(found[-1]) if found else 0
    pictures = {p.stem: read_png(p) for p in folder.glob('*.png')}
    return dict(code=result.returncode, direct=count(r'shown without a copy: (\d+)'), readbacks=count(r'readbacks=(\d+)'),
                flips=count(r'D3DDEMO fps=[\d.]+ frame=(\d+)'), pictures=pictures, text=text)


def same(a, b):
    """The pixels that differ below the first line of the overlay."""
    if not a or not b or a[:2] != b[:2]:
        return -1
    width, height, _ = a
    first = height * 24 // 480 * width * 3
    x, y = a[2][first:], b[2][first:]
    return sum(x[i:i + 3] != y[i:i + 3] for i in range(0, len(x), 3)) if x != y else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--system-tree', type=Path)
    args = parser.parse_args()
    if not native_app.native_x64():
        raise SystemExit('neo98-kms is a Linux x64 host.')
    if not args.no_build:
        native_app.build_kms_host()
    tree = args.system_tree or dx9_tree.tree()
    if tree is None:
        _skip(dx9_tree.skip_reason())
    d3d_demo.build()
    failed, checks = [], 0

    def check(name, condition):
        nonlocal checks
        checks += 1
        print(('PASS ' if condition else 'FAIL ') + name, flush=True)
        if not condition:
            failed.append(name)

    for mode in ('32 640x480', '16 800x600'):
        label = mode.replace(' ', '-')
        direct = run(tree, 'direct-' + label, 'gpu-image:1280x800', mode)
        if 'no GPU' in direct['text'] or 'Vulkan direct presentation' not in direct['text']:
            _skip('no Vulkan driver here hands out buffers for the screen')
        copy = run(tree, 'copy-' + label, 'image:1280x800', mode)
        check(f'{mode}: both runs end cleanly', direct['code'] == copy['code'] == 0)
        check(f'{mode}: shown without a copy ({direct["direct"]} pictures of {direct["flips"]} flips)',
              direct['direct'] > 100 and not copy['direct'])
        check(f'{mode}: hardly a picture is read back before the gamma ramp ({direct["readbacks"]}, the copy {copy["readbacks"]})',
              direct['readbacks'] < copy['readbacks'] // 2)
        for name in ('plain', 'gamma'):
            different = same(direct['pictures'].get(name), copy['pictures'].get(name))
            check(f'{mode}: the {name} picture is the one of the copy ({different} pixels differ)', different == 0)
        if copy['pictures'].get('plain') and copy['pictures'].get('gamma'):
            check(f'{mode}: the gamma ramp changes the picture', same(copy['pictures']['plain'], copy['pictures']['gamma']) > 10000)
    off = run(tree, 'switch', 'gpu-image:1280x800', '32 640x480', {'NEO98_VULKAN_PRESENT': 'copy'})
    check('NEO98_VULKAN_PRESENT=copy: no direct picture', off['code'] == 0 and not off['direct'] and off['flips'] > 100)
    if failed:
        raise SystemExit(f'KMS DIRECT FAIL: {len(failed)} of {checks}, see {OUT}')
    print(f'KMS DIRECT PASS: {checks} checks')


if __name__ == '__main__':
    main()
