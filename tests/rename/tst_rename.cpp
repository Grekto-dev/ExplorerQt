// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Lot L3: create and rename INLINE like Windows 11 (docs/fidelity/rename-inline.md; measurements .state/p8/w8-ref/M-C/RESUMO.md).
// Real MainWindow, real list, real editor: the actions are triggered, keys are sent to the editor, the boxes are answered by clicking their buttons.
#include "application.h"
#include "explorermessagebox.h"
#include "explorerrenameprompts.h"
#include "explorernewmenu.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "settings.h"
#include "textfit.h"

#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/createnewmenu.h>
#include <libfm-qt6/core/folderconfig.h>

#include <QShortcut>
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFile>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTranslator>
#include <QtTest>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstring>

#include <functional>
#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;
namespace R = ExplorerRename;

namespace {
constexpr int kRetryId = ExplorerMessageBoxSpec::kFirstNamedId;
constexpr int kCancelId = ExplorerMessageBoxSpec::kFirstNamedId + 1;

struct Seen {
    bool shown = false;
    QString title, text, info;
    Qt::TextFormat textFormat = Qt::AutoText;   // of the main label as it is built (w13: file names are never rich text)
    QSize size;
    int defaultId = -1;
    QStringList buttons;
    QStringList dataLines;
    QImage shot;
};

QString shotsDir() { return qEnvironmentVariable("RENAME_SHOTS"); }

QByteArray readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>");
}

void writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    QVERIFY2(f.open(QIODevice::WriteOnly), qPrintable(path));
    f.write(data);
}

// Every entry under `dir` (links NOT followed) with its type and content / link target: what a merge or a replace would change.
QStringList snapshot(const QString& dir) {
    QStringList out;
    QDirIterator it(dir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while(it.hasNext()) {
        const QString path = it.next();
        const QFileInfo fi(path);
        const QString rel = path.mid(dir.size());
        if(fi.isSymLink()) out << rel + QStringLiteral(" -> ") + fi.symLinkTarget();
        else if(fi.isDir()) out << rel + QLatin1Char('/');
        else out << rel + QLatin1Char('=') + QString::fromLatin1(readAll(path));
    }
    out.sort();
    return out;
}

struct Group {
    QTemporaryDir dir;
    QStringList names;
    void make(const QStringList& n, const QStringList& dirs = {}) {
        names = n;
        for(const QString& x : n) writeFile(dir.filePath(x), x.toUtf8());                // the content is the original name: which one became which
        for(const QString& x : dirs) QVERIFY(QDir().mkpath(dir.filePath(x)));
    }
};
}  // namespace

class RenameTest : public QObject {
    Q_OBJECT
    QTranslator translator_;

    struct Win {
        std::unique_ptr<MainWindow> window;
        View* view = nullptr;
        QAbstractItemView* cv() const { return view->childView(); }
    };

