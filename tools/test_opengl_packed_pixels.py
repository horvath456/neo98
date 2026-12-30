#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""GL_EXT_packed_pixels in the OpenGL of Neo98 (src/opengl_context.cpp): a
pixel in one byte, short or int. Needs a C++ compiler and nothing of Windows.

    python3 tools/test_opengl_packed_pixels.py
"""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    compiler = os.environ.get('CXX') or shutil.which('clang++') or shutil.which('g++') or 'c++'
    out = ROOT / 'build/opengl-packed-pixels'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test_opengl_packed_pixels'
    subprocess.run([compiler, '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                    str(ROOT / 'tools/test_opengl_packed_pixels.cpp'), str(ROOT / 'src/opengl_context.cpp'), '-o', str(binary)], check=True)
    # The program can use the types only if the driver says that it has them.
    names = re.search(r'"NEO98 ICD", "1\.1\.0", "([^"]*)"', (ROOT / 'src/x86_opengl.cpp').read_text())
    listed = names and 'GL_EXT_packed_pixels' in names[1].split()
    if not listed:
        print('FAIL GL_EXT_packed_pixels is not among the extensions')
    return subprocess.run([str(binary)]).returncode or (0 if listed else 1)


if __name__ == '__main__':
    sys.exit(main())
