// SPDX-License-Identifier: GPL-2.0-or-later
// Transfer dialog: speed graph, formats, window modes, themes, conflict/error pages (phase 8, wave 5 item D).
// Every number below was read from the Windows 11 copy dialog captured on the VM (docs/fidelity/transfer-dialog.md); where a value was
// not measured the test says so. Pixel tests tolerate +-1 px in position and the declared colour tolerance only where noted.
#include "explorerconflictdialog.h"
#include "explorerdialogchrome.h"
#include "explorerspeedgraph.h"
#include "explorertransferdialog.h"
#include "explorertransferformat.h"

#include <QAccessible>
#include <QApplication>
#include <QDir>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

using ExplorerTransferFormat::count;
using ExplorerTransferFormat::dataSize;
using ExplorerTransferFormat::items;
using ExplorerTransferFormat::remaining;
using ExplorerTransferFormat::remainingLine;
using ExplorerTransferFormat::speed;

namespace {
constexpr double KiB = 1024.0, MiB = 1024.0 * 1024.0, GiB = 1024.0 * 1024.0 * 1024.0;

struct DialogFixture {
    QTemporaryDir root;
    Fm::FilePathList sources;
    std::unique_ptr<Fm::FileOperation> operation;
    std::unique_ptr<ExplorerTransferDialog> dialog;
    explicit DialogFixture(const QString& name = QStringLiteral("grande-2g5.bin")) {
        QDir().mkpath(root.filePath(QStringLiteral("src")));
        QDir().mkpath(root.filePath(QStringLiteral("dst1")));
        const QString src = root.filePath(QStringLiteral("src/") + name);
        QFile f(src);
        if(f.open(QIODevice::WriteOnly)) { f.write("x"); f.close(); }
        sources.push_back(Fm::FilePath::fromLocalPath(src.toLocal8Bit().constData()));
        operation = std::make_unique<Fm::FileOperation>(Fm::FileOperation::Copy, sources);
        dialog.reset(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(operation.get())));
        if(!dialog) return;
        dialog->setSourceFiles(sources);
        dialog->setDestPath(Fm::FilePath::fromLocalPath(root.filePath(QStringLiteral("dst1")).toLocal8Bit().constData()));
        dialog->setCurFile(src);
        dialog->setPrepared();
    }
    template<typename T> T* child(const char* name) const { return dialog->findChild<T*>(QString::fromLatin1(name)); }
};

QImage render(QWidget* w) { return w->grab().toImage(); }
int countColour(const QImage& img, const QColor& c, const QRect& area = QRect()) {
    const QRect r = area.isNull() ? img.rect() : area.intersected(img.rect());
    int n = 0;
    for(int y = r.top(); y <= r.bottom(); ++y)
        for(int x = r.left(); x <= r.right(); ++x)
            if(QColor(img.pixel(x, y)) == c) ++n;
    return n;
}
QColor px(const QImage& img, int x, int y) { return QColor(img.pixel(x, y)); }
// Pixels that are text ink on a dark (near white) or light (near black) background.
int countInk(const QImage& img, const QRect& area, bool dark) {
    int n = 0;
    for(int y = area.top(); y <= area.bottom(); ++y)
        for(int x = area.left(); x <= area.right(); ++x) {
            const QColor c = QColor(img.pixel(x, y));
            if(dark ? (c.red() > 200 && c.green() > 200 && c.blue() > 200) : (c.red() < 60 && c.green() < 60 && c.blue() < 60)) ++n;
        }
    return n;
}
// Row of the current-speed line: the first row of which more than 80 % of the pixels have `lineColour`.
int lineRow(const QImage& img, const QColor& lineColour) {
    for(int y = 0; y < img.height(); ++y) {
        int n = 0;
        for(int x = 0; x < img.width(); ++x) if(px(img, x, y) == lineColour) ++n;
        if(n > img.width() * 8 / 10) return y;
    }
    return -1;
}
// Device pixels of the widget at the current DPR.
int dev(const QWidget* w, double logical) { return int(std::lround(logical * w->devicePixelRatioF())); }

ExplorerSpeedGraph* makeGraph(bool dark, ExplorerSpeedGraph::State state, double progress, const QVector<ExplorerSpeedGraph::Sample>& s) {
    auto* g = new ExplorerSpeedGraph;
    g->setDark(dark);
    g->setState(state);
    g->setProgress(progress);
    g->setSamples(s);
    g->show();
    return g;
}
QVector<ExplorerSpeedGraph::Sample> ramp(int n, double toFraction, double from, double to) {
    QVector<ExplorerSpeedGraph::Sample> v;
    for(int i = 0; i < n; ++i) {
        const double t = n > 1 ? double(i) / (n - 1) : 0;
        v.append({toFraction * double(i + 1) / n, from + (to - from) * t, 1.0});
    }
    return v;
}
}  // namespace

class TransferDialogTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() {
        QVERIFY2(qEnvironmentVariableIsSet("EXPLORER_TRANSFER_DIALOG_CONF"), "the test must not write the real profile");
    }
    void init() { ExplorerTransferDialog::forgetRememberedDetails(); }

    // ---- formats (measured strings) -------------------------------------------------------------------------------------------------
    void dataSizeFollowsTheShellThreeDigitsTruncated_data() {
        QTest::addColumn<qulonglong>("bytes");
        QTest::addColumn<QString>("text");
        QTest::newRow("2,5 GiB") << qulonglong(2684354560ULL) << QStringLiteral("2,50 GB");   // "2,50 GB" in the dialog
        QTest::newRow("100000 B truncates") << qulonglong(100000) << QStringLiteral("97,6 KB");   // "97,6 KB" (rounding would give 97,7)
        QTest::newRow("40 x 3 MiB") << qulonglong(125829120ULL) << QStringLiteral("120 MB");
        QTest::newRow("3 MiB") << qulonglong(3ULL << 20) << QStringLiteral("3,00 MB");
        QTest::newRow("zero") << qulonglong(0) << QStringLiteral("0 bytes");                    // "(0 bytes)"
        QTest::newRow("one") << qulonglong(1) << QStringLiteral("1 byte");
        QTest::newRow("1023") << qulonglong(1023) << QStringLiteral("1023 bytes");
        QTest::newRow("1 KiB") << qulonglong(1024) << QStringLiteral("1,00 KB");
        QTest::newRow("437 MB") << qulonglong(437.0 * MiB + 17) << QStringLiteral("437 MB");
        QTest::newRow("1,93 GB") << qulonglong(1.935 * GiB) << QStringLiteral("1,93 GB");
        QTest::newRow("15,5 MB") << qulonglong(15.57 * MiB) << QStringLiteral("15,5 MB");
        QTest::newRow("2 TB") << qulonglong(2.0 * GiB * 1024) << QStringLiteral("2,00 TB");
    }
    void dataSizeFollowsTheShellThreeDigitsTruncated() {
        QFETCH(qulonglong, bytes);
        QFETCH(QString, text);
        QCOMPARE(dataSize(bytes), text);
    }
    void speedUsesTheSameFigures_data() {
        QTest::addColumn<double>("bps");
        QTest::addColumn<QString>("text");
        QTest::newRow("420 MB/s") << 420.0 * MiB << QStringLiteral("420 MB/s");
        QTest::newRow("76,9 KB/s") << 76.95 * KiB << QStringLiteral("76,9 KB/s");
        QTest::newRow("1,05 GB/s") << 1.0501 * GiB << QStringLiteral("1,05 GB/s");
        QTest::newRow("11,4 MB/s") << 11.45 * MiB << QStringLiteral("11,4 MB/s");
        QTest::newRow("1,73 MB/s") << 1.735 * MiB << QStringLiteral("1,73 MB/s");
        QTest::newRow("117 KB/s") << 117.9 * KiB << QStringLiteral("117 KB/s");
        QTest::newRow("0") << 0.0 << QStringLiteral("0 bytes/s");
        QTest::newRow("negative") << -5.0 << QStringLiteral("0 bytes/s");
    }
    void speedUsesTheSameFigures() {
        QFETCH(double, bps);
        QFETCH(QString, text);
        QCOMPARE(speed(bps), text);
        QCOMPARE(ExplorerTransferFormat::speedLabel(bps), QStringLiteral("Velocidade: ") + text);
    }
    void remainingTimeWording_data() {
        QTest::addColumn<unsigned>("seconds");
        QTest::addColumn<QString>("text");
        QTest::newRow("none") << 0u << QString();
        QTest::newRow("1 s is shown as 5") << 1u << QStringLiteral("5 segundos");     // the dialog sat at "5 segundos" until the end
        QTest::newRow("5") << 5u << QStringLiteral("5 segundos");
        QTest::newRow("12 up to 15") << 12u << QStringLiteral("15 segundos");
        QTest::newRow("20") << 20u << QStringLiteral("20 segundos");
        QTest::newRow("59") << 59u << QStringLiteral("1 minuto");
        QTest::newRow("60") << 60u << QStringLiteral("1 minuto");
        QTest::newRow("75") << 75u << QStringLiteral("1 minuto e 15 segundos");     // "Cerca de 1 minuto e 15 segundos"
        QTest::newRow("119") << 119u << QStringLiteral("2 minutos");
        QTest::newRow("6 min") << 360u << QStringLiteral("6 minutos");              // "Cerca de 6 minutos"
        QTest::newRow("6 min 5 s rounds up") << 365u << QStringLiteral("7 minutos");
        QTest::newRow("11 min") << 660u << QStringLiteral("11 minutos");
        QTest::newRow("1 h (not observed)") << 3600u << QStringLiteral("1 hora");
        QTest::newRow("1 h 15 (not observed)") << 4500u << QStringLiteral("1 hora e 15 minutos");
        QTest::newRow("2 h (not observed)") << 7200u << QStringLiteral("2 horas");
    }
    void remainingTimeWording() {
        QFETCH(unsigned, seconds);
        QFETCH(QString, text);
        QCOMPARE(remaining(seconds), text);
        if(seconds) QCOMPARE(remainingLine(seconds), QStringLiteral("Tempo restante: Cerca de ") + text);
        else QCOMPARE(remainingLine(seconds), QStringLiteral("Tempo restante: Calculando…"));
    }
    void countsUseThousandsDotAndPlural() {
        QCOMPARE(count(4021), QStringLiteral("4.021"));
        QCOMPARE(count(999), QStringLiteral("999"));
        QCOMPARE(count(78268), QStringLiteral("78.268"));
        QCOMPARE(count(1234567), QStringLiteral("1.234.567"));
        QCOMPARE(items(1), QStringLiteral("1 item"));
        QCOMPARE(items(4021), QStringLiteral("4.021 itens"));
        QCOMPARE(items(0), QStringLiteral("0 itens"));
    }

    // ---- palettes (RGB read from the captures) --------------------------------------------------------------------------------------
    void graphPalettesAreTheMeasuredOnes() {
        using G = ExplorerSpeedGraph;
        const auto d = G::colors(true, G::State::Running);
        QCOMPARE(d.background, QColor(44, 44, 44));  QCOMPARE(d.border, QColor(87, 87, 87));  QCOMPARE(d.ring, QColor(56, 56, 56));
        QCOMPARE(d.fill, QColor(96, 205, 255));      QCOMPARE(d.tint, QColor(60, 92, 107));
        QCOMPARE(d.gridIn, QColor(63, 100, 118));    QCOMPARE(d.gridOut, QColor(48, 56, 60));
        QCOMPARE(d.line, QColor(255, 255, 255));
        const auto dp = G::colors(true, G::State::Paused);
        QCOMPARE(dp.fill, QColor(252, 225, 0));      QCOMPARE(dp.tint, QColor(75, 71, 37));
        QCOMPARE(dp.gridIn, QColor(89, 83, 34));     QCOMPARE(dp.gridOut, QColor(60, 58, 40));
        const auto l = G::colors(false, G::State::Running);
        QCOMPARE(l.background, QColor(255, 255, 255)); QCOMPARE(l.border, QColor(188, 188, 188)); QCOMPARE(l.ring, QColor(230, 230, 230));
        QCOMPARE(l.fill, QColor(6, 176, 37));        QCOMPARE(l.tint, QColor(166, 229, 144));
        QCOMPARE(l.gridIn, QColor(142, 221, 123));   QCOMPARE(l.gridOut, QColor(205, 239, 211));
        QCOMPARE(l.line, QColor(0, 0, 0));
        const auto lp = G::colors(false, G::State::Paused);
        QCOMPARE(lp.fill, QColor(176, 152, 0));      QCOMPARE(lp.tint, QColor(241, 233, 151));
        QCOMPARE(lp.gridIn, QColor(235, 225, 131));  QCOMPARE(lp.gridOut, QColor(239, 234, 204));
        // Cancelling keeps the running colours (observed: the graph stayed blue).
        QCOMPARE(G::colors(true, G::State::Cancelling).fill, d.fill);
    }
    void dialogPalettesMatchTheCaptures() {
        const auto d = ExplorerDialogTheme::of(true), l = ExplorerDialogTheme::of(false);
        QCOMPARE(d.body, QColor(44, 44, 44));   QCOMPARE(d.separator, QColor(77, 77, 77));   QCOMPARE(d.barFill, QColor(96, 205, 255));
        QCOMPARE(d.barPaused, QColor(252, 225, 0)); QCOMPARE(d.barTrack, QColor(56, 56, 56)); QCOMPARE(d.barBorder, QColor(87, 87, 87));
        QCOMPARE(l.body, QColor(255, 255, 255)); QCOMPARE(l.separator, QColor(227, 227, 227)); QCOMPARE(l.barFill, QColor(15, 123, 15));
        QCOMPARE(l.barTrack, QColor(230, 230, 230)); QCOMPARE(l.barBorder, QColor(188, 188, 188));
    }

    // ---- graph geometry and colours, in device pixels (+-1 px; run at DPR 1 / 1.5 / 2) ----------------------------------------------
    void graphGeometryAndColoursDark() { graphGeometry(true); }
    void graphGeometryAndColoursLight() { graphGeometry(false); }

    void graphBordersRingAndSizeAtEveryDpr() {
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.5, ramp(6, 0.5, 100 * MiB, 200 * MiB)));
        const double dpr = g->devicePixelRatioF();
        QCOMPARE(g->size(), QSize(395, 80));
        const QImage img = render(g.get());
        const int t = std::max(1, int(std::floor(dpr)));
        QCOMPARE(img.width(), int(std::lround(395 * dpr)));
        QCOMPARE(img.height(), int(std::lround(80 * dpr)));
        for(const int x : {0, img.width() - 1}) QCOMPARE(px(img, x, img.height() / 2), QColor(87, 87, 87));
        for(const int y : {0, img.height() - 1}) QCOMPARE(px(img, img.width() / 2, y), QColor(87, 87, 87));
        QCOMPARE(px(img, t, img.height() / 2), QColor(56, 56, 56));                  // ring just inside the border, over the tint
        QCOMPARE(px(img, img.width() - 1 - t, img.height() / 2), QColor(56, 56, 56));
        QCOMPARE(px(img, img.width() / 2, t), QColor(56, 56, 56));
        QCOMPARE(px(img, img.width() / 2, img.height() - 1 - t), QColor(56, 56, 56));
    }

    void noDataDrawsOnlyBackgroundAndGrid() {
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.0, {}));
        const QImage img = render(g.get());
        QCOMPARE(countColour(img, QColor(96, 205, 255)), 0);
        QCOMPARE(countColour(img, QColor(60, 92, 107)), 0);       // no tint without a sample
        QCOMPARE(countColour(img, QColor(255, 255, 255)), 0);     // no line, no label
        QVERIFY(g->speedText().isEmpty());
        QVERIFY(countColour(img, QColor(48, 56, 60)) > 100);      // grid beyond the (zero) progress
    }

    void speedLineAndLabelFollowTheCurrentSpeedAndHideWhenPaused() {
        auto s = ramp(8, 0.6, 50 * MiB, 212 * MiB);
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.6, s));
        QCOMPARE(g->speedText(), QStringLiteral("Velocidade: 212 MB/s"));
        const QImage run = render(g.get());
        const int t = std::max(1, int(std::floor(g->devicePixelRatioF())));
        // the line is one device-pixel row of pure white, plot-wide
        int lineRows = 0;
        for(int y = 0; y < run.height(); ++y) {
            int white = 0;
            for(int x = 0; x < run.width(); ++x) if(px(run, x, y) == QColor(255, 255, 255)) ++white;
            if(white > run.width() * 8 / 10) ++lineRows;
        }
        QCOMPARE(lineRows, t);
        g->setState(ExplorerSpeedGraph::State::Paused);
        QVERIFY(g->speedText().isEmpty());                         // paused: no label ...
        QCOMPARE(countColour(render(g.get()), QColor(255, 255, 255)), 0);   // ... and no line
        g->setState(ExplorerSpeedGraph::State::Cancelling);
        QCOMPARE(g->speedText(), QStringLiteral("Velocidade: 212 MB/s"));   // cancelling keeps them (observed)
        g->setCurrentSpeed(125 * MiB);
        QCOMPARE(g->speedText(), QStringLiteral("Velocidade: 125 MB/s"));
    }

    void labelSitsAboveTheLineRightAlignedAndFlipsBelowAtTheTop() {
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.6, ramp(8, 0.6, 50 * MiB, 100 * MiB)));
        g->setCurrentSpeed(50 * MiB);
        const QImage img = render(g.get());
        const double dpr = g->devicePixelRatioF();
        // find the line row, then look for label ink (white) in the 14 device rows above it, right part only
        int lineY = -1;
        for(int y = 0; y < img.height() && lineY < 0; ++y) {
            int white = 0;
            for(int x = 0; x < img.width(); ++x) if(px(img, x, y) == QColor(255, 255, 255)) ++white;
            if(white > img.width() * 8 / 10) lineY = y;
        }
        QVERIFY(lineY > 0);
        const QRect above(img.width() / 2, std::max(0, lineY - int(16 * dpr)), img.width() / 2 - int(2 * dpr), int(15 * dpr));
        const QRect below(img.width() / 2, lineY + std::max(1, int(std::floor(dpr))), img.width() / 2 - int(2 * dpr), int(15 * dpr));
        QVERIFY(countInk(img, above, true) > 8);
        QCOMPARE(countInk(img, below, true), 0);
    }

    void curveStartsAtTheLeftEdgeAtTheFirstSampleValue() {
        // Measured: the curve touches the left edge of the plot at the height of the first sample (no ramp from the corner).
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.5, ramp(6, 0.5, 100 * MiB, 100 * MiB)));
        const QImage img = render(g.get());
        const int t = std::max(1, int(std::floor(g->devicePixelRatioF())));
        const int x = 2 * t;                                       // first plot column
        int top = -1;
        for(int y = 2 * t; y < img.height() - 2 * t && top < 0; ++y) if(px(img, x, y) == QColor(96, 205, 255)) top = y;
        QVERIFY(top > 2 * t);
        // flat series: first column and a column at 40 % of the progress have the same top
        const int mid = int(img.width() * 0.2);
        int topMid = -1;
        for(int y = 2 * t; y < img.height() - 2 * t && topMid < 0; ++y) if(px(img, mid, y) == QColor(96, 205, 255)) topMid = y;
        QVERIFY2(qAbs(top - topMid) <= 1, qPrintable(QStringLiteral("%1 vs %2").arg(top).arg(topMid)));
    }

    void scaleStartsWithThePeakAtHalfAndRescalesAboveSeventyPercent() {
        ExplorerSpeedGraph g;
        g.appendSample({0.05, 100 * MiB, 1});
        QVERIFY(qAbs(g.peakFraction() - 0.5) < 1e-9);               // measured: the first curve peaks at ~half the height
        g.appendSample({0.10, 130 * MiB, 1});                       // 0.65: no rescale yet (the tallest frames sat at 60..71 %)
        QVERIFY(qAbs(g.peakFraction() - 0.65) < 1e-9);
        const double before = g.axisMax();
        g.appendSample({0.15, 143 * MiB, 1});                       // 0.715 > 0.70: the whole curve is redrawn smaller
        QVERIFY(qAbs(g.peakFraction() - 0.5) < 1e-9);               // the new axis maximum is twice the peak
        // Two Windows frames showed every height scaled by 0.69..0.71 when the peak crossed ~70 %
        const double factor = before / g.axisMax();
        QVERIFY2(factor >= 0.69 && factor <= 0.71, qPrintable(QString::number(factor)));
    }

    void ringBufferKeepsTheWholeTransferInsideItsCapacity() {
        ExplorerSpeedGraph g;
        double bytes = 0;
        constexpr int n = 5000;
        for(int i = 1; i <= n; ++i) {
            QVERIFY(g.appendSample({double(i) / n, 10000.0, 1.0}));
            bytes += 10000.0;
        }
        const auto s = g.samples();
        QVERIFY2(s.size() <= g.capacity(), qPrintable(QString::number(s.size())));
        QVERIFY(s.size() > 256);
        double sum = 0;
        for(int i = 0; i < s.size(); ++i) {
            if(i) QVERIFY(s[i].fraction >= s[i - 1].fraction);
            QVERIFY(qAbs(s[i].bytesPerSecond - 10000.0) < 1e-6);
            sum += s[i].bytesPerSecond * s[i].intervalSeconds;
        }
        QVERIFY(qAbs(sum - bytes) < 1.0);                            // merging conserves bytes and time
        QCOMPARE(s.last().fraction, 1.0);
        QVERIFY(!g.appendSample({0.5, 1.0, 1.0}));                   // x never goes backwards
    }

    void graphIsAccessibleWithNameAndCurrentSpeed() {
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(true, ExplorerSpeedGraph::State::Running, 0.6, ramp(8, 0.6, 50 * MiB, 212 * MiB)));
        QAccessibleInterface* a = QAccessible::queryAccessibleInterface(g.get());
        QVERIFY(a);
        QCOMPARE(a->role(), QAccessible::Graphic);
        QVERIFY(!a->text(QAccessible::Name).isEmpty());
        QCOMPARE(a->text(QAccessible::Value), QStringLiteral("Velocidade: 212 MB/s"));
        g->setState(ExplorerSpeedGraph::State::Paused);
        QCOMPARE(a->text(QAccessible::Value), QStringLiteral("Pausado"));
    }

    // ---- dialog: modes, themes, texts -----------------------------------------------------------------------------------------------
    void modesHaveTheMeasuredSizeInBothThemes() {
        for(const bool dark : {true, false}) {
            DialogFixture fx;
            QVERIFY(fx.dialog);
            fx.dialog->setDarkTheme(dark);
            fx.dialog->show();
            QCOMPARE(fx.dialog->size(), QSize(449, 165));           // offscreen: no shadow margin
            auto* more = fx.child<QPushButton>("transferDetailsButton");
            QTest::mouseClick(more, Qt::LeftButton);
            QCOMPARE(fx.dialog->size(), QSize(449, 287));
            QCOMPARE(fx.child<ExplorerSpeedGraph>("transferSpeedGraph")->geometry(), QRect(27, 90, 395, 80));
            QCOMPARE(fx.child<QLabel>("transferDetailName")->geometry().y(), 181);
            QTest::mouseClick(more, Qt::LeftButton);
            QCOMPARE(fx.dialog->size(), QSize(449, 165));
        }
    }

    void windowIsAFramelessIndependentTopLevelWithRoundedCorners() {
        DialogFixture fx;
        fx.dialog->show();
        QVERIFY(fx.dialog->windowFlags() & Qt::FramelessWindowHint);
        QVERIFY(fx.dialog->isWindow());
        QVERIFY(!fx.dialog->parentWidget());
        QVERIFY(fx.dialog->testAttribute(Qt::WA_TranslucentBackground));   // offscreen always composes
        const QImage img = render(fx.dialog.get());
        QCOMPARE(QColor::fromRgba(img.pixel(0, 0)).alpha(), 0);            // the four corners are transparent ...
        QCOMPARE(QColor::fromRgba(img.pixel(img.width() - 1, 0)).alpha(), 0);
        QCOMPARE(QColor::fromRgba(img.pixel(0, img.height() - 1)).alpha(), 0);
        QCOMPARE(QColor::fromRgba(img.pixel(img.width() - 1, img.height() - 1)).alpha(), 0);
        QCOMPARE(QColor::fromRgba(img.pixel(224, 0)).alpha(), 255);        // ... the straight edges are not
        // radius 8: the arc runs from (0,8) to (8,0): the diagonal pixel (1,1) is outside, (6,6) is inside
        QCOMPARE(QColor::fromRgba(img.pixel(1, 1)).alpha(), 0);
        QVERIFY(QColor::fromRgba(img.pixel(6, 6)).alpha() > 200);
    }

    void bodyTitleBarAndSeparatorColoursPerTheme() {
        for(const bool dark : {true, false}) {
            DialogFixture fx;
            fx.dialog->setDarkTheme(dark);
            fx.dialog->show();
            const auto t = ExplorerDialogTheme::of(dark);
            const QImage img = render(fx.dialog.get());
            QCOMPARE(px(img, 10, 60), t.body);                              // below the title strip
            QCOMPARE(px(img, 200, 5), t.titleBar);                          // title strip (30 px + border)
            QCOMPARE(px(img, 224, 120), t.separator);                       // collapsed footer separator row
            QCOMPARE(px(img, 224, 0), t.border);                            // 1 px border (top edge)
            QCOMPARE(px(img, 0, 100), t.border);
        }
    }

    void barColoursPerThemeAndState() {
        for(const bool dark : {true, false}) {
            DialogFixture fx;
            fx.dialog->setPauseAvailable(true);
            fx.dialog->setDarkTheme(dark);
            fx.dialog->show();
            fx.dialog->setPercent(60);
            const auto t = ExplorerDialogTheme::of(dark);
            auto* bar = fx.child<QProgressBar>("transferProgress");
            const auto at = [&](int x256) { const QImage i = bar->grab().toImage(); return QColor(i.pixel(i.width() * x256 / 256, i.height() / 2)); };
            QCOMPARE(at(64), t.barFill);
            QCOMPARE(at(250), t.barTrack);                                  // beyond 60 %
            fx.dialog->applyTransferState(ExplorerTransferController::State::Paused, true);
            QCOMPARE(at(64), t.barPaused);
            QCOMPARE(bar->geometry(), QRect(27, 90, 395, 15));
            const QImage edge = bar->grab().toImage();
            QCOMPARE(QColor(edge.pixel(0, 7)), t.barBorder);
        }
    }

    void detailsPreferenceIsRememberedBetweenWindowsAndRuns() {
        QVERIFY(!ExplorerTransferDialog::rememberedDetailsExpanded());
        {
            DialogFixture fx;
            QVERIFY(!fx.dialog->detailsExpanded());                         // default: Mais detalhes (collapsed)
            QTest::mouseClick(fx.child<QPushButton>("transferDetailsButton"), Qt::LeftButton);
            QVERIFY(fx.dialog->detailsExpanded());
        }
        QVERIFY(ExplorerTransferDialog::rememberedDetailsExpanded());
        {
            DialogFixture next;                                              // a later operation opens expanded
            QVERIFY(next.dialog->detailsExpanded());
            QCOMPARE(next.dialog->size(), QSize(449, 287));
            QCOMPARE(next.child<QPushButton>("transferDetailsButton")->text(), QStringLiteral("Menos detalhes"));
            QTest::mouseClick(next.child<QPushButton>("transferDetailsButton"), Qt::LeftButton);
        }
        QVERIFY(!ExplorerTransferDialog::rememberedDetailsExpanded());
        QVERIFY(!DialogFixture().dialog->detailsExpanded());
    }

    void severalWindowsCascadeInsteadOfStackingExactly() {
        DialogFixture a, b, c;
        a.dialog->show(); b.dialog->show(); c.dialog->show();
        QCOMPARE(b.dialog->pos(), a.dialog->pos() + QPoint(32, 32));
        QCOMPARE(c.dialog->pos(), a.dialog->pos() + QPoint(64, 64));
        QVERIFY(a.dialog->isVisible() && b.dialog->isVisible() && c.dialog->isVisible());   // independent windows, all alive
    }

    void textsFollowTheObservedWording() {
        DialogFixture fx;
        fx.dialog->show();
        auto* summary = fx.child<QLabel>("transferSummary");
        QCOMPARE(QTextDocumentFragment_plain(summary->text()), QStringLiteral("Copiando 1 item de src para dst1"));
        fx.dialog->setFilesProcessed(0, 4021);
        QCOMPARE(QTextDocumentFragment_plain(summary->text()), QStringLiteral("Copiando 4.021 itens de src para dst1"));
        fx.dialog->setDetailsExpanded(true, false);
        constexpr std::uint64_t total = 3ULL << 30;
        fx.dialog->setDataTransferred(1ULL << 30, total);
        fx.dialog->setFilesProcessed(21, 4021);
        QCOMPARE(fx.child<QLabel>("transferDetailItems")->text(), QStringLiteral("Itens restantes: 4.000 (2,00 GB)"));
        fx.dialog->setRemainingTime(75);
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 1 minuto e 15 segundos"));
        fx.dialog->setRemainingTime(0);
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Calculando…"));
    }

    void discoveringItemsUntilTheOperationIsPrepared() {
        // a fresh dialog (before libfm announces the items) says so
        QTemporaryDir d;
        QFile f(d.filePath(QStringLiteral("x"))); QVERIFY(f.open(QIODevice::WriteOnly)); f.close();
        Fm::FilePathList list{Fm::FilePath::fromLocalPath(d.filePath(QStringLiteral("x")).toLocal8Bit().constData())};
        Fm::FileOperation op(Fm::FileOperation::Copy, list);
        std::unique_ptr<ExplorerTransferDialog> raw(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
        QVERIFY(raw->discovering());
        QCOMPARE(raw->findChild<QLabel*>(QStringLiteral("transferSummary"))->text(), QStringLiteral("Descobrindo itens"));
        raw->setPrepared();
        QVERIFY(!raw->discovering());
    }

    void titleSaysPausandoBeforeTheAckAndCancelandoEmptiesTheEta() {
        DialogFixture fx;
        fx.dialog->setPauseAvailable(true);
        fx.dialog->setPercent(41);
        fx.dialog->setRemainingTime(5);
        using S = ExplorerTransferController::State;
        fx.dialog->applyTransferState(S::Pausing, false);
        QCOMPARE(fx.dialog->windowTitle(), QStringLiteral("Pausando - 41% concluído"));    // observed in the light-theme frames
        QCOMPARE(fx.child<QLabel>("transferPercent")->text(), QStringLiteral("Pausando - 41% concluído"));
        fx.dialog->applyTransferState(S::Paused, true);
        QCOMPARE(fx.dialog->windowTitle(), QStringLiteral("Pausado - 41% concluído"));
        fx.dialog->applyTransferState(S::Running, false);
        fx.dialog->applyTransferState(S::Cancelling, false);
        QCOMPARE(fx.dialog->windowTitle(), QStringLiteral("Cancelando - 41% concluído"));
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante:"));   // observed: empty
        QCOMPARE(fx.dialog->speedGraph()->state(), ExplorerSpeedGraph::State::Cancelling);   // graph stays blue (observed)
    }

    void graphFollowsTheLiveFeedOncePerSecond() {
        DialogFixture fx;
        qint64 now = 0;
        fx.dialog->setClockForTesting([&now] { return now; });
        constexpr std::uint64_t total = 100'000'000;
        fx.dialog->setDataTransferred(0, total);                          // baseline
        now = 400; fx.dialog->setDataTransferred(4'000'000, total);       // < 1 s: ignored
        now = 900; fx.dialog->setDataTransferred(9'000'000, total);
        QCOMPARE(fx.dialog->speedSamples().size(), 0);
        now = 1000; fx.dialog->setDataTransferred(10'000'000, total);     // the second sample point
        QCOMPARE(fx.dialog->speedSamples().size(), 1);
        QCOMPARE(fx.dialog->speedSamples().first().bytesPerSecond, 10'000'000.0);
        now = 1500; fx.dialog->setDataTransferred(12'000'000, total);
        QCOMPARE(fx.dialog->speedSamples().size(), 1);
        now = 2000; fx.dialog->setDataTransferred(20'000'000, total);
        QCOMPARE(fx.dialog->speedSamples().size(), 2);
        QCOMPARE(fx.dialog->speedGraph()->samples().size(), 2);           // the graph model got them
    }

    // ---- conflict and error pages ---------------------------------------------------------------------------------------------------
    void singleConflictHasTheThreeMeasuredChoices() {
        ExplorerConflictDialog::FileFacts s{QStringLiteral("grande-2g5.bin"), QStringLiteral("src"), 2684354560ULL, QDateTime::currentDateTime()};
        ExplorerConflictDialog::FileFacts d{QStringLiteral("grande-2g5.bin"), QStringLiteral("dst1"), 2684354560ULL, QDateTime::currentDateTime()};
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(
            QStringLiteral("Copiando 1 item de <a href=\"#\">src</a> para <a href=\"#\">dst1</a>"), s, d));
        dlg->show();
        QCOMPARE(dlg->windowTitle(), QStringLiteral("Substituir ou Ignorar Arquivos"));
        QCOMPARE(dlg->headline(), QStringLiteral("O destino já tem um arquivo chamado \"grande-2g5.bin\""));
        QCOMPARE(dlg->optionCount(), 3);
        QCOMPARE(dlg->optionButton(0)->text(), QStringLiteral("Substituir o arquivo no destino"));
        QCOMPARE(dlg->optionButton(1)->text(), QStringLiteral("Ignorar este arquivo"));
        QCOMPARE(dlg->optionButton(2)->text(), QStringLiteral("Comparar informações para ambos os arquivos"));
        QCOMPARE(dlg->size(), QSize(449, 286));
        // measured rows: x 27..421, y 103 / 144 / 185, 40 px tall
        for(int i = 0; i < 3; ++i) QCOMPARE(dlg->optionButton(i)->geometry(), QRect(27, 103 + 41 * i, 395, 40));
        QTest::keyClick(dlg.get(), Qt::Key_Down);
        QTest::keyClick(dlg.get(), Qt::Key_Return);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Skip);
    }

    void multipleConflictsAnnounceTheCount() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::multiple(QStringLiteral("Copiando 40 itens"), 40));
        QCOMPARE(dlg->headline(), QStringLiteral("O destino tem 40 arquivos com os mesmos nomes"));
        QCOMPARE(dlg->optionButton(0)->text(), QStringLiteral("Substituir os arquivos no destino"));
        QCOMPARE(dlg->optionButton(1)->text(), QStringLiteral("Ignorar estes arquivos"));
        QCOMPARE(dlg->optionButton(2)->text(), QStringLiteral("Deixe-me decidir para cada arquivo"));
        dlg->show();
        QTest::mouseClick(dlg->optionButton(0), Qt::LeftButton);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Replace);
    }

    void escapeCancelsAndComparisonMapsTheTwoCheckboxes() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::multiple(QStringLiteral("x"), 2));
        dlg->show();
        QTest::keyClick(dlg.get(), Qt::Key_Escape);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Cancel);
        std::unique_ptr<ExplorerConflictDialog> one(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        using R = ExplorerConflictDialog::Result;
        one->setCompareChoiceForTesting(true, true);  QCOMPARE(one->compare(), R::KeepBoth);
        one->setCompareChoiceForTesting(true, false); QCOMPARE(one->compare(), R::Replace);
        one->setCompareChoiceForTesting(false, true); QCOMPARE(one->compare(), R::Skip);
        one->setCompareChoiceForTesting(false, false); QCOMPARE(one->compare(), R::Cancel);
        QCOMPARE(ExplorerConflictDialog::numberedName(QStringLiteral("grande-2g5.bin"), 2), QStringLiteral("grande-2g5 (2).bin"));
        QCOMPARE(ExplorerConflictDialog::numberedName(QStringLiteral("LEIAME"), 3), QStringLiteral("LEIAME (3)"));
    }

    void errorPageOffersRetryAndCancel() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::error(
            QStringLiteral("Arquivo em Uso"), QStringLiteral("A ação não pode ser concluída.\nFeche o arquivo e tente novamente."), {}));
        dlg->show();
        QCOMPARE(dlg->windowTitle(), QStringLiteral("Arquivo em Uso"));
        QCOMPARE(dlg->size(), QSize(449, 268));
        QVERIFY(dlg->retryButton() && dlg->cancelButton());
        QCOMPARE(dlg->retryButton()->text(), QStringLiteral("Tentar novamente"));
        QCOMPARE(dlg->cancelButton()->text(), QStringLiteral("Cancelar"));
        // measured 104 x 23 with the right edge at 318; the button grows to the caption + 7 px per side when the font is wider (text-fit contract)
        QVERIFY(dlg->retryButton()->width() >= 104);
        QCOMPARE(dlg->retryButton()->geometry().right() + 1, 318);
        QCOMPARE(dlg->retryButton()->geometry().y(), 184);
        QCOMPARE(dlg->retryButton()->height(), 23);
        QCOMPARE(dlg->cancelButton()->geometry(), QRect(330, 184, 92, 23));
        QTest::mouseClick(dlg->retryButton(), Qt::LeftButton);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Retry);
    }

    void conflictPagesFollowTheTheme() {
        for(const char* theme : {"dark", "light"}) {
            qputenv("EXPLORER_TRANSFER_THEME", theme);
            std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::multiple(QStringLiteral("x"), 3));
            dlg->show();
            const auto t = ExplorerDialogTheme::of(QByteArray(theme) == "dark");
            const QImage img = render(dlg.get());
            QCOMPARE(px(img, 10, 60), t.body);
            QCOMPARE(px(img, 224, 240), t.separator);                              // footer separator of the options page
        }
        qunsetenv("EXPLORER_TRANSFER_THEME");
    }

    // Capture only: with EXPLORER_TEST_ARTIFACTS set, renders the dialog in the states of the Windows frames (dark and light) into
    // <dir>/transfer-dialog-w5/*.png (DPR 1, grab); without it nothing is written. The series imitates the VM run (hog-slowed copy).
    void capturesStatesWhenArtifactsRequested() {
        const QString artifacts = qEnvironmentVariable("EXPLORER_TEST_ARTIFACTS");
        if(artifacts.isEmpty()) return;
        const QString dir = QDir(artifacts).filePath(QStringLiteral("transfer-dialog-w5"));
        QVERIFY(QDir().mkpath(dir));
        using S = ExplorerTransferController::State;
        constexpr std::uint64_t total = std::uint64_t(2684354560ULL);
        for(const bool dark : {true, false}) {
            const QString th = dark ? QStringLiteral("dark") : QStringLiteral("light");
            const auto save = [&](QWidget* w, const QString& name) {
                QVERIFY(QTest::qWaitForWindowExposed(w));
                QCoreApplication::processEvents();
                QVERIFY2(w->grab().toImage().save(QDir(dir).filePath(th + QLatin1Char('-') + name + QStringLiteral(".png"))), qPrintable(name));
            };
            const auto feed = [&](DialogFixture& fx, int pct) {
                qint64 now = 0;
                fx.dialog->setClockForTesting([&now] { return now; });
                fx.dialog->setDataTransferred(0, total);
                // 1.6 GB/s cache burst, a dip, then a slow climb (shape of the measured run)
                static const double mbps[] = {380, 260, 120, 60, 22, 24, 26, 28, 33, 40, 48, 56, 64, 76, 90, 104, 118, 140, 168, 205, 216, 224, 230, 218, 212, 216};
                double done = 0;
                for(const double v : mbps) {
                    now += 1000; done += v * MiB;
                    if(done >= total * pct / 100.0) break;
                    fx.dialog->setDataTransferred(std::uint64_t(done), total);
                }
                fx.dialog->setPercent(pct);
            };
            {   // compact, running 64 %
                DialogFixture fx; fx.dialog->setPauseAvailable(true); fx.dialog->setDarkTheme(dark);
                fx.dialog->setFilesProcessed(0, 1); fx.dialog->show(); feed(fx, 64);
                save(fx.dialog.get(), QStringLiteral("compact-running-64"));
            }
            {   // expanded, running 82 %
                DialogFixture fx; fx.dialog->setPauseAvailable(true); fx.dialog->setDarkTheme(dark);
                fx.dialog->show(); fx.dialog->setDetailsExpanded(true, false); feed(fx, 82);
                fx.dialog->setRemainingTime(5);
                fx.dialog->setFilesProcessed(0, 1);
                save(fx.dialog.get(), QStringLiteral("expanded-running-82"));
                fx.dialog->applyTransferState(S::Pausing, false);
                save(fx.dialog.get(), QStringLiteral("expanded-pausing-82"));
                fx.dialog->applyTransferState(S::Paused, true);
                save(fx.dialog.get(), QStringLiteral("expanded-paused-82"));
                fx.dialog->applyTransferState(S::Running, false);
                fx.dialog->applyTransferState(S::Cancelling, false);
                save(fx.dialog.get(), QStringLiteral("expanded-cancelling-82"));
            }
            {   // many files
                DialogFixture fx; fx.dialog->setPauseAvailable(true); fx.dialog->setDarkTheme(dark);
                fx.dialog->setFilesProcessed(0, 4021); fx.dialog->show(); fx.dialog->setDetailsExpanded(true, false);
                feed(fx, 36); fx.dialog->setRemainingTime(75);
                save(fx.dialog.get(), QStringLiteral("expanded-many-files-36"));
            }
            qputenv("EXPLORER_TRANSFER_THEME", dark ? "dark" : "light");
            {
                ExplorerConflictDialog::FileFacts s{QStringLiteral("grande-2g5.bin"), QStringLiteral("src"), 2684354560ULL, QDateTime(QDate(2026, 11, 25), QTime(11, 14))};
                ExplorerConflictDialog::FileFacts d{QStringLiteral("grande-2g5.bin"), QStringLiteral("dst1"), 2684354560ULL, QDateTime(QDate(2026, 11, 25), QTime(11, 14))};
                const QString link = QStringLiteral("<a href=\"#\" style=\"color:%1;text-decoration:none\">%2</a>");
                const QString col = ExplorerDialogTheme::of(dark).link.name();
                std::unique_ptr<ExplorerConflictDialog> one(ExplorerConflictDialog::single(
                    QStringLiteral("Copiando 1 item de %1 para %2").arg(link.arg(col, QStringLiteral("src")), link.arg(col, QStringLiteral("dst1"))), s, d));
                one->show(); save(one.get(), QStringLiteral("conflict-single"));
                std::unique_ptr<ExplorerConflictDialog> many(ExplorerConflictDialog::multiple(
                    QStringLiteral("Copiando 40 itens de %1 para %2").arg(link.arg(col, QStringLiteral("small")), link.arg(col, QStringLiteral("dst1"))), 40));
                many->show(); save(many.get(), QStringLiteral("conflict-multiple"));
                ExplorerConflictDialog::FileFacts f{QStringLiteral("bloqueado.txt"), QString(), 100000, QDateTime(QDate(2026, 11, 25), QTime(11, 36))};
                std::unique_ptr<ExplorerConflictDialog> err(ExplorerConflictDialog::error(QStringLiteral("Arquivo em Uso"),
                    QStringLiteral("A ação não pode ser concluída porque o arquivo está aberto em outro programa.\nFeche o arquivo e tente novamente."), f));
                err->show(); save(err.get(), QStringLiteral("error-in-use"));
            }
            qputenv("EXPLORER_TRANSFER_THEME", "dark");
        }
    }

