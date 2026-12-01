// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-3: every real caller of a file dialog opens the app's ExplorerFileDialog (never the toolkit's QFileDialog) with the arguments it always
// passed, gets the answer back, and the "Abrir com" chooser (which closes when it loses the focus) survives its file picker child.
// The dialogs are driven through ExplorerFileDialog::setScriptForTesting: the script sees the REAL dialog (class, mode, title, folder, filter...).
#include "desktopentrydialog.h"
#include "explorerchooser.h"
#include "explorerdialogskin.h"
#include "explorerfdcore.h"
#include "explorerfdfooter.h"
#include "explorerfiledialog.h"
#include "explorermenueditor.h"
#include "explorermenuconfig.h"
#include "explorermenustore.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QScopedPointer>
#include <gio/gio.h>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QIcon>
#include <QJsonDocument>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#include <libfm-qt6/core/filepath.h>

using namespace Qt::StringLiterals;

namespace {
struct Seen {
    int calls = 0;
    QString className, title, dir, filter, parentClass;
    int fileMode = -1, acceptMode = -1;
    QStringList nameFilters;
    bool parentIsChooser = false;
};

// Runs `trigger` with a script that records what the dialog is and answers `answer` (empty = cancel).
Seen drive(const QString& answer, const std::function<void()>& trigger, QString selectedFilter = QString()) {
    Seen seen;
    ExplorerFileDialog::setScriptForTesting([&](ExplorerFileDialog& d) {
        ++seen.calls;
        seen.className = QString::fromLatin1(d.metaObject()->className());
        seen.title = d.windowTitle();
        seen.dir = d.directoryPath();
        seen.fileMode = int(d.fileMode());
        seen.acceptMode = int(d.acceptMode());
        seen.nameFilters = d.nameFilters();
        seen.parentClass = d.parentWidget() ? QString::fromLatin1(d.parentWidget()->metaObject()->className()) : QString();
        seen.parentIsChooser = qobject_cast<ExplorerAppChooser*>(d.parentWidget()) != nullptr;
        if(!selectedFilter.isEmpty()) d.selectNameFilter(selectedFilter);
        if(!answer.isEmpty()) Q_EMIT d.footer()->acceptRequested({answer});
    });
    trigger();
    ExplorerFileDialog::setScriptForTesting({});
    return seen;
}
struct Editor {
    QScopedPointer<PCManFM::ExplorerMenuEditor> w;
};
}  // namespace

