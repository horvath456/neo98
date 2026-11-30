#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check screen saver preview children across processes under ASan and UBSan.

The runner links against the runtime as the hosts are built
(tools/runner_windows.py), as the other native tests do: GDI and USER no
longer link on their own (the DIB engine, the rectangles of Win98 and the
tables generated from drive C: are files of their own).
"""
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from native_app import ROOT  # noqa: E402
import runner_windows  # noqa: E402


def main():
    out = ROOT / 'build/foreign-child'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test-foreign-child'
    environment, _ = runner_windows.build(out, [ROOT / 'tools/test_foreign_child_native.cpp'], binary)
    environment = dict(environment, UBSAN_OPTIONS='halt_on_error=1')
    result = subprocess.run([str(binary)], env=environment, capture_output=True, text=True)
    (out / 'run.log').write_text(result.stdout + result.stderr)
    print(result.stdout + result.stderr, end='')
    result.check_returncode()


if __name__ == '__main__':
    main()
