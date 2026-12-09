// SPDX-License-Identifier: GPL-2.0-or-later
// The Windows 11 "Novo" submenu (docs/fidelity/context-menu-modern-list.md, "Novo"; docs/fidelity/new-menu.md): the same rows in the modern
// and the classic context menu and on the command bar, each row creating the right file at once with the inline editor, never overwriting,
// never following a planted link; the "Criar Atalho" dialog; the user's templates after a separator; English through the catalogue.
#include "application.h"
#include "explorercontextmenu.h"
#include "explorermessagebox.h"
#include "explorernewmenu.h"
#include "explorerrenameprompts.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QAbstractItemView>
#include <QAction>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QTranslator>
#include <functional>
#include <sys/stat.h>
#include <unistd.h>

using namespace PCManFM;
namespace NM = PCManFM::ExplorerNewMenu;
namespace CM = PCManFM::ExplorerContextMenu;
namespace R = ExplorerRename;

namespace {
QString plain(QString s) { return s.remove(QLatin1Char('&')); }
QStringList layout(const QMenu* m) {
    QStringList out;
    for(QAction* a : m->actions()) {
        if(!a->isVisible()) continue;
        out << (a->isSeparator() ? QStringLiteral("-") : plain(a->text()));
    }
    return out;
}
QStringList windowsRows() {
    return {QStringLiteral("Pasta"), QStringLiteral("Atalho"), QStringLiteral("-"), QStringLiteral("Imagem de bitmap"),
            QStringLiteral("Documento de Texto"), QStringLiteral("Pasta compactada")};
}
QByteArray readAll(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
QStringList names(const QString& dir) { return QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System | QDir::Hidden, QDir::Name); }
// A valid, EMPTY zip: one End Of Central Directory record (signature, 0 entries, 0-byte directory at offset 0, no comment).
bool isEmptyZip(const QByteArray& b) {
    if(b.size() != 22 || !b.startsWith(QByteArray("PK\x05\x06", 4))) return false;
    for(int i = 4; i < 22; ++i) if(b.at(i) != 0) return false;
    return true;
}
QString templatesDir() { return QDir::homePath() + QStringLiteral("/Modelos"); }
}  // namespace

class NewMenuTest : public QObject {
    Q_OBJECT
    static Application* app() { return static_cast<Application*>(qApp); }
    static Settings& settings() { return app()->settings(); }
    static Fm::FilePath path(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }

