// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// M8 (review w12): the recursive "Somente leitura" of Propriedades runs on a worker thread, with a progress box, cancellation and a report,
// never follows a symlink, never crosses a mount point, and may outlive the window that started it. docs/fidelity/properties-attributes-job.md.
//  * the core walk (explorerattrjob): links, loops, mount points (a real second filesystem: the test re-executes itself in a private mount
//    namespace and bind-mounts /dev/shm into the tree), depth limit, failures with their reason, cancellation;
//  * the real window: a 20 000 file folder does not stop the event loop (QTimer heartbeat), the box shows the count, "Cancelar" stops fast and
//    declares the partial state, the report lists failures, closing Propriedades mid-run is safe;
//  * legibility MEASURED ON PIXELS (WCAG >= 4.5:1) with the application's REAL style sheet on the owner in both themes, and the text-fit audit.
#include "application.h"
#include "explorerattrdialog.h"
#include "explorerattrjob.h"
#include "explorerchrome.h"
#include "explorerframeddialog.h"
#include "explorerproperties.h"
#include "explorertextfit.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QScopeGuard>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolTip>
#include <QHelpEvent>
#include <gio/gio.h>

#include <atomic>
#include <cmath>
#include <fcntl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace PCManFM;
using namespace PCManFM::ExplorerProps;

namespace {

bool makeFile(const QByteArray& path, mode_t mode = 0644) {
    const int fd = open(path.constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
    if(fd < 0) return false;
    close(fd);
    return chmod(path.constData(), mode) == 0;   // the umask must not decide the mode under test
}
mode_t modeOf(const QString& path) {
    struct stat st;
    return lstat(QFile::encodeName(path).constData(), &st) == 0 ? (st.st_mode & 07777) : mode_t(0xffff);
}
bool readOnlyNow(const QString& path) { return (modeOf(path) & 0222) == 0; }

// `files` files spread over `dirs` sub-folders of `root`: 1 + dirs + files entries.
bool makeTree(const QString& root, int dirs, int files) {
    if(!QDir().mkpath(root)) return false;
    for(int d = 0; d < dirs; ++d) {
        const QString sub = QStringLiteral("%1/d%2").arg(root).arg(d);
        if(!QDir().mkpath(sub)) return false;
        chmod(QFile::encodeName(sub).constData(), 0755);
    }
    for(int i = 0; i < files; ++i)
        if(!makeFile(QFile::encodeName(QStringLiteral("%1/d%2/f%3").arg(root).arg(i % dirs).arg(i)))) return false;
    chmod(QFile::encodeName(root).constData(), 0755);
    return true;
}

std::shared_ptr<const Fm::FileInfo> infoFor(const QString& path) {
    GFile* gf = g_file_new_for_path(QFile::encodeName(path).constData());
    GFileInfo* gi = g_file_query_info(gf, "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
    Fm::GFileInfoPtr ptr{gi, false};
    auto fi = std::make_shared<Fm::FileInfo>(ptr, Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData()));
    g_object_unref(gf);
    return fi;
}
QDialog* openProps(const QStringList& paths) {
    Fm::FileInfoList list;
    for(const auto& p : paths) list.push_back(infoFor(p));
    return showExplorerProperties(list, nullptr);
}

// a slow chmod: gives the tests time to cancel / close in the middle of a run
int slowChmod(const char* path, mode_t mode) {
    usleep(150);
    return ::chmod(path, mode);
}
std::atomic<int> g_deniedCalls{0};
// fails with EPERM for the entries named "denied-*" (readlink of the /proc/self/fd/N the walk passes)
int pickyChmod(const char* path, mode_t mode) {
    char target[4096];
    const ssize_t n = readlink(path, target, sizeof target - 1);
    if(n > 0) {
        target[n] = 0;
        if(strstr(target, "/denied-")) { ++g_deniedCalls; errno = EPERM; return -1; }
    }
    return ::chmod(path, mode);
}
// swaps the entry for a symlink to `g_swapTarget` right before the chmod: the chmod must still act on the inode the walk had opened
QByteArray g_swapVictim, g_swapTarget;
std::atomic<int> g_swaps{0};
int swappingChmod(const char* path, mode_t mode) {
    char target[4096];
    const ssize_t n = readlink(path, target, sizeof target - 1);
    if(n > 0) {
        target[n] = 0;
        if(QByteArray(target).endsWith(g_swapVictim)) {
            // the walk already took the write bit of the folder away: give it back for the swap (the attacker owns the folder)
            ::chmod(QByteArray(target, int(n)).left(QByteArray(target, int(n)).lastIndexOf('/')).constData(), 0755);
            unlink(target);
            if(symlink(g_swapTarget.constData(), target) == 0) ++g_swaps;
        }
    }
    return ::chmod(path, mode);
}

// ---- pixels ------------------------------------------------------------------------------------------------------------------------
double linear(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor& c) { return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue()); }
double contrastOf(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
struct Ink { QColor bg, fg; double ratio = 0; };
Ink inkOf(const QPixmap& pm, QRect logical) {
    const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    const qreal dpr = pm.devicePixelRatio();
    const QRect r = QRect(QPoint(int(std::floor(logical.left() * dpr)), int(std::floor(logical.top() * dpr))),
                          QPoint(int(std::ceil((logical.right() + 1) * dpr)) - 1, int(std::ceil((logical.bottom() + 1) * dpr)) - 1)).intersected(img.rect());
    QHash<QRgb, int> hist;
    for(int y = r.top(); y <= r.bottom(); ++y)
        for(int x = r.left(); x <= r.right(); ++x) ++hist[img.pixel(x, y)];
    Ink ink;
    int best = -1;
    for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) if(it.value() > best) { best = it.value(); ink.bg = QColor::fromRgba(it.key()); }
    ink.fg = ink.bg;
    for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) {
        const double c = contrastOf(QColor::fromRgba(it.key()), ink.bg);
        if(c > ink.ratio) { ink.ratio = c; ink.fg = QColor::fromRgba(it.key()); }
    }
    return ink;
}
QRect rectIn(QWidget* dlg, QWidget* w) { return QRect(w->mapTo(dlg, QPoint(0, 0)), w->size()); }

