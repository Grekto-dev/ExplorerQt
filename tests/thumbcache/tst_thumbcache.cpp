// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// w78: deleting the freedesktop thumbnail cache (pcmanfm/explorerthumbcache.*) when the user unticks "Keep a cache of thumbnails". The cache folder
// is SHARED with other programs, so what must NOT be deleted matters as much as what is:
//   deletesOnlyThumbnailFiles   only regular <32 hex>.png in normal/large/x-large/xx-large and fail/explorerqt; every other byte of the tree stays
//   linksAreNeverFollowed       file / folder / hard links, a size folder or fail/ that is a link: the targets are not touched
//   refusesAThumbnailsLink      ~/.cache/thumbnails itself a link -> refused, nothing deleted
//   refusesOddRoots             relative, "/", "/thumbnails", not named thumbnails: refused
//   aFolderSwappedForALinkWhileSweeping   a size folder replaced by a link between the open and the unlink: the original is swept, the target is not
//   anotherFilesystemIsNotCrossed         (unshare -Urm) a size folder / a file mounted from another filesystem is left alone
//   fifosAreNotOpened           a FIFO named <hex>.png is ignored and never opened
//   anUnwritableFolderCountsErrors, ... the others keep being swept
//   theGuiThreadStaysFree       6000 files with a slow unlink: no gap > 500 ms in a 10 ms heartbeat, the GUI thread's CPU stays small, worker at nice 10
//   threadStartFailureRunsInline, noCallbackWithoutContext
#include <QtTest>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QSet>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>

#include "explorerthumbcache.h"

#include <fcntl.h>
#include <pthread.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <ctime>
#include <memory>

using namespace Qt::StringLiterals;
using namespace PCManFM;

namespace {

QString hexName(int i) {
    return QString::fromLatin1(QCryptographicHash::hash(QByteArray::number(i), QCryptographicHash::Md5).toHex()) + u".png"_s;
}

bool put(const QString& path, const QByteArray& data = QByteArray("png")) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write(data);
    return true;
}

// Everything under `dir` (without following links): "<type> <relative path> <content hash | link target>" lines.
QStringList snapshot(const QString& dir) {
    QStringList out;
    QDirIterator it(dir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    const QDir base(dir);
    while(it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString rel = base.relativeFilePath(fi.filePath());
        if(fi.isSymLink()) {
            out << u"L "_s + rel + u" -> "_s + fi.symLinkTarget();
        }
        else if(fi.isDir()) {
            out << u"D "_s + rel;
        }
        else if(fi.isFile()) {
            QFile f(fi.filePath());
            QByteArray h;
            if(f.open(QIODevice::ReadOnly)) h = QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1).toHex();
            out << u"F "_s + rel + u" "_s + QString::fromLatin1(h);
        }
        else {
            out << u"S "_s + rel;   // fifo, socket...
        }
    }
    out.sort();
    return out;
}

