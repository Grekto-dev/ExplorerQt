// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 5, item B: Folder Options > General > "Mostrar o número de itens e o espaço livre na barra de status" (Show the number of items and the free space in the status bar).
// The centred text is the centre of the WHOLE window (not of the room left between the other items), measured in pixels at three window
// widths and (through the CTest entries) three device pixel ratios; the free space comes from a worker thread.
#include "application.h"
#include "explorerfreespace.h"
#include "explorerwindowshape.h"
#include "explorericons.h"
#include "explorerstyle_nav.h"
#include "mainwindow.h"
#include "statusbar.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>

#include <QtTest>
#include <QApplication>
#include <QImage>
#include <QDir>
#include <QLabel>
#include <QPalette>
#include <QTemporaryDir>
#include <QThread>
#include <QToolButton>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <sys/resource.h>

using namespace PCManFM;
using Info = ExplorerFreeSpace::Info;

namespace {
Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
constexpr qulonglong kGiB = 1024ull * 1024 * 1024;
constexpr qulonglong k52_5 = kGiB * 105 / 2;   // 52,5 GB

void setScheme(bool dark) {
    QPalette p = QApplication::palette();
    if(dark) {
        p.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); p.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); p.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
    } else {
        p.setColor(QPalette::Window, QColor(0xf3, 0xf3, 0xf3)); p.setColor(QPalette::WindowText, QColor(0x1b, 0x1b, 0x1b));
        p.setColor(QPalette::Base, Qt::white); p.setColor(QPalette::Text, QColor(0x1b, 0x1b, 0x1b));
    }
    QApplication::setPalette(p);
    ExplorerIcons::installTheme();
}

// The fake drive: every folder answers from this table (path -> free bytes) on the worker thread; a missing path = no capacity.
struct FakeDrives {
    std::mutex m;
    QHash<QString, qulonglong> free;
    QHash<QString, int> delayMs;
    QStringList asked;                   // every path the worker was asked about, in order
    QList<Qt::HANDLE> threads;
    Info answer(const QString& where) {
        std::lock_guard<std::mutex> lock(m);
        asked << where;
        threads << QThread::currentThreadId();
        Info out;
        if(delayMs.contains(where)) QThread::msleep(unsigned(delayMs.value(where)));
        if(free.contains(where)) { out.valid = true; out.freeBytes = free.value(where); out.totalBytes = free.value(where) * 2; }
        return out;
    }
};

// A drive that never answers (a dead NFS/FUSE mount): every path under /hung blocks until released; anything else answers at once.
// The worker that waits here is a detached thread of the code under test: it must be GONE from this object before the object dies (the tests keep it
// on their stack), so the destructor releases and waits for every worker still inside answer(). Without that the worker woke up in a mutex/condition
// variable whose stack slot the next test step already reused (SIGSEGV / glibc "mutex->__data.__owner == 0" abort, about one run in ten under load).
std::atomic<int> g_hungAfterDeath{0};   // workers that were still running in answer() when their HungDrives was gone (must stay 0)
struct HungDrives {
    std::mutex m;
    std::condition_variable cv;
    bool released = false;
    bool hungAnswersValid = false;      // a released stuck call answers with a real capacity (to prove a late answer is not delivered)
    int inside = 0;                     // workers currently in answer()
    int lingerMs = 0;                   // test knob: how long a woken worker keeps running before it leaves answer()
    QHash<QString, int> calls;
    const std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
    ~HungDrives() {
        release();
        { std::unique_lock<std::mutex> lock(m); cv.wait(lock, [&] { return inside == 0; }); }
        alive->store(false);
    }
    Info answer(const QString& where) {
        std::unique_lock<std::mutex> lock(m);
        ++calls[where];
        ++inside;
        const bool hungPath = where.startsWith(QStringLiteral("/hung"));
        const auto stillThere = alive;                  // the one thing a worker may look at once this object is gone
        const int linger = lingerMs;
        if(hungPath) cv.wait_for(lock, std::chrono::seconds(25), [&] { return released; });
        if(hungPath && linger > 0) {
            lock.unlock();
            QThread::msleep(unsigned(linger));
            if(!stillThere->load()) { ++g_hungAfterDeath; return Info(); }   // the object is gone: touch nothing of it
            lock.lock();
        }
        Info out;
        if(!hungPath || hungAnswersValid) { out.valid = true; out.freeBytes = kGiB; out.totalBytes = 2 * kGiB; }
        --inside;
        cv.notify_all();
        return out;
    }
    int count(const QString& where) { std::lock_guard<std::mutex> lock(m); return calls.value(where); }
    void release() { { std::lock_guard<std::mutex> lock(m); released = true; } cv.notify_all(); }
};
}   // namespace

class StatusInfoTest : public QObject {
    Q_OBJECT
    QPalette original_;
    FakeDrives drives_;

    static StatusBar* barOf(MainWindow& w) { return w.findChild<StatusBar*>(); }
    static ExplorerFreeSpace* spaceOf(MainWindow& w) { return w.findChild<ExplorerFreeSpace*>(); }
    void useFakeDrives() {
        ExplorerFreeSpace::setTimings(20, 0, 60);
        ExplorerFreeSpace::setQueryOverride([this](const QString& where) { return drives_.answer(where); });
    }
    static void enable(MainWindow& w, bool on) {
        auto& settings = static_cast<Application*>(qApp)->settings();
        settings.setCenteredStatusInfo(on);
        w.updateFromSettings(settings);
    }
    QString centerText(MainWindow& w) { auto* b = barOf(w); return b->centerLabel()->isVisible() ? b->centerFullText() : QString(); }

