#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Random draws on the Vulkan and on the OpenGL ES 2.0 renderer, whose pictures
have to agree (tools/test_gles_random.cpp). Arguments: [first case [count]];
800 cases without them, half of them with vertex and pixel shader programs
(from case 1000 on) and half of them without the extensions a small GPU may
lack."""
import os
from pathlib import Path
import platform
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]


def main():
    if sys.platform != 'linux' or platform.machine() not in ('x86_64', 'aarch64'):
        print('SKIP: the OpenGL ES renderer is for Linux')
        return 77
    import neo98
    from native_app import GLES_LIBRARIES, gles_objects, vulkan_objects
    from test_gles import WITHOUT
    out = ROOT / 'build/gles-test'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'random'
    vulkan = vulkan_objects()
    subprocess.run(['clang++', '-std=c++17', '-O2', str(ROOT / 'tools/test_gles_random.cpp'),
                    *map(str, vulkan), *map(str, gles_objects(vulkan)), *GLES_LIBRARIES,
                    '-lvulkan', '-ldl', '-o', str(binary)],
                   env=neo98.tool_environment(), cwd=ROOT, check=True)
    environment = dict(os.environ, NEO98_GPU='vulkan')
    if sys.argv[1:]:
        return subprocess.run([str(binary), *sys.argv[1:]], env=environment).returncode
    # The time goes into Vulkan's pipelines, a new one for each draw.
    # Its smaller and larger one of two colours has no other way there.
    without = {'NEO98_GLES_WITHOUT': WITHOUT.replace('GL_EXT_blend_minmax,', '')}
    parts = [subprocess.Popen([str(binary), str(first), '100'], env=dict(environment, **changes))
             for first, changes in ((0, {}), (100, {}), (200, without), (300, without),
                                    (1000, {}), (1100, {}), (1200, without), (1300, without))]
    return max(part.wait() for part in parts)


if __name__ == '__main__':
    sys.exit(main())
