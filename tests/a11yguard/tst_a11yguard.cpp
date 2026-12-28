// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// A screen reader reading the program right after lists and trees changed. What the AT-SPI bridge does is done here the same way: a D-Bus
// call to a virtual object of this program, and inside it every cell of every item view asked where it is and in what state. The check is
// that no such question deletes the object being asked (Qt 6.8 does, for a tree with a layout owed: the bridge then dies on it).
#include "application.h"
#include "explorerlibraries.h"
#include "explorermenueditor.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "tabpage.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractItemView>
#include <QAccessible>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusVirtualObject>
#include <QListWidget>
#include <QTreeWidget>
#include <QtTest>
#include <private/qguiapplication_p.h>
#include <qpa/qplatformaccessibility.h>
#include <qpa/qplatformintegration.h>

#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {

struct Reading {
    int views = 0;
    int cells = 0;
    QStringList deleted;   // views whose cell vanished while it was being asked
};

QString describe(QAbstractItemView* view) {
    QWidget* window = view->window();
    return QString::fromLatin1(view->metaObject()->className()) + u'/' + view->objectName() + u" in "_s
           + QString::fromLatin1(window->metaObject()->className()) + (view->isVisible() ? u""_s : u" (hidden)"_s);
}

Reading readEverything() {
    Reading out;
    QList<QPointer<QAbstractItemView>> views;
    const QWidgetList widgets = QApplication::allWidgets();
    for(QWidget* widget : widgets) {
        if(auto* view = qobject_cast<QAbstractItemView*>(widget)) views << view;
    }
    for(const auto& view : std::as_const(views)) {
        if(!view) continue;
        QAccessibleInterface* face = QAccessible::queryAccessibleInterface(view);
        if(!face) continue;
        ++out.views;
        for(int i = 0; i < face->childCount(); ++i) {
            QAccessibleInterface* cell = face->child(i);
            if(!cell || !cell->isValid()) continue;
            const QAccessible::Id id = QAccessible::uniqueId(cell);
            (void)cell->rect();
            if(QAccessible::accessibleInterface(id) != cell) { out.deleted << describe(view); continue; }
            (void)cell->state();
            if(QAccessible::accessibleInterface(id) != cell) { out.deleted << describe(view); continue; }
            (void)cell->text(QAccessible::Name);
            ++out.cells;
        }
    }
    out.deleted.removeDuplicates();
    return out;
}

// the program's side of a reader: a virtual object, as QSpiAccessibleBridge registers one
class ReaderObject : public QDBusVirtualObject {
public:
    using QDBusVirtualObject::QDBusVirtualObject;
    Reading last;
    QString introspect(const QString&) const override { return {}; }
    bool handleMessage(const QDBusMessage& message, const QDBusConnection& connection) override {
        last = readEverything();
        return connection.send(message.createReply());
    }
};

}  // namespace

class A11yGuardTest : public QObject {
    Q_OBJECT
    QString home_;
    ReaderObject reader_;
    QDBusConnection client_{u"none"_s};
    QPlatformAccessibility* platform_ = nullptr;

    Application* app() { return static_cast<Application*>(qApp); }

    // one question of the reader: a call from another connection, so that it reaches this thread through the event loop
    bool ask(Reading* out) {
        reader_.last = {};
        const auto call = QDBusMessage::createMethodCall(QDBusConnection::sessionBus().baseService(), u"/reader"_s, u"org.grekto.Reader"_s, u"Read"_s);
        QDBusPendingCallWatcher watcher(client_.asyncCall(call, 60000));
        QSignalSpy done(&watcher, &QDBusPendingCallWatcher::finished);
        if(!watcher.isFinished() && !done.wait(60000)) return false;
        *out = reader_.last;
        return !watcher.isError() && out->views > 0;
    }
    #define READ_ALL()                                                                                     \
        do {                                                                                               \
            Reading r;                                                                                     \
            QVERIFY2(ask(&r), "the reader got no answer");                                                  \
            QVERIFY2(r.cells > 0, "the reader found no cell");                                              \
            QVERIFY2(r.deleted.isEmpty(), qPrintable(u"deleted while asked: "_s + r.deleted.join(u", "_s))); \
        } while(false)

