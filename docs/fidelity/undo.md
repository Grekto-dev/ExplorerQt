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
| Command bar "···" | first row "Undo" (or "Redo" when only redo is possible) | MEASURED |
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
- Recorded operations: rename (inline editor and multi-rename; renames committed in one event-loop turn form one entry), move and copy through
  Paste, drag-and-drop in the views and onto the navigation pane, "Send to" a folder; New (folder, text file, bitmap, compressed folder,
  template); move to the Lixeira. Permanent deletion is not recorded. Only local paths are recorded (remote folders are not).
- Undo of a copy or of a New item moves the created items to the Lixeira (never a permanent deletion); redo restores them from it. Undo of a
  move to the Lixeira restores the same items (matched by `trash::orig-path`, the newest deletion) through libfm's untrash job.
- Safety: before acting, every item must still be where the entry left it with the same device/inode, and its target must be free; renames and
  same-device moves use `renameat2(RENAME_NOREPLACE)`, cross-device moves and Lixeira operations use libfm's jobs (progress, cancel, no
  GUI wait). A mismatch shows the measured "Item Não Encontrado" box (or "Já existe um item chamado …" when the target is taken) and drops
  that entry only (Windows drops the whole history). Items overwritten or skipped in a conflict are not part of the entry.
- Copy/move conflicts answered with "rename" are followed through the job's `fileExists` answer, so the renamed copy is the one undone.
- Ctrl+Z / Ctrl+Y are window shortcuts; they do nothing while a text field (address box, search box, rename editor) has the focus, so those
  keep their own text undo.
- Rows "Undo <op> Ctrl+Z" / "Redo <op> Ctrl+Y" in the modern and the classic background menu at the measured places. The command bar "···"
  rows are not implemented yet.
- After an undo the selection is left alone, as on Windows.

Cost: recording adds one `lstat` per top-level item of the operation (identity), nothing per folder item, no timers or polling. The Lixeira
is enumerated only when an undo/redo needs it.
