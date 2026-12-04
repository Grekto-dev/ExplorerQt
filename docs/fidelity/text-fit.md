# Text that fits (phase 8, item 9)

"No text may be clipped" is verified by measurement, not by inspection: `tests/textfit/` opens every window the app reaches, and
`tests/textfit/textfit.h` compares the text of each widget with the geometry it actually has.

## What is measured

| Widget | Rule (fails if…) |
|---|---|
| `QLabel` (plain text) | one line: text width > usable width, or font height > height; with `wordWrap`: a word wider than the column, or the wrapped lines (only the ink height of the last line, without the leading) > label height. A label with a *buddy* measures the text without the mnemonic's `&` |
| rich `QLabel` (links) | `QTextDocument` with the label's font and margin 0, same rule |
| `…` in the middle of a label | **undeclared** elision (see below) |
| `QPushButton` / `QToolButton` | caption + 4 px > width; fixed-size button: caption + 12 px (6 px of air on each side); button sized by the style: `sizeHint` > real width |
| `QCheckBox` / `QRadioButton` | `sizeHint().width()` > real width (our `ClassicCheck` widgets have their own `sizeHint`) |
| `QTabBar` | text + 10 px > `tabRect`, font height > tab, tab outside the bar (scrolling/clipping) |
| `QGroupBox`, `QComboBox` (not editable), read-only `QLineEdit` | title/text + slack > width |
| `QHeaderView` | text + 10 px > section |
| `QListView`/`QTreeView` (visible rows) | text > cell width minus the style margin (`PM_FocusFrameHMargin`+1 on each side) and minus the icon; with `wordWrap` the wrapped lines > row height |
| Any of the above | the widget is clipped by the geometry of an ancestor (outside the parent's `rect()`), except content of a scrollable area |
| Widgets that paint their own text (`TabStrip`, `PermissionView`, `ElidedLabel`) | publish `TextFitProvider::textFitCells()` (text + the rectangle where it is painted) and are measured like the stock ones |

Outside the measurement (declared): editable `QLineEdit` (scrolls), `QTextEdit`/`QPlainTextEdit` (scroll), menus.

## Declared elision (legitimate long text)

Paths and application names can be longer than the column. They are **elided in the middle** (`…` in the middle, never at the end) and the elision
must be declared, otherwise the audit treats it as clipping:

* label: `ElidedLabel` (in `explorerproperties.cpp`): `text()` is the whole text, the tooltip is the whole text, `textFitCells()` delivers
  `fullText`; **Copy** (context menu or Ctrl+C on the label) puts the **whole** text on the clipboard;
* list/tree item: `ElideMiddle` on the view + tooltip = whole text + `kTextFitElidableRole` (`pcmanfm/explorertextfit.h`) on the item;
  on the Details tab, Ctrl+C copies the rows with the whole values;
* the multi-selection read-only field: text elided in the middle, a `textFitFullText` property and a tooltip with all the names
  (gap: copying from the field copies the elided text; the tooltip has the full list).

## The matrix

`tst_textfit` is one executable; CTest runs it with **DPR 1 / 1.5 / 2 × font 100 / 120 / 150 %** (`QT_SCALE_FACTOR`, `TEXTFIT_FONT_SCALE`
= what a system font adjustment does to the application font): 9 entries `textfit-dpr<d>-font<f>`. Inside each one: **7 locales**
(pt_BR, en_US, es_ES, fr_FR, de_DE, ru_RU, ja_JP, with the app's `.qm` files and `qtbase_*.qm` installed) × **light/dark** (the
application's palette): 8 window families × 14 + the 2 tests of the rules + `initTestCase`/`cleanupTestCase` = 116 cases per entry.

Windows measured: Properties of a `.txt` file (long name and path), an image file (Details tab with the Image group), a folder
(asynchronous count finished) and several items, in all tabs; Permissions (Edit…); Open with (Change…); Folder Options (3 tabs);
About (3 tabs); Preferences (all pages); Connect to server; Hidden shortcuts; standard warnings (confirm, recursive choice,
error). The rules themselves have tests (`auditSeesClippedText` must find 6 synthetic defects, `auditAcceptsFittingText` must accept
text that fits).

### Languages
The app's own windows (Properties, Folder Options, warnings) have Portuguese source text: in the other 6 locales they stay in
Portuguese (what changes is the date/number, `defaultLocale()` now starts from `QLocale()`) and the inherited windows (About, Preferences, Connect,
Shortcuts) change language. "7 available languages" was interpreted as this set; there is no language selector in the app.

## Causes fixed
| Defect | Cause | Fix |
|---|---|---|
| "Acessado em:" (Accessed:) clipped (and "Modificado em:" (Modified:) in the other languages/fonts) | fixed 70 px caption column, fixed 16 px row; Selawik 12 px measures 72 px | columns and heights computed from the text (`reflowGeneral`), captions wrap onto lines as needed and the rest moves down |
| Long dates clipped (`segunda-feira, 23 de novembro de 2026, 19:35:28` = 278 px in 245 px) | fixed-width value with no wrapping | the window widens by up to +40 % for the whole date; on the Details tab the date is short (`ShortFormat`) |
| Location / Object name / "Abre com" (Opens with) clipped on the right | fixed-width `QLabel` | `ElidedLabel` (middle elision, tooltip, full copy) |
| Larger font ignored | `propsFont()` fixed `setPixelSize(12)` and all the geometry was literal | `s = app font pixel size / 12`; every measure of the dialog is multiplied by `s` |
| Permissions: "Gravação"/"Execução" (Write/Execute) clipped | 68 px boxes, `sizeHint` 73–74 px | column width = largest `sizeHint` |
| Open with: app name and caption clipped | fixed-width list and label, label without wrapping | list with declared middle elision, caption with wrapping and computed height |
| Recursive choice: three long buttons side by side | horizontal `QMessageBox`, width = sum | stacked buttons (width = the largest) |
| About: tabs without text and outside the bar | `QTabBar::tab { color:transparent; min-width:176px … }` from the main window's style leaked into **all** `QTabBar`s | rules restricted to `QTabBar#explorerTabs` |
| Hidden shortcuts: descriptions clipped with "…" (ru/de/fr) | 50/50 column with elision | key column with fixed width, window widened until the largest description fits (limited by the screen) |
| Multi-selection: name list clipped | read-only `QLineEdit` with long text | declared middle elision |
| Wave 5: "Executar" (Execute) (Security) with a long caption | `ClassicCheck` only drew one line | `ClassicCheck::setWrapWidth`: the caption wraps, the height comes from the lines; `propertiesExecuteGroup` measures file, folder and several items at every DPR × font |
| Wave 5: status bar with the centered line | central label with no width limit | width limited by the smallest slack up to the margin/mode buttons, middle elision, tooltip and `textFitFullText` (`tests/statusinfo`) |

## Declared gaps
* **"Screen-limited" cases no longer disappear**: the sweep runs on a virtual screen of **1920×1080 logical pixels** at every DPR (1080p at 100 %, 2880×1620 physical at 1.5, 3840×2160 at 2; configuration file of the `offscreen` plugin, `tests/textfit/CMakeLists.txt`), and not on the default 800×600. The `Audit` records each limited case as `Limited` (window, widget, text, problem), never returns silently, and `screenLimitProblems` **fails** it if it is not in the named list `screenLimitNamed()` and counts it against the ceiling `screenLimitCap()`. List and ceiling are **empty/0** in `tst_textfit.cpp`: no limited case today, in the 9 DPR×font entries, in both builds. `theSweepScreenIsAsBigAsARealOne` fails if the virtual screen shrinks; `auditReportsAScreenLimitedCaseAndFailsUnlessItIsNamed` proves the mechanism (RED without a name, RED above the ceiling, green named within the ceiling).
* **Families with a synthetic RED case** (`auditSeesAClippedTextInEveryWidgetFamily`, defective one failed and the same widget fixed accepted): QComboBox, QCheckBox, QRadioButton, QTabBar, QGroupBox, QHeaderView, read-only QLineEdit, QTableView (cell), QTreeView (column), `TextFitProvider` (clipped cell and declared elision without a tooltip), besides the 5 of the old test (QLabel, wrapping QLabel, QPushButton, undeclared elision, child clipped by its ancestor). **QListView**: a list item in list mode grows to the text and the view scrolls, so there is no clipping to measure; it is left out on purpose (the table cell covers the delegate).
* The audit measures text against geometry; it does not compare pixels. Clipping by a paint `clip` inside a custom widget without a `TextFitProvider` is not seen.
* Only the windows listed above were reached; file operation dialogs (copy/delete/conflict) belong to other fronts.
* Folder Options (`ExplorerFolderOptions`) uses a fixed 380×487 size with inner layouts and a fixed 11 px font (it passes the measurement because the source text
  fits in the 3 tabs in the 14 locale×theme combinations of the 9 entries, but it does not scale with the system font the way Properties does): outside the scope of item 8, recorded.

## Middle elision and the "Local" (Location) of Properties (wave 5 integration)

The matrix failed once (`textfit-dpr1.5-font1.5`, ru_RU, "text of 560.1 px does not fit in 557 px") and did not reproduce on repeating: it depended on the **random** name
of the temporary directory that appears in "Local". Root cause: `QFontMetrics::elidedText(..., Qt::ElideMiddle)` measures the two halves
separately, and when the cut falls inside a ligature ("fi", "ff") the joined text comes out wider than requested (up to ~5 px; about 1 name in
10 000). `ElidedLabel::elided()` now uses the device-aware metrics (the same ones as painting and the audit) and shrinks the request 1 px at a time until
the text fits. Deterministic test `elidedLocationNeverOverflowsItsColumnWhateverTheName`: 30 000 seeded names (4242) × 400 widths on the real label
of the real window, across the whole DPR × font matrix; without the fix it fails (2–4 overflows per run) at DPR 1, 1.5 and 2.
