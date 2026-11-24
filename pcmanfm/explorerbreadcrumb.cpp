// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerbreadcrumb.h"
#include "application.h"
#include "exploreranimation.h"
#include "explorertokens.h"
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/pathedit.h>
#include <QApplication>
#include <QCompleter>
#include <QAbstractItemView>
#include <QDir>
#include <QDirIterator>
#include <QEnterEvent>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QScrollArea>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <QWindow>
#include <xcb/xcb.h>
#include <algorithm>

namespace PCManFM {
namespace {

// Same rule as the context menus: translucent top-levels only composite on non-X11 platforms or with a compositing manager;
// otherwise ARGB windows paint black corners, so the flyout is opaque and square there.
bool translucentPopups() {
    static int cached = -1;
    if(qEnvironmentVariableIsSet("EXPLORER_CTXMENU_FORCE_COMPOSITING")) return qEnvironmentVariableIntValue("EXPLORER_CTXMENU_FORCE_COMPOSITING") != 0;
    if(cached >= 0) return cached != 0;
    cached = 1;
    if(QGuiApplication::platformName() == QLatin1String("xcb")) {
        cached = 0;
        if(auto* x11 = qApp->nativeInterface<QNativeInterface::QX11Application>()) {
            if(xcb_connection_t* conn = x11->connection()) {
                const QByteArray name = "_NET_WM_CM_S0";
                auto atom = xcb_intern_atom_reply(conn, xcb_intern_atom(conn, 0, name.size(), name.constData()), nullptr);
                if(atom) {
                    auto owner = xcb_get_selection_owner_reply(conn, xcb_get_selection_owner(conn, atom->atom), nullptr);
                    cached = owner && owner->owner != XCB_NONE ? 1 : 0;
                    free(owner);
                    free(atom);
                }
            }
        }
    }
    return cached != 0;
}

bool showHidden() {
    auto* app = dynamic_cast<Application*>(qApp);
    return app && app->settings().showHidden();
}

// Hover/pressed/outline as white (dark) or black (light) overlays. Dark: the Windows recording (f50 +13, f82 +7.7, outline +11 over a
// background of ~51..55 => 6.4 % / 3.8 % / 5.4 % white). Light: NOT MEASURED; derived from the measured segHover (#f2f3f4 on #fbfcfd = 3.6 % black).
struct Wash { QColor hover, pressed, outline; };
Wash wash() {
    if(ExplorerAnimation::darkMode()) return {QColor(255, 255, 255, qRound(255 * 0.064)), QColor(255, 255, 255, qRound(255 * 0.038)), QColor(255, 255, 255, qRound(255 * 0.054))};
    return {QColor(0, 0, 0, qRound(255 * 0.036)), QColor(0, 0, 0, qRound(255 * 0.024)), QColor(0, 0, 0, qRound(255 * 0.030))};
}

QPainterPath roundedGroup(const QRect& r, qreal radius) {
    QPainterPath path;
    path.addRoundedRect(QRectF(r), radius, radius);
    return path;
}

void paintChevronGlyph(QPainter& painter, const QRect& box, const QColor& ink, bool rtl, double angle) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(ink, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    // Same 5x8 outline and integer placement as the separators always had (a 5x8 ink box); turned about its centre while the flyout is open.
    painter.translate(QPoint(box.x() + (box.width() - 5) / 2, box.y() + (box.height() - 8) / 2));
    if(angle != 0.0) {
        painter.translate(2.5, 4.0);
        painter.rotate(rtl ? -angle : angle);   // ">" turns clockwise into "v"; the mirrored "<" counter-clockwise
        painter.translate(-2.5, -4.0);
    }
    if(rtl) { painter.translate(5, 0); painter.scale(-1, 1); }
    QPainterPath line(QPointF(0.75, 0.75));
    line.lineTo(4.25, 4);
    line.lineTo(0.75, 7.25);
    painter.drawPath(line);
    painter.restore();
}

// Explorer's order (StrCmpLogical): case- and accent-insensitive, digit runs compared as numbers ("2" before "10"); dot-names sort first.
// Done by hand: QCollator's numeric mode needs ICU, which the Qt in use may lack.
QString foldAccents(const QString& s) {
    QString out;
    out.reserve(s.size());
    for(const QChar c : s.normalized(QString::NormalizationForm_D)) {
        if(c.category() != QChar::Mark_NonSpacing) out.append(c.toCaseFolded());
    }
    return out;
}
int naturalCompare(const QString& a, const QString& b) {
    const QString x = foldAccents(a), y = foldAccents(b);
    int i = 0, j = 0;
    while(i < x.size() && j < y.size()) {
        if(x[i].isDigit() && y[j].isDigit()) {
            int ie = i, je = j;
            while(ie < x.size() && x[ie].isDigit()) ++ie;
            while(je < y.size() && y[je].isDigit()) ++je;
            QStringView xn = QStringView(x).mid(i, ie - i), yn = QStringView(y).mid(j, je - j);
            while(xn.size() > 1 && xn.startsWith(QLatin1Char('0'))) xn = xn.mid(1);
            while(yn.size() > 1 && yn.startsWith(QLatin1Char('0'))) yn = yn.mid(1);
            if(xn.size() != yn.size()) return xn.size() < yn.size() ? -1 : 1;
            if(const int c = xn.compare(yn)) return c < 0 ? -1 : 1;
            i = ie; j = je;
        }
        else {
            if(x[i] != y[j]) return x[i] < y[j] ? -1 : 1;
            ++i; ++j;
        }
    }
    if(x.size() - i != y.size() - j) return x.size() - i < y.size() - j ? -1 : 1;
    return QString::compare(a, b);   // same letters in another case/accents: stable, deterministic
}

QStringList subfolders(const Fm::FilePath& dir) {
    QStringList out;
    const auto local = dir.localPath();
    if(!local) return out;
    QDir::Filters filters = QDir::Dirs | QDir::NoDotAndDotDot;
    if(showHidden()) filters |= QDir::Hidden;
    out = QDir(QString::fromUtf8(local.get())).entryList(filters, QDir::NoSort);
    std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) { return naturalCompare(a, b) < 0; });
    return out;
}

