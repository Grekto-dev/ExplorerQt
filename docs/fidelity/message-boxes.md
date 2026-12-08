# Windows 11 message boxes — the `ExplorerMessageBox` engine (Wave 8, batch L1)

Author: Grekto. Code: `pcmanfm/explorermessagebox.{h,cpp}` (engine, panel, filter), `pcmanfm/explorerdialogchrome.{h,cpp}` (frame: title strip, X, border, shadow, buttons).
Tests: `tests/msgbox/` (`tst_msgbox`, 12 CTest entries `msgbox-dpr-*` (3) and `msgbox-textfit-*` (9) + 3 optional `msgbox-x11-*` in a PRIVATE Xephyr).
VM measurements (Windows 11 pt-BR, 100%, DPI 96), outside Git in `.state/p8/w8-ref/`:
- **M-A** — `MessageBox()` 4 icons × 4 button sets × light/dark, keyboard behaviour (`light/_behavior/behavior.tsv`).
- **M-B** — delete confirmations "Excluir Arquivo / Pasta / Vários Arquivos" (Delete File / Folder / Multiple Items).
- old refs (`.state/p7/ref`, copydlg) for "Renomear" / "Renomear Arquivo" (Rename / Rename File) (`Shell` profile).

Convention of the **status** column: **MEDIDO** (measured: captured in the VM: M-A, M-B or old ref) · **INFERIDO** (inferred: derived from a neighbouring measurement, or a project choice) · **NÃO MEDIDO** (not measured: no data; the value used is a declared assumption).
All coordinates in logical px at 100%, relative to the top-left corner of the **visible frame** (without the shadow margin); "client" = below the title strip (client = frame − 31 px in y, −2 in x).

## 1. Profiles

| profile | what it is | buttons | colour | position | Esc / X | default button with no declaration |
|---|---|---|---|---|---|---|
| `Win32` | `MessageBox()` — errors, warnings, information, Yes/No questions. It is what the **filter** applies to every existing `QMessageBox` | 75×23 (drawing 73×21) | **same light and dark** (the Windows MessageBox does not darken; MEDIDO) | centred on the **monitor**, not on the owner (MEDIDO: the owner moved, the box did not) | OK alone: closes as OK · OK/Cancel, Yes/No/Cancel: Cancel · **Yes/No without Cancel: nothing closes, X disabled** | **first button** (Yes), any icon |
| `Confirm` | "Excluir Arquivo / Pasta / Vários Arquivos" | 89×26 (drawing 87×24), 12 px between them | body and footer equal: `#F0F0F0` / `#2C2C2C`; follows the app theme | centred on the owner window (MEDIDO) | **Esc and X = No** (Windows "Não") (MEDIDO, `*.answer.txt`) | the declared one; **Yes** in "Excluir Arquivo" (MEDIDO) |
| `Shell` | "Renomear" / "Renomear Arquivo" (TaskDialog) | 66×21 | follows the theme; footer with a `#DFDFDF` line | over the owner | Esc / X = No (X works; old ref) | the safe one: No in Warning/Critical with Yes |

## 2. Esc / X rule — diagnosis of the `escapeButtonRules` test

The test failed with `resolvedEscapeId() == 65536` (No) where it expected −1 for `Question` Yes/No. Two distinct causes, both fixed:

1. **The test was wrong about the profile.** `baseSpec()` returns the `Spec` with the *default* profile (`Shell`), and the "Yes/No does not close" rule belongs only to **Win32**: the code already distinguished (`profile == Win32 → -1`), but `Shell` closes with the only negative button (Rename File has a working X; M-B measures Esc = No on Delete File). The test now asks for the profile explicitly (`Win32` → −1, `Shell` → No) — the Win32 assertion was **not relaxed**.
2. **A real bug, hidden behind the test: Qt's `QMessageBox` closes Yes/No with No.** Measured here (Qt 6.8.3, isolated probe): `QMessageBox(Yes|No)` + Esc → closes, `result()==65536`. Windows (M-A, `behavior.tsv`: `b-YesNo-Esc`, `b-YesNo-AltF4` → "janela ainda aberta" (window still open), X disabled) does **not** close. The panel already disabled the X, but the Esc key and `close()` reached the real `QMessageBox`, which closed. The filter now intercepts `KeyPress(Esc)` and the **spontaneous** `Close` (a window manager request: Alt+F4) of the dressed box and applies `Spec::resolvedEscapeId()`: −1 → consumes (nothing happens); id → clicks the corresponding button. A `close()`/`reject()` coming from code is **not** blocked (the first version blocked it and hung 12 `textfit-*` tests and some `*-ui` tests of the gate, whose `withModal` dismisses the Yes/No `QMessageBox` with `reject()`; test `codeCanAlwaysDismissABoxWithoutAnEscapeButton`). Tests: `yesNoHasNoEscapeInTheWin32BoxButAShellBoxClosesWithNo` (real Qt box) and `msgbox-x11-*` (Esc **and Alt+F4** on a Yes/No box in a real X11 window: it stays open; Enter → Yes).

Esc in the other combinations (MEDIDO, M-A): OK → OK; OK/Cancel, Yes/No/Cancel → Cancel; Alt+F4 likewise. Enter → default button; Space → focused button; **single-letter key = accelerator** ("N" → Não, "S" → Sim, without Alt; `pressMnemonic`); Tab moves the focus (and the "default" in Win32).

## 2b. App policy for the existing Yes/No questions (integration w9) — Esc audit

The Win32 rule ("Esc ignored, X disabled" on Yes/No without Cancel) is the measurement of Windows' `MessageBox()`. Applied to the boxes the app
already had, it took Esc away from questions that have always closed with **No** (Qt's `QMessageBox` does that). None of them did anything destructive on
Esc — the effect would only be "Esc does not close" —, but Esc must remain the safe way out. That is why `Application` turns on
`ExplorerMessageBoxFilter::setYesNoEscapeIsNo(true)`: a **two-button Yes (YesRole) / No (NoRole) box, without Cancel and with no declared
escape**, closes with **No** on Esc and on X (and the X stays enabled). The filter's default (and that of any Win32 `ExplorerMessageBox` built by
code) remains the measured rule; the caller's `setEscapeButton()` always wins; ordinary two-button boxes (A/B) and those with Cancel do not change.

Audit (every Yes/No box without Cancel in the app and in the libfm overlay; none of them confirms anything on Esc):

| box | where | before | now |
|---|---|---|---|
| "Excluir permanentemente?" (Delete permanently?) (items without Trash) | libfm `fileoperation.cpp` | `setEscapeButton(No)` declared | same (declared) |
| "Confirm": delete / move to Trash the selected files | libfm `FileOperation::deleteFiles/trashFiles` (`warning`, default No) | Esc = No (Qt) | Esc = No (policy) |
| "Many files" (opening more than 20) | `view.cpp`, libfm `filemenu.cpp` (`question`, default No) | Esc = No | Esc = No (policy) |
| "Cleaning Folder Settings" | `mainwindow.cpp` (`question`, default No) | Esc = No | Esc = No (policy; without changing the file) |
| "Apply changes" (recursive) | libfm `filepropsdialog.cpp` (`question`, no default) | Esc = No | Esc = No (policy) |
| file dialog, overwrite | libfm `filedialog.cpp` (`warning`, default No) | Esc = No | Esc = No (policy) |
| Properties confirmation (named Yes/No) | `explorerproperties.cpp` | Esc = No (Qt) | `setEscapeButton(No)` declared |
| menu editor confirmation (Yes/No, default No) | `explorermenueditor.cpp` | Esc = No | Esc = No (policy; file not touched) |
| "Delete the cached thumbnails?" (unticking "Keep a cache of thumbnails") | `explorerfolderoptions.cpp`, `ExplorerMessageBox` Shell profile, named buttons "Delete thumbnails" / "Cancel" | (new, w78) | default and Esc button = Cancel; Cancel abandons the whole Apply / OK (the box goes back to ticked, nothing saved or deleted) |

