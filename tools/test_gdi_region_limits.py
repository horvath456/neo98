#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""provider allocation boundaries, under serial.py."""
from pathlib import Path
import os, subprocess, shutil, sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import runner_windows  # noqa: E402
OUT=ROOT/'build/user-gdi-limits'
def main():
    OUT.mkdir(exist_ok=True);binary=OUT/'region-limits'
    try:
        # Built against the runtime as the hosts are; the tables come from
        # setup's drive C: when the runner starts (tools/runner_windows.py).
        # The runner's source includes src/gdi.cpp.
        environment,_=runner_windows.build(OUT,[ROOT/'tools/test_gdi_region_limits.cpp'],binary,replaced={'gdi':None})
        result=subprocess.run([str(binary)],cwd=ROOT,capture_output=True,text=True,env=dict(environment,UBSAN_OPTIONS='halt_on_error=1'))
        (OUT/'6116-run.log').write_text(result.stdout+result.stderr)
        print(result.stdout+result.stderr,end='')
        result.check_returncode()
    finally:shutil.rmtree(str(binary)+'.dSYM',ignore_errors=True)
if __name__=='__main__':main()
