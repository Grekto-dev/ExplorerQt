// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerdialogchrome.h"
#include "explorerwindowshape.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCursor>
#include <QDialog>
#include <QEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QScreen>
#include <QStyleHints>
#include <QWindow>
#include <algorithm>
#include <cmath>

using PCManFM::ExplorerWindowShape::Chrome;

namespace {
class CaptionButton final : public QAbstractButton {
public:
    enum Kind { Minimize, Maximize, Close };
    CaptionButton(Kind kind, const ExplorerDialogTheme* theme, qreal radius, QWidget* parent)
        : QAbstractButton(parent), kind_(kind), theme_(theme), radius_(radius) {
        setFixedSize(46, 30);
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
        setCursor(Qt::ArrowCursor);
    }
    void setRadius(qreal r) { radius_ = r; update(); }
    // Caption::CloseOnly: a 32 x 30 target with the glyph 16 px from the right border column and 14.5 px from the strip's top (M-A: glyph x 133..142,
    // y 10..19 in a 154 px frame).
    void setCompact(bool on) { compact_ = on; setFixedSize(on ? 32 : 46, 30); update(); }
protected:
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool hot = isEnabled() && underMouse();
        const bool red = kind_ == Close && hot;
        if(hot) {
            QPainterPath path;
            const qreal w = width(), h = height(), r = kind_ == Close ? radius_ : 0;
            path.moveTo(0, 0);
            if(r > 0) { path.lineTo(w - r, 0); path.arcTo(QRectF(w - 2 * r, 0, 2 * r, 2 * r), 90, -90); } else path.lineTo(w, 0);
            path.lineTo(w, h);
            path.lineTo(0, h);
            path.closeSubpath();
            p.fillPath(path, red ? QColor(0xc4, 0x2b, 0x1c) : (isDown() ? theme_->pressed : theme_->hover));
        }
        const QColor ink = red ? QColor(Qt::white) : (isEnabled() ? theme_->titleText : theme_->glyphDim);
        p.setPen(QPen(ink, compact_ ? 1.25 : 1));   // the 10 x 10 X of the dialogs is a touch heavier than the 11 x 11 of a full caption
        const QPointF c(compact_ ? std::floor(width() / 2.0) + 0.5 : width() / 2.0, compact_ ? 14.5 : height() / 2.0);
        switch(kind_) {
        case Minimize: p.drawLine(QPointF(c.x() - 5, c.y() + 0.5), QPointF(c.x() + 5, c.y() + 0.5)); break;
        case Maximize: p.setBrush(Qt::NoBrush); p.drawRect(QRectF(c.x() - 4.5, c.y() - 4.5, 9, 9)); break;
        case Close:
            { const qreal r = compact_ ? 4.5 : 5;
              p.drawLine(c + QPointF(-r, -r), c + QPointF(r, r));
              p.drawLine(c + QPointF(-r, r), c + QPointF(r, -r)); }
            break;
        }
    }
private:
    Kind kind_;
    const ExplorerDialogTheme* theme_;
    qreal radius_;
    bool compact_ = false;
};

}  // namespace