QPalette appPalette(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3), text = dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black);
    const QColor base = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white), button = dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text); p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, base);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, button); p.setColor(QPalette::ButtonText, text); p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::ToolTipBase, base); p.setColor(QPalette::ToolTipText, text);
    return p;
}

QWidget* findBox() {
    for(QWidget* w : QApplication::topLevelWidgets())
        if(w->objectName() == QLatin1String("explorerAttrProgress") && w->isVisible()) return w;
    return nullptr;
}
template<class T> T* in(QWidget* box, const char* name) { return box ? box->findChild<T*>(QString::fromLatin1(name)) : nullptr; }
bool reportShown() { QWidget* b = findBox(); return b && in<QPushButton>(b, "attrReportOk") && in<QPushButton>(b, "attrReportOk")->isVisible(); }

}   // namespace

class AttrJobTest : public QObject {
    Q_OBJECT
    QTemporaryDir work_;
    QString shotDir_;
    QString p(const char* rel) const { return work_.filePath(QString::fromLatin1(rel)); }
    void save(const QPixmap& pm, const QString& name) {
        if(shotDir_.isEmpty()) return;
        pm.save(QStringLiteral("%1/%2-dpr%3.png").arg(shotDir_, name).arg(QGuiApplication::primaryScreen()->devicePixelRatio()));
    }
    // Properties on `dir`, "Somente leitura" ticked, the framed question answered "esta pasta, subpastas e arquivos"; clicks Aplicar.
    QDialog* applyRecursive(const QString& dir) {
        prompts().recursiveChoice = [](QWidget*, bool) { return 2; };
        auto* d = openProps({dir});
        d->show();
        auto* ro = d->findChild<QCheckBox*>(QStringLiteral("propsReadOnly"));
        ro->setChecked(true);
        QTest::mouseClick(d->findChild<QPushButton*>(QStringLiteral("propsApply")), Qt::LeftButton);
        return d;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(work_.isValid());
        shotDir_ = qEnvironmentVariable("ATTRJOB_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        prompts().error = [](QWidget*, const QString&) {};
    }
    void init() { QApplication::setPalette(appPalette(false)); }
    void cleanup() {
        setAttrChmodForTest(nullptr);
        QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), work_.path()});   // read-only trees must stay removable
    }

    // =================================================================== the walk ===============================================================
    void aSymlinkInsideTheTreeNeverChangesItsTarget() {
        QVERIFY(QDir().mkpath(p("lk/tree/sub")));
        QVERIFY(QDir().mkpath(p("lk/outside/dir")));
        QVERIFY(makeFile(QFile::encodeName(p("lk/outside/file.txt"))));
        QVERIFY(makeFile(QFile::encodeName(p("lk/outside/dir/inner.txt"))));
        QVERIFY(makeFile(QFile::encodeName(p("lk/tree/sub/own.txt"))));
        QVERIFY(symlink(QFile::encodeName(p("lk/outside/file.txt")).constData(), QFile::encodeName(p("lk/tree/to-file")).constData()) == 0);
        QVERIFY(symlink(QFile::encodeName(p("lk/outside/dir")).constData(), QFile::encodeName(p("lk/tree/sub/to-dir")).constData()) == 0);
        QVERIFY(symlink("../..", QFile::encodeName(p("lk/tree/sub/loop")).constData()) == 0);       // a loop back up
        QVERIFY(symlink("does-not-exist", QFile::encodeName(p("lk/tree/dangling")).constData()) == 0);
        AttrRequest rq;
        rq.roots = {p("lk/tree")};
        rq.recursive = true;
        const AttrReport r = applyReadOnly(rq);
        QCOMPARE(r.failed, qulonglong(0));
        QCOMPARE(r.links, qulonglong(4));
        QVERIFY(readOnlyNow(p("lk/tree/sub/own.txt")));
        QVERIFY2(!readOnlyNow(p("lk/outside/file.txt")), "the target of a link inside the tree was changed");
        QVERIFY2(!readOnlyNow(p("lk/outside/dir")), "the target folder of a link was changed");
        QVERIFY2(!readOnlyNow(p("lk/outside/dir/inner.txt")), "a file below a linked folder was changed");
        // the public synchronous API (what the tests and the "apenas esta pasta" path use) follows the same rule; a root that IS a link is left alone
        QString err;
        QVERIFY(setReadOnly(p("lk/tree/to-file"), true, true, &err));
        QVERIFY(!readOnlyNow(p("lk/outside/file.txt")));
        QVERIFY(setReadOnly(p("lk/tree/sub/to-dir"), true, true, &err));
        QVERIFY(!readOnlyNow(p("lk/outside/dir/inner.txt")));
    }
    void anEntrySwappedForALinkBetweenTheCheckAndTheChmodStillChangesTheOriginalInode() {
        QVERIFY(QDir().mkpath(p("race/tree")));
        QVERIFY(QDir().mkpath(p("race/outside")));
        QVERIFY(makeFile(QFile::encodeName(p("race/outside/precious.txt"))));
        QVERIFY(makeFile(QFile::encodeName(p("race/tree/swap-me.txt"))));
        g_swapVictim = "/swap-me.txt";
        g_swapTarget = QFile::encodeName(p("race/outside/precious.txt"));
        g_swaps = 0;
        setAttrChmodForTest(&swappingChmod);
        AttrRequest rq;
        rq.roots = {p("race/tree")};
        rq.recursive = true;
        const AttrReport r = applyReadOnly(rq);
        setAttrChmodForTest(nullptr);
        QCOMPARE(int(g_swaps), 1);   // the race was really provoked
        QVERIFY2(!readOnlyNow(p("race/outside/precious.txt")), "the chmod followed the link that replaced the entry");
        Q_UNUSED(r);
    }
    void aMountPointIsNotCrossedUnlessItIsTheRoot() {
        QProcess probe;
        probe.start(QStringLiteral("unshare"), {QStringLiteral("-Urm"), QStringLiteral("true")});
        if(!probe.waitForFinished(10000) || probe.exitCode() != 0) QSKIP("no private user + mount namespace here (unshare -Urm): the mount test needs one");
        QTemporaryDir shm(QStringLiteral("/dev/shm/w17a-XXXXXX"));   // a second filesystem (tmpfs)
        QVERIFY(shm.isValid());
        const auto shmGuard = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), shm.path()}); });
        QVERIFY(makeFile(QFile::encodeName(shm.filePath(QStringLiteral("inner.txt")))));
        QVERIFY(QDir().mkpath(shm.filePath(QStringLiteral("deep"))));
        QVERIFY(makeFile(QFile::encodeName(shm.filePath(QStringLiteral("deep/deeper.txt")))));
        QVERIFY(QDir().mkpath(p("mnt/tree/mnt")) && QDir().mkpath(p("mnt/tree/samefs")) && QDir().mkpath(p("mnt/other")));
        QVERIFY(makeFile(QFile::encodeName(p("mnt/tree/own.txt"))));
        QVERIFY(makeFile(QFile::encodeName(p("mnt/other/same-fs-other-mount.txt"))));
        QProcess child;
        child.setProcessChannelMode(QProcess::MergedChannels);
        child.start(QStringLiteral("unshare"), {QStringLiteral("-Urm"), QCoreApplication::applicationFilePath(), QStringLiteral("--mount-child"), p("mnt/tree"),
                                                 shm.path(), p("mnt/other")});
        QVERIFY(child.waitForFinished(60000));
        const QString out = QString::fromLocal8Bit(child.readAll());
        QVERIFY2(child.exitCode() == 0 && out.contains(QStringLiteral("MOUNT-CHILD-OK")), qPrintable(out));
        // what happened is visible from here too (the child checked the "never crossed" part before giving the mount point as a root itself)
        QVERIFY(readOnlyNow(shm.filePath(QStringLiteral("inner.txt"))) && readOnlyNow(shm.filePath(QStringLiteral("deep/deeper.txt"))));   // root exception
        QVERIFY(!readOnlyNow(p("mnt/other/same-fs-other-mount.txt")));
        QVERIFY(readOnlyNow(p("mnt/tree/own.txt")));
    }
    void theDepthIsLimitedAndTheLimitIsReported() {
        QString dir = p("deep");
        QVERIFY(QDir().mkpath(dir));
        for(int i = 0; i < kAttrMaxDepth + 6; ++i) {
            dir += QStringLiteral("/d");
            QVERIFY(QDir().mkpath(dir));
            QVERIFY(makeFile(QFile::encodeName(dir + QStringLiteral("/f")), 0644));
        }
        AttrRequest rq;
        rq.roots = {p("deep")};
        rq.recursive = true;
        const AttrReport r = applyReadOnly(rq);
        QCOMPARE(r.failed, qulonglong(0));
        QCOMPARE(r.notEntered, qulonglong(1));
        QCOMPARE(r.skipped.size(), 1);
        QVERIFY2(r.skipped.first().reason.contains(QString::number(kAttrMaxDepth)), qPrintable(r.skipped.first().reason));
        QString shallow = p("deep");
        for(int i = 0; i < kAttrMaxDepth - 1; ++i) shallow += QStringLiteral("/d");
        QVERIFY(readOnlyNow(shallow + QStringLiteral("/f")));       // the last folder that is entered holds files at depth kAttrMaxDepth
        QVERIFY(!readOnlyNow(shallow + QStringLiteral("/d")));      // the folder at the limit is not entered (nor changed) ...
        QVERIFY(!readOnlyNow(shallow + QStringLiteral("/d/f")));   // ... and neither is what is below it: left alone and said so
    }
    void aFailureIsReportedWithItsPathAndReasonAndTheRunGoesOn() {
        QVERIFY(QDir().mkpath(p("fail/tree/locked")));
        QVERIFY(makeFile(QFile::encodeName(p("fail/tree/locked/hidden.txt"))));
        QVERIFY(makeFile(QFile::encodeName(p("fail/tree/ok1.txt"))));
        QVERIFY(makeFile(QFile::encodeName(p("fail/tree/denied-by-hook.txt"))));
        QVERIFY(makeFile(QFile::encodeName(p("fail/tree/ok2.txt"))));
        QVERIFY(chmod(QFile::encodeName(p("fail/tree/locked")).constData(), 0000) == 0);
        const auto restore = qScopeGuard([&] { chmod(QFile::encodeName(p("fail/tree/locked")).constData(), 0755); });
        if(geteuid() == 0) QSKIP("root can open a 000 folder");
        g_deniedCalls = 0;
        setAttrChmodForTest(&pickyChmod);
        AttrRequest rq;
        rq.roots = {p("fail/tree")};
        rq.recursive = true;
        const AttrReport r = applyReadOnly(rq);
        setAttrChmodForTest(nullptr);
        QCOMPARE(r.failed, qulonglong(2));
        QCOMPARE(r.failures.size(), 2);
        QVERIFY(r.partial());
        QVERIFY(readOnlyNow(p("fail/tree/ok1.txt")) && readOnlyNow(p("fail/tree/ok2.txt")));   // the others were still processed
        QStringList text;
        for(const auto& f : r.failures) text << f.path + QStringLiteral(" | ") + f.reason;
        const QString all = text.join(QLatin1Char('\n'));
        QVERIFY2(all.contains(p("fail/tree/locked")) && all.contains(QString::fromLocal8Bit(strerror(EACCES))), qPrintable(all));
        QVERIFY2(all.contains(QStringLiteral("denied-by-hook.txt")) && all.contains(QString::fromLocal8Bit(strerror(EPERM))), qPrintable(all));
        QVERIFY(!readOnlyNow(p("fail/tree/locked/hidden.txt")));
    }
    void theListOfFailuresIsBoundedButTheCountIsExact() {
        QVERIFY(QDir().mkpath(p("many/tree")));
        const int n = kAttrMaxListed + 37;
        for(int i = 0; i < n; ++i) QVERIFY(makeFile(QFile::encodeName(QStringLiteral("%1/denied-%2").arg(p("many/tree")).arg(i))));
        setAttrChmodForTest(&pickyChmod);
        AttrRequest rq;
        rq.roots = {p("many/tree")};
        rq.recursive = true;
        const AttrReport r = applyReadOnly(rq);
        setAttrChmodForTest(nullptr);
        QCOMPARE(r.failed, qulonglong(n));
        QCOMPARE(r.failures.size(), kAttrMaxListed);
        QCOMPARE(r.changed, qulonglong(1));   // the folder itself
    }
    void onlyThePathsOfTheRequestWithoutRecursionIsTouched() {
        QVERIFY(QDir().mkpath(p("flat/tree/sub")));
        QVERIFY(makeFile(QFile::encodeName(p("flat/tree/sub/x"))));
        AttrRequest rq;
        rq.roots = {p("flat/tree")};
        rq.recursive = false;
        const AttrReport r = applyReadOnly(rq);
        QCOMPARE(r.changed, qulonglong(1));
        QVERIFY(readOnlyNow(p("flat/tree")));
        QVERIFY(!readOnlyNow(p("flat/tree/sub")) && !readOnlyNow(p("flat/tree/sub/x")));
        chmod(QFile::encodeName(p("flat/tree")).constData(), 0755);
    }
    void cancelStopsTheWorkerQuicklyAndLeavesTheCountsConsistent() {
        const QString tree = p("cancel/tree");
        QVERIFY(makeTree(tree, 100, 20000));
        setAttrChmodForTest(&slowChmod);
        AttrRequest rq;
        rq.roots = {tree};
        rq.recursive = true;
        AttributeJob job(rq);
        QSignalSpy progress(&job, &AttributeJob::progress);
        QSignalSpy finished(&job, &QThread::finished);
        job.start();
        QTRY_VERIFY_WITH_TIMEOUT(!progress.isEmpty(), 10000);
        // wait for the applying pass: the counting pass reports total 0
        QTRY_VERIFY_WITH_TIMEOUT(progress.last().first().value<AttrProgress>().total > 0 && progress.last().first().value<AttrProgress>().done > 0, 10000);
        QElapsedTimer t;
        t.start();
        job.cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!finished.isEmpty(), 5000);
        const qint64 ms = t.elapsed();
        QVERIFY2(ms < 500, qPrintable(QStringLiteral("cancel took %1 ms").arg(ms)));
        const AttrReport r = job.report();
        QVERIFY(r.canceled);
        QVERIFY(r.processed() > 0 && r.processed() < 20101);
        QCOMPARE(r.changed, r.processed());
        setAttrChmodForTest(nullptr);
        QCOMPARE(int(r.failed), 0);
    }

    // =================================================================== the real window =========================================================
    void aBigFolderDoesNotFreezeTheEventLoopAndEndsInAReport() {
        const QString tree = p("big/tree");
        QVERIFY(makeTree(tree, 100, 20000));
        const auto restore = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), p("big")}); });
        qint64 maxGap = 0, beats = 0;
        QElapsedTimer last;
        QTimer heartbeat;
        heartbeat.setInterval(10);
        QObject::connect(&heartbeat, &QTimer::timeout, [&] {
            if(last.isValid()) maxGap = qMax(maxGap, last.elapsed());
            last.restart();
            ++beats;
        });
        heartbeat.start();
        last.start();
        QDialog* d = applyRecursive(tree);
        QPointer<QDialog> guard(d);
        // the box is up while the worker runs (the old code blocked inside the click and never showed one)
        QTRY_VERIFY2_WITH_TIMEOUT(findBox() != nullptr, "no progress box: the apply ran on the GUI thread", 5000);
        QWidget* box = findBox();
        QVERIFY(in<QProgressBar>(box, "attrProgBar") != nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(reportShown(), 60000);
        box = findBox();
        QVERIFY2(maxGap < 500, qPrintable(QStringLiteral("the event loop stood still for %1 ms (beats: %2)").arg(maxGap).arg(beats)));
        QVERIFY(beats > 5);
        const QString summary = in<QLabel>(box, "attrReportSummary")->text();
        QCOMPARE(summary, QStringLiteral("20101 itens alterados, 0 falhas"));
        QVERIFY(in<QLabel>(box, "attrReportPartial")->isHidden());   // a clean run needs no warning about partial state
        save(box->grab(), QStringLiteral("report-ok"));
        QTest::mouseClick(in<QPushButton>(box, "attrReportOk"), Qt::LeftButton);
        QTRY_VERIFY(findBox() == nullptr);
        QVERIFY(guard);                                           // Aplicar keeps the window
        QVERIFY(readOnlyNow(tree) && readOnlyNow(tree + QStringLiteral("/d7/f7")) && readOnlyNow(tree + QStringLiteral("/d99/f19999")));
        QVERIFY(guard->findChild<QCheckBox*>(QStringLiteral("propsReadOnly"))->checkState() == Qt::Checked);
        delete d;
    }
    void theProgressBoxShowsBarCountAndTheNoRollbackNote() {
        const QString tree = p("prog/tree");
        QVERIFY(makeTree(tree, 20, 3000));
        const auto restore = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), p("prog")}); });
        setAttrChmodForTest(&slowChmod);
        QDialog* d = applyRecursive(tree);
        QTRY_VERIFY_WITH_TIMEOUT(findBox() != nullptr, 5000);
        QWidget* box = findBox();
        QTRY_VERIFY_WITH_TIMEOUT(in<QProgressBar>(box, "attrProgBar")->maximum() > 0 && in<QProgressBar>(box, "attrProgBar")->value() > 0, 10000);
        const QString count = in<QLabel>(box, "attrProgCount")->text();
        QVERIFY2(count.contains(QStringLiteral(" de 3021 itens")), qPrintable(count));
        QVERIFY(!in<QLabel>(box, "attrProgNote")->text().isEmpty());
        QVERIFY(in<QLabel>(box, "attrProgNote")->text().contains(QStringLiteral("não são desfeitas")));
        QVERIFY(in<QPushButton>(box, "attrProgCancel")->isVisible() && in<QPushButton>(box, "attrProgCancel")->isEnabled());
        QVERIFY(!in<QPushButton>(box, "attrReportOk")->isVisible());
        QVERIFY(box->windowModality() == Qt::WindowModal);
        save(box->grab(), QStringLiteral("progress"));
        QTest::mouseClick(in<QPushButton>(box, "attrProgCancel"), Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(reportShown(), 10000);
        QTest::mouseClick(in<QPushButton>(findBox(), "attrReportOk"), Qt::LeftButton);
        QTRY_VERIFY(findBox() == nullptr);
        delete d;
    }
    // A1 (w17 review): the tooltip of the path line carries a FILE NAME; one that looks like HTML ("<b>x&amp;") is shown as text, not as rich text
    void thePathTooltipOfTheProgressBoxIsPlainTextEvenForAnHtmlLookingName() {
        const QString tree = p("tip/<b>x&amp;");
        QVERIFY(makeTree(tree, 20, 3000));
        const auto restore = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), p("tip")}); });
        setAttrChmodForTest(&slowChmod);
        QDialog* d = applyRecursive(tree);
        QTRY_VERIFY_WITH_TIMEOUT(findBox() != nullptr, 5000);
        QWidget* box = findBox();
        auto* current = in<QLabel>(box, "attrProgCurrent");
        QVERIFY(current);
        QTRY_VERIFY_WITH_TIMEOUT(current->toolTip().contains(QStringLiteral("<b>x&amp;")), 10000);
        const QString full = current->toolTip();
        QCOMPARE(full, current->text());                                                      // what the text-fit audit compares: unchanged
        const QPoint at(8, current->height() / 2);
        QHelpEvent help(QEvent::ToolTip, at, current->mapToGlobal(at));
        QApplication::sendEvent(current, &help);
        QLabel* tip = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT([&] { for(QWidget* w : QApplication::topLevelWidgets()) if(w->isVisible() && w->inherits("QTipLabel")) { tip = qobject_cast<QLabel*>(w); return tip != nullptr; } return false; }(), 3000);
        const QString shown = tip->text();
        QVERIFY2(Qt::mightBeRichText(shown) && !shown.contains(QStringLiteral("<b>")), qPrintable(shown));   // rich text only as the carrier of the escaped name
        QVERIFY2(shown.contains(QStringLiteral("&lt;b&gt;x&amp;amp;")), qPrintable(shown));
        QToolTip::hideText();
        QTest::mouseClick(in<QPushButton>(box, "attrProgCancel"), Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(reportShown(), 10000);
        QTest::mouseClick(in<QPushButton>(findBox(), "attrReportOk"), Qt::LeftButton);
        QTRY_VERIFY(findBox() == nullptr);
        delete d;
    }
    void cancelFromTheBoxStopsFastAndDeclaresThePartialState() {
        const QString tree = p("cx/tree");
        QVERIFY(makeTree(tree, 100, 20000));
        const auto restore = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), p("cx")}); });
        setAttrChmodForTest(&slowChmod);
        QDialog* d = applyRecursive(tree);
        QPointer<QDialog> guard(d);
        QTRY_VERIFY_WITH_TIMEOUT(findBox() != nullptr, 5000);
        QWidget* box = findBox();
        QTRY_VERIFY_WITH_TIMEOUT(in<QProgressBar>(box, "attrProgBar")->value() > 0, 10000);
        QElapsedTimer t;
        t.start();
        QTest::mouseClick(in<QPushButton>(box, "attrProgCancel"), Qt::LeftButton);
        QCOMPARE(in<QLabel>(box, "attrProgStatus")->text(), QStringLiteral("Cancelando…"));
        QTRY_VERIFY_WITH_TIMEOUT(reportShown(), 5000);
        QVERIFY2(t.elapsed() < 1500, qPrintable(QStringLiteral("stopping took %1 ms").arg(t.elapsed())));
        box = findBox();
        const QString declared = in<QLabel>(box, "attrReportPartial")->text();
        QVERIFY2(declared.contains(QStringLiteral("cancelada")) && declared.contains(QStringLiteral("não são desfeitas")), qPrintable(declared));
        QVERIFY(in<QLabel>(box, "attrReportPartial")->isVisibleTo(box));
        QVERIFY(box->windowTitle().contains(QStringLiteral("cancelada")));
        const QString summary = in<QLabel>(box, "attrReportSummary")->text();
        QVERIFY2(summary.endsWith(QStringLiteral(", 0 falhas")) && !summary.startsWith(QStringLiteral("20101 ")), qPrintable(summary));
        save(box->grab(), QStringLiteral("report-canceled"));
        QTest::mouseClick(in<QPushButton>(box, "attrReportOk"), Qt::LeftButton);
        QTRY_VERIFY(findBox() == nullptr);
        QVERIFY(guard);
        // the window shows what is on disk (the folder itself is processed first): no rollback, and the last file was not reached
        QVERIFY(readOnlyNow(tree));
        QVERIFY(!readOnlyNow(tree + QStringLiteral("/d99/f19999")));
        QVERIFY(guard->findChild<QCheckBox*>(QStringLiteral("propsReadOnly"))->checkState() == Qt::Checked);
        delete d;
    }
    void theReportListsTheFailuresWithPathAndReason() {
        if(geteuid() == 0) QSKIP("root can open a 000 folder");
        const QString tree = p("rep/tree");
        QVERIFY(QDir().mkpath(tree + QStringLiteral("/trancada")));
        QVERIFY(makeFile(QFile::encodeName(tree + QStringLiteral("/trancada/escondido.txt"))));
        QVERIFY(makeFile(QFile::encodeName(tree + QStringLiteral("/a.txt"))));
        QVERIFY(chmod(QFile::encodeName(tree + QStringLiteral("/trancada")).constData(), 0000) == 0);
        const auto restore = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), p("rep")}); });
        QDialog* d = applyRecursive(tree);
        QPointer<QDialog> guard(d);
        QTRY_VERIFY_WITH_TIMEOUT(reportShown(), 10000);
        QWidget* box = findBox();
        QCOMPARE(in<QLabel>(box, "attrReportSummary")->text(), QStringLiteral("2 itens alterados, 1 falha"));
        auto* list = in<QPlainTextEdit>(box, "attrReportList");
        QVERIFY(list && list->isVisibleTo(box));
        const QString text = list->toPlainText();
        QVERIFY2(text.contains(tree + QStringLiteral("/trancada")) && text.contains(QString::fromLocal8Bit(strerror(EACCES))), qPrintable(text));
        const QString declared = in<QLabel>(box, "attrReportPartial")->text();
        QVERIFY2(declared.contains(QStringLiteral("não são desfeitas")), qPrintable(declared));
        QVERIFY(box->windowTitle().contains(QStringLiteral("falhas")));
        save(box->grab(), QStringLiteral("report-failures"));
        QTest::mouseClick(in<QPushButton>(box, "attrReportOk"), Qt::LeftButton);
        QTRY_VERIFY(findBox() == nullptr);
        QVERIFY(guard);   // a failed run keeps Propriedades open and the pending change pending
        delete d;
    }
    void closingPropriedadesInTheMiddleIsSafeAndTheReportStillAppears() {
        const QString tree = p("close/tree");
        QVERIFY(makeTree(tree, 100, 20000));
        const auto restore = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), p("close")}); });
        setAttrChmodForTest(&slowChmod);
        QDialog* d = applyRecursive(tree);
        QPointer<QDialog> guard(d);
        QTRY_VERIFY_WITH_TIMEOUT(findBox() != nullptr, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(in<QProgressBar>(findBox(), "attrProgBar")->value() > 0, 10000);
        delete d;   // what closing the window does (WA_DeleteOnClose): the box dies with it, the worker is still running
        QVERIFY(!guard);
        // the run notices, cancels the worker and declares the partial state in a window of its own
        QTRY_VERIFY_WITH_TIMEOUT(reportShown(), 10000);
        QWidget* box = findBox();
        QVERIFY(box->parentWidget() == nullptr);
        QVERIFY(in<QLabel>(box, "attrReportPartial")->text().contains(QStringLiteral("não são desfeitas")));
        QTest::mouseClick(in<QPushButton>(box, "attrReportOk"), Qt::LeftButton);
        QTRY_VERIFY(findBox() == nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(qApp->findChildren<AttributeRun*>().isEmpty(), 5000);   // the run (and its thread) deleted itself
        for(int i = 0; i < 5; ++i) { QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); QTest::qWait(20); }
    }
    void closingDuringTheCountingPassIsSafeToo() {
        const QString tree = p("close2/tree");
        QVERIFY(makeTree(tree, 50, 4000));
        const auto restore = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), p("close2")}); });
        QDialog* d = applyRecursive(tree);
        delete d;   // immediately: the worker has hardly started
        QTRY_VERIFY_WITH_TIMEOUT(reportShown(), 10000);
        QTest::mouseClick(in<QPushButton>(findBox(), "attrReportOk"), Qt::LeftButton);
        QTRY_VERIFY(findBox() == nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(qApp->findChildren<AttributeRun*>().isEmpty(), 5000);
    }
    void onlyThisFolderStaysSynchronousAndNeverStartsAWorker() {
        QVERIFY(QDir().mkpath(p("once/tree/sub")));
        QVERIFY(makeFile(QFile::encodeName(p("once/tree/sub/x"))));
        prompts().recursiveChoice = [](QWidget*, bool) { return 1; };
        auto* d = openProps({p("once/tree")});
        d->show();
        d->findChild<QCheckBox*>(QStringLiteral("propsReadOnly"))->setChecked(true);
        QTest::mouseClick(d->findChild<QPushButton*>(QStringLiteral("propsApply")), Qt::LeftButton);
        QVERIFY(findBox() == nullptr);
        QVERIFY(qApp->findChildren<AttributeRun*>().isEmpty());
        QVERIFY(readOnlyNow(p("once/tree")));
        QVERIFY(!readOnlyNow(p("once/tree/sub")) && !readOnlyNow(p("once/tree/sub/x")));   // the contents are untouched
        chmod(QFile::encodeName(p("once/tree")).constData(), 0755);
        delete d;
    }

    // =================================================================== looks ===================================================================
    void boxesAreLegibleWithTheRealStyleSheetInBothThemes_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void boxesAreLegibleWithTheRealStyleSheetInBothThemes() {
        QFETCH(bool, dark);
        QApplication::setPalette(appPalette(dark));
        const QString tree = p("look/tree");
        QVERIFY(makeTree(tree, 10, 2000));
        QVERIFY(QDir().mkpath(tree + QStringLiteral("/trancada")));
        QVERIFY(makeFile(QFile::encodeName(tree + QStringLiteral("/trancada/x"))));
        if(geteuid() != 0) QVERIFY(chmod(QFile::encodeName(tree + QStringLiteral("/trancada")).constData(), 0000) == 0);
        const auto restore = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), p("look")}); });
        QWidget owner;
        owner.setStyleSheet(PCManFM::explorerStyleSheet(dark));   // the main window's sheet: `QWidget { color }` reaches a child window and beats a palette
        owner.setObjectName(QStringLiteral("MainWindow"));
        owner.resize(900, 600);
        owner.show();
        setAttrChmodForTest(&slowChmod);
        AttrRequest rq;
        rq.roots = {tree};
        rq.recursive = true;
        AttributeRun* run = AttributeRun::start(&owner, rq);
        QStringList problems;
        int measured = 0;
        auto check = [&](const QString& tag, const QPixmap& pm, const QRect& r) {
            const Ink i = inkOf(pm, r);
            ++measured;
            if(i.ratio < 4.5) problems << QStringLiteral("%1: %2 on %3 = %4:1 < 4.5").arg(tag, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2);
        };
        const QString tag = dark ? QStringLiteral("dark") : QStringLiteral("light");
        QTRY_VERIFY_WITH_TIMEOUT(findBox() != nullptr, 5000);
        QWidget* box = findBox();
        QTRY_VERIFY_WITH_TIMEOUT(in<QProgressBar>(box, "attrProgBar")->maximum() > 0 && in<QProgressBar>(box, "attrProgBar")->value() * 8 > in<QProgressBar>(box, "attrProgBar")->maximum(), 10000);
        QCoreApplication::processEvents();
        {
            const QPixmap pm = box->grab();
            auto* fd = qobject_cast<ExplorerFramedDialog*>(box);
            QVERIFY(fd);
            const QRect frame = fd->visibleFrame();
            check(QStringLiteral("progress title"), pm, QRect(frame.left() + 10, frame.top() + 6, 150, 18));
            for(QLabel* l : fd->client()->findChildren<QLabel*>()) if(l->isVisibleTo(fd) && !l->text().isEmpty()) check(QStringLiteral("progress label %1").arg(l->objectName()), pm, rectIn(fd, l));
            for(QPushButton* b : fd->client()->findChildren<QPushButton*>()) if(b->isVisibleTo(fd)) check(QStringLiteral("progress button %1").arg(b->text()), pm, rectIn(fd, b).adjusted(5, 5, -5, -5));
            // the bar: the chunk against the groove must be told apart (non-text contrast >= 3:1)
            auto* bar = in<QProgressBar>(box, "attrProgBar");
            const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
            const qreal dpr = pm.devicePixelRatio();
            const QRect br = rectIn(fd, bar);
            const QColor chunk = QColor::fromRgba(img.pixel(int((br.left() + 4) * dpr), int(br.center().y() * dpr)));
            const QColor groove = QColor::fromRgba(img.pixel(int((br.right() - 4) * dpr), int(br.center().y() * dpr)));
            ++measured;
            if(contrastOf(chunk, groove) < 3.0) problems << QStringLiteral("bar chunk %1 vs groove %2 = %3:1").arg(chunk.name(), groove.name()).arg(contrastOf(chunk, groove), 0, 'f', 2);
            save(pm, QStringLiteral("legible-progress-") + tag);
        }
        QTest::mouseClick(in<QPushButton>(box, "attrProgCancel"), Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(reportShown(), 10000);
        box = findBox();
        {
            QCoreApplication::processEvents();
            const QPixmap pm = box->grab();
            auto* fd = qobject_cast<ExplorerFramedDialog*>(box);
            const QRect frame = fd->visibleFrame();
            check(QStringLiteral("report title"), pm, QRect(frame.left() + 10, frame.top() + 6, 150, 18));
            for(QLabel* l : fd->client()->findChildren<QLabel*>()) if(l->isVisibleTo(fd) && !l->text().isEmpty()) check(QStringLiteral("report label %1").arg(l->objectName()), pm, rectIn(fd, l));
            for(QPushButton* b : fd->client()->findChildren<QPushButton*>()) if(b->isVisibleTo(fd)) check(QStringLiteral("report button %1").arg(b->text()), pm, rectIn(fd, b).adjusted(5, 5, -5, -5));
            if(auto* list = in<QPlainTextEdit>(box, "attrReportList"); list && list->isVisibleTo(fd)) check(QStringLiteral("report list"), pm, rectIn(fd, list).adjusted(4, 4, -4, -4));
            save(pm, QStringLiteral("legible-report-") + tag);
        }
        QTest::mouseClick(in<QPushButton>(box, "attrReportOk"), Qt::LeftButton);
        QTRY_VERIFY(findBox() == nullptr);
        Q_UNUSED(run);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY(measured > 8);
    }
    void textFitMatrix() {
        QStringList problems;
        int checked = 0;
        auto audit = [&](const QString& name, QWidget* w) {
            TextFit::Audit a(name);
            a.run(w);
            for(const auto& i : a.issues()) problems << i.str();
            checked += a.checked();
        };
        const QString tree = p("fit/tree-com-um-nome-de-pasta-bem-comprido-para-forcar-a-elisao-no-meio-do-caminho-mostrado");
        QVERIFY(makeTree(tree, 10, 2000));
        QVERIFY(QDir().mkpath(tree + QStringLiteral("/pasta-trancada-com-nome-muito-comprido-para-o-relatorio-quebrar-linha")));
        QVERIFY(makeFile(QFile::encodeName(tree + QStringLiteral("/pasta-trancada-com-nome-muito-comprido-para-o-relatorio-quebrar-linha/x"))));
        if(geteuid() != 0) QVERIFY(chmod(QFile::encodeName(tree + QStringLiteral("/pasta-trancada-com-nome-muito-comprido-para-o-relatorio-quebrar-linha")).constData(), 0000) == 0);
        const auto restore = qScopeGuard([&] { QProcess::execute(QStringLiteral("chmod"), {QStringLiteral("-R"), QStringLiteral("u+rwX"), p("fit")}); });
        for(bool dark : {false, true}) {
            QApplication::setPalette(appPalette(dark));
            QWidget owner;
            owner.setStyleSheet(PCManFM::explorerStyleSheet(dark));
            owner.resize(900, 600);
            owner.show();
            setAttrChmodForTest(&slowChmod);
            AttrRequest rq;
            rq.roots = {tree};
            rq.recursive = true;
            AttributeRun::start(&owner, rq);
            QTRY_VERIFY_WITH_TIMEOUT(findBox() != nullptr, 5000);
            QWidget* box = findBox();
            QTRY_VERIFY_WITH_TIMEOUT(in<QProgressBar>(box, "attrProgBar")->value() > 0, 10000);
            QCoreApplication::processEvents();
            audit(QStringLiteral("attr-progress(dark=%1)").arg(dark), box);
            QTest::mouseClick(in<QPushButton>(box, "attrProgCancel"), Qt::LeftButton);
            QTRY_VERIFY_WITH_TIMEOUT(reportShown(), 10000);
            box = findBox();
            QCoreApplication::processEvents();
            audit(QStringLiteral("attr-report(dark=%1)").arg(dark), box);
            const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
            if(box->width() > avail.width() || box->height() > avail.height()) problems << QStringLiteral("report larger than the screen");
            QTest::mouseClick(in<QPushButton>(box, "attrReportOk"), Qt::LeftButton);
            QTRY_VERIFY(findBox() == nullptr);
            setAttrChmodForTest(nullptr);
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY(checked > 10);
    }
};

