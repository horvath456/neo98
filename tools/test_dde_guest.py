#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Run the DDEML guest fixture through the ARM Application runtime."""
from pathlib import Path
import argparse, ast, hashlib, json, shutil, subprocess, sys

def _engine_link_extra():
    """The FEXCore provider for this runner when the host links it
    (tools/native_app.py, engine_link_extra), else nothing."""
    import sys as _sys
    from pathlib import Path as _Path
    _sys.path.insert(0, str(_Path(__file__).resolve().parent))
    import native_app as _native_app
    return [str(p) for p in _native_app.engine_link_extra()]


def _native_app():
    """tools/native_app.py beside this test: the engine of the runner per
    platform (runtime_names, engine_flags, unicorn_link)."""
    import sys as _sys
    from pathlib import Path as _Path
    _sys.path.insert(0, str(_Path(__file__).resolve().parent))
    import native_app as _native_app
    return _native_app


def _runner_windows():
    """tools/runner_windows.py beside this test: the sources are compiled as
    the hosts are (FLAGS), and the runner reads the tables of src/ out of
    setup's drive C: when it starts (tools/runner_windows_data.h)."""
    import sys as _sys
    from pathlib import Path as _Path
    _sys.path.insert(0, str(_Path(__file__).resolve().parent))
    import runner_windows as _runner_windows
    return _runner_windows


def _runner_font():
    """The runner's system font, Fixedsys of setup's drive C:, which the
    runner mounts too (win98_c.system_font)."""
    _runner_windows()
    import win98_c as _win98_c
    _win98_c.use_pristine()
    return _win98_c.system_font()


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/dde'
IMPORTS = {
    'KERNEL32': {'ExitProcess': 4},
    'USER32': {'DdeInitializeA': 16, 'DdeUninitialize': 4, 'DdeCreateStringHandleA': 12,
               'DdeFreeStringHandle': 8, 'DdeKeepStringHandle': 8, 'DdeQueryStringA': 20,
               'DdeCmpStringHandles': 8, 'DdeGetLastError': 4, 'DdeNameService': 16,
               'DdeConnect': 16, 'DdeDisconnect': 4, 'DdeClientTransaction': 32,
               'DdeGetData': 16, 'DdeCreateDataHandle': 28, 'DdeAccessData': 8,
               'DdeUnaccessData': 4, 'DdeFreeDataHandle': 4,
               'DdeConnectList': 20, 'DdeQueryNextServer': 8, 'DdeDisconnectList': 4,
               'DdeQueryConvInfo': 12, 'DdeSetUserHandle': 12,
               'DdeAbandonTransaction': 12, 'DdePostAdvise': 12,
               'FindWindowExA': 16},
}
sys.path.insert(0, str(ROOT))
import neo98


def test(source_root=ROOT, build=True):
    OUT.mkdir(parents=True, exist_ok=True)
    env = neo98.tool_environment()
    env['UBSAN_OPTIONS'] = 'halt_on_error=1:print_stacktrace=1'
    dlltool = shutil.which('llvm-dlltool', path=env['PATH'])
    assert dlltool
    libs = []
    for dll, functions in IMPORTS.items():
        definition = OUT / (dll + '.def')
        lib = OUT / (dll + '.lib')
        definition.write_text('LIBRARY ' + dll + '.DLL\nEXPORTS\n' +
                              ''.join(f'{name}@{size}\n' for name, size in functions.items()))
        subprocess.run([dlltool, '-m', 'i386', '-k', '-d', str(definition), '-l', str(lib)],
                       env=env, check=True)
        libs.append(str(lib))
    obj, exe = OUT / 'fixture.obj', OUT / 'DDE.EXE'
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O1', '-ffreestanding', '-fno-builtin',
                    '-fno-stack-protector', '-c', str(ROOT / 'tools/dde_fixture.c'), '-o', str(obj)],
                   env=env, check=True)
    subprocess.run(['lld-link', '/entry:mainCRTStartup', '/subsystem:console', '/timestamp:0',
                    '/nodefaultlib', '/machine:x86', '/out:' + str(exe), str(obj), *libs],
                   env=env, check=True)
    source_root = Path(source_root).resolve()
    source = ROOT / 'tools/test_dde_guest.cpp'
    tree = ast.parse((ROOT / 'tools/native_app.py').read_text())
    sources = next(_native_app().runtime_names(ast.literal_eval(n.value)) for n in ast.walk(tree)
                   if isinstance(n, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'sources'
                                                        for t in n.targets))
    package = Path(subprocess.check_output([str(neo98.analysis_python()), '-c',
                                            'import unicorn;print(unicorn.__file__)'],
                                           text=True).strip()).parent
    library = package / 'lib' / ('libunicorn.2.dylib' if sys.platform == 'darwin' else 'libunicorn.so.2')
    binary = OUT / 'test-dde-guest'
    if build:
        result = __import__('test_support').compile_native(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', *_native_app().engine_flags(),*_runner_windows().FLAGS,
                                 str(source), str(source_root / ('src/fiber_x86_64.S' if __import__('platform').machine() == 'x86_64' else 'src/fiber_aarch64.S')),
                                 *[str(source_root / 'src' / f'{s}.cpp') for s in sources],
                                 *_engine_link_extra(), *_native_app().unicorn_link(library), '-o', str(binary)],
                                env=env, capture_output=True, text=True)
        (OUT / 'guest-build.log').write_text(result.stdout + result.stderr)
        if result.returncode:
            print(result.stdout + result.stderr)
        result.check_returncode()
    run = subprocess.run([str(binary), str(exe), str(_runner_font())],
                         env=env, capture_output=True, text=True)
    (OUT / 'guest.log').write_text(run.stdout + run.stderr)
    print(run.stdout + run.stderr, end='')
    run.check_returncode()
    report = {'status': 'PASS', 'sanitizers': ['address', 'undefined'],
              'guest_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
              'runner_sha256': hashlib.sha256(binary.read_bytes()).hexdigest(),
              'result': run.stdout.strip()}
    (OUT / 'guest-results.json').write_text(json.dumps(report, indent=2) + '\n')
    return report


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('--source-root', type=Path, default=ROOT)
    p.add_argument('--no-build', action='store_true')
    a = p.parse_args()
    test(a.source_root, not a.no_build)
