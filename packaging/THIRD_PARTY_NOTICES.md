# Third-party components redistributed with ExplorerQt

This prefix / `.deb` is a binary distribution. Besides the application itself it carries the
components below. The exact list for a given build is in `share/explorerqt/BUNDLED.txt`.

| Component | Version | License | Where |
|---|---|---|---|
| ExplorerQt (fork of PCManFM-Qt) | 0.2.5, based on PCManFM-Qt 2.4.1 | GPL-2.0-or-later (`LICENSE`) | `libexec/explorerqt`; the application catalogues `share/explorerqt/translations/pcmanfm-qt_*.qm` |
| libfm-qt (patched, private overlay) | 2.4.0 + project patches | LGPL-2.1-or-later (`LICENSE.libfm-qt.LGPL-2.1`) | `lib/libfm-qt6.so.17`; its translation catalogues `share/explorerqt/translations/libfm-qt_*.qm` (compiled from the libfm-qt translations, same project and license) |
| Qt 6.8.3: Core, DBus, Gui, Network, Svg, Widgets, XcbQpa + platform/imageformat/iconengine/theme plugins | 6.8.3 (official Qt binaries; only their RPATH is rewritten, see below) | LGPL-3.0-only (`LICENSE.Qt-LGPL-3.0`); also available under GPL-3.0 (`LICENSE.Qt-GPL-3.0`) | `lib/libQt6*.so.6`, `plugins/` |
| ICU (libicuuc, libicui18n, libicudata) | 73.2 (as shipped inside the Qt binaries) | Unicode/ICU license (MIT style) with the BSD notices for the Lao/Burmese dictionaries and Google double-conversion; the complete upstream `icu4c/LICENSE` of release-73-2 is `LICENSE.ICU` | `lib/libicu*.so.73` |
| Fluent UI System Icons (subset of 66 SVGs, recoloured; the light folder is composed from the filled and regular glyphs) | 1.1.346 (`microsoft/fluentui-system-icons` @ `67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44`) | MIT, Copyright (c) 2020 Microsoft Corporation (`LICENSE.Fluent-MIT`) | embedded in `libexec/explorerqt` (Qt resource); sources in `icons/fluent/` |
| Selawik (Regular, Bold, Semibold TTF, as released) | 1.01 (`microsoft/Selawik` tag 1.01 @ `b65ff9ce7c4673e75ec5c622924a6b6f61f2f876`) | SIL Open Font License 1.1, Copyright 2015 Microsoft Corporation, Reserved Font Name "Selawik" (`LICENSE.Selawik-OFL`) | embedded in `libexec/explorerqt` (Qt resource); sources in `fonts/selawik/` (sha256 in `manifest.json`, fetched by `scripts/fetch_selawik.py`) |
| Qt 6.8.3 translations (qttranslations: the `qtbase_*.qm` catalogues of the standard buttons and the file dialog) | 6.8.3 (official Qt binaries) | "Commercial OR BSD-3-Clause" (`LicenseRef-Qt-Commercial OR BSD-3-Clause` in the qttranslations SBOM of the Qt SDK); this distribution uses the **BSD-3-Clause** option, Copyright (C) The Qt Company Ltd. and other contributors, whose notice and conditions are reproduced in `LICENSE.Qt-translations-BSD-3-Clause` | `share/explorerqt/translations/qtbase_*.qm` |
| libmenu-cache | 1.1.0 | GPL-2.0-or-later / LGPL-2.1-or-later (see `copyright.libmenu-cache3`) | `lib/libmenu-cache.so.3` in the user prefix only; the `.deb` depends on the system `libmenu-cache3` instead |

Everything else (glibc, libstdc++, GLib, X11/xcb, GL, fontconfig, freetype, GTK3 ...) comes from the
host distribution and is not redistributed.

## License combination

The application is GPL-2.0-or-later. Qt is LGPL-3.0-only (or GPL-3.0); the combination is distributed
under the "or later" option, i.e. GPL-3.0 for the combined binary. libfm-qt is LGPL-2.1-or-later.

## Source code (LGPL/GPL offer)

* Qt 6.8.3 corresponding source: https://download.qt.io/archive/qt/6.8/6.8.3/single/qt-everywhere-src-6.8.3.tar.xz
  (also https://code.qt.io/cgit/qt/qtbase.git, tag `v6.8.3`). The shipped libraries are the official binaries; the only binary change is the dynamic-section
  RPATH (`$ORIGIN`-relative), rewritten with `patchelf` so that they load from the private prefix. Qt itself bundles
  third-party code (e.g. PCRE2, double-conversion, md4c) under its own licenses; see the Qt source above.
* Qt translations (qtbase_*.qm): source of the `qttranslations` module in the same Qt 6.8.3 archive above.
* ICU 73.2 source: https://github.com/unicode-org/icu/releases/tag/release-73-2
* Fluent UI System Icons source: https://github.com/microsoft/fluentui-system-icons (commit above); the file list and sha256 of each glyph are in `icons/fluent/manifest.json` of the application source. Segoe Fluent Icons / Segoe UI Variable are not used.
* libmenu-cache 1.1.0 source: https://github.com/lxde/menu-cache (Ubuntu source package `menu-cache`).
* libfm-qt 2.4.0 upstream: https://github.com/lxqt/libfm-qt; the project patches that change it live in this
  repository under `patches/libfm-qt/`.
* Application source: https://github.com/Grekto-dev/ExplorerQt (written offer: the same source is
  available on request from the distributor of this binary for three years after the distribution).

