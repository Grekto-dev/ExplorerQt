// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 27 integration. The four branches of wave 26 were written apart:
//   * w26-name   renamed the app (ExplorerQt), moved the profile to ~/.config/explorerqt (copying the old folders on the first run) and wrote the About;
//   * w26-widths made the width of the navigation pane and the columns of each folder persistent (folder-views.json v2);
//   * w26-dnd    drags and drops onto folders of the list and of the navigation pane (card, label, highlight, spring-load, auto-scroll);
//   * w26-perf   only tools and documents.
// Here they work together. main() plants a profile of the FORMER name (settings, per-folder modes and columns, Home store with mode 0600, the
// Windows-icon cache) in a private HOME BEFORE the application starts, so the migration of the new name really runs; then: the stores read the
// new folder, the window opens with the restored pane width and columns, a drop finds its target on them, the debounces of the widths and the
// timers of the drag do not fight, and a live theme change repaints the drag pieces and the About.
#include "application.h"
#include "exploreraboutdialog.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorerbreadcrumb.h"
#include "explorercontent.h"
#include "explorerdragdrop.h"
#include "explorerfolderviews.h"
#include "explorerhomestore.h"
#include "explorerlegacymigration.h"
#include "explorerorigindata.h"
#include "explorerstyle_nav.h"
#include "explorertheme.h"
#include "explorerwindowsicons.h"
#include "settings.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMimeData>
#include <QScrollBar>
#include <QSplitter>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTranslator>
#include <QTreeView>
#include <sys/stat.h>

using namespace PCManFM;
using namespace PCManFM::ExplorerDnd;
using namespace Qt::StringLiterals;
using Cols = ExplorerFolderViews::Columns;

namespace {
QString g_home, g_fx;
QMap<QString, QByteArray> g_oldDigest;   // everything under the old folders, taken before the app started

QString hex(const QColor& c) { return c.name(QColor::HexRgb); }
void put(const QString& path, const QByteArray& data, mode_t mode) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(f.open(QIODevice::WriteOnly)) { f.write(data); f.close(); }
    ::chmod(QFile::encodeName(path).constData(), mode);
}
mode_t modeOf(const QString& path) { struct stat st; return ::stat(QFile::encodeName(path).constData(), &st) == 0 ? (st.st_mode & 07777) : mode_t(-1); }
QMap<QString, QByteArray> digestOf(const QString& root) {
    QMap<QString, QByteArray> m;
    QDirIterator it(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while(it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        QByteArray d = QByteArray::number(modeOf(fi.absoluteFilePath()), 8);
        if(fi.isFile()) { QFile f(fi.absoluteFilePath()); if(f.open(QIODevice::ReadOnly)) d += ' ' + QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex(); }
        m.insert(QDir(root).relativeFilePath(fi.absoluteFilePath()), d);
    }
    return m;
}
QMap<QString, QByteArray> oldFolders(const QString& cfg, const QString& data) {   // everything the old app left, keyed by its root so the roots cannot collide
    QMap<QString, QByteArray> all;
    for(const QString& r : {cfg + u"/win11-explorer-qt"_s, cfg + u"/Grekto"_s, data + u"/Grekto"_s}) {
        const auto m = digestOf(r);
        for(auto it = m.cbegin(); it != m.cend(); ++it) all.insert(r + u'|' + it.key(), it.value());
    }
    return all;
}
QString uriOf(const QString& dir) { return QString::fromUtf8(Fm::FilePath::fromLocalPath(dir.toUtf8().constData()).toString().get()); }
QMimeData* urlsOf(const QStringList& paths) {
    auto* m = new QMimeData;
    QList<QUrl> urls;
    for(const QString& p : paths) urls << QUrl::fromLocalFile(p);
    m->setUrls(urls);
    return m;
}
QString num(qlonglong n) { return QLocale().toString(n); }
struct Captured { Plan plan; QStringList sources; QString dest; };
}  // namespace

class W27IntTest : public QObject {
    Q_OBJECT
    QList<Captured> performed_;
    QStringList refusals_;
    bool entered_ = false;
    QTranslator pt_;