// True when the folder holds at least one sub-folder (the iterator's filter already skips everything that is not a directory).
bool hasSubfolder(const Fm::FilePath& dir) {
    const auto local = dir.localPath();
    if(!local) return false;
    QDir::Filters filters = QDir::Dirs | QDir::NoDotAndDotDot;
    if(showHidden()) filters |= QDir::Hidden;
    QDirIterator it(QString::fromUtf8(local.get()), filters);
    return it.hasNext();
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------------
CrumbFlyout::CrumbFlyout(QWidget* owner)
    : QWidget(owner, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setObjectName(QStringLiteral("explorerCrumbFlyout"));
    setAttribute(Qt::WA_DeleteOnClose, true);
    setMouseTracking(true);
    translucent_ = translucentPopups();
    if(translucent_) setAttribute(Qt::WA_TranslucentBackground, true);
    anim_ = new QVariantAnimation(this);
    anim_->setEasingCurve(QEasingCurve::OutCubic);
    anim_->setDuration(kSlideMs);
    anim_->setStartValue(0.0);
    anim_->setEndValue(1.0);
    connect(anim_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { slide_ = v.toDouble(); update(); });
}

void CrumbFlyout::setItems(const QStringList& names) {
    items_ = names;
    setProperty("explorerItems", names);
    ensurePolished();   // the application font (not the pre-polish default) decides the width
    const QFontMetrics fm(font());
    int widest = 0;
    for(const auto& n : names) widest = qMax(widest, fm.horizontalAdvance(n));
    const int width = qBound(kMinWidth, widest + 2 * kTextOffset + 6, 420);   // +6: the painter font can measure a pixel wider than the pre-show one
    resize(width, viewHeight() + 2 * kPad);
}

void CrumbFlyout::openAt(const QPoint& topLeft, const QRect& anchor) {
    anchor_ = anchor;
    QPoint at = topLeft;
    if(const QScreen* screen = QGuiApplication::screenAt(topLeft)) {
        const QRect avail = screen->availableGeometry();
        if(at.x() + width() > avail.right() + 1) at.setX(avail.right() + 1 - width());
        if(at.x() < avail.left()) at.setX(avail.left());
        if(at.y() + height() > avail.bottom() + 1) at.setY(qMax(avail.top(), anchor.top() - height()));
    }
    move(at);
    slide_ = 0.0;
    show();
    anim_->start();
}

int CrumbFlyout::rowAt(const QPoint& p) const {
    if(p.x() < 0 || p.x() >= width()) return -1;
    const int y = p.y() - kPad + scroll_;
    if(p.y() < kPad || p.y() >= kPad + viewHeight() || y < 0) return -1;
    const int row = y / kRowHeight;
    return row < items_.size() ? row : -1;
}

void CrumbFlyout::scrollTo(int row) {
    if(row < 0 || row >= items_.size()) return;
    const int top = row * kRowHeight, bottom = top + kRowHeight;
    if(top < scroll_) scroll_ = top;
    else if(bottom > scroll_ + viewHeight()) scroll_ = bottom - viewHeight();
}

void CrumbFlyout::paintEvent(QPaintEvent*) {
    const auto& c = ExplorerTokens::chrome(ExplorerAnimation::darkMode());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF box(0.5, 0.5, width() - 1.0, height() - 1.0);
    const qreal radius = translucent_ ? 8.0 : 0.0;
    p.setPen(QPen(QColor(c.menuBorder), 1));
    p.setBrush(QColor(c.menuBg));
    p.drawRoundedRect(box, radius, radius);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(1, 1, width() - 2.0, height() - 2.0), qMax(0.0, radius - 1), qMax(0.0, radius - 1));
    p.setClipPath(clip);
    p.setPen(Qt::NoPen);
    // The content slides down from under the top edge (f92-f97), clipped by it.
    p.translate(0, -qRound((1.0 - slide_) * viewHeight()));
    for(int i = 0; i < items_.size(); ++i) {
        const QRect row(kPad, kPad + i * kRowHeight - scroll_, width() - 2 * kPad, kRowHeight);
        if(row.bottom() < 0 || row.top() > height()) continue;
        if(i == hover_) {
            p.setBrush(QColor(c.menuHover));
            p.drawRoundedRect(row.adjusted(0, 1, 0, -1), 4, 4);
        }
        p.setPen(QColor(c.text));
        const QString text = p.fontMetrics().elidedText(items_[i], Qt::ElideRight, width() - kTextOffset - 8);
        p.drawText(QRect(kTextOffset, row.top(), width() - 2 * kTextOffset, row.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
        p.setPen(Qt::NoPen);
    }
}

void CrumbFlyout::mouseMoveEvent(QMouseEvent* e) {
    Q_EMIT pointerAt(e->globalPosition().toPoint());
    const int row = rowAt(e->position().toPoint());
    if(row != hover_) { hover_ = row; update(); }
}

void CrumbFlyout::mousePressEvent(QMouseEvent* e) {
    e->accept();
    Q_EMIT pointerAt(e->globalPosition().toPoint());
    if(!rect().contains(e->position().toPoint())) {
        // The closing click: when it lands on the chevron that opened us it only closes (toggle), it is not replayed to reopen.
        if(anchor_.contains(e->globalPosition().toPoint())) setAttribute(Qt::WA_NoMouseReplay, true);
        close();
        return;
    }
    pressed_ = rowAt(e->position().toPoint());
}

void CrumbFlyout::mouseReleaseEvent(QMouseEvent* e) {
    const int row = rowAt(e->position().toPoint());
    const int pressed = std::exchange(pressed_, -1);
    if(row >= 0 && row == pressed) {
        Q_EMIT chosen(row);
        close();
    }
}

void CrumbFlyout::leaveEvent(QEvent*) {
    if(hover_ != -1) { hover_ = -1; update(); }
}

void CrumbFlyout::wheelEvent(QWheelEvent* e) {
    const int maxScroll = qMax(0, contentHeight() - viewHeight());
    scroll_ = qBound(0, scroll_ - (e->angleDelta().y() > 0 ? 1 : -1) * kRowHeight, maxScroll);
    hover_ = rowAt(e->position().toPoint());
    update();
    e->accept();
}

void CrumbFlyout::keyPressEvent(QKeyEvent* e) {
    switch(e->key()) {
    case Qt::Key_Escape: close(); return;
    case Qt::Key_Down: hover_ = hover_ < 0 ? 0 : qMin(int(items_.size()) - 1, hover_ + 1); scrollTo(hover_); update(); return;
    case Qt::Key_Up: hover_ = hover_ < 0 ? int(items_.size()) - 1 : qMax(0, hover_ - 1); scrollTo(hover_); update(); return;
    case Qt::Key_Home: hover_ = 0; scrollTo(hover_); update(); return;
    case Qt::Key_End: hover_ = int(items_.size()) - 1; scrollTo(hover_); update(); return;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space:
        if(hover_ >= 0) { Q_EMIT chosen(hover_); close(); }
        return;
    default: break;
    }
    QWidget::keyPressEvent(e);
}

void CrumbFlyout::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    Q_EMIT dismissed();
}

// ---------------------------------------------------------------------------------------------------------------------------
BreadcrumbBehavior::BreadcrumbBehavior(Fm::PathBar* bar, QScrollArea* area, QWidget* overlay)
    : QObject(overlay), bar_(bar), area_(area), viewport_(area->viewport()), content_(area->widget()), overlay_(overlay) {
    turn_ = new QVariantAnimation(this);
    connect(turn_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        angle_ = v.toDouble();
        if(turning_) turning_->setProperty("explorerChevronAngle", angle_);
        overlay_->update();
    });
    connect(turn_, &QVariantAnimation::finished, this, [this] {
        angle_ = turn_->endValue().toDouble();
        if(turning_) turning_->setProperty("explorerChevronAngle", angle_);
        overlay_->update();
    });
    // I-beam on every part of the bar that is not a segment (f44-f48); the segments and the two scrollers stay arrows (f50+).
    bar_->setCursor(Qt::IBeamCursor);
    for(QToolButton* button : bar_->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly)) button->setCursor(Qt::ArrowCursor);
    for(QToolButton* button : bar_->findChildren<QToolButton*>(QStringLiteral("explorerPathMore"))) button->setCursor(Qt::ArrowCursor);
    for(QToolButton* button : bar_->findChildren<QToolButton*>(QStringLiteral("explorerPathEnd"))) button->setCursor(Qt::ArrowCursor);
    for(QWidget* w : {static_cast<QWidget*>(bar_), static_cast<QWidget*>(area_), viewport_, content_}) {
        w->setMouseTracking(true);
        w->installEventFilter(this);
    }
    QTimer::singleShot(0, this, [this] { polishEditor(); });
}

