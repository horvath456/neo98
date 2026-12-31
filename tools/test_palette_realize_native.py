#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A palette changed with SetPaletteEntries is realized again.

    python3 tools/test_palette_realize_native.py
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    with tempfile.TemporaryDirectory() as out:
        runner = Path(out) / 'palette-realize'
        subprocess.run(['clang++', '-std=c++17', '-g', '-fsanitize=address,undefined',
                        '-DNEO98_RUNTIME_CONTENT', str(ROOT / 'tools/test_palette_realize_native.cpp'),
                        '-o', str(runner)], check=True)
        return subprocess.run([str(runner)]).returncode


if __name__ == '__main__':
    raise SystemExit(main())
