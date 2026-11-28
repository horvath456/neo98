#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The animated cursor files of a pointer scheme: chunks, frames and steps.

Builds tools/test_animated_cursor.cpp against src/win98_animated_cursor.h
with AddressSanitizer and UndefinedBehaviorSanitizer and runs it: a file with
an INFO list, a sequence and rates of its own; one without them; and the
files USER refuses (more steps than frames, a sequence beyond the frames,
frames that are not icons, missing icon chunks, a chunk longer than the file,
another RIFF form, a cut file).

    build/analysis-venv/bin/python tools/test_animated_cursor.py
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402


def main():
    out = neo98.output_directory('animated-cursor')
    binary = out / 'test-animated-cursor'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    str(ROOT / 'tools/test_animated_cursor.cpp'), '-o', str(binary)],
                   cwd=ROOT, env=neo98.tool_environment(), check=True)
    result = subprocess.run([str(binary)], cwd=ROOT, capture_output=True, text=True)
    print(result.stdout + result.stderr, end='')
    if result.returncode or 'ANIMATED CURSOR PASS' not in result.stdout:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
