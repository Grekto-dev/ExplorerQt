// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Este Computador" page: layout, texts, colours and behaviour against the Windows 11 reference measured in the VM
// (.state/p8/ref/REPORT.md item 4; frames full/pc-page-*.png), with simulated volumes (no host hardware involved).
// Measures are physical px at 100 % = logical px; every pixel assertion states the frame it comes from.
#include "explorerscroll.h"
#include "appcatalogue.h"
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include "explorercontextmenu.h"
#include "explorercomputerpage.h"
#include "explorerdetailspane.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include "explorerstyle_nav.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QtTest>
#include <QAction>
#include <QLineEdit>
#include <QMenu>
#include <QWidgetAction>
#include <QToolButton>
#include <QClipboard>
#include <QMimeData>
#include <QScrollBar>
#include <QTemporaryDir>
#include <cmath>

using namespace PCManFM;
using namespace PCManFM::ExplorerComputerMetrics;

namespace {

constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

// Volumes of the fixture: every value is simulated.
class FakeSource : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> list;
    int refreshCalls = 0, openCalls = 0, ejectCalls = 0;
    QString lastOpened, lastEjected;
    bool openSucceeds = true;
    bool openAsync = false;
    QString failMessage = QStringLiteral("Falha simulada ao montar");   // empty: "already reported / cancelled by the user"
    QList<bool> activeCalls;
    std::function<void()> pending;
    QList<ExplorerDriveEntry> entries() const override { return list; }
    void refresh() override { ++refreshCalls; Q_EMIT changed(); }
    void open(const QString& id, std::function<void(const QString&, const QString&)> done) override {
        ++openCalls;
        lastOpened = id;
        auto finish = [this, id, done] {
            if(!openSucceeds) { done(QString(), failMessage); return; }
            for(auto& e : list) if(e.id == id) { e.mounted = true; e.uri = QStringLiteral("file:///tmp/p8c-mnt/") + id; }
            Q_EMIT changed();
            done(QStringLiteral("file:///tmp/p8c-mnt/") + id, QString());
        };
        if(openAsync) pending = finish; else finish();
    }
    void eject(const QString& id) override { ++ejectCalls; lastEjected = id; }
    void setActive(bool active) override { activeCalls << active; }
};

ExplorerDriveEntry make(const QString& id, const QString& name, ExplorerDriveEntry::Kind kind, double totalGiB, double usedFraction, bool mounted = true) {
    ExplorerDriveEntry e;
    e.id = id; e.name = name; e.kind = kind; e.mounted = mounted;
    if(totalGiB > 0) { e.total = qint64(totalGiB * kGiB); e.free = qint64(e.total * (1.0 - usedFraction)); }
    if(mounted) e.uri = QStringLiteral("file:///tmp/p8c/") + id;
    e.fsType = QStringLiteral("NTFS");
    return e;
}

// The Windows reference machine: Windows (C:) 84 % used, CD with a disc (0 bytes free of 836 MB), disconnected mapped network drive.
QList<ExplorerDriveEntry> windowsFixture() {
    QList<ExplorerDriveEntry> list;
    ExplorerDriveEntry c = make(QStringLiteral("c"), QStringLiteral("Windows (C:)"), ExplorerDriveEntry::Fixed, 62.85, 0.8396);
    c.system = true;
    list << c;
    ExplorerDriveEntry cd;
    cd.id = QStringLiteral("d"); cd.name = QStringLiteral("Unidade de CD (D:)"); cd.label = QStringLiteral("virtio-win-0.1.302");
    cd.kind = ExplorerDriveEntry::Optical; cd.mounted = true; cd.uri = QStringLiteral("file:///tmp/p8c/d");
    cd.total = 836LL * 1024 * 1024; cd.free = 0; cd.fsType = QStringLiteral("CDFS"); cd.canEject = true;
    list << cd;
    ExplorerDriveEntry z;
    z.id = QStringLiteral("z"); z.name = QStringLiteral("Data (\\\\host.lan) (Z:)"); z.kind = ExplorerDriveEntry::Network; z.connected = false;
    z.canDisconnect = true;
    list << z;
    return list;
}

QColor px(const QImage& img, int x, int y) {   // logical coordinates; the grab is dpr x larger
    const double dpr = img.devicePixelRatio();
    return QColor(img.pixel(int(std::lround((x + 0.5) * dpr - 0.5)), int(std::lround((y + 0.5) * dpr - 0.5))));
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
    // far edges: the last device pixel belongs to the logical pixel that contains it (x1 / dpr rounded would round half up)
    return QRect(QPoint(int(std::floor(x0 / dpr)), int(std::floor(y0 / dpr))), QPoint(int(std::floor(x1 / dpr)), int(std::floor(y1 / dpr))));
}

QStringList menuTexts(QMenu* m) {
    QStringList out;
    for(QAction* a : m->actions()) out << (a->isSeparator() ? QStringLiteral("-") : QString(a->text()).remove(QLatin1Char('&')));
    return out;
}

}  // namespace

class ComputerTest : public QObject {
    Q_OBJECT
    FakeSource* source = nullptr;
    ExplorerComputerPage* page = nullptr;

    void show(bool dark, QSize size = QSize(1262, 684)) {
        page->setDark(dark);
        page->resize(size);
        page->show();
        QVERIFY2(QTest::qWaitForWindowExposed(page), "page exposed");
        QCoreApplication::processEvents();
    }
    QImage grab() { return page->viewport()->grab().toImage(); }
    void clickTile(const QString& id, Qt::KeyboardModifiers mods = Qt::NoModifier, Qt::MouseButton b = Qt::LeftButton) {
        QTest::mouseClick(page->viewport(), b, mods, page->tileRect(id).center());
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(explorerInstallFonts());   // Selawik, as the application does
    }
    void init() {
        source = new FakeSource;
        source->list = windowsFixture();
        page = new ExplorerComputerPage(source);
        source->setParent(page);
    }
    void cleanup() { delete page; page = nullptr; source = nullptr; }

    // ---- texts -----------------------------------------------------------------------------------------------------
    void sizeTextFollowsTheWindowsFormat() {
        QCOMPARE(explorerComputerSizeText(0), QStringLiteral("0 bytes"));
        QCOMPARE(explorerComputerSizeText(1), QStringLiteral("1 bytes"));                          // VM (details pane): "1 bytes", no singular
        QCOMPARE(explorerComputerSizeText(512), QStringLiteral("512 bytes"));
        QCOMPARE(explorerComputerSizeText(1000), QStringLiteral("1000 bytes"));                    // no digit grouping ("1.000 bytes")
        QCOMPARE(explorerComputerSizeText(1023), QStringLiteral("1023 bytes"));                    // VM: 1023 bytes, 1024 = 1,00 KB
        QCOMPARE(explorerComputerSizeText(1024), QStringLiteral("1,00 KB"));
        QCOMPARE(explorerComputerSizeText(836LL * 1024 * 1024), QStringLiteral("836 MB"));          // frame: "0 bytes livre(s) de 836 MB"
        QCOMPARE(explorerComputerSizeText(qint64(62.85 * kGiB)), QStringLiteral("62,8 GB"));        // truncated, decimal comma
        QCOMPARE(explorerComputerSizeText(qint64(10.39 * kGiB)), QStringLiteral("10,3 GB"));
        QCOMPARE(explorerComputerSizeText(qint64(9.999 * kGiB)), QStringLiteral("9,99 GB"));        // three significant digits
        QCOMPARE(explorerComputerSizeText(qint64(1.5 * 1024)), QStringLiteral("1,50 KB"));
        QCOMPARE(explorerComputerSizeText(qint64(2.0 * 1024 * 1024 * 1024 * 1024)), QStringLiteral("2,00 TB"));
        QCOMPARE(explorerComputerSizeText(1024LL * 1024), QStringLiteral("1,00 MB"));              // VM: 1 MiB = 1,00 MB
        QCOMPARE(explorerComputerSizeText(1000LL * 1024), QStringLiteral("1000 KB"));              // NOT MEASURED 1000..1023 KB: the unit changes at 1024
        QCOMPARE(explorerComputerSpaceText(qint64(10.39 * kGiB), qint64(62.85 * kGiB)), QStringLiteral("10,3 GB livre(s) de 62,8 GB"));
        QCOMPARE(explorerComputerSpaceText(0, 836LL * 1024 * 1024), QStringLiteral("0 bytes livre(s) de 836 MB"));
        QCOMPARE(explorerComputerSpaceText(-1, -1), QString());   // no capacity: no text
    }
    // the page and the details pane have ONE formatter (they disagreed on "1.000 bytes", on 1 byte and on the KB -> MB limit)
    void pageAndDetailsPaneFormatSizesIdentically() {
        const QLocale pt(QLocale::Portuguese, QLocale::Brazil);
        QList<qint64> values{0, 1, 2, 999, 1000, 1001, 1023, 1024, 1025, 1536, 10239, 10240, 102399, 102400, 1023999, 1024000, 1048575, 1048576,
                             1073741823, 1073741824, qint64(62.85 * kGiB), qint64(1) << 40, (qint64(1) << 50) + 12345};
        for(qint64 v : values) QCOMPARE(explorerComputerSizeText(v), ExplorerDetails::formatSize(qulonglong(v), pt));
    }

    // ---- geometry (frames pc-page-dark-base / hover / sel) ----------------------------------------------------------
    void metricsAreTheMeasuredOnes() {
        QCOMPARE(kTileW, 250); QCOMPARE(kTileH, 52); QCOMPARE(kPitchX, 254);
        QCOMPARE(kBarW, 189); QCOMPARE(kBarH, 13); QCOMPARE(kHeaderHeight, 27);
    }
    void groupsAndTilesSitWhereTheWindowsFramesPutThem() {
        show(true);
        QCOMPARE(page->groupCount(), 2);
        QCOMPARE(page->groupTitle(0), QStringLiteral("Dispositivos e unidades"));
        QCOMPARE(page->groupTitle(1), QStringLiteral("Locais de rede"));
        // content area of the frame starts at (168,136): header 1 y142..168, tiles y170..221 at x182 and x436, header 2 y225..251, tile y253..304
        const QRect h1 = page->groupHeaderRect(0), h2 = page->groupHeaderRect(1);
        QCOMPARE(h1, QRect(0, 6, 1262, 27));
        QCOMPARE(h2, QRect(0, 89, 1262, 27));
        const QRect c = page->tileRect(QStringLiteral("c")), cd = page->tileRect(QStringLiteral("d")), z = page->tileRect(QStringLiteral("z"));
        QCOMPARE(c, QRect(14, 34, 250, 52));
        QCOMPARE(cd, QRect(268, 34, 250, 52));      // pitch 254
        QCOMPARE(z, QRect(14, 117, 250, 52));
        QCOMPARE(h2.top() - c.bottom() - 1, 3);       // gap between the tile row and the next header
        QCOMPARE(c.top() - h1.bottom() - 1, 1);       // gap between header and tiles
        // usage bar: x238..426 (189) y189..201 (13) -> tile (56,19)
        QCOMPARE(page->barRect(QStringLiteral("c")), QRect(c.x() + 56, c.y() + 19, 189, 13));
        QVERIFY(page->barRect(QStringLiteral("d")).isEmpty());   // the CD has no bar
        QVERIFY(page->barRect(QStringLiteral("z")).isEmpty());   // disconnected network drive: no bar
    }
    void tilesWrapWhenTheViewIsNarrow() {
        show(true, QSize(520, 400));   // 14 + 2*254 > 520 - 14: one column fits? (520-14+4)/254 = 2
        QCOMPARE(page->tileRect(QStringLiteral("d")).x(), 268);
        page->resize(400, 400);
        QCoreApplication::processEvents();
        QCOMPARE(page->tileRect(QStringLiteral("d")).x(), 14);                         // one column: wraps
        QCOMPARE(page->tileRect(QStringLiteral("d")).y(), 34 + kPitchY);               // next row, vertical pitch 56 (A09 Tiles)
        QVERIFY(page->groupHeaderRect(1).top() > page->tileRect(QStringLiteral("d")).bottom());
    }

