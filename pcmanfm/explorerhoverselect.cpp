// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerhoverselect.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QChildEvent>
#include <QCursor>
#include <QScrollBar>
#include <QStyle>
#include <QTimer>
#include <libfm-qt6/folderview.h>
#include <utility>

namespace PCManFM {

namespace {
class PopupsClosed final : public QObject {
public:
    explicit PopupsClosed(ExplorerHoverSelect* hover) : QObject(hover), hover_(hover) { qApp->installEventFilter(this); }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::Hide && watched->isWidgetType() && static_cast<QWidget*>(watched)->windowType() == Qt::Popup) hover_->park();
        return false;
    }
private:
    ExplorerHoverSelect* hover_;
};
}

ExplorerHoverSelect::ExplorerHoverSelect(Fm::FolderView* view) : QObject(view), view_(view), delay_(view->autoSelectionDelay()) {
    view->installEventFilter(this);
    setDelay(delay_);
}

void ExplorerHoverSelect::setDelay(int ms) {
    delay_ = ms;
    park();
    if(ms <= 0) {
        view_->setAutoSelectionDelay(0);
        delete popups_;
        popups_ = nullptr;
    }
    else if(!popups_) popups_ = new PopupsClosed(this);
}

void ExplorerHoverSelect::park() {
    seen_ = QCursor::pos();
    parked_ = true;
    if(auto* clock = qobject_cast<QTimer*>(clock_.data())) clock->stop();
}

bool ExplorerHoverSelect::eventFilter(QObject* watched, QEvent* event) {
    if(expectClock_ && watched == view_ && event->type() == QEvent::ChildAdded) {
        made_ << static_cast<QChildEvent*>(event)->child();   // (a QTimer once it is constructed)
    }
    else if(watched == clock_ && event->type() == QEvent::Timer && !stillThere()) {
        park();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

// The item the pointer moved to is still where it was
bool ExplorerHoverSelect::stillThere() const {
    return !parked_ && list_ && under_.isValid() && under_.model() == list_->model() && list_->visualRect(under_) == rect_;
}

void ExplorerHoverSelect::watch(QAbstractItemView* list) {
    if(!list || list == list_) return;
    list_ = list;
    for(QScrollBar* bar : {list->verticalScrollBar(), list->horizontalScrollBar()}) connect(bar, &QScrollBar::valueChanged, this, &ExplorerHoverSelect::park);
    park();
}

bool ExplorerHoverSelect::viewportEvent(QAbstractItemView* list, const QEvent* event) {
    if(delay_ <= 0 || !view_->style()->styleHint(QStyle::SH_ItemView_ActivateItemOnSingleClick)) return false;
    if(event->type() == QEvent::Wheel) park();
    if(event->type() != QEvent::HoverEnter && event->type() != QEvent::HoverMove) return false;
    const QPoint now = QCursor::pos();   // (the events Qt makes up when a list appears say -1,-1)
    const bool moved = now != seen_;
    if(moved) {
        seen_ = now;
        under_ = list->indexAt(list->viewport()->mapFromGlobal(now));
        rect_ = list->visualRect(under_);
        parked_ = false;
    }
    // libfm starts its clock with this event, right after: a new one when the pointer moved, none when it did not and none is running
    if(moved || parked_ || !clock_) view_->setAutoSelectionDelay(0);
    if(!moved && (parked_ || !clock_)) return false;
    view_->setAutoSelectionDelay(delay_);
    expectClock_ = !clock_;   // else libfm starts the one it has again
    return expectClock_;
}

void ExplorerHoverSelect::handled() {
    expectClock_ = false;
    for(const auto& child : std::exchange(made_, {})) {
        auto* timer = qobject_cast<QTimer*>(child.data());
        if(!timer || !timer->isActive() || timer->interval() != delay_) continue;
        clock_ = timer;
        timer->installEventFilter(this);
        if(parked_) timer->stop();
        break;
    }
}

}   // namespace PCManFM
