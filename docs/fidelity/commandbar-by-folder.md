# Command bar by folder kind and selection (wave 34)

User request: "navigate, in the VM, through the folders of the left side pane and note how the top bar changes its options according to the kind of folder accessed; implement the same thing in our app".

Measured source: `.state/p8/w32-ref/commandbar-by-folder.{md,json}` (Windows 11 26H2 b26300, pt-BR, 1440x900, 96 dpi; UIA + captures). The JSON is copied byte for byte to `tests/commandbar/commandbar-by-folder.json` (sha256 `72f77dde…8de5b`, pinned in the test): **the JSON is the source of truth**.

Button labels below are given in English; the labels in the pt-BR measurement are «Novo» (New), «Recortar» (Cut), «Copiar» (Copy), «Colar» (Paste), «Renomear» (Rename), «Compartilhar» (Share), «Excluir» (Delete), «Classificar» (Sort), «Visualizar» (View), «Filtro» (Filter), «Detalhes» (Details), «Esvaziar Lixeira» (Empty Recycle Bin), «Restaurar todos os itens» (Restore all items), «Restaurar os itens selecionados» (Restore the selected items), «Extrair tudo» (Extract all), «Definir como fundo de tela» (Set as desktop background), «Girar para a esquerda» / «Girar para a direita» (Rotate left / Rotate right), «Coleção» (Collection), «Adicionar fotos do telefone» (Add photos from phone). The «···» is the overflow button.

## What the measurement says

* There is no ribbon or contextual tabs: it is ONE bar. New, Cut, Copy, Paste, Rename, Share, Delete, Sort and View are always there (dimmed when they do not apply); only the set to the right of «Visualizar» changes.
* The rule lives in `pcmanfm/explorercommandbarmodel.{h,cpp}` (QtCore only): input = kind (`Place`: Folder, DriveRoot, Home, Gallery, Computer, Network, Trash), selection (count, folder, images only, archives only, one disk image, can rename), Trash empty/full, clipboard and width; output = buttons in order (text, arrow, enabled, divider, width) and what the width sends to the «···».

## Second measurement: a wide window (p21)

The first measurement was taken in a 1440 px window, where some buttons had already left the bar. `tests/commandbar/commandbar-wide.json` (sha256 `5125ba89…f513b9`, pinned in the test) has 68 cases in a window of 1900 px and more, and the width at which each button leaves.

* **Rotate right is a button of the bar**, right after Rotate left. It was treated as a row of the "···" only: wrong.
* By type: jpg, png, bmp, tif, heic → Set as desktop background, Rotate left, Rotate right; gif, webp → Set as desktop background only; svg, ico → nothing; zip, 7z, rar, tar.gz, alone or together → Extract all; iso → Mount and Burn; vhdx → Mount; everything else and mixed selections → nothing.
* One button leaves at a time, always the last one on the right, to the TOP of the "···"; the rows there keep the order of the bar.
* A command that fits is on the bar. This is the rule of the owner and wins over the exact threshold of Windows; the thresholds of the measurement come out of the model within 3 px when it is given the widths and gaps of the VM.

## What the real window shows (audit, pt-BR labels, 100 %)

Read from the application (`COMMANDBAR_AUDIT=<file> tst_commandbar auditOfTheRealBar`), window widths 800 to 1920. The px are the free room before Details. The details pane, open or closed, changes nothing: it is under the bar, not beside it.

| Selection | 800 | 900 | 1000 | 1200 | 1366 | 1920 |
|---|---|---|---|---|---|---|
| one or several png, jpg, bmp (also in search results) | all three in "···" (17) | all three in "···" (117) | Set (18) | Set, Rotate left (53) | Set, Rotate left, Rotate right (70) | the three (624) |
| gif, webp | Set in "···" (17) | Set in "···" (117) | Set (18) | Set (218) | Set (384) | Set (938) |
| zip, 7z, rar, tar.gz, zip + 7z | Extract in "···" (17) | Extract (1) | Extract (101) | Extract (301) | Extract (467) | Extract (1021) |
| iso | Mount in "···" (17) | Mount (24) | Mount (124) | Mount (324) | Mount (490) | Mount (1044) |
| nothing, folder, several, image + other, svg, ico, exe, ttf, pdf, docx, mp3, mp4; This PC with nothing selected | no command (17) | (117) | (217) | (417) | (583) | (1137) |
| Home with nothing selected | View in "···" (104) | nothing hidden (27) | (127) | (327) | (493) | (1047) |

Every command in the "···" needs more room than is left (Set 199 px with its divider, Rotate left 165, Rotate right 149, Extract 116, Mount 93). An ejectable drive and the Recycle Bin are covered by the model and by `commandbar-eject` and `nav-trash-live`, not by this table.

What was hiding commands: Rotate right was kept off the bar by name; the whole group of the selection left together; the gaps of the VM (14, 18, 4, 8, 11 px) were charged to a bar that does not have them; and a translated label was charged the width of the Portuguese one.

## Implemented matrix (what the app shows)

