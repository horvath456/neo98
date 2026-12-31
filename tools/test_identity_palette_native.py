#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A picture drawn while the palette is black appears with the fade.

    python3 tools/test_identity_palette_native.py
"""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import runner_windows  # noqa: E402

OUT = ROOT / 'build/identity-palette'


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    binary = OUT / 'identity-palette'
    # The test includes gdi.cpp itself and looks at its bitmaps.
    environment, _ = runner_windows.build(OUT, [ROOT / 'tools/test_identity_palette_native.cpp'], binary,
                                          replaced={'gdi': None})
    return subprocess.run([str(binary)], env=environment).returncode


if __name__ == '__main__':
    raise SystemExit(main())
