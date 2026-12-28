// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The navigation pane of the Open / Save dialog is the pane of the main window (docs/fidelity/file-dialog-parts.md 4): whatever the user did to
// one shows in the other. The app is this process (a real MainWindow on a private profile), the dialog is the REAL `explorerqt --file-dialog`,
// another process on the same profile, asked for its rows through its test hook (EXPLORERQT_FD_TEST_NAV): text, order, icon role, pin, divider,
// place a click opens, and a digest of the pixels of each row.
//   FDNAV_DIALOG=<binary>  the dialog of another build (an older one);  FDNAV_MATRIX=<file.md>  writes the table of the comparison;  FDNAV_SHOTS=<dir>  writes both panes side by side.
#include "application.h"
#include "explorerasyncsave.h"
#include "explorercomputerpage.h"
#include "explorercontextmenu.h"
#include "explorerhomesource.h"
#include "explorerdialogskin.h"
#include "explorerfiledialog.h"
#include "explorerfdparts.h"
#include "explorerhomestore.h"
#include "explorerlibraries.h"
#include "explorerquickaccess.h"
#include "explorerstyle_nav.h"
#include "explorertheme.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"

#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/placesview.h>
#include <libfm-qt6/sidepane.h>

#include <QCryptographicHash>
#include <QDirIterator>
#include <QDropEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTreeView>
#include <QtTest>

#include <csignal>
#include <fcntl.h>
#include <functional>
#include <memory>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {

Application* g_app = nullptr;
QString g_home;
const QString kProfile = QStringLiteral("navsync");

QString at(const char* name) { return g_home + u'/' + QString::fromUtf8(name); }
Fm::FilePath fp(const QString& path) { return Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData()); }
void put(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(f.open(QIODevice::WriteOnly)) f.write(data);
}
QByteArray read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// every file under a folder with its content: what opening a dialog must leave alone
QMap<QString, QByteArray> digest(const QString& dir) {
    QMap<QString, QByteArray> out;
    QDirIterator it(dir, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot | QDir::System, QDirIterator::Subdirectories);
    while(it.hasNext()) {
        const QString path = it.next();
        out.insert(path, it.fileInfo().isFile() ? QCryptographicHash::hash(read(path), QCryptographicHash::Sha1) : QByteArray("dir"));
    }
    return out;
}

// ---- the dialog: another process ----
class Dialog {
public:
    QProcess p;
    explicit Dialog(const QString& dir, const QString& mode = u"open"_s, const QStringList& wrapper = {}, const QProcessEnvironment& base = QProcessEnvironment::systemEnvironment()) {
        QProcessEnvironment env = base;
        env.insert(u"EXPLORERQT_FD_TEST_NAV"_s, u"1"_s);
        p.setProcessEnvironment(env);
        p.setStandardErrorFile(QProcess::nullDevice());
        p.setChildProcessModifier([] { ::setpgid(0, 0); });
        QStringList args = wrapper;
        args << qEnvironmentVariable("FDNAV_DIALOG", QStringLiteral(EXPLORERQT_BINARY)) << u"--profile"_s << kProfile << u"--file-dialog"_s << mode << u"--dir"_s << dir;
        const QString program = args.takeFirst();
        p.start(program, args);
        p.waitForStarted();
    }
    ~Dialog() {
        if(p.state() == QProcess::NotRunning) return;
        p.write("{\"do\":\"quit\"}\n");
        if(p.waitForFinished(3000)) return;
        ::kill(-pid_t(p.processId()), SIGKILL);
        p.waitForFinished(3000);
    }
    QJsonObject ask(const QJsonObject& request, int ms = 30000) {
        p.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
        QElapsedTimer clock;
        clock.start();
        while(clock.elapsed() < ms && p.state() == QProcess::Running) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // the app stays alive while the other process works
            p.waitForReadyRead(20);
            while(p.canReadLine()) {
                const QByteArray line = p.readLine();
                if(line.startsWith("NAV ")) return QJsonDocument::fromJson(line.mid(4)).object();
            }
        }
        return {};
    }
    QJsonArray rows() { return ask({{u"do"_s, u"snap"_s}}).value(u"rows"_s).toArray(); }
};

QStringList texts(const QJsonArray& rows, const char* key = "text") {
    QStringList out;
    for(const auto& r : rows) out << r.toObject().value(QLatin1String(key)).toVariant().toString();
    return out;
}
// the differences between two panes, aspect by aspect; empty = the same pane
QStringList differences(const QJsonArray& app, const QJsonArray& dialog) {
    QStringList out;
    const std::pair<const char*, const char*> aspects[] = {{"text", "rows and order"}, {"depth", "level"}, {"role", "icon"}, {"art", "icon picture"}, {"pin", "pin"}, {"divider", "dividers"},
                                                          {"height", "spacing"}, {"opens", "place opened"}, {"expanded", "expansion"}, {"current", "current row"}, {"font", "font"}, {"pixels", "pixels"}};
    for(const auto& [key, name] : aspects)
        if(texts(app, key) != texts(dialog, key))
            out << QString::fromLatin1(name) + u": app ["_s + texts(app, key).join(u", "_s) + u"] dialog ["_s + texts(dialog, key).join(u", "_s) + u']';
    return out;
}

}  // namespace

class FdNavSyncTest : public QObject {
    Q_OBJECT
    std::unique_ptr<MainWindow> window_;
    QStringList matrix_;

    static QTreeView* nav(MainWindow* w) { return w->findChild<QTreeView*>(u"explorerNavTree"_s); }
    QTreeView* pane() { return nav(window_.get()); }
    QJsonArray appRows() { return explorerNavSnapshotForTests(pane()); }
    static QString profileDir() { return Settings::profileDir(kProfile); }

