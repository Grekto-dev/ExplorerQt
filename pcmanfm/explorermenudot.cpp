// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorermenudot.h"
#include "exploreranimation.h"

#include <QGuiApplication>
#include <QIconEngine>
#include <QImage>
#include <QPainter>
#include <QPixmap>

namespace PCManFM {

namespace {
constexpr double kDiameter = 5.0;         // the circle (a 6 x 6 px box with its anti-aliased rim)
constexpr double kBoxLeft = 7.0;          // left edge of the dot's box inside the icon box (which starts 12 px from the popup's edge): 12 + 7 = 19 px from the outer edge (see explorermenudot.h)

// white at 77.2 % on the dark menu, black at 62 % on the light one (TextFillColorSecondary)
QColor dotColor() { return ExplorerAnimation::darkMode() ? QColor(255, 255, 255, 197) : QColor(0, 0, 0, 158); }

class MenuDotEngine final : public QIconEngine {
public:
    QIconEngine* clone() const override { return new MenuDotEngine; }
    QString key() const override { return QStringLiteral("explorer-menu-dot"); }
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return scaledPixmap(size, mode, state, 1.0); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        QImage image((QSizeF(size) * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(scale);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        painter.end();
        return QPixmap::fromImage(image);
    }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode, QIcon::State state) override {
        if(state != QIcon::On) return;   // not the checked one: no mark
        const ExplorerMenuDotGeometry g = explorerMenuDotGeometry(rect.width(), rect.height());
        const bool rtl = QGuiApplication::layoutDirection() == Qt::RightToLeft;
        const double left = rtl ? rect.right() + 1 - g.left - kDiameter - 0.5 : rect.left() + g.left + 0.5;   // the 6 px box holds the 5 px circle at +0.5
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(dotColor());
        painter->drawEllipse(QRectF(left, rect.top() + g.centreY - kDiameter / 2.0, kDiameter, kDiameter));
        painter->restore();
    }
};
}   // namespace

ExplorerMenuDotGeometry explorerMenuDotGeometry(int boxWidth, int boxHeight) {
    Q_UNUSED(boxWidth)
    return {kDiameter, kBoxLeft, boxHeight / 2.0};
}

QIcon explorerMenuDotIcon() {
    return QIcon(new MenuDotEngine);
}

}   // namespace PCManFM
