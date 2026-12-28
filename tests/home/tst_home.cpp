// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Início" page (home:///): geometry measured on the Windows 11 UIA tree and frames (.state/p8/w19-ref/home/), colours, contrast in pixels,
// behaviour (mouse, keyboard, menus, privacy), the data store, the recently-used.xbel reader and the integration with the window
// (tab icon, address bar, sidebar, Alt+Home, history). Simulated data only: no host file or volume is read.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include "exploreraddressicon.h"
#include "explorerhomepage.h"
#include "explorerhomesource.h"
#include "explorerhomestore.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include "explorerstyle_nav.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QtTest>
#include <QAction>
#include <QMenu>
#include <QMessageBox>
#include <QTimer>
#include <memory>
#include <QRegularExpression>
#include <QLineEdit>
#include <QScrollBar>
#include <QClipboard>
#include <QMimeData>
#include <QToolButton>
#include <QTabBar>
#include <QTemporaryDir>
#include <cmath>
#include <sys/stat.h>

using namespace PCManFM;
using namespace PCManFM::ExplorerHomeMetrics;

namespace {

class FakeSource : public ExplorerHomeSource {
public:
    using ExplorerHomeSource::ExplorerHomeSource;
    ExplorerHomeSnapshot snap;
    QSet<QString> pins;
    int refreshCalls = 0;
    QList<bool> activeCalls;
    ExplorerHomeSnapshot snapshot() const override { return snap; }
    void refresh() override { ++refreshCalls; Q_EMIT changed(); }
    void setActive(bool a) override { activeCalls << a; }
    bool isPinned(const QString& uri) const override { return pins.contains(uri); }
    void setPinned(const QString& uri, bool p) override { if(p) pins.insert(uri); else pins.remove(uri); Q_EMIT changed(); }
};

ExplorerHomeFolder known(const QString& name, const QString& role) {
    ExplorerHomeFolder f;
    f.uri = QStringLiteral("file:///fx/") + name;
    f.name = name; f.iconRole = role; f.pinned = true; f.known = true; f.subtitle = QStringLiteral("Armazenado localmente");
    return f;
}
ExplorerHomeFolder frequent(const QString& name, const QString& sub) {
    ExplorerHomeFolder f;
    f.uri = QStringLiteral("file:///fx/") + name;
    f.name = name; f.iconRole = QStringLiteral("folder"); f.subtitle = sub;
    return f;
}
ExplorerHomeFile fileRow(int n, const QString& location = QStringLiteral("pedro/w8-fixture/mf")) {
    ExplorerHomeFile f;
    f.name = QStringLiteral("f%1.txt").arg(n, 3, 10, QLatin1Char('0'));
    f.uri = QStringLiteral("file:///fx/mf/") + f.name;
    f.location = location;
    f.mime = QStringLiteral("text/plain");
    f.accessed = QDateTime(QDate(2026, 11, 26), QTime(11, 57), QTimeZone::UTC).addSecs(-n * 60);
    f.size = 100 + n;
    return f;
}

// The Windows reference machine of the frames: 6 known folders + 3 frequent ones, and 20 recent files (29 itens).
ExplorerHomeSnapshot windowsFixture(int rows = 20) {
    ExplorerHomeSnapshot s;
    s.quick << known(QStringLiteral("Área de Trabalho"), QStringLiteral("desktop")) << known(QStringLiteral("Downloads"), QStringLiteral("downloads"))
            << known(QStringLiteral("Documentos"), QStringLiteral("documents")) << known(QStringLiteral("Imagens"), QStringLiteral("pictures"))
            << known(QStringLiteral("Músicas"), QStringLiteral("music")) << known(QStringLiteral("Vídeos"), QStringLiteral("videos"))
            << frequent(QStringLiteral("Capturas de Tela"), QStringLiteral("Imagens")) << frequent(QStringLiteral("mg"), QStringLiteral("pedro/w8-fixture"))
            << frequent(QStringLiteral("Público"), QStringLiteral("Windows (C:)/Usuários"));
    for(int i = 0; i < rows; ++i) s.recent << fileRow(i);
    return s;
}

QColor px(const QImage& img, int x, int y) {   // logical coordinates; the grab is dpr x larger
    const double dpr = img.devicePixelRatio();
    return QColor(img.pixel(int(std::lround((x + 0.5) * dpr - 0.5)), int(std::lround((y + 0.5) * dpr - 0.5))));
}
bool near(const QColor& a, const QColor& b, int tol = 2) {
    return std::abs(a.red() - b.red()) <= tol && std::abs(a.green() - b.green()) <= tol && std::abs(a.blue() - b.blue()) <= tol;
}
double luminance(const QColor& c) {
    auto ch = [](int v) { const double s = v / 255.0; return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4); };
    return 0.2126 * ch(c.red()) + 0.7152 * ch(c.green()) + 0.0722 * ch(c.blue());
}
double contrast(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
// The pixel of `area` (logical) farthest from `bg`: the ink colour of the text drawn there.
QColor inkOf(const QImage& img, const QRect& area, const QColor& bg) {
    const double dpr = img.devicePixelRatio();
    QColor best = bg;
    int bestD = -1;
    for(int y = int(area.top() * dpr); y <= int(area.bottom() * dpr) && y < img.height(); ++y)
        for(int x = int(area.left() * dpr); x <= int(area.right() * dpr) && x < img.width(); ++x) {
            const QColor c(img.pixel(x, y));
            const int d = std::abs(c.red() - bg.red()) + std::abs(c.green() - bg.green()) + std::abs(c.blue() - bg.blue());
            if(d > bestD) { bestD = d; best = c; }
        }
    return best;
}
QRect inkBox(const QImage& img, const QRect& area, const QColor& bg, int threshold = 60) {
    const double dpr = img.devicePixelRatio();
    int x0 = INT_MAX, y0 = INT_MAX, x1 = -1, y1 = -1;
    for(int y = int(area.top() * dpr); y <= int(area.bottom() * dpr) && y < img.height(); ++y)
        for(int x = int(area.left() * dpr); x <= int(area.right() * dpr) && x < img.width(); ++x) {
            const QColor c(img.pixel(x, y));
            if(std::abs(c.red() - bg.red()) + std::abs(c.green() - bg.green()) + std::abs(c.blue() - bg.blue()) > threshold) {
                x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y);
            }
        }
    if(x1 < 0) return QRect();
    return QRect(QPoint(int(std::floor(x0 / dpr)), int(std::floor(y0 / dpr))), QPoint(int(std::floor(x1 / dpr)), int(std::floor(y1 / dpr))));
}
QImage grabOf(ExplorerHomePage& page) { return page.viewport()->grab().toImage(); }

const QColor kDarkBg(25, 25, 25), kLightBg(255, 255, 255);

class HomePageTest : public QObject {
    Q_OBJECT
    FakeSource* source = nullptr;
    ExplorerHomePage* page = nullptr;
    QTemporaryDir dir;
    ExplorerHomeStore* store = nullptr;

    void build(int rows = 20, int width = 1280, int height = 684) {
        source = new FakeSource;
        source->snap = windowsFixture(rows);
        page = new ExplorerHomePage(source);
        source->setParent(page);
        page->setDark(true);
        page->resize(width, height);
        page->show();
        QVERIFY(QTest::qWaitForWindowExposed(page));
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(explorerInstallFonts());   // Selawik, as the application does
        QVERIFY(dir.isValid());
        store = new ExplorerHomeStore(dir.path() + QStringLiteral("/home.conf"), this);
        ExplorerHomeStore::setInstance(store);
    }
    void cleanupTestCase() { ExplorerHomeStore::setInstance(nullptr); }
    void init() { store->clearHistory(); store->setShowRecent(true); store->setShowFrequent(true); build(); }
    void cleanup() { delete page; page = nullptr; source = nullptr; }

    // ---- geometry: UIA rectangles of .state/p8/w19-ref/home/a0.uia.txt (viewport origin = (168,136)) -------------------
    void geometryIsTheMeasuredOne() {
        QVERIFY2(page->viewport()->width() >= 1250, "the geometry is the one of a 1264 px wide viewport");
        QCOMPARE(page->columns(), 4);
        // header "Acesso rápido": check box 182,142 36x36 -> (14,6)
        QCOMPARE(page->quickChevronRect(), QRect(14, 6, 36, 36));
        // tiles: 270x64 at x179+284*c, y181+60*r (the UIA rectangles), plate inset 3 (264x58, frame 12)
        const int xs[4] = {11, 295, 579, 863};
        for(int i = 0; i < 9; ++i) {
            QCOMPARE(page->tileHitRect(i), QRect(xs[i % 4], 45 + 60 * (i / 4), 270, 64));
            QCOMPARE(page->tilePlateRect(i).size(), QSize(264, 58));
        }
        // the pill group is at y370 (abs) = 234, the pills at +9, 31 high; x226/338/450 (abs) = 58/170/282; widths 104/104/141
        QCOMPARE(page->pillRect(ExplorerHomePage::Pill::Recent), QRect(58, 243, 104, 31));
        QCOMPARE(page->pillRect(ExplorerHomePage::Pill::Favorites), QRect(170, 243, 104, 31));
        QCOMPARE(page->pillRect(ExplorerHomePage::Pill::Shared), QRect(282, 243, 141, 31));
        QCOMPARE(page->listChevronRect(), QRect(14, 240, 36, 36));
        // column header y432 (abs) h26; rows at y475, pitch 44, 46 high; plate inset 3 (x182..1417 in the frame)
        QCOMPARE(page->columnHeaderRect().y(), 296);
        QCOMPARE(page->rowHitRect(0).y(), 339);
        QCOMPARE(page->rowHitRect(0).height(), 46);
        QCOMPARE(page->rowHitRect(1).y() - page->rowHitRect(0).y(), 44);
        QCOMPARE(page->rowHitRect(0).x(), 11);
        QCOMPARE(page->rowPlateRect(0).x(), 14);
        QCOMPARE(page->dateColumnX(), 612);
        QCOMPARE(page->statusText(), QStringLiteral("29 itens"));
    }

    void collapsingAcessoRapidoMovesThePillsUp() {
        // frame 05: the pills go from y379 to y197 (item) when the tiles are hidden
        page->setQuickCollapsed(true);
        QCOMPARE(page->pillRect(ExplorerHomePage::Pill::Recent).y(), 60);   // 196 - 136
        QCOMPARE(page->rowHitRect(0).y(), 51 + 105);
        QCOMPARE(page->statusText(), QStringLiteral("29 itens"));
        page->setQuickCollapsed(false);
        QCOMPARE(page->pillRect(ExplorerHomePage::Pill::Recent).y(), 243);
    }

    void fewerColumnsOnANarrowViewAndNoHorizontalScroll() {
        for(int w : {1280, 900, 700, 520, 340}) {
            page->resize(w, 600);
            QTest::qWait(10);
            QVERIFY2(!page->horizontalScrollBar()->isVisible(), qPrintable(QString::number(w)));
            const int cols = page->columns();
            QCOMPARE(cols, std::max(1, (page->viewport()->width() - 37 + 14) / kTilePitchX));
            for(int i = 0; i < page->tileCount(); ++i)
                QVERIFY2(page->tileHitRect(i).right() <= page->viewport()->width() + 20, qPrintable(QStringLiteral("tile %1 at %2").arg(i).arg(w)));
            // nothing is drawn past the right edge: the strip beyond the row plates (last 4 px) stays the page background
            const QImage img = grabOf(*page);
            const int vw = page->viewport()->width();
            for(int y = 0; y < page->viewport()->height(); y += 7)
                QVERIFY2(near(px(img, vw - 3, y), kDarkBg), qPrintable(QStringLiteral("w=%1 y=%2").arg(w).arg(y)));
        }
    }

