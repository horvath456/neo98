#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Build and run the focused native LockWindowUpdate provider test."""
from pathlib import Path
import json
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import runner_windows  # noqa: E402
OUT = ROOT / "build/lock-window-update"


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    binary = OUT / "lock-window-update-native"
    # Built against the runtime as the hosts are; the tables come from
    # setup's drive C: when the runner starts (tools/runner_windows.py).
    environment, _ = runner_windows.build(OUT, [ROOT / "tools/test_lock_window_update_native.cpp"], binary)
    result = subprocess.run([str(binary)], cwd=ROOT, capture_output=True, text=True, env=environment)
    (OUT / "native-test.log").write_text(result.stdout + result.stderr)
    print(result.stdout + result.stderr, end="")
    result.check_returncode()
    (OUT / "native-results.json").write_text(json.dumps({
        "status": "PASS",
        "asan_ubsan": "PASS",
        "scope": "LockWindowUpdate ownership, locked subtree clip, unrelated drawing, redraw on unlock, and teardown.",
    }, indent=2) + "\n")


if __name__ == "__main__":
    main()
