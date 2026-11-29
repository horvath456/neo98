#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The preview of the Appearance page, every scheme, at 96 and 120 dots per inch.

tools/appearance_preview_fixture.c puts the display at 800 by 600 pixels and
16 bits per pixel, opens Display Properties at its Appearance page and saves
the preview control (class LookPreview) within exactly its own rectangle,
read from the dialog, for every scheme of the scheme box; then the same at
120 dots per inch, stored the way the Settings page stores it, in a new
session. Measured with the same program in Windows 98 SE under QEMU.

The pictures are compared pixel for pixel in the 5, 6 and 5 bits a display of
16 bits per pixel keeps of a colour, each channel rounded to its nearest
step: Windows stores 128 as 127 and 192 as 191 there, the port keeps 128 and
192. WINDOWS98 holds what Windows drew as a digest of those steps, per
scheme: the size of the preview and the SHA-256 of its rows. A scheme with
colours that display cannot show Windows dithers, two neighbouring colours
in a pattern, where Neo98 draws the nearest (DITHERED): those are compared
only with --reference, averaged over 3 by 3 pixels. 36 of the 66 previews
are the same to the pixel, the 25 dithered ones the same when averaged;
KNOWN lists the six that are not.

Neo98 drew the menu bar of the preview in one row where the items do not
fit: Windows wraps them into rows below, fills and draws every row and
answers the strip's height (DrawMenuBarTemp, tools/test_menu_bar_look_host.py),
and the second row covers the client edge the preview drew before. The
large High Contrast schemes showed that edge as a second sunken line under
the bar.