double threadCpuMs() {
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

struct Fixture {
    QTemporaryDir tmp{u"/dev/shm/w78tc-XXXXXX"_s};
    QString cache() const { return tmp.path() + u"/cache"_s; }
    QString root() const { return cache() + u"/thumbnails"_s; }
    QString outside() const { return tmp.path() + u"/outside"_s; }
    // `count` thumbnails in each of the four size folders and in fail/explorerqt
    void populate(int count = 5) {
        for(const char* d : {"normal", "large", "x-large", "xx-large", "fail/explorerqt"}) {
            for(int i = 0; i < count; ++i) QVERIFY(put(root() + u"/"_s + QString::fromLatin1(d) + u"/"_s + hexName(i)));
        }
    }
};

void restorePerms(const QString& path) {
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

} // namespace

class ThumbCacheTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void init() {
        ExplorerThumbCache::setBeforeUnlinkHookForTests({});
        ExplorerThumbCache::setAfterRootOpenHookForTests({});
    }

    void deletesOnlyThumbnailFiles() {
        Fixture f;
        QVERIFY(f.tmp.isValid());
        f.populate(7);
        // what lives next to / inside the cache and is NOT ours to delete
        QVERIFY(put(f.root() + u"/leiame.txt"_s));
        QVERIFY(put(f.root() + u"/outra-pasta/"_s + hexName(1)));
        QVERIFY(put(f.root() + u"/"_s + hexName(2)));                       // a thumbnail name in the root, not in a size folder
        QVERIFY(put(f.root() + u"/normal/foo.png"_s));
        QVERIFY(put(f.root() + u"/normal/"_s + hexName(3) + u".bak"_s));
        QVERIFY(put(f.root() + u"/normal/"_s + hexName(4).toUpper()));      // upper case: not a name the spec produces
        QVERIFY(put(f.root() + u"/normal/sub/"_s + hexName(5)));            // inside a subfolder: no recursion
        QVERIFY(put(f.root() + u"/large/.hidden.png"_s));
        QVERIFY(put(f.root() + u"/fail/gnome-thumbnail-factory/"_s + hexName(1)));   // other programs' markers
        QVERIFY(put(f.root() + u"/fail/blender/"_s + hexName(2)));
        QVERIFY(put(f.root() + u"/fail/"_s + hexName(3)));
        QVERIFY(put(f.root() + u"/fail/explorerqt/sub/"_s + hexName(1)));
        QVERIFY(put(f.root() + u"/fail/explorerqt/notes.txt"_s));
        QVERIFY(put(f.root() + u"/medium/"_s + hexName(1)));                // not a size folder of the spec
        QVERIFY(put(f.cache() + u"/explorerqt/menu-cache/"_s + hexName(1)));
        QVERIFY(put(f.cache() + u"/other-program/"_s + hexName(2)));
        const QStringList before = snapshot(f.cache());

        const auto r = ExplorerThumbCache::purge(f.root());
        QVERIFY2(!r.refused, qPrintable(r.error));
        QCOMPARE(r.deleted, 5 * 7);
        QCOMPARE(r.errors, 0);
        QVERIFY(r.ignored > 0);

        QStringList expected;
        for(const QString& line : before) {
            bool ours = false;
            for(const char* d : {"normal", "large", "x-large", "xx-large", "fail/explorerqt"}) {
                const QString prefix = u"F thumbnails/"_s + QString::fromLatin1(d) + u"/"_s;
                if(line.startsWith(prefix)) {
                    const QString rest = line.mid(prefix.size());
                    const QString name = rest.left(rest.indexOf(u' '));
                    static const QRegularExpression re(u"^[0-9a-f]{32}\\.png$"_s);
                    if(!name.contains(u'/') && re.match(name).hasMatch()) ours = true;
                }
            }
            if(!ours) expected << line;
        }
        QCOMPARE(snapshot(f.cache()), expected);
        // the size folders and the parent are still there
        for(const char* d : {"normal", "large", "x-large", "xx-large"}) QVERIFY(QFileInfo(f.root() + u"/"_s + QString::fromLatin1(d)).isDir());
        QVERIFY(QFileInfo(f.root()).isDir());
        // and a second purge finds nothing
        const auto again = ExplorerThumbCache::purge(f.root());
        QCOMPARE(again.deleted, 0);
    }

    void aMissingCacheIsNotAnError() {
        Fixture f;
        const auto r = ExplorerThumbCache::purge(f.root());
        QVERIFY(!r.refused);
        QCOMPARE(r.deleted, 0);
    }

    void linksAreNeverFollowed() {
        Fixture f;
        QVERIFY(f.tmp.isValid());
        QVERIFY(put(f.outside() + u"/target-file"_s, "keep me"));
        for(int i = 0; i < 4; ++i) QVERIFY(put(f.outside() + u"/dir/"_s + hexName(i)));
        QVERIFY(put(f.outside() + u"/large-dir/"_s + hexName(1)));
        QVERIFY(put(f.outside() + u"/fail-dir/explorerqt/"_s + hexName(1)));
        QVERIFY(put(f.outside() + u"/hard.png"_s, "hard"));
        QVERIFY(put(f.root() + u"/normal/"_s + hexName(9)));
        // a link named like a thumbnail -> a file elsewhere: the LINK is not ours (ignored), the target is untouched
        QVERIFY(QFile::link(f.outside() + u"/target-file"_s, f.root() + u"/normal/"_s + hexName(1)));
        // a link to a folder inside a size folder: not followed
        QVERIFY(QFile::link(f.outside() + u"/dir"_s, f.root() + u"/normal/sublink"_s));
        // a size folder that is a link
        QVERIFY(QFile::link(f.outside() + u"/large-dir"_s, f.root() + u"/large"_s));
        // fail/ that is a link
        QVERIFY(QFile::link(f.outside() + u"/fail-dir"_s, f.root() + u"/fail"_s));
        // a hard link: the name goes, the other name (and the bytes) stay
        QCOMPARE(::link(QFile::encodeName(f.outside() + u"/hard.png"_s).constData(), QFile::encodeName(f.root() + u"/normal/"_s + hexName(2)).constData()), 0);
        // x-large: a real folder holding a link to a folder
        QVERIFY(put(f.root() + u"/x-large/"_s + hexName(3)));
        const QStringList outsideBefore = snapshot(f.outside());

        const auto r = ExplorerThumbCache::purge(f.root());
        QVERIFY2(!r.refused, qPrintable(r.error));
        QCOMPARE(snapshot(f.outside()), outsideBefore);
        QVERIFY(QFileInfo(f.root() + u"/normal/"_s + hexName(1)).isSymLink());        // the link itself stayed (not ours)
        QVERIFY(QFileInfo(f.root() + u"/normal/sublink"_s).isSymLink());
        QVERIFY(QFileInfo(f.root() + u"/large"_s).isSymLink());
        QVERIFY(QFileInfo(f.root() + u"/fail"_s).isSymLink());
        QVERIFY(!QFileInfo::exists(f.root() + u"/normal/"_s + hexName(9)));           // the real ones went
        QVERIFY(!QFileInfo::exists(f.root() + u"/normal/"_s + hexName(2)));           // the hard link name went...
        QCOMPARE(QFile(f.outside() + u"/hard.png"_s).size(), qint64(4));              // ...and the other name kept the bytes
        QVERIFY(!QFileInfo::exists(f.root() + u"/x-large/"_s + hexName(3)));
    }

    void refusesAThumbnailsLink() {
        Fixture f;
        QVERIFY(f.tmp.isValid());
        for(const char* d : {"normal", "large"}) QVERIFY(put(f.outside() + u"/real/"_s + QString::fromLatin1(d) + u"/"_s + hexName(1)));
        QDir().mkpath(f.cache());
        QVERIFY(QFile::link(f.outside() + u"/real"_s, f.root()));
        const QStringList before = snapshot(f.outside());
        const auto r = ExplorerThumbCache::purge(f.root());
        QVERIFY(r.refused);
        QVERIFY(!r.error.isEmpty());
        QCOMPARE(r.deleted, 0);
        QCOMPARE(snapshot(f.outside()), before);
    }

    void refusesOddRoots() {
        Fixture f;
        QVERIFY(f.tmp.isValid());
        QVERIFY(put(f.cache() + u"/normal/"_s + hexName(1)));          // a size folder right under a folder that is NOT named thumbnails
        QVERIFY(put(f.tmp.path() + u"/normal/"_s + hexName(1)));
        const QStringList before = snapshot(f.tmp.path());
        const QStringList roots = {QString(), u"thumbnails"_s, u"relative/thumbnails"_s, u"/"_s, u"/thumbnails"_s, f.cache(), f.tmp.path(),
                                   f.cache() + u"/thumbnails-old"_s, QDir::homePath(), u"/dev/shm"_s};
        for(const QString& root : roots) {
            const auto r = ExplorerThumbCache::purge(root);
            QVERIFY2(r.refused, qPrintable(u"not refused: "_s + root));
            QCOMPARE(r.deleted, 0);
        }
        QCOMPARE(snapshot(f.tmp.path()), before);
        QCOMPARE(ExplorerThumbCache::defaultRoot().right(11), u"/thumbnails"_s);
    }

    void aFolderSwappedForALinkWhileSweeping() {
        // (a) between the unlink of the first file and the next, `normal` is renamed away and a link to a folder of the user's takes its name
        {
            Fixture f;
            QVERIFY(f.tmp.isValid());
            f.populate(6);
            for(int i = 0; i < 6; ++i) QVERIFY(put(f.outside() + u"/"_s + hexName(i)));
            const QStringList outsideBefore = snapshot(f.outside());
            std::atomic<int> calls{0};
            const QString root = f.root(), outside = f.outside();
            ExplorerThumbCache::setBeforeUnlinkHookForTests([&](const QString& dir, const QString&) {
                if(dir == u"normal"_s && calls.fetch_add(1) == 0) {
                    QVERIFY(QDir().rename(root + u"/normal"_s, root + u"/normal.moved"_s));
                    QVERIFY(QFile::link(outside, root + u"/normal"_s));
                }
            });
            const auto r = ExplorerThumbCache::purge(f.root());
            ExplorerThumbCache::setBeforeUnlinkHookForTests({});
            QVERIFY2(!r.refused, qPrintable(r.error));
            QCOMPARE(snapshot(f.outside()), outsideBefore);   // nothing outside was deleted
        }
        // (b) a size folder replaced by a link BEFORE it is opened: not followed
        {
            Fixture f;
            QVERIFY(f.tmp.isValid());
            f.populate(3);
            for(int i = 0; i < 3; ++i) QVERIFY(put(f.outside() + u"/"_s + hexName(i)));
            const QStringList outsideBefore = snapshot(f.outside());
            const QString root = f.root(), outside = f.outside();
            ExplorerThumbCache::setAfterRootOpenHookForTests([&] {
                QVERIFY(QDir().rename(root + u"/large"_s, root + u"/large.moved"_s));
                QVERIFY(QFile::link(outside, root + u"/large"_s));
            });
            const auto r = ExplorerThumbCache::purge(f.root());
            ExplorerThumbCache::setAfterRootOpenHookForTests({});
            QVERIFY2(!r.refused, qPrintable(r.error));
            QCOMPARE(snapshot(f.outside()), outsideBefore);
            QVERIFY(QFileInfo(f.root() + u"/large.moved/"_s + hexName(0)).exists());   // it was a link when looked at: left alone
        }
    }

    void anotherFilesystemIsNotCrossed() {
        QProcess probe;
        probe.start(u"unshare"_s, {u"-Urm"_s, u"true"_s});
        if(!probe.waitForFinished(5000) || probe.exitCode() != 0) QSKIP("unshare -Urm is not available here");
        // another filesystem than /dev/shm: TMPDIR (the scratch folder of the test session)
        QTemporaryDir other{QDir::tempPath() + u"/w78tc-other-XXXXXX"_s};   // TMPDIR of the test session: not /dev/shm
        if(!other.isValid()) QSKIP("no folder on another filesystem");
        struct stat a, b;
        QVERIFY(::stat("/dev/shm", &a) == 0 && ::stat(QFile::encodeName(other.path()).constData(), &b) == 0);
        if(a.st_dev == b.st_dev) QSKIP("scratch folder is on the same filesystem as /dev/shm");
        Fixture f;
        QVERIFY(f.tmp.isValid());
        f.populate(3);
        for(int i = 0; i < 3; ++i) QVERIFY(put(other.path() + u"/mounted-dir/"_s + hexName(i)));
        QVERIFY(put(other.path() + u"/mounted-file.png"_s, "mounted"));
        const QStringList otherBefore = snapshot(other.path());
        QProcess child;
        child.setProcessChannelMode(QProcess::MergedChannels);
        child.start(u"unshare"_s, {u"-Urm"_s, QCoreApplication::applicationFilePath(), u"--mount-child"_s, f.root(), other.path()});
        QVERIFY(child.waitForFinished(30000));
        const QString out = QString::fromUtf8(child.readAll());
        QVERIFY2(child.exitCode() == 0, qPrintable(out));
        QVERIFY2(out.contains(u"RESULT refused=0"_s), qPrintable(out));
        QCOMPARE(snapshot(other.path()), otherBefore);                                   // the mounted folder / file kept everything
        // the mount over `large` hid its three files; they were never deleted by this purge, and `normal` (same filesystem) was swept
        QVERIFY(!QFileInfo::exists(f.root() + u"/normal/"_s + hexName(1)));              // the others of `normal` (same filesystem) were swept
        QVERIFY(QFileInfo::exists(f.root() + u"/normal/"_s + hexName(0)));               // the one with a file of another filesystem mounted over it was skipped
        QVERIFY(QFileInfo::exists(f.root() + u"/large/"_s + hexName(0)));
        QVERIFY2(out.contains(u"MOUNTEDFILE kept"_s), qPrintable(out));
    }

    void fifosAreNotOpened() {
        Fixture f;
        QVERIFY(f.tmp.isValid());
        f.populate(2);
        const QString fifo = f.root() + u"/normal/"_s + hexName(77);
        QCOMPARE(::mkfifo(QFile::encodeName(fifo).constData(), 0600), 0);
        // a socket too
        // watchdog: if the purge opened the FIFO for reading it would block; opening the other end after 1.5 s frees it and the delay shows
        struct Dog { QByteArray path; } dog{QFile::encodeName(fifo)};
        pthread_t th;
        auto fn = [](void* p) -> void* {
            usleep(1500 * 1000);
            const int fd = open(static_cast<Dog*>(p)->path.constData(), O_WRONLY | O_NONBLOCK);
            if(fd >= 0) close(fd);
            return nullptr;
        };
        QCOMPARE(pthread_create(&th, nullptr, fn, &dog), 0);
        QElapsedTimer timer;
        timer.start();
        const auto r = ExplorerThumbCache::purge(f.root());
        const qint64 ms = timer.elapsed();
        pthread_join(th, nullptr);
        QVERIFY2(!r.refused, qPrintable(r.error));
        QVERIFY2(ms < 1000, qPrintable(u"the purge waited %1 ms on the FIFO"_s.arg(ms)));
        QVERIFY(QFileInfo(fifo).exists());
        QCOMPARE(r.deleted, 2 * 4 + 2);   // 4 size folders + fail/explorerqt hold 2 each... fail/explorerqt too
    }

    void anUnwritableFolderCountsErrorsAndTheRestIsSwept() {
        if(::geteuid() == 0) QSKIP("root ignores permissions");
        Fixture f;
        QVERIFY(f.tmp.isValid());
        f.populate(4);
        const QString locked = f.root() + u"/large"_s;
        QVERIFY(QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const auto r = ExplorerThumbCache::purge(f.root());
        restorePerms(locked);
        QVERIFY2(!r.refused, qPrintable(r.error));
        QCOMPARE(r.errors, 4);
        QCOMPARE(r.deleted, 4 * 4);
        QVERIFY(QFileInfo::exists(locked + u"/"_s + hexName(0)));
        QVERIFY(!QFileInfo::exists(f.root() + u"/xx-large/"_s + hexName(0)));
    }

    void theGuiThreadStaysFree() {
        Fixture f;
        QVERIFY(f.tmp.isValid());
        constexpr int kFiles = 6000;
        for(const char* d : {"normal", "large"}) {
            QDir().mkpath(f.root() + u"/"_s + QString::fromLatin1(d));
        }
        for(int i = 0; i < kFiles; ++i) {
            QFile file(f.root() + u"/normal/"_s + hexName(i));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        std::atomic<int> workerNice{-99};
        std::atomic<qint64> guiThread{0}, workerThread{0};
        const qint64 guiTid = syscall(SYS_gettid);
        guiThread = guiTid;
        // a slow unlink (200 us of sleep per file ~ a slow disk) must not be felt by the GUI thread
        ExplorerThumbCache::setBeforeUnlinkHookForTests([&](const QString&, const QString&) {
            if(workerNice.load() == -99) {
                workerNice = getpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)));
                workerThread = syscall(SYS_gettid);
            }
            usleep(200);
        });
        QObject ctx;
        bool done = false;
        ExplorerThumbCache::Result result;
        bool onGuiThread = false;
        QElapsedTimer beat;
        beat.start();
        qint64 maxGap = 0;
        QTimer heartbeat;
        heartbeat.setInterval(10);
        connect(&heartbeat, &QTimer::timeout, this, [&] { maxGap = qMax(maxGap, beat.restart()); });
        heartbeat.start();
        const double cpu0 = threadCpuMs();
        ExplorerThumbCache::purgeAsync(f.root(), &ctx, [&](const ExplorerThumbCache::Result& r) {
            done = true;
            result = r;
            onGuiThread = QThread::currentThread() == QCoreApplication::instance()->thread();
        });
        const double callCpu = threadCpuMs() - cpu0;
        QTRY_VERIFY_WITH_TIMEOUT(done, 60000);
        const double guiCpu = threadCpuMs() - cpu0;
        heartbeat.stop();
        ExplorerThumbCache::setBeforeUnlinkHookForTests({});
        QVERIFY(onGuiThread);
        QVERIFY(!result.refused);
        QCOMPARE(result.deleted, kFiles);
        QVERIFY(result.threaded);
        QCOMPARE(workerNice.load(), 10);
        QVERIFY(workerThread.load() != guiThread.load());
        qInfo("purge of %d files: purgeAsync() call %.2f ms of GUI CPU, whole wait %.1f ms of GUI CPU, max heartbeat gap %lld ms", kFiles, callCpu, guiCpu, maxGap);
        QVERIFY2(callCpu < 20.0, qPrintable(u"purgeAsync() itself took %1 ms of GUI CPU"_s.arg(callCpu)));
        QVERIFY2(maxGap < 500, qPrintable(u"the GUI thread was blocked for %1 ms"_s.arg(maxGap)));
        QVERIFY2(guiCpu < 150.0, qPrintable(u"the GUI thread used %1 ms of CPU while waiting"_s.arg(guiCpu)));
    }

    void threadStartFailureRunsInline() {
        Fixture f;
        QVERIFY(f.tmp.isValid());
        f.populate(3);
        QObject ctx;
        bool done = false;
        ExplorerThumbCache::Result result;
        rlimit old;
        QCOMPARE(getrlimit(RLIMIT_NPROC, &old), 0);
        rlimit tight = old;
        tight.rlim_cur = 1;
        QCOMPARE(setrlimit(RLIMIT_NPROC, &tight), 0);
        ExplorerThumbCache::purgeAsync(f.root(), &ctx, [&](const ExplorerThumbCache::Result& r) { done = true; result = r; });
        setrlimit(RLIMIT_NPROC, &old);
        QTRY_VERIFY_WITH_TIMEOUT(done, 10000);
        QVERIFY(!result.threaded);
        QCOMPARE(result.deleted, 5 * 3);
    }

    void noCallbackWithoutContext() {
        Fixture f;
        QVERIFY(f.tmp.isValid());
        f.populate(3);
        bool called = false;
        auto* ctx = new QObject;
        ExplorerThumbCache::setBeforeUnlinkHookForTests([&](const QString&, const QString&) { usleep(2000); });
        ExplorerThumbCache::purgeAsync(f.root(), ctx, [&](const ExplorerThumbCache::Result&) { called = true; });
        delete ctx;
        // the purge itself still runs to the end
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(f.root() + u"/xx-large/"_s + hexName(0)), 10000);
        ExplorerThumbCache::setBeforeUnlinkHookForTests({});
        QTest::qWait(100);
        QVERIFY(!called);
    }
};