    // ---- pixels (dark): colours measured on pc-page-dark-*.png --------------------------------------------------------
    void darkPixelsMatchTheFrames() {
        show(true);
        const QImage img = grab();
        const QRect c = page->tileRect(QStringLiteral("c")), bar = page->barRect(QStringLiteral("c"));
        QCOMPARE(px(img, 700, 400), QColor(25, 25, 25));                       // page background
        // usage bar: border (188), fill (0,112,203) x239..395 = 157 px, track (230); rows y189 border, 190..200, 201 border
        QCOMPARE(px(img, bar.x(), bar.y() + 6), QColor(188, 188, 188));
        QCOMPARE(px(img, bar.x() - 1, bar.y() + 6), QColor(25, 25, 25));
        QCOMPARE(px(img, bar.x() + 1, bar.y() + 6), QColor(0, 112, 203));
        QCOMPARE(px(img, bar.x() + 157, bar.y() + 6), QColor(0, 112, 203));    // last fill px (x395)
        QCOMPARE(px(img, bar.x() + 158, bar.y() + 6), QColor(230, 230, 230));  // first track px (x396)
        QCOMPARE(px(img, bar.x() + 187, bar.y() + 6), QColor(230, 230, 230));
        QCOMPARE(px(img, bar.x() + 188, bar.y() + 6), QColor(188, 188, 188));  // right border (x426)
        QCOMPARE(px(img, bar.x() + 100, bar.y()), QColor(188, 188, 188));
        QCOMPARE(px(img, bar.x() + 100, bar.y() + 12), QColor(188, 188, 188));
        QCOMPARE(px(img, bar.x() + 100, bar.y() + 13), QColor(25, 25, 25));
        // no hover/selection: tile area is the background
        QCOMPARE(px(img, c.x() + 1, c.y() + 1), QColor(25, 25, 25));
        // texts: name (255,255,255) and the space text (222,222,222); chevron (161,161,161)
        const QRect nameInk = inkBox(img, QRect(c.x() + 56, c.y(), 190, 18), QColor(25, 25, 25));
        QVERIFY2(nameInk.isValid(), "name ink");
        QVERIFY2(std::abs(nameInk.top() - (c.y() + 5)) <= 1, qPrintable(QStringLiteral("name ink %1,%2 %3x%4 tile %5,%6").arg(nameInk.left()).arg(nameInk.top()).arg(nameInk.width()).arg(nameInk.height()).arg(c.x()).arg(c.y())));   // name cap top y175 for the tile at y170
        QVERIFY(std::abs(nameInk.left() - (c.x() + 57)) <= 1); // x239
        QVERIFY2(std::abs(nameInk.width() - 71) <= 4, qPrintable(QStringLiteral("name ink width %1 (Windows: 71)").arg(nameInk.width())));
        const QRect spaceInk = inkBox(img, QRect(c.x() + 56, c.y() + 33, 190, 18), QColor(25, 25, 25));
        QVERIFY2(spaceInk.isValid(), "space ink");
        QVERIFY(std::abs(spaceInk.top() - (c.y() + 36)) <= 1);  // y206
        QVERIFY2(std::abs(spaceInk.width() - 134) <= 6, qPrintable(QStringLiteral("space ink width %1 (Windows: 134)").arg(spaceInk.width())));
        // header: text at x190 (header x + 22), 15 px, cap top y149; chevron 11x6 at (174,152)
        const QRect h1 = page->groupHeaderRect(0);
        const QRect chev = inkBox(img, QRect(h1.x(), h1.y(), 20, 27), QColor(25, 25, 25), 30);
        QVERIFY(chev.isValid());
        QVERIFY2(std::abs(chev.left() - 6) <= 1 && std::abs(chev.top() - (h1.y() + 10)) <= 1, qPrintable(QStringLiteral("chevron at %1,%2").arg(chev.left()).arg(chev.top())));
        QVERIFY2(std::abs(chev.width() - 11) <= 1 && std::abs(chev.height() - 6) <= 1, qPrintable(QStringLiteral("chevron %1x%2").arg(chev.width()).arg(chev.height())));
        const QRect title = inkBox(img, QRect(h1.x() + 20, h1.y(), 400, 27), QColor(25, 25, 25));
        QVERIFY(std::abs(title.left() - 22) <= 1);
        QVERIFY(std::abs(title.top() - (h1.y() + 7)) <= 1);     // y149
        QVERIFY2(std::abs(title.width() - 155) <= 3, qPrintable(QStringLiteral("header text width %1 (Windows: 155)").arg(title.width())));
        // single-line tile (disconnected network): name baseline 21 -> cap top y265 for the tile at y253
        const QRect z = page->tileRect(QStringLiteral("z"));
        const QRect zInk = inkBox(img, QRect(z.x() + 56, z.y(), 190, 52), QColor(25, 25, 25));
        QVERIFY(std::abs(zInk.top() - (z.y() + 12)) <= 1);
        QVERIFY(zInk.bottom() < z.y() + 27);                    // only one line of text
        // CD: three lines (name y175, label y190, space y206) and no bar
        const QRect d = page->tileRect(QStringLiteral("d"));
        const QRect l2 = inkBox(img, QRect(d.x() + 56, d.y() + 19, 190, 13), QColor(25, 25, 25));
        QVERIFY(l2.isValid());
        QVERIFY(std::abs(l2.top() - (d.y() + 20)) <= 1);        // virtio-win ink y190
    }
    void hoverAndSelectionPixelsDark() {
        show(true);
        const QRect c = page->tileRect(QStringLiteral("c"));
        QTest::mouseMove(page->viewport(), QPoint(c.x() + 3, c.y() + 3));
        QTRY_COMPARE(page->hoveredId(), QStringLiteral("c"));
        QImage img = grab();
        QCOMPARE(px(img, c.x(), c.y()), QColor(77, 77, 77));                       // hover: fill (77,77,77) over x182..431, y170..221
        QCOMPARE(px(img, c.x() + 249, c.y() + 51), QColor(77, 77, 77));
        QCOMPARE(px(img, c.x() - 1, c.y()), QColor(25, 25, 25));
        QCOMPARE(px(img, c.x() + 250, c.y()), QColor(25, 25, 25));
        QCOMPARE(px(img, c.x(), c.y() + 52), QColor(25, 25, 25));
        clickTile(QStringLiteral("c"));
        img = grab();
        QCOMPARE(px(img, c.x(), c.y()), QColor(195, 195, 195));                    // selected: 1 px border (195,195,195), fill (80,80,80)
        QCOMPARE(px(img, c.x() + 249, c.y() + 51), QColor(195, 195, 195));
        QCOMPARE(px(img, c.x() + 249, c.y()), QColor(195, 195, 195));
        QCOMPARE(px(img, c.x() + 1, c.y() + 1), QColor(80, 80, 80));
        QTest::mouseMove(page->viewport(), QPoint(900, 400));
        QTRY_VERIFY(page->hoveredId().isEmpty());
        img = grab();
        QCOMPARE(px(img, c.x() + 1, c.y() + 1), QColor(80, 80, 80));               // selected, no hover: same fill
        // header hover: whole row (77,77,77), x168 -> right edge
        const QRect h1 = page->groupHeaderRect(0);
        QTest::mouseMove(page->viewport(), QPoint(1000, h1.y() + 5));
        QTRY_VERIFY(grab().width() > 0);
        QTest::qWait(30);
        img = grab();
        QCOMPARE(px(img, 700, h1.y() + 2), QColor(77, 77, 77));
        QCOMPARE(px(img, 1261, h1.y() + 26), QColor(77, 77, 77));
        QCOMPARE(px(img, 700, h1.y() + 27), QColor(25, 25, 25));
        QCOMPARE(px(img, 700, h1.y() - 1), QColor(25, 25, 25));
    }
    void focusWithoutSelectionIsAOnePixelRing() {
        show(true);
        page->setCurrentId(QStringLiteral("c"), false);   // current, not selected (frame pc-page-dark-after-deselect)
        page->activateWindow();
        page->setFocus();
        QTRY_VERIFY(page->hasFocus());
        QVERIFY(page->selectedIds().isEmpty());
        const QRect c = page->tileRect(QStringLiteral("c"));
        const QImage img = grab();
        QCOMPARE(px(img, c.x(), c.y()), QColor(255, 255, 255));
        QCOMPARE(px(img, c.x() + 249, c.y() + 51), QColor(255, 255, 255));
        QCOMPARE(px(img, c.x() + 1, c.y() + 1), QColor(25, 25, 25));   // no fill
    }

    // ---- pixels (light) ----------------------------------------------------------------------------------------------
    void lightPixelsMatchTheFrames() {
        show(false);
        QImage img = grab();
        const QRect c = page->tileRect(QStringLiteral("c")), bar = page->barRect(QStringLiteral("c"));
        QCOMPARE(px(img, 700, 400), QColor(255, 255, 255));
        QCOMPARE(px(img, bar.x() + 1, bar.y() + 6), QColor(0, 112, 203));          // same bar colours in both themes
        QCOMPARE(px(img, bar.x() + 158, bar.y() + 6), QColor(230, 230, 230));
        QCOMPARE(px(img, bar.x(), bar.y() + 6), QColor(188, 188, 188));
        const QRect h1 = page->groupHeaderRect(0);
        const QRect title = inkBox(img, QRect(h1.x() + 20, h1.y(), 400, 27), QColor(255, 255, 255));
        // header text is the dark blue (30,50,135) in the light theme
        QColor darkest(255, 255, 255);
        for(int y = title.top(); y <= title.bottom(); ++y) for(int x = title.left(); x <= title.right(); ++x) {
            const QColor p = px(img, x, y);
            if(p.lightness() < darkest.lightness()) darkest = p;
        }
        QVERIFY2(std::abs(darkest.red() - 30) <= 2 && std::abs(darkest.green() - 50) <= 2 && std::abs(darkest.blue() - 135) <= 2, qPrintable(darkest.name()));   // (30,50,135) +-2: antialiasing
        QTest::mouseMove(page->viewport(), QPoint(c.x() + 3, c.y() + 3));
        QTRY_COMPARE(page->hoveredId(), QStringLiteral("c"));
        img = grab();
        QCOMPARE(px(img, c.x(), c.y()), QColor(229, 243, 255));                    // hover
        clickTile(QStringLiteral("c"));
        img = grab();
        QCOMPARE(px(img, c.x(), c.y()), QColor(0, 0, 0));                          // selected: black border
        QCOMPARE(px(img, c.x() + 10, c.y()), QColor(0, 0, 0));
        QCOMPARE(px(img, c.x() + 1, c.y() + 1), QColor(204, 232, 255));            // fill (204,232,255)
        // space text colour (109,109,109)
        const QRect sp = inkBox(img, QRect(c.x() + 56, c.y() + 33, 190, 18), QColor(204, 232, 255));
        QColor dk(255, 255, 255);
        for(int y = sp.top(); y <= sp.bottom(); ++y) for(int x = sp.left(); x <= sp.right(); ++x) {
            const QColor p = px(img, x, y);
            if(p.lightness() < dk.lightness()) dk = p;
        }
        QCOMPARE(dk, QColor(109, 109, 109));
    }
    void darkSecondaryTextIs222() {
        show(true);
        const QImage img = grab();
        const QRect c = page->tileRect(QStringLiteral("c"));
        const QRect sp = inkBox(img, QRect(c.x() + 56, c.y() + 33, 190, 18), QColor(25, 25, 25));
        QColor lt(0, 0, 0);
        for(int y = sp.top(); y <= sp.bottom(); ++y) for(int x = sp.left(); x <= sp.right(); ++x) {
            const QColor p = px(img, x, y);
            if(p.lightness() > lt.lightness()) lt = p;
        }
        QCOMPARE(lt, QColor(222, 222, 222));
    }

