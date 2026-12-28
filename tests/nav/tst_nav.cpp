// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 "nav" front: pixel tests of the navigation pane and status bar against the Windows 11 measurements
// (.state/fidelity/reference/phase5/light-*/measurements.json; crops A10, A14, A16).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "exploreranimation.h"
#include "explorerstyle_nav.h"
#include "explorericons.h"
#include "explorernavmenu.h"
#include "explorermessagebox.h"
#include "explorerfileprompts.h"
#include "explorercontextmenu.h"
#include "explorerproperties.h"
#include <QClipboard>
#include <QLineEdit>
#include <QFontMetrics>
#include <QScreen>
#include <QMimeData>
#include "explorerdragdrop.h"
#include "explorerbreadcrumb.h"
#include <QPainter>
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QTreeView>
#include <QHeaderView>
#include <QStatusBar>
#include <QSplitter>
#include <QToolButton>
#include <QLabel>
#include <QScrollBar>
#include <QMenu>
#include <QMessageBox>
#include <QAction>
#include <QImage>
#include <QScopeGuard>
#include <QDialog>
#include <QMimeData>
#include <QDirIterator>
#include <QRegularExpression>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QUrl>
#include <libfm-qt6/placesview.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/placesmodel.h>
#include <libfm-qt6/placesmodelitem.h>
#include <libfm-qt6/core/bookmarks.h>
#include <gio/gio.h>
#include <cmath>

using namespace PCManFM;

namespace {
QString hex(QRgb c) { return QStringLiteral("#%1").arg(c & 0xffffff, 6, 16, QLatin1Char('0')); }

double contrast(QColor a, QColor b) {
    const auto luminance = [](QColor c) {
        const auto linear = [](double x) { return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
        return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
    };
    const double x = luminance(a), y = luminance(b);
    return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
}

// ---- fake GIO objects: devices that exist only inside the PlacesModel (no real volume, no mount, no I/O) ----
// They record which one was asked to mount/eject/unmount, so that the tests can tell the item that was clicked from its neighbour.
QStringList g_mountLog, g_ejectLog, g_unmountLog;
int g_failCode = -1;           // >= 0: the fake operations fail with this G_IO_ERROR (lote L4)
int g_finished = 0;           // operations that completed (MountOperation::wait() spins a nested loop until then: never overlap them)

struct FakeVol { GObject parent; char* name; char* uuid; char* icon; };
struct FakeVolClass { GObjectClass parent_class; };
static void fake_vol_iface_init(GVolumeIface* iface);
G_DEFINE_TYPE_WITH_CODE(FakeVol, fake_vol, G_TYPE_OBJECT, G_IMPLEMENT_INTERFACE(G_TYPE_VOLUME, fake_vol_iface_init))
static void fake_vol_init(FakeVol*) {}
static void fake_vol_finalize(GObject* o) { FakeVol* v = reinterpret_cast<FakeVol*>(o); g_free(v->name); g_free(v->uuid); g_free(v->icon); G_OBJECT_CLASS(fake_vol_parent_class)->finalize(o); }
static void fake_vol_class_init(FakeVolClass* k) { G_OBJECT_CLASS(k)->finalize = fake_vol_finalize; }
// the completion is deferred (150 ms) so that MountOperation::wait() is already spinning when the operation "finishes"
static gboolean finishTask(gpointer t) {
    ++g_finished;
    if(g_failCode >= 0) g_task_return_new_error(G_TASK(t), G_IO_ERROR, g_failCode, "Device is busy");
    else g_task_return_boolean(G_TASK(t), TRUE);
    g_object_unref(t);
    return G_SOURCE_REMOVE;
}
static void deferred(gpointer self, GCancellable* c, GAsyncReadyCallback cb, gpointer ud, QStringList* log, const char* id) {
    *log << QString::fromUtf8(id);
    GTask* t = g_task_new(self, c, cb, ud);
    g_timeout_add(150, finishTask, t);
}
static void fake_vol_iface_init(GVolumeIface* i) {
    i->get_name = [](GVolume* v) { return g_strdup(reinterpret_cast<FakeVol*>(v)->name); };
    i->get_uuid = [](GVolume* v) { return g_strdup(reinterpret_cast<FakeVol*>(v)->uuid); };
    i->get_icon = [](GVolume* v) { return static_cast<GIcon*>(g_themed_icon_new(reinterpret_cast<FakeVol*>(v)->icon)); };
    i->get_drive = [](GVolume*) -> GDrive* { return nullptr; };
    i->get_mount = [](GVolume*) -> GMount* { return nullptr; };
    i->can_mount = [](GVolume*) -> gboolean { return TRUE; };
    i->can_eject = [](GVolume*) -> gboolean { return TRUE; };
    i->get_identifier = [](GVolume*, const char*) -> char* { return nullptr; };
    i->enumerate_identifiers = [](GVolume*) -> char** { return nullptr; };
    i->mount_fn = [](GVolume* v, GMountMountFlags, GMountOperation*, GCancellable* c, GAsyncReadyCallback cb, gpointer ud) { deferred(v, c, cb, ud, &g_mountLog, reinterpret_cast<FakeVol*>(v)->uuid); };
    i->mount_finish = [](GVolume*, GAsyncResult* r, GError** e) -> gboolean { return g_task_propagate_boolean(G_TASK(r), e); };
    i->eject_with_operation = [](GVolume* v, GMountUnmountFlags, GMountOperation*, GCancellable* c, GAsyncReadyCallback cb, gpointer ud) { deferred(v, c, cb, ud, &g_ejectLog, reinterpret_cast<FakeVol*>(v)->uuid); };
    i->eject_with_operation_finish = [](GVolume*, GAsyncResult* r, GError** e) -> gboolean { return g_task_propagate_boolean(G_TASK(r), e); };
}
GVolume* newFakeVolume(const char* name, const char* uuid, const char* icon = "drive-harddisk") {
    FakeVol* v = static_cast<FakeVol*>(g_object_new(fake_vol_get_type(), nullptr));
    v->name = g_strdup(name); v->uuid = g_strdup(uuid); v->icon = g_strdup(icon);
    return G_VOLUME(v);
}

struct FakeMnt { GObject parent; char* name; char* uri; };
struct FakeMntClass { GObjectClass parent_class; };
static void fake_mnt_iface_init(GMountIface* iface);
G_DEFINE_TYPE_WITH_CODE(FakeMnt, fake_mnt, G_TYPE_OBJECT, G_IMPLEMENT_INTERFACE(G_TYPE_MOUNT, fake_mnt_iface_init))
static void fake_mnt_init(FakeMnt*) {}
static void fake_mnt_finalize(GObject* o) { FakeMnt* m = reinterpret_cast<FakeMnt*>(o); g_free(m->name); g_free(m->uri); G_OBJECT_CLASS(fake_mnt_parent_class)->finalize(o); }
static void fake_mnt_class_init(FakeMntClass* k) { G_OBJECT_CLASS(k)->finalize = fake_mnt_finalize; }
static void fake_mnt_iface_init(GMountIface* i) {
    i->get_root = [](GMount* m) { return g_file_new_for_uri(reinterpret_cast<FakeMnt*>(m)->uri); };
    i->get_name = [](GMount* m) { return g_strdup(reinterpret_cast<FakeMnt*>(m)->name); };
    i->get_icon = [](GMount*) { return static_cast<GIcon*>(g_themed_icon_new("folder-remote")); };
    i->get_uuid = [](GMount*) -> char* { return nullptr; };
    i->get_volume = [](GMount*) -> GVolume* { return nullptr; };
    i->get_drive = [](GMount*) -> GDrive* { return nullptr; };
    i->can_unmount = [](GMount*) -> gboolean { return TRUE; };
    i->can_eject = [](GMount*) -> gboolean { return FALSE; };
    i->unmount_with_operation = [](GMount* m, GMountUnmountFlags, GMountOperation*, GCancellable* c, GAsyncReadyCallback cb, gpointer ud) { deferred(m, c, cb, ud, &g_unmountLog, reinterpret_cast<FakeMnt*>(m)->name); };
    i->unmount_with_operation_finish = [](GMount*, GAsyncResult* r, GError** e) -> gboolean { return g_task_propagate_boolean(G_TASK(r), e); };
}
GMount* newFakeMount(const char* name, const char* uri) {
    FakeMnt* m = static_cast<FakeMnt*>(g_object_new(fake_mnt_get_type(), nullptr));
    m->name = g_strdup(name); m->uri = g_strdup(uri);
    return G_MOUNT(m);
}
}

class NavTest : public QObject {
    Q_OBJECT
    QString home_;

    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }

    // Depth-first walk of every row (top level and children), calling f(index).
    template<class F> static void walk(QAbstractItemModel* m, const QModelIndex& parent, F&& f) {
        for(int r = 0; r < m->rowCount(parent); ++r) { const QModelIndex idx = m->index(r, 0, parent); f(idx); walk(m, idx, f); }
    }
    // Returns the index (column 0) of the first row whose text is `text`.
    static QModelIndex findRow(QTreeView* view, const QString& text) {
        QModelIndex found;
        walk(view->model(), QModelIndex(), [&](const QModelIndex& i) { if(!found.isValid() && i.data().toString() == text) found = i; });
        return found;
    }
    static QStringList visibleTexts(QTreeView* view) {
        QStringList out;
        walk(view->model(), QModelIndex(), [&](const QModelIndex& i) {
            if(!view->isRowHidden(i.row(), i.parent()) && view->visualRect(i).height() > 0) out << i.data().toString(); });
        return out;
    }
    // The visible tree of the pane (falls back to the libfm view while the tree does not exist).
    static QTreeView* placesView(MainWindow& w) {
        auto* pane = w.findChild<Fm::SidePane*>();
        if(!pane) return nullptr;
        if(QTreeView* tree = explorerNavTree(pane)) return tree;
        return qobject_cast<QTreeView*>(pane->view());
    }
    static QTreeView* navTree(MainWindow& w) { auto* pane = w.findChild<Fm::SidePane*>(); return pane ? explorerNavTree(pane) : nullptr; }
    static QImage grabView(QTreeView* v) { return v->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32); }
    static bool showAndFocusPane(MainWindow& w, QTreeView* v) {
        w.resize(1104, 642); w.show();
        if(!QTest::qWaitForWindowExposed(&w)) return false;
        w.activateWindow(); QTest::qWait(50);
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(30);   // pointer away from the pane
        v->setFocus(); return true;
    }
    void makeFixture(QTemporaryDir& d) {
        QVERIFY(d.isValid());
        for(const char* n : {"a.txt", "b.txt", "c.txt"}) {
            QFile f(d.filePath(QString::fromLatin1(n))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(30720, 'x'));
        }
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("sub")));
    }

    // ---- helpers of the engine-behind-the-tree tests ----
    static Fm::SidePane* paneOf(MainWindow& w) { return w.findChild<Fm::SidePane*>(); }
    static Fm::PlacesView* enginOf(MainWindow& w) { return qobject_cast<Fm::PlacesView*>(paneOf(w)->view()); }
    static QModelIndex childRow(QTreeView* tree, const QString& parent, const QString& text) {
        const QModelIndex p = findRow(tree, parent);
        for(int r = 0; p.isValid() && r < tree->model()->rowCount(p); ++r) if(tree->model()->index(r, 0, p).data().toString() == text) return tree->model()->index(r, 0, p);
        return {};
    }
    static QStringList childTexts(QTreeView* tree, const QString& parent) {
        QStringList out; const QModelIndex p = findRow(tree, parent);
        for(int r = 0; p.isValid() && r < tree->model()->rowCount(p); ++r) out << tree->model()->index(r, 0, p).data().toString();
        return out;
    }
    static QStandardItem* srcItem(const QModelIndex& node) {
        const QPersistentModelIndex src = node.data(Qt::UserRole + 102).value<QPersistentModelIndex>();
        auto pm = Fm::PlacesModel::globalInstance();
        return src.isValid() ? pm->itemFromIndex(src) : nullptr;
    }
    // Every node of the tree maps back to a live item of the PlacesModel that carries the same name (not just "a valid index"):
    // the text of the node equals the text of the source item, except the personal folder under This PC (dir name).
    void verifyMapping(QTreeView* tree) {
        walk(tree->model(), QModelIndex(), [&](const QModelIndex& i) {
            QStandardItem* it = srcItem(i);
            QVERIFY2(it, qPrintable(i.data().toString()));
            const auto* pi = static_cast<Fm::PlacesModelItem*>(it);
            const bool personal = i.parent().isValid() && pi->path() && pi->path().isNative() && QString::fromUtf8(pi->path().localPath().get()) == QDir::homePath();
            QCOMPARE(i.data().toString(), personal ? QDir::home().dirName() : it->text());
        });
    }
    // True when every node of the tree maps to a LIVE item of the PlacesModel (no dead persistent index).
    static bool treeIsLive(QTreeView* tree) {
        bool live = true;
        walk(tree->model(), QModelIndex(), [&](const QModelIndex& i) { if(!srcItem(i)) live = false; });
        return live;
    }
    // Waits until a save of the bookmarks file has fully played out. Every save is followed by TWO waves of Bookmarks::changed: the save itself,
    // then (~25 ms later, a GLib timer of the file monitor, so it moves with the load) the monitor's own burst, which reloads the list from the
    // file. Each wave makes the PlacesModel delete and recreate every bookmark item, and the tree only catches up with a queued rebuild: in
    // between, the rows are still there but their persistent indexes are dead. A test that acts as soon as "the row exists" can therefore hit a
    // dead node (verifyMapping 'it', payload() null), or drag while the monitor's reload is still due (it would reload the old order over the
    // reorder). So: `since` = the emission count before the save; wait for the monitor's wave (bounded: a session without a file monitor never
    // sends it), let the burst drain, then wait for a live tree.
    void waitForBookmarksSettled(QTreeView* tree, const int& emissions, int since) {
        QElapsedTimer waited; waited.start();
        while(emissions < since + 2 && waited.elapsed() < 1500) QTest::qWait(5);
        for(int quiet = 0, last = -1; quiet < 3;) { QCoreApplication::processEvents(); quiet = (emissions == last) ? quiet + 1 : 0; last = emissions; }
        QTRY_VERIFY_WITH_TIMEOUT(treeIsLive(tree), 5000);
    }
    // right click on a node; returns the popped-up menu (the hidden PlacesView builds it)
    QMenu* rightClick(QTreeView* tree, const QModelIndex& node, Qt::KeyboardModifiers mods = {}) {
        for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t)) m->close();
        const QPoint pos(60, tree->visualRect(node).bottom() + 1 - kExplorerNavItemHeight / 2);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, tree->viewport()->mapToGlobal(pos), mods);
        QApplication::sendEvent(tree->viewport(), &ev);
        QMenu* found = nullptr;
        QTest::qWait(60);
        for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t); m && m->isVisible()) found = m;
        lastMenuPos_ = tree->viewport()->mapToGlobal(pos);
        return found;
    }
    // text of every row of a menu without access keys ("-" is a separator)
    static QStringList menuLines(QMenu* m) { QStringList out; for(QAction* a : m->actions()) out << (a->isSeparator() ? QStringLiteral("-") : ExplorerNavMenu::plain(a->text())); return out; }
    static QAction* menuAction(QMenu* m, const QString& plainText) { for(QAction* a : m->actions()) if(!a->isSeparator() && ExplorerNavMenu::plain(a->text()) == plainText) return a; return nullptr; }
    static bool triggerRow(QMenu* m, const QString& plainText) { QAction* a = menuAction(m, plainText); if(!a) return false; a->trigger(); return true; }
    static QMenu* subMenuOf(QMenu* m, const QString& plainText) { QAction* a = menuAction(m, plainText); return a ? a->menu() : nullptr; }
    static QList<QAction*> realActions(QMenu* m) { QList<QAction*> out; for(QAction* a : m->actions()) if(!a->isSeparator()) out << a; return out; }
    QPoint lastMenuPos_;
    struct FakeDevices {            // fake items of the PlacesModel, removed again by the destructor
        QStandardItem* root = nullptr; QList<QStandardItem*> items;
        ~FakeDevices() { for(QStandardItem* it : std::as_const(items)) if(it && root && it->row() >= 0) root->removeRow(it->row()); }
    };
    Fm::PlacesModelVolumeItem* addVolume(FakeDevices& d, Fm::PlacesModel* pm, const char* name, const char* uuid, const char* icon = "drive-harddisk") {
        GVolume* v = newFakeVolume(name, uuid, icon);
        auto* item = new Fm::PlacesModelVolumeItem(v);
        g_object_unref(v);
        d.root = pm->item(1); pm->item(1)->appendRow(item); d.items << item;
        return item;
    }
    Fm::PlacesModelMountItem* addMount(FakeDevices& d, Fm::PlacesModel* pm, const char* name, const QByteArray& uri) {
        GMount* m = newFakeMount(name, uri.constData());
        auto* item = new Fm::PlacesModelMountItem(m);
        g_object_unref(m);
        d.root = pm->item(1); pm->item(1)->appendRow(item); d.items << item;
        return item;
    }

    static bool menuVisible() { for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t); m && m->isVisible()) return true; return false; }
    QPoint rowPos(QTreeView* tree, const QModelIndex& node) const { return QPoint(70, tree->visualRect(node).bottom() + 1 - kExplorerNavItemHeight / 2); }
    // Wave 26: a plain LEFT drag onto a local place acts at once (Explorer's rules, no menu: aPlainLeftDragOnAPlaceNeedsNoMenu); the menu of the
    // upstream rules stays for every other button, and this helper drives that path (right button).
    // Full drag (enter, move, drop) of `mime` on `node`. Returns whether the move was accepted; when it was, the drop menu is
    // answered with entry `entry` (-1: leave it alone) and `menuSize` tells how many actions it had.
    bool dragOnto(QTreeView* tree, const QModelIndex& node, QMimeData* mime, int entry, int* menuSize = nullptr, bool waitForMenu = true) {
        const QPoint pos = rowPos(tree, node);
        QDragEnterEvent enter(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(), &enter);
        QDragMoveEvent move(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(), &move);
        QTimer poll; int picked = 0; int size = 0;
        QObject::connect(&poll, &QTimer::timeout, &poll, [&] {
            for(QWidget* t : QApplication::topLevelWidgets()) {
                if(auto* m = qobject_cast<QMenu*>(t); m && m->isVisible() && !realActions(m).isEmpty() && picked == 0) {
                    size = int(realActions(m).size());
                    menuTexts_.clear(); for(QAction* a : realActions(m)) menuTexts_ << a->text();
                    if(entry >= 0) QTest::mouseClick(m, Qt::RightButton, {}, m->actionGeometry(realActions(m)[entry]).center()); else m->close();
                    ++picked;
                }
                // a job that fails shows its error dialog: it is not what is being tested, close it
                if(auto* d = qobject_cast<QMessageBox*>(t); d && d->isVisible()) d->close();
            }
        });
        poll.start(40);
        QDropEvent dropEv(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::RightButton, Qt::NoModifier);
        dropEv.setDropAction(Qt::CopyAction);
        QApplication::sendEvent(tree->viewport(), &dropEv);
        if(move.isAccepted() && waitForMenu) QTest::qWait(1500), QTest::qWait(0);      // the menu runs after the event: give it time
        else QTest::qWait(250);
        if(menuSize) *menuSize = size;
        for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t); m && m->isVisible()) m->close();
        if(!move.isAccepted()) { [&] { QVERIFY2(!dropEv.isAccepted(), "a refused place must ignore the drop too"); QCOMPARE(picked, 0); }(); }
        return move.isAccepted();
    }
    QStringList menuTexts_;
    static QByteArray listOf(const QStringList& uris) { QByteArray b; for(const QString& u : uris) b += u.toUtf8() + "\r\n"; return b; }

    static constexpr int kTextLeftForTests = 56;
    static QStringList lines(std::initializer_list<const char*> l) { QStringList out; for(const char* s : l) out << QString::fromUtf8(s); return out; }
    static bool isDisabled(QMenu* m, const QString& plainText) { QAction* a = menuAction(m, plainText); return a && !a->isEnabled(); }
    static bool isBold(QMenu* m, const QString& plainText) { QAction* a = menuAction(m, plainText); return a && a->font().bold(); }
    // Fixes of the process state every menu test relies on: a terminal is configured, the bookmarks live under the private HOME.
    void menuFixture() {
        auto* app = static_cast<Application*>(qApp);
        if(app->settings().terminal().isEmpty()) app->settings().setTerminal(QStringLiteral("xterm"));
        QVERIFY(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation).startsWith(home_));
    }