bool BreadcrumbBehavior::isSegment(QObject* object) const {
    auto* button = qobject_cast<QToolButton*>(object);
    return button && button->parentWidget() == content_ && button->isCheckable();
}

QList<QToolButton*> BreadcrumbBehavior::segments() const {
    QList<QToolButton*> out;
    if(auto* layout = content_->layout()) {
        for(int i = 0; i < layout->count(); ++i) {
            if(auto* button = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) out << button;
        }
    }
    return out;
}

void BreadcrumbBehavior::adopt(QToolButton* segment) {
    if(segment->property("explorerCrumbAdopted").toBool()) return;
    segment->setProperty("explorerCrumbAdopted", true);
    segment->setProperty("explorerChevronAngle", 0.0);
    segment->setMouseTracking(true);
    segment->setCursor(Qt::ArrowCursor);
    segment->installEventFilter(this);
}

// The path a crumb stands for. libfm keeps the crumbs that were ahead of the current one after going up, so crumbs past the
// checked one are rebuilt from their label (libfm doubled the '&' for display).
Fm::FilePath BreadcrumbBehavior::segmentPath(QToolButton* segment) const {
    const auto segs = segments();
    int index = -1, checked = -1;
    for(int i = 0; i < segs.size(); ++i) {
        if(segs[i] == segment) index = i;
        if(segs[i]->isChecked()) checked = i;
    }
    if(index < 0 || checked < 0 || !bar_->path().isValid()) return Fm::FilePath();
    Fm::FilePath path = bar_->path();
    if(index <= checked) {
        for(int i = 0; i < checked - index; ++i) path = path.parent();
        return path;
    }
    for(int i = checked + 1; i <= index; ++i) {
        QString name = segs[i]->text();
        name.replace(QStringLiteral("&&"), QStringLiteral("&"));
        path = path.child(QFile::encodeName(name).constData());
    }
    return path;
}