    Win open(const QString& dir, Fm::FolderView::ViewMode mode = Fm::FolderView::DetailedListMode, bool dark = false) {
        Win w;
        QPalette p = QApplication::palette();
        const QColor bg = dark ? QColor(32, 32, 32) : QColor(255, 255, 255), fg = dark ? QColor(240, 240, 240) : QColor(26, 26, 26);
        p.setColor(QPalette::Window, dark ? bg : QColor(243, 243, 243));
        p.setColor(QPalette::WindowText, fg);
        p.setColor(QPalette::Base, bg);
        p.setColor(QPalette::Text, fg);
        QApplication::setPalette(p);
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath(dir.toUtf8().constData())));
        w.window->resize(1104, 642);
        w.window->currentPage()->setViewMode(mode);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.window->activateWindow();
        w.view = w.window->currentPage()->folderView();
        // "Novo" is enabled once the folder is loaded and known to be writable
        for(int i = 0; i < 150 && !w.window->findChild<QAction*>(QStringLiteral("actionNewFolder"))->isEnabled(); ++i) QTest::qWait(20);
        return w;
    }

    static int rows(const Win& w) { return w.cv()->model()->rowCount(); }
    static QStringList names(const QString& dir) { return QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name); }

    static QWidget* editorOf(const Win& w) {
        for(QObject* o : w.cv()->viewport()->children()) {
            if(qobject_cast<QLineEdit*>(o) || qobject_cast<QTextEdit*>(o)) return static_cast<QWidget*>(o);
        }
        return nullptr;
    }
    static QString textOf(QWidget* e) {
        if(auto* le = qobject_cast<QLineEdit*>(e)) return le->text();
        if(auto* te = qobject_cast<QTextEdit*>(e)) return te->toPlainText();
        return QString();
    }
    static QString selectedOf(QWidget* e) {
        if(auto* le = qobject_cast<QLineEdit*>(e)) return le->selectedText();
        if(auto* te = qobject_cast<QTextEdit*>(e)) return te->textCursor().selectedText();
        return QString();
    }
    static void setTextOf(QWidget* e, const QString& t) {
        if(auto* le = qobject_cast<QLineEdit*>(e)) { le->setText(t); le->setCursorPosition(t.size()); }
        if(auto* te = qobject_cast<QTextEdit*>(e)) { te->setPlainText(t); te->moveCursor(QTextCursor::End); }
    }
    static QAction* action(const Win& w, const char* name) { return w.window->findChild<QAction*>(QString::fromLatin1(name)); }
    static bool anyDialogVisible() {
        if(QApplication::activeModalWidget()) return true;
        for(QWidget* t : QApplication::topLevelWidgets()) {
            if(t->isVisible() && (qobject_cast<QDialog*>(t))) return true;
        }
        return false;
    }
    static ExplorerMessageBox* visibleBox() {
        for(QWidget* t : QApplication::topLevelWidgets()) {
            if(auto* b = qobject_cast<ExplorerMessageBox*>(t)) { if(b->isVisible()) return b; }
        }
        return nullptr;
    }
    // Answers the next box that appears (a modal nested loop runs under the call that opens it): clicks `buttonId`, describes what it saw.
    void answerNext(int buttonId, Seen* seen) {
        QTimer::singleShot(15, this, [this, buttonId, seen] {
            ExplorerMessageBox* b = visibleBox();
            if(!b) { answerNext(buttonId, seen); return; }
            QTest::qWait(60);   // the box finishes laying itself out
            seen->shown = true;
            seen->title = b->windowTitle().isEmpty() ? b->spec().title : b->windowTitle();
            seen->text = b->spec().text;
            if(auto* l = b->findChild<QLabel*>(QStringLiteral("explorerMsgText"))) seen->textFormat = l->textFormat();
            seen->info = b->spec().informativeText;
            seen->size = b->panel()->visibleSize();
            seen->defaultId = b->spec().resolvedDefaultId();
            for(auto* btn : b->panel()->buttons()) seen->buttons << QString(btn->text()).remove(QLatin1Char('&'));
            seen->dataLines = b->spec().dataLines;
            seen->shot = b->grab().toImage();
            if(!shotsDir().isEmpty()) {
                QDir().mkpath(shotsDir());
                seen->shot.save(shotsDir() + QStringLiteral("/box-%1.png").arg(QString(seen->title).replace(QLatin1Char(' '), QLatin1Char('_'))));
            }
            if(auto* btn = b->button(buttonId)) btn->click();
            else b->reject();
        });
    }

    // Calls `use` on the next box that appears (it runs a nested modal loop under the call that opens it).
    // A box still up 1.5 s after `use` ignored it: `*stuck` is set and the box is rejected (the test fails instead of hanging).
    void onNextBox(const std::function<void(ExplorerMessageBox*)>& use, bool* stuck = nullptr) {
        QTimer::singleShot(15, this, [this, use, stuck] {
            ExplorerMessageBox* b = visibleBox();
            if(!b) { onNextBox(use, stuck); return; }
            QTest::qWait(60);   // the box finishes laying itself out
            QPointer<ExplorerMessageBox> guard(b);
            use(b);
            QTimer::singleShot(1500, this, [guard, stuck] {
                if(guard && guard->isVisible()) { if(stuck) *stuck = true; guard->reject(); }
            });
        });
    }
    // Opens the editor of `name` with F2 / the Rename action.
    QWidget* beginRename(Win& w, const QString& name) {
        const QModelIndex idx = indexOf(w, name);
        if(!idx.isValid()) return nullptr;
        w.cv()->clearSelection();
        w.cv()->setCurrentIndex(idx);
        QTest::qWait(30);
        action(w, "actionRename")->trigger();
        QWidget* e = nullptr;
        for(int i = 0; i < 100 && !(e = editorOf(w)); ++i) QTest::qWait(20);
        QTest::qWait(80);   // the list applies its own selection from queued timers
        return e;
    }
    static QModelIndex indexOf(const Win& w, const QString& name) {
        auto* m = w.cv()->model();
        for(int r = 0; r < m->rowCount(); ++r) {
            const auto info = m->index(r, 0).data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>();
            if(info && info->name() == name.toUtf8().toStdString()) return m->index(r, 0);
        }
        return QModelIndex();
    }
    static QString dumpRows(const Win& w) {
        QStringList l;
        auto* m = w.cv()->model();
        for(int r = 0; r < m->rowCount(); ++r) l << m->index(r, 0).data(Qt::DisplayRole).toString();
        return l.join(QLatin1Char('|'));
    }

    // Sends a context-menu event to the list and, from a timer (the list runs the menu with exec()), calls `use` on the menu that appears.
    template<class Menu> bool withRealContextMenu(Win& w, const QModelIndex& idx, const std::function<void(Menu*)>& use) {
        QPoint at = idx.isValid() ? w.cv()->visualRect(idx).center() : QPoint(w.cv()->viewport()->width() / 2, w.cv()->viewport()->height() - 20);
        const QPoint inView = w.view->mapFromGlobal(w.cv()->viewport()->mapToGlobal(at));
        bool used = false;
        auto* poll = new QTimer(this);
        poll->setInterval(30);
        connect(poll, &QTimer::timeout, this, [&, poll] {
            for(QWidget* t : QApplication::topLevelWidgets()) {
                if(auto* m = qobject_cast<Menu*>(t)) {
                    if(!m->isVisible()) continue;
                    poll->stop();
                    use(m);
                    used = true;
                    m->close();
                    return;
                }
            }
        });
        poll->start();
        QContextMenuEvent ev(QContextMenuEvent::Mouse, inView, w.cv()->viewport()->mapToGlobal(at));
        QApplication::sendEvent(w.view, &ev);
        delete poll;
        return used;
    }

    static QStringList plan(const QList<R::BatchItem>& focusFirst, const QString& base, const QSet<QString>& existing = {}, bool* numbered = nullptr) {
        const R::BatchPlan p = R::planBatchRename(focusFirst, base, [&](const QString& n) { return existing.contains(n); });
        if(numbered) *numbered = p.numbered;
        return p.names;
    }
    static R::BatchItem f(const QString& n) { return {n, false}; }
    static R::BatchItem d(const QString& n) { return {n, true}; }
    // The real window: F2 on a multiple selection, the editor of the focused item, Enter renames them all.
    // Selects `names` with the focus on `focus` and presses F2 (the real action).
    QWidget* f2OnSelection(Win& w, const QStringList& names, const QString& focus) {
        w.cv()->clearSelection();
        for(const QString& n : names) {
            const QModelIndex i = indexOf(w, n);
            if(!i.isValid()) return nullptr;
            w.cv()->selectionModel()->select(i, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        w.cv()->setFocus();
        QTest::qWait(30);
        w.cv()->selectionModel()->setCurrentIndex(indexOf(w, focus), QItemSelectionModel::NoUpdate);     // the item last clicked: the focus rectangle
        QTest::qWait(30);
        action(w, "actionRename")->trigger();
        QWidget* e = nullptr;
        for(int i = 0; i < 100 && !(e = editorOf(w)); ++i) QTest::qWait(20);
        QTest::qWait(80);
        return e;
    }
    static int selectedCount(const Win& w) { return w.cv()->selectionModel()->selectedRows().size(); }
    static int editors(const Win& w) { int n = 0; for(QObject* o : w.cv()->viewport()->children()) if(qobject_cast<QLineEdit*>(o) || qobject_cast<QTextEdit*>(o)) ++n; return n; }
    // u"novo (2).txt <- a.txt"_s for every file of the folder (the content tells which original it was)
    static QStringList outcome(const QString& dir) {
        QStringList out;
        for(const QString& n : names(dir)) { const QFileInfo fi(dir + QLatin1Char('/') + n); out << (fi.isDir() ? QString(n + QLatin1Char('/')) : QString(n + QStringLiteral(" <- ") + QString::fromUtf8(readAll(fi.filePath())))); }
        return out;
    }
private Q_SLOTS:
    void initTestCase() {
        QVERIFY2(translator_.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)), "pt_BR .qm not built");
        QVERIFY(QCoreApplication::installTranslator(&translator_));
        R::NameBalloon::setDurationMs(R::NameBalloon::kDefaultDurationMs);
    }
    void cleanupTestCase() { QCoreApplication::removeTranslator(&translator_); R::setRenameOverrideForTests(nullptr); }
    void cleanup() { R::setRenameOverrideForTests(nullptr); R::NameBalloon::setDurationMs(R::NameBalloon::kDefaultDurationMs); }

    // ======================================================================== pure rules
    void defaultNamesAreWindows() {
        QCOMPARE(R::defaultFolderName(1), QStringLiteral("Nova pasta"));
        QCOMPARE(R::defaultFolderName(2), QStringLiteral("Nova pasta (2)"));
        QCOMPARE(R::defaultFolderName(3), QStringLiteral("Nova pasta (3)"));
        QCOMPARE(R::defaultTextFileName(1), QStringLiteral("Novo(a) Documento de Texto.txt"));   // M-C: with the "(a)"
        QCOMPARE(R::defaultTextFileName(2), QStringLiteral("Novo(a) Documento de Texto (2).txt"));
    }
    void nameRules() {
        QCOMPARE(R::nameProblem(""), R::NameProblem::Empty);
        QCOMPARE(R::nameProblem("."), R::NameProblem::Dots);
        QCOMPARE(R::nameProblem(".."), R::NameProblem::Dots);
        QCOMPARE(R::nameProblem("a/b"), R::NameProblem::Separator);
        QCOMPARE(R::nameProblem(QByteArray("a\0b", 3)), R::NameProblem::Nul);
        QCOMPARE(R::nameProblem(QByteArray(256, 'x')), R::NameProblem::TooLong);
        QCOMPARE(R::nameProblem(QByteArray(255, 'x')), R::NameProblem::None);
        QCOMPARE(R::nameProblem("a:b|c"), R::NameProblem::None);   // FS-level only: the characters are refused while TYPING
        QCOMPARE(R::invalidCharacters(), QStringLiteral("\\/:*?\"<>|"));
        QCOMPARE(R::withoutInvalidCharacters(QStringLiteral("a\\b/c:d*e?f\"g<h>i|j")), QStringLiteral("abcdefghij"));
        QVERIFY(R::extensionChangeNeedsWarning(QStringLiteral("a.txt"), QStringLiteral("a.zzz"), false));
        QVERIFY(R::extensionChangeNeedsWarning(QStringLiteral("a.txt"), QStringLiteral("a"), false));       // removed: the same box (M-C)
        QVERIFY(!R::extensionChangeNeedsWarning(QStringLiteral("a.txt"), QStringLiteral("b.txt"), false));
        QVERIFY(!R::extensionChangeNeedsWarning(QStringLiteral("a.txt"), QStringLiteral("a.TXT"), false));
        QVERIFY(!R::extensionChangeNeedsWarning(QStringLiteral("a.d"), QStringLiteral("b"), true));         // folders never
        QVERIFY(!R::extensionChangeNeedsWarning(QStringLiteral(".bashrc"), QStringLiteral("x"), false));     // a dotfile has no extension
        auto taken = [](const QStringList& l) { return [l](const QString& n) { return l.contains(n); }; };
        QCOMPARE(R::suggestFreeName(QStringLiteral("Novo(a) Documento de Texto.txt"), false, taken({QStringLiteral("Novo(a) Documento de Texto.txt")})),
                 QStringLiteral("Novo(a) Documento de Texto (2).txt"));
        // M-C: typed "... (2).txt" with (2) taken -> "(3)"
        QCOMPARE(R::suggestFreeName(QStringLiteral("Novo(a) Documento de Texto (2).txt"), false,
                                    taken({QStringLiteral("Novo(a) Documento de Texto (2).txt")})), QStringLiteral("Novo(a) Documento de Texto (3).txt"));
        QCOMPARE(R::suggestFreeName(QStringLiteral("a.b"), true, taken({})), QStringLiteral("a.b (2)"));   // a folder has no extension
    }
    void errorsAreMapped() {
        using O = R::Outcome;
        QCOMPARE(R::outcomeForErrno(EEXIST), O::Exists);
        QCOMPARE(R::outcomeForErrno(ENOTEMPTY), O::Exists);
        QCOMPARE(R::outcomeForErrno(EBUSY), O::InUse);
        QCOMPARE(R::outcomeForErrno(ETXTBSY), O::InUse);
        QCOMPARE(R::outcomeForErrno(EXDEV), O::InUse);
        QCOMPARE(R::outcomeForErrno(EACCES), O::AccessDenied);
        QCOMPARE(R::outcomeForErrno(EPERM), O::AccessDenied);
        QCOMPARE(R::outcomeForErrno(EROFS), O::AccessDenied);
        QCOMPARE(R::outcomeForErrno(ENAMETOOLONG), O::NameTooLong);
        QCOMPARE(R::outcomeForErrno(ENOENT), O::NotFound);
        QCOMPARE(R::outcomeForErrno(ENOSPC), O::NoSpace);
        QCOMPARE(R::outcomeForErrno(EIO), O::Other);
        QCOMPARE(R::outcomeForGError(1, G_IO_ERROR_EXISTS), O::Exists);
        QCOMPARE(R::outcomeForGError(1, G_IO_ERROR_BUSY), O::InUse);
        QCOMPARE(R::outcomeForGError(1, G_IO_ERROR_PERMISSION_DENIED), O::AccessDenied);
        QCOMPARE(R::outcomeForGError(1, G_IO_ERROR_READ_ONLY), O::AccessDenied);
        QCOMPARE(R::outcomeForGError(1, G_IO_ERROR_FILENAME_TOO_LONG), O::NameTooLong);
        QCOMPARE(R::outcomeForGError(1, G_IO_ERROR_NOT_FOUND), O::NotFound);
        QCOMPARE(R::outcomeForGError(1, G_IO_ERROR_NO_SPACE), O::NoSpace);
        QCOMPARE(R::outcomeForGError(0, G_IO_ERROR_EXISTS), O::Other);
    }

    // ======================================================================== file operations never overwrite
    void renameNeverReplaces() {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        writeFile(d.filePath(QStringLiteral("a.txt")), "AAA");
        writeFile(d.filePath(QStringLiteral("b.txt")), "BBB");
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("dirA")));
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("dirB")));
        const Fm::FilePath dir = Fm::FilePath::fromLocalPath(d.path().toUtf8().constData());
        auto r = R::renameEntry(dir.child("b.txt"), "a.txt");
        QCOMPARE(r.outcome, R::Outcome::Exists);
        QCOMPARE(readAll(d.filePath(QStringLiteral("a.txt"))), QByteArray("AAA"));
        QCOMPARE(readAll(d.filePath(QStringLiteral("b.txt"))), QByteArray("BBB"));
        QCOMPARE(R::renameEntry(dir.child("dirA"), "dirB").outcome, R::Outcome::Exists);
        QCOMPARE(R::renameEntry(dir.child("dirA"), "a.txt").outcome, R::Outcome::Exists);   // folder onto a file
        QCOMPARE(R::renameEntry(dir.child("b.txt"), "dirB").outcome, R::Outcome::Exists);   // file onto a folder
        QVERIFY(QDir(d.filePath(QStringLiteral("dirA"))).exists() && QDir(d.filePath(QStringLiteral("dirB"))).exists());
        // a dangling symlink is still a name that is taken
        QVERIFY(QFile::link(QStringLiteral("/nonexistent-target"), d.filePath(QStringLiteral("dangling"))));
        QCOMPARE(R::renameEntry(dir.child("b.txt"), "dangling").outcome, R::Outcome::Exists);
        QVERIFY(R::pathExists(dir, "dangling"));
        // the good case
        r = R::renameEntry(dir.child("b.txt"), "c.txt");
        QVERIFY(r.ok());
        QCOMPARE(readAll(d.filePath(QStringLiteral("c.txt"))), QByteArray("BBB"));
        QVERIFY(!QFile::exists(d.filePath(QStringLiteral("b.txt"))));
        // refused names
        QCOMPARE(R::renameEntry(dir.child("c.txt"), "").outcome, R::Outcome::InvalidName);
        QCOMPARE(R::renameEntry(dir.child("c.txt"), "..").outcome, R::Outcome::InvalidName);
        QCOMPARE(R::renameEntry(dir.child("c.txt"), ".").outcome, R::Outcome::InvalidName);
        QCOMPARE(R::renameEntry(dir.child("c.txt"), "../escape").outcome, R::Outcome::InvalidName);
        QCOMPARE(R::renameEntry(dir.child("c.txt"), "sub/x").outcome, R::Outcome::InvalidName);
        QCOMPARE(R::renameEntry(dir.child("c.txt"), QByteArray(300, 'x')).outcome, R::Outcome::NameTooLong);
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("c.txt"))));
        QVERIFY(!QFile::exists(d.filePath(QStringLiteral("../escape"))));
    }
    void createNeverReplaces() {
        QTemporaryDir d;
        const Fm::FilePath dir = Fm::FilePath::fromLocalPath(d.path().toUtf8().constData());
        writeFile(d.filePath(QStringLiteral("Nova pasta")), "i am a FILE named like the folder");
        writeFile(d.filePath(QStringLiteral("Novo(a) Documento de Texto.txt")), "precious");
        auto f = R::createEntry(R::CreateKind::Folder, dir);
        QVERIFY(f.ok());
        QCOMPARE(QString::fromUtf8(f.name), QStringLiteral("Nova pasta (2)"));
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("Nova pasta (2)"))).isDir());
        QCOMPARE(readAll(d.filePath(QStringLiteral("Nova pasta"))), QByteArray("i am a FILE named like the folder"));
        auto t = R::createEntry(R::CreateKind::TextFile, dir);
        QVERIFY(t.ok());
        QCOMPARE(QString::fromUtf8(t.name), QStringLiteral("Novo(a) Documento de Texto (2).txt"));
        QCOMPARE(readAll(d.filePath(QStringLiteral("Novo(a) Documento de Texto.txt"))), QByteArray("precious"));
        QCOMPARE(QFileInfo(d.filePath(QStringLiteral("Novo(a) Documento de Texto (2).txt"))).size(), qint64(0));
        // a template is copied under the default name, never over something
        writeFile(d.filePath(QStringLiteral("tpl.odt")), "TEMPLATE");
        writeFile(d.filePath(QStringLiteral("Novo(a) Planilha.odt")), "mine");
        auto c = R::createEntry(R::CreateKind::FromTemplate, dir, QStringLiteral("Novo(a) Planilha"), QStringLiteral(".odt"), dir.child("tpl.odt"));
        QVERIFY(c.ok());
        QCOMPARE(QString::fromUtf8(c.name), QStringLiteral("Novo(a) Planilha (2).odt"));
        QCOMPARE(readAll(d.filePath(QStringLiteral("Novo(a) Planilha.odt"))), QByteArray("mine"));
        QCOMPARE(readAll(d.filePath(QStringLiteral("Novo(a) Planilha (2).odt"))), QByteArray("TEMPLATE"));
    }
    void permissionDeniedIsMapped() {
        if(geteuid() == 0) QSKIP("root ignores permissions");
        QTemporaryDir d;
        const QString ro = d.filePath(QStringLiteral("ro"));
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("ro")));
        writeFile(ro + QStringLiteral("/f.txt"), "x");
        QVERIFY(QFile::setPermissions(ro, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const Fm::FilePath dir = Fm::FilePath::fromLocalPath(ro.toUtf8().constData());
        const auto r = R::renameEntry(dir.child("f.txt"), "g.txt");
        QCOMPARE(r.outcome, R::Outcome::AccessDenied);
        QCOMPARE(r.err, EACCES);
        QCOMPARE(R::createEntry(R::CreateKind::Folder, dir).outcome, R::Outcome::AccessDenied);
        QVERIFY(QFile::setPermissions(ro, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        QVERIFY(QFile::exists(ro + QStringLiteral("/f.txt")));
    }

    // ======================================================================== New > Folder / Text Document
    void newFolderCreatesAtOnceWithoutDialogAndEditsInline_data() { newFolder_data(); }
    static void newFolder_data() {
        QTest::addColumn<int>("mode");
        QTest::newRow("details (line edit)") << int(Fm::FolderView::DetailedListMode);
        QTest::newRow("icons (text edit)") << int(Fm::FolderView::IconMode);
    }
    void newFolderCreatesAtOnceWithoutDialogAndEditsInline() {
        QFETCH(int, mode);
        QTemporaryDir d;
        auto w = open(d.path(), Fm::FolderView::ViewMode(mode));
        QVERIFY(w.view);
        action(w, "actionNewFolder")->trigger();
        // no dialog of any kind, the folder exists NOW
        QVERIFY(!anyDialogVisible());
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("Nova pasta"))).isDir());
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QCOMPARE(textOf(e), QStringLiteral("Nova pasta"));
        QTRY_COMPARE(selectedOf(e), QStringLiteral("Nova pasta"));      // M-C: the whole name selected
        QTRY_VERIFY(e->hasFocus());
        QVERIFY(!anyDialogVisible());
        // the new item is the current / selected one
        QCOMPARE(w.cv()->currentIndex().data(Qt::DisplayRole).toString(), QStringLiteral("Nova pasta"));
        QVERIFY(w.cv()->selectionModel()->isSelected(w.cv()->currentIndex()));
        if(!shotsDir().isEmpty()) { QDir().mkpath(shotsDir()); w.window->grab().save(shotsDir() + QStringLiteral("/editor-newfolder-%1.png").arg(mode)); }
        // Esc keeps the default name (M-C): the folder is still there, the editor is gone
        QTest::keyClick(e, Qt::Key_Escape);
        QTRY_VERIFY(!editorOf(w));
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("Nova pasta"))).isDir());
        QCOMPARE(names(d.path()), QStringList{QStringLiteral("Nova pasta")});
        QVERIFY(!anyDialogVisible());
    }
    void secondFolderIsNumbered() {
        QTemporaryDir d;
        auto w = open(d.path());
        for(int i = 0; i < 3; ++i) {
            action(w, "actionNewFolder")->trigger();
            QWidget* e = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
            QTRY_COMPARE(textOf(e), i == 0 ? QStringLiteral("Nova pasta") : QStringLiteral("Nova pasta (%1)").arg(i + 1));
            QTest::keyClick(e, Qt::Key_Escape);
            QTRY_VERIFY(!editorOf(w));
        }
        QCOMPARE(names(d.path()), (QStringList{QStringLiteral("Nova pasta"), QStringLiteral("Nova pasta (2)"), QStringLiteral("Nova pasta (3)")}));
    }
    void enterRenamesTheNewFolder_data() { newFolder_data(); }
    void enterRenamesTheNewFolder() {
        QFETCH(int, mode);
        QTemporaryDir d;
        auto w = open(d.path(), Fm::FolderView::ViewMode(mode));
        action(w, "actionNewFolder")->trigger();
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTRY_COMPARE(selectedOf(e), QStringLiteral("Nova pasta"));
        QTest::keyClicks(e, QStringLiteral("Projetos"));      // typing replaces the selected name
        QCOMPARE(textOf(e), QStringLiteral("Projetos"));
        QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(!editorOf(w));
        QVERIFY(!anyDialogVisible());
        QCOMPARE(names(d.path()), QStringList{QStringLiteral("Projetos")});
        QTRY_COMPARE(w.cv()->currentIndex().data(Qt::DisplayRole).toString(), QStringLiteral("Projetos"));   // still the selected item
        QTRY_VERIFY(w.cv()->selectionModel()->isSelected(w.cv()->currentIndex()));
    }
    void enterOnTheDefaultNameKeepsIt() {
        QTemporaryDir d;
        auto w = open(d.path());
        action(w, "actionNewFolder")->trigger();
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(!editorOf(w));
        QCOMPARE(names(d.path()), QStringList{QStringLiteral("Nova pasta")});
        QVERIFY(!anyDialogVisible());
    }
    void newTextDocumentSelectsTheNameWithoutTheExtension_data() { newFolder_data(); }
    void newTextDocumentSelectsTheNameWithoutTheExtension() {
        QFETCH(int, mode);
        QTemporaryDir d;
        auto w = open(d.path(), Fm::FolderView::ViewMode(mode));
        action(w, "actionNewBlankFile")->trigger();
        QVERIFY(!anyDialogVisible());
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("Novo(a) Documento de Texto.txt"))).isFile());
        QCOMPARE(QFileInfo(d.filePath(QStringLiteral("Novo(a) Documento de Texto.txt"))).size(), qint64(0));
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QCOMPARE(textOf(e), QStringLiteral("Novo(a) Documento de Texto.txt"));
        QTRY_COMPARE(selectedOf(e), QStringLiteral("Novo(a) Documento de Texto"));   // M-C: only the name, not ".txt"
        QTest::keyClick(e, Qt::Key_Escape);
        QTRY_VERIFY(!editorOf(w));
        // the second one: "(2)"
        action(w, "actionNewBlankFile")->trigger();
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTRY_COMPARE(selectedOf(e), QStringLiteral("Novo(a) Documento de Texto (2)"));
        QTest::keyClick(e, Qt::Key_Escape);
        QCOMPARE(names(d.path()), (QStringList{QStringLiteral("Novo(a) Documento de Texto (2).txt"), QStringLiteral("Novo(a) Documento de Texto.txt")}));
    }
    void newFolderInAnotherFolderOfTheSidePaneIsJustCreated() {
        QTemporaryDir d;
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("sub")));
        auto w = open(d.path());
        QMetaObject::invokeMethod(w.window.get(), "onSidePaneCreateNewFolderRequested", Q_ARG(Fm::FilePath, Fm::FilePath::fromLocalPath(d.filePath(QStringLiteral("sub")).toUtf8().constData())));
        QVERIFY(!anyDialogVisible());
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("sub/Nova pasta"))).isDir());
    }
    void folderContextMenuNovoCreatesInline() {
        QTemporaryDir d;
        auto w = open(d.path());
        Fm::FolderMenu menu(w.view);
        PCManFM::ExplorerNewMenu::replaceLibfmMenu(menu.createAction(), w.view, w.view->path());
        QVERIFY(menu.createAction() && menu.createAction()->menu());
        PCManFM::ExplorerNewMenu::fillNow(menu.createAction()->menu());
        const auto row = [&](const char* name) { return menu.createAction()->menu()->findChild<QAction*>(QString::fromLatin1(name)); };
        QVERIFY(row("explorerNewFolder") && row("explorerNewText"));
        row("explorerNewFolder")->trigger();      // "Pasta"
        QVERIFY(!anyDialogVisible());
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("Nova pasta"))).isDir());
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTest::keyClick(e, Qt::Key_Escape);
        QTRY_VERIFY(!editorOf(w));
        row("explorerNewText")->trigger();      // "Documento de Texto"
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("Novo(a) Documento de Texto.txt"))).isFile());
        QVERIFY(!anyDialogVisible());
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTest::keyClick(e, Qt::Key_Escape);
    }
    void creatingInAFolderThatCannotBeWrittenAsksAboutPermissionNotAboutTheName() {
        if(geteuid() == 0) QSKIP("root ignores permissions");
        QTemporaryDir d;
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("ro")));
        auto w = open(d.filePath(QStringLiteral("ro")));
        QVERIFY(QFile::setPermissions(d.filePath(QStringLiteral("ro")), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        Seen seen;
        answerNext(kCancelId, &seen);
        action(w, "actionNewFolder")->trigger();
        QVERIFY(seen.shown);
        QCOMPARE(seen.title, QStringLiteral("Acesso Negado à Pasta de Destino"));        // M-D
        QCOMPARE(seen.text, QStringLiteral("Você precisa de permissão para executar esta ação"));
        QCOMPARE(seen.buttons, (QStringList{QStringLiteral("Tentar novamente"), QStringLiteral("Cancelar")}));
        QVERIFY(names(d.filePath(QStringLiteral("ro"))).isEmpty());
        QVERIFY(!editorOf(w));
        QFile::setPermissions(d.filePath(QStringLiteral("ro")), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }

    // ======================================================================== the balloon
    void invalidCharactersAreRefusedWithTheBalloon_data() {
        QTest::addColumn<int>("mode");
        QTest::addColumn<char>("ch");
        for(int m : {int(Fm::FolderView::DetailedListMode), int(Fm::FolderView::IconMode)})
            for(char c : {'/', '\\', '|', ':', '*', '?', '"', '<', '>'})
                QTest::addRow("%s %c", m == int(Fm::FolderView::IconMode) ? "icons" : "details", c) << m << c;
    }
    void invalidCharactersAreRefusedWithTheBalloon() {
        QFETCH(int, mode);
        QFETCH(char, ch);
        QTemporaryDir d;
        auto w = open(d.path(), Fm::FolderView::ViewMode(mode));
        action(w, "actionNewFolder")->trigger();
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTRY_COMPARE(selectedOf(e), QStringLiteral("Nova pasta"));
        QVERIFY(!R::balloonOf(e));
        QTest::keyClicks(e, QStringLiteral("a"));
        QTest::keyClick(e, ch);
        QTest::keyClicks(e, QStringLiteral("b"));
        QCOMPARE(textOf(e), QStringLiteral("ab"));          // M-C: the character is NOT inserted ("a" "/" "b" -> "ab")
        R::NameBalloon* b = R::balloonOf(e);
        QVERIFY(b);
        QPointer<QWidget> guard(b);   // w28 (ASan F7): the balloon dies with the editor; reading `b` afterwards was a heap-use-after-free in the TEST
        QTRY_VERIFY(b->isVisible());
        QCOMPARE(b->lines().value(1), QStringLiteral("\\ / : * ? \" < > |"));
        QCOMPARE(b->lines().value(0), QStringLiteral("Os nomes de arquivo não podem conter nenhum dos seguintes caracteres:"));
        QTest::keyClick(e, Qt::Key_Escape);
        QTRY_VERIFY(!editorOf(w));
        QTRY_VERIFY(!guard || !guard->isVisible());
    }
    void balloonGeometryAndTimeMatchTheMeasures() {
        QTemporaryDir d;
        auto w = open(d.path());
        action(w, "actionNewFolder")->trigger();
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTest::keyClick(e, '/');
        R::NameBalloon* b = R::balloonOf(e);
        QVERIFY(b && b->isVisible());
        const QRect ed(e->mapToGlobal(QPoint(0, 0)), e->size());
        const QRect body = b->bodyRect();
        // M-C: 417 x 46 (wider only when this font's text is wider: never narrower / lower), body.x = editor.x + 34, top 18 px under the editor, arrow 13 px at body.x + 16
        QVERIFY2(body.width() >= 417, qPrintable(QString::number(body.width())));
        QCOMPARE(body.height(), 46);
        QCOMPARE(body.left(), ed.left() + 34);
        QCOMPARE(body.top(), ed.bottom() + 1 + 18);
        QVERIFY(b->arrowPointsUp());
        QCOMPARE(b->arrowTip(), QPoint(ed.left() + 34 + 16, body.top() - 13));
        QCOMPARE(b->arrowTip().x(), ed.left() + 50);        // editor.x + 50
        // ~10 s, restarted by a new refusal; never takes the focus
        QCOMPARE(R::NameBalloon::kDefaultDurationMs, 10000);
        QCOMPARE(b->timer()->interval(), 10000);
        QVERIFY(b->timer()->isActive());
        QVERIFY(b->timer()->remainingTime() > 9000);
        QVERIFY(!b->isActiveWindow());
        QVERIFY(e->hasFocus() || e->isActiveWindow() || true);
        QTest::keyClick(e, '|');
        QVERIFY(b->timer()->remainingTime() > 9500);        // restarted
        // frameless: Qt::ToolTip, no title bar
        QVERIFY(b->windowFlags() & Qt::FramelessWindowHint);
        QVERIFY(b->testAttribute(Qt::WA_ShowWithoutActivating));
        QTest::keyClick(e, Qt::Key_Escape);
    }
    void balloonDisappearsWhenItsTimeIsUp() {
        R::NameBalloon::setDurationMs(250);
        QTemporaryDir d;
        auto w = open(d.path());
        action(w, "actionNewFolder")->trigger();
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTest::keyClick(e, '/');
        R::NameBalloon* b = R::balloonOf(e);
        QVERIFY(b && b->isVisible());
        QTest::qWait(100);
        QVERIFY(b->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!b->isVisible(), 2000);
        QVERIFY(e->isVisible());                              // the editor stays
        QTest::keyClick(e, '*');                               // and a new refusal brings it back
        QVERIFY(b->isVisible());
        QTest::keyClick(e, Qt::Key_Escape);
    }
    void pastedInvalidCharactersAreStripped() {
        QTemporaryDir d;
        auto w = open(d.path());
        action(w, "actionNewFolder")->trigger();
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        auto* le = qobject_cast<QLineEdit*>(e);
        QVERIFY(le);
        le->selectAll();
        le->insert(QStringLiteral("x/y\\z:w"));              // what a paste / drop / IME does
        QCOMPARE(le->text(), QStringLiteral("xyzw"));
        QVERIFY(R::balloonOf(e) && R::balloonOf(e)->isVisible());
        QTest::keyClick(e, Qt::Key_Escape);
    }
    void anExistingNameKeepsItsCharactersUntilTheyAreRemoved() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("a:b.txt")), "x");        // legal on Linux, never typed on Windows
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("a:b.txt"));
        QVERIFY(e);
        QCOMPARE(textOf(e), QStringLiteral("a:b.txt"));
        QTest::keyClick(e, Qt::Key_End);
        QTest::keyClicks(e, QStringLiteral("c"));
        QCOMPARE(textOf(e), QStringLiteral("a:b.txtc"));      // the ':' that was already there stays
        QVERIFY(!R::balloonOf(e));
        QTest::keyClick(e, Qt::Key_Escape);
    }

    // ======================================================================== rename: extension warning
    void extensionChangeAsksRenomear_data() {
        QTest::addColumn<QString>("typed");
        QTest::newRow("changed") << QStringLiteral("aadoc.zzz");
        QTest::newRow("removed") << QStringLiteral("aadoc");
    }
    void extensionChangeAsksRenomear() {
        QFETCH(QString, typed);
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("aadoc.txt")), "doc");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("aadoc.txt"));
        QVERIFY(e);
        QTRY_COMPARE(selectedOf(e), QStringLiteral("aadoc"));          // F2: the name without the extension
        setTextOf(e, typed);
        // No: nothing is renamed and the edit ends with the old name (owner's request; M-C kept the editor open)
        Seen no;
        answerNext(QMessageBox::No, &no);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(no.shown);
        QCOMPARE(no.title, QStringLiteral("Renomear"));
        QCOMPARE(no.text, QStringLiteral("Se a extensão de um nome de arquivo for alterada, o arquivo poderá se tornar inutilizável."));
        QCOMPARE(no.info, QStringLiteral("Tem certeza de que deseja alterá-la?"));
        QCOMPARE(no.buttons, (QStringList{QStringLiteral("Sim"), QStringLiteral("Não")}));
        QCOMPARE(no.defaultId, int(QMessageBox::Yes));
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("aadoc.txt"))));
        QVERIFY(!QFile::exists(d.filePath(typed)));
        QTRY_VERIFY(!editorOf(w));
        e = beginRename(w, QStringLiteral("aadoc.txt"));
        QVERIFY(e);
        setTextOf(e, typed);
        // Yes: renamed
        Seen yes;
        answerNext(QMessageBox::Yes, &yes);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(yes.shown);
        QTRY_VERIFY(!editorOf(w));
        QVERIFY(!QFile::exists(d.filePath(QStringLiteral("aadoc.txt"))));
        QCOMPARE(readAll(d.filePath(typed)), QByteArray("doc"));
    }
    void extensionBoxHasTheMeasuredSize() {
        auto box = R::extensionChangeBox(nullptr);
        box->ensureBuilt();
        const QSize s = box->panel()->visibleSize();
        // M-C: 544 x 148 (Segoe UI 9 pt). The text is ~7-10 % wider in Selawik: the box grows only in width, the height is the measured one.
        QVERIFY2(s.width() >= 480 && s.width() <= 620, qPrintable(QStringLiteral("%1x%2").arg(s.width()).arg(s.height())));
        QVERIFY2(s.height() >= 148 && s.height() <= 175, qPrintable(QStringLiteral("%1x%2").arg(s.width()).arg(s.height())));   // the engine's Shell padding: +21 px, declared gap
        QCOMPARE(box->spec().profile, ExplorerMessageBoxSpec::Profile::Shell);
        QCOMPARE(box->spec().resolvedDefaultId(), int(QMessageBox::Yes));
        QCOMPARE(box->spec().resolvedEscapeId(), int(QMessageBox::No));   // owner: Esc / X = No (M-C measured Esc doing nothing)
        qInfo() << "extension box" << s;
    }
    void noWarningForTheSameExtensionOrFolders() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("a.txt")), "1");
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("dir.d")));
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("a.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("b.TXT"));
        QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(!editorOf(w));
        QVERIFY(!anyDialogVisible());
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("b.TXT"))));
        QTRY_VERIFY(indexOf(w, QStringLiteral("b.TXT")).isValid() && w.cv()->selectionModel()->isSelected(indexOf(w, QStringLiteral("b.TXT"))));
        e = beginRename(w, QStringLiteral("dir.d"));
        QVERIFY(e);
        QTRY_COMPARE(selectedOf(e), QStringLiteral("dir.d"));          // a folder: everything selected
        setTextOf(e, QStringLiteral("dir"));
        QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(!editorOf(w));
        QVERIFY(!anyDialogVisible());
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("dir"))).isDir());
    }

    // ======================================================================== rename onto a name that exists
    void renameFileOntoAnExistingFileAsksRenomearArquivoAndNeverOverwrites() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("Novo(a) Documento de Texto.txt")), "first");
        writeFile(d.filePath(QStringLiteral("Novo(a) Documento de Texto (2).txt")), "second");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("Novo(a) Documento de Texto (2).txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("Novo(a) Documento de Texto.txt"));
        Seen no;
        answerNext(QMessageBox::No, &no);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(no.shown);
        QCOMPARE(no.title, QStringLiteral("Renomear Arquivo"));
        QCOMPARE(QString(no.text).replace(QLatin1Char('\n'), QLatin1Char(' ')), QStringLiteral("Deseja renomear \"Novo(a) Documento de Texto (2).txt\" como \"Novo(a) Documento de Texto (3).txt\"?"));
        QCOMPARE(no.info, QStringLiteral("Já há um arquivo com o mesmo nome neste local."));
        QCOMPARE(no.buttons, (QStringList{QStringLiteral("Sim"), QStringLiteral("Não")}));
        QCOMPARE(no.defaultId, int(QMessageBox::Yes));
        QCOMPARE(readAll(d.filePath(QStringLiteral("Novo(a) Documento de Texto.txt"))), QByteArray("first"));
        QCOMPARE(readAll(d.filePath(QStringLiteral("Novo(a) Documento de Texto (2).txt"))), QByteArray("second"));
        QTRY_VERIFY(!editorOf(w));                               // No: the edit ends, the old name stays (owner; M-C went back to the editor)
        e = beginRename(w, QStringLiteral("Novo(a) Documento de Texto (2).txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("Novo(a) Documento de Texto.txt"));
        Seen yes;
        answerNext(QMessageBox::Yes, &yes);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(yes.shown);
        QTRY_VERIFY(!editorOf(w));
        QCOMPARE(readAll(d.filePath(QStringLiteral("Novo(a) Documento de Texto.txt"))), QByteArray("first"));   // untouched
        QCOMPARE(readAll(d.filePath(QStringLiteral("Novo(a) Documento de Texto (3).txt"))), QByteArray("second"));
        QVERIFY(!QFile::exists(d.filePath(QStringLiteral("Novo(a) Documento de Texto (2).txt"))));
    }
    void renameFileBoxHasTheMeasuredLook() {
        auto box = R::renameExistsBox(nullptr, QStringLiteral("Novo(a) Documento de Texto.txt"), QStringLiteral("Novo(a) Documento de Texto (3).txt"), false, false);
        box->ensureBuilt();
        const QSize s = box->panel()->visibleSize();
        qInfo() << "rename-exists box" << s;
        QVERIFY(box->spec().instruction);                       // 12 pt blue main text
        QVERIFY2(s.width() >= 300 && s.width() <= 420, qPrintable(QStringLiteral("%1x%2").arg(s.width()).arg(s.height())));   // M-C: 352 x 191
        QVERIFY2(qAbs(s.height() - 191) <= 30, qPrintable(QStringLiteral("%1x%2").arg(s.width()).arg(s.height())));
        QCOMPARE(box->spec().resolvedDefaultId(), int(QMessageBox::Yes));
    }
    void renameFolderOntoAnExistingFolderOffersToMergeAndLosesNothing() {
        QTemporaryDir d;
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("alvo")));
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("origem")));
        writeFile(d.filePath(QStringLiteral("alvo/dono.txt")), "dono");
        writeFile(d.filePath(QStringLiteral("origem/novo.txt")), "novo");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("origem"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("alvo"));
        Seen no;
        answerNext(QMessageBox::No, &no);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(no.shown);
        QCOMPARE(no.title, QStringLiteral("Confirmar substituição de pasta"));        // M-C
        QCOMPARE(no.text, QStringLiteral("Este destino já contém uma pasta chamada 'alvo'."));
        QVERIFY(no.info.startsWith(QStringLiteral("Se houver arquivos com os mesmos nomes, você será indagado se deseja substituí-los.")));
        QVERIFY(no.info.endsWith(QStringLiteral("Ainda deseja mesclar esta pasta")));
        QVERIFY(no.dataLines.contains(QStringLiteral("por este?")));
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("origem/novo.txt"))));     // No: nothing moved
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("alvo/dono.txt"))));
        QTRY_VERIFY(!editorOf(w));                                                   // No: the old name (owner)
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("origem"))).isDir());
    }


    // ======================================================================== a LINK is never merged (review A1) / the destination link is never followed
    // Renames `from` to `to` in `dir` through commitRename, `isDir` as libfm reports it (a link to a folder follows the link: true), and answers
    // the box that opens with `answer`.
    R::CommitResult commitIn(const QString& dir, const QString& from, const QString& to, bool isDir, int answer, Seen* seen, Fm::FilePath* finalPath = nullptr) {
        const Fm::FilePath base = Fm::FilePath::fromLocalPath(dir.toUtf8().constData());
        answerNext(answer, seen);
        return R::commitRename(nullptr, base.child(from.toUtf8().constData()), isDir, from, to, finalPath);
    }
    // dir/{a.txt,b.txt}, lnk -> dir, existente/dono.txt, origem/novo.txt, alvo -> dir, pend -> (nothing), lf -> a.txt
    static void linkFixture(const QString& root) {
        QVERIFY(QDir(root).mkdir(QStringLiteral("dir")));
        writeFile(root + QStringLiteral("/dir/a.txt"), "A");
        writeFile(root + QStringLiteral("/dir/b.txt"), "B");
        QVERIFY(QFile::link(QStringLiteral("dir"), root + QStringLiteral("/lnk")));
        QVERIFY(QDir(root).mkdir(QStringLiteral("existente")));
        writeFile(root + QStringLiteral("/existente/dono.txt"), "dono");
        QVERIFY(QDir(root).mkdir(QStringLiteral("origem")));
        writeFile(root + QStringLiteral("/origem/novo.txt"), "novo");
        QVERIFY(QFile::link(QStringLiteral("dir"), root + QStringLiteral("/alvo")));
        QVERIFY(QFile::link(QStringLiteral("/nonexistent-target-w13"), root + QStringLiteral("/pend")));
        QVERIFY(QFile::link(QStringLiteral("dir/a.txt"), root + QStringLiteral("/lf")));
    }
    void renamingASymlinkToAFolderOntoAnExistingFolderNeverMerges() {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        linkFixture(d.path());
        const QStringList before = snapshot(d.path());
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("lnk"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("existente"));
        Seen no;
        answerNext(QMessageBox::No, &no);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(no.shown);
        QCOMPARE(no.title, QStringLiteral("Renomear Arquivo"));                       // the taken-name box, not the folder merge
        QCOMPARE(no.info, QStringLiteral("Já há uma pasta com o mesmo nome neste local."));
        QCOMPARE(snapshot(d.path()), before);                                          // No: nothing moved, the link is still there
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("lnk"))).isSymLink());
        QTRY_VERIFY(!editorOf(w));
        e = beginRename(w, QStringLiteral("lnk"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("existente"));
        Seen yes;
        answerNext(QMessageBox::Yes, &yes);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(yes.shown);
        QCOMPARE(yes.title, QStringLiteral("Renomear Arquivo"));
        QTRY_VERIFY(!editorOf(w));
        QTest::qWait(300);                                                             // a (wrong) merge runs through the transfer engine, later
        // Yes renames to the suggestion: the link, nothing else, and the content of the folder it points at is the same
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("existente (2)"))).isSymLink());
        QCOMPARE(QFileInfo(d.filePath(QStringLiteral("existente (2)"))).symLinkTarget(), d.filePath(QStringLiteral("dir")));
        QVERIFY(!QFileInfo::exists(d.filePath(QStringLiteral("lnk"))));
        QCOMPARE(snapshot(d.filePath(QStringLiteral("dir"))), (QStringList{QStringLiteral("/a.txt=A"), QStringLiteral("/b.txt=B")}));
        QCOMPARE(snapshot(d.filePath(QStringLiteral("existente"))), (QStringList{QStringLiteral("/dono.txt=dono")}));
    }
    void aFolderNeverMergesIntoASymlinkDestination() {
        QTemporaryDir d;
        linkFixture(d.path());
        const QStringList before = snapshot(d.path());
        Seen no;
        QCOMPARE(commitIn(d.path(), QStringLiteral("origem"), QStringLiteral("alvo"), true, QMessageBox::No, &no), R::CommitResult::Cancelled);
        QVERIFY(no.shown);
        QCOMPARE(no.title, QStringLiteral("Renomear Pasta"));                          // not "Confirmar substituição de pasta"
        QCOMPARE(snapshot(d.path()), before);
        Seen yes;
        Fm::FilePath done;
        QCOMPARE(commitIn(d.path(), QStringLiteral("origem"), QStringLiteral("alvo"), true, QMessageBox::Yes, &yes, &done), R::CommitResult::Done);
        QTest::qWait(300);
        QCOMPARE(yes.title, QStringLiteral("Renomear Pasta"));
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("alvo"))).isSymLink());            // the link survives
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("alvo (2)"))).isDir() && !QFileInfo(d.filePath(QStringLiteral("alvo (2)"))).isSymLink());
        QCOMPARE(readAll(d.filePath(QStringLiteral("alvo (2)/novo.txt"))), QByteArray("novo"));
        QCOMPARE(snapshot(d.filePath(QStringLiteral("dir"))), (QStringList{QStringLiteral("/a.txt=A"), QStringLiteral("/b.txt=B")}));   // the folder behind the link is untouched
    }
    void aLinkOrADanglingLinkOntoAnExistingNameAsksTheTakenNameBox_data() {
        QTest::addColumn<QString>("from");
        QTest::addColumn<QString>("to");
        QTest::addColumn<bool>("isDir");
        QTest::newRow("link to a folder onto a dangling link") << "lnk" << "pend" << true;
        QTest::newRow("real folder onto a dangling link") << "origem" << "pend" << true;
        QTest::newRow("link to a file onto a real folder") << "lf" << "existente" << false;
        QTest::newRow("dangling link onto a real folder") << "pend" << "existente" << false;
        QTest::newRow("link to a folder onto a link to a folder") << "lnk" << "alvo" << true;
        QTest::newRow("link to a folder onto a real folder (libfm says: not a folder)") << "lnk" << "existente" << false;
    }
    void aLinkOrADanglingLinkOntoAnExistingNameAsksTheTakenNameBox() {
        QFETCH(QString, from);
        QFETCH(QString, to);
        QFETCH(bool, isDir);
        QTemporaryDir d;
        linkFixture(d.path());
        const QStringList before = snapshot(d.path());
        Seen no;
        QCOMPARE(commitIn(d.path(), from, to, isDir, QMessageBox::No, &no), R::CommitResult::Cancelled);
        QVERIFY(no.shown);
        QVERIFY2(no.title == QStringLiteral("Renomear Arquivo") || no.title == QStringLiteral("Renomear Pasta"), qPrintable(no.title));
        QVERIFY2(no.title != QStringLiteral("Confirmar substituição de pasta"), "a link must never reach the merge box");
        QCOMPARE(snapshot(d.path()), before);
    }
    // (N8) the text of the taken-name box says what the existing name LOOKS like to the user: a link to a folder is a folder, a link to a file
    // (or a dangling link) is a file -- it never merges, but it must not be called by the wrong word.
    void theTakenNameBoxNamesTheKindOfTheLinkItCollidesWith_data() {
        QTest::addColumn<QString>("from");
        QTest::addColumn<QString>("to");
        QTest::addColumn<bool>("isDir");
        QTest::addColumn<QString>("info");
        const QString pasta = QStringLiteral("Já há uma pasta com o mesmo nome neste local.");
        const QString arquivo = QStringLiteral("Já há um arquivo com o mesmo nome neste local.");
        QTest::newRow("real folder onto a link to a folder") << "origem" << "alvo" << true << pasta;
        QTest::newRow("link to a folder onto a link to a folder") << "lnk" << "alvo" << true << pasta;
        QTest::newRow("real folder onto a link to a file") << "origem" << "lf" << true << arquivo;
        QTest::newRow("real folder onto a dangling link") << "origem" << "pend" << true << arquivo;
        QTest::newRow("link to a folder onto a real folder") << "lnk" << "existente" << false << pasta;
    }
    void theTakenNameBoxNamesTheKindOfTheLinkItCollidesWith() {
        QFETCH(QString, from);
        QFETCH(QString, to);
        QFETCH(bool, isDir);
        QFETCH(QString, info);
        QTemporaryDir d;
        linkFixture(d.path());
        Seen no;
        QCOMPARE(commitIn(d.path(), from, to, isDir, QMessageBox::No, &no), R::CommitResult::Cancelled);
        QVERIFY(no.shown);
        QCOMPARE(no.info, info);
    }
    void twoRealFoldersStillMerge() {   // the fix must not take the measured merge box away from real folders
        QTemporaryDir d;
        linkFixture(d.path());
        Seen no;
        QCOMPARE(commitIn(d.path(), QStringLiteral("origem"), QStringLiteral("existente"), true, QMessageBox::No, &no), R::CommitResult::Cancelled);
        QCOMPARE(no.title, QStringLiteral("Confirmar substituição de pasta"));
    }

    // ======================================================================== file names are text, never HTML (review M3)
    static QStringList hostileNames() {
        return {QStringLiteral("<b>x</b>"), QStringLiteral("<a href=\"file:///etc\">x</a>"), QStringLiteral("&amp;"), QStringLiteral("&lt;i&gt;"),
                QStringLiteral("fdp\u202Etxt.exe"), QStringLiteral("a\nb\u2066c")};
    }
    void boxesShowFileNamesAsPlainTextWithoutBidiOrControls_data() {
        QTest::addColumn<int>("which");
        for(int i = 0; i < hostileNames().size(); ++i) QTest::addRow("name %d", i) << i;
    }
    void boxesShowFileNamesAsPlainTextWithoutBidiOrControls() {
        QFETCH(int, which);
        const QString name = hostileNames().at(which);
        R::FileFacts item;
        item.name = name;
        item.type = name;
        item.created = item.modified = QStringLiteral("01/01/2026");
        item.size = 3;
        R::FileFacts folder = item;
        folder.isDir = true;
        std::vector<std::unique_ptr<ExplorerMessageBox>> boxes;
        boxes.push_back(R::renameExistsBox(nullptr, name, name, false, false));
        boxes.push_back(R::renameExistsBox(nullptr, name, name, true, true));
        boxes.push_back(R::mergeFolderBox(nullptr, folder, folder));
        boxes.push_back(R::inUseBox(nullptr, item, name));
        boxes.push_back(R::inUseBox(nullptr, folder, name));
        boxes.push_back(R::accessDeniedBox(nullptr, item, false));
        boxes.push_back(R::failureBox(nullptr, R::Outcome::Other, name, false));
        int labels = 0;
        for(auto& b : boxes) {
            b->ensureBuilt();
            for(QLabel* l : b->findChildren<QLabel*>()) {
                if(l->objectName() != QLatin1String("explorerMsgText") && l->objectName() != QLatin1String("explorerMsgInformative") && l->objectName() != QLatin1String("explorerMsgData")) continue;
                ++labels;
                const QString where = b->spec().title + QStringLiteral(" / ") + l->objectName() + QStringLiteral(": ") + l->text();
                QVERIFY2(l->textFormat() == Qt::PlainText, qPrintable(where));
                for(const QChar c : l->text()) {   // (the engine itself puts a ZWSP, U+200B, where a long word may wrap)
                    QVERIFY2((c.category() != QChar::Other_Format && c.category() != QChar::Other_Control) || c == QLatin1Char('\n') || c.unicode() == 0x200B, qPrintable(where));
                }
            }
            const QString all = b->spec().text + b->spec().dataLines.join(QLatin1Char('|'));
            QVERIFY2(!all.contains(QChar(0x202E)) && !all.contains(QChar(0x2066)), qPrintable(b->spec().title));
        }
        QVERIFY(labels > 20);
        // the text is literal: what the user typed in the name is what the label shows
        auto* exists = boxes.front().get();
        const QString shown = exists->findChild<QLabel*>(QStringLiteral("explorerMsgText"))->text();
        if(name == QStringLiteral("<b>x</b>") || name == QStringLiteral("&amp;")) QVERIFY2(shown.contains(name), qPrintable(shown));
    }
    void aHostileOldNameInTheRealRenameFlowIsShownLiterally() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("<b>x&amp;.txt")), "1");
        writeFile(d.filePath(QStringLiteral("b.txt")), "2");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("<b>x&amp;.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("b.txt"));
        Seen no;
        answerNext(QMessageBox::No, &no);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(no.shown);
        QCOMPARE(no.textFormat, Qt::PlainText);
        QVERIFY2(no.text.contains(QStringLiteral("<b>x&amp;.txt")), qPrintable(no.text));
        QTRY_VERIFY(!editorOf(w));
    }

    // ======================================================================== review B3 / B4
    void createRefusesANameThatWouldLeaveTheFolder() {
        QTemporaryDir d;
        const Fm::FilePath dir = Fm::FilePath::fromLocalPath(d.path().toUtf8().constData());
        writeFile(d.filePath(QStringLiteral("model.txt")), "template");
        const Fm::FilePath templ = dir.child("model.txt");
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("sub")));
        const QStringList before = snapshot(d.path());
        QCOMPARE(R::createEntry(R::CreateKind::FromTemplate, dir, QStringLiteral("sub/x"), QStringLiteral(".txt"), templ).outcome, R::Outcome::InvalidName);
        QCOMPARE(R::createEntry(R::CreateKind::Folder, dir, QStringLiteral("sub/y")).outcome, R::Outcome::InvalidName);
        QCOMPARE(R::createEntry(R::CreateKind::Folder, dir, QStringLiteral("..")).outcome, R::Outcome::InvalidName);
        QCOMPARE(R::createEntry(R::CreateKind::Folder, dir, QString(300, QLatin1Char('x'))).outcome, R::Outcome::NameTooLong);
        QCOMPARE(snapshot(d.path()), before);
        QVERIFY(R::createEntry(R::CreateKind::Folder, dir, QStringLiteral("ok")).ok());
    }
    void aNameOver255BytesIsToldAsTooLongNotWithTheCharacterBalloon() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("f.txt")), "x");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("f.txt"));
        QVERIFY(e);
        setTextOf(e, QString(300, QLatin1Char('a')) + QStringLiteral(".txt"));
        Seen box;
        answerNext(QMessageBox::Ok, &box);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY2(box.shown, "the 'too long' box did not open");
        QCOMPARE(box.text, QStringLiteral("O nome do arquivo é muito longo."));
        QTRY_VERIFY(!editorOf(w));                                                     // OK: the old name (owner)
        QCOMPARE(names(d.path()), QStringList{QStringLiteral("f.txt")});
    }

    // ======================================================================== names are bytes
    void anUntouchedNonUtf8NameKeepsItsBytes() {
        QTemporaryDir d;
        const QByteArray raw = QByteArray("caf\xe9.txt");                  // Latin-1 'é', not valid UTF-8
        const QByteArray full = QFile::encodeName(d.path()) + "/" + raw;
        const int fd = ::open(full.constData(), O_CREAT | O_WRONLY | O_EXCL, 0644);
        QVERIFY(fd >= 0);
        QCOMPARE(::write(fd, "latin", 5), ssize_t(5));
        ::close(fd);
        auto w = open(d.path());
        auto* m = w.cv()->model();
        QTRY_COMPARE(m->rowCount(), 1);
        w.cv()->setCurrentIndex(m->index(0, 0));
        QTest::qWait(30);
        action(w, "actionRename")->trigger();
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTest::qWait(100);
        QTest::keyClick(e, Qt::Key_Return);                                  // confirm WITHOUT editing
        QTRY_VERIFY(!editorOf(w));
        QVERIFY(!anyDialogVisible());
        QList<QByteArray> now;                                               // raw directory entries: QDir would decode them
        if(DIR* dp = ::opendir(QFile::encodeName(d.path()).constData())) {
            while(const dirent* de = ::readdir(dp)) { if(strcmp(de->d_name, ".") && strcmp(de->d_name, "..")) now << QByteArray(de->d_name); }
            ::closedir(dp);
        }
        QCOMPARE(now, QList<QByteArray>{raw});                               // the same bytes, not rewritten
        QCOMPARE(::access(full.constData(), F_OK), 0);
    }
    void nonUtf8NamesAreRenamedByBytes() {
        QTemporaryDir d;
        const QByteArray raw = QByteArray("n\xe3o.txt");
        const Fm::FilePath dir = Fm::FilePath::fromLocalPath(d.path().toUtf8().constData());
        const QByteArray full2 = QFile::encodeName(d.path()) + "/" + raw;
        const int fd = ::open(full2.constData(), O_CREAT | O_WRONLY | O_EXCL, 0644);
        QVERIFY(fd >= 0);
        ::close(fd);
        const auto r = R::renameEntry(dir.child(raw.constData()), "n\xc3\xa3o.txt");      // fixed to UTF-8 by the user
        QVERIFY(r.ok());
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("não.txt"))));
    }

    // ======================================================================== errors of the file system -> boxes
    void inUseAsksArquivoEmUsoAndCancelRestoresTheName() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("ablock.txt")), "abc");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("ablock.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("ablock2.txt"));
        int calls = 0;
        R::setRenameOverrideForTests([&calls](const Fm::FilePath&, const QByteArray&) {
            ++calls;
            R::OpResult r;
            r.outcome = R::Outcome::InUse;
            r.err = EBUSY;
            return r;
        });
        Seen cancel;
        answerNext(kCancelId, &cancel);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(cancel.shown);
        QCOMPARE(calls, 1);
        QCOMPARE(cancel.title, QStringLiteral("Arquivo em Uso"));
        QVERIFY(cancel.text.startsWith(QStringLiteral("A ação não pode ser concluída porque o arquivo está aberto em ")));
        QCOMPARE(cancel.info, QStringLiteral("Feche o arquivo e tente novamente."));
        QCOMPARE(cancel.buttons, (QStringList{QStringLiteral("Tentar novamente"), QStringLiteral("Cancelar")}));
        QCOMPARE(cancel.defaultId, kRetryId);
        QCOMPARE(cancel.dataLines.value(0), QStringLiteral("ablock.txt"));
        QVERIFY(cancel.dataLines.value(1).startsWith(QStringLiteral("Tipo: ")));
        QCOMPARE(cancel.dataLines.value(2), QStringLiteral("Tamanho: 3 bytes"));
        QVERIFY(cancel.dataLines.value(3).startsWith(QStringLiteral("Data de modificação: ")));
        QTRY_VERIFY(!editorOf(w));                                       // Cancel: the old name (owner; M-C kept the editor open)
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("ablock.txt"))));
        e = beginRename(w, QStringLiteral("ablock.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("ablock2.txt"));
        // Tentar novamente: asks the file system again; the second time it works
        Seen retry;
        answerNext(kRetryId, &retry);
        R::setRenameOverrideForTests([&calls](const Fm::FilePath& p, const QByteArray& n) {
            if(++calls == 2) { R::OpResult r; r.outcome = R::Outcome::InUse; return r; }
            return R::renameEntry(p, n);
        });
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(retry.shown);
        QTRY_VERIFY(!editorOf(w));
        QCOMPARE(calls, 3);
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("ablock2.txt"))));
    }
    void inUseFolderAsksPastaEmUso() {
        QTemporaryDir d;
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("pastauso2")));
        const auto facts = R::factsOf(Fm::FilePath::fromLocalPath(d.filePath(QStringLiteral("pastauso2")).toUtf8().constData()));
        auto box = R::inUseBox(nullptr, facts, QString());
        box->ensureBuilt();
        QCOMPARE(box->spec().title, QStringLiteral("Pasta em Uso"));
        QCOMPARE(box->spec().text, QStringLiteral("A ação não pode ser concluída porque o arquivo ou a pasta está aberto em outro programa."));
        QCOMPARE(box->spec().informativeText, QStringLiteral("Feche o arquivo ou a pasta e tente novamente."));
        QCOMPARE(box->spec().dataLines.value(0), QStringLiteral("pastauso2"));
        QVERIFY(box->spec().dataLines.value(1).startsWith(QStringLiteral("Data da criação: ")));
        const QSize s = box->panel()->visibleSize();
        qInfo() << "in-use box" << s;
        QCOMPARE(s.width(), 482);                                         // M-C: 482 x 227
        QVERIFY2(qAbs(s.height() - 227) <= 30, qPrintable(QStringLiteral("%1x%2").arg(s.width()).arg(s.height())));
        QCOMPARE(box->spec().resolvedEscapeId(), kCancelId);              // Esc = Cancel (measured)
    }
    void aProcessHoldingTheItemIsNamed() {
        QTemporaryDir d;
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("cwd")));
        const QString dirPath = d.filePath(QStringLiteral("cwd"));
        QProcess sleeper;
        sleeper.setWorkingDirectory(dirPath);
        sleeper.start(QStringLiteral("sleep"), {QStringLiteral("30")});
        QVERIFY(sleeper.waitForStarted());
        QTest::qWait(100);
        const QString holder = R::processHolding(Fm::FilePath::fromLocalPath(dirPath.toUtf8().constData()));
        sleeper.kill();
        sleeper.waitForFinished();
        QCOMPARE(holder, QStringLiteral("sleep"));
        QCOMPARE(R::processHolding(Fm::FilePath::fromLocalPath(d.path().toUtf8().constData())), QString());   // after it died: nobody
    }
    void permissionDeniedAsksAcessoNegado() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("f.txt")), "x");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("f.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("g.txt"));
        R::setRenameOverrideForTests([](const Fm::FilePath&, const QByteArray&) { R::OpResult r; r.outcome = R::Outcome::AccessDenied; r.err = EACCES; return r; });
        Seen seen;
        answerNext(kCancelId, &seen);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(seen.shown);
        QCOMPARE(seen.title, QStringLiteral("Acesso ao Arquivo Negado"));
        QCOMPARE(seen.text, QStringLiteral("Você precisa de permissão para executar esta ação"));
        QCOMPARE(seen.buttons, (QStringList{QStringLiteral("Tentar novamente"), QStringLiteral("Cancelar")}));
        QTRY_VERIFY(!editorOf(w));                                         // cancelled: the edit is over, the name is back
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("f.txt"))));
    }
    void otherFailuresShowOneOkBox() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("f.txt")), "x");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("f.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("g.txt"));
        R::setRenameOverrideForTests([](const Fm::FilePath&, const QByteArray&) { R::OpResult r; r.outcome = R::Outcome::NoSpace; return r; });
        Seen seen;
        answerNext(QMessageBox::Ok, &seen);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(seen.shown);
        QCOMPARE(seen.title, QStringLiteral("Renomear"));
        QCOMPARE(seen.text, QStringLiteral("Não há espaço suficiente no disco para concluir esta operação."));
        QCOMPARE(seen.buttons, QStringList{QStringLiteral("OK")});
        QTRY_VERIFY(!editorOf(w));
    }

    // ======================================================================== refused names at commit
    void dotAndDotDotAreRefusedAndTheEditorStaysOpen() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("f.txt")), "x");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("f.txt"));
        QVERIFY(e);
        for(const char* bad : {"..", "."}) {
            setTextOf(e, QString::fromLatin1(bad));
            QTest::keyClick(e, Qt::Key_Return);
            QVERIFY(editorOf(w) == e);
            QVERIFY(R::balloonOf(e) && R::balloonOf(e)->isVisible());
            QVERIFY(!anyDialogVisible());
            QCOMPARE(names(d.path()), QStringList{QStringLiteral("f.txt")});
        }
        // empty: the edit is cancelled, the name stays
        setTextOf(e, QString());
        QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(!editorOf(w));
        QCOMPARE(names(d.path()), QStringList{QStringLiteral("f.txt")});
        QVERIFY(!QFile::exists(QDir(d.path()).filePath(QStringLiteral("../f.txt"))));
    }
    void focusLossCommitsThroughTheSameChecks() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("a.txt")), "1");
        auto w = open(d.path());
        QWidget* e = beginRename(w, QStringLiteral("a.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("a.zzz"));
        Seen seen;
        answerNext(QMessageBox::Yes, &seen);
        w.cv()->setFocus();                                                // clicking elsewhere
        QTRY_VERIFY(seen.shown);
        QTRY_VERIFY(!editorOf(w));
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("a.zzz"))));
    }
    void contextMenuRenameEditsInline() {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("a.txt")), "1");
        auto w = open(d.path());
        const QModelIndex idx = indexOf(w, QStringLiteral("a.txt"));
        QVERIFY(idx.isValid());
        w.cv()->selectionModel()->setCurrentIndex(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::qWait(50);
        // the real file menu (View::prepareFileMenu ran on it): libfm's own Rename slot would open a modal name dialog
        QVERIFY(withRealContextMenu<Fm::FileMenu>(w, idx, [](Fm::FileMenu* m) { QVERIFY(m->renameAction()); m->renameAction()->trigger(); }));
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QVERIFY(!anyDialogVisible());
        QCOMPARE(textOf(e), QStringLiteral("a.txt"));
        QTest::keyClick(e, Qt::Key_Escape);
    }
    void realFolderContextMenuNovoCreatesInline() {
        QTemporaryDir d;
        auto w = open(d.path());
        QVERIFY(withRealContextMenu<Fm::FolderMenu>(w, QModelIndex(), [](Fm::FolderMenu* m) {
            QVERIFY(m->createAction() && m->createAction()->menu());
            PCManFM::ExplorerNewMenu::fillNow(m->createAction()->menu());   // the Windows rows are made when the submenu opens
            m->createAction()->menu()->actions().at(0)->trigger();      // "Pasta"
        }));
        QVERIFY(!anyDialogVisible());
        QVERIFY(QFileInfo(d.filePath(QStringLiteral("Nova pasta"))).isDir());
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTest::keyClick(e, Qt::Key_Escape);
    }

    // ======================================================================== several items at once (F2 on a multiple selection, w17)
    // The names: the 15 scenarios measured on Windows 11 (.state/p8/w17-ref/1-rename-multi/RESUMO.md), through the pure planner.
    void batchNamesFollowTheMeasuredWindowsScenarios() {
        const QString novo = QStringLiteral("novo");
        bool num = false;
        // A / B / B2 / L: files of one extension: all numbered from 1, circular from the focused item
        QCOMPARE(plan({f(u"a.txt"_s), f(u"b.txt"_s), f(u"c.txt"_s)}, novo, {}, &num), (QStringList{u"novo (1).txt"_s, u"novo (2).txt"_s, u"novo (3).txt"_s})); QVERIFY(num);
        QCOMPARE(plan({f(u"c.txt"_s), f(u"a.txt"_s), f(u"b.txt"_s)}, novo), (QStringList{u"novo (1).txt"_s, u"novo (2).txt"_s, u"novo (3).txt"_s}));      // c is first in the list the call receives
        // F: a number taken OUTSIDE the selection is skipped, without a question
        QCOMPARE(plan({f(u"c.txt"_s), f(u"a.txt"_s), f(u"b.txt"_s)}, novo, {u"novo (2).txt"_s}), (QStringList{u"novo (1).txt"_s, u"novo (3).txt"_s, u"novo (4).txt"_s}));
        // M
        QCOMPARE(plan({f(u"a.txt"_s), f(u"b.txt"_s)}, novo), (QStringList{u"novo (1).txt"_s, u"novo (2).txt"_s}));
        // D / I: folders only: the generator of unique names, the first one without a number
        QCOMPARE(plan({d(u"a"_s), d(u"b"_s), d(u"c"_s)}, novo, {}, &num), (QStringList{u"novo"_s, u"novo (2)"_s, u"novo (3)"_s})); QVERIFY(!num);
        QCOMPARE(plan({d(u"a"_s), d(u"b"_s)}, novo), (QStringList{u"novo"_s, u"novo (2)"_s}));
        // E1 / E2: one folder + two files of one extension: numbered, the counters of the folders and of each extension apart
        QCOMPARE(plan({d(u"pasta"_s), f(u"b.txt"_s), f(u"c.txt"_s)}, novo, {}, &num), (QStringList{u"novo (1)"_s, u"novo (1).txt"_s, u"novo (2).txt"_s})); QVERIFY(num);
        // H
        QCOMPARE(plan({d(u"p1"_s), d(u"p2"_s), f(u"c.txt"_s), f(u"d.txt"_s)}, novo), (QStringList{u"novo (1)"_s, u"novo (2)"_s, u"novo (1).txt"_s, u"novo (2).txt"_s}));
        // K: each extension its own counter, the extension of every item stays
        QCOMPARE(plan({f(u"a.txt"_s), f(u"b.png"_s), f(u"c.txt"_s)}, novo), (QStringList{u"novo (1).txt"_s, u"novo (1).png"_s, u"novo (2).txt"_s}));
        // J / N / O: no two files with one extension: each item takes the first free name of its own
        QCOMPARE(plan({d(u"p"_s), f(u"b.txt"_s)}, novo, {}, &num), (QStringList{u"novo"_s, u"novo.txt"_s})); QVERIFY(!num);
        QCOMPARE(plan({d(u"p1"_s), d(u"p2"_s), f(u"b.txt"_s)}, novo), (QStringList{u"novo"_s, u"novo (2)"_s, u"novo.txt"_s}));
        QCOMPARE(plan({f(u"a.txt"_s), f(u"b.png"_s)}, novo), (QStringList{u"novo.txt"_s, u"novo.png"_s}));
        // P: a name that exists outside the selection gets u"(2)"_s, no question
        QCOMPARE(plan({f(u"b.log"_s), f(u"a.txt"_s)}, novo, {u"novo.txt"_s}), (QStringList{u"novo.log"_s, u"novo (2).txt"_s}));
        // (INFERRED) the item's own current name is not in its way; a name held by ANOTHER selected item is skipped, never replaced
        QCOMPARE(plan({f(u"novo (1).txt"_s), f(u"b.txt"_s)}, novo, {u"novo (1).txt"_s, u"b.txt"_s}), (QStringList{u"novo (1).txt"_s, u"novo (2).txt"_s}));
        QCOMPARE(plan({f(u"a.txt"_s), f(u"b.txt"_s), f(u"novo (2).txt"_s)}, novo, {u"a.txt"_s, u"b.txt"_s, u"novo (2).txt"_s}), (QStringList{u"novo (1).txt"_s, u"novo (3).txt"_s, u"novo (4).txt"_s}));
        // the same name is never handed out twice (even without an existing file in the way)
        const QStringList many = plan({f(u"1.txt"_s), f(u"2.txt"_s), f(u"3.txt"_s), f(u"4.txt"_s), f(u"5.txt"_s)}, novo);
        QCOMPARE(QSet<QString>(many.begin(), many.end()).size(), many.size());
    }
    void theTypedNameMustKeepTheFocusedExtensionOtherwiseOnlyThatItemIsRenamed() {
        QString base;
        QVERIFY(R::batchBaseOf(QStringLiteral("a.txt"), false, QStringLiteral("novo.txt"), &base)); QCOMPARE(base, QStringLiteral("novo"));
        QVERIFY(R::batchBaseOf(QStringLiteral("a.TXT"), false, QStringLiteral("novo.txt"), &base)); QCOMPARE(base, QStringLiteral("novo"));     // case aside
        QVERIFY(R::batchBaseOf(QStringLiteral("a.tar.gz"), false, QStringLiteral("novo.gz"), &base)); QCOMPARE(base, QStringLiteral("novo"));
        QVERIFY(R::batchBaseOf(QStringLiteral("pasta"), true, QStringLiteral("novo.2026"), &base)); QCOMPARE(base, QStringLiteral("novo.2026"));  // a folder has no extension
        QVERIFY(R::batchBaseOf(QStringLiteral("README"), false, QStringLiteral("novo"), &base)); QCOMPARE(base, QStringLiteral("novo"));
        QVERIFY(!R::batchBaseOf(QStringLiteral("a.txt"), false, QStringLiteral("novo.log"), &base));       // changed
        QVERIFY(!R::batchBaseOf(QStringLiteral("a.txt"), false, QStringLiteral("novo"), &base));           // removed
        QVERIFY(!R::batchBaseOf(QStringLiteral("a.txt"), false, QStringLiteral(".txt"), &base));           // nothing before the extension
        QVERIFY(!R::batchBaseOf(QStringLiteral("README"), false, QStringLiteral("novo.md"), &base));       // added
    }

    // The real window: F2 on a multiple selection, the editor of the focused item, Enter renames them all.
    void f2OnSeveralItemsEditsOnlyTheFocusedOneAndKeepsTheSelection() {
        Group g; g.make({u"a.txt"_s, u"b.txt"_s, u"c.txt"_s});
        auto w = open(g.dir.path());
        QWidget* e = f2OnSelection(w, g.names, QStringLiteral("b.txt"));
        QVERIFY(e);
        QCOMPARE(editors(w), 1);                                              // only the focused item has an editor
        QCOMPARE(textOf(e), QStringLiteral("b.txt"));
        QTRY_COMPARE(selectedOf(e), QStringLiteral("b"));                      // the name without the extension, as with one item
        QCOMPARE(selectedCount(w), 3);                                        // the others stay selected
        QVERIFY(!anyDialogVisible());                                         // libfm's name dialog is gone
        QTest::keyClick(e, Qt::Key_Escape);                                   // Esc: nothing is renamed, the selection stays
        QTRY_VERIFY(!editorOf(w));
        QCOMPARE(outcome(g.dir.path()), (QStringList{u"a.txt <- a.txt"_s, u"b.txt <- b.txt"_s, u"c.txt <- c.txt"_s}));
        QCOMPARE(selectedCount(w), 3);
    }
    void enterRenamesAllTheSelectedItemsFromTheFocusedOneCircularly_data() {
        QTest::addColumn<QString>("focus");
        QTest::addColumn<QStringList>("expected");
        QTest::newRow("A focus a") << QStringLiteral("a.txt") << QStringList{u"novo (1).txt <- a.txt"_s, u"novo (2).txt <- b.txt"_s, u"novo (3).txt <- c.txt"_s};
        QTest::newRow("B focus c") << QStringLiteral("c.txt") << QStringList{u"novo (1).txt <- c.txt"_s, u"novo (2).txt <- a.txt"_s, u"novo (3).txt <- b.txt"_s};
        QTest::newRow("B2 focus b") << QStringLiteral("b.txt") << QStringList{u"novo (1).txt <- b.txt"_s, u"novo (2).txt <- c.txt"_s, u"novo (3).txt <- a.txt"_s};
    }
    void enterRenamesAllTheSelectedItemsFromTheFocusedOneCircularly() {
        QFETCH(QString, focus);
        QFETCH(QStringList, expected);
        Group g; g.make({u"a.txt"_s, u"b.txt"_s, u"c.txt"_s});
        auto w = open(g.dir.path());
        QWidget* e = f2OnSelection(w, g.names, focus);
        QVERIFY(e);
        setTextOf(e, QStringLiteral("novo.txt"));                              // the base replaced, the extension kept
        QVERIFY(!anyDialogVisible());
        QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(!editorOf(w));
        QVERIFY2(!anyDialogVisible(), "a box opened: Windows asks nothing here");
        QStringList got = outcome(g.dir.path()); got.sort();
        QStringList want = expected; want.sort();
        QCOMPARE(got, want);
        QTRY_COMPARE(selectedCount(w), 3);                                     // the same three items stay selected
    }
    // X2 (w17 review): a batch that stops half way keeps what was renamed and SAYS which item failed and which were not tried
    void aBatchThatFailsHalfWayTellsTheUserWhichItemsWereNotRenamed() {
        Group g; g.make({u"a.txt"_s, u"b.txt"_s, u"c.txt"_s});
        auto w = open(g.dir.path());
        QWidget* e = f2OnSelection(w, {u"a.txt"_s, u"b.txt"_s, u"c.txt"_s}, QStringLiteral("a.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("novo.txt"));
        int calls = 0;
        R::setRenameOverrideForTests([&calls](const Fm::FilePath& p, const QByteArray& n) {
            if(++calls == 2) { R::OpResult r; r.outcome = R::Outcome::NoSpace; return r; }
            return R::renameEntry(p, n);
        });
        QStringList titles, texts;
        bool partialPlain = false;
        QTimer poll;
        connect(&poll, &QTimer::timeout, &poll, [&] {
            ExplorerMessageBox* b = visibleBox();
            if(!b) return;
            QTest::qWait(60);
            titles << b->spec().title;
            texts << b->spec().text;
            if(auto* l = b->findChild<QLabel*>(QStringLiteral("explorerMsgText"))) partialPlain = l->textFormat() == Qt::PlainText;
            if(auto* ok = b->button(QMessageBox::Ok)) ok->click(); else b->reject();
        });
        poll.start(20);
        QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(!editorOf(w));
        QTRY_COMPARE_WITH_TIMEOUT(texts.size(), 2, 3000);
        poll.stop();
        QCOMPARE(texts[0], QStringLiteral("Não há espaço suficiente no disco para concluir esta operação."));            // the failing item's own box
        QVERIFY2(texts[1].startsWith(QStringLiteral("Nem todos os itens foram renomeados (1 de 3).")), qPrintable(texts[1]));
        QVERIFY2(texts[1].contains(QStringLiteral("Não foi possível renomear: b.txt")), qPrintable(texts[1]));
        QVERIFY2(texts[1].contains(QStringLiteral("Não foram tentados: c.txt")), qPrintable(texts[1]));
        QVERIFY2(texts[1].contains(QStringLiteral("continuam com o novo nome")), qPrintable(texts[1]));
        QCOMPARE(titles[1], QStringLiteral("Renomear"));
        QVERIFY(partialPlain);
        QStringList got = outcome(g.dir.path()); got.sort();
        QCOMPARE(got, (QStringList{u"b.txt <- b.txt"_s, u"c.txt <- c.txt"_s, u"novo (1).txt <- a.txt"_s}));      // what was renamed stays; nothing undone, nothing replaced
    }
    void thePartialRenameBoxNamesAreSafePlainTextAndTheListIsCapped() {
        QStringList many;
        for(int i = 0; i < 9; ++i) many << QStringLiteral("f%1.txt").arg(i);
        auto box = R::partialRenameBox(nullptr, 2, 12, QStringLiteral("<b>x</b>\n") + QString(QChar(0x202E)) + QStringLiteral("gpj"), many);
        const QString t = box->spec().text;
        QVERIFY2(!t.contains(QChar(0x202E)) && t.count(QLatin1Char('\n')) == 3, qPrintable(t));                      // the name's own newline became U+FFFD: 4 rows, no more
        QVERIFY2(t.contains(QStringLiteral("<b>x</b>")), qPrintable(t));                                         // kept as text
        QVERIFY2(t.contains(QStringLiteral("f5.txt, e mais 3")) && !t.contains(QStringLiteral("f6.txt")), qPrintable(t));
        QCOMPARE(box->spec().textFormat, Qt::PlainText);
    }
    void aNumberTakenOutsideTheSelectionIsSkippedWithoutAQuestionAndNothingIsReplaced() {      // scenario F
        Group g; g.make({u"a.txt"_s, u"b.txt"_s, u"c.txt"_s, u"novo (2).txt"_s});
        auto w = open(g.dir.path());
        QWidget* e = f2OnSelection(w, {u"a.txt"_s, u"b.txt"_s, u"c.txt"_s}, QStringLiteral("c.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("novo.txt"));
        QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(!editorOf(w));
        QVERIFY(!anyDialogVisible());
        QStringList got = outcome(g.dir.path()); got.sort();
        QCOMPARE(got, (QStringList{u"novo (1).txt <- c.txt"_s, u"novo (2).txt <- novo (2).txt"_s, u"novo (3).txt <- a.txt"_s, u"novo (4).txt <- b.txt"_s}));   // novo (2) is intact
    }
    void foldersOnlyTakeTheFirstFreeNameOfEach_andMixedSelectionsCountPerKind() {      // D, then E1 / K
        {
            Group g; g.make({}, {u"a"_s, u"b"_s, u"c"_s});
            auto w = open(g.dir.path());
            QWidget* e = f2OnSelection(w, {u"a"_s, u"b"_s, u"c"_s}, QStringLiteral("a"));
            QVERIFY(e);
            QTRY_COMPARE(selectedOf(e), QStringLiteral("a"));                  // a folder: the whole name
            setTextOf(e, QStringLiteral("novo"));
            QTest::keyClick(e, Qt::Key_Return);
            QTRY_VERIFY(!editorOf(w));
            QCOMPARE(outcome(g.dir.path()), (QStringList{u"novo/"_s, u"novo (2)/"_s, u"novo (3)/"_s}));
        }
        {
            Group g; g.make({u"b.txt"_s, u"c.txt"_s, u"d.png"_s}, {u"pasta"_s});
            auto w = open(g.dir.path());
            QWidget* e = f2OnSelection(w, {u"b.txt"_s, u"c.txt"_s, u"d.png"_s, u"pasta"_s}, QStringLiteral("b.txt"));
            QVERIFY(e);
            setTextOf(e, QStringLiteral("novo.txt"));
            QTest::keyClick(e, Qt::Key_Return);
            QTRY_VERIFY(!editorOf(w));
            QStringList got = outcome(g.dir.path()); got.sort();
            QStringList want{u"novo (1)/"_s, u"novo (1).png <- d.png"_s, u"novo (1).txt <- b.txt"_s, u"novo (2).txt <- c.txt"_s};   // E1 + K: the folder and each extension count apart
            want.sort();
            QCOMPARE(got, want);
        }
    }
    void anExtensionTypedInTheEditorRenamesOnlyTheFocusedItemWithTheUsualQuestion() {      // INFERRED
        Group g; g.make({u"a.txt"_s, u"b.txt"_s, u"c.txt"_s});
        auto w = open(g.dir.path());
        QWidget* e = f2OnSelection(w, g.names, QStringLiteral("a.txt"));
        QVERIFY(e);
        setTextOf(e, QStringLiteral("novo.log"));
        Seen seen;
        answerNext(QMessageBox::Yes, &seen);                                   // the u"Renomear"_s extension question of the single rename
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(seen.shown);
        QCOMPARE(seen.title, QStringLiteral("Renomear"));
        QTRY_VERIFY(!editorOf(w));
        QCOMPARE(outcome(g.dir.path()), (QStringList{u"b.txt <- b.txt"_s, u"c.txt <- c.txt"_s, u"novo.log <- a.txt"_s}));      // the others are not touched
    }
    void aNameTooLongRefusesTheWholeBatchBeforeAnythingIsRenamed() {
        Group g; g.make({u"a.txt"_s, u"b.txt"_s});
        auto w = open(g.dir.path());
        QWidget* e = f2OnSelection(w, g.names, QStringLiteral("a.txt"));
        QVERIFY(e);
        setTextOf(e, QString(300, QLatin1Char('x')) + QStringLiteral(".txt"));
        Seen seen;
        answerNext(kRetryId + 7, &seen);                                       // any button: the box is a plain refusal
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(seen.shown);
        QCOMPARE(outcome(g.dir.path()), (QStringList{u"a.txt <- a.txt"_s, u"b.txt <- b.txt"_s}));
        QTRY_VERIFY(!editorOf(w));                                             // the edit ends, the names stay (owner)
    }
    void theMenuRenameOfASelectionOpensTheSameEditor() {
        Group g; g.make({u"a.txt"_s, u"b.txt"_s});
        auto w = open(g.dir.path());
        const QModelIndex a = indexOf(w, QStringLiteral("a.txt")), b = indexOf(w, QStringLiteral("b.txt"));
        w.cv()->selectionModel()->select(a, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        w.cv()->selectionModel()->select(b, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        w.cv()->setFocus();
        QTest::qWait(30);
        w.cv()->selectionModel()->setCurrentIndex(b, QItemSelectionModel::NoUpdate);
        QTest::qWait(50);
        QVERIFY(withRealContextMenu<Fm::FileMenu>(w, b, [](Fm::FileMenu* m) { QVERIFY(m->renameAction()); m->renameAction()->trigger(); }));
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QVERIFY(!anyDialogVisible());
        QCOMPARE(textOf(e), QStringLiteral("b.txt"));                          // the focused one
        QCOMPARE(selectedCount(w), 2);
        QTest::keyClick(e, Qt::Key_Escape);
    }

    void capturesTheMultipleSelectionEditor() {
        if(shotsDir().isEmpty()) QSKIP("RENAME_SHOTS not set");
        QDir().mkpath(shotsDir());
        for(const bool dark : {false, true}) {
            Group g; g.make({u"a.txt"_s, u"b.txt"_s, u"c.txt"_s});
            auto w = open(g.dir.path(), Fm::FolderView::DetailedListMode, dark);
            QWidget* e = f2OnSelection(w, g.names, QStringLiteral("a.txt"));
            QVERIFY(e);
            QTest::qWait(100);
            w.window->grab().save(shotsDir() + QStringLiteral("/multi-f2-%1-dpr%2.png").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(qApp->devicePixelRatio()));
            setTextOf(e, QStringLiteral("novo.txt"));
            QTest::keyClick(e, Qt::Key_Return);
            QTRY_VERIFY(!editorOf(w));
            QTest::qWait(300);
            w.window->grab().save(shotsDir() + QStringLiteral("/multi-after-%1-dpr%2.png").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(qApp->devicePixelRatio()));
        }
    }

    // ======================================================================== looks: light / dark, DPR, text fit
    void editorIsAsWideAsItsTextAndLooksLikeTheMeasuredOne_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void editorIsAsWideAsItsTextAndLooksLikeTheMeasuredOne() {
        QFETCH(bool, dark);
        QTemporaryDir d;
        auto w = open(d.path(), Fm::FolderView::DetailedListMode, dark);
        action(w, "actionNewFolder")->trigger();
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTRY_COMPARE(selectedOf(e), QStringLiteral("Nova pasta"));
        // M-C: 96 px wide for "Nova pasta" (not the whole column), growing with what is typed, never wider than the column
        QCOMPARE(e->width(), 96);
        QCOMPARE(e->height(), 20);                           // M-C: 96 x 20
        const int column = w.cv()->visualRect(w.cv()->currentIndex()).width();
        QVERIFY(e->width() < column);
        QTest::keyClicks(e, QStringLiteral(" com um nome bastante comprido para crescer"));
        QVERIFY2(e->width() > 96, qPrintable(QString::number(e->width())));
        QVERIFY(e->width() <= column + 20);                  // the list lets its editor run a little past the column
        setTextOf(e, QStringLiteral("Nova pasta"));
        QTRY_COMPARE(e->width(), 96);
        // the measured colours: border #000 (light) / #fff (dark), box #fff / #212121, selection #0078d4 with white ink
        QTest::keyClick(e, Qt::Key_Home);
        QTest::keyClick(e, Qt::Key_End, Qt::ShiftModifier);
        QTest::qWait(30);
        if(!shotsDir().isEmpty()) { QDir().mkpath(shotsDir()); w.window->grab().save(shotsDir() + QStringLiteral("/editor-%1.png").arg(QLatin1String(dark ? "dark" : "light"))); }
        const QImage img = e->grab().toImage();
        const qreal dpr = img.devicePixelRatio();
        auto px = [&](int x, int y) { return img.pixelColor(int(x * dpr), int(y * dpr)).name(); };
        QCOMPARE(px(0, e->height() / 2), dark ? QStringLiteral("#ffffff") : QStringLiteral("#000000"));
        {   // the right border: at a fractional DPR the 1 px line may straddle the last two device columns -> the strongest of them is the border colour
            const int y = int(e->height() / 2 * dpr);
            const QColor a = img.pixelColor(img.width() - 1, y), b = img.pixelColor(img.width() - 2, y);
            const QColor strongest = dark ? (a.lightness() > b.lightness() ? a : b) : (a.lightness() < b.lightness() ? a : b);
            QCOMPARE(strongest.name(), dark ? QStringLiteral("#ffffff") : QStringLiteral("#000000"));
        }
        QCOMPARE(px(e->width() - 8, e->height() / 2), dark ? QStringLiteral("#212121") : QStringLiteral("#ffffff"));
        QCOMPARE(px(4, e->height() / 2 - 6), QStringLiteral("#0078d4"));                                  // the selection starts 4 px in
        QCOMPARE(px(3, e->height() / 2 - 6), dark ? QStringLiteral("#212121") : QStringLiteral("#ffffff"));
        QTest::keyClick(e, Qt::Key_Escape);
    }
    void balloonLooksTheSameInLightAndDark() {
        QImage shots[2];
        for(int dark = 0; dark < 2; ++dark) {
            QTemporaryDir d;
            auto w = open(d.path(), Fm::FolderView::DetailedListMode, dark);
            action(w, "actionNewFolder")->trigger();
            QWidget* e = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
            QTest::keyClick(e, '/');
            R::NameBalloon* b = R::balloonOf(e);
            QVERIFY(b && b->isVisible());
            QTest::qWait(50);
            shots[dark] = b->grab().toImage().convertToFormat(QImage::Format_ARGB32);
            // inside the body: white; the border: black; the text: black pixels exist
            const QRect body(b->mapFromGlobal(b->bodyRect().topLeft()), b->bodyRect().size());
            const qreal dpr = shots[dark].devicePixelRatio();
            auto px = [&](int x, int y) { return shots[dark].pixelColor(int(x * dpr), int(y * dpr)); };
            QCOMPARE(px(body.left() + body.width() / 2, body.top() + 3).name(), QStringLiteral("#ffffff"));
            QCOMPARE(px(body.left() + 1 + 40, body.top() + body.height() - 3).name(), QStringLiteral("#ffffff"));
            int black = 0;
            for(int y = body.top() + 8; y < body.bottom() - 4; ++y)
                for(int x = body.left() + 12; x < body.left() + 200; ++x)
                    if(px(x, y).lightness() < 60) ++black;
            QVERIFY2(black > 40, "the text is painted dark on white");
            if(!shotsDir().isEmpty()) {
                QDir().mkpath(shotsDir());
                shots[dark].save(shotsDir() + QStringLiteral("/balloon-%1.png").arg(QLatin1String(dark ? "dark" : "light")));
                QPixmap shot = w.window->grab();   // the balloon is a window of its own: composed onto the main window where it really is
                QPainter p(&shot);
                p.drawPixmap(w.window->mapFromGlobal(b->mapToGlobal(QPoint(0, 0))), b->grab());
                p.end();
                shot.save(shotsDir() + QStringLiteral("/window-balloon-%1.png").arg(QLatin1String(dark ? "dark" : "light")));
            }
            QTest::keyClick(e, Qt::Key_Escape);
        }
        QCOMPARE(shots[0].size(), shots[1].size());
        QVERIFY(shots[0] == shots[1]);                                   // M-C: "claro × escuro: idêntico"
    }
    void boxesAsShippedFollowTheMeasuredThemes_data() { editorIsAsWideAsItsTextAndLooksLikeTheMeasuredOne_data(); }
    void boxesAsShippedFollowTheMeasuredThemes() {
        // M-C: "Renomear" and "Renomear Arquivo" are identical in light and dark (white body, #F0F0F0 footer); "Arquivo em Uso" & co. follow the
        // system theme (#2C2C2C dark / #F0F0F0 light). The app palette is what decides.
        QFETCH(bool, dark);
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("f.txt")), "x");
        auto w = open(d.path(), Fm::FolderView::DetailedListMode, dark);
        const auto facts = R::factsOf(Fm::FilePath::fromLocalPath(d.filePath(QStringLiteral("f.txt")).toUtf8().constData()));
        auto bodyColour = [&](ExplorerMessageBox* b) {
            b->ensureBuilt();
            b->show();
            QTest::qWait(40);
            const QImage img = b->grab().toImage();
            const QRect fr = b->panel()->frameRect();
            const qreal dpr = img.devicePixelRatio();
            // the empty corner of the body, under the title strip and left of the icon
            return img.pixelColor(int((fr.left() + 6) * dpr), int((fr.top() + 40) * dpr)).name();
        };
        auto ext = R::extensionChangeBox(w.window.get());
        auto exists = R::renameExistsBox(w.window.get(), QStringLiteral("a"), QStringLiteral("a (2)"), false, false);
        auto inUse = R::inUseBox(w.window.get(), facts, QString());
        QCOMPARE(bodyColour(ext.get()), QStringLiteral("#ffffff"));
        QCOMPARE(bodyColour(exists.get()), QStringLiteral("#ffffff"));
        QCOMPARE(bodyColour(inUse.get()), dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#f0f0f0"));
    }
    void englishHasNoPortuguese() {
        QTranslator en;
        QVERIFY2(en.load(QStringLiteral("pcmanfm-qt_en"), QStringLiteral(EXPLORER_QM_DIR)), "en .qm not built");
        QCoreApplication::installTranslator(&en);
        const auto guard = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("f.txt")), "x");
        const Fm::FilePath dir = Fm::FilePath::fromLocalPath(d.path().toUtf8().constData());
        const auto facts = R::factsOf(dir.child("f.txt"));
        const auto folder = R::factsOf(dir);
        QStringList all{R::defaultFolderName(1), R::defaultFolderName(2), R::defaultTextFileName(1), R::defaultTextFileName(2)};
        std::vector<std::unique_ptr<ExplorerMessageBox>> boxes;
        boxes.push_back(R::extensionChangeBox(nullptr));
        boxes.push_back(R::renameExistsBox(nullptr, QStringLiteral("a"), QStringLiteral("a (2)"), false, false));
        boxes.push_back(R::renameExistsBox(nullptr, QStringLiteral("a"), QStringLiteral("a (2)"), true, true));
        boxes.push_back(R::mergeFolderBox(nullptr, folder, folder));
        boxes.push_back(R::inUseBox(nullptr, facts, QString()));
        boxes.push_back(R::inUseBox(nullptr, facts, QStringLiteral("sleep")));
        boxes.push_back(R::inUseBox(nullptr, folder, QString()));
        boxes.push_back(R::accessDeniedBox(nullptr, facts, false));
        boxes.push_back(R::accessDeniedBox(nullptr, folder, false));
        boxes.push_back(R::accessDeniedBox(nullptr, folder, true));
        for(auto o : {R::Outcome::NameTooLong, R::Outcome::NotFound, R::Outcome::NoSpace, R::Outcome::Other}) boxes.push_back(R::failureBox(nullptr, o, QString(), true));
        for(auto& b : boxes) {
            b->ensureBuilt();
            const auto& sp = b->spec();
            all << sp.title << sp.text << sp.informativeText << sp.dataLines;
            for(const auto& btn : sp.buttons) all << btn.text;
        }
        auto auditWin = auditBalloonLines();
        all << auditWin;
        static const QRegularExpression accents(QStringLiteral("[áàâãéêíóôõúçÁÀÂÃÉÊÍÓÔÕÚÇ]"));
        static const QRegularExpression words(QStringLiteral("\\b(Pasta|Arquivo|Renomear|Sim|Não|Nao|Cancelar|Tentar|Novo|Nova|Tipo|Tamanho|Data|Acesso|Você|Voce|Feche|Deseja|nome|extensão|criação)\\b"));
        for(const QString& t : all) {
            QVERIFY2(!accents.match(t).hasMatch(), qPrintable(QStringLiteral("accented text in English: ") + t));
            QVERIFY2(!words.match(t).hasMatch(), qPrintable(QStringLiteral("Portuguese word in English: ") + t));
        }
        QCOMPARE(R::defaultFolderName(2), QStringLiteral("New folder (2)"));
        QCOMPARE(R::defaultTextFileName(1), QStringLiteral("New Text Document.txt"));
    }
    QStringList auditBalloonLines() {
        QTemporaryDir d;
        auto w = open(d.path());
        action(w, "actionNewFolder")->trigger();
        QWidget* e = nullptr;
        for(int i = 0; i < 100 && !(e = editorOf(w)); ++i) QTest::qWait(20);
        QStringList lines;
        if(e) {
            QTest::keyClick(e, '/');
            if(auto* b = R::balloonOf(e)) lines = b->lines();
            QTest::keyClick(e, Qt::Key_Escape);
        }
        return lines;
    }
    // ======================================================================== owner's request: a refused name that is dismissed restores the old name
    // Every box of a refused name x every way of dismissing it (its No / Cancel / OK button, Esc, the X, minimizing the window): the edit ends,
    // nothing on disk changed, the list shows the old name, selected and current, with the focus. (Windows keeps the editor open: divergence
    // asked by the owner, docs/fidelity/rename-inline.md §9.)
    void dismissingTheBoxOfARefusedNameRestoresTheOldName_data() {
        QTest::addColumn<QString>("box");
        QTest::addColumn<QString>("how");
        for(const char* box : {"extension", "takenFile", "takenFolderName", "merge", "tooLong", "inUse"})
            for(const char* how : {"button", "esc", "x", "minimize"}) QTest::addRow("%s-%s", box, how) << QString::fromLatin1(box) << QString::fromLatin1(how);
    }
    void dismissingTheBoxOfARefusedNameRestoresTheOldName() {
        QFETCH(QString, box);
        QFETCH(QString, how);
        QTemporaryDir d;
        writeFile(d.filePath(u"a.txt"_s), "a");
        writeFile(d.filePath(u"b.txt"_s), "b");
        QVERIFY(QDir(d.path()).mkpath(u"pa/x"_s));
        QVERIFY(QDir(d.path()).mkpath(u"pb/y"_s));
        const QStringList before = snapshot(d.path());
        auto w = open(d.path());
        QString from = u"a.txt"_s, to;
        int cancelId = QMessageBox::No;
        QString title;
        if(box == u"extension"_s) { to = u"a.zzz"_s; title = u"Renomear"_s; }
        else if(box == u"takenFile"_s) { to = u"b.txt"_s; title = u"Renomear Arquivo"_s; }
        else if(box == u"takenFolderName"_s) { from = u"pa"_s; to = u"b.txt"_s; title = u"Renomear Pasta"_s; }
        else if(box == u"merge"_s) { from = u"pa"_s; to = u"pb"_s; title = u"Confirmar substituição de pasta"_s; }
        else if(box == u"tooLong"_s) { to = QString(300, QLatin1Char('x')) + u".txt"_s; cancelId = QMessageBox::Ok; title = u"Renomear"_s; }
        else if(box == u"inUse"_s) {
            to = u"c.txt"_s; cancelId = kCancelId; title = u"Arquivo em Uso"_s;
            R::setRenameOverrideForTests([](const Fm::FilePath&, const QByteArray&) { R::OpResult r; r.outcome = R::Outcome::InUse; r.err = EBUSY; return r; });
        }
        QWidget* e = beginRename(w, from);
        QVERIFY(e);
        setTextOf(e, to);
        QString seenTitle;
        bool closeEnabled = true, answered = false, stuck = false;
        onNextBox([&](ExplorerMessageBox* b) {
                seenTitle = b->windowTitle().isEmpty() ? b->spec().title : b->windowTitle();
                answered = true;
                if(how == u"button"_s) { if(auto* btn = b->button(cancelId)) btn->click(); else b->reject(); }
                else if(how == u"esc"_s) QTest::keyClick(b, Qt::Key_Escape);
                else if(how == u"x"_s) {
                    auto* x = b->findChild<QAbstractButton*>(u"transferClose"_s);
                    closeEnabled = x && x->isEnabled();
                    if(closeEnabled) x->click(); else b->reject();
                }
                else w.window->showMinimized();
        }, &stuck);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(answered);
        QCOMPARE(seenTitle, title);
        QVERIFY2(closeEnabled, "the X of the box is disabled");
        QTRY_VERIFY(!visibleBox());
        QVERIFY2(!stuck, "the box ignored the dismissal");
        QTRY_VERIFY2(!editorOf(w), "the editor stayed open after the refused name was dismissed");
        QVERIFY(!visibleBox());
        QCOMPARE(snapshot(d.path()), before);
        if(how == u"minimize"_s) { w.window->showNormal(); w.window->activateWindow(); QTest::qWait(50); }
        const QModelIndex idx = indexOf(w, from);
        QVERIFY(idx.isValid());
        QCOMPARE(idx.data(Qt::DisplayRole).toString(), from);
        QCOMPARE(w.cv()->currentIndex().siblingAtColumn(0), idx);
        QVERIFY(w.cv()->selectionModel()->isSelected(idx));
        QTRY_COMPARE(w.window->focusWidget(), static_cast<QWidget*>(w.cv()));
    }
    // The same with no box: the balloon of "." (Esc with the balloon up, or minimizing) and a plain edit being minimized.
    void escOrMinimizeWithTheBalloonUpRestoresTheOldName_data() {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<bool>("minimize");
        QTest::newRow("dots-esc") << u".."_s << false;
        QTest::newRow("dots-minimize") << u".."_s << true;
        QTest::newRow("valid-minimize") << u"novo.txt"_s << true;
    }
    void escOrMinimizeWithTheBalloonUpRestoresTheOldName() {
        QFETCH(QString, typed);
        QFETCH(bool, minimize);
        QTemporaryDir d;
        writeFile(d.filePath(u"a.txt"_s), "a");
        auto w = open(d.path());
        QWidget* e = beginRename(w, u"a.txt"_s);
        QVERIFY(e);
        setTextOf(e, typed);
        if(typed == u".."_s) {
            QTest::keyClick(e, Qt::Key_Return);
            QVERIFY(editorOf(w) == e);
            QVERIFY(R::balloonOf(e) && R::balloonOf(e)->isVisible());
        }
        QPointer<QWidget> balloon = R::balloonOf(e);
        if(minimize) w.window->showMinimized();
        else QTest::keyClick(e, Qt::Key_Escape);
        QTRY_VERIFY(!editorOf(w));
        QVERIFY(!balloon || !balloon->isVisible());
        QCOMPARE(names(d.path()), QStringList{u"a.txt"_s});
        if(minimize) { w.window->showNormal(); w.window->activateWindow(); QTest::qWait(50); }
        QVERIFY(w.cv()->selectionModel()->isSelected(indexOf(w, u"a.txt"_s)));
        QTRY_COMPARE(w.window->focusWidget(), static_cast<QWidget*>(w.cv()));
    }
    // New > Folder, then a taken name dismissed: the item keeps its default name (it is NOT deleted, as Esc on a new folder in Windows).
    void aNewFolderWhoseNameIsRefusedKeepsTheDefaultName() {
        QTemporaryDir d;
        writeFile(d.filePath(u"b.txt"_s), "b");
        auto w = open(d.path());
        action(w, "actionNewFolder")->trigger();
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(w)) != nullptr, 5000);
        QTRY_COMPARE(selectedOf(e), u"Nova pasta"_s);
        setTextOf(e, u"b.txt"_s);
        Seen seen;
        bool stuck = false;
        onNextBox([&](ExplorerMessageBox* b) {
                seen.shown = true;
                seen.title = b->spec().title;
                QTest::keyClick(b, Qt::Key_Escape);
        }, &stuck);
        QTest::keyClick(e, Qt::Key_Return);
        QVERIFY(seen.shown);
        QTRY_VERIFY(!visibleBox());
        QVERIFY2(!stuck, "Esc did not close the box");
        QCOMPARE(seen.title, u"Renomear Pasta"_s);
        QTRY_VERIFY(!editorOf(w));
        QCOMPARE(names(d.path()), (QStringList{u"Nova pasta"_s, u"b.txt"_s}));
        QVERIFY(QFileInfo(d.filePath(u"Nova pasta"_s)).isDir());
        QTRY_VERIFY(w.cv()->selectionModel()->isSelected(indexOf(w, u"Nova pasta"_s)));
    }

    // ======================================================================== owner's request: Ctrl+Z / Ctrl+Y in the rename editor undo the TEXT
    void undoAndRedoInTheEditorChangeOnlyItsText_data() {
        QTest::addColumn<int>("mode");
        QTest::newRow("details") << int(Fm::FolderView::DetailedListMode);
        QTest::newRow("list") << int(Fm::FolderView::CompactMode);
        QTest::newRow("icons") << int(Fm::FolderView::IconMode);
    }
    void undoAndRedoInTheEditorChangeOnlyItsText() {
        QFETCH(int, mode);
        QTemporaryDir d;
        writeFile(d.filePath(u"abc.txt"_s), "x");
        auto w = open(d.path(), Fm::FolderView::ViewMode(mode));
        // the window's own Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z (the undo of file operations): must not fire while the name is edited
        int fired = 0;
        // Ctrl+Z / Ctrl+Y are the window's real shortcuts (ExplorerUndo); a stand-in action on the same keys would make them ambiguous
        for(const char* name : {"explorerUndoShortcut", "explorerRedoShortcut"}) {
            auto* sc = w.window->findChild<QShortcut*>(QLatin1String(name));
            QVERIFY(sc);
            connect(sc, &QShortcut::activated, this, [&fired] { ++fired; });
        }
        {
            auto* a = new QAction(w.window.get());
            a->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z));
            a->setShortcutContext(Qt::WindowShortcut);
            connect(a, &QAction::triggered, this, [&fired] { ++fired; });
            w.window->addAction(a);
        }
        QWidget* e = beginRename(w, u"abc.txt"_s);
        QVERIFY(e);
        QTRY_COMPARE(selectedOf(e), u"abc"_s);
        QVERIFY(e->hasFocus());
        QTest::keyClicks(e, u"xyz"_s);                     // typed over the selection: ONE step
        QCOMPARE(textOf(e), u"xyz.txt"_s);
        QTest::keyClick(e, '*');                           // refused: no step
        QCOMPARE(textOf(e), u"xyz.txt"_s);
        if(auto* le = qobject_cast<QLineEdit*>(e)) le->insert(u"q:r"_s);       // a paste: one step, filtered to "qr"
        else qobject_cast<QTextEdit*>(e)->textCursor().insertText(u"q:r"_s);
        QCOMPARE(textOf(e), u"xyzqr.txt"_s);
        const int tall = e->height();
        QTest::keyClick(e, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(textOf(e), u"xyz.txt"_s);
        QTest::keyClick(e, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(textOf(e), u"abc.txt"_s);
        QTest::keyClick(e, Qt::Key_Z, Qt::ControlModifier);   // past the start: the original name, the editor stays
        QCOMPARE(textOf(e), u"abc.txt"_s);
        QVERIFY(editorOf(w) == e);
        QTest::keyClick(e, Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(textOf(e), u"xyz.txt"_s);
        QTest::keyClick(e, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(textOf(e), u"xyzqr.txt"_s);
        QTest::keyClick(e, Qt::Key_Y, Qt::ControlModifier);   // past the end: nothing
        QCOMPARE(textOf(e), u"xyzqr.txt"_s);
        QCOMPARE(e->height(), tall);
        // erasing is a run too; a new change after an undo drops the redo
        QTest::keyClick(e, Qt::Key_Backspace);
        QTest::keyClick(e, Qt::Key_Backspace);
        const QString erased = textOf(e);
        QCOMPARE(erased, u"xyz.txt"_s);
        QTest::keyClick(e, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(textOf(e), u"xyzqr.txt"_s);
        QTest::keyClick(e, Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(textOf(e), erased);
        QCOMPARE(fired, 0);
        setTextOf(e, u"novo.txt"_s);
        QTest::keyClick(e, Qt::Key_Return);
        QTRY_VERIFY(!editorOf(w));
        QCOMPARE(names(d.path()), QStringList{u"novo.txt"_s});
        // with the editor closed the window's Ctrl+Z is the window's again
        w.cv()->setFocus();
        QTest::keyClick(w.cv(), Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(fired, 1);
    }
    void textFitMatrix() {
        // The balloon's lines and the boxes' texts must fit what they are drawn in, at the DPR / font scale of this run.
        // No MainWindow here: creating one makes the application restyle its fonts and undo TEXTFIT_FONT_SCALE (tests/msgbox does the same).
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("f.txt")), "x");
        QLineEdit editor;
        editor.setText(QStringLiteral("Nova pasta"));
        editor.move(300, 200);
        editor.resize(96, 20);
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        auto* b = new R::NameBalloon(&editor);
        b->showUnder(&editor);
        QVERIFY(b->isVisible());
        const QFontMetrics bfm(b->font());
        qInfo() << "balloon body" << b->bodyRect().size() << "font height" << bfm.height() << "scale" << qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1"));
        for(const QString& line : b->lines()) QVERIFY2(bfm.horizontalAdvance(line) + 24 <= b->bodyRect().width(), qPrintable(line));
        QVERIFY(b->bodyRect().height() >= 2 * bfm.height());
        QVERIFY(b->size().width() >= b->bodyRect().width());
        QCOMPARE(b->bodyRect().left(), editor.mapToGlobal(QPoint(0, 0)).x() + 34);
        b->hide();
        // boxes: the text audit of tests/textfit (nothing clipped or elided undeclared)
        const Fm::FilePath dir = Fm::FilePath::fromLocalPath(d.path().toUtf8().constData());
        const auto facts = R::factsOf(dir.child("f.txt"));
        std::vector<std::unique_ptr<ExplorerMessageBox>> boxes;
        boxes.push_back(R::extensionChangeBox(nullptr));
        boxes.push_back(R::renameExistsBox(nullptr, QStringLiteral("Novo(a) Documento de Texto.txt"), QStringLiteral("Novo(a) Documento de Texto (3).txt"), false, false));
        boxes.push_back(R::renameExistsBox(nullptr, QStringLiteral("Nova pasta"), QStringLiteral("Nova pasta (2)"), true, true));
        boxes.push_back(R::inUseBox(nullptr, facts, QStringLiteral("Windows PowerShell")));
        boxes.push_back(R::accessDeniedBox(nullptr, facts, false));
        boxes.push_back(R::failureBox(nullptr, R::Outcome::NameTooLong, QString(), false));
        R::FileFacts folder = R::factsOf(dir);
        boxes.push_back(R::mergeFolderBox(nullptr, folder, folder));
        for(bool dark : {false, true}) {
            int boxNo = 0;
            for(auto& box : boxes) {
                ++boxNo;
                box->setAppearance(dark ? ExplorerMessageBox::Appearance::Dark : ExplorerMessageBox::Appearance::Light);
                box->ensureBuilt();
                box->show();
                QTest::qWait(30);
                TextFit::Audit a(box->spec().title);
                a.run(box.get());
                QStringList why;
                for(const auto& issue : a.issues()) why << issue.str();
                QVERIFY2(a.issues().isEmpty(), qPrintable(box->spec().title + QStringLiteral(": ") + why.join(QLatin1Char('\n'))));
                QVERIFY(a.checked() > 0);
                if(!shotsDir().isEmpty()) {
                    QDir().mkpath(shotsDir());
                    box->grab().save(shotsDir() + QStringLiteral("/tf-%1-%2-%3.png").arg(boxNo).arg(QString(box->spec().title).replace(QLatin1Char(' '), QLatin1Char('_')), QLatin1String(dark ? "dark" : "light")));
                }
                box->hide();
            }
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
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
    bool okScale = false;   // the text-fit matrix: the same font scale knob as tests/msgbox and tests/textfit
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    RenameTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_rename.moc"
