// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Popup fades with the animations FORCED on (EXPLORER_ANIMATIONS=1, offscreen): the animation clock is driven by hand
// (QVariantAnimation::setCurrentTime), so the opacity read back is deterministic.
#include "application.h"
#include "exploreranimation.h"
#include "exploreranimationpolicy.h"
#include "explorercontextmenu.h"
#include "explorerpopupmotion.h"
#include <QAbstractAnimation>
#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QToolTip>
#include <QVariantAnimation>
#include <QWidget>
#include <QtTest>
#include <ctime>

using namespace PCManFM;
namespace P = ExplorerAnimationPolicy;

namespace {
int liveAnimations() {
    int n = 0;
    for(QWidget* top : QApplication::topLevelWidgets()) {
        n += top->findChildren<QAbstractAnimation*>().size();
    }
    return n + qApp->findChildren<QAbstractAnimation*>().size();
}
QList<QWidget*> ghosts() {
    QList<QWidget*> out;
    for(QWidget* top : QApplication::topLevelWidgets())
        if(top->objectName() == QLatin1String("explorerPopupGhost") && top->isVisible()) out << top;
    return out;
}
QVariantAnimation* fadeOf(QObject* popup, const char* name = "explorerPopupFade") {
    return popup->findChild<QVariantAnimation*>(QString::fromLatin1(name), Qt::FindDirectChildrenOnly);
}
double cpuMs() {
    timespec ts{};
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}
struct Menu {
    QMenu menu;
    QAction* a;
    QAction* b;
    int aHits = 0, bHits = 0;
    explicit Menu(bool command = false) {
        a = menu.addAction(QStringLiteral("Alpha"));
        b = menu.addAction(QStringLiteral("Beta"));
        QObject::connect(a, &QAction::triggered, [this] { ++aHits; });
        QObject::connect(b, &QAction::triggered, [this] { ++bHits; });
        if(command) ExplorerAnimation::styleCommandMenu(&menu);
        else ExplorerAnimation::styleMenu(&menu);
    }
};
}   // namespace

class TestPopupAnim : public QObject {
    Q_OBJECT
    QWidget* window_ = nullptr;

    // Steps the opening fade in 5 ms ticks: the opacity grows monotonically from ~0 to 1 along the policy's ease-out.
    void checkFadeIn(QWidget* popup, int expectedMs) {
        QVariantAnimation* fade = fadeOf(popup);
        QVERIFY2(fade, "no opening fade on the popup");
        QCOMPARE(fade->duration(), expectedMs);
        QVERIFY2(popup->windowOpacity() < 0.05, qPrintable(QStringLiteral("opacity %1 at show").arg(popup->windowOpacity())));
        fade->pause();
        double last = -1;
        for(int t = 0; t <= expectedMs; t += 5) {
            fade->setCurrentTime(t);
            const double o = popup->windowOpacity();
            QVERIFY2(o >= last - 1e-9, qPrintable(QStringLiteral("opacity fell at %1 ms: %2 -> %3").arg(t).arg(last).arg(o)));
            QVERIFY2(qAbs(o - P::easeOut(double(t) / expectedMs)) < 0.02, qPrintable(QStringLiteral("t %1: %2 vs %3").arg(t).arg(o).arg(P::easeOut(double(t) / expectedMs))));
            last = o;
        }
        fade->setCurrentTime(expectedMs);
        QTRY_COMPARE(popup->windowOpacity(), 1.0);
        QTRY_VERIFY(!fadeOf(popup));
    }

private Q_SLOTS:
    void initTestCase() {
        qputenv("EXPLORER_ANIMATIONS", "1");
        qputenv("EXPLORER_CTXMENU_FORCE_COMPOSITING", "1");   // the classic menu gets its shadow window (the fade's companion)
        QApplication::setStyle(new ProxyStyle());
        window_ = new QWidget;
        window_->setGeometry(0, 0, 600, 500);
        window_->show();
        QVERIFY(QTest::qWaitForWindowExposed(window_));
    }
    void cleanupTestCase() { delete window_; }
    void init() { qputenv("EXPLORER_ANIMATIONS", "1"); }
    void cleanup() {
        QTRY_VERIFY(ghosts().isEmpty() || (QTest::qWait(400), ghosts().isEmpty()));
        QTRY_COMPARE(liveAnimations(), 0);
    }

