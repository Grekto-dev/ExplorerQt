// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "exploreranimation.h"
#include "explorertokens.h"
#include "explorerpopupmotion.h"
#include <QMenu>
#include <QWidget>
#include <QApplication>
#include <QGuiApplication>
#include <QStyleHints>
#include <QPalette>
#include <QRegularExpression>
#include <QHash>

namespace PCManFM {
bool ExplorerAnimation::darkMode() {
    // The EFFECTIVE application palette decides: a dark colour scheme over a light palette
    // (e.g. a forced Fusion style) must not give light text on a light background.
    const QPalette palette = QApplication::palette();
    const int window = palette.color(QPalette::Window).lightness();
    const int text = palette.color(QPalette::WindowText).lightness();
    if(qAbs(window - text) >= 64) {
        return window < text;
    }
    // Ambiguous palette (text and background alike): the colour scheme breaks the tie.
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    if(scheme != Qt::ColorScheme::Unknown) {
        return scheme == Qt::ColorScheme::Dark;
    }
    return window < 128;
}
QString ExplorerAnimation::themed(const QString& css, bool dark) {
    if(!dark) {
        return css;
    }
    static const QHash<QString,QString> map{
        {QStringLiteral("#f8f8f8"), QStringLiteral("#202020")}, {QStringLiteral("#cfcfcf"), QStringLiteral("#3a3a3a")},
        {QStringLiteral("#202020"), QStringLiteral("#f0f0f0")}, {QStringLiteral("#e8e8e8"), QStringLiteral("#191919")},
        {QStringLiteral("#e7e7e7"), QStringLiteral("#2e2e2e")}, {QStringLiteral("white"), QStringLiteral("#272727")},
        {QStringLiteral("#d6d6d6"), QStringLiteral("#3c3c3c")}, {QStringLiteral("#a0a0a0"), QStringLiteral("#7d7d7d")},
        {QStringLiteral("#eaeaea"), QStringLiteral("#383838")}, {QStringLiteral("#dedede"), QStringLiteral("#444444")},
        {QStringLiteral("#e5e5e5"), QStringLiteral("#3a3a3a")}, {QStringLiteral("#eeeeee"), QStringLiteral("#333333")},
        {QStringLiteral("#dddddd"), QStringLiteral("#444444")}, {QStringLiteral("#fdfdfd"), QStringLiteral("#2d2d2d")},
        {QStringLiteral("#e1e1e1"), QStringLiteral("#444444")}, {QStringLiteral("#dfdfdf"), QStringLiteral("#444444")},
        {QStringLiteral("#cce8ff"), QStringLiteral("#1d4e7a")}, {QStringLiteral("#0067c0"), QStringLiteral("#60cdff")},
        {QStringLiteral("#f1f1f1"), QStringLiteral("#333333")}, {QStringLiteral("#555"), QStringLiteral("#c0c0c0")},
        {QStringLiteral("#ededed"), QStringLiteral("#3a3a3a")}, {QStringLiteral("#fafafa"), QStringLiteral("#2b2b2b")},
        {QStringLiteral("#d8d8d8"), QStringLiteral("#454545")}, {QStringLiteral("#e9e9e9"), QStringLiteral("#3a3a3a")},
        {QStringLiteral("#f9f9f9"), QStringLiteral("#2b2b2b")}, {QStringLiteral("#d7d7d7"), QStringLiteral("#454545")},
        {QStringLiteral("#f0f0f0"), QStringLiteral("#3a3a3a")}, {QStringLiteral("#e2e2e2"), QStringLiteral("#444444")},
        {QStringLiteral("#f3f3f3"), QStringLiteral("#383838")}};
    static const QRegularExpression token(QStringLiteral("#[0-9a-fA-F]{3,6}\\b|\\bwhite\\b"));
    QString out; qsizetype last = 0;
    for(auto it = token.globalMatch(css); it.hasNext();) {
        const auto m = it.next();
        out += css.mid(last, m.capturedStart() - last);
        out += map.value(m.captured().toLower(), m.captured());
        last = m.capturedEnd();
    }
    out += css.mid(last);
    // The tab close button image is fixed-colour artwork: use its light-ink twin on dark chrome.
    out.replace(QStringLiteral("places/window-close.svg"), QStringLiteral("places/window-close-dark.svg"));
    return out;
}
QString ExplorerAnimation::menuStyleSheet() {
    // partB: surface #fcfcfc, border 1px ~#f0f0f0, radius 8, hover #f2f2f3, item step 32 px (22 + 2*4 padding + 2*1 margin),
    // separator row 9 px (1 + 2*4). Transition duration/easing remain indeterminate at ~65 ms median sampling.
    const auto& c = ExplorerTokens::chrome(darkMode());
    return QStringLiteral(
        "QMenu { background:%1; color:%2; border:1px solid %3; border-radius:8px; padding:4px; }"
        "QMenu::item { min-height:22px; padding:4px 28px 4px 12px; border-radius:4px; margin:1px 2px; }"
        "QMenu::item:selected { background:%4; color:%2; }"
        "QMenu::item:disabled { color:%5; }"
        "QMenu::separator { height:1px; background:%6; margin:4px 8px; }")
        .arg(QLatin1String(c.menuBg), QLatin1String(c.text), QLatin1String(c.menuBorder), QLatin1String(c.menuHover), QLatin1String(c.textDisabled), QLatin1String(c.menuSep));
}
QString ExplorerAnimation::commandMenuStyleSheet() {
    // QSS centres the icon in a column that grows with `margin-left` (the icon box moves by half of it): twice the shift moves the box by the
    // shift. The label column moves by `padding-left` 12 -> 12 + shift, so the 17 px between the icon box and the label are kept.
    return menuStyleSheet() + QStringLiteral("QMenu::icon { margin-left:%1px; } QMenu::item { padding-left:%2px; }")
        .arg(2 * kCommandMenuIconShift).arg(12 + kCommandMenuIconShift);
}
void ExplorerAnimation::styleCommandMenu(QMenu* menu) {
    if(!menu) return;
    menu->setProperty("explorerCommandMenu", true);
    menu->setStyleSheet(commandMenuStyleSheet());
    ExplorerPopupMotion::attach(menu, ExplorerPopupMotion::Kind::CommandMenu);   // opens and closes with a fade (VM: ~216 / ~204 ms)
}
QString ExplorerAnimation::buttonStyleSheet() {
    const auto& c = ExplorerTokens::chrome(darkMode());
    return QStringLiteral(
        "QToolButton { border:0; background:transparent; border-radius:4px; }"
        "QToolButton:hover { background:%1; }"
        "QToolButton:pressed { background:%2; }"
        "QToolButton:checked { background:%2; }"
        // a button flagged plainChecked keeps its normal look while checked (the Details button: the open pane changes nothing on it)
        "QToolButton[plainChecked=\"true\"]:checked { background:transparent; }"
        "QToolButton[plainChecked=\"true\"]:checked:hover { background:%1; }"
        "QToolButton[plainChecked=\"true\"]:checked:pressed { background:%2; }"
        "QToolButton:focus { outline:1px solid %3; outline-offset:-2px; }"
        "QToolButton:disabled { color:%4; }")
        .arg(QLatin1String(c.cmdHover), QLatin1String(c.cmdPressed), QLatin1String(c.accent), QLatin1String(c.textDisabled));
}
void ExplorerAnimation::styleMenu(QMenu* menu) {
    if(!menu) return;
    menu->setStyleSheet(menuStyleSheet());
    ExplorerPopupMotion::attach(menu, ExplorerPopupMotion::Kind::Menu);   // fades in, closes at once (a cascade fades as a submenu)
}
void ExplorerAnimation::styleContextMenu(QMenu* menu) {
    if(!menu) return;
    menu->setStyleSheet(menuStyleSheet());
    ExplorerPopupMotion::attach(menu, ExplorerPopupMotion::Kind::ContextMenu);   // opens and closes at once (owner's decision)
}
namespace {
// Address-row button plates, measured on the Windows 11 VM (.state/p8/w32-ref/hover-plates.md, 96 dpi): Back/Forward/Up/Refresh have a 32 x 32
// plate (= the UIA rectangle, radius ~4, no border) whose colour is a TRANSLUCENT overlay on the row: white 6 % (hover) / 4 % (pressed) in the dark
// theme (#261d1a -> #322a27 / #2f2623), black 3.6 % / 2.4 % in the light one (#faf2f0 -> #f1e9e7 / #f4ecea). Alpha, not hex: the colour behind is the
// row (Mica), which changes with the wallpaper. QSS takes the alpha as 0..255 (6 % = 15, 4 % = 10, 3.6 % = 9, 2.4 % = 6).
struct NavPlate { const char* hover; const char* pressed; };
constexpr NavPlate kNavPlateLight{"rgba(0, 0, 0, 9)", "rgba(0, 0, 0, 6)"};
constexpr NavPlate kNavPlateDark{"rgba(255, 255, 255, 15)", "rgba(255, 255, 255, 10)"};
constexpr const NavPlate& navPlate(bool dark) { return dark ? kNavPlateDark : kNavPlateLight; }
constexpr int kNavButtonWidth = 48, kNavButtonHeight = 36, kNavPlateSize = 32;   // the 48 px pitch of the four buttons; the 32 x 32 plate centred in the slot
}   // namespace

void ExplorerAnimation::styleButton(QWidget* button) {
    if(!button) return;
    const auto& c = ExplorerTokens::chrome(darkMode());
    const QString name = button->objectName();
    QString css = buttonStyleSheet();
    // Hover/pressed fills are measured per region: address row (A12), caption buttons (A13), command bar (A11).
    const auto fill = [&css](const QString& selector, const char* hover, const char* pressed, const QString& extra = QString()) {
        css += QStringLiteral("%1:hover { background:%2; %4 } %1:pressed { background:%3; %4 }")
                   .arg(selector, QLatin1String(hover), QLatin1String(pressed), extra);
    };
    if(name == QLatin1String("explorerClose")) {
        css += QStringLiteral("QToolButton { border-radius:0; } QToolButton#explorerClose:hover { background:%1; } QToolButton#explorerClose:pressed { background:%2; }")
                   .arg(QLatin1String(c.closeHover), QLatin1String(c.closePressed));
    } else if(name == QLatin1String("explorerMinimize") || name == QLatin1String("explorerMaximize")) {
        css += QStringLiteral("QToolButton { border-radius:0; }");
        fill(QStringLiteral("QToolButton"), c.capHover, c.navPressed);
    } else if(name == QLatin1String("explorerNewTab")) {
        fill(QStringLiteral("QToolButton"), c.tabHover, c.capHover);
    } else if(name == QLatin1String("explorerCut") || name == QLatin1String("explorerCopy") || name == QLatin1String("explorerPaste") || name == QLatin1String("explorerRename")
              || name == QLatin1String("explorerShare") || name == QLatin1String("explorerDelete") || name == QLatin1String("explorerProperties")) {
        css += QStringLiteral("QToolButton { border:0 solid transparent; border-left-width:7px; border-right-width:7px; background-clip:padding; }");
        fill(QStringLiteral("QToolButton"), c.cmdHover, c.cmdPressed, QStringLiteral("background-clip:padding;"));
    } else if(name == QLatin1String("explorerMore")) {
        const auto& more = ExplorerTokens::morePlate(darkMode());   // measured on the Windows 11 VM (wave 19, B): 40 x 36 plate, radius 4
        fill(QStringLiteral("QToolButton"), more.hover, more.pressed);
    } else if(name == QLatin1String("explorerAdvanced")) {
        // address-row plate (wave 11: full 40x40), with the overlay of the other buttons of the row (wave 32)
        const NavPlate plate = navPlate(darkMode());
        fill(QStringLiteral("QToolButton"), plate.hover, plate.pressed);
    } else if(name == QLatin1String("explorerBack") || name == QLatin1String("explorerForward") || name == QLatin1String("explorerUp") || name == QLatin1String("explorerRefresh")) {
        // Windows (VM, hover-plates.md): the plate is the 32 x 32 UIA rectangle, radius 4, no border, a translucent white/black overlay on the row. The
        // button keeps its 48 x 36 slot (48 px pitch); the margins leave the 32 x 32 box in its centre and QSS paints the plate on that box only
        // (a transparent 8 px side border left a 24 x 36 square plate: the content box minus the padding, in the row's full height).
        const NavPlate plate = navPlate(darkMode());
        css += QStringLiteral("QToolButton { border:0; margin:%1px %2px; padding:0; }").arg((kNavButtonHeight - kNavPlateSize) / 2).arg((kNavButtonWidth - kNavPlateSize) / 2);
        fill(QStringLiteral("QToolButton"), plate.hover, plate.pressed);
    }
    button->setStyleSheet(css);
}
}
