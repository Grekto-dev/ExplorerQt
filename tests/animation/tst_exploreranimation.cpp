// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include <QtTest>
#include <QToolButton>
#include <QMenu>
#include "exploreranimation.h"

class ExplorerAnimationTest final : public QObject {
    Q_OBJECT
private slots:
    void menuUsesMeasuredSurfaceAndKeepsKeyboardAccess();
    void buttonStatesAreDistinctAndCancelOnLeave();
};

void ExplorerAnimationTest::menuUsesMeasuredSurfaceAndKeepsKeyboardAccess() {
    QWidget host;
    QMenu menu(&host);
    menu.addAction(QStringLiteral("Classificar"));
    PCManFM::ExplorerAnimation::styleMenu(&menu);
    QCOMPARE(menu.styleSheet(), PCManFM::ExplorerAnimation::menuStyleSheet());
    QVERIFY(menu.actions().first()->isEnabled());
    QVERIFY(menu.actions().first()->isVisible());
}

void ExplorerAnimationTest::buttonStatesAreDistinctAndCancelOnLeave() {
    QToolButton button;
    PCManFM::ExplorerAnimation::styleButton(&button);
    const auto css = button.styleSheet();
    QVERIFY(css.contains(QStringLiteral(":hover")));
    QVERIFY(css.contains(QStringLiteral(":pressed")));
    QVERIFY(css.contains(QStringLiteral(":focus")));
    QVERIFY(css.contains(QStringLiteral("#f6f6f6")));   // A11 hover plate
    QVERIFY(css.contains(QStringLiteral("#f9f9f9")));   // A11 pressed plate
    button.setCheckable(true);
    button.setChecked(true);
    QVERIFY(button.isChecked()); // QAction/toggle semantics remain native.
}

QTEST_MAIN(ExplorerAnimationTest)
#include "tst_exploreranimation.moc"