    void contextMenuFadesInOverTheMeasuredTime() {
        Menu m;
        m.menu.popup(QPoint(100, 100));
        QVERIFY(m.menu.isVisible());
        checkFadeIn(&m.menu, P::motionFor(P::Kind::ContextMenu).openMs);
        m.menu.hide();
    }

    void escClosesAContextMenuAtOnceEvenMidFade() {
        Menu m;
        m.menu.popup(QPoint(100, 100));
        QVariantAnimation* fade = fadeOf(&m.menu);
        QVERIFY(fade);
        fade->setCurrentTime(40);
        QTest::keyClick(&m.menu, Qt::Key_Escape);
        QVERIFY(!m.menu.isVisible());
        QVERIFY2(ghosts().isEmpty(), "a context menu must not fade out (Windows: gone in one frame)");
        QVERIFY2(!fadeOf(&m.menu), "the opening fade survived the close");
        QCOMPARE(liveAnimations(), 0);
    }

    void keyboardWorksDuringTheFade() {
        Menu m;
        m.menu.popup(QPoint(100, 100));
        QVERIFY(fadeOf(&m.menu));
        fadeOf(&m.menu)->setCurrentTime(30);
        QVERIFY(m.menu.windowOpacity() < 0.9);
        QTest::keyClick(&m.menu, Qt::Key_Down);
        QTest::keyClick(&m.menu, Qt::Key_Down);
        QCOMPARE(m.menu.activeAction(), m.b);
        QTest::keyClick(&m.menu, Qt::Key_Return);
        QCOMPARE(m.bHits, 1);
        QVERIFY(!m.menu.isVisible());
    }

    void commandMenuFadesOutWithoutDelayingTheActionOrSwallowingClicks() {
        Menu m(true);
        m.menu.popup(window_->mapToGlobal(QPoint(50, 50)));
        checkFadeIn(&m.menu, P::motionFor(P::Kind::CommandMenu).openMs);
        const QRect where = m.menu.geometry();
        QTest::keyClick(&m.menu, Qt::Key_Down);
        QTest::keyClick(&m.menu, Qt::Key_Return);
        QCOMPARE(m.aHits, 1);                 // ran synchronously, before any fade frame
        QVERIFY(!m.menu.isVisible());         // the menu itself is gone at once
        const QList<QWidget*> g = ghosts();
        QCOMPARE(g.size(), 1);
        QWidget* ghost = g.front();
        QCOMPARE(ghost->geometry(), where);
        QVERIFY(ghost->testAttribute(Qt::WA_TransparentForMouseEvents));
        QVERIFY(ghost->windowFlags().testFlag(Qt::WindowTransparentForInput));
        QCOMPARE(ghost->windowType(), Qt::ToolTip);   // an override-redirect picture, never a Qt::Popup (no grab of pointer/keyboard)
        QVERIFY(QApplication::activePopupWidget() == nullptr);   // no grab left: the next click and the keys go to the window
        QWidget* below = QApplication::widgetAt(where.center());
        QVERIFY2(below != ghost, "the fading picture takes the pointer");
        // The picture is the menu's last frame (not an empty window).
        const QImage picture = ghost->grab().toImage();
        QVERIFY(!picture.isNull() && picture.pixelColor(picture.width() / 2, picture.height() / 2).alpha() > 0);
        QVariantAnimation* out = fadeOf(ghost, "explorerPopupFadeOut");
        QVERIFY(out);
        QCOMPARE(out->duration(), P::motionFor(P::Kind::CommandMenu).closeMs);
        out->pause();
        double last = 2;
        for(int t = 0; t <= out->duration(); t += 10) {
            out->setCurrentTime(t);
            QVERIFY(ghost->windowOpacity() <= last + 1e-9);
            last = ghost->windowOpacity();
        }
        QVERIFY(last < 0.01);
        out->setCurrentTime(out->duration());
        QTRY_VERIFY(ghosts().isEmpty());
    }