    static QModelIndex rowOf(QTreeView* tree, const QString& text, const QModelIndex& parent = {}) {
        for(int r = 0; r < tree->model()->rowCount(parent); ++r) {
            const QModelIndex i = tree->model()->index(r, 0, parent);
            if(i.data().toString() == text) return i;
            if(const QModelIndex c = rowOf(tree, text, i); c.isValid()) return c;
        }
        return {};
    }
    // a command of the real context menu of a row of the app's pane
    void appMenu(const QString& row, const QString& item) {
        QTRY_VERIFY2(rowOf(pane(), row).isValid(), qPrintable(row));
        QTest::qWait(60);
        const QModelIndex i = rowOf(pane(), row);
        pane()->scrollTo(i);
        const QPoint pos(60, pane()->visualRect(i).bottom() - 15);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, pane()->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(pane()->viewport(), &ev);
        QTest::qWait(40);
        bool done = false;
        for(QWidget* w : QApplication::topLevelWidgets()) {
            auto* menu = qobject_cast<QMenu*>(w);
            if(!menu || !menu->isVisible()) continue;
            for(QAction* a : menu->actions()) if(!done && a->isEnabled() && a->text().remove(u'&') == item) { a->trigger(); done = true; }
            menu->close();
        }
        QVERIFY2(done, qPrintable(row + u" > "_s + item));
    }
    // drops the pinned folder `row` on the pinned folder `target`, as the drag of the pane does
    void dragPinned(const QString& row, const QString& target) {
        QTRY_VERIFY(rowOf(pane(), row).isValid() && rowOf(pane(), target).isValid());
        QTest::qWait(100);
        auto* view = window_->findChild<Fm::PlacesView*>();   // the payload of the real drag
        QVERIFY(view);
        QModelIndex source;
        const QModelIndex group = view->model()->index(2, 0);
        for(int i = 0; i < view->model()->rowCount(group); ++i) if(view->model()->index(i, 0, group).data().toString() == row) source = view->model()->index(i, 0, group);
        QVERIFY(source.isValid());
        std::unique_ptr<QMimeData> mime(view->model()->mimeData({source}));
        QVERIFY(mime && mime->hasFormat(u"application/x-bookmark-row"_s));
        const auto order = [] { QStringList o; for(const auto& b : Fm::Bookmarks::globalInstance()->items()) o << b->name(); return o; };
        const QStringList before = order();
        const QRect r = pane()->visualRect(rowOf(pane(), target));
        const QPoint over(60, r.bottom() - 15);
        QDragEnterEvent enter(over, Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);   // Qt gives a drop only to the widget the drag entered
        QApplication::sendEvent(pane()->viewport(), &enter);
        QDragMoveEvent move(over, Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pane()->viewport(), &move);
        QDropEvent drop(QPointF(over), Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pane()->viewport(), &drop);
        QVERIFY2(drop.isAccepted() && order() != before, qPrintable(u"%1: accepted %2"_s.arg(order().join(u',')).arg(drop.isAccepted())));
        QTest::qWait(60);
    }
    static void libraries(const std::function<void(ExplorerLibraries::State&)>& change) {
        ExplorerLibraries::State next = ExplorerLibraries::instance()->state();
        change(next);
        ExplorerLibraries::instance()->apply(next);
    }
    static void hidePlaces(const QStringList& places, bool hide) {   // as an older version or a hand-edited profile left them
        for(const QString& place : places) ExplorerQuickAccess::instance()->setHidden(place, hide);
    }
    void theme(ThemePreference pref) {
        g_app->settings().setThemePreference(pref);
        ExplorerTheme::apply(pref);
        g_app->settings().save();
    }

    void openWindow() {
        window_ = std::make_unique<MainWindow>(fp(at("Documents")));
        window_->setAttribute(Qt::WA_DeleteOnClose, false);
        window_->resize(1100, 760);
        window_->show();
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        QTRY_VERIFY(pane() && pane()->model()->rowCount() > 3);
        QTest::qWait(250);
    }
    void reset() {
        const auto hidden = g_app->settings().getHiddenPlaces();
        ExplorerLibraries::instance()->apply(ExplorerLibraries::State(), hidden.values());
        window_.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        for(const QString& h : hidden) g_app->settings().setHiddenPlace(h, false);
        const auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto items = bookmarks->items();
        for(const auto& i : items) bookmarks->remove(i);
        for(const char* n : {"Projetos", "Fotos da viagem", "Música nova"}) bookmarks->insert(fp(at("fx") + u'/' + QString::fromUtf8(n)), QString(), -1);
        QMetaObject::invokeMethod(bookmarks.get(), "save", Qt::DirectConnection);
        theme(ThemePreference::Light);
        QTest::qWait(150);
    }

    struct Case { const char* name; std::function<void(FdNavSyncTest*)> change; };
    static const QList<Case>& cases() {
        using T = FdNavSyncTest;
        using L = ExplorerLibraries;
        static const QList<Case> list{
            {"untouched profile", [](T*) {}},
            {"folder pinned from the pane", [](T* t) { t->appMenu(u"Início"_s, u"Fixar pasta atual em Acesso rápido"_s); }},
            {"folder unpinned from the pane", [](T* t) { t->appMenu(u"Projetos"_s, u"Desafixar do Acesso rápido"_s); }},
            {"pinned folders reordered by dragging", [](T* t) { t->dragPinned(u"Projetos"_s, u"Música nova"_s); }},
            {"pinned folder renamed", [](T*) { const auto b = Fm::Bookmarks::globalInstance(); const auto i = b->items().front(); b->rename(i, u"Outro nome, com vírgula"_s); QTest::qWait(30); }},
            {"library hidden in Preferences", [](T*) { libraries([](L::State& s) { s.libraries[L::Pictures].shown = false; }); }},
            {"Desktop hidden in Preferences", [](T*) { libraries([](L::State& s) { s.libraries[L::Desktop].shown = false; }); }},
            {"library moved", [](T*) { libraries([](L::State& s) { s.libraries[L::Downloads].path = at("fx/Baixados"); }); }},
            {"Desktop moved", [](T*) { libraries([](L::State& s) { s.libraries[L::Desktop].path = at("fx/Baixados"); }); }},
            {"libraries reordered", [](T*) { libraries([](L::State& s) { s.order = {L::Videos, L::Desktop, L::Documents, L::Downloads, L::Pictures, L::Music}; }); }},
            {"library with its own icon", [](T*) { libraries([](L::State& s) { QString e; QVERIFY2(L::readIcon(at("fx/red.svg"), s.libraries[L::Documents], &e), qPrintable(e)); }); }},
            {"library unpinned from the pane", [](T* t) { t->appMenu(u"Downloads"_s, u"Desafixar do Acesso rápido"_s); }},
            {"two libraries unpinned from the pane", [](T* t) { t->appMenu(u"Downloads"_s, u"Desafixar do Acesso rápido"_s); t->appMenu(u"Área de Trabalho"_s, u"Desafixar do Acesso rápido"_s); }},
            {"moved library unpinned from the pane", [](T* t) { libraries([](L::State& s) { s.libraries[L::Videos].path = at("fx/Baixados"); }); t->appMenu(u"Vídeos"_s, u"Desafixar do Acesso rápido"_s); }},
            {"Network hidden (older profile)", [](T*) { hidePlaces({u"network:///"_s}, true); }},
            {"This PC hidden (older profile)", [](T*) { hidePlaces({u"computer:///"_s}, true); }},
            {"dark theme", [](T* t) { t->theme(ThemePreference::Dark); }},
            {"everything at once", [](T* t) {
                libraries([](L::State& s) {
                    QString e;
                    s.order = {L::Desktop, L::Videos, L::Downloads, L::Documents, L::Music, L::Pictures};
                    s.libraries[L::Music].shown = false;
                    s.libraries[L::Pictures].path = at("fx/Baixados");
                    L::readIcon(at("fx/red.svg"), s.libraries[L::Videos], &e);
                });
                t->appMenu(u"Documentos"_s, u"Desafixar do Acesso rápido"_s);
                t->dragPinned(u"Fotos da viagem"_s, u"Projetos"_s);
                t->theme(ThemePreference::Dark);
            }},
        };
        return list;
    }
    void rowsOfCases() {
        QTest::addColumn<int>("which");
        for(int i = 0; i < cases().size(); ++i) QTest::newRow(cases()[i].name) << i;
    }
    static QString cell(const QStringList& diff) {
        QStringList names;
        for(const QString& d : diff) names << d.section(u':', 0, 0);
        return names.isEmpty() ? u"same"_s : u"**differs**: "_s + names.join(u", "_s);
    }
    void shots(const QString& name, Dialog& dialog) {
        const QString dir = qEnvironmentVariable("FDNAV_SHOTS");
        if(dir.isEmpty()) return;
        QDir().mkpath(dir);
        const QString tmp = g_home + u"/pane.png"_s;
        dialog.ask({{u"do"_s, u"grab"_s}, {u"file"_s, tmp}});
        const QImage left = window_->findChild<Fm::SidePane*>()->grab().toImage(), right(tmp);
        QImage both(left.width() + right.width() + 30, qMax(left.height(), right.height()), QImage::Format_RGB32);
        both.fill(QColor(0xc0, 0x40, 0x40));
        QPainter p(&both);
        p.drawImage(0, 0, left);
        p.drawImage(left.width() + 30, 0, right);
        p.end();
        both.save(dir + u'/' + QString(name).replace(u' ', u'-').remove(u',') + u".png"_s);
        QFile::remove(tmp);
    }

private Q_SLOTS:
    void initTestCase() {
        for(const char* n : {"fx/Projetos", "fx/Fotos da viagem", "fx/Música nova", "fx/Baixados", "fx/Outra"}) QDir().mkpath(at(n));
        put(at("fx/red.svg"), "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"32\" viewBox=\"0 0 32 32\"><rect width=\"32\" height=\"32\" fill=\"#ff0000\"/></svg>");
        put(at("Documents/nota.txt"), "x");
    }
    void init() { reset(); openWindow(); }
    void cleanup() {
        for(QWidget* w : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(w)) m->close();
        reset();
    }
    void cleanupTestCase() {
        const QString file = qEnvironmentVariable("FDNAV_MATRIX");
        if(file.isEmpty()) return;
        put(file, "| Change made in the app | Dialog opened afterwards | Dialog already open | Dialog of the app itself |\n|---|---|---|---|\n" + matrix_.join(u'\n').toUtf8() + "\n");
    }

