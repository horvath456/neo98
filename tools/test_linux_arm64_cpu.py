#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The engine tests of the macOS host on 64-bit ARM Linux.

FEXCore and Unicorn run x86 code there as they do on a Mac, but over memory
files, with the signal frame of Linux and with 4 KiB host pages
(docs/LINUX-ARM64.md). The same test programs check it:

    python3 tools/test_linux_arm64_cpu.py                          on ARM64
    NEO98_CROSS=linux-arm64 python3 tools/test_linux_arm64_cpu.py  on a PC

On a PC the programs run under qemu-aarch64 as a Cortex-A53, the processor of
the Raspberry Pi Zero 2 W. That checks what they compute, not how fast.

FEXCore runs each of them three times: with an empty code store, with the code
the first run left there, and once more translating what it finds in the store
again and comparing the two (NEO98_FEX_STORE=verify).
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]
import cross_arm64  # noqa: E402

RUNTIME = ['src/x86_cpu.cpp', 'src/x86_cpu_unicorn.cpp', 'src/x86_address_space.cpp', 'src/x86_cpu_dual.cpp',
           'src/jit_memory.cpp', 'src/pe32.cpp', 'src/win98_exports.cpp', 'src/virtual_memory.cpp', 'tools/host_fex_cpu.cpp']
PLACEMENT = [(str(offset), str(write)) for offset in (0x100, 0xff0, 0xff8, 0x1000, 0x2100, 0x3ff8) for write in (0, 1)]
# Name of the program: what it prints when it passes, its command lines.
TESTS = {
    'test_address_space': ('ADDRESS SPACE PASS', [()]),
    'test_cpu_bound': ('CPU BOUND PASS', [()]),
    'test_cpu_code_flush': ('CPU CODE FLUSH PASS', [()]),
    'test_cpu_code_release': ('CPU CODE RELEASE PASS', [()]),
    'test_cpu_dual_unmap': ('CPU DUAL UNMAP PASS', [()]),
    'test_cpu_image_data': ('CPU IMAGE DATA PASS', [(str(mode), dual) for mode in (*range(7), *range(10, 18)) for dual in '01']),
    'test_cpu_memory_random': ('CPU MEMORY RANDOM PASS', [()]),
    'test_cpu_mixed_page': ('CPU MIXED PAGE PASS', [()]),
    'test_cpu_nested_run': ('CPU NESTED RUN PASS', [()]),
    'test_cpu_page_rights': ('CPU PAGE RIGHTS PASS', [()]),
    'test_cpu_reserved_opcodes': ('CPU RESERVED OPCODES PASS', [()]),
    'test_cpu_ring_alias': ('CPU RING ALIAS PASS', [()]),
    'test_cpu_segment_load': ('CPU SEGMENT LOAD PASS', [()]),
    'test_cpu_self_patch': ('CPU SELF PATCH PASS', [()]),
    'test_fex_branch_cache': ('CPU BRANCH CACHE PASS', [('8192',), ('1048576',)]),
    'test_fex_code_kept': ('CPU CODE KEPT PASS', [()]),
    'test_fex_code_placement': ('CPU CODE PLACEMENT PASS', PLACEMENT),
    'test_fex_data_placement': ('CPU DATA PLACEMENT PASS', [(str(mode),) for mode in (0, 1, 4, 5, 6, 7)]),
    'test_x87_precision': ('X87 PRECISION PASS', [()]),
}


# The rule for the data of an image on 16 KiB pages (Cpu::ImageDataPageSize).
LARGE_PAGES = ('test_cpu_image_data',)


def main():
    if not cross_arm64.target_arm64():
        print('SKIP: for 64-bit ARM Linux; on a PC set NEO98_CROSS=linux-arm64')
        return 77
    import build_fex_host
    import native_app
    import neo98
    from native_build import compile_objects
    wanted = [name for name in sys.argv[1:]] or [name for name in TESTS if name not in LARGE_PAGES or os.sysconf('SC_PAGESIZE') > 4096]
    out = native_app.OUT / 'cpu-tests'
    out.mkdir(parents=True, exist_ok=True)
    env = neo98.tool_environment()
    library = native_app.unicorn_library()
    engine = build_fex_host.libraries()
    flags = ['-std=c++20', '-O1', '-g', '-DNEO98_RUNTIME_CONTENT', *build_fex_host.compile_flags(),
             f'-DNEO98_FEX_IDENTITY="{build_fex_host.built_identity()}"',
             '-I' + str(ROOT / 'src'), '-I' + str(ROOT / 'third_party/unicorn/include')]
    cache = native_app.OUT / 'object-cache-cpu-tests'
    runtime = compile_objects(ROOT, [ROOT / name for name in RUNTIME], flags, env, cache)
    programs = compile_objects(ROOT, [ROOT / f'tools/{name}.cpp' for name in wanted], flags, env, cache)
    for name, program in zip(wanted, programs):
        subprocess.run(['clang++', str(program), *map(str, runtime), *map(str, engine), str(library),
                        '-Wl,-rpath,' + str(library.parent), '-ldl', '-pthread', '-o', str(out / name)], env=env, check=True)

    stores = out / 'stores'
    shutil.rmtree(stores, ignore_errors=True)

    def run(job):
        name, arguments, cpu = job
        command = [*cross_arm64.run_prefix(), str(out / name), *arguments]
        label = ' '.join([name, *arguments, cpu])
        store = stores / label.replace(' ', '-')
        texts = []
        for mode in ('fill', 'use', 'verify') if cpu == 'fex' else ('',):
            settings = dict(os.environ, NEO98_CPU=cpu, NEO98_FEX_DEBUG='1', NEO98_FEX_STORE_DIR=str(store), NEO98_FEX_STORE=mode)
            try:
                result = subprocess.run(command, env=settings, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=240)
                code, text = result.returncode, result.stdout.decode(errors='replace')
            except subprocess.TimeoutExpired as error:
                code, text = 'timeout', (error.stdout or b'').decode(errors='replace')
            texts.append((f'== store: {mode}\n' if mode else '') + text)
            passed = code == 0 and TESTS[name][0] in text and 'FEXSTORE mismatch' not in text
            # Its DLL comes back: with translations from the code buffer, not only with the right ones.
            if name == 'test_fex_code_kept' and mode in ('fill', 'use') and not re.search(r'\bstore_reused=[1-9]', text):
                passed, code = False, 'without a kept translation'
            if not passed:
                break
        text = '\n'.join(texts)
        (out / (label.replace(' ', '-') + '.log')).write_text(text)
        emulations = re.findall(r'\bemulations=(\d+)', text)
        hits = re.findall(r'\bstore_hits=(\d+)', texts[-1])
        return label, passed, code, emulations, hits, text

    jobs = [(name, arguments, cpu) for name in wanted for arguments in TESTS[name][1] for cpu in ('fex', 'unicorn')]
    failed = []
    with ThreadPoolExecutor(max_workers=int(os.environ.get('NEO98_TEST_JOBS', '3'))) as pool:
        for label, passed, code, emulations, hits, text in pool.map(run, jobs):
            print(f"{'ok  ' if passed else 'FAIL'} {label}" + (f' emulations={",".join(emulations)}' if emulations else '') +
                  (f' stored={hits[-1]}' if hits else ''), flush=True)
            if not passed:
                failed.append(label)
                print(f'     exit {code}: ' + '\n     '.join(text.strip().splitlines()[-6:]), flush=True)
    print(f'linux arm64 cpu: {len(jobs) - len(failed)} of {len(jobs)} passed')
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
