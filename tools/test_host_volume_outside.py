#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A file another writer makes in a host folder stays visible to the Windows
side when the Windows side writes in the folder afterwards
(tools/test_host_volume_outside.cpp): the DOS machine writes drive C:
through its own host directory, and a file a DOS program wrote was lost in
about one MS-DOS window of two test runs.

    build/analysis-venv/bin/python tools/test_host_volume_outside.py
"""
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402

out = ROOT / 'build/host-volume-outside'
shutil.rmtree(out, ignore_errors=True)
out.mkdir(parents=True)
binary = out / 'test-host-volume-outside'
subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined',
                str(ROOT / 'tools/test_host_volume_outside.cpp'), *(['-liconv'] if sys.platform == 'darwin' else []),
                '-o', str(binary)],
               check=True, env=neo98.tool_environment(), cwd=ROOT)
drive = out / 'drive'
drive.mkdir()
result = subprocess.run([str(binary), str(drive)], cwd=ROOT, capture_output=True, text=True, timeout=60)
print(result.stdout, end='')
if result.returncode:
    print(result.stderr[-4000:])
sys.exit(result.returncode)
