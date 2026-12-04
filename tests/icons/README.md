# Icon tests (Fluent UI System Icons, MIT)

The app's icons are a subset of the **Fluent UI System Icons** (`microsoft/fluentui-system-icons`, MIT,
© 2020 Microsoft Corporation, tag 1.1.346, commit `67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44`), pinned in
`icons/fluent/manifest.json` (sha256 of each SVG and of `LICENSE`). The colors (`icons/fluent/palette.json`) are our own,
inspired by the Fluent tokens; the light folder is composed by `scripts/build_fluent_theme.py`. No file from
Windows (Segoe, `imageres.dll`, shell icons) is part of the repository; the Windows captures serve only as measurements.
Full attribution: `icons/fluent/NOTICE`, `packaging/THIRD_PARTY_NOTICES.md`, `docs/fidelity/icons.md`.

## What each test covers

| Test | Coverage |
| --- | --- |
| `test_fluent_icons.py` (Python, CTest `fluent-icons-contract`) | mapping, manifest/sha256, license (literal hash), palette and contrast ≥ 3:1 on every surface, folder composition, generated and deterministic theme, `fetch_fluent_icons.py` (path traversal, size, redirects), a scan of the whole repository against false claims of originality or of the absence of third-party resources, `debian-copyright` |
| `tst_explorericons.cpp` (CTest `explorer-icons`) | embedded theme, aliases, every name in light/dark, rendered contrast at 48 and 16 px on the real surfaces, Disabled = Normal at 0.36 (gap ratio ±10 %) and legible in light, mode × size (16/20/24/32) × scheme, `scaledPixmap` (DPR once) |
| `tst_fluentapp.cpp` (CTest `fluent-app`) | real `Application::init()` + `parseCommandLineArgs()` with an empty/`hicolor` system theme: the theme remains `win11-fluent`; PreferencesDialog does not switch/save a theme; `MainWindow` listing a folder with the pixels of the Fluent folder |

`FLUENT_APP_LIST_DIR=<folder> FLUENT_APP_SHOT_DIR=<output>` makes `tst_fluentapp` save captures of the real window in
light/dark (evidence, not a gate). `EXPLORER_ICONS_CONTACT_SHEET=<png>` saves a contact sheet.

## "Windows" theme (optional, downloaded)

The clean theme was removed; the app has Fluent (default) and Windows (downloaded after a warning, `docs/fidelity/icon-themes.md`). Tests with **synthetic icons** and a local HTTP server (`tests/common/fake_server.h`, `synthetic_windows_set.h`; they need `-DEXPLORER_TEST_HOOKS=ON`): `tst_windowsicons.cpp` (CTest `windows-icons`: manifest, cache, downloader, security, theme), `tst_windowstheme.cpp` (CTest `windows-theme`: popup, flow, live, pages, key, start) and `test_windows_icons.py` (CTest `windows-icons-contract`: no tracked Windows icon, manifest policy, Fluent MIT attribution, the "não incluídos" (not included) note). Dialog buttons without icons: `tst_fluentapp.cpp` (`dialogButtonBoxesOfTheAppHaveNoIcons`; `FLUENT_APP_PLATFORMTHEME=gnome` under xcb reproduces the platform theme that turns the icons on).

## Reproducible run

At the worktree root, with the read-only SDK and a private build:

```sh
source /home/pedro/win11-explorer-qt/.deps/env.sh
cmake -S tests/icons -B .state/icons-build -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA_BIN"
cmake --build .state/icons-build --parallel 2
cmake --build .state/icons-build --target test --parallel 2
python3 scripts/fetch_fluent_icons.py --check      # offline: checks the SVGs and LICENSE against the manifest
```

`tst_fluentapp` needs `pcmanfm-core`: use `./scripts/build.sh Debug` and the main build's CTest, with
`QT_QPA_PLATFORM=offscreen`, temporary HOME/XDG and `dbus-run-session` (never export HOME/XDG in the shell).

## Limits

No pixel-for-pixel parity with Explorer is claimed: only the yellow of the folder body was measured
(`light-20261114T193431Z/crops/A03.png`); the other colors are our own. The 3:1 contrast is a project rule, not a Windows one.