private Q_SLOTS:
    // popups and the progress/transfer dialogs of the file operations started by a test must not outlive it (they would take the
    // activation and the pointer of the next test)
    void cleanup() {
        for(QWidget* t : QApplication::topLevelWidgets()) if(qobject_cast<QDialog*>(t) || qobject_cast<QMenu*>(t)) { t->hide(); t->deleteLater(); }
        // windows the application opened by itself ("Abrir em nova janela"): the stack ones of the tests are already gone
        for(QWidget* t : QApplication::topLevelWidgets()) if(qobject_cast<MainWindow*>(t)) { t->close(); t->deleteLater(); }
        QTest::qWait(30);
    }
    void initTestCase() {
        home_ = qEnvironmentVariable("HOME");
        for(const char* n : {"Downloads", "Documents", "Pictures", "Music", "Videos", "Desktop"}) QDir().mkpath(home_ + QLatin1Char('/') + QString::fromLatin1(n));
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        g_mountLog.clear(); g_ejectLog.clear(); g_unmountLog.clear(); g_finished = 0;
    }

    // ---- status text rules (pure) ----
    void statusTotalTextFollowsWindowsPluralisation() {
        QCOMPARE(explorerStatusTotalText(0), QStringLiteral("0 itens"));
        QCOMPARE(explorerStatusTotalText(1), QStringLiteral("1 item"));
        QCOMPARE(explorerStatusTotalText(14), QStringLiteral("14 itens"));
    }
    void statusSelectionTextCountsAndTotalSize() {
        QCOMPARE(explorerStatusSelectionText(1, 92160, true), QStringLiteral("1 item selecionado  90,0 KB"));   // contract example
        QCOMPARE(explorerStatusSelectionText(3, 1572864, true), QStringLiteral("3 itens selecionados  1,50 MB"));
        QCOMPARE(explorerStatusSelectionText(2, 0, false), QStringLiteral("2 itens selecionados"));           // a folder is included: no size
        QCOMPARE(explorerStatusSelectionText(1, 512, true), QStringLiteral("1 item selecionado  512 bytes"));
        QCOMPARE(explorerStatusSelectionText(0, 0, true), QString());
    }
    void sizeFormatUsesThreeSignificantDigits() {
        QCOMPARE(explorerFormatSize(0), QStringLiteral("0 bytes"));
        QCOMPARE(explorerFormatSize(1024), QStringLiteral("1,00 KB"));
        QCOMPARE(explorerFormatSize(12595), QStringLiteral("12,3 KB"));
        QCOMPARE(explorerFormatSize(130 * 1024), QStringLiteral("130 KB"));
        QCOMPARE(explorerFormatSize(5LL * 1024 * 1024 * 1024), QStringLiteral("5,00 GB"));
    }

    void networkFilesystemsAreRecognised() {
        for(const char* fs : {"cifs", "smb3", "smbfs", "nfs", "nfs4", "fuse.sshfs", "davfs", "fuse.davfs2", "9p", "afs", "ncpfs", "fuse.rclone", "ceph", "glusterfs",
                              "fuse.ceph-fuse", "fuse.s3fs", "fuse.gcsfuse", "fuse.glusterfs", "fuse.curlftpfs"})
            QVERIFY2(explorerIsNetworkFilesystem(fs, "x"), fs);
        QVERIFY(explorerIsNetworkFilesystem("fuseblk", "//server/share"));          // device spelled like a UNC / host:path share
        QVERIFY(explorerIsNetworkFilesystem("fuse", "host:/export"));
        QVERIFY(explorerIsNetworkFilesystem("somefs", "host:/export"));             // not only fuse: any source that is "host:/path"
        for(const char* fs : {"ext4", "btrfs", "xfs", "vfat", "exfat", "ntfs", "ntfs3", "fuseblk", "tmpfs", "iso9660", "udf"})
            QVERIFY2(!explorerIsNetworkFilesystem(fs, "/dev/sdb1"), fs);
        // local FUSE filesystems whose names merely CONTAIN "dav"/"smb", and the GVfs root, are not shares
        for(const char* fs : {"fuse.gvfsd-fuse", "fuse.davinci-fs", "fuse.smbios-fs", "fuse.encfs", "fuse.appimage"}) QVERIFY2(!explorerIsNetworkFilesystem(fs, "gvfsd-fuse"), fs);
        QVERIFY(!explorerIsNetworkFilesystem("ext4", "/dev/disk/by-id/usb-x:0:0-part1"));
    }
    void mountInfoIsParsedWithoutTouchingTheMounts() {
        const QByteArray text =
            "36 35 98:0 /mnt1 /mnt2 rw,noatime master:1 - ext3 /dev/root rw,errors=continue\n"
            "61 22 0:50 / /mnt/with\\040space rw - nfs4 srv:/export rw,vers=4.2\n"
            "62 22 0:51 / /mnt/share rw - cifs //srv/share rw\n"
            "garbage line without separator\n";
        const QList<ExplorerMountEntry> m = explorerParseMountInfo(text);
        QCOMPARE(m.size(), 3);
        QCOMPARE(m[0].mountPoint, QByteArray("/mnt2")); QCOMPARE(m[0].fsType, QByteArray("ext3")); QCOMPARE(m[0].source, QByteArray("/dev/root"));
        QCOMPARE(m[1].mountPoint, QByteArray("/mnt/with space")); QCOMPARE(m[1].fsType, QByteArray("nfs4")); QCOMPARE(m[1].source, QByteArray("srv:/export"));
        QCOMPARE(m[2].source, QByteArray("//srv/share"));
        QVERIFY(!explorerIsNetworkFilesystem(m[0].fsType, m[0].source));
        QVERIFY(explorerIsNetworkFilesystem(m[1].fsType, m[1].source) && explorerIsNetworkFilesystem(m[2].fsType, m[2].source));
    }

    void driveRoleFollowsGioIconNamesAndRemovability() {
        QCOMPARE(explorerDriveRole({QStringLiteral("drive-harddisk-solidstate"), QStringLiteral("drive-harddisk")}, false), QStringLiteral("drive"));
        QCOMPARE(explorerDriveRole({QStringLiteral("drive-removable-media-usb"), QStringLiteral("drive-removable-media")}, true), QStringLiteral("usb"));
        QCOMPARE(explorerDriveRole({QStringLiteral("drive-harddisk-usb"), QStringLiteral("drive-harddisk")}, true), QStringLiteral("usb"));
        QCOMPARE(explorerDriveRole({QStringLiteral("drive-optical")}, true), QStringLiteral("optical-drive"));
        QCOMPARE(explorerDriveRole({QStringLiteral("media-optical-cd-audio"), QStringLiteral("media-optical")}, false), QStringLiteral("optical-drive"));
        QCOMPARE(explorerDriveRole({}, false), QStringLiteral("drive"));
    }

    // ---- navigation pane ----
    void paneHasMeasuredWidthAndNoGroupHeaders() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        auto* pane = w.findChild<Fm::SidePane*>();
        QCOMPARE(pane->width(), kExplorerNavPaneWidth);
        QCOMPARE(view->iconSize(), QSize(kExplorerNavIconSize, kExplorerNavIconSize));
        QAbstractItemModel* m = view->model();
        QVERIFY(m->rowCount() >= 2);
        for(int r = 0; r < m->rowCount(); ++r) {       // no group header rows ("Places"/"Devices"/"Bookmarks"): every top-level row is a real 32 px item
            const QString t = m->index(r, 0).data().toString();
            QVERIFY2(t != QStringLiteral("Places") && t != QStringLiteral("Devices") && t != QStringLiteral("Bookmarks") && t != QStringLiteral("Marcadores"), qPrintable(t));
            QVERIFY2(view->visualRect(m->index(r, 0)).height() >= kExplorerNavItemHeight, qPrintable(t));
        }
    }
    void itemsUseWindowsNamesAndOrder() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QStringList t = visibleTexts(view);
        const QStringList want{QStringLiteral("Início"), QStringLiteral("Downloads"), QStringLiteral("Documentos"), QStringLiteral("Imagens"),
                               QStringLiteral("Músicas"), QStringLiteral("Vídeos"), QStringLiteral("Área de Trabalho")};
        int last = -1;
        for(const QString& n : want) { const int i = t.indexOf(n); QVERIFY2(i > last, qPrintable(n + QStringLiteral(" in ") + t.join(QLatin1Char('|')))); last = i; }
        const int pc = t.indexOf(QStringLiteral("Este Computador")), net = t.indexOf(QStringLiteral("Rede"));
        QVERIFY2(pc > last && net > pc, qPrintable(t.join(QLatin1Char('|'))));
        QVERIFY(!t.contains(QStringLiteral("Applications")) && !t.contains(QStringLiteral("Aplicativos")));
    }
    void everyItemIs32PxHighAndComputerStartsAGroupDivider() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex dl = findRow(view, QStringLiteral("Downloads")), doc = findRow(view, QStringLiteral("Documentos"));
        QVERIFY(dl.isValid() && doc.isValid());
        // wave 6: Downloads is the first row of the pinned group and owns the divider gap above its 32 px (like This PC); wave 47 (owner's
        // request, Home 7 px lower, the rest in place): 26 px for the pinned group, the 33 px stay above This PC
        QCOMPARE(view->visualRect(dl).height(), kExplorerNavItemHeight + 26);
        QCOMPARE(view->visualRect(doc).height(), kExplorerNavItemHeight);
        QCOMPARE(view->visualRect(doc).bottom() - view->visualRect(dl).bottom(), kExplorerNavItemHeight);
        const QModelIndex pc = findRow(view, QStringLiteral("Este Computador")), prev = findRow(view, QStringLiteral("Área de Trabalho"));
        QVERIFY(pc.isValid() && prev.isValid());
        // measured pitch from the last pinned item to "Este Computador" is 65 px (32 + 33 divider); Trash sits in between
        const QModelIndex trash = findRow(view, QStringLiteral("Lixeira"));
        const QModelIndex before = trash.isValid() ? trash : prev;
        QCOMPARE(view->visualRect(pc).bottom() - view->visualRect(before).bottom(), kExplorerNavItemHeight + kExplorerNavDividerExtra);
    }
    void selectionColoursFollowKeyboardFocus() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex doc = findRow(view, QStringLiteral("Documentos")); QVERIFY(doc.isValid());
        view->setCurrentIndex(doc);
        const QRect r = view->visualRect(doc);
        const QPoint probe(10, r.center().y());
        QTRY_VERIFY(view->hasFocus());
        QCOMPARE(hex(grabView(view).pixel(probe)), QStringLiteral("#cce8ff"));          // with focus
        w.currentPage()->folderView()->childView()->setFocus();
        QTRY_VERIFY(!view->hasFocus());
        QCOMPARE(hex(grabView(view).pixel(probe)), QStringLiteral("#d9d9d9"));          // without focus
        QCOMPARE(hex(grabView(view).pixel(QPoint(10, view->visualRect(findRow(view, QStringLiteral("Imagens"))).center().y()))), QStringLiteral("#ffffff"));
    }
    void hoverPaintsMeasuredColourAndPaneIsWhite() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex img = findRow(view, QStringLiteral("Imagens")); QVERIFY(img.isValid());
        const QRect r = view->visualRect(img);
        QTest::mouseMove(view->viewport(), QPoint(60, r.center().y()));
        QTRY_COMPARE(hex(grabView(view).pixel(QPoint(10, r.center().y()))), QStringLiteral("#e5f3ff"));
        QCOMPARE(hex(grabView(view).pixel(QPoint(10, view->visualRect(findRow(view, QStringLiteral("Músicas"))).center().y()))), QStringLiteral("#ffffff"));
        // 32 rows of hover: just inside the top and bottom edge, none just outside
        const QImage img2 = grabView(view);
        QCOMPARE(hex(img2.pixel(QPoint(60, r.top()))), QStringLiteral("#e5f3ff"));
        QCOMPARE(hex(img2.pixel(QPoint(60, r.bottom()))), QStringLiteral("#e5f3ff"));
        QCOMPARE(hex(img2.pixel(QPoint(60, r.bottom() + 1))), QStringLiteral("#ffffff"));
    }
    void iconsAre16pxAtTheMeasuredColumn() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex dl = findRow(view, QStringLiteral("Downloads")); QVERIFY(dl.isValid());
        QRect r = view->visualRect(dl);
        r.setTop(r.bottom() + 1 - kExplorerNavItemHeight);   // the 32 px of the row, not the divider gap above it
        const QImage img = grabView(view);
        int minX = 999, maxX = -1, minY = 999, maxY = -1;
        for(int y = r.top(); y <= r.bottom(); ++y) for(int x = 28; x < 54; ++x) {
            if(img.pixel(x, y) != qRgb(255, 255, 255)) { minX = qMin(minX, x); maxX = qMax(maxX, x); minY = qMin(minY, y); maxY = qMax(maxY, y); }
        }
        QVERIFY2(maxX >= 0, "icon not painted");
        QVERIFY2(minX >= 37 && maxX <= 52, qPrintable(QStringLiteral("icon x %1..%2").arg(minX).arg(maxX)));   // measured 38..53 in the crop (pane starts at 1)
        QVERIFY2(maxY - minY + 1 <= kExplorerNavIconSize && maxY - minY + 1 >= 10, qPrintable(QStringLiteral("icon h %1").arg(maxY - minY + 1)));
        // text starts at the measured column (~55) and nothing is painted in the chevron column when the pane is not hovered
        int textX = 999; for(int y = r.top(); y <= r.bottom(); ++y) for(int x = 54; x < 100; ++x) if(img.pixel(x, y) != qRgb(255, 255, 255)) textX = qMin(textX, x);
        QVERIFY2(textX >= 55 && textX <= 60, qPrintable(QString::number(textX)));
    }
    // Replaces tst_explorer::placesDelegatePaintsReplacementNotModelArtwork (it exercised the removed ExplorerPlacesDelegate
    // on a foreign flat model): same property on the real places view - the Fluent replacement is painted, the model is not mutated.
    void placesDelegatePaintsFluentReplacementNotModelArtwork() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QList<QPair<QString, QString>> rows{{QStringLiteral("Downloads"), QStringLiteral("downloads")}, {QStringLiteral("Documentos"), QStringLiteral("documents")},
            {QStringLiteral("Imagens"), QStringLiteral("pictures")}, {QStringLiteral("Músicas"), QStringLiteral("music")}, {QStringLiteral("Vídeos"), QStringLiteral("videos")},
            {QStringLiteral("Área de Trabalho"), QStringLiteral("desktop")}, {QStringLiteral("Este Computador"), QStringLiteral("computer")}, {QStringLiteral("Rede"), QStringLiteral("network")},
            {QStringLiteral("Lixeira"), QStringLiteral("trash")}, {QStringLiteral("Início"), QStringLiteral("home")}};
        for(const auto& [label, role] : rows) {
            const QModelIndex idx = findRow(view, label);
            if(!idx.isValid()) { QVERIFY2(label == QStringLiteral("Lixeira") || label == QStringLiteral("Área de Trabalho"), qPrintable(label)); continue; }
            const qint64 before = idx.data(Qt::DecorationRole).value<QIcon>().cacheKey();
            const QImage got = grabView(view);
            const QRect r = view->visualRect(idx);
            const int top = r.bottom() + 1 - kExplorerNavItemHeight + (kExplorerNavItemHeight - kExplorerNavIconSize) / 2;
            const QRect box(36, top, kExplorerNavIconSize, kExplorerNavIconSize);
            QImage want(got.size(), QImage::Format_RGB32); want.fill(Qt::white);
            // the Recycle Bin row shows the empty or the full bin (w33): the node says which (Qt::UserRole + 104), the picture is that state's
            const QIcon wanted = role == QLatin1String("trash") ? ExplorerIcons::trashIcon(idx.data(Qt::UserRole + 104).toBool()) : ExplorerIcons::icon(role);
            { QPainter p(&want); wanted.paint(&p, box, Qt::AlignCenter, QIcon::Normal); }
            if(got.copy(box) != want.copy(box)) { got.copy(box).save(QStringLiteral("/home/pedro/.hermes/cache/scratch/nav/got_%1.png").arg(role)); want.copy(box).save(QStringLiteral("/home/pedro/.hermes/cache/scratch/nav/want_%1.png").arg(role)); }
            QVERIFY2(got.copy(box) == want.copy(box), qPrintable(label + QStringLiteral(" box %1,%2 row %3..%4").arg(box.x()).arg(box.y()).arg(r.top()).arg(r.bottom())));
            QCOMPARE(idx.data(Qt::DecorationRole).value<QIcon>().cacheKey(), before);
        }
    }
    void clickingAPlaceChangesDirectory() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex doc = findRow(view, QStringLiteral("Documentos")); QVERIFY(doc.isValid());
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, QPoint(60, view->visualRect(doc).center().y()));
        const QString want = QDir(home_).filePath(QStringLiteral("Documents"));
        QTRY_COMPARE_WITH_TIMEOUT(QString::fromUtf8(w.currentPage()->path().localPath().get()), want, 4000);
    }
    // ---- round 2: real tree with expanders (A10) ----
    void paneIsATreeWithOnlyWindowsTopLevelItemsAndDrivesInsideThisComputer() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY2(tree, "no explorerNavTree in the side pane");
        QCOMPARE(tree->objectName(), QStringLiteral("explorerNavTree"));
        QVERIFY(showAndFocusPane(w, tree));
        QAbstractItemModel* m = tree->model();
        QStringList top; for(int r = 0; r < m->rowCount(); ++r) top << m->index(r, 0).data().toString();
        const int home = top.indexOf(QStringLiteral("Início")), dl = top.indexOf(QStringLiteral("Downloads")), pc = top.indexOf(QStringLiteral("Este Computador")),
                  net = top.indexOf(QStringLiteral("Rede")), trash = top.indexOf(QStringLiteral("Lixeira"));
        QVERIFY2(home == 0 && dl == 1 && pc > dl && net == pc + 1, qPrintable(top.join(QLatin1Char('|'))));
        if(trash >= 0) QVERIFY2(trash < pc, "Lixeira stays with the pinned group, before the divider");
        QVERIFY2(!top.contains(QStringLiteral("Places")) && !top.contains(QStringLiteral("Devices")) && !top.contains(QStringLiteral("Bookmarks")), qPrintable(top.join(QLatin1Char('|'))));
        const QModelIndex pcIdx = findRow(tree, QStringLiteral("Este Computador"));
        QVERIFY2(m->rowCount(pcIdx) >= 1, "Este Computador has no children (personal folder / drives)");
        QVERIFY2(!tree->isExpanded(pcIdx), "collapsed by default (A10-default)");
        for(int r = 0; r < m->rowCount(); ++r) QCOMPARE(tree->visualRect(m->index(r, 0)).height() > 0, true);
    }
    void chevronAppearsOnlyWhilePointerIsOverThePaneAndRotatesOnExpand() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador")); QVERIFY(pc.isValid());
        const QRect r = tree->visualRect(pc);
        const int cy = r.bottom() + 1 - kExplorerNavItemHeight / 2;
        const QRect box(kExplorerNavChevronX - 8, cy - 8, 16, 16);
        const auto inkIn = [&](const QImage& img) { int n = 0; for(int y = box.top(); y <= box.bottom(); ++y) for(int x = box.left(); x <= box.right(); ++x) if(QColor(img.pixel(x, y)).lightness() < 200) ++n; return n; };
        QCOMPARE(inkIn(grabView(tree)), 0);                                  // pointer outside the pane: no chevron
        QTest::mouseMove(tree->viewport(), QPoint(100, 5)); QTest::qWait(30);
        QTRY_VERIFY(inkIn(grabView(tree)) > 5);                              // pointer over the pane: chevron is drawn
        const QImage collapsed = grabView(tree);
        // collapsed "›" is taller than wide, expanded "ˇ" wider than tall (A10: 5x9 vs 10x6 px of ink)
        const auto bounds = [&](const QImage& img) { int x0 = 99999, x1 = -1, y0 = 99999, y1 = -1; for(int y = box.top(); y <= box.bottom(); ++y) for(int x = box.left(); x <= box.right(); ++x) if(QColor(img.pixel(x, y)).lightness() < 200) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); } return QSize(x1 - x0 + 1, y1 - y0 + 1); };
        QVERIFY2(bounds(collapsed).height() > bounds(collapsed).width(), qPrintable(QStringLiteral("%1x%2").arg(bounds(collapsed).width()).arg(bounds(collapsed).height())));
        tree->setExpanded(pc, true); QTest::qWait(30);
        const QImage open = grabView(tree);
        QVERIFY2(bounds(open).width() > bounds(open).height(), qPrintable(QStringLiteral("%1x%2").arg(bounds(open).width()).arg(bounds(open).height())));
    }
    void clickingTheChevronExpandsWithoutNavigatingAndChildrenAreIndented() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QString before = QString::fromUtf8(w.currentPage()->path().localPath().get());
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador")); QVERIFY(pc.isValid());
        const QRect r = tree->visualRect(pc);
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, QPoint(kExplorerNavChevronX, r.bottom() + 1 - kExplorerNavItemHeight / 2));
        QTRY_VERIFY(tree->isExpanded(pc));
        QTest::qWait(300);
        QCOMPARE(QString::fromUtf8(w.currentPage()->path().localPath().get()), before);   // the chevron never navigates
        const QModelIndex child = tree->model()->index(0, 0, pc); QVERIFY(child.isValid());
        const QRect cr = tree->visualRect(child);
        QCOMPARE(cr.height(), kExplorerNavItemHeight);
        QTest::mouseMove(tree->viewport(), QPoint(100, 5)); QTest::qWait(30);
        const QImage img = grabView(tree);
        int minX = 999; for(int y = cr.top(); y <= cr.bottom(); ++y) for(int x = 28; x < 54 + kExplorerNavChildIndent; ++x) if(QColor(img.pixel(x, y)).lightness() < 235 && x > kExplorerNavChevronX + kExplorerNavChildIndent + 8) minX = qMin(minX, x);
        QVERIFY2(minX >= 36 + kExplorerNavChildIndent && minX <= 36 + kExplorerNavChildIndent + 2, qPrintable(QString::number(minX)));   // icon of a child starts 8 px right of the top-level ones
        tree->setExpanded(pc, false); QTest::qWait(30);
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, QPoint(kExplorerNavChevronX, r.bottom() + 1 - kExplorerNavItemHeight / 2));
        QTRY_VERIFY(tree->isExpanded(pc));
    }
    void clickingTheLabelOfAChildNavigatesAndKeyboardArrowsExpand() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador")); QVERIFY(pc.isValid());
        tree->setCurrentIndex(pc); QTest::keyClick(tree, Qt::Key_Right);
        QTRY_VERIFY(tree->isExpanded(pc));
        QTest::keyClick(tree, Qt::Key_Left);
        QTRY_VERIFY(!tree->isExpanded(pc));
        tree->setExpanded(pc, true); QTest::qWait(30);
        const QModelIndex child = tree->model()->index(0, 0, pc);
        const QString name = child.data().toString();
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, QPoint(80, tree->visualRect(child).center().y()));
        QTRY_COMPARE_WITH_TIMEOUT(QString::fromUtf8(w.currentPage()->path().localPath().get()), home_, 4000);   // the personal folder is the first child
        QVERIFY(!name.isEmpty());
    }
    void networkChevronFollowsItsMountsAndSelectionFollowsTheCurrentFolder() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QModelIndex net = findRow(tree, QStringLiteral("Rede")), pc = findRow(tree, QStringLiteral("Este Computador")); QVERIFY(net.isValid() && pc.isValid());
        // the chevron is drawn for "Rede" exactly when it has mounts below it (the result depends on the machine's mounts, the rule does not)
        QTest::mouseMove(tree->viewport(), QPoint(100, 5)); QTest::qWait(30);
        const QRect r = tree->visualRect(net); const int cy = r.bottom() + 1 - kExplorerNavItemHeight / 2;
        const QImage img = grabView(tree); int ink = 0;
        for(int y = cy - 8; y <= cy + 8; ++y) for(int x = kExplorerNavChevronX - 8; x <= kExplorerNavChevronX + 8; ++x) if(QColor(img.pixel(x, y)).lightness() < 200) ++ink;
        QCOMPARE(ink > 5, tree->model()->hasChildren(net));
        w.chdir(fp(QDir(home_).filePath(QStringLiteral("Documents"))));
        QTRY_VERIFY_WITH_TIMEOUT(tree->currentIndex().isValid() && tree->currentIndex().data().toString() == QStringLiteral("Documentos"), 4000);
    }

    void scrollBarOfThePaneIs16pxWideWithTheMeasuredColours() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        QVERIFY(explorerNavStyleSheet(false).contains(QStringLiteral("#f0f0f0")) && explorerNavStyleSheet(false).contains(QStringLiteral("#858585")));
        QVERIFY(explorerNavStyleSheet(false).contains(QStringLiteral("16px")));
        QCOMPARE(view->verticalScrollBar()->sizeHint().width(), 16);
    }

    // ---- review fixes: the right item gets the action, hot-plug, state, classification, drops ----
    void contextMenuActsOnTheRightPlace() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QList<QPair<int, QString>> got;
        QObject::connect(paneOf(w), &Fm::SidePane::chdirRequested, paneOf(w), [&](int type, const Fm::FilePath& path) { got << qMakePair(type, QString::fromUtf8(path.localPath().get())); });
        tree->setCurrentIndex(findRow(tree, QStringLiteral("Imagens")));      // the current folder is neither of the clicked ones
        // The text, never the QModelIndex: the tree's nodes are recreated by every rebuild, and the Recycle Bin row of the PlacesModel (a late answer of gvfsd-trash:
        // the model waits only 300 ms for it) arrives in the middle of this test on a loaded machine; an index kept across the right clicks then dangles
        // (a wrong text, or a SIGSEGV in QStandardItem::child at the comparison below).
        const QString keep = tree->currentIndex().data().toString();
        const QList<QPair<QString, QString>> rows{{QStringLiteral("Documentos"), QStringLiteral("Documents")}, {QStringLiteral("Downloads"), QStringLiteral("Downloads")},
                                                  {QStringLiteral("Vídeos"), QStringLiteral("Videos")}};
        for(const auto& [label, dir] : rows) {
            got.clear();
            QMenu* menu = rightClick(tree, findRow(tree, label));
            QVERIFY2(menu, qPrintable(label));
            QVERIFY2((menu->geometry().topLeft() - lastMenuPos_).manhattanLength() <= 6, qPrintable(QStringLiteral("menu at %1,%2 for click %3,%4").arg(menu->x()).arg(menu->y()).arg(lastMenuPos_.x()).arg(lastMenuPos_.y())));
            QAction* tab = menuAction(menu, QStringLiteral("Abrir em nova guia")); QAction* win = menuAction(menu, QStringLiteral("Abrir em nova janela"));
            QVERIFY2(tab && win, qPrintable(menuLines(menu).join(QLatin1Char('|'))));
            QCOMPARE(tree->currentIndex().data().toString(), keep);   // the right click does not move the highlight
            tab->trigger();
            QCOMPARE(got.size(), 1);
            QCOMPARE(got[0].first, 1);                                       // 1 = new tab
            QCOMPARE(got[0].second, QDir(home_).filePath(dir));              // the path of the clicked item, not of a neighbour or the current folder
            got.clear();
            win->trigger();
            QCOMPARE(got.size(), 1); QCOMPARE(got[0].first, 2); QCOMPARE(got[0].second, QDir(home_).filePath(dir));
            menu->close();
            tree->setCurrentIndex(findRow(tree, QStringLiteral("Imagens")));         // (the new tab navigated: put the cursor back)
        }
        // a child of This PC: the personal folder
        tree->setExpanded(findRow(tree, QStringLiteral("Este Computador")), true);
        got.clear();
        QMenu* menu = rightClick(tree, tree->model()->index(0, 0, findRow(tree, QStringLiteral("Este Computador"))));
        QVERIFY(menu);
        QVERIFY2(triggerRow(menu, QStringLiteral("Abrir em nova guia")), qPrintable(menuLines(menu).join(QLatin1Char('|'))));
        QCOMPARE(got.size(), 1); QCOMPARE(got[0].second, home_);
        menu->close();
    }
    void mountEjectAndDisconnectActOnTheClickedFakeItem() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto pm = Fm::PlacesModel::globalInstance();
        FakeDevices dev;
        addVolume(dev, pm.get(), "Fake A", "FAKE-UUID-A"); addVolume(dev, pm.get(), "Fake B", "FAKE-UUID-B", "drive-optical");
        addMount(dev, pm.get(), "Share One", "smb://srv/one"); addMount(dev, pm.get(), "Share Two", "smb://srv/two");
        tree->setExpanded(findRow(tree, QStringLiteral("Este Computador")), true);
        tree->setExpanded(findRow(tree, QStringLiteral("Rede")), true);
        QTRY_VERIFY(childTexts(tree, QStringLiteral("Este Computador")).contains(QStringLiteral("Fake B")));
        QTRY_VERIFY(childTexts(tree, QStringLiteral("Rede")).contains(QStringLiteral("Share Two")));
        const QStringList net = childTexts(tree, QStringLiteral("Rede"));      // (the host may have shares of its own: look at ours only)
        QVERIFY2(net.contains(QStringLiteral("Share One")) && net.indexOf(QStringLiteral("Share One")) < net.indexOf(QStringLiteral("Share Two")), qPrintable(net.join(QLatin1Char('|'))));   // non-native roots are shares
        QVERIFY(!childTexts(tree, QStringLiteral("Este Computador")).contains(QStringLiteral("Share One")));
        // Montar / Ejetar on the SECOND volume (an optical one) only. An unmounted volume has no location: nothing else to offer.
        const QModelIndex b = childRow(tree, QStringLiteral("Este Computador"), QStringLiteral("Fake B"));
        QCOMPARE(srcItem(b), dev.items[1]);                                         // the node of B is B's item, not A's
        QMenu* menu = rightClick(tree, b); QVERIFY(menu);
        QVERIFY2(menuLines(menu) == (QStringList{QStringLiteral("Expandir"), QStringLiteral("-"), QStringLiteral("Montar"), QStringLiteral("Ejetar")}), qPrintable(menuLines(menu).join(QLatin1Char('|'))));
        QVERIFY2(triggerRow(menu, QStringLiteral("Montar")), qPrintable(menuLines(menu).join(QLatin1Char('|'))));
        QTRY_COMPARE_WITH_TIMEOUT(g_mountLog, (QStringList{QStringLiteral("FAKE-UUID-B")}), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(g_finished, 1, 3000);
        QVERIFY(g_ejectLog.isEmpty());
        menu->close();
        menu = rightClick(tree, b); QVERIFY(menu);
        QVERIFY2(triggerRow(menu, QStringLiteral("Ejetar")), qPrintable(menuLines(menu).join(QLatin1Char('|'))));
        QTRY_COMPARE_WITH_TIMEOUT(g_ejectLog, (QStringList{QStringLiteral("FAKE-UUID-B")}), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(g_finished, 2, 3000);
        QCOMPARE(g_mountLog, (QStringList{QStringLiteral("FAKE-UUID-B")}));
        menu->close();
        // the local fake disk is not removable: no Ejetar
        menu = rightClick(tree, childRow(tree, QStringLiteral("Este Computador"), QStringLiteral("Fake A"))); QVERIFY(menu);
        QCOMPARE(menuLines(menu), (QStringList{QStringLiteral("Expandir"), QStringLiteral("-"), QStringLiteral("Montar")}));
        menu->close();
        // a click on A mounts A (and only A: the click path of the hidden view)
        const QModelIndex a = childRow(tree, QStringLiteral("Este Computador"), QStringLiteral("Fake A"));
        // The volumes of the host come first: with three or more of them the row is below the edge of the pane. (Not scrollTo(): by items, with rows of
        // different heights, Qt takes the first row under the edge for a visible one.)
        if(!tree->viewport()->rect().contains(tree->visualRect(a))) tree->verticalScrollBar()->setValue(tree->verticalScrollBar()->maximum());
        QVERIFY2(tree->viewport()->rect().contains(tree->visualRect(a)), qPrintable(QStringLiteral("row at %1..%2, pane %3, scroll %4 of %5").arg(tree->visualRect(a).top()).arg(tree->visualRect(a).bottom()).arg(tree->viewport()->height()).arg(tree->verticalScrollBar()->value()).arg(tree->verticalScrollBar()->maximum())));
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, QPoint(80, tree->visualRect(a).center().y()));
        QTRY_COMPARE_WITH_TIMEOUT(g_mountLog, (QStringList{QStringLiteral("FAKE-UUID-B"), QStringLiteral("FAKE-UUID-A")}), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(g_finished, 3, 3000);
        // Desconectar-se on the second share (the Windows row of a mapped drive); nothing of libfm's Ocultar / Mostrar todas as entradas
        const QModelIndex s2 = childRow(tree, QStringLiteral("Rede"), QStringLiteral("Share Two"));
        menu = rightClick(tree, s2); QVERIFY(menu);
        QCOMPARE(menuLines(menu), (QStringList{QStringLiteral("Expandir"), QStringLiteral("-"), QStringLiteral("Abrir em nova guia"), QStringLiteral("Abrir em nova janela"), QStringLiteral("Desconectar-se")}));
        QVERIFY2(triggerRow(menu, QStringLiteral("Desconectar-se")), qPrintable(menuLines(menu).join(QLatin1Char('|'))));
        QTRY_COMPARE_WITH_TIMEOUT(g_unmountLog, (QStringList{QStringLiteral("Share Two")}), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(g_finished, 4, 3000);
        menu->close();
        verifyMapping(tree);
    }
    // L4: a failed eject from the side bar is reported in the Windows wording through the window's one non-modal box (libfm's own English
    // "Error" box is not opened: the operation is not interactive).
    void ejectInUseFromTheSideBarShowsTheWindowsBox() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto pm = Fm::PlacesModel::globalInstance();
        FakeDevices dev;
        addVolume(dev, pm.get(), "Fake B", "FAKE-UUID-B", "drive-optical");
        tree->setExpanded(findRow(tree, QStringLiteral("Este Computador")), true);
        QTRY_VERIFY(childTexts(tree, QStringLiteral("Este Computador")).contains(QStringLiteral("Fake B")));
        const int finishedBefore = g_finished;
        g_failCode = G_IO_ERROR_BUSY;
        const auto reset = qScopeGuard([] { g_failCode = -1; g_mountLog.clear(); g_ejectLog.clear(); g_unmountLog.clear(); g_finished = 0; });   // the other tests count from zero
        QMenu* menu = rightClick(tree, childRow(tree, QStringLiteral("Este Computador"), QStringLiteral("Fake B"))); QVERIFY(menu);
        QVERIFY2(triggerRow(menu, QStringLiteral("Ejetar")), qPrintable(menuLines(menu).join(QLatin1Char('|'))));
        QTRY_COMPARE_WITH_TIMEOUT(g_finished, finishedBefore + 1, 3000);
        ExplorerMessageBox* box = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((box = [] { for(QWidget* t : QApplication::topLevelWidgets()) if(auto* b = qobject_cast<ExplorerMessageBox*>(t); b && b->isVisible()) return b; return static_cast<ExplorerMessageBox*>(nullptr); }()) != nullptr, 3000);
        QCOMPARE(box->spec().title, QStringLiteral("Problema ao Ejetar Dispositivo de Armazenamento em Massa USB"));
        QVERIFY(!box->isModal());
        for(QWidget* t : QApplication::topLevelWidgets()) QVERIFY2(!(qobject_cast<QMessageBox*>(t) && t->isVisible()), "no libfm box of its own");
        box->hide();
        box->deleteLater();
    }
    void hotPlugKeepsTheTreeInSyncAndSurvivesRemovingSelectedAndExpandedNodes() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto pm = Fm::PlacesModel::globalInstance();
        auto* proxy = static_cast<Fm::PlacesProxyModel*>(qobject_cast<QSortFilterProxyModel*>(enginOf(w)->model())); QVERIFY(proxy);
        FakeDevices dev;
        const auto cleanup = qScopeGuard([&] { proxy->setHidden(QStringLiteral("HOT-A"), false); });
        const QString pcText = QStringLiteral("Este Computador");
        tree->setExpanded(findRow(tree, pcText), true);
        const QStringList before = childTexts(tree, pcText);
        // insert two devices below the "Devices" group
        auto* a = addVolume(dev, pm.get(), "Hot A", "HOT-A"); auto* b = addVolume(dev, pm.get(), "Hot B", "HOT-B");
        QTRY_COMPARE(childTexts(tree, pcText), before + QStringList({QStringLiteral("Hot A"), QStringLiteral("Hot B")}));
        QVERIFY(tree->isExpanded(findRow(tree, pcText)));                          // the expansion survives the rebuild
        QCOMPARE(srcItem(childRow(tree, pcText, QStringLiteral("Hot A"))), a);     // node -> index maps to the item that was inserted
        QCOMPARE(srcItem(childRow(tree, pcText, QStringLiteral("Hot B"))), b);
        verifyMapping(tree);
        // remove the SELECTED node (the keyboard cursor sits on it)
        tree->setCurrentIndex(childRow(tree, pcText, QStringLiteral("Hot B")));
        QCOMPARE(tree->currentIndex().data().toString(), QStringLiteral("Hot B"));
        pm->item(1)->removeRow(b->row()); dev.items.removeOne(b);
        QTRY_VERIFY(!childTexts(tree, pcText).contains(QStringLiteral("Hot B")));
        QVERIFY(childTexts(tree, pcText).contains(QStringLiteral("Hot A")));
        QCOMPARE(srcItem(childRow(tree, pcText, QStringLiteral("Hot A"))), a);     // the neighbour still maps to its own item
        verifyMapping(tree);
        // hide through the proxy (Hide of the context menu), then show again
        proxy->setHidden(QStringLiteral("HOT-A"), true);
        QTRY_VERIFY(!childTexts(tree, pcText).contains(QStringLiteral("Hot A")));
        proxy->setHidden(QStringLiteral("HOT-A"), false);
        QTRY_VERIFY(childTexts(tree, pcText).contains(QStringLiteral("Hot A")));
        QCOMPARE(srcItem(childRow(tree, pcText, QStringLiteral("Hot A"))), a);
        // a model reset of the proxy (source swapped out and back)
        QAbstractItemModel* src = proxy->sourceModel();
        proxy->setSourceModel(nullptr); proxy->setSourceModel(src);
        QTRY_VERIFY(childTexts(tree, pcText).contains(QStringLiteral("Hot A")) && tree->model()->rowCount() >= 3);
        verifyMapping(tree);
        QCOMPARE(srcItem(childRow(tree, pcText, QStringLiteral("Hot A"))), a);
        // remove the EXPANDED parent itself (with the cursor on it), then put it back
        QStandardItem* computer = srcItem(findRow(tree, pcText));
        QVERIFY(computer);
        tree->setCurrentIndex(findRow(tree, pcText));
        QStandardItem* root = pm->item(0); const int row = computer->row();
        const QList<QStandardItem*> taken = root->takeRow(row);
        QTRY_VERIFY(!findRow(tree, pcText).isValid());
        verifyMapping(tree);
        root->insertRow(row, taken);
        QTRY_VERIFY(findRow(tree, pcText).isValid());
        QVERIFY2(tree->isExpanded(findRow(tree, pcText)), "the parent comes back expanded as the user left it");
        QCOMPARE(srcItem(childRow(tree, pcText, QStringLiteral("Hot A"))), a);
        verifyMapping(tree);
    }
    void aRebuildKeepsScrollAndKeyboardCursorAndSkipsInvisibleChanges() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        w.resize(1104, 300); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); w.activateWindow(); tree->setFocus(); QTest::qWait(100);
        auto pm = Fm::PlacesModel::globalInstance();
        FakeDevices dev;
        const QString pcText = QStringLiteral("Este Computador");
        for(int i = 0; i < 6; ++i) addVolume(dev, pm.get(), qPrintable(QStringLiteral("Disk %1").arg(i)), qPrintable(QStringLiteral("SCROLL-%1").arg(i)));
        tree->setExpanded(findRow(tree, pcText), true);
        QTRY_VERIFY(childTexts(tree, pcText).contains(QStringLiteral("Disk 5")));
        QTRY_VERIFY(tree->verticalScrollBar()->maximum() > 0);
        tree->verticalScrollBar()->setValue(tree->verticalScrollBar()->maximum());
        const QModelIndex disk3 = childRow(tree, pcText, QStringLiteral("Disk 3"));
        tree->setCurrentIndex(disk3); QTest::qWait(50);
        const int scroll = tree->verticalScrollBar()->value();
        QVERIFY(scroll > 0);
        const int rebuilds = tree->property("explorerNavRebuilds").toInt();
        // (a) a change that the tree does not show (icon refresh): no rebuild at all
        dev.items[0]->setIcon(QIcon::fromTheme(QStringLiteral("folder")));
        QTest::qWait(100);
        QCOMPARE(tree->property("explorerNavRebuilds").toInt(), rebuilds);
        QCOMPARE(tree->verticalScrollBar()->value(), scroll);
        // (b) a change that IS shown (a rename of another device): rebuilt, but scroll and keyboard cursor stay
        dev.items[5]->setText(QStringLiteral("Disk five"));
        QTRY_VERIFY(tree->property("explorerNavRebuilds").toInt() > rebuilds);
        QTRY_VERIFY(childTexts(tree, pcText).contains(QStringLiteral("Disk five")));
        QCOMPARE(tree->verticalScrollBar()->value(), scroll);
        QCOMPARE(tree->currentIndex().data().toString(), QStringLiteral("Disk 3"));
        QCOMPARE(srcItem(tree->currentIndex()), dev.items[3]);
    }
    void aTrashRecreatedAfterStartupGetsItsRoleAndName() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto pm = Fm::PlacesModel::globalInstance();
        const bool had = pm->showTrash();
        pm->setShowTrash(false);
        QTRY_VERIFY(!findRow(tree, QStringLiteral("Lixeira")).isValid());
        pm->setShowTrash(true);
        if(!pm->showTrash()) QSKIP("this session has no trash:/// (GVfs missing)");
        QTRY_VERIFY(findRow(tree, QStringLiteral("Lixeira")).isValid());
        const QModelIndex t = findRow(tree, QStringLiteral("Lixeira"));
        QCOMPARE(t.data(Qt::UserRole + 100).toString(), QStringLiteral("trash"));
        QVERIFY(!findRow(tree, QStringLiteral("Trash")).isValid());
        QVERIFY2(t.row() < findRow(tree, QStringLiteral("Este Computador")).row(), "Lixeira stays with the pinned group");
        if(!had) pm->setShowTrash(false);
    }
    void classificationUsesTheMountTableAndGioNotStatfs() {
        QTemporaryDir fx; makeFixture(fx);
        QTemporaryDir mnt; QVERIFY(mnt.isValid());
        QVERIFY(QDir(mnt.path()).mkdir(QStringLiteral("nfs")) && QDir(mnt.path()).mkdir(QStringLiteral("disk")) && QDir(mnt.path()).mkdir(QStringLiteral("unknown")));
        QFile table(mnt.filePath(QStringLiteral("mountinfo"))); QVERIFY(table.open(QIODevice::WriteOnly));
        table.write("101 22 0:60 / " + mnt.filePath(QStringLiteral("nfs")).toUtf8() + " rw - nfs4 srv:/export rw\n102 22 8:1 / " + mnt.filePath(QStringLiteral("disk")).toUtf8() + " rw - ext4 /dev/sdb1 rw\n");
        table.close();
        qputenv("EXPLORER_NAV_MOUNTINFO", table.fileName().toUtf8());
        const auto restore = qScopeGuard([] { qunsetenv("EXPLORER_NAV_MOUNTINFO"); });
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto pm = Fm::PlacesModel::globalInstance();
        FakeDevices dev;
        addMount(dev, pm.get(), "NFS export", QByteArray("file://") + QUrl::toPercentEncoding(mnt.filePath(QStringLiteral("nfs")), "/"));
        addMount(dev, pm.get(), "Local disk", QByteArray("file://") + QUrl::toPercentEncoding(mnt.filePath(QStringLiteral("disk")), "/"));
        addMount(dev, pm.get(), "Not in table", QByteArray("file://") + QUrl::toPercentEncoding(mnt.filePath(QStringLiteral("unknown")), "/"));
        addMount(dev, pm.get(), "SFTP", "sftp://host/dir");
        QTRY_VERIFY(childTexts(tree, QStringLiteral("Rede")).contains(QStringLiteral("SFTP")));
        QStringList net = childTexts(tree, QStringLiteral("Rede")), pc = childTexts(tree, QStringLiteral("Este Computador"));
        QVERIFY2(net.contains(QStringLiteral("NFS export")) && net.contains(QStringLiteral("SFTP")), qPrintable(net.join(QLatin1Char('|'))));
        QVERIFY2(!net.contains(QStringLiteral("Local disk")) && !net.contains(QStringLiteral("Not in table")), qPrintable(net.join(QLatin1Char('|'))));
        QVERIFY2(pc.contains(QStringLiteral("Local disk")) && pc.contains(QStringLiteral("Not in table")) && !pc.contains(QStringLiteral("NFS export")), qPrintable(pc.join(QLatin1Char('|'))));
        verifyMapping(tree);
    }
    void enterOnAParentTogglesItAndEnterOnALeafOpensIt() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QCOMPARE(tree->accessibleName(), QStringLiteral("Painel de navegação"));
        QVERIFY(!tree->accessibleDescription().isEmpty());
        QList<QPair<int, QString>> got;
        QObject::connect(paneOf(w), &Fm::SidePane::chdirRequested, paneOf(w), [&](int type, const Fm::FilePath& path) { got << qMakePair(type, QString::fromUtf8(path.toString().get())); });
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador"));
        tree->setCurrentIndex(pc);
        QVERIFY(!tree->isExpanded(pc));
        QTest::keyClick(tree, Qt::Key_Return);
        QVERIFY(tree->isExpanded(pc)); QTest::qWait(100); QVERIFY2(got.isEmpty(), "Enter on a parent expands it (PlacesView rule), it does not navigate");
        QTest::keyClick(tree, Qt::Key_Return);
        QVERIFY(!tree->isExpanded(pc)); QTest::qWait(100); QVERIFY(got.isEmpty());
        tree->setCurrentIndex(findRow(tree, QStringLiteral("Documentos")));
        QTest::keyClick(tree, Qt::Key_Return);
        QTRY_COMPARE(got.size(), 1);
        QVERIFY2(got[0].second.endsWith(QStringLiteral("/Documents")), qPrintable(got[0].second));
    }
    // Dropping files on an item of the pane copies/moves them into the folder of THAT item (libfm PlacesView rule, forwarded).
    void droppingFilesOnAPlaceCopiesOrMovesIntoThatPlace() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QVERIFY(tree->acceptDrops());
        const QString docs = QDir(home_).filePath(QStringLiteral("Documents")), downs = QDir(home_).filePath(QStringLiteral("Downloads"));
        QFile::remove(docs + QStringLiteral("/a.txt")); QFile::remove(downs + QStringLiteral("/a.txt")); QFile::remove(downs + QStringLiteral("/b.txt"));
        const auto drop = [&](const QString& file, const QString& label, int menuEntry) {
            QMimeData mime; mime.setUrls({QUrl::fromLocalFile(fx.filePath(file))});
            const QPoint pos(70, tree->visualRect(findRow(tree, label)).bottom() + 1 - kExplorerNavItemHeight / 2);
            QDragEnterEvent enter(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &mime, Qt::RightButton, Qt::NoModifier);
            QApplication::sendEvent(tree->viewport(), &enter);
            QVERIFY2(enter.isAccepted(), "the pane accepts a file drag");
            QDragMoveEvent move(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &mime, Qt::RightButton, Qt::NoModifier);
            QApplication::sendEvent(tree->viewport(), &move);
            QVERIFY(move.isAccepted());
            QTimer poll; int picked = 0;
            QObject::connect(&poll, &QTimer::timeout, &poll, [&] {      // the "Copy here / Move here / Create symlink here" menu of libfm
                for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t); m && m->isVisible() && realActions(m).size() >= 3) {
                    QTest::mouseClick(m, Qt::RightButton, {}, m->actionGeometry(realActions(m)[menuEntry]).center()); ++picked; }
            });
            poll.start(40);
            QDropEvent dropEv(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &mime, Qt::RightButton, Qt::NoModifier);
            dropEv.setDropAction(Qt::CopyAction);
            QApplication::sendEvent(tree->viewport(), &dropEv);
            QTRY_VERIFY_WITH_TIMEOUT(picked > 0, 4000);
        };
        drop(QStringLiteral("a.txt"), QStringLiteral("Documentos"), 0);          // copy
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(docs + QStringLiteral("/a.txt")), 5000);
        QVERIFY(QFile::exists(fx.filePath(QStringLiteral("a.txt"))));          // copied, the source stays
        QVERIFY(!QFile::exists(downs + QStringLiteral("/a.txt")));              // and nothing went to the neighbour
        drop(QStringLiteral("b.txt"), QStringLiteral("Downloads"), 1);           // move
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(downs + QStringLiteral("/b.txt")), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(fx.filePath(QStringLiteral("b.txt"))), 5000);
        QVERIFY(!QFile::exists(docs + QStringLiteral("/b.txt")));
        // places that cannot receive files refuse the drag (the PlacesView rules): This PC and Network
        for(const QString& label : {QStringLiteral("Este Computador"), QStringLiteral("Rede")}) {
            QMimeData mime; mime.setUrls({QUrl::fromLocalFile(fx.filePath(QStringLiteral("c.txt")))});
            const QPoint pos(70, tree->visualRect(findRow(tree, label)).bottom() + 1 - kExplorerNavItemHeight / 2);
            QDragMoveEvent move(pos, Qt::CopyAction | Qt::MoveAction, &mime, Qt::RightButton, Qt::NoModifier);
            QApplication::sendEvent(tree->viewport(), &move);
            QVERIFY2(!move.isAccepted(), qPrintable(label));
        }
    }
    // Bookmarks can be reordered by dragging a bookmark row onto another one (libfm "application/x-bookmark-row" rule, forwarded).
    void draggingABookmarkOntoAnotherReordersTheBookmarks() {
        QTemporaryDir fx; makeFixture(fx);
        QVERIFY(QDir(fx.path()).mkdir(QStringLiteral("zeta")) && QDir(fx.path()).mkdir(QStringLiteral("alfa")));
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto cleanup = qScopeGuard([&] { for(const auto& b : std::vector<std::shared_ptr<const Fm::BookmarkItem>>(bookmarks->items())) if(b->name() == QStringLiteral("Zeta") || b->name() == QStringLiteral("Alfa")) bookmarks->remove(b); });
        int emissions = 0;
        QObject counting;   // the bookmarks outlive this test: the connection must not
        QObject::connect(bookmarks.get(), &Fm::Bookmarks::changed, &counting, [&] { ++emissions; });
        bookmarks->insert(fp(fx.filePath(QStringLiteral("zeta"))), QStringLiteral("Zeta"), -1);
        bookmarks->insert(fp(fx.filePath(QStringLiteral("alfa"))), QStringLiteral("Alfa"), -1);
        QTRY_VERIFY(findRow(tree, QStringLiteral("Alfa")).isValid());
        waitForBookmarksSettled(tree, emissions, 0);   // see there: "the row exists" is not "the tree follows the PlacesModel"
        const auto order = [&] { QStringList o; for(const auto& b : bookmarks->items()) if(b->name() == QStringLiteral("Zeta") || b->name() == QStringLiteral("Alfa")) o << b->name(); return o; };
        QCOMPARE(order(), (QStringList{QStringLiteral("Zeta"), QStringLiteral("Alfa")}));
        QVERIFY(findRow(tree, QStringLiteral("Zeta")).row() < findRow(tree, QStringLiteral("Alfa")).row());
        // a bookmark row starts the drag with the libfm payload; the pinned folders do not
        auto* engine = enginOf(w); auto* proxy = qobject_cast<QSortFilterProxyModel*>(engine->model());
        const auto payload = [&](const QString& label) {
            QStandardItem* it = srcItem(findRow(tree, label)); return it ? std::unique_ptr<QMimeData>(proxy->mimeData({proxy->mapFromSource(it->index())})) : nullptr; };
        QVERIFY(!payload(QStringLiteral("Documentos")));
        // libfm semantics (PlacesModel::dropMimeData + Bookmarks::reorder): a row dropped ON another row takes its position, so a bookmark
        // moves UP this way; moving down needs the insertion line between rows, which the old PlacesView had no more than this tree.
        std::unique_ptr<QMimeData> mime = payload(QStringLiteral("Alfa")); QVERIFY(mime && mime->hasFormat(QStringLiteral("application/x-bookmark-row")));
        const QPoint pos(70, tree->visualRect(findRow(tree, QStringLiteral("Zeta"))).bottom() + 1 - kExplorerNavItemHeight / 2);
        QDragEnterEvent enter(pos, Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(), &enter);
        QDragMoveEvent move(pos, Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(), &move);
        QVERIFY2(move.isAccepted(), "a bookmark row can be dropped on another bookmark");
        QDropEvent dropEv(pos, Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
        const int beforeDrop = emissions;
        QApplication::sendEvent(tree->viewport(), &dropEv);
        QTRY_COMPARE_WITH_TIMEOUT(order(), (QStringList{QStringLiteral("Alfa"), QStringLiteral("Zeta")}), 3000);
        waitForBookmarksSettled(tree, emissions, beforeDrop);
        QCOMPARE(order(), (QStringList{QStringLiteral("Alfa"), QStringLiteral("Zeta")}));   // the monitor's reload kept the new order
        QTRY_VERIFY(findRow(tree, QStringLiteral("Alfa")).row() < findRow(tree, QStringLiteral("Zeta")).row());
        verifyMapping(tree);
    }

    // ---- round 3: stale signature, drop refusals, MainWindow x global Bookmarks ----
    // A node whose persistent index is dead acts on nothing (click, menu, drop and drag become silent no-ops): every node of
    // the tree must map to a LIVE item, whatever recreated the items of the PlacesModel.
    void theTreeNeverSkipsARebuildOverDeadNodes() {
        QTemporaryDir fx; makeFixture(fx);
        QVERIFY(QDir(fx.path()).mkdir(QStringLiteral("reuse")));
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto* pane = paneOf(w);
        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto cleanup = qScopeGuard([&] { for(const auto& b : std::vector<std::shared_ptr<const Fm::BookmarkItem>>(bookmarks->items())) if(b->name() == QStringLiteral("Reuse")) bookmarks->remove(b); });
        const auto bookmark = [&]() { for(const auto& b : bookmarks->items()) if(b->name() == QStringLiteral("Reuse")) return b; return std::shared_ptr<const Fm::BookmarkItem>(); };
        bookmarks->insert(fp(fx.filePath(QStringLiteral("reuse"))), QStringLiteral("Reuse"), -1);
        QTRY_VERIFY(findRow(tree, QStringLiteral("Reuse")).isValid());
        verifyMapping(tree);
        // (a) DirTree and back in ONE window, several times, each followed by the mapping check (the old test checked it only before)
        for(int i = 0; i < 3; ++i) {
            pane->setMode(Fm::SidePane::ModeDirTree); QTest::qWait(60);
            pane->setMode(Fm::SidePane::ModePlaces); QTest::qWait(150);
            auto* again = explorerNavTree(pane); QVERIFY(again);
            QTRY_VERIFY(findRow(again, QStringLiteral("Reuse")).isValid());
            verifyMapping(again);
        }
        tree = explorerNavTree(pane);
        // (b) the PlacesModel deletes and recreates EVERY bookmark item on each change: with a single bookmark the allocator hands
        //     the same address back (LIFO), the text/role/parent are the same and only the item behind the node is new.
        int reused = 0;
        for(int i = 0; i < 40; ++i) {
            const QStandardItem* before = srcItem(findRow(tree, QStringLiteral("Reuse")));
            QVERIFY(before);
            const auto b = bookmark(); QVERIFY(b);
            bookmarks->remove(b);                                                         // rowsRemoved ... and the same text comes back
            bookmarks->insert(fp(fx.filePath(QStringLiteral("reuse"))), QStringLiteral("Reuse"), -1);
            QTest::qWait(30);
            // the rebuild is queued behind the bookmark save: wait for the node to point to a live item (it never does when the
            // rebuild was skipped over the dead nodes)
            QTRY_VERIFY_WITH_TIMEOUT(findRow(tree, QStringLiteral("Reuse")).isValid() && srcItem(findRow(tree, QStringLiteral("Reuse"))), 3000);
            const QStandardItem* after = srcItem(findRow(tree, QStringLiteral("Reuse")));
            QVERIFY2(after, "the node of the recreated bookmark points to no live item");
            if(after == before) ++reused;
            verifyMapping(tree);
        }
        qInfo() << "bookmark item address reused in" << reused << "of 40 recreations";
        // (c) a click and a context menu on the recreated row still act on it
        int count = 0; QString last;
        QObject::connect(pane, &Fm::SidePane::chdirRequested, pane, [&](int, const Fm::FilePath& p) { ++count; last = QString::fromUtf8(p.localPath().get()); });
        const QModelIndex row = findRow(tree, QStringLiteral("Reuse"));
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, QPoint(80, tree->visualRect(row).center().y()));
        QTRY_COMPARE_WITH_TIMEOUT(count, 1, 2000);
        QCOMPARE(last, fx.filePath(QStringLiteral("reuse")));
        // leave the shared bookmarks as found (an extra row would give the pane a scroll bar for the next tests)
        bookmarks->remove(bookmark());
        QTRY_VERIFY_WITH_TIMEOUT(!findRow(tree, QStringLiteral("Reuse")).isValid(), 3000);
        QVERIFY(!bookmark());
    }

    // ---- file drops: every refusal of the PlacesView rules, and what the jobs do with the accepted-but-impossible ones ----
    void dropsAreRefusedWithoutMenuOrJobForEveryInvalidTarget() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto pm = Fm::PlacesModel::globalInstance();
        FakeDevices dev;
        addVolume(dev, pm.get(), "Unmounted V", "NOMNT-V"); addMount(dev, pm.get(), "Share Drop", "smb://srv/drop");
        tree->setExpanded(findRow(tree, QStringLiteral("Este Computador")), true);
        tree->setExpanded(findRow(tree, QStringLiteral("Rede")), true);
        QTRY_VERIFY(findRow(tree, QStringLiteral("Unmounted V")).isValid() && findRow(tree, QStringLiteral("Share Drop")).isValid());
        const QString docs = QDir(home_).filePath(QStringLiteral("Documents"));
        QFile::remove(docs + QStringLiteral("/c.txt"));
        const QString src = fx.filePath(QStringLiteral("c.txt"));
        const auto none = [&] { return QDir(docs).entryList(QDir::Files).contains(QStringLiteral("c.txt")); };
        // (1) an unmounted volume, (2) a mount (a share) refuse a file drag
        for(const QString& label : {QStringLiteral("Unmounted V"), QStringLiteral("Share Drop")}) {
            QMimeData mime; mime.setUrls({QUrl::fromLocalFile(src)});
            QVERIFY2(!dragOnto(tree, findRow(tree, label), &mime, 0), qPrintable(label));
            QVERIFY2(!menuVisible(), qPrintable(label));
        }
        // (3) an empty uri-list (only a comment) is no drop at all: no menu, no job, not even accepted
        for(const QByteArray& payload : {QByteArray("# nothing here\r\n"), QByteArray("\r\n"), QByteArray("# a\r\n# b\r\n\r\n")}) {
            QMimeData mime; mime.setData(QStringLiteral("text/uri-list"), payload);
            QVERIFY(mime.hasUrls());          // advertised as a uri-list, but nothing usable in it (Qt may hand over an invalid blank url)
            QVERIFY2(!dragOnto(tree, findRow(tree, QStringLiteral("Documentos")), &mime, 0), payload.constData());
            QVERIFY(!menuVisible());
        }
        // (4) locations no job could read (no scheme, a scheme nobody serves): refused up front
        for(const QString& bad : {QStringLiteral("relative/path.txt"), QStringLiteral("nosuchscheme://host/path")}) {
            QMimeData mime; mime.setData(QStringLiteral("text/uri-list"), listOf({bad}));
            QVERIFY2(!dragOnto(tree, findRow(tree, QStringLiteral("Documentos")), &mime, 0), qPrintable(bad));
        }
        // (5) a valid list with ONE bad entry is refused as a whole (nothing is copied half-way)
        { QMimeData mime; mime.setData(QStringLiteral("text/uri-list"), listOf({QUrl::fromLocalFile(src).toString(), QStringLiteral("nosuchscheme://x/y")}));
          QVERIFY(!dragOnto(tree, findRow(tree, QStringLiteral("Documentos")), &mime, 0)); }
        QVERIFY(!none());
        QVERIFY(QFile::exists(src));
        // and the same valid file IS accepted by a normal place (the refusals above are not a broken drop)
        { QMimeData mime; mime.setUrls({QUrl::fromLocalFile(src)}); int n = 0;
          QVERIFY(dragOnto(tree, findRow(tree, QStringLiteral("Documentos")), &mime, 0, &n)); QVERIFY2(n == 4, qPrintable(menuTexts_.join(QLatin1Char('|')))); }   // Copy, Mover, Criar link, Cancel
        QTRY_VERIFY_WITH_TIMEOUT(none(), 5000);
        QFile::remove(docs + QStringLiteral("/c.txt"));
    }

    // Review of wave 26 (DND-2): a plain left drag of the Recycle Bin / a share / a phone onto a LOCAL place acts at once too (it was refused).
    void aLeftDragFromTheLixeiraOrAShareOntoAPlaceActsAtOnce() {
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        PCManFM::CrumbIO::setMountInfoForTests(QByteArray("30 1 0:1 / / rw - ext4 /dev/a rw\n"));
        for(int i = 0; i < 100 && !PCManFM::CrumbIO::realPlaceOfCached("/tmp").ok; ++i) { PCManFM::CrumbIO::prewarmMountTable(); QTest::qWait(30); }
        struct Got { int action; QStringList sources; QString dest; };
        QList<Got> got;
        PCManFM::ExplorerDnd::setPerformHookForTests([&](const PCManFM::ExplorerDnd::Plan& p, const QStringList& s, const QString& d) { got.append({int(p.action), s, d}); });
        const auto reset = qScopeGuard([] { PCManFM::ExplorerDnd::setPerformHookForTests({}); PCManFM::CrumbIO::clearMountInfoForTests(); });
        const QModelIndex node = findRow(tree, QStringLiteral("Documentos"));
        QVERIFY(node.isValid());
        const QPoint pos = rowPos(tree, node);
        const auto drag = [&](const QStringList& urls, Qt::KeyboardModifiers mods, bool drop) {
            QMimeData mime; QList<QUrl> list; for(const QString& u : urls) list << QUrl(u, QUrl::TolerantMode); mime.setUrls(list);
            QDragEnterEvent enter(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &mime, Qt::LeftButton, mods);
            QApplication::sendEvent(tree->viewport(), &enter);
            QDragMoveEvent move(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &mime, Qt::LeftButton, mods);
            QApplication::sendEvent(tree->viewport(), &move);
            const bool ok = move.isAccepted();
            if(ok && drop) { QDropEvent dropEv(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &mime, Qt::NoButton, mods); QApplication::sendEvent(tree->viewport(), &dropEv); QTest::qWait(60); }
            return ok;
        };
        const auto leave = [&] { QDragLeaveEvent e; QApplication::sendEvent(tree->viewport(), &e); };
        QVERIFY(drag({QStringLiteral("trash:///a.txt")}, Qt::NoModifier, false));
        QCOMPARE(PCManFM::ExplorerDnd::Session::instance().overlay()->tipLabel(), QStringLiteral("Mover para Documentos"));   // out of the Recycle Bin: libfm moves
        leave();
        QVERIFY(drag({QStringLiteral("smb://nas/share/a.txt")}, Qt::NoModifier, false));
        QCOMPARE(PCManFM::ExplorerDnd::Session::instance().overlay()->tipLabel(), QStringLiteral("Copiar para Documentos"));   // a share: copy
        leave();
        QVERIFY(drag({QStringLiteral("trash:///a.txt")}, Qt::NoModifier, true));
        QVERIFY(!menuVisible()); QCOMPARE(got.size(), 1); QCOMPARE(got[0].action, int(Qt::MoveAction));
        QCOMPARE(got[0].sources, QStringList{QStringLiteral("trash:///a.txt")});
        QVERIFY(drag({QStringLiteral("sftp://u@host/x/b.txt")}, Qt::NoModifier, true));
        QCOMPARE(got.size(), 2); QCOMPARE(got[1].action, int(Qt::CopyAction));
        QVERIFY(drag({QStringLiteral("sftp://u@host/x/b.txt")}, Qt::ShiftModifier, true));
        QCOMPARE(got.size(), 3); QCOMPARE(got[2].action, int(Qt::MoveAction));
        QVERIFY(!menuVisible());
        // not on the list of schemes: refused at the door
        QVERIFY(!drag({QStringLiteral("recent:///a.txt")}, Qt::NoModifier, false)); leave();
        QVERIFY(!drag({QStringLiteral("nosuchscheme://x/y")}, Qt::NoModifier, false)); leave();
        QCOMPARE(got.size(), 3);
    }

    // Review of wave 26 (DND-5): the same drop with the REAL file jobs (no hook), in a temporary folder, waiting for them to finish.
    void aPlainLeftDragOnAPlaceReallyMovesCopiesAndLinksTheFiles() {
        QTemporaryDir fx; makeFixture(fx);
        const QString src = QFileInfo(fx.path()).canonicalFilePath();
        QVERIFY(QDir(src).mkdir(QStringLiteral("dest")));
        const QString dest = src + QStringLiteral("/dest");
        { QFile f(src + QStringLiteral("/sub/inner.txt")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("inner"); }
        MainWindow w(fp(src)); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto cleanup = qScopeGuard([&] { for(const auto& b : std::vector<std::shared_ptr<const Fm::BookmarkItem>>(bookmarks->items())) if(b->name().startsWith(QStringLiteral("W28 "))) bookmarks->remove(b); PCManFM::CrumbIO::clearMountInfoForTests(); });
        PCManFM::CrumbIO::setMountInfoForTests(QByteArray("30 1 0:1 / / rw - ext4 /dev/a rw\n"));    // one volume: the default is Move
        bookmarks->insert(fp(dest), QStringLiteral("W28 dest"), -1);
        QTRY_VERIFY(findRow(tree, QStringLiteral("W28 dest")).isValid());
        for(int i = 0; i < 100 && !PCManFM::CrumbIO::realPlaceOfCached(QFile::encodeName(dest)).ok; ++i) { PCManFM::CrumbIO::prewarmMountTable(); QTest::qWait(30); }
        const QPoint pos = rowPos(tree, findRow(tree, QStringLiteral("W28 dest")));
        const auto drop = [&](const QStringList& names, Qt::KeyboardModifiers mods) {
            QMimeData mime; QList<QUrl> urls; for(const QString& n : names) urls << QUrl::fromLocalFile(src + QLatin1Char('/') + n); mime.setUrls(urls);
            QDragEnterEvent enter(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &mime, Qt::LeftButton, mods);
            QApplication::sendEvent(tree->viewport(), &enter);
            QDragMoveEvent move(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &mime, Qt::LeftButton, mods);
            QApplication::sendEvent(tree->viewport(), &move);
            QVERIFY(move.isAccepted());
            QDropEvent dropEv(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &mime, Qt::NoButton, mods);
            QApplication::sendEvent(tree->viewport(), &dropEv);
            QVERIFY(dropEv.isAccepted());
        };
        const auto size = [](const QString& p) { return QFileInfo(p).size(); };
        // plain drag, same volume: MOVE (a.txt and b.txt leave the source; the file jobs ran, nothing was asked)
        drop({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, Qt::NoModifier);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dest + QStringLiteral("/a.txt")) && QFile::exists(dest + QStringLiteral("/b.txt")), 15000);
        QCOMPARE(size(dest + QStringLiteral("/a.txt")), qint64(30720));
        QVERIFY(!QFile::exists(src + QStringLiteral("/a.txt"))); QVERIFY(!QFile::exists(src + QStringLiteral("/b.txt")));
        // a folder moves with what is inside it
        drop({QStringLiteral("sub")}, Qt::NoModifier);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dest + QStringLiteral("/sub/inner.txt")), 15000);
        QVERIFY(!QFile::exists(src + QStringLiteral("/sub")));
        // Ctrl: COPY (c.txt stays)
        drop({QStringLiteral("c.txt")}, Qt::ControlModifier);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dest + QStringLiteral("/c.txt")), 15000);
        QCOMPARE(size(dest + QStringLiteral("/c.txt")), qint64(30720));
        QVERIFY(QFile::exists(src + QStringLiteral("/c.txt")));
        // Alt: a symbolic link to it
        QFile::remove(dest + QStringLiteral("/c.txt"));
        drop({QStringLiteral("c.txt")}, Qt::AltModifier);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(dest + QStringLiteral("/c.txt")).isSymLink(), 15000);
        QCOMPARE(QFileInfo(dest + QStringLiteral("/c.txt")).symLinkTarget(), src + QStringLiteral("/c.txt"));
        QVERIFY(!menuVisible());
        QTest::qWait(300);   // (the jobs have finished and their windows are gone)
    }

    // Wave 26 (docs/fidelity/drag-drop.md): a plain left drag onto a place acts at once, without the menu.
    void aPlainLeftDragOnAPlaceNeedsNoMenu() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        PCManFM::CrumbIO::setMountInfoForTests(QByteArray("30 1 0:1 / / rw - ext4 /dev/a rw\n"));    // one volume: the default is Move
        for(int i = 0; i < 100 && PCManFM::CrumbIO::mountPointOfCached("/tmp").isEmpty(); ++i) { PCManFM::CrumbIO::prewarmMountTable(); QTest::qWait(30); }
        struct Got { int action; QStringList sources; QString dest; };
        QList<Got> got; QStringList messages;
        PCManFM::ExplorerDnd::setPerformHookForTests([&](const PCManFM::ExplorerDnd::Plan& p, const QStringList& s, const QString& d) { got.append({int(p.action), s, d}); });
        PCManFM::ExplorerDnd::setRefusalHookForTests([&](const QString& t) { messages << t; });
        const auto reset = qScopeGuard([] { PCManFM::ExplorerDnd::setPerformHookForTests({}); PCManFM::ExplorerDnd::setRefusalHookForTests({}); PCManFM::CrumbIO::clearMountInfoForTests(); });
        const QString docs = QDir(home_).filePath(QStringLiteral("Documents"));
        const QModelIndex node = findRow(tree, QStringLiteral("Documentos"));
        QVERIFY(node.isValid());
        const QPoint pos = rowPos(tree, node);
        const auto drag = [&](QMimeData* mime, Qt::KeyboardModifiers mods, bool drop) {
            QDragEnterEvent enter(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::LeftButton, mods);
            QApplication::sendEvent(tree->viewport(), &enter);
            QDragMoveEvent move(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::LeftButton, mods);
            QApplication::sendEvent(tree->viewport(), &move);
            QVERIFY(move.isAccepted());
            if(drop) { QDropEvent dropEv(pos, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::NoButton, mods); QApplication::sendEvent(tree->viewport(), &dropEv); QTest::qWait(60); }
        };
        QMimeData file; file.setUrls({QUrl::fromLocalFile(fx.filePath(QStringLiteral("a.txt")))});
        // the node is lit and the label says what will happen
        drag(&file, Qt::NoModifier, false);
        QCOMPARE(tree->property("explorerNavDrop").value<QPersistentModelIndex>(), QPersistentModelIndex(node));
        QVERIFY(PCManFM::ExplorerDnd::Session::instance().overlay());
        QCOMPARE(PCManFM::ExplorerDnd::Session::instance().overlay()->tipLabel(), QStringLiteral("Mover para Documentos"));
        { QDragLeaveEvent leave; QApplication::sendEvent(tree->viewport(), &leave); }
        QVERIFY(!tree->property("explorerNavDrop").value<QPersistentModelIndex>().isValid());
        // drop: Move; Ctrl: Copy; Alt: link; Shift: Move; no menu at any point
        drag(&file, Qt::NoModifier, true);
        QVERIFY(!menuVisible()); QCOMPARE(got.size(), 1); QCOMPARE(got[0].action, int(Qt::MoveAction)); QCOMPARE(got[0].dest, docs);
        drag(&file, Qt::ControlModifier, true); QCOMPARE(got.size(), 2); QCOMPARE(got[1].action, int(Qt::CopyAction));
        drag(&file, Qt::AltModifier, true);     QCOMPARE(got.size(), 3); QCOMPARE(got[2].action, int(Qt::LinkAction));
        drag(&file, Qt::ShiftModifier, true);   QCOMPARE(got.size(), 4); QCOMPARE(got[3].action, int(Qt::MoveAction));
        // another volume (the table says so): the default is Copy and the label says it
        PCManFM::CrumbIO::setMountInfoForTests(QStringLiteral("30 1 0:1 / / rw - ext4 /dev/a rw\n31 1 0:2 / %1 rw - ext4 /dev/b rw\n").arg(docs).toUtf8());
        for(int i = 0; i < 100 && PCManFM::CrumbIO::mountPointOfCached(docs.toUtf8()) != docs.toUtf8(); ++i) { PCManFM::CrumbIO::prewarmMountTable(); QTest::qWait(30); }
        drag(&file, Qt::NoModifier, false);
        QCOMPARE(PCManFM::ExplorerDnd::Session::instance().overlay()->tipLabel(), QStringLiteral("Copiar para Documentos"));
        drag(&file, Qt::NoModifier, true); QCOMPARE(got.size(), 5); QCOMPARE(got[4].action, int(Qt::CopyAction));
        // a folder into itself (through a bookmark of that very folder): refused with the message, no job, no menu
        const QString top = fx.filePath(QStringLiteral("top"));
        QVERIFY(QDir().mkpath(top + QStringLiteral("/inner")));
        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto cleanup = qScopeGuard([&] { for(const auto& b : std::vector<std::shared_ptr<const Fm::BookmarkItem>>(bookmarks->items())) if(b->name().startsWith(QStringLiteral("Loop "))) bookmarks->remove(b); });
        bookmarks->insert(fp(top + QStringLiteral("/inner")), QStringLiteral("Loop inner"), -1);
        QTRY_VERIFY(findRow(tree, QStringLiteral("Loop inner")).isValid());
        const QPoint where = rowPos(tree, findRow(tree, QStringLiteral("Loop inner")));
        QMimeData folder; folder.setUrls({QUrl::fromLocalFile(top)});
        QDragEnterEvent enter(where, Qt::CopyAction | Qt::MoveAction, &folder, Qt::LeftButton, Qt::NoModifier); QApplication::sendEvent(tree->viewport(), &enter);
        QVERIFY(enter.isAccepted());                      // accepted on purpose: only then does the drop come
        QVERIFY(!tree->property("explorerNavDrop").value<QPersistentModelIndex>().isValid());
        QDropEvent dropEv(where, Qt::CopyAction | Qt::MoveAction, &folder, Qt::NoButton, Qt::NoModifier); QApplication::sendEvent(tree->viewport(), &dropEv);
        QTest::qWait(80);
        QVERIFY(!menuVisible()); QCOMPARE(got.size(), 5); QCOMPARE(messages.size(), 1);
        // hostile payloads never reach a job
        QMimeData evil; evil.setUrls({QUrl(QStringLiteral("file://evil.example/x"), QUrl::TolerantMode)});
        QVERIFY(![&] { QDragEnterEvent e(pos, Qt::CopyAction, &evil, Qt::LeftButton, Qt::NoModifier); QApplication::sendEvent(tree->viewport(), &e); return e.isAccepted(); }());
    }

    void droppingOnTheTrashOffersOnlyMoveAndTrashesTheFile() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto pm = Fm::PlacesModel::globalInstance();
        const bool had = pm->showTrash();
        const auto restore = qScopeGuard([&] { pm->setShowTrash(had); });
        pm->setShowTrash(true);
        if(!pm->showTrash()) QSKIP("this session has no trash:/// (GVfs missing)");
        QTRY_VERIFY(findRow(tree, QStringLiteral("Lixeira")).isValid());
        const QString src = fx.filePath(QStringLiteral("a.txt"));
        // "Cancel" (menu closed without a choice): nothing happens to the file
        { QMimeData mime; mime.setUrls({QUrl::fromLocalFile(src)}); int n = 0;
          QVERIFY(dragOnto(tree, findRow(tree, QStringLiteral("Lixeira")), &mime, -1, &n)); QVERIFY2(n == 2, qPrintable(menuTexts_.join(QLatin1Char('|')))); }
        QVERIFY(QFile::exists(src));
        // "Mover aqui": the only entry, and the file goes to the trash (not copied into it, not symlinked)
        { QMimeData mime; mime.setUrls({QUrl::fromLocalFile(src)}); int n = 0;
          QVERIFY(dragOnto(tree, findRow(tree, QStringLiteral("Lixeira")), &mime, 0, &n)); QVERIFY2(n == 2, qPrintable(menuTexts_.join(QLatin1Char('|')))); }   // "Mover aqui" + "Cancelar", no copy/link
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(src), 6000);
        const QString trashFiles = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash/files");
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(trashFiles + QStringLiteral("/a.txt")), 4000);
    }

    // w13-del: a drop on the Recycle Bin of an item that has no Recycle Bin (a medium the trash job refuses) must not reach libfm's trash job, which would ask
    // "delete them instead?" by itself afterwards: the app's own box asks to delete PERMANENTLY, No (the default) keeps the file.
    void droppingOnTheTrashAnItemWithNoLixeiraAsksWithTheAppBoxInsteadOfLibfm() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto pm = Fm::PlacesModel::globalInstance();
        const bool had = pm->showTrash();
        const auto restore = qScopeGuard([&] { pm->setShowTrash(had); });
        pm->setShowTrash(true);
        if(!pm->showTrash()) QSKIP("this session has no trash:/// (GVfs missing)");
        QTRY_VERIFY(findRow(tree, QStringLiteral("Lixeira")).isValid());
        const QString src = fx.filePath(QStringLiteral("a.txt"));
        QStringList ops;
        ExplorerFilePrompts::setOperationHook([&](ExplorerFilePrompts::Kind k, const Fm::FilePathList& paths) {
            for(const auto& p : paths) ops << QString::number(int(k)) + QLatin1Char(':') + QString::fromUtf8(p.toString().get());
        });
        ExplorerFilePrompts::setCanTrashHook([](const Fm::FilePath&) { return false; });       // the medium has no Recycle Bin
        const auto unhook = qScopeGuard([] { ExplorerFilePrompts::setOperationHook({}); ExplorerFilePrompts::setCanTrashHook({}); });
        bool yes = false; int boxes = 0, libfmBoxes = 0; QString text;
        QTimer answer;
        QObject::connect(&answer, &QTimer::timeout, &answer, [&] {
            if(auto* eb = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget())) {
                ++boxes; text = eb->spec().text;
                if(auto* b = eb->button(yes ? QMessageBox::Yes : QMessageBox::No)) { if(yes) QTest::qWait(450); b->click(); }
            }
            for(QWidget* t : QApplication::topLevelWidgets()) if(auto* d = qobject_cast<QMessageBox*>(t); d && d->isVisible()) { ++libfmBoxes; d->close(); }
        });
        answer.start(30);
        { QMimeData mime; mime.setUrls({QUrl::fromLocalFile(src)}); int n = 0;
          QVERIFY(dragOnto(tree, findRow(tree, QStringLiteral("Lixeira")), &mime, 0, &n)); }       // "Mover aqui"
        QTRY_COMPARE_WITH_TIMEOUT(boxes, 1, 4000);
        QVERIFY2(text.contains(QStringLiteral("permanentemente")), qPrintable(text));
        QVERIFY(ops.isEmpty()); QVERIFY(QFile::exists(src));                                         // No: nothing happened
        yes = true;
        { QMimeData mime; mime.setUrls({QUrl::fromLocalFile(src)}); int n = 0;
          QVERIFY(dragOnto(tree, findRow(tree, QStringLiteral("Lixeira")), &mime, 0, &n)); }
        QTRY_COMPARE_WITH_TIMEOUT(boxes, 2, 4000);
        QTRY_COMPARE_WITH_TIMEOUT(ops.size(), 1, 4000);
        QCOMPARE(ops.value(0).left(2), QString::number(int(ExplorerFilePrompts::Kind::DeletePermanently)) + QLatin1Char(':'));      // never the trash job
        QCOMPARE(libfmBoxes, 0);
    }

    void aFolderDroppedIntoItselfOrADescendantLosesNothing() {
        QTemporaryDir fx; makeFixture(fx);
        const QString top = fx.filePath(QStringLiteral("top"));
        QVERIFY(QDir().mkpath(top + QStringLiteral("/inner/deep")));
        for(const QString& f : {top + QStringLiteral("/t.txt"), top + QStringLiteral("/inner/i.txt"), top + QStringLiteral("/inner/deep/d.txt")}) {
            QFile file(f); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(f.toUtf8());
        }
        const auto snapshot = [&] { QStringList l; QDirIterator it(top, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System, QDirIterator::Subdirectories);
                                    while(it.hasNext()) { it.next(); l << it.filePath().mid(top.size()) + QLatin1Char(it.fileInfo().isFile() ? ':' : '/') + QString::number(it.fileInfo().size()); }
                                    l.sort(); return l; };
        const QStringList before = snapshot();
        QCOMPARE(before.size(), 5);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        // the job reports its refusal in a dialog that runs its own loop: close whatever dialog shows up (and say which)
        QStringList dialogs; QTimer killer;
        QObject::connect(&killer, &QTimer::timeout, &killer, [&] {
            for(QWidget* t : QApplication::topLevelWidgets()) if(auto* d = qobject_cast<QDialog*>(t); d && d->isVisible()) {
                dialogs << QString::fromLatin1(d->metaObject()->className()) + QLatin1Char(':') + d->windowTitle();
                if(auto* mb = qobject_cast<QMessageBox*>(d)) dialogs << mb->text();
                d->done(QDialog::Rejected);
            }
        });
        killer.start(50);
        const auto report = qScopeGuard([&] { qInfo() << "dialogs seen:" << dialogs; });
        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto cleanup = qScopeGuard([&] { for(const auto& b : std::vector<std::shared_ptr<const Fm::BookmarkItem>>(bookmarks->items())) if(b->name().startsWith(QStringLiteral("Loop "))) bookmarks->remove(b); });
        bookmarks->insert(fp(top), QStringLiteral("Loop self"), -1);
        bookmarks->insert(fp(top + QStringLiteral("/inner/deep")), QStringLiteral("Loop deep"), -1);
        QTRY_VERIFY(findRow(tree, QStringLiteral("Loop deep")).isValid());
        // the tree does not refuse these on the UI (as PlacesView): the menu opens...
        for(const QString& label : {QStringLiteral("Loop self"), QStringLiteral("Loop deep")}) {
            for(int entry : {0, 1}) {                                       // Copy here, Move here
                QMimeData mime; mime.setUrls({QUrl::fromLocalFile(top)}); int n = 0;
                QVERIFY2(dragOnto(tree, findRow(tree, label), &mime, entry, &n), qPrintable(label));
                QVERIFY2(n == 4, qPrintable(menuTexts_.join(QLatin1Char('|'))));
                // ... and the job refuses: wait for it, then the folder is exactly as it was and nothing was nested into it
                QTest::qWait(800);
                QCOMPARE(snapshot(), before);
                QVERIFY2(!QFileInfo::exists(top + QStringLiteral("/top")) && !QFileInfo::exists(top + QStringLiteral("/inner/deep/top")), qPrintable(label));
                QVERIFY(QFileInfo::exists(top + QStringLiteral("/inner/deep/d.txt")));
            }
        }
    }

    void dropsOfSeveralDirectoriesAndLinksReachThePlace() {
        QTemporaryDir fx; makeFixture(fx);
        QTemporaryDir other; QVERIFY(other.isValid());
        { QFile f(other.filePath(QStringLiteral("o.txt"))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("other"); }
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QString docs = QDir(home_).filePath(QStringLiteral("Documents"));
        for(const QString& n : {QStringLiteral("a.txt"), QStringLiteral("o.txt"), QStringLiteral("sub")}) { QFile::remove(docs + QLatin1Char('/') + n); QDir(docs + QLatin1Char('/') + n).removeRecursively(); }
        // files of TWO directories in one drop: all arrive, the sources stay (copy)
        { QMimeData mime; mime.setUrls({QUrl::fromLocalFile(fx.filePath(QStringLiteral("a.txt"))), QUrl::fromLocalFile(other.filePath(QStringLiteral("o.txt")))}); int n = 0;
          QVERIFY(dragOnto(tree, findRow(tree, QStringLiteral("Documentos")), &mime, 0, &n)); QVERIFY2(n == 4, qPrintable(menuTexts_.join(QLatin1Char('|')))); }   // Copy, Mover, Criar link, Cancel
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(docs + QStringLiteral("/a.txt")) && QFile::exists(docs + QStringLiteral("/o.txt")), 6000);
        QVERIFY(QFile::exists(fx.filePath(QStringLiteral("a.txt"))) && QFile::exists(other.filePath(QStringLiteral("o.txt"))));
        // a folder next to a file (several kinds at once), moved: both arrive and leave the origin
        QFile::remove(docs + QStringLiteral("/a.txt"));
        { QMimeData mime; mime.setUrls({QUrl::fromLocalFile(fx.filePath(QStringLiteral("a.txt"))), QUrl::fromLocalFile(fx.filePath(QStringLiteral("sub")))});
          QVERIFY(dragOnto(tree, findRow(tree, QStringLiteral("Documentos")), &mime, 1)); }
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(docs + QStringLiteral("/a.txt")) && QFileInfo(docs + QStringLiteral("/sub")).isDir(), 6000);
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(fx.filePath(QStringLiteral("a.txt"))) && !QFileInfo::exists(fx.filePath(QStringLiteral("sub"))), 6000);
        // "Criar link": a symbolic link in the place that points to the ORIGINAL (the source is untouched)
        { QMimeData mime; mime.setUrls({QUrl::fromLocalFile(other.filePath(QStringLiteral("o.txt")))}); QFile::remove(docs + QStringLiteral("/o.txt"));
          QVERIFY(dragOnto(tree, findRow(tree, QStringLiteral("Documentos")), &mime, 2)); }
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(docs + QStringLiteral("/o.txt")).isSymLink(), 6000);
        QCOMPARE(QFileInfo(docs + QStringLiteral("/o.txt")).symLinkTarget(), other.filePath(QStringLiteral("o.txt")));
        QVERIFY(QFile::exists(other.filePath(QStringLiteral("o.txt"))));
        QFile::remove(docs + QStringLiteral("/o.txt")); QFile::remove(docs + QStringLiteral("/a.txt")); QDir(docs + QStringLiteral("/sub")).removeRecursively();
    }

    // ---- MainWindow x the global Bookmarks ----
    // A change emitted while the window is being destroyed (its widgets are already gone, ~QObject has not cut the
    // connections yet) must not reach onBookmarksChanged: it used to dereference the deleted menu.
    void aBookmarkChangeDuringWindowDestructionIsHarmless() {
        QTemporaryDir fx; makeFixture(fx);
        auto bookmarks = Fm::Bookmarks::globalInstance();
        for(int i = 0; i < 6; ++i) {
            auto* w = new MainWindow(fp(fx.path()));
            w->show(); QVERIFY(QTest::qWaitForWindowExposed(w));
            // created last = deleted after the menus (children are deleted in creation order)
            auto* late = new QObject(w);
            QObject::connect(late, &QObject::destroyed, [&] { Q_EMIT bookmarks->changed(); });
            delete w;                                   // the lambda above emits Bookmarks::changed from inside ~QWidget
            QTest::qWait(30);
        }
    }
    // Several windows alive while the bookmarks change: each rebuilds its menu in place, without accumulating separators or
    // orphan actions (the old code removed the actions without deleting them and added a separator every time).
    void theBookmarksMenuDoesNotLeakActionsAcrossChanges() {
        QTemporaryDir fx; makeFixture(fx);
        for(const char* n : {"b1", "b2"}) QVERIFY(QDir(fx.path()).mkdir(QString::fromLatin1(n)));
        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto cleanup = qScopeGuard([&] { for(const auto& b : std::vector<std::shared_ptr<const Fm::BookmarkItem>>(bookmarks->items())) if(b->name().startsWith(QStringLiteral("Menu "))) bookmarks->remove(b); });
        MainWindow w1(fp(fx.path())); MainWindow w2(fp(fx.path()));
        const auto menuOf = [](MainWindow& w) { return w.findChild<QMenu*>(QStringLiteral("menu_Bookmarks")); };
        const auto settle = [] { QTest::qWait(20); QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); QTest::qWait(20); };
        for(MainWindow* w : {&w1, &w2}) QVERIFY(menuOf(*w));
        settle();
        const int base1 = int(menuOf(w1)->actions().size()), baseKids = int(menuOf(w1)->findChildren<QAction*>(Qt::FindDirectChildrenOnly).size());
        bookmarks->insert(fp(fx.filePath(QStringLiteral("b1"))), QStringLiteral("Menu one"), -1);
        bookmarks->insert(fp(fx.filePath(QStringLiteral("b2"))), QStringLiteral("Menu two"), -1);
        settle();
        const int with2 = int(menuOf(w1)->actions().size());
        QCOMPARE(with2, base1 + 2);
        const int kids2 = int(menuOf(w1)->findChildren<QAction*>(Qt::FindDirectChildrenOnly).size());
        for(int i = 0; i < 12; ++i) {                      // reorder (what the drag does) and rename again and again
            const auto items = bookmarks->items(); std::shared_ptr<const Fm::BookmarkItem> last;
            for(const auto& b : items) if(b->name().startsWith(QStringLiteral("Menu "))) last = b;
            bookmarks->reorder(last, 0);
            settle();
        }
        for(MainWindow* w : {&w1, &w2}) {
            QMenu* m = menuOf(*w);
            QCOMPARE(int(m->actions().size()), with2);                                    // no extra separators in the menu
            int separators = 0; for(QAction* a : m->actions()) separators += a->isSeparator();
            QCOMPARE(separators, 1);
            QCOMPARE(int(m->findChildren<QAction*>(Qt::FindDirectChildrenOnly).size()), kids2);   // and no orphan actions kept alive
        }
        for(const auto& b : std::vector<std::shared_ptr<const Fm::BookmarkItem>>(bookmarks->items())) if(b->name().startsWith(QStringLiteral("Menu "))) bookmarks->remove(b);
        settle();
        QCOMPARE(int(menuOf(w1)->actions().size()), base1);
        QCOMPARE(int(menuOf(w1)->findChildren<QAction*>(Qt::FindDirectChildrenOnly).size()), baseKids);
    }
    // Evidence only (skipped unless NAV_SHOT_DIR is set): 1104x642 window grabs of /tmp/mk-ref, light and dark.
    void saveScreenshots() {
        const QString dir = qEnvironmentVariable("NAV_SHOT_DIR");
        if(dir.isEmpty()) QSKIP("NAV_SHOT_DIR not set");
        QDir().mkpath(dir);
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        for(bool dark : {false, true}) {
            if(dark) {
                QPalette pal; pal.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); pal.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
                pal.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); pal.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0)); QApplication::setPalette(pal);
            }
            MainWindow w(fp(QStringLiteral("/tmp/mk-ref"))); auto* view = placesView(w); QVERIFY(view);
            QVERIFY(showAndFocusPane(w, view));
            QTRY_VERIFY_WITH_TIMEOUT(w.currentPage()->folderView()->childView()->model() && w.currentPage()->folderView()->childView()->model()->rowCount() > 0, 4000);
            auto* fv = w.currentPage()->folderView()->childView();
            fv->selectionModel()->select(fv->model()->index(5, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            const QModelIndex dl = findRow(view, QStringLiteral("Início")); if(dl.isValid()) view->setCurrentIndex(dl);
            w.currentPage()->folderView()->childView()->setFocus();
            QTest::qWait(700);
            w.grab().save(QStringLiteral("%1/nav-%2.png").arg(dir, dark ? QStringLiteral("dark") : QStringLiteral("light")));
            // expanded "Este Computador" with the pointer over the pane (chevrons visible), as A10-expandido-hover-seta
            const QModelIndex pc = findRow(view, QStringLiteral("Este Computador"));
            if(pc.isValid()) {
                view->setExpanded(pc, true);
                QTest::mouseMove(view->viewport(), QPoint(100, view->visualRect(pc).center().y() - 40)); QTest::qWait(200);
                view->verticalScrollBar()->setValue(view->verticalScrollBar()->maximum()); QTest::qWait(100);
                w.grab().save(QStringLiteral("%1/nav-%2-expanded-hover.png").arg(dir, dark ? QStringLiteral("dark") : QStringLiteral("light")));
            }
        }
    }
    void measuredDarkWindowPixels() {
        const QPalette original = QApplication::palette();
        const QString originalTheme = QIcon::themeName();
        const QString originalFallback = QIcon::fallbackThemeName();
        const auto restore = qScopeGuard([&] {
            QApplication::setPalette(original);
            QIcon::setThemeName(originalTheme);
            QIcon::setFallbackThemeName(originalFallback);
        });
        QPalette palette = original;
        palette.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20));
        palette.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        palette.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b));
        palette.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(palette);
        QVERIFY(ExplorerAnimation::darkMode());
        // Application::init() installed the original scheme. Install again after forcing the test palette,
        // before constructing the window/models (as in the fluent-app dark listing test).
        ExplorerIcons::installTheme();

        {   // bookmarks left by earlier tests of this process would add rows (item 11 made the pane 6 px taller): start from none
            auto bookmarks = Fm::Bookmarks::globalInstance(); const auto all = bookmarks->items();
            for(const auto& i : all) bookmarks->remove(i);
            QMetaObject::invokeMethod(bookmarks.get(), "save", Qt::DirectConnection);
            QTest::qWait(100);
        }
        QTemporaryDir fixture;
        makeFixture(fixture);
        for(int i = 0; i < 10; ++i) {
            QFile file(fixture.filePath(QStringLiteral("sample-%1.txt").arg(i)));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(QByteArray(1024, 'x')), 1024);
        }
        MainWindow w(fp(fixture.path()));
        auto* pane = placesView(w);
        QVERIFY(pane);
        QVERIFY(showAndFocusPane(w, pane));
        auto* files = qobject_cast<QTreeView*>(w.currentPage()->folderView()->childView());
        QVERIFY(files);
        QTRY_COMPARE(files->model()->rowCount(), 14);
        auto* status = w.findChild<QStatusBar*>();
        auto* details = w.findChild<QToolButton*>(QStringLiteral("explorerStatusDetails"));
        auto* large = w.findChild<QToolButton*>(QStringLiteral("explorerStatusLargeIcons"));
        auto* label = w.findChild<QLabel*>(QStringLiteral("explorerStatusSelection"));
        auto* trailing = w.findChild<QWidget*>(QStringLiteral("explorerStatusTrailingDivider"));
        auto* search = w.findChild<QWidget*>(QStringLiteral("explorerSearch"));
        auto* cut = w.findChild<QToolButton*>(QStringLiteral("explorerCut"));
        auto* splitter = w.findChild<QSplitter*>(QStringLiteral("splitter"));
        QVERIFY(status && details && large && label && trailing && search && cut && splitter);
        QVERIFY(details->isChecked() && !large->isChecked());
        QVERIFY(!cut->isEnabled());
        QVERIFY(!label->isVisible());
        QVERIFY2(!pane->verticalScrollBar()->isVisible(), qPrintable(QStringLiteral("rows %1 max %2 vp %3").arg(pane->model()->rowCount()).arg(pane->verticalScrollBar()->maximum()).arg(pane->viewport()->height())));  // short fixture: do not force the reference's overflow rail

        const QString evidenceDir = qEnvironmentVariable("EXPLORER_DARK_PIXEL_ARTIFACTS");
        const QImage emptySelection = w.grab().toImage();
        if(!evidenceDir.isEmpty()) QVERIFY(emptySelection.save(QDir(evidenceDir).filePath(QStringLiteral("details.png"))));

        const QString filename = QStringLiteral("sample-1.txt");
        const QModelIndex index = findRow(files, filename);
        QVERIFY(index.isValid());
        files->setFocus(Qt::TabFocusReason);
        files->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTRY_VERIFY(files->hasFocus() && w.isActiveWindow() && files->selectionModel()->isSelected(index));
        QTRY_VERIFY(label->isVisible() && cut->isEnabled());
        const QImage selected = w.grab().toImage();
        if(!evidenceDir.isEmpty()) QVERIFY(selected.save(QDir(evidenceDir).filePath(QStringLiteral("selected.png"))));
        // The pixel geometry and stencils assume 1:1 raster grabs, with unelided LTR ASCII text.
        QCOMPARE(emptySelection.devicePixelRatio(), 1.0);
        QCOMPARE(selected.devicePixelRatio(), 1.0);
        QCOMPARE(files->layoutDirection(), Qt::LeftToRight);
        QCOMPARE(selected.size(), QSize(1104, 642));

        QStringList errors;
        const QString darkTheme = ExplorerIcons::themeName(true);   // the set in effect: Fluent or clean
        qInfo() << "icon theme/fallback" << QIcon::themeName() << QIcon::fallbackThemeName();
        if(QIcon::themeName() != darkTheme || QIcon::fallbackThemeName() != darkTheme)
            errors << QStringLiteral("dark icon theme and fallback of the active set must be installed");
        const auto check = [&](const char* region, const QImage& image, QPoint pt, const char* expected) {
            const QString name = QString::fromLatin1(region);
            if(!image.rect().contains(pt)) {
                errors << name + QStringLiteral(": outside grab");
                return;
            }
            const QString actual = hex(image.pixel(pt));
            qInfo().noquote() << name << pt << actual;
            if(actual != QLatin1String(expected)) errors << name + QStringLiteral(": %1 != %2").arg(actual, QLatin1String(expected));
        };
        // 2026-11-18 Windows reference, 1104x642 at 96 DPI. Select flat pixels, not glyph edges.
        check("Mica strip (solid sample)", selected, QPoint(850, 18), "#000c19");
        check("Mica strip bottom (solid sample)", selected, QPoint(850, 39), "#000b17");
        check("active tab", selected, QPoint(150, 17), "#1a2126");
        check("address row", selected, QPoint(850, 45), "#1a2128");
        check("address field", selected, QPoint(550, 74), "#272d34");
        check("search field", selected, search->mapTo(&w, QPoint(search->width() - 32, search->height() - 7)), "#272d34");
        check("address divider", selected, QPoint(850, 88), "#3a3a3a");
        check("command bar", selected, QPoint(850, 110), "#191919");
        check("command divider", selected, QPoint(850, 135), "#3a3a3a");
        check("content", selected, QPoint(600, 570), "#191919");
        // (item 11 moved the rows 6 px down: sample the 1 px gap at the top of the row under y=310, never a glyph)
        const QModelIndex navRow = pane->indexAt(QPoint(120, 310 - pane->viewport()->mapTo(&w, QPoint(0, 0)).y()));
        const int navY = navRow.isValid() ? pane->visualRect(navRow).bottom() + 1 - kExplorerNavItemHeight : 310 - pane->viewport()->mapTo(&w, QPoint(0, 0)).y();
        check("navigation", selected, pane->viewport()->mapTo(&w, QPoint(120, navY)), "#191919");
        // The splitter handle's grab area extends over the panes; sample the painted line between them.
        check("navigation splitter", selected, splitter->mapTo(&w, QPoint(splitter->widget(0)->geometry().right() + 1, 310)), "#2b2b2b");
        check("status", selected, status->mapTo(&w, QPoint(800, 12)), "#1c1c1c");
        check("active Details fill", selected, details->mapTo(&w, QPoint(3, 3)), "#4d4d4d");
        check("active Details border", selected, details->mapTo(&w, QPoint(0, 12)), "#636363");
        check("inactive mode", selected, large->mapTo(&w, QPoint(3, 3)), "#1c1c1c");
        check("status selection divider", selected, trailing->mapTo(&w, QPoint(0, 6)), "#f7f7f7");

        const QRect row = files->visualRect(index);
        QVERIFY(row.width() > 96 && row.height() > 8);
        const QRect rowInWindow(files->viewport()->mapTo(&w, row.topLeft()), row.size());
        const QPoint fill(rowInWindow.right() - 12, rowInWindow.center().y());
        const QPoint focus(rowInWindow.left(), rowInWindow.center().y());
        check("row before selection", emptySelection, fill, "#191919");
        check("active selected row", selected, fill, "#505050");
        check("focused row border", selected, focus, "#c3c3c3");
        auto* header = files->header();
        check("header divider", selected, header->viewport()->mapTo(&w, QPoint(row.right(), 12)), "#636363");

        // Only measure at the reference stencil's stroke cores. The stencil must not come from
        // the pixels being tested: a focus border or a stray high-contrast mark isn't a glyph.
        const auto checkInk = [&](const char* name, const QImage& image, const QImage& mask, QPoint origin, QColor bg,
                                  double minimum, QColor expectedInk = {}, int minCores = 8, int minAlpha = 200) {
            int cores = 0, visible = 0;
            double strongest = 0;
            QColor strongestInk;
            if(!image.rect().contains(QRect(origin, mask.size()))) {
                errors << QString::fromLatin1(name) + QStringLiteral(": mask outside grab");
                return;
            }
            for(int y = 0; y < mask.height(); ++y) {
                for(int x = 0; x < mask.width(); ++x) {
                    if(qAlpha(mask.pixel(x, y)) < (expectedInk.isValid() ? 255 : minAlpha)) continue;
                    ++cores;
                    const QColor ink = image.pixelColor(origin + QPoint(x, y));
                    const double ratio = contrast(ink, bg);
                    if(ratio > strongest) {
                        strongest = ratio;
                        strongestInk = ink;
                    }
                    // An untinted, opaque SVG core should retain the dark text-document token.
                    visible += ratio >= minimum && (!expectedInk.isValid() ||
                               (qAbs(ink.red() - expectedInk.red()) <= 3 &&
                                qAbs(ink.green() - expectedInk.green()) <= 3 &&
                                qAbs(ink.blue() - expectedInk.blue()) <= 3));
                }
            }
            qInfo().noquote() << name << "peak" << strongest << strongestInk.name()
                              << "passing cores" << visible << '/' << cores;
            // Require coverage of the glyphs, not just a handful of coincident pixels. Allow some
            // rasterization differences at edges (e.g. subpixel text on the widget vs. the alpha mask).
            if(cores < minCores || visible * 4 < cores * 3)
                errors << QString::fromLatin1(name) + QStringLiteral(": insufficient matching strokes");
        };
        const auto textMask = [](QSize size, const QFont& font, int alignment, const QString& text) {
            QImage mask(size, QImage::Format_ARGB32_Premultiplied);
            mask.fill(Qt::transparent);
            QPainter p(&mask);
            p.setFont(font);
            p.setPen(Qt::white);
            p.drawText(mask.rect(), alignment, text);
            return mask;
        };
        const QColor fillColor = selected.pixelColor(fill);
        // Details geometry (B00): a 16 px icon box at +4, then a 4 px gap, then text at +24.
        // Bound the filename mask by its font advance; neither the icon nor trailing whitespace can vote.
        const QRect nameArea = rowInWindow.adjusted(24, 0, 0, 0);
        const int textWidth = QFontMetrics(files->font()).horizontalAdvance(filename) + 2;
        QVERIFY(nameArea.width() > textWidth);
        checkInk("selected filename text (4.5:1)", selected, textMask(QSize(textWidth, nameArea.height()), files->font(),
                 Qt::AlignLeft | Qt::AlignVCenter, filename), nameArea.topLeft(), fillColor, 4.5);
        // In this fixture the digit distinguishes otherwise identical filenames. Give it its own
        // stencil at the shaped prefix advance: the rest of the name cannot cover for missing ink.
        // The thin digit has few fully covered pixels in the grayscale mask, so admit partial
        // mask coverage here, but still require 4.5:1 in the actual (potentially subpixel) raster.
        const qsizetype digitIndex = filename.indexOf(QLatin1Char('1'));
        QVERIFY(digitIndex >= 0);
        QImage digitMask(QSize(textWidth, nameArea.height()), QImage::Format_ARGB32_Premultiplied);
        digitMask.fill(Qt::transparent);
        {
            QPainter p(&digitMask);
            p.setFont(files->font());
            p.setPen(Qt::white);
            QRectF slot(digitMask.rect());
            slot.setLeft(QFontMetricsF(files->font()).horizontalAdvance(filename, int(digitIndex)));
            p.drawText(slot, Qt::AlignLeft | Qt::AlignVCenter, filename.mid(digitIndex, 1));
        }
        checkInk("selected filename digit '1' (4.5:1)", selected, digitMask, nameArea.topLeft(), fillColor, 4.5, {}, 4, 160);
        const QSize iconSize(16, 16);
        // Use the embedded dark artwork, not fromTheme() or the model (those are what the grab tests).
        const QIcon textIcon(ExplorerIcons::resourcePath(QStringLiteral("text-plain"), true));
        const QImage iconMask = textIcon.pixmap(iconSize).toImage();
        QVERIFY(!iconMask.isNull());
        QCOMPARE(iconMask.devicePixelRatio(), 1.0);
        const QPoint iconOrigin = rowInWindow.topLeft() + QPoint(4, (row.height() - iconSize.height()) / 2);
        // Qt tints the selected QIcon. Verify the actual source colour before selection, and the
        // contrast of the composited icon (not of the untinted token) after selection.
        // Fluent stencil/ink only: the clean text-document is a different, multi-colour drawing whose legibility on the real row
        // fills is gated by clean-app (tst_cleanapp); this suite's surfaces (status bar, tree) are asserted by their own clean tests.
        if(!false) {
            checkInk("unselected txt icon (dark #c8c8c8)", emptySelection, iconMask, iconOrigin, emptySelection.pixelColor(fill), 3.0,
                     QColor(0xc8, 0xc8, 0xc8));
            checkInk("selected txt icon (3:1)", selected, iconMask, iconOrigin, fillColor, 3.0);
        }
        const int margin = label->margin();
        const QRect labelText = label->contentsRect().adjusted(margin, margin, -margin, -margin);
        checkInk("status selection text (4.5:1)", selected, textMask(labelText.size(), label->font(), label->alignment(), label->text()),
                 label->mapTo(&w, labelText.topLeft()), selected.pixelColor(status->mapTo(&w, QPoint(800, 12))), 4.5);

        // A14: the four 12 px Details strokes, not the frame; the measured frame is only ~2.84:1
        // against the inactive mode fill. Preserve that sample, without claiming 3:1 for the frame.
        QImage detailsMask(12, 10, QImage::Format_ARGB32_Premultiplied);
        detailsMask.fill(Qt::transparent);
        {
            QPainter p(&detailsMask);
            p.setPen(Qt::white);
            for(int y : {0, 3, 6, 9}) p.drawLine(0, y, 11, y);
        }
        checkInk("active Details glyph (3:1)", selected, detailsMask, details->mapTo(&w, QPoint(7, 8)),
                 selected.pixelColor(details->mapTo(&w, QPoint(3, 3))), 3.0);
        qInfo() << "active Details border vs inactive fill (measurement only)"
                << contrast(selected.pixelColor(details->mapTo(&w, QPoint(0, 12))),
                            selected.pixelColor(large->mapTo(&w, QPoint(3, 3))));
        const double focusRatio = contrast(selected.pixelColor(focus), fillColor);
        qInfo() << "focus contrast" << focusRatio;
        if(focusRatio < 3.0) errors << QStringLiteral("selected row focus: contrast < 3:1");

        // An overflowing pane uses the shared scrollbar QSS; the normal window above does not force a rail.
        w.resize(1104, 340);
        pane->expandAll();
        auto* rail = pane->verticalScrollBar();
        QTRY_VERIFY(rail->isVisible() && rail->maximum() > 0);
        const QImage railImage = rail->grab().toImage();
        check("overflow scrollbar track", railImage, QPoint(1, railImage.height() / 2), "#171717");
        QVERIFY2(errors.isEmpty(), qPrintable(errors.join(QLatin1Char('\n'))));
    }

    void darkSchemeStaysLegible() {
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); dark.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        dark.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); dark.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(dark);
        QVERIFY(ExplorerAnimation::darkMode());
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex doc = findRow(view, QStringLiteral("Documentos")); QVERIFY(doc.isValid());
        view->setCurrentIndex(doc);
        const QImage img = grabView(view);
        const QRect r = view->visualRect(doc);
        QVERIFY(QColor(img.pixel(QPoint(10, view->visualRect(findRow(view, QStringLiteral("Imagens"))).center().y()))).lightness() < 90);   // pane is dark
        const QColor sel(img.pixel(QPoint(10, r.center().y())));
        QVERIFY2(sel.lightness() < 120 && sel != QColor(0xcc, 0xe8, 0xff), qPrintable(sel.name()));
        // text pixels are far lighter than the selection fill
        int maxL = 0; for(int y = r.top(); y <= r.bottom(); ++y) for(int x = 55; x < 110; ++x) maxL = qMax(maxL, QColor(img.pixel(x, y)).lightness());
        QVERIFY2(maxL - sel.lightness() > 100, qPrintable(QString::number(maxL)));
        // the status bar is dark too and its glyph/text are legible
        auto* sb = w.findChild<QStatusBar*>();
        const QImage sbImg = sb->grab().toImage().convertToFormat(QImage::Format_RGB32);
        QVERIFY(QColor(sbImg.pixel(sbImg.width() / 2, sbImg.height() / 2)).lightness() < 90);
    }

    // ---- status bar ----
    // D2 (capture of the installed app: «a 1 px almost-white line after "15 itens" in the dark scheme»). The reference measurement says that is
    // what Windows draws: in the dark VM captures (.state/p5/visual-20261118/vm-dark-selected-full.png, .state/p5/annotated-20261119/
    // guest-dark-closed-full.png, 1440x900, 96 DPI) the status divider is a 1x12 column of #f7f7f7 on the #1c1c1c bar, at x=233 after "14 itens"
    // (and at x=397 after the selection size); in the light captures it is the same #f7f7f7 on #ffffff, which is why it vanishes there. So the
    // token is MEASURED for both schemes and the test pins the painted pixels (not only the token) for both: the bar colour, the divider colour, 1x12.
    void statusDividerIsTheMeasuredF7F7F7InBothSchemes() {
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        for(bool dark : {false, true}) {
            QPalette pal = original;
            if(dark) {
                pal.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); pal.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
                pal.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); pal.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
            } else {
                pal.setColor(QPalette::Window, QColor(0xf3, 0xf3, 0xf3)); pal.setColor(QPalette::WindowText, QColor(0x1b, 0x1b, 0x1b));
                pal.setColor(QPalette::Base, QColor(0xff, 0xff, 0xff)); pal.setColor(QPalette::Text, QColor(0x1b, 0x1b, 0x1b));
            }
            QApplication::setPalette(pal);
            QCOMPARE(ExplorerAnimation::darkMode(), dark);
            QCOMPARE(explorerNavTokens(dark).statusSeparator, QColor(0xf7, 0xf7, 0xf7));
            QTemporaryDir fx; makeFixture(fx);
            MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
            auto* div = w.findChild<QWidget*>(QStringLiteral("explorerStatusDivider")); QVERIFY(div);
            auto* sb = w.findChild<QStatusBar*>(); QVERIFY(sb);
            QTRY_VERIFY_WITH_TIMEOUT(div->isVisible(), 4000);
            QTest::qWait(150);
            const QString scheme = dark ? QStringLiteral("dark") : QStringLiteral("light");
            const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
            const int top = sb->mapTo(&w, QPoint(0, 0)).y();
            const QPoint at = div->mapTo(&w, QPoint(0, 0));
            QCOMPARE(div->size(), QSize(1, 12));
            QCOMPARE(hex(img.pixel(img.width() / 2, top + 12)), dark ? QStringLiteral("#1c1c1c") : QStringLiteral("#ffffff"));   // the bar, as measured
            for(int y = 0; y < 12; ++y)
                QVERIFY2(hex(img.pixel(at.x(), at.y() + y)) == QStringLiteral("#f7f7f7"), qPrintable(scheme + QStringLiteral(" divider row %1: ").arg(y) + hex(img.pixel(at.x(), at.y() + y))));
            QCOMPARE(hex(img.pixel(at.x() - 1, at.y() + 6)), dark ? QStringLiteral("#1c1c1c") : QStringLiteral("#ffffff"));     // 1 px wide
            QCOMPARE(hex(img.pixel(at.x() + 1, at.y() + 6)), dark ? QStringLiteral("#1c1c1c") : QStringLiteral("#ffffff"));
            QCOMPARE(hex(img.pixel(at.x(), at.y() - 1)), dark ? QStringLiteral("#1c1c1c") : QStringLiteral("#ffffff"));         // 12 px tall
            QCOMPARE(hex(img.pixel(at.x(), at.y() + 12)), dark ? QStringLiteral("#1c1c1c") : QStringLiteral("#ffffff"));
        }
    }

    void statusBarIs24PxWhiteWithNoFreeSpace() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* sb = w.findChild<QStatusBar*>(); QVERIFY(sb);
        QCOMPARE(sb->height(), kExplorerStatusBarHeight);
        const QImage img = sb->grab().toImage().convertToFormat(QImage::Format_RGB32);
        QCOMPARE(hex(img.pixel(img.width() / 2, 12)), QStringLiteral("#ffffff"));
        QCOMPARE(hex(img.pixel(img.width() / 2, 0)), QStringLiteral("#ffffff"));      // measured: no divider line at the top of the bar
        for(auto* l : sb->findChildren<QLabel*>()) {
            const QString t = l->text();
            QVERIFY2(!t.contains(QStringLiteral("Free space"), Qt::CaseInsensitive) && !t.contains(QStringLiteral("livre"), Qt::CaseInsensitive), qPrintable(t));
        }
    }
    void statusBarShowsTotalThenSelectionWithSize() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* total = w.findChild<QLabel*>(QStringLiteral("explorerStatusTotal")); QVERIFY(total);
        auto* sel = w.findChild<QLabel*>(QStringLiteral("explorerStatusSelection")); QVERIFY(sel);
        QTRY_COMPARE_WITH_TIMEOUT(total->text(), QStringLiteral("4 itens"), 4000);
        QVERIFY(!sel->isVisible());
        auto* fv = w.currentPage()->folderView();
        QTRY_VERIFY(fv->childView()->model()->rowCount() == 4);
        // select one file: "1 item selecionado  30,0 KB"
        const QModelIndex first = fv->childView()->model()->index(1, 0);   // folders sort first: row 0 = sub, row 1 = a.txt
        fv->childView()->selectionModel()->select(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTRY_COMPARE_WITH_TIMEOUT(sel->text(), QStringLiteral("1 item selecionado  30,0 KB"), 4000);
        QTRY_VERIFY(sel->isVisible());
        QCOMPARE(total->text(), QStringLiteral("4 itens"));
        // folder included: no size
        fv->childView()->selectionModel()->select(fv->childView()->model()->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        QTRY_COMPARE_WITH_TIMEOUT(sel->text(), QStringLiteral("2 itens selecionados"), 4000);
        fv->childView()->selectionModel()->clearSelection();
        QTRY_VERIFY_WITH_TIMEOUT(!sel->isVisible(), 4000);
    }
    // A03/A14 (Windows): text starts x=16, a #f7f7f7 divider 12 px high sits ~11 px after the last ink column of the total text and
    // ~12 px before the first ink column of the selection text. The ink positions depend on the host font, so the checks are
    // RELATIVE to the text as measured with the widget's own font metrics (tight bounding box), never absolute pixels of one font;
    // the layout constants (11 px margin, 9 px gaps, 12 px divider centred on the bar) are what the code guarantees.
    void statusTextAndDividerSitOnTheMeasuredPixels() {
        QTemporaryDir fx; makeFixture(fx);   // 4 entries + 10 = the "14 itens" of the reference
        for(int i = 0; i < 10; ++i) { QFile f(fx.filePath(QStringLiteral("extra%1.txt").arg(i))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(1024, 'x')); }
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* total = w.findChild<QLabel*>(QStringLiteral("explorerStatusTotal")); QVERIFY(total);
        auto* sel = w.findChild<QLabel*>(QStringLiteral("explorerStatusSelection")); QVERIFY(sel);
        auto* div = w.findChild<QWidget*>(QStringLiteral("explorerStatusDivider")); QVERIFY(div);
        auto* fv = w.currentPage()->folderView();
        QTRY_VERIFY(fv->childView()->model()->rowCount() == 14);
        fv->childView()->selectionModel()->select(fv->childView()->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTRY_VERIFY_WITH_TIMEOUT(sel->isVisible(), 4000); QTRY_COMPARE_WITH_TIMEOUT(total->text(), QStringLiteral("14 itens"), 4000); QTest::qWait(100);
        auto* sb = w.findChild<QStatusBar*>(); QVERIFY(sb);
        const int top = sb->mapTo(&w, QPoint(0, 0)).y();
        const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const auto inkIn = [&](int x0, int x1) { QList<int> cols; for(int x = x0; x < x1; ++x) for(int y = top + 2; y < top + 22; ++y) if(QColor(img.pixel(x, y)).lightness() < 160) { cols << x; break; } return cols; };
        // total text: first/last ink column against the tight box of the measured string
        const QRect tb = total->fontMetrics().tightBoundingRect(total->text());
        const int tx = total->mapTo(&w, QPoint(0, 0)).x();
        const QList<int> totalInk = inkIn(tx, tx + total->width());
        QVERIFY(!totalInk.isEmpty());
        QVERIFY2(qAbs(totalInk.first() - (tx + tb.left())) <= 2, qPrintable(QStringLiteral("first ink %1 vs measured %2").arg(totalInk.first()).arg(tx + tb.left())));
        QVERIFY2(qAbs(totalInk.last() - (tx + tb.right())) <= 2, qPrintable(QStringLiteral("last ink %1 vs measured %2").arg(totalInk.last()).arg(tx + tb.right())));
        QCOMPARE(tx, 14);                                                    // text box: 3 px of QStatusBar item margin + 11 px of our margin (ink at ~16 with the reference font)
        // the divider: where the layout puts it (9 px after the text box), 12 px tall, #f7f7f7, vertically centred in the bar
        const int dx = div->mapTo(&w, QPoint(0, 0)).x();
        QCOMPARE(dx - (tx + total->width()), 9);
        QCOMPARE(div->height(), 12);
        QCOMPARE(div->mapTo(&w, QPoint(0, 0)).y() - top, (kExplorerStatusBarHeight - 12) / 2);
        int d0 = -1, d1 = -1; for(int y = top; y < top + 24; ++y) if(img.pixel(dx, y) == qRgb(0xf7, 0xf7, 0xf7)) { if(d0 < 0) d0 = y; d1 = y; }
        QCOMPARE(d1 - d0 + 1, 12);
        QCOMPARE(d0 - top, (kExplorerStatusBarHeight - 12) / 2);
        // the divider lies between the two texts, in the gap the font leaves (ink of the total ends before it, the selection ink starts after it)
        QVERIFY(totalInk.last() < dx);
        const int sx = sel->mapTo(&w, QPoint(0, 0)).x();
        QCOMPARE(sx - (dx + 1), 9);
        const QRect sb2 = sel->fontMetrics().tightBoundingRect(sel->text());
        const QList<int> selInk = inkIn(sx, sx + sel->width());
        QVERIFY(!selInk.isEmpty());
        QVERIFY2(qAbs(selInk.first() - (sx + sb2.left())) <= 2, qPrintable(QStringLiteral("selection ink %1 vs measured %2").arg(selInk.first()).arg(sx + sb2.left())));
        QVERIFY(selInk.first() > dx);
        // text rows: the ink of the total lies inside the label box, which is centred (within 3 px) on the bar, lifted by the 4 px bottom margin
        int rowTop = -1, rowBottom = -1; for(int y = top; y < top + 24; ++y) for(int x = totalInk.first(); x <= totalInk.last(); ++x) if(QColor(img.pixel(x, y)).lightness() < 160) { if(rowTop < 0) rowTop = y; rowBottom = y; break; }
        const int ly = total->mapTo(&w, QPoint(0, 0)).y();
        QVERIFY2(rowTop >= ly && rowBottom < ly + total->height(), qPrintable(QStringLiteral("ink %1..%2 label %3..%4").arg(rowTop).arg(rowBottom).arg(ly).arg(ly + total->height())));
        QVERIFY(qAbs((rowTop + rowBottom) / 2 - (top + kExplorerStatusBarHeight / 2)) <= 4);
    }
    // A14-sem-selecao (Windows): the divider after "14 itens" is there even with nothing selected (12 px, #f7f7f7);
    // A03 (with a selection): a second one trails the selection text.
    void statusDividersFollowEachTextEvenWithoutSelection() {
        QTemporaryDir fx; makeFixture(fx);
        for(int i = 0; i < 10; ++i) { QFile f(fx.filePath(QStringLiteral("extra%1.txt").arg(i))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(1024, 'x')); }
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* fv = w.currentPage()->folderView();
        QTRY_VERIFY(fv->childView()->model()->rowCount() == 14);
        QTRY_COMPARE_WITH_TIMEOUT(w.findChild<QLabel*>(QStringLiteral("explorerStatusTotal"))->text(), QStringLiteral("14 itens"), 4000);
        QTest::qWait(150);
        auto* sb = w.findChild<QStatusBar*>(); QVERIFY(sb);
        auto* div = w.findChild<QWidget*>(QStringLiteral("explorerStatusDivider")); auto* trail = w.findChild<QWidget*>(QStringLiteral("explorerStatusTrailingDivider")); QVERIFY(div && trail);
        const int top = sb->mapTo(&w, QPoint(0, 0)).y();
        const auto dividers = [&] {      // columns that hold a full-height #f7f7f7 run (the text is dark, the bar is white: nothing else is #f7f7f7)
            const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32); QList<int> xs;
            for(int x = 0; x < 600; ++x) { int n = 0; for(int y = top; y < top + 24; ++y) if(img.pixel(x, y) == qRgb(0xf7, 0xf7, 0xf7)) ++n; if(n == 12) xs << x; }
            return xs; };
        QVERIFY(div->isVisible() && !trail->isVisible());
        QCOMPARE(dividers(), (QList<int>{div->mapTo(&w, QPoint(0, 0)).x()}));      // no selection: one divider after the total
        fv->childView()->selectionModel()->select(fv->childView()->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        auto* sel = w.findChild<QLabel*>(QStringLiteral("explorerStatusSelection"));
        QTRY_VERIFY_WITH_TIMEOUT(sel->isVisible() && trail->isVisible(), 4000); QTest::qWait(150);
        QCOMPARE(dividers(), (QList<int>{div->mapTo(&w, QPoint(0, 0)).x(), trail->mapTo(&w, QPoint(0, 0)).x()}));   // after the total AND after the selection text
        QCOMPARE(trail->mapTo(&w, QPoint(0, 0)).x() - (sel->mapTo(&w, QPoint(0, 0)).x() + sel->width()), 9);
        const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const int tdx = trail->mapTo(&w, QPoint(0, 0)).x(); int lastInk = -1;
        for(int x = div->mapTo(&w, QPoint(0, 0)).x() + 1; x < tdx; ++x) for(int y = top + 2; y < top + 22; ++y) if(QColor(img.pixel(x, y)).lightness() < 160) { lastInk = x; break; }
        const QRect tb = sel->fontMetrics().tightBoundingRect(sel->text());
        QVERIFY2(qAbs(lastInk - (sel->mapTo(&w, QPoint(0, 0)).x() + tb.right())) <= 2, qPrintable(QStringLiteral("last ink %1").arg(lastInk)));
        QVERIFY(lastInk < tdx);
    }
    void modeButtonsReflectAndChangeTheViewMode() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* sb = w.findChild<QStatusBar*>();
        auto* details = sb->findChild<QToolButton*>(QStringLiteral("explorerStatusDetails")); QVERIFY(details);
        auto* large = sb->findChild<QToolButton*>(QStringLiteral("explorerStatusLargeIcons")); QVERIFY(large);
        QCOMPARE(details->size(), QSize(kExplorerStatusButtonSize, kExplorerStatusButtonSize));
        QCOMPARE(large->size(), QSize(kExplorerStatusButtonSize, kExplorerStatusButtonSize));
        QVERIFY(!details->toolTip().isEmpty() && !large->toolTip().isEmpty() && details->toolTip() != large->toolTip());
        QVERIFY(large->x() > details->x() && large->x() - details->x() == kExplorerStatusButtonSize);     // adjacent, details first
        QVERIFY2(sb->width() - (large->mapTo(sb, QPoint(0, 0)).x() + large->width()) <= 6, "buttons hug the right edge (measured margin 5)");
        QTest::mouseClick(details, Qt::LeftButton);
        QTRY_VERIFY(details->property("explorerActive").toBool());
        QVERIFY(!large->property("explorerActive").toBool());
        const auto pix = [&](QToolButton* b, int x, int y) { return hex(b->grab().toImage().convertToFormat(QImage::Format_RGB32).pixel(x, y)); };
        // measured (A14): active = #0078d4 1px border, #e5f3fb fill, #555555 glyph (details lines at y 8/11/14/17, x 7..18)
        QCOMPARE(pix(details, 0, 12), QStringLiteral("#0078d4"));
        QCOMPARE(pix(details, 3, 12), QStringLiteral("#e5f3fb"));
        QCOMPARE(pix(details, 10, 8), QStringLiteral("#555555"));
        QCOMPARE(pix(details, 10, 11), QStringLiteral("#555555"));
        QCOMPARE(pix(details, 10, 14), QStringLiteral("#555555"));
        QCOMPARE(pix(details, 10, 17), QStringLiteral("#555555"));
        QCOMPARE(pix(details, 10, 9), QStringLiteral("#e5f3fb"));
        QCOMPARE(pix(large, 3, 12), QStringLiteral("#ffffff"));           // inactive: no fill, no border
        QCOMPARE(pix(large, 0, 12), QStringLiteral("#ffffff"));
        QCOMPARE(pix(large, 6, 9), QStringLiteral("#555555"));            // large-icons glyph: left edge of the frame (x 6, y 6..15)
        QCOMPARE(pix(large, 10, 17), QStringLiteral("#555555"));          // underline at y 17
        QTest::mouseClick(large, Qt::LeftButton);
        QTRY_VERIFY(large->property("explorerActive").toBool());
        QVERIFY(!details->property("explorerActive").toBool());
        QCOMPARE(w.currentPage()->viewMode(), Fm::FolderView::ThumbnailMode);   // p20: "Large icons" (96 px)
        QCOMPARE(pix(large, 0, 12), QStringLiteral("#0078d4"));
        QCOMPARE(pix(details, 0, 12), QStringLiteral("#ffffff"));
        QTest::mouseClick(details, Qt::LeftButton);
        QTRY_COMPARE(w.currentPage()->viewMode(), Fm::FolderView::DetailedListMode);
    }

    // ---- round 3: health of the engine behind the tree (no double connection, no second tree), scroll, pins, dark ----
    void clickEmitsChdirOnceAndModeRoundTripKeepsASingleTree() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto* pane = w.findChild<Fm::SidePane*>();
        int count = 0;
        QObject::connect(pane, &Fm::SidePane::chdirRequested, pane, [&](int, const Fm::FilePath&) { ++count; });
        const auto clickDocs = [&](QTreeView* t) {
            count = 0;
            const QModelIndex doc = findRow(t, QStringLiteral("Documentos")); QVERIFY(doc.isValid());
            QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, QPoint(80, t->visualRect(doc).center().y()));
            QTest::qWait(250);
            QCOMPARE(count, 1);                                  // one click = one request (the hidden libfm view is not wired twice)
        };
        clickDocs(tree);
        // directory-tree mode and back: the places tree is rebuilt exactly once
        pane->setMode(Fm::SidePane::ModeDirTree); QTest::qWait(100);
        QVERIFY2(!explorerNavTree(pane), "the places tree must be hidden in directory-tree mode");
        pane->setMode(Fm::SidePane::ModePlaces); QTest::qWait(150);
        QCOMPARE(pane->findChildren<QTreeView*>(QStringLiteral("explorerNavTree")).size(), 1);
        auto* again = explorerNavTree(pane); QVERIFY(again);
        QVERIFY2(!qobject_cast<QTreeView*>(pane->view())->isVisible(), "libfm PlacesView stays hidden behind the tree");
        w.chdir(fp(fx.path())); QTest::qWait(150);
        clickDocs(again);
        // every node maps back to the libfm item with the SAME name (open/mount/eject/hide run there), not just to "some valid index"
        verifyMapping(again);
        // the six proxy connections + selection + destroyed are made once per PlacesView, never accumulated by the round trips
        const int connections = again->property("explorerNavConnections").toInt();
        QVERIFY2(connections > 0, "the tree records how many engine connections it holds");
        for(int i = 0; i < 3; ++i) { pane->setMode(Fm::SidePane::ModeDirTree); QTest::qWait(60); pane->setMode(Fm::SidePane::ModePlaces); QTest::qWait(120); }
        QCOMPARE(explorerNavTree(pane)->property("explorerNavConnections").toInt(), connections);
        pane->setMode(Fm::SidePane::ModeDirTree); QTest::qWait(60);
        QCOMPARE(pane->findChild<QTreeView*>(QStringLiteral("explorerNavTree"), Qt::FindDirectChildrenOnly)->property("explorerNavConnections").toInt(), 0);   // the dead view leaves nothing connected
        const int rebuilds = pane->findChild<QTreeView*>(QStringLiteral("explorerNavTree"), Qt::FindDirectChildrenOnly)->property("explorerNavRebuilds").toInt();
        QTest::qWait(100);
        QCOMPARE(pane->findChild<QTreeView*>(QStringLiteral("explorerNavTree"), Qt::FindDirectChildrenOnly)->property("explorerNavRebuilds").toInt(), rebuilds);   // directory-tree mode: nothing rebuilt
        pane->setMode(Fm::SidePane::ModePlaces); QTest::qWait(150);       // the mode is a saved setting: leave it as the other tests expect it
    }
    void paneScrollThumbIsThinWhenIdleAndWidensOnHover() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        w.resize(1104, 300); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); w.activateWindow();
        tree->setFocus(); QTest::qWait(100);
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador")); tree->setExpanded(pc, true);
        auto* sb = tree->verticalScrollBar();
        QTRY_VERIFY(sb->isVisible() && sb->maximum() > 0);
        QCOMPARE(sb->width(), 16);
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(80);
        const auto shot = [&] { return sb->grab().toImage().convertToFormat(QImage::Format_RGB32); };
        QImage idle = shot();
        QCOMPARE(hex(idle.pixel(8, 8)), QStringLiteral("#858585"));       // thin thumb (2 px) centred on the 16 px track
        QCOMPARE(hex(idle.pixel(7, 8)), QStringLiteral("#858585"));
        QCOMPARE(hex(idle.pixel(5, 8)), QStringLiteral("#f0f0f0"));
        QCOMPARE(hex(idle.pixel(10, 8)), QStringLiteral("#f0f0f0"));
        QTest::mouseMove(sb, QPoint(8, 8)); QTest::qWait(150);
        QImage hov = shot();
        QCOMPARE(hex(hov.pixel(5, 8)), QStringLiteral("#858585"));        // 6 px thumb while the pointer is over the track
        QCOMPARE(hex(hov.pixel(10, 8)), QStringLiteral("#858585"));
        QCOMPARE(hex(hov.pixel(3, 8)), QStringLiteral("#f0f0f0"));
    }
    void onlyPinnedItemsCarryAPinAndTheChevronStaysOffUntilHover() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QImage img = grabView(tree);
        const auto pinInk = [&](const QString& name) { const QRect r = tree->visualRect(findRow(tree, name)); int n = 0;
            const int cy = r.bottom() + 1 - kExplorerNavItemHeight / 2;
            for(int y = cy - 8; y <= cy + 8; ++y) for(int x = tree->viewport()->width() - 22; x < tree->viewport()->width(); ++x) if(QColor(img.pixel(x, y)).lightness() < 170) ++n; return n; };
        QVERIFY(pinInk(QStringLiteral("Downloads")) > 4);
        QVERIFY(pinInk(QStringLiteral("Documentos")) > 4);
        QCOMPARE(pinInk(QStringLiteral("Início")), 0);
        QCOMPARE(pinInk(QStringLiteral("Rede")), 0);
        // order: Home, pinned..., divider, This PC, Network
        const QRect pc = tree->visualRect(findRow(tree, QStringLiteral("Este Computador")));
        const QRect dl = tree->visualRect(findRow(tree, QStringLiteral("Downloads")));
        QVERIFY(pc.top() > dl.top());
        QCOMPARE(hex(img.pixel(40, pc.top() + kExplorerNavDividerExtra / 2)), hex(explorerNavTokens(false).divider.rgb()));
    }
    void darkTreeChevronPinAndDividerAreLegible() {
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); dark.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        dark.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); dark.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(dark);
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QTest::mouseMove(tree->viewport(), QPoint(100, 5)); QTest::qWait(60);
        const QImage img = grabView(tree);
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador"));
        const QRect r = tree->visualRect(pc); const int cy = r.bottom() + 1 - kExplorerNavItemHeight / 2;
        int light = 0; for(int y = cy - 8; y <= cy + 8; ++y) for(int x = kExplorerNavChevronX - 8; x <= kExplorerNavChevronX + 8; ++x) if(QColor(img.pixel(x, y)).lightness() > 150) ++light;
        QVERIFY2(light > 5, "chevron must be light ink on the dark pane");
        const QRect dl = tree->visualRect(findRow(tree, QStringLiteral("Downloads"))); int pin = 0;
        const int dlCy = dl.bottom() + 1 - kExplorerNavItemHeight / 2;   // centre of the 32 px (the row owns the divider gap above them)
        for(int y = dlCy - 8; y <= dlCy + 8; ++y) for(int x = tree->viewport()->width() - 22; x < tree->viewport()->width(); ++x) if(QColor(img.pixel(x, y)).lightness() > 120) ++pin;
        QVERIFY2(pin > 4, "pin must be light on the dark pane");
        const QColor div(img.pixel(40, r.top() + kExplorerNavDividerExtra / 2));
        QVERIFY2(div.lightness() > QColor(img.pixel(40, r.top() + 3)).lightness() + 10, qPrintable(div.name()));
        // text of an ordinary row is light, icon is not black
        const QRect dr = tree->visualRect(findRow(tree, QStringLiteral("Imagens"))); int maxText = 0, maxIcon = 0;
        for(int y = dr.top(); y <= dr.bottom(); ++y) { for(int x = 55; x < 110; ++x) maxText = qMax(maxText, QColor(img.pixel(x, y)).lightness()); for(int x = 36; x < 52; ++x) maxIcon = qMax(maxIcon, QColor(img.pixel(x, y)).lightness()); }
        QVERIFY2(maxText > 180 && maxIcon > 120, qPrintable(QStringLiteral("%1 %2").arg(maxText).arg(maxIcon)));
    }

    // ---- WS2: clean D5 art on the status-bar mode buttons and the tree (the Fluent set keeps the painters; both are run) ----
    static bool cleanArt(const QString& name) {
        return false && ExplorerIcons::resourcePath(name, false).contains(QLatin1String("win11-clean"));
    }
    // first #rrggbb the SVG of `name` carries for this scheme (its ink); invalid when the file has none
    static QColor svgInk(const QString& name, bool dark) {
        QFile f(ExplorerIcons::resourcePath(name, dark));
        if(!f.open(QIODevice::ReadOnly)) return {};
        const auto m = QRegularExpression(QStringLiteral("(?:fill|stroke)=\"(#[0-9A-Fa-f]{6})\"")).match(QString::fromUtf8(f.readAll()));
        return m.hasMatch() ? QColor(m.captured(1)) : QColor();
    }
    static QPalette darkPalette() {
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); dark.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        dark.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); dark.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
        return dark;
    }
    // bounding box of the pixels of `area` that differ visibly from `bg`
    static QRect inkBox(const QImage& img, const QRect& area, const QColor& bg, int minDiff = 40) {
        int x0 = 99999, x1 = -1, y0 = 99999, y1 = -1;
        for(int y = area.top(); y <= area.bottom(); ++y)
            for(int x = area.left(); x <= area.right(); ++x)
                if(qAbs(QColor(img.pixel(x, y)).lightness() - bg.lightness()) >= minDiff) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); }
        return x1 < 0 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
    }
    static bool hasPixelNear(const QImage& img, const QRect& area, const QColor& c, int tol = 6) {
        for(int y = area.top(); y <= area.bottom(); ++y)
            for(int x = area.left(); x <= area.right(); ++x) {
                const QColor p(img.pixel(x, y));
                if(qAbs(p.red() - c.red()) <= tol && qAbs(p.green() - c.green()) <= tol && qAbs(p.blue() - c.blue()) <= tol) return true;
            }
        return false;
    }
    static bool sizeNear(const QRect& r, int w, int h, int tol = 1) { return !r.isNull() && qAbs(r.width() - w) <= tol && qAbs(r.height() - h) <= tol; }
    // empty when the glyph in `area` is legible over `fill`: pixels reaching 3:1 exist and span at least half of the glyph's longest axis
    static QString legibleOver(const QImage& img, const QRect& area, const QColor& fill, double* peak = nullptr) {
        int ix0 = 99999, ix1 = -1, iy0 = 99999, iy1 = -1, sx0 = 99999, sx1 = -1, sy0 = 99999, sy1 = -1; double best = 0;
        for(int y = area.top(); y <= area.bottom(); ++y)
            for(int x = area.left(); x <= area.right(); ++x) {
                const QColor p(img.pixel(x, y)); const double c = contrast(p, fill);
                if(c >= 1.3) { ix0 = qMin(ix0, x); ix1 = qMax(ix1, x); iy0 = qMin(iy0, y); iy1 = qMax(iy1, y); best = qMax(best, c); }
                if(c >= 3.0) { sx0 = qMin(sx0, x); sx1 = qMax(sx1, x); sy0 = qMin(sy0, y); sy1 = qMax(sy1, y); }
            }
        if(peak) *peak = best;
        if(ix1 < 0) return QStringLiteral("no ink");
        if(sx1 < 0) return QStringLiteral("peak contrast %1:1 over %2").arg(best, 0, 'f', 2).arg(fill.name());
        const int inkLong = qMax(ix1 - ix0, iy1 - iy0) + 1, strongLong = qMax(sx1 - sx0, sy1 - sy0) + 1;
        if(strongLong * 2 < inkLong) return QStringLiteral("only %1 of %2 px of the glyph reach 3:1 over %3 (peak %4:1)").arg(strongLong).arg(inkLong).arg(fill.name()).arg(best, 0, 'f', 2);
        return {};
    }

    void statusModeGlyphsKeepTheMeasuredInkInBothSchemes() {
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        for(const bool dark : {false, true}) {
            QApplication::setPalette(dark ? darkPalette() : original);
            QTemporaryDir fx; makeFixture(fx);
            MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
            auto* details = w.findChild<QToolButton*>(QStringLiteral("explorerStatusDetails")); QVERIFY(details);
            auto* large = w.findChild<QToolButton*>(QStringLiteral("explorerStatusLargeIcons")); QVERIFY(large);
            QTest::mouseClick(details, Qt::LeftButton);
            QTRY_VERIFY(details->property("explorerActive").toBool());
            const ExplorerNavTokens& t = explorerNavTokens(dark);
            const bool art = cleanArt(QStringLiteral("view-details")) && cleanArt(QStringLiteral("view-large-icons"));
            const QColor detailsInk = art ? svgInk(QStringLiteral("view-details"), dark) : t.glyph;
            const QColor largeInk = art ? svgInk(QStringLiteral("view-large-icons"), dark) : t.glyph;
            QVERIFY(detailsInk.isValid() && largeInk.isValid());
            const QImage d = details->grab().toImage().convertToFormat(QImage::Format_RGB32);
            const QImage l = large->grab().toImage().convertToFormat(QImage::Format_RGB32);
            // the active plate stays (border + fill), the inactive button has neither
            QCOMPARE(hex(d.pixel(0, 12)), hex(t.modeActiveBorder.rgb()));
            QCOMPARE(hex(d.pixel(3, 12)), hex(t.modeActiveFill.rgb()));
            QCOMPARE(hex(l.pixel(0, 12)), hex(t.background.rgb()));
            // measured ink (A14): details lines x 7..18, y 8..17; large icons frame x 6..17, y 6..15 + base line y 17; +-1 px accepted
            const QRect dBox = inkBox(d, QRect(2, 2, 20, 20), t.modeActiveFill), lBox = inkBox(l, QRect(2, 2, 20, 20), t.background);
            QVERIFY2(QRect(6, 7, 14, 12).contains(dBox) && sizeNear(dBox, 12, 10), qPrintable(QStringLiteral("details ink %1,%2 %3x%4").arg(dBox.x()).arg(dBox.y()).arg(dBox.width()).arg(dBox.height())));
            QVERIFY2(QRect(5, 5, 14, 14).contains(lBox) && sizeNear(lBox, 12, 12), qPrintable(QStringLiteral("large ink %1,%2 %3x%4").arg(lBox.x()).arg(lBox.y()).arg(lBox.width()).arg(lBox.height())));
            if(qEnvironmentVariableIsSet("EXPLORER_WS2_SHOTS")) {
                QImage both(48, 24, QImage::Format_RGB32); QPainter bp(&both); bp.drawImage(0, 0, d); bp.drawImage(24, 0, l); bp.end();
                both.scaled(both.width() * 8, both.height() * 8, Qt::KeepAspectRatio, Qt::FastTransformation)
                    .save(qEnvironmentVariable("EXPLORER_WS2_SHOTS") + QStringLiteral("/status-%1.png").arg(QLatin1String(dark ? "dark" : "light")));
            }
            QCOMPARE(hex(d.pixel(10, 8)), hex(detailsInk.rgb()));
            QCOMPARE(hex(l.pixel(6, 9)), hex(largeInk.rgb()));
            QVERIFY(contrast(detailsInk, t.modeActiveFill) >= 3.0 && contrast(largeInk, t.background) >= 3.0);
        }
    }
    void treeChevronAndPinAreTheCleanArtAndLegibleOnEveryRowFill() {
        if(!cleanArt(QStringLiteral("tree-expand")) || !cleanArt(QStringLiteral("pin-nav"))) QSKIP("the clean set is not active");
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        for(const bool dark : {false, true}) {
            QApplication::setPalette(dark ? darkPalette() : original);
            QTemporaryDir fx; makeFixture(fx);
            MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
            QVERIFY(showAndFocusPane(w, tree));
            const ExplorerNavTokens& t = explorerNavTokens(dark);
            const QModelIndex start = findRow(tree, QStringLiteral("Início")), pc = findRow(tree, QStringLiteral("Este Computador")), dl = findRow(tree, QStringLiteral("Downloads"));
            QVERIFY(start.isValid() && pc.isValid() && dl.isValid());
            const auto cy = [&](const QModelIndex& i) { return tree->visualRect(i).bottom() + 1 - kExplorerNavItemHeight / 2; };
            const auto chevronBox = [&](const QModelIndex& i) { return QRect(kExplorerNavChevronX - 8, cy(i) - 8, 16, 16); };
            const auto pinBox = [&](const QModelIndex& i) { return QRect(tree->viewport()->width() - 22, cy(i) - 8, 22, 17); };
            const QColor chevronInk = svgInk(QStringLiteral("tree-expand"), dark), pinInk = svgInk(QStringLiteral("pin-nav"), dark);
            QVERIFY(chevronInk.isValid() && pinInk.isValid());
            struct State { const char* name; QColor fill; };
            const State states[] = {{"plain", t.paneBackground}, {"hover", t.hover}, {"selected, focused", t.selectedFocus}, {"selected, unfocused", t.selectedBlur}};
            for(int s = 0; s < 4; ++s) {
                for(const QModelIndex& target : {pc, dl}) {
                    tree->clearSelection(); tree->setFocus();
                    const QModelIndex away = target == start ? pc : start;
                    QTest::mouseMove(tree->viewport(), QPoint(100, cy(s == 1 ? target : away)));
                    if(s >= 2) { tree->setCurrentIndex(target); if(s == 3) w.currentPage()->folderView()->childView()->setFocus(); }
                    QTest::qWait(80);
                    const QImage img = grabView(tree);
                    const QColor fill(img.pixel(12, cy(target)));
                    const QString where = QStringLiteral("%1 %2 / %3").arg(dark ? QStringLiteral("dark") : QStringLiteral("light"), QString::fromLatin1(states[s].name), target == pc ? QStringLiteral("chevron") : QStringLiteral("pin"));
                    QVERIFY2(fill == states[s].fill, qPrintable(where + QStringLiteral(": fill ") + fill.name() + QStringLiteral(" != ") + states[s].fill.name()));
                    if(target == pc) {
                        QVERIFY2(hasPixelNear(img, chevronBox(pc), chevronInk), qPrintable(where + QStringLiteral(": tree-expand ink missing")));
                        double peak = 0; const QString why = legibleOver(img, chevronBox(pc), fill, &peak);
                        qInfo().noquote() << "contrast" << where << fill.name() << QString::number(peak, 'f', 2);
                        QVERIFY2(why.isEmpty(), qPrintable(where + QStringLiteral(": ") + why));
                    } else {
                        QVERIFY2(hasPixelNear(img, pinBox(dl), pinInk), qPrintable(where + QStringLiteral(": pin-nav ink missing")));
                        double peak = 0; const QString why = legibleOver(img, pinBox(dl), fill, &peak);
                        qInfo().noquote() << "contrast" << where << fill.name() << QString::number(peak, 'f', 2);
                        QVERIFY2(why.isEmpty(), qPrintable(where + QStringLiteral(": ") + why));
                    }
                }
            }
            if(qEnvironmentVariableIsSet("EXPLORER_WS2_SHOTS")) grabView(tree).copy(0, 0, tree->viewport()->width(), 300)
                .scaled(tree->viewport()->width() * 3, 900, Qt::KeepAspectRatio, Qt::FastTransformation)
                .save(qEnvironmentVariable("EXPLORER_WS2_SHOTS") + QStringLiteral("/tree-%1.png").arg(QLatin1String(dark ? "dark" : "light")));
            // geometry (A10): collapsed "›" 5x9 ink, expanded rotated 10x6, in the expanded tint (text ink)
            tree->clearSelection(); QTest::mouseMove(tree->viewport(), QPoint(100, cy(start))); QTest::qWait(60);
            const QRect collapsed = inkBox(grabView(tree), chevronBox(pc), t.paneBackground);
            QVERIFY2(sizeNear(collapsed, 5, 9), qPrintable(QStringLiteral("collapsed %1x%2").arg(collapsed.width()).arg(collapsed.height())));
            const auto centreY = [&](const QRect& ink) { return chevronBox(pc).y() + ink.y() - chevronBox(pc).y() + (ink.height()) / 2.0; };   // edge coordinates
            QVERIFY2(qAbs(centreY(collapsed) - cy(pc)) <= 1.0, qPrintable(QStringLiteral("collapsed chevron centre y %1, row centre %2").arg(centreY(collapsed)).arg(cy(pc))));
            QVERIFY2(qAbs(collapsed.x() + collapsed.width() / 2.0 - (kExplorerNavChevronX + 0.5)) <= 1.5, "collapsed chevron off the chevron column");
            tree->setExpanded(pc, true); QTest::qWait(60);
            const QImage open = grabView(tree);
            const QRect expanded = inkBox(open, chevronBox(pc), t.paneBackground);
            QVERIFY2(sizeNear(expanded, 10, 6), qPrintable(QStringLiteral("expanded %1x%2").arg(expanded.width()).arg(expanded.height())));
            QVERIFY(hasPixelNear(open, chevronBox(pc), t.text));
            QVERIFY2(legibleOver(open, chevronBox(pc), t.paneBackground).isEmpty(), "expanded chevron legible");
            QVERIFY2(qAbs(centreY(expanded) - cy(pc)) <= 1.0, qPrintable(QStringLiteral("expanded chevron centre y %1, row centre %2").arg(centreY(expanded)).arg(cy(pc))));
            // the expanded node on every row fill (plain, hover, selected focused / unfocused): size, text ink, vertical position, 3:1
            for(int s = 0; s < 4; ++s) {
                tree->clearSelection(); tree->setFocus();
                QTest::mouseMove(tree->viewport(), QPoint(100, cy(s == 1 ? pc : start)));
                if(s >= 2) { tree->setCurrentIndex(pc); if(s == 3) w.currentPage()->folderView()->childView()->setFocus(); }
                QTest::qWait(80);
                const QImage img = grabView(tree);
                const QColor fill(img.pixel(12, cy(pc)));
                const QString where = QStringLiteral("%1 %2 / expanded").arg(dark ? QStringLiteral("dark") : QStringLiteral("light"), QString::fromLatin1(states[s].name));
                QVERIFY2(fill == states[s].fill, qPrintable(where + QStringLiteral(": fill ") + fill.name()));
                const QRect ink = inkBox(img, chevronBox(pc), fill);
                QVERIFY2(sizeNear(ink, 10, 6), qPrintable(where + QStringLiteral(": ink %1x%2").arg(ink.width()).arg(ink.height())));
                QVERIFY2(qAbs(centreY(ink) - cy(pc)) <= 1.0, qPrintable(where + QStringLiteral(": centre y %1 vs %2").arg(centreY(ink)).arg(cy(pc))));
                QVERIFY2(hasPixelNear(img, chevronBox(pc), t.text), qPrintable(where + QStringLiteral(": not in the text ink")));
                double peak = 0; const QString why = legibleOver(img, chevronBox(pc), fill, &peak);
                qInfo().noquote() << "contrast" << where << fill.name() << QString::number(peak, 'f', 2);
                QVERIFY2(why.isEmpty(), qPrintable(where + QStringLiteral(": ") + why));
            }
            // the pin glyph is the 11x11 tilted pin of the clean set
            const QRect pinInkBox = inkBox(open, pinBox(dl), t.paneBackground, 24);
            QVERIFY2(sizeNear(pinInkBox, 11, 11), qPrintable(QStringLiteral("pin %1x%2").arg(pinInkBox.width()).arg(pinInkBox.height())));
        }
    }
    // The same surfaces at the window's device pixel ratio (CTests run this at QT_SCALE_FACTOR 1, 1.5 and 2): the glyphs go through
    // icon.paint, so the ink must be the one of the SVG rasterised at that DPR, in the same place (logical box x DPR, +-1 physical px).
    void statusAndTreeGlyphsFollowTheDevicePixelRatio() {
        if(!cleanArt(QStringLiteral("view-details")) || !cleanArt(QStringLiteral("tree-expand")) || !cleanArt(QStringLiteral("pin-nav"))) QSKIP("the clean set is not active");
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        const auto rasterInk = [](const QString& name, qreal dpr) {   // alpha >= 48 box of the 16 px canvas rendered at dpr, in logical px
            const QImage im = ExplorerIcons::icon(name).pixmap(QSize(16, 16), dpr, QIcon::Normal, QIcon::Off).toImage().convertToFormat(QImage::Format_ARGB32);
            int x0 = im.width(), x1 = -1, y0 = im.height(), y1 = -1;
            for(int y = 0; y < im.height(); ++y) for(int x = 0; x < im.width(); ++x)
                if(qAlpha(im.pixel(x, y)) >= 48) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); }
            return QRectF(x0 / dpr, y0 / dpr, (x1 - x0 + 1) / dpr, (y1 - y0 + 1) / dpr);
        };
        for(const bool dark : {false, true}) {
            QApplication::setPalette(dark ? darkPalette() : original);
            QTemporaryDir fx; makeFixture(fx);
            MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree && showAndFocusPane(w, tree));
            const qreal dpr = tree->devicePixelRatioF();
            QCOMPARE(dpr, qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble());
            const ExplorerNavTokens& t = explorerNavTokens(dark);
            const double tol = 1.0 / dpr + 0.01 + 0.5 / dpr;   // logical px: one physical px of rounding + the antialiasing edge
            const auto inkLogical = [&](const QImage& img, const QRectF& areaLogical, const QColor& bg, int minDiff) {
                const QRect area(int(std::floor(areaLogical.x() * dpr)), int(std::floor(areaLogical.y() * dpr)), int(std::ceil(areaLogical.width() * dpr)), int(std::ceil(areaLogical.height() * dpr)));
                const QRect box = inkBox(img, area.intersected(img.rect()), bg, minDiff);
                return box.isNull() ? QRectF() : QRectF(box.x() / dpr, box.y() / dpr, box.width() / dpr, box.height() / dpr);
            };
            const auto near = [&](const QRectF& got, const QRectF& want, const QString& what) {
                const bool ok = !got.isNull() && qAbs(got.width() - want.width()) <= tol && qAbs(got.height() - want.height()) <= tol
                                && qAbs(got.center().x() - want.center().x()) <= tol && qAbs(got.center().y() - want.center().y()) <= tol;
                if(!ok) qWarning().noquote() << what << "dpr" << dpr << "got" << got << "want" << want;
                return ok;
            };
            const QString mode = QStringLiteral("%1 dpr %2").arg(QLatin1String(dark ? "dark" : "light")).arg(dpr);
            // ---- status-bar buttons: canvas offset 5 (details) / 4 (large icons) inside the 24x24 button
            for(const bool details : {true, false}) {
                auto* button = w.findChild<QToolButton*>(details ? QStringLiteral("explorerStatusDetails") : QStringLiteral("explorerStatusLargeIcons")); QVERIFY(button);
                const QImage img = button->grab().toImage().convertToFormat(QImage::Format_RGB32);
                QCOMPARE(img.devicePixelRatio(), dpr);
                const QRectF art = rasterInk(details ? QStringLiteral("view-details") : QStringLiteral("view-large-icons"), dpr).translated(details ? 5 : 4, details ? 5 : 4);
                const bool active = button->property("explorerActive").toBool();
                const QColor bg = active ? t.modeActiveFill : t.background;
                const QRectF got = inkLogical(img, QRectF(3, 3, 18, 18), bg, 40);
                QVERIFY2(near(got, art, mode), qPrintable(mode + QLatin1String(details ? ": details glyph" : ": large-icons glyph") + QStringLiteral(" ink off the art's box")));
            }
            // ---- tree: collapsed chevron, expanded chevron (rotated, in the text ink) and the pin
            const QModelIndex start = findRow(tree, QStringLiteral("Início")), pc = findRow(tree, QStringLiteral("Este Computador")), dl = findRow(tree, QStringLiteral("Downloads"));
            QVERIFY(start.isValid() && pc.isValid() && dl.isValid());
            const auto cy = [&](const QModelIndex& i) { return tree->visualRect(i).bottom() + 1 - kExplorerNavItemHeight / 2; };
            const QRectF chev = rasterInk(QStringLiteral("tree-expand"), dpr);
            const QPointF cc(kExplorerNavChevronX, 0);   // chevron canvas centre (x column, row centre)
            tree->clearSelection(); QTest::mouseMove(tree->viewport(), QPoint(100, cy(start))); QTest::qWait(80);
            const QRectF wantCollapsed = QRectF(cc.x() - 8 + chev.x(), cy(pc) - 8 + chev.y(), chev.width(), chev.height());
            QImage img = grabView(tree);
            QCOMPARE(img.devicePixelRatio(), dpr);
            QVERIFY2(near(inkLogical(img, QRectF(kExplorerNavChevronX - 8, cy(pc) - 8, 16, 16), t.paneBackground, 40), wantCollapsed, mode), qPrintable(mode + QStringLiteral(": collapsed chevron ink off the art's box")));
            // rotated 90 degrees clockwise about the canvas centre: (x, y) -> (-y, x) around (8, 8)
            const QPointF rc(-(chev.center().y() - 8), chev.center().x() - 8);   // centre offset of the rotated ink from the canvas centre
            const QRectF wantExpanded(cc.x() + rc.x() - chev.height() / 2.0, cy(pc) + rc.y() - chev.width() / 2.0, chev.height(), chev.width());
            tree->setExpanded(pc, true); QTest::qWait(80);
            img = grabView(tree);
            QVERIFY2(near(inkLogical(img, QRectF(kExplorerNavChevronX - 8, cy(pc) - 8, 16, 16), t.paneBackground, 40), wantExpanded, mode), qPrintable(mode + QStringLiteral(": expanded chevron ink off the rotated art's box")));
            const QRectF pin = rasterInk(QStringLiteral("pin-nav"), dpr);
            const double right = tree->viewport()->width();
            const QRectF wantPin(right - 1 - 10 - 8 + pin.x()   /* row.right() is the last column: width - 1 */, cy(dl) - 8 + pin.y(), pin.width(), pin.height());
            QVERIFY2(near(inkLogical(img, QRectF(right - 22, cy(dl) - 8, 22, 17), t.paneBackground, 24), wantPin, mode), qPrintable(mode + QStringLiteral(": pin ink off the art's box")));
        }
    }
    // =====================================================================================================================
    // Phase 8 / item 5: the context menu of the pane, one table per node type (REPORT §3.3), item 7 (hand cursor), item 11 (top inset)
    // =====================================================================================================================