    // ---- pixels: dark and light frames -------------------------------------------------------------------------------------
    void darkPixelsMatchTheFrames() {
        page->setDark(true);
        page->setCurrentKey(ExplorerHomePage::tileKey(page->tileUris().at(1)));   // Downloads, selected (frame 13)
        const QImage img = grabOf(*page);
        QVERIFY(near(px(img, 700, 20), kDarkBg, 0));
        const QRect r0 = page->pillRect(ExplorerHomePage::Pill::Recent), r1 = page->pillRect(ExplorerHomePage::Pill::Favorites);
        QVERIFY2(near(px(img, r0.right() - 6, r0.center().y()), QColor(76, 194, 255), 0), "selected pill = accent (76,194,255)");
        QVERIFY2(near(px(img, r1.right() - 6, r1.center().y()), QColor(39, 39, 39), 0), "pill = (39,39,39)");
        const QRect plate = page->tilePlateRect(1);   // frame 13: 2 px accent border, fill (39,39,39)
        QVERIFY2(near(px(img, plate.left(), plate.center().y()), QColor(76, 194, 255), 3), "border column 1");
        QVERIFY2(near(px(img, plate.left() + 1, plate.center().y()), QColor(76, 194, 255), 3), "border column 2");
        QVERIFY2(near(px(img, plate.left() + 6, plate.center().y()), QColor(39, 39, 39), 1), "fill (39,39,39)");
        QVERIFY2(near(px(img, plate.center().x(), plate.top()), QColor(76, 194, 255), 3), "top border");
        // the text colours of the frames: name 255, subtitle 203
        const QRect t0 = page->tileHitRect(0);
        const QColor name = inkOf(img, QRect(t0.x() + kTileTextX, t0.y() + 8, 80, 14), kDarkBg), sub = inkOf(img, QRect(t0.x() + kTileTextX, t0.y() + 24, 80, 14), kDarkBg);
        QVERIFY2(near(name, QColor(255, 255, 255), 24), qPrintable(name.name()));
        QVERIFY2(near(sub, QColor(203, 203, 203), 24), qPrintable(sub.name()));
    }

    void lightPixelsMatchTheFrames() {
        page->setDark(false);
        const QImage img = grabOf(*page);
        QVERIFY(near(px(img, 700, 20), kLightBg, 0));
        const QRect r0 = page->pillRect(ExplorerHomePage::Pill::Recent), r1 = page->pillRect(ExplorerHomePage::Pill::Favorites);
        QVERIFY2(near(px(img, r0.right() - 6, r0.center().y()), QColor(0, 103, 192), 0), "selected pill (0,103,192)");
        QVERIFY2(near(px(img, r1.right() - 6, r1.center().y()), QColor(246, 246, 246), 0), "pill (246,246,246)");
        const QRect t0 = page->tileHitRect(0);
        const QColor name = inkOf(img, QRect(t0.x() + kTileTextX, t0.y() + 8, 80, 14), kLightBg), sub = inkOf(img, QRect(t0.x() + kTileTextX, t0.y() + 24, 80, 14), kLightBg);
        QVERIFY2(near(name, QColor(27, 27, 27), 30), qPrintable(name.name()));
        QVERIFY2(near(sub, QColor(97, 97, 97), 30), qPrintable(sub.name()));
    }

