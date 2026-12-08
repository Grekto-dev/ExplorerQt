// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// W70 (thumbnails in the file dialog, any view mode, loaded only for the rows on screen).
// The BENCH (FDTHUMBS_BENCH=1) measured the dialog before and after the change: CPU time of the GUI thread, malloc calls (LD_PRELOAD counter, optional) and
// resident memory for opening a 50 000-file folder and a 2 000-picture folder, and the worst frame of a scroll through it.
// The slots: thumbnails in every view mode, sized by the mode's icon, asked for ONLY by the rows on (or next to) the screen, nothing at all when the
// option is off, the work of rows that left the screen is cancelled, the cache is bounded, and the real `--file-dialog` process shows them.
#include "explorerfdparts.h"

#include "explorerfdcore.h"
#include "explorerfdthumbs.h"

#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/proxyfoldermodel.h>

#include <QAbstractItemView>
#include <QCryptographicHash>
#include <QUrl>
#include <functional>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QProcess>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QPainter>
#include <QPen>
#include <QTreeView>
#include <QtTest>

#include <gio/gio.h>

#include <dlfcn.h>
#include <csignal>
#include <sys/resource.h>

#include <ctime>

using namespace Qt::StringLiterals;

namespace {

double threadCpuMs() {
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}
double processCpuMs() {
    timespec ts{};
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}
long rssKb() {
    QFile f(u"/proc/self/status"_s);
    if(!f.open(QIODevice::ReadOnly)) return -1;
    for(const QByteArray& line : f.readAll().split('\n'))
        if(line.startsWith("VmRSS:")) return line.mid(6).trimmed().split(' ').value(0).toLong();
    return -1;
}
unsigned long mallocCalls() {
    static const auto* p = static_cast<unsigned long*>(dlsym(RTLD_DEFAULT, "mc_calls"));
    return p ? *p : 0;
}

}  // namespace

class TstFdThumbs : public QObject {
    Q_OBJECT
    static QTreeView* tree(const ExplorerFdParts& p) { return qobject_cast<QTreeView*>(p.view()->childView()); }

    // Persistent fixtures (FDTHUMBS_FIXTURE, default /dev/shm/w70t-fixture): 50 000 empty files and 2 000 small pictures, each of its own colour.
    static QString fixtureRoot() { const QByteArray e = qgetenv("FDTHUMBS_FIXTURE"); return e.isEmpty() ? u"/dev/shm/w70t-fixture"_s : QFile::decodeName(e); }
    static QString bigFolder() {
        const QString dir = fixtureRoot() + u"/big"_s;
        if(!QFileInfo::exists(dir + u"/.done"_s)) {
            QDir().mkpath(dir);
            for(int i = 0; i < 50000; ++i) { QFile f(dir + u"/arquivo-%1.txt"_s.arg(i, 5, 10, QLatin1Char('0'))); if(!f.open(QIODevice::WriteOnly)) QTest::qFail("fixture", __FILE__, __LINE__); }
            QFile(dir + u"/.done"_s).open(QIODevice::WriteOnly);
        }
        return dir;
    }
    static QString picturesFolder() {
        const QString dir = fixtureRoot() + u"/pics"_s;
        if(!QFileInfo::exists(dir + u"/.done"_s)) {
            QDir().mkpath(dir);
            for(int i = 0; i < 2000; ++i) {
                QImage img(400, 300, QImage::Format_RGB32);
                img.fill(QColor::fromHsv((i * 37) % 360, 200, 220));
                img.save(dir + u"/img-%1.png"_s.arg(i, 4, 10, QLatin1Char('0')), "PNG");
            }
            QFile(dir + u"/.done"_s).open(QIODevice::WriteOnly);
        }
        return dir;
    }
    static void report(const QString& name, double cpuMs, unsigned long mallocs0, long rss0, double extra = 0) {
        qInfo().noquote() << u"BENCH %1 cpu_ms=%2 mallocs=%3 rss_kb=%4 extra=%5"_s.arg(name).arg(cpuMs, 0, 'f', 1).arg(mallocCalls() - mallocs0).arg(rssKb() - rss0).arg(extra, 0, 'f', 1);
    }
    // opens `folder` in view-menu entry `modeIndex` (0 extra large, 1 large, 2 medium, 3 small, 4 list, 5 details): CPU of the GUI thread until the
    // folder is listed and the first frames are painted
    static void openCost(const QString& name, const QString& folder, int modeIndex, int rows) {
        ExplorerFdParts parts;
        parts.resize(704, 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.viewMenu()->actions().value(modeIndex)->trigger();
        QTest::qWait(50);
        const unsigned long m0 = mallocCalls();
        const long r0 = rssKb();
        const double c0 = threadCpuMs();
        parts.setDirectory(folder);
        QTRY_VERIFY2_WITH_TIMEOUT(!parts.isLoading() && parts.itemCount() >= rows, "did not load", 120000);
        QTest::qWait(300);   // the first frames and whatever the rows on screen asked for
        report(name, threadCpuMs() - c0, m0, r0);
    }


    // ---- fixtures for the behaviour slots ----
    // `count` pictures of 400 x 300 (bigger than every thumbnail edge, so the edge is what limits them), each one flat colour of its own
    static QColor colourOf(int i) { return QColor::fromHsv((i * 37) % 360, 200, 220); }
    static void makePictures(const QString& dir, int count, int first = 0) {
        QDir().mkpath(dir);
        for(int i = first; i < first + count; ++i) {
            QImage img(400, 300, QImage::Format_RGB32);
            img.fill(colourOf(i));
            QVERIFY(img.save(dir + u"/img-%1.png"_s.arg(i, 4, 10, QLatin1Char('0')), "PNG"));
        }
    }
    static QAbstractItemView* list(const ExplorerFdParts& p) { return p.view()->childView(); }
    static void openAt(ExplorerFdParts& parts, const QString& dir, int modeIndex, int h = 400) {
        parts.resize(704, h);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.viewMenu()->actions().value(modeIndex)->trigger();
        parts.setDirectory(dir);
        QTRY_VERIFY_WITH_TIMEOUT(!parts.isLoading() && parts.itemCount() > 0, 60000);
    }
    // rows whose cell touches the viewport
    static QList<int> visibleRows(const ExplorerFdParts& p) {
        QAbstractItemView* v = list(p);
        QList<int> rows;
        for(int r = 0; r < v->model()->rowCount() && rows.size() < 2000; ++r) {
            const QRect rect = v->visualRect(v->model()->index(r, 0));
            if(rect.isValid() && rect.intersects(v->viewport()->rect())) rows << r;
            else if(!rows.isEmpty() && rows.size() > 0 && rect.isValid() && rect.top() > v->viewport()->height() + 400) break;
        }
        return rows;
    }
    // what the model hands the view as the decoration of a row: a QImage = a thumbnail, a QIcon = the icon of the type
    static bool isThumbnail(const QAbstractItemView* v, int row) { return v->model()->index(row, 0).data(Qt::DecorationRole).metaType() == QMetaType::fromType<QImage>(); }
    // pixels of the colour of picture `i` inside the cell of `row`, in the picture the view paints (device pixels)
    static int paintedPixelsOf(const ExplorerFdParts& p, int row, int i) {
        QAbstractItemView* v = list(p);
        const QPixmap shot = v->viewport()->grab();
        const QImage img = shot.toImage().convertToFormat(QImage::Format_RGB32);
        const qreal dpr = shot.devicePixelRatio();
        const QRect cell = v->visualRect(v->model()->index(row, 0));
        const QRect dev(QPoint(qRound(cell.left() * dpr), qRound(cell.top() * dpr)), QSize(qRound(cell.width() * dpr), qRound(cell.height() * dpr)));
        const QColor want = colourOf(i);
        int n = 0;
        for(int y = qMax(0, dev.top()); y <= qMin(img.height() - 1, dev.bottom()); ++y)
            for(int x = qMax(0, dev.left()); x <= qMin(img.width() - 1, dev.right()); ++x) {
                const QRgb c = img.pixel(x, y);
                if(qAbs(qRed(c) - want.red()) < 10 && qAbs(qGreen(c) - want.green()) < 10 && qAbs(qBlue(c) - want.blue()) < 10) ++n;
            }
        return n;
    }
    static QString thumbnailCacheDir() { return QString::fromUtf8(g_get_user_cache_dir()) + u"/thumbnails"_s; }
    static int filesIn(const QString& dir) { int n = 0; QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories); while(it.hasNext()) { it.next(); ++n; } return n; }

