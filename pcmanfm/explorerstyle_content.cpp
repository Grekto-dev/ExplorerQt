// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 / content front: QSS owned by this front. The parent wires ONE line at integration:
//   widget->setStyleSheet(widget->styleSheet() + explorerContentStyleSheet(dark));
// (or the View does it itself through explorerApplyContentTheme()). Scrollbar rules are generic so the
// navigation pane reuses them; view rules are scoped by the dynamic property explorerContent=true.
// Measured (A15, light): track 16 px #f0f0f0, idle thumb #858585 2 px wide, no arrow buttons.
// UNMEASURED: hover/drag thumb width (6 px) and colours, dark counterparts.
#include "explorercontent.h"

namespace PCManFM {

QString explorerContentStyleSheet(bool dark) {
    const ExplorerContentTokens t = explorerContentTokens(dark);
    const QString track = t.scrollTrack.name(QColor::HexRgb);
    const QString thumb = t.scrollThumb.name(QColor::HexRgb);
    const QString thumbHover = t.scrollThumbHover.name(QColor::HexRgb);
    const QString bg = t.background.name(QColor::HexRgb);
    QString css;
    css += QStringLiteral(
        "QAbstractItemView[explorerContent=\"true\"] { background:%1; border:0; outline:0; }\n"
        "QScrollBar:vertical { background:%2; width:16px; margin:0; border:0; }\n"
        "QScrollBar:horizontal { background:%2; height:16px; margin:0; border:0; }\n"
        "QScrollBar::handle:vertical { background:%3; min-height:32px; margin:0 7px 0 7px; border-radius:1px; }\n"
        "QScrollBar::handle:horizontal { background:%3; min-width:32px; margin:7px 0 7px 0; border-radius:1px; }\n"
        "QScrollBar::handle:vertical:hover, QScrollBar::handle:vertical:pressed { background:%4; margin:0 5px 0 5px; }\n"
        "QScrollBar::handle:horizontal:hover, QScrollBar::handle:horizontal:pressed { background:%4; margin:5px 0 5px 0; }\n"
        "QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; background:transparent; border:0; }\n"
        "QScrollBar::add-page, QScrollBar::sub-page { background:transparent; }\n"
        "QAbstractScrollArea::corner { background:%2; }\n")
        .arg(bg, track, thumb, thumbHover);
    return css;
}

}
