#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A change of the display mode the way Display Properties of Windows 95 makes it.

The Settings page of Windows 95 (DESKCP16.DLL) changes a mode at once only
when SETUPX's Display_SetMode finds the loaded DISPLAY module to be the
driver the registry names for the adapter, when ChangeDisplaySettings
accepts CDS_TEST | CDS_RESET for the new mode, and then it calls
ChangeDisplaySettings with CDS_RESET and a DEVMODE that names no size: the
mode is the one Display_SetMode wrote into HKCC\\Display\\Settings. Neo98
answered DISPLAY.DRV for the module, a file no Windows has, refused CDS_RESET
as a bad flag and took the host's size for the mode of the registry, so the
page asked for a restart. Three parts:

  flags    tools/display_change_flags_fixture.c: CDS_TEST with each flag on
           the current mode, against what Windows 98 SE and 95 OSR2 answered
           under QEMU (by the Windows on the drive)
  module   tools/display_module_win16_fixture.asm: the file of the DISPLAY
           module is FRAMEBUF.DRV, the driver of the port's adapter
  registry tools/display_registry_mode_fixture.c on neo98-kms with the
           host's size: CDS_RESET without a size keeps the host's size until
           the program writes "Resolution" itself, takes 800 by 600 then, and
           the host's size again once the program writes that back

    build/analysis-venv/bin/python tools/test_display_change_host.py [--no-build]

Results in build/display-change/results.json.
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc', 'nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixtures with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
import native_app  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

# ChangeDisplaySettingsA(current mode, CDS_TEST | flag), measured under QEMU
# on 28 November 2026: 0 is DISP_CHANGE_SUCCESSFUL, -4 BADFLAGS, -5 BADPARAM.
FLAGS98 = {'0': '0', '1': '0', '4': '0', '8': '0', '10': '0', '20': '-5', '40': '-4', '8000000': '-4',
           '10000000': '0', '20000000': '0', '40000000': '0', '80000000': '0'}
FLAGS95 = {'0': '0', '1': '-4', '4': '0', '8': '-4', '10': '-4', '20': '-4', '40': '-4', '8000000': '-4',
           '10000000': '-4', '20000000': '-4', '40000000': '0', '80000000': '0'}
MINGW = ['-Os', '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
         '-mwindows', '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4']


def values(path):
    text = path.read_text(errors='replace') if path else ''
    return dict(line.split('=', 1) for line in text.split() if '=' in line)


def host(binary, drive, out, exe, name):
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / f'{name}.log').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', exe, '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)


def main():
    pristine = win98_c.use_pristine()
    windows95 = win98_c.kernel_version(pristine) < (4, 10)
    out = neo98.output_directory('display-change')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    kms = ROOT / 'build/native-app/neo98-kms'
    if '--no-build' not in sys.argv:
        native_app.build_kms_host()
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    (drive / win98_c.PRISTINE_MANIFEST).unlink(missing_ok=True)
    env = neo98.tool_environment()
    subprocess.run(['i686-w64-mingw32-gcc', *MINGW, str(ROOT / 'tools/display_change_flags_fixture.c'),
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'CDSFLAGS.EXE')], env=env, check=True)
    subprocess.run(['i686-w64-mingw32-gcc', *MINGW, str(ROOT / 'tools/display_registry_mode_fixture.c'),
                    '-lkernel32', '-luser32', '-ladvapi32', '-o', str(drive / 'REGMODE.EXE')], env=env, check=True)
    win16_fixture.assemble(ROOT / 'tools/display_module_win16_fixture.asm', out / 'DISPMOD.EXE', 'DISPMOD', env)
    shutil.copyfile(out / 'DISPMOD.EXE', drive / 'DISPMOD.EXE')
    try:
        host(binary, drive, out, 'C:\\CDSFLAGS.EXE', 'flags')
        host(binary, drive, out, 'C:\\DISPMOD.EXE', 'module')
        kms_env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KMS_OUTPUT='image:1024x768')
        for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
            kms_env.pop(variable, None)
        result = subprocess.run([str(kms), '--drive-c', str(drive), '--desktop', '1024x768', '--exe', 'C:\\REGMODE.EXE',
                                 '--time-limit', '60'], cwd=ROOT, env=kms_env, capture_output=True, text=True,
                                timeout=120)
        (out / 'registry.log').write_text(result.stdout + result.stderr)
        flags = values(win98_c.path('C:\\CDSFLAGS.TXT', drive))
        module_file = win98_c.path('C:\\DISPMOD.TXT', drive)
        module = module_file.read_bytes().split(b'\0')[0].decode('latin-1') if module_file else ''
        mode = values(win98_c.path('C:\\REGMODE.TXT', drive))
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    wanted = FLAGS95 if windows95 else FLAGS98
    differ = [f'{flag}: {flags.get("test_" + flag)} (Windows: {answer})' for flag, answer in wanted.items()
              if flags.get('test_' + flag) != answer]
    size = lambda step: (mode.get(f'{step}_width'), mode.get(f'{step}_height'))
    checks = {
        f'flags: CDS_TEST with each flag answers as Windows {"95" if windows95 else "98"} does'
        + (': ' + ', '.join(differ) if differ else ''): flags.get('done') == '1' and not differ,
        f'module: the DISPLAY module is the adapter\'s driver: {module!r}':
            module.upper() == 'C:\\WINDOWS\\SYSTEM\\FRAMEBUF.DRV',
        f'registry: the host\'s size before the program wrote one: {size("start")} {size("unwritten")}':
            size('start') == ('1024', '768') and size('unwritten') == ('1024', '768')
            and mode.get('unwritten_result') == '0',
        f'registry: the size the program wrote, after CDS_RESET: {size("written")}':
            size('written') == ('800', '600') and mode.get('written_result') == '0',
        f'registry: the host\'s size written back gives the host its size again: {size("back")}':
            size('back') == ('1024', '768') and mode.get('back_result') == '0' and mode.get('done') == '1',
    }
    (out / 'results.json').write_text(json.dumps({'flags': flags, 'module': module, 'mode': mode,
                                                  'checks': checks}, indent=1))
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    logs in', out)
        return 1
    print('display change: passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
