# Filter by column (Details view)

Measured on Windows 11 (build 26300.9711, pt-BR, 100 %, dark; the light theme where said). The week of the reference starts on Sunday and its "today" was a
Saturday. Code: `pcmanfm/explorercolumnfilter.{h,cpp}` (the arrow, the list, the groups), `ExplorerFolderProxy` in `explorercontent.*` (the predicate),
`explorercomputerpage.cpp` (This PC). Test: `tests/content/tst_columnfilter.cpp` (CTest `explorer-column-filter-dpr-{1,1.5,2}`,
`explorer-column-filter-trash`).

## Where
Folders, search results, the Recycle Bin, the Open / Save dialog and This PC: every column title of Details has the arrow. The other view modes have no titles.

## The title
* With the pointer over a title, a 1 px line 15 px before the divider and a small "v". Holding the arrow shows no held-down colour; the list opens when the
  button is let go, and the column is not sorted.
* While the list is open, and after Esc, the column has a 1 px frame, until another title is clicked.
* A filtered column shows a check mark in place of the arrow, always.

## The list
* Under the column, its left border on the line of the arrow, its top on the first pixel under the titles. White in the dark theme too. Rows of 25 px: a check box,
  a picture (our own drawing) and the name of the group; it is as wide as its longest name needs (520 px at most; longer names end in an ellipsis).
* **The check box** filters at once and the list stays. **The name** of a group filters by that group alone and closes the list.
* Groups of one column add up (**or**); different columns narrow (**and**).
* **Esc** undoes what was checked since the list opened. A click outside, or on the arrow again, keeps it.
* Only groups that have items are listed, after the OTHER columns' filters; a column's own filter does not shorten its list. A checked group that another column
  left without items is not listed but stays applied until a box of its column is used.
* Keys: Up, Down, Home, End, Page Up, Page Down; Space checks; Enter does as a click on the name (Enter was not measured). More than 16 groups, or a screen
  edge, give a scroll bar; near the bottom of the screen the list opens upwards.

## The groups
| Column | Groups, in the order of the list |
|---|---|
| Name | 0 – 9 · A – E · F – L · M – R · S – Z · Other. The first letter without its accent (Æ with A, Ø with O); punctuation and non-Latin letters are Other. Folders count by name |
| Date modified / created / deleted | A long time ago (before 1 January of this year) · Earlier this year · Last month · Earlier this month · Last week · Earlier this week · Yesterday · Today · Tomorrow · Next week · Sometime in the future |
| Size | Empty (0) · Tiny (1 – 16 382 bytes) · Small (16 383 – 1 MB) · Medium (– 128 MB) · Large (– 1 GB) · Huge (– 4 GB) · Gigantic · Unspecified (folders) |
| Type, and the other text columns | one group per value, alphabetically |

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

## Cost
No filter: one flag tested per row, nothing classified, nothing built. The list is computed when it is opened. A change of filter makes one new layout that reuses
the places the rows already had (no new sort by name). Release build, one machine under heavy load (load average 37), 50 000 items: list 35–75 ms, a box
55–105 ms, everything selected 275 ms.

## Differences and what was not measured
* In the dark theme Windows draws the check mark of a filtered column black, so it cannot be seen (and the hover plate stops short of it). The app draws it light.
* The resize zone of a divider is Qt's (4 px on each side), so the last 4 px before the divider resize instead of opening the list.
* This PC: the groups, and keeping the filter across view modes, were not measured there; leaving This PC forgets it. Search results, the Recycle Bin and the
  Open / Save dialog: only the arrow was seen there; they follow the folder.
* A date later in the current week than tomorrow (the reference's "today" was a Saturday) goes to "Sometime in the future"; which of "Last week" and "Last month"
  wins at the turn of a month, and the week's first day in other regions (the locale's is used), were not measured.
* Letters other than those in the table (ð, đ, ł, ß) are read as d, d, l, s: not measured.
* The date boundaries are taken when the first box is checked; a filter left on past midnight keeps them until it changes.
* The list has no drop shadow of its own and no calendar (the reference has none either). Columns with several values per item (Authors, Tags) do not exist here.
* A search drops the filter of the folder; leaving the search does not bring it back (not measured).