Windows 95 OSR2 draws another preview (357 by 195 pixels at 96 dots per inch,
its own layout), not measured yet: on a drive of Windows 95 the test skips.

    build/analysis-venv/bin/python tools/test_appearance_preview_host.py [--no-build]
        [--reference DIR]   pictures of Windows (P96_NN.BMP, P120_NN.BMP) to
                            compare with pixel by pixel; differences go to
                            build/appearance-preview/diff
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: this test requires the Linux host')
        _sys.exit(77)
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE: (dots per inch, scheme number) -> (name, width x height,
# SHA-256 of the rounded rows).
WINDOWS98 = {
    ('96', '00'): ('Brick', '357x195', 'a59455ca379466b0e617f925aa5c2f8e239594c8a664e9edc5531f146ac0cab2'),
    ('96', '01'): ('Desert', '357x195', '50471dcfd9920b58c303c40d7a97196d18946ddd8b4439362c4131060ec8e0be'),
    ('96', '02'): ('Eggplant', '357x195', '398aef0c7292714f6c43b8c04cf7c689aa2e0e2f7187d8c76fd635d634939566'),
    ('96', '03'): ('High Contrast #1', '357x195', 'a4a5d0124755a4a6dc1c367ffa17267d2476322d2a2021616369e95a2dd7bbfb'),
    ('96', '04'): ('High Contrast #1 (extra large)', '357x195', '2676e68a57c1422a66bf921d0cb4b21b66c71f5bc98f3d4ded651dc389103f4f'),
    ('96', '05'): ('High Contrast #1 (large)', '357x195', 'cb76a9b1d5670d90af8b7f8def6f09f25dadb8470d351ba8db13b666fe03340d'),
    ('96', '06'): ('High Contrast #2', '357x195', 'db37489d019aaaec700b352bf3d1a2bfb2ae302c03101f68ee44682bea59c336'),
    ('96', '07'): ('High Contrast #2 (extra large)', '357x195', 'bb79f3ba97c0ebdbdb618ac4b9863eb01ee4ece12355dddf5ce74c3799af9306'),
    ('96', '08'): ('High Contrast #2 (large)', '357x195', '87c5439b18c19371c53a48522cd34f958cf12118a538d77fcfebf0e6afea099b'),
    ('96', '09'): ('High Contrast Black', '357x195', '6a80d1905086fbb483a6cabab8e3dfa7fc5b42a0dad30e8b9020cff9326240e3'),
    ('96', '10'): ('High Contrast Black (extra large)', '357x195', '740b0983f0d3f0440fd460499123c2f78b09d5b94bcc6bead8369156a0553caf'),
    ('96', '11'): ('High Contrast Black (large)', '357x195', 'de28ef1c3b31348b5693448833c7793f52bd8c3852a2679c4b34a8b9e61288c2'),
    ('96', '12'): ('High Contrast White', '357x195', '397c787c85e4eeeecfad480d84f0ea9fa691fe3113821402f88790f007fd922f'),
    ('96', '13'): ('High Contrast White (extra large)', '357x195', 'fe437c4af421f5910e97281f715ef0ce0cbf7a51dac089d08a9448644f6fc516'),
    ('96', '14'): ('High Contrast White (large)', '357x195', '2bb2f270d7165fb7b761784f4f45052b686949db724eceda549c6a47b5d3f26e'),
    ('96', '15'): ('Lilac', '357x195', '908c35ec8581dbd30fe85d3830fe964d2e85c995541d52b25cef7d21e05580fd'),
    ('96', '16'): ('Lilac (large)', '357x195', 'b42019233f733b4d604e46273a5f3bc643304deff2b2629dc61bb95d97e00b9c'),
    ('96', '17'): ('Maple', '357x195', '7f2b3b12d722ef7168ad11e3a923db3111aae20c115f639ee6b695f2be7eccc0'),
    ('96', '18'): ('Marine (high color)', '357x195', '7b00854c09cfd5205656f1bcab801612738a4c5707c1f8b1ff63494a00f4d0db'),
    ('96', '19'): ('Plum (high color)', '357x195', '22ef2304646fc03280f137aaf91421d25c33415c850698ad4711101d744b5a30'),
    ('96', '20'): ('Pumpkin (large)', '357x195', '0b25d37e676b69b81ccd53f18dd88221f56f3bd2a0f7768e2a3f68ab96e67791'),
    ('96', '21'): ('Rainy Day', '357x195', 'aaa4c8860cda545c357b8a8f6374179326318b310ad5de6ea6f8d442fd82a5c7'),
    ('96', '22'): ('Red, White, and Blue (VGA)', '357x195', '29e64e2c097efe5b4cc6d59a8ee5f6f909153ab0314b23eb1487ae9411f8c0ad'),
    ('96', '23'): ('Rose', '357x195', 'aef60d40f3ea4bb65ad011574ebe14320918a659e7a7a57ed184a2e1345f1f33'),
    ('96', '24'): ('Rose (large)', '357x195', '1fe2798e9a943c3afb1d58a8f052efdace1b480a6815bee2ae6d7fb6fe205473'),
    ('96', '25'): ('Slate', '357x195', '6849a7f2e0b9e1c49b71efc7d8b2d48582718aafb388bf203a0f2877a3a05917'),
    ('96', '26'): ('Spruce', '357x195', '85968123ce4a1816e976e28310a21019364c65d0d3d120f8dcb701cfb935eedc'),
    ('96', '27'): ('Storm (VGA)', '357x195', '1fb84e7c737b0ad9d8b8fc41a0f425f7b70f0b5732805ebd684c9e15214c1e57'),
    ('96', '28'): ('Teal (VGA)', '357x195', 'b4f3e4810e4e410dc74916929e5db8be8203c1b7a7cd260dd76b9ce283364616'),
    ('96', '29'): ('Wheat', '357x195', '25d67456b04d6678480521b57deec02d17c903201778b188fbf7e14621d4d7db'),
    ('96', '30'): ('Windows Standard', '357x195', '21c44d4f5db5659f1320d8ff6980e0073ae86be3bba7463eef5329a1c41f09bb'),
    ('96', '31'): ('Windows Standard (extra large)', '357x195', '4e88d37bca7ad73941ee31b9af3979261026114364c63fc4be482ebf2c7ba4ef'),
    ('96', '32'): ('Windows Standard (large)', '357x195', '1e8edd1ba0914d98d0f7b0a8dfdb23f8bd5ab7594fff0d735cf3acbc0bff6422'),
    ('120', '00'): ('Brick', '476x240', '707e7c7efc613da7d10a407370a730f974e7806e8c25c621fc878216ebcb3d86'),
    ('120', '01'): ('Desert', '476x240', '7677fd6d6750de82f093f7a5ecf97b899b0613999a733801e54643dc95dc6c23'),
    ('120', '02'): ('Eggplant', '476x240', '4fdd1490cb29f501e4b9ed5752884ef7d201a829371941acc36a44479b7653ec'),
    ('120', '03'): ('High Contrast #1', '476x240', '2a1e98a1c0e4511ddae99498c561e7a67482bbcca32a143ccd609fda0205ea5e'),
    ('120', '04'): ('High Contrast #1 (extra large)', '476x240', '9e30dafd0c8b604cf6975e8559c97ebddcebc7ae6cc4f00f56908aea3d1d2258'),
    ('120', '05'): ('High Contrast #1 (large)', '476x240', '491a3ecc363728b921733fcb16f564b53c855c5afc1105a5f7885c10b43a9aeb'),
    ('120', '06'): ('High Contrast #2', '476x240', '0c6e54c6d594f62ddd49dd237bb97588bc761417e05a49b05b508b35aa9154c2'),
    ('120', '07'): ('High Contrast #2 (extra large)', '476x240', '73b08fe08ef0959813a651ab97f8b64f25e40c7b24c6eb366f47f17322856ba5'),
    ('120', '08'): ('High Contrast #2 (large)', '476x240', 'bc844399f104117a3aa8c5a92c42b996792242c523b2a71837e0cafa8354de56'),
    ('120', '09'): ('High Contrast Black', '476x240', 'b1a75484fb4ab4510e9d125432137575508e2ce502314a3253510e3f6838e84e'),
    ('120', '10'): ('High Contrast Black (extra large)', '476x240', '49792f19217b1a5d40c39becc5fb42a5e92078c1b5ec240f067fcb7f1f85556e'),
    ('120', '11'): ('High Contrast Black (large)', '476x240', '296f1c23845016cb7ac087b2ce071cc293a3cc5ec50bf6812fb60e934b938fb7'),
    ('120', '12'): ('High Contrast White', '476x240', '3df1ddd02f347b369924ff29a3b51c1d38b25265d2cf08765d0aa9b4cf32852e'),
    ('120', '13'): ('High Contrast White (extra large)', '476x240', 'ff2e96e32b4ec93aaeb3b32059e71534f7b35e6f1e38c2e0432c36fa8ca47cd8'),
    ('120', '14'): ('High Contrast White (large)', '476x240', '0bdc6e3e24fb5fb528df5232321c4a498b01881f50e0082b0bed7c1323c137ea'),
    ('120', '15'): ('Lilac', '476x240', 'c466b670dc4ed4f10a24fcca93e7fc88667355e50bdb9cc0206db86b91e55e40'),
    ('120', '16'): ('Lilac (large)', '476x240', '9d1bb5082b3381aa3277ffb983863e12ab722179414a1d7f8d7f574f396baeb7'),
    ('120', '17'): ('Maple', '476x240', 'db2945d3982147a7415ddfcecf45493ce074a42498cf7f73df53faeced60b2de'),
    ('120', '18'): ('Marine (high color)', '476x240', 'adda2a92acc0d78ea028811ba3f79f50e636d8f0793fe21ae52ea7b3ca91546b'),
    ('120', '19'): ('Plum (high color)', '476x240', '72a9cfd54594eb2961d6073998fb7893eb549df4bb7328a923f0f1233e5e9a6a'),
    ('120', '20'): ('Pumpkin (large)', '476x240', '719d47185695b47ede89415288fae9f94cfdfccb8d0ed4bd2efe0b827cc9370b'),
    ('120', '21'): ('Rainy Day', '476x240', '5dcedd006482c1b06c42efd1ad3bbe0b15949f80dcac475230296259a1776991'),
    ('120', '22'): ('Red, White, and Blue (VGA)', '476x240', 'd68c9b309e379d77c3b94409fb60f3fb8dd085ced5e0982bd388e41dd4048728'),
    ('120', '23'): ('Rose', '476x240', '741f8ffb6f175d23d71659c8af33a884c9b29a536f23d4a1af16d0eba8161918'),
    ('120', '24'): ('Rose (large)', '476x240', '9e157c0a020f455119418187e9e15ee18308e95fde48f1d2291fefa5916ca789'),
    ('120', '25'): ('Slate', '476x240', '121dde75a2b563737a2886b2bb8667394e5d1af0e4abbe3264913035ef54ba58'),
    ('120', '26'): ('Spruce', '476x240', '1d27493bf2994e05a5723d7fba19788b9b106fed08c4e79a89c20c9cf7c482b1'),
    ('120', '27'): ('Storm (VGA)', '476x240', 'b7d96cf0ba4609c5753f4885dbae0bf186a518c4266426d3463a6dab8fecec46'),
    ('120', '28'): ('Teal (VGA)', '476x240', '666a8ad25ed716f21b473ffc769517d37c3702ccfb6ecdf9066316f0c7fb7772'),
    ('120', '29'): ('Wheat', '476x240', '71fe441b3bce409a3b3f8d5a36623ffaba1327234e3b8bb8a784c64dccc54551'),
    ('120', '30'): ('Windows Standard', '476x240', '17ca317a73b46037ba477502a9415713eeb8026804dc1762efc1acda7ba2662f'),
    ('120', '31'): ('Windows Standard (extra large)', '476x240', '1c1ebb0a6f1de54a5f8dd0384f46d5f188f4ff6282a9bfb0d6cdb9c4a827cd90'),
    ('120', '32'): ('Windows Standard (large)', '476x240', '9e2698c037133fc5aba9c66266b2c9f358407eafd551df00cb3d22d53e91907d'),
}
# Schemes with colours a display of 16 bits per pixel cannot show: Windows
# dithers them, two neighbouring colours in a pattern, where Neo98 draws the
# nearest. Their digests are not compared; with --reference the pictures are,
# averaged over 3 by 3 pixels, every channel within 16.
DITHERED = {('96', n) for n in ('00', '01', '15', '16', '17', '18', '20', '21', '23', '24', '25', '26', '29')} | \
    {('120', n) for n in ('00', '01', '15', '16', '17', '18', '20', '21', '23', '25', '26', '29')}
# Not yet as in Windows: (dots per inch, scheme number) -> what differs.
KNOWN = {
    ('96', '04'): 'the client edge of the window shows under the wrapped menu bar in Neo98, a few rows higher than Windows covers it',
    ('96', '07'): 'the client edge of the window shows under the wrapped menu bar in Neo98, a few rows higher than Windows covers it',
    ('96', '10'): 'the client edge of the window shows under the wrapped menu bar in Neo98, a few rows higher than Windows covers it',
    ('96', '13'): 'the client edge of the window shows under the wrapped menu bar in Neo98, a few rows higher than Windows covers it',
    ('96', '12'): 'the items Disabled and Selected of the bar stand two pixels further right in Windows',
    ('120', '12'): 'the items Disabled and Selected of the bar stand two pixels further right in Windows',
}


def steps(path: Path):
    """The picture's rows as bytes of rounded 5-6-5 steps, and its size."""
    from PIL import Image
    image = Image.open(path).convert('RGB')
    width, height = image.size
    data = image.tobytes()
    out = bytearray()
    for i in range(0, len(data), 3):
        r, g, b = data[i], data[i + 1], data[i + 2]
        out += bytes((min(31, (r + 4) >> 3), min(63, (g + 2) >> 2), min(31, (b + 4) >> 3)))
    return bytes(out), width, height


def digest(path: Path):
    data, width, height = steps(path)
    return f'{width}x{height}', hashlib.sha256(data).hexdigest()


def averaged(port: Path, windows: Path):
    """Pixels whose 3 by 3 averages differ by more than 16 in a channel."""
    from PIL import Image, ImageFilter
    a = Image.open(windows).convert('RGB').filter(ImageFilter.BoxBlur(1))
    b = Image.open(port).convert('RGB').filter(ImageFilter.BoxBlur(1))
    if a.size != b.size:
        return -1
    x, y = a.tobytes(), b.tobytes()
    return sum(1 for i in range(0, len(x), 3) if max(abs(x[i + k] - y[i + k]) for k in range(3)) > 16)


def compare(port: Path, windows: Path, diff: Path):
    """Pixels that differ, and a picture of Windows, the port and the
    differences side by side."""
    from PIL import Image
    a, wa, ha = steps(windows)
    b, wb, hb = steps(port)
    if (wa, ha) != (wb, hb):
        return -1
    differing = [i // 3 for i in range(0, len(a), 3) if a[i:i + 3] != b[i:i + 3]]
    if differing:
        left, right = Image.open(windows).convert('RGB'), Image.open(port).convert('RGB')
        mask = Image.new('RGB', (wa, ha), (0, 0, 0))
        for p in differing:
            mask.putpixel((p % wa, p // wa), (255, 0, 0))
        side = Image.new('RGB', (wa * 3 + 20, ha), (255, 0, 255))
        side.paste(left, (0, 0))
        side.paste(right, (wa + 10, 0))
        side.paste(mask, (2 * wa + 20, 0))
        diff.parent.mkdir(parents=True, exist_ok=True)
        side.save(diff)
    return len(differing)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--reference', type=Path)
    args = parser.parse_args()
    pristine = win98_c.use_pristine()
    if win98_c.kernel_version(pristine) < (4, 10):
        print('SKIP: the previews of Windows 95 OSR2 are not measured; WINDOWS98 holds those of Windows 98 SE',
              flush=True)
        return 77
    out = neo98.output_directory('appearance-preview')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if args.no_build else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-O1', str(ROOT / 'tools/appearance_preview_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-luser32', '-lgdi32', '-lkernel32', '-ladvapi32', '-o', str(drive / 'APPEAR.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='240',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)

    def run(name, command):
        with (out / f'{name}.txt').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\APPEAR.EXE',
                            '--command', f'C:\\APPEAR.EXE {command}', '--quiet', '--desktop', '800x600',
                            '--system-tree', str(drive), '--drive-c', str(drive), '--registry',
                            str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')], cwd=out, env=env,
                           stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=360)

    lines = []
    try:
        run('96', 'capture')
        lines += (win98_c.path('C:\\APPEAR\\OUT.TXT', drive) or Path('/dev/null')).read_text(errors='replace').splitlines()
        run('set-120', 'set 120')
        run('120', 'capture')
        lines += (win98_c.path('C:\\APPEAR\\OUT.TXT', drive) or Path('/dev/null')).read_text(errors='replace').splitlines()
        pictures = out / 'pictures'
        pictures.mkdir()
        folder = win98_c.path('C:\\APPEAR', drive)
        for picture in sorted(folder.glob('P*.BMP')) if folder else []:
            shutil.copy2(picture, pictures / picture.name.upper())
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    (out / 'OUT.TXT').write_text('\n'.join(lines) + '\n')
    names = {}
    for line in lines:
        m = re.match(r'scheme (\d\d) (.*) (\d+)x(\d+)$', line)
        if m:
            names.setdefault(m.group(2), m.group(1))
    checks = {f'both sizes ran to their end: {lines.count("done")}': lines.count('done') == 2}
    have = {}
    for picture in sorted((out / 'pictures').glob('P*.BMP')):
        m = re.match(r'P(\d+)_(\d\d)\.BMP$', picture.name)
        if m:
            have[(m.group(1), m.group(2))] = picture
    for key, (name, size, sha) in WINDOWS98.items():
        picture = have.get(key)
        got = digest(picture) if picture else None
        same = got == (size, sha)
        label = f'{key[0]} dpi {name}: {"as Windows" if same else got}'
        windows = args.reference / f'P{key[0]}_{key[1]}.BMP' if args.reference else None
        if windows and picture and windows.is_file() and not same:
            label += f', {compare(picture, windows, out / "diff" / f"{key[0]}-{key[1]}.png")} pixels differ'
        if key in KNOWN:
            print(f'known {label} ({KNOWN[key]})', flush=True)
            continue
        if key in DITHERED:
            if windows and picture and windows.is_file():
                apart = averaged(picture, windows)
                checks[f'{key[0]} dpi {name}: dithered by Windows, {apart} pixels apart when averaged'] = apart == 0
            else:
                print(f'not compared {label} (Windows dithers its colours at 16 bits per pixel)', flush=True)
            continue
        checks[label] = same
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'Pictures in {out / "pictures"}', flush=True)
    print(f'appearance preview host: {sum(checks.values())} of {len(checks)} checks passed', flush=True)
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