    // ---- content of tiles ---------------------------------------------------------------------------------------------
    void unitsWithoutCapacityHaveNoBarAndNoSpaceText() {
        show(true);
        // a mounted unit without capacity data, an unmounted removable one, a connected network drive with capacity
        ExplorerDriveEntry unk = make(QStringLiteral("u"), QStringLiteral("SEM CAPACIDADE"), ExplorerDriveEntry::Removable, 0, 0);
        ExplorerDriveEntry unm = make(QStringLiteral("m"), QStringLiteral("NAO MONTADO"), ExplorerDriveEntry::Removable, 0, 0, false);
        ExplorerDriveEntry net = make(QStringLiteral("n"), QStringLiteral("share (\\\\srv)"), ExplorerDriveEntry::Network, 100, 0.5);
        source->list << unk << unm << net;
        Q_EMIT source->changed();
        QVERIFY(page->barRect(QStringLiteral("u")).isEmpty());
        QVERIFY(page->barRect(QStringLiteral("m")).isEmpty());
        QVERIFY(!page->barRect(QStringLiteral("n")).isEmpty());
        QCOMPARE(page->groupCount(), 2);
        QVERIFY(page->tileRect(QStringLiteral("n")).top() > page->groupHeaderRect(1).bottom());   // network drives live in "Locais de rede"
        QVERIFY(page->tileRect(QStringLiteral("u")).top() < page->groupHeaderRect(1).top());
        QCOMPARE(source->openCalls, 0);                 // nothing is mounted by showing the page
    }
    void aNearlyFullUnitUsesTheCriticalColour() {
        show(true);
        source->list << make(QStringLiteral("f"), QStringLiteral("CHEIO"), ExplorerDriveEntry::Removable, 10, 0.95);
        Q_EMIT source->changed();
        const QRect bar = page->barRect(QStringLiteral("f"));
        const QImage img = grab();
        QCOMPARE(px(img, bar.x() + 2, bar.y() + 6), QColor(218, 38, 38));   // UNMEASURED red of Windows (>= 90 % used); documented as such
    }