    std::unique_ptr<MainWindow> openWindow(const QString& dir) {
        std::unique_ptr<MainWindow> w(new MainWindow(path(dir)));
        w->resize(1104, 642);
        w->currentPage()->setViewMode(Fm::FolderView::DetailedListMode);
        w->show();
        if(!QTest::qWaitForWindowExposed(w.get())) return w;
        w->activateWindow();
        for(int i = 0; i < 250 && !w->currentPage()->folderView()->folderInfo(); ++i) QTest::qWait(20);
        return w;
    }
    static QAbstractItemView* cv(MainWindow& w) { return w.currentPage()->folderView()->childView(); }
    static QWidget* editorOf(MainWindow& w) {
        for(QObject* o : cv(w)->viewport()->children())
            if(qobject_cast<QLineEdit*>(o) || qobject_cast<QTextEdit*>(o)) if(static_cast<QWidget*>(o)->isVisible()) return static_cast<QWidget*>(o);
        return nullptr;
    }
    static QString selectedOf(QWidget* e) {
        if(auto* le = qobject_cast<QLineEdit*>(e)) return le->selectedText();
        if(auto* te = qobject_cast<QTextEdit*>(e)) return te->textCursor().selectedText();
        return QString();
    }
    static QString textOf(QWidget* e) {
        if(auto* le = qobject_cast<QLineEdit*>(e)) return le->text();
        if(auto* te = qobject_cast<QTextEdit*>(e)) return te->toPlainText();
        return QString();
    }
    static QMenu* barMenu(MainWindow& w) {
        auto* b = w.findChild<QToolButton*>(QStringLiteral("explorerNew"));
        return b ? b->menu() : nullptr;
    }
    static QAction* row(QMenu* m, const char* item) {
        for(QAction* a : m->actions()) if(a->property("explorerNewItem").toString() == QLatin1String(item)) return a;
        return nullptr;
    }
    // Right click on the empty background of the list; `inspect` runs while the popup is up.
    static void rightClickBackground(MainWindow& w, const std::function<void(QMenu*)>& inspect) {
        auto* fv = w.currentPage()->folderView();
        auto* view = fv->childView();
        view->clearSelection();
        const QPoint vp(view->viewport()->width() - 6, view->viewport()->height() - 6);
        bool got = false;
        QTimer poll;
        poll.setInterval(10);
        QObject::connect(&poll, &QTimer::timeout, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m || !m->isVisible()) return;
            poll.stop();
            got = true;
            inspect(m);
            for(QWidget* p = QApplication::activePopupWidget(); p; p = QApplication::activePopupWidget()) p->close();
        });
        QTimer guard;
        guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, [&] { while(auto* m = QApplication::activePopupWidget()) m->close(); });
        guard.start(8000);
        poll.start();
        const QPoint pos = view->viewport()->mapTo(fv, vp);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, fv->mapToGlobal(pos));
        QApplication::sendEvent(fv, &ev);
        QVERIFY2(got, "no popup menu appeared on right click");
    }
    // Clicked after the driver's slot returned: a box the click opens runs its own loop, and the driver's timer must be free to answer it.
    static void later(QPushButton* b) { QVERIFY(b); QTimer::singleShot(0, b, &QPushButton::click); }
    static QMenu* novoOf(QMenu* m) {
        for(QAction* a : m->actions()) if(plain(a->text()) == QLatin1String("Novo")) return a->menu();
        return nullptr;
    }
    // The checks shared by the three places: order, labels, separator, icon of each row = the engine's role icon.
    static void checkRows(QMenu* sub, const char* where) {
        QVERIFY2(sub, where);
        QVERIFY2(NM::isNewMenu(sub), where);
        QCOMPARE(layout(sub).mid(0, 6), windowsRows());
        const QList<QPair<const char*, const char*>> icons{{"explorerNewFolder", "folder"}, {"explorerNewShortcut", "shortcut"},
                                                          {"explorerNewBitmap", "image"}, {"explorerNewText", "text-document"},
                                                          {"explorerNewZip", "folder-zip"}};
        for(const auto& [item, role] : icons) {
            QAction* a = row(sub, item);
            QVERIFY2(a, item);
            const QImage got = a->icon().pixmap(16, 16).toImage(), want = CM::modernRowIcon(QString::fromLatin1(role)).pixmap(16, 16).toImage();
            QVERIFY2(!want.isNull() && got == want, qPrintable(QStringLiteral("%1: icon of %2 is not the engine's %3").arg(QString::fromLatin1(where), QString::fromLatin1(item), QString::fromLatin1(role))));
        }
        // a row the user did not ask for (libfm's "Arquivo vazio" / "Blank File") is gone
        for(QAction* a : sub->actions()) QVERIFY2(!plain(a->text()).contains(QLatin1String("Blank")) && plain(a->text()) != QLatin1String("Arquivo vazio"), where);
    }
    // Drives the modal "Criar Atalho" and any app box it opens. `script(dialog)` acts on the dialog at each visit (return true = done with it).
    struct Modals {
        QStringList boxTexts;
        int dialogs = 0;
    };
    static void driveModals(Modals* seen, std::function<bool(NM::ShortcutDialog*, int visit)> script) {
        auto* timer = new QTimer;
        timer->setInterval(20);
        auto visits = std::make_shared<int>(0);
        QObject::connect(timer, &QTimer::timeout, timer, [timer, seen, script, visits] {
            QWidget* modal = QApplication::activeModalWidget();
            if(auto* box = qobject_cast<ExplorerMessageBox*>(modal)) {
                if(box->property("tstSeen").toBool()) return;
                box->setProperty("tstSeen", true);
                auto* label = box->findChild<QLabel*>(QStringLiteral("explorerMsgText"));
                seen->boxTexts << (label ? label->text().remove(QChar(0x200b)) : QStringLiteral("?"));
                QTimer::singleShot(0, box, [box] { box->reject(); });
                return;
            }
            if(auto* dlg = qobject_cast<NM::ShortcutDialog*>(modal)) {
                if(!dlg->isVisible()) return;
                if(!dlg->property("tstCounted").toBool()) { dlg->setProperty("tstCounted", true); ++seen->dialogs; }
                const int visit = (*visits)++;
                if(script(dlg, visit)) { timer->stop(); timer->deleteLater(); }
            }
        });
        timer->start();
        QTimer::singleShot(15000, timer, [timer] { if(auto* m = QApplication::activeModalWidget()) m->close(); timer->deleteLater(); });
    }

    QTemporaryDir* root_ = nullptr;