    // Horizontal ink extent [first,last] (device px) of what differs from the dominant colour inside `roi` (device px) of `img`.
    struct Ink { bool any = false; int first = 0, last = 0; double centre = 0; };
    static Ink inkOf(const QImage& img, QRect roi) {
        roi = roi.intersected(img.rect());
        QHash<QRgb, int> freq; QRgb bg = 0; int best = 0;
        for(int y = roi.top(); y <= roi.bottom(); ++y) for(int x = roi.left(); x <= roi.right(); ++x) { const QRgb c = img.pixel(x, y) & 0xffffff; if(++freq[c] > best) { best = freq[c]; bg = c; } }
        Ink ink;
        for(int x = roi.left(); x <= roi.right(); ++x) {
            for(int y = roi.top(); y <= roi.bottom(); ++y) {
                const QRgb c = img.pixel(x, y);
                if(qAbs(qRed(c) - qRed(bg)) + qAbs(qGreen(c) - qGreen(bg)) + qAbs(qBlue(c) - qBlue(bg)) > 90) {
                    if(!ink.any) { ink.any = true; ink.first = x; }
                    ink.last = x;
                    break;
                }
            }
        }
        if(ink.any) ink.centre = (ink.first + ink.last + 1) / 2.0;
        return ink;
    }
    static void show(MainWindow& w, int width) {
        w.resize(width, 640);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.activateWindow();
        QTest::qWait(60);
    }

private Q_SLOTS:
    void initTestCase() {
        original_ = QApplication::palette();
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        qRegisterMetaType<PCManFM::ExplorerFreeSpace::Info>();
    }
    void init() { ExplorerFreeSpace::setTimings(0, 0, 0); ExplorerFreeSpace::setQueryOverride(nullptr); drives_.free.clear(); drives_.delayMs.clear(); drives_.asked.clear(); drives_.threads.clear(); }
    void cleanup() {
        static_cast<Application*>(qApp)->settings().setCenteredStatusInfo(false);
        for(QWidget* t : QApplication::topLevelWidgets()) if(qobject_cast<MainWindow*>(t)) { t->close(); t->deleteLater(); }
        QTest::qWait(30);
        QApplication::setPalette(original_);
        ExplorerFreeSpace::setQueryOverride(nullptr);
        ExplorerFreeSpace::resumeDelivering();
        ExplorerFreeSpace::setTimings(0, 0, 0);
    }

    // ---- the text ------------------------------------------------------------------------------------------------------------
    void centredTextRules() {
        QCOMPARE(explorerStatusCenteredText(QStringLiteral("9 itens"), {}, qint64(k52_5)), QStringLiteral("9 itens, 52,5 GB livres"));
        QCOMPARE(explorerStatusCenteredText(QStringLiteral("1 item"), {}, qint64(k52_5)), QStringLiteral("1 item, 52,5 GB livres"));
        QCOMPARE(explorerStatusCenteredText(QStringLiteral("0 itens"), {}, 0), QStringLiteral("0 itens, 0 bytes livres"));
        // with a selection the selection replaces the total, its size in parentheses (what the bar shows today as "2 itens selecionados  1,2 MB")
        QCOMPARE(explorerStatusCenteredText(QStringLiteral("9 itens"), explorerStatusSelectionText(2, 1258291, true), qint64(k52_5)), QStringLiteral("2 itens selecionados (1,20 MB), 52,5 GB livres"));
        QCOMPARE(explorerStatusCenteredText(QStringLiteral("9 itens"), explorerStatusSelectionText(1, 90 * 1024, true), qint64(k52_5)), QStringLiteral("1 item selecionado (90,0 KB), 52,5 GB livres"));
        QCOMPARE(explorerStatusCenteredText(QStringLiteral("9 itens"), explorerStatusSelectionText(3, 0, false), qint64(k52_5)), QStringLiteral("3 itens selecionados, 52,5 GB livres"));   // a folder is selected: no size
        // no capacity (virtual folder, network without size): the space is left out, nothing else changes
        QCOMPARE(explorerStatusCenteredText(QStringLiteral("9 itens"), {}, -1), QStringLiteral("9 itens"));
        QCOMPARE(explorerStatusCenteredText(QStringLiteral("9 itens"), explorerStatusSelectionText(2, 100, true), -1), QStringLiteral("2 itens selecionados (100 bytes)"));
        QCOMPARE(explorerStatusCenteredText({}, {}, qint64(k52_5)), QStringLiteral("52,5 GB livres"));
        // the size is the app's one formatter
        QCOMPARE(explorerStatusCenteredText(QStringLiteral("1 item"), {}, qint64(1536)), QStringLiteral("1 item, 1,50 KB livres"));
    }

    // ---- the option is off by default and then the bar is exactly what it was ---------------------------------------------------
    void offByDefaultLeavesTheBarAsItWas() {
        QTemporaryDir fx; QVERIFY(fx.isValid());
        for(int i = 0; i < 3; ++i) QVERIFY(QFile(fx.filePath(QStringLiteral("f%1.txt").arg(i))).open(QIODevice::WriteOnly));
        QVERIFY(!static_cast<Application*>(qApp)->settings().centeredStatusInfo());
        MainWindow w(fp(fx.path()));
        show(w, 1000);
        auto* bar = barOf(w);
        QVERIFY(bar);
        QVERIFY(!bar->centeredInfo());
        QVERIFY(!bar->centerLabel()->isVisible());
        auto* total = bar->findChild<QLabel*>(QStringLiteral("explorerStatusTotal"));
        QVERIFY(total);
        QTRY_COMPARE(total->text(), QStringLiteral("3 itens"));
        QVERIFY(total->isVisible());
        QVERIFY(total->mapTo(bar, QPoint(0, 0)).x() < 40);                         // still at the left
        QVERIFY(spaceOf(w) && !spaceOf(w)->active());                              // and nothing asks the drive
    }