    static inline bool g_on = true;
    static inline int g_providerCalls = 0;   // how many times the dialog asked for the option

    // The real `explorerqt --file-dialog open` on a folder of pictures with the given [Thumbnail] settings: the state it wrote and the picture of the dialog.
    // `colours` = how many of the first `count` test colours are on that picture (20 px each at least).
    struct RealRun { QJsonObject state; int colours = 0; int cacheFiles = 0; QString error; QImage shot; };
    static RealRun runRealDialog(const QByteArray& thumbnailGroup, const QString& picturesDir, int count, const QProcessEnvironment& extra = QProcessEnvironment(),
                                 const std::function<void(const QString& cacheHome)>& prepare = {}) {
        RealRun out;
#ifdef EXPLORERQT_BINARY
        QTemporaryDir home{u"/dev/shm/w70h-XXXXXX"_s};
        if(!home.isValid()) { out.error = u"no scratch"_s; return out; }
        for(const char* d : {"c", "d", "k", "s"}) QDir().mkpath(home.filePath(QString::fromLatin1(d)));
        QDir().mkpath(home.filePath(u"c/explorerqt/default"_s));
        QFile conf(home.filePath(u"c/explorerqt/default/settings.conf"_s));
        if(!conf.open(QIODevice::WriteOnly)) { out.error = u"no settings"_s; return out; }
        conf.write(QByteArray("[Thumbnail]\n") + thumbnailGroup + QByteArray("\n[UI]\nLanguage=en\n"));
        conf.close();
        const QString png = home.filePath(u"shot.png"_s);
        QProcess p;
        QProcessEnvironment env;
        env.insert(u"HOME"_s, home.path());
        env.insert(u"XDG_CONFIG_HOME"_s, home.filePath(u"c"_s));
        env.insert(u"XDG_DATA_HOME"_s, home.filePath(u"d"_s));
        env.insert(u"XDG_CACHE_HOME"_s, home.filePath(u"k"_s));
        env.insert(u"XDG_STATE_HOME"_s, home.filePath(u"s"_s));
        env.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
        env.insert(u"LD_LIBRARY_PATH"_s, qEnvironmentVariable("LD_LIBRARY_PATH"));
        env.insert(u"EXPLORERQT_FD_TEST_GRAB"_s, png);
        env.insert(u"EXPLORERQT_FD_TEST_GRAB_MS"_s, u"3500"_s);
        env.insert(extra);
        p.setProcessEnvironment(env);
        if(prepare) prepare(home.filePath(u"k"_s));
        p.start(QStringLiteral(EXPLORERQT_BINARY), {u"--file-dialog"_s, u"open"_s, u"--dir"_s, picturesDir});
        if(!p.waitForFinished(60000)) { out.error = u"the dialog process did not finish"_s; return out; }
        QFile js(png + u".json"_s);
        if(!js.open(QIODevice::ReadOnly)) { out.error = QString::fromLocal8Bit(p.readAllStandardError()); return out; }
        out.state = QJsonDocument::fromJson(js.readAll()).object();
        const QImage shot(png);
        if(shot.isNull()) { out.error = u"no picture"_s; return out; }
        out.shot = shot;
        for(int i = 0; i < count; ++i) {
            const QColor want = colourOf(i);
            int n = 0;
            for(int y = 0; y < shot.height() && n < 20; ++y)
                for(int x = 0; x < shot.width() && n < 20; ++x) { const QColor c = shot.pixelColor(x, y); if(qAbs(c.red() - want.red()) < 10 && qAbs(c.green() - want.green()) < 10 && qAbs(c.blue() - want.blue()) < 10) ++n; }
            if(n >= 20) ++out.colours;
        }
        out.cacheFiles = filesIn(home.filePath(u"k/thumbnails"_s));
#else
        Q_UNUSED(thumbnailGroup) Q_UNUSED(picturesDir) Q_UNUSED(count)
#endif
        return out;
    }

