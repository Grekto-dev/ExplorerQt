// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Open/close fades of the app's popups (menus, submenus, command-bar drop-downs, flyouts, tool tips), as Windows 11 does them
// (docs/fidelity/animations.md). Only the WINDOW OPACITY changes (_NET_WM_WINDOW_OPACITY, blended by the compositor): the popup is not
// repainted per frame and its geometry never moves. One QVariantAnimation per visible popup, created at show and deleted when it ends or
// the popup hides; nothing runs at rest. Without a compositor, on Wayland/offscreen or with the system animations off, popups show and
// hide at once. EXPLORER_ANIMATIONS=0/1 forces the choice.
#include "exploreranimationpolicy.h"

class QWidget;

namespace PCManFM {
namespace ExplorerPopupMotion {

using Kind = ExplorerAnimationPolicy::Kind;

// Idempotent. A ContextMenu/CommandMenu popup that opens while another popup is open (a cascading menu) fades as a Submenu.
void attach(QWidget* popup, Kind kind);

// The live decision (env override, platform, compositor of the popup's screen, GSettings enable-animations followed by signal).
bool enabled(const QWidget* popup = nullptr);

}   // namespace ExplorerPopupMotion
}   // namespace PCManFM
