#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The refresh rate somebody chose, for Windows and for the window.

60 Hz unless another rate was chosen, the rates the menu offers on a monitor,
and the line `display.refresh` of settings.ini (tools/test_refresh_rate.cpp).
What a program sees of it is in tools/test_ddraw_flip_pace_host.py.

    build/analysis-venv/bin/python tools/test_refresh_rate.py
"""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402

out = ROOT / 'build/refresh-rate'
out.mkdir(parents=True, exist_ok=True)
binary = out / 'test-refresh-rate'
subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined',
                str(ROOT / 'tools/test_refresh_rate.cpp'), '-o', str(binary)],
               check=True, env=neo98.tool_environment(), cwd=ROOT)
with tempfile.TemporaryDirectory(dir=out) as folder:
    sys.exit(subprocess.run([str(binary), folder], cwd=ROOT, timeout=60).returncode)
