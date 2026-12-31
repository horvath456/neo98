#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The browser view of neo98-kms (tools/host_kms/web.h).

A client in this file takes the place of the browser: it puts the picture
together from the tiles the host sends and presses keys and mouse buttons in
Notepad. The host writes its own picture to a file at the same time
(shot= of NEO98_HOST_INPUT). Both have to agree in every pixel, so a changed
part of the screen that was not passed on (User::TakePublishedBands), or a tile
that was left out, fails here.

  key      another key than the one of the address gets no picture
  picture  after typing, a menu and a window dragged over the screen the
           browser shows what the host shows
  second   a second browser takes the view over and gets the whole picture
           at once; the first one is told

    build/analysis-venv/bin/python tools/test_kms_web_host.py [--no-build]
"""
import sys as _sys
from test_support import skip as _skip
if _sys.platform != 'linux':
    _skip('this test requires the Linux host')
import argparse
import base64
import io
import os
import signal
import socket
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402
from test_media_center_host import read_png  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
KEY = 'testkey123'
WIDTH, HEIGHT = 800, 600


class Browser:
    """One page: its connection, the picture and the last ones before it."""

    def __init__(self, port, key=KEY):
        self.socket = socket.create_connection(('127.0.0.1', port), 5)
        self.socket.settimeout(0.02)
        self.data, self.status, self.closed = b'', '', False
        self.rows, self.size, self.history, self.pictures = None, None, [], 0
        self.photos = self.bytes = 0
        self.sound = b''
        nonce = base64.b64encode(os.urandom(16)).decode()
        self.socket.sendall((f'GET /ws?{key} HTTP/1.1\r\nHost: test\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n'
                             f'Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: {nonce}\r\n\r\n').encode())

    def send(self, *values):
        mask = os.urandom(4)
        try:
            self.socket.sendall(bytes([0x82, 0x80 | len(values)]) + mask + bytes(v ^ mask[i % 4] for i, v in enumerate(values)))
        except (BrokenPipeError, ConnectionResetError):
            # The host has closed it, with pictures still on their way here.
            self.closed = True

    def pointer(self, x, y, buttons=0):
        self.send(2, x & 255, x >> 8, y & 255, y >> 8, buttons)

    def key(self, usage):
        self.send(1, usage, 1)
        self.receive(0.05)
        self.send(1, usage, 0)

    def draw(self, message):
        width, height, photos = struct.unpack_from('<HHH', message)
        if not width:
            assert struct.unpack_from('<HI', message, 2) == (2, 44100), 'sound: two channels at 44,100 Hz'
            self.sound += message[8:]
            return
        if self.size != (width, height):
            self.size, self.rows = (width, height), bytearray(width * height * 4)
        at = 6
        for _ in range(photos):
            from PIL import Image
            x, y, size = struct.unpack_from('<HHI', message, at)
            image = Image.open(io.BytesIO(message[at + 8:at + 8 + size])).convert('RGBA')
            pixels, w = image.tobytes(), image.width
            for row in range(image.height):
                start = ((y + row) * width + x) * 4
                self.rows[start:start + w * 4] = pixels[row * w * 4:(row + 1) * w * 4]
            at += 8 + size
        self.photos += photos
        self.bytes += len(message)
        plain = zlib.decompress(message[at:], -15) if at < len(message) else b''
        at = 0
        while at < len(plain):
            x, y, w, h = struct.unpack_from('<4H', plain, at)
            at += 8
            for row in range(y, y + h):
                start = (row * width + x) * 4
                self.rows[start:start + w * 4] = plain[at:at + w * 4]
                at += w * 4
        self.pictures += 1
        # The caret of Notepad blinks: any picture of the last seconds counts.
        self.history = [(t, p) for t, p in self.history if time.monotonic() - t < 6] + [(time.monotonic(), bytes(self.rows))]
        self.send(4)

    def receive(self, seconds):
        end = time.monotonic() + seconds
        while not self.closed and time.monotonic() < end:
            try:
                more = self.socket.recv(1 << 18)
                if not more:
                    self.closed = True
                self.data += more
            except TimeoutError:
                pass
            except OSError:
                self.closed = True
            if not self.status:
                if b'\r\n\r\n' not in self.data:
                    continue
                head, self.data = self.data.split(b'\r\n\r\n', 1)
                self.status = head.split(b'\r\n')[0].decode()
            while self.status.startswith('HTTP/1.1 101') and len(self.data) >= 2:
                size, head = self.data[1] & 127, 2
                if size == 126 and len(self.data) >= 4:
                    size, head = struct.unpack('>H', self.data[2:4])[0], 4
                elif size == 127 and len(self.data) >= 10:
                    size, head = struct.unpack('>Q', self.data[2:10])[0], 10
                elif size > 125:
                    break
                if len(self.data) < head + size:
                    break
                message, self.data = self.data[head:head + size], self.data[head + size:]
                self.draw(message)

    def difference(self, picture):
        """The fewest pixels in which one of the last pictures differs."""
        if self.size != picture[:2]:
            return picture[0] * picture[1]
        fewest = picture[0] * picture[1]
        for _, rows in self.history:
            colors = bytearray(len(rows) // 4 * 3)
            for i in range(3):
                colors[i::3] = rows[i::4]
            if bytes(colors) == bytes(picture[2]):
                return 0
            fewest = min(fewest, sum(colors[i:i + 3] != picture[2][i:i + 3] for i in range(0, len(colors), 3)))
        return fewest


def free_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def connect(port, host, key=KEY):
    for _ in range(200):
        try:
            return Browser(port, key)
        except OSError:
            assert host.poll() is None, 'The host ended before the browser came'
            time.sleep(0.1)
    raise AssertionError('The host does not answer')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    args = parser.parse_args()
    if not native_app.linux_host():
        raise SystemExit('neo98-kms is a Linux host.')
    if not args.no_build:
        native_app.build_kms_host()
    pristine = win98_c.use_pristine()
    out = ROOT / 'build/kms-web-host'
    out.mkdir(parents=True, exist_ok=True)
    shots = [out / 'first.png', out / 'second.png']
    for shot in shots:
        shot.unlink(missing_ok=True)
    port, results, failed = free_port(), 0, []

    def check(name, condition):
        nonlocal results
        results += 1
        print(('PASS ' if condition else 'FAIL ') + name, flush=True)
        if not condition:
            failed.append(name)

    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_KMS_OUTPUT=f'image:{WIDTH}x{HEIGHT}',
               NEO98_KMS_WEB=str(port), NEO98_KMS_WEB_KEY=KEY,
               NEO98_HOST_INPUT=f'0:wait=Notepad;14:shot={shots[0]};22:shot={shots[1]}')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_TEST_KODI'):
        env.pop(variable, None)
    with open(out / 'log.txt', 'w') as log:
        host = subprocess.Popen([str(BINARY), '--ram-drive', '--no-registry-file', '--exe', r'C:\WINDOWS\NOTEPAD.EXE',
                                 '--time-limit', '90', '--desktop', f'{WIDTH}x{HEIGHT}'], cwd=ROOT, env=env, stdout=log, stderr=log)
        try:
            wrong = connect(port, host, 'another')
            wrong.receive(1)
            check('key: another key gets no picture', wrong.status.startswith('HTTP/1.1 403') and not wrong.pictures)
            page = connect(port, host)
            log_file = out / 'log.txt'
            for _ in range(300):
                page.receive(0.1)
                if 'NEO98 KMS input wait=Notepad' in log_file.read_text(errors='replace'):
                    break
            page.receive(1)
            check('picture: the browser gets the size of the desktop', page.size == (WIDTH, HEIGHT))
            before = page.pictures
            for usage in (0x0b, 0x04, 0x0f, 0x0f, 0x12, 0x28, 0x1a, 0x08, 0x05):  # hallo, Enter, web
                page.key(usage)
                page.receive(0.05)
            page.receive(0.3)
            check(f'picture: the keys arrive ({page.pictures - before} pictures)', page.pictures > before + 3)
            # The File menu by F10 and Enter, and away again.
            for usage in (0x43, 0x28):
                page.key(usage)
                page.receive(0.5)
            for usage in (0x29, 0x29):
                page.key(usage)
                page.receive(0.1)
            # The window by its caption, wherever USER opened it: F10 again
            # finds the menu, the caption is dragged from the first one of a
            # few points that has the colour of an active caption.
            rows = page.rows
            caption = next(((x, y) for y in range(4, HEIGHT - 80, 6) for x in range(120, WIDTH - 120, 40)
                            if bytes(rows[(y * WIDTH + x) * 4:(y * WIDTH + x) * 4 + 3])[2] > 100
                            and all(bytes(rows[((y + 40) * WIDTH + x + d) * 4:((y + 40) * WIDTH + x + d) * 4 + 3]) == b'\xff\xff\xff'
                                    for d in (0, 20, 40))), (300, 40))
            x, y = caption
            page.pointer(x, y)
            page.receive(0.1)
            page.pointer(x, y, 1)
            for step in range(1, 25):
                page.pointer(x + (step * 13) % 160, y + (step * 29) % 250, 1)
                page.receive(0.04)
            page.pointer(x + 60, y + 70, 1)
            page.receive(0.1)
            page.pointer(x + 60, y + 70)
            for _ in range(200):
                page.receive(0.1)
                if shots[0].exists():
                    break
            page.receive(1.5)
            check('picture: the host took its own', shots[0].exists())
            if shots[0].exists():
                missed = page.difference(read_png(shots[0]))
                check(f'picture: the browser shows what the host shows, {missed} of {WIDTH * HEIGHT} pixels differ '
                      f'({page.pictures} pictures)', missed == 0)
            second = connect(port, host)
            second.receive(1.5)
            page.receive(0.5)
            check('second: the first browser is told', page.closed)
            for _ in range(200):
                second.receive(0.1)
                if shots[1].exists():
                    break
            second.receive(1.5)
            check('second: the host took its own', shots[1].exists())
            if shots[1].exists():
                missed = second.difference(read_png(shots[1]))
                check(f'second: the second browser has the whole picture, {missed} pixels differ', missed == 0)
        finally:
            host.send_signal(signal.SIGINT)
            host.wait(60)
    assert not win98_c.pristine_problems(pristine), 'The test changed the pristine C:'
    if failed:
        raise SystemExit(f'KMS WEB HOST FAIL: {len(failed)} of {results}, see {out}')
    print(f'KMS WEB HOST PASS: {results} checks')


if __name__ == '__main__':
    main()
