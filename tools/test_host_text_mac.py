#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Spanish and French texts of the Mac menu bar (tools/host_text_mac.h): every
fixed text of the menus has both, names and numbers go into them, and a run without a
screen stays English, which is what the other tests read."""
from pathlib import Path
import os
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402
import setup_win98  # noqa: E402
from test_support import skip  # noqa: E402

TOOLS = Path(__file__).resolve().parent
STRING = r'@"(?:[^"\\]|\\.)*"(?:\s*@"(?:[^"\\]|\\.)*")*'
SPANISH = {'Machine': 'Máquina', 'Install Neo98 1.2 …': 'Instalar Neo98 1.2…', '3 saved states': '3 estados guardados',
           'Open "A.EXE"': 'Abrir «A.EXE»', 'D: /Volumes/Games': 'D: /Volumes/Games', 'Drive C': 'Unidad C',
           'Drive E': 'Unidad E', 'Drive Doom (running)': 'Drive Doom (en ejecución)'}
SPANISH_NAMES = {'Drive Doom (running)': 'Drive Doom (en ejecución)', 'Program: A (running)': 'Programa: A (running)',
                 '/Games (running)': '/Games (running)'}
FRENCH = {'Machine': 'Machine', 'Install Neo98 1.2 …': 'Installer Neo98 1.2…', '3 saved states': '3 états enregistrés',
          'Open "A.EXE"': 'Ouvrir «\u00a0A.EXE\u00a0»', 'D: /Volumes/Games': 'D: /Volumes/Games', 'Drive C': 'Lecteur C',
          'Drive E': 'Lecteur E', 'Drive Doom (running)': 'Drive Doom (en cours d’exécution)'}
FRENCH_NAMES = {'Drive Doom (running)': 'Drive Doom (en cours d’exécution)',
                'Program: A (running)': 'Programme\u00a0: A (running)', '/Games (running)': '/Games (running)'}


def main():
    if sys.platform != 'darwin':
        skip('needs macOS')
    header = (TOOLS / 'host_text_mac.h').read_text()
    tables = {}
    for language in ('Spanish', 'French'):
        table = header.split(f' *{language}Texts()', 1)[1].split('\n    };\n', 1)[0]
        pairs = re.findall(r'^        @"((?:[^"\\]|\\.)*)" :\n            @"((?:[^"\\]|\\.)*)",$', table, re.M)
        tables[language] = dict(pairs)
        assert len(tables[language]) == len(pairs) > 100, 'a text is there twice'
        for english, translated in pairs:
            assert english.count('%@') == translated.count('%@'), english
    texts = tables['Spanish']
    assert texts.keys() == tables['French'].keys(), texts.keys() ^ tables['French'].keys()
    for name in ('host_menu.mm', 'host_game_menu.mm', 'host_setup.mm'):
        source = (TOOLS / name).read_text()
        for used in re.findall(r'(?:\bTr\(|\bItem\(\w+, |\bSubmenu\(\w+, )(' + STRING + ')', source):
            text = ''.join(re.findall(r'@"((?:[^"\\]|\\.)*)"', used))
            assert text in ('', 'Neo98') or text in texts, f'{name}: no translation of {text!r}'
    # What the assistant says goes through message:, and what setup prints
    # becomes the line above the progress bar.
    said = re.findall(r'message:"([^"]+)"\]', (TOOLS / 'host_setup.mm').read_text())
    said += [*setup_win98.MILESTONES.values(),
             *(label for language in setup_win98.LANGUAGES.values() for *_, label in language.get('dialogs', ()))]   # no QEMU for the Russian CD
    for name in ('direct_setup.py', 'direct_setup/install.py'):   # the steps of the setup without QEMU
        steps = re.findall(r'''progress\.step\(\d+, \d+, (?:'([^']+)'|"([^"]+)")''', (TOOLS / name).read_text())
        assert steps, name
        said += [one or other for one, other in steps]
    for text in said:
        assert text in texts, f'no translation of {text!r}'
    out = neo98.output_directory('host-text-mac')
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test-host-text-mac'
    subprocess.run(['clang++', '-std=c++17', '-fobjc-arc', '-Wall', '-Werror', str(TOOLS / 'test_host_text_mac.mm'),
                    '-framework', 'Foundation', '-o', str(binary)], env=neo98.tool_environment(), check=True)

    def run(**settings):
        env = {key: value for key, value in os.environ.items() if key != 'NEO98_LANGUAGE'}
        return subprocess.run([str(binary), *SPANISH], env=dict(env, **settings), capture_output=True, text=True,
                              check=True).stdout.splitlines()
    assert run(NEO98_LANGUAGE='es') == [*SPANISH.values(), *SPANISH_NAMES.values()], run(NEO98_LANGUAGE='es')
    assert run(NEO98_LANGUAGE='fr') == [*FRENCH.values(), *FRENCH_NAMES.values()], run(NEO98_LANGUAGE='fr')
    assert run(NEO98_LANGUAGE='en') == [*SPANISH, *SPANISH_NAMES]
    assert run(SDL_VIDEODRIVER='dummy') == [*SPANISH, *SPANISH_NAMES]
    print(f'HOST TEXT MAC PASS: {len(texts)} texts')
    return 0


if __name__ == '__main__':
    sys.exit(main())