    MainWindow* openWindow(const QString& dir) {
        auto* w = new MainWindow(Fm::FilePath::fromLocalPath(QFile::encodeName(dir).constData()));
        w->resize(1100, 760);
        w->show();
        if(!QTest::qWaitForWindowExposed(w)) return nullptr;
        QTest::qWait(400);
        return w;
    }

public:
    explicit A11yGuardTest(const QString& home) : home_(home) {}

private Q_SLOTS:
    void initTestCase() {
        if(!QDBusConnection::sessionBus().isConnected()) QSKIP("no session bus: the reader's question cannot be delivered");
        QVERIFY(QDBusConnection::sessionBus().registerVirtualObject(u"/reader"_s, &reader_));
        client_ = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"reader-side"_s);
        QVERIFY(client_.isConnected());
        for(const char* name : {"Desktop", "Downloads", "Documents", "Pictures", "Music", "Videos", "Dir/a", "Dir/b", "Dir/c"}) {
            QVERIFY(QDir(home_).mkpath(QString::fromLatin1(name)));
        }
        for(const char* name : {"one.txt", "two.txt", "three.txt"}) {
            QFile f(home_ + u"/Dir/"_s + QString::fromLatin1(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        // no reader is on the offscreen platform: switch the platform's accessibility on as its bridge would
        platform_ = QGuiApplicationPrivate::platformIntegration()->accessibility();
        QVERIFY(platform_);
        platform_->setActive(true);
        QVERIFY(QAccessible::isActive());
    }
    void cleanupTestCase() {
        if(platform_) platform_->setActive(false);
    }

    // the mechanism, without the program: rows added to a tree that is not shown
    void aHiddenTreeWithALayoutOwed() {
        QTreeWidget tree;
        tree.setHeaderLabels({u"a"_s, u"b"_s});
        for(int i = 0; i < 5; ++i) new QTreeWidgetItem(&tree, {QString::number(i), u"x"_s});
        tree.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tree));
        READ_ALL();
        tree.hide();
        new QTreeWidgetItem(&tree, {u"new"_s, u"y"_s});
        READ_ALL();
        tree.setRowHidden(0, QModelIndex(), true);
        READ_ALL();
    }

    // the navigation pane and the libfm places view behind it: a library moved, hidden, shown again
    void paneAfterALibraryChange() {
        using L = ExplorerLibraries;
        std::unique_ptr<MainWindow> w(openWindow(home_ + u"/Dir"_s));
        QVERIFY(w);
        READ_ALL();
        const L::State before = L::instance()->state();
        L::State next = before;
        next.order = {L::Documents, L::Downloads, L::Pictures, L::Music, L::Videos, L::Desktop};
        L::instance()->apply(next);
        QTest::qWait(300);
        READ_ALL();
        L::instance()->setShown(L::Videos, false);
        QTest::qWait(300);
        READ_ALL();
        L::instance()->setShown(L::Videos, true);
        QTest::qWait(300);
        READ_ALL();
        L::instance()->apply(before);
        QTest::qWait(300);
        READ_ALL();
    }

    // every page of Preferences, then the Libraries list reloaded by Apply and by hiding a row from outside, its page shown and not
    void preferences() {
        using L = ExplorerLibraries;
        std::unique_ptr<MainWindow> w(openWindow(home_ + u"/Dir"_s));
        QVERIFY(w);
        QPointer<PreferencesDialog> dialog = new PreferencesDialog(u"libraries"_s, w.get());
        dialog->show();
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        QTest::qWait(200);
        READ_ALL();
        auto* pages = dialog->findChild<QListWidget*>(u"listWidget"_s);
        QVERIFY(pages);
        const int libraries = pages->currentRow();
        for(int p = 0; p < pages->count(); ++p) {
            pages->setCurrentRow(p);
            QTest::qWait(30);
            READ_ALL();
        }
        for(const int page : {libraries, 0}) {   // shown, then hidden behind the first page
            pages->setCurrentRow(page);
            L::instance()->setShown(L::Music, false);
            QTest::qWait(200);
            READ_ALL();
            L::instance()->setShown(L::Music, true);
            L::State next = L::instance()->state();
            next.order = {L::Videos, L::Desktop, L::Documents, L::Downloads, L::Pictures, L::Music};
            L::instance()->apply(next);
            QTest::qWait(200);
            READ_ALL();
        }
        dialog->accept();
        QTest::qWait(100);
        delete dialog.data();
    }

