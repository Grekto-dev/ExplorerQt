// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// Copy of ONE big file on the SAME filesystem (patches/libfm-qt/0008-copy-in-blocks.patch, docs/fidelity/copy-progress-same-filesystem.md).
// GIO 2.80 copies such a file with a single copy_file_range(2) and one progress callback at the very end: Fm::FileTransferJob::progress()
// stayed at 0 % until the file was done, and Pause / Cancel acted only after it. The job now copies in blocks: progress per block, pause and cancel
// between blocks, a cancelled copy removes its partial file. Everything else a copy did (content, mode, times, xattrs, links, overwrite through
// the `.fm-xxxxxxxx.partial` sibling of patch 0003, other filesystems) must stay exactly as it was: the same slots run against the library WITHOUT
// the patch (RED = the "midFile" slots only).
//
// Disk use: at most ~800 MiB inside a QTemporaryDir of TMPDIR (deleted at the end); a filesystem that reflinks (btrfs/xfs: instant copy) skips
// the mid-file slots, which need a copy that takes time.
#include <QtTest>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QTemporaryDir>
#include <atomic>
#include <csignal>
#include <fcntl.h>
#include <glib.h>
#include <gio/gio.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <linux/fs.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/filetransferjob.h>

using namespace Qt::StringLiterals;

namespace {

Fm::FilePath P(const QString& path) {
    return Fm::FilePath::fromLocalPath(path.toUtf8().constData());
}

// deterministic, incompressible content (xorshift64*), so a wrong offset or a repeated block cannot go unnoticed
bool makeFile(const QString& path, qint64 size, quint64 seed, mode_t mode = 0644) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    QByteArray buf(1 << 20, 0);
    quint64 x = seed * 0x9E3779B97F4A7C15ull + 1;
    for(qint64 done = 0; done < size;) {
        const qint64 n = qMin<qint64>(buf.size(), size - done);
        quint64* w = reinterpret_cast<quint64*>(buf.data());
        for(qint64 i = 0; i < n / 8 + 1 && i < buf.size() / 8; ++i) {
            x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
            w[i] = x * 0x2545F4914F6CDD1Dull;
        }
        if(f.write(buf.constData(), n) != n) return false;
        done += n;
    }
    f.close();
    return ::chmod(QFile::encodeName(path).constData(), mode) == 0;
}

QByteArray sha256(const QString& path) {
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) return "<unreadable>";
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(&f);
    return h.result().toHex();
}

struct Stat {
    bool ok = false;
    struct stat st{};
};
Stat statOf(const QString& path, bool follow = false) {
    Stat s;
    s.ok = (follow ? ::stat : ::lstat)(QFile::encodeName(path).constData(), &s.st) == 0;
    return s;
}

// xattr name -> value of a path (user.* only: what an unprivileged copy can carry)
QMap<QByteArray, QByteArray> xattrsOf(const QString& path) {
    QMap<QByteArray, QByteArray> out;
    const QByteArray p = QFile::encodeName(path);
    const ssize_t len = ::llistxattr(p.constData(), nullptr, 0);
    if(len <= 0) return out;
    QByteArray names(len, 0);
    if(::llistxattr(p.constData(), names.data(), size_t(len)) != len) return out;
    for(const QByteArray& n : names.split('\0')) {
        if(n.isEmpty() || !n.startsWith("user.")) continue;
        QByteArray v(4096, 0);
        const ssize_t vl = ::lgetxattr(p.constData(), n.constData(), v.data(), size_t(v.size()));
        out.insert(n, vl >= 0 ? v.left(vl) : QByteArray("<err>"));
    }
    return out;
}

// What the transfer job runs: a plain copy of `src` into the folder `destDir` (like paste does)
struct Run {
    std::unique_ptr<Fm::FileTransferJob> job;
    std::atomic<int> errors{0};
    std::atomic<int> asks{0};
    QStringList messages;
    QMutex mutex;
    bool finished = false;
    Fm::FileOperationJob::FileExistsAction answer = Fm::FileOperationJob::CANCEL;
    // the pool thread still runs the tail of Job::run() after `finished`: never free the job under it
    ~Run() { QThreadPool::globalInstance()->waitForDone(); }
};