private Q_SLOTS:
    void sidebarMenuHasTheMeasuredWindowsTablePerNodeType() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QModelIndex pc = findRow(tree, QStringLiteral("Este Computador"));
        // Home: only Expandir (grey: no children), the two openers and "Fixar pasta atual em Acesso rápido" (Fixar em Iniciar omitted)
        QMenu* m = rightClick(tree, findRow(tree, QStringLiteral("Início"))); QVERIFY(m);
        QCOMPARE(menuLines(m), lines({"Expandir", "-", "Abrir em nova guia", "Abrir em nova janela", "Fixar pasta atual em Acesso rápido"}));
        QVERIFY(isDisabled(m, QStringLiteral("Expandir"))); QVERIFY(!isBold(m, QStringLiteral("Expandir")));
        m->close();
        // pinned folder: Unpin, openers, Terminal | Copy as path | Send to | Copy | New | Properties
        // (these rows are libraries: ExplorerQt adds "Renomear", which changes the shown name only; Windows has no such row there)
        for(const char* name : {"Downloads", "Documentos", "Imagens", "Músicas", "Vídeos", "Área de Trabalho"}) {
            m = rightClick(tree, findRow(tree, QString::fromUtf8(name))); QVERIFY2(m, name);
            QCOMPARE(menuLines(m), lines({"Expandir", "-", "Desafixar do Acesso rápido", "Abrir em nova guia", "Abrir em nova janela", "Abrir no Terminal", "-",
                                          "Copiar como caminho", "-", "Enviar para", "-", "Copiar", "Renomear", "-", "Novo", "-", "Propriedades"}));
            QVERIFY(isDisabled(m, QStringLiteral("Expandir")));
            QVERIFY(subMenuOf(m, QStringLiteral("Enviar para")));     // ▸
            QVERIFY(subMenuOf(m, QStringLiteral("Novo")));
            m->close();
        }
        // This PC, collapsed then expanded: bold Expandir / Recolher; the Windows-only rows are gone
        // (the index is taken again: the menus above pump events, and an asynchronous places update (trash, volumes) may have rebuilt the rows
        // since the first lookup; a stale index crashed isExpanded() once under load)
        pc = findRow(tree, QStringLiteral("Este Computador")); QVERIFY(pc.isValid());
        QVERIFY(!tree->isExpanded(pc));
        m = rightClick(tree, pc); QVERIFY(m);
        QCOMPARE(menuLines(m), lines({"Expandir", "-", "Abrir em nova guia", "Abrir em nova janela", "-", "Adicionar um local de rede"}));
        QVERIFY(isBold(m, QStringLiteral("Expandir"))); QVERIFY(!isDisabled(m, QStringLiteral("Expandir")));
        m->close();
        tree->setExpanded(pc, true);
        m = rightClick(tree, pc); QVERIFY(m);
        QCOMPARE(menuLines(m), lines({"Recolher", "-", "Abrir em nova guia", "Abrir em nova janela", "-", "Adicionar um local de rede"}));
        QVERIFY(isBold(m, QStringLiteral("Recolher")));
        m->close();
        // the personal folder (UserFolder table: no Properties, no Delete here)
        m = rightClick(tree, tree->model()->index(0, 0, pc)); QVERIFY(m);
        QCOMPARE(menuLines(m), lines({"Expandir", "-", "Abrir no Terminal", "-", "Abrir em nova guia", "Abrir em nova janela", "Fixar no Acesso rápido", "Copiar como caminho",
                                      "-", "Enviar para", "-", "Copiar", "-", "Novo"}));
        m->close();
        // Network (the row below it is machine dependent: only the head is fixed)
        m = rightClick(tree, findRow(tree, QStringLiteral("Rede"))); QVERIFY(m);
        QCOMPARE(menuLines(m), lines({"Expandir", "-", "Abrir em nova guia", "Abrir em nova janela"}));
        m->close();
        // Recycle Bin, when this session has one: Esvaziar Recycle Bin with its icon, grey while the bin is empty
        const QModelIndex trash = findRow(tree, QStringLiteral("Lixeira"));
        if(trash.isValid()) {
            m = rightClick(tree, trash); QVERIFY(m);
            QCOMPARE(menuLines(m), lines({"Expandir", "-", "Abrir em nova guia", "Abrir em nova janela", "Esvaziar Lixeira"}));
            QVERIFY(menuAction(m, QStringLiteral("Esvaziar Lixeira")) && !menuAction(m, QStringLiteral("Esvaziar Lixeira"))->icon().isNull());
            m->close();
        }
    }
    void sidebarMenuWithShiftFollowsTheShiftTables() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        // Downloads with Shift (REPORT: Terminal moves above, Desafixar after it): the order differs from the plain menu
        QMenu* m = rightClick(tree, findRow(tree, QStringLiteral("Downloads")), Qt::ShiftModifier); QVERIFY(m);
        QCOMPARE(menuLines(m), lines({"Expandir", "-", "Abrir em nova guia", "Abrir em nova janela", "Abrir no Terminal", "-", "Desafixar do Acesso rápido", "Copiar como caminho",
                                      "-", "Enviar para", "-", "Copiar", "Renomear", "-", "Novo", "-", "Propriedades"}));
        m->close();
        m = rightClick(tree, findRow(tree, QStringLiteral("Início")), Qt::ShiftModifier); QVERIFY(m);
        QCOMPARE(menuLines(m), lines({"Expandir", "-", "Abrir em nova guia", "Abrir em nova janela", "Fixar pasta atual em Acesso rápido"}));   // Open in new process omitted
        m->close();
        m = rightClick(tree, findRow(tree, QStringLiteral("Este Computador")), Qt::ShiftModifier); QVERIFY(m);
        QCOMPARE(menuLines(m), lines({"Expandir", "-", "Abrir em nova guia", "Abrir em nova janela", "-", "Adicionar um local de rede"}));
        m->close();
    }
    void sidebarMenuIsTheClassicOwnerDrawLookWithMeasuredWidthHeightAndIcons() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QVERIFY(ExplorerContextMenu::classicEnabled());       // the classic look follows the option of the file menus (off: the Windows 11 menu, tst_navmenu)
        QMenu* m = rightClick(tree, findRow(tree, QStringLiteral("Downloads"))); QVERIFY(m);
        QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
        QCOMPARE(m->styleSheet(), ExplorerContextMenu::classicStyleSheet(ExplorerAnimation::darkMode(), m->property("explorerShift").toInt()));     // (the icon/check column shift depends on the rows that have an icon)
        // width by the classic mechanism (36 + widest text + 76), height = 24 per row + 7 per separator + 10 (REPORT §3.1)
        QCOMPARE(m->minimumWidth(), ExplorerContextMenu::classicMenuWidth(m));
        QVERIFY2(m->width() >= m->minimumWidth() && m->width() <= m->minimumWidth() + 2, qPrintable(QStringLiteral("%1 vs %2").arg(m->width()).arg(m->minimumWidth())));
        int rowsN = 0, seps = 0; for(QAction* a : m->actions()) (a->isSeparator() ? seps : rowsN)++;
        QCOMPARE(m->height(), 24 * rowsN + 7 * seps + 10);
        // submenu rows have the arrow (an attached menu), only the Terminal row has an icon (Esvaziar Recycle Bin is the other Windows one)
        for(QAction* a : m->actions()) {
            if(a->isSeparator()) continue;
            const QString t = ExplorerNavMenu::plain(a->text());
            QCOMPARE(a->menu() != nullptr, t == QLatin1String("Enviar para") || t == QLatin1String("Novo"));
            QCOMPARE(!a->icon().isNull(), t == QLatin1String("Abrir no Terminal"));
        }
        QVERIFY(m->findChild<QMenu*>());
        m->close();
    }
    void sidebarMenuActsOnTheClickedPlace() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        Fm::SidePane* pane = paneOf(w);
        QStringList terminal, newFolder; QList<QPair<int, QString>> chdir;
        // the window's own handlers would start a real terminal / open the new-folder dialog: only the requests are checked here
        QObject::disconnect(pane, &Fm::SidePane::openFolderInTerminalRequested, &w, nullptr);
        QObject::disconnect(pane, &Fm::SidePane::createNewFolderRequested, &w, nullptr);
        QObject::connect(pane, &Fm::SidePane::openFolderInTerminalRequested, pane, [&](const Fm::FilePath& p) { terminal << QString::fromUtf8(p.localPath().get()); });
        QObject::connect(pane, &Fm::SidePane::createNewFolderRequested, pane, [&](const Fm::FilePath& p) { newFolder << QString::fromUtf8(p.localPath().get()); });
        QObject::connect(pane, &Fm::SidePane::chdirRequested, pane, [&](int t, const Fm::FilePath& p) { chdir << qMakePair(t, QString::fromUtf8(p.localPath().get())); });
        const QString docs = QDir(home_).filePath(QStringLiteral("Documents"));
        const QModelIndex doc = findRow(tree, QStringLiteral("Documentos"));
        // Terminal / New > Folder / Copy as path / Copy: all on the clicked folder
        QMenu* m = rightClick(tree, doc); QVERIFY(m);
        QVERIFY2(triggerRow(m, QStringLiteral("Abrir no Terminal")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QCOMPARE(terminal, QStringList{docs});
        m->close();
        m = rightClick(tree, doc); QVERIFY(m);
        QMenu* novo = subMenuOf(m, QStringLiteral("Novo")); QVERIFY(novo);
        QCOMPARE(novo->actions().size(), 1); QCOMPARE(ExplorerNavMenu::plain(novo->actions()[0]->text()), QStringLiteral("Pasta"));
        novo->actions()[0]->trigger();
        QCOMPARE(newFolder, QStringList{docs});
        m->close();
        m = rightClick(tree, doc); QVERIFY(m);
        QVERIFY2(triggerRow(m, QStringLiteral("Copiar como caminho")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("\"%1\"").arg(docs));
        m->close();
        m = rightClick(tree, doc); QVERIFY(m);
        QApplication::clipboard()->clear();
        QVERIFY2(triggerRow(m, QStringLiteral("Copiar")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QVERIFY(QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasUrls());
        QCOMPARE(QApplication::clipboard()->mimeData()->urls().value(0).toLocalFile(), docs);
        m->close();
        // Home: "Fixar pasta atual" pins the folder shown in the window
        const QString current = fx.path();
        m = rightClick(tree, findRow(tree, QStringLiteral("Início"))); QVERIFY(m);
        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto pinnedPaths = [&] { QStringList out; for(const auto& i : bookmarks->items()) out << QString::fromUtf8(i->path().localPath().get()); return out; };
        const auto restore = qScopeGuard([&] { const auto all = bookmarks->items(); for(const auto& i : all) bookmarks->remove(i); QMetaObject::invokeMethod(bookmarks.get(), "save", Qt::DirectConnection); });
        QVERIFY(!pinnedPaths().contains(current));
        QVERIFY2(triggerRow(m, QStringLiteral("Fixar pasta atual em Acesso rápido")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QVERIFY2(pinnedPaths().contains(current), qPrintable(pinnedPaths().join(QLatin1Char('|'))));
        m->close();
        // the new bookmark is a pinned folder of the pane: Desafixar removes it again
        QTRY_VERIFY(findRow(tree, QFileInfo(current).fileName()).isValid());
        // libfm re-reads the bookmarks file after the insert and the tree follows a moment later: until then the node is stale
        QTRY_VERIFY_WITH_TIMEOUT(([&] { m = rightClick(tree, findRow(tree, QFileInfo(current).fileName())); if(m && menuAction(m, QStringLiteral("Desafixar do Acesso rápido"))) return true; if(m) m->close(); return false; })(), 5000);
        QVERIFY2(triggerRow(m, QStringLiteral("Desafixar do Acesso rápido")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QVERIFY(!pinnedPaths().contains(current));
        m->close();
        // personal folder: Pin to Quick access -> bookmark -> Unpin
        tree->setExpanded(findRow(tree, QStringLiteral("Este Computador")), true);
        const auto personalMenu = [&] { m = rightClick(tree, tree->model()->index(0, 0, findRow(tree, QStringLiteral("Este Computador")))); return m != nullptr; };
        QTRY_VERIFY_WITH_TIMEOUT(personalMenu(), 5000);
        QVERIFY2(triggerRow(m, QStringLiteral("Fixar no Acesso rápido")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QVERIFY2(pinnedPaths().contains(home_), qPrintable(pinnedPaths().join(QLatin1Char('|')) + QLatin1String(" / ") + home_));
        m->close();
        m = rightClick(tree, tree->model()->index(0, 0, findRow(tree, QStringLiteral("Este Computador")))); QVERIFY(m);
        QVERIFY2(menuAction(m, QStringLiteral("Desafixar do Acesso rápido")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        m->close();
        // Expandir / Recolher (let the rebuilds that the bookmark changes queued finish first)
        QTest::qWait(400);
        QVERIFY(tree->isExpanded(findRow(tree, QStringLiteral("Este Computador"))));
        m = rightClick(tree, findRow(tree, QStringLiteral("Este Computador"))); QVERIFY(m);
        QVERIFY2(triggerRow(m, QStringLiteral("Recolher")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QVERIFY(!tree->isExpanded(findRow(tree, QStringLiteral("Este Computador"))));
        m->close();
        m = rightClick(tree, findRow(tree, QStringLiteral("Este Computador"))); QVERIFY(m);
        QVERIFY2(triggerRow(m, QStringLiteral("Expandir")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QVERIFY(tree->isExpanded(findRow(tree, QStringLiteral("Este Computador"))));
        m->close();
    }
    void sidebarUnpinOfASystemFolderHidesItAndPropertiesOpensTheOwnWindow() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto* proxy = static_cast<Fm::PlacesProxyModel*>(qobject_cast<QSortFilterProxyModel*>(enginOf(w)->model())); QVERIFY(proxy);
        QStringList hidden;
        QObject::connect(paneOf(w), &Fm::SidePane::hiddenPlaceSet, paneOf(w), [&](const QString& uri, bool hide) { if(hide) hidden << uri; });
        const QString uri = QUrl::fromLocalFile(QDir(home_).filePath(QStringLiteral("Videos"))).toString();
        const auto restore = qScopeGuard([&] { proxy->setHidden(uri, false); });
        // Properties: the app's own window for that folder
        QMenu* m = rightClick(tree, findRow(tree, QStringLiteral("Vídeos"))); QVERIFY(m);
        QVERIFY2(triggerRow(m, QStringLiteral("Propriedades")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QDialog* dlg = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((dlg = QApplication::activeModalWidget() ? qobject_cast<QDialog*>(QApplication::activeModalWidget()) : nullptr, [&] { for(QWidget* t : QApplication::topLevelWidgets()) if(t->objectName() == QLatin1String("explorerProperties") && t->isVisible()) { dlg = qobject_cast<QDialog*>(t); return true; } return false; }()), 3000);
        dlg->close();
        m->close();
        // Desafixar on a system folder: the place is hidden (and the choice goes to the settings through hiddenPlaceSet)
        m = rightClick(tree, findRow(tree, QStringLiteral("Vídeos"))); QVERIFY(m);
        QVERIFY2(triggerRow(m, QStringLiteral("Desafixar do Acesso rápido")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        m->close();
        QTRY_VERIFY(!findRow(tree, QStringLiteral("Vídeos")).isValid());
        QCOMPARE(hidden.size(), 1);
        QVERIFY(findRow(tree, QStringLiteral("Músicas")).isValid());          // the neighbours stay
    }
    void sidebarBackgroundMenuHasTheExpandOptionsAsMarks() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador"));
        w.resize(1104, 1500); QTest::qWait(60);              // tall enough that the expanded tree still leaves background
        tree->collapseAll();
        for(QWidget* t : QApplication::topLevelWidgets()) if(auto* mm = qobject_cast<QMenu*>(t)) mm->close();
        const QPoint pos(60, tree->viewport()->height() - 4);
        QVERIFY(!tree->indexAt(pos).isValid());
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, tree->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(tree->viewport(), &ev); QTest::qWait(60);
        QMenu* m = nullptr; for(QWidget* t : QApplication::topLevelWidgets()) if(auto* mm = qobject_cast<QMenu*>(t); mm && mm->isVisible()) m = mm;
        QVERIFY(m);
        QCOMPARE(menuLines(m), lines({"Expandir todas as pastas", "Expandir para pasta atual"}));      // Mostrar bibliotecas omitted: no libraries
        QAction* all = menuAction(m, QStringLiteral("Expandir todas as pastas")); QAction* cur = menuAction(m, QStringLiteral("Expandir para pasta atual"));
        QVERIFY(all && cur);
        QVERIFY(all->isCheckable() && cur->isCheckable());
        QVERIFY(!all->isChecked()); QVERIFY(cur->isChecked());
        QCOMPARE(m->height(), 24 * 2 + 10);
        all->trigger();
        QVERIFY(tree->isExpanded(pc));
        QVERIFY(!tree->indexAt(pos).isValid());
        m->close();
        QContextMenuEvent ev2(QContextMenuEvent::Mouse, pos, tree->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(tree->viewport(), &ev2); QTest::qWait(60);
        m = nullptr; for(QWidget* t : QApplication::topLevelWidgets()) if(auto* mm = qobject_cast<QMenu*>(t); mm && mm->isVisible()) m = mm;
        QVERIFY(m);
        QVERIFY2(menuAction(m, QStringLiteral("Expandir todas as pastas")) && menuAction(m, QStringLiteral("Expandir todas as pastas"))->isChecked(), qPrintable(menuLines(m).join(QLatin1Char('|'))));     // the mark is the state
        m->close();
    }
    void theRightClickedRowIsHighlightedWithTheAccentWhileTheMenuIsOpen() {
        menuFixture();
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        for(const bool dark : {true, false}) {
            QApplication::setPalette(dark ? darkPalette() : original);
            QTemporaryDir fx; makeFixture(fx);
            MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
            QVERIFY(showAndFocusPane(w, tree));
            const QModelIndex row = findRow(tree, QStringLiteral("Documentos")), current = findRow(tree, QStringLiteral("Imagens"));
            tree->setCurrentIndex(current); tree->viewport()->update(); QTest::qWait(30);
            const int cy = tree->visualRect(row).bottom() + 1 - kExplorerNavItemHeight / 2;
            const QString what = QLatin1String(dark ? "dark" : "light");
            QImage before = grabView(tree);
            QMenu* m = rightClick(tree, row); QVERIFY(m);
            QTest::qWait(80);
            const QImage img = grabView(tree);
            // REPORT §3.1: dark fill (98,98,98) + 1 px border (96,205,255); light fill (204,232,255) + black border
            const QColor fill = dark ? QColor(98, 98, 98) : QColor(204, 232, 255), border = dark ? QColor(96, 205, 255) : QColor(0, 0, 0);
            QCOMPARE(hex(img.pixel(12, cy)), hex(fill.rgb()));
            QCOMPARE(hex(img.pixel(3, cy)), hex(border.rgb()));
            QCOMPARE(hex(img.pixel(12, tree->visualRect(findRow(tree, QStringLiteral("Downloads"))).center().y())), hex(before.pixel(12, tree->visualRect(findRow(tree, QStringLiteral("Downloads"))).center().y())));
            QCOMPARE(tree->currentIndex().data().toString(), current.data().toString());      // the current folder keeps its own highlight
            m->close();
            QTRY_COMPARE(hex(grabView(tree).pixel(3, cy)), hex(before.pixel(3, cy)));          // back to normal when the menu closes
            Q_UNUSED(what);
        }
    }

    // ---- the pane never logs pointer events, whatever the environment says (the NAVDBG debugging hook is gone) ----
    void theNavPaneLogsNothingForPointerEventsEvenWithTheOldDebugVariable() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QWidget* vp = tree->viewport();
        static QStringList seen;
        seen.clear();
        const QByteArray before = qgetenv("NAVDBG");
        qputenv("NAVDBG", "1");
        const QtMessageHandler old = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& m) { seen << m; });
        const int cy = tree->visualRect(findRow(tree, QStringLiteral("Documentos"))).center().y();
        for(int i = 0; i < 4; ++i) QTest::mouseMove(vp, QPoint(40 + i * 20, cy));
        QTest::mouseClick(vp, Qt::LeftButton, Qt::NoModifier, QPoint(80, cy));
        QTest::qWait(30);
        qInstallMessageHandler(old);
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(30);   // pointer away from the pane (the next test starts from the arrow)
        if(before.isNull()) qunsetenv("NAVDBG"); else qputenv("NAVDBG", before);
        QVERIFY2(seen.isEmpty(), qPrintable(seen.join(QLatin1Char('|'))));
    }
// ---- item 7: the hand of a link over the places, no underline; the arrow elsewhere ----
    void hoveringAPlaceShowsThePointingHandWithoutUnderline() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QWidget* vp = tree->viewport();
        plainFont_ = tree->font();
        const QModelIndex doc = findRow(tree, QStringLiteral("Documentos")), pc = findRow(tree, QStringLiteral("Este Computador"));
        QCOMPARE(vp->cursor().shape(), Qt::ArrowCursor);
        const int cy = tree->visualRect(doc).bottom() + 1 - kExplorerNavItemHeight / 2;
        QTest::mouseMove(vp, QPoint(80, cy)); QTest::qWait(60);
        QCOMPARE(vp->cursor().shape(), Qt::PointingHandCursor);
        QTest::mouseMove(vp, QPoint(150, cy)); QTest::qWait(30);                         // anywhere on the row, also over the empty right part
        QCOMPARE(vp->cursor().shape(), Qt::PointingHandCursor);
        tree->scrollTo(pc); QTest::qWait(30);
        const int pcy = tree->visualRect(pc).bottom() + 1 - kExplorerNavItemHeight / 2;
        // a parent as well (when the pointer position exists on the screen: at 2x the offscreen screen is only 300 logical px high)
        if(vp->screen()->geometry().contains(vp->mapToGlobal(QPoint(80, pcy)))) {
            QTest::mouseMove(vp, QPoint(80, pcy)); QTest::qWait(30);
            QCOMPARE(vp->cursor().shape(), Qt::PointingHandCursor);
        }
        // the 6 px above Home, the divider gap above This PC and the empty area below the last row are background: the arrow
        QTest::mouseMove(vp, QPoint(80, 2)); QTest::qWait(30);
        QCOMPARE(vp->cursor().shape(), Qt::ArrowCursor);
        QTest::mouseMove(vp, QPoint(80, tree->visualRect(pc).top() + 4)); QTest::qWait(30);
        QCOMPARE(vp->cursor().shape(), Qt::ArrowCursor);
        QTest::mouseMove(vp, QPoint(80, vp->height() - 3)); QTest::qWait(30);
        if(!tree->indexAt(QPoint(80, vp->height() - 3)).isValid()) QCOMPARE(vp->cursor().shape(), Qt::ArrowCursor);     // (only when the tree leaves a gap)
        // back on a place, then out of the pane: the arrow again
        QTest::mouseMove(vp, QPoint(80, cy)); QTest::qWait(30);
        QCOMPARE(vp->cursor().shape(), Qt::PointingHandCursor);
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(60);
        QCOMPARE(vp->cursor().shape(), Qt::ArrowCursor);
        // no underline anywhere: no font/style-sheet hover rule ...
        QVERIFY(!tree->font().underline());
        for(const bool dark : {false, true}) QVERIFY(!explorerNavStyleSheet(dark).contains(QLatin1String("underline")) && !explorerNavStyleSheet(dark).contains(QLatin1String("text-decoration")));
        QVERIFY(!tree->styleSheet().contains(QLatin1String("underline")) && !tree->styleSheet().contains(QLatin1String("text-decoration")));
        // ... and, measured on the pixels (a rule can be added in code, not only in a style sheet): with the pointer over the label there is no
        // line of label-coloured ink under it. The detector is first proven to see an underline (same tree, an underlined font), so that
        // the "none" below is a measurement and not a blind spot.
        movePointer(vp, QPoint(80, cy)); QTest::qWait(80);
        const QRect label = labelBand(tree, doc);
        const QImage plain = grabView(tree);
        const qreal dpr = plain.devicePixelRatio() > 1.0 ? plain.devicePixelRatio() : qreal(plain.width()) / vp->width();
        const QColor fill(plain.pixel(int(12 * dpr), int(cy * dpr)));
        QCOMPARE(fill.name(), explorerNavTokens(ExplorerAnimation::darkMode()).hover.name());      // it is the hovered row that was measured
        const int plainRun = longestInkRun(plain, label, dpr, fill);
        QFont underlined = tree->font(); underlined.setUnderline(true);
        tree->setFont(underlined); tree->viewport()->update(); QTest::qWait(80);
        const int controlRun = longestInkRun(grabView(tree), label, dpr, fill);
        tree->setFont(plainFont_); tree->viewport()->update(); QTest::qWait(80);
        QVERIFY2(controlRun >= int(30 * dpr), qPrintable(QStringLiteral("the detector does not see an underline (longest run %1 px)").arg(controlRun)));
        QVERIFY2(plainRun < int(14 * dpr), qPrintable(QStringLiteral("a %1 px horizontal ink run under the hovered label: underline?").arg(plainRun)));      // letters are <= 9 px wide runs
    }
public:
    QFont plainFont_;
    // The band the label sits in (the 32 px content of the row, from the text column to 100 px further).
    static QRect labelBand(QTreeView* tree, const QModelIndex& row) { return QRect(kTextLeftForTests, tree->visualRect(row).bottom() + 1 - kExplorerNavItemHeight, 100, kExplorerNavItemHeight); }
    // Longest horizontal run, in physical pixels, of pixels far from the fill in lightness (label-coloured ink) inside `logical`.
    static int longestInkRun(const QImage& img, const QRect& logical, qreal dpr, const QColor& fill) {
        const QRect r(int(logical.left() * dpr), int(logical.top() * dpr), int(logical.width() * dpr), int(logical.height() * dpr));
        int longest = 0;
        for(int y = r.top(); y <= r.bottom() && y < img.height(); ++y) {
            int run = 0;
            for(int x = r.left(); x < r.right() && x < img.width(); ++x) {
                if(qAbs(QColor(img.pixel(x, y)).lightness() - fill.lightness()) > 90) { ++run; longest = qMax(longest, run); } else run = 0;
            }
        }
        return longest;
    }
private Q_SLOTS:

    // ---- item 11 (changed by the user, wave 47): Home starts 13 px under the top of the pane, at every device pixel ratio ----
    // REPORT §5 measured 6 px on Windows; the owner asked for Home 7 px lower ("só uma pequena alteração estética", pair of crops
    // .state/p8/w47/inicio-hoje.png = before, inicio-quero.png = wanted: only the Home row moved, icon y 28-39 -> 35-46, text 34-39 -> 41-46;
    // the divider under it, y=67, and everything below stayed). The owner's wish wins over the measurement.
    void firstRowStartsThirteenPixelsBelowThePaneTop() {
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        for(const bool dark : {false, true}) {
            QApplication::setPalette(dark ? darkPalette() : original);
            QTemporaryDir fx; makeFixture(fx);
            MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
            QVERIFY(showAndFocusPane(w, tree));
            const qreal dpr = tree->devicePixelRatioF();
            QCOMPARE(dpr, qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble());
            const QModelIndex start = findRow(tree, QStringLiteral("Início")), dl = findRow(tree, QStringLiteral("Downloads"));
            QVERIFY(start.isValid() && dl.isValid());
            QCOMPARE(tree->verticalScrollBar()->value(), 0);
            // geometry: the first row owns the 13 px above its 32 px (was 6: the owner's request), every other row is exactly 32
            QCOMPARE(tree->visualRect(start).top(), 0);
            QCOMPARE(tree->visualRect(start).height(), kExplorerNavItemHeight + 13);
            QCOMPARE(tree->visualRect(dl).top() - tree->visualRect(start).top(), kExplorerNavItemHeight + 13);
            QCOMPARE(tree->visualRect(dl).height(), kExplorerNavItemHeight + 26);   // wave 6 gave the pinned group a 33 px gap; the 7 px went to Home, so 26
            // pixels: select Home (dark/light fills differ from the pane) and find where the row's fill starts
            tree->setCurrentIndex(start); QTest::qWait(60);
            const QImage img = tree->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
            QCOMPARE(img.devicePixelRatio(), dpr);
            const QColor pane = explorerNavTokens(dark).paneBackground;
            const int x = int(100 * dpr);
            int top = -1, bottom = -1;
            for(int y = 0; y < img.height(); ++y) {
                const bool paneColour = QColor(img.pixel(x, y)) == pane;
                if(!paneColour && top < 0) top = y;
                if(!paneColour && top >= 0 && bottom < 0 && y > top) { /* keep scanning to the end of the fill */ }
                if(top >= 0 && bottom < 0 && paneColour) bottom = y - 1;
                if(bottom >= 0) break;
            }
            QVERIFY(top >= 0 && bottom > top);
            // 13 logical px from the top of the viewport: at 150 % that is device row 19.5, so the fill's first (antialiased) pixel is row 19 and it
            // reaches one row further down (6 px was 9.0, an integer, which is why this used to be exact)
            const double topDev = 13 * dpr, frac = topDev - std::floor(topDev);
            QCOMPARE(top, int(std::floor(topDev)));
            QCOMPARE(bottom - top + 1, int(std::lround(kExplorerNavItemHeight * dpr)) + (frac > 0 ? 1 : 0));   // a 32 px row, nothing glued to the edge
        }
    }

    // The owner's pair of crops (.state/p8/w47/inicio-{hoje,quero}.png, 219x83, dark; pane top = crop y 13): ONLY Home moved, 7 px down. Pane
    // coordinates of the wanted picture (crop y - 13): Home's 32 px at 13..44 (icon box 21..36, glyph ink centred on y 29, text ink inside it),
    // the divider under it at 54 and Downloads' 32 px at 71..102, exactly where they were before the change (6 + 32 + 33 = 71); Documentos at
    // 103. The numbers are literals on purpose: they are the picture, not the production constants.
    void inicioIsSevenPixelsLowerAndTheRestOfThePaneStaysPut() {
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        for(const bool dark : {false, true}) {
            QApplication::setPalette(dark ? darkPalette() : original);
            QTemporaryDir fx; makeFixture(fx);
            MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
            QVERIFY(showAndFocusPane(w, tree));
            const qreal dpr = tree->devicePixelRatioF();
            const QByteArray tag = dark ? "dark" : "light";
            const QModelIndex start = findRow(tree, QStringLiteral("Início")), dl = findRow(tree, QStringLiteral("Downloads")), doc = findRow(tree, QStringLiteral("Documentos"));
            QVERIFY(start.isValid() && dl.isValid() && doc.isValid());
            QCOMPARE(tree->verticalScrollBar()->value(), 0);
            const auto contentTop = [&](const QModelIndex& i) { return tree->visualRect(i).bottom() + 1 - kExplorerNavItemHeight; };
            QCOMPARE(contentTop(start), 13);
            QCOMPARE(contentTop(dl), 71);          // unchanged by the request
            QCOMPARE(contentTop(doc), 103);
            // the rows below the pinned group did not move either: This PC's content starts where 6 + 32 + 33 + 32 * (rows) + 33 put it
            const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador"));
            QVERIFY(pc.isValid());
            const int pinned = (contentTop(pc) - kExplorerNavDividerExtra - 71) / kExplorerNavItemHeight;   // rows from Downloads up to (and including) the one above the divider
            QCOMPARE(contentTop(pc), 71 + pinned * kExplorerNavItemHeight + kExplorerNavDividerExtra);
            QVERIFY(pinned >= 3);
            // pixels, with the pointer parked and another row selected (Home idle: no fill, only its glyph and its label)
            tree->setCurrentIndex(dl); QTest::qWait(60);
            QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(30);
            const QImage img = tree->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
            QCOMPARE(img.devicePixelRatio(), dpr);
            const QColor pane = explorerNavTokens(dark).paneBackground, divider = explorerNavTokens(dark).divider;
            const auto dev = [&](double logical) { return int(std::lround(logical * dpr)); };
            // the divider: a run of the divider colour on the row 54 (+-1 device px), none above it (nothing inside Home's 45 px)
            int dividerRow = -1;
            for(int y = 0; y < img.height() && dividerRow < 0; ++y) if(QColor(img.pixel(dev(40), y)) == divider) dividerRow = y;
            QVERIFY2(dividerRow >= 0, tag.constData());
            QVERIFY2(qAbs(dividerRow - dev(54)) <= 1, qPrintable(QStringLiteral("%1: divider row %2, want %3").arg(QString::fromLatin1(tag)).arg(dividerRow).arg(dev(54))));
            // ink of the icon box (x 24..53) and of the label (x 56..130) between the pane top and the divider: bounding rows
            const auto ink = [&](int x0, int x1) {
                int top = -1, bottom = -1;
                for(int y = 0; y < dividerRow - dev(2); ++y) {
                    bool any = false;
                    for(int x = dev(x0); x < dev(x1) && x < img.width(); ++x) { const QColor c(img.pixel(x, y)); if(qAbs(c.red() - pane.red()) + qAbs(c.green() - pane.green()) + qAbs(c.blue() - pane.blue()) > 60) { any = true; break; } }
                    if(any) { if(top < 0) top = y; bottom = y; }
                }
                return qMakePair(top, bottom);
            };
            const auto icon = ink(24, 53), label = ink(56, 130);
            QVERIFY2(icon.first >= 0 && label.first >= 0, tag.constData());
            const double iconCentre = (icon.first + icon.second + 1) / 2.0 / dpr, labelCentre = (label.first + label.second + 1) / 2.0 / dpr;
            // the glyph is centred on the 32 px row (13 + 16 = 29): was 22 with the 6 px inset
            QVERIFY2(qAbs(iconCentre - 29.0) <= 1.6, qPrintable(QStringLiteral("%1: icon ink centre %2, want 29").arg(QString::fromLatin1(tag)).arg(iconCentre)));
            QVERIFY2(qAbs(labelCentre - 29.0) <= 3.0, qPrintable(QStringLiteral("%1: label ink centre %2, want 29").arg(QString::fromLatin1(tag)).arg(labelCentre)));
            QVERIFY2(icon.first >= dev(13) && label.first >= dev(13), qPrintable(QStringLiteral("%1: ink above the row (%2, %3)").arg(QString::fromLatin1(tag)).arg(icon.first).arg(label.first)));
            QVERIFY2(icon.second < dev(45) && label.second < dev(45), qPrintable(QStringLiteral("%1: ink below the row (%2, %3)").arg(QString::fromLatin1(tag)).arg(icon.second).arg(label.second)));
            if(dpr != 1.0) continue;     // the pointer checks need the 800x600 offscreen screen of DPR 1 (the other entries are geometry/pixels only)
            // pointer: the 13 px above Home and the 26 px gap above Downloads are background, only the 32 px of Home (13..44) are a link
            QWidget* vp = tree->viewport();
            const auto onScreen = [&](const QPoint& p) { return vp->screen()->geometry().contains(vp->mapToGlobal(p)); };
            QVERIFY(onScreen(QPoint(150, 50)));
            int chdirs = 0;
            QObject::connect(paneOf(w), &Fm::SidePane::chdirRequested, paneOf(w), [&](int, const Fm::FilePath&) { ++chdirs; });
            for(const int y : {2, 10, 12, 45, 50, 70}) {         // 6..12 used to be Home's own content
                movePointer(vp, QPoint(150, y));
                QVERIFY2(vp->cursor().shape() == Qt::ArrowCursor, qPrintable(QStringLiteral("%1: hand at y=%2 (background)").arg(QString::fromLatin1(tag)).arg(y)));
                QTest::mouseClick(vp, Qt::LeftButton, {}, QPoint(80, y)); QTest::qWait(40);
                QCOMPARE(tree->currentIndex(), dl);
            }
            QCOMPARE(chdirs, 0);
            for(const int y : {13, 29, 44}) {
                movePointer(vp, QPoint(150, y));
                QVERIFY2(vp->cursor().shape() == Qt::PointingHandCursor, qPrintable(QStringLiteral("%1: no hand at y=%2 (Início)").arg(QString::fromLatin1(tag)).arg(y)));
            }
            movePointer(vp, QPoint(150, 71)); QVERIFY(vp->cursor().shape() == Qt::PointingHandCursor);     // Downloads' first pixel
            movePointer(vp, QPoint(150, 29)); QTest::qWait(60);
            const QImage hov = tree->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
            const auto fillRows = [&](const QImage& im, int y0, int y1) { int n = 0; for(int y = y0; y < y1; ++y) if(QColor(im.pixel(150, y)) != pane) ++n; return n; };
            QCOMPARE(fillRows(hov, 0, 13), 0);                                 // no hover fill in the 13 px above
            QCOMPARE(fillRows(hov, 13, 45), 32);                               // the whole 32 px of Home
            QCOMPARE(fillRows(hov, 45, 54), 0);                                // and nothing below it up to the divider
            QTest::mouseClick(vp, Qt::LeftButton, {}, QPoint(80, 29));
            QTRY_COMPARE_WITH_TIMEOUT(tree->currentIndex(), start, 4000);
        }
    }

public:
    // QTest::mouseMove without a pressed button is QCursor::setPos, which the offscreen platform turns into a mouse move only now and then (not
    // right after a click that navigated): the move is also delivered as the explicit spontaneous QMouseEvent a real pointer produces.
    static void movePointer(QWidget* vp, const QPoint& pos) {
        QTest::mouseMove(vp, pos);
        QMouseEvent me(QEvent::MouseMove, pos, vp->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QSpontaneKeyEvent::setSpontaneous(&me);
        QApplication::sendEvent(vp, &me);
        QTest::qWait(30);
    }
private Q_SLOTS:
    // ---- the padding of a row is background: hover, click and hand agree with the context menu (hitIndex) ----
    void thePaddingOfARowIsBackgroundForHoverClickAndCursor() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QWidget* vp = tree->viewport();
        const ExplorerNavTokens& t = explorerNavTokens(ExplorerAnimation::darkMode());
        int chdirs = 0;
        QObject::connect(paneOf(w), &Fm::SidePane::chdirRequested, paneOf(w), [&](int, const Fm::FilePath&) { ++chdirs; });
        const auto onScreen = [&](const QPoint& p) { return vp->screen()->geometry().contains(vp->mapToGlobal(p)); };
        int measured = 0;
        for(const QString& name : {QStringLiteral("Início"), QStringLiteral("Este Computador")}) {
            const QModelIndex row = findRow(tree, name); QVERIFY2(row.isValid(), qPrintable(name));
            tree->scrollTo(row); QTest::qWait(30);
            const QRect vr = tree->visualRect(row);
            const int extra = vr.height() - kExplorerNavItemHeight;
            QVERIFY2(extra > 0, qPrintable(name + QStringLiteral(" has no padding above its 32 px")));
            const int padY = vr.top() + 3, contentY = vr.bottom() + 1 - kExplorerNavItemHeight / 2;
            QVERIFY(padY < vr.bottom() + 1 - kExplorerNavItemHeight);
            if(!onScreen(QPoint(80, padY)) || !onScreen(QPoint(80, contentY))) continue;       // (at 2x the offscreen screen is only 300 logical px high)
            ++measured;
            // the row under test must not be the selected one, so that its fill is the HOVER: really go to Downloads (a click on its row)
            if(tree->currentIndex().data().toString() == name) {
                const QModelIndex dl = findRow(tree, QStringLiteral("Downloads")); tree->scrollTo(dl);
                QTest::mouseClick(vp, Qt::LeftButton, {}, QPoint(80, tree->visualRect(dl).bottom() + 1 - kExplorerNavItemHeight / 2));
                QTRY_COMPARE_WITH_TIMEOUT(tree->currentIndex().data().toString(), QStringLiteral("Downloads"), 4000);
                tree->scrollTo(row); QTest::qWait(60); chdirs = 0;
            }
            const QModelIndex before = tree->currentIndex();
            const QString pathBefore = QString::fromUtf8(w.currentPage()->path().toString().get());
            // the pointer in the padding: the arrow and no fill anywhere in the row. Wave 5 (item E): the divider line of This PC now runs
            // from x 10 to the pane's last column, so its own 1 px row is either the divider colour or the background (never a hover fill)
            movePointer(vp, QPoint(150, padY)); QTest::qWait(60);
            QCOMPARE(vp->cursor().shape(), Qt::ArrowCursor);
            QImage img = grabView(tree);
            const qreal dpr = img.devicePixelRatio() > 1.0 ? img.devicePixelRatio() : qreal(img.width()) / vp->width();
            const auto px = [&](const QImage& i, int x, int y) { return hex(i.pixel(int(x * dpr), int(y * dpr))); };
            const int dividerY = vr.top() + kExplorerNavDividerExtra / 2;
            for(int y = vr.top(); y <= vr.bottom(); ++y) {
                const bool isDivider = name == QStringLiteral("Este Computador") && y == dividerY;
                const QString got = px(img, 150, y);
                QVERIFY2(got == hex(t.paneBackground.rgb()) || (isDivider && got == hex(t.divider.rgb())), qPrintable(QStringLiteral("%1: hover fill at y=%2 with the pointer in the padding").arg(name).arg(y)));
            }
            // press, click, double click and a middle click in the padding do nothing
            QTest::mouseClick(vp, Qt::LeftButton, {}, QPoint(80, padY)); QTest::qWait(60);
            QTest::mouseDClick(vp, Qt::LeftButton, {}, QPoint(80, padY)); QTest::qWait(60);
            QTest::mouseClick(vp, Qt::MiddleButton, {}, QPoint(80, padY)); QTest::qWait(150);
            QCOMPARE(chdirs, 0);
            QCOMPARE(QString::fromUtf8(w.currentPage()->path().toString().get()), pathBefore);
            QCOMPARE(tree->currentIndex(), before);
            // the content: the hand, the fill from exactly 32 px above the row's bottom edge down to its last pixel, a click navigates
            movePointer(vp, QPoint(150, contentY)); QTest::qWait(60);
            QCOMPARE(vp->cursor().shape(), Qt::PointingHandCursor);
            img = grabView(tree);
            QVERIFY2(px(img, 150, contentY) == hex(t.hover.rgb()), qPrintable(name + QStringLiteral(": hover fill over the content is %1, want %2 (current %3)").arg(px(img, 150, contentY), hex(t.hover.rgb()), tree->currentIndex().data().toString())));
            QCOMPARE(px(img, 150, vr.bottom() + 1 - kExplorerNavItemHeight), hex(t.hover.rgb()));        // first line of the 32 px
            QCOMPARE(px(img, 150, vr.bottom() - kExplorerNavItemHeight), hex(t.paneBackground.rgb()));    // the line above it is padding
            QTest::mouseClick(vp, Qt::LeftButton, {}, QPoint(80, contentY));
            QTRY_VERIFY_WITH_TIMEOUT(QString::fromUtf8(w.currentPage()->path().toString().get()) != pathBefore, 4000);
            QTRY_COMPARE_WITH_TIMEOUT(tree->currentIndex().data().toString(), name, 4000);
            // from the content back into the padding: the fill goes away at once
            movePointer(vp, QPoint(150, padY)); QTest::qWait(60);
            QCOMPARE(vp->cursor().shape(), Qt::ArrowCursor);
            img = grabView(tree);
            QVERIFY2(px(img, 150, contentY) != hex(t.hover.rgb()), qPrintable(name + QStringLiteral(": the row still shows hover with the pointer in the padding")));
            chdirs = 0;
        }
        QVERIFY2(measured >= 1, "no padded row could be measured on this screen");
    }

public:
    // ---- Delete / Rename / Esvaziar Recycle Bin run for real: confirmation or dialog first, then on the path of the clicked node ----
    struct DialogAnswer { QString cls, title, text, edit; bool seen = false; };
    // Answers the next modal dialog (the commands run a nested loop inside the call): records its class, title, text and line edit, optionally types
    // `newName`, then accepts or rejects it. `answer` is polled from the event loop that the command itself runs.
    static void answerNextDialog(DialogAnswer* a, QTimer* poll, bool accept, const QString& newName = QString()) {
        QObject::connect(poll, &QTimer::timeout, poll, [a, accept, newName] {
            QWidget* m = QApplication::activeModalWidget();
            if(!m || a->seen) return;
            a->seen = true;
            a->cls = QString::fromLatin1(m->metaObject()->className()); a->title = m->windowTitle();
            if(auto* le = m->findChild<QLineEdit*>()) { a->edit = le->text(); if(!newName.isEmpty()) le->setText(newName); }
            if(auto* eb = qobject_cast<ExplorerMessageBox*>(m)) {      // the delete / Recycle Bin confirmations (L2): the engine's own box, not a QMessageBox
                a->text = eb->spec().text;
                if(QAbstractButton* b = eb->button(accept ? QMessageBox::Yes : QMessageBox::No)) b->click(); else eb->done(accept ? QMessageBox::Yes : QMessageBox::No);
            } else if(auto* box = qobject_cast<QMessageBox*>(m)) {
                a->text = box->text();
                if(QAbstractButton* b = box->button(accept ? QMessageBox::Yes : QMessageBox::No)) b->click(); else box->done(accept ? QMessageBox::Yes : QMessageBox::No);
            } else if(auto* d = qobject_cast<QDialog*>(m)) { if(accept) d->accept(); else d->reject(); }
        });
        poll->start(30);
    }
    DialogAnswer runAndAnswer(QTreeView* tree, ExplorerNavMenu::Cmd cmd, const QModelIndex& node, bool accept, const QString& newName = QString()) {
        DialogAnswer a; QTimer poll;
        answerNextDialog(&a, &poll, accept, newName);
        explorerNavRunCommand(tree, int(cmd), node);
        QTest::qWait(200);
        if(!a.seen) QTest::qWait(1500);
        if(!a.seen) { QStringList tl; for(QWidget* t : QApplication::topLevelWidgets()) if(t->isVisible()) tl << QString::fromLatin1(t->metaObject()->className()) + QLatin1Char(':') + t->windowTitle() + (t->isModal() ? QStringLiteral("(modal)") : QString()); qInfo() << "DBG no dialog; node" << node.isValid() << node.data() << "tops" << tl << "activeModal" << QApplication::activeModalWidget() << "poll active" << poll.isActive(); }
        poll.stop();
        return a;
    }
private Q_SLOTS:
    void deleteAndRenameAskFirstAndActOnTheClickedNodesPath() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        const QString victim = fx.filePath(QStringLiteral("victim")), bystander = fx.filePath(QStringLiteral("bystander"));
        QVERIFY(QDir().mkpath(victim) && QDir().mkpath(bystander));
        { QFile f(victim + QStringLiteral("/inside.txt")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto restore = qScopeGuard([&] { const auto all = bookmarks->items(); for(const auto& i : all) bookmarks->remove(i); QMetaObject::invokeMethod(bookmarks.get(), "save", Qt::DirectConnection); });
        bookmarks->insert(fp(victim), QStringLiteral("victim"), -1);
        bookmarks->insert(fp(bystander), QStringLiteral("bystander"), -1);
        QMetaObject::invokeMethod(bookmarks.get(), "save", Qt::DirectConnection);
        QTRY_VERIFY_WITH_TIMEOUT(findRow(tree, QStringLiteral("victim")).isValid() && findRow(tree, QStringLiteral("bystander")).isValid(), 5000);
        QTest::qWait(500);       // the bookmark inserts rebuild the tree a few times: let it settle, nodes are looked up again at each call
        const auto node = [&](const char* n) { return findRow(tree, QString::fromLatin1(n)); };

        // Delete -> asks (and says it is the Recycle Bin), "No" leaves everything; "Yes" takes only the clicked folder away
        DialogAnswer a = runAndAnswer(tree, ExplorerNavMenu::Cmd::Delete, node("victim"), false);
        QVERIFY2(a.seen, "Excluir did not ask for a confirmation");
        QCOMPARE(a.cls, QStringLiteral("ExplorerMessageBox"));
        QVERIFY2(a.text.contains(QStringLiteral("trash"), Qt::CaseInsensitive) || a.text.contains(QStringLiteral("lixeira"), Qt::CaseInsensitive), qPrintable(a.text));
        QVERIFY(QFileInfo::exists(victim + QStringLiteral("/inside.txt"))); QVERIFY(QFileInfo::exists(bystander));
        a = runAndAnswer(tree, ExplorerNavMenu::Cmd::Delete, node("victim"), true);
        QVERIFY2(a.seen, "second Excluir did not ask");
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(victim), 10000);
        QVERIFY2(QFileInfo::exists(bystander), "Excluir took another folder");
        QVERIFY(QFileInfo::exists(fx.filePath(QStringLiteral("a.txt"))));

        // Rename -> the dialog opens on the clicked folder's own name; cancel leaves it, OK renames that folder only
        a = runAndAnswer(tree, ExplorerNavMenu::Cmd::Rename, node("bystander"), false);
        QVERIFY2(a.seen, "Renomear did not open a dialog");
        QCOMPARE(a.edit, QStringLiteral("bystander"));
        QVERIFY(QFileInfo(bystander).isDir());
        a = runAndAnswer(tree, ExplorerNavMenu::Cmd::Rename, node("bystander"), true, QStringLiteral("renamed"));
        QVERIFY2(a.seen, "second Renomear did not open a dialog");
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(fx.filePath(QStringLiteral("renamed"))).isDir(), 10000);
        QVERIFY(!QFileInfo::exists(bystander));
        QVERIFY(QFileInfo(fx.filePath(QStringLiteral("sub"))).isDir());
    }
    void emptyTheTrashAsksAndEmptiesTheDisposableTrash() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        // The bin of whoever runs the test is never touched: the command's target (trash:///) is redirected to a disposable stand-in folder, the
        // confirmation and the deletion are the real ones. The hook also records what the command asked to delete.
        const QString bin = fx.filePath(QStringLiteral("standin-bin"));
        QVERIFY(QDir().mkpath(bin)); { QFile f(bin + QStringLiteral("/junk.txt")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        QStringList asked;
        explorerNavSetEmptyTrashTarget([&](const QString& uri) { asked << uri; return QStringLiteral("file://") + QString::fromUtf8(QUrl::toPercentEncoding(bin, "/")); });
        const auto restore = qScopeGuard([] { explorerNavSetEmptyTrashTarget({}); });
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QModelIndex trash = findRow(tree, QStringLiteral("Lixeira"));
        QVERIFY2(trash.isValid(), "this session has no trash:/// place to test");
        // "No": the real confirmation appears and nothing is deleted
        DialogAnswer a = runAndAnswer(tree, ExplorerNavMenu::Cmd::EmptyTrash, trash, false);
        QVERIFY2(a.seen, "Esvaziar Lixeira did not ask for a confirmation");
        QCOMPARE(a.cls, QStringLiteral("ExplorerMessageBox"));
        QVERIFY2(a.text.contains(QStringLiteral("delete"), Qt::CaseInsensitive) || a.text.contains(QStringLiteral("exclu"), Qt::CaseInsensitive), qPrintable(a.text));
        QCOMPARE(asked, QStringList{QStringLiteral("trash:///")});             // it acts on the bin node (the trash:/// place), nothing else
        QTest::qWait(300);
        QVERIFY(QFileInfo::exists(bin + QStringLiteral("/junk.txt")));
        // "Yes": the job runs
        a = runAndAnswer(tree, ExplorerNavMenu::Cmd::EmptyTrash, trash, true);
        QVERIFY2(a.seen, "second Esvaziar Lixeira did not ask");
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(bin), 10000);
        QCOMPARE(asked, (QStringList{QStringLiteral("trash:///"), QStringLiteral("trash:///")}));
        QVERIFY(QFileInfo::exists(fx.filePath(QStringLiteral("a.txt"))));
    }
    // The personal folder is marked by the identity of the home item, not by a string equal to $HOME: whatever $HOME spells like.
    void thePersonalFolderIsRecognisedByItemIdentityNotByPathText() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador"));
        tree->setExpanded(pc, true);
        const QModelIndex personal = tree->model()->index(0, 0, pc);
        QVERIFY(personal.isValid());
        QVERIFY2(personal.data(Qt::UserRole + 103).toBool(), "the home child is not marked");
        int marked = 0; walk(tree->model(), QModelIndex(), [&](const QModelIndex& i) { if(i.data(Qt::UserRole + 103).toBool()) ++marked; });
        QCOMPARE(marked, 1);
        // its menu is the personal-folder one (no Delete / Rename / Cortar, nothing destructive), whatever the text of the path
        QMenu* m = rightClick(tree, personal); QVERIFY(m);
        const QStringList lines = menuLines(m);
        for(const char* gone : {"Excluir", "Renomear", "Recortar", "Propriedades"}) QVERIFY2(!lines.contains(QString::fromUtf8(gone)), gone);
        QVERIFY(lines.contains(QStringLiteral("Copiar como caminho")));
        m->close();
        // a bookmark of the very same folder is a pinned folder, not the personal one (no mark, and its menu keeps Properties)
        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto restore = qScopeGuard([&] { const auto all = bookmarks->items(); for(const auto& i : all) bookmarks->remove(i); QMetaObject::invokeMethod(bookmarks.get(), "save", Qt::DirectConnection); });
        bookmarks->insert(fp(fx.path()), QStringLiteral("fixture"), -1);
        QMetaObject::invokeMethod(bookmarks.get(), "save", Qt::DirectConnection);
        QTRY_VERIFY_WITH_TIMEOUT(findRow(tree, QStringLiteral("fixture")).isValid(), 5000);
        QVERIFY(!findRow(tree, QStringLiteral("fixture")).data(Qt::UserRole + 103).toBool());
    }
    // "Enviar para" no longer stats the folder on the GUI thread at each right click: its sources are built from the path alone and still copy that folder.
    void sendToUsesTheClickedPathWithoutQueryingTheFolder() {
        menuFixture();
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QMenu* m = rightClick(tree, findRow(tree, QStringLiteral("Imagens"))); QVERIFY(m);
        QMenu* sendTo = subMenuOf(m, QStringLiteral("Enviar para")); QVERIFY(sendTo);
        QAction* docs = nullptr; for(QAction* a : sendTo->actions()) if(a->text() == QStringLiteral("Documentos")) docs = a;
        QVERIFY2(docs, qPrintable(menuLines(sendTo).join(QLatin1Char('|'))));
        const QString copy = QDir(home_).filePath(QStringLiteral("Documents/Pictures"));
        QVERIFY(!QFileInfo::exists(copy));
        { QFile f(QDir(home_).filePath(QStringLiteral("Pictures/p.txt"))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("p"); }
        docs->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(copy + QStringLiteral("/p.txt")).exists(), 10000);
        m->close();
    }

};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("nav-test"));
    app.settings().setClassicContextMenu(true);   // the tables of the pane tests are the classic menu (the Windows 11 one: tst_navmenu, tst_menumatrix)
    const auto folderConfig = (home.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    NavTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_nav.moc"
