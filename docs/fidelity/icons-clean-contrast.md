# Clean theme contrast gate

The product minimum is **3:1**, not a measurement of Windows Explorer. The measured SVGs, fragments, mapping and provenance remain intact. The differences below are in the **generation of the Clean resources**; they do not change the Fluent icons, the Qt engine, the QActions or the Options code.

## What the test measures

- Qt rasterizes in physical pixels, at 1×, in the normal/enabled state. The test composites RGBA over the backgrounds actually used: page, hovered item and active/inactive selections; side pane, hover and selections with/without focus; address bar, command bar and menu with their variants. It also keeps the envelope documented in [Icons](icons.md). The navigation registry covers `chevron-right/down` and audits `pin`, `pin-nav` and expanders for future use: the current side pane pin is still drawn by the delegate, and did not start using `pin-nav`.
- For a shape to count, the pixels reaching 3:1 must cover at least half of the glyph's longest axis; in colored art, isolated pixels do not count and at least four connected pixels are required in parts of two or more. The `text-document` paper needs **a connected outline/silhouette on both axes**. For `text/plain`, the test goes through the icon resolved by libfm and checks at least two distinct three-pixel lines at 3:1 against the paper itself, at 16 and 32 px. The separate **Options** case opens the real enabled action and measures the 27 px illustrations in the dialog crop, including over the light `#f7f7f7` panel under the dark shell.
- The raster matrix covers all the canonical Clean drawings in both schemes (items at 16/32/48 px, actions at 16/18/20/48 px and declared additional variants). Existing tests keep checking aliases, Fluent fallback, DPR and Disabled at 0.36. The gate does not require 3:1 of a disabled control, nor attribute to the fallback Clean resources that do not exist.

## Product deviations

- The product ink takes precedence over the measured `fill_light`/`fill_dark`: pins lighten in dark and darken in light, as do the expanders in light. Fragile subpixel strokes (plus and top chevron) gain width in the generated output.
- Light backgrounds require a darker amber in the folder silhouette and punctual adjustments of blue, purple, green and gray in other colored icons. Dark lightens the tones that did not separate from the selections, but keeps a dark border on the scalable folder drawing for the light Options panel.
- **Revised on 2026-11-23 (yellow folders):** the rules that recolored the folder tab/front in both schemes (brown `#714A13…`, front `#FFF0A1`) were removed: they were the cause of “the folders got the wrong colors”. Only the **bottom lip** (≈ 2 % of the height) is still darkened (light: `#986514`; scalable dark: `#B8801C`, because of the always-light Options panel; hidden: opacity 0.75). Per-region numbers and before/after in `icons-clean-d1.md` (not published). The `folder` rows of the tables below describe the state of `6685be6`.
- In documents, the existing outline gained a dark blue-gray ink and thickness in the scalable output; the light sheet remains distinguishable in dark and the outline in light. The strokes of the 16/32 px text variants also darken. The 27 px scalable illustration proves the outline; the fold is visible in the crops, but distinguishing the 23 lines of the 256 px drawing at that size is not required. Icons of hidden items remain attenuated, but are generated with opacity 0.75 where 0.50 made the shape illegible; they are not disabled actions.

The recolouring of the recycle bin greys was dropped on 2026-12-26 together with the drawing it was written for: the bins drawn from written
descriptions keep their greys in the light theme (their blue arrows carry the 3:1).

## Before/after measurements

Ratio reached by the component/stroke in the Qt raster (not a single-pixel peak), rounded to three decimals. The preserved RED also measures 2.673:1 for the `pin-nav` ink on white; the rasterized value below is the threshold-search approximation.

