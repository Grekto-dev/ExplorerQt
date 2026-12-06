// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 47: the icon of a file follows the default application of its type (docs/fidelity/app-file-icons.md). Real GIO (g_app_info_get_default_for_type),
// real libfm folder model, real proxy and a real offscreen window, with PRIVATE XDG directories (a fake notepad and a fake player, their icons in a fake
// system theme, a private mimeapps.list): nothing of the user's profile or applications is read, nothing is ever launched.
#include "application.h"
#include "explorerappicons.h"
#include "explorercontent.h"
#include "explorerdetailspane.h"
#include "explorerfdcore.h"
#include "explorerfdparts.h"
#include "explorerfileicon.h"
#include "explorericons.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include "explorerwindowsicons.h"
#include "synthetic_windows_set.h"
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folder.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QListView>
#include <QPainter>
#include <QSaveFile>
#include <QAbstractItemView>
#include <QCryptographicHash>
#include <QMenu>
#include <QTemporaryDir>
#include <QTreeView>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QString g_root;   // the private XDG tree, made before the Application exists

constexpr int kSizes[] = {16, 24, 32, 48, 96, 256};

QRgb fillOf(int size) {   // the size of the file it came from is in its colour: a wrong pick is visible in one pixel
    switch(size) {
    case 16: return qRgb(200, 30, 30);
    case 24: return qRgb(30, 200, 30);
    case 32: return qRgb(30, 30, 200);
    case 48: return qRgb(200, 200, 30);
    case 96: return qRgb(30, 200, 200);
    default: return qRgb(200, 30, 200);
    }
}

QImage makeIcon(int size, QRgb fill, int salt) {   // 1 px black frame, solid fill, a diagonal in another colour (not symmetric: a flip shows)
    QImage img(size, size, QImage::Format_ARGB32);
    img.fill(fill);
    for(int i = 0; i < size; ++i) {
        img.setPixel(i, 0, qRgb(0, 0, 0)); img.setPixel(i, size - 1, qRgb(0, 0, 0));
        img.setPixel(0, i, qRgb(0, 0, 0)); img.setPixel(size - 1, i, qRgb(0, 0, 0));
        if(i > 1 && i < size - 2) img.setPixel(i, (i + salt) % (size - 4) + 2, qRgb(255, 255, 255));
    }
    return img;
}

bool writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

QString desktopFile(const QString& name, const QString& icon, const QStringList& mimes) {
    return u"[Desktop Entry]\nType=Application\nName="_s + name + u"\nExec=/bin/true %f\nIcon="_s + icon + u"\nMimeType="_s + mimes.join(u';') + u";\n"_s;
}

QString mimeapps(const QStringList& lines) { return u"[Default Applications]\n"_s + lines.join(u'\n') + u'\n'; }

QImage px(const QIcon& icon, int logical, double dpr = 1.0) {
    return icon.pixmap(QSize(logical, logical), dpr).toImage().convertToFormat(QImage::Format_ARGB32);
}

int inotifyFds() {
    int n = 0;
    if(DIR* d = opendir("/proc/self/fd")) {
        while(dirent* e = readdir(d)) {
            char link[256];
            const QByteArray path = QByteArray("/proc/self/fd/") + e->d_name;
            const ssize_t len = readlink(path.constData(), link, sizeof(link) - 1);
            if(len > 0) { link[len] = 0; if(QByteArray(link).contains("inotify")) ++n; }
        }
        closedir(d);
    }
    return n;
}

double threadCpuMs() {
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}
double processCpuMs() {
    timespec ts;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}
}   // namespace

class AppIconsTest : public QObject {
    Q_OBJECT
    QTemporaryDir files_;
    QString dir_;
    std::shared_ptr<Fm::Folder> keep_;
    double idleBaselineMs_ = 0;

