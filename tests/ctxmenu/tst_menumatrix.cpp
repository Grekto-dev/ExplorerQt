// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Which rows a right click shows, by place and by kind of item. Every menu is the REAL one: a real window (or the real Home / This PC page / navigation
// pane), a real context-menu event on the item, and the popup that opens is read (rows, order, separators, default row, greyed rows, shortcuts, submenus).
// MENUMATRIX_DUMP=<file> writes everything that was read as JSON. MENUMATRIX_BENCH=<runs> times the right click (CPU of the thread, event -> popup shown).
// Private HOME / XDG / PATH / bus; the remote folder is a local one that a fake mount table declares as a network mount, remote URIs are synthetic
// file informations (nothing is ever mounted or contacted), the drives are a fake source.
#include "application.h"
#include "explorerbreadcrumb.h"
#include "explorerchrome.h"
#include "explorercomputerpage.h"
#include "explorercontextmenu.h"
#include "explorerhomepage.h"
#include "explorerhomesource.h"
#include "explorerhomestore.h"
#include "explorersearchmodel.h"
#include "explorerwallpaper.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <QtTest>
#include <QAction>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QImage>
#include <QImageReader>
#include <QMessageBox>
#include <QPointer>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMimeData>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeView>
#include <QWidgetAction>
#include <algorithm>
#include <csignal>
#include <ctime>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/sidepane.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;
namespace ECM = PCManFM::ExplorerContextMenu;
namespace W = PCManFM::ExplorerWallpaper;

namespace {
QString g_root;
QString plain(const QString& text) { QString t = text.section(QLatin1Char('\t'), 0, 0); t.replace(u"&&"_s, u"\x01"_s); t.remove(QLatin1Char('&')); t.replace(QChar(1), QLatin1Char('&')); return t; }
void put(const QString& path, const QByteArray& data = "x", bool exec = false) {
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) qFatal("cannot write %s", qPrintable(path));
    f.write(data); f.close();
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | (exec ? QFileDevice::ExeOwner : QFileDevice::Permissions()));
}

QJsonArray rowsOf(QMenu* menu, int depth = 0) {
    QJsonArray out;
    bool sep = false;
    for(QAction* a : menu->actions()) {
        if(!a->isVisible() || qobject_cast<QWidgetAction*>(a)) continue;
        if(a->isSeparator()) { sep = !out.isEmpty(); continue; }
        QJsonObject r{{u"label"_s, plain(a->text())}};
        if(sep) r[u"sep_before"_s] = true;
        sep = false;
        if(!a->isEnabled()) r[u"disabled"_s] = true;
        if(a->font().bold()) r[u"default"_s] = true;
        if(a->isCheckable()) r[u"checked"_s] = a->isChecked();
        if(!a->icon().isNull()) r[u"icon"_s] = true;
        if(const QString sc = a->property("explorerShortcut").toString(); !sc.isEmpty()) r[u"shortcut"_s] = sc;
        if(a->menu() && depth < 2) { ECM::fillLazyMenus(a->menu()); r[u"submenu"_s] = rowsOf(a->menu(), depth + 1); }
        out << r;
    }
    return out;
}
QJsonArray iconRowOf(QMenu* menu) {
    QJsonArray out;
    for(auto* b : menu->findChildren<QToolButton*>()) if(b->objectName().startsWith(u"menu"_s)) out << b->accessibleName();
    return out;
}

// CPU time of this thread when the popup asked for it is shown (the menu is built, laid out and mapped), then the menu is closed.
class ShownAt : public QObject {
public:
    qint64 ns = 0;
    static qint64 cpu() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return qint64(t.tv_sec) * 1000000000 + t.tv_nsec; }
    bool eventFilter(QObject* o, QEvent* e) override {
        if(e->type() == QEvent::Show && !ns) if(auto* m = qobject_cast<QMenu*>(o)) { ns = cpu(); QTimer::singleShot(0, m, &QMenu::close); }
        return false;
    }
};

class HomeSource : public ExplorerHomeSource {
public:
    using ExplorerHomeSource::ExplorerHomeSource;
    ExplorerHomeSnapshot snapshot() const override {
        ExplorerHomeSnapshot s;
        const auto folder = [](const QString& dir, const QString& name, bool pinned, bool known) {
            ExplorerHomeFolder f; f.uri = QUrl::fromLocalFile(dir).toString(); f.name = name; f.iconRole = u"folder"_s; f.pinned = pinned; f.known = known; return f;
        };
        s.quick << folder(g_root + u"/Downloads"_s, u"Downloads"_s, true, true) << folder(g_root + u"/fx/Pasta"_s, u"Pasta"_s, false, false)
                << folder(g_root + u"/Documents"_s, u"Documentos"_s, true, true);
        for(const char* n : {"texto.txt", "foto.jpg", "pacote.zip"}) {
            ExplorerHomeFile f; f.name = QString::fromLatin1(n); f.uri = QUrl::fromLocalFile(g_root + u"/fx/"_s + f.name).toString(); f.location = u"fx"_s;
            f.mime = f.name.endsWith(u"txt"_s) ? u"text/plain"_s : f.name.endsWith(u"jpg"_s) ? u"image/jpeg"_s : u"application/zip"_s;
            f.accessed = QDateTime::currentDateTime(); f.size = 10;
            s.recent << f; s.favorites << f;
        }
        return s;
    }
    void refresh() override {}
};
class DriveSource : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> entries() const override {
        ExplorerDriveEntry c; c.id = u"sys"_s; c.name = u"Sistema"_s; c.label = c.name; c.kind = ExplorerDriveEntry::Fixed; c.mounted = true; c.system = true; c.uri = u"file:///"_s; c.total = 100; c.free = 50;
        ExplorerDriveEntry n; n.id = u"net"_s; n.name = u"share"_s; n.label = n.name; n.kind = ExplorerDriveEntry::Network; n.mounted = true; n.uri = QUrl::fromLocalFile(g_root + u"/rede"_s).toString(); n.canDisconnect = true;
        return {c, n};
    }
    void refresh() override {}
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
    void eject(const QString&) override {}
    void setActive(bool) override {}
};
}   // namespace