| Icon | Size | Scheme / background | Before | After |
|---|---:|---|---:|---:|
| `pin-nav`, `pin` | 16 | light, white `#ffffff` | 2.672 | 7.573 |
| `pin-nav`, `pin` | 16 | light, side pane selected without focus `#d9d9d9` | 1.894 | 5.365 |
| `pin-nav` | 16 | dark, side pane selected with focus `#1d4e7a` | 3.242 | 5.072 |
| `expand` | 16 | light, `#e6e6e6` | 2.558 | 5.275 |
| `tree-expand` | 16 | light, `#e6e6e6` | 2.693 | 5.880 |
| `folder` | 16 | light, page selected without focus `#d9d9d9` | 1.563 | 5.199 |
| `folder` | 16 | dark, page selected with focus `#505050` | 5.481 | 6.959 |
| `folder` | 27 | light / dark, Options `#f7f7f7` | 2.060 / 2.060 | 4.882 / 6.720 |
| `text-document` | 16 | light, page selected with focus `#cce8ff` | 2.367 | 10.490 |
| `text-document` | 32 | light, page `#ffffff` | 2.973 | 13.307 |
| `text-document` | 32 | dark, page selected with focus `#505050` | 7.582 | 7.582 |
| `text-document` | 27 | light / dark, Options `#f7f7f7` | 1.065 / 1.065 | 8.449 / 8.449 |
| `documents` | 48 | dark, page selected with focus `#505050` | 2.067 | 4.058 |
| `file-lnk-overlay` | 16 | light, address pressed `#dfe6ea` | 1.891 | 3.013 |

In the GREEN the matrix has **9,146 measurements**, 151 canonical drawings and three Options illustrations per scheme, with no result below 3:1. The per-scheme minimums are 3.013 in light and 3.150 in dark. `CLEAN_CONTRAST_REPORT=1` with `tst_cleanapp -maxwarnings 0` lists the ratios per glyph, size and background; `build_clean_theme.py --check` validates the repeated generation offline.

## Native evidence

The two strips are **not** window captures of the application: they are the Qt 6.8.3 SVG plugin rasterizing the SVGs generated by the build itself (theme `win11-clean`/`win11-clean-dark`), each glyph at its native size. Those regenerated from the integrated build's theme and from the `6685be6` theme are byte-for-byte identical to the versioned ones. The **Options** crop is different: the four panels are pixel-by-pixel crops of `QDialog::grab()` of the real dialog (before: `6685be6` binary; after: integrated build), located by exact match.

In both strips, the first row is `6685be6`, and the second is the corrected generation. Each glyph was rasterized by the Qt 6.8.3 SVG plugin and kept at the indicated size, with no enlargement. Columns: `pin-nav`, `expand`, `tree-expand`, `pin`, `folder` (all 16 px), `text-document` (16/32/27 px). The first four use the side pane selection; folder and text use page backgrounds and the last column uses the Options background.

Crops of the **Opções de Pasta** (Folder Options) dialog, unscaled: before on the left, after on the right; light shell on top, dark at the bottom. The panel remains light in both schemes.

The three illustrations of this section (the two strips and the dialog crops) are not in the repository.

## Validation

Debug build, Qt 6.8.3 and libfm-qt overlay checked by the patched source, by the 99 installed headers and by the physical path of the SONAME in the app and in `tst_cleanapp`. The RED reproduced the insufficient ink, raster and Options contrast in `6685be6`; the GREEN passed the four targeted tests. Serial CTest completed **39/39** with `ENABLE_HEAVY_TRANSFER_TESTS=OFF`. Offline run in a private HOME, XDG, TMPDIR and D-Bus session; offscreen render. The deterministic check generated 1,172 files, SHA-256 `409bfe725a6bbde988b2aff7a25ba6ee3357e45146180142735ff00bf1fda941`. These numbers are from the fix worktree. In the integrated candidate, which also receives D6's `terminal.svg` adjustment, the same check generates 1,172 files with SHA-256 `61e1eb47561ba1d44b9b3aa898360bf52cc18108902e6b4eaf7ecca06aa1b39b`; `clean-app` passes with the contrast gate on that tree. Full logs and captures of the local verification live in `.state/contrast/` (not versioned).
