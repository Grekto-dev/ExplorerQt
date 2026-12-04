# Trash: "Local Original" and "Data de Exclusão" columns (wave 45)

Owner's request (answer to the "Para decisão do dono" (For the owner's decision) item of `debug6-qa2.md`): the Trash shows the six Explorer columns.

## 1. What Windows shows (measured on the VM)

Source: `.state/p8/w32-ref/full/cb-{dark,light}/cb-*-lixeira-cheia-varios-full.png` (Recycle Bin with 4 items, Details, 100 %), `commandbar-by-folder.md` (appendix, Sort menu).

| Order | Header (pt-BR) | Width (px) | Content |
|---|---|---|---|
| 1 | Nome (Name) | 226 | name |
| 2 | **Local Original** (Original Location) | 240 | the FOLDER the item was deleted from (`C:\Users\Public\w32-bin`), without the file name |
| 3 | **Data de Exclusão** (Date Deleted) | 160 | `02/12/2026 10:41` (same format as the modified date) |
| 4 | Tamanho (Size) | 80 | right-aligned |
| 5 | **Tipo de item** (Item type) | 120 | (in ordinary folders the header is "Tipo" (Type)) |
| 6 | Data de modificação (Date modified) | 144 | |

Widths = distance between the header dividers (x = 407, 647, 807, 887, 1007, 1151; the first divider of an ordinary folder is at 439 with Nome = 258, which puts the start of the list at x = 181). There is only one capture of the Recycle Bin in Details (the width of a Windows folder is a user choice saved per folder): the widths above are the only measurement, and the app uses them as the Trash default.
The header texts have initial capitals ("Local Original", "Data de Exclusão"): that is the VM's spelling, not that of the app's context menu ("Data de exclusão"). The Recycle Bin's **Classificar** (Sort) menu (`mn-dark-lixeira-none-Classificar.png`) lists "Nome · Local Original · Data de Exclusão · Mais ▸" (More); the app shows the same names in the menu's Proprietário / Hora da exclusão actions (Owner / Deletion time) (only inside the Trash).

## 2. How the app does it

* **Data de Exclusão**: libfm already reads `trash::deletion-date` (`FileInfo::dtime()`, `ColumnFileDTime`). `ExplorerFolderProxy::data` formats it with `explorerDateText` only in the Trash. Sorting: the date (libfm's `lessThan`).
* **Local Original**: `trash::orig-path` is not read by libfm (libfm is not touched). `ExplorerTrashOrigins` (`pcmanfm/explorertrashorigins.{h,cpp}`) does ONE asynchronous enumeration of `trash:///` (`GFileEnumerator`, `standard::name,trash::orig-path`, batches of 400, low priority, on the main loop) per Trash load, and one more when a row asks for a name the answer did not have (an item that arrived later: the debounce is 120 ms, then 2×, 4× … 32× the debounce, at most 5 times; after that the name stays "missing" for 30 s). The table is item name → folder text, plus a *rank* for each distinct text (sorting compares two integers; ties by name). The carrier column is `ColumnFileOwner` (libfm hides it by default). The displayed path is the folder (without the last component, `/` for root items), cleaned by `explorerSafeText`.
* **Trash only**: `ExplorerFolderProxy::setSourceModel` looks at the model's folder (exactly `trash:///`, not a folder inside it) and only then creates the enumerator. Ordinary folder: a null pointer and a `bool`; nothing else.
* **Columns and persistence**: the Trash's own base (`explorerTrashColumns()`: order, widths and hidden = Creation and Group), its own default set `"trash"` in `folder-views.json` (the Trash's order/hidden never become the `"details"` default of the other folders; hiding a column in the Trash does not write `Settings::HiddenColumns`), and the per-folder `trash:///` key as in the others.
* **Restore**: the app has no "Restaurar" (Restore) box with "Local original" (libfm restores through `unTrashFiles` and only asks about conflicts). The permanent-delete box for a Trash item already shows "Local original:" (measured, `message-boxes.md`).

## 3. Measurements (private Trash, Debug, machine with load ~12)

20,000 items: the list arrives in 4–40 s (libfm's own loading, unrelated to the column); with the rows already there, a new enumeration takes ~0.3–0.9 s of wall clock, **67 ms of CPU in the callbacks (the longest 18 ms)**, the largest event-loop stall was 22 ms (idle, without enumeration: 11 ms); sorting by "Local Original" costs 0.25–0.65 s of the thread's CPU. Ordinary folders pay nothing (the test checks that there is no enumerator).

## 4. Tests

`nav-trash-columns` (`tests/nav/tst_trashcols.cpp`, private Trash via `run-trashlive.sh`; the external writer writes `info/` and moves the file to `files/`, like the other tools): header with the 6 columns, order, widths and names; values (accents, spaces, `%` and `#`, root item, info without `Path=`); sorting by text (natural, case-insensitive, tie-break by name) and by date in both directions; item arriving later; burst of 30 items (few enumerations); empty Trash; restored item disappears; persistence (width, order, hiding; restart; the `"details"` default stays intact); 20,000 items (callback CPU, loop stall, sorting). gvfsd-trash also lists the trashes of OTHER mounted volumes (read-only): the test only counts the items it created itself.