ExplorerDialogTheme ExplorerDialogTheme::of(bool dark) {
    ExplorerDialogTheme t;
    t.dark = dark;
    for(QColor* c : {&t.footer, &t.footerSeparator, &t.accent, &t.accentDark, &t.msgButtonFill, &t.msgButtonBorder, &t.msgButtonBorderBottom,
                     &t.msgButtonHover, &t.msgButtonHoverBorder, &t.msgButtonPressed, &t.msgButtonPressedBorder, &t.msgDefaultBorder,
                     &t.msgFocusDots, &t.msgDisabledText, &t.instruction})
        *c = QColor(Qt::transparent);   // an invalid QColor reports alpha 255

    if(dark) {   // pixels of the Windows 11 dark copy dialog (VM, 100 %)
        t.body = QColor(44, 44, 44);          t.border = QColor(61, 61, 61);
        t.titleBar = QColor(32, 32, 32);      t.titleText = QColor(255, 255, 255);
        t.text = QColor(255, 255, 255);       t.textDim = QColor(121, 121, 121);
        t.link = QColor(96, 205, 255);        t.separator = QColor(77, 77, 77);
        t.barTrack = QColor(56, 56, 56);      t.barBorder = QColor(87, 87, 87);
        t.barFill = QColor(96, 205, 255);     t.barPaused = QColor(252, 225, 0);
        t.glyph = QColor(255, 255, 255);      t.glyphDim = QColor(121, 121, 121);
        t.hover = QColor(255, 255, 255, 16);  t.pressed = QColor(255, 255, 255, 10);
        t.focusRing = QColor(255, 255, 255);
        t.optionFill = QColor(22, 100, 165);  t.optionBorder = QColor(255, 255, 255);
        t.buttonFill = QColor(44, 44, 44);    t.buttonBorder = QColor(140, 140, 140);
        // "Excluir Arquivo" (dark, VM, M-B): strip == body, push buttons #333333 with a #9B9B9B border and a #8B8B8B bottom row, the default one
        // #FFFFFF (bottom row #E5E5E5) with a dotted #CCCCCC focus rectangle 2 px inside the border. Hover/pressed/accent are INFERRED (not captured in dark).
        t.footer = QColor(44, 44, 44);        t.footerSeparator = QColor(Qt::transparent);
        t.accent = QColor(96, 205, 255);      t.accentDark = QColor(96, 205, 255);
        t.msgButtonFill = QColor(51, 51, 51); t.msgButtonBorder = QColor(155, 155, 155); t.msgButtonBorderBottom = QColor(139, 139, 139);
        t.msgButtonHover = QColor(61, 61, 61); t.msgButtonHoverBorder = QColor(155, 155, 155);
        t.msgButtonPressed = QColor(38, 38, 38); t.msgButtonPressedBorder = QColor(110, 110, 110);
        t.msgDefaultBorder = QColor(255, 255, 255); t.msgFocusDots = QColor(204, 204, 204); t.msgDisabledText = QColor(121, 121, 121);
        t.instruction = QColor(96, 205, 255);
    } else {     // pixels of the light copy dialog
        t.body = QColor(255, 255, 255);       t.border = QColor(173, 173, 173);
        t.titleBar = QColor(243, 243, 243);   t.titleText = QColor(0, 0, 0);
        t.text = QColor(0, 0, 0);             t.textDim = QColor(150, 150, 150);
        t.link = QColor(0, 103, 184);         t.separator = QColor(227, 227, 227);
        t.barTrack = QColor(230, 230, 230);   t.barBorder = QColor(188, 188, 188);
        t.barFill = QColor(15, 123, 15);      t.barPaused = QColor(176, 152, 0);
        t.glyph = QColor(0, 0, 0);            t.glyphDim = QColor(160, 160, 160);
        t.hover = QColor(0, 0, 0, 14);        t.pressed = QColor(0, 0, 0, 8);
        t.focusRing = QColor(0, 0, 0);
        t.optionFill = QColor(204, 228, 247); t.optionBorder = QColor(0, 0, 0);
        t.buttonFill = QColor(255, 255, 255); t.buttonBorder = QColor(110, 110, 110);
        // "Renomear" / "Renomear Arquivo" (light, VM): strip #F0F0F0 under a #DFDFDF line, push buttons #FDFDFD with a #D0D0D0 border and
        // a #BABABA bottom row, the default one with a #0078D4 border (bottom row #006BBE), black dotted focus rectangle 2 px inside.
        // Hover / pressed fills are INFERRED (the classic Windows 11 button states).
        t.footer = QColor(240, 240, 240);     t.footerSeparator = QColor(223, 223, 223);
        t.accent = QColor(0, 120, 212);       t.accentDark = QColor(0, 107, 190);
        t.msgButtonFill = QColor(253, 253, 253); t.msgButtonBorder = QColor(208, 208, 208); t.msgButtonBorderBottom = QColor(186, 186, 186);
        t.msgButtonHover = QColor(224, 238, 251); t.msgButtonHoverBorder = QColor(0, 120, 212);
        t.msgButtonPressed = QColor(204, 228, 247); t.msgButtonPressedBorder = QColor(0, 84, 153);
        t.msgDefaultBorder = QColor(0, 120, 212); t.msgFocusDots = QColor(0, 0, 0); t.msgDisabledText = QColor(160, 160, 160);
        t.instruction = QColor(0, 51, 153);
    }
    return t;
}