    // ---- the pane of a dialog opened after the change, of one that was open already, and of a dialog the app opens in its own process ----
    void thePaneOfTheDialogIsThePaneOfTheApp_data() { rowsOfCases(); }
    void thePaneOfTheDialogIsThePaneOfTheApp() {
        QFETCH(int, which);
        const Case& c = cases()[which];
        Dialog open(at("Documents"));
        const QStringList start = differences(appRows(), open.rows());
        if(!qEnvironmentVariableIsSet("FDNAV_MATRIX")) QVERIFY2(start.isEmpty(), qPrintable(u"before the change: "_s + start.join(u" | "_s)));
        const auto look = [this] { const QJsonArray r = appRows(); return (texts(r, "text") + texts(r, "opens") + texts(r, "pixels")).join(u'|'); };
        const QString untouched = look();
        c.change(this);
        if(QTest::currentTestFailed()) return;
        QTest::qWait(150);
        ExplorerAsyncSave::waitIdle();
        QVERIFY2(which == 0 || look() != untouched, "the change did nothing to the pane of the app");
        const QString before = texts(appRows(), "pixels").join(u' ');

        QStringList live;
        QElapsedTimer clock;
        clock.start();
        do { live = differences(appRows(), open.rows()); } while(!live.isEmpty() && clock.elapsed() < 2500);
        Dialog later(at("Documents"));
        const QStringList opened = differences(appRows(), later.rows());
        ExplorerFileDialog own(nullptr, QString(), at("Documents"));
        own.show();
        QTest::qWait(300);
        const QStringList inApp = differences(appRows(), explorerNavSnapshotForTests(own.parts()->navTree()));
        own.close();
        matrix_ << u"| "_s + QString::fromUtf8(c.name) + u" | "_s + cell(opened) + u" | "_s + cell(live) + u" | "_s + cell(inApp) + u" |"_s;
        shots(QString::fromUtf8(c.name), later);
        QCOMPARE(texts(appRows(), "pixels").join(u' '), before);   // the app's own pane did not move meanwhile
        QVERIFY2(opened.isEmpty(), qPrintable(u"a dialog opened after the change: "_s + opened.join(u" | "_s)));
        QVERIFY2(live.isEmpty(), qPrintable(u"a dialog that was open: "_s + live.join(u" | "_s)));
        QVERIFY2(inApp.isEmpty(), qPrintable(u"a dialog of the app: "_s + inApp.join(u" | "_s)));
    }

    // Save and folder modes have the same pane, scrolled to the top like the app's.
    void everyModeShowsTheSamePaneFromTheTop() {
        libraries([](ExplorerLibraries::State& s) { s.order = {ExplorerLibraries::Desktop, ExplorerLibraries::Pictures, ExplorerLibraries::Videos}; });
        for(int i = 0; i < 14; ++i) { QDir().mkpath(at("fx/muitas") + QString::number(i)); Fm::Bookmarks::globalInstance()->insert(fp(at("fx/muitas") + QString::number(i)), QString(), -1); }
        QTest::qWait(200);
        for(const QString& mode : {u"open"_s, u"open-multiple"_s, u"save"_s, u"folder"_s}) {
            Dialog dialog(at("Documents"), mode);
            const QJsonObject answer = dialog.ask({{u"do"_s, u"snap"_s}});
            const QStringList diff = differences(appRows(), answer.value(u"rows"_s).toArray());
            QVERIFY2(diff.isEmpty(), qPrintable(mode + u": "_s + diff.join(u" | "_s)));
            QVERIFY2(answer.value(u"scroll"_s).toInt(-1) == 0, qPrintable(mode + u": the first rows of the pane are scrolled out of sight"_s));
        }
    }

