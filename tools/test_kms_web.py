#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""How the browser view of neo98-kms (tools/host_kms/web.h) sends a picture of
few colours with a moving photo in it (tools/test_kms_web.cpp, no Windows).

  moving  the photo comes as JPEG, the rest of the screen as it is
  still   a photo that stands still becomes exact, and nothing follows then
  flat    a rectangle of one colour comes as it is
  sound   a tone arrives sample for sample and in time, silence costs nothing
  exact   with NEO98_KMS_WEB_QUALITY=0 there is no JPEG at all

    build/analysis-venv/bin/python tools/test_kms_web.py
"""
import sys
from test_support import skip
if sys.platform != 'linux':
    skip('this test requires the Linux host')
import math
import os
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import neo98  # noqa: E402
import native_app  # noqa: E402
from test_kms_web_host import KEY, connect, free_port  # noqa: E402

try:
    from PIL import Image  # noqa: F401
except ImportError:
    skip('this test reads JPEG with Pillow')
A, S, D, F, H, Q = 0x04, 0x16, 0x07, 0x09, 0x0b, 0x14
WIDTH, HEIGHT = 800, 600


def main():
    out = ROOT / 'build/kms-web'
    out.mkdir(parents=True, exist_ok=True)
    env = neo98.tool_environment()
    flags, libs = native_app.jpeg()
    if not flags:
        skip('this test needs libjpeg-turbo')
    binary, picture = out / 'test', out / 'picture.raw'
    glib = [subprocess.check_output(['pkg-config', kind, 'glib-2.0', 'libinput', 'libudev'], text=True, env=env).split()
            for kind in ('--cflags', '--libs')]
    subprocess.run(['clang++', '-std=c++17', '-O2', *flags, *glib[0], str(ROOT / 'tools/test_kms_web.cpp'), *glib[1], *libs, '-lz',
                    '-lpthread', '-o', str(binary)], env=env, check=True)

    def truth(page):
        picture.unlink(missing_ok=True)
        page.key(F)
        for _ in range(100):
            page.receive(0.02)
            if picture.exists() and picture.stat().st_size == WIDTH * HEIGHT * 4:
                break
        data = picture.read_bytes()
        rgba = bytearray(b'\xff' * len(data))
        rgba[0::4], rgba[1::4], rgba[2::4] = data[2::4], data[1::4], data[0::4]
        return bytes(rgba)

    def errors(page):
        """The mean difference in the photo, and the pixels that differ beside it."""
        # Before the key of truth(): a message of the browser may bring more.
        shown = bytes(page.rows)
        right, inside, beside = truth(page), 0, 0
        for y in range(HEIGHT):
            row = slice(y * WIDTH * 4, (y + 1) * WIDTH * 4)
            a, b = right[row], shown[row]
            if a == b:
                continue
            for x in range(WIDTH):
                p, q = a[x * 4:x * 4 + 3], b[x * 4:x * 4 + 3]
                # JPEG is in whole tiles of 32 pixels around the photo.
                if 128 <= x < 672 and 64 <= y < 480:
                    inside += sum(abs(i - j) for i, j in zip(p, q))
                elif p != q:
                    beside += 1
        return inside / (500 * 380 * 3), beside

    for quality in ('85', '0'):
        port = free_port()
        host = subprocess.Popen([str(binary), str(picture)], env=dict(env, NEO98_KMS_WEB=str(port), NEO98_KMS_WEB_KEY=KEY,
                                                                      NEO98_KMS_WEB_QUALITY=quality))
        try:
            page = connect(port, host)
            page.receive(0.5)
            assert page.pictures and not page.photos, 'The desktop has too few colours for JPEG'
            assert bytes(page.rows) == truth(page), 'The desktop is not exact'
            page.key(A)
            page.receive(1.5)
            moved, photos, sent = page.pictures, page.photos, page.bytes
            assert moved > 10, f'only {moved} pictures'
            if quality == '0':
                assert not photos, 'JPEG in spite of NEO98_KMS_WEB_QUALITY=0'
            else:
                assert photos > moved / 2, f'{photos} JPEG pictures in {moved}'
            page.key(S)
            page.receive(0.2)
            mean, beside = errors(page)
            assert mean < (8 if photos else 0.001) and not beside, f'moving: the photo is off by {mean:.1f}, {beside} pixels beside it'
            page.receive(1.5)
            assert errors(page) == (0, 0), f'still: {errors(page)}'
            count = page.pictures
            page.receive(0.5)
            assert page.pictures == count, 'still: pictures without a change'
            photos = page.photos
            page.key(D)
            page.receive(0.3)
            assert page.pictures > count and page.photos == photos, 'flat: no picture, or one as JPEG'
            assert errors(page) == (0, 0), 'flat: not exact'
            print(f'quality {quality}: {moved} pictures, {sent // moved // 1024} KB each, off by {mean:.1f} while moving')
            page.sound = b''
            page.receive(0.3)
            assert not page.sound, 'silence is sent on and on'
            page.key(H)
            page.receive(1.2)
            tone = [round(8000 * math.sin(i * side % 100 * 2 * math.pi / 100)) for i in range(100) for side in (1, 2)]
            samples = memoryview(page.sound).cast('h').tolist()
            start = next(i for i, v in enumerate(samples) if v) // 2048 * 2048
            heard = len(samples) - start
            assert 40000 < heard / 2 < 62000, f'{heard // 2} frames in 1.2 s'
            assert samples[start:] == (tone * (heard // 200 + 1))[:heard], 'the tone is not what was played'
            page.key(H)
            page.receive(0.9)
            page.sound = b''
            page.receive(0.3)
            assert not page.sound, 'silence after the tone is sent on and on'
            page.key(Q)
        finally:
            time.sleep(0.2)
            host.terminate()
            host.wait(20)
    print('KMS WEB PASS: moving, still, flat, sound, exact')


if __name__ == '__main__':
    main()
