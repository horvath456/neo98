#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""One block of host memory at two guest addresses, on every engine.

\\\\.\\QUARTZ.VXD gives DirectShow ring buffers whose second half is the first
one again (docs/DIRECTSHOW.md): one block of host memory
(src/host_shared_memory.h) that X86::Cpu::MapHost maps twice.
tools/test_cpu_ring_alias.cpp checks that guest writes through either half
show in the other, for a ring of 64 KiB and of one page, under each engine
this host can run:

  Linux x64  the native CPU (ptrace and direct) over a memory file, and
             Unicorn (the library of the Python package, when there is one)
             over a memory file and over the allocator's pages, the way of
             the other hosts
  macOS      FEXCore and Unicorn over the allocator's pages; FEXCore shares
             whole host pages of 16 KiB, so a ring of one page cannot be made
  elsewhere  Unicorn

    build/analysis-venv/bin/python tools/test_cpu_ring_alias.py
"""
import os
import platform
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98  # noqa: E402

OUT = ROOT / 'build/cpu-ring-alias'
CORE = ['tools/test_cpu_ring_alias.cpp', 'src/x86_cpu.cpp', 'src/x86_address_space.cpp']


def python_unicorn():
    """libunicorn.so.2 of the Python package, or None."""
    try:
        import unicorn
    except ImportError:
        return None
    library = Path(unicorn.__file__).parent / 'lib/libunicorn.so.2'
    return library if library.is_file() else None


def build(name, sources, flags, link):
    binary = OUT / name
    # NEO98_RUNTIME_CONTENT: the tables come from the drive at run time, as in
    # the hosts, so a public checkout without build/generated builds it too.
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-DNEO98_RUNTIME_CONTENT', *flags, *(str(ROOT / s) for s in sources), *link,
                    '-o', str(binary)], cwd=ROOT, env=neo98.tool_environment(), check=True)
    return binary


def runs():
    """(label, binary, environment) for each engine and way of this host."""
    if sys.platform == 'linux' and platform.machine() in ('x86_64', 'AMD64'):
        native = ['src/jit_memory.cpp', 'tools/host_native_cpu.cpp', 'tools/direct_bridge.S']
        library = python_unicorn()
        # Unicorn's headers come with the tree the macOS and ARM64 builds
        # fetch; a Linux x64 checkout may have the Python package without them.
        if not library or not (ROOT / 'third_party/unicorn/include/unicorn/unicorn.h').is_file():
            binary = build('ring-alias-native', [*CORE, *native], ['-DNEO98_NO_UNICORN'], ['-ldl', '-pthread'])
            return [(f'native {mode}', binary, {'NEO98_NATIVE_MODE': mode}) for mode in ('ptrace', 'direct')]
        link = [str(library), '-Wl,-rpath,' + str(library.parent), '-ldl', '-pthread']
        sources = [*CORE, *native, 'src/x86_cpu_unicorn.cpp']
        binary = build('ring-alias', sources, [], link)
        posix = build('ring-alias-posix', sources, ['-DNEO98_SHARED_MEMORY_POSIX'], link)
        return [*((f'native {mode}', binary, {'NEO98_NATIVE_MODE': mode}) for mode in ('ptrace', 'direct')),
                ('unicorn, memory file', binary, {'NEO98_CPU': 'unicorn'}),
                ('unicorn, allocator', posix, {'NEO98_CPU': 'unicorn'})]
    import native_app
    library = native_app.unicorn_library()
    link = [str(library), '-Wl,-rpath,' + str(Path(library).parent)]
    result = [('unicorn', build('ring-alias', [*CORE, 'src/x86_cpu_unicorn.cpp', 'src/jit_memory.cpp'], [], link),
               {'NEO98_CPU': 'unicorn'})]
    if sys.platform == 'darwin' and os.environ.get('NEO98_WITH_FEX') != '0':
        import build_fex_host
        sources = [*CORE, 'src/x86_cpu_unicorn.cpp', 'src/jit_memory.cpp', 'tools/host_fex_cpu.cpp']
        extra = [str(p) for p in build_fex_host.libraries()]
        result.append(('fex', build('ring-alias-fex', sources, build_fex_host.compile_flags(), [*extra, *link]),
                       {'NEO98_CPU': 'fex'}))
    return result


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    failed = 0
    for label, binary, extra in runs():
        result = subprocess.run([str(binary)], env={**os.environ, **extra}, capture_output=True, text=True,
                                timeout=120)
        text = (result.stdout + result.stderr).strip()
        ok = result.returncode == 0 and 'CPU RING ALIAS PASS' in text
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {label}: {text}", flush=True)
    if failed:
        sys.exit(f'CPU RING ALIAS: {failed} engines failed')
    print('cpu ring alias: every engine passed')


if __name__ == '__main__':
    main()