    // ---- the menu of the pane in the dialog ----
    void theMenuOfTheDialogOnlyOffersWhatAChooserCanDo() {
        Dialog dialog(at("Documents"));
        const auto menu = [&](const QString& row) { return dialog.ask({{u"do"_s, u"menu"_s}, {u"row"_s, row}}).value(u"menu"_s).toVariant().toStringList(); };
        // a library row also has "Renomear": it changes the name ExplorerQt shows, nothing on the disk (tests/libraries)
        QCOMPARE(menu(u"Downloads"_s), (QStringList{u"Expandir"_s, u"-"_s, u"Desafixar do Acesso rápido"_s, u"-"_s, u"Copiar como caminho"_s, u"-"_s, u"Renomear"_s}));
        QStringList libraryNames;
        for(int i = 0; i < ExplorerLibraries::kCount; ++i) libraryNames << ExplorerLibraries::name(ExplorerLibraries::Id(i));
        QCOMPARE(menu(u"Projetos"_s), (QStringList{u"Expandir"_s, u"-"_s, u"Desafixar do Acesso rápido"_s, u"-"_s, u"Copiar como caminho"_s}));
        QVERIFY(menu(u"Início"_s).contains(u"Fixar pasta atual em Acesso rápido"_s));
        QCOMPARE(menu(QString()), (QStringList{u"Expandir todas as pastas"_s, u"Expandir para pasta atual"_s}));
        for(const QString& row : texts(dialog.rows()))
            for(const QString& item : menu(row)) {
                QVERIFY2(!item.isEmpty(), qPrintable(row + u" has a row of icons"_s));
                for(const char* never : {"Mostrar mais", "nova guia", "nova janela", "Terminal", "Excluir", "Renomear", "Recortar", "Novo", "Ejetar", "Montar", "Formatar", "Desconectar", "Esvaziar", "Enviar", "Adicionar um local"})
                    QVERIFY2((QLatin1String(never) == QLatin1String("Renomear") && libraryNames.contains(row)) || !item.contains(QString::fromUtf8(never), Qt::CaseInsensitive), qPrintable(row + u" > "_s + item));
            }
    }
    void pinningAndUnpinningInTheDialogReachesTheAppThatIsOpen() {
        Dialog dialog(at("fx/Outra"));
        const auto trigger = [&](const QString& row, const QString& item) { return dialog.ask({{u"do"_s, u"trigger"_s}, {u"row"_s, row}, {u"item"_s, item}}).value(u"triggered"_s).toBool(); };
        const auto has = [&](const QString& row) { return rowOf(pane(), row).isValid(); };
        // a pinned folder, both ways
        QVERIFY(!has(u"Outra"_s));
        QVERIFY(trigger(u"Início"_s, u"Fixar pasta atual em Acesso rápido"_s));
        QTRY_VERIFY(has(u"Outra"_s));
        QVERIFY(trigger(u"Projetos"_s, u"Desafixar do Acesso rápido"_s));
        QTRY_VERIFY(!has(u"Projetos"_s));
        // a library nobody touched (HiddenPlaces), and one that was moved (libraries.json)
        QVERIFY(trigger(u"Downloads"_s, u"Desafixar do Acesso rápido"_s));
        QTRY_VERIFY(!has(u"Downloads"_s));
        libraries([](ExplorerLibraries::State& s) { s.libraries[ExplorerLibraries::Videos].path = at("fx/Baixados"); });
        QTRY_VERIFY(dialog.rows().size() && texts(dialog.rows(), "opens").contains(ExplorerLibraries::placeOf(at("fx/Baixados"))));
        QVERIFY(trigger(u"Vídeos"_s, u"Desafixar do Acesso rápido"_s));
        QTRY_VERIFY(!has(u"Vídeos"_s));
        QCOMPARE(ExplorerLibraries::instance()->state().libraries[ExplorerLibraries::Videos].path, at("fx/Baixados"));
        // the app closes and saves everything it holds: nothing comes back
        window_.reset();
        g_app->settings().save();
        Settings fresh;
        QVERIFY(fresh.load(kProfile));
        QCOMPARE(fresh.getHiddenPlaces(), QSet<QString>{ExplorerLibraries::placeOf(at("Downloads"))});
        openWindow();
        QVERIFY(!has(u"Downloads"_s) && !has(u"Vídeos"_s) && !has(u"Projetos"_s) && has(u"Outra"_s));
        Dialog later(at("Documents"));
        const QStringList diff = differences(appRows(), later.rows());
        QVERIFY2(diff.isEmpty(), qPrintable(diff.join(u" | "_s)));
    }
    void aClickInTheDialogOpensThePlaceOfTheRow() {
        libraries([](ExplorerLibraries::State& s) { s.libraries[ExplorerLibraries::Downloads].path = at("fx/Baixados"); });
        Dialog dialog(at("Documents"));
        const auto click = [&](const QString& row) { return dialog.ask({{u"do"_s, u"click"_s}, {u"row"_s, row}}).value(u"directory"_s).toString(); };
        QCOMPARE(click(u"Downloads"_s), at("fx/Baixados"));
        QCOMPARE(click(u"Projetos"_s), at("fx/Projetos"));
        QCOMPARE(click(u"Imagens"_s), at("Pictures"));
    }

    // ---- what the dialog leaves alone ----
    void openingTheDialogWritesNothing() {
        window_.reset();
        QTest::qWait(300);
        ExplorerHomeStore::instance()->flushNow();   // the app itself writes its history (home.conf) 1.5 s after the last folder
        g_app->settings().save();
        ExplorerAsyncSave::waitIdle();
        const auto before = digest(g_home);
        {
            Dialog dialog(at("Documents"));
            QVERIFY(!dialog.rows().isEmpty());
            QCOMPARE(dialog.ask({{u"do"_s, u"menu"_s}, {u"row"_s, u"Downloads"_s}}).value(u"found"_s).toBool(), true);
        }
        const auto after = digest(g_home);
        QStringList changed;
        for(auto it = after.cbegin(); it != after.cend(); ++it) if(before.value(it.key()) != it.value()) changed << it.key();
        for(auto it = before.cbegin(); it != before.cend(); ++it) if(!after.contains(it.key())) changed << it.key();
        // the cache of drawn glyphs (check marks, arrows) is anyone's to fill
        changed.removeIf([](const QString& path) { return path.startsWith(at(".cache")); });
        QVERIFY2(changed.isEmpty(), qPrintable(changed.join(u' ')));
    }

    // ---- which bookmarks file (gtk-3.0/bookmarks, or the older ~/.gtk-bookmarks while that is the one in use) ----
    static QString gtkFile() { return at(".config/gtk-3.0/bookmarks"); }
    static QStringList names(const QString& file) {
        QStringList out;
        for(const QByteArray& line : read(file).split('\n')) if(!line.isEmpty()) out << QString::fromUtf8(line.mid(line.indexOf(' ') + 1));
        return out;
    }
    static QByteArray lineOf(const char* name) { return QUrl::fromLocalFile(at("fx/") + QString::fromUtf8(name)).toEncoded() + ' ' + name + '\n'; }
    static void age(const QString& file, int seconds) {   // written that long ago
        struct timespec t[2]{};
        ::clock_gettime(CLOCK_REALTIME, &t[0]);
        t[0].tv_sec -= seconds;
        t[1] = t[0];
        QCOMPARE(::utimensat(AT_FDCWD, QFile::encodeName(file).constData(), t, 0), 0);
    }
    static bool pinHere(Dialog& dialog) {
        return dialog.ask({{u"do"_s, u"trigger"_s}, {u"row"_s, u"Início"_s}, {u"item"_s, u"Fixar pasta atual em Acesso rápido"_s}}).value(u"triggered"_s).toBool();
    }

    // The last favourite goes and the file is empty: a dialog opened then pins into the same file, the app shows it and nothing of either is lost.
    void pinningAfterTheLastFavouriteWasRemoved() {
        for(const char* row : {"Projetos", "Fotos da viagem", "Música nova"}) appMenu(QString::fromUtf8(row), u"Desafixar do Acesso rápido"_s);
        QTRY_VERIFY(QFileInfo::exists(gtkFile()) && read(gtkFile()).isEmpty());
        {
            Dialog dialog(at("fx/Outra"));
            QVERIFY(!dialog.rows().isEmpty());
            QVERIFY(pinHere(dialog));
            QTRY_COMPARE(names(gtkFile()), QStringList{u"Outra"_s});
            QTRY_VERIFY2(rowOf(pane(), u"Outra"_s).isValid(), "the app does not show what the dialog pinned");
        }
        ExplorerQuickAccess::pin(fp(at("fx/Projetos")));
        QCOMPARE(names(gtkFile()), (QStringList{u"Outra"_s, u"Projetos"_s}));
        Dialog later(at("Documents"));
        const QStringList rows = texts(later.rows());
        QVERIFY2(rows.contains(u"Outra"_s) && rows.contains(u"Projetos"_s), qPrintable(rows.join(u' ')));
        QVERIFY(!QFileInfo::exists(at(".gtk-bookmarks")));
    }

