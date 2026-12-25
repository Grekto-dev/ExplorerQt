// SPDX-License-Identifier: GPL-2.0-or-later
// p19: the view and the sort a folder starts with are a choice of Preferences > Folders ("Default folder view"), not "whatever was picked last".
// The rules (docs/fidelity/folder-view-default.md):
//  - changing the view or the sort inside a folder is about that folder only;
//  - the default reaches every folder that was not adjusted, the open tabs included, and never one that was (an entry in folder-views.json, or a
//    folder with settings of its own / inherited ones); an entry that holds only a mode takes the default sort, and the other way round;
//  - a profile of 0.4.1 holds the LAST mode and sort used: that is no choice of a default. It starts at the factory default and keeps its keys;
//  - This PC, Home, the Recycle Bin and a running search have rules of their own;
//  - two processes of one profile never undo each other's choice.
// The binary starts on a profile written by hand in the format of 0.4.1, in a private HOME, and drives the real windows and the real dialog.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorerasyncsave.h"
#include "explorercontent.h"
#include "explorerfolderoptions.h"
#include "explorerfolderviews.h"
#include "explorerhomepage.h"
#include "preferencesdialog.h"
#include "settings.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QScopeGuard>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTreeView>
#include <fcntl.h>
#include <sys/stat.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
using Col = Fm::FolderModel;
QString g_fx;        // the folders the windows open
QString g_profile;   // <config>/explorerqt/<profile>
QByteArray g_oldViews;
constexpr const char* kProfile = "view-default-test";
const QString kFactoryMode = u"details"_s;   // the factory default the tests expect: details, by name, ascending

QByteArray readAll(const QString& file) {
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
bool put(const QString& file, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(file).absolutePath());
    QFile f(file);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}
// The line of a key as the file has it (never through a QSettings, which shares its copy with the application's); "(absent)" when it is not there.
QString diskValue(const QString& group, const QString& key) {
    QString current;
    for(const QString& raw : QString::fromUtf8(readAll(g_profile + u"/settings.conf"_s)).split(u'\n')) {
        const QString line = raw.trimmed();
        if(line.startsWith(u'[')) current = line.mid(1, line.size() - 2);
        else if(current == group && line.startsWith(key + u'=')) return line.mid(key.size() + 1);
    }
    return u"(absent)"_s;
}
QByteArray oldSettings() {   // what 0.4.1 left behind: the last mode was "large icons", the last sort "date modified, newest first"
    return "[Appearance]\nIconTheme=fluent\nTheme=dark\n\n[Behavior]\nClassicContextMenu=true\n\n"
           "[FolderView]\nExplorerDefaultsVersion=2\nExplorerMode=l\nMode=thumbnail\nRememberViews=true\nSortCaseSensitive=false\n"
           "SortColumn=mtime\nSortFolderFirst=true\nSortHiddenLast=false\nSortOrder=descending\n"
           "SmallIconSize=16\nBigIconSize=48\nThumbnailIconSize=96\n";
}
}  // namespace

class ViewDefaultTest : public QObject {
    Q_OBJECT
    static Application* app() { return static_cast<Application*>(qApp); }
    static Settings& st() { return app()->settings(); }
    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    static QString dir(const char* n) { return g_fx + u'/' + QString::fromLatin1(n); }

    static std::unique_ptr<MainWindow> open(const QString& d) {
        std::unique_ptr<MainWindow> w(new MainWindow(fp(d)));
        w->resize(1000, 640);
        w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        waitLoaded(w->currentPage());
        return w;
    }
    static void waitLoaded(TabPage* p) {
        for(int i = 0; i < 100 && !(p->folder() && p->folder()->isLoaded() && p->folderView()->model()->rowCount() >= 3); ++i) QTest::qWait(20);
        QTest::qWait(30);
    }
    static TabPage* addTab(MainWindow& w, const QString& d) {
        w.addTab(fp(d));
        TabPage* p = w.currentPage();
        waitLoaded(p);
        return p;
    }
    static void go(TabPage* p, const QString& d) { p->chdir(fp(d)); waitLoaded(p); }
    // What the user sees: the mode, and the names in the order of the rows. A mode the application left to the libfm default still has a name.
    static QString modeOf(TabPage* p) {
        if(const char* id = p->explorerViewModeId()) return QString::fromLatin1(id);
        switch(p->folderView()->viewMode()) {
        case Fm::FolderView::DetailedListMode: return u"details"_s;
        case Fm::FolderView::CompactMode: return u"list"_s;
        case Fm::FolderView::IconMode: return u"m"_s;
        default: return u"l"_s;
        }
    }
    static QString rows(TabPage* p) {
        QString r;
        const auto* m = p->folderView()->model();
        for(int i = 0; i < m->rowCount(); ++i) r += m->index(i, 0).data().toString().left(1);
        return r;
    }
    static QString seen(TabPage* p) { return modeOf(p) + u' ' + rows(p); }
    // the view on the screen is really the one of that mode, not just a remembered id
    static bool isTree(TabPage* p) { return qobject_cast<QTreeView*>(p->folderView()->childView()) != nullptr; }

