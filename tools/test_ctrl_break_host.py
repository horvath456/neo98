#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Send Ctrl+Break through the Machine menu to a DOS INT 1Bh handler."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

from ui_clipboard_test_support import ROOT, host, machine, serial
import neo98
import win98_c


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--no-build', action='store_true')
    if not parser.parse_args().no_build:
        from native_app import build_host
        build_host()
    with serial(), tempfile.TemporaryDirectory(dir=neo98.output_directory('ctrl-break')) as work:
        out = Path(work)
        env = neo98.tool_environment()
        subprocess.run(['clang', '--target=i386-unknown-linux-gnu', '-c', ROOT / 'tools/dos_ctrl_break_fixture.s',
                        '-o', out / 'fixture.o'], env=env, check=True)
        subprocess.run(['ld.lld', '-m', 'elf_i386', '--image-base=0', '-Ttext=0', '--entry=start', '--oformat=binary',
                        '-o', out / 'fixture.bin', out / 'fixture.o'], env=env, check=True)
        with machine(out) as drive:
            assert win98_c.path(r'C:\ZBREAK.BIN', drive) is None
            (drive / 'ZBREAK.COM').write_bytes((out / 'fixture.bin').read_bytes()[0x100:])
            host(out, drive, r'C:\ZBREAK.COM', '0:wait=tty;3:menu=send-ctrl-break;5:key=0d',
                 seconds=8, extra=('--offline',))
            result = win98_c.path(r'C:\ZBREAK.BIN', drive)
            assert result and result.is_file(), 'No result from DOS Ctrl+Break probe'
            record = struct.unpack('<5B2H', result.read_bytes())
    count, flag, shift, before, after, first, second = record
    assert count == 1 and flag & 0x80 and shift & 4, record  # Ctrl down in INT 1Bh
    assert not (after & 4) and not ((before ^ after) & 0x70), record  # Ctrl up, locks unchanged
    assert (first, second) == (0, 0x1c0d), record  # Break, Enter
    print('DOS Ctrl+Break host: PASS')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
