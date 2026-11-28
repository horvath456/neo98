#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""host data structures under ASan/UBSan. Run through serial.py."""
from pathlib import Path
import os
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import runner_windows  # noqa: E402
out = ROOT / 'build/explorer-performance-native'
out.mkdir(parents=True, exist_ok=True)
common = ['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer']
# The import index stands alone. The other two runners include src/gdi.cpp
# and src/user.cpp and are built against the rest of the runtime as the
# hosts are; the tables come from setup's drive C: when the runner starts
# (tools/runner_windows.py).
for name, included in [('import_index', None), ('bitmap_provider_edges', 'gdi'), ('explorer_regions', 'user')]:
    binary = out / name
    try:
        source = ROOT / 'tools' / ('test_' + name + '.cpp')
        if included:
            environment, _ = runner_windows.build(out, [source], binary, replaced={included: None})
        else:
            result = subprocess.run(common + [str(source), '-o', str(binary)], cwd=ROOT, capture_output=True, text=True)
            (out / (name + '-build.log')).write_text(result.stdout + result.stderr)
            if result.returncode: print(result.stdout + result.stderr)
            result.check_returncode()
            environment = dict(os.environ, UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
        # The bitmap quota at the 128 MiB of the smallest host, not a quarter
        # of this machine's memory, which the edge test fills (gdi_bitmap.inc).
        environment = dict(environment, NEO98_BITMAP_MEMORY='128')
        result = subprocess.run([str(binary)], cwd=ROOT, capture_output=True, text=True, env=environment)
        (out / (name + '.log')).write_text(result.stdout + result.stderr)
        print(result.stdout + result.stderr, end='')
        result.check_returncode()
    finally:
        shutil.rmtree(str(binary) + '.dSYM', ignore_errors=True)
