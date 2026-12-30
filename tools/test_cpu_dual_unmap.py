#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Large heap unmaps in the FEX/Unicorn pair preserve mappings and stay responsive.

    build/analysis-venv/bin/python tools/test_cpu_dual_unmap.py

Builds tools/test_cpu_dual_unmap.cpp against the CPU layer (and FEXCore where
native_app.process_engine says so) and runs it under that engine.
"""
if __name__ == '__main__':
    import platform as _platform
    import sys as _sys
    if _sys.platform != 'darwin' and _platform.machine() != 'aarch64':
        print('SKIP: the Unicorn, FEX and ARM64 engines run on ARM64 hosts only; Linux x64 runs x86 code natively')
        _sys.exit(77)
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98  # noqa: E402

OUT = ROOT / 'build/cpu-dual-unmap'


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    env = neo98.tool_environment()
    import native_app
    fex = native_app.process_engine() == 'fex'
    if not fex:
        sys.exit('This test requires the FEX/Unicorn pair on macOS.')
    library = ROOT / 'build/unicorn-host/lib' / ('libunicorn.2.dylib' if sys.platform == 'darwin' else 'libunicorn.so.2')
    sources = [ROOT / 'tools/test_cpu_dual_unmap.cpp', ROOT / 'src/x86_cpu.cpp', ROOT / 'src/x86_cpu_unicorn.cpp',
               ROOT / 'src/x86_address_space.cpp', ROOT / 'src/x86_cpu_dual.cpp']
    flags = ['-std=c++20', '-O1', '-g']
    extra = []
    if fex:
        import build_fex_host
        flags += build_fex_host.compile_flags()
        sources.append(ROOT / 'tools/host_fex_cpu.cpp')
        extra = [str(p) for p in build_fex_host.libraries()]
    binary = OUT / ('test-cpu-dual-unmap-fex' if fex else 'test-cpu-dual-unmap')
    subprocess.run(['clang++', *flags, *map(str, sources), *extra, str(library),
                    '-Wl,-rpath,' + str(library.parent), '-o', str(binary)], cwd=ROOT, env=env, check=True)
    result = subprocess.run([str(binary)], cwd=ROOT, capture_output=True, text=True)
    lines = (result.stdout + result.stderr).splitlines()
    print('\n'.join(lines))
    if result.returncode or not any('CPU DUAL UNMAP PASS' in l for l in lines):
        sys.exit('CPU DUAL UNMAP FAILED')


if __name__ == '__main__':
    main()
