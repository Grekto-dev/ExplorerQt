// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QPoint>
#include <QString>
#include <QStringList>

class QAction;
class QMenu;
namespace Fm { class FileMenu; class FolderMenu; }

namespace PCManFM {

// Windows 10 style ("classic") context menus, enabled by Settings::classicContextMenu() (Folder Options > Geral).
// Geometry measured on .state/p5/props-20261121/ctx-classic-folder.png (Windows 11 "Mostrar mais opções", dark, 96 dpi):
// see docs/fidelity/context-menu-reference.md.
namespace ExplorerContextMenu {

inline constexpr int kItemHeight = 24;      // row step
inline constexpr int kSeparatorHeight = 7;  // 3 px + 1 px line + 3 px
inline constexpr int kVerticalPadding = 4;  // between border and first/last row
inline constexpr int kCornerRadius = 4;     // outer corner (reference rows 299-302: 4 px clipped)
inline constexpr int kSeparatorInset = 4;   // divider starts 4 px inside the 1 px border on both sides (offsets 5..300 of 306)
inline constexpr int kMinimumWidth = 306;   // outer width incl. 1 px border
inline constexpr int kTextOffset = 36;      // text left edge inside the border
inline constexpr int kIconOffset = 10;      // 16 px icon left edge inside the border

// Existing libfm/View actions the classic menu re-uses (never duplicated).
struct FileMenuParts {
    QAction* newTab = nullptr;      // "Abrir em nova guia" (folders)
    QAction* newWindow = nullptr;   // "Abrir em nova janela" (folders)
    QAction* terminal = nullptr;    // "Abrir no Terminal" (folders); hidden when no terminal command is configured
};

// True when the running Application's settings ask for the classic menus (false without an Application).
bool classicEnabled();

QString classicStyleSheet(bool dark);

// Re-arranges an Fm::FileMenu in place (same QActions, same behaviour) into the Windows 10 order.
// Idempotent. `terminalConfigured` hides "Abrir no Terminal" when there is no terminal command.
void styleClassicFileMenu(Fm::FileMenu* menu, const FileMenuParts& parts, bool terminalConfigured);
// Same for the empty-area menu (no measured reference; same aesthetics).
void styleClassicFolderMenu(Fm::FolderMenu* menu, QAction* terminal, bool terminalConfigured);

// Pure helpers (also used by the tests).
QString windowsQuotedPaths(const QStringList& paths);        // "C:\a"\n"C:\b" analogue: "/a"\n"/b"
QString shortcutNameFor(const QString& dir, const QString& baseName);  // "<name> - Atalho", " (2)"... until free

}  // namespace ExplorerContextMenu
}  // namespace PCManFM