The app's other boxes have one button (OK), OK/Cancel (`Hide menu bar`), a named Cancel (Properties, menu editor, export) or
OK/Ignore: Esc does not change. Tests: `escOnAYesNoDeleteQuestionClosesWithNoAndDeletesNothing` (a `QMessageBox::warning(Yes|No, No)` like libfm's,
Esc and X return No and the test file is still there; with the policy off, Esc does nothing) and
`dialogChromeKeepsTheTransferListAndTheMessageBoxCaptions`.

**Unified frame (integration w9).** `ExplorerDialogChrome::Caption`: `Full` (transfer windows: icon + three buttons), `CloseOnly`
(message boxes: 32 px X, title at x = 10) and `ListClose` (the w7-copy conflict's list page: no icon, 46 px X, title at
x = 12; `setCloseOnly(bool)` still exists and selects `ListClose`). The shadow margin of the transfer dialogs went from 12 to 24 px
(`ExplorerWindowShape::kDialogShadowMargin`), the same as the main window and the boxes.

## 3. Win32 (`MessageBox`) — element × measurement × source

| element | value | status / source | in the code |
|---|---|---|---|
| visible frame | client + 2 in W, + 31 in H | MEDIDO M-A | `chrome` |
| title strip | 30 px + 1 px border; text 9 pt, x=10, cap 8 px | MEDIDO M-A | `kTitleHeight = 31` |
| strip colour | `#F9F0F1` with this wallpaper (Mica); neutral `#F3F3F3` | MEDIDO only the tinted one; **the neutral is INFERIDO** (from memory) | `titleBar = #F3F3F3` |
| X button | 10×10 glyph, 12 px from the right edge, top at y=10; **disabled (light grey) without Cancel** | MEDIDO M-A | `setCompact`, `closeEnabled` |
| border | 1 px translucent ≈ black α 0.4 (over the test background: `#885C65`) | exact colour **NÃO MEDIDA**; we use `#ADADAD` | `theme.border` |
| radius | 8 px | MEDIDO | `kRadius` |
| body | `#FFFFFF`, from y=31 to the footer | MEDIDO | `theme.body` |
| footer | 42 px, `#F0F0F0`, no line | MEDIDO | `footerPadTop 10 + 23 + footerPadBottom 9` |
| icon | 32×32 at client (21, 23) | MEDIDO | `iconX 22, iconTop 23` (+1 from the border) |
| text | x=62 (client), 1 line: y=33 (centred on the icon, 15 px block); taller than the icon: y=23; max width **320 px**; 28 px of air on the right; 20–21 px to the footer | MEDIDO | `textX 63`, `maxTextWidth 320`, `textBottom 21` |
| text without an icon | x=11, y=23 | MEDIDO | `textXNoIcon 12` |
| body (height) | 23 + max(32, text) + 21; with an icon and 1 line = 78 | MEDIDO | `minBodyHeight 78` |
| button | box 75×23, drawing 73×21; y = footer top + 10 | MEDIDO | `buttonInset 1` |
| normal button | background `#FDFDFD`, border `#D0D0D0`, bottom line `#BABABA`, r≈4 | MEDIDO | `theme.msgButton*` |
| default / focused button | border `#0078D4` (bottom `#006BBE`) + 2 px black dotted rectangle inside | MEDIDO | `msgDefaultBorder`, `accentDark` |
| hover / pressed | `#E0EEFB` border `#0078D4` / `#CCE4F7` border `#005499` | **INFERIDO** (states of the Windows 11 classic button) | `msgButtonHover/Pressed` |
| disabled button | text `#A0A0A0` | **INFERIDO** | `msgDisabledText` |
| space between buttons | 8, 9, 8 (alternating by rounding) | MEDIDO | `buttonGap 8 + buttonGapAlt 1` |
| alignment | right, 15 px (of the box) from the edge; row ≥ 27 px from the left | MEDIDO | `buttonRight 16, buttonLeftMin 28` |
| minimum widths (with icon) | 152 / 200 / 284 of client for 1 / 2 / 3 buttons; max 410 | MEDIDO | `minWidthWithIcon 154`; test `win32FramesMatchTheVmMeasurements` |
| accelerator | "&Sim" "&Não" (&Yes, &No) underlined; OK and Cancel without | MEDIDO | `windowsMnemonic()`, `TextShowMnemonic` |
| font | Segoe UI 9 pt (LOGFONT −11), x-height 6 px, capital 8 px | MEDIDO | the app uses **Selawik** 9 pt (OFL, clean room): see "Differences" |
| initial position | centre of the monitor (desktop area), +8/+30.5 px relative to the geometric centre because of the taskbar | MEDIDO | `centerOnScreen`: centre of the **monitor** (full geometry, without discounting panels) — **difference of ≤ 24 px declared** |
| light = dark | pixel for pixel | MEDIDO | test `win32BoxInADarkAppIsPixelIdenticalToTheLightOne` |
| shadow | reach 36 left/right, 22 top, 68 bottom (threshold Δ>3); ≈ 30% right below the border → ≈ 11% at 35 px | MEDIDO (depends on the background) | 24 px transparent margin with a compositor (`kShadowMargin`); without a compositor: opaque mask |
| opening animation/delay, real hover/pressed, long title (ellipsis), DPI ≠ the VM's 100%, sound | — | **NÃO MEDIDO** | title ellipsis and DPI 1/1.5/2 covered only by a text-fit test (`textfit`) |

## 4. Confirm ("Excluir …", i.e. Delete …) — element × measurement × source

| element | value | status / source | in the code |
|---|---|---|---|
| frame | 482×182 (1 file/folder, 4 data lines), 482×212 (with "Local original:" (Original location:)), 482×111 (several items, no data) | MEDIDO M-B | `minWidth 482` |
| body | uniform `#F0F0F0` (light) / `#2C2C2C` (dark) down to the bottom edge, no separate footer | MEDIDO | `theme.body = theme.footer` |
| title strip | 30 px; light `#F9F0F1` (tinted Mica), dark `#281C23` (tinted) | tinted ones MEDIDO; **neutrals INFERIDO** (`#F3F3F3` / `#202020`) | `titleBar` |
| border | 1 px: light `#BABABA` top, `#ACACAC` sides; dark `#3B3B3B` / `#383838` | MEDIDO | we use `#ADADAD` / `#3D3D3D` (≤ 8 levels) |
| icon | 37×39 slot at (12, 42); Windows **trash/sheet/folder** icons: **not reproduced** — the app passes `setIconPixmap()` (batch L2) or falls back to the 32 px severity icon centred in the slot | slot MEDIDO | `iconSlotW/H` |
| question | (61, 42), 410 px wide, 15 px high, 9 pt | MEDIDO | `textX 61` |
| thumbnail | 60×60 at (61, 68) | MEDIDO | `thumbW/H 60` |
| data | x=132, 15 px lines from y=68 (name, Type, Size, Date, "Local original:" + path on another line) | MEDIDO | `dataTextX 71 (+61)`, `fixedLines` |
| buttons | "Sim" (Yes) (276, y) and "Não" (No) (377, y) 89×26 (87×24 visible); y = height − 39; 12 px between; right margin 16, bottom 13 | MEDIDO | `buttonHeight 26`, `footerPadBottom 12` |
| button (light) | `#FDFDFD`, border `#D0D0D0`, base `#BABABA`; default: border `#0078D4` + base `#006BBE` + dotted focus | MEDIDO | |
| button (dark) | `#333333`, border `#9B9B9B`, base `#8B8B8B`; default: border `#FFFFFF` (base `#E5E5E5`) + dotted focus `#CCCCCC` | MEDIDO (this session fixed the colour that the old ref inferred wrongly) | `msgDefaultBorder`, `msgFocusDots` |
| focus ring | only when opened by **keyboard** (opened by click, the focus is on Yes without a ring) | MEDIDO | **NOT reproduced**: the ring always appears (the app does not know how it was opened). Declared gap |
| default / Esc / Enter | **Windows (measured):** Enter → **Yes** (default and initial focus); Esc and X → **No**. **App:** default **No** by the user's decision; **Yes** only with the `ConfirmDeleteYesDefault` option on (§11.4) | MEDIDO (Windows); DECLARED DIVERGENCE (app) | `ExplorerFilePrompts::yesIsDefault()` → `setDefaultButton` |
| position | centred on the owner | MEDIDO | `centerOnScreen(..., overOwner)` |
| accelerators | Alt+S / Alt+N | MEDIDO (UIA) | |
| progress bar "Excluindo…" (Deleting…) | — | MEDIDO (`w11-ref/5-excluindo`): the app's window (`ExplorerTransferDialog`, "items" mode) already draws it; it opens ~1.2 s later (§11.9) | `explorertransferdialog.*` |
| file larger than the Recycle Bin (449×253, top-left corner, clock icon, `OperationStatusWindow`) | — | MEDIDO (text, data, buttons, Esc); in the app it is the `Confirm` box of the other deletions (declared difference, §11.9) | `askTooLargeForTrash` |

