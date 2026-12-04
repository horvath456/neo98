#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Build/run USER/GDI limit regressions under ASan/UBSan, via serial.py."""
from pathlib import Path
import argparse
import os
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import runner_windows  # noqa: E402

# The cases of the runner's main: the number of the bug, 1 the word handles.
CASES = (1, 6103, 6104, 6105, 6106, 6107, 6113, 6114, 6115)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--case', type=int, action='append', help='only these cases (all by default)')
    parser.add_argument('--source', type=Path, default=ROOT / 'src/user.cpp')
    parser.add_argument('--gdi-source', type=Path, default=ROOT / 'src/gdi.cpp')
    parser.add_argument('--label', default='after')
    parser.add_argument('--no-build', action='store_true')
    args = parser.parse_args()
    out = ROOT / 'build/user-gdi-limits'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / ('limits-' + args.label)
    # Built against the runtime as the hosts are; the tables come from
    # setup's drive C: when the runner starts (tools/runner_windows.py). The
    # runner's source includes the USER source under test, and a GDI source
    # other than src/gdi.cpp takes the place of its object.
    replaced = {'user': None}
    if args.gdi_source.resolve() != (ROOT / 'src/gdi.cpp').resolve():
        replaced['gdi'] = args.gdi_source.resolve()
    flags = ['-DUSER_LIMITS_SOURCE="' + str(args.source.resolve()) + '"']
    if args.no_build:
        environment, _ = runner_windows.prepare(out)
        environment = dict(os.environ, UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1', **environment)
    else:
        environment, _ = runner_windows.build(out, [ROOT / 'tools/test_user_gdi_limits.cpp'], binary,
                                              replaced=replaced, flags=flags)
    stages = [(f'{case}-{args.label}-run', [str(binary), str(case)]) for case in args.case or CASES]
    try:
        for stage, cmd in stages:
            result = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, env=environment)
            (out / f'{stage}.log').write_text(result.stdout + result.stderr)
            print(result.stdout + result.stderr, end='', flush=True)
            result.check_returncode()
    finally:
        shutil.rmtree(str(binary) + '.dSYM', ignore_errors=True)

if __name__ == '__main__':
    main()