    void reopeningDuringTheExitFadeContinuesWithoutAFlash() {
        Menu m(true);
        m.menu.popup(QPoint(80, 80));
        fadeOf(&m.menu)->setCurrentTime(1000);
        QTRY_COMPARE(m.menu.windowOpacity(), 1.0);
        QTest::keyClick(&m.menu, Qt::Key_Escape);
        QCOMPARE(ghosts().size(), 1);
        QWidget* ghost = ghosts().front();
        QVariantAnimation* out = fadeOf(ghost, "explorerPopupFadeOut");
        out->pause();
        out->setCurrentTime(out->duration() / 4);
        const double onScreen = ghost->windowOpacity();
        QVERIFY(onScreen > 0.2 && onScreen < 0.9);
        m.menu.popup(QPoint(80, 80));
        QVERIFY(ghosts().isEmpty());
        QVERIFY2(qAbs(m.menu.windowOpacity() - onScreen) < 0.02, qPrintable(QStringLiteral("re-opened at %1 while %2 was on screen").arg(m.menu.windowOpacity()).arg(onScreen)));
        QVERIFY(fadeOf(&m.menu));
        m.menu.hide();
    }

    void submenuFadesAsASubmenuAfterTheMeasuredDelay() {
        Menu m;
        QMenu* sub = m.menu.addMenu(QStringLiteral("More"));
        sub->addAction(QStringLiteral("Inner"));
        ExplorerAnimation::styleMenu(sub);
        QCOMPARE(m.menu.style()->styleHint(QStyle::SH_Menu_SubMenuPopupDelay, nullptr, &m.menu), P::kSubmenuDelayMs);
        m.menu.popup(QPoint(100, 100));
        fadeOf(&m.menu)->setCurrentTime(1000);
        sub->popup(m.menu.mapToGlobal(m.menu.actionGeometry(sub->menuAction()).topRight()));
        QVERIFY(sub->isVisible());
        checkFadeIn(sub, P::motionFor(P::Kind::Submenu).openMs);
        QTest::keyClick(sub, Qt::Key_Escape);
        QVERIFY(!sub->isVisible());
        QVERIFY(ghosts().isEmpty());
        m.menu.hide();
        // The classic menus (own MnemonicStyle) and the modern list menus wait the same 400 ms.
        QMenu classic;
        classic.addMenu(QStringLiteral("Sub"))->addAction(QStringLiteral("x"));
        ExplorerContextMenu::applyClassicStyle(&classic);
        QCOMPARE(classic.style()->styleHint(QStyle::SH_Menu_SubMenuPopupDelay, nullptr, &classic), P::kSubmenuDelayMs);
    }

    void classicMenuShadowFadesWithTheMenu() {
        QMenu classic;
        classic.addAction(QStringLiteral("One"));
        classic.addAction(QStringLiteral("Two"));
        ExplorerContextMenu::applyClassicStyle(&classic);
        classic.popup(QPoint(120, 120));
        QWidget* shadow = nullptr;
        for(QWidget* top : QApplication::topLevelWidgets()) if(top->objectName() == QLatin1String("explorerMenuShadow") && top->isVisible()) shadow = top;
        QVERIFY(shadow);
        QVariantAnimation* fade = fadeOf(&classic);
        QVERIFY(fade);
        fade->pause();
        fade->setCurrentTime(50);
        QCOMPARE(shadow->windowOpacity(), classic.windowOpacity());
        QVERIFY(classic.windowOpacity() > 0.1 && classic.windowOpacity() < 1.0);
        fade->setCurrentTime(fade->duration());
        QTRY_COMPARE(shadow->windowOpacity(), 1.0);
        classic.hide();
    }

    void toolTipFadesIn() {
        QToolTip::showText(window_->mapToGlobal(QPoint(30, 30)), QStringLiteral("tip"), window_);
        QWidget* tip = nullptr;
        QTRY_VERIFY((tip = [] { for(QWidget* top : QApplication::topLevelWidgets()) if(top->inherits("QTipLabel") && top->isVisible()) return top; return (QWidget*)nullptr; }()));
        checkFadeIn(tip, P::motionFor(P::Kind::ToolTip).openMs);
        QToolTip::hideText();
        QTRY_VERIFY(!tip->isVisible());
    }

    void offOrNoCompositorShowsAtOnce() {
        for(const char* value : {"0", ""}) {   // forced off; and offscreen without the override (no compositor, not xcb)
            if(*value) qputenv("EXPLORER_ANIMATIONS", value); else qunsetenv("EXPLORER_ANIMATIONS");
            QVERIFY(!ExplorerPopupMotion::enabled());
            Menu m(true);
            m.menu.setWindowOpacity(0.3);   // a leftover value from an earlier fade
            m.menu.popup(QPoint(100, 100));
            QCOMPARE(m.menu.windowOpacity(), 1.0);
            QVERIFY(!fadeOf(&m.menu));
            QTest::keyClick(&m.menu, Qt::Key_Escape);
            QVERIFY(ghosts().isEmpty());
            QCOMPARE(liveAnimations(), 0);
        }
    }

