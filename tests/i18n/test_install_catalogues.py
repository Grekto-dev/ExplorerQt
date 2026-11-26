# SPDX-License-Identifier: GPL-2.0-or-later
"""`cmake --install` puts the libfm-qt and qtbase catalogues (one per language the app has) next to the app's own, in
<prefix>/share/win11-explorer-qt/translations, where Application::translationDirs() finds them in a relocated prefix.
Usage: test_install_catalogues.py CMAKE BUILD_DIR LIBFM_QM_DIR QT_QM_DIR TS_DIR"""
import os
import subprocess
import sys
import tempfile
import unittest

CMAKE, BUILD, LIBFM_QM, QT_QM, TS_DIR = sys.argv[1:6]
del sys.argv[1:6]


class InstallCatalogues(unittest.TestCase):
    def test_install_carries_the_library_catalogues(self):
        cmake = CMAKE
        with tempfile.TemporaryDirectory(prefix="w8i-install-") as prefix:
            subprocess.run([cmake, "--install", BUILD, "--prefix", prefix], check=True, stdout=subprocess.DEVNULL)
            share = os.path.join(prefix, "share", "win11-explorer-qt", "translations")
            have = set(os.listdir(share))
            langs = sorted(f[len("pcmanfm-qt_"):-len(".ts")] for f in os.listdir(TS_DIR) if f.startswith("pcmanfm-qt_") and f.endswith(".ts"))
            self.assertIn("pt_BR", langs)
            for lang in ("pt_BR", "pt", "de", "en", "en_GB"):
                self.assertIn("pcmanfm-qt_%s.qm" % lang, have)
            for lang in ("pt_BR", "pt", "de"):
                self.assertIn("libfm-qt_%s.qm" % lang, have)
            for lang in ("pt_BR", "de"):
                self.assertIn("qtbase_%s.qm" % lang, have)
            # every catalogue that exists for a language the app has is installed, identical to the one it came from
            for base, src in (("libfm-qt", LIBFM_QM), ("qtbase", QT_QM)):
                for lang in langs:
                    source = os.path.join(src, "%s_%s.qm" % (base, lang))
                    if os.path.exists(source):
                        installed = os.path.join(share, "%s_%s.qm" % (base, lang))
                        self.assertTrue(os.path.exists(installed), installed)
                        with open(source, "rb") as a, open(installed, "rb") as b:
                            self.assertEqual(a.read(), b.read(), installed)
            # only the three catalogue families, nothing else
            self.assertEqual({f.split("_")[0] for f in have}, {"pcmanfm-qt", "libfm-qt", "qtbase"})


if __name__ == "__main__":
    unittest.main()
