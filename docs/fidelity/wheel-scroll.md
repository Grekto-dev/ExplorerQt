# The mouse wheel

How far a turn of the wheel goes and how it gets there, without Ctrl (with it: `ctrl-wheel-zoom.md`). Measured on Windows 11 (build 26300.9711, 100 % scale): positions read from UI Automation before and after every notch, frames recorded with Desktop Duplication. Code: `pcmanfm/explorerscroll.*`, one filter for all areas, asked before the list and libfm. Tests: `tests/content/tst_wheelscroll.cpp` against the numbers in `tests/content/wheel-scroll.json`, `tests/computer`, `tests/transient`.

## Lists of files and the navigation pane: a jump

Windows does not scroll its lists smoothly: 64 of 64 notches, in eight view modes, were at their final place in the first frame that changed.

- A notch is **three rows** (`SPI_GETWHEELSCROLLLINES`; here `QApplication::wheelScrollLines()`, 3 unless the desktop says otherwise): three lines in Details, three rows of the grid with icons.
- Never more than **the rows that are whole on the screen, less one**, and at least one. Extra large icons go one row, large ones three, two or one with the height of the window.
- **A whole row at the edge the list moves towards**: down, the row it goes to ends at the bottom; up, it begins at the top. So the first notch of each direction is a little shorter. Up to the first row shows the margin above it as well.
- **List**: one column a notch whatever the number of lines, the column at the left, in both directions.
- Parts of a notch add up to 120, and what is beyond a whole notch is thrown away (150 is one notch, 240 are two). The other direction starts again. Waiting does not.
- Fast notches add up; the limit is per event. At the end the list stops, without an effect.
- Shift and Alt change nothing. Tilting the wheel does nothing.
- The pointer decides, not the focus: the items, the empty area, the header and its empty part, the scroll bar.
- The row under a pointer that rests is lit in the same frame.
- The navigation pane: three rows of 32 px, the row it goes to at the top both ways, so 102 px for the first notch with the margin of 6.

519 measured steps (eight modes, six heights, 0 to 10 lines and a screen a notch) are reproduced within 2 px.

## A page in the lists of files: a glide

PageDown, PageUp and the track of the scroll bar, in the main window and the Open/Save dialog. In a straight line in 167 ms (+-15), also with the animations of the desktop off.

- **PageDown** with the current item before the last whole row goes to that row and scrolls nothing. The next one goes by the whole rows less one, with the row of the new item at the bottom. PageUp is the same towards the top. (In List, columns.)
- **The track**: all the whole rows, the next one at the top. Held, the second page comes 440 ms after the first and the others one after the other.
- Pages add up: three PageDown 60 ms apart end three pages further. A notch of the wheel on the way leads to its new place, still gliding.
- The current item and the selection are right when the key is pressed, not when the list arrives. Shift selects from where Qt would begin.
- Home, End, the arrow keys and the arrows of the scroll bar jump.
- *Custom* in Preferences: glides or not, and how fast, with the smooth scrolling chosen there.

libfm scrolls List and small icons to a new current item one turn of the event loop later; the scroll bar is held still for that turn (`Area::holdStill`), no patch of libfm.

## Home, details pane, suggestions of the address bar: a glide

The newer pages of Windows go by **15 % of their height** a notch, whatever the lines, and any part of a notch counts (a delta of 40 is a third). They glide, slowing down: `1 - (1 - t)^2` in 260 ms (+-40). Notches on the way add up; the other direction starts from where the page is. The 15 % were worked out from three areas (50 px of 330 twice, 56 of 372).

## Preferences > Display > Mouse wheel scrolling

### Smooth scrolling (off by default)

The box at the top of the group brings back the scrolling of 0.6.0 and older (*Before*, below), for who liked it better. Ticked:

- The wheel, PageDown, PageUp and the track of the scroll bar do what they did then, in every area and in the Open/Save dialog: nothing of `explorerscroll.cpp` takes them. The navigation pane and the suggestions of the address bar go by whole rows again.
- The other choices of the group wait, disabled, with their values; they are in force again when the box is unticked.
- It counts with OK / Apply in every window, in another running process of the profile and in an Open/Save dialog that is already open.
- The setting is `SmoothScrolling` of `[FolderView]`, in the file only while on. Nobody starts with it on, whatever was chosen in 0.6.0.

