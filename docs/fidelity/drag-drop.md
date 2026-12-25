# Drag and drop (wave 26)

Reference: Windows 11 pt-BR 26H2 (build 26300.9711), 1440x900, 96 DPI, light and dark. Measured on the VM frame by frame: a loop in the guest
(SendInput + BitBlt with CAPTUREBLT) records the region only when it changes, with a Stopwatch timestamp; the real temporal resolution
is ~47–60 ms per frame with the 900x600 region (22–26 ms with 300x200). Everything marked **NOT MEASURED** or **INFERRED** below
is an app choice, not Windows'. The captures stay out of git (`.state/p8/w26-ref/dnd`, MANIFEST with sha256).

Windows pt-BR strings are quoted as measured; the English meaning follows in parentheses where needed.

## Measured (implementable table)

| Item | Measured value |
|---|---|
| Drag image | **100x100 px** card, **opaque #FFFFFF** background (also in the dark theme), large icon (folder/file) centered; hotspot: the pointer sits **50 px from the left and 91 px from the top** of the card (card at x = pointer−50..pointer+49, y = pointer−91..pointer+8) |
| Several items | art of **3 stacked sheets** + count badge: **15x15 px** square `#0074CC`, white digits, centered on the card (42 px from the card's left and top). Same in light and dark. Maximum digits: NOT MEASURED |
| Hint label | box at **pointer+(11, 13)**, height **20 px**, width = text + 33 px; background **#F9F9F9**, 1 px border **#E5E5E5**, corners ≈4 px (the same in light and dark); 12 px glyph 3 px from the left edge, text starts 20 px from the edge (glyph→text 6 px) and ends 7 px from the right edge; Segoe UI 9 pt text, dark color (core `#1B1B1B`; INFERRED solid `#1B1B1B`) |
| Exact texts | `Mover para %1` (Move to %1; arrow → glyph), `Copiar para %1` (Copy to %1; + glyph), `Criar link em %1` (Create link in %1; ↗ arrow glyph), `%1` = folder/drive name (e.g. `dirA`, `Documentos`, `Área de Trabalho`, `W26VOL (V:)`) |
| Label appearance | on the 1st frame after the pointer enters the valid target (≤47 ms) and disappears on the 1st frame after drop/Esc (≤70 ms); **no measurable fade** |
| No label | over empty list space, over the dragged item itself and over the folder itself (folder into itself): no label, the card follows the pointer; over a file (not a folder): no label |
| Red label | over the "Acesso rápido" (Quick access)/Home title with a file: the same label with a ⃠ glyph and **#CC0000** text (`Fixar no Acesso rápido`, Pin to Quick access). The app does NOT implement it (pinning folders by dragging is outside the request) |
| Cursor | the system cursor **stays the plain arrow** the whole time (GetCursorInfo 65539); the signal lives only in the label glyph. In the navigation pane, before the drag, it is the hand (65567); after dropping on the pane 65561 (arrow+hourglass) appears briefly |
| Default action | same drive = **Move**; another drive = **Copy** (measured C:→V:). **Ctrl = Copy**, **Shift = Move**, **Alt = Create link**. Ctrl+Shift = link (INFERRED, the frame was measured but only the text of the other 4 was read) |
| Right button | on drop opens the menu (measured in w8-ref/M-F): `Copiar aqui` (Copy here), **`Mover para cá`** (Move here; bold, default), `Criar atalhos aqui` (Create shortcuts here), separator, `Cancelar` (Cancel); between drives the bold default is `Copiar para cá` (Copy here) (only the label `Copiar para W26VOL (V:)` was measured now, with the left button) |
| Target highlight (list, dark) | folder row: background **#626262** + 1 px border **#60CDFF** (the accent color), same 24 px row as the hover plate (#4D4D4D); on drop/Esc it returns to the hover plate (#4D4D4D) in ≤22 ms |
| Target highlight (list, light) | background **#CCE8FF** + 1 px border **#0078D4** |
| Target highlight (navigation pane, dark) | node: background **#626262** + 1 px border **#60CDFF**, 32 px high, starting at x=10; light: INFERRED same as the list (#CCE8FF / #0078D4) |
| Spring-loaded | only in the **navigation pane**: the node (drive `W26VOL (V:)`) **expanded after ≈1.0 s** of a still pointer (≤1.05 s measured: the change entered the 3005 ms frame, the pointer arrived at 1953 ms). In the list, 5 s over a folder (and 3.5 s over the tab, 6 s over `Windows (C:)` with no visible children) did **not** open the folder or switch tabs |
| Auto-scroll (list, Details) | scrolls down with the pointer at ≥792 px (the list's bottom edge ≈803 px; at 786 it does not scroll): **1 step of 28 px every ≈280 ms** (270–295 ms measured), 1st step 110–480 ms after entering the zone; scrolls up at ≤166 px, 28 px steps, same rhythm. **No acceleration** from 792 to 826 px. Zone width: INFERRED 11 px (DD_DEFSCROLLINSET) |
| Auto-scroll (navigation pane) | steps of **32 px (1 row) every ≈270 ms** (70–140 ms until the 1st), in both directions, no acceleration; 11 px zone INFERRED |
| Drop | card and label disappear in ≤70 ms, **no fly-back animation** or measurable fade; highlight row returns to hover in ≤22 ms; the list updates ≈210 ms later (the moved item disappears at once, without sliding: a single intermediate state in 47 ms) |
| Esc/drop outside | the card disappears in ≤26 ms (Esc) / ≤70 ms (drop), without flying back; nothing is copied/moved |
| Over empty space / the item / the folder itself | nothing happens (no file changed place in tests a4/a5/a6) |
| Tab / breadcrumb | dragging over the tab for 3.5 s: no label and nothing opens (the tab is not a measured drop target); breadcrumb: the card covers the trail and no label appeared: **NOT MEASURED** |
| Folder into itself / descendant | the folder itself: no label and no action (measured); descendant: NOT MEASURED (the app refuses too, for safety) |
| Copy progress | the transfer dialog already measured in other waves; small files (measured here) finish with no visible dialog |

## What Qt/X11 allows and the limit

- `QDrag::setPixmap/setHotSpot` accepts the 100x100 card with the count drawn (device DPR). The card is an opaque pixmap, so
  Wayland does not alter it.
- The label follows the pointer as a frameless top-level window (`Qt::ToolTip | FramelessWindowHint | WindowTransparentForInput`,
  plain-text rendering) positioned on every `QDragMoveEvent` at the destination. On Wayland the compositor decides the drag drawing and a
  client-positioned window may be ignored: there the label may not follow the cursor (documented limit, the card continues).
- The cursor is a plain arrow for all actions (`QDrag::setDragCursor` with the same arrow for Move/Copy/Link) and the forbidden one only for Ignore.

## Safety

Nothing dropped is executed; foreign URIs (`file://host/...`, no scheme, relative) are ignored except `file:///` or an absolute local path without an inconsistent `..`;
the destination is validated (a folder into itself/descendant is refused, with the message `Não é possível mover ou copiar a pasta para dentro dela mesma` (Cannot move or copy the folder into itself) (INFERRED text: it was not measured on Windows));
hostile names go through `explorerSafeText` and the label is plain text. The move/copy decision uses the cached mount table
(`MountTable`) with the **resolved** paths (links followed, never into a remote place) and only with the table **newer than 2 s**;
with no table, with an old table or with a remote destination: **copy** (see “Independent review of wave 26” below).

## How the app reproduces it (pcmanfm/explorerdragdrop.{h,cpp}, view.cpp, explorerstyle_nav.cpp; tests in tests/dnd)

| Part | Implementation |
|---|---|
| Default action | `planDrop()`: same mount = move, another/unknown/remote/non-local destination = copy; Ctrl copy, Shift move, Alt or Ctrl+Shift create link; falls back to Move→Copy→Link according to what the source allows. The mount comes from `CrumbIO::realPlaceOfCached` (canonical path + mount table younger than 2 s; no table / old = copy) |
| Drag image | `DragOverlay`: frameless window, no focus and transparent to input, with the 100x100 card and the label, which follows the pointer (16 ms timer + every drag event). Qt's own image window (`QShapedPixmapWindow`) gets a 1x1 mask. The window takes no input, so it is never a drop target (p18, see “Dropping onto other programs”); the pointer pixel (3x3) also stays outside the shape |
| Label | plain text drawn with `drawText`, name passed through `explorerSafeText`; fixed colors (#F9F9F9/#E5E5E5/#1B1B1B), the same in light and dark (as measured); ink/background contrast ≥ 4.5:1 (tested) |
| Cursor | `QDrag::setDragCursor` with the plain arrow for Move/Copy/Link (the signal is only in the label) |
| Highlight | token `dropFill`/`dropBorder` (list: `paintRowPill`, property `explorerDropRow`; navigation pane: `explorerNavDrop` in the delegate) |
| Spring-loaded | only in the navigation pane: `HoverDwell` 1000 ms expands the node with children |
| Auto-scroll | `AutoScroller`: 11 px zone, 1 row every 270 ms (1st step at 150 ms), no acceleration, in both lists |
| Drop / Esc | nothing animates: label, card and highlight disappear in the same frame (measured: ≤70 ms, no fly-back, no fade); so there is no `QPropertyAnimation` nor a dependency on the animations preference |
| Refusals | folder into itself/descendant (also by **real path**: a link to it or to something inside it): accepts the drag on purpose (only an accepted drag receives the Drop), no label or highlight, and on drop shows the box and does nothing; foreign URL (host ≠ empty/localhost, no scheme, http, `recent:`, unknown scheme, `/`, NUL, query) refuses the entry |
| Trash, network, phone | `trash:///`, `smb:`, `sftp:`, `ftp:`, `mtp:`, `gphoto2:`, `afp:`, `nfs:`, `dav:`, `davs:`, `google-drive:`, `onedrive:` dropped with the left button onto a local folder: **copy** (Shift moves; Alt/link does not apply), **except Trash, which moves** (libfm moves from `trash:///` by design: it copies and only deletes the item after the copy, Explorer's “restore elsewhere”; checked with `gio move trash:///x pasta/` on a private bus: the file arrives and the item disappears from the Trash). The URLs go as they are to the file job (`performUrls`) |
| Right button / others | whatever is not a left-button drag stays on the previous drop menu (`Copiar aqui / Mover aqui / Criar atalhos aqui` (Copy here / Move here / Create shortcuts here)) |

Limits and INFERRED: Wayland does not let the client hide the compositor's drag image (the own card and label appear, but the compositor's image remains); the card thumbnail is the theme icon, not Windows' page thumbnail; the card outline in dark; the `(0,0)` hotspot of the cursor arrows; the width of the auto-scroll zone; the tab and breadcrumb are not targets (not measured on Windows).

## Independent review of wave 26 (w28-fix)

| Finding | What changed |
|---|---|
| DND-1 (high) | `localPathsOf` deduplicated with `QStringList::contains` (O(n²): 50,000 URLs = 35 s per move). Now `classifyDrop()` uses `QSet` (order preserved, linear) and keeps the result **per `QMimeData`** (as long as the URLs are the same): each following `DragMove` only compares the list; `planDrop` decides per **source folder**, not per file. Measured (50,000 URLs of ~60 characters, Debug build under load): 1st analysis ≈ 60–90 ms, then ≈ 8 ms, plan ≈ 20 ms; the test limits each event to 100 ms |
| DND-2 (high) | Refusing everything that was not `file://` broke dragging from Trash / network / phone to a local folder. It is back, with a list of schemes (row “Trash, network, phone” above); `recent:`, `http:`, unknown schemes, `file://outro-host`, relative, NUL and query remain refused. Applies in the list and in the navigation pane |
| DND-3 (medium) | The mount table is valid for **2 s** for deciding (10 s for the rest): older, the drag **copies** and the table is re-read in a short thread (the drag itself renews it: `Session::begin` and every move). Paths are resolved (`realpath` step by step, stopping before the first I/O in a remote place: never network in the GUI) before finding the mount: a destination that is a link to another drive, or a source folder reached through a link, **copies**. The dragged item itself is not examined when it is a mount point (the decision is by the folder it is in) |
| DND-4 (medium) | The “into itself” refusal also looks at the **real paths** (the source is the folder it is in + the name: a dragged link is a leaf); a link to the source folder, or to a subfolder of it, is refused; a link to the folder the source is already in is “already here”. With no new table, only the text applies (no I/O) |
| DND-5 (medium) | Windows **does not confirm** a left-button drop on the navigation pane (measured: label and direct action; the earlier list was from the right-button menu): kept. New test `aPlainLeftDragOnAPlaceReallyMovesCopiesAndLinksTheFiles` really moves, copies and creates links (files in a `QTemporaryDir`, real libfm jobs, waiting for the end); Ctrl+Z of dragging was not verified |

## Dropping onto other programs (X11, p18)

Reported: a file dragged into another program (above all a web browser) and released at once was often not taken; holding it still for a
while usually worked. Measured in a private Xephyr with XTEST (one motion every 8 ms), the real app, a hand-made XDND target and a Flatpak
build of Google Chrome 159. Three separate causes:

| Cause | What was measured | What the app does |
|---|---|---|
| The drag card was a drop target | The card asks for `Qt::WindowTransparentForInput`, but Qt 6.8 re-creates its native window while first showing it and the new one takes input (measured with the Shape extension). The card follows the pointer late, so a moving pointer was over it: the drag left the real target and entered the card (9 enter/leave pairs in one short movement), and a release right after a movement dropped on nothing. Also inside the app | The card's input region is emptied each time it is shown |
| The first answer is "no" | Chrome answers the first `XdndPosition` with "refused" (2-17 ms later) and never sends another answer by itself; a second position sent 2 ms or more after that is accepted. Qt only speaks when the pointer moves: a pointer that came to rest never got the "yes", however long it was held | While a drag of files or text runs, the position is repeated after a "no" (2, 5, 10, 20, 40, 80, 160, 320 ms, then silence until the pointer moves), and once more after a movement Qt did not report because it was waiting for an answer |
| Release before the answer | Qt 6.8 (`QBasicDrag::eventFilter`) cancels unless the last answer it has is "yes" | A release over another program is **held** until that program accepts the final position, then delivered to Qt. Given up after 500 ms when it keeps saying no, after 2 s when it says nothing; at once when the pointer had rested there and every repeat was refused. Esc during the wait still cancels; other keys are swallowed, so a modifier pressed after the release cannot change the action. Closing or hiding the source window ends the wait (with the button still down, it cancels the drag) |

(`pcmanfm/explorerdragrelease.{h,cpp}`.) The guard exists only while such a drag runs: no timer or native event filter otherwise. It covers
every drag of files or text the app starts (all list views, the file dialog, text fields); targets inside the app answer at once and are
never held. Dragging a tab or a bookmark of the navigation pane carries no data another program can take and is left alone.

Tests: `tests/dnd/test_dnd_release.py` (`dnd-release-xephyr`, the real app against `tests/dnd/xdnd_target.py`; skips without a host
display). Not covered: Wayland (the compositor runs the drag), more than one screen, scale factors other than 1.
