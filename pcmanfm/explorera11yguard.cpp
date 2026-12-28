// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorera11yguard.h"

#include <QAccessible>
#include <QApplication>
#include <QDBusVirtualObject>
#include <QEvent>
#include <QTreeView>

namespace {

struct OpenTreeView : QTreeView {
    using QTreeView::executeDelayedItemsLayout;   // protected in Qt: a no-op unless a layout is owed
};

class Guard final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::MetaCall && QAccessible::isActive() && qobject_cast<QDBusVirtualObject*>(watched)) {
            const QWidgetList widgets = QApplication::allWidgets();
            for(QWidget* widget : widgets) {
                if(auto* tree = qobject_cast<QTreeView*>(widget)) (tree->*&OpenTreeView::executeDelayedItemsLayout)();
            }
        }
        return false;
    }
};

}  // namespace

void explorerInstallAccessibilityGuard(QCoreApplication* app) {
    app->installEventFilter(new Guard(app));
}
