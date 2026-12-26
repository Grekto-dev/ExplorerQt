// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// With "one click opens", libfm selects the item on which the pointer rests (FolderView::onAutoSelectionTimeout). It starts its clock at every hover event,
// also at those Qt sends when the ITEMS move and the pointer does not: a turn of the wheel, another size, mode or window put another item under a still
// pointer, and that item joined the selection (with Ctrl) or replaced it, and went to the Recycle Bin with it.
// Here the clock runs only after the pointer itself has moved, to another place of the screen, since the items moved last.
#ifndef EXPLORERHOVERSELECT_H
#define EXPLORERHOVERSELECT_H

#include <QList>
#include <QObject>
#include <QPersistentModelIndex>
#include <QPoint>
#include <QPointer>
#include <QRect>

class QAbstractItemView;
class QEvent;

namespace Fm {
class FolderView;
}

namespace PCManFM {

class ExplorerHoverSelect final : public QObject {
public:
    explicit ExplorerHoverSelect(Fm::FolderView* view);
    void setDelay(int ms);                    // instead of FolderView::setAutoSelectionDelay(); 0 = resting selects nothing
    void watch(QAbstractItemView* list);      // the list of the view, whenever libfm made another one
    // An event of the viewport, before libfm sees it. True: libfm makes its clock with this event; call handled() when it is done with it.
    bool viewportEvent(QAbstractItemView* list, const QEvent* event);
    void handled();
    void park();                              // the items moved, the wheel turned or a menu closed: the pointer has to move first
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    bool stillThere() const;
    Fm::FolderView* view_;
    QPointer<QAbstractItemView> list_;
    int delay_;
    // libfm's clock: a timer that the view got while libfm handled a hover event, running with our delay. (The view has timers of its own.)
    // Parking stops it and does not take it away (setAutoSelectionDelay(0) deletes it): the selection it makes may scroll the list, which comes back here
    // while libfm is still using the clock.
    QPointer<QObject> clock_;
    bool expectClock_ = false;
    QList<QPointer<QObject>> made_;           // what the view got meanwhile
    QObject* popups_ = nullptr;               // hears of menus that close; only while resting selects
    bool parked_ = true;
    QPoint seen_;                             // where the pointer was
    QPersistentModelIndex under_;             // the item there
    QRect rect_;                              // and its place in the list
};

}   // namespace PCManFM

#endif