    QPointer<PreferencesDialog> prefs_;
    PreferencesDialog* preferences() {
        app()->preferences(u"folders"_s);
        prefs_ = nullptr;
        for(auto* top : QApplication::topLevelWidgets()) if(auto* p = qobject_cast<PreferencesDialog*>(top); p && p->isVisible()) prefs_ = p;
        if(prefs_) (void)QTest::qWaitForWindowExposed(prefs_);
        return prefs_;
    }
    template<class T> T* find(const char* name) { return prefs_ ? prefs_->findChild<T*>(QString::fromLatin1(name)) : nullptr; }
    // Opens the drop-down with a click, walks to the row with the arrow keys and takes it with Enter.
    bool pick(const char* name, const QVariant& data) {
        auto* c = find<QComboBox>(name);
        if(!c || !c->isVisible() || !c->isEnabled()) return false;
        const int target = c->findData(data);
        if(target < 0) return false;
        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(c->width() / 2, c->height() / 2));
        if(!QTest::qWaitFor([&] { return c->view()->isVisible(); }, 2000)) return false;
        for(int guard = 0; guard < 30 && c->view()->currentIndex().row() != target; ++guard)
            QTest::keyClick(c->view(), c->view()->currentIndex().row() < target ? Qt::Key_Down : Qt::Key_Up);
        QTest::keyClick(c->view(), Qt::Key_Return);
        return QTest::qWaitFor([&] { return !c->view()->isVisible(); }, 2000) && c->currentData() == data;
    }
    bool press(QDialogButtonBox::StandardButton b) {
        auto* box = prefs_ ? prefs_->findChild<QDialogButtonBox*>() : nullptr;
        if(!box) return false;
        QTest::mouseClick(box->button(b), Qt::LeftButton);
        QTest::qWait(60);
        return true;
    }
    bool choose(const char* mode, int column, Qt::SortOrder order) {
        return pick("defaultViewMode", QByteArray(mode)) && pick("defaultSortColumn", column) && pick("defaultSortOrder", int(order));
    }
    void closePreferences() {
        if(prefs_) prefs_->close();
        QTRY_VERIFY(!prefs_);
    }
    static QDialog* folderOptions(MainWindow& w) {
        showExplorerFolderOptions(&w);
        auto* d = w.findChild<QDialog*>(u"explorerFolderOptions"_s);
        if(d) d->findChild<QTabWidget*>()->setCurrentIndex(1);
        return d;
    }
    // "close the app and start it again"
    static void restart() {
        ExplorerFolderViews::instance()->flush();
        QVERIFY(st().save());
        ExplorerFolderViews::instance()->reload();
        QVERIFY(st().load(QString::fromLatin1(kProfile)));
    }
    static void resetProfile() {
        ExplorerFolderViews::instance()->flush();
        QVERIFY(put(g_profile + u"/settings.conf"_s, oldSettings()));
        QVERIFY(put(g_profile + u"/folder-views.json"_s, g_oldViews));
        { QSettings refresh(g_profile + u"/settings.conf"_s, QSettings::IniFormat); refresh.sync(); }
        ExplorerFolderViews::instance()->reload();
        QVERIFY(st().load(QString::fromLatin1(kProfile)));
    }