## Replacing / relinking the LGPL libraries

All LGPL libraries are ordinary shared objects (`lib/*.so*`, `plugins/**/*.so`) found through a relative
DT_RPATH (`$ORIGIN`) and `qt.conf`. To use your own build of Qt, ICU or libfm-qt, replace the file with the
same SONAME in `lib/` (ABI-compatible build required) and start the program normally: no relinking of the
application is necessary because it links to them dynamically. `libexec/explorerqt` can be re-linked
from the source above against another libfm-qt/Qt.

## Windows icons (optional theme): NOT included, NOT redistributed

The icons of Windows are the property of Microsoft. They are **not part of this software, not in its source repository and not in any package
(`.deb`, portable prefix)**. Only if the user selects the "Windows" icon theme and accepts the disclaimer, the application downloads, onto the
user's own computer (`~/.local/share/explorerqt/icons-windows`), a small subset (about 40 `.ico` files) from the third-party repository
https://github.com/HaydenReeve/WindowsIcons at the pinned commit `9442e3ef014520d4337409a24be10b970a36d66b` (HTTPS only, host
`raw.githubusercontent.com`, sha256 of every file pinned in `pcmanfm/data/windows-icons-manifest.json`). That repository declares no license and
is not affiliated with this project or with Microsoft; its use is the user's own choice and responsibility. The user can delete the downloaded
files at any time ("Remove downloaded icons").

## Redrawn icons (own work, layer 2 of the Windows theme)

`icons/clean/` holds the project's **own** hand-drawn SVG icons (clean room: drawn by hand from screen captures only, no automatic tracing, no
file or glyph copied from Windows or from the Fluent icons; provenance in `icons/clean/provenance.json`, rules in
`docs/fidelity/icon-cleanroom-process.md`, checked by `tools/icons/cleanroom_check.py`). They are the project's own work under the project's licence
(GPL-2.0-or-later) and are compiled into the executable (Qt resource `redrawn_icons`); the application draws them **only** while the user has selected
the optional "Windows" icon theme (order per role: downloaded Windows icon, then these, then Fluent). The Fluent theme never uses them. The legal
risk that a drawing very close to Microsoft's art is considered derivative is documented in `docs/fidelity/icons-clean.md` and was accepted by the project owner.

The system drive of that theme (`icons/clean/svg/drive-system.svg`, shown as the drive of the system in "This PC") is a drawing **supplied by the project
owner**: Tux sitting on a grey drive with a green LED (`icons/clean/source/tux-drive-owner.svg`, kept byte for byte, sha256
`ead53fb5d9cb622989470cb7c9fb4c10c07805b8d2d7bef2aaf367efe3994711`; the shipped copy only replaces its two blur filters by plain shapes, see
`icons/clean/source/README.md`). The owner states that he made this drawing; it enters the repository under the project's licence (GPL-2.0-or-later). The
Tux mascot was created by Larry Ewing (credit as a courtesy). It replaces the downloaded icon whose picture is the Windows logo: that file is no longer
in the manifest and the application deletes a copy that an older version left in the user's cache.

The **icon of the application** itself (`packaging/icons/explorerqt.svg`: a yellow folder whose blue handle, with two eyes and a beak, forms a
penguin's face; the launcher, menu entry, taskbar, window icon, the About page and the title of the file dialog) was **supplied by the project owner**,
as `explorer_tux_novo.svg`, and is shipped **byte for byte** (sha256 `4c281222b4f32cbb91c22a91a5dd81da4749007f67ed194937e04efeb4be4424`). The file
carries C2PA content credentials in its `<metadata>` block (a manifest signed by "Anthropic Claude Content Signing"): they record that the file was
produced with Claude, by Anthropic, at the owner's request. They are kept as supplied and they still verify, because nothing was added to the file (the data
hash of the manifest covers every byte except the manifest itself). A comment in the drawing says its eyes and beak follow the Tux SVG; the
Tux mascot was created by Larry Ewing (credit as a courtesy; no legal opinion is given here). QtSvg does not draw clip paths, so the program
compiles in `packaging/icons/qt/explorerqt.svg`, the same file with the clip of the blue handle flattened into plain shapes by
`tools/icons/derive_app_icon_qt.py` (same picture: librsvg draws both files alike). Both enter the repository under the project's licence
(GPL-2.0-or-later). The earlier icons were a folder with a Tux-style penguin (0.2.1 to 0.2.5, also supplied by the owner) and a folder with a
blue arrow (0.2.0, the project's own artwork).

## Trademarks and independence

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft Corporation. "Windows", "Explorer", "Segoe"
and "Fluent" are trademarks or names of Microsoft Corporation, used only to say which appearance the program imitates. The project's own
origin (fork of PCManFM-Qt 2.4.1 of the LXQt project, with the measured share of original code) is documented in `docs/ORIGIN.md`.
