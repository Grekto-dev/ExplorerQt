# Libraries (Preferences > Libraries)

The six user folders of the navigation pane (Desktop, Downloads, Documents, Pictures, Music, Videos) can be renamed, moved, switched off,
reordered and given an own icon. This is a feature of ExplorerQt, not a copy of a measured Windows surface: Windows changes a folder's
location in the folder's own Properties and moves the files; here nothing outside the program changes.

## What a choice does

| Choice | Navigation pane | Home, address bar, tabs, file views, Send to |
|---|---|---|
| Location | the entry opens the chosen folder, and takes drops into it | Home tile, first menu of the address bar, "Send to", "Up" to the Desktop and the Desktop action use it |
| Shown / hidden | yes | unchanged |
| Order | yes | unchanged |
| Icon | yes | Home tile; tab and address bar while that folder is open; the folder's own item in file views |

- The system is never written: `user-dirs.dirs` and the XDG folders stay as they are, no file is moved, bookmarks are not touched.
- The entry keeps the library's name whatever the folder is called. The tab and window title of a moved or renamed library use the name
  too; the address bar shows the real path.
- The page follows OK / Apply / Cancel. "Restore defaults" (with a confirmation) restores name, location, visibility, order and icons of all
  six, and also brings back entries that had been unpinned from the pane; "Restore this library" does the same for one (not its order).
- The default order is the one the pane always had: Downloads, Documents, Pictures, Music, Videos, Desktop.

## Names

The **Name** field of the selected library (F2 on the list starts renaming) sets what ExplorerQt calls it. It is a displayed name only:
the folder on disk keeps its name and nothing is moved. File listings, the address bar's path, history and file paths go on showing the
real folder name.

- The name is used by the navigation pane (main window and Open / Save dialog), the tab and window title and "Search in ..." while that
  folder is open, the details pane's title of the folder, Home (Quick access tile and the location of recent files), the places list of
  the address bar, "Send to", the folder's Properties title, "Back to" / "Up to" of the Open / Save dialog, and, for the Desktop, the
  "Up to" tip of a window and Go > Desktop. Every window and every process of the profile follows at once.
- Typing a library's name in the address bar, the new one or the usual one, goes to its folder.
- An empty field (or the usual name) goes back to the usual name, which is not stored and keeps following the language.
- A name with `/`, a line break or another control character, or one another library already has (in any letter case), is refused with a
  warning under the field; OK and Apply wait until it is mended. "Restore this library" keeps the name (with the same warning) when
  another library has been given its usual name.
- "Restore this library" and "Restore defaults" bring the usual names back, like "Reset everything".

## Rename where the item is a library

"Rename" on a library, where it is shown as one, changes the same displayed name. **The folder on disk is never renamed there.**

- Navigation pane (window and Open / Save dialog): "Rename" in the menu of the library's row (classic list and the icon row of the Windows 11
  menu), and F2 while the pane has the keyboard on the row. In a window a click on a row hands the keyboard to the file list, so F2 right
  after a click does not reach the pane; in the dialog it does.
- Home: "Rename" in the menu of the library's Quick access tile, and F2 on the selected tile.
- The name is edited in place. Enter or leaving the box keeps it, Esc drops it; the rules and warnings are those of the Name field (a
  refused name keeps the box open on Enter and is dropped when the box is left).
- Windows offers no Rename on these rows; it is an addition of ExplorerQt.
- Not changed: in a file listing (the library's folder seen in its parent) Rename renames the folder, and the Name field of its Properties
  window is the folder's name on disk. The pane's menu of a library has no Cut, Delete or Move.

## Missing and odd folders

- A standard XDG folder that does not exist has no entry, as before.
- A chosen folder is never looked at on the GUI thread to decide whether to list it: a folder that vanished or a dead mount keeps its
  entry (and its Home tile), and opening it reports the usual error. A chosen folder that does not answer does not open: the tab stays
  where it was, a message says so after a few seconds, and it opens by itself if it answers while the tab is still there.
- A moved library's row counts as pinned: "Pin to Quick access" on that folder or disk adds no second row, and unpinning there switches the
  library off.
- Two libraries may point to the same folder (both entries are listed; Home shows one tile), and a library may point to the personal
  folder.
- "Unpin from Quick access" on a library that was never changed hides it as before (hidden places). On a moved or explicitly set one it
  switches the library off (the page shows it unchecked).

## Icons

SVG, PNG or ICO, at most 1 MiB, PNG/ICO at most 2048 x 2048. The kind is told by the content; anything else is refused with a message.
An SVG is read through before anything draws it and refused when it declares a document type with entities or an internal subset, holds a
processing instruction or an `<image>`, refers to anything outside itself, or grows past 20 000 elements (or 64 levels) once its references
are followed. Markers, patterns, masks and filters are not drawn. Only regular files are opened.
The picture is copied into the profile on OK / Apply, so the original file may go away. A profile without custom icons pays one atomic
flag test per painted file item and nothing else.

## Storage

`libraries.json` in the folder of the profile, plus `library-icons/`, written atomically (`QSaveFile`, on the settings writer thread).
A missing, oversized or damaged file means the standard libraries; unknown keys, relative paths, unsafe icon names and refused library
names are ignored. With
everything standard the file is removed. Before writing, the file is read again under a lock and only what this process changed is put over
it, so two processes of one profile keep each other's choices. The file dialog that other programs use reads the same file, follows it
while it is open, and writes it only when a library is unpinned there (`file-dialog-parts.md`, 4.1).

```json
{ "version": 1,
  "order": ["videos", "downloads", "documents", "pictures", "music", "desktop"],
  "libraries": { "downloads": { "name": "Incoming", "path": "/mnt/data/Downloads", "visible": true, "icon": "icon-0123456789ab.svg" } } }
```

## Limits

- The address bar has one icon, on the first crumb. When a long path pushes that crumb behind "...", the custom icon is out of sight too.
- The "This PC" page, the Properties window and the details pane keep the standard folder icon.

Reordering by dragging is done by the list itself (`startDrag` / `dropEvent`): with Qt's own drag of an item view the moved row was
removed after the drop (seen with a real pointer in a private X server; the offscreen platform does not run drags, so the unit test
only covers the drop).

Code: `pcmanfm/explorerlibraries.*` (the one source of truth), `pcmanfm/explorerlibrariespage.*`. Tests: `tests/libraries`.