bool BreadcrumbBehavior::chevronPainted(const QToolButton* segment) const {
    const QVariant v = segment->property("explorerChevron");
    return v.isValid() ? v.toBool() : true;
}

bool BreadcrumbBehavior::chevronActive(const QToolButton* segment) const {
    return chevronPainted(segment) && segment->property("explorerChevronActive").toBool();
}

void BreadcrumbBehavior::refresh() {
    const auto segs = segments();
    if(segs.isEmpty()) return;
    bool anyChecked = false;
    for(auto* s : segs) anyChecked = anyChecked || s->isChecked();
    if(!anyChecked) return;
    for(int i = 0; i < segs.size(); ++i) {
        QToolButton* segment = segs[i];
        const Fm::FilePath path = segmentPath(segment);
        const bool native = path.isValid() && path.isNative();
        // Every crumb with another crumb after it has a sub-folder by construction; the last one only if it really does (f1: the
        // empty Downloads has no chevron). Remote locations keep the separator but no flyout.
        bool painted = true;
        if(i == segs.size() - 1 && native) {
            // The last crumb's folder is probed once per (path, mtime, showHidden): sync() runs on every layout pass.
            const QString key = QString::fromUtf8(path.localPath().get());
            const qint64 stamp = QFileInfo(key).lastModified().toMSecsSinceEpoch() * 2 + (showHidden() ? 1 : 0);
            if(key != probedPath_ || stamp != probedStamp_) {
                probedPath_ = key;
                probedStamp_ = stamp;
                probedHas_ = hasSubfolder(path);
            }
            painted = probedHas_;
        }
        const bool active = painted && native;
        segment->setProperty("explorerChevronActive", active);
        if(!segment->property("explorerChevron").isValid() || segment->property("explorerChevron").toBool() != painted) {
            segment->setProperty("explorerChevron", painted);
            segment->style()->unpolish(segment);
            segment->style()->polish(segment);
            segment->updateGeometry();
        }
    }
    overlay_->update();
}