    // ---- the centre of the window, in pixels, 3 widths x 2 schemes (x DPR through the CTest entries) -----------------------------
    void centredOnTheWholeWindow_data() {
        QTest::addColumn<int>("width"); QTest::addColumn<bool>("dark");
        for(const int width : {700, 1104, 1600}) for(const bool dark : {false, true}) QTest::newRow(qPrintable(QStringLiteral("%1px %2").arg(width).arg(dark ? QStringLiteral("escuro") : QStringLiteral("claro")))) << width << dark;
    }
    void centredOnTheWholeWindow() {
        QFETCH(int, width); QFETCH(bool, dark);
        setScheme(dark);
        useFakeDrives();
        QTemporaryDir fx; QVERIFY(fx.isValid());
        for(int i = 0; i < 9; ++i) QVERIFY(QFile(fx.filePath(QStringLiteral("f%1.txt").arg(i))).open(QIODevice::WriteOnly));
        drives_.free.insert(fx.path(), k52_5);
        MainWindow w(fp(fx.path()));
        enable(w, true);
        show(w, width);
        auto* bar = barOf(w);
        QVERIFY(bar && bar->centeredInfo());
        QTRY_COMPARE(centerText(w), QStringLiteral("9 itens, 52,5 GB livres"));
        QTest::qWait(60);
        // the left texts gave way
        QVERIFY(!bar->findChild<QLabel*>(QStringLiteral("explorerStatusTotal"))->isVisible());
        auto* label = bar->centerLabel();
        QVERIFY(label->isVisible());
        QCOMPARE(label->text(), QStringLiteral("9 itens, 52,5 GB livres"));        // wide enough: not elided
        // geometry: the label's centre is the bar's centre, which is the centre of the VISIBLE window (with a shadow margin around it the window
        // widget is larger than what is drawn: both margins are equal, so the visible centre is the widget's too, but it is the visible frame we measure)
        const bool shadow = qgetenv("EXPLORER_WINDOW_SHADOW") == "1";
        const QRect visible = ExplorerWindowShapeController::visibleFrame(&w);
        if(shadow) {
            auto* shape = ExplorerWindowShapeController::of(&w);
            QVERIFY2(shape && shape->margin() > 0, "the shadow variant did not get its shadow margin");
            QVERIFY(visible.width() < w.width());
        }
        const double visibleCentre = visible.x() + visible.width() / 2.0;
        const QPoint barOrigin = bar->mapTo(&w, QPoint(0, 0));
        QVERIFY2(qAbs(barOrigin.x() + bar->width() / 2.0 - visibleCentre) <= 1.0, qPrintable(QStringLiteral("the bar is not centred on the visible window: x %1 w %2 visible centre %3").arg(barOrigin.x()).arg(bar->width()).arg(visibleCentre)));
        const double labelCentre = label->x() + label->width() / 2.0;
        QVERIFY2(qAbs(labelCentre - bar->width() / 2.0) <= 0.5, qPrintable(QStringLiteral("label centre %1 bar centre %2").arg(labelCentre).arg(bar->width() / 2.0)));
        // pixels of the real window: the text's ink is centred on the visible window (<= 1.5 logical px: side bearings of the first/last glyph)
        const QImage shot = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const double d = shot.devicePixelRatio() > 0 ? shot.devicePixelRatio() : 1.0;
        const QRect roi(qRound((barOrigin.x() + label->x() - 2) * d), qRound((barOrigin.y() + 2) * d), qRound((label->width() + 4) * d), qRound((bar->height() - 4) * d));
        const Ink ink = inkOf(shot, roi);
        QVERIFY2(ink.any, "no text ink found in the centred label");
        const double windowCentre = visibleCentre * d;
        QVERIFY2(qAbs(ink.centre - windowCentre) <= 1.5 * d, qPrintable(QStringLiteral("ink centre %1 px, visible window centre %2 px (dpr %3, width %4)").arg(ink.centre).arg(windowCentre).arg(d).arg(width)));
        // it is not the centre of the free room between the other items: that would be to the left of the window centre by (modeButtons - margin) / 2
        QVERIFY(qAbs(ink.centre - windowCentre) < 0.75 * (2 * kExplorerStatusButtonSize - 11) / 2.0 * d + 1);
        // no overlap with the mode buttons at the right, nor with the left margin
        auto* details = bar->findChild<QToolButton*>(QStringLiteral("explorerStatusDetails"));
        QVERIFY(details);
        QVERIFY2(label->geometry().right() < details->mapTo(bar, QPoint(0, 0)).x(), "the centred text overlaps the mode buttons");
        QVERIFY(label->x() >= 11);
        // the same text is vertically where the left texts sat (same lift): same row range as the total label would use
        QVERIFY(label->height() == bar->height());
    }
    // A wider/narrower window keeps it centred (the live resize, not just the first layout)
    void staysCentredWhileTheWindowIsResized() {
        useFakeDrives();
        QTemporaryDir fx; QVERIFY(fx.isValid());
        drives_.free.insert(fx.path(), k52_5);
        MainWindow w(fp(fx.path()));
        enable(w, true);
        show(w, 800);
        auto* bar = barOf(w);
        QTRY_VERIFY(bar->centerFullText().contains(QStringLiteral("GB livres")));
        for(const int width : {1200, 640, 900}) {
            w.resize(width, 640);
            QTest::qWait(60);
            QVERIFY2(qAbs(bar->centerLabel()->x() + bar->centerLabel()->width() / 2.0 - bar->width() / 2.0) <= 0.5, qPrintable(QString::number(width)));
        }
    }