bool ExplorerDialogTheme::paletteIsDark() {
    const QByteArray forced = qgetenv("EXPLORER_TRANSFER_THEME");
    if(forced == "dark") return true;
    if(forced == "light") return false;
    const QPalette palette = QApplication::palette();
    const int window = palette.color(QPalette::Window).lightness();
    const int text = palette.color(QPalette::WindowText).lightness();
    if(std::abs(window - text) >= 64) return window < text;
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    return scheme != Qt::ColorScheme::Light;   // ambiguous: the previous behaviour (dark)
}

ExplorerDialogChrome::ExplorerDialogChrome(QDialog* dialog, int visibleWidth, int visibleHeight, Mode mode, const char* envPrefix, bool resizable)
    : QObject(dialog), dialog_(dialog), watched_(dialog), visible_(visibleWidth, visibleHeight), theme_(ExplorerDialogTheme::of(true)), resizable_(resizable) {
    const QByteArray prefix(envPrefix ? envPrefix : "EXPLORER_TRANSFER");
    const QByteArray chromeVar = prefix + QByteArray("_CHROME"), shadowVar = prefix + QByteArray("_SHADOW");
    chrome_ = int(PCManFM::ExplorerWindowShape::chromeFromName(qgetenv(chromeVar.constData()),
                                                                 PCManFM::ExplorerWindowShape::automaticChrome()));
    // The alpha attribute goes in BEFORE the flags: a dialog that already has a native window (an existing QMessageBox is dressed when it is
    // polished, after Qt created its window) is recreated by setWindowFlags(), and only a window recreated with the attribute set gets the
    // 32-bit visual (X11: black corners / no shadow otherwise).
    if(chrome_ == int(Chrome::Translucent)) {
        dialog->setAttribute(Qt::WA_TranslucentBackground);
        dialog->setAutoFillBackground(false);
    }
    dialog->setWindowFlags((mode == Mode::Dialog ? Qt::Dialog : Qt::Window) | Qt::FramelessWindowHint);
    dialog->setAttribute(Qt::WA_AlwaysShowToolTips);
    const QByteArray forced = qgetenv(shadowVar.constData());
    if(forced == "0" || chrome_ != int(Chrome::Translucent)) margin_ = 0;
    else margin_ = (forced == "1" || QGuiApplication::platformName() == QLatin1String("xcb")) ? PCManFM::ExplorerWindowShape::kDialogShadowMargin : 0;
    const qreal radius = chrome_ == int(Chrome::Plain) ? 0 : PCManFM::ExplorerWindowShape::kRadius;
    minimize_ = new CaptionButton(CaptionButton::Minimize, &theme_, radius, dialog);
    maximize_ = new CaptionButton(CaptionButton::Maximize, &theme_, radius, dialog);
    close_ = new CaptionButton(CaptionButton::Close, &theme_, std::max<qreal>(0, radius - 1), dialog);
    minimize_->setObjectName(QStringLiteral("transferMinimize"));
    maximize_->setObjectName(QStringLiteral("transferMaximize"));
    close_->setObjectName(QStringLiteral("transferClose"));
    minimize_->setAccessibleName(QStringLiteral("Minimizar"));
    maximize_->setAccessibleName(QStringLiteral("Maximizar"));
    close_->setAccessibleName(QStringLiteral("Fechar"));
    minimize_->setToolTip(QStringLiteral("Minimizar"));
    close_->setToolTip(QStringLiteral("Fechar"));
    maximize_->setEnabled(false);   // observed: the maximize button is dimmed
    connect(static_cast<QAbstractButton*>(minimize_), &QAbstractButton::clicked, dialog, [dialog] { dialog->showMinimized(); });
    connect(static_cast<QAbstractButton*>(close_), &QAbstractButton::clicked, this, &ExplorerDialogChrome::closeRequested);
    dialog->installEventFilter(this);
    setVisibleSize(visibleWidth, visibleHeight);
}

bool ExplorerDialogChrome::translucent() const { return chrome_ == int(Chrome::Translucent); }

