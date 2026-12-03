// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerhomefilter.h"
#include "exploreranimation.h"
#include "explorericons.h"
#include "explorercontextmenu.h"

#include <QApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QStyleOption>
#include <QWindow>
#include <QCoreApplication>

namespace PCManFM {
namespace ExplorerHomeFilter {

QString itemText(HomeTypeFilter type) {
    switch(type) {
    case HomeTypeFilter::All: return QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "Todos os Tipos de Arquivo");
    case HomeTypeFilter::Word: return QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "Documentos");
    case HomeTypeFilter::Excel: return QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "Planilhas");
    case HomeTypeFilter::PowerPoint: return QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "Apresentações");
    case HomeTypeFilter::Images: return QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "Imagens");
    case HomeTypeFilter::Videos: return QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "Vídeos");
    case HomeTypeFilter::Pdf: return QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "PDF");
    }
    return QString();
}

QString buttonText(HomeTypeFilter type) {
    return type == HomeTypeFilter::All ? QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "Filtro") : itemText(type);
}

QStringList extensions(HomeTypeFilter type) {
    // docx / xlsx / pptx / png / mp4 / pdf are MEASURED; the other members of each family are INFERRED (RESUMO §3). The labels are neutral
    // (Documentos / Planilhas / Apresentações, w41), so the open formats of each kind (odt, ods, odp) are listed with the Office ones.
    switch(type) {
    case HomeTypeFilter::All: return {};
    case HomeTypeFilter::Word: return {QStringLiteral("doc"), QStringLiteral("docx"), QStringLiteral("docm"), QStringLiteral("dot"), QStringLiteral("dotx"), QStringLiteral("dotm"),
                                        QStringLiteral("odt"), QStringLiteral("ott")};
    case HomeTypeFilter::Excel: return {QStringLiteral("xls"), QStringLiteral("xlsx"), QStringLiteral("xlsm"), QStringLiteral("xlsb"), QStringLiteral("xlt"), QStringLiteral("xltx"),
                                       QStringLiteral("ods"), QStringLiteral("ots")};
    case HomeTypeFilter::PowerPoint: return {QStringLiteral("ppt"), QStringLiteral("pptx"), QStringLiteral("pptm"), QStringLiteral("pps"), QStringLiteral("ppsx"), QStringLiteral("pot"), QStringLiteral("potx"),
                                             QStringLiteral("odp"), QStringLiteral("otp")};
    case HomeTypeFilter::Images: return {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("jpe"), QStringLiteral("gif"), QStringLiteral("bmp"),
                                         QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("webp"), QStringLiteral("heic"), QStringLiteral("ico")};
    case HomeTypeFilter::Videos: return {QStringLiteral("mp4"), QStringLiteral("m4v"), QStringLiteral("mkv"), QStringLiteral("avi"), QStringLiteral("mov"), QStringLiteral("wmv"),
                                         QStringLiteral("webm"), QStringLiteral("mpg"), QStringLiteral("mpeg")};
    case HomeTypeFilter::Pdf: return {QStringLiteral("pdf")};
    }
    return {};
}

bool matches(HomeTypeFilter type, const QString& fileName) {
    if(type == HomeTypeFilter::All) return true;
    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
    if(dot < 0 || dot == fileName.size() - 1) return false;
    return extensions(type).contains(fileName.mid(dot + 1).toLower());
}

}   // namespace ExplorerHomeFilter

