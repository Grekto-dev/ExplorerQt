// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-2a (dialog shell): the QFileDialog-compatible API, modes and states, the window (measured size / minimum / position / owner / memory by an
// explicit key), Esc / X / Alt+F4, the 400 ms input shield, focus / Tab order, the live theme, DPR 1 and 2 (QT_SCALE_FACTOR, CTest entry
// filedialog-api-dpr2). The children (footer / parts) are driven through their real signals; slots that need the real footer or parts SKIP while
// those are still stubs (nameCombo() == nullptr).
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerfdcore.h"
#include "explorerfdfooter.h"
#include "explorerfdparts.h"
#include "explorerappicon.h"
#include "explorerfiledialog.h"
#include "explorerframeddialog.h"
#include "fd_appicon_ref.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLayout>
#include <QLineEdit>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTranslator>
#include <QToolButton>
#include <QHeaderView>
#include <QScrollBar>
#include <QTreeView>

#include <libfm-qt6/pathbar.h>
#include <QWindow>
#include <QtTest>

#include <functional>

using namespace Qt::StringLiterals;

namespace {
QPalette appPalette(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3), text = dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black);
    const QColor base = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white), button = dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text); p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, base);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, button); p.setColor(QPalette::ButtonText, text); p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::ToolTipBase, base); p.setColor(QPalette::ToolTipText, text);
    return p;
}

bool showAndWait(QWidget* w) {
    w->show();
    const bool ok = QTest::qWaitForWindowExposed(w);
    QCoreApplication::processEvents();
    return ok;
}

QStringList treeOf(const QString& root) {
    QStringList out;
    QDirIterator it(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    while(it.hasNext()) out << it.next();
    out.sort();
    return out;
}

QString rs(const QRect& r) { return u"%1,%2 %3x%4"_s.arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); }

// Runs the statics through the script hook, restoring it afterwards.
struct ScriptScope {
    explicit ScriptScope(std::function<void(ExplorerFileDialog&)> f) { ExplorerFileDialog::setScriptForTesting(std::move(f)); }
    ~ScriptScope() { ExplorerFileDialog::setScriptForTesting({}); }
};

// Counts (and swallows, so that the dialog never acts on them) the activation keys and presses that reach the dialog widget.
struct Probe : QObject {
    int returns = 0, spaces = 0, letters = 0, presses = 0, escapes = 0;
    bool eventFilter(QObject*, QEvent* e) override {
        if(e->type() == QEvent::KeyPress) {
            const int k = static_cast<QKeyEvent*>(e)->key();
            if(k == Qt::Key_Return || k == Qt::Key_Enter) { ++returns; return true; }
            if(k == Qt::Key_Space) { ++spaces; return true; }
            if(k == Qt::Key_Escape) { ++escapes; return false; }
            ++letters;
            return true;
        }
        if(e->type() == QEvent::MouseButtonPress) { ++presses; return true; }
        return false;
    }
};
}  // namespace

class TstFileDialog : public QObject {
    Q_OBJECT
    QPalette oldPalette_;
    QTemporaryDir home_{QDir::tempPath() + u"/fda-XXXXXX"_s};
    QTranslator english_;
    QTemporaryDir storage_{QDir::tempPath() + u"/fds-XXXXXX"_s};

    static bool realFooter(ExplorerFileDialog& d) { return d.footer() && d.footer()->nameCombo() && d.footer()->acceptButton() && d.footer()->cancelButton() && d.footer()->typeCombo(); }
    static void acceptWith(ExplorerFileDialog& d, const QStringList& paths) { Q_EMIT d.footer()->acceptRequested(paths); }
    static int margin(ExplorerFileDialog& d) { auto* c = ExplorerDialogSkin::chromeOf(&d); return c ? c->margin() : 0; }

private Q_SLOTS:
    void initTestCase() {
        // The measured geometry (minimum 611x299, the 154 px pane) is the ENGLISH dialog; pt-BR labels widen the pane and raise the minimum (the opening size, 981x690 from the
        // user's capture, is the same in every language: tst_fdlook theWindowOpensAtTheUsersSizeInEveryLanguage). Only the nav pane's labels are English here: the slots do not read the other texts.
        QVERIFY(english_.load(u"pcmanfm-qt_en"_s, QStringLiteral(EXPLORER_QM_DIR)));
        QVERIFY(QCoreApplication::installTranslator(&english_));
        QVERIFY(home_.isValid());
        QVERIFY(storage_.isValid());
        qputenv("EXPLORER_DIALOG_CHROME", "translucent");
        qputenv("EXPLORER_DIALOG_SHADOW", "0");
        ExplorerDialogSkin::install(qApp);
        oldPalette_ = QApplication::palette();
        ExplorerFd::Environment env;
        env.homeDir = home_.path();
        env.storageDir = storage_.path();
        ExplorerFd::setEnvironment(env);
        ExplorerFileDialog::setInputShieldMsForTesting(0);
    }
    void init() {
        ExplorerDialogSkin::setEnabled(true);
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog::setInputShieldMsForTesting(0);
    }
    void cleanup() {
        ExplorerFileDialog::setScriptForTesting({});
        QApplication::setPalette(oldPalette_);
        for(QWidget* w : QApplication::topLevelWidgets()) if(w->isVisible() && qobject_cast<QDialog*>(w)) w->hide();
    }