    // What each combination of the two files means to a process that starts: what it shows, where a new favourite goes, and what stays untouched.
    void theFileInUseIsFound_data() {
        QTest::addColumn<int>("gtk");      // -1 = no file, 0 = empty, 1 = has "Projetos"
        QTest::addColumn<int>("legacy");   // -1 = no file, 0 = empty, 1 = has "Baixados"
        QTest::addColumn<bool>("legacyIsNewer");
        QTest::addColumn<bool>("usesGtk");
        QTest::newRow("only the new one, empty") << 0 << -1 << false << true;
        QTest::newRow("both, the new one with entries") << 1 << 1 << true << true;
        QTest::newRow("emptied by the user, an old one from other times") << 0 << 1 << false << true;
        QTest::newRow("the old one is the one in use") << 0 << 1 << true << false;
        QTest::newRow("the old one was in use and was emptied") << 0 << 0 << true << false;
        QTest::newRow("only the old one") << -1 << 1 << false << false;
        QTest::newRow("neither") << -1 << -1 << false << false;
    }
    void theFileInUseIsFound() {
        QFETCH(int, gtk);
        QFETCH(int, legacy);
        QFETCH(bool, legacyIsNewer);
        QFETCH(bool, usesGtk);
        QTemporaryDir other{QDir::tempPath() + u"/fdb-XXXXXX"_s};
        const QString gtkFile = other.path() + u"/c/gtk-3.0/bookmarks"_s, legacyFile = other.path() + u"/h/.gtk-bookmarks"_s;
        for(const char* d : {"/c", "/h"}) QDir().mkpath(other.path() + QString::fromLatin1(d));
        if(gtk >= 0) { put(gtkFile, gtk ? lineOf("Projetos") : QByteArray()); age(gtkFile, legacyIsNewer ? 100 : 10); }
        if(legacy >= 0) { put(legacyFile, legacy ? lineOf("Baixados") : QByteArray()); age(legacyFile, legacyIsNewer ? 10 : 100); }
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(u"HOME"_s, other.path() + u"/h"_s);
        env.insert(u"XDG_CONFIG_HOME"_s, other.path() + u"/c"_s);
        const auto files = [&] { return QStringList{QFileInfo::exists(gtkFile) ? QString::fromUtf8(read(gtkFile)) : u"-"_s, QFileInfo::exists(legacyFile) ? QString::fromUtf8(read(legacyFile)) : u"-"_s}; };
        const QStringList before = files();
        const QStringList shown = usesGtk ? (gtk == 1 ? QStringList{u"Projetos"_s} : QStringList()) : (legacy == 1 ? QStringList{u"Baixados"_s} : QStringList());
        Dialog first(at("fx/Outra"), u"open"_s, {}, env), second(at("Documents"), u"open"_s, {}, env);
        for(Dialog* d : {&first, &second}) {
            const QStringList rows = texts(d->rows());
            for(const QString& name : {u"Projetos"_s, u"Baixados"_s}) QVERIFY2(rows.contains(name) == shown.contains(name), qPrintable(name + u" in: "_s + rows.join(u' ')));
        }
        QCOMPARE(files(), before);   // opening writes nothing
        QVERIFY(pinHere(first));
        QTRY_VERIFY(files() != before);
        QCOMPARE(names(usesGtk ? gtkFile : legacyFile), shown + QStringList{u"Outra"_s});
        QCOMPARE(files().at(usesGtk ? 1 : 0), before.at(usesGtk ? 1 : 0));   // the other file is as it was
        QTRY_VERIFY2(texts(second.rows()).contains(u"Outra"_s), "the dialog that was open does not show it");
        Dialog later(at("Documents"), u"open"_s, {}, env);
        const QStringList rows = texts(later.rows());
        for(const QString& name : shown + QStringList{u"Outra"_s}) QVERIFY2(rows.contains(name), qPrintable(name + u" in: "_s + rows.join(u' ')));
    }

    // A program of the desktop creates the newer file while a process works with the older one: both go on with the same list.
    void aFileCreatedByAnotherProgramIsTakenOver() {
        QTemporaryDir other{QDir::tempPath() + u"/fdc-XXXXXX"_s};
        const QString gtkFile = other.path() + u"/c/gtk-3.0/bookmarks"_s;
        QDir().mkpath(other.path() + u"/c/gtk-3.0"_s);
        put(other.path() + u"/h/.gtk-bookmarks"_s, lineOf("Baixados"));
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(u"HOME"_s, other.path() + u"/h"_s);
        env.insert(u"XDG_CONFIG_HOME"_s, other.path() + u"/c"_s);
        Dialog dialog(at("fx/Outra"), u"open"_s, {}, env);
        QVERIFY(texts(dialog.rows()).contains(u"Baixados"_s));
        put(gtkFile, lineOf("Baixados") + lineOf("Projetos"));   // GTK copies the old list on its first use, then the user adds one there
        QTRY_VERIFY2(texts(dialog.rows()).contains(u"Projetos"_s), "still on the old file");
        QVERIFY(pinHere(dialog));
        QTRY_COMPARE(names(gtkFile), (QStringList{u"Baixados"_s, u"Projetos"_s, u"Outra"_s}));
    }

    // ---- favourites that cannot be written ----
    void aFavouriteThatWasNotSavedIsNotShown_data() {
        QTest::addColumn<int>("mode");
        QTest::newRow("read-only") << 0444;
        QTest::newRow("unreadable") << 0;
    }
    void aFavouriteThatWasNotSavedIsNotShown() {
        if(::geteuid() == 0) QSKIP("permissions are not enforced for root");
        QFETCH(int, mode);
        const QByteArray before = read(gtkFile());
        const QByteArray name = QFile::encodeName(gtkFile());
        const auto restore = qScopeGuard([&] { ::chmod(name.constData(), 0644); });
        QCOMPARE(::chmod(name.constData(), mode_t(mode)), 0);
        QTest::qWait(200);
        const auto box = [] {
            for(QWidget* w : QApplication::topLevelWidgets()) if(w->objectName() == "quickAccessSaveError"_L1 && w->isVisible()) return qobject_cast<QMessageBox*>(w);
            return static_cast<QMessageBox*>(nullptr);
        };
        ExplorerQuickAccess::pin(fp(at("fx/Outra")));
        QTest::qWait(150);
        QVERIFY2(!rowOf(pane(), u"Outra"_s).isValid(), "shown as pinned, and nothing is on disk");
        QTRY_VERIFY2(box(), "nothing was said");
        QVERIFY2(box()->text().contains(u"bookmarks"_s), qPrintable(box()->text()));
        box()->close();
        QTRY_VERIFY(!box());
        ::chmod(name.constData(), 0644);
        QCOMPARE(read(gtkFile()), before);
        ExplorerQuickAccess::pin(fp(at("fx/Outra")));                       // writable again: it works, and nothing of the failed attempt is left over
        QCOMPARE(names(gtkFile()).count(u"Outra"_s), 1);
        QVERIFY(read(gtkFile()).startsWith(before));
        QTRY_VERIFY(rowOf(pane(), u"Outra"_s).isValid());
        QVERIFY(!box());
    }