    void hoverAndSelectionPlates() {
        page->setDark(true);
        const QRect plate = page->tilePlateRect(2);
        QTest::mouseMove(page->viewport(), plate.center());
        QTRY_COMPARE(page->hit(plate.center()), ExplorerHomePage::HitKind::Tile);
        QImage img = grabOf(*page);
        QVERIFY2(near(px(img, plate.left() + 6, plate.center().y()), QColor(39, 39, 39), 1), "hover fill (39,39,39)");   // RESUMO: tile hover = fill #272727 + 2 px border #343434
        QVERIFY2(near(px(img, plate.left(), plate.center().y()), QColor(52, 52, 52), 2), "hover border (52,52,52)");
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, plate.center());
        QCOMPARE(page->selectedCount(), 1);
        img = grabOf(*page);   // frame 12: selected + hover = fill (34,34,34), border (71,178,233)
        QVERIFY2(near(px(img, plate.left() + 6, plate.center().y()), QColor(34, 34, 34), 1), "selected + hover fill");
        QVERIFY2(near(px(img, plate.left(), plate.center().y()), QColor(71, 178, 233), 3), "selected + hover border");
        // a row: the plate is the whole row minus the inset (frame 30: x182..1417)
        const QRect row = page->rowPlateRect(1);
        QTest::mouseMove(page->viewport(), row.center() + QPoint(300, 0));
        QCOMPARE(page->hit(row.center() + QPoint(300, 0)), ExplorerHomePage::HitKind::Row);
        QTRY_COMPARE(page->hoveredKey(), ExplorerHomePage::rowKey(page->rowUris().at(1)));
        img = grabOf(*page);
        QVERIFY2(near(px(img, row.left() + 4, row.center().y()), QColor(39, 39, 39), 1), qPrintable(px(img, row.left() + 4, row.center().y()).name()));
        QVERIFY2(near(px(img, row.right() - 4, row.center().y()), QColor(39, 39, 39), 1), qPrintable(px(img, row.right() - 4, row.center().y()).name()));
        QVERIFY(near(px(img, row.right() + 2, row.center().y()), kDarkBg, 0));
    }

    // ---- contrast >= 4.5 : 1 measured in pixels, light and dark ---------------------------------------------------------------
    void textContrastIsAtLeast4_5InBothThemes() {
        for(bool dark : {true, false}) {
            page->setDark(dark);
            const QColor bg = dark ? kDarkBg : kLightBg;
            page->setCurrentKey(ExplorerHomePage::rowKey(page->rowUris().at(2)));   // a selected row: its text sits on the plate
            const QImage img = grabOf(*page);
            const QRect t0 = page->tileHitRect(0), rr = page->rowHitRect(0);
            struct Probe { const char* what; QRect area; QColor bgc; };
            const QColor pillSel = dark ? QColor(76, 194, 255) : QColor(0, 103, 192);
            const QRect p0 = page->pillRect(ExplorerHomePage::Pill::Recent), p1 = page->pillRect(ExplorerHomePage::Pill::Favorites);
            const Probe probes[] = {
                {"header", QRect(58, 12, 100, 22), bg},
                {"tile name", QRect(t0.x() + kTileTextX, t0.y() + 8, 80, 15), bg},
                {"tile subtitle", QRect(t0.x() + kTileTextX, t0.y() + 24, 100, 15), bg},
                {"row name", QRect(kColNameX, rr.y() + 7, 60, 15), bg},
                {"row location", QRect(kColNameX, rr.y() + 23, 100, 15), bg},
                {"date", QRect(page->dateColumnX(), rr.y() + 15, 100, 15), bg},
                {"column header", QRect(kColNameHeaderX, page->columnHeaderRect().y() + 4, 36, 17), bg},
                {"pill", QRect(p1.x() + kPillTextX, p1.y() + 6, 60, 18), dark ? QColor(39, 39, 39) : QColor(246, 246, 246)},
                {"pill selected", QRect(p0.x() + kPillTextX, p0.y() + 6, 55, 18), pillSel},
            };
            for(const Probe& pr : probes) {
                const QColor ink = inkOf(img, pr.area, pr.bgc);
                QVERIFY2(contrast(ink, pr.bgc) >= 4.5, qPrintable(QStringLiteral("%1 %2: ink %3 on %4 = %5").arg(dark ? QStringLiteral("dark") : QStringLiteral("light"), QLatin1String(pr.what), ink.name(), pr.bgc.name()).arg(contrast(ink, pr.bgc))));
            }
        }
    }
    void emptyStateTextContrast() {
        for(bool dark : {true, false}) {
            page->setDark(dark);
            page->setPill(ExplorerHomePage::Pill::Favorites);
            QVERIFY(page->showsEmptyState());
            const QImage img = grabOf(*page);
            const QColor bg = dark ? kDarkBg : kLightBg;
            const QRect area(page->viewport()->width() / 2 - 200, 234 + kEmptyTitleDY - 2, 400, 80);
            QVERIFY(!inkBox(img, area, bg).isEmpty());
            QVERIFY(contrast(inkOf(img, area, bg), bg) >= 4.5);
        }
    }

    // ---- texts ------------------------------------------------------------------------------------------------------------------
    void emptyStatesUseTheMeasuredWording() {
        page->setPill(ExplorerHomePage::Pill::Favorites);   // frame 02
        QCOMPARE(page->emptyTitle(), QStringLiteral("Seus favoritos aparecerão aqui."));
        QCOMPARE(page->emptyBody(), QStringLiteral("Selecione um arquivo e selecione Adicionar aos Favoritos para acessar aqui."));
        page->setPill(ExplorerHomePage::Pill::Shared);      // frame 03
        QCOMPARE(page->emptyTitle(), QStringLiteral("Ainda não há arquivos compartilhados"));
        QCOMPARE(page->emptyBody(), QStringLiteral("Quando um arquivo for compartilhado com sua conta, você poderá acessar rapidamente aqui."));
        QVERIFY(page->showsEmptyState());
        // the empty states have no column header: the illustration starts where the header would be (frames 02, 03)
        page->setPill(ExplorerHomePage::Pill::Recent);
        QVERIFY(!page->showsEmptyState());
    }
    void tooltipsAreThePathAndThePinnedWord() {
        QCOMPARE(page->tileToolTip(1), QStringLiteral("Fixo\nCaminho: Armazenado localmente"));   // frame 20
        QCOMPARE(page->tileToolTip(6), QStringLiteral("Caminho: Imagens"));                       // frame 22
        QCOMPARE(page->rowToolTip(0), QStringLiteral("Caminho: pedro/w8-fixture/mf"));            // frame 30
    }
    void rowsShowNameLocationAndDate() {
        QCOMPARE(page->rowName(0), QStringLiteral("f000.txt"));
        QCOMPARE(page->rowLocation(0), QStringLiteral("pedro/w8-fixture/mf"));
        const QImage img = grabOf(*page);
        const QRect rr = page->rowHitRect(0);
        // the date column starts at x780 (abs) = 612 and the column header sits on the same x
        const QRect dateInk = inkBox(img, QRect(page->dateColumnX() - 4, rr.y() + 12, 200, 20), kDarkBg);
        QVERIFY(!dateInk.isEmpty());
        QVERIFY2(std::abs(dateInk.left() - page->dateColumnX()) <= 2, qPrintable(QString::number(dateInk.left())));
        const QRect nameInk = inkBox(img, QRect(kColNameX - 4, rr.y() + 4, 200, 17), kDarkBg);
        QVERIFY2(std::abs(nameInk.left() - kColNameX) <= 2, qPrintable(QString::number(nameInk.left())));
    }

    // ---- behaviour: mouse -----------------------------------------------------------------------------------------------------
    void headerChevronsCollapseTheSections() {
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->quickChevronRect().center());
        QVERIFY(page->quickCollapsed());
        QVERIFY(page->hit(page->tileHitRect(0).center()) != ExplorerHomePage::HitKind::Tile);   // the tiles are gone (the pills moved up)
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->quickChevronRect().center());
        QVERIFY(!page->quickCollapsed());
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->listChevronRect().center());
        QVERIFY(page->listCollapsed());
        QVERIFY(page->contentHeight() < 400);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->listChevronRect().center());
        QVERIFY(!page->listCollapsed());
    }
    void pillsSwitchTheList() {
        source->snap.favorites << fileRow(900) << fileRow(901);
        source->refresh();
        QCOMPARE(page->rowCount(), 20);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->pillRect(ExplorerHomePage::Pill::Favorites).center());
        QCOMPARE(int(page->pill()), int(ExplorerHomePage::Pill::Favorites));
        QCOMPARE(page->rowCount(), 2);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->pillRect(ExplorerHomePage::Pill::Shared).center());
        QCOMPARE(page->rowCount(), 0);
        QCOMPARE(page->statusText(), QStringLiteral("9 itens"));
    }
    void clickSelectsAndDoubleClickOpens() {
        QSignalSpy folders(page, &ExplorerHomePage::openFolderRequested), files(page, &ExplorerHomePage::openFileRequested);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->tilePlateRect(0).center());
        QCOMPARE(page->selectedCount(), 1);
        QCOMPARE(page->selectionStatusText(), QStringLiteral("1 item selecionado"));
        QCOMPARE(folders.count(), 0);                       // a single click only selects
        QTest::mouseDClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->tilePlateRect(0).center());
        QCOMPARE(folders.count(), 1);
        QCOMPARE(folders.at(0).at(0).toString(), QStringLiteral("file:///fx/Área de Trabalho"));
        QCOMPARE(folders.at(0).at(1).toInt(), 0);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->rowPlateRect(3).center() + QPoint(200, 0));
        QCOMPARE(page->selectionStatusText(), QStringLiteral("1 item selecionado  103 bytes"));   // frame 30: the size of a selected file
        QTest::mouseDClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->rowPlateRect(3).center() + QPoint(200, 0));
        QCOMPARE(files.count(), 1);
        QCOMPARE(files.at(0).at(0).toString(), QStringLiteral("file:///fx/mf/f003.txt"));
        QTest::mouseClick(page->viewport(), Qt::MiddleButton, Qt::NoModifier, page->tilePlateRect(1).center());
        QCOMPARE(folders.count(), 2);
        QCOMPARE(folders.at(1).at(1).toInt(), 1);           // a middle click opens in a new tab
    }
    void ctrlAndShiftExtendTheSelection() {
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->rowPlateRect(1).center());
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::ControlModifier, page->rowPlateRect(3).center());
        QCOMPARE(page->selectedCount(), 2);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::ShiftModifier, page->rowPlateRect(6).center());
        QCOMPARE(page->selectedCount(), 4);                 // Shift extends from the anchor (the last Ctrl-clicked row 3): rows 3..6
        const QRect empty(700, page->tileHitRect(8).bottom() + 1, 10, 4);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, empty.center());
        QCOMPARE(page->selectedCount(), 0);
    }
    void rowButtonsOpenTheLocationAndTheMenu() {
        QSignalSpy loc(page, &ExplorerHomePage::openLocationRequested);
        QStringList seen;
        page->setMenuExecutor([&](QMenu* m, const QPoint&) { for(QAction* a : m->actions()) seen << a->text(); m->deleteLater(); });
        QTest::mouseMove(page->viewport(), page->rowPlateRect(2).center());
        QTRY_COMPARE(page->hit(page->rowPlateRect(2).center()), ExplorerHomePage::HitKind::Row);
        QCOMPARE(page->hit(page->rowLocationButtonRect(2).center()), ExplorerHomePage::HitKind::RowLocationButton);
        QCOMPARE(page->hit(page->rowMoreButtonRect(2).center()), ExplorerHomePage::HitKind::RowMoreButton);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->rowLocationButtonRect(2).center());
        QCOMPARE(loc.count(), 1);
        QCOMPARE(loc.at(0).at(0).toString(), QStringLiteral("file:///fx/mf/f002.txt"));
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->rowMoreButtonRect(2).center());
        QVERIFY(seen.contains(QStringLiteral("&Abrir")));
        // the buttons only exist on the hovered/selected row
        QCOMPARE(page->hit(page->rowLocationButtonRect(5).center()), ExplorerHomePage::HitKind::RowLocationButton);   // geometry is fixed; painting shows them on hover
    }

    // ---- behaviour: menus (frames 20, 22, 23, 24) ------------------------------------------------------------------------------------
    QStringList menuTexts(const QString& key) {
        QScopedPointer<QMenu> m(page->buildContextMenu(key));
        QStringList t;
        if(m) for(QAction* a : m->actions()) t << (a->isSeparator() ? QStringLiteral("-") : a->text().remove(QLatin1Char('&')));
        return t;
    }
    void knownFolderMenuUnpinsOnThePage() {   // frame 20 minus what this app cannot do (Defender, Give access to, previous versions, Start, Send to, Terminal)
        const QString key = ExplorerHomePage::tileKey(page->tileUris().at(1));
        const QStringList t = menuTexts(key);
        QCOMPARE(t.first(), QStringLiteral("Abrir"));
        QVERIFY(t.contains(QStringLiteral("Abrir em nova guia")));
        QVERIFY(t.contains(QStringLiteral("Abrir em nova janela")));
        QVERIFY(t.contains(QStringLiteral("Desafixar do Acesso rápido")));    // pinned tile
        QVERIFY(!t.contains(QStringLiteral("Remover do Acesso rápido")));      // that one is for the frequent ones
        QVERIFY(t.contains(QStringLiteral("Copiar como caminho")));
        for(const char* gone : {"Recortar", "Excluir", "Renomear"}) QVERIFY2(!t.contains(QString::fromUtf8(gone)), gone);   // measured: a tile is a reference
        QScopedPointer<QMenu> m(page->buildContextMenu(key));
        m->popup(QPoint(20, 20)); QCoreApplication::processEvents();           // the icon row joins the menu when it is shown
        QVERIFY(m->findChild<QToolButton*>(QStringLiteral("menuCopy")));       // Windows 11 look: Copy is in the icon row ...
        QVERIFY(m->findChild<QToolButton*>(QStringLiteral("menuRename")));     // ... and, for a library, ExplorerQt's Rename of the shown name
        QCOMPARE(m->findChildren<QToolButton*>(QRegularExpression(QStringLiteral("^menu"))).size(), 2);
        QScopedPointer<QMenu> classic(page->buildContextMenu(key, true, false));
        QVERIFY(classic->actions().first()->font().bold());                    // the default action is bold in the classic menu only
        QVERIFY(!m->actions().first()->font().bold());
        { QStringList c; for(QAction* a : classic->actions()) c << a->text().remove(QLatin1Char('&')); QVERIFY(c.contains(QStringLiteral("Copiar")) && c.contains(QStringLiteral("Criar atalho"))); }
        for(QAction* a : m->actions()) if(a->objectName() == QLatin1String("explorerHomeUnpin")) a->trigger();
        QVERIFY(store->isKnownUnpinned(page->tileUris().at(1)));               // Downloads leaves the page's tiles (the source honours it)
        // a known folder visited often comes back as a frequent tile: its menu pins it again
        ExplorerHomeFolder f = frequent(QStringLiteral("Downloads"), QStringLiteral("pedro"));
        f.uri = page->tileUris().at(1);
        source->snap.quick << f;
        source->refresh();
        const QStringList back = menuTexts(ExplorerHomePage::tileKey(f.uri));
        QVERIFY(back.contains(QStringLiteral("Fixar no Acesso rápido")));
        { QScopedPointer<QMenu> m2(page->buildContextMenu(ExplorerHomePage::tileKey(f.uri))); for(QAction* a : m2->actions()) if(a->objectName() == QLatin1String("explorerHomePin")) a->trigger(); }
        QVERIFY(!store->isKnownUnpinned(f.uri));
    }
    void theBackgroundMenuHasExibirAtualizarAndAGreyColar() {   // frame 46
        QScopedPointer<QMenu> m(page->buildContextMenu(QString(), true, false));   // (the Windows 11 one: tst_menumatrix)
        QStringList t;
        for(QAction* a : m->actions()) t << (a->isSeparator() ? QStringLiteral("-") : a->text().remove(QLatin1Char('&')));
        QCOMPARE(t, (QStringList{QStringLiteral("Exibir"), QStringLiteral("Classificar por"), QStringLiteral("Agrupar por"), QStringLiteral("Atualizar"), QStringLiteral("-"), QStringLiteral("Colar")}));
        QVERIFY(!m->actions().at(1)->isEnabled() && !m->actions().at(2)->isEnabled());   // Sort by / Group by are grey on Home
        QVERIFY(!m->actions().last()->isEnabled());
        const int before = source->refreshCalls;
        for(QAction* a : m->actions()) if(a->objectName() == QLatin1String("explorerHomeRefresh")) a->trigger();
        QCOMPARE(source->refreshCalls, before + 1);
    }
    void recentsOffShowsThePermissionStateWithTheLink() {   // frames 70-72: both privacy boxes cleared
        store->setShowRecent(false);
        source->snap.recent.clear();
        source->refresh();
        QVERIFY(page->showsEmptyState());
        QCOMPARE(page->emptyTitle(), QStringLiteral("Não é possível mostrar a atividade recente"));
        QCOMPARE(page->emptyBody(), QStringLiteral("O gerenciador de arquivos precisa de permissão para mostrar seus arquivos usados recentemente aqui."));
        QCOMPARE(page->emptyLinkText(), QStringLiteral("Abrir configurações de privacidade em Opções de Pasta"));
        QVERIFY(page->emptyBodyLines().size() >= 2);
        const QRect link = page->emptyLinkRect();
        QVERIFY(!link.isEmpty());
        QVERIFY2(std::abs(link.center().x() - page->viewport()->width() / 2) <= 2, "the link is centred");
        QCOMPARE(link.top(), 234 + kEmptyBodyDY + int(page->emptyBodyLines().size()) * kEmptyLine + kEmptyLinkGap);
        const QImage img = grabOf(*page);
        QVERIFY2(near(inkOf(img, link, kDarkBg), QColor(0x99, 0xEB, 0xFF), 40), "link colour #99EBFF");
        QSignalSpy spy(page, &ExplorerHomePage::privacySettingsRequested);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, link.center());
        QCOMPARE(spy.count(), 1);
        store->setShowRecent(true);
        QVERIFY(page->emptyLinkText().isEmpty());                          // on again: the plain empty state, no link
        QCOMPARE(page->emptyTitle(), QStringLiteral("Seus arquivos recentes aparecerão aqui."));
    }
    void frequentFolderMenuPinsAndRemoves() {   // frame 22
        const QString key = ExplorerHomePage::tileKey(page->tileUris().at(6));
        QStringList t = menuTexts(key);
        QVERIFY(t.contains(QStringLiteral("Fixar no Acesso rápido")));
        QVERIFY(t.contains(QStringLiteral("Remover do Acesso rápido")));
        QVERIFY(!t.contains(QStringLiteral("Desafixar do Acesso rápido")));
        { QScopedPointer<QMenu> m(page->buildContextMenu(key)); for(QAction* a : m->actions()) if(a->objectName() == QLatin1String("explorerHomePin")) a->trigger(); }
        QVERIFY(source->pins.contains(page->tileUris().at(6)));
        t = menuTexts(key);
        QVERIFY(t.contains(QStringLiteral("Desafixar do Acesso rápido")));
        { QScopedPointer<QMenu> m(page->buildContextMenu(key)); for(QAction* a : m->actions()) if(a->objectName() == QLatin1String("explorerHomeUnpin")) a->trigger(); }
        QVERIFY(source->pins.isEmpty());
    }
    void recentRowMenuAddsToFavoritesAndRemovesFromTheList() {   // frame 23
        const QString key = ExplorerHomePage::rowKey(page->rowUris().at(0));
        const QStringList t = menuTexts(key);
        QCOMPARE(t.first(), QStringLiteral("Abrir"));
        QVERIFY(t.contains(QStringLiteral("Adicionar aos Favoritos")));
        QVERIFY(t.contains(QStringLiteral("Remover da lista")));
        QVERIFY(t.contains(QStringLiteral("Copiar como caminho")));
        QVERIFY(t.contains(QStringLiteral("Abrir local do arquivo")));
        { QScopedPointer<QMenu> m(page->buildContextMenu(key)); for(QAction* a : m->actions()) if(a->objectName() == QLatin1String("explorerHomeFavorite")) a->trigger(); }
        QVERIFY(store->isFavorite(page->rowUris().at(0)));
        QVERIFY(menuTexts(key).contains(QStringLiteral("Remover dos Favoritos")));
        { QScopedPointer<QMenu> m(page->buildContextMenu(key)); for(QAction* a : m->actions()) if(a->objectName() == QLatin1String("explorerHomeRemove")) a->trigger(); }
        QVERIFY(store->isRecentHidden(page->rowUris().at(0), QDateTime()));   // "Remover da lista": the file itself is not touched
        store->removeFavorite(page->rowUris().at(0));
    }
    // Open / Copy / Terminal rows of the file menu work on the page's items: Open goes through the page (once: libfm's own handler is out), in both looks
    void theRowsOfTheMenuDoTheirWorkOnce() {
        const QString uri = page->rowUris().at(0);
        for(const bool classic : {false, true}) {
            QScopedPointer<QMenu> m(page->buildContextMenu(ExplorerHomePage::rowKey(uri), classic, false));
            QSignalSpy open(page, &ExplorerHomePage::openFileRequested), where(page, &ExplorerHomePage::openLocationRequested);
            const auto act = [&](const char* name) { for(QAction* a : m->actions()) if(a->objectName() == QLatin1String(name)) { a->trigger(); return true; } return false; };
            QVERIFY(act("explorerHomeOpen"));
            QCOMPARE(open.count(), 1);
            QCOMPARE(open.at(0).at(0).toString(), uri);
            QVERIFY(act("explorerHomeOpenLocation"));
            QCOMPARE(where.count(), 1);
            QApplication::clipboard()->clear();
            if(classic) QVERIFY(act("explorerHomeCopy"));
            else { m->popup(QPoint(20, 20)); QCoreApplication::processEvents(); m->findChild<QToolButton*>(QStringLiteral("menuCopy"))->click(); QCoreApplication::processEvents(); }
            QVERIFY(QApplication::clipboard()->mimeData()->hasUrls());
            QCOMPARE(QApplication::clipboard()->mimeData()->urls(), QList<QUrl>{QUrl(uri)});
        }
        // two files: Open opens both, Remove from list takes both off, there is no single location
        const QStringList two = page->rowUris().mid(0, 2);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->rowPlateRect(0).center());
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::ControlModifier, page->rowPlateRect(1).center());
        QCOMPARE(page->selectedCount(), 2);
        QScopedPointer<QMenu> m(page->buildContextMenu(ExplorerHomePage::rowKey(two.at(1)), true, false));
        QSignalSpy open(page, &ExplorerHomePage::openFileRequested);
        QAction* remove = nullptr;
        for(QAction* a : m->actions()) {
            if(a->objectName() == QLatin1String("explorerHomeOpen")) a->trigger();
            if(a->objectName() == QLatin1String("explorerHomeRemove")) remove = a;
            QVERIFY(a->objectName() != QLatin1String("explorerHomeOpenLocation"));
        }
        QCOMPARE(open.count(), 2);
        QVERIFY(remove);
        remove->trigger();
        for(const QString& u : two) QVERIFY(store->isRecentHidden(u, QDateTime()));
    }
    void rightClickOpensTheMenuOfTheItemUnderThePointer() {
        QStringList seen;
        page->setMenuExecutor([&](QMenu* m, const QPoint&) { for(QAction* a : m->actions()) seen << a->text(); m->deleteLater(); });
        const QPoint p = page->tilePlateRect(0).center();
        QContextMenuEvent ev(QContextMenuEvent::Mouse, p, page->viewport()->mapToGlobal(p));
        QApplication::sendEvent(page->viewport(), &ev);
        QVERIFY(seen.contains(QStringLiteral("&Abrir")));
        QCOMPARE(page->selectedCount(), 1);
        seen.clear();
        const QPoint bg(700, page->tileHitRect(8).bottom() + 2);
        QContextMenuEvent ev2(QContextMenuEvent::Mouse, bg, page->viewport()->mapToGlobal(bg));
        QApplication::sendEvent(page->viewport(), &ev2);
        QVERIFY(seen.contains(QStringLiteral("E&xibir")));  // the background menu (frame 46)
    }

    // ---- behaviour: keyboard -----------------------------------------------------------------------------------------------------
    void keysMoveThroughTilesAndRows() {
        page->setFocus();
        QTest::keyClick(page, Qt::Key_Down);               // nothing current: the first item
        QCOMPARE(page->currentKey(), ExplorerHomePage::tileKey(page->tileUris().at(0)));
        QTest::keyClick(page, Qt::Key_Right);
        QCOMPARE(page->currentKey(), ExplorerHomePage::tileKey(page->tileUris().at(1)));
        QTest::keyClick(page, Qt::Key_Down);               // one tile row down = +columns
        QCOMPARE(page->currentKey(), ExplorerHomePage::tileKey(page->tileUris().at(5)));
        QTest::keyClick(page, Qt::Key_Down);               // 5 + 4 = 9 > last tile (8): into the list
        QCOMPARE(page->currentKey(), ExplorerHomePage::rowKey(page->rowUris().at(0)));
        QTest::keyClick(page, Qt::Key_Down);
        QCOMPARE(page->currentKey(), ExplorerHomePage::rowKey(page->rowUris().at(1)));
        QTest::keyClick(page, Qt::Key_Up);
        QTest::keyClick(page, Qt::Key_Up);                 // back to the last tile row
        QVERIFY(page->currentKey().startsWith(QLatin1String("q:")));
        QTest::keyClick(page, Qt::Key_End);
        QCOMPARE(page->currentKey(), ExplorerHomePage::rowKey(page->rowUris().last()));
        QTest::keyClick(page, Qt::Key_Home);
        QCOMPARE(page->currentKey(), ExplorerHomePage::tileKey(page->tileUris().first()));
        QTest::keyClick(page, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(page->selectedCount(), 29);
        QCOMPARE(page->selectionStatusText(), QStringLiteral("29 itens selecionados"));
    }
    void enterOpensAndDeleteRemovesFromTheList() {
        QSignalSpy folders(page, &ExplorerHomePage::openFolderRequested), files(page, &ExplorerHomePage::openFileRequested);
        page->setFocus();
        page->setCurrentKey(ExplorerHomePage::tileKey(page->tileUris().at(3)));
        QTest::keyClick(page, Qt::Key_Return);
        QCOMPARE(folders.count(), 1);
        QCOMPARE(folders.at(0).at(0).toString(), QStringLiteral("file:///fx/Imagens"));
        QTest::keyClick(page, Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(folders.at(1).at(1).toInt(), 1);          // Ctrl+Enter: new tab
        const QString uri = page->rowUris().at(4);
        page->setCurrentKey(ExplorerHomePage::rowKey(uri));
        QTest::keyClick(page, Qt::Key_Return);
        QCOMPARE(files.count(), 1);
        QTest::keyClick(page, Qt::Key_Delete);             // Delete = "Remover da lista"; the file stays
        QVERIFY(store->isRecentHidden(uri, QDateTime()));
        store->clearHistory();
    }
    // More than 20 items at once: the question of the folders ("Muitos arquivos"), before anything opens; the menu row and Enter ask the same one.
    void openingManyItemsAsksFirst() {
        QSignalSpy folders(page, &ExplorerHomePage::openFolderRequested), files(page, &ExplorerHomePage::openFileRequested);
        const auto opened = [&] { return int(folders.count() + files.count()); };
        QMessageBox::StandardButton answer = QMessageBox::No;
        int asked = 0;
        QString text;
        QTimer poll;
        connect(&poll, &QTimer::timeout, this, [&] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if(!box) return;
            ++asked; text = box->text();
            QTest::mouseClick(box->button(answer), Qt::LeftButton);
        });
        poll.start(15);
        const auto menuOpen = [&] {
            std::unique_ptr<QMenu> menu(page->buildContextMenu(ExplorerHomePage::rowKey(page->rowUris().first()), true, false));
            for(QAction* a : menu->actions()) if(a->objectName() == QLatin1String("explorerHomeOpen")) a->trigger();
        };
        page->setFocus();
        QTest::keyClick(page, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(page->selectedCount(), 29);
        QTest::keyClick(page, Qt::Key_Return);
        QCOMPARE(asked, 1); QCOMPARE(opened(), 0);
        QVERIFY2(text.contains(QStringLiteral("29")), qPrintable(text));
        menuOpen();                                        // the 20 recent files: at the limit, no question (as in a folder)
        QCOMPARE(asked, 1); QCOMPARE(int(files.count()), 20); QCOMPARE(int(folders.count()), 0);
        files.clear();
        answer = QMessageBox::Yes;
        QTest::keyClick(page, Qt::Key_Return);
        QCOMPARE(asked, 2); QCOMPARE(int(files.count()), 20); QTRY_COMPARE(int(folders.count()), 9);
        int here = 0;                                      // one folder in this tab, the others in new ones
        for(const auto& f : folders) here += f.at(1).toInt() == 0;
        QCOMPARE(here, 1);
        files.clear(); folders.clear();
        source->snap = windowsFixture(25);                    // the menu row over the limit
        source->refresh();
        QTest::keyClick(page, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(page->rowCount(), 25);
        answer = QMessageBox::No;
        menuOpen();
        QCOMPARE(asked, 3); QCOMPARE(opened(), 0);
        QVERIFY2(text.contains(QStringLiteral("25")), qPrintable(text));
        // one item, with others selected or not: never a question
        page->setCurrentKey(ExplorerHomePage::rowKey(page->rowUris().at(4)));
        QTest::keyClick(page, Qt::Key_Return);
        QCOMPARE(asked, 3); QCOMPARE(int(files.count()), 1);
    }
    void backspaceAndMouseButtonsNavigateTheHistory() {
        QSignalSpy back(page, &ExplorerHomePage::backRequested), fwd(page, &ExplorerHomePage::forwardRequested);
        page->setFocus();
        QTest::keyClick(page, Qt::Key_Backspace);
        QCOMPARE(back.count(), 1);
        QTest::mouseClick(page->viewport(), Qt::BackButton, Qt::NoModifier, QPoint(600, 20));
        QCOMPARE(back.count(), 2);
        QTest::mouseClick(page->viewport(), Qt::ForwardButton, Qt::NoModifier, QPoint(600, 20));
        QCOMPARE(fwd.count(), 1);
    }

    // ---- data: filter, hostile names, volume ------------------------------------------------------------------------------------------
    void searchFiltersTilesAndRowsIgnoringCaseAndAccents() {
        page->setFilter(QStringLiteral("musicas"));
        QCOMPARE(page->tileCount(), 1);
        QCOMPARE(page->rowCount(), 0);
        QCOMPARE(page->statusText(), QStringLiteral("1 item"));
        page->setFilter(QStringLiteral("F00"));
        QCOMPARE(page->tileCount(), 0);
        QCOMPARE(page->rowCount(), 10);
        page->setFilter(QStringLiteral("zzz"));
        QVERIFY(page->showsEmptyState());
        QCOMPARE(page->emptyBody(), QStringLiteral("Nenhum item corresponde à sua pesquisa."));
        page->setFilter(QString());
        QCOMPARE(page->itemCount(), 29);
    }
    void hostileNamesAreSanitizedAndPlain() {
        ExplorerHomeFile f = fileRow(1);
        f.name = QStringLiteral("<b>x</b>\nnova linha \u202Egpj.exe");
        f.location = QStringLiteral("a\u2066b\tc");
        f.uri = QStringLiteral("file:///fx/hostile");
        source->snap.recent.prepend(f);
        ExplorerHomeFolder t = frequent(QStringLiteral("<a href=x>pasta</a>\u202D"), QStringLiteral("l1\nl2"));
        source->snap.quick << t;
        source->refresh();
        for(int i = 0; i < page->rowCount(); ++i) {
            for(const QChar c : QString(page->rowName(i) + page->rowLocation(i))) QVERIFY2(c.unicode() >= 0x20 && !(c.unicode() >= 0x202A && c.unicode() <= 0x202E) && !(c.unicode() >= 0x2066 && c.unicode() <= 0x2069), "control or bidi character in a row");
        }
        for(int i = 0; i < page->tileCount(); ++i) {
            for(const QChar c : QString(page->tileName(i) + page->tileSubtitle(i))) QVERIFY2(c.unicode() >= 0x20 && !(c.unicode() >= 0x202A && c.unicode() <= 0x202E), "control or bidi character in a tile");
        }
        QVERIFY(page->rowName(0).contains(QStringLiteral("<b>x</b>")));   // shown as text, never interpreted
        QVERIFY(!page->rowToolTip(0).contains(QLatin1Char('\n')));
        const QImage img = grabOf(*page);                                 // paints without trouble
        QVERIFY(!img.isNull());
    }
    void fiveThousandRecentsDoNotStall() {
        delete page;
        source = new FakeSource;
        source->snap = windowsFixture(5000);
        QElapsedTimer t;
        t.start();
        page = new ExplorerHomePage(source);
        source->setParent(page);
        page->resize(1280, 684);
        page->show();
        QVERIFY(QTest::qWaitForWindowExposed(page));
        const qint64 build = t.elapsed();
        t.restart();
        for(int i = 0; i < 20; ++i) { page->verticalScrollBar()->setValue(i * 1000); grabOf(*page); }
        const qint64 paint = t.elapsed();
        t.restart();
        page->setFilter(QStringLiteral("f49"));
        page->setFilter(QString());
        const qint64 filter = t.elapsed();
        QCOMPARE(page->rowCount(), 5000);
        QVERIFY2(build < 2000, qPrintable(QString::number(build)));
        QVERIFY2(paint < 4000, qPrintable(QString::number(paint)));
        QVERIFY2(filter < 2000, qPrintable(QString::number(filter)));
        QCOMPARE(page->contentHeight(), 234 + 105 + 5000 * 44 + 6);
        page->verticalScrollBar()->setValue(page->verticalScrollBar()->maximum());
        const QImage img = grabOf(*page);
        QVERIFY(!inkBox(img, QRect(0, 0, 1000, 600), kDarkBg).isEmpty());
    }
    void everyItemFitsAtLargeFontAndDprWithoutOverlap() {
        QFont f = page->font();
        f.setPointSizeF(f.pointSizeF() * 1.5);
        page->setFont(f);
        QTest::qWait(20);
        for(int i = 0; i < page->tileCount(); ++i)
            for(int j = i + 1; j < page->tileCount(); ++j) QVERIFY(!page->tileHitRect(i).adjusted(3, 3, -3, -3).intersects(page->tileHitRect(j).adjusted(3, 3, -3, -3)));
        QVERIFY(page->pillRect(ExplorerHomePage::Pill::Recent).right() < page->pillRect(ExplorerHomePage::Pill::Favorites).left());
        QVERIFY(page->pillRect(ExplorerHomePage::Pill::Favorites).right() < page->pillRect(ExplorerHomePage::Pill::Shared).left());
    }

    // ---- lifecycle ---------------------------------------------------------------------------------------------------------------------------
    void theSourceIsToldWhenThePageIsShownAndLeft() {
        source->activeCalls.clear();
        page->setActive(false);
        page->setActive(true);
        QCOMPARE(source->activeCalls, (QList<bool>{false, true}));
        page->refresh();
        QVERIFY(source->refreshCalls >= 1);
    }
    void sourceChangesKeepTheSelectionOfSurvivors() {
        page->setCurrentKey(ExplorerHomePage::rowKey(page->rowUris().at(2)));
        const QString kept = page->rowUris().at(2);
        source->snap.recent.removeAt(0);
        source->refresh();
        QCOMPARE(page->currentKey(), ExplorerHomePage::rowKey(kept));
        QCOMPARE(page->selectedCount(), 1);
        source->snap.recent.clear();
        source->refresh();
        QVERIFY(page->currentKey().isEmpty());
        QCOMPARE(page->selectedCount(), 0);
    }

    // ---- evidence (HOME_SHOTS=<dir>): the frames of the page in the four theme / DPR combinations ----------------------------------------
    void captureShots() {
        const QString out = qEnvironmentVariable("HOME_SHOTS");
        if(out.isEmpty()) QSKIP("HOME_SHOTS not set");
        QDir().mkpath(out);
        const QString tag = QStringLiteral("dpr%1").arg(qApp->devicePixelRatio());
        for(bool dark : {true, false}) {
            page->setDark(dark);
            page->setPill(ExplorerHomePage::Pill::Recent);
            page->setCurrentKey(ExplorerHomePage::tileKey(page->tileUris().at(1)));
            QTest::mouseMove(page->viewport(), page->rowPlateRect(1).center() + QPoint(200, 0));
            QVERIFY(grabOf(*page).save(QStringLiteral("%1/home-%2-%3-recent.png").arg(out, dark ? QStringLiteral("dark") : QStringLiteral("light"), tag)));
            page->setPill(ExplorerHomePage::Pill::Favorites);
            QVERIFY(grabOf(*page).save(QStringLiteral("%1/home-%2-%3-favorites.png").arg(out, dark ? QStringLiteral("dark") : QStringLiteral("light"), tag)));
            page->setPill(ExplorerHomePage::Pill::Shared);
            QVERIFY(grabOf(*page).save(QStringLiteral("%1/home-%2-%3-shared.png").arg(out, dark ? QStringLiteral("dark") : QStringLiteral("light"), tag)));
            page->setPill(ExplorerHomePage::Pill::Recent);
            page->setQuickCollapsed(true);
            QVERIFY(grabOf(*page).save(QStringLiteral("%1/home-%2-%3-collapsed.png").arg(out, dark ? QStringLiteral("dark") : QStringLiteral("light"), tag)));
            page->setQuickCollapsed(false);
        }
    }
};

// ------------------------------------------------------------------------------------------------------------------------------------------------

class HomeStoreTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    QString file() const { return dir.path() + QStringLiteral("/home.conf"); }
private Q_SLOTS:
    void initTestCase() { QVERIFY(dir.isValid()); }
    void init() { QFile::remove(file()); }
    // w20 (H4): the history of opened files / frequent folders is owner-only, the first time and after every rewrite, whatever the umask
    static bool ownerOnly(const QString& path) {
        const QFile::Permissions p = QFile::permissions(path);
        const QFile::Permissions others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
        return (p & QFileDevice::ReadOwner) && (p & QFileDevice::WriteOwner) && !(p & others);   // rw------- (the file is a usage history)
    }
    void homeConfIsWrittenOwnerOnly() {
        const mode_t old = umask(022);
        {
            ExplorerHomeStore s(file());
            s.recordFolderOpened(QStringLiteral("file:///a"));
            s.setShowRecent(false);
            s.flush();
            QVERIFY(QFileInfo::exists(file()));
            QVERIFY(ownerOnly(file()));
            s.setShowFrequent(false);
            s.flush();                                   // a rewrite of the existing file keeps it private
            QVERIFY(ownerOnly(file()));
        }
        // a file that an older version left world-readable is fixed by the next write
        QVERIFY(QFile::setPermissions(file(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther));
        {
            ExplorerHomeStore s(file());
            s.setShowRecent(true);
            s.flush();
        }
        umask(old);
        QVERIFY(ownerOnly(file()));
    }
    void defaultsAreOn() {
        ExplorerHomeStore s(file());
        QVERIFY(s.showRecent());
        QVERIFY(s.showFrequent());
        QVERIFY(s.favorites().isEmpty());
    }
    void privacySwitchesAreReallyTurnedOffAndPersist() {
        {
            ExplorerHomeStore s(file());
            QSignalSpy spy(&s, &ExplorerHomeStore::privacyChanged);
            s.setShowRecent(false);
            s.setShowFrequent(false);
            QCOMPARE(spy.count(), 2);
            s.setShowRecent(false);
            QCOMPARE(spy.count(), 2);                         // no change, no signal
            for(int i = 0; i < 5; ++i) s.recordFolderOpened(QStringLiteral("file:///a"));
            s.recordFileOpened(QStringLiteral("file:///a/b.txt"));
            QVERIFY(s.frequentFolders(10).isEmpty());          // nothing recorded while the switch is off
            QVERIFY(s.openedFiles().isEmpty());
            s.flush();
        }
        ExplorerHomeStore again(file());
        QVERIFY(!again.showRecent());
        QVERIFY(!again.showFrequent());
        again.setShowFrequent(true);
        for(int i = 0; i < 5; ++i) again.recordFolderOpened(QStringLiteral("file:///a"));
        QCOMPARE(again.frequentFolders(10).size(), 1);
        again.setShowFrequent(false);
        QVERIFY(again.frequentFolders(10).isEmpty());          // turned off again: nothing is offered, even what was counted
    }
    void aFolderBecomesFrequentAfterTheThreshold() {
        ExplorerHomeStore s(file());
        for(int i = 0; i < ExplorerHomeStore::kFrequentThreshold - 1; ++i) s.recordFolderOpened(QStringLiteral("file:///a"));
        QVERIFY(s.frequentFolders(10).isEmpty());
        s.recordFolderOpened(QStringLiteral("file:///a"));
        for(int i = 0; i < 5; ++i) s.recordFolderOpened(QStringLiteral("file:///b"));
        const auto list = s.frequentFolders(10);
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).uri, QStringLiteral("file:///b"));   // most used first
        QCOMPARE(s.frequentFolders(1).size(), 1);
        s.forgetFolder(QStringLiteral("file:///b"));
        QCOMPARE(s.frequentFolders(10).size(), 1);
    }
    void trackedFoldersAreBounded() {
        ExplorerHomeStore s(file());
        for(int i = 0; i < 400; ++i) s.recordFolderOpened(QStringLiteral("file:///d%1").arg(i));
        s.flush();
        ExplorerHomeStore again(file());
        int n = 0;
        QSettings st(file(), QSettings::IniFormat);
        n = st.beginReadArray(QStringLiteral("Frequent"));
        st.endArray();
        QVERIFY2(n <= ExplorerHomeStore::kMaxFrequentTracked, qPrintable(QString::number(n)));
    }
    void openedFilesAreNewestFirstDeduplicatedAndBounded() {
        ExplorerHomeStore s(file());
        s.recordFileOpened(QStringLiteral("file:///a"));
        s.recordFileOpened(QStringLiteral("file:///b"));
        s.recordFileOpened(QStringLiteral("file:///a"));
        QCOMPARE(s.openedFiles().size(), 2);
        QCOMPARE(s.openedFiles().first().uri, QStringLiteral("file:///a"));
        for(int i = 0; i < 300; ++i) s.recordFileOpened(QStringLiteral("file:///x%1").arg(i));
        QCOMPARE(s.openedFiles().size(), int(ExplorerHomeStore::kMaxOpened));
    }
    void favoritesPersistInOrder() {
        {
            ExplorerHomeStore s(file());
            s.addFavorite(QStringLiteral("file:///b"));
            s.addFavorite(QStringLiteral("file:///a"));
            s.addFavorite(QStringLiteral("file:///b"));
            QCOMPARE(s.favorites(), (QStringList{QStringLiteral("file:///b"), QStringLiteral("file:///a")}));
            s.flush();
        }
        ExplorerHomeStore again(file());
        QCOMPARE(again.favorites(), (QStringList{QStringLiteral("file:///b"), QStringLiteral("file:///a")}));
        again.removeFavorite(QStringLiteral("file:///b"));
        QVERIFY(!again.isFavorite(QStringLiteral("file:///b")));
    }
    void removedRecentsComeBackWhenOpenedAgain() {
        ExplorerHomeStore s(file());
        const QDateTime then = QDateTime::currentDateTimeUtc().addSecs(-60);
        s.removeRecent(QStringLiteral("file:///a"));
        QVERIFY(s.isRecentHidden(QStringLiteral("file:///a"), then));
        QVERIFY(!s.isRecentHidden(QStringLiteral("file:///b"), then));
        QVERIFY(!s.isRecentHidden(QStringLiteral("file:///a"), QDateTime::currentDateTimeUtc().addSecs(60)));   // accessed after the removal
        s.recordFileOpened(QStringLiteral("file:///a"));
        QVERIFY(!s.isRecentHidden(QStringLiteral("file:///a"), QDateTime::currentDateTimeUtc()));
    }
    void clearHistoryForgetsUseButKeepsFavorites() {
        ExplorerHomeStore s(file());
        s.addFavorite(QStringLiteral("file:///fav"));
        for(int i = 0; i < 4; ++i) s.recordFolderOpened(QStringLiteral("file:///a"));
        s.recordFileOpened(QStringLiteral("file:///a/x.txt"));
        s.clearHistory();
        QVERIFY(s.frequentFolders(10).isEmpty());
        QVERIFY(s.openedFiles().isEmpty());
        QVERIFY(s.isRecentHidden(QStringLiteral("file:///anything"), QDateTime::currentDateTimeUtc().addSecs(-5)));   // the system's list is hidden too
        QVERIFY(!s.isRecentHidden(QStringLiteral("file:///anything"), QDateTime::currentDateTimeUtc().addSecs(5)));
        QVERIFY(s.isFavorite(QStringLiteral("file:///fav")));
        s.flush();
        ExplorerHomeStore again(file());
        QVERIFY(again.clearedBefore().isValid());
    }
    void aCorruptFileIsIgnored() {
        QFile f(file());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("\x00\xff[[[ not an ini \n=\n[Privacy]\nShowRecentFiles=maybe\n");
        f.close();
        ExplorerHomeStore s(file());
        s.recordFolderOpened(QStringLiteral("file:///a"));   // still works
        QVERIFY(true);
    }
};

