# First item of the address bar: the same x in every folder (wave 36)

User request: "in image 1, we see the monitor icon and little arrow further to the right than in image 2 - we want a consistent pattern in all folders" (image 1 = the Trash address bar, image 2 = that of a physical folder, `/mnt`). Reference: Windows 11 VM (`.state/p8/w32-ref/address-bar-by-folder.md`, `address-bar-start.md`): the `FirstCrumbStackPanel` is the SAME in every folder (UIA 51 px wide = 16x16 icon at +13 and the 5x8 ink chevron on the 26x24 plate at +38); what changes from folder to folder is only the glyph.

## 1. The cause (measured, not assumed)

The first crumb had TWO drawings:

* **places** (Trash, Network, Home, This PC; waves 23/33): `explorerLead` = icon at +13, 26 px chevron box at +38, name at +74 (the Windows geometry);
* **filesystem folder**: the `/` crumb was an ordinary crumb, icon only, with 9 px of left padding and the 24 px chevron box at the right end of a **69 px** button (`address-bar-start.md`, "GAP": the `/` root was left out of wave 23). The chevron sat 6 px further right and the next breadcrumb (`mnt`) 9 px further right than the name of a place;
* **remote host** (`sftp://`, `smb://`…): icon + the host name + the chevron AFTER the name (text at +161, the chevron already far off).

In addition, the icon of the places sat at +15 (the `QToolButton` draws the icon 2 px inside the 13 px padding), not at the +13 measured on Windows.

## 2. Before → after (real app, `tests/chrome/tst_firstcrumb.cpp`, light theme; dark gives the same numbers)

Ink in PHYSICAL px from the left edge of the address box (`#explorerAddress`); icon = silhouette of the Windows theme (`setSilhouetteInFluentOverride(true)`, the one in the user's screenshot); chevron = 1st chevron (the first item's); text = 1st ink column of the 1st text breadcrumb; width = that of the 1st crumb's button (logical px).

### DPR 1 (100%)

| folder | icon | chevron | text start | width of the 1st crumb |
|---|---|---|---|---|
| Trash (`trash:///`) | 15..30 → **13..28** | 48..52 → **48..52** | 74 → **74** | 143 → **143** |
| Network (`network:///`) | 15..30 → **13..28** | 48..52 → **48..52** | 74 → **74** | 129 → **129** |
| Home (`home:///`) | 16..29 → **14..27** | 48..52 → **48..52** | 74 → **74** | 116 → **116** |
| This PC (`computer:///`) | 15..30 → **13..28** | 48..52 → **48..52** | 74 → **74** | 146 → **146** |
| user folder (`~`) | 15..28 → **14..27** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| subfolder (`/dev/shm/…/a/b`) | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| `/mnt` | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| root `/` | 14..29 → **13..28** | 54..58 → **48..52** | — → **—** | 69 → **64** |
| `sftp://host.invalid/srv/dados` | 15..30 → **13..28** | 37..133 → **48..52** | 161 → **74** | 176 → **204** |
| few breadcrumbs (`/usr`) | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| many breadcrumbs (10 levels) | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |
| long path, scrolled to the start (collapsed breadcrumbs) | 14..29 → **13..28** | 54..58 → **48..52** | 83 → **74** | 69 → **64** |

Windows (96 dpi, UIA/pixels): 16x16 icon at +13 (ink ≈ +14..28), 5x8 chevron centered at ≈ +50, label at +64 (+9 of slack = text at +73/74). Before: places 15 / 48 / 74, folders 14 / 54 / 83 (+6 on the chevron, +9 on the text), remote host 15 / (next to the text) / 161. After: **all 13 / 48..52 / 74** (the icon ink changes width with the drawing: the house is 14..27).


### DPR 1.5 and 2 (physical px)

| DPR 1.5 | icon | chevron | text |
|---|---|---|---|
| Trash (`trash:///`) | 24..45 → **21..42** | 72..79 → **72..79** | 112 → **112** |
| Network (`network:///`) | 23..46 → **20..43** | 72..79 → **72..79** | 112 → **112** |
| Home (`home:///`) | 24..45 → **21..42** | 72..79 → **72..79** | 112 → **112** |
| This PC (`computer:///`) | 24..45 → **21..42** | 72..79 → **72..79** | 111 → **111** |
| user folder (`~`) | 22..43 → **21..42** | 81..88 → **72..79** | 124 → **111** |
| subfolder (`/dev/shm/…/a/b`) | 22..43 → **21..42** | 81..88 → **72..79** | 124 → **111** |
| `/mnt` | 22..43 → **21..42** | 81..88 → **72..79** | 125 → **112** |
| root `/` | 22..43 → **21..42** | 81..88 → **72..79** | — → **—** |
| `sftp://host.invalid/srv/dados` | 23..46 → **20..43** | 56..200 → **72..79** | 241 → **111** |
| few breadcrumbs (`/usr`) | 22..43 → **21..42** | 81..88 → **72..79** | 125 → **111** |
| many breadcrumbs (10 levels) | 22..43 → **21..42** | 81..88 → **72..79** | 124 → **111** |
| long path, scrolled to the start (collapsed breadcrumbs) | 22..43 → **21..42** | 81..88 → **72..79** | 124 → **111** |

