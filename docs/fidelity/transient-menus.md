# Transient menus and popups (batch L7)

Measurements from Windows 11 pt-BR (1440x900, 96 DPI, light and dark): `.state/p8/w8-ref/M-F/RESUMO.md` (tab menu, right-button drop menu, button
tooltip, address bar suggestions, "open many items") and `.state/p8/w11-ref/2-tooltips/RESUMO.md`
(list item tooltip, from another agent: here only consistency is kept). Code: `pcmanfm/explorertransient.{h,cpp}` (new module, all
the text and style of the four items), with small hooks in `application.cpp`, `explorerchrome.cpp`, `explorercontextmenu.{h,cpp}`,
`explorerstyle_nav.cpp` and `mainwindow.cpp`. Tests: `tests/transient/tst_transient.cpp` (25 cases).

## 1. Right-button drop menu

| measured | in the app |
|---|---|
| `Copiar aqui` (Copy here), **`Mover para cá`** (Move here), `Criar atalhos aqui` (Create shortcuts here), separator, `Cancelar` (Cancel) (exact text; the brief said "Mover aqui", the capture says "Mover para cá" and the capture wins) | the same texts (`tr()`, context `PCManFM::ExplorerTransient`; en: Copy here / Move here / Create shortcuts here / Cancel) |
| classic menu (small corners, 22 px row, text 39 px from the edge, borders `#3E3E3E`/`#E5E5E5`, background `#2B2B2B`/`#F9F9F9`) in any configuration | `ExplorerContextMenu::applyClassicStyle` (the SAME constants as the classic menu and the navigation pane menu: no parallel style) |
| `Cancelar` and Esc close without copying | same (test with the real libfm menu: Esc neither copies nor moves anything) |