// ------------------------------------------------------------------------------------------------------------------------------------------------

class HomeSourceTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    QString p(const QString& rel) const { return dir.path() + QLatin1Char('/') + rel; }
    static QString xbelEntry(const QString& href, const QString& visited, const QString& mime = QStringLiteral("text/plain")) {
        return QStringLiteral("<bookmark href=\"%1\" added=\"%2\" modified=\"%2\" visited=\"%2\"><info><metadata owner=\"http://freedesktop.org\">"
                              "<mime:mime-type type=\"%3\"/><bookmark:applications><bookmark:application name=\"x\" exec=\"'x %u'\" modified=\"%2\" count=\"1\"/>"
                              "</bookmark:applications></metadata></info></bookmark>\n").arg(href, visited, mime);
    }
    static QByteArray xbel(const QStringList& entries) {
        return (QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel version=\"1.0\" xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\" "
                               "xmlns:mime=\"http://www.freedesktop.org/standards/shared-mime-info\">\n") + entries.join(QString()) + QStringLiteral("</xbel>\n")).toUtf8();
    }
    void write(const QString& rel, const QByteArray& data) {
        QDir().mkpath(QFileInfo(p(rel)).absolutePath());
        QFile f(p(rel));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
    }
private Q_SLOTS:
    void initTestCase() { QVERIFY(dir.isValid()); }

    void parsesNewestFirstWithMimeAndSkipsFolders() {
        const QByteArray data = xbel({xbelEntry(QStringLiteral("file:///a/old.txt"), QStringLiteral("2026-11-20T10:00:00Z")),
                                      xbelEntry(QStringLiteral("file:///a/new.png"), QStringLiteral("2026-11-27T21:33:00Z"), QStringLiteral("image/png")),
                                      xbelEntry(QStringLiteral("file:///a/dir"), QStringLiteral("2026-11-28T10:00:00Z"), QStringLiteral("inode/directory")),
                                      xbelEntry(QStringLiteral("smb://srv/share/doc%20x.odt"), QStringLiteral("2026-11-25T10:00:00Z"), QStringLiteral("application/vnd.oasis.opendocument.text"))});
        QBuffer b;
        b.setData(data);
        QVERIFY(b.open(QIODevice::ReadOnly));
        const auto list = explorerParseRecentXbel(&b, 1 << 20, 100);
        QCOMPARE(list.size(), 3);
        QCOMPARE(list.at(0).uri, QStringLiteral("file:///a/new.png"));
        QCOMPARE(list.at(0).mime, QStringLiteral("image/png"));
        QCOMPARE(list.at(0).accessed, QDateTime(QDate(2026, 11, 27), QTime(21, 33), QTimeZone::UTC));
        QCOMPARE(list.at(1).uri, QStringLiteral("smb://srv/share/doc%20x.odt"));
        QCOMPARE(explorerHomeNameOfUri(list.at(1).uri), QStringLiteral("doc x.odt"));
        QCOMPARE(explorerHomeParentTextOfUri(list.at(1).uri), QStringLiteral("smb://srv/share"));
    }
    void aTruncatedOrBrokenFileKeepsWhatParsed() {
        QByteArray data = xbel({xbelEntry(QStringLiteral("file:///a/1.txt"), QStringLiteral("2026-11-20T10:00:00Z")), xbelEntry(QStringLiteral("file:///a/2.txt"), QStringLiteral("2026-11-21T10:00:00Z"))});
        data.chop(data.size() / 3);   // cut in the middle of the 2nd entry
        QBuffer b;
        b.setData(data);
        QVERIFY(b.open(QIODevice::ReadOnly));
        const auto list = explorerParseRecentXbel(&b, 1 << 20, 100);
        QVERIFY(list.size() >= 1);
        QBuffer junk;
        junk.setData(QByteArray("\0\1\2 <<<>>> not xml", 19));
        QVERIFY(junk.open(QIODevice::ReadOnly));
        QVERIFY(explorerParseRecentXbel(&junk, 1 << 20, 100).isEmpty());
    }
    void theFileSizeAndEntryCountAreBounded() {
        QStringList entries;
        for(int i = 0; i < 3000; ++i) entries << xbelEntry(QStringLiteral("file:///a/f%1.txt").arg(i), QStringLiteral("2026-11-20T10:%1:00Z").arg(i % 60, 2, 10, QLatin1Char('0')));
        const QByteArray data = xbel(entries);
        QBuffer b;
        b.setData(data);
        QVERIFY(b.open(QIODevice::ReadOnly));
        QCOMPARE(explorerParseRecentXbel(&b, 1 << 20, 100).size(), 100);   // kept entries are capped
        QBuffer small;
        small.setData(data);
        QVERIFY(small.open(QIODevice::ReadOnly));
        const auto partial = explorerParseRecentXbel(&small, 20000, 100000);   // at most 20000 bytes are read
        QVERIFY(partial.size() > 0 && partial.size() < 200);
    }
    void snapshotKeepsOnlyExistingLocalFilesAndLeavesRemoteOnesAlone() {
        write(QStringLiteral("docs/a.txt"), "12345");
        write(QStringLiteral("docs/b.txt"), "x");
        QDir().mkpath(p(QStringLiteral("docs/folder")));
        write(QStringLiteral("recent.xbel"), xbel({xbelEntry(QUrl::fromLocalFile(p(QStringLiteral("docs/a.txt"))).toString(), QStringLiteral("2026-11-27T10:00:00Z")),
                                                 xbelEntry(QUrl::fromLocalFile(p(QStringLiteral("docs/gone.txt"))).toString(), QStringLiteral("2026-11-27T11:00:00Z")),
                                                 xbelEntry(QUrl::fromLocalFile(p(QStringLiteral("docs/folder"))).toString(), QStringLiteral("2026-11-27T12:00:00Z")),
                                                 xbelEntry(QStringLiteral("sftp://nowhere.invalid/home/x/remote.txt"), QStringLiteral("2026-11-26T12:00:00Z"))}));
        ExplorerHomeInput in;
        in.xbelPath = p(QStringLiteral("recent.xbel"));
        ExplorerHomeFile opened;
        opened.uri = QUrl::fromLocalFile(p(QStringLiteral("docs/b.txt"))).toString();
        opened.accessed = QDateTime(QDate(2026, 11, 28), QTime(8, 0), QTimeZone::UTC);
        in.opened << opened;
        QElapsedTimer t;
        t.start();
        const ExplorerHomeSnapshot snap = explorerBuildHomeSnapshot(in);
        QVERIFY2(t.elapsed() < 3000, "an unreachable sftp:// entry must not be contacted");
        QStringList names;
        for(const auto& f : snap.recent) names << f.name;
        QCOMPARE(names, (QStringList{QStringLiteral("b.txt"), QStringLiteral("a.txt"), QStringLiteral("remote.txt")}));   // newest first; gone.txt and the folder dropped
        QCOMPARE(snap.recent.at(1).size, qint64(5));
        QVERIFY(!snap.recent.at(2).local);
        QCOMPARE(snap.recent.at(2).location, QStringLiteral("sftp://nowhere.invalid/home/x"));
    }
    void quickAccessListsPinnedThenFrequentWithoutDuplicates() {
        QDir().mkpath(p(QStringLiteral("q/Docs")));
        QDir().mkpath(p(QStringLiteral("q/Work")));
        QDir().mkpath(p(QStringLiteral("q/Often")));
        ExplorerHomeInput in;
        in.pins = {{p(QStringLiteral("q/Docs")), QStringLiteral("Documentos"), QStringLiteral("documents"), true},
                   {p(QStringLiteral("q/Missing")), QStringLiteral("Sumiu"), QString(), true},
                   {p(QStringLiteral("q/Work")), QString(), QString(), false}};
        in.frequent = {QUrl::fromLocalFile(p(QStringLiteral("q/Often"))).toString(), QUrl::fromLocalFile(p(QStringLiteral("q/Work"))).toString(), QStringLiteral("file:///nonexistent-dir-xyz")};
        const ExplorerHomeSnapshot snap = explorerBuildHomeSnapshot(in);
        QStringList names;
        for(const auto& f : snap.quick) names << f.name;
        QCOMPARE(names, (QStringList{QStringLiteral("Documentos"), QStringLiteral("Work"), QStringLiteral("Often")}));   // missing folders are dropped, Work only once
        QCOMPARE(snap.quick.at(0).subtitle, QStringLiteral("Armazenado localmente"));
        QVERIFY(snap.quick.at(0).known && snap.quick.at(0).pinned);
        QVERIFY(!snap.quick.at(2).pinned);                                                     // frequent: no pin
        QCOMPARE(snap.quick.at(0).iconRole, QStringLiteral("documents"));
    }
    void locationTextIsWindowsStyle() {
        const QString home = QDir::homePath();
        QCOMPARE(explorerHomeLocationText(home), QFileInfo(home).fileName());
        QCOMPARE(explorerHomeLocationText(home + QStringLiteral("/w8-fixture/mf")), QFileInfo(home).fileName() + QStringLiteral("/w8-fixture/mf"));
        QCOMPARE(explorerHomeLocationText(QStringLiteral("/srv/data")), QStringLiteral("/srv/data"));
    }
    void theProductionSourceAnswersOffTheGuiThread() {
        // 5000 entries of a system list that points at nothing: refresh() returns at once and the answer arrives later, as a signal
        QStringList entries;
        for(int i = 0; i < 5000; ++i) entries << xbelEntry(QStringLiteral("file:///nonexistent-w19/f%1.txt").arg(i), QStringLiteral("2026-11-20T10:00:00Z"));
        write(QStringLiteral("big.xbel"), xbel(entries));
        ExplorerGioHomeSource::setXbelPathForTesting(p(QStringLiteral("big.xbel")));
        QTemporaryDir cfg;
        ExplorerHomeStore store(cfg.path() + QStringLiteral("/home.conf"));
        ExplorerHomeStore::setInstance(&store);
        QElapsedTimer t;
        t.start();
        ExplorerGioHomeSource source;
        QVERIFY2(t.elapsed() < 500, qPrintable(QString::number(t.elapsed())));
        QVERIFY(source.snapshot().recent.isEmpty());                 // nothing yet: the worker is running
        QSignalSpy spy(&source, &ExplorerHomeSource::changed);
        QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 15000);
        QVERIFY(source.snapshot().recent.isEmpty());                 // none of the 5000 exists
        QVERIFY(!source.loading());
        ExplorerHomeStore::setInstance(nullptr);
        ExplorerGioHomeSource::setXbelPathForTesting(QString());
    }
    void privacySwitchesGateTheProductionSource() {
        write(QStringLiteral("docs2/a.txt"), "x");
        write(QStringLiteral("priv.xbel"), xbel({xbelEntry(QUrl::fromLocalFile(p(QStringLiteral("docs2/a.txt"))).toString(), QStringLiteral("2026-11-27T10:00:00Z"))}));
        ExplorerGioHomeSource::setXbelPathForTesting(p(QStringLiteral("priv.xbel")));
        QTemporaryDir cfg;
        ExplorerHomeStore store(cfg.path() + QStringLiteral("/home.conf"));
        ExplorerHomeStore::setInstance(&store);
        for(int i = 0; i < 4; ++i) store.recordFolderOpened(QUrl::fromLocalFile(p(QStringLiteral("docs2"))).toString());
        {
            ExplorerGioHomeSource source;
            QTRY_VERIFY_WITH_TIMEOUT(!source.snapshot().recent.isEmpty(), 15000);
            QCOMPARE(source.snapshot().recent.first().name, QStringLiteral("a.txt"));
            bool frequentShown = false;
            for(const auto& f : source.snapshot().quick) if(f.name == QLatin1String("docs2")) frequentShown = true;
            QVERIFY(frequentShown);
            store.setShowRecent(false);
            store.setShowFrequent(false);
            source.refresh();
            QSignalSpy spy(&source, &ExplorerHomeSource::changed);
            QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 15000);
            QVERIFY(source.snapshot().recent.isEmpty());             // "Mostrar arquivos usados recentemente" off: really off
            for(const auto& f : source.snapshot().quick) QVERIFY(f.name != QLatin1String("docs2"));
            store.setShowRecent(true);
            store.clearHistory();                                    // "Limpar": what was accessed before now disappears from the list too
            spy.clear();
            source.refresh();
            QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 15000);
            QVERIFY(source.snapshot().recent.isEmpty());
        }
        ExplorerHomeStore::setInstance(nullptr);
        ExplorerGioHomeSource::setXbelPathForTesting(QString());
    }

    // w20 (H3): a page that is not shown does not read the system list again for every folder navigated in any tab; it does it once when it is shown.
    void aPageThatIsNotShownDoesNotReadTheListForEveryNavigation() {
        write(QStringLiteral("docs3/a.txt"), "x");
        write(QStringLiteral("h3.xbel"), xbel({xbelEntry(QUrl::fromLocalFile(p(QStringLiteral("docs3/a.txt"))).toString(), QStringLiteral("2026-11-27T10:00:00Z"))}));
        ExplorerGioHomeSource::setXbelPathForTesting(p(QStringLiteral("h3.xbel")));
        QTemporaryDir cfg;
        ExplorerHomeStore store(cfg.path() + QStringLiteral("/home.conf"));
        ExplorerHomeStore::setInstance(&store);
        {
            ExplorerGioHomeSource source;
            QSignalSpy spy(&source, &ExplorerHomeSource::changed);
            QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 15000);
            source.setActive(false);
            QTRY_VERIFY_WITH_TIMEOUT(!source.loading(), 5000);
            const int reads = explorerHomeXbelReadsForTesting();
            for(int i = 0; i < 10; ++i) store.recordFolderOpened(QStringLiteral("file:///w20/nav%1").arg(i));   // each navigation: the store changes
            QTest::qWait(700);                                         // (debounce 120 ms + the worker, if one were started)
            QCOMPARE(explorerHomeXbelReadsForTesting(), reads);        // not one read while hidden
            spy.clear();
            source.setActive(true);                                    // shown again: ONE read, the page is current
            QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 15000);
            QCOMPARE(explorerHomeXbelReadsForTesting(), reads + 1);
        }
        ExplorerHomeStore::setInstance(nullptr);
        ExplorerGioHomeSource::setXbelPathForTesting(QString());
    }

    // w20 (H3): requests that arrive while a worker runs are folded into ONE more run (one thread at a time), whatever their number.
    void requestsWhileAWorkerRunsAreCoalesced() {
        write(QStringLiteral("docs4/a.txt"), "x");
        write(QStringLiteral("h3b.xbel"), xbel({xbelEntry(QUrl::fromLocalFile(p(QStringLiteral("docs4/a.txt"))).toString(), QStringLiteral("2026-11-27T10:00:00Z"))}));
        ExplorerGioHomeSource::setXbelPathForTesting(p(QStringLiteral("h3b.xbel")));
        QTemporaryDir cfg;
        ExplorerHomeStore store(cfg.path() + QStringLiteral("/home.conf"));
        ExplorerHomeStore::setInstance(&store);
        explorerHomeSetStatHookForTesting([](const QString&) { QThread::msleep(250); });   // every build takes a while
        {
            const int reads = explorerHomeXbelReadsForTesting();
            ExplorerGioHomeSource source;
            QSignalSpy spy(&source, &ExplorerHomeSource::changed);
            for(int i = 0; i < 12; ++i) { source.refresh(); QTest::qWait(10); }
            QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 2 && !source.loading(), 20000);
            QTest::qWait(800);                                          // nothing else is queued behind
            const int runs = explorerHomeXbelReadsForTesting() - reads;
            QVERIFY2(runs <= 2, qPrintable(QStringLiteral("%1 worker runs for 13 requests (one running + one folded)").arg(runs)));
            QVERIFY(runs >= 2);
        }
        explorerHomeSetStatHookForTesting({});
        ExplorerHomeStore::setInstance(nullptr);
        ExplorerGioHomeSource::setXbelPathForTesting(QString());
    }

    // w20 (H3): no stat() of an entry on a remote mount; a time budget for the others (the rest is kept, unverified, not dropped).
    void remoteMountsAreNeverAskedAndTheStatBudgetStopsTheWork() {
        for(int i = 0; i < 25; ++i) { write(QStringLiteral("remote/r%1.txt").arg(i), "x"); write(QStringLiteral("local/l%1.txt").arg(i), "x"); }
        const auto input = [&](const QString& dir) {
            ExplorerHomeInput in;
            for(int i = 0; i < 25; ++i) {
                ExplorerHomeFile f;
                f.uri = QUrl::fromLocalFile(p(dir + QStringLiteral("/%1%2.txt").arg(dir == QLatin1String("remote") ? QStringLiteral("r") : QStringLiteral("l")).arg(i))).toString();
                f.accessed = QDateTime(QDate(2026, 11, 20), QTime(10, 0, 0), QTimeZone::UTC).addSecs(i);
                in.opened.append(f);
            }
            in.mountInfoText = QByteArray("100 1 0:50 / ") + p(QStringLiteral("remote")).toUtf8() + QByteArray(" rw,relatime - nfs4 srv:/export rw\n");
            return in;
        };
        QStringList statted;
        QMutex lock;
        explorerHomeSetStatHookForTesting([&](const QString& path) { QMutexLocker l(&lock); statted << path; });
        const ExplorerHomeSnapshot remote = explorerBuildHomeSnapshot(input(QStringLiteral("remote")));
        QCOMPARE(statted.size(), 0);                                   // not one stat() on the NFS entries
        QCOMPARE(remote.recent.size(), 25);                            // ... and they are still listed
        statted.clear();
        explorerHomeSetStatHookForTesting([&](const QString& path) { { QMutexLocker l(&lock); statted << path; } QThread::msleep(60); });
        ExplorerHomeInput local = input(QStringLiteral("local"));
        local.statBudgetMs = 150;
        QElapsedTimer t;
        t.start();
        const ExplorerHomeSnapshot snap = explorerBuildHomeSnapshot(local);
        QVERIFY2(t.elapsed() < 1200, qPrintable(QString::number(t.elapsed())));
        QVERIFY2(statted.size() >= 1 && statted.size() <= 6, qPrintable(QString::number(statted.size())));   // 150 ms / 60 ms per stat, not 25
        QCOMPARE(snap.recent.size(), 25);                              // the unverified rest is kept
        explorerHomeSetStatHookForTesting({});
    }

    // w20 (H5): "file://etc/passwd" names the host "etc": never listed or stat()ed as the local "//etc/passwd"; "file://localhost/..." is a local file.
    void aFileUriWithAForeignHostIsNotAKindOfLocalFile() {
        write(QStringLiteral("h5/ok.txt"), "x");
        QStringList seen;
        QMutex lock;
        explorerHomeSetStatHookForTesting([&](const QString& path) { QMutexLocker l(&lock); seen << path; });
        ExplorerHomeInput in;
        const QStringList uris{QStringLiteral("file://etc/passwd"), QStringLiteral("file://other.example/etc/passwd"),
                               QStringLiteral("file://localhost") + p(QStringLiteral("h5/ok.txt")), QUrl::fromLocalFile(p(QStringLiteral("h5/ok.txt"))).toString()};
        for(const QString& uri : uris) {
            ExplorerHomeFile f;
            f.uri = uri;
            f.accessed = QDateTime(QDate(2026, 11, 20), QTime(10, 0, 0), QTimeZone::UTC).addSecs(in.opened.size());
            in.opened.append(f);
        }
        const ExplorerHomeSnapshot snap = explorerBuildHomeSnapshot(in);
        explorerHomeSetStatHookForTesting({});
        for(const QString& path : std::as_const(seen)) QVERIFY2(!path.startsWith(QLatin1String("//")) && !path.contains(QLatin1String("etc/passwd")), qPrintable(path));
        QStringList names;
        for(const auto& f : snap.recent) names << f.name;
        QVERIFY2(!names.contains(QStringLiteral("passwd")), qPrintable(names.join(QLatin1Char(','))));
        QCOMPARE(snap.recent.size(), 2);                                 // file://localhost/... and file:///...: two spellings (two URIs) of a local file
        for(const auto& f : snap.recent) { QCOMPARE(f.name, QStringLiteral("ok.txt")); QVERIFY(f.local); }
    }
};