| DPR 2 | icon | chevron | text |
|---|---|---|---|
| Trash (`trash:///`) | 31..60 → **27..56** | 96..105 → **96..105** | 150 → **150** |
| Network (`network:///`) | 30..61 → **26..57** | 96..105 → **96..105** | 150 → **150** |
| Home (`home:///`) | 32..59 → **28..55** | 96..105 → **96..105** | 150 → **150** |
| This PC (`computer:///`) | 31..60 → **27..56** | 96..105 → **96..105** | 148 → **148** |
| user folder (`~`) | 30..57 → **28..55** | 108..117 → **96..105** | 166 → **148** |
| subfolder (`/dev/shm/…/a/b`) | 29..58 → **27..56** | 108..117 → **96..105** | 166 → **148** |
| `/mnt` | 29..58 → **27..56** | 108..117 → **96..105** | 167 → **149** |
| root `/` | 29..58 → **27..56** | 108..117 → **96..105** | — → **—** |
| `sftp://host.invalid/srv/dados` | 30..61 → **26..57** | 75..266 → **96..105** | 322 → **149** |
| few breadcrumbs (`/usr`) | 29..58 → **27..56** | 108..117 → **96..105** | 167 → **149** |
| many breadcrumbs (10 levels) | 29..58 → **27..56** | 108..117 → **96..105** | 166 → **148** |
| long path, scrolled to the start (collapsed breadcrumbs) | 29..58 → **27..56** | 108..117 → **96..105** | 166 → **148** |

(Text ink varies ±1 logical px by the bearing of the 1st letter: `R`, `N`, `H`, `T`, `d`, `m`, `s`, `u`.) In the dark theme the numbers are the same, except ±1 physical px of rounding at DPR 1.5 in the folder "before" rows.

## 3. What changed (and what did not)

* `exploreraddressicon.cpp::apply`: EVERY first crumb is `explorerLead`. Places: as before. Filesystem root (`/`): `explorerLeadFolders` = icon-only crumb with a FIXED width of 64 px (13 + 51, `kLeadWidth`), icon in the 51 px box to the left of the content. Remote host: the place-like one (icon + own chevron + host name + subfolder chevron, like This PC).
* `explorerbreadcrumb.cpp`: on the `/` root the chevron of the initial group IS the crumb's subfolder chevron (`Chevron` zone, the same 26x24 plate at +38, the subfolder menu anchors under that plate, `toggleFlyout`); without subfolders, the region becomes an icon zone (inert). The root's icon still has no hover/pressed and still navigates to `/` on click (like the places' icon: the crumb's previous behavior). The places menu on the places' chevron and the edit mode did not change.
* `explorerchrome.cpp` (QSS): the lead with text goes from `padding-left:13px` + box 57 to `11px` + box 59 (icon at +13, text at +74 as before); `explorerLeadFolders` = `padding:0 0 0 13px`; the breadcrumb right after the `/` root (`explorerAfterLead`) has 4 px less left padding (its plate starts where the 64 px group ends, the text 9 px later, like the Windows label); RTL mirrored (INFERRED, no Windows measurement).
* Not touched: hover/pressed plates (`address-hover.md`), the 32x32 window of Back/Forward/Up/Refresh, edit mode, click navigation of the breadcrumbs, the "…" button of the overflow state (appears to the left of the first item when the path does not fit: 28 px; the first item sits 28 px to the right, with the same internal geometry; no Windows measurement).

## 4. Tests

`tests/chrome/tst_firstcrumb.cpp` (`explorer-firstcrumb`, `-dpr-1.5`, `-dpr-2`; light and dark): opens 12 kinds of folder (Trash, Network, Home, This PC, `~`, subfolder, `/mnt`, `/`, `sftp://`, few and many breadcrumbs, long path scrolled to the start) and measures the ink (icon, chevron, text) in the grab; it requires: chevron ink EQUAL to the Trash's (tolerance 0 physical px at DPR 1; 1 px at 1.5/2), the same icon ink across folders with the same glyph, the icon inside the 16 px cell at +13 and centered, the 5x8 chevron centered at +50.5, the text at +74 (±1 logical px by bearing); the `/` crumb has only icon + chevron.
`FIRSTCRUMB_TABLE=<file>` writes this doc's table, `FIRSTCRUMB_SHOTS=<dir>` the captures. `tst_addressstart::folderStartIsTheSameGroupAsThePlaces` (formerly `folderStartIsUnchanged`, which pinned the old 69 px) and the subfolder menu anchor in `tst_addressbar` (26 px plate) follow the new pattern.

* RED on the base (HEAD 0a229088 + only the test): fails at the 3 DPRs, light and dark (chevron at +54 instead of +48, text at +83, remote host at +161, places' icon at +15).
* Mutations that fail it (DPR 1): places with +3 px of left padding (icon at +16, text at +77); places' chevron box +3 px; without the 4 px less on the breadcrumb after the root (text at +78).
* GREEN: 4/4 at the 3 DPRs; `explorer-addressstart*`, `explorer-navhover*`, `explorer-addressbar*` stay green.

## 5. Captures (`docs/fidelity/address-first-crumb/`)

* `real-pt_BR-light.png`, `real-pt_BR-dark.png`: the real app (pt_BR, private Xephyr, DPR 1, colored Fluent icon) in Trash, `/mnt`, This PC, `~`, `/usr`, stacked, 3x, with red (icon, +13), green (chevron, +48) and blue (text, +74) guides in the same column.
* `test-silhouette-light.png`, `test-silhouette-dark.png`: the test's 12 kinds with the Windows theme silhouette (the one in the user's screenshot); test locale = English (`Recycle Bin`, `This PC`).

## 6. Uncertainties

* The user's two captures are crops with no origin; their numbers (/mnt: chevron +3..4 px and text +3 px further right than the Trash) match in direction the ones measured here (+6 and +9 before the fix at HEAD); the difference in size may come from an older installed build.
* The Windows theme glyph with the downloaded icons (Hayden layer) was not captured (no local cache); the silhouette and the Fluent icon use the same icon engine and the same box.
* The overflow state (`…`), RTL and the remote host as a "place" (the initial chevron lists the places, no Windows measurement for Network › host) were not measured on Windows.
