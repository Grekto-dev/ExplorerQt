# Icons — Fluent UI System Icons (phase 5) and the history of the static reconstruction

## Current state (phase 5): third-party MIT Fluent icons + our own colors inspired by the Fluent tokens

The user decided to use the **Fluent UI System Icons** from the open source repository
[`microsoft/fluentui-system-icons`](https://github.com/microsoft/fluentui-system-icons)
(MIT license, © 2020 Microsoft Corporation; tag `1.1.346`, commit
`67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44`). This **replaces** the hand-drawn vector art described further
below (kept as history; only `window-close` and `window-close-dark` of the legacy theme
`icons/explorer/` are still in use; the legacy cloud `onedrive.svg` was **removed** because it imitated the OneDrive brand — the name
`onedrive`/`cloud` is now the generic Fluent glyph `Cloud`). **Forbidden** and not used: the Segoe Fluent
Icons / Segoe UI Variable font, icons from `imageres.dll`/the Windows shell, or any file extracted from Windows.

| Part | Origin / license | Where |
|---|---|---|
| 66 SVG glyphs (24 px; 16/20/28 px only when Fluent has no 24) | Fluent UI System Icons, MIT, unmodified | `icons/fluent/svg/` |
| MIT license text (Microsoft copyright) | copy of the `LICENSE` of the commit | `icons/fluent/LICENSE`, installed as `LICENSE.Fluent-MIT` |
| Notice, commit, file list | ours | `icons/fluent/NOTICE`, `packaging/THIRD_PARTY_NOTICES.md`, `packaging/debian-copyright`, README |
| sha256 + origin (`fluentui-system-icons@<sha>`) of each file | ours | `icons/fluent/manifest.json` |
| Mapping of usage name/freedesktop alias → glyph (`approximate`/`reason`) | ours (GPL-2.0-or-later) | `icons/fluent/mapping.json` |
| Colors per category, light and dark | ours (initial values) | `icons/fluent/palette.json` |

Flow: `scripts/fetch_fluent_icons.py` (fixed URL and SHA; verifies each SVG against the manifest; `--check` is offline and
read-only; does not write outside the project) → `scripts/build_fluent_theme.py` (deterministic: replaces the
`#212121` fill with the palette color and generates `win11-fluent` and `win11-fluent-dark`, with a valid `index.theme` and
directories `scalable/{actions,places,mimetypes}`, plus `names.json`) → CMake embeds into the qrc `fluent_icons`
(`:/icons/win11-fluent[-dark]/...`). `Application::init()` calls `ExplorerIcons::installTheme()` before creating the
views: it sets the theme **and** the fallback only in this process (nothing is written to the user's Linux/Qt configuration) and
switches between light/dark when the scheme changes. Covered freedesktop names include `inode-directory` **and** `folder`
(same art), `folder-open`, `text-x-generic`, `application-pdf`, `image-x-generic`, `audio-x-generic`,
`video-x-generic`, `application-zip`, `user-home`, `user-desktop`, `user-trash`, `drive-harddisk`, `computer`,
`folder-documents`, spreadsheets, presentations, code, executables, CSV, fonts, databases, disk images
and `unknown`.

Approximate glyphs (Fluent does not have the exact drawing; marked `approximate:true` with a reason in the mapping):
`view` (Apps List), `properties` (Info), `panel-preview` (Panel Right Default 28 px), `see-more` (Chevron Double Down
20 px), `shared-folder` (Folder People), `folder-empty` (folder outline), `document-word` (Document Text),
`presentation` (Slide Text), `archive` (Folder Zip), `executable` (App Generic) and `shortcut` (Link). Some glyphs only
exist at 16/20/28 px in Fluent (CD, Document Code, the two above); they are vector and scale, but the stroke was
designed for that size.

States and HiDPI: `ThemedSvgEngine` picks the SVG of the effective scheme; the **Disabled state is the Normal glyph with
opacity 0.36** (icons without a Disabled file no longer look the same as Normal in dark); `scaledPixmap()` applies
the devicePixelRatio only once (before, it was applied twice on HiDPI).

Colors: Fluent is monochrome; the palette in `palette.json` is **inspired by the Fluent tokens** (our values, not
extracted from Windows). The minimum contrast 3:1 (a project rule, not a Windows one) is enforced by a test on the
real surfaces, not only the page background: light `#FFFFFF/#F9F9F9/#F3F3F3/#E6E6E6` (page, bar, hover/selection),
dark `#202020/#272727/#2B2B2B/#323232`, at 48 px and also at 16 px.

Folder (the biggest visual divergence of the old theme): Fluent 1.1.346 has no colored folder, so in the light scheme
`build_fluent_theme.py` composes (an MIT derivative, deterministic) the **filled** `Folder` glyph in vivid yellow `#FFD561`
— the median of the folder body pixels in `light-20261114T193431Z/crops/A03.png`, measured with PIL and checked by a
test when the capture exists — underneath the **regular** `Folder` glyph in dark amber outline `#8A5A00`
(`outline_file` in `mapping.json`, also pinned by sha256). The 3:1 comes from the outline (5.9:1 on white, ≥ 4.7:1 on
`#E6E6E6`), the body keeps the yellow of Explorer. In dark the folder is just the filled glyph `#FFD561`.

Tests: `tests/icons/test_fluent_icons.py` (mapping, manifest, sha256, license, palette/contrast, generated theme,
determinism, no file outside the manifest), `tests/icons/tst_explorericons.cpp` (embedded theme,
`inode-directory`/`folder`, all names in light and dark with contrast, Disabled 0.36, `scaledPixmap`) and
`tests/icons/tst_fluentapp.cpp` (real Application + MainWindow listing a folder: pixels of the Fluent folder color).
The old tests of measured colors of the hand-drawn art (`observedToolbarStatesRenderExplicitColors`) were
replaced by a data-driven test (`cut/copy/rename/delete/paste` × 16/20/24/32 × Normal/Disabled × light/dark).
Disabled is verified by **ratio**: `gap(Disabled) ≈ 0.36·gap(Normal) ±10 %` (gap = the pixel's distance from the background) and
also legible in the light theme; the fixed floor of 40 was removed.

Icon theme in the app: `Application::init()` installs `win11-fluent*` and `parseCommandLineArgs()` no longer
replaces it with the `FallbackIconThemeName` (legacy default `explorerqt`); the icons combo in Preferences lists only the
embedded theme and is disabled, and OK does not write any theme. Tested through the real path in `tst_fluentapp`.

# History: phase 3 static reconstruction (hand-drawn art, superseded)


## Evidence and measured crops

Old reference checked: `.state/reference/explorer-window.png`, 1104×642 px; the general measurements and the surface colors come from `.state/reference/measurements.json` (build 26300.9711, Display Version 26H2). There was no phase 2 `STATIC_READY.json` at the start of the run, therefore no new evidence was used. The capture is a static state; there are no hover/pressed/disabled/selection frames.

Coordinates below are PNG pixels (origin at the top-left corner), approximated by visual cropping; boxes include antialiasing and are not subpixel precision. Colors are visual descriptions, not instrumented RGB samples. Pre-existing layout measurements: file list/top y=135; row icons about 16×16. The capture does not allow identifying the original asset or measuring the underlying vectors.

| Region / effectively visible item | Approximate box (x,y,w,h) px | Visual observation used |
|---|---:|---|
| Commands: New (+) | (17,103,17,18) | darker circle/plus; label Novo |
| Cut | (119,103,18,19) | light-blue scissors |
| Copy | (168,103,17,18) | overlapping light-blue sheets |
| Paste | (216,103,18,19) | light-blue clipboard |
| Rename | (264,103,18,19) | light-blue letters/box |
| Share | (312,103,18,19) | light-blue outgoing arrow |
| Delete | (359,103,18,19) | gray trash can |
| Sort | (410,103,21,19) | blue/gray arrows; separate from the text |
| View | (536,103,21,19) | gray lines |
| More | (650,103,19,19) | three dark dots |
| OneDrive (cloud) | (33,143,36,24) | blue cloud, appears larger than folder icons |
| Desktop | (33,208,19,17) | cyan monitor with a base; truncated name |
| Downloads | (34,239,16,18) | green down arrow/line |
| Documents | (34,272,17,18) | blue-gray sheet, light lines |
| Pictures | (33,305,18,17) | blue frame with a light mountain |
| Music | (33,337,18,18) | pink/salmon round disc, white note |
| Videos | (33,370,18,17) | purple strip, perforations and play |
| Folders Capturas de Tela (Screenshots) and Público (Public) | (33,400,34,49) total | two ordinary yellow folders; each glyph ~17×15 |
| This PC | (33,496,19,18) | cyan monitor; selected row gray, state of the item and not of the icon |
| CD drive | (34,529,18,18) | gray drive and light disc |
| Network | (33,562,18,18) | blue globe |
| Most frequent RGB samples in the crop boxes | boxes above | Cut/copy/paste/rename use light blue; in the colored boxes there was `#a3ceef` (16 px); the New plus sign showed `#0078d4` (9 px); Downloads `#39cf8e` (3 px); Documents `#92adc8` (3 px); Pictures `#1691d9` (4 px); Music `#e58268` (3 px); Videos `#8e4beb` (8 px). Low counts result from scale and antialiasing; they are exact PNG pixels, not vector estimates. |
| Folders in the list items | (177,171,18,16) | identical yellow folders in Documents/Pictures/Projects |
| Text files | (180,255,14,17), (180,283,14,17) | white/gray sheets with blue-gray lines |

The colored selection geometry in "This PC" belongs to the row background and was not incorporated into the icon SVG. The screenshot leaves window icons and the navigation bar visible, but their existing reconstruction in code is not covered by the new registry. The pin (pinned) icon on the side was also observed (~13×17 px, gray), but was not included in the new registry. Without a higher-resolution asset/crop or a new static manifest, these cases and all animated/alternative states are **NOT VALIDATED**.

## SVGs and API

`icons/explorer/` was already a theme compiled by the recursive glob of `pcmanfm/CMakeLists.txt`; no change to the production CMake is needed for the SVGs. Hand-drawn SVG recreations (replaced by Fluent) were added for the observed commands (`actions/{cut,copy,paste,rename,delete,sort,view,more,new,share}.svg` and `places/{documents,downloads,pictures,music,videos}.svg`) (the cloud `places/onedrive.svg` was removed later); no raster screenshot, DLL, font or Microsoft resource. `index.theme` now lists the `scalable/actions` section.

`pcmanfm/explorericons.{h,cpp}` exposes `PCManFM::ExplorerIcons::icon(name)` and `resourcePath(name)`, forces registration of the qrc `explorer_icons` (necessary in a static link), returns a null icon for an unknown name and enumerates aliases explicitly. Directory aliases: `folder`, `inode-directory` and `folder-publicshare` share exactly the SVG `places/folder.svg`. Canonical place names point to pre-existing SVGs of the theme, including `downloads`, `documents`, `pictures`, `music`, `videos`, `desktop`, `computer`, `optical-drive`, `network`, `trash`, `home` and `text-document`. Those pre-existing SVGs were not redrawn in this delivery.

## Tests and rendering

Separate QtTest test (not connected to the shared CMake):

```sh
source /home/pedro/win11-explorer-qt/.deps/env.sh
cmake -S tests/icons -B .state/icons-test -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" -DCMAKE_PREFIX_PATH="$CMAKE_PREFIX_PATH"
cmake --build .state/icons-test --parallel 2
EXPLORER_ICONS_CONTACT_SHEET="$PWD/.state/icons-contact-sheet.png" QT_QPA_PLATFORM=offscreen .state/icons-test/tst_explorericons
```

Executed on real Qt 6.8.3: 6/6 QtTest cases passed, rendering 25 selected IDs/aliases at 16, 20, 24 and 32 px; it also checks aliases, unknown→null, presence of pixels and that the new SVGs have no script/external URL/entity. The standalone SVGs for Documents, Downloads, Pictures, Music and Videos were made from the observed side bar glyphs; `folder-*` remains separate for folder icons. Home and trash are mappings of pre-existing artwork, not seen in that capture: **NOT VALIDATED**. The "properties" SVG was not included because there is no evidence for it. The tests render normal mode only; Disabled/Active/Selected states are not simulated because they were not observed/documented for these icons. PNG contact sheet: `.state/icons-contact-sheet.png`, 640×160, icons at 32 px; visual verification confirms 16 samples with no empty glyph. `ctest` was not available in this image's PATH, but the QtTest binary was run directly and passed.

## Exact integration instructions (out of scope for this commit)

1. In `pcmanfm/CMakeLists.txt`, add `explorericons.cpp` to the list `pcmanfm_CORE_SRCS`; do not add another resource glob nor a second qrc (the glob and the resource `explorer_icons` are already configured).
2. Include `explorericons.h` only at the desired integration points. Map the icons of the places model to the semantic IDs above and the corresponding commands to `new`, `cut`, `copy`, `paste`, `rename`, `share`, `delete`, `sort`, `view` and `more`; preserve the existing QActions/connections. The close/back/forward/refresh/window operations were not the subject of this package.
3. Create a separate test target from `tests/icons/CMakeLists.txt` if desired; do not edit the shared tests CMake in this wave. Production resources use exactly the name `explorer_icons`, which the API initializes once to avoid qrc being discarded in a static link.
4. Check the display at toolbar size and places in the integrated Linux and compare the equivalent state of the Windows reference; this package does not yet claim pixel visual fidelity.

> Wave 15: the optional "clean" theme (redrawn SVGs, `-DEXPLORER_ICON_THEME=clean`) was **removed**. The app has Fluent (default, this document) and Windows (optional, downloaded after a notice): see `docs/fidelity/icon-themes.md`.
