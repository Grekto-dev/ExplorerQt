// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Shared colour/size tokens of the Explorer look. Light reference: 96 DPI, phase 5 crops A03/A11/A12/A13.
// Dark surface samples: .state/p5/visual-20261118/vm-dark-details.png (1104x642, 96 DPI, client coordinates).
// Mica varies over the frame; Qt uses representative solid samples, not the material or wallpaper.
#pragma once

namespace PCManFM::ExplorerTokens {

struct Chrome {
    const char* window;          // main window / margin
    const char* stripBg;         // tab/title strip (Mica sample #ccdeeb light)
    const char* stripDivider;    // 1px under the strip (#c2d0df light, y=39)
    const char* tabActive;       // active tab == address row bg (#f0f5f9 / #f0f5fa)
    const char* tabHover;        // inactive tab hover (UNMEASURED: derived)
    const char* rowBg;           // address row (#f0f5fa), y=40..87
    const char* rowDivider;      // #bfcbda, y=88
    const char* field;           // address field (#fbfcfd), search (#fafcfd)
    const char* fieldHover;      // search hover (#f5f7f9)
    const char* fieldEdit;       // address in edit mode / search focus (#ffffff)
    const char* fieldEditBorder; // 1px (#ecedee)
    const char* accent;          // focus underline (#0067c0), selection (#0078d4)
    const char* commandBg;       // #ffffff
    const char* commandDivider;  // #c0cbda, y=135
    const char* commandSep;      // vertical separators between command groups (UNMEASURED: derived from divider)
    const char* navHover;        // address-row button hover (#e7edf0)
    const char* navPressed;      // UNMEASURED: derived
    const char* cmdHover;        // command button hover (#f6f6f6)
    const char* cmdPressed;      // command button pressed (#f9f9f9)
    const char* capHover;        // min/max hover (#c4d5e4)
    const char* closeHover;      // #c42b1c
    const char* closePressed;    // #c43e30
    const char* text;            // primary (#1b1b1b)
    const char* textSecondary;   // #6d6d6d
    const char* textDisabled;    // UNMEASURED: derived
    const char* menuBg;          // QMenu (light partB B01: #fcfcfc; dark UNMEASURED: own value)
    const char* menuBorder;      // light partB: 1px ~#f0f0f0; dark UNMEASURED (own value)
    const char* menuHover;       // light partB: #f2f2f3; dark UNMEASURED (own value)
    const char* segHover;        // address segment hover (#f2f3f4)
    const char* windowBorder;    // 1px window border (#7f93a1 sample)
    const char* menuSep;         // QMenu separator (light partB: 1px #ededed; dark UNMEASURED)
    const char* tipBg;           // tooltip fill (light partB #f9f9f9; dark UNMEASURED)
    const char* tipBorder;       // tooltip 1px border (light partB ~#e9e9e9; dark UNMEASURED)
    const char* iconAccent;      // command-bar glyph blue when enabled (light A11 crop: #0078d4; dark UNMEASURED: own legible blue #60cdff)
};

inline constexpr Chrome kLight{
    "#f0f5f9", "#ccdeeb", "#c2d0df", "#f0f5f9", "#dfe9f1", "#f0f5fa", "#bfcbda", "#fbfcfd", "#f5f7f9", "#ffffff",
    "#ecedee", "#0067c0", "#ffffff", "#c0cbda", "#c0cbda", "#e7edf0", "#dfe6ea", "#f6f6f6", "#f9f9f9", "#c4d5e4",
    "#c42b1c", "#c43e30", "#1b1b1b", "#6d6d6d", "#a0a0a0", "#fcfcfc", "#f0f0f0", "#f2f2f3", "#f2f3f4", "#7f93a1", "#ededed", "#f9f9f9", "#e9e9e9", "#0078d4"};

inline constexpr Chrome kDark{
    // Window background follows the content surface. Strip, strip bottom, tab, address row and field use solid samples.
    // Hover/pressed/edit states, focus accent, command-group separators, ink and outer border remain UNMEASURED.
    "#191919", "#000c19", "#000b17", "#1a2126", "#262626", "#1a2128", "#3a3a3a", "#272d34", "#383838", "#1f1f1f",
    "#4a4a4a", "#60cdff", "#191919", "#3a3a3a", "#3d3d3d", "#363636", "#404040", "#323232", "#3a3a3a", "#3b3b3b",
    // vm-dark-context-full.png did not show a popup: dark menu colours remain UNMEASURED. Dark tooltip (w7h, dark-tip-type-*.png): fill #2b2b2b, 1 px border #767676, square corners.
    "#c42b1c", "#c43e30", "#f0f0f0", "#a6a6a6", "#7d7d7d", "#2b2b2b", "#454545", "#3a3a3a", "#3a3a3a", "#3a3a3a", "#3d3d3d", "#2b2b2b", "#767676", "#60cdff"};

inline constexpr const Chrome& chrome(bool dark) { return dark ? kDark : kLight; }

// Geometry (px at 96 dpi, measured: heights_px in measurements.json).
inline constexpr int kStripHeight = 38;    // tab/title strip, +1 divider
inline constexpr int kAddressRowHeight = 48;
inline constexpr int kCommandBarHeight = 46;
inline constexpr int kFieldHeight = 32;    // address/search field inside the 48px row
inline constexpr int kMenuItemHeight = 32;   // partB: item step 32 px (separator row +9 px)
inline constexpr int kMenuWidth = 339;       // partB B01: context menu of a file
inline constexpr int kFontPointSize = 9;   // 9 pt == 12 px at 96 dpi (CaptionFont, UNMEASURED beyond registry)

}  // namespace PCManFM::ExplorerTokens
