// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The Recycle Bin row of the navigation pane shows the EMPTY or the FULL bin and follows trash:/// live (docs/fidelity/trash-live.md): a file sent to the
// bin, restored, or the bin emptied by ANOTHER program (here: the test writes the freedesktop trash folders directly) flips the glyph in <= 2 s.
// The bin is a private one: tests/nav/run-trashlive.sh makes HOME/XDG_DATA_HOME BEFORE the private D-Bus session starts, so gvfsd-trash serves
// <XDG_DATA_HOME>/Trash. The test refuses to run anywhere else (the real bin is never touched).
// Measured latency (libfm: 250 ms debounce + an async count): ~0.3 s idle, up to ~1.5 s on a loaded machine; the per-transition budget here is
// 6 s (a slot that must hold on a busy CI box), and a transition above 2 s is reported as a warning.
#include "application.h"
#include "mainwindow.h"
#include "exploreranimation.h"
#include "explorerstyle_nav.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/folderview.h>
#include <QToolButton>
#include "explorericons.h"
#include "explorericonframe.h"
#include "explorerwindowsicons.h"
#include "synthetic_windows_set.h"
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QDir>
#include <QPainter>
#include <QTreeView>
#include <QTemporaryDir>
#include <gio/gio.h>
#include <pwd.h>
#include <unistd.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QPalette paletteFor(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
QString trashRoot() { return QString::fromLocal8Bit(qgetenv("XDG_DATA_HOME")) + u"/Trash"_s; }

// What gvfsd-trash ITSELF reports for trash:/// (a plain GIO query, nothing of the app): the number of items, or -1 with the reason. This is the line
// between the two kinds of failure of this test: when the daemon does not see the files the test wrote (its file monitor / inotify instance is
// missing, the daemon is slow to start, or it is wedged), nothing the app does can show them: that is the session, not the pane.
int daemonItemCount(QString* error) {
    if(qEnvironmentVariableIsSet("TRASHLIVE_SELFTEST_BLIND")) { if(error) *error = u"(selftest: the daemon is made blind)"_s; return -1; }   // proves the skip path
    GFile* gf = g_file_new_for_uri("trash:///");
    GError* err = nullptr;
    GFileInfo* info = g_file_query_info(gf, G_FILE_ATTRIBUTE_TRASH_ITEM_COUNT, G_FILE_QUERY_INFO_NONE, nullptr, &err);
    int count = -1;
    if(info) { count = int(g_file_info_get_attribute_uint32(info, G_FILE_ATTRIBUTE_TRASH_ITEM_COUNT)); g_object_unref(info); }
    else if(error) *error = QString::fromUtf8(err ? err->message : "no answer");
    if(err) g_error_free(err);
    g_object_unref(gf);
    return count;
}
// inotify instances in use by this user (every process) against the per-user limit: gvfsd-trash needs one for its monitor.
QString inotifyUse() {
    int used = 0;
    const QDir proc(u"/proc"_s);
    for(const QString& pid : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool number = false; pid.toInt(&number);
        if(!number) continue;
        const QDir fds(u"/proc/"_s + pid + u"/fd"_s);
        for(const QString& fd : fds.entryList(QDir::NoDotAndDotDot)) if(QFile::symLinkTarget(fds.filePath(fd)).contains(u"inotify"_s)) ++used;
    }
    QFile limit(u"/proc/sys/fs/inotify/max_user_instances"_s);
    const QString max = limit.open(QIODevice::ReadOnly) ? QString::fromLatin1(limit.readAll().trimmed()) : u"?"_s;
    return u"inotify fds open in this user's processes: %1 (the limit counts instances; a forked copy counts twice here), limit %2"_s.arg(used).arg(max);
}
}   // namespace

// A failed wait of the pane: the daemon is asked (paneShows); blind = skip with the reason, otherwise the failure is already recorded.
#define PANE_SHOWS(tree_, full_, items_, what_, ...) do { if(!paneShows(tree_, full_, items_, what_, ##__VA_ARGS__)) { if(!blind_.isEmpty()) QSKIP(qPrintable(blind_)); return; } } while(false)

