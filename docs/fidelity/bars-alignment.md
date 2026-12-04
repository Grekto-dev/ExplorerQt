# Vertical alignment of the bars and the side bar divider (phase 8, wave 4)

User request (2026-11-24; translated from the Portuguese original): "1- when expanding the left side bar, the divider needs to expand along with it; 2 and 3- move the icons up a few pixels so
they are vertically aligned to the center of their respective bars and not stuck to the edges". The marked-up image (`.state/p8/user/6-polish-markup.png`)
resolved the ambiguity: **(1)** the side bar's horizontal line above "This PC"; **(2)** the two view mode icons of the status
bar; **(3)** the "Details" button of the command bar.

Reference material (clean room, captures only): `.state/p8/polish-ref/` (`MANIFEST.md` with SHA-256, `full/`, `crops/`, `data/`, `tools/`, `app/before|after`).
Implementation: `pcmanfm/explorerstyle_nav.{h,cpp}`, `pcmanfm/statusbar.{h,cpp}`, `pcmanfm/explorerchrome.cpp`, `pcmanfm/explorercontent.cpp`.
Tests: `tests/bars/tst_bars.cpp` (CTest `bars-{fluent,clean}-dpr{1,15,2}`).

## 1. The divider that did not follow the pane

**What it was:** the 1 px group separator that the `NavDelegate` paints on the "This PC" row (between the folder block and This PC/Network).
It was fixed at **121 px** (`fillRect(left + 10, …, 121, 1)`), i.e. it only covered the 158 px pane; when the pane was widened (dragging the splitter) it
stayed in the same place. The vertical splitter, the address bar and the command bar never depended on the pane width (difference between captures
at 3 widths: 0 px above the content area, in the VM).

**Measurement in the VM** (Windows 11 pt-BR, 1440×900, 100 % physical, light and dark; own window in `C:\Users\Public\ExplorerFidelityPhase5\task-owned\p8b-nav`,
pane divider dragged by QEMU input from 158 → 258 → 358 px; `full/nav-{dark,light}-w{0-default,1,2,0b}.png`, `tools/measure_div.py`,
`data/nav-divider-measure.txt`):

| Pane width | 1 px line (y) | First column | Last column | Color light / dark |
|---|---|---|---|---|
| 158 (default) | 294 and 614 (window at y 40) | 78 = pane edge + **10** | 198 = splitter (226) − **28** | #d6d6d6 / #383838 |
| 258 | same | 78 | 298 = splitter (326) − 28 | same |
| 358 | same | 78 | 398 = splitter (426) − 28 | same |

Rule: first column = left edge of the pane + 10; last column = **width − 28** (inclusive); thickness 1 px; the selection/hover fill and the pins
already followed the width (they use `row.right()`), only the divider did not. The measured dark color is **#383838** (the app used #454545, "unchanged" from phase 5; light #d6d6d6 already matched).

**Fix:** `kExplorerNavDividerLeft = 10`, `kExplorerNavDividerRight = 27`; width = tree widget width − 37. Dark color → #383838.
Before/after in the real app (private Xephyr, DPR 1, `app/before|after/*-10-larga*.png`, `tools/measure_div_app.py`):

| Pane width | before: divider | after: divider |
|---|---|---|
| 158 | x 10..130 (121 px), 27 px free on the right | x 10..130 (121 px), 27 free |
| 256 | x 10..130, **125 px free** | x 10..228 (219 px), 27 free |
| 356 | x 10..130, **225 px free** | x 10..328 (319 px), 27 free |
| 456 | x 10..130, **325 px free** | x 10..428 (419 px), 27 free |

