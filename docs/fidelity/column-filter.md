# Filter by column (Details view)

Measured on Windows 11 (build 26300.9711, pt-BR, 100 %, dark; the light theme where said). The week of the reference starts on Sunday and its "today" was a
Saturday. Code: `pcmanfm/explorercolumnfilter.{h,cpp}` (the arrow, the list, the groups), `ExplorerFolderProxy` in `explorercontent.*` (the predicate),
`explorercomputerpage.cpp` (This PC), `explorerfdparts.cpp` (the address of Open / Save). Test: `tests/content/tst_columnfilter.cpp` (CTest
`explorer-column-filter-dpr-{1,1.5,2}`, `-trash`, `-second-monitor`).

## Where
Folders, search results, the Recycle Bin, the Open / Save dialog and This PC: every column title of Details has the arrow. The other view modes have no titles.

## The title
* With the pointer over a title, a 1 px line 15 px before the divider and a small "v". Holding the arrow shows no held-down colour; the list opens when the
  button is let go, and the column is not sorted.
* While the list is open, and after Esc, the column has a 1 px frame, until another title is clicked.
* A filtered column, light theme: a black check mark in place of the arrow, always. **Dark theme: no mark at all** (as on Windows; see the option below): the 15 px of the arrow
  stay the colour of the titles, under the pointer too, and a click there still opens the list. The status bar then gives only the filtered count, so nothing
  on screen says that items are hidden until the list is opened.

## An option beyond Windows: the mark in the dark theme
Preferences > Display > "Mark the filtered column in the dark theme" (`[FolderView] DarkFilterMark`, off by default, in the file only while on). On, a filtered
column of the dark theme has a white check mark in place of the arrow, always, with the line and the plate of the pointer as in the light theme. The light
theme is not changed. It takes effect on OK / Apply in every open window, in This PC and in the Open / Save dialog; an Open / Save dialog of another process
follows the settings file. Reset everything turns it off.

## The list
* Under the titles, its left border on the line of the arrow. White in the dark theme too. 1 px border, 2 px above and below the rows, rows of 21 px: a check
  box of 13, a picture (our own drawing) and the name of the group; as wide as its longest name needs (520 px at most; longer names end in an ellipsis).
  A 4 px shadow right and below (only with a compositor).
* **The check box** filters at once and the list stays. **The name** of a group filters by that group alone and closes the list.
* Groups of one column add up (**or**); different columns narrow (**and**).
* **Esc** undoes what was checked since the list opened. A click outside, or on the arrow again, keeps it; a click outside on a file or on a title also
  does its work there.
* Only groups that have items are listed, after the OTHER columns' filters; a column's own filter does not shorten its list. A checked group that another column
  left without items is not listed but stays applied until a box of its column is used.
* Keys: Up, Down (and Home, End, Page Up, Page Down) move the highlight; Space checks; a letter goes to the next group that starts with it; Enter closes and
  keeps the checks, or takes the highlighted group alone when none is checked.
* Keyboard to the titles (folder windows): Tab from the list reaches them, at the column used last; Left / Right walk them around; Down opens the list;
  Space and Enter sort and give the keyboard back to the list.
* A long list reaches the end of the work area and scrolls (the wheel moves by the system's lines per notch, or by the numbers of Preferences when the user chose their own; a pale 16 px track with a 2 px thumb, 6 px with
  arrows under the pointer). At the bottom of the screen it does not open upwards: it gets shorter (9 rows at least), then moves up over the titles. At the
  right edge it slides in.

## The groups
| Column | Groups, in the order of the list |
|---|---|
| Name | 0 – 9 · A – E · F – L · M – R · S – Z · Other. The first letter without its accent (Æ with A, Ø with O); punctuation and non-Latin letters are Other. Folders count by name |
| Date modified / created / deleted | A long time ago (before 1 January of this year) · Earlier this year · Last month · Earlier this month · Last week · Earlier this week · Yesterday · Today · Tomorrow · Next week · Sometime in the future |
| Size | Empty (0) · Tiny (1 – 16 382 bytes) · Small (16 383 – 1 MB) · Medium (– 128 MB) · Large (– 1 GB) · Huge (– 4 GB) · Gigantic · Unspecified (folders) |
| Type, and the other text columns | one group per value, alphabetically |
| Folder (search results) | `name (path of its parent)` |
| This PC: Total Size | 0 – 16 GB · 16 GB – 80 GB · over 80 GB · Unspecified |
| This PC: Free space | tenths, `10% - 19% free` · Unspecified |

## What happens to it
| Action | The filter |
|---|---|
| Refresh, sorting, the other view modes | stays (and applies in the modes without titles) |
| Back / Forward to the folder | comes back with that entry of the history |
| Up, or going to the folder again; another tab or window | not filtered |
| A new file that does not match / that matches | not shown / shown at once |

* **The selection is cleared** by any change of the filter, also for items that stay in sight, and it does not come back. Ctrl+A takes what is shown. So Delete,
  Cut, Copy and a drag never reach a hidden item; a selected item renamed out of the filter leaves the selection with the list.
* The status bar counts what is shown. A filtered folder that runs out of matching files says it is empty; only the filtered column still opens a list.
* Open / Save: the address gets one more piece, the name of the checked group.

## Cost
No filter: one flag tested per row, nothing classified, nothing built. The list is computed when it is opened. A change of filter makes one new layout that reuses
the places the rows already had (no new sort by name). Release build, machine under load (load average 16–23): 10 000 items, list and box 10–20 ms; 50 000
items, list 34–85 ms, box 54–111 ms, box with everything selected 69 ms.

## Differences from Windows
* Search results: Windows leaves the search when a box is checked (taken as a defect); here the results are filtered. Its raw type names are not copied either.
* Home and End in the list do not check the box (on Windows they do, and the files do not always follow).
* An empty folder that gets its matching files back updates the count (on Windows it stays at "0 items").
* A click outside is repeated only on the files and the titles, never on a command; a drag cannot start from that press.
* The resize zone of a divider is Qt's (4 px on each side), so the last 4 px before the divider resize instead of opening the list.
* No "Calculating filters..." row: the list is ready when it opens.
* At 200 % the whole list scales (the reference, switched live, scaled only in part).
* Several groups checked, in Open / Save: the address lists their names.

## Not measured
* Dates when today is not a Saturday (a date later in the current week than tomorrow goes to "Sometime in the future"), and which of "Last week" /
  "Last month" wins at the turn of a month. The first day of the week is the locale's.
* This PC: drives over 80 GB, and keeping the filter across view modes; leaving This PC forgets it.
* Columns with several values per item (Authors, Tags) do not exist here. Letters ð, đ, ł, ß are read as d, d, l, s.
* The date limits are taken when the first box is checked; a filter left on past midnight keeps them until it changes.
* A search drops the filter of the folder; leaving the search does not bring it back.
* Keyboard to the titles in Open / Save and This PC (not offered here).
