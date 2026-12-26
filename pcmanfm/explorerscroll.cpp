// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerscroll.h"
#include "explorercontent.h"
#include "explorerzoom.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCursor>
#include <QHeaderView>
#include <QInputDevice>
#include <QKeyEvent>
#include <QListView>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollBar>
#include <QTreeView>
#include <QWheelEvent>
#include <algorithm>
#include <climits>
#include <libfm-qt6/folderitemdelegate.h>
#include <libfm-qt6/folderview.h>
#include <memory>
#include <utility>

namespace PCManFM {
namespace ExplorerScroll {

namespace {
Choice g_choice;

int linesOf(const Choice& c) { return qMax(1, c.custom ? c.lines : QApplication::wheelScrollLines()); }   // (Windows: 0 lines is one row, not "off")
bool pageOf(const Choice& c) { return c.custom && c.page; }
}   // namespace

void setChoice(const Choice& choice) { g_choice = choice; }
const Choice& choice() { return g_choice; }

int destination(const Units& u, int value, int extent, int maximum, int notches, const Choice& c) {
    if(u.count <= 0 || notches == 0 || maximum <= 0) return qBound(0, value, qMax(0, maximum));
    // the first item that starts at `y` or after; `count` when there is none
    const auto from = [&u](int y) {
        int low = 0, high = u.count;
        while(low < high) {
            const int mid = (low + high) / 2;
            if(u.start(mid) < y) low = mid + 1; else high = mid;
        }
        return low;
    };
    const auto rowAfter = [&](int item) { return from(u.start(item) + 1); };
    const auto rowBefore = [&](int item) { return item <= 0 ? -1 : from(u.start(item - 1)); };
    const int first = from(value);   // the first one that is whole on the screen
    int whole = 0;                   // how many rows are
    for(int i = first; i < u.count && u.end(i) <= u.start(first) + extent; i = rowAfter(i)) ++whole;
    const bool page = pageOf(c);
    const int step = page ? qMax(1, whole) : u.columns ? qAbs(notches) : qMax(1, int(qMin(qint64(linesOf(c)) * qAbs(notches), qint64(whole) - 1)));

    if(notches > 0) {
        if(u.columns) {
            int to = first;
            for(int n = 0; n < step && to < u.count; ++n) to = rowAfter(to);
            return qBound(value, to < u.count ? u.start(to) : maximum, maximum);
        }
        int next = 0, last = u.count;   // the first item that does not end on the screen
        while(next < last) {
            const int mid = (next + last) / 2;
            if(u.end(mid) <= value + extent) next = mid + 1; else last = mid;
        }
        if(page) {
            if(next < u.count && u.start(next) <= value) next = rowAfter(next);   // (one that is higher than the screen)
            return qBound(value, next < u.count ? u.start(next) : maximum, maximum);
        }
        for(int n = 1; n < step && next < u.count; ++n) next = rowAfter(next);
        return qBound(value, next < u.count ? u.end(next) - extent : maximum, maximum);
    }
    int to = first;
    for(int n = 0; n < step && to > 0; ++n) to = rowBefore(to);
    return to <= 0 || u.start(to) <= u.start(0) ? 0 : qBound(0, u.start(to), value);
}

int Notches::feed(int delta) {
    if(delta == 0) return 0;
    if((delta > 0) != (sum_ > 0)) sum_ = 0;
    sum_ += delta;
    const int whole = sum_ / kNotch;
    if(whole != 0) sum_ = 0;
    return whole;
}

bool fromTouchpad(const QWheelEvent& event) {
    if(event.phase() != Qt::NoScrollPhase) return true;
    const auto* device = event.device();
    if(!device) return false;
    if(device->type() == QInputDevice::DeviceType::TouchPad) return true;
    const QString name = device->name();
    return name.contains(QLatin1String("touchpad"), Qt::CaseInsensitive) || name.contains(QLatin1String("trackpad"), Qt::CaseInsensitive);
}

int glideMs(const Choice& c) {
    if(!c.custom || !c.smooth) return 0;
    return c.speed == Choice::kSlow ? 333 : c.speed == Choice::kFast ? 83 : 167;   // 167: a page on Windows, the one thing the wheel glides there
}

namespace {
constexpr int kDetailsInset = 2;   // the plate of a row of Details is 24 px of the 28 (explorerstyle_content.cpp): it is what comes to the edge

// Rows of a tree whose rows differ (the navigation pane): the visible ones, top to bottom
std::optional<Units> unitsOfTree(const QTreeView* tree, int value) {
    const auto* model = tree->model();
    if(!model || model->rowCount(tree->rootIndex()) == 0) return std::nullopt;
    if(tree->uniformRowHeights()) {
        const QModelIndex any = tree->indexAt(QPoint(0, 0));   // on the screen: found at once, also among 50 000
        const QRect rect = tree->visualRect(any);
        if(!any.isValid() || rect.height() <= 2 * kDetailsInset) return std::nullopt;
        const int pitch = rect.height(), top = value + rect.top() - any.row() * pitch + kDetailsInset;
        return Units{model->rowCount(tree->rootIndex()), [top, pitch](int i) { return top + i * pitch; },
                     [top, pitch](int i) { return top + (i + 1) * pitch - 2 * kDetailsInset; }};
    }
    auto rows = std::make_shared<QList<QPair<int, int>>>();
    for(QModelIndex i = model->index(0, 0, tree->rootIndex()); i.isValid(); i = tree->indexBelow(i)) {
        const QRect rect = tree->visualRect(i);
        if(rect.height() > 0) rows->append({value + rect.top(), value + rect.top() + rect.height()});
    }
    return Units{int(rows->size()), [rows](int i) { return rows->at(i).first; }, [rows](int i) { return rows->at(i).second; }};
}

std::optional<Units> unitsOfList(const QListView* list, Qt::Orientation orientation, int value) {
    const auto* model = list->model();
    if(!model || model->rowCount(list->rootIndex()) == 0) return std::nullopt;
    const bool columns = orientation == Qt::Horizontal;
    const bool mirrored = columns && list->isRightToLeft();
    const int width = list->viewport()->width();
    const auto rectOf = [list, model](int i) { return list->visualRect(model->index(i, list->modelColumn(), list->rootIndex())); };
    // (an item that is not laid out yet has no rectangle: it comes after everything that is)
    return Units{model->rowCount(list->rootIndex()),
                 [=](int i) { const QRect r = rectOf(i); return r.isEmpty() ? INT_MAX / 2 : value + (!columns ? r.top() : mirrored ? width - r.right() - 1 : r.left()); },
                 [=](int i) { const QRect r = rectOf(i); return r.isEmpty() ? INT_MAX / 2 : value + (!columns ? r.bottom() + 1 : mirrored ? width - r.left() : r.right() + 1); },
                 columns};
}
}   // namespace

Area::Area(QAbstractScrollArea* area, Hooks hooks) : QObject(area), area_(area), hooks_(std::move(hooks)) {
    setObjectName(QStringLiteral("explorerScrollArea"));
}

Area* Area::of(const QAbstractScrollArea* area) {
    if(area) for(QObject* child : area->children()) if(auto* found = dynamic_cast<Area*>(child)) return found;
    return nullptr;
}

Area* Area::watch(QAbstractScrollArea* area, Hooks hooks) {
    Area* self = of(area);
    if(!self) {
        self = new Area(area, std::move(hooks));
        for(QScrollBar* bar : {area->verticalScrollBar(), area->horizontalScrollBar()})
            connect(bar, &QScrollBar::valueChanged, self, [self, bar](int value) { self->moved(bar, value); });
    }
    QList<QObject*> over{area, area->viewport(), area->verticalScrollBar(), area->horizontalScrollBar()};
    if(qobject_cast<Fm::FolderView*>(area->parentWidget())) over << area->parentWidget();   // the margin beside the list
    if(auto* tree = qobject_cast<QTreeView*>(area)) over << tree->header()->viewport();
    for(QObject* widget : std::as_const(over)) widget->installEventFilter(self);
    return self;
}

int Area::valueOf(const QScrollBar* bar) const {
    return bar->orientation() == Qt::Horizontal && area_->isRightToLeft() ? bar->maximum() - bar->value() : bar->value();
}

void Area::setValueOf(QScrollBar* bar, int value) {
    const QScopedValueRollback<bool> own(setting_, true);
    bar->setValue(bar->orientation() == Qt::Horizontal && area_->isRightToLeft() ? bar->maximum() - value : value);
}

std::optional<Units> Area::unitsFor(Qt::Orientation orientation) const {
    if(hooks_.units) return hooks_.units(orientation);
    if(auto* list = qobject_cast<const QListView*>(area_)) return unitsOfList(list, orientation, valueOf(orientation == Qt::Horizontal ? list->horizontalScrollBar() : list->verticalScrollBar()));
    if(auto* tree = qobject_cast<const QTreeView*>(area_); tree && orientation == Qt::Vertical) return unitsOfTree(tree, valueOf(tree->verticalScrollBar()));
    return std::nullopt;
}

void Area::turn(QScrollBar* bar, int notches) {
    const bool going = gliding() && bar_ == bar;
    const int now = going ? qMin(to_, bar->maximum()) : valueOf(bar);
    const int extent = bar->orientation() == Qt::Horizontal ? area_->viewport()->width() : area_->viewport()->height();
    const Choice& c = choice();
    const auto units = unitsFor(bar->orientation());
    const int to = units ? destination(*units, now, extent, bar->maximum(), notches, c)
                         : qBound(0, now + notches * (pageOf(c) ? extent : linesOf(c) * bar->singleStep()), bar->maximum());
    const int ms = glideMs(c);
    if(ms == 0) { stop(); moveTo(bar, to); return; }
    if(to == valueOf(bar)) { stop(); return; }
    if(!going) {
        stop();
        if(auto* view = qobject_cast<QAbstractItemView*>(area_); view && view->model())
            reset_ = connect(view->model(), &QAbstractItemModel::modelReset, this, &Area::stop);   // another folder
    }
    bar_ = bar;
    from_ = last_ = valueOf(bar);
    to_ = to;
    duration_ = ms;
    since_.start();
    const QScreen* screen = area_->screen();
    if(!frames_.isActive()) frames_.start(qBound(4, qRound(1000.0 / qMax(30.0, screen ? screen->refreshRate() : 60.0)), 33), Qt::PreciseTimer, this);
}

void Area::moveTo(QScrollBar* bar, int value) {
    if(value == valueOf(bar)) return;
    setValueOf(bar, value);
    // a selection rectangle being drawn goes on under the pointer, which did not move
    auto* view = qobject_cast<QAbstractItemView*>(area_);
    if(!banding_ || !view || !(QApplication::mouseButtons() & Qt::LeftButton)) return;
    const QPoint global = QCursor::pos();
    QWidget* on = view->viewport();
    QMouseEvent still(QEvent::MouseMove, on->mapFromGlobal(global), on->window()->mapFromGlobal(global), global, Qt::NoButton, Qt::LeftButton, QApplication::keyboardModifiers());
    QApplication::sendEvent(on, &still);
}

// Where the glide is by the clock: a slow machine shows fewer places on the way, and arrives in time
void Area::timerEvent(QTimerEvent* event) {
    if(event->timerId() != frames_.timerId()) { QObject::timerEvent(event); return; }
    if(!bar_) { stop(); return; }
    to_ = qMin(to_, bar_->maximum());
    const double part = double(since_.elapsed()) / duration_;
    if(part >= 1) { settle(); return; }
    last_ = qRound(from_ + (to_ - from_) * part);   // straight, as measured
    moveTo(bar_, last_);
}

void Area::settle() {
    if(!gliding()) return;
    QScrollBar* bar = bar_;
    stop();
    if(bar) moveTo(bar, qMin(to_, bar->maximum()));
}

void Area::stop() {
    frames_.stop();
    bar_ = nullptr;
    disconnect(reset_);
}

// The bar moved, and not by the wheel: the keyboard, a drag of the bar, the program. A list that got shorter only takes the end nearer.
void Area::moved(QScrollBar* bar, int) {
    if(setting_ || bar != bar_) return;
    if(last_ > bar->maximum() && valueOf(bar) == bar->maximum()) { last_ = bar->maximum(); return; }
    stop();
}

void Area::follow(QScrollBar* bar, double px) {
    stop();
    finger_ += px;
    const int whole = int(finger_);
    finger_ -= whole;
    moveTo(bar, qBound(0, valueOf(bar) - whole, bar->maximum()));
}

bool Area::wheel(QWheelEvent* event) {
    if(ExplorerZoom::wants(*event)) return false;   // a change of size
    event->accept();
    if(hooks_.turned) hooks_.turned();
    if(auto* view = qobject_cast<QAbstractItemView*>(area_)) {
        const auto* delegate = qobject_cast<Fm::FolderItemDelegate*>(view->itemDelegateForColumn(0));
        if(delegate && delegate->hasEditor()) return true;   // a name is being edited: the list stays, as it did
    }
    const auto moves = [](const QScrollBar* bar) { return bar->maximum() > bar->minimum(); };
    QScrollBar* const down = area_->verticalScrollBar();
    QScrollBar* const across = area_->horizontalScrollBar();
    QScrollBar* const main = moves(down) ? down : moves(across) && unitsFor(Qt::Horizontal) ? across : nullptr;
    // Qt turns the wheel sideways while Alt is held; on Windows Alt changes nothing, nor does Shift
    const bool turned = event->modifiers().testFlag(Qt::AltModifier) && event->angleDelta().y() == 0;
    const QPoint angle = turned ? event->angleDelta().transposed() : event->angleDelta();
    if(fromTouchpad(*event)) {
        const QPoint pixels = turned ? event->pixelDelta().transposed() : event->pixelDelta();
        // (X11 has no unit for it: "driver specific and unreliable". There 120 of the angle are a notch.)
        const bool exact = !pixels.isNull() && QGuiApplication::platformName() != QLatin1String("xcb");
        const auto go = [&](QScrollBar* bar, int px, int part) { if(bar && moves(bar)) follow(bar, exact ? px : part * notchPx(bar) / Notches::kNotch); };
        if(main == across && qAbs(angle.x()) > qAbs(angle.y())) go(main, pixels.x(), angle.x());
        else {
            if(angle.y() != 0 || pixels.y() != 0) go(main, pixels.y(), angle.y());
            if(main != across && qAbs(angle.x()) > qAbs(angle.y())) go(across, pixels.x(), angle.x());
        }
        return true;
    }
    if(angle.y() == 0) return main == across;   // tilted: nothing in a list of columns; elsewhere a list wider than the window goes sideways
    if(main) if(const int notches = notches_.feed(angle.y())) turn(main, -notches);
    return true;
}

// What a notch is worth here, for a touchpad that only tells parts of it
double Area::notchPx(const QScrollBar* bar) const {
    const auto units = unitsFor(bar->orientation());
    const int lines = qMax(1, QApplication::wheelScrollLines());
    if(units) {
        const int first = units->start(0);
        for(int i = 1; i < units->count; ++i) if(const int next = units->start(i); next > first) return double(next - first) * (units->columns ? 1 : lines);
    }
    return double(bar->singleStep()) * lines;
}

bool Area::eventFilter(QObject* watched, QEvent* event) {
    switch(event->type()) {
    case QEvent::Wheel: return watched != area_ && wheel(static_cast<QWheelEvent*>(event));
    case QEvent::Hide: if(watched == area_) settle(); break;
    case QEvent::KeyPress: if(watched == area_) settle(); break;     // it starts from where the wheel leads
    case QEvent::MouseButtonPress:
        stop();                                                      // what is under the pointer now is what is meant
        if(watched == area_->viewport()) {
            auto* view = qobject_cast<QAbstractItemView*>(area_);
            banding_ = view && !explorerItemAt(view, static_cast<QMouseEvent*>(event)->position().toPoint()).isValid();
        }
        break;
    default: break;
    }
    return false;
}

}   // namespace ExplorerScroll
}   // namespace PCManFM
