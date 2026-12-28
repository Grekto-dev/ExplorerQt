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
#include <QTimer>
#include <QToolTip>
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
QList<Area*>& areas() { static QList<Area*> list; return list; }   // every one of the process

int linesOf(const Choice& c) { return qMax(1, c.own() ? c.lines : QApplication::wheelScrollLines()); }   // (Windows: 0 lines is one row, not "off")
bool pageOf(const Choice& c) { return c.own() && c.page; }
}   // namespace

void setChoice(const Choice& choice) {
    if(choice == g_choice) return;
    g_choice = choice;
    for(Area* area : std::as_const(areas())) area->follow();
}
const Choice& choice() { return g_choice; }

namespace {
// The rows (or columns) of an area. A row is named by its first item.
struct Rows {
    const Units& u;
    int from(int y) const {   // the first item that starts at `y` or after; `count` when there is none
        int low = 0, high = u.count;
        while(low < high) {
            const int mid = (low + high) / 2;
            if(u.start(mid) < y) low = mid + 1; else high = mid;
        }
        return low;
    }
    int beyond(int y) const {   // the first item that ends after `y`
        int low = 0, high = u.count;
        while(low < high) {
            const int mid = (low + high) / 2;
            if(u.end(mid) <= y) low = mid + 1; else high = mid;
        }
        return low;
    }
    int of(int item) const { return from(u.start(item)); }
    int after(int row) const { return from(u.start(row) + 1); }
    int before(int row) const { return row <= 0 ? -1 : of(row - 1); }
    int whole(int first, int extent) const {   // how many fit from `first` on
        int n = 0;
        for(int i = first; i < u.count && u.end(i) <= u.start(first) + extent; i = after(i)) ++n;
        return n;
    }
};
}   // namespace

int destination(const Units& u, int value, int extent, int maximum, int notches, const Choice& c) {
    value += u.covered;   // from here on the screen is what is not covered
    extent -= u.covered;
    maximum += u.covered;
    const auto at = [&u](int found) { return found - u.covered; };
    if(u.count <= 0 || notches == 0 || maximum <= u.covered) return at(qBound(0, value, qMax(0, maximum)));
    const Rows rows{u};
    const int first = rows.from(value), whole = rows.whole(first, extent);
    const bool page = pageOf(c);
    const int step = page ? qMax(1, whole) : u.columns ? qAbs(notches) : qMax(1, int(qMin(qint64(linesOf(c)) * qAbs(notches), qint64(whole) - 1)));

    if(notches > 0) {
        if(u.columns || (u.atTop && !page)) {
            int to = first;
            for(int n = 0; n < step && to < u.count; ++n) to = rows.after(to);
            return at(qBound(value, to < u.count ? u.start(to) : maximum, maximum));
        }
        int next = rows.beyond(value + extent);
        if(page) {
            if(next < u.count && u.start(next) <= value) next = rows.after(next);   // (one that is higher than the screen)
            return at(qBound(value, next < u.count ? u.start(next) : maximum, maximum));
        }
        for(int n = 1; n < step && next < u.count; ++n) next = rows.after(next);
        return at(qBound(value, next < u.count ? u.end(next) - extent : maximum, maximum));
    }
    int to = first;
    for(int n = 0; n < step && to > 0; ++n) to = rows.before(to);
    return to <= 0 || u.start(to) <= u.start(0) ? 0 : qBound(0, at(u.start(to)), at(value));
}

