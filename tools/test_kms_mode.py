#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The console host takes a fluent screen mode where the preferred one has 30 Hz."""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402

OUT = ROOT / 'build/kms-mode'


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    binary = OUT / 'test-kms-mode'
    subprocess.run(['clang++', '-std=c++20', '-Wall', '-Werror', '-g', str(ROOT / 'tools/test_kms_mode.cpp'), '-o', str(binary)],
                   cwd=ROOT, env=neo98.tool_environment(), check=True)
    subprocess.run([str(binary)], check=True)


if __name__ == '__main__':
    main()