BreadcrumbBehavior::Zone BreadcrumbBehavior::zoneAt(QToolButton* segment, const QPoint& local) const {
    if(local.y() < kGroupInset || local.y() >= segment->height() - kGroupInset) return Zone::None;
    if(chevronActive(segment)) {
        const bool rtl = segment->layoutDirection() == Qt::RightToLeft;
        if(rtl ? local.x() < kChevronWidth : local.x() >= segment->width() - kChevronWidth) return Zone::Chevron;
    }
    return Zone::Label;
}

QRect BreadcrumbBehavior::chevronRect(const QRect& bounds, bool rtl) const {
    return QRect(rtl ? bounds.x() : bounds.right() + 1 - kChevronWidth, bounds.y(), kChevronWidth, bounds.height());
}

void BreadcrumbBehavior::paintSegment(QPainter& painter, QToolButton* segment, const QRect& bounds) {
    const bool rtl = segment->layoutDirection() == Qt::RightToLeft;
    const bool painted = chevronPainted(segment);
    const bool split = chevronActive(segment);
    const QRect group(bounds.x(), bounds.y() + kGroupInset, bounds.width(), bounds.height() - 2 * kGroupInset);
    QRect chevronBox = chevronRect(bounds, rtl);
    QRect labelBox = group, chevronGroup = group;
    if(painted && split) {
        const QRect cg = chevronRect(group, rtl);
        chevronGroup = cg;
        labelBox = rtl ? QRect(cg.right() + 1, group.y(), group.width() - cg.width(), group.height()) : QRect(group.x(), group.y(), group.width() - cg.width(), group.height());
    }
    const Wash w = wash();
    const bool open = open_ == segment;
    const bool hotLabel = hot_ == segment && hotZone_ == Zone::Label, hotChev = hot_ == segment && hotZone_ == Zone::Chevron;
    const bool pressLabel = pressed_ == segment && pressedZone_ == Zone::Label, pressChev = pressed_ == segment && pressedZone_ == Zone::Chevron;
    QColor labelFill(Qt::transparent), chevFill(Qt::transparent);   // NB: an invalid QColor reports alpha 255
    if(pressLabel) labelFill = w.pressed; else if(hotLabel) labelFill = w.hover;
    if(pressChev || open) chevFill = w.pressed; else if(hotChev) chevFill = w.hover;
    const bool active = labelFill.alpha() || chevFill.alpha() || open;
    if(active) {
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        const QPainterPath shape = roundedGroup(group, 4);
        painter.setClipPath(shape);
        if(labelFill.alpha()) painter.fillRect(labelBox, labelFill);
        if(chevFill.alpha() && painted && split) painter.fillRect(chevronGroup, chevFill);
        // The outline surrounds the whole group; the half that is filled has no separate edge (f78: +13 up to the border).
        QPainterPath ring = shape;
        ring -= roundedGroup(group.adjusted(1, 1, -1, -1), 3);
        QRegion unfilled(group);
        if(labelFill.alpha()) unfilled -= QRegion(labelBox);
        if(chevFill.alpha() && painted && split) unfilled -= QRegion(chevronGroup);
        painter.setClipRegion(unfilled);
        painter.setClipPath(shape, Qt::IntersectClip);
        painter.fillPath(ring, w.outline);
        painter.restore();
    }
    if(painted) {
        const double angle = turning_ == segment ? angle_ : 0.0;
        paintChevronGlyph(painter, chevronBox, segment->palette().color(QPalette::ButtonText), rtl, angle);
    }
}