    // ---- a process that holds the lock ----
    void aHeldLockNeitherFreezesNorLosesTheChange() {
        const int fd = ::open(QFile::encodeName(QFileInfo(gtkFile()).absolutePath()).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        const auto close = qScopeGuard([fd] { ::close(fd); });
        QVERIFY(fd >= 0 && ::flock(fd, LOCK_EX) == 0);                      // as another process would
        const QByteArray before = read(gtkFile());
        QElapsedTimer clock;
        clock.start();
        ExplorerQuickAccess::pin(fp(at("fx/Outra")));
        const qint64 first = clock.restart();
        ExplorerQuickAccess::unpin(fp(at("fx/Projetos")));
        const qint64 second = clock.elapsed();
        QVERIFY2(first < 600 && second < 600, qPrintable(u"the interface stood still for %1 and %2 ms"_s.arg(first).arg(second)));
        QTRY_VERIFY(rowOf(pane(), u"Outra"_s).isValid() && !rowOf(pane(), u"Projetos"_s).isValid());   // shown at once
        QTest::qWait(400);
        QCOMPARE(read(gtkFile()), before);                                  // not written under somebody else's lock
        put(gtkFile(), before + lineOf("Baixados"));                        // what the holder was writing
        ::flock(fd, LOCK_UN);
        QTRY_COMPARE(names(gtkFile()), (QStringList{u"Fotos da viagem"_s, u"Música nova"_s, u"Baixados"_s, u"Outra"_s}));
        QTRY_VERIFY(rowOf(pane(), u"Outra"_s).isValid() && rowOf(pane(), u"Baixados"_s).isValid() && !rowOf(pane(), u"Projetos"_s).isValid());
    }
    // The dialog is closed while its change still waits: it is written before the process ends.
    void closingTheDialogWritesWhatWaits() {
        const int fd = ::open(QFile::encodeName(QFileInfo(gtkFile()).absolutePath()).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        const auto close = qScopeGuard([fd] { ::close(fd); });
        {
            Dialog dialog(at("fx/Outra"));
            QVERIFY(!dialog.rows().isEmpty());
            QVERIFY(fd >= 0 && ::flock(fd, LOCK_EX) == 0);
            QVERIFY(pinHere(dialog));
        }
        QVERIFY(names(gtkFile()).contains(u"Outra"_s));
    }

    // "Pin to Quick access" of This PC goes over what the file says now, like every other one.
    void pinningFromThisPcKeepsWhatAnotherProcessPinned() {
        window_->chdir(Fm::FilePath::fromUri("computer:///"));
        QTRY_VERIFY(window_->findChild<ExplorerComputerPage*>());
        auto* page = window_->findChild<ExplorerComputerPage*>();
        const QString uri = QUrl::fromLocalFile(at("fx/Outra")).toString();
        put(gtkFile(), read(gtkFile()) + lineOf("Baixados"));               // another process, a moment ago: this one has not heard of it yet
        page->togglePin(uri);
        QCOMPARE(names(gtkFile()), (QStringList{u"Projetos"_s, u"Fotos da viagem"_s, u"Música nova"_s, u"Baixados"_s, u"Outra"_s}));
        QVERIFY(page->isPinned(uri));
        page->togglePin(uri);
        QCOMPARE(names(gtkFile()), (QStringList{u"Projetos"_s, u"Fotos da viagem"_s, u"Música nova"_s, u"Baixados"_s}));
        QVERIFY(!page->isPinned(uri));
    }

    // Every place that pins, while another process writes the same file: nothing of either is lost.
    void everyWayToPinKeepsWhatAnotherProcessWritesMeanwhile_data() {
        QTest::addColumn<int>("way");
        QTest::newRow("menu of the folder") << 0;
        QTest::newRow("This PC") << 1;
        QTest::newRow("Home") << 2;
    }
    void everyWayToPinKeepsWhatAnotherProcessWritesMeanwhile() {
        QFETCH(int, way);
        constexpr int kOther = 40, kHere = 20;
        window_->chdir(Fm::FilePath::fromUri("computer:///"));
        QTRY_VERIFY(window_->findChild<ExplorerComputerPage*>());
        auto* page = window_->findChild<ExplorerComputerPage*>();
        ExplorerGioHomeSource home(nullptr);
        const auto infoOf = [](const QString& path) {
            Fm::GFileInfoPtr info{g_file_query_info(fp(path).gfile().get(), "standard::*,unix::*,time::*,access::*,id::*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr), false};
            return std::make_shared<const Fm::FileInfo>(info, fp(path));
        };
        const auto toggle = [&](const QString& path, bool pinned) {
            const QString uri = QUrl::fromLocalFile(path).toString();
            if(way == 1) page->togglePin(uri);
            else if(way == 2) home.setPinned(uri, pinned);
            else {
                Fm::FileInfoList files;
                files.push_back(infoOf(path));
                Fm::FileMenu menu(files, files.front(), fp(at("fx")));
                ExplorerContextMenu::styleClassicFileMenu(&menu, {}, false);
                auto* pin = menu.findChild<QAction*>(u"explorerClassicPin"_s);
                QVERIFY(pin);
                pin->trigger();
            }
        };
        for(int i = 0; i < kHere; ++i) QDir().mkpath(at("fx/aqui") + QString::number(i));
        QProcess other;
        const QString stop = at("fx/pare");   // it goes on until this exists: the two overlap on a busy machine too
        QFile::remove(stop);
        other.start(QCoreApplication::applicationFilePath(), {u"--writer"_s, u"7"_s, QString::number(kOther), stop});
        QVERIFY(other.waitForStarted());
        QTRY_VERIFY(read(gtkFile()).contains("w7-1\n"));                    // it is at it
        for(int i = 0; i < kHere; ++i) {
            toggle(at("fx/aqui") + QString::number(i), true);
            if(i % 4 == 0) toggle(at("fx/aqui") + QString::number(i), false);
            QCoreApplication::processEvents();
        }
        QCOMPARE(other.state(), QProcess::Running);
        put(stop, "x");
        QTRY_COMPARE_WITH_TIMEOUT(other.state(), QProcess::NotRunning, 60000);
        QCOMPARE(other.exitCode(), 0);
        QTRY_VERIFY(!names(gtkFile()).contains(u"aqui0"_s));
        QStringList want{u"Projetos"_s, u"Fotos da viagem"_s, u"Música nova"_s}, have = names(gtkFile());
        for(int i = 0; i < kHere; ++i) if(i % 4) want << u"aqui%1"_s.arg(i);
        for(int i = 0; i < kOther; ++i) if(i % 5) want << u"w7-%1"_s.arg(i);
        want.sort();
        have.sort();
        QCOMPARE(have, want);
        const auto hidden = ExplorerQuickAccess::instance()->hiddenPlaces();
        for(const QString& place : hidden) ExplorerQuickAccess::instance()->setHidden(place, false);
    }

    // A process that hears of nothing (no inotify left) unpins one place, another process another one; the first saves its settings: both stay.
    void aDeafProcessDoesNotBringAPlaceBack() {
        const QString one = ExplorerLibraries::placeOf(at("Downloads")), two = ExplorerLibraries::placeOf(at("Documents"));
        Settings deaf;
        QVERIFY(deaf.load(kProfile));
        ExplorerQuickAccess::instance()->setHidden(one, true);
        deaf.setHiddenPlace(one, true);                                     // the copy its window goes by
        ExplorerQuickAccess::instance()->setHidden(two, true);
        deaf.setDetailsPaneWidth(431);
        QVERIFY(deaf.save());
        QCOMPARE(ExplorerQuickAccess::hiddenPlacesIn(read(profileDir() + u"/settings.conf"_s)), (QStringList{one, two}));
        QVERIFY(read(profileDir() + u"/settings.conf"_s).contains("DetailsPaneWidth=431"));
        Settings fresh;                                                     // and a profile is read as before
        QVERIFY(fresh.load(kProfile));
        QCOMPARE(fresh.getHiddenPlaces(), (QSet<QString>{one, two}));
    }

    // Processes that pin, unpin and hide at the same time: every change of every one is in the files at the end.
    void simultaneousWritersLoseNothing() {
        constexpr int kWriters = 3, kEach = 25;
        std::vector<std::unique_ptr<QProcess>> writers;
        for(int w = 0; w < kWriters; ++w) {
            writers.push_back(std::make_unique<QProcess>());
            writers.back()->start(QCoreApplication::applicationFilePath(), {u"--writer"_s, QString::number(w), QString::number(kEach)});
        }
        for(auto& w : writers) { QVERIFY(w->waitForFinished(120000)); QCOMPARE(w->exitCode(), 0); }
        QStringList missing;
        const QByteArray bookmarks = read(QString::fromUtf8(Fm::Bookmarks::globalInstance()->bookmarksFile().localPath().get()));
        const QStringList hidden = ExplorerQuickAccess::hiddenPlacesIn(read(profileDir() + u"/settings.conf"_s));
        for(int w = 0; w < kWriters; ++w)
            for(int i = 0; i < kEach; ++i) {
                const QString name = u"w%1-%2"_s.arg(w).arg(i);
                if(bookmarks.count(QByteArray(name.toUtf8() + '\n')) != (i % 5 == 0 ? 0 : 1)) missing << u"pin "_s + name;
                if(hidden.contains(at("fx/") + name) != (i % 5 != 0)) missing << u"hidden "_s + name;
            }
        QVERIFY2(missing.isEmpty(), qPrintable(QString::number(missing.size()) + u": "_s + missing.mid(0, 12).join(u", "_s)));
        QVERIFY(bookmarks.contains("Projetos"));   // what was there stays
        // and the app that was open all along shows them
        QTRY_VERIFY(rowOf(pane(), u"w0-1"_s).isValid() && rowOf(pane(), u"w2-24"_s).isValid());
    }

    void theHiddenPlacesAreReadAsQSettingsWritesThem_data() {
        QTest::addColumn<QStringList>("list");
        QTest::newRow("none") << QStringList();
        QTest::newRow("one") << QStringList{u"/home/x/Downloads"_s};
        QTest::newRow("several") << QStringList{u"/home/x/Área de Trabalho"_s, u"trash:///"_s, u"network:///"_s};
        QTest::newRow("commas, quotes, backslashes") << QStringList{u"/a, b"_s, u"/c\"d"_s, u"/e\\f"_s, u"/g;h=i"_s, u"/j\\x41"_s};
        QTest::newRow("spaces at the ends") << QStringList{u" /a "_s, u"/b "_s, u"/c"_s};
        QTest::newRow("at signs") << QStringList{u"@Invalid()"_s, u"@x"_s};
        QTest::newRow("one at sign") << QStringList{u"@x"_s};
        QTest::newRow("control characters") << QStringList{u"/a\nb"_s, u"/c\td"_s, u"/e\u0001f"_s, u"/g\u007fh"_s};
        QTest::newRow("other scripts") << QStringList{u"/日本語"_s, u"/😀 x"_s, u"/اردو"_s};
    }
    void theHiddenPlacesAreReadAsQSettingsWritesThem() {
        QFETCH(QStringList, list);
        const QString file = at("fx/one.conf");
        QFile::remove(file);
        {
            QSettings s(file, QSettings::IniFormat);
            s.setValue(u"Other/HiddenPlaces"_s, QStringList{u"/no"_s});
            s.setValue(u"Places/HiddenPlaces"_s, list);
            s.setValue(u"Places/Zzz"_s, 1);
        }
        QCOMPARE(ExplorerQuickAccess::hiddenPlacesIn(read(file)), list);
    }

    // The profile of someone who never saved one: the dialog creates it only when asked to change something.
    void aProfileThatDoesNotExistYet() {
        QTemporaryDir other{QDir::tempPath() + u"/fdn-XXXXXX"_s};
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(u"XDG_CONFIG_HOME"_s, other.path());
        const QString folder = other.path() + u"/explorerqt/"_s + kProfile;
        Dialog first(at("Documents"), u"open"_s, {}, env), second(at("Documents"), u"open"_s, {}, env);
        QVERIFY(texts(first.rows()).contains(u"Downloads"_s) && texts(second.rows()).contains(u"Downloads"_s));
        QVERIFY(!QFileInfo::exists(folder));
        QVERIFY(first.ask({{u"do"_s, u"trigger"_s}, {u"row"_s, u"Downloads"_s}, {u"item"_s, u"Desafixar do Acesso rápido"_s}}).value(u"triggered"_s).toBool());
        QTRY_VERIFY(!texts(first.rows()).contains(u"Downloads"_s));
        QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList{u"settings.conf"_s});
        QTRY_VERIFY(!texts(second.rows()).contains(u"Downloads"_s));   // it was watching for the profile to appear
    }

    // Someone who still has only the folder of the former name: a change made in the dialog must not stand in the way of bringing it over.
    void aChangeInTheDialogBringsTheProfileOfTheFormerNameAlong() {
        for(const bool library : {false, true}) {
            QTemporaryDir other{QDir::tempPath() + u"/fdm-XXXXXX"_s};
            const QString was = other.path() + u"/win11-explorer-qt/"_s + kProfile, is = other.path() + u"/explorerqt/"_s + kProfile;
            put(was + u"/settings.conf"_s, "[Places]\nHiddenPlaces=" + ExplorerLibraries::placeOf(at("Music")).toUtf8() + "\n\n[Window]\nDetailsPaneWidth=417\n");
            if(library) put(was + u"/libraries.json"_s, "{\"version\":1,\"libraries\":{\"downloads\":{\"visible\":true}}}");
            const auto before = digest(other.path() + u"/win11-explorer-qt"_s);
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(u"XDG_CONFIG_HOME"_s, other.path());
            Dialog dialog(at("Documents"), u"open"_s, {}, env);
            QVERIFY(texts(dialog.rows()).contains(u"Downloads"_s));
            QVERIFY(!QFileInfo::exists(other.path() + u"/explorerqt"_s));      // opening copies nothing
            QVERIFY(dialog.ask({{u"do"_s, u"trigger"_s}, {u"row"_s, u"Downloads"_s}, {u"item"_s, u"Desafixar do Acesso rápido"_s}}).value(u"triggered"_s).toBool());
            QTRY_VERIFY(!texts(dialog.rows()).contains(u"Downloads"_s));
            const QByteArray settings = read(is + u"/settings.conf"_s);
            QVERIFY2(settings.contains("DetailsPaneWidth=417"), "the settings of the former name are left behind for good");
            const QStringList hidden = ExplorerQuickAccess::hiddenPlacesIn(settings);
            QVERIFY(hidden.contains(ExplorerLibraries::placeOf(at("Music"))) && hidden.contains(ExplorerLibraries::placeOf(at("Downloads"))));
            QTRY_VERIFY(!texts(dialog.rows()).contains(u"Músicas"_s));         // and the pane goes by it from now on
            QCOMPARE(QFileInfo::exists(is + u"/libraries.json"_s), library);
            QCOMPARE(digest(other.path() + u"/win11-explorer-qt"_s), before);
        }
    }

    // (A PINNED FOLDER there still stops the dialog and the app: libfm looks for <folder>/.directory when it reads the bookmarks.)
    // A library on a mount that never answers (a real hung FUSE): the dialog opens, shows it, and its pane works.
    void aLibraryOnADeadMountDoesNotStopTheDialog() {
        QProcess probe;
        probe.start(u"unshare"_s, {u"-Urm"_s, u"true"_s});
        if(!probe.waitForFinished(5000) || probe.exitCode() != 0 || !QFile::exists(u"/dev/fuse"_s)) QSKIP("no user namespaces or no /dev/fuse");
        QTemporaryDir root{QDir::tempPath() + u"/fdh-XXXXXX"_s};
        const QString mnt = root.path() + u"/mnt"_s;
        QVERIFY(QDir().mkpath(mnt));
        QVERIFY(QFile::link(mnt + u"/lib"_s, root.path() + u"/link"_s));
        libraries([&](ExplorerLibraries::State& s) {
            s.libraries[ExplorerLibraries::Downloads].path = mnt + u"/lib"_s;
            s.libraries[ExplorerLibraries::Desktop].path = root.path() + u"/link"_s;
        });
        QElapsedTimer clock;
        clock.start();
        Dialog dialog(at("Documents"), u"open"_s, {u"unshare"_s, u"-Urm"_s, u"python3"_s, QStringLiteral(HUNG_FUSE_SCRIPT), mnt});
        const QJsonArray rows = dialog.ask({{u"do"_s, u"snap"_s}}, 12000).value(u"rows"_s).toArray();
        QVERIFY2(!rows.isEmpty(), "the dialog did not open: it waits for the dead mount");
        QVERIFY2(texts(rows).contains(u"Downloads"_s) && texts(rows).contains(u"Área de Trabalho"_s), qPrintable(texts(rows).join(u' ')));
        for(const QString& row : {u"Downloads"_s, u"Área de Trabalho"_s})
            QVERIFY2(!dialog.ask({{u"do"_s, u"menu"_s}, {u"row"_s, row}}, 8000).value(u"rows"_s).toArray().isEmpty(), qPrintable(row));
        QVERIFY(dialog.ask({{u"do"_s, u"trigger"_s}, {u"row"_s, u"Downloads"_s}, {u"item"_s, u"Desafixar do Acesso rápido"_s}}, 8000).value(u"triggered"_s).toBool());
        QTRY_VERIFY(!texts(dialog.rows()).contains(u"Downloads"_s));
        QCOMPARE(dialog.ask({{u"do"_s, u"click"_s}, {u"row"_s, u"Documentos"_s}}, 8000).value(u"directory"_s).toString(), at("Documents"));
    }
};

int main(int argc, char** argv) {
    if(argc >= 4 && qstrcmp(argv[1], "--writer") == 0) {   // one of the processes of simultaneousWritersLoseNothing (HOME is the parent's private one)
        QCoreApplication app(argc, argv);
        g_home = qEnvironmentVariable("HOME");
        QCoreApplication::setApplicationName(QStringLiteral("explorerqt"));
        ExplorerLibraries::setProfile(kProfile);
        auto* access = ExplorerQuickAccess::instance();
        const auto keep = Fm::Bookmarks::globalInstance();
        for(int i = 0; i < atoi(argv[3]); ++i) {
            const QString path = at("fx/") + u"w%1-%2"_s.arg(QString::fromLatin1(argv[2])).arg(i);
            ExplorerQuickAccess::pin(fp(path));
            access->setHidden(path, true);
            QCoreApplication::processEvents();
            if(i % 5 == 0) { ExplorerQuickAccess::unpin(fp(path)); access->setHidden(path, false); }
            QCoreApplication::processEvents();
        }
        while(argc > 4 && !QFileInfo::exists(QString::fromLocal8Bit(argv[4]))) {   // and goes on writing, with a list that does not grow
            ExplorerQuickAccess::pin(fp(at("fx/w7-x")));
            QTest::qWait(5);
            ExplorerQuickAccess::unpin(fp(at("fx/w7-x")));
            QTest::qWait(5);
        }
        QTest::qWait(50);   // whatever libfm still wanted to write
        return 0;
    }
    QTemporaryDir root{QDir::tempPath() + u"/fdn-XXXXXX"_s};
    if(!root.isValid()) return 2;
    g_home = root.path() + QStringLiteral("/h");
    for(const char* d : {"", "/.config/gtk-3.0", "/.local/share", "/.cache", "/.state", "/Desktop", "/Documents", "/Downloads", "/Music", "/Pictures", "/Videos"}) QDir().mkpath(g_home + QString::fromLatin1(d));
    qputenv("QT_QPA_PLATFORMTHEME", "");
    for(const char* v : {"GTK_THEME", "QT_STYLE_OVERRIDE", "LANGUAGE"}) qunsetenv(v);
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=").append((root.path() + QStringLiteral("/no-session-bus")).toUtf8()));
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("HOME", g_home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (g_home + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (g_home + QStringLiteral("/.local/share")).toUtf8());
    qputenv("XDG_CACHE_HOME", (g_home + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (g_home + QStringLiteral("/.state")).toUtf8());
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("EXPLORERQT_LANG", "system");   // the source language (Portuguese), in both processes
    put(g_home + u"/.config/gtk-3.0/bookmarks"_s, "file://" + QUrl::toPercentEncoding(g_home + u"/fx/Projetos"_s, "/") + " Projetos\n");
    QByteArray a0 = argv[0], a1 = "-p", a2 = kProfile.toLatin1();
    char* appArgv[] = {a0.data(), a1.data(), a2.data(), nullptr};
    int appArgc = 3;
    Application app(appArgc, appArgv);
    g_app = &app;
    app.init();
    app.settings().load(kProfile);
    Fm::FolderConfig::init((root.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    FdNavSyncTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_fdnavsync.moc"
