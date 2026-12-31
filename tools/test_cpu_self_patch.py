#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Code that patches its own immediates while it runs.

    build/analysis-venv/bin/python tools/test_cpu_self_patch.py
    NEO98_CPU=unicorn build/analysis-venv/bin/python tools/test_cpu_self_patch.py

Builds tools/test_cpu_self_patch.cpp against the CPU layer (and FEXCore where
native_app.process_engine says so) and runs it under that engine. On Linux x64
it runs on the processor itself, which made the numbers the others have to match
(argument "numbers" prints them).
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98  # noqa: E402

OUT = ROOT / 'build/cpu-self-patch'
# None of these needs data generated from Windows, so the public suite runs them.
SOURCES = ['tools/test_cpu_self_patch.cpp', 'src/x86_cpu.cpp', 'src/x86_address_space.cpp']
NATIVE = ['src/jit_memory.cpp', 'tools/host_native_cpu.cpp', 'tools/direct_bridge.S']


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    env = neo98.tool_environment()
    import native_app
    fex = native_app.process_engine() == 'fex'
    if native_app.native_x64():
        return run(SOURCES + NATIVE, ['-std=c++20', '-O1', '-g', '-DNEO98_NO_UNICORN'], ['-ldl', '-pthread'],
                   OUT / 'test-cpu-self-patch-native', env)
    library = Path(native_app.unicorn_library())
    sources = SOURCES + ['src/x86_cpu_unicorn.cpp']
    flags = ['-std=c++20', '-O1', '-g']
    extra = []
    if fex:
        import build_fex_host
        flags += build_fex_host.compile_flags()
        sources.append('tools/host_fex_cpu.cpp')
        extra = [str(p) for p in build_fex_host.libraries()]
    binary = OUT / ('test-cpu-self-patch-fex' if fex else 'test-cpu-self-patch')
    run(sources, flags, [*extra, str(library), '-Wl,-rpath,' + str(library.parent)], binary, env)


def run(sources, flags, libraries, binary, env):
    from native_build import compile_objects
    objects = compile_objects(ROOT, [ROOT / source for source in sources], flags, env, OUT / 'object-cache')
    subprocess.run(['clang++', *flags, *map(str, objects), *libraries, '-o', str(binary)], cwd=ROOT, env=env, check=True)
    result = subprocess.run([str(binary), *sys.argv[1:]], cwd=ROOT, capture_output=True, text=True)
    lines = (result.stdout + result.stderr).splitlines()
    print('\n'.join(lines))
    if result.returncode or not any('CPU SELF PATCH PASS' in line for line in lines):
        sys.exit('CPU SELF PATCH FAILED')


if __name__ == '__main__':
    main()
