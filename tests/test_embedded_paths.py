#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""w20 P0: the private libfm-qt6.so must not carry an absolute path that points outside its package (a worktree that may be removed)."""
import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('check_private_libfm_runtime', ROOT / 'scripts/fidelity/check-private-libfm-runtime.py')
checker = importlib.util.module_from_spec(spec)
spec.loader.exec_module(checker)


def build_so(directory, text):
    src = Path(directory) / 'f.c'
    src.write_text('const char *p = "%s";\n' % text)
    out = Path(directory) / 'libfake.so'
    subprocess.run(['cc', '-shared', '-fPIC', str(src), '-o', str(out)], check=True, capture_output=True)
    return out


class EmbeddedPaths(unittest.TestCase):
    def test_data_path_inside_an_old_worktree_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = Path(tmp) / 'pkg'
            package.mkdir()
            so = build_so(tmp, '/home/someone/win11-explorer-qt/.state/worktrees/old-wt/.state/libfm-overlay-prefix/share/libfm-qt6/terminals.list')
            found = checker.embedded_foreign_paths(so, package)
            self.assertEqual(len(found), 1, found)
            self.assertIn('old-wt', found[0])

    def test_package_and_system_paths_are_accepted(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = Path(tmp) / 'pkg'
            package.mkdir()
            for text in (f'{package}/share/libfm-qt6/terminals.list', '/usr/share/libfm-qt6', '/etc/xdg/menus/%s', '/proc/self/mountinfo'):
                self.assertEqual(checker.embedded_foreign_paths(build_so(tmp, text), package), [], text)

    def test_validate_refuses_the_foreign_data_path(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = Path(tmp) / 'pkg'
            (package / 'lib').mkdir(parents=True)
            so = build_so(tmp, '/home/someone/old-wt/.state/libfm-overlay-prefix/share/libfm-qt6')
            artifact = package / 'lib/libfm-qt6.so.17.0.0'
            so.rename(artifact)
            manifest = Path(tmp) / 'manifest.txt'
            manifest.write_text(str(artifact) + '\n')
            with self.assertRaisesRegex(ValueError, 'embeds paths outside the package'):
                checker.validate(package, '/bin/true', manifest)

    def test_the_real_overlay_library_is_self_contained(self):
        overlay = Path(os.environ.get('L4_TEST_PREFIX', ROOT / '.state/libfm-overlay-prefix'))
        libs = sorted(overlay.glob('lib/libfm-qt6.so.*.*.*'))
        self.assertTrue(libs, f'no libfm-qt6 in {overlay}')
        self.assertEqual(checker.embedded_foreign_paths(libs[0], overlay), [])


if __name__ == '__main__':
    unittest.main()
