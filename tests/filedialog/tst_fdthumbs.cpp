// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// W70 (thumbnails in the file dialog, any view mode, loaded only for the rows on screen).
// This first batch is the BENCH that measured the dialog before the change (FDTHUMBS_BENCH=1): CPU time of the GUI thread, malloc calls (LD_PRELOAD
// counter, optional) and resident memory for opening a 50 000-file folder and a 2 000-picture folder, and the worst frame of a scroll through it.
#include "explorerfdparts.h"

#include "explorerfdcore.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QMenu>
#include <QScrollBar>
#include <QTreeView>
#include <QtTest>

#include <dlfcn.h>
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
                QImage img(64, 48, QImage::Format_RGB32);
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

private Q_SLOTS:
    void initTestCase() {
        ExplorerFd::Environment env;
        env.homeDir = QDir::homePath();
#ifdef FDTHUMBS_API
        env.thumbnails.enabled = qEnvironmentVariableIntValue("FDTHUMBS_ON") != 0;
#endif
        ExplorerFd::setEnvironment(env);
    }

    // FDTHUMBS_BENCH=1: the numbers of the table in docs/fidelity/file-dialog-parts.md (taskset -c 0, median of 5 interleaved runs)
    void bench() {
        if(qEnvironmentVariableIsEmpty("FDTHUMBS_BENCH")) QSKIP("set FDTHUMBS_BENCH=1");
        const QString big = bigFolder(), pics = picturesFolder();
        openCost(u"open50k-details"_s, big, 5, 50000);
        openCost(u"open50k-icons96"_s, big, 1, 50000);
        openCost(u"open2000pics-details"_s, pics, 5, 2000);
        openCost(u"open2000pics-icons96"_s, pics, 1, 2000);
        openCost(u"open2000pics-icons128"_s, pics, 0, 2000);
        // a scroll through the whole picture folder, one page per step: the worst frame is the longest CPU slice of one step on the GUI thread
        {
            ExplorerFdParts parts;
            parts.resize(704, 400);
            parts.show();
            QVERIFY(QTest::qWaitForWindowExposed(&parts));
            parts.viewMenu()->actions().value(1)->trigger();
            parts.setDirectory(pics);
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
            }
            QTest::qWait(500);
            report(u"scroll2000pics-icons96 (extra=worst frame ms)"_s, sum, m0, r0, worst);
            qInfo().noquote() << u"BENCH scroll-process-cpu_ms=%1"_s.arg(processCpuMs() - p0, 0, 'f', 1);
        }
    }
};

QTEST_MAIN(TstFdThumbs)
#include "tst_fdthumbs.moc"
