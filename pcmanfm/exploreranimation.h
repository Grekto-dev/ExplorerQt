// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QString>

class QWidget;
class QMenu;

namespace PCManFM {
// State styling is immediate: the reference cadence cannot resolve sub-frame timing.
class ExplorerAnimation final {
public:
    // True when the application palette/colour scheme is dark (decided when widgets are styled).
    static bool darkMode();
    // Maps the measured light colours of a stylesheet to the dark counterpart; identity in light mode.
    static QString themed(const QString& lightStyleSheet, bool dark = darkMode());
    static QString menuStyleSheet();
    // Wave 11 (item K): the dropdowns of the command bar (New, Sort, View) = menuStyleSheet() with the icon column and the
    // labels pushed kCommandMenuIconShift logical px to the right (the icons were glued to the edge of the hover plate). The context menus
    // keep menuStyleSheet() / their own sheet untouched.
    static constexpr int kCommandMenuIconShift = 5;
    static QString commandMenuStyleSheet();
    static void styleCommandMenu(QMenu* menu);
    static QString buttonStyleSheet();
    // menuStyleSheet() + the fade of a menu opened by a button (ExplorerAnimationPolicy::Kind::Menu).
    static void styleMenu(QMenu* menu);
    // menuStyleSheet() for a right-click menu or a menu opened from one: opens at once (Kind::ContextMenu, not watched).
    static void styleContextMenu(QMenu* menu);
    static void styleButton(QWidget* button);
};
}