class MenuMatrixTest : public QObject {
    Q_OBJECT
    std::unique_ptr<MainWindow> w_;
    QString shown_;
    QJsonArray dump_;
    QJsonObject fixture_;
    QStringList differences_;
    int compared_ = 0;

    static QString fx(const QString& name = QString()) { return g_root + u"/fx"_s + (name.isEmpty() ? QString() : u'/' + name); }
    static Settings& settings() { return static_cast<Application*>(qApp)->settings(); }
    View* view() const { return w_ && w_->currentPage() ? qobject_cast<View*>(w_->currentPage()->folderView()) : nullptr; }

    bool openAt(const QString& uri) {
        if(w_ && shown_ == uri) return true;
        w_.reset(new MainWindow(Fm::FilePath::fromUri(uri.toUtf8().constData())));
        w_->resize(1000, 900); w_->show();
        if(!QTest::qWaitForWindowExposed(w_.get())) return false;
        shown_ = uri;
        QTest::qWait(300);
        return true;
    }
    bool openFolder(const QString& dir) {
        return openAt(QUrl::fromLocalFile(dir).toString(QUrl::FullyEncoded)) && QTest::qWaitFor([&] { return view() && view()->folderInfo() && view()->model() && view()->model()->rowCount() > 0; }, 8000);
    }
    QModelIndex rowOf(const QString& name) {
        QModelIndex out;
        QTest::qWaitFor([&] { auto* m = view()->model(); for(int i = 0; m && i < m->rowCount(); ++i) if(m->index(i, 0).data().toString() == name) { out = m->index(i, 0); return true; } return false; }, 5000);
        return out;
    }
    // Reads the first popup that opens while `open` runs (libfm runs its menus in exec()), then closes it.
    QJsonObject readPopup(const std::function<void()>& open) {
        QJsonObject got;
        QTimer poll;
        connect(&poll, &QTimer::timeout, this, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m || !got.isEmpty()) return;
            got[u"rows"_s] = rowsOf(m); got[u"icon_row"_s] = iconRowOf(m);
            got[u"look"_s] = m->objectName() == u"explorerClassicMenu"_s ? u"classic"_s : u"modern"_s;
            m->close();
        });
        poll.start(15);
        open();
        QTest::qWaitFor([&] { return !got.isEmpty(); }, 3000);
        poll.stop();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return got;
    }
    QJsonObject rightClick(const QStringList& names, bool shift) {
        auto* list = view()->childView();
        list->selectionModel()->clearSelection();
        for(const QString& n : names) {
            const QModelIndex i = rowOf(n);
            if(!i.isValid()) return {{u"error"_s, QString(u"no row "_s + n)}};
            list->selectionModel()->select(i, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        if(!names.isEmpty()) { list->scrollTo(rowOf(names.first())); QCoreApplication::processEvents(); }
        const QPoint at = names.isEmpty() ? QPoint(list->viewport()->width() - 4, list->viewport()->height() - 4) : list->visualRect(rowOf(names.first())).center();
        return readPopup([&] {
            QContextMenuEvent ev(QContextMenuEvent::Mouse, at, list->viewport()->mapToGlobal(at), shift ? Qt::ShiftModifier : Qt::NoModifier);
            QApplication::sendEvent(list->viewport(), &ev);
        });
    }
    // ---- the measured Windows menus (windows-menus.json) --------------------------------------------------------------------------------------
    static QString show(const QList<QStringList>& groups) { QStringList g; for(const QStringList& x : groups) g << x.join(u" ; "_s); return g.join(u" | "_s); }
    // A row as text: *default, ~grey, (shortcut).
    static QString cell(const QString& label, bool main, bool off, const QString& key) { return (main ? u"*"_s : QString()) + (off ? u"~"_s : QString()) + label + (key.isEmpty() ? QString() : u" ("_s + key + u')'); }
    void compareWithWindows(const QJsonObject& got) {
        const QString place = got[u"place"_s].toString(), kind = got[u"kind"_s].toString(), menu = got[u"menu"_s].toString();
        for(const QJsonValue& v : fixture_[u"cases"_s].toArray()) {
            const QJsonObject c = v.toObject();
            if(c[u"place"_s] != place || c[u"kind"_s] != kind || c[u"menu"_s] != menu) continue;
            ++compared_;
            const QJsonObject labels = fixture_[u"labels"_s].toObject(), omitted = fixture_[u"omitted"_s].toObject(), omit = c[u"omit"_s].toObject(), adapted = c[u"adapted"_s].toObject();
            const bool modern = menu == u"modern"_s, several = kind.startsWith(u"2-"_s) || kind.contains(u'+');
            QList<QStringList> want;
            QSet<QString> named;
            for(const QJsonValue& g : c[u"groups"_s].toArray()) {
                QStringList group;
                for(const QJsonValue& r : g.toArray()) {
                    const QJsonObject row = r.toObject();
                    const QString windows = row[u"t"_s].toString();
                    if(omit.contains(windows) || omitted.contains(windows)) continue;
                    QString label = labels.value(windows).toString(windows);
                    if(windows == u"Editar no Bloco de Notas"_s) { if(!c[u"text"_s].toBool()) continue; label = u"Editar no editor de texto"_s; }   // only on text (an option of the editor)
                    label = adapted[u"rename"_s].toObject().value(label).toString(label);
                    bool main = row[u"default"_s].toBool();
                    QString key = row[u"key"_s].toString();
                    if(place == u"pane"_s || (several && label == u"Copiar como caminho"_s)) key.clear();   // the key acts on the list's one selected item: not shown where it does nothing
                    const QJsonObject keys = adapted[u"key"_s].toObject();
                    if(keys.contains(label)) key = keys[label].toString();
                    if(adapted.contains(u"default"_s)) main = label == adapted[u"default"_s].toString();
                    for(const QJsonValue& extra : adapted[u"before"_s].toObject().value(label).toArray()) {
                        const QString e = extra.toString();
                        group << cell(e, adapted[u"default"_s].toString() == e, false, keys[e].toString());
                        named << e;
                    }
                    group << cell(label, main, row[u"off"_s].toBool(), key);
                    named << label;
                }
                if(!group.isEmpty()) want << group;
            }
            // our menu, without the rows the fixture lists as this application's own
            QList<QStringList> have{{}};
            for(const QJsonValue& r : got[u"rows"_s].toArray()) {
                const QJsonObject row = r.toObject();
                const QString label = row[u"label"_s].toString();
                if(row[u"sep_before"_s].toBool()) have << QStringList();
                if(fixture_[u"ours"_s].toObject().contains(label) && !named.contains(label)) { if(menu != u"shift"_s && fixture_[u"ours"_s].toObject()[label].toString().startsWith(u"only with Shift"_s)) have.last() << label + u" (only with Shift)"_s; continue; }
                if(menu == u"shift"_s && fixture_[u"ours_shift"_s].toObject().contains(label) && !named.contains(label)) continue;
                have.last() << cell(label, row[u"default"_s].toBool(), row[u"disabled"_s].toBool(), modern ? row[u"shortcut"_s].toString() : QString());
            }
            have.removeIf([](const QStringList& g) { return g.isEmpty(); });
            if(have != want) differences_ << u"%1 / %2 / %3\n   Windows: %4\n   here:    %5"_s.arg(place, kind, menu, show(want), show(have));
            if(modern) {
                QStringList icons, ours;
                for(const QJsonValue& i : c[u"icon_row"_s].toArray()) if(!omit.contains(i.toString())) icons << i.toString();
                for(const QJsonValue& i : got[u"icon_row"_s].toArray()) ours << i.toString();
                if(icons != ours) differences_ << u"%1 / %2 icon row\n   Windows: %3\n   here:    %4"_s.arg(place, kind, icons.join(u" ; "_s), ours.join(u" ; "_s));
            }
            if(got[u"look"_s].toString() != (modern ? u"modern"_s : u"classic"_s)) differences_ << u"%1 / %2 / %3: the look is %4"_s.arg(place, kind, menu, got[u"look"_s].toString());
        }
    }
    void record(const QString& place, const QString& kind, const QString& menu, QJsonObject got) {
        got[u"place"_s] = place; got[u"kind"_s] = kind; got[u"menu"_s] = menu;
        dump_ << got;
        compareWithWindows(got);
        QVERIFY2(!got.value(u"rows"_s).toArray().isEmpty(), qPrintable(u"%1 / %2 / %3: no menu %4"_s.arg(place, kind, menu, got.value(u"error"_s).toString())));
    }
    void allStyles(const QString& place, const QString& kind, const QStringList& names) {
        for(const char* menu : {"modern", "classic", "shift"}) {
            settings().setClassicContextMenu(qstrcmp(menu, "classic") == 0);
            record(place, kind, QString::fromLatin1(menu), rightClick(names, qstrcmp(menu, "shift") == 0));
        }
        settings().setClassicContextMenu(false);
    }
    static void clipboardFiles(bool full) {
        if(!full) { QApplication::clipboard()->clear(); return; }
        auto* mime = new QMimeData; mime->setUrls({QUrl::fromLocalFile(fx(u"texto.txt"_s))}); QApplication::clipboard()->setMimeData(mime);
    }
    static const QList<std::pair<QString, QStringList>>& kinds() {
        static const QList<std::pair<QString, QStringList>> k{
            {u"noext"_s, {u"semextensao"_s}}, {u"unknown"_s, {u"dados.xyzq"_s}}, {u"txt"_s, {u"texto.txt"_s}}, {u"md"_s, {u"notas.md"_s}}, {u"pdf"_s, {u"doc.pdf"_s}},
            {u"docx"_s, {u"carta.docx"_s}}, {u"xlsx"_s, {u"plan.xlsx"_s}}, {u"jpg"_s, {u"foto.jpg"_s}}, {u"png"_s, {u"imagem.png"_s}}, {u"svg"_s, {u"vetor.svg"_s}}, {u"gif"_s, {u"anima.gif"_s}}, {u"2-jpg"_s, {u"foto.jpg"_s, u"foto2.jpg"_s}},
            {u"mp3"_s, {u"som.mp3"_s}}, {u"mp4"_s, {u"video.mp4"_s}}, {u"zip"_s, {u"pacote.zip"_s}}, {u"7z"_s, {u"pacote.7z"_s}}, {u"iso"_s, {u"disco.iso"_s}},
            {u"exe"_s, {u"programa.exe"_s}}, {u"elf"_s, {u"programa"_s}}, {u"script"_s, {u"script.sh"_s}}, {u"script-noexec"_s, {u"parado.sh"_s}}, {u"html"_s, {u"pagina.html"_s}}, {u"ini"_s, {u"conf.ini"_s}},
            {u"ttf"_s, {u"fonte.ttf"_s}}, {u"lnk-file"_s, {u"atalho-arquivo"_s}}, {u"lnk-folder"_s, {u"atalho-pasta"_s}}, {u"lnk-broken"_s, {u"atalho-quebrado"_s}}, {u"folder"_s, {u"Pasta"_s}},
            {u"2-same"_s, {u"texto.txt"_s, u"texto2.txt"_s}}, {u"2-diff"_s, {u"texto.txt"_s, u"foto.jpg"_s}}, {u"folder+file"_s, {u"Pasta"_s, u"texto.txt"_s}}, {u"2-folders"_s, {u"Pasta"_s, u"Pasta2"_s}}};
        return k;
    }

private Q_SLOTS:
    void initTestCase() {
        QFile f(QStringLiteral(MENUMATRIX_FIXTURE));
        QVERIFY(f.open(QIODevice::ReadOnly));
        fixture_ = QJsonDocument::fromJson(f.readAll()).object();
        QVERIFY(fixture_[u"cases"_s].toArray().size() > 100);
        W::seams().environmentSet = true; W::seams().environment = {u"X-Cinnamon"_s, QString()};
        W::seams().schemasSet = true; W::seams().schemas = {{u"org.cinnamon.desktop.background"_s, {u"picture-uri"_s, u"picture-options"_s}}};
        W::seams().programDirectory = g_root + u"/bin"_s;
        explorerSetHomeSourceFactory([](QObject* p) -> ExplorerHomeSource* { return new HomeSource(p); });
        explorerSetComputerSourceFactory([](QObject* p) -> ExplorerComputerSource* { return new DriveSource(p); });
    }
    void cleanup() {
        settings().setClassicContextMenu(false); clipboardFiles(false);
        const QStringList found = differences_;
        differences_.clear();
        if(!found.isEmpty()) QFAIL(qPrintable(u"%1 menu(s) differ from the measured ones:\n"_s.arg(found.size()) + found.join(u'\n')));
    }
    // ---- the new rows do what they say (real right click, real click on the row) -----------------------------------------------------------------
    QString choose(const QStringList& names, const QString& label, bool classic = true) {
        settings().setClassicContextMenu(classic);
        QString seen = u"no menu"_s;
        bool clicked = false;
        QTimer poll;
        connect(&poll, &QTimer::timeout, this, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m || clicked) return;
            clicked = true; seen = u"no row "_s + label;
            for(QAction* a : m->actions()) if(!a->isSeparator() && plain(a->text()) == label) { seen.clear(); QTest::mouseClick(m, Qt::LeftButton, Qt::NoModifier, m->actionGeometry(a).center()); return; }
            m->close();
        });
        poll.start(15);
        auto* list = view()->childView();
        list->selectionModel()->clearSelection();
        for(const QString& n : names) list->selectionModel()->select(rowOf(n), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        list->scrollTo(rowOf(names.first())); QCoreApplication::processEvents();
        const QPoint at = list->visualRect(rowOf(names.first())).center();
        QContextMenuEvent ev(QContextMenuEvent::Mouse, at, list->viewport()->mapToGlobal(at));
        QApplication::sendEvent(list->viewport(), &ev);
        if(!QTest::qWaitFor([&] { return clicked; }, 3000)) return u"no menu"_s;
        QCoreApplication::processEvents();
        return seen;
    }
    static QString text(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }

    void favoritesRowPutsTheFilesInTheListOfHome() {
        QVERIFY(openFolder(fx()));
        auto* store = ExplorerHomeStore::instance();
        for(const QString& u : store->favorites()) store->removeFavorite(u);
        for(const bool classic : {true, false}) {
            QCOMPARE(choose({u"texto.txt"_s, u"foto.jpg"_s}, u"Adicionar aos Favoritos"_s, classic), QString());
            QStringList got = store->favorites(); got.sort();
            QCOMPARE(got, (QStringList{QUrl::fromLocalFile(fx(u"foto.jpg"_s)).toString(), QUrl::fromLocalFile(fx(u"texto.txt"_s)).toString()}));
            QCOMPARE(choose({u"texto.txt"_s, u"foto.jpg"_s}, u"Remover dos Favoritos"_s, classic), QString());
            QVERIFY(store->favorites().isEmpty());
        }
    }
    void fileLocationOfALinkShowsItsTarget() {
        put(g_root + u"/longe/alvo.txt"_s);
        QFile::link(g_root + u"/longe/alvo.txt"_s, fx(u"para-longe"_s)); QFile::link(u"../longe"_s, fx(u"pasta-longe"_s));
        shown_.clear();
        QVERIFY(openFolder(fx()));
        QCOMPARE(choose({u"para-longe"_s}, u"Abrir local do arquivo"_s), QString());
        const auto at = [&](const QString& dir, const QString& name) {
            return QTest::qWaitFor([&] {
                const auto sel = view() && view()->path() ? view()->selectedFiles() : Fm::FileInfoList();
                return QString::fromUtf8(w_->currentPage()->path().localPath().get()) == dir && sel.size() == 1 && sel.front()->displayName() == name;
            }, 6000);
        };
        QVERIFY2(at(g_root + u"/longe"_s, u"alvo.txt"_s), "the folder of the target opens with the target selected");
        shown_.clear();
        QVERIFY(openFolder(fx()));
        QCOMPARE(choose({u"pasta-longe"_s}, u"Abrir local de pasta"_s), QString());   // a relative link
        QVERIFY(at(g_root, u"longe"_s));
        shown_.clear();
        QVERIFY(openFolder(fx()));
        QCOMPARE(choose({u"atalho-quebrado"_s}, u"Abrir local do arquivo"_s), u"no row Abrir local do arquivo"_s);
        QFile::remove(fx(u"para-longe"_s)); QFile::remove(fx(u"pasta-longe"_s));
        shown_.clear();
    }
    void mountHandsTheImageToTheMounter() {
        QVERIFY(openFolder(fx()));
        const QString log = g_root + u"/mount.log"_s;
        put(g_root + u"/bin/gnome-disk-image-mounter"_s, u"#!/bin/sh\nfor a in \"$@\"; do echo \"$a\"; done > %1.part\nmv %1.part %1\n"_s.arg(log).toUtf8(), true);
        QCOMPARE(choose({u"disco.iso"_s}, u"Montar"_s), QString());
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(log), 5000);
        QCOMPARE(text(log), fx(u"disco.iso"_s) + u'\n');
        // no mounter installed: no row
        QVERIFY(QFile::rename(g_root + u"/bin/gnome-disk-image-mounter"_s, g_root + u"/bin/parked"_s));
        const QByteArray path = qgetenv("PATH"); qputenv("PATH", (g_root + u"/bin"_s).toUtf8());
        const QString without = choose({u"disco.iso"_s}, u"Montar"_s);
        qputenv("PATH", path); QVERIFY(QFile::rename(g_root + u"/bin/parked"_s, g_root + u"/bin/gnome-disk-image-mounter"_s));
        QCOMPARE(without, u"no row Montar"_s);
    }
    void installCopiesTheFontForThisUser() {
        QVERIFY(openFolder(fx()));
        const QString installed = g_root + u"/data/fonts/fonte.ttf"_s;
        QVERIFY(!QFile::exists(installed));
        QCOMPARE(choose({u"fonte.ttf"_s}, u"Instalar"_s), QString());
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(installed) && QFileInfo(installed).size() == 4, 8000);
        QVERIFY(QFile::exists(fx(u"fonte.ttf"_s)));
        QVERIFY(openFolder(g_root + u"/data/fonts"_s));
        QCOMPARE(choose({u"fonte.ttf"_s}, u"Instalar"_s), u"no row Instalar"_s);   // it is installed: copying it onto itself is no action
    }
    void pictureRowsOfTheClassicMenuWork() {
        QVERIFY(openFolder(fx()));
        QCOMPARE(QImage(fx(u"foto2.jpg"_s)).size(), QSize(8, 6));
        QCOMPARE(choose({u"foto2.jpg"_s}, u"Girar para a direita"_s), QString());
        QTRY_COMPARE_WITH_TIMEOUT([] { QImageReader r(fx(u"foto2.jpg"_s)); r.setAutoTransform(true); return r.read().size(); }(), QSize(6, 8), 8000);
    }
    void aShortcutThatCannotBeMadeHereGoesToTheDesktop() {
        QVERIFY(openFolder(g_root + u"/protegida"_s));
        const QString link = g_root + u"/Desktop/texto.txt - Atalho"_s;
        for(const auto answer : {QMessageBox::No, QMessageBox::Yes}) {
            QCOMPARE(choose({u"texto.txt"_s}, u"Criar atalho"_s), QString());
            QMessageBox* box = nullptr;
            QTRY_VERIFY(([&] { for(QWidget* t : QApplication::topLevelWidgets()) if(auto* b = qobject_cast<QMessageBox*>(t); b && b->isVisible() && b->objectName() == u"explorerShortcutOnDesktop"_s) box = b; return box != nullptr; }()));
            QTest::mouseClick(box->button(answer), Qt::LeftButton);
            QTRY_VERIFY(!QPointer<QMessageBox>(box) || !box->isVisible());
            QTest::qWait(50);
            QCOMPARE(QFileInfo(link).isSymLink(), answer == QMessageBox::Yes);
        }
        QCOMPARE(QFile::symLinkTarget(link), g_root + u"/protegida/texto.txt"_s);
        QFile::remove(link);
    }
    void openWithOfAnUnknownFileOpensTheChooser() {
        QVERIFY(openFolder(fx()));
        QString dialog;
        QTimer poll;
        connect(&poll, &QTimer::timeout, this, [&] { for(QWidget* d : QApplication::topLevelWidgets()) if(d->isVisible() && d->objectName() == u"explorerAppChooser"_s) { dialog = d->objectName(); d->close(); } });
        poll.start(30);
        QCOMPARE(choose({u"dados.xyzq"_s}, u"Abrir com"_s), QString());
        QTRY_VERIFY_WITH_TIMEOUT(!dialog.isEmpty(), 5000);
    }

    // Recycle Bin: only in the private session run-trashlive.sh makes (its gvfsd-trash reads the private XDG_DATA_HOME).
    void trash() {
        if(!qEnvironmentVariableIsSet("TRASHLIVE_HOME")) QSKIP("needs the private session of tests/nav/run-trashlive.sh");
        QVERIFY(qEnvironmentVariable("XDG_DATA_HOME").startsWith(qEnvironmentVariable("TRASHLIVE_HOME")));
        const QString bin = g_root + u"/data/Trash"_s;
        for(const char* n : {"texto.txt", "foto.jpg", "Pasta/x"}) {
            const QString name = QString::fromLatin1(n), top = name.section(u'/', 0, 0);
            put(bin + u"/files/"_s + name); put(bin + u"/info/"_s + top + u".trashinfo"_s, "[Trash Info]\nPath=" + (g_root + u"/fx/"_s + top).toUtf8() + "\nDeletionDate=2026-12-02T10:00:00\n");
        }
        QVERIFY(openAt(u"trash:///"_s));
        if(!QTest::qWaitFor([&] { return view() && view()->folderInfo() && view()->model() && view()->model()->rowCount() == 3; }, 10000)) QSKIP("gvfsd-trash does not answer in this session");
        for(const auto& [kind, names] : QList<std::pair<QString, QStringList>>{{u"txt"_s, {u"texto.txt"_s}}, {u"jpg"_s, {u"foto.jpg"_s}}, {u"folder"_s, {u"Pasta"_s}}, {u"2-diff"_s, {u"texto.txt"_s, u"foto.jpg"_s}}, {u"background"_s, {}}})
            allStyles(u"trash"_s, kind, names);
        // the bold row is what opening the item does: Properties, not the program of the file
        auto* list = view()->childView();
        list->selectionModel()->select(rowOf(u"texto.txt"_s), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        const auto dialog = [] { for(QWidget* t : QApplication::topLevelWidgets()) if(auto* d = qobject_cast<QDialog*>(t); d && d->isVisible()) return d; return static_cast<QDialog*>(nullptr); };
        QVERIFY(!dialog());
        list->setCurrentIndex(rowOf(u"texto.txt"_s)); list->setFocus();
        QTest::keyClick(list, Qt::Key_Return);   // the activation a double click makes too
        QTRY_VERIFY(dialog());
        QVERIFY2(dialog()->windowTitle().contains(u"Propriedades"_s) && dialog()->windowTitle().contains(u"texto.txt"_s), qPrintable(dialog()->windowTitle()));
        dialog()->close();
    }
    void cleanupTestCase() {
        w_.reset();
        if(!qApp->property("matrixPartial").toBool()) {   // every measured menu was really compared with one of ours (a renamed kind would go unnoticed)
            int expected = 0;
            for(const QJsonValue& c : fixture_[u"cases"_s].toArray()) if(c.toObject()[u"place"_s] != u"trash"_s) ++expected;
            QCOMPARE(compared_, expected);
        }
        if(const QString out = qEnvironmentVariable("MENUMATRIX_DUMP"); !out.isEmpty()) {
            QFile f(out); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QJsonDocument(dump_).toJson(QJsonDocument::Indented));
        }
    }

    void clickCost_data() { QTest::addColumn<QStringList>("names"); QTest::newRow("txt") << QStringList{u"texto.txt"_s}; QTest::newRow("jpg") << QStringList{u"foto.jpg"_s}; QTest::newRow("folder") << QStringList{u"Pasta"_s}; QTest::newRow("background") << QStringList(); }
    void clickCost() {
        const int runs = qEnvironmentVariableIntValue("MENUMATRIX_BENCH");
        if(!runs) QSKIP("set MENUMATRIX_BENCH=<runs> to time the right click");
        QFETCH(QStringList, names);
        QVERIFY(openFolder(fx()));
        auto* list = view()->childView();
        list->selectionModel()->clearSelection();
        if(!names.isEmpty()) list->selectionModel()->select(rowOf(names.first()), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        const QPoint at = names.isEmpty() ? QPoint(list->viewport()->width() - 4, list->viewport()->height() - 4) : list->visualRect(rowOf(names.first())).center();
        QTest::qWait(400);
        for(const bool classic : {true, false}) {
            settings().setClassicContextMenu(classic);
            QList<qint64> t;
            for(int i = 0; i < runs + 3; ++i) {
                ShownAt shown; qApp->installEventFilter(&shown);
                QContextMenuEvent ev(QContextMenuEvent::Mouse, at, list->viewport()->mapToGlobal(at));
                const qint64 from = ShownAt::cpu();
                QApplication::sendEvent(list->viewport(), &ev);
                qApp->removeEventFilter(&shown);
                QCoreApplication::processEvents();
                if(i >= 3) t << (shown.ns - from) / 1000;   // the first ones fill the caches
            }
            std::sort(t.begin(), t.end());
            qInfo("CLICKCOST %s %s: median %lld us, min %lld us", QTest::currentDataTag(), classic ? "classic" : "modern", t[t.size() / 2], t[0]);
        }
    }

    void folder() {
        QVERIFY(openFolder(fx()));
        for(const auto& [kind, names] : kinds()) allStyles(u"folder"_s, kind, names);
        clipboardFiles(true);
        allStyles(u"folder"_s, u"folder/clipboard"_s, {u"Pasta"_s});
        allStyles(u"folder"_s, u"background/clipboard"_s, {});
        clipboardFiles(false);
        allStyles(u"folder"_s, u"background"_s, {});
    }
    void readOnlyFolder() {
        QVERIFY(openFolder(g_root + u"/protegida"_s));
        for(const auto& [kind, names] : QList<std::pair<QString, QStringList>>{{u"txt"_s, {u"texto.txt"_s}}, {u"folder"_s, {u"Sub"_s}}, {u"background"_s, {}}}) allStyles(u"readonly"_s, kind, names);
    }
    void remoteFolder() {
        QVERIFY(openFolder(g_root + u"/rede"_s));
        for(const auto& [kind, names] : QList<std::pair<QString, QStringList>>{{u"txt"_s, {u"texto.txt"_s}}, {u"jpg"_s, {u"foto.jpg"_s}}, {u"folder"_s, {u"Sub"_s}}, {u"folder+file"_s, {u"Sub"_s, u"texto.txt"_s}}, {u"background"_s, {}}})
            allStyles(u"network"_s, kind, names);
    }
    void searchResults() {
        QVERIFY(openFolder(fx()));
        auto* box = w_->findChild<QLineEdit*>(u"explorerSearch"_s);
        QVERIFY(box);
        box->setFocus(); box->setText(u"achar"_s); Q_EMIT box->textEdited(box->text());
        QTRY_VERIFY_WITH_TIMEOUT(w_->currentPage()->searchActive() && w_->currentPage()->searchSession()->finished() && view()->model()->rowCount() >= 3, 10000);
        for(const auto& [kind, names] : QList<std::pair<QString, QStringList>>{{u"txt"_s, {u"achar.txt"_s}}, {u"jpg"_s, {u"achar.jpg"_s}}, {u"folder"_s, {u"achar pasta"_s}}, {u"2-diff"_s, {u"achar.txt"_s, u"achar.jpg"_s}}, {u"folder+file"_s, {u"achar pasta"_s, u"achar.txt"_s}}, {u"background"_s, {}}})
            allStyles(u"search"_s, kind, names);
        shown_.clear();
    }
    void home() {
        QVERIFY(openAt(u"home:///"_s));
        auto* page = w_->findChild<ExplorerHomePage*>();
        QVERIFY(page && page->tileCount() == 3 && page->rowCount() == 3);
        const auto click = [&](const QPoint& at, bool shift) {
            return readPopup([&] { QContextMenuEvent ev(QContextMenuEvent::Mouse, at, page->viewport()->mapToGlobal(at), shift ? Qt::ShiftModifier : Qt::NoModifier); QApplication::sendEvent(page->viewport(), &ev); });
        };
        const auto at = [&](const QString& kind, const QPoint& p) {
            for(const char* menu : {"modern", "classic", "shift"}) {
                settings().setClassicContextMenu(qstrcmp(menu, "classic") == 0);
                record(u"home"_s, kind, QString::fromLatin1(menu), click(p, qstrcmp(menu, "shift") == 0));
            }
            settings().setClassicContextMenu(false);
        };
        at(u"tile-known"_s, page->tilePlateRect(0).center());
        at(u"tile-frequent"_s, page->tilePlateRect(1).center());
        at(u"recent-txt"_s, page->rowPlateRect(0).center());
        at(u"recent-jpg"_s, page->rowPlateRect(1).center());
        at(u"recent-zip"_s, page->rowPlateRect(2).center());
        const auto two = [&](const QString& kind, const QRect& a, const QRect& b) {
            QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, a.center());
            QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::ControlModifier, b.center());
            QCOMPARE(page->selectedCount(), 2);
            at(kind, b.center());
        };
        two(u"2-recent"_s, page->rowPlateRect(0), page->rowPlateRect(1));
        two(u"2-tiles"_s, page->tilePlateRect(0), page->tilePlateRect(2));
        at(u"background"_s, QPoint(page->viewport()->width() / 2, page->viewport()->height() - 6));
        page->setPill(ExplorerHomePage::Pill::Favorites);
        ExplorerHomeStore::instance()->addFavorite(QUrl::fromLocalFile(g_root + u"/fx/texto.txt"_s).toString());
        at(u"favorite-txt"_s, page->rowPlateRect(0).center());
    }
    // The row of a recent file goes through the page only: with libfm's own handler still on it the program would start twice.
    void openOnHomeStartsTheProgramOnce() {
        QVERIFY(openAt(u"home:///"_s));
        auto* page = w_->findChild<ExplorerHomePage*>();
        QVERIFY(page);
        page->setPill(ExplorerHomePage::Pill::Recent);
        QTRY_VERIFY(page->rowCount() > 0);
        const QString log = g_root + u"/editor.log"_s;
        QFile old(g_root + u"/bin/editor"_s);
        QVERIFY(old.open(QIODevice::ReadOnly));
        const QByteArray script = old.readAll();
        old.close();
        put(old.fileName(), u"#!/bin/sh\necho \"$1\" >> %1\n"_s.arg(log).toUtf8(), true);
        for(const bool classic : {true, false}) {
            QFile::remove(log);
            settings().setClassicContextMenu(classic);
            const QPoint at = page->rowPlateRect(0).center();
            QContextMenuEvent ev(QContextMenuEvent::Mouse, at, page->viewport()->mapToGlobal(at));
            QApplication::sendEvent(page->viewport(), &ev);
            QMenu* m = nullptr;
            QTRY_VERIFY((m = qobject_cast<QMenu*>(QApplication::activePopupWidget())));
            QAction* open = nullptr;
            for(QAction* a : m->actions()) if(plain(a->text()) == u"Abrir"_s) open = a;
            QVERIFY(open);
            QTest::mouseClick(m, Qt::LeftButton, Qt::NoModifier, m->actionGeometry(open).center());
            QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(log), 5000);
            QTest::qWait(700);   // time for a second one
            QCOMPARE(text(log), fx(u"texto.txt"_s) + u'\n');
            // The menu may be gone before a second handler runs, which hides it: with the page silent, nobody else may open the file.
            QFile::remove(log);
            QScopedPointer<QMenu> quiet(page->buildContextMenu(ExplorerHomePage::rowKey(page->rowUris().first()), classic, false));
            QAction* row = nullptr;
            for(QAction* a : quiet->actions()) if(a->objectName() == u"explorerHomeOpen"_s) row = a;
            QVERIFY(row);
            {
                const QSignalBlocker silent(page);
                row->trigger();
                QTest::qWait(700);
            }
            QVERIFY2(!QFile::exists(log), "libfm's own Open handler is still on the row");
        }
        put(old.fileName(), script, true);
    }
    void computer() {
        QVERIFY(openAt(u"computer:///"_s));
        auto* page = w_->findChild<ExplorerComputerPage*>();
        QVERIFY(page);
        QTRY_VERIFY(page->tileRect(u"net"_s).isValid());
        for(const char* id : {"sys", "net", ""}) for(const char* menu : {"modern", "classic", "shift"}) {
            settings().setClassicContextMenu(qstrcmp(menu, "classic") == 0);
            const QPoint p = *id ? page->tileRect(QString::fromLatin1(id)).center() : QPoint(page->viewport()->width() - 6, page->viewport()->height() - 6);
            record(u"computer"_s, *id ? QString::fromLatin1(id) : u"background"_s, QString::fromLatin1(menu), readPopup([&] {
                QContextMenuEvent ev(QContextMenuEvent::Mouse, p, page->viewport()->mapToGlobal(p), qstrcmp(menu, "shift") == 0 ? Qt::ShiftModifier : Qt::NoModifier);
                QApplication::sendEvent(page->viewport(), &ev);
            }));
        }
    }
    void navigationPane() {
        QVERIFY(openFolder(fx()));
        QTreeView* tree = nullptr;
        for(auto* t : w_->findChildren<QTreeView*>()) if(t->isVisible() && t != view()->childView()) tree = t;
        QVERIFY(tree);
        const std::function<QModelIndex(const QString&, const QModelIndex&)> find = [&](const QString& name, const QModelIndex& parent) {
            for(int i = 0; i < tree->model()->rowCount(parent); ++i) {
                const QModelIndex c = tree->model()->index(i, 0, parent);
                if(c.data().toString() == name) return c;
                if(const QModelIndex d = find(name, c); d.isValid()) return d;
            }
            return QModelIndex();
        };
        for(const char* name : {"Início", "Downloads", "Este Computador", "Rede", ""}) for(const char* style : {"modern", "classic", "shift"}) {
            const bool shift = qstrcmp(style, "shift") == 0;
            settings().setClassicContextMenu(qstrcmp(style, "classic") == 0);
            const QModelIndex i = *name ? find(QString::fromUtf8(name), QModelIndex()) : QModelIndex();
            if(*name && !i.isValid()) { qWarning("no pane row %s", name); continue; }
            const QPoint p = *name ? QPoint(60, tree->visualRect(i).bottom() - 12) : QPoint(60, tree->viewport()->height() - 4);
            record(u"pane"_s, *name ? QString::fromUtf8(name) : u"background"_s, QString::fromLatin1(style), readPopup([&] {
                QContextMenuEvent ev(QContextMenuEvent::Mouse, p, tree->viewport()->mapToGlobal(p), shift ? Qt::ShiftModifier : Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(), &ev);
            }));
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir root{u"/dev/shm/menumatrix-XXXXXX"_s};
    if(!root.isValid()) return 2;
    const QString bin = qEnvironmentVariable("TRASHLIVE_HOME");
    g_root = bin.isEmpty() ? root.path() : bin;
    const auto set = [](const char* name, const QString& value) { qputenv(name, value.toUtf8()); };
    set("QT_QPA_PLATFORMTHEME", QString());
    qunsetenv("GTK_THEME"); qunsetenv("QT_STYLE_OVERRIDE");
    if(bin.isEmpty()) set("DBUS_SESSION_BUS_ADDRESS", u"unix:path="_s + g_root + u"/no-session-bus"_s);
    set("HOME", g_root);
    set("XDG_CONFIG_HOME", g_root + u"/config"_s); set("XDG_DATA_HOME", g_root + u"/data"_s); set("XDG_CACHE_HOME", g_root + u"/cache"_s); set("XDG_STATE_HOME", g_root + u"/state"_s);
    set("XDG_DATA_DIRS", g_root + u"/share"_s);   // the types of the system, the applications of the test only
    set("EXPLORERQT_LANG", u"pt_BR"_s);
    QDir().mkpath(g_root + u"/share"_s);
    QFile::link(u"/usr/share/mime"_s, g_root + u"/share/mime"_s);
    for(const char* d : {"Desktop", "Documents", "Downloads", "Pictures", "Music", "Videos", "fx/Pasta", "fx/Pasta2", "fx/achar pasta", "rede/Sub", "protegida/Sub", "config", "data/applications"}) QDir().mkpath(g_root + u'/' + QString::fromLatin1(d));
    for(const char* p : {"editor", "viewer", "xterm", "file-roller", "gsettings", "fc-cache", "gnome-disk-image-mounter", "udisksctl"}) put(g_root + u"/bin/"_s + QString::fromLatin1(p), "#!/bin/sh\nexit 0\n", true);
    qputenv("PATH", QByteArray((g_root + u"/bin:"_s).toUtf8() + qgetenv("PATH")));
    const auto app = [](const char* id, const QString& name, const QString& prog, const QString& mimes) {
        put(g_root + u"/data/applications/"_s + QString::fromLatin1(id), u"[Desktop Entry]\nType=Application\nName=%1\nExec=%2/bin/%3 %F\nMimeType=%4\n"_s.arg(name, g_root, prog, mimes).toUtf8());
    };
    app("mx-editor.desktop", u"Editor"_s, u"editor"_s, u"text/plain;"_s);
    app("mx-viewer.desktop", u"Visor"_s, u"viewer"_s, u"image/jpeg;image/png;image/gif;image/svg+xml;audio/mpeg;video/mp4;application/pdf;application/zip;application/x-7z-compressed;application/vnd.efi.iso;application/x-cd-image;font/ttf;"_s);
    put(g_root + u"/data/applications/mimeinfo.cache"_s, "[MIME Cache]\ntext/plain=mx-editor.desktop;\nimage/jpeg=mx-viewer.desktop;\nimage/png=mx-viewer.desktop;\nimage/gif=mx-viewer.desktop;\nimage/svg+xml=mx-viewer.desktop;\naudio/mpeg=mx-viewer.desktop;\nvideo/mp4=mx-viewer.desktop;\napplication/pdf=mx-viewer.desktop;\napplication/zip=mx-viewer.desktop;\napplication/x-7z-compressed=mx-viewer.desktop;\napplication/vnd.efi.iso=mx-viewer.desktop;\napplication/x-cd-image=mx-viewer.desktop;\nfont/ttf=mx-viewer.desktop;\n");
    put(g_root + u"/config/mimeapps.list"_s, "[Default Applications]\ntext/plain=mx-editor.desktop;\n");
    // the files, one per kind
    const QString fx = g_root + u"/fx/"_s;
    for(const char* n : {"semextensao", "texto.txt", "texto2.txt", "notas.md", "conf.ini", "achar.txt"}) put(fx + QString::fromLatin1(n), "texto\n");
    put(fx + u"dados.xyzq"_s, QByteArray("\x00\x01\x02\xff\xfe\x00", 6));
    put(fx + u"doc.pdf"_s, "%PDF-1.4\n"); put(fx + u"carta.docx"_s, "PK\x03\x04"); put(fx + u"plan.xlsx"_s, "PK\x03\x04");
    { QImage im(8, 6, QImage::Format_RGB32); im.fill(Qt::red); for(const char* n : {"foto.jpg", "foto2.jpg", "imagem.png", "achar.jpg"}) im.save(fx + QString::fromLatin1(n)); put(fx + u"anima.gif"_s, QByteArray("GIF89a\x01\0\x01\0\0\0\0;", 14)); im.save(g_root + u"/rede/foto.jpg"_s); }
    put(fx + u"vetor.svg"_s, "<svg xmlns=\"http://www.w3.org/2000/svg\"/>"); put(fx + u"som.mp3"_s, "ID3"); put(fx + u"video.mp4"_s, QByteArray("\0\0\0\x18" "ftypmp42", 12));
    put(fx + u"pacote.zip"_s, QByteArray("PK\x05\x06", 4) + QByteArray(18, '\0')); put(fx + u"pacote.7z"_s, "7z\xBC\xAF\x27\x1C"); put(fx + u"disco.iso"_s); put(fx + u"programa.exe"_s, "MZ");
    put(fx + u"programa"_s, QByteArray("\x7f" "ELF\x02\x01\x01\0\0\0\0\0\0\0\0\0\x02\0\x3e\0", 20), true);
    put(fx + u"script.sh"_s, "#!/bin/sh\n", true); put(fx + u"parado.sh"_s, "#!/bin/sh\n"); put(fx + u"pagina.html"_s, "<html></html>"); put(fx + u"fonte.ttf"_s, QByteArray("\0\1\0\0", 4));
    QFile::link(fx + u"texto.txt"_s, fx + u"atalho-arquivo"_s); QFile::link(fx + u"Pasta"_s, fx + u"atalho-pasta"_s); QFile::link(fx + u"nao-existe"_s, fx + u"atalho-quebrado"_s);
    put(g_root + u"/rede/texto.txt"_s); put(g_root + u"/protegida/texto.txt"_s);
    QFile::setPermissions(g_root + u"/protegida"_s, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    CrumbIO::setMountInfoForTests(u"1 0 0:1 / / rw - ext4 /dev/x rw\n2 1 0:2 / %1/rede rw - cifs //server/share rw\n"_s.arg(g_root).toUtf8());
    CrumbIO::setDecisionMaxAgeForTests(600000);
    int rc = 0;
    {
        Application a(argc, argv);
        a.init();
        std::signal(SIGTERM, SIG_DFL);
        a.settings().load(u"menumatrix"_s);
        a.settings().setTerminal(u"xterm"_s);
        Fm::FolderConfig::init((g_root + u"/folders.conf"_s).toUtf8().constData());
        a.setQuitOnLastWindowClosed(false);
        CrumbIO::refreshMountTableNowForTests();
        a.setProperty("matrixPartial", argc > 1 && argv[1][0] != '-');
        MenuMatrixTest t;
        rc = QTest::qExec(&t, argc, argv);
    }
    QFile::setPermissions(g_root + u"/protegida"_s, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return rc;
}
#include "tst_menumatrix.moc"
