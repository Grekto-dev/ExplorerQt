// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 22 (user): "a mudança do modo de visualização seja persistente". The mode picked in Visualizar (every Explorer id) and the sort chosen in a
// folder survive closing the window / the app, per folder, with the last choice as the default of folders that have none; the store file is
// written at once and atomically. Real offscreen windows, the production path (explorerApplyViewMode = the menu's), the store re-read from disk
// between "sessions". W22_MUTATE_NOWRITE=1 switches the file writing off (the RED mutation).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include "explorerfolderviews.h"
#include "explorercomputerpage.h"
#include "settings.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>

using namespace PCManFM;
using namespace Qt::StringLiterals;

class ViewPersistTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;
    QStringList dirs_;
    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    std::unique_ptr<MainWindow> open(const QString& dir) {
        std::unique_ptr<MainWindow> w(new MainWindow(fp(dir)));
        w->resize(1000, 640);
        w->show();
        QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(150);
        return w;
    }
    // "close the app and start it again": windows gone, memory of the store dropped, settings re-read from their file
    void restart(std::unique_ptr<MainWindow>& w) {
        w.reset();
        QCoreApplication::processEvents();
        ExplorerFolderViews::instance()->reload();
        auto& st = static_cast<Application*>(qApp)->settings();
        st.load(st.profileName());
    }
    static const char* idOf(MainWindow& w) { auto* id = w.currentPage()->explorerViewModeId(); return id ? id : "(none)"; }
    QString dir(int i) const { return dirs_.at(i); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        for(const char* n : {"A", "B", "C", "D"}) {
            QDir(fixture_.path()).mkdir(QString::fromLatin1(n));
            dirs_ << fixture_.filePath(QString::fromLatin1(n));
            for(const char* f : {"b.txt", "a.txt", "c.png"}) { QFile x(dirs_.last() + u'/' + QString::fromLatin1(f)); x.open(QIODevice::WriteOnly); x.write("x"); }
        }
        if(qEnvironmentVariableIntValue("W22_MUTATE_NOWRITE")) ExplorerFolderViews::setWritingEnabled(false);
    }
    void init() { ExplorerFolderViews::instance()->clear(); auto& s = static_cast<Application*>(qApp)->settings(); s.setRememberFolderViews(true); s.setExplorerViewModeDefault({}); s.setViewMode(Fm::FolderView::DetailedListMode); }

    // every mode of the menu, in a folder, then close and reopen
    void everyModeSurvivesClosingAndReopening_data() {
        QTest::addColumn<QByteArray>("id");
        for(const char* id : {"xl", "l", "m", "s", "list", "details"}) QTest::newRow(id) << QByteArray(id);
    }
    void everyModeSurvivesClosingAndReopening() {
        QFETCH(QByteArray, id);
        auto w = open(dir(0));
        QVERIFY(explorerApplyViewMode(w->currentPage(), id.constData()));
        QCOMPARE(QByteArray(idOf(*w)), id);
        const auto* spec = explorerViewModeSpec(id.constData());
        const auto mode = w->currentPage()->viewMode();
        // another folder gets another choice: the default of folders without one moves away, so only the per-folder memory can bring A back
        w->currentPage()->chdir(fp(dir(3)));
        QTest::qWait(300);
        QVERIFY(explorerApplyViewMode(w->currentPage(), id == "list" ? "xl" : "list"));
        restart(w);
        w = open(dir(0));
        QCOMPARE(QByteArray(idOf(*w)), id);
        QCOMPARE(w->currentPage()->viewMode(), mode);
        QCOMPARE(w->currentPage()->folderView()->nominalIconSize(mode), QSize(spec->libfmIconPx, spec->libfmIconPx));
        // the menu's checked row follows
        bool checked = false;
        for(auto* a : w->findChildren<QAction*>()) if(a->isChecked() && a->data().toByteArray() == id) checked = true;
        QVERIFY2(checked, "the Visualizar row of the remembered mode is not checked");
    }

    // folder A in Grandes and B in Detalhes come back so, and a third folder's choice does not leak into them
    void eachFolderKeepsItsOwnMode() {
        auto w = open(dir(0));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "l"));
        w->currentPage()->chdir(fp(dir(1)));
        QTest::qWait(300);
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
        w->currentPage()->chdir(fp(dir(2)));
        QTest::qWait(300);
        QVERIFY(explorerApplyViewMode(w->currentPage(), "m"));
        restart(w);
        w = open(dir(0));
        QCOMPARE(QByteArray(idOf(*w)), QByteArray("l"));
        w->currentPage()->chdir(fp(dir(1)));
        QTest::qWait(300);
        QCOMPARE(QByteArray(idOf(*w)), QByteArray("details"));
        w->currentPage()->chdir(fp(dir(2)));
        QTest::qWait(300);
        QCOMPARE(QByteArray(idOf(*w)), QByteArray("m"));
        // back and forth in ONE session too
        w->currentPage()->chdir(fp(dir(0)));
        QTest::qWait(300);
        QCOMPARE(QByteArray(idOf(*w)), QByteArray("l"));
    }

    // (c) the last choice is the default of a folder that has none, and it is in settings.conf at once
    void theLastChoiceIsTheDefaultOfFoldersWithoutOne() {
        auto w = open(dir(0));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "xl"));
        QSettings ini(static_cast<Application*>(qApp)->settings().profileDir(static_cast<Application*>(qApp)->settings().profileName()) + u"/settings.conf"_s, QSettings::IniFormat);
        QCOMPARE(ini.value(u"FolderView/ExplorerMode"_s).toString(), u"xl"_s);   // on disk BEFORE the window closes
        QCOMPARE(ini.value(u"FolderView/Mode"_s).toString(), u"thumbnail"_s);
        restart(w);
        w = open(dir(3));   // never visited
        QCOMPARE(QByteArray(idOf(*w)), QByteArray("xl"));
    }

    // the store file is on disk the moment the choice is made (the app may be killed), atomic, and 0600
    void theChoiceIsOnDiskAtOnce() {
        auto w = open(dir(0));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "m"));
        const QString file = ExplorerFolderViews::instance()->file().isEmpty() ? static_cast<Application*>(qApp)->settings().profileDir(static_cast<Application*>(qApp)->settings().profileName()) + u"/folder-views.json"_s : ExplorerFolderViews::instance()->file();
        QFile f(file);
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(file));
        const auto folders = QJsonDocument::fromJson(f.readAll()).object().value(u"folders"_s).toObject();
        QCOMPARE(folders.value(dir(0)).toObject().value(u"mode"_s).toString(), u"m"_s);
        QVERIFY(!(QFileInfo(file).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::WriteGroup | QFileDevice::WriteOther)));
        QCOMPARE(QDir(QFileInfo(file).absolutePath()).entryList({u"*.tmp"_s, u"*.new"_s, u"*~"_s}, QDir::Files).size(), 0);
    }

    // sort column / order chosen in a folder come back
    void theSortOfAFolderComesBack() {
        auto w = open(dir(0));
        w->currentPage()->sort(Fm::FolderModel::ColumnFileMTime, Qt::DescendingOrder);
        QTest::qWait(100);
        w->currentPage()->chdir(fp(dir(1)));
        QTest::qWait(300);
        w->currentPage()->sort(Fm::FolderModel::ColumnFileSize, Qt::AscendingOrder);
        QTest::qWait(100);
        restart(w);
        w = open(dir(0));
        QCOMPARE(w->currentPage()->sortColumn(), int(Fm::FolderModel::ColumnFileMTime));
        QCOMPARE(w->currentPage()->sortOrder(), Qt::DescendingOrder);
        w->currentPage()->chdir(fp(dir(1)));
        QTest::qWait(300);
        QCOMPARE(w->currentPage()->sortColumn(), int(Fm::FolderModel::ColumnFileSize));
        QCOMPARE(w->currentPage()->sortOrder(), Qt::AscendingOrder);
    }

    // toggling hidden files in a folder does not freeze its sort as "chosen"
    void aHiddenToggleDoesNotCreateAnEntry() {
        auto w = open(dir(2));
        w->currentPage()->setShowHidden(true);
        QTest::qWait(100);
        QVERIFY(!ExplorerFolderViews::instance()->lookup(QString::fromUtf8(fp(dir(2)).toString().get())).has_value());
    }

    // Este Computador keeps its own mode too
    void esteComputadorKeepsItsMode() {
        auto w = open(dir(0));
        w->currentPage()->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(300);
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
        restart(w);
        TabPage::forgetSessionStateForTesting();   // the session-wide Este Computador mode is gone with the process
        w = open(dir(0));
        w->currentPage()->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(300);
        QCOMPARE(QByteArray(idOf(*w)), QByteArray("details"));
    }

    // "Lembrar as configurações de exibição de cada pasta" off: nothing per folder (the default still follows the last choice)
    void withRememberingOffNothingIsKeptPerFolder() {
        static_cast<Application*>(qApp)->settings().setRememberFolderViews(false);
        auto w = open(dir(0));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "list"));
        QVERIFY(!ExplorerFolderViews::instance()->lookup(QString::fromUtf8(fp(dir(0)).toString().get())).has_value());
        QCOMPARE(ExplorerFolderViews::instance()->size(), 0);
    }

    // URIs that are not local are keys like any other: no stat, no mount touched (the store is a dictionary and one file)
    void specialAndRemoteUrisAreJustKeys() {
        ExplorerFolderViews s(fixture_.filePath(u"uris.json"_s));
        QVERIFY(s.remember(u"trash:///"_s, "details"));
        QVERIFY(s.remember(u"sftp://host.invalid/home/x"_s, "xl", 0, int(Qt::DescendingOrder)));
        ExplorerFolderViews again(fixture_.filePath(u"uris.json"_s));
        QCOMPARE(again.lookup(u"trash:///"_s)->mode, QByteArray("details"));
        QCOMPARE(again.lookup(u"sftp://host.invalid/home/x"_s)->sortOrder, int(Qt::DescendingOrder));
        QVERIFY(!s.remember(u"trash:///"_s, "details"));   // unchanged: nothing rewritten
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"view-persist-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    ViewPersistTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_viewpersist.moc"
