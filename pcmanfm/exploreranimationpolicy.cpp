// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "exploreranimationpolicy.h"
#include <QtGlobal>

namespace PCManFM {
namespace ExplorerAnimationPolicy {

Motion motionFor(Kind kind) {
    // Windows 11 26H2 reference VM, dark theme (.state/p10/anim: anim-measure.json, median "settle" ms after the first changed frame).
    switch(kind) {
    case Kind::ContextMenu: return {0, 0};     // Windows: context_menu_file_open 155 (77-229); the owner's decision: no fade (speed)
    case Kind::Menu:        return {155, 0};   // the context-menu fade of the VM (155); Esc / click outside / item chosen: one frame
    case Kind::Submenu:     return {225, 0};   // submenus (View, New) 180-270 ms (reveal + fade), centre of the range; Esc: one frame
    case Kind::CommandMenu: return {216, 204}; // commandbar_menus_open 216 (0-259) and commandbar_menus_close_esc 204 (0-369): fades out too
    case Kind::Flyout:      return {216, 0};   // address_bar_flyout_open inconclusive (2 of 5 animated over ~233 ms): as a command-bar flyout
    case Kind::ToolTip:     return {188, 0};   // tooltip_item_infotip 188 (0-296), opacity only
    }
    return {};
}

bool animates(Kind kind) {
    const Motion m = motionFor(kind);
    return m.openMs > 0 || m.closeMs > 0;
}

Kind cascadeKind(Kind parent, Kind own) {
    if(parent == Kind::ContextMenu) return Kind::ContextMenu;
    if(own == Kind::Menu || own == Kind::CommandMenu) return Kind::Submenu;
    return own;
}

double easeOut(double t) {
    t = qBound(0.0, t, 1.0);
    const double u = 1.0 - t;
    return 1.0 - u * u * u;
}

bool popupAnimationsEnabled(const Environment& env) {
    if(env.override == QLatin1String("0")) return false;
    if(env.override == QLatin1String("1")) return true;
    // Wayland: a popup's opacity is not honoured (no _NET_WM_WINDOW_OPACITY); offscreen/minimal: nothing on screen to fade.
    if(env.platform != QLatin1String("xcb")) return false;
    return env.compositor && env.systemAnimations;
}

}   // namespace ExplorerAnimationPolicy
}   // namespace PCManFM
