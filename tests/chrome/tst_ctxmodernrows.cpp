// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// EVERY ROW of the modern (Windows 11) context menu does what its label says, driven like a user does it: a real window, a real right click (the
// context-menu event of the key), a real mouse click on the row (or the key that opens its submenu), then the EFFECT is read where it happens: a log of a
// fake application / terminal / archiver / gsettings, a file on the disk, the clipboard, a new window, the view mode. Nothing of the user's profile is touched:
// private HOME / XDG / PATH, fake programs that only write their arguments to a log. The "row -> test" table is docs/fidelity/context-menu-modern-list.md 7.
#include "application.h"
#include "explorerchrome.h"
#include "explorercontextmenu.h"
#include "explorerwallpaper.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <QtTest>
#include <csignal>
#include <QAction>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QImageReader>
#include <QItemSelectionModel>
#include <QMenu>
#include <QMimeData>
#include <QTemporaryDir>
#include <QWidgetAction>
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/folder.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/foldermodel.h>

using namespace Qt::StringLiterals;
namespace W = PCManFM::ExplorerWallpaper;

namespace {
QString g_root;   // the private tree (HOME, fake programs, logs)
QString plain(const QString& text) { QString t = text.section(QLatin1Char('\t'), 0, 0); t.remove(QLatin1Char('&')); return t; }
QString read(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }
void writeScript(const QString& path, const QString& body) {
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if(f.open(QIODevice::WriteOnly)) { f.write(QByteArray("#!/bin/sh\n") + body.toUtf8() + QByteArray("\n")); f.close(); f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); }
}
QString logOf(const QString& name) { return g_root + u"/log-"_s + name + u".txt"_s; }
const QPalette& lightPalette() {
    static QPalette l = [] { QPalette p; p.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0)); p.setColor(QPalette::WindowText, Qt::black); p.setColor(QPalette::Base, Qt::white); p.setColor(QPalette::Text, Qt::black); return p; }();
    return l;
}
}   // namespace

// Operates the REAL popup menus on a schedule: every tick looks for the row named by the next step in the open popups and presses it (a leaf with the mouse,
// a submenu with the key that opens it). The modern menu's "Mostrar mais opções" closes it and the classic menu opens right after: the steps go on in it.
class Operator : public QObject {
    Q_OBJECT
public:
    struct Step { QString label; bool key = false; QStringList alsoNamed; };   // alsoNamed: the same row in another language / spelling   // key: open a submenu / press the row with the keyboard (Return) instead of the mouse
    explicit Operator(QObject* parent = nullptr) : QObject(parent) { connect(&tick_, &QTimer::timeout, this, &Operator::onTick); tick_.setInterval(120); }
    void run(const QList<Step>& steps) { steps_ = steps; index_ = 0; waited_ = 0; error_.clear(); done_ = steps.isEmpty(); tick_.start(); }
    bool done() const { return done_; }
    QString error() const { return error_; }
    QStringList seen() const { return seen_; }
    QString openedClassicTitle;   // not used for logic: the rows of the last menu the operator looked at
private Q_SLOTS:
    void onTick() {
        if(done_) { tick_.stop(); return; }
        const QList<QMenu*> menus = visibleMenus();
        QAction* row = nullptr; QMenu* owner = nullptr;
        seen_.clear();
        for(QMenu* m : menus) for(QAction* a : m->actions()) if(a->isVisible() && !a->isSeparator() && !qobject_cast<QWidgetAction*>(a)) {
            seen_ << plain(a->text());
            if(!row && (plain(a->text()) == steps_[index_].label || steps_[index_].alsoNamed.contains(plain(a->text())))) { row = a; owner = m; }
        }
        if(!row) { if((waited_ += 120) > 6000) fail(u"row '%1' never appeared; open menus show: %2"_s.arg(steps_[index_].label, seen_.join(u'|'))); return; }
        waited_ = 0;
        if(!row->isEnabled()) { fail(u"row '%1' is disabled"_s.arg(steps_[index_].label)); return; }
        const bool last = index_ == steps_.size() - 1;
        if(row->menu() && !last) {   // open the submenu like a user: the pointer on the row and the key that opens it
            owner->setActiveAction(row);
            QTest::keyClick(owner, Qt::Key_Right);
        }
        else if(steps_[index_].key) { owner->setActiveAction(row); QTest::keyClick(owner, Qt::Key_Return); }
        else QTest::mouseClick(owner, Qt::LeftButton, Qt::NoModifier, owner->actionGeometry(row).center());
        if(++index_ >= steps_.size()) { done_ = true; QTimer::singleShot(400, this, [] { for(QMenu* m : visibleMenus()) m->close(); }); }
    }
private:
    static QList<QMenu*> visibleMenus() {
        QList<QMenu*> out;
        for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t)) if(m->isVisible() && m->objectName() != u"explorerMenuShadow"_s) out << m;
        return out;
    }
    void fail(const QString& why) { error_ = why; done_ = true; tick_.stop(); for(QMenu* m : visibleMenus()) m->close(); }
    QTimer tick_;
    QList<Step> steps_; int index_ = 0, waited_ = 0; bool done_ = true; QString error_; QStringList seen_;
};

class CtxRowsTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_{u"/dev/shm/ctxrows-XXXXXX"_s};
    std::unique_ptr<PCManFM::MainWindow> w_;
    PCManFM::View* view_ = nullptr;

    QString p(const QString& name) const { return dir_.filePath(name); }
    void touch(const QString& name, const QByteArray& data = "x") { QFile f(p(name)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(data); }
    PCManFM::MainWindow* openWindow(const QString& path) {
        auto* win = new PCManFM::MainWindow(Fm::FilePath::fromLocalPath(path.toUtf8().constData()));
        win->resize(900, 600); win->show();
        if(!QTest::qWaitForWindowExposed(win)) return nullptr;
        QTest::qWait(250);
        return win;
    }
    bool openRig(const QString& path) {
        w_.reset(openWindow(path));
        if(!w_) return false;
        const bool ok = QTest::qWaitFor([&] { return w_->currentPage() && w_->currentPage()->folderView() && w_->currentPage()->folderView()->folderInfo(); }, 5000);
        view_ = ok ? qobject_cast<PCManFM::View*>(w_->currentPage()->folderView()) : nullptr;
        return view_ != nullptr;
    }
    QModelIndex rowOf(const QString& name) {
        QModelIndex out;
        QTest::qWaitFor([&] { auto* m = view_->model(); for(int i = 0; m && i < m->rowCount(); ++i) if(m->index(i, 0).data().toString() == name) { out = m->index(i, 0); return true; } return false; }, 5000);
        return out;
    }
    void select(const QStringList& names) {
        view_->selectionModel()->clearSelection();
        bool first = true;
        for(const QString& n : names) {
            const QModelIndex idx = rowOf(n);
            if(!idx.isValid()) return;
            view_->selectionModel()->setCurrentIndex(idx, first ? QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows : QItemSelectionModel::Select | QItemSelectionModel::Rows);
            first = false;
        }
        QTest::qWait(450);   // the folder view announces the selection 200 ms later
    }
    // The right click: a context-menu event of the keyboard at the first selected row (or at a point of the empty area), returns when the menus are gone.
    // `steps`: the rows to press, in order. Returns the Operator's error ("" = every row was found and pressed).
    QString rightClick(const QStringList& names, const QList<Operator::Step>& steps, bool shiftF10 = false) {
        select(names);
        QPoint at;
        if(names.isEmpty()) at = view_->childView()->viewport()->mapToGlobal(QPoint(view_->childView()->viewport()->width() - 20, view_->childView()->viewport()->height() - 20));
        else at = view_->childView()->viewport()->mapToGlobal(view_->childView()->visualRect(rowOf(names.first())).center());
        Operator op;
        op.run(steps);
        QContextMenuEvent ev(QContextMenuEvent::Keyboard, view_->mapFromGlobal(at), at);
        QApplication::sendEvent(view_, &ev);   // modal in libfm's exec(): the operator's timer runs inside
        if(!QTest::qWaitFor([&] { return op.done(); }, 8000)) return u"the operator did not finish"_s;
        QTest::qWait(300);
        return op.error();
    }
    static QMenu* classicMenu() { for(QWidget* t : QApplication::topLevelWidgets()) if(t->isVisible() && t->objectName() == u"explorerClassicMenu"_s) return qobject_cast<QMenu*>(t); return nullptr; }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        QApplication::setPalette(lightPalette());
    }
    void init() { QFile::remove(logOf(u"open"_s)); QFile::remove(logOf(u"alt"_s)); QFile::remove(logOf(u"arch"_s)); QFile::remove(logOf(u"term"_s)); QApplication::clipboard()->clear(); }
    void cleanup() { for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t)) m->close(); }

    // ---- a file ---------------------------------------------------------------------------------------------------------------------------------------
    void fileRows() {
        touch(u"alvo.txt"_s);
        QVERIFY(openRig(dir_.path()));
        // Abrir: the default application gets the file
        QCOMPARE(rightClick({u"alvo.txt"_s}, {{u"Abrir"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(read(logOf(u"open"_s)).contains(u"alvo.txt"_s), 5000);
        // Abrir com ▸ lists the applications of the type; the one that is not the default starts, with the file
        QCOMPARE(rightClick({u"alvo.txt"_s}, {{u"Abrir com"_s}, {u"Ctxrows alt"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(read(logOf(u"alt"_s)).contains(u"alvo.txt"_s), 5000);
        // Editar no editor de texto: the default editor of text/plain
        QFile::remove(logOf(u"open"_s));
        QCOMPARE(rightClick({u"alvo.txt"_s}, {{u"Editar no editor de texto"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(read(logOf(u"open"_s)).contains(u"alvo.txt"_s), 5000);
        // Copiar como caminho: the quoted path on the clipboard
        QCOMPARE(rightClick({u"alvo.txt"_s}, {{u"Copiar como caminho"_s}}), QString());
        QCOMPARE(QApplication::clipboard()->text(), u"\"%1\""_s.arg(p(u"alvo.txt"_s)));
        // Propriedades: the properties window of the file opens
        const auto before = QApplication::topLevelWidgets();
        QCOMPARE(rightClick({u"alvo.txt"_s}, {{u"Propriedades"_s}}), QString());
        QWidget* props = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((props = [&]() -> QWidget* { for(QWidget* t : QApplication::topLevelWidgets()) if(!before.contains(t) && t->isVisible() && !qobject_cast<QMenu*>(t)) return t; return nullptr; }()) != nullptr, 4000);
        props->close();
        // Enviar para ▸ Documents: the file is copied there
        const QString documents = qEnvironmentVariable("HOME") + u"/Documents"_s;
        QDir().mkpath(documents);
        QFile::remove(documents + u"/alvo.txt"_s);
        QCOMPARE(rightClick({u"alvo.txt"_s}, {{u"Enviar para"_s}, {u"Documents"_s, false, {u"Documentos"_s}}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(documents + u"/alvo.txt"_s), 8000);
        // Compactar para… ▸ Arquivo ZIP: a real zip next to it
        QFile::remove(p(u"alvo.zip"_s));
        QCOMPARE(rightClick({u"alvo.txt"_s}, {{u"Compactar para…"_s}, {u"Arquivo ZIP"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(p(u"alvo.zip"_s)) && QFileInfo(p(u"alvo.zip"_s)).size() > 20, 10000);
    }

    // ---- a picture ------------------------------------------------------------------------------------------------------------------------------------
    void pictureRows() {
        { QImage im(8, 4, QImage::Format_RGB32); im.fill(Qt::red); QVERIFY(im.save(p(u"foto.jpg"_s), "JPG")); }
        QVERIFY(openRig(dir_.path()));
        const auto transformation = [&] { QImageReader r(p(u"foto.jpg"_s)); r.setAutoTransform(false); return r.transformation(); };
        QCOMPARE(transformation(), QImageIOHandler::TransformationNone);
        QCOMPARE(rightClick({u"foto.jpg"_s}, {{u"Girar para a direita"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(transformation() == QImageIOHandler::TransformationRotate90, 8000);
        QCOMPARE(rightClick({u"foto.jpg"_s}, {{u"Girar para a esquerda"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(transformation() == QImageIOHandler::TransformationNone, 8000);
        // Definir como fundo da área de trabalho: the desktop tool (a fake gsettings) is asked for exactly this picture
        W::seams().environmentSet = true; W::seams().environment = {u"X-Cinnamon"_s, QString()};
        W::seams().schemasSet = true; W::seams().schemas = {{u"org.cinnamon.desktop.background"_s, {u"picture-uri"_s, u"picture-options"_s}}};
        W::seams().programDirectory = g_root + u"/wallbin"_s;
        QFile::remove(g_root + u"/wallbin/calls.log"_s);
        const auto restore = qScopeGuard([] { W::resetSeams(); });
        QCOMPARE(rightClick({u"foto.jpg"_s}, {{u"Definir como fundo da área de trabalho"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(read(g_root + u"/wallbin/calls.log"_s).contains(u"picture-uri"_s) && read(g_root + u"/wallbin/calls.log"_s).contains(u"foto.jpg"_s), 8000);
    }

    // ---- an archive -----------------------------------------------------------------------------------------------------------------------------------
    void archiveRow() {
        QProcess zip; zip.setWorkingDirectory(dir_.path()); touch(u"dentro.txt"_s);
        zip.start(u"zip"_s, {u"-q"_s, p(u"pacote.zip"_s), u"dentro.txt"_s}); QVERIFY(zip.waitForFinished(10000));
        QVERIFY(openRig(dir_.path()));
        QVERIFY(Fm::Archiver::defaultArchiver());
        QCOMPARE(rightClick({u"pacote.zip"_s}, {{u"Extrair Tudo…"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(read(logOf(u"arch"_s)).contains(u"pacote.zip"_s), 5000);
    }

    // ---- a folder -------------------------------------------------------------------------------------------------------------------------------------
    void folderRows() {
        QDir().mkpath(p(u"Pasta"_s)); QFile(p(u"Pasta/dentro.txt"_s)).open(QIODevice::WriteOnly);
        QVERIFY(openRig(dir_.path()));
        const int tabs = w_->findChildren<PCManFM::TabPage*>().size();
        QCOMPARE(rightClick({u"Pasta"_s}, {{u"Abrir em nova guia"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(w_->findChildren<PCManFM::TabPage*>().size() == tabs + 1, 5000);
        const auto windows = [] { int n = 0; for(QWidget* t : QApplication::topLevelWidgets()) if(qobject_cast<PCManFM::MainWindow*>(t) && t->isVisible()) ++n; return n; };
        const int before = windows();
        QCOMPARE(rightClick({u"Pasta"_s}, {{u"Abrir em nova janela"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(windows() == before + 1, 5000);
        QCOMPARE(rightClick({u"Pasta"_s}, {{u"Abrir no Terminal"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(read(logOf(u"term"_s)).contains(u"cwd=" + p(u"Pasta"_s)), 8000);
        // Abrir: the window goes into the folder
        QVERIFY(openRig(dir_.path()));
        QCOMPARE(rightClick({u"Pasta"_s}, {{u"Abrir"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(QString::fromUtf8(w_->currentPage()->path().localPath().get()) == p(u"Pasta"_s), 5000);
    }

    // ---- the background -------------------------------------------------------------------------------------------------------------------------------
    void backgroundRows() {
        QDir().mkpath(p(u"vazio"_s)); touch(u"vazio/b.txt"_s, "bbbbbbbbbb"); touch(u"vazio/a.txt"_s, "a");
        QVERIFY(openRig(p(u"vazio"_s)));
        auto* page = w_->currentPage();
        // Exibir ▸ Lista, then Detalhes: the real view mode of the tab
        QCOMPARE(rightClick({}, {{u"Exibir"_s}, {u"Lista"_s}}), QString());
        QTRY_COMPARE_WITH_TIMEOUT(int(page->viewMode()), int(Fm::FolderView::CompactMode), 3000);
        QCOMPARE(rightClick({}, {{u"Exibir"_s}, {u"Detalhes"_s}}), QString());
        QTRY_COMPARE_WITH_TIMEOUT(int(page->viewMode()), int(Fm::FolderView::DetailedListMode), 3000);
        // Classificar por ▸ Tamanho: the sort column of the tab
        QCOMPARE(rightClick({}, {{u"Classificar por"_s}, {u"Tamanho"_s}}), QString());
        QTRY_COMPARE_WITH_TIMEOUT(page->sortColumn(), int(Fm::FolderModel::ColumnFileSize), 3000);
        // Novo ▸ Pasta: a folder is created in the listed folder
        QCOMPARE(rightClick({}, {{u"Novo"_s}, {u"Pasta"_s, false, {u"Folder"_s}}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(!QDir(p(u"vazio"_s)).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty(), 5000);
        // Propriedades: the properties window of the folder
        const auto before = QApplication::topLevelWidgets();
        QCOMPARE(rightClick({}, {{u"Propriedades"_s}}), QString());
        QWidget* props = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((props = [&]() -> QWidget* { for(QWidget* t : QApplication::topLevelWidgets()) if(!before.contains(t) && t->isVisible() && !qobject_cast<QMenu*>(t)) return t; return nullptr; }()) != nullptr, 4000);
        props->close();
        // Abrir no Terminal: the terminal starts IN this folder
        QCOMPARE(rightClick({}, {{u"Abrir no Terminal"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(read(logOf(u"term"_s)).contains(u"cwd=" + p(u"vazio"_s)), 8000);
    }

    // ---- "Mostrar mais opções": the click and Shift+F10 open the classic menu of the SAME target at the pointer, and its rows work -------------------------
    void showMoreAndTheClassicRows() {
        touch(u"classico.txt"_s);
        QVERIFY(openRig(dir_.path()));
        // click -> the classic file menu: Abrir works (the default application gets the file)
        QCOMPARE(rightClick({u"classico.txt"_s}, {{u"Mostrar mais opções"_s}, {u"Abrir"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(read(logOf(u"open"_s)).contains(u"classico.txt"_s), 5000);
        // the classic menu is at the point of the click, and it is the file's (cut / copy / rename / delete rows)
        select({u"classico.txt"_s});
        QPoint at;
        QStringList labels;
        {
            Operator op;
            QMenu* classic = nullptr;
            const QPoint rowCentre = view_->childView()->viewport()->mapToGlobal(view_->childView()->visualRect(rowOf(u"classico.txt"_s)).center());
            QCursor::setPos(rowCentre);
            QTimer::singleShot(700, qApp, [&] { for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t)) if(m->isVisible() && m->findChild<QAction*>(u"explorerShowMoreOptions"_s)) { at = QCursor::pos(); m->findChild<QAction*>(u"explorerShowMoreOptions"_s)->trigger(); m->close(); return; } });
            QContextMenuEvent ev(QContextMenuEvent::Keyboard, view_->mapFromGlobal(rowCentre), rowCentre);
            QApplication::sendEvent(view_, &ev);
            QTRY_VERIFY_WITH_TIMEOUT((classic = classicMenu()) != nullptr, 3000);
            QCOMPARE(classic->pos(), at);
            for(QAction* a : classic->actions()) if(!a->isSeparator() && a->isVisible()) labels << plain(a->text());
            classic->close();
        }
        QVERIFY2(labels.contains(u"Recortar"_s) && labels.contains(u"Copiar"_s) && labels.contains(u"Abrir"_s), qPrintable(labels.join(u'|')));
        // Shift+F10 inside the modern menu: the same bridge. (A key sent to the popup that is open: the context-menu event of the key opens it.)
        {
            select({u"classico.txt"_s});
            const QPoint rowCentre = view_->childView()->viewport()->mapToGlobal(view_->childView()->visualRect(rowOf(u"classico.txt"_s)).center());
            QTimer::singleShot(700, qApp, [&] { for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t)) if(m->isVisible() && m->findChild<QAction*>(u"explorerShowMoreOptions"_s)) { QTest::keyClick(m, Qt::Key_F10, Qt::ShiftModifier); return; } });
            QContextMenuEvent ev(QContextMenuEvent::Keyboard, view_->mapFromGlobal(rowCentre), rowCentre);
            QApplication::sendEvent(view_, &ev);
            QMenu* classic = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT((classic = classicMenu()) != nullptr, 3000);
            classic->close();
        }
    }
    // the classic rows of the folder background reached through the bridge: Atualizar reloads the folder, Colar pastes what was copied
    void classicBackgroundRows() {
        QDir().mkpath(p(u"destino"_s)); touch(u"origem.txt"_s, "conteudo");
        QVERIFY(openRig(dir_.path()));
        // Atualizar: the folder starts loading again
        const auto folder = view_->folder();
        QVERIFY(folder);
        int reloads = 0;
        QObject::connect(folder.get(), &Fm::Folder::startLoading, this, [&] { ++reloads; });
        QCOMPARE(rightClick({}, {{u"Mostrar mais opções"_s}, {u"Atualizar"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(reloads >= 1, 5000);
        // Copiar (a file, classic) then Colar into a folder (classic menu of the folder): the copy appears there
        QCOMPARE(rightClick({u"origem.txt"_s}, {{u"Mostrar mais opções"_s}, {u"Copiar"_s}}), QString());
        QCOMPARE(rightClick({u"destino"_s}, {{u"Mostrar mais opções"_s}, {u"Colar"_s}}), QString());
        QTRY_VERIFY_WITH_TIMEOUT(read(p(u"destino/origem.txt"_s)) == u"conteudo"_s, 8000);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir root{u"/dev/shm/ctxrows-root-XXXXXX"_s};
    if(!root.isValid()) return 2;
    g_root = root.path();
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME"); qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray(QByteArray("unix:path=") + (g_root + u"/no-session-bus"_s).toUtf8()));
    qputenv("HOME", g_root.toUtf8());
    qputenv("XDG_CONFIG_HOME", (g_root + u"/config"_s).toUtf8());
    qputenv("XDG_DATA_HOME", (g_root + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (g_root + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (g_root + u"/state"_s).toUtf8());
    // the fake programs: they only append their arguments to a log
    QDir().mkpath(g_root + u"/data/applications"_s);
    writeScript(g_root + u"/bin/fake-open"_s, u"echo \"OPEN $@\" >> %1"_s.arg(logOf(u"open"_s)));
    writeScript(g_root + u"/bin/fake-alt"_s, u"echo \"ALT $@\" >> %1"_s.arg(logOf(u"alt"_s)));
    writeScript(g_root + u"/bin/file-roller"_s, u"echo \"ARCH $@\" >> %1"_s.arg(logOf(u"arch"_s)));
    writeScript(g_root + u"/bin/xterm"_s, u"echo \"TERM cwd=$(pwd) args=$@\" >> %1"_s.arg(logOf(u"term"_s)));
    writeScript(g_root + u"/wallbin/gsettings"_s, u"echo \"$@\" >> %1/wallbin/calls.log"_s.arg(g_root));
    qputenv("PATH", QByteArray((g_root + u"/bin:"_s).toUtf8() + qgetenv("PATH")));
    const auto desktop = [](const QString& name, const QString& exec) { return u"[Desktop Entry]\nType=Application\nName=%1\nExec=%2 %F\nMimeType=text/plain;\nTerminal=false\n"_s.arg(name, exec).toUtf8(); };
    { QFile f(g_root + u"/data/applications/ctxrowsopen.desktop"_s); if(f.open(QIODevice::WriteOnly)) f.write(desktop(u"Ctxrows open"_s, g_root + u"/bin/fake-open"_s)); }
    { QFile f(g_root + u"/data/applications/ctxrowsalt.desktop"_s); if(f.open(QIODevice::WriteOnly)) f.write(desktop(u"Ctxrows alt"_s, g_root + u"/bin/fake-alt"_s)); }
    { QFile f(g_root + u"/data/applications/mimeinfo.cache"_s); if(f.open(QIODevice::WriteOnly)) f.write("[MIME Cache]\ntext/plain=ctxrowsopen.desktop;ctxrowsalt.desktop;\n"); }   // what g_app_info_get_all_for_type reads
    { QFile f(g_root + u"/config/mimeapps.list"_s); QDir().mkpath(g_root + u"/config"_s); if(f.open(QIODevice::WriteOnly)) f.write("[Default Applications]\ntext/plain=ctxrowsopen.desktop;\n"); }
    PCManFM::Application app(argc, argv);
    app.init();
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(QStringLiteral("ctxrows-test"));
    app.settings().setTerminal(QStringLiteral("xterm"));
    Fm::FolderConfig::init((g_root + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    CtxRowsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_ctxmodernrows.moc"
