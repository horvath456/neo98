#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The table of loaded locales, the sort orders of locales and GetCPInfoExA.

tools/nls_limits_fixture.c, the same program in Windows 95 OSR2 and Windows
98 SE under QEMU (each started first after Windows starts), and here on a
private copy of drive C:. It starts copies of itself, each a new process, and
asks the locales of the registry's list one way at a time: GetLocaleInfoA
(LOCALE_SENGLANGUAGE out of LOCALE.NLS, LOCALE_SLANGUAGE out of KERNEL32's
string table), IsValidLocale with LCID_INSTALLED and LCID_SUPPORTED,
GetDateFormatA and CompareStringA. What it measured:

  no limit per process   a process that asks every locale one after the
                         other gets the answers each one gets asked first in
                         a new process (93 locales in Windows 95, 99 in
                         Windows 98): GetLocaleInfoA answers the installed
                         ones (those the registry names), IsValidLocale
                         supports all of them.
  sort orders            the locales with a sort order of their own (their
                         overrides in the ANSI code page's file, CP_1252.NLS:
                         13 in Windows 95, 33 in Windows 98) are valid and
                         compare by it, Swedish too: "a with ring" after "z"
                         in Swedish and Finnish (and in Windows 98 Swedish of
                         Finland, which Windows 95 has no override for).
                         KERNEL32 keeps the data of a locale and the table of
                         its sort order in one heap all processes share,
                         until Windows restarts, and the heap fills: after 30
                         of the 33 of Windows 98 were validated in a new
                         session the last three were refused, and then most
                         locales not asked before, in every new process; in
                         Windows 95 the locales asked after its 13 tables
                         from about the fortieth on. The runs that asked
                         the locales first answered as the checks expect;
                         Neo98 keeps no such heap and answers as Windows in
                         a session with room left.
  compressions, pages    Danish and Norwegian ("aa") and traditional Spanish
                         ("ch", "ll") sort pairs of letters as one; the
                         fixture does not compare in such locales nor in
                         those of code pages other than 1252 ("-"):
                         tools/test_compare_locale_host.py does.
  GetCPInfoExA           Windows 98: for every page IsValidCodePage takes,
                         the name of KERNEL32's resource of the type CODEPAGE
                         ("1252  (ANSI - Latin I)"), the default character
                         3Fh both ways and no lead bytes; another page is 87;
                         UTF-7 and UTF-8 answer 0 and leave the last error as
                         it was; flags with another page are 1004. Windows 95
                         has no GetCPInfoExA.

    build/analysis-venv/bin/python tools/test_nls_limits_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

# GetCPInfoExA in Windows 98 SE: page -> the line's fields after the page
# (answer, MaxCharSize, DefaultChar, LeadByte, UnicodeDefaultChar, CodePage,
# CodePageName), or the answer and the last error.
NAMES_98 = {
    0: '1252|1252  (ANSI - Latin I)', 1: '437|437   (OEM - United States)',
    437: '437|437   (OEM - United States)', 737: '737|737   (OEM - Greek 437G)', 775: '775|775   (OEM - Baltic)',
    850: '850|850   (OEM - Multilingual Latin I)', 852: '852|852   (OEM - Slovak Latin II)',
    855: '855|855   (OEM - Cyrillic)', 857: '857|857   (OEM - Turkish)', 866: '866|866   (OEM - Russian)',
    869: '869|869   (OEM - Modern Greek)', 1250: '1250|1250  (ANSI - Eastern Europe)',
    1251: '1251|1251  (ANSI - Cyrillic)', 1252: '1252|1252  (ANSI - Latin I)', 1253: '1253|1253  (ANSI - Greek)',
    1254: '1254|1254  (ANSI - Turkish)', 1257: '1257|1257  (ANSI - Baltic)',
    20866: '20866|20866 (Russian - KOI8)', 28591: '28591|28591 (ISO 8859-1 Latin I)',
    28592: '28592|28592 (ISO 8859-2 Eastern Europe)', 28595: '28595|28595 (ISO 8859-5 Cyrillic)',
    28597: '28597|28597 (ISO 8859-7 Greek)',
}
CPINFOEX_98 = {page: '1|1|3f 00|00 00|003f|' + text for page, text in NAMES_98.items()}
CPINFOEX_98.update({page: '0|87' for page in (2, 37, 500, 708, 860, 861, 862, 863, 865, 874, 932, 1200, 1255,
                                              1256, 1258, 10000, 10029, 20127, 28593, 28594, 28596, 28598,
                                              28599)})
CPINFOEX_98.update({65000: '0|0', 65001: '0|0', '1252 flags 1': '0|1004', '65001 flags 1': '0|0',
                    '65000 after error 1234': '0|1234', '2 after error 1234': '0|87'})
# CompareStringA(locale, "a with ring", "z"), and IsValidLocale(LCID_INSTALLED),
# each locale asked first in a new process.
# Danish and traditional Spanish have compressions ("aa", "ch", "ll"), which
# Neo98 does not have: the fixture does not compare in them (-1).
SWEDEN = {
    (4, 0): {'041D': 3, '081D': 1, '040B': 3, '0406': -1, '0414': -1, '0814': -1, '040A': -1, '0C0A': 1, '0407': 1,
             '0409': 1},
    (4, 10): {'041D': 3, '081D': 3, '040B': 3, '0406': -1, '0414': -1, '0814': -1, '040A': -1, '0C0A': 1, '0407': 1,
              '0409': 1},
}