    static Settings& st() { return static_cast<Application*>(qApp)->settings(); }
    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    static QString configRoot() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation); }
    static QString profile() { return st().profileDir(st().profileName()); }
    static void setDark(bool dark) {
        ExplorerTheme::apply(dark ? ThemePreference::Dark : ThemePreference::Light);
        QCoreApplication::processEvents();
        QTest::qWait(80);
        QCoreApplication::processEvents();
    }
    std::unique_ptr<MainWindow> open(const QString& dir, int width = 1100) {
        std::unique_ptr<MainWindow> w(new MainWindow(fp(dir)));
        w->resize(width, 700);
        w->show();
        w->activateWindow();
        if(!QTest::qWaitForWindowExposed(w.get())) return nullptr;
        QTest::qWait(300);
        return w;
    }
    void restart(std::unique_ptr<MainWindow>& w) {   // "close the app, start it again": windows gone, memory dropped, everything re-read from the files
        w.reset();
        QCoreApplication::processEvents();
        ExplorerFolderViews::instance()->reload();
        st().load(st().profileName());
    }
    static QSplitter* splitterOf(MainWindow& w) { return w.findChild<QSplitter*>(u"splitter"_s); }
    static int paneWidth(MainWindow& w) { return splitterOf(w)->widget(0)->width(); }
    static QAbstractItemView* childOf(MainWindow& w) { return w.currentPage()->folderView()->childView(); }
    static QTreeView* detailsOf(MainWindow& w) { return qobject_cast<QTreeView*>(childOf(w)); }
    static QTreeView* navTree(MainWindow& w) { return w.findChild<QTreeView*>(u"explorerNavTree"_s); }
    static int rowOf(MainWindow& w, const QString& name) {
        View* v = w.currentPage()->folderView();
        for(int r = 0; r < v->model()->rowCount(); ++r) {
            const auto info = v->model()->fileInfoFromIndex(v->model()->index(r, 0));
            if(info && QString::fromStdString(info->name()) == name) return r;
        }
        return -1;
    }
    static void mouse(QWidget* target, QEvent::Type t, QPoint p, QPoint origin, Qt::MouseButton b, Qt::MouseButtons bs) {
        QMouseEvent e(t, QPointF(p), QPointF(origin + p), b, bs, Qt::NoModifier);
        QApplication::sendEvent(target, &e);
    }
    static void drag(QWidget* target, QPoint from, QPoint to, int steps = 6, bool release = true) {   // real mouse events on the widget the user would hit
        const QPoint origin = target->mapToGlobal(QPoint(0, 0));
        mouse(target, QEvent::MouseButtonPress, from, origin, Qt::LeftButton, Qt::LeftButton);
        for(int i = 1; i <= steps; ++i) { mouse(target, QEvent::MouseMove, from + (to - from) * i / steps, origin, Qt::NoButton, Qt::LeftButton); QCoreApplication::processEvents(); }
        if(release) mouse(target, QEvent::MouseButtonRelease, to, origin, Qt::LeftButton, Qt::NoButton);
    }
    static void dragHandle(MainWindow& w, int dx) {
        QWidget* h = splitterOf(w)->handle(1);
        const QPoint c(h->width() / 2, h->height() / 2);
        drag(h, c, c + QPoint(dx, 0));
    }
    static QPoint dividerOf(QHeaderView* h, int logical) { return QPoint(h->sectionViewportPosition(logical) + h->sectionSize(logical) - 1, h->height() / 2); }
    static void dragDivider(QTreeView* t, int logical, int dx) { QWidget* vp = t->header()->viewport(); const QPoint p = dividerOf(t->header(), logical); drag(vp, p, p + QPoint(dx, 0)); }
    static int storedNavWidth() { return QSettings(profile() + u"/settings.conf"_s, QSettings::IniFormat).value(u"Window/NavPaneWidth"_s, 0).toInt(); }
    // a drag-and-drop event as the window system delivers it to a viewport
    bool send(QWidget* viewport, QEvent::Type type, const QPoint& pos, QMimeData* mime, Qt::MouseButtons buttons = Qt::LeftButton,
              Qt::KeyboardModifiers mods = Qt::NoModifier) {
        const Qt::DropActions possible = Qt::CopyAction | Qt::MoveAction | Qt::LinkAction;
        if(type == QEvent::DragMove && !entered_) entered_ = send(viewport, QEvent::DragEnter, pos, mime, buttons, mods);
        QDropEvent* ev = nullptr;
        if(type == QEvent::DragEnter) ev = new QDragEnterEvent(pos, possible, mime, buttons, mods);
        else if(type == QEvent::DragMove) ev = new QDragMoveEvent(pos, possible, mime, buttons, mods);
        else ev = new QDropEvent(QPointF(pos), possible, mime, buttons, mods);
        QCoreApplication::sendEvent(viewport, ev);
        const bool accepted = ev->isAccepted();
        if(type == QEvent::DragEnter) entered_ = accepted;
        if(type == QEvent::Drop) entered_ = false;
        delete ev;
        return accepted;
    }
    static void waitForMountTable(const QString& path) {
        const QByteArray p = QFile::encodeName(path);
        for(int i = 0; i < 100 && !CrumbIO::realPlaceOfCached(p).ok; ++i) { CrumbIO::prewarmMountTable(); QTest::qWait(30); }
    }
    static QString tipNow() { auto* o = Session::instance().overlay(); return o ? o->tipLabel() : QString(); }
    static QPoint rowPoint(QAbstractItemView* v, int row, int column) { return v->visualRect(v->model()->index(row, column)).center(); }

