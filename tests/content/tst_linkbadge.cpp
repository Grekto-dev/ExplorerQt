// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The mark of a symbolic link sits in the BOTTOM left quadrant of the icon, as on Windows (libfm-qt paints it in the top left one). Real main
// window and real dialog list, every view mode, pixels of the grabbed viewport; runs at DPR 1 / 1.5 / 2. The synthetic "Windows" set paints every
// role in its own solid colour, so the box of an icon and of each mark is read exactly; the Fluent glyphs are read as what differs between a link
// and the same file that is not one.
#include "application.h"
#include "explorercontent.h"
#include "explorerfdparts.h"
#include "explorerfileicon.h"
#include "explorericons.h"
#include "explorerwindowsicons.h"
#include "mainwindow.h"
#include "settings.h"
#ifdef EXPLORER_TEST_HOOKS   // the synthetic set needs the hooks
#include "synthetic_windows_set.h"
#endif
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/cachedfoldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <QListView>
#include <QPainter>
#include <QScreen>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

#ifdef EXPLORER_TEST_HOOKS
namespace {
const QColor kWarning(255, 0, 255);

bool near(QRgb a, const QColor& b) { return qAbs(qRed(a) - b.red()) <= 3 && qAbs(qGreen(a) - b.green()) <= 3 && qAbs(qBlue(a) - b.blue()) <= 3; }

// bounding box (device pixels) of the pixels of `region` for which `wanted` says yes
template<class F> QRect boxOf(const QRect& region, F wanted) {
    int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
    for(int y = region.top(); y <= region.bottom(); ++y)
        for(int x = region.left(); x <= region.right(); ++x)
            if(wanted(x, y)) { x0 = qMin(x0, x); y0 = qMin(y0, y); x1 = qMax(x1, x); y1 = qMax(y1, y); }
    return x1 < 0 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
}
QRect colourBox(const QImage& img, const QRect& region, const QColor& colour) {
    return boxOf(region.intersected(img.rect()), [&](int x, int y) { return near(img.pixel(x, y), colour); });
}
// the colour most pixels of `region` have, the page (the top right pixel) left out
QColor mostFrequent(const QImage& img, const QRect& region) {
    QHash<QRgb, int> count;
    const QRect r = region.intersected(img.rect());
    const QRgb page = img.pixel(r.topRight());
    for(int y = r.top(); y <= r.bottom(); ++y) for(int x = r.left(); x <= r.right(); ++x) if(img.pixel(x, y) != page) ++count[img.pixel(x, y)];
    QRgb best = 0;
    int most = 0;
    for(auto it = count.cbegin(); it != count.cend(); ++it) if(it.value() > most) { best = it.key(); most = it.value(); }
    return QColor::fromRgb(best);
}
// the mark in its quadrant: inside it and in its middle (the theme lookup does not enlarge a frame of a downloaded icon, so it need not fill it)
bool inQuadrant(const QRect& found, const QRect& quadrant, int slack) {
    return !found.isNull() && quadrant.adjusted(-slack, -slack, slack, slack).contains(found)
        && (found.center() - quadrant.center()).manhattanLength() <= 2 * slack + 2;
}
QString text(const QRect& r) { return u"%1,%2 %3x%4"_s.arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); }
}   // namespace

class LinkBadgeTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;
    std::unique_ptr<SyntheticWindows::Set> set_;
    QString shots_ = qEnvironmentVariable("BADGE_SHOTS");

    struct Shot {
        QImage image;                      // the viewport, device pixels
        QHash<QString, QRect> cells;       // item name -> visual rect, device pixels
        int edge = 0;                      // icon edge, device pixels
    };
    double dpr() const { return QGuiApplication::primaryScreen()->devicePixelRatio(); }
    static QPalette palette(bool dark) {
        QPalette p = QApplication::palette();
        const QColor bg = dark ? QColor(32, 32, 32) : QColor(255, 255, 255), fg = dark ? QColor(240, 240, 240) : QColor(26, 26, 26);
        p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
        p.setColor(QPalette::WindowText, fg); p.setColor(QPalette::Base, bg); p.setColor(QPalette::Text, fg);
        return p;
    }
    Shot take(Fm::FolderView* view, const QString& name) const {
        Shot s;
        QCoreApplication::processEvents();
        QTest::qWait(150);
        QAbstractItemView* child = view->childView();
        s.image = child->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const double r = dpr();
        for(int row = 0; row < view->model()->rowCount(); ++row) {
            const QModelIndex idx = view->model()->index(row, 0);
            const QRect c = child->visualRect(idx);
            s.cells.insert(idx.data(Qt::DisplayRole).toString(), QRect(qRound(c.x() * r), qRound(c.y() * r), qRound(c.width() * r), qRound(c.height() * r)));
        }
        s.edge = qRound(child->iconSize().height() * r);
        if(!shots_.isEmpty()) { QDir().mkpath(shots_); s.image.save(shots_ + u'/' + name + u".png"_s); }
        return s;
    }
    // the folder `dir` in the main window, in the view mode of `id` ("32": medium icons at 32 px)
    Shot window(const QString& dir, const QString& id, bool dark, const QString& name) {
        QApplication::setPalette(palette(dark));
        ExplorerIcons::installTheme();
        MainWindow w(Fm::FilePath::fromLocalPath((fixture_.path() + u'/' + dir).toUtf8().constData()));
        w.resize(1104, 760);
        w.show();
        if(!QTest::qWaitForWindowExposed(&w)) return {};
        QTest::qWait(150);
        if(!explorerApplyViewMode(w.currentPage(), id == u"32"_s ? "m" : id.toLatin1().constData())) return {};
        View* view = w.currentPage()->folderView();
        if(id == u"32"_s) view->setIconSize(Fm::FolderView::IconMode, QSize(32, 32));
        QTest::qWait(250);
        return take(view, name);
    }
    // the folder `dir` in the list of the Open / Save dialog
    Shot dialogList(const QString& dir, Fm::FolderView::ViewMode mode, bool dark, const QString& name) {
        QApplication::setPalette(palette(dark));
        ExplorerIcons::installTheme();
        ExplorerFdView view;
        view.resize(640, 420);
        auto* source = Fm::CachedFolderModel::modelFromPath(Fm::FilePath::fromLocalPath((fixture_.path() + u'/' + dir).toUtf8().constData()));
        auto* proxy = new Fm::ProxyFolderModel();
        proxy->setParent(&view);
        proxy->setSourceModel(source);
        view.useModel(proxy);
        view.show();
        Shot s;
        if(QTest::qWaitForWindowExposed(&view) && QTest::qWaitFor([&] { return proxy->rowCount() == 3; }, 5000)) {
            view.setMode(mode);
            QTest::qWait(250);
            s = take(&view, name);
        }
        view.hide();
        source->unref();
        return s;
    }
    Shot shot(const QString& dir, const QString& id, bool dark, const QString& name) {
        if(id == u"fd-icons"_s) return dialogList(dir, Fm::FolderView::IconMode, dark, name);
        if(id == u"fd-list"_s) return dialogList(dir, Fm::FolderView::CompactMode, dark, name);
        if(id == u"fd-details"_s) return dialogList(dir, Fm::FolderView::DetailedListMode, dark, name);
        return window(dir, id, dark, name);
    }
    static void modes() {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("dark");
        for(const char* mode : {"xl", "l", "m", "32", "s", "list", "details", "fd-icons", "fd-list", "fd-details"})
            for(const bool dark : {false, true})
                QTest::addRow("%s-%s", mode, dark ? "dark" : "light") << QString::fromLatin1(mode) << dark;
    }
    static void write(const QString& path, const char* bytes) { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(bytes); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        QDir d(fixture_.path());
        QVERIFY(d.mkdir(u"plain"_s) && d.mkdir(u"links"_s) && d.mkpath(u"marks/emblems"_s));
        const char* entry = "[Desktop Entry]\nType=Application\nName=b.desktop\nExec=true\n";   // the dialog shows the entry's name
        write(d.filePath(u"plain/a.txt"_s), "x");
        write(d.filePath(u"plain/b.desktop"_s), entry);
        write(d.filePath(u"plain/c.txt"_s), "x");
        QVERIFY(QFile::link(d.filePath(u"plain/a.txt"_s), d.filePath(u"links/a.txt"_s)));
        QVERIFY(QFile::link(d.filePath(u"plain/b.desktop"_s), d.filePath(u"links/b.desktop"_s)));   // a link AND an untrusted launcher
        QVERIFY(QFile::link(d.filePath(u"nowhere"_s), d.filePath(u"links/c.txt"_s)));               // a broken link
        // the warning of an untrusted launcher is a theme icon no set of the app has: give the theme lookup one of a colour of its own
        QImage warning(64, 64, QImage::Format_ARGB32);
        warning.fill(kWarning);
        QVERIFY(warning.save(d.filePath(u"marks/emblem-important.png"_s)));
        QIcon::setFallbackSearchPaths(QStringList{d.filePath(u"marks"_s)});
        set_ = std::make_unique<SyntheticWindows::Set>();
        QVERIFY(set_->ok());
    }
    void cleanupTestCase() { set_.reset(); }

    void theDownloadedMarkSitsInTheBottomLeftQuadrant_data() { modes(); }
    void theDownloadedMarkSitsInTheBottomLeftQuadrant() {
        QFETCH(QString, mode); QFETCH(bool, dark);
        static_cast<Application*>(qApp)->setWindowsIconTheme(true);
        static_cast<Application*>(qApp)->setPreferDownloadedIcons(true);
        QVERIFY(ExplorerIcons::windowsSetActive());
        const QColor mark = SyntheticWindows::colorFor(WindowsIcons::manifest().fileFor(u"emblem-symbolic-link"_s));
        const Shot plain = shot(u"plain"_s, mode, dark, u"win-"_s + mode + u"-plain"_s + (dark ? u"-dark"_s : QString()));
        const Shot links = shot(u"links"_s, mode, dark, u"win-"_s + mode + u"-links"_s + (dark ? u"-dark"_s : QString()));
        QVERIFY(plain.cells.size() == 3 && links.cells.size() == 3);
        // the icon box: the edge of the view around the middle of the (framed, solid) icon of a.txt
        const QRect icon = colourBox(plain.image, plain.cells.value(u"a.txt"_s), mostFrequent(plain.image, plain.cells.value(u"a.txt"_s)));
        QVERIFY2(!icon.isNull(), "the icon of a.txt is not on screen");
        const int edge = plain.edge, half = edge / 2;
        const QPoint offset(qRound(icon.x() + icon.width() / 2.0 - edge / 2.0) - plain.cells.value(u"a.txt"_s).x(),
                            qRound(icon.y() + icon.height() / 2.0 - edge / 2.0) - plain.cells.value(u"a.txt"_s).y());
        const int slack = qMax(1, qRound(dpr()));
        for(const QString& name : {u"a.txt"_s, u"b.desktop"_s, u"c.txt"_s}) {
            const QRect cell = links.cells.value(name);
            const QRect box(cell.topLeft() + offset, QSize(edge, edge));
            const QRect found = colourBox(links.image, cell, mark);
            const QRect want(box.left(), box.top() + edge - half, half, half);
            QVERIFY2(inQuadrant(found, want, slack), qPrintable(u"%1: the link mark is at %2, the bottom left quadrant of %3 is %4"_s.arg(name, text(found), text(box), text(want))));
            QVERIFY2(colourBox(plain.image, plain.cells.value(name), mark).isNull(), qPrintable(name + u": a mark on a file that is not a link"_s));
        }
        // the warning: bottom left where libfm puts it; top left when the launcher is a link too, so that neither covers the other
        const QRect lone = colourBox(plain.image, plain.cells.value(u"b.desktop"_s), kWarning);
        const QRect loneBox(plain.cells.value(u"b.desktop"_s).topLeft() + offset, QSize(edge, edge));
        QVERIFY2(inQuadrant(lone, QRect(loneBox.left(), loneBox.top() + half, half, half), slack), qPrintable(u"the warning of a launcher moved: %1 in %2"_s.arg(text(lone), text(loneBox))));
        const QRect both = colourBox(links.image, links.cells.value(u"b.desktop"_s), kWarning);
        const QRect bothBox(links.cells.value(u"b.desktop"_s).topLeft() + offset, QSize(edge, edge));
        QVERIFY2(inQuadrant(both, QRect(bothBox.topLeft(), QSize(half, half)), slack), qPrintable(u"the warning of a linked launcher is at %1 in %2"_s.arg(text(both), text(bothBox))));
    }

    void theFluentMarkSitsInTheBottomLeftQuadrant_data() { modes(); }
    void theFluentMarkSitsInTheBottomLeftQuadrant() { checkMarkByDifference(false); }
    void ourDrawnMarkSitsInTheBottomLeftQuadrant_data() { modes(); }
    void ourDrawnMarkSitsInTheBottomLeftQuadrant() { checkMarkByDifference(true); }

    // A broken link: one arrow, the mark. Its picture in the list is the blank page, not the shortcut art (which has an arrow of its own).
    void aBrokenLinkHasOneArrow() {
        static_cast<Application*>(qApp)->setWindowsIconTheme(true);
        static_cast<Application*>(qApp)->setPreferDownloadedIcons(false);
        QApplication::setPalette(palette(false));
        ExplorerIcons::installTheme();
        MainWindow w(Fm::FilePath::fromLocalPath((fixture_.path() + u"/links"_s).toUtf8().constData()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        View* view = w.currentPage()->folderView();
        QTRY_COMPARE(view->model()->rowCount(), 3);
        QImage broken;
        for(int row = 0; row < 3; ++row) {
            const QModelIndex idx = view->model()->index(row, 0);
            const auto file = idx.data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>();
            if(idx.data(Qt::DisplayRole).toString() == u"c.txt"_s) broken = ExplorerFileIcon::fromInfo(file->icon()).pixmap(96, 96).toImage();
        }
        QVERIFY(!broken.isNull());
        QVERIFY2(broken != ExplorerIcons::icon(u"shortcut"_s).pixmap(96, 96).toImage(), "the picture of a broken link has an arrow under the mark");
        QCOMPARE(broken, ExplorerIcons::icon(u"unknown"_s).pixmap(96, 96).toImage());
    }

private:
    void checkMarkByDifference(bool windowsTheme) {
        QFETCH(QString, mode); QFETCH(bool, dark);
        static_cast<Application*>(qApp)->setWindowsIconTheme(windowsTheme);
        static_cast<Application*>(qApp)->setPreferDownloadedIcons(false);
        QCOMPARE(ExplorerIcons::windowsSetActive(), windowsTheme);
        const Shot plain = shot(u"plain"_s, mode, dark, (windowsTheme ? u"ours-"_s : u"fluent-"_s) + mode + u"-plain"_s + (dark ? u"-dark"_s : QString()));
        const Shot links = shot(u"links"_s, mode, dark, (windowsTheme ? u"ours-"_s : u"fluent-"_s) + mode + u"-links"_s + (dark ? u"-dark"_s : QString()));
        QVERIFY(plain.cells.size() == 3 && links.cells.size() == 3);
        const QRect a = plain.cells.value(u"a.txt"_s), b = links.cells.value(u"a.txt"_s);
        QCOMPARE(a, b);
        const QRect changed = boxOf(a.intersected(plain.image.rect()), [&](int x, int y) { return plain.image.pixel(x, y) != links.image.pixel(x, y); });
        QVERIFY2(!changed.isNull(), "a link and a file look the same: no mark");
        // below the middle of the icon and left of it: the icon of a.txt is centred in its box, whose place is that of the warning-free cell
        const QColor bg = plain.image.pixelColor(a.right() - 1, a.top() + 1);
        const bool stacked = mode == u"xl"_s || mode == u"l"_s || mode == u"m"_s || mode == u"32"_s || mode == u"fd-icons"_s;
        const QRect iconPart = stacked ? QRect(a.left(), a.top(), a.width(), qRound(4 * dpr()) + plain.edge) : QRect(a.left(), a.top(), plain.edge + qRound(16 * dpr()), a.height());
        const QRect icon = boxOf(iconPart.intersected(plain.image.rect()), [&](int x, int y) { return !near(plain.image.pixel(x, y), bg); });
        QVERIFY(!icon.isNull());
        const QPoint middle = icon.center();
        const int slack = qMax(1, qRound(dpr()));
        QVERIFY2(changed.right() <= middle.x() + slack && changed.top() >= middle.y() - slack,
                 qPrintable(u"the mark %1 is not below and left of the middle of the icon %2"_s.arg(text(changed), text(icon))));
    }
};
#endif

int main(int argc, char** argv) {
#ifndef EXPLORER_TEST_HOOKS   // the synthetic set needs the hooks
    Q_UNUSED(argc) Q_UNUSED(argv)
    return 0;
#else
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qunsetenv("EXPLORER_ICON_SET");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"link-badge-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    LinkBadgeTest test;
    return QTest::qExec(&test, argc, argv);
#endif
}
#include "tst_linkbadge.moc"