namespace {
using namespace ExplorerHomeFilter;
struct ButtonColors { QColor hover, pressed, text, chevron, icon, accent; };
ButtonColors buttonColors(bool dark) {   // MEASURED (RESUMO §1)
    if(dark) return {QColor(0x27, 0x27, 0x27), QColor(0x22, 0x22, 0x22), QColor(0xff, 0xff, 0xff), QColor(0xa4, 0xa4, 0xa4), QColor(0xe0, 0xdf, 0xdf), QColor(0x4c, 0xc2, 0xff)};
    return {QColor(0xf6, 0xf6, 0xf6), QColor(0xf9, 0xf9, 0xf9), QColor(0x1b, 0x1b, 0x1b), QColor(0xa2, 0xa2, 0xa2), QColor(0x55, 0x55, 0x55), QColor(0x00, 0x78, 0xd4)};
}
struct PopupColors { QColor fill, border, text, hover, bullet; };
PopupColors popupColors(bool dark) {
    if(dark) return {QColor(0x2b, 0x2b, 0x2b), QColor(0x12, 0x12, 0x12), QColor(0xff, 0xff, 0xff), QColor(255, 255, 255, 15), QColor(0xcf, 0xcf, 0xcf)};
    return {QColor(0xfc, 0xfc, 0xfc), QColor(0xe3, 0xe3, 0xe3), QColor(0x1b, 0x1b, 0x1b), QColor(0, 0, 0, 10), QColor(0x60, 0x60, 0x60)};
}
// The funnel of the Windows 11 command bar, 16 x 15 (VM: x 655..670, y 106..120): filled in the accent colour while a filter is active, a 1 px
// outline otherwise. Neither Fluent (its `filter` role is three bars) nor the Windows set has a funnel, so it is drawn here.
QPainterPath funnelPath(const QRectF& box) {
    const qreal sx = box.width() / 16.0, sy = box.height() / 15.0;
    QPainterPath p;
    p.moveTo(0.5, 0.5); p.lineTo(15.5, 0.5); p.lineTo(10.5, 7.8); p.lineTo(10.5, 13.4); p.lineTo(8.0, 14.5); p.lineTo(5.5, 13.4); p.lineTo(5.5, 7.8); p.closeSubpath();
    return QTransform().translate(box.x(), box.y()).scale(sx, sy).map(p);
}
}   // namespace

// ---- button ---------------------------------------------------------------------------------------------------------------------------------

ExplorerHomeFilterButton::ExplorerHomeFilterButton(QWidget* parent) : QAbstractButton(parent) {
    setObjectName(QStringLiteral("explorerFilter"));
    setCursor(Qt::ArrowCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover, true);
    setAccessibleName(buttonText(type_));
    setToolTip(QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "Filtrar por tipo de arquivo"));
    setFixedHeight(kButtonH);
    setFixedWidth(sizeHint().width());
}

int ExplorerHomeFilterButton::textWidth() const { return fontMetrics().horizontalAdvance(buttonText(type_)); }

QSize ExplorerHomeFilterButton::sizeHint() const {
    // plate = 59 + text (the measured "Filtro" is 26 px of ink: 85); 2 px of slack at each side (the UIA rectangle is 4 px wider than the plate)
    return QSize(kIconX + kIconSize + kTextGap + textWidth() + kChevronGap + kChevronW + kRightPad + 2 * kPlateInset, kButtonH);
}

QRect ExplorerHomeFilterButton::plateRect() const { return QRect(kPlateInset, 0, width() - 2 * kPlateInset, height()); }

void ExplorerHomeFilterButton::setType(HomeTypeFilter type) {
    if(type == type_) return;
    type_ = type;
    setText(buttonText(type));
    setAccessibleName(buttonText(type));
    setFixedWidth(sizeHint().width());
    updateGeometry();
    update();
}

