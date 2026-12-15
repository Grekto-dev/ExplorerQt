# Mouse behavior in the address bar — Windows × our app

Origin: user request 6 (`.state/agents/p8-user-requests.md`). Two screen recordings, 1920×1032, 30 fps:

| File | Content | Duration | Frames |
|---|---|---|---|
| `Gravação de tela 2026-11-23 185052.mp4` | **Windows** (VM in a window; empty Downloads) | 11.67 s | 350 |
| `Gravação de tela 2026-11-23 185115.mp4` | **our app** (`/home/pedro/Downloads`) | 8.90 s | 267 |

Frames extracted with `ffmpeg -vsync 0` to `.state/p8/video/{win,app}/fNNNN.png` (N = 1…350 / 1…267; **t = (N−1)/30 s**). Contact sheets and magnified crops in `.state/p8/video/sheets/`. All the crops were **seen** (vision), and the values below were confirmed by pixel sampling (frame RGB, no compression beyond the MP4's own).

> Convention: `fN` = frame N; `tX.XX s` = (N−1)/30. "Full hover" = the fill appears in a single frame (no intermediate frame at 30 fps ⇒ transition < 33 ms).

## 0. Limits of what the video allows

* The Windows video **only contains mouse movement and clicks on the chevrons** (3 flyouts). There is **no** click on a segment label, click on the empty area, right button, hover on the left icon, hover on the empty area nor on the chevron between the icon and the first name. All of that is marked **NOT MEASURED** (§6) and goes into the VM measurement list (§7).
* The mouse button state is **not visible** (the recorder does not draw clicks). "Pressed" is **inferred** from the chevron fill (§2.3).
* Video → guest pixel scale: the guest screen occupies x = 170…1749 (1579 px) in the video; taskbar ≈ 50 px in the video (≈ 48 px nominal) ⇒ **≈ 1.0–1.08** (the address bar measures 34–35 px in the video against 32 px in the tokens measured earlier on the VM). All measurements below are in **video px**; for the guest divide by 1.04 ± 0.04. Exact scale: **NOT MEASURED**.
* Only the **dark** theme was recorded. Light theme values: **NOT MEASURED** (the already measured tokens are kept).
* The Windows window background is translucent Mica (it changes hue with the wallpaper): hence the bar background varies from (51,40,37) to (55,38,41) depending on x. Fills below are given as **luminance delta over the local background** (≈ white overlay: delta/204).

## 1. Geometry measured on Windows (video px)

| Item | Value | Evidence |
|---|---|---|
| Bar | x 400…1335, y 100…134 (height ≈ 34–35) | f10, column x=1100 and row y=117 |
| Segment group (label + chevron) | y 104…129 (26 px; 4 px of slack above and below) | f60, diff vs f40 |
| Label box | "Windows (C:)": x 633…741 (109 px); text 643…732 ⇒ **≈ 10 px of slack on each side** | f60 |
| Chevron box | x 742…766 (≈ 25 px) beside the label, no gap between them; glyph centered at x≈754 (≈ 5×8 px) | f60/f76 |
| Following segments | start exactly where the previous chevron ends: "Usuários" 767…845, chevron 845…870; "pedro" 871…930, chevron 930…956; "Downloads" 957…1051 | interval sweep f42–f291 |
| Corner radius | ≈ 4 px (visible in the 3× magnification) | f263–f270 |
| **Last segment (Downloads)** | **no chevron** after it (the folder is empty: "Esta pasta está vazia" (This folder is empty)) | f1, f263–f270 |

## 2. Windows timeline (each row: frame/time → mouse action → result)

### 2.1 Entry and label hover
| Frames / t | Mouse | Visual result |
|---|---|---|
| f1–f43 (0–1.40 s) | outside the bar (f1: hand over "OneDrive" in the side bar; f40: arrow over the "Data de modificação" (Date modified) header) | bar still (mean difference < 0.3 in all frames) |
| f44–f48 (1.43–1.57 s) | rises and the **I-beam (text cursor)** appears at ≈ (740,130), that is, in the **bottom strip of the bar (y 130–134), below the segment box** | no highlight on any segment |
| f49 (1.60 s) | cursor becomes an **arrow** with its tip at ≈ (737,129) (bottom edge of the box) | still no highlight |
| **f50 (1.63 s)** | arrow with its tip at ≈ (736,128), inside the "Windows (C:)" label | highlight appears **at once** (f49 = 0, f50 = full): label 633…741 filled **+13** (≈ 6.4 % white; (51,40,37)→(63,53,52)); the chevron half (742…766) is **not filled**, but gains a **1 px outline** (+11 ≈ 5.4 %) that outlines the **whole group** (y 104 and 129; x 634…766). |
| f50–f72 (1.63–2.37 s) | cursor travels across the label (arrow throughout) | stable state: label filled + group outlined; bar background unchanged (§2.5) |

### 2.2 Passing from the label to the chevron
| Frames | Mouse | Result |
|---|---|---|
| f72 | cursor on the label's right edge | label filled (633…740) |
| **f73 (2.40 s)** | crosses to the chevron | intermediate frame: label only partial (633…666 and 704…740), chevron still unfilled |
| **f74 (2.43 s)** | cursor over the chevron | **the label loses its fill (only outline remains) and the chevron gains a +13 fill** (64,53,50). The group keeps the outline. Swap in ≤ 2 frames (≈ 33–67 ms), no fade. |
| f74–f81 (2.43–2.67 s) | cursor still over the chevron | chevron filled (+13), label outlined only |

The same pattern repeats at "Usuários" (label f118–f141, chevron from f142 (4.70 s)), "pedro" (label f179–f232, chevron from f233 (7.73 s)) and at "Downloads" (f266 (8.83 s), no chevron half).

### 2.3 Pressing the chevron and opening the flyout (3 times)
The chevron fill reveals the button state: hover = +13; **from one frame on the value drops to +7.7 (≈ 3.8 % white)** and stays so until the flyout appears: this is the "pressed" state (the mouse button goes **down** and stays down — "pressed" in WinUI is *weaker* than "hover").

| Chevron | hover | pressed | flyout appears | closes | hover returns |
|---|---|---|---|---|---|
| after "Windows (C:)" | f74 (2.43 s) | **f82 (2.70 s)** (+7.7; 10 frames pressed) | **f92 (3.03 s)** | f106 last open frame; **f107 (3.53 s)** closed | f115 (3.80 s) |
| after "Usuários" | f142 (4.70 s) | f154 (5.10 s) | f156 (5.17 s) (2 frames later) | f167 last; **f168 (5.57 s)** | f174 (5.77 s) |
| after "pedro" | f233 (7.73 s) | f239 (7.93 s) | f245 (8.13 s) (6 frames later) | f253 last; **f254 (8.43 s)** | f263 (8.73 s) |

Conclusions (measured): the pressed → flyout interval varies from 2 to 10 frames (67–333 ms): the flyout opens **on button release (complete click)**, not on press. The flyout opens **within ≤ 1 frame** after the release.

* **While the flyout is open** the chevron is filled with +7.0 (f92–f106) — the same "pressed" look — and the **glyph rotates from ">" to "v"** (clockwise, 90°): f245 still ">" → f246 intermediate → f247 "v" (≈ 2 frames, ≈ 67 ms), third flyout; in the first (f92 open) the glyph is "v" at f94. On closing the glyph returns to ">" in 3 frames (f255 "v", f256–f257 intermediate, f258 ">") in the third flyout.
* **Closing**: in the first and second flyouts the cursor is in **exactly the same position** in the last open frame and the first closed one (f105→f106, f167→f168); no fade nor exit animation (the flyout area goes from mean brightness 52.2 to 28.7 in **one** frame). Probably a **second click on the chevron itself** (toggle), but **the trigger (click on the chevron × click outside × Esc) was NOT observed**.
* **After closing, hover is not reapplied while the mouse is still**: f107–f114 (8 frames = 267 ms) with the cursor still over the chevron and **no fill at all**; only when the cursor moves does hover return (f115). Third flyout: f254–f262 (9 frames) with no fill; returns at f263.

### 2.4 The subfolder flyout (measured in f92–f110, f156–f168, f245–f254)
* **Position**: the flyout's left edge = the left edge of the chevron box (x≈742.7 for the first; it coincides with the start of the chevron); top just below the bar (y≈136, the bar ends at 134 ⇒ gap ≈ 1–2 px). Width **= content** (first: 742…969 = 227 px from the widest item "Arquivos de Programas (x86)"; second: ≈ 100 px for "pedro" / "Público"; third: ≈ 150 px).
* **Style**: opaque dark gray background ≈ (43,43,43) (first stable frame f98), **rounded corners** (≈ 8 px in the magnification), very discreet 1 px border, no icons — **text only** (system font ≈ 14 px), text indent ≈ 15–16 px from the left edge, item pitch **≈ 35 px**.
* **Content**: the **subfolders of the segment's folder**, in alphabetical order ignoring case, **including dot folders** (`.local`, `.windows-mcp`; on Windows the dot is NOT the hidden marker, the attribute is; see §9.2): after "Windows (C:)" → `Arquivos de Programas, Arquivos de Programas (x86), inetpub, OEM, PerfLogs, tmpdrag, Usuários, Windows`; after "Usuários" → `pedro, Público`; after "pedro" → `.local, .windows-mcp, Área de Trabalho, Contatos, Documentos, Downloads, Favorites, Imagens, Jogos Salvos, Links, …` (continues; the visible list has **at most 10 items** (f250: 10 rows, the tenth cut off) — scrolling/form of scrolling **NOT MEASURED**). The item of the next folder of the path (e.g. "Usuários" in the first flyout) is **not highlighted** in the frames (cursor outside the flyout).
* **Entry animation** (f92–f97): the flyout appears already in its final rectangle and the **content slides from top to bottom**, clipped by the top edge: 6 frames (≈ 170–200 ms) to the final position (the mean brightness of the area rises from 48.7 at f92 to 52.2 at f97 and stabilizes). Second flyout: f156→f160 (5 frames). The exact curve: **NOT MEASURED**.
* Item hover, item click, keyboard in the flyout, scrolling: **NOT MEASURED** (the cursor never entered the flyout).

### 2.5 Bar background, cursor, tooltip
* **Constant bar background**: sample at (1100,105) = (55,38,41) and at (500,130) = (50,41,37) identical in all frames f1–f340, including with the cursor over segments/chevrons from f50 to f290. **The bar does NOT lighten when the pointer is over a segment.** Hover over the empty area of the bar: **NOT MEASURED** (the cursor was never there).
* **Cursor**: **arrow** over labels and chevrons (f50–f290); **I-beam** in the strip of the bar that belongs to no segment (f44–f48, y≈130, 4 px below the segment box). No hand anywhere on the bar. I-beam on the empty area to the right: **NOT MEASURED** (but it is the same kind of surface).
* **Tooltip**: **none** appeared in the region (sweep of the difference below the bar over the 350 frames: only the pointer changes). There is a cursor practically still over "pedro" for ≈ 0.7 s (f212–f234, constant count of changed pixels) and over the other labels 0.6–0.8 s without a tooltip. Tooltip of the left icon: **NOT MEASURED**.
* Exit: hover of the last group disappears at **f291 (9.67 s)** at once (cursor leaves the bar). No "fade".

## 3. Timeline of our app (video 185115)

| Frames / t | Mouse | Result |
|---|---|---|
| f1–f22 (0–0.70 s) | outside the bar | bar at rest (39,44,52) |
| **f23 (0.73 s)** | cursor enters the bar (arrow, over "home") | **the whole bar becomes (55,55,55) in one frame** (x 202…1646) and the "home" segment gains a **(58,58,58) = +3** box (x 249…316 = 68 px: **label + chevron in the same box**, no outline, no separate half) |
| f23–f173 | cursor travels across home / pedro / Downloads, including over the chevron | **the bar stays light** throughout; the highlight is always the single segment box: home 249…316, pedro 317…385, Downloads 386…482 (including the final chevron). There is no separate state for the chevron |
| **f54–f55 (1.77–1.80 s)** | click on the **chevron** of "home" | segment box rises to **(64,64,64) = +9 (stronger than hover)**; **f57 (1.87 s)**: the list changes to `/home` (40 030 px changed in the list area) — **clicking the chevron navigates to the folder** |
| f74 (2.43 s) | cursor moves to "pedro" | highlight moves to "pedro" (317…385) |
| f80–f82 (2.63–2.70 s) | click on "pedro" | pressed +9; **f84 (2.77 s)** navigates to `/home/pedro`; the bar **keeps showing "pedro > Downloads >"** (the segment ahead is retained, "pedro" becomes the active one) |
| f107–f109, f119–f120, f124–f125 | 3 clicks on the chevron of "pedro" (already active) | pressed +9 for 2–3 frames; nothing happens |
| f132–f170 | cursor over "Downloads" and the final chevron | box 386…482 (+3); final chevron **exists** (the folder has subfolders) |
| **f174 (5.77 s)** | cursor leaves through the edge | bar returns to (39,44,52) in one frame |
| f202–f204 (6.70–6.77 s), f227–f238 (7.53–7.90 s), f250–f254 (8.30–8.43 s) | cursor crosses the bottom edge of the bar at x≈900 (empty area) | whole bar (55,55,55) while the pointer is inside; **the cursor remains an arrow** (f204) |
| transitions | — | all one frame (hover, pressed and bar tint) |
| tooltip | — | none in the video |

## 4. Behavioral differences (Windows × our app)

| # | Windows | Our app (before) | Evidence |
|---|---|---|---|
| D1 | Each segment is a **split group**: label box + chevron box (25 px). Hover fills **only the half under the cursor** (+13) and **outlines the whole group** with 1 px (+11) | Single box (label + chevron) with +3 (≈ 1.5 %) and no outline | W f50, f60, f76, f78; A f30, f88 |
| D2 | **Pressed is weaker than hover** (+7.7 against +13) | Pressed **stronger** (+9 against +3) | W f82; A f54, f80 |
| D3 | **Clicking the chevron opens a flyout** with that folder's subfolders (the click navigates only on the label) | Clicking the chevron **navigates** to the segment (it is only ink in the button's fill) | W f82→f92; A f54→f57 |
| D4 | The flyout exists: text without icons, 8 px corners, aligned to the chevron, width = content, ≤ 10 visible rows, pitch ≈ 35 px, slides from top to bottom in 5–6 frames, closes in 1 frame without animation | Does not exist | W f92–f106 |
| D5 | The chevron glyph **rotates 90°** (">" → "v") in ≈ 2 frames while the flyout is open; returns in ≈ 3 | Static glyph | W f245–f258 |
| D6 | **The bar does not change color** when the pointer passes over segments/chevrons | The whole bar goes from (39,44,52) to (55,55,55) as soon as the pointer enters, **including over segments** | W f1–f340 (constant); A f23, f174 |
| D7 | **I-beam** cursor outside the segments; arrow over labels and chevrons | Arrow over the whole bar | W f44–f48 × f50+; A f204 |
| D8 | After the flyout closes, **hover only returns when the mouse moves** (8–9 frames without a fill with the cursor still) | (no flyout) | W f107–f115, f254–f263 |
| D9 | The **last** segment has no chevron when the folder is empty (empty Downloads, f1) — hypothesis: the chevron only appears if there are subfolders | Chevron always after the last segment | W f1; A f1 |
| D10 | Geometry: group 26 px high (4 px slack above/below), label with ≈ 10 px of slack, chevron 25 px | Box 28 px with 2 px margin, 8 px on the left and 20 px on the right (16 px chevron inside the padding) | W f60; A f88 |
| D11 | A click on an earlier crumb navigates and **keeps the segments ahead** ("pedro > Downloads >" after clicking "pedro", f57–f84; "pedro" becomes the active one). Every other way of getting to an ancestor shows only the current path | libfm kept the segments ahead for **every** navigation to an ancestor (Back, Up, a typed path), so the bar went on naming the folder that had been left. **Owner's choice, differs from Windows:** the app drops them for every navigation, a click on an earlier crumb included (§9, D11) | W f57–f84; A f57–f84 |
| = | Hover turns on and off in ≤ 1 frame, no fade | same — **no difference** | W f50, f291; A f23, f174 |
| = | No tooltip on the segments | no tooltip in the video — **no measured difference** | W f1–f350 |

