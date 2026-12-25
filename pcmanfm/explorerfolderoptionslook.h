// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The look of Folder Options: the classic Windows 11 property sheet (docs/fidelity/folder-options-look.md), measured at 100 % on the light window.
// Windows never darkens this window; the dark column below is ours (the same neutrals as the Properties window). Nothing here knows an option:
// explorerfolderoptions.cpp builds the pages out of these parts.
//
// Every length is a pixel of the 100 % capture multiplied by the size of the application font (9 pt = 1), which is what a Win32 dialog does with its
// dialog units: at a 150 % text size the sheet keeps its proportions instead of squeezing the text.
#include "explorerdialogchrome.h"
#include "explorericons.h"

#include <QApplication>
#include <QCheckBox>
#include <QCursor>
#include <QEvent>
#include <QFocusEvent>
#include <QFontInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QMargins>
#include <QPainter>
#include <QPainterPath>
#include <QRadioButton>
#include <QStyle>
#include <QStyleOptionButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTextLayout>
#include <QWidget>
#include <type_traits>

namespace PCManFM::FolderOptionsLook {

struct Colors {
    QColor body, page, line, tabIdle, tabHover, text, disabled, groupLine;
    QColor button, buttonBorder, buttonBottom, buttonHover, buttonHoverBorder, buttonHoverBottom, buttonPressed, buttonPressedBorder;
    QColor buttonOff, buttonOffBorder, buttonOffText, accent, accentBottom;
    QColor box, boxHover, boxPressed, boxBorder, boxOff, boxOffBorder, checked, checkedHover, checkedPressed, checkedInk, row, rowInk;
    QColor list, listBorder, track, thumb, link, focusDots;
    QColor ink, paper, picture, pictureLight, ring;   // the illustrations