class TrashLiveTest : public QObject {
    Q_OBJECT
    QTemporaryDir fx_;
    using WinPtr = std::unique_ptr<MainWindow>;
    QString blind_;   // set when gvfsd-trash itself did not see what the test wrote: the slot is skipped with this text (never a silent pass)

    // The pane must show `full` within the budget. When it does not: ask the daemon directly. If the DAEMON does not report `items` either, the session
    // is at fault (skip, with what it said and the inotify use); if it does, the pane really missed an update (a failure, with what the daemon said).
    bool paneShows(QTreeView* v, bool full, int items, const QString& what, int ms = 6000) {
        if(showsWithin(v, full, ms)) return true;
        QString error;
        const int says = daemonItemCount(&error);
        const QString facts = u"gvfsd-trash says item-count=%1%2; %3"_s.arg(says).arg(error.isEmpty() ? QString() : u" (%1)"_s.arg(error), inotifyUse());
        if(says != items) blind_ = u"environment, not the pane: %1 -- but gvfsd-trash reports %2 item(s) for the private bin, not %3 (%4): its file monitor does not see the files written to <XDG_DATA_HOME>/Trash in this session"_s.arg(what).arg(says).arg(items).arg(facts);
        else QTest::qFail(qPrintable(u"%1 -- gvfsd-trash DOES report %2 item(s) (%3) but the pane never changed"_s.arg(what, QString::number(items), facts)), __FILE__, __LINE__);
        return false;
    }

