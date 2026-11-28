#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Build and run the descendant-invalidation regression: showing a window invalidates its visible descendants."""
from pathlib import Path
import json
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import runner_windows  # noqa: E402
OUT = ROOT / "build/show-children-paint"


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    binary = OUT / "show-children-paint-native"
    # Built against the runtime as the hosts are; the tables come from
    # setup's drive C: when the runner starts (tools/runner_windows.py).
    environment, _ = runner_windows.build(OUT, [ROOT / "tools/test_show_children_paint_native.cpp"], binary)
    result = subprocess.run([str(binary)], cwd=ROOT, capture_output=True, text=True, env=environment)
    (OUT / "native-test.log").write_text(result.stdout + result.stderr)
    print(result.stdout + result.stderr, end="")
    result.check_returncode()
    (OUT / "native-results.json").write_text(json.dumps({
        "status": "PASS",
        "asan_ubsan": "PASS",
        "scope": "ShowWindow of a hidden window invalidates every visible descendant, also one that set WS_VISIBLE through SetWindowLong in WM_CREATE.",
    }, indent=2) + "\n")


if __name__ == "__main__":
    main()