void BreadcrumbBehavior::clearHot(QToolButton* segment) {
    if(hot_ == segment) {
        hot_.clear();
        hotZone_ = Zone::None;
        overlay_->update();
    }
    updateBarHot();
}

void BreadcrumbBehavior::pointer(QToolButton* segment, const QPoint& local, const QPoint& global) {
    lastGlobal_ = global;
    if(suppressHover_) {
        // After the flyout closes the hover only returns once the mouse moves (f107-f114: eight frames with the pointer on the chevron).
        if(global == suppressAt_) return;
        suppressHover_ = false;
    }
    const Zone zone = zoneAt(segment, local);
    const auto want = zone == Zone::None ? Qt::IBeamCursor : Qt::ArrowCursor;
    if(segment->cursor().shape() != want) segment->setCursor(want);
    pointerInBar_ = true;
    if(zone == Zone::None) { clearHot(segment); return; }
    if(hot_ != segment || hotZone_ != zone) {
        hot_ = segment;
        hotZone_ = zone;
        overlay_->update();
    }
    updateBarHot();
}

void BreadcrumbBehavior::setBarHot(bool on) {
    if(barHot_ == on) return;
    barHot_ = on;
    bar_->setProperty("explorerBarHot", on);
    bar_->style()->unpolish(bar_);
    bar_->style()->polish(bar_);
    bar_->update();
}

