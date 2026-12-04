// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 21 (user): in the "Ícones grandes" view the ICONS (file-type / folder glyphs) are 10 % bigger; the THUMBNAILS (image previews) keep their size;
// every other view mode is untouched. Real offscreen window, real libfm view, pixels read from the grabbed viewport. Runs at DPR 1 / 1.5 / 2
// (QT_SCALE_FACTOR from CTest), light and dark.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include "explorertokens.h"
#include "explorerappicons.h"
#include "explorercomputerpage.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/folderitemdelegate.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QListView>
#include <QImage>
#include <QTranslator>
#include <QFontMetrics>
#include <QPainter>
#include <QItemSelectionModel>
#include <QScreen>
#include <cmath>
#include "settings.h"

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QImage photo() {   // every pixel different, opaque: a scaled or shifted copy cannot match it
    QImage img(256, 180, QImage::Format_RGB32);
    for(int y = 0; y < img.height(); ++y) for(int x = 0; x < img.width(); ++x) img.setPixel(x, y, qRgb(x, 255 - y, (x * 7 + y * 13) & 255));
    return img;
}
// bounding box (device pixels) of what differs from `bg` inside `region` of `img`
QRect inkBox(const QImage& img, const QRect& region, const QColor& bg, int tol = 6) {
    int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
    for(int y = qMax(0, region.top()); y <= qMin(img.height() - 1, region.bottom()); ++y)
        for(int x = qMax(0, region.left()); x <= qMin(img.width() - 1, region.right()); ++x) {
            const QColor c = img.pixelColor(x, y);
            if(qAbs(c.red() - bg.red()) > tol || qAbs(c.green() - bg.green()) > tol || qAbs(c.blue() - bg.blue()) > tol) { x0 = qMin(x0, x); y0 = qMin(y0, y); x1 = qMax(x1, x); y1 = qMax(y1, y); }
        }
    return x1 < 0 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
}
QRect toDevice(const QRect& r, double dpr) { return QRect(qRound(r.x() * dpr), qRound(r.y() * dpr), qRound(r.width() * dpr), qRound(r.height() * dpr)); }
}   // namespace

