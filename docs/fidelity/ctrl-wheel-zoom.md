# Ctrl + mouse wheel: the size of the icons

Ctrl + wheel over a list of files makes the icons bigger (away from the user) or smaller; below the smallest icons come List and Details. Measured on Windows 11 (build 26300.9711, 100 % scale), view mode and icon size read after every notch. Code: `pcmanfm/explorerzoom.*` (the rule, the wheel, what stays), `TabPage::zoomBy`, `View::beginZoomStep` / `endZoomStep`, `ExplorerFdView::zoomTo`. Tests: `tests/content/tst_ctrlwheel.cpp`, against the measured numbers in `tests/content/ctrl-wheel-zoom.json`.

## The sequence

From the top: icons of 256, 239, 223, 207, 193, 180, 168, 156, 145, 136, 126, 118, 110, 102, 95, 89, 83, 77, 72, 67, 62, 58, 54, 50, 47, 44, 41, 38, 35, 33 px with the name below; 31, 29, 27, 25, 23, 22, 20, 19, 18, 17, 16 px with the name beside; List; Details; Tiles; Content. It stops at both ends. On the way up the smallest sizes are 16, 18, 20, 22, 23, 25...

One rule gives all of it: position *p* of 0 to 78 is `16 * 16^(p / 78)` px, rounded up, and a notch is two positions from the last position that is not bigger than the size of now. It reproduces the 482 transitions measured (every size from 16 to 256, up and down). The named sizes 48 and 96 are not on the way down from 256 (it passes 47 and 95); the wheel does not snap to them.

| | Windows | here |
|---|---|---|
| Tiles, Content | the last two stops | folders do not have these modes: the way ends at Details. This PC has them |
| This PC | the same sizes as a folder | its eight named modes, one per notch: the page has a layout per mode and no sizes in between |
| Large icons | 96 px | 96 px, the icons drawn 10 % bigger, as before (`icon-sizing.md`); the enlargement fades out towards 48 and 256 px. Checked in the pixels: from 33 to 256 px a folder, a picture and a file are drawn bigger at every notch, also at 95, 96, 102 and 239, 256 |

## The wheel

- Windows makes one step per wheel message, whatever its delta: 30 and 600 alike. Here a whole notch (120) or more is one step, and smaller deltas add up to 120 first: on Linux a high resolution wheel or a touchpad sends many small ones for one turn. What is left over is dropped when the direction changes, when Ctrl is released (known only while the window has the keyboard), after one second of rest and at the end of a touchpad gesture. The momentum after a gesture does nothing.
- Ten messages with nothing between them were two steps on Windows (it joins the ones that wait). Here every notch counts; the ones that wait are made in one layout.
- Ctrl alone or with Shift and Alt does the same. Without Ctrl the wheel scrolls as before. A sideways wheel does nothing with Ctrl.

## Where

The pointer decides, not the focus: the items, the empty area and the margin, the scroll bars and the header of Details. The navigation pane, the bars, the tabs, the status bar and the details pane do nothing, nor does Home. An empty folder stays as it is. It works in folders, the results of a search, the Recycle Bin, This PC and the list of the Open/Save dialog. A name being edited is saved first, as with a click beside it; when a question comes up about the new name (it exists already), the size stays as it is. Nothing changes while a file is being dragged.

Different from Windows: while a menu is open the wheel belongs to the menu (on X11 it holds the pointer), and while the left button draws a selection rectangle Ctrl + wheel goes on scrolling (Windows changes the size in both cases). The scroll bar of This PC only scrolls.

## What stays

- The selection, the current item and the focus, also into and out of Details.
- The place: Windows keeps neither the item under the pointer nor the selected one in place. Within a layout it scales the scroll position with the height of the rows around one edge of the list, and the last scrolling says which: scrolled down (wheel, PageDown) the bottom one, `new = (old + K) * row' / row - K`, *K* being the height of the list below the top of the first row; scrolled up, or the scroll bar dragged either way, the top one, `new = old * row' / row`. A list at its top stays there. Arrow keys and the like were not measured; here the direction in which they moved the list decides. Another layout (icons, small icons, List, Details) starts at the top. The same here; small icons flow in columns in this application (`A09_VIEW_MODES_WIRING.md`), so there the rule goes by the width of the content.
- A row of small icons grows a pixel for each pixel of the icon.