    // ---- selection --------------------------------------------------------------------------------------------------------------
    void withASelectionItShowsTheSelectionAndTheSpace() {
        useFakeDrives();
        QTemporaryDir fx; QVERIFY(fx.isValid());
        for(int i = 0; i < 4; ++i) { QFile f(fx.filePath(QStringLiteral("f%1.txt").arg(i))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(1024 * 1024 * (i + 1) / 2, 'x')); }
        drives_.free.insert(fx.path(), k52_5);
        MainWindow w(fp(fx.path()));
        enable(w, true);
        show(w, 1000);
        QTRY_COMPARE(centerText(w), QStringLiteral("4 itens, 52,5 GB livres"));
        auto* view = w.currentPage()->folderView();
        view->childView()->selectAll();
        QTRY_VERIFY2(centerText(w).startsWith(QStringLiteral("4 itens selecionados (")), qPrintable(centerText(w)));
        QVERIFY(centerText(w).endsWith(QStringLiteral("), 52,5 GB livres")));
        view->childView()->clearSelection();
        QTRY_COMPARE(centerText(w), QStringLiteral("4 itens, 52,5 GB livres"));
    }
    void oneItemIsSingular() {
        useFakeDrives();
        QTemporaryDir fx; QVERIFY(fx.isValid());
        QVERIFY(QFile(fx.filePath(QStringLiteral("only.txt"))).open(QIODevice::WriteOnly));
        drives_.free.insert(fx.path(), k52_5);
        MainWindow w(fp(fx.path()));
        enable(w, true);
        show(w, 1000);
        QTRY_COMPARE(centerText(w), QStringLiteral("1 item, 52,5 GB livres"));
    }