| Kind | Buttons to the right of View | Dimmed |
|---|---|---|
| Ordinary folder / Pictures / Music / Videos / Downloads / Documents / Desktop / OneDrive-like | nothing | no selection: Cut..Delete; folder or folder+file: Share |
| Folder with **images** selected (all of them) | Set as desktop background, Rotate left, Rotate right (gif and webp: only Set; svg and ico: nothing) | enabled when the action exists (wave 37, `image-actions.md`): Set only with ONE local image and an environment that knows how to apply it; Rotate if at least one image is of a type the app writes |
| Folder with only **archives** selected (zip, 7z, rar, tar.*) | Extract all | dimmed with a tip if the archiver is missing or does not take the type |
| Folder with **one disk image** selected | Mount (only when the mounter of the desktop is installed) | — |
| Drive root | nothing | folder selected: Rename and Share |
| **Home** | Filter ▾ | New, Cut..Delete, Sort |
| **This PC** | nothing (the machine actions go in the «···» on Windows) | New, Cut, Paste, Share, Delete |
| **Network** (empty) | nothing | everything except Sort/View |
| **Recycle Bin, full** | Empty Recycle Bin, Restore all items (always enabled); Restore the selected items (only with a selection) | New, Copy, Paste, Rename; Cut/Share/Delete only with a selection |
| **Recycle Bin, empty** | the Recycle Bin buttons do NOT exist | everything as in a folder with no selection + New |
| Gallery | Collection ▾, Add photos from phone (no selection); with images: Collection ▾ + Set/Rotate | New, Paste, Rename, Sort |

The bar reconfigures itself without being rebuilt: `MainWindow::syncExplorerCommandBar()` shows/hides/enables the same buttons (same objects, focus and Tab order kept; the Tab order of the visible buttons is the order in the bar). Triggers: navigating (change of kind), changing the selection, Trash state, bar width. Trash state: **the source is the side pane** (a single `trash:///` monitor per window): the pane's `applyTrashState()` writes the `explorerTrashFull` property on the window and the bar reads it; without the pane, the page's own folder. The model's "enabled" states are COMBINED (logical AND) with what the app already knew (`updateSelectedActions`, writable, etc.): the model only takes away, it never invents an action the app does not have.

## Narrow window (measured at 1440/900/640/480 px)

Order of retreat: (1) the contextual buttons, one at a time, the last one first → top of the «···»; (2) View and then Sort become submenus of the «···»; (3) Delete and then Share (measured at ≤560 and ≤480 px; this window stops at 760 px). See `docs/fidelity/eject-commandbar.md`. Details and «···» never leave.
The widths are the ones the buttons of this bar really take, to the pixel (`ExplorerCommandBarModel::Metrics`); the six icon-only buttons go from 48 to 38 px only when the bar of the place would not fit otherwise.

## Actions of the new buttons

| Button | Action | State |
|---|---|---|
| Empty Recycle Bin | `ExplorerFilePrompts::emptyTrash` (the same confirmation, default «Não» (No)) | functional |
| Restore all items / the selected ones | `Fm::FileOperation::unTrashFiles` (what the context menu calls; libfm asks about conflicts) | functional |
| Extract all | the system archiver (`Fm::Archiver::extractArchivesTo`) each archive into a NEW folder next to it (file name; «(n)» if it already exists: nothing is overwritten) | functional; dimmed with a tip if there is no archiver |
| Mount | `ExplorerFileActions::mountImage`, the row of the context menu (gnome-disk-image-mounter, read-only) | functional; no mounter, no button |
| Filter (Home) | the wave 22 popup | already existed |
| Set as desktop background | `ExplorerWallpaper::Job` (gsettings / plasma / xfconf…, asynchronous, no shell) | functional (wave 37) |
| Rotate left / right | `ExplorerImageRotate::rotateFile` (lossless JPEG via the EXIF tag; PNG/BMP per pixel; atomic write) in a thread | functional (wave 37) |

## Pending / NOT MEASURED / decisions for the user

* **Burn** (iso) is not implemented: the app has no such command. **Mount of a .vhdx** neither: the mounter of the desktop does not take it.
* **Copy on Home with a pinned folder selected** is enabled on Windows and dimmed here.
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

* `commandbar-model` (`tests/commandbar/tst_commandbarmodel.cpp`): fixture hash, one row per cell (79), the three named rules, unmeasured Network, Paste, the order of retreat at 1440/900/640/480, Details/«···» never leave; the 68 cases of the wide window and the width at which each button leaves (±3 px).
* `commandbar-window`, `-dpr15`, `-dpr2` (`tst_commandbar.cpp`): default bar, image (light and dark), zip, folder, Home, This PC, no rebuild + focus, Tab order, no overlap at 760/900/1104/1440 light/dark, the narrow «···»; 25 selections by type; from 1920 to 760 px no command is in the «···» while it fits (pt-BR, English, German, Russian, Arabic; 100/150/200 %); Mount and Extract all clicked with fake programs.
* `nav-trash-live` (`commandBarOfTheLixeiraFollowsTheBin`): live private Trash (Empty/Restore come and go; Restore the selected ones only with a selection).
