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
        p.setPen(QPen(ink, 1));
        const QPointF c(width() / 2.0, height() / 2.0);
        switch(kind_) {
        case Minimize: p.drawLine(QPointF(c.x() - 5, c.y() + 0.5), QPointF(c.x() + 5, c.y() + 0.5)); break;
        case Maximize: p.setBrush(Qt::NoBrush); p.drawRect(QRectF(c.x() - 4.5, c.y() - 4.5, 9, 9)); break;
        case Close:
            p.drawLine(c + QPointF(-5, -5), c + QPointF(5, 5));
            p.drawLine(c + QPointF(-5, 5), c + QPointF(5, -5));
            break;
        }
    }
private:
    Kind kind_;
    const ExplorerDialogTheme* theme_;
    qreal radius_;
};

}  // namespace

ExplorerDialogTheme ExplorerDialogTheme::of(bool dark) {
    ExplorerDialogTheme t;
    t.dark = dark;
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

ExplorerDialogChrome::ExplorerDialogChrome(QDialog* dialog, int visibleWidth, int visibleHeight)
    : QObject(dialog), dialog_(dialog), visible_(visibleWidth, visibleHeight), theme_(ExplorerDialogTheme::of(true)) {
    chrome_ = int(PCManFM::ExplorerWindowShape::chromeFromName(qgetenv("EXPLORER_TRANSFER_CHROME"),
                                                                 PCManFM::ExplorerWindowShape::automaticChrome()));
    dialog->setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    dialog->setAttribute(Qt::WA_AlwaysShowToolTips);
    if(chrome_ == int(Chrome::Translucent)) {
        dialog->setAttribute(Qt::WA_TranslucentBackground);
        dialog->setAutoFillBackground(false);
    }
    const QByteArray forced = qgetenv("EXPLORER_TRANSFER_SHADOW");
    if(forced == "0" || chrome_ != int(Chrome::Translucent)) margin_ = 0;
    else margin_ = (forced == "1" || QGuiApplication::platformName() == QLatin1String("xcb")) ? kShadowMargin : 0;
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
    if(dialog_) dialog_->setFixedSize(width + 2 * margin_, height + 2 * margin_);
    layoutButtons();
}

void ExplorerDialogChrome::setCloseOnly(bool on) {
    closeOnly_ = on;
    minimize_->setVisible(!on);
    maximize_->setVisible(!on);
    if(dialog_) dialog_->update();
}

void ExplorerDialogChrome::layoutButtons() {
    const int right = margin_ + visible_.width() - 1;   // inside the right border
    close_->move(right - 46, margin_ + 1);
    maximize_->move(right - 92, margin_ + 1);
    minimize_->move(right - 138, margin_ + 1);
    for(QWidget* b : {minimize_, maximize_, close_}) b->raise();
}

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
    p.setClipping(false);
    p.setPen(QPen(theme_.border, 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(PCManFM::ExplorerWindowShape::roundedPath(fr.adjusted(0.5, 0.5, -0.5, -0.5), std::max<qreal>(0, r - 0.5)));
    // Icon (own drawing of a round clock face: no Windows asset) and title.
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF c(fr.x() + 17.5, fr.y() + 16);
    if(!closeOnly_) {
        p.setPen(Qt::NoPen);
        p.setBrush(theme_.dark ? QColor(225, 225, 225) : QColor(120, 120, 120));
        p.drawEllipse(c, 7.5, 7.5);
        p.setPen(QPen(theme_.dark ? QColor(80, 80, 80) : QColor(240, 240, 240), 1.2));
        p.drawLine(c, c + QPointF(0, -4.5));
        p.drawLine(c, c + QPointF(3.2, 1.2));
    }
    QFont f = p.font();
    f.setPixelSize(12);
    p.setFont(f);
    p.setPen(theme_.titleText);
    const int textX = closeOnly_ ? 12 : 31;
    const QRectF textRect(fr.x() + textX, fr.y() + 1, fr.width() - textX - (closeOnly_ ? 46 : 138), 30);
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
    if(watched == dialog_ && event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if(me->button() == Qt::LeftButton && inTitle(me->position().toPoint()) && startMove()) return true;
    }
    return QObject::eventFilter(watched, event);
}
