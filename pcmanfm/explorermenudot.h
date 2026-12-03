// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The option mark of the Windows 11 menus: a dot, not a check mark. Measured on the VM (dark Classificar menu of the Lixeira, 100 %): a 6 x 6 px box
// holding a circle of diameter 5 (R 2.5, centred in the box), 18 px inside the menu's inner left edge (19 px from the outer edge) and centred on the row;
// colour = the secondary text colour (dark: white 77.2 % = 207 on 44; light: black 62 %, inferred from the WinUI token, not measured).
//
// A QSS menu draws a checkable action's ICON where it would draw the check mark, so an exclusive action that carries this icon shows the dot while it is
// checked (the icon's On state) and nothing while it is not (the Off state is empty): the style, the layout direction and the device pixel ratio do the
// rest. Used for the exclusive groups of the Classificar menu (columns, direction); every other menu keeps its check marks.
#ifndef PCMANFM_EXPLORERMENUDOT_H
#define PCMANFM_EXPLORERMENUDOT_H

#include <QIcon>

namespace PCManFM {

// One engine per call; the icon follows the palette (dark/light) and the layout direction at paint time.
QIcon explorerMenuDotIcon();

// Geometry of the dot in logical px inside the icon box the menu hands out (16 x 16 at 100 %): where the circle's left edge and centre sit.
struct ExplorerMenuDotGeometry { double diameter, left, centreY; };
ExplorerMenuDotGeometry explorerMenuDotGeometry(int boxWidth, int boxHeight);

}   // namespace PCManFM

#endif