RED/GREEN test: `BarsTest::groupDividerFollowsThePaneWidth` (offscreen; widens the splitter to 158/258/358/458 and measures the first/last column of the line
on the tree's grab, light and dark, DPR 1/1.5/2). RED on the base (`pane 258: last 130 want 230`), GREEN afterwards.

### 1b. Wave 5 (item E) — the line goes to the vertical edge of the side bar (deliberate deviation from the measured Windows) — **REVERTED in wave 7, see §1d**

> History. The current value is the one in §1d (right inset 27, the Windows measurement); the text below describes what existed in waves 5 and 6.

User request (2026-11-25; translated from the Portuguese original): "we want the left side bar's horizontal divider (…) to extend to the bar's vertical edge (currently,
there seems to be a padding or something like that)". The "padding" was the right inset measured in the VM (28 px, table above): Windows stops the line 28 px before the right
edge; the user wants the edge.

**Decision:** the right inset is the single constant `kExplorerNavDividerRight` (`pcmanfm/explorerstyle_nav.h`), now **0**; the left inset remains
`kExplorerNavDividerLeft = 10` (the user only mentioned the vertical edge). To go back to the measured Windows, it is enough to set `kExplorerNavDividerRight = 27` (the final
column is `width − 1 − inset`; 27 reproduces "width − 28"). **This is a deliberate deviation from the measured Windows, requested by the user**; the measurements of section 1
(10 px on the left, 28 px on the right, color, thickness) remain the Windows reference.

**Last usable column:** the width used is that of the tree's *viewport* (not of the widget): without a vertical scroll bar it is the pane width; with the
bar visible the line ends at the last column before the bar and is never painted over it.

Tests (`tests/bars/tst_bars.cpp`, CTest `bars-{fluent,clean}-dpr{1,15,2}`): `groupDividerFollowsThePaneWidth` (pane of 158/258/358/458 px, light and
dark: first column = 10 px, **last column = last column of the pane, exact**), `groupDividerReachesTheEdgeOfAnOddPane` (201/257/333 px) and
`groupDividerStopsAtAVisibleScrollBar` (visible scroll bar). RED on the base (`last 366 want 387` at DPR 1.5: the line stopped 28 px before), GREEN afterwards.

### 1d. Wave 7 (item G) — the deviation of §1b was REVERTED at the user's request

User request (2026-11-25), verbatim (translated from the Portuguese original): "earlier I asked for the left side bar's horizontal divider to extend to the bar's vertical edge, but
I did not like the result, so you can revert it".

**Decision:** `kExplorerNavDividerRight` (`pcmanfm/explorerstyle_nav.h`, the single constant of **both** dividers: the one for This PC and the Home/pinned one of §1c)
goes back to **27**: the line ends at **width − 28** (last column, inclusive), the VM measurement of the table in §1. The left inset remains 10
(`kExplorerNavDividerLeft`). **This is again the current measurement and the only rule**; there is no deviation from Windows here anymore. The width remains proportional to the pane
(wave 4 request): `viewport width − 10 − 27`, so widening the splitter widens the line, only the right inset is fixed. With a visible vertical scroll bar
the inset counts from the edge of the viewport (the line never goes under the bar).

Tests (`tests/bars/tst_bars.cpp`, CTest `bars-{fluent,clean}-dpr{1,15,2}`): `groupDividerFollowsThePaneWidth` (pane of 158/258/358/458 px, light and dark:
first column = 10, **last column = width − 28** ±1 device px, and well before the edge), `firstGroupDividerSitsBetweenInicioAndThePinnedFolders` (the
second divider: same rule), `groupDividerKeepsTheMeasuredRightInsetOfAnOddPane` (201/257/333 px) and `groupDividerStopsBeforeAVisibleScrollBar`.
RED on the previous HEAD (`pane 158 light: last 157 want 130`; at DPR 1.5: `last 236 want 196`), GREEN afterwards. `tst_nav` does not pin the right inset (it only measures one
pixel at x = 40 of the line), so it did not need to change.

### 1e. Wave 11 (item J) — right inset = left inset (the user's DELIBERATE DEVIATION, his third word on it)

