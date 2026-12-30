#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""DirectShow plays an MPEG-1 film with a picture, as Windows 98 SE does.

ffmpeg writes an MPEG-1 video of no given maximum rate with the bit rate of
"unknown" (3FFFFh) in its sequence header, and its muxer then puts a mux rate
of about 110 MB/s into the pack and system headers. QUARTZ.DLL's MPEG-1
splitter takes a ring buffer of a hundred times the mux rate from QUARTZ.VXD
for its reading, 53808 pages, and does not look at the answer. Neo98's device
refused rings above 64 MB with -1, the splitter read into FFFFFFFFh, and
CAsyncIo::SyncReadAligned stopped the graph with VFW_E_BADALIGN: Windows
Media Player showed "An invalid alignment was specified" and played nothing.

tools/directshow_mpeg_fixture.c, run here from a private copy of drive C:,
first runs tools/quartz_vxd_fixture.c (the ring of 53808 pages among the
others), then builds a filter graph for each of four films written here by
ffmpeg (testsrc: eight colour bars along the top): VIDEO.MPG (352 by 240,
picture only), SMALL.MPG (320 by 240), BOTH.MPG (with MPEG audio) and
CINEPAK.AVI (Cinepak with PCM sound), pauses it on the first frame, reads the
colours of the bars from the renderer's window, runs it to its end, and
plays the MPEG and the AVI film through MCI.

- At 256 colours ("DSHOW.EXE 8") every line must be the one Windows 98 SE
  wrote under QEMU, where the display has 256 colours too (WINDOWS98).
- At the drive's 32 bits per pixel the films must render, end with
  EC_COMPLETE and draw their frames, and the bars of each film must be those
  of ffmpeg's own decoding of its first frame.

It needs ffmpeg and is skipped without it.

    build/analysis-venv/bin/python tools/test_directshow_mpeg_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
    if not _shutil.which('ffmpeg'):
        print('SKIP: needs ffmpeg to write the films')
        _sys.exit(77)
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]
import neo98  # noqa: E402
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402
from native_app import build_host  # noqa: E402

FFMPEG = ['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y']
SOURCE = ['-f', 'lavfi', '-i']
FILMS = {
    'VIDEO.MPG': [*SOURCE, 'testsrc=size=352x240:rate=30:duration=2', '-c:v', 'mpeg1video', '-b:v', '1000k',
                  '-f', 'mpeg'],
    'SMALL.MPG': [*SOURCE, 'testsrc=size=320x240:rate=30:duration=2', '-c:v', 'mpeg1video', '-b:v', '1000k',
                  '-f', 'mpeg'],
    'BOTH.MPG': [*SOURCE, 'testsrc=size=352x240:rate=30:duration=2', *SOURCE,
                 'sine=frequency=440:sample_rate=44100:duration=2', '-c:v', 'mpeg1video', '-b:v', '1000k',
                 '-c:a', 'mp2', '-b:a', '128k', '-f', 'mpeg'],
    'CINEPAK.AVI': [*SOURCE, 'testsrc=size=320x240:rate=15:duration=2', *SOURCE,
                    'sine=frequency=440:sample_rate=22050:duration=2', '-c:v', 'cinepak', '-q:v', '4',
                    '-c:a', 'pcm_s16le', '-shortest'],
}
NAMES = {'video': 'VIDEO.MPG', 'small': 'SMALL.MPG', 'both': 'BOTH.MPG', 'cinepak': 'CINEPAK.AVI'}

