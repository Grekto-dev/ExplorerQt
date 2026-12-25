// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The LIST of the modern (Windows 11) context menus against the reference (docs/fidelity/context-menu-modern-list.json, read at run time: no
// Windows image is needed): rows, order, separators, shortcuts, icons, submenus, heights, columns, the bridge to the classic menu ("Mostrar mais
// opções") and every row that does something. Our menus are built offscreen and shown for real (QMenu::grab).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorerchrome.h"
#include "explorercontextmenu.h"
#include "exploreranimation.h"
#include "explorerimagerotate.h"
#include "explorermenuconfig.h"
#include "explorermenustore.h"
#include "explorerwallpaper.h"
#include "explorerpopupmotion.h"
#include <QtTest>
#include <QAbstractAnimation>
#include <csignal>
#include <gio/gio.h>
#include <QAction>
#include <QClipboard>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMimeData>
#include <QProcess>
#include <QTemporaryDir>
#include <QTranslator>
#include <QWidgetAction>
#include <QContextMenuEvent>
#include <QItemSelectionModel>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folderconfig.h>

#include <cstdlib>
#include <time.h>

// ---- cost counters: the allocations of the main thread (glibc's own entry points, so the numbers are the same with any Qt build) -------------------
// Defined here and exported (ENABLE_EXPORTS in tests/CMakeLists.txt) so that the libraries bind to them. Not active under a sanitizer.
namespace { thread_local unsigned long t_mallocs = 0; thread_local bool t_counting = false; }
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
constexpr bool kCountsMallocs = false;   // the sanitizer owns malloc: no counter, the budget slot checks the structure only
#else
constexpr bool kCountsMallocs = true;
extern "C" {
void* __libc_malloc(size_t); void* __libc_calloc(size_t, size_t); void* __libc_realloc(void*, size_t);
__attribute__((visibility("default"))) void* malloc(size_t n) { if(t_counting) ++t_mallocs; return __libc_malloc(n); }
__attribute__((visibility("default"))) void* calloc(size_t a, size_t b) { if(t_counting) ++t_mallocs; return __libc_calloc(a, b); }
__attribute__((visibility("default"))) void* realloc(void* p, size_t n) { if(t_counting) ++t_mallocs; return __libc_realloc(p, n); }
}
#endif

using namespace Qt::StringLiterals;
namespace ECM = PCManFM::ExplorerContextMenu;

namespace {
QPalette darkPalette() {
    QPalette d;
    d.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); d.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
    d.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); d.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
    return d;
}
QPalette lightPalette() {
    QPalette l; l.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0)); l.setColor(QPalette::WindowText, Qt::black);
    l.setColor(QPalette::Base, Qt::white); l.setColor(QPalette::Text, Qt::black);
    return l;
}
bool near(const QColor& a, const QColor& b, int tol) { return qAbs(a.red() - b.red()) <= tol && qAbs(a.green() - b.green()) <= tol && qAbs(a.blue() - b.blue()) <= tol; }

struct Row {
    QString label, shortcut;
    bool separator = false, submenu = false, icon = false, enabled = true;
    QAction* action = nullptr;
};
QString plain(const QString& text) { QString t = text.section(QLatin1Char('\t'), 0, 0); t.remove(QLatin1Char('&')); return t; }
QList<Row> rowsOf(QMenu& menu) {
    QList<Row> rows;
    for(QAction* a : menu.actions()) {
        if(!a->isVisible() || qobject_cast<QWidgetAction*>(a)) continue;
        Row r; r.action = a; r.separator = a->isSeparator();
        if(!r.separator) {
            r.label = plain(a->text()); r.shortcut = a->property("explorerShortcut").toString();
            r.submenu = a->menu() != nullptr; r.enabled = a->isEnabled();
            if(!a->icon().isNull()) {
                const QImage im = a->icon().pixmap(16, 16).toImage().convertToFormat(QImage::Format_ARGB32);
                for(int y = 0; y < im.height() && !r.icon; ++y) for(int x = 0; x < im.width(); ++x) if(qAlpha(im.pixel(x, y)) > 40) { r.icon = true; break; }
            }
        }
        rows << r;
    }
    return rows;
}
QList<QStringList> groupsOf(const QList<Row>& rows) {
    QList<QStringList> g{QStringList()};
    for(const Row& r : rows) { if(r.separator) { if(!g.last().isEmpty()) g << QStringList(); } else g.last() << r.label; }
    if(g.last().isEmpty()) g.removeLast();
    return g;
}
bool textEditorConfigured() {
    GAppInfo* app = g_app_info_get_default_for_type("text/plain", FALSE);
    if(app) g_object_unref(app);
    return app != nullptr;
}
}   // namespace

class CtxModernListTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_{QDir::tempPath() + u"/ml-XXXXXX"_s};
    QJsonObject ref_, targets_;
    struct Calls { int rotateRight = 0, rotateLeft = 0, wallpaper = 0, zip = 0, more = 0, view = 0; QPoint morePos; } calls_;

    ECM::ModernListHooks hooks() {
        ECM::ModernListHooks h;
        h.rotateRight = [this] { ++calls_.rotateRight; }; h.rotateLeft = [this] { ++calls_.rotateLeft; };
        h.setAsBackground = [this] { ++calls_.wallpaper; }; h.compressToZip = [this] { ++calls_.zip; };
        h.showMore = [this](const QPoint& at) { ++calls_.more; calls_.morePos = at; };
        h.fillViewMenu = [this](QMenu* sub) { ++calls_.view; sub->addAction(u"Detalhes"_s)->setCheckable(true); sub->addAction(u"Lista"_s); };
        return h;
    }
    Fm::FileInfoList infosFor(const QStringList& names, const QList<bool>& dirs, Fm::FilePath* parent = nullptr) {
        Fm::FileInfoList infos;
        for(int i = 0; i < names.size(); ++i) {
            const QString full = QDir(dir_.path()).filePath(names[i]);
            if(dirs[i]) QDir().mkpath(full);
            else if(names[i].endsWith(u".jpg"_s)) { QImage im(4, 4, QImage::Format_RGB32); im.fill(Qt::red); im.save(full, "JPG"); }
            else { QFile f(full); f.open(QIODevice::WriteOnly); f.write("x"); }
            const Fm::FilePath path = Fm::FilePath::fromLocalPath(full.toUtf8().constData());
            GFileInfo* gi = g_file_query_info(path.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
            infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, path.parent()));
            if(parent) *parent = path.parent();
        }
        return infos;
    }
    Fm::FileInfoList trashInfos(Fm::FilePath* parent) {
        GFileInfo* gi = g_file_info_new();
        g_file_info_set_name(gi, "velho.txt"); g_file_info_set_display_name(gi, "velho.txt"); g_file_info_set_file_type(gi, G_FILE_TYPE_REGULAR);
        g_file_info_set_content_type(gi, "text/plain");
        const Fm::FilePath path = Fm::FilePath::fromUri("trash:///velho.txt"); *parent = Fm::FilePath::fromUri("trash:///");
        Fm::FileInfoList infos; infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, *parent)); return infos;
    }
    // A file menu exactly as View::prepareFileMenu builds it in the modern layout (icon row, then the list), with the actions View adds to folders.
    struct Case {
        Fm::FileInfoList infos; Fm::FilePath parent; std::unique_ptr<Fm::FileMenu> menu; std::unique_ptr<PCManFM::MainWindow> window; std::unique_ptr<Fm::FolderMenu> folderMenu;
        PCManFM::MainWindow* sharedWindow = nullptr;   // the cost slots build many menus on one window / one set of infos
        QMenu* shown() { return menu ? static_cast<QMenu*>(menu.get()) : static_cast<QMenu*>(folderMenu.get()); }
    };
    void build(Case& c, const QString& kind, bool dark) {
        const QPalette wanted = dark ? darkPalette() : lightPalette();
        if(QApplication::palette() != wanted) QApplication::setPalette(wanted);   // a palette change repolishes every widget: not once per menu in the cost slots
        ECM::FileMenuParts parts;
        if(kind == u"background"_s || kind == u"trash-background"_s) {
            if(!c.sharedWindow) {
                c.window = std::make_unique<PCManFM::MainWindow>(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
                c.window->resize(900, 600); c.window->show(); QVERIFY(QTest::qWaitForWindowExposed(c.window.get())); QTest::qWait(250);
                QTRY_VERIFY(c.window->currentPage() && c.window->currentPage()->folderView() && c.window->currentPage()->folderView()->folderInfo());
            }
            PCManFM::MainWindow* win = c.sharedWindow ? c.sharedWindow : c.window.get();
            phase(-1);
            c.folderMenu = std::make_unique<Fm::FolderMenu>(win->currentPage()->folderView());
            auto* terminal = new QAction(u"Abrir no &Terminal"_s, c.folderMenu.get());
            ECM::FolderMenuParts fp; fp.terminal = terminal;
            phase(0);
            PCManFM::explorerStyleFolderMenu(c.folderMenu.get(), QPoint(20, 10));
            phase(1);
            if(!qEnvironmentVariableIsSet("CTXLIST_NOLIST")) ECM::styleModernFolderList(c.folderMenu.get(), fp, true, Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()), hooks());
            phase(2);
            ECM::customizeModernFolderMenu(c.folderMenu.get(), fp, Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
            phase(3);
            return;
        }
        if(!c.infos.empty()) {}
        else if(kind == u"txt"_s) c.infos = infosFor({u"relatorio.txt"_s}, {false}, &c.parent);
        else if(kind == u"jpg"_s) c.infos = infosFor({u"foto.jpg"_s}, {false}, &c.parent);
        else if(kind == u"folder"_s) c.infos = infosFor({u"Pasta"_s}, {true}, &c.parent);
        else if(kind == u"multi-txt"_s) c.infos = infosFor({u"a.txt"_s, u"b.txt"_s}, {false, false}, &c.parent);
        else if(kind == u"mixed"_s) c.infos = infosFor({u"Pasta"_s, u"relatorio.txt"_s}, {true, false}, &c.parent);
        else if(kind == u"trash-item"_s) c.infos = trashInfos(&c.parent);
        phase(-1);
        c.menu = std::make_unique<Fm::FileMenu>(c.infos, c.infos.front(), c.parent);
        const bool allDirs = std::all_of(c.infos.begin(), c.infos.end(), [](const auto& f) { return f->isDir(); });
        if(allDirs) {   // what View adds for folders
            parts.newTab = new QAction(u"Abrir em nova &guia"_s, c.menu.get()); parts.newWindow = new QAction(u"Abrir em nova &janela"_s, c.menu.get());
            parts.terminal = new QAction(u"Abrir no &Terminal"_s, c.menu.get());
            c.menu->insertAction(c.menu->separator1(), parts.newTab); c.menu->insertAction(c.menu->separator1(), parts.newWindow); c.menu->insertAction(c.menu->separator1(), parts.terminal);
        }
        phase(0);
        PCManFM::explorerStyleFileMenu(c.menu.get(), QPoint(20, 10));
        phase(1);
        if(!qEnvironmentVariableIsSet("CTXLIST_NOLIST")) ECM::styleModernFileList(c.menu.get(), parts, true, hooks());   // CTXLIST_NOLIST: the previous layout (icon row + libfm's list), for the A/B of the cost
        phase(2);
        ECM::customizeModernFileMenu(c.menu.get(), parts);
        phase(3);
    }
    static void show(QMenu& menu, const QPoint& pos = QPoint(20, 10)) { menu.popup(pos); QTest::qWaitForWindowExposed(&menu); QTest::qWait(120); }
    static QImage grabOf(QMenu& menu) { return menu.grab().toImage().convertToFormat(QImage::Format_ARGB32); }
    static void park(QMenu& menu) { QTest::mouseMove(&menu, QPoint(menu.width() - 2, menu.height() - 2)); QTest::mouseMove(&menu, QPoint(menu.width() - 3, menu.height() - 3)); QTest::qWait(40); }

    // the rows the reference says ExplorerQt shows, by condition of the environment (an editor, a wallpaper tool...), as groups
    QList<QStringList> expectedGroups(const QString& kind, int* separators = nullptr, QList<QJsonObject>* kept = nullptr) {
        const QJsonArray rows = targets_[kind].toObject()[u"rows"_s].toArray();
        const bool trash = kind.startsWith(u"trash"_s);
        const auto present = [&](const QString& cond) {
            if(cond.isEmpty() || cond == u"openWith"_s || cond == u"pin"_s || cond == u"terminal"_s || cond == u"create"_s || cond == u"view"_s || cond == u"copyPath"_s) return true;
            if(cond == u"sendTo"_s) return !trash && !kind.contains(u"mixed"_s) && !kind.contains(u"folder"_s);   // files only, local
            if(cond == u"compress"_s) return !trash;
            // the reference's photo row is the Windows (Notepad on every file); here it is the option "only on compatible files", on by default
            if(cond == u"editor"_s) return textEditorConfigured() && (kind != u"jpg"_s || !PCManFM::ExplorerMenuConfig::editorOnlyCompatible(PCManFM::ExplorerMenuStore::current()));
            if(cond == u"rotate"_s) return PCManFM::ExplorerImageRotate::anySupported({QByteArray("image/jpeg")});
            if(cond == u"wallpaper"_s) return PCManFM::ExplorerWallpaper::capability().available && PCManFM::ExplorerWallpaper::mimeSupported(QByteArray("image/jpeg"));
            return false;
        };
        QList<QStringList> groups; QStringList cur; int seps = 0;
        for(const QJsonValue& v : rows) {
            const QJsonObject r = v.toObject(), o = r[u"ours"_s].toObject();
            if(r[u"sep_before"_s].toBool() && !cur.isEmpty()) { groups << cur; cur.clear(); ++seps; }
            if(o[u"status"_s].toString() == u"omitted"_s || !present(o[u"cond"_s].toString())) continue;
            cur << o[u"label"_s].toString(); if(kept) *kept << r;
        }
        if(!cur.isEmpty()) groups << cur;
        if(separators) *separators = int(groups.size()) - 1;
        return groups;
    }

    // ---- cost of the popup (CPU time of this thread and allocations; the numbers go to docs/fidelity/context-menu-modern-list.md) ------------------
    // phase accounting of build() (cost slots only): 0 = libfm menu, 1 = icon row, 2 = list, 3 = customisation
    qint64 showPhaseNs_[3] = {};   // popup() | the events it queues (paint, polish) | close + delete
    qint64 phaseNs_[5] = {}; unsigned long phaseMallocs_[5] = {}; qint64 phaseLast_ = 0; unsigned long phaseLastM_ = 0;
    void phase(int i) { if(!t_counting) return; const qint64 t = cpuNs(); const unsigned long m = t_mallocs; if(i >= 0) { phaseNs_[i] += t - phaseLast_; phaseMallocs_[i] += m - phaseLastM_; } phaseLast_ = t; phaseLastM_ = m; }
    static qint64 cpuNs() { timespec ts; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return qint64(ts.tv_sec) * 1000000000 + ts.tv_nsec; }
    struct Cost { qint64 buildNs = 0, showNs = 0; unsigned long mallocs = 0; };
    // one right click on `kind`: build (libfm menu + the app's styling + the list) and show + close + delete; the infos / window are shared
    void popupOnce(Case& proto, const QString& kind, Cost* out) {
        Case c; c.infos = proto.infos; c.parent = proto.parent; c.sharedWindow = proto.window.get();
        const qint64 t0 = cpuNs(); t_mallocs = 0; t_counting = true; phaseLast_ = t0; phaseLastM_ = 0;
        build(c, kind, false);
        t_counting = false; const unsigned long mallocs = t_mallocs; const qint64 t1 = cpuNs();
        QMenu* m = c.shown(); m->popup(QPoint(20, 10)); const qint64 ta = cpuNs(); QCoreApplication::processEvents(); const qint64 tb = cpuNs(); m->close(); c.menu.reset(); c.folderMenu.reset(); QCoreApplication::processEvents();
        const qint64 t2 = cpuNs();
        showPhaseNs_[0] += ta - t1; showPhaseNs_[1] += tb - ta; showPhaseNs_[2] += t2 - tb;
        if(out) { out->buildNs = t1 - t0; out->showNs = t2 - t1; out->mallocs = mallocs; }
    }
private Q_SLOTS:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        QFile f(QStringLiteral(CTXLIST_REFERENCE));
        QVERIFY2(f.open(QIODevice::ReadOnly), "the reference file is part of the repository");
        ref_ = QJsonDocument::fromJson(f.readAll()).object();
        targets_ = ref_[u"targets"_s].toObject();
        QVERIFY(targets_.size() >= 10);
        QDir().mkpath(qEnvironmentVariable("HOME") + u"/Documents"_s);   // a real "Enviar para" destination
    }
    void init() { calls_ = Calls(); }
    void cleanup() { QApplication::clipboard()->clear(); QApplication::setPalette(lightPalette()); QDir().mkpath(qEnvironmentVariable("HOME") + u"/Documents"_s); }

    // ---- cost of the popup (CPU time of this thread and allocations; the numbers go to docs/fidelity/context-menu-modern-list.md) ------------------
    void popupCost_data() { QTest::addColumn<QString>("kind"); for(const char* k : {"txt", "jpg", "folder", "background"}) QTest::newRow(k) << QString::fromLatin1(k); }
    void popupCost() {
        if(qEnvironmentVariableIsEmpty("CTXLIST_BENCH")) QSKIP("set CTXLIST_BENCH=<runs> to time the popup (CPU time of the thread, one core)");
        QFETCH(QString, kind);
        const int runs = qMax(5, qEnvironmentVariableIntValue("CTXLIST_BENCH"));
        const auto keepBookmarks = Fm::Bookmarks::globalInstance();   // a window holds it in the application; without an owner every call would re-read the file
        Case proto; build(proto, kind, false); show(*proto.shown()); proto.shown()->close();
        Cost first; popupOnce(proto, kind, &first);
        std::fill(std::begin(phaseNs_), std::end(phaseNs_), 0); std::fill(std::begin(phaseMallocs_), std::end(phaseMallocs_), 0);   // the first popup of the process: nothing cached yet
        for(int i = 0; i < 2; ++i) popupOnce(proto, kind, nullptr);
        QList<qint64> b, sh; QList<unsigned long> mc; qint64 sum = 0;
        std::fill(std::begin(phaseNs_), std::end(phaseNs_), 0); std::fill(std::begin(phaseMallocs_), std::end(phaseMallocs_), 0); std::fill(std::begin(showPhaseNs_), std::end(showPhaseNs_), 0);
        for(int i = 0; i < runs; ++i) { Cost c; popupOnce(proto, kind, &c); b << c.buildNs; sh << c.showNs; mc << c.mallocs; sum += c.buildNs; }
        std::sort(b.begin(), b.end()); std::sort(sh.begin(), sh.end()); std::sort(mc.begin(), mc.end());
        qInfo().noquote() << u"POPUPCOST %1: build+style median %2 us (mean %6, min %3), show+close median %4 us, mallocs in build %5; first popup %7 us, %8 mallocs"_s
            .arg(kind).arg(b[runs / 2] / 1000).arg(b[0] / 1000).arg(sh[runs / 2] / 1000).arg(mc[runs / 2]).arg(sum / runs / 1000).arg(first.buildNs / 1000).arg(first.mallocs);
        qInfo().noquote() << u"POPUPSHOW %1 (mean us): popup() %2, events %3, close+delete %4"_s.arg(kind).arg(showPhaseNs_[0] / runs / 1000).arg(showPhaseNs_[1] / runs / 1000).arg(showPhaseNs_[2] / runs / 1000);
        qInfo().noquote() << u"POPUPPHASES %1 (mean us | mallocs): libfm menu %2 | %3, icon row %4 | %5, list %6 | %7, customisation %8 | %9"_s.arg(kind)
            .arg(phaseNs_[0] / runs / 1000).arg(phaseMallocs_[0] / runs).arg(phaseNs_[1] / runs / 1000).arg(phaseMallocs_[1] / runs)
            .arg(phaseNs_[2] / runs / 1000).arg(phaseMallocs_[2] / runs).arg(phaseNs_[3] / runs / 1000).arg(phaseMallocs_[3] / runs);
    }

    // ---- the budget of the popup: operations that must not repeat at every right click (counted, never timed) ----------------------------------------
    // Allocations of the main thread while one menu is built (libfm menu + icon row + list + customisation), after the first popup of the process has
    // filled the caches. Measured on the shipped code: txt 3711, jpg 5982, folder 3632, background 1319 (eager Send to / Compress to / View, the editor
    // looked up twice, the wallpaper probe at every click: 5023, 7429, 4056, 1331); the budget is the measure + 12 %.
    // "Editar no editor de texto" in the Windows 11 list follows the option "only on compatible files": on (default) = text only, off = every file
    void editorRowFollowsTheCompatibleFilesOption() {
        if(!textEditorConfigured()) QSKIP("no default text editor in this environment");
        namespace EMC = PCManFM::ExplorerMenuConfig;
        const auto set = [](bool on) { EMC::Config c = PCManFM::ExplorerMenuStore::current(); EMC::setEditorOnlyCompatible(&c, on); return PCManFM::ExplorerMenuStore::setCurrent(c); };
        const auto restore = qScopeGuard([&] { set(true); });
        for(const bool only : {true, false}) {
            QVERIFY(set(only));
            for(const QString kind : {u"txt"_s, u"jpg"_s, u"mixed"_s}) {
                Case c; build(c, kind, false); QMenu& menu = *c.shown(); show(menu);
                bool has = false;
                for(const Row& r : rowsOf(menu)) has = has || r.label == u"Editar no editor de texto"_s;
                menu.close();
                const bool want = kind != u"jpg"_s || !only;
                QVERIFY2(has == want, qPrintable(u"%1, option %2: %3"_s.arg(kind, only ? u"on"_s : u"off"_s, has ? u"shown"_s : u"missing"_s)));
            }
        }
    }
    void popupBuildBudget_data() {
        QTest::addColumn<QString>("kind"); QTest::addColumn<int>("maxMallocs"); QTest::addColumn<int>("lazySubmenus");
        QTest::newRow("txt") << u"txt"_s << 4160 << 2; QTest::newRow("jpg") << u"jpg"_s << 6700 << 2;
        QTest::newRow("folder") << u"folder"_s << 4070 << 1; QTest::newRow("background") << u"background"_s << 1480 << 1;
    }
    void popupBuildBudget() {
        QFETCH(QString, kind); QFETCH(int, maxMallocs); QFETCH(int, lazySubmenus);
        const auto keepBookmarks = Fm::Bookmarks::globalInstance();
        Case proto; build(proto, kind, false); show(*proto.shown()); proto.shown()->close();   // the first popup of the process fills the caches
        for(int i = 0; i < 2; ++i) popupOnce(proto, kind, nullptr);
        const ECM::CostCounters before = ECM::costCounters();
        unsigned long worst = 0;
        for(int i = 0; i < 4; ++i) { Cost c; popupOnce(proto, kind, &c); worst = qMax(worst, c.mallocs); }
        const ECM::CostCounters after = ECM::costCounters();
        QVERIFY2(after.iconFileReads == before.iconFileReads, qPrintable(u"%1 icon files read by 4 more popups: the icons are cached per (set, scheme, name)"_s.arg(after.iconFileReads - before.iconFileReads)));
        QVERIFY2(after.editorLookups == before.editorLookups, qPrintable(u"%1 text-editor lookups by 4 more popups"_s.arg(after.editorLookups - before.editorLookups)));
        QVERIFY2(after.wallpaperProbes == before.wallpaperProbes, qPrintable(u"%1 wallpaper capability probes by 4 more popups"_s.arg(after.wallpaperProbes - before.wallpaperProbes)));
        {   // the submenus are made when they open
            Case c; c.infos = proto.infos; c.parent = proto.parent; c.sharedWindow = proto.window.get(); calls_ = Calls();
            build(c, kind, false);
            QMenu& menu = *c.shown();
            QVERIFY2(ECM::lazyMenusPending(&menu) >= lazySubmenus, qPrintable(u"%1 submenus wait for their first opening, expected %2"_s.arg(ECM::lazyMenusPending(&menu)).arg(lazySubmenus)));
            QCOMPARE(calls_.view, 0);
            ECM::fillLazyMenus(&menu);
            QCOMPARE(ECM::lazyMenusPending(&menu), 0);
            QCOMPARE(calls_.view, kind == u"background"_s ? 1 : 0);
        }
        if(!kCountsMallocs) QSKIP("the sanitizer owns malloc: structure checked, allocations not counted");
        QVERIFY2(worst <= unsigned(maxMallocs), qPrintable(u"%1 allocations to build the %2 menu, budget %3"_s.arg(worst).arg(kind).arg(maxMallocs)));
    }

    // ---- (a) the rows, their order and the separators of every target -------------------------------------------------------
    void rowsMatchTheReference_data() {
        QTest::addColumn<QString>("kind"); QTest::addColumn<bool>("dark");
        for(const char* k : {"txt", "jpg", "folder", "multi-txt", "mixed", "trash-item", "background"}) { QTest::newRow(qPrintable(QString::fromLatin1(k) + u" light"_s)) << QString::fromLatin1(k) << false; QTest::newRow(qPrintable(QString::fromLatin1(k) + u" dark"_s)) << QString::fromLatin1(k) << true; }
    }
    void rowsMatchTheReference() {
        QFETCH(QString, kind); QFETCH(bool, dark);
        Case c; build(c, kind, dark); QMenu& menu = *c.shown(); show(menu);
        const QList<Row> rows = rowsOf(menu);
        if(const QString shots = qEnvironmentVariable("CTXLIST_SHOTS"); !shots.isEmpty()) { QDir().mkpath(shots); park(menu); grabOf(menu).save(shots + u"/%1-%2.png"_s.arg(kind, dark ? u"dark"_s : u"light"_s)); }
        QCOMPARE(groupsOf(rows), expectedGroups(kind));
        QVERIFY2(!rows.isEmpty() && !rows.last().separator && rows.last().label == u"Mostrar mais opções"_s, "the last row is the bridge to the classic menu");
        for(int i = 1; i < rows.size(); ++i) QVERIFY2(!(rows[i].separator && rows[i - 1].separator), "no empty group");
        menu.close();
    }
    // the shortcut shown at the right, the submenu arrow and the icon of EVERY row; Windows rows that do not exist here are not drawn dead
    void shortcutsSubmenusAndIconsOfEveryRow_data() { rowsMatchTheReference_data(); }
    void shortcutsSubmenusAndIconsOfEveryRow() {
        QFETCH(QString, kind); QFETCH(bool, dark);
        Case c; build(c, kind, dark); QMenu& menu = *c.shown(); show(menu);
        QList<QJsonObject> kept; expectedGroups(kind, nullptr, &kept);
        const QList<Row> rows = rowsOf(menu);
        QList<Row> real; for(const Row& r : rows) if(!r.separator) real << r;
        QVERIFY(real.size() >= kept.size());   // "Mostrar mais opções" is the bridge, listed in the reference as well
        for(int i = 0; i < real.size(); ++i) {
            const Row& r = real[i]; const QJsonObject ref = kept.value(i);
            QVERIFY2(r.icon, qPrintable(u"%1 has no 16 px icon"_s.arg(r.label)));
            QString wantKey = ref[u"shortcut"_s].toString().replace(u"Enter"_s, QKeySequence(Qt::Key_Enter).toString(QKeySequence::NativeText));
            // A key is shown only where the application really has it (the reference shows it): Ctrl+Shift+C ("Copy full path") works for ONE selected item
            if(r.label == u"Copiar como caminho"_s && (kind == u"multi-txt"_s || kind == u"mixed"_s)) wantKey.clear();
            QCOMPARE(r.shortcut, wantKey);
            QCOMPARE(r.submenu, ref[u"submenu"_s].toBool());
            QVERIFY2(r.enabled || r.label == u"Esvaziar Lixeira"_s, qPrintable(r.label + u" is greyed"_s));
        }
        // every omitted Windows row has a reason in the reference and is absent
        QStringList labels; for(const Row& r : real) labels << r.label;
        const QJsonArray all = targets_[kind].toObject()[u"rows"_s].toArray();
        for(const QJsonValue& v : all) {
            const QJsonObject o = v.toObject()[u"ours"_s].toObject();
            if(o[u"status"_s].toString() == u"omitted"_s) { QVERIFY2(!o[u"reason"_s].toString().isEmpty(), qPrintable(v.toObject()[u"label"_s].toString())); QVERIFY2(!labels.contains(v.toObject()[u"label"_s].toString()), qPrintable(u"dead row "_s + v.toObject()[u"label"_s].toString())); }
        }
        menu.close();
    }

    // ---- (b) heights, columns and ink --------------------------------------------------------------------------------------
    void heightFollowsTheMeasuredFormula_data() { rowsMatchTheReference_data(); }
    void heightFollowsTheMeasuredFormula() {
        QFETCH(QString, kind); QFETCH(bool, dark);
        Case c; build(c, kind, dark); QMenu& menu = *c.shown(); show(menu);
        const QList<Row> rows = rowsOf(menu);
        int n = 0, seps = 0; for(const Row& r : rows) { if(r.separator) ++seps; else ++n; }
        const bool iconRow = targets_[kind].toObject()[u"icon_row"_s].toBool() && menu.findChild<QWidget*>(u"explorerMenuActionBar"_s) != nullptr;
        // 1 border + (58 icon row + 1 divider + 3 air | 3 air) + 32 per row + 9 per separator + 3 air + 1 border
        const int want = 1 + (iconRow ? 62 : 3) + 32 * n + 9 * seps + 3 + 1;
        const int room = QGuiApplication::primaryScreen()->availableGeometry().height();
        if(want > room) { QVERIFY2(menu.height() <= room, "a menu taller than the screen is clamped to it"); menu.close(); return; }   // the small offscreen screens of the DPR entries
        QCOMPARE(menu.height(), want);
        for(const Row& r : rows) if(!r.separator) QCOMPARE(menu.actionGeometry(r.action).height(), 32);
        menu.close();
    }
    // Windows lays the list out by columns: the widest LABEL of the menu, an air gap, the widest SHORTCUT. (The old rule, "the row with a shortcut + 77 px", made
    // the folder menu 340 wide against the measured 307.) The menus whose reference has rows that are omitted here (Phone, Favorites, Copilot, Clipchamp...) are
    // narrower by their labels and are not compared: txt / multi-txt keep the icon row's 339.
    void widthFollowsTheWidestLabelAndTheWidestShortcut_data() {
        QTest::addColumn<QString>("kind"); QTest::addColumn<int>("tolerance");
        QTest::newRow("folder") << u"folder"_s << 2;
        QTest::newRow("background") << u"background"_s << 5;   // measured 277 / 276; the reference's gap between the columns is a little narrower here
        QTest::newRow("txt") << u"txt"_s << 2;
    }
    void widthFollowsTheWidestLabelAndTheWidestShortcut() {
        QFETCH(QString, kind); QFETCH(int, tolerance);
        Case c; build(c, kind, false); QMenu& menu = *c.shown(); show(menu); park(menu);
        const int want = targets_[kind].toObject()[u"size"_s].toArray()[0].toInt();
        QVERIFY2(qAbs(menu.width() - want) <= tolerance, qPrintable(u"%1 menu is %2 wide, measured %3"_s.arg(kind).arg(menu.width()).arg(want)));
        menu.close();
    }
    // Mirrored layout (Arabic, Hebrew): the shortcut column is on the LEFT with the same 17 px of air (it touched the edge: x 0) and the chevron too.
    void mirroredShortcutKeepsItsAirOnTheLeft() {
        QApplication::setLayoutDirection(Qt::RightToLeft);
        struct Restore { ~Restore() { QApplication::setLayoutDirection(Qt::LeftToRight); } } restore;
        Case c; build(c, u"txt"_s, false); QMenu& menu = *c.shown(); show(menu); park(menu);
        QCOMPARE(menu.layoutDirection(), Qt::RightToLeft);
        const QImage im = grabOf(menu);
        const QColor surface = im.pixelColor(menu.width() - 12, 200);
        const QList<Row> rows = rowsOf(menu);
        const Row* copyPath = nullptr; for(const Row& r : rows) if(r.label == u"Copiar como caminho"_s) copyPath = &r;
        QVERIFY(copyPath);
        const QRect cell = menu.actionGeometry(copyPath->action);
        int first = -1;
        for(int x = 2; x < menu.width() / 2 - 20 && first < 0; ++x) for(int y = cell.top() + 6; y < cell.bottom() - 4; ++y) if(!near(im.pixelColor(x, y), surface, 40)) { first = x; break; }
        QVERIFY2(first >= 0 && qAbs(first - 17) <= 3, qPrintable(u"the shortcut's ink starts at x %1 (want 17 +-3)"_s.arg(first)));
        menu.close();
    }
    void columnsOfTheTextAndTheShortcutAreWhereTheyAreMeasured_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void columnsOfTheTextAndTheShortcutAreWhereTheyAreMeasured() {
        QFETCH(bool, dark);
        Case c; build(c, u"txt"_s, dark); QMenu& menu = *c.shown(); show(menu); park(menu);
        const QImage im = grabOf(menu);
        QVERIFY2(qAbs(menu.width() - targets_[u"txt"_s].toObject()[u"size"_s].toArray()[0].toInt()) <= 2, qPrintable(u"txt menu is %1 wide"_s.arg(menu.width())));   // 339: the icon row (5 cells) decides
        const QColor surface = im.pixelColor(menu.width() - 12, 200);
        const QList<Row> rows = rowsOf(menu);
        const auto inkX = [&](const QRect& cell, int x0, int x1) { int lo = -1, hi = -1; for(int x = x0; x < x1; ++x) for(int y = cell.top() + 6; y < cell.bottom() - 4; ++y) if(!near(im.pixelColor(x, y), surface, 40)) { if(lo < 0) lo = x; hi = x; } return QPair<int, int>(lo, hi); };
        const Row* open = nullptr; const Row* copyPath = nullptr;
        for(const Row& r : rows) { if(r.label == u"Abrir"_s) open = &r; if(r.label == u"Copiar como caminho"_s) copyPath = &r; }
        QVERIFY(open && copyPath);
        // the icon box: x 16..31 (15 px inside the border); the label's ink starts at x 43 (+-2)
        const QRect cell = menu.actionGeometry(copyPath->action);
        const auto icon = inkX(cell, 8, 38 - 4); QVERIFY2(icon.first >= 14 && icon.second <= 33, qPrintable(u"icon ink %1..%2"_s.arg(icon.first).arg(icon.second)));
        const auto text = inkX(cell, 38, 200); QVERIFY2(qAbs(text.first - 43) <= 2, qPrintable(u"text ink starts at %1"_s.arg(text.first)));
        // the shortcut: right ink edge 17 px from the box's right edge (x 322 of 339), colour = the measured shortcut colour
        const auto sc = inkX(cell, menu.width() / 2 + 20, menu.width() - 2);
        {   // the shortcut is its own colour (#cfcfcf / #5f5f5f), not the label's
            const QColor want(dark ? u"#cfcfcf"_s : u"#5f5f5f"_s); int best = 255 * 3 + 1;
            for(int y = cell.top() + 6; y < cell.bottom() - 4; ++y) for(int x = sc.first; x <= sc.second; ++x) { const QColor c = im.pixelColor(x, y); best = qMin(best, qAbs(c.red() - want.red()) + qAbs(c.green() - want.green()) + qAbs(c.blue() - want.blue())); }
            QVERIFY2(best <= 12, qPrintable(u"closest shortcut pixel is %1 away from %2"_s.arg(best).arg(want.name())));
        }
        QVERIFY2(qAbs((menu.width() - 1 - sc.second) - 17) <= 3, qPrintable(u"shortcut ink ends at %1 of %2"_s.arg(sc.second).arg(menu.width())));
        // the chevron of a submenu row: ink 6 x 10 at about 19 px from the right edge
        const Row* with = nullptr; for(const Row& r : rows) if(r.submenu) { with = &r; break; }
        QVERIFY(with);
        const auto ch = inkX(menu.actionGeometry(with->action), menu.width() - 40, menu.width() - 2);
        QVERIFY2(ch.first > 0 && qAbs((menu.width() - 1 - ch.second) - 19) <= 4, qPrintable(u"chevron ink %1..%2 of %3"_s.arg(ch.first).arg(ch.second).arg(menu.width())));
        menu.close();
    }
    void sizeFollowsTheWidestRowOfAMenuWithoutIconRow() {   // the background menu has no 5-cell row to hold open: its width follows its content like the reference (277)
        Case c; build(c, u"background"_s, false); QMenu& menu = *c.shown(); show(menu);
        const int ref = targets_[u"background"_s].toObject()[u"size"_s].toArray()[0].toInt();
        QVERIFY2(qAbs(menu.width() - ref) <= 40, qPrintable(u"%1 against %2"_s.arg(menu.width()).arg(ref)));
        menu.close();
    }

    // ---- (c) the bridge ----------------------------------------------------------------------------------------------------
    void mostrarMaisOpcoesHandsTheClickPointToTheClassicMenu() {
        Case c; build(c, u"txt"_s, false); QMenu& menu = *c.shown();
        const QPoint at(150, 90); QCursor::setPos(at);
        show(menu, at);
        QAction* more = nullptr; for(const Row& r : rowsOf(menu)) if(r.label == u"Mostrar mais opções"_s) more = r.action;
        QVERIFY(more); more->trigger();
        QCOMPARE(calls_.more, 1);
        QCOMPARE(calls_.morePos, QCursor::pos());
        menu.close();
    }
    void shiftF10InsideTheMenuIsTheSameBridge() {
        Case c; build(c, u"folder"_s, false); QMenu& menu = *c.shown(); show(menu);
        QTest::keyClick(&menu, Qt::Key_F10, Qt::ShiftModifier);
        QCOMPARE(calls_.more, 1);
        QVERIFY(!menu.isVisible());
    }
    void theRealViewOpensTheClassicMenuOfTheSameTargetAtThatPoint() {
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(250);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        auto* view = qobject_cast<PCManFM::View*>(w.currentPage()->folderView()); QVERIFY(view);
        Fm::FilePath parent; const auto infos = infosFor({u"alvo.txt"_s}, {false}, &parent);
        for(const bool background : {false, true}) {
            view->showClassicMenu(background ? Fm::FileInfoList() : infos, QPoint(210, 130));
            QMenu* classic = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT((classic = [] { for(QWidget* t : QApplication::topLevelWidgets()) if(t->isVisible() && t->objectName() == u"explorerClassicMenu"_s) return qobject_cast<QMenu*>(t); return static_cast<QMenu*>(nullptr); }()) != nullptr, 3000);
            QCOMPARE(classic->pos(), QPoint(210, 130));
            const QList<Row> rows = rowsOf(*classic);
            QStringList labels; for(const Row& r : rows) labels << r.label;
            QVERIFY2(!labels.contains(u"Mostrar mais opções"_s), "the classic menu is the classic menu, not another bridge");
            QVERIFY2(background ? labels.contains(u"Exibir"_s) : labels.contains(u"Recortar"_s), qPrintable(labels.join(u'|')));
            classic->close();
            QTRY_VERIFY(!classic->isVisible());
        }
    }

    // The whole path of a right click on a file in a real window: View::prepareFileMenu -> the modern list -> "Mostrar mais opções" -> the classic menu.
    // The key event enters libfm's blocking exec(); a timer reads the open menu, presses the bridge row and the menu closes by itself.
    void theRealViewShowsTheModernListThenTheClassicMenuAtThePoint_data() { QTest::addColumn<bool>("classicSetting"); QTest::newRow("modern (default)") << false; QTest::newRow("classic setting on") << true; }
    void theRealViewShowsTheModernListThenTheClassicMenuAtThePoint() {
        QFETCH(bool, classicSetting);
        auto* app = qobject_cast<PCManFM::Application*>(QCoreApplication::instance());
        const bool before = app->settings().classicContextMenu();
        const auto restore = qScopeGuard([&] { app->settings().setClassicContextMenu(before); });
        app->settings().setClassicContextMenu(classicSetting);
        QApplication::setPalette(lightPalette());
        QFile f(dir_.path() + u"/e2e-alvo.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(250);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        auto* view = qobject_cast<PCManFM::View*>(w.currentPage()->folderView()); QVERIFY(view);
        QModelIndex target;
        QTRY_VERIFY_WITH_TIMEOUT([&] { auto* m = view->model(); for(int i = 0; m && i < m->rowCount(); ++i) if(m->index(i, 0).data().toString() == u"e2e-alvo.txt"_s) { target = m->index(i, 0); return true; } return false; }(), 4000);
        view->selectionModel()->setCurrentIndex(target, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::qWait(300);
        QStringList opened; QPoint cursor; bool viaBridge = false;
        QTimer::singleShot(700, qApp, [&] {
            for(QWidget* t : QApplication::topLevelWidgets()) {
                auto* m = qobject_cast<QMenu*>(t); if(!m || !m->isVisible() || m->objectName() == u"explorerSendToMenu"_s) continue;
                for(const Row& r : rowsOf(*m)) if(!r.separator) opened << r.label;
                cursor = QCursor::pos();
                if(QAction* more = m->findChild<QAction*>(u"explorerShowMoreOptions"_s)) { viaBridge = true; more->trigger(); }
                m->close();
                return;
            }
        });
        QContextMenuEvent ev(QContextMenuEvent::Keyboard, view->mapFromGlobal(view->childView()->viewport()->mapToGlobal(view->childView()->visualRect(target).center())), view->childView()->viewport()->mapToGlobal(view->childView()->visualRect(target).center()));
        QApplication::sendEvent(view, &ev);   // returns once the (modern or classic) menu is closed
        QVERIFY2(!opened.isEmpty(), "a context menu must have been open");
        if(classicSetting) {   // the setting still wins: the classic list at once, no bridge
            QVERIFY(!viaBridge); QVERIFY2(opened.contains(u"Recortar"_s) && opened.contains(u"Abrir"_s), qPrintable(opened.join(u'|')));
            return;
        }
        QVERIFY2(viaBridge, qPrintable(opened.join(u'|')));
        QVERIFY2(opened.contains(u"Mostrar mais opções"_s) && opened.contains(u"Copiar como caminho"_s) && opened.contains(u"Propriedades"_s) && !opened.contains(u"Recortar"_s), qPrintable(opened.join(u'|')));
        QMenu* classic = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((classic = [] { for(QWidget* t : QApplication::topLevelWidgets()) if(t->isVisible() && t->objectName() == u"explorerClassicMenu"_s) return qobject_cast<QMenu*>(t); return static_cast<QMenu*>(nullptr); }()) != nullptr, 3000);
        QStringList labels; for(const Row& r : rowsOf(*classic)) if(!r.separator) labels << r.label;
        QVERIFY2(labels.contains(u"Recortar"_s) && labels.contains(u"Abrir"_s) && labels.contains(u"Excluir"_s) && !labels.contains(u"Mostrar mais opções"_s), qPrintable(labels.join(u'|')));
        QCOMPARE(classic->pos(), cursor);
        classic->close();
    }

    // ---- (d) the rows do what they say --------------------------------------------------------------------------------------
    void everyRowDoesItsThing() {
        Case c; build(c, u"txt"_s, false); QMenu& menu = *c.shown(); show(menu);
        const QList<Row> rows = rowsOf(menu);
        const auto row = [&](const QString& label) -> const Row* { for(const Row& r : rows) if(r.label == label) return &r; return nullptr; };
        // Copiar como caminho: the path, quoted, on the clipboard
        const Row* copyPath = row(u"Copiar como caminho"_s); QVERIFY(copyPath && copyPath->enabled);
        copyPath->action->trigger();
        QCOMPARE(QApplication::clipboard()->text(), u"\"%1/relatorio.txt\""_s.arg(dir_.path()));
        // Compactar para > Arquivo ZIP
        const Row* zip = row(u"Compactar para…"_s); QVERIFY(zip && zip->submenu);
        QVERIFY2(zip->action->menu()->actions().isEmpty(), "the submenu makes its rows when it opens");
        zip->action->menu()->aboutToShow();   // what the menu does when the submenu is about to open
        QAction* zipAction = zip->action->menu()->findChild<QAction*>(u"explorerCompressZip"_s); QVERIFY(zipAction);
        zipAction->trigger(); QCOMPARE(calls_.zip, 1);
        QCOMPARE(bool(zip->action->menu()->findChild<QAction*>(u"explorerCompressMore"_s)), Fm::Archiver::defaultArchiver() && Fm::Archiver::defaultArchiver()->canCreateArchive());
        // Abrir com: a real submenu (libfm lists the applications); Enviar para: the real destinations
        const Row* with = row(u"Abrir com"_s); QVERIFY(with && with->submenu);
        const Row* send = row(u"Enviar para"_s); QVERIFY(send && send->submenu);
        QVERIFY2(send->action->menu()->actions().isEmpty(), "Send to lists its destinations when it opens, not when the menu is built");
        send->action->menu()->aboutToShow(); QVERIFY(!send->action->menu()->actions().isEmpty());
        // Propriedades: libfm's own action (the application intercepts it for its dialog): present, enabled, with the key
        const Row* props = row(u"Propriedades"_s); QVERIFY(props && props->enabled && props->shortcut == QKeySequence(Qt::ALT | Qt::Key_Enter).toString(QKeySequence::NativeText));
        // Abrir is libfm's action
        const Row* open = row(u"Abrir"_s); QVERIFY(open && open->action == c.menu->openAction());
        menu.close();
    }
    void imageRowsRunTheRealOperations() {
        if(!PCManFM::ExplorerImageRotate::anySupported({QByteArray("image/jpeg")})) QSKIP("no rotate support");
        Case c; build(c, u"jpg"_s, false); QMenu& menu = *c.shown(); show(menu);
        QAction* right = menu.findChild<QAction*>(u"explorerModernRotateRight"_s); QAction* left = menu.findChild<QAction*>(u"explorerModernRotateLeft"_s);
        QVERIFY(right && left);
        right->trigger(); left->trigger(); left->trigger();
        QCOMPARE(calls_.rotateRight, 1); QCOMPARE(calls_.rotateLeft, 2);
        if(QAction* wp = menu.findChild<QAction*>(u"explorerModernWallpaper"_s)) { wp->trigger(); QCOMPARE(calls_.wallpaper, 1); }
        else QVERIFY2(!(PCManFM::ExplorerWallpaper::capability().available), "no wallpaper row although the desktop can set one");
        menu.close();
    }
    void backgroundRowsOpenRealSubmenus() {
        Case c; build(c, u"background"_s, false); QMenu& menu = *c.shown(); show(menu);
        const QList<Row> rows = rowsOf(menu);
        for(const QString& label : {u"Exibir"_s, u"Classificar por"_s, u"Novo"_s}) {
            const Row* r = nullptr; for(const Row& x : rows) if(x.label == label) r = &x;
            QVERIFY2(r && r->submenu, qPrintable(label));
            r->action->menu()->aboutToShow(); QVERIFY2(!r->action->menu()->actions().isEmpty(), qPrintable(label + u" is empty"_s));
        }
        QCOMPARE(calls_.view, 1);
        menu.close();
    }
    // The key the menu shows beside "Copiar como caminho" is real: Ctrl+Shift+C is the window's "Copy full path" (one selected item)
    void ctrlShiftCCopiesThePathOfTheSelection() {
        QFile f(dir_.path() + u"/caminho.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();   // before the window lists the folder
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(250);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        auto* view = w.currentPage()->folderView(); QModelIndex target;
        QTRY_VERIFY_WITH_TIMEOUT([&] { auto* m = view->model(); for(int i = 0; m && i < m->rowCount(); ++i) if(m->index(i, 0).data().toString() == u"caminho.txt"_s) { target = m->index(i, 0); return true; } return false; }(), 4000);
        view->selectionModel()->setCurrentIndex(target, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows); QTest::qWait(500);
        QApplication::clipboard()->clear();
        w.activateWindow(); QTRY_VERIFY(w.isActiveWindow());
        QTest::keyClick(&w, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY_WITH_TIMEOUT(QApplication::clipboard()->text().endsWith(u"caminho.txt"_s), 2000);
    }

    // ---- (e) the rows libfm wired to ITS menu still do their thing ----------------------------------------------------------------
    // QMenu::removeAction() (what arrange() and the customisation engine do to every row) runs action->disconnect(menu), and libfm's FileMenu /
    // FolderMenu wire their own rows (Open, Cut, Copy, Paste, Restore, Extract, Select all, Show hidden) to slots of the MENU: a row that was moved
    // came back with nothing behind it. An action that is a row must still be connected to the slot libfm gave it.
    static bool wired(QAction* a, QObject* menu, const char* slot) {
        const QByteArray sig = QByteArray("1") + slot;
        const QMetaObject::Connection c = QObject::connect(a, SIGNAL(triggered(bool)), menu, sig.constData(), Qt::UniqueConnection);   // invalid exactly when it already exists
        const bool existed = !c;   // (disconnect() below invalidates the handle)
        if(c) QObject::disconnect(c);
        return existed;
    }
    void libfmRowsStayWired_data() { QTest::addColumn<QString>("kind"); QTest::addColumn<bool>("classic"); for(const char* k : {"txt", "folder", "multi-txt", "mixed", "zip", "trash-item"}) { QTest::newRow(qPrintable(QString::fromLatin1(k) + u" modern"_s)) << QString::fromLatin1(k) << false; QTest::newRow(qPrintable(QString::fromLatin1(k) + u" classic"_s)) << QString::fromLatin1(k) << true; } }
    void libfmRowsStayWired() {
        QFETCH(QString, kind); QFETCH(bool, classic);
        QApplication::setPalette(lightPalette());
        if(kind == u"zip"_s && !QFileInfo::exists(dir_.path() + u"/ml-arq.zip"_s)) {
            QProcess p; QFile f(dir_.path() + u"/ml-arq.txt"_s); f.open(QIODevice::WriteOnly); f.write("x"); f.close();
            p.setWorkingDirectory(dir_.path()); p.start(u"zip"_s, {u"-q"_s, u"ml-arq.zip"_s, u"ml-arq.txt"_s});
            if(!p.waitForFinished() || p.exitCode() != 0) QSKIP("no zip tool");
        }
        Case c; ECM::FileMenuParts parts;
        if(kind == u"zip"_s) c.infos = infosFor({u"ml-arq.zip"_s}, {false}, &c.parent);
        else if(kind == u"txt"_s) c.infos = infosFor({u"relatorio.txt"_s}, {false}, &c.parent);
        else if(kind == u"folder"_s) c.infos = infosFor({u"Pasta"_s}, {true}, &c.parent);
        else if(kind == u"multi-txt"_s) c.infos = infosFor({u"a.txt"_s, u"b.txt"_s}, {false, false}, &c.parent);
        else if(kind == u"mixed"_s) c.infos = infosFor({u"Pasta"_s, u"relatorio.txt"_s}, {true, false}, &c.parent);
        else c.infos = trashInfos(&c.parent);
        c.menu = std::make_unique<Fm::FileMenu>(c.infos, c.infos.front(), c.parent);
        if(std::all_of(c.infos.begin(), c.infos.end(), [](const auto& f) { return f->isDir(); })) {
            parts.newTab = new QAction(u"Abrir em nova &guia"_s, c.menu.get()); parts.newWindow = new QAction(u"Abrir em nova &janela"_s, c.menu.get());
            parts.terminal = new QAction(u"Abrir no &Terminal"_s, c.menu.get());
            c.menu->insertAction(c.menu->separator1(), parts.newTab); c.menu->insertAction(c.menu->separator1(), parts.newWindow); c.menu->insertAction(c.menu->separator1(), parts.terminal);
        }
        if(classic) ECM::styleClassicFileMenu(c.menu.get(), parts, true);
        else { PCManFM::explorerStyleFileMenu(c.menu.get(), QPoint(20, 10)); ECM::styleModernFileList(c.menu.get(), parts, true, hooks()); ECM::customizeModernFileMenu(c.menu.get(), parts); }
        Fm::FileMenu* m = c.menu.get(); const QList<QAction*> rows = m->actions();
        const struct { QAction* a; const char* slot; const char* what; } table[] = {
            {m->openAction(), "onOpenTriggered()", "Open"}, {m->cutAction(), "onCutTriggered()", "Cut"}, {m->copyAction(), "onCopyTriggered()", "Copy"},
            {m->pasteAction(), "onPasteTriggered()", "Paste"}, {m->unTrashAction(), "onUnTrashTriggered()", "Restore"}};
        int checked = 0;
        for(const auto& t : table) {
            if(!t.a || !rows.contains(t.a)) continue;   // not a row of this menu (in the icon row, or not offered)
            ++checked;
            QVERIFY2(wired(t.a, m, t.slot), t.what);
        }
        QVERIFY2(checked >= 1, "no libfm row to check");
        if(const auto* archiver = Fm::Archiver::defaultArchiver(); archiver && kind == u"zip"_s && !classic) {   // the archive rows (found by their object names)
            QAction* ex = m->findChild<QAction*>(u"explorerLibfmExtractTo"_s, Qt::FindDirectChildrenOnly);
            QVERIFY2(ex && rows.contains(ex), "Extract all is a row of the archive menu");
            QVERIFY2(wired(ex, m, "onExtract()"), "Extract all");
        }
        m->close();
    }
    // The classic menu built "Enviar para" at every right click: QStorageInfo::mountedVolumes() = a statfs() of EVERY mount on the GUI thread, a
    // network share (CIFS/NFS) included, i.e. a round trip to the server per right click. Its rows are made when the submenu opens, as in the modern list.
    void classicSendToReadsTheMountsOnlyWhenItOpens() {
        QApplication::setPalette(lightPalette());
        const auto keepBookmarks = Fm::Bookmarks::globalInstance();
        for(const bool folder : {false, true, false}) {
            const int before = ECM::costCounters().mountScans;
            Case c; ECM::FileMenuParts parts;
            c.infos = folder ? infosFor({u"Pasta"_s}, {true}, &c.parent) : infosFor({u"relatorio.txt"_s}, {false}, &c.parent);
            c.menu = std::make_unique<Fm::FileMenu>(c.infos, c.infos.front(), c.parent);
            ECM::styleClassicFileMenu(c.menu.get(), parts, true);
            QAction* sendTo = c.menu->findChild<QAction*>(u"explorerClassicSendTo"_s);
            QVERIFY2(sendTo && sendTo->menu(), "the classic menu offers Send to");
            QVERIFY2(ECM::costCounters().mountScans == before, qPrintable(u"%1 mount-table scans while BUILDING the classic menu (expected none: the submenu reads them when it opens)"_s.arg(ECM::costCounters().mountScans - before)));
            QVERIFY(ECM::lazyMenusPending(sendTo->menu()) >= 1);
            if(!folder) {
                Q_EMIT sendTo->menu()->aboutToShow();   // what QMenu does when the submenu opens
                QCOMPARE(ECM::costCounters().mountScans, before + 1);
                QVERIFY2(!sendTo->menu()->actions().isEmpty(), "the rows are there once the submenu opens");
                QVERIFY(sendTo->menu()->findChild<QAction*>(u"explorerSendToCompress"_s) || sendTo->menu()->actions().size() >= 1);
                ECM::fillLazyMenus(c.menu.get());
                QCOMPARE(ECM::costCounters().mountScans, before + 1);   // filled once
            }
            c.menu->close();
            if(!folder) QCOMPARE(ECM::costCounters().mountScans, before + 1);
        }
    }
    // Owner's decision (docs/fidelity/animations.md): the REAL context menus (file, folder, folder background; modern and classic) and every
    // submenu they open appear at once, even with the popup fades forced on (EXPLORER_ANIMATIONS=1) and compositing forced on: no animation
    // object, the window opacity never set (so Qt never writes _NET_WM_WINDOW_OPACITY), not watched by the fade engine.
    void contextMenusOpenWithoutAnyFade_data() {
        QTest::addColumn<bool>("classic"); QTest::addColumn<QString>("kind");
        for(const bool classic : {false, true})
            for(const char* k : {"txt", "folder", "background"}) QTest::newRow(qPrintable(QString::fromLatin1(classic ? "classic-" : "modern-") + QLatin1String(k))) << classic << QString::fromLatin1(k);
    }
    void contextMenusOpenWithoutAnyFade() {
        QFETCH(bool, classic); QFETCH(QString, kind);
        QApplication::setPalette(lightPalette());
        const QByteArray oldAnim = qgetenv("EXPLORER_ANIMATIONS"), oldComp = qgetenv("EXPLORER_CTXMENU_FORCE_COMPOSITING");
        const bool hadAnim = qEnvironmentVariableIsSet("EXPLORER_ANIMATIONS"), hadComp = qEnvironmentVariableIsSet("EXPLORER_CTXMENU_FORCE_COMPOSITING");
        qputenv("EXPLORER_ANIMATIONS", "1");
        qputenv("EXPLORER_CTXMENU_FORCE_COMPOSITING", "1");   // the simulated compositor: translucent classic menu + its shadow window
        const auto restore = qScopeGuard([&] {
            if(hadAnim) qputenv("EXPLORER_ANIMATIONS", oldAnim); else qunsetenv("EXPLORER_ANIMATIONS");
            if(hadComp) qputenv("EXPLORER_CTXMENU_FORCE_COMPOSITING", oldComp); else qunsetenv("EXPLORER_CTXMENU_FORCE_COMPOSITING");
        });
        QVERIFY(PCManFM::ExplorerPopupMotion::enabled());   // the fades are on: a context menu that still faded would show below
        Case c; ECM::FileMenuParts parts;
        QMenu* menu = nullptr;
        if(kind == u"background"_s) {
            c.window = std::make_unique<PCManFM::MainWindow>(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
            c.window->resize(900, 600); c.window->show(); QVERIFY(QTest::qWaitForWindowExposed(c.window.get()));
            QTRY_VERIFY(c.window->currentPage() && c.window->currentPage()->folderView() && c.window->currentPage()->folderView()->folderInfo());
            c.folderMenu = std::make_unique<Fm::FolderMenu>(c.window->currentPage()->folderView());
            ECM::FolderMenuParts fp; fp.terminal = new QAction(u"Abrir no &Terminal"_s, c.folderMenu.get());
            const Fm::FilePath here = Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData());
            if(classic) ECM::styleClassicFolderMenu(c.folderMenu.get(), fp, true, here);
            else { PCManFM::explorerStyleFolderMenu(c.folderMenu.get(), QPoint(20, 10)); ECM::styleModernFolderList(c.folderMenu.get(), fp, true, here, hooks()); ECM::customizeModernFolderMenu(c.folderMenu.get(), fp, here); }
            menu = c.folderMenu.get();
        } else {
            c.infos = kind == u"folder"_s ? infosFor({u"Pasta"_s}, {true}, &c.parent) : infosFor({u"relatorio.txt"_s}, {false}, &c.parent);
            c.menu = std::make_unique<Fm::FileMenu>(c.infos, c.infos.front(), c.parent);
            if(classic) ECM::styleClassicFileMenu(c.menu.get(), parts, true);
            else { PCManFM::explorerStyleFileMenu(c.menu.get(), QPoint(20, 10)); ECM::styleModernFileList(c.menu.get(), parts, true, hooks()); ECM::customizeModernFileMenu(c.menu.get(), parts); }
            menu = c.menu.get();
        }
        QStringList problems;
        const auto check = [&](QWidget* w, const QString& what) {
            if(!w->isVisible()) { problems << what + u": not shown"_s; return; }
            if(w->testAttribute(Qt::WA_WState_WindowOpacitySet)) problems << what + u": window opacity set (%1 at the first frame)"_s.arg(w->windowOpacity());
            if(w->windowOpacity() != 1.0) problems << what + u": opacity %1"_s.arg(w->windowOpacity());
            if(!w->findChildren<QAbstractAnimation*>().isEmpty()) problems << what + u": an animation was created"_s;
            if(w->property("explorerPopupMotion").toBool()) problems << what + u": watched by the fade engine"_s;
        };
        menu->popup(QPoint(20, 10));
        check(menu, u"menu"_s);   // the first frame: Show is delivered inside popup()
        for(QWidget* top : QApplication::topLevelWidgets())
            if(top->objectName() == u"explorerMenuShadow"_s && top->isVisible()) check(top, u"shadow"_s);
        int submenus = 0;
        for(QAction* a : menu->actions()) {
            QMenu* sub = a->menu();
            if(!sub || !a->isVisible() || !a->isEnabled() || menu->actionGeometry(a).isEmpty()) continue;
            sub->popup(menu->mapToGlobal(menu->actionGeometry(a).topRight()));   // a cascade of the open menu (its lazy rows fill here)
            ++submenus;
            check(sub, a->text().remove(u'&'));
            sub->hide();
        }
        if(submenus == 0) problems << u"no submenu was opened"_s;
        QTest::qWait(50);
        check(menu, u"menu after 50 ms"_s);
        if(!qApp->findChildren<QAbstractAnimation*>().isEmpty()) problems << u"an application-level animation"_s;
        menu->hide();
        QVERIFY2(problems.isEmpty(), qPrintable(u"%1 context menu (%2): "_s.arg(classic ? u"classic"_s : u"modern"_s, kind) + problems.join(u"; "_s)));
    }
    void libfmFolderRowsStayWired_data() { QTest::addColumn<bool>("classic"); QTest::newRow("modern") << false; QTest::newRow("classic") << true; }
    void libfmFolderRowsStayWired() {
        QFETCH(bool, classic);
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(250);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        auto* menu = new Fm::FolderMenu(w.currentPage()->folderView()); std::unique_ptr<Fm::FolderMenu> own(menu);
        QApplication::clipboard()->setMimeData([&] { auto* md = new QMimeData; md->setUrls({QUrl::fromLocalFile(dir_.path() + u"/relatorio.txt"_s)}); return md; }());
        ECM::FolderMenuParts fp; fp.terminal = new QAction(u"Abrir no &Terminal"_s, menu);
        const Fm::FilePath here = Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData());
        fp.extended = classic;   // Select all and Show hidden files are rows of the Shift + right click menu
        if(classic) ECM::styleClassicFolderMenu(menu, fp, true, here);
        else { PCManFM::explorerStyleFolderMenu(menu, QPoint(20, 10)); ECM::styleModernFolderList(menu, fp, true, here, hooks()); ECM::customizeModernFolderMenu(menu, fp, here); }
        const QList<QAction*> rows = menu->actions();
        const struct { QAction* a; const char* slot; const char* what; } table[] = {
            {menu->pasteAction(), "onPasteActionTriggered()", "Paste"}, {menu->selectAllAction(), "onSelectAllActionTriggered()", "Select all"},
            {menu->showHiddenAction(), "onShowHiddenActionTriggered(bool)", "Show hidden files"}};
        int checked = 0;
        for(const auto& t : table) { if(!t.a || !rows.contains(t.a)) continue; ++checked; QVERIFY2(wired(t.a, menu, t.slot), t.what); }
        if(classic) QVERIFY2(checked == 3, "the classic list has Paste, Select all and Show hidden files as rows");
    }
    // The default application really starts: the click on \"Abrir\" in the real menu of a real window (the fake application of main() logs its arguments)
    void openRowStartsTheDefaultApplication() {
        QFile f(dir_.path() + u"/abrir-alvo.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        QFile::remove(qEnvironmentVariable("CTXLIST_LOG"));
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(250);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        auto* view = qobject_cast<PCManFM::View*>(w.currentPage()->folderView()); QVERIFY(view);
        QModelIndex target;
        QTRY_VERIFY_WITH_TIMEOUT([&] { auto* m = view->model(); for(int i = 0; m && i < m->rowCount(); ++i) if(m->index(i, 0).data().toString() == u"abrir-alvo.txt"_s) { target = m->index(i, 0); return true; } return false; }(), 4000);
        view->selectionModel()->setCurrentIndex(target, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::qWait(300);
        QTimer::singleShot(700, qApp, [&] {
            for(QWidget* t : QApplication::topLevelWidgets()) {
                auto* m = qobject_cast<QMenu*>(t); if(!m || !m->isVisible() || !m->findChild<QAction*>(u"explorerShowMoreOptions"_s)) continue;
                for(QAction* a : m->actions()) if(!a->isSeparator() && plain(a->text()) == u"Abrir"_s) { QTest::mouseClick(m, Qt::LeftButton, Qt::NoModifier, m->actionGeometry(a).center()); return; }
            }
        });
        const QPoint at = view->childView()->viewport()->mapToGlobal(view->childView()->visualRect(target).center());
        QContextMenuEvent ev(QContextMenuEvent::Keyboard, view->mapFromGlobal(at), at);
        QApplication::sendEvent(view, &ev);
        QTRY_VERIFY_WITH_TIMEOUT([&] { QFile l(qEnvironmentVariable("CTXLIST_LOG")); return l.open(QIODevice::ReadOnly) && l.readAll().contains("abrir-alvo.txt"); }(), 5000);
    }

    // The rows the application made itself (Copy as path, the editor, Pin...) are connected to the ACTION, not to the menu: the customisation engine
    // takes every row out and puts it back, and QMenu::removeAction() would cut a connection whose receiver is the menu. Real menu, customised order.
    void customisedMenuKeepsTheRowsAlive() {
        namespace EMC = PCManFM::ExplorerMenuConfig;
        EMC::Config cfg = EMC::defaultConfig();
        QVERIFY(cfg.item.size() > 3);
        cfg.item.move(0, 2); cfg.item.move(cfg.item.size() - 1, 0);   // another order: the engine rebuilds the list
        QString error; QVERIFY2(PCManFM::ExplorerMenuStore::setCurrent(cfg, &error), qPrintable(error));
        const auto restore = qScopeGuard([] { PCManFM::ExplorerMenuStore::setCurrent(EMC::defaultConfig()); });
        QFile f(dir_.path() + u"/custom-alvo.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        QFile::remove(qEnvironmentVariable("CTXLIST_LOG"));
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(250);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        auto* view = qobject_cast<PCManFM::View*>(w.currentPage()->folderView()); QVERIFY(view);
        QModelIndex target;
        QTRY_VERIFY_WITH_TIMEOUT([&] { auto* m = view->model(); for(int i = 0; m && i < m->rowCount(); ++i) if(m->index(i, 0).data().toString() == u"custom-alvo.txt"_s) { target = m->index(i, 0); return true; } return false; }(), 4000);
        const QPoint at = view->childView()->viewport()->mapToGlobal(view->childView()->visualRect(target).center());
        const auto clickRow = [&](const QString& label) {
            view->selectionModel()->setCurrentIndex(target, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            QTest::qWait(300);
            bool found = false;
            QTimer::singleShot(700, qApp, [&] {
                for(QWidget* t : QApplication::topLevelWidgets()) {
                    auto* m = qobject_cast<QMenu*>(t); if(!m || !m->isVisible() || !m->findChild<QAction*>(u"explorerShowMoreOptions"_s)) continue;
                    for(QAction* a : m->actions()) if(!a->isSeparator() && plain(a->text()) == label) { found = true; QTest::mouseClick(m, Qt::LeftButton, Qt::NoModifier, m->actionGeometry(a).center()); return; }
                    m->close();
                }
            });
            QContextMenuEvent ev(QContextMenuEvent::Keyboard, view->mapFromGlobal(at), at);
            QApplication::sendEvent(view, &ev);
            return found;
        };
        QApplication::clipboard()->clear();
        QVERIFY(clickRow(u"Copiar como caminho"_s));
        QCOMPARE(QApplication::clipboard()->text(), u"\"%1/custom-alvo.txt\""_s.arg(dir_.path()));
        if(textEditorConfigured()) {
            QVERIFY(clickRow(u"Editar no editor de texto"_s));
            QTRY_VERIFY_WITH_TIMEOUT([&] { QFile l(qEnvironmentVariable("CTXLIST_LOG")); return l.open(QIODevice::ReadOnly) && l.readAll().contains("custom-alvo.txt"); }(), 5000);
        }
    }

    // The keys the menu shows are real: Alt+Enter with NOTHING selected (the background menu shows it) opens the properties of the folder; with several items, of the items
    void altEnterOpensThePropertiesAlsoWithoutASelection() {
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(250);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        w.activateWindow(); QTRY_VERIFY(w.isActiveWindow());
        w.currentPage()->folderView()->selectionModel()->clearSelection(); w.currentPage()->folderView()->childView()->setFocus(); QTest::qWait(400);
        const auto before = QApplication::topLevelWidgets();
        QTest::keyClick(&w, Qt::Key_Return, Qt::AltModifier);
        const auto fresh = [&]() -> QWidget* { for(QWidget* t : QApplication::topLevelWidgets()) if(!before.contains(t) && t->isVisible() && !qobject_cast<QMenu*>(t)) return t; return nullptr; };
        QTRY_VERIFY_WITH_TIMEOUT(fresh() != nullptr, 3000);
        fresh()->close();
    }

};

int main(int argc, char** argv) {
    QTemporaryDir config{QDir::tempPath() + u"/ml-XXXXXX"_s};
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    const QByteArray noBus = QByteArray("unix:path=") + QByteArray((config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", noBus);
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    {   // a fake default application for text/plain: it only writes its arguments to a log (the test of the \"Abrir\" row)
        const QString cfg = config.path();
        QDir().mkpath(cfg + u"/data/applications"_s);
        const QString log = cfg + u"/opened.log"_s;
        qputenv("CTXLIST_LOG", log.toUtf8());
        QFile script(cfg + u"/fake-open.sh"_s);
        if(script.open(QIODevice::WriteOnly)) { script.write(QStringLiteral("#!/bin/sh\necho \"$@\" >> %1\n").arg(log).toUtf8()); script.close(); script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); }
        QFile desktop(cfg + u"/data/applications/ctxlistopen.desktop"_s);
        if(desktop.open(QIODevice::WriteOnly)) { desktop.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=Ctxlist open\nExec=%1 %F\nMimeType=text/plain;\nTerminal=false\n").arg(cfg + u"/fake-open.sh"_s).toUtf8()); desktop.close(); }
        QFile mime(cfg + u"/mimeapps.list"_s);
        if(mime.open(QIODevice::WriteOnly)) { mime.write("[Default Applications]\ntext/plain=ctxlistopen.desktop;\n"); mime.close(); }
    }
    PCManFM::Application app(argc, argv);
    app.init();
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(QStringLiteral("ctxlist-test"));
    if(const QByteArray qm = qgetenv("CTXLIST_QM"); !qm.isEmpty()) {   // a language for the captures (CTXLIST_SHOTS); CTXLIST_RTL=1 mirrors the layout (ar, he)
        auto* translator = new QTranslator(&app);
        if(translator->load(QFile::decodeName(qm))) app.installTranslator(translator);
        if(qEnvironmentVariableIsSet("CTXLIST_RTL")) app.setLayoutDirection(Qt::RightToLeft);
    }
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    CtxModernListTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_ctxmodernlist.moc"