## 5. What the code did (before)
`Fm::PathBar` (libfm-qt, pinned `4294f29`, via overlay) = `QScrollArea` with one `PathButton` (checkable `QToolButton`) per segment. `PathBar::mousePressEvent` opens the editor (`PathEdit`) on **press** anywhere that is not a button; the editor closes on `editingFinished` (Enter or focus loss); **Esc does nothing**. `pcmanfm/explorerchrome.cpp` (`explorerPolishAddress`, `BreadcrumbSeparators`) paints the chevron over the button's right fill (16 px of 20 px of padding) and the QSS `QWidget#explorerAddress:hover` lightens the whole bar.

## 6. NOT MEASURED (the video does not allow a conclusion)
1. Click on a segment **label** (does it navigate? when — press or release? what happens to the segments ahead? does it update the list?).
2. Click on the **empty area** (does it become a text field? does the full path come selected? press or release?), appearance of the field, Esc/Enter/focus-loss behavior, autocomplete.
3. **Right button** on a segment, chevron and empty area (menu and items).
4. Hover on the **icon** at the left, on the **chevron** between the icon and the first name, and on the **empty area** (highlight, cursor, tooltip).
5. Hover/click on a flyout **item**, keyboard (↑ ↓ Enter Esc), scrolling when there are more than 10 items, what closes the flyout (second click on the chevron × click outside × Esc), is the current folder's item highlighted?
6. **Light** theme: hover/pressed/outline and flyout colors.
7. Exact video→guest scale (to convert px); logical px sizes of font, radii and flyout pitch.
8. Chevron of the **last** segment in a folder **with** subfolders (hypothesis D9).
9. Exact curves and durations of the animations (flyout, chevron rotation) — only 30 fps available.
10. RTL mode, keyboard focus on the segments, tooltip of the icon.

