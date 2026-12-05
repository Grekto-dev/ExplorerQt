# Wave 27 integration (`phase8/w27-int`)

Four wave 26 branches written separately, merged with `--no-ff` in this order onto `phase8/int` (`d4b2130d`):
`w26-name` (ExplorerQt, `~/.config/explorerqt`, migration, About), `w26-widths` (navigation pane width and per-folder columns, `folder-views.json` v2),
`w26-dnd` (drag and drop, `pcmanfm/explorerdragdrop.*`), `w26-perf` (only `tools/perf` and `docs/perf`).

## Conflicts
Only `pcmanfm/translations/pcmanfm-qt_en.ts` and `pcmanfm-qt_en_GB.ts` (merging `w26-dnd`): the `ours` side, regenerated with `tools/i18n` (see `i18n-l6.md`).
`CMakeLists.txt`, `settings.cpp`, `mainwindow.cpp`, `view.cpp`, `explorercontent.cpp`, `tests/CMakeLists.txt` and `en_catalog.py` merged on their own.

## What the branches did not know about each other
* `tools/perf/*` and `docs/perf/baseline.md` still used the old name (binary, configuration folder, icon cache under the organization folder): now `explorerqt` and
  `~/.local/share/explorerqt/icons-windows`. The `naming-contract` test guards the minimal list of files that may still mention the old name (the migration, its test, the origin documents).
* No test on the branches mentioned another file manager (`no-other-fm-names` passes).

## Semantic integration (`tests/w27int/tst_w27int.cpp`, CTest `explorer-w27int`; `tests/test_w27_origin.py`, `w27-origin-unified`)
`main()` plants, in a private HOME and **before** the application exists, a profile under the old name (settings with the dark theme, Windows icons, default mode and width 236,
`folder-views.json` with the columns of one folder and the "Extra grandes" (Extra large icons) mode of another, `home.conf` 0600, the transfer file from the organization folder and the icon cache), so that the migration to the new name really runs.