class TstFdCallers : public QObject {
    Q_OBJECT
    QTemporaryDir home_{QDir::tempPath() + u"/fdc-XXXXXX"_s};

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(home_.isValid());
        qputenv("HOME", home_.path().toLocal8Bit());
        qputenv("XDG_DATA_HOME", (home_.path() + u"/data"_s).toLocal8Bit());
        qputenv("XDG_DATA_DIRS", (home_.path() + u"/share"_s).toLocal8Bit());
        QVERIFY(QDir().mkpath(home_.path() + u"/share/icons/fdtest"_s));
        QIcon::setThemeName(u"fdtest"_s);
        qunsetenv("EXPLORER_FILE_DIALOG");
        ExplorerDialogSkin::install(qApp);
        ExplorerFd::Environment env;
        env.homeDir = home_.path();
        ExplorerFd::setEnvironment(env);
        ExplorerFileDialog::setInputShieldMsForTesting(0);
    }
    void cleanup() { ExplorerFileDialog::setScriptForTesting({}); qunsetenv("EXPLORER_FILE_DIALOG"); }

    // ---- menu editor: Importar / Exportar ----
    void openEditor(Editor& e) {
        PCManFM::ExplorerMenuStore::setFilePathOverride(home_.path() + u"/config/context-menu.json"_s);
        e.w.reset(new PCManFM::ExplorerMenuEditor(nullptr));
        e.w->setAttribute(Qt::WA_DeleteOnClose, false);
        e.w->show();
        QVERIFY(QTest::qWaitForWindowExposed(e.w.data()));
    }
    // The application chooser is no longer modal (a flyout dismissed by a click outside; ExplorerChooser::choose() waits with a local loop).
    static ExplorerAppChooser* chooserOnScreen() {
        for(QWidget* w : QApplication::topLevelWidgets())
            if(auto* c = qobject_cast<ExplorerAppChooser*>(w); c && c->isVisible()) return c;
        return nullptr;
    }
    static QPushButton* button(QWidget* w, const char* name) { return w->findChild<QPushButton*>(QString::fromLatin1(name)); }

    void menuEditorImportOpensTheCommonOpenDialogAndImportsTheChosenFile() {
        Editor e;
        openEditor(e);
        QVERIFY(button(e.w.data(), "menuEditorImport"));
        Seen s = drive(QString(), [&] { button(e.w.data(), "menuEditorImport")->click(); });   // cancelled
        QCOMPARE(s.calls, 1);
        QCOMPARE(s.className, u"ExplorerFileDialog"_s);
        QCOMPARE(s.acceptMode, int(QFileDialog::AcceptOpen));
        QCOMPARE(s.fileMode, int(QFileDialog::ExistingFile));
        QCOMPARE(s.dir, home_.path());
        QCOMPARE(s.nameFilters, (QStringList{u"Menu de contexto (*.json)"_s, u"Todos os arquivos (*)"_s}));
        QVERIFY(s.title.contains(u"Importar"_s));
        QVERIFY(e.w->findChildren<PCManFM::ExplorerMenuImportDialog*>().isEmpty());   // cancelled: nothing opened
        // accepted: the editor reads THAT file and shows the import window
        const QString file = home_.path() + u"/in.json"_s;
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(PCManFM::ExplorerMenuConfig::toJson(PCManFM::ExplorerMenuConfig::Config())); }
        s = drive(file, [&] { button(e.w.data(), "menuEditorImport")->click(); });
        QCOMPARE(s.calls, 1);
        QTRY_VERIFY(!e.w->findChildren<PCManFM::ExplorerMenuImportDialog*>().isEmpty());
        for(auto* d : e.w->findChildren<PCManFM::ExplorerMenuImportDialog*>()) d->reject();
    }
    void menuEditorExportOpensTheCommonSaveDialogAndWritesTheChosenFile() {
        Editor e;
        openEditor(e);
        QTimer answer;   // "O que exportar?" is a QMessageBox: take its first button (Tudo)
        answer.setInterval(20);
        connect(&answer, &QTimer::timeout, this, [&] {
            if(auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if(box->windowTitle() == u"Exportar menu"_s && !box->buttons().isEmpty()) box->buttons().constFirst()->click();
            }
        });
        answer.start();
        Seen s = drive(QString(), [&] { button(e.w.data(), "menuEditorExport")->click(); });   // cancelled
        QCOMPARE(s.calls, 1);
        QCOMPARE(s.className, u"ExplorerFileDialog"_s);
        QCOMPARE(s.acceptMode, int(QFileDialog::AcceptSave));
        QCOMPARE(s.fileMode, int(QFileDialog::AnyFile));
        QCOMPARE(s.dir, home_.path());
        QCOMPARE(s.nameFilters, (QStringList{u"Menu de contexto (*.json)"_s, u"Todos os arquivos (*)"_s}));
        const QString out = home_.path() + u"/saida.json"_s;
        QVERIFY(!QFile::exists(out));
        s = drive(out, [&] { button(e.w.data(), "menuEditorExport")->click(); });
        QCOMPARE(s.calls, 1);
        QVERIFY(QFile::exists(out));
        QFile f(out);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(PCManFM::ExplorerMenuConfig::parseJson(f.readAll()).ok());
        answer.stop();
        for(QWidget* w : QApplication::topLevelWidgets()) if(qobject_cast<QMessageBox*>(w)) w->close();
    }

    // ---- "Novo atalho": icon, command (application), command (link / URL) ----
    void desktopEntryDialogIconCommandAndLinkUseTheCommonDialog() {
        const QString iconDir = home_.path() + u"/share/icons/fdtest"_s;
        QFile(iconDir + u"/foo.png"_s).open(QIODevice::WriteOnly);
        PCManFM::DesktopEntryDialog dlg(nullptr, Fm::FilePath::homeDir());
        auto* iconEdit = dlg.findChild<QLineEdit*>(u"iconEdit"_s);
        auto* commandEdit = dlg.findChild<QLineEdit*>(u"commandEdit"_s);
        auto* iconButton = dlg.findChild<QAbstractButton*>(u"iconButton"_s);
        auto* commandButton = dlg.findChild<QAbstractButton*>(u"commandButton"_s);
        auto* typeCombo = dlg.findChild<QComboBox*>(u"typeCombo"_s);
        QVERIFY(iconEdit && commandEdit && iconButton && commandButton && typeCombo);
        Seen s = drive(iconDir + u"/foo.png"_s, [&] { iconButton->click(); }, u"Images (*.png *.xpm *.svg *.svgz )"_s);
        QCOMPARE(s.calls, 1);
        QCOMPARE(s.className, u"ExplorerFileDialog"_s);
        QCOMPARE(s.acceptMode, int(QFileDialog::AcceptOpen));
        QCOMPARE(s.fileMode, int(QFileDialog::ExistingFile));
        QCOMPARE(s.dir, iconDir);
        QCOMPARE(s.nameFilters, QStringList{u"Images (*.png *.xpm *.svg *.svgz )"_s});   // the stray space before ')' is the caller's: the parser tolerates it
        QCOMPARE(iconEdit->text(), u"foo"_s);   // a theme icon: its name
        // application command
        typeCombo->setCurrentIndex(0);
        const QString exe = home_.path() + u"/run.sh"_s;
        s = drive(exe, [&] { commandButton->click(); });
        QCOMPARE(s.calls, 1);
        QCOMPARE(s.className, u"ExplorerFileDialog"_s);
        QCOMPARE(s.fileMode, int(QFileDialog::ExistingFile));
        QCOMPARE(s.dir, home_.path());
        QCOMPARE(commandEdit->text(), exe);
        // link: the URL form
        typeCombo->setCurrentIndex(1);
        const QString target = home_.path() + u"/alvo.txt"_s;
        s = drive(target, [&] { commandButton->click(); });
        QCOMPARE(s.calls, 1);
        QCOMPARE(s.className, u"ExplorerFileDialog"_s);
        QCOMPARE(commandEdit->text(), QUrl::fromLocalFile(target).toString());
        // cancelled: nothing changes
        s = drive(QString(), [&] { commandButton->click(); });
        QCOMPARE(commandEdit->text(), QUrl::fromLocalFile(target).toString());
    }

    // ---- "Abrir com": the picker is a CHILD of the chooser, which closes when it loses the focus ----
    void theAppChooserKeepsOpenWhileItsFilePickerAnswers() {
        ExplorerChooser::Result result;
        bool pickerOpened = false, stillOpenAfterPicker = false, parentWasChooser = false;
        QTimer poll;
        poll.setInterval(10);
        QObject::connect(&poll, &QTimer::timeout, [&] {
            auto* c = chooserOnScreen();
            if(!c || !c->isVisible()) return;
            poll.stop();
            QCoreApplication::processEvents();
            c->activateWindow();
            Seen s = drive(u"/usr/bin/true"_s, [&] { QTest::mouseClick(c->findChild<QPushButton*>(u"chooserBrowse"_s), Qt::LeftButton); });
            pickerOpened = s.calls == 1 && s.className == u"ExplorerFileDialog"_s && s.dir == u"/usr/bin"_s && s.fileMode == int(QFileDialog::ExistingFile);
            parentWasChooser = s.parentIsChooser;
            QTest::qWait(300);
            stillOpenAfterPicker = c->isVisible();
            if(auto* once = c->findChild<QPushButton*>(u"chooserOnce"_s)) QTest::mouseClick(once, Qt::LeftButton);
            if(c->isVisible()) c->reject();
        });
        QTimer guard;
        guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, [] { if(auto* m = chooserOnScreen()) m->close(); });
        guard.start(15000);
        poll.start();
        result = ExplorerChooser::choose(nullptr, u"text/plain"_s, u"txt"_s, ExplorerAppChooser::Mode::AlwaysOrOnce);
        QVERIFY2(pickerOpened, "the chooser's Browse link did not open the common dialog on /usr/bin");
        QVERIFY2(parentWasChooser, "the picker must be a widget child of the chooser (its focus-loss rule walks the parent chain)");
        QVERIFY2(stillOpenAfterPicker, "the chooser closed when its own file picker took the focus");
        QVERIFY(result.app);
        QVERIFY(QString::fromUtf8(g_app_info_get_commandline(result.app.get())).contains(u"/usr/bin/true"_s));
    }

    // ---- the way back ----
    void explorerFileDialogEqualsQtSwitchGivesTheToolkitDialog() {
        qputenv("EXPLORER_FILE_DIALOG", "qt");
        bool qtDialogSeen = false, scriptRan = false;
        ExplorerFileDialog::setScriptForTesting([&](ExplorerFileDialog&) { scriptRan = true; });
        QTimer poll;
        poll.setInterval(10);
        QObject::connect(&poll, &QTimer::timeout, [&] {
            for(QWidget* w : QApplication::topLevelWidgets()) {
                auto* q = qobject_cast<QFileDialog*>(w);
                if(q && q->isVisible()) { qtDialogSeen = true; poll.stop(); q->reject(); return; }
            }
        });
        QTimer guard;
        guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, [] { for(QWidget* w : QApplication::topLevelWidgets()) if(qobject_cast<QFileDialog*>(w)) w->close(); });
        guard.start(8000);
        poll.start();
        const QString r = ExplorerFileDialog::getOpenFileName(nullptr, u"t"_s, home_.path(), u"Todos (*)"_s, nullptr, QFileDialog::DontUseNativeDialog);
        QVERIFY(qtDialogSeen);
        QVERIFY(!scriptRan);   // the common dialog was never built
        QVERIFY(r.isEmpty());
    }
};

QTEST_MAIN(TstFdCallers)
#include "tst_fdcallers.moc"