    // the context menu editor (commands tree and preview): entries added, moved, removed, the other surface
    void menuEditor() {
        std::unique_ptr<ExplorerMenuEditor> editor(new ExplorerMenuEditor);
        editor->show();
        QVERIFY(QTest::qWaitForWindowExposed(editor.get()));
        QTest::qWait(200);
        READ_ALL();
        const QString command = editor->addEntry();
        READ_ALL();
        const QString menu = editor->addEntry(true);
        READ_ALL();
        QVERIFY(editor->selectEntry(menu));
        editor->addChildEntry();
        READ_ALL();
        QVERIFY(editor->selectEntry(command));
        editor->moveUp();
        READ_ALL();
        QVERIFY(editor->removeSelected());
        READ_ALL();
        editor->setSurface(ExplorerMenuConfig::Surface::Background);
        READ_ALL();
        editor->setSurface(ExplorerMenuConfig::Surface::Item);
        editor->restoreDefaults(true);
        READ_ALL();
        editor->hide();   // the trees of a window that is not shown
        editor->addEntry();
        READ_ALL();
    }

    // the folder views: the columns of Details, files coming and going in the tab shown and in a hidden one, the directory tree pane
    void folderViewsAndTreePane() {
        std::unique_ptr<MainWindow> w(openWindow(home_ + u"/Dir"_s));
        QVERIFY(w);
        w->currentPage()->setViewMode(Fm::FolderView::DetailedListMode);
        QTest::qWait(300);
        READ_ALL();
        const auto touch = [this](const QString& name) { QFile f(home_ + u"/Dir/"_s + name); return f.open(QIODevice::WriteOnly); };
        QVERIFY(touch(u"four.txt"_s));
        QTest::qWait(1200);
        READ_ALL();
        const auto trees = w->currentPage()->findChildren<QTreeView*>();
        QVERIFY(!trees.isEmpty());
        QTreeView* details = trees.first();
        details->setColumnHidden(1, true);
        READ_ALL();
        details->setColumnHidden(1, false);
        READ_ALL();
        w->addTab(Fm::FilePath::fromLocalPath(QFile::encodeName(home_ + u"/Documents"_s).constData()));
        QTest::qWait(400);
        QVERIFY(!details->isVisible());
        QVERIFY(touch(u"new-in-the-background.txt"_s));   // only added: the hidden view keeps its old cells and owes a layout
        QTest::qWait(1500);
        READ_ALL();
        QVERIFY(touch(u"five.txt"_s));
        QVERIFY(QFile::remove(home_ + u"/Dir/four.txt"_s));
        QTest::qWait(1500);
        READ_ALL();
        app()->settings().setSidePaneMode(Fm::SidePane::ModeDirTree);
        std::unique_ptr<MainWindow> tree(openWindow(home_ + u"/Dir"_s));
        QVERIFY(tree);
        QTest::qWait(700);
        READ_ALL();
        QVERIFY(QDir(home_).mkpath(u"Dir/d"_s));
        QVERIFY(QDir(home_ + u"/Dir/a"_s).removeRecursively());
        QTest::qWait(1500);
        READ_ALL();
        app()->settings().setSidePaneMode(Fm::SidePane::ModePlaces);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home{QDir::tempPath() + u"/a11y-XXXXXX"_s};
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("XDG_STATE_HOME", (home.path() + QStringLiteral("/.local/state")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("EXPLORERQT_LANG", "system");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("a11y-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    A11yGuardTest t(home.path());
    return QTest::qExec(&t, argc, argv);
}
#include "tst_a11yguard.moc"
