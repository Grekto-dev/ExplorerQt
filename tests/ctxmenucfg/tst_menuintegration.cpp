// SPDX-License-Identifier: GPL-2.0-or-later
// Context-menu customisation reaching the REAL menus: a MainWindow, libfm builds the file/folder menus, the classic and the Windows 11 style
// are both customised; standard entries stay whatever the configuration says; custom commands run with the real selection.
#include "application.h"
#include "explorercontextmenu.h"
#include "explorermenuconfig.h"
#include "explorermenuengine.h"
#include "explorermenustore.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/core/gioptrs.h>
#include <QElapsedTimer>
#include <gio/gio.h>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <functional>

using namespace PCManFM;
namespace EMC = PCManFM::ExplorerMenuConfig;
using EMC::Entry;
using EMC::Kind;

namespace {
QString S(const char* s) { return QString::fromUtf8(s); }
QString plain(QString s) { return s.remove(QLatin1Char('&')); }
Entry custom(const QString& id, const QString& label, const QString& program, const QStringList& args = {}) {
    Entry e; e.id = id; e.kind = Kind::Custom; e.label = label; e.command.program = program; e.command.args = args; return e;
}
}  // namespace

class MenuIntegrationTest : public QObject {
    Q_OBJECT
    static Application* app() { return static_cast<Application*>(qApp); }
    static Settings& settings() { return app()->settings(); }
    static Fm::FilePath path(const QString& name) { return Fm::FilePath::fromLocalPath(name.toUtf8().constData()); }
    static QModelIndex childIndex(TabPage* page, const QString& name) {
        const auto* model = page->folderView()->model();
        for(int i = 0; i < model->rowCount(); ++i)
            if(model->index(i, 0).data().toString() == name) return model->index(i, 0);
        return {};
    }
    // Real right click; `inspect` runs while the popup is up, then the menu is closed.
    static void rightClick(MainWindow& w, const QStringList& names, const std::function<void(QMenu*)>& inspect) {
        auto* page = w.currentPage();
        auto* fv = page->folderView();
        auto* cv = fv->childView();
        QPoint vp;
        if(!names.isEmpty()) {
            QTRY_VERIFY(childIndex(page, names.first()).isValid());
            const auto idx = childIndex(page, names.first());
            cv->clearSelection();
            cv->setCurrentIndex(idx);
            for(int i = 1; i < names.size(); ++i) {
                QTRY_VERIFY(childIndex(page, names.at(i)).isValid());
                cv->selectionModel()->select(childIndex(page, names.at(i)), QItemSelectionModel::Select | QItemSelectionModel::Rows);
            }
            vp = cv->visualRect(idx).center();
        } else {
            cv->clearSelection();
            vp = QPoint(cv->viewport()->width() - 6, cv->viewport()->height() - 6);
        }
        QTRY_VERIFY(fv->folderInfo());
        bool got = false;
        QTimer poll;
        poll.setInterval(10);
        QObject::connect(&poll, &QTimer::timeout, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m || !m->isVisible()) return;
            poll.stop();
            got = true;
            inspect(m);
            if(m->isVisible()) m->close();
        });
        QTimer guard;
        guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, [&] { if(auto* m = QApplication::activePopupWidget()) m->close(); });
        guard.start(8000);
        poll.start();
        const QPoint pos = cv->viewport()->mapTo(fv, vp);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, fv->mapToGlobal(pos));
        QApplication::sendEvent(fv, &ev);
        QVERIFY2(got, "no popup menu appeared on right click");
    }
    static QStringList texts(QMenu* m) {
        QStringList out;
        for(QAction* a : m->actions()) { if(a->isVisible()) out << (a->isSeparator() ? S("-") : plain(a->text())); }
        return out;
    }
    static QAction* find(QMenu* m, const QString& text) {
        for(QAction* a : m->actions()) if(plain(a->text()) == text) return a;
        return nullptr;
    }
    static QStringList withoutCustom(const QStringList& t, const QStringList& customLabels) {
        QStringList out = t;
        for(const auto& c : customLabels) out.removeAll(c);
        return out;
    }
    QTemporaryDir* root_ = nullptr;
    QString proof_;
    QString recorder_;
    void store(const EMC::Config& c) { QVERIFY(ExplorerMenuStore::setCurrent(c)); }
    EMC::Config withItem(const QList<Entry>& more, int at = -1) {
        EMC::Config c = EMC::defaultConfig();
        if(at < 0) c.item += more; else for(int i = 0; i < more.size(); ++i) c.item.insert(at + i, more.at(i));
        return c;
    }
    int posAfter(const EMC::Config& c, const QString& id) { for(int i = 0; i < c.item.size(); ++i) if(c.item.at(i).id == id) return i + 1; return -1; }