## 7. Measurements needed on the VM (the VM's single operator = another agent; **this analysis did not use the VM**)
Record at 60 fps (or capture frame by frame) the bar with the pointer **still** on each target and with slow clicks:
1. Hover over icon, icon-chevron, empty area (target and bar tint), each half of a segment — exact RGB colors in dark **and** light theme.
2. Click on the label (press × release), double click, click on the current segment, click on the parent segment (do the segments ahead remain?).
3. Click on the empty area: field appearance, selection, Esc, Enter, click outside, Tab; where the cursor sits; whether the click is on press or release.
4. Right button on segment / chevron / empty.
5. Flyout: item hover/selection, scrolling (wheel, arrows), keyboard (does ↓ open?), second click on the chevron, click outside, Esc; current folder's item; ordering with accents and numbers; hidden and system folders; folder without subfolders (chevron present? empty flyout?).
6. Sizes in guest px (DPI 100 %): bar height, group, slack, chevron width, glyph size, radius, pitch and padding of the flyout, shadow.
7. Exact duration of the flyout animation and the chevron rotation (60 fps).

## 8. Adopted behavior specification (derived from the video)
Dark theme: measured values; light theme: **NOT MEASURED** ⇒ the same roles with the tokens already measured (`segHover`, `navPressed`) and the outline derived from `segHover`.

