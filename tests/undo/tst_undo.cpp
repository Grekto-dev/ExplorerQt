// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Undo / Redo of file operations (pcmanfm/explorerundo.*, docs/fidelity/undo.md): real files, libfm's real transfer jobs, the private
// Lixeira of the test session (XDG_DATA_HOME). Each operation undone and redone; the owner's folder rule (only inside an involved folder,
// leaving and coming back works, a move works from the source and from the destination); a changed state is refused without loss; nothing
// is ever overwritten; one history for every window; Ctrl+Z in a text field (address / search box) does not touch files.
#include "application.h"
#include "explorerfileprompts.h"
#include "explorericons.h"
#include "explorerrenameprompts.h"
#include "explorerundo.h"
#include "explorerzip.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "settings.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/folderview.h>

#include <QAction>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMenu>
#include <QTemporaryDir>
#include <QTest>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QApplication>
#include <QTimer>
#include <QTextEdit>
#include <QAbstractItemView>
#include <QItemSelectionModel>
#include <QToolButton>
#include <QStyle>
#include <QIcon>
#include <QImage>
#include <memory>
#include <QContextMenuEvent>
#include <algorithm>
#include <ctime>

using namespace Qt::StringLiterals;

namespace {
bool g_private = false;

Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(QFile::encodeName(p).constData()); }
bool put(const QString& p, const QByteArray& bytes) { QFile f(p); return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(); }
QByteArray get(const QString& p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<none>"); }
bool exists(const QString& p) { return QFileInfo::exists(p); }
QString trashFiles() { return QString::fromLocal8Bit(qgetenv("XDG_DATA_HOME")) + u"/Trash/files"_s; }
bool inTrash(const QString& name) { return QDir(trashFiles()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).contains(name); }

Fm::FileInfoList infosOf(const QStringList& paths) {
    Fm::FileInfoList list;
    for(const QString& p : paths) {
        GFileInfo* gi = g_file_query_info(fp(p).gfile().get(), "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
        if(gi) list.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, fp(p), fp(p).parent()));
    }
    return list;
}

// Answers every modal box with reject() (No / Cancel / Esc) while alive.
struct DeclineBoxes {
    QTimer t;
    int answered = 0;
    DeclineBoxes() {
        t.setInterval(20);
        QObject::connect(&t, &QTimer::timeout, [this] {
            if(QWidget* m = QApplication::activeModalWidget()) {
                if(auto* d = qobject_cast<QDialog*>(m)) { ++answered; QTimer::singleShot(0, d, &QDialog::reject); }
            }
        });
        t.start();
    }
};

