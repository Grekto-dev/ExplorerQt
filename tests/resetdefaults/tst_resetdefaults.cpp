// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Preferences > "Reset everything…" (docs/fidelity/reset-defaults.md): the real button and the real question, clicked through the window system, on
// a profile where everything was changed; the files compared with those of a profile that never existed before. Private HOME/XDG (made by main()).
//   RESET_SHOTS=<dir>  writes the footer, the question and the notice (dark and light, Portuguese).
// The same program with --child is another process of the profile, with a window, driven through its standard input.
#include "application.h"
#include "explorercomputerpage.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerfolderviews.h"
#include "explorerhomestore.h"
#include "explorericons.h"
#include "explorericontheme.h"
#include "explorerlibraries.h"
#include "explorermenustore.h"
#include "explorermessagebox.h"
#include "explorerquickaccess.h"
#include "explorerresetdefaults.h"
#include "explorertheme.h"
#include "explorertransferdialog.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "tabpage.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/sidepane.h>

#include <QAbstractItemView>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDirIterator>
#include <QHeaderView>
#include <QListWidget>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSettings>
#include <QSocketNotifier>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTranslator>
#include <QTreeView>
#include <QTreeWidget>
#include <QtTest>

#include <iostream>
#include <memory>
#include <sys/inotify.h>
#include <unistd.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

#define NONE(list) do { const QStringList found = (list); QVERIFY2(found.isEmpty(), qPrintable(found.join(u'\n'))); } while(0)

namespace {

const QString kProfile = u"reset-test"_s;

Application* app() { return static_cast<Application*>(qApp); }
QString configDir() { return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation); }
QString profileDir() { return Settings::profileDir(kProfile); }
QString inProfile(const QString& name) { return profileDir() + u'/' + name; }
QString conf() { return inProfile(u"settings.conf"_s); }

void put(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(f.open(QIODevice::WriteOnly)) f.write(data);
}
QByteArray read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// "Group/Key" -> the text of its line, as it is on the disk
QMap<QString, QByteArray> keysOf(const QByteArray& text) {
    QMap<QString, QByteArray> out;
    QString group;
    for(const QByteArray& raw : text.split('\n')) {
        const QByteArray line = raw.trimmed();
        if(line.startsWith('[')) { group = QString::fromUtf8(line.mid(1, line.size() - 2)); continue; }
        if(const qsizetype at = line.indexOf('='); at > 0) out.insert(group + u'/' + QString::fromUtf8(line.left(at)), line.mid(at + 1));
    }
    return out;
}

// every file under the configuration folder with its bytes
QMap<QString, QByteArray> everything() {
    QMap<QString, QByteArray> out;
    QDirIterator it(configDir(), QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while(it.hasNext()) { const QString f = it.next(); out.insert(f, read(f)); }
    return out;
}
QStringList differences(const QMap<QString, QByteArray>& a, const QMap<QString, QByteArray>& b) {
    QStringList out;
    for(const QString& key : (QSet<QString>(a.keyBegin(), a.keyEnd()) | QSet<QString>(b.keyBegin(), b.keyEnd())))
        if(a.contains(key) != b.contains(key) || a.value(key) != b.value(key))
            out << u"%1: %2 | %3"_s.arg(key, a.contains(key) ? QString::fromUtf8(a.value(key).left(200)) : u"(none)"_s, b.contains(key) ? QString::fromUtf8(b.value(key).left(200)) : u"(none)"_s);
    out.sort();
    return out;
}

// the two lists of docs/fidelity/reset-defaults.md
QSet<QString> documented(const char* list) {
    const QString doc = QString::fromUtf8(read(QStringLiteral(RESET_SOURCE_DIR "/docs/fidelity/reset-defaults.md")));
    QSet<QString> out;
    const QString block = doc.section(u"```"_s + QLatin1String(list), 1).section(u"```"_s, 0, 0);
    for(const QString& line : block.split(u'\n', Qt::SkipEmptyParts)) {
        const QString group = line.section(u'[', 1).section(u']', 0, 0);
        for(const QString& key : line.section(u']', 1).split(u' ', Qt::SkipEmptyParts)) out << group + u'/' + key;
    }
    return out;
}
bool inList(const QSet<QString>& list, const QString& key) { return list.contains(key) || (key.startsWith(u"Desktop/HideItems-"_s) && list.contains(u"Desktop/HideItems-%1"_s)); }

// What a new profile writes.
QByteArray freshText() {
    Settings fresh;
    fresh.load(u"never-was-"_s + QString::number(QCoreApplication::applicationPid()));
    const QString name = u"fresh-"_s + QString::number(QCoreApplication::applicationPid());
    fresh.save(name);
    const QByteArray text = read(Settings::profileDir(name) + u"/settings.conf"_s);
    QDir(Settings::profileDir(name)).removeRecursively();
    app()->settings().load(kProfile);   // (a Settings that loads sets values of libfm for the whole process)
    return text;
}

// A settings.conf with another value in every key.
QByteArray changedText(const QByteArray& fresh) {
    static const QHash<QString, QByteArray> special{
        {u"System/FallbackIconThemeName"_s, "oxygen"}, {u"System/SuCommand"_s, "pkexec %s"}, {u"System/Terminal"_s, "konsole"}, {u"System/Archiver"_s, "ark"},
        {u"Appearance/IconTheme"_s, "windows"}, {u"Appearance/Theme"_s, "dark"}, {u"UI/Language"_s, "pt_BR"}, {u"Behavior/BookmarkOpenMethod"_s, "new_tab"},
        {u"Behavior/RecentFilesNumber"_s, "7"}, {u"Desktop/ScreenNames"_s, "DP-1"}, {u"Desktop/WallpaperMode"_s, "stretch"}, {u"Desktop/Wallpaper"_s, "/tmp/a.png"}, {u"Desktop/LastSlide"_s, "/tmp/b.png"},
        {u"Desktop/WallpaperDirectory"_s, "/tmp"}, {u"Desktop/BgColor"_s, "#123456"}, {u"Desktop/FgColor"_s, "#654321"}, {u"Desktop/ShadowColor"_s, "#111111"},
        {u"Desktop/Font"_s, "\"Serif,15,-1,5,400,0,0,0,0,0,0,0,0,0,0,1\""}, {u"Desktop/DesktopShortcuts"_s, "Home, Trash"}, {u"Desktop/SortOrder"_s, "descending"}, {u"Desktop/SortColumn"_s, "size"},
        {u"Desktop/WorkAreaMargins"_s, "1, 2, 3, 4"}, {u"FolderView/BigIconSize"_s, "64"}, {u"FolderView/SmallIconSize"_s, "24"}, {u"FolderView/SidePaneIconSize"_s, "24"}, {u"FolderView/ThumbnailIconSize"_s, "160"},
        {u"FolderView/CustomColumnWidths"_s, "300, 100, 100, 100, 100, 100, 100, 100"}, {u"FolderView/HiddenColumns"_s, "1, 2"}, {u"FolderView/ExplorerDefaultsVersion"_s, "2"},
        {u"Window/TabPaths"_s, "/tmp, /usr"}, {u"Window/SidePaneMode"_s, "dirtree"}, {u"Window/NavPaneWidth"_s, "260"}, {u"Search/NamePatterns"_s, "abc, def"}, {u"Search/ContentPatterns"_s, "xyz"},
        {u"Search/MaxSearchHistory"_s, "9"}, {u"Window/SplitViewTabsNum"_s, "0"}, {u"Window/SplitView"_s, "true"}, {u"Thumbnail/MaxExternalThumbnailFileSize"_s, "2048"}};
    QByteArray out;
    QString group;
    for(const QByteArray& line : fresh.split('\n')) {
        if(line.startsWith('[')) {
            group = QString::fromUtf8(line.mid(1, line.size() - 2));
            out += line + '\n';
            if(group == u"FolderView"_s) out += "DefaultView=l\nDefaultIconSize=112\nDefaultSortColumn=size\nDefaultSortOrder=descending\n"
                                             "WheelScroll=custom\nWheelLines=7\nWheelPage=true\nWheelSmooth=false\nWheelSpeed=2\nDarkFilterMark=true\n";   // (in the file only while not the factory ones)
            if(group == u"Desktop"_s) out += "HideItems-DP-1=true\n";
            continue;
        }
        const qsizetype at = line.indexOf('=');
        if(at <= 0) { out += line + '\n'; continue; }
        const QByteArray value = line.mid(at + 1);
        const QString key = group + u'/' + QString::fromUtf8(line.left(at));
        QByteArray other;
        bool number = false;
        const int n = value.toInt(&number);
        if(special.contains(key)) other = special.value(key);
        else if(value == "true") other = "false";
        else if(value == "false") other = "true";
        else if(number) other = QByteArray::number(n + 7);
        else if(value.startsWith("@Size(")) other = "@Size(9 11)";
        else other = "UNKNOWN KIND";   // everyKeyIsChanged() says which one
        out += line.left(at + 1) + other + '\n';
    }
    return out + "\n[Places]\nHiddenPlaces=file:///tmp, " + ExplorerLibraries::placeOf(ExplorerLibraries::defaultPath(ExplorerLibraries::Videos)).toUtf8() + "\n";
}

QPalette scheme(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(0xf3, 0xf3, 0xf3));
    p.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(28, 28, 28) : Qt::white);
    p.setColor(QPalette::Text, dark ? Qt::white : Qt::black);
    return p;
}

