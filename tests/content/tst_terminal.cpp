// SPDX-License-Identifier: GPL-2.0-or-later
// Debug 6 (QA2 F2): "Abrir no Terminal" with a terminal that is not installed (the profile default "xterm") starts another installed emulator
// instead, never rewrites the setting, ignores relative PATH entries, and says so in a box when nothing exists. Fake programs in a private
// PATH record how they were started: no real terminal is ever executed (XDG_DATA_DIRS hides the desktop entries of the machine).
//
// p13 (open in the folder): the terminal starts IN the folder the command was given for, also when the emulator ignores the directory it
// inherits (win11terminal behind x-terminal-emulator: it needs `-d <folder>`), from every entry point of the window (Tools/F4, background
// menu classic + modern, folder item menu, mixed selection, navigation pane), with folder names a shell would mangle. Recorders write
// argv[0], `pwd -P`, $PWD and every argument NUL-separated, so the comparison is byte for byte.
#include "application.h"
#include "explorerterminal.h"
#include "launcher.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/sidepane.h>
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
struct Record {
    QString argv0, cwd, pwd;
    QStringList args;
};
struct MenuProbe : View {
    using View::prepareFileMenu;
    using View::prepareFolderMenu;
};
QString plain(QString t) { return t.remove(QLatin1Char('&')); }
}   // namespace

class TerminalTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_{u"/dev/shm/tt-XXXXXX"_s};
    QString marks_;
    QString home_;
    QString recs_;   // where the p13 recorders write (one file per started process)

    // a private bin dir holding fake programs `names` (each records its own name, the folder it started in and its arguments)
    QString makeBin(const QString& tag, const QStringList& names) {
        const QString dir = root_.path() + u"/bin-"_s + tag;
        QDir().mkpath(dir);
        for(const QString& n : names) {
            QFile f(dir + u'/' + n);
            if(!f.open(QIODevice::WriteOnly)) return QString();
            f.write("#!/bin/sh\nprintf '%s\\n' \"$PWD\" \"$@\" > \"$W42_MARKS/${0##*/}\"\n");
            f.close();
            f.setPermissions(QFileDevice::Permissions(0755) | QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        }
        return dir;
    }
    QStringList marked() const { return QDir(marks_).entryList(QDir::Files, QDir::Name); }
    void clearMarks() { for(const QString& f : marked()) QFile::remove(marks_ + u'/' + f); }
    // opens the terminal of the folder `home_` and answers the box (when one comes) after noting its text
    QString run(const QString& configured, const QString& path) { return runIn(configured, path, fp(home_)); }
    QString runIn(const QString& configured, const QString& path, const Fm::FilePath& folder) {
        qputenv("PATH", path.toLocal8Bit());
        app()->settings().setTerminal(configured);
        QString boxText;
        QTimer poll;
        poll.setInterval(20);
        connect(&poll, &QTimer::timeout, &poll, [&] {
            if(auto* m = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { boxText = m->text(); m->accept(); }
        });
        poll.start();
        app()->openFolderInTerminal(folder);
        poll.stop();
        return boxText;
    }
    static Application* app() { return static_cast<Application*>(QCoreApplication::instance()); }

    // ---- p13 recorders ----
    // an executable script `file` recording how it was started into $P13_RECS/<its name>.<pid>
    static bool writeRecorder(const QString& file) {
        QDir().mkpath(QFileInfo(file).path());
        QFile f(file);
        if(!f.open(QIODevice::WriteOnly)) return false;
        const QByteArray name = QFileInfo(file).fileName().toUtf8();
        f.write("#!/bin/sh\nr=\"$P13_RECS/" + name + ".$$\"\nprintf '%s\\0' \"$0\" \"$(pwd -P)\" \"$PWD\" \"$@\" > \"$r.tmp\" && /bin/mv \"$r.tmp\" \"$r\"\n");
        f.close();
        return f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
    }
    // bin dir with recorders `names` plus the Debian layout bin/x-terminal-emulator -> alt/x-terminal-emulator -> real/win11terminal
    QString makeRecBin(const QString& tag, const QStringList& names) {
        const QString base = root_.path() + u"/rec-"_s + tag;
        const QString bin = base + u"/bin"_s;
        QDir().mkpath(bin);
        for(const QString& n : names) {
            if(!writeRecorder(bin + u'/' + n)) return QString();
        }
        if(!writeRecorder(base + u"/real/win11terminal"_s)) return QString();
        QDir().mkpath(base + u"/alt"_s);
        QFile::link(base + u"/real/win11terminal"_s, base + u"/alt/x-terminal-emulator"_s);
        QFile::link(u"../alt/x-terminal-emulator"_s, bin + u"/x-terminal-emulator"_s);
        return bin;
    }
    QStringList recFiles() const { return QDir(recs_).entryList(QDir::Files, QDir::Name).filter(QRegularExpression(u"\\.[0-9]+$"_s)); }
    void clearRecs() { for(const QString& f : QDir(recs_).entryList(QDir::Files)) QFile::remove(recs_ + u'/' + f); }
    QList<Record> records() const {
        QList<Record> out;
        for(const QString& name : recFiles()) {
            QFile f(recs_ + u'/' + name);
            if(!f.open(QIODevice::ReadOnly)) continue;
            QList<QByteArray> parts = f.readAll().split('\0');
            if(!parts.isEmpty() && parts.last().isEmpty()) parts.removeLast();
            if(parts.size() < 3) continue;
            Record r;
            r.argv0 = QString::fromUtf8(parts.takeFirst());
            r.cwd = QString::fromUtf8(parts.takeFirst());
            r.pwd = QString::fromUtf8(parts.takeFirst());
            for(const QByteArray& a : parts) r.args << QString::fromUtf8(a);
            out << r;
        }
        return out;
    }
    // waits for `n` started recorders (and a moment for an unexpected extra one)
    QList<Record> waitRecords(int n) {
        for(int i = 0; i < 250 && recFiles().size() < n; ++i) QTest::qWait(20);
        QTest::qWait(100);
        return records();
    }
    static QString canon(const QString& p) { return QFileInfo(p).canonicalFilePath(); }
    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    static std::shared_ptr<const Fm::FileInfo> infoOf(const QString& file) {
        const Fm::FilePath path = fp(file);
        GFileInfo* gi = g_file_query_info(path.gfile().get(), "standard::*,unix::*,access::*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
        if(!gi) return {};
        return std::make_shared<const Fm::FileInfo>(Fm::GFileInfoPtr(gi, false), path, path.parent());
    }
    static Fm::FileInfoList infos(const QStringList& files) {
        Fm::FileInfoList l;
        for(const QString& f : files) l.push_back(infoOf(f));
        return l;
    }
    // a main window showing `dir`, its folder loaded
    std::unique_ptr<MainWindow> openWindow(const QString& dir) {
        std::unique_ptr<MainWindow> w(new MainWindow(fp(dir)));
        w->resize(900, 600);
        w->show();
        if(!QTest::qWaitForWindowExposed(w.get())) return w;
        for(int i = 0; i < 300 && !(w->currentPage() && w->currentPage()->folder() && w->currentPage()->folder()->isLoaded()); ++i) QTest::qWait(20);
        QTest::qWait(50);
        return w;
    }
    static QAction* terminalAction(QMenu* menu) {
        for(QAction* a : menu->findChildren<QAction*>()) {
            if(plain(a->text()) == u"Abrir no Terminal"_s && a->isVisible()) return a;
        }
        return nullptr;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        marks_ = root_.path() + u"/marks"_s;
        home_ = root_.path() + u"/folder"_s;
        recs_ = root_.path() + u"/recs"_s;
        QVERIFY(QDir().mkpath(marks_) && QDir().mkpath(home_) && QDir().mkpath(recs_));
        qputenv("W42_MARKS", marks_.toLocal8Bit());
        qputenv("P13_RECS", recs_.toLocal8Bit());
        QVERIFY(QDir::setCurrent(root_.path()));   // never a folder of a test: a directory inherited instead of the right one would show
    }
    void init() { clearMarks(); clearRecs(); }

    void theFirstInstalledFallbackIsStartedWhenTheConfiguredOneIsMissing() {
        const QString bin = makeBin(u"a"_s, {u"gnome-terminal"_s, u"kitty"_s});
        QVERIFY(!bin.isEmpty());
        QVERIFY(run(u"xterm"_s, bin).isEmpty());   // no box
        QTRY_VERIFY_WITH_TIMEOUT(marked() == QStringList{u"gnome-terminal"_s}, 10000);
        QFile f(marks_ + u"/gnome-terminal"_s);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY2(f.readAll().startsWith(QByteArray(home_.toLocal8Bit() + '\n')), "it starts in the folder");
        QCOMPARE(app()->settings().terminal(), u"xterm"_s);   // what the user configured is not rewritten
    }
    void theConfiguredTerminalWinsWhenItExists() {
        const QString bin = makeBin(u"b"_s, {u"xterm"_s, u"gnome-terminal"_s, u"x-terminal-emulator"_s});
        QVERIFY(run(u"xterm"_s, bin).isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(marked() == QStringList{u"xterm"_s}, 10000);
        QTest::qWait(200);
        QCOMPARE(marked(), QStringList{u"xterm"_s});
    }
    void theFallbackListIsWalkedInTheDocumentedOrder_data() {
        QTest::addColumn<QStringList>("installed");
        QTest::addColumn<QString>("expected");
        const QStringList order = explorerFallbackTerminals();
        QCOMPARE(order, (QStringList{u"x-terminal-emulator"_s, u"gnome-terminal"_s, u"konsole"_s, u"xfce4-terminal"_s, u"mate-terminal"_s, u"lxterminal"_s,
                                     u"qterminal"_s, u"alacritty"_s, u"kitty"_s, u"xterm"_s}));
        for(int i = 0; i < order.size(); ++i) QTest::newRow(qPrintable(order.at(i))) << QStringList(order.mid(i)) << order.at(i);
        QTest::newRow("none") << QStringList() << QString();
    }
    void theFallbackListIsWalkedInTheDocumentedOrder() {
        QFETCH(QStringList, installed);
        QFETCH(QString, expected);
        const QString bin = makeBin(u"order-"_s + QString::number(installed.size()), installed);
        QVERIFY(QDir().mkpath(bin));
        QCOMPARE(explorerChooseTerminal(u"missing-terminal"_s, bin), expected);
    }
    void nothingInstalledShowsAReadableBoxAndStartsNothing() {
        const QString bin = makeBin(u"empty"_s, {});
        QVERIFY(QDir().mkpath(bin));
        const QString text = run(u"xterm"_s, bin);
        QVERIFY2(text.contains(u"terminal"_s, Qt::CaseInsensitive), qPrintable(u"box text: '"_s + text + u"'"_s));
        QVERIFY2(!text.contains(u"xterm"_s) && !text.contains(u"processo filho"_s), qPrintable(text));   // not the raw spawn error
        QTest::qWait(300);
        QVERIFY(marked().isEmpty());
        QCOMPARE(app()->settings().terminal(), u"xterm"_s);
    }
    void relativePathEntriesAreNeverSearched() {
        const QString bin = makeBin(u"rel"_s, {u"gnome-terminal"_s});
        QVERIFY(!explorerProgramExists(u"gnome-terminal"_s, u"bin-rel:.::"_s));   // relative / empty entries
        QDir::setCurrent(root_.path());
        QVERIFY(!explorerProgramExists(u"gnome-terminal"_s, u"bin-rel"_s));
        QVERIFY(explorerProgramExists(u"gnome-terminal"_s, u"/nonexistent:"_s + bin));
        QVERIFY(explorerProgramExists(bin + u"/gnome-terminal"_s, QString()));      // an absolute program needs no PATH
        QVERIFY(!explorerProgramExists(u"bin-rel/gnome-terminal"_s, QString()));    // a relative path with '/' is refused
        QVERIFY(!explorerProgramExists(QString(), bin));
        QCOMPARE(explorerResolveProgram(u"gnome-terminal"_s, u"bin-rel:"_s + bin), bin + u"/gnome-terminal"_s);
    }
    void aConfiguredCommandWithArgumentsIsJudgedByItsProgram() {
        const QString bin = makeBin(u"args"_s, {u"alacritty"_s});
        QCOMPARE(explorerChooseTerminal(u"alacritty --class x"_s, bin), u"alacritty --class x"_s);   // unchanged
        QCOMPARE(explorerChooseTerminal(u"nothere --class x"_s, bin), u"alacritty"_s);
        QCOMPARE(explorerChooseTerminal(QString(), bin), u"alacritty"_s);
    }

    // ---- p13: the terminal opens in the folder ----

    // The owner's machine: Terminal=xterm (missing) -> x-terminal-emulator -> /etc/alternatives -> win11terminal, which ignores the directory it
    // inherits and only honours -d/--working-directory (win11-like-terminal 0.9.1 src/main.cpp, src/view/terminalsession.cpp).
    void theSystemTerminalBehindXTerminalEmulatorGetsTheFolder() {
        const QString bin = makeRecBin(u"owner"_s, {});
        QVERIFY(!bin.isEmpty());
        QCOMPARE(explorerTerminalKind(bin + u"/x-terminal-emulator"_s), u"win11terminal"_s);
        QVERIFY(run(u"xterm"_s, bin).isEmpty());
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(QFileInfo(recs[0].argv0).fileName(), u"x-terminal-emulator"_s);   // the alternative itself is started, not its target
        QCOMPARE(recs[0].args, (QStringList{u"-d"_s, home_}));
        QCOMPARE(recs[0].cwd, canon(home_));
        QCOMPARE(recs[0].pwd, home_);
        QCOMPARE(app()->settings().terminal(), u"xterm"_s);
    }
    void eachKnownTerminalGetsItsOwnFolderOption_data() {
        QTest::addColumn<QString>("program");
        QTest::addColumn<QStringList>("expected");
        const QString d = u"<dir>"_s;
        QTest::newRow("win11terminal") << u"win11terminal"_s << QStringList{u"-d"_s, d};
        QTest::newRow("gnome-terminal") << u"gnome-terminal"_s << QStringList{u"--working-directory=<dir>"_s};
        QTest::newRow("konsole") << u"konsole"_s << QStringList{u"--workdir"_s, d};
        QTest::newRow("xfce4-terminal") << u"xfce4-terminal"_s << QStringList{u"--working-directory=<dir>"_s};
        QTest::newRow("mate-terminal") << u"mate-terminal"_s << QStringList{u"--working-directory=<dir>"_s};
        QTest::newRow("lxterminal") << u"lxterminal"_s << QStringList{u"--working-directory=<dir>"_s};
        QTest::newRow("qterminal") << u"qterminal"_s << QStringList{u"-w"_s, d};
        QTest::newRow("alacritty") << u"alacritty"_s << QStringList{u"--working-directory"_s, d};
        QTest::newRow("kitty") << u"kitty"_s << QStringList{u"--directory"_s, d};
        QTest::newRow("terminator") << u"terminator"_s << QStringList{u"--working-directory=<dir>"_s};
        QTest::newRow("tilix") << u"tilix"_s << QStringList{u"-w"_s, d};
        // these start in the directory they inherit: only the working directory is given
        QTest::newRow("xterm") << u"xterm"_s << QStringList{};
        QTest::newRow("urxvt") << u"urxvt"_s << QStringList{};
        QTest::newRow("st") << u"st"_s << QStringList{};
        QTest::newRow("gnome-terminal.wrapper") << u"gnome-terminal.wrapper"_s << QStringList{};
        QTest::newRow("unknown") << u"my-own-term"_s << QStringList{};
    }
    void eachKnownTerminalGetsItsOwnFolderOption() {
        QFETCH(QString, program);
        QFETCH(QStringList, expected);
        const QString bin = makeRecBin(u"kind-"_s + program, {program});
        QVERIFY(!bin.isEmpty());
        for(QString& e : expected) e.replace(u"<dir>"_s, home_);
        QVERIFY(run(program, bin).isEmpty());
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(QFileInfo(recs[0].argv0).fileName(), program);
        QCOMPARE(recs[0].args, expected);
        QCOMPARE(recs[0].cwd, canon(home_));   // every terminal also starts in the folder
        QCOMPARE(recs[0].pwd, home_);
    }
    void folderNamesReachTheTerminalUnchanged_data() {
        QTest::addColumn<QString>("name");
        QTest::newRow("space") << u"My Projects"_s;
        QTest::newRow("accents") << u"Ações é ñ ü"_s;
        QTest::newRow("quotes") << u"it's \"quoted\""_s;
        QTest::newRow("dollar-semicolon") << u"$HOME;echo pwned>pwned`id`"_s;
        QTest::newRow("glob-backslash") << u"a*b?[c] \\x"_s;
        QTest::newRow("leading-dash") << u"-d --working-directory=x"_s;
    }
    void folderNamesReachTheTerminalUnchanged() {
        QFETCH(QString, name);
        const QString dir = root_.path() + u"/names/"_s + name;
        QVERIFY(QDir().mkpath(dir));
        const QString bin = makeRecBin(u"names"_s, {});
        QVERIFY(runIn(u"x-terminal-emulator"_s, bin, fp(dir)).isEmpty());
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(recs[0].args, (QStringList{u"-d"_s, dir}));
        QCOMPARE(recs[0].cwd, canon(dir));
        QCOMPARE(recs[0].pwd, dir);
        QVERIFY(!QFileInfo::exists(dir + u"/pwned"_s) && !QFileInfo::exists(root_.path() + u"/pwned"_s));
    }
    // A command the user wrote keeps its own choices: a directory it already names is not doubled, the folder option goes before its arguments
    // (after a "-e <program>" it would belong to that program).
    void aConfiguredCommandKeepsItsOwnDirectoryAndArguments_data() {
        QTest::addColumn<QString>("configured");
        QTest::addColumn<QStringList>("expected");
        QTest::newRow("own -d") << u"win11terminal -d /tmp"_s << QStringList{u"-d"_s, u"/tmp"_s};
        QTest::newRow("own --working-directory=") << u"win11terminal --working-directory=/tmp"_s << QStringList{u"--working-directory=/tmp"_s};
        QTest::newRow("profile") << u"win11terminal -p 'My Profile'"_s << QStringList{u"-d"_s, u"<dir>"_s, u"-p"_s, u"My Profile"_s};
        QTest::newRow("after -e") << u"win11terminal -e htop -d x"_s << QStringList{u"-d"_s, u"<dir>"_s, u"-e"_s, u"htop"_s, u"-d"_s, u"x"_s};
        QTest::newRow("alternative + option") << u"x-terminal-emulator -M"_s << QStringList{u"-d"_s, u"<dir>"_s, u"-M"_s};
        QTest::newRow("gnome own") << u"gnome-terminal --working-directory /srv"_s << QStringList{u"--working-directory"_s, u"/srv"_s};
        QTest::newRow("kitty own -d") << u"kitty -d /srv"_s << QStringList{u"-d"_s, u"/srv"_s};
        QTest::newRow("absolute program") << u"<bin>/win11terminal"_s << QStringList{u"-d"_s, u"<dir>"_s};
    }
    void aConfiguredCommandKeepsItsOwnDirectoryAndArguments() {
        QFETCH(QString, configured);
        QFETCH(QStringList, expected);
        const QString bin = makeRecBin(u"own"_s, {u"win11terminal"_s, u"gnome-terminal"_s, u"kitty"_s});
        configured.replace(u"<bin>"_s, bin);
        for(QString& e : expected) e.replace(u"<dir>"_s, home_);
        QVERIFY(run(configured, bin).isEmpty());
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(recs[0].args, expected);
        QCOMPARE(recs[0].cwd, canon(home_));
        QCOMPARE(app()->settings().terminal(), configured);   // never rewritten
    }
    // trash:///, computer:///, network:/// have no folder of this computer: nothing starts (it used to start in the app's own directory)
    void aPlaceWithoutALocalFolderStartsNothing() {
        const QString bin = makeRecBin(u"virtual"_s, {});
        for(const char* uri : {"trash:///", "computer:///", "network:///"}) {
            runIn(u"x-terminal-emulator"_s, bin, Fm::FilePath::fromUri(uri));
        }
        QTest::qWait(400);
        QVERIFY2(recFiles().isEmpty(), qPrintable(recFiles().join(u' ')));
    }
    void aFolderThatCannotBeEnteredShowsABoxAndStartsNothing() {
        const QString bin = makeRecBin(u"gone"_s, {});
        const QString text = runIn(u"x-terminal-emulator"_s, bin, fp(root_.path() + u"/does-not-exist"_s));
        QVERIFY2(!text.isEmpty(), "a box says it could not start");
        QTest::qWait(300);
        QVERIFY(recFiles().isEmpty());
    }

    // ---- p13: every entry point of the window passes the folder it was given for ----
    void everyEntryPointOfTheWindowOpensTheRightFolder() {
        const QString shown = root_.path() + u"/entry/Shown folder"_s;
        const QString sub = shown + u"/Sub folder ç"_s;
        const QString sub2 = shown + u"/Second $one"_s;
        const QString file = shown + u"/notes.txt"_s;
        QVERIFY(QDir().mkpath(sub) && QDir().mkpath(sub2));
        {
            QFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        }
        const QString bin = makeRecBin(u"entry"_s, {});
        qputenv("PATH", bin.toLocal8Bit());
        app()->settings().setTerminal(u"xterm"_s);   // missing: x-terminal-emulator (-> win11terminal) is started
        auto w = openWindow(shown);
        QVERIFY(w->currentPage());
        auto* view = static_cast<MenuProbe*>(static_cast<View*>(w->currentPage()->folderView()));
        QVERIFY(view->folderInfo());
        int failures = 0;
        const auto expectOne = [&](const QString& dir, const char* what) {
            const auto recs = waitRecords(1);
            const bool ok = recs.size() == 1 && recs[0].args == (QStringList{u"-d"_s, dir}) && recs[0].cwd == canon(dir);
            if(!ok) {
                ++failures;
                qWarning("%s: %lld started, args '%s', cwd '%s'", what, qint64(recs.size()), qPrintable(recs.value(0).args.join(u'|')),
                         qPrintable(recs.value(0).cwd));
            }
            clearRecs();
        };

        // (a) Tools > Open in Terminal / F4: the folder shown
        QAction* action = w->findChild<QAction*>(u"actionOpenTerminal"_s);
        QVERIFY(action && action->isEnabled());
        action->trigger();
        expectOne(shown, "Tools/F4");

        // (b) background menu, modern and classic: the folder shown
        for(bool classic : {false, true}) {
            app()->settings().setClassicContextMenu(classic);
            auto* menu = new Fm::FolderMenu(view, view);
            view->prepareFolderMenu(menu);
            QAction* t = terminalAction(menu);
            QVERIFY2(t, classic ? "classic background" : "modern background");
            t->trigger();
            delete menu;
            expectOne(shown, classic ? "classic background menu" : "modern background menu");
        }

        // (c) the menu of a folder item: that folder; two folders: one terminal each; a file: no entry
        for(bool classic : {false, true}) {
            app()->settings().setClassicContextMenu(classic);
            Fm::FileInfoList one = infos({sub});
            QVERIFY(one.front());
            auto* menu = new Fm::FileMenu(one, one.front(), fp(shown), true, QString(), view);
            view->prepareFileMenu(menu);
            QAction* t = terminalAction(menu);
            QVERIFY2(t, classic ? "classic item" : "modern item");
            t->trigger();
            delete menu;
            expectOne(sub, classic ? "classic folder item" : "modern folder item");

            Fm::FileInfoList two = infos({sub, sub2});
            menu = new Fm::FileMenu(two, two.front(), fp(shown), true, QString(), view);
            view->prepareFileMenu(menu);
            t = terminalAction(menu);
            QVERIFY(t);
            t->trigger();
            delete menu;
            const auto recs = waitRecords(2);
            QCOMPARE(recs.size(), 2);
            QStringList dirs;
            for(const Record& r : recs) {
                QCOMPARE(r.args.value(0), u"-d"_s);
                dirs << r.args.value(1);
                QCOMPARE(r.cwd, canon(r.args.value(1)));
            }
            dirs.sort();
            QCOMPARE(dirs, (QStringList{sub2, sub}));   // "Second $one" < "Sub folder ç"
            clearRecs();

            Fm::FileInfoList files = infos({file});
            menu = new Fm::FileMenu(files, files.front(), fp(shown), true, QString(), view);
            view->prepareFileMenu(menu);
            QVERIFY2(!terminalAction(menu), "a file has no Open in Terminal");
            delete menu;
        }
        // classic menu of a mixed selection (folder + file): the folder only
        {
            app()->settings().setClassicContextMenu(true);
            Fm::FileInfoList mixed = infos({sub, file});
            auto* menu = new Fm::FileMenu(mixed, mixed.front(), fp(shown), true, QString(), view);
            view->prepareFileMenu(menu);
            QAction* t = menu->findChild<QAction*>(u"explorerClassicTerminal"_s);
            QVERIFY(t);
            t->trigger();
            delete menu;
            expectOne(sub, "classic mixed selection");
        }
        app()->settings().setClassicContextMenu(false);

        // (d) the navigation pane's request (its menu is tested in tst_nav sidebarMenuActsOnTheClickedPlace): the clicked folder
        auto* pane = w->findChild<Fm::SidePane*>();
        QVERIFY(pane);
        Q_EMIT pane->openFolderInTerminalRequested(fp(sub2));
        expectOne(sub2, "navigation pane");
        QCOMPARE(failures, 0);
        QCOMPARE(app()->settings().terminal(), u"xterm"_s);
    }
    // a window on a place without a local folder: Tools/F4 is off (it used to start the terminal in the app's own directory)
    void theWindowCommandIsOffWhereThereIsNoLocalFolder() {
        const QString bin = makeRecBin(u"trashwin"_s, {});
        qputenv("PATH", bin.toLocal8Bit());
        app()->settings().setTerminal(u"xterm"_s);
        std::unique_ptr<MainWindow> w(new MainWindow(Fm::FilePath::fromUri("trash:///")));
        w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        QTest::qWait(200);
        QAction* action = w->findChild<QAction*>(u"actionOpenTerminal"_s);
        QVERIFY(action);
        QTRY_VERIFY(!action->isEnabled());
        action->trigger();
        QTest::qWait(300);
        QVERIFY(recFiles().isEmpty());
    }
private:
    // ---- p13 (part 2): what needs a terminal runs in it ----
    // a file `name` in `dir` with `content`, mode `mode`
    static QString makeFile(const QString& dir, const QString& name, const QByteArray& content, QFileDevice::Permissions mode) {
        QDir().mkpath(dir);
        const QString f = dir + u'/' + name;
        QFile file(f);
        if(!file.open(QIODevice::WriteOnly)) return QString();
        file.write(content);
        file.close();
        file.setPermissions(mode);
        return f;
    }
    static constexpr QFileDevice::Permissions kExec = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
    static constexpr QFileDevice::Permissions kPlain = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    // opens `file` the way a double click does (MainWindow's Launcher), answering libfm's box with `button` when it comes
    void openLikeADoubleClick(const QString& file, const QString& button = QString()) {
        QTimer poll;
        poll.setInterval(20);
        connect(&poll, &QTimer::timeout, &poll, [&] {
            for(QWidget* w : QApplication::topLevelWidgets()) {
                if(w->objectName() == u"ExecFileDialog"_s && w->isVisible() && !button.isEmpty()) {
                    if(auto* b = w->findChild<QPushButton*>(button); b && !b->property("p13Clicked").toBool()) {
                        b->setProperty("p13Clicked", true);
                        QTimer::singleShot(0, b, &QPushButton::click);
                    }
                }
            }
            if(auto* m = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) m->accept();   // an error box: noted by the missing record
        });
        poll.start();
        Launcher launcher(nullptr);
        Fm::FileInfoList files = infos({file});
        launcher.launchFiles(nullptr, std::move(files));
        poll.stop();
    }

private Q_SLOTS:
    void anExecutableScriptRunsInTheTerminalInItsFolder_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("content");
        QTest::newRow("sh") << u"run me.sh"_s << QByteArray("#!/bin/sh\necho ran > \"$P13_RECS/ran-directly\"\n");
        QTest::newRow("py") << u"tool.py"_s << QByteArray("#!/usr/bin/env python3\nimport os\nopen(os.environ['P13_RECS'] + '/ran-directly', 'w')\n");
        QTest::newRow("odd name") << u"Ação $x; it's.sh"_s << QByteArray("#!/bin/sh\necho ran > \"$P13_RECS/ran-directly\"\n");
    }
    void anExecutableScriptRunsInTheTerminalInItsFolder() {
        QFETCH(QString, name);
        QFETCH(QByteArray, content);
        const QString dir = root_.path() + u"/scripts/My scripts ç"_s;
        const QString script = makeFile(dir, name, content, kExec);
        QVERIFY(!script.isEmpty());
        qputenv("PATH", (makeRecBin(u"scripts"_s, {}) + u":/usr/bin:/bin"_s).toLocal8Bit());
        app()->settings().setTerminal(u"xterm"_s);
        app()->settings().setQuickExec(true);   // no box
        openLikeADoubleClick(script);
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(QFileInfo(recs[0].argv0).fileName(), u"x-terminal-emulator"_s);
        QCOMPARE(recs[0].args, (QStringList{u"-d"_s, dir, u"-e"_s, script}));
        QCOMPARE(recs[0].cwd, canon(dir));
        QVERIFY2(!QFileInfo::exists(recs_ + u"/ran-directly"_s), "the script was also run without a terminal");
        QCOMPARE(app()->settings().terminal(), u"xterm"_s);
    }
    // Quick Exec off: libfm's box stays; "Executar" of a script runs it in the terminal too, "Executar no Terminal" as well
    void theBoxStillAsksAndBothRunButtonsUseTheTerminal_data() {
        QTest::addColumn<QString>("button");
        QTest::newRow("exec") << u"exec"_s;
        QTest::newRow("execTerm") << u"execTerm"_s;
    }
    void theBoxStillAsksAndBothRunButtonsUseTheTerminal() {
        QFETCH(QString, button);
        const QString dir = root_.path() + u"/scripts-box"_s;
        const QString script = makeFile(dir, u"b.sh"_s, "#!/bin/sh\necho ran > \"$P13_RECS/ran-directly\"\n", kExec);
        qputenv("PATH", (makeRecBin(u"box"_s, {}) + u":/usr/bin:/bin"_s).toLocal8Bit());
        app()->settings().setTerminal(u"xterm"_s);
        app()->settings().setQuickExec(false);
        openLikeADoubleClick(script, button);
        app()->settings().setQuickExec(true);
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(recs[0].args, (QStringList{u"-d"_s, dir, u"-e"_s, script}));
        QVERIFY(!QFileInfo::exists(recs_ + u"/ran-directly"_s));
    }
    // a program (ELF) still runs directly; "Executar no Terminal" of it uses the user's terminal
    void aProgramRunsDirectlyUnlessAskedForTheTerminal() {
        const QString dir = root_.path() + u"/elf"_s;
        QDir().mkpath(dir);
        const QString elf = dir + u"/prog"_s;
        QFile::remove(elf);
        QVERIFY(QFile::copy(u"/bin/true"_s, elf));
        QFile(elf).setPermissions(kExec);
        qputenv("PATH", (makeRecBin(u"elf"_s, {}) + u":/usr/bin:/bin"_s).toLocal8Bit());
        app()->settings().setTerminal(u"xterm"_s);
        app()->settings().setQuickExec(true);
        openLikeADoubleClick(elf);
        QTest::qWait(500);
        QVERIFY2(recFiles().isEmpty(), "a program does not open a terminal");
        app()->settings().setQuickExec(false);
        openLikeADoubleClick(elf, u"execTerm"_s);
        app()->settings().setQuickExec(true);
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(recs[0].args, (QStringList{u"-d"_s, dir, u"-e"_s, elf}));
    }
    // not executable, or no "#!": never run (libfm opens it with its application, as before)
    void aScriptWithoutTheExecBitOrShebangIsNotRun() {
        const QString dir = root_.path() + u"/noexec"_s;
        const QString plain = makeFile(dir, u"a.sh"_s, "#!/bin/sh\necho x\n", kPlain);
        const QString noShebang = makeFile(dir, u"b.sh"_s, "echo x\n", kExec);
        for(const QString& f : {plain, noShebang}) {
            const auto info = infoOf(f);
            QVERIFY(info);
            QVERIFY2(!info->isExecutableType(), qPrintable(f));   // libfm sends it to the default application, never to launchExecutable
        }
    }
    void aDesktopEntryWithTerminalTrueRunsInTheTerminal() {
        const QString dir = root_.path() + u"/desktop entries"_s;
        const QString entry = makeFile(dir, u"top.desktop"_s,
                                       "[Desktop Entry]\nType=Application\nName=Top Tool\nExec=/bin/echo \"two words\" %f --title=%c 100%%\nTerminal=true\n",
                                       kExec);
        qputenv("PATH", (makeRecBin(u"desktop"_s, {}) + u":/usr/bin:/bin"_s).toLocal8Bit());
        app()->settings().setTerminal(u"xterm"_s);
        app()->settings().setQuickExec(true);
        const auto info = infoOf(entry);
        QVERIFY(info && info->isDesktopEntry());
        openLikeADoubleClick(entry);
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(recs[0].args, (QStringList{u"-d"_s, dir, u"-e"_s, u"/bin/echo"_s, u"two words"_s, u"--title=Top Tool"_s, u"100%"_s}));
        QCOMPARE(recs[0].cwd, canon(dir));
    }
    void theRunSeparatorFollowsTheEmulator() {
        const QStringList run{u"/a b/s.sh"_s};
        QCOMPARE(explorerTerminalExecArguments(u"win11terminal"_s, run), (QStringList{u"-e"_s, u"/a b/s.sh"_s}));
        QCOMPARE(explorerTerminalExecArguments(u"gnome-terminal"_s, run), (QStringList{u"--"_s, u"/a b/s.sh"_s}));
        QCOMPARE(explorerTerminalExecArguments(u"xfce4-terminal"_s, run), (QStringList{u"-x"_s, u"/a b/s.sh"_s}));
        QCOMPARE(explorerTerminalExecArguments(u"kitty"_s, run), run);
        QCOMPARE(explorerTerminalExecArguments(u"my-own-term"_s, run), (QStringList{u"-e"_s, u"/a b/s.sh"_s}));
        QVERIFY(explorerTerminalExecArguments(u"xterm"_s, {}).isEmpty());
    }
private:
    // "Abrir com" the test's terminal program on `file`, as Fm::FileMenu does; returns the text of an error box (closed) if one came
    QString openWithTheTerminalApp(const QString& file) {
        QString boxText;
        QTimer poll;
        poll.setInterval(20);
        connect(&poll, &QTimer::timeout, &poll, [&] {
            if(auto* m = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { boxText = m->text(); m->accept(); }
        });
        poll.start();
        GDesktopAppInfo* info = g_desktop_app_info_new_from_filename(qgetenv("P13_APP_DESKTOP").constData());
        if(!info) return u"no desktop entry"_s;
        Fm::GAppInfoPtr appInfo{G_APP_INFO(info), false};
        Launcher launcher(nullptr);
        launcher.launchWithApp(nullptr, appInfo.get(), Fm::FilePathList{fp(file)});
        for(int i = 0; i < 50 && boxText.isEmpty(); ++i) QTest::qWait(20);
        return boxText;
    }

private Q_SLOTS:
    // ---- p13 (part 3): programs marked Terminal=true, through libfm's own launcher (libfm-qt patch 0012) ----
    // "Abrir com" such a program: the user's terminal runs it with the syntax of libfm's terminals.list (or "-e" for a name it does not know)
    void openWithAProgramMarkedTerminalUsesTheUsersTerminal_data() {
        QTest::addColumn<QString>("configured");
        QTest::addColumn<QStringList>("installed");
        QTest::addColumn<QString>("started");
        QTest::addColumn<QString>("runOption");
        QTest::newRow("owner: xterm missing -> x-terminal-emulator") << u"xterm"_s << QStringList{} << u"x-terminal-emulator"_s << u"-e"_s;
        QTest::newRow("win11terminal") << u"win11terminal"_s << QStringList{u"win11terminal"_s} << u"win11terminal"_s << u"-e"_s;
        QTest::newRow("gnome-terminal (list: -x)") << u"gnome-terminal"_s << QStringList{u"gnome-terminal"_s} << u"gnome-terminal"_s << u"-x"_s;
        QTest::newRow("unknown") << u"my-own-term"_s << QStringList{u"my-own-term"_s} << u"my-own-term"_s << u"-e"_s;
    }
    void openWithAProgramMarkedTerminalUsesTheUsersTerminal() {
        QFETCH(QString, configured);
        QFETCH(QStringList, installed);
        QFETCH(QString, started);
        QFETCH(QString, runOption);
        const QString file = makeFile(root_.path() + u"/openwith dir"_s, u"notes $1.txt"_s, "hello\n", kPlain);
        qputenv("PATH", (makeRecBin(u"ow-"_s + configured, installed) + u":/usr/bin:/bin"_s).toLocal8Bit());
        app()->settings().setTerminal(configured);   // resolves the terminal against this PATH
        const QString box = openWithTheTerminalApp(file);
        QVERIFY2(box.isEmpty(), qPrintable(box));
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(QFileInfo(recs[0].argv0).fileName(), started);
        QCOMPARE(recs[0].args, (QStringList{runOption, u"/bin/echo"_s, u"p13-app"_s, file}));
        QCOMPARE(app()->settings().terminal(), configured);
    }
    // the same program as the DEFAULT application of the file's type (a double click on a .txt)
    void theDefaultApplicationMarkedTerminalUsesTheUsersTerminal() {
        const QString file = makeFile(root_.path() + u"/default app"_s, u"readme.txt"_s, "hello\n", kPlain);
        qputenv("PATH", (makeRecBin(u"defaultapp"_s, {}) + u":/usr/bin:/bin"_s).toLocal8Bit());
        app()->settings().setTerminal(u"xterm"_s);
        openLikeADoubleClick(file);
        const auto recs = waitRecords(1);
        QCOMPARE(recs.size(), 1);
        QCOMPARE(QFileInfo(recs[0].argv0).fileName(), u"x-terminal-emulator"_s);
        QCOMPARE(recs[0].args, (QStringList{u"-e"_s, u"/bin/echo"_s, u"p13-app"_s, file}));
    }
    // no terminal at all: libfm's error box (the program it tried is named), nothing started
    void noTerminalAtAllShowsTheErrorBox() {
        const QString file = makeFile(root_.path() + u"/no terminal"_s, u"x.txt"_s, "hello\n", kPlain);
        const QString bin = root_.path() + u"/empty-bin"_s;
        QDir().mkpath(bin);
        qputenv("PATH", bin.toLocal8Bit());
        app()->settings().setTerminal(u"xterm"_s);
        const QString boxText = openWithTheTerminalApp(file);
        QVERIFY(!boxText.isEmpty());
        QVERIFY2(boxText.contains(u"xterm"_s), qPrintable(boxText));
        QTest::qWait(300);
        QVERIFY(recFiles().isEmpty());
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
    qputenv("XDG_DATA_DIRS", (config.path() + u"/nodata"_s).toUtf8());   // no desktop entry of the machine can name a real terminal
    QDir().mkpath(config.path() + u"/nodata"_s);   // ...but the MIME database is there: scripts and desktop entries are recognised
    QFile::link(u"/usr/share/mime"_s, config.path() + u"/nodata/mime"_s);
    // p13: a terminal program (like htop/vim) known to GIO before its first scan, default application of text/plain in the private profile
    QDir().mkpath(config.path() + u"/data/applications"_s);
    {
        QFile f(config.path() + u"/data/applications/p13-term-app.desktop"_s);
        if(!f.open(QIODevice::WriteOnly)) return 2;
        f.write("[Desktop Entry]\nType=Application\nName=P13 Terminal App\nExec=/bin/echo p13-app %f\nTerminal=true\nMimeType=text/plain;\n");
    }
    {
        QFile f(config.path() + u"/mimeapps.list"_s);
        if(!f.open(QIODevice::WriteOnly)) return 2;
        f.write("[Default Applications]\ntext/plain=p13-term-app.desktop\n");
    }
    qputenv("P13_APP_DESKTOP", (config.path() + u"/data/applications/p13-term-app.desktop"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"terminal-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    TerminalTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_terminal.moc"