private Q_SLOTS:
    void init() {
        ExplorerMenuStore::setFilePathOverride(QString());   // the real path logic: <config>/<profile>/context-menu.json
        QFile::remove(settings().profileDir(QStringLiteral("ctx-cfg-test")) + QStringLiteral("/settings.conf"));
        QFile::remove(ExplorerMenuStore::filePath());
        QFile::remove(ExplorerMenuStore::filePath() + QStringLiteral(".bak"));
        ExplorerMenuStore::invalidate();
        settings().load(QStringLiteral("ctx-cfg-test"));
        settings().setTerminal(QStringLiteral("xterm"));
        root_ = new QTemporaryDir;
        QVERIFY(root_->isValid());
        QVERIFY(QDir(root_->path()).mkdir(QStringLiteral("Documentos")));
        const auto blob = [&](const char* name, const QByteArray& bytes) { QFile b(root_->filePath(S(name))); QVERIFY(b.open(QIODevice::WriteOnly)); b.write(bytes); b.close(); };
        blob("a.txt", "hello");
        blob("b.txt", "world");
        blob("foto.png", QByteArray::fromBase64("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGP4//8/AwAI/AL+p5hKigAAAABJRU5ErkJggg=="));
        blob("pacote.zip", QByteArray("PK\x05\x06\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 22));
        proof_ = root_->filePath(QStringLiteral("proof.args"));
        recorder_ = root_->filePath(QStringLiteral("rec.sh"));
        QFile r(recorder_);
        QVERIFY(r.open(QIODevice::WriteOnly));
        r.write(QStringLiteral("#!/bin/sh\nprintf '%s\\0' \"$@\" > '%1.tmp'\nmv '%1.tmp' '%1'\n").arg(proof_).toUtf8());
        r.close();
        QFile::setPermissions(recorder_, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Eng_setup();
    }
    void Eng_setup() { ExplorerMenuEngine::setErrorSink([this](const QString& t, const QString& m) { errors_ << t + S(" | ") + m; }); errors_.clear(); }
    void cleanup() { delete root_; root_ = nullptr; ExplorerMenuStore::setFilePathOverride(QString()); QFile::remove(ExplorerMenuStore::filePath()); ExplorerMenuStore::invalidate(); }


    // ---- the cost of customising a menu (security review: every right click built a MIME context for every selected file) --------
    static Fm::FileInfoList syntheticFiles(int n) {
        Fm::FileInfoList list;
        list.reserve(n);
        for(int i = 0; i < n; ++i) {
            const QByteArray name = "arquivo-sintetico-numero-" + QByteArray::number(i) + ".txt";
            Fm::GFileInfoPtr gi(g_file_info_new(), false);
            g_file_info_set_name(gi.get(), name.constData());
            g_file_info_set_display_name(gi.get(), name.constData());
            g_file_info_set_file_type(gi.get(), G_FILE_TYPE_REGULAR);
            g_file_info_set_content_type(gi.get(), "text/plain");
            g_file_info_set_size(gi.get(), 10);
            list.push_back(std::make_shared<Fm::FileInfo>(gi, Fm::FilePath::fromLocalPath(QByteArray("/tmp/w5x-synthetic/" + name).constData()), Fm::FilePath::fromLocalPath("/tmp/w5x-synthetic")));
        }
        return list;
    }
    static ExplorerContextMenu::FileMenuParts noParts() { return {}; }

    void theFactoryConfigurationBuildsNoContextAtAll() {
        // No custom entry and the factory order: the customisation has nothing to do, so it must not even turn the selection into model items
        // (a MIME database lookup per file on every right click). A real right click on three files:
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        ExplorerContextMenu::resetCustomizationStats();
        rightClick(w, {S("a.txt"), S("b.txt"), S("foto.png")}, [&](QMenu* m) { QVERIFY(find(m, S("Propriedades"))); });
        const auto st = ExplorerContextMenu::customizationStats();
        QCOMPARE(st.itemsBuilt, 0);
        QCOMPARE(st.mimeLookups, 0);
        QVERIFY2(st.menusSkipped >= 1, "the menu was customised although nothing is configured");
        // the same on the modern menu
        settings().setClassicContextMenu(false);
        ExplorerContextMenu::resetCustomizationStats();
        rightClick(w, {S("a.txt"), S("b.txt")}, [&](QMenu* m) { QVERIFY(m->separatorsCollapsible()); QVERIFY(!m->actions().isEmpty()); });
        QCOMPARE(ExplorerContextMenu::customizationStats().itemsBuilt, 0);
    }
    void aHugeSelectionDoesNotFreezeTheMenu() {
        EMC::Entry byName = custom(S("custom.name"), S("Por nome"), recorder_);
        byName.filter.include = {S("*.txt")};
        EMC::Entry byMime = custom(S("custom.mime"), S("Por tipo"), recorder_);
        byMime.filter.include = {S("text/*")};
        store(withItem({byName, byMime}));
        const auto build = [&](int n, bool* sawName, bool* sawMime) {
            const Fm::FileInfoList files = syntheticFiles(n);
            Fm::FileMenu menu(files, files.front(), Fm::FilePath::fromLocalPath("/tmp/w5x-synthetic"));
            ExplorerContextMenu::resetCustomizationStats();
            QElapsedTimer t;
            t.start();
            ExplorerContextMenu::customizeModernFileMenu(&menu, noParts());
            const qint64 ms = t.elapsed();
            *sawName = false; *sawMime = false;
            for(QAction* a : menu.actions()) { *sawName = *sawName || a->text() == S("Por nome"); *sawMime = *sawMime || a->text() == S("Por tipo"); }
            return ms;
        };
        bool name = false, mime = false;
        // 50 thousand files: the menu is built in a blink (a per-file context would take seconds); custom entries - which would need every
        // file looked at - are left out and the standard menu stays complete
        const qint64 big = build(50000, &name, &mime);
        const auto st = ExplorerContextMenu::customizationStats();
        QVERIFY2(big < 400, qPrintable(QStringLiteral("customising a 50000-file selection took %1 ms").arg(big)));
        QVERIFY2(st.itemsBuilt <= 5000, qPrintable(QStringLiteral("%1 items built").arg(st.itemsBuilt)));
        QVERIFY(!name && !mime);
        // a few thousand files are still evaluated, each MIME type looked up once (not once per file)
        const qint64 mid = build(3000, &name, &mime);
        const auto st2 = ExplorerContextMenu::customizationStats();
        QVERIFY2(mid < 1500, qPrintable(QStringLiteral("customising a 3000-file selection took %1 ms").arg(mid)));
        QVERIFY(name && mime);
        QVERIFY2(st2.mimeLookups <= 5, qPrintable(QStringLiteral("%1 MIME lookups for one MIME type").arg(st2.mimeLookups)));
        // only names are asked for: no MIME work at all
        store(withItem({byName}));
        build(3000, &name, &mime);
        QVERIFY(name);
        QCOMPARE(ExplorerContextMenu::customizationStats().mimeLookups, 0);
    }
    void classicFileMenuGetsCustomEntriesAndKeepsEveryStandardOne() {
        settings().setClassicContextMenu(true);
        // baseline: the factory configuration
        QStringList baseline;
        { MainWindow w(path(root_->path())); w.show(); rightClick(w, {S("foto.png")}, [&](QMenu* m) { baseline = texts(m); }); }
        QVERIFY(baseline.contains(S("Abrir")) && baseline.contains(S("Propriedades")));
        Entry png = custom(S("custom.png"), S("Registrar &imagem"), recorder_, {S("%n"), S("%F")});
        png.filter.include = {S("image/*")};
        Entry sub; sub.id = S("custom.sub"); sub.kind = Kind::Submenu; sub.label = S("Ferramentas");
        Entry txtOnly = custom(S("custom.txt"), S("Só texto"), recorder_); txtOnly.filter.include = {S("text/*")};
        sub.children = {custom(S("custom.k1"), S("Filho 1"), recorder_), txtOnly};
        const EMC::Config c = withItem({png, sub}, posAfter(EMC::defaultConfig(), S("copyPath")));
        store(c);
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, {S("foto.png")}, [&](QMenu* m) {
            const QStringList t = texts(m);
            QVERIFY2(t.contains(S("Registrar imagem")), qPrintable(t.join(S(" | "))));
            QVERIFY(t.contains(S("Ferramentas")));
            QCOMPARE(withoutCustom(t, {S("Registrar imagem"), S("Ferramentas")}), baseline);   // everything else exactly as before
            QAction* sub = find(m, S("Ferramentas"));
            QVERIFY(sub && sub->menu());
            QCOMPARE(texts(sub->menu()), (QStringList{S("Filho 1")}));                    // the text-only child is filtered out for a png
            QCOMPARE(m->objectName(), S("explorerClassicMenu"));                          // same classic style
            QVERIFY(sub->menu()->styleSheet().contains(S("QMenu")) || m->styleSheet().contains(S("QMenu")));
            QCOMPARE(t.indexOf(S("Registrar imagem")), t.indexOf(S("Copiar como caminho")) + 1);
        });
        // a text file: the image entry is gone, the submenu shows the text child
        rightClick(w, {S("a.txt")}, [&](QMenu* m) {
            const QStringList t = texts(m);
            QVERIFY(!t.contains(S("Registrar imagem")));
            QVERIFY(t.contains(S("Ferramentas")));
            QAction* s = find(m, S("Ferramentas"));
            QCOMPARE(texts(s->menu()), (QStringList{S("Filho 1"), S("Só texto")}));
        });
        // nothing ran while the menus were built and shown
        QVERIFY(!QFile::exists(proof_));
    }
    void clickingACustomEntryRunsItWithTheRealSelection() {
        settings().setClassicContextMenu(true);
        Entry e = custom(S("custom.run"), S("Registrar"), recorder_, {S("--n"), S("%N"), S("--f"), S("%F"), S("--d=%d")});
        e.filter.minSelected = 2;
        store(withItem({e}));
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, {S("a.txt"), S("b.txt")}, [&](QMenu* m) {
            QAction* a = find(m, S("Registrar"));
            QVERIFY(a);
            QVERIFY(!QFile::exists(proof_));
            a->trigger();
        });
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(proof_), 5000);
        QFile f(proof_);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QStringList got;
        for(const QByteArray& p : f.readAll().split('\0')) if(!p.isEmpty()) got << QString::fromUtf8(p);
        QCOMPARE(got.mid(0, 1), (QStringList{S("--n")}));
        QVERIFY2(got.contains(S("./a.txt")) && got.contains(S("./b.txt")), qPrintable(got.join(QLatin1Char('|'))));   // names travel as ./name
        QVERIFY(got.contains(root_->filePath(S("a.txt"))) && got.contains(root_->filePath(S("b.txt"))));
        QVERIFY(got.contains(S("--d=") + root_->path()));
        // a single selection does not show a "2 or more" entry
        rightClick(w, {S("a.txt")}, [&](QMenu* m) { QVERIFY(!find(m, S("Registrar"))); });
        QVERIFY(errors_.isEmpty());
    }
    void aHostileConfigurationCannotRemoveAStandardEntryFromTheRealMenu() {
        settings().setClassicContextMenu(true);
        QStringList baseline;
        { MainWindow w(path(root_->path())); w.show(); rightClick(w, {S("foto.png")}, [&](QMenu* m) { baseline = texts(m); }); }
        // the file on disk is edited by hand: no standard entry but one, a foreign id, a duplicate, one nested in a submenu
        QFile f(ExplorerMenuStore::filePath());
        QVERIFY(QDir().mkpath(QFileInfo(f).absolutePath()));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"schemaVersion":1,"menus":{"item":[
            {"id":"properties","type":"builtin"},
            {"id":"custom.s","type":"submenu","label":"Esconde","children":[{"id":"open","type":"builtin"},{"id":"rename","type":"builtin"}]},
            {"id":"properties","type":"builtin"},
            {"id":"custom.x","type":"custom","label":"Meu","command":{"program":"true"}}]}})");
        f.close();
        ExplorerMenuStore::invalidate();
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, {S("foto.png")}, [&](QMenu* m) {
            const QStringList t = texts(m);
            // the document is invalid (duplicate / nested standard entries): the factory menu is used, and nothing is lost
            for(const QString& item : baseline) if(item != S("-")) QVERIFY2(t.contains(item), qPrintable(item));
        });
        QVERIFY(ExplorerMenuStore::currentFileCorrupt());
        // a VALID document with a user order (everything reversed: Properties first) and one custom entry customises the real menu
        EMC::Config reversed = EMC::defaultConfig();
        std::reverse(reversed.item.begin(), reversed.item.end());
        reversed.item.push_back(custom(S("custom.x"), S("Meu"), S("true")));
        ExplorerMenuStore::setCurrent(reversed);
        rightClick(w, {S("foto.png")}, [&](QMenu* m) {
            const QStringList t = texts(m);
            for(const QString& item : baseline) if(item != S("-")) QVERIFY2(t.contains(item), qPrintable(item));
            QVERIFY(t.contains(S("Meu")));
            QCOMPARE(t.first(), S("Propriedades"));
            QVERIFY(t.indexOf(S("Renomear")) < t.indexOf(S("Excluir")));
            QVERIFY(t.indexOf(S("Abrir")) > t.indexOf(S("Copiar como caminho")));
        });
        // and a valid document that simply lacks standard entries is repaired: they come back in their factory order around what it lists
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(R"({"schemaVersion":1,"menus":{"item":[{"id":"properties","type":"builtin"},{"id":"custom.x","type":"custom","label":"Meu","command":{"program":"true"}}]}})");
        f.close();
        ExplorerMenuStore::invalidate();
        rightClick(w, {S("foto.png")}, [&](QMenu* m) {
            const QStringList t = texts(m);
            for(const QString& item : baseline) if(item != S("-")) QVERIFY2(t.contains(item), qPrintable(item));
            QVERIFY(t.contains(S("Meu")));
        });
    }
    // The rows of the per-type table (explorermenurules.cpp) and the user's own order live together: the user's order and entries win, the rows the
    // configuration has no name for stay in the menu once, and a row the place rules out does not come back through the user's order.
    void theRowsOfTheTypeTableRespectTheUsersOrder() {
        EMC::Config c = EMC::defaultConfig();
        const auto take = [&](const QString& id) { for(int i = 0; i < c.item.size(); ++i) if(c.item.at(i).id == id) return c.item.takeAt(i); return Entry(); };
        const Entry properties = take(QStringLiteral("properties")), cut = take(QStringLiteral("cut"));
        c.item.prepend(cut);
        c.item.prepend(properties);                       // Properties, Cut, then the rest
        const Entry mine = custom(S("custom.minha"), S("Minha entrada"), recorder_, {S("%f")});
        c.item.insert(posAfter(c, QStringLiteral("copyPath")), mine);
        store(c);
        QVERIFY(QDir(root_->path()).mkdir(QStringLiteral("fechada")));
        QVERIFY(QFile::copy(root_->filePath(QStringLiteral("a.txt")), root_->filePath(QStringLiteral("fechada/a.txt"))));
        for(const bool classic : {true, false}) {
            settings().setClassicContextMenu(classic);
            MainWindow w(path(root_->path()));
            w.resize(900, 600); w.show();
            QStringList t;
            rightClick(w, {QStringLiteral("a.txt")}, [&](QMenu* m) { t = texts(m); });
            if(!classic) t.removeFirst();                 // the icon row
            QVERIFY2(t.value(0) == QStringLiteral("Propriedades"), qPrintable(t.join(QLatin1Char('|'))));
            if(classic) QCOMPARE(t.value(1), QStringLiteral("Recortar"));
            for(const char* once : {"Adicionar aos Favoritos", "Minha entrada", "Copiar como caminho", "Abrir"}) QVERIFY2(t.count(QString::fromUtf8(once)) == 1, qPrintable(QString::fromUtf8(once) + S(": ") + t.join(QLatin1Char('|'))));
            if(classic) QCOMPARE(t.indexOf(QStringLiteral("Minha entrada")), t.indexOf(QStringLiteral("Copiar como caminho")) + 1);
            else QVERIFY(t.indexOf(QStringLiteral("Minha entrada")) > t.indexOf(QStringLiteral("Copiar como caminho")));   // (the modern list has no id for Copy as path)
        }
        settings().setClassicContextMenu(true);
        const QString closed = root_->filePath(QStringLiteral("fechada"));
        QVERIFY(QFile::setPermissions(closed, QFile::ReadOwner | QFile::ExeOwner));
        {
            MainWindow w(path(closed));
            w.resize(900, 600); w.show();
            QStringList t;
            rightClick(w, {QStringLiteral("a.txt")}, [&](QMenu* m) { t = texts(m); });
            QFile::setPermissions(closed, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QVERIFY2(t.contains(QStringLiteral("Minha entrada")) && t.contains(QStringLiteral("Copiar")), qPrintable(t.join(QLatin1Char('|'))));
            for(const char* gone : {"Recortar", "Excluir", "Renomear"}) QVERIFY2(!t.contains(QString::fromUtf8(gone)), qPrintable(QString::fromUtf8(gone) + S(": ") + t.join(QLatin1Char('|'))));
        }
    }
    void theModernMenuIsCustomisedToo() {
        settings().setClassicContextMenu(false);
        Entry e = custom(S("custom.m"), S("Comando moderno"), recorder_);
        e.filter.classic = false;
        Entry c = custom(S("custom.c"), S("Comando clássico"), recorder_);
        c.filter.modern = false;
        store(withItem({e, c}, posAfter(EMC::defaultConfig(), S("open"))));
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, {S("foto.png")}, [&](QMenu* m) {
            const QStringList t = texts(m);
            QVERIFY2(t.contains(S("Comando moderno")), qPrintable(t.join(S(" | "))));
            QVERIFY(!t.contains(S("Comando clássico")));
            QVERIFY(m->objectName() != S("explorerClassicMenu"));
            QVERIFY2(m->findChild<QWidget*>(QStringLiteral("explorerMenuActionBar")), "the Windows 11 action bar must still be there");
        });
        // factory configuration: the modern menu is byte-for-byte what it was
        QStringList custom1, factory;
        rightClick(w, {S("foto.png")}, [&](QMenu* m) { custom1 = texts(m); });
        store(EMC::defaultConfig());
        rightClick(w, {S("foto.png")}, [&](QMenu* m) { factory = texts(m); });
        QVERIFY(!factory.contains(S("Comando moderno")));
        // The factory menu is no longer touched at all, so it keeps the repeated dividers libfm leaves in the modern menu; QMenu draws consecutive
        // separators as one (separatorsCollapsible), and the customised menu - re-planned - has them collapsed. Compare what is DRAWN.
        const auto drawn = [](const QStringList& l) {
            QStringList out;
            for(const auto& t : l) if(!(t == S("-") && (out.isEmpty() || out.last() == S("-")))) out << t;
            while(!out.isEmpty() && out.last() == S("-")) out.removeLast();
            return out;
        };
        QCOMPARE(drawn(withoutCustom(custom1, {S("Comando moderno")})), drawn(factory));
    }
    void folderBackgroundMenusAreCustomisedInBothStyles() {
        for(bool classic : {true, false}) {
            settings().setClassicContextMenu(classic);
            EMC::Config c = EMC::defaultConfig();
            Entry e = custom(S("custom.bg"), S("Gravar pasta"), recorder_, {S("%f"), S("%d")});
            e.filter.types = {S("background")};
            c.background.insert(0, e);
            store(c);
            MainWindow w(path(root_->path()));
            w.show();
            rightClick(w, {}, [&](QMenu* m) {
                const QStringList t = texts(m);
                QVERIFY2(t.contains(S("Gravar pasta")), qPrintable(t.join(S(" | "))));
                QVERIFY2(find(m, S("Gravar pasta")) == m->actions().first() || t.first() == S("Gravar pasta") || t.at(1) == S("Gravar pasta") || t.indexOf(S("Gravar pasta")) <= 2, qPrintable(t.join(S(" | "))));
                if(classic) {
                    QVERIFY(t.contains(S("Propriedades")));
                    QVERIFY(t.contains(S("Colar")));
                }
                find(m, S("Gravar pasta"))->trigger();
            });
            QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(proof_), 5000);
            QFile f(proof_);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QStringList got;
            for(const QByteArray& p : f.readAll().split('\0')) if(!p.isEmpty()) got << QString::fromUtf8(p);
            QCOMPARE(got, (QStringList{root_->path(), root_->path()}));   // on the background "the item" is the folder itself
            f.close();
            QFile::remove(proof_);
            QFile::remove(ExplorerMenuStore::filePath());
            ExplorerMenuStore::invalidate();
        }
    }
    void aFolderMenuSeesFolderOnlyEntriesAndTheirMime() {
        settings().setClassicContextMenu(true);
        Entry onlyFolder = custom(S("custom.f"), S("Só pastas"), recorder_);
        onlyFolder.filter.types = {S("folder")};
        Entry onlyZip = custom(S("custom.z"), S("Só zip"), recorder_);
        onlyZip.filter.include = {S("application/zip")};
        Entry notTxt = custom(S("custom.n"), S("Nunca txt"), recorder_);
        notTxt.filter.exclude = {S("*.txt")};
        store(withItem({onlyFolder, onlyZip, notTxt}));
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, {S("Documentos")}, [&](QMenu* m) { const QStringList t = texts(m); QVERIFY(t.contains(S("Só pastas"))); QVERIFY(!t.contains(S("Só zip"))); QVERIFY(t.contains(S("Nunca txt"))); });
        rightClick(w, {S("pacote.zip")}, [&](QMenu* m) { const QStringList t = texts(m); QVERIFY(!t.contains(S("Só pastas"))); QVERIFY2(t.contains(S("Só zip")), qPrintable(t.join(S(" | ")))); });
        rightClick(w, {S("a.txt")}, [&](QMenu* m) { const QStringList t = texts(m); QVERIFY(!t.contains(S("Nunca txt"))); });
        rightClick(w, {S("a.txt"), S("foto.png")}, [&](QMenu* m) { const QStringList t = texts(m); QVERIFY(!t.contains(S("Nunca txt"))); });   // ANY excluded item hides it
    }
