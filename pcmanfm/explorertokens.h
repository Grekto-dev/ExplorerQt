// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Shared colour/size tokens of the Explorer look. Light values are MEASURED on Windows 11 (light theme, 96 dpi;
// .state/fidelity/reference/phase5/light-*/measurements.json and crops A03/A11/A12/A13). Dark values are our own
// legible counterparts (fase 2) and are NOT measured in this phase. Mica does not exist on Linux: the measured strip
// colour is Mica tinted by the blue wallpaper, so the light strip below is that measured sample used as a solid colour.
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
    const char* menuBg;          // QMenu (UNMEASURED until partB: #f9f9f9 seen in A11-hover-mais)
    const char* menuBorder;      // UNMEASURED
    const char* menuHover;       // UNMEASURED
    const char* segHover;        // address segment hover (#f2f3f4)
    const char* windowBorder;    // 1px window border (#7f93a1 sample)
};

inline constexpr Chrome kLight{
    "#f0f5f9", "#ccdeeb", "#c2d0df", "#f0f5f9", "#dfe9f1", "#f0f5fa", "#bfcbda", "#fbfcfd", "#f5f7f9", "#ffffff",
    "#ecedee", "#0067c0", "#ffffff", "#c0cbda", "#c0cbda", "#e7edf0", "#dfe6ea", "#f6f6f6", "#f9f9f9", "#c4d5e4",
    "#c42b1c", "#c43e30", "#1b1b1b", "#6d6d6d", "#a0a0a0", "#f9f9f9", "#d7d7d7", "#f0f0f0", "#f2f3f4", "#7f93a1"};

inline constexpr Chrome kDark{
    "#202020", "#1c1c1c", "#2b2b2b", "#2b2b2b", "#262626", "#2b2b2b", "#383838", "#333333", "#383838", "#1f1f1f",
    "#4a4a4a", "#60cdff", "#272727", "#383838", "#3d3d3d", "#363636", "#404040", "#323232", "#3a3a3a", "#3b3b3b",
    "#c42b1c", "#c43e30", "#f0f0f0", "#a6a6a6", "#7d7d7d", "#2b2b2b", "#454545", "#3a3a3a", "#3a3a3a", "#3a3a3a"};

inline constexpr const Chrome& chrome(bool dark) { return dark ? kDark : kLight; }

// Geometry (px at 96 dpi, measured: heights_px in measurements.json).
inline constexpr int kStripHeight = 38;    // tab/title strip, +1 divider
inline constexpr int kAddressRowHeight = 48;
inline constexpr int kCommandBarHeight = 46;
inline constexpr int kFieldHeight = 32;    // address/search field inside the 48px row
inline constexpr int kFontPointSize = 9;   // 9 pt == 12 px at 96 dpi (CaptionFont, UNMEASURED beyond registry)

}  // namespace PCManFM::ExplorerTokens
