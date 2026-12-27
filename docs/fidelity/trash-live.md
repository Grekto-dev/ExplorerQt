# Trash: live icon in the pane + address (wave 33)

User request: "the Trash icon in the left sidebar needs to be dynamic (full or empty)" and "there is a problem with the Trash address view"
(ours: `monitor trash:///`; Windows: `monitor › Lixeira` (Recycle Bin)).

## 1. Full/empty icon in the navigation pane

**Cause.** The pane's Trash node (`NavTree`) stored only the ROLE `trash` and the delegate drew `ExplorerIcons::icon("trash")` on every repaint: a fixed icon.
libfm already did the work of knowing: `PlacesModel` watches `trash:///` (GFileMonitor, 250 ms debounce), asks for `trash::item-count` and switches the item's icon between
`user-trash` and `user-trash-full`; but the tree ignored that switch (the only reader was `trashIsEmpty()`, which feeds the "Esvaziar Lixeira" (Empty Trash) item of the menu).

**Fix** (`pcmanfm/explorerstyle_nav.cpp`, `explorericons.*`):
* the Trash node gets `kTrashFullKey`; `rebuild()` (triggered by the model's `dataChanged` when libfm switches the icon) reads `!trashIsEmpty(item)` and calls
  `applyTrashState()`, which only repaints when the state flips (without rebuilding the tree: scrolling, cursor and expansions stay);
* the delegate asks for `ExplorerIcons::trashIcon(full)` = roles `recycle-bin-full` / `recycle-bin-empty`, decided at every paint (it follows theme and scheme).
  The libfm list (the "directory tree" mode) asks the item directly.
* It applies to changes made by another program (the test writes the `Trash/files` and `Trash/info` folders directly): send, restore, empty.

**Source per layer** (roles `recycle-bin-empty` / `recycle-bin-full`):

| Theme | Empty | Full |
|---|---|---|
| Windows, downloaded icons preferred (Hayden, the user's cache) | `Icons/objects/recyclebinempty.ico` | `Icons/objects/recyclebinfull.ico` |
| Windows (our redraw, `icons/clean`) | `recycle-bin-empty.svg` | `recycle-bin-full.svg` (already existed, light and dark) |
| Fluent | `Delete` outline (`ic_fluent_delete_24_regular`) | `Delete` filled (`ic_fluent_delete_24_filled`) |

**Fluent: the closest glyph.** The vendored Fluent set (`icons/fluent`, tag 1.1.346, only the files in `mapping.json`) has only `Delete` (outline and
filled); there is no vendored "full" trash can and nothing is downloaded. We use Fluent's own convention (outline = no content, filled = with content). Before,
Fluent showed the filled glyph for the empty trash too (`trash` = filled `Delete`, alias `user-trash-full` the same): the empty trash is now the outline.
No new SVG was drawn (the two from the redraw already existed).

**Where the Trash appears with its own icon** (surveyed in the code, nothing invented): (a) navigation pane (dynamic, this wave); (b) details pane
with no selection inside the Trash (`explorerdetailspane.cpp`: full if there are items); (c) the "Esvaziar Lixeira" item of the pane's menu (`explorernavmenu.cpp`, action: glyph
`trash`, stays as it was; the item is only enabled with the trash full). They do NOT exist: an icon of its own on the tab (the Trash tab uses the folder glyph, like the other
folders), nor a Trash on the Home / This PC pages. The Trash address bar's icon is NOT the trash can's: see below.

## 2. Trash address bar

**Measured on Windows** (`.state/p8/ref/REPORT.md` §7, address table; confirmed by the user's capture): the glyph at the start of the bar is the **monitor** for the Trash (and
for every folder, drive, library), never the trash can. This wave does NOT replace the monitor with the trash can icon (the request said "Trash icon", but the attached Windows image
and the measurement show the monitor). The real difference was the TEXT and the structure: `trash:///` (libfm's raw `displayName`) and the `›` after the name, instead of
`monitor › Lixeira`.

**Fix** (`exploreraddressicon.{h,cpp}`, `explorerbreadcrumb.cpp`): libfm names the root of a virtual place by its URI (`displayName` of `trash:///`). The first crumb
now reads `glyph › name` in the same form as `Este Computador` (This PC) (`explorerLead`: 16 px icon at +13, own chevron at +38, name at +64), for the four places the app opens without a file-system
folder: `home:///` Início (Home), `computer:///` Este Computador, `trash:///` **Lixeira**, `network:///` **Rede** (Network) (same texts as the navigation pane, context
`PCManFM::ExplorerNav`: no new string). Inside the Trash (`trash:///folder`) the bar reads `glyph › Lixeira › folder`.
**Wave 32 correction (trailing chevron):** the `›` AFTER the name (`glyph › Lixeira ›`) does not exist on Windows: the measured table (`address-bar-by-folder.md`) gives it as ABSENT for Lixeira, Início, Galeria (Gallery) and
Rede and present for Este Computador and for folders. The app kept it after `Lixeira` and `Rede` (copied from Este Computador); now Lixeira and Rede end in `glyph › Lixeira` / `glyph › Rede` (like Início),
and inside the Trash the name keeps a chevron (there is a folder after it). **Up** at the root of the Trash (and of Início, Este Computador, Rede) takes you to the Desktop (UIA: `Até "Área de Trabalho"` (Up to "Desktop")), before it was
disabled; details, hover plate measurements and tests in `address-hover.md`. Glyph: the monitor (silhouette in the Windows theme, colored `computer`
in Fluent) for the Trash; globe+monitor for Network (unchanged, measured). Remote hosts (`sftp://`, `smb://`...) and `search://`/`menu://` do not change (no measured name).

**Edit mode (INFERRED, not measured):** the field at the root of a place (Trash, Network) shows the NAME, selected, like Home and This PC (those were measured in the VM,
`address-bar-start.md`); a folder inside the Trash shows the URI (`trash:///folder`). Enter on the untouched name goes back to the place. **Typing** the name (any case, surrounding spaces)
or the URI (`trash:///`) and pressing Enter takes you to the place (`uriForTypedName`): never to a folder with the same name in the working directory. Switching to the raw URI in the editor = one line in `polishEditor`.

**Tests:** `tst_addressstart` (`explorer-addressstart`, `-dpr-1.5`, `-dpr-2`): name/structure/pixels (icon, 5 px chevron at +51, name at +74) for Trash, Network, This PC, light and
dark; no crumb with `:///`; `Lixeira › folder`; edit field; typing `Lixeira`, `  lixeira `, `trash:///`, `Rede`, `este computador`, `Início`; pure mapping. RED (Trash and
Network mapping turned off = old behavior): 10 failures; GREEN afterwards. `tst_trashlive` (`nav-trash-live`): pane, three layers, light/dark (RED: fixed role = 6 failures; without the live
update = 6 failures). Measured latency: ~0.3 s (libfm's 250 ms debounce), up to ~1.5 s with the machine loaded; the budget per transition in the test is 6 s and it warns above 2 s.
