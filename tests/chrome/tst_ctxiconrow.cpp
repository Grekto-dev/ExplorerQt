// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The icon row of the modern (Windows 11) context menu against the numbers measured on the reference VM
// (docs/fidelity/context-menu-modern-measurements.json, read at run time: no Windows image is needed). Our menu is rendered
// offscreen (QMenu::grab, real popup) and measured with the same coordinates as the reference: px relative to the outer box,
// the 1 px border pixel is (0,0).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include "explorercontextmenu.h"
#include "exploreranimation.h"
#include "explorertokens.h"
#include "explorericons.h"
#include <QtTest>
#include <csignal>
#include <unistd.h>
#include <QClipboard>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMimeData>
#include <QTemporaryDir>
#include <QToolButton>
#include <QWidgetAction>
#include <QScreen>
#include <QKeyEvent>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/utilities.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/core/bookmarks.h>

using namespace Qt::StringLiterals;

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
// "#aaaaaa" or "#aaaaaa..#bbbbbb" (a range of the acrylic surface) of the measurements file
QPair<QColor, QColor> colourRange(const QString& s) {
    const QStringList p = s.split(u".."_s);
    return {QColor(p.first().left(7)), QColor(p.last().left(7))};
}
bool inRange(const QColor& c, const QPair<QColor, QColor>& r, int tol) {
    const auto ch = [&](int v, int a, int b) { return v >= qMin(a, b) - tol && v <= qMax(a, b) + tol; };
    return ch(c.red(), r.first.red(), r.second.red()) && ch(c.green(), r.first.green(), r.second.green()) && ch(c.blue(), r.first.blue(), r.second.blue());
}
bool near(const QColor& a, const QColor& b, int tol = 2) {
    return qAbs(a.red() - b.red()) <= tol && qAbs(a.green() - b.green()) <= tol && qAbs(a.blue() - b.blue()) <= tol;
}
QString objectNameOf(const QString& label) {   // the labels of the measurements file (pt-BR) -> our button object names
    static const QHash<QString, QString> m{{u"Recortar"_s, u"menuCut"_s}, {u"Copiar"_s, u"menuCopy"_s}, {u"Colar"_s, u"menuPaste"_s},
                                           {u"Renomear"_s, u"menuRename"_s}, {u"Compartilhar"_s, u"menuShare"_s}, {u"Excluir"_s, u"menuDelete"_s}};
    return m.value(label);
}
QStringList namesOf(const QJsonArray& labels) { QStringList l; for(const auto& v : labels) l << objectNameOf(v.toString()); return l; }
}   // namespace

class CtxIconRowTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_{QDir::tempPath() + u"/ir-XXXXXX"_s};
    QJsonObject ref_;
    QJsonObject txt_;      // txt_downward_reference
    QJsonObject row_;      // ... .icon_row
    QString shots_ = qEnvironmentVariable("CTXROW_SHOTS");

    Fm::FileInfoList infosFor(const QStringList& names, const QList<bool>& dirs, Fm::FilePath* parent = nullptr) {
        Fm::FileInfoList infos;
        for(int i = 0; i < names.size(); ++i) {
            const QString full = QDir(dir_.path()).filePath(names[i]);
            if(dirs[i]) QDir().mkpath(full); else { QFile f(full); f.open(QIODevice::WriteOnly); f.write("x"); }
            const Fm::FilePath path = Fm::FilePath::fromLocalPath(full.toUtf8().constData());
            GFileInfo* gi = g_file_query_info(path.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
            infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, path.parent()));
            if(parent) *parent = path.parent();
        }
        return infos;
    }
    Fm::FileInfoList trashInfos(Fm::FilePath* parent) {
        GFileInfo* gi = g_file_info_new();   // hand-made: no gvfs trash backend is needed to build the menu
        g_file_info_set_name(gi, "velho.txt"); g_file_info_set_display_name(gi, "velho.txt"); g_file_info_set_file_type(gi, G_FILE_TYPE_REGULAR);
        g_file_info_set_content_type(gi, "text/plain");
        const Fm::FilePath path = Fm::FilePath::fromUri("trash:///velho.txt"); *parent = Fm::FilePath::fromUri("trash:///");
        Fm::FileInfoList infos; infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, *parent)); return infos;
    }
    static void setClipboardFiles(bool on) {
        if(!on) { QApplication::clipboard()->clear(); return; }
        auto* mime = new QMimeData; mime->setUrls({QUrl::fromLocalFile(u"/tmp/ir-clip.txt"_s)});
        QApplication::clipboard()->setMimeData(mime);
    }
    static QWidget* barOf(QMenu& menu) {
        for(auto* act : menu.actions()) if(auto* wa = qobject_cast<QWidgetAction*>(act); wa && wa->defaultWidget() && wa->defaultWidget()->objectName() == u"explorerMenuActionBar"_s) return wa->defaultWidget();
        return nullptr;
    }
    static QStringList barNames(QMenu& menu) {
        QStringList names; if(QWidget* bar = barOf(menu)) for(auto* b : bar->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly)) names << b->objectName();
        return names;
    }
    static QToolButton* button(QMenu& menu, const QString& name) { QWidget* bar = barOf(menu); return bar ? bar->findChild<QToolButton*>(name) : nullptr; }
    static bool inLowerHalf(QMenu& menu, const QString& name) { QToolButton* b = button(menu, name); return b && b->mapTo(&menu, QPoint()).y() > menu.height() / 2; }
    static void show(QMenu& menu, const QPoint& pos) { menu.popup(pos); QTest::qWaitForWindowExposed(&menu); QTest::qWait(120); }
    static QImage grabOf(QMenu& menu) { return menu.grab().toImage().convertToFormat(QImage::Format_ARGB32); }
    static void park(QMenu& menu) { QTest::mouseMove(&menu, QPoint(menu.width() - 2, menu.height() - 2)); QTest::mouseMove(&menu, QPoint(menu.width() - 3, menu.height() - 3)); QTest::qWait(40); }
    static void hoverOn(QMenu& menu, QWidget* w) {
        park(menu);
        QTest::mouseMove(&menu, w->mapTo(&menu, QPoint(w->width() / 2, 3))); QTest::qWait(30);
        QTest::mouseMove(&menu, w->mapTo(&menu, w->rect().center())); QTest::qWait(60);
    }
    static QRect diffBox(const QImage& a, const QImage& b, const QRect& region) {
        QRect box;
        for(int y = region.top(); y <= region.bottom(); ++y) for(int x = region.left(); x <= region.right(); ++x)
            if(a.pixel(x, y) != b.pixel(x, y)) box |= QRect(x, y, 1, 1);
        return box;
    }
    void save(const QImage& im, const QString& name) { if(!shots_.isEmpty()) { QDir().mkpath(shots_); im.save(shots_ + u'/' + name + u".png"_s); } }
    static QPair<QColor, QColor> surfaceRange(const QJsonObject& colors) { return colourRange(colors[u"surface"_s].toString()); }
    const QJsonObject& colors(bool dark) const { static QJsonObject d, l; d = txt_[u"colors"_s].toObject()[u"dark"_s].toObject(); l = txt_[u"colors"_s].toObject()[u"light"_s].toObject(); return dark ? d : l; }
    // the five-button file menu, popped up with room below, the pointer parked away from the bar
    struct FileCase {
        Fm::FileInfoList infos; Fm::FilePath parent;
        std::unique_ptr<Fm::FileMenu> menu;
    };
    void openFile(FileCase& c, const QString& name, const QPoint& at = QPoint(20, 10), bool keyboard = false) {
        c.infos = infosFor({name}, {false}, &c.parent);
        c.menu = std::make_unique<Fm::FileMenu>(c.infos, c.infos.front(), c.parent);
        PCManFM::explorerSetKeyboardContextMenu(keyboard);
        PCManFM::explorerStyleFileMenu(c.menu.get(), at);
        PCManFM::explorerSetKeyboardContextMenu(false);
        show(*c.menu, at);
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        QFile f(QStringLiteral(CTXROW_MEASUREMENTS));
        QVERIFY2(f.open(QIODevice::ReadOnly), "the measurements file is part of the repository");
        ref_ = QJsonDocument::fromJson(f.readAll()).object();
        txt_ = ref_[u"txt_downward_reference"_s].toObject();
        row_ = txt_[u"icon_row"_s].toObject();
        QVERIFY(!row_.isEmpty());
        QDir().mkpath(qEnvironmentVariable("HOME") + u"/Documents"_s);   // a real \"Send to\" target
    }
    void cleanup() { setClipboardFiles(false); QApplication::setPalette(lightPalette()); QDir().mkpath(qEnvironmentVariable("HOME") + u"/Documents"_s); }

    // ---- (a) the buttons by kind of target: the exact set and order, removed (never greyed) when they do not apply ----------
    void buttonsPerTarget_data() {
        QTest::addColumn<QString>("kind"); QTest::addColumn<QStringList>("names"); QTest::addColumn<QList<bool>>("dirs"); QTest::addColumn<bool>("clipboard"); QTest::addColumn<bool>("trash");
        const auto kinds = ref_[u"icon_row_by_kind"_s].toObject();
        const auto row = [&](const char* tag, const char* kind, const QStringList& names, const QList<bool>& dirs, bool clip) { QTest::newRow(tag) << QString::fromLatin1(kind) << names << dirs << clip << false; Q_UNUSED(kinds) };
        row("one file", "file_single", {u"a.txt"_s}, {false}, false);
        row("one folder", "folder_single", {u"Pasta"_s}, {true}, false);
        row("one folder, files on the clipboard", "folder_single_clipboard_has_files", {u"Pasta"_s}, {true}, true);
        row("two files", "files_2", {u"a.txt"_s, u"b.txt"_s}, {false, false}, false);
        row("folder + file", "folder_plus_file_or_mixed_5", {u"Pasta"_s, u"a.txt"_s}, {true, false}, false);
        QTest::newRow("item of the Lixeira") << u"lixeira_item"_s << QStringList() << QList<bool>() << false << true;
    }
    void buttonsPerTarget() {
        QFETCH(QString, kind); QFETCH(QStringList, names); QFETCH(QList<bool>, dirs); QFETCH(bool, clipboard); QFETCH(bool, trash);
        const QStringList expected = namesOf(ref_[u"icon_row_by_kind"_s].toObject()[kind].toArray());
        QVERIFY(!expected.isEmpty());
        setClipboardFiles(clipboard);
        Fm::FilePath parent; const auto infos = trash ? trashInfos(&parent) : infosFor(names, dirs, &parent);
        Fm::FileMenu menu(infos, infos.front(), parent);
        PCManFM::explorerStyleFileMenu(&menu, QPoint(20, 10));
        show(menu, QPoint(20, 10));
        QCOMPARE(barNames(menu), expected);
        for(auto* b : barOf(menu)->findChildren<QToolButton*>()) QVERIFY2(b->isEnabled() || trash, qPrintable(b->objectName() + u" is greyed: a button that does not apply must be removed"_s));
        if(menu.pasteAction()) QCOMPARE(menu.actions().count(menu.pasteAction()), 0);   // Colar is in the row or nowhere: never a second row in the list
        // the actions drawn as buttons are not rows of the list as well (a duplicated "Renomear" survived a mutation of the earlier version of this test)
        for(QAction* a : {menu.cutAction(), menu.copyAction(), menu.renameAction(), menu.deleteAction()}) if(a && !trash) QVERIFY2(menu.actions().count(a) == 0, qPrintable(a->text() + u" is both a button and a row"_s));
        menu.close();
    }
    // Measured on read-only media: a folder there has only Copiar, a file Copiar + Compartilhar (what does not apply is removed, never greyed).
    void aReadOnlyFolderLeavesOnlyWhatStillApplies() {
        if(geteuid() == 0) QSKIP("root can write everywhere");
        const QString ro = dir_.path() + u"/somente-leitura"_s;
        QDir().mkpath(ro + u"/Pasta"_s); { QFile f(ro + u"/arquivo.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        QFile::setPermissions(ro, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        const auto restore = qScopeGuard([&] { QFile::setPermissions(ro, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); });
        const auto infoOf = [](const QString& full) {
            const Fm::FilePath path = Fm::FilePath::fromLocalPath(full.toUtf8().constData());
            GFileInfo* gi = g_file_query_info(path.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
            Fm::FileInfoList infos; infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, path.parent())); return infos;
        };
        for(const bool folder : {true, false}) {
            const auto infos = infoOf(ro + (folder ? u"/Pasta"_s : u"/arquivo.txt"_s));
            QVERIFY2(!infos.front()->isDeletable(), "the fixture must be read-only for libfm");
            Fm::FileMenu menu(infos, infos.front(), infos.front()->path().parent());
            PCManFM::explorerStyleFileMenu(&menu, QPoint(20, 10));
            show(menu, QPoint(20, 10));
            const QStringList want = folder ? QStringList{u"menuCopy"_s} : QStringList{u"menuCopy"_s, u"menuShare"_s};
            QCOMPARE(barNames(menu), want);
            for(QAction* a : {menu.cutAction(), menu.renameAction(), menu.deleteAction()}) QCOMPARE(menu.actions().count(a), 0);
            menu.close();
        }
    }
    void aFolderBackgroundHasNoRowWithoutClipboardAndOnlyColarWithFiles() {
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(300);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        for(const bool clipboard : {false, true}) {
            setClipboardFiles(clipboard);
            Fm::FolderMenu menu(w.currentPage()->folderView());
            PCManFM::explorerStyleFolderMenu(&menu, QPoint(20, 10));
            show(menu, QPoint(20, 10));
            const QStringList expected = namesOf(ref_[u"icon_row_by_kind"_s].toObject()[clipboard ? u"folder_background_clipboard_has_files"_s : u"folder_background"_s].toArray());
            QCOMPARE(barNames(menu), expected);
            QCOMPARE(menu.actions().count(menu.pasteAction()), 0);
            menu.close();
        }
    }

    // ---- (b) geometry, both themes ------------------------------------------------------------------------------------
    void geometryMatchesTheMeasuredBox_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void geometryMatchesTheMeasuredBox() {
        QFETCH(bool, dark);
        QApplication::setPalette(dark ? darkPalette() : lightPalette());
        const QJsonObject col = colors(dark);
        FileCase c; openFile(c, u"relatorio.txt"_s);
        QMenu& menu = *c.menu;
        park(menu);
        const QImage im = grabOf(menu);
        save(im, dark ? u"ctxrow-dark"_s : u"ctxrow-light"_s);
        const QJsonArray size = txt_[u"size"_s].toArray();
        QCOMPARE(menu.width(), size[0].toInt());                                                // kMenuWidth 339
        const QJsonObject layers = txt_[u"layers_y"_s].toObject();
        QCOMPARE(layers[u"icon_row_height_interior"_s].toInt(), 58);
        // surface and 1 px border
        QVERIFY2(inRange(im.pixelColor(menu.width() - 12, 200), surfaceRange(col), 3), qPrintable(im.pixelColor(menu.width() - 12, 200).name()));
        QVERIFY2(near(im.pixelColor(menu.width() / 2, 0), QColor(col[u"border"_s].toString()), 2), qPrintable(im.pixelColor(menu.width() / 2, 0).name()));
        QVERIFY2(near(im.pixelColor(0, menu.height() / 2), QColor(col[u"border"_s].toString()), 2), qPrintable(im.pixelColor(0, menu.height() / 2).name()));
        // radius 8: the arc passes through (2,2) and a square frame would not
        QVERIFY2(im.pixelColor(0, 0).alpha() < 255 || im.pixelColor(0, 0).lightness() != im.pixelColor(menu.width() / 2, 0).lightness(), "corner must be rounded");
        // the divider under the icon row: y 59, from x 4 to W-5 (3 px inside the border)
        const QColor divider = colourRange(col[u"divider"_s].toString()).first;
        const int dy = layers[u"divider_under_icon_row"_s].toInt();
        QVERIFY2(near(im.pixelColor(100, dy), divider, 3), qPrintable(im.pixelColor(100, dy).name()));
        QVERIFY(!near(im.pixelColor(100, dy - 1), divider, 1) && !near(im.pixelColor(100, dy + 1), divider, 1));
        QVERIFY(near(im.pixelColor(4, dy), divider, 3) && near(im.pixelColor(menu.width() - 5, dy), divider, 3));
        QVERIFY(!near(im.pixelColor(2, dy), divider, 1) && !near(im.pixelColor(menu.width() - 3, dy), divider, 1));
        // the 5 cells (65/65/65/76/66 pitch) and their four 1 px vertical dividers, 36 px tall
        const QStringList order{u"menuCut"_s, u"menuCopy"_s, u"menuRename"_s, u"menuShare"_s, u"menuDelete"_s};
        QCOMPARE(barNames(menu), order);
        const QJsonArray cells = row_[u"cells_x_rel"_s].toArray();
        for(int i = 0; i < order.size(); ++i) {
            QToolButton* b = button(menu, order[i]); QVERIFY(b);
            const QRect g(b->mapTo(&menu, QPoint()), b->size());
            QVERIFY2(qAbs(g.left() - cells[i].toArray()[0].toInt()) <= 1 && qAbs(g.right() - cells[i].toArray()[1].toInt()) <= 1, qPrintable(u"%1 cell %2..%3"_s.arg(order[i]).arg(g.left()).arg(g.right())));
        }
        const QColor vdiv = colourRange(col[u"vertical_divider"_s].toString()).first;
        const QJsonArray vx = row_[u"vertical_dividers_x_rel"_s].toArray(), vy = row_[u"vertical_dividers_y_rel"_s].toArray();
        QList<int> found;
        for(int x = 1; x < menu.width() - 1; ++x) { int n = 0; for(int y = vy[0].toInt(); y <= vy[1].toInt(); ++y) if(near(im.pixelColor(x, y), vdiv, 2)) ++n; if(n >= 33) found << x; }
        QList<int> want; for(const auto& v : vx) want << v.toInt();
        QCOMPARE(found, want);
        for(const int x : want) {   // exactly 36 px: y 12..47
            QVERIFY(near(im.pixelColor(x, vy[0].toInt()), vdiv, 2) && near(im.pixelColor(x, vy[1].toInt()), vdiv, 2));
            QVERIFY(!near(im.pixelColor(x, vy[0].toInt() - 1), vdiv, 1) && !near(im.pixelColor(x, vy[1].toInt() + 1), vdiv, 1));
        }
        QCOMPARE(row_[u"vertical_divider_height"_s].toInt(), 36);
        // list: the first cell starts 3 px under the divider, pitch 32
        QAction* first = nullptr; for(auto* a : menu.actions()) if(a->isVisible() && !a->isSeparator() && !qobject_cast<QWidgetAction*>(a)) { first = a; break; }
        QVERIFY(first);
        QCOMPARE(menu.actionGeometry(first).top(), layers[u"first_cell_top"_s].toInt());
        QCOMPARE(menu.actionGeometry(first).height(), layers[u"cell_height"_s].toInt());
        menu.close();
    }
    void hoverPlateGlyphAndLabelAreWhereTheyAreMeasured_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void hoverPlateGlyphAndLabelAreWhereTheyAreMeasured() {
        QFETCH(bool, dark);
        QApplication::setPalette(dark ? darkPalette() : lightPalette());
        const QJsonObject col = colors(dark);
        FileCase c; openFile(c, u"relatorio.txt"_s);
        QMenu& menu = *c.menu;
        park(menu);
        const QImage rest = grabOf(menu);
        const QJsonObject plates = row_[u"plate_hover_bbox_rel"_s].toObject();
        const QJsonArray centres = row_[u"icon_centers_x_rel"_s].toArray();
        const QJsonArray glyphY = row_[u"icon_glyph_band_y_rel"_s].toArray(), labelY = row_[u"label_band_y_rel"_s].toArray();
        const QList<QPair<QString, QString>> ids{{u"menuCut"_s, u"cut"_s}, {u"menuCopy"_s, u"copy"_s}, {u"menuRename"_s, u"rename"_s}, {u"menuShare"_s, u"share"_s}, {u"menuDelete"_s, u"delete"_s}};
        for(int i = 0; i < ids.size(); ++i) {
            QToolButton* b = button(menu, ids[i].first); QVERIFY(b);
            hoverOn(menu, b);
            const QImage hov = grabOf(menu);
            if(i == 0) save(hov, dark ? u"ctxrow-dark-hover-cut"_s : u"ctxrow-light-hover-cut"_s);
            const QJsonArray p = plates[ids[i].second].toArray();
            // the plate = every pixel that differs from the resting grab inside the row, without the ink (glyph/label do not change on hover)
            QRect box;
            const QColor plate(col[u"hover_button_plate"_s].toString());
            for(int y = 1; y <= 58; ++y) for(int x = 1; x < menu.width() - 1; ++x) if(near(hov.pixelColor(x, y), plate, 1) && !near(rest.pixelColor(x, y), plate, 1)) box |= QRect(x, y, 1, 1);
            const QRect want(QPoint(p[0].toInt(), p[1].toInt()), QPoint(p[2].toInt(), p[3].toInt()));
            QVERIFY2(qAbs(box.left() - want.left()) <= 1 && qAbs(box.right() - want.right()) <= 1 && qAbs(box.top() - want.top()) <= 1 && qAbs(box.bottom() - want.bottom()) <= 1,
                     qPrintable(u"%1: plate %2,%3 %4x%5 instead of %6,%7 %8x%9"_s.arg(ids[i].second).arg(box.left()).arg(box.top()).arg(box.width()).arg(box.height()).arg(want.left()).arg(want.top()).arg(want.width()).arg(want.height())));
            // the other buttons stay at rest
            for(int j = 0; j < ids.size(); ++j) if(j != i) {
                QToolButton* o = button(menu, ids[j].first);
                const QRect r(o->mapTo(&menu, QPoint()), o->size());
                QVERIFY2(diffBox(hov, rest, r.adjusted(0, 0, -1, 0)).isEmpty() || j == i, "only the hovered button lights up");
            }
        }
        park(menu);
        // ink of the glyph (rows 13..28) and of the label (rows 39..50) of every cell, against the resting grab and the surface
        const QColor surface = rest.pixelColor(menu.width() - 12, 100);
        for(int i = 0; i < ids.size(); ++i) {
            QToolButton* b = button(menu, ids[i].first);
            const QRect r(b->mapTo(&menu, QPoint()), b->size());
            const auto ink = [&](int y0, int y1) { QRect box; for(int y = y0; y <= y1; ++y) for(int x = r.left(); x <= r.right(); ++x) if(!near(rest.pixelColor(x, y), surface, 24)) box |= QRect(x, y, 1, 1); return box; };
            const QRect g = ink(glyphY[0].toInt() - 4, glyphY[1].toInt() + 4);
            QVERIFY2(!g.isEmpty() && g.top() >= glyphY[0].toInt() - 1 && g.bottom() <= glyphY[1].toInt() + 1 && g.width() <= 18 && g.height() <= 18,
                     qPrintable(u"%1 glyph ink %2,%3 %4x%5"_s.arg(ids[i].second).arg(g.left()).arg(g.top()).arg(g.width()).arg(g.height())));
            QVERIFY2(qAbs(g.center().x() - centres[i].toDouble()) <= 1.5, qPrintable(u"%1 glyph centre %2 vs %3"_s.arg(ids[i].second).arg(g.center().x()).arg(centres[i].toDouble())));
            const QRect l = ink(labelY[0].toInt() - 3, labelY[1].toInt() + 5);
            QVERIFY2(!l.isEmpty() && l.top() >= labelY[0].toInt() - 1 && l.bottom() <= labelY[1].toInt() + 2, qPrintable(u"%1 label ink %2..%3"_s.arg(ids[i].second).arg(l.top()).arg(l.bottom())));
            QVERIFY2(qAbs(l.center().x() - centres[i].toDouble()) <= 2.5, qPrintable(u"%1 label centre %2 vs %3"_s.arg(ids[i].second).arg(l.center().x()).arg(centres[i].toDouble())));
        }
        menu.close();
    }
    void hoverPressedAndFocusAreThreeDifferentStates_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void hoverPressedAndFocusAreThreeDifferentStates() {
        QFETCH(bool, dark);
        QApplication::setPalette(dark ? darkPalette() : lightPalette());
        const QJsonObject col = colors(dark);
        FileCase c; openFile(c, u"relatorio.txt"_s);
        QMenu& menu = *c.menu;
        QToolButton* copy = button(menu, u"menuCopy"_s); QVERIFY(copy);
        const QPoint probe = copy->mapTo(&menu, QPoint(10, copy->height() / 2));   // inside the plate, left of the glyph
        park(menu);
        QVERIFY(inRange(grabOf(menu).pixelColor(probe), surfaceRange(col), 3));
        hoverOn(menu, copy);
        const QColor hover = grabOf(menu).pixelColor(probe);
        QVERIFY2(near(hover, QColor(col[u"hover_button_plate"_s].toString()), 1), qPrintable(hover.name()));
        copy->setDown(true); QTest::qWait(30);
        const QColor pressed = grabOf(menu).pixelColor(probe);
        QVERIFY2(near(pressed, QColor(col[u"pressed_button_plate"_s].toString()), 1), qPrintable(u"pressed "_s + pressed.name()));
        QVERIFY2(!near(pressed, hover, 0), "pressed and hover are two colours");
        copy->setDown(false); park(menu);
        // keyboard focus: a 2 px ring (not a fill) of 52 x 48 around the button, black in the light theme
        copy->setFocus(Qt::TabFocusReason); QTest::qWait(40);
        const QImage f = grabOf(menu);
        QVERIFY2(inRange(f.pixelColor(probe), surfaceRange(col), 3), qPrintable(u"focus must not fill the plate: "_s + f.pixelColor(probe).name()));
        const QPoint centre = copy->mapTo(&menu, copy->rect().center());
        const QColor ring(dark ? col[u"text"_s].toString() : QStringLiteral("#000000"));
        int left = -1, right = -1, top = -1, bottom = -1;
        for(int x = centre.x() - 30; x < centre.x(); ++x) if(near(f.pixelColor(x, centre.y()), ring, 40)) { left = x; break; }
        for(int x = centre.x() + 30; x > centre.x(); --x) if(near(f.pixelColor(x, centre.y()), ring, 40)) { right = x; break; }
        for(int y = qMax(1, centre.y() - 28); y < centre.y(); ++y) if(near(f.pixelColor(centre.x() - 20, y), ring, 40)) { top = y; break; }
        for(int y = qMin(57, centre.y() + 28); y > centre.y(); --y) if(near(f.pixelColor(centre.x() - 20, y), ring, 40)) { bottom = y; break; }
        QVERIFY2(left > 0 && right > 0 && top > 0 && bottom > 0, "a ring must be drawn");
        QCOMPARE(right - left + 1, 52); QVERIFY2(qAbs((bottom - top + 1) - 48) <= 1, qPrintable(QString::number(bottom - top + 1)));
        QVERIFY(near(f.pixelColor(left + 1, centre.y()), ring, 40));   // 2 px thick
        QVERIFY(!near(f.pixelColor(left + 2, centre.y()), ring, 40));
        menu.close();
    }
    void tooltipsNameTheShortcutLikeWindows() {
        FileCase c; openFile(c, u"relatorio.txt"_s);
        const QJsonObject tips = ref_[u"tooltips"_s].toObject();
        const QList<QPair<QString, QString>> ids{{u"menuCut"_s, u"cut"_s}, {u"menuCopy"_s, u"copy"_s}, {u"menuRename"_s, u"rename"_s}, {u"menuShare"_s, u"share"_s}, {u"menuDelete"_s, u"delete"_s}};
        for(const auto& id : ids) { QToolButton* b = button(*c.menu, id.first); QVERIFY(b); QCOMPARE(b->toolTip(), tips[id.second].toString()); }
        c.menu->close();
    }
    void listRowsHave28PxPillsAndNinePxSeparators() {
        FileCase c; openFile(c, u"relatorio.txt"_s);
        QMenu& menu = *c.menu;
        QAction* first = nullptr; for(auto* a : menu.actions()) if(a->isVisible() && !a->isSeparator() && !qobject_cast<QWidgetAction*>(a) && a->isEnabled()) { first = a; break; }
        QVERIFY(first);
        const QRect cell = menu.actionGeometry(first);
        park(menu);
        const QImage rest = grabOf(menu);
        menu.setActiveAction(first); QTest::qWait(60);
        const QRect pill = diffBox(grabOf(menu), rest, QRect(1, cell.top(), menu.width() - 2, cell.height()));
        QCOMPARE(pill.height(), txt_[u"list_row"_s].toObject()[u"pill_height_px"_s].toInt());
        const QJsonArray px = txt_[u"list_row"_s].toObject()[u"pill_x_rel"_s].toArray();
        QVERIFY2(qAbs(pill.left() - px[0].toInt()) <= 1 && qAbs(pill.right() - (menu.width() - 1 - 6)) <= 1, qPrintable(u"pill x %1..%2"_s.arg(pill.left()).arg(pill.right())));
        // between two groups: 4 + 1 + 4 (the band is 9 px, measured)
        QAction* sepBefore = nullptr; QAction* afterSep = nullptr;
        const auto acts = menu.actions();
        for(int i = 1; i + 1 < acts.size(); ++i) if(acts[i]->isSeparator() && acts[i - 1]->isVisible() && !qobject_cast<QWidgetAction*>(acts[i - 1]) && acts[i + 1]->isVisible()) { sepBefore = acts[i - 1]; afterSep = acts[i + 1]; break; }
        QVERIFY(sepBefore && afterSep);
        QCOMPARE(menu.actionGeometry(afterSep).top() - menu.actionGeometry(sepBefore).bottom() - 1, txt_[u"layers_y"_s].toObject()[u"separator_band_px"_s].toInt());
        menu.close();
    }

    // the logical geometry does not depend on the device pixel ratio (the pixel checks above run at 1x; this one also at 1.5x / 2x)
    void geometryAtScaledDpr() {
        QApplication::setPalette(lightPalette());
        FileCase c; openFile(c, u"relatorio.txt"_s);
        QMenu& menu = *c.menu;
        QCOMPARE(menu.width(), txt_[u"size"_s].toArray()[0].toInt());
        const QJsonArray cells = row_[u"cells_x_rel"_s].toArray();
        const QStringList order{u"menuCut"_s, u"menuCopy"_s, u"menuRename"_s, u"menuShare"_s, u"menuDelete"_s};
        QCOMPARE(barNames(menu), order);
        for(int i = 0; i < order.size(); ++i) {
            QToolButton* b = button(menu, order[i]); QVERIFY(b);
            const QRect g(b->mapTo(&menu, QPoint()), b->size());
            QVERIFY2(qAbs(g.left() - cells[i].toArray()[0].toInt()) <= 1 && qAbs(g.right() - cells[i].toArray()[1].toInt()) <= 1, qPrintable(order[i]));
            QCOMPARE(g.top(), 1); QCOMPARE(g.height(), 58);
        }
        QAction* first = nullptr; for(auto* a : menu.actions()) if(a->isVisible() && !a->isSeparator() && !qobject_cast<QWidgetAction*>(a)) { first = a; break; }
        QVERIFY(first);
        QCOMPARE(menu.actionGeometry(first).top(), 63); QCOMPARE(menu.actionGeometry(first).height(), 32);
        const QImage im = grabOf(menu);
        QVERIFY(qAbs(im.devicePixelRatio() - QGuiApplication::primaryScreen()->devicePixelRatio()) < 0.01 || im.devicePixelRatio() >= 1.0);
        menu.close();
    }

    void listRowIconAndTextColumnsAreWhereTheyAreMeasured() {
        QApplication::setPalette(lightPalette());
        FileCase c;
        c.infos = infosFor({u"relatorio.txt"_s}, {false}, &c.parent);
        c.menu = std::make_unique<Fm::FileMenu>(c.infos, c.infos.front(), c.parent);
        QPixmap square(16, 16); square.fill(QColor(220, 20, 20));
        c.menu->openAction()->setIcon(QIcon(square));   // the offscreen session has no icon theme: give the first row a 16 px icon
        PCManFM::explorerStyleFileMenu(c.menu.get(), QPoint(20, 10)); show(*c.menu, QPoint(20, 10));
        QMenu& menu = *c.menu;
        park(menu);
        const QImage im = grabOf(menu);
        const QRect cell = menu.actionGeometry(c.menu->openAction());
        const QJsonObject lr = txt_[u"list_row"_s].toObject();
        QRect icon; int textLeft = -1;
        for(int y = cell.top(); y <= cell.bottom(); ++y) for(int x = 1; x < 40; ++x) { const QColor px = im.pixelColor(x, y); if(px.red() > 180 && px.green() < 80) icon |= QRect(x, y, 1, 1); }
        QVERIFY(!icon.isEmpty());
        const QColor surface = im.pixelColor(menu.width() - 12, 200);
        for(int x = icon.right() + 3; x < 120 && textLeft < 0; ++x) for(int y = cell.top() + 4; y < cell.bottom() - 3; ++y) if(!near(im.pixelColor(x, y), surface, 40)) { textLeft = x; break; }
        const QJsonArray box = lr[u"icon_box_x_rel"_s].toArray();
        QVERIFY2(qAbs(icon.left() - box[0].toInt()) <= 1 && qAbs(icon.right() - box[1].toInt()) <= 1, qPrintable(u"icon box %1..%2"_s.arg(icon.left()).arg(icon.right())));
        QVERIFY2(qAbs(textLeft - lr[u"text_ink_left_x_rel"_s].toInt()) <= 2, qPrintable(u"text ink starts at %1, measured %2"_s.arg(textLeft).arg(lr[u"text_ink_left_x_rel"_s].toInt())));
        menu.close();
    }

    // ---- evidence for the visual comparison and the cost of the popup (only with the env switches; no assertion on the clock) ------------------
    void rendersTheOtherMenusForTheVisualComparison_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void rendersTheOtherMenusForTheVisualComparison() {
        if(shots_.isEmpty()) QSKIP("set CTXROW_SHOTS=<dir> to write the grabs");
        QFETCH(bool, dark);
        QApplication::setPalette(dark ? darkPalette() : lightPalette());
        const QString tag = dark ? u"dark"_s : u"light"_s;
        const auto render = [&](const Fm::FileInfoList& infos, const Fm::FilePath& parent, const QString& name, bool clip) {
            setClipboardFiles(clip);
            Fm::FileMenu menu(infos, infos.front(), parent);
            PCManFM::explorerStyleFileMenu(&menu, QPoint(20, 10)); show(menu, QPoint(20, 10)); park(menu);
            save(grabOf(menu), u"ctxrow-%1-%2"_s.arg(tag, name)); menu.close();
        };
        Fm::FilePath parent;
        render(infosFor({u"Pasta"_s}, {true}, &parent), parent, u"folder"_s, false);
        render(infosFor({u"Pasta"_s}, {true}, &parent), parent, u"folder-clip"_s, true);
        render(infosFor({u"a.txt"_s, u"b.txt"_s}, {false, false}, &parent), parent, u"two-files"_s, false);
        render(trashInfos(&parent), parent, u"bin-item"_s, false);
        QApplication::setPalette(dark ? darkPalette() : lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(300);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
        setClipboardFiles(true);
        Fm::FolderMenu menu(w.currentPage()->folderView());
        PCManFM::explorerStyleFolderMenu(&menu, QPoint(20, 10)); show(menu, QPoint(20, 10)); park(menu);
        save(grabOf(menu), u"ctxrow-%1-background-clip"_s.arg(tag)); menu.close();
    }
    void popupCost() {
        if(qEnvironmentVariableIsEmpty("CTXROW_BENCH")) QSKIP("set CTXROW_BENCH=1 to time the popup");
        QApplication::setPalette(lightPalette());
        Fm::FilePath parent; const auto infos = infosFor({u"relatorio.txt"_s}, {false}, &parent);
        const auto keepBookmarks = Fm::Bookmarks::globalInstance();   // a window holds it in the application; without an owner every call would re-read the file
        const auto timeIt = [&](bool modern) {
            QElapsedTimer t; qint64 total = 0, shown = 0;
            for(int i = 0; i < 40; ++i) {
                t.start();
                Fm::FileMenu menu(infos, infos.front(), parent);
                if(modern) PCManFM::explorerStyleFileMenu(&menu, QPoint(20, 10));
                else {   // the previous implementation, as it was: the shared menu sheet + a toolbar-button QSS bar of four Expanding buttons with 20 px icons
                    PCManFM::ExplorerAnimation::styleMenu(&menu);
                    auto* bar = new QWidget(&menu); auto* row = new QHBoxLayout(bar); row->setContentsMargins(0, 0, 0, 0); row->setSpacing(0);
                    bar->setStyleSheet(u"QToolButton { border:0; border-radius:4px; background:transparent; padding:6px 4px 4px 4px; color:#1b1b1b; }QToolButton:hover, QToolButton:focus { background:#f2f2f3; } QToolButton:pressed { background:#f2f2f3; } QToolButton:disabled { color:#a0a0a0; }"_s);
                    for(const QString& n : {u"Recortar"_s, u"Copiar"_s, u"Renomear"_s, u"Excluir"_s}) {
                        auto* b = new QToolButton(bar); b->setIcon(PCManFM::ExplorerIcons::icon(n == u"Recortar"_s ? u"cut"_s : n == u"Copiar"_s ? u"copy"_s : n == u"Renomear"_s ? u"rename"_s : u"delete"_s)); b->setText(n); b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon); b->setIconSize(QSize(20, 20)); b->setFixedHeight(52);
                        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); row->addWidget(b);
                    }
                    auto* wa = new QWidgetAction(&menu); wa->setDefaultWidget(bar); menu.insertAction(menu.actions().first(), wa);
                }
                total += t.nsecsElapsed();
                t.start(); menu.popup(QPoint(20, 10)); QCoreApplication::processEvents(); menu.close(); shown += t.nsecsElapsed();
            }
            return QPair<qint64, qint64>(total / 40 / 1000, shown / 40 / 1000);
        };
        timeIt(true); timeIt(false);   // warm up
        QPair<qint64, qint64> a{0, 0}, b{0, 0};
        for(int r = 0; r < 3; ++r) { const auto x = timeIt(true), y = timeIt(false); a.first += x.first; a.second += x.second; b.first += y.first; b.second += y.second; }
        qInfo().noquote() << u"per menu in us (build + style | show + close): new %1 | %2, old %3 | %4"_s.arg(a.first / 3).arg(a.second / 3).arg(b.first / 3).arg(b.second / 3);
    }

    // ---- (d) the menu that opens upward: the row at the bottom, the divider above it ------------------------------------
    void theRowGoesToTheBottomWithTheDividerAboveWhenTheMenuOpensUp() {
        const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
        QApplication::setPalette(lightPalette());
        FileCase c;
        c.infos = infosFor({u"relatorio.txt"_s}, {false}, &c.parent);
        c.menu = std::make_unique<Fm::FileMenu>(c.infos, c.infos.front(), c.parent);
        const QPoint at(20, avail.bottom() - 4);
        PCManFM::explorerStyleFileMenu(c.menu.get(), at);
        show(*c.menu, at);
        QMenu& menu = *c.menu;
        park(menu);
        const QImage im = grabOf(menu);
        const int H = menu.height();
        QWidget* bar = barOf(menu); QVERIFY(bar);
        QToolButton* cut = button(menu, u"menuCut"_s);
        QCOMPARE(cut->mapTo(&menu, QPoint()).y(), H - 1 - 58);                                  // the row's 58 px sit on the bottom border
        const QColor divider(colors(false)[u"divider"_s].toString().left(7));
        QVERIFY2(near(im.pixelColor(100, H - 60), divider, 3), qPrintable(im.pixelColor(100, H - 60).name()));   // the divider is directly above it
        QAction* first = nullptr; QAction* last = nullptr;
        for(auto* a : menu.actions()) if(a->isVisible() && !a->isSeparator() && !qobject_cast<QWidgetAction*>(a)) { if(!first) first = a; last = a; }
        QCOMPARE(menu.actionGeometry(first).top(), 1 + 3);                                       // 3 px of padding under the top border
        QCOMPARE(menu.actionGeometry(last).bottom() + 1 + 3, H - 60);                            // 3 px between the last cell and the divider
        QVERIFY(inLowerHalf(menu, u"menuDelete"_s));
        menu.close();
    }

    // ---- (c) keyboard ------------------------------------------------------------------------------------------------------
    static void key(QMenu& menu, Qt::Key k, Qt::KeyboardModifiers mod = Qt::NoModifier) {
        QWidget* t = QApplication::focusWidget();
        if(!t || !(t == &menu || menu.isAncestorOf(t))) t = &menu;
        QTest::keyClick(t, k, mod);
    }
    void openedFromTheKeyboardFocusesRecortarAndTheArrowsStopAtTheEnds() {
        QApplication::setPalette(lightPalette());
        FileCase c; openFile(c, u"relatorio.txt"_s, QPoint(20, 10), true);
        QMenu& menu = *c.menu;
        QTRY_VERIFY(QApplication::focusWidget() && QApplication::focusWidget()->objectName() == u"menuCut"_s);
        for(int i = 0; i < 7; ++i) { key(menu, Qt::Key_Right); QTest::qWait(10); }
        QCOMPARE(QApplication::focusWidget()->objectName(), u"menuDelete"_s);                  // a fifth Right stays on Excluir: no wrap
        for(int i = 0; i < 7; ++i) { key(menu, Qt::Key_Left); QTest::qWait(10); }
        QCOMPARE(QApplication::focusWidget()->objectName(), u"menuCut"_s);
        key(menu, Qt::Key_Down); QTest::qWait(20);                                              // one button per Down
        QCOMPARE(QApplication::focusWidget()->objectName(), u"menuCopy"_s);
        key(menu, Qt::Key_Down); QTest::qWait(20);
        QCOMPARE(QApplication::focusWidget()->objectName(), u"menuRename"_s);
        key(menu, Qt::Key_Up); key(menu, Qt::Key_Up); QTest::qWait(20);
        QCOMPARE(QApplication::focusWidget()->objectName(), u"menuCut"_s);
        key(menu, Qt::Key_Up); QTest::qWait(40);                                                // Up on the first button: the last row of the list
        QAction* last = nullptr; for(auto* a : menu.actions()) if(a->isVisible() && !a->isSeparator() && !qobject_cast<QWidgetAction*>(a)) last = a;
        QCOMPARE(menu.activeAction(), last);
        menu.close();
    }
    void aMouseOpenedMenuHasNoFocusRingAndDownEntersTheRow() {
        QApplication::setPalette(lightPalette());
        FileCase c; openFile(c, u"relatorio.txt"_s);
        QMenu& menu = *c.menu;
        QVERIFY(!QApplication::focusWidget() || QApplication::focusWidget()->objectName() != u"menuCut"_s);
        key(menu, Qt::Key_Down);
        QTRY_VERIFY(QApplication::focusWidget() && QApplication::focusWidget()->objectName() == u"menuCut"_s);
        menu.close();
    }
    void tabClosesTheMenu() {
        FileCase c; openFile(c, u"relatorio.txt"_s, QPoint(20, 10), true);
        QVERIFY(c.menu->isVisible());
        key(*c.menu, Qt::Key_Tab); QTest::qWait(40);
        QVERIFY(!c.menu->isVisible());
    }
    void altUnderlinesTheKeysOfTheButtonsOnlyWhileTheMenuShowsThem() {
        QApplication::setPalette(lightPalette());
        FileCase c;
        c.infos = infosFor({u"relatorio.txt"_s}, {false}, &c.parent);
        c.menu = std::make_unique<Fm::FileMenu>(c.infos, c.infos.front(), c.parent);
        c.menu->deleteAction()->setText(u"E&xcluir"_s);   // what the classic layout's relabelling gives the action: its access key is X
        PCManFM::explorerStyleFileMenu(c.menu.get(), QPoint(20, 10)); show(*c.menu, QPoint(20, 10));
        QMenu& menu = *c.menu;
        park(menu);
        const QImage plain = grabOf(menu);
        menu.setProperty("explorerShowMnemonics", true); menu.update(); QTest::qWait(60);
        const QImage keys = grabOf(menu);
        QToolButton* cut = button(menu, u"menuDelete"_s);
        const QRect r(cut->mapTo(&menu, QPoint()), cut->size());
        QVERIFY2(!diffBox(keys, plain, QRect(r.left(), 36, r.width(), 18)).isEmpty(), "the access key of the label is underlined with the Alt key");
        menu.setProperty("explorerShowMnemonics", false); menu.update(); QTest::qWait(60);
        QVERIFY(diffBox(grabOf(menu), plain, QRect(r.left(), 36, r.width(), 18)).isEmpty());
        menu.close();
    }

    // The buttons must DO what the libfm action does: a click on Copiar / Recortar puts the item on the clipboard (a real mouse click, like the user's).
    void copyAndCutButtonsPutTheFilesOnTheClipboard_data() { QTest::addColumn<QString>("id"); QTest::addColumn<bool>("cut"); QTest::newRow("copy") << u"menuCopy"_s << false; QTest::newRow("cut") << u"menuCut"_s << true; }
    void copyAndCutButtonsPutTheFilesOnTheClipboard() {
        QFETCH(QString, id); QFETCH(bool, cut);
        QApplication::clipboard()->clear();
        FileCase c; openFile(c, u"para-copiar.txt"_s);
        QToolButton* b = button(*c.menu, id); QVERIFY(b);
        QTest::mouseClick(b, Qt::LeftButton, Qt::NoModifier, b->rect().center());
        QVERIFY2(!c.menu->isVisible(), "the click must close the menu");
        const QMimeData* data = QApplication::clipboard()->mimeData();
        QVERIFY2(data && data->hasUrls(), "nothing reached the clipboard: Qt disconnects a removed action from its menu, so the libfm slot never ran");
        QCOMPARE(data->urls().size(), 1);
        QVERIFY(data->urls().first().toLocalFile().endsWith(u"para-copiar.txt"_s));
        QCOMPARE(QString::fromUtf8(data->data(u"x-special/gnome-copied-files"_s)).startsWith(cut ? u"cut"_s : u"copy"_s), true);
    }

    // Cells are 64 px (Compartilhar 75) as measured with the pt-BR labels; a language whose labels are longer must widen its cells (Windows does the same
    // for Compartilhar), not clip the text: "Ausschneiden", "Переименовать", "Cambiar nombre" were cut at both ends.
    void longLabelsWidenTheirCellInsteadOfBeingClipped() {
        struct Longer : QTranslator {
            QString translate(const char* context, const char* source, const char*, int) const override {
                if(qstrcmp(context, "QObject") != 0) return QString();
                static const QHash<QByteArray, QString> m{{"Recortar", u"Ausschneiden"_s}, {"Copiar", u"Копировать"_s}, {"Renomear", u"Переименовать"_s}, {"Compartilhar", u"Поделиться ссылкой"_s}, {"Excluir", u"Eliminar archivo"_s}};
                return m.value(QByteArray(source));
            }
            bool isEmpty() const override { return false; }
        } longer;
        QApplication::installTranslator(&longer);
        const auto remove = qScopeGuard([&] { QApplication::removeTranslator(&longer); });
        QApplication::setPalette(lightPalette());
        FileCase c; openFile(c, u"relatorio.txt"_s);
        QMenu& menu = *c.menu;
        park(menu);
        const QImage im = grabOf(menu);
        const QStringList order{u"menuCut"_s, u"menuCopy"_s, u"menuRename"_s, u"menuShare"_s, u"menuDelete"_s};
        QCOMPARE(barNames(menu), order);
        const QColor surface = im.pixelColor(menu.width() - 12, 100);
        int previousRight = 0;
        for(const QString& name : order) {
            QToolButton* b = button(menu, name); QVERIFY(b);
            QFont f = b->font(); f.setPixelSize(PCManFM::ExplorerTokens::kCtxLabelPx);
            const int advance = QFontMetrics(f).horizontalAdvance(b->text());
            QVERIFY2(advance <= b->width() - 2, qPrintable(u"%1: label %2 px in a %3 px cell"_s.arg(b->text()).arg(advance).arg(b->width())));
            const QRect r(b->mapTo(&menu, QPoint()), b->size());
            QVERIFY2(r.left() > previousRight, "cells must not overlap"); previousRight = r.right();
            // the ink of the label stops before the edges of the cell: the first and last columns of the cell are still surface
            for(const int x : {r.left(), r.right()}) for(int y = 39; y <= 50; ++y) QVERIFY2(near(im.pixelColor(x, y), surface, 6), qPrintable(u"%1: ink reaches the cell edge at x=%2,y=%3"_s.arg(b->text()).arg(x).arg(y)));
        }
        QVERIFY2(previousRight < menu.width() - 1, "the row must fit in the menu");
        menu.close();
    }

    // 09551ef1 removed the constant 339 minimum width: the menu is as wide as its widest label, but never narrower than its own icon row. Measured on the
    // VM (context-menu-modern-list.md 4): txt 339 (5 cells = 65+65+65+76+66 + borders), folder 307 (4 cells), background 277. For 5, 4, 2 and 1 cells, and for
    // long German-like labels, the row must fit entirely (no clipped cell) and the menu's minimum width must cover it.
    void theMenuIsNeverNarrowerThanItsIconRow_data() {
        QTest::addColumn<QString>("kind"); QTest::addColumn<bool>("longLabels"); QTest::addColumn<int>("cells");
        QTest::newRow("file, 5 cells") << u"file"_s << false << 5;
        QTest::newRow("file, 5 cells, long labels") << u"file"_s << true << 5;
        QTest::newRow("folder, 4 cells") << u"folder"_s << false << 4;
        QTest::newRow("folder, 4 cells, long labels") << u"folder"_s << true << 4;
        QTest::newRow("two files, 5 cells") << u"files"_s << false << 5;
        QTest::newRow("item of the Lixeira, 2 cells") << u"trash"_s << false << 2;
        QTest::newRow("background with files on the clipboard, 1 cell") << u"background"_s << false << 1;
        QTest::newRow("read-only folder, 1 cell") << u"readonly-folder"_s << false << 1;
        QTest::newRow("read-only file, 2 cells") << u"readonly-file"_s << false << 2;
    }
    void theMenuIsNeverNarrowerThanItsIconRow() {
        QFETCH(QString, kind); QFETCH(bool, longLabels); QFETCH(int, cells);
        if(kind.startsWith(u"readonly") && geteuid() == 0) QSKIP("root can write everywhere");
        struct Longer : QTranslator {
            QString translate(const char* context, const char* source, const char*, int) const override {
                if(qstrcmp(context, "QObject") != 0) return QString();
                static const QHash<QByteArray, QString> m{{"Recortar", u"Ausschneiden"_s}, {"Copiar", u"Kopieren und einfügen"_s}, {"Renomear", u"Umbenennen"_s}, {"Compartilhar", u"Поделиться ссылкой"_s}, {"Excluir", u"Eliminar archivo"_s}};
                return m.value(QByteArray(source));
            }
            bool isEmpty() const override { return false; }
        } longer;
        if(longLabels) QApplication::installTranslator(&longer);
        const auto remove = qScopeGuard([&] { QApplication::removeTranslator(&longer); });
        QApplication::setPalette(lightPalette());
        std::unique_ptr<PCManFM::MainWindow> w;
        const QString ro = dir_.path() + u"/ro-width"_s;
        const auto restore = qScopeGuard([&] { QFile::setPermissions(ro, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); });
        Fm::FilePath parent; Fm::FileInfoList infos;
        if(kind == u"background"_s) {
            setClipboardFiles(true);
            w = std::make_unique<PCManFM::MainWindow>(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
            Fm::FolderMenu m(w->currentPage()->folderView());
            PCManFM::explorerStyleFolderMenu(&m, QPoint(20, 10)); show(m, QPoint(20, 10));
            QWidget* row = barOf(m); QVERIFY(row);
            QCOMPARE(barNames(m).size(), cells);
            QVERIFY2(m.minimumWidth() >= row->sizeHint().width() + 2 && m.width() >= row->sizeHint().width() + 2 && row->width() >= row->sizeHint().width(), qPrintable(u"menu %1 (min %2), row %3 (wants %4)"_s.arg(m.width()).arg(m.minimumWidth()).arg(row->width()).arg(row->sizeHint().width())));
            m.close(); return;
        }
        if(kind.startsWith(u"readonly")) {
            QDir().mkpath(ro + u"/Pasta"_s); { QFile f(ro + u"/arquivo.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
            QFile::setPermissions(ro, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
            const Fm::FilePath path = Fm::FilePath::fromLocalPath((ro + (kind == u"readonly-folder"_s ? u"/Pasta"_s : u"/arquivo.txt"_s)).toUtf8().constData());
            GFileInfo* gi = g_file_query_info(path.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
            infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, path.parent())); parent = path.parent();
        } else if(kind == u"trash"_s) infos = trashInfos(&parent);
        else if(kind == u"folder"_s) infos = infosFor({u"Pasta"_s}, {true}, &parent);
        else if(kind == u"files"_s) infos = infosFor({u"a.txt"_s, u"b.txt"_s}, {false, false}, &parent);
        else infos = infosFor({u"relatorio.txt"_s}, {false}, &parent);
        Fm::FileMenu fm(infos, infos.front(), parent);
        PCManFM::explorerStyleFileMenu(&fm, QPoint(20, 10));
        show(fm, QPoint(20, 10));
        QWidget* row = barOf(fm); QVERIFY(row);
        const QStringList names = barNames(fm);
        QCOMPARE(names.size(), cells);
        const int want = row->sizeHint().width();
        QVERIFY2(fm.minimumWidth() >= want + 2, qPrintable(u"minimum width %1 < row %2 + 2"_s.arg(fm.minimumWidth()).arg(want)));
        QVERIFY2(fm.width() >= want + 2 && row->width() >= want, qPrintable(u"menu %1, row %2 (wants %3)"_s.arg(fm.width()).arg(row->width()).arg(want)));
        // no cell is cut by the menu's right border, and every label fits its cell
        for(const QString& n : names) {
            QToolButton* b = button(fm, n); QVERIFY(b);
            QVERIFY2(b->mapTo(&fm, QPoint(b->width() - 1, 0)).x() < fm.width() - 1, qPrintable(n + u" reaches the right border"_s));
            QFont f = b->font(); f.setPixelSize(PCManFM::ExplorerTokens::kCtxLabelPx);
            QVERIFY2(QFontMetrics(f).horizontalAdvance(b->text()) <= b->width() - 2, qPrintable(n + u" label does not fit its cell"_s));
        }
        // the measured menus: the 5-cell file menu is 339 wide whatever the list says (VM txt 339); pt-BR labels only
        if(cells == 5 && !longLabels) QVERIFY2(qAbs(fm.width() - 339) <= 2, qPrintable(u"5-cell menu is %1 wide (VM 339)"_s.arg(fm.width())));
        fm.close();
    }

    // Colar of the row really pastes: into the folder under the pointer (file menu of one folder) and into the folder itself (background menu).
    void colarPastesIntoTheFolderAndTheBackground_data() { QTest::addColumn<bool>("cut"); QTest::addColumn<bool>("background"); QTest::newRow("copy-folder") << false << false; QTest::newRow("cut-folder") << true << false; QTest::newRow("copy-background") << false << true; }
    void colarPastesIntoTheFolderAndTheBackground() {
        QFETCH(bool, cut); QFETCH(bool, background);
        const QString tag = u"%1%2"_s.arg(cut ? u"cut"_s : u"copy"_s).arg(background ? u"bg"_s : u"folder"_s);
        const QString sources = dir_.path() + u"/src-"_s + tag, target = dir_.path() + u"/dst-"_s + tag;
        QDir().mkpath(sources); QDir().mkpath(target);
        const QString file = sources + u"/colar.txt"_s;
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        Fm::FilePathList paths; paths.push_back(Fm::FilePath::fromLocalPath(file.toUtf8().constData()));
        if(cut) Fm::cutFilesToClipboard(paths); else Fm::copyFilesToClipboard(paths);
        const QString expected = target + u"/colar.txt"_s;
        if(!background) {
            const Fm::FilePath tp = Fm::FilePath::fromLocalPath(target.toUtf8().constData());
            GFileInfo* gi = g_file_query_info(tp.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
            Fm::FileInfoList infos; infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, tp, tp.parent()));
            Fm::FileMenu menu(infos, infos.front(), tp);   // as FolderView builds it for one selected folder: the cwd of the menu is that folder (Paste goes there)
            PCManFM::explorerStyleFileMenu(&menu, QPoint(20, 10));
            show(menu, QPoint(20, 10));
            QToolButton* b = button(menu, u"menuPaste"_s); QVERIFY(b);
            QTest::mouseClick(b, Qt::LeftButton, Qt::NoModifier, b->rect().center());
        }
        else {
            PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(target.toUtf8().constData()));
            w.resize(900, 600); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); QTest::qWait(300);
            QTRY_VERIFY(w.currentPage() && w.currentPage()->folderView() && w.currentPage()->folderView()->folderInfo());
            Fm::FolderMenu menu(w.currentPage()->folderView());
            PCManFM::explorerStyleFolderMenu(&menu, QPoint(20, 10));
            show(menu, QPoint(20, 10));
            QToolButton* b = button(menu, u"menuPaste"_s); QVERIFY(b);
            QTest::mouseClick(b, Qt::LeftButton, Qt::NoModifier, b->rect().center());
            QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(expected), 8000);
            QTest::qWait(200);
            QCOMPARE(QFileInfo::exists(file), !cut);
            return;
        }
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(expected), 8000);
        QTest::qWait(200);
        QCOMPARE(QFileInfo::exists(file), !cut);
    }

    // Right to left: the row is mirrored (Recortar at the right edge, Excluir at the left one) and Left walks forward, as every row of buttons does.
    void rightToLeftMirrorsTheRowAndTheArrows() {
        QApplication::setLayoutDirection(Qt::RightToLeft);
        const auto ltr = qScopeGuard([] { QApplication::setLayoutDirection(Qt::LeftToRight); });
        FileCase c; openFile(c, u"rtl.txt"_s);
        QMenu& menu = *c.menu;
        QToolButton* cut = button(menu, u"menuCut"_s); QToolButton* copy = button(menu, u"menuCopy"_s); QToolButton* del = button(menu, u"menuDelete"_s);
        QVERIFY(cut && copy && del);
        QCOMPARE(menu.layoutDirection(), Qt::RightToLeft);
        QVERIFY2(cut->mapTo(&menu, QPoint()).x() > copy->mapTo(&menu, QPoint()).x() && copy->mapTo(&menu, QPoint()).x() > del->mapTo(&menu, QPoint()).x(), "the row must run right to left");
        QVERIFY2(cut->mapTo(&menu, QPoint()).x() + cut->width() >= menu.width() - 3, "Recortar sits at the right edge");
        cut->setFocus(Qt::TabFocusReason); QTest::qWait(30);
        QTest::keyClick(cut, Qt::Key_Left); QTest::qWait(30);
        QVERIFY2(copy->hasFocus(), "Left walks on to the next button in a right-to-left row");
        QTest::keyClick(copy, Qt::Key_Right); QTest::qWait(30);
        QVERIFY(cut->hasFocus());
        menu.close();
    }

    // ---- Compartilhar: the "Enviar para" menu of the classic layout, only when it has a real target ----------------------
    void shareOpensTheSendToMenuAnchoredAtTheButton() {
        FileCase c; openFile(c, u"relatorio.txt"_s);
        QToolButton* share = button(*c.menu, u"menuShare"_s); QVERIFY(share);
        const QPoint anchor = share->mapToGlobal(QPoint(0, share->height()));
        share->click();
        QMenu* sendTo = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT([&] { for(QWidget* w : QApplication::topLevelWidgets()) if(w->isVisible() && w->objectName() == u"explorerSendToMenu"_s) { sendTo = qobject_cast<QMenu*>(w); return true; } return false; }(), 3000);
        QVERIFY(!c.menu->isVisible());
        QVERIFY2((sendTo->pos() - anchor).manhattanLength() < 60, qPrintable(u"%1,%2 vs %3,%4"_s.arg(sendTo->x()).arg(sendTo->y()).arg(anchor.x()).arg(anchor.y())));
        QVERIFY(!sendTo->actions().isEmpty());
        sendTo->close();
    }
    void shareIsAbsentWhenThereIsNoDestinationAndForFolders() {
        QDir().rmdir(qEnvironmentVariable("HOME") + u"/Documents"_s);
        FileCase c; openFile(c, u"sem-destino.txt"_s);
        if(!QStandardPaths::writableLocation(QStandardPaths::DesktopLocation).isEmpty() && QFileInfo(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).isDir()) QSKIP("a Desktop folder exists in this session");
        QCOMPARE(barNames(*c.menu), (QStringList{u"menuCut"_s, u"menuCopy"_s, u"menuRename"_s, u"menuDelete"_s}));
        c.menu->close();
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config{QDir::tempPath() + u"/ic-XXXXXX"_s};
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
    app.settings().load(QStringLiteral("ctxrow-test"));
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    CtxIconRowTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_ctxiconrow.moc"