// A click that goes through the window, not straight to the widget.
void click(QWidget* target) {
    QWidget* top = target->window();
    QTest::mouseClick(top->windowHandle(), Qt::LeftButton, {}, target->mapTo(top, target->rect().center()));
}
// a check box answers on its box and its text only
void tick(QCheckBox* box) {
    QWidget* top = box->window();
    QTest::mouseClick(top->windowHandle(), Qt::LeftButton, {}, box->mapTo(top, QPoint(8, box->height() / 2)));
}

}  // namespace

class ResetDefaultsTest : public QObject {
    Q_OBJECT
    QByteArray fresh_;
    QString work_;
    QPointer<PreferencesDialog> preferences_;
    std::unique_ptr<MainWindow> window_;

    void loadProfile(const QByteArray& text) {
        delete preferences_;
        window_.reset();
        ExplorerHomeStore::instance()->flushNow();
        ExplorerFolderViews::instance()->flush();
        ExplorerQuickAccess::flush();
        ExplorerLibraries::instance()->apply(ExplorerLibraries::State());
        QDir().mkpath(profileDir());   // (emptied, not replaced: the program goes on watching it)
        const QFileInfoList old = QDir(profileDir()).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        for(const QFileInfo& f : old) f.isDir() && !f.isSymLink() ? QDir(f.filePath()).removeRecursively() : QFile::remove(f.filePath());
        ExplorerTransferDialog::forgetRememberedDetails();
        ExplorerMenuStore::invalidate();
        put(conf(), text);
        put(inProfile(u"recent-files.conf"_s), "[Recent]\nFiles=/tmp/one, /tmp/two\n");
        app()->settings().load(kProfile);
        Fm::FolderConfig::init(QFile::encodeName(inProfile(u"dir-settings.conf"_s)).constData());
        ExplorerFolderViews::instance()->clear();
        ExplorerFolderViews::instance()->reload();
        auto* home = ExplorerHomeStore::instance();
        home->setShowRecent(true);
        home->setShowFrequent(true);
        for(const QString& uri : home->favorites()) home->removeFavorite(uri);
        ExplorerQuickAccess::instance()->follow();
        QTest::qWait(60);   // the news of the files just written
    }

    // the stores beside settings.conf
    void changeTheOtherStores() {
        auto* views = ExplorerFolderViews::instance();
        views->remember(work_ + u"/a"_s, "xl", 1, 1);
        ExplorerFolderViews::Columns columns;
        columns.widths = {{0, 400}, {1, 90}};
        views->rememberColumns(work_ + u"/a"_s, columns);
        views->rememberDefaultColumns(u"details"_s, columns);
        views->flush();
        ExplorerFolderViews dialogs(inProfile(u"file-dialog-views.json"_s));
        dialogs.remember(work_, "l");
        dialogs.rememberDefaultColumns(u"details"_s, columns);
        dialogs.flush();
        FolderSettings own;
        own.setCustomized(true);
        own.setViewMode(Fm::FolderView::IconMode);
        app()->settings().saveFolderSettings(Fm::FilePath::fromLocalPath(QFile::encodeName(work_ + u"/b"_s).constData()), own);
        auto* home = ExplorerHomeStore::instance();
        home->addFavorite(u"file:///tmp/kept"_s);
        home->setShowRecent(false);
        home->setShowFrequent(false);
        home->flushNow();
        put(inProfile(u"context-menu-editor.conf"_s), "[General]\nsurface=1\n");
        put(inProfile(u"file-dialog-windows.json"_s), "[]");
        put(configDir() + u"/explorerqt/transfer-dialog.conf"_s, "[General]\nDetailsExpanded=true\n");
        put(configDir() + u"/user-dirs.dirs"_s, "# mine\n");
        ExplorerLibraries::State state = ExplorerLibraries::instance()->state();
        state.libraries[ExplorerLibraries::Documents].path = work_;
        state.libraries[ExplorerLibraries::Pictures].shown = false;
        std::swap(state.order[0], state.order[2]);
        put(work_ + u"/i.svg"_s, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"32\"><rect width=\"32\" height=\"32\" fill=\"red\"/></svg>");
        QString error;
        QVERIFY2(ExplorerLibraries::readIcon(work_ + u"/i.svg"_s, state.libraries[ExplorerLibraries::Music], &error), qPrintable(error));
        ExplorerLibraries::instance()->apply(state);
        app()->settings().save();
    }
    void customizeMenu() {
        ExplorerMenuConfig::Config c = ExplorerMenuConfig::defaultConfig();
        std::reverse(c.item.begin(), c.item.end());
        QVERIFY(ExplorerMenuStore::setCurrent(c));
        QVERIFY(ExplorerMenuStore::isCustomized());
    }

    void openWindow() {
        window_ = std::make_unique<MainWindow>(Fm::FilePath::fromLocalPath(QFile::encodeName(work_ + u"/a"_s).constData()));
        window_->resize(1000, 600);
        window_->show();
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        QTest::qWait(80);
    }
    void openPreferences(const QString& page = {}) {
        app()->preferences(page);
        for(QWidget* w : QApplication::topLevelWidgets()) if(auto* p = qobject_cast<PreferencesDialog*>(w); p && p->isVisible()) preferences_ = p;
        QVERIFY(preferences_);
        QVERIFY(QTest::qWaitForWindowExposed(preferences_));
        QTest::qWait(60);
    }
    QPushButton* resetButton() const { return preferences_->findChild<QPushButton*>(u"resetEverything"_s); }
    template<class T> T* control(const char* name) const { return preferences_->findChild<T*>(QLatin1String(name)); }
    ExplorerMessageBox* box(const char* name) const {
        auto* b = preferences_ ? preferences_->findChild<ExplorerMessageBox*>(QLatin1String(name)) : nullptr;
        return b && b->isVisible() ? b : nullptr;
    }
    ExplorerMessageBox* question() const { return box("resetEverythingBox"); }
    ExplorerMessageBox* notice() const { return box("resetEverythingNotice"); }
    void ask() {
        click(resetButton());
        QTRY_VERIFY(question());
        QVERIFY(QTest::qWaitForWindowExposed(question()));
        QTest::qWait(60);
    }
    void confirm(bool ok = true) {
        QElapsedTimer clock;
        clock.start();
        click(question()->button(ExplorerResetDefaults::kBoxReset));
        qInfo("reset and notice: %lld ms", clock.elapsed());
        QTRY_VERIFY(notice());
        QCOMPARE(notice()->spec().severity, ok ? ExplorerMessageBox::Severity::Information : ExplorerMessageBox::Severity::Warning);
    }
    void closeNotice() {
        QVERIFY(QTest::qWaitForWindowExposed(notice()));
        QTest::keyClick(notice(), Qt::Key_Escape);
        QTRY_VERIFY(!notice());
    }
    QStringList backups() const { return ExplorerResetDefaults::backupsIn(profileDir()); }
    QString backup() const { return inProfile(backups().constLast()); }

