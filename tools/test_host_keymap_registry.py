#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The second layout of a language in the registry of Windows.

tools/test_host_keymap_registry.cpp checks how tools/host_keymap_machine.h
reads and writes HKCU\\Keyboard Layout\\Substitutes, without a machine: as the
keys of Windows 98, which the Setup of the Dutch CD writes for US
International, and as the values of earlier versions of the host.
docs/KEYBOARD-MAP.md.

    python3 tools/test_host_keymap_registry.py
"""
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
# The registry without an image of Windows, so nothing here is generated from it.
SOURCES = ('tools/test_host_keymap_registry.cpp', 'src/registry.cpp', 'src/registry_persist.cpp', 'src/config_manager.cpp')


def main():
    out = neo98.output_directory('host-keymap-registry')
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    binary = out / 'test-host-keymap-registry'
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-DNEO98_NO_REGISTRY_IMAGE',
                    '-I', str(ROOT / 'tools'), *[str(ROOT / name) for name in SOURCES], '-o', str(binary)],
                   env=neo98.tool_environment(), check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=60)
    print(result.stdout + result.stderr, end='')
    return 0 if result.returncode == 0 and 'HOST KEYMAP REGISTRY PASS' in result.stdout else 1


if __name__ == '__main__':
    sys.exit(main())