    // a scroll through the whole picture folder, one page per step: the worst frame is the longest CPU slice of one step on the GUI thread; the process CPU
    // (every thread, the loader's workers included) is what a single core really pays
    static void scrollCost(const QString& name, const QString& folder, int modeIndex) {
        ExplorerFdParts parts;
        parts.resize(704, 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.viewMenu()->actions().value(modeIndex)->trigger();
        parts.setDirectory(folder);
        QTRY_VERIFY_WITH_TIMEOUT(!parts.isLoading() && parts.itemCount() >= 2000, 60000);
        QTest::qWait(300);
        QScrollBar* bar = parts.view()->childView()->verticalScrollBar();
        const unsigned long m0 = mallocCalls();
        const long r0 = rssKb();
        const double p0 = processCpuMs();
        double worst = 0, sum = 0;
        for(int pos = 0; pos < bar->maximum(); pos += bar->pageStep()) {
            const double a = threadCpuMs();
            bar->setValue(pos);
            QCoreApplication::processEvents();
            QCoreApplication::processEvents();
            const double slice = threadCpuMs() - a;
            worst = qMax(worst, slice);
            sum += slice;
            QTest::qWait(35);   // a user (and the refresh timer) lets a frame go by between two jumps
        }
        QTest::qWait(500);
        report(name + u" (extra=worst frame ms)"_s, sum, m0, r0, worst);
        qInfo().noquote() << u"BENCH %1 process_cpu_ms=%2"_s.arg(name).arg(processCpuMs() - p0, 0, 'f', 1);
    }

private Q_SLOTS:
    void initTestCase() {
        ExplorerFd::Environment env;
        env.homeDir = QDir::homePath();
        ExplorerFd::setEnvironment(env);
        g_on = qEnvironmentVariableIsEmpty("FDTHUMBS_ON") || qEnvironmentVariableIntValue("FDTHUMBS_ON") != 0;   // the bench runs both ways
        ExplorerFd::setThumbnailsProvider([] { ++g_providerCalls; return g_on; });
    }


    void init() { g_on = true; ExplorerFdParts::setThumbnailDelayForTests(0); }

    // ---- (a) every view mode: the rows on screen get their picture, the icon of the type comes first, and the size follows the mode ----
    void everyModeShowsThumbnailsOfTheRowsOnScreen_data() {
        QTest::addColumn<int>("modeIndex");
        QTest::addColumn<int>("icon");
        QTest::newRow("extra large") << 0 << 128;
        QTest::newRow("large") << 1 << 96;
        QTest::newRow("medium") << 2 << 48;
        QTest::newRow("small") << 3 << 16;
        QTest::newRow("list") << 4 << 16;
        QTest::newRow("details") << 5 << 16;
    }
    void everyModeShowsThumbnailsOfTheRowsOnScreen() {
        QFETCH(int, modeIndex);
        QFETCH(int, icon);
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 60);
        ExplorerFdParts parts;
        ExplorerFdParts::setThumbnailDelayForTests(400);   // the first answer comes late: the icon of the type must be on screen meanwhile
        openAt(parts, dir.path(), modeIndex);
        const QList<int> shown = visibleRows(parts);
        QVERIFY(shown.size() >= 3);
        QAbstractItemView* v = list(parts);
        QVERIFY2(!isThumbnail(v, shown.first()), "the icon of the type shows first");
        QVERIFY(!v->model()->index(shown.first(), 0).data(Qt::DecorationRole).value<QIcon>().isNull());
        QCOMPARE(parts.thumbnailStatsForTests().loaded, 0);
        const qreal dpr = qApp->devicePixelRatio();
        for(const int r : shown) {
            QTRY_VERIFY2_WITH_TIMEOUT(isThumbnail(v, r), qPrintable(u"row %1 never got its thumbnail"_s.arg(r)), 20000);
            const QImage image = v->model()->index(r, 0).data(Qt::DecorationRole).value<QImage>();
            const int edge = qRound(icon * dpr);
            QVERIFY2(qMax(image.width(), image.height()) == edge, qPrintable(u"row %1: thumbnail %2x%3, the mode's icon is %4 px"_s.arg(r).arg(image.width()).arg(image.height()).arg(edge)));
            QCOMPARE(image.devicePixelRatio(), dpr);
        }
        for(const int r : shown) QTRY_VERIFY2_WITH_TIMEOUT(paintedPixelsOf(parts, r, r) >= qRound(40 * dpr * dpr), qPrintable(u"row %1: its colour is not painted"_s.arg(r)), 5000);
        // and that is all it did: the rows far from the screen were never asked for (60 rows; the screen shows a few)
        QVERIFY2(parts.thumbnailStatsForTests().started < 60, qPrintable(u"started %1"_s.arg(parts.thumbnailStatsForTests().started)));
    }

