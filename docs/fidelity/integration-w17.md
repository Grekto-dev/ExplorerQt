# Wave 17 integration (`phase8/w17-int`)

Base `phase8/w16-icons` (`3bbcbbb`). `--no-ff` merges, in this order: `w17-robust`, `w17-attrs`, `w17-hover`, `w17-cosm`, `w17-boxes`.

## Conflicts and resolution
| Merge | File | Resolution |
|---|---|---|
| robust, attrs, hover | none | automatic |
| cosm | `tools/i18n/en_catalog.py` | both sides added `add(...)` blocks at the same point: both kept (the hover/attrs `AttrJob` block closed with `])` before the cosm block); `python3 -m py_compile` ok |
| cosm, boxes | `pcmanfm/translations/pcmanfm-qt_en.ts`, `_en_GB.ts` | `ours` side and REGENERATED (`lupdate -no-obsolete -locations none` → `ts_merge_new.py` → `fill_en.py`), no manual editing |
| boxes | `tools/i18n/en_catalog.py` | automatic (no markers; `py_compile` ok) |

`pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt`, `explorerproperties.cpp`, `view.cpp`, `explorercontent.cpp` and `tst_hover.cpp` merged with no text conflict; both source/test lists were kept.

## Semantic compatibility checked
- **Tooltip date × column:** the hover tooltip (`explorerInfoTipText`) uses `explorerDateText`, which cosm made call `explorerShortDateTime`: the tooltip, the Date modified column, the details pane and the dialogs show the same text (pt-BR `26/11/2026 19:45`, en-US `11/26/2026 7:45 PM`). `tests/w17int` pins this, and also that the folder tooltip still lists Folders/Files.
- **Trash background menu:** there is only ONE «Esvaziar Lixeira» (Empty Recycle Bin) label: `interceptFolderMenu` (w14) finds the libfm entry by pointer and renames it; `relabelFolderMenu` (cosm) only touches the typed entries (New, Paste, Select all, Sort by…, Hidden, Properties), never the one the intercept already handled. «Selecionar tudo» (Select all) with an empty Trash keeps its own handler.
- **Error pages:** the error of the recursive attributes job uses the `explorerattrdialog` report; per-item delete/copy failures stay in the `explorertransferdialog` error page (boxes). They are distinct flows, with no duplicated page.

## Incompatibility found at the gate
`tst_hover::infoTipIsTranslated` (hover) had a new expectation for the full-folder tooltip with the pt-BR date (`25/11/2026 21:26`) in an en-US session; cosm changed the other two expectations of the same test to the locale's format (`11/25/2026 9:26 PM`). It was not a code regression: the hover expectation pinned the behavior that cosm removed on purpose; adjusted to `Date created: 11/25/2026 9:26 PM\nSize: 20 bytes\nFolders: sub\nFiles: f.txt`.

## Review fixes (wave 18, `phase8/w18-fix`)
Fixed: **B1** (the annotated deletion of «too large for the Trash» only runs if the operation finished without cancellation; the list is an explicit `DeferredDeletes` state and `reject()`, ABORT on the error page, a critical error and `op->isCancelled()` discard it), **B2** (the item is stored as (device, inode, mtime in ns, type) by `statx` without following links before the question, and is only deleted if it is still the same file; otherwise the app warns), **A1** (the tooltip of the path row in the attributes report shows the name as text), **H1** (full-folder tooltip names go through `explorerSafeText`), **X1** (`hide()`+`show()` within the delay restarts the delete window's timer), **X2** (renaming several items with a partial failure shows an app box with the item that failed and the ones not attempted; nothing is undone).

Known limits of the fixes: the identity check (B2) is done before calling the deletion, not atomically with it (a window of microseconds remains between the `statx` and the `unlink`; deleting does not follow links); an item without a local path can only be compared by path. The identity `statx` runs on the interface thread (the item was just touched by the Trash job, so the filesystem has answered). The case «the 1st item fails and the 2nd is too large» is only exercised with a single-source list (the question's item comes from `currentFile()` or from the single source).

## Known gaps (LOW findings from the review, not implemented)
| id | gap |
|---|---|
| H2 | hover: the recursive sum converts `decodeName`→`encodeName` again to build the subdirectory path; a name that is not UTF-8 becomes U+FFFD, `opendir` fails and the folder is left without «Tamanho» (Size) (safe failure). |
| H3 | hover: in a folder with more than 5000 entries (or a slow one) the «first 3 names» are the 3 smallest among those already read, not of the folder; the GUI waits up to 100 ms per tooltip; the sum crosses mount points (only the time budget limits it). |
| H4 | hover: `setFixedHeight`/`setStyleSheet` on the global `QTipLabel`: if another tooltip reuses the label (reuseTip) while this one is visible, it would inherit the fixed height/QSS. Not verified at run time. |
| K1 | cosm: the items of libfm's sort submenu are identified by LABEL (exact English or translation from libfm's catalog); two sources with the same translation in a language: the first in the table wins, and a label that does not match is left without relabel. Tested only in en/pt. |
| K2 | ~~cosm: `cosm-desktopwindow-syntax` runs a nested `cmake --build` from inside ctest; it may collide with a concurrent build/gate or `ctest -j`.~~ Closed in batch D (phase 8): the test left together with the desktop code it only verified. |
| A2 | attrs: the new mode is computed from the mode read in `statx` and applied as an absolute value (a change from another process between the two is overwritten); a FILE with a bind mount from another mount point inside the tree is not checked by mount-id (only folders are). |
| R1 | robust: `runningDir` is keyed by the path TEXT (`/a/b` and `/a/b/` are distinct folders and bypass the «one at a time»); the per-mount limit depends on the table having been read. |