**Destructive default — documented decision.** In "Excluir Arquivo" the measured default button is **Yes** (Enter deletes). The engine follows the measurement: `Confirm` and `Win32` honour the **declared** default and, with no declaration, `Win32` uses the first button. The "safe" default (No) only applies to `Shell`/`Confirm` with a Warning/Critical icon and **no** declared default, and `setSafeDefault(false)` turns it off. Whoever builds a delete box (L2) declares the default: `No` (the user's decision, §11.4) or `Yes` when the `ConfirmDeleteYesDefault` option is on (the measured Windows behaviour); the filter never makes a `Destructive` button the default without a declaration.

## 5. Severity icons (hand-drawn, inline SVG)

Without Microsoft assets: four drawings of our own in a 32×32 `viewBox`, colours adjusted **by eye** against `M-A/icons/*-32px.png` (measured) — circle `#EA6322→#D94106` with a thin white X (Error); triangle `#FFE000→#FFBC00` with outline `#DC9506` and "!" `#1B1B1B` (Warning); disc `#1798E1→#047DD5` with a white "i" / "?" (Information / Question). Rasterised at the monitor's DPR (sharp at 1/1.5/2). Differences seen by eye (2× sheet): the VM's "!" and "i" are slightly thinner and the VM's triangle has a lower base; the rest matches in shape and colour.

## 6. Frame (`ExplorerDialogChrome`)

- Window without the window manager's frame (`FramelessWindowHint`), `Qt::Dialog` (modal and transient for the owner by the manager).
- With a compositor (X11): `WA_TranslucentBackground` + a 24 px transparent margin (the same as the main window, `ExplorerWindowShape::kDialogShadowMargin`; the transfer family used 12 — now only one) + `_GTK_FRAME_EXTENTS`. Without a compositor: opaque window with a rounded mask (no black corners).
- **Pitfall fixed:** Qt's `QMessageBox` creates the native window *before* polishing; a window created without `WA_TranslucentBackground` keeps a 24-bit visual forever (opaque corners, no shadow), even if the attribute is turned on later. The filter destroys the native window that has not yet been shown; `show()` creates it again already with the ARGB visual (`msgbox-x11-compositor` checks depth 32).
- Only the X button (`Caption::CloseOnly`), 32×30 target, 10×10 glyph (`setCompact`).
- Dragging by the title strip moves the box (verified on a real X11).

## 7. How the filter dresses an existing `QMessageBox`

Global opt-in (`ExplorerMessageBoxFilter::install` in the `Application` constructor; `kEnabledByDefault`, `setEnabled()`, `EXPLORER_MSGBOX_SKIN=0|1`). On `Polish` it instantiates the panel (same `QMessageBox`: `exec()`, `open()`, `clickedButton()`, `escapeButton()`, return codes intact); on `Show` it re-reads the final state, hides the factory content and sizes by the panel. Out of reach (left as Qt draws them, `notDressedReason()`): boxes with detailed text or their own `QCheckBox`, and those that have the property `explorerNativeMessageBox`.
The **default button** only counts as declared if it has the focus (`QMessageBox::defaultButton()` also returns Qt's "auto-default", which in ~1 of 20 openings on X11 pointed at another button — caught by the Xephyr matrix).

### 7b. Legibility, size and subclasses (w10-box)

- **Text colour = that of the box's REAL body.** The app's `QMessageBox` is a child of the main window, whose stylesheet carries `QWidget { color: <app text> }` (almost white in the dark theme): the rule descends to every child window and beats the `QLabel`'s `palette`, so the Win32 box (body `#FFFFFF`, measured: identical in both themes) showed light text on white (captures `dark-pt-41/50/61/70` of w9). Each label now declares the colour in its OWN stylesheet (`QLabel { color: ...; background: transparent; }`, applied before the text: reapplying with 10,000 lines costs one second), and the anchors of a rich text receive `<style>a { color: ... }</style>` (`QTextDocument` reads the link colour from the APPLICATION's palette, not from the label's). Test `dressedBoxesAreLegibleInEveryProfileAndAppTheme` / `linksAndNativeBoxesAreLegibleInEveryAppTheme`: measures `grab()` pixels (text, informative text, link, title >= 4.5:1; close X, button text >= 3:1/4.5:1; dark button border >= 3:1 against the strip), with a light/dark application palette AND the main window's real stylesheet (`explorerStyleSheet`) on an owner, in the three profiles, in `question` Yes/No, `warning` + informative text, `critical`, `information` with custom buttons; and in the boxes left to Qt (own checkbox + open detailed text). Known limit: the border of the LIGHT Win32 button (`#D0D0D0` on `#F0F0F0`, ≈ 1.3:1) is the Windows measurement and is not tested against 3:1; only the text is.
- **Button outline on the device's pixel grid.** At 150% the 1 logical px line fell between two device lines and lost half of its contrast; the outline is drawn in device units with the edges rounded to the grid.
- **~90% screen ceiling.** Width and height of the frame (+ shadow margin) stay within 90% of the available area of the owner's (or cursor's) screen; the width also respects the hard limit of `QMessageBox::showEvent` itself (`QMessageBoxPrivate::updateSize`: screen width − 480, at most 1000 px), which runs AFTER the filter and clipped the wider frame (the test compares the window's size with the panel's). A word longer than the column breaks at any point (zero-width space; only if some unspaced stretch can reach the limit, so as not to measure 350 thousand characters); text taller than the limit scrolls in a `QScrollArea` (vertical bar with the box's own palette, no focus: Tab/Enter/Esc stay on the buttons). `centerOnScreen` keeps the whole frame inside the available area, even when centred on an owner near the edge. Test `boxesLargerThanTheScreenAreCappedWrappedAndScrollable`: a 255-wide-character name, 10,000 lines in the text and 2,000 in the informative text, three profiles: frame, X and buttons inside the screen, last line reachable by scrolling, click on the default button responds.
- **`QMessageBox` subclasses** (the GVfs mount question: all buttons `AcceptRole`, a `closeEvent` that aborts) are still dressed, but the X stays enabled and Esc / X / Alt+F4 reach the subclass as in Qt (`hostOwnsClose`, detected by `typeid`, because a subclass without `Q_OBJECT` returns the base's `metaObject()`). The exact `QMessageBox` keeps the Win32 rule.
- **Declared default and the 2nd `Show`.** The default declared before the 1st `Show` is kept in the `Skin` (the focus at the 2nd `Show` is already on a panel button): `exec()` twice on the same box keeps "No".
- **Links and selection.** Panel labels: `setOpenExternalLinks(true)` and `LinksAccessibleByMouse | TextSelectableByMouse`, like the factory box.
- **The panel is a snapshot taken at `Show`.** `setText` / `setButtonText` / `setEnabled` / a new button AFTER `Show` do not reach the panel (Qt emits no event at all that can be listened to with the dressed box: the original label is hidden). No call site of the app does this; whoever needs it (progress, countdown) uses `ExplorerMessageBox` (rebuilds on every setter) or marks the box with `explorerNativeMessageBox`. A widget put by hand in the layout (text field, bar) makes the box native (`unsupportedReason`: "a custom widget in the layout").

## 8. API for the next batches (L2, L3, L4, L5, L7, L8, L9)

Summary also in the `explorermessagebox.h` header. L2 example:

```cpp
ExplorerMessageBox box(parentWindow);
box.setProfile(ExplorerMessageBox::Profile::Confirm);
box.setTitle(tr("Excluir Arquivo"));
box.setIconPixmap(recycleBinIcon);                          // slot 37×39; without a pixmap: severity icon
box.setText(tr("Tem certeza de que deseja mover este arquivo para a Lixeira?"));
box.setDataLines({name, tr("Tipo: %1").arg(type), tr("Tamanho: %1").arg(size), tr("Data de modificação: %1").arg(date)}, thumbnail60);
box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
box.setDefaultButton(QMessageBox::Yes);                     // measured
if(box.exec() == QMessageBox::Yes) { ... }
```

| need | call |
|---|---|
| error / warning / information / simple question | `ExplorerMessageBox::critical/warning/information/question(parent, title, text, buttons, default)` (`Shell` profile) or the builder with `setProfile(Win32)`; or leave the existing `QMessageBox` — the filter dresses it |
| named buttons | `int id = box.addButton(tr("Substituir"), Role::Accept)`; the return of `exec()` is that `id` (≥ `ExplorerMessageBoxSpec::kFirstNamedId`) |
| Esc different from the default | `setEscapeButton(id)`; `-2` = none |
| rename (TaskDialog) | `Profile::Shell` + `setInstruction(true)` (12 pt `#003399`) + `setInformativeText` |
| keep the chosen position | `setKeepPosition(true)` |
| force the appearance | `setAppearance(Light/Dark)`; `Win32` ignores the theme (always light) unless `Dark` is requested |
| fine layout adjustments | (the `setLayoutOverrides` API left in batch D: nobody called it; the `Spec` fields still apply) |
| glyph on a button (UAC shield), narrow text column | `box.setButtonIcon(id, icon)`, `box.setMaxTextWidth(px)` (batch L4; usage in `docs/fidelity/net-errors.md`) |
| tests | `box.ensureBuilt(); box.panel()->frameRect()/iconRect()/textRect()/dataRect()/footerRect()/buttons()`; `MSGBOX_SHOTS=<dir>` saves captures |

## 9. Verification

- `tst_msgbox` (52 cases): `Spec` rules (order, Esc, default), measured sizes 152/200/284×120, Win32 and Confirm geometry (482×182/212/111; buttons at (276,143)/(377,143)), colours by pixel, icons, keyboard (Enter, Esc, Tab/arrows, Space, letter = accelerator), filter over real `QMessageBox`es (does not lose `exec`/buttons/roles), light = dark pixel for pixel, centring (monitor × owner), `textFitMatrix` (7 texts in 4 languages/scripts × 5 sets × 3 profiles × light/dark; auditor `tests/textfit`) at DPR 1/1.5/2 × font 100/120/150%.
- `msgbox-x11-none` (metacity, no compositor: opaque + mask), `msgbox-x11-compositor` (muffin: 32 bits + 24 px margin + drag + Enter/Esc/X), `msgbox-x11-matrix` (16 combinations × light/dark, initial focus of each): optional (`-DEXPLORER_X11_TESTS=ON`, `ctest -L x11`), in a PRIVATE Xephyr (`:71`–`:99`, never `:0/:1`; the host screen only opens the nested window). `MSGBOX_MATRIX=1 tests/run_msgbox_x11.sh <msgbox_probe> compositor <dir>` saves the cells.
- Eyeball comparison against the VM (side-by-side contact sheet, 4 severities × 4 sets × light/dark, offscreen and Xephyr): identical sizes in the combinations with 2 and 3 buttons (202×152, 286×152) and in the three "Excluir …" boxes; equal: position of the icon, of the buttons, focus ring on the first button, X disabled on Yes/No, underlines.

## 10. Real differences that remain (by eye) and gaps

1. **Font.** The app uses Selawik 9 pt (Noto Sans in Xephyr without embedded fonts); Windows uses Segoe UI. The text is ≈ 7–10% wider: the one-button box comes out 159 px (offscreen, Selawik) / 164 px (X11) wide instead of 154; with 2 and 3 buttons the width comes from the buttons and matches (202, 286).
2. **Title strip and border.** The VM has Mica tinted by the wallpaper (`#F9F0F1`) and a translucent border; the app uses the neutral `#F3F3F3` / `#202020` and an opaque border (`#ADADAD` / `#3D3D3D`). Neutral Mica colour: NOT MEASURED.
3. The app's **X glyph** is a little darker/thicker than the VM's; the disabled state matches.
4. **Icons**: "!" and "i" marginally thicker than the VM's (adjusted by eye; without Microsoft assets).
5. ~~Trash/sheet icon with an orange X~~ — drawn in batch L2 (§11).
6. The `Confirm` **focus ring** always appears (in Windows only if opened by keyboard).
7. **Monitor centre** without discounting the taskbar (≤ 24 px vertical difference relative to the VM).
8. Not measured: real hover/pressed, opening animation, sound, DPI ≠ 100% in the VM, long title, "Excluindo…" progress window.

## 11. Delete confirmations and Empty Trash (batch L2)

Code: `pcmanfm/explorerfileprompts.{h,cpp}`. Tests: `tests/fileprompts/tst_fileprompts.cpp` (12 CTest entries: `fileprompts-dpr-{1,1.5,2}` and `fileprompts-textfit-dpr*-font*`) + `tst_nav` (reads the new box). Captures: `docs/fidelity/delete-prompts/{light,dark}-{pt,en}-dpr1.png` and `{light,dark}-pt-dpr2.png` (sheet with the 9 boxes, taken when the default was still **Yes**, that is, the state of the option on; *clean* icon set, offscreen; generated by `FILEPROMPTS_SHOTS=<dir> tst_fileprompts captures`, which now writes one file per box and per state: `<box>-<light|dark>-<pt|en>-<nao|sim>.png`). The default decision (§11.4) has captures of its own: `default-{nao,sim}-{light,dark}-pt-dpr1.png` (the same "Excluir Arquivo" box in the two states, light and dark) and `preferences-option-{pt-off,pt-on,en-off}-dpr1.png` (the option in Preferences).

### 11.1 How the app now asks (the libfm overlay does not change)

`Fm::FileOperation::deleteFiles(paths, prompt, parent)` and `trashFiles(...)` of the overlay only open libfm's `QMessageBox` when `prompt == true` (source in `.state/overlay-source/libfm-qt/src/fileoperation.cpp`: `if(prompt && !srcFiles.empty()) { QMessageBox::warning(..., Yes|No, No) ... }`; with `prompt == false` it goes straight to `FileOperation::run()`). So the app **asks itself beforehand** (`ExplorerFilePrompts::trashFiles / deleteFiles / emptyTrash`, the engine's `Profile::Confirm` box) and calls libfm **always with `prompt = false`**: only an explicit "Sim" (Yes) reaches libfm (a No/Esc/X/Alt+F4 returns `nullptr` without touching libfm; test `simIsTheOnlyAnswerThatReachesLibfm`), and the question never appears twice (`libfmReallyDeletesOnlyAfterSimAndNeverAsksAgain`). Call sites swapped (minimal hunks): `mainwindow.cpp` `on_actionDelete_triggered` (2 lines + `#include`), `explorerstyle_nav.cpp` (Delete in the sidebar; Empty Trash; + `#include`). **Not** swapped: `desktopwindow.cpp` (desktop mode, 5 calls: they keep libfm's box, dressed by the filter as Win32).

### 11.2 When it asks (settings unchanged)

| trigger | setting | asks? |
|---|---|---|
| Delete, `UseTrash` on | `ConfirmTrash` (default **off**, like Windows) | only if on: "move to the Trash" |
| Shift+Delete, or Delete with `UseTrash` off, or Delete on an item in the Trash | `ConfirmDelete` (default **on**) | only if on: "delete … permanently" |
| "Excluir" (Delete) in the sidebar menu (pinned item) | — (the code already always asked: `prompt = true`) | always (kept; test `deleteAndRenameAskFirst…`) |
| "Esvaziar Lixeira" (Empty Trash) (sidebar) | — | always; empty Trash: neither asks nor runs |

Test `theMainWindowHonoursConfirmTrashConfirmDeleteAndUseTrash`: walks the real main window with the four combinations.

### 11.3 Texts (pt-BR) and source

| situation | title | text | data lines | icon | status |
|---|---|---|---|---|---|
| move 1 file | Excluir Arquivo (Delete File) | Tem certeza de que deseja mover este arquivo para a Lixeira? (Are you sure you want to move this file to the Recycle Bin?) | name / Tipo / Tamanho / Data de modificação (Type / Size / Date modified) | trash | MEDIDO (M-B) |
| move 1 folder | Excluir Pasta (Delete Folder) | …mover esta pasta para a Lixeira? | name / Data da criação (Date created) | trash | MEDIDO |
| move N | Excluir Vários Arquivos (Delete Multiple Files) | …mover estes N itens para a Lixeira? | — | trash | MEDIDO (N=3) |
| delete 1 file | Excluir Arquivo | …excluir este arquivo permanentemente? (…delete this file permanently?) | like the 1st | sheet with X | MEDIDO |
| delete 1 folder | Excluir Pasta | …excluir a pasta permanentemente? | like the 2nd | folder with X | MEDIDO |
| delete N | Excluir Vários Arquivos | …excluir permanentemente estes N itens? | — | yellow triangle | MEDIDO (N=3) |
| item in the Trash (Delete / Empty with 1) | Excluir Arquivo | …excluir este arquivo permanentemente? | + `Local original:` (Original location:) and the path on the next line (482×212) | sheet with X | MEDIDO |
| Empty Trash, N ≥ 2 | Excluir Vários Arquivos | …excluir permanentemente estes N itens? | — | yellow triangle | MEDIDO (N=3 and 50); **N=2 INFERIDO** (same model) |
| 1 folder in the Trash | Excluir Pasta | …excluir a pasta permanentemente? | name / Data da criação / Local original | folder with X | INFERIDO (combination not measured) |
| folder on a filesystem with no creation date | — | — | "Data de modificação: …" in place of "Data da criação" | — | INFERIDO (never label wrongly) |
| unknown Trash count (query failed) | Excluir Vários Arquivos | …excluir permanentemente todos os itens da Lixeira? (…permanently delete all the items in the Recycle Bin?) | — | yellow triangle | INFERIDO |
| en-US (all) | Delete File / Delete Folder / Delete Multiple Items | "Are you sure you want to move this file to the Recycle Bin?", "…permanently delete this file?", "Original location:", "Type / Size / Date modified / Date created" | | | NÃO MEDIDO (Windows 11 wording from memory) |

A folder **shows no size** (measured: only name and creation date), so there is no recursive sum and nothing to limit by budget. Type = `explorerTypeText`, size = `explorerInfoTipSize` (3 significant digits truncated, "1,87 KB"), date = `explorerDateText` (`dd/MM/yyyy HH:mm`; in en-US Windows uses `MM/dd/yyyy h:mm tt`: **NOT applied**). Original location = GIO attribute `trash::orig-path` (a POSIX path, not Windows'). 60×60 thumbnail = the app's own file-type icon (Windows' is the real thumbnail: gap).

Reading the properties: a worker (pthread) reads the item with `g_file_query_info(NOFOLLOW_SYMLINKS)`; the GUI waits at most `kQueryBudgetMs = 1200 ms` and, once the deadline passes, cancels and opens the box with just the name (the same scheme as the infotip probes: a hung mount does not freeze the window). The Trash count uses `trash::item-count` (O(1)); without the attribute, it enumerates up to `kMaxCounted = 200000`. Several items query nothing (only the quantity). A symbolic link is treated as a file (it is the link that goes).

### 11.4 Behaviour decision: **No is the default button; Yes by option** (+ input shield)

**User's decision (diverges from the measured Windows, declared):** "keep No as the default and add an option in the settings to use Yes as the default". Windows measures the opposite (M-B: Enter → Yes, initial focus on Yes, dotted ring on Yes), and the first version of batch L2 followed the measurement (`kYesIsDefault = true`). Now:

| | option **off** (app default) | option **on** |
|---|---|---|
| initial focus, Enter, Space, dotted ring and accent border | **No** | **Yes** (like the measured Windows) |
| Esc, X, Alt+F4, close by code | No | No |
| Yes only by | click, key **S** (accelerator), Tab+Enter | click, S, Enter, Space |
| 400 ms shield | applies | applies |

- **The option**: Preferences → *Comportamento* (Behaviour) → "Operações em arquivos" (File operations) (`PreferencesDialog`, checkbox `confirmYesDefault`, next to "Pedir confirmação antes de excluir arquivos" (Ask for confirmation before deleting files) / "…mover arquivos para a "lixeira"" (…move files to the "trash")): **«Usar "Sim" como botão padrão nas confirmações de exclusão»** (Use "Sim" as the default button in delete confirmations) (en: *Use "Yes" as the default button in delete confirmations*), with a tooltip saying that the safe default is "Não" and that Esc, the X and Alt+F4 always answer "Não". The Explorer's Folder Options have no delete-confirmation options (only this window), so there is no second copy to synchronise with `syncFolderOptions`.
- **The key**: `[Behavior] ConfirmDeleteYesDefault` in `settings.conf` (`Settings::confirmDeleteYesDefault()` / `setConfirmDeleteYesDefault()`), **default `false`**; an old file without the key reads as off. It only writes on OK/Apply.
- **Reading**: `ExplorerFilePrompts::yesIsDefault()` reads the live setting **at every box** (no cache): ticking the option applies from the next box, without a restart. It applies to all three: delete (Trash and permanent) and Empty Trash (all go through `configure()`).
- **400 ms input shield** (`kInputShieldMs`): while the box has been open for less than 400 ms, every `KeyPress`/`KeyRelease`/`Shortcut` directed at it is discarded, **except Esc** (which answers No: always safe). It applies to Enter, Space, accelerator letters and Alt+key, **with the option off and on**. The mouse is not shielded (deliberate). Implemented as a live application event filter only during the box (`ConfirmShield`), without touching the engine.
- **Esc, X and Alt+F4 = No** (`setEscapeButton(No)`; Alt+F4 = spontaneous closing of the window). Closing by code is also = No.
- **one question at a time**: a second request while the box is open (or being prepared) answers No (`aSecondPromptWhileOneIsOpenAnswersNo`). While the worker reads the properties the GUI does not process events: typed keys stay queued and reach the box once it is open (inside the shield), not the window behind.
- **Tests** (`tst_fileprompts`): `theDefaultButtonIsNaoUnlessTheOptionIsOnAndHasTheFocus` (default, focus and accent border in both states, light/dark, pt/en), `theOptionIsReadAtEveryBoxWithoutRestart`, `simIsTheOnlyAnswerThatReachesLibfm` (13 paths × 2 states: Enter/Space/Tab+Enter, S, click, Esc, X, Alt+F4), `enterOrSpaceTypedBeforeTheBoxIsUpDoNotConfirm` (shield in both states), `emptyTheBinAsksWithTheRightTextsAndOnlySimDeletes`, `theMainWindowHonoursConfirmTrashConfirmDeleteAndUseTrash` (real main window, option change without restart), `theOptionIsOffInAFreshConfigurationAndIsSavedAndReloaded`, `thePreferencesWindowOffersTheOptionOffByDefaultSavesItAndShowsItAgain`, `theOptionIsTranslatedAndLeavesNoPortugueseInEnglish`, `textFit` (includes the Preferences window).
- Captures: `docs/fidelity/delete-prompts/default-{nao,sim}-{light,dark}-pt-dpr1.png`, `preferences-option-*.png`.

### 11.5 Icons

Hand-drawn (inline SVG, `viewBox` 37×39 = the measured slot) from `.state/p8/w8-ref/M-B/`: translucent trash can with the blue recycling emblem, sheet with a folded corner and an orange X, yellow folder with an orange X; the yellow triangle is the engine's Warning icon. Equal in light and dark (as in Windows). By eye: proportions and colours close; the recycling emblem is thinner than the VM's and the trash can has less texture.

### 11.6 Outside the batch / gaps

- ~~**"Este arquivo é muito grande para a Lixeira. Deseja excluí-lo permanentemente?"** (This file is too large for the Recycle Bin. Do you want to delete it permanently?)~~ and ~~the "Excluindo…" window~~: done in batch w17 (§11.9).
- ~~`desktopwindow.cpp` (5 calls) and any other call with libfm's `prompt = true` keep libfm's box.~~ Closed in wave 13 (§11.7).
- Focus ring: always appears (Windows only shows it when the box was opened by keyboard).
- Thumbnail = type icon (not the real image thumbnail); en-US text from memory; date without the en-US format.
- Dragging to the Trash (`explorerstyle_nav.cpp`) still has no Trash question, like Windows (the permanent-deletion question of §11.7 applies when the item has no Trash).

### 11.7 Wave 13 (w13-del): no deletion path reaches libfm without the app's box

Findings of the wave 12 review (A2, M1, M2, M4). Code: `explorerfileprompts.*` (+ `explorersafetext.*`, one hunk in `launcher.cpp`, `view.cpp`, `explorerstyle_nav.cpp`, `desktopwindow.cpp`); tests: `tests/delpaths` (`delpaths-dpr-1/2`) and a case in `tests/nav`.

**A2 — filesystem without a Trash.** libfm's Trash job (`TrashJob`) separates what cannot go (`unsupportedFiles`: `g_file_trash` returned `G_IO_ERROR_NOT_SUPPORTED`, or `fm_config->no_usb_trash` and the item is on removable media) and, **after** the work, `FileOperation::onJobFinish` opens a `QMessageBox` of its own ("Excluir permanentemente?" (Delete permanently?), text from patch 0003: default No, Esc = No) and calls `deleteFiles(..., false)` — without the 400 ms shield, without the option, outside the app's box. The app now decides **beforehand**: `ExplorerFilePrompts::trashSupport(paths)` reads, in a worker with a 1.2 s budget, `access::can-trash` of each item **without following links** (`G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS`; it is the same test that GLib's `g_file_trash` does: user's home → yes; another volume → only if the top has `.Trash`/`.Trash-uid` or is writable; internal system media → no) and libfm's removable-media rule. Result: **Yes** (all), **No** (at least one), **Unknown** (budget exhausted or unreadable item: it follows the Trash route and libfm reports the true error). In `trashFiles`, **No** ⇒ the **permanent** "Excluir Arquivo / Pasta / Vários Arquivos" (Delete File / Folder / Multiple Files) box (that of §11.3, Windows text "Tem certeza de que deseja excluir … permanentemente" (Are you sure you want to delete … permanently), default No, shield, Esc/X/Alt+F4 = No, option read at every box) and only a Yes calls `deleteFiles(prompt=false)`; libfm's `trashFiles` is **never** called with an item that cannot go to the Trash. It asks **always**, whatever `ConfirmTrash`/`ConfirmDelete` say (the user asked for the Trash, not this). Mixed selection: the box speaks of **all** N items ("excluir permanentemente estes N itens") and a Yes deletes all; there are not two operations. Hook test: `ExplorerFilePrompts::setCanTrashHook`. Real test: tmpfs in `/dev/shm`.

**Gap that remains (not avoidable without touching the overlay, which is fixed).** If GIO says it can (`can-trash` true) and `g_file_trash` nevertheless returns `NOT_SUPPORTED` — the volume's Trash folder could not be created on the spot (read-only volume, wrong owner on FAT, mount race) — libfm still opens its own question after the work (default No, in Portuguese, **without** the 400 ms shield and without the option). Other failure reasons (quota, permission, I/O) do **not** go through it: they become `emitError`, the app's error window. libfm's question is a confirmation (nothing disappears without clicking Yes) and is not accessible to the app (the call is internal to `FileOperation::onJobFinish`).

**M1 — entry points.** Every point of the app that leads to libfm's deletion, and what each one does now (grep of `trashFiles|deleteFiles|emptyTrash|FileOperation::Trash|Delete` in `pcmanfm/` and in the overlay's libfm; the guard `onlyThePromptsModuleCallsLibfmToTrashOrDelete` of the test fails if a new call appears outside `explorerfileprompts.cpp`):

| Entry point | Before | Now |
|---|---|---|
| Delete / Shift+Delete / the bar's "Mover para a Lixeira" (Move to the Recycle Bin) button (`MainWindow::on_actionDelete_triggered`) | app box (L2) | same, + the Trash decision of A2 |
| "Excluir" / "Mover para a Lixeira" in the views' context menu, file and folder, Windows 11 style (action bar) and Windows 10 (`Fm::FileMenu::onDeleteTriggered`) | libfm box (English, no shield) | `ExplorerFilePrompts::interceptFileMenu` (called in `Launcher::guardFileMenu`, which already runs in `View::prepareFileMenu` and in the side pane's tree) disconnects libfm's handler and calls `deleteSelection` (Trash or permanent, according to `UseTrash`/items already in the Trash) |
| "Excluir" of an item **inside** the Trash | libfm box | same: permanent, app box |
| "Empty Trash" in the Trash's background menu (`Fm::FolderMenu`, `deleteFiles(trash:///, true)`) | libfm box | `interceptFolderMenu` (in `View::prepareFolderMenu`): the app's `emptyTrash` (counts, shows "Local original", only Yes deletes) |
| Side pane: "Excluir" of the node, "Esvaziar Lixeira" (`explorerstyle_nav.cpp`) | app box (L2) | same |
| Dragging files onto the side pane's Trash item | libfm's `trashFiles(.., false)` directly | `ExplorerFilePrompts::trashFiles(.., false)`: no Trash question (like Windows), but an item without a Trash ⇒ permanent box |
| `Fm::PlacesView::onEmptyTrash` / `PlacesModel::dropMimeData` (libfm) | — | unreachable from the UI: `PlacesView` only exists hidden (the app's tree is another widget with its own model) and all its commands are the app's |
| Desktop (`desktopwindow.cpp`: Delete, Shift+Delete, drop on the Trash ×2, the icon's "Esvaziar Lixeira", removal of the `computer`/`network` shortcuts) | 6 calls to libfm | all through `ExplorerFilePrompts` (Delete/Shift via `deleteSelection`; drop via `trashFiles`; empty via `emptyTrash`, deferred until after the menu). Removal of the shortcuts the app itself created stays without a question (`deleteFiles(.., false)`, unticking in Preferences is the user's gesture). **`desktopwindow.cpp` is not compiled in this fork** (`Application::createDesktopWindow` returns `nullptr`; the file is not in CMake): the swaps were only verified by isolated syntax compilation, without a run-time test |

**M4 — name and "Local original" in the box.** `Plan` passes the item's name and the original path through `explorerSafeText` (the `safeName` function of the copy dialog, moved to `explorersafetext.*` and reused by both): controls, line breaks and bidi formatting (U+202A..202E, U+2066..2069, U+200E/F, U+061C…) become U+FFFD; ZWJ/ZWNJ stay. The type ("Tipo: Arquivo EXE" (Type: EXE file)) comes from the already-cleaned name. The data lines were already `QLabel`s with `Qt::PlainText` (`explorermessagebox.cpp`); the test checks the format.


### 11.8 Wave 14 (w14): closing out the wave 13 review (N1–N10, M5, M8)

Code: `explorerfileprompts.*`, `mainwindow.cpp` (tab menu), `explorerrenameprompts.cpp`, `explorerchooser.*`, `explorerproperties.cpp`. Tests: `tests/delpaths`, `tests/fileprompts`, `tests/transient`, `tests/rename`, `tests/properties`. Each fix has a test that failed before (RED) and passes after.

**N1 — "Select all" of the Trash.** libfm only creates "Empty Trash" when the folder is not empty **at the moment the menu is built**; with an empty Trash, or one still loading, the first action is "Select All" and the code rewired it to `emptyTrash` (disconnecting all its connections). `interceptFolderMenu` now only takes the first action if it is **none** of the actions libfm exposes by pointer (`createAction`, `pasteAction`, `selectAllAction`, `invertSelectionAction`, `sortAction`, `showHiddenAction`, `propertiesAction`) **and** it is followed by the separator libfm puts after it; never by text (translation changes it). Test `theSelectAllEntryOfTheLixeiraMenuIsNeverRewiredToEmptyTrash` (the private shard's real Trash): empty and loaded, built **during** loading with items (RED: the selection stayed empty and the empty-Trash question opened) and with items (the first action is still the empty one, with the app's box).

**N4 — "unknown" is not the Trash route.** When the `access::can-trash` query does not finish within the budget (dead mount), fails or GIO does not know, the Trash route let libfm ask afterwards ("Do you want to delete them instead?", English, **Yes** as the default, no shield). Now `trashFiles` treats `Unknown` as `No`: the **app's** permanent-deletion box (No default, 400 ms shield, Esc/X = No, option `ConfirmDeleteYesDefault` like the others) with the text "Não foi possível verificar se este arquivo/esta pasta pode ir para a Lixeira. Tem certeza de que deseja excluí-lo(a) permanentemente?" (Could not verify whether this file/folder can go to the Recycle Bin. Are you sure you want to delete it permanently?) (several items: "… estes N itens podem ir para a Lixeira. … excluí-los permanentemente?"), so that "permanently" does not look like a certainty the app does not have. Only a **Yes** calls libfm, and as `deleteFiles(prompt = false)`. Cost to the user: on a slow mount, the Delete that used to go to the Trash now asks (default No). A false "unknown" only asks once more.

**N5 / M5 — no frozen window.** The worker wait (Trash query, the box's item properties, the "Esvaziar Lixeira" count) was a `QWaitCondition` of up to 1.2 s on the GUI thread, at every deletion (including the Trash one with no question). Now the GUI waits in a nested `QEventLoop` that **ignores user input** (`ExcludeUserInputEvents`; timers, repaint and the rest of the app carry on) and the worker wakes it by a queued event; the interactive budget is `kInteractiveBudgetMs = 150`. After the 150 ms: the Trash query becomes "unknown" (app box, N4), the properties are left out (the box names the item by its base name) and the count becomes "all the Trash items". Re-entry during the wait (`g_deciding`, `g_preparing`) does nothing; if the owner window disappears during the wait, nothing is deleted. The budget parameters of the public functions (`factsOf`, `trashItemCount`, `trashSupport`, default 1.2 s) stay as they were for callers who are not in a hurry (tests). **Not done in this wave (decision; done in w17, §11.9):** filling the box with the properties when they arrive **after** it is open — `ExplorerMessageBox::setDataLines` rebuilds the visible panel (`rebuild()`), which would reset the focus/default button of a safety box, and `explorermessagebox.*` was not touched in this wave. Tests (hook `setProbeHook` that makes every worker sleep 5 s): `aHungMountNeverFreezesTheWindowAndTheDeleteKeyFallsToTheAppBox` (real Delete, 10 ms `QTimer` heartbeat with no gap > 500 ms, box in < 1 s, No does not call libfm, Yes calls `DeletePermanently`), `theBoxOfAPermanentDeletionAndOfEmptyingOpensWithoutWaitingForAHungMount`, `unknownTrashSupportAsksWithTheAppBoxAndNeverReachesLibfmWithoutSim` (replaces the test that pinned the Trash route). RED: 1201 ms of freeze and `MoveToTrash` without a question.

**N2 and N3 — decision, no code change.**
- *N2 ("one item without a Trash makes the whole selection become a permanent deletion"):* **accepted.** The box lists the N items ("excluir permanentemente estes N itens"), has **No** as the default and a shield, and splitting the selection into two groups (those that go to the Trash and those that do not) would generate **two questions** in sequence for a single user action, with the risk of the second "Yes" being given in the momentum of the first. Whoever answers No loses nothing.
- *N3 (the fallback's permanent box follows `ConfirmDeleteYesDefault`):* **accepted.** The option is an explicit user choice (Preferences, off by default) and applies to **all** the app's delete boxes; opening an exception only in this branch would make the option unpredictable. With it off (the default) the default is always **No**, and the 400 ms shield applies in both cases.

**N6.** "Fechar guia" (Close tab) and "Duplicar guia" (Duplicate tab) of the tab menu hold the frame by `QPointer`, like the other two rows (RED: SIGSEGV when choosing the row after turning off the split with the menu open). **N7.** `associationTip_` (written and never read) removed. **N8.** The "name already in use" box says "pasta" (folder) when the destination is a **link to a folder** (the name looks like a folder to the user); merging stays only for a real folder on both sides. **N9.** Properties passes through `explorerSafeText` the title, the "Local:" (Location:), the "Nome do objeto:" (Object name:) of the Security tab, the type ("… (.ext)"), the Details tab rows, the multi-selection names and the application name; the editable name field of a single selection does **not** (it is the real name the user may rename). There is no "link target" label in the app's Properties.

**N10.** Reviewed again: libfm's `PlacesView` only exists hidden and all the commands of the visible tree are the app's; dropping **files** on the tree's Trash goes to `ExplorerFilePrompts::trashFiles` (`explorerstyle_nav.cpp`), and the model's `dropMimeData` only receives the internal drag of favourites. The `trashFiles`/`deleteFiles` at `placesview.cpp:365/401` and `placesmodel.cpp:586` are not reachable through the interface (conclusion by reading the code, **without** a run-time test): recorded as a gap **verified only by reading**.

**M8 (recursive attributes of Properties on the GUI thread) — open gap, outside this wave.** The caveats of the wave 12 review still apply: the traversal runs on the GUI thread, descends through mount points with no depth limit, the `lstat`→`chmod(path)` race (use `fchmodat(AT_SYMLINK_NOFOLLOW)`/fd) and the failure midway that leaves half changed.


### 11.9 Batch w17: "too large for the Trash", "Excluindo…" and the properties that arrive late (M5)

Code: `explorerfileprompts.*`, `explorertransferdialog.*`, `explorermessagebox.*` (minimal hunk, below). Tests (RED → GREEN on each item): `tests/fileprompts/tst_fileprompts.cpp` (`lateProperties_*`, `lateContentOfTheEngine*`, `lateCount*`, `lateRows*`, `theTooLarge*`, `aTrashOperationAsksTooLarge*`, `theDeleteWindow*`, `cancelOnTheDeleteWindow*`, `capturesOfTheDeleteWindow`). Offscreen captures checked by eye against `w8-ref/M-B/*/big1-*` and `w11-ref/5-excluindo/*` (DPR 1 and 2, light and dark).

**M5 remaining — the data lines that arrive later (`explorermessagebox.*`).** `ExplorerMessageBoxSpec` gained `reserveDataLines` / `reserveDataThumb`; `ExplorerMessageBox::reserveDataBlock(lines, thumbnail)` (before showing) reserves the height and width of the block (the whole 410 px column: what arrives never widens the window) and `ExplorerMessageBox::updateLateContent(...)` / `ExplorerMessageBoxPanel::updateLateContent` swaps title, sentence, icon and lines **in place, without `rebuild()`**: the buttons are the SAME objects, the focus, the default button, the 400 ms shield and the window size stay as they were (test: button pointers, `focusWidget()`, `visibleSize()`, `dataRect()` equal before and after; Enter/Space inside the shield do not act; Enter after the update answers the default, No). Each part only goes in if it fits in the space the box already has (a sentence that would need more lines, more lines than reserved: they stay as they were and `updateLateContent` returns `false`). `setDataLines()` and the rest of the engine did not change (it still rebuilds, for what is known before showing); `sameSpec` compares the two new fields. Declared hunk: ~50 new lines in `explorermessagebox.{h,cpp}`, no existing one altered other than `build()` (data labels = `max(lines, reserve)`, reserved thumbnail, column width).
`ExplorerFilePrompts` (the call): the worker that reads the item **stays alive while the box is open** (`startJob` / `waitJob`; before, it was cancelled at 150 ms) and the box opens at 150 ms **with the item's name and the space for 4 lines + thumbnail (6 in the Trash: "Local original:" + path)**; a 40 ms `QTimer` (`LateSource`) polls the worker and, when it answers (up to `kQueryBudgetMs` = 1.2 s; afterwards it is cancelled and the box stays as it is), fills **in place** — if the item was a folder, the title, sentence and icon also change (the box opens with the file wording, the best bet without the reading). "Esvaziar Lixeira" with the late count (the box opens saying "todos os itens da Lixeira" (all the Trash items)): with 2 or more items the sentence gets the number in place; with 0 or 1 the generic sentence, which stays true, remains (switching to the file box would change title, icon and lines). Closing the box cancels the worker.

**"Este arquivo é muito grande para a Lixeira." (This file is too large for the Recycle Bin.)** GIO has no size limit to query (`access::can-trash` only says whether the volume has a Trash), so **the app reacts to the error**. Measured text (M-B, confirmed in `w17-ref/2-muito-grande`): title "Excluir Arquivo"; "Este arquivo é muito grande para a Lixeira." ⏎ blank line ⏎ "Deseja excluí-lo permanentemente?" (Do you want to delete it permanently?); name / Tipo / Tamanho / Data de modificação with the thumbnail; Sim (Alt+S) / Não; Esc = No. Folder: "Excluir Pasta" / "Esta pasta é muito grande para a Lixeira." ⏎ ⏎ "Deseja excluí-la permanentemente?" — **INFERIDO** (the same sentence in the feminine; the title and lines are those of the measured folder box). en: "This file is too large for the Recycle Bin." ⏎ ⏎ "Do you want to permanently delete it?" — NÃO MEDIDO (from memory). The path: `ExplorerTransferDialog::error()` (the Trash operation's window is the app's) sees `G_IO_ERROR_NO_SPACE` (no space / quota at the Trash location) in a `Trash` operation and calls `ExplorerFilePrompts::askTooLargeForTrash(item)`: the same `Confirm` box as the other deletions (No default; Yes default only with `ConfirmDeleteYesDefault`; 400 ms shield; Esc / X / Alt+F4 = No; one question at a time: if another is open the item is left). **Nothing is deleted at once**: a Yes only notes the item (`deleteAfterOperation`) and `error()` returns CONTINUE (the Trash job goes on to the next item); when the operation ends, the item goes to `deleteFiles(prompt = false)` (the "Yes" was already given in this box); a **cancel** of the operation empties the list (nothing is deleted behind the scenes), a No leaves the item where it is. Other Trash errors (permission, I/O…) and the same error in Copy / Move / Delete follow the usual error page (test). **Declared differences:** in Windows it is the `OperationStatusWindow` window (449×253, top-left corner, clock icon, "Mais detalhes" disabled, no icon in the body); in the app it is the 482 px `Confirm` box centred (with the sheet-with-X icon, 218 px high because of the two sentences) — the measurement only describes the text and the behaviour, the drawing is that of the other deletions.
**What libfm's overlay STILL does (gap, not avoidable: the overlay is fixed).** libfm's `TrashJob` handles `G_IO_ERROR_NOT_SUPPORTED` **by itself**: it collects the item in `unsupportedFiles` and, at the end of the work, `FileOperation::onJobFinish` opens its own question ("Excluir permanentemente?", default No, no shield, no user option) — that error **never** goes through `error()`, so the app does not intercept it. The app avoids the case BEFORE (`trashSupport`/`access::can-trash`, §11.7); what remains is the volume that says "yes" and then refuses (a Trash that could not be created on the spot). `G_IO_ERROR_NO_SPACE` and the other errors become `emitError` → the app's window, which is where the new box comes in. No libfm code was changed.

**"Excluindo…" (Deleting…) (permanent deletion and "Esvaziar Lixeira").** The window was already the app's: `ExplorerTransferDialog` in "items" mode (the same measured design as the copy: 449×165 / 287, bar 395×15 `#60CDFF`/`#383838`, graph 395×80 in **items/s**, "Nome / Tempo restante / Itens restantes" (Name / Time remaining / Items remaining), yellow `#FCE100` when paused, light and dark) — libfm's dialog never appears (`setDialogFactory`). What was missing and went in: (a) **the delay** — libfm shows the window at 1.0 s (`SHOW_DLG_DELAY`) and Windows measured 1.11–1.40 s (`w11-ref/5-excluindo`): the delete / recycle windows wait `kExtraShowDelayMs` = 200 ms more (1.2 s in total); an operation that ends in that time never shows a window; an error or conflict page and `showNow()` show it at once; copy / move were not measured and do not change; (b) "Itens restantes: **N (tamanho)**" also on deletion (the delete job knows the bytes; the Trash one counts items in both numbers and shows no size); (c) cancellation and legibility tests. **Pause / Resume: NOT offered for deletion** — libfm's `DeleteJob` does not cooperate with pausing (`supportsCooperativePause()` is `false`; only the copy of a native file has the pause point of patch 0002) and the overlay does not change: the button is hidden (a disabled button would fake a feature) and Cancel keeps the measured place. **Cancel really works**: `reject()` → `requestCancellation()`; `DeleteJob` checks `isCancelled()` between items (real test: an item that fails, error page open with the work stopped, click on Cancel of the "Excluindo" window, "Ignorar" (Ignore) → the following items remain on disk). "Mais detalhes" expands the graph and the three lines (already tested in wave 6; captures of this wave). Measured and checked in the captures: title "N% concluído", "Pausado - N% concluído" (yellow), folder link, label "Velocidade: N itens/s" (Speed: N items/s). **Light theme: NOT MEASURED** (the light captures are the engine's inference: the same tones as the light copy dialog, `docs/fidelity/transfer-dialog.md`). Contrast ≥ 4.5:1 measured in pixels (summary, percentage, lines, "Mais detalhes"; ≥ 3:1 on the ✕ glyph) with the app's real stylesheet, light and dark, DPR 1 / 2, delete and recycle, collapsed and expanded.

**Gaps that remain (w17).** "Several items" variant of the "too large" box (not measured on Windows and does not exist here: the error arrives **per item**, so each large item has its own one-item box); Pause on deletion (libfm); the drawing of the "too large" box (Windows operation window); en text of "too large"; "Excluindo" in the light theme and the collapsed paused state; singular ("1 item") and "Preparando" (Preparing) of the deletion progress; the file wording of the late box when the item was a folder (fixed in place, but the app opens before knowing); the clock icon in the title bar of the "too large" box.
