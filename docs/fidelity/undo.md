# Undo / Redo of file operations (Ctrl+Z / Ctrl+Y)

Code: `pcmanfm/explorerundo.{h,cpp}`; tests: `tests/undo/tst_undo.cpp` (CTest `undo`).

## What Windows 11 does

Measured on the reference VM (Windows 11 build 26300, pt-BR, dark, Explorer default modern menu). MEASURED = seen on the VM; INFERRED = not
observed there.

| Point | Windows 11 | Status |
|---|---|---|
| Operations with an undo entry | Rename (one item and a multi-rename as ONE entry), Move (cut/paste), Copy (copy/paste), New (folder), Delete to the Recycle Bin | MEASURED |
| Menu rows (shell string table) | `&Undo %s	Ctrl+Z`, `&Redo %s	Ctrl+Y`; %s = Move, Copy, Delete, Rename, New (also Link, Apply Properties). pt-BR: `&Desfazer %s`, `&Refazer %s`; Mover, Copiar, Excluir, Renomear, Novo | pt-BR MEASURED (string table + menus), en-US INFERRED (no en-US language pack on the VM) |
| Modern background menu | "Undo Rename Ctrl+Z" (and/or "Redo Rename Ctrl+Y") after the Sort/Group group, before New | MEASURED |
| Classic background menu | the row sits after Paste, before Open in Terminal | MEASURED |
| Command bar "···" | first row "Undo" (or "Redo" when only redo is possible), plain text with the undo/redo glyph, no shortcut text, then a divider | MEASURED (both rows at once: INFERRED) |
| Undo a copy | the copies go to the Recycle Bin, no question | MEASURED |
| Undo New folder | the folder goes to the Recycle Bin, no question | MEASURED |
| Undo Delete | the item comes back from the Recycle Bin to its place | MEASURED |
| Selection after undo | unchanged (the restored/renamed item is not selected) | MEASURED |
| A new operation | clears the redo list | MEASURED |
| History scope | one history for every window of the process; Undo works from ANY folder (no folder rule) | MEASURED |
| Item changed after the operation | box "Item Not Found" / "Could not find this item" / "This is no longer located in <folder>. Verify the item's location and try again." with Try Again / Cancel; after Cancel the whole history is gone | MEASURED (pt-BR text; English INFERRED) |
| Number of levels, persistence, drag-and-drop variants, Send to > Compressed folder, paste shortcut | not observed | NOT MEASURED |

## What ExplorerQt does

- One in-memory history per process, shared by all windows, never written to disk, at most 50 entries (Windows' depth was not measured).
- Owner's rule, stricter than Windows: an entry is undone or redone only while the folder shown by the active tab is one of the folders the
  entry involves (rename/new/delete: the item's folder; move and copy: the source folder(s) and the destination). Elsewhere Ctrl+Z/Ctrl+Y do
  nothing and the menu rows are absent; going back to the folder makes them available again. The top entry is always the next one: an entry
  of another folder on top is never skipped.
- Recorded operations: rename (inline editor and multi-rename; renames committed in one event-loop turn form one entry; only a rename that
  really happened: a refused name, a declined box or a cancelled edit records nothing), move and copy through Paste, drag-and-drop in the views
  and onto the navigation pane, "Send to" a folder (a copy); New (folder, text file, bitmap, compressed folder, template); "Send to >
  Compressed (zipped) folder" and "Compress to ZIP file" (the archive is a New entry: undo moves it to the Lixeira); move to the Lixeira.
  Permanent deletion is not recorded. Only local paths are recorded (remote folders are not). The app has no "Duplicate", "Move to" or
  "Copy to" command (Windows 11 has none either), so there is nothing to record there.
- Undo of a copy or of a New item moves the created items to the Lixeira (never a permanent deletion); redo restores them from it. Undo of a
  move to the Lixeira restores the same items (matched by `trash::orig-path`, the newest deletion) through libfm's untrash job.
- Safety: before acting, every item must still be where the entry left it with the same device/inode, and its target must be free; renames and
  same-device moves use `renameat2(RENAME_NOREPLACE)`, cross-device moves and Lixeira operations use libfm's jobs (progress, cancel, no
  GUI wait). A mismatch shows the measured "Item Não Encontrado" box (or "Já existe um item chamado …" when the target is taken) and drops
  that entry only (Windows drops the whole history). Items overwritten or skipped in a conflict are not part of the entry.
- Copy/move conflicts answered with "rename" are followed through the job's `fileExists` answer, so the renamed copy is the one undone.
- Ctrl+Z / Ctrl+Y are window shortcuts; they do nothing while a text field (address box, search box, rename editor) has the focus, so those
  keep their own text undo.
- Rows "Undo <op> Ctrl+Z" / "Redo <op> Ctrl+Y" in the modern and the classic background menu, and "Undo" / "Redo" as the first rows of the
  command bar's "···" menu (then a divider), at the measured places, under the same folder rule.
- After an undo the selection is left alone, as on Windows.

Cost: recording adds one `lstat` per top-level item of the operation (identity), nothing per folder item, no timers or polling. The Lixeira
is enumerated only when an undo/redo needs it. Measured on one core (`taskset -c 0`, Debug build, `UNDO_BENCH=1 tst_undo benchRecordingCost`):
copying 1000 files through libfm's job costs the same process CPU with and without the recording (two runs, medians 147/134 ms and
109/111 ms; the spread between repetitions is larger than the difference); `recordRename` costs 0.004 ms of CPU per item; the background
context menu needs 1.81-1.85 ms of GUI-thread CPU from the right click to Show with an empty history and 1.93-2.20 ms with the undo row
present (one more row; minima 1.65-1.70 vs 1.70-1.74 ms).

### Glyphs of the "···" rows

The Undo/Redo rows of "···" carry a glyph, as measured. The Windows icon package (Hayden) has no undo/redo glyph and the project's redraw
has none either, so both icon themes answer with the Fluent "Arrow Undo" / "Arrow Redo" (24 regular, MIT, pinned in
`icons/fluent/manifest.json`; roles `undo`/`redo`, aliases `edit-undo`/`edit-redo`) through `ExplorerIcons::icon`, the engine of the
other rows (same size, light/dark at every paint, DPR 1/1.5/2). Up to 0.3.5 they used `QIcon::fromTheme("edit-undo")`, which is null in the
app's own themes, so the rows had no icon. Not done: a redrawn undo/redo glyph for the Windows theme (it falls back to Fluent).

## Tests

`tests/undo/tst_undo.cpp` (CTest `undo`): every operation undone and redone on real files with libfm's jobs and the private Lixeira of the
runner; the folder rule; a changed or replaced item refused without loss; no overwrite; a refused/cancelled rename records nothing; the "···"
rows; Send to > Compressed folder; one history for two windows; and the real `MainWindow`: Ctrl+Z / Ctrl+Y with the focus in the address box,
the search box or the rename editor change no file, in the list they undo and redo.

Strings: pt-BR sources are the Windows texts measured on the VM; English in `tools/i18n/en_catalog.py`; the other languages in
`tools/i18n/batches/p13-undo-batch22.json` (arn, lg, ie and kab kept in English).