// ------------------------------------------------------------------------------------------------------------------------------------------------

class HomeWindowTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture;
    FakeSource* last = nullptr;
    ExplorerHomeStore* store = nullptr;
    QTabBar* tabBarOf(MainWindow& w) { return w.findChild<QTabBar*>(); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture.isValid());
        QVERIFY(QDir(fixture.path()).mkdir(QStringLiteral("pasta")));
        store = new ExplorerHomeStore(fixture.path() + QStringLiteral("/home.conf"), this);
        ExplorerHomeStore::setInstance(store);
        explorerSetHomeSourceFactory([this](QObject* parent) {
            auto* s = new FakeSource(parent);
            s->snap = windowsFixture();
            ExplorerHomeFolder f = frequent(QStringLiteral("pasta"), QStringLiteral("tmp"));
            f.uri = QUrl::fromLocalFile(fixture.path() + QStringLiteral("/pasta")).toString();
            s->snap.quick << f;
            last = s;
            return static_cast<ExplorerHomeSource*>(s);
        });
    }
    void cleanupTestCase() { explorerSetHomeSourceFactory({}); ExplorerHomeStore::setInstance(nullptr); }

    void homeUriOpensTheOwnPage() {
        MainWindow w(Fm::FilePath::fromUri("home:///"));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* tab = w.currentPage();
        QVERIFY(tab);
        QTRY_VERIFY(tab->isHomePage());
        QVERIFY(tab->homePage()->isVisible());
        QVERIFY(!tab->folderView()->isVisible());
        QVERIFY(!tab->folder());
        QVERIFY(!tab->isComputerPage());
        QCOMPARE(QString::fromUtf8(tab->path().toString().get()), QStringLiteral("home:///"));
        QCOMPARE(tab->title(), QStringLiteral("Início"));
        QCOMPARE(tab->statusText(), QStringLiteral("30 itens"));       // 10 tiles + 20 rows
        QVERIFY(ExplorerHomePage::isHomePath(tab->path()));
    }

    void theTabShowsTheHouseIcon() {
        MainWindow w(Fm::FilePath::fromUri("home:///"));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTabBar* bar = tabBarOf(w);
        QVERIFY(bar);
        QTRY_VERIFY(w.currentPage()->isHomePage());
        QTRY_VERIFY(!bar->tabIcon(0).isNull());
        const QIcon house = ExplorerIcons::icon(QStringLiteral("home"));
        QVERIFY(!house.isNull());
        QCOMPARE(bar->tabIcon(0).pixmap(16, 16).toImage(), house.pixmap(16, 16).toImage());   // the role "home" (tools/icons/role_sources.py), not the generic folder
        QCOMPARE(bar->tabText(0), QStringLiteral("Início"));
        // a folder tab has the folder icon again
        w.chdir(Fm::FilePath::fromLocalPath(fixture.path().toUtf8().constData()));
        QTRY_VERIFY(!w.currentPage()->isHomePage());
        QTRY_VERIFY(bar->tabIcon(0).pixmap(16, 16).toImage() != house.pixmap(16, 16).toImage());
    }

    void altHomeAndTheSidebarOpenThePageAndBackComesBackToIt() {
        MainWindow w(Fm::FilePath::fromLocalPath(fixture.path().toUtf8().constData()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(!w.currentPage()->isHomePage());
        w.findChild<QAction*>(QStringLiteral("actionHome"))->trigger();          // Alt+Home
        QTRY_VERIFY(w.currentPage()->isHomePage());
        QCOMPARE(w.findChild<QAction*>(QStringLiteral("actionHome"))->shortcut().toString(), QStringLiteral("Alt+Home"));
        // open a tile: the same tab navigates; Back returns to the page
        w.currentPage()->homePage()->activateKey(ExplorerHomePage::tileKey(w.currentPage()->homePage()->tileUris().last()));
        QTRY_VERIFY(!w.currentPage()->isHomePage());
        QCOMPARE(QString::fromUtf8(w.currentPage()->path().localPath().get()), fixture.path() + QStringLiteral("/pasta"));
        w.currentPage()->backwardRequested();
        QTRY_VERIFY(w.currentPage()->isHomePage());
        w.currentPage()->forwardRequested();
        QTRY_VERIFY(!w.currentPage()->isHomePage());
    }

    void addressBarAndSearchSayInicio() {
        MainWindow w(Fm::FilePath::fromUri("home:///"));
        w.resize(1280, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTRY_VERIFY(w.currentPage()->isHomePage());
        QCOMPARE(ExplorerAddressIcon::kindFor(w.currentPage()->path()), ExplorerAddressIcon::Kind::Home);
        bool found = false, search = false;
        QStringList texts;
        for(auto* b : w.findChildren<QToolButton*>()) { texts << b->text(); if(b->text() == QStringLiteral("Início")) found = true; }
        QVERIFY2(found, qPrintable(texts.join(QLatin1Char('|'))));
        for(auto* e : w.findChildren<QLineEdit*>()) if(e->placeholderText() == QStringLiteral("Pesquisar em Início")) search = true;
        QVERIFY2(found, "the breadcrumb root reads Início");
        QVERIFY2(search, "the search box reads Pesquisar em Início");
    }

    void plusAndCtrlTOpenInicio() {   // frame 50: "+" opens a tab "Início", whatever the current tab shows
        MainWindow w(Fm::FilePath::fromLocalPath(fixture.path().toUtf8().constData()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* first = w.currentPage();
        QTRY_VERIFY(first->folder() && first->folder()->isLoaded());
        QAction* newTab = w.findChild<QAction*>(QStringLiteral("actionNewTab"));
        QVERIFY(newTab);
        newTab->trigger();
        QTRY_VERIFY(w.currentPage() != first && w.currentPage()->isHomePage());
        QCOMPARE(w.currentPage()->title(), QStringLiteral("Início"));
        QCOMPARE(tabBarOf(w)->count(), 2);
    }

    // w20 (H6): the choice "Abrir novas abas em: Esta pasta" (Behavior/NewTabOpensHome); Home stays the default and Alt+Home always opens Home
    void newTabOpensTheCurrentFolderWhenChosen() {
        auto& settings = static_cast<Application*>(qApp)->settings();
        QVERIFY(settings.newTabOpensHome());                    // the default is the measured Windows behaviour
        settings.setNewTabOpensHome(false);
        MainWindow w(Fm::FilePath::fromLocalPath(fixture.path().toUtf8().constData()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* first = w.currentPage();
        QTRY_VERIFY(first->folder() && first->folder()->isLoaded());
        w.findChild<QAction*>(QStringLiteral("actionNewTab"))->trigger();
        QTRY_VERIFY(w.currentPage() != first);
        QVERIFY(!w.currentPage()->isHomePage());
        QCOMPARE(w.currentPage()->path(), first->path());
        QCOMPARE(tabBarOf(w)->count(), 2);
        w.findChild<QAction*>(QStringLiteral("actionHome"))->trigger();   // Alt+Home: Home, whatever the choice
        QTRY_VERIFY(w.currentPage()->isHomePage());
        settings.setNewTabOpensHome(true);
    }

    void searchFiltersThePageAndTheStatusFollows() {
        MainWindow w(Fm::FilePath::fromUri("home:///"));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* tab = w.currentPage();
        QTRY_VERIFY(tab->isHomePage());
        tab->homePage()->setFilter(QStringLiteral("down"));
        QCOMPARE(tab->homePage()->itemCount(), 1);
        QCOMPARE(tab->homePage()->statusText(), QStringLiteral("1 item"));
    }

    void thePageNeverCreatesAFolderAndAFolderVisitIsCounted() {
        store->clearHistory();
        MainWindow w(Fm::FilePath::fromLocalPath(fixture.path().toUtf8().constData()));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        for(int i = 0; i < 4; ++i) {
            w.chdir(Fm::FilePath::fromLocalPath((fixture.path() + QStringLiteral("/pasta")).toUtf8().constData()));
            QTRY_COMPARE(QString::fromUtf8(w.currentPage()->path().localPath().get()), fixture.path() + QStringLiteral("/pasta"));
            w.chdir(Fm::FilePath::fromLocalPath(fixture.path().toUtf8().constData()));
            QTRY_COMPARE(QString::fromUtf8(w.currentPage()->path().localPath().get()), fixture.path());
        }
        QVERIFY(!store->frequentFolders(10).isEmpty());
        bool pasta = false;
        for(const auto& f : store->frequentFolders(10)) pasta |= f.uri == QUrl::fromLocalFile(fixture.path() + QStringLiteral("/pasta")).toString();
        QVERIFY(pasta);
        store->setShowFrequent(false);
        store->clearHistory();
        for(int i = 0; i < 4; ++i) {
            w.chdir(Fm::FilePath::fromLocalPath((fixture.path() + QStringLiteral("/pasta")).toUtf8().constData()));
            QTRY_COMPARE(QString::fromUtf8(w.currentPage()->path().localPath().get()), fixture.path() + QStringLiteral("/pasta"));
            w.chdir(Fm::FilePath::fromLocalPath(fixture.path().toUtf8().constData()));
            QTRY_COMPARE(QString::fromUtf8(w.currentPage()->path().localPath().get()), fixture.path());
        }
        store->setShowFrequent(true);
        QVERIFY(store->frequentFolders(10).isEmpty());                    // nothing was counted while the switch was off
    }

    // evidence for the docs: the real window on the page, with the sidebar (HOME_SHOTS=<dir>)
    void captureWindow() {
        const QString out = qEnvironmentVariable("HOME_SHOTS");
        if(out.isEmpty()) QSKIP("HOME_SHOTS not set");
        QDir().mkpath(out);
        MainWindow w(Fm::FilePath::fromUri("home:///"));
        w.resize(1280, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTRY_VERIFY(w.currentPage()->isHomePage());
        QTest::qWait(400);
        QVERIFY(w.grab().save(QStringLiteral("%1/window-dpr%2.png").arg(out).arg(qApp->devicePixelRatio())));
    }
};

}  // namespace

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");   // never the host's udisks/gvfs monitors, whatever the bus is
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("home-test"));
    const auto folderConfig = (home.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    QStringList names;
    for(int i = 1; i < argc; ++i) if(argv[i][0] != '-') names << QString::fromLocal8Bit(argv[i]);
    const auto run = [&](QObject& t) {
        QStringList args{QString::fromLocal8Bit(argv[0])};
        bool owns = names.isEmpty();
        for(int i = 1; i < argc; ++i) {
            if(argv[i][0] == '-') { args << QString::fromLocal8Bit(argv[i]); continue; }
            if(t.metaObject()->indexOfSlot(QMetaObject::normalizedSignature((QString::fromLocal8Bit(argv[i]) + QStringLiteral("()")).toLatin1().constData()).constData()) >= 0) { args << QString::fromLocal8Bit(argv[i]); owns = true; }
        }
        if(!owns) return 0;
        QList<QByteArray> raw;
        for(const QString& a : args) raw << a.toLocal8Bit();
        QVector<char*> av;
        for(QByteArray& b : raw) av << b.data();
        return QTest::qExec(&t, int(av.size()), av.data());
    };
    int rc = 0;
    { HomePageTest t; rc |= run(t); }
    { HomeStoreTest t; rc |= run(t); }
    { HomeSourceTest t; rc |= run(t); }
    { HomeWindowTest t; rc |= run(t); }
    return rc;
}

#include "tst_home.moc"
