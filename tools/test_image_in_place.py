#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The bytes of a loaded DLL lie in the file of drive C: on Linux, not in a
copy per process, and stay what they were when the file is written, cut,
renamed or removed; the next start reads ahead what this one loaded
(tools/test_image_in_place.cpp).

    build/analysis-venv/bin/python tools/test_image_in_place.py
"""
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402

if sys.platform != 'linux':
    print('SKIP: only the Linux hosts show DLL files in place')
    sys.exit(77)
out = ROOT / 'build/image-in-place'
shutil.rmtree(out, ignore_errors=True)
drive = out / 'drive'
drive.mkdir(parents=True)
binary = out / 'test-image-in-place'
subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-Wall', '-Wextra', '-fsanitize=address,undefined', '-I' + str(ROOT / 'src'),
                *(str(ROOT / name) for name in ('tools/test_image_in_place.cpp', 'src/files.cpp', 'src/system_tree.cpp',
                                                'src/volume.cpp')), '-pthread', '-o', str(binary)],
               check=True, env=neo98.tool_environment(), cwd=ROOT)
# What an earlier session left: one file that is still there, one that is not.
old = out / 'OLD.DLL'
old.write_bytes(bytes(50000))
names = out / 'ReadAhead'
names.write_text(f'{old}\n{out}/GONE.DLL\n')
result = subprocess.run([str(binary), str(drive), str(names)], cwd=ROOT, capture_output=True, text=True, timeout=60)
print(result.stdout, end='')
if result.returncode or 'IMAGE IN PLACE PASS' not in result.stdout:
    print(result.stderr[-4000:])
    sys.exit('IMAGE IN PLACE FAILED')