std::unique_ptr<Run> startRun(const QStringList& srcs, const QString& destDir, bool async,
                              Fm::FileOperationJob::FileExistsAction answer = Fm::FileOperationJob::CANCEL) {
    auto r = std::make_unique<Run>();
    Fm::FilePathList list;
    for(const QString& s : srcs) list.push_back(P(s));
    r->job.reset(new Fm::FileTransferJob(list, P(destDir), Fm::FileTransferJob::Mode::COPY));
    r->job->setAutoDelete(false);
    r->answer = answer;
    Run* raw = r.get();
    QObject::connect(r->job.get(), &Fm::Job::error, r->job.get(),
                     [raw](const Fm::GErrorPtr& err, Fm::Job::ErrorSeverity severity, Fm::Job::ErrorAction& response) {
                         if(severity >= Fm::Job::ErrorSeverity::MODERATE) {
                             ++raw->errors;
                             QMutexLocker lock(&raw->mutex);
                             raw->messages << err.message();
                         }
                         response = Fm::Job::ErrorAction::CONTINUE;
                     }, Qt::DirectConnection);
    QObject::connect(r->job.get(), &Fm::FileOperationJob::fileExists, r->job.get(),
                     [raw](const Fm::FileInfo&, const Fm::FileInfo&, Fm::FileOperationJob::FileExistsAction& response, Fm::FilePath&) {
                         ++raw->asks;
                         response = raw->answer;
                     }, Qt::DirectConnection);
    QObject::connect(r->job.get(), &Fm::Job::finished, r->job.get(), [raw] {
        QMutexLocker lock(&raw->mutex);
        raw->finished = true;
    }, Qt::DirectConnection);
    if(async) r->job->runAsync(); else r->job->run();
    return r;
}
bool isFinished(Run& r) {
    QMutexLocker lock(&r.mutex);
    return r.finished;
}
bool waitFinished(Run& r, int ms = 60000) {
    QElapsedTimer t; t.start();
    while(!isFinished(r) && t.elapsed() < ms) QTest::qWait(1);
    return isFinished(r);
}

