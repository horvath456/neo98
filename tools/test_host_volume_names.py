#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""A file whose name another program spelled opens under its Windows name.

macOS spells an umlaut as the letter and a combining mark in what the Finder
and many archives write. In a drive C: copied off a PC on a Mac the folder
Startmen\u00fc became "Startmenu" with a control character, and the Start menu
showed Programs empty. The quotes, dashes and the euro sign of code page 1252
became an underscore no file answered to. A folder with thousands of names
that begin alike gets its 8.3 aliases at once
(tools/test_host_volume_names.cpp).

    build/analysis-venv/bin/python tools/test_host_volume_names.py
"""
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402

out = ROOT / 'build/host-volume-names'
shutil.rmtree(out, ignore_errors=True)
out.mkdir(parents=True)
binary = out / 'test-host-volume-names'
subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined',
                str(ROOT / 'tools/test_host_volume_names.cpp'), *(['-liconv'] if sys.platform == 'darwin' else []),
                '-o', str(binary)],
               check=True, env=neo98.tool_environment(), cwd=ROOT)
drive = out / 'drive'
drive.mkdir()
result = subprocess.run([str(binary), str(drive)], cwd=ROOT, capture_output=True, text=True, timeout=60)
print(result.stdout, end='')
if result.returncode:
    print(result.stderr[-4000:])
sys.exit(result.returncode)
