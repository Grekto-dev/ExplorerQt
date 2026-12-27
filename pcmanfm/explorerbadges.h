// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Where the marks over the icons of a file list go (docs/fidelity/icon-themes.md, "The shortcut mark").

class QAbstractItemView;

namespace PCManFM {

// libfm-qt's FolderItemDelegate paints the arrow of a symbolic link in the TOP left quadrant of the icon; Windows puts it in the BOTTOM left one.
// Moves it there, in every mode and size. The delegate's other marks stay where they were, except one: the warning of a .desktop file that is not
// trusted also lives in the bottom left quadrant, so on an item that is a link too it goes to the top left one instead of covering the arrow.
// Call after every FolderView::setViewMode() (libfm makes a new delegate); calling it again on the same delegate does nothing.
void explorerPlaceLinkBadge(QAbstractItemView* view);

}   // namespace PCManFM