def pattern(line):
    """The string of 1 and 0 after the label of a line."""
    return line.split(': ', 1)[1].split()[0] if ': ' in line else ''


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('nls-limits')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    version = win98_c.kernel_version(drive)
    windows95 = version < (4, 10)
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/nls_limits_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-ladvapi32', '-o', str(drive / 'NLSLIMIT.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='600',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    registry = win98_c.journal(pristine)
    if registry.is_file():
        shutil.copy2(registry, out / 'c.registry')
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\NLSLIMIT.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=900)
    written = win98_c.path('C:\\NLSLIMIT.TXT', drive)
    lines = written.read_bytes().decode('latin-1').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    (out / 'NLSLIMIT.TXT').write_text('\n'.join(lines) + '\n', encoding='latin-1')
    got = {}
    for line in lines:
        head = line.split(': ', 1)[0]
        got.setdefault(head, line)
    listed = next((line.split()[1:] for line in lines if line.startswith('list ')), [])
    installed = ''.join('0' if name.endswith('-') else '1' for name in listed)
    checks = {f'the fixture went through all its lines (KERNEL32 {version[0]}.{version[1]:02d})': 'done' in lines,
              f'the registry lists the locales ({len(listed)})': len(listed) >= 90}
    # Every way: one process asking them all answers as a new process for each.
    for kind in 'elvs':
        fresh, walk = pattern(got.get(f'fresh {kind}', '')), pattern(got.get(f'walk {kind}', ''))
        checks[f'{kind}: one process for all answers as one for each ({walk.count("1")} of {len(walk)})'] = \
            fresh == walk and len(walk) == len(listed)
    checks['GetLocaleInfoA answers the installed locales, those the registry names'] = \
        pattern(got.get('walk e', '')) == installed
    checks['LOCALE_SLANGUAGE and LCID_SUPPORTED answer every locale of the list'] = \
        pattern(got.get('walk l', '')) == pattern(got.get('walk s', '')) == '1' * len(listed)
    sorted_list = next((line.split()[1:] for line in lines if line.startswith('sorted')), [])
    compressed = {lcid.rstrip('+') for lcid in sorted_list if lcid.endswith('+')}
    checks['GetDateFormatA and IsValidLocale(LCID_INSTALLED) answer the installed ones'] = \
        pattern(got.get('walk d', '')) == pattern(got.get('walk v', '')) == installed
    # CompareStringA: not asked ("-") in an installed locale with compressions
    # or of a code page other than 1252, else as IsValidLocale.
    compare = pattern(got.get('walk c', ''))
    skipped = {name.rstrip('-') for name, flag in zip(listed, compare) if flag == '-'}
    checks[f'CompareStringA compares in the others ({len(skipped)} not asked)'] = \
        len(compare) == len(listed) and \
        all(flag == want for flag, want in zip(compare, installed) if flag != '-') and \
        all(want == '1' for flag, want in zip(compare, installed) if flag == '-') and \
        compressed & {name.rstrip('-') for name in listed} <= skipped
    for label in ('after them e', "after 0409 and 0407 200 times e", "after a program's start e"):
        line = next((line for line in lines if line.startswith(label)), '')
        checks[f'{label.rsplit(" ", 1)[0]}: as before'] = pattern(line) == installed
    # The locales with a sort order of their own: every one valid and
    # compared by, in either order; the alternate sort of German (phone
    # book, 10407) is no locale of its own.
    own = ''.join('0' if lcid.rstrip('+') == '10407' else '1' for lcid in sorted_list)
    reverse = own[::-1]
    compare = ''.join('-' if lcid.endswith('+') else flag for lcid, flag in zip(sorted_list, own))
    checks[f'the {len(sorted_list)} locales with a sort order of their own in the code page file, '
           f'{len(compressed)} with compressions'] = \
        len(sorted_list) == (14 if windows95 else 34) and len(compressed) == (5 if windows95 else 4)
    for label, want in (('sort e forward', own), ('sort v reverse', reverse), ('sort v forward', own),
                        ('sort c forward', compare)):
        line = next((line for line in lines if line.startswith(label)), '')
        checks[f'{label}: {pattern(line)}'] = pattern(line) == want
    for lcid, order in SWEDEN[version if windows95 else (4, 10)].items():
        first = next((line for line in lines if line.startswith(f'sweden {lcid} first')), '')
        again = next((line for line in lines if line.startswith(f'sweden {lcid} again')), '')
        checks[f'{lcid} asked first is installed and compares "\\xe5" with "z" as {order}: {first[7:60]!r} '
               f'{again[7:]!r}'] = 'inst 1 supp 1' in first and again.endswith(f'inst 1 compare {order}')
    # Another process holding locales changes nothing.
    held = [line for line in lines if 'walk e:' in line and (line.startswith('while') or line.startswith('after it'))]
    checks['another process holding 30 locales changes nothing'] = \
        len(held) == 2 and all(line.rsplit('walk e: ', 1)[1].split()[0] == installed for line in held)
    if windows95:
        print('     Windows 95 has no GetCPInfoExA; its answers are not compared')
    else:
        for page, want in CPINFOEX_98.items():
            line = next((line for line in lines if line.startswith(f'cpinfoex {page}|')), '')
            checks[f'GetCPInfoExA {page}: {line[9:]!r} (Windows: {want!r})'] = \
                line == f'cpinfoex {page}|{want}'
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt', 'answers:', out / 'NLSLIMIT.TXT')
    print(f'nls limits host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