void ExplorerDialogChrome::setVisibleSize(int width, int height) {
    visible_ = QSize(width, height);
    if(dialog_ && !resizable_) dialog_->setFixedSize(width + 2 * margin_, height + 2 * margin_);
    layoutButtons();
}

void ExplorerDialogChrome::setCloseOnly(bool on) { setCaption(on ? Caption::ListClose : Caption::Full); }

void ExplorerDialogChrome::layoutButtons() {
    const int right = margin_ + visible_.width() - 1;   // inside the right border
    const bool full = caption_ == Caption::Full;
    static_cast<CaptionButton*>(close_)->setCompact(caption_ == Caption::CloseOnly);   // ListClose keeps the 46 px target of a full caption
    close_->move(right - close_->width(), margin_ + 1);
    maximize_->move(right - 92, margin_ + 1);
    minimize_->move(right - 138, margin_ + 1);
    minimize_->setVisible(full);
    maximize_->setVisible(full);
    for(QWidget* b : {minimize_, maximize_, close_}) b->raise();
}

void ExplorerDialogChrome::setCaption(Caption caption) {
    caption_ = caption;
    layoutButtons();
    if(dialog_) dialog_->update();
}

bool ExplorerDialogChrome::closeEnabled() const { return close_->isEnabled(); }

QRect ExplorerDialogChrome::closeButtonRect() const { return close_->geometry(); }

void ExplorerDialogChrome::setTheme(const ExplorerDialogTheme& theme) {
    theme_ = theme;
    for(QWidget* b : {minimize_, maximize_, close_}) b->update();
    if(dialog_) dialog_->update();
}

void ExplorerDialogChrome::setTitle(const QString& title) {
    title_ = title;
    if(dialog_) { dialog_->setWindowTitle(title); dialog_->update(QRect(margin_, margin_, visible_.width(), kTitleHeight)); }
}

void ExplorerDialogChrome::setCloseEnabled(bool enabled) { close_->setEnabled(enabled); }