private Q_SLOTS:
    void initTestCase() {
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        CrumbIO::setDecisionMaxAgeForTests(600000);   // (the decision looks at the REAL mount table of this machine, which must not be "old" in the middle of a test)
        if(pt_.load(u"pcmanfm-qt_pt_BR"_s, QStringLiteral(EXPLORER_QM_DIR))) QCoreApplication::installTranslator(&pt_);
        setPerformHookForTests([this](const Plan& plan, const QStringList& sources, const QString& dest) { performed_.append({plan, sources, dest}); });
        setRefusalHookForTests([this](const QString& text) { refusals_ << text; });
        HoverDwell::setDelayForTests(60);
        AutoScroller::setTimingForTests(15, 25);
        Session::setForceTestWindows(true);
        ExplorerTheme::apply(ThemePreference::Light);
    }
    void init() { performed_.clear(); refusals_.clear(); entered_ = false; }
    void cleanupTestCase() { setPerformHookForTests({}); setRefusalHookForTests({}); }

    // ---- (a) the stores live in the folder the migration made ---------------------------------------------------------------------------------
    void theMigrationCopiedTheStoresAndTheCacheAndLeftTheOldFoldersAlone() {
        const QString cfg = configRoot() + u"/explorerqt/w27int"_s;
        QVERIFY2(QFileInfo(cfg + u"/settings.conf"_s).isFile(), "settings.conf");
        QVERIFY2(QFileInfo(cfg + u"/folder-views.json"_s).isFile(), "folder-views.json (the widths / modes store)");
        QVERIFY2(QFileInfo(cfg + u"/home.conf"_s).isFile(), "home.conf (the Início store)");
        QCOMPARE(int(modeOf(cfg + u"/home.conf"_s)), 0600);
        QCOMPARE(int(modeOf(cfg + u"/folder-views.json"_s)), int(0644));   // modes are the originals'
        QVERIFY(QFileInfo(configRoot() + u"/explorerqt/transfer-dialog.conf"_s).isFile());   // the organisation-folder file of the old app
        const QString data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QVERIFY2(data.endsWith(u"/explorerqt"_s), qPrintable(data));
        QVERIFY(QFileInfo(data + u"/icons-windows/manifest.json"_s).isFile());
        QVERIFY(QFileInfo(data + u"/icons-windows/ico/folders__folder.ico"_s).isFile());
        QCOMPARE(WindowsIcons::cacheRoot(), data + u"/icons-windows"_s);   // the cache code reads exactly where the migration put it
        // copy only: the old folders are byte for byte what they were
        QCOMPARE(oldFolders(configRoot(), g_home + u"/.local/share"_s),
                 g_oldDigest);
    }
    void everyStoreUsesThePathFunctionsOfTheNewName() {
        QCOMPARE(QFileInfo(ExplorerFolderViews::instance()->file().isEmpty() ? profile() + u"/folder-views.json"_s : ExplorerFolderViews::instance()->file()).absoluteFilePath(),
                 QFileInfo(profile() + u"/folder-views.json"_s).absoluteFilePath());
        QVERIFY2(profile().startsWith(configRoot() + u"/explorerqt/"_s), qPrintable(profile()));
        QVERIFY(!profile().contains(u"win11"_s));
        // the Home store reads the migrated home.conf (Favourites + privacy switch come back)
        auto* home = ExplorerHomeStore::instance();
        QVERIFY(home->favorites().contains(u"file:///w27/favourite"_s));
        QVERIFY(!home->showRecent());
        // writing goes to the new folder too: nothing is created under the old one
        home->setShowFrequent(false);
        home->setShowFrequent(true);
        QVERIFY(!QFileInfo::exists(configRoot() + u"/win11-explorer-qt/w27int/home.conf.new"_s));
        QCOMPARE(oldFolders(configRoot(), g_home + u"/.local/share"_s),
                 g_oldDigest);
    }
    void themeIconsModeAndWidthsCameBack() {
        QCOMPARE(ExplorerTheme::toString(st().themePreference()), u"dark"_s);
        QVERIFY(st().windowsIconTheme());
        QCOMPARE(st().navPaneWidth(), 236);
        QCOMPARE(st().folderViewDefault(), Settings::factoryFolderViewDefault());   // p19: the last mode used (ExplorerMode) is no default; the key stays in the file
        QVERIFY(QSettings(profile() + u"/settings.conf"_s, QSettings::IniFormat).contains(u"FolderView/ExplorerMode"_s));
        auto* views = ExplorerFolderViews::instance();
        const auto a = views->lookup(uriOf(g_fx + u"/dst"_s));
        QVERIFY(a);
        QCOMPARE(QString::fromLatin1(a->mode), u"details"_s);
        const auto ac = views->columnsFor(uriOf(g_fx + u"/dst"_s));
        QVERIFY(ac);
        QCOMPARE(ac->widths.value(0), 310);
        QCOMPARE(ac->widths.value(3), 170);
        const auto b = views->lookup(uriOf(g_fx + u"/other"_s));
        QVERIFY(b);
        QCOMPARE(QString::fromLatin1(b->mode), u"xl"_s);
        ExplorerTheme::apply(ThemePreference::Light);
    }
    void theWindowOpensWithTheRestoredPaneAndColumns() {
        auto w = open(g_fx + u"/dst"_s);
        QVERIFY(w);
        QVERIFY2(qAbs(paneWidth(*w) - 236) <= 1, qPrintable(QString::number(paneWidth(*w))));
        QTreeView* t = detailsOf(*w);
        QVERIFY2(t, "the remembered mode of the folder is Detalhes");
        QCOMPARE(t->header()->sectionSize(0), 310);
        QCOMPARE(t->header()->sectionSize(3), 170);
        w->currentPage()->chdir(fp(g_fx + u"/other"_s));
        QTest::qWait(450);
        QVERIFY2(!detailsOf(*w) && qobject_cast<QListView*>(childOf(*w)), "the other folder keeps its own mode (Extra grandes)");
        QVERIFY2(qAbs(paneWidth(*w) - 236) <= 1, "the pane keeps its width across folders");
    }

    // ---- (b) drag and drop on the restored geometry -------------------------------------------------------------------------------------------
    void theHitTestOfThePaneFollowsTheRestoredWidth() {
        auto w = open(g_fx + u"/dst"_s);
        QVERIFY(w);
        QTreeView* tree = navTree(*w);
        QVERIFY(tree);
        QVERIFY2(tree->viewport()->width() > 200, qPrintable(u"the tree viewport is %1 px wide"_s.arg(tree->viewport()->width())));   // 236, not Windows' default 158
        // a point 14 px inside the right edge of the RESTORED pane is the tree; one right after the handle is the file list
        QModelIndex target;
        for(int r = 0; r < tree->model()->rowCount() && !target.isValid(); ++r) {
            const QModelIndex i = tree->model()->index(r, 0);
            const QPoint p(tree->viewport()->width() - 14, tree->visualRect(i).center().y());
            if(tree->indexAt(p) != i) continue;
            auto* mime = urlsOf({g_fx + u"/src/arq1.txt"_s});
            entered_ = false;
            if(send(tree->viewport(), QEvent::DragMove, p, mime) && tree->property("explorerNavDrop").value<QPersistentModelIndex>() == QPersistentModelIndex(i)) target = i;
            QDragLeaveEvent leave; QCoreApplication::sendEvent(tree->viewport(), &leave);
            entered_ = false;
            delete mime;
        }
        QVERIFY2(target.isValid(), "a folder of the pane takes the drop at the right edge of the restored width");
        const QPoint inTree = tree->viewport()->mapTo(w.get(), QPoint(tree->viewport()->width() - 14, tree->visualRect(target).center().y()));
        QWidget* hit = w->childAt(inTree);
        QVERIFY2(hit == tree->viewport(), "the widget under that point is the tree's viewport");
        QWidget* handle = splitterOf(*w)->handle(1);
        const QPoint right = handle->mapTo(w.get(), QPoint(handle->width() + 60, handle->height() / 2));
        QWidget* hit2 = w->childAt(right);
        QVERIFY2(hit2 && hit2 != tree->viewport() && !navTree(*w)->isAncestorOf(hit2) && w->currentPage()->folderView()->isAncestorOf(hit2), "right after the handle it is the file list (not the pane)");
        // the drop on the pane: move by default, Ctrl copies; the destination is the folder of that node
        waitForMountTable(g_fx);
        const QPoint p(tree->viewport()->width() - 14, tree->visualRect(target).center().y());
        for(const bool ctrl : {false, true}) {
            performed_.clear();
            auto* mime = urlsOf({g_fx + u"/src/arq2.txt"_s});
            const auto mods = ctrl ? Qt::ControlModifier : Qt::NoModifier;
            QVERIFY(send(tree->viewport(), QEvent::DragMove, p, mime, Qt::LeftButton, mods));
            QVERIFY(Session::instance().overlay() && Session::instance().overlay()->isVisible());
            QVERIFY2(tipNow().startsWith(ctrl ? u"Copiar para "_s : u"Mover para "_s), qPrintable(tipNow()));
            QVERIFY(send(tree->viewport(), QEvent::Drop, p, mime, Qt::NoButton, mods));
            QTRY_COMPARE_WITH_TIMEOUT(performed_.size(), 1, 1500);
            QCOMPARE(int(performed_[0].plan.action), int(ctrl ? Qt::CopyAction : Qt::MoveAction));
            QVERIFY2(QFileInfo(performed_[0].dest).isDir(), qPrintable(performed_[0].dest));
            QCOMPARE(tree->property("explorerNavDrop").value<QPersistentModelIndex>().isValid(), false);
            QVERIFY(!Session::instance().overlay()->isVisible());
            delete mime;
        }
        QVERIFY2(qAbs(paneWidth(*w) - 236) <= 1, "dropping does not change the pane");
    }
    void dropsWorkInDetailsAndIconsWithTheRestoredPane_data() {
        QTest::addColumn<QString>("mode");
        QTest::newRow("details") << u"details"_s;
        QTest::newRow("medium icons") << u"m"_s;
        QTest::newRow("list") << u"list"_s;
    }
    void dropsWorkInDetailsAndIconsWithTheRestoredPane() {
        QFETCH(QString, mode);
        auto w = open(g_fx + u"/dst"_s);
        QVERIFY(w);
        QVERIFY(explorerApplyViewMode(w->currentPage(), mode.toLatin1().constData()));
        QTest::qWait(300);
        QVERIFY2(qAbs(paneWidth(*w) - 236) <= 1, "changing the view does not touch the pane");
        QAbstractItemView* child = childOf(*w);
        const int alfa = rowOf(*w, u"Alfa"_s);
        QVERIFY(alfa >= 0);
        waitForMountTable(g_fx);
        const QPoint over = rowPoint(child, alfa, 0);
        QVERIFY2(child->viewport()->rect().contains(over), "the folder is visible");
        auto* mime = urlsOf({g_fx + u"/src/arq3.txt"_s});
        QVERIFY(send(child->viewport(), QEvent::DragMove, over, mime));
        QCOMPARE(child->property("explorerDropRow").toInt(), alfa + 1);
        QCOMPARE(tipNow(), u"Mover para Alfa"_s);
        QVERIFY(send(child->viewport(), QEvent::DragMove, over, mime, Qt::LeftButton, Qt::ControlModifier));
        QCOMPARE(tipNow(), u"Copiar para Alfa"_s);
        QVERIFY(send(child->viewport(), QEvent::Drop, over, mime, Qt::NoButton));
        QTRY_COMPARE_WITH_TIMEOUT(performed_.size(), 1, 1500);
        QCOMPARE(int(performed_[0].plan.action), int(Qt::MoveAction));
        QVERIFY(performed_[0].dest.endsWith(u"/dst/Alfa"_s));
        QCOMPARE(child->property("explorerDropRow").toInt(), 0);
        delete mime;
    }
    void springLoadAndAutoScrollDoNotFightTheWidthDebounce() {
        auto w = open(g_fx + u"/many"_s);
        QVERIFY(w);
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
        QTest::qWait(300);
        QTreeView* tree = navTree(*w);
        QTreeView* list = detailsOf(*w);
        QVERIFY(tree && list);
        // 1. the user drags the divider (a debounced write is now pending) and, within the 300 ms, a drag runs over the pane (spring-load, auto-scroll)
        const int before = paneWidth(*w);
        QWidget* handle = splitterOf(*w)->handle(1);
        const QPoint c(handle->width() / 2, handle->height() / 2);
        drag(handle, c, c + QPoint(-40, 0), 4, true);
        const int chosen = paneWidth(*w);
        QVERIFY2(chosen < before - 25, qPrintable(u"%1 -> %2"_s.arg(before).arg(chosen)));
        auto* mime = urlsOf({g_fx + u"/src/arq1.txt"_s});
        entered_ = false;
        const int bottom = tree->viewport()->height() - 3;   // inside the auto-scroll zone of the pane
        for(int i = 0; i < 12; ++i) {
            send(tree->viewport(), QEvent::DragMove, QPoint(tree->viewport()->width() - 14, i % 2 ? bottom : 40), mime);
            QTest::qWait(20);
        }
        QDragLeaveEvent leave; QCoreApplication::sendEvent(tree->viewport(), &leave);
        entered_ = false;
        QCOMPARE(paneWidth(*w), chosen);                                   // the drag timers did not move the divider
        QTRY_COMPARE_WITH_TIMEOUT(storedNavWidth(), chosen, 1500);          // and the debounce wrote the width the USER chose
        // 2. the same with a column divider and the auto-scroll of the list (120 folders, pointer at the bottom edge)
        const int nameBefore = list->header()->sectionSize(0);
        dragDivider(list, 0, +37);
        const int nameAfter = list->header()->sectionSize(0);
        QVERIFY2(nameAfter > nameBefore + 20, qPrintable(u"%1 -> %2"_s.arg(nameBefore).arg(nameAfter)));
        const int vbefore = list->verticalScrollBar()->value();
        QVERIFY2(ExplorerFolderViews::instance()->hasPendingWrite(), "the column write is waiting for its debounce while the drag runs");
        for(int i = 0; i < 14; ++i) {
            send(list->viewport(), QEvent::DragMove, QPoint(40, list->viewport()->height() - 3), mime);
            QTest::qWait(30);
        }
        QVERIFY2(list->verticalScrollBar()->value() > vbefore, "the list scrolled while the pointer sat at its bottom edge");
        QCOMPARE(list->header()->sectionSize(0), nameAfter);                // nothing resized the column
        QDragLeaveEvent leave2; QCoreApplication::sendEvent(list->viewport(), &leave2);
        entered_ = false;
        delete mime;
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        const auto cols = ExplorerFolderViews::instance()->columnsFor(uriOf(g_fx + u"/many"_s));
        QVERIFY(cols);
        QCOMPARE(cols->widths.value(0), nameAfter);
        QCOMPARE(storedNavWidth(), chosen);
        // restart: both come back
        restart(w);
        w = open(g_fx + u"/many"_s);
        QVERIFY(w);
        QVERIFY2(qAbs(paneWidth(*w) - chosen) <= 1, qPrintable(u"%1 vs %2"_s.arg(paneWidth(*w)).arg(chosen)));
        QCOMPARE(detailsOf(*w)->header()->sectionSize(0), nameAfter);
    }

    // ---- (c) custom columns: the hit test and the action rule -----------------------------------------------------------------------------------
    void withCustomColumnsAFolderIsHitInAnyColumnAndTheActionRuleHolds() {
        st().setNavPaneWidth(236);
        auto w = open(g_fx + u"/dst"_s);
        QVERIFY(w);
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));   // (the slots above picked other modes for this folder: the choice is remembered per folder)
        QTest::qWait(300);
        QTreeView* t = detailsOf(*w);
        QVERIFY(t);
        // another layout in this folder: narrow name column, the date wider; stored by the real path (a divider dragged)
        dragDivider(t, 0, -70);
        const int name = t->header()->sectionSize(0);
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        QCOMPARE(ExplorerFolderViews::instance()->columnsFor(uriOf(g_fx + u"/dst"_s))->widths.value(0), name);
        restart(w);
        w = open(g_fx + u"/dst"_s);
        QVERIFY(w);
        t = detailsOf(*w);
        QVERIFY(t);
        QCOMPARE(t->header()->sectionSize(0), name);
        const int alfa = rowOf(*w, u"Alfa"_s);
        QVERIFY(alfa >= 0);
        waitForMountTable(g_fx);
        const int cols = t->header()->count();
        int hits = 0;
        for(int logical = 0; logical < cols; ++logical) {
            if(t->isColumnHidden(logical) || t->header()->sectionSize(logical) < 24) continue;
            const QPoint p(t->header()->sectionViewportPosition(logical) + t->header()->sectionSize(logical) / 2, t->visualRect(t->model()->index(alfa, 0)).center().y());
            if(!t->viewport()->rect().contains(p)) continue;
            performed_.clear();
            auto* mime = urlsOf({g_fx + u"/src/arq1.txt"_s});
            entered_ = false;
            QVERIFY2(send(t->viewport(), QEvent::DragMove, p, mime), qPrintable(u"column %1"_s.arg(logical)));
            QCOMPARE(t->property("explorerDropRow").toInt(), alfa + 1);
            QCOMPARE(tipNow(), u"Mover para Alfa"_s);                                                  // same volume: move
            QVERIFY(send(t->viewport(), QEvent::DragMove, p, mime, Qt::LeftButton, Qt::ControlModifier));
            QCOMPARE(tipNow(), u"Copiar para Alfa"_s);                                                 // Ctrl: copy
            QVERIFY(send(t->viewport(), QEvent::Drop, p, mime, Qt::NoButton, Qt::ControlModifier));
            QTRY_COMPARE_WITH_TIMEOUT(performed_.size(), 1, 1500);
            QCOMPARE(int(performed_[0].plan.action), int(Qt::CopyAction));
            QVERIFY(performed_[0].dest.endsWith(u"/dst/Alfa"_s));
            delete mime;
            ++hits;
        }
        QVERIFY2(hits >= 3, "a folder takes the drop over each visible column");
        // a file row is not a target: the drop goes to the folder being shown
        const int file = rowOf(*w, u"note.txt"_s);
        QVERIFY(file >= 0);
        auto* mime = urlsOf({g_fx + u"/src/arq2.txt"_s});
        entered_ = false;
        QVERIFY(send(t->viewport(), QEvent::DragMove, rowPoint(t, file, 0), mime));
        QCOMPARE(t->property("explorerDropRow").toInt(), 0);
        QDragLeaveEvent leave; QCoreApplication::sendEvent(t->viewport(), &leave);
        entered_ = false;
        delete mime;
        // a folder dropped into itself is refused whatever the columns say
        performed_.clear(); refusals_.clear();
        auto* self = urlsOf({g_fx + u"/dst/Alfa"_s});
        const QPoint onAlfa = rowPoint(t, alfa, 0);
        QVERIFY(send(t->viewport(), QEvent::DragMove, onAlfa, self));
        QVERIFY2(!send(t->viewport(), QEvent::Drop, onAlfa, self, Qt::NoButton), "the drop of a folder into itself is refused (ignored)");
        QTRY_COMPARE_WITH_TIMEOUT(refusals_.size(), 1, 1500);
        QVERIFY(performed_.isEmpty());
        delete self;
    }

    // ---- (d) the About of the united tree -------------------------------------------------------------------------------------------------------
    void theAboutShowsTheNameTheVersionAndTheNumbersOfTheUnitedTree() {
        auto w = open(g_fx + u"/dst"_s);
        QVERIFY(w);
        auto* action = w->findChild<QAction*>(u"actionAbout"_s);
        QVERIFY(action);
        bool inspected = false;
        QTimer::singleShot(0, w.get(), [&] {
            auto* d = qobject_cast<ExplorerAboutDialog*>(QApplication::activeModalWidget());
            QVERIFY(d);
            const auto close = qScopeGuard([&] { d->reject(); });
            inspected = true;
            QCOMPARE(d->findChild<QLabel*>(u"aboutName"_s)->text(), u"ExplorerQt"_s);
            QVERIFY(d->findChild<QLabel*>(u"aboutVersion"_s)->text().contains(u"0.4.1"_s));
            QCOMPARE(QCoreApplication::applicationVersion(), u"0.4.1"_s);
            QVERIFY(d->windowTitle().contains(u"ExplorerQt"_s));
            const QString origin = d->browser(ExplorerAboutDialog::PageOrigin)->toPlainText();
            using namespace ExplorerOriginData;
            for(const QString& n : {num(kHeadLines), num(kHeadFiles), num(kBaseLines), num(kFilesNew), num(kFilesRewritten), num(kTestFiles), num(kTestLines), num(kCtestEntries)})
                QVERIFY2(origin.contains(n), qPrintable(n));
            QVERIFY2(!origin.contains(u"win11-explorer-qt"_s) && !origin.contains(u"Win11 Explorer"_s), "the page names only the current app");
            // the tree the numbers were measured at holds the four lots (tests/test_w27_origin.py checks the history; here the shipped constants)
            QVERIFY(kHeadFiles > 150);                // 150 files was the count before the wave (drag and drop, widths and the new About added files)
            QVERIFY(kCtestEntries > 227);             // 227 entries was the count before the wave
        });
        action->trigger();
        QVERIFY(inspected);
    }

    // ---- (e) the theme, live ----------------------------------------------------------------------------------------------------------------------
    void aLiveThemeChangeRepaintsTheDragPiecesTheHighlightsAndTheAbout() {
        setDark(false);
        auto w = open(g_fx + u"/dst"_s);
        QVERIFY(w);
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
        QTest::qWait(250);
        waitForMountTable(g_fx);
        QTreeView* t = detailsOf(*w);
        QTreeView* tree = navTree(*w);
        QVERIFY(t && tree);
        const int alfa = rowOf(*w, u"Alfa"_s);
        // a drag over the list (card + label + highlight) ...
        auto* mime = urlsOf({g_fx + u"/src/arq1.txt"_s, g_fx + u"/src/arq2.txt"_s});
        const QPoint over = rowPoint(t, alfa, 0);
        QVERIFY(send(t->viewport(), QEvent::DragMove, over, mime));
        auto* overlay = Session::instance().overlay();
        QVERIFY(overlay && overlay->isVisible());
        overlay->setCard(QIcon(), 2);
        const QRect card = overlay->cardRect();
        const QRect tip = overlay->tipRect();
        const auto cardEdge = [&] { return overlay->renderForTest(1).toImage().pixelColor(card.left() + 50, card.top()); };
        const auto tipFill = [&] { return overlay->renderForTest(1).toImage().pixelColor(tip.left() + 15, tip.top() + 2); };
        const auto rowFill = [&] {
            const QImage img = t->viewport()->grab().toImage();
            const QPoint at(t->header()->sectionViewportPosition(0) + t->header()->sectionSize(0) - 12, over.y());
            return img.pixelColor(int(at.x() * img.devicePixelRatio()), int(at.y() * img.devicePixelRatio()));
        };
        QCOMPARE(hex(cardEdge()), u"#585858"_s);
        QCOMPARE(hex(tipFill()), u"#f9f9f9"_s);
        QCOMPARE(hex(rowFill()), hex(explorerContentTokens(false).dropFill));
        // ... and the About open at the same time
        auto* about = new ExplorerAboutDialog(w.get());
        about->show();
        QVERIFY(QTest::qWaitForWindowExposed(about));
        const auto aboutDark = [&] {
            const QImage img = about->browser(ExplorerAboutDialog::PageAbout)->viewport()->grab().toImage();
            return img.pixelColor(2, 2).lightness() < 128;
        };
        QVERIFY(!aboutDark());
        // the theme flips live
        setDark(true);
        QCOMPARE(hex(cardEdge()), u"#2b2b2b"_s);                    // the card outline follows the theme
        QCOMPARE(hex(tipFill()), u"#f9f9f9"_s);                      // the label keeps its measured colours in both themes
        QTRY_COMPARE_WITH_TIMEOUT(hex(rowFill()), hex(explorerContentTokens(true).dropFill), 2000);   // the folder under the drag is repainted
        QCOMPARE(hex(explorerContentTokens(true).dropFill), u"#626262"_s);
        QTRY_VERIFY_WITH_TIMEOUT(aboutDark(), 2000);                 // the About re-rendered
        QVERIFY(Session::instance().overlay()->isVisible());         // the drag itself was not disturbed
        QCOMPARE(t->property("explorerDropRow").toInt(), alfa + 1);
        // the pane's highlight follows too
        QDragLeaveEvent leave; QCoreApplication::sendEvent(t->viewport(), &leave);
        entered_ = false;
        QModelIndex node;
        QPoint p;
        for(int r = 0; r < tree->model()->rowCount() && !node.isValid(); ++r) {
            const QModelIndex i = tree->model()->index(r, 0);
            const QPoint q(tree->viewport()->width() - 12, tree->visualRect(i).center().y());
            entered_ = false;
            if(send(tree->viewport(), QEvent::DragMove, q, mime) && tree->property("explorerNavDrop").value<QPersistentModelIndex>().isValid()) { node = i; p = q; }
        }
        QVERIFY(node.isValid());
        const auto navFill = [&] { const QImage img = tree->viewport()->grab().toImage(); return img.pixelColor(int(p.x() * img.devicePixelRatio()), int(p.y() * img.devicePixelRatio())); };
        QTRY_COMPARE_WITH_TIMEOUT(hex(navFill()), u"#626262"_s, 2000);
        setDark(false);
        QTRY_COMPARE_WITH_TIMEOUT(hex(navFill()), u"#cce8ff"_s, 2000);
        QTRY_VERIFY_WITH_TIMEOUT(!aboutDark(), 2000);
        QDragLeaveEvent leave2; QCoreApplication::sendEvent(tree->viewport(), &leave2);
        entered_ = false;
        delete about;
        delete mime;
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    g_home = home.path();
    g_fx = g_home + u"/fx"_s;
    const QString cfg = g_home + u"/.config"_s, data = g_home + u"/.local/share"_s;
    qputenv("HOME", g_home.toUtf8());
    qputenv("XDG_CONFIG_HOME", cfg.toUtf8());
    qputenv("XDG_CACHE_HOME", (g_home + u"/.cache"_s).toUtf8());
    qputenv("XDG_DATA_HOME", data.toUtf8());
    qputenv("XDG_STATE_HOME", (g_home + u"/.local/state"_s).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    qputenv("QT_QPA_PLATFORMTHEME", "");
    // the fixture: dst/{Alfa,Beta,note.txt}, other/Gama, src/arq{1,2,3}.txt, many/pasta000..119
    for(const char* d : {"dst/Alfa", "dst/Beta", "other/Gama", "src"}) QDir().mkpath(g_fx + u'/' + QString::fromLatin1(d));
    for(int i = 0; i < 120; ++i) QDir().mkpath(g_fx + u"/many/pasta%1"_s.arg(i, 3, 10, QLatin1Char('0')));
    for(const char* f : {"dst/note.txt", "src/arq1.txt", "src/arq2.txt", "src/arq3.txt"}) put(g_fx + u'/' + QString::fromLatin1(f), "x", 0644);
    // a profile of the FORMER name, as the old app left it (profile "w27int")
    const QString old = cfg + u"/win11-explorer-qt/w27int"_s;
    put(old + u"/settings.conf"_s, "[Appearance]\nIconTheme=windows\nTheme=dark\n[FolderView]\nExplorerMode=details\n[Window]\nNavPaneWidth=236\n", 0644);
    QJsonObject folders;
    QJsonObject a; a.insert(u"mode"_s, u"details"_s); a.insert(u"cw"_s, QJsonObject{{u"0"_s, 310}, {u"3"_s, 170}}); a.insert(u"t"_s, 1.0);
    QJsonObject b; b.insert(u"mode"_s, u"xl"_s); b.insert(u"t"_s, 2.0);
    folders.insert(uriOf(g_fx + u"/dst"_s), a);
    folders.insert(uriOf(g_fx + u"/other"_s), b);
    put(old + u"/folder-views.json"_s, QJsonDocument(QJsonObject{{u"version"_s, 2}, {u"folders"_s, folders}}).toJson(QJsonDocument::Compact), 0644);
    put(old + u"/home.conf"_s, "[Privacy]\nShowRecentFiles=false\n[Favorites]\nItems=file:///w27/favourite\n", 0600);
    put(cfg + u"/Grekto/win11-explorer-qt/transfer-dialog.conf"_s, "[Dialog]\nDetails=true\n", 0600);
    put(data + u"/Grekto/win11-explorer-qt/icons-windows/manifest.json"_s, "{\"ok\":true}", 0644);
    put(data + u"/Grekto/win11-explorer-qt/icons-windows/ico/folders__folder.ico"_s, QByteArray(3000, '\x42'), 0644);
    g_oldDigest = oldFolders(cfg, data);
    PCManFM::Application app(argc, argv);   // the first run of the new name: the folders above are copied here
    app.init();
    app.settings().load(u"w27int"_s);
    Fm::FolderConfig::init((g_home + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    W27IntTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_w27int.moc"
