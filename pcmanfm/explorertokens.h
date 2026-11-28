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
    "#4a4a4a", "#60cdff", "#191919", "#3a3a3a", "#3d3d3d", "#363636", "#404040", "#272727", "#222222", "#3b3b3b",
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

// Wave 19: the "Menu avançado" button at the top-left of the title strip, beside the first tab (a Chrome-style "tab search" square).
// Dark values are MEASURED on the user's reference captures (.state/p8/w19-in/ref-menu-{sem-hover,hover-azul}.png, 28x28 px, radius 8, 6 px to the
// first tab): plate #3c3c3c, hover plate #004b74 (dark blue), chevron #d2e3fb (peak of the antialiased ink). The reference has no light theme: the
// light values are derived (documented in docs/fidelity/chrome-tab-menu.md): a plate one step darker than the Mica strip (#ccdeeb) with a near-black
// glyph (>= 3:1, in practice > 8:1), a light-blue hover plate (#a8c7fa) with a dark-blue glyph (#041e49).
struct TabMenuButton {
    const char* plate;     // normal
    const char* hover;     // pointer over / keyboard-selected
    const char* pressed;   // mouse down or its menu open
    const char* glyph;     // chevron on the normal plate
    const char* glyphHover;// chevron on the hover/pressed plate
    const char* focus;     // keyboard focus ring (>= 3:1 against plate and strip)
};
inline constexpr TabMenuButton kTabMenuLight{"#b9cddc", "#a8c7fa", "#8fb4f0", "#1b1b1b", "#041e49", "#0067c0"};
inline constexpr TabMenuButton kTabMenuDark{"#3c3c3c", "#004b74", "#003a5c", "#d2e3fb", "#d2e3fb", "#60cdff"};
inline constexpr const TabMenuButton& tabMenu(bool dark) { return dark ? kTabMenuDark : kTabMenuLight; }
inline constexpr int kTabMenuSize = 28;      // logical px (scales with the DPR)
inline constexpr int kTabMenuRadius = 8;
inline constexpr int kTabMenuTop = 8;        // plate top below the strip top: centred on the 31 px tab body (rows 7..37)
inline constexpr int kTabMenuGap = 6;        // plate right edge -> first tab (the reference leaves 6 px)
inline constexpr int kTabMenuLeft = 8;       // strip left edge -> plate (the strip's existing left margin)

// Wave 19 (user: "diminui em 15% os ícones" of the command bar - cut/copy/paste/rename/share/delete and the other glyphs of that bar): the glyph is drawn at
// this fraction of the 20 px icon box (the 16-unit design box: 16 -> 13.6), around the same centre; the button, its spacing and the label stay where they were.
// ONE constant for every layer of the Windows theme (Hayden / redrawn) and Fluent: the scale is applied above the layer decision (explorerchrome.cpp,
// ScaledGlyphIcon). The menus (their icons come from the same actions) are not touched: the scale is on the command-bar BUTTONS only.
inline constexpr double kCommandGlyphScale = 0.85;

// Wave 21: in the "Ícones grandes" view the ICONS (file-type and folder glyphs, their emblems) are this much bigger than before (user: +10 %); the
// THUMBNAILS (image/video previews) keep the size they always had. The only place of the factor: View::iconEdgeFor() applies it to the libfm icon
// size of the mode, View::syncThumbnailSize() gives the thumbnail loader the old edge back.
inline constexpr double kLargeIconScale = 1.10;

// Wave 19 (B): the "···" (Ver mais) button of the command bar, measured on the Windows 11 VM (build 26300, 96 dpi, .state/p8/w19-ref/settings-btn/):
// 40 x 36 plate (radius 4), plate #272727 hover / #222222 pressed on the #191919 bar (dark); light = the A11 hover/pressed fills (#f6f6f6 / #f9f9f9).
// Glyph: three dots of diameter 3.1 px, centre pitch 6.23 px, the middle dot on the plate's vertical axis and the row 0.74 px below the plate centre;
// colour #ffffff (dark) / #1b1b1b (light). Tooltip "Ver mais".
struct MorePlate { const char* hover; const char* pressed; const char* dots; };
inline constexpr MorePlate kMorePlateLight{"#f6f6f6", "#f9f9f9", "#1b1b1b"};
inline constexpr MorePlate kMorePlateDark{"#272727", "#222222", "#ffffff"};
inline constexpr const MorePlate& morePlate(bool dark) { return dark ? kMorePlateDark : kMorePlateLight; }
inline constexpr int kMoreButtonWidth = 40;
inline constexpr double kMoreDotDiameter = 3.1;
inline constexpr double kMoreDotPitch = 6.23;
inline constexpr double kMoreDotsBelowCentre = 0.74;

}  // namespace PCManFM::ExplorerTokens
