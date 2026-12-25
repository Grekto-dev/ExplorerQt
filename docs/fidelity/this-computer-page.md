# "Este Computador" (This PC) page — Windows 11 × implementation

User request (phase 8, item 4): "the 'this computer' page is completely different" (`.state/p8/user/4-this-computer.png`).
Reference: `.state/p8/ref/REPORT.md` §4 and §3.3 (scenes `pcbg`, `pc-c`, `pc-cd`, `pc-net`), frames `.state/p8/ref/full/pc-page-{dark,light}-*.png`
(Windows 11 VM 1440×900, pt-BR, 100%, captures only — the VM was not used in this round).
Code: `pcmanfm/explorercomputerpage.{h,cpp}` (widget), `pcmanfm/explorercomputersource.cpp` (GIO source), minimal integration in
`tabpage.{h,cpp}` and `mainwindow.cpp`. Tests: `tests/computer/tst_computer.cpp` (`explorer-computer*`). Captures: `docs/fidelity/this-computer-page/`.

## What changed

Before: `computer:///` opened libfm's `Fm::FolderView` (large icons of "Sistema de arquivos" (File system), volumes, shortcuts; no groups and no usage bar).
Now: `TabPage::chdir(computer:///)` does not create an `Fm::Folder`; the `folderView_` stays hidden and a dedicated `ExplorerComputerPage`
(`QAbstractScrollArea`, no `QFileSystemModel`) occupies the tab. For the rest of the app the tab still has `path() == computer:///`
(sidebar, address bar, history, back/forward, refresh, search, tabs, "new tab/window").

Data source: `ExplorerComputerSource` (replaceable interface). Production = `ExplorerGioComputerSource`: `GVolumeMonitor`
(volume/mount/drive added/removed/changed, 150 ms debounce), `/proc/self/mountinfo` to separate network from local disk (same rule as the
sidebar), capacity through `g_file_query_filesystem_info_async` (never blocks the GUI). **It does not mount, unmount or eject anything by itself**:
`open()` is only called on the user's double click/Enter/Open and uses `Fm::MountOperation` (the same path as libfm, with a password dialog).
The tests use a simulated source; none depends on the host's hardware.

## Measurements (physical px at 100%, tolerance ±1) — what the test checks

| Element | Windows (frame) | Implementation | Test |
|---|---|---|---|
| Group header | height 27 (y142..168), hover covers the whole row | `kHeaderHeight=27`, hover `(77,77,77)` / light `(229,243,255)` | `groupsAndTilesSit…`, `hoverAndSelectionPixelsDark` |
| Chevron | 11×6 at (+6,+10) from the header, `(161,161,161)` | same | `darkPixelsMatchTheFrames` |
| Header text | x+22, 15 px, 155 px wide ("Dispositivos e unidades", Devices and drives), light `(30,50,135)` | same (Selawik 15 px) | same, `lightPixelsMatchTheFrames` |
| Tile ("Blocos", Tiles) | **250×52** (hover x182..431, y170..221), X pitch 254 (CD at x436), 1 px between header and tile, 3 px from the tile to the next header. **Erratum**: `.state/p8/ref/REPORT.md` §4.2 says 248×52 (x182–429): that is the ink of the selection/of the first measurement; the hover fill goes to x431 (measured by script in `pc-page-dark-hover-c.png`: contiguous (77,77,77) from x=182 to x=431 on rows y=172 and y=219 = 250 px; y170..221 = 52 rows) and that is what `kTileW=250` and the tests use. The REPORT (outside Git) was corrected with the same note. | `kTileW/H`, `kPitchX` | `groupsAndTilesSit…`, `metricsAreTheMeasuredOnes` |
| Icon | 48×48 at (+3,+2) | same | geometry |
| Text | origin +56; base name 14, label 29, space 45; name only base 21 | `kBase*` | ink of the name/space ±1 |
| Usage bar | 189×13 at (+56,+19), border `(188,188,188)`, track `(230,230,230)`, fill `(0,112,203)`, no rounded corners | `drawBar` | `darkPixelsMatchTheFrames` (x of the 1st/last fill px, track, borders), `lightPixelsMatchTheFrames`, `contentModeShowsTheBar…` |
| Hover | fill `(77,77,77)` / light `(229,243,255)`, no border | same | `hoverAndSelectionPixelsDark`, `lightPixels…` |
| Selection | fill `(80,80,80)` + 1 px border `(195,195,195)`; light `(204,232,255)` + border `(0,0,0)`; selected+hover = selected | same | same |
| Focus without selection | 1 px white/black rectangle, no fill (focus only exists after a tile becomes the "current" one) | same | `focusWithoutSelectionIsAOnePixelRing` |
| Secondary text | `(222,222,222)` dark, `(109,109,109)` light | same | `darkSecondaryTextIs222`, `lightPixels…` |
| Background | `(25,25,25)` / `(255,255,255)` | same | pixels |
| "N itens" (N items) | the app's status bar (`explorerStatusTotalText`) | `TabPage::updateComputerStatus` | `searchBoxFiltersTheTiles…`, `clickCtrlShift…` |

