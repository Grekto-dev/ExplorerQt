// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Widget-free rules of the open/close animations (docs/fidelity/animations.md): which popup fades, for how long, on which curve, and when
// nothing animates at all. Measured on the Windows 11 reference VM (frame-by-frame, ~17-25 fps, +-1 frame); the test walks the measured JSON.
#include <QString>

namespace PCManFM {
namespace ExplorerAnimationPolicy {

enum class Kind {
    ContextMenu,   // right-click menus (file, folder, background, nav pane, This PC, tab; modern list and classic) and EVERY menu opened from
                   // one (New, Open with, Send to, Sort by...): no motion at all. Windows fades them in (~155 ms); the owner chose an instant
                   // menu for speed on old hardware, so the app does not even watch them (no filter, no timer, no window opacity).
    Menu,          // the other app menus opened by a button (plain command-bar drop-downs, the corner menu, file-dialog menus): fade in,
                   // close at once
    Submenu,       // a cascading menu opened from a Menu/CommandMenu: fade in, close at once
    CommandMenu,   // drop-downs of the command bar and its "..." menu: fade in AND fade out
    Flyout,        // address-bar chevron flyout: fade in (as a command-bar flyout), close at once
    ToolTip,       // the app's tool tips (QToolTip label): fade in, close at once
};

struct Motion {
    int openMs = 0;    // 0 = appears at once
    int closeMs = 0;   // 0 = disappears at once (no exit fade)
};

// Measured medians of "settled after the first changed frame" (lower bound of the duration; the upper bound is one frame interval more).
Motion motionFor(Kind kind);

// False when the kind never moves (open and close at once): such a popup is not watched at all.
bool animates(Kind kind);

// The kind a menu gets when it opens while another popup (`parent`) is open, i.e. as a cascade of it: everything opened from a context
// menu stays instant; a Menu/CommandMenu opened from another popup fades as a Submenu; the rest keeps its own kind.
Kind cascadeKind(Kind parent, Kind own);

// The shape of every fade: cubic ease-out (1 - (1 - t)^3). The VM could not resolve the menu curves (fit rms > 0.08); the reliable fits
// of the same family (dialogs, restore) are ease-out. t in [0, 1] -> progress in [0, 1], monotonic.
double easeOut(double t);

// Hover time before a submenu opens (SPI_GETMENUSHOWDELAY on the VM: 400 ms; measured 420 ms incl. ~20 ms of VM latency).
constexpr int kSubmenuDelayMs = 400;

// Everything that decides whether the app animates at all, read by the caller (no widgets, no I/O here).
struct Environment {
    QString platform;             // QGuiApplication::platformName(): only "xcb" can fade a popup (window opacity via the compositor)
    bool compositor = false;      // a compositing manager owns _NET_WM_CM_S<screen>: without one _NET_WM_WINDOW_OPACITY does nothing
    bool systemAnimations = true; // GSettings enable-animations (Cinnamon and/or GNOME interface schema), true when no schema exists
    QString override;             // EXPLORER_ANIMATIONS: "0" never, "1" always (tests and users), anything else = follow the rules
};
bool popupAnimationsEnabled(const Environment& env);

// Top-level windows and dialogs: the window manager animates map/close/minimize/maximize (Cinnamon: desktop-effects for normal windows,
// desktop-effects-on-dialogs for dialogs). The app never animates them, so there is no double animation, and a user who turned the WM
// effects off gets no motion from the app either.
constexpr bool appAnimatesTopLevelWindows() { return false; }

}   // namespace ExplorerAnimationPolicy
}   // namespace PCManFM
