#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Find tab of Windows Help.

tools/help_find_fixture.c opens the Help Topics of IMGHELP.HLP, WINDOWS.HLP
and MPLAYER2.HLP (WinHelpA, HELP_FINDER), goes from tab to tab, takes the
Find Setup Wizard through Next and Finish and notes the dialogs and their
controls. Measured with the same program in Windows 98 SE under QEMU
(IMGHELP98, without the timing of the wizard): the wizard's two pages and
the Find page with its 24 matching words are what Neo98 shows. Windows does
the Find tab without FTLX0409.DLL, which setup does not install (the
installed disk has FTSRCH.DLL alone, as Neo98's drive).

MPLAYER2.HLP: FTSRCH.DLL builds the word list in memory it reserves and
commits in its exception handler. LCMapStringA, which Windows' KERNEL32
runs in the program's ring, writes into such a page; the access violation
goes to FTSRCH's handler, which commits the page and continues, and the
store runs again. Neo98's host-side LCMapStringA stopped WINHLP32 ("Guest
write violates page protection", the box of an illegal operation); it raises
the access violation now (Application::GateAccessViolation) and the word
list is built. Windows under QEMU was still building it after five
minutes, so only Neo98's end is checked: the Find page and no fault.

Not compared (KNOWN-GAPS.md): the hint of the Contents page, which says
"Click a topic, and then click Display" in Windows for these files, whose
first item is a topic, and "Click a book, and then click Open" in Neo98.

    build/analysis-venv/bin/python tools/test_help_find_host.py [--no-build]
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

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fixture_lines  # noqa: E402

IMGHELP98 = [
    'IMGHELP.HLP files fts=0 gid=0',
    'IMGHELP.HLP winhelp 1',
    'IMGHELP.HLP open dialog "Help Topics: Imaging Help" #32770',
    'IMGHELP.HLP open control #32770 0 visible=1 24,50,390,306 ""',
    'IMGHELP.HLP open control SysTreeView32 911 visible=1 24,76,378,275 ""',
    'IMGHELP.HLP open control Button 1 visible=1 185,374,75,23 "&Display"',
    'IMGHELP.HLP open control Button 1031 visible=1 266,374,75,23 "&Print..."',
    'IMGHELP.HLP open control Button 2 visible=1 347,374,75,23 "Cancel"',
    'IMGHELP.HLP open control SysTabControl32 910 visible=1 6,7,416,361 ""',
    'IMGHELP.HLP tab1 tab=1',
    'IMGHELP.HLP tab1 dialog "Find Setup Wizard" #32770',
    'IMGHELP.HLP tab1 control #32770 0 visible=1 11,11,432,228 "Find Setup Wizard"',
    'IMGHELP.HLP tab1 control Static 1047 visible=1 11,11,120,228 ""',
    'IMGHELP.HLP tab1 control Static 5008 visible=1 143,22,270,143 "Find enables you to search for specific words and phrases in help topics, instead of searching for information by category.\n\nBefore you can use Find, Windows m"',
    'IMGHELP.HLP tab1 control Button 1058 visible=1 143,169,270,16 "&Minimize database size (recommended)"',
    'IMGHELP.HLP tab1 control Button 1045 visible=1 143,191,270,16 "Ma&ximize search capabilities"',
    'IMGHELP.HLP tab1 control Button 1046 visible=1 143,214,270,16 "&Customize search capabilities"',
    'IMGHELP.HLP tab1 control Static 1056 visible=0 334,222,45,13 "1"',
    'IMGHELP.HLP tab1 control SysTabControl32 12320 visible=1 11,11,414,5 ""',
    'IMGHELP.HLP tab1 control msctls_updown32 1 visible=1 391,12,34,17 ""',
    'IMGHELP.HLP tab1 control Static 12326 visible=1 11,251,432,2 ""',
    'IMGHELP.HLP tab1 control Button 12323 visible=1 208,265,75,23 "< &Back"',
    'IMGHELP.HLP tab1 control Button 12324 visible=1 283,265,75,23 "&Next >"',
    'IMGHELP.HLP tab1 control Button 12325 visible=0 283,265,75,23 "Finish"',
    'IMGHELP.HLP tab1 control Button 2 visible=1 368,265,75,23 "Cancel"',
    'IMGHELP.HLP tab1 control Button 9 visible=0 454,265,75,23 "Help"',
    'IMGHELP.HLP tab1 control Static 12327 visible=0 0,57,435,2 ""',
    'wizard next 0',
    'wizard dialog "Find Setup Wizard" #32770',
    'wizard control #32770 0 visible=1 11,11,432,228 "Find Setup Wizard"',
    'wizard control Static 5008 visible=1 143,22,270,161 "Click Finish to start creating the word list. This process may take a while, but you only need to do it once.\n\nOnce the list has been created, you can click th"',
    'wizard control Static 1047 visible=1 11,11,120,228 ""',
    'wizard control Static 1056 visible=0 334,222,45,13 "7"',
    'wizard control #32770 0 visible=0 11,11,432,228 "Find Setup Wizard"',
    'wizard control Static 1047 visible=0 11,11,120,228 ""',
    'wizard control Static 5008 visible=0 143,22,270,143 "Find enables you to search for specific words and phrases in help topics, instead of searching for information by category.\n\nBefore you can use Find, Windows m"',
    'wizard control Button 1058 visible=0 143,169,270,16 "&Minimize database size (recommended)"',
    'wizard control Button 1045 visible=0 143,191,270,16 "Ma&ximize search capabilities"',
    'wizard control Button 1046 visible=0 143,214,270,16 "&Customize search capabilities"',
    'wizard control Static 1056 visible=0 334,222,45,13 "1"',
    'wizard control SysTabControl32 12320 visible=1 11,11,414,5 ""',
    'wizard control msctls_updown32 1 visible=1 391,12,34,17 ""',
    'wizard control Static 12326 visible=1 11,251,432,2 ""',
    'wizard control Button 12323 visible=1 208,265,75,23 "< &Back"',
    'wizard control Button 12324 visible=0 283,265,75,23 "&Next >"',
    'wizard control Button 12325 visible=1 283,265,75,23 "Finish"',
    'wizard control Button 2 visible=1 368,265,75,23 "Cancel"',
    'wizard control Button 9 visible=0 454,265,75,23 "Help"',
    'wizard control Static 12327 visible=0 0,57,435,2 ""',
    'wizard finish 0',
    'IMGHELP.HLP tab2 tab=1',
    'IMGHELP.HLP tab2 dialog "Help Topics: Imaging Help" #32770',
    'IMGHELP.HLP tab2 control FtsrchFind 0 visible=1 16,37,405,336 ""',
    'IMGHELP.HLP tab2 control Static 65535 visible=1 24,45,285,13 "1 &Type the word(s) you want to find"',
    'IMGHELP.HLP tab2 control ComboBox 6011 visible=1 24,61,293,21 ""',
    'IMGHELP.HLP tab2 control Edit 1001 visible=1 27,64,271,15 ""',
    'IMGHELP.HLP tab2 control Static 6139 visible=1 24,336,192,20 ""',
    'IMGHELP.HLP tab2 control Static 6140 visible=1 222,336,192,20 ""',
    'IMGHELP.HLP tab2 control Static 6008 visible=1 -12270,-13272,188,13 "24 Matching Words"',
    'IMGHELP.HLP tab2 control Static 6018 visible=1 226,339,185,13 "  All words, Begin, Auto, Pause"',
    'IMGHELP.HLP tab2 control Static 6009 visible=1 27,339,179,13 "2 Topics Found"',
    'IMGHELP.HLP tab2 control Static 6010 visible=1 21861,26659,188,13 "No Data: This static is used to automate testing"',
    'IMGHELP.HLP tab2 control Button 6012 visible=1 324,61,83,23 "Cl&ear"',
    'IMGHELP.HLP tab2 control Button 6013 visible=1 324,91,83,23 "&Options..."',
    'IMGHELP.HLP tab2 control Button 6014 visible=1 324,120,83,23 "Find Si&milar..."',
    'IMGHELP.HLP tab2 control Button 6015 visible=1 324,149,83,23 "&Find Now"',
    'IMGHELP.HLP tab2 control Button 6085 visible=1 324,178,83,23 "&Rebuild..."',
    'IMGHELP.HLP tab2 control Static 65535 visible=1 24,91,276,13 "2 &Select some matching words to narrow your search"',
    'IMGHELP.HLP tab2 control Static 6016 visible=0 24,107,293,96 ""',
    'IMGHELP.HLP tab2 control #32770 0 visible=1 24,107,293,95 "WordBase"',
    'IMGHELP.HLP tab2 control ScrollBar 6000 visible=1 299,109,16,91 ""',
    'IMGHELP.HLP tab2 control TextViewer 6001 visible=1 26,109,273,91 ""',
    'IMGHELP.HLP tab2 control Static 65535 visible=1 24,213,255,13 "3 &Click a topic, then click Display"',
    'IMGHELP.HLP tab2 control Static 6017 visible=0 24,229,390,98 ""',
    'IMGHELP.HLP tab2 control #32770 0 visible=1 24,229,390,95 "FileBase"',
    'IMGHELP.HLP tab2 control ScrollBar 6006 visible=1 396,231,16,91 ""',
    'IMGHELP.HLP tab2 control TextViewer 6007 visible=1 26,231,370,91 ""',
    'IMGHELP.HLP tab2 control Button 1 visible=1 194,389,75,23 "&Display"',
    'IMGHELP.HLP tab2 control Button 1031 visible=1 275,389,75,23 "&Print..."',
    'IMGHELP.HLP tab2 control Button 2 visible=1 356,389,75,23 "Cancel"',
    'IMGHELP.HLP tab2 control SysTabControl32 910 visible=1 6,7,425,376 ""',
    'IMGHELP.HLP files fts=1 gid=1',
]


def records(lines):
    """The fixture's lines; the text of a control may span lines."""
    out = []
    for line in lines:
        if re.match(r'(IMGHELP|WINDOWS|MPLAYER2)\.HLP |wizard |done|MEASURE_DONE', line) or not out:
            out.append(line)
        else:
            out[-1] += '\n' + line
    return out


def main():
    lines, out = fixture_lines.run('help-find', 'help_find_fixture.c', 'HLPFIND.EXE', 'C:\\HLPFIND\\OUT.TXT',
                                   deadline=600, no_build='--no-build' in sys.argv)
    have = records(lines)
    checks = {}
    imghelp = [r for r in have if r.startswith('IMGHELP')]
    for want in IMGHELP98:
        label = want.split('\n')[0]
        checks[label + ('' if want in have else ' (Neo98: missing)')] = want in have
    wizard = [r for r in have if r.startswith('wizard ') and not r.startswith('wizard open=')]
    checks['IMGHELP: the Find page after the wizard'] = any('tab2 control FtsrchFind' in r for r in imghelp)
    mplayer = [r for r in have if r.startswith('MPLAYER2')]
    checks['MPLAYER2: no box of an illegal operation'] = not any('"Winhlp32"' in r for r in mplayer)
    checks['MPLAYER2: the Find page shows its matching words'] = \
        any(re.search(r'tab2 control Static 6008 .* "\d+ Matching Words"', r) for r in mplayer)
    checks['MPLAYER2: the word list is written (MPLAYER2.FTS)'] = 'MPLAYER2.HLP files fts=1 gid=1' in mplayer
    checks['the wizard was taken through twice'] = sum(r.startswith('wizard finish') for r in wizard) == 2
    return fixture_lines.report('help find host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