private Q_SLOTS:
    void init() { resetProfile(); }
    void cleanup() {
        delete prefs_;
        for(auto* top : QApplication::topLevelWidgets()) if(qobject_cast<PreferencesDialog*>(top)) delete top;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    // ---- coming from 0.4.1 --------------------------------------------------------------------------------------------------------------
    void theLastModeOfTheOldVersionIsNotADefault() {
        auto w = open(dir("plain"));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);   // not "l bca" (large icons, newest first)
        QVERIFY(isTree(w->currentPage()));
        QCOMPARE(w->currentPage()->sortColumn(), int(Col::ColumnFileName));
        QCOMPARE(w->currentPage()->sortOrder(), Qt::AscendingOrder);
        QVERIFY(st().save());
        // the old keys stay as they were, and nothing pretends that the user chose a default
        QCOMPARE(diskValue(u"FolderView"_s, u"ExplorerMode"_s), u"l"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"Mode"_s), u"thumbnail"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"SortColumn"_s), u"mtime"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"SortOrder"_s), u"descending"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultView"_s), u"(absent)"_s);
        ExplorerFolderViews::instance()->flush();
        QCOMPARE(readAll(g_profile + u"/folder-views.json"_s), g_oldViews);
    }

    void aRememberedFolderKeepsItsPartAndTakesTheDefaultForTheRest() {
        auto w = open(dir("modeonly"));
        QCOMPARE(seen(w->currentPage()), u"xl abc"_s);            // its mode, the default sort (not the last sort of the old version)
        go(w->currentPage(), dir("sortonly"));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" cab"_s);   // the default mode, its sort (size, ascending)
        go(w->currentPage(), dir("both"));
        QCOMPARE(seen(w->currentPage()), u"m bca"_s);
        go(w->currentPage(), dir("columns"));                     // only widths were remembered: neither the view nor the sort is an adjustment
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
        auto* tree = qobject_cast<QTreeView*>(w->currentPage()->folderView()->childView());
        QVERIFY(tree);
        QTRY_COMPARE(tree->header()->sectionSize(int(Col::ColumnFileName)), 333);
    }

    // ---- a change inside a folder is about that folder --------------------------------------------------------------------------------------
    void changingAFolderDoesNotMoveTheOthers() {
        auto w = open(dir("plain"));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "xl"));
        w->currentPage()->sort(Col::ColumnFileSize, Qt::AscendingOrder);
        QTest::qWait(80);
        QCOMPARE(seen(w->currentPage()), u"xl cab"_s);
        go(w->currentPage(), dir("other"));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
        auto second = open(dir("third"));
        QCOMPARE(seen(second->currentPage()), kFactoryMode + u" abc"_s);
        second.reset();
        w.reset();
        restart();
        w = open(dir("other"));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
        go(w->currentPage(), dir("plain"));                       // ... and the folder that was changed still has its own
        QCOMPARE(seen(w->currentPage()), u"xl cab"_s);
    }

    // ---- the page of Preferences ------------------------------------------------------------------------------------------------------------
    void thePageOffersTheModesOfTheViewMenuAndShowsTheFactoryDefault() {
        QVERIFY(preferences());
        auto* mode = find<QComboBox>("defaultViewMode");
        auto* column = find<QComboBox>("defaultSortColumn");
        auto* order = find<QComboBox>("defaultSortOrder");
        QVERIFY2(mode && column && order, "Preferences has no section for the default view and sort of folders");
        QVERIFY(mode->isVisible() && column->isVisible() && order->isVisible());
        QStringList modes, columns, orders;
        for(int i = 0; i < mode->count(); ++i) modes << mode->itemText(i);
        for(int i = 0; i < column->count(); ++i) columns << column->itemText(i);
        for(int i = 0; i < order->count(); ++i) orders << order->itemText(i);
        QCOMPARE(modes, (QStringList{u"Ícones extra grandes"_s, u"Ícones grandes"_s, u"Ícones médios"_s, u"Ícones pequenos"_s, u"Lista"_s, u"Detalhes"_s}));
        QCOMPARE(columns, (QStringList{u"Nome"_s, u"Data de modificação"_s, u"Tipo"_s, u"Tamanho"_s}));
        QCOMPARE(orders, (QStringList{u"Crescente"_s, u"Decrescente"_s}));
        QCOMPARE(mode->currentData().toByteArray(), kFactoryMode.toLatin1());
        QCOMPARE(column->currentData().toInt(), int(Col::ColumnFileName));
        QCOMPARE(order->currentData().toInt(), int(Qt::AscendingOrder));
        auto* note = find<QLabel>("defaultViewNote");
        QVERIFY(note && note->isVisible() && note->text().contains(u"não mudam"_s));
        QVERIFY2(!find<QComboBox>("viewMode"), "the old \"Default view mode\" combo is still there: two controls for one choice");
        closePreferences();
    }

    void applyingReachesTheOpenTabsThatWereNotAdjustedAndOnlyThose() {
        auto w = open(dir("plain"));
        TabPage* plain = w->currentPage();
        TabPage* background = addTab(*w, dir("other"));
        TabPage* modeOnly = addTab(*w, dir("modeonly"));
        TabPage* sortOnly = addTab(*w, dir("sortonly"));
        TabPage* both = addTab(*w, dir("both"));
        TabPage* touched = addTab(*w, dir("third"));
        QVERIFY(explorerApplyViewMode(touched, "s"));
        touched->sort(Col::ColumnFileName, Qt::DescendingOrder);
        auto second = open(dir("fourth"));
        TabPage* elsewhere = second->currentPage();
        QTest::qWait(80);
        const int remembered = ExplorerFolderViews::instance()->size();

        QVERIFY(preferences());
        QVERIFY2(choose("list", Col::ColumnFileMTime, Qt::DescendingOrder), "the default view cannot be chosen in Preferences");
        QCOMPARE(seen(plain), kFactoryMode + u" abc"_s);          // nothing before Apply
        QVERIFY(press(QDialogButtonBox::Apply));

        for(TabPage* p : {plain, background, elsewhere}) {
            QCOMPARE(seen(p), u"list bca"_s);
            QVERIFY(!isTree(p));
        }
        QCOMPARE(seen(modeOnly), u"xl bca"_s);                    // the mode is its own, the sort is not
        QCOMPARE(seen(sortOnly), u"list cab"_s);                  // the other way round
        QCOMPARE(seen(both), u"m bca"_s);
        QCOMPARE(seen(touched), u"s cba"_s);
        QCOMPARE(ExplorerFolderViews::instance()->size(), remembered);   // following the default is not an adjustment
        // the menu of the window follows
        QVERIFY(QTest::qWaitFor([&] {
            for(auto* a : second->findChildren<QAction*>()) if(a->isChecked() && a->data().toByteArray() == "list") return true;
            return false;
        }, 1000));

        // a second change: the same tabs follow again (the first one did not turn them into "adjusted" folders)
        QVERIFY(choose("details", Col::ColumnFileSize, Qt::AscendingOrder));
        QVERIFY(press(QDialogButtonBox::Ok));
        QTRY_VERIFY(!prefs_);
        for(TabPage* p : {plain, background, elsewhere}) {
            QCOMPARE(seen(p), u"details cab"_s);
            QVERIFY(isTree(p));
        }
        QCOMPARE(seen(modeOnly), u"xl cab"_s);
        QCOMPARE(seen(both), u"m bca"_s);
        QCOMPARE(seen(touched), u"s cba"_s);

        // folders opened later, and after a restart
        go(plain, dir("fifth"));
        QCOMPARE(seen(plain), u"details cab"_s);
        w.reset();
        second.reset();
        restart();
        w = open(dir("fifth"));
        QCOMPARE(seen(w->currentPage()), u"details cab"_s);
        go(w->currentPage(), dir("third"));
        QCOMPARE(seen(w->currentPage()), u"s cba"_s);
    }

    void aTabThatFollowsTheDefaultShowsItsDetailsColumnsAsBefore() {
        auto w = open(dir("columns"));
        QVERIFY(preferences());
        QVERIFY(choose("l", Col::ColumnFileName, Qt::AscendingOrder));
        QVERIFY(press(QDialogButtonBox::Apply));
        QCOMPARE(modeOf(w->currentPage()), u"l"_s);
        QVERIFY(choose("details", Col::ColumnFileName, Qt::AscendingOrder));
        QVERIFY(press(QDialogButtonBox::Apply));
        QCOMPARE(modeOf(w->currentPage()), u"details"_s);
        auto* tree = qobject_cast<QTreeView*>(w->currentPage()->folderView()->childView());
        QVERIFY(tree);
        QTRY_COMPARE(tree->header()->sectionSize(int(Col::ColumnFileName)), 333);
        QCOMPARE(tree->header()->visualIndex(int(Col::ColumnFileMTime)), 1);   // Name, Date modified, Type, Size
        ExplorerFolderViews::instance()->flush();
        const auto stored = ExplorerFolderViews::instance()->columnsFor(dir("columns"));
        QVERIFY(stored);
        QCOMPARE(stored->widths.value(int(Col::ColumnFileName)), 333);
    }

    void theRestoreButtonGoesBackToTheFactoryDefaultOnApply() {
        auto w = open(dir("plain"));
        QVERIFY(preferences());
        QVERIFY(choose("xl", Col::ColumnFileType, Qt::DescendingOrder));
        QVERIFY(press(QDialogButtonBox::Apply));
        QCOMPARE(modeOf(w->currentPage()), u"xl"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultView"_s), u"xl"_s);
        auto* restore = find<QPushButton>("restoreDefaultView");
        QVERIFY(restore && restore->isVisible());
        QTest::mouseClick(restore, Qt::LeftButton);
        QCOMPARE(find<QComboBox>("defaultViewMode")->currentData().toByteArray(), kFactoryMode.toLatin1());
        QCOMPARE(find<QComboBox>("defaultSortColumn")->currentData().toInt(), int(Col::ColumnFileName));
        QCOMPARE(find<QComboBox>("defaultSortOrder")->currentData().toInt(), int(Qt::AscendingOrder));
        QCOMPARE(modeOf(w->currentPage()), u"xl"_s);              // waits for Apply like the rest of the page
        QVERIFY(press(QDialogButtonBox::Apply));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultView"_s), u"(absent)"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultSortColumn"_s), u"(absent)"_s);
    }

    void cancelChangesNothing() {
        auto w = open(dir("plain"));
        QVERIFY(preferences());
        QVERIFY(choose("xl", Col::ColumnFileType, Qt::DescendingOrder));
        QVERIFY(press(QDialogButtonBox::Cancel));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
        go(w->currentPage(), dir("other"));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
    }

    // ---- folders with settings of their own (dir-settings) -----------------------------------------------------------------------------------
    void aFolderWithItsOwnSettingsAndOneThatInheritsThemStayAsTheyAre() {
        FolderSettings own;
        own.setCustomized(true);
        own.setRecursive(true);
        own.setSortColumn(Col::ColumnFileSize);
        own.setSortOrder(Qt::AscendingOrder);
        own.setViewMode(Fm::FolderView::IconMode);
        st().saveFolderSettings(fp(dir("custom")), own);
        auto w = open(dir("custom"));
        TabPage* custom = w->currentPage();
        QVERIFY(custom->hasCustomizedView());
        TabPage* child = addTab(*w, dir("custom/child"));
        QVERIFY(child->hasInheritedCustomizedView());
        const QString before = seen(custom), childBefore = seen(child);
        QVERIFY2(before.startsWith(u"m "_s) && childBefore == u"m cab"_s, qPrintable(before + u" / "_s + childBefore));
        QVERIFY(preferences());
        QVERIFY(choose("list", Col::ColumnFileMTime, Qt::DescendingOrder));
        QVERIFY(press(QDialogButtonBox::Ok));
        QCOMPARE(seen(custom), before);
        QCOMPARE(seen(child), childBefore);
        auto again = open(dir("custom/child"));
        QCOMPARE(seen(again->currentPage()), childBefore);
        // dropping the folder's own settings gives it the default, all of it, and does not count as an adjustment
        custom->setCustomizedView(false);
        QTest::qWait(60);
        QCOMPARE(modeOf(custom), u"list"_s);
        QCOMPARE(custom->sortColumn(), int(Col::ColumnFileMTime));
        QCOMPARE(custom->sortOrder(), Qt::DescendingOrder);
        QVERIFY(!ExplorerFolderViews::instance()->lookup(dir("custom")).has_value());
        st().clearFolderSettings(fp(dir("custom")));
    }

    // ---- "Remember each folder's view settings" off ------------------------------------------------------------------------------------------
    void withRememberingOffAChangeLastsWhileTheFolderIsOpen() {
        st().setRememberFolderViews(false);
        auto w = open(dir("modeonly"));                           // what was remembered is not used (nor erased)
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
        QVERIFY(explorerApplyViewMode(w->currentPage(), "l"));
        w->currentPage()->sort(Col::ColumnFileSize, Qt::AscendingOrder);
        QTest::qWait(60);
        QCOMPARE(seen(w->currentPage()), u"l cab"_s);
        // OK in Preferences without touching the default leaves the open folder alone
        QVERIFY(preferences());
        auto* note = find<QLabel>("defaultViewNote");
        QVERIFY(note && note->text().contains(u"desligad"_s));    // says what the option turned off means here
        QVERIFY(press(QDialogButtonBox::Ok));
        QCOMPARE(seen(w->currentPage()), u"l cab"_s);
        go(w->currentPage(), dir("other"));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
        go(w->currentPage(), dir("modeonly"));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
        // no folder is "adjusted" then: a new default reaches every open one
        QVERIFY(explorerApplyViewMode(w->currentPage(), "l"));
        QVERIFY(preferences());
        QVERIFY(choose("list", Col::ColumnFileMTime, Qt::DescendingOrder));
        QVERIFY(press(QDialogButtonBox::Ok));
        QCOMPARE(seen(w->currentPage()), u"list bca"_s);
        // turned on again, what each folder remembered is back
        st().setRememberFolderViews(true);
        go(w->currentPage(), dir("other"));
        go(w->currentPage(), dir("modeonly"));
        QCOMPARE(seen(w->currentPage()), u"xl bca"_s);
    }

    // ---- places with rules of their own ------------------------------------------------------------------------------------------------------
    void thisPcHomeAndTheRecycleBinKeepTheirOwnRules() {
        auto w = open(dir("plain"));
        TabPage* p = w->currentPage();
        p->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(100);
        const QString before = modeOf(p);
        QCOMPARE(before, u"tiles"_s);
        auto other = open(dir("other"));
        TabPage* home = other->currentPage();
        home->chdir(Fm::FilePath::fromUri("home:///"));
        QTest::qWait(100);
        QVERIFY(home->isHomePage());
        QVERIFY(preferences());
        QVERIFY(choose("xl", Col::ColumnFileSize, Qt::DescendingOrder));
        QVERIFY(press(QDialogButtonBox::Ok));
        QCOMPARE(modeOf(p), before);
        QVERIFY(home->isHomePage() && home->homePage()->isVisible());
        home->chdir(Fm::FilePath::fromUri("trash:///"));          // (read at once: there is no trash service here, the tab goes back later)
        QCOMPARE(modeOf(home), u"details"_s);
        QCOMPARE(home->sortColumn(), int(Col::ColumnFileName));
        QCOMPARE(home->sortOrder(), Qt::AscendingOrder);
        QTest::qWait(300);
        for(auto* top : QApplication::topLevelWidgets()) if(auto* d = qobject_cast<QDialog*>(top); d && d->isVisible()) d->close();
        go(p, dir("plain"));                                      // and a common folder takes the default after them
        QCOMPARE(modeOf(p), u"xl"_s);
    }

    void aRunningSearchKeepsItsOrderAndTheFolderFollowsWhenItEnds() {
        auto w = open(dir("plain"));
        TabPage* p = w->currentPage();
        p->setSearchText(u"txt"_s);
        QTRY_VERIFY(p->searchActive());
        QTRY_COMPARE(p->folderView()->model()->rowCount(), 3);
        const QString modeInSearch = modeOf(p);
        const int proxyColumn = p->folderView()->model()->sortColumn();
        QVERIFY(preferences());
        QVERIFY(choose("list", Col::ColumnFileMTime, Qt::DescendingOrder));
        QVERIFY(press(QDialogButtonBox::Ok));
        QVERIFY(p->searchActive());
        QCOMPARE(p->folderView()->model()->sortColumn(), proxyColumn);   // by relevance
        QCOMPARE(modeOf(p), modeInSearch);
        p->setSearchText(QString());
        QTRY_VERIFY(!p->searchActive());
        waitLoaded(p);
        QCOMPARE(seen(p), u"list bca"_s);
        QVERIFY(!ExplorerFolderViews::instance()->lookup(dir("plain")).has_value());
    }

    // ---- the two buttons of Folder Options ---------------------------------------------------------------------------------------------------
    void applyToFoldersMakesTheViewOfThisFolderTheDefaultAndResetForgetsOnlyTheFolders() {
        auto w = open(dir("plain"));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "xl"));
        w->currentPage()->sort(Col::ColumnFileSize, Qt::AscendingOrder);
        QTest::qWait(60);
        auto second = open(dir("both"));
        QCOMPARE(seen(second->currentPage()), u"m bca"_s);
        auto* d = folderOptions(*w);
        QVERIFY(d);
        QTest::mouseClick(d->findChild<QPushButton*>(u"applyFolderView"_s), Qt::LeftButton);
        QTest::mouseClick(d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!w->findChild<QDialog*>(u"explorerFolderOptions"_s));
        QCOMPARE(seen(w->currentPage()), u"xl cab"_s);
        QCOMPARE(seen(second->currentPage()), u"xl cab"_s);       // every folder, the adjusted ones too: that is what the button says
        go(second->currentPage(), dir("sortonly"));
        QCOMPARE(seen(second->currentPage()), u"xl cab"_s);
        QVERIFY(preferences());                                   // Preferences shows the same choice
        QCOMPARE(find<QComboBox>("defaultViewMode")->currentData().toByteArray(), QByteArray("xl"));
        QCOMPARE(find<QComboBox>("defaultSortColumn")->currentData().toInt(), int(Col::ColumnFileSize));
        closePreferences();

        // "Reset Folders": the folders forget what they had and take the default the user chose; the default itself stays
        QVERIFY(explorerApplyViewMode(second->currentPage(), "list"));
        second->currentPage()->sort(Col::ColumnFileName, Qt::DescendingOrder);
        QTest::qWait(60);
        QCOMPARE(seen(second->currentPage()), u"list cba"_s);
        d = folderOptions(*w);
        QTest::mouseClick(d->findChild<QPushButton*>(u"resetFolderView"_s), Qt::LeftButton);
        QTest::mouseClick(d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!w->findChild<QDialog*>(u"explorerFolderOptions"_s));
        QCOMPARE(seen(second->currentPage()), u"xl cab"_s);
        QCOMPARE(ExplorerFolderViews::instance()->size(), 0);
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultView"_s), u"xl"_s);
    }

    void preferencesLeftOpenShowsWhatFolderOptionsChanged() {
        auto w = open(dir("plain"));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "l"));
        QVERIFY(preferences());
        auto* d = folderOptions(*w);
        QVERIFY(d);
        d->findChild<QPushButton*>(u"applyFolderView"_s)->click();
        d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QTRY_VERIFY(!w->findChild<QDialog*>(u"explorerFolderOptions"_s));
        QCOMPARE(find<QComboBox>("defaultViewMode")->currentData().toByteArray(), QByteArray("l"));
        QVERIFY(press(QDialogButtonBox::Ok));                     // and OK there does not bring the old default back
        go(w->currentPage(), dir("other"));
        QCOMPARE(seen(w->currentPage()), u"l abc"_s);
    }

    // ---- two processes of one profile --------------------------------------------------------------------------------------------------------
    void aStaleProcessDoesNotUndoTheChoice() {
        Settings stale;                                           // read the file before the choice was made
        QVERIFY(stale.load(QString::fromLatin1(kProfile)));
        auto w = open(dir("plain"));
        QVERIFY(preferences());
        QVERIFY(choose("list", Col::ColumnFileMTime, Qt::DescendingOrder));
        QVERIFY(press(QDialogButtonBox::Apply));
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultView"_s), u"list"_s);
        stale.setDetailsPaneWidth(417);
        QVERIFY(stale.save());
        QCOMPARE(diskValue(u"Window"_s, u"DetailsPaneWidth"_s), u"417"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultView"_s), u"list"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultSortColumn"_s), u"mtime"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultSortOrder"_s), u"descending"_s);
        // the way back too: a process that still holds "list" does not write it over the restored factory default
        Settings staleList;
        QVERIFY(staleList.load(QString::fromLatin1(kProfile)));
        QTest::mouseClick(find<QPushButton>("restoreDefaultView"), Qt::LeftButton);
        QVERIFY(press(QDialogButtonBox::Ok));
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultView"_s), u"(absent)"_s);
        staleList.setDetailsPaneWidth(418);
        QVERIFY(staleList.save());
        QCOMPARE(diskValue(u"Window"_s, u"DetailsPaneWidth"_s), u"418"_s);
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultView"_s), u"(absent)"_s);
    }

    void aDefaultChosenInAnotherProcessIsUsedByTheNextFolderOpenedHere() {
        auto w = open(dir("plain"));
        QCOMPARE(modeOf(w->currentPage()), kFactoryMode);
        const auto otherProcessChooses = [](const QByteArray& lines) {   // a new file in its place, like QSettings does
            QByteArray text = readAll(g_profile + u"/settings.conf"_s);
            QList<QByteArray> kept;
            for(const QByteArray& l : text.split('\n')) if(!l.startsWith("Default")) kept << l;
            text = kept.join('\n').replace("[FolderView]\n", QByteArray("[FolderView]\n" + lines));
            QSaveFile out(g_profile + u"/settings.conf"_s);
            QVERIFY(out.open(QIODevice::WriteOnly));
            out.write(text);
            QVERIFY(out.commit());
        };
        otherProcessChooses("DefaultView=list\nDefaultSortColumn=size\nDefaultSortOrder=ascending\n");
        go(w->currentPage(), dir("other"));
        QCOMPARE(seen(w->currentPage()), u"list cab"_s);
        QVERIFY(preferences());
        QCOMPARE(find<QComboBox>("defaultViewMode")->currentData().toByteArray(), QByteArray("list"));
        // the other process changes it again while this dialog is open: OK here, with the page untouched, keeps the other's choice
        otherProcessChooses("DefaultView=xl\nDefaultSortColumn=size\nDefaultSortOrder=ascending\n");
        QVERIFY(press(QDialogButtonBox::Ok));
        QCOMPARE(diskValue(u"FolderView"_s, u"DefaultView"_s), u"xl"_s);
        go(w->currentPage(), dir("third"));
        QCOMPARE(seen(w->currentPage()), u"xl cab"_s);
        // and back to the factory default there (the keys are gone)
        otherProcessChooses("");
        go(w->currentPage(), dir("fourth"));
        QCOMPARE(seen(w->currentPage()), kFactoryMode + u" abc"_s);
    }

    // Two processes adjust two folders: both adjustments are on disk, whoever wrote last. (Every process used to write its whole copy: the other
    // one's folder lost its entry and then followed the default.)
    void theFoldersAdjustedByTwoProcessesAreBothKept() {
        const QString file = g_fx + u"/two.json"_s;
        QFile::remove(file);
        ExplorerFolderViews a(file), b(file);
        QVERIFY(a.remember(u"/shared"_s, "m"));
        QVERIFY(b.lookup(u"/shared"_s).has_value());
        QVERIFY(a.remember(u"/from-a"_s, "xl"));
        QVERIFY(b.remember(u"/from-b"_s, "list", int(Col::ColumnFileSize), int(Qt::DescendingOrder)));
        QVERIFY(a.remember(u"/again-a"_s, "s"));
        ExplorerFolderViews c(file);
        QCOMPARE(c.size(), 4);
        QCOMPARE(c.lookup(u"/from-a"_s)->mode, QByteArray("xl"));
        QCOMPARE(c.lookup(u"/from-b"_s)->mode, QByteArray("list"));
        // each sees the other's without a restart, and a mode set there next to a sort set here share one entry
        QCOMPARE(a.lookup(u"/from-b"_s)->sortColumn, int(Col::ColumnFileSize));
        QVERIFY(b.remember(u"/from-a"_s, QByteArray(), int(Col::ColumnFileType), 0));
        QCOMPARE(a.lookup(u"/from-a"_s)->mode, QByteArray("xl"));
        QCOMPARE(a.lookup(u"/from-a"_s)->sortColumn, int(Col::ColumnFileType));
        // a column drag waiting for its delay survives the other one's write, and does not undo it
        ExplorerFolderViews::Columns cols;
        cols.widths.insert(0, 222);
        QVERIFY(a.rememberColumns(u"/from-a"_s, cols));
        QVERIFY(b.remember(u"/late-b"_s, "l"));
        a.flush();
        ExplorerFolderViews d(file);
        QCOMPARE(d.columnsFor(u"/from-a"_s)->widths.value(0), 222);
        QCOMPARE(d.lookup(u"/late-b"_s)->mode, QByteArray("l"));
        // "forget every folder" is not undone by a process that still held them
        a.clear();
        QVERIFY(b.remember(u"/new-b"_s, "m"));
        ExplorerFolderViews e(file);
        QCOMPARE(e.size(), 1);
        QVERIFY(e.lookup(u"/new-b"_s).has_value());
    }

    // The real application writes from a writer thread: a write of our own that lands later is neither lost nor taken for another process'.
    void aDeferredWriteOfTheStoreIsOurOwn() {
        const QString file = g_fx + u"/deferred.json"_s;
        QFile::remove(file);
        ExplorerFolderViews a(file);
        QVERIFY(a.remember(u"/one"_s, "m"));
        ExplorerAsyncSave::waitIdle();
        ExplorerAsyncSave::setEnabled(true);
        ExplorerAsyncSave::setJobDelayForTests(200);
        const auto off = qScopeGuard([] { ExplorerAsyncSave::waitIdle(); ExplorerAsyncSave::setJobDelayForTests(0); ExplorerAsyncSave::setEnabled(false); });
        QVERIFY(a.remember(u"/two"_s, "l"));
        QVERIFY(a.lookup(u"/two"_s).has_value());                  // the file still says otherwise
        QVERIFY(a.remember(u"/three"_s, "xl"));
        QCOMPARE(a.size(), 3);
        ExplorerAsyncSave::waitIdle();
        QCOMPARE(a.size(), 3);
        ExplorerFolderViews b(file);
        QCOMPARE(b.size(), 3);
        QVERIFY(b.remember(u"/four"_s, "s"));
        ExplorerAsyncSave::waitIdle();
        QCOMPARE(a.size(), 4);
    }

    // Two applications at the same instant: the other one writes between the choice made here and the moment it lands. Both are kept, and seen.
    void aWriteThatLandsMeanwhileIsKept() {
        const QString file = g_fx + u"/instant.json"_s;
        QFile::remove(file);
        ExplorerFolderViews a(file);
        QVERIFY(a.remember(u"/one"_s, "m"));
        QVERIFY(a.remember(u"/gone"_s, "m"));
        ExplorerAsyncSave::setEnabled(true);
        ExplorerAsyncSave::setJobDelayForTests(200);
        const auto off = qScopeGuard([] { ExplorerAsyncSave::waitIdle(); ExplorerAsyncSave::setJobDelayForTests(0); ExplorerAsyncSave::setEnabled(false); });
        QVERIFY(a.remember(u"/here"_s, "l"));                      // on its way
        QJsonObject root = QJsonDocument::fromJson(readAll(file)).object(), folders = root.value(u"folders"_s).toObject();
        folders.insert(u"/there"_s, QJsonObject{{u"mode"_s, u"list"_s}, {u"t"_s, 1.7e12}});
        folders.insert(u"/one"_s, QJsonObject{{u"mode"_s, u"xl"_s}, {u"t"_s, 1.7e12}});
        folders.remove(u"/gone"_s);
        root.insert(u"folders"_s, folders);
        QSaveFile other(file);
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        QVERIFY(other.commit());
        ExplorerAsyncSave::waitIdle();
        for(ExplorerFolderViews* store : {&a, std::make_unique<ExplorerFolderViews>(file).release()}) {
            QVERIFY(store->lookup(u"/here"_s).has_value());
            QVERIFY2(store->lookup(u"/there"_s).has_value(), "the choice of the other application is lost");
            QCOMPARE(store->lookup(u"/one"_s)->mode, QByteArray("xl"));
            QVERIFY(!store->lookup(u"/gone"_s).has_value());
            if(store != &a) delete store;
        }
        // "forget every folder" means every one, also what landed meanwhile
        a.clear();
        ExplorerAsyncSave::waitIdle();
        ExplorerFolderViews c(file);
        QCOMPARE(c.size(), 0);
    }
};

