#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The pixel tests of the Vulkan renderer (tools/test_vulkan.cpp) on the
OpenGL ES 2.0 one, and once more without the extensions a small GPU may lack
and with 4 MB for textures."""
import os
from pathlib import Path
import platform
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
# What the renderer has another way for (tools/host_gles.cpp).
WITHOUT = ('GL_EXT_texture_format_BGRA8888,GL_APPLE_texture_max_level,GL_EXT_blend_minmax,'
           'GL_EXT_texture_compression_s3tc,GL_EXT_texture_filter_anisotropic,GL_OES_standard_derivatives,ES3')
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]


def main():
    if sys.platform != 'linux' or platform.machine() not in ('x86_64', 'aarch64'):
        print('SKIP: the OpenGL ES renderer is for Linux')
        return 77
    import neo98
    from native_app import GLES_LIBRARIES, gles_objects
    out = ROOT / 'build/gles-test'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test'
    subprocess.run(['clang++', '-std=c++17', '-O2', '-DNEO98_TEST_GLES', str(ROOT / 'tools/test_vulkan.cpp'),
                    *map(str, gles_objects()), *GLES_LIBRARIES, '-o', str(binary)],
                   env=neo98.tool_environment(), cwd=ROOT, check=True)
    for name, changes in (('as it is', {}), ('without extensions', {'NEO98_GLES_WITHOUT': WITHOUT}),
                          ('with little memory', {'NEO98_GLES_WITHOUT': 'GL_EXT_texture_compression_s3tc', 'NEO98_GLES_TEXTURE_MB': '4'}),
                          ('with every transformation on the GPU', {'NEO98_GLES_TRANSFORM_FROM': '1'}),
                          ('on the CPU', {'NEO98_GLES_DEVICE': 'software'})):
        print('OpenGL ES', name, flush=True)
        environment = {k: v for k, v in os.environ.items() if not k.startswith('NEO98_GLES_')}
        result = subprocess.run([str(binary)], env=dict(environment, **changes)).returncode
        if result:
            return result
    return 0


if __name__ == '__main__':
    sys.exit(main())
