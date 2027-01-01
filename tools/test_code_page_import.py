#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Neo98 takes a CP_*.NLS file by its tables and not by its length.

Setup programs replace these files with their own edition: Office XP puts a
CP_1252.NLS of 9938 bytes in the place of Windows 98 SE's 9866, and Windows
starts with it. test_code_page_import.cpp makes a code page of its own, so the
test needs no file of Windows.
"""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402


def main():
    out = neo98.output_directory('code-page-import')
    binary = out / 'test'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all', '-DNEO98_RUNTIME_CONTENT', str(ROOT / 'tools/test_code_page_import.cpp'),
                    str(ROOT / 'src/win98_nls.cpp'), *(['-liconv'] if sys.platform == 'darwin' else []),
                    '-o', str(binary)], cwd=ROOT, check=True)
    subprocess.run([str(binary)], check=True, timeout=60)


if __name__ == '__main__':
    main()