// the whole content of a folder, recursively, as "relative/path" -> kind (a leftover `.fm-*.partial` shows up here)
QStringList listing(const QString& dir) {
    QStringList out;
    QDirIterator it(dir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while(it.hasNext()) out << QDir(dir).relativeFilePath(it.next());
    out.sort();
    return out;
}

bool filesystemReflinks(const QString& dir) {
    const QString a = dir + u"/rl-a"_s, b = dir + u"/rl-b"_s;
    bool ok = false;
    if(makeFile(a, 8192, 1)) {
        const int in = ::open(QFile::encodeName(a).constData(), O_RDONLY);
        const int out = ::open(QFile::encodeName(b).constData(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        ok = in >= 0 && out >= 0 && ::ioctl(out, FICLONE, in) == 0;
        if(in >= 0) ::close(in);
        if(out >= 0) ::close(out);
    }
    QFile::remove(a);
    QFile::remove(b);
    return ok;
}

// the file system of a path (st_dev), for "is it really another filesystem"
dev_t devOf(const QString& path) {
    struct stat st;
    return ::stat(QFile::encodeName(path).constData(), &st) == 0 ? st.st_dev : dev_t(-1);
}

constexpr qint64 kMiB = 1 << 20;
constexpr qint64 kBig = 256 * kMiB;

}  // namespace

class CopyProgressTest : public QObject {
    Q_OBJECT
private:
    QTemporaryDir tmp_{QDir::tempPath() + u"/cpprog-XXXXXX"_s};
    bool reflinks_ = false;
    QString root() const { return tmp_.path(); }
    QString fresh(const char* name) {  // an empty folder per slot
        const QString d = root() + u"/"_s + QString::fromLatin1(name);
        QDir(d).removeRecursively();
        QDir().mkpath(d);
        return d;
    }
    QString big() const { return root() + u"/big.bin"_s; }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY2(tmp_.isValid(), "no temporary folder");
        reflinks_ = filesystemReflinks(root());
        qInfo() << "temp folder" << root() << "reflink:" << reflinks_;
        QVERIFY(makeFile(big(), kBig, 7));
    }
    void cleanupTestCase() {
        QFile::remove(big());
    }

    // ---- the bug: progress by byte inside ONE file on the same filesystem ------------------------------------------------------------------
    void midFileProgressSameFilesystem() {
        if(reflinks_) QSKIP("this filesystem clones the file instantly: there is no time to watch");
        const QString dest = fresh("progress");
        auto run = startRun({big()}, dest, true);
        QList<double> samples;
        QElapsedTimer t; t.start();
        double last = -1;
        while(!isFinished(*run) && t.elapsed() < 60000) {
            const double p = run->job->progress();
            if(p != last) { samples << p; last = p; }
            QTest::qWait(1);
        }
        QVERIFY(waitFinished(*run));
        samples << run->job->progress();
        int mid = 0;
        for(double p : samples) mid += (p > 0.10 && p < 0.90);
        qInfo() << "progress samples" << samples.size() << "between 10 and 90 %:" << mid << samples.mid(0, 40);
        QVERIFY2(mid >= 4, qPrintable(u"only %1 samples between 10 %% and 90 %%: the bar jumps from 0 to 100 %%"_s.arg(mid)));
        for(int i = 1; i < samples.size(); ++i) QVERIFY2(samples[i] >= samples[i - 1], "the progress went backwards");
        QCOMPARE(run->errors.load(), 0);
        QCOMPARE(sha256(dest + u"/big.bin"_s), sha256(big()));
        QCOMPARE(statOf(dest + u"/big.bin"_s).st.st_size, off_t(kBig));
    }

    void midFilePauseHoldsTheProgress() {
        if(reflinks_) QSKIP("this filesystem clones the file instantly: there is no time to watch");
        const QString dest = fresh("pause");
        auto run = startRun({big()}, dest, true);
        QElapsedTimer t; t.start();
        while(run->job->progress() < 0.05 && !isFinished(*run) && t.elapsed() < 60000) QTest::qWait(1);
        QVERIFY2(!isFinished(*run), "the copy ended before it could be paused (still one jump from 0 to 100 %)");
        QVERIFY(run->job->supportsCooperativePause());
        QVERIFY(run->job->pause());
        t.restart();
        while(!run->job->isPauseAcknowledged() && !isFinished(*run) && t.elapsed() < 5000) QTest::qWait(1);
        QVERIFY2(run->job->isPauseAcknowledged(), "the job never reached a pause point inside the file");
        const double p1 = run->job->progress();
        const qint64 size1 = statOf(dest + u"/big.bin"_s).st.st_size;
        QTest::qWait(500);
        const double p2 = run->job->progress();
        const qint64 size2 = statOf(dest + u"/big.bin"_s).st.st_size;
        qInfo() << "paused at" << p1 << "bytes" << size1;
        QVERIFY2(p1 > 0.0 && p1 < 1.0, qPrintable(u"paused at %1"_s.arg(p1)));
        QCOMPARE(p2, p1);
        QCOMPARE(size2, size1);      // nothing is written while paused
        QVERIFY(size1 < kBig);
        run->job->resume();
        QVERIFY(waitFinished(*run));
        QCOMPARE(run->job->progress(), 1.0);
        QCOMPARE(run->errors.load(), 0);
        QCOMPARE(sha256(dest + u"/big.bin"_s), sha256(big()));
    }

    void midFileCancelRemovesThePartialFileFast() {
        if(reflinks_) QSKIP("this filesystem clones the file instantly: there is no time to watch");
        const QString dest = fresh("cancel");
        auto run = startRun({big()}, dest, true);
        QElapsedTimer t; t.start();
        while(run->job->progress() < 0.10 && !isFinished(*run) && t.elapsed() < 60000) QTest::qWait(1);
        QVERIFY2(!isFinished(*run), "the copy ended before it could be cancelled");
        QElapsedTimer c; c.start();
        run->job->cancel();
        QVERIFY(waitFinished(*run, 5000));
        const qint64 ms = c.elapsed();
        qInfo() << "cancelled at" << run->job->progress() << "stopped in" << ms << "ms";
        QVERIFY2(ms < 1000, qPrintable(u"the job needed %1 ms to stop"_s.arg(ms)));
        QVERIFY(run->job->isCancelled());
        QCOMPARE(run->errors.load(), 0);
        QVERIFY2(listing(dest).isEmpty(), qPrintable(u"left behind: "_s + listing(dest).join(u", "_s)));
    }

    void midFileCancelWhilePausedStops() {
        if(reflinks_) QSKIP("this filesystem clones the file instantly: there is no time to watch");
        const QString dest = fresh("cancelpaused");
        auto run = startRun({big()}, dest, true);
        QElapsedTimer t; t.start();
        while(run->job->progress() < 0.05 && !isFinished(*run) && t.elapsed() < 60000) QTest::qWait(1);
        QVERIFY2(!isFinished(*run), "the copy ended before it could be paused");
        QVERIFY(run->job->pause());
        t.restart();
        while(!run->job->isPauseAcknowledged() && !isFinished(*run) && t.elapsed() < 5000) QTest::qWait(1);
        QVERIFY(run->job->isPauseAcknowledged());
        QElapsedTimer c; c.start();
        run->job->cancel();
        QVERIFY(waitFinished(*run, 5000));
        QVERIFY2(c.elapsed() < 1000, qPrintable(u"%1 ms"_s.arg(c.elapsed())));
        QVERIFY2(listing(dest).isEmpty(), qPrintable(u"left behind: "_s + listing(dest).join(u", "_s)));
    }

    // an overwrite copies into the `.fm-*.partial` sibling (patch 0003): cancelling in the middle keeps the OLD file and removes the sibling
    void midFileCancelOfAnOverwriteKeepsTheOriginal() {
        if(reflinks_) QSKIP("this filesystem clones the file instantly: there is no time to watch");
        const QString dest = fresh("cancelover");
        const QString old = dest + u"/big.bin"_s;
        QVERIFY(makeFile(old, 3 * kMiB + 17, 99, 0640));
        const QByteArray oldHash = sha256(old);
        auto run = startRun({big()}, dest, true, Fm::FileOperationJob::OVERWRITE);
        QElapsedTimer t; t.start();
        while(run->job->progress() < 0.10 && !isFinished(*run) && t.elapsed() < 60000) QTest::qWait(1);
        QVERIFY2(!isFinished(*run), "the copy ended before it could be cancelled");
        QVERIFY2(run->asks.load() >= 1, "the conflict was not asked");
        run->job->cancel();
        QVERIFY(waitFinished(*run, 5000));
        QCOMPARE(listing(dest), QStringList{u"big.bin"_s});
        QCOMPARE(sha256(old), oldHash);
        QCOMPARE(statOf(old).st.st_mode & 07777, mode_t(0640));
    }

    // ---- nothing else may change ------------------------------------------------------------------------------------------------------------
    void completedCopyOverwriteReplacesTheDestination() {
        const QString dest = fresh("overwrite");
        const QString src = root() + u"/ow-src.bin"_s;
        const QString d = dest + u"/ow-src.bin"_s;
        QVERIFY(makeFile(src, 21 * kMiB + 5, 3, 0644));
        QVERIFY(makeFile(d, 1000, 4, 0600));
        auto run = startRun({src}, dest, false, Fm::FileOperationJob::OVERWRITE);
        QCOMPARE(run->errors.load(), 0);
        QCOMPARE(run->asks.load(), 1);
        QCOMPARE(sha256(d), sha256(src));
        QCOMPARE(statOf(d).st.st_mode & 0777, mode_t(0600));  // the destination's rwx bits win (patch 0003)
        QCOMPARE(listing(dest), QStringList{u"ow-src.bin"_s});  // no `.fm-*.partial` left
        QFile::remove(src);
    }

    // content, mode, mtime, xattrs: the job copy == what g_file_copy gives with the same flags
    void metadataMatchesGio_data() {
        QTest::addColumn<qint64>("size");
        QTest::addColumn<int>("mode");
        QTest::newRow("tiny-0600") << qint64(1) << 0600;
        QTest::newRow("empty-0644") << qint64(0) << 0644;
        QTest::newRow("one-block-0755") << qint64(8 * kMiB) << 0755;
        QTest::newRow("block-edge+1-0640") << qint64(8 * kMiB + 1) << 0640;
        QTest::newRow("multi-0444") << qint64(37 * kMiB + 123) << 0444;
        QTest::newRow("setgid-bit-2755") << qint64(5 * kMiB) << 02755;
    }
    void metadataMatchesGio() {
        QFETCH(qint64, size);
        QFETCH(int, mode);
        const QString src = root() + u"/meta-src.bin"_s;
        QFile::remove(src);
        QVERIFY(makeFile(src, size, 11, 0600));
        QVERIFY(::chmod(QFile::encodeName(src).constData(), mode_t(mode)) == 0);
        // an old mtime with nanoseconds, and an xattr (skipped quietly where the filesystem has none)
        struct timespec ts[2] = {{1500000000, 123456789}, {1500000100, 987654321}};
        QVERIFY(::utimensat(AT_FDCWD, QFile::encodeName(src).constData(), ts, 0) == 0);
        const bool haveXattr = ::lsetxattr(QFile::encodeName(src).constData(), "user.cpprog", "valor", 5, 0) == 0;
        const QString viaGio = fresh("viagio") + u"/meta-src.bin"_s;
        GError* gerr = nullptr;
        QVERIFY2(g_file_copy(P(src).gfile().get(), P(viaGio).gfile().get(), GFileCopyFlags(G_FILE_COPY_ALL_METADATA | G_FILE_COPY_NOFOLLOW_SYMLINKS),
                             nullptr, nullptr, nullptr, &gerr), gerr ? gerr->message : "");
        const QString destDir = fresh("viajob");
        auto run = startRun({src}, destDir, false);
        QCOMPARE(run->errors.load(), 0);
        const QString viaJob = destDir + u"/meta-src.bin"_s;
        const Stat a = statOf(viaGio), b = statOf(viaJob);
        QVERIFY(a.ok && b.ok);
        QCOMPARE(b.st.st_size, a.st.st_size);
        QCOMPARE(b.st.st_mode, a.st.st_mode);
        QCOMPARE(qint64(b.st.st_mtim.tv_sec), qint64(a.st.st_mtim.tv_sec));
        QCOMPARE(qint64(b.st.st_mtim.tv_nsec), qint64(a.st.st_mtim.tv_nsec));
        QCOMPARE(b.st.st_uid, a.st.st_uid);
        QCOMPARE(b.st.st_gid, a.st.st_gid);
        QCOMPARE(sha256(viaJob), sha256(viaGio));
        QCOMPARE(sha256(viaJob), sha256(src));
        QCOMPARE(xattrsOf(viaJob), xattrsOf(viaGio));
        if(haveXattr) QCOMPARE(xattrsOf(viaJob).value("user.cpprog"), QByteArray("valor"));
        QVERIFY(::chmod(QFile::encodeName(viaGio).constData(), 0600) == 0);
        QVERIFY(::chmod(QFile::encodeName(viaJob).constData(), 0600) == 0);
        QFile::remove(src);
    }

    void sparseSourceKeepsItsContent() {
        const QString src = root() + u"/sparse.bin"_s;
        {
            QFile f(src);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("head");
            f.seek(40 * kMiB);
            f.write("middle");
            f.seek(90 * kMiB + 3);
            f.write("tail");
        }
        const QString destDir = fresh("sparse");
        auto run = startRun({src}, destDir, false);
        QCOMPARE(run->errors.load(), 0);
        QCOMPARE(statOf(destDir + u"/sparse.bin"_s).st.st_size, statOf(src).st.st_size);
        QCOMPARE(sha256(destDir + u"/sparse.bin"_s), sha256(src));
        QFile::remove(src);
    }

    void symlinkSourceIsStillCopiedAsALink() {
        const QString target = root() + u"/lk-target.bin"_s;
        QVERIFY(makeFile(target, 3 * kMiB, 5));
        const QString link = root() + u"/lk-link"_s;
        QFile::remove(link);
        QVERIFY(::symlink(QFile::encodeName(target).constData(), QFile::encodeName(link).constData()) == 0);
        const QString destDir = fresh("link");
        auto run = startRun({link}, destDir, false);
        QCOMPARE(run->errors.load(), 0);
        struct stat st;
        QVERIFY(::lstat(QFile::encodeName(destDir + u"/lk-link"_s).constData(), &st) == 0);
        QVERIFY2(S_ISLNK(st.st_mode), "a link must be copied as a link");
        QFile::remove(link);
        QFile::remove(target);
    }

    void existingDestinationAskedLikeBefore() {  // no OVERWRITE answer: "skip" leaves the destination alone, nothing is created
        const QString dest = fresh("skip");
        const QString src = root() + u"/sk-src.bin"_s;
        QVERIFY(makeFile(src, 9 * kMiB, 8));
        QVERIFY(makeFile(dest + u"/sk-src.bin"_s, 77, 9));
        const QByteArray before = sha256(dest + u"/sk-src.bin"_s);
        auto run = startRun({src}, dest, false, Fm::FileOperationJob::SKIP);
        QCOMPARE(run->asks.load(), 1);
        QCOMPARE(run->errors.load(), 0);
        QCOMPARE(sha256(dest + u"/sk-src.bin"_s), before);
        QCOMPARE(listing(dest), QStringList{u"sk-src.bin"_s});
        QFile::remove(src);
    }

    void writeFailureRemovesThePartialFileAndReportsIt() {
        const QString dest = fresh("efbig");
        const QString src = root() + u"/ef-src.bin"_s;
        QVERIFY(makeFile(src, 20 * kMiB, 2));
        struct rlimit old;
        QVERIFY(::getrlimit(RLIMIT_FSIZE, &old) == 0);
        auto* oldHandler = std::signal(SIGXFSZ, SIG_IGN);
        rlimit lim = old;
        lim.rlim_cur = 5 * kMiB;
        QVERIFY(::setrlimit(RLIMIT_FSIZE, &lim) == 0);
        auto run = startRun({src}, dest, false);
        ::setrlimit(RLIMIT_FSIZE, &old);
        std::signal(SIGXFSZ, oldHandler);
        QVERIFY2(run->errors.load() >= 1, "the failed write was not reported");
        QVERIFY2(listing(dest).isEmpty(), qPrintable(u"left behind: "_s + listing(dest).join(u", "_s)));
        QFile::remove(src);
    }

    void severalFilesProgressByBytes() {
        if(reflinks_) QSKIP("this filesystem clones the file instantly: there is no time to watch");
        const QString dest = fresh("three");
        QStringList srcs;
        for(int i = 0; i < 3; ++i) {
            srcs << root() + QStringLiteral("/m%1.bin").arg(i);
            QVERIFY(makeFile(srcs.last(), 96 * kMiB, 20 + i));
        }
        auto run = startRun(srcs, dest, true);
        QList<double> samples;
        QElapsedTimer t; t.start();
        double last = -1;
        while(!isFinished(*run) && t.elapsed() < 60000) {
            const double p = run->job->progress();
            if(p != last) { samples << p; last = p; }
            QTest::qWait(1);
        }
        QVERIFY(waitFinished(*run));
        // between the "file boundaries" (1/3, 2/3) the bar must have shown other values
        int offBoundary = 0;
        for(double p : samples) offBoundary += (p > 0.02 && p < 0.98 && qAbs(p - 1.0 / 3) > 0.02 && qAbs(p - 2.0 / 3) > 0.02);
        qInfo() << "samples" << samples.size() << "off the file boundaries:" << offBoundary;
        QVERIFY2(offBoundary >= 6, qPrintable(u"%1 samples off the file boundaries"_s.arg(offBoundary)));
        for(int i = 1; i < samples.size(); ++i) QVERIFY2(samples[i] >= samples[i - 1], "the progress went backwards");
        for(int i = 0; i < 3; ++i) {
            QCOMPARE(sha256(dest + QStringLiteral("/m%1.bin").arg(i)), sha256(srcs[i]));
            QFile::remove(srcs[i]);
        }
    }

    // another filesystem: not touched by the patch (GIO already reports every MiB there)
    void otherFilesystemStillReportsPerMiB() {
        const QString shm = u"/dev/shm"_s;
        if(!QFileInfo(shm).isDir() || devOf(shm) == devOf(root())) QSKIP("no second filesystem to copy from (/dev/shm is the same as the temp folder)");
        QTemporaryDir other(shm + u"/cpprog-XXXXXX"_s);
        QVERIFY(other.isValid());
        const QString src = other.path() + u"/x.bin"_s;
        QVERIFY(makeFile(src, 96 * kMiB, 31));
        const QString dest = fresh("xfs");
        auto run = startRun({src}, dest, true);
        QSet<int> percents;
        QElapsedTimer t; t.start();
        while(!isFinished(*run) && t.elapsed() < 60000) {
            percents.insert(int(run->job->progress() * 100));
            QTest::qWait(1);
        }
        QVERIFY(waitFinished(*run));
        qInfo() << "distinct percents seen" << percents.size();
        QCOMPARE(sha256(dest + u"/x.bin"_s), sha256(src));
        QVERIFY2(percents.size() >= 5, "other filesystems report progress per MiB: the bar must move");
    }
};

QTEST_MAIN(CopyProgressTest)
#include "tst_copy_progress.moc"
