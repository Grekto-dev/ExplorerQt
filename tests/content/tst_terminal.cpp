// SPDX-License-Identifier: GPL-2.0-or-later
// Debug 6 (QA2 F2): "Abrir no Terminal" with a terminal that is not installed (the profile default "xterm") starts another installed emulator
// instead, never rewrites the setting, ignores relative PATH entries, and says so in a box when nothing exists. Fake programs in a private
// PATH record how they were started: no real terminal is ever executed (XDG_DATA_DIRS hides the desktop entries of the machine).
#include "application.h"
#include "explorerterminal.h"
#include "settings.h"
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTimer>

using namespace PCManFM;
using namespace Qt::StringLiterals;

class TerminalTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_{u"/dev/shm/tt-XXXXXX"_s};
    QString marks_;
    QString home_;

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
    QString run(const QString& configured, const QString& path) {
        qputenv("PATH", path.toLocal8Bit());
        app()->settings().setTerminal(configured);
        QString boxText;
        QTimer poll;
        poll.setInterval(20);
        connect(&poll, &QTimer::timeout, &poll, [&] {
            if(auto* m = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { boxText = m->text(); m->accept(); }
        });
        poll.start();
        app()->openFolderInTerminal(Fm::FilePath::fromLocalPath(home_.toLocal8Bit().constData()));
        poll.stop();
        return boxText;
    }
    static Application* app() { return static_cast<Application*>(QCoreApplication::instance()); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        marks_ = root_.path() + u"/marks"_s;
        home_ = root_.path() + u"/folder"_s;
        QVERIFY(QDir().mkpath(marks_) && QDir().mkpath(home_));
        qputenv("W42_MARKS", marks_.toLocal8Bit());
    }
    void init() { clearMarks(); }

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
    }
    void aConfiguredCommandWithArgumentsIsJudgedByItsProgram() {
        const QString bin = makeBin(u"args"_s, {u"alacritty"_s});
        QCOMPARE(explorerChooseTerminal(u"alacritty --class x"_s, bin), u"alacritty --class x"_s);   // unchanged
        QCOMPARE(explorerChooseTerminal(u"nothere --class x"_s, bin), u"alacritty"_s);
        QCOMPARE(explorerChooseTerminal(QString(), bin), u"alacritty"_s);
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
