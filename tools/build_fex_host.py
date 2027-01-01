#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the pinned FEXCore for the ARM64 hosts, macOS and Linux, with the NEO98 patches.

FEXCore is the second x86 engine behind X86::Cpu. This script downloads the revisions pinned in
fex/dependencies.json into build/fex-host/downloads, checks their sha256,
unpacks them into build/fex-host/source, applies fex/patches/*.patch in order
and builds only the FEXCore static libraries into build/fex-host/build.
build/fex-host belongs to the worktree it lies in; it is never shared.

The build is skipped while the stamp matches: same pins, same patches, same
compatibility headers, same compiler and CMake arguments. The hosts of Linux
x64 do not use it.

    build/analysis-venv/bin/python tools/build_fex_host.py [--force] [--jobs N]
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys
import tarfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
PINS = ROOT / 'fex/dependencies.json'
PATCHES = ROOT / 'fex/patches'
COMPAT = (ROOT / 'fex/windows-compat' if sys.platform == 'win32' else
          ROOT / 'fex/darwin-compat' if sys.platform == 'darwin' else None)
OUT = ROOT / 'build/fex-host'
SOURCE = OUT / 'source'
BUILD = OUT / 'build'
# The libraries a runner links, in link order.
LIBRARIES = ['FEXCore/Source/libFEXCore.a', 'FEXCore/Source/libFEXCore_Base.a', 'FEXCore/Source/libJemallocDummy.a',
             'External/fmt/libfmt.a', 'External/xxhash/cmake_unofficial/libxxhash.a',
             # cephes calls SoftFloat, and the linker of Linux reads an archive once.
             'External/cephes/libcephes_128bit.a', 'External/SoftFloat-3e/libsoftfloat_3e.a',
             'External/tiny-json/libtiny-json.a']
# MinGW FEX links the system xxhash and its own JemallocLibs, not the dummy.
WINDOWS_LIBRARIES = ['FEXCore/Source/libFEXCore.a', 'FEXCore/Source/libFEXCore_Base.a',
                     'FEXCore/Source/libJemallocDummy.a', 'External/fmt/libfmt.a',
                     'External/SoftFloat-3e/libsoftfloat_3e.a', 'External/cephes/libcephes_128bit.a',
                     'External/tiny-json/libtiny-json.a']


def library_names():
    return WINDOWS_LIBRARIES if sys.platform == 'win32' else LIBRARIES


def system_xxhash():
    for candidate in (Path(r'C:\msys64\clangarm64\lib\libxxhash.a'),
                      Path(r'C:\msys64\clangarm64\lib\libxxhash.dll.a')):
        if candidate.is_file():
            return candidate
    raise RuntimeError('xxhash is missing from the clangarm64 toolchain')


TARGETS = [path for path in LIBRARIES]


MACOS = sys.platform == 'darwin'


def compatibility_flags():
    """The Linux headers FEXCore expects, where the system has none."""
    return ['-idirafter', str(COMPAT), '-include', str(COMPAT / 'fex_darwin_prelude.h')] if MACOS else []


def cmake_arguments():
    if sys.platform == 'win32':
        prelude = 'fex_windows_prelude.h'
        cxx_flags = f'-idirafter {COMPAT} -include {COMPAT / prelude} -ffixed-x18'
        c_flags = '-ffixed-x18'
        tune = 'oryon-1'
    elif MACOS:
        cxx_flags = ' '.join(compatibility_flags()) + ' -ffixed-x18'
        c_flags = '-ffixed-x18'
        tune = 'apple-m1'
    else:
        # On Linux plain ARMv8.0, which the Raspberry Pi 4 has; what the
        # translated code uses is decided at run time (host_fex_platform.h).
        cxx_flags = ''
        c_flags = ''
        tune = 'none'
    return ['-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DBUILD_TESTING=OFF', '-DBUILD_THUNKS=OFF',
            '-DBUILD_FEXCONFIG=OFF', '-DBUILD_FEX_LINUX_TESTS=OFF', '-DBUILD_STEAM_SUPPORT=OFF',
            '-DENABLE_FEX_ALLOCATOR=OFF', '-DENABLE_JEMALLOC_GLIBC_ALLOC=OFF', '-DENABLE_ASSERTIONS=OFF',
            '-DENABLE_VIXL_DISASSEMBLER=OFF', '-DENABLE_VIXL_SIMULATOR=OFF', '-DENABLE_CCACHE=OFF',
            # FEX prefers installed packages. Use the pinned trees instead:
            # LIBRARIES needs the bundled archives and compile_flags uses their headers.
            '-DCMAKE_DISABLE_FIND_PACKAGE_fmt=ON', '-DCMAKE_DISABLE_FIND_PACKAGE_xxhash=ON',
            '-DCMAKE_DISABLE_FIND_PACKAGE_range-v3=ON', '-DCMAKE_DISABLE_FIND_PACKAGE_unordered_dense=ON',
            f'-DTUNE_CPU={tune}',
            # Plain objects, not LTO bitcode: every runner links FEXCore, and
            # bitcode ties the link to the exact LLVM that compiled it.
            '-DENABLE_LTO=OFF',
            *([f'-DCMAKE_CXX_FLAGS={cxx_flags}'] if cxx_flags else []),
            *([f'-DCMAKE_C_FLAGS={c_flags}'] if c_flags else []),
            *(['-DNEO98_LIBRARY_ONLY=ON', '-DCMAKE_CXX_SCAN_FOR_MODULES=OFF'] if sys.platform.startswith('linux') else [])]


def include_directories():
    """What a translation unit that includes FEXCore headers needs."""
    return [SOURCE / 'FEXCore/include', BUILD / 'include', BUILD / 'FEXCore/include', SOURCE / 'External/fmt/include',
            SOURCE / 'FEXHeaderUtils', SOURCE / 'External/unordered_dense/include']


def compile_flags():
    flags = ['-std=gnu++20', '-DARCHITECTURE_arm64=1', '-DFEX_DISABLE_TELEMETRY=1']
    if sys.platform == 'win32':
        flags += ['-ffixed-x18', '-idirafter', str(COMPAT), '-include', str(COMPAT / 'fex_windows_prelude.h')]
    elif MACOS:
        flags += ['-ffixed-x18', *compatibility_flags()]
    return [*flags, *[f'-I{d}' for d in include_directories()]]


def compiler_version(env):
    return subprocess.run(['clang++', '--version'], env=env, capture_output=True, text=True).stdout.splitlines()[0]


def identity(env):
    digest = hashlib.sha256()
    digest.update(PINS.read_bytes())
    compat_files = sorted(p for p in COMPAT.rglob('*') if p.is_file()) if COMPAT is not None else []
    for path in sorted(PATCHES.glob('*.patch')) + compat_files:
        digest.update(str(path.relative_to(ROOT)).encode())
        digest.update(path.read_bytes())
    digest.update(json.dumps(cmake_arguments()).encode())
    digest.update(compiler_version(env).encode())
    return digest.hexdigest()


def download(name, pin):
    folder = OUT / 'downloads'
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / f'{name}-{pin["revision"]}.tar.gz'
    if not path.exists() or hashlib.sha256(path.read_bytes()).hexdigest() != pin['sha256']:
        print(f'Downloading {pin["version"]}', flush=True)
        partial = path.with_suffix('.part')
        with urllib.request.urlopen(pin['url'], timeout=120) as response, open(partial, 'wb') as out:
            shutil.copyfileobj(response, out)
        partial.replace(path)
    got = hashlib.sha256(path.read_bytes()).hexdigest()
    if got != pin['sha256']:
        raise RuntimeError(f'{name}: sha256 {got} does not match the pin {pin["sha256"]}')
    return path


def unpack(archive, destination):
    destination.mkdir(parents=True, exist_ok=True)
    with tarfile.open(archive) as tar:
        for member in tar.getmembers():
            parts = PurePosixPath(member.name).parts
            if len(parts) < 2 or member.name.startswith('/') or '..' in parts:
                continue
            relative = Path(*parts[1:])
            target = destination / relative
            if member.isdir():
                target.mkdir(parents=True, exist_ok=True)
            elif member.isfile():
                target.parent.mkdir(parents=True, exist_ok=True)
                with tar.extractfile(member) as source, open(target, 'wb') as out:
                    shutil.copyfileobj(source, out)
                os.chmod(target, member.mode & 0o777 | 0o600)
            elif member.issym():
                target.parent.mkdir(parents=True, exist_ok=True)
                if target.exists() or target.is_symlink():
                    target.unlink()
                try:
                    os.symlink(member.linkname, target)
                except OSError:
                    # Windows without the symlink privilege: a relative file link becomes a copy.
                    linked = (target.parent / member.linkname).resolve()
                    if linked.is_file():
                        shutil.copyfile(linked, target)
                    elif linked.is_dir():
                        shutil.copytree(linked, target)
                    else:
                        raise


def adapt_windows_source():
    """Finish the guest patches on the Windows FEXCore tree.

    0001 is Darwin-only. 0002's allocator hunks and 0009's compile timer
    expect that Darwin tree, so those two edits are applied here against the
    Windows allocator and CompileBlock.
    """
    cmake = SOURCE / 'CMakeLists.txt'
    text = cmake.read_text()
    text = text.replace('set(ENABLE_FEX_ALLOCATOR TRUE)', 'set(ENABLE_FEX_ALLOCATOR FALSE)', 1)
    cmake.write_text(text)
    core_cmake = SOURCE / 'FEXCore/Source/CMakeLists.txt'
    text = core_cmake.read_text()
    text = text.replace('if (NOT MINGW)\n  # Dummy project to use for host tools.',
                        'if (TRUE)\n  # Dummy project to use for host tools.')
    core_cmake.write_text(text)
    hooks = SOURCE / 'FEXCore/Source/Utils/AllocatorHooks.cpp'
    text = hooks.read_text()
    text = text.replace('#elif defined(_WIN32)\n#error "Tried building _WIN32 without jemalloc"\n',
                        '#elif defined(_WIN32)\n'
                        'void InitializeThread() {}\n'
                        'void* malloc(size_t size) { return ::malloc(size); }\n'
                        'void* calloc(size_t n, size_t size) { return ::calloc(n, size); }\n'
                        'void* memalign(size_t align, size_t s) {\n'
                        '  if (align < sizeof(void*)) align = sizeof(void*);\n'
                        '  void* raw = ::malloc(s + align + sizeof(void*));\n'
                        '  if (!raw) return nullptr;\n'
                        '  uintptr_t aligned = (reinterpret_cast<uintptr_t>(raw) + sizeof(void*) + align - 1) & ~(uintptr_t(align) - 1);\n'
                        '  reinterpret_cast<void**>(aligned)[-1] = raw;\n'
                        '  return reinterpret_cast<void*>(aligned);\n'
                        '}\n'
                        'void* valloc(size_t size) { return memalign(4096, size); }\n'
                        'int posix_memalign(void** r, size_t a, size_t s) {\n'
                        '  *r = memalign(a, s);\n'
                        '  return *r ? 0 : 12;\n'
                        '}\n'
                        'void* realloc(void* ptr, size_t size) { return ::realloc(ptr, size); }\n'
                        'void free(void* ptr) { ::free(ptr); }\n'
                        'size_t malloc_usable_size(void* ptr) { return ptr ? ::_msize(ptr) : 0; }\n'
                        'void* aligned_alloc(size_t a, size_t s) { return memalign(a, s); }\n'
                        'void aligned_free(void* ptr) { if (ptr) ::free(reinterpret_cast<void**>(ptr)[-1]); }\n'
                        'void SetupAllocatorHooks(void (*)(const char*, const void*, size_t)) {}\n'
                        'void InitializeAllocator(size_t) {}\n')
    hooks.write_text(text)
    header = SOURCE / 'FEXCore/include/FEXCore/Utils/AllocatorHooks.h'
    text = header.read_text()
    needle = 'FEX_DEFAULT_VISIBILITY extern VirtualNamePtr VirtualName;\nFEX_DEFAULT_VISIBILITY extern VirtualTHPPtr VirtualTHPControl;\n#else'
    insert = '''FEX_DEFAULT_VISIBILITY extern VirtualNamePtr VirtualName;
FEX_DEFAULT_VISIBILITY extern VirtualTHPPtr VirtualTHPControl;

inline void* VirtualAllocWithTailGuard(size_t Size, bool Execute = false) {
  constexpr size_t Guard = 4096;
  auto* Ptr = static_cast<uint8_t*>(VirtualAlloc(Size, Execute));
  if (Ptr && !VirtualProtect(Ptr + Size - Guard, Guard, ProtectOptions::None)) {
    LogMan::Msg::EFmt("Failed to mprotect the guard page of an allocation.");
  }
  return Ptr;
}
inline void VirtualFreeWithTailGuard(void* Ptr, size_t Size) {
  VirtualFree(Ptr, Size);
}

#else'''
    if 'VirtualAllocWithTailGuard' not in text.split('#else', 1)[0]:
        if needle not in text:
            raise SystemExit('Windows AllocatorHooks.h layout changed')
        header.write_text(text.replace(needle, insert, 1))
    core = SOURCE / 'FEXCore/Source/Interface/Core/Core.cpp'
    text = core.read_text()
    if 'NEO98CompileTimer' not in text:
        marker = 'uintptr_t ContextImpl::CompileBlock(FEXCore::Core::CpuStateFrame* Frame, uint64_t GuestRIP, uint64_t MaxInst) {'
        timer = '''// NEO98: translations and how long they took, and how often the code cache was cleared (NEO98_FEX_STATS).
namespace {
struct NEO98CompileTimer {
  std::chrono::steady_clock::time_point Start = std::chrono::steady_clock::now();
  ~NEO98CompileTimer() {
    ++NEO98FexStats.Compiles;
    NEO98FexStats.CompileNs += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - Start).count();
  }
};
} // namespace

'''
        if marker not in text:
            raise SystemExit('CompileBlock missing')
        text = text.replace(marker, timer + marker, 1)
    if 'NEO98CompileTimer NEO98Timer' not in text:
        needle_block = '  if (auto HostCode = Thread->LookupCache->FindBlock(Thread, GuestRIP)) {\n    return HostCode;\n  }\n'
        if needle_block not in text:
            raise SystemExit('CompileBlock cache lookup missing')
        text = text.replace(needle_block, needle_block + '  NEO98CompileTimer NEO98Timer;\n', 1)
    core.write_text(text)


def prepare_source():
    pins = json.loads(PINS.read_text())
    if SOURCE.exists():
        shutil.rmtree(SOURCE)
    for name, pin in pins.items():
        unpack(download(name, pin), SOURCE / pin['path'])
    for patch in sorted(PATCHES.glob('*.patch')):
        if sys.platform == 'win32' and patch.name in ('0001-darwin-host.patch', '0019-linux-host.patch'):
            continue
        if sys.platform != 'win32' and '-windows-' in patch.name:
            continue
        patch_exe = shutil.which('patch') or (r'C:\msys64\usr\bin\patch.exe' if sys.platform == 'win32' else 'patch')
        applied = subprocess.run([patch_exe, '-p1', '--forward', '--silent', '-i', str(patch)], cwd=SOURCE)
        if applied.returncode and not (sys.platform == 'win32' and patch.name.startswith(('0002-', '0009-'))):
            raise subprocess.CalledProcessError(applied.returncode, applied.args)
    if sys.platform == 'win32':
        adapt_windows_source()


def libraries(force=False, jobs=None):
    """The static libraries of the patched FEXCore, rebuilt when the stamp changes."""
    import neo98
    env = neo98.tool_environment()
    env['CC'], env['CXX'] = 'clang', 'clang++'
    want = identity(env)
    stamp = OUT / 'stamp.json'
    names = library_names()
    result = [BUILD / path for path in names]
    if sys.platform == 'win32':
        result.append(system_xxhash())
    if not force and stamp.exists() and all(p.exists() for p in result):
        if json.loads(stamp.read_text()).get('identity') == want:
            return result
    prepare_source()
    if BUILD.exists():
        shutil.rmtree(BUILD)
    BUILD.mkdir(parents=True)
    configured = subprocess.run(['cmake', '-S', str(SOURCE), '-B', str(BUILD), *cmake_arguments()], env=env,
                                capture_output=True, text=True)
    if configured.returncode:
        sys.stderr.write(configured.stdout)
        sys.stderr.write(configured.stderr)
        raise subprocess.CalledProcessError(configured.returncode, configured.args)
    # The machine is shared with other builds; four jobs unless told otherwise.
    jobs = jobs or int(os.environ.get('NEO98_FEX_JOBS', '4'))
    subprocess.run(['ninja', '-C', str(BUILD), f'-j{jobs}', *names], env=env, check=True)
    stamp.write_text(json.dumps({'identity': want, 'revision': json.loads(PINS.read_text())['fex']['revision']},
                                indent=1) + '\n')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--force', action='store_true', help='rebuild even when the stamp matches')
    parser.add_argument('--jobs', type=int, help='parallel compile jobs (default 4, or NEO98_FEX_JOBS)')
    args = parser.parse_args()
    for path in libraries(args.force, args.jobs):
        print(path)


if __name__ == '__main__':
    main()