    // ---- free space: follows the folder, drops stale answers, never on the GUI thread, virtual folders omit it -------------------------
    void followsTheFolderAndTheDrive() {
        useFakeDrives();
        QTemporaryDir a, b; QVERIFY(a.isValid() && b.isValid());
        drives_.free.insert(a.path(), k52_5);
        drives_.free.insert(b.path(), 3 * kGiB);
        MainWindow w(fp(a.path()));
        enable(w, true);
        show(w, 1000);
        QTRY_VERIFY(centerText(w).endsWith(QStringLiteral("52,5 GB livres")));
        w.chdir(fp(b.path()));
        QTRY_VERIFY2(centerText(w).endsWith(QStringLiteral("3,00 GB livres")), qPrintable(centerText(w)));
        QVERIFY(drives_.asked.contains(a.path()) && drives_.asked.contains(b.path()));
    }
    void aSlowAnswerForThePreviousFolderIsDropped() {
        useFakeDrives();
        QTemporaryDir slow, fast; QVERIFY(slow.isValid() && fast.isValid());
        drives_.free.insert(slow.path(), 99 * kGiB);
        drives_.delayMs.insert(slow.path(), 400);
        drives_.free.insert(fast.path(), 7 * kGiB);
        ExplorerFreeSpace space;
        QList<Info> seen;
        connect(&space, &ExplorerFreeSpace::changed, this, [&](const Info& i) { seen << i; });
        space.setActive(true);
        space.setLocation(slow.path());
        QTest::qWait(60);                                   // the slow query is running now
        space.setLocation(fast.path());
        QTRY_VERIFY(space.info().valid && space.info().freeBytes == 7 * kGiB);
        QTest::qWait(600);                                  // the slow answer arrives after the folder changed
        QCOMPARE(space.info().freeBytes, 7 * kGiB);         // ...and is ignored
        for(const Info& i : seen) QVERIFY2(!i.valid || i.freeBytes != 99 * kGiB, "a stale answer was shown");
    }
    void theQueryNeverRunsOnTheGuiThread() {
        useFakeDrives();
        QTemporaryDir fx; QVERIFY(fx.isValid());
        drives_.free.insert(fx.path(), kGiB);
        ExplorerFreeSpace space;
        space.setActive(true);
        space.setLocation(fx.path());
        QTRY_VERIFY(space.info().valid);
        QVERIFY(!drives_.threads.isEmpty());
        for(Qt::HANDLE t : drives_.threads) QVERIFY2(t != QThread::currentThreadId(), "the free space was asked on the GUI thread");
        // and the GUI thread is not blocked by a slow drive: the event loop keeps running while it answers
        drives_.delayMs.insert(fx.path(), 500);
        QTemporaryDir other; QVERIFY(other.isValid());
        drives_.free.insert(other.path(), kGiB); drives_.delayMs.insert(other.path(), 500);
        QElapsedTimer t; t.start();
        space.setLocation(other.path());
        int ticks = 0;
        QTimer tick; tick.setInterval(20); connect(&tick, &QTimer::timeout, this, [&] { ++ticks; }); tick.start();
        QTest::qWait(300);
        QVERIFY2(ticks >= 8, qPrintable(QStringLiteral("the event loop ran only %1 ticks in 300 ms").arg(ticks)));
    }
    void quickFolderChangesAreDebouncedIntoOneQuery() {
        useFakeDrives();
        ExplorerFreeSpace::setTimings(80, 0, 60);
        QTemporaryDir fx[5]; for(auto& d : fx) { QVERIFY(d.isValid()); drives_.free.insert(d.path(), kGiB); }
        ExplorerFreeSpace space;
        space.setActive(true);
        for(auto& d : fx) { space.setLocation(d.path()); QTest::qWait(10); }
        QTRY_VERIFY(space.info().valid);
        QTest::qWait(200);
        QCOMPARE(drives_.asked.size(), 1);
        QCOMPARE(drives_.asked.first(), fx[4].path());
        // refresh() requests are coalesced as well
        drives_.asked.clear();
        for(int i = 0; i < 6; ++i) space.refresh();
        QTest::qWait(400);
        QCOMPARE(drives_.asked.size(), 1);
    }
    void refreshesPeriodicallyWhileActive() {
        ExplorerFreeSpace::setTimings(10, 120, 20);
        ExplorerFreeSpace::setQueryOverride([this](const QString& w) { return drives_.answer(w); });
        QTemporaryDir fx; QVERIFY(fx.isValid());
        drives_.free.insert(fx.path(), kGiB);
        ExplorerFreeSpace space;
        space.setActive(true);
        space.setLocation(fx.path());
        QTRY_VERIFY(drives_.asked.size() >= 3);             // the first answer plus the periodic ones
        const qulonglong before = space.info().freeBytes;
        drives_.free[fx.path()] = 2 * kGiB;                  // the drive changed meanwhile
        QTRY_COMPARE(space.info().freeBytes, 2 * kGiB);
        QVERIFY(before == kGiB);
        space.setActive(false);                              // inactive: nothing more is asked, the answer is gone
        QVERIFY(!space.info().valid);
        const int n = drives_.asked.size();
        QTest::qWait(400);
        QCOMPARE(drives_.asked.size(), n);
    }
    void virtualFoldersAreNeverAskedAndShowNoSpace() {
        QVERIFY(ExplorerFreeSpace::isVirtualLocation(QString()));
        for(const char* uri : {"computer:///", "trash:///", "search://x/", "recent:///", "network:///", "burn:///", "x-desktop-private:///"}) QVERIFY2(ExplorerFreeSpace::isVirtualLocation(QString::fromLatin1(uri)), uri);
        QVERIFY(!ExplorerFreeSpace::isVirtualLocation(QStringLiteral("/home/user")));
        QVERIFY(!ExplorerFreeSpace::isVirtualLocation(QStringLiteral("smb://server/share")));
        QVERIFY(!ExplorerFreeSpace::query(QStringLiteral("computer:///")).valid);
        QVERIFY(!ExplorerFreeSpace::query(QStringLiteral("trash:///")).valid);
        QVERIFY(!ExplorerFreeSpace::query(QString()).valid);
        // in a window: This PC shows the count and no space, and the drive is not asked about it
        useFakeDrives();
        QTemporaryDir fx; QVERIFY(fx.isValid());
        drives_.free.insert(fx.path(), k52_5);
        MainWindow w(fp(fx.path()));
        enable(w, true);
        show(w, 1000);
        QTRY_VERIFY(centerText(w).endsWith(QStringLiteral("GB livres")));
        drives_.asked.clear();
        w.chdir(Fm::FilePath::fromUri("computer:///"));
        QTRY_VERIFY(w.currentPage() && w.currentPage()->isComputerPage());
        QTRY_VERIFY2(!centerText(w).isEmpty() && !centerText(w).contains(QStringLiteral("livres")), qPrintable(centerText(w)));
        QTest::qWait(200);
        QVERIFY2(drives_.asked.isEmpty(), qPrintable(drives_.asked.join(QLatin1Char(' '))));
        w.chdir(fp(fx.path()));                              // and back to a real folder: the space returns
        QTRY_VERIFY(centerText(w).endsWith(QStringLiteral("52,5 GB livres")));
    }
    void aDriveWithoutCapacityOmitsTheSpace() {
        // the real query on a filesystem that reports no size (procfs): nothing to show
        QVERIFY(!ExplorerFreeSpace::query(QStringLiteral("/proc/self")).valid);
        // the real query on the fixture's own drive answers with sane numbers
        QTemporaryDir fx; QVERIFY(fx.isValid());
        const Info real = ExplorerFreeSpace::query(fx.path());
        QVERIFY(real.valid);
        QVERIFY(real.totalBytes > 0 && real.freeBytes <= real.totalBytes);
        // a fake drive without capacity: the line is the count alone
        useFakeDrives();
        MainWindow w(fp(fx.path()));
        QVERIFY(QFile(fx.filePath(QStringLiteral("a.txt"))).open(QIODevice::WriteOnly));
        enable(w, true);
        show(w, 1000);
        QTRY_COMPARE(centerText(w), QStringLiteral("1 item"));
    }

    // ---- narrow window: elided with the full text as tooltip, never over the buttons ---------------------------------------------------
    void aNarrowBarElidesInTheMiddleWithATooltip() {
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        show(w, 700);
        StatusBar bar;                                       // standalone bar: any width, the real widget
        bar.resize(260, 24);
        bar.setCenteredInfo(true);
        bar.setStatus(QStringLiteral("123.456 itens"), explorerStatusSelectionText(123456, 123456789, true));
        bar.setFreeSpace(qint64(k52_5));
        bar.show();
        QVERIFY(QTest::qWaitForWindowExposed(&bar));
        auto* label = bar.centerLabel();
        const QString full = bar.centerFullText();
        QVERIFY2(full.contains(QStringLiteral("GB livres")), qPrintable(full));
        QVERIFY2(label->text() != full && label->text().contains(QChar(0x2026)), qPrintable(label->text()));
        QCOMPARE(label->toolTip(), full);
        QCOMPARE(label->property("textFitFullText").toString(), full);
        const int dots = label->text().indexOf(QChar(0x2026));
        QVERIFY(dots > 0 && dots < label->text().size() - 1);   // in the middle
        QVERIFY(label->x() >= 11);
        auto* details = bar.findChild<QToolButton*>(QStringLiteral("explorerStatusDetails"));
        QVERIFY(label->geometry().right() < details->mapTo(&bar, QPoint(0, 0)).x());
        QVERIFY2(qAbs(label->x() + label->width() / 2.0 - bar.width() / 2.0) <= 0.5, "even elided it is centred");
        QVERIFY(QFontMetricsF(label->font()).horizontalAdvance(label->text()) <= label->width() + 0.5);   // what is painted fits its label
    }