private:
    QStringList errors_;
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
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
    const QByteArray address = QByteArray("unix:path=") + isolated.filePath(QStringLiteral("no-bus")).toUtf8();
    // A real default text editor for text/plain (a script that records its arguments), so "Editar no editor de texto" exists.
    {
        const QString script = isolated.filePath(QStringLiteral("editor.sh"));
        QFile sh(script);
        if(!sh.open(QIODevice::WriteOnly)) return 2;
        sh.write("#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$(dirname \"$0\")/edited.txt\"\n");
        sh.close();
        QFile::setPermissions(script, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QDir().mkpath(isolated.filePath(QStringLiteral("data/applications")));
        QFile desktop(isolated.filePath(QStringLiteral("data/applications/ctx-editor.desktop")));
        if(!desktop.open(QIODevice::WriteOnly)) return 2;
        desktop.write(("[Desktop Entry]\nType=Application\nName=Editor de Teste\nExec=" + script.toUtf8() + " %F\nMimeType=text/plain;\nTerminal=false\n"));
        desktop.close();
        QFile mime(isolated.filePath(QStringLiteral("config/mimeapps.list")));
        if(!mime.open(QIODevice::WriteOnly)) return 2;
        mime.write("[Default Applications]\ntext/plain=ctx-editor.desktop\n");
        mime.close();
    }
    qputenv("DBUS_SESSION_BUS_ADDRESS", address);
    // At DPR 1.5/2 the stock offscreen screen (800x600 device px) is only 400/300 logical px high: the file/folder menus are taller, get clamped
    // and could only be floor-checked. A virtual screen 3600 device px high keeps every menu whole (CTXMENU_TALL_SCREEN=0 restores the stock one).
    {
        QByteArray platform("offscreen");
        const double scale = qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble();
        if(qEnvironmentVariable("CTXMENU_TALL_SCREEN") != QLatin1String("0") && scale > 1.0) {
            const QString cfg = isolated.filePath(QStringLiteral("offscreen-tall.json"));
            QFile f(cfg);
            if(!f.open(QIODevice::WriteOnly)) return 2;
            f.write("{\"screens\":[{\"name\":\"ctx-tall\",\"x\":0,\"y\":0,\"width\":2400,\"height\":3600,\"logicalDpi\":96,\"logicalBaseDpi\":96,\"dpr\":1}]}");
            f.close();
            platform = QByteArray("offscreen:configfile=") + cfg.toUtf8();
        }
        qputenv("QT_QPA_PLATFORM", platform);
    }
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    MenuIntegrationTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_menuintegration.moc"
