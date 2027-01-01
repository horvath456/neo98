#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The code pages of a machine: src/win98_code_pages.h beside the ones of Python.

Every table of the header, its capitals, the bytes DOS has for a name and the
names tools/win98_names.py gives the files of a machine. The names have to be
the same on both sides, or Setup and the runtime do not see the same files.

    python3 tools/test_code_pages.py
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402
import win98_names  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
SOURCE = r'''
#include "win98_code_pages.h"
#include "win98_short_alias.h"
#include "host_volume.h"
#include <cstdio>
#include <string>
using namespace Win98CodePages;
int main()
{
    for (const Page &page : Pages)
    {
        printf("page %u", unsigned(page.number));
        for (unsigned c = 0; c < 256; ++c) printf(" %x", Wide(page, c));
        printf("\n");
    }
    const unsigned pairs[][2] = {{1252, 850}, {1251, 866}, {1250, 852}, {1253, 737}, {1254, 857}, {1257, 775}};
    for (const auto &pair : pairs)
    {
        if (!Choose(pair[0], pair[1])) return 1;
        printf("upper %u", pair[0]);
        for (unsigned c = 0; c < 256; ++c) printf(" %x", unsigned(session.upper[c]));
        printf("\noem %u", pair[0]);
        for (unsigned c = 0; c < 256; ++c) printf(" %x", unsigned((unsigned char)OemByte(char(c))));
        printf("\nansi %u", pair[0]);
        for (unsigned c = 0; c < 256; ++c) printf(" %x", unsigned((unsigned char)FromOemByte(char(c))));
        printf("\nhost %u", pair[0]);
        for (unsigned c = 0x80; c < 256; ++c)
        {
            const std::string host = HostVolume::ToHost(std::string(1, char(c)).c_str());
            printf(" %x:", unsigned((unsigned char)HostVolume::ToGuest(host.c_str())[0]));
            for (unsigned char b : host) printf("%02x", unsigned(b));
        }
        printf("\n");
    }
    if (!Choose(936, 936) || CharacterSet() != 134 ||
        HostVolume::ToGuest(HostVolume::ToHost(std::string("\xd6\xd0", 2))) != std::string("\xd6\xd0", 2))
        return 2;
    Choose(1257, 775);
    if (Choose(932, 932) || session.ansi->number != 1257) return 1;
    Choose(1251, 866);
    char alias[13] = {};
    Win98ShortAlias::Candidate("\xcc\xee\xe8 \xe4\xee\xea\xf3\xec\xe5\xed\xf2\xfb", 1, alias);
    printf("alias %s\n", alias);
    char odd[13] = {};
    Win98ShortAlias::Candidate("\x93\xcc\xee\xe8\x94 \xe4\xee\xea", 1, odd);
    printf("alias %s\n", odd);
}
'''


def main():
    out = neo98.output_directory('code-pages')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    (out / 'pages.cpp').write_text(SOURCE)
    binary = out / 'pages'
    subprocess.run(['clang++', '-std=c++17', '-O1', '-Wall', '-I', str(ROOT / 'src'), '-I', str(ROOT / 'tools'), str(out / 'pages.cpp'),
                    *(['-liconv'] if sys.platform == 'darwin' else []), '-o', str(binary)],
                   env=neo98.tool_environment(), check=True)
    lines = [line.split(b' ') for line in subprocess.run([str(binary)], stdout=subprocess.PIPE, check=True).stdout.splitlines()]
    pages, upper, oem, ansi, host, aliases = {}, {}, {}, {}, {}, []
    for kind, first, *rest in lines:
        if kind == b'alias': aliases.append(b' '.join([first, *rest])); continue
        number = int(first)
        if kind == b'host': host[number] = [v.split(b':') for v in rest]
        else: {b'page': pages, b'upper': upper, b'oem': oem, b'ansi': ansi}[kind][number] = [int(v, 16) for v in rest]
    assert set(pages) == set(win98_names.ANSI + win98_names.OEM), sorted(pages)
    for number, table in pages.items():
        for byte, wide in enumerate(table):
            expected = bytes([byte]).decode(f'cp{number}', 'windows')
            assert chr(wide) == expected, (number, hex(byte), hex(wide), expected)
    try:
        for number, table in upper.items():
            win98_names.use((number, 850))
            wrong = [(hex(b), hex(c), hex(win98_names.FOLD.get(b, b))) for b, c in enumerate(table) if win98_names.FOLD.get(b, b) != c]
            assert not wrong, ('capitals', number, wrong)
            for byte, (back, utf8) in enumerate(host[number], 0x80):
                name = bytes.fromhex(utf8.decode()).decode()
                assert name == win98_names.host_name(chr(byte)), ('host name', number, hex(byte), name)
                assert int(back, 16) == byte == ord(win98_names.guest_name(name)), ('guest name', number, hex(byte), back)
    finally:
        win98_names.use()
    for number, table in oem.items():
        for byte, there in enumerate(table):
            assert there == ord('_') and byte != ord('_') or ansi[number][there] == byte, ('OEM', number, hex(byte), hex(there))
    russian = lambda text: text.encode('cp1251')
    assert bytes(oem[1251][b] for b in russian('Привет, Ёжик № 7')) == 'Привет, Ёжик № 7'.encode('cp866')
    assert bytes(oem[1252][b] for b in 'Año é'.encode('cp1252')) == 'Año é'.encode('cp850')
    # A quotation mark of the ANSI page has no place in an alias, which is of the OEM page.
    assert aliases == [russian('МОИДОК~1'), russian('_МОИ_Д~1')], aliases
    # The marker of a drive, and the names of its files.
    with tempfile.TemporaryDirectory() as folder:
        drive = Path(folder)
        assert win98_names.pages(drive) == (1252, 850)
        win98_names.mark(drive, (1251, 866))
        assert (drive / '.neo98-codepage').read_text() == '1251 866\n' and win98_names.pages(drive) == (1251, 866)
        (drive / russian('Мои документы').decode('latin-1')).mkdir()
        (drive / 'Año.txt').touch()
        try:
            win98_names.use((1251, 866))
            win98_names.respell(drive)
            assert sorted(p.name for p in drive.iterdir() if p.name[0] != '.')[1:] == ['Мои документы'], list(drive.iterdir())
        finally:
            win98_names.use()
        win98_names.mark(drive, (1252, 850))
        assert not (drive / '.neo98-codepage').exists()
    print('CODE PAGES PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