void ExplorerHomeFilterButton::setMenuOpen(bool open) { if(open != menuOpen_) { menuOpen_ = open; update(); } }
void ExplorerHomeFilterButton::enterEvent(QEnterEvent*) { hover_ = true; update(); }
void ExplorerHomeFilterButton::focusInEvent(QFocusEvent* e) {
    QAbstractButton::focusInEvent(e);
    keyFocus_ = e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason || e->reason() == Qt::ShortcutFocusReason;   // a ring for the keyboard only
    update();
}
void ExplorerHomeFilterButton::focusOutEvent(QFocusEvent* e) { QAbstractButton::focusOutEvent(e); keyFocus_ = false; update(); }
void ExplorerHomeFilterButton::leaveEvent(QEvent*) { hover_ = false; update(); }
void ExplorerHomeFilterButton::changeEvent(QEvent* e) {
    QAbstractButton::changeEvent(e);
    if(e->type() == QEvent::FontChange || e->type() == QEvent::LanguageChange) { setFixedWidth(sizeHint().width()); updateGeometry(); }
}

void ExplorerHomeFilterButton::paintEvent(QPaintEvent*) {
    const bool dark = ExplorerAnimation::darkMode();
    const ButtonColors c = buttonColors(dark);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const QRect plate = plateRect();
    const bool down = isDown();
    if(down || hover_ || menuOpen_) {
        p.setPen(Qt::NoPen);
        p.setBrush(down ? c.pressed : c.hover);
        p.drawRoundedRect(QRectF(plate), 4, 4);
    }
    const qreal ink = down ? 0.7 : 1.0;   // pressed: the ink fades (the other command-bar buttons do the same; the exact value is INFERRED)
    const bool active = type_ != HomeTypeFilter::All;
    const QRect iconBox(plate.x() + kIconX, plate.y() + 11, kIconSize, 15);
    p.setOpacity(ink);
    if(active) {
        p.setPen(Qt::NoPen);
        p.setBrush(c.accent);
        p.drawPath(funnelPath(iconBox));
    } else {
        p.setPen(QPen(c.icon, 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(funnelPath(iconBox));
    }
    p.setPen(c.text);
    const int textX = plate.x() + kIconX + kIconSize + kTextGap;
    const int tw = textWidth();
    p.drawText(QRect(textX, plate.y(), tw + 2, plate.height()), Qt::AlignVCenter | Qt::AlignLeft, buttonText(type_));
    // chevron 6 x 4
    const qreal cx = textX + tw + kChevronGap, cy = plate.y() + plate.height() / 2.0 - 0.5;
    QPen pen(c.chevron, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(QPolygonF({QPointF(cx + 0.6, cy - 1.4), QPointF(cx + kChevronW / 2.0, cy + 1.6), QPointF(cx + kChevronW - 0.6, cy - 1.4)}));
    if(keyFocus_ && hasFocus()) {
        // keyboard focus ring: the 2 px accent border the command bar uses elsewhere is not measured for this button; a thin one is drawn
        p.setOpacity(1.0);
        p.setPen(QPen(c.accent, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(plate).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    }
}

// ---- popup ----------------------------------------------------------------------------------------------------------------------------------

ExplorerHomeFilterPopup::ExplorerHomeFilterPopup(QWidget* parent) : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setObjectName(QStringLiteral("explorerHomeFilterPopup"));
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setFixedSize(kPopupW, kPopupH);
    translucent_ = ExplorerContextMenu::popupCompositingAvailable();
    if(translucent_) setAttribute(Qt::WA_TranslucentBackground, true);
}

void ExplorerHomeFilterPopup::setType(HomeTypeFilter type) { type_ = type; update(); }
void ExplorerHomeFilterPopup::setHoverIndex(int index) { if(index != hover_) { hover_ = index; update(); } }

QRect ExplorerHomeFilterPopup::itemRect(int index) const { return QRect(1, kPopupPad + index * kItemH, kPopupW - 2, kItemH); }

int ExplorerHomeFilterPopup::indexAt(const QPoint& pos) const {
    for(int i = 0; i < kCount; ++i) if(itemRect(i).contains(pos)) return i;
    return -1;
}

void ExplorerHomeFilterPopup::popupBelow(QWidget* button) {
    setType(type_);
    hover_ = -1;
    const QPoint below = button->mapToGlobal(QPoint(button->width() / 2, button->height()));
    QPoint pos(below.x() - kPopupW / 2, below.y() + 10);
    const QScreen* screen = button->screen() ? button->screen() : QGuiApplication::primaryScreen();
    const QRect avail = screen->availableGeometry();
    if(pos.y() + kPopupH > avail.bottom()) pos.setY(button->mapToGlobal(QPoint(0, 0)).y() - kPopupH - 4);   // INFERRED: flips upward like every menu
    pos.setX(qBound(avail.left(), pos.x(), avail.right() - kPopupW + 1));
    move(pos);
    show();
    setFocus(Qt::PopupFocusReason);
}

void ExplorerHomeFilterPopup::paintEvent(QPaintEvent*) {
    const bool dark = ExplorerAnimation::darkMode();
    const PopupColors c = popupColors(dark);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const qreal radius = translucent_ ? kPopupRadius : 0;
    p.setPen(QPen(c.border, 1));
    p.setBrush(c.fill);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    for(int i = 0; i < kCount; ++i) {
        const QRect row = itemRect(i);
        const HomeTypeFilter t = HomeTypeFilter(i);
        if(i == hover_) {
            p.setPen(Qt::NoPen);
            p.setBrush(c.hover);
            p.drawRoundedRect(QRectF(row.adjusted(kHoverInset, 2, -kHoverInset, -2)), kHoverRadius, kHoverRadius);
        }
        if(t == type_) {   // the bullet: 6 x 6, 19 px from the popup's left edge
            p.setPen(Qt::NoPen);
            p.setBrush(c.bullet);
            p.drawEllipse(QRectF(kBulletX, row.y() + (kItemH - kBulletSize) / 2.0, kBulletSize, kBulletSize));
        }
        p.setPen(c.text);
        QFont f = font();
        f.setPixelSize(14);   // the rows are 14 px text ("Todos os Tipos de Arquivo" = 163 px of ink in the frames), unlike the 12 px of the bar's buttons
        p.setFont(f);
        p.drawText(QRect(kTextX, row.y(), kPopupW - kTextX - 8, row.height()), Qt::AlignVCenter | Qt::AlignLeft, itemText(t));
    }
}

void ExplorerHomeFilterPopup::mouseMoveEvent(QMouseEvent* e) { setHoverIndex(indexAt(e->position().toPoint())); }
void ExplorerHomeFilterPopup::leaveEvent(QEvent*) { setHoverIndex(-1); }
void ExplorerHomeFilterPopup::mousePressEvent(QMouseEvent* e) {
    if(!rect().contains(e->position().toPoint())) { hide(); return; }   // a click outside closes it (Qt::Popup also does)
    pressed_ = true;
    setHoverIndex(indexAt(e->position().toPoint()));
}
void ExplorerHomeFilterPopup::mouseReleaseEvent(QMouseEvent* e) {
    const int i = indexAt(e->position().toPoint());
    if(i >= 0) { hide(); Q_EMIT typeChosen(i); }
    pressed_ = false;
}
void ExplorerHomeFilterPopup::hideEvent(QHideEvent* e) { QWidget::hideEvent(e); Q_EMIT closed(); }

void ExplorerHomeFilterPopup::keyPressEvent(QKeyEvent* e) {
    switch(e->key()) {
    case Qt::Key_Escape: hide(); return;
    case Qt::Key_Down: setHoverIndex(hover_ < 0 ? 0 : qMin(kCount - 1, hover_ + 1)); return;
    case Qt::Key_Up: setHoverIndex(hover_ < 0 ? kCount - 1 : qMax(0, hover_ - 1)); return;
    case Qt::Key_Home: setHoverIndex(0); return;
    case Qt::Key_End: setHoverIndex(kCount - 1); return;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space:
        if(hover_ >= 0) { const int i = hover_; hide(); Q_EMIT typeChosen(i); }
        return;
    default: break;
    }
    QWidget::keyPressEvent(e);
}

}   // namespace PCManFM
