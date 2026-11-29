#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""TranslateMessage after USER through the Win98 keyboard layouts."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import runner_windows

def test():
    out = ROOT / 'build/translate-message'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test-translate-message'
    # Built against the runtime as the hosts are; the tables come from
    # setup's drive C: when the runner starts (tools/runner_windows.py).
    environment, _ = runner_windows.build(out, [ROOT / 'tools/test_translate_message.cpp'], binary)
    result = subprocess.run([str(binary)], capture_output=True, text=True, env=environment)
    (out / 'translate-message.log').write_text(result.stdout + result.stderr)
    print(result.stdout + result.stderr, end='')
    result.check_returncode()
    report = {'status': 'PASS', 'sanitizers': ['address', 'undefined'],
              'runner_sha256': hashlib.sha256(binary.read_bytes()).hexdigest(),
              'checks': ['posted keys', 'KBDGR characters', 'caps lock', 'dead keys', 'AltGr',
                         'WM_SYSCHAR and WM_SYSDEADCHAR', 'Alt+numpad', 'US layout', 'CONTROL+ALT is WM_KEYDOWN']}
    (out / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
    return report

if __name__ == '__main__':
    test()