    // ---- API: defaults, state, titles ---------------------------------------------------------------------------------------------
    void defaultsAndProperty() {
        ExplorerFileDialog dlg;
        QCOMPARE(dlg.property("explorerFileDialog").toBool(), true);
        QCOMPARE(int(dlg.fileMode()), int(QFileDialog::AnyFile));
        QCOMPARE(int(dlg.acceptMode()), int(QFileDialog::AcceptOpen));
        QVERIFY(dlg.options() == ExplorerFileDialog::Options());
        QVERIFY(dlg.confirmOverwrite());
        QCOMPARE(dlg.supportedSchemes(), QStringList{u"file"_s});
        QVERIFY(dlg.isModal());
        QVERIFY(dlg.selectedFiles().isEmpty());
        QVERIFY(dlg.selectedUrls().isEmpty());
        QVERIFY(dlg.selectedNameFilter().isEmpty());
        QVERIFY(dlg.nameFilters().isEmpty());
        QVERIFY(dlg.parts());
        QVERIFY(dlg.footer());
        QCOMPARE(dlg.directoryPath(), home_.path());   // no memory of a last folder: the default is the home folder
    }
    void titleFollowsTheModeUntilTheCallerSetsOne() {
        QCoreApplication::removeTranslator(&english_);   // this slot reads the Portuguese titles of the source
        const auto englishBack = qScopeGuard([this] { QCoreApplication::installTranslator(&english_); });
        ExplorerFileDialog dlg;
        QCOMPARE(dlg.windowTitle(), u"Abrir"_s);
        dlg.setAcceptMode(QFileDialog::AcceptSave);
        QCOMPARE(dlg.windowTitle(), u"Salvar como"_s);
        dlg.setFileMode(QFileDialog::Directory);
        dlg.setAcceptMode(QFileDialog::AcceptOpen);
        QCOMPARE(dlg.windowTitle(), u"Selecionar pasta"_s);
        ExplorerFileDialog named(nullptr, u"Exportar menu"_s);
        named.setAcceptMode(QFileDialog::AcceptSave);
        QCOMPARE(named.windowTitle(), u"Exportar menu"_s);   // the caller's caption wins over the mode's
        dlg.setWindowTitle(u"Meu título"_s);
        dlg.setAcceptMode(QFileDialog::AcceptSave);
        QCOMPARE(dlg.windowTitle(), u"Meu título"_s);
    }
    void optionsAndConfirmOverwrite() {
        ExplorerFileDialog dlg;
        dlg.setOption(QFileDialog::DontConfirmOverwrite);
        QVERIFY(!dlg.confirmOverwrite());
        QVERIFY(dlg.testOption(QFileDialog::DontConfirmOverwrite));
        dlg.setConfirmOverwrite(true);
        QVERIFY(dlg.confirmOverwrite());
        QVERIFY(!dlg.testOption(QFileDialog::DontConfirmOverwrite));
        dlg.setOptions(QFileDialog::DontConfirmOverwrite | QFileDialog::ReadOnly);
        QVERIFY(!dlg.confirmOverwrite());   // setOptions keeps the two in step too
        dlg.setOptions({});
        QVERIFY(dlg.confirmOverwrite());
    }
    void nameFiltersAndSelection() {
        ExplorerFileDialog dlg(nullptr, u"t"_s, QString(), u"Texto (*.txt *.md);;Todos (*)"_s);
        QCOMPARE(dlg.nameFilters(), (QStringList{u"Texto (*.txt *.md)"_s, u"Todos (*)"_s}));
        QCOMPARE(dlg.selectedNameFilter(), u"Texto (*.txt *.md)"_s);   // the first one is selected, like QFileDialog
        QSignalSpy spy(&dlg, &ExplorerFileDialog::filterSelected);
        dlg.selectNameFilter(u"Todos (*)"_s);
        QCOMPARE(dlg.selectedNameFilter(), u"Todos (*)"_s);
        QCOMPARE(spy.count(), 1);
        dlg.selectNameFilter(u"não existe (*.zzz)"_s);   // unknown: ignored
        QCOMPARE(dlg.selectedNameFilter(), u"Todos (*)"_s);
        dlg.setNameFilters({u"A (*.a)"_s, u"B (*.b)"_s});   // a new list selects its first filter
        QCOMPARE(dlg.selectedNameFilter(), u"A (*.a)"_s);
        dlg.setNameFilter(u"C (*.c);;D (*.d);;E (*.e)"_s);   // ";;" in one string
        QCOMPARE(dlg.nameFilters().size(), 3);
        dlg.setNameFilter(QString());
        QVERIFY(dlg.nameFilters().isEmpty());
        QVERIFY(dlg.selectedNameFilter().isEmpty());
    }
    void nameFilterReachesTheChildren() {
        ExplorerFileDialog dlg(nullptr, u"t"_s, QString(), u"Texto (*.txt);;Todos (*)"_s);
        dlg.selectNameFilter(u"Todos (*)"_s);
        QCOMPARE(dlg.footer()->currentFilter(), 1);
        // the footer is what the user changes: its signal drives the dialog and the public signal
        QSignalSpy spy(&dlg, &ExplorerFileDialog::filterSelected);
        Q_EMIT dlg.footer()->filterChanged(0);
        QCOMPARE(dlg.selectedNameFilter(), u"Texto (*.txt)"_s);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.value(0).value(0).toString(), u"Texto (*.txt)"_s);
        Q_EMIT dlg.footer()->filterChanged(7);   // out of range: ignored
        QCOMPARE(dlg.selectedNameFilter(), u"Texto (*.txt)"_s);
        Q_EMIT dlg.footer()->filterChanged(-1);
        QCOMPARE(dlg.selectedNameFilter(), u"Texto (*.txt)"_s);
    }
    void labelsAndSuffixReachTheFooter() {
        ExplorerFileDialog dlg;
        dlg.setLabelText(QFileDialog::Accept, u"Importar"_s);
        QCOMPARE(dlg.labelText(QFileDialog::Accept), u"Importar"_s);
        dlg.setDefaultSuffix(u"json"_s);
        QCOMPARE(dlg.defaultSuffix(), u"json"_s);
        dlg.setSupportedSchemes({u"file"_s, u"sftp"_s});
        QCOMPARE(dlg.supportedSchemes(), (QStringList{u"file"_s, u"sftp"_s}));
        QVERIFY(realFooter(dlg));
        QCOMPARE(dlg.footer()->acceptButton()->text().remove(u'&'), u"Importar"_s);
    }

    // ---- directory, selectFile ------------------------------------------------------------------------------------------------------
    void directoryIsNormalisedAndReachesTheChildren() {
        QDir(home_.path()).mkpath(u"a/b"_s);
        ExplorerFileDialog dlg;
        dlg.setDirectory(home_.path() + u"/a/b/../b/"_s);
        QCOMPARE(dlg.directoryPath(), home_.path() + u"/a/b"_s);
        QCOMPARE(dlg.directoryUrl(), QUrl::fromLocalFile(home_.path() + u"/a/b"_s));
        QCOMPARE(dlg.footer()->directory(), home_.path() + u"/a/b"_s);
        dlg.setDirectory(QUrl::fromLocalFile(home_.path() + u"/a"_s));
        QCOMPARE(dlg.directoryPath(), home_.path() + u"/a"_s);
        dlg.setDirectory(QUrl(u"sftp://host.invalid/x"_s));   // phase 1: only local folders
        QCOMPARE(dlg.directoryPath(), home_.path() + u"/a"_s);
        dlg.setDirectory(QUrl(u"file://host/share/x"_s));   // a UNC / host form is not a silent network access
        QCOMPARE(dlg.directoryPath(), home_.path() + u"/a"_s);
        dlg.selectUrl(QUrl(u"file://host/share/x.txt"_s));
        QVERIFY(dlg.footer()->fileName().isEmpty());
        const QString before = QDir::currentPath();
        dlg.setDirectory(u"a/b"_s);   // relative: against the working folder, never a surprise
        QCOMPARE(dlg.directoryPath(), QDir::cleanPath(before + u"/a/b"_s));
    }
    void aFilePathAsTheStartingPointSelectsTheName() {
        QFile f(home_.path() + u"/menu.json"_s);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        {   // existing file
            ExplorerFileDialog dlg(nullptr, u"t"_s, home_.path() + u"/menu.json"_s);
            QCOMPARE(dlg.directoryPath(), home_.path());
            QCOMPARE(dlg.footer()->fileName(), u"menu.json"_s);
        }
        {   // a name that does not exist yet in an existing folder (the menu editor's export)
            ExplorerFileDialog dlg(nullptr, u"t"_s, home_.path() + u"/novo.json"_s);
            QCOMPARE(dlg.directoryPath(), home_.path());
            QCOMPARE(dlg.footer()->fileName(), u"novo.json"_s);
        }
        {   // a folder: enter it, no name
            QDir(home_.path()).mkpath(u"pasta"_s);
            ExplorerFileDialog dlg(nullptr, u"t"_s, home_.path() + u"/pasta"_s);
            QCOMPARE(dlg.directoryPath(), home_.path() + u"/pasta"_s);
            QVERIFY(dlg.footer()->fileName().isEmpty());
        }
        {   // nothing sensible (the parent does not exist): the home folder
            ExplorerFileDialog dlg(nullptr, u"t"_s, u"/nao/existe/mesmo/x.txt"_s);
            QCOMPARE(dlg.directoryPath(), home_.path());
        }
    }
    void selectFileAndSelectUrl() {
        QDir(home_.path()).mkpath(u"sel"_s);
        ExplorerFileDialog dlg;
        dlg.selectFile(home_.path() + u"/sel/x.txt"_s);
        QCOMPARE(dlg.directoryPath(), home_.path() + u"/sel");
        QCOMPARE(dlg.footer()->fileName(), u"x.txt"_s);
        dlg.selectFile(u"y.txt"_s);   // a bare name: in the current folder
        QCOMPARE(dlg.directoryPath(), home_.path() + u"/sel");
        QCOMPARE(dlg.footer()->fileName(), u"y.txt"_s);
        dlg.selectUrl(QUrl::fromLocalFile(home_.path() + u"/z.txt"_s));
        QCOMPARE(dlg.directoryPath(), home_.path());
        QCOMPARE(dlg.footer()->fileName(), u"z.txt"_s);
        dlg.selectUrl(QUrl(u"https://example.invalid/w.txt"_s));   // not local: nothing changes
        QCOMPARE(dlg.footer()->fileName(), u"z.txt"_s);
    }

    // ---- modes reach the children ---------------------------------------------------------------------------------------------------
    void modesConfigureTheChildren() {
        ExplorerFileDialog dlg;
        dlg.setFileMode(QFileDialog::Directory);
        QVERIFY(dlg.parts()->showOnlyDirs());   // the folder picker lists only folders (Windows: even without ShowDirsOnly)
        dlg.setFileMode(QFileDialog::ExistingFiles);
        QVERIFY(!dlg.parts()->showOnlyDirs());
        dlg.setFileMode(QFileDialog::Directory);
        QCOMPARE(int(dlg.fileMode()), int(QFileDialog::Directory));
        QVERIFY(dlg.parts()->showOnlyDirs());
    }

    // ---- results: the footer says what was chosen ---------------------------------------------------------------------------------
    void footerAcceptFinishesTheDialog() {
        ExplorerFileDialog dlg;
        dlg.setFileMode(QFileDialog::ExistingFiles);
        QSignalSpy one(&dlg, &ExplorerFileDialog::fileSelected), many(&dlg, &ExplorerFileDialog::filesSelected);
        const QStringList paths{home_.path() + u"/b.txt"_s, home_.path() + u"/a.txt"_s};
        acceptWith(dlg, paths);
        QCOMPARE(dlg.result(), int(QDialog::Accepted));
        QCOMPARE(dlg.selectedFiles(), paths);   // the order the footer gave
        QCOMPARE(dlg.selectedUrls(), (QList<QUrl>{QUrl::fromLocalFile(paths[0]), QUrl::fromLocalFile(paths[1])}));
        QCOMPARE(many.count(), 1);
        QCOMPARE(one.count(), 0);   // like QFileDialog: fileSelected only for exactly one file
        ExplorerFileDialog single;
        QSignalSpy one2(&single, &ExplorerFileDialog::fileSelected);
        acceptWith(single, {paths[0]});
        QCOMPARE(one2.count(), 1);
        QCOMPARE(one2.value(0).value(0).toString(), paths[0]);
    }
    void aSingleModeKeepsOnlyTheFirstPath() {
        for(auto mode : {QFileDialog::AnyFile, QFileDialog::ExistingFile, QFileDialog::Directory}) {
            ExplorerFileDialog dlg;
            dlg.setFileMode(mode);
            acceptWith(dlg, {home_.path() + u"/1"_s, home_.path() + u"/2"_s});
            QCOMPARE(dlg.selectedFiles(), QStringList{home_.path() + u"/1"_s});
        }
    }
    void nothingIsAcceptedWithoutAnAbsolutePath() {   // security: a footer bug (or a hostile signal) never produces a relative or empty answer
        ExplorerFileDialog dlg;
        acceptWith(dlg, {});
        QCOMPARE(dlg.result(), int(QDialog::Rejected));
        acceptWith(dlg, {QString()});
        QCOMPARE(dlg.result(), int(QDialog::Rejected));
        acceptWith(dlg, {u"relativo/x.txt"_s});
        QCOMPARE(dlg.result(), int(QDialog::Rejected));
        acceptWith(dlg, {home_.path() + u"/ok.txt"_s, u"relativo"_s});
        QCOMPARE(dlg.result(), int(QDialog::Rejected));
        QVERIFY(dlg.selectedFiles().isEmpty());
        QVERIFY(dlg.selectedUrls().isEmpty());
    }
    void rejectClearsTheAnswer() {
        ExplorerFileDialog dlg;
        acceptWith(dlg, {home_.path() + u"/x"_s});
        QVERIFY(!dlg.selectedFiles().isEmpty());
        dlg.reject();
        QVERIFY(dlg.selectedFiles().isEmpty());
        QCOMPARE(dlg.result(), int(QDialog::Rejected));
        ExplorerFileDialog dlg2;
        QSignalSpy rejected(&dlg2, &QDialog::rejected);
        Q_EMIT dlg2.footer()->rejectRequested();
        QCOMPARE(rejected.count(), 1);
    }
    void folderModeAcceptsTheCurrentFolderWhenTheFieldIsEmpty() {
        QDir(home_.path()).mkpath(u"fold"_s);
        ExplorerFileDialog dlg(nullptr, QString(), home_.path() + u"/fold"_s);
        dlg.setFileMode(QFileDialog::Directory);
        dlg.accept();   // Windows: "Selecionar pasta" with an empty field picks the folder being shown
        QCOMPARE(dlg.result(), int(QDialog::Accepted));
        QCOMPARE(dlg.selectedFiles(), QStringList{home_.path() + u"/fold"_s});
    }
    void staticsRunTheScriptAndReturnTheAnswer() {
        QCoreApplication::removeTranslator(&english_);   // this slot reads the Portuguese titles of the source
        const auto englishBack = qScopeGuard([this] { QCoreApplication::installTranslator(&english_); });
        const QString file = home_.path() + u"/chosen.txt"_s;
        {
            ScriptScope s([&](ExplorerFileDialog& d) {
                QCOMPARE(int(d.fileMode()), int(QFileDialog::ExistingFile));
                QCOMPARE(int(d.acceptMode()), int(QFileDialog::AcceptOpen));
                QCOMPARE(d.windowTitle(), u"Abrir isto"_s);
                QCOMPARE(d.selectedNameFilter(), u"Texto (*.txt)"_s);
                d.selectNameFilter(u"Todos (*)"_s);
                acceptWith(d, {file});
            });
            QString filter = u"Texto (*.txt)"_s;
            QCOMPARE(ExplorerFileDialog::getOpenFileName(nullptr, u"Abrir isto"_s, home_.path(), u"Texto (*.txt);;Todos (*)"_s, &filter), file);
            QCOMPARE(filter, u"Todos (*)"_s);
        }
        {
            ScriptScope s([&](ExplorerFileDialog& d) { QCOMPARE(int(d.fileMode()), int(QFileDialog::ExistingFiles)); acceptWith(d, {file, file + u"2"_s}); });
            QCOMPARE(ExplorerFileDialog::getOpenFileNames(), (QStringList{file, file + u"2"_s}));
        }
        {
            ScriptScope s([&](ExplorerFileDialog& d) {
                QCOMPARE(int(d.fileMode()), int(QFileDialog::AnyFile));
                QCOMPARE(int(d.acceptMode()), int(QFileDialog::AcceptSave));
                QVERIFY(!d.confirmOverwrite());
                acceptWith(d, {file});
            });
            QCOMPARE(ExplorerFileDialog::getSaveFileName(nullptr, QString(), QString(), QString(), nullptr, QFileDialog::DontConfirmOverwrite), file);
        }
        {
            ScriptScope s([&](ExplorerFileDialog& d) {
                QCOMPARE(int(d.fileMode()), int(QFileDialog::Directory));
                QVERIFY(d.testOption(QFileDialog::ShowDirsOnly));
                QCOMPARE(d.windowTitle(), u"Selecionar pasta"_s);
                d.accept();
            });
            QCOMPARE(ExplorerFileDialog::getExistingDirectory(nullptr, QString(), home_.path()), home_.path());
        }
        {
            ScriptScope s([&](ExplorerFileDialog& d) { acceptWith(d, {file}); });
            QCOMPARE(ExplorerFileDialog::getOpenFileUrl(nullptr, QString(), QUrl::fromLocalFile(home_.path())), QUrl::fromLocalFile(file));
            QCOMPARE(ExplorerFileDialog::getSaveFileUrl(), QUrl::fromLocalFile(file));
            QCOMPARE(ExplorerFileDialog::getOpenFileUrls(), QList<QUrl>{QUrl::fromLocalFile(file)});
        }
        {
            ScriptScope s([&](ExplorerFileDialog& d) { acceptWith(d, {home_.path()}); });
            QCOMPARE(ExplorerFileDialog::getExistingDirectoryUrl(), QUrl::fromLocalFile(home_.path()));
        }
    }
    void cancelReturnsTheCancelledValueAndLeavesTheFilter() {
        ScriptScope s([&](ExplorerFileDialog& d) { d.selectNameFilter(u"B (*.b)"_s); d.reject(); });
        QString filter = u"A (*.a)"_s;
        QVERIFY(ExplorerFileDialog::getOpenFileName(nullptr, QString(), QString(), u"A (*.a);;B (*.b)"_s, &filter).isEmpty());
        QCOMPARE(filter, u"A (*.a)"_s);
        QVERIFY(ExplorerFileDialog::getOpenFileNames().isEmpty());
        QVERIFY(ExplorerFileDialog::getSaveFileName().isEmpty());
        QVERIFY(ExplorerFileDialog::getExistingDirectory().isEmpty());
        QVERIFY(ExplorerFileDialog::getOpenFileUrl().isEmpty());
        QVERIFY(ExplorerFileDialog::getOpenFileUrls().isEmpty());
        QVERIFY(ExplorerFileDialog::getSaveFileUrl().isEmpty());
        QVERIFY(ExplorerFileDialog::getExistingDirectoryUrl().isEmpty());
    }
    void staticsPassTheParentToTheDialog() {   // the "Abrir com" chooser closes when the focus leaves its own chain: the file dialog must be ITS child
        QWidget owner;
        QWidget* seen = nullptr;
        ScriptScope s([&](ExplorerFileDialog& d) { seen = d.parentWidget(); d.reject(); });
        ExplorerFileDialog::getOpenFileName(&owner);
        QCOMPARE(seen, &owner);
    }

    // ---- navigation signals from the children --------------------------------------------------------------------------------------
    void navigationFromThePartsAndTheFooter() {
        QDir(home_.path()).mkpath(u"nav/sub"_s);
        ExplorerFileDialog dlg(nullptr, QString(), home_.path() + u"/nav"_s);
        QSignalSpy entered(&dlg, &ExplorerFileDialog::directoryEntered);
        Q_EMIT dlg.parts()->directoryChanged(home_.path() + u"/nav/sub"_s);
        QCOMPARE(dlg.directoryPath(), home_.path() + u"/nav/sub"_s);
        QCOMPARE(dlg.footer()->directory(), home_.path() + u"/nav/sub"_s);   // the footer resolves typed names against the folder shown
        QCOMPARE(entered.count(), 1);
        QCOMPARE(entered.value(0).value(0).toString(), home_.path() + u"/nav/sub"_s);
        Q_EMIT dlg.parts()->directoryChanged(home_.path() + u"/nav/sub"_s);   // the same folder again: no second signal
        QCOMPARE(entered.count(), 1);
        Q_EMIT dlg.footer()->directoryChanged(home_.path() + u"/nav"_s);   // a typed folder: the pane goes there
        QCOMPARE(dlg.directoryPath(), home_.path() + u"/nav"_s);
        QCOMPARE(entered.count(), 2);
    }
    void activatingAFolderEntersItAndAFileIsSubmitted() {
        QDir(home_.path()).mkpath(u"act/inner"_s);
        ExplorerFileDialog dlg(nullptr, QString(), home_.path() + u"/act"_s);
        dlg.setAcceptMode(QFileDialog::AcceptSave);
        dlg.setFileMode(QFileDialog::AnyFile);
        Q_EMIT dlg.parts()->activated(home_.path() + u"/act/inner"_s, true);
        QCOMPARE(dlg.directoryPath(), home_.path() + u"/act/inner"_s);
        QVERIFY(dlg.result() != QDialog::Accepted);   // never accepted by entering a folder
        QVERIFY(realFooter(dlg));
        Q_EMIT dlg.parts()->activated(home_.path() + u"/act/inner/f.txt"_s, false);
        // a file: its name goes to the footer, which decides (a new name in Save mode is accepted at once)
        const bool named = dlg.footer()->fileName() == u"f.txt"_s;
        const bool done = dlg.result() == QDialog::Accepted && dlg.selectedFiles() == QStringList{home_.path() + u"/act/inner/f.txt"_s};
        QVERIFY(named || done);
    }
    void currentChangedFollowsTheSelection() {
        ExplorerFileDialog dlg;
        QSignalSpy spy(&dlg, &ExplorerFileDialog::currentChanged);
        dlg.footer()->setFileName(u"digitado.txt"_s);
        Q_EMIT dlg.parts()->selectionChanged();   // an empty selection: the typed text is not wiped
        QCOMPARE(dlg.footer()->fileName(), u"digitado.txt"_s);
        QVERIFY(spy.count() >= 1);
    }

    // ---- window: frame, size, minimum, owner, position -------------------------------------------------------------------------------
    void theWindowHasTheMeasuredFrame() {
        ExplorerFileDialog dlg(nullptr, u"Abrir"_s);
        QVERIFY(showAndWait(&dlg));
        QVERIFY2(ExplorerDialogSkin::isDressed(&dlg), qPrintable(ExplorerDialogSkin::notDressedReason(&dlg)));
        auto* c = ExplorerDialogSkin::chromeOf(&dlg);
        QVERIFY(c);
        QCOMPARE(dlg.visibleSize(), QSize(ExplorerFileDialog::kVisibleWidth, ExplorerFileDialog::kVisibleHeight));
        QCOMPARE(c->visibleSize(), QSize(981, 690));
        QCOMPARE(dlg.size(), QSize(981, 690) + QSize(2 * c->margin(), 2 * c->margin()));
        QCOMPARE(c->caption(), ExplorerDialogChrome::Caption::CloseOnly);
        QVERIFY(c->closeButton()->isVisible());
        QVERIFY(!c->minimizeButton()->isVisible());   // only the X: no minimise / maximise
        QCOMPARE(ExplorerDialogChrome::kTitleHeight, 31);
        QVERIFY(dlg.windowFlags() & Qt::FramelessWindowHint);
        QVERIFY(ExplorerDialogSkin::resizableOf(&dlg));
        QVERIFY(dlg.isModal());
        QCOMPARE(dlg.windowModality(), Qt::ApplicationModal);
        QCOMPARE(dlg.windowType(), Qt::Dialog);
        QVERIFY(!(dlg.windowFlags() & Qt::WindowMinMaxButtonsHint));
    }
    void theMinimumIsMeasuredAndEnforced() {
        ExplorerFileDialog dlg;
        QVERIFY(showAndWait(&dlg));
        const int m = margin(dlg);
        QCOMPARE(dlg.minimumSize(), QSize(611 + 2 * m, 299 + 2 * m));
        dlg.resize(100, 100);
        QTRY_COMPARE(dlg.size(), QSize(611 + 2 * m, 299 + 2 * m));
        QCOMPARE(dlg.visibleSize(), QSize(611, 299));
        dlg.resize(900 + 2 * m, 600 + 2 * m);
        QTRY_COMPARE(dlg.visibleSize(), QSize(900, 600));   // bigger is allowed
    }
    void aWindowOwnerPlacesTheDialogAtItsCornerPlus8And31() {
        QWidget owner;
        owner.setGeometry(100, 80, 500, 400);
        QVERIFY(showAndWait(&owner));
        ExplorerFileDialog dlg(&owner);
        QVERIFY(showAndWait(&dlg));
        QCOMPARE(dlg.visibleFrameGlobal().topLeft(), owner.frameGeometry().topLeft() + QPoint(8, 31));
        QCOMPARE(dlg.parentWidget(), &owner);
        QVERIFY(dlg.windowHandle());
        QVERIFY(owner.windowHandle());
        QCOMPARE(dlg.windowHandle()->transientParent(), owner.windowHandle());   // the window manager keeps it over the owner, and off the taskbar
        QVERIFY(owner.isVisible());   // the owner is blocked, neither hidden nor closed
        QCOMPARE(QApplication::activeModalWidget(), &dlg);
    }
    void theDialogMovesToFitTheScreen() {
        QScreen* screen = QGuiApplication::primaryScreen();
        const QRect avail = screen->availableGeometry();
        QWidget owner;
        owner.setGeometry(avail.right() - 150, avail.bottom() - 120, 200, 100);
        QVERIFY(showAndWait(&owner));
        ExplorerFileDialog dlg(&owner);
        QVERIFY(showAndWait(&dlg));
        const QRect vis = dlg.visibleFrameGlobal();
        QVERIFY2(avail.contains(vis), qPrintable(rs(vis) + u" not inside "_s + rs(avail)));
        QCOMPARE(vis.right() + 1, avail.right() + 1);   // flush with the right edge, like Windows (rect right = 1440)
    }
    void withoutAnOwnerTheDialogIsCentredOnTheScreen() {
        // (unmeasured: Windows put the corner at the screen's 0,0 with no owner in one pass and at a position it may have remembered in another;
        // a Linux dialog in the corner would look broken, so: centred on the screen under the pointer, documented in the header)
        ExplorerFileDialog dlg;
        QVERIFY(showAndWait(&dlg));
        const QRect avail = dlg.screen()->availableGeometry();
        const QRect vis = dlg.visibleFrameGlobal();
        QVERIFY(avail.contains(vis));
        QVERIFY(qAbs(vis.center().x() - avail.center().x()) <= 2);
        QVERIFY(qAbs(vis.center().y() - avail.center().y()) <= 2);
        QVERIFY(!dlg.windowHandle()->transientParent());
    }
    void aCallerPositionIsRespected() {
        ExplorerFileDialog dlg;
        dlg.move(333, 222);
        QVERIFY(showAndWait(&dlg));
        QCOMPARE(dlg.pos(), QPoint(333, 222));
    }

    // ---- memory by an explicit key ---------------------------------------------------------------------------------------------------
    void sizeAndPositionAreRememberedOnlyUnderAnExplicitKey() {
        const QString file = storage_.path() + u"/file-dialog-windows.json"_s;
        QFile::remove(file);
        const QStringList before = treeOf(storage_.path());
        QRect saved;
        {
            ExplorerFileDialog dlg;   // no key: nothing is written
            QVERIFY(showAndWait(&dlg));
            const int m = margin(dlg);
            dlg.resize(820 + 2 * m, 560 + 2 * m);
            dlg.move(70, 60);
            QCoreApplication::processEvents();
            dlg.reject();
        }
        QCOMPARE(treeOf(storage_.path()), before);
        QVERIFY(!QFileInfo::exists(file));
        const QString key = u"{3f2504e0-4f89-11d3-9a0c-0305e82c3301}"_s;
        {
            ExplorerFileDialog dlg;
            dlg.setRememberKey(key);
            QCOMPARE(dlg.rememberKey(), key);
            QVERIFY(showAndWait(&dlg));
            QCOMPARE(dlg.visibleSize(), QSize(981, 690));   // first time under this key: the default
            const int m = margin(dlg);
            dlg.resize(820 + 2 * m, 560 + 2 * m);
            dlg.move(70, 60);
            QCoreApplication::processEvents();
            saved = dlg.visibleFrameGlobal();
            dlg.reject();   // Windows remembers even when cancelled
        }
        QVERIFY(QFileInfo::exists(file));
        constexpr auto others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
        QCOMPARE(QFile::permissions(file) & others, QFileDevice::Permissions());
        QCOMPARE(treeOf(storage_.path()), before + QStringList{file});   // one file, nothing else (no history, no recent names)
        {
            ExplorerFileDialog dlg;
            dlg.setRememberKey(key);
            QVERIFY(showAndWait(&dlg));
            QCOMPARE(dlg.visibleSize(), QSize(820, 560));
            QCOMPARE(dlg.visibleFrameGlobal(), saved);
            dlg.reject();
        }
        {
            ExplorerFileDialog dlg;   // another key and no key: the default
            dlg.setRememberKey(u"{other}"_s);
            QVERIFY(showAndWait(&dlg));
            QCOMPARE(dlg.visibleSize(), QSize(981, 690));
        }
        {
            ExplorerFileDialog dlg;
            QVERIFY(showAndWait(&dlg));
            QCOMPARE(dlg.visibleSize(), QSize(981, 690));
        }
    }
    // The pane the user dragged to a width comes back at that width under the same key (with the size and position), and only under it.
    void theNavPaneWidthTheUserChoseIsRememberedWithTheWindow() {
        const auto gap = [](ExplorerFileDialog& dlg) {   // a point of the divider, in the dialog's coordinates
            QWidget* nav = dlg.parts()->navPane();
            return dlg.parts()->mapTo(&dlg, QPoint(nav->geometry().right() + 3, nav->geometry().center().y()));
        };
        const QString key = u"{5d1f0e60-4f89-11d3-9a0c-0305e82c3301}"_s;
        int chosen = 0;
        {
            ExplorerFileDialog dlg;
            dlg.setRememberKey(key);
            QVERIFY(showAndWait(&dlg));
            QTest::qWait(150);
            if(dlg.devicePixelRatioF() != 1.0) QSKIP("real mouse events are asserted at DPR 1 only");
            const int before = dlg.parts()->navPane()->width();
            const QPoint from = gap(dlg);
            QWindow* win = dlg.windowHandle();   // the platform window delivers to the child under the point (QTest's widget overloads do not)
            QVERIFY(win);
            QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, from);
            for(int i = 1; i <= 8; ++i) { QTest::mouseMove(win, from + QPoint(10 * i, 0)); QCoreApplication::processEvents(); }
            QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, from + QPoint(80, 0));
            QCoreApplication::processEvents();
            chosen = dlg.parts()->navPane()->width();
            QVERIFY2(qAbs(chosen - (before + 80)) <= 2, qPrintable(u"%1 -> %2"_s.arg(before).arg(chosen)));
            dlg.reject();
        }
        {
            ExplorerFileDialog dlg;
            dlg.setRememberKey(key);
            QVERIFY(showAndWait(&dlg));
            QTest::qWait(150);
            QCOMPARE(dlg.parts()->navPane()->width(), chosen);
            QVERIFY(dlg.parts()->view()->width() >= 240);
            dlg.reject();
        }
        {
            ExplorerFileDialog dlg;   // another key: the default width
            dlg.setRememberKey(u"{other-nav}"_s);
            QVERIFY(showAndWait(&dlg));
            QTest::qWait(150);
            QVERIFY(dlg.parts()->navPane()->width() < chosen);
            dlg.reject();
        }
    }
    // W31-persist: the widths of the columns the user dragged come back with the pane and the window under the same key, and only under it.
    // Real presses / moves / releases through the platform window; "closing and reopening" = a new dialog object; the JSON is read back and holds no path / name.
    void theColumnsAndThePaneTheUserDraggedComeBackUnderTheSameKeyOnly() {
        QDir(home_.path()).mkpath(u"persist"_s);
        const QString folder = home_.path() + u"/persist"_s, secret = u"segredo-do-usuario.txt"_s;
        { QFile f(folder + u"/"_s + secret); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        const QString key = u"com.example.PersistApp"_s;
        const auto drag = [](ExplorerFileDialog& dlg, QPoint from, int dx) {
            QWindow* win = dlg.windowHandle();
            QVERIFY(win);
            QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, from);
            for(int i = 1; i <= 8; ++i) { QTest::mouseMove(win, from + QPoint(dx * i / 8, 0)); QCoreApplication::processEvents(); }
            QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, from + QPoint(dx, 0));
            QCoreApplication::processEvents();
        };
        const auto cols = [](ExplorerFileDialog& dlg) {
            auto* t = qobject_cast<QTreeView*>(dlg.parts()->view()->childView());
            QList<int> l; for(int v = 0; v < 4; ++v) l << t->header()->sectionSize(t->header()->logicalIndex(v));
            return l;
        };
        const auto open = [&](ExplorerFileDialog& dlg, const QString& k) {
            dlg.setRememberKey(k);
            dlg.setDirectory(folder);
            dlg.selectFile(secret);
            QVERIFY(showAndWait(&dlg));
            QTRY_COMPARE_WITH_TIMEOUT(qobject_cast<QTreeView*>(dlg.parts()->view()->childView())->model()->rowCount(), 1, 5000);
            QTest::qWait(300);
        };
        QList<int> chosenCols, defaultCols;
        int chosenNav = 0, defaultNav = 0;
        QSize chosenSize;
        {
            ExplorerFileDialog dlg;
            open(dlg, key);
            if(dlg.devicePixelRatioF() != 1.0) QSKIP("real mouse events are asserted at DPR 1 only");
            defaultCols = cols(dlg); defaultNav = dlg.parts()->navPane()->width();
            QCOMPARE(dlg.parts()->view()->userColumnWidths(), (QList<int>{0, 0, 0, 0}));
            auto* t = qobject_cast<QTreeView*>(dlg.parts()->view()->childView());
            QHeaderView* h = t->header();
            const auto divider = [&](int visual) {   // right edge of a column, in the dialog's coordinates
                const int logical = h->logicalIndex(visual);
                return h->viewport()->mapTo(&dlg, QPoint(h->sectionViewportPosition(logical) + h->sectionSize(logical) - 1, 10));
            };
            drag(dlg, divider(1), +35);    // Data
            drag(dlg, divider(0), -60);    // Name
            QWidget* nav = dlg.parts()->navPane();
            drag(dlg, dlg.parts()->mapTo(&dlg, QPoint(nav->geometry().right() + 3, nav->geometry().center().y())), +45);
            chosenCols = cols(dlg); chosenNav = dlg.parts()->navPane()->width(); chosenSize = dlg.visibleSize();
            QVERIFY(qAbs(chosenCols.at(1) - (defaultCols.at(1) + 35)) <= 2);
            QVERIFY(chosenCols.at(0) < defaultCols.at(0) - 40);
            QVERIFY(qAbs(chosenNav - (defaultNav + 45)) <= 2);
            QTest::qWait(600);   // the debounce of the column change
            dlg.reject();        // Cancel remembers too
        }
        // what was written: numbers + the key; no folder, no file name
        const QByteArray json = [&] { QFile f(storage_.path() + u"/file-dialog-windows.json"_s); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }();
        QVERIFY(json.contains(key.toUtf8()));
        QVERIFY(json.contains("\"cols\""));
        QVERIFY(!json.contains(secret.toUtf8()) && !json.contains("persist") && !json.contains(home_.path().toUtf8()) && !json.contains("segredo"));
        {
            ExplorerFileDialog dlg;   // the same key: the same widths
            open(dlg, key);
            QCOMPARE(dlg.visibleSize(), chosenSize);
            QCOMPARE(dlg.parts()->navPane()->width(), chosenNav);
            QCOMPARE(dlg.parts()->view()->userColumnWidths().at(0), chosenCols.at(0));
            QCOMPARE(dlg.parts()->view()->userColumnWidths().at(1), chosenCols.at(1));
            QCOMPARE(dlg.parts()->view()->userColumnWidths().at(2), 0);
            const QList<int> back = cols(dlg);
            QCOMPARE(back.at(0), chosenCols.at(0));
            QCOMPARE(back.at(1), chosenCols.at(1));
            QCOMPARE(back.at(2), chosenCols.at(2));   // the untouched ones kept their measured width
            QCOMPARE(back.at(3), chosenCols.at(3));
            dlg.reject();
        }
        {
            ExplorerFileDialog dlg;   // another key and no key: the defaults
            open(dlg, u"com.example.OtherApp"_s);
            QCOMPARE(cols(dlg), defaultCols);
            QCOMPARE(dlg.parts()->navPane()->width(), defaultNav);
            QCOMPARE(dlg.visibleSize(), QSize(981, 690));
            dlg.reject();
        }
        {
            ExplorerFileDialog dlg;
            open(dlg, QString());
            QCOMPARE(cols(dlg), defaultCols);
            dlg.reject();
        }
    }
    void anInvalidKeyOrNoStorageRemembersNothing() {
        const QStringList before = treeOf(storage_.path());
        const QStringList keys{u"../x"_s, u"a/b"_s, u"x y"_s, QString(81, u'k'), u"ç"_s, u"a\nb"_s};
        for(const QString& key : keys) {
            ExplorerFileDialog dlg;
            dlg.setRememberKey(key);
            QVERIFY2(dlg.rememberKey().isEmpty(), qPrintable(key));
            QVERIFY(showAndWait(&dlg));
            const int m = margin(dlg);
            dlg.resize(900 + 2 * m, 700 + 2 * m);
            dlg.reject();
        }
        ExplorerFd::Environment env = ExplorerFd::environment();
        const QString keep = env.storageDir;
        env.storageDir.clear();   // no storage folder: remember nothing, whatever the key
        ExplorerFd::setEnvironment(env);
        {
            ExplorerFileDialog dlg;
            dlg.setRememberKey(u"{valid}"_s);
            QVERIFY(showAndWait(&dlg));
            dlg.reject();
        }
        env.storageDir = keep;
        ExplorerFd::setEnvironment(env);
        QCOMPARE(treeOf(storage_.path()), before);
        QFile f(storage_.path() + u"/file-dialog-windows.json"_s);
        if(f.open(QIODevice::ReadOnly)) QVERIFY(!f.readAll().contains("valid"));
    }
    // p20: the sizes of the wheel hold paths of folders: a key AND "remember each folder's view settings"
    void theSizesOfTheFoldersFollowTheSetting() {
        QTemporaryDir profile, folder;
        QVERIFY(profile.isValid() && folder.isValid());
        for(int i = 0; i < 5; ++i) { QFile f(folder.filePath(QString::number(i))); QVERIFY(f.open(QIODevice::WriteOnly)); }
        const ExplorerFd::Environment keep = ExplorerFd::environment();
        const auto restore = qScopeGuard([&] { ExplorerFd::setEnvironment(keep); });
        const auto edgeAfter = [&](bool remember, const QString& key, int notches) {
            ExplorerFd::Environment env = keep;
            env.storageDir = profile.path();
            env.rememberFolderViews = remember;
            ExplorerFd::setEnvironment(env);
            ExplorerFileDialog dlg(nullptr, QString(), folder.path());
            dlg.setRememberKey(key);
            if(!showAndWait(&dlg)) return -1;
            auto* view = dlg.parts()->view();
            for(int i = 0; i < 200 && view->model()->rowCount() < 5; ++i) QTest::qWait(20);
            for(int i = 0; i < notches; ++i) {
                QWidget* over = view->childView()->viewport();
                QTest::wheelEvent(dlg.windowHandle(), over->mapTo(&dlg, over->rect().center()), QPoint(0, 120), QPoint(), Qt::ControlModifier);
                QCoreApplication::processEvents();
            }
            const int edge = view->childView()->iconSize().width();
            dlg.reject();
            return edge;
        };
        const QString file = profile.filePath(u"file-dialog-views.json"_s);
        QCOMPARE(edgeAfter(false, u"{sizes}"_s, 4), 20);   // it works in the dialog that is open
        QVERIFY(!QFileInfo::exists(file));
        for(const QString& any : treeOf(profile.path())) { QFile f(any); QVERIFY(f.open(QIODevice::ReadOnly) && !f.readAll().contains(folder.path().toUtf8())); }
        QCOMPARE(edgeAfter(true, u"{sizes}"_s, 4), 20);
        QVERIFY(QFileInfo::exists(file));
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray was = f.readAll();
        QVERIFY(was.contains(folder.path().toUtf8()));
        QCOMPARE(edgeAfter(true, u"{sizes}"_s, 0), 20);
        QCOMPARE(edgeAfter(false, u"{sizes}"_s, 0), 16);   // off: what was stored is not used, and stays as it is
        QCOMPARE(edgeAfter(false, u"{sizes}"_s, 6), 23);
        f.close();
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), was);
    }
    void aRememberedPositionOffTheScreenFallsBack() {
        QFile f(storage_.path() + u"/file-dialog-windows.json"_s);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("[{\"key\":\"{offscreen}\",\"x\":99999,\"y\":-99999,\"w\":800,\"h\":500},{\"key\":\"{huge}\",\"x\":0,\"y\":0,\"w\":99999,\"h\":99999},{\"key\":\"{tiny}\",\"x\":0,\"y\":0,\"w\":10,\"h\":10}]");
        f.close();
        ExplorerFileDialog dlg;
        dlg.setRememberKey(u"{offscreen}"_s);
        QVERIFY(showAndWait(&dlg));
        const QRect avail = dlg.screen()->availableGeometry();
        QVERIFY(avail.contains(dlg.visibleFrameGlobal()));
        QCOMPARE(dlg.visibleSize(), QSize(800, 500));   // the size is kept, the position falls back to the default
        dlg.hide();
        ExplorerFileDialog huge;
        huge.setRememberKey(u"{huge}"_s);
        QVERIFY(showAndWait(&huge));
        QVERIFY(avail.contains(huge.visibleFrameGlobal()));   // never bigger than the screen
        huge.hide();
        ExplorerFileDialog tiny;
        tiny.setRememberKey(u"{tiny}"_s);
        QVERIFY(showAndWait(&tiny));
        QCOMPARE(tiny.visibleSize(), QSize(611, 299));   // never under the minimum
        tiny.hide();
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));   // garbage must not break anything
        f.write("not json at all \x01\x02");
        f.close();
        ExplorerFileDialog junk;
        junk.setRememberKey(u"{offscreen}"_s);
        QVERIFY(showAndWait(&junk));
        QCOMPARE(junk.visibleSize(), QSize(981, 690));
        junk.hide();
    }

    // ---- Esc / X / Alt+F4 ---------------------------------------------------------------------------------------------------------
    void escapeRejectsAndNeverAccepts() {
        ExplorerFileDialog dlg;
        QVERIFY(showAndWait(&dlg));
        QSignalSpy rejected(&dlg, &QDialog::rejected), accepted(&dlg, &QDialog::accepted);
        QTest::keyClick(&dlg, Qt::Key_Escape);
        QCOMPARE(rejected.count(), 1);
        QCOMPARE(accepted.count(), 0);
        QVERIFY(!dlg.isVisible());
        QVERIFY(dlg.selectedFiles().isEmpty());
    }
    void theCloseButtonAndAWindowCloseReject() {
        {
            ExplorerFileDialog dlg;
            QVERIFY(showAndWait(&dlg));
            QSignalSpy rejected(&dlg, &QDialog::rejected);
            auto* c = ExplorerDialogSkin::chromeOf(&dlg);
            QVERIFY(c);
            Q_EMIT c->closeRequested();   // the X of the title strip
            QCOMPARE(rejected.count(), 1);
            QVERIFY(!dlg.isVisible());
        }
        {
            ExplorerFileDialog dlg;
            QVERIFY(showAndWait(&dlg));
            QSignalSpy rejected(&dlg, &QDialog::rejected), accepted(&dlg, &QDialog::accepted);
            QVERIFY(dlg.windowHandle()->close());   // what Alt+F4 / the window manager's close asks for
            QTRY_COMPARE(rejected.count(), 1);
            QCOMPARE(accepted.count(), 0);
            QVERIFY(!dlg.isVisible());
        }
    }
    void escapeWithTheTypeComboFocusedStillCloses() {   // measured on Windows: Esc in the Type combo closes the dialog
        ExplorerFileDialog dlg(nullptr, u"t"_s, QString(), u"A (*.a);;B (*.b)"_s);
        QVERIFY(showAndWait(&dlg));
        QVERIFY(realFooter(dlg));
        dlg.footer()->typeCombo()->setFocus();
        QSignalSpy rejected(&dlg, &QDialog::rejected);
        QTest::keyClick(dlg.footer()->typeCombo(), Qt::Key_Escape);
        QCOMPARE(rejected.count(), 1);
    }

    // ---- input shield ----------------------------------------------------------------------------------------------------------------
    void theInputShieldSwallowsActivationRightAfterTheShow() {
        Probe probe;
        ExplorerFileDialog::setInputShieldMsForTesting(400);
        QCOMPARE(ExplorerFileDialog::inputShieldMs(), 400);
        ExplorerFileDialog dlg;
        dlg.installEventFilter(&probe);
        QVERIFY(showAndWait(&dlg));
        QVERIFY(dlg.inputShielded());
        QTest::keyClick(&dlg, Qt::Key_Return);
        QTest::keyClick(&dlg, Qt::Key_Space);
        QTest::keyClick(&dlg, Qt::Key_A);   // a letter the user is typing is NOT swallowed
        QTest::mouseClick(&dlg, Qt::LeftButton, {}, QPoint(dlg.width() / 2, dlg.height() / 2));
        QCOMPARE(probe.returns, 0);
        QCOMPARE(probe.spaces, 0);
        QCOMPARE(probe.letters, 1);
        QCOMPARE(probe.presses, 0);
        QTest::keyClick(&dlg, Qt::Key_Escape);   // Esc only cancels: never held back
        QCOMPARE(probe.escapes, 1);
        QVERIFY(!dlg.isVisible());
        dlg.show();   // a second show starts the clock again
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        QVERIFY(dlg.inputShielded());
        QTRY_VERIFY_WITH_TIMEOUT(!dlg.inputShielded(), 1500);
        QTest::keyClick(&dlg, Qt::Key_Return);
        QTest::keyClick(&dlg, Qt::Key_Space);
        QCOMPARE(probe.returns, 1);
        QCOMPARE(probe.spaces, 1);
        QTest::mouseClick(&dlg, Qt::LeftButton, {}, QPoint(dlg.width() / 2, dlg.height() / 2));
        QCOMPARE(probe.presses, 1);
        dlg.hide();
    }
    void aShieldOfZeroMillisecondsIsOff() {
        ExplorerFileDialog::setInputShieldMsForTesting(0);
        ExplorerFileDialog dlg;
        QVERIFY(showAndWait(&dlg));
        QVERIFY(!dlg.inputShielded());
    }
    void theInputShieldIsOwnedByTheDialogAndDiesWithIt() {
        // The shield is a plain QObject (no Q_OBJECT, so its class name is "QObject") installed as a filter on the application: with no parent it
        // outlived every dialog (LeakSanitizer: one object per opening). Contract: it hangs under the dialog and goes away with it.
        auto* dlg = new ExplorerFileDialog;
        QList<QPointer<QObject>> plain;
        for(QObject* c : dlg->children()) {
            if(!c->isWidgetType() && !qobject_cast<QLayout*>(c) && qstrcmp(c->metaObject()->className(), "QObject") == 0) plain.append(c);
        }
        QVERIFY2(!plain.isEmpty(), "the input shield is not a child of the dialog");
        delete dlg;
        for(const auto& p : plain) QVERIFY(p.isNull());
    }

    // ---- the chooser's focus-loss close ---------------------------------------------------------------------------------------------
    void theOwnerThatClosesOnFocusLossSurvivesItsFileDialogChild() {
        ExplorerFramedDialog owner(nullptr, u"Abrir com"_s, ExplorerDialogTheme::of(false));
        owner.setCloseOnDeactivate(true);
        owner.setClientSize(QSize(300, 200));
        QVERIFY(showAndWait(&owner));
        owner.activateWindow();
        QTRY_VERIFY(owner.isActiveWindow());
        ExplorerFileDialog dlg(&owner);   // exactly what explorerchooser.cpp does
        QVERIFY(showAndWait(&dlg));
        dlg.activateWindow();
        QTest::qWait(300);
        QVERIFY(owner.isVisible());
        QVERIFY(dlg.isVisible());
        dlg.reject();
    }

    // ---- focus and Tab order (need the real footer / parts) ----------------------------------------------------------------------
    void initialFocusIsTheNameField_data() {
        QTest::addColumn<int>("accept");
        QTest::addColumn<int>("mode");
        QTest::newRow("open") << int(QFileDialog::AcceptOpen) << int(QFileDialog::ExistingFile);
        QTest::newRow("save") << int(QFileDialog::AcceptSave) << int(QFileDialog::AnyFile);
        QTest::newRow("folder") << int(QFileDialog::AcceptOpen) << int(QFileDialog::Directory);
    }
    void initialFocusIsTheNameField() {
        QFETCH(int, accept);
        QFETCH(int, mode);
        ExplorerFileDialog dlg;
        dlg.setAcceptMode(ExplorerFileDialog::AcceptMode(accept));
        dlg.setFileMode(ExplorerFileDialog::FileMode(mode));
        QVERIFY(realFooter(dlg));
        QVERIFY(showAndWait(&dlg));
        dlg.activateWindow();
        QTRY_VERIFY(dlg.focusWidget());
        QWidget* fw = dlg.focusWidget();
        QVERIFY2(fw == dlg.footer()->nameCombo() || dlg.footer()->nameCombo()->isAncestorOf(fw), fw->metaObject()->className());
        QVERIFY(dlg.footer()->acceptButton()->isDefault());   // the default button is the accept one (blue ring), in every mode
    }
    void aSuggestedNameIsSelectedWholeIncludingTheExtension() {
        ExplorerFileDialog dlg;
        dlg.setAcceptMode(QFileDialog::AcceptSave);
        dlg.selectFile(u"relatorio-novo.txt"_s);
        QVERIFY(realFooter(dlg));
        QVERIFY(showAndWait(&dlg));
        auto* edit = dlg.footer()->nameCombo()->lineEdit();
        QVERIFY(edit);
        QCOMPARE(edit->selectedText(), u"relatorio-novo.txt"_s);
    }
    void tabOrderIsTheMeasuredOne() {
        ExplorerFileDialog dlg;
        QVERIFY(realFooter(dlg) && dlg.parts()->view());
        QVERIFY(showAndWait(&dlg));
        dlg.activateWindow();
        QTRY_VERIFY(dlg.isActiveWindow());
        QTRY_VERIFY(dlg.parts()->navTree() != nullptr);   // the navigation pane is built one event-loop turn after the show
        QTest::qWait(150);
        dlg.footer()->nameCombo()->setFocus(Qt::OtherFocusReason);
        // measured (round2/F, real focus by GetGUIThreadInfo): Name -> Type -> Open -> Cancel -> Up -> address crumbs -> search -> commands ->
        // navigation pane -> list, then back to Name. The REAL Tab key walks it (Qt's own focus chain jumped from Cancel to the list).
        const auto where = [&](QWidget* fw) -> QString {
            const auto& f = *dlg.footer();
            if(!fw) return u"none"_s;
            if(fw == f.nameCombo() || f.nameCombo()->isAncestorOf(fw)) return u"name"_s;
            if(fw == f.typeCombo() || f.typeCombo()->isAncestorOf(fw)) return u"type"_s;
            if(fw == f.acceptButton()) return u"accept"_s;
            if(fw == f.cancelButton()) return u"cancel"_s;
            const auto& p = *dlg.parts();
            if(fw == p.upButton()) return u"up"_s;
            if(p.pathBar()->isAncestorOf(fw) || fw == p.pathBar()) return u"address"_s;
            if(fw == p.searchBox()) return u"search"_s;
            if(fw == p.organizeButton() || fw == p.newFolderButton() || fw == p.viewModeButton()) return u"command"_s;
            if(fw == p.navTree()) return u"pane"_s;
            if(fw == p.view()->childView() || p.view()->isAncestorOf(fw)) return u"list"_s;
            return u"other:"_s + QString::fromLatin1(fw->metaObject()->className());
        };
        QStringList seen;
        for(int i = 0; i < 40 && (i == 0 || seen.last() != u"name"_s); ++i) {
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
            const QString w = where(dlg.focusWidget());
            if(seen.isEmpty() || seen.last() != w) seen << w;   // several crumbs / commands in a row count once
        }
        QCOMPARE(seen, (QStringList{u"type"_s, u"accept"_s, u"cancel"_s, u"up"_s, u"address"_s, u"search"_s, u"command"_s, u"pane"_s, u"list"_s, u"name"_s}));
        // Shift+Tab goes back the same way
        QStringList back;
        for(int i = 0; i < 40 && (i == 0 || back.last() != u"name"_s); ++i) {
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab, Qt::ShiftModifier);
            const QString w = where(dlg.focusWidget());
            if(back.isEmpty() || back.last() != w) back << w;
        }
        QCOMPARE(back, (QStringList{u"list"_s, u"pane"_s, u"command"_s, u"search"_s, u"address"_s, u"up"_s, u"cancel"_s, u"accept"_s, u"type"_s, u"name"_s}));
    }

    // ---- FD-3: what the shell wires between the children (found by the batch reports) ----------------------------------------------
    static void touchFile(const QString& path) { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
    static QTreeView* listOf(ExplorerFileDialog& d) { return qobject_cast<QTreeView*>(d.parts()->view()->childView()); }
    static QStringList fileNames(ExplorerFileDialog& d) {
        QStringList out;
        for(const QString& n : d.parts()->visibleNames()) if(n.contains(u'.')) out << n;   // the fixtures' folders have no dot
        return out;
    }
    static bool waitForNames(ExplorerFileDialog& d, const QStringList& want) {
        for(int i = 0; i < 100; ++i) {
            if(fileNames(d) == want) return true;
            QTest::qWait(30);
        }
        return false;
    }

    void aTypedWildcardFiltersTheListAndSurvivesNavigation() {   // measured: `*.log` + Enter filters, the filter stays when another folder is opened
        QTemporaryDir dir(QDir::tempPath() + u"/fdw-XXXXXX"_s);
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkpath(u"sub"_s));
        touchFile(dir.path() + u"/a.log"_s); touchFile(dir.path() + u"/b.txt"_s);
        touchFile(dir.path() + u"/sub/c.log"_s); touchFile(dir.path() + u"/sub/d.txt"_s);
        ExplorerFileDialog dlg(nullptr, u"t"_s, dir.path(), u"Texto (*.txt);;Todos (*)"_s);
        QVERIFY(showAndWait(&dlg));
        QVERIFY2(waitForNames(dlg, {u"b.txt"_s}), qPrintable(fileNames(dlg).join(u',')));
        dlg.footer()->nameCombo()->lineEdit()->setText(u"*.log"_s);
        dlg.footer()->submit();
        QVERIFY2(waitForNames(dlg, {u"a.log"_s}), qPrintable(fileNames(dlg).join(u',')));
        QCOMPARE(dlg.result(), int(QDialog::Rejected));   // a pattern never accepts
        dlg.parts()->setDirectory(dir.path() + u"/sub"_s);
        QVERIFY2(waitForNames(dlg, {u"c.log"_s}), qPrintable(fileNames(dlg).join(u',')));   // it persisted
        dlg.footer()->typeCombo()->setCurrentIndex(1);   // the user picks a Type: it replaces the typed pattern
        Q_EMIT dlg.footer()->filterChanged(1);
        QVERIFY2(waitForNames(dlg, {u"c.log"_s, u"d.txt"_s}), qPrintable(fileNames(dlg).join(u',')));
    }
    void theFooterHasTheMeasuredHeightInEveryMode_data() {
        QTest::addColumn<int>("accept");
        QTest::addColumn<int>("mode");
        QTest::addColumn<int>("height");
        QTest::newRow("open") << int(QFileDialog::AcceptOpen) << int(QFileDialog::ExistingFile) << 81;
        QTest::newRow("folder") << int(QFileDialog::AcceptOpen) << int(QFileDialog::Directory) << 81;
        QTest::newRow("save") << int(QFileDialog::AcceptSave) << int(QFileDialog::AnyFile) << 156;   // Windows: the list ends 75 px higher (UIA: pane 198 px vs 274); pixel-measured footer rows 316..471 vs 391..471
    }
    void theFooterHasTheMeasuredHeightInEveryMode() {
        QFETCH(int, accept);
        QFETCH(int, mode);
        QFETCH(int, height);
        ExplorerFileDialog dlg;
        dlg.setAcceptMode(ExplorerFileDialog::AcceptMode(accept));
        dlg.setFileMode(ExplorerFileDialog::FileMode(mode));
        QVERIFY(showAndWait(&dlg));
        QTest::qWait(100);
        QCOMPARE(dlg.footer()->height(), height);
        QCOMPARE(dlg.footer()->height(), ExplorerFdFooter::heightFor(ExplorerFd::FileMode(mode), accept == QFileDialog::AcceptSave ? ExplorerFd::AcceptMode::AcceptSave : ExplorerFd::AcceptMode::AcceptOpen));
        QCOMPARE(dlg.visibleSize(), QSize(981, 690));   // the window is the same size; the list gives the room
        auto* c = ExplorerDialogSkin::chromeOf(&dlg);
        QVERIFY(c);
        const QRect parts = dlg.parts()->geometry();
        QCOMPARE(dlg.footer()->mapTo(&dlg, QPoint(0, 0)).y(), parts.bottom() + 1);
        QCOMPARE(dlg.footer()->mapTo(&dlg, QPoint(0, 0)).y() + height + 1, c->frameRect().bottom() + 1);   // + the 1 px border of the frame
        // switching the mode of a SHOWN dialog moves the same boundary
        dlg.setAcceptMode(accept == QFileDialog::AcceptSave ? QFileDialog::AcceptOpen : QFileDialog::AcceptSave);
        dlg.setFileMode(accept == QFileDialog::AcceptSave ? QFileDialog::ExistingFile : QFileDialog::AnyFile);
        QTest::qWait(100);
        QCOMPARE(dlg.footer()->height(), accept == QFileDialog::AcceptSave ? 81 : 156);
        QCOMPARE(dlg.visibleSize(), QSize(981, 690));
    }
    void execRunsTheTestScriptToo() {   // the CLI and the callers that build an instance (the "Abrir com" picker) use exec(), not a static
        ExplorerFileDialog dlg;
        dlg.setFileMode(QFileDialog::ExistingFile);
        int ran = 0;
        ScriptScope scope([&](ExplorerFileDialog& d) { ++ran; acceptWith(d, {home_.path() + u"/x.txt"_s}); });
        QCOMPARE(dlg.exec(), int(QDialog::Accepted));   // no event loop, no window
        QCOMPARE(ran, 1);
        QCOMPARE(dlg.selectedFiles(), QStringList{home_.path() + u"/x.txt"_s});
        ExplorerFileDialog second;
        ExplorerFileDialog::setScriptForTesting([&](ExplorerFileDialog&) { ++ran; });   // does nothing: the dialog stays rejected
        QCOMPARE(second.exec(), int(QDialog::Rejected));
        QVERIFY(second.selectedFiles().isEmpty());
        QVERIFY(!second.isVisible());
    }
    void severalSelectedFilesShowTheFocusedOneFirstAndComeBackInListOrder() {   // measured (extras): field = focused first, return = the list's order
        QTemporaryDir dir(QDir::tempPath() + u"/fdo-XXXXXX"_s);
        QVERIFY(dir.isValid());
        touchFile(dir.path() + u"/a.txt"_s);
        touchFile(dir.path() + u"/a\u00e7\u00facar e caf\u00e9.txt"_s);
        touchFile(dir.path() + u"/apresentacao.pptx"_s);
        ExplorerFileDialog dlg(nullptr, u"t"_s, dir.path());
        dlg.setFileMode(QFileDialog::ExistingFiles);
        QVERIFY(showAndWait(&dlg));
        QTRY_COMPARE(fileNames(dlg).size(), 3);
        const QStringList order = fileNames(dlg);   // whatever the list's sort puts first: the answer must follow IT
        QTreeView* tv = listOf(dlg);
        QVERIFY(tv && tv->model()->rowCount() == 3);
        // select in a different order than the list, focus (current item) on the LAST one
        tv->selectionModel()->select(tv->model()->index(1, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        tv->selectionModel()->select(tv->model()->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        tv->selectionModel()->setCurrentIndex(tv->model()->index(2, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        QTRY_VERIFY(!dlg.footer()->fileName().isEmpty());
        QCOMPARE(dlg.footer()->fileName(), ExplorerFd::selectionFieldText(order, 2));
        QVERIFY(dlg.footer()->fileName().startsWith(u'"' + order.at(2) + u'"'));
        dlg.accept();   // the field is untouched: the answer is the list's order
        QCOMPARE(dlg.result(), int(QDialog::Accepted));
        QCOMPARE(dlg.selectedFiles(), (QStringList{dir.path() + u'/' + order.at(0), dir.path() + u'/' + order.at(1), dir.path() + u'/' + order.at(2)}));
    }
    void editedFieldWinsTheOrder() {
        QTemporaryDir dir(QDir::tempPath() + u"/fdo-XXXXXX"_s);
        QVERIFY(dir.isValid());
        touchFile(dir.path() + u"/a.txt"_s); touchFile(dir.path() + u"/b.txt"_s);
        ExplorerFileDialog dlg(nullptr, u"t"_s, dir.path());
        dlg.setFileMode(QFileDialog::ExistingFiles);
        QVERIFY(showAndWait(&dlg));
        dlg.footer()->nameCombo()->lineEdit()->setText(u"\"b.txt\" \"a.txt\""_s);
        dlg.accept();
        QCOMPARE(dlg.selectedFiles(), (QStringList{dir.path() + u"/b.txt"_s, dir.path() + u"/a.txt"_s}));   // typed order
    }

    void theListKeepsItsMeasuredGeometryInsideTheDressedDialog() {   // the skin's generic rules (QHeaderView padding / borders, 1 px view frame, 12 px bars) must not reach the list
        QTemporaryDir dir(QDir::tempPath() + u"/fdg-XXXXXX"_s);
        QVERIFY(dir.isValid());
        for(int i = 0; i < 12; ++i) touchFile(dir.path() + u"/f%1.txt"_s.arg(i, 2, 10, QLatin1Char('0')));
        for(bool dark : {false, true}) {
            QApplication::setPalette(appPalette(dark));
            ExplorerFileDialog dlg(nullptr, u"t"_s, dir.path());
            QVERIFY(showAndWait(&dlg));
            QTRY_COMPARE(fileNames(dlg).size(), 12);
            QTreeView* tv = listOf(dlg);
            QVERIFY(tv);
            QTest::qWait(150);
            QCOMPARE(tv->header()->height(), 29);                      // 25 painted + 4 gap (measured: first item 31 px under the list top)
            QCOMPARE(tv->frameWidth(), 0);                             // no 1 px frame line around the list
            const int pitch = tv->visualRect(tv->model()->index(1, 0)).top() - tv->visualRect(tv->model()->index(0, 0)).top();
            QCOMPARE(pitch, 28);                                       // measured row pitch
            QCOMPARE(tv->visualRect(tv->model()->index(0, 0)).top(), 0);
            QVERIFY(tv->verticalScrollBar()->width() >= 14);           // the app's own bar, not the sheet's 12 px one
            dlg.hide();
        }
    }

    // ---- live theme: the frame, the footer band --------------------------------------------------------------------------------------
    void theFooterBandFollowsTheThemeLive() {
        ExplorerFileDialog dlg;
        QVERIFY(showAndWait(&dlg));
        QVERIFY(!ExplorerDialogSkin::darkOf(&dlg));
        auto band = [&]() {
            QTest::qWait(60);
            const QImage img = dlg.grab().toImage();
            const qreal dpr = img.devicePixelRatio();
            const QRect fr = ExplorerDialogSkin::chromeOf(&dlg)->frameRect();
            // the bottom strip of the frame (above the 1 px border): footer band colour, measured #F0F0F0 light / #383838 dark
            return QColor(img.pixel(qRound((fr.x() + 6) * dpr), qRound((fr.bottom() - 3) * dpr)));
        };
        QCOMPARE(band(), QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(appPalette(true));
        QTRY_VERIFY(ExplorerDialogSkin::darkOf(&dlg));
        QCOMPARE(band(), QColor(0x38, 0x38, 0x38));
        QApplication::setPalette(appPalette(false));
        QTRY_VERIFY(!ExplorerDialogSkin::darkOf(&dlg));
        QCOMPARE(band(), QColor(0xf0, 0xf0, 0xf0));
    }
    void theFrameEdgesAreExactlyTheMeasuredSize() {
        for(bool dark : {false, true}) {
            QApplication::setPalette(appPalette(dark));
            ExplorerFileDialog dlg(nullptr, u"Abrir"_s);
            QVERIFY(showAndWait(&dlg));
            auto* c = ExplorerDialogSkin::chromeOf(&dlg);
            QVERIFY(c);
            const QImage img = dlg.grab().toImage();
            const qreal dpr = img.devicePixelRatio();
            const QRect fr = c->frameRect();
            QCOMPARE(fr.size(), QSize(981, 690));
            // 981 x 690 logical (the user's capture): the frame edge is drawn (the 1 px border differs from the pixel 3 px inside it) on the four sides
            const auto px = [&](int x, int y) { return QColor::fromRgba(img.pixel(qBound(0, qRound(x * dpr), img.width() - 1), qBound(0, qRound(y * dpr), img.height() - 1))); };
            QCOMPARE(px(fr.x() + 300, fr.y() + 15).alpha(), 255);   // title strip
            // the crisp 1 device-pixel border sits on the LAST device pixel of each side: it differs from the pixel 3 logical px inside
            const auto dev = [&](int x, int y) { return QColor::fromRgba(img.pixel(qBound(0, x, img.width() - 1), qBound(0, y, img.height() - 1))); };
            const int left = qRound(fr.x() * dpr), right = qRound((fr.x() + fr.width()) * dpr) - 1, top = qRound(fr.y() * dpr), bottom = qRound((fr.y() + fr.height()) * dpr) - 1;
            const int inset = qRound(3 * dpr), midY = qRound((fr.y() + 200) * dpr), midX = qRound((fr.x() + 300) * dpr);
            QVERIFY(dev(left, midY) != dev(left + inset, midY));
            QVERIFY(dev(right, midY) != dev(right - inset, midY));
            QVERIFY(dev(midX, bottom) != dev(midX, bottom - inset));
            QCOMPARE(dev(right + 1, midY).alpha() < 255 || right + 1 >= img.width(), true);   // nothing painted outside the 981 px
            QVERIFY(top < bottom);
            dlg.hide();
        }
    }

    // w62: the dialog of a program that is NOT the app (the command line / the portal backend run a bare QApplication, a QFileDialog-compatible embedder
    // too) carries the application's icon, not the generic window and not the folder of the icon theme: on the window (QWidget::windowIcon, QWindow::icon,
    // what the window manager shows) and on the glyph the title draws.
    void theDialogOfABareApplicationCarriesTheAppIconOnTheWindowAndTheTitle() {
        QVERIFY2(QGuiApplication::windowIcon().isNull(), "this test needs an application without an icon of its own");
        ExplorerFileDialog dlg(nullptr, u"Abrir"_s, QDir::homePath());
        QStringList problems;
        const auto check = [&](const QString& what, const QIcon& icon) {
            for(const int edge : {16, 32, 48, 256}) {
                const double diff = FdAppIconRef::meanDifference(icon.pixmap(QSize(edge, edge), 1.0).toImage(), FdAppIconRef::packaged(QSize(edge, edge)));
                if(!(diff < 1.5)) problems << u"%1 at %2 px: mean difference %3"_s.arg(what).arg(edge).arg(diff);
            }
        };
        check(u"windowIcon before show"_s, dlg.windowIcon());
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        check(u"windowIcon"_s, dlg.windowIcon());
        QVERIFY(dlg.windowHandle());
        check(u"QWindow::icon"_s, dlg.windowHandle()->icon());
        auto* chrome = ExplorerDialogSkin::chromeOf(&dlg);
        QVERIFY(chrome);
        const double title = FdAppIconRef::meanDifference(chrome->titleIcon().pixmap(QSize(16, 16), 1.0).toImage(), FdAppIconRef::packaged(QSize(16, 16)));
        if(!(title < 1.5)) problems << u"the title glyph: mean difference %1"_s.arg(title);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }
    // ... and an icon the CALLER sets (before or after the first show) wins, on the window and on the title.
    void anIconTheCallerSetsWinsOverTheAppIcon() {
        QPixmap red(64, 64);
        red.fill(QColor(200, 30, 30));
        const QIcon mine(red);
        const auto isMine = [&](const QIcon& icon) { return icon.pixmap(QSize(16, 16), 1.0).toImage().pixelColor(8, 8).red() > 150 && icon.pixmap(QSize(16, 16), 1.0).toImage().pixelColor(8, 8).green() < 80; };
        {
            ExplorerFileDialog before(nullptr, u"Abrir"_s, QDir::homePath());
            before.setWindowIcon(mine);
            before.show();
            QVERIFY(QTest::qWaitForWindowExposed(&before));
            QVERIFY(isMine(before.windowIcon()));
            QVERIFY(before.windowHandle() && isMine(before.windowHandle()->icon()));
            auto* chrome = ExplorerDialogSkin::chromeOf(&before);
            QVERIFY(chrome && isMine(chrome->titleIcon()));
        }
        ExplorerFileDialog after(nullptr, u"Abrir"_s, QDir::homePath());
        after.show();
        QVERIFY(QTest::qWaitForWindowExposed(&after));
        after.setWindowIcon(mine);
        QTRY_VERIFY(ExplorerDialogSkin::chromeOf(&after) && isMine(ExplorerDialogSkin::chromeOf(&after)->titleIcon()));
        QVERIFY(after.windowHandle() && isMine(after.windowHandle()->icon()));
    }
};

QTEST_MAIN(TstFileDialog)
#include "tst_filedialog.moc"
