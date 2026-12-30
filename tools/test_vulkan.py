#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the Vulkan renderer offscreen, including screen-space sky depth."""
import os
from pathlib import Path
import platform
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]


def main():
    if sys.platform != 'linux' or platform.machine() not in ('x86_64', 'aarch64'):
        print('SKIP: Vulkan host requires Linux x64 or ARM64')
        return 77
    import neo98
    from native_app import vulkan_objects
    out = ROOT / 'build/vulkan-test'
    out.mkdir(parents=True, exist_ok=True)
    objects = vulkan_objects()
    binary = out / 'test'
    subprocess.run(['clang++', '-std=c++17', '-O2', str(ROOT / 'tools/test_vulkan.cpp'),
                    *map(str, objects), '-lvulkan', '-ldl', '-o', str(binary)],
                   env=neo98.tool_environment(), cwd=ROOT, check=True)
    # Both depth formats, of which a GPU may have only one: the one it
    # would take, then 24 bits as on a Raspberry Pi.
    for changes in ({}, {'NEO98_VULKAN_DEPTH': '24'}):
        print('depth', changes.get('NEO98_VULKAN_DEPTH', 'as the GPU has it'), flush=True)
        result = subprocess.run([str(binary)], env=dict(os.environ, NEO98_GPU='vulkan', **changes)).returncode
        if result == 77 and changes:
            print('SKIP this part: no Vulkan device here has 24-bit depth')
        elif result:
            return result
    return 0


if __name__ == '__main__':
    sys.exit(main())