Space text (`StrFormatByteSize`): `0 bytes`, `1 bytes`, `1023 bytes`, `836 MB`, `10,3 GB` (pt-BR decimal comma), 3 significant digits **truncated**, decimal comma, no thousands grouping, units KB/MB/GB/TB
(base 1024, switching at 1024) → "10,3 GB livre(s) de 62,8 GB" (10.3 GB free of 62.8 GB) (`sizeTextFollowsTheWindowsFormat`). It is the **same formatter** as the details pane (`ExplorerDetails::formatSize`; test
`pageAndDetailsPaneFormatSizesIdentically`): the old page said "1 byte" (the VM measured "1 bytes"), grouped thousands with `QLocale` ("1.000 bytes") and switched KB→MB at 1000. **NOT MEASURED**:
1000–1023 KB. The capacity condition is a single one (`ExplorerDriveEntry::hasCapacity()`: mounted, connected, total > 0, free ≥ 0), also in Details mode (before, `total >= 0` showed a spurious "0 bytes"). A drive without capacity (unmounted, no data, disconnected network) and CD/DVD:
**no bar**; the CD shows name, disc label and "0 bytes livre(s) de 836 MB" (0 bytes free of 836 MB) on three lines (frame `pc-page-dark-base`).

### Other view modes (REPORT §4.4, frames `pc-page-dark-mode-*`)

Windows **changes the page** in every mode (groups remain), so all of them were replicated (`ExplorerComputerPage::Mode`; the app's
View menu: the six existing rows + "Blocos" (Tiles) and "Conteúdo" (Content), which are only enabled on this page):

| Mode | Measured in the frame | Implemented |
|---|---|---|
| Extra large icons | ring 271×276 (1 line of text), text centered below, label next to the name on one line | cell 271 × (5+256+15·lines), X pitch 311 (icon body C:→D:) |
| Large icons | ring 105×116 | 105 × (5+96+15·lines); the CD label wraps to 3 lines and the cell grows |
| Medium icons | ring 74×83 ("Windows (C:)" wraps to 2 lines) | 74 × (5+48+15·lines) |
| Small icons | ring 308×30, icon 16 | same, pitch 309×31 |
| List | ring 252×32; the two groups side by side (2nd header +252) | same |
| Details | column header 25 px (Nome / Tipo / Tamanho Total / Espaço livre — Name / Type / Total size / Free space, dividers at 159/359/487/615), rows 24 px, pitch 28, ring 598 | same; texts "Disco Local" (Local Disk), "Unidade de CD" (CD Drive), "Unidade de Rede Desconectada" (Disconnected Network Drive) |
| Tiles | (default mode, above) | same |
| Content | rows 49 px, pitch 48, icon 32, name 15 px, bar 588×13 (fill 492 px = 84%), file system and space in a column at +687 | same |

## Menus: one layout per kind of item

Measured on Windows 11 (build 26100, pt-BR, dark, 96 dpi), modern menu and "Show more options", for the system disk, a fixed data disk, a
removable drive (without a file system), a CD with and without a disc, a mapped network drive (connected and not), a network location and a
selection of two disks. Implementation: `pcmanfm/explorercomputermenu.cpp`; actions: `pcmanfm/explorervolumeactions.cpp`.

