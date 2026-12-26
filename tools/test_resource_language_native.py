#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The language of a resource, against the answers of a Spanish Windows 98 SE.

    python3 tools/test_resource_language_native.py
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    with tempfile.TemporaryDirectory() as out:
        runner = Path(out) / 'resource-language'
        subprocess.run(['clang++', '-std=c++17', '-g', '-fsanitize=address,undefined',
                        str(ROOT / 'tools/test_resource_language_native.cpp'), '-o', str(runner)], check=True)
        return subprocess.run([str(runner)]).returncode


if __name__ == '__main__':
    raise SystemExit(main())
