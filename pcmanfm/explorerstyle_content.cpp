// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 / content front: QSS owned by this front. The parent wires ONE line at integration:
//   widget->setStyleSheet(widget->styleSheet() + explorerContentStyleSheet(dark));
// (or the View does it itself through explorerApplyContentTheme()). Scrollbar rules are generic so the
// navigation pane reuses them; view rules are scoped by the dynamic property explorerContent=true.
// Measured (A15, light): track 16 px #f0f0f0, idle thumb #858585 2 px wide, no arrow buttons.
// UNMEASURED: hover/drag thumb width (6 px) and colours, dark counterparts.
#include "explorercontent.h"

namespace PCManFM {

// Single owner of every QScrollBar rule (file list AND navigation pane: the nav front appends this sheet).
QString explorerScrollBarStyleSheet(bool dark) {
    const ExplorerContentTokens t = explorerContentTokens(dark);
    const QString track = t.scrollTrack.name(QColor::HexRgb);
    const QString thumb = t.scrollThumb.name(QColor::HexRgb);
    const QString thumbHover = t.scrollThumbHover.name(QColor::HexRgb);
    return QStringLiteral(
        "QScrollBar:vertical { background:%1; width:16px; margin:0; border:0; }\n"
        "QScrollBar:horizontal { background:%1; height:16px; margin:0; border:0; }\n"
        "QScrollBar::handle:vertical { background:%2; min-height:32px; margin:0 7px 0 7px; border-radius:1px; }\n"
        "QScrollBar::handle:horizontal { background:%2; min-width:32px; margin:7px 0 7px 0; border-radius:1px; }\n"
        "QScrollBar::handle:vertical:hover, QScrollBar::handle:vertical:pressed, QScrollBar[explorerHover=\"true\"]::handle:vertical { background:%3; margin:0 5px 0 5px; }\n"
        "QScrollBar::handle:horizontal:hover, QScrollBar::handle:horizontal:pressed, QScrollBar[explorerHover=\"true\"]::handle:horizontal { background:%3; margin:5px 0 5px 0; }\n"
        "QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; background:transparent; border:0; }\n"
        "QScrollBar::add-page, QScrollBar::sub-page { background:transparent; }\n"
        "QAbstractScrollArea::corner { background:%1; }\n")
        .arg(track, thumb, thumbHover);
}

QString explorerContentStyleSheet(bool dark) {
    const ExplorerContentTokens t = explorerContentTokens(dark);
    // in-line rename editor, MEASURED (M-C, lot L3): 1 px border #000 (light) / #fff (dark), background #fff / #212121, text selection #0078d4 with
    // white ink, the selection starts 4 px inside the border (1 px border + 1 px padding + the line edit's own 2 px margin)
    const QString editorBackground = dark ? QStringLiteral("#212121") : QStringLiteral("#ffffff");
    // w46: the header of a Details list IS a QAbstractItemView, so the window's own `QAbstractItemView { background:white }` (#272727 once themed dark)
    // paints it, and QStyleSheetStyle then leaves the room beside the last section (CE_HeaderEmptyArea, also the left side in RTL) to that
    // background: a lighter band. Explorer paints it like the sections (docs/fidelity/header-empty-area.md). The section drawing itself is
    // ExplorerContentStyle's (CE_HeaderSection); only the fill of the bar changes.
    return QStringLiteral("QAbstractItemView[explorerContent=\"true\"] { background:%1; border:0; outline:0; }\n"
                          "QAbstractItemView[explorerContent=\"true\"] QHeaderView { background:%1; border:0; }\n"
                          "QAbstractItemView[explorerContent=\"true\"] QLineEdit, QAbstractItemView[explorerContent=\"true\"] QTextEdit "
                          "{ background:%4; color:%2; border:1px solid %3; border-radius:0; padding:0 0 0 1px; selection-background-color:#0078d4; selection-color:#ffffff; }\n"
                          // p12, owner's recording (icon modes): 1 px of room above/below the lines, ~2 px beside them (EditorFilter::fitIconEditor)
                          "QAbstractItemView[explorerContent=\"true\"] QTextEdit { padding:1px 2px; }\n")
               .arg(t.background.name(QColor::HexRgb), t.text.name(QColor::HexRgb), t.editorBorder.name(QColor::HexRgb),
                    editorBackground)
        + explorerScrollBarStyleSheet(dark);
}

}
