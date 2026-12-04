# Command bar by folder kind and selection (wave 34)

User request: "navigate, in the VM, through the folders of the left side pane and note how the top bar changes its options according to the kind of folder accessed; implement the same thing in our app".

Measured source: `.state/p8/w32-ref/commandbar-by-folder.{md,json}` (Windows 11 26H2 b26300, pt-BR, 1440x900, 96 dpi; UIA + captures). The JSON is copied byte for byte to `tests/commandbar/commandbar-by-folder.json` (sha256 `72f77dde…8de5b`, pinned in the test): **the JSON is the source of truth**.

Button labels below are given in English; the labels in the pt-BR measurement are «Novo» (New), «Recortar» (Cut), «Copiar» (Copy), «Colar» (Paste), «Renomear» (Rename), «Compartilhar» (Share), «Excluir» (Delete), «Classificar» (Sort), «Visualizar» (View), «Filtro» (Filter), «Detalhes» (Details), «Esvaziar Lixeira» (Empty Recycle Bin), «Restaurar todos os itens» (Restore all items), «Restaurar os itens selecionados» (Restore the selected items), «Extrair tudo» (Extract all), «Definir como fundo de tela» (Set as desktop background), «Girar para a esquerda» / «Girar para a direita» (Rotate left / Rotate right), «Coleção» (Collection), «Adicionar fotos do telefone» (Add photos from phone). The «···» is the overflow button.

## What the measurement says

* There is no ribbon or contextual tabs: it is ONE bar. New, Cut, Copy, Paste, Rename, Share, Delete, Sort and View are always there (dimmed when they do not apply); only the set to the right of «Visualizar» changes.
* The rule lives in `pcmanfm/explorercommandbarmodel.{h,cpp}` (QtCore only): input = kind (`Place`: Folder, DriveRoot, Home, Gallery, Computer, Network, Trash), selection (count, folder, images only, one .zip, can rename), Trash empty/full, clipboard and width; output = buttons in order (text, arrow, enabled, divider, width) and what the width sends to the «···».

## Implemented matrix (what the app shows)

| Kind | Buttons to the right of View | Dimmed |
|---|---|---|
| Ordinary folder / Pictures / Music / Videos / Downloads / Documents / Desktop / OneDrive-like | nothing | no selection: Cut..Delete; folder or folder+file: Share |
| Folder with **images** selected (all of them) | Set as desktop background, Rotate left (Rotate right only in the «···») | enabled when the action exists (wave 37, `image-actions.md`): Set only with ONE local image and an environment that knows how to apply it; Rotate if at least one image is of a type the app writes |
| Folder with **one .zip** selected | Extract all | — |
| Drive root | nothing | folder selected: Rename and Share |
| **Home** | Filter ▾ | New, Cut..Delete, Sort |
| **This PC** | nothing (the machine actions go in the «···» on Windows) | New, Cut, Paste, Share, Delete |
| **Network** (empty) | nothing | everything except Sort/View |
| **Recycle Bin, full** | Empty Recycle Bin, Restore all items (always enabled); Restore the selected items (only with a selection) | New, Copy, Paste, Rename; Cut/Share/Delete only with a selection |
| **Recycle Bin, empty** | the Recycle Bin buttons do NOT exist | everything as in a folder with no selection + New |
| Gallery | Collection ▾, Add photos from phone (no selection); with images: Collection ▾ + Set/Rotate | New, Paste, Rename, Sort |

The bar reconfigures itself without being rebuilt: `MainWindow::syncExplorerCommandBar()` shows/hides/enables the same buttons (same objects, focus and Tab order kept; the Tab order of the visible buttons is the order in the bar). Triggers: navigating (change of kind), changing the selection, Trash state, bar width. Trash state: **the source is the side pane** (a single `trash:///` monitor per window): the pane's `applyTrashState()` writes the `explorerTrashFull` property on the window and the bar reads it; without the pane, the page's own folder. The model's "enabled" states are COMBINED (logical AND) with what the app already knew (`updateSelectedActions`, writable, etc.): the model only takes away, it never invents an action the app does not have.

## Narrow window (measured at 1440/900/640/480 px)

