// SPDX-License-Identifier: GPL-2.0-or-later
// "Send to > Compressed (zipped) folder" and "Compress to > ZIP file" make "<first item>.zip" beside the items with the app's own zip code
// (the system zip tool), whatever archiver Preferences names. Found on a clean Ubuntu 24.04 with 0.3.1: the default Archiver=file-roller was not
// installed (the package recommends zip, not file-roller) and the Send to row did nothing at all, without a word.
// The process PATH holds only a link to zip (no file-roller); the archives are read back with Python's zipfile.
#include "application.h"
#include "explorercontextmenu.h"
#include "explorerzip.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QAbstractItemView>
#include <QAction>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <functional>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QString plain(QString s) { return s.remove(QLatin1Char('&')); }
QString g_binWithZip, g_binEmpty, g_binFakeRoller;   // PATH variants made by main()

// Names stored in the archive (Python's zipfile; testzip() checks every CRC), or an error text.
QStringList zipNames(const QString& zip, QString* error) {
    QProcess p;
    p.start(u"/usr/bin/python3"_s, {u"-c"_s, u"import sys,zipfile\nz=zipfile.ZipFile(sys.argv[1])\nassert z.testzip() is None\nsys.stdout.buffer.write('\\n'.join(sorted(z.namelist())).encode())"_s, zip});
    if(!p.waitForFinished(20000) || p.exitCode() != 0) { *error = QString::fromUtf8(p.readAllStandardError()); return {}; }
    return QString::fromUtf8(p.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}
QStringList entries(const QString& dir) { return QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name); }
bool writeFile(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}
QMessageBox* visibleBox(const char* name) {
    for(QWidget* w : QApplication::topLevelWidgets())
        if(auto* b = qobject_cast<QMessageBox*>(w); b && b->isVisible() && b->objectName() == QLatin1String(name)) return b;
    return nullptr;
}
}  // namespace

class SendZipTest : public QObject {
    Q_OBJECT
    QTemporaryDir* root_ = nullptr;
    static Settings& settings() { return static_cast<Application*>(qApp)->settings(); }
    static Fm::FilePath path(const QString& name) { return Fm::FilePath::fromLocalPath(QFile::encodeName(name).constData()); }
    static QModelIndex childIndex(TabPage* page, const QString& name) {
        const auto* model = page->folderView()->model();
        for(int i = 0; i < model->rowCount(); ++i)
            if(model->index(i, 0).data().toString() == name) return model->index(i, 0);
        return {};
    }
    static QAction* find(QMenu* m, const QString& text) {
        for(QAction* a : m->actions()) if(plain(a->text()) == text) return a;
        return nullptr;
    }
    // Real right click on a selection (the first name is under the pointer); `inspect` runs inside the popup.
    static void rightClickMany(MainWindow& w, const QStringList& names, const std::function<void(QMenu*)>& inspect) {
        auto* page = w.currentPage();
        auto* fv = page->folderView();
        auto* cv = fv->childView();
        for(const QString& n : names) QTRY_VERIFY2(childIndex(page, n).isValid(), qPrintable(n));
        const auto idx = childIndex(page, names.value(0));
        cv->clearSelection();
        cv->setCurrentIndex(idx);
        for(int i = 1; i < names.size(); ++i)
            cv->selectionModel()->select(childIndex(page, names.at(i)), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        const QPoint vp = cv->visualRect(idx).center();
        QTRY_VERIFY(fv->folderInfo());
        bool got = false;
        QTimer poll;
        poll.setInterval(10);
        QObject::connect(&poll, &QTimer::timeout, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m || !m->isVisible()) return;
            poll.stop();
            got = true;
            inspect(m);
            if(m->isVisible()) m->close();
        });
        QTimer guard;
        guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, [&] { if(auto* m = QApplication::activePopupWidget()) m->close(); });
        guard.start(8000);
        poll.start();
        const QPoint pos = cv->viewport()->mapTo(fv, vp);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, fv->mapToGlobal(pos));
        QApplication::sendEvent(fv, &ev);
        QVERIFY2(got, "no popup menu appeared on right click");
    }
    // Classic menu > Enviar para > Pasta compactada, on `names` in `dir`.
    void sendToCompressed(const QString& dir, const QStringList& names, bool* found) {
        settings().setClassicContextMenu(true);
        *found = false;
        MainWindow w(path(dir));
        w.show();
        rightClickMany(w, names, [&](QMenu* m) {
            QAction* sendTo = find(m, u"Enviar para"_s);
            QVERIFY(sendTo && sendTo->menu());
            ExplorerContextMenu::fillLazyMenus(sendTo->menu());
            QAction* zip = sendTo->menu()->findChild<QAction*>(u"explorerSendToCompress"_s);
            QVERIFY(zip);
            QCOMPARE(plain(zip->text()), u"Pasta compactada"_s);
            *found = true;
            zip->trigger();
        });
        // the archive is selected and its name editor opens, like Windows (only when the window still shows the folder)
        if(QTest::currentTestFailed()) return;
        QTRY_VERIFY_WITH_TIMEOUT(!entries(dir).filter(QRegularExpression(u"\\.zip$"_s)).isEmpty(), 15000);
        lastSelection_.clear();
        auto* page = w.currentPage();
        QTRY_VERIFY_WITH_TIMEOUT(!page->selectedFiles().empty() && QString::fromStdString(page->selectedFiles().front()->name()).endsWith(u".zip"_s), 5000);
        for(const auto& f : page->selectedFiles()) lastSelection_ << QString::fromStdString(f->name());
        lastEditing_ = false;   // the name editor (a line/text edit on the viewport) is open
        for(QWidget* e : page->folderView()->childView()->viewport()->findChildren<QWidget*>())
            if(e->isVisible() && QByteArray(e->metaObject()->className()).contains("Edit")) lastEditing_ = true;
        QVERIFY2(lastEditing_, "the name editor of the new archive is not open");
    }
    QStringList lastSelection_;
    bool lastEditing_ = false;