// The old tint (QWidget#explorerAddress:hover) also lit up while the pointer was on a segment; the recording shows a constant bar fill
// there (f1-f340). Over the bar's own surface it stays (NOT MEASURED in the recording).
void BreadcrumbBehavior::updateBarHot() {
    setBarHot(pointerInBar_ && !hot_ && !suppressHover_ && !flyout_);
}

bool BreadcrumbBehavior::eventFilter(QObject* watched, QEvent* event) {
    if(isSegment(watched)) return filterSegment(static_cast<QToolButton*>(watched), event);
    if(auto* edit = qobject_cast<Fm::PathEdit*>(watched)) {
        // Esc cancels the edit and restores the crumbs (like Enter/focus loss do), instead of falling through to the window-wide
        // "clear the search" shortcut. An open completer popup keeps its own Esc.
        const bool popupOpen = edit->completer() && edit->completer()->popup() && edit->completer()->popup()->isVisible();
        if(event->type() == QEvent::ShortcutOverride && !popupOpen) {
            auto* key = static_cast<QKeyEvent*>(event);
            if(key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier) { event->accept(); return true; }
        }
        else if(event->type() == QEvent::KeyPress && !popupOpen) {
            auto* key = static_cast<QKeyEvent*>(event);
            if(key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier) {
                bar_->closeEditor();
                return true;
            }
        }
        return false;
    }
    switch(event->type()) {
    case QEvent::ChildAdded:
        if(watched == bar_) QTimer::singleShot(0, this, [this] { polishEditor(); });
        break;
    case QEvent::Enter:
        pointerInBar_ = true;
        updateBarHot();
        break;
    case QEvent::MouseMove: {
        auto* move = static_cast<QMouseEvent*>(event);
        lastGlobal_ = move->globalPosition().toPoint();
        if(suppressHover_ && lastGlobal_ != suppressAt_) suppressHover_ = false;
        pointerInBar_ = true;
        updateBarHot();
        break;
    }
    case QEvent::Leave:
        if(watched == bar_) {
            pointerInBar_ = false;
            if(hot_) { hot_.clear(); hotZone_ = Zone::None; overlay_->update(); }
            updateBarHot();
        }
        break;
    default:
        break;
    }
    return false;
}

void BreadcrumbBehavior::polishEditor() {
    for(auto* edit : bar_->findChildren<Fm::PathEdit*>(QString(), Qt::FindDirectChildrenOnly)) {
        if(edit->property("explorerEscFilter").toBool()) continue;
        edit->setProperty("explorerEscFilter", true);
        edit->installEventFilter(this);
    }
}

bool BreadcrumbBehavior::filterSegment(QToolButton* segment, QEvent* event) {
    switch(event->type()) {
    case QEvent::Enter: {
        auto* enter = static_cast<QEnterEvent*>(event);
        pointer(segment, enter->position().toPoint(), enter->globalPosition().toPoint());
        return false;
    }
    case QEvent::MouseMove: {
        auto* move = static_cast<QMouseEvent*>(event);
        pointer(segment, move->position().toPoint(), move->globalPosition().toPoint());
        return false;
    }
    case QEvent::Leave:
        clearHot(segment);
        return false;
    case QEvent::MouseButtonPress: {
        auto* press = static_cast<QMouseEvent*>(event);
        if(press->button() != Qt::LeftButton) return false;
        lastGlobal_ = press->globalPosition().toPoint();
        const Zone zone = zoneAt(segment, press->position().toPoint());
        if(zone == Zone::None) {
            // The strip of the bar around the segment box is bar surface: an edit click (I-beam there).
            pressed_.clear();
            pressedZone_ = Zone::None;
            bar_->openEditor();
            return true;
        }
        pressed_ = segment;
        pressedZone_ = zone;
        overlay_->update();
        return zone == Zone::Chevron;   // a chevron press neither navigates nor opens the editor; the flyout waits for the release
    }
    case QEvent::MouseButtonRelease: {
        auto* release = static_cast<QMouseEvent*>(event);
        if(release->button() != Qt::LeftButton) return false;
        lastGlobal_ = release->globalPosition().toPoint();
        if(pressed_ != segment) return false;
        const Zone was = pressedZone_;
        pressed_.clear();
        pressedZone_ = Zone::None;
        overlay_->update();
        if(was != Zone::Chevron) return false;
        if(zoneAt(segment, release->position().toPoint()) == Zone::Chevron) toggleFlyout(segment);
        return true;
    }
    case QEvent::MouseButtonDblClick: {
        auto* click = static_cast<QMouseEvent*>(event);
        return click->button() == Qt::LeftButton && zoneAt(segment, click->position().toPoint()) == Zone::Chevron;
    }
    default:
        return false;
    }
}