    static std::shared_ptr<Fm::Folder> load(const QString& path, Fm::FolderModel& model) {
        auto folder = Fm::Folder::fromPath(Fm::FilePath::fromLocalPath(path.toLocal8Bit().constData()));
        model.setFolder(folder);
        return folder;
    }
    static QModelIndex find(const QAbstractItemModel& m, const QString& name) {
        for(int r = 0; r < m.rowCount(); ++r) if(m.index(r, 0).data(Qt::EditRole).toString() == name) return m.index(r, 0);
        return {};
    }
    static QIcon decoration(const QAbstractItemModel& m, const QString& name) {
        const QModelIndex i = find(m, name);
        return i.isValid() ? m.data(i, Qt::DecorationRole).value<QIcon>() : QIcon();
    }
    static std::shared_ptr<const Fm::FileInfo> infoOf(const QAbstractItemModel& m, const QString& name) {
        return find(m, name).data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>();
    }
    static QString mimeappsPath() { return g_root + u"/config/mimeapps.list"_s; }
    static void setMimeapps(const QStringList& lines) {   // replaced by rename, as the real writers (g_key_file / the settings pages) do
        QSaveFile f(mimeappsPath());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(mimeapps(lines).toUtf8());
        QVERIFY(f.commit());
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(files_.isValid());
        dir_ = files_.path() + u"/f"_s;
        QVERIFY(QDir().mkpath(dir_ + u"/sub"_s));
        for(const char* n : {"a.txt", "b.mp4", "c.png", "e.mp3"}) QVERIFY(writeFile(dir_ + u'/' + QString::fromLatin1(n), "x"));
        QVERIFY(writeFile(dir_ + u"/d.zzz9"_s, QByteArray("\x00\x01\x02\x03\xff\xfe", 6)));   // binary: no type, no application
        QVERIFY(writeFile(dir_ + u"/run.sh"_s, "#!/bin/sh\nexit 0\n"));
        QVERIFY(QFile::setPermissions(dir_ + u"/run.sh"_s, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        // libfm's folder monitor makes GIO's ONE shared inotify instance; the singleton of the feature (its watches included) must add none to it.
        keep_ = Fm::Folder::fromPath(Fm::FilePath::fromLocalPath(dir_.toLocal8Bit().constData()));
        QTest::qWait(400);
        const int fds0 = inotifyFds();
        QVERIFY(fds0 >= 1);
        QVERIFY(ExplorerAppIcons::notifier());
        QVERIFY(ExplorerAppIcons::watchCountForTests() >= 2);
        QCOMPARE(inotifyFds(), fds0);
        // what an idle second of this process costs before the feature has anything to do (the floor the rest test compares with)
        QTest::qWait(300);
        const double t0 = processCpuMs();
        QTest::qWait(2000);
        idleBaselineMs_ = processCpuMs() - t0;
        qInfo() << "idle floor of the process (2 s):" << idleBaselineMs_ << "ms";
        ExplorerAppIcons::setSystemThemeForTests(u"faketheme"_s);
        ExplorerAppIcons::setInvalidateDelayMsForTests(400);
    }

    // The types that never get an application icon: programs, scripts, desktop entries, shortcuts, folders.
    void whichTypesAreEligible() {
        for(const char* m : {"inode/directory", "application/x-executable", "application/x-sharedlib", "application/x-desktop", "application/x-shellscript",
                             "application/x-ms-shortcut", "application/x-powershell", "inode/x-shortcut"})
            QVERIFY2(ExplorerAppIcons::ineligibleForTests(QString::fromLatin1(m)), m);
        for(const char* m : {"text/plain", "video/mp4", "audio/mpeg", "image/png", "application/pdf", "application/zip", "text/markdown"})
            QVERIFY2(!ExplorerAppIcons::ineligibleForTests(QString::fromLatin1(m)), m);
    }

    // RED/GREEN core: before (the feature off, the same binary) a.txt has the generic icon of the type; after, the icon of the fake notepad at every size,
    // pixel for pixel, at the three device pixel ratios, and the generic icon comes back for a type without an application.
    void theAppIconReplacesTheTypeIconPixelForPixel() {
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        const auto txt = infoOf(proxy, u"a.txt"_s);
        QVERIFY(txt);
        const QIcon generic = ExplorerFileIcon::fromInfo(txt->icon());
        QVERIFY(!generic.isNull());

        ExplorerAppIcons::setEnabledForTests(false);   // BEFORE
        const QIcon before = decoration(proxy, u"a.txt"_s);
        QVERIFY(!before.isNull());
        QCOMPARE(px(before, 48), px(generic, 48));
        ExplorerAppIcons::setEnabledForTests(true);   // AFTER

        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) != px(generic, 48), 5000);
        const QIcon after = decoration(proxy, u"a.txt"_s);
        for(const int size : kSizes) {   // 1x: the file of exactly that size, byte for byte
            QVERIFY2(px(after, size) == makeIcon(size, fillOf(size), 3), qPrintable(u"size %1"_s.arg(size)));
        }
        // 20 px (between 16 and 24): the file of the nearest larger size, reduced; the solid area keeps its colour
        const QImage twenty = px(after, 20);
        QCOMPARE(twenty.size(), QSize(20, 20));
        QCOMPARE(twenty.pixel(10, 3), fillOf(24));
        for(const double dpr : {1.5, 2.0}) {   // the device box picks the file: 32 x 1.5 = 48, 24 x 2 = 48, 128 x 2 = 256, 48 x 2 = 96
            const struct { int logical; int file; } cases[] = {{32, 48}, {24, 48}, {128, 256}, {48, 96}};
            for(const auto& c : cases) {
                const int device = qRound(c.logical * dpr);
                if(device != c.file) continue;
                const QImage got = px(after, c.logical, dpr);
                QCOMPARE(got.size(), QSize(c.file, c.file));
                QVERIFY2(got == makeIcon(c.file, fillOf(c.file), 3), qPrintable(u"dpr %1 box %2"_s.arg(dpr).arg(c.logical)));
            }
        }
        // a type with no application at all keeps exactly the icon of its type
        const auto zzz = infoOf(proxy, u"d.zzz9"_s);
        QVERIFY(zzz);
        QTest::qWait(300);
        QCOMPARE(px(decoration(proxy, u"d.zzz9"_s), 48), px(ExplorerFileIcon::fromInfo(zzz->icon()), 48));
        // another type has ITS application's icon: the fake viewer names an absolute file in Icon=, the fake player an icon of the PARENT theme
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"c.png"_s), 48) == makeIcon(48, qRgb(10, 20, 30), 5), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"b.mp4"_s), 48) == makeIcon(48, qRgb(250, 120, 0), 7), 5000);
    }

    // A folder, a shell script and a picture's folder never get the badge: the same icon as without the feature.
    void foldersAndScriptsKeepTheirIcons() {
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);   // the batch of the other types has landed
        for(const QString& name : {u"sub"_s, u"run.sh"_s}) (void)decoration(proxy, name);
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 5000);
        QTest::qWait(300);
        // (the private mimeapps.list names the fake notepad for folders, shell scripts and shortcuts too: it must still not be drawn)
        for(const QString& name : {u"sub"_s, u"run.sh"_s}) {
            const auto info = infoOf(proxy, name);
            QVERIFY(info);
            const QImage got = px(decoration(proxy, name), 48), want = px(ExplorerFileIcon::fromInfo(info->icon()), 48);
            QVERIFY2(got == want, qPrintable(name));
            QVERIFY2(got != makeIcon(48, fillOf(48), 3), qPrintable(name));
        }
    }

    // The system theme chain: an icon only the parent theme has (the fake player), and the pixmap is picked from the right directory.
    void theIconComesFromTheSystemThemeChain() {
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"e.mp3"_s), 48) == makeIcon(48, qRgb(250, 120, 0), 7), 5000);   // audio/mpeg -> fake player, icon in the parent theme
    }

    // Rest is rest: with every type resolved nothing is pending, no timer runs, and an idle second costs no CPU.
    void restStaysIdle() {
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 5000);
        QTest::qWait(600);
        const int batches = ExplorerAppIcons::batchCountForTests();
        const double t0 = processCpuMs();
        QTest::qWait(2000);
        const double used = processCpuMs() - t0;
        qInfo() << "idle 2 s:" << used << "ms of process CPU";
        QVERIFY2(used <= idleBaselineMs_ + 6.0, qPrintable(u"%1 ms vs the floor of %2 ms"_s.arg(used).arg(idleBaselineMs_)));
        QCOMPARE(ExplorerAppIcons::batchCountForTests(), batches);
        QCOMPARE(ExplorerAppIcons::pendingForTests(), 0);
    }

    // The cache is by TYPE: 50 000 files of 30 extensions cost one batch of at most 30 resolutions, and the loop that asks for every icon costs
    // no more than 5 % of CPU over the same loop with the feature off (same binary, best of 3, thread CPU clock).
    void fiftyThousandFilesResolveOncePerType() {
        QTemporaryDir big;
        QVERIFY(big.isValid());
        const QStringList exts = {u"txt"_s, u"mp4"_s, u"png"_s, u"mp3"_s, u"pdf"_s, u"zip"_s, u"html"_s, u"json"_s, u"md"_s, u"csv"_s, u"xml"_s, u"jpg"_s, u"gif"_s, u"svg"_s, u"flac"_s,
                                  u"ogg"_s, u"wav"_s, u"webm"_s, u"mkv"_s, u"avi"_s, u"doc"_s, u"odt"_s, u"ods"_s, u"tar"_s, u"gz"_s, u"7z"_s, u"iso"_s, u"log"_s, u"ini"_s, u"zzz9"_s};
        QCOMPARE(exts.size(), 30);
        for(int i = 0; i < 50000; ++i) {
            QFile f(big.path() + u"/n"_s + QString::number(i) + u'.' + exts.at(i % exts.size()));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        }
        Fm::FolderModel model;
        const auto folder = load(big.path(), model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 50000, 120000);

        ExplorerAppIcons::setEnabledForTests(true);
        ExplorerAppIcons::resetForTests();
        const int before = ExplorerAppIcons::resolutionCountForTests();
        const int rows = proxy.rowCount();
        const auto walk = [&] {
            int icons = 0;
            for(int r = 0; r < rows; ++r) icons += proxy.index(r, 0).data(Qt::DecorationRole).value<QIcon>().isNull() ? 0 : 1;
            return icons;
        };
        QCOMPARE(walk(), rows);   // the first pass paints generic icons and queues the types
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 10000);
        const int resolutions = ExplorerAppIcons::resolutionCountForTests() - before;
        qInfo() << "50 000 files," << exts.size() << "extensions:" << resolutions << "resolutions in" << ExplorerAppIcons::batchCountForTests() << "batches,"
                << ExplorerAppIcons::knownTypesForTests() << "known types";
        QVERIFY2(resolutions <= 30, qPrintable(u"%1 resolutions"_s.arg(resolutions)));
        QVERIFY(resolutions >= 5);
        QCOMPARE(walk(), rows);
        QCOMPARE(ExplorerAppIcons::resolutionCountForTests() - before, resolutions);   // the second and third passes resolve nothing

        double on = 1e18, off = 1e18;
        for(int round = 0; round < 3; ++round) {
            ExplorerAppIcons::setEnabledForTests(true);
            double t = threadCpuMs();
            walk();
            on = qMin(on, threadCpuMs() - t);
            ExplorerAppIcons::setEnabledForTests(false);
            t = threadCpuMs();
            walk();
            off = qMin(off, threadCpuMs() - t);
        }
        ExplorerAppIcons::setEnabledForTests(true);
        qInfo() << "icon loop over 50 000 rows (thread CPU, best of 3): feature on" << on << "ms, off" << off << "ms, ratio" << on / off;
        const double perRowNs = (on - off) * 1e6 / rows;
        qInfo() << "extra cost per painted row:" << perRowNs << "ns (a view paints ~50 rows, never 50 000)";
        QVERIFY2(perRowNs < 250.0 || on <= off * 1.05 + 2.0, qPrintable(u"on %1 ms vs off %2 ms"_s.arg(on).arg(off)));
    }

    // Changing mimeapps.list from outside (replace by rename, as every writer does) changes the icon by itself, within the coalescing window.
    void changingTheChoiceFromOutsideUpdatesTheIconByItself() {
        ExplorerAppIcons::resetForTests();
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
        QSignalSpy changed(ExplorerAppIcons::notifier(), &ExplorerAppIcons::Notifier::changed);
        const int dataChangedBefore = 0;
        QSignalSpy dc(&proxy, &QAbstractItemModel::dataChanged);
        QElapsedTimer clock;
        clock.start();
        setMimeapps({u"text/plain=fake-player.desktop"_s, u"video/mp4=fake-player.desktop"_s, u"audio/mpeg=fake-player.desktop"_s, u"image/png=fake-viewer.desktop"_s});
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, qRgb(250, 120, 0), 7), 5000);
        const qint64 latency = clock.elapsed();
        qInfo() << "mimeapps.list replaced -> the icon of a.txt changed after" << latency << "ms (coalescing 400 ms)";
        QVERIFY2(latency < 2500, qPrintable(u"%1 ms"_s.arg(latency)));
        QVERIFY(changed.count() >= 1);
        QVERIFY(dc.count() > dataChangedBefore);
        // and back, with the same file replaced again (a watch that died with the first replacement would miss this one)
        setMimeapps({u"text/plain=fake-notepad.desktop"_s, u"video/mp4=fake-player.desktop"_s, u"audio/mpeg=fake-player.desktop"_s, u"image/png=fake-viewer.desktop"_s});
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
        setMimeapps({u"text/plain=fake-player.desktop"_s, u"video/mp4=fake-player.desktop"_s, u"audio/mpeg=fake-player.desktop"_s});
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, qRgb(250, 120, 0), 7), 5000);
        setMimeapps({u"text/plain=fake-notepad.desktop"_s, u"video/mp4=fake-player.desktop"_s, u"audio/mpeg=fake-player.desktop"_s, u"image/png=fake-viewer.desktop"_s});
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
    }

    // A burst of writes (an installer touches mimeapps.list and a dozen .desktop files) is ONE refresh of the known types, not one per event.
    void aBurstOfChangesIsOneRefresh() {
        ExplorerAppIcons::resetForTests();
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 5000);
        QTest::qWait(700);
        const int batches = ExplorerAppIcons::batchCountForTests();
        for(int i = 0; i < 8; ++i) {
            setMimeapps({u"text/plain=fake-notepad.desktop"_s, u"video/mp4=fake-player.desktop"_s, u"audio/mpeg=fake-player.desktop"_s, u"image/png=fake-viewer.desktop"_s,
                         u"# burst %1"_s.arg(i)});
            QTest::qWait(30);
        }
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerAppIcons::batchCountForTests() > batches, 5000);
        QTest::qWait(1200);
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 5000);
        qInfo() << "8 writes in 240 ms ->" << ExplorerAppIcons::batchCountForTests() - batches << "refresh batch(es)";
        QVERIFY(ExplorerAppIcons::batchCountForTests() - batches <= 2);
    }

    // Removing the application (its .desktop file) puts the generic icon back; installing it again brings the icon back. No F5, nothing polled.
    void removingTheApplicationGoesBackToTheGenericIcon() {
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        const auto txt = infoOf(proxy, u"a.txt"_s);
        QVERIFY(txt);
        const QImage generic = px(ExplorerFileIcon::fromInfo(txt->icon()), 48);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
        const QString desktop = g_root + u"/share/applications/fake-notepad.desktop"_s;
        const QByteArray content = [&] { QFile f(desktop); f.open(QIODevice::ReadOnly); return f.readAll(); }();
        QVERIFY(QFile::remove(desktop));
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == generic, 5000);
        QVERIFY(writeFile(desktop, content));
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
    }

    // GIO answers a monitor on a directory that does not exist with a retry of inotify_add_watch every ~4 s for as long as the process lives (a wake-up
    // of its main-context thread with nothing to do: measured as 0.3 wake-ups/s of an idle window). The private tree has two such places
    // (XDG_DATA_HOME/applications and XDG_CONFIG_DIRS): they are waited for from their deepest existing ancestor, never monitored themselves.
    void aMissingDirectoryIsWaitedForFromItsParentNotPolled() {
        const QStringList dirs = ExplorerAppIcons::watchedDirsForTests();
        QVERIFY(dirs.size() >= 2);
        for(const QString& d : dirs) QVERIFY2(QFileInfo(d).isDir(), qPrintable(u"a monitor on a missing path: "_s + d));
        const QStringList waiting = ExplorerAppIcons::waitingForTests();
        QVERIFY2(waiting.contains(QDir::cleanPath(g_root + u"/data/applications"_s)), qPrintable(waiting.join(u' ')));
        QVERIFY2(waiting.contains(QDir::cleanPath(g_root + u"/xdgconfig"_s)), qPrintable(waiting.join(u' ')));
        QVERIFY(!QFileInfo::exists(g_root + u"/data/applications"_s));
    }

    // ...and when the waited-for directory appears, it is picked up by itself (the first application the user installs for himself): the choice of
    // audio/mpeg names an application that exists nowhere yet, then the user's applications directory is created with it.
    void aDirectoryThatAppearsLaterIsPickedUp() {
        ExplorerAppIcons::resetForTests();
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        const QStringList rest = {u"text/plain=fake-notepad.desktop"_s, u"video/mp4=fake-player.desktop"_s, u"image/png=fake-viewer.desktop"_s};
        setMimeapps(rest + QStringList{u"audio/mpeg=fake-late.desktop"_s});
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
        (void)decoration(proxy, u"e.mp3"_s);   // the type is asked for now: its answer (no application: the named one is not there) lands before the directory exists
        QTest::qWait(300);
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 5000);
        QTest::qWait(700);   // (and the batch of the change of choice, 400 ms after the write of mimeapps.list)
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 5000);
        const QImage notepad = makeIcon(48, fillOf(48), 3);
        QVERIFY(px(decoration(proxy, u"e.mp3"_s), 48) != notepad);   // the named application is not there: not its icon
        QElapsedTimer clock;
        clock.start();
        QVERIFY(writeFile(g_root + u"/data/applications/fake-late.desktop"_s, desktopFile(u"Fake Late"_s, u"fake-notepad"_s, {u"audio/mpeg"_s}).toUtf8()));
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"e.mp3"_s), 48) == notepad, 5000);
        const qint64 latency = clock.elapsed();
        qInfo() << "applications directory created -> the icon of e.mp3 changed after" << latency << "ms";
        QVERIFY2(latency < 2500, qPrintable(u"%1 ms"_s.arg(latency)));
        QVERIFY2(latency >= 300, qPrintable(u"%1 ms: the change must come from the watcher (coalesced 400 ms), not from an old batch"_s.arg(latency)));
        QVERIFY(!ExplorerAppIcons::waitingForTests().contains(QDir::cleanPath(g_root + u"/data/applications"_s)));   // now watched itself
        // leave the tree as the other slots expect it
        QFile::remove(g_root + u"/data/applications/fake-late.desktop"_s);
        QDir().rmdir(g_root + u"/data/applications"_s);
        setMimeapps(rest + QStringList{u"audio/mpeg=fake-player.desktop"_s});
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"e.mp3"_s), 48) == makeIcon(48, qRgb(250, 120, 0), 7), 5000);
    }

    // One watcher set per process, shared GIO inotify: the number of inotify instances does not grow with windows or tabs.
    void noNewInotifyInstanceAndAFewWatches() {
        const int watches = ExplorerAppIcons::watchCountForTests();
        QVERIFY(watches >= 2 && watches <= 12);
        std::vector<std::unique_ptr<MainWindow>> windows;
        int afterFirst = -1;
        for(int i = 0; i < 3; ++i) {
            windows.emplace_back(new MainWindow(Fm::FilePath::fromLocalPath(dir_.toUtf8().constData())));
            windows.back()->resize(900, 600);
            windows.back()->show();
            QTest::qWait(250);
            if(i == 0) afterFirst = inotifyFds();   // the first window may start the application's own watchers; the others must add none
        }
        QCOMPARE(ExplorerAppIcons::watchCountForTests(), watches);
        QCOMPARE(inotifyFds(), afterFirst);
        // the real view paints the application's icon (row 0 of Details is a.txt: sub is the folder, first)
        auto* page = windows.front()->currentPage();
        QVERIFY(page);
        QTRY_VERIFY_WITH_TIMEOUT(page->folderView()->model()->rowCount() >= 7, 10000);
        windows.clear();
    }

    // The application's icon is the same in every icon theme and both colour schemes (Fluent, the Windows set, light, dark); the icon of a type
    // WITHOUT an application is what that theme and scheme give it: the fallback follows the theme.
    void theAppIconDoesNotDependOnTheIconTheme() {
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        const auto none = infoOf(proxy, u"d.zzz9"_s);
        QVERIFY(none);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
        const QPalette original = QApplication::palette();
        SyntheticWindows::Set windows;
        QVERIFY(windows.ok());
        QVERIFY(WindowsIcons::load(nullptr, false));
        QImage genericBy[2][2];   // [theme][scheme]
        for(const int theme : {0, 1}) {   // 0 = Fluent, 1 = the Windows set (synthetic files)
            for(const int dark : {0, 1}) {
                QPalette p = original;
                p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
                p.setColor(QPalette::WindowText, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
                p.setColor(QPalette::Base, dark ? QColor(32, 32, 32) : QColor(255, 255, 255));
                p.setColor(QPalette::Text, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
                QApplication::setPalette(p);
                qputenv("EXPLORER_ICON_SET", theme == 1 ? "windows" : "fluent");   // wins over the preference, never downloads
                ExplorerIcons::setWindowsSetPreferred(theme == 1);
                ExplorerIcons::installTheme();
                QCoreApplication::processEvents();
                const QString label = u"theme %1 scheme %2"_s.arg(theme).arg(dark);
                for(const int size : kSizes) QVERIFY2(px(decoration(proxy, u"a.txt"_s), size) == makeIcon(size, fillOf(size), 3), qPrintable(label + u" size "_s + QString::number(size)));
                const QImage generic = px(decoration(proxy, u"d.zzz9"_s), 48);
                QVERIFY2(generic == px(ExplorerFileIcon::fromInfo(none->icon()), 48), qPrintable(label));
                QVERIFY2(!generic.isNull() && generic != makeIcon(48, fillOf(48), 3), qPrintable(label));
                genericBy[theme][dark] = generic;
            }
        }
        QVERIFY2(genericBy[0][0] != genericBy[1][0], "the generic icon follows the icon theme");
        qputenv("EXPLORER_ICON_SET", "fluent");
        ExplorerIcons::setWindowsSetPreferred(false);
        ExplorerIcons::installTheme();
        QApplication::setPalette(original);
    }

    // A video thumbnail keeps its frame (as in the reference) and gets the application's icon as a stamp on its lower right corner; pictures and
    // documents never get one. The stamp is 16 / 24 / 48 px for a thumbnail of up to 64 / 128 / larger.
    void aVideoThumbnailGetsTheApplicationStamp() {
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"b.mp4"_s), 48) == makeIcon(48, qRgb(250, 120, 0), 7), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
        const struct { int w, h, stamp; } cases[] = {{46, 26, 16}, {96, 54, 24}, {250, 140, 48}};
        for(const auto& c : cases) {
            QImage frame(c.w, c.h, QImage::Format_ARGB32);
            frame.fill(qRgb(20, 40, 160));
            const QIcon stamped = ExplorerAppIcons::stampThumbnail(*infoOf(proxy, u"b.mp4"_s), frame);
            QVERIFY(!stamped.isNull());
            const int box = c.w + 10;
            QImage canvas(box, box, QImage::Format_ARGB32);
            canvas.fill(Qt::white);
            QPainter painter(&canvas);
            stamped.paint(&painter, QRect(0, 0, box, box));
            painter.end();
            const int x0 = (box - c.w) / 2, y0 = (box - c.h) / 2;
            QCOMPARE(canvas.pixel(x0 + 3, y0 + 3), qRgb(20, 40, 160));   // the frame is there
            // the stamp is a c.stamp square flush with the lower right corner of the frame; its fill (the player's icon is solid) sits 3 px inside
            const int sx = x0 + c.w - c.stamp, sy = y0 + c.h - c.stamp;
            QVERIFY2(canvas.pixel(sx + c.stamp / 2, sy + c.stamp / 2) == qRgb(250, 120, 0), qPrintable(u"stamp %1"_s.arg(c.stamp)));
            QCOMPARE(canvas.pixel(sx - 3, sy + c.stamp / 2), qRgb(20, 40, 160));   // left of the stamp: still the frame
            QCOMPARE(canvas.pixel(sx + c.stamp / 2, sy - 3), qRgb(20, 40, 160));
        }
        QImage frame(96, 54, QImage::Format_ARGB32);
        frame.fill(qRgb(20, 40, 160));
        QVERIFY(ExplorerAppIcons::stampThumbnail(*infoOf(proxy, u"c.png"_s), frame).isNull());    // a picture: its thumbnail stays clean
        QVERIFY(ExplorerAppIcons::stampThumbnail(*infoOf(proxy, u"a.txt"_s), frame).isNull());    // not a video
        QVERIFY(ExplorerAppIcons::stampThumbnail(*infoOf(proxy, u"d.zzz9"_s), frame).isNull());   // no application
    }

    // The thumbnails of the FILE DIALOG keep the stamp too (as the main window does, explorercontent.cpp): the frame of a video comes from the freedesktop
    // cache (planted here, so no decoder runs), the application's icon sits on its corner. A plain picture would lose the player's icon.
    void theFileDialogKeepsTheStampOnAVideoThumbnail() {
        const QString video = dir_ + u"/b.mp4"_s;
        QImage frame(128, 72, QImage::Format_ARGB32);
        frame.fill(qRgb(20, 40, 160));
        const QByteArray uri = QUrl::fromLocalFile(video).toEncoded();
        frame.setText(u"Thumb::MTime"_s, QString::number(QFileInfo(video).lastModified().toSecsSinceEpoch()));
        frame.setText(u"Thumb::URI"_s, QString::fromUtf8(uri));
        const QString name = QString::fromLatin1(QCryptographicHash::hash(uri, QCryptographicHash::Md5).toHex());
        for(const QString& size : {u"normal"_s, u"large"_s, u"x-large"_s}) {   // the folder depends on the device pixel ratio of the run
            QVERIFY(QDir().mkpath(g_root + u"/cache/thumbnails/"_s + size));
            QVERIFY(frame.save(g_root + u"/cache/thumbnails/"_s + size + u'/' + name + u".png"_s, "PNG"));
        }
        ExplorerFd::Environment env;
        env.homeDir = QDir::homePath();
        ExplorerFd::setEnvironment(env);
        ExplorerFd::setThumbnailsProvider([] { return true; });
        ExplorerFdParts parts;
        parts.resize(704, 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.viewMenu()->actions().value(1)->trigger();   // large icons: 96 px
        parts.setDirectory(dir_);
        QTRY_VERIFY_WITH_TIMEOUT(!parts.isLoading() && parts.itemCount() >= 5, 20000);
        QAbstractItemView* view = parts.view()->childView();
        int row = -1;
        for(int r = 0; r < view->model()->rowCount(); ++r) if(view->model()->index(r, 0).data(Qt::DisplayRole).toString() == u"b.mp4"_s) row = r;
        QVERIFY(row >= 0);
        QTRY_VERIFY_WITH_TIMEOUT(parts.thumbnailStatsForTests().loaded >= 1, 20000);   // the only file with a frame in the cache
        const QVariant decoration = view->model()->index(row, 0).data(Qt::DecorationRole);
        QVERIFY2(decoration.metaType() != QMetaType::fromType<QImage>(), "the frame is a plain picture: the application's stamp is gone");
        QVERIFY(!decoration.value<QIcon>().isNull());
        // pixels: the frame (blue) and the player's icon (orange) both inside the cell of the row. grab() is in DEVICE pixels and visualRect() in logical
        // ones: at DPR 2 the unscaled cell was a different part of the picture (frame pixels 0 although the thumbnail was there). The other files of the
        // folder are pictures too and load first, so the wait is for what is asserted (the frame on the screen), not for "one picture came back".
        const qreal dpr = view->viewport()->devicePixelRatioF();
        const auto count = [&] {
            const QImage shot = view->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
            const QRect logical = view->visualRect(view->model()->index(row, 0));
            const QRect cell(QPoint(qRound(logical.left() * dpr), qRound(logical.top() * dpr)), QSize(qRound(logical.width() * dpr), qRound(logical.height() * dpr)));
            int blue = 0, orange = 0;
            for(int y = qMax(0, cell.top()); y <= qMin(shot.height() - 1, cell.bottom()); ++y)
                for(int x = qMax(0, cell.left()); x <= qMin(shot.width() - 1, cell.right()); ++x) {
                    const QRgb c = shot.pixel(x, y);
                    if(qAbs(qRed(c) - 20) < 8 && qAbs(qGreen(c) - 40) < 8 && qAbs(qBlue(c) - 160) < 8) ++blue;
                    if(qAbs(qRed(c) - 250) < 8 && qAbs(qGreen(c) - 120) < 8 && qAbs(qBlue(c) - 0) < 8) ++orange;
                }
            return QPair<int, int>(blue, orange);
        };
        QTRY_VERIFY_WITH_TIMEOUT(count().first > 200 && count().second > 20, 20000);
        const auto [blue, orange] = count();
        QVERIFY2(blue > 200, qPrintable(u"frame pixels %1"_s.arg(blue)));
        QVERIFY2(orange > 20, qPrintable(u"stamp pixels %1"_s.arg(orange)));
    }

    // The details pane shows the same icon as the list.
    void theDetailsPaneUsesTheApplicationIconToo() {
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 7, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(px(decoration(proxy, u"a.txt"_s), 48) == makeIcon(48, fillOf(48), 3), 5000);
        Fm::FileInfoList selection;
        selection.push_back(infoOf(proxy, u"a.txt"_s));
        const auto content = ExplorerDetails::describe(selection, folder->path(), 7, QLocale::c());
        QCOMPARE(px(content.icon, 48), makeIcon(48, fillOf(48), 3));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir root;
    if(!root.isValid()) return 2;
    g_root = root.path();
    // The private desktop (before GLib or Qt read a single XDG variable).
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + g_root + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", (g_root + u"/home"_s).toUtf8());
    qputenv("XDG_CONFIG_HOME", (g_root + u"/config"_s).toUtf8());
    qputenv("XDG_DATA_HOME", (g_root + u"/data"_s).toUtf8());
    qputenv("XDG_DATA_DIRS", (g_root + u"/share"_s).toUtf8());
    qputenv("XDG_CONFIG_DIRS", (g_root + u"/xdgconfig"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (g_root + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (g_root + u"/state"_s).toUtf8());
    QDir().mkpath(g_root + u"/home"_s);
    QDir().mkpath(g_root + u"/config"_s);
    QDir().mkpath(g_root + u"/data"_s);
    QDir().mkpath(g_root + u"/share/applications"_s);
    QFile::link(u"/usr/share/mime"_s, g_root + u"/share/mime"_s);   // the MIME database: types need it
    writeFile(g_root + u"/share/applications/fake-notepad.desktop"_s, desktopFile(u"Fake Notepad"_s, u"fake-notepad"_s, {u"text/plain"_s, u"text/markdown"_s}).toUtf8());
    writeFile(g_root + u"/share/applications/fake-player.desktop"_s, desktopFile(u"Fake Player"_s, u"fake-player"_s, {u"video/mp4"_s, u"audio/mpeg"_s, u"text/plain"_s}).toUtf8());
    // an application whose Icon= is an absolute file, and the icons of the fake system theme (+ its parent theme)
    const QString abs = g_root + u"/share/pixmaps/fake-viewer-abs.png"_s;
    QDir().mkpath(g_root + u"/share/pixmaps"_s);
    makeIcon(48, qRgb(10, 20, 30), 5).save(abs);
    writeFile(g_root + u"/share/applications/fake-viewer.desktop"_s, desktopFile(u"Fake Viewer"_s, abs, {u"image/png"_s}).toUtf8());
    QString index = u"[Icon Theme]\nName=faketheme\nInherits=parenttheme\nDirectories="_s;
    QStringList dirs;
    for(const int s : kSizes) dirs << u"apps/%1"_s.arg(s);
    index += dirs.join(u',') + u'\n';
    for(const int s : kSizes) index += u"\n[apps/%1]\nSize=%1\nContext=Applications\nType=Fixed\n"_s.arg(s);
    writeFile(g_root + u"/share/icons/faketheme/index.theme"_s, index.toUtf8());
    for(const int s : kSizes) QDir().mkpath(g_root + u"/share/icons/faketheme/apps/%1"_s.arg(s));
    QDir().mkpath(g_root + u"/share/icons/parenttheme/apps/48"_s);
    for(const int s : kSizes) makeIcon(s, fillOf(s), 3).save(g_root + u"/share/icons/faketheme/apps/%1/fake-notepad.png"_s.arg(s));
    writeFile(g_root + u"/share/icons/parenttheme/index.theme"_s, "[Icon Theme]\nName=parenttheme\nDirectories=apps/48\n\n[apps/48]\nSize=48\nContext=Applications\nType=Fixed\n");
    makeIcon(48, qRgb(250, 120, 0), 7).save(g_root + u"/share/icons/parenttheme/apps/48/fake-player.png"_s);
    writeFile(g_root + u"/config/mimeapps.list"_s, mimeapps({u"text/plain=fake-notepad.desktop"_s, u"video/mp4=fake-player.desktop"_s, u"audio/mpeg=fake-player.desktop"_s, u"image/png=fake-viewer.desktop"_s,
                                                           u"inode/directory=fake-notepad.desktop"_s, u"application/x-shellscript=fake-notepad.desktop"_s, u"application/x-ms-shortcut=fake-notepad.desktop"_s}).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"app-icons-test"_s);
    Fm::FolderConfig::init((g_root + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    AppIconsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_appicons.moc"