private:
    static QString QTextDocumentFragment_plain(const QString& html) {
        QString out;
        bool inTag = false;
        for(const QChar c : html) { if(c == QLatin1Char('<')) inTag = true; else if(c == QLatin1Char('>')) inTag = false; else if(!inTag) out += c; }
        return out;
    }

    void graphGeometry(bool dark) {
        const auto c = ExplorerSpeedGraph::colors(dark, ExplorerSpeedGraph::State::Running);
        // 50 % progress, a rising series that stays below the line of the label rows used below
        std::unique_ptr<ExplorerSpeedGraph> g(makeGraph(dark, ExplorerSpeedGraph::State::Running, 0.5, ramp(10, 0.5, 20 * MiB, 80 * MiB)));
        g->setCurrentSpeed(80 * MiB);
        const QImage img = render(g.get());
        const double dpr = g->devicePixelRatioF();
        const int t = std::max(1, int(std::floor(dpr)));
        const int x0 = 2 * t, plotW = img.width() - 4 * t;
        const int edge = x0 + int(std::lround(0.5 * plotW));
        const auto near1 = [&](int got, int want, const char* what) { QVERIFY2(qAbs(got - want) <= 1, what); };
        // tint ends at the progress; beyond it the background
        int lastTint = -1;
        const int rowY = dev(g.get(), 4);                           // top rows: above the curve, above the grid rows
        for(int x = x0; x < img.width() - 2 * t; ++x) if(px(img, x, rowY) == c.tint || px(img, x, rowY) == c.gridIn) lastTint = x;
        near1(lastTint + 1, edge, "progress edge");
        QCOMPARE(px(img, edge + dev(g.get(), 10), rowY), c.background);
        // 9 vertical grid lines at 1 + 39.2 k (graph-local, 96 dpi)
        for(int k = 1; k <= 9; ++k) {
            const int x = dev(g.get(), 1 + 39.2 * k);
            const QColor want = x < edge ? c.gridIn : c.gridOut;
            QCOMPARE(px(img, x, rowY), want);
        }
        // 4 horizontal grid rows (17, 32, 48, 63), split at the edge
        const int speedRow = lineRow(img, c.line);
        QVERIFY(speedRow > 0);
        for(const int row : {17, 32, 48, 63}) {
            if(qAbs(dev(g.get(), row) - speedRow) < t) continue;      // the speed line covers this grid row
            QCOMPARE(px(img, edge + dev(g.get(), 20), dev(g.get(), row)), c.gridOut);
        }
        // ring and border
        QCOMPARE(px(img, 0, img.height() / 2), c.border);
        QCOMPARE(px(img, t, rowY), c.ring);
        // curve: fill colour at the bottom of the plot under the progress, nothing beyond it
        const int bottomRow = img.height() - 2 * t - 1;
        QCOMPARE(px(img, x0 + 3, bottomRow), c.fill);
        QVERIFY(px(img, edge + dev(g.get(), 15), bottomRow) != c.fill);
        // the label ink uses the line colour
        QVERIFY(countColour(img, c.line, QRect(img.width() / 2, 0, img.width() / 2, img.height())) > 20);
    }
};

int main(int argc, char** argv) {
    // The test never touches the real profile: the persisted "Menos/Mais detalhes" goes to a temporary file.
    QTemporaryDir confDir;
    qputenv("EXPLORER_TRANSFER_DIALOG_CONF", confDir.filePath(QStringLiteral("transfer-dialog.conf")).toLocal8Bit());
    qputenv("EXPLORER_TRANSFER_THEME", "dark");
    qputenv("EXPLORER_TRANSFER_ANIMATION", "0");
    qunsetenv("LANGUAGE");
    qputenv("LC_ALL", "pt_BR.UTF-8");
    QApplication app(argc, argv);
    TransferDialogTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_transferdlg.moc"
