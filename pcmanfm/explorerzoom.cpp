// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerzoom.h"
#include "explorercontent.h"
#include "explorerscroll.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QHeaderView>
#include <QList>
#include <QKeyEvent>
#include <QListView>
#include <QScopeGuard>
#include <QTreeView>
#include <QWheelEvent>
#include <cmath>
#include <iterator>
#include <utility>
#include <libfm-qt6/folderitemdelegate.h>

namespace PCManFM {
namespace ExplorerZoom {

// 16 * 16^(position / 78), rounded up: 16 px at 0, 256 px at 78
int sizeAt(int position) {
    return int(std::ceil(16.0 * std::exp2(4.0 * qBound(0, position, kPositions) / kPositions) - 1e-9));
}

int positionOf(int px) {
    return qBound(0, int(std::floor(kPositions * std::log2(qBound(16, px, 256) / 16.0) / 4.0 + 1e-9)), kPositions);
}

QByteArray modeOfSize(int px) {
    return px >= 256 ? "xl" : px >= 96 ? "l" : px >= 48 ? "m" : "s";
}

int sizeIn(const QByteArray& mode, int px) { return px >= 16 && px <= 256 && modeOfSize(px) == mode ? px : 0; }

// the modes under the smallest icons, from the nearest one down
static const QByteArray kBelow[] = {"list", "details", "tiles", "content"};
static constexpr int kBelowCount = int(std::size(kBelow));

static int belowIndex(const QByteArray& mode) {
    for(int i = 0; i < kBelowCount; ++i) if(mode == kBelow[i]) return i;
    return -1;   // a mode with a size
}

std::optional<Stop> walk(const Stop& from, int steps, const std::function<bool(const QByteArray& mode)>& has) {
    Stop now = from;
    for(int n = qAbs(steps); n > 0; --n) {
        const int below = belowIndex(now.mode);
        if(below < 0 && !(steps < 0 && now.px <= 16)) {
            const int px = sizeAt(positionOf(now.px) + (steps > 0 ? kNotchPositions : -kNotchPositions));
            if(px == now.px) break;
            now = {modeOfSize(px), px};
            continue;
        }
        int i = below;
        do i += steps > 0 ? -1 : 1; while(i >= 0 && i < kBelowCount && !has(kBelow[i]));
        if(i >= kBelowCount) break;
        now = i < 0 ? Stop{modeOfSize(16), 16} : Stop{kBelow[i], 0};
    }
    return now == from ? std::nullopt : std::optional(now);
}

std::optional<Stop> walkNamed(const QByteArray& from, int steps) {
    static const QList<QByteArray> way{"content", "tiles", "details", "list", "s", "m", "l", "xl"};
    const int at = int(way.indexOf(from));
    const int to = at < 0 ? at : qBound(0, at + steps, int(way.size()) - 1);
    return to == at ? std::nullopt : std::optional(Stop{way.at(to), 0});
}

QByteArray layoutOf(const Stop& stop) { return belowIndex(stop.mode) < 0 && stop.px >= kFirstIconsPx ? QByteArray("icons") : stop.mode; }

int Wheel::feed(const QWheelEvent& event) {
    if(event.phase() == Qt::ScrollBegin || event.phase() == Qt::ScrollEnd || event.phase() == Qt::ScrollMomentum) rest_ = 0;
    // Qt turns the wheel sideways while Alt is held; Ctrl + Alt + wheel is Ctrl + wheel on Windows, Ctrl + a sideways wheel is nothing
    const int delta = event.modifiers().testFlag(Qt::AltModifier) && event.angleDelta().y() == 0 ? event.angleDelta().x() : event.angleDelta().y();
    if(delta == 0 || event.phase() == Qt::ScrollEnd || event.phase() == Qt::ScrollMomentum) return 0;
    if((delta > 0) != (rest_ > 0) || !last_.isValid() || last_.elapsed() > kRestMs) rest_ = 0;
    last_.start();
    rest_ += delta;
    if(std::abs(rest_) < kNotch) return 0;
    rest_ = std::abs(delta) < kNotch ? rest_ % kNotch : 0;
    return delta > 0 ? 1 : -1;
}

QImage pictureFor(const QImage& picture, int madeFor, int edge) {
    const int has = qMax(picture.width(), picture.height());
    const int target = has < madeFor - 1 ? qMin(has, edge) : edge;
    return madeFor == edge || target == has ? picture : picture.scaled(target, target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

ListState::ListState(const QAbstractItemView* view) : focused_(view->window()->focusWidget() == view), place_(placeOf(view)) {
    if(const auto* selection = view->selectionModel()) {
        selection_ = selection->selection();
        current_ = selection->currentIndex();
    }
}

ListState::Place ListState::placeOf(const QAbstractItemView* view) {
    Place p;
    const auto* list = qobject_cast<const QListView*>(view);
    if(!list || !list->model() || list->model()->rowCount() == 0) return p;   // Details has one size: nothing to scale
    const auto* delegate = qobject_cast<const Fm::FolderItemDelegate*>(list->itemDelegateForColumn(0));
    if(list->viewMode() == QListView::IconMode && delegate) {
        p.bar = list->verticalScrollBar();
        p.unit = delegate->itemSize().height();
        p.reach = list->viewport()->height() - (list->visualRect(list->model()->index(0, 0)).top() + p.bar->value());
    }
    else {
        p.bar = list->horizontalScrollBar();
        p.unit = p.bar->maximum() + p.bar->pageStep();
        p.reach = list->viewport()->width();
    }
    p.value = p.bar->value();
    return p;
}

void ListState::restore(QAbstractItemView* view, bool sameLayout) const {
    auto* selection = view->selectionModel();
    if(selection && selection->selection() != selection_) {
        // a list selects the name cells, the details view whole rows
        const auto* model = view->model();
        const int last = qobject_cast<const QTreeView*>(view) ? model->columnCount() - 1 : 0;
        QItemSelection rows;
        for(const auto& range : selection_) rows.select(model->index(range.top(), 0), model->index(range.bottom(), last));
        selection->select(rows, QItemSelectionModel::ClearAndSelect);
    }
    if(selection && current_.isValid() && selection->currentIndex() != current_) {
        const QSignalBlocker quiet(selection);   // it is the item it was; told of it, libfm's list scrolls there a moment later (and here the top is shown)
        selection->setCurrentIndex(current_, QItemSelectionModel::NoUpdate);
    }
    if(!explorerReleaseLayout(view) && view->isHidden() && view->parentWidget() && view->parentWidget()->isVisible()) view->show();   // (a new list of Details)
    if(focused_ && view->window()->focusWidget() != view) view->setFocus();
    WheelArea* area = WheelArea::of(view);
    const bool keepsTop = area && area->keepsTop();
    if(area) area->setPlacing(true);
    const auto placed = qScopeGuard([area] { if(area) area->setPlacing(false); });
    view->doItemsLayout();   // now: the bars get the ranges of the new size
    const Place now = placeOf(view);
    if(sameLayout && place_.bar && place_.bar == now.bar && place_.value > 0 && place_.unit > 0) {
        const int reach = keepsTop ? 0 : place_.reach;
        now.bar->setValue(qRound((place_.value + reach) * now.unit / place_.unit - reach));
        return;
    }
    view->verticalScrollBar()->setValue(0);
    view->horizontalScrollBar()->setValue(0);
}

bool wants(const QWheelEvent& event) {
    return event.modifiers().testFlag(Qt::ControlModifier) && event.buttons() == Qt::NoButton;
}

WheelArea::WheelArea(QAbstractItemView* list, std::function<void(int)> turn) : QObject(list), list_(list), turn_(std::move(turn)) {
    setObjectName(QStringLiteral("explorerWheelArea"));
}

namespace {
// Shows every event of the application to `hear` while it lives.
class Ear final : public QObject {
public:
    explicit Ear(std::function<void(QObject*, QEvent*)> hear) : hear_(std::move(hear)) { qApp->installEventFilter(this); }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        hear_(watched, event);
        return false;
    }
private:
    std::function<void(QObject*, QEvent*)> hear_;
};
}   // namespace

WheelArea* WheelArea::of(const QAbstractItemView* list) {
    for(QObject* child : list->children()) if(auto* area = dynamic_cast<WheelArea*>(child)) return area;
    return nullptr;
}

void WheelArea::follow(QScrollBar* bar) {
    connect(bar, &QScrollBar::valueChanged, this, [this, bar, last = bar->value()](int value) mutable {
        const int before = std::exchange(last, value);
        if(placing_ || before > bar->maximum() || before < bar->minimum()) return;   // (the list got shorter: nobody scrolled)
        keepsTop_ = bar->isSliderDown() || value < before;
    });
}

void WheelArea::watch(QAbstractItemView* list, const std::function<void(int)>& turn) {
    WheelArea* area = of(list);
    if(!area) {
        area = new WheelArea(list, turn);
        area->follow(list->verticalScrollBar());
        area->follow(list->horizontalScrollBar());
    }
    QList<QObject*> over{list->viewport(), list->verticalScrollBar(), list->horizontalScrollBar(), list->parentWidget()};
    if(auto* tree = qobject_cast<QTreeView*>(list)) over << tree->header()->viewport();
    for(QObject* widget : std::as_const(over)) if(widget) widget->installEventFilter(area);
}

bool WheelArea::eventFilter(QObject* watched, QEvent* event) {
    if(event->type() != QEvent::Wheel) return QObject::eventFilter(watched, event);
    auto* turned = static_cast<QWheelEvent*>(event);
    if(!wants(*turned)) {
        wheel_.reset();
        return false;
    }
    turned->accept();   // the list does not scroll
    if(auto* scrolling = ExplorerScroll::Area::of(list_)) scrolling->settle();   // the place is counted from where the wheel led
    const int steps = wheel_.feed(*turned);
    if(!wheel_.partial()) release_.reset();
    else if(!release_) {
        release_ = std::make_unique<Ear>([this](QObject*, QEvent* e) {
            if(e->type() == QEvent::KeyRelease && static_cast<QKeyEvent*>(e)->key() == Qt::Key_Control) wheel_.reset();
        });
    }
    const auto* delegate = qobject_cast<Fm::FolderItemDelegate*>(list_->itemDelegateForColumn(0));
    if(steps != 0 && delegate && delegate->hasEditor()) {
        const QPointer<QObject> alive(this);
        const QPointer<const QObject> editing(delegate);
        bool asked = false;
        {
            const Ear boxes([&asked](QObject* shown, QEvent* e) {
                if(e->type() == QEvent::Show && shown->isWidgetType() && static_cast<QWidget*>(shown)->isWindow() && static_cast<QWidget*>(shown)->isModal()) asked = true;
            });
            list_->setFocus();   // saves the name (a box about it may open and be answered in here)
        }
        if(!alive || !editing || asked || delegate->hasEditor()) return true;
    }
    turn_(steps);
    return true;
}

}   // namespace ExplorerZoom
}   // namespace PCManFM
