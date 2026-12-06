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
#include "explorerwallpaper.h"
#include <QtTest>
#include <csignal>
#include <gio/gio.h>
#include <QAction>
#include <QClipboard>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QTemporaryDir>
#include <QWidgetAction>
#include <QContextMenuEvent>
#include <QItemSelectionModel>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folderconfig.h>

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
        QMenu* shown() { return menu ? static_cast<QMenu*>(menu.get()) : static_cast<QMenu*>(folderMenu.get()); }
    };
    void build(Case& c, const QString& kind, bool dark) {
        QApplication::setPalette(dark ? darkPalette() : lightPalette());
        ECM::FileMenuParts parts;
        if(kind == u"background"_s || kind == u"trash-background"_s) {
            c.window = std::make_unique<PCManFM::MainWindow>(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
            c.window->resize(900, 600); c.window->show(); QVERIFY(QTest::qWaitForWindowExposed(c.window.get())); QTest::qWait(250);
            QTRY_VERIFY(c.window->currentPage() && c.window->currentPage()->folderView() && c.window->currentPage()->folderView()->folderInfo());
            c.folderMenu = std::make_unique<Fm::FolderMenu>(c.window->currentPage()->folderView());
            auto* terminal = new QAction(u"Abrir no &Terminal"_s, c.folderMenu.get());
            ECM::FolderMenuParts fp; fp.terminal = terminal;
            PCManFM::explorerStyleFolderMenu(c.folderMenu.get(), QPoint(20, 10));
            ECM::styleModernFolderList(c.folderMenu.get(), fp, true, Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()), hooks());
            ECM::customizeModernFolderMenu(c.folderMenu.get(), fp, Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
            return;
        }
        if(kind == u"txt"_s) c.infos = infosFor({u"relatorio.txt"_s}, {false}, &c.parent);
        else if(kind == u"jpg"_s) c.infos = infosFor({u"foto.jpg"_s}, {false}, &c.parent);
        else if(kind == u"folder"_s) c.infos = infosFor({u"Pasta"_s}, {true}, &c.parent);
        else if(kind == u"multi-txt"_s) c.infos = infosFor({u"a.txt"_s, u"b.txt"_s}, {false, false}, &c.parent);
        else if(kind == u"mixed"_s) c.infos = infosFor({u"Pasta"_s, u"relatorio.txt"_s}, {true, false}, &c.parent);
        else if(kind == u"trash-item"_s) c.infos = trashInfos(&c.parent);
        c.menu = std::make_unique<Fm::FileMenu>(c.infos, c.infos.front(), c.parent);
        const bool allDirs = std::all_of(c.infos.begin(), c.infos.end(), [](const auto& f) { return f->isDir(); });
        if(allDirs) {   // what View adds for folders
            parts.newTab = new QAction(u"Abrir em nova &guia"_s, c.menu.get()); parts.newWindow = new QAction(u"Abrir em nova &janela"_s, c.menu.get());
            parts.terminal = new QAction(u"Abrir no &Terminal"_s, c.menu.get());
            c.menu->insertAction(c.menu->separator1(), parts.newTab); c.menu->insertAction(c.menu->separator1(), parts.newWindow); c.menu->insertAction(c.menu->separator1(), parts.terminal);
        }
        PCManFM::explorerStyleFileMenu(c.menu.get(), QPoint(20, 10));
        ECM::styleModernFileList(c.menu.get(), parts, true, hooks());
        ECM::customizeModernFileMenu(c.menu.get(), parts);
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
            if(cond == u"editor"_s) return textEditorConfigured();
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
            QCOMPARE(r.shortcut, ref[u"shortcut"_s].toString().replace(u"Enter"_s, QKeySequence(Qt::Key_Enter).toString(QKeySequence::NativeText)));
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
    void columnsOfTheTextAndTheShortcutAreWhereTheyAreMeasured_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void columnsOfTheTextAndTheShortcutAreWhereTheyAreMeasured() {
        QFETCH(bool, dark);
        Case c; build(c, u"txt"_s, dark); QMenu& menu = *c.shown(); show(menu); park(menu);
        const QImage im = grabOf(menu);
        QVERIFY2(qAbs(menu.width() - targets_[u"txt"_s].toObject()[u"size"_s].toArray()[0].toInt()) <= 2, qPrintable(u"txt menu is %1 wide"_s.arg(menu.width())));   // 339: the widest row (label + 77 px + shortcut + 17 px) decides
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
        QAction* zipAction = zip->action->menu()->findChild<QAction*>(u"explorerCompressZip"_s); QVERIFY(zipAction);
        zipAction->trigger(); QCOMPARE(calls_.zip, 1);
        QCOMPARE(bool(zip->action->menu()->findChild<QAction*>(u"explorerCompressMore"_s)), Fm::Archiver::defaultArchiver() && Fm::Archiver::defaultArchiver()->canCreateArchive());
        // Abrir com: a real submenu (libfm lists the applications); Enviar para: the real destinations
        const Row* with = row(u"Abrir com"_s); QVERIFY(with && with->submenu);
        const Row* send = row(u"Enviar para"_s); QVERIFY(send && send->submenu && !send->action->menu()->actions().isEmpty());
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
    void ctrlShiftCCopiesThePathOfTheSelection() {
        QFile f(dir_.path() + u"/caminho.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();   // before the window lists the folder
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(250);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        QTRY_VERIFY_WITH_TIMEOUT(w.currentPage()->folderView()->selectionModel() && w.currentPage()->folderView()->model() && w.currentPage()->folderView()->model()->rowCount() > 0, 4000);
        w.currentPage()->selectAll(); QTest::qWait(500);
        QApplication::clipboard()->clear();
        w.copySelectedPathsToClipboard();   // the function itself first: a failure of the key alone is then a shortcut problem
        QVERIFY2(QApplication::clipboard()->text().contains(u"caminho.txt"_s), qPrintable(u"selected: %1"_s.arg(w.currentPage()->selectedFiles().size())));
        QApplication::clipboard()->clear();
        w.activateWindow(); QTRY_VERIFY(w.isActiveWindow());
        QTest::keyClick(&w, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY_WITH_TIMEOUT(QApplication::clipboard()->text().contains(u"caminho.txt"_s), 2000);
        QVERIFY(QApplication::clipboard()->text().startsWith(u'"'));
    }

    // ---- (e) cost ----------------------------------------------------------------------------------------------------------
    void popupCost() {
        if(qEnvironmentVariableIsEmpty("CTXLIST_BENCH")) QSKIP("set CTXLIST_BENCH=1 to time the popup");
        QApplication::setPalette(lightPalette());
        Fm::FilePath parent; const auto infos = infosFor({u"relatorio.txt"_s}, {false}, &parent);
        const auto keep = Fm::Bookmarks::globalInstance(); Q_UNUSED(keep)
        const auto timeIt = [&] {
            QElapsedTimer t; qint64 total = 0, shown = 0;
            for(int i = 0; i < 40; ++i) {
                t.start();
                Fm::FileMenu menu(infos, infos.front(), parent);
                PCManFM::explorerStyleFileMenu(&menu, QPoint(20, 10));
                ECM::styleModernFileList(&menu, ECM::FileMenuParts(), true, hooks());
                ECM::customizeModernFileMenu(&menu, ECM::FileMenuParts());
                total += t.nsecsElapsed();
                t.start(); menu.popup(QPoint(20, 10)); QCoreApplication::processEvents(); menu.close(); shown += t.nsecsElapsed();
            }
            return QPair<qint64, qint64>(total / 40 / 1000, shown / 40 / 1000);
        };
        timeIt();
        QPair<qint64, qint64> a{0, 0}; for(int r = 0; r < 3; ++r) { const auto x = timeIt(); a.first += x.first; a.second += x.second; }
        qInfo().noquote() << u"per menu in us (build + style | show + close): %1 | %2"_s.arg(a.first / 3).arg(a.second / 3);
        QVERIFY2(a.first / 3 < 60000 && a.second / 3 < 120000, "a popup must stay cheap");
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
    PCManFM::Application app(argc, argv);
    app.init();
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(QStringLiteral("ctxlist-test"));
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    CtxModernListTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_ctxmodernlist.moc"
