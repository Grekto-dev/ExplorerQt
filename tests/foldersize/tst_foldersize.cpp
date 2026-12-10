// SPDX-License-Identifier: GPL-2.0-or-later
// p11: folder size of the item tip (pcmanfm/explorerfoldersize.*), tested without widgets.
#include "explorerfoldersize.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>

using namespace PCManFM;

namespace {
bool writeBytes(const QByteArray& path, qint64 size) {
    const int fd = ::open(path.constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if(fd < 0) return false;
    QByteArray data(int(size), 'x');
    const bool ok = size == 0 || ::write(fd, data.constData(), size_t(size)) == ssize_t(size);
    ::close(fd);
    return ok;
}
bool sparse(const QByteArray& path, qint64 size) {
    const int fd = ::open(path.constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if(fd < 0) return false;
    const bool ok = ::ftruncate(fd, size) == 0;
    ::close(fd);
    return ok;
}
qint64 threadCpuNs() {
    timespec ts{};
    ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return qint64(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}
qint64 nowNs() {
    timespec ts{};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return qint64(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}
QByteArray taskFile(long tid, const char* name) {
    QFile f(QStringLiteral("/proc/self/task/%1/%2").arg(tid).arg(QLatin1String(name)));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
quint64 voluntarySwitches(long tid) {
    for(const QByteArray& l : taskFile(tid, "status").split('\n'))
        if(l.startsWith("voluntary_ctxt_switches:")) return l.mid(24).trimmed().toULongLong();
    return 0;
}
bool waitDone(quint64 ticket, int ms = 20000) {
    QElapsedTimer t;
    t.start();
    while(t.elapsed() < ms) {
        const auto k = ExplorerFolderSize::status(ticket).kind;
        if(k == ExplorerFolderSizeStatus::Done || k == ExplorerFolderSizeStatus::NotComputed) return true;
        QThread::msleep(5);
    }
    return false;
}
bool waitIdle(int ms = 5000) {
    QElapsedTimer t;
    t.start();
    while(t.elapsed() < ms) {
        if(ExplorerFolderSize::workerIdleForTests()) return true;
        QThread::msleep(2);
    }
    return false;
}
}

class TstFolderSize : public QObject {
    Q_OBJECT
    QTemporaryDir big_{QDir::tempPath() + QStringLiteral("/fs200k-XXXXXX")};
    static constexpr int kBigDirs = 200, kBigFilesPerDir = 1000;   // 200 000 files of 1 byte

    QByteArray bigPath() const { return QFile::encodeName(big_.path()); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(big_.isValid());
        QElapsedTimer t;
        t.start();
        for(int d = 0; d < kBigDirs; ++d) {
            const QByteArray dir = bigPath() + "/d" + QByteArray::number(d);
            QVERIFY(::mkdir(dir.constData(), 0755) == 0);
            for(int f = 0; f < kBigFilesPerDir; ++f) {
                const QByteArray file = dir + "/f" + QByteArray::number(f);
                const int fd = ::open(file.constData(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
                QVERIFY(fd >= 0);
                QVERIFY(::ftruncate(fd, 1) == 0);
                ::close(fd);
            }
        }
        qInfo("200 000-file fixture made in %lld ms", t.elapsed());
    }

    // ---- where a folder lives ------------------------------------------------------------------------------------------------------
    void kindByMagicAndMountTable() {
        QCOMPARE(explorerFsKindOfMagic(0xFF534D42), ExplorerFsKind::Remote);   // CIFS
        QCOMPARE(explorerFsKindOfMagic(0xFE534D42), ExplorerFsKind::Remote);   // SMB2
        QCOMPARE(explorerFsKindOfMagic(0x6969), ExplorerFsKind::Remote);       // NFS
        QCOMPARE(explorerFsKindOfMagic(0x65735546, "fuse.rclone"), ExplorerFsKind::Remote);
        QCOMPARE(explorerFsKindOfMagic(0x65735546, "fuse.sshfs"), ExplorerFsKind::Remote);
        QCOMPARE(explorerFsKindOfMagic(0x65735546, "fuseblk"), ExplorerFsKind::Local);   // ntfs-3g on a local disk
        QCOMPARE(explorerFsKindOfMagic(0x9FA0), ExplorerFsKind::Pseudo);       // proc
        QCOMPARE(explorerFsKindOfMagic(0xEF53), ExplorerFsKind::Local);        // ext4
        QCOMPARE(explorerFsKindOfMagic(0x01021994), ExplorerFsKind::Local);    // tmpfs
        const QByteArray table =
            "25 1 252:1 / / rw,relatime shared:1 - ext4 /dev/mapper/vg-root rw\n"
            "26 25 0:5 / /proc rw shared:2 - proc proc rw\n"
            "90 25 0:60 / /mnt/compartilhado-pedro rw,relatime shared:50 - cifs //100.64.0.2/pedro rw\n"
            "91 25 0:61 / /mnt/google-drive rw,nosuid shared:51 - fuse.rclone gdrive: rw\n"
            "92 25 8:33 / /media/pedro/Disco\\040USB rw shared:52 - fuseblk /dev/sdc1 rw\n"
            "93 25 0:62 / /run/user/1000/gvfs rw shared:53 - fuse.gvfsd-fuse gvfsd-fuse rw\n";
        QCOMPARE(explorerFsKindOfPath("/mnt/compartilhado-pedro/Documentos", table), ExplorerFsKind::Remote);
        QCOMPARE(explorerFsKindOfPath("/mnt/compartilhado-pedro", table), ExplorerFsKind::Remote);
        QCOMPARE(explorerFsKindOfPath("/mnt/compartilhado-pedrox", table), ExplorerFsKind::Local);   // a sibling whose name only starts alike
        QCOMPARE(explorerFsKindOfPath("/mnt/google-drive/Fotos", table), ExplorerFsKind::Remote);
        QCOMPARE(explorerFsKindOfPath("/run/user/1000/gvfs/sftp:host=x/home", table), ExplorerFsKind::Remote);
        QCOMPARE(explorerFsKindOfPath("/media/pedro/Disco USB/fotos", table), ExplorerFsKind::Local);
        QCOMPARE(explorerFsKindOfPath("/proc/1", table), ExplorerFsKind::Pseudo);
        QCOMPARE(explorerFsKindOfPath("/home/pedro", table), ExplorerFsKind::Local);
        QCOMPARE(explorerFsKindOfPath("/", table), ExplorerFsKind::Local);
        // this machine's own table (a string lookup: the shares are never touched)
        QFile mi(QStringLiteral("/proc/self/mountinfo"));
        QVERIFY(mi.open(QIODevice::ReadOnly));
        const QByteArray real = mi.readAll();
        for(const char* share : {"/mnt/compartilhado-pedro", "/mnt/google-drive"})
            if(real.contains(QByteArray(" ") + share + " ")) QCOMPARE(explorerFsKindOfPath(QByteArray(share) + "/x", real), ExplorerFsKind::Remote);
    }

    // ---- the walk ------------------------------------------------------------------------------------------------------------------
    void walkAddsTheTreeUpWithoutFollowingLinks() {
        QTemporaryDir outside, dir;
        QVERIFY(outside.isValid() && dir.isValid());
        const QByteArray o = QFile::encodeName(outside.path()), r = QFile::encodeName(dir.path());
        QVERIFY(writeBytes(o + "/far.bin", 50000));                                  // only reachable through a link
        QVERIFY(writeBytes(r + "/a.bin", 100));
        QVERIFY(::mkdir((r + "/sub").constData(), 0755) == 0 && ::mkdir((r + "/sub/deep").constData(), 0755) == 0);
        QVERIFY(writeBytes(r + "/sub/b.bin", 2000));
        QVERIFY(writeBytes(r + "/sub/deep/c.bin", 30));
        QVERIFY(writeBytes(r + "/.oculto", 5));                                      // hidden files count
        QVERIFY(writeBytes(r + "/h1", 1000));
        QVERIFY(::link((r + "/h1").constData(), (r + "/sub/h2").constData()) == 0);   // hard link: counted once
        QVERIFY(sparse(r + "/esparso.img", 1LL << 30));                               // apparent size 1 GiB, ~0 blocks
        QVERIFY(writeBytes(r + "/bad\xff\xfe.bin", 300));                             // not UTF-8
        QVERIFY(::symlink((r + "/a.bin").constData(), (r + "/link-to-file").constData()) == 0);
        QVERIFY(::symlink(o.constData(), (r + "/link-outside").constData()) == 0);
        QVERIFY(::symlink(".", (r + "/sub/loop").constData()) == 0);                  // a loop
        QVERIFY(::symlink("..", (r + "/sub/deep/up").constData()) == 0);
        QVERIFY(::mkfifo((r + "/pipe").constData(), 0644) == 0);                      // never opened
        // deeper than the walk keeps open (128): the bottom is still counted
        QByteArray deep = r + "/sub";
        for(int i = 0; i < 140; ++i) { deep += "/n"; QVERIFY(::mkdir(deep.constData(), 0755) == 0); }
        QVERIFY(writeBytes(deep + "/fundo.bin", 7));
        ExplorerFolderSizeProgress p;
        QCOMPARE(explorerFolderSizeWalk(r, p), ExplorerFolderSizeOutcome::Complete);
        const quint64 want = 100 + 2000 + 30 + 5 + 1000 + (1ULL << 30) + 300 + 7;
        QCOMPARE(p.bytes.load(), want);
        QCOMPARE(p.folders.load(), quint64(2 + 140));                                 // sub, deep, the 140 n's
        QCOMPARE(p.files.load(), quint64(14));   // 7 regular files + h2 + 4 links + the FIFO + fundo.bin: links and FIFOs are items without bytes
        QCOMPARE(p.unreadable.load(), quint64(0));
        ::unlink((r + "/bad\xff\xfe.bin").constData());   // QDir cannot name it: QTemporaryDir would leave it behind
    }

    void unreadableFolderIsSkippedAndCounted() {
        if(::geteuid() == 0) QSKIP("root reads everything");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QByteArray r = QFile::encodeName(dir.path());
        QVERIFY(writeBytes(r + "/livre.bin", 10));
        QVERIFY(::mkdir((r + "/trancada").constData(), 0755) == 0);
        QVERIFY(writeBytes(r + "/trancada/segredo.bin", 7777));
        QVERIFY(::chmod((r + "/trancada").constData(), 0) == 0);
        ExplorerFolderSizeProgress p;
        const auto out = explorerFolderSizeWalk(r, p);
        ::chmod((r + "/trancada").constData(), 0755);
        QCOMPARE(out, ExplorerFolderSizeOutcome::Complete);   // what can be read is added up; the walk does not stop
        QCOMPARE(p.bytes.load(), quint64(10));
        QCOMPARE(p.unreadable.load(), quint64(1));
    }

    void anotherFileSystemIsNotEntered() {
        // /dev (devtmpfs) holds /dev/shm (tmpfs) and /dev/pts (devpts): the walk of /dev must not count a huge file put in /dev/shm
        struct stat a {}, b {};
        if(::stat("/dev", &a) != 0 || ::stat("/dev/shm", &b) != 0 || a.st_dev == b.st_dev) QSKIP("/dev/shm is not another file system here");
        QTemporaryDir shm(QStringLiteral("/dev/shm/p11fs-XXXXXX"));
        QVERIFY(shm.isValid());
        const QByteArray huge = QFile::encodeName(shm.path()) + "/enorme.img";
        QVERIFY(sparse(huge, 100LL << 30));   // 100 GiB apparent, no memory used
        ExplorerFolderSizeProgress p;
        QCOMPARE(explorerFolderSizeWalk("/dev", p), ExplorerFolderSizeOutcome::Complete);
        QVERIFY2(p.bytes.load() < (100ULL << 30), QByteArray::number(p.bytes.load()).constData());
        QVERIFY(p.otherDevice.load() >= 1);
        // the same tmpfs walked as the hovered folder IS counted (control)
        ExplorerFolderSizeProgress q;
        QCOMPARE(explorerFolderSizeWalk(QFile::encodeName(shm.path()), q), ExplorerFolderSizeOutcome::Complete);
        QCOMPARE(q.bytes.load(), 100ULL << 30);
        QFile::remove(QFile::decodeName(huge));
    }

    void pseudoFileSystemIsNotWalked() {
        ExplorerFolderSizeProgress p;
        QCOMPARE(explorerFolderSizeWalk("/proc", p), ExplorerFolderSizeOutcome::Pseudo);
        QCOMPARE(p.files.load() + p.folders.load(), quint64(0));
    }

    void fuseServerIsNotWalked() {
        // a FUSE file system served by tests/live/fuse_ns.py inside `unshare -Urm` (no root): the walk run there says Remote and reads nothing
        if(QStandardPaths::findExecutable(QStringLiteral("unshare")).isEmpty() || !QFile::exists(QStringLiteral("/dev/fuse"))) QSKIP("no unshare or /dev/fuse");
        if(QProcess::execute(QStringLiteral("unshare"), {QStringLiteral("-Urm"), QStringLiteral("true")}) != 0) QSKIP("user namespaces are not allowed here");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("src/pasta"))));
        QVERIFY(writeBytes(QFile::encodeName(dir.filePath(QStringLiteral("src/pasta/dado.bin"))), 5000));
        QProcess pr;
        pr.start(QStringLiteral("unshare"), {QStringLiteral("-Urm"), QStringLiteral("/usr/bin/python3"), QStringLiteral(FUSE_NS_PY), dir.filePath(QStringLiteral("mnt")),
                                             dir.filePath(QStringLiteral("src")), QCoreApplication::applicationFilePath(), QStringLiteral("--walk"), dir.filePath(QStringLiteral("mnt"))});
        QVERIFY(pr.waitForFinished(60000));
        const QByteArray out = pr.readAllStandardOutput();
        qInfo("%s%s", out.constData(), pr.readAllStandardError().constData());
        if(out.contains("NOT-MOUNTED")) QSKIP("the FUSE server did not come up");
        QVERIFY2(out.contains("listing=1"), out.constData());   // control: the mount is real and readable
        QVERIFY2(out.contains("outcome=Remote kind=Remote bytes=0 items=0"), out.constData());
        // control: the same folder walked directly
        ExplorerFolderSizeProgress p;
        QCOMPARE(explorerFolderSizeWalk(QFile::encodeName(dir.filePath(QStringLiteral("src"))), p), ExplorerFolderSizeOutcome::Complete);
        QCOMPARE(p.bytes.load(), quint64(5000));
    }

    void twoHundredThousandFilesCostAndCancel() {
        ExplorerFolderSizeProgress p;
        const qint64 cpu0 = threadCpuNs();
        QElapsedTimer wall;
        wall.start();
        QCOMPARE(explorerFolderSizeWalk(bigPath(), p), ExplorerFolderSizeOutcome::Complete);
        const qint64 cpuMs = (threadCpuNs() - cpu0) / 1000000;
        qInfo("200 000 files: %lld ms thread CPU, %lld ms wall (warm cache)", cpuMs, wall.elapsed());
        QCOMPARE(p.files.load(), quint64(kBigDirs * kBigFilesPerDir));
        QCOMPARE(p.bytes.load(), quint64(kBigDirs * kBigFilesPerDir));
        QVERIFY2(cpuMs < 10000, "200 000 entries must not cost seconds of CPU per thousand");
        // cancel from another thread while it runs: it returns within 50 ms
        for(int attempt = 0; attempt < 3; ++attempt) {
            ExplorerFolderSizeProgress q;
            std::atomic<qint64> returnedAt{0};
            ExplorerFolderSizeOutcome out = ExplorerFolderSizeOutcome::Complete;
            std::thread th([&] { out = explorerFolderSizeWalk(bigPath(), q); returnedAt = nowNs(); });
            while(q.files.load() < 20000 && returnedAt.load() == 0) QThread::usleep(200);
            const qint64 t0 = nowNs();
            q.cancel = true;
            th.join();
            if(out != ExplorerFolderSizeOutcome::Cancelled) continue;   // finished before the cancel (a very fast machine): try again
            const qint64 latencyUs = (returnedAt.load() - t0) / 1000;
            qInfo("cancel -> walk returned in %lld us (after %llu entries)", latencyUs, q.files.load());
            QVERIFY2(latencyUs <= 50000, QByteArray::number(latencyUs).constData());
            return;
        }
        QSKIP("the walk always finished before it could be cancelled");
    }

    // ---- the service ---------------------------------------------------------------------------------------------------------------
    void serviceRunsOneLowPriorityWorkerThatSleepsAtRest() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(writeBytes(QFile::encodeName(dir.filePath(QStringLiteral("x.bin"))), 123));
        const quint64 t = ExplorerFolderSize::request(QFile::encodeName(dir.path()));
        QVERIFY(waitDone(t));
        const auto s = ExplorerFolderSize::status(t);
        QCOMPARE(int(s.kind), int(ExplorerFolderSizeStatus::Done));
        QCOMPARE(s.bytes, quint64(123));
        QVERIFY(waitIdle());
        const long tid = ExplorerFolderSize::workerTidForTests();
        QVERIFY(tid > 0 && tid != long(::syscall(SYS_gettid)));
        // nice 19: field 19 of /proc/<tid>/stat (after the ")" of the name)
        const QByteArray stat = taskFile(tid, "stat");
        const QList<QByteArray> f = stat.mid(stat.lastIndexOf(')') + 2).split(' ');
        QCOMPARE(f.at(16).toInt(), 19);
        const long prio = ::syscall(SYS_ioprio_get, 1, int(tid));
        QCOMPARE(int(prio >> 13), 3);   // IOPRIO_CLASS_IDLE
        // at rest it sleeps on a wait condition: no wakeup in a whole second
        const quint64 v0 = voluntarySwitches(tid);
        QThread::msleep(1000);
        QCOMPARE(voluntarySwitches(tid), v0);
        QCOMPARE(f.at(0), QByteArray("S"));
        // more requests: still the same single thread
        for(int i = 0; i < 5; ++i) QVERIFY(waitDone(ExplorerFolderSize::request(QFile::encodeName(dir.path()))));
        QCOMPARE(ExplorerFolderSize::threadsStartedForTests(), 1);
    }

    void serviceCancelStopsTheWalkWithin50ms() {
        ExplorerFolderSize::clearCacheForTests();
        const quint64 t = ExplorerFolderSize::request(bigPath());
        QElapsedTimer w;
        w.start();
        while(ExplorerFolderSize::status(t).files < 10000 && w.elapsed() < 20000) QThread::usleep(500);
        QVERIFY(ExplorerFolderSize::status(t).kind == ExplorerFolderSizeStatus::Walking);
        QVERIFY(ExplorerFolderSize::status(t).walking);
        ExplorerFolderSize::cancel(t);
        QVERIFY(waitIdle());
        const qint64 ns = ExplorerFolderSize::lastCancelLatencyNsForTests();
        qInfo("service cancel latency %lld us", ns / 1000);
        QVERIFY(ns >= 0 && ns <= 50LL * 1000 * 1000);
        // a new request replaces the running one: the old walk stops, the new one finishes
        const quint64 a = ExplorerFolderSize::request(bigPath());
        while(ExplorerFolderSize::status(a).files < 10000 && w.elapsed() < 40000) QThread::usleep(500);
        QTemporaryDir small;
        QVERIFY(small.isValid());
        const qint64 before = ExplorerFolderSize::lastCancelLatencyNsForTests();
        const quint64 b = ExplorerFolderSize::request(QFile::encodeName(small.path()));
        QCOMPARE(int(ExplorerFolderSize::status(a).kind), int(ExplorerFolderSizeStatus::None));   // the old ticket is gone
        QVERIFY(waitDone(b));
        QVERIFY(ExplorerFolderSize::lastCancelLatencyNsForTests() != before);
        QVERIFY(ExplorerFolderSize::lastCancelLatencyNsForTests() <= 50LL * 1000 * 1000);
        QCOMPARE(ExplorerFolderSize::threadsStartedForTests(), 1);
    }

    void serviceCacheAnswersAtOnceAndRevalidates() {
        ExplorerFolderSize::clearCacheForTests();
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QByteArray r = QFile::encodeName(dir.path());
        QVERIFY(::mkdir((r + "/sub").constData(), 0755) == 0);
        QVERIFY(writeBytes(r + "/sub/a.bin", 1000));
        const quint64 walks0 = ExplorerFolderSize::walksStartedForTests();
        quint64 t = ExplorerFolderSize::request(r);
        QVERIFY(!ExplorerFolderSize::status(t).haveCached);
        QVERIFY(waitDone(t));
        QCOMPARE(ExplorerFolderSize::walksStartedForTests(), walks0 + 1);
        // again: the total is there at once and nothing is walked (the folder did not change, the total is young)
        t = ExplorerFolderSize::request(r);
        QVERIFY(ExplorerFolderSize::status(t).haveCached);
        QCOMPARE(ExplorerFolderSize::status(t).cachedBytes, quint64(1000));
        QVERIFY(waitDone(t));
        QCOMPARE(ExplorerFolderSize::status(t).bytes, quint64(1000));
        QCOMPARE(ExplorerFolderSize::walksStartedForTests(), walks0 + 1);
        // the folder itself changed (an entry added): recounted
        QVERIFY(writeBytes(r + "/b.bin", 24));
        t = ExplorerFolderSize::request(r);
        QVERIFY(waitDone(t));
        QCOMPARE(ExplorerFolderSize::walksStartedForTests(), walks0 + 2);
        QCOMPARE(ExplorerFolderSize::status(t).bytes, quint64(1024));
    }

    void remoteByMountTableIsNeverQueued() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QByteArray r = QFile::encodeName(dir.path());
        ExplorerFolderSize::setMountInfoForTests("25 1 252:1 / / rw - ext4 /dev/root rw\n90 25 0:60 / " + r + " rw - cifs //srv/share rw\n");
        const quint64 walks0 = ExplorerFolderSize::walksStartedForTests();
        const quint64 t = ExplorerFolderSize::request(r);
        ExplorerFolderSize::setMountInfoForTests(QByteArray());
        QCOMPARE(int(ExplorerFolderSize::status(t).kind), int(ExplorerFolderSizeStatus::NotComputed));   // decided at once, on the caller's side
        QVERIFY(waitIdle());
        QCOMPARE(ExplorerFolderSize::walksStartedForTests(), walks0);
        QCOMPARE(int(ExplorerFolderSize::status(ExplorerFolderSize::request("trash:///")).kind), int(ExplorerFolderSizeStatus::NotComputed));
    }
};

int main(int argc, char** argv) {
    if(argc >= 3 && std::strcmp(argv[1], "--walk") == 0) {   // run inside the FUSE namespace by fuseServerIsNotWalked
        QFile mi(QStringLiteral("/proc/self/mountinfo"));
        const QByteArray table = mi.open(QIODevice::ReadOnly) ? mi.readAll() : QByteArray();
        if(!table.contains(QByteArray(" ") + argv[2] + " ")) { std::printf("NOT-MOUNTED\n"); return 0; }
        const bool listing = QDir(QString::fromLocal8Bit(argv[2])).entryList(QDir::NoDotAndDotDot | QDir::AllEntries).contains(QStringLiteral("pasta"));
        ExplorerFolderSizeProgress p;
        const auto out = explorerFolderSizeWalk(argv[2], p);
        const auto kind = explorerFsKindOfPath(argv[2], table);
        static const char* const outs[] = {"Complete", "Cancelled", "NotAFolder", "Remote", "Pseudo"};
        static const char* const kinds[] = {"Local", "Remote", "Pseudo"};
        std::printf("listing=%d outcome=%s kind=%s bytes=%llu items=%llu\n", int(listing), outs[int(out)], kinds[int(kind)], p.bytes.load(),
                    p.files.load() + p.folders.load());
        return 0;
    }
    QCoreApplication app(argc, argv);
    TstFolderSize t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_foldersize.moc"
