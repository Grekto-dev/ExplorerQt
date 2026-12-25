// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerpopupwindow.h"
#include <QApplication>
#include <QEvent>
#include <QPointer>
#include <QWidget>
#include <QWindow>

namespace PCManFM {
namespace ExplorerPopupWindow {
namespace {

// An application filter runs before the popup's own ones: the classic submenu placement already sees the whole box.
class ShowFilter final : public QObject {
public:
    explicit ShowFilter(QObject* parent) : QObject(parent) {}
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        // Sent by QWidget before the native window is mapped. WA_Moved: the popup was given a position (QMenu::popup, tool tips).
        if(event->type() == QEvent::Show && watched->isWidgetType()) {
            auto* w = static_cast<QWidget*>(watched);
            if(w->isWindow() && (w->windowType() == Qt::Popup || w->windowType() == Qt::ToolTip) && w->testAttribute(Qt::WA_Moved))
                place(w, w->geometry());
        }
        return false;
    }
};

}   // namespace

void install() {
    static QPointer<ShowFilter> filter;
    if(filter || !qApp) return;
    filter = new ShowFilter(qApp);
    qApp->installEventFilter(filter);
}

void place(QWidget* popup, const QRect& geometry) {
    if(!popup) return;
    const QRect want = geometry;   // a copy: the caller may have passed the widget's own rectangle, which the next line can change
    if(QWindow* window = popup->windowHandle()) window->setGeometry(want);
    if(popup->geometry() != want) popup->setGeometry(want);
}

}   // namespace ExplorerPopupWindow
}   // namespace PCManFM
