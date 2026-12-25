# The default view and sort of folders

**Preferences > Folders > Default folder view**: the view mode (the names of the View menu, only the ones a folder can have), what to sort by (Name, Date modified, Type, Size) and the order (Ascending, Descending), with **Restore default**. Applied with OK / Apply.

Until 0.4.1 there was no such choice: the last mode picked in *any* folder, and the last sort, became the ones of every folder without a choice of its own, so opening a picture folder in large icons changed all the others.

## Rules

1. A change made inside a folder (View, Sort, a click on a column header, the status bar buttons) is about that folder only. It is stored in `<profile>/folder-views.json` (`w22-view-theme-filter.md`) and never changes the default.
2. The default is what a folder shows when nothing was adjusted there. The view and the sort are separate: a folder that remembers only a mode takes the default sort, and the other way round. Remembered columns (`persistent-widths.md`) are neither.
3. A folder with settings of its own (**Preserve Settings for This Folder**, or inherited from a parent) never follows the default.
4. Applying a new default changes the open tabs of every window that show a folder nobody adjusted, at once. The adjusted ones stay. Following the default writes no entry.
5. Places with rules of their own do not follow it: This PC and Home have their own views; the Recycle Bin opens in Details by name (its columns are the point of it) until it is adjusted; the results of a running search keep their view and their order by relevance, and the folder takes the new default when the search ends.
6. *Folders first*, *Hidden last*, *Case sensitive* and *Show hidden* have no per-folder store and stay global, as before.
7. The default view uses the icon sizes of Preferences > Display; a mode picked in a folder has the size its name says.

**Remember each folder's view settings** (Folder Options > View) turned off: no folder counts as adjusted. Every folder opens with the default, a change lasts until the tab leaves the folder, and a new default reaches every open folder (the ones of rule 3 excepted). What was remembered before is not erased: it is back when the option is turned on again. The page says so. Pressing OK in Preferences without touching the default changes no open folder.

**Folder Options > View > Apply to Folders** makes the view *and* the sort of the current folder the default, and forgets the choice of every folder. It is disabled in This PC, Home and the Recycle Bin. **Reset Folders** forgets the choice of every folder and the columns; the folders then show the default chosen in Preferences, which it does not change (until 0.4.1 it went back to Details).

## Factory default

`Settings::factoryFolderViewDefault()` in `pcmanfm/settings.cpp` is the only place that says it: Details, by name, ascending.

Measured on Windows 11 with new folders, never opened before: a common folder opens in Details, by name, ascending, not grouped. Windows also has templates, which this app does not: a folder with only pictures (or videos) opens in large icons, and Downloads is sorted and grouped by date modified, newest first. Here those folders open with the same default as the others.

## Storage

`settings.conf`, `[FolderView]`: `DefaultView` (`xl l m s list details`), `DefaultSortColumn` (`name mtime type size`, or another column taken by Apply to Folders), `DefaultSortOrder` (`ascending descending`), and `DefaultIconSize` (px) when **Apply to Folders** was used at a size between two modes (`ctrl-wheel-zoom.md`). A key is in the file only while its value is not the factory one, so a profile that never chose anything follows the factory default of the version it runs.

The keys of 0.4.1 and older (`Mode`, `ExplorerMode`, `SortColumn`, `SortOrder`) say what was used *last*, not what the user wants as a default. They are not read, not written and not removed. An upgraded profile starts at the factory default; its `folder-views.json` is used as it is.

## Several processes of one profile

- A process writes the three keys only when it changed them, and a missing key is not "put back" by a process that still holds another value (`Settings::saveFile`).
- Opening a folder, and opening the page in Preferences, starts with one `stat()` of `settings.conf`; a default saved by another process is used from then on (`Settings::refreshFolderViewDefault`, the same mechanism as the classic context menus). Folders already open there stay as they are.
- `folder-views.json` used to be written whole from the memory of each process, which lost the folders adjusted elsewhere (they would now follow the default). A process now reads the file again when another one replaced it, before using or writing it. The write itself takes a lock on the folder of the profile (`flock`, no lock file, on the writer thread), looks at the file once more and puts only the folders that changed here over it, so two choices made at the same instant are both kept. A file emptied or damaged by something else has nothing to merge with: the process that writes next saves what it remembers.

Tests: `tests/content/tst_viewdefault.cpp` (starts on a profile in the format of 0.4.1), `tst_viewpersist.cpp`, `tests/options`.
