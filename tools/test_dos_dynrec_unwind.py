#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise a native shutdown through the real ARM64 dynrec frame ABI."""
from pathlib import Path
import os
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98

def main():
    # The generated frame is ARM64 code (the dynrec of DOSBox Pure).
    import platform
    if platform.machine() not in ('arm64', 'aarch64'):
        print('SKIP: the generated frame is ARM64 code')
        return 77
    out = neo98.output_directory('dos-dynrec-unwind')
    binary = out / 'test-dos-dynrec-unwind'
    # Apple's clang: its unwinder is the one of the system the frames are
    # registered with (Homebrew's ASan build aborts there).
    mac = sys.platform == 'darwin'
    subprocess.run(['/usr/bin/clang++' if mac else 'clang++', '-std=gnu++11', '-O1', '-g', '-fomit-frame-pointer',
                    '-fsanitize=address,undefined',
                    # The check of a call's type reads in front of the generated code.
                    *([] if mac else ['-fno-sanitize=function']), '-I', str(ROOT / 'tools'),
                    '-I', str(ROOT / 'third_party/dosbox-pure/include'),
                    str(ROOT / 'tools/test_dos_dynrec_unwind.cpp'), '-o', str(binary)],
                   env=None if mac else neo98.tool_environment(), check=True)
    env = dict(os.environ, ASAN_OPTIONS='halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
    before = subprocess.run([str(binary), '--unregistered'], env=env, capture_output=True, text=True)
    if before.returncode == 0 or not any(word in before.stderr for word in ('uncaught exception', 'terminate called')):
        print('FAIL unregistered generated frame reproduces the shutdown abort')
        return 1
    print('ok unregistered generated frame reproduces the shutdown abort', flush=True)
    return subprocess.run([str(binary)], env=env).returncode

if __name__ == '__main__':
    sys.exit(main())
