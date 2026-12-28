// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 13 (w13-del): EVERY way to delete or empty goes through the app's own box (pcmanfm/explorerfileprompts.*): "Não" is the default
// button, 400 ms input shield, Esc / X / Alt+F4 answer No, the option is read at every box. What this suite proves, with the libfm calls
// replaced by the operation hook (nothing real is touched) and with the real libfm where it matters:
//   * a file system with no Recycle Bin (simulated by the can-trash hook, and a real tmpfs): Delete does NOT reach libfm's trash job (which would ask
//     "delete them instead?" itself, no shield); the app's box asks to delete PERMANENTLY and only "Sim" runs the deletion;
//   * every entry point shows the app's box and none shows a libfm QMessageBox: Delete, Shift+Delete, the context menu of the views (file and folder,
//     modern and Windows 10 style, "Mover para a Lixeira" and "Excluir"), the menus inside the Recycle Bin (item and "Empty Trash");
//   * no source file outside the prompts module calls libfm's trashFiles / deleteFiles (the guard that keeps a new entry point from being born);
//   * the name and the original location in the box are sanitised against bidi / control characters.
#include "application.h"
#include "../common/ownbin.h"
#include "explorerfileprompts.h"
#include "explorermessagebox.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/proxyfoldermodel.h>

#include <QAbstractButton>
#include <QContextMenuEvent>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QThread>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <QtTest>
#include <gio/gio.h>
#include <functional>
#include <memory>

using namespace PCManFM;
using Prompts = ExplorerFilePrompts;
using Kind = Prompts::Kind;

namespace {

bool g_privateSession = false;   // the GVfs trash daemon of this session is the test's own (see tests/fileprompts)

Fm::FilePath fp(const QString& path) { return Fm::FilePath::fromLocalPath(path.toUtf8().constData()); }
bool writeFile(const QString& path, int bytes = 1914) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write(QByteArray(bytes, 'x'));
    return true;
}
ExplorerMessageBox* promptBox() { return qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget()); }
QString plain(QString s) { return s.remove(QLatin1Char('&')); }

// Runs `act` once, the first time the app's box is up, with the box; counts every libfm-style QMessageBox that shows up meanwhile.
int g_libfmBoxes = 0;
QString g_libfmBoxText;
class Watcher {
public:
    Watcher() {
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [] {
            for(QWidget* w : QApplication::topLevelWidgets())
                if(w->isVisible() && qobject_cast<QMessageBox*>(w)) { ++g_libfmBoxes; g_libfmBoxText = static_cast<QMessageBox*>(w)->text(); w->close(); }
        });
        timer_.start(5);
    }
private:
    QTimer timer_;
};

class Driver {
public:
    explicit Driver(std::function<void(ExplorerMessageBox*)> act) : act_(std::move(act)) {
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [this] {
            if(done_) return;
            if(ExplorerMessageBox* box = promptBox()) {
                done_ = true; seen_ = true;
                title_ = box->spec().title; text_ = box->spec().text; lines_ = box->spec().dataLines;
                act_(box);
                if(auto* still = promptBox(); still == box) { stuck_ = true; box->close(); }
            } else if(++ticks_ > 600) {
                done_ = true;
                if(QWidget* m = QApplication::activeModalWidget()) m->close();
            }
        });
        timer_.start(20);
    }
    bool seen() const { return seen_; }
    bool stuck() const { return stuck_; }
    QString title_, text_;
    QStringList lines_;
private:
    std::function<void(ExplorerMessageBox*)> act_;
    QTimer timer_;
    bool done_ = false, seen_ = false, stuck_ = false;
    int ticks_ = 0;
};
const auto kSim = [](ExplorerMessageBox* b) { QTest::qWait(450); b->button(QMessageBox::Yes)->click(); };
const auto kNao = [](ExplorerMessageBox* b) { b->button(QMessageBox::No)->click(); };

struct Heartbeat {
    QTimer timer; QElapsedTimer clock; qint64 last = 0, maxGap = 0; int beats = 0;
    Heartbeat() { QObject::connect(&timer, &QTimer::timeout, &timer, [this] { const qint64 now = clock.elapsed(); maxGap = qMax(maxGap, now - last); last = now; ++beats; }); }
    void start() { clock.start(); last = 0; maxGap = 0; beats = 0; timer.start(10); }
    void stop() { timer.stop(); maxGap = qMax(maxGap, clock.elapsed() - last); }
};

}  // namespace

class DelPathsTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    QList<QPair<Kind, QStringList>> ops_;
    std::unique_ptr<Watcher> watcher_;
    QTranslator ptTranslator_;

    static Application* app() { return static_cast<Application*>(qApp); }
    static Settings& settings() { return app()->settings(); }
    void resetHooks(bool canTrash) {
        ops_.clear();
        Prompts::setOperationHook([this](Kind k, const Fm::FilePathList& paths) {
            QStringList l;
            for(const auto& p : paths) l << QString::fromUtf8(p.toString().get());
            ops_.append({k, l});
        });
        Prompts::setCanTrashHook([canTrash](const Fm::FilePath&) { return canTrash; });
    }
    // useTrash, confirmTrash, confirmDelete
    static void policy(bool useTrash, bool confirmTrash, bool confirmDelete) {
        settings().setUseTrash(useTrash); settings().setConfirmTrash(confirmTrash); settings().setConfirmDelete(confirmDelete);
    }
    QString makeFixture(const QString& sub, const QStringList& files, const QStringList& dirs = {}) {
        const QString d = root_.filePath(sub);
        [&] { QVERIFY(QDir().mkpath(d)); }();
        for(const QString& f : files) [&] { QVERIFY(writeFile(d + QLatin1Char('/') + f)); }();
        for(const QString& n : dirs) {
            [&] { QVERIFY(QDir().mkpath(d + QLatin1Char('/') + n)); }();
            [&] { QVERIFY(writeFile(d + QLatin1Char('/') + n + QStringLiteral("/dentro.txt"))); }();
        }
        return d;
    }
    static QModelIndex childIndex(TabPage* page, const QString& name) {
        const auto* model = page->folderView()->model();
        for(int i = 0; i < model->rowCount(); ++i)
            if(model->index(i, 0).data().toString() == name) return model->index(i, 0);
        return {};
    }
    static void showWindow(MainWindow& w) {
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.activateWindow();
        auto* model = w.currentPage()->folderView()->model();
        for(int i = 0; i < 150 && model->rowCount() < 1; ++i) QTest::qWait(20);
    }
    // A real right click on the item `name` (or on the background): `inspect` runs in the popup's loop.
    static void rightClick(MainWindow& w, const QString& name, const std::function<void(QMenu*)>& inspect) {
        auto* page = w.currentPage();
        auto* fv = page->folderView();
        auto* cv = fv->childView();
        QPoint vp;
        if(!name.isEmpty()) {
            QTRY_VERIFY(childIndex(page, name).isValid());
            const auto idx = childIndex(page, name);
            cv->clearSelection();
            cv->setCurrentIndex(idx);
            vp = cv->visualRect(idx).center();
        } else {
            cv->clearSelection();
            vp = QPoint(cv->viewport()->width() - 6, cv->viewport()->height() - 6);
        }
        QTRY_VERIFY(fv->folderInfo());
        bool got = false;
        QTimer poll; poll.setInterval(10);
        QObject::connect(&poll, &QTimer::timeout, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m || !m->isVisible()) return;
            poll.stop(); got = true;
            inspect(m);
            if(m->isVisible()) m->close();
        });
        QTimer guard; guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, [&] { if(auto* m = QApplication::activePopupWidget()) m->close(); });
        guard.start(8000);
        poll.start();
        const QPoint pos = cv->viewport()->mapTo(fv, vp);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, fv->mapToGlobal(pos));
        QApplication::sendEvent(fv, &ev);
        QVERIFY2(got, "no popup menu appeared on right click");
    }
    // Presses the delete command of a file menu the way the user does: the Windows 10 menu row, or the button of the Windows 11 action bar.
    static bool pressDelete(QMenu* m) {
        auto* fm = qobject_cast<Fm::FileMenu*>(m);
        if(!fm || !fm->deleteAction()) return false;
        if(auto* b = m->findChild<QAbstractButton*>(QStringLiteral("menuDelete"))) { b->click(); return true; }
        for(QAction* a : m->actions()) if(a == fm->deleteAction()) { a->trigger(); return true; }
        return false;
    }
    // libfm's "Empty Trash" entry of the folder menu of the Recycle Bin (the Windows 10 layout moves it); the app relabels it "Esvaziar Lixeira".
    static QAction* emptyEntry(QMenu* m) {
        for(QAction* a : m->actions()) if(!a->isSeparator() && !a->menu() && a->property("explorerEmptyIntercepted").toBool()) return a;
        return nullptr;
    }
    // What the delete command does in a window showing `dir`, selection = the item `name`, through the context menu.
    struct Outcome { bool seen = false; QString title, text; QStringList lines; QList<QPair<Kind, QStringList>> ops; };
    Outcome viaContextMenu(const QString& dir, const QString& name, bool classic, std::function<void(ExplorerMessageBox*)> answer, bool expectBox = true) {
        settings().setClassicContextMenu(classic);
        MainWindow w(fp(dir));
        showWindow(w);
        ops_.clear();
        g_libfmBoxes = 0;
        Driver d(answer);
        bool pressed = false;
        rightClick(w, name, [&](QMenu* m) { pressed = pressDelete(m); });
        [&] { QVERIFY2(pressed, "the menu has no delete command"); }();
        if(expectBox) { for(int i = 0; i < 200 && !d.seen(); ++i) QTest::qWait(20); } else QTest::qWait(500);
        QTest::qWait(150);
        Outcome o; o.seen = d.seen(); o.title = d.title_; o.text = d.text_; o.lines = d.lines_; o.ops = ops_;
        return o;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY2(ptTranslator_.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)), "pcmanfm-qt_pt_BR.qm not built");
        QVERIFY(QCoreApplication::installTranslator(&ptTranslator_));
        QVERIFY(root_.isValid());
        watcher_ = std::make_unique<Watcher>();
    }
    void init() { resetHooks(true); g_libfmBoxes = 0; g_libfmBoxText.clear(); settings().setConfirmDeleteYesDefault(false); policy(true, false, true); settings().setClassicContextMenu(false); }
    void cleanup() {
        Prompts::setOperationHook({}); Prompts::setCanTrashHook({});
        if(QWidget* m = QApplication::activeModalWidget()) m->close();
        QCOMPARE(g_libfmBoxes, 0);            // no test of this file may have shown a libfm box, whatever else it checked
    }

    // ---- (A2) a file system with no Recycle Bin ------------------------------------------------------------------------------------------
    void trashSupportReadsGioOfTheItemItselfAndDoesNotFollowLinks() {
        const QString dir = makeFixture(QStringLiteral("support"), {QStringLiteral("a.txt")});
        Prompts::setCanTrashHook({});
        QCOMPARE(Prompts::trashSupport({}), Prompts::TrashSupport::Yes);
        QCOMPARE(Prompts::trashSupport({fp(dir + QStringLiteral("/nao-existe"))}), Prompts::TrashSupport::Unknown);   // unreadable: libfm reports it
        const QString shm = QStringLiteral("/dev/shm");
        const bool haveShm = QFileInfo(shm).isDir() && QFileInfo(shm).isWritable();
        if(Prompts::trashSupport({fp(dir + QStringLiteral("/a.txt"))}) != Prompts::TrashSupport::Yes) QSKIP("the test directory is itself on a file system with no Lixeira");
        if(!haveShm) QSKIP("no writable /dev/shm (tmpfs) to stand for a file system with no Lixeira");
        QTemporaryDir tmpfs(shm + QStringLiteral("/w13d-support-XXXXXX"));
        QVERIFY(tmpfs.isValid());
        const QString on = tmpfs.filePath(QStringLiteral("b.txt"));
        QVERIFY(writeFile(on));
        if(Prompts::trashSupport({fp(on)}) != Prompts::TrashSupport::No) QSKIP("/dev/shm can hold a Lixeira in this session");
        // a link is judged as the link it is: a link in the good place pointing into the tmpfs is trashable, and a link in the tmpfs is not
        QVERIFY(QFile::link(on, dir + QStringLiteral("/to-tmpfs")));
        QVERIFY(QFile::link(dir + QStringLiteral("/a.txt"), tmpfs.filePath(QStringLiteral("to-home"))));
        QCOMPARE(Prompts::trashSupport({fp(dir + QStringLiteral("/to-tmpfs"))}), Prompts::TrashSupport::Yes);
        QCOMPARE(Prompts::trashSupport({fp(tmpfs.filePath(QStringLiteral("to-home")))}), Prompts::TrashSupport::No);
        // one item that cannot is enough
        QCOMPARE(Prompts::trashSupport({fp(dir + QStringLiteral("/a.txt")), fp(on)}), Prompts::TrashSupport::No);
        QCOMPARE(Prompts::trashSupport({fp(dir + QStringLiteral("/a.txt")), fp(dir + QStringLiteral("/to-tmpfs"))}), Prompts::TrashSupport::Yes);
    }

    void deleteOnAFileSystemWithoutTrashAsksToDeletePermanentlyAndNeverTrashes() {
        const QString dir = makeFixture(QStringLiteral("notrash"), {QStringLiteral("a.txt")});
        resetHooks(false);                       // the can-trash hook: no Recycle Bin here
        MainWindow w(fp(dir));
        showWindow(w);
        w.currentPage()->selectAll();
        QTest::qWait(450);
        const auto press = [&](Qt::KeyboardModifiers m, std::function<void(ExplorerMessageBox*)> act, QString* title = nullptr, QString* text = nullptr) {
            ops_.clear();
            w.activateWindow();
            for(int i = 0; i < 100 && !w.isActiveWindow(); ++i) QTest::qWait(20);
            Driver d(std::move(act));
            QTest::keyClick(&w, Qt::Key_Delete, m);
            QTest::qWait(200);
            if(title) *title = d.title_;
            if(text) *text = d.text_;
            return d.seen();
        };
        // Each policy of the settings: the question is asked whatever they say (the user asked for the Recycle Bin, not for this)
        for(const bool confirmTrash : {false, true}) for(const bool confirmDelete : {false, true}) {
            policy(true, confirmTrash, confirmDelete);
            QString title, text;
            QVERIFY2(press(Qt::NoModifier, kNao, &title, &text), "no box: Delete went to libfm");
            QVERIFY(ops_.isEmpty());
            QCOMPARE(title, QStringLiteral("Excluir Arquivo"));
            QCOMPARE(text, QStringLiteral("Tem certeza de que deseja excluir este arquivo permanentemente?"));
            QVERIFY2(press(Qt::NoModifier, kSim), "no box");
            QCOMPARE(ops_.size(), 1);
            QCOMPARE(ops_[0].first, Kind::DeletePermanently);      // never MoveToTrash
            QVERIFY(ops_[0].second.value(0).endsWith(QStringLiteral("/a.txt")));
        }
        policy(true, false, true);
        // No is the default: Enter after the shield, Esc, the X and Alt+F4 delete nothing
        QVERIFY(press(Qt::NoModifier, [](ExplorerMessageBox* b) { QTest::qWait(450); QTest::keyClick(b->focusWidget() ? b->focusWidget() : b, Qt::Key_Return); })); QVERIFY(ops_.isEmpty());
        QVERIFY(press(Qt::NoModifier, [](ExplorerMessageBox* b) { QTest::keyClick(b->focusWidget() ? b->focusWidget() : b, Qt::Key_Escape); })); QVERIFY(ops_.isEmpty());
        QVERIFY(press(Qt::NoModifier, [](ExplorerMessageBox* b) { QVERIFY(b->windowHandle()); b->windowHandle()->close(); })); QVERIFY(ops_.isEmpty());
        // an Enter inside the 400 ms shield does nothing, even when the user chose Yes as the default
        settings().setConfirmDeleteYesDefault(true);
        QVERIFY(press(Qt::NoModifier, [](ExplorerMessageBox* b) { QTest::keyClick(b->focusWidget() ? b->focusWidget() : b, Qt::Key_Return); QTest::qWait(60); QVERIFY(promptBox() == b); b->button(QMessageBox::No)->click(); }));
        QVERIFY(ops_.isEmpty());
        settings().setConfirmDeleteYesDefault(false);
        // Shift+Delete is the permanent deletion anyway: the same box, the same single deletion
        QVERIFY(press(Qt::ShiftModifier, kSim));
        QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::DeletePermanently);
    }

    void oneItemThatCannotGoToTheTrashTurnsTheWholeSelectionIntoOneQuestion() {
        const QString dir = makeFixture(QStringLiteral("mixed"), {QStringLiteral("a.txt"), QStringLiteral("b.txt"), QStringLiteral("c.txt")});
        ops_.clear();
        Prompts::setOperationHook([this](Kind k, const Fm::FilePathList& paths) { QStringList l; for(const auto& p : paths) l << QString::fromUtf8(p.toString().get()); ops_.append({k, l}); });
        Prompts::setCanTrashHook([](const Fm::FilePath& p) { return !QString::fromUtf8(p.toString().get()).endsWith(QStringLiteral("/b.txt")); });
        Fm::FilePathList paths{fp(dir + QStringLiteral("/a.txt")), fp(dir + QStringLiteral("/b.txt")), fp(dir + QStringLiteral("/c.txt"))};
        QWidget owner; owner.show(); QVERIFY(QTest::qWaitForWindowExposed(&owner));
        Driver no(kNao);
        Prompts::trashFiles(paths, false, &owner);
        QVERIFY(no.seen()); QVERIFY(ops_.isEmpty());
        QCOMPARE(no.title_, QStringLiteral("Excluir Vários Arquivos"));
        QCOMPARE(no.text_, QStringLiteral("Tem certeza de que deseja excluir permanentemente estes 3 itens?"));   // all three, said out loud
        Driver yes(kSim);
        Prompts::trashFiles(paths, false, &owner);
        QVERIFY(yes.seen());
        QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::DeletePermanently); QCOMPARE(ops_[0].second.size(), 3);
    }

    void aRealTmpfsFolderGoesThroughTheAppBoxAndLibfmNeverAsks() {
        const QString shm = QStringLiteral("/dev/shm");
        if(!QFileInfo(shm).isDir() || !QFileInfo(shm).isWritable()) QSKIP("no writable /dev/shm (tmpfs)");
        QTemporaryDir tmpfs(shm + QStringLiteral("/w13d-real-XXXXXX"));
        QVERIFY(tmpfs.isValid());
        const QString f = tmpfs.filePath(QStringLiteral("some.txt"));
        QVERIFY(writeFile(f));
        Prompts::setCanTrashHook({});             // the real GIO answer, and the real libfm (no operation hook)
        Prompts::setOperationHook({});
        if(Prompts::trashSupport({fp(f)}) != Prompts::TrashSupport::No) QSKIP("/dev/shm can hold a Lixeira in this session");
        MainWindow w(fp(tmpfs.path()));
        showWindow(w);
        w.currentPage()->selectAll();
        QTest::qWait(450);
        policy(true, false, true);
        w.activateWindow(); QTRY_VERIFY(w.isActiveWindow());
        // No first: the file stays and no box of libfm shows up
        { Driver d(kNao); QTest::keyClick(&w, Qt::Key_Delete); QTest::qWait(300); QVERIFY2(d.seen(), "no app box"); }
        QVERIFY(QFileInfo::exists(f));
        QCOMPARE(g_libfmBoxes, 0);
        w.activateWindow(); QTRY_VERIFY(w.isActiveWindow());
        { Driver d(kSim); QTest::keyClick(&w, Qt::Key_Delete); QTRY_VERIFY_WITH_TIMEOUT(d.seen(), 3000); }
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(f), 8000);
        QCOMPARE(g_libfmBoxes, 0);
    }

    // (N4) Unknown ("could not be verified": a hung mount, a failed query) is NOT the trash route: libfm would ask by itself, in English, with Yes
    // as the default and no shield. The app's box asks (No default, shield on), and only a Yes reaches libfm -- as a deletion.
    void unknownTrashSupportAsksWithTheAppBoxAndNeverReachesLibfmWithoutSim() {
        const QString dir = makeFixture(QStringLiteral("unknown"), {});
        Fm::FilePathList gone{fp(dir + QStringLiteral("/nao-existe.txt"))};
        Prompts::setCanTrashHook({});                   // the real GIO answer
        QCOMPARE(Prompts::trashSupport(gone, 1200), Prompts::TrashSupport::Unknown);
        for(const bool prompt : {false, true}) {
            ops_.clear();
            { Driver d(kNao); QVERIFY(!Prompts::trashFiles(gone, prompt)); QVERIFY2(d.seen(), "no app box for an item whose Lixeira could not be verified");
              QVERIFY2(d.text_.startsWith(QStringLiteral("Não foi possível verificar se")), qPrintable(d.text_));
              QVERIFY(d.text_.contains(QStringLiteral("Lixeira")) && d.text_.contains(QStringLiteral("permanentemente"))); }
            QVERIFY2(ops_.isEmpty(), "libfm was called without a Sim");
            { Driver d(kSim); Prompts::trashFiles(gone, prompt); QVERIFY(d.seen()); }
            QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::DeletePermanently);
        }
        QCOMPARE(g_libfmBoxes, 0);
    }

    // (N5 / M5) a hung mount never freezes the window: the wait for the properties / the can-trash answer is a nested event loop (heartbeat keeps
    // beating) and ends in 150 ms; then the app's box opens at once. The probe hook makes every worker sleep 5 s, like a dead NFS / SMB mount.
    void aHungMountNeverFreezesTheWindowAndTheDeleteKeyFallsToTheAppBox() {
        const QString dir = makeFixture(QStringLiteral("hung"), {QStringLiteral("a.txt")});
        Prompts::setCanTrashHook({});                   // the real worker, not the hook
        Prompts::setProbeHook([] { QThread::msleep(5000); });
        auto restore = qScopeGuard([] { Prompts::setProbeHook({}); });
        MainWindow w(fp(dir));
        showWindow(w);
        w.currentPage()->selectAll();
        QTest::qWait(450);
        policy(true, false, true);                      // Delete -> Recycle Bin with no confirmation: the default of the app
        w.activateWindow(); QTRY_VERIFY(w.isActiveWindow());
        ops_.clear();
        Heartbeat hb; QElapsedTimer t;
        { Driver d(kNao); hb.start(); t.start(); QTest::keyClick(&w, Qt::Key_Delete);
          QTRY_VERIFY_WITH_TIMEOUT(d.seen(), 3000); const qint64 toBox = t.elapsed(); hb.stop();
          QVERIFY2(toBox < 1000, qPrintable(QStringLiteral("the box took %1 ms").arg(toBox)));
          QVERIFY2(hb.maxGap < 500, qPrintable(QStringLiteral("the event loop stood still for %1 ms").arg(hb.maxGap)));
          QVERIFY2(hb.beats >= 5, qPrintable(QString::number(hb.beats)));
          QVERIFY2(d.text_.startsWith(QStringLiteral("Não foi possível verificar se")), qPrintable(d.text_)); }
        QTest::qWait(300);
        QVERIFY2(ops_.isEmpty(), "libfm was called without a Sim"); QVERIFY(QFileInfo::exists(dir + QStringLiteral("/a.txt")));
        QCOMPARE(g_libfmBoxes, 0);
        w.activateWindow(); QTRY_VERIFY(w.isActiveWindow());
        { Driver d(kSim); QTest::keyClick(&w, Qt::Key_Delete); QTRY_VERIFY_WITH_TIMEOUT(d.seen(), 3000); }
        QTRY_COMPARE_WITH_TIMEOUT(ops_.size(), 1, 3000); QCOMPARE(ops_[0].first, Kind::DeletePermanently);
        QCOMPARE(g_libfmBoxes, 0);
    }
    void theBoxOfAPermanentDeletionAndOfEmptyingOpensWithoutWaitingForAHungMount() {
        const QString dir = makeFixture(QStringLiteral("hung2"), {QStringLiteral("b.txt")});
        Prompts::setProbeHook([] { QThread::msleep(5000); });
        auto restore = qScopeGuard([] { Prompts::setProbeHook({}); });
        const Fm::FilePath file = fp(dir + QStringLiteral("/b.txt"));
        ops_.clear();
        Heartbeat hb; QElapsedTimer t;
        { Driver d(kNao); hb.start(); t.start(); Prompts::deleteFiles({file}, true); hb.stop();
          QVERIFY(d.seen()); QVERIFY2(t.elapsed() < 1000, qPrintable(QString::number(t.elapsed()))); QVERIFY2(hb.maxGap < 500, qPrintable(QString::number(hb.maxGap)));
          QCOMPARE(d.title_, QStringLiteral("Excluir Arquivo"));
          QCOMPARE(d.lines_.value(0), QStringLiteral("b.txt")); }                     // the properties did not arrive: the item is named by its path
        QVERIFY(ops_.isEmpty());
        { Driver d(kNao); hb.start(); t.start(); Prompts::emptyTrash(Fm::FilePath::fromUri("trash:///")); hb.stop();
          QVERIFY(d.seen()); QVERIFY2(t.elapsed() < 1000, qPrintable(QString::number(t.elapsed()))); QVERIFY2(hb.maxGap < 500, qPrintable(QString::number(hb.maxGap))); }
        QVERIFY(ops_.isEmpty());
        QCOMPARE(g_libfmBoxes, 0);
    }

    // ---- (M1) the context menu of the views --------------------------------------------------------------------------------------------
    void theContextMenuOfAFileAsksWithTheAppBoxInBothMenuStyles() {
        const QString dir = makeFixture(QStringLiteral("ctx-file"), {QStringLiteral("a.txt")});
        for(const bool classic : {false, true}) {
            // "Mover para a Lixeira" with the confirmation on: the app's Windows box, No = nothing, Yes = the Recycle Bin
            policy(true, true, true);
            Outcome o = viaContextMenu(dir, QStringLiteral("a.txt"), classic, kNao);
            QVERIFY2(o.seen, "the context menu did not open the app's box"); QVERIFY(o.ops.isEmpty());
            QCOMPARE(o.title, QStringLiteral("Excluir Arquivo"));
            QCOMPARE(o.text, QStringLiteral("Tem certeza de que deseja mover este arquivo para a Lixeira?"));
            QVERIFY2(o.lines.value(0) == QStringLiteral("a.txt"), qPrintable(o.lines.join(QLatin1Char('|'))));
            o = viaContextMenu(dir, QStringLiteral("a.txt"), classic, kSim);
            QVERIFY(o.seen); QCOMPARE(o.ops.size(), 1); QCOMPARE(o.ops[0].first, Kind::MoveToTrash);
            // the confirmation off (the default): the Recycle Bin at once, like the Delete key
            policy(true, false, true);
            o = viaContextMenu(dir, QStringLiteral("a.txt"), classic, kNao, false);
            QVERIFY(!o.seen); QCOMPARE(o.ops.size(), 1); QCOMPARE(o.ops[0].first, Kind::MoveToTrash);
            // "Excluir" (no Recycle Bin in the settings): the permanent box
            policy(false, false, true);
            o = viaContextMenu(dir, QStringLiteral("a.txt"), classic, kNao);
            QVERIFY(o.seen); QVERIFY(o.ops.isEmpty());
            QCOMPARE(o.text, QStringLiteral("Tem certeza de que deseja excluir este arquivo permanentemente?"));
            o = viaContextMenu(dir, QStringLiteral("a.txt"), classic, kSim);
            QVERIFY(o.seen); QCOMPARE(o.ops.size(), 1); QCOMPARE(o.ops[0].first, Kind::DeletePermanently);
            // ... and the user's "no confirmation for deletions" is honoured, as for the Delete key
            policy(false, false, false);
            o = viaContextMenu(dir, QStringLiteral("a.txt"), classic, kNao, false);
            QVERIFY(!o.seen); QCOMPARE(o.ops.size(), 1); QCOMPARE(o.ops[0].first, Kind::DeletePermanently);
            // a file system with no Recycle Bin: "Mover para a Lixeira" turns into the permanent question whatever the settings say
            resetHooks(false);
            policy(true, false, false);
            o = viaContextMenu(dir, QStringLiteral("a.txt"), classic, kNao);
            QVERIFY2(o.seen, "libfm would have been called with an item that has no Lixeira"); QVERIFY(o.ops.isEmpty());
            QCOMPARE(o.text, QStringLiteral("Tem certeza de que deseja excluir este arquivo permanentemente?"));
            o = viaContextMenu(dir, QStringLiteral("a.txt"), classic, kSim);
            QCOMPARE(o.ops.size(), 1); QCOMPARE(o.ops[0].first, Kind::DeletePermanently);
            resetHooks(true);
        }
    }

    void theContextMenuOfAFolderAsksWithTheFolderBox() {
        const QString dir = makeFixture(QStringLiteral("ctx-folder"), {}, {QStringLiteral("pasta")});
        for(const bool classic : {false, true}) {
            policy(true, true, true);
            Outcome o = viaContextMenu(dir, QStringLiteral("pasta"), classic, kNao);
            QVERIFY(o.seen); QVERIFY(o.ops.isEmpty());
            QCOMPARE(o.title, QStringLiteral("Excluir Pasta"));
            QCOMPARE(o.text, QStringLiteral("Tem certeza de que deseja mover esta pasta para a Lixeira?"));
            o = viaContextMenu(dir, QStringLiteral("pasta"), classic, kSim);
            QCOMPARE(o.ops.size(), 1); QCOMPARE(o.ops[0].first, Kind::MoveToTrash);
            resetHooks(false);
            policy(true, false, true);
            o = viaContextMenu(dir, QStringLiteral("pasta"), classic, kNao);
            QVERIFY2(o.seen, "a folder with no Lixeira reached libfm"); QVERIFY(o.ops.isEmpty());
            QCOMPARE(o.text, QStringLiteral("Tem certeza de que deseja excluir a pasta permanentemente?"));
            resetHooks(true);
        }
    }

    // ---- the Recycle Bin itself: the menu of an item and "Empty Trash" -------------------------------------------------------------------------
    void insideTheLixeiraTheMenusAskWithTheAppBox() {
        if(!g_privateSession) QSKIP("not an isolated session (private HOME / XDG_DATA_HOME / dbus): the real Recycle Bin is not touched");
        if(!foreignBinItems().isEmpty()) QSKIP("trash:/// lists items of this machine's volumes: emptying it would delete them");
        const QString dir = makeFixture(QStringLiteral("to-trash"), {QStringLiteral("na-lixeira.txt")});
        GError* err = nullptr;
        GFile* g = g_file_new_for_path((dir + QStringLiteral("/na-lixeira.txt")).toUtf8().constData());
        const bool trashed = g_file_trash(g, nullptr, &err);
        if(err) g_error_free(err);
        g_object_unref(g);
        if(!trashed) QSKIP("this session cannot trash a file (no home trash on this file system)");
        MainWindow w(Fm::FilePath::fromUri("trash:///"));
        showWindow(w);
        if(w.currentPage()->folderView()->model()->rowCount() < 1) QSKIP("trash:/// is not served in this session (GVfs missing)");
        const QString name = QStringLiteral("na-lixeira.txt");      // by name: the bin of this session may hold what earlier tests of the same shard left
        QTRY_VERIFY_WITH_TIMEOUT(childIndex(w.currentPage(), name).isValid(), 5000);
        policy(true, false, true);
        for(const bool classic : {false, true}) {
            settings().setClassicContextMenu(classic);
            // an item of the Recycle Bin: "Excluir" is a permanent deletion, asked by the app's box
            ops_.clear(); g_libfmBoxes = 0;
            { Driver d(kNao); bool pressed = false;
              rightClick(w, name, [&](QMenu* m) { pressed = pressDelete(m); });
              QVERIFY(pressed); QTRY_VERIFY_WITH_TIMEOUT(d.seen(), 4000);
              QCOMPARE(d.text_, QStringLiteral("Tem certeza de que deseja excluir este arquivo permanentemente?"));
              QVERIFY(ops_.isEmpty()); }
            { Driver d(kSim); bool pressed = false;
              rightClick(w, name, [&](QMenu* m) { pressed = pressDelete(m); });
              QVERIFY(pressed); QTRY_VERIFY_WITH_TIMEOUT(d.seen(), 4000);
              QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::DeletePermanently); }
            // the background of the Recycle Bin: libfm's "Empty Trash" entry opens the app's "Esvaziar" box
            ops_.clear();
            { Driver d(kNao); bool found = false;
              rightClick(w, QString(), [&](QMenu* m) {
                  QAction* first = emptyEntry(m);
                  if(first && !first->isSeparator() && !first->menu()) { found = true; first->trigger(); }
              });
              QVERIFY2(found, "the folder menu of the Lixeira has no empty command"); QTRY_VERIFY_WITH_TIMEOUT(d.seen(), 4000);
              QVERIFY(d.text_.contains(QStringLiteral("Lixeira")) || d.text_.contains(QStringLiteral("excluir")));
              QVERIFY(ops_.isEmpty()); }
            { Driver d(kSim);
              rightClick(w, QString(), [&](QMenu* m) { if(QAction* first = emptyEntry(m)) first->trigger(); });
              QTRY_VERIFY_WITH_TIMEOUT(d.seen(), 4000);
              QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::EmptyTrash); }
            QCOMPARE(g_libfmBoxes, 0);
        }
        // leave the (private) bin empty: the tests of the same shard share it (tst_fileprompts counts its items)
        Prompts::setOperationHook({});
        {
            Driver d(kSim);
            Prompts::emptyTrash(Fm::FilePath::fromUri("trash:///"));
        }
        QTRY_COMPARE_WITH_TIMEOUT(Prompts::trashItemCount(Fm::FilePath::fromUri("trash:///"), nullptr), 0, 10000);
    }

    // ---- (N1) the first entry of the folder menu of the Recycle Bin is \"Empty Trash\" ONLY when libfm made it: otherwise it is \"Select All\" ----------------
    // libfm adds \"Empty Trash\" only when the folder is not empty at the moment the menu is built: with the bin empty, or still loading, the first
    // action is \"Select All\" and must keep selecting (it used to be rewired to emptyTrash).
    void theSelectAllEntryOfTheLixeiraMenuIsNeverRewiredToEmptyTrash() {
        if(!g_privateSession) QSKIP("not an isolated session (private HOME / XDG_DATA_HOME / dbus): the real Recycle Bin is not touched");
        if(!foreignBinItems().isEmpty()) QSKIP("trash:/// lists items of this machine's volumes: emptying it would delete them");
        const Fm::FilePath bin = Fm::FilePath::fromUri("trash:///");
        auto emptyForReal = [&] {
            Prompts::setOperationHook({});
            if(Prompts::trashItemCount(bin, nullptr) > 0) { Driver d(kSim); Prompts::emptyTrash(bin); }
            QTRY_COMPARE_WITH_TIMEOUT(Prompts::trashItemCount(bin, nullptr), 0, 10000);
            resetHooks(true);
        };
        emptyForReal();
        bool wiredEmpty = false;
        // (1) the bin is empty and loaded: right click on the background
        {
            MainWindow w(bin);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            w.activateWindow();
            QTest::qWait(600);
            if(!w.currentPage()->folderView()->folderInfo()) QSKIP("trash:/// is not served in this session (GVfs missing)");
            ops_.clear();
            Driver d(kNao);
            bool inspected = false, wired = false;
            rightClick(w, QString(), [&](QMenu* m) {
                auto* fm = qobject_cast<Fm::FolderMenu*>(m);
                if(!fm || !fm->selectAllAction()) return;
                inspected = true;
                wired = fm->selectAllAction()->property("explorerEmptyIntercepted").toBool();
                fm->selectAllAction()->trigger();
            });
            QVERIFY2(inspected, "the folder menu of the Lixeira has no Select All");
            QTest::qWait(400);
            wiredEmpty = wired;
            QVERIFY2(!d.seen(), "\"Selecionar tudo\" opened a question"); QVERIFY(ops_.isEmpty());
        }
        // (2) the menu is built while the folder is still loading (libfm sees an empty folder) but the bin has items
        const QString dir = makeFixture(QStringLiteral("selall"), {QStringLiteral("sel-um.txt"), QStringLiteral("sel-dois.txt")});
        for(const char* n : {"sel-um.txt", "sel-dois.txt"}) {
            GFile* g = g_file_new_for_path((dir + QLatin1Char('/') + QLatin1String(n)).toUtf8().constData());
            GError* err = nullptr;
            const bool ok = g_file_trash(g, nullptr, &err);
            if(err) g_error_free(err);
            g_object_unref(g);
            if(!ok) QSKIP("this session cannot trash a file (no home trash on this file system)");
        }
        {
            MainWindow w(bin);
            Fm::FolderView* fv = w.currentPage()->folderView();
            auto* menu = new Fm::FolderMenu(fv, &w);     // built before the event loop ran: the folder has not been listed yet
            if(!menu->selectAllAction() || menu->actions().value(0) != menu->selectAllAction()) QSKIP("the folder was already listed (no loading window to test)");
            Prompts::interceptFolderMenu(menu, bin, &w);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            auto* model = fv->model();
            QTRY_VERIFY_WITH_TIMEOUT(model->rowCount() >= 2, 8000);
            ops_.clear();
            Driver d(kNao);
            menu->selectAllAction()->trigger();
            QTRY_COMPARE_WITH_TIMEOUT(fv->childView()->selectionModel()->selectedIndexes().size() >= 2, true, 3000);
            QTest::qWait(400);
            QVERIFY2(!d.seen(), "\"Selecionar tudo\" opened the Esvaziar question"); QVERIFY(ops_.isEmpty());
            delete menu;
        }
        // (3) the bin has items when the menu is built: libfm's Empty Trash is in the list (not Select All) and asks with the app's box
        {
            MainWindow w(bin);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            w.activateWindow();
            QTRY_VERIFY_WITH_TIMEOUT(w.currentPage()->folderView()->model()->rowCount() >= 2, 8000);
            ops_.clear();
            Driver d(kNao);
            bool found = false;
            rightClick(w, QString(), [&](QMenu* m) {
                auto* fm = qobject_cast<Fm::FolderMenu*>(m);
                // the Windows 11 list puts View / Sort by first and "Esvaziar Lixeira" after them (as the reference does): find the entry, never Select All
                QAction* first = nullptr;
                if(fm) for(QAction* a : m->actions()) if(!a->isSeparator() && a != fm->selectAllAction() && a->property("explorerEmptyIntercepted").toBool()) { first = a; break; }
                if(!fm || !first) return;
                found = true;
                first->trigger();
            });
            QVERIFY2(found, "the Empty Trash entry of a Lixeira with items was not taken over");
            QTRY_VERIFY_WITH_TIMEOUT(d.seen(), 4000);
            QVERIFY(ops_.isEmpty());
        }
        emptyForReal();
        QVERIFY2(!wiredEmpty, "\"Selecionar tudo\" of an empty Lixeira was rewired to Empty Trash");
    }

    // ---- the guard: libfm's delete / trash are called from ONE place -----------------------------------------------------------------------
    void onlyThePromptsModuleCallsLibfmToTrashOrDelete() {
        QDir src(QStringLiteral(SOURCE_PCMANFM_DIR));
        QVERIFY(src.exists());
        const QRegularExpression direct(QStringLiteral("FileOperation::(trashFiles|deleteFiles)\\s*\\("));
        const QRegularExpression viaCtor(QStringLiteral("new\\s+(Fm::)?FileOperation\\s*\\(\\s*(Fm::)?FileOperation::(Trash|Delete)\\b"));
        QStringList offenders;
        int scanned = 0;
        for(const QFileInfo& fi : src.entryInfoList({QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files)) {
            if(fi.fileName().startsWith(QStringLiteral("explorerfileprompts."))) continue;
            QFile f(fi.filePath()); QVERIFY(f.open(QIODevice::ReadOnly));
            const QString text = QString::fromUtf8(f.readAll());
            ++scanned;
            QString noComments = text;
            noComments.remove(QRegularExpression(QStringLiteral("//[^\n]*")));
            if(direct.match(noComments).hasMatch() || viaCtor.match(noComments).hasMatch()) offenders << fi.fileName();
        }
        QVERIFY(scanned > 100);
        QVERIFY2(offenders.isEmpty(), qPrintable(QStringLiteral("libfm trash/delete called outside explorerfileprompts.cpp: ") + offenders.join(QLatin1Char(' '))));
    }

    // ---- (M4) names and paths in the box -------------------------------------------------------------------------------------------------
    void theNameAndTheOriginalLocationAreSanitisedAgainstBidiAndControls() {
        const QString rlo = QStringLiteral("relatorio\u202Egpj.exe");
        const QString evilPath = QStringLiteral("/home/u/\u2066pasta\u2069\u202Etxt.exe\n/segunda");
        Prompts::Facts f; f.valid = true; f.name = rlo; f.size = 1917;
        f.modified = QDateTime(QDate(2026, 11, 25), QTime(22, 46)).toSecsSinceEpoch();
        f.originalPath = evilPath;
        for(const Kind k : {Kind::MoveToTrash, Kind::DeletePermanently, Kind::EmptyTrash}) {
            const auto p = Prompts::plan(k, 1, f);
            for(const QString& line : p.dataLines)
                for(const QChar c : line)
                    QVERIFY2(c.category() != QChar::Other_Control && c.category() != QChar::Other_Format && c.category() != QChar::Separator_Line,
                             qPrintable(QStringLiteral("unsanitised U+%1 in %2").arg(c.unicode(), 4, 16, QLatin1Char('0')).arg(line)));
            QCOMPARE(p.dataLines.value(0), QStringLiteral("relatorio\uFFFDgpj.exe"));
            QVERIFY(p.dataLines.contains(QStringLiteral("/home/u/\uFFFDpasta\uFFFD\uFFFDtxt.exe\uFFFD/segunda")));
        }
        // the real thing: a file with an RLO in its name, through the Delete key and the real box (PlainText labels, nothing reordered)
        const QString dir = makeFixture(QStringLiteral("bidi"), {});
        const QString real = dir + QStringLiteral("/foto\u202Egpj.exe");
        QVERIFY(writeFile(real));
        MainWindow w(fp(dir));
        showWindow(w);
        w.currentPage()->selectAll();
        QTest::qWait(450);
        policy(true, true, true);
        bool plainLabels = false, shown = false;
        w.activateWindow(); QTRY_VERIFY(w.isActiveWindow());
        Driver d([&](ExplorerMessageBox* b) {
            const auto labels = b->panel()->dataLabels();
            plainLabels = !labels.isEmpty();
            for(QLabel* l : labels) {
                plainLabels = plainLabels && l->textFormat() == Qt::PlainText;
                for(const QChar c : l->text()) if(c.unicode() == 0x202E || c.category() == QChar::Other_Control) shown = true;
            }
            b->button(QMessageBox::No)->click();
        });
        QTest::keyClick(&w, Qt::Key_Delete);
        QTRY_VERIFY_WITH_TIMEOUT(d.seen(), 3000);
        QVERIFY(plainLabels);
        QVERIFY2(!shown, "a bidi / control character reached the label");
        QCOMPARE(d.lines_.value(0), QStringLiteral("foto\uFFFDgpj.exe"));
    }

    // ---- captures for the eye (DELPATHS_SHOTS=<dir>) ---------------------------------------------------------------------------------------
    void captures() {
        const QString dir = qEnvironmentVariable("DELPATHS_SHOTS");
        if(dir.isEmpty()) QSKIP("DELPATHS_SHOTS not set");
        QDir().mkpath(dir);
        Prompts::Facts file; file.valid = true; file.name = QStringLiteral("documento.txt"); file.size = 1917;
        file.modified = QDateTime(QDate(2026, 11, 25), QTime(22, 46)).toSecsSinceEpoch();
        Prompts::Facts bidi = file; bidi.name = QStringLiteral("foto\u202Egpj.exe");
        Prompts::Facts folder; folder.valid = true; folder.isDir = true; folder.name = QStringLiteral("Pasta sem Lixeira");
        folder.created = QDateTime(QDate(2026, 11, 25), QTime(22, 50)).toSecsSinceEpoch();
        Prompts::Facts bin = bidi; bin.originalPath = QStringLiteral("/home/pedro/\u2066Docs\u2069/foto\u202Egpj.exe");
        struct C { QString key; Kind kind; int n; Prompts::Facts f; };
        const QList<C> all = {
            {QStringLiteral("n1-notrash-file"), Kind::DeletePermanently, 1, file}, {QStringLiteral("n2-notrash-folder"), Kind::DeletePermanently, 1, folder},
            {QStringLiteral("n3-notrash-3"), Kind::DeletePermanently, 3, {}}, {QStringLiteral("b1-bidi-name"), Kind::DeletePermanently, 1, bidi},
            {QStringLiteral("b2-bidi-bin"), Kind::EmptyTrash, 1, bin},
        };
        for(const bool dark : {false, true}) {
            Prompts::setAppearance(dark ? ExplorerMessageBoxSpec::Appearance::Dark : ExplorerMessageBoxSpec::Appearance::Light);
            for(const C& c : all) {
                ExplorerMessageBox box;
                Prompts::configure(box, Prompts::plan(c.kind, c.n, c.f), qApp->devicePixelRatio());
                box.show();
                QVERIFY(QTest::qWaitForWindowExposed(&box));
                QTest::qWait(60);
                box.panel()->grab().save(QStringLiteral("%1/%2-%3.png").arg(dir, c.key, dark ? QStringLiteral("dark") : QStringLiteral("light")));
            }
        }
        Prompts::setAppearance(ExplorerMessageBoxSpec::Appearance::FollowApp);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    const QByteArray origHome = qgetenv("HOME"), origData = qgetenv("XDG_DATA_HOME");
    g_privateSession = !origHome.isEmpty() && !origData.isEmpty() && !origData.startsWith(QByteArray(origHome + QByteArray("/.local"))) && qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    if(!g_privateSession) qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    qunsetenv("EXPLORER_MSGBOX_SKIN");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("delpaths-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    DelPathsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_delpaths.moc"
