#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check Chinese setup metadata and the native CP936 path with local media."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import win98_c
import win98_folder

ROOT = Path(__file__).resolve().parents[1]


class ChineseNames(unittest.TestCase):
    def test_alias_and_registry(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / ".neo98-cp936").touch()
            name = "Windows 资源管理器.lnk"
            link = root / name
            link.touch()
            win98_folder.write_sidecar(root, [(32, (0, 0, 0), "WINDOW~1.LNK", name.encode("gbk").decode("latin1"))])
            self.assertEqual(win98_c.path("WINDOW~1.LNK", root), link)
            self.assertEqual(win98_c.path(name, root), link)
            record = win98_folder.journal_record(4, "Run", "输入法", encoding=win98_c.ansi_encoding(root))
            self.assertTrue(record.endswith("输入法".encode("gbk")))
            self.assertEqual(len(list(win98_folder.journal_walk(record))), 1)

    def test_installed_tables(self):
        folder = win98_c.pristine_folder()
        if win98_c.ansi_encoding(folder) != "gbk":
            self.skipTest("Requires the Chinese Win98 SE setup snapshot")
        self.assertTrue(win98_c.path("WINDOWS/Start Menu/Programs/附件/记事本.lnk", folder).is_file())
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "cp936"
            subprocess.run(["clang++", "-std=c++17", "-O1", "-g", "-fsanitize=address,undefined",
                            "tools/test_cp936.cpp", "src/win98_nls.cpp", "src/text_edit.cpp",
                            *(["-framework", "CoreText", "-framework", "CoreGraphics", "-framework", "CoreFoundation"]
                              if sys.platform == "darwin" else []), "-o", str(binary)], cwd=ROOT, check=True)
            subprocess.run([str(binary), str(folder)], check=True)


if __name__ == "__main__":
    unittest.main()
