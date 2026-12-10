// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The fade rules against the frame-by-frame measurement of the Windows 11 reference VM (anim-measure.json, pinned by sha256).
#include "exploreranimationpolicy.h"
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

using namespace PCManFM;
namespace P = ExplorerAnimationPolicy;

class TestAnimPolicy : public QObject {
    Q_OBJECT
    QJsonObject root_;
    QJsonObject surface(const char* name, const char* theme = "dark") const {
        for(const auto& v : root_.value(QStringLiteral("surfaces")).toArray()) {
            const QJsonObject s = v.toObject();
            if(s.value(QStringLiteral("surface")).toString() == QLatin1String(name) && s.value(QStringLiteral("theme")).toString() == QLatin1String(theme)) return s;
        }
        return {};
    }
    static double settle(const QJsonObject& s) { return s.value(QStringLiteral("settle_ms_after_first_changed_frame")).toObject().value(QStringLiteral("median")).toDouble(-1); }
    static double frame(const QJsonObject& s) { return s.value(QStringLiteral("frame_interval_ms_during_transition")).toObject().value(QStringLiteral("median")).toDouble(0); }
    // The measured "settle" is a lower bound; the true duration lies within one frame interval above it.
    void checkWithinMeasurement(int ms, const char* name) {
        const QJsonObject s = surface(name);
        QVERIFY2(!s.isEmpty(), name);
        const double lo = settle(s), hi = settle(s) + frame(s);
        QVERIFY2(ms >= int(lo) && ms <= int(hi + 0.5), qPrintable(QStringLiteral("%1: %2 ms outside the measured [%3, %4]").arg(QLatin1String(name)).arg(ms).arg(lo).arg(hi)));
        QVERIFY2(qAbs(ms - lo) <= 1.0, qPrintable(QStringLiteral("%1: %2 ms is not the measured median %3").arg(QLatin1String(name)).arg(ms).arg(lo)));
    }

private Q_SLOTS:
    void initTestCase() {
        QFile f(QStringLiteral(ANIM_FIXTURE));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray bytes = f.readAll();
        QCOMPARE(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex(),
                 QByteArray("b242ba085ab97c749b4452d4f9dc14a32cb9a70eb60b228be78444314acc7545"));
        root_ = QJsonDocument::fromJson(bytes).object();
        QCOMPARE(root_.value(QStringLiteral("schema")).toString(), QStringLiteral("explorerqt-anim-measure/1"));
    }

    void openDurationsAreTheMeasuredMedians() {
        // Windows fades its context menu in (155 ms); the app keeps that fade for its OTHER menus (Kind::Menu), not for the context menus.
        checkWithinMeasurement(P::motionFor(P::Kind::Menu).openMs, "context_menu_file_open");
        checkWithinMeasurement(P::motionFor(P::Kind::CommandMenu).openMs, "commandbar_menus_open");
        checkWithinMeasurement(P::motionFor(P::Kind::ToolTip).openMs, "tooltip_item_infotip");
        // Submenus (View, New) are in ANIM-MEASURE.md only (180-270 ms, reveal + fade): the centre of that range.
        QCOMPARE(P::motionFor(P::Kind::Submenu).openMs, (180 + 270) / 2);
        // Address-bar flyout: inconclusive open (3 of 5 in one frame, 2 animated up to ~233 ms) -> treated as a command-bar flyout.
        const QJsonObject flyout = surface("address_bar_flyout_open");
        QVERIFY(P::motionFor(P::Kind::Flyout).openMs <= flyout.value(QStringLiteral("settle_ms_after_first_changed_frame")).toObject().value(QStringLiteral("max")).toDouble());
        QCOMPARE(P::motionFor(P::Kind::Flyout).openMs, P::motionFor(P::Kind::CommandMenu).openMs);
    }