Order of retreat: (1) Set/Rotate (and, by analogy, Empty/Restore/Extract; **Eject**, measured in wave 35 at 925→900 px) → top of the «···»; (2) View (≤800 px) and then Sort (≤640 px) become submenus of the «···» (wave 35: one at a time); (3) Delete (≤560 px) and then Share (≤480 px). See `docs/fidelity/eject-commandbar.md`. Details and «···» never leave. «Girar para a direita» (Rotate right) always lives in the «···» (the measurement puts it on the bar 1 time in ~9).
**Unmeasured thresholds** (only 4 widths): derived from the measured widths of the buttons + the measured margins (14 px on the left, 18 px on the right, gaps of 4/8/11 px) with the REAL width of the app's buttons (`explorerCommandContext`). Practical result: with an image selected, Set/Rotate fit on the bar from ≈1200 px; below that they go to the «···». At 760 px (the window minimum) the default bar fits entirely as before.

## Actions of the new buttons

| Button | Action | State |
|---|---|---|
| Empty Recycle Bin | `ExplorerFilePrompts::emptyTrash` (the same confirmation, default «Não» (No)) | functional |
| Restore all items / the selected ones | `Fm::FileOperation::unTrashFiles` (what the context menu calls; libfm asks about conflicts) | functional |
| Extract all | the system archiver (`Fm::Archiver::extractArchivesTo`) into a NEW folder next to the file (file name; «(n)» if it already exists: nothing is overwritten) | functional; dimmed with a tip if there is no archiver |
| Filter (Home) | the wave 22 popup | already existed |
| Set as desktop background | `ExplorerWallpaper::Job` (gsettings / plasma / xfconf…, asynchronous, no shell) | functional (wave 37) |
| Rotate left / right | `ExplorerImageRotate::rotateFile` (lossless JPEG via the EXIF tag; PNG/BMP per pixel; atomic write) in a thread | functional (wave 37) |

## Pending / NOT MEASURED / decisions for the user

* **Set as desktop background** and **Rotate**: implemented in wave 37 (`docs/fidelity/image-actions.md`). Measured difference: the matrix enables "Set" also for several images (slideshow); the app sets ONE and dims it with several.
* **Gallery** (Collection, Add photos from phone): the app does NOT have the Gallery page (`gallery://` only has the glyph); the rule is in the model and tested, but no corresponding button exists in the real bar. **Add photos from phone** has no functionality (no MTP/phone in the app).
* **«···» menu**: the machine actions of This PC (Cleanup, Optimize, Format, Connect to a media server, Add a network location, Map/Disconnect network drive) and the «Desfazer» (Undo) item were NOT implemented (no safe equivalent on Linux; the app has no undo). The Sort/View/New menus per folder (first Sort option per folder template; Home with only Tiles/Content; Gallery without List/Details) were **not** changed: they follow the app's own.
* **Paste** stays enabled in a writable folder even with an empty clipboard (previous app behavior; Windows dims it until files have been copied): `Context::pasteable` exists in the model, the app always passes "yes".
* **Network with an item selected**: NOT measured (empty Network on the VM): the model returns `measured=false` and the app keeps the previous behavior.
* **This PC with a drive selected**: Copy/Rename are enabled on the VM; in the app they are dimmed (the page has no "copy drive" nor "rename label"). Share is always dimmed (no sharing target on Linux), even where Windows enables it.
* Drive root: Rename/Share dimmed with a folder selected was measured with the protected folders of `C:\` (INFERRED to hold for "/").
* Dividers: after New, after Delete, BEFORE THE SELECTION GROUP (only when there is one) and before the «···» (always: the VM capture shows it in every folder; the JSON's `separador_depois` flag only marks gaps ≥ 10 px and so does not record it; the last «separador_depois» of the «···» is the gap up to Details, not a divider).
* Model mutations (all of them fail tests): ignoring the kind (80 lines in RED without the model; 17 with the per-selection set turned on), «Restore the selected items» without a selection (2), «Empty Recycle Bin» with the Trash empty (3).

## Tests

* `commandbar-model` (`tests/commandbar/tst_commandbarmodel.cpp`): fixture hash, one row per cell (79), the three named rules, unmeasured Network, Paste, the order of retreat at 1440/900/640/480, Details/«···» never leave.
* `commandbar-window`, `-dpr15`, `-dpr2` (`tst_commandbar.cpp`): default bar, image (light and dark), zip, folder, Home, This PC, no rebuild + focus, Tab order, no overlap at 760/900/1104/1440 light/dark, the narrow «···».
* `nav-trash-live` (`commandBarOfTheLixeiraFollowsTheBin`): live private Trash (Empty/Restore come and go; Restore the selected ones only with a selection).