Page pageFrom(const Units& u, int item, int value, int extent, int maximum, bool down) {
    const Rows rows{u};
    const int row = rows.of(item), first = qMin(rows.from(value), rows.of(u.count - 1));
    const int step = qMax(1, rows.whole(first, extent) - 1);
    int to = row, goal = value;
    if(down) {
        const int next = rows.beyond(value + extent), last = next > 0 ? rows.of(next - 1) : -1;   // the last whole one
        if(row < last) to = last;
        else {
            for(int n = 0; n < step && rows.after(to) < u.count; ++n) to = rows.after(to);
            if(rows.after(to) >= u.count) goal = maximum;
            else if(!u.columns) goal = u.end(to) - extent;
            else {   // the first column that lets `to` be whole
                int left = to;
                for(int i = rows.before(to); i >= 0 && u.end(to) - u.start(i) <= extent; i = rows.before(i)) left = i;
                goal = u.start(left);
            }
            goal = qBound(value, goal, maximum);
        }
    }
    else if(row > first) to = first;
    else {
        for(int n = 0; n < step && to > 0; ++n) to = rows.before(to);
        goal = to <= 0 ? 0 : qBound(0, u.start(to), value);
    }
    const auto in = [&](int r) { return qMin(r + item - row, rows.after(r) - 1); };   // the same place in the row
    return {in(to), goal};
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

// Measured: 167 ms for a screen of a list (the one thing the wheel glides there), about 260 for a notch on a page. Slow and fast are twice and half that.
int glideMs(const Choice& c, bool page) {
    if(c.own() ? !c.smooth : !page) return 0;
    const int normal = page ? 260 : kListPageMs;
    return !c.own() || c.speed == Choice::kNormal ? normal : c.speed == Choice::kSlow ? 2 * normal : normal / 2;
}

namespace {
// a screen of a list, by a key or the track of the scroll bar: Windows glides there, also with its animations off
int pageMs(const Choice& c) { return c.own() ? glideMs(c) : kListPageMs; }

constexpr int kDetailsInset = 2;   // the plate of a row of Details is 24 px of the 28 (explorerstyle_content.cpp): it is what comes to the edge

// Details: every row is as high as the others, also among 50 000
std::optional<Units> unitsOfTree(const QTreeView* tree, int value) {
    const QModelIndex any = tree->uniformRowHeights() ? tree->indexAt(QPoint(0, 0)) : QModelIndex();   // on the screen: found at once
    const QRect rect = tree->visualRect(any);
    if(!any.isValid() || rect.height() <= 2 * kDetailsInset) return std::nullopt;
    const int pitch = rect.height(), top = value + rect.top() - any.row() * pitch + kDetailsInset;
    return Units{tree->model()->rowCount(tree->rootIndex()), [top, pitch](int i) { return top + i * pitch; },
                 [top, pitch](int i) { return top + (i + 1) * pitch - 2 * kDetailsInset; }};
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
    areas() << this;
    follow();
}

Area::~Area() { areas().removeOne(this); }

// A glide of ours ends here. The views that went by whole rows before the wheel was ours do so again while it is not.
void Area::follow() {
    settle();
    if(auto* view = hooks_.byItem ? qobject_cast<QAbstractItemView*>(area_) : nullptr)
        view->setVerticalScrollMode(g_choice.classic ? QAbstractItemView::ScrollPerItem : QAbstractItemView::ScrollPerPixel);
}

Area* Area::of(const QAbstractScrollArea* area) {
    if(area) for(QObject* child : area->children()) if(auto* found = dynamic_cast<Area*>(child)) return found;
    return nullptr;
}

Area* Area::watch(QAbstractScrollArea* area, Hooks hooks) {
    Area* self = of(area);
    if(!self) {
        self = new Area(area, std::move(hooks));
        for(QScrollBar* bar : {area->verticalScrollBar(), area->horizontalScrollBar()}) {
            connect(bar, &QScrollBar::valueChanged, self, [self, bar](int value) { self->moved(bar, value); });
            connect(bar, &QScrollBar::sliderPressed, self, &Area::stop);
            if(self->hooks_.paging) connect(bar, &QScrollBar::actionTriggered, self, [self, bar](int action) { self->track(bar, action); });
        }
    }
    QList<QObject*> over{area, area->viewport(), area->verticalScrollBar(), area->horizontalScrollBar()};
    if(qobject_cast<Fm::FolderView*>(area->parentWidget())) over << area->parentWidget();   // the margin beside the list
    if(auto* tree = qobject_cast<QTreeView*>(area)) over << tree->header()->viewport();
    for(QObject* widget : std::as_const(over)) widget->installEventFilter(self);
    return self;
}

// (the lists of Qt begin at the right in a mirrored window; the pages of the application lay themselves out)
bool Area::mirrored(const QScrollBar* bar) const {
    return bar->orientation() == Qt::Horizontal && area_->isRightToLeft() && qobject_cast<const QAbstractItemView*>(area_);
}

int Area::valueOf(const QScrollBar* bar) const { return mirrored(bar) ? bar->maximum() - bar->value() : bar->value(); }

void Area::setValueOf(QScrollBar* bar, int value) {
    const QScopedValueRollback<bool> own(setting_, true);
    bar->setValue(mirrored(bar) ? bar->maximum() - value : value);
}

std::optional<Units> Area::unitsFor(Qt::Orientation orientation) const {
    if(hooks_.units) return hooks_.units(orientation);
    if(auto* list = qobject_cast<const QListView*>(area_)) return unitsOfList(list, orientation, valueOf(orientation == Qt::Horizontal ? list->horizontalScrollBar() : list->verticalScrollBar()));
    if(auto* tree = qobject_cast<const QTreeView*>(area_); tree && orientation == Qt::Vertical) return unitsOfTree(tree, valueOf(tree->verticalScrollBar()));
    return std::nullopt;
}

// Whole notches in a list. While it glides they count from where it is going: the same places as with jumps.
void Area::turn(QScrollBar* bar, int notches) {
    const int now = headedFor(bar);
    const Choice& c = choice();
    const auto units = unitsFor(bar->orientation());
    const int ms = paging_ && gliding() && bar_ == bar ? pageMs(c) : glideMs(c);   // a notch during a page goes on gliding, to another place
    go(bar, units ? destination(*units, now, extentOf(bar), bar->maximum(), notches, c) : now + notches * (pageOf(c) ? bar->pageStep() : linesOf(c) * bar->singleStep()), ms);
}

int Area::headedFor(const QScrollBar* bar) const { return gliding() && bar_ == bar ? qMin(qRound(goal_), bar->maximum()) : valueOf(bar); }
int Area::extentOf(const QScrollBar* bar) const { return bar->orientation() == Qt::Horizontal ? area_->viewport()->width() : area_->viewport()->height(); }

// PageDown and PageUp in a list of files. The current item and the selection are where they belong at once; the list comes after them.
bool Area::pageKey(QKeyEvent* key) {
    auto* view = qobject_cast<QAbstractItemView*>(area_);
    const QModelIndex current = view ? view->currentIndex() : QModelIndex();
    if(!current.isValid() || (key->modifiers() & (Qt::AltModifier | Qt::MetaModifier))) return false;
    const auto* list = qobject_cast<const QListView*>(view);
    const bool columns = list && list->flow() == QListView::TopToBottom && list->isWrapping();
    QScrollBar* const bar = columns ? view->horizontalScrollBar() : view->verticalScrollBar();
    const auto units = unitsFor(bar->orientation());
    if(!units) return false;
    const bool down = key->key() == Qt::Key_PageDown;
    const Page page = pageFrom(*units, current.row(), headedFor(bar), extentOf(bar), bar->maximum(), down);
    if(page.item != current.row()) {
        const QModelIndex to = current.sibling(page.item, current.column());
        const auto mode = view->selectionMode();
        const auto rows = view->selectionBehavior() == QAbstractItemView::SelectRows ? QItemSelectionModel::Rows : QItemSelectionModel::NoUpdate;
        const bool several = mode == QAbstractItemView::ExtendedSelection;
        const bool shift = several && key->modifiers().testFlag(Qt::ShiftModifier), alone = several && !shift && key->modifiers().testFlag(Qt::ControlModifier);
        const QModelIndex anchor = anchor_.isValid() ? QModelIndex(anchor_).siblingAtColumn(current.column()) : current;
        const bool scrolls = view->hasAutoScroll();
        view->setAutoScroll(false);
        view->selectionModel()->setCurrentIndex(to, shift || alone || mode == QAbstractItemView::NoSelection ? QItemSelectionModel::NoUpdate : QItemSelectionModel::ClearAndSelect | rows);
        if(shift) {
            view->selectionModel()->select(anchor.row() < to.row() ? QItemSelection(anchor, to) : QItemSelection(to, anchor), QItemSelectionModel::SelectCurrent | rows);
            anchor_ = anchor;
        }
        view->setAutoScroll(scrolls);
        QToolTip::hideText();
    }
    if(hooks_.keyed) hooks_.keyed();
    if(page.value != headedFor(bar)) go(bar, page.value, pageMs(choice()));
    paging_ = gliding();
    if(gliding() && list && list->viewMode() == QListView::ListMode) holdStill();
    return true;
}

// In List and small icons libfm scrolls to a new current item one turn of the event loop later. The list is on its way there: until then the bar tells
// nobody that it moved, and is put back.
void Area::holdStill() {
    if(!held_) {
        held_ = bar_;
        heldValue_ = held_->value();
        held_->blockSignals(true);
    }
    ++holds_;
    QTimer::singleShot(0, this, [this] { if(--holds_ == 0) letGo(); });   // after libfm's, which began before it
}

void Area::letGo() {
    if(!held_) return;
    held_->setValue(heldValue_);
    held_->blockSignals(false);
    held_ = nullptr;
}

// The track of the scroll bar: all the whole rows, the next one at the edge. Qt repeats it while the button is held.
void Area::track(QScrollBar* bar, int action) {
    if(choice().classic) return;   // Qt jumps by a page
    if(action != QAbstractSlider::SliderPageStepAdd && action != QAbstractSlider::SliderPageStepSub) return;
    const auto units = unitsFor(bar->orientation());
    if(!units) return;
    bar->setSliderPosition(bar->value());   // (what Qt documents for changing an action: the bar has not moved yet)
    const bool again = !std::exchange(pressed_, false);
    if(!again) {   // the second page of a held button; Qt would wait 500 ms
        struct Repeat : QAbstractSlider { using QAbstractSlider::setRepeatAction; };
        (bar->*(&Repeat::setRepeatAction))(QAbstractSlider::SliderAction(action), kHoldMs, kRepeatMs);
    }
    if(again && gliding() && bar_ == bar && duration_ - since_.elapsed() > kRepeatMs) return;   // held: one page joins the end of the other
    const bool forward = (action == QAbstractSlider::SliderPageStepAdd) != mirrored(bar);
    go(bar, destination(*units, headedFor(bar), extentOf(bar), bar->maximum(), forward ? 1 : -1, {true, 1, true}), pageMs(choice()));
    paging_ = gliding();
}

// A page: any part of a notch, on top of what is still to come; back from where it is
void Area::push(QScrollBar* bar, int delta) {
    const int extent = area_->viewport()->height();
    const Choice& c = choice();
    const double notch = !c.own() ? kPagePart * extent : c.page ? extent : c.lines * bar->singleStep();
    const double by = -notch * delta / Notches::kNotch;
    const bool going = gliding() && bar_ == bar && (by > 0) == (goal_ > valueOf(bar));
    go(bar, by + (going || (!gliding() && qRound(goal_) == valueOf(bar)) ? goal_ : valueOf(bar)), glideMs(c, true));
}

void Area::go(QScrollBar* bar, double goal, int ms) {
    goal = qBound(0.0, goal, double(bar->maximum()));
    if(ms == 0 || qRound(goal) == valueOf(bar)) {
        stop();
        goal_ = goal;
        moveTo(bar, qRound(goal));
        hoverAgain();
        return;
    }
    if(!gliding() || bar_ != bar) {
        stop();
        if(auto* view = qobject_cast<QAbstractItemView*>(area_); view && view->model())
            reset_ = connect(view->model(), &QAbstractItemModel::modelReset, this, &Area::stop);   // another folder
    }
    bar_ = bar;
    from_ = last_ = valueOf(bar);
    goal_ = goal;
    duration_ = ms;
    since_.start();
    const QScreen* screen = area_->screen();
    if(!frames_.isActive()) frames_.start(qBound(4, qRound(1000.0 / qMax(30.0, screen ? screen->refreshRate() : 60.0)), 33), Qt::PreciseTimer, this);
}

void Area::moveTo(QScrollBar* bar, int value) {
    letGo();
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
    if(held_) return;
    goal_ = qMin(goal_, double(bar_->maximum()));
    const double part = double(since_.elapsed()) / duration_;
    if(part >= 1) { settle(); return; }
    last_ = qRound(from_ + (goal_ - from_) * (hooks_.page ? 1 - (1 - part) * (1 - part) : part));   // the measured shapes
    moveTo(bar_, last_);
}

void Area::settle() {
    if(!gliding()) return;
    QScrollBar* bar = bar_;
    stop();
    if(bar) moveTo(bar, qMin(qRound(goal_), bar->maximum()));
    hoverAgain();
}

// Another thing is under a pointer that did not move. (The lists look again whenever they paint.)
void Area::hoverAgain() {
    QWidget* on = area_->viewport();
    if(qobject_cast<QAbstractItemView*>(area_) || !on->underMouse() || QApplication::mouseButtons() != Qt::NoButton) return;
    const QPoint global = QCursor::pos();
    QMouseEvent still(QEvent::MouseMove, on->mapFromGlobal(global), on->window()->mapFromGlobal(global), global, Qt::NoButton, Qt::NoButton, QApplication::keyboardModifiers());
    QApplication::sendEvent(on, &still);
}

void Area::stop() {
    letGo();
    paging_ = false;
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

void Area::drag(QScrollBar* bar, double px) {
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
        const auto finger = [&](QScrollBar* bar, int px, int part) { if(bar && moves(bar)) drag(bar, exact ? px : part * notchPx(bar) / Notches::kNotch); };
        if(main == across && qAbs(angle.x()) > qAbs(angle.y())) finger(main, pixels.x(), angle.x());
        else {
            if(angle.y() != 0 || pixels.y() != 0) finger(main, pixels.y(), angle.y());
            if(main != across && qAbs(angle.x()) > qAbs(angle.y())) finger(across, pixels.x(), angle.x());
        }
        return true;
    }
    if(angle.y() == 0) return main == across;   // tilted: nothing in a list of columns; elsewhere a list wider than the window goes sideways
    if(main && hooks_.page) push(main, angle.y());
    else if(main) if(const int notches = notches_.feed(angle.y())) turn(main, -notches);
    return true;
}

// What a notch is worth here, for a touchpad that only tells parts of it
double Area::notchPx(const QScrollBar* bar) const {
    if(hooks_.page) return kPagePart * area_->viewport()->height();
    const auto units = unitsFor(bar->orientation());
    const int lines = qMax(1, QApplication::wheelScrollLines());
    if(units) {
        const int first = units->start(0);
        for(int i = 1; i < units->count; ++i) if(const int next = units->start(i); next > first) return double(next - first) * (units->columns ? 1 : lines);
    }
    return double(bar->singleStep()) * lines;
}

// Where a selection with Shift begins: the last item that became the current one without it. Qt has the same, and tells nobody.
void Area::watchAnchor() {
    auto* view = qobject_cast<QAbstractItemView*>(area_);
    if(!view || view->selectionModel() == selection_) return;
    if(selection_) disconnect(selection_, nullptr, this, nullptr);
    selection_ = view->selectionModel();
    anchor_ = view->currentIndex();
    if(selection_) connect(selection_, &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current) {
        if(!QGuiApplication::keyboardModifiers().testFlag(Qt::ShiftModifier)) anchor_ = current;
    });
}

bool Area::eventFilter(QObject* watched, QEvent* event) {
    if(hooks_.paging) watchAnchor();
    switch(event->type()) {
    case QEvent::Wheel: return watched != area_ && !choice().classic && wheel(static_cast<QWheelEvent*>(event));
    case QEvent::Hide: if(watched == area_) settle(); break;
    case QEvent::KeyPress: {
        auto* key = static_cast<QKeyEvent*>(event);
        if(watched != area_ || choice().classic) break;
        if(hooks_.paging && (key->key() == Qt::Key_PageDown || key->key() == Qt::Key_PageUp) && pageKey(key)) {
            key->accept();
            return true;
        }
        settle();                                                    // it starts from where the wheel leads
        break;
    }
    case QEvent::MouseButtonPress:
        pressed_ = true;
        if(qobject_cast<QScrollBar*>(watched)) break;                // (the slider and the arrows stop it by themselves; pages add up)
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