class LargeIconsTest : public QObject {
    Q_OBJECT
    QTranslator translator_;
    QTemporaryDir fixture_;
    QString shots_ = qEnvironmentVariable("W21_SHOTS");
    struct Win {
        std::unique_ptr<MainWindow> window;
        View* view = nullptr;
        QListView* list = nullptr;
    };
    double dpr() const { return QGuiApplication::primaryScreen()->devicePixelRatio(); }
    Win open(bool dark, const char* mode, const QString& dir = QString()) {
        Win w;
        QPalette p = QApplication::palette();
        const QColor bg = dark ? QColor(32, 32, 32) : QColor(255, 255, 255), fg = dark ? QColor(240, 240, 240) : QColor(26, 26, 26);
        p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
        p.setColor(QPalette::WindowText, fg); p.setColor(QPalette::Base, bg); p.setColor(QPalette::Text, fg);
        QApplication::setPalette(p);
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath((dir.isEmpty() ? fixture_.path() : dir).toUtf8().constData())));
        w.window->resize(1104, 700);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.window->activateWindow();
        QTest::qWait(150);
        if(!explorerApplyViewMode(w.window->currentPage(), mode)) return w;
        w.view = w.window->currentPage()->folderView();
        w.list = qobject_cast<QListView*>(w.view->childView());
        QTest::qWait(250);
        return w;
    }
    static QModelIndex indexOf(const Win& w, const QString& name) {
        auto* m = w.view->model();
        for(int r = 0; r < m->rowCount(); ++r) if(m->index(r, 0).data(Qt::DisplayRole).toString() == name) return m->index(r, 0);
        return {};
    }
    QImage grab(const Win& w) const { QCoreApplication::processEvents(); QTest::qWait(60); return w.list->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32); }
    QColor background(bool dark) const { return explorerContentTokens(dark).background; }
    void save(const QImage& img, const QString& name) const {
        if(shots_.isEmpty()) return;
        QDir().mkpath(shots_);
        img.save(shots_ + u'/' + name + u".png"_s);
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        QDir d(fixture_.path());
        QVERIFY(d.mkdir(u"Alfa"_s));
        QVERIFY(d.mkdir(u"Pasta com arquivos"_s));
        QFile(d.filePath(u"Pasta com arquivos/um.txt"_s)).open(QIODevice::WriteOnly);
        for(const char* n : {"notas.txt", "relatorio.pdf", "musica.mp3"}) { QFile f(d.filePath(QString::fromLatin1(n))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        QVERIFY(photo().save(d.filePath(u"foto.png"_s)));
        QVERIFY(QFile::link(u"notas.txt"_s, d.filePath(u"atalho.txt"_s)));
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        QVERIFY2(translator_.load(u"pcmanfm-qt_pt_BR"_s, QStringLiteral(EXPLORER_QM_DIR)), "pt_BR .qm not built");
        QVERIFY(QCoreApplication::installTranslator(&translator_));
    }
    void cleanupTestCase() { QCoreApplication::removeTranslator(&translator_); }

    // One constant, one place: 96 -> 106 px. The nominal edge (what the thumbnails use) stays 96.
    void theLargeIconEdgeIsTheOldOneTimesOnePointOne() {
        QCOMPARE(ExplorerTokens::kLargeIconScale, 1.10);
        QCOMPARE(View::iconEdgeFor(Fm::FolderView::ThumbnailMode, 96), 106);
        QCOMPARE(View::iconEdgeFor(Fm::FolderView::ThumbnailMode, 256), 256);   // Ícones extra grandes
        for(const auto m : {Fm::FolderView::IconMode, Fm::FolderView::CompactMode, Fm::FolderView::DetailedListMode}) QCOMPARE(View::iconEdgeFor(m, 48), 48);
    }

    // The libfm view: icon edge 106 (cell, grid, delegate, plate follow), thumbnail loader 96 (x dpr), the other modes as before.
    void modesGetTheirEdges_data() {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<int>("mode_enum");
        QTest::addColumn<int>("iconEdge");
        QTest::addColumn<int>("thumbEdge");
        QTest::newRow("l") << u"l"_s << int(Fm::FolderView::ThumbnailMode) << 106 << 96;
        QTest::newRow("xl") << u"xl"_s << int(Fm::FolderView::ThumbnailMode) << 256 << 256;
        QTest::newRow("m") << u"m"_s << int(Fm::FolderView::IconMode) << 48 << 48;
        QTest::newRow("s") << u"s"_s << int(Fm::FolderView::CompactMode) << 16 << 16;
        QTest::newRow("list") << u"list"_s << int(Fm::FolderView::CompactMode) << 16 << 16;
        QTest::newRow("details") << u"details"_s << int(Fm::FolderView::DetailedListMode) << 16 << 16;
    }
    void modesGetTheirEdges() {
        QFETCH(QString, mode); QFETCH(int, mode_enum); QFETCH(int, iconEdge); QFETCH(int, thumbEdge);
        auto w = open(false, mode.toLatin1().constData());
        QVERIFY(w.view);
        QCOMPARE(int(w.view->viewMode()), mode_enum);
        QCOMPARE(w.view->iconSize(Fm::FolderView::ViewMode(mode_enum)), QSize(iconEdge, iconEdge));
        QCOMPARE(w.view->childView()->iconSize(), QSize(iconEdge, iconEdge));
        QCOMPARE(w.view->model()->thumbnailSize(), qRound(thumbEdge * dpr()));   // what the thumbnail loader is asked for (device pixels)
        if(w.list) {   // the cell is the libfm cell of that icon edge (nothing else changed in the formula)
            const auto* delegate = dynamic_cast<const Fm::FolderItemDelegate*>(w.list->itemDelegateForColumn(Fm::FolderModel::ColumnFileName));
            QVERIFY(delegate);
            const QFontMetrics fm(w.view->font());
            const QSize margins = delegate->getMargins();
            const QSize cell = w.list->visualRect(w.view->model()->index(0, 0)).size();
            if(mode_enum == Fm::FolderView::IconMode || mode_enum == Fm::FolderView::ThumbnailMode) {
                QCOMPARE(cell.width(), qMax(iconEdge, fm.averageCharWidth() * 13) + 4 + 2 * margins.width());
                QCOMPARE(cell.height(), iconEdge + fm.lineSpacing() * 3 + 4 + 2 * margins.height());
            }
        }
    }

    // THUMBNAILS: same size (the model's DecorationRole image) and same pixels on screen, drawn centred in the (bigger) cell; ICONS: 1.1x.
    void thumbnailsKeepTheirPixelsAndIconsGrow_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void thumbnailsKeepTheirPixelsAndIconsGrow() {
        QFETCH(bool, dark);
        auto w = open(dark, "l");
        QVERIFY(w.list);
        const double r = dpr();
        const QModelIndex photoIdx = indexOf(w, u"foto.png"_s);
        QVERIFY(photoIdx.isValid());
        QImage thumb;
        // the loader's own picture (what the model hands out before ExplorerFolderProxy wraps it for the view)
        QTRY_VERIFY_WITH_TIMEOUT((thumb = w.view->model()->Fm::ProxyFolderModel::data(photoIdx, Qt::DecorationRole).value<QImage>(), !thumb.isNull()), 15000);
        // the loader got the OLD edge: a 256x180 photo scaled to fit 96 (x dpr) device pixels
        QCOMPARE(qMax(thumb.width(), thumb.height()), qRound(96 * r));
        QCOMPARE(thumb.width(), qRound(96 * r));
        QVERIFY2(qAbs(thumb.height() - 96 * r * 180 / 256) <= 1.0, qPrintable(u"thumbnail height %1"_s.arg(thumb.height())));
        QTest::qWait(150);
        save(thumb, u"loader-thumbnail-%1-dpr%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(r));
        const QImage img = grab(w);
        save(img, u"large-%1-dpr%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(r));
        const QRect cell = w.list->visualRect(photoIdx);
        const QSize margins = dynamic_cast<const Fm::FolderItemDelegate*>(w.list->itemDelegateForColumn(0))->getMargins();
        // the icon box of the delegate: 106 px wide, centred in the cell, `margin` below its top
        const QRect box(cell.x() + (cell.width() - 106) / 2, cell.y() + margins.height(), 106, 106);
        // find the thumbnail: every pixel of its device image must be found, unscaled, somewhere inside the 106 box (centred +-1 device px)
        const QRect boxDev = toDevice(box, r);
        const QPoint centred(boxDev.x() + (boxDev.width() - thumb.width()) / 2, boxDev.y() + (boxDev.height() - thumb.height()) / 2);
        bool exact = false;
        QPoint where;
        int bestBad = 1 << 30; QPoint bestAt;
        for(int dy = -3; dy <= 3 && !exact; ++dy) for(int dx = -3; dx <= 3 && !exact; ++dx) {
            const QPoint p = centred + QPoint(dx, dy);
            if(p.x() < 0 || p.y() < 0 || p.x() + thumb.width() > img.width() || p.y() + thumb.height() > img.height()) continue;
            int bad = 0;
            for(int y = 0; y < thumb.height(); ++y) for(int x = 0; x < thumb.width(); ++x)
                bad += thumb.pixelColor(x, y) != img.pixelColor(p.x() + x, p.y() + y);
            if(bad < bestBad) { bestBad = bad; bestAt = p; }
            if(bad == 0) { exact = true; where = p; }
        }
        QVERIFY2(exact, qPrintable(u"the thumbnail on screen is not the loader's picture, pixel for pixel, centred in the icon box: best %1 of %2 pixels differ at %3,%4 (expected near %5,%6), image %7x%8 dpr %9, thumb %10x%11"_s.arg(bestBad).arg(thumb.width() * thumb.height()).arg(bestAt.x()).arg(bestAt.y()).arg(centred.x()).arg(centred.y()).arg(img.width()).arg(img.height()).arg(img.devicePixelRatio()).arg(thumb.width()).arg(thumb.height())));
        // ICON: a file-type glyph is painted at 106, not 96. Reference: the same icon of the model rendered at 96 and at 106 (device pixels)
        const QColor bg = background(dark);
        for(const QString& name : {u"notas.txt"_s, u"Alfa"_s, u"Pasta com arquivos"_s, u"relatorio.pdf"_s}) {
            const QModelIndex idx = indexOf(w, name);
            QVERIFY2(idx.isValid(), qPrintable(name));
            const QIcon icon = idx.data(Qt::DecorationRole).value<QIcon>();
            QVERIFY2(!icon.isNull(), qPrintable(name));
            auto ink = [&](int edge) {
                QImage im(qRound(edge * r), qRound(edge * r), QImage::Format_ARGB32);
                im.fill(Qt::transparent);
                im.setDevicePixelRatio(r);
                QPainter p(&im);
                icon.paint(&p, QRect(0, 0, edge, edge), Qt::AlignCenter, QIcon::Normal);
                p.end();
                int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
                for(int y = 0; y < im.height(); ++y) for(int x = 0; x < im.width(); ++x) if(qAlpha(im.pixel(x, y)) > 40) { x0 = qMin(x0, x); y0 = qMin(y0, y); x1 = qMax(x1, x); y1 = qMax(y1, y); }
                return QRect(QPoint(x0, y0), QPoint(x1, y1));
            };
            const QRect old96 = ink(96), new106 = ink(106);
            const QRect c = w.list->visualRect(idx);
            const QRect boxN(c.x() + (c.width() - 106) / 2, c.y() + margins.height(), 106, 106);
            const QRect painted = inkBox(img, toDevice(boxN, r).adjusted(-2, -2, 2, 2), bg);
            QVERIFY2(painted.isValid(), qPrintable(name));
            const double ratio = double(painted.height()) / old96.height();
            QVERIFY2(qAbs(ratio - 1.10) <= 0.05 + 1.0 / old96.height(), qPrintable(u"%1: painted ink %2 px high vs %3 at 96 (ratio %4, want 1.10)"_s.arg(name).arg(painted.height()).arg(old96.height()).arg(ratio)));
            QVERIFY2(qAbs(painted.height() - new106.height()) <= 2 && qAbs(painted.width() - new106.width()) <= 2, qPrintable(name));
            // at the place the delegate puts the 106 box (centred in the same cell, `margin` below its top): the glyph's own ink offset inside the box is kept
            const QPoint expected = toDevice(boxN, r).topLeft() + new106.topLeft();
            QVERIFY2((painted.topLeft() - expected).manhattanLength() <= 4, qPrintable(u"%1 painted at %2,%3, expected %4,%5"_s.arg(name).arg(painted.x()).arg(painted.y()).arg(expected.x()).arg(expected.y())));
        }
    }

    // Cell and plate: nothing cut, nothing overlapping, the plate surrounds the icon and the label, selection and hover alike.
    void cellAndPlateFitTheBiggerIcon() {
        for(const bool dark : {false, true}) {
            auto w = open(dark, "l");
            QVERIFY(w.list);
            const QSize margins = dynamic_cast<const Fm::FolderItemDelegate*>(w.list->itemDelegateForColumn(0))->getMargins();
            QVERIFY(w.view->model()->rowCount() >= 7);
            for(int row = 0; row + 1 < w.view->model()->rowCount(); ++row) {
                const QRect a = w.list->visualRect(w.view->model()->index(row, 0)), b = w.list->visualRect(w.view->model()->index(row + 1, 0));
                QVERIFY2(!a.intersects(b), "cells overlap");
            }
            for(int row = 0; row < w.view->model()->rowCount(); ++row) {
                const QModelIndex idx = w.view->model()->index(row, 0);
                const QRect cell = w.list->visualRect(idx), plate = explorerCellPlateRect(w.list, idx);
                const QRect iconBox(cell.x() + (cell.width() - 106) / 2, cell.y() + margins.height(), 106, 106);
                QVERIFY2(cell.width() >= 106 + 2 * margins.width() && cell.height() >= 106 + 2 * margins.height(), "icon box does not fit the cell");
                QVERIFY2(cell.contains(iconBox), "icon box outside the cell");
                QVERIFY2(cell.contains(plate), qPrintable(u"plate %1,%2 %3x%4 outside cell %5,%6 %7x%8"_s.arg(plate.x()).arg(plate.y()).arg(plate.width()).arg(plate.height()).arg(cell.x()).arg(cell.y()).arg(cell.width()).arg(cell.height())));
                QVERIFY2(plate.contains(iconBox), "plate does not surround the icon");
                // the label (wrapped, at most 3 lines) lies inside the plate
                const QFontMetrics fm(w.list->font());
                const QString text = idx.data(Qt::DisplayRole).toString();
                const int textW = qMax(10, cell.width() - 2 * margins.width() - 4);
                const int textH = qMin(fm.boundingRect(QRect(0, 0, textW, fm.lineSpacing() * 8), Qt::AlignHCenter | Qt::TextWrapAnywhere, text).height(), fm.lineSpacing() * 3);
                const QRect label(cell.x() + (cell.width() - textW) / 2, iconBox.bottom() + 1, textW, textH);
                QVERIFY2(plate.bottom() + 1 >= label.bottom() && plate.contains(label.topLeft()), qPrintable(u"label of '%1' is not inside its plate"_s.arg(text)));
                QVERIFY2(cell.bottom() >= label.bottom(), qPrintable(u"label of '%1' is cut by the cell"_s.arg(text)));
            }
            // selecting an item paints the plate: the pixel just under the icon (inside the plate, outside the glyph) takes the selection fill
            const QModelIndex idx = indexOf(w, u"notas.txt"_s);
            w.list->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect);
            w.list->setCurrentIndex(idx);
            const QImage img = grab(w);
            const QRect plate = explorerCellPlateRect(w.list, idx);
            const QRect icon(plate.x() + (plate.width() - 106) / 2, plate.y() + margins.height(), 106, 106);
            const double r = dpr();
            const QColor fill = img.pixelColor(qRound((plate.center().x()) * r), qRound((icon.bottom() + 1) * r));   // between icon and label
            QVERIFY2(fill != background(dark), "the selection plate is not painted around the content");
            const QColor outside = img.pixelColor(qRound((plate.left() - 4) * r), qRound(plate.center().y() * r));
            QCOMPARE(outside, background(dark));
            save(img, u"selected-%1-dpr%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(r));
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"large-icons-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    // This test measures the glyphs of the ICON SET (their ink at 96 and 106 px); the icon of the application that opens a type (w47) comes from the
    // desktop's own theme (soft shadows, any size) and has its own test (appicons), so it is switched off here instead of depending on the machine.
#ifdef EXPLORER_TEST_HOOKS   // the shipped (Release) builds have no hooks: there the test runs with the feature on
    PCManFM::ExplorerAppIcons::setEnabledForTests(false);
#endif
    LargeIconsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_largeicons.moc"
