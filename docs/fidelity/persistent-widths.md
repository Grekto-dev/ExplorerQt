# Persistent widths (wave 26)

User request (2026-11-29): «a mudança na largura da barra lateral esquerda e nas colunas deve ser persistente» (the change in the width of the left sidebar and of the columns must be persistent).

## Sidebar (navigation pane)

- One width for the whole app, like the Windows pane: `settings.conf` → `[Window] NavPaneWidth`, in **logical px** (0 = never dragged → 158 px, the
  measured default). At DPR 1.5 / 2 the same logical width gives the same appearance.
- Saved 300 ms after the last step of the drag (`MainWindow::kNavPaneSaveDelayMs`) and at the moment the mouse is released / the window closes: the app can be
  killed at any time. Only the user's drag saves (`QSplitter::splitterMoved`); resizing the window is not a choice and does not save.
- Limits: minimum 100 px (**not measured** on Windows: the VM measurements do not have the pane dragged all the way), maximum = half the window. A saved value
  outside that (edited file, another screen) is brought inside; a negative/absurd value goes back to the default.
- Resizing the window keeps the pane width (only the file area stretches). Hiding and showing the pane gives back the chosen width.
- Several windows: the last change wins; a new window opens with the saved width. Open windows do not move by themselves.
- Double-click on the divider: **not implemented** (not confirmed in the Windows measurements).

## Columns (Details mode)

`<profile>/folder-views.json` (the w22 store), version 2. Version 1 is still read. Keys: path/URI of the `FilePath` (no `stat`, nothing over the network).

```json
{"version":2,
 "folders":{"/home/x/A":{"mode":"details","col":0,"ord":0,"t":1.7e12,
                         "cw":{"0":300,"2":95},"co":[0,3,1,2,4,5,6,7],"ch":[6,7]}},
 "defaults":{"details":{...},"computer":{...},"home":{...}}}
```

- `cw` width per **logical** column (id of `Fm::FolderModel::ColumnId`) in logical px; `co` visual order; `ch` hidden columns (empty list = «show
  all» chosen). `defaults` = the last adjustment made in any folder, for folders with no choice (like the view mode). With «Lembrar as
  configurações de exibição de cada pasta» (Remember each folder's view settings) turned off only the default is saved.
- This PC (Details) and Home (Recent list) use the keys `computer:///` and `home:///` and the defaults `computer` and `home`. Home: 0 = Name (from the
  header to where the date begins), 1 = Date accessed; Activity gets the rest. The dividers of these two pages (which draw their own columns)
  now drag, have a divider cursor, and double-click = fit to content.
- Saving: drag → 300 ms later (debounce), `flush()` when the window closes and on `aboutToQuit`; mode/sort choice still saves immediately. Atomic
  (`QSaveFile`), 0600. Limits: 4000 folders (the oldest drop out), 8 MiB read, widths 20..4000, 64 columns, keys ≤ 4096 characters.
- File of a future version or unreadable: ignored, and moved to `folder-views.json.bak` before the first write (never blindly overwritten).
- «Redefinir Pastas» (Reset Folders) (Folder Options) empties the whole store (modes, sorts, columns, defaults), returns `CustomColumnWidths` to the factory list, and
  reapplies it to the open windows.
- libfm-qt keeps widths by VISUAL position and hides by visual position in the header menu; here everything is by logical id: dragging a header
  carries its width along, and the menu hides the right column (the Windows order Name/Date/Type/Size does not match the ids).
- Auto-fit (double-click on the Qt header divider) goes through the same signal as the drag and persists. libfm's «Auto-resize columns» option is not
  saved (gap).

## Tests

`tests/content/tst_widthspersist.cpp` (CTest `explorer-widths-persist`, `-dpr-1.5`, `-dpr-2`): real mouse (QMouseEvent on the QSplitter handle and on the
header), «restart» = windows destroyed + store and Settings re-read from the file. `W26W_MUTATE_NOWRITE=1` turns on the mutation (no writing): 15 of the 22
slots fail. `W26W_SHOTS=<dir>` saves the before/after-restart captures (light/dark, DPR 1/2) and requires 0 pixels of difference.
