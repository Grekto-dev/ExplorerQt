// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Popups on a monitor other than the first one. A popup's native window is created with Qt's default size (100 x 30) on the first screen;
// when QWindow::setGeometry() moves it to another screen, Qt 6.8 announces the screen change BEFORE the platform window has its new
// geometry and hands the widget the OLD one (QWindowPrivate::connectToScreen -> processGeometryChangeEvent). The popup is then a 30 px
// box for a moment, and stays one when something moves it in that moment (the classic submenu placement): a submenu with a single row
// the first time it opens. Every popup is therefore given its window geometry here, with the widget's size put back right after.

class QRect;
class QWidget;

namespace PCManFM {
namespace ExplorerPopupWindow {

// Once per QApplication: every popup and tool tip window of it is put on its screen, whole, before it is mapped. Costs nothing at rest.
void install();

// Gives the popup's native window and the popup itself `geometry` (global, logical px), whatever screen it is on.
void place(QWidget* popup, const QRect& geometry);

}   // namespace ExplorerPopupWindow
}   // namespace PCManFM