void ExplorerDialogChrome::paint(QPainter& p) {
    p.setRenderHint(QPainter::Antialiasing);
    const qreal r = chrome_ == int(Chrome::Plain) ? 0 : PCManFM::ExplorerWindowShape::kRadius;
    const QRectF fr = frameRect();
    for(int i = margin_; i >= 1; --i) {   // soft shadow: 1 px rings, fading out, a little lower than the window
        const qreal t = 1.0 - i / (margin_ + 1.0);
        p.setPen(QPen(QColor(0, 0, 0, int(58 * t * t)), 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(PCManFM::ExplorerWindowShape::roundedPath(fr.adjusted(-i, -i + margin_ / 4.0, i, i + margin_ / 4.0), r + i));
    }
    p.setClipPath(PCManFM::ExplorerWindowShape::roundedPath(fr, r));
    p.fillRect(fr, theme_.body);
    p.fillRect(QRectF(fr.x(), fr.y(), fr.width(), kTitleHeight), theme_.titleBar);
    if(footerHeight_ > 0) {   // button strip: [separator][footer][bottom border]
        const qreal bottom = fr.bottom() - 1;   // the last row is the border
        const qreal dpr = crisp_ && dialog_ ? std::max<qreal>(1.0, dialog_->devicePixelRatioF()) : 1.0;
        const qreal dev = 1.0 / dpr;
        const qreal top = crisp_ ? std::round((bottom - footerHeight_) * dpr) / dpr : bottom - footerHeight_;   // whole device pixels at 150 %
        const QRectF strip(fr.x(), top, fr.width(), bottom + 1 - top);
        p.fillRect(strip, theme_.footer);
        if(theme_.footerSeparator.alpha() > 0) p.fillRect(QRectF(fr.x(), strip.y() - dev, fr.width(), dev), theme_.footerSeparator);
    }
    p.setClipping(false);
    const qreal px = crisp_ && dialog_ ? 1.0 / std::max<qreal>(1.0, dialog_->devicePixelRatioF()) : 1.0;
    p.setPen(QPen(theme_.border, px));
    p.setBrush(Qt::NoBrush);
    p.drawPath(PCManFM::ExplorerWindowShape::roundedPath(fr.adjusted(px / 2, px / 2, -px / 2, -px / 2), std::max<qreal>(0, r - px / 2)));
    // Icon (own drawing of a round clock face: no Windows asset) and title.
    p.setRenderHint(QPainter::Antialiasing);
    const bool full = caption_ == Caption::Full;
    if(full) {
        const QPointF c(fr.x() + 17.5, fr.y() + 16);
        p.setPen(Qt::NoPen);
        p.setBrush(theme_.dark ? QColor(225, 225, 225) : QColor(120, 120, 120));
        p.drawEllipse(c, 7.5, 7.5);
        p.setPen(QPen(theme_.dark ? QColor(80, 80, 80) : QColor(240, 240, 240), 1.2));
        p.drawLine(c, c + QPointF(0, -4.5));
        p.drawLine(c, c + QPointF(3.2, 1.2));
    }
    QFont f = titleFontSet_ ? titleFont_ : p.font();
    if(!titleFontSet_) f.setPixelSize(12);
    p.setFont(f);
    p.setPen(theme_.titleText);
    // Full: icon at the left, three buttons; ListClose: the comparison list page (title at x = 12, one 46 px X); CloseOnly: message boxes.
    const bool icon = !full && !titleIcon_.isNull();
    if(icon) titleIcon_.paint(&p, QRect(int(fr.x()) + 9, int(fr.y()) + 8, 16, 16));   // measured (Windows common dialog): 16 px icon at x 9, title at x 31
    const qreal left = full || icon ? 31 : (caption_ == Caption::ListClose ? 12 : 10);
    const qreal reserve = full ? 138 : (caption_ == Caption::ListClose ? 46 : 32);
    const QRectF textRect(fr.x() + left, fr.y() + 1, fr.width() - left - reserve, 30);
    p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(title_, Qt::ElideRight, int(textRect.width())));
}

void ExplorerDialogChrome::onShow() {
    if(!dialog_) return;
    if(chrome_ == int(Chrome::Mask)) PCManFM::ExplorerWindowShape::applyRoundedMask(dialog_, PCManFM::ExplorerWindowShape::kRadius);
    if(margin_ > 0) PCManFM::ExplorerWindowShape::publishFrameExtents(dialog_, margin_, margin_, margin_, margin_);
}

void ExplorerDialogChrome::onResize() {
    if(dialog_ && chrome_ == int(Chrome::Mask)) PCManFM::ExplorerWindowShape::applyRoundedMask(dialog_, PCManFM::ExplorerWindowShape::kRadius);
}

void ExplorerDialogChrome::placeInitially(int cascadeIndex) {
    if(!dialog_) return;
    const QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
    if(!screen) screen = QGuiApplication::primaryScreen();
    if(!screen) return;
    const QRect area = screen->availableGeometry();
    const QSize frame = visible_;
    int x = area.x() + (area.width() - frame.width()) / 2;
    int y = area.y() + int(std::lround(area.height() * 0.169));
    x += 32 * cascadeIndex;
    y += 32 * cascadeIndex;
    x = std::clamp(x, area.left(), std::max(area.left(), area.right() - frame.width() + 1));
    y = std::clamp(y, area.top(), std::max(area.top(), area.bottom() - frame.height() + 1));
    dialog_->move(x - margin_, y - margin_);
}

bool ExplorerDialogChrome::inTitle(const QPoint& pos) const {
    const QRect strip(margin_ + 1, margin_ + 1, visible_.width() - 2, kTitleHeight - 1);
    return strip.contains(pos);
}

bool ExplorerDialogChrome::startMove() { return dialog_ && dialog_->windowHandle() && dialog_->windowHandle()->startSystemMove(); }

bool ExplorerDialogChrome::eventFilter(QObject* watched, QEvent* event) {
    if(watched == watched_ && event->type() == QEvent::MouseButtonPress) {   // (raw QObject compare: see watched_)
        auto* me = static_cast<QMouseEvent*>(event);
        if(me->button() == Qt::LeftButton && inTitle(me->position().toPoint()) && startMove()) return true;
    }
    return QObject::eventFilter(watched, event);
}