    static void putInTrash(const QString& name) {
        QVERIFY2(QDir().mkpath(trashRoot() + u"/files"_s) && QDir().mkpath(trashRoot() + u"/info"_s), "private Trash folders");
        QFile f(trashRoot() + u"/files/"_s + name); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        QFile i(trashRoot() + u"/info/"_s + name + u".trashinfo"_s); QVERIFY(i.open(QIODevice::WriteOnly));
        i.write("[Trash Info]\nPath=/nonexistent/" + name.toUtf8() + "\nDeletionDate=2026-12-02T10:00:00\n"); i.close();
    }
    static void takeOutOfTrash(const QString& name) {   // what "Restaurar" does to the folders
        QFile::remove(trashRoot() + u"/files/"_s + name); QFile::remove(trashRoot() + u"/info/"_s + name + u".trashinfo"_s);
    }
    static void emptyPrivateBin() {
        for(const QString& sub : {u"files"_s, u"info"_s}) {
            QDir d(trashRoot() + u'/' + sub);
            for(const QString& e : d.entryList(QDir::Files | QDir::NoDotAndDotDot)) d.remove(e);
        }
    }
    static QTreeView* navTree(MainWindow& w) { auto* pane = w.findChild<Fm::SidePane*>(); return pane ? explorerNavTree(pane) : nullptr; }
    static QModelIndex rowNamed(QTreeView* v, const QString& text) {
        for(int r = 0; r < v->model()->rowCount(); ++r) if(v->model()->index(r, 0).data().toString() == text) return v->model()->index(r, 0);
        return {};
    }
    // the 16x16 icon box of a top-level row (kIconLeft 36, centred in the 32 px item), as painted, and the same box drawn from the engine alone
    static QImage painted(QTreeView* v, const QModelIndex& row, QRgb* bg) {
        QCoreApplication::processEvents();
        const QRect r = v->visualRect(row);
        const QRect box(36, r.bottom() + 1 - 32 + 8, 16, 16);
        const QImage whole = v->viewport()->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        const double dpr = whole.width() / double(v->viewport()->width());
        if(bg) *bg = whole.pixel(qRound(30 * dpr), qRound((r.bottom() + 1 - 16) * dpr));
        return whole.copy(QRect(qRound(box.x() * dpr), qRound(box.y() * dpr), qRound(16 * dpr), qRound(16 * dpr)));
    }
    static QImage expected(bool full, QRgb bg, double dpr) {
        QImage im(qRound(16 * dpr), qRound(16 * dpr), QImage::Format_ARGB32);
        im.setDevicePixelRatio(dpr);
        im.fill(bg);
        QPainter p(&im);
        ExplorerIcons::trashIcon(full).paint(&p, QRect(0, 0, 16, 16), Qt::AlignCenter, QIcon::Normal);
        p.end();
        return im;
    }
    static bool same(const QImage& a, const QImage& b) { return a.size() == b.size() && a.convertToFormat(QImage::Format_ARGB32) == b.convertToFormat(QImage::Format_ARGB32); }
    // `what`: the state the pane must show now; waits up to 2 s (libfm debounces 250 ms and asks the count asynchronously)
    static bool showsWithin(QTreeView* v, bool full, int ms = 6000) {
        // test of the test: a pane that never shows the full bin (with TRASHLIVE_SELFTEST_BLIND the daemon is also made blind -> skip; without it the
        // daemon answers truthfully -> a failure that says so)
        if(full && (qEnvironmentVariableIsSet("TRASHLIVE_SELFTEST_BLIND") || qEnvironmentVariableIsSet("TRASHLIVE_SELFTEST_DEAFPANE"))) return false;
        QElapsedTimer t; t.start();
        do {
            QRgb bg = 0;
            const QModelIndex row = rowNamed(v, u"Lixeira"_s);
            if(row.isValid()) {
                const QImage got = painted(v, row, &bg);
                if(same(got, expected(full, bg, got.width() / 16.0))) { if(t.elapsed() > 2000) qWarning("slow trash update: %s after %lld ms (typical 300 ms)", full ? "full" : "empty", t.elapsed()); return true; }
            }
            QTest::qWait(25);
        } while(t.elapsed() < ms);
        return false;
    }
    WinPtr open(bool dark) {
        QApplication::setPalette(paletteFor(dark));
        WinPtr w(new MainWindow(Fm::FilePath::fromLocalPath(fx_.path().toUtf8().constData())));
        w->resize(1104, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::mouseMove(w.get(), QPoint(700, 500)); QTest::qWait(300);
        return w;
    }
    // one theme x scheme walk of the whole life of the bin
    void walk(const QString& theme, bool dark) {
        const QString tag = theme + (dark ? u"/dark"_s : u"/light"_s);
        emptyPrivateBin();
        auto w = open(dark);
        QTreeView* tree = navTree(*w);
        QVERIFY(tree);
        QElapsedTimer rowWait; rowWait.start();
        while(!rowNamed(tree, u"Lixeira"_s).isValid() && rowWait.elapsed() < 6000) QTest::qWait(50);   // PlacesModel asks gvfsd-trash first
        if(!rowNamed(tree, u"Lixeira"_s).isValid()) {
            // No row after 6 s. Ask the daemon itself: no answer = this session has no (working) trash:/// -> skip, saying why; it answers = the
            // pane had the information and never showed the row: that one is a failure and the message says so.
            QString error;
            const int says = daemonItemCount(&error);
            const QString facts = u"%1; %2"_s.arg(error.isEmpty() ? u"item-count=%1"_s.arg(says) : error, inotifyUse());
            if(says < 0) QSKIP(qPrintable(u"environment, not the pane: no Lixeira row after 6 s and gvfsd-trash does not answer trash:/// either (%1)"_s.arg(facts)));
            QFAIL(qPrintable(u"no Lixeira row after 6 s although gvfsd-trash answers trash:/// (%1): the places model asked once, too early, and never again"_s.arg(facts)));
        }
        PANE_SHOWS(tree, false, 0, tag + u": an empty bin must show the empty glyph"_s, 4000);
        // the two states are different pictures in this theme (else the test proves nothing)
        QRgb bg = 0; (void)painted(tree, rowNamed(tree, u"Lixeira"_s), &bg);
        QVERIFY2(!same(expected(true, bg, 1.0), expected(false, bg, 1.0)), qPrintable(tag + u": empty and full glyph are identical"_s));
        putInTrash(u"a.txt"_s);                                    // another program trashes a file
        PANE_SHOWS(tree, true, 1, tag + u": a file in the bin must show the full glyph within 2 s"_s);
        putInTrash(u"b.txt"_s);
        takeOutOfTrash(u"a.txt"_s);                                // one restored, one left: still full
        QTest::qWait(700);
        PANE_SHOWS(tree, true, 1, tag + u": still something in it"_s);
        takeOutOfTrash(u"b.txt"_s);                                // the last one restored / the bin emptied
        PANE_SHOWS(tree, false, 0, tag + u": the emptied bin must show the empty glyph within 2 s"_s);
        putInTrash(u"c.txt"_s);
        PANE_SHOWS(tree, true, 1, tag + u": filled again"_s);
        emptyPrivateBin();
        PANE_SHOWS(tree, false, 0, tag + u": emptied again"_s);
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(fx_.isValid()); }
    void cleanup() { emptyPrivateBin(); QApplication::setPalette(paletteFor(false)); }

    void fluentBinFollowsItsContents_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void fluentBinFollowsItsContents() { QFETCH(bool, dark); QVERIFY(!ExplorerIcons::windowsSetActive()); walk(u"fluent"_s, dark); }

    // Wave 34: the command bar on the Recycle Bin page follows the bin (the navigation pane's monitor, one per window): Esvaziar Recycle Bin + Restaurar todos os itens
    // only while the bin holds something, Restaurar os itens selecionados only with a selection, New and Copy dimmed.
    void commandBarOfTheLixeiraFollowsTheBin() {
        emptyPrivateBin();
        auto w = open(false);
        w->resize(1440, 642); QTest::qWait(200);
        QTreeView* tree = navTree(*w);
        QVERIFY(tree);
        QTRY_VERIFY_WITH_TIMEOUT(rowNamed(tree, u"Lixeira"_s).isValid(), 6000);
        PANE_SHOWS(tree, false, 0, u"the empty bin must show the empty glyph"_s, 4000);
        w->chdir(Fm::FilePath::fromUri("trash:///"));
        const auto shown = [&](const char* n) { auto* b = w->findChild<QAbstractButton*>(QString::fromLatin1(n)); return b && b->isVisibleTo(w.get()); };
        QTRY_VERIFY_WITH_TIMEOUT(w->currentPage() && w->currentPage()->path().hasUriScheme("trash"), 6000);
        QTest::qWait(300);
        QVERIFY(!shown("explorerEmptyTrash") && !shown("explorerRestoreAll"));       // an empty bin: those buttons do not exist
        QVERIFY(!w->findChild<QToolButton*>(u"explorerNew"_s)->isEnabled());
        putInTrash(u"a.txt"_s);
        QTRY_VERIFY_WITH_TIMEOUT(shown("explorerEmptyTrash") && shown("explorerRestoreAll"), 8000);
        QVERIFY(!shown("explorerRestoreSelected"));                                   // nothing selected
        QVERIFY(w->findChild<QToolButton*>(u"explorerEmptyTrash"_s)->isEnabled() && w->findChild<QToolButton*>(u"explorerRestoreAll"_s)->isEnabled());
        QVERIFY(!w->findChild<QToolButton*>(u"explorerCopy"_s)->isEnabled());
        QVERIFY(!w->findChild<QToolButton*>(u"explorerNew"_s)->isEnabled());
        auto* view = w->currentPage()->folderView()->childView();
        QTRY_VERIFY_WITH_TIMEOUT(view->model()->rowCount() >= 1, 8000);
        view->selectionModel()->select(view->model()->index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTRY_VERIFY_WITH_TIMEOUT(shown("explorerRestoreSelected"), 4000);
        QVERIFY(w->findChild<QToolButton*>(u"explorerCut"_s)->isEnabled() && w->findChild<QToolButton*>(u"explorerDelete"_s)->isEnabled());
        QVERIFY(!w->findChild<QToolButton*>(u"explorerCopy"_s)->isEnabled());
        view->selectionModel()->clearSelection();
        QTRY_VERIFY_WITH_TIMEOUT(!shown("explorerRestoreSelected"), 4000);
        takeOutOfTrash(u"a.txt"_s);                                                   // restored by another program: the buttons leave again
        QTRY_VERIFY_WITH_TIMEOUT(!shown("explorerEmptyTrash") && !shown("explorerRestoreAll"), 8000);
    }

    // The Windows theme with the (synthetic) downloaded icons: layer 1 answers (recyclebinempty.ico / recyclebinfull.ico colours differ).
    void windowsBinWithDownloadedIconsFollowsItsContents_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void windowsBinWithDownloadedIconsFollowsItsContents() {
        QFETCH(bool, dark);
        SyntheticWindows::Set set;
        QVERIFY(set.ok());
        QVERIFY(WindowsIcons::load(nullptr, false));
        ExplorerIcons::setWindowsSetPreferred(true); ExplorerIcons::setDownloadedIconsPreferred(true); ExplorerIcons::installTheme();
        const auto back = qScopeGuard([] { ExplorerIcons::setWindowsSetPreferred(false); ExplorerIcons::setDownloadedIconsPreferred(false); WindowsIcons::unload(); ExplorerIcons::installTheme(); });
        QVERIFY(ExplorerIcons::windowsSetActive());
        QVERIFY(ExplorerIcons::hasWindowsArt(u"recycle-bin-full"_s) && ExplorerIcons::hasWindowsArt(u"recycle-bin-empty"_s));
        // layer 1 really is the Hayden file of each state: the synthetic colour of recyclebinfull.ico vs recyclebinempty.ico
        const QColor full = SyntheticWindows::colorFor(WindowsIcons::manifest().fileFor(u"recycle-bin-full"_s));
        const QColor empty = SyntheticWindows::colorFor(WindowsIcons::manifest().fileFor(u"recycle-bin-empty"_s));
        QVERIFY(full != empty);
        walk(u"windows"_s, dark);
        if(QTest::currentTestResolved()) return;
        emptyPrivateBin();
        auto w = open(dark);
        QTreeView* tree = navTree(*w); QVERIFY(tree);
        QTRY_VERIFY_WITH_TIMEOUT(rowNamed(tree, u"Lixeira"_s).isValid(), 6000);
        PANE_SHOWS(tree, false, 0, u"the empty bin must show the empty glyph"_s, 4000);
        QImage e = painted(tree, rowNamed(tree, u"Lixeira"_s), nullptr);
        int nearEmpty = 0, nearFull = 0;
        for(int y = 0; y < e.height(); ++y) for(int x = 0; x < e.width(); ++x) { const QColor c = e.pixelColor(x, y); if(qAbs(c.hue() - empty.hue()) < 4 && c.saturation() > 150) ++nearEmpty; if(qAbs(c.hue() - full.hue()) < 4 && c.saturation() > 150) ++nearFull; }
        QVERIFY2(nearEmpty > 40 && nearFull == 0, "the empty bin row is the empty .ico");
        putInTrash(u"a.txt"_s);
        PANE_SHOWS(tree, true, 1, u"a file in the bin must show the full glyph"_s);
        e = painted(tree, rowNamed(tree, u"Lixeira"_s), nullptr);
        nearEmpty = nearFull = 0;
        for(int y = 0; y < e.height(); ++y) for(int x = 0; x < e.width(); ++x) { const QColor c = e.pixelColor(x, y); if(qAbs(c.hue() - empty.hue()) < 4 && c.saturation() > 150) ++nearEmpty; if(qAbs(c.hue() - full.hue()) < 4 && c.saturation() > 150) ++nearFull; }
        QVERIFY2(nearFull > 40 && nearEmpty == 0, "the full bin row is the full .ico");
    }

    // Windows theme, cache WITHOUT the two bin icons (a role the Hayden table lacks): layer 2 = our recycle-bin-empty/-full SVG, still two pictures.
    void redrawnLayerBinFollowsItsContents_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void redrawnLayerBinFollowsItsContents() {
        QFETCH(bool, dark);
        QTemporaryDir dir; QVERIFY(dir.isValid());
        WindowsIcons::Manifest m = WindowsIcons::manifest();
        QHash<QString, QByteArray> bytes;
        QVector<WindowsIcons::FileEntry> kept;
        for(auto f : m.files) {
            if(f.path.contains(u"recyclebin"_s)) continue;
            const QByteArray ico = SyntheticWindows::makeIco(SyntheticWindows::colorFor(f.path), {16, 32, 48, 256});
            bytes.insert(f.path, ico); f.size = ico.size(); f.sha256 = WindowsIcons::sha256Hex(ico); kept << f;
        }
        const int dropped = int(m.files.size() - kept.size());
        QVERIFY2(dropped >= 2, "the manifest has the two recycle bin icons");
        m.files = kept;
        for(auto it = m.roles.begin(); it != m.roles.end();) { if(it.value().contains(u"recyclebin"_s)) it = m.roles.erase(it); else ++it; }
        m.roleNames.removeIf([&](const QString& r) { return r.startsWith(u"recycle-bin"_s); });
        WindowsIcons::setManifestForTest(m);
        WindowsIcons::setCacheRootForTest(dir.filePath(u"icons-windows"_s));
        const auto restore = qScopeGuard([] { WindowsIcons::removeCache(); WindowsIcons::unload(); WindowsIcons::setManifestForTest(WindowsIcons::Manifest()); WindowsIcons::setCacheRootForTest(QString()); ExplorerIcons::setWindowsSetPreferred(false); ExplorerIcons::installTheme(); });
        const QString stage = WindowsIcons::makeStageDir();
        QVERIFY(!stage.isEmpty());
        for(const auto& f : std::as_const(m.files)) QVERIFY(WindowsIcons::writeStagedFile(stage, f, bytes.value(f.path)));
        QVERIFY(WindowsIcons::installStagedCache(stage) && WindowsIcons::load(nullptr, false));
        ExplorerIcons::setWindowsSetPreferred(true); ExplorerIcons::installTheme();
        QVERIFY(ExplorerIcons::windowsSetActive());
        QApplication::setPalette(paletteFor(dark));
        QVERIFY(!ExplorerIcons::hasWindowsArt(u"recycle-bin-full"_s) && !ExplorerIcons::hasWindowsArt(u"recycle-bin-empty"_s));
        QVERIFY(ExplorerIcons::hasRedrawnArt(u"recycle-bin-full"_s) && ExplorerIcons::hasRedrawnArt(u"recycle-bin-empty"_s));
        walk(u"redrawn"_s, dark);
        if(QTest::currentTestResolved()) return;
    }
};

int main(int argc, char** argv) {
    // The private bin must be the one gvfsd-trash serves: HOME/XDG_DATA_HOME and the bus come from tests/nav/run-trashlive.sh (set before the bus
    // started, so the daemon inherited them). Anything else = refuse (the real bin must never be touched).
    const QByteArray iso = qgetenv("TRASHLIVE_HOME");
    const passwd* pw = getpwuid(getuid());
    const QByteArray bus = qgetenv("DBUS_SESSION_BUS_ADDRESS");
    const bool ok = !iso.isEmpty() && qgetenv("HOME") == iso && qgetenv("XDG_DATA_HOME").startsWith(QByteArray(iso).append('/')) && !bus.isEmpty()
                    && bus != qgetenv("TRASHLIVE_INHERITED_BUS") && (!pw || iso != QByteArray(pw->pw_dir));
    if(!ok) {
        fprintf(stderr, "tst_trashlive: refusing to run outside tests/nav/run-trashlive.sh (HOME, XDG_DATA_HOME and the D-Bus session must be the private ones)\n");
        return 2;
    }
    qunsetenv("EXPLORER_ICON_SET");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"trashlive-test"_s);
    const QByteArray folderConfig = QByteArray(iso) + "/folders.conf";
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    TrashLiveTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_trashlive.moc"
