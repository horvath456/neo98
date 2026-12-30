#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A DOS program reaches the internet, both ways the PIF's Network page offers.

The modem (`neo98_modem=com1`, tools/host_modem.h): tools/dos_modem_fixture.asm
programs COM1's 16550 itself, says ATZ and ATE0, dials ATD"127.0.0.1:port"
and sends a line to a server of this host, which answers it in capitals.

The packet driver (`neo98_packet_driver=0x60`, tools/dosbox_pure_packet.inc
and tools/host_ethernet.h): tools/dos_packet_fixture.asm finds "PKT DRVR",
takes the types of IP and ARP with a receiver of its own, asks DHCP for an
address, connects to the same kind of server at 10.0.2.2 (the computer the
machine runs on) and sends its line; the frames come through IRQ 11 and the
two calls of its receiver.

Each program has a PIF whose MACHINE OPTIONS section names the option, the
way the page writes it.

    build/analysis-venv/bin/python tools/test_dos_network_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import shutil
import socket
import struct
import subprocess
import sys
import threading
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402


def make_pif(base: bytes, title: str, program: str, parameters: str, options: str) -> bytes:
    """The MS-DOS Prompt's PIF for another program, with NEO98's section of
    machine options appended (src/win98_pifmgr.h, Image::Append)."""
    pif = bytearray(base)
    pif[2:2 + 30] = title.encode().ljust(30, b' ')
    pif[0x24:0x24 + 63] = program.encode().ljust(63, b'\0')
    pif[0x65:0x65 + 64] = b'C:\\NET'.ljust(64, b'\0')
    pif[0xa5:0xa5 + 64] = parameters.encode().ljust(64, b' ')
    pif[0x63] |= 0x10  # close on exit
    offset = 0x171
    while True:
        name = bytes(pif[offset:offset + 16]).split(b'\0')[0]
        following, data, size = struct.unpack_from('<HHH', pif, offset + 16)
        if name == b'WINDOWS 386 3.0':
            pif[data + 0x28:data + 0x28 + 64] = parameters.encode().ljust(64, b' ')
        if following == 0xffff:
            break
        offset = following
    text = options.encode() + b'\0'
    end = len(pif)
    struct.pack_into('<H', pif, offset + 16, end)
    header = b'MACHINE OPTIONS'.ljust(16, b'\0') + struct.pack('<HHH', 0xffff, end + 22, len(text))
    return bytes(pif) + header + text


class Shouter:
    """A server of this host: every line comes back in capitals."""

    def __init__(self):
        self.server = socket.socket()
        self.server.bind(('127.0.0.1', 0))
        self.server.listen(4)
        self.port = self.server.getsockname()[1]
        self.lines = []
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        while True:
            try:
                connection, _ = self.server.accept()
            except OSError:
                return
            threading.Thread(target=self.talk, args=(connection,), daemon=True).start()

    def talk(self, connection):
        data = b''
        with connection:
            while True:
                try:
                    chunk = connection.recv(512)
                except OSError:
                    return
                if not chunk:
                    return
                data += chunk
                while b'\n' in data:
                    line, data = data.split(b'\n', 1)
                    self.lines.append(line.decode(errors='replace').strip())
                    connection.sendall(line.upper() + b'\n')


def main():
    out = neo98.output_directory('dos-network')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    folder = drive / 'NET'
    folder.mkdir()
    for name in ('modem', 'packet'):
        subprocess.run(['nasm', '-f', 'bin', '-o', str(folder / f'{name.upper()}.COM'),
                        str(ROOT / f'tools/dos_{name}_fixture.asm')], check=True)
    base = win98_c.path('C:\\WINDOWS\\Start Menu\\Programs\\MS-DOS Prompt.pif', drive).read_bytes()
    modem_server, packet_server = Shouter(), Shouter()
    (folder / 'MODEM.PIF').write_bytes(make_pif(base, 'Modem', 'C:\\NET\\MODEM.COM',
                                                f'127.0.0.1:{modem_server.port}', 'neo98_modem=com1\r\n'))
    (folder / 'PKT.PIF').write_bytes(make_pif(base, 'Packet', 'C:\\NET\\PACKET.COM', f'{packet_server.port}',
                                              'neo98_packet_driver=0x60\r\n'))

    def run(name, exe):
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / f'logs-{name}'),
                   NEO98_KEYMAP='US', NEO98_HOST_INPUT='0:wait=tty;25:menu=quit')
        for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
            env.pop(key, None)
        log_path = out / f'{name}.txt'
        with log_path.open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', exe, '--quiet',
                            '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                            '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                           timeout=180)
        return log_path, log_path.read_text(errors='replace')

    def read(name):
        path = win98_c.path(name, drive)
        return path.read_text(errors='replace') if path else ''

    modem_log, modem_host = run('modem', 'C:\\NET\\MODEM.PIF')
    packet_log, packet_host = run('packet', 'C:\\NET\\PKT.PIF')
    said, seen = read('C:\\MODEM.TXT'), read('C:\\PKT.TXT')
    checks = {
        'the machine has a modem on COM1': 'DOSVM modem COM1' in modem_host,
        'the modem answers ATZ and ATE0 with OK': said.count('OK') >= 2,
        'ATD"host:port" connects: CONNECT': 'CONNECT' in said,
        'the line reaches the server through the modem': 'hello' in modem_server.lines,
        "the server's answer comes back through the modem": 'HELLO' in said,
        'the machine has a packet driver at INT 60h': 'DOSVM packet driver INT 60h' in packet_host,
        'the program finds "PKT DRVR" at INT 60h': '60h: driver' in seen,
        'DHCP gives 10.0.2.15': 'dhcp: 10.0.2.15' in seen,
        'the connection to 10.0.2.2 reaches the server of this host': 'synack' in seen,
        'the line reaches the server through the packet driver': 'hello' in packet_server.lines,
        "the server's answer comes back through the receiver": 'data: HELLO' in seen,
        'no fault box': 'FAULT BOX' not in modem_host + packet_host,
    }
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    logs:', modem_log, packet_log)
        print('    modem said:', repr(said))
        print('    packet program saw:', repr(seen))
    print(f'dos network host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