private Q_SLOTS:
    void initTestCase() {
        root_ = new QTemporaryDir(QDir::tempPath() + u"/sz-XXXXXX"_s);
        QVERIFY(root_->isValid());
        // the default settings still name file-roller, and it is NOT on PATH: Send to must not need it
        // the default settings.conf of a new profile (Settings::loadFile: Archiver=file-roller)
        if(settings().archiver().isEmpty()) settings().setArchiver(u"file-roller"_s);
        QCOMPARE(settings().archiver(), u"file-roller"_s);
        QVERIFY(Fm::Archiver::defaultArchiver() && Fm::Archiver::defaultArchiver()->canCreateArchive());
        QVERIFY(QStandardPaths::findExecutable(u"file-roller"_s).isEmpty());
        QVERIFY(!QStandardPaths::findExecutable(u"zip"_s).isEmpty());
    }
    void cleanupTestCase() { delete root_; }
    void cleanup() {
        qputenv("PATH", g_binWithZip.toUtf8());
        for(QWidget* w : QApplication::topLevelWidgets()) if(qobject_cast<QMessageBox*>(w)) w->close();
    }

    void sendToCompressedFolderMakesAValidZip_data() {
        QTest::addColumn<QStringList>("files");       // made in a fresh folder (a/b/c: c inside b inside a)
        QTest::addColumn<QStringList>("selected");
        QTest::addColumn<QString>("archive");
        QTest::addColumn<QStringList>("stored");
        QTest::newRow("one file") << QStringList{u"a.txt"_s} << QStringList{u"a.txt"_s} << u"a.zip"_s << QStringList{u"a.txt"_s};
        QTest::newRow("two files") << QStringList{u"b 1.txt"_s, u"c.txt"_s, u"left out.txt"_s} << QStringList{u"b 1.txt"_s, u"c.txt"_s}
                                   << u"b 1.zip"_s << QStringList{u"b 1.txt"_s, u"c.txt"_s};
        QTest::newRow("folder with subfolders") << QStringList{u"Pasta X/sub/inner/f.txt"_s, u"Pasta X/g.txt"_s} << QStringList{u"Pasta X"_s}
                                                << u"Pasta X.zip"_s
                                                << QStringList{u"Pasta X/"_s, u"Pasta X/g.txt"_s, u"Pasta X/sub/"_s, u"Pasta X/sub/inner/"_s, u"Pasta X/sub/inner/f.txt"_s};
        QTest::newRow("hostile names") << QStringList{u"-r"_s, u"$(touch PWNED)"_s, u"quo\"te 'x'.txt"_s, u"ação ü ✓.txt"_s, u"*"_s}
                                       << QStringList{u"-r"_s, u"$(touch PWNED)"_s, u"quo\"te 'x'.txt"_s, u"ação ü ✓.txt"_s, u"*"_s}
                                       << QString() << QStringList{u"$(touch PWNED)"_s, u"*"_s, u"-r"_s, u"ação ü ✓.txt"_s, u"quo\"te 'x'.txt"_s};
    }
    void sendToCompressedFolderMakesAValidZip() {
        QFETCH(QStringList, files);
        QFETCH(QStringList, selected);
        QFETCH(QString, archive);
        QFETCH(QStringList, stored);
        const QString dir = root_->filePath(QString::fromLatin1(QTest::currentDataTag()).replace(QLatin1Char(' '), QLatin1Char('_')));
        for(const QString& f : files) QVERIFY(writeFile(dir + QLatin1Char('/') + f, f.toUtf8()));
        const QStringList before = entries(dir);
        bool found = false;
        sendToCompressed(dir, selected, &found);
        QVERIFY2(found, "no Send to > Compressed folder row");
        if(QTest::currentTestFailed()) return;
        QStringList after = entries(dir);
        if(archive.isEmpty()) {   // the name comes from the first item of the selection; any selected stem, but only one archive
            for(const QString& s : selected) if(after.contains(QFileInfo(s).completeBaseName() + u".zip"_s)) archive = QFileInfo(s).completeBaseName() + u".zip"_s;
            QVERIFY2(!archive.isEmpty(), qPrintable(after.join(u'|')));
        }
        QStringList expected = before;
        expected << archive;
        expected.sort();
        QCOMPARE(after, expected);   // the archive, nothing else (no staging folder left, no PWNED)
        QString error;
        QStringList names = zipNames(dir + QLatin1Char('/') + archive, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        stored.sort();
        QCOMPARE(names, stored);
        QCOMPARE(lastSelection_, QStringList{archive});
    }

    void aTakenNameGetsTheNextNumber() {
        const QString dir = root_->filePath(u"taken"_s);
        QVERIFY(writeFile(dir + u"/n.txt"_s, "n"));
        QVERIFY(writeFile(dir + u"/n.zip"_s, "not mine"));
        QVERIFY(QFile::link(u"/nonexistent-target"_s, dir + u"/n (2).zip"_s));   // a dangling link takes the name too
        bool found = false;
        sendToCompressed(dir, {u"n.txt"_s}, &found);
        QVERIFY(found);
        QTRY_VERIFY(QFileInfo::exists(dir + u"/n (3).zip"_s));
        QFile old(dir + u"/n.zip"_s);
        QVERIFY(old.open(QIODevice::ReadOnly));
        QCOMPARE(old.readAll(), QByteArray("not mine"));   // never replaced
        QString error;
        QCOMPARE(zipNames(dir + u"/n (3).zip"_s, &error), QStringList{u"n.txt"_s});
        QCOMPARE(ExplorerZip::freeArchiveName(dir, u"n.txt"_s, false), u"n (4).zip"_s);
        QCOMPARE(ExplorerZip::freeArchiveName(dir, u"x.zip"_s, false), u"x.zip.zip"_s);
        QCOMPARE(ExplorerZip::freeArchiveName(dir, u"d.e"_s, true), u"d.e.zip"_s);
    }

    void withoutZipItSaysSoAndCreatesNothing() {
        const QString dir = root_->filePath(u"nozip"_s);
        QVERIFY(writeFile(dir + u"/a.txt"_s, "a"));
        settings().setClassicContextMenu(true);
        MainWindow w(path(dir));
        w.show();
        qputenv("PATH", g_binEmpty.toUtf8());
        bool found = false;
        rightClickMany(w, {u"a.txt"_s}, [&](QMenu* m) {
            QAction* sendTo = find(m, u"Enviar para"_s);
            QVERIFY(sendTo && sendTo->menu());
            ExplorerContextMenu::fillLazyMenus(sendTo->menu());
            if(auto* zip = sendTo->menu()->findChild<QAction*>(u"explorerSendToCompress"_s)) { found = true; zip->trigger(); }
        });
        QVERIFY(found);
        QMessageBox* box = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((box = visibleBox("explorerZipError")), 5000);
        QVERIFY2(box->text().contains(u"zip"_s) && box->text().contains(u"Instale"_s), qPrintable(box->text()));
        QCOMPARE(box->parentWidget(), &w);   // owned by the window, not by a view that may go first
        QTest::qWait(300);
        QCOMPARE(entries(dir), QStringList{u"a.txt"_s});
        box->close();
    }

    // Modern (Windows 11) menu: Compactar para > Arquivo ZIP (same code as the command bar) and, for a file, Enviar para > Pasta compactada.
    void modernMenuRowsZipToo() {
        const QString dir = root_->filePath(u"modern"_s);
        QVERIFY(writeFile(dir + u"/m.txt"_s, "m"));
        QVERIFY(writeFile(dir + u"/s.txt"_s, "s"));
        settings().setClassicContextMenu(false);
        MainWindow w(path(dir));
        w.show();
        bool more = true, zipRow = false, sendRow = false;
        rightClickMany(w, {u"m.txt"_s}, [&](QMenu* m) {
            QAction* to = m->findChild<QAction*>(u"explorerCompressTo"_s);
            QVERIFY(to && to->menu());
            ExplorerContextMenu::fillLazyMenus(to->menu());
            more = to->menu()->findChild<QAction*>(u"explorerCompressMore"_s) != nullptr;   // file-roller is not installed: no dead row
            if(auto* zip = to->menu()->findChild<QAction*>(u"explorerCompressZip"_s)) { zipRow = true; zip->trigger(); }
        });
        QVERIFY(zipRow);
        QVERIFY2(!more, "Opções adicionais… offered although the configured archiver is not installed");
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(dir + u"/m.zip"_s), 15000);
        rightClickMany(w, {u"s.txt"_s}, [&](QMenu* m) {
            for(QAction* a : m->actions()) {
                if(!a->menu() || plain(a->text()) != u"Enviar para"_s) continue;
                ExplorerContextMenu::fillLazyMenus(a->menu());
                if(auto* zip = a->menu()->findChild<QAction*>(u"explorerSendToCompress"_s)) { sendRow = true; zip->trigger(); }
            }
        });
        QVERIFY(sendRow);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(dir + u"/s.zip"_s), 15000);
        QString error;
        QCOMPARE(zipNames(dir + u"/m.zip"_s, &error), QStringList{u"m.txt"_s});
        QCOMPARE(zipNames(dir + u"/s.zip"_s, &error), QStringList{u"s.txt"_s});
    }

    // The configured archiver counts only when its program is on PATH (a fake file-roller); when it is gone, its row tells so instead of
    // doing nothing. (Launching it is libfm's GDesktopAppInfo path, not tested here.)
    void theConfiguredArchiverIsOnlyForMoreOptions() {
        const QString dir = root_->filePath(u"roller"_s);
        QVERIFY(writeFile(dir + u"/r.txt"_s, "r"));
        qputenv("PATH", (g_binFakeRoller + QLatin1Char(':') + g_binWithZip).toUtf8());
        QVERIFY(ExplorerZip::archiverCanCreate());
        qputenv("PATH", g_binWithZip.toUtf8());
        QVERIFY(!ExplorerZip::archiverCanCreate());
        ExplorerZip::runArchiverCreate(nullptr, {path(dir + u"/r.txt"_s)});
        QMessageBox* box = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((box = visibleBox("explorerArchiverError")), 5000);
        QVERIFY2(box->text().contains(u"file-roller"_s), qPrintable(box->text()));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated(QDir::tempPath() + u"/szi-XXXXXX"_s);
    if(!isolated.isValid()) return 2;
    const auto env = [&](const char* key, const QString& suffix) {
        const auto dir = isolated.filePath(suffix);
        if(!QDir().mkpath(dir)) return false;
        return qputenv(key, dir.toUtf8());
    };
    if(!env("HOME", u"home"_s) || !env("XDG_CONFIG_HOME", u"config"_s) || !env("XDG_DATA_HOME", u"data"_s) || !env("XDG_CACHE_HOME", u"cache"_s) ||
       !env("XDG_STATE_HOME", u"state"_s) || !env("XDG_RUNTIME_DIR", u"runtime"_s)) return 2;
    if(!QFile::setPermissions(isolated.filePath(u"runtime"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return 2;
    // PATH: only zip (a clean system with the package's Recommends); an empty one; a fake file-roller that records its arguments.
    g_binWithZip = isolated.filePath(u"bin-zip"_s);
    g_binEmpty = isolated.filePath(u"bin-empty"_s);
    g_binFakeRoller = isolated.filePath(u"bin-roller"_s);
    for(const QString& d : {g_binWithZip, g_binEmpty, g_binFakeRoller}) QDir().mkpath(d);
    const QString realZip = QStandardPaths::findExecutable(u"zip"_s);
    if(realZip.isEmpty()) { fprintf(stderr, "zip is not installed\n"); return 77; }
    if(!QFile::link(realZip, g_binWithZip + u"/zip"_s)) return 2;
    {
        QFile sh(g_binFakeRoller + u"/file-roller"_s);
        if(!sh.open(QIODevice::WriteOnly)) return 2;
        sh.write("#!/bin/sh\nd=$(/usr/bin/dirname \"$0\")\nprintf '%s\\n' \"$@\" > \"$d/roller-args.tmp\" && /usr/bin/mv \"$d/roller-args.tmp\" \"$d/roller-args.txt\"\n");   // PATH has no coreutils
        sh.close();
        QFile::setPermissions(sh.fileName(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    qputenv("PATH", g_binWithZip.toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray(QByteArray("unix:path=") + isolated.filePath(u"no-bus"_s).toUtf8()));
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(u"folders.conf"_s).toUtf8().constData());
    SendZipTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_sendzip.moc"