// Child of aMountPointIsNotCrossedUnlessItIsTheRoot: runs inside `unshare -Urm`, binds a second filesystem (a /dev/shm folder) and a second
// mount of the SAME filesystem into the tree, then applies "Somente leitura" recursively and checks what was and was not touched.
static int mountChild(const QByteArray& tree, const QByteArray& shm, const QByteArray& other) {
    const auto fail = [](const char* what) { fprintf(stderr, "MOUNT-CHILD-FAIL: %s\n", what); return 1; };
    if(mount(shm.constData(), QByteArray(tree + QByteArrayLiteral("/mnt")).constData(), nullptr, MS_BIND, nullptr) != 0) return fail("bind /dev/shm folder");
    if(mount(other.constData(), QByteArray(tree + QByteArrayLiteral("/samefs")).constData(), nullptr, MS_BIND, nullptr) != 0) return fail("bind same-fs folder");
    QString err;
    if(!setReadOnly(QFile::decodeName(tree), true, true, &err)) { fprintf(stderr, "setReadOnly: %s\n", qPrintable(err)); return fail("setReadOnly returned false"); }
    if(!readOnlyNow(QFile::decodeName(tree + QByteArrayLiteral("/own.txt")))) return fail("own file not changed");
    if(readOnlyNow(QFile::decodeName(shm + QByteArrayLiteral("/inner.txt")))) return fail("crossed into the tmpfs mount");
    if(readOnlyNow(QFile::decodeName(shm + QByteArrayLiteral("/deep/deeper.txt")))) return fail("crossed deeper into the tmpfs mount");
    if(readOnlyNow(QFile::decodeName(other + QByteArrayLiteral("/same-fs-other-mount.txt")))) return fail("crossed into a bind mount of the same filesystem");
    // a mount point that IS the root of the request is processed (and its contents with it)
    if(!setReadOnly(QFile::decodeName(tree + QByteArrayLiteral("/mnt")), true, true, &err)) return fail("root that is a mount point");
    if(!readOnlyNow(QFile::decodeName(shm + QByteArrayLiteral("/inner.txt"))) || !readOnlyNow(QFile::decodeName(shm + QByteArrayLiteral("/deep/deeper.txt")))) return fail("a mount point given as root was not processed");
    // the report counts them as not entered
    AttrRequest rq;
    rq.roots = {QFile::decodeName(tree)};
    rq.recursive = true;
    const AttrReport r = applyReadOnly(rq);
    if(r.notEntered != 2) return fail("expected 2 folders not entered");
    puts("MOUNT-CHILD-OK");
    return 0;
}

int main(int argc, char** argv) {
    if(argc == 5 && QByteArray(argv[1]) == "--mount-child") return mountChild(argv[2], argv[3], argv[4]);
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    for(auto [k, v] : {std::pair{"HOME", "home"}, {"XDG_CONFIG_HOME", "config"}, {"XDG_DATA_HOME", "data"}, {"XDG_CACHE_HOME", "cache"},
                       {"XDG_STATE_HOME", "state"}, {"XDG_RUNTIME_DIR", "runtime"}}) {
        const auto d = isolated.filePath(QString::fromLatin1(v));
        if(!QDir().mkpath(d)) return 2;
        qputenv(k, d.toUtf8());
    }
    QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=" + isolated.filePath(QStringLiteral("no-bus")).toUtf8()));
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    if(!qEnvironmentVariable("QT_QPA_PLATFORM").startsWith(QLatin1String("offscreen"))) qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("EXPLORER_ICON_SET");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qunsetenv("LANGUAGE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.settings().load(QStringLiteral("attrjob-test"));
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    AttrJobTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_attrjob.moc"