**Modern menu**: icon row (Copy, Rename), then the list, a separator and "Mostrar mais opções" (Show more options).

| Item | Icon row | List |
|---|---|---|
| System disk | Copy (greyed), Rename (greyed) | Open, Open in new tab, Open in new window, Pin to Quick access, Properties |
| Data disk | Copy, Rename | Open, new tab, new window, Format…, (Eject), Pin, Properties |
| Removable | Copy, Rename | Open, new tab, new window, Format…, Eject, Pin, Properties |
| CD with a disc | Copy | Open, new tab, new window, Eject, Pin, Properties |
| CD without a disc | — | Eject |
| Network share | Copy | Open, new tab, new window, Disconnect, Pin, Properties |
| Several items | none | Open, Open in new window, Pin |

**Classic menu** ("Show more options", or the classic-menus option):
Open, new tab, new window, Pin | Format…, Eject / Disconnect | Copy | Create shortcut, Rename | Properties.
Several items: Open, new window, Pin | Create shortcut. **Shift + right click** opens the classic menu directly and adds "Abrir no Terminal"
(Open in Terminal) after Pin, where Windows has "Open PowerShell window here".

What the rows do:

* **Copy**: the mounted root goes to the clipboard as a file URL. Never the root of the running system (pasting it would copy the whole file
  system): the button is shown greyed and Ctrl+C ignores it.
* **Rename** (also F2, edited in place on the tile): sets the volume label with UDisks2 `Filesystem.SetLabel` over D-Bus, asynchronously;
  polkit decides. Greyed for the system disk, volumes named in `/etc/fstab`, unknown file systems, and file systems that are only relabelled
  unmounted (FAT, exFAT, NTFS, XFS, …) while mounted.
* **Format…**: opens `gnome-disks --block-device DEV --format-device`, only when it is installed; never for the system disk or an fstab
  volume. This program formats nothing.
* **Create shortcut**: a `Type=Link` desktop entry on the Desktop of the libraries (which can be moved in Preferences); an existing file is
  never replaced. It opens without the "Open or execute?" question: a link only names a place.
* **Properties** (also Alt+Enter, one item): the file properties of the mounted root; a small read-only box (name, type, file system, device,
  capacity) for an unmounted volume. A network share that is not a local path has none.
* The user's `context-menu.json` applies to these menus, with every selected drive in the context.

**Left out** (Windows-only, or no Linux equivalent): Turn on BitLocker, Scan with Microsoft Defender, Give access to, Restore previous
versions, Include in library, Pin to Start, Open AutoPlay, Open as portable device, Open in new process, Cut of a removable drive (a mount
point cannot be moved), Rename of a mapped network drive, the menu of a Windows "network location" (this page lists mounted shares, not
folder shortcuts), and the empty CD drive's Open/Copy/Pin/Properties (there is no path until a disc is in).

Not measured: a removable drive with a file system (only one without it was available), a selection mixing other kinds than two disks, and
the empty area's submenu wording (below).

* **Empty area**: View, Sort by, Group by, Add a network location and Show more options in the Windows 11 look; Refresh and Paste (disabled) are in the classic one.
* Mouse: click selects, Ctrl/Shift extend, click on an empty area clears the selection (focus stays; with Ctrl or Shift it is kept), dragging draws the selection rectangle (below), double click/Enter opens, middle button and Ctrl+Enter open in a new tab, the mouse Back/Forward buttons navigate, right button inside the selection keeps it.
* Keyboard: arrows (also between groups), Home/End, PgUp/PgDn, Ctrl+A, Ctrl+C, Ctrl+Space, F2, Alt+Enter, Esc, Enter, Menu/Shift+F10,
  typing (type-ahead). Del does not apply.
* Keys act on what is selected: after a click on the empty area the focus rectangle stays on a tile, and F2, Enter, Alt+Enter and Ctrl+C do
  nothing to it (the Menu key shows the background menu). F2 needs exactly one selected drive.
