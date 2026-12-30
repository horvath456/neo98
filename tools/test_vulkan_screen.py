#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The pictures neo98-kms shows without a copy (tools/test_vulkan_screen.cpp).

Needs a GPU with a Vulkan driver that hands out dmabufs; nothing appears on
the screen.

    build/analysis-venv/bin/python tools/test_vulkan_screen.py
"""
import platform
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]


def main():
    if sys.platform != 'linux' or platform.machine() not in ('x86_64', 'aarch64'):
        print('SKIP: the Vulkan host requires Linux x64 or ARM64')
        return 77
    import neo98
    from native_app import vulkan_objects
    flags = subprocess.run(['pkg-config', '--cflags', '--libs', 'libdrm', 'gbm'], capture_output=True, text=True)
    if flags.returncode:
        print('SKIP: libdrm-dev and libgbm-dev are missing')
        return 77
    out = ROOT / 'build/vulkan-test'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'screen'
    subprocess.run(['clang++', '-std=c++17', '-O2', '-Wall', '-DNEO98_RUNTIME_CONTENT', str(ROOT / 'tools/test_vulkan_screen.cpp'), *map(str, vulkan_objects()),
                    *flags.stdout.split(), '-lvulkan', '-ldl', '-o', str(binary)],
                   env=neo98.tool_environment(), cwd=ROOT, check=True)
    return subprocess.run([str(binary)]).returncode


if __name__ == '__main__':
    sys.exit(main())
