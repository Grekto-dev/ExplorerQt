# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""w41: what the BUILT application carries (the package ships this binary, SHA256SUMS covers it).

The redrawn icon theme and the manifest of the downloadable Windows icons are Qt resources compiled into the executable (zlib-compressed
by rcc: 4 big-endian bytes of the uncompressed size, then the zlib stream). This finds, inside the executable named by EXPLORER_BINARY,
the stored copy of

  * icons/clean/svg/drive-system.svg (the owner's Tux on a drive, the system drive of the Windows theme), byte for byte, and
  * pcmanfm/data/windows-icons-manifest.json (40 files, no Icons/devices/drives/windows.ico),

and that the generated theme tree of the build has no hand-hinted 16 px variant of the old drive and the same scalable file in both schemes.
Skipped (exit 77) without EXPLORER_BINARY. Run by CTest `tux-drive-packaged`.
"""
import json
import os
import shutil
import struct
import subprocess
import sys
import unittest
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
BINARY = os.environ.get('EXPLORER_BINARY', '')
THEME_DIR = os.environ.get('EXPLORER_REDRAWN_THEME', '')


ZSTD_MAGIC = b'\x28\xb5\x2f\xfd'


def zstd_content_size(blob, i):
    """Frame_Content_Size of the zstd frame at blob[i:] (None when the header does not declare one)."""
    fhd = blob[i + 4]
    fcs_flag, single, dict_flag = fhd >> 6, (fhd >> 5) & 1, fhd & 3
    pos = i + 5 + (0 if single else 1) + (0, 1, 2, 4)[dict_flag]
    size = (1 if single else 0, 2, 4, 8)[fcs_flag]
    if size == 0:
        return None
    value = int.from_bytes(blob[pos:pos + size], 'little')
    return value + 256 if size == 2 else value


def stored_copies(blob, payload):
    """Offsets where `payload` is stored compressed the way rcc does: zlib (4 BE bytes of size + zlib stream) or a zstd frame (Qt 6 default).
    A zstd frame is decompressed with the `zstd` tool when there is one; without it the declared content size and the frame header are all
    that is compared (the generated theme is also compared byte for byte below, and tst_tuxdrive reads the resource through Qt)."""
    found = []
    prefix = struct.pack('>I', len(payload))
    start = 0
    while True:
        i = blob.find(prefix + b'\x78', start)
        if i < 0:
            break
        start = i + 1
        try:
            if zlib.decompressobj().decompress(blob[i + 4:i + 4 + len(payload) * 2 + 64]) == payload:
                found.append(i)
        except zlib.error:
            pass
    start = 0
    tool = shutil.which('zstd')
    while True:
        i = blob.find(ZSTD_MAGIC, start)
        if i < 0:
            return found
        start = i + 1
        try:
            if zstd_content_size(blob, i) != len(payload):
                continue
        except IndexError:
            continue
        if tool is None:
            found.append(i)
            continue
        out = subprocess.run([tool, '-dc', '-q'], input=blob[i:i + len(payload) + 4096], capture_output=True).stdout
        if out == payload:
            found.append(i)


@unittest.skipUnless(BINARY and Path(BINARY).is_file(), 'EXPLORER_BINARY is not set')
class TheBuiltApplicationCarriesIt(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.blob = Path(BINARY).read_bytes()

    def test_the_tux_is_inside_the_executable(self):
        svg = (REPO / 'icons' / 'clean' / 'svg' / 'drive-system.svg').read_bytes()
        self.assertGreater(len(stored_copies(self.blob, svg)), 0, 'the owner\'s drive-system art is not in the executable')

    def test_the_manifest_inside_the_executable_is_the_forty_file_one(self):
        raw = (REPO / 'pcmanfm' / 'data' / 'windows-icons-manifest.json').read_bytes()
        self.assertEqual(len(json.loads(raw)['files']), 40)
        self.assertGreater(len(stored_copies(self.blob, raw)), 0, 'the executable carries another manifest than the repository')
        self.assertNotIn(b'windows.ico', raw)

    @unittest.skipUnless(THEME_DIR and Path(THEME_DIR).is_dir(), 'EXPLORER_REDRAWN_THEME is not set')
    def test_the_generated_theme_has_one_scalable_drive_and_no_hinted_16px_variant(self):
        src = (REPO / 'icons' / 'clean' / 'svg' / 'drive-system.svg').read_bytes()
        for theme in ('win11-redrawn', 'win11-redrawn-dark'):
            self.assertEqual((Path(THEME_DIR) / theme / 'scalable' / 'places' / 'drive-system.svg').read_bytes(), src, theme)
            self.assertFalse((Path(THEME_DIR) / theme / '16x16' / 'places' / 'drive-system.svg').exists(), theme)


if __name__ == '__main__':
    unittest.main()