    void closesAreInstantWhereWindowsIsInstant() {
        // Esc on the modern/background/classic context menu: median 0 (gone in one frame); click outside ~1 frame; item chosen: 0.
        for(const char* name : {"context_menu_file_close_esc", "context_menu_background_close_esc", "context_menu_background_close_upward_esc",
                                "classic_menu_close", "context_menu_file_close_choose_item"}) {
            QVERIFY2(settle(surface(name)) == 0.0, name);
        }
        QVERIFY(settle(surface("context_menu_file_close_click_outside")) <= frame(surface("context_menu_file_close_click_outside")) + 10);
        QVERIFY(settle(surface("address_bar_flyout_close_esc")) <= frame(surface("address_bar_flyout_close_esc")) + 1);
        QCOMPARE(P::motionFor(P::Kind::ContextMenu).closeMs, 0);
        QCOMPARE(P::motionFor(P::Kind::Menu).closeMs, 0);
        QCOMPARE(P::motionFor(P::Kind::Submenu).closeMs, 0);
        QCOMPARE(P::motionFor(P::Kind::Flyout).closeMs, 0);
        QCOMPARE(P::motionFor(P::Kind::ToolTip).closeMs, 0);
        // The command-bar drop-downs are the exception: they fade out (median 204 ms).
        checkWithinMeasurement(P::motionFor(P::Kind::CommandMenu).closeMs, "commandbar_menus_close_esc");
    }

    // The owner's decision (docs/fidelity/animations.md): a right-click menu and everything opened from it appear at once, unlike Windows
    // (155 ms fade). The command-bar menus, the other menus, their submenus, the flyout and the tool tips keep their measured fades.
    void contextMenusDoNotMove() {
        const P::Motion ctx = P::motionFor(P::Kind::ContextMenu);
        QCOMPARE(ctx.openMs, 0);
        QCOMPARE(ctx.closeMs, 0);
        QVERIFY(!P::animates(P::Kind::ContextMenu));
        for(const P::Kind k : {P::Kind::Menu, P::Kind::Submenu, P::Kind::CommandMenu, P::Kind::Flyout, P::Kind::ToolTip}) QVERIFY(P::animates(k));
    }

    void submenusOfAContextMenuDoNotFadeOthersFadeAsSubmenus() {
        const P::Kind all[] = {P::Kind::ContextMenu, P::Kind::Menu, P::Kind::Submenu, P::Kind::CommandMenu, P::Kind::Flyout, P::Kind::ToolTip};
        for(const P::Kind own : all) {
            // whatever the cascade was styled as (a plain menu, a command menu...), opened from a context menu it opens at once
            QCOMPARE(int(P::cascadeKind(P::Kind::ContextMenu, own)), int(P::Kind::ContextMenu));
            QVERIFY(!P::animates(P::cascadeKind(P::Kind::ContextMenu, own)));
        }
        for(const P::Kind parent : {P::Kind::Menu, P::Kind::Submenu, P::Kind::CommandMenu, P::Kind::Flyout}) {
            // the submenus of the command-bar drop-downs and of the other menus keep the 225 ms submenu fade
            QCOMPARE(int(P::cascadeKind(parent, P::Kind::Menu)), int(P::Kind::Submenu));
            QCOMPARE(int(P::cascadeKind(parent, P::Kind::CommandMenu)), int(P::Kind::Submenu));
            QCOMPARE(P::motionFor(P::cascadeKind(parent, P::Kind::Menu)).openMs, (180 + 270) / 2);
            QCOMPARE(int(P::cascadeKind(parent, P::Kind::ContextMenu)), int(P::Kind::ContextMenu));   // a context menu never fades
        }
    }

    void submenuDelayIsMenuShowDelay() {
        QCOMPARE(P::kSubmenuDelayMs, root_.value(QStringLiteral("system_parameters")).toObject().value(QStringLiteral("SPI_GETMENUSHOWDELAY_ms")).toInt());
        const double measured = root_.value(QStringLiteral("submenu_hover_delay_ms")).toObject().value(QStringLiteral("dark_bg_menu_Novo_after_leaving_Exibir")).toObject().value(QStringLiteral("median")).toDouble();
        QVERIFY(measured >= P::kSubmenuDelayMs && measured - P::kSubmenuDelayMs < 50);   // the rest is VM input latency
    }