    // ---- security review (free space): a hung mount must not take the free space away from every window --------------------------------
    void aHungDriveDoesNotLeaveOtherWindowsWithoutFreeSpace() {
        HungDrives hung;
        ExplorerFreeSpace::setTimings(20, 0, 60);
        ExplorerFreeSpace::setQueryOverride([&hung](const QString& w) { return hung.answer(w); });
        ExplorerFreeSpace dead, healthy;
        dead.setActive(true);
        dead.setLocation(QStringLiteral("/hung/a"));
        QTRY_VERIFY_WITH_TIMEOUT(hung.count(QStringLiteral("/hung/a")) == 1, 3000);      // the query is stuck in the dead mount
        healthy.setActive(true);
        healthy.setLocation(QStringLiteral("/fast/b"));
        QTRY_VERIFY_WITH_TIMEOUT(healthy.info().valid, 3000);                            // one stuck thread must not starve the others
        QCOMPARE(healthy.info().freeBytes, kGiB);
        hung.release();
        ExplorerFreeSpace::setQueryOverride(nullptr);
    }
    // The crash this suite used to show (one run in ten under load): the test returned while the stuck worker was still waking up inside its own
    // helper. Forced here with a worker that keeps running 150 ms after it was released: the helper must wait for it before it dies, so the worker is
    // never left running in an object that is gone. (Before the helper waited, this counted one such worker, every time.)
    void aStuckWorkerIsGoneFromTheTestStateBeforeThatStateDies() {
        g_hungAfterDeath = 0;
        {
            HungDrives hung;
            hung.lingerMs = 150;
            ExplorerFreeSpace::setTimings(20, 0, 60);
            ExplorerFreeSpace::setQueryOverride([&hung](const QString& w) { return hung.answer(w); });
            ExplorerFreeSpace dead;
            dead.setActive(true);
            dead.setLocation(QStringLiteral("/hung/late"));
            QTRY_VERIFY_WITH_TIMEOUT(hung.count(QStringLiteral("/hung/late")) == 1, 3000);
            hung.release();                                  // the worker wakes up and lingers; the scope ends right now
        }
        QTest::qWait(400);                                   // long enough for a lingering worker to look back
        QCOMPARE(g_hungAfterDeath.load(), 0);
        ExplorerFreeSpace::setQueryOverride(nullptr);
    }
    // Events of a stuck query, in every order against its owner: the worker returns after the owner window is gone (nothing is delivered to a dead
    // object, the worker slot comes back) ...
    void aWorkerThatReturnsAfterItsOwnerIsGoneFreesItsSlotAndDeliversToNobody() {
        HungDrives hung;
        hung.hungAnswersValid = true;
        ExplorerFreeSpace::setTimings(20, 0, 60);
        ExplorerFreeSpace::setQueryOverride([&hung](const QString& w) { return hung.answer(w); });
        const int before = ExplorerFreeSpace::workersOut();
        auto* gone = new ExplorerFreeSpace;
        gone->setActive(true);
        gone->setLocation(QStringLiteral("/hung/owner-gone"));
        QTRY_VERIFY_WITH_TIMEOUT(hung.count(QStringLiteral("/hung/owner-gone")) == 1, 3000);
        QCOMPARE(ExplorerFreeSpace::workersOut(), before + 1);
        delete gone;                                         // the window closes while its query is stuck in the mount
        hung.release();
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerFreeSpace::workersOut(), before, 3000);
        QTest::qWait(60);                                    // the queued hand-over runs now, against nobody
        ExplorerFreeSpace healthy;
        healthy.setActive(true);
        healthy.setLocation(QStringLiteral("/fast/after-owner-gone"));
        QTRY_VERIFY_WITH_TIMEOUT(healthy.info().valid, 3000);
        ExplorerFreeSpace::setQueryOverride(nullptr);
    }
    // ... and after the application began to be destroyed: the late worker posts nothing to the application object (it may be mid-destruction).
    void aWorkerThatReturnsAfterShutdownBeganPostsNothing() {
        HungDrives hung;
        hung.hungAnswersValid = true;
        ExplorerFreeSpace::setTimings(20, 0, 60);
        ExplorerFreeSpace::setQueryOverride([&hung](const QString& w) { return hung.answer(w); });
        const int before = ExplorerFreeSpace::workersOut();
        ExplorerFreeSpace space;
        QList<Info> seen;
        connect(&space, &ExplorerFreeSpace::changed, this, [&](const Info& i) { seen << i; });
        space.setActive(true);
        space.setLocation(QStringLiteral("/hung/shutdown"));
        QTRY_VERIFY_WITH_TIMEOUT(hung.count(QStringLiteral("/hung/shutdown")) == 1, 3000);
        ExplorerFreeSpace::stopDelivering();                 // what the application's post routine does when it starts to go away
        hung.release();
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerFreeSpace::workersOut(), before, 3000);
        QTest::qWait(100);
        ExplorerFreeSpace::resumeDelivering();
        QVERIFY2(seen.isEmpty() && !space.info().valid, "a worker that came back after the shutdown began still delivered its answer");
        ExplorerFreeSpace::setQueryOverride(nullptr);
    }
    void aHungQueryIsGivenUpOnAndNeverQueuedTwiceForTheSamePath() {
        HungDrives hung;
        ExplorerFreeSpace::setTimings(20, 0, 60);
        ExplorerFreeSpace::setQueryTimeout(300);
        ExplorerFreeSpace::setQueryOverride([&hung](const QString& w) { return hung.answer(w); });
        ExplorerFreeSpace space;
        QList<Info> seen;
        connect(&space, &ExplorerFreeSpace::changed, this, [&](const Info& i) { seen << i; });
        space.setActive(true);
        space.setLocation(QStringLiteral("/hung/x"));
        QTRY_VERIFY_WITH_TIMEOUT(hung.count(QStringLiteral("/hung/x")) == 1, 3000);
        for(int i = 0; i < 6; ++i) { space.refresh(); QTest::qWait(90); }                // the folder keeps changing / the timer keeps ticking
        QCOMPARE(hung.count(QStringLiteral("/hung/x")), 1);                              // ...but nothing new is started for a path that is still stuck
        QVERIFY(!space.info().valid);                                                    // no free space shown for the stuck drive
        hung.release();
        QTest::qWait(500);                                                               // the stuck call returns now: at most ONE re-ask, not one per refresh()
        QVERIFY2(hung.count(QStringLiteral("/hung/x")) <= 2, qPrintable(QString::number(hung.count(QStringLiteral("/hung/x")))));
        // and the window recovers when it goes to a healthy folder
        space.setLocation(QStringLiteral("/fast/y"));
        QTRY_VERIFY_WITH_TIMEOUT(space.info().valid, 3000);
        ExplorerFreeSpace::setQueryTimeout(0);
        ExplorerFreeSpace::setQueryOverride(nullptr);
    }
    // std::thread can throw (the per-user process limit, memory): the query then never ran, so its slot (running_, g_workers) must be given back.
    // Otherwise a few failures leave the window without free space for good (the path looks "still running", the 8 worker slots look taken).
    void aThreadThatCannotBeStartedGivesItsSlotBack() {
        HungDrives hung;
        ExplorerFreeSpace::setTimings(20, 0, 60);
        ExplorerFreeSpace::setQueryOverride([&hung](const QString& w) { return hung.answer(w); });
        struct rlimit saved;
        QVERIFY(getrlimit(RLIMIT_NPROC, &saved) == 0);
        struct rlimit none = saved; none.rlim_cur = 1;        // every new thread of this user fails with EAGAIN
        QList<ExplorerFreeSpace*> failing;
        QVERIFY(setrlimit(RLIMIT_NPROC, &none) == 0);
        for(int i = 0; i < 12; ++i) {                            // more than the 8 slots: a leak would exhaust them
            auto* space = new ExplorerFreeSpace;
            failing << space;
            space->setActive(true);
            space->setLocation(QStringLiteral("/fail/%1").arg(i));
        }
        QTest::qWait(250);                                       // every debounce fired: start() hit the failure
        QVERIFY(setrlimit(RLIMIT_NPROC, &saved) == 0);
        for(auto* space : failing) QVERIFY(!space->info().valid);
        ExplorerFreeSpace healthy;
        healthy.setActive(true);
        healthy.setLocation(QStringLiteral("/fast/after-failure"));
        QTRY_VERIFY_WITH_TIMEOUT(healthy.info().valid, 3000);   // a new query still finds a free slot
        // and a window whose start failed asks again for the SAME path (its running_ entry was removed)
        failing.first()->refresh();
        QTRY_VERIFY_WITH_TIMEOUT(hung.count(QStringLiteral("/fail/0")) == 1, 3000);
        hung.release();
        qDeleteAll(failing);
        ExplorerFreeSpace::setQueryOverride(nullptr);
    }
    // The remote query is bounded by a watchdog thread; if THAT thread cannot be started (the per-user process limit) the application must not abort
    // (this library has no exceptions: a failing std::thread terminates the whole process). The query answers "no capacity" instead, and the
    // watchdog threads of the queries that did run leave once the call is over (they are detached, none is joined).
    void theRemoteQueryWithoutAWatchdogThreadAnswersNoCapacityInsteadOfAborting() {
        const QString remote = QStringLiteral("w5zunknown://host.invalid/share");   // no handler: GIO answers at once (after the first call set GIO up)
        QVERIFY(!ExplorerFreeSpace::query(remote).valid);                          // warm-up: GIO may start its own helper threads here, once
        const auto threadCount = [] { return QDir(QStringLiteral("/proc/self/task")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(); };
        const int before = threadCount();
        struct rlimit saved;
        QVERIFY(getrlimit(RLIMIT_NPROC, &saved) == 0);
        struct rlimit none = saved; none.rlim_cur = 1;                                // every new thread of this user fails with EAGAIN
        QVERIFY(setrlimit(RLIMIT_NPROC, &none) == 0);
        bool valid = true;
        for(int i = 0; i < 3; ++i) valid = valid && ExplorerFreeSpace::query(remote).valid;   // (reaching the next line at all is the point)
        QVERIFY(setrlimit(RLIMIT_NPROC, &saved) == 0);
        QVERIFY(!valid);
        // with threads available again: the same call works, and every watchdog is gone shortly after the calls
        for(int i = 0; i < 10; ++i) QVERIFY(!ExplorerFreeSpace::query(remote).valid);
        QTRY_VERIFY2_WITH_TIMEOUT(threadCount() <= before, qPrintable(QStringLiteral("%1 threads, %2 before").arg(threadCount()).arg(before)), 3000);
    }
    // Eight stuck queries is the limit; the ninth is not started and that is no longer silent.
    void reachingTheWorkerLimitIsReported() {
        HungDrives hung;
        ExplorerFreeSpace::setTimings(20, 0, 60);
        ExplorerFreeSpace::setQueryOverride([&hung](const QString& w) { return hung.answer(w); });
        QList<ExplorerFreeSpace*> spaces;
        for(int i = 0; i < 8; ++i) {
            auto* space = new ExplorerFreeSpace;
            spaces << space;
            space->setActive(true);
            space->setLocation(QStringLiteral("/hung/limit%1").arg(i));
        }
        QTRY_VERIFY_WITH_TIMEOUT(hung.count(QStringLiteral("/hung/limit7")) == 1, 4000);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("free space.*limit|limit.*free space"), QRegularExpression::CaseInsensitiveOption));
        auto* ninth = new ExplorerFreeSpace;
        spaces << ninth;
        ninth->setActive(true);
        ninth->setLocation(QStringLiteral("/hung/limit8"));
        QTest::qWait(300);
        QCOMPARE(hung.count(QStringLiteral("/hung/limit8")), 0);   // not started
        hung.release();
        QTest::qWait(300);
        qDeleteAll(spaces);
        ExplorerFreeSpace::setQueryOverride(nullptr);
    }
    void aHiddenWindowAsksNothing() {
        useFakeDrives();
        ExplorerFreeSpace::setTimings(10, 100, 20);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        QVERIFY(QFile(fx.filePath(QStringLiteral("a.txt"))).open(QIODevice::WriteOnly));
        drives_.free.insert(fx.path(), k52_5);
        MainWindow w(fp(fx.path()));
        enable(w, true);
        show(w, 900);
        const auto asked = [&] { std::lock_guard<std::mutex> lock(drives_.m); return drives_.asked.size(); };
        QTRY_VERIFY_WITH_TIMEOUT(asked() >= 2, 4000);                                    // visible: it asks, and keeps asking periodically
        QVERIFY(spaceOf(w)->active());
        w.hide();
        QTest::qWait(250);                                                               // let a call in flight finish
        QVERIFY2(!spaceOf(w)->active(), "a hidden window keeps asking for the free space");
        const int n = asked();
        QTest::qWait(600);                                                               // six periods
        QCOMPARE(asked(), n);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTRY_VERIFY_WITH_TIMEOUT(asked() > n, 4000);                                     // shown again: the answer comes back
        QTRY_VERIFY(centerText(w).endsWith(QStringLiteral("livres")));
        // minimised is hidden for this purpose too
        w.showMinimized();
        QTest::qWait(250);
        if(w.isMinimized()) {
            QVERIFY(!spaceOf(w)->active());
            const int m = asked();
            QTest::qWait(500);
            QCOMPARE(asked(), m);
        }
    }
    // The room on the right is what the bar really reserves (where the placeholder of the mode buttons sits), not the buttons' own width: anything
    // between them and the bar's edge (a right margin, the shadow margin of a framed window) is part of it. Elided text must keep clear of the buttons.
    void aBarWithARightMarginKeepsTheElidedTextClearOfTheButtons() {
        for(const int margin : {0, 12, 24}) {
            StatusBar bar;
            bar.setContentsMargins(0, 0, margin, 0);
            bar.resize(260, 24);
            bar.setCenteredInfo(true);
            bar.setStatus(QStringLiteral("123.456 itens"), explorerStatusSelectionText(123456, 123456789, true));
            bar.setFreeSpace(qint64(k52_5));
            bar.show();
            QVERIFY(QTest::qWaitForWindowExposed(&bar));
            QTest::qWait(30);
            auto* label = bar.centerLabel();
            auto* details = bar.findChild<QToolButton*>(QStringLiteral("explorerStatusDetails"));
            const int buttonsLeft = details->mapTo(&bar, QPoint(0, 0)).x();
            QVERIFY2(label->text().contains(QChar(0x2026)), "the text is meant to be elided in this test");
            QVERIFY2(label->geometry().right() + 8 <= buttonsLeft + 1, qPrintable(QStringLiteral("margin %1: label right edge %2, first button at %3").arg(margin).arg(label->geometry().right()).arg(buttonsLeft)));
            QVERIFY2(qAbs(label->x() + label->width() / 2.0 - bar.width() / 2.0) <= 0.5, "and it is still centred on the bar");
        }
    }
    void turningTheOptionOffRestoresTheLeftText() {
        useFakeDrives();
        QTemporaryDir fx; QVERIFY(fx.isValid());
        QVERIFY(QFile(fx.filePath(QStringLiteral("a.txt"))).open(QIODevice::WriteOnly));
        drives_.free.insert(fx.path(), k52_5);
        MainWindow w(fp(fx.path()));
        enable(w, true);
        show(w, 1000);
        QTRY_VERIFY(centerText(w).endsWith(QStringLiteral("livres")));
        enable(w, false);
        auto* bar = barOf(w);
        QVERIFY(!bar->centerLabel()->isVisible());
        auto* total = bar->findChild<QLabel*>(QStringLiteral("explorerStatusTotal"));
        QVERIFY(total->isVisible());
        QCOMPARE(total->text(), QStringLiteral("1 item"));
        QVERIFY(!spaceOf(w)->active());
        QVERIFY(!spaceOf(w)->info().valid);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("statusinfo-test"));
    const auto folderConfig = (home.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    StatusInfoTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_statusinfo.moc"