# What Windows 98 SE wrote under QEMU (256 colours) for "DSHOW.EXE 8"
# (30 November 2026).
WINDOWS98 = [
    'open=1',
    'version=0,0,0',
    'ring1=1,4,1,1,1,1,10000',
    'ring4=1,4,1,1,1,1,10000',
    'ring53808=1,4,1,1,1,1,10000',
    'bad=0,1',
    'small=1,61166',
    'depth=8',
    'video render=0',
    'video filters=Video Renderer|MPEG Video Decoder|MPEG-I Stream Splitter|C:\\DSHOW\\VIDEO.MPG',
    'video size=352,240',
    'video pause=0,1',
    'video bars=0,4,5,1,7,2,3,7',
    'video end=1,0',
    'video frames=1',
    'small render=0',
    'small filters=Video Renderer|MPEG Video Decoder|MPEG-I Stream Splitter|C:\\DSHOW\\SMALL.MPG',
    'small size=320,240',
    'small pause=0,1',
    'small bars=0,4,5,1,7,2,3,7',
    'small end=1,0',
    'small frames=1',
    'both render=40258',
    'both filters=Video Renderer|MPEG Video Decoder|MPEG-I Stream Splitter|C:\\DSHOW\\BOTH.MPG',
    'both size=352,240',
    'both pause=0,1',
    'both bars=0,4,5,1,7,2,3,7',
    'both end=1,0',
    'both frames=1',
    'cinepak render=40258',
    'cinepak filters=Video Renderer|AVI Decompressor|AVI Splitter|C:\\DSHOW\\CINEPAK.AVI',
    'cinepak size=320,240',
    'cinepak pause=0,1',
    'cinepak bars=0,4,5,1,6,2,3,7',
    'cinepak end=1,0',
    'cinepak frames=1',
    'mci-mpeg=0,0,20',
    'mci-avi=0,0,20',
    'MEASURE_DONE',
]
# No ring of one page where the computer's pages have 16 KiB (tools/test_quartz_vxd_host.py).
if os.sysconf('SC_PAGE_SIZE') > 4096:
    WINDOWS98[WINDOWS98.index('ring1=1,4,1,1,1,1,10000')] = 'ring1=1,4,0,0,0,1,0'
# The measured machine has no sound card: there the films with sound render
# only their picture (VFW_S_PARTIAL_RENDER, 40258h) and the graph has no
# audio filters. Neo98's machine has a sound device, and the graph is that of
# a Windows 98 with one: every stream rendered, the MPEG audio decoder and
# the DirectSound renderer in it.
WITH_SOUND = {
    'both render=40258': 'both render=0',
    'both filters=Video Renderer|MPEG Video Decoder|MPEG-I Stream Splitter|C:\\DSHOW\\BOTH.MPG':
        'both filters=Default DirectSound Device|Video Renderer|MPEG Audio Decoder|MPEG Video Decoder|'
        'MPEG-I Stream Splitter|C:\\DSHOW\\BOTH.MPG',
    'cinepak render=40258': 'cinepak render=0',
    'cinepak filters=Video Renderer|AVI Decompressor|AVI Splitter|C:\\DSHOW\\CINEPAK.AVI':
        'cinepak filters=Video Renderer|Default DirectSound Device|AVI Decompressor|AVI Splitter|'
        'C:\\DSHOW\\CINEPAK.AVI',
}


def films(folder):
    for name, arguments in FILMS.items():
        subprocess.run([*FFMPEG, *arguments, str(folder / name)], check=True)


def first_bars(film, folder):
    """The bars of ffmpeg's own decoding of the film's first frame, as the
    fixture classifies them: for the middle of each of the eight bars, 8
    rows down, which channels average above half over 4 by 4 pixels."""
    from PIL import Image
    picture = folder / (film + '.png')
    subprocess.run([*FFMPEG, '-i', str(folder / film), '-frames:v', '1', str(picture)], check=True)
    image = Image.open(picture).convert('RGB')
    width, height = image.size
    codes = []
    for bar in range(8):
        x0, y0 = (2 * bar + 1) * width // 16, 8
        sums = [0, 0, 0]
        for y in range(y0 - 2, y0 + 2):
            for x in range(x0 - 2, x0 + 2):
                for i, value in enumerate(image.getpixel((x, y))):
                    sums[i] += value
        codes.append((4 if sums[0] > 16 * 128 else 0) | (2 if sums[1] > 16 * 128 else 0) |
                     (1 if sums[2] > 16 * 128 else 0))
    return ','.join(map(str, codes))


# FEXCore shares whole pages of the host. Where they are larger than 4 KiB
# (Apple Silicon, Raspberry Pi 5) it makes no ring as small as these; QUARTZ.DLL
# asks for multiples of 64 KiB (docs/DIRECTSHOW.md, docs/KNOWN-GAPS.md).
LARGE_PAGES = {
    'ring1=1,4,1,1,1,1,10000': 'ring1=1,4,0,0,0,1,0',
    'ring4=1,4,1,1,1,1,10000': 'ring4=1,4,0,0,0,1,0',
} if os.sysconf('SC_PAGE_SIZE') > 4096 else {}


