#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Sort keys and comparisons of locales with a sort order of their own agree.

Runs tools/test_sort_order_native.cpp over the CP_1252.NLS of drive C:.

    python3 tools/test_sort_order_native.py
"""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import win98_c  # noqa: E402


def main():
    drive = win98_c.use_pristine()
    table = win98_c.path('C:\\WINDOWS\\SYSTEM\\CP_1252.NLS', drive)
    if not table:
        raise SystemExit(f'No C:\\WINDOWS\\SYSTEM\\CP_1252.NLS on {drive}')
    with tempfile.TemporaryDirectory() as out:
        runner = Path(out) / 'sort-order'
        subprocess.run(['clang++', '-std=c++17', '-g', '-fsanitize=address,undefined',
                        str(ROOT / 'tools/test_sort_order_native.cpp'), str(ROOT / 'src/win98_nls.cpp'),
                        *(['-liconv'] if sys.platform == 'darwin' else []), '-o', str(runner)], check=True)
        return subprocess.run([str(runner), str(table)]).returncode


if __name__ == '__main__':
    raise SystemExit(main())
