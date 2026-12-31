#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""A turn of 16-bit code may end before any block (src/x86_app.cpp, Slice).

ATTSETUP.EXE of Windows 98 SE is a 16-bit Wise installer: until its sign-up
page appears it unpacks its files with 16-bit code, which computes flags in one
block and uses them in a later one. If a stop between two blocks lost anything,
the unpacked files would differ. The test runs it once with the usual turns and
once per N with a turn of N blocks (NEO98_TEST_WIN16_BLOCKS), and compares the
content of everything the program wrote.

    python3 tools/test_win16_slices_arm64.py HOST DRIVE [N ...]

HOST is neo98-kms for 64-bit ARM Linux, DRIVE an installed drive C: with its
DRIVE.registry beside it; the test works on a copy. Without N it takes 256 and
11. Needs a real ARM64 machine: on the Raspberry Pi Zero 2 W about a quarter of
a minute per run. The PC version runs 16-bit code on the processor itself and
has no such turns.
"""
import collections
import hashlib
import os
from pathlib import Path
import platform
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

PROGRAM = 'C:\\Program Files\\Online Services\\AT&T\\ATTSETUP.EXE'
PAGE = 'wait=IEFrame|'
# What Windows itself writes meanwhile, different in every run.
OTHERS = ('INDEX.DAT', 'USER.DAT', 'SYSTEM.DAT', '.LOG', 'HISTORY', 'COOKIES')
LIMIT = 230


def written(drive):
    result = {}
    for path in drive.rglob('*'):
        try:
            if path.is_file() and not path.name.startswith('.neo98'):
                status = path.stat()
                result[str(path.relative_to(drive))] = (status.st_size, status.st_mtime_ns)
        except OSError:
            pass  # a temporary file that is gone already
    return result


def restore(source, drive):
    """Makes the copy equal to the drive again. A new copy takes a card longer than the run."""
    for path in sorted(drive.rglob('*'), reverse=True):
        if not (source / path.relative_to(drive)).exists():
            path.rmdir() if path.is_dir() else path.unlink()
    for path in source.rglob('*'):
        copy = drive / path.relative_to(source)
        if path.is_dir():
            copy.mkdir(exist_ok=True)
            continue
        want, got = path.stat(), copy.stat() if copy.exists() else None
        if not got or (got.st_size, got.st_mtime_ns) != (want.st_size, want.st_mtime_ns):
            shutil.copy2(path, copy)


def run(host, source, folder, blocks):
    drive, log = folder / 'c', folder / 'log'
    if drive.exists():
        restore(source, drive)
    else:
        subprocess.run(['cp', '-a', '--reflink=auto', str(source), str(drive)], check=True)
    shutil.copy2(f'{source}.registry', folder / 'c.registry')
    before = written(drive)
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KMS_OUTPUT='image:800x600', NEO98_WIN98_ROOT=str(drive),
               NEO98_HOST_INPUT=f'0:{PAGE};8:quit=1')
    env.pop('NEO98_TEST_WIN16_BLOCKS', None)
    if blocks:
        env['NEO98_TEST_WIN16_BLOCKS'] = str(blocks)
    files, reached, start = {}, 0, time.monotonic()
    with log.open('wb') as output:
        process = subprocess.Popen([str(host), '--exe', PROGRAM, '--offline', '--time-limit', str(LIMIT), '--desktop', '800x600'],
                                   env=env, stdout=output, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        while process.poll() is None and time.monotonic() - start < LIMIT + 30:
            time.sleep(.2)
            if reached or PAGE.encode() not in log.read_bytes():
                continue
            reached = time.monotonic() - start
            for name, status in written(drive).items():
                if before.get(name) != status and not any(other in name.upper() for other in OTHERS):
                    files[name] = hashlib.sha256((drive / name).read_bytes()).hexdigest()
        if process.poll() is None:
            process.send_signal(signal.SIGINT)
            process.wait(30)
    text = log.read_bytes().decode('latin-1')
    stops = re.search(r'NEO98 TEST 16-bit stops (\d+)', text)
    stops = int(stops[1]) if stops else 0
    print(f'{f"turns of {blocks} blocks" if blocks else "usual turns"}: page after {reached:.1f} s, {len(files)} files, {stops} stops', flush=True)
    if not files:
        print('\n'.join(text.splitlines()[-15:]))
        raise SystemExit('FAIL: the installer unpacked nothing')
    if blocks and not stops:
        raise SystemExit('FAIL: no turn ended after the given number of blocks')
    return files


def main():
    if platform.machine() != 'aarch64' or not sys.platform.startswith('linux'):
        print('SKIP: for 64-bit ARM Linux')
        return 77
    if len(sys.argv) < 3:
        print(__doc__)
        print('SKIP: needs HOST and DRIVE')
        return 77
    host, source = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    with tempfile.TemporaryDirectory(prefix='neo98-win16-', dir=source.parent) as folder:
        usual = run(host, source, Path(folder), 0)
        for blocks in [int(text) for text in sys.argv[3:]] or [256, 11]:
            # By content: some of the names are temporary ones.
            want, got = collections.Counter(usual.values()), collections.Counter(run(host, source, Path(folder), blocks).values())
            if want != got:
                raise SystemExit(f'FAIL: turns of {blocks} blocks: {sum((want - got).values())} files are missing or differ')
    print('WIN16 SLICES PASS')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
