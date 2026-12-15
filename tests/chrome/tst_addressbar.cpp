// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Mouse behaviour of the address bar (breadcrumb) against the Windows 11 recording analysed in
// docs/fidelity/address-bar-behavior.md (frame numbers quoted below are that document's). Offscreen widget tests: hover, press,
// chevron flyout, empty-area editing, cursor shapes. No QFileSystemModel; the real MainWindow/PathBar.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include "explorertokens.h"
#include "exploreranimation.h"
#include "view.h"
#include <QtTest>
#include <libfm-qt6/core/folder.h>
#include <unistd.h>
#include <fcntl.h>
#include <QTimer>
#include <QElapsedTimer>
#include <QAbstractItemView>
#include <QDir>
#include <QLineEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QToolButton>
#include <QImage>
#include <QWidget>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/core/folderconfig.h>

namespace {
QPalette darkPalette() {
    QPalette d;
    d.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); d.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
    d.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); d.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
    return d;
}
QPalette lightPalette() {
    QPalette l; l.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0)); l.setColor(QPalette::WindowText, Qt::black);
    l.setColor(QPalette::Base, Qt::white); l.setColor(QPalette::Text, Qt::black);
    return l;
}
int lum(const QColor& c) { return (c.red() + c.green() + c.blue()) / 3; }
}

class AddressBarTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    QString dir(const QString& rel) const { return root_.filePath(rel); }
    WinPtr openAt(const QPalette& pal, const QString& path) {
        QApplication::setPalette(pal);
        WinPtr w(new PCManFM::MainWindow(Fm::FilePath::fromLocalPath(path.toUtf8().constData())));
        w->resize(1800, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(400);
        return w;
    }
    static Fm::PathBar* barOf(PCManFM::MainWindow* w) { return w->findChild<Fm::PathBar*>(); }
    static QScrollArea* areaOf(Fm::PathBar* bar) { return bar->findChild<QScrollArea*>(); }
    // Layout order == path order; the last layout item is libfm's stretch.
    static QList<QToolButton*> segmentsOf(Fm::PathBar* bar) {
        QList<QToolButton*> out;
        auto* layout = areaOf(bar)->widget()->layout();
        for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) if(!b->isHidden()) out << b;   // a crumb dropped for the current path is hidden until deleted
        return out;
    }
    static QToolButton* checkedOf(Fm::PathBar* bar) {
        for(auto* b : segmentsOf(bar)) if(b->isChecked()) return b;
        return nullptr;
    }
    // Logical geometry of a segment: label = everything but the trailing 24 px chevron box.
    static QPoint labelPoint(QToolButton* b) { return QPoint(5, b->height() / 2); }
    static QPoint chevronPoint(QToolButton* b) { return QPoint(b->width() - 12, b->height() / 2); }
    static QPoint emptyPoint(Fm::PathBar* bar) { return QPoint(bar->width() - 40, bar->height() / 2); }
    // A previous test's window may have been gone with the pointer over this window's bar: two moves guarantee a Leave, and widgets that
    // still claim the pointer without containing it get theirs delivered by hand.
    static void park(PCManFM::MainWindow* w) {
        QTest::mouseMove(w, QPoint(5, 5)); QTest::mouseMove(w, QPoint(700, 400)); QTest::qWait(30);
        for(auto* child : w->findChildren<QWidget*>()) {
            if(!child->underMouse() || child->rect().contains(child->mapFromGlobal(QCursor::pos()))) continue;
            QEvent leave(QEvent::Leave);
            QCoreApplication::sendEvent(child, &leave);
            child->update();
        }
        QTest::qWait(10);
    }
    static QImage grab(PCManFM::MainWindow* w, const QString& name = QString()) {
        QCoreApplication::processEvents();
        const QImage im = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QString out = qEnvironmentVariable("ADDRESSBAR_ARTIFACTS");
        if(!out.isEmpty() && !name.isEmpty()) { QDir().mkpath(out); im.save(out + QLatin1Char('/') + name + QStringLiteral(".png")); }
        return im;
    }
    static QColor px(const QImage& im, QWidget* w, PCManFM::MainWindow* win, QPoint p) { return im.pixelColor(w->mapTo(win, p)); }
    static QWidget* flyoutOf(PCManFM::MainWindow* w) {
        for(auto* top : QApplication::topLevelWidgets()) if(top->objectName() == QLatin1String("explorerCrumbFlyout") && top->isVisible()) return top;
        Q_UNUSED(w); return nullptr;
    }
    static QStringList itemsOf(QWidget* flyout) { return flyout->property("explorerItems").toStringList(); }
    void makeTree() {
        for(const char* n : {"2", "10", "Alfa", "beta", "Çedilha", ".oculta", "vazia", "Alfa/sub1", "Alfa/Sub2"}) QVERIFY(QDir().mkpath(dir(QString::fromUtf8(n))));
        QFile f(dir(QStringLiteral("arquivo.txt"))); QVERIFY(f.open(QIODevice::WriteOnly)); f.close();
        for(int i = 0; i < 15; ++i) QVERIFY(QDir().mkpath(dir(QStringLiteral("muitas/pasta-%1").arg(i, 2, 10, QLatin1Char('0')))));
    }