| | What is verified |
|---|---|
| a | `settings.conf`, `folder-views.json`, `home.conf` (0600), the icon cache and `transfer-dialog.conf` are in `~/.config/explorerqt` / `~/.local/share/explorerqt`; `WindowsIcons::cacheRoot()` reads exactly there; the width and Home stores use the new profile directory; the old folders stay byte for byte identical (copy, never move). Theme, Windows icons, default mode, per-folder mode, columns and width come back; the window opens with 236 px and the Name column at 310 px. |
| b | The highlight and the drop on the navigation pane hit the right edge of the **restored** width (the point 14 px inside it is the tree, the point just after the handle is the list); move by default, Ctrl copies; Details, Medium icons and List with the restored pane; dragging the separator and, within the 300 ms of the debounce, moving the drag over the pane (spring-load, auto-scroll) and over the list (auto-scroll) does not touch the separator or the column, and the width written is the one the user chose. |
| c | With the Name column narrow (restored from disk), the folder accepts the drop on any visible column; same volume = move, Ctrl = copy; a file is not a target; a folder inside itself is refused. |
| d | About says ExplorerQt 0.1.0, shows the numbers from `explorerorigindata.h` and no old name; `w27-origin-unified` requires `measured_at` to be a descendant of the four tips and to contain the files of each batch. |
| e | Switching the theme live with a drag in progress and About open: the card outline changes (#585858 → #2b2b2b), the label keeps #f9f9f9, the list row and the navigation pane row change to #626262 (and go back to #cce8ff), About repaints. |

## A test that the rename made unstable
`explorer-chrome` (`inactiveTabsHaveNoFillAndActiveTabHasMeasuredCardWidth`) failed **even in isolation** (4 of 5 runs), not only under load: the test's folder came from `QTemporaryDir()`, whose template starts with the
application name, and the tab's long title (`explorerqt-XXXXXX`, random suffix) reaches the middle of the 240 px card, where the test samples the card color: the sample landed on a pixel of a letter of the suffix
(`#d2e5b2`, `#804255`, `#2e2f30` …). With the old name the same sample always landed on the same fixed letter. Fix in the test only: a fixed, short template (`tc-XXXXXX`); 6 of 6 pass. No production code changed.

## Fixes from the independent review of wave 26 (`phase8/w28-fix`)
Findings from `.state/p8/reviews/w26-review.md`, already integrated into `phase8/int`, fixed with a test (behavioral RED, then GREEN). Drag and drop: `docs/fidelity/drag-drop.md`, section "Independent review of wave 26".

| Finding | Fix | Test |
|---|---|---|
| DND-1 high | linear analysis of the URLs + cache per `QMimeData` + per-folder plan | `explorer-dnd`: 50 000 URLs, each event < 100 ms (CPU), analysis done once |
| DND-2 high | Trash / network / phone are accepted again (list of schemes); Trash moves, the rest copy; `recent:` and unknown ones refused | `explorer-dnd`, `nav-ui`, `explorer-ui` (the `eventFilter` contract restored) |
| DND-3 medium | mount table younger than 2 s and real path (links) before comparing; otherwise copy | `explorer-dnd`: two real `st_dev` (`/dev/shm` × disk), a destination that is a link to another drive, a stale table |
| DND-4 medium | "inside itself" also by real path (link to the source / to something inside it) | `explorer-dnd`: links to the source, to a subfolder, to the parent |
| DND-5 medium | Windows does not confirm a drop on the navigation pane: kept; a test that really moves, copies and creates a link (real libfm jobs) | `nav-ui` |
| NAME-1 medium | temporary folder through `mkdtemp` next to the destination (unpredictable name, 0700); removal without following links, only of what the call itself created | `legacy-migration`: a link planted at the old name `<destination>.migrating-<pid>` |
| NAME-2 medium | a root source that is a symbolic link to a folder of the user's own is followed ONCE; links inside the tree are not; the `Report` goes to the log (`qInfo`/`qWarning`: copied, skipped, failures, links followed, non-UTF-8 names) | `legacy-migration` |
| NAME-3 medium | `launcher.{h,cpp}`: the text is LGPL-2.1+ from upstream, the id became `LGPL-2.1-or-later`; `test_licenses.py` compares the id and text of each file (and `debian-copyright` cites both files) | `license-headers` |
| NAME-5 medium | the `.deb` declares `Replaces:` and `Conflicts:` with the package under the previous name (no `Provides:`: it is not a direct substitute, different ids and binary); `Launcher::openFolder` recognizes the new id **and** the old one (`ExplorerLegacyMigration::isOwnDesktopId`) | `user-packaging-contract`, `legacy-migration` |

Low severity (NAME-6 and others):
* **setuid/setgid/sticky** in the migration: implemented (only the `0777` bits are copied), test `specialModeBitsAreNotCarriedOver`.
* **Non-UTF-8 name** in the migration: instead of omitting it, it is copied byte for byte (enumeration is now through `readdir`, names as bytes) and reported in the log.
* **256 MiB ceiling**: the `.h` comment said "the larger tree stays where it is"; the ceiling is the **total of bytes copied in one call** (configuration and data together); the file that would go past it is skipped and listed in `skipped`, the rest is copied. Comment fixed.
* **Not implemented, only documented** (all LOW): no `fsync` before the `rename` (a power loss right afterwards can leave empty files and the migration does not repeat); synchronous copy in the `Application` constructor (no time or entry-count ceiling, only depth 16); `<destination>.migrating-XXXXXX` folders from dead runs are not cleaned up; DND-6 (a read-only folder accepts the drop, the error comes from libfm afterwards); DND-7 (label without elision for long names); WID-1/WID-2/WID-3 (widths).
* **Deliberately left alone**: About's "Página do projeto" (Project page) (`https://github.com/Grekto-dev/ExplorerQt`) gives 404 until the repository is created; the coordinator creates the repository.
* **Known limits of DND-3**: the decision looks at the folder where each source is, not at the item itself (an item that is a mount point is decided by the folder that contains it); with more than 64 different source folders nothing is resolved on disk and the default action is to copy.