    // ---- selection and keyboard ---------------------------------------------------------------------------------------
    void clickCtrlShiftAndBackgroundBehaveLikeTheExplorer() {
        show(true);
        QCOMPARE(page->statusText(), QStringLiteral("3 itens"));
        QCOMPARE(page->selectionStatusText(), QString());
        clickTile(QStringLiteral("c"));
        QCOMPARE(page->selectedIds(), QStringList{QStringLiteral("c")});
        QCOMPARE(page->selectionStatusText(), QStringLiteral("1 item selecionado"));
        clickTile(QStringLiteral("z"), Qt::ControlModifier);
        QCOMPARE(page->selectedIds().size(), 2);
        QCOMPARE(page->selectionStatusText(), QStringLiteral("2 itens selecionados"));
        clickTile(QStringLiteral("z"), Qt::ControlModifier);
        QCOMPARE(page->selectedIds(), QStringList{QStringLiteral("c")});
        clickTile(QStringLiteral("c"));
        clickTile(QStringLiteral("z"), Qt::ShiftModifier);                     // range from the anchor in display order c, d, z
        QCOMPARE(page->selectedIds().size(), 3);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(900, 500));
        QVERIFY(page->selectedIds().isEmpty());                                 // empty area clears the selection
        QCOMPARE(page->currentId(), QStringLiteral("z"));                       // the focus ring stays
    }
    void keyboardNavigationAndOpen() {
        show(true);
        QSignalSpy opened(page, &ExplorerComputerPage::openRequested);
        page->setFocus();
        QTest::keyClick(page, Qt::Key_Down);
        QCOMPARE(page->currentId(), QStringLiteral("c"));                       // no current yet: the first tile
        QTest::keyClick(page, Qt::Key_Right);
        QCOMPARE(page->currentId(), QStringLiteral("d"));
        QTest::keyClick(page, Qt::Key_Left);
        QCOMPARE(page->currentId(), QStringLiteral("c"));
        QTest::keyClick(page, Qt::Key_Down);
        QCOMPARE(page->currentId(), QStringLiteral("z"));                       // next group, same column
        QTest::keyClick(page, Qt::Key_Up);
        QCOMPARE(page->currentId(), QStringLiteral("c"));
        QTest::keyClick(page, Qt::Key_End);
        QCOMPARE(page->currentId(), QStringLiteral("z"));
        QTest::keyClick(page, Qt::Key_Home);
        QCOMPARE(page->currentId(), QStringLiteral("c"));
        QTest::keyClick(page, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(page->selectedIds().size(), 3);
        QTest::keyClick(page, Qt::Key_Escape);
        QVERIFY(page->selectedIds().isEmpty());
        QTest::keyClick(page, Qt::Key_Return);                                  // nothing is selected: Enter opens nothing
        QCOMPARE(opened.size(), 0);
        QTest::keyClick(page, Qt::Key_Home);
        QTest::keyClick(page, Qt::Key_Return);                                  // Enter opens the current tile
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.at(0).at(0).toString(), QStringLiteral("file:///tmp/p8c/c"));
        QCOMPARE(opened.at(0).at(1).toInt(), int(ExplorerComputerPage::OpenTarget::Here));
        QTest::keyClick(page, Qt::Key_U);                                       // type-ahead: "U" -> Unidade de CD
        QCOMPARE(page->currentId(), QStringLiteral("d"));
    }

    // ---- opening and mounting ------------------------------------------------------------------------------------------
    void doubleClickOpensMountedWithoutTouchingTheSource() {
        show(true);
        QSignalSpy opened(page, &ExplorerComputerPage::openRequested);
        QTest::mouseDClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->tileRect(QStringLiteral("c")).center());
        QCOMPARE(opened.size(), 1);
        QCOMPARE(source->openCalls, 0);
    }
    void mountingHappensOnlyOnTheUsersClick() {
        show(true);
        ExplorerDriveEntry usb = make(QStringLiteral("usb"), QStringLiteral("KINGSTON"), ExplorerDriveEntry::Removable, 0, 0, false);
        source->list << usb;
        Q_EMIT source->changed();
        page->refresh();
        QTest::qWait(20);
        QCOMPARE(source->openCalls, 0);                                        // showing, refreshing: no mount
        QSignalSpy opened(page, &ExplorerComputerPage::openRequested);
        source->openAsync = true;
        QTest::mouseDClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->tileRect(QStringLiteral("usb")).center());
        QTest::mouseDClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->tileRect(QStringLiteral("usb")).center());
        QCOMPARE(source->openCalls, 1);                                        // a second click while the mount runs does nothing
        QCOMPARE(opened.size(), 0);
        source->pending();
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.at(0).at(0).toString(), QStringLiteral("file:///tmp/p8c-mnt/usb"));
    }
    void aFailedMountReportsAndStaysOnThePage() {
        show(true);
        source->list << make(QStringLiteral("bad"), QStringLiteral("RUIM"), ExplorerDriveEntry::Removable, 0, 0, false);
        Q_EMIT source->changed();
        source->openSucceeds = false;
        QSignalSpy opened(page, &ExplorerComputerPage::openRequested);
        QSignalSpy errors(page, &ExplorerComputerPage::errorOccurred);
        page->openEntry(QStringLiteral("bad"));
        QCOMPARE(opened.size(), 0);
        QCOMPARE(errors.size(), 1);
        QCOMPARE(page->lastOpenError(), QStringLiteral("Falha simulada ao montar"));
        page->openEntry(QStringLiteral("bad"));                                // can be tried again
        QCOMPARE(source->openCalls, 2);
    }
    // review B/(i): libfm's MountOperation(true) already shows its own error dialog (and nothing when the user cancels the password):
    // an EMPTY error from the source means "already reported or cancelled": the page must neither open a second dialog nor warn.
    void aMountTheSourceAlreadyReportedOrTheUserCancelledIsSilent() {
        show(true);
        source->list << make(QStringLiteral("bad"), QStringLiteral("RUIM"), ExplorerDriveEntry::Removable, 0, 0, false);
        Q_EMIT source->changed();
        source->openSucceeds = false;
        source->failMessage.clear();
        QSignalSpy opened(page, &ExplorerComputerPage::openRequested);
        QSignalSpy errors(page, &ExplorerComputerPage::errorOccurred);
        page->openEntry(QStringLiteral("bad"));
        QCOMPARE(source->openCalls, 1);
        QCOMPARE(opened.size(), 0);
        QCOMPARE(errors.size(), 0);                                            // no second dialog, no spurious warning on cancel
        QVERIFY(page->lastOpenError().isEmpty());
        QVERIFY(!page->viewport()->testAttribute(Qt::WA_SetCursor));            // the busy cursor is gone
        source->failMessage = QStringLiteral("A unidade não está mais disponível.");   // a failure nobody reported: still shown, once
        page->openEntry(QStringLiteral("bad"));
        QCOMPARE(errors.size(), 1);
    }
    // review B/(ii): a mount finishing after the tab left the page must not navigate (it hijacked the tab) nor complain
    void aMountFinishingAfterThePageWasLeftDoesNotNavigate() {
        show(true);
        for(const char* id : {"usb1", "usb2", "usb3"}) source->list << make(QString::fromLatin1(id), QStringLiteral("KINGSTON"), ExplorerDriveEntry::Removable, 0, 0, false);
        Q_EMIT source->changed();
        source->openAsync = true;
        QSignalSpy opened(page, &ExplorerComputerPage::openRequested);
        QSignalSpy errors(page, &ExplorerComputerPage::errorOccurred);
        page->openEntry(QStringLiteral("usb1"));
        QCOMPARE(source->openCalls, 1);
        page->setActive(false);                                                // what TabPage::leaveComputer does
        QVERIFY(!page->isActive());
        source->pending();                                                     // the mount ends while the tab shows a folder
        QCOMPARE(opened.size(), 0);
        QCOMPARE(errors.size(), 0);
        // a failure after leaving is silent too
        source->openSucceeds = false;
        page->setActive(true);
        page->openEntry(QStringLiteral("usb2"));
        page->setActive(false);
        source->pending();
        QCOMPARE(errors.size(), 0);
        // coming back, a new open of a not yet mounted entry works normally
        source->openSucceeds = true;
        page->setActive(true);
        page->openEntry(QStringLiteral("usb3"));
        source->pending();
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.at(0).at(0).toString(), QStringLiteral("file:///tmp/p8c-mnt/usb3"));
    }
    // review B/(v): the source is told when the page is left / shown again
    void theSourceIsToldWhenThePageBecomesInactiveAndActive() {
        show(true);
        page->setActive(false);
        page->setActive(false);   // idempotent
        page->setActive(true);
        QCOMPARE(source->activeCalls, (QList<bool>{false, true}));
    }
    // review B/(vi): a mounted entry whose capacity is unknown (total 0 / free -1) shows NO "0 bytes" in the Details mode
    void detailsModeShowsSizesOnlyForARealCapacity() {
        ExplorerDriveEntry empty = make(QStringLiteral("e0"), QStringLiteral("Vazio"), ExplorerDriveEntry::Fixed, 0, 0);
        empty.total = 0; empty.free = 0;
        ExplorerDriveEntry unknown = make(QStringLiteral("e1"), QStringLiteral("Sem dado"), ExplorerDriveEntry::Fixed, 0, 0);
        unknown.total = 1000; unknown.free = -1;
        QVERIFY(!empty.hasCapacity() && !unknown.hasCapacity());
        QVERIFY(source->list.first().hasCapacity());                           // Windows (C:)
        QVERIFY(source->list.at(1).hasCapacity());                             // the CD: 0 bytes free of 836 MB is a real capacity
        QVERIFY(!source->list.at(2).hasCapacity());                            // disconnected network drive
        source->list << empty << unknown;
        Q_EMIT source->changed();
        show(true);
        QVERIFY(page->setModeId("details"));
        const QImage img = grab();
        const QColor bg = px(img, 5, 600);
        for(const QString& id : {QStringLiteral("e0"), QStringLiteral("e1")}) {
            const QRect r = page->tileRect(id);
            QVERIFY(!r.isEmpty());
            const int cx = r.x() - kLeftMargin;
            // the "Tamanho Total" and "Espaço livre" columns (159/359/487/615 in the frame) hold no ink
            const QRect ink = inkBox(img, QRect(cx + 360, r.y(), 255, r.height()), bg);
            QVERIFY2(ink.isNull(), qPrintable(id + QStringLiteral(": ink in the size columns ") + QString::number(ink.width()) + QLatin1Char('x') + QString::number(ink.height())));
        }
        const QRect c = page->tileRect(QStringLiteral("c"));
        QVERIFY(!inkBox(img, QRect(c.x() - kLeftMargin + 360, c.y(), 255, c.height()), bg).isNull());   // the real drive does
    }
    // review B/(viii): two volumes with the same UUID (btrfs subvolumes, cloned disks) must not share an id
    void volumeIdsAreUniqueWhenKeysCollide() {
        QCOMPARE(explorerDedupeIds({QStringLiteral("vol:a"), QStringLiteral("vol:b"), QStringLiteral("vol:a"), QStringLiteral("vol:a")}),
                 (QStringList{QStringLiteral("vol:a"), QStringLiteral("vol:b"), QStringLiteral("vol:a#2"), QStringLiteral("vol:a#3")}));
        // a suffixed id never lands on another real key
        const QStringList ids = explorerDedupeIds({QStringLiteral("vol:a"), QStringLiteral("vol:a"), QStringLiteral("vol:a#2")});
        QCOMPARE(QSet<QString>(ids.cbegin(), ids.cend()).size(), 3);
        QCOMPARE(ids.first(), QStringLiteral("vol:a"));
        QCOMPARE(explorerDedupeIds({}), QStringList());
    }
    // review B/(iv)+(v): the GIO source pauses its monitor handlers when the tab leaves the page, and never repeats a capacity query that is
    // already running or cached. Host-independent: only the handler state and the query counters of the always-present root are asserted.
    void theGioSourcePausesItsListenersAndDeduplicatesCapacityQueries() {
        ExplorerGioComputerSource gio;
        QVERIFY(gio.listening());
        const int rootQueries = gio.queriesStarted(QStringLiteral("root"));
        QVERIFY(rootQueries >= 1);
        for(int i = 0; i < 5; ++i) gio.rescan();                              // scans while the first query is still running
        QCOMPARE(gio.queriesStarted(QStringLiteral("root")), rootQueries);
        gio.setActive(false);
        QVERIFY(!gio.listening());
        gio.setActive(false);
        QVERIFY(!gio.listening());
        gio.setActive(true);
        QVERIFY(gio.listening());
        QCOMPARE(gio.queriesStarted(QStringLiteral("root")), rootQueries);    // the capacity is cached: coming back asks nothing again
        gio.setActive(false);
        QSignalSpy changes(&gio, &ExplorerComputerSource::changed);
        QTest::qWait(400);
        QCOMPARE(changes.size(), 0);                                           // an inactive source reports nothing
    }
    void middleClickAndMenuTargetsOpenInOtherPlaces() {
        show(true);
        QSignalSpy opened(page, &ExplorerComputerPage::openRequested);
        clickTile(QStringLiteral("c"), Qt::NoModifier, Qt::MiddleButton);
        QCOMPARE(opened.last().at(1).toInt(), int(ExplorerComputerPage::OpenTarget::NewTab));
        QMenu* m = page->buildContextMenu(QStringLiteral("c"));
        m->actions().at(2)->trigger();                                          // "Abrir em nova janela"
        QCOMPARE(opened.last().at(1).toInt(), int(ExplorerComputerPage::OpenTarget::NewWindow));
        delete m;
    }

    // ---- live updates ---------------------------------------------------------------------------------------------------
    void theListFollowsVolumeChangesAndDropsTheSelectionOfRemovedOnes() {
        show(true);
        clickTile(QStringLiteral("d"));
        QCOMPARE(page->itemCount(), 3);
        ExplorerDriveEntry usb = make(QStringLiteral("usb"), QStringLiteral("SAMSUNG"), ExplorerDriveEntry::Removable, 232.9, 0.1);
        source->list << usb;
        Q_EMIT source->changed();
        QCOMPARE(page->itemCount(), 4);
        QCOMPARE(page->statusText(), QStringLiteral("4 itens"));
        QVERIFY(!page->tileRect(QStringLiteral("usb")).isEmpty());
        source->list.removeAt(1);                                              // the CD disappears
        Q_EMIT source->changed();
        QCOMPARE(page->itemCount(), 3);
        QVERIFY(page->selectedIds().isEmpty());
        QVERIFY(page->tileRect(QStringLiteral("d")).isEmpty());
        // growing usage changes the bar live
        const QRect bar = page->barRect(QStringLiteral("usb"));
        QImage before = grab();
        for(auto& e : source->list) if(e.id == QLatin1String("usb")) e.free = e.total / 20;
        Q_EMIT source->changed();
        QImage after = grab();
        QVERIFY(before != after);
        QCOMPARE(px(after, bar.x() + 2, bar.y() + 6), QColor(218, 38, 38));    // now 95 % used
    }
    void refreshAsksTheSourceAndNeverMounts() {
        show(true);
        page->refresh();
        QCOMPARE(source->refreshCalls, 1);
        QCOMPARE(source->openCalls, 0);
    }
    void emptyStateAndNoMatch() {
        show(true);
        source->list.clear();
        Q_EMIT source->changed();
        QCOMPARE(page->itemCount(), 0);
        QCOMPARE(page->groupCount(), 0);
        QCOMPARE(page->statusText(), QStringLiteral("0 itens"));
        const QImage img = grab();
        QVERIFY(inkBox(img, QRect(0, 20, 1262, 80), QColor(25, 25, 25)).isValid());   // the empty message is painted
        source->list = windowsFixture();
        Q_EMIT source->changed();
        page->setFilter(QStringLiteral("zzzz"));
        QCOMPARE(page->itemCount(), 0);
        QVERIFY(inkBox(grab(), QRect(0, 20, 1262, 80), QColor(25, 25, 25)).isValid());
        page->setFilter(QString());
        QCOMPARE(page->itemCount(), 3);
    }

    // ---- search ---------------------------------------------------------------------------------------------------------
    void theSearchFiltersTheTilesByNameIgnoringCaseAndAccents() {
        show(true);
        source->list << make(QStringLiteral("x"), QStringLiteral("Ação"), ExplorerDriveEntry::Removable, 10, 0.1);
        Q_EMIT source->changed();
        page->setFilter(QStringLiteral("WIND"));
        QCOMPARE(page->visibleIds(), QStringList{QStringLiteral("c")});
        QCOMPARE(page->statusText(), QStringLiteral("1 item"));
        page->setFilter(QStringLiteral("acao"));
        QCOMPARE(page->visibleIds(), QStringList{QStringLiteral("x")});
        page->setFilter(QStringLiteral("virtio"));                             // the disc label counts
        QCOMPARE(page->visibleIds(), QStringList{QStringLiteral("d")});
        page->setFilter(QStringLiteral("rede"));                               // no match on group titles
        QCOMPARE(page->itemCount(), 0);
        page->setFilter(QString());
        QCOMPARE(page->itemCount(), 4);
    }

    // ---- groups ---------------------------------------------------------------------------------------------------------
    void theChevronCollapsesAGroup() {
        show(true);
        const QRect h1 = page->groupHeaderRect(0);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(h1.x() + 11, h1.y() + 13));
        QVERIFY(page->isGroupCollapsed(0));
        QVERIFY(page->tileRect(QStringLiteral("c")).isEmpty());
        QVERIFY(page->groupHeaderRect(1).top() < 89);                           // the next group moves up
        QCOMPARE(page->statusText(), QStringLiteral("3 itens"));                // the count is of the folder, not of what is expanded
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(h1.x() + 11, h1.y() + 13));
        QVERIFY(!page->isGroupCollapsed(0));
        QCOMPARE(page->tileRect(QStringLiteral("c")), QRect(14, 34, 250, 52));
        QCOMPARE(page->groupHeaderRect(1).top(), 89);
    }
    void groupingCanBeSwitchedOff() {
        show(true);
        page->setGrouped(false);
        QCOMPARE(page->groupCount(), 1);
        QVERIFY(page->groupHeaderRect(0).isEmpty());
        QCOMPARE(page->itemCount(), 3);
        page->setGrouped(true);
        QCOMPARE(page->groupCount(), 2);
    }
    void sortingKeepsTheSystemUnitFirstByName() {
        show(true);
        QCOMPARE(page->visibleIds(), (QStringList{QStringLiteral("c"), QStringLiteral("d"), QStringLiteral("z")}));
        source->list << make(QStringLiteral("a"), QStringLiteral("ABC"), ExplorerDriveEntry::Fixed, 500, 0.3);
        Q_EMIT source->changed();
        QCOMPARE(page->visibleIds().first(), QStringLiteral("c"));            // the system unit first, then by name
        page->setSort(ExplorerComputerPage::Sort::TotalSize, Qt::DescendingOrder);
        QCOMPARE(page->visibleIds().first(), QStringLiteral("a"));
    }

    // W7R-09: one access key per row in the menus of This PC (drive, unmounted/network drive, empty area), in pt-BR and in English.
    // "Abrir em nova jan&ela" and "&Ejetar", "&Abrir" and "Fixar no &Acesso rápido", "&Desafixar" and "&Desconectar-se" shared a letter.
    static void keyClashes(QMenu* m, const QString& where, QStringList& report, int& menus) {
        ++menus;
        QHash<QChar, QString> seen;
        for(QAction* a : m->actions()) {
            if(a->isSeparator()) continue;
            const QString t = a->text();
            for(int i = 0; i + 1 < t.size(); ++i) {
                if(t.at(i) != QLatin1Char('&')) continue;
                if(t.at(i + 1) == QLatin1Char('&')) { ++i; continue; }
                const QChar k = QString(t.at(i + 1)).normalized(QString::NormalizationForm_D).at(0).toLower();
                if(seen.contains(k)) report << QStringLiteral("%1: '%2' in \"%3\" and \"%4\"").arg(where).arg(k).arg(seen.value(k), t);
                else seen.insert(k, t);
                break;
            }
            if(a->menu()) keyClashes(a->menu(), where + QLatin1Char('/') + t, report, menus);
        }
    }
    void accessKeysAreUniqueInTheComputerMenus() {
        show(true);
        page->togglePin = [](const QString&) {};
        page->showProperties = [](const QString&) {};
        QStringList report; int menus = 0;
        for(const QString& locale : {QString(), QStringLiteral("en")}) {
            AppCatalogue catalogue(locale);
            QVERIFY2(catalogue.ok(), qPrintable(locale));
            for(const bool pinned : {false, true}) {
                page->isPinned = [pinned](const QString&) { return pinned; };
                for(const QString& id : {QStringLiteral("c"), QStringLiteral("d"), QStringLiteral("z"), QString()}) {
                    QMenu* m = page->buildContextMenu(id);
                    keyClashes(m, QStringLiteral("%1 %2%3").arg(locale.isEmpty() ? QStringLiteral("pt_BR") : locale, id.isEmpty() ? QStringLiteral("background") : id, pinned ? QStringLiteral(" pinned") : QString()), report, menus);
                    delete m;
                }
            }
        }
        QVERIFY2(menus >= 24, qPrintable(QString::number(menus)));
        report.removeDuplicates();
        QVERIFY2(report.isEmpty(), qPrintable(QStringLiteral("repeated access keys:\n") + report.join(QLatin1Char('\n'))));
    }

    // ---- context menus (texts measured: REPORT 4.3 / scenes pcbg, pc-c, pc-cd, pc-net; per-kind order: tst_volumemenu) ---------------
    void contextMenusUseTheMeasuredTextsAndOmitWhatLinuxCannotDo() {
        show(true);
        page->togglePin = [](const QString&) {};
        page->showProperties = [](const QString&) {};
        page->isPinned = [](const QString&) { return false; };
        const QString more = QStringLiteral("Mostrar mais opções");
        const bool classic = ExplorerContextMenu::classicEnabled();
        {
            QMenu* m = page->buildContextMenu(QStringLiteral("c"), false);
            QStringList got = menuTexts(m);
            got.removeAll(QString());   // the icon row
            QCOMPARE(got, (QStringList{QStringLiteral("Abrir"), QStringLiteral("Abrir em nova guia"), QStringLiteral("Abrir em nova janela"),
                                       QStringLiteral("Fixar no Acesso rápido"), QStringLiteral("Propriedades"), QStringLiteral("-"), more}));
            QVERIFY(m->findChild<QAction*>(QStringLiteral("explorerComputerOpen"))->font().bold());   // default entry in bold
            delete m;
        }
        {
            QMenu* m = page->buildContextMenu(QStringLiteral("d"), false);
            QStringList got = menuTexts(m);
            got.removeAll(QString());
            QCOMPARE(got, (QStringList{QStringLiteral("Abrir"), QStringLiteral("Abrir em nova guia"), QStringLiteral("Abrir em nova janela"), QStringLiteral("Ejetar"),
                                       QStringLiteral("Fixar no Acesso rápido"), QStringLiteral("Propriedades"), QStringLiteral("-"), more}));
            m->findChild<QAction*>(QStringLiteral("explorerComputerEject"))->trigger();
            QCOMPARE(source->lastEjected, QStringLiteral("d"));
            delete m;
        }
        {
            QMenu* m = page->buildContextMenu(QStringLiteral("z"), false);            // not mounted: no pin
            QStringList got = menuTexts(m);
            got.removeAll(QString());
            QCOMPARE(got, (QStringList{QStringLiteral("Abrir"), QStringLiteral("Abrir em nova guia"), QStringLiteral("Abrir em nova janela"),
                                       QStringLiteral("Desconectar-se"), QStringLiteral("-"), more}));
            delete m;
        }
        Q_UNUSED(classic);
        {
            QMenu* m = page->buildContextMenu(QString(), false);
            QCOMPARE(menuTexts(m), (QStringList{QStringLiteral("Exibir"), QStringLiteral("Classificar por"), QStringLiteral("Agrupar por"), QStringLiteral("-"),
                                                QStringLiteral("Adicionar um local de rede"), QStringLiteral("-"), more}));
            delete m;
        }
        {
            QMenu* m = page->buildContextMenu(QString(), true);
            QCOMPARE(menuTexts(m), (QStringList{QStringLiteral("Exibir"), QStringLiteral("Classificar por"), QStringLiteral("Agrupar por"),
                                                QStringLiteral("Atualizar"), QStringLiteral("-"), QStringLiteral("Colar"), QStringLiteral("-"),
                                                QStringLiteral("Adicionar um local de rede")}));
            QVERIFY(m->actions().at(0)->menu() && m->actions().at(1)->menu() && m->actions().at(2)->menu());
            QVERIFY(!m->actions().at(5)->isEnabled());                          // Paste is disabled in the reference
            bool added = false;
            page->addNetworkLocation = [&] { added = true; };
            m->actions().last()->trigger();
            QVERIFY(added);
            m->actions().at(3)->trigger();                                      // Refresh
            QCOMPARE(source->refreshCalls, 1);
            // View lists the eight modes of the View menu with the current one checked
            const auto view = m->actions().at(0)->menu()->actions();
            QCOMPARE(view.size(), 8);
            QVERIFY(view.at(6)->isChecked());                                   // Blocos
            view.at(5)->trigger();                                              // Details
            QCOMPARE(page->mode(), ExplorerComputerPage::Mode::Details);
            delete m;
        }
    }
    void aMountedDriveHasCopiarInTheIconRowOfTheModernMenuAndNoRename() {
        // docs/fidelity/context-menu-modern-reference.md 2.1: a drive has Copiar + Renomear in the row; an entry without a block device has no
        // label to rename, so only Copiar exists. The classic layout has no row.
        show(true);
        page->togglePin = [](const QString&) {};
        page->showProperties = [](const QString&) {};
        page->isPinned = [](const QString&) { return false; };
        QMenu* m = page->buildContextMenu(QStringLiteral("d"));
        QMetaObject::invokeMethod(m, "aboutToShow");
        QWidget* bar = nullptr;
        for(auto* a : m->actions()) if(auto* wa = qobject_cast<QWidgetAction*>(a); wa && wa->defaultWidget() && wa->defaultWidget()->objectName() == QStringLiteral("explorerMenuActionBar")) bar = wa->defaultWidget();
        if(ExplorerContextMenu::classicEnabled()) { QVERIFY(!bar); delete m; return; }
        QVERIFY(bar);
        QStringList names; for(auto* b : bar->findChildren<QToolButton*>()) names << b->objectName();
        QCOMPARE(names, QStringList{QStringLiteral("menuCopy")});
        QCOMPARE(bar->findChild<QToolButton*>()->toolTip(), QStringLiteral("Copiar (Ctrl+C)"));
        QApplication::clipboard()->clear();
        bar->findChild<QToolButton*>()->click();
        QVERIFY(QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasUrls());
        QApplication::clipboard()->clear();
        delete m;
        // the menu of the empty area and of a drive that is not mounted have no row
        for(const QString& id : {QString(), QStringLiteral("z")}) {
            QMenu* other = page->buildContextMenu(id);
            QMetaObject::invokeMethod(other, "aboutToShow");
            for(auto* a : other->actions()) QVERIFY(!(qobject_cast<QWidgetAction*>(a)));
            delete other;
        }
    }
    void theClassicMenuStyleIsApplied() {
        show(true);
        QMenu* m = page->buildContextMenu(QStringLiteral("c"));
        if(ExplorerContextMenu::classicEnabled()) QVERIFY(!m->styleSheet().isEmpty());
        delete m;
    }

    // ---- view modes -----------------------------------------------------------------------------------------------------
    void everyModeLaysOutInsideTheViewWithoutOverlap() {
        show(true);
        for(const char* id : {"xl", "l", "m", "s", "list", "details", "tiles", "content"}) {
            QVERIFY2(page->setModeId(id), id);
            QCOMPARE(QByteArray(page->currentModeId()), QByteArray(id));
            QRect prev;
            QList<QRect> rects;
            for(const QString& tile : page->visibleIds()) {
                const QRect r = page->tileRect(tile);
                QVERIFY2(r.isValid() && !r.isEmpty(), id);
                for(const QRect& o : std::as_const(rects)) QVERIFY2(!o.intersects(r.adjusted(0, QByteArray(id) == "content" ? 1 : 0, 0, 0)), id);   // Content rows share one border line
                rects << r;
            }
            const QImage img = grab();   // paints without crashing, text inside the cells
            QVERIFY2(inkBox(img, QRect(0, 0, 1262, 684), QColor(25, 25, 25)).isValid(), id);
        }
        QVERIFY(!page->setModeId("nonexistent"));
    }
    void detailsHasTheMeasuredColumns() {
        show(true);
        page->setModeId("details");
        const QImage img = grab();
        // column header y136..160 (25 px) over the page; titles Name | Type | Total Size | Free space, dividers at content x 159, 359, 487, 615
        const QRect header = inkBox(img, QRect(0, 0, 800, 25), QColor(25, 25, 25), 30);
        QVERIFY(header.isValid());
        QVERIFY(header.width() > 400);
        const QRect c = page->tileRect(QStringLiteral("c"));
        QCOMPARE(c.height(), 24);
        QCOMPARE(c.width(), 598);
        QCOMPARE(c.y(), 25 + 6 + 27 + 1);                                       // y195 - 136 = 59 + ... frame: first row y195 (content y 59 + 0)
        QCOMPARE(page->tileRect(QStringLiteral("d")).y() - c.y(), 28);          // row pitch 28
    }
    void listPutsTheGroupsSideBySide() {
        show(true);
        page->setModeId("list");
        // frame pc-page-dark-mode-lista: both headers on the same row, the second 252 px to the right (x442 vs x190)
        QCOMPARE(page->groupHeaderRect(1).top(), page->groupHeaderRect(0).top());
        QCOMPARE(page->groupHeaderRect(1).left() - page->groupHeaderRect(0).left(), 252);
        QCOMPARE(page->tileRect(QStringLiteral("c")).size(), QSize(252, 32));
    }
    void contentModeShowsTheBarAndTheFileSystem() {
        show(true);
        page->setModeId("content");
        const QRect bar = page->barRect(QStringLiteral("c"));
        QCOMPARE(bar.size(), QSize(588, 13));                                   // frame: x254..841, y199..211
        const QRect c = page->tileRect(QStringLiteral("c"));
        QCOMPARE(c.height(), 49);
        QCOMPARE(page->tileRect(QStringLiteral("d")).y() - c.y(), 48);
        const QImage img = grab();
        QCOMPARE(px(img, bar.x() + 1, bar.y() + 6), QColor(0, 112, 203));
        QCOMPARE(px(img, bar.x() + 492, bar.y() + 6), QColor(0, 112, 203));     // frame: fill x255..746 = 492 px
        QCOMPARE(px(img, bar.x() + 493, bar.y() + 6), QColor(230, 230, 230));
    }
    void iconModesHaveTheMeasuredCellSizes() {
        show(true);
        // focus rings of pc-page-dark-mode-*: XL 271x276, L 105x116 (one text line), M 74x83 ("Windows (C:)" wraps to two lines)
        page->setModeId("xl");
        QCOMPARE(page->tileRect(QStringLiteral("c")), QRect(14, 34, 271, 276));
        page->setModeId("l");
        QCOMPARE(page->tileRect(QStringLiteral("c")), QRect(14, 34, 105 + 10, 116 + 10));   // w21: icons of "Ícones grandes" are 106 px (96 x 1.10), the cell grows by the 10 px
        page->setModeId("m");
        QCOMPARE(page->tileRect(QStringLiteral("c")), QRect(14, 34, 74, 83));
        page->setModeId("s");
        QCOMPARE(page->tileRect(QStringLiteral("c")), QRect(14, 34, 308, 30));
        page->setModeId("l");   // the CD label wraps to three lines: the cell grows by two lines
        QCOMPARE(page->tileRect(QStringLiteral("d")).height(), 5 + 106 + 45);
    }
    void iconModesHideTheBarLikeTheReference() {
        show(true);
        for(const char* id : {"xl", "l", "m", "s", "list"}) {
            page->setModeId(id);
            QVERIFY2(page->barRect(QStringLiteral("c")).isEmpty(), id);
        }
    }

    // ---- long names ------------------------------------------------------------------------------------------------------
    void longNamesAreElidedWithATooltipAndNeverOverflowTheTile() {
        show(true);
        ExplorerDriveEntry e = make(QStringLiteral("long"), QStringLiteral("Disco com um nome muito mais longo do que cabe em um bloco de unidade (X:) e que continua e continua por mais algumas palavras até estourar qualquer coluna de qualquer modo"), ExplorerDriveEntry::Fixed, 100, 0.2);
        source->list << e;
        Q_EMIT source->changed();
        QVERIFY(page->tileToolTip(QStringLiteral("c")).isEmpty());              // Windows showed no tooltip for a fitting name
        const QString tip = page->tileToolTip(QStringLiteral("long"));
        QVERIFY(tip.startsWith(QStringLiteral("Disco com um nome muito mais longo")));
        const QRect t = page->tileRect(QStringLiteral("long"));
        const QImage img = grab();
        // ink stays inside the tile (right edge 5 px before the border) and the second tile is not touched
        const QRect ink = inkBox(img, QRect(t.x() + 56, t.y() + 1, t.width() - 56, 20), QColor(25, 25, 25));
        QVERIFY2(ink.right() <= t.right() - 5, qPrintable(QStringLiteral("ink right %1 tile right %2").arg(ink.right()).arg(t.right())));
        for(const char* id : {"xl", "l", "m", "s", "list", "details", "content"}) {   // tooltip also in the other modes
            page->setModeId(id);
            QVERIFY2(!page->tileToolTip(QStringLiteral("long")).isEmpty(), id);
        }
    }

    // ---- scrolling -----------------------------------------------------------------------------------------------------------
    void aTallListScrollsAndKeepsTheGeometryRelative() {
        for(int i = 0; i < 40; ++i) source->list << make(QStringLiteral("v%1").arg(i), QStringLiteral("Volume %1").arg(i), ExplorerDriveEntry::Removable, 10, 0.3);
        Q_EMIT source->changed();
        show(true, QSize(520, 300));
        QVERIFY(page->verticalScrollBar()->maximum() > 0);
        const QRect before = page->tileRect(QStringLiteral("v39"));
        page->verticalScrollBar()->setValue(page->verticalScrollBar()->maximum());
        QCOMPARE(page->tileRect(QStringLiteral("v39")).y(), before.y() - page->verticalScrollBar()->value());
        page->setCurrentId(QStringLiteral("v0"));                              // keyboard focus scrolls back into view
        QVERIFY(page->tileRect(QStringLiteral("v0")).top() >= 0);
        QCOMPARE(page->verticalScrollBar()->value() >= 0, true);
        QTest::keyClick(page, Qt::Key_End);
        QVERIFY(page->tileRect(page->currentId()).bottom() <= page->viewport()->height());
    }

    // ---- rubber band (marquee): real mouse events through the window system path ------------------------------------------
    QPoint inWindow(const QPoint& vp) const { return page->viewport()->mapTo(page->window(), vp); }
    void press(const QPoint& vp, Qt::KeyboardModifiers mods = Qt::NoModifier, Qt::MouseButton b = Qt::LeftButton) {
        QTest::mousePress(page->windowHandle(), b, mods, inWindow(vp));
    }
    void moveTo(const QPoint& vp) { QTest::mouseMove(page->windowHandle(), inWindow(vp)); }
    void release(const QPoint& vp, Qt::KeyboardModifiers mods = Qt::NoModifier, Qt::MouseButton b = Qt::LeftButton) {
        QTest::mouseRelease(page->windowHandle(), b, mods, inWindow(vp));
    }
    void drag(const QPoint& from, const QPoint& to, Qt::KeyboardModifiers mods = Qt::NoModifier) { press(from, mods); moveTo(to); release(to, mods); }
    static bool near(const QColor& a, const QColor& b) {
        return std::abs(a.red() - b.red()) <= 1 && std::abs(a.green() - b.green()) <= 1 && std::abs(a.blue() - b.blue()) <= 1;
    }
    QTimer* bandTimer() const { return page->findChild<QTimer*>(QStringLiteral("explorerComputerBandTimer")); }
    static QStringList ids(const char* s) { return QString::fromLatin1(s).split(QLatin1Char(' '), Qt::SkipEmptyParts); }

    void aDragOnEmptySpaceSelectsWhatTheRectangleTouchesLive() {
        show(true);   // tiles: c (14,34 250x52), d (268,34), z (14,117)
        QSignalSpy status(page, &ExplorerComputerPage::statusChanged);
        press({600, 300});
        QVERIFY(page->selectionBandRect().isNull());
        moveTo({500, 80});
        QCOMPARE(page->selectionBandRect(), QRect(QPoint(500, 80), QPoint(600, 300)));
        QCOMPARE(page->selectedIds(), ids("d"));
        QCOMPARE(page->selectionStatusText(), QStringLiteral("1 item selecionado"));
        moveTo({200, 60});
        QCOMPARE(page->selectedIds(), ids("c d z"));
        QCOMPARE(page->selectionStatusText(), QStringLiteral("3 itens selecionados"));
        moveTo({264, 60});                        // c ends at x263: one pixel short
        QCOMPARE(page->selectedIds(), ids("d"));
        moveTo({263, 60});                        // ... and one pixel is enough
        QCOMPARE(page->selectedIds(), ids("c d z"));
        moveTo({300, 60});
        QCOMPARE(page->selectedIds(), ids("d"));
        const int signalsSoFar = status.count();
        moveTo({301, 61});                        // same items: no status churn
        QCOMPARE(status.count(), signalsSoFar);
        release({301, 61});
        QVERIFY(page->selectionBandRect().isNull());
        QCOMPARE(page->selectedIds(), ids("d"));
        QVERIFY(!bandTimer()->isActive());
        moveTo({100, 60});                        // no button: nothing follows any more
        QCOMPARE(page->selectedIds(), ids("d"));
    }
    void theRectangleHasTheFileViewColours_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QColor>("over");
        QTest::newRow("dark") << true << QColor(17, 51, 85);      // (0,102,204,85) over (25,25,25)
        QTest::newRow("light") << false << QColor(170, 204, 238); // ... over white (the measured reference pixel)
    }
    void theRectangleHasTheFileViewColours() {
        QFETCH(bool, dark);
        QFETCH(QColor, over);
        show(dark);
        const QColor bg = dark ? QColor(25, 25, 25) : QColor(255, 255, 255);
        press({900, 500});
        moveTo({600, 300});
        QImage img = grab();
        QVERIFY2(near(px(img, 750, 400), over), qPrintable(px(img, 750, 400).name()));
        for(const QPoint& p : {QPoint(600, 400), QPoint(900, 400), QPoint(750, 300), QPoint(750, 500)})
            QVERIFY2(near(px(img, p.x(), p.y()), QColor(0, 120, 212)), qPrintable(px(img, p.x(), p.y()).name()));
        QVERIFY(near(px(img, 598, 400), bg));
        release({600, 300});
        img = grab();
        QVERIFY(near(px(img, 750, 400), bg));
        QVERIFY(near(px(img, 600, 400), bg));
    }
    // Windows 11 (dark): of several selected tiles only the current one is (80,80,80) + (195,195,195); the others are (98,98,98) + (96,205,255),
    // and the rectangle is painted over them (#416385)
    void theOtherSelectedTilesHaveTheAccentBorder() {
        show(true);
        press({900, 80});
        moveTo({240, 40});                                   // over d and the right end of c; the pointer is on c, which gets the focus
        QImage img = grab();
        const QRect c = page->tileRect(QStringLiteral("c")), d = page->tileRect(QStringLiteral("d"));
        QCOMPARE(page->currentId(), QStringLiteral("c"));
        QCOMPARE(px(img, c.x(), c.y() + 20), QColor(195, 195, 195));
        QVERIFY(near(px(img, c.x() + 2, c.y() + 20), QColor(80, 80, 80)));
        QCOMPARE(px(img, d.x(), c.y() + 2), QColor(96, 205, 255));                  // above the rectangle
        QCOMPARE(px(img, d.x(), c.y() + 20), QColor(64, 171, 238));                  // accent border under the rectangle
        QVERIFY2(near(px(img, d.x() + 2, d.y() + 45), QColor(65, 99, 133)), qPrintable(px(img, d.x() + 2, d.y() + 45).name()));
        release({240, 40});
        img = grab();
        QCOMPARE(px(img, d.x(), d.y() + 20), QColor(96, 205, 255));
        QCOMPARE(px(img, d.x() + 2, d.y() + 20), QColor(98, 98, 98));
        QCOMPARE(px(img, c.x() + 2, c.y() + 20), QColor(80, 80, 80));
    }
    void controlTogglesAndShiftAddsToTheSelection() {
        show(true);
        clickTile(QStringLiteral("c"));
        press({600, 60}, Qt::ControlModifier);
        moveTo({100, 60});                                   // over c and d
        QCOMPARE(page->selectedIds(), ids("d"));
        moveTo({550, 62});                                   // left them again: back to the previous selection
        QCOMPARE(page->selectedIds(), ids("c"));
        release({550, 62}, Qt::ControlModifier);
        drag({600, 140}, {100, 140}, Qt::ShiftModifier);     // over z: added
        QCOMPARE(page->selectedIds(), ids("c z"));
        drag({600, 60}, {100, 60}, Qt::ShiftModifier);       // over c (selected) and d: nothing is removed
        QCOMPARE(page->selectedIds(), ids("c d z"));
        for(Qt::KeyboardModifier m : {Qt::ControlModifier, Qt::ShiftModifier}) {
            QTest::mouseClick(page->viewport(), Qt::LeftButton, m, QPoint(900, 500));
            QCOMPARE(page->selectedIds(), ids("c d z"));     // Ctrl / Shift + click on nothing keeps it
        }
        drag({600, 140}, {100, 140});                        // a plain drag replaces
        QCOMPARE(page->selectedIds(), ids("z"));
    }
    void escapeCancelsAndRestoresThePreviousSelection() {
        show(true);
        clickTile(QStringLiteral("z"));
        press({600, 60});
        moveTo({100, 60});
        QCOMPARE(page->selectedIds(), ids("c d"));
        QTest::keyClick(page->windowHandle(), Qt::Key_Down);  // other keys wait for the end of the drag
        QCOMPARE(page->selectedIds(), ids("c d"));
        QTest::keyClick(page->windowHandle(), Qt::Key_Escape);
        QCOMPARE(page->selectedIds(), ids("z"));
        QCOMPARE(page->currentId(), QStringLiteral("z"));
        QVERIFY(page->selectionBandRect().isNull());
        moveTo({50, 60});                                    // the button is still held: the band does not come back
        QVERIFY(page->selectionBandRect().isNull());
        release({50, 60});
        QCOMPARE(page->selectedIds(), ids("z"));
    }
    void theRectangleWorksInEveryViewModeWithAndWithoutGroups() {
        show(true);
        const QPoint empty(page->viewport()->width() - 30, page->viewport()->height() - 30);
        for(const bool grouped : {true, false}) {
            page->setGrouped(grouped);
            for(const char* mode : {"xl", "l", "m", "s", "list", "details", "tiles", "content"}) {
                QVERIFY(page->setModeId(mode));
                page->clearSelection();
                QVERIFY2(page->hit(empty, nullptr, nullptr) == ExplorerComputerPage::HitKind::None, mode);
                press(empty);
                moveTo(page->tileRect(QStringLiteral("c")).topLeft() + QPoint(3, 3));
                QVERIFY2(!page->selectionBandRect().isNull(), mode);
                QStringList got = page->selectedIds();   // display order (ungrouped: by name)
                got.sort();
                QVERIFY2(got == ids("c d z"), qPrintable(QLatin1String(mode) + QStringLiteral(": ") + got.join(QLatin1Char(' '))));
                moveTo(empty - QPoint(20, 0));
                QVERIFY2(page->selectedIds().isEmpty(), mode);
                release(empty - QPoint(20, 0));
            }
        }
        page->setGrouped(true);
        page->setGroupCollapsed(0, true);                    // hidden items are not selected
        drag(empty, {20, 35});
        QCOMPARE(page->selectedIds(), ids("z"));
    }
    void aPressOnAnItemOrAHeaderDrawsNoRectangle() {
        show(true);
        press(page->tileRect(QStringLiteral("c")).center());
        moveTo({600, 300});
        QVERIFY(page->selectionBandRect().isNull());
        QCOMPARE(page->selectedIds(), ids("c"));
        release({600, 300});
        press(page->groupHeaderRect(1).center());
        moveTo({600, 300});
        QVERIFY(page->selectionBandRect().isNull());
        QCOMPARE(page->selectedIds(), ids("z"));
        release({600, 300});
        press({600, 300});                                   // a jitter smaller than the drag distance is a click
        moveTo({601, 300});
        QVERIFY(page->selectionBandRect().isNull());
        release({601, 300});
    }
    void inDetailsTheRectangleStartsOutsideTheNameColumnAndTheHeaderStillResizes() {
        show(true);
        page->setModeId("details");
        const QRect c = page->tileRect(QStringLiteral("c"));
        press({c.x() + 40, c.center().y()});                 // Name column: a press on the item
        moveTo({800, 400});
        QVERIFY(page->selectionBandRect().isNull());
        release({800, 400});
        press({c.x() + 300, c.center().y()});                // another column: the rectangle, as in the file views
        QCOMPARE(page->selectedIds(), ids("c"));
        moveTo({c.x() + 300, 400});
        QVERIFY(!page->selectionBandRect().isNull());
        QCOMPARE(page->selectedIds(), ids("c d z"));
        release({c.x() + 300, 400});
        const int name = page->columnWidths().value(0);
        drag({14 + name, 12}, {14 + name + 40, 12});         // the divider of the column header
        QCOMPARE(page->columnWidths().value(0), name + 40);
        QVERIFY(page->selectionBandRect().isNull());
        press({900, 12});                                    // the column header is not empty space
        moveTo({20, 200});
        QVERIFY(page->selectionBandRect().isNull());
        release({20, 200});
    }
    // p21 (docs/fidelity/wheel-scroll.md): three rows of tiles a notch, or as many as fit less one; a whole one at the edge it moves to; at once
    void theWheelGoesByRows_data() {
        QTest::addColumn<QByteArray>("mode");
        QTest::addColumn<int>("covered");
        QTest::newRow("tiles") << QByteArray("tiles") << 0;
        QTest::newRow("small") << QByteArray("s") << 0;
        QTest::newRow("content") << QByteArray("content") << 0;
        QTest::newRow("details, under its header") << QByteArray("details") << 31;
    }
    void theWheelGoesByRows() {
        QFETCH(QByteArray, mode); QFETCH(int, covered);
        for(int i = 0; i < 40; ++i) source->list << make(QStringLiteral("v%1").arg(i), QStringLiteral("Volume %1").arg(i, 2, 10, QLatin1Char('0')), ExplorerDriveEntry::Removable, 10, 0.3);
        Q_EMIT source->changed();
        show(true, QSize(400, 330));                         // one column
        page->setModeId(mode.constData());
        QScrollBar* bar = page->verticalScrollBar();
        QVERIFY(bar->maximum() > 300);
        const auto notch = [&](int units) {
            const QPoint at(200, 200);
            QTest::wheelEvent(page->windowHandle(), at, QPoint(0, units));
        };
        const auto edge = [&](bool bottom) {                 // is one of the tiles at the edge?
            for(int i = 0; i < 40; ++i) {
                const QRect r = page->tileRect(QStringLiteral("v%1").arg(i));
                if(bottom ? r.bottom() + 1 == page->viewport()->height() : r.top() == covered) return true;
            }
            return false;
        };
        const int pitch = page->tileRect(QStringLiteral("v31")).top() - page->tileRect(QStringLiteral("v30")).top();
        notch(-120);
        notch(-120);
        for(int i = 0; i < 2; ++i) {
            const int before = bar->value();
            notch(-120);
            QCOMPARE(bar->value(), before + 3 * pitch);
            QVERIFY(edge(true));
        }
        notch(120);
        QVERIFY(edge(false));
        const int before = bar->value();
        notch(120);
        QCOMPARE(bar->value(), before - 3 * pitch);
        for(int i = 0; i < 20; ++i) notch(120);
        QCOMPARE(bar->value(), 0);
        for(int i = 0; i < 40; ++i) notch(-120);
        QCOMPARE(bar->value(), bar->maximum());
    }
    // "Rolagem suave" (as up to 0.6.0): three steps of the bar, at once, no whole-row rule
    void theWheelWithSmoothScrolling() {
        ExplorerScroll::Choice classic;
        classic.classic = true;
        ExplorerScroll::setChoice(classic);
        const auto restore = qScopeGuard([] { ExplorerScroll::setChoice({}); });
        for(int i = 0; i < 40; ++i) source->list << make(QStringLiteral("v%1").arg(i), QStringLiteral("Volume %1").arg(i, 2, 10, QLatin1Char('0')), ExplorerDriveEntry::Removable, 10, 0.3);
        Q_EMIT source->changed();
        show(true, QSize(400, 330));
        page->setModeId("tiles");
        QScrollBar* bar = page->verticalScrollBar();
        QTest::wheelEvent(page->windowHandle(), QPoint(200, 200), QPoint(0, -120));
        QCOMPARE(bar->value(), qMin(3 * bar->singleStep(), bar->pageStep()));
    }
    void theWheelGoesByColumnsInList() {
        for(int i = 0; i < 40; ++i) source->list << make(QStringLiteral("v%1").arg(i), QStringLiteral("Volume %1").arg(i, 2, 10, QLatin1Char('0')), ExplorerDriveEntry::Removable, 10, 0.3);
        Q_EMIT source->changed();
        show(true, QSize(400, 330));
        page->setModeId("list");
        QScrollBar* bar = page->horizontalScrollBar();
        QVERIFY(bar->maximum() > 600);
        const auto notch = [&](int units) { QTest::wheelEvent(page->windowHandle(), QPoint(200, 200), QPoint(0, units)); };
        notch(-120);
        const int at = bar->value();
        QVERIFY(at > 0);
        notch(-120);
        QCOMPARE(bar->value(), at + 252);
        notch(120);
        QCOMPARE(bar->value(), at);
        notch(120);
        QCOMPARE(bar->value(), 0);
    }
    void theViewScrollsWhileTheRectangleIsDraggedAtAnEdge() {
        for(int i = 0; i < 20; ++i) source->list << make(QStringLiteral("v%1").arg(i), QStringLiteral("Volume %1").arg(i, 2, 10, QLatin1Char('0')), ExplorerDriveEntry::Removable, 10, 0.3);
        Q_EMIT source->changed();
        show(true, QSize(400, 300));                         // one column, empty space at x > 263
        QScrollBar* bar = page->verticalScrollBar();
        QVERIFY(bar->maximum() > 0 && !bandTimer()->isActive());
        press({350, 100});
        moveTo({100, 150});
        QVERIFY(!bandTimer()->isActive());                   // away from the edges: no timer
        const int shown = page->selectedCount();
        moveTo({100, 297});
        QVERIFY(bandTimer()->isActive());
        QTRY_COMPARE(bar->value(), bar->maximum());
        QTRY_VERIFY(!bandTimer()->isActive());               // nothing left to scroll
        QVERIFY(page->selectedCount() > shown);
        QCOMPARE(page->selectedCount(), page->itemCount() - 1);   // all but c, above the anchor
        QVERIFY(page->selectionBandRect().top() < 0);        // the anchor scrolled out with the content
        bar->setValue(0);                                    // wheel: the selection follows under the still pointer
        QCOMPARE(page->selectionBandRect().bottom(), 297);
        QVERIFY(page->selectedCount() < page->itemCount() - 1);
        bar->setValue(bar->maximum());
        moveTo({100, -20});                                  // above the view: back up
        QVERIFY(bandTimer()->isActive());
        QTRY_COMPARE(bar->value(), 0);
        moveTo({100, 297});
        QVERIFY(bandTimer()->isActive());
        release({100, 297});
        QVERIFY(!bandTimer()->isActive());
        QVERIFY(page->selectionBandRect().isNull());
    }
    void aLostReleaseNeverLeavesTheRectangleBehind() {
        show(true);
        int menus = 0;
        page->setMenuExecutor([&](QMenu* m, const QPoint&) { ++menus; delete m; });
        const auto start = [&] { page->setFocus(); press({600, 60}); moveTo({100, 60}); };
        const auto over = [&](const char* what) {
            QVERIFY2(page->selectionBandRect().isNull(), what);
            QVERIFY2(!bandTimer()->isActive(), what);
            QCOMPARE(page->selectedIds(), ids("c d"));       // what was selected stays
            release({100, 60});
            QCOMPARE(page->selectedIds(), ids("c d"));
        };
        start();
        release({-500, -500});                               // released outside the window
        QVERIFY(page->selectionBandRect().isNull());
        start();
        QMouseEvent buttonless(QEvent::MouseMove, QPointF(120, 60), page->viewport()->mapToGlobal(QPointF(120, 60)), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(page->viewport(), &buttonless);
        over("move without a button");
        start();
        QEvent ungrab(QEvent::UngrabMouse);
        QApplication::sendEvent(page->viewport(), &ungrab);
        over("grab lost");
        start();
        page->clearFocus();
        over("focus lost");
        start();
        page->hide();
        QVERIFY(page->selectionBandRect().isNull());
        page->show();
        QVERIFY(QTest::qWaitForWindowExposed(page));
        release({100, 60});
        start();
        page->setModeId("list");
        QVERIFY(page->selectionBandRect().isNull());
        release({100, 60});
        page->setModeId("tiles");
        start();                                             // the right button during a drag: no menu, nothing changes
        press({100, 60}, Qt::NoModifier, Qt::RightButton);
        QContextMenuEvent context(QContextMenuEvent::Mouse, QPoint(100, 60), page->viewport()->mapToGlobal(QPoint(100, 60)));
        QApplication::sendEvent(page->viewport(), &context);
        release({100, 60}, Qt::NoModifier, Qt::RightButton);
        QCOMPARE(menus, 0);
        QVERIFY(!page->selectionBandRect().isNull());
        QCOMPARE(page->selectedIds(), ids("c d"));
        release({100, 60});
        QVERIFY(page->selectionBandRect().isNull());
    }

    // ---- device pixel ratio ------------------------------------------------------------------------------------------------
    void geometryAndPixelsHoldAtTheCurrentDevicePixelRatio() {
        show(true);
        const double dpr = page->devicePixelRatioF();
        const QImage img = grab();
        QCOMPARE(img.devicePixelRatio(), dpr);
        QCOMPARE(img.width(), int(std::lround(1262 * dpr)));
        const QRect bar = page->barRect(QStringLiteral("c"));
        QCOMPARE(bar, QRect(70, 53, 189, 13));                                  // logical geometry is the same at 1x, 1.5x and 2x
        QCOMPARE(px(img, bar.x() + 1, bar.y() + 6), QColor(0, 112, 203));
        QCOMPARE(px(img, bar.x() + 158, bar.y() + 6), QColor(230, 230, 230));
        const QRect nameInk = inkBox(img, QRect(70, 34, 190, 18), QColor(25, 25, 25));
        QVERIFY2(std::abs(nameInk.width() - 71) <= 5, qPrintable(QStringLiteral("name ink %1,%2 %3x%4 dpr %5").arg(nameInk.left()).arg(nameInk.top()).arg(nameInk.width()).arg(nameInk.height()).arg(dpr)));
    }
};