    // settings.conf against that of a new profile, all but what stays
    QStringList notDefault(const QByteArray& text) const {
        QMap<QString, QByteArray> now = keysOf(text), then = keysOf(fresh_);
        static const QSet<QString> stays = documented("reset-stays");
        for(auto* map : {&now, &then}) for(const QString& key : map->keys()) if(stays.contains(key)) map->remove(key);
        then[u"Desktop/Font"_s] = '"' + QApplication::font().toString().toUtf8() + '"';   // the font of the program at that moment, whatever it is
        return differences(now, then);
    }

private Q_SLOTS:
    void initTestCase() {
        work_ = QDir::homePath() + u"/work"_s;
        for(const char* d : {"a", "b", "c", ".hidden"}) QDir().mkpath(work_ + u'/' + QLatin1String(d));
        for(const char* d : {"a/one", "a/.two"}) put(work_ + u'/' + QLatin1String(d), "x");
        fresh_ = freshText();
        QVERIFY(keysOf(fresh_).size() > 100);
    }
    void cleanup() {
        QFile::setPermissions(profileDir(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        loadProfile(fresh_);
        QApplication::setPalette(QPalette());
        QGuiApplication::styleHints()->unsetColorScheme();
    }

    // ---- which keys there are ------------------------------------------------------------------------------------------------------------
    void everyKeyTheProgramWritesIsClassified() {
        const QSet<QString> back = documented("reset-back"), stays = documented("reset-stays");
        QVERIFY(back.size() > 100 && stays.size() >= 8);
        QVERIFY2(!back.intersects(stays), "a key is in both lists");
        QStringList unknown;
#ifdef EXPLORER_TEST_HOOKS
        const QStringList written = keysOf(changedText(fresh_)).keys() + app()->settings().keysForTests();
#else
        const QStringList written = keysOf(changedText(fresh_)).keys();
#endif
        for(const QString& key : written) if(!inList(back, key) && !inList(stays, key)) unknown << key;
        QVERIFY2(unknown.isEmpty(), qPrintable(u"not in docs/fidelity/reset-defaults.md (does a reset change it?): "_s + unknown.join(u' ')));
        for(const QString& key : stays) QVERIFY2(Settings::staysOnReset(key), qPrintable(key));
        for(const QString& key : back) QVERIFY2(!Settings::staysOnReset(key), qPrintable(key));
    }
    void everyKeyIsChanged() {   // of the profile the tests below start from: else they would prove nothing
        loadProfile(changedText(fresh_));
        QVERIFY2(!changedText(fresh_).contains("UNKNOWN KIND"), "changedText() needs another value for a new kind of key");
        QVERIFY(app()->settings().save(u"copy"_s));
        const auto now = keysOf(read(Settings::profileDir(u"copy"_s) + u"/settings.conf"_s)), then = keysOf(fresh_);
        QDir(Settings::profileDir(u"copy"_s)).removeRecursively();
        QStringList same;
        QStringList all = then.keys();
#ifdef EXPLORER_TEST_HOOKS
        all = app()->settings().keysForTests();
#endif
        for(const QString& key : std::as_const(all)) if(now.contains(key) == then.contains(key) && now.value(key) == then.value(key)) same << key;
        same.sort();
        // the version of the format, and the options this program does not have
        QCOMPARE(same, QStringList({u"FolderView/ExplorerDefaultsVersion"_s, u"Volume/AutoRun"_s, u"Volume/MountOnStartup"_s, u"Volume/MountRemovable"_s, u"Window/SplitViewTabsNum"_s}));
    }

    // ---- the reset -------------------------------------------------------------------------------------------------------------------------
    void everythingChangedGoesBackAndTheRestStays_data() {
        QTest::addColumn<bool>("folders");
        QTest::addColumn<bool>("menu");
        QTest::newRow("no box") << false << false;
        QTest::newRow("folders") << true << false;
        QTest::newRow("menu") << false << true;
        QTest::newRow("both") << true << true;
    }
    void everythingChangedGoesBackAndTheRestStays() {
        QFETCH(bool, folders);
        QFETCH(bool, menu);
        loadProfile(changedText(fresh_));
        changeTheOtherStores();
        customizeMenu();
        openWindow();
        openPreferences();
        app()->settings().save();
        ExplorerHomeStore::instance()->flushNow();
        const auto before = everything();
        const auto stay = keysOf(before.value(conf()));
        ask();
        auto* forgetFolders = question()->findChild<QCheckBox*>(u"resetFolderViews"_s);
        auto* forgetMenu = question()->findChild<QCheckBox*>(u"resetContextMenu"_s);
        QVERIFY(forgetFolders && forgetFolders->isVisible() && !forgetFolders->isChecked());
        QVERIFY(forgetMenu && forgetMenu->isVisible() && !forgetMenu->isChecked());
        if(folders) { tick(forgetFolders); QVERIFY(forgetFolders->isChecked()); }
        if(menu) { tick(forgetMenu); QVERIFY(forgetMenu->isChecked()); }
        confirm();
        const auto after = everything();

        // options
        const auto now = keysOf(after.value(conf()));
        NONE(notDefault(after.value(conf())));
        for(const char* key : {"UI/Language", "Window/TabPaths", "Search/NamePatterns", "Search/ContentPatterns"}) QCOMPARE(now.value(QLatin1String(key)), stay.value(QLatin1String(key)));
        QCOMPARE(now.value(u"Places/HiddenPlaces"_s), QByteArray("file:///tmp"));   // the library is back, the other place is not
        // ... and in memory: a whole copy of what the process holds says the same, and saving again changes nothing
        QVERIFY(app()->settings().save(u"copy"_s));
        NONE(notDefault(read(Settings::profileDir(u"copy"_s) + u"/settings.conf"_s)));
        QDir(Settings::profileDir(u"copy"_s)).removeRecursively();
        QTest::qWait(1200);
        app()->settings().save();
        NONE(notDefault(read(conf())));

        // libraries, "More details", privacy
        QVERIFY(ExplorerLibraries::instance()->state() == ExplorerLibraries::State());
        QVERIFY(!after.contains(inProfile(u"libraries.json"_s)));
        QVERIFY(!QFileInfo::exists(inProfile(u"library-icons"_s)));
        QVERIFY(!after.contains(configDir() + u"/explorerqt/transfer-dialog.conf"_s));
        const auto home = keysOf(after.value(inProfile(u"home.conf"_s)));
        QCOMPARE(home.value(u"Privacy/ShowRecentFiles"_s), QByteArray("true"));
        QCOMPARE(home.value(u"Privacy/ShowFrequentFolders"_s), QByteArray("true"));
        QCOMPARE(home.value(u"Favorites/Items"_s), QByteArray("file:///tmp/kept"));
        // never touched
        for(const char* file : {"recent-files.conf", "context-menu-editor.conf", "file-dialog-windows.json"}) QCOMPARE(after.value(inProfile(QLatin1String(file))), before.value(inProfile(QLatin1String(file))));
        QCOMPARE(keysOf(after.value(inProfile(u"recent-files.conf"_s))).value(u"Recent/Files"_s), QByteArray("/tmp/one, /tmp/two"));
        QCOMPARE(after.value(configDir() + u"/user-dirs.dirs"_s), QByteArray("# mine\n"));

        // the boxes
        ExplorerFolderViews views(inProfile(u"folder-views.json"_s)), dialogs(inProfile(u"file-dialog-views.json"_s));
        QCOMPARE(views.lookup(work_ + u"/a"_s).has_value(), !folders);
        QCOMPARE(dialogs.lookup(work_).has_value(), !folders);
        QVERIFY(views.defaultColumns(u"details"_s).isEmpty() && dialogs.defaultColumns(u"details"_s).isEmpty());
        QCOMPARE(after.value(inProfile(u"dir-settings.conf"_s)).contains("/work/b]"), !folders);
        QCOMPARE(app()->settings().loadFolderSettings(Fm::FilePath::fromLocalPath(QFile::encodeName(work_ + u"/b"_s).constData())).isCustomized(), !folders);
        QCOMPARE(ExplorerMenuStore::isCustomized(), !menu);
        QCOMPARE(after.contains(inProfile(u"context-menu.json"_s)), !menu);
        if(!menu) QCOMPARE(after.value(inProfile(u"context-menu.json"_s)), before.value(inProfile(u"context-menu.json"_s)));

        // the copy: byte for byte what was there, for the owner only, and the notice says where
        QCOMPARE(backups().size(), 1);
        QVERIFY(notice()->spec().informativeText.contains(backup()));
        QCOMPARE(QFileInfo(backup()).permissions() & 0x0077, QFile::Permissions());
        QStringList copied;
        QDirIterator it(backup(), QDir::Files, QDirIterator::Subdirectories);
        while(it.hasNext()) {
            const QString file = it.next(), name = file.mid(backup().size() + 1);
            copied << name;
            const QString original = name == u"transfer-dialog.conf"_s ? configDir() + u"/explorerqt/"_s + name : inProfile(name);
            QVERIFY2(before.contains(original), qPrintable(name));
            if(name == u"settings.conf"_s) NONE(differences(keysOf(read(file)), keysOf(before.value(original))));
            else QVERIFY2(read(file) == before.value(original), qPrintable(name));
            QCOMPARE(QFileInfo(file).permissions() & 0x0077, QFile::Permissions());
        }
        for(auto change = before.cbegin(); change != before.cend(); ++change)   // whatever changed is in it
            if(after.value(change.key()) != change.value()) QVERIFY2(copied.contains(change.key().startsWith(profileDir()) ? change.key().mid(profileDir().size() + 1) : QFileInfo(change.key()).fileName()), qPrintable(change.key()));

        // going back to it (what the document says)
        closeNotice();
        const QString from = backup();
        delete preferences_;
        window_.reset();
        for(const QString& name : copied) {
            const QString original = name == u"transfer-dialog.conf"_s ? configDir() + u"/explorerqt/"_s + name : inProfile(name);
            put(original, read(from + u'/' + name));
        }
        for(const QString& name : copied) if(name != u"settings.conf"_s) QCOMPARE(read(name == u"transfer-dialog.conf"_s ? configDir() + u"/explorerqt/"_s + name : inProfile(name)), before.value(name == u"transfer-dialog.conf"_s ? configDir() + u"/explorerqt/"_s + name : inProfile(name)));
        Settings back;
        back.load(kProfile);
        QCOMPARE(back.navPaneWidth(), 260);
        QVERIFY(back.singleClick() && back.showHidden());
        QVERIFY(back.folderViewDefault().mode == "l");
    }

    void nothingIsWrittenWhenItIsCanceled_data() {
        QTest::addColumn<int>("how");
        for(const auto& [name, how] : {std::pair{"Cancel", 0}, {"Esc", 1}, {"the X", 2}, {"Enter at once", 3}, {"Enter on a ticked box", 4}}) QTest::newRow(name) << how;
    }
    void nothingIsWrittenWhenItIsCanceled() {
        QFETCH(int, how);
        loadProfile(changedText(fresh_));
        changeTheOtherStores();
        customizeMenu();
        openWindow();
        openPreferences();
        app()->settings().save();
        QTest::qWait(1300);   // what opening a window writes by itself
        const auto before = everything();
        ask();
        QCOMPARE(question()->focusWidget(), question()->button(ExplorerResetDefaults::kBoxCancel));
        auto* folders = question()->findChild<QCheckBox*>(u"resetFolderViews"_s);
        if(how == 0) click(question()->button(ExplorerResetDefaults::kBoxCancel));
        if(how == 1) QTest::keyClick(question()->windowHandle(), Qt::Key_Escape);
        if(how == 2) click(question()->panel()->chrome()->closeButton());
        if(how == 3) QTest::keyClick(question()->windowHandle(), Qt::Key_Return);
        if(how == 4) {
            tick(folders);
            QVERIFY(folders->isChecked());
            folders->setFocus();
            QTest::keyClick(question()->windowHandle(), Qt::Key_Return);
            QTest::qWait(50);
            if(question()) QTest::keyClick(question()->windowHandle(), Qt::Key_Escape);
        }
        QTRY_VERIFY(!question());
        QVERIFY(!notice());
        QTest::qWait(1300);
        NONE(differences(before, everything()));
        QVERIFY(app()->settings().singleClick());
        ask();   // and it can be asked again, unticked
        QVERIFY(!question()->findChild<QCheckBox*>(u"resetFolderViews"_s)->isChecked());
        QTest::keyClick(question()->windowHandle(), Qt::Key_Escape);
    }

    void theMenuBoxIsThereOnlyForACustomizedMenu() {
        openWindow();
        openPreferences();
        ask();
        QVERIFY(question()->findChild<QCheckBox*>(u"resetFolderViews"_s));
        QVERIFY(!question()->findChild<QCheckBox*>(u"resetContextMenu"_s));
        QTest::keyClick(question()->windowHandle(), Qt::Key_Escape);
    }

    void aProfileThatCannotBeWrittenIsNotReset() {
        if(::geteuid() == 0) QSKIP("permissions are not enforced for root");
        loadProfile(changedText(fresh_));
        openWindow();
        openPreferences();
        app()->settings().save();
        QTest::qWait(1300);
        const auto before = everything();
        QVERIFY(QFile::setPermissions(profileDir(), QFile::ReadOwner | QFile::ExeOwner));
        ask();
        confirm(false);
        QVERIFY2(notice()->spec().text.contains(profileDir()), qPrintable(notice()->spec().text));
        closeNotice();
        NONE(differences(before, everything()));
        QVERIFY(app()->settings().singleClick() && app()->settings().showHidden());
        QVERIFY(control<QCheckBox>("singleClick")->isChecked());
        QVERIFY(backups().isEmpty());

        // the folder can be written, the file cannot
        QFile::setPermissions(profileDir(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(QFile::setPermissions(conf(), QFile::ReadOwner));
        ask();
        confirm(false);
        closeNotice();
        QVERIFY(QFile::setPermissions(conf(), QFile::ReadOwner | QFile::WriteOwner));
        NONE(differences(before, everything()));
        QVERIFY(app()->settings().singleClick());
        QVERIFY(backups().isEmpty());
    }

    void aCopyThatCannotBeMadeStopsTheReset() {
        loadProfile(changedText(fresh_));
        QDir().mkpath(inProfile(u"home.conf.d"_s));
        QFile::remove(inProfile(u"libraries.json"_s));
        QDir().mkpath(inProfile(u"libraries.json/x"_s));   // a folder where a file belongs cannot be copied
        app()->settings().save();
        const QByteArray before = read(conf());
        const auto result = ExplorerResetDefaults::run({});
        QVERIFY(!result.done && !result.error.isEmpty() && result.backup.isEmpty());
        NONE(differences(keysOf(read(conf())), keysOf(before)));
        QVERIFY(app()->settings().singleClick());
        QVERIFY(backups().isEmpty());
    }

    void aLibraryUnpinnedElsewhereAMomentAgoComesBackToo() {
        loadProfile(fresh_);
        put(conf(), read(conf()) + "\n[Places]\nHiddenPlaces=file:///tmp, " + ExplorerLibraries::placeOf(ExplorerLibraries::defaultPath(ExplorerLibraries::Videos)).toUtf8() + "\n");
        QVERIFY(ExplorerResetDefaults::run({}).done);   // before the news of the file is heard here
        QCOMPARE(keysOf(read(conf())).value(u"Places/HiddenPlaces"_s), QByteArray("file:///tmp"));
    }

    void theLastThreeCopiesAreKept() {
        for(const char* name : {"backup-20200101-000000", "backup-20210101-000000", "backup-20220101-000000", "backup-mine"}) put(inProfile(QLatin1String(name)) + u"/f"_s, "x");
        QVERIFY(ExplorerResetDefaults::run({}).done);
        const QStringList now = backups();
        QCOMPARE(now.size(), 3);
        QCOMPARE(now.first(), u"backup-20210101-000000"_s);
        QVERIFY(QFileInfo::exists(inProfile(u"backup-mine/f"_s)));   // not one of ours
        QVERIFY(ExplorerResetDefaults::run({}).done);   // within the same second
        QCOMPARE(backups().size(), 3);
        QVERIFY(backups().first().startsWith(u"backup-2022"_s));
    }

    // A clock that was set back (a second system on the same machine) names the older copies after the new one: the one just made is not the one removed
    void theCopyJustMadeSurvivesAClockSetBack() {
        for(const char* name : {"backup-29990101-000000", "backup-29990101-000001", "backup-29990101-000002"}) put(inProfile(QLatin1String(name)) + u"/f"_s, "x");
        const auto result = ExplorerResetDefaults::run({});
        QVERIFY(result.done);
        QVERIFY2(QFileInfo::exists(result.backup + u"/settings.conf"_s), qPrintable(result.backup));
        QCOMPARE(backups().size(), 3);
    }

    // ---- the screen ------------------------------------------------------------------------------------------------------------------------
    void theOpenWindowFollowsAtOnce() {
        loadProfile(changedText(fresh_));
        ExplorerTheme::apply(ThemePreference::Dark);
        openWindow();
        MainWindow other(Fm::FilePath::fromLocalPath(QFile::encodeName(work_ + u"/a"_s).constData()));
        other.resize(900, 500);
        other.show();
        QTest::qWait(150);
        const auto action = [](MainWindow* w, const char* name) { return w->findChild<QAction*>(QLatin1String(name)); };
        const auto navWidth = [](MainWindow* w) { return w->findChild<Fm::SidePane*>(u"sidePane"_s)->width(); };
        for(MainWindow* w : {window_.get(), &other}) {   // the changed profile is what they show
            QVERIFY(action(w, "actionFilter")->isChecked());
            QVERIFY(action(w, "actionLocationBar")->isChecked());
            QVERIFY(w->currentPage()->showHidden());
            QCOMPARE(QByteArray(w->currentPage()->nearestExplorerViewModeId()), QByteArray("l"));
        }
        QVERIFY(ExplorerDialogTheme::paletteIsDark());
        openPreferences();
        ask();
        confirm();
        closeNotice();
        QTest::qWait(100);
        QVERIFY(!ExplorerDialogTheme::paletteIsDark());
        MainWindow born(Fm::FilePath::fromLocalPath(QFile::encodeName(work_ + u"/a"_s).constData()));   // what one opened now looks like
        born.resize(1000, 600);
        born.show();
        QTest::qWait(150);
        for(MainWindow* w : {window_.get(), &other}) {
            for(const char* name : {"actionFilter", "actionPathButtons", "actionLocationBar", "actionSidePane", "actionSplitView", "actionShowHidden", "actionShowThumbnails", "actionFolderFirst", "actionHiddenLast", "actionCaseSensitive"}) {
                QVERIFY2(action(w, name), name);
                QVERIFY2(action(w, name)->isChecked() == action(&born, name)->isChecked(), name);
            }
            QCOMPARE(w->findChild<Fm::SidePane*>(u"sidePane"_s)->isVisible(), true);
            QCOMPARE(w->findChild<Fm::SidePane*>(u"sidePane"_s)->mode(), born.findChild<Fm::SidePane*>(u"sidePane"_s)->mode());
            QCOMPARE(navWidth(w), navWidth(&born));
            QCOMPARE(w->findChild<QWidget*>(u"explorerDetailsPane"_s) && w->findChild<QWidget*>(u"explorerDetailsPane"_s)->isVisible(), false);
            auto* page = w->currentPage();
            auto* there = born.currentPage();
            QVERIFY(!page->showHidden() && page->sortFolderFirst() == there->sortFolderFirst() && page->sortHiddenLast() == there->sortHiddenLast() && page->sortCaseSensitive() == there->sortCaseSensitive());
            QCOMPARE(QByteArray(page->nearestExplorerViewModeId()), QByteArray(there->nearestExplorerViewModeId()));
            QCOMPARE(QByteArray(page->nearestExplorerViewModeId()), QByteArray("details"));
            QCOMPARE(int(page->sortColumn()), int(there->sortColumn()));
            QCOMPARE(page->sortOrder(), there->sortOrder());
        }
        app()->settings().save();
        NONE(notDefault(read(conf())));   // no window wrote back what it showed
    }

    void onlyWhatIsForgottenChangesInAnAdjustedFolder() {
        openWindow();
        QVERIFY(window_->currentPage()->setExplorerViewMode("xl"));
        openPreferences();
        ask();
        confirm();
        closeNotice();
        QCOMPARE(QByteArray(window_->currentPage()->nearestExplorerViewModeId()), QByteArray("xl"));
        ask();
        tick(question()->findChild<QCheckBox*>(u"resetFolderViews"_s));
        confirm();
        closeNotice();
        QCOMPARE(QByteArray(window_->currentPage()->nearestExplorerViewModeId()), QByteArray("details"));
        window_->currentPage()->setCustomizedView(true);
        ask();
        tick(question()->findChild<QCheckBox*>(u"resetFolderViews"_s));
        confirm();
        QVERIFY(!window_->currentPage()->hasCustomizedView());
    }

    // The wheel is the same for every list of the process: what a notch does, before and after, in two windows.
    void theWheelGoesBackInEveryWindow() {
        QDir().mkpath(work_ + u"/many"_s);
        for(int i = 0; i < 300; ++i) put(work_ + u"/many/file %1"_s.arg(i, 3, 10, QChar(u'0')), "x");
        loadProfile(fresh_);
        const auto open = [&] {
            auto w = std::make_unique<MainWindow>(Fm::FilePath::fromLocalPath(QFile::encodeName(work_ + u"/many"_s).constData()));
            w->resize(1000, 640);
            w->show();
            (void)QTest::qWaitForWindowExposed(w.get());
            return w;
        };
        const auto list = [](MainWindow* w) { return w->currentPage()->folderView()->childView(); };
        // px of one notch, from a place that is already on a row
        const auto notch = [&](MainWindow* w) {
            auto* view = list(w);
            QScrollBar* bar = view->verticalScrollBar();
            const auto turn = [&] {
                QTest::wheelEvent(w->windowHandle(), view->viewport()->mapTo(w, view->viewport()->rect().center()), QPoint(0, -120));
                QTest::qWait(400);   // (also a glide is over)
            };
            bar->setValue(0);
            turn();
            const int from = bar->value();
            turn();
            return bar->value() - from;
        };
        window_ = open();
        const auto other = open();
        const QList<MainWindow*> both{window_.get(), other.get()};
        for(MainWindow* w : both) QTRY_VERIFY(list(w)->model() && list(w)->model()->rowCount() >= 300 && list(w)->verticalScrollBar()->maximum() > 0);
        QVERIFY(window_->currentPage()->setExplorerViewMode("details") && other->currentPage()->setExplorerViewMode("details"));
        QTest::qWait(150);
        const int pitch = list(window_.get())->visualRect(list(window_.get())->model()->index(1, 0)).top() - list(window_.get())->visualRect(list(window_.get())->model()->index(0, 0)).top();
        QVERIFY(pitch > 0);
        for(MainWindow* w : both) QCOMPARE(notch(w), 3 * pitch);
        ExplorerScroll::Choice own;
        own.custom = true;
        own.lines = 7;
        own.smooth = false;
        app()->settings().setWheelScroll(own);
        app()->settings().save();
        app()->updateFromSettings();
        openPreferences();
        for(MainWindow* w : both) QCOMPARE(notch(w), 7 * pitch);
        ask();
        confirm();
        closeNotice();
        for(MainWindow* w : both) QCOMPARE(notch(w), 3 * pitch);
        QVERIFY(app()->settings().wheelScroll() == ExplorerScroll::Choice());
        QVERIFY(control<QRadioButton>("wheelWindows")->isChecked());
        // the same numbers chosen again in the window that stayed open are a change again, and are written
        control<QRadioButton>("wheelCustom")->setChecked(true);
        control<QSpinBox>("wheelLines")->setValue(7);
        control<QCheckBox>("wheelSmooth")->setChecked(false);
        click(preferences_->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply));
        QTest::qWait(100);
        for(MainWindow* w : both) QCOMPARE(notch(w), 7 * pitch);
        QCOMPARE(keysOf(read(conf())).value(u"FolderView/WheelLines"_s), QByteArray("7"));
    }

    // The sort a click on a title chose is the view of that folder: it stays with the rest of it, and goes back with "forget the view of each folder".
    void theSortOfTheTitlesGoesBack() {
        loadProfile(fresh_);
        window_ = std::make_unique<MainWindow>(Fm::FilePath::fromLocalPath(QFile::encodeName(work_ + u"/a"_s).constData()));
        window_->resize(1000, 600);
        window_->show();
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        const auto tree = [&] { return qobject_cast<QTreeView*>(window_->currentPage()->folderView()->childView()); };
        QTRY_VERIFY(tree() && tree()->model() && tree()->model()->rowCount() > 0 && tree()->header()->sectionSize(Fm::FolderModel::ColumnFileSize) > 0);
        QTest::qWait(150);
        const auto sorted = [&](int column, Qt::SortOrder order) {
            return tree()->header()->sortIndicatorSection() == column && tree()->header()->sortIndicatorOrder() == order
                && int(window_->currentPage()->sortColumn()) == column && window_->currentPage()->sortOrder() == order;
        };
        QVERIFY(sorted(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder));
        QHeaderView* header = tree()->header();
        const QPoint title(header->sectionViewportPosition(Fm::FolderModel::ColumnFileSize) + header->sectionSize(Fm::FolderModel::ColumnFileSize) / 2, 12);
        QTest::mouseClick(window_->windowHandle(), Qt::LeftButton, {}, header->viewport()->mapTo(window_.get(), title));
        QTest::qWait(150);
        const int column = tree()->header()->sortIndicatorSection();
        const Qt::SortOrder order = tree()->header()->sortIndicatorOrder();
        QCOMPARE(column, int(Fm::FolderModel::ColumnFileSize));
        openPreferences();
        ask();
        confirm();
        closeNotice();
        QTest::qWait(150);
        QVERIFY(sorted(column, order));
        ask();
        tick(question()->findChild<QCheckBox*>(u"resetFolderViews"_s));
        confirm();
        closeNotice();
        QTRY_VERIFY(sorted(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder));
    }

    // This PC is ordered by a click on a title too: the same rule.
    void theSortOfThisPcGoesBack() {
        using Page = ExplorerComputerPage;
        loadProfile(fresh_);
        window_ = std::make_unique<MainWindow>(Fm::FilePath::fromLocalPath(QFile::encodeName(work_ + u"/a"_s).constData()));
        window_->resize(1000, 600);
        window_->show();
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        window_->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(300);
        Page* page = window_->currentPage()->computerPage();
        QVERIFY(page && page->isVisible());
        QVERIFY(page->setModeId("details"));
        QTest::qWait(150);
        const int x = 14 + page->columnWidths().value(0) + page->columnWidths().value(1) / 2;   // the second title (Type)
        QTest::mouseClick(window_->windowHandle(), Qt::LeftButton, {}, page->viewport()->mapTo(window_.get(), QPoint(x, 12)));
        QTest::qWait(100);
        QCOMPARE(int(page->sortKey()), int(Page::Sort::Type));
        openPreferences();
        ask();
        confirm();
        closeNotice();
        QTest::qWait(150);
        QCOMPARE(int(page->sortKey()), int(Page::Sort::Type));
        ask();
        tick(question()->findChild<QCheckBox*>(u"resetFolderViews"_s));
        confirm();
        closeNotice();
        QTRY_COMPARE(int(page->sortKey()), int(Page::Sort::Name));
        QCOMPARE(page->sortOrder(), Qt::AscendingOrder);
        QVERIFY(page->grouped());
    }

    // Two options beyond Windows, one of the icons and one of the filtered columns: each is turned on and off alone, an older process that saves keeps
    // both, and Reset everything turns both off.
    void theTwoNewBoxesAreIndependentAndGoBack() {
        loadProfile(fresh_);
        openWindow();
        openPreferences();
        const auto on = [&](const char* key) { return keysOf(read(conf())).value(QString::fromLatin1(key)) == "true"; };
        const auto state = [&] {
            const bool icons = on("Appearance/PreferDownloadedIcons"), mark = on("FolderView/DarkFilterMark");
            return (app()->settings().preferDownloadedIcons() == icons && app()->settings().darkFilterMark() == mark)
                ? u"icons %1, mark %2"_s.arg(int(icons)).arg(int(mark)) : u"the file and the program differ"_s;
        };
        const auto mark = [&](bool checked) {
            control<QCheckBox>("darkFilterMark")->setChecked(checked);
            click(preferences_->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply));
            QTest::qWait(60);
        };
        QCOMPARE(state(), u"icons 0, mark 0"_s);
        QVERIFY(!control<QCheckBox>("darkFilterMark")->isChecked() && !control<QCheckBox>("iconThemePreferDownloaded")->isChecked());
        Settings older;
        older.load(kProfile);
        app()->setPreferDownloadedIcons(true);   // what the box does (it is enabled only with downloaded files: tests/icons/tst_windowstheme.cpp)
        Q_EMIT ExplorerIconTheme::instance()->changed();
        QCOMPARE(state(), u"icons 1, mark 0"_s);
        mark(true);
        QCOMPARE(state(), u"icons 1, mark 1"_s);
        QVERIFY(control<QCheckBox>("iconThemePreferDownloaded")->isChecked());
        mark(false);
        QCOMPARE(state(), u"icons 1, mark 0"_s);
        mark(true);
        app()->setPreferDownloadedIcons(false);
        QCOMPARE(state(), u"icons 0, mark 1"_s);
        app()->setPreferDownloadedIcons(true);
        Q_EMIT ExplorerIconTheme::instance()->changed();
        QVERIFY(older.save());
        app()->settings().load(kProfile);
        QCOMPARE(state(), u"icons 1, mark 1"_s);
        QVERIFY(control<QCheckBox>("iconThemePreferDownloaded")->isChecked() && control<QCheckBox>("darkFilterMark")->isChecked());
        ask();
        confirm();
        closeNotice();
        QCOMPARE(state(), u"icons 0, mark 0"_s);
        QVERIFY(!ExplorerIcons::downloadedIconsPreferred());
        QVERIFY(!control<QCheckBox>("darkFilterMark")->isChecked() && !control<QCheckBox>("iconThemePreferDownloaded")->isChecked());
    }

    void theControlsShowTheDefaultsAndPendingChangesAreGone() {
        const auto values = [](PreferencesDialog* dialog, QStringList* unnamed) {
            QMap<QString, QByteArray> out;
            const auto widgets = dialog->findChild<QStackedWidget*>(u"stackedWidget"_s)->findChildren<QWidget*>();
            for(QWidget* w : widgets) {
                QVariant value;
                if(auto* b = qobject_cast<QAbstractButton*>(w); b && b->isCheckable()) value = b->isChecked();
                else if(auto* c = qobject_cast<QComboBox*>(w)) value = c->currentText();
                else if(auto* s = qobject_cast<QSpinBox*>(w)) value = s->value();
                else if(auto* d = qobject_cast<QDoubleSpinBox*>(w)) value = d->value();
                else if(auto* l = qobject_cast<QLineEdit*>(w); l && !l->isReadOnly() && !qobject_cast<QAbstractSpinBox*>(l->parentWidget()) && !qobject_cast<QComboBox*>(l->parentWidget())) value = l->text();
                else continue;
                if(w->objectName().isEmpty()) { if(unnamed) *unnamed << QString::fromLatin1(w->metaObject()->className()); continue; }
                out.insert(w->objectName(), value.toString().toUtf8() + (w->isEnabled() ? "" : " (off)"));
            }
            auto* list = dialog->findChild<QTreeWidget*>(u"librariesList"_s);
            for(int i = 0; i < list->topLevelItemCount(); ++i) out.insert(u"library %1"_s.arg(i), (list->topLevelItem(i)->text(0) + u' ' + QString::number(list->topLevelItem(i)->checkState(0)) + list->topLevelItem(i)->text(1)).toUtf8());
            return out;
        };
        loadProfile(fresh_);
        QStringList unnamed;
        openPreferences();
        const auto factory = values(preferences_, &unnamed);
        QVERIFY2(unnamed.isEmpty(), qPrintable(u"a control without a name cannot be reloaded: "_s + unnamed.join(u' ')));
        QVERIFY(factory.size() > 45);
        loadProfile(changedText(fresh_));
        changeTheOtherStores();
        openPreferences(u"libraries"_s);
        const QStringList shown = differences(values(preferences_, nullptr), factory);
        QVERIFY2(shown.size() > 35, qPrintable(shown.join(u'\n')));
        // pending: not applied, on the pages of the .ui, of Folders and of Libraries
        control<QCheckBox>("confirmTrash")->toggle();
        control<QComboBox>("defaultViewMode")->setCurrentIndex(0);
        control<QLineEdit>("suCommand")->setText(u"pending"_s);
        auto* list = control<QTreeWidget>("librariesList");
        QCOMPARE(list->topLevelItem(1)->checkState(0), Qt::Checked);
        list->topLevelItem(1)->setCheckState(0, Qt::Unchecked);
        ask();
        confirm();
        closeNotice();
        NONE(differences(values(preferences_, nullptr), factory));
        QCOMPARE(preferences_->findChild<QStackedWidget*>(u"stackedWidget"_s)->currentWidget()->objectName(), u"librariesPage"_s);
        QCOMPARE(control<QListWidget>("listWidget")->currentRow(), preferences_->findChild<QStackedWidget*>(u"stackedWidget"_s)->currentIndex());
        click(preferences_->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply));   // Apply after it writes nothing else
        QTest::qWait(50);
        NONE(notDefault(read(conf())));
        QVERIFY(ExplorerLibraries::instance()->state() == ExplorerLibraries::State());
        QCOMPARE(keysOf(read(inProfile(u"recent-files.conf"_s))).value(u"Recent/Files"_s), QByteArray("/tmp/one, /tmp/two"));   // (the option 0 is not "clear the list")
        QCOMPARE(keysOf(read(conf())).value(u"Search/NamePatterns"_s), QByteArray("abc, def"));
    }

    void theButtonIsAtTheOtherEndOnEveryPage() {
        openPreferences();
        auto* pages = control<QListWidget>("listWidget");
        auto* buttons = preferences_->findChild<QDialogButtonBox*>();
        for(int i = 0; i < pages->count(); ++i) {
            pages->setCurrentRow(i);
            QTest::qWait(5);
            const auto rect = [](QWidget* w) { return QRect(w->mapTo(w->window(), QPoint()), w->size()); };
            QVERIFY(resetButton()->isVisible() && !resetButton()->visibleRegion().isEmpty());
            for(auto which : {QDialogButtonBox::Ok, QDialogButtonBox::Cancel, QDialogButtonBox::Apply}) QVERIFY(rect(buttons->button(which)).left() - rect(resetButton()).right() > 40);
        }
        QVERIFY(!resetButton()->isDefault() && !resetButton()->autoDefault());
        QVERIFY(buttons->button(QDialogButtonBox::Ok)->isDefault());
    }

    // ---- two processes of one profile ------------------------------------------------------------------------------------------------------
    void anotherProcessDoesNotUndoIt_data() {
        QTest::addColumn<bool>("deaf");
        QTest::newRow("it follows") << false;
        QTest::newRow("it has not noticed") << true;
    }
    void anotherProcessDoesNotUndoIt() {
        QFETCH(bool, deaf);
        if(const int fd = inotify_init1(IN_CLOEXEC); fd >= 0) ::close(fd);
        else if(!deaf) QSKIP("no inotify instance is left on this machine: no process hears of another one's changes");
        loadProfile(changedText(fresh_));
        changeTheOtherStores();
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        child.setProcessEnvironment(env);
        child.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        child.start(u"dbus-run-session"_s, {u"--"_s, QCoreApplication::applicationFilePath(), u"--child"_s, work_ + u"/c"_s});   // its own bus: a first instance too
        const auto stop = qScopeGuard([&] { child.closeWriteChannel(); if(!child.waitForFinished(5000)) { child.kill(); child.waitForFinished(2000); } });
        const auto tell = [&](const QByteArray& command) {
            child.write(command + '\n');
            QByteArray answer;
            QElapsedTimer clock;
            clock.start();
            while(!answer.startsWith("= ") && clock.elapsed() < 15000) {
                if(!child.canReadLine()) { QTest::qWait(10); continue; }
                answer = child.readLine().trimmed();
            }
            return answer.mid(2);
        };
        const QByteArray started = tell("state");
        QCOMPARE(started, QByteArray("singleClick=1 hidden=1 mode=l theme=dark recent=0"));
        if(deaf) tell("deaf");
        openWindow();
        openPreferences();
        ask();
        confirm();
        closeNotice();
        if(!deaf) QTRY_COMPARE_WITH_TIMEOUT(tell("state"), QByteArray("singleClick=0 hidden=0 mode=details theme=system recent=1"), 8000);
        else QCOMPARE(tell("state"), started);
        tell("choose");   // an option of its own, and a save of everything it holds
        const auto now = keysOf(read(conf()));
        QCOMPARE(now.value(u"Behavior/ConfirmTrash"_s), QByteArray(deaf ? "false" : "true"));
        QStringList left = notDefault(read(conf()));
        left.removeIf([](const QString& line) { return line.startsWith(u"Behavior/ConfirmTrash:"_s); });
        NONE(left);
        tell("quit");
        QVERIFY(child.waitForFinished(8000));
        left = notDefault(read(conf()));   // the save at the end
        left.removeIf([](const QString& line) { return line.startsWith(u"Behavior/ConfirmTrash:"_s); });
        NONE(left);
        if(!deaf) QCOMPARE(keysOf(read(inProfile(u"home.conf"_s))).value(u"Privacy/ShowRecentFiles"_s), QByteArray("true"));
    }

    // ---- the texts -------------------------------------------------------------------------------------------------------------------------
    void theTextsFit_data() {
        QTest::addColumn<QString>("lang");
        for(const char* l : {"pt_BR", "en", "de", "ru"}) QTest::newRow(l) << QString::fromLatin1(l);
    }
    void theTextsFit() {
        QFETCH(QString, lang);
        // The catalogues of German and Russian get these texts with the next batch of translations: until then their length is tried with these.
        class Stub : public QTranslator {
        public:
            QHash<QString, QString> texts;
            bool isEmpty() const override { return false; }
            QString translate(const char* context, const char* source, const char*, int) const override {
                return QByteArray(context) == "PCManFM::ExplorerResetDefaults" || QByteArray(context) == "PCManFM::PreferencesDialog" ? texts.value(QString::fromUtf8(source).left(24)) : QString();
            }
        } stub;
        if(lang == u"de"_s) stub.texts = {
            {u"Redefinir tudo…"_s, u"Alles zurücksetzen…"_s}, {u"Redefinir tudo"_s, u"Alles zurücksetzen"_s}, {u"Redefinir"_s, u"Zurücksetzen"_s}, {u"Cancelar"_s, u"Abbrechen"_s},
            {u"Voltar todas as opções ao padrão?"_s.left(24), u"Alle Optionen auf die Standardwerte zurücksetzen?"_s},
            {u"Volta ao padrão: tudo o que está"_s.left(24), u"Zurückgesetzt wird alles in den Einstellungen und in den Ordneroptionen, etwa Design, Symbole, Bereiche und die Darstellung der Bibliotheken.\n\nUnverändert bleiben: Sprache, Ihre Dateien, Favoriten und angeheftete Ordner, zuletzt verwendete Elemente, bereits heruntergeladene Symbole, der Standard-Dateimanager und die Integration in andere Anwendungen.\n\nZuvor wird eine Kopie der aktuellen Einstellungen gespeichert."_s},
            {u"Também esquecer a exibição de cada pasta"_s.left(24), u"Auch die Ansichtseinstellungen der einzelnen Ordner vergessen"_s},
            {u"Também apagar as personalizações"_s.left(24), u"Auch die benutzerdefinierten Anpassungen des Kontextmenüs löschen"_s},
            {u"Todas as opções voltaram"_s.left(24), u"Alle Optionen wurden auf die Standardwerte zurückgesetzt."_s},
            {u"A cópia das configurações"_s.left(24), u"Die Kopie der vorherigen Einstellungen befindet sich in:\n%1"_s},
            {u"Os cantos da janela, os nomes"_s.left(24), u"Die Fensterecken, die vollständigen Dateinamen und die Abblendung ausgeblendeter Elemente ändern sich erst nach einem Neustart des Programms vollständig."_s}};
        if(lang == u"ru"_s) stub.texts = {
            {u"Redefinir tudo…"_s, u"Сбросить все настройки…"_s}, {u"Redefinir tudo"_s, u"Сброс всех настроек"_s}, {u"Redefinir"_s, u"Сбросить"_s}, {u"Cancelar"_s, u"Отмена"_s},
            {u"Voltar todas as opções ao padrão?"_s.left(24), u"Вернуть всем параметрам значения по умолчанию?"_s},
            {u"Volta ao padrão: tudo o que está"_s.left(24), u"Будет сброшено всё, что находится в настройках и параметрах папок: тема, значки, панели и отображение библиотек.\n\nНе изменятся: язык, ваши файлы, избранное и закреплённые папки, недавние элементы, уже загруженные значки, файловый менеджер по умолчанию и интеграция с другими приложениями.\n\nПеред сбросом сохраняется копия текущих настроек."_s},
            {u"Também esquecer a exibição de cada pasta"_s.left(24), u"Также забыть параметры отображения каждой папки"_s},
            {u"Também apagar as personalizações"_s.left(24), u"Также удалить пользовательские настройки контекстного меню"_s},
            {u"Todas as opções voltaram"_s.left(24), u"Всем параметрам возвращены значения по умолчанию."_s},
            {u"A cópia das configurações"_s.left(24), u"Копия прежних настроек находится здесь:\n%1"_s},
            {u"Os cantos da janela, os nomes"_s.left(24), u"Углы окна, полные имена файлов и затенение скрытых элементов полностью изменятся только после перезапуска программы."_s}};
        QTranslator translator;
        const auto restore = qScopeGuard([&] { QCoreApplication::removeTranslator(&stub); QCoreApplication::removeTranslator(&translator); });
        {
            QVERIFY(translator.load(QStringLiteral(APP_QM_DIR "/pcmanfm-qt_") + lang + u".qm"_s));
            QCoreApplication::installTranslator(&translator);
            if(!stub.texts.isEmpty()) QCoreApplication::installTranslator(&stub);
        }
        const QFont font = QApplication::font();
        const auto back = qScopeGuard([&] { QApplication::setFont(font); });
        customizeMenu();
        openWindow();
        if(const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", u"1"_s).toDouble(); scale != 1.0) {
            QFont big = QApplication::font();
            big.setPointSizeF(9 * scale);
            QApplication::setFont(big);
        }
        for(const bool dark : {true, false}) {
            QApplication::setPalette(scheme(dark));
            openPreferences();
            QStringList problems;
            const auto audit = [&](QWidget* w, const QString& name) {
                TextFit::Audit a(name);
                a.run(w);
                for(const auto& issue : a.issues()) problems << issue.str();
                for(const auto& limited : a.limited()) if(name != u"preferences"_s || limited.widget.contains(u"resetEverything"_s)) problems << limited.str();
                QVERIFY(a.checked() > 1);
            };
            if(lang != u"pt_BR"_s) QVERIFY(!resetButton()->text().contains(u"Redefinir"_s));
            audit(preferences_, u"preferences"_s);
            ask();
            audit(question(), u"question"_s);
            // the boxes are whole, between the text and the buttons, and do not touch each other
            const auto* panel = question()->panel();
            auto* first = question()->findChild<QCheckBox*>(u"resetFolderViews"_s);
            auto* second = question()->findChild<QCheckBox*>(u"resetContextMenu"_s);
            const auto rect = [panel](QWidget* w) { return QRect(w->mapTo(panel, QPoint()), w->size()); };
            QVERIFY(panel->frameRect().contains(rect(first)) && panel->frameRect().contains(rect(second)));
            QVERIFY(rect(first).top() > rect(panel->informativeLabel()).bottom());
            QVERIFY(rect(second).top() > rect(first).bottom());
            QVERIFY(rect(second).bottom() < panel->footerRect().top());
            if(const QString shots = qEnvironmentVariable("RESET_SHOTS"); !shots.isEmpty()) {
                const QString tail = u"-%1-%2.png"_s.arg(lang, dark ? u"dark"_s : u"light"_s);
                preferences_->grab().save(shots + u"/preferences"_s + tail);
                question()->grab().save(shots + u"/question"_s + tail);
            }
            QTest::keyClick(question()->windowHandle(), Qt::Key_Escape);
            QTRY_VERIFY(!question());
            for(const bool done : {true, false}) {
                std::unique_ptr<ExplorerMessageBox> said(ExplorerResetDefaults::createNotice({done, inProfile(u"backup-20261226-130500"_s), u"x"_s, true}, preferences_));
                said->show();
                QTest::qWait(30);
                if(done) audit(said.get(), u"notice"_s);
                if(const QString shots = qEnvironmentVariable("RESET_SHOTS"); done && !shots.isEmpty()) said->grab().save(shots + u"/notice-%1-%2.png"_s.arg(lang, dark ? u"dark"_s : u"light"_s));
            }
            QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
            delete preferences_;
        }
    }
};

// Another process of the profile.
static int runChild(Application& application, const QString& folder) {
    ExplorerTheme::apply(application.settings().themePreference());
    auto* window = new MainWindow(Fm::FilePath::fromLocalPath(QFile::encodeName(folder).constData()));
    window->resize(900, 500);
    window->show();
    QTest::qWait(300);
    QSocketNotifier input(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&input, &QSocketNotifier::activated, &application, [&] {
        std::string line;
        if(!std::getline(std::cin, line)) { application.exit(0); return; }
        Settings& s = application.settings();
        if(line == "deaf") QObject::disconnect(ExplorerQuickAccess::instance(), &ExplorerQuickAccess::settingsFileChanged, nullptr, nullptr);
        if(line == "choose") { s.setConfirmTrash(!s.confirmTrash()); s.save(); }
        if(line == "quit") { std::cout << "= bye" << std::endl; s.save(); ExplorerHomeStore::instance()->flushNow(); application.exit(0); return; }
        std::cout << "= singleClick=" << s.singleClick() << " hidden=" << window->currentPage()->showHidden() << " mode=" << window->currentPage()->nearestExplorerViewModeId()
                  << " theme=" << ExplorerTheme::toString(s.themePreference()).toStdString() << " recent=" << ExplorerHomeStore::instance()->showRecent() << std::endl;
    });
    return QCoreApplication::exec();   // (the one of the application reads the command line and loads its profile)
}

int main(int argc, char** argv) {
    const bool child = argc > 2 && qstrcmp(argv[1], "--child") == 0;
    std::unique_ptr<QTemporaryDir> home;
    if(!child) {
        home = std::make_unique<QTemporaryDir>(QDir::tempPath() + u"/reset-XXXXXX"_s);
        if(!home->isValid()) return 2;
        qputenv("HOME", home->path().toUtf8());
        for(const auto& [name, dir] : {std::pair{"XDG_CONFIG_HOME", "/.config"}, {"XDG_CACHE_HOME", "/.cache"}, {"XDG_DATA_HOME", "/.local/share"}, {"XDG_STATE_HOME", "/.local/state"}}) qputenv(name, (home->path() + QLatin1String(dir)).toUtf8());
        for(const char* d : {"Downloads", "Documents", "Pictures", "Music", "Videos", "Desktop"}) QDir().mkpath(home->path() + u'/' + QLatin1String(d));
    }
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("EXPLORERQT_LANG", "system");   // the source language (Portuguese)
    qunsetenv("LANGUAGE");
    int one = 1;
    PCManFM::Application app(child ? one : argc, argv);
    app.init();
    app.settings().load(kProfile);
    Fm::FolderConfig::init(QFile::encodeName(inProfile(u"dir-settings.conf"_s)).constData());
    app.setQuitOnLastWindowClosed(false);
    if(child) return runChild(app, QString::fromLocal8Bit(argv[2]));
    ResetDefaultsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_resetdefaults.moc"