    void pixelsOfTheOpenMenuAreUnchangedAfterTheFade() {
        QImage with, without;
        for(const char* value : {"1", "0"}) {
            qputenv("EXPLORER_ANIMATIONS", value);
            Menu m(true);
            m.menu.popup(QPoint(100, 100));
            if(QVariantAnimation* f = fadeOf(&m.menu)) f->setCurrentTime(f->duration());
            QTRY_COMPARE(m.menu.windowOpacity(), 1.0);
            (*value == '1' ? with : without) = m.menu.grab().toImage();
            m.menu.hide();
        }
        QCOMPARE(with, without);
    }

    // Real X server (private Xephyr, QT_QPA_PLATFORM=xcb), the decision NOT forced: an outside sampler reads _NET_WM_WINDOW_OPACITY of the
    // popup while it opens. POPUPANIM_XPROBE=1 to run; prints the decision so the sampler log can be matched.
    void xcbProbe() {
        if(qEnvironmentVariableIntValue("POPUPANIM_XPROBE") != 1) QSKIP("POPUPANIM_XPROBE=1 to run");
        qunsetenv("EXPLORER_ANIMATIONS");
        QTest::qWait(500);   // the XFixes selection event of a compositor that started just before
        qInfo("XPROBE platform=%s enabled=%d", qPrintable(QGuiApplication::platformName()), int(ExplorerPopupMotion::enabled(window_)));
        for(int round = 0; round < 3; ++round) {
            QMenu classic;
            for(int i = 0; i < 8; ++i) classic.addAction(QStringLiteral("Row %1").arg(i));
            ExplorerContextMenu::applyClassicStyle(&classic);
            classic.popup(QPoint(200, 150));
            QTest::qWait(600);
            classic.hide();
            Menu command(true);
            command.menu.popup(QPoint(400, 150));
            QTest::qWait(600);
            command.menu.hide();
            QTest::qWait(600);
        }
    }

    // CPU cost, process time (run pinned: taskset -c 0). Off by default (wall-clock heavy): POPUPANIM_BENCH=1.
    void benchOpenClose100() {
        if(qEnvironmentVariableIntValue("POPUPANIM_BENCH") != 1) QSKIP("POPUPANIM_BENCH=1 to run");
        QMenu classic;
        for(int i = 0; i < 12; ++i) classic.addAction(QStringLiteral("Row %1").arg(i));
        ExplorerContextMenu::applyClassicStyle(&classic);
        for(const char* value : {"0", "1", "0", "1"}) {
            qputenv("EXPLORER_ANIMATIONS", value);
            const double t0 = cpuMs();
            for(int i = 0; i < 100; ++i) {
                classic.popup(QPoint(100 + i % 7, 100));
                QTest::qWait(P::motionFor(P::Kind::ContextMenu).openMs + 40);   // let the whole fade run on the real clock
                classic.hide();
                QCoreApplication::processEvents();
            }
            qInfo("BENCH animations=%s: 100 context menus open+close: %.1f ms CPU", value, cpuMs() - t0);
        }
        Menu command(true);
        qputenv("EXPLORER_ANIMATIONS", "1");
        const double c0 = cpuMs();
        for(int i = 0; i < 100; ++i) {
            command.menu.popup(QPoint(100, 100));
            QTest::qWait(P::motionFor(P::Kind::CommandMenu).openMs + 20);
            command.menu.hide();
            QTest::qWait(P::motionFor(P::Kind::CommandMenu).closeMs + 40);
        }
        qInfo("BENCH animations=1: 100 command menus open+close (with exit fade): %.1f ms CPU", cpuMs() - c0);
        // rest after a menu, animations off then on: QTest::qWait() itself wakes every few ms, so only the DIFFERENCE is the fades' cost
        for(const char* value : {"0", "1"}) {
            qputenv("EXPLORER_ANIMATIONS", value);
            classic.popup(QPoint(100, 100));
            QTest::qWait(400);
            classic.hide();
            QTest::qWait(300);
            const double r0 = cpuMs();
            QTest::qWait(10000);
            qInfo("BENCH animations=%s: rest 10 s after a menu: %.2f ms CPU, live animations %d", value, cpuMs() - r0, liveAnimations());
        }
    }
};

QTEST_MAIN(TestPopupAnim)
#include "tst_popupanim.moc"
