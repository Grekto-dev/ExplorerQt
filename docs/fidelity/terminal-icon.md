# The icon of "Open in Terminal"

One drawing of our own (`icons/clean/svg/terminal*.svg`, role `terminal`), the same in every menu that offers the command, in both icon themes and in
both colour schemes. Rules of the process: [icon-cleanroom-process.md](icon-cleanroom-process.md); provenance, with the sha256 of each capture used:
`icons/clean/provenance.json`. The captures are not in the repository.

## What Windows 11 shows (measured on the reference VM, 2026-12-25)

- The coloured icon of the Windows Terminal application, not a line glyph like its neighbours. The classic and the modern menu, light and dark, draw the
  same foreground pixels; only the corner pixels differ, because they are blended with the menu.
- 100 %: a 16 x 16 box, ink 16 x 12 (rows 2 to 13). Title strip: 2 rows. Window: a diagonal grey gradient, `#4D4D4D` at the top left to `#353535` at the
  bottom right, no outline. `>`: columns 2 to 5, rows 6 to 11. `_`: 5 x 2 px at column 7, row 10. Prompt colours `#BABABA` to `#E5E5E5`.
- 200 % (light, modern menu): a 32 x 32 box, ink 32 x 24, title strip 4 rows, `>` 9 x 14 px with round ends, `_` 10 x 3 px.
- Not measured: the menus at 125 % and 150 %, and the dark menu at 200 %. The `@20` and `@24` drawings are derived from the 16 and 32 px measurements.

## What is ours

| File | Device size | Frame | Title bar | Source of the proportions |
|---|---|---|---|---|
| `terminal@16.svg` | 16 (100 %) | 16 x 12 | 2 | measured at 16 px; typed for the pixel grid |
| `terminal@20.svg` | 20 (125 %) | 20 x 15 | 3 | derived |
| `terminal@24.svg` | 24 (150 %) | 24 x 18 | 3 | derived |
| `terminal@32.svg` | 32 (200 %) | 32 x 24 | 4 | measured at 32 px |
| `terminal.svg` | any other | 36 x 27 of 36 | 5 | measured at 32 and 36 px |

Same frame, gradient and prompt position as the reference. **Different on purpose**, because these two details make the reference the mark of Windows Terminal:

- the title strip is one plain tone (`#909090`), not three grey segments. `#909090` keeps 3:1 on the light menu (`#F9F9F9`) and 4:1 on the dark one;
- the `>` is one tone (`#DEDEDE`), not a light and a dark arm, and has no shadow.

There is no `.dark.svg`: the reference does not change with the scheme.

## Where it is drawn

`ExplorerIcons::hasRedrawnArt("terminal")` is true in **both** icon themes. It was the first redrawn role shared with the Fluent theme, which has no glyph for it (the commands of the selection followed, [image-actions.md](image-actions.md)): until
0.4.1 the classic menus of files and folders, the navigation pane menu and the This PC menu showed no icon on this row in Fluent.

| Place | Path |
|---|---|
| Folder and background, classic and modern menu | `menuIcon()` (`view.cpp`), `decorate(..., "terminal")` (`explorercontextmenu.cpp`) |
| Folders and files selected together, classic menu | `styleFileMenuImpl` (`explorercontextmenu.cpp`) |
| Navigation pane | `ExplorerNavMenu::buildMenu` |
| This PC, with Shift | `ExplorerComputerPage::buildContextMenu` |

The context menu editor shows no icons on the built-in rows and the command bar has no such button. **Tools > Open in Terminal** (`actionOpenTerminal`) still asks the
icon theme of the system for `utilities-terminal`.

## Tests

`tests/icons/tst_terminalicon.cpp` (CTest `terminal-icon`, `terminal-icon-dpr-1.5`, `terminal-icon-dpr-2`) opens the real menus in both icon themes and both schemes and
compares the picture on the screen with the SVG file rendered by the test at the device size; it also measures the contrast on the open menu (title bar on the menu
3:1 or more, prompt on the window 7:1 or more) and checks that the title bar is one tone.
