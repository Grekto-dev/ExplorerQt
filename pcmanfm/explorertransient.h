// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Phase 8 lot L7: transient menus and popups of Windows 11 File Explorer: the menu shown when files are dropped with the right
// button (and by the drop code of the libfm views), the context menu of a tab, the tooltips of the UI and the suggestion popup of the
// address bar. Measurements: .state/p8/w8-ref/M-F/RESUMO.md and .state/p8/w11-ref/2-tooltips/RESUMO.md; what was not measured is
// listed (as INFERRED) in docs/fidelity/transient-menus.md. The menus reuse the menu styles that already exist (the classic menu of
// ExplorerContextMenu for the drop menu, ExplorerAnimation::menuStyleSheet() for the tab menu): there is no parallel menu style here.
#pragma once
#include <QPoint>
#include <QString>
#include <Qt>

class QAction;
class QCompleter;
class QLineEdit;
class QMenu;
class QObject;
class QWidget;

namespace PCManFM {
namespace ExplorerTransient {

// ---- texts (Windows pt-BR wording measured; mnemonics INFERRED, unique inside each menu) -----------------------------------------
QString copyHereText();     // "&Copiar aqui"
QString moveHereText();     // "&Mover para cá"
QString linkHereText();     // "Criar &atalhos aqui"
QString cancelText();       // "Ca&ncelar"
QString closeTabText();     // "Fechar guia"
QString closeOthersText();  // "Fechar outras guias"
QString closeRightText();   // "Fechar guias à direita"
QString duplicateTabText(); // "Duplicar guia"

// ---- the menu of a drop made with the right button -------------------------------------------------------------------------------
struct DropMenuActions { QAction* copy = nullptr; QAction* move = nullptr; QAction* link = nullptr; QAction* cancel = nullptr; };
// Fills `menu` with the rows the possible actions allow (Copy, Move, Link), a separator and Cancel, in the classic style. Nothing is
// preselected and no row is bold (the Windows menu bolds the default action; this app asks on every drop, so no row is "the default").
DropMenuActions fillDropMenu(QMenu* menu, Qt::DropActions possible);
// Modal: the chosen action, or IgnoreAction (Cancel / Esc / click away).
Qt::DropAction askDropAction(Qt::DropActions possible, const QPoint& globalPos, QWidget* parent);
// libfm's own drop menu (Fm::DndActionMenu, used by the folder view and the trees) gets the same texts and style.
bool isLibfmDropMenu(const QObject* menu);
void dressLibfmDropMenu(QMenu* menu);

// ---- the context menu of a tab ----------------------------------------------------------------------------------------------------
struct TabMenu { QMenu* menu = nullptr; QAction* close = nullptr; QAction* closeOthers = nullptr; QAction* closeRight = nullptr; QAction* duplicate = nullptr; };
// Fechar guia (Ctrl+W) / Fechar outras guias / Fechar guias à direita / Duplicar guia. The two "close others" rows are disabled when
// there is nothing to close. The caller connects the actions; `parent` owns the menu.
TabMenu buildTabMenu(QWidget* parent, int tabCount, int tabIndex);

// ---- tooltips ---------------------------------------------------------------------------------------------------------------------
// Style sheet rules of QToolTip (colour, border, radius, padding per theme and kind); explorerStyleSheet() appends it.
QString tooltipStyleSheet(bool dark);
constexpr int kTipWakeUpDelayMs = 1000;    // measured 0.8-1.05 s (item tip) and 0.9-1.0 s (command bar)
constexpr int kTipGapAboveButton = 3;
constexpr int kCommandTipPadX = 4;         // + border + the label margin: 64 x 29 around "Recortar" in the VM (width = ink + 18)
constexpr int kCommandTipPadY = 2;      // px between the base of a command-bar tip and the top of its button (measured)

// ---- suggestion popup of the address bar -------------------------------------------------------------------------------------------
constexpr int kSuggestRowHeight = 40;      // measured: 3 rows = 124 px = 3 x 40 + 4
constexpr int kSuggestFrame = 2;           // 1 px border + 1 px padding on each side
constexpr int kSuggestCornerRadius = 8;    // bottom corners only
constexpr int kSuggestMaxRows = 7;         // INFERRED (not measured); more rows scroll
QString suggestStyleSheet(bool dark, bool translucent);
// Gives the completer popup of `edit` the Windows 11 look and puts it under the address field (idempotent).
void dressCompleter(QLineEdit* edit);

// Installs the application-wide hooks (drop menus of libfm, tooltips, completers). Called once by Application.
void install(QObject* application);

}  // namespace ExplorerTransient
}  // namespace PCManFM
