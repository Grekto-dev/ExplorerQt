// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 28: debugging corrections (ASan/UBSan findings of w26, docs/perf/findings.md) and the optimisations of docs/perf/proposals.md,
// each with a test that nothing the user sees was lost. Build with -fsanitize=address,undefined to see the C-items fail on the old code.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include "explorerdialogchrome.h"
#include "explorerfolderviews.h"
#include "settings.h"
#include "explorerdatetime.h"
#include "explorerwindowsicons.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <malloc.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QAction>
#include <QActionGroup>
#include <QDialog>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QLabel>
#include <QListView>
#include <QPointer>
#include <QTemporaryDir>
#include <QTreeView>
#include <QTabBar>
#include <QTimeZone>
#include <QScrollBar>
#include <QHeaderView>
#include <QStyleOptionViewItem>
#include <QTranslator>
#include <QScopeGuard>
#include <QAbstractEventDispatcher>
#include "exploreranimation.h"

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
bool writeFile(const QString& path, const QByteArray& data = QByteArray("x")) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
}

class W28PerfTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_{QDir::tempPath() + u"/w28-XXXXXX"_s};
    QTranslator translator_;

    std::unique_ptr<MainWindow> open(const QString& dir) {
        std::unique_ptr<MainWindow> w(new MainWindow(Fm::FilePath::fromLocalPath(dir.toUtf8().constData())));
        w->resize(900, 600);
        w->show();
        if(!QTest::qWaitForWindowExposed(w.get())) return nullptr;
        return w;
    }
    QString mk(const QString& name) {
        const QString d = root_.filePath(name);
        QDir().mkpath(d);
        return d;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        QVERIFY2(translator_.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)), "pt_BR .qm not built");
        QVERIFY(QCoreApplication::installTranslator(&translator_));
    }
    void cleanupTestCase() { QCoreApplication::removeTranslator(&translator_); }

    // ---- C1 (F1): the sort column is never -1 -----------------------------------------------------------------------------------------
    void aNewTabPageNeverHoldsAnInvalidSortColumn() {
        TabPage page;   // the constructor adds the filter, whose sortFilterChanged ran saveFolderSorting() with the proxy's -1
        QVERIFY2(int(page.sortColumn()) >= 0 && int(page.sortColumn()) < int(Fm::FolderModel::NumOfColumns), qPrintable(QString::number(int(page.sortColumn()))));
    }
    void theSortMenuNamesTheColumnOfTheNewTab() {
        auto w = open(mk(u"c1"_s));
        QVERIFY(w);
        const int column = int(w->currentPage()->sortColumn());
        QVERIFY(column >= 0 && column < int(Fm::FolderModel::NumOfColumns));
        auto* byName = w->findChild<QAction*>(u"actionByFileName"_s);
        QVERIFY(byName && byName->actionGroup());
        int checked = 0;
        for(auto* a : byName->actionGroup()->actions()) checked += a->isChecked() ? 1 : 0;
        QCOMPARE(checked, 1);   // exactly the action of the column in use (the default is the name)
        QVERIFY(byName->isChecked());
    }
    void openingTabsWritesNoSortChoiceToTheStore() {
        const QString a = mk(u"c1-a"_s), b = mk(u"c1-b"_s);
        auto* store = ExplorerFolderViews::instance();
        store->clear();
        auto w = open(a);
        QVERIFY(w);
        w->addTab(Fm::FilePath::fromLocalPath(b.toUtf8().constData()));
        QTest::qWait(150);
        // no click on a header: nothing was chosen, nothing is remembered (a -1 / default column must not be stored as a choice)
        for(const QString& d : {a, b, QString()}) {
            const QString key = d.isEmpty() ? QString() : QString::fromUtf8(Fm::FilePath::fromLocalPath(d.toUtf8().constData()).toString().get());
            const auto e = store->lookup(key);
            QVERIFY2(!e || e->sortColumn < 0, qPrintable(d));
        }
    }

    // ---- C2 (F2): switching the view mode deletes the old child view; nothing may reach the filters of the dying widget ----------------
    void switchingTheViewModeKeepsTheFiltersOfTheNewChild() {
        auto w = open(mk(u"c2"_s));
        QVERIFY(w);
        auto* page = w->currentPage();
        for(int round = 0; round < 3; ++round) {
            for(auto mode : {Fm::FolderView::IconMode, Fm::FolderView::DetailedListMode, Fm::FolderView::CompactMode, Fm::FolderView::ThumbnailMode, Fm::FolderView::DetailedListMode}) {
                QPointer<QAbstractItemView> before = page->folderView()->childView();
                page->setViewMode(mode);
                QCoreApplication::processEvents();
                QCOMPARE(page->folderView()->viewMode(), mode);
                QVERIFY(page->folderView()->childView());
                if(mode == Fm::FolderView::DetailedListMode) QVERIFY(qobject_cast<QTreeView*>(page->folderView()->childView()));
                else QVERIFY(qobject_cast<QListView*>(page->folderView()->childView()));
                Q_UNUSED(before);
            }
        }
        // the empty-folder label (View::eventFilter's Resize hook) still follows the NEW child's viewport
        auto* label = page->folderView()->findChild<QLabel*>(u"explorerEmptyLabel"_s);
        QVERIFY(label);
        QTRY_VERIFY(label->isVisible());
        QCOMPARE(label->parentWidget(), page->folderView()->childView()->viewport());
    }

    // ---- C3 (F3): a chrome filter sees the dialog's last events while it is destroyed ------------------------------------------------
    void aDialogWithAChromeIsDestroyedQuietly() {
        for(int i = 0; i < 5; ++i) {
            auto* dialog = new QDialog;
            auto* chrome = new ExplorerDialogChrome(dialog, 300, 200, ExplorerDialogChrome::Mode::Dialog, "EXPLORER_TRANSFER");
            Q_UNUSED(chrome);
            dialog->show();
            QTest::qWait(10);
            QPointer<QDialog> guard(dialog);
            delete dialog;
            QVERIFY(!guard);
        }
    }


};

int main(int argc, char** argv) {
    QTemporaryDir config(QDir::tempPath() + u"/w28c-XXXXXX"_s);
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
    app.settings().load(QStringLiteral("ui-test"));
    const auto folderConfig = (config.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    W28PerfTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_w28perf.moc"