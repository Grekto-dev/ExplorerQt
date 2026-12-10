# Send to > Compressed (zipped) folder

Windows makes `<name>.zip` beside the selected items right away (no dialog), selects it and opens its name editor.

## What the app does

- **Send to > Compressed (zipped) folder** (classic and modern menus, navigation pane), **Compress to > ZIP file** (modern menu) and the
  command bar's **Compress to ZIP file** share one implementation, `pcmanfm/explorerzip.{h,cpp}`. None of them depends on the archiver
  chosen in Preferences.
- The archive is made by the system `zip` tool (a Recommends of the .deb). It runs asynchronously with `QProcess`, with no shell, with the
  parent folder as its working directory and `./`-prefixed names after `--`, so names such as `-r`, `$(...)`, `*`, quotes and UTF-8 are taken
  as names. The archive is built in a hidden staging folder and published with `RENAME_NOREPLACE`.
- Name: the first item's name, a file without its last extension (`a.txt` gives `a.zip`, `x.zip` gives `x.zip.zip`, a folder keeps its whole
  name). When the name is taken (a dangling link counts too), the app uses `name (2).zip`, `name (3).zip` and so on. Nothing is ever
  replaced. Before this fix the command bar refused with an error instead.
- When it is done, the view that shows the folder selects the archive and opens its name editor.
- When `zip` is missing, a message says so and asks the user to install the `zip` package. Nothing is created.

## The configured archiver (Preferences > Archiver, `file-roller` by default)

It is used only by **Compress to > More options…** (modern menu) and by libfm's own **Compress** entry for non-local items. Both appear only
when the archiver's program is on `PATH`. If the archiver disappears after the menu was built, clicking the entry shows "The archiver “…”
is not installed." instead of doing nothing.

## Defect fixed

On a clean Ubuntu 24.04 with 0.3.1, the classic **Send to > Compressed (zipped) folder** did nothing and showed no message. It called the
configured archiver, `file-roller`, which was not installed. Test: `tests/ctxmenu/tst_sendzip.cpp` (CTest `sendto-zip`). The test covers
one file, two files, a folder with sub-folders, hostile names, a taken name, `zip` missing, the modern rows and the archiver gate, and reads
each archive back with Python's `zipfile`.

Not measured on the reference VM in this round: the Windows name for a second archive (`name (2).zip`) and the rename-on-create behaviour
come from the task description.