// The folders: a, b, c with sizes and dates that make every order a different word. By name "abc"; by date, newest first "bca"; by size "cab".
static bool makeFolder(const QString& d) {
    if(!QDir().mkpath(d)) return false;
    const struct { const char* name; int size; int mtime; } files[] = {{"a.txt", 2000, 1000}, {"b.txt", 3000, 3000}, {"c.txt", 1000, 2000}};
    for(const auto& f : files) {
        const QString p = d + u'/' + QString::fromLatin1(f.name);
        if(!put(p, QByteArray(f.size, 'x'))) return false;
        const timespec t[2] = {{1700000000 + f.mtime, 0}, {1700000000 + f.mtime, 0}};
        if(::utimensat(AT_FDCWD, QFile::encodeName(p).constData(), t, 0) != 0) return false;
    }
    return true;
}

int main(int argc, char** argv) {
    QTemporaryDir root(QDir::tempPath() + u"/vd-XXXXXX"_s);
    if(!root.isValid()) return 2;
    const QString base = root.path();
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + base + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", (base + u"/home"_s).toUtf8());
    qputenv("XDG_CONFIG_HOME", (base + u"/config"_s).toUtf8());
    qputenv("XDG_DATA_HOME", (base + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (base + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (base + u"/state"_s).toUtf8());
    for(const char* d : {"home", "config", "data", "cache", "state"}) QDir().mkpath(base + u'/' + QString::fromLatin1(d));
    g_fx = base + u"/fx"_s;
    for(const char* d : {"plain", "other", "third", "fourth", "fifth", "modeonly", "sortonly", "both", "columns", "custom", "custom/child"})
        if(!makeFolder(g_fx + u'/' + QString::fromLatin1(d))) return 2;
    // the profile as 0.4.1 leaves it
    g_profile = base + u"/config/explorerqt/"_s + QString::fromLatin1(kProfile);
    const auto entry = [](std::initializer_list<QPair<QString, QJsonValue>> v) { QJsonObject o(v); o.insert(u"t"_s, 1.7e12); return o; };
    QJsonObject folders;
    folders.insert(g_fx + u"/modeonly"_s, entry({{u"mode"_s, u"xl"_s}}));
    folders.insert(g_fx + u"/sortonly"_s, entry({{u"col"_s, int(Col::ColumnFileSize)}, {u"ord"_s, 0}}));
    folders.insert(g_fx + u"/both"_s, entry({{u"mode"_s, u"m"_s}, {u"col"_s, int(Col::ColumnFileMTime)}, {u"ord"_s, 1}}));
    folders.insert(g_fx + u"/columns"_s, entry({{u"cw"_s, QJsonObject{{QString::number(int(Col::ColumnFileName)), 333}}}}));
    g_oldViews = QJsonDocument(QJsonObject{{u"version"_s, 2}, {u"folders"_s, folders}}).toJson(QJsonDocument::Compact);
    if(!put(g_profile + u"/settings.conf"_s, oldSettings()) || !put(g_profile + u"/folder-views.json"_s, g_oldViews)) return 2;

    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QString::fromLatin1(kProfile));
    Fm::FolderConfig::init((base + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    ViewDefaultTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_viewdefault.moc"
