// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerhoverselect.h"

#include <QAbstractItemView>
#include <QChildEvent>
#include <QCursor>
#include <QScrollBar>
#include <QStyle>
#include <QTimer>
#include <libfm-qt6/folderview.h>

namespace PCManFM {

ExplorerHoverSelect::ExplorerHoverSelect(Fm::FolderView* view) : QObject(view), view_(view), delay_(view->autoSelectionDelay()) {
    view->installEventFilter(this);
    park();
}

void ExplorerHoverSelect::setDelay(int ms) {
    delay_ = ms;
    park();
    if(ms <= 0) view_->setAutoSelectionDelay(0);
}

void ExplorerHoverSelect::park() {
    seen_ = QCursor::pos();
    parked_ = true;
    if(auto* clock = qobject_cast<QTimer*>(clock_.data())) clock->stop();
}

bool ExplorerHoverSelect::eventFilter(QObject* watched, QEvent* event) {
    if(expectClock_ && watched == view_ && event->type() == QEvent::ChildAdded) {
        QObject* child = static_cast<QChildEvent*>(event)->child();   // (a QTimer once it is constructed)
        if(!child->isWidgetType()) {
            clock_ = child;
            child->installEventFilter(this);
            expectClock_ = false;
        }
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

void ExplorerHoverSelect::viewportEvent(QAbstractItemView* list, const QEvent* event) {
    expectClock_ = false;
    if(delay_ <= 0 || !view_->style()->styleHint(QStyle::SH_ItemView_ActivateItemOnSingleClick)) return;
    if(event->type() == QEvent::Wheel) park();
    if(event->type() != QEvent::HoverEnter && event->type() != QEvent::HoverMove) return;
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
    if(moved || (!parked_ && clock_)) {
        view_->setAutoSelectionDelay(delay_);
        expectClock_ = true;
    }
}

}   // namespace PCManFM