    void curveIsAMonotonicEaseOut() {
        QCOMPARE(P::easeOut(0.0), 0.0);
        QCOMPARE(P::easeOut(1.0), 1.0);
        QCOMPARE(P::easeOut(-1.0), 0.0);
        QCOMPARE(P::easeOut(2.0), 1.0);
        double last = -1;
        for(int i = 0; i <= 100; ++i) { const double v = P::easeOut(i / 100.0); QVERIFY(v >= last); last = v; }
        QVERIFY(qAbs(P::easeOut(0.5) - 0.875) < 1e-9);   // 1 - 0.5^3
        // The reliable ease-out fits of the VM (rms <= 0.05): dialogs and restore are ease-out shaped, and so is the context menu's best model.
        QVERIFY(surface("context_menu_file_open").value(QStringLiteral("best_model")).toString().startsWith(QLatin1String("bezier(0,0,0,1)")));
        // Mean distance of the measured context-menu frames from the chosen curve (start free per repetition = the frame before t_rel 0):
        // smaller for the ease-out than for a linear ramp of the same duration.
        const double D = P::motionFor(P::Kind::Menu).openMs;
        double errEase = 0, errLinear = 0; int n = 0;
        for(const auto& r : surface("context_menu_file_open").value(QStringLiteral("reps")).toArray()) {
            const QJsonObject rep = r.toObject();
            if(rep.value(QStringLiteral("kind")).toString() != QLatin1String("open")) continue;
            const double gap = rep.value(QStringLiteral("prev_frame_gap_ms")).toDouble();
            for(const auto& fr : rep.value(QStringLiteral("frames")).toArray()) {
                const QJsonObject f = fr.toObject();
                const double t = f.value(QStringLiteral("t_rel")).toDouble() + gap / 2;   // the start lies between the previous frame and t_rel 0
                if(t < 0) continue;
                const double p = f.value(QStringLiteral("p")).toDouble();
                errEase += qAbs(P::easeOut(t / D) - p);
                errLinear += qAbs(qBound(0.0, t / D, 1.0) - p);
                ++n;
            }
        }
        QVERIFY(n > 20);
        qInfo("context menu frames: mean |ease-out - p| %.3f, mean |linear - p| %.3f over %d frames", errEase / n, errLinear / n, n);
        QVERIFY(errEase < errLinear);
    }

    void whenToAnimate() {
        P::Environment e;
        e.platform = QStringLiteral("xcb"); e.compositor = true; e.systemAnimations = true;
        QVERIFY(P::popupAnimationsEnabled(e));
        e.compositor = false; QVERIFY(!P::popupAnimationsEnabled(e));           // no compositor: opacity does nothing
        e.compositor = true; e.systemAnimations = false; QVERIFY(!P::popupAnimationsEnabled(e));   // system animations off
        e.systemAnimations = true;
        for(const char* platform : {"wayland", "offscreen", "minimal", ""}) {
            e.platform = QString::fromLatin1(platform);
            QVERIFY2(!P::popupAnimationsEnabled(e), platform);
        }
        e.override = QStringLiteral("1"); QVERIFY(P::popupAnimationsEnabled(e));   // forced on (tests, users)
        e.platform = QStringLiteral("xcb"); e.override = QStringLiteral("0"); QVERIFY(!P::popupAnimationsEnabled(e));
        e.override = QStringLiteral("yes"); QVERIFY(P::popupAnimationsEnabled(e)); // anything else follows the rules
        QVERIFY(!P::appAnimatesTopLevelWindows());   // the window manager animates windows and dialogs (Cinnamon map/close/minimize effects)
    }
};

QTEST_GUILESS_MAIN(TestAnimPolicy)
#include "tst_animpolicy.moc"
