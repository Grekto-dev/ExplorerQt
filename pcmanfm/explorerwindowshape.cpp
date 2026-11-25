// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerwindowshape.h"
#include "exploreranimation.h"
#include "explorertokens.h"

#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QBitmap>
#include <QChildEvent>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPaintEvent>
#include <QRegion>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#include <QtGui/qguiapplication_platform.h>

#include <xcb/xcb.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace PCManFM {

namespace {
xcb_connection_t* x11Connection() {
    if(QGuiApplication::platformName() != QLatin1String("xcb")) return nullptr;
    auto* x11 = qApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 ? x11->connection() : nullptr;
}
xcb_atom_t atomOf(xcb_connection_t* c, const char* name) {
    xcb_intern_atom_reply_t* r = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, uint16_t(strlen(name)), name), nullptr);
    const xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
    free(r);
    return a;
}
}  // namespace

namespace ExplorerWindowShape {

bool compositorPresent() {
    if(QGuiApplication::platformName() != QLatin1String("xcb")) return true;
    xcb_connection_t* c = x11Connection();
    if(!c) return false;
    const xcb_atom_t cm = atomOf(c, "_NET_WM_CM_S0");
    if(cm == XCB_ATOM_NONE) return false;
    xcb_get_selection_owner_reply_t* o = xcb_get_selection_owner_reply(c, xcb_get_selection_owner(c, cm), nullptr);
    const bool owned = o && o->owner != XCB_NONE;
    free(o);
    return owned;
}

Chrome automaticChrome() { return compositorPresent() ? Chrome::Translucent : Chrome::Mask; }

Chrome chromeFromName(const QByteArray& name, Chrome fallback) {
    if(name == "plain") return Chrome::Plain;
    if(name == "mask") return Chrome::Mask;
    if(name == "translucent") return Chrome::Translucent;
    return fallback;
}

QPainterPath roundedPath(const QRectF& rect, qreal radius) {
    QPainterPath path;
    if(radius <= 0) path.addRect(rect);   // a rounded rect of radius 0 is made of degenerate curves: its stroke joins are not square
    else path.addRoundedRect(rect, radius, radius);
    return path;
}

void applyRoundedMask(QWidget* window, qreal radius) {
    if(radius <= 0) {
        if(!window->mask().isEmpty()) window->clearMask();
        return;
    }
    QBitmap bitmap(window->size());
    bitmap.fill(Qt::color0);
    QPainter mp(&bitmap);
    mp.setPen(Qt::NoPen);
    mp.setBrush(Qt::color1);
    mp.drawRoundedRect(QRect(QPoint(0, 0), window->size()), radius, radius);
    mp.end();
    window->setMask(QRegion(bitmap));
}

void publishFrameExtents(QWidget* window, int left, int right, int top, int bottom) {
    xcb_connection_t* c = x11Connection();
    if(!c || !window->windowHandle()) return;
    const xcb_atom_t atom = atomOf(c, "_GTK_FRAME_EXTENTS");
    if(atom == XCB_ATOM_NONE) return;
    const qreal dpr = window->devicePixelRatioF();
    const uint32_t extents[4] = {uint32_t(qRound(left * dpr)), uint32_t(qRound(right * dpr)), uint32_t(qRound(top * dpr)), uint32_t(qRound(bottom * dpr))};
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, xcb_window_t(window->winId()), atom, XCB_ATOM_CARDINAL, 32, 4, extents);
    xcb_flush(c);
}

}  // namespace ExplorerWindowShape

using ExplorerWindowShape::Chrome;