Where it appears: (a) the navigation pane menu (`askDropAction`, `explorerstyle_nav.cpp`: the body became a call to
`ExplorerTransient::askDropAction`); (b) the libfm menu (`Fm::DndActionMenu`, used by the folder view and the trees on a drag with
the right button and on a drag between filesystems): the class is neither exported nor changeable without touching the overlay, so an application event
filter (`ExplorerTransient::install`, on the menu's `Polish`) recognizes the rows by libfm's words (source and translated),
swaps the text, removes the icon from "Copy here" and applies the classic style. A left-button drag on the same drive still moves
without a menu (`View::eventFilter`, it was already like that).

**Deliberate / inferred divergences**
* **No bold row.** Windows puts the default action in bold (Move on the same drive; "Copiar para cá" (Copy here) between drives, NOT
  MEASURED). Here the menu never knows which is the default (libfm does not say) and a bold "default" on a destructive action (Move) is
  misleading: nothing comes armed on opening (`activeAction() == nullptr`); the first Enter key only arms the first row (Copy — QMenu does
  that), the second one executes.
* 24 px row (classic menu constant, `kItemHeight`) instead of 22 px; width = text + 36 + 76 (classic menu rule): 204x113
  px with the app font against 190x103 in the VM (Segoe UI font). Accepted so as not to create a second style.
* **Inferred** accelerators (the capture does not show the underlines): `C`opiar, `M`over, `a`talhos, `n` of Cancelar (en: C, M, S, A); unique
  in the menu, underlined only after Alt (the classic menu's `MnemonicStyle`).
* "Copiar para cá" between drives and the text with no possible actions (libfm's "Cannot drop here", which keeps libfm's text): NOT MEASURED.

## 2. Tab context menu

Measured: `Fechar guia` (Close tab) (`Ctrl+W` on the right, X icon), `Fechar outras guias` (Close other tabs) and `Fechar guias à direita` (Close tabs to the right) (no icon, **disabled with 1 tab**),
`Duplicar guia` (Duplicate tab) (two-sheet icon), no separators; modern menu (8 px corners, 1 px border) at the click point.

In the app: `ExplorerTransient::buildTabMenu` (4 rows in the same order; the shortcut goes in the text, after a TAB, so as not to register a second
`Ctrl+W`), style `ExplorerAnimation::styleMenu` (`menuStyleSheet`: the constants of the app's modern menus; 32 px step) plus the translucent
window when there is a compositor (the 8 px corners show up; without a compositor it stays square, like the other menus). Icons: `close` and `copy`
from the icon set (Microsoft's "duplicate" drawing is not copied: **inferred** with the double sheet). pt/en texts with `tr()`;
no accelerators (the Windows menu has none; those of the classic menu belong only to the classic one).

Enabling: `Fechar outras guias` with more than 1 tab; `Fechar guias à direita` only if there is a tab to the right (**inferred**: only the 1-tab case was measured).
`Duplicar guia` opens a new tab with the same path (`addTab(page->path(), viewFrame)`; Windows was not measured after the click).

Hunk in `mainwindow.cpp` (`MainWindow::tabContextMenu`, ~35 lines replaced by ~12): the old menu goes away (conditional `Fechar guias anteriores/seguintes/
outras` + "Configurações de visualização personalizadas"). Declared effects: (i) `Fechar guias anteriores` (Close previous tabs)
(`actionCloseLeft`) no longer has an entry in the interface (Windows has none; the slot remains, `closeOtherTabs` uses it); (ii) the custom
view actions remain in the "Configurações de visualização personalizadas" (Custom view settings) submenu of the View menu of the advanced menu.

## 3. Tooltips

| measured | in the app |
|---|---|
| delay ≈ 0.9–1.0 s (button), 0.8–1.05 s (item) | `SH_ToolTip_WakeUpDelay` = 1000 ms (`application.cpp`, previously 500 ms "partB") |
| command bar button: 64x29, **centered on the button and 3 px above** it, text 10 px from the edge; dark `#2C2C2C`, text `#FFFFFF`, NO visible border, corners ≈4 px; light `#F9F9F9`, border `#E5E5E5`, text `#1B1B1B`, corners ≈4 px | `ExplorerTransient` handles the `QEvent::ToolTip` of the bar buttons (`explorerCommands`): `QToolTip::showText` + position (center − half the width, bottom 3 px above), the label's own stylesheet (`commandTipStyleSheet`, padding `kCommandTipPadX/Y`), repositions on every `Resize`. Measured in the app: 64x30 for "Recortar" (Cut) |
| list item (other agent): dark `#2B2B2B`/`#767676`, square corners; light `#F9F9F9`/`#E5E5E5`, ≈3 px; height 15·N+5, ink 6–7 px in | global `QToolTip` in `explorerStyleSheet` → `ExplorerTransient::tooltipStyleSheet` (color/border/radius per theme; padding `0 2px`, the ink sits at ≈7 px) |

* The light border token (`#e9e9e9`) was replaced by the measured `#e5e5e5` (a local value; the token in `explorertokens.h` was left as it was).
* Translucent window (rounded corners) only with a compositor; without one, the tooltip is square (stylesheet `border-radius:0`).
* **Not done / inferred**: tooltip shadow (right/bottom, 4–5 px in the VM; the app does not draw it, the system compositor may provide its own);
  light item text `#575757` (the VM) against the app's `#1b1b1b` (a single shade; contrast ≥ 4.5:1 in both); tooltips of the address bar
  buttons and of the tabs keep Qt's default position (NOT MEASURED).
* Technical finding: a dynamic property selector (`QToolTip[x="y"]`) is not re-evaluated for the tip's label (and the property only takes effect
  after `unpolish/polish`); that is why the "command" kind uses the label's own stylesheet.

## 4. Address bar suggestions popup

Measured (`C:\Us`): docked under the field, field width (852 px), 124 px high with 3 rows (3·40 + 4), text 16 px from the edge, no
icon, no highlighted row, bottom corners ≈8 px; dark background `#2C2C2C`, border `#121212`, text `#E0E0E0`; light `#F9F9F9`, `#D2D2D2`.

In the app: `ExplorerTransient::dressCompleter` (called by the filter on the `Polish` of every `Fm::PathEdit`: the bar and the breadcrumb's
embedded editor) dresses the `QCompleter` popup (a `QListView`): stylesheet `suggestStyleSheet` (40 px row, text 16 px, highlight = the classic
menu's hover color), surface painted by the popup itself (8 px bottom corners, square top ones; translucent window only with a compositor,
otherwise a square frame), its own geometry: `x` and width of the address bar (ancestor `QWidget#explorerAddress`, otherwise the field),
right below (or above if it does not fit), height `min(rows, 7)·40 + 4`, redone when the popup opens, when the window is resized/moved and when
`QCompleter` resizes the popup after opening it. The popup does not take focus (`QCompleter` makes it the field's proxy; tested: focus
stays in the field and typing reaches it).

**Inferred**: maximum height 7 rows (Windows showed 3), thin scroll bar, highlighted row color (classic menu hover),
no shadow of its own, no entry effect.

## 5. Selecting 25/100 files and Enter

Windows 11 opens **15** items, without a warning (25 `.txt` → 15 Notepad tabs; 100 → f001…f014 + f100). The app **asks first** when there are
more than 20 items (`View::onFileClicked` and `Fm::FileMenu::onOpenTriggered`): box "Muitos arquivos" (Too many files) / "Deseja abrir esses N arquivos?" (Do you want to open these N files?),
Yes/No, **focus and Esc on "No"**. **Deliberate, safer divergence**: the behavior is not changed (opening dozens of windows through an
involuntary Enter is the risk the question avoids); Windows' silent limit of 15 is NOT copied. Validated in
`tests/transient` (pt_BR and en, 25 files selected in the real view, Enter): box title and text, default button = the button that
answers "No", nothing is opened when closing with Esc. The box is already dressed (L1: `ExplorerMessageBoxFilter`, `Yes/No` with Esc = No).

## 6. Tests (`tst_transient`, ctest `transient-dpr1/15/2`, `-font12/15`, `-clean`)

Exact pt/en texts and order of the three menus (incl. the REAL libfm menu triggered by a drop onto a folder); only the possible actions;
Esc closes; arrows/Enter/Esc/accelerators (unique; the letter triggers); nothing armed or bold on opening; the tab through the real window (Esc changes
nothing, Duplicate, Close, Close to the right, 1 tab: disabled rows); contrast ≥ 4.5:1 measured in pixels with the app's REAL stylesheet
(owner window with `QWidget { color: … }`) in light and dark: menu rows (normal and under the cursor), tooltip, popup; tooltip centered
and 3 px above, 64x30, measured colors and border, corners; popup with 0 (does not open), 1, 3, 15 and 500 rows (bar width, 124 px, maximum of 7
rows, scrolling), follows the window's resizing and movement, does not steal focus, colors/border/highlight/corners; text
fit (menus, tooltip, popup) in pt/en and with font 120 %/150 %; DPR 1/1.5/2.

## 7. Gaps

Captures only offscreen (no real compositor; the translucent corners were seen offscreen and checked by alpha, not on an X with a
compositor); no VM for a new side-by-side comparison; popup shadows, animations, Enter over the tab menu on Windows and the
drop menu between drives were not measured.