    // ---- (b)+(e) only the rows on screen (and one screen around) ask: a folder of 50 000 costs O(rows on screen) requests ----
    void aFolderOfThousandsAsksOnlyForTheRowsOnScreen() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 3000);
        ExplorerFdParts parts;
        openAt(parts, dir.path(), 5);
        const int onScreen = visibleRows(parts).size();
        QVERIFY(onScreen >= 10);
        QTest::qWait(600);
        const auto st = parts.thumbnailStatsForTests();
        QVERIFY(st.active);
        QVERIFY2(st.started >= onScreen, qPrintable(u"started %1, on screen %2"_s.arg(st.started).arg(onScreen)));
        QVERIFY2(st.started <= 3 * onScreen + 4, qPrintable(u"started %1, on screen %2 (one screen above and below at most)"_s.arg(st.started).arg(onScreen)));
        QVERIFY(st.cacheEntries <= 3 * onScreen + 4);
    }
    void fiftyThousandFilesCostAHandfulOfRequests() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        for(int i = 0; i < 50000; ++i) { QFile f(dir.filePath(u"foto-%1.png"_s.arg(i, 5, 10, QLatin1Char('0')))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }   // not pictures: the answer is "none", the question is what is asked
        ExplorerFdParts parts;
        parts.resize(704, 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.setDirectory(dir.path());
        int askedWhileLoading = 0;   // not one request before the listing is complete: opening costs what it always cost
        QElapsedTimer limit; limit.start();
        while(parts.isLoading() || parts.itemCount() < 50000) {
            QTest::qWait(2);
            const auto st = parts.thumbnailStatsForTests();
            askedWhileLoading += st.started + st.pending + st.inflight;
            QVERIFY2(limit.elapsed() < 120000, "50 000 items did not load");
        }
        QCOMPARE(askedWhileLoading, 0);
        QTest::qWait(500);
        const auto st = parts.thumbnailStatsForTests();
        QVERIFY(st.started + st.pending + st.inflight > 0);
        QVERIFY2(st.started + st.pending + st.inflight < 120, qPrintable(u"requests for 50 000 rows: %1"_s.arg(st.started + st.pending + st.inflight)));
        QVERIFY(st.cacheEntries < 120);
    }

    // ---- another folder: the pictures of the old one go at once, and nothing is asked while the new listing arrives ----
    void leavingAFolderForgetsItsPicturesAndAsksNothingUntilTheListingIsComplete() {
        QTemporaryDir one{u"/dev/shm/w70-XXXXXX"_s}, two{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(one.path(), 40);
        makePictures(two.path(), 40, 100);
        ExplorerFdParts parts;
        openAt(parts, one.path(), 5);
        QTRY_VERIFY_WITH_TIMEOUT(parts.thumbnailStatsForTests().loaded >= 5, 20000);
        QVERIFY(parts.thumbnailStatsForTests().cacheEntries > 0);
        parts.setDirectory(two.path());   // synchronously, before the new folder has listed anything
        const auto st = parts.thumbnailStatsForTests();
        QCOMPARE(st.cacheEntries, 0);
        QCOMPARE(st.pending + st.inflight, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!parts.isLoading() && parts.itemCount() == 40, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(parts.thumbnailStatsForTests().loaded > st.loaded, 20000);   // and then the new folder's rows get theirs
        // a view that is paused (the folder is loading) asks for nothing, whatever is painted
        parts.view()->pauseThumbnails();
        const int started = parts.thumbnailStatsForTests().started;
        list(parts)->verticalScrollBar()->setValue(list(parts)->verticalScrollBar()->maximum() / 2);
        QTest::qWait(300);
        QCOMPARE(parts.thumbnailStatsForTests().started, started);
        parts.view()->resumeThumbnails();
        QTRY_VERIFY_WITH_TIMEOUT(parts.thumbnailStatsForTests().started > started, 20000);
    }

    // ---- (c) the option off: not one request, not one byte of the cache folder, the dialog has no loader at all ----
    void withTheOptionOffNothingIsRequestedOrRead() {
        g_on = false;
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 40);
        const int before = filesIn(thumbnailCacheDir());
        for(const int mode : {0, 5}) {
            ExplorerFdParts parts;
            openAt(parts, dir.path(), mode);
            QTest::qWait(500);
            const auto st = parts.thumbnailStatsForTests();
            QVERIFY(!st.active);
            QCOMPARE(st.started, 0);
            QCOMPARE(st.cacheEntries, 0);
            QVERIFY(!isThumbnail(list(parts), 0));
        }
        QCOMPARE(filesIn(thumbnailCacheDir()), before);   // ZERO work: nothing generated either
    }

    // ---- (d) a scroll that leaves rows behind cancels their work; the rows where it stops are the ones that get answered ----
    void scrollingAwayCancelsTheRequestsOfTheRowsThatLeft() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 1500);
        ExplorerFdParts parts;
        openAt(parts, dir.path(), 5);
        ExplorerFdParts::setThumbnailDelayForTests(120);   // one worker answers a row every 120 ms: pages jumped over cannot be served in time
        QScrollBar* bar = list(parts)->verticalScrollBar();
        const int pages = 8;
        for(int i = 1; i <= pages; ++i) { bar->setValue(i * (bar->maximum() / (pages + 1))); QTest::qWait(90); }
        const auto st = parts.thumbnailStatsForTests();
        QVERIFY2(st.cancelled >= 10, qPrintable(u"cancelled %1"_s.arg(st.cancelled)));
        QVERIFY2(st.pending + st.inflight <= 3 * visibleRows(parts).size() + 4, "the queue holds only what is around the screen now");
        const QList<int> here = visibleRows(parts);
        for(const int r : here) QTRY_VERIFY2_WITH_TIMEOUT(isThumbnail(list(parts), r), qPrintable(u"row %1 where the scroll stopped"_s.arg(r)), 20000);
        QVERIFY2(parts.thumbnailStatsForTests().loaded < 120, "the pages jumped over were not all produced");
    }

    // ---- the cache is bounded in entries and in bytes ----
    void theCacheStaysWithinItsLimitsWhileScrollingThroughEverything() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 1200);
        ExplorerFdParts parts;
        openAt(parts, dir.path(), 0);   // extra large: the biggest thumbnails
        QScrollBar* bar = list(parts)->verticalScrollBar();
        int maxEntries = 0; qint64 maxBytes = 0;
        for(int pos = 0; pos <= bar->maximum(); pos += bar->pageStep()) {
            bar->setValue(pos);
            QTest::qWait(60);
            QTRY_VERIFY_WITH_TIMEOUT(parts.thumbnailStatsForTests().pending + parts.thumbnailStatsForTests().inflight == 0, 20000);   // this page and the screens around it are done
            const auto st = parts.thumbnailStatsForTests();
            maxEntries = qMax(maxEntries, st.cacheEntries);
            maxBytes = qMax<qint64>(maxBytes, st.cacheBytes);
        }
        QVERIFY2(maxEntries > 0 && maxEntries <= 1024, qPrintable(u"entries %1"_s.arg(maxEntries)));
        QVERIFY2(maxBytes <= qint64(16) * 1024 * 1024, qPrintable(u"bytes %1"_s.arg(maxBytes)));
        QVERIFY2(parts.thumbnailStatsForTests().loaded > 600, "the scroll produced (about) every picture of the folder: more than the cache can hold");
    }

    // ---- the folder opens, scrolls and takes keys while the worker is busy: the GUI thread never holds long ----
    void theFolderLoadAndTheScrollDoNotWaitForThumbnails() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 400);
        ExplorerFdParts::setThumbnailDelayForTests(300);
        ExplorerFdParts parts;
        parts.resize(704, 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        double last = threadCpuMs(), worst = 0;
        QTimer beat; beat.setInterval(5);
        QObject::connect(&beat, &QTimer::timeout, &beat, [&] { const double now = threadCpuMs(); worst = qMax(worst, now - last); last = now; });
        beat.start();
        QElapsedTimer wall; wall.start();
        parts.setDirectory(dir.path());
        QTRY_VERIFY_WITH_TIMEOUT(!parts.isLoading() && parts.itemCount() == 400, 60000);
        QVERIFY2(wall.elapsed() < 3000, "the listing did not wait for a 300 ms thumbnail");
        QVERIFY(parts.thumbnailStatsForTests().loaded == 0);   // the folder was on screen before the first thumbnail
        QScrollBar* bar = list(parts)->verticalScrollBar();
        for(int pos = 0; pos <= bar->maximum(); pos += bar->pageStep() / 2) { bar->setValue(pos); QCoreApplication::processEvents(); }
        QTest::qWait(400);
        QVERIFY2(worst < 300, qPrintable(u"longest GUI slice %1 ms"_s.arg(worst)));
    }

    // ---- (f) the REAL process: `explorerqt --file-dialog open` shows them, and shows none when the profile turns them off ----
    void theRealFileDialogProcessShowsThumbnailsAndHonoursTheOption_data() {
        QTest::addColumn<bool>("enabled");
        QTest::newRow("on") << true;
        QTest::newRow("off") << false;
    }
    void theRealFileDialogProcessShowsThumbnailsAndHonoursTheOption() {
#ifdef EXPLORERQT_BINARY
        QFETCH(bool, enabled);
        QTemporaryDir home{u"/dev/shm/w70h-XXXXXX"_s};
        QTemporaryDir pics{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(pics.path(), 12);
        for(const char* d : {"c", "d", "k", "s"}) QDir().mkpath(home.filePath(QString::fromLatin1(d)));
        QDir().mkpath(home.filePath(u"c/explorerqt/default"_s));
        QFile conf(home.filePath(u"c/explorerqt/default/settings.conf"_s));
        QVERIFY(conf.open(QIODevice::WriteOnly));
        conf.write(QByteArray("[Thumbnail]\nShowThumbnails=") + (enabled ? "true" : "false") + "\n[UI]\nLanguage=en\n");
        conf.close();
        const QString png = home.filePath(u"shot.png"_s);
        QProcess p;
        QProcessEnvironment env;
        env.insert(u"HOME"_s, home.path());
        env.insert(u"XDG_CONFIG_HOME"_s, home.filePath(u"c"_s));
        env.insert(u"XDG_DATA_HOME"_s, home.filePath(u"d"_s));
        env.insert(u"XDG_CACHE_HOME"_s, home.filePath(u"k"_s));
        env.insert(u"XDG_STATE_HOME"_s, home.filePath(u"s"_s));
        env.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
        env.insert(u"LD_LIBRARY_PATH"_s, qEnvironmentVariable("LD_LIBRARY_PATH"));
        env.insert(u"EXPLORERQT_FD_TEST_GRAB"_s, png);
        env.insert(u"EXPLORERQT_FD_TEST_GRAB_MS"_s, u"3500"_s);
        p.setProcessEnvironment(env);
        p.start(QStringLiteral(EXPLORERQT_BINARY), {u"--file-dialog"_s, u"open"_s, u"--dir"_s, pics.path()});
        QVERIFY2(p.waitForFinished(60000), "the dialog process did not finish");
        QFile js(png + u".json"_s);
        QVERIFY2(js.open(QIODevice::ReadOnly), qPrintable(QString::fromLocal8Bit(p.readAllStandardError())));
        const QJsonObject state = QJsonDocument::fromJson(js.readAll()).object();
        const QImage shot(png);
        QVERIFY(!shot.isNull());
        // how many of the 12 colours are on the picture of the dialog
        int found = 0;
        for(int i = 0; i < 12; ++i) {
            const QColor want = colourOf(i);
            int n = 0;
            for(int y = 0; y < shot.height() && n < 20; ++y)
                for(int x = 0; x < shot.width() && n < 20; ++x) { const QColor c = shot.pixelColor(x, y); if(qAbs(c.red() - want.red()) < 10 && qAbs(c.green() - want.green()) < 10 && qAbs(c.blue() - want.blue()) < 10) ++n; }
            if(n >= 20) ++found;
        }
        if(enabled) {
            QVERIFY2(found >= 5, qPrintable(u"%1 of the 12 colours painted"_s.arg(found)));
            QVERIFY(state.value(u"thumbsLoaded"_s).toInt() >= 5);
        }
        else {
            QCOMPARE(found, 0);
            QCOMPARE(state.value(u"thumbsStarted"_s).toInt(-1), 0);
            QCOMPARE(filesIn(home.filePath(u"k/thumbnails"_s)), 0);
        }
#else
        QSKIP("needs the explorerqt binary");
#endif
    }

    // w78: [Thumbnail] CacheEnabled of the profile reaches the separate `--file-dialog` process (installFdThumbnails). With the key absent / true the dialog
    // reads a valid PNG of the freedesktop cache (a planted one of another colour for the first picture is what is painted) and writes the others; with
    // false the pictures still show, in their own colours, and nothing is read from or written to $XDG_CACHE_HOME/thumbnails.
    void theRealFileDialogProcessHonoursCacheEnabled_data() {
        QTest::addColumn<QByteArray>("group");
        QTest::addColumn<bool>("cacheOn");
        QTest::newRow("key absent") << QByteArray("ShowThumbnails=true") << true;
        QTest::newRow("true") << QByteArray("ShowThumbnails=true\nCacheEnabled=true") << true;
        QTest::newRow("false") << QByteArray("ShowThumbnails=true\nCacheEnabled=false") << false;
    }
    void theRealFileDialogProcessHonoursCacheEnabled() {
#ifdef EXPLORERQT_BINARY
        QFETCH(QByteArray, group);
        QFETCH(bool, cacheOn);
        QTemporaryDir pics{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(pics.path(), 12);
        const QString first = pics.path() + u"/img-0000.png"_s;
        const QString plantedFile = [&] {
            const QByteArray uri = QUrl::fromLocalFile(first).toEncoded();
            return QString::fromLatin1(QCryptographicHash::hash(uri, QCryptographicHash::Md5).toHex());
        }() + u".png"_s;
        const QColor planted(255, 0, 255);
        QString plantedPath;
        const RealRun run = runRealDialog(group, pics.path(), 12, QProcessEnvironment(), [&](const QString& cacheHome) {
            QDir().mkpath(cacheHome + u"/thumbnails/normal"_s);
            plantedPath = cacheHome + u"/thumbnails/normal/"_s + plantedFile;
            QImage img(128, 96, QImage::Format_RGB32);
            img.fill(planted);
            img.setText(u"Thumb::MTime"_s, QString::number(QFileInfo(first).lastModified().toSecsSinceEpoch()));
            img.setText(u"Thumb::URI"_s, QString::fromLatin1(QUrl::fromLocalFile(first).toEncoded()));
            QVERIFY(img.save(plantedPath, "PNG"));
        });
        QVERIFY2(run.error.isEmpty(), qPrintable(run.error));
        QVERIFY2(run.colours >= 5, qPrintable(u"%1 of the 12 colours painted"_s.arg(run.colours)));   // pictures show either way
        int magenta = 0;
        for(int y = 0; y < run.shot.height(); ++y)
            for(int x = 0; x < run.shot.width(); ++x) {
                const QColor c = run.shot.pixelColor(x, y);
                if(qAbs(c.red() - planted.red()) < 10 && qAbs(c.green() - planted.green()) < 10 && qAbs(c.blue() - planted.blue()) < 10) ++magenta;
            }
        if(cacheOn) {
            QVERIFY2(magenta >= 20, "the cached PNG must be what the dialog shows");
            QVERIFY2(run.cacheFiles > 1, "the other pictures must be written to the cache");
        }
        else {
            QCOMPARE(magenta, 0);              // the planted PNG was not read
            QCOMPARE(run.cacheFiles, 1);       // and nothing was written: only the planted file is there
        }
#else
        QSKIP("needs the explorerqt binary");
#endif
    }

    // =====================================================================================================================================================
    // Rules the first round of tests did not pin (an independent review changed one line of the code for each and the suite stayed green). The table
    // "mutant -> slot" is in docs/fidelity/file-dialog-parts.md section 11.
    // =====================================================================================================================================================

    // the workers yield to the interface: each lowers its own priority (nice 10) before it reads; the GUI thread keeps its own
    void theWorkersRunAtALowerPriority() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 20);
        ExplorerFdParts parts;
        openAt(parts, dir.path(), 5);
        QTRY_VERIFY_WITH_TIMEOUT(parts.thumbnailStatsForTests().loaded >= 3, 20000);
        const auto worker = ExplorerFdThumbs::workerNiceForTests();
        QVERIFY2(worker.lowered >= 1, "no worker lowered its priority");
        QVERIFY2(worker.nice >= 10, qPrintable(u"a worker has nice %1"_s.arg(worker.nice)));
    }

    // a folder libfm already has loaded sends no `finishLoading` again: the dialog that opens it later must still start its thumbnails
    void aFolderThatWasAlreadyLoadedStillGetsItsThumbnails() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 20);
        ExplorerFdParts first;
        openAt(first, dir.path(), 5);
        QTRY_VERIFY_WITH_TIMEOUT(first.thumbnailStatsForTests().loaded >= 3, 20000);   // `first` keeps the folder alive and loaded
        ExplorerFdParts second;
        openAt(second, dir.path(), 5);
        QTRY_VERIFY2_WITH_TIMEOUT(second.thumbnailStatsForTests().loaded >= 3, "the second dialog on an already loaded folder got no thumbnail", 20000);
        // going back to it after another folder: the same
        QTemporaryDir other{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(other.path(), 5, 200);
        second.setDirectory(other.path());
        QTRY_VERIFY_WITH_TIMEOUT(!second.isLoading() && second.itemCount() == 5, 20000);
        const int before = second.thumbnailStatsForTests().loaded;
        second.setDirectory(dir.path());
        QTRY_VERIFY2_WITH_TIMEOUT(!second.isLoading() && second.itemCount() == 20 && second.thumbnailStatsForTests().loaded > before, "no thumbnail after going back to a loaded folder", 20000);
    }

    // the picture belongs to the NAME cell: no other column of the row carries it
    void onlyTheNameColumnCarriesThePicture() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 12);
        ExplorerFdParts parts;
        openAt(parts, dir.path(), 5);
        QAbstractItemView* v = list(parts);
        QTRY_VERIFY_WITH_TIMEOUT(parts.thumbnailStatsForTests().loaded >= 5, 20000);
        int thumbnails = 0;
        for(const int r : visibleRows(parts)) {
            if(!isThumbnail(v, r)) continue;
            ++thumbnails;
            const int columns = v->model()->columnCount();
            QVERIFY(columns > 2);
            for(int c = 1; c < columns; ++c)
                QVERIFY2(v->model()->index(r, c).data(Qt::DecorationRole).metaType() != QMetaType::fromType<QImage>(), qPrintable(u"row %1 column %2 carries the picture"_s.arg(r).arg(c)));
        }
        QVERIFY(thumbnails >= 5);
    }

    // the picture follows its FILE, not its row: a new order, then the answer of a request made before it
    void aPictureFollowsItsFileWhenTheOrderChanges() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 30);
        ExplorerFdParts parts;
        openAt(parts, dir.path(), 5);
        QAbstractItemView* v = list(parts);
        QTRY_VERIFY_WITH_TIMEOUT(parts.thumbnailStatsForTests().loaded >= 8, 20000);
        Fm::ProxyFolderModel* proxy = parts.view()->model();
        const auto info = proxy->fileInfoFromIndex(proxy->index(0, 0));   // img-0000: first row now, last row after the sort
        QVERIFY(info);
        QSignalSpy changed(proxy, &QAbstractItemModel::dataChanged);
        proxy->sort(0, Qt::DescendingOrder);   // synchronous: the loader's rows (asked for before) are stale until the next refresh, which waits for an event loop turn
        QCOMPARE(proxy->fileInfoFromIndex(proxy->index(proxy->rowCount() - 1, 0)), info);
        changed.clear();
        QVERIFY(parts.view()->thumbnails()->onReady);
        parts.view()->thumbnails()->onReady(info);   // "the picture of img-0000 arrived"
        for(const QList<QVariant>& args : std::as_const(changed)) {
            const QModelIndex idx = args.at(0).toModelIndex();
            QVERIFY2(proxy->fileInfoFromIndex(idx) == info, qPrintable(u"the arrival of a picture repainted row %1, which is another file now"_s.arg(idx.row())));
        }
        // and the pictures shown are the ones of the names (each flat colour is its file's)
        QTest::qWait(400);
        int checked = 0;
        for(const int r : visibleRows(parts)) {
            if(!isThumbnail(v, r)) continue;
            const int number = v->model()->index(r, 0).data(Qt::DisplayRole).toString().mid(4, 4).toInt();   // "img-0007.png"
            QTRY_VERIFY2_WITH_TIMEOUT(paintedPixelsOf(parts, r, number) >= 40, qPrintable(u"row %1 (img-%2) does not show its own colour"_s.arg(r).arg(number)), 5000);
            ++checked;
        }
        QVERIFY(checked >= 5);
    }

    // the option is asked for ONCE per dialog, when it is built: painting, scrolling and changing the mode never ask again
    void theOptionIsReadOnceNotAtEveryPaint() {
        for(const bool on : {true, false}) {
            g_on = on;
            QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
            makePictures(dir.path(), 200);
            g_providerCalls = 0;
            ExplorerFdParts parts;
            openAt(parts, dir.path(), 5);
            const int atOpening = g_providerCalls;
            QVERIFY2(atOpening >= 1 && atOpening <= 2, qPrintable(u"asked %1 times to build the dialog"_s.arg(atOpening)));
            QScrollBar* bar = list(parts)->verticalScrollBar();
            for(int i = 0; i < 6; ++i) { bar->setValue(i * bar->maximum() / 6); QTest::qWait(60); }
            for(const int mode : {1, 0, 5}) { parts.viewMenu()->actions().value(mode)->trigger(); QTest::qWait(60); }
            parts.resize(640, 360);
            QTest::qWait(100);
            QCOMPARE(g_providerCalls, atOpening);
        }
    }

    // a job that is already running when its row leaves the screen is cancelled: it wakes up, sees it, and reads nothing
    void aRunningJobIsCancelledWhenItsRowLeavesTheScreen() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 1500);
        ExplorerFdThumbs::resetLogsForTests();
        ExplorerFdParts::setThumbnailDelayForTests(700);   // every worker sleeps before it reads: its job is "running" for 700 ms
        ExplorerFdParts parts;
        openAt(parts, dir.path(), 5);
        QTRY_VERIFY_WITH_TIMEOUT(parts.thumbnailStatsForTests().inflight >= 1, 20000);
        const QStringList running = ExplorerFdThumbs::startedNamesForTests();
        QVERIFY(!running.isEmpty());
        const int cancelled0 = parts.thumbnailStatsForTests().cancelled;
        QScrollBar* bar = list(parts)->verticalScrollBar();
        bar->setValue(bar->maximum() / 2);   // far away: nothing of the first page is on or next to the screen
        QTRY_VERIFY2_WITH_TIMEOUT(parts.thumbnailStatsForTests().cancelled >= cancelled0 + running.size(), "the running jobs were not withdrawn", 5000);
        QTest::qWait(1800);   // the sleeping workers wake up
        const QStringList read = ExplorerFdThumbs::readNamesForTests();
        for(const QString& name : running) QVERIFY2(!read.contains(name), qPrintable(u"%1 was cancelled while it ran but was read anyway"_s.arg(name)));
    }

    // the cache: bounded in BYTES (a few big pictures fill it long before the entry count does) and one entry per file
    void theCacheHoldsOnePictureAndRespectsItsByteLimit() {
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 12);
        ExplorerFdParts parts;
        openAt(parts, dir.path(), 5);
        Fm::ProxyFolderModel* proxy = parts.view()->model();
        std::vector<ExplorerFdThumbs::Info> files;
        for(int r = 0; r < 12; ++r) files.push_back(proxy->fileInfoFromIndex(proxy->index(r, 0)));
        ExplorerFdThumbs cache;
        cache.setEdge(1000);
        QImage big(1000, 1000, QImage::Format_ARGB32_Premultiplied);   // 4 MB: four of them are the 16 MiB limit, far fewer than the 1 024 entries
        big.fill(Qt::red);
        for(const auto& f : files) cache.insertForTests(f, big);
        auto st = cache.stats();
        QVERIFY2(st.cacheBytes <= ExplorerFdThumbs::kMaxBytes, qPrintable(u"%1 bytes cached"_s.arg(st.cacheBytes)));
        QVERIFY2(st.cacheEntries <= int(ExplorerFdThumbs::kMaxBytes / big.sizeInBytes()), qPrintable(u"%1 entries of 4 MB"_s.arg(st.cacheEntries)));
        QVERIFY(st.cacheEntries >= 2);
        QVERIFY(cache.image(files.back()).size() == big.size());   // the newest is there
        QVERIFY(cache.image(files.front()).isNull());              // the oldest went
        // a second answer for the same file does not make a second entry nor count its bytes twice
        ExplorerFdThumbs again;
        again.setEdge(1000);
        QImage small(100, 100, QImage::Format_ARGB32_Premultiplied);
        small.fill(Qt::blue);
        again.insertForTests(files.at(3), small);
        again.insertForTests(files.at(3), small);
        again.insertForTests(files.at(4), small);
        st = again.stats();
        QCOMPARE(st.cacheEntries, 2);
        QCOMPARE(st.cacheBytes, qint64(2) * small.sizeInBytes());
        // evicting the entries must not leave the lookup out of step with the list: fill past the limit and read every file
        for(int i = 0; i < 6; ++i) again.insertForTests(files.at(5 + i), big);
        for(const auto& f : files) { const QImage im = again.image(f); QVERIFY(im.isNull() || im.width() == 100 || im.width() == 1000); }
        QVERIFY(again.stats().cacheBytes <= ExplorerFdThumbs::kMaxBytes);
    }

    // the profile's size limit reaches the `--file-dialog` process: a picture over the limit gets no thumbnail there, as in the main window
    void theRealFileDialogProcessAppliesTheSizeLimitOfTheProfile_data() {
        QTest::addColumn<int>("limitKiB");
        QTest::addColumn<bool>("shown");
        QTest::newRow("limit above the file size") << 4096 << true;
        QTest::newRow("limit under the file size") << 1 << false;
    }
    void theRealFileDialogProcessAppliesTheSizeLimitOfTheProfile() {
#ifdef EXPLORERQT_BINARY
        QFETCH(int, limitKiB);
        QFETCH(bool, shown);
        QTemporaryDir pics{u"/dev/shm/w70-XXXXXX"_s};
        QDir().mkpath(pics.path());
        for(int i = 0; i < 12; ++i) {   // flat colours, padded with a text chunk to ~3 KiB: over a 1 KiB limit, under 4 MiB
            QImage img(400, 300, QImage::Format_RGB32);
            img.fill(colourOf(i));
            img.setText(u"padding"_s, QString(3000, QLatin1Char('x')));
            QVERIFY(img.save(pics.path() + u"/img-%1.png"_s.arg(i, 4, 10, QLatin1Char('0')), "PNG"));
        }
        QVERIFY(QFileInfo(pics.path() + u"/img-0000.png"_s).size() > 1024);
        const RealRun run = runRealDialog(QByteArray("ShowThumbnails=true\nMaxThumbnailFileSize=") + QByteArray::number(limitKiB), pics.path(), 12);
        QVERIFY2(run.error.isEmpty(), qPrintable(run.error));
        QVERIFY2(run.state.value(u"thumbsStarted"_s).toInt() >= 5, "the loader did not ask for the pictures");   // the option is on in both rows
        if(shown) QVERIFY2(run.colours >= 5 && run.state.value(u"thumbsLoaded"_s).toInt() >= 5, qPrintable(u"%1 colours"_s.arg(run.colours)));
        else {
            QCOMPARE(run.colours, 0);
            QCOMPARE(run.state.value(u"thumbsLoaded"_s).toInt(-1), 0);
        }
#else
        QSKIP("needs the explorerqt binary");
#endif
    }

    // A thumbnailer that never answers (a hung external decoder) must not take the workers of the dialog: libfm runs it without a time limit and keeps the
    // lock of the file type meanwhile. REAL process (the thumbnailer is found through XDG_DATA_HOME at start): six files of a test type whose thumbnailer
    // sleeps, then twelve pictures. After the (shortened) limit the stuck jobs are abandoned, the pictures load, and the type is not asked again.
    void aHungExternalThumbnailerDoesNotHoldTheWorkers() {
#ifdef EXPLORERQT_BINARY
        if(QStandardPaths::findExecutable(u"update-mime-database"_s).isEmpty()) QSKIP("needs update-mime-database");
        QTemporaryDir scratch{u"/dev/shm/w70b2-XXXXXX"_s};
        QVERIFY(scratch.isValid());
        const QString data = scratch.filePath(u"data"_s), bin = scratch.filePath(u"bin"_s), invoked = scratch.filePath(u"invoked.log"_s);
        QDir().mkpath(data + u"/mime/packages"_s); QDir().mkpath(data + u"/thumbnailers"_s); QDir().mkpath(bin);
        {   // a MIME type of its own (glob *.hangtest) and a thumbnailer for it that records its pid and then sleeps
            QFile x(data + u"/mime/packages/x-hangtest.xml"_s); QVERIFY(x.open(QIODevice::WriteOnly));
            x.write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<mime-info xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\"><mime-type type=\"application/x-hangtest\"><comment>hang test</comment><glob pattern=\"*.hangtest\"/></mime-type></mime-info>\n");
            x.close();   // update-mime-database reads it next
            QFile s(bin + u"/fake-hang.sh"_s); QVERIFY(s.open(QIODevice::WriteOnly));
            s.write(QByteArray("#!/bin/sh\necho \"$$ $1\" >> ") + invoked.toUtf8() + QByteArray("\nexec sleep 25\n"));
            s.close(); s.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
            QFile t(data + u"/thumbnailers/fake-hang.thumbnailer"_s); QVERIFY(t.open(QIODevice::WriteOnly));
            t.write(QByteArray("[Thumbnailer Entry]\nTryExec=") + bin.toUtf8() + QByteArray("/fake-hang.sh\nExec=") + bin.toUtf8() + QByteArray("/fake-hang.sh %i %o %s\nMimeType=application/x-hangtest;\n"));
            t.close();
            QProcess db; db.start(u"update-mime-database"_s, {data + u"/mime"_s}); QVERIFY(db.waitForFinished(20000) && db.exitCode() == 0);
        }
        QTemporaryDir files{u"/dev/shm/w70b2f-XXXXXX"_s};
        for(int i = 0; i < 6; ++i) { QFile f(files.filePath(u"a%1.hangtest"_s.arg(i))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("hello"); }   // these sort first
        makePictures(files.path(), 12);
        QProcessEnvironment extra;
        extra.insert(u"XDG_DATA_HOME"_s, data);
        extra.insert(u"EXPLORERQT_FD_TEST_STUCK_MS"_s, u"600"_s);
        const RealRun run = runRealDialog("ShowThumbnails=true", files.path(), 12, extra);
        // whatever happened, the stuck fake programs go (they were exec'd sleepers: the pid is the sleeper's)
        QFile log(invoked);
        QList<int> pids;
        if(log.open(QIODevice::ReadOnly)) for(const QByteArray& line : log.readAll().split('\n')) if(!line.isEmpty()) pids << line.split(' ').value(0).toInt();
        const auto reap = qScopeGuard([&] { for(const int pid : pids) if(pid > 1) ::kill(pid, SIGKILL); });
        QVERIFY2(run.error.isEmpty(), qPrintable(run.error));
        QVERIFY2(!pids.isEmpty(), qPrintable(u"the fake thumbnailer was never invoked: the test proves nothing (started %1, loaded %2, abandoned %3, colours %4)"_s.arg(run.state.value(u"thumbsStarted"_s).toInt(-1)).arg(run.state.value(u"thumbsLoaded"_s).toInt(-1)).arg(run.state.value(u"thumbsAbandoned"_s).toInt(-1)).arg(run.colours)));
        QVERIFY2(run.colours >= 5, qPrintable(u"%1 of 12 colours painted: the hung thumbnailer held the workers"_s.arg(run.colours)));
        QVERIFY2(run.state.value(u"thumbsAbandoned"_s).toInt() >= 1, "no job was abandoned");
        QVERIFY2(pids.size() <= 4, qPrintable(u"the hung type was asked %1 times"_s.arg(pids.size())));   // a worker each, once: never one program per file
        // the six files of the hung type: only the ones the workers had in hand were started; the type is not asked again (the twelve pictures are)
        QVERIFY2(run.state.value(u"thumbsStarted"_s).toInt() <= ExplorerFdThumbs::workerCount() + 12, qPrintable(u"%1 jobs started"_s.arg(run.state.value(u"thumbsStarted"_s).toInt())));
#else
        QSKIP("needs the explorerqt binary");
#endif
    }

    // Pictures of the dialog for the reviewer (only when FDTHUMBS_SHOTS names a folder; FDTHUMBS_DARK=1 for the dark scheme, QT_SCALE_FACTOR for the DPR): the
    // six modes with pictures of three proportions (landscape, portrait, square: each a colour quadrant pattern with a diagonal, so a stretch or a wrong crop
    // is visible), a folder and a text file (the icon of the type), a row selected and another one under the pointer.
    static void makePatterned(const QString& dir, int count) {
        QDir().mkpath(dir);
        for(int i = 0; i < count; ++i) {
            const QSize sizes[] = {QSize(400, 300), QSize(300, 400), QSize(400, 400)};
            const QSize sz = sizes[i % 3];
            QImage img(sz, QImage::Format_RGB32);
            QPainter p(&img);
            const QColor base = colourOf(i);
            p.fillRect(QRect(0, 0, sz.width() / 2, sz.height() / 2), base);
            p.fillRect(QRect(sz.width() / 2, 0, sz.width() / 2, sz.height() / 2), base.darker(160));
            p.fillRect(QRect(0, sz.height() / 2, sz.width() / 2, sz.height() / 2), base.lighter(150));
            p.fillRect(QRect(sz.width() / 2, sz.height() / 2, sz.width() / 2, sz.height() / 2), QColor(250, 250, 250));
            p.setPen(QPen(Qt::black, 14));
            p.drawLine(0, 0, sz.width(), sz.height());
            p.end();
            img.save(dir + u"/img-%1.png"_s.arg(i, 4, 10, QLatin1Char('0')), "PNG");
        }
    }
    void capturesForReview() {
        const QString out = qEnvironmentVariable("FDTHUMBS_SHOTS");
        if(out.isEmpty()) QSKIP("set FDTHUMBS_SHOTS=<dir> to write the pictures");
        const bool dark = qEnvironmentVariableIntValue("FDTHUMBS_DARK") != 0;
        if(dark) { QPalette d; d.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); d.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0)); d.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); d.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0)); QApplication::setPalette(d); }
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePatterned(dir.path(), 30);
        QDir().mkpath(dir.filePath(u"Pasta"_s));
        QFile note(dir.filePath(u"a-nota.txt"_s));   // sorts before the pictures: the icon of the type is on the first screen of every mode
        QVERIFY(note.open(QIODevice::WriteOnly));
        note.write("hello");
        note.close();
        ExplorerFdParts parts;
        openAt(parts, dir.path(), 5, 420);
        const char* names[] = {"extra-large", "large", "medium", "small", "list", "details"};
        for(const int mode : {5, 4, 3, 2, 1, 0}) {
            parts.viewMenu()->actions().value(mode)->trigger();
            QTest::qWait(250);
            for(const int r : visibleRows(parts)) if(r < 12) QTRY_VERIFY_WITH_TIMEOUT(isThumbnail(list(parts), r) || r < 2, 10000);   // rows 0 and 1 are the folder and the text file: they keep the icon of the type
            QTest::qWait(300);
            const QList<int> shown = visibleRows(parts);
            QAbstractItemView* v = list(parts);
            if(shown.size() > 4) {   // the row at 2 selected, the row at 4 under the pointer
                v->selectionModel()->setCurrentIndex(v->model()->index(shown.at(2), 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                QTest::mouseMove(v->viewport(), v->visualRect(v->model()->index(shown.at(4), 0)).center());
                QTest::qWait(200);
            }
            QVERIFY(parts.grab().save(out + u"/thumbs-"_s + QString::fromLatin1(names[mode]) + (dark ? u"-dark"_s : u"-light"_s) + u".png"_s));
        }
    }

    // FDTHUMBS_LIBFM=1: what libfm's OWN loader does in the same dialog (the reason the dialog has its own). Not a gate: it prints what was measured, for
    // docs/fidelity/file-dialog-parts.md section 11. It answers the rows that are painted, and a scroll that jumps over pages is answered page by page.
    void libfmOwnLoaderFollowsPaintsAndNeverWithdraws_data() {
        QTest::addColumn<int>("modeIndex");
        QTest::newRow("details") << 5;
        QTest::newRow("large icons") << 1;
    }
    void libfmOwnLoaderFollowsPaintsAndNeverWithdraws() {
        if(qEnvironmentVariableIsEmpty("FDTHUMBS_LIBFM")) QSKIP("set FDTHUMBS_LIBFM=1");
        QFETCH(int, modeIndex);
        g_on = false;   // no loader of ours
        QTemporaryDir dir{u"/dev/shm/w70-XXXXXX"_s};
        makePictures(dir.path(), 1500);
        ExplorerFdParts parts;
        openAt(parts, dir.path(), modeIndex);
        Fm::ProxyFolderModel* proxy = parts.view()->model();
        auto* source = qobject_cast<Fm::FolderModel*>(proxy->sourceModel());
        QVERIFY(source);
        QSignalSpy answered(source, &Fm::FolderModel::thumbnailLoaded);
        proxy->setShowThumbnails(true);
        QTest::qWait(1500);
        const int standing = answered.count();
        const int onScreen = visibleRows(parts).size();
        QScrollBar* bar = list(parts)->verticalScrollBar();
        for(int i = 1; i <= 8; ++i) { bar->setValue(i * (bar->maximum() / 9)); QTest::qWait(60); }
        QTest::qWait(8000);
        qInfo().noquote() << u"LIBFM mode=%1 rows on screen=%2 answered while standing=%3 answered after a jump scroll of 8 pages=%4 (every page that was painted)"_s.arg(modeIndex).arg(onScreen).arg(standing).arg(answered.count());
    }

    // FDTHUMBS_BENCH=1: the numbers of the table in docs/fidelity/file-dialog-parts.md (taskset -c 0, median of 5 interleaved runs)
    void bench() {
        if(qEnvironmentVariableIsEmpty("FDTHUMBS_BENCH")) QSKIP("set FDTHUMBS_BENCH=1");
        g_on = qEnvironmentVariableIsEmpty("FDTHUMBS_ON") || qEnvironmentVariableIntValue("FDTHUMBS_ON") != 0;   // init() switched it on: the bench runs both ways
        const QString big = bigFolder(), pics = picturesFolder();
        openCost(u"open50k-details"_s, big, 5, 50000);
        openCost(u"open50k-icons96"_s, big, 1, 50000);
        openCost(u"open2000pics-details"_s, pics, 5, 2000);
        openCost(u"open2000pics-icons96"_s, pics, 1, 2000);
        openCost(u"open2000pics-icons128"_s, pics, 0, 2000);
        scrollCost(u"scroll2000pics-icons96"_s, pics, 1);
        scrollCost(u"scroll2000pics-details"_s, pics, 5);
    }
};

QTEST_MAIN(TstFdThumbs)
#include "tst_fdthumbs.moc"