// ---------------------------------------------------------------------------------------------------------------------------------
// Tiled windows: Mutter/Muffin publish `_GTK_EDGE_CONSTRAINTS` (bits 0,2,4,6 = top/right/bottom/left edge is tiled). A tiled window fills
// its half of the screen, so it gets square corners and no shadow margin like a maximized one.
namespace {
class EdgeWatcher final : public QAbstractNativeEventFilter {
public:
    static EdgeWatcher& instance() { static EdgeWatcher w; return w; }
    void add(QWidget* window, ExplorerWindowShapeController* ctl) {
        if(!installed_) { qApp->installNativeEventFilter(this); installed_ = true; }
        const WId id = window->winId();
        if(windows_.contains(id) && windows_.value(id) == ctl) return;
        windows_.insert(id, ctl);
        QObject::connect(ctl, &QObject::destroyed, ctl, [this, id] { windows_.remove(id); });   // (the controller dies with the window)
    }
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override {
        if(type != "xcb_generic_event_t") return false;
        auto* ev = static_cast<xcb_generic_event_t*>(message);
        if((ev->response_type & ~0x80) != XCB_PROPERTY_NOTIFY) return false;
        auto* pn = reinterpret_cast<xcb_property_notify_event_t*>(ev);
        auto it = windows_.constFind(WId(pn->window));
        if(it == windows_.constEnd() || !it.value()) return false;
        xcb_connection_t* c = x11Connection();
        if(!c) return false;
        if(atom_ == XCB_ATOM_NONE) atom_ = atomOf(c, "_GTK_EDGE_CONSTRAINTS");
        if(pn->atom != atom_) return false;
        bool tiled = false;
        if(pn->state != XCB_PROPERTY_DELETE) {
            xcb_get_property_reply_t* r = xcb_get_property_reply(c, xcb_get_property(c, 0, pn->window, atom_, XCB_ATOM_CARDINAL, 0, 1), nullptr);
            if(r && xcb_get_property_value_length(r) >= 4) tiled = (*static_cast<uint32_t*>(xcb_get_property_value(r)) & 0x55u) != 0;
            free(r);
        }
        it.value()->setTiled(tiled);
        return false;
    }
private:
    bool installed_ = false;
    xcb_atom_t atom_ = XCB_ATOM_NONE;
    QHash<WId, QPointer<ExplorerWindowShapeController>> windows_;
};

QColor borderColor() { return QColor(QLatin1String(ExplorerTokens::chrome(ExplorerAnimation::darkMode()).windowBorder)); }
QColor stripColor() { return QColor(QLatin1String(ExplorerTokens::chrome(ExplorerAnimation::darkMode()).stripBg)); }
QColor fillColor() { return QColor(QLatin1String(ExplorerTokens::chrome(ExplorerAnimation::darkMode()).window)); }

// Shadow of the Windows 11 window, fitted to the capture .state/p5/props-20261121 (dark Explorer, active): at the left edge the backdrop
// is darkened 42 % at 1 px, 30 % at 5 px, 17 % at 9 px, 9 % at 13 px, 5 % at 17 px, 2 % at 25 px; above the window it is weaker (27 % at 2 px,
// 10 % at 8 px, 1.5 % at 14 px): a source offset downwards. Model: black with alpha A*exp(-d/tau), d = distance to the frame moved down.
constexpr qreal kShadowAlpha = 0.45, kShadowTau = 7.0, kShadowOffset = 4.0;

// Device-pixel image of the shadow, only where it can show: the margin around the frame and the four corner squares (the part of
// the frame outside the arc).
QImage makeShadow(const QSize& logical, qreal dpr, int margin, int radius) {
    const QSize px(qRound(logical.width() * dpr), qRound(logical.height() * dpr));
    QImage img(px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    img.setDevicePixelRatio(dpr);
    if(margin <= 0) return img;
    const qreal m = margin * dpr, r = radius * dpr, off = kShadowOffset * dpr;
    const qreal x0 = m, y0 = m, x1 = px.width() - m, y1 = px.height() - m;
    const qreal cx = (x0 + x1) / 2, cy = (y0 + y1) / 2 + off, hx = (x1 - x0) / 2, hy = (y1 - y0) / 2;
    const qreal tail = kShadowAlpha * std::exp(-margin / kShadowTau);
    const qreal corner = r + 2;
    for(int y = 0; y < px.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        const bool rowInside = y >= y0 + corner && y < y1 - corner;
        for(int x = 0; x < px.width(); ++x) {
            if(rowInside && x >= x0 + corner && x < x1 - corner) { x = int(x1 - corner) - 1; continue; }   // interior of the window
            const bool inFrame = x >= x0 && x < x1 && y >= y0 && y < y1;
            if(inFrame && !((x < x0 + corner || x >= x1 - corner) && (y < y0 + corner || y >= y1 - corner))) continue;
            // signed distance (device px) to the rounded rectangle, moved down by `off`
            const qreal qx = std::fabs(x + 0.5 - cx) - (hx - r), qy = std::fabs(y + 0.5 - cy) - (hy - r);
            const qreal sd = std::hypot(std::max(qx, 0.0), std::max(qy, 0.0)) + std::min(std::max(qx, qy), 0.0) - r;
            const qreal a = std::clamp(kShadowAlpha * std::exp(-std::max(sd, 0.0) / dpr / kShadowTau) - tail, 0.0, kShadowAlpha);
            line[x] = qRgba(0, 0, 0, int(a * 255 + 0.5));
        }
    }
    return img;
}
}  // namespace

// Lowest child: the shadow in the margin and the frame filled with the window colour, clipped to the rounded rectangle.
class WindowBackdrop final : public QWidget {
public:
    explicit WindowBackdrop(ExplorerWindowShapeController* ctl, QWidget* parent) : QWidget(parent), ctl_(ctl) {
        setObjectName(QStringLiteral("explorerWindowBackdrop"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        // Source, not SourceOver: a repaint must give the same pixels whether or not the backing store was cleared first (the offscreen
        // platform does not; X11 does), otherwise the anti-aliased arc would harden a little with every partial repaint.
        p.setCompositionMode(QPainter::CompositionMode_Source);
        if(!ctl_->shadow_.isNull()) p.drawImage(QPointF(0, 0), ctl_->shadow_);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF frame(ctl_->frame());
        const QPainterPath shape = ExplorerWindowShape::roundedPath(frame, ctl_->radius());
        p.fillPath(shape, fillColor());
        // The title strip's colour under the strip: at a fractional scale (150 %) the 1 logical px band left for the border is 1.5 device
        // px and the ring takes 1, so one pixel of this backdrop shows between the ring and the strip: the strip's own colour, not a light line.
        QPainterPath strip;
        strip.addRect(QRectF(frame.left(), frame.top(), frame.width(), ExplorerTokens::kStripHeight + 1));
        p.fillPath(shape.intersected(strip), stripColor());
    }
private:
    ExplorerWindowShapeController* ctl_;
};

// Highest child, covering only the 1 px border and the four corner squares: what the content painted outside the arc is replaced by the
// shadow (Translucent), then the border is stroked along the arc, one DEVICE pixel wide.
class WindowCorners final : public QWidget {
public:
    explicit WindowCorners(ExplorerWindowShapeController* ctl, QWidget* parent) : QWidget(parent), ctl_(ctl) {
        setObjectName(QStringLiteral("explorerWindowCorners"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
    }
    void refreshMask() {
        const QRect f(QPoint(0, 0), size());
        const int c = ctl_->radius() + 2;
        QRegion ring = QRegion(f) - QRegion(f.adjusted(1, 1, -1, -1));
        ring += QRect(0, 0, c, c);
        ring += QRect(f.width() - c, 0, c, c);
        ring += QRect(0, f.height() - c, c, c);
        ring += QRect(f.width() - c, f.height() - c, c, c);
        setMask(ring);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF f(0, 0, width(), height());
        const qreal r = ctl_->radius();
        if(ctl_->chrome() == Chrome::Translucent && r > 0 && !ctl_->corner_.isNull()) {
            // Corner squares: old content * (1 - coverage) + shadow * coverage, with the coverage of the part outside the arc.
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            QPainterPath outside; outside.addRect(f);
            outside = outside.subtracted(ExplorerWindowShape::roundedPath(f, r));
            p.fillPath(outside, Qt::black);
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            p.drawImage(QPointF(0, 0), ctl_->corner_);
        }
        // The ring is a WHOLE number of device pixels, floor(DPR): 1 at 100 % and 150 %, 2 at 200 %, so it is always crisp (a 1.5 px ring would
        // tint a half pixel of whatever lies next to it) and never wider than the 1 logical px band the content leaves free (contents margin 1).
        // A 1 device-pixel ring at 200 % would leave a 1 px line of window colour inside it (the fringe); the old QSS border was 1 logical px.
        const qreal px = std::floor(devicePixelRatioF()) / devicePixelRatioF();
        if(r <= 0) {   // square (maximized, full screen, tiled): four exact bars, nothing to anti-alias
            p.setRenderHint(QPainter::Antialiasing, false);
            const QColor color = borderColor();
            p.fillRect(QRectF(0, 0, f.width(), px), color);
            p.fillRect(QRectF(0, f.height() - px, f.width(), px), color);
            p.fillRect(QRectF(0, 0, px, f.height()), color);
            p.fillRect(QRectF(f.width() - px, 0, px, f.height()), color);
            return;
        }
        p.setPen(QPen(borderColor(), px));
        p.setBrush(Qt::NoBrush);
        p.drawPath(ExplorerWindowShape::roundedPath(f.adjusted(px / 2, px / 2, -px / 2, -px / 2), std::max<qreal>(0, r - px / 2)));
    }
private:
    ExplorerWindowShapeController* ctl_;
};

// ---------------------------------------------------------------------------------------------------------------------------------

ExplorerWindowShapeController::ExplorerWindowShapeController(QWidget* window, Chrome chrome, int margin) :
    QObject(window), window_(window), chrome_(chrome), marginWanted_(margin) {
    setObjectName(QStringLiteral("explorerWindowShape"));
    baseMinimum_ = window->minimumSize();
    baseMaximum_ = window->maximumSize();
    if(chrome_ == Chrome::Translucent) {
        window->setAttribute(Qt::WA_TranslucentBackground);
        window->setAutoFillBackground(false);
        // The stylesheet's `QMainWindow#MainWindow[explorerShaped]` rule drops the opaque background and the square border: we paint both.
        window->setProperty("explorerShaped", true);
        backdrop_ = new WindowBackdrop(this, window);
    }
    if(chrome_ != Chrome::Plain) corners_ = new WindowCorners(this, window);
    window->installEventFilter(this);
    applyState();
    restack();
}

ExplorerWindowShapeController* ExplorerWindowShapeController::attach(QWidget* window, bool rounded) {
    if(auto* have = of(window)) return have;
    Chrome chrome = rounded ? ExplorerWindowShape::automaticChrome() : Chrome::Plain;
    if(rounded) chrome = ExplorerWindowShape::chromeFromName(qgetenv("EXPLORER_WINDOW_CHROME"), chrome);
    // The margin only exists where something draws it AND the window manager can be told about it: X11 with a compositor
    // (EXPLORER_WINDOW_SHADOW=1 forces it, =0 removes it: offscreen tests).
    int margin = 0;
    if(chrome == Chrome::Translucent) {
        const QByteArray forced = qgetenv("EXPLORER_WINDOW_SHADOW");
        if(forced == "1" || (forced != "0" && QGuiApplication::platformName() == QLatin1String("xcb"))) margin = ExplorerWindowShape::kShadowMargin;
    }
    return new ExplorerWindowShapeController(window, chrome, margin);
}

ExplorerWindowShapeController* ExplorerWindowShapeController::of(const QWidget* window) {
    if(!window) return nullptr;
    for(QObject* child : window->children()) if(auto* c = dynamic_cast<ExplorerWindowShapeController*>(child)) return c;
    return nullptr;
}

QRect ExplorerWindowShapeController::visibleFrame(const QWidget* window) {
    if(auto* c = of(window)) return c->frame();
    return window->rect();
}
QRect ExplorerWindowShapeController::visibleFrameGlobal(const QWidget* window) {
    const QRect frame = visibleFrame(window);
    return QRect(window->mapToGlobal(frame.topLeft()), frame.size());
}
QSize ExplorerWindowShapeController::outerSize(const QWidget* window, const QSize& visible) {
    auto* c = of(window);
    const int m = c ? c->marginWanted_ : 0;
    return visible + QSize(2 * m, 2 * m);
}
QSize ExplorerWindowShapeController::visibleSize(const QWidget* window) { return visibleFrame(window).size(); }

QRect ExplorerWindowShapeController::frame() const {
    return QRect(QPoint(margin_, margin_), window_->size() - QSize(2 * margin_, 2 * margin_));
}

void ExplorerWindowShapeController::setTiled(bool tiled) {
    if(tiled_ == tiled) return;
    tiled_ = tiled;
    applyState();
}

// Re-applied on every state change: maximized / full screen / tiled windows have square corners and no shadow margin.
void ExplorerWindowShapeController::applyState() {
    const bool wasSquare = square_;
    const int wasMargin = margin_;
    square_ = chrome_ == Chrome::Plain || window_->isMaximized() || window_->isFullScreen() || tiled_;
    margin_ = (chrome_ == Chrome::Translucent && !square_) ? marginWanted_ : 0;
    if(chrome_ == Chrome::Plain) return;
    const bool changed = wasSquare != square_ || wasMargin != margin_;
    // 1 px for the border; the shadow margin outside it. The visible frame keeps the minimum size the window had.
    if(changed || window_->contentsMargins().left() != margin_ + 1) {
        window_->setContentsMargins(margin_ + 1, margin_ + 1, margin_ + 1, margin_ + 1);
        window_->setMinimumSize(baseMinimum_ + QSize(2 * margin_, 2 * margin_));
        if(baseMaximum_.width() < QWIDGETSIZE_MAX && baseMaximum_.height() < QWIDGETSIZE_MAX) window_->setMaximumSize(baseMaximum_ + QSize(2 * margin_, 2 * margin_));
    }
    if(window_->isVisible()) ExplorerWindowShape::publishFrameExtents(window_, margin_, margin_, margin_, margin_);
    if(chrome_ == Chrome::Mask) ExplorerWindowShape::applyRoundedMask(window_, radius());
    updateChildren();
}

void ExplorerWindowShapeController::updateChildren() {
    rebuildShadow();
    if(backdrop_) { backdrop_->setGeometry(window_->rect()); backdrop_->update(); }
    if(corners_) {
        corners_->setGeometry(frame());
        static_cast<WindowCorners*>(corners_.data())->refreshMask();
        corners_->update();
    }
}

void ExplorerWindowShapeController::rebuildShadow() {
    if(chrome_ != Chrome::Translucent) return;
    const qreal dpr = window_->devicePixelRatioF();
    const int r = radius();
    if(!shadow_.isNull() && shadowFor_ == window_->size() && shadowDpr_ == dpr && shadowMargin_ == margin_ * 1000 + r) return;
    shadowFor_ = window_->size();
    shadowDpr_ = dpr;
    shadowMargin_ = margin_ * 1000 + r;
    shadow_ = makeShadow(window_->size(), dpr, margin_, r);
    corner_ = QImage();
    if(r <= 0) return;
    // The corner patch: the shadow inside the frame's four corner squares, scaled by the coverage of the part outside the arc.
    const QRectF f(0, 0, frame().width(), frame().height());
    QImage coverage(QSize(qRound(f.width() * dpr), qRound(f.height() * dpr)), QImage::Format_ARGB32_Premultiplied);
    coverage.fill(Qt::transparent);
    coverage.setDevicePixelRatio(dpr);
    {
        QPainter cp(&coverage);
        cp.setRenderHint(QPainter::Antialiasing);
        QPainterPath outside; outside.addRect(f);
        cp.fillPath(outside.subtracted(ExplorerWindowShape::roundedPath(f, r)), Qt::black);
    }
    const QPoint origin(qRound(margin_ * dpr), qRound(margin_ * dpr));
    corner_ = shadow_.copy(QRect(origin, coverage.size()));
    corner_.setDevicePixelRatio(dpr);
    QPainter mp(&corner_);
    mp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    mp.drawImage(QPointF(0, 0), coverage);
}

void ExplorerWindowShapeController::restack() {
    restackQueued_ = false;
    if(backdrop_) backdrop_->lower();
    if(corners_) corners_->raise();
}

bool ExplorerWindowShapeController::eventFilter(QObject* watched, QEvent* event) {
    if(watched != window_) return QObject::eventFilter(watched, event);
    switch(event->type()) {
    case QEvent::Show:
    case QEvent::WinIdChange:   // (the native window is re-created when a window flag changes: the properties are gone with it)
        if(event->type() == QEvent::WinIdChange && !window_->windowHandle()) break;
        applyState();
        if(chrome_ != Chrome::Plain) {
            ExplorerWindowShape::publishFrameExtents(window_, margin_, margin_, margin_, margin_);
            if(QGuiApplication::platformName() == QLatin1String("xcb")) EdgeWatcher::instance().add(window_, this);
        }
        break;
    case QEvent::WindowStateChange:
        applyState();
        break;
    case QEvent::Resize:
        if(chrome_ == Chrome::Mask) ExplorerWindowShape::applyRoundedMask(window_, radius());
        updateChildren();
        break;
    case QEvent::ChildAdded:
        if(auto* added = static_cast<QChildEvent*>(event)->child(); added && added != backdrop_ && added != corners_ && added->isWidgetType() && !restackQueued_) {
            restackQueued_ = true;
            QTimer::singleShot(0, this, [this] { restack(); });
        }
        break;
    case QEvent::StyleChange:
    case QEvent::PaletteChange:
    case QEvent::ThemeChange:
        if(backdrop_) backdrop_->update();
        if(corners_) corners_->update();
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

}  // namespace PCManFM