double cpuMs(clockid_t c) { timespec t; clock_gettime(c, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
double median(QList<double> v) { std::sort(v.begin(), v.end()); return v.isEmpty() ? 0 : v.at(v.size() / 2); }

// Thread CPU from the right click until the popup menu is shown (the menu is closed right away).
struct MenuTimer : QObject {
    double start = 0, shown = -1;
    bool eventFilter(QObject* o, QEvent* e) override {
        if(e->type() == QEvent::Show && shown < 0) if(auto* m = qobject_cast<QMenu*>(o); m && (!m->parentWidget() || !m->parentWidget()->inherits("QMenu"))) {
            shown = cpuMs(CLOCK_THREAD_CPUTIME_ID) - start;
            QTimer::singleShot(0, m, [m] { m->close(); });
        }
        return false;
    }
};

struct Messages {
    QStringList seen;
    Messages() { ExplorerUndo::setMessageHookForTests([this](const QString& t, const QString& x) { seen << t + u" | "_s + x; }); }
    ~Messages() { ExplorerUndo::setMessageHookForTests({}); }
};
}

class UndoTest : public QObject {
    Q_OBJECT
    QTemporaryDir* root_ = nullptr;
    QString A, B, C;
    void fresh() {
        delete root_;
        root_ = new QTemporaryDir(QDir::homePath() + u"/undo-XXXXXX"_s);   // same file system as the private Lixeira
        QVERIFY(root_->isValid());
        A = root_->path() + u"/A"_s; B = root_->path() + u"/B"_s; C = root_->path() + u"/C"_s;
        QVERIFY(QDir().mkpath(A) && QDir().mkpath(B) && QDir().mkpath(C));
        ExplorerUndo::clear();
    }
    void waitUndoCount(int n) { QTRY_COMPARE_WITH_TIMEOUT(ExplorerUndo::undoCount(), n, 15000); }
    static int inkOf(const QImage& image, double* meanLuma = nullptr) {
        int ink = 0;
        double luma = 0;
        const QImage img = image.convertToFormat(QImage::Format_ARGB32);
        for(int y = 0; y < img.height(); ++y)
            for(int x = 0; x < img.width(); ++x) {
                const QRgb c = img.pixel(x, y);
                if(qAlpha(c) > 128) { ++ink; luma += 0.299 * qRed(c) + 0.587 * qGreen(c) + 0.114 * qBlue(c); }
            }
        if(meanLuma) *meanLuma = ink ? luma / ink : 0;
        return ink;
    }
    // Clean-system test of 0.3.4: the Desfazer/Refazer rows of "···" had no glyph (QIcon::fromTheme("edit-undo") is null in the app's themes);
    // Windows draws one (docs/fidelity/undo.md). The row's icon must paint ink at DPR 1/1.5/2, at the same size as the menu's other rows,
    // with the light and dark artwork of the same role.
    void checkRowGlyph(QMenu* menu, QAction* row, const QString& role) {
        QVERIFY2(!row->icon().isNull(), qPrintable(row->text() + u": no icon"_s));
        const int s = menu->style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, menu);
        for(const double dpr : {1.0, 1.5, 2.0}) {
            const QPixmap px = row->icon().pixmap(QSize(s, s), dpr);
            QCOMPARE(px.size(), QSize(qRound(s * dpr), qRound(s * dpr)));
            QVERIFY2(inkOf(px.toImage()) > int(4 * dpr * dpr), qPrintable(u"%1 at DPR %2: an empty glyph"_s.arg(row->text()).arg(dpr)));
        }
        int compared = 0;
        for(QAction* other : menu->actions()) {
            if(other == row || other->isSeparator() || other->icon().isNull()) continue;
            QCOMPARE(row->icon().actualSize(QSize(s, s)), other->icon().actualSize(QSize(s, s)));
            ++compared;
        }
        QVERIFY2(compared >= 3, "no neighbour row with an icon to compare with");
        const QString light = PCManFM::ExplorerIcons::resourcePath(role, false), dark = PCManFM::ExplorerIcons::resourcePath(role, true);
        QVERIFY2(!light.isEmpty() && !dark.isEmpty() && light != dark, qPrintable(role));
        double lightLuma = 0, darkLuma = 0;
        QVERIFY(inkOf(QIcon(light).pixmap(QSize(s, s), 2.0).toImage(), &lightLuma) > 20);
        QVERIFY(inkOf(QIcon(dark).pixmap(QSize(s, s), 2.0).toImage(), &darkLuma) > 20);
        QVERIFY2(lightLuma < 100 && darkLuma > 155, qPrintable(u"light ink %1, dark ink %2"_s.arg(lightLuma).arg(darkLuma)));
    }
private Q_SLOTS:
    void init() { fresh(); }
    void cleanupTestCase() { delete root_; }

    void renameThroughTheCommitIsUndoneAndRedone() {
        QVERIFY(put(A + u"/a.txt"_s, "one"));
        const auto r = ExplorerRename::commitRename(nullptr, fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"b.txt"_s);
        Q_UNUSED(r);
        QVERIFY(exists(A + u"/b.txt"_s));
        QCOMPARE(ExplorerUndo::undoCount(), 1);
        QCOMPARE(ExplorerUndo::undoText(A), u"&Desfazer Renomear"_s);
        QVERIFY(ExplorerUndo::undo(A, nullptr));
        QVERIFY(exists(A + u"/a.txt"_s)); QVERIFY(!exists(A + u"/b.txt"_s));
        QCOMPARE(get(A + u"/a.txt"_s), QByteArray("one"));
        QCOMPARE(ExplorerUndo::redoText(A), u"&Refazer Renomear"_s);
        QVERIFY(ExplorerUndo::redo(A, nullptr));
        QVERIFY(exists(A + u"/b.txt"_s)); QVERIFY(!exists(A + u"/a.txt"_s));
    }

    void renamesOfOneTurnAreOneEntry() {
        QVERIFY(put(A + u"/x.txt"_s, "x") && put(A + u"/y.txt"_s, "y"));
        QVERIFY(QFile::rename(A + u"/x.txt"_s, A + u"/m (1).txt"_s) && QFile::rename(A + u"/y.txt"_s, A + u"/m (2).txt"_s));
        ExplorerUndo::recordRename(fp(A + u"/x.txt"_s), fp(A + u"/m (1).txt"_s));
        ExplorerUndo::recordRename(fp(A + u"/y.txt"_s), fp(A + u"/m (2).txt"_s));
        QCOMPARE(ExplorerUndo::undoCount(), 1);
        QVERIFY(ExplorerUndo::undo(A, nullptr));
        QCOMPARE(get(A + u"/x.txt"_s), QByteArray("x")); QCOMPARE(get(A + u"/y.txt"_s), QByteArray("y"));
    }

    void onlyInsideAnInvolvedFolderAndTheTopIsNeverSkipped() {
        QVERIFY(put(A + u"/a.txt"_s, "1"));
        ExplorerRename::commitRename(nullptr, fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"b.txt"_s);
        QVERIFY(!ExplorerUndo::canUndo(B));
        QVERIFY(ExplorerUndo::undoText(B).isEmpty());
        QVERIFY(!ExplorerUndo::undo(B, nullptr));   // another folder: nothing happens
        QVERIFY(exists(A + u"/b.txt"_s));
        QMenu menu;
        QVERIFY(!ExplorerUndo::undoAction(&menu, fp(B)));   // the menu row is not there
        QAction* row = ExplorerUndo::undoAction(&menu, fp(A));   // back in the folder: available again
        QVERIFY(row);
        QCOMPARE(row->text(), u"&Desfazer Renomear"_s);
        QCOMPARE(row->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_Z));
        // an entry of B on top hides the entry of A: Ctrl+Z in A does nothing (no skipping)
        QVERIFY(put(B + u"/c.txt"_s, "2"));
        ExplorerRename::commitRename(nullptr, fp(B + u"/c.txt"_s), false, u"c.txt"_s, u"d.txt"_s);
        QVERIFY(!ExplorerUndo::undo(A, nullptr));
        QVERIFY(exists(A + u"/b.txt"_s) && exists(B + u"/d.txt"_s));
        row->trigger();   // a stale row does not skip either
        QVERIFY(exists(A + u"/b.txt"_s));
        QVERIFY(ExplorerUndo::undo(B, nullptr));
        QVERIFY(ExplorerUndo::undo(A, nullptr));
        QVERIFY(exists(A + u"/a.txt"_s) && exists(B + u"/c.txt"_s));
    }

    void moveIsUndoneFromTheDestinationAndRedoneFromTheSource() {
        QVERIFY(put(A + u"/m.txt"_s, "move"));
        const Fm::FilePathList list{fp(A + u"/m.txt"_s)};
        ExplorerUndo::watch(Fm::FileOperation::moveFiles(list, fp(B)), list, fp(B));
        waitUndoCount(1);
        QVERIFY(exists(B + u"/m.txt"_s));
        QCOMPARE(ExplorerUndo::undoText(C), QString());
        QCOMPARE(ExplorerUndo::undoText(B), u"&Desfazer Mover"_s);
        QVERIFY(ExplorerUndo::canUndo(A));
        QVERIFY(ExplorerUndo::undo(B, nullptr));
        QVERIFY(exists(A + u"/m.txt"_s) && !exists(B + u"/m.txt"_s));
        QVERIFY(ExplorerUndo::redo(A, nullptr));
        QVERIFY(exists(B + u"/m.txt"_s) && !exists(A + u"/m.txt"_s));
    }

    void copyUndoSendsTheCopiesToTheLixeiraAndRedoBringsThemBack() {
        if(!g_private) QSKIP("needs the private session of w31-run (own Lixeira)");
        QVERIFY(put(A + u"/c.txt"_s, "copy") && put(A + u"/keep.txt"_s, "old"));
        QVERIFY(put(B + u"/keep.txt"_s, "dest"));   // a conflicting name is not part of the entry
        const Fm::FilePathList list{fp(A + u"/c.txt"_s)};
        ExplorerUndo::watch(Fm::FileOperation::copyFiles(list, fp(B)), list, fp(B));
        waitUndoCount(1);
        QCOMPARE(ExplorerUndo::undoText(B), u"&Desfazer Copiar"_s);
        QVERIFY(ExplorerUndo::undo(A, nullptr));   // the source folder is involved too
        QTRY_VERIFY_WITH_TIMEOUT(!exists(B + u"/c.txt"_s), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(inTrash(u"c.txt"_s), 10000);   // Lixeira, never a permanent deletion
        QCOMPARE(get(A + u"/c.txt"_s), QByteArray("copy"));
        QCOMPARE(get(B + u"/keep.txt"_s), QByteArray("dest"));
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerUndo::canRedo(B), 10000);
        QVERIFY(ExplorerUndo::redo(B, nullptr));
        QTRY_COMPARE_WITH_TIMEOUT(get(B + u"/c.txt"_s), QByteArray("copy"), 10000);
    }

    void newItemUndoGoesToTheLixeira() {
        if(!g_private) QSKIP("needs the private session of w31-run (own Lixeira)");
        const auto r = ExplorerRename::createEntry(ExplorerRename::CreateKind::Folder, fp(A));
        QVERIFY(r.ok());
        const QString made = QString::fromUtf8(r.path.localPath().get());
        // the entry of a creation is recorded at the end of the event-loop turn (renames of one turn are one entry); under a loaded
        // machine the previous slot's redo can still be finishing, so wait for the row instead of reading it in the same turn
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerUndo::undoText(A), u"&Desfazer Novo"_s, 10000);
        QVERIFY(ExplorerUndo::undo(A, nullptr));
        QTRY_VERIFY_WITH_TIMEOUT(!exists(made), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerUndo::canRedo(A), 10000);
        QVERIFY(ExplorerUndo::redo(A, nullptr));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(made).isDir(), 10000);
    }

    void trashIsUndoneByRestoringTheSameItems() {
        if(!g_private) QSKIP("needs the private session of w31-run (own Lixeira)");
        QVERIFY(put(A + u"/t.txt"_s, "trash me"));
        PCManFM::ExplorerFilePrompts::trashFiles(Fm::FilePathList{fp(A + u"/t.txt"_s)}, false, nullptr);
        waitUndoCount(1);
        QVERIFY(!exists(A + u"/t.txt"_s));
        QCOMPARE(ExplorerUndo::undoText(A), u"&Desfazer Excluir"_s);
        QVERIFY(ExplorerUndo::undo(A, nullptr));
        QTRY_COMPARE_WITH_TIMEOUT(get(A + u"/t.txt"_s), QByteArray("trash me"), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerUndo::canRedo(A), 10000);
        QVERIFY(ExplorerUndo::redo(A, nullptr));
        QTRY_VERIFY_WITH_TIMEOUT(!exists(A + u"/t.txt"_s), 10000);
    }

    void aChangedItemIsRefusedWithoutLossAndTheEntryDropped() {
        Messages m;
        QVERIFY(put(A + u"/a.txt"_s, "1"));
        ExplorerRename::commitRename(nullptr, fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"b.txt"_s);
        QVERIFY(QFile::rename(A + u"/b.txt"_s, A + u"/z.txt"_s));   // renamed elsewhere afterwards
        QVERIFY(!ExplorerUndo::undo(A, nullptr));
        QCOMPARE(m.seen.size(), 1);
        QVERIFY2(m.seen.first().startsWith(u"Item Não Encontrado | Não foi possível localizar este item"_s), qPrintable(m.seen.first()));
        QCOMPARE(get(A + u"/z.txt"_s), QByteArray("1"));
        QVERIFY(!exists(A + u"/a.txt"_s));
        QCOMPARE(ExplorerUndo::undoCount(), 0);
        QCOMPARE(ExplorerUndo::redoCount(), 0);
        // same name, other item (deleted and re-created): refused too
        QVERIFY(put(A + u"/p.txt"_s, "p"));
        ExplorerRename::commitRename(nullptr, fp(A + u"/p.txt"_s), false, u"p.txt"_s, u"q.txt"_s);
        QVERIFY(QFile::rename(A + u"/q.txt"_s, C + u"/aside.txt"_s));
        QVERIFY(put(A + u"/q.txt"_s, "impostor"));
        QVERIFY(!ExplorerUndo::undo(A, nullptr));
        QCOMPARE(get(A + u"/q.txt"_s), QByteArray("impostor"));
        QVERIFY(!exists(A + u"/p.txt"_s));
    }

    void nothingIsEverOverwritten() {
        Messages m;
        QVERIFY(put(A + u"/a.txt"_s, "original"));
        ExplorerRename::commitRename(nullptr, fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"b.txt"_s);
        QVERIFY(put(A + u"/a.txt"_s, "newcomer"));   // the old name is taken again
        QVERIFY(!ExplorerUndo::undo(A, nullptr));
        QCOMPARE(m.seen.size(), 1);
        QCOMPARE(get(A + u"/a.txt"_s), QByteArray("newcomer"));
        QCOMPARE(get(A + u"/b.txt"_s), QByteArray("original"));
        // a move back into an occupied place
        QVERIFY(put(A + u"/m.txt"_s, "moved"));
        const Fm::FilePathList list{fp(A + u"/m.txt"_s)};
        ExplorerUndo::watch(Fm::FileOperation::moveFiles(list, fp(B)), list, fp(B));
        waitUndoCount(1);
        QVERIFY(put(A + u"/m.txt"_s, "squatter"));
        QVERIFY(!ExplorerUndo::undo(B, nullptr));
        QCOMPARE(get(A + u"/m.txt"_s), QByteArray("squatter"));
        QCOMPARE(get(B + u"/m.txt"_s), QByteArray("moved"));
    }

    void aRefusedOrCancelledRenameRecordsNothing() {
        QVERIFY(put(A + u"/a.txt"_s, "1") && put(A + u"/b.txt"_s, "taken"));
        {
            DeclineBoxes boxes;
            ExplorerRename::commitRename(nullptr, fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"b.txt"_s);   // taken name, box declined
            QVERIFY(boxes.answered >= 1);
            ExplorerRename::commitRename(nullptr, fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"a.doc"_s);   // extension change declined
        }
        ExplorerRename::commitRename(nullptr, fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"a.txt"_s);       // unchanged = cancelled edit
        QCOMPARE(get(A + u"/a.txt"_s), QByteArray("1"));
        QCOMPARE(get(A + u"/b.txt"_s), QByteArray("taken"));
        QCOMPARE(ExplorerUndo::undoCount(), 0);
        QVERIFY(!ExplorerUndo::canUndo(A));
    }

    void moreMenuLeadsWithUndoAndRedoInTheFolderOnly() {
        QVERIFY(put(A + u"/a.txt"_s, "1"));
        QMenu menu;
        QVERIFY(ExplorerUndo::moreMenuRows(&menu, fp(A)).isEmpty());
        ExplorerRename::commitRename(nullptr, fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"b.txt"_s);
        QVERIFY(ExplorerUndo::moreMenuRows(&menu, fp(B)).isEmpty());
        auto rows = ExplorerUndo::moreMenuRows(&menu, fp(A));
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.at(0)->text(), u"Desfazer"_s);   // measured: plain text, no shortcut, then a divider
        QVERIFY(rows.at(1)->isSeparator());
        rows.at(0)->trigger();
        QVERIFY(exists(A + u"/a.txt"_s));
        rows = ExplorerUndo::moreMenuRows(&menu, fp(A));
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.at(0)->text(), u"Refazer"_s);
        rows.at(0)->trigger();
        QVERIFY(exists(A + u"/b.txt"_s));
    }

    void sendToCompressedFolderIsUndoneToTheLixeira() {
        if(!g_private) QSKIP("needs the private session of w31-run (own Lixeira)");
        if(QStandardPaths::findExecutable(u"zip"_s).isEmpty()) QSKIP("no zip program");
        QVERIFY(put(A + u"/z.txt"_s, "zip me"));
        QVERIFY(ExplorerZip::compress(nullptr, fp(A), infosOf({A + u"/z.txt"_s})));
        QTRY_VERIFY_WITH_TIMEOUT(exists(A + u"/z.zip"_s), 15000);
        waitUndoCount(1);
        QCOMPARE(ExplorerUndo::undoText(A), u"&Desfazer Novo"_s);
        QVERIFY(ExplorerUndo::undo(A, nullptr));
        QTRY_VERIFY_WITH_TIMEOUT(!exists(A + u"/z.zip"_s), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(inTrash(u"z.zip"_s), 10000);
        QCOMPARE(get(A + u"/z.txt"_s), QByteArray("zip me"));
    }

    // The real window: Ctrl+Z with the address box, the search box or the rename editor focused changes no file; in the list it undoes.
    void ctrlZInTheRealWindowActsOnlyFromTheList() {
        QVERIFY(put(A + u"/a.txt"_s, "1"));
        std::unique_ptr<PCManFM::MainWindow> w(new PCManFM::MainWindow(fp(A)));
        w->resize(1000, 640);
        w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        w->activateWindow();
        QTRY_VERIFY_WITH_TIMEOUT(w->currentPage()->folderView()->folderInfo(), 5000);
        ExplorerRename::commitRename(w.get(), fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"b.txt"_s);
        QCOMPARE(ExplorerUndo::undoCount(), 1);
        auto* view = w->currentPage()->folderView()->childView();
        QTRY_VERIFY_WITH_TIMEOUT(view->model() && view->model()->rowCount() == 1, 5000);
        const auto ctrl = [&](Qt::Key k) {
            QWidget* f = QApplication::focusWidget();
            QVERIFY(f);
            QTest::keyClick(f, k, Qt::ControlModifier);
            QTest::qWait(30);
        };
        // the command bar's "···" menu leads with "Desfazer" (filled when it opens)
        auto* more = w->findChild<QMenu*>(u"explorerMoreMenu"_s);
        QVERIFY(more);
        Q_EMIT more->aboutToShow();
        QVERIFY(!more->actions().isEmpty());
        QCOMPARE(more->actions().first()->text(), u"Desfazer"_s);
        QVERIFY(more->actions().at(1)->isSeparator());
        checkRowGlyph(more, more->actions().first(), u"undo"_s);
        // address box
        QVERIFY(QMetaObject::invokeMethod(w.get(), "focusPathEntry"));
        QTRY_VERIFY(qobject_cast<QLineEdit*>(QApplication::focusWidget()));
        ctrl(Qt::Key_Z); ctrl(Qt::Key_Y);
        QVERIFY2(exists(A + u"/b.txt"_s), "Ctrl+Z in the address box undid the rename");
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
        // search box
        auto* search = w->findChild<QLineEdit*>(u"explorerSearch"_s);
        QVERIFY(search);
        search->setFocus();
        QTRY_VERIFY(search->hasFocus());
        ctrl(Qt::Key_Z);
        QVERIFY2(exists(A + u"/b.txt"_s), "Ctrl+Z in the search box undid the rename");
        // rename editor of the item
        view->setFocus();
        QTRY_VERIFY(view->hasFocus());
        view->selectionModel()->setCurrentIndex(view->model()->index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        ExplorerRename::editWhenListed(w->currentPage()->folderView(), fp(A + u"/b.txt"_s));   // the item's inline editor (F2)
        QTRY_VERIFY_WITH_TIMEOUT(qobject_cast<QLineEdit*>(QApplication::focusWidget()) || qobject_cast<QTextEdit*>(QApplication::focusWidget()), 3000);
        ctrl(Qt::Key_Z);
        QVERIFY2(exists(A + u"/b.txt"_s), "Ctrl+Z in the rename editor undid the rename");
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
        QTRY_VERIFY(!qobject_cast<QLineEdit*>(QApplication::focusWidget()) && !qobject_cast<QTextEdit*>(QApplication::focusWidget()));
        QVERIFY(exists(A + u"/b.txt"_s));
        // the list
        view->setFocus();
        QTRY_VERIFY(view->hasFocus());
        QTest::keyClick(view, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY2(exists(A + u"/a.txt"_s), "Ctrl+Z in the list did not undo");
        QVERIFY(!exists(A + u"/b.txt"_s));
        Q_EMIT more->aboutToShow();   // now only "Refazer" leads the menu
        QCOMPARE(more->actions().first()->text(), u"Refazer"_s);
        checkRowGlyph(more, more->actions().first(), u"redo"_s);
        QTest::keyClick(view, Qt::Key_Y, Qt::ControlModifier);
        QTRY_VERIFY(exists(A + u"/b.txt"_s));
        w->close();
    }

    // UNDO_BENCH=1 only (run under taskset -c 0): process CPU of copying 1000 files with and without the recording, CPU of one recordRename,
    // and thread CPU from a right click on the background to the visible menu with an empty history and with an undo row.
    void benchRecordingCost() {
        if(qEnvironmentVariableIntValue("UNDO_BENCH") != 1) QSKIP("bench: UNDO_BENCH=1");
        QStringList src;
        for(int i = 0; i < 1000; ++i) { const QString p = A + u"/f%1.txt"_s.arg(i); QVERIFY(put(p, "x")); src << p; }
        Fm::FilePathList list;
        for(const QString& p : src) list.push_back(fp(p));
        QList<double> with, without;
        for(int rep = 0; rep < 6; ++rep) {
            const bool record = rep % 2 == 0;
            const QString dest = root_->path() + u"/copy%1"_s.arg(rep);
            QVERIFY(QDir().mkpath(dest));
            const double t0 = cpuMs(CLOCK_PROCESS_CPUTIME_ID);
            bool done = false;
            auto* op = Fm::FileOperation::copyFiles(list, fp(dest));
            QObject::connect(op, &Fm::FileOperation::finished, [&done] { done = true; });
            if(record) ExplorerUndo::watch(op, list, fp(dest));
            QTRY_VERIFY_WITH_TIMEOUT(done, 60000);
            QTest::qWait(50);
            (record ? with : without) << cpuMs(CLOCK_PROCESS_CPUTIME_ID) - t0;
        }
        const double t1 = cpuMs(CLOCK_THREAD_CPUTIME_ID);
        for(int i = 0; i < 1000; ++i) ExplorerUndo::recordRename(fp(src.at(i) + u".old"_s), fp(src.at(i)));
        ExplorerUndo::flushPendingForTests();
        const double perRename = (cpuMs(CLOCK_THREAD_CPUTIME_ID) - t1) / 1000.0;
        qInfo("BENCH copy 1000 files CPU ms: with recording %s (median %.1f), without %s (median %.1f); recordRename %.4f ms/item",
              qPrintable(QString::number(with[0]) + u","_s + QString::number(with[1]) + u","_s + QString::number(with[2])), median(with),
              qPrintable(QString::number(without[0]) + u","_s + QString::number(without[1]) + u","_s + QString::number(without[2])), median(without), perRename);
        // context menu
        ExplorerUndo::clear();
        std::unique_ptr<PCManFM::MainWindow> w(new PCManFM::MainWindow(fp(B)));
        w->resize(1000, 640); w->show();
        QVERIFY(QTest::qWaitForWindowExposed(w.get()));
        QTRY_VERIFY_WITH_TIMEOUT(w->currentPage()->folderView()->folderInfo(), 5000);
        auto* fv = w->currentPage()->folderView();
        auto* view = fv->childView();
        MenuTimer timer;
        qApp->installEventFilter(&timer);
        const auto open = [&]() -> double {
            view->clearSelection();
            const QPoint pos = view->viewport()->mapTo(fv, QPoint(view->viewport()->width() - 6, view->viewport()->height() - 6));
            QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, fv->mapToGlobal(pos));
            timer.shown = -1; timer.start = cpuMs(CLOCK_THREAD_CPUTIME_ID);
            QApplication::sendEvent(fv, &ev);
            QTest::qWait(20);
            return timer.shown;
        };
        open(); open();   // warm-up (lazy icons, styles)
        QList<double> empty, rows;
        QVERIFY(put(B + u"/r.txt"_s, "r"));
        for(int rep = 0; rep < 16; ++rep) {
            const bool withRow = rep % 2 == 1;
            ExplorerUndo::clear();
            if(withRow) { QVERIFY(QFile::rename(B + u"/r.txt"_s, B + u"/s.txt"_s)); ExplorerUndo::recordRename(fp(B + u"/r.txt"_s), fp(B + u"/s.txt"_s)); ExplorerUndo::flushPendingForTests(); QVERIFY(ExplorerUndo::canUndo(B)); }
            const double ms = open();
            QVERIFY(ms >= 0);
            (withRow ? rows : empty) << ms;
            if(withRow) QVERIFY(QFile::rename(B + u"/s.txt"_s, B + u"/r.txt"_s));
        }
        qApp->removeEventFilter(&timer);
        qInfo("BENCH background menu, thread CPU ms to Show: empty history median %.2f (min %.2f), with the undo row median %.2f (min %.2f)",
              median(empty), *std::min_element(empty.begin(), empty.end()), median(rows), *std::min_element(rows.begin(), rows.end()));
        w->close();
    }

    void oneHistoryForEveryWindowAndTextFieldsKeepTheirOwnUndo() {
        QVERIFY(put(A + u"/a.txt"_s, "1"));
        QWidget w1, w2;
        auto* edit = new QLineEdit(&w2);
        auto* other = new QWidget(&w2);
        other->setFocusPolicy(Qt::StrongFocus);
        auto* lay = new QVBoxLayout(&w2); lay->addWidget(edit); lay->addWidget(other);
        ExplorerUndo::installShortcuts(&w1, [this] { return fp(A); });
        ExplorerUndo::installShortcuts(&w2, [this] { return fp(A); });
        w1.show(); w2.show();
        ExplorerRename::commitRename(nullptr, fp(A + u"/a.txt"_s), false, u"a.txt"_s, u"b.txt"_s);   // done "in" window 1
        w2.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&w2));
        edit->setFocus();
        QTRY_VERIFY(edit->hasFocus());
        edit->setText(u"typed"_s);
        QTest::keyClick(edit, Qt::Key_Z, Qt::ControlModifier);   // the address/search box: text undo only
        QTest::keyClick(edit, Qt::Key_Y, Qt::ControlModifier);
        QVERIFY(exists(A + u"/b.txt"_s));
        QCOMPARE(ExplorerUndo::undoCount(), 1);
        other->setFocus();
        QTRY_VERIFY(other->hasFocus());
        QTest::keyClick(other, Qt::Key_Z, Qt::ControlModifier);   // window 2 undoes what window 1 did
        QVERIFY(exists(A + u"/a.txt"_s));
        QTest::keyClick(other, Qt::Key_Y, Qt::ControlModifier);
        QVERIFY(exists(A + u"/b.txt"_s));
    }
};

int main(int argc, char** argv) {
    const QByteArray home = qgetenv("HOME"), data = qgetenv("XDG_DATA_HOME");
    // the real Lixeira is never touched: trash slots run only in a private session (w31-run: HOME/XDG_DATA_HOME in scratch, own D-Bus)
    g_private = !home.isEmpty() && !data.isEmpty() && !home.startsWith("/home/pedro/.local") && home != QByteArray("/home/") + qgetenv("USER") &&
                qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS");
    QTemporaryDir cfg;
    if(!g_private) qputenv("HOME", cfg.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (cfg.path() + u"/.config"_s).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"undo-test"_s);
    Fm::FolderConfig::init((cfg.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    UndoTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_undo.moc"