// `unshare -Urm <self> --mount-child <root> <otherfs>`: mounts a folder and a file of ANOTHER filesystem over a size folder and over a thumbnail
// name, then purges. Prints the result for the parent.
static int mountChild(const QString& root, const QString& other) {
    const QByteArray large = QFile::encodeName(root + u"/large"_s), mf = QFile::encodeName(root + u"/normal/"_s + hexName(0));
    const QByteArray dir = QFile::encodeName(other + u"/mounted-dir"_s), file = QFile::encodeName(other + u"/mounted-file.png"_s);
    if(::mount(dir.constData(), large.constData(), nullptr, MS_BIND, nullptr) != 0) { printf("mount dir failed: %s\n", strerror(errno)); return 2; }
    if(::mount(file.constData(), mf.constData(), nullptr, MS_BIND, nullptr) != 0) { printf("mount file failed: %s\n", strerror(errno)); return 2; }
    const auto r = ExplorerThumbCache::purge(root);
    printf("RESULT refused=%d deleted=%d ignored=%d errors=%d\n", r.refused, r.deleted, r.ignored, r.errors);
    QFile still(QFile::decodeName(file));
    printf("%s\n", still.exists() && still.size() == 7 ? "MOUNTEDFILE kept" : "MOUNTEDFILE LOST");
    return 0;
}

int main(int argc, char** argv) {
    if(argc == 4 && QByteArray(argv[1]) == "--mount-child") {
        return mountChild(QFile::decodeName(argv[2]), QFile::decodeName(argv[3]));
    }
    QCoreApplication app(argc, argv);
    ThumbCacheTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_thumbcache.moc"
