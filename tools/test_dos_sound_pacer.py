#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The pacer of a DOS machine's sound never cracks (tools/test_dos_sound_pacer.cpp),
under ASan/UBSan."""
from pathlib import Path
import shutil
import subprocess
import sys

if __name__ == '__main__' and not shutil.which('clang++'):
    print('SKIP: needs clang++')
    sys.exit(77)

ROOT = Path(__file__).resolve().parents[1]
out = ROOT / 'build/dos-sound-pacer'
out.mkdir(parents=True, exist_ok=True)
flags = ['-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-I', str(ROOT / 'src')]
subprocess.run(['clang++', *flags, '-c', str(ROOT / 'tools/test_dos_sound_pacer.cpp'), '-o', str(out / 'test.o')],
               check=True, stdin=subprocess.DEVNULL)
subprocess.run(['clang++', *flags, str(out / 'test.o'), '-o', str(out / 'test')], check=True, stdin=subprocess.DEVNULL)
subprocess.run([str(out / 'test')], check=True, stdin=subprocess.DEVNULL)
