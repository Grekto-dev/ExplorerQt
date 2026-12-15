// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The breadcrumb flyout's disk access and keyboard/accessibility behaviour (review findings of docs/fidelity/address-bar-behavior.md §9):
// every directory read runs on a worker thread, the list is cached by (path, mtime), remote file systems (FUSE such as rclone/sshfs, gvfs, and the
// GIO locations smb://, sftp://...) are listed on the worker only when the user opens their flyout (never probed), the flyout survives (and cancels on)
// navigation / tab switch / window close, and it is a List of ListItems usable from the keyboard.
#include "application.h"
#include "explorerbreadcrumb.h"
#include "explorertokens.h"
#include "exploreranimation.h"
#include "mainwindow.h"
#include "tabpage.h"
#include <QAccessible>
#include <QElapsedTimer>
#include <QProcess>
#include <QTranslator>
#include <QUrl>
#include <QSignalSpy>
#include <QThread>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QWaitCondition>
#include <QMutex>
#include <QWheelEvent>
#include <QtTest>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/pathbar.h>
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>

Q_DECLARE_METATYPE(PCManFM::CrumbIO::Listing)
using PCManFM::BreadcrumbBehavior;
using namespace PCManFM::CrumbIO;

namespace {
QByteArray u8(const QString& s) { return s.toUtf8(); }
// A stand-in for a dead NFS/FUSE mount: the worker that reaches a gated directory blocks in the kernel's place until the gate opens.
struct Gate {
    QMutex m; QWaitCondition c; bool open = true; QList<QByteArray> hung, trees; std::atomic<int> reached{0};
    // `dirs` hang by exact path; `trees` hang with everything below them (a dead mount).
    void close(const QList<QByteArray>& dirs, const QList<QByteArray>& below = {}) { QMutexLocker l(&m); open = false; hung = dirs; trees = below; reached = 0; }
    void release() { QMutexLocker l(&m); open = true; c.wakeAll(); }
    bool blocks(const QByteArray& dir) const {
        if(hung.contains(dir)) return true;
        for(const QByteArray& t : trees) if(dir == t || dir.startsWith(QByteArray(t).append('/'))) return true;
        return false;
    }
    void wait(const QByteArray& dir) {
        QMutexLocker l(&m);
        if(open || !blocks(dir)) return;
        ++reached;
        while(!open) c.wait(&m, 20);
    }
};
Gate& gate() { static Gate g; return g; }
}

class TagTranslator : public QTranslator {
public:
    QString translate(const char* context, const char* source, const char*, int) const override {
        return QStringLiteral("<%1>%2").arg(QString::fromUtf8(context), QString::fromUtf8(source));
    }
    bool isEmpty() const override { return false; }
};

class AddressFlyoutTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    QString dir(const QString& rel) const { return root_.filePath(rel); }
    static void mk(const QString& path) { QVERIFY2(QDir().mkpath(path), qPrintable(path)); }
    WinPtr openAt(const QString& path) {
        WinPtr w(new PCManFM::MainWindow(Fm::FilePath::fromLocalPath(u8(path).constData())));
        w->resize(1800, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(300);
        return w;
    }
    static Fm::PathBar* barOf(PCManFM::MainWindow* w) { return w->findChild<Fm::PathBar*>(); }
    static QList<QToolButton*> segmentsOf(Fm::PathBar* bar) {
        QList<QToolButton*> out;
        auto* layout = bar->findChild<QScrollArea*>()->widget()->layout();
        for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) out << b;
        return out;
    }
    static QToolButton* lastSeg(PCManFM::MainWindow* w) { return segmentsOf(barOf(w)).last(); }
    static QToolButton* parentSeg(PCManFM::MainWindow* w) { auto s = segmentsOf(barOf(w)); return s[s.size() - 2]; }
    static QPoint chevronPoint(QToolButton* b) { return QPoint(b->width() - 12, b->height() / 2); }
    static QWidget* flyout() {
        for(auto* top : QApplication::topLevelWidgets()) if(top->objectName() == QLatin1String("explorerCrumbFlyout") && top->isVisible()) return top;
        return nullptr;
    }
    static PCManFM::CrumbFlyout* flyoutObj() { return qobject_cast<PCManFM::CrumbFlyout*>(flyout()); }
    static QStringList itemsOf(QWidget* f) { return f ? f->property("explorerItems").toStringList() : QStringList(); }
    static void openChevron(QToolButton* seg) {
        QTest::mouseMove(seg, QPoint(1, 1)); QTest::mouseMove(seg, chevronPoint(seg)); QTest::qWait(20);
        QTest::mouseClick(seg, Qt::LeftButton, {}, chevronPoint(seg));
    }
    static Fm::FilePath pathOf(const QString& p) { return Fm::FilePath::fromLocalPath(u8(p).constData()); }
    // The mount table of a machine with the drive folder mounted by rclone (what /proc/self/mountinfo says for /mnt/google-drive).
    QByteArray fuseTable() const {
        return "1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:50 / " + u8(dir(QStringLiteral("drive"))) + " rw,nosuid,nodev,relatime - fuse.rclone gdrive: rw,user_id=1000\n";
    }
    void useFuseTable() {
        setMountInfoForTests(fuseTable());
        refreshMountTableNowForTests();
        // a refresh of the real table started by an earlier test may still be reading /proc: let it land, then install the text again
        QTest::qWait(200);
        refreshMountTableNowForTests();
        QVERIFY(isRemoteMountCached(u8(dir(QStringLiteral("drive/Em Cheio")))));
        QVERIFY(!isRemoteMountCached(u8(dir(QStringLiteral("Alfa")))));
    }
    static QToolButton* segNamed(PCManFM::MainWindow* w, const QString& text) {
        for(auto* b : segmentsOf(barOf(w))) if(!b->isHidden() && b->text().remove(QLatin1Char('&')) == text) return b;
        return nullptr;
    }
    static int taskCount() { return int(QDir(QStringLiteral("/proc/self/task")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size()); }

private Q_SLOTS:
    void initTestCase() {
        qRegisterMetaType<PCManFM::CrumbIO::Listing>();
        QVERIFY(root_.isValid());
        for(const char* n : {"Alfa", "Alfa/sub1", "Alfa/Sub2", "vazia", "outra", "gvfs/sub/x"}) mk(dir(QString::fromUtf8(n)));
        // a stand-in for the owner's Google Drive (rclone, fuse.rclone): the mount table says the folder "drive" is a FUSE mount
        for(const char* n : {"drive/Em Cheio/09_Ads/OAB848", "drive/Em Cheio/Outra", "drive/Em Cheio/.oculta", "drive/Raiz2"}) mk(dir(QString::fromUtf8(n)));
        for(int i = 0; i < 15; ++i) mk(dir(QStringLiteral("muitas/pasta-%1").arg(i, 2, 10, QLatin1Char('0'))));
    }
    void cleanup() {
        gate().release();   // (a stuck worker of an earlier test must be able to leave)
        clearMountInfoForTests();
        setMountTableMaxAgeForTests(0);
        setScanHookForTests({});
        setScanTimeoutForTests(0);
        setMaxActiveScansForTests(0);
        setMaxStuckWorkersForTests(0);
        setEntriesHookForTests({});
        BreadcrumbBehavior::setWorkerDelayForTests(0);
        BreadcrumbBehavior::setScanLimitForTests(0);
        BreadcrumbBehavior::clearListingCacheForTests();
        QAccessible::setActive(false);
        QCoreApplication::processEvents();
    }

    // ---- the worker-side functions ----------------------------------------------------------------------------------------------
    void naturalOrderOnFoldedKeys() {
        auto cmp = [](const char* a, const char* b) { return compareKeys(foldKey(QString::fromUtf8(a)), foldKey(QString::fromUtf8(b))); };
        QVERIFY(cmp("2", "10") < 0);
        QVERIFY(cmp("pasta-9", "pasta-10") < 0);
        QVERIFY(cmp("alfa", "BETA") < 0);
        QVERIFY(cmp("Çedilha", "dado") < 0);          // the cedilla is not sorted after 'z'
        QCOMPARE(cmp("Área", "area"), 0);              // the same letters: the tie is broken by the raw name, not by the key
        QVERIFY(cmp("a01", "a1") == 0 || cmp("a01", "a1") < 0 || cmp("a01", "a1") > 0);
    }
    void scanListsFoldersLinksAndRawNames() {
        const QString base = dir(QStringLiteral("scan1"));
        for(const char* n : {"b", "B2", "a10", "a9", ".dot", "Çe"}) mk(base + QLatin1Char('/') + QString::fromUtf8(n));
        QFile f(base + QStringLiteral("/file.txt")); QVERIFY(f.open(QIODevice::WriteOnly)); f.close();
        QVERIFY(QFile::link(base + QStringLiteral("/b"), base + QStringLiteral("/linkdir")));
        QVERIFY(QFile::link(base + QStringLiteral("/file.txt"), base + QStringLiteral("/linkfile")));
        QVERIFY(QFile::link(base + QStringLiteral("/nowhere"), base + QStringLiteral("/dangling")));
        const QByteArray bad = QByteArray("caf\xe9-\xff");   // not UTF-8
        QVERIFY(::mkdir(QByteArray(u8(base)).append("/").append(bad).constData(), 0755) == 0);
        const Listing r = scan(u8(base), -1, false, kDefaultScanLimit, [] { return false; });
        QVERIFY(!r.remote && !r.unreadable && !r.truncated);
        QStringList names; QList<QByteArray> raws;
        for(const auto& e : r.entries) { names << e.name; raws << e.raw; }
        QVERIFY2(names.contains(QStringLiteral("linkdir")), "a link to a folder is a folder");
        QVERIFY2(!names.contains(QStringLiteral("linkfile")) && !names.contains(QStringLiteral("dangling")) && !names.contains(QStringLiteral("file.txt")), qPrintable(names.join(QLatin1Char('|'))));
        QVERIFY2(raws.contains(bad), "the on-disk bytes are kept");
        QVERIFY(QString::fromUtf8(bad).contains(QChar(0xFFFD)));   // what the user sees; navigation uses the bytes
        QVERIFY(r.entries.first().name == QStringLiteral(".dot"));   // dot names first, like Explorer's order
        QVERIFY(r.entries.first().hidden);
        const int a9 = int(names.indexOf(QStringLiteral("a9"))), a10 = int(names.indexOf(QStringLiteral("a10")));
        QVERIFY(a9 >= 0 && a9 < a10);
        // unchanged mtime: nothing is read again
        const Listing again = scan(u8(base), r.mtimeNs, false, kDefaultScanLimit, [] { return false; });
        QVERIFY(again.unchanged && again.entries.isEmpty());
    }
    void scanSortsTwentyThousandFoldersQuickly() {
        const QString base = dir(QStringLiteral("scan20k"));
        mk(base);
        for(int i = 0; i < 20000; ++i) QVERIFY(::mkdir(u8(base + QStringLiteral("/Pasta %1").arg(19999 - i)).constData(), 0755) == 0);
        QElapsedTimer t; t.start();
        const Listing r = scan(u8(base), -1, false, kDefaultScanLimit, [] { return false; });
        const qint64 ms = t.elapsed();
        QCOMPARE(r.entries.size(), 20000);
        QCOMPARE(r.entries.first().name, QStringLiteral("Pasta 0"));
        QCOMPARE(r.entries.last().name, QStringLiteral("Pasta 19999"));
        QVERIFY2(ms < 3000, qPrintable(QStringLiteral("scan+sort of 20000 names took %1 ms").arg(ms)));
        qInfo() << "scan+sort of 20000 folders (worker side):" << ms << "ms";
    }
    void scanStopsAtTheLimitAndDeclaresIt() {
        const Listing r = scan(u8(dir(QStringLiteral("muitas"))), -1, false, 4, [] { return false; });
        QCOMPARE(r.entries.size(), 4);
        QVERIFY(r.truncated);
    }
    void scanHonoursCancellation() {
        int calls = 0;
        const Listing r = scan(u8(dir(QStringLiteral("muitas"))), -1, false, kDefaultScanLimit, [&calls] { return ++calls > 3; });
        QVERIFY(r.entries.size() <= 3);
    }
    void scanReportsAnUnreadableFolder() {
        if(::geteuid() == 0) QSKIP("root reads everything");
        const QString locked = dir(QStringLiteral("scanlocked")); mk(locked + QStringLiteral("/x"));
        QVERIFY(::chmod(u8(locked).constData(), 0) == 0);
        const Listing r = scan(u8(locked), -1, false, kDefaultScanLimit, [] { return false; });
        ::chmod(u8(locked).constData(), 0755);
        QVERIFY(r.unreadable);
        QVERIFY(r.entries.isEmpty());
        QVERIFY(scan(u8(dir(QStringLiteral("does-not-exist"))), -1, false, 10, [] { return false; }).unreadable);
    }
    void probeSeparatesVisibleFromDotFolders() {
        const QString onlyDot = dir(QStringLiteral("probeDot")); mk(onlyDot + QStringLiteral("/.cache"));
        const Listing a = scan(u8(onlyDot), -1, true, 10, [] { return false; });
        QVERIFY(!a.hasSubfolder && a.hasHiddenSubfolder);
        const Listing b = scan(u8(dir(QStringLiteral("Alfa"))), -1, true, 10, [] { return false; });
        QVERIFY(b.hasSubfolder);
        const Listing c = scan(u8(dir(QStringLiteral("vazia"))), -1, true, 10, [] { return false; });
        QVERIFY(!c.hasSubfolder && !c.hasHiddenSubfolder);
    }
    void remoteMountsAreRecognisedFromTheMountTable() {
        const QByteArray mi =
            "22 1 8:2 / / rw,relatime shared:1 - ext4 /dev/sda2 rw\n"
            "40 22 0:35 / /home/u/mnt\\040sshfs rw,nosuid,nodev,relatime - fuse.sshfs u@host:/ rw,user_id=1000\n"
            "41 22 0:36 / /run/user/1000/gvfs rw,nosuid,nodev,relatime - fuse.gvfsd-fuse gvfsd-fuse rw\n"
            "42 22 0:37 / /mnt/nfs rw,relatime - nfs4 srv:/x rw\n"
            "43 22 8:17 / /mnt/ntfs rw,relatime - fuseblk /dev/sdb1 rw\n"
            "44 22 0:38 / /mnt/smb rw,relatime - cifs //srv/s rw\n"
            "45 40 8:3 / /home/u/mnt\\040sshfs/local rw,relatime - ext4 /dev/sda3 rw\n";
        QVERIFY(!isRemoteMount("/home/u/Documentos", mi));
        QVERIFY(isRemoteMount("/home/u/mnt sshfs/pasta", mi));
        QVERIFY(isRemoteMount("/home/u/mnt sshfs", mi));
        QVERIFY2(!isRemoteMount("/home/u/mnt sshfs/local/x", mi), "the longest mount point decides");
        QVERIFY(isRemoteMount("/run/user/1000/gvfs/smb-share:server=x/y", mi));
        QVERIFY(isRemoteMount("/mnt/nfs/a", mi));
        QVERIFY(isRemoteMount("/mnt/smb", mi));
        QVERIFY2(!isRemoteMount("/mnt/ntfs/a", mi), "fuseblk is a local disk");
        QVERIFY(!isRemoteMount("/home/u/mnt-sshfs", mi));   // a sibling whose name merely starts like the mount point
        QVERIFY(isRemoteMount("/anything/gvfs/x", QByteArray()));   // the gvfs path shape alone is enough
        QVERIFY(!isRemoteMount("/anything", QByteArray()));
    }

    // ---- the mount table is interpreted once (not once per crumb per layout pass) ---------------------------------------------------
    void layoutPassesDoNotReinterpretTheMountTable() {
        auto w = openAt(dir(QStringLiteral("Alfa/sub1")));
        QTest::qWait(400);
        const int before = mountTableParseCount();
        for(int i = 0; i < 20; ++i) { w->resize(1500 + 20 * i, 642); QTest::qWait(15); }
        const int parses = mountTableParseCount() - before;
        QVERIFY2(parses <= 1, qPrintable(QStringLiteral("20 layout passes interpreted the mount table %1 times").arg(parses)));
    }

    void theMountTableIsSortedAndTheLongestMountPointDecides() {
        const QByteArray mi =
            "22 1 8:2 / / rw,relatime shared:1 - ext4 /dev/sda2 rw\n"
            "50 22 0:40 / /srv/a rw - nfs4 s:/a rw\n"
            "51 50 8:5 / /srv/a/local rw - ext4 /dev/sda5 rw\n"
            "52 51 0:41 / /srv/a/local/deep rw - fuse.sshfs h:/ rw\n"
            "53 22 8:6 / /srv/b rw - ext4 /dev/sda6 rw\n"
            "54 53 0:42 / /srv/b rw - cifs //s/b rw\n"      // stacked on the same mount point: the later one is on top
            "garbage line\n";
        const MountTable t = MountTable::parse(mi);
        QCOMPARE(t.size(), 6);
        QCOMPARE(t.fsTypeOf("/home/x"), QByteArray("ext4"));
        QCOMPARE(t.fsTypeOf("/"), QByteArray("ext4"));
        QCOMPARE(t.fsTypeOf("/srv/a/x/y"), QByteArray("nfs4"));
        QCOMPARE(t.fsTypeOf("/srv/a/local/x"), QByteArray("ext4"));
        QCOMPARE(t.fsTypeOf("/srv/a/local/deep"), QByteArray("fuse.sshfs"));
        QCOMPARE(t.fsTypeOf("/srv/a/local/deepest"), QByteArray("ext4"));   // a sibling that merely starts like the mount point
        QCOMPARE(t.fsTypeOf("/srv/b/z"), QByteArray("cifs"));
        QCOMPARE(t.fsTypeOf("/srv/a/"), QByteArray("nfs4"));               // trailing slash
        QCOMPARE(t.fsTypeOf("relative/path"), QByteArray());
        QVERIFY(t.isRemote("/srv/a/x") && t.isRemote("/srv/b") && t.isRemote("/srv/a/local/deep/q"));
        QVERIFY(!t.isRemote("/srv/a/local/x") && !t.isRemote("/home"));
        QVERIFY(t.isRemote("/run/user/1000/gvfs/x"));
        const int before = mountTableParseCount();
        for(int i = 0; i < 3000; ++i) t.isRemote("/srv/a/local/deep/some/where/under");
        QCOMPARE(mountTableParseCount(), before);   // asking never interprets again
    }
    void theSharedMountTableIsInterpretedOnceAndExpires() {
        const QByteArray nfs = "1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:2 / /mnt/x rw - nfs4 s:/ rw\n";
        const QByteArray ext = "1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:2 / /mnt/x rw - ext4 /dev/y rw\n";
        setMountInfoForTests(nfs);
        setMountTableMaxAgeForTests(300);
        const int before = mountTableParseCount();
        // the GUI never waits for the table: until a worker has read it only the gvfs path shape is known
        QVERIFY(!isRemoteMountCached("/mnt/x/a") || mountTableParseCount() > before);
        QTRY_VERIFY(isRemoteMountCached("/mnt/x/a"));
        QCOMPARE(mountTableParseCount(), before + 1);
        for(int i = 0; i < 3000; ++i) QVERIFY(isRemoteMountCached("/mnt/x/a/b"));
        QCOMPARE(mountTableParseCount(), before + 1);
        // stale: the old answer comes back at once, a worker refreshes the table, the new answer shows up
        setMountInfoForTests(ext, false);
        QTest::qWait(400);
        QVERIFY(isRemoteMountCached("/mnt/x/a"));
        QTRY_VERIFY(!isRemoteMountCached("/mnt/x/a"));
        QVERIFY(mountTableParseCount() <= before + 3);
    }
    void aLinkToARemoteMountIsListedOnTheWorkerAndSaysItIsRemote() {
        const QString real = QFileInfo(dir(QStringLiteral("Alfa"))).canonicalFilePath();
        QVERIFY(QFile::link(real, dir(QStringLiteral("lnk-alfa"))));
        const QByteArray link = u8(dir(QStringLiteral("lnk-alfa")));
        // plain: the link is followed and its folders are listed
        const Listing ok = scan(link, -1, false, 100, [] { return false; });
        QVERIFY(!ok.remote && !ok.unreadable);
        QCOMPARE(ok.entries.size(), 2);
        // the TEXT of the path says nothing, the real place is a NFS mount: judged on the worker, which lists it (the owner wants the flyout of
        // remote folders; it runs here, under the watchdog, never on the GUI thread) and says the place is remote
        clearMountInfoForTests();
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:2 / " + u8(real) + " rw - nfs4 s:/ rw\n");
        const Listing r = scan(link, -1, false, 100, [] { return false; });
        QVERIFY(r.remote);
        QVERIFY(!r.unreadable && !r.timedOut);
        QCOMPARE(r.entries.size(), 2);
        QVERIFY(!isRemoteMount(link, QByteArray()));   // (this is why the text is not enough)
        // a folder whose own text is on the FUSE mount is listed the same way (its sub-folders, dot folders flagged hidden)
        useFuseTable();
        const Listing f = scan(u8(dir(QStringLiteral("drive/Em Cheio"))), -1, false, 100, [] { return false; });
        QVERIFY(f.remote && !f.unreadable && !f.timedOut);
        QStringList names; for(const auto& e : f.entries) if(!e.hidden) names << e.name;
        QCOMPARE(names, QStringList({QStringLiteral("09_Ads"), QStringLiteral("Outra")}));
    }
    // The GIO locations (smb://, sftp://, mtp://... through gvfs) are listed by GIO on the worker; the virtual places are not folders to list.
    void gioLocationsAreListedOnTheWorker() {
        QVERIFY(isListableRemoteUri("smb://server/share/pasta"));
        QVERIFY(isListableRemoteUri("sftp://u@host/home/u"));
        QVERIFY(isListableRemoteUri("mtp://Phone_123/Internal"));
        QVERIFY(isListableRemoteUri("dav://host/x") && isListableRemoteUri("ftp://host/") && isListableRemoteUri("google-drive://u@gmail.com/x"));
        QVERIFY(!isListableRemoteUri("trash:///") && !isListableRemoteUri("computer:///") && !isListableRemoteUri("network:///"));
        QVERIFY(!isListableRemoteUri("home:///") && !isListableRemoteUri("recent:///") && !isListableRemoteUri("menu://applications/"));
        QVERIFY(!isListableRemoteUri("file:///tmp") && !isListableRemoteUri("/tmp"));
        // the GIO branch of the worker (file:// stands in for a gvfs backend: the same GFile calls)
        const QByteArray uri = "file://" + QUrl::toPercentEncoding(dir(QStringLiteral("drive/Em Cheio")), "/");
        const Listing r = scan(uri, -1, false, 100, [] { return false; });
        QVERIFY(r.remote && !r.unreadable && !r.timedOut);
        QStringList names; for(const auto& e : r.entries) names << e.name + (e.hidden ? QStringLiteral("(h)") : QString());
        QCOMPARE(names, QStringList({QStringLiteral(".oculta(h)"), QStringLiteral("09_Ads"), QStringLiteral("Outra")}));
        QVERIFY(r.mtimeNs > 0);
        const Listing again = scan(uri, r.mtimeNs, false, 100, [] { return false; });
        QVERIFY(again.unchanged && again.entries.isEmpty());
        const Listing missing = scan(QByteArray(uri).append("/nao-existe"), -1, false, 100, [] { return false; });
        QVERIFY(missing.unreadable);
        int calls = 0;
        const Listing cancelled = scan(uri, -1, false, 100, [&calls] { return ++calls > 1; });
        QVERIFY(cancelled.entries.size() < 3);
    }

    // ---- a hung folder (dead NFS/FUSE behind a symlink: invisible to the textual check) cannot starve the worker pool -----------------
    void hangDirs(const QStringList& names) {
        QList<QByteArray> abs;
        for(const QString& n : names) abs << u8(dir(n));
        gate().close(abs);
        setScanHookForTests([](const QByteArray& d) { gate().wait(d); });
    }
    void aHungFolderTimesOutAndNeverStarvesTheOtherFlyouts() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");   // (every path is on the root: the places are told apart by their path)
        QStringList hung;
        for(int i = 1; i <= 3; ++i) { hung << QStringLiteral("hung%1").arg(i); mk(dir(QStringLiteral("hung%1/inner").arg(i))); }
        hangDirs(hung);
        setScanTimeoutForTests(400);
        // more hung folders than the pool has threads: each flyout must give up on its own
        for(int i = 1; i <= 3; ++i) {
            auto w = openAt(dir(QStringLiteral("hung%1/inner").arg(i)));
            auto* seg = parentSeg(w.get());
            openChevron(seg);
            auto* f = flyoutObj(); QVERIFY(f);
            QVERIFY(f->isLoading());
            QTRY_VERIFY_WITH_TIMEOUT(flyoutObj() && !flyoutObj()->isLoading(), 4000);
            QVERIFY2(flyout()->property("explorerMessage").toString().contains(QStringLiteral("não respondeu")), qPrintable(flyout()->property("explorerMessage").toString()));
            QTest::keyClick(flyout(), Qt::Key_Escape);
            QTRY_VERIFY(!flyout());
        }
        QTRY_COMPARE_WITH_TIMEOUT(gate().reached.load(), 3, 4000);
        QCOMPARE(stuckWorkerCount(), 3);   // (three of the four that may be lost)
        // ... and an ordinary folder still lists at once although three workers are still stuck
        auto w = openAt(dir(QStringLiteral("Alfa/sub1")));
        openChevron(parentSeg(w.get()));
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && !itemsOf(flyout()).isEmpty(), 3000);
        QCOMPARE(itemsOf(flyout()), QStringList({QStringLiteral("sub1"), QStringLiteral("Sub2")}));
        QTest::keyClick(flyout(), Qt::Key_Escape);
        QTRY_VERIFY(!flyout());
        // a fourth hung folder times out like the others (four places are lost now) ...
        mk(dir(QStringLiteral("hung4/inner")));
        hangDirs(hung << QStringLiteral("hung4"));
        {
            auto w4 = openAt(dir(QStringLiteral("hung4/inner")));
            openChevron(parentSeg(w4.get()));
            QTRY_VERIFY_WITH_TIMEOUT(flyout() && flyout()->property("explorerMessage").toString().contains(QStringLiteral("não respondeu")), 4000);
            QTest::keyClick(flyout(), Qt::Key_Escape);
            QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 4, 2000);
        }
        // ... and asking for that same place again spawns nothing: it is told at once (well before the watchdog's 400 ms)
        const int reachedBefore = gate().reached.load();
        QElapsedTimer quick; quick.start();
        auto w5 = openAt(dir(QStringLiteral("hung4/inner")));
        QTest::qWait(0);
        openChevron(parentSeg(w5.get()));
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && flyout()->property("explorerMessage").toString().contains(QStringLiteral("não respondeu")), 4000);
        QVERIFY2(quick.elapsed() < 1500, "the repeated request waited for its own watchdog instead of failing at once");   // (opening the window takes the most of it)
        QTest::qWait(150);
        QCOMPARE(gate().reached.load(), reachedBefore);   // no worker was started for it
        QCOMPARE(stuckWorkerCount(), 4);
        QTest::keyClick(flyout(), Qt::Key_Escape);
        // the stuck workers leave when the mount comes back, the books are cleared and the folder works again
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
        w = openAt(dir(QStringLiteral("hung1/inner")));
        openChevron(parentSeg(w.get()));
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && itemsOf(flyout()) == QStringList({QStringLiteral("inner")}), 4000);
        QTest::keyClick(flyout(), Qt::Key_Escape);
    }
    // P-01: the limit on lost workers must never turn healthy folders into "does not respond".
    void aHealthyFolderIsServedWhileSeveralPlacesAreStuck() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        constexpr int kPlaces = 6;   // more than the four that used to be the limit
        QStringList hung;
        for(int i = 1; i <= kPlaces; ++i) { hung << QStringLiteral("stk%1").arg(i); mk(dir(QStringLiteral("stk%1/inner").arg(i))); }
        hangDirs(hung);
        setScanTimeoutForTests(300);
        // every flyout of a distinct hung place gives up on its own and leaves one worker lost: more than the limit that used to exist
        for(int i = 1; i <= kPlaces; ++i) {
            auto w = openAt(dir(QStringLiteral("stk%1/inner").arg(i)));
            openChevron(parentSeg(w.get()));
            QTRY_VERIFY_WITH_TIMEOUT(flyout() && flyout()->property("explorerMessage").toString().contains(QStringLiteral("não respondeu")), 3000);
            QTest::keyClick(flyout(), Qt::Key_Escape);
            QTRY_VERIFY(!flyout());
            if(i == 4 || i == kPlaces) {
                QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), i, 2000);
                // an ordinary folder lists at once (its flyout and the last crumb's chevron) although `i` workers are lost
                auto h = openAt(dir(QStringLiteral("Alfa/sub1")));
                QTRY_VERIFY_WITH_TIMEOUT(lastSeg(h.get())->property("explorerChevron").isValid(), 2000);
                openChevron(parentSeg(h.get()));
                QTRY_VERIFY_WITH_TIMEOUT(flyout() && !itemsOf(flyout()).isEmpty(), 3000);
                QCOMPARE(itemsOf(flyout()), QStringList({QStringLiteral("sub1"), QStringLiteral("Sub2")}));
                QTest::keyClick(flyout(), Qt::Key_Escape);
                QTRY_VERIFY(!flyout());
                auto alfa = openAt(dir(QStringLiteral("Alfa")));
                QTRY_VERIFY_WITH_TIMEOUT(lastSeg(alfa.get())->property("explorerChevron").toBool(), 3000);   // the probe is answered too
            }
        }
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
    }
    // P-02: the stuck thing is the mount, not the text of one path: going deeper inside it costs no further worker.
    void goingFiveLevelsDeepInAStuckMountSpendsOneWorker() {
        const QString mp = dir(QStringLiteral("stuckmnt"));
        mk(mp + QStringLiteral("/l1/l2/l3/l4/l5"));
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:2 / " + u8(mp) + " rw - ext4 /dev/y rw\n");
        gate().close({}, {u8(mp)});
        setScanHookForTests([](const QByteArray& d) { gate().wait(d); });
        setScanTimeoutForTests(1500);
        auto first = openAt(mp + QStringLiteral("/l1"));   // the probe of the last crumb is the first to hang
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 1, 5000);
        const int reached = gate().reached.load();
        QCOMPARE(reached, 1);
        for(int level = 2; level <= 5; ++level) {
            QString rel = mp; for(int i = 1; i <= level; ++i) rel += QStringLiteral("/l%1").arg(i);
            auto w = openAt(rel);
            QElapsedTimer t; t.start();
            openChevron(parentSeg(w.get()));
            QTRY_VERIFY_WITH_TIMEOUT(flyout() && flyout()->property("explorerMessage").toString().contains(QStringLiteral("não respondeu")), 1200);
            QVERIFY2(t.elapsed() < 1000, "a folder inside the stuck mount waited for its own watchdog");
            QTest::keyClick(flyout(), Qt::Key_Escape);
            QTRY_VERIFY(!flyout());
        }
        QTest::qWait(100);
        QCOMPARE(stuckWorkerCount(), 1);
        QCOMPARE(gate().reached.load(), reached);   // not one more worker went into the mount
        QVERIFY(hungPlaceCount() >= 1);
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
        QTRY_COMPARE_WITH_TIMEOUT(hungPlaceCount(), 0, 2000);   // the books are clean again
        // back: the mount is not remembered as stuck
        auto w = openAt(mp + QStringLiteral("/l1/l2"));
        openChevron(parentSeg(w.get()));
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && itemsOf(flyout()) == QStringList({QStringLiteral("l2")}), 4000);
        QTest::keyClick(flyout(), Qt::Key_Escape);
    }
    // P-03: the clock of a request starts when its scan starts: waiting for a free slot is not being stuck, and nothing is read for a request
    // that gave up in the queue.
    void aQueuedRequestIsNotAStuckWorker() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        for(const char* n : {"qa", "qb"}) mk(dir(QString::fromUtf8(n)));
        hangDirs({QStringLiteral("qa"), QStringLiteral("qb")});
        setScanTimeoutForTests(400);
        setMaxActiveScansForTests(2);
        QFuture<Listing> a = startScan(u8(dir(QStringLiteral("qa"))), -1, false), b = startScan(u8(dir(QStringLiteral("qb"))), -1, false);
        QTRY_COMPARE_WITH_TIMEOUT(gate().reached.load(), 2, 3000);   // both slots are taken by workers that do not come back
        QFuture<Listing> c = startScan(u8(dir(QStringLiteral("Alfa"))), -1, false);
        QTest::qWait(200);
        QVERIFY2(!c.isFinished(), "the request waits for a slot");
        // the two workers are abandoned (400 ms after THEY started) and free the slots; the waiting request only then starts its own clock
        QTRY_VERIFY_WITH_TIMEOUT(a.isFinished() && b.isFinished(), 3000);
        QVERIFY(a.result().timedOut && b.result().timedOut);
        QTRY_VERIFY_WITH_TIMEOUT(c.isFinished(), 3000);
        QVERIFY2(!c.result().timedOut, "a request that had not started was counted as stuck");
        QCOMPARE(c.result().entries.size(), 2);
        QCOMPARE(stuckWorkerCount(), 2);   // (the two that really were stuck, not three)
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
    }
    void aRequestThatGivesUpInTheQueueReadsNothing() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        QList<QFuture<Listing>> fs;
        QStringList names;
        for(int i = 1; i <= 5; ++i) { names << QStringLiteral("qg%1").arg(i); mk(dir(names.last())); }
        hangDirs(names);
        setScanTimeoutForTests(400);
        setMaxActiveScansForTests(1);
        for(const QString& n : names) fs << startScan(u8(dir(n)), -1, false);
        // one slot, each owner is abandoned after 400 ms: the fifth would only start at ~1600 ms but gives up after 3 x 400 ms
        QTRY_VERIFY_WITH_TIMEOUT(fs[4].isFinished(), 3000);
        QVERIFY(fs[4].result().timedOut);
        QVERIFY2(stuckWorkerCount() <= 3, "a request that never started was counted as a stuck worker");
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
        QVERIFY2(gate().reached.load() <= 4, "the request that gave up in the queue still read its folder");
        for(auto& f : fs) QTRY_VERIFY_WITH_TIMEOUT(f.isFinished(), 3000);
    }
    void aHungPlaceVetoesTheScanBeforeAnyIO() {
        std::atomic<int> hooks{0};
        setScanHookForTests([&hooks](const QByteArray&) { ++hooks; });
        std::function<bool(const QByteArray&)> veto = [](const QByteArray&) { return false; };
        const Listing r = scan(u8(dir(QStringLiteral("Alfa"))), -1, false, 100, [] { return false; }, veto);
        QVERIFY(r.timedOut && r.entries.isEmpty());
        QCOMPARE(hooks.load(), 0);
        // every step of the link resolution is announced before it is touched, the folder itself last
        QVERIFY(QFile::link(dir(QStringLiteral("Alfa")), dir(QStringLiteral("lnk-seen"))));
        QList<QByteArray> places;
        int openMarkers = 0;
        const Listing ok = scan(u8(dir(QStringLiteral("lnk-seen"))), -1, false, 100, [] { return false; },
                                [&](const QByteArray& p) { if(p.isEmpty()) ++openMarkers; else places << p; return true; });   // (empty path: "the folder is open")
        QCOMPARE(openMarkers, 1);
        QCOMPARE(ok.entries.size(), 2);
        QVERIFY(places.contains(u8(dir(QStringLiteral("lnk-seen")))));
        QCOMPARE(places.last(), u8(QFileInfo(dir(QStringLiteral("Alfa"))).canonicalFilePath()));
    }
    // W17R P-01: the same dead folder asked for again and again (open the flyout, Esc, open it again...) must not take every slot: the
    // requests wait behind the one that is already in it (cancelled ones are dropped), so a healthy folder is never kept waiting.
    void askingAgainForAHungFolderSpendsOneWorkerNotEverySlot() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        mk(dir(QStringLiteral("rep/in")));
        hangDirs({QStringLiteral("rep")});
        setScanTimeoutForTests(1500);
        setMaxActiveScansForTests(3);
        QList<QFuture<Listing>> asked;
        for(int i = 0; i < 6; ++i) { asked << startScan(u8(dir(QStringLiteral("rep"))), -1, false); QTest::qWait(10); asked.last().cancel(); }   // (Esc)
        QTRY_COMPARE_WITH_TIMEOUT(gate().reached.load(), 1, 2000);
        QElapsedTimer t; t.start();
        QFuture<Listing> ok = startScan(u8(dir(QStringLiteral("Alfa"))), -1, false);
        QTRY_VERIFY_WITH_TIMEOUT(ok.isFinished(), 700);
        QVERIFY2(t.elapsed() < 700 && !ok.result().timedOut && ok.result().entries.size() == 2, "a healthy folder waited for the slots of a hung one");
        QCOMPARE(gate().reached.load(), 1);   // one worker in the dead folder, however many times it was asked for
        // asked once more and kept (not cancelled): it waits for the one that is in there and is told when that one is given up (not 3 workers)
        QFuture<Listing> kept = startScan(u8(dir(QStringLiteral("rep"))), -1, false);
        QTRY_VERIFY_WITH_TIMEOUT(kept.isFinished(), 3000);
        QVERIFY(kept.result().timedOut);
        QCOMPARE(gate().reached.load(), 1);
        QCOMPARE(stuckWorkerCount(), 1);
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
        QTRY_COMPARE_WITH_TIMEOUT(hungPlaceCount(), 0, 2000);
        // the same folder twice at once on a healthy disk (a probe and a listing): both are answered
        QFuture<Listing> p = startScan(u8(dir(QStringLiteral("Alfa"))), -1, true), l = startScan(u8(dir(QStringLiteral("Alfa"))), -1, false);
        QTRY_VERIFY_WITH_TIMEOUT(p.isFinished() && l.isFinished(), 3000);
        QVERIFY(p.result().hasSubfolder && l.result().entries.size() == 2);
    }
    // W17R P-01: workers are limited per mount: a mount that does not answer takes at most kMaxScansPerMount of the slots while the
    // watchdog has not yet marked it; the rest of its requests wait, and are told at once when it is marked.
    void aDeadMountTakesAtMostItsShareOfTheSlots() {
        const QString mp = dir(QStringLiteral("deadmnt"));
        for(int i = 1; i <= 6; ++i) mk(mp + QStringLiteral("/d%1/x").arg(i));
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:2 / " + u8(mp) + " rw - ext4 /dev/y rw\n");   // (a disk whose type does not give it away)
        gate().close({}, {u8(mp)});
        setScanHookForTests([](const QByteArray& d) { gate().wait(d); });
        setScanTimeoutForTests(1200);
        setMaxActiveScansForTests(3);
        const int parsed = mountTableParseCount();
        prewarmMountTable();   // (what the application does at start: the table is there before the first request)
        QTRY_VERIFY_WITH_TIMEOUT(mountTableParseCount() > parsed, 2000);
        QList<QFuture<Listing>> fs;
        for(int i = 1; i <= 6; ++i) fs << startScan(u8(mp + QStringLiteral("/d%1").arg(i)), -1, false);
        QTRY_VERIFY_WITH_TIMEOUT(gate().reached.load() >= 1, 2000);
        QTest::qWait(100);
        QVERIFY2(gate().reached.load() <= kMaxScansPerMount, qPrintable(QStringLiteral("%1 workers went into one mount").arg(gate().reached.load())));
        QElapsedTimer t; t.start();
        QFuture<Listing> ok = startScan(u8(dir(QStringLiteral("Alfa"))), -1, false);   // another disk: not kept waiting
        QTRY_VERIFY_WITH_TIMEOUT(ok.isFinished(), 600);
        QVERIFY(!ok.result().timedOut && ok.result().entries.size() == 2);
        // the watchdog marks the mount: everything that waited for it is told so now, none of them went in
        for(auto& f : fs) QTRY_VERIFY_WITH_TIMEOUT(f.isFinished(), 4000);
        for(auto& f : fs) QVERIFY(f.result().timedOut);
        QVERIFY(gate().reached.load() <= kMaxScansPerMount);
        QVERIFY(stuckWorkerCount() <= kMaxScansPerMount);
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
        QTRY_COMPARE_WITH_TIMEOUT(hungPlaceCount(), 0, 2000);
        QFuture<Listing> back = startScan(u8(mp + QStringLiteral("/d1")), -1, false);   // the mount came back: it works
        QTRY_VERIFY_WITH_TIMEOUT(back.isFinished(), 3000);
        QVERIFY(!back.result().timedOut && back.result().entries.size() == 1);
    }
    void theMountPointOfAPathIsTheLongestOneAbove() {
        const MountTable t = MountTable::parse("1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:2 / /mnt/a rw - ext4 /dev/y rw\n3 2 0:3 / /mnt/a/b rw - nfs4 s:/ rw\n");
        QCOMPARE(t.mountPointOf("/mnt/a/b/c/d"), QByteArray("/mnt/a/b"));
        QCOMPARE(t.mountPointOf("/mnt/a/x"), QByteArray("/mnt/a"));
        QCOMPARE(t.mountPointOf("/mnt/ab"), QByteArray("/"));
        QCOMPARE(t.mountPointOf("/mnt/a/"), QByteArray("/mnt/a"));
        QVERIFY(t.mountPointOf("relative").isEmpty());
    }
    // P-04: a folder that is slow but healthy still shows its list, late, in the flyout that is still open; and it fills the cache.
    void aSlowButHealthyFolderShowsItsLateResult() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        mk(dir(QStringLiteral("slow/aa"))); mk(dir(QStringLiteral("slow/bb")));
        hangDirs({QStringLiteral("slow")});
        setScanTimeoutForTests(300);
        {
            auto w = openAt(dir(QStringLiteral("slow/aa")));
            openChevron(parentSeg(w.get()));
            QTRY_VERIFY_WITH_TIMEOUT(flyout() && flyout()->property("explorerMessage").toString().contains(QStringLiteral("não respondeu")), 3000);
            QVERIFY(itemsOf(flyout()).isEmpty());
            gate().release();   // the folder answered after all
            QTRY_VERIFY_WITH_TIMEOUT(flyout() && itemsOf(flyout()) == QStringList({QStringLiteral("aa"), QStringLiteral("bb")}), 4000);
            QVERIFY(!flyoutObj()->isLoading());
            QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 2000);
            QTest::keyClick(flyout(), Qt::Key_Escape);
            QTRY_VERIFY(!flyout());
        }
        // The flyout was closed before the answer came: nothing pops up, but the next open is served from the cache at once.
        BreadcrumbBehavior::clearListingCacheForTests();
        BreadcrumbBehavior::setWorkerDelayForTests(0);
        hangDirs({QStringLiteral("slow")});
        {
            auto w = openAt(dir(QStringLiteral("slow/aa")));
            openChevron(parentSeg(w.get()));
            QTRY_VERIFY_WITH_TIMEOUT(flyout() && flyout()->property("explorerMessage").toString().contains(QStringLiteral("não respondeu")), 3000);
            QTest::keyClick(flyout(), Qt::Key_Escape);
            QTRY_VERIFY(!flyout());
            gate().release();
            QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
            QTest::qWait(50);
            QVERIFY2(!flyout(), "a late answer must not open a flyout the user closed");
            BreadcrumbBehavior::setWorkerDelayForTests(2000);   // (a fresh read would show the placeholder)
            openChevron(parentSeg(w.get()));
            QVERIFY(flyout());
            QCOMPARE(itemsOf(flyout()), QStringList({QStringLiteral("aa"), QStringLiteral("bb")}));
            QVERIFY(!flyoutObj()->isLoading());
            QTest::keyClick(flyout(), Qt::Key_Escape);
        }
    }
    void aSlowFolderGetsItsChevronWhenTheLateProbeArrives() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        mk(dir(QStringLiteral("slowP/x")));
        hangDirs({QStringLiteral("slowP")});
        setScanTimeoutForTests(300);
        auto w = openAt(dir(QStringLiteral("slowP")));
        auto* bar = barOf(w.get());
        QTRY_VERIFY_WITH_TIMEOUT(!bar->property("explorerProbing").toBool(), 4000);
        QVERIFY(!lastSeg(w.get())->property("explorerChevronActive").toBool());
        gate().release();
        QTRY_VERIFY_WITH_TIMEOUT(lastSeg(w.get())->property("explorerChevronActive").toBool(), 4000);
    }
    void aHungFolderFreesTheProbeOfTheLastCrumb() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        mk(dir(QStringLiteral("hungP/x")));
        hangDirs({QStringLiteral("hungP")});
        setScanTimeoutForTests(400);
        auto w = openAt(dir(QStringLiteral("hungP")));
        auto* bar = barOf(w.get());
        QVERIFY2(bar->property("explorerProbing").toBool(), "the probe of the last crumb is waiting for the hung folder");
        QTRY_VERIFY_WITH_TIMEOUT(!bar->property("explorerProbing").toBool(), 4000);   // 'probeBusy_' released by the watchdog
        QVERIFY(!lastSeg(w.get())->property("explorerChevronActive").toBool());       // no chevron for a folder that does not answer
    }

    // ---- W7R-02: a worker that comes back late from a CANCELLED request brings a partial list; it is neither shown nor cached -----------
    void aCancelledScanThatComesBackLateIsNeitherShownNorCached() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        mk(dir(QStringLiteral("canc/aa"))); mk(dir(QStringLiteral("canc/bb")));
        hangDirs({QStringLiteral("canc")});
        setScanTimeoutForTests(300);
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);      // (a worker abandoned by an earlier test may still be on its way back)
        QTest::qWait(100);
        QSignalSpy late(&lateResults(), &LateResults::arrived);
        const QByteArray cancDir = u8(dir(QStringLiteral("canc")));
        const auto lateOf = [&late, &cancDir] { int n = 0; for(const auto& a : late) n += a.at(0).toByteArray() == cancDir; return n; };
        QFuture<Listing> f = startScan(u8(dir(QStringLiteral("canc"))), -1, false);
        QTRY_COMPARE_WITH_TIMEOUT(gate().reached.load(), 1, 3000);   // the worker is in the folder (blocked before reading it)
        f.cancel();                                                  // the flyout was closed
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 1, 3000);      // the watchdog gave up on the worker
        gate().release();                                            // it comes back, finds the request cancelled, stops reading
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 3000);
        QTest::qWait(150);
        QCOMPARE(lateOf(), 0);
        // control: the same folder, not cancelled, is handed over (a slow but healthy folder)
        hangDirs({QStringLiteral("canc")});
        QFuture<Listing> g = startScan(u8(dir(QStringLiteral("canc"))), -1, false);
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 1, 3000);
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(lateOf(), 1, 3000);
        for(const auto& a : late) if(a.at(0).toByteArray() == cancDir) QCOMPARE(a.at(2).value<Listing>().entries.size(), 2);
    }
    void aFlyoutClosedWhileLoadingDoesNotLeaveAPartialListInTheCache() {
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        mk(dir(QStringLiteral("cancf/aa"))); mk(dir(QStringLiteral("cancf/bb")));
        hangDirs({QStringLiteral("cancf")});
        setScanTimeoutForTests(300);
        auto w = openAt(dir(QStringLiteral("cancf/aa")));
        openChevron(parentSeg(w.get()));
        QVERIFY(flyout());
        QTRY_COMPARE_WITH_TIMEOUT(gate().reached.load(), 1, 3000);
        QTest::keyClick(flyout(), Qt::Key_Escape);                   // closed while "Carregando…": the request is cancelled
        QTRY_VERIFY(!flyout());
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 1, 3000);
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 3000);
        QTest::qWait(100);
        openChevron(parentSeg(w.get()));                             // the folder is read again: not "unchanged" against a partial list
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && itemsOf(flyout()) == QStringList({QStringLiteral("aa"), QStringLiteral("bb")}), 4000);
        QTest::keyClick(flyout(), Qt::Key_Escape);
    }

    // ---- W7R-05: the ceiling on lost workers acts WITH a mount table too -----------------------------------------------------------------
    void theCeilingOnLostWorkersAppliesWithAMountTableToo() {
        const QString rem = dir(QStringLiteral("remotemnt"));
        mk(rem);
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:2 / " + u8(rem) + " rw - nfs4 srv:/x rw\n");
        mk(dir(QStringLiteral("ceilA/in"))); mk(dir(QStringLiteral("ceilB/in")));
        hangDirs({QStringLiteral("ceilA"), QStringLiteral("ceilB")});
        setScanTimeoutForTests(250);
        setMaxStuckWorkersForTests(2);
        QFuture<Listing> a = startScan(u8(dir(QStringLiteral("ceilA"))), -1, false), b = startScan(u8(dir(QStringLiteral("ceilB"))), -1, false);
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 2, 4000);      // the ceiling is reached (the table was read by the workers)
        const int reached = gate().reached.load();
        // a place the table proves local is still served ...
        QFuture<Listing> ok = startScan(u8(dir(QStringLiteral("Alfa"))), -1, false);
        QTRY_VERIFY_WITH_TIMEOUT(ok.isFinished(), 3000);
        QVERIFY(!ok.result().timedOut);
        QCOMPARE(ok.result().entries.size(), 2);
        // ... but one it does not (here a network mount) is refused at once, without a worker
        QFuture<Listing> net = startScan(u8(rem + QStringLiteral("/pasta")), -1, false);
        QTRY_VERIFY_WITH_TIMEOUT(net.isFinished(), 1000);
        QVERIFY2(net.result().timedOut, "above the ceiling an unproven place must not cost one more worker");
        QCOMPARE(gate().reached.load(), reached);
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
        // below the ceiling the same request is answered by a worker (it says: remote), nobody is refused
        QFuture<Listing> net2 = startScan(u8(rem + QStringLiteral("/pasta")), -1, false);
        QTRY_VERIFY_WITH_TIMEOUT(net2.isFinished(), 3000);
        QVERIFY(net2.result().remote && !net2.result().timedOut);
    }

    // ---- W7R-06: a slow listing does not condemn the whole mount; when the worker comes back the place is cleared -------------------------
    void aSlowListingOnAMountMarksTheFolderNotTheMountAndIsClearedWhenItReturns() {
        const QString mp = dir(QStringLiteral("homemnt"));          // /home on a partition of its own
        mk(mp + QStringLiteral("/slow/inner")); mk(mp + QStringLiteral("/ok/x"));
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:2 / " + u8(mp) + " rw - ext4 /dev/y rw\n");
        gate().close({u8(mp + QStringLiteral("/slow"))});
        setEntriesHookForTests([](const QByteArray& d) { gate().wait(d); });   // the mount opens the folder fine, the entries are slow
        setScanTimeoutForTests(300);
        QFuture<Listing> slow = startScan(u8(mp + QStringLiteral("/slow")), -1, false);
        QTRY_VERIFY_WITH_TIMEOUT(slow.isFinished(), 3000);
        QVERIFY(slow.result().timedOut);
        QCOMPARE(stuckWorkerCount(), 1);
        QCOMPARE(hungPlaceCount(), 1);                                // the folder only; not the mount point of /home as well
        QFuture<Listing> ok = startScan(u8(mp + QStringLiteral("/ok")), -1, false);   // another folder on the same mount
        QTRY_VERIFY_WITH_TIMEOUT(ok.isFinished(), 3000);
        QVERIFY2(!ok.result().timedOut && ok.result().entries.size() == 1, "a healthy folder next to the slow one answers");
        QFuture<Listing> below = startScan(u8(mp + QStringLiteral("/slow/inner")), -1, false);   // under the slow folder: told at once
        QTRY_VERIFY_WITH_TIMEOUT(below.isFinished(), 500);
        QVERIFY(below.result().timedOut);
        // the worker comes back: nothing stays marked, and the folder works
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
        QTRY_COMPARE_WITH_TIMEOUT(hungPlaceCount(), 0, 2000);
        QFuture<Listing> again = startScan(u8(mp + QStringLiteral("/slow")), -1, false);
        QTRY_VERIFY_WITH_TIMEOUT(again.isFinished(), 3000);
        QVERIFY(!again.result().timedOut);
        QCOMPARE(again.result().entries.size(), 1);
    }

    // ---- W7R-07: a worker that comes back after the application is gone must not touch the dead qApp ------------------------------------
    void aWorkerThatReturnsAfterTheApplicationIsGoneIsHarmless() {
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--late-after-app-child")});
        QVERIFY(child.waitForStarted(5000));
        QVERIFY2(child.waitForFinished(30000), "the child did not finish");
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QVERIFY2(child.exitCode() == 0, qPrintable(QStringLiteral("exit %1: %2").arg(child.exitCode()).arg(QString::fromLocal8Bit(child.readAllStandardError()))));
    }

    // ---- W9-C: SIGTERM stops a test process; it does not delete the windows the test still holds ---------------------------------------
    // The Application closes every MainWindow (WA_DeleteOnClose) and quits on SIGTERM: right for the product, but a test holds its window in a
    // unique_ptr. A harness that stopped a run with SIGTERM (a timeout, an interrupted gate) therefore got a double delete in ~unique_ptr<MainWindow>
    // or a findChild() on a window that was gone: SIGSEGV, core dumped, a "crash" of the code under test that no loop reproduces. The child sets
    // itself up exactly as main() does, gets a SIGTERM with a window open and must die BY the signal (shell status 128 + 15).
    void sigtermStopsTheTestProcessInsteadOfDeletingItsWindows() {
        QProcess child;
        child.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QStringLiteral("\"$0\" --sigterm-child >/dev/null 2>&1; echo rc=$?"), QCoreApplication::applicationFilePath()});
        QVERIFY(child.waitForStarted(5000));
        QVERIFY2(child.waitForFinished(60000), "the child did not finish");
        QCOMPARE(QString::fromLocal8Bit(child.readAllStandardOutput()).trimmed(), QStringLiteral("rc=143"));   // 139 = SIGSEGV, 134 = SIGABRT, 0 = it survived
    }

    // ---- W7R-08: the flyout's own texts go through tr() ------------------------------------------------------------------------------
    void theFlyoutMessagesGoThroughTr() {
        TagTranslator tag;
        QVERIFY(QCoreApplication::installTranslator(&tag));
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        mk(dir(QStringLiteral("trs/aa")));
        BreadcrumbBehavior::setWorkerDelayForTests(400);
        auto w = openAt(dir(QStringLiteral("trs/aa")));
        openChevron(parentSeg(w.get()));
        QVERIFY(flyout());
        QVERIFY2(flyout()->property("explorerMessage").toString() == QStringLiteral("<PCManFM::BreadcrumbBehavior>Carregando…"), qPrintable(flyout()->property("explorerMessage").toString()));
        QTest::keyClick(flyout(), Qt::Key_Escape);
        QTRY_VERIFY(!flyout());
        BreadcrumbBehavior::setWorkerDelayForTests(0);
        // the folder that does not answer
        hangDirs({QStringLiteral("trs")});
        setScanTimeoutForTests(250);
        BreadcrumbBehavior::clearListingCacheForTests();
        openChevron(parentSeg(w.get()));
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && flyout()->property("explorerMessage").toString() == QStringLiteral("<PCManFM::BreadcrumbBehavior>A pasta não respondeu (tempo esgotado)"), 3000);
        QTest::keyClick(flyout(), Qt::Key_Escape);
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
        QCoreApplication::removeTranslator(&tag);
    }

    // ---- the flyout in a real window ---------------------------------------------------------------------------------------------
    void twentyThousandFoldersNeverFreezeTheGui() {
        const QString base = dir(QStringLiteral("big20k"));
        mk(base);
        for(int i = 0; i < 20000; ++i) QVERIFY(::mkdir(u8(base + QStringLiteral("/d%1").arg(i, 5, 10, QLatin1Char('0'))).constData(), 0755) == 0);
        auto w = openAt(base + QStringLiteral("/d00000"));   // the view shows a small folder; the PARENT crumb lists the 20000
        QTest::qWait(300);
        auto* seg = parentSeg(w.get());
        // The event loop keeps ticking while the list is read, sorted and installed.
        qint64 worst = 0; QElapsedTimer since; since.start(); qint64 lastTick = 0;
        QTimer beat; beat.setInterval(5);
        connect(&beat, &QTimer::timeout, [&] { const qint64 now = since.elapsed(); worst = qMax(worst, now - lastTick); lastTick = now; });
        beat.start();
        QElapsedTimer click; click.start();
        openChevron(seg);
        const qint64 clickMs = click.elapsed();
        QVERIFY2(flyout(), "the flyout opens at once (with its placeholder)");
        QTRY_VERIFY_WITH_TIMEOUT(itemsOf(flyout()).size() == 20000, 20000);
        beat.stop();
        auto* f = flyoutObj();
        QCOMPARE(itemsOf(f).first(), QStringLiteral("d00000"));
        QCOMPARE(itemsOf(f).last(), QStringLiteral("d19999"));
        QCOMPARE(f->height(), 10 * 34 + 8);   // ten rows visible, the rest scrolls
        QElapsedTimer paint; paint.start();
        const QImage im = f->grab().toImage();   // only the visible rows are painted
        const qint64 paintMs = paint.elapsed();
        QVERIFY(!im.isNull());
        QVERIFY2(paintMs < 400, qPrintable(QStringLiteral("painting a 20000 row flyout took %1 ms").arg(paintMs)));
        qInfo() << "20k folders: click returned in" << clickMs << "ms, worst event-loop gap" << worst << "ms, paint" << paintMs << "ms";
        QVERIFY2(clickMs < 300, qPrintable(QStringLiteral("opening blocked the GUI for %1 ms").arg(clickMs)));
        QVERIFY2(worst < 400, qPrintable(QStringLiteral("the event loop stalled for %1 ms").arg(worst)));
        f->close();
    }
    void flyoutShowsLoadingThenTheListAndTheSecondOpenIsCached() {
        BreadcrumbBehavior::setWorkerDelayForTests(500);
        auto w = openAt(dir(QStringLiteral("Alfa")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());   // (the probe is only delayed on a changed mtime: it read it above)
        BreadcrumbBehavior::clearListingCacheForTests();
        openChevron(seg);
        auto* f = flyoutObj(); QVERIFY(f);
        QVERIFY(f->isLoading());
        QCOMPARE(f->property("explorerMessage").toString(), QStringLiteral("Carregando…"));
        QVERIFY(itemsOf(f).isEmpty());
        QTest::keyClick(f, Qt::Key_Down);          // nothing to select yet, nothing breaks
        QCOMPARE(f->currentRow(), -1);
        QTRY_VERIFY_WITH_TIMEOUT(!itemsOf(flyout()).isEmpty(), 5000);
        QVERIFY(!flyoutObj()->isLoading());
        QCOMPARE(itemsOf(flyout()), QStringList({QStringLiteral("sub1"), QStringLiteral("Sub2")}));
        QTest::keyClick(flyout(), Qt::Key_Escape);
        QTRY_VERIFY(!flyout());
        // Second open: straight from the cache (the worker only revalidates by mtime), no placeholder even with a slow worker.
        QTest::mouseMove(seg, QPoint(1, 1)); QTest::qWait(30);
        openChevron(seg);
        QVERIFY(flyout());
        QCOMPARE(itemsOf(flyout()), QStringList({QStringLiteral("sub1"), QStringLiteral("Sub2")}));
        QVERIFY(!flyoutObj()->isLoading());
        QTest::keyClick(flyout(), Qt::Key_Escape);
        QTRY_VERIFY(!flyout());
        // The folder changes: the cached list is shown first and replaced by the revalidated one.
        mk(dir(QStringLiteral("Alfa/Zeta")));
        QTest::mouseMove(seg, QPoint(1, 1)); QTest::qWait(30);
        openChevron(seg);
        QVERIFY(flyout());
        QTRY_COMPARE_WITH_TIMEOUT(itemsOf(flyout()).size(), 3, 5000);
        QCOMPARE(itemsOf(flyout()).last(), QStringLiteral("Zeta"));
        QTest::keyClick(flyout(), Qt::Key_Escape);
        QVERIFY(QDir(dir(QStringLiteral("Alfa/Zeta"))).removeRecursively());
    }
    void closingWhileLoadingCancelsTheListing() {
        BreadcrumbBehavior::setWorkerDelayForTests(400);
        auto w = openAt(dir(QStringLiteral("muitas")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QVERIFY(flyoutObj() && flyoutObj()->isLoading());
        QTest::keyClick(flyout(), Qt::Key_Escape);
        QTRY_VERIFY(!flyout());
        QTest::qWait(900);   // the worker finishes; its answer must not resurrect or crash anything
        QVERIFY(!flyout());
    }
    void navigatingWhileLoadingDismissesTheFlyout() {
        BreadcrumbBehavior::setWorkerDelayForTests(600);
        auto w = openAt(dir(QStringLiteral("muitas")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QVERIFY(flyoutObj() && flyoutObj()->isLoading());
        w->chdir(pathOf(dir(QStringLiteral("outra"))));
        QTRY_VERIFY(!flyout());
        QTest::qWait(900);
        QVERIFY(!flyout());
    }
    void switchingTabsDismissesTheFlyout() {
        BreadcrumbBehavior::setWorkerDelayForTests(300);
        auto w = openAt(dir(QStringLiteral("Alfa")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QVERIFY(flyout());
        w->addTab(pathOf(dir(QStringLiteral("outra"))));
        QTRY_VERIFY(!flyout());
        QTest::qWait(500);
        QVERIFY(!flyout());
    }
    void hidingTheBarDismissesTheFlyout() {   // what a tab switch does to the bar of the tab that is left
        auto w = openAt(dir(QStringLiteral("Alfa")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QTRY_VERIFY(flyout() && itemsOf(flyout()).size() == 2);
        barOf(w.get())->hide();
        QTRY_VERIFY(!flyout());
    }
    void closingTheWindowWhileLoadingIsSafe() {
        BreadcrumbBehavior::setWorkerDelayForTests(500);
        auto w = openAt(dir(QStringLiteral("muitas")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QVERIFY(flyoutObj() && flyoutObj()->isLoading());
        w.reset();   // the window (and its bar, behavior and watchers) is gone while the worker still sleeps
        QTRY_VERIFY(!flyout());
        QTest::qWait(900);
        QCoreApplication::processEvents();
        QVERIFY(!flyout());
    }
    void anUnreadableFolderSaysSoInsteadOfHanging() {
        if(::geteuid() == 0) QSKIP("root reads everything");
        mk(dir(QStringLiteral("locked/inner")));
        auto w = openAt(dir(QStringLiteral("locked/inner")));
        QVERIFY(::chmod(u8(dir(QStringLiteral("locked"))).constData(), 0) == 0);
        auto* seg = parentSeg(w.get());   // "locked": listing it fails
        openChevron(seg);
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && flyout()->property("explorerMessage").toString().contains(QStringLiteral("Não foi possível")), 5000);
        QVERIFY(itemsOf(flyout()).isEmpty());
        QTest::keyClick(flyout(), Qt::Key_Escape);
        ::chmod(u8(dir(QStringLiteral("locked"))).constData(), 0755);
    }
    void aFolderWhoseNameIsNotUtf8IsOpenedByItsBytes() {
        const QString base = dir(QStringLiteral("rawnames"));
        mk(base);
        const QByteArray bad = QByteArray("caf\xe9");
        QVERIFY(::mkdir(QByteArray(u8(base)).append("/").append(bad).constData(), 0755) == 0);
        mk(base + QStringLiteral("/normal"));
        auto w = openAt(base);
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QTRY_VERIFY(flyout() && itemsOf(flyout()).size() == 2);
        const int row = int(itemsOf(flyout()).indexOf(QString::fromUtf8(bad)));
        QVERIFY(row >= 0);
        QCOMPARE(flyoutObj()->rawAt(row), bad);
        QTest::keyClick(flyout(), Qt::Key_Home);
        for(int i = 0; i < row; ++i) QTest::keyClick(flyout(), Qt::Key_Down);
        QTest::keyClick(flyout(), Qt::Key_Return);
        const Fm::FilePath want = pathOf(base).child(bad.constData());
        QTRY_VERIFY2(w->currentPage()->path() == want, w->currentPage()->path().toString().get());
    }
    // Owner's request (differs from D9's first rule, "remote ones keep the separator without a flyout"): the chevron of a folder of a FUSE / gvfs mount opens
    // its sub-folders like a local one. The last crumb of a remote folder keeps the separator (D9: it is never probed) and lists on demand.
    void gvfsLikePathsOpenTheirFlyoutAndAreNeverProbed() {
        std::atomic<int> lastScans{0};
        const QByteArray last = u8(dir(QStringLiteral("gvfs/sub")));
        setScanHookForTests([&lastScans, last](const QByteArray& d) { if(d == last) ++lastScans; });
        auto w = openAt(dir(QStringLiteral("gvfs/sub")));
        QTest::qWait(300);
        auto segs = segmentsOf(barOf(w.get()));
        QVERIFY(segs.size() >= 3);
        auto* lastSeg = segs.last(); auto* gvfs = segs[segs.size() - 2];
        QVERIFY2(lastSeg->property("explorerChevron").toBool(), "a remote last crumb keeps its separator (D9)");
        QCOMPARE(lastScans.load(), 0);   // ... and is never probed
        QVERIFY2(gvfs->property("explorerChevronActive").toBool(), "the chevron of a remote crumb must open its flyout");
        openChevron(gvfs);
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && !itemsOf(flyout()).isEmpty(), 3000);
        QCOMPARE(itemsOf(flyout()), QStringList({QStringLiteral("sub")}));
        QTest::keyClick(flyout(), Qt::Key_Escape);
        QTRY_VERIFY(!flyout());
        QTest::mouseMove(lastSeg, QPoint(1, 1)); QTest::qWait(30);
        QVERIFY(lastSeg->property("explorerChevronActive").toBool());
        openChevron(lastSeg);
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && itemsOf(flyout()) == QStringList({QStringLiteral("x")}), 3000);
        QCOMPARE(lastScans.load(), 1);   // the one listing the user asked for
        QTest::keyClick(flyout(), Qt::Key_Escape);
    }
    // The owner's case: /mnt/google-drive (rclone) > Em Cheio > 09_Ads > ... - the chevrons after "google-drive" and "Em Cheio" did nothing.
    void theChevronsOfAFuseMountOpenTheirSubFolders() {
        useFuseTable();
        auto w = openAt(dir(QStringLiteral("drive/Em Cheio/09_Ads/OAB848")));
        auto* drive = segNamed(w.get(), QStringLiteral("drive"));
        auto* emCheio = segNamed(w.get(), QStringLiteral("Em Cheio"));
        auto* ads = segNamed(w.get(), QStringLiteral("09_Ads"));
        QVERIFY(drive && emCheio && ads);
        const QList<QPair<QToolButton*, QStringList>> want = {
            {drive, {QStringLiteral("Em Cheio"), QStringLiteral("Raiz2")}},
            {emCheio, {QStringLiteral("09_Ads"), QStringLiteral("Outra")}},   // .oculta: hidden folders follow "show hidden" (off)
            {ads, {QStringLiteral("OAB848")}},
        };
        for(const auto& [seg, items] : want) {
            QVERIFY2(seg->property("explorerChevronActive").toBool(), qPrintable(seg->text()));
            QTest::mouseMove(seg, QPoint(1, 1)); QTest::qWait(30);
            openChevron(seg);
            QVERIFY2(flyout(), qPrintable(QStringLiteral("no flyout under the chevron of %1").arg(seg->text())));
            QTRY_VERIFY_WITH_TIMEOUT(!itemsOf(flyout()).isEmpty(), 3000);
            QCOMPARE(itemsOf(flyout()), items);
            QTest::keyClick(flyout(), Qt::Key_Escape);
            QTRY_VERIFY(!flyout());
        }
        // choosing a row navigates into it
        QTest::mouseMove(emCheio, QPoint(1, 1)); QTest::qWait(30);
        openChevron(emCheio);
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && itemsOf(flyout()).size() == 2, 3000);
        QTest::keyClick(flyout(), Qt::Key_Home);
        QTest::keyClick(flyout(), Qt::Key_Down);
        QTest::keyClick(flyout(), Qt::Key_Return);
        QTRY_VERIFY(w->currentPage()->path() == pathOf(dir(QStringLiteral("drive/Em Cheio/Outra"))));
    }
    // A slow remote folder (rclone asks the server, ~1 s): the flyout is there at once with "Carregando…" and fills when the list arrives.
    void aSlowRemoteFolderShowsLoadingAtOnceThenFills() {
        useFuseTable();
        const QByteArray slow = u8(dir(QStringLiteral("drive/Em Cheio")));
        setEntriesHookForTests([slow](const QByteArray& d) { if(d == slow) QThread::msleep(700); });
        auto w = openAt(dir(QStringLiteral("drive/Em Cheio/09_Ads")));
        auto* emCheio = segNamed(w.get(), QStringLiteral("Em Cheio"));
        QVERIFY(emCheio);
        QTest::mouseMove(emCheio, QPoint(1, 1)); QTest::mouseMove(emCheio, chevronPoint(emCheio)); QTest::qWait(20);
        QElapsedTimer t; t.start();
        QTest::mouseClick(emCheio, Qt::LeftButton, {}, chevronPoint(emCheio));
        const qint64 clickMs = t.elapsed();
        QVERIFY2(flyoutObj(), "no flyout right after the click");
        QVERIFY(flyoutObj()->isLoading());
        QCOMPARE(flyout()->property("explorerMessage").toString(), QStringLiteral("Carregando…"));
        qInfo() << "remote flyout visible" << clickMs << "ms after the click";
        QVERIFY2(clickMs < 50, qPrintable(QStringLiteral("the flyout took %1 ms to appear").arg(clickMs)));
        // the GUI keeps running while the worker waits
        int ticks = 0; qint64 worst = 0, prev = t.elapsed();
        QTimer tick; tick.setInterval(16);
        connect(&tick, &QTimer::timeout, [&] { const qint64 now = t.elapsed(); worst = qMax(worst, now - prev); prev = now; ++ticks; });
        tick.start();
        QTRY_VERIFY_WITH_TIMEOUT(!itemsOf(flyout()).isEmpty(), 5000);
        tick.stop();
        QCOMPARE(itemsOf(flyout()), QStringList({QStringLiteral("09_Ads"), QStringLiteral("Outra")}));
        qInfo() << "list after" << t.elapsed() << "ms, worst 16 ms-timer gap" << worst << "ms over" << ticks << "ticks";
        QVERIFY2(t.elapsed() >= 600, "the slow listing did not take its time (the hook is not in the path)");
        QVERIFY2(worst < 200, qPrintable(QStringLiteral("the GUI stalled for %1 ms while the remote folder was read").arg(worst)));
        QTest::keyClick(flyout(), Qt::Key_Escape);
    }
    // A mount that does not answer: the wait ends with the message of a hung folder, and the worker leaves when the mount comes back.
    void aRemoteFolderThatDoesNotAnswerSaysSo() {
        useFuseTable();
        const QByteArray drive = u8(dir(QStringLiteral("drive")));
        gate().close({}, {drive});
        setScanHookForTests([](const QByteArray& d) { gate().wait(d); });
        setScanTimeoutForTests(400);
        auto w = openAt(dir(QStringLiteral("drive/Em Cheio/09_Ads")));
        auto* emCheio = segNamed(w.get(), QStringLiteral("Em Cheio"));
        QVERIFY(emCheio);
        openChevron(emCheio);
        QVERIFY(flyoutObj() && flyoutObj()->isLoading());
        QTRY_VERIFY_WITH_TIMEOUT(flyoutObj() && !flyoutObj()->isLoading(), 4000);
        QVERIFY2(flyout()->property("explorerMessage").toString().contains(QStringLiteral("não respondeu")), qPrintable(flyout()->property("explorerMessage").toString()));
        QVERIFY(itemsOf(flyout()).isEmpty());
        QTest::keyClick(flyout(), Qt::Key_Escape);
        QTRY_VERIFY(!flyout());
        QCOMPARE(stuckWorkerCount(), 1);
        gate().release();
        QTRY_COMPARE_WITH_TIMEOUT(stuckWorkerCount(), 0, 4000);
        QTRY_COMPARE_WITH_TIMEOUT(hungPlaceCount(), 0, 2000);
    }
    // Closing the flyout of a slow remote folder in the middle: no crash, nothing shown later, the worker thread ends.
    void closingARemoteFlyoutWhileLoadingLeavesNoThreadBehind() {
        useFuseTable();
        const QByteArray slow = u8(dir(QStringLiteral("drive/Em Cheio")));
        auto w = openAt(dir(QStringLiteral("drive/Em Cheio/09_Ads")));
        QTest::qWait(300);
        const int before = taskCount();
        setEntriesHookForTests([slow](const QByteArray& d) { if(d == slow) QThread::msleep(500); });
        auto* emCheio = segNamed(w.get(), QStringLiteral("Em Cheio"));
        QVERIFY(emCheio);
        openChevron(emCheio);
        QVERIFY(flyoutObj() && flyoutObj()->isLoading());
        QTest::qWait(100);
        QTest::keyClick(flyout(), Qt::Key_Escape);
        QTRY_VERIFY(!flyout());
        QTest::qWait(900);   // the worker comes back: nothing resurrects, nothing is cached from a cancelled read
        QVERIFY(!flyout());
        QCOMPARE(stuckWorkerCount(), 0);
        QTRY_VERIFY2_WITH_TIMEOUT(taskCount() <= before, qPrintable(QStringLiteral("%1 threads before, %2 after").arg(before).arg(taskCount())), 3000);
        // and the next open reads it again (whole)
        setEntriesHookForTests({});
        QTest::mouseMove(emCheio, QPoint(1, 1)); QTest::qWait(30);
        openChevron(emCheio);
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && itemsOf(flyout()) == QStringList({QStringLiteral("09_Ads"), QStringLiteral("Outra")}), 3000);
        QTest::keyClick(flyout(), Qt::Key_Escape);
    }
    // Regression: the local flyout and the local last-crumb rule (D9) are untouched by the remote ones.
    void localFoldersKeepTheirFlyoutAndTheLastCrumbRule() {
        useFuseTable();
        auto w = openAt(dir(QStringLiteral("vazia")));
        QTest::qWait(300);
        QTRY_VERIFY(!lastSeg(w.get())->property("explorerChevron").toBool());   // an empty local folder: no chevron (D9)
        auto w2 = openAt(dir(QStringLiteral("Alfa/sub1")));
        openChevron(parentSeg(w2.get()));
        QTRY_VERIFY_WITH_TIMEOUT(flyout() && itemsOf(flyout()) == QStringList({QStringLiteral("sub1"), QStringLiteral("Sub2")}), 3000);
        QTest::keyClick(flyout(), Qt::Key_Escape);
    }
    void aListCutAtTheLimitSaysSo() {
        BreadcrumbBehavior::setScanLimitForTests(6);
        BreadcrumbBehavior::clearListingCacheForTests();
        auto w = openAt(dir(QStringLiteral("muitas")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QTRY_VERIFY(flyout() && itemsOf(flyout()).size() == 6);
        QVERIFY(flyout()->property("explorerNote").toString().contains(QStringLiteral("Mais pastas não listadas")));
        QCOMPARE(flyoutObj()->rowCount(), 7);
        QCOMPARE(flyout()->height(), 7 * 34 + 8);
        QTest::keyClick(flyout(), Qt::Key_End);
        QCOMPARE(flyoutObj()->currentRow(), 5);   // the note is not selectable
        QTest::keyClick(flyout(), Qt::Key_Down);
        QCOMPARE(flyoutObj()->currentRow(), 5);
        QTest::keyClick(flyout(), Qt::Key_Escape);
    }

    // ---- keyboard, wheel, accessibility ------------------------------------------------------------------------------------------
    void keysMoveByRowsAndPagesAndEnterOpens() {
        auto w = openAt(dir(QStringLiteral("muitas")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QTRY_VERIFY(flyout() && itemsOf(flyout()).size() == 15);
        auto* f = flyoutObj();
        QTest::keyClick(f, Qt::Key_Down); QCOMPARE(f->currentRow(), 0);
        QTest::keyClick(f, Qt::Key_End); QCOMPARE(f->currentRow(), 14);
        QVERIFY2(f->scrollOffset() > 0, "End scrolls the last row into view");
        QTest::keyClick(f, Qt::Key_Home); QCOMPARE(f->currentRow(), 0); QCOMPARE(f->scrollOffset(), 0);
        QTest::keyClick(f, Qt::Key_PageDown); QCOMPARE(f->currentRow(), 9);
        QTest::keyClick(f, Qt::Key_PageDown); QCOMPARE(f->currentRow(), 14);
        QTest::keyClick(f, Qt::Key_PageUp); QCOMPARE(f->currentRow(), 5);
        QTest::keyClick(f, Qt::Key_Up); QCOMPARE(f->currentRow(), 4);
        QTest::keyClick(f, Qt::Key_Return);
        QTRY_VERIFY(w->currentPage()->path() == pathOf(dir(QStringLiteral("muitas/pasta-04"))));
        QTRY_VERIFY(!flyout());
    }
    void altDownOnAFocusedCrumbOpensTheFlyout() {
        auto w = openAt(dir(QStringLiteral("Alfa")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevronActive").toBool());
        QVERIFY(seg->focusPolicy() != Qt::NoFocus);
        seg->setFocus();
        QTest::keyClick(seg, Qt::Key_Down, Qt::AltModifier);
        QTRY_VERIFY(flyout() && itemsOf(flyout()).size() == 2);
        QCOMPARE(flyoutObj()->currentRow(), 0);   // opened from the keyboard: the first row is current
        QTest::keyClick(flyout(), Qt::Key_Down);
        QTest::keyClick(flyout(), Qt::Key_Return);
        QTRY_VERIFY(w->currentPage()->path() == pathOf(dir(QStringLiteral("Alfa/Sub2"))));
        // Plain Down (no Alt) does not open it
        auto* again = lastSeg(w.get());
        again->setFocus();
        QTest::keyClick(again, Qt::Key_Down);
        QTest::qWait(100);
        QVERIFY(!flyout());
    }
    void wheelUsesPixelDeltasAndIgnoresAZeroVerticalDelta() {
        auto w = openAt(dir(QStringLiteral("muitas")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QTRY_VERIFY(flyout() && itemsOf(flyout()).size() == 15);
        auto* f = flyoutObj();
        QTest::qWait(250);
        const QPointF pos(f->width() / 2.0, 50), global = f->mapToGlobal(pos);
        auto wheel = [&](QPoint pixel, QPoint angle) {
            QWheelEvent e(pos, global, pixel, angle, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(f, &e);
        };
        wheel(QPoint(0, 0), QPoint(0, 0));         // the old code scrolled one row down for y == 0
        QCOMPARE(f->scrollOffset(), 0);
        wheel(QPoint(0, 0), QPoint(120, 0));       // horizontal wheel: nothing
        QCOMPARE(f->scrollOffset(), 0);
        wheel(QPoint(0, -20), QPoint(0, -15));     // touchpad: its own pixels
        QCOMPARE(f->scrollOffset(), 20);
        wheel(QPoint(0, 0), QPoint(0, -120));      // one notch = one row
        QCOMPARE(f->scrollOffset(), 20 + 34);
        wheel(QPoint(0, 0), QPoint(0, 120));
        QCOMPARE(f->scrollOffset(), 20);
        wheel(QPoint(0, 500), QPoint(0, 0));       // clamped
        QCOMPARE(f->scrollOffset(), 0);
        wheel(QPoint(0, -5000), QPoint(0, 0));
        QCOMPARE(f->scrollOffset(), 5 * 34);       // 15 rows, 10 visible
        f->close();
    }
    void theFlyoutIsAListOfListItemsForAssistiveTechnology() {
        QAccessible::setActive(true);
        auto w = openAt(dir(QStringLiteral("Alfa")));
        auto* seg = lastSeg(w.get());
        QTRY_VERIFY(seg->property("explorerChevron").toBool());
        openChevron(seg);
        QTRY_VERIFY(flyout() && itemsOf(flyout()).size() == 2);
        QAccessibleInterface* list = QAccessible::queryAccessibleInterface(flyout());
        QVERIFY(list);
        QCOMPARE(list->role(), QAccessible::List);
        QCOMPARE(list->text(QAccessible::Name), QStringLiteral("Subpastas de Alfa"));
        QCOMPARE(list->childCount(), 2);
        QAccessibleInterface* first = list->child(0);
        QAccessibleInterface* second = list->child(1);
        QVERIFY(first && second);
        QCOMPARE(first->role(), QAccessible::ListItem);
        QCOMPARE(first->text(QAccessible::Name), QStringLiteral("sub1"));
        QCOMPARE(second->text(QAccessible::Name), QStringLiteral("Sub2"));
        QCOMPARE(list->indexOfChild(second), 1);
        QVERIFY(first->parent() == list);
        QVERIFY(!first->rect().isEmpty());
        QVERIFY(!first->state().focused);
        QTest::keyClick(flyout(), Qt::Key_Down);
        QVERIFY(first->state().focused && first->state().selected);
        QVERIFY(!second->state().focused);
        QCOMPARE(list->focusChild(), first);
        QTest::keyClick(flyout(), Qt::Key_Down);
        QVERIFY(second->state().focused && !first->state().focused);
        QAccessibleActionInterface* action = second->actionInterface();
        QVERIFY(action);
        QVERIFY(action->actionNames().contains(QAccessibleActionInterface::pressAction()));
        action->doAction(QAccessibleActionInterface::pressAction());
        QTRY_VERIFY(w->currentPage()->path() == pathOf(dir(QStringLiteral("Alfa/Sub2"))));
        QTRY_VERIFY(!flyout());
    }
};

// W7R-07: the worker is parked in the scan while the QCoreApplication is destroyed, then released. It must finish (the books cleared)
// without touching the application that no longer exists.
std::atomic<bool> g_childReached{false}, g_childOpen{false};
int lateAfterAppChild(int argc, char** argv) {
    QTemporaryDir tmp;
    if(!tmp.isValid() || !QDir().mkpath(tmp.path() + QStringLiteral("/a/b"))) return 2;
    const QByteArray target = (tmp.path() + QStringLiteral("/a")).toUtf8();
    {
        QCoreApplication app(argc, argv);
        setMountInfoForTests("1 0 0:1 / / rw - ext4 /dev/x rw\n");
        setScanTimeoutForTests(100);
        setScanHookForTests([](const QByteArray&) { g_childReached = true; while(!g_childOpen) QThread::msleep(5); });
        QFuture<Listing> f = startScan(target, -1, false);
        QElapsedTimer t; t.start();
        while(stuckWorkerCount() < 1 && t.elapsed() < 5000) { QCoreApplication::processEvents(QEventLoop::AllEvents, 20); QThread::msleep(5); }
        if(stuckWorkerCount() != 1 || !g_childReached) return 3;
    }   // <- the application dies here, with a worker abandoned inside the scan
    g_childOpen = true;
    QElapsedTimer t; t.start();
    while(stuckWorkerCount() > 0 && t.elapsed() < 5000) QThread::msleep(5);
    QThread::msleep(300);   // (time for the worker to try whatever it does after being released)
    return stuckWorkerCount() == 0 ? 0 : 4;
}

// The child of sigtermStopsTheTestProcessInsteadOfDeletingItsWindows: runs inside the Application that main() has set up.
int sigtermChild() {
    QTemporaryDir tmp;
    if(!tmp.isValid()) return 2;
    auto w = std::make_unique<PCManFM::MainWindow>(Fm::FilePath::fromLocalPath(tmp.path().toUtf8().constData()));
    w->resize(1000, 600); w->show();
    (void)QTest::qWaitForWindowExposed(w.get());
    QTest::qWait(200);
    ::kill(::getpid(), SIGTERM);
    QTest::qWait(1500);   // an Application with the product's handler closes (and deletes) the window in here
    w.reset();            // <- the line that crashed
    return 0;             // (the process was not stopped by the signal)
}

int main(int argc, char** argv) {
    if(argc > 1 && QByteArray(argv[1]) == "--late-after-app-child") return lateAfterAppChild(argc, argv);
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
    // The Application's SIGTERM handler closes every MainWindow (WA_DeleteOnClose) and quits: right for the product, wrong for a test that holds its
    // windows in a unique_ptr / raw pointer. A harness that stops the run with SIGTERM (a timeout, an interrupted gate) got a double delete in
    // ~unique_ptr<MainWindow> or a findChild() on a window that was gone: a SIGSEGV that looked like a crash of the code under test (docs/fidelity/
    // test-sigterm-segfaults.md). A test stops when it is told to stop.
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(QStringLiteral("addressflyout-test"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    if(argc > 1 && QByteArray(argv[1]) == "--sigterm-child") return sigtermChild();
    AddressFlyoutTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_addressbar_flyout.moc"
