// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QString>
#include <QPoint>
#include <QList>

namespace Fm { class FileMenu; class FolderMenu; }
class QAction;
class QMenu;

namespace PCManFM {
// Chrome stylesheet (tab strip, address row, command bar, menus, tooltips) for the given/current colour scheme.
QString explorerStyleSheet(bool dark);
QString explorerStyleSheet();
// Registers the embedded Selawik fonts (SIL OFL 1.1, fonts/selawik) and makes "Selawik" 9 pt (12 px at 96 dpi),
// with Noto Sans as fallback for other scripts, the application font. Idempotent. Returns true when Selawik loaded.
bool explorerInstallFonts();
// File/folder context menu (Windows 11 layout): cut/copy/rename/delete move from the list into a row of icon+label
// buttons that REUSE the libfm QActions (hidden in the list, never copied). The row sits on top when the menu opens
// below `popupPos` and at the bottom when it opens above (partB B01/B02/B04), decided when the menu is about to show.
// `popupPos` (optional) overrides QCursor::pos() as the place the menu opens at (tests).
void explorerStyleFileMenu(Fm::FileMenu* menu, const QPoint& popupPos);
void explorerStyleFileMenu(Fm::FileMenu* menu);
// Background menu of a folder (modern layout): no icon row, except a single "Colar" button when the clipboard holds files.
// The libfm Paste entry always leaves the list (it is the button or nothing: what does not apply is removed, not greyed).
void explorerStyleFolderMenu(Fm::FolderMenu* menu, const QPoint& popupPos);
void explorerStyleFolderMenu(Fm::FolderMenu* menu);
// The next explorerStyleFileMenu()/explorerStyleFolderMenu() call belongs to a menu opened with the keyboard (Menu key, Shift+F10):
// the first button of the icon row takes the focus on show, as on Windows. View sets it around the context-menu event.
void explorerSetKeyboardContextMenu(bool keyboard);
// The same icon row for a menu the app builds itself (the drive menu of This Computer): one button per entry, in the order given, each forwarding to
// its QAction (which does not have to be in the list). Also gives the menu the modern sheet (28 px pill, 9 px separators). Nothing is added to the
// menu until it shows; with no buttons only the sheet is applied.
struct ExplorerMenuRowButton {
    QAction* action;
    QString id;      // object name of the button
    QString glyph;   // icon role: cut, copy, paste, rename, share, delete
    QString label;
    QString tip;
    bool accent = true;
};
void explorerInstallMenuIconRow(QMenu* menu, const QList<ExplorerMenuRowButton>& buttons);
// Address bar (Fm::PathBar): first segment becomes the Fluent computer glyph (icon only, name in the tooltip);
// re-applied whenever the bar rebuilds its segments. Safe to call repeatedly on the same bar.
void explorerPolishAddress(QWidget* pathBar);
}