// ---- integration with the tab / history / search / view menu --------------------------------------------------------
class ComputerWindowTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture;
    FakeSource* last = nullptr;

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture.isValid());
        QVERIFY(QDir(fixture.path()).mkdir(QStringLiteral("pasta")));
        explorerSetComputerSourceFactory([this](QObject* parent) {
            auto* s = new FakeSource(parent);
            s->list = windowsFixture();
            last = s;
            return static_cast<ExplorerComputerSource*>(s);
        });
    }
    void cleanupTestCase() { explorerSetComputerSourceFactory({}); }

    void computerUriOpensTheOwnPageInsteadOfTheLibfmView() {
        MainWindow w(Fm::FilePath::fromUri("computer:///"));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* tab = w.currentPage();
        QVERIFY(tab);
        QTRY_VERIFY(tab->isComputerPage());
        QVERIFY(tab->computerPage()->isVisible());
        QVERIFY(!tab->folderView()->isVisible());
        QVERIFY(!tab->folder());                                           // no Fm::Folder, no libfm listing of computer:///
        QCOMPARE(QString::fromUtf8(tab->path().toString().get()), QStringLiteral("computer:///"));
        QCOMPARE(tab->title(), QStringLiteral("Este Computador"));
        QCOMPARE(tab->statusText(), QStringLiteral("3 itens"));
        QVERIFY(!tab->canUp());
        auto* search = w.findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        QVERIFY(search);
        QTRY_COMPARE(search->placeholderText(), QStringLiteral("Pesquisar em Este Computador"));
        QCOMPARE(last->openCalls, 0);
    }
    void searchBoxFiltersTheTilesAndTheStatusText() {
        MainWindow w(Fm::FilePath::fromUri("computer:///"));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* tab = w.currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        auto* search = w.findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        search->setText(QStringLiteral("windows"));
        QCOMPARE(tab->computerPage()->visibleIds(), QStringList{QStringLiteral("c")});
        QCOMPARE(tab->statusText(), QStringLiteral("1 item"));
        search->clear();
        QCOMPARE(tab->computerPage()->itemCount(), 3);
        QCOMPARE(tab->statusText(), QStringLiteral("3 itens"));
    }
    void openingADriveNavigatesTheTabAndBackComesBackToThePage() {
        MainWindow w(Fm::FilePath::fromUri("computer:///"));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* tab = w.currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        // "c" resolves to a real folder of the fixture
        last->list[0].uri = QString::fromUtf8(Fm::FilePath::fromLocalPath(qPrintable(fixture.path())).uri().get());
        Q_EMIT last->changed();
        tab->computerPage()->openEntry(QStringLiteral("c"));
        QTRY_VERIFY(!tab->isComputerPage());
        QTRY_COMPARE(QString::fromUtf8(tab->path().toString().get()), fixture.path());
        QVERIFY(tab->folderView()->isVisible());
        QVERIFY(!tab->computerPage()->isVisible());
        QVERIFY(tab->canBackward());
        tab->backward();                                                   // history
        QTRY_VERIFY(tab->isComputerPage());
        QVERIFY(tab->computerPage()->isVisible());
        QVERIFY(!tab->folderView()->isVisible());
        QVERIFY(tab->canForward());
        tab->forward();
        QTRY_VERIFY(!tab->isComputerPage());
        tab->backward();
        QTRY_VERIFY(tab->isComputerPage());
        // refresh (F5 / Refresh button) rescans the volumes only
        const int before = last->refreshCalls;
        tab->reload();
        QCOMPARE(last->refreshCalls, before + 1);
        QCOMPARE(last->openCalls, 0);
    }
    // review B/(ii)+(v) with a real tab: a mount that ends after the tab went to a folder must not pull it back to the drive,
    // and the page's source listens only while the page is shown
    void aMountEndingAfterLeavingThePageDoesNotHijackTheTab() {
        MainWindow w(Fm::FilePath::fromUri("computer:///"));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* tab = w.currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        FakeSource* src = last;
        QVERIFY(src);
        src->openAsync = true;
        ExplorerDriveEntry usb;
        usb.id = QStringLiteral("usb"); usb.name = QStringLiteral("KINGSTON"); usb.kind = ExplorerDriveEntry::Removable;
        src->list << usb;
        Q_EMIT src->changed();
        src->activeCalls.clear();
        tab->computerPage()->openEntry(QStringLiteral("usb"));
        QVERIFY(src->pending);
        tab->chdir(Fm::FilePath::fromLocalPath(qPrintable(fixture.path())), true);
        QTRY_VERIFY(!tab->isComputerPage());
        QTRY_COMPARE(QString::fromUtf8(tab->path().toString().get()), fixture.path());
        QCOMPARE(src->activeCalls.value(0, true), false);                      // leaveComputer() paused the source
        src->pending();                                                        // the mount ends now
        QTest::qWait(200);
        QVERIFY(!tab->isComputerPage());
        QCOMPARE(QString::fromUtf8(tab->path().toString().get()), fixture.path());
        tab->backward();
        QTRY_VERIFY(tab->isComputerPage());
        QCOMPARE(src->activeCalls.last(), true);                               // back on the page: listening again
    }
    void navigatingToTheComputerFromAFolderAndNewTabs() {
        MainWindow w(Fm::FilePath::fromLocalPath(qPrintable(fixture.path())));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* tab = w.currentPage();
        QTRY_VERIFY(tab->folder() && tab->folder()->isLoaded());
        QVERIFY(!tab->isComputerPage());
        tab->chdir(Fm::FilePath::fromUri("computer:///"), true);
        QVERIFY(tab->isComputerPage());
        QVERIFY(tab->canBackward());
        tab->backward();
        QTRY_VERIFY(!tab->isComputerPage());
        QTRY_COMPARE(QString::fromUtf8(tab->path().toString().get()), fixture.path());
        w.addTab(Fm::FilePath::fromUri("computer:///"));
        QTRY_VERIFY(w.currentPage() != tab && w.currentPage()->isComputerPage());
    }
    void theRectangleUpdatesTheStatusBarAndEjetarAndOwnsEscapeWhileDragged() {
        MainWindow w(Fm::FilePath::fromUri("computer:///"));
        w.resize(1200, 700);
        w.show();
        w.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        TabPage* tab = w.currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        ExplorerComputerPage* page = tab->computerPage();
        QTRY_VERIFY(page->isVisible());
        auto* eject = w.findChild<QToolButton*>(QStringLiteral("explorerEject"));
        QVERIFY(eject);
        QVERIFY(!eject->isVisible());
        const auto at = [&](const QPoint& p) { return page->viewport()->mapTo(&w, p); };
        const QRect d = page->tileRect(QStringLiteral("d"));
        const QPoint from(d.right() + 40, d.center().y()), to = d.center();
        QTest::mousePress(w.windowHandle(), Qt::LeftButton, Qt::NoModifier, at(from));
        QTest::mouseMove(w.windowHandle(), at(to));
        QCOMPARE(page->selectedIds(), QStringList{QStringLiteral("d")});
        QCOMPARE(tab->statusText(TabPage::StatusTextSelectedFiles), QStringLiteral("1 item selecionado"));
        QTRY_VERIFY(eject->isVisible());                       // the CD can be ejected
        QTest::keyClick(w.windowHandle(), Qt::Key_Escape);     // the window's Esc shortcut must not take it
        QVERIFY(page->selectedIds().isEmpty());
        QVERIFY(page->selectionBandRect().isNull());
        QCOMPARE(tab->statusText(TabPage::StatusTextSelectedFiles), QString());
        QTRY_VERIFY(!eject->isVisible());
        QTest::mouseRelease(w.windowHandle(), Qt::LeftButton, Qt::NoModifier, at(to));
    }
    void theVisualizarMenuSwitchesTheModesOfThePage() {
        MainWindow w(Fm::FilePath::fromUri("computer:///"));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabPage* tab = w.currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        auto* menu = w.findChild<QMenu*>(QStringLiteral("menu_View_2"));
        QVERIFY(menu);
        const auto find = [&](const QString& text) -> QAction* {
            for(QAction* a : menu->actions()) if(a->text() == text) return a;
            return nullptr;
        };
        QAction* tiles = find(QStringLiteral("Blocos"));
        QAction* list = find(QStringLiteral("Lista"));
        QAction* content = find(QStringLiteral("Conteúdo"));
        QVERIFY(tiles && list && content);
        QMetaObject::invokeMethod(menu, "aboutToShow");
        QVERIFY(tiles->isEnabled() && content->isEnabled() && tiles->isChecked());   // Blocos is the default and checked
        list->trigger();
        QCOMPARE(tab->computerPage()->mode(), ExplorerComputerPage::Mode::List);
        QMetaObject::invokeMethod(menu, "aboutToShow");
        QVERIFY(list->isChecked() && !tiles->isChecked());
        content->trigger();
        QCOMPARE(tab->computerPage()->mode(), ExplorerComputerPage::Mode::Content);
        tiles->trigger();
        QCOMPARE(tab->computerPage()->mode(), ExplorerComputerPage::Mode::Tiles);
        // on a normal folder Blocos/Content stay unavailable (no libfm layout)
        tab->chdir(Fm::FilePath::fromLocalPath(qPrintable(fixture.path())), true);
        QTRY_VERIFY(!tab->isComputerPage());
        w.viewModeChanged(tab);   // what MainWindow::chdir does through updateUIForCurrentPage
        QMetaObject::invokeMethod(menu, "aboutToShow");
        QVERIFY(!tiles->isEnabled() && !content->isEnabled());
    }
};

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
    app.settings().load(QStringLiteral("computer-test"));
    const auto folderConfig = (home.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    // test function names on the command line go to the class that owns them (the others are skipped)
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
    {
        ComputerTest t;
        rc |= run(t);
    }
    {
        ComputerWindowTest t;
        rc |= run(t);
    }
    return rc;
}
#include "tst_computer.moc"
