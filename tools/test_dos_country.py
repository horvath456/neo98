#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""DOS's country, COUNTRY= of CONFIG.SYS and the tables of COUNTRY.SYS (src/win98_dos_country.h).

    python3 tools/test_dos_country.py
"""
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]


def main():
    out = neo98.output_directory('dos-country')
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    binary = out / 'test-dos-country'
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-I', str(ROOT / 'src'),
                    str(ROOT / 'tools/test_dos_country.cpp'), '-o', str(binary)], env=neo98.tool_environment(), check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=60)
    print(result.stdout + result.stderr, end='')
    return 0 if result.returncode == 0 and 'DOS COUNTRY PASS' in result.stdout else 1


if __name__ == '__main__':
    sys.exit(main())