void BreadcrumbBehavior::turnChevron(QToolButton* segment, double to, int ms) {
    turn_->stop();
    turning_ = segment;
    turn_->setStartValue(angle_);
    turn_->setEndValue(to);
    turn_->setDuration(ms);
    turn_->setEasingCurve(QEasingCurve::Linear);
    if(ms <= 0 || angle_ == to) {
        angle_ = to;
        if(turning_) turning_->setProperty("explorerChevronAngle", angle_);
        overlay_->update();
        return;
    }
    turn_->start();
}

void BreadcrumbBehavior::toggleFlyout(QToolButton* segment) {
    if(flyout_) {
        closeFlyout();
        return;
    }
    const Fm::FilePath path = segmentPath(segment);
    if(!path.isValid() || !path.isNative()) return;
    const QStringList names = subfolders(path);
    if(names.isEmpty()) return;
    auto* flyout = new CrumbFlyout(bar_->window());
    flyout->setItems(names);
    flyout_ = flyout;
    flyoutPath_ = path;
    open_ = segment;
    hot_.clear();
    hotZone_ = Zone::None;
    connect(flyout, &CrumbFlyout::pointerAt, this, [this](const QPoint& g) { lastGlobal_ = g; });
    connect(flyout, &CrumbFlyout::dismissed, this, &BreadcrumbBehavior::onDismissed);
    connect(flyout, &CrumbFlyout::chosen, this, [this, path](int row) {
        const QStringList items = flyout_ ? flyout_->items() : QStringList();
        if(row < 0 || row >= items.size()) return;
        const Fm::FilePath target = path.child(QFile::encodeName(items[row]).constData());
        // After the popup is gone: the bar rebuilds its crumbs (and its pointer state) for the new path.
        QTimer::singleShot(0, this, [this, target] { bar_->setPath(target); });
    });
    const bool rtl = segment->layoutDirection() == Qt::RightToLeft;
    const QRect box(segment->mapToGlobal(QPoint(rtl ? 0 : segment->width() - kChevronWidth, 0)), QSize(kChevronWidth, segment->height()));
    const int top = bar_->mapToGlobal(QPoint(0, bar_->height())).y() + 1;   // f92: the flyout starts ~1 px under the bar
    const int left = rtl ? box.right() + 1 - flyout->width() : box.left();
    turnChevron(segment, 90.0, 70);
    updateBarHot();
    overlay_->update();
    flyout->openAt(QPoint(left, top), box);
}

void BreadcrumbBehavior::closeFlyout() {
    if(flyout_) flyout_->close();
}

void BreadcrumbBehavior::onDismissed() {
    if(!open_) return;
    QToolButton* segment = open_;
    open_.clear();
    suppressHover_ = true;
    suppressAt_ = lastGlobal_;
    turnChevron(segment, 0.0, 100);   // f255-f258: back to ">" in about three frames
    updateBarHot();
    overlay_->update();
}

}  // namespace PCManFM