    static Colors of(bool dark) {
        Colors c;
        if(!dark) {   // MEASURED, light window
            c.body = 0xF0F0F0; c.page = 0xF9F9F9; c.line = 0xE5E5E5; c.tabIdle = 0xF3F3F3; c.tabHover = 0xEDEDED; c.text = Qt::black;
            c.disabled = 0x6D6D6D; c.groupLine = 0xDCDCDC;
            c.button = 0xFDFDFD; c.buttonBorder = 0xD0D0D0; c.buttonBottom = 0xBABABA; c.buttonHover = 0xE0EEF9; c.buttonHoverBorder = 0x0078D4;
            c.buttonHoverBottom = 0x006BBE; c.buttonPressed = 0xCCE4F7; c.buttonPressedBorder = 0x005499;
            c.buttonOff = 0xF9F9F9; c.buttonOffBorder = 0xE9E9E9; c.buttonOffText = 0x838383; c.accent = 0x0078D4; c.accentBottom = 0x006BBE;
            c.box = 0xF3F3F3; c.boxBorder = 0x626262; c.boxOff = 0xF9F9F9; c.boxOffBorder = 0xC3C3C3; c.checked = 0x005FB8; c.checkedInk = 0xFFFFFF;
            c.boxHover = 0xEAEAEA; c.boxPressed = 0xE2E2E2; c.checkedHover = 0x196EBF; c.checkedPressed = 0x327EC5; c.row = 0x0078D4; c.rowInk = 0xFFFFFF;
            c.list = 0xFFFFFF; c.listBorder = 0x828790; c.track = 0xF0F0F0; c.thumb = 0x858585; c.link = 0x0067B8; c.focusDots = Qt::black;
            c.ink = 0x767676; c.paper = 0xFDFDFD; c.picture = 0x0A6CC4; c.pictureLight = 0xD5E9FA; c.ring = 0xE8912D;
        }
        else {        // OURS
            c.body = 0x2C2C2C; c.page = 0x323232; c.line = 0x444444; c.tabIdle = 0x2A2A2A; c.tabHover = 0x3A3A3A; c.text = 0xF5F5F5;
            c.disabled = 0x9A9A9A; c.groupLine = 0x4D4D4D;
            c.button = 0x3A3A3A; c.buttonBorder = 0x5A5A5A; c.buttonBottom = 0x4A4A4A; c.buttonHover = 0x434343; c.buttonHoverBorder = 0x60CDFF;
            c.buttonHoverBottom = 0x4CB8EA; c.buttonPressed = 0x2E2E2E; c.buttonPressedBorder = 0x9B9B9B;
            c.buttonOff = 0x323232; c.buttonOffBorder = 0x444444; c.buttonOffText = 0x8A8A8A; c.accent = 0x60CDFF; c.accentBottom = 0x4CB8EA;
            c.box = 0x2B2B2B; c.boxBorder = 0x9B9B9B; c.boxOff = 0x323232; c.boxOffBorder = 0x5A5A5A; c.checked = 0x60CDFF; c.checkedInk = Qt::black;
            c.boxHover = 0x353535; c.boxPressed = 0x3C3C3C; c.checkedHover = 0x5BBEEB; c.checkedPressed = 0x56B0D8; c.row = 0x0078D4; c.rowInk = 0xFFFFFF;
            c.list = 0x1F1F1F; c.listBorder = 0x6B6B6B; c.track = 0x2C2C2C; c.thumb = 0x9A9A9A; c.link = 0x60CDFF; c.focusDots = 0xFFFFFF;
            c.ink = 0xB4B4B4; c.paper = 0x3C3C3C; c.picture = 0x3FA0E6; c.pictureLight = 0xD5E9FA; c.ring = 0xF0A848;
        }
        return c;
    }
};

// The text of the sheet is 8 pt under a 9 pt title: every caption of the capture has the advance of the face at 10.67 px, not at 12.
struct Scale {
    qreal k = 1;
    QFont font;
    Scale() : font(QApplication::font()) {
        const qreal px = QFontInfo(font).pixelSize() > 0 && font.pixelSize() > 0 ? font.pixelSize() / 12.0 : font.pointSizeF() / 9.0;
        k = qMax<qreal>(1.0, px);
        if(font.pixelSize() > 0) font.setPixelSize(qRound(font.pixelSize() * 8 / 9.0));
        else font.setPointSizeF(font.pointSizeF() * 8 / 9.0);
    }
    int operator()(int measured) const { return qRound(measured * k); }
    // Margins of a layout, counted from the side the text starts at (a layout does not mirror its own margins).
    QMargins margins(int start, int top, int end, int bottom) const {
        const Scale& u = *this;
        return QGuiApplication::layoutDirection() == Qt::RightToLeft ? QMargins(u(end), u(top), u(start), u(bottom)) : QMargins(u(start), u(top), u(end), u(bottom));
    }
};

// A push button's / check box's caption does not wrap by itself: break it like the Win32 controls do (BS_MULTILINE).
inline QString wrapped(const QString& text, const QFont& font, int width) {
    if(width <= 0 || text.contains(QLatin1Char('\n')) || QFontMetrics(font).horizontalAdvance(text) <= width) return text;
    QTextLayout layout(text, font);
    QStringList lines;
    layout.beginLayout();
    for(QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
        lines << text.mid(line.textStart(), line.textLength()).trimmed();
    }
    layout.endLayout();
    return lines.join(QLatin1Char('\n'));
}

inline QString styleSheet(bool dark, const Scale& u) {
    const Colors c = Colors::of(dark);
    QString s = QStringLiteral(R"CSS(
QWidget { font-size:@fontSize@; }
QTabWidget::pane { border:1px solid @line@; border-radius:0; background:@page@; top:-1px; }
QLabel, QCheckBox, QRadioButton, QGroupBox { color:@text@; background:transparent; }
QLabel:disabled, QCheckBox:disabled, QRadioButton:disabled { color:@disabled@; }
QGroupBox { border:1px solid @groupLine@; border-radius:0; margin-top:@half@px; padding:0; }
QGroupBox::title { subcontrol-origin:margin; subcontrol-position:top left; left:@5@px; padding:0 @2@px; background:@page@; color:@text@; }
QCheckBox, QRadioButton { spacing:@3@px; }
QWidget#folderOptionsAdvancedList QCheckBox, QWidget#folderOptionsAdvancedList QRadioButton { spacing:@5@px; }
QCheckBox::indicator { width:@11@px; height:@11@px; border:1px solid @boxBorder@; background:@box@; border-radius:@3@px; }
QRadioButton::indicator, QRadioButton::indicator:hover, QRadioButton::indicator:focus, QRadioButton::indicator:checked, QRadioButton::indicator:disabled { width:@11@px; height:@11@px; border:1px solid transparent; background:transparent; image:none; }
QCheckBox[rowHeight="21"]::indicator, QRadioButton[rowHeight="21"]::indicator { subcontrol-position:top left; top:@4@px; }
QCheckBox[rowHeight="18"]::indicator { subcontrol-position:top left; top:@2@px; }
QCheckBox::indicator:focus { border-color:@boxBorder@; }
QCheckBox::indicator:hover { background:@boxHover@; border-color:@boxBorder@; }
QCheckBox::indicator:pressed { background:@boxPressed@; border-color:@boxOffBorder@; }
QCheckBox::indicator:checked, QCheckBox::indicator:checked:focus { background:@checked@; border-color:@checked@; }
QCheckBox::indicator:checked:hover { background:@checkedHover@; border-color:@checkedHover@; }
QCheckBox::indicator:checked:pressed { background:@checkedPressed@; border-color:@checkedPressed@; }
QCheckBox::indicator:disabled { background:@boxOff@; border-color:@boxOffBorder@; }
QCheckBox::indicator:checked:disabled { background:@boxOffBorder@; border-color:@boxOffBorder@; }
QPushButton { color:@text@; background:@button@; border:1px solid @buttonBorder@; border-bottom-color:@buttonBottom@; border-radius:@4@px; padding:0 @6@px; min-height:@19@px; }
QPushButton:default, QPushButton:focus { border-color:@accent@; border-bottom-color:@accentBottom@; }
QPushButton:hover { background:@buttonHover@; border-color:@buttonHoverBorder@; border-bottom-color:@buttonHoverBottom@; }
QPushButton:pressed { background:@buttonPressed@; border-color:@buttonPressedBorder@; }
QPushButton:disabled { color:@buttonOffText@; background:@buttonOff@; border-color:@buttonOffBorder@; }
QDialogButtonBox QPushButton { min-width:@59@px; }
QPushButton#clearAppHistory { min-width:@47@px; }
QPushButton#restoreGeneralDefaults { min-width:@92@px; }
QPushButton#restoreViewDefaults { min-width:@89@px; }
QPushButton#restoreSearchDefaults { min-width:@122@px; }
QPushButton#applyFolderView, QPushButton#resetFolderView { min-width:@100@px; min-height:@20@px; }
QPushButton#openPreferences { color:@link@; background:transparent; border:1px solid transparent; padding:0 @2@px; }
QPushButton#openPreferences:hover { text-decoration:underline; }
QComboBox { color:@text@; background:@button@; border:1px solid @buttonBorder@; border-bottom-color:@buttonBottom@; border-radius:@3@px; padding:0 @3@px; min-height:@19@px; }
QComboBox:hover { background:@buttonHover@; border-color:@buttonHoverBorder@; border-bottom-color:@buttonHoverBottom@; }
QComboBox:focus, QComboBox:on { border-color:@accent@; }
QComboBox:disabled { color:@buttonOffText@; background:@buttonOff@; border-color:@buttonOffBorder@; }
QSpinBox { min-height:@19@px; padding-top:0; padding-bottom:0; border-radius:@3@px; }
QScrollArea#folderOptionsAdvanced { border:1px solid @listBorder@; background:@list@; padding:0 1px 1px 1px; }
QScrollArea#folderOptionsAdvanced > QWidget, QWidget#folderOptionsAdvancedList { background:@list@; }
QScrollArea#folderOptionsAdvanced::corner { background:@track@; border:0; }
QScrollBar:vertical { background:@track@; width:@16@px; margin:@17@px 0; }
QScrollBar:horizontal { background:@track@; height:@16@px; margin:0 @17@px; }
QScrollBar::sub-line:vertical { background:@track@; width:@16@px; height:@17@px; subcontrol-origin:margin; subcontrol-position:top; }
QScrollBar::add-line:vertical { background:@track@; width:@16@px; height:@17@px; subcontrol-origin:margin; subcontrol-position:bottom; }
QScrollBar::sub-line:horizontal { background:@track@; height:@16@px; width:@17@px; subcontrol-origin:margin; subcontrol-position:left; }
QScrollBar::add-line:horizontal { background:@track@; height:@16@px; width:@17@px; subcontrol-origin:margin; subcontrol-position:right; }
QScrollBar::handle:vertical { background:@thumb@; min-height:@17@px; border-radius:1px; margin:0 @7@px; }
QScrollBar::handle:horizontal { background:@thumb@; min-width:@17@px; border-radius:1px; margin:@7@px 0; }
QScrollBar::handle:vertical:hover { background:@thumb@; border-radius:@3@px; margin:0 @5@px; }
QScrollBar::handle:horizontal:hover { background:@thumb@; border-radius:@3@px; margin:@5@px 0; }
)CSS");
    const auto sub = [&](const char* key, const QString& value) { s.replace(QLatin1Char('@') + QLatin1String(key) + QLatin1Char('@'), value); };
    const QPair<const char*, QColor> table[] = {
        {"line", c.line}, {"page", c.page}, {"text", c.text}, {"disabled", c.disabled}, {"groupLine", c.groupLine}, {"button", c.button},
        {"buttonBorder", c.buttonBorder}, {"buttonBottom", c.buttonBottom}, {"buttonHover", c.buttonHover}, {"buttonHoverBorder", c.buttonHoverBorder},
        {"buttonHoverBottom", c.buttonHoverBottom}, {"buttonPressed", c.buttonPressed}, {"buttonPressedBorder", c.buttonPressedBorder},
        {"buttonOff", c.buttonOff}, {"buttonOffBorder", c.buttonOffBorder}, {"buttonOffText", c.buttonOffText}, {"accent", c.accent},
        {"accentBottom", c.accentBottom}, {"box", c.box}, {"boxBorder", c.boxBorder}, {"boxOff", c.boxOff}, {"boxOffBorder", c.boxOffBorder},
        {"checked", c.checked}, {"boxHover", c.boxHover}, {"boxPressed", c.boxPressed}, {"checkedHover", c.checkedHover}, {"checkedPressed", c.checkedPressed}, {"list", c.list}, {"listBorder", c.listBorder}, {"track", c.track}, {"thumb", c.thumb}, {"link", c.link}};
    for(const auto& kv : table) sub(kv.first, kv.second.name());
    sub("fontSize", u.font.pixelSize() > 0 ? QString::number(u.font.pixelSize()) + QStringLiteral("px") : QString::number(u.font.pointSizeF()) + QStringLiteral("pt"));
    sub("half", QString::number(QFontMetrics(u.font).height() / 2));
    for(const int n : {2, 3, 4, 5, 6, 7, 11, 16, 17, 19, 20, 47, 59, 89, 92, 100, 122}) sub(QByteArray::number(n).constData(), QString::number(u(n)));
    return s;
}

// The property-sheet tabs: the captions start 6 px inside, the selected tab is 2 px taller and 2 px wider at each side, and its lower edge is open
// (the bar overlaps the border of the page by one row). A QTabBar in everything else: keyboard, accessibility, right-to-left.
class TabBar final : public QTabBar {
public:
    TabBar(const Scale& scale, QWidget* parent) : QTabBar(parent), u_(scale) {
        setAttribute(Qt::WA_Hover);
        setDrawBase(false);
    }
protected:
    QSize tabSizeHint(int index) const override {
        const int text = fontMetrics().horizontalAdvance(tabText(index).remove(QLatin1Char('&')));
        const int ends = (index == 0 ? u_(2) : 0) + (index == count() - 1 ? u_(2) : 0);
        return {qMax(u_(42), text + u_(13)) + ends, u_(21)};
    }
    QSize minimumTabSizeHint(int index) const override { return tabSizeHint(index); }
    // The cell of a tab without the 2 px that the first and the last one reserve for growing when they are selected.
    QRect cell(int index) const {
        QRect r = tabRect(index);
        const bool rtl = layoutDirection() == Qt::RightToLeft;
        if(index == 0) rtl ? r.setRight(r.right() - u_(2)) : r.setLeft(r.left() + u_(2));
        if(index == count() - 1) rtl ? r.setLeft(r.left() + u_(2)) : r.setRight(r.right() - u_(2));
        return r;
    }
    bool event(QEvent* event) override {
        int hovered = hovered_;
        if(event->type() == QEvent::HoverMove || event->type() == QEvent::HoverEnter) hovered = tabAt(static_cast<QHoverEvent*>(event)->position().toPoint());
        else if(event->type() == QEvent::HoverLeave) hovered = -1;
        if(hovered != hovered_) { hovered_ = hovered; update(); }
        return QTabBar::event(event);
    }
    void focusInEvent(QFocusEvent* event) override {
        cue_ = event->reason() == Qt::TabFocusReason || event->reason() == Qt::BacktabFocusReason || event->reason() == Qt::ShortcutFocusReason;
        QTabBar::focusInEvent(event);
        update();
    }
    void focusOutEvent(QFocusEvent* event) override { cue_ = false; QTabBar::focusOutEvent(event); update(); }
    void keyPressEvent(QKeyEvent* event) override { cue_ = true; QTabBar::keyPressEvent(event); update(); }   // the cue shows from the first key on
    void paintEvent(QPaintEvent*) override {
        const Colors c = Colors::of(ExplorerDialogTheme::paletteIsDark());
        QPainter p(this);
        const bool rtl = layoutDirection() == Qt::RightToLeft;
        const auto caption = [&](int i, const QRect& r) {
            p.setPen(c.text);
            p.drawText(r.adjusted(u_(6), 0, -u_(6), 0), int(Qt::AlignVCenter | Qt::TextShowMnemonic | Qt::TextSingleLine) | int(rtl ? Qt::AlignRight : Qt::AlignLeft), tabText(i));
        };
        for(int i = 0; i < count(); ++i) {
            if(i == currentIndex()) continue;
            const QRect r = cell(i).adjusted(0, u_(2), 0, -1);      // the last row is the page's border
            p.fillRect(r, c.line);
            const bool leftEdge = rtl ? i == count() - 1 : i == 0;   // neighbours share one line
            p.fillRect(r.adjusted(leftEdge ? 1 : 0, 1, -1, 0), i == hovered_ ? c.tabHover : c.tabIdle);
            caption(i, r);
        }
        const int current = currentIndex();
        if(current < 0) return;
        const QRect r = cell(current).adjusted(-u_(2), 0, u_(2), 0);
        p.fillRect(r.adjusted(0, 2, 0, 0), c.line);
        p.fillRect(r.adjusted(1, 1, -1, 0), c.line);
        p.fillRect(r.adjusted(2, 0, -2, 0), c.line);
        p.fillRect(r.adjusted(1, 1, -1, 0), c.page);
        caption(current, r.adjusted(u_(2), 0, -u_(2), -u_(3)));
        if(cue_ && hasFocus()) {
            p.setPen(QPen(c.focusDots, 1, Qt::DotLine));
            p.drawRect(r.adjusted(u_(3), u_(3), -u_(3) - 1, -u_(2) - 1));
        }
    }
private:
    const Scale u_;
    int hovered_ = -1;
    bool cue_ = false;
};

class TabWidget final : public QTabWidget {
public:
    explicit TabWidget(const Scale& scale) { setTabBar(new TabBar(scale, this)); }
};

// The caption of a check box or radio button with 1 px around it (2 px after the box): where Windows puts the focus rectangle.
inline QRect captionRect(const QAbstractButton* button) {
    QStyleOptionButton option;
    option.initFrom(button);
    option.text = button->text();
    const bool check = qobject_cast<const QCheckBox*>(button);
    const QRect box = button->style()->subElementRect(check ? QStyle::SE_CheckBoxIndicator : QStyle::SE_RadioButtonIndicator, &option, button);
    const QSize text = button->fontMetrics().size(Qt::TextShowMnemonic, button->text());
    const int y = (button->height() - text.height()) / 2;
    if(button->layoutDirection() == Qt::RightToLeft) return QRect(box.left() - 2 - text.width() - 2, y, text.width() + 2, text.height());
    return QRect(box.right() + 3, y, text.width() + 2, text.height());
}

// The dotted focus rectangle: only for a focus that came from the keyboard, around the caption of a box, 2 px inside a button, inside a field. One
// widget that sits on the control in focus (it takes no input and has no text).
class FocusCue final : public QWidget {
public:
    explicit FocusCue(QWidget* sheet) : QWidget(sheet) {
        setObjectName(QStringLiteral("folderOptionsFocusCue"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
        hide();
    }
    void watch(QWidget* control) { control->installEventFilter(this); }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        auto* control = static_cast<QWidget*>(watched);
        if(event->type() == QEvent::FocusIn) {
            const auto reason = static_cast<QFocusEvent*>(event)->reason();
            if(reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason || reason == Qt::ShortcutFocusReason) {
                setParent(control);
                setGeometry(control->rect());
                show();
                raise();
            }
        }
        else if(control != parentWidget()) return false;
        else if(event->type() == QEvent::FocusOut) hide();
        else if(event->type() == QEvent::Resize) resize(control->size());
        return false;
    }
    void paintEvent(QPaintEvent*) override {
        const auto* control = parentWidget();
        const auto* button = qobject_cast<const QAbstractButton*>(control);
        const QRect r = button && button->isCheckable() ? captionRect(button) : rect().adjusted(3, 3, -3, -3);
        QPen pen(Colors::of(ExplorerDialogTheme::paletteIsDark()).focusDots, 1);
        pen.setCapStyle(Qt::FlatCap);
        pen.setDashPattern({1, 1});
        QPainter p(this);
        p.setPen(pen);
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }
};

// Check boxes and radio buttons with the measured marks: the thin tick, and the disc with its white centre of 5 px (13 px). The square of the check box
// is the style sheet's; the disc is drawn here, because a style sheet radius is a whole number and 6 of 13 px is not a circle.
template<class Button>
class Mark final : public Button {
public:
    explicit Mark(const QString& text) : Button(text) {
        if constexpr(std::is_base_of_v<QRadioButton, Button>) {   // Tab stops at the chosen one of a group from the start (Qt: only after the first visit)
            this->setFocusPolicy(Qt::ClickFocus);
            QObject::connect(this, &QAbstractButton::toggled, this, [this](bool on) { this->setFocusPolicy(on ? Qt::StrongFocus : Qt::ClickFocus); });
        }
    }
protected:
    void paintEvent(QPaintEvent* event) override {
        Button::paintEvent(event);
        constexpr bool check = std::is_base_of_v<QCheckBox, Button>;
        const bool on = this->isChecked(), enabled = this->isEnabled(), down = this->isDown(), hover = enabled && this->underMouse();
        QStyleOptionButton option;
        this->initStyleOption(&option);
        const QRectF r = this->style()->subElementRect(check ? QStyle::SE_CheckBoxIndicator : QStyle::SE_RadioButtonIndicator, &option, this);
        const Colors c = Colors::of(ExplorerDialogTheme::paletteIsDark());
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if(this->property("listRow").toBool() && this->hasFocus()) {   // the selected row of the tree
            const QRect text = captionRect(this);
            p.fillRect(text, c.row);
            p.setPen(c.rowInk);
            p.drawText(text, Qt::AlignCenter, this->text());
        }
        const QColor ink = enabled ? c.checkedInk : c.page;
        const qreal k = r.width() / 13.0;
        if constexpr(check) {
            if(!on) return;
            p.setPen(QPen(ink, k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({r.topLeft() + QPointF(3.6, 6.9) * k, r.topLeft() + QPointF(5.5, 8.8) * k, r.topLeft() + QPointF(9.4, 4.9) * k}));
        }
        else {
            const QColor disc = !enabled ? c.boxOffBorder : down ? c.checkedPressed : hover ? c.checkedHover : c.checked;
            p.setPen(QPen(on ? disc : !enabled || down ? c.boxOffBorder : c.boxBorder, 1));
            p.setBrush(on ? disc : !enabled ? c.boxOff : down ? c.boxPressed : hover ? c.boxHover : c.box);
            p.drawEllipse(r.adjusted(0.5, 0.5, -0.5, -0.5));
            if(!on && !down) return;
            const qreal centre = (down ? 2 : hover ? 3 : 2.5) * k;
            p.setPen(Qt::NoPen);
            p.setBrush(on ? ink : QColor(Qt::white));
            p.drawEllipse(r.center(), centre, centre);
        }
    }
};

// The pictures of the groups and of the settings list. Drawn here (no file, no Windows artwork): they follow the scheme and any scale.
class Picture final : public QWidget {
public:
    enum Kind { Window, Click, History, FolderView, Folder, FolderTree };
    Picture(Kind kind, int edge, QWidget* parent = nullptr) : QWidget(parent), kind_(kind) {
        setObjectName(QStringLiteral("folderOptionsGlyph"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFixedSize(edge, edge);
    }
    // At (`x`, `y`) of its parent, counted from the side the text starts at.
    void pin(int x, int y) {
        at_ = {x, y};
        parentWidget()->installEventFilter(this);
        place();
    }
protected:
    void place() {
        const bool rtl = parentWidget()->layoutDirection() == Qt::RightToLeft;
        move(rtl ? parentWidget()->width() - at_.x() - width() : at_.x(), at_.y());
    }
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == parentWidget() && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutDirectionChange)) place();
        return QWidget::eventFilter(watched, event);
    }
    static void sheet(QPainter& p, const Colors& c, const QRectF& r, qreal fold) {   // a page with a folded corner
        QPainterPath path;
        path.moveTo(r.topLeft());
        path.lineTo(r.right() - fold, r.top());
        path.lineTo(r.right(), r.top() + fold);
        path.lineTo(r.bottomRight());
        path.lineTo(r.bottomLeft());
        path.closeSubpath();
        p.setPen(QPen(c.ink, 1));
        p.setBrush(c.paper);
        p.drawPath(path);
        p.drawPolyline(QPolygonF({{r.right() - fold, r.top()}, {r.right() - fold, r.top() + fold}, {r.right(), r.top() + fold}}));
    }
    static void folder(QPainter& p, bool dark, const QRect& r) {
        const QString art = ExplorerIcons::redrawnArtPath(QStringLiteral("folder"), dark);
        QIcon(art.isEmpty() ? ExplorerIcons::resourcePath(QStringLiteral("folder"), dark) : art).paint(&p, r);
    }
    void paintEvent(QPaintEvent*) override {
        const bool dark = ExplorerDialogTheme::paletteIsDark();
        const Colors c = Colors::of(dark);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal box = kind_ == Folder || kind_ == FolderTree ? 16 : 32;
        p.scale(width() / box, height() / box);
        switch(kind_) {
        case Window: {
            p.setPen(QPen(c.ink, 1));
            p.setBrush(c.paper);
            p.drawRoundedRect(QRectF(0.5, 3.5, 31, 24), 1.5, 1.5);
            p.drawLine(QPointF(1, 7.5), QPointF(31, 7.5));
            p.setPen(Qt::NoPen);
            p.setBrush(c.ink);
            for(const qreal x : {23.0, 25.5, 28.0}) p.drawRect(QRectF(x, 5, 1, 1));
            break;
        }
        case Click: {
            sheet(p, c, QRectF(6.5, 1.5, 19, 25), 5);
            p.setPen(QPen(c.ring, 1.3));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF(16, 15), 6, 6);
            p.setPen(Qt::NoPen);
            p.setBrush(c.ring);
            p.drawEllipse(QPointF(16, 15), 3, 3);
            QPainterPath arrow;   // the pointer
            arrow.addPolygon(QPolygonF({{16, 15}, {16, 28}, {19, 25.2}, {21, 29.8}, {23, 28.9}, {21, 24.4}, {25, 24.2}}));
            arrow.closeSubpath();
            p.setPen(QPen(dark ? QColor(0x20, 0x20, 0x20) : QColor(0x33, 0x33, 0x33), 1));
            p.setBrush(Qt::white);
            p.drawPath(arrow);
            break;
        }
        case History: {
            p.setPen(QPen(c.ink, 1));
            p.setBrush(c.paper);
            p.drawEllipse(QPointF(10.5, 10.5), 9, 9);
            p.drawPolyline(QPolygonF({{10.5, 4.5}, {10.5, 10.5}, {6.5, 10.5}}));
            sheet(p, c, QRectF(14.5, 5.5, 16, 21), 5);
            p.setPen(QPen(c.picture, 1.6));
            p.drawLine(QPointF(22, 13.5), QPointF(28, 13.5));
            p.drawLine(QPointF(22, 17), QPointF(28, 17));
            p.setPen(Qt::NoPen);
            p.setBrush(c.picture);
            p.drawRoundedRect(QRectF(4, 14, 16, 17), 1.5, 1.5);
            p.setBrush(c.pictureLight);
            p.drawEllipse(QPointF(15.6, 18.4), 1.6, 1.6);
            p.drawPolygon(QPolygonF({{5.5, 29.5}, {11, 22}, {14, 25.5}, {15.5, 24}, {18.5, 29.5}}));
            break;
        }
        case FolderView: {
            folder(p, dark, QRect(0, 3, 31, 31));
            p.setPen(QPen(c.ink, 1));
            p.setBrush(c.paper);
            p.drawRect(QRectF(16.5, 2.5, 14, 14));
            p.setPen(Qt::NoPen);
            p.setBrush(c.picture);
            for(int y = 0; y < 3; ++y) for(int x = 0; x < 3; ++x) p.drawRect(QRectF(18.5 + 4 * x, 4.5 + 4 * y, 2.4, 2.4));
            break;
        }
        case Folder:
            folder(p, dark, QRect(1, 1, 14, 14));
            break;
        case FolderTree:
            p.setPen(QPen(c.ink, 1));
            p.drawPolyline(QPolygonF({{4.5, 7}, {4.5, 12.5}, {8, 12.5}}));
            folder(p, dark, QRect(0, 0, 9, 9));
            folder(p, dark, QRect(7, 7, 9, 9));
            break;
        }
    }
private:
    const Kind kind_;
    QPoint at_;
};

} // namespace PCManFM::FolderOptionsLook
