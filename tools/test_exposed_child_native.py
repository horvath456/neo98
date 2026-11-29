#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""exposed children and ancestor invalidation, with ASan/UBSan. Use serial.py."""
from pathlib import Path
import os
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import runner_windows  # noqa: E402


def main():
    out = ROOT / 'build/exposed-child-native'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'exposed-child'
    # Built against the runtime as the hosts are; the tables come from
    # setup's drive C: when the runner starts (tools/runner_windows.py).
    # The runner's source includes src/user.cpp.
    try:
        env, _ = runner_windows.build(out, [ROOT / 'tools/test_exposed_child_native.cpp'], binary, replaced={'user': None})
        result = subprocess.run([str(binary)], cwd=ROOT, env=env, capture_output=True, text=True)
        (out / 'run.log').write_text(result.stdout + result.stderr)
        print(result.stdout + result.stderr, end='')
        result.check_returncode()
    finally:
        shutil.rmtree(str(binary) + '.dSYM', ignore_errors=True)


if __name__ == '__main__':
    main()