private Q_SLOTS:
    void init() {
        QFile::remove(settings().profileDir(QStringLiteral("newmenu-test")) + QStringLiteral("/settings.conf"));
        settings().load(QStringLiteral("newmenu-test"));
        settings().setClassicContextMenu(false);
        root_ = new QTemporaryDir(QDir::tempPath() + QStringLiteral("/nm-XXXXXX"));
        QVERIFY(root_->isValid());
    }
    void cleanup() {
        if(root_) QFile::setPermissions(root_->path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        delete root_; root_ = nullptr;
        settings().setClassicContextMenu(false);
    }

    void theThreeMenusShowTheWindowsRowsWithTheEngineIcons() {
        auto w = openWindow(root_->path());
        // modern background menu: rows made only when the submenu opens; geometry = the rest of the modern menu (32 px rows)
        rightClickBackground(*w, [](QMenu* m) {
            QMenu* sub = novoOf(m);
            QVERIFY(sub);
            QVERIFY2(sub->actions().isEmpty(), "the Novo rows must be made when the submenu opens, not with the parent menu");
            m->setActiveAction(sub->menuAction());
            QTest::keyClick(m, Qt::Key_Right);
            QTRY_VERIFY(sub->isVisible());
            checkRows(sub, "modern");
            for(QAction* a : sub->actions()) if(!a->isSeparator()) QCOMPARE(sub->actionGeometry(a).height(), 32);
        });
        QVERIFY(!QTest::currentTestFailed());
        // classic background menu: same rows, classic row height
        settings().setClassicContextMenu(true);
        rightClickBackground(*w, [](QMenu* m) {
            QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
            QMenu* sub = novoOf(m);
            QVERIFY(sub);
            m->setActiveAction(sub->menuAction());
            QTest::keyClick(m, Qt::Key_Right);
            QTRY_VERIFY(sub->isVisible());
            checkRows(sub, "classic");
            for(QAction* a : sub->actions()) if(!a->isSeparator()) QCOMPARE(sub->actionGeometry(a).height(), CM::kItemHeight);
        });
        QVERIFY(!QTest::currentTestFailed());
        // command bar: the same rows; Pasta / Documento de Texto are the window's own actions (Ctrl+Shift+N stays)
        QMenu* bar = barMenu(*w);
        QVERIFY(bar);
        NM::fillNow(bar);
        checkRows(bar, "command bar");
        QCOMPARE(row(bar, "explorerNewFolder")->objectName(), QStringLiteral("actionNewFolder"));
        QCOMPARE(row(bar, "explorerNewText")->objectName(), QStringLiteral("actionNewBlankFile"));
        QCOMPARE(row(bar, "explorerNewFolder")->shortcut(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N));
    }

    void eachRowCreatesItsFileAndEditsTheBaseName() {
        auto w = openWindow(root_->path());
        QMenu* bar = barMenu(*w);
        NM::fillNow(bar);
        struct Case { const char* item; QString name; QString base; };
        const QList<Case> cases{{"explorerNewFolder", QStringLiteral("Nova pasta"), QStringLiteral("Nova pasta")},
                                {"explorerNewBitmap", QStringLiteral("Novo(a) Imagem de bitmap.bmp"), QStringLiteral("Novo(a) Imagem de bitmap")},
                                {"explorerNewText", QStringLiteral("Novo(a) Documento de Texto.txt"), QStringLiteral("Novo(a) Documento de Texto")},
                                {"explorerNewZip", QStringLiteral("Novo(a) Pasta compactada.zip"), QStringLiteral("Novo(a) Pasta compactada")}};
        for(const Case& c : cases) {
            QAction* a = row(bar, c.item);
            QVERIFY2(a && a->isEnabled(), c.item);
            a->trigger();
            QVERIFY2(QFileInfo::exists(root_->filePath(c.name)), qPrintable(c.name));
            QWidget* e = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(*w)) != nullptr, 5000);
            QCOMPARE(textOf(e), c.name);
            QTRY_COMPARE(selectedOf(e), c.base);   // only the base name, never the extension
            QTest::keyClick(e, Qt::Key_Escape);
            QTRY_VERIFY(!editorOf(*w));
        }
        QVERIFY(QFileInfo(root_->filePath(QStringLiteral("Nova pasta"))).isDir());
        QCOMPARE(QFileInfo(root_->filePath(QStringLiteral("Novo(a) Documento de Texto.txt"))).size(), qint64(0));
        // the bitmap opens in Qt's reader: 1 x 1, white, 24 bits, 58 bytes
        const QString bmp = root_->filePath(QStringLiteral("Novo(a) Imagem de bitmap.bmp"));
        const QByteArray bmpBytes = readAll(bmp);
        QCOMPARE(bmpBytes.size(), 58);
        QCOMPARE(bmpBytes, R::newBitmapBytes());
        QImage img;
        QVERIFY(img.load(bmp, "BMP"));
        QCOMPARE(img.size(), QSize(1, 1));
        QCOMPARE(img.pixelColor(0, 0), QColor(Qt::white));
        // the compressed folder: an empty, valid zip (22 bytes) -- also for Python's zipfile when it exists
        const QString zip = root_->filePath(QStringLiteral("Novo(a) Pasta compactada.zip"));
        QVERIFY(isEmptyZip(readAll(zip)));
        if(QFileInfo::exists(QStringLiteral("/usr/bin/python3"))) {
            QProcess py;
            py.start(QStringLiteral("/usr/bin/python3"), {QStringLiteral("-c"),
                QStringLiteral("import sys,zipfile; z=zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None and z.namelist()==[]"), zip});
            QVERIFY(py.waitForFinished(20000));
            QCOMPARE(py.exitCode(), 0);
        }
        if(const QString unzip = QStandardPaths::findExecutable(QStringLiteral("unzip")); !unzip.isEmpty()) {
            QProcess u;   // unzip says "zipfile is empty" (exit 1, a warning) for a valid empty archive; 2+ would be a damaged one
            u.start(unzip, {QStringLiteral("-l"), zip});
            QVERIFY(u.waitForFinished(20000));
            QVERIFY2(u.exitCode() <= 1, u.readAllStandardError().constData());
        }
        // modes follow the umask (files: 0666 & ~umask)
        const mode_t mask = ::umask(0); ::umask(mask);
        struct stat st;
        QCOMPARE(::lstat(QFile::encodeName(bmp).constData(), &st), 0);
        QCOMPARE(int(st.st_mode & 0777), int(0666 & ~mask));
    }

    void theContextMenuRowsCreateToo() {
        auto w = openWindow(root_->path());
        rightClickBackground(*w, [](QMenu* m) {
            QMenu* sub = novoOf(m);
            QVERIFY(sub);
            NM::fillNow(sub);
            QAction* zip = row(sub, "explorerNewZip");
            QVERIFY(zip && zip->isEnabled());
            m->close();
            zip->trigger();
        });
        QVERIFY(!QTest::currentTestFailed());
        QVERIFY(isEmptyZip(readAll(root_->filePath(QStringLiteral("Novo(a) Pasta compactada.zip")))));
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(*w)) != nullptr, 5000);
        QTRY_COMPARE(selectedOf(e), QStringLiteral("Novo(a) Pasta compactada"));
        QTest::keyClick(e, Qt::Key_Escape);
    }

    void collisionsAreNumberedAndAPlantedLinkIsNeverFollowed() {
        QTemporaryDir outside(QDir::tempPath() + QStringLiteral("/nmo-XXXXXX"));
        const QString victim = outside.filePath(QStringLiteral("victim"));
        { QFile f(victim); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("precious"); }
        // a link with the first name, pointing at a file outside; a dangling one with the zip's first name
        QVERIFY(QFile::link(victim, root_->filePath(QStringLiteral("Novo(a) Imagem de bitmap.bmp"))));
        QVERIFY(QFile::link(outside.filePath(QStringLiteral("would-be-created.zip")), root_->filePath(QStringLiteral("Novo(a) Pasta compactada.zip"))));
        auto w = openWindow(root_->path());
        QMenu* bar = barMenu(*w);
        NM::fillNow(bar);
        for(int i = 0; i < 2; ++i) {
            for(const char* item : {"explorerNewBitmap", "explorerNewZip"}) {
                row(bar, item)->trigger();
                QWidget* e = nullptr;
                QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(*w)) != nullptr, 5000);
                QTest::keyClick(e, Qt::Key_Escape);
                QTRY_VERIFY(!editorOf(*w));
            }
        }
        QCOMPARE(readAll(victim), QByteArray("precious"));
        QVERIFY(!QFileInfo::exists(outside.filePath(QStringLiteral("would-be-created.zip"))));
        QVERIFY(QFileInfo(root_->filePath(QStringLiteral("Novo(a) Imagem de bitmap.bmp"))).isSymLink());
        QCOMPARE(names(root_->path()), (QStringList{QStringLiteral("Novo(a) Imagem de bitmap (2).bmp"), QStringLiteral("Novo(a) Imagem de bitmap (3).bmp"),
                                                    QStringLiteral("Novo(a) Imagem de bitmap.bmp"), QStringLiteral("Novo(a) Pasta compactada (2).zip"),
                                                    QStringLiteral("Novo(a) Pasta compactada (3).zip"), QStringLiteral("Novo(a) Pasta compactada.zip")}));
        QCOMPARE(readAll(root_->filePath(QStringLiteral("Novo(a) Imagem de bitmap (3).bmp"))), R::newBitmapBytes());
        QVERIFY(isEmptyZip(readAll(root_->filePath(QStringLiteral("Novo(a) Pasta compactada (2).zip")))));
    }

    void aFolderThatCannotBeWrittenGreysTheRows() {
        if(::geteuid() == 0) QSKIP("root ignores permissions");
        QVERIFY(QDir(root_->path()).mkdir(QStringLiteral("ro")));
        const QString ro = root_->filePath(QStringLiteral("ro"));
        QVERIFY(QFile::setPermissions(ro, QFile::ReadOwner | QFile::ExeOwner));
        const auto restore = qScopeGuard([&] { QFile::setPermissions(ro, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); });
        auto w = openWindow(ro);
        QMenu* bar = barMenu(*w);
        NM::fillNow(bar);
        for(const char* item : {"explorerNewShortcut", "explorerNewBitmap", "explorerNewZip"}) QVERIFY2(!row(bar, item)->isEnabled(), item);
        QTRY_VERIFY(!row(bar, "explorerNewFolder")->isEnabled() && !row(bar, "explorerNewText")->isEnabled());   // the window's own rule
        rightClickBackground(*w, [](QMenu* m) {
            QMenu* sub = novoOf(m);
            if(!sub) return;   // libfm may leave "Novo" out of a folder it cannot write
            NM::fillNow(sub);
            for(const char* item : {"explorerNewFolder", "explorerNewShortcut", "explorerNewBitmap", "explorerNewText", "explorerNewZip"})
                QVERIFY2(!row(sub, item)->isEnabled(), item);
        });
        QVERIFY(!QTest::currentTestFailed());
        QVERIFY(names(ro).isEmpty());
    }

    void shortcutDialogCreatesALinkWarnsAndCancels() {
        QVERIFY(QDir(root_->path()).mkdir(QStringLiteral("work")));
        QVERIFY(QDir(root_->path()).mkdir(QStringLiteral("other")));
        const QString work = root_->filePath(QStringLiteral("work"));
        const QString target = root_->filePath(QStringLiteral("other/alvo.txt"));
        { QFile f(target); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        auto w = openWindow(work);
        QMenu* bar = barMenu(*w);
        NM::fillNow(bar);
        QAction* shortcut = row(bar, "explorerNewShortcut");
        QVERIFY(shortcut && shortcut->isEnabled());

        // 1. Cancel: nothing is created
        Modals seen;
        driveModals(&seen, [](NM::ShortcutDialog* d, int) {
            d->targetEdit()->setText(QStringLiteral("/"));
            later(d->findChild<QPushButton*>(QStringLiteral("explorerShortcutCancel")));
            return true;
        });
        shortcut->trigger();
        QCOMPARE(seen.dialogs, 1);
        QVERIFY(names(work).isEmpty());

        // 2. a missing target and an internet address: a warning each, nothing created, then Cancelar
        seen = Modals();
        driveModals(&seen, [](NM::ShortcutDialog* d, int visit) {
            if(visit == 0) { d->targetEdit()->setText(QStringLiteral("/nao/existe/arquivo.txt")); later(d->findChild<QPushButton*>(QStringLiteral("explorerShortcutFinish"))); return false; }
            if(visit == 1) { d->targetEdit()->setText(QStringLiteral("https://example.com/")); later(d->findChild<QPushButton*>(QStringLiteral("explorerShortcutFinish"))); return false; }
            later(d->findChild<QPushButton*>(QStringLiteral("explorerShortcutCancel")));
            return true;
        });
        shortcut->trigger();
        QCOMPARE(seen.boxTexts.size(), 2);
        QVERIFY2(seen.boxTexts.at(0).contains(QLatin1String("/nao/existe/arquivo.txt")), qPrintable(seen.boxTexts.at(0)));
        QVERIFY2(seen.boxTexts.at(1).contains(QLatin1String("internet")), qPrintable(seen.boxTexts.at(1)));
        QVERIFY(names(work).isEmpty());

        // 3. Procurar... fills the location, the name follows it, Concluir makes the same kind of shortcut as "Criar atalho" (a symbolic link)
        NM::ShortcutDialog::setBrowseHookForTests([target] { return target; });
        const auto unhook = qScopeGuard([] { NM::ShortcutDialog::setBrowseHookForTests({}); });
        seen = Modals();
        QString suggested;
        driveModals(&seen, [&suggested](NM::ShortcutDialog* d, int visit) {
            if(visit == 0) { later(d->findChild<QPushButton*>(QStringLiteral("explorerShortcutBrowse"))); return false; }
            suggested = d->nameEdit()->text();
            later(d->findChild<QPushButton*>(QStringLiteral("explorerShortcutFinish")));
            return true;
        });
        shortcut->trigger();
        QVERIFY(seen.boxTexts.isEmpty());
        QCOMPARE(suggested, QStringLiteral("alvo.txt"));
        const QFileInfo link(work + QStringLiteral("/alvo.txt"));
        QVERIFY(link.isSymLink());
        QCOMPARE(link.symLinkTarget(), target);
        // 4. the same again: " (2)", the first link untouched
        seen = Modals();
        driveModals(&seen, [](NM::ShortcutDialog* d, int visit) {
            if(visit == 0) { later(d->findChild<QPushButton*>(QStringLiteral("explorerShortcutBrowse"))); return false; }
            later(d->findChild<QPushButton*>(QStringLiteral("explorerShortcutFinish")));
            return true;
        });
        shortcut->trigger();
        QCOMPARE(names(work), (QStringList{QStringLiteral("alvo.txt"), QStringLiteral("alvo.txt (2)")}));
        QCOMPARE(QFileInfo(work + QStringLiteral("/alvo.txt (2)")).symLinkTarget(), target);
    }

    void shortcutRulesWithoutTheDialog() {
        const QString dir = root_->path();
        QString made;
        QCOMPARE(NM::createShortcut(dir, QString(), QString()), NM::ShortcutProblem::EmptyTarget);
        QCOMPARE(NM::createShortcut(dir, QStringLiteral("http://example.com"), QStringLiteral("x")), NM::ShortcutProblem::RemoteTarget);
        QCOMPARE(NM::createShortcut(dir, QStringLiteral("sftp://host/x"), QStringLiteral("x")), NM::ShortcutProblem::RemoteTarget);
        QCOMPARE(NM::createShortcut(dir, QStringLiteral("/nao/existe"), QStringLiteral("x")), NM::ShortcutProblem::MissingTarget);
        QCOMPARE(NM::createShortcut(dir, QStringLiteral("/"), QStringLiteral("a/b")), NM::ShortcutProblem::BadName);
        QCOMPARE(NM::createShortcut(dir, QStringLiteral("file:///"), QStringLiteral("raiz"), &made), NM::ShortcutProblem::None);
        QCOMPARE(QFileInfo(made).symLinkTarget(), QStringLiteral("/"));
        QVERIFY(names(dir) == QStringList{QStringLiteral("raiz")});
    }

    void userTemplatesComeAfterTheSeparator() {
        auto w = openWindow(root_->path());
        QMenu* bar = barMenu(*w);
        QAction* tpl = nullptr;
        // libfm scans the templates folder asynchronously: the rows appear at an opening after the scan
        for(int i = 0; i < 100 && !tpl; ++i) {
            NM::fillNow(bar);
            for(QAction* a : bar->actions()) if(a->objectName() == QLatin1String("explorerNewTemplate")) tpl = a;
            if(!tpl) QTest::qWait(50);
        }
        QVERIFY2(tpl, "the template of ~/Modelos was not listed");
        const QList<QAction*> acts = bar->actions();
        const int zip = acts.indexOf(row(bar, "explorerNewZip"));
        QVERIFY(zip >= 0 && zip + 2 < acts.size());
        QVERIFY(acts.at(zip + 1)->isSeparator());
        QCOMPARE(acts.at(zip + 1)->objectName(), QStringLiteral("explorerNewTemplatesSeparator"));
        QCOMPARE(acts.at(zip + 2), tpl);
        QVERIFY2(plain(tpl->text()).startsWith(QLatin1String("Nota")), qPrintable(tpl->text()));
        tpl->trigger();
        QVERIFY2(QFileInfo::exists(root_->filePath(QStringLiteral("Novo(a) Nota.txt"))), qPrintable(names(root_->path()).join(QLatin1Char('|')) + QStringLiteral(" / ") + tpl->text()));
        QCOMPARE(readAll(root_->filePath(QStringLiteral("Novo(a) Nota.txt"))), QByteArray("TEMPLATE"));
        QWidget* e = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((e = editorOf(*w)) != nullptr, 5000);
        QTest::keyClick(e, Qt::Key_Escape);
    }

    void englishComesFromTheCatalogue() {
        QTranslator tr;
        QVERIFY2(tr.load(QStringLiteral("pcmanfm-qt_en"), QStringLiteral(APP_QM_DIR)), APP_QM_DIR);
        QCoreApplication::installTranslator(&tr);
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&tr); });
        QMenu menu;
        NM::install(&menu, NM::Target{[] { return static_cast<Fm::FolderView*>(nullptr); }, [this] { return path(root_->path()); }, [] { return static_cast<QWidget*>(nullptr); }});
        NM::fillNow(&menu);
        QCOMPARE(layout(&menu).mid(0, 6), (QStringList{QStringLiteral("Folder"), QStringLiteral("Shortcut"), QStringLiteral("-"), QStringLiteral("Bitmap image"),
                                                       QStringLiteral("Text Document"), QStringLiteral("Compressed (zipped) Folder")}));
        QCOMPARE(R::defaultBitmapFileName(), QStringLiteral("New Bitmap image.bmp"));
        QCOMPARE(R::defaultZipFileName(2), QStringLiteral("New Compressed (zipped) Folder (2).zip"));
        QCOMPARE(R::defaultTextFileName(), QStringLiteral("New Text Document.txt"));
        QCOMPARE(R::defaultFolderName(), QStringLiteral("New folder"));
        NM::ShortcutDialog dlg(root_->path());
        QCOMPARE(dlg.windowTitle(), QStringLiteral("Create Shortcut"));
        QCOMPARE(plain(dlg.findChild<QPushButton*>(QStringLiteral("explorerShortcutFinish"))->text()), QStringLiteral("Finish"));
        QCOMPARE(plain(dlg.findChild<QPushButton*>(QStringLiteral("explorerShortcutBrowse"))->text()), QStringLiteral("Browse..."));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated(QDir::tempPath() + QStringLiteral("/nmh-XXXXXX"));
    if(!isolated.isValid()) return 2;
    const auto env = [&](const char* key, const QString& suffix) {
        const auto dir = isolated.filePath(suffix);
        if(!QDir().mkpath(dir)) return false;
        return qputenv(key, dir.toUtf8());
    };
    if(!env("HOME", QStringLiteral("home")) || !env("XDG_CONFIG_HOME", QStringLiteral("config")) ||
       !env("XDG_DATA_HOME", QStringLiteral("data")) || !env("XDG_CACHE_HOME", QStringLiteral("cache")) ||
       !env("XDG_STATE_HOME", QStringLiteral("state")) || !env("XDG_RUNTIME_DIR", QStringLiteral("runtime"))) return 2;
    if(!QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return 2;
    // ~/Modelos is the templates folder (GLib reads user-dirs.dirs once, before anything asks)
    {
        QDir().mkpath(isolated.filePath(QStringLiteral("home/Modelos")));
        QFile t(isolated.filePath(QStringLiteral("home/Modelos/Nota.txt")));
        if(!t.open(QIODevice::WriteOnly)) return 2;
        t.write("TEMPLATE");
        t.close();
        QFile dirs(isolated.filePath(QStringLiteral("config/user-dirs.dirs")));
        if(!dirs.open(QIODevice::WriteOnly)) return 2;
        dirs.write("XDG_TEMPLATES_DIR=\"$HOME/Modelos\"\n");
        dirs.close();
    }
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray(QByteArray("unix:path=") + isolated.filePath(QStringLiteral("no-bus")).toUtf8()));
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    NewMenuTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_newmenu.moc"