* The rename box stands on the name (the old name is not drawn while it is open). Leaving it, changing tabs or closing the tab confirms.
  Before the label is written, and before the disk tool is opened, the volume is checked to be still the one the box or menu was opened for.
* The navigation pane's drive menu (its own measured table) now offers Format… and Rename for disk volumes under the same rules.

## Selection rectangle (drag to select)

A left drag that starts on the empty background draws the rectangle and selects, live, every item whose highlight rectangle it touches (one
pixel is enough), in all eight modes, grouped or not; items of a collapsed group are never selected. Colours and border are those of the file
views (`explorerPaintRubberBand`, the same in light and dark: fill `(0,102,204)` at alpha 85, 1 px `(0,120,212)`).

* Plain drag replaces the selection; Ctrl toggles against the selection of before the press; Shift adds to it (Ctrl wins when both are held).
* A plain or Shift drag leaves the focus on one of the selected items (F2, Enter and the Menu key act on the selection, not on a drive
  left outside it).
* With the rename editor open, a press outside it confirms the name and then behaves as usual (a drag draws the rectangle); Esc goes to
  whichever is active, the editor or the drag.
* Esc cancels and restores the previous selection (the window's Esc shortcut does not get it while dragging); other keys wait.
* A drag starts on an item only in Details, on a column other than Name (as in the file views). A press on an item elsewhere, on a group header
  or on the column header draws nothing.
* Near an edge that can still scroll (16 px), or past it, the view scrolls every 50 ms; the timer only exists while dragging there.
* A release outside the window ends the drag; a lost grab, lost focus, deactivation, hidden page or mode change end it keeping the selection.

Measured on Windows 11 (26100, dark, Tiles): the rectangle (1 px `#0078D4`, `#113355` over the background, square corners), selection by any
overlap, plain/Ctrl/Shift, no rectangle from a tile or a group header (the header selects its group), the rectangle crossing headers and the
status bar following live. Windows also drags the drive itself when the press is on a tile; that is not implemented. In a multi-selection only
the current tile keeps `(80,80,80)`/`(195,195,195)`; the others are `(98,98,98)` with a `(96,205,255)` border (light: not measured, unchanged).

The status bar and the command bar ("Ejetar") follow the selection during the drag. Tests: `explorer-computer` (real mouse events, rectangle
pixels). **NOT MEASURED** on Windows: Details and List, auto-scroll, Esc, Ctrl+Shift, a drag starting in the gap between tiles, light theme.

## Review (phase 8, wave 3): mounting, navigation and leaks

* **A single dialog**: `Fm::MountOperation(true)` already opens libfm's error dialog (and nothing when the password is cancelled: libfm clears the error). The GIO source returns `done(uri, "")` on every failure; **empty error =
  "already shown/cancelled"**: the page does not emit `errorOccurred` and does not keep `lastOpenError()`. Only a non-empty message (e.g. "A unidade não está mais disponível." (The drive is no longer available.), without a libfm dialog) becomes a notice.
* **Hijacked navigation**: `ExplorerComputerPage::setActive(false)` (called by `TabPage::leaveComputer()`) increments a generation; the asynchronous return of `open()` from an old generation does not emit
  `openRequested` nor an error (the mount the user asked for continues and the mount point appears when they come back). `enterComputer()` calls `setActive(true)`.
* **The GIO source only listens on the page**: `setActive(false)` blocks the 9 `GVolumeMonitor` handlers, stops the debounce and does not report capacity results that arrive later; `setActive(true)` unblocks and
  rescans (cached capacities are not queried again). Test `theGioSourcePausesItsListenersAndDeduplicatesCapacityQueries` (uses `g_signal_handler_find(... UNBLOCKED)`, without depending on the host's volumes).
* **Leaks**: the `GVolume` reference is in a `shared_ptr` captured by the lambda (it goes away with the connection if the source dies during the mount); `Fm::MountOperation` gets the source as its parent (`QObject::setParent`; the class's own
  `setParent` only accepts `QWidget*`) and its destructor cancels the GIO operation.
* **Capacity queries**: one per (entry, URI, generation) in flight (`inFlight`); repeating the scan does not repeat the question. Test with 5 consecutive `rescan()` calls.
* **Ids**: a UUID can repeat (btrfs subvolumes, cloned disks): `explorerDedupeIds` generates `k`, `k#2`, `k#3` without landing on a real key; `scan()`, `open()` and `eject()` use the same function (`VolumeIds`), and all the ids
  in the list (including `drv:`/`mnt:`) are unique. The tie-break depends on the monitor's order; not covered by a test with real volumes (**NOT TESTED** on the host: it depends on the hardware).

## Integration

* Search: "Pesquisar em Este Computador" (Search This PC) filters the tiles by name/label (accent- and case-insensitive); the status bar shows "N itens" for the filter.
* Refresh/F5: `ExplorerComputerSource::refresh()` (rereads volumes; does not mount). History keeps the scroll position. The tab uses the computer icon.
* Live: `GVolumeMonitor` → `changed()` → the page rebuilds list, selection and bars (test `theListFollowsVolumeChanges…`).
* Empty state: "Esta pasta está vazia." (This folder is empty.) / "Nenhum item corresponde à sua pesquisa." (No items match your search.) (texts **not measured**).
* Elision: long names end in "…" inside the tile (5 px of slack on the right, +2 px of metric slack) and the tile shows a tooltip with name, label and space; tiles that fit have no tooltip (Windows showed none in 3.4 s). At DPR 1.5/2 the elision uses the device metric (`explorer-computer-dpr15/dpr2`).

## Icons (no new art)

Names in the clean theme: `drive-system` (File system), `drive` (disk), `optical-drive`, `drive-network`, `drive-network-disconnected`, `computer` (tab).
No clean art: removable (`usb` in the mapping has an empty file) → falls back to Fluent; in pure Fluent the disconnected network falls back to the globe (without the "X") and the
removable uses the Fluent icon. The Windows logo over the C: disk was **omitted** (brand).

## Evidence

Private Xephyr `:93`, `computer_shot` (the app's real window with simulated volumes), light/dark, clean and Fluent: `docs/fidelity/this-computer-page/`
(comparison sheets, Windows on the left × ours on the right. Reference capture of the Windows interface: not distributed with the repository (third-party material). `ours-*-{hover,selected,context-*}.png`; `ours-*-linux.png` with Linux-style volumes, red bar ≥ 90%).
Visual result: positions of header, chevron, name, bar, space text and icon within ±1 px of the frame (8 px offset = the width of the app's sidebar, 160 × 168).

## NOT MEASURED / limits

* Color of the "almost full" bar (≥ 90%): Windows uses red, not captured; I used `(218,38,38)` (**assumption**).
* Collapsed chevron, collapsed group spacing, empty-state text, the Sort by/Group by submenus (labels "Crescente/Decrescente/(Nenhum)" — Ascending/Descending/(None)), click actions on the header text (selects the group) and double click on the header.
* Vertical pitch between rows of tiles/icons (the frame has one row per group; I used 56 from fixture A09 and 277/132/84 as a floor in the icon modes), Details column widths when resizing, sorting by clicking the column header.
* Font: Selawik in place of Segoe UI Variable → the text is ~2% wider (e.g. "Unidade de CD (D:) virtio-win-0.1.302" elides in List where Windows fits).
* The clean art for the CD and the disk have different internal heights (the CD body sits lower in the extra large mode) — art outside the scope.
* The address bar shows `computer:///` with a disk icon (the address bar belongs to another item; Windows shows "Este Computador").
* Column widths/sorting by "Espaço livre" (Free space) in the toolbar menu (the row does not exist; only in the page's context menu).
* The network of "disconnected" mapped drives from Windows (Z:) does not exist on Linux; only what GIO lists is shown (`smb://`, `sftp://`, mounted CIFS/NFS mounts) — the "disconnected" variant is exercised by the tests and by the captures with the simulated source.
* A real window with the host's volumes was not captured (avoids exposing the user's disks); the GIO source is exercised by compilation/use in the app, not by a unit test (the monitor depends on the host).
* Test writing: they were written together with the implementation (one real RED observed: `iconModesHaveTheMeasuredCellSizes` failed with 68 instead of 83 before the wrap adjustment; the other adjustments came from test failures during development).