Compared with the installed 0.6.0 by the same harness (private X server, real wheel, keys and clicks, the pixels of the window): the same distances, the same number of frames and the same times within a few ms in Details, the four icon sizes, List, the pane, Home, the details pane, the suggestions, the Open/Save dialog, PageDown/PageUp and the track. This PC had too few drives there to scroll; `tests/computer` checks it.

### Same as Windows and Custom

*Same as Windows (default)* is the above. *Custom* has the lines per notch (1 to 20) or one screen, whether the movement is animated (*Animate scrolling*) and its speed. It counts for every area and window at once, and for the Open/Save dialog that opens next.

- The lines follow the same rule, with its limit and its edges. List stays at one column a notch. On the newer pages a line is a row of Home, 20 px in the details pane, a suggestion.
- One screen: all the whole rows, the next one at the top. Windows glides there, in a straight line in 167 ms; so do the lists here with smooth scrolling at normal speed. Slow takes twice the time, fast half.
- The glide goes by the clock: a slow machine shows fewer places on the way and arrives in time, at the exact place. The timer runs only during it.
- Meanwhile: a key or Ctrl + wheel counts from its end; a click, a drag of the scroll bar, another folder or another mode ends it where it is; a list that gets shorter brings the end nearer.
- The settings are `WheelScroll`, `WheelLines`, `WheelPage`, `WheelSmooth` and `WheelSpeed` of `[FolderView]`, in the file only while they differ from the default, and written together, so another process of the profile that saves something else does not undo a part of them. The group took the place of the check box that turned the smooth scrolling off. Who had it off has *Custom*, 3 lines, not smooth; `ScrollPerPixel` is still written for 0.6.0.
- The animations setting of the desktop changes nothing here: neither does the one of Windows.

## Mice and touchpads

A finger on a touchpad moves the content with it, pixel by pixel, without steps or glide. A `pixelDelta` alone does not say it is one: on X11 with libinput a plain wheel has a `pixelDelta` of 120 a notch. The scroll phase, the type or the name of the device say it. X11 gives no usable pixels, so there 120 of the angle are worth a notch, in as many parts as they come. (Touchpads were not measured on Windows and not tried on a real one here.)

## Before

0.6.0 used the smooth scrolling of libfm: 15 frames of 20 ms in a straight line, 300 ms (400 with extra large icons, 20 frames), later when the machine was busy. *Smooth scrolling* in Preferences brings it back.

| a notch, window of 1120 x 650 | Windows | 0.6.0 | now |
|---|---|---|---|
| Details | 3 rows (84 px), at once | 81 px in 310 ms | 84 px, at once |
| Extra large icons | 1 row | 157 px, half a row, in 400 ms | 1 row, at once |
| Large icons | 1 to 3 rows, as fit | 164 px in 290 ms | 1 row at this height, 164 px, at once |
| Medium icons | 3 rows | 318 px in 310 ms | 3 rows, 318 px, at once |
| List | 1 column | 1 column (146 px) in 290 ms; over the scroll bar, 3 columns at once | 1 column (about 155 px), at once |
| PageDown, PageUp, the track | a page in 167 ms | a page, at once | a page in 167 ms |

(0.6.0 measured again on an idle machine. An earlier version of this table said that a notch in List jumped three columns: the pointer of that run rested on the scroll bar.)

## Different from Windows

- Small icons flow in columns in this application (`A09_VIEW_MODES_WIRING.md`): a column a notch, as in List. On Windows they flow in rows, three a notch.
- The rows are as high as they are here (large icons 164 px, not 117), so the px differ where the rows do.
- Tilting the wheel over Details with a horizontal scroll bar moves it sideways. Windows was measured without that bar.
- A page glides in the lists of files only: the navigation pane and the newer pages were not measured for it, and jump as before.
- Ctrl+PageDown and Ctrl+PageUp change tabs in the main window, as they did; in the Open/Save dialog they move the current item alone.
- While a name is being edited the list stays where it is; not measured on Windows.

Not measured on Windows: the drop-down of the address bar (it goes one row a notch here, as before), Save As, long menus, scale factors other than 100 %, dialogs with lists of their own (these keep the wheel of Qt).
