# SPDX-License-Identifier: GPL-2.0-or-later
"""O instalador C++ (Opções de Pasta) e scripts/folder11-install-personal.py devem ter os MESMOS pins."""
import importlib.util
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CPP = ROOT / "pcmanfm" / "explorerfolder11_install.cpp"
HEADER = ROOT / "pcmanfm" / "explorerfolder11_install.h"
SCRIPT = ROOT / "scripts" / "folder11-install-personal.py"


def script_module():
    spec = importlib.util.spec_from_file_location("f11script", SCRIPT)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class PinsMatch(unittest.TestCase):
    def test_pins_are_identical(self):
        src = CPP.read_text(encoding="utf-8")
        table = re.search(r"constexpr PinRow kPins\[\] = \{(.*?)\n\};", src, re.S).group(1)
        cpp = re.findall(r'\{"([^"]+)",\s*"([^"]+)",\s*"([0-9a-f]{64})"\}', table)
        mod = script_module()
        self.assertEqual(len(cpp), 4)
        self.assertEqual(cpp, [tuple(row) for row in mod.FILES])

    def test_commit_base_and_limit_are_identical(self):
        mod = script_module()
        header = HEADER.read_text(encoding="utf-8")
        src = CPP.read_text(encoding="utf-8")
        commit = re.search(r'kCommit = "([0-9a-f]{40})"', header).group(1)
        self.assertEqual(commit, mod.COMMIT)
        self.assertIn("raw.githubusercontent.com", src)
        self.assertEqual(mod.RAW, f"https://raw.githubusercontent.com/icon11-community/Folder11/{commit}/")
        self.assertIn('kRawPrefix = "/icon11-community/Folder11/"', src)
        self.assertIn("qint64 maxBytes = 128 * 1024;", header)
        self.assertEqual(mod.MAX_BYTES, 128 * 1024)

    def test_script_has_no_other_download_source(self):
        text = SCRIPT.read_text(encoding="utf-8")
        self.assertEqual(set(re.findall(r"https?://[^\s\"')]+", text)) - {"http://127.0.0.1:", "http://127.0.0.1:<porta>/"},
                         {"https://raw.githubusercontent.com/icon11-community/Folder11/"})


if __name__ == "__main__":
    unittest.main()