1. Each segment = **label** (9 px of slack on each side) + **chevron box** (24 px; 5×8 glyph centered). Pointer over the label: fills the label (hover) and outlines the group; over the chevron: fills the chevron and outlines the group.
2. Hover = white 6.4 % (dark); 1 px outline = white 5.4 %; pressed = white 3.8 %; radius 4 px; height = bar − 8 px; no fade.
3. **Click on the chevron (release inside the chevron)** opens the segment's subfolder flyout; it **does not navigate**, does not open the editor. A second click on the chevron (flyout open) closes it. A flyout item navigates to the subfolder. Esc/click outside close.
4. Flyout: no icons, aligned to the left of the chevron, immediately below the bar, width = content, ≤ 10 visible rows (scrolls), alphabetical order ignoring case and with natural numbers, **includes hidden folders**, slides from top to bottom (≈ 170 ms), closes without animation. The glyph rotates 90° (≈ 70 ms) while open.
5. After closing the flyout, hover **only reappears when the mouse moves**.
6. The bar **does not lighten** with the pointer over segments/chevrons; over the empty area it **keeps** the current highlight (NOT MEASURED).
7. Cursor: arrow over labels and chevrons; I-beam on the other areas of the bar (including empty).
8. Last segment: chevron only if the folder has subfolders (hypothesis D9; local ones). A remote folder (FUSE such as rclone/sshfs, gvfs, NFS/CIFS, a GIO location such as `smb://`) keeps the separator, is never probed, and its chevron lists its subfolders on demand like every other crumb (owner's request; not measured on Windows).
9. Empty area (click): opens the text field with the full path selected; **Esc cancels and restores the breadcrumb**, Enter navigates, focus loss restores (behavior already expected from Explorer; **not measured** in the video, covered by tests).
10. No tooltip on the text segments.

## 9. Implementation (`pcmanfm/explorerbreadcrumb.{h,cpp}`, wired by `explorerPolishAddress` in `explorerchrome.cpp`)
`Fm::PathBar` (libfm-qt) was not changed: the `BreadcrumbBehavior` layer observes the `PathButton`s of the `QScrollArea` through an *event filter* and paints the states on the `explorerAddressWatcher` overlay (which already painted the chevrons).

| Item | State | Where / test (`tests/chrome/tst_addressbar.cpp`, CTest `explorer-addressbar`) |
|---|---|---|
| D1 split hover label/chevron + group outline | **closed** (dark: measured values; light: derived, NOT MEASURED) | `paintSegment`; `hoverFillsTheLabelHalf…Dark`, `hoverOverTheChevronFills…Dark`, `…Light` |
| D2 pressed weaker than hover | **closed** | `pressedIsWeakerThanHoverDark` |
| D3 chevron opens the flyout on *release*, without navigating or opening the editor | **closed** | `chevronOpensTheFlyoutOnRelease…`, `labelClickStillNavigates…` |
| D4 flyout, **measured**: text only, ≈ 8 px radius, ≤ 10 visible rows, aligned to the chevron, alphabetical order ignoring case and with `Área` next to `A`, slides in ≈ 170 ms, closes without animation, the glyph rotates | **closed** (width ≈ content; pitch 34 logical px) | `CrumbFlyout`; `flyoutListsTheSubfolders…`, `flyoutIsAnchoredToTheChevronBoxAndCapsAtTenRows`, `flyoutIsWideEnough…` |
| D4b flyout, **HYPOTHESIS (the cursor never entered the flyout; none of this was measured)**: close trigger (Esc, click outside, 2nd click on the chevron), hover/highlight and click on the item that navigates, scrolling (1 row = 1 notch, touchpad pixels), natural **numeric** order (`2` before `10`), keyboard (↑↓ Home End PgUp PgDn Enter Space), Alt+↓ on the segment opens | **closed as a hypothesis** (implemented and tested, with no Windows evidence) | `escapeClosesTheFlyout`, `clickingAFlyoutItem…`, `keysMoveByRowsAndPagesAndEnterOpens`, `altDownOnAFocusedCrumbOpensTheFlyout`, `wheelUsesPixelDeltas…` (`tst_addressbar_flyout`) |
| D4c dot folders in the flyout | **DEVIATION / UNDECIDED** — §9.2 | `explorerbreadcrumb.cpp` (`fillFlyout`), `flyoutListsTheSubfolders…` |
| D5 glyph rotates 90° (70 ms) while open and returns (100 ms) | **closed** | `chevronGlyphTurnsWhileTheFlyoutIsOpen` |
| D6 the bar does not lighten over segments; it lightens only over its own area | **closed** (the empty area keeps the old highlight: NOT MEASURED) | property `explorerBarHot`; `theBarDoesNotTint…` |
| D7 cursor: I-beam outside the segments, arrow over them | **closed** | `cursorIsAnIBeamOutside…` |
| D8 hover only returns after the mouse moves | **closed** | `secondChevronClickClosesAndHoverReturnsOnlyAfterMouseMoves` |
| D9 last segment without a chevron if the folder has no subfolders | **closed as a hypothesis** (local only; remote ones keep the separator, are never probed, and their chevron opens the flyout on demand — owner's request, see "Remote folders" below) | `lastCrumbHasAChevronOnlyWhenTheFolderHasSubfolders`, `gvfsLikePathsOpenTheirFlyoutAndAreNeverProbed`, `localFoldersKeepTheirFlyoutAndTheLastCrumbRule` (`tst_addressbar_flyout`) |
| D10 geometry: group 24 of 32 px, label 9 px of slack, chevron 24 px | **closed** (video→guest scale NOT MEASURED) | QSS `#explorerAddress QToolButton` |
| D11 segments ahead after a click on an earlier crumb | **owner's choice, differs from Windows** (Windows keeps the crumbs ahead after a click on an earlier crumb, f84; the owner asked for the bar to end at the clicked folder): every navigation (a click or Space on a crumb, Back, Forward, Up, typed path, ...) shows only the current path, and the bar changes in the event-loop turn after the click, before the folder's listing ends | `clickingAnEarlierCrumbDropsTheLaterCrumbs` (mouse and Space, then Up), `theBarFollowsACrumbClickBeforeTheFolderIsListed`, `backAndForthKeepsTheAddressBarCurrent` (Enter/double click x Alt+Left/Back/Alt+Up/Up button, then Alt+Right/Forward), `backTwoLevelsLeavesOnlyTheCurrentPath`, `typedAncestorPathLeavesNoLaterCrumbs`, `aProgrammaticChdirToAnAncestorLeavesNoLaterCrumbs`, `clickingACrumbThenBackLeavesOnlyTheCurrentPath`; `breadcrumbEndScrollerOnlyAppearsWhenItCanScroll`, `breadcrumbTabRevealsClippedTarget` |
| Click on the empty area → text field with the full path selected; Esc cancels (without clearing the search filter); Enter navigates; focus loss restores | **closed as expected from Explorer** (NOT MEASURED in the video) — `PathBar::openEditor` already did it; Esc was what was missing | `emptyAreaOpensTheEditor…`, `escapeCancelsEditing…`, `escapeInTheEditorLeavesTheSearchFilterAlone`, `enterNavigates…`, `losingFocusRestores…` |
| Right button, hover on the icon/icon's chevron, hover/keyboard in the flyout, light theme, curves | **open** — §6/§7 | — |

Captures (private Xephyr :93; in each comparison the left column was the Windows frame and the right one our app in the same state). Reference capture of the Windows interface: not distributed with the repository (third-party material).

RED→GREEN verification (`tests/chrome/tst_addressbar.cpp`, 24 tests, `EXPLORER_ICON_SET=fluent`, offscreen): before the implementation — 15 of 23 tests failed (hover, pressed, tint, cursor, flyout, glyph, last segment's chevron, Esc vs search filter); after — 24/24. The 6 editing tests that already passed (click on the empty area, Esc cancels, Enter navigates, focus loss) stay as a regression guard; Esc only passed because the global window shortcut cleared the search and moved the focus (test `escapeInTheEditorLeavesTheSearchFilterAlone` was red). CTest serial -j2 without the heavy ones on both builds: `clean` 57/57, `fluent` 39/39 (the base `fluent` had 38).

### 9.1 Independent review (phase 8, p8-fix-addr): I/O off the GUI thread, accessibility, keyboard
Review findings, verified at HEAD `4a1d815` and fixed in `explorerbreadcrumb.{h,cpp}` (tests: `tests/chrome/tst_addressbar_flyout.cpp`, CTest `explorer-addressbar-flyout`; `tst_addressbar` keeps passing).

| Finding | State | How / test |
|---|---|---|
| `entryList` + `std::sort` + `horizontalAdvance` of all names on the GUI thread (it froze with tens of thousands of subfolders) | **closed** | `CrumbIO::scan` runs on its own thread per request (up to 8 at a time, the rest wait in a queue; detached threads, so that an `opendir` stuck on a hung mount does not hold up exit); the GUI only installs the result. The sort key is computed **once per name** (`foldKey`: NFD, no marks, case folded); `compareKeys` compares the keys (hand-written natural order, no ICU). Flyout width measured only on the 48 longest names by character count. Painting only the visible rows. `twentyThousandFoldersNeverFreezeTheGui`, `scanSortsTwentyThousandFoldersQuickly` |
| `hasSubfolder` with `QDirIterator` reading the whole directory, synchronous, and `stat()` on every layout | **closed** | asynchronous probe (`requestProbe`, `scan(probeOnly)` stops at the 1st visible subdirectory), answer stored by (path, mtime) and revalidated at most every 3 s; until the answer arrives the last segment has **no chevron** |
| `isNative()` true for FUSE/gvfs/sshfs/nfs (freezes on a hung mount) | **closed** | `isRemoteMount` reads `/proc/self/mountinfo` (the longest mount point decides; `fuse*` except `fuseblk`, nfs, cifs, 9p, autofs…; a path with `/gvfs/` is enough). Read on a thread when the behavior is created and every 10 s in a worker; **the GUI never reads `/proc` nor touches the folder**. Remote: separator without a probe; the flyout lists on demand on a worker (see "Remote folders" below). `remoteMountsAreRecognisedFromTheMountTable`, `gvfsLikePathsOpenTheirFlyoutAndAreNeverProbed` |
| Mount stuck behind a link (the path text does not reveal it) | **closed** | a worker that does not respond in 6 s **counted from when the scan starts** (the queue does not count) is abandoned: the request receives "A pasta não respondeu (tempo esgotado)" (The folder did not respond (timed out)) and the **place** is marked: the mount point it was in (never "/") and the paths it touched; anything below fails at once, so descending 5 levels in a stuck mount spends **1** worker, and the other folders keep being served; **the mount point is only marked when the worker hung before the folder opened** (link resolution, `stat`, `opendir`): a folder that opened and takes long to list its entries marks only its own path, not the whole mount (a `/home` on its own partition does not lose the other folders). Ceiling of **32** lost workers: above it only what the mount table proves local (and that is not in a marked place) is served; the rest answers "did not respond" at once, without a new thread (`theCeilingOnLostWorkersAppliesWithAMountTableToo`; also without a table). The link is resolved component by component (before touching a remote mount from the table, no IO). When the worker returns the place is released (`aSlowListingOnAMountMarksTheFolderNotTheMountAndIsClearedWhenItReturns`) and the valid result (slow folder, not stuck; **never the partial one of a cancelled request**: `aCancelledScanThatComesBackLateIsNeitherShownNorCached`) appears in the flyout that is still open on that folder, enters the cache and gives the last breadcrumb its chevron back. `aHealthyFolderIsServedWhileSeveralPlacesAreStuck`, `goingFiveLevelsDeepInAStuckMountSpendsOneWorker`, `aQueuedRequestIsNotAStuckWorker`, `aSlowButHealthyFolderShowsItsLateResult`. **Wave 17 (robustness):** the same folder is read by **one** worker at a time and a mount point (other than "/") by at most **2** (`kMaxScansPerMount`): asking again and again for a dead folder (open the flyout, Esc, open…) or many folders of a dead mount does not take all the slots; the requests that wait are dismissed if cancelled and answer "did not respond" at the moment the place is marked (`askingAgainForAHungFolderSpendsOneWorkerNotEverySlot`, `aDeadMountTakesAtMostItsShareOfTheSlots`). A worker that returns after the application is gone delivers to the GUI's context object (created on the GUI, never destroyed), not to `qApp` (`aWorkerThatReturnsAfterTheApplicationIsGoneIsHarmless`; in Qt 6.8.3 a null context was ignored without error, the change is hardening) |
| No placeholder, no cache | **closed** | the flyout opens at once with "Carregando…" (Loading…) (not selectable, `busy` for assistive technology); LRU cache by path with mtime (24 entries / 200 000 names): reopening shows the list at once and the worker only revalidates (`unchanged`). `flyoutShowsLoadingThenTheListAndTheSecondOpenIsCached` |
| No item ceiling | **closed, truncation declared** | the worker stops at 100 000 folders and the flyout ends with the line "Mais pastas não listadas (limite de N)" (More folders not listed (limit of N)); scrolling is virtual (only the visible rows are painted). `aListCutAtTheLimitSaysSo` |
| Cancellation on close/navigate | **closed** | generation + `QFuture::cancel` (the worker checks between entries); navigating the bar, hiding the bar (tab switch) or destroying it closes the flyout; a late answer is ignored. `closingWhileLoading…`, `navigatingWhileLoading…`, `switchingTabs…`, `closingTheWindowWhileLoadingIsSafe` |
| Unreadable directory, symlink, non-UTF-8 name | **closed** | unreadable → "Não foi possível abrir a pasta" (Could not open the folder); a link to a folder counts as a folder (a link to a file/broken one does not); navigation uses the name's **bytes** (`Fm::FilePath::child(raw)`), the displayed text uses U+FFFD. `anUnreadableFolderSaysSoInsteadOfHanging`, `scanListsFoldersLinksAndRawNames`, `aFolderWhoseNameIsNotUtf8IsOpenedByItsBytes` |
| Wheel: `angleDelta().y()==0` counted as "scroll down" | **closed** | vertical delta 0 does nothing; the touchpad's `pixelDelta` moves in pixels; one notch (120) = 1 row. `wheelUsesPixelDeltasAndIgnoresAZeroVerticalDelta` |
| Accessibility | **closed** | `QAccessible::List` (name "Subpastas de X" (Subfolders of X), `busy` while loading) with virtual `ListItem` children (name, global rectangle, `focused`/`selected`, `press` action), `Focus` event when moving the current row, `PopupMenuStart/End`. `theFlyoutIsAListOfListItemsForAssistiveTechnology` (**no real screen reader**: only Qt's accessibility tree) |
| Keyboard | **closed as a hypothesis** | ↑↓ Home End PgUp PgDn move the row, Enter/Space open, Esc closes; **Alt+↓** on a segment with a chevron opens the flyout with the 1st row current. `keysMoveByRowsAndPagesAndEnterOpens`, `altDownOnAFocusedCrumbOpensTheFlyout` |

Measurement in this environment (offscreen, `tst_addressbar_flyout`, 20 000 folders): the click on the chevron returns without waiting for the read and the event loop does not stop; the test limit is 300 ms for the click, 400 ms of maximum loop interval and 400 ms to paint the flyout.
Captures in the real app (private Xephyr + Muffin): `address-bar-behavior/flyout-real-app-natural-order.png` and `flyout-real-app-20k-folders.png` (opening, list of 20 000, scrolling by wheel, End).

### 9.1b Remote folders (owner's request, phase 15)
Reported: on `/mnt/google-drive` (rclone, `fuse.rclone`) only the chevron after `mnt` (a local folder) opened its flyout; the chevrons after `google-drive` and `Em Cheio` did nothing. Cause (code): the rule of §9.1 above, "remote: separator without a flyout" — `refresh()` set `explorerChevronActive` only for local crumbs (so the click on the chevron was a label zone), `toggleFlyout()` returned for a remote folder, and `CrumbIO::scan()` answered `remote` without reading. Now:

| Item | How / test (`tst_addressbar_flyout`) |
|---|---|
| The chevron of a folder of a remote / user-space mount (FUSE such as rclone, sshfs, gvfs-fuse; NFS, CIFS...) and of a GIO location (`smb://`, `sftp://`, `ftp://`, `dav://`, `afp://`, `nfs://`, `mtp://`, `gphoto2://`, `google-drive://`…; `CrumbIO::isListableRemoteUri`) opens the flyout. The virtual places (Recycle Bin, This PC, Network, Recent…) still have none | `theChevronsOfAFuseMountOpenTheirSubFolders` (a folder that the mount table calls `fuse.rclone`), `gvfsLikePathsOpenTheirFlyoutAndAreNeverProbed`, `gioLocationsAreListedOnTheWorker` (the GIO branch through `file://`: the same `GFile` calls a gvfs backend gets) |
| The listing runs only on the worker of §9.1 (watchdog of 6 s, at most 2 scans per mount point; a GIO location's place is its `scheme://host`); the GUI decides from the cached mount table only (no `stat` on the GUI thread). Links inside a remote mount are left to the kernel (no `lstat` per component on the server) | `aLinkToARemoteMountIsListedOnTheWorkerAndSaysItIsRemote` |
| The flyout opens at once with "Carregando…" (Loading…) — the placeholder of local folders; Windows' own wait on a slow folder was never measured — and fills when the list arrives | `aSlowRemoteFolderShowsLoadingAtOnceThenFills` (700 ms listing: flyout in < 50 ms, worst 16 ms-timer gap < 200 ms) |
| A mount that does not answer: "A pasta não respondeu (tempo esgotado)" (The folder did not respond (timed out)), as for a hung local folder | `aRemoteFolderThatDoesNotAnswerSaysSo` |
| Closing the flyout cancels the read (the worker checks between entries); nothing partial is shown or cached; the worker thread ends | `closingARemoteFlyoutWhileLoadingLeavesNoThreadBehind` (thread count of the process back to its value) |
| Dot folders follow "Show hidden" as in the local flyout | `theChevronsOfAFuseMountOpenTheirSubFolders` |
| Cache: the list of a remote folder is shown at once on reopening; its mtime is trusted for 30 s only (a FUSE/gvfs server may keep a folder's mtime while the other side changes), then the worker reads it again | `kRemoteTrustMs` in `explorerbreadcrumb.cpp` (not covered by a test) |
| The last crumb of a remote folder keeps the separator (D9) and is never probed; its chevron lists on demand (when the folder has no subfolders the flyout closes as soon as the empty list arrives) | `gvfsLikePathsOpenTheirFlyoutAndAreNeverProbed` |

The Open / Save dialog uses the same bar: its flyout lists a remote folder too, but the dialog itself still refuses to enter remote folders (phase 1, `file-dialog-parts.md`). NOT TESTED against a real rclone/sshfs/smb server in an automated test (the tests simulate the mount through the mount table and a slow/hung folder through the worker hooks).

### 9.2 Dot folders in the flyout — **UNDECIDED** (deviation kept)
* **Evidence (frames `.state/p8/video/win`, f250, flyout after "pedro")**: the list is `.local, .windows-mcp, Área de Trabalho, Contatos, Documentos, Downloads, Favorites, Imagens, Jogos Salvos, Links, …`. That is, the folders **with a dot appear**, and **`AppData` (which every profile has and which on Windows is hidden by the ATTRIBUTE) does not appear** between `.windows-mcp` and `Área de Trabalho`, where the ordering would place it. Inference (not measured directly: the VM's "Mostrar itens ocultos" (Show hidden items) option was not recorded): the Windows flyout respects the *hidden* attribute, and on Windows a dot in the name is **not** hidden.
* **What this does not decide**: on Linux the equivalent of "hidden" is the dot (and `.hidden`), so the Windows rule ("lists what does not have the attribute") mapped to Linux gives "does not list dot folders", and the literal rule of the measurement ("lists dot folders") gives the opposite. Without a frame with "Show hidden" on/off, neither mapping is supported by the evidence.
* **Implementation kept**: dot folders only enter when **"show hidden"** is on (`showHidden()`); the specification §8.4 ("includes hidden folders") and the literal measurement diverge from this. It is a **declared deviation**, not fidelity. To decide: record the flyout with the VM at "Show hidden" off/on and one folder with the hidden attribute and another with a dot without the attribute.

## Start of the bar (wave 23)
The first crumb of the Home and This PC pages (icon, own chevron, name), the places flyout, the edit field and the VM measurements are in `address-bar-start.md`.