def session(out, binary, name, command):
    """The lines of QTZVXD's and DSHOW's results of one run on a fresh copy."""
    folder = out / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    drive = folder / 'c'
    pristine = win98_c.use_pristine()
    subprocess.run([*__import__('test_support').CLONE, str(pristine), str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    target = drive / 'DSHOW'
    target.mkdir()
    for film in FILMS:
        shutil.copyfile(out / 'films' / film, target / film)
    shell_fixture.build('directshow_mpeg_fixture.c', target / 'DSHOW.EXE', ('kernel32', 'user32', 'gdi32', 'ole32',
                                                                           'winmm'))
    shell_fixture.build('quartz_vxd_fixture.c', target / 'QTZVXD.EXE', ('kernel32', 'user32'))
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US',
               NEO98_HOST_INPUT=f'0:waitfile={target / "DONE.TXT"};1:menu=quit', NEO98_HOST_DEADLINE='240')
    for variable in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_CPU', 'NEO98_STATE_IMAGE', 'NEO98_STATE_EXEC'):
        env.pop(variable, None)
    # The host of the Mac names the program's and the font's file first.
    first = ['-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--system-tree', str(drive)] if sys.platform == 'darwin' else []
    result = subprocess.run([str(binary), *first, '--drive-c', str(drive), '--desktop', '800x600', '--exe',
                             'C:\\DSHOW\\DSHOW.EXE', '--command', command, '--crash-report-dir',
                             str(folder / 'reports')], cwd=ROOT, env=env, capture_output=True, text=True,
                            errors='replace', stdin=subprocess.DEVNULL, timeout=300)
    (folder / 'host.log').write_text(result.stdout + result.stderr)
    lines = []
    for path in ('C:\\QTZVXD\\RESULT.TXT', 'C:\\DSHOW\\RESULT.TXT'):
        written = win98_c.path(path, drive)
        if written:
            lines += written.read_text(errors='replace').splitlines()
    shutil.rmtree(drive, ignore_errors=True)
    win98_c.journal(drive).unlink(missing_ok=True)
    (folder / 'result.txt').write_text('\n'.join(lines) + '\n')
    return [line for line in lines if not line.startswith('BURST ')]


def main():
    out = neo98.output_directory('directshow-mpeg')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    (out / 'films').mkdir(parents=True, exist_ok=True)
    films(out / 'films')
    checks = {}

    got = session(out, binary, 'colours256', 'DSHOW.EXE 8')
    for index, measured in enumerate(WINDOWS98):
        line = got[index] if index < len(got) else None
        expected = LARGE_PAGES.get(measured, WITH_SOUND.get(measured, measured))
        note = f'Windows 98: {measured}' + (f', here {expected}' if expected != measured else '')
        checks[f'256 colours: {line} ({note})'] = line == expected
    checks[f'256 colours: {len(got)} lines (Windows 98: {len(WINDOWS98)})'] = len(got) == len(WINDOWS98)

    got = dict(line.split('=', 1) for line in session(out, binary, 'colours32', 'DSHOW.EXE') if '=' in line)
    checks[f'32 bits: depth {got.get("depth")}'] = got.get('depth') == '32'
    checks[f'32 bits: the ring of 53808 pages {got.get("ring53808")}'] = got.get('ring53808') == '1,4,1,1,1,1,10000'
    for name, film in NAMES.items():
        for key, value in (('render', '0'), ('pause', '0,1'), ('end', '1,0'), ('frames', '1')):
            checks[f'32 bits: {name} {key}={got.get(f"{name} {key}")} (expected {value})'] = \
                got.get(f'{name} {key}') == value
        bars = first_bars(film, out / 'films')
        checks[f'32 bits: {name} bars={got.get(f"{name} bars")} (ffmpeg\'s first frame: {bars})'] = \
            got.get(f'{name} bars') == bars
    for name in ('mpeg', 'avi'):
        checks[f'32 bits: mci-{name}={got.get(f"mci-{name}")} (expected 0,0,20)'] = got.get(f'mci-{name}') == '0,0,20'

    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'directshow mpeg host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