private Q_SLOTS:
    void initTestCase() { QVERIFY(root_.isValid()); makeTree(); }
    void cleanup() { QApplication::setPalette(lightPalette()); QCoreApplication::processEvents(); }

    // f50 (1.63 s): the label half is filled (+13 ~ 6.4 % white), the chevron half is NOT filled but the whole group is outlined (+11).
    void hoverFillsTheLabelHalfAndOutlinesTheWholeGroupDark() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get()); QVERIFY(bar);
        auto segs = segmentsOf(bar); QVERIFY(segs.size() >= 3);
        auto* seg = segs[segs.size() - 2];   // a parent crumb: has a label and a chevron
        park(w.get()); QTest::qWait(60);
        const QImage rest = grab(w.get(), QStringLiteral("dark-rest"));
        const QPoint labelFillPx(5, seg->height() / 2 + 8), chevFillPx(seg->width() - 20, seg->height() / 2 + 8), topEdge(seg->width() - 18, 4);
        QTest::mouseMove(seg, labelPoint(seg)); QTest::mouseMove(seg, labelPoint(seg) + QPoint(1, 0)); QTest::qWait(30);
        const QImage hov = grab(w.get(), QStringLiteral("dark-hover-label"));
        const int dLabel = lum(px(hov, seg, w.get(), labelFillPx)) - lum(px(rest, seg, w.get(), labelFillPx));
        const int dChev = lum(px(hov, seg, w.get(), chevFillPx)) - lum(px(rest, seg, w.get(), chevFillPx));
        const int dEdge = lum(px(hov, seg, w.get(), topEdge)) - lum(px(rest, seg, w.get(), topEdge));
        QVERIFY2(dLabel >= 10 && dLabel <= 17, qPrintable(QStringLiteral("label fill delta %1").arg(dLabel)));
        QVERIFY2(dChev <= 2, qPrintable(QStringLiteral("chevron half must stay unfilled, delta %1").arg(dChev)));
        QVERIFY2(dEdge >= 8 && dEdge <= 15, qPrintable(QStringLiteral("group outline delta %1").arg(dEdge)));
    }
    // f74 (2.43 s): the fill moves to the chevron half; the label keeps only the outline.
    void hoverOverTheChevronFillsOnlyTheChevronHalfDark() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 2];
        park(w.get()); QTest::qWait(60);
        const QImage rest = grab(w.get());
        const QPoint labelFillPx(5, seg->height() / 2 + 8), chevFillPx(seg->width() - 20, seg->height() / 2 + 8), topEdge(8, 4);
        QTest::mouseMove(seg, chevronPoint(seg)); QTest::mouseMove(seg, chevronPoint(seg) + QPoint(1, 0)); QTest::qWait(30);
        const QImage hov = grab(w.get());
        const int dLabel = lum(px(hov, seg, w.get(), labelFillPx)) - lum(px(rest, seg, w.get(), labelFillPx));
        const int dChev = lum(px(hov, seg, w.get(), chevFillPx)) - lum(px(rest, seg, w.get(), chevFillPx));
        const int dEdge = lum(px(hov, seg, w.get(), topEdge)) - lum(px(rest, seg, w.get(), topEdge));
        QVERIFY2(dChev >= 10 && dChev <= 17, qPrintable(QStringLiteral("chevron fill delta %1").arg(dChev)));
        QVERIFY2(dLabel <= 2, qPrintable(QStringLiteral("label half must stay unfilled, delta %1").arg(dLabel)));
        QVERIFY2(dEdge >= 8 && dEdge <= 15, qPrintable(QStringLiteral("group outline delta %1").arg(dEdge)));
    }
    // f82 (2.70 s): pressed is WEAKER than hover (+7.7 against +13), unlike the old +9 against +3.
    void pressedIsWeakerThanHoverDark() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 2];
        park(w.get()); QTest::qWait(60);
        const QImage rest = grab(w.get());
        const QPoint chevFillPx(seg->width() - 20, seg->height() / 2 + 8);
        QTest::mouseMove(seg, chevronPoint(seg)); QTest::mouseMove(seg, chevronPoint(seg) + QPoint(1, 0)); QTest::qWait(30);
        const int hover = lum(px(grab(w.get()), seg, w.get(), chevFillPx)) - lum(px(rest, seg, w.get(), chevFillPx));
        QTest::mousePress(seg, Qt::LeftButton, {}, chevronPoint(seg)); QTest::qWait(30);
        const int pressed = lum(px(grab(w.get()), seg, w.get(), chevFillPx)) - lum(px(rest, seg, w.get(), chevFillPx));
        QTest::mouseRelease(seg, Qt::LeftButton, {}, chevronPoint(seg));
        QVERIFY2(pressed >= 5 && pressed <= 11, qPrintable(QStringLiteral("pressed delta %1").arg(pressed)));
        QVERIFY2(pressed < hover, qPrintable(QStringLiteral("pressed %1 must be weaker than hover %2").arg(pressed).arg(hover)));
        if(auto* fly = flyoutOf(w.get())) fly->close();
    }
    void hoverFillFollowsTheMeasuredLightTokenLight() {
        auto w = openAt(lightPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 2];
        park(w.get()); QTest::qWait(60);
        const QImage rest = grab(w.get());
        const QPoint labelFillPx(5, seg->height() / 2 + 8);
        QTest::mouseMove(seg, labelPoint(seg)); QTest::mouseMove(seg, labelPoint(seg) + QPoint(1, 0)); QTest::qWait(30);
        const int d = lum(px(rest, seg, w.get(), labelFillPx)) - lum(px(grab(w.get()), seg, w.get(), labelFillPx));
        QVERIFY2(d >= 5 && d <= 12, qPrintable(QStringLiteral("light hover delta %1").arg(d)));   // #fbfcfd -> ~#f2f3f4
    }
    // f1..f340: the bar fill stays constant while the pointer is over segments/chevrons. Over the empty area the old tint stays (NOT MEASURED).
    void theBarDoesNotTintWhileThePointerIsOverASegment() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 2];
        park(w.get()); QTest::qWait(60);
        const QColor rest = px(grab(w.get()), bar, w.get(), emptyPoint(bar));
        QCOMPARE(rest.name(), QString::fromLatin1(PCManFM::ExplorerTokens::kDark.field));
        QTest::mouseMove(seg, labelPoint(seg)); QTest::mouseMove(seg, labelPoint(seg) + QPoint(1, 0)); QTest::qWait(30);
        QCOMPARE(px(grab(w.get()), bar, w.get(), emptyPoint(bar)).name(), rest.name());
        QTest::mouseMove(seg, chevronPoint(seg)); QTest::mouseMove(seg, chevronPoint(seg) + QPoint(1, 0)); QTest::qWait(30);
        QCOMPARE(px(grab(w.get()), bar, w.get(), emptyPoint(bar)).name(), rest.name());
        QTest::mouseMove(bar, emptyPoint(bar)); QTest::mouseMove(bar, emptyPoint(bar) + QPoint(1, 0)); QTest::qWait(30);
        QCOMPARE(px(grab(w.get(), QStringLiteral("dark-empty-hover")), bar, w.get(), emptyPoint(bar)).name(), QString::fromLatin1(PCManFM::ExplorerTokens::kDark.fieldHover));
        park(w.get());
        QCOMPARE(px(grab(w.get()), bar, w.get(), emptyPoint(bar)).name(), rest.name());
    }
    // f44-f48 / f50+: I-beam outside the segments, arrow over labels and chevrons.
    void cursorIsAnIBeamOutsideTheSegmentsAndAnArrowOverThem() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 2];
        park(w.get());
        const auto cursorAt = [&](QWidget* ref, QPoint p) {
            QWidget* under = bar->childAt(ref->mapTo(bar, p)); if(!under) under = bar;
            return under->cursor().shape();
        };
        QCOMPARE(cursorAt(seg, labelPoint(seg)), Qt::ArrowCursor);
        QCOMPARE(cursorAt(seg, chevronPoint(seg)), Qt::ArrowCursor);
        QCOMPARE(cursorAt(bar, emptyPoint(bar)), Qt::IBeamCursor);
        // the strip under the segment box (f44-f48 was y=130 of a 34 px bar) is bar surface too
        QWidget* stripUnder = bar->childAt(seg->mapTo(bar, QPoint(seg->width() / 2, seg->height() - 1)));
        QVERIFY(stripUnder);
        QVERIFY2(stripUnder->cursor().shape() == Qt::ArrowCursor || stripUnder->cursor().shape() == Qt::IBeamCursor, "inside the button");
    }
    // Text segments carry no tooltip (none appeared in 350 frames).
    void textSegmentsHaveNoTooltip() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto segs = segmentsOf(barOf(w.get())); QVERIFY(segs.size() >= 3);
        for(int i = 1; i < segs.size(); ++i) QVERIFY2(segs[i]->toolTip().isEmpty(), qPrintable(segs[i]->text()));
    }
    // f82 -> f92: the button is held for 2..10 frames; the flyout opens on RELEASE, never on press, and never navigates.
    void chevronOpensTheFlyoutOnReleaseAndDoesNotNavigate() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 1];   // the checked crumb "Alfa"
        QVERIFY(seg->isChecked());
        const auto before = w->currentPage()->path();
        QTest::mouseMove(seg, chevronPoint(seg)); QTest::qWait(30);
        QTest::mousePress(seg, Qt::LeftButton, {}, chevronPoint(seg)); QTest::qWait(60);
        QVERIFY2(!flyoutOf(w.get()), "must not open while the button is only held down");
        QTest::mouseRelease(seg, Qt::LeftButton, {}, chevronPoint(seg));
        QTRY_VERIFY(flyoutOf(w.get()) && !itemsOf(flyoutOf(w.get())).isEmpty());
        QVERIFY(w->currentPage()->path() == before);
        QVERIFY2(!bar->findChild<QLineEdit*>(), "a chevron click must not open the text editor");
        QCOMPARE(itemsOf(flyoutOf(w.get())), QStringList({QStringLiteral("sub1"), QStringLiteral("Sub2")}));
        flyoutOf(w.get())->close();
    }
    // The chevron of a PARENT crumb lists that folder's subfolders (alphabetical, case-insensitive, numbers natural), text only.
    void flyoutListsTheSubfoldersSortedAndHonoursShowHidden() {
        auto& settings = static_cast<PCManFM::Application*>(qApp)->settings();
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* parent = segs[segs.size() - 2];   // the temp root
        const QStringList plain = {QStringLiteral("2"), QStringLiteral("10"), QStringLiteral("Alfa"), QStringLiteral("beta"),
                                   QStringLiteral("Çedilha"), QStringLiteral("muitas"), QStringLiteral("vazia")};
        QStringList withHidden = plain; withHidden.prepend(QStringLiteral(".oculta"));
        settings.setShowHidden(false);
        QTest::mouseClick(parent, Qt::LeftButton, {}, chevronPoint(parent));
        QTRY_VERIFY(flyoutOf(w.get()) && !itemsOf(flyoutOf(w.get())).isEmpty());
        QCOMPARE(itemsOf(flyoutOf(w.get())), plain);
        flyoutOf(w.get())->close(); QTest::qWait(30);
        settings.setShowHidden(true);
        QTest::mouseMove(parent, QPoint(1, 1)); QTest::mouseMove(parent, chevronPoint(parent)); QTest::qWait(30);
        QTest::mouseClick(parent, Qt::LeftButton, {}, chevronPoint(parent));
        QTRY_VERIFY(flyoutOf(w.get()) && !itemsOf(flyoutOf(w.get())).isEmpty());
        QCOMPARE(itemsOf(flyoutOf(w.get())), withHidden);
        flyoutOf(w.get())->close();
        settings.setShowHidden(false);
    }
    // A name that fits the flyout is never elided ("Documentos" once painted as "Document...").
    void flyoutIsWideEnoughForTheLongestNameWithoutEllipsis() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 1];
        QTest::mouseClick(seg, Qt::LeftButton, {}, chevronPoint(seg));
        QTRY_VERIFY(flyoutOf(w.get()) && !itemsOf(flyoutOf(w.get())).isEmpty());
        auto* fly = flyoutOf(w.get());
        int widest = 0;
        for(const auto& n : itemsOf(fly)) widest = qMax(widest, QFontMetrics(fly->font()).horizontalAdvance(n));
        QVERIFY2(fly->width() >= widest + 2 * 15, qPrintable(QStringLiteral("width %1 for text %2").arg(fly->width()).arg(widest)));
        fly->close();
    }
    // f92: left edge aligned with the chevron box, just under the bar; <= 10 visible rows (f250). The first crumb ("/" = the computer icon) keeps
    // the box inside the 800 px offscreen screen whatever the length of TMPDIR; its sub-folder count is the machine's, so the cap is checked on it.
    void flyoutIsAnchoredToTheChevronBoxAndCapsAtTenRows() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("muitas")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar);
        auto* seg = segs.first();
        QVERIFY(seg->property("explorerComputer").toBool());
        QTest::mouseClick(seg, Qt::LeftButton, {}, chevronPoint(seg));
        QTRY_VERIFY(flyoutOf(w.get()) && !itemsOf(flyoutOf(w.get())).isEmpty());
        auto* fly = flyoutOf(w.get());
        const int count = itemsOf(fly).size();
        QVERIFY(count >= 3);
        // the first crumb is the start group of every path (icon + a 26 px chevron box that ends the 64 px crumb: docs/fidelity/address-first-crumb.md)
        QVERIFY(seg->property("explorerLeadFolders").toBool() && seg->width() == 64);
        const QPoint chevronBox = seg->mapToGlobal(QPoint(seg->width() - 26, 0));
        QVERIFY2(qAbs(fly->x() - chevronBox.x()) <= 1, qPrintable(QStringLiteral("x %1 vs chevron box %2").arg(fly->x()).arg(chevronBox.x())));
        const int barBottom = bar->mapToGlobal(QPoint(0, bar->height())).y();
        QVERIFY2(fly->y() >= barBottom && fly->y() <= barBottom + 3, qPrintable(QStringLiteral("y %1 vs bar bottom %2").arg(fly->y()).arg(barBottom)));
        QCOMPARE(fly->height(), qMin(count, 10) * 34 + 2 * 4);
        QVERIFY(fly->width() >= 96);
        fly->close();
    }
    // Item click navigates to the chosen subfolder.
    void clickingAFlyoutItemNavigatesToThatSubfolder() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 1];
        QTest::mouseClick(seg, Qt::LeftButton, {}, chevronPoint(seg));
        QTRY_VERIFY(flyoutOf(w.get()));
        auto* fly = flyoutOf(w.get());
        QTRY_COMPARE(fly->height(), 2 * 34 + 2 * 4);
        QTest::qWait(300);   // slide-in finished
        const QPoint second = QPoint(fly->width() / 2, 4 + 34 + 17);   // row 1 = "Sub2"
        QTest::mouseClick(fly, Qt::LeftButton, {}, second);
        QTRY_VERIFY(w->currentPage()->path() == Fm::FilePath::fromLocalPath(dir(QStringLiteral("Alfa/Sub2")).toUtf8().constData()));
        QTRY_VERIFY(!flyoutOf(w.get()));
    }
    // f105->f106: a second click on the same chevron closes the flyout (cursor motionless); f107-f114: no hover until the mouse moves.
    void secondChevronClickClosesAndHoverReturnsOnlyAfterMouseMoves() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 2];
        park(w.get()); QTest::qWait(60);
        const QImage rest = grab(w.get());
        const QPoint chevFillPx(seg->width() - 20, seg->height() / 2 + 8);
        QTest::mouseMove(seg, chevronPoint(seg)); QTest::qWait(30);
        QTest::mouseClick(seg, Qt::LeftButton, {}, chevronPoint(seg));
        QTRY_VERIFY(flyoutOf(w.get()));
        QTest::mouseClick(seg, Qt::LeftButton, {}, chevronPoint(seg));   // same spot
        QTRY_VERIFY(!flyoutOf(w.get()));
        QTest::qWait(150);
        QVERIFY2(!flyoutOf(w.get()), "the closing click must not be replayed as an opening one");
        const int stillHot = lum(px(grab(w.get()), seg, w.get(), chevFillPx)) - lum(px(rest, seg, w.get(), chevFillPx));
        QVERIFY2(stillHot <= 2, qPrintable(QStringLiteral("no hover fill before the mouse moves, delta %1").arg(stillHot)));
        QTest::mouseMove(seg, chevronPoint(seg) + QPoint(2, 0)); QTest::qWait(30);
        const int hot = lum(px(grab(w.get()), seg, w.get(), chevFillPx)) - lum(px(rest, seg, w.get(), chevFillPx));
        QVERIFY2(hot >= 10, qPrintable(QStringLiteral("hover returns after a move, delta %1").arg(hot)));
    }
    void escapeClosesTheFlyout() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 1];
        QTest::mouseClick(seg, Qt::LeftButton, {}, chevronPoint(seg));
        QTRY_VERIFY(flyoutOf(w.get()));
        QTest::keyClick(flyoutOf(w.get()), Qt::Key_Escape);
        QTRY_VERIFY(!flyoutOf(w.get()));
    }
    // f92-f106 / f245-f258: the glyph is turned 90 degrees while the flyout is open and returns afterwards.
    void chevronGlyphTurnsWhileTheFlyoutIsOpen() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* seg = segs[segs.size() - 1];
        QCOMPARE(seg->property("explorerChevronAngle").toDouble(), 0.0);
        QTest::mouseClick(seg, Qt::LeftButton, {}, chevronPoint(seg));
        QTRY_VERIFY(flyoutOf(w.get()));
        QTRY_COMPARE(seg->property("explorerChevronAngle").toDouble(), 90.0);
        QTest::keyClick(flyoutOf(w.get()), Qt::Key_Escape);
        QTRY_VERIFY(!flyoutOf(w.get()));
        QTRY_COMPARE(seg->property("explorerChevronAngle").toDouble(), 0.0);
    }
    // f1: the last crumb of an EMPTY folder has no chevron; with subfolders it has one (hypothesis D9, see the document).
    void lastCrumbHasAChevronOnlyWhenTheFolderHasSubfolders() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("vazia")));
        auto segs = segmentsOf(barOf(w.get()));
        auto* last = segs[segs.size() - 1];
        QVERIFY(last->isChecked());
        QTRY_COMPARE(last->property("explorerChevron").toBool(), false);
        QVERIFY(segs[segs.size() - 2]->property("explorerChevron").toBool());
        auto w2 = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto segs2 = segmentsOf(barOf(w2.get()));
        QTRY_COMPARE(segs2[segs2.size() - 1]->property("explorerChevron").toBool(), true);
    }
    // The label still navigates (f54-f57 of the old behaviour is now reserved for the label).
    void labelClickStillNavigatesToTheSegment() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa/sub1")));
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar); auto* alfa = segs[segs.size() - 2];
        QTest::mouseClick(alfa, Qt::LeftButton, {}, labelPoint(alfa));
        QTRY_VERIFY(w->currentPage()->path() == Fm::FilePath::fromLocalPath(dir(QStringLiteral("Alfa")).toUtf8().constData()));
        QVERIFY(!flyoutOf(w.get()));
    }
    // Empty area -> editable text with the full path selected; Esc cancels; Enter navigates; losing focus restores the crumbs.
    void emptyAreaOpensTheEditorWithTheFullPathSelected() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        QTest::mouseClick(bar, Qt::LeftButton, {}, emptyPoint(bar));
        QLineEdit* edit = nullptr;
        QTRY_VERIFY((edit = bar->findChild<QLineEdit*>()) != nullptr);
        QTRY_VERIFY(edit->hasFocus());
        QCOMPARE(edit->text(), dir(QStringLiteral("Alfa")));
        QCOMPARE(edit->selectedText(), edit->text());
        QVERIFY(!areaOf(bar)->isVisible());
    }
    void escapeCancelsEditingAndRestoresTheBreadcrumb() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        const auto before = w->currentPage()->path();
        QTest::mouseClick(bar, Qt::LeftButton, {}, emptyPoint(bar));
        QLineEdit* edit = nullptr;
        QTRY_VERIFY((edit = bar->findChild<QLineEdit*>()) != nullptr && edit->hasFocus());
        edit->setText(dir(QStringLiteral("beta")));   // typed, never confirmed
        QTest::keyClick(edit, Qt::Key_Escape);
        QTRY_VERIFY(bar->findChild<QLineEdit*>() == nullptr);
        QTRY_VERIFY(areaOf(bar)->isVisible());
        QVERIFY(w->currentPage()->path() == before);
        QCOMPARE(checkedOf(bar)->text(), QStringLiteral("Alfa"));
    }
    // Esc belongs to the editor: it cancels the edit only, it must not also run the window-wide "clear the search filter" shortcut.
    void escapeInTheEditorLeavesTheSearchFilterAlone() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        auto* search = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch")); QVERIFY(search);
        search->setText(QStringLiteral("zz")); QTest::qWait(30);
        QTest::mouseClick(bar, Qt::LeftButton, {}, emptyPoint(bar));
        QLineEdit* edit = nullptr;
        QTRY_VERIFY((edit = bar->findChild<QLineEdit*>()) != nullptr && edit->hasFocus());
        QTest::keyClick(edit, Qt::Key_Escape);
        QTRY_VERIFY(bar->findChild<QLineEdit*>() == nullptr);
        QCOMPARE(search->text(), QStringLiteral("zz"));
    }
    void enterNavigatesToTheTypedPathAndRestoresTheBreadcrumb() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        QTest::mouseClick(bar, Qt::LeftButton, {}, emptyPoint(bar));
        QLineEdit* edit = nullptr;
        QTRY_VERIFY((edit = bar->findChild<QLineEdit*>()) != nullptr && edit->hasFocus());
        edit->setText(dir(QStringLiteral("beta")));
        QTest::keyClick(edit, Qt::Key_Return);
        QTRY_VERIFY(w->currentPage()->path() == Fm::FilePath::fromLocalPath(dir(QStringLiteral("beta")).toUtf8().constData()));
        QTRY_VERIFY(bar->findChild<QLineEdit*>() == nullptr);
        QTRY_VERIFY(areaOf(bar)->isVisible());
        QCOMPARE(checkedOf(bar)->text(), QStringLiteral("beta"));
    }
    // Navigation history x address bar: after going INTO a sub-folder and coming back (Alt+Left, the Back button, Up, Alt+Right) the breadcrumb, the
    // editor text, the window title and the tab text must all name the folder the view shows now, not the sub-folder that was left.
    QString shows(PCManFM::MainWindow* w, const QString& expected) {
        const Fm::FilePath want = Fm::FilePath::fromLocalPath(expected.toUtf8().constData());
        PCManFM::TabPage* page = w->currentPage();
        const QString name = QFileInfo(expected).fileName();
        Fm::PathBar* bar = barOf(w);
        if(!page || !bar) return QStringLiteral("no page/bar");
        if(!(page->path() == want)) return QStringLiteral("the tab is not in %1 but in %2").arg(expected, QString::fromUtf8(page->path().toString().get()));
        if(!(bar->path() == want)) return QStringLiteral("breadcrumb path is %1, the tab is in %2").arg(QString::fromUtf8(bar->path().toString().get()), expected);
        const auto segs = segmentsOf(bar);
        QStringList texts; for(auto* b : segs) texts << b->text();
        if(segs.isEmpty() || segs.last()->text() != name) return QStringLiteral("last crumb reads '%1', the folder is '%2' (crumbs: %3)").arg(segs.isEmpty() ? QString() : segs.last()->text(), name, texts.join(QStringLiteral(" > ")));
        if(checkedOf(bar) != segs.last()) return QStringLiteral("the checked crumb is '%1' not the last one '%2' (crumbs: %3)").arg(checkedOf(bar) ? checkedOf(bar)->text() : QString(), name, texts.join(QStringLiteral(" > ")));
        if(w->windowTitle() != page->title()) return QStringLiteral("window title '%1' != tab title '%2'").arg(w->windowTitle(), page->title());
        if(page->title() != name) return QStringLiteral("tab title '%1', the folder is '%2'").arg(page->title(), name);
        return QString();
    }
    QModelIndex rowOf(PCManFM::TabPage* page, const QString& name) {
        auto* model = page->folderView()->childView()->model();
        for(int r = 0; r < model->rowCount(); ++r) if(model->index(r, 0).data().toString() == name) return model->index(r, 0);
        return QModelIndex();
    }
    // How the user gets into `name` (a sub-folder of the current folder): double click, Enter, or the Up/Forward pair.
    void enter(PCManFM::MainWindow* w, const QString& name, const QString& how) {
        PCManFM::TabPage* page = w->currentPage();
        QAbstractItemView* view = page->folderView()->childView();
        QTRY_VERIFY(rowOf(page, name).isValid());
        const QModelIndex idx = rowOf(page, name);
        if(how == QLatin1String("doubleClick")) {
            view->scrollTo(idx);
            const QPoint at = view->visualRect(idx).center();
            QTest::mouseMove(view->viewport(), at);
            QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, at);   // offscreen: the view ignores a double click on a row it has not seen pressed
            QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, at);
        }
        else {
            view->setFocus();
            view->setCurrentIndex(idx);
            QTest::keyClick(view, Qt::Key_Return);
        }
    }
    // The crumbs that ARE on the bar, as "a > b > c", and the one that is checked.
    QString crumbs(PCManFM::MainWindow* w) {
        QStringList texts; for(auto* b : segmentsOf(barOf(w))) texts << b->text();
        return texts.join(QStringLiteral(" > "));
    }
    QString tail(const QString& path, int n) { const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts); return parts.mid(parts.size() - n).join(QStringLiteral(" > ")); }
    void goUp(PCManFM::MainWindow* w, const QString& how) {
        if(how == QLatin1String("altLeft")) QTest::keyClick(w, Qt::Key_Left, Qt::AltModifier);
        else if(how == QLatin1String("button")) QTest::mouseClick(w->findChild<QToolButton*>(QStringLiteral("explorerBack")), Qt::LeftButton);
        else if(how == QLatin1String("upButton")) {
            auto* up = w->findChild<QToolButton*>(QStringLiteral("explorerUp"));
            QVERIFY(up && up->isEnabled());
            QTest::mouseClick(up, Qt::LeftButton);
        }
        else QTest::keyClick(w, Qt::Key_Up, Qt::AltModifier);   // altUp
    }
    void backAndForthKeepsTheAddressBarCurrent_data() {
        QTest::addColumn<QString>("enterBy");
        QTest::addColumn<QString>("backBy");
        QTest::addColumn<QString>("forwardBy");
        for(const char* enterBy : {"doubleClick", "enter"})
            for(const char* backBy : {"altLeft", "button", "altUp", "upButton"})
                for(const char* forwardBy : {"altRight", "button"}) {
                    const bool isUp = QByteArray(backBy) == "altUp" || QByteArray(backBy) == "upButton";   // altUp, upButton: no history entry to go forward to
                    if(isUp && QByteArray(forwardBy) == "button") continue;
                    QTest::newRow(qPrintable(QStringLiteral("%1 then %2 then %3").arg(QLatin1String(enterBy), QLatin1String(backBy), isUp ? QStringLiteral("-") : QLatin1String(forwardBy))))
                        << QString::fromLatin1(enterBy) << QString::fromLatin1(backBy) << QString::fromLatin1(forwardBy);
                }
    }
    void backAndForthKeepsTheAddressBarCurrent() {
        QFETCH(QString, enterBy); QFETCH(QString, backBy); QFETCH(QString, forwardBy);
        auto w = openAt(lightPalette(), dir(QStringLiteral("Alfa")));
        w->activateWindow();
        const QString outer = dir(QStringLiteral("Alfa")), inner = dir(QStringLiteral("Alfa/sub1"));
        QCOMPARE(shows(w.get(), outer), QString());
        enter(w.get(), QStringLiteral("sub1"), enterBy);
        QTRY_COMPARE(shows(w.get(), inner), QString());
        goUp(w.get(), backBy);
        QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), outer), QString(), 3000);
        QTest::qWait(300);   // what a late signal would still change
        QCOMPARE(shows(w.get(), outer), QString());
        QVERIFY2(crumbs(w.get()).endsWith(tail(outer, 1)), qPrintable(crumbs(w.get())));   // "... > Alfa", nothing after it
        // the editor (text mode) starts from the folder we are in
        auto* bar = barOf(w.get());
        QTest::mouseClick(bar, Qt::LeftButton, {}, emptyPoint(bar));
        QLineEdit* edit = nullptr;
        QTRY_VERIFY((edit = bar->findChild<QLineEdit*>()) != nullptr && edit->hasFocus());
        QCOMPARE(edit->text(), outer);
        QTest::keyClick(edit, Qt::Key_Escape);
        QTRY_VERIFY(bar->findChild<QLineEdit*>() == nullptr);
        // forward goes back in and the bar follows (only the sub-folder's path); a second back leaves it again
        if(backBy != QLatin1String("altUp") && backBy != QLatin1String("upButton")) {
            if(forwardBy == QLatin1String("button")) QTest::mouseClick(w->findChild<QToolButton*>(QStringLiteral("explorerForward")), Qt::LeftButton);
            else QTest::keyClick(w.get(), Qt::Key_Right, Qt::AltModifier);
            QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), inner), QString(), 3000);
            QTest::qWait(200);
            QCOMPARE(shows(w.get(), inner), QString());
            QVERIFY2(crumbs(w.get()).endsWith(tail(inner, 2)), qPrintable(crumbs(w.get())));
            goUp(w.get(), backBy);
            QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), outer), QString(), 3000);
        }
    }
    // Two levels in, two Backs out: the bar names the folder the view shows after each step, never the ones that were left.
    void backTwoLevelsLeavesOnlyTheCurrentPath_data() {
        QTest::addColumn<QString>("backBy");
        QTest::newRow("altLeft") << QStringLiteral("altLeft");
        QTest::newRow("button") << QStringLiteral("button");
        QTest::newRow("upButton") << QStringLiteral("upButton");
    }
    void backTwoLevelsLeavesOnlyTheCurrentPath() {
        QFETCH(QString, backBy);
        QVERIFY(QDir().mkpath(dir(QStringLiteral("Alfa/sub1/neto"))));
        auto w = openAt(lightPalette(), dir(QStringLiteral("Alfa")));
        w->activateWindow();
        const QString a = dir(QStringLiteral("Alfa")), b = dir(QStringLiteral("Alfa/sub1")), c = dir(QStringLiteral("Alfa/sub1/neto"));
        enter(w.get(), QStringLiteral("sub1"), QStringLiteral("enter"));
        QTRY_COMPARE(shows(w.get(), b), QString());
        enter(w.get(), QStringLiteral("neto"), QStringLiteral("enter"));
        QTRY_COMPARE(shows(w.get(), c), QString());
        goUp(w.get(), backBy);
        QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), b), QString(), 3000);
        QTest::qWait(200);
        QCOMPARE(shows(w.get(), b), QString());
        goUp(w.get(), backBy);
        QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), a), QString(), 3000);
        QTest::qWait(200);
        QCOMPARE(shows(w.get(), a), QString());
        QVERIFY2(crumbs(w.get()).endsWith(tail(a, 1)), qPrintable(crumbs(w.get())));
    }
    // A path typed (or pasted) in the editor that names an ancestor, and a program-made chdir to one (what the navigation pane, a bookmark or
    // a shortcut do): the bar shows exactly that path, the crumbs of the folder that was left do not stay.
    void typedAncestorPathLeavesNoLaterCrumbs() {
        auto w = openAt(lightPalette(), dir(QStringLiteral("Alfa")));
        w->activateWindow();
        const QString outer = dir(QStringLiteral("Alfa")), inner = dir(QStringLiteral("Alfa/sub1"));
        enter(w.get(), QStringLiteral("sub1"), QStringLiteral("enter"));
        QTRY_COMPARE(shows(w.get(), inner), QString());
        auto* bar = barOf(w.get());
        QTest::mouseClick(bar, Qt::LeftButton, {}, emptyPoint(bar));
        QLineEdit* edit = nullptr;
        QTRY_VERIFY((edit = bar->findChild<QLineEdit*>()) != nullptr && edit->hasFocus());
        edit->setText(outer);
        QTest::keyClick(edit, Qt::Key_Return);
        QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), outer), QString(), 3000);
        QTest::qWait(300);
        QCOMPARE(shows(w.get(), outer), QString());
        QVERIFY2(crumbs(w.get()).endsWith(tail(outer, 1)), qPrintable(crumbs(w.get())));
    }
    void aProgrammaticChdirToAnAncestorLeavesNoLaterCrumbs() {
        auto w = openAt(lightPalette(), dir(QStringLiteral("Alfa")));
        w->activateWindow();
        const QString outer = dir(QStringLiteral("Alfa")), inner = dir(QStringLiteral("Alfa/sub1"));
        enter(w.get(), QStringLiteral("sub1"), QStringLiteral("enter"));
        QTRY_COMPARE(shows(w.get(), inner), QString());
        w->chdir(Fm::FilePath::fromLocalPath(outer.toUtf8().constData()));
        QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), outer), QString(), 3000);
        QTest::qWait(300);
        QCOMPARE(shows(w.get(), outer), QString());
        QVERIFY2(crumbs(w.get()).endsWith(tail(outer, 1)), qPrintable(crumbs(w.get())));
    }
    // Owner's choice (differs from Windows, which keeps "pedro > Downloads >" on the bar after a click on pedro, f84, D11): a click (or Space) on an
    // earlier crumb leaves the bar ending at the clicked folder, like every other way of reaching an ancestor. Up afterwards shows the folder it reaches.
    void clickingAnEarlierCrumbDropsTheLaterCrumbs_data() {
        QTest::addColumn<QString>("activateBy");
        QTest::newRow("mouse") << QStringLiteral("mouse");
        QTest::newRow("space") << QStringLiteral("space");
    }
    void clickingAnEarlierCrumbDropsTheLaterCrumbs() {
        QFETCH(QString, activateBy);
        auto w = openAt(lightPalette(), dir(QStringLiteral("Alfa")));
        w->activateWindow();
        const QString outer = dir(QStringLiteral("Alfa")), inner = dir(QStringLiteral("Alfa/sub1"));
        enter(w.get(), QStringLiteral("sub1"), QStringLiteral("enter"));
        QTRY_COMPARE(shows(w.get(), inner), QString());
        auto* bar = barOf(w.get());
        const auto activate = [&](QToolButton* crumb) {
            if(activateBy == QLatin1String("mouse")) QTest::mouseClick(crumb, Qt::LeftButton, {}, labelPoint(crumb));
            else { crumb->setFocus(Qt::TabFocusReason); QVERIFY(crumb->hasFocus()); QTest::keyClick(crumb, Qt::Key_Space); }
        };
        auto segs = segmentsOf(bar);
        QVERIFY(segs.size() >= 3);
        QToolButton* alfa = segs[segs.size() - 2];
        QCOMPARE(alfa->text(), QStringLiteral("Alfa"));
        activate(alfa);
        QTRY_VERIFY(w->currentPage()->path() == Fm::FilePath::fromLocalPath(outer.toUtf8().constData()));
        QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), outer), QString(), 3000);
        QTest::qWait(300);
        QCOMPARE(shows(w.get(), outer), QString());   // the last crumb is Alfa, checked: sub1 is gone
        QVERIFY2(crumbs(w.get()).endsWith(tail(outer, 1)), qPrintable(crumbs(w.get())));
        QVERIFY(segmentsOf(bar).last() == alfa && alfa->isChecked());
        // a second click on the crumb that is already the active one changes nothing
        activate(alfa);
        QTest::qWait(100);
        QCOMPARE(shows(w.get(), outer), QString());
        // Up shows only the folder it reaches
        QTest::keyClick(w.get(), Qt::Key_Up, Qt::AltModifier);
        const QString root = root_.path();
        QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), root), QString(), 3000);
        QTest::qWait(300);
        QCOMPARE(shows(w.get(), root), QString());
    }
    // The bar follows the click AT ONCE: it reads the clicked folder before that folder's listing is over (the owner's rclone folder lists for ~1 s with
    // an empty view; the crumbs must not wait for it), and the GUI keeps ticking (16 ms timer) while the big folder loads.
    void theBarFollowsACrumbClickBeforeTheFolderIsListed() {
        const QString big = dir(QStringLiteral("grande")), inner = dir(QStringLiteral("grande/dentro"));
        if(!QDir(inner).exists()) {
            QVERIFY(QDir().mkpath(inner));
            for(int i = 0; i < 6000; ++i) {
                const QByteArray f = QFile::encodeName(big + QStringLiteral("/arquivo-%1.txt").arg(i));
                const int fd = ::open(f.constData(), O_CREAT | O_WRONLY, 0644);
                QVERIFY(fd >= 0);
                ::close(fd);
            }
        }
        auto w = openAt(lightPalette(), inner);
        w->activateWindow();
        QTRY_COMPARE(shows(w.get(), inner), QString());
        auto* bar = barOf(w.get());
        auto segs = segmentsOf(bar);
        QToolButton* grande = segs[segs.size() - 2];
        QCOMPARE(grande->text(), QStringLiteral("grande"));
        QElapsedTimer t; t.start();
        qint64 worst = 0, prev = 0, barAt = -1;
        bool listedWhenTheBarChanged = true;
        QTimer tick; tick.setInterval(16);
        connect(&tick, &QTimer::timeout, [&] {
            const qint64 now = t.elapsed(); worst = qMax(worst, now - prev); prev = now;
            if(barAt < 0 && segmentsOf(bar).last() == grande) {
                barAt = now;
                auto* page = w->currentPage();
                const Fm::FilePath want = Fm::FilePath::fromLocalPath(big.toUtf8().constData());
                listedWhenTheBarChanged = page && page->folder() && page->folder()->path() == want && page->folder()->isLoaded();
            }
        });
        tick.start();
        t.restart(); prev = 0;
        QTest::mouseClick(grande, Qt::LeftButton, {}, labelPoint(grande));
        QTRY_VERIFY_WITH_TIMEOUT(barAt >= 0, 3000);
        auto* page = w->currentPage();
        QTRY_VERIFY_WITH_TIMEOUT(page->folder() && page->folder()->isLoaded(), 20000);
        const qint64 loadedAt = t.elapsed();
        tick.stop();
        qInfo() << "crumbs dropped" << barAt << "ms after the click; folder listed at" << loadedAt << "ms; worst 16 ms-timer gap" << worst << "ms";
        QVERIFY2(barAt < 200, qPrintable(QStringLiteral("the bar changed %1 ms after the click").arg(barAt)));
        QVERIFY2(!listedWhenTheBarChanged, "the bar waited for the folder's listing");
        QCOMPARE(shows(w.get(), big), QString());
    }
    // Clicking a crumb and then Back: Back goes to where the view was (the sub-folder) and the bar names exactly that, then back again.
    void clickingACrumbThenBackLeavesOnlyTheCurrentPath() {
        auto w = openAt(lightPalette(), dir(QStringLiteral("Alfa")));
        w->activateWindow();
        const QString outer = dir(QStringLiteral("Alfa")), inner = dir(QStringLiteral("Alfa/sub1"));
        enter(w.get(), QStringLiteral("sub1"), QStringLiteral("enter"));
        QTRY_COMPARE(shows(w.get(), inner), QString());
        auto segs = segmentsOf(barOf(w.get()));
        QToolButton* alfa = segs[segs.size() - 2];
        QTest::mouseClick(alfa, Qt::LeftButton, {}, labelPoint(alfa));
        QTRY_VERIFY(w->currentPage()->path() == Fm::FilePath::fromLocalPath(outer.toUtf8().constData()));
        QTest::qWait(200);
        QTest::mouseClick(w->findChild<QToolButton*>(QStringLiteral("explorerBack")), Qt::LeftButton);
        QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), inner), QString(), 3000);
        QTest::mouseClick(w->findChild<QToolButton*>(QStringLiteral("explorerBack")), Qt::LeftButton);
        QTRY_COMPARE_WITH_TIMEOUT(shows(w.get(), outer), QString(), 3000);
        QTest::qWait(300);
        QCOMPARE(shows(w.get(), outer), QString());
        QVERIFY2(crumbs(w.get()).endsWith(tail(outer, 1)), qPrintable(crumbs(w.get())));
    }
    void losingFocusRestoresTheBreadcrumb() {
        auto w = openAt(darkPalette(), dir(QStringLiteral("Alfa")));
        auto* bar = barOf(w.get());
        const auto before = w->currentPage()->path();
        QTest::mouseClick(bar, Qt::LeftButton, {}, emptyPoint(bar));
        QLineEdit* edit = nullptr;
        QTRY_VERIFY((edit = bar->findChild<QLineEdit*>()) != nullptr && edit->hasFocus());
        auto* search = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch")); QVERIFY(search);
        search->setFocus();
        QTRY_VERIFY(bar->findChild<QLineEdit*>() == nullptr);
        QTRY_VERIFY(areaOf(bar)->isVisible());
        QVERIFY(w->currentPage()->path() == before);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    const QByteArray noBus = QByteArray("unix:path=") + QByteArray((config.path() + QStringLiteral("/no-session-bus")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", noBus);
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + QStringLiteral("/state")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("addressbar-test"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    AddressBarTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_addressbar.moc"