## Menu, status bar, memory

- The View menu, and the one of the context menu, mark the biggest named size that is not bigger than the size of now: 239 px is "Large icons", 95 "Medium icons", 47 "Small icons" (which has the name below from 33 px on). The buttons of the status bar are pressed in Details and at exactly 96 px, and lead there. ("Large icons" used to lead to the 48 px of the old icon mode.)
- The size is remembered for the folder, exactly, and for no other. `folder-views.json` has it in the optional field `px` beside `mode`; the version of the file stays 2. A file of 0.5.0 is used as it is. 0.5.0 reads a new file, shows the marked mode, and leaves the sizes in between out when it writes the file.
- The file is written once, 300 ms after the last notch, or when the application ends. Several processes of one profile keep each other's sizes, as with the columns.
- A choice in the View menu goes back to the size of the mode. **Apply to Folders** takes the size along (`[FolderView] DefaultIconSize`); **Reset Folders** forgets the sizes with the rest.
- The size of the results of a search is not the one of the folder, which has its own view back when the search ends.
- The Open/Save dialog remembers the size per folder too, apart from the application, as on Windows: in `file-dialog-views.json` of the profile (the format of `folder-views.json`). Only a turn of the wheel writes it, and only for a caller that gave a `--remember-key` (the portal does), under the rules of `file-dialog-windows.json`: a folder and a file that are the user's and that nobody else can write. (A profile folder of mode 775, what umask 0002 of Mint and Ubuntu makes, is fine when its group is the user's private one: the primary group, with the name of the user and no other member.) Without a key, or with "Remember each folder's view settings" off, no path is written and the size lasts while the dialog is open. The file holds the paths of the folders where the wheel was turned, which the dialog did not store before. A choice in its view menu is still for the dialog that is open, except in a folder that has a size: there it goes over it. "Extra large icons" of the dialog are 128 px (`file-dialog-parts.md`); the wheel goes on to 256.

## Pictures and time

libfm drops the thumbnails of a size and loads them again at every new one. While the wheel turns nothing is loaded: the pictures that are there are drawn at the new size. 200 ms after the last notch the final size is loaded, for the items on screen, and each old picture stands in until its own arrives. The list is not made again for a size, and nothing runs at rest.

A step is one layout of the list, also into another mode, and once more when a scroll bar comes or goes. (A new list used to be laid out five times: once for its style, twice for its sheet, when it was shown and at the end.) A picture that arrives in List or Small icons paints its item. Before, also in 0.5.0, each one laid all the items out again, and that layout asked for the picture of every item: all the pictures of the folder were loaded, one full layout for each. Release, 3000 photos, ten notches up from Details: 286 layouts of 6.1 s together before, 14 of 0.18 s now; the longest pause of the interface went from 100 to 48 ms.

Not measured: scale factors other than 100 %, a network place with items, Save As, the place in a list after the arrow keys, in groups or with rows of different heights.

## Resting the pointer, when one click opens

With "one click opens", libfm selects the item on which the pointer rests. It also counted from the hover events Qt sends when the items move under a still pointer, so a turn of the wheel (with Ctrl, and without it in 0.5.0 too) put one more file in the selection, and Delete took it. `ExplorerHoverSelect` lets libfm's clock run only after the pointer moved to another place of the screen since the last turn of the wheel, scroll, change of size, mode or layout. The item and its place are looked at again when the clock ends. The same in Open and Save.

A menu that closes counts as such a change too: with the pointer left on one of three selected files, Esc used to leave only that one selected (0.5.0 as well). libfm keeps its clock to itself, so it is recognised as the active timer with our delay that the view gets while libfm handles a hover event. The view has other timers, and one of them (the end of a turn of the wheel, which lets the pictures load) was once taken for it.

A size is taken from a file only when its mode has it (`ExplorerZoom::sizeIn`: 77 px are medium icons). 0.5.0 changes `DefaultView` and leaves a `DefaultIconSize` it does not know; that size counts for nothing and the next save takes it out.

## The menu and the shortcuts

View, its shortcuts and the buttons of the status bar take the way of the wheel (`TabPage::chooseViewMode`): the selection, the current item and, in the same layout, the place in the list stay. 0.5.0 dropped the selection between Details and the other modes. Unlike after the wheel, the list gets the focus and the pictures load at once.
