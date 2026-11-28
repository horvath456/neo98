#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The keyboard map of the hosts follows the keyboard of the host.

tools/test_host_keymap.cpp checks tools/host_keymap.h without a machine: the
names NEO98_KEYMAP takes, the XKB and console layouts of the system's files
(/etc/default/keyboard, localectl's xorg.conf.d file, /etc/vconsole.conf),
the layout names of Windows, the keys of a session's layout, and the order
in which the host decides. docs/KEYBOARD-LAYOUT.md.

    python3 tools/test_host_keymap.py
"""
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]


def main():
    out = neo98.output_directory('host-keymap')
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    binary = out / 'test-host-keymap'
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-Wall', '-Werror', '-I', str(ROOT / 'tools'),
                    str(ROOT / 'tools/test_host_keymap.cpp'), '-o', str(binary)],
                   env=neo98.tool_environment(), check=True)
    result = subprocess.run([str(binary), str(out / 'roots')], capture_output=True, text=True, timeout=60)
    print(result.stdout + result.stderr, end='')
    return 0 if result.returncode == 0 and 'HOST KEYMAP PASS' in result.stdout else 1


if __name__ == '__main__':
    sys.exit(main())
