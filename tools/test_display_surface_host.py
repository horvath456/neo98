#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Framebuffer allocation and colour-depth changes retain existing pixels."""
from pathlib import Path
import subprocess, sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import runner_windows  # noqa: E402
out=ROOT/'build/display-surface';out.mkdir(parents=True,exist_ok=True)
binary=out/'test-display-surface'
# Built against the runtime as the hosts are; the tables come from setup's
# drive C: when the runner starts (tools/runner_windows.py).
environment,_=runner_windows.build(out,[ROOT/'tools/test_display_surface_host.cpp'],binary)
subprocess.run([str(binary)],check=True,env=environment)