User request (2026-11-26), verbatim (translated from the Portuguese original): "the space between the divider and the margin (2) is significantly larger than between the margin and the divider (1). let's
make 2 equal to 1." (screenshot with the two dividers; 1 = left edge of the bar → start of the line, 2 = end of the line → right edge of the bar).

History of the right inset, in order: **28 px** measured on Windows (§1) → **0** on request (§1b, wave 5) → **28** again on request (§1d, wave 7) → **10** now, equal
to the left inset. The most recent word prevails: the VM measurements (10 px on the left, 28 px on the right) remain the reference of *Windows*, but the app
**no longer** follows it on this point; it is a deliberate deviation, recorded here.

**Decision:** `kExplorerNavDividerRight` (`pcmanfm/explorerstyle_nav.h`, the single constant of **both** dividers: the Home/pinned one and the This PC one) is now
defined as `= kExplorerNavDividerLeft` (10): the first column of the line is the 11th of the pane (10 free) and the last is `width − 11` (10 free columns
on the right), in logical px, so at 150 % / 200 % that is 15 / 20 device px on both sides. The line still follows the splitter (viewport width − 20),
the color (#d6d6d6 / #383838) and the vertical position did not change; with a visible scroll bar the inset counts from the edge of the viewport.

| pane (logical) | line before (wave 7) | line now | free on the left / right before | now |
|---|---|---|---|---|
| 158 | x 10..130 | x 10..147 | 10 / 27 | 10 / 10 |
| 258 | x 10..230 | x 10..247 | 10 / 27 | 10 / 10 |

Tests (`tests/bars/tst_bars.cpp`, CTest `bars-{fluent,clean}-dpr{1,15,2}`): `groupDividerFollowsThePaneWidth`, `firstGroupDividerSitsBetweenInicioAndThePinnedFolders`,
`groupDividerKeepsTheSymmetricRightInsetOfAnOddPane` (formerly `…KeepsTheMeasuredRightInset…`) and `groupDividerStopsBeforeAVisibleScrollBar` now require
**free columns on the right == free columns on the left** (±1 device px) and last column = `width − 11`. RED on base 4e0bcd8 (`pane 158 light: last 130 want 147`;
at DPR 1.5 `last 196 want 221`), GREEN afterwards.

### 1c. Wave 6 (item 1) — the SECOND divider: between Home and the pinned folders

User request (captures of the real app × Windows): the Windows side bar has **two** horizontal dividers; the app only painted the one for "This PC".

**Measurement in the VM** (the same captures as §1, `.state/p8/polish-ref/full/nav-{dark,light}-w0-default.png`, 100 %, 1440×900; no new capture was needed;
measured by PIL with `tools/measure_div.py` and the grouping of icon rows): on Windows the pane lists
`Início · Galeria · OneDrive | Área de Trabalho · Downloads · … · task-owned | Este Computador · …` (Home · Gallery · OneDrive | Desktop · Downloads · … · task-owned | This PC · …) and the 1 px lines are at **y = 294** (between OneDrive and
Desktop) and **y = 614** (between task-owned and This PC):

| | divider 1 (before the pinned ones) | divider 2 (before This PC) |
|---|---|---|
| y (window at y = 40) | 294 | 614 |
| first / last column (158 pane) | 78 / 198 (pane edge + 10 / splitter − 28) | same |
| color light / dark | #d6d6d6 / #383838 (pixel by pixel on both lines) | same |
| step between the center of the last icon of the group and that of the first of the next group | OneDrive 261 → Desktop 325.5 = **64.5** | task-owned 581 → This PC 646 = **65** |
| line relative to the center of the icon above / below | +33 / −31.5 | +33 / −32 |

The two dividers have **the same geometry, color and inset**. **Decision:** the app has neither Gallery nor OneDrive, so the equivalent point is the **boundary between Home and the
first pinned folder** (Downloads): the line exists if the previous tree row is "Home" and the current one is a pinned folder
(`NavDelegate::startsPinnedGroup`, `pcmanfm/explorerstyle_nav.cpp`). Without pinned folders (a home without XDG folders) there is no line, and "This PC" keeps its own.
Same geometry as the existing one: the folder row gets the space `kExplorerNavDividerExtra = 33` px above its 32 px (step 65 = 32 + 33, equal to that of This
PC), 1 px line 16 px from the top of the gap, first column `kExplorerNavDividerLeft = 10`, last column = last usable column of the pane
(`kExplorerNavDividerRight`, a single constant for both lines: 0 in wave 6, **27 since wave 7**, §1d), color `explorerNavTokens().divider`. The gap is background (it gets no
hover, click, hand cursor) like that of This PC, because `extraTop()` already handles any row with `startsGroup`.

**In the real app** (private Xephyr, DPR 1, light, `clean`): 1 px lines at y = 210 and y = 467 (window at y = 20), x = 31..178 on both (pane edge at 21: inset 10, last column 178 = 158 px pane).

Test: `BarsTest::firstGroupDividerSitsBetweenInicioAndThePinnedFolders` (light/dark × pane 158/258 × DPR 1/1.5/2 × Fluent/clean): step 65 between Home and
Downloads, 32 between the other pinned ones, line on the row `top + 16`, first column = 10, last = width − 28 (§1d; in wave 6 it was the last of the pane), **no** line above Documents nor Home, the one for This
PC remains. RED on the base (`Actual 32 Expected 65`), GREEN afterwards. The `tst_nav` tests that used the whole rectangle of the Downloads row
(height 32, center) now measure the 32 px of content (`bottom() + 1 − 32`).

### 1f. Wave 47 — Home 7 px lower (the user's DELIBERATE DEVIATION, his word prevails over the measurement)

Request: "just a small aesthetic change" (translated from the Portuguese original) with a pair of side pane crops (dark, 100 %, 219×83 px): `.state/p8/w47/inicio-hoje.png` (as it is) and
`inicio-quero.png` (as I want it). Surface = the **Home row of the side pane** (crop: 1 px line at the end of the command bar at y = 12, the pane's vertical
divider at x = 205, that of the "New" button at x = 102 on rows 0–5; the pane starts at y = 13). Measured by PIL: the images are identical **except** for the
Home row, 7 px lower (icon y 28–39 → 35–46, text 34–39 → 41–46, same x); the divider under it (y = 67, #383838) did **not** move. A render of the app
from base 9e57d333 (private Xephyr, dark, DPR 1, pt_BR) is **pixel for pixel equal** to the "today" image in the text region (maximum difference 0) and on the line at the end of the
command bar/divider (y = 55 below it, as in the crop): the "today" image is this same app, not another version/scale.

| (pane coordinates, logical px) | before | after |
|---|---|---|
| space above Home (`kExplorerNavTopInset`) | 6 (REPORT §5, measured in the VM) | **13** (= 6 + `kExplorerNavInicioShift` 7) |
| 32 px of Home | 6–37 | **13–44** |
| space above Downloads (`kExplorerNavPinnedGroupExtra`) | 33 | **26** (33 − 7) |
| divider under Home (`kExplorerNavDividerAbove` = 17 above the row's 32 px) | 54 (top + 16 of 33) | **54** (top + 9 of 26) |
| 32 px of Downloads, Documents…, This PC and the rest | 71–102, 103–… | **same** (71–102, 103–…) |

Only the Home row changed: the gap of the first group shrank 7 px by the same amount that the one above grew, so the divider and everything below stay where they were
(the crop only shows up to y = 82; the rows below the divider are outside it, and "everything else the same" was the most conservative reading of the pair). The
33 px gap above "This PC" and its line (top + 16) do not change. Hover, fill, hand and click follow `hitIndex` (only the 32 px of content): the 13 px
above Home and the 26 above Downloads are background. It applies in light and dark, DPR 1/1.5/2, RTL (only the vertical changes), Fluent/Windows/clean (the geometry belongs to the
row, not to the icon).

**Contradicts VM measurements** (§1c and REPORT §5): Home 6 px from the top and the divider at +33 px from the center of the icon above (here: 22 → 29 and 33 → 25 px from the center
of Home, since the app has no Gallery/OneDrive between the two). The user wants it this way.

Tests: `tst_nav` `firstRowStartsThirteenPixelsBelowThePaneTop` (was `…SixPixels…`) and `inicioIsSevenPixelsLowerAndTheRestOfThePaneStaysPut` (center of the
icon/text ink = 29, divider at 54, Downloads 71, Documents 103, This PC in the same place, hand/hover/click only on 13–44; CTest
`nav-ui`, `nav-sidebar-dpr{15,2}`); `tst_bars` `firstGroupDividerSitsBetweenInicioAndThePinnedFolders` (step 58 between Home and Downloads, line at top + 9).

## 2. Icons off the vertical center of the bars

### Method
Reference = **vertical center of the ink box** of each glyph in the VM, in rows counted from the top of the window (outer edge = row 0, format
`(first+last)/2`), light = dark (`data/vm-reference-centres.json`; captures `full/nav-*-w0-default.png` + the 3840×2160 ones from phase 7 as an
independent check: same values). The app window in Xephyr has exactly the same bar geometry (title rows 1–39, address 40–87,
commands 88–135, content from 136), so the deviation is `measured − reference`. The app was captured in the private Xephyr (clean and Fluent, light and dark,
DPR 1) and the same numbers come out of the offscreen pixel test (DPR 1/1.5/2). **Windows does not center most glyphs**: on the command bar the
glyphs sit **+1.0** and the labels **+1.0…1.5** below the geometric center (111.5), and the reference keeps that.

### Causes found
1. **Status bar** — `QStatusBar` starts its items 3 px below the top (`vbox->addSpacing(3)`): the widget of the two 24 px buttons sat at y=3, with the background
   **cut off by the window edge** (3 px outside) and the glyph 3 px low. On Windows the 24 px box occupies the whole bar (rows 708..731). Fix: the box
   of the buttons is a free child of the bar at y=0; a permanent spacer of the same width keeps the layout (`StatusBar::eventFilter` follows it).
2. **Command bar** — `QToolBar#explorerCommands QToolButton { padding:4px 5px 0 5px }` (inherited from item 12, "keeps glyph and label where the VM measured")
   put glyph and label **2 px below** what the VM measures now, on **all** the buttons, including "Details" (item 3). Fix: `padding:0 5px 0 5px`.
   The four icons painted by `CommandIcon` (New, Sort, View, Details in Fluent) were already compensated by `translate(…, -3)`; they became `-1`
   (the clean glyph uses SVG and came out right with the padding alone). The 4 hashes of `fluentIconsOfTheWiredControlsAreUnchanged` were rewritten because of that 2 px shift.
3. **"+" new tab button** — 2.5 px above Windows (margins 4/2 → 6/0, ink center 21.5 → 23.5; Windows 24.0).
4. **Column header** — the "Name" label sat 2 px low (center 14.0; Windows 12.0 with a 24 px header): text rectangle shortened by 4 px at the bottom.

### Deviations > 1 px before → after (ink center, rows from the top of the window; DPR 1, dark; light identical)
"Status bar": relative to the center of the bar (24 px). "Header": relative to the top of the header.

| Surface | Item | Windows | Before (clean) | After (clean) | Before (Fluent) | After (Fluent) |
|---|---|---|---|---|---|---|
| title/tabs | + new tab | +24.0 | 21.5 (-2.5) | 23.5 (-0.5) | 21.5 (-2.5) | 23.5 (-0.5) |
| command bar | New text | +113.5 | 115.0 (+1.5) | 113.0 (-0.5) | 115.0 (+1.5) | 113.0 (-0.5) |
| command bar | Cut | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| command bar | Copy | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| command bar | Paste | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| command bar | Rename | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| command bar | Share | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| command bar | Delete | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 114.5 (+2.0) | 112.5 (+0.0) |
| command bar | Sort text | +113.0 | 115.0 (+2.0) | 113.0 (+0.0) | 115.0 (+2.0) | 113.0 (+0.0) |
| command bar | View text | +113.0 | 115.0 (+2.0) | 113.0 (+0.0) | 115.0 (+2.0) | 113.0 (+0.0) |
| command bar | More ⋯ | +113.0 | 114.5 (+1.5) | 112.5 (-0.5) | 114.5 (+1.5) | 112.5 (-0.5) |
| command bar | Details icon | +112.5 | 114.5 (+2.0) | 112.5 (+0.0) | 112.5 (+0.0) | 112.5 (+0.0) |
| command bar | Details text | +113.0 | 115.0 (+2.0) | 113.0 (+0.0) | 115.0 (+2.0) | 113.0 (+0.0) |
| status bar | Large icons mode | +0.0 | 3.0 (+3.0) | 0.0 (+0.0) | 3.0 (+3.0) | 0.0 (+0.0) |
| header | "Name" (text) | +12.0 | 14.0 (+2.0) | 12.0 (+0.0) | 14.0 (+2.0) | 12.0 (+0.0) |

On the command bar "Details" (item 3 of the request) went from icon 114.5 / label 115.0 to 112.5 / 113.0 (Windows 112.5 / 113.0), which is the center of the 36 px button;
the button plate (6 px above / 4 below, measured in item 12) did not change. Count of deviations > 1 px: **15 → 0** (clean) and **14 → 0** (Fluent), light and dark.
Outside the table, the status bar's `Details mode` was also −1.0 (now 0.0).

### Everything that was measured and stayed within 1 px (no change)
Title: tab icon, tab ✕, minimize/maximize/close. Address: back/forward/up/refresh, silhouette icon, crumb chevron, search magnifier.
Commands: chevrons ⌄ (112.5), New icon. Side bar: icons (0.0/−0.5), tree chevron (0.0; Windows +0.5), sort arrows (1.5; Windows 2.0).
Status: divider, Large icons mode. This PC/Details pane (maximum capture of p8): group title, group chevron and block texts within 1 px.
At the exact limit of 1.0 px (accepted by the test, not corrected; Windows itself has ±0.5 of font rounding):

| Surface | Item | Windows | Measured | Deviation |
|---|---|---|---|---|
| title/tabs | tab icon | +23.0 | 24.0 | +1.0 |
| status bar | "N items" text | -0.5 | -1.5 | -1.0 |
| side bar | Home text | -0.5 | 0.5 | +1.0 |
| side bar | pin (pinned row) | +0.5 | -0.5 | -1.0 |

### Tests (`tests/bars/tst_bars.cpp`)
They measure the ink box by ROI of the real widget (window grab, background = most frequent color of the ROI) and compare with the VM table, tolerance 1 logical px
(+0.5 device px with fractional DPR; text labels +0.5 logical px away from 100 %, because the VM only exists at 100 % and the font is rasterized per device):
`barGlyphsSitOnTheMeasuredCentre` (commands, address, title/tabs, search, silhouette icon), `statusModeButtonsAreCentredInTheStatusBar` (geometry: first and last
row of the bar + centers 12.5/11.5 + text 11.0), `columnHeaderLabelAndArrowSitOnTheMeasuredRows`, `navigationRowsKeepTheirGlyphsOnTheRowCentre`, `groupDividerFollowsThePaneWidth`.
Light and dark × Fluent and clean × DPR 1/1.5/2. RED proof: with `pcmanfm/` reverted to the base, 8 of the 12 DPR 1 cases fail (log `.state/bars-red-clean-dpr1.log`:
divider 130 ≠ 230; New label 115.0 ≠ 113.5; mode buttons outside the bar; header 14.0 ≠ 12.0).

## 2b. Wave 11 — three adjustments requested by the user (the most recent word prevails over the measurements)

### K. Command bar dropdown icons 5 px further right (the user's DELIBERATE DEVIATION)

Request (2026-11-26), verbatim (translated from the Portuguese original): "the icons of the view dropdown are too far to the left, stuck to the button's margin, which looks aesthetically ugly; let's move them
a few pixels to the right (about 5px I think will be enough)".

**Before** (1920 px screenshot: hover plate starting at x≈521, icon ink at x≈524–540): the 16 px icon box started **exactly at the left edge of the
plate** (QSS: the item's `padding-left:12px` + 2 of margin; in the menu snapshot: icon box 7 px from the outer edge of the menu, plate from 7 − 0), with the art of
icons 1–3 px inside the box. The label started 17 px after the icon box.

**After:** the icon box starts **5 logical px** inside the plate (it scales with the DPR, because it is QSS in logical px) and the label follows by the same 5 px, so the
icon→text space remains 17 px; the menu becomes 5 px wider (the width comes from the QSS itself; no clipped text). Implementation: `ExplorerAnimation::commandMenuStyleSheet()`
(`pcmanfm/exploreranimation.cpp`) = `menuStyleSheet()` + `QMenu::icon { margin-left:10px; } QMenu::item { padding-left:17px; }` (QSS centers the icon in a column that grows with
`margin-left`: the box moves by half the margin, hence 2 × 5), constant `kCommandMenuIconShift = 5`.

| menu | icon box (from the item rectangle) before → after | label before → after | menu width (DPR 1) |
|---|---|---|---|
| View | 2 → 7 | 39–40 → 44–45 | 188 → 193 |
| New (Folder) | 2 → 7 | 39 → 44 | 204 → 209 |
| Sort (Ascending/Descending) | 2 → 7 | 39 → 44 | 268 → 273 |

**Consistency:** New, Sort and View (and View's "Show" submenu, by inheritance) use the same sheet and had the same defect: all of them changed. The advanced menu (the
chevron; no icons) and the **right-click context menu (measured) did not change**: they remain on `menuStyleSheet()` / on `explorercontextmenu`'s own sheet.

Test: `BarsTest::commandBarMenuIconsSitFiveLogicalPxFurtherRight` (`tests/bars/tst_bars.cpp`; opens the three menus, measures by pixels the icon box and the label of each row with an icon,
light and dark, DPR 1/1.5/2, Fluent and clean). RED on the base (`explorerNew / &Folder: icon box 2 px inside the plate, want 7`), GREEN afterwards.

### L. The "Advanced menu" chevron moves up to the address row, to the right of the search, 70 % bigger (the user's DELIBERATE DEVIATION)

> **SUPERSEDED in wave 19** (`w19-chrome.md`): the button went to the upper-left corner, next to the first tab, and the search went back to 253 px. The text below is history.

Request (2026-11-26), verbatim (translated from the Portuguese original): "let's increase the icon of the circled V by 70% and move it to the right side of the search bar, as pointed out in the attached image. so that it is not
cramped or aesthetically unpleasant, let's make the search bar a bit smaller to make room to fit the V menu, keeping everything within the limits that are already
well defined in the program".

**The control:** the "V" is the `QToolButton#explorerAdvanced` ("Advanced menu", `InstantPopup`): the button that sat right after "···" (`explorerMore`) on the command bar
(x≈696, y≈113 in the 1920 screenshot) and opens the application's classic menu (File, Edit, View, Go, Bookmarks, Tools, Help). It is not the overflow menu: the command bar
has no overflow logic that depends on it (only the step of the six icon buttons, `kCompactBelow = 820`, which uses neither the position nor the width of the chevron); it simply gained 32 px free at the end.

**After** (`pcmanfm/explorerchrome.cpp`, constants `kAdvancedIconSize`, `kAdvancedButtonSize`, `kRowGap`, `kSearchWidth`):

| | before | after |
|---|---|---|
| where | command bar, after "···" (32 × 36 button) | address row (48 px), **to the right of the search**, right edge aligned with where the search used to end (1 border + 3 + 8 = 11 px from the window edge) |
| glyph (`iconSize`) | 20 px | **34 px** (20 × 1.7); ink measured 13.0 × 8.0 logical px in clean (the ink is the drawing's own, just bigger) |
| plate | 32 × 36 | **40 × 40** (fits the row's 48 px, centered; the plate grew to contain the 34 px glyph), same hover/pressed colors as the row's buttons (`navHover`/`navPressed`) |
| search (1104 px window) | x 839..1092, **253** px | x 839..1044, **205** px = 253 − (40 + 8): button width + the 8 px gap that already separates each pair of fields in the row |
| address bar | x 202..831 | **identical** (the bar expands; the space the search gave up went to the button, which stayed where the search used to end) |

Row gaps: address→search 8, search→chevron 8, chevron→right edge 11 (same as the search's before). Limits kept: window margins, 48 px row, address ≥ 160 px
(verified at 760 px, the window minimum; requests of 700 px are limited by the window to 760 px), 32 px fields.

**Preserved behavior:** tooltip and accessible name "Advanced menu"; `focusPolicy` StrongFocus; objectName `explorerAdvanced`. **Tab order** = visual order from left to
right: … address bar, **search, chevron**, then the command bar (`setTabOrder(explorerSearch_, advanced)`). The menu opens anchored to the button **by the right corner**
(`RightAnchoredMenu`: right edge of the menu = right edge of the button, limited to the screen; before, Qt aligned it to the left and only inverted it when overflowing the screen).
Style: `QToolBar#explorerNavigation QToolButton#explorerAdvanced` (the old rule belonged to `#explorerCommands`).

Tests (`tests/bars/tst_bars.cpp`, light and dark, Fluent and clean, DPR 1/1.5/2): `advancedChevronSitsRightOfTheSearchOnTheAddressRow` (window of 760/900/1280/1920 px: it is on the top row, not on
the command one; order address < search < chevron without overlap; gaps 8/8/11; 40 × 40 plate centered; `iconSize` 34; search = 253 − (40 + 8); address ≥ 160; More < Details inside the
bar; name/tooltip/focus; glyph drawn and centered by pixels), `advancedMenuIsAnchoredByItsRightCorner`, `tabGoesFromTheSearchFieldToTheChevron`. RED on the base (`the chevron must live in the address row`;
`menu right 798, button right 711`; Tab did not go from the search to the chevron), GREEN afterwards. Updated as a consequence: `tests/chrome/tst_explorerchrome.cpp` (search 205, end at 1044, `iconSize` 34, 11 buttons on the command bar, the chevron ink ×1.7 over the row background).

## 3. NOT MEASURED / open
* **Windows at 150 %/200 %**: the VM was only captured at 100 %; at those DPRs the check is the same value in logical px (the tests pass at 1.5 and 2).
* **Search clear ✕** (appears only with text) and the **folder tree chevron** on every row: no dedicated VM reference capture (the chevron was measured 0.0 against +0.5 from a single point).
* **Drive icon of the This PC page**: the Windows art (disk with a logo, 33 px high) is different; only the bottom edge coincides (71 × 70). Center alignment not comparable.
* **Tab ✕**: the app's glyph is 12×12 px and Windows' is 9×9 (centers 23.5 × 23.0); it is size, not alignment, and was not changed.
* **"Details" button**: the glyph is now centered in the button as on Windows; if the user still finds it low, what would remain is the position of the plate (6 above/4 below, measured in wave 2), not the glyph.
* The "N items" text (−1.0), the side bar row label (+1.0), the pin (−1.0) and the tab icon (+1.0) stayed at the limit; moving 1 px would break old photometric tests with no measured gain.
