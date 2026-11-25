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
#include <QElapsedTimer>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QPointer>
#include <QTest>
#include <QTimer>
#include <fcntl.h>
#include <functional>
#include <gio/gio.h>
#include <memory>
#include <unistd.h>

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

// Source and destination trees for the conflict tests: every path is relative to the temp root; `sourcesTopLevel` are the items of the copy.
struct ConflictFixture {
    QTemporaryDir root;
    Fm::FilePathList sources;
    std::unique_ptr<Fm::FileOperation> operation;
    std::unique_ptr<ExplorerTransferDialog> dialog;
    ConflictFixture(const QStringList& sourceFiles, const QStringList& destFiles, const QStringList& sourcesTopLevel) {
        const auto write = [&](const QString& rel, const char* content) {
            QDir().mkpath(QFileInfo(root.filePath(rel)).absolutePath());
            QFile f(root.filePath(rel));
            if(f.open(QIODevice::WriteOnly)) { f.write(content); f.close(); }
        };
        QDir().mkpath(root.filePath(QStringLiteral("dst1")));
        for(const QString& f : sourceFiles) write(QStringLiteral("src/") + f, "new");
        for(const QString& f : destFiles) write(QStringLiteral("dst1/") + f, "old");
        for(const QString& t : sourcesTopLevel) sources.push_back(Fm::FilePath::fromLocalPath(root.filePath(QStringLiteral("src/") + t).toLocal8Bit().constData()));
        operation = std::make_unique<Fm::FileOperation>(Fm::FileOperation::Copy, sources);
        dialog.reset(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(operation.get())));
        dialog->setSourceFiles(sources);
        dialog->setDestPath(Fm::FilePath::fromLocalPath(root.filePath(QStringLiteral("dst1")).toLocal8Bit().constData()));
        dialog->setPrepared();
    }
    Fm::FileInfo info(const QString& rel) const {
        const Fm::FilePath p = Fm::FilePath::fromLocalPath(root.filePath(rel).toLocal8Bit().constData());
        GFileInfo* gi = g_file_query_info(p.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
        return Fm::FileInfo(Fm::GFileInfoPtr{gi, false}, p, p.parent());
    }
    // What the engine receives when libfm finds `rel` in both places.
    Fm::FileOperationJob::FileExistsAction ask(const QString& rel) {
        Fm::FilePath newDest;
        return dialog->askRename(info(QStringLiteral("src/") + rel), info(QStringLiteral("dst1/") + rel), newDest);
    }
};

// Runs `act` on the next conflict/error page that is shown (the page is modal, exec() blocks the caller: the driver is a timer in
// that nested loop). Keys go to the widget that has the focus, as a real keyboard does.
QTimer* drivePage(std::function<void(ExplorerConflictDialog*)> act) {
    auto* t = new QTimer(qApp);
    t->setInterval(5);
    QObject::connect(t, &QTimer::timeout, t, [t, act] {
        for(QWidget* w : QApplication::topLevelWidgets())
            if(auto* d = qobject_cast<ExplorerConflictDialog*>(w); d && d->isVisible()) {
                t->stop();
                t->deleteLater();
                act(d);
                return;
            }
    });
    t->start();
    return t;
}
void press(ExplorerConflictDialog* d, int key, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QWidget* target = d->focusWidget() ? d->focusWidget() : d;
    QTest::keyClick(target, Qt::Key(key), mods);
}
// True when a nested event loop ran inside `call` (a modal page was shown): a 0 ms timer cannot fire otherwise.
template<typename F> bool runsEventLoop(F call) {
    bool fired = false;
    QTimer::singleShot(0, qApp, [&fired] { fired = true; });
    call();
    const bool ran = fired;
    QCoreApplication::processEvents();   // let the timer go if it did not fire
    return ran;
}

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
        ExplorerConflictDialog::setInputShieldMsForTesting(0);   // most tests answer a page the instant it is shown; the shield tests set it back
    }
    void init() { ExplorerTransferDialog::forgetRememberedDetails(); ExplorerConflictDialog::setInputShieldMsForTesting(0); }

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

    void aLargePeakJumpRescalesToTwicePeakInOneStepNotMeasuredOnWindows() {
        // Windows frames only showed a 0.69..0.71 rescale (peak 52 -> 36 of 76 px). A jump far beyond that is NOT measured: the app
        // applies the same rule (axis = 2 x peak), so the new peak sits at half the plot height whatever the factor was.
        auto* g = new ExplorerSpeedGraph;
        std::unique_ptr<ExplorerSpeedGraph> keep(g);
        g->setSamples({{0.1, 10 * MiB, 1.0}, {0.2, 12 * MiB, 1.0}});
        const double before = g->peakFraction();
        QVERIFY(qAbs(before - 0.6) < 0.1);                                   // 12 vs axis 20: still the first scale
        g->appendSample({0.3, 400 * MiB, 1.0});                              // 33x jump
        QVERIFY2(qAbs(g->peakFraction() - 0.5) < 1e-9, "the new peak is drawn at half the height");
        g->appendSample({0.4, 8 * MiB, 1.0});                                // falling back never shrinks the axis (incremental path)
        QVERIFY(qAbs(g->peakFraction() - 0.5) < 1e-9);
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
        fx.dialog->setRemainingTime(0);   // libfm's "less than a second left" after an estimate: measured Windows stays at 5 s, not "Calculando"
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 5 segundos"));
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
        now = 400; fx.dialog->setDataTransferred(4'000'000, total);       // well under a second: ignored
        now = 700; fx.dialog->setDataTransferred(7'000'000, total);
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

    void liveFeedJitterDoesNotDropSamples() {
        // libfm calls setDataTransferred every second tick of a 500 ms QTimer: the intervals scatter around 1000 ms (975..1025 seen).
        DialogFixture fx;
        qint64 now = 0;
        fx.dialog->setClockForTesting([&now] { return now; });
        constexpr std::uint64_t total = 1'000'000'000;
        fx.dialog->setDataTransferred(0, total);
        std::uint64_t bytes = 0;
        int expected = 0;
        for(const int step : {975, 1025, 990, 1010, 980, 1020, 999, 1001}) {
            now += step; bytes += std::uint64_t(step) * 10'000;     // 10 MB/s
            fx.dialog->setDataTransferred(bytes, total);
            QCOMPARE(fx.dialog->speedSamples().size(), ++expected);
        }
        for(const ExplorerTransferDialog::SpeedSample& sample : fx.dialog->speedSamples()) QVERIFY(qAbs(sample.bytesPerSecond - 10'000'000.0) < 1.0);
    }

    void estimateOfZeroAfterTheFirstOneMeansAlmostDone() {
        DialogFixture fx;
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Calculando…"));
        fx.dialog->setRemainingTime(0);                                  // no estimate yet: still calculating
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Calculando…"));
        fx.dialog->setRemainingTime(40);
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 40 segundos"));
        fx.dialog->setRemainingTime(0);                                  // under a second left: the measured row stays at 5 s
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 5 segundos"));
        fx.dialog->setRemainingTime(0xFFFFFFFFu);                        // the largest 32-bit estimate must not wrap into a small one
        QCOMPARE(fx.child<QLabel>("transferDetailRemaining")->text(), QStringLiteral("Tempo restante: Cerca de 1193046 horas e 29 minutos"));
    }

    void refreshingTenTimesASecondDoesNotFloodTheScreenReader() {
        DialogFixture fx;
        fx.dialog->setPauseAvailable(true);
        qint64 now = 0;
        fx.dialog->setClockForTesting([&now] { return now; });
        fx.dialog->setDataTransferred(0, 1000);
        now = 1000; fx.dialog->setDataTransferred(300, 1000);
        fx.dialog->setPercent(30);
        ExplorerSpeedGraph* graph = fx.dialog->speedGraph();
        const int before = graph->accessibilityAnnouncements();
        struct StyleCounter final : QObject {
            int n = 0;
            bool eventFilter(QObject*, QEvent* e) override { if(e->type() == QEvent::StyleChange) ++n; return false; }
        } counter;
        fx.child<QProgressBar>("transferProgress")->installEventFilter(&counter);
        const int& styleChanges = counter.n;
        for(int i = 0; i < 20; ++i) fx.dialog->applyTransferState(ExplorerTransferController::State::Running, false);   // the controller's 100 ms tick
        QCOMPARE(graph->accessibilityAnnouncements(), before);                   // same value: not announced again
        QCOMPARE(styleChanges, 0);                                               // the bar is not re-polished 10 times a second either
        graph->setCurrentSpeed(1234.0 * MiB);                                    // positive control: a real change IS announced
        QCOMPARE(graph->accessibilityAnnouncements(), before + 1);
        QCOMPARE(fx.dialog->speedGraph()->samples().size(), 1);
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
        // The page opens by itself: it must not open on the destructive row (Windows does; here a stray Enter only skips).
        QCOMPARE(dlg->focusedOption(), 1);
        press(dlg.get(), Qt::Key_Up);                 // an explicit move to the first row...
        QCOMPARE(dlg->focusedOption(), 0);
        press(dlg.get(), Qt::Key_Return);             // ...and an explicit Enter on it
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Replace);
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

    // ---- keyboard on the conflict page: focus == highlight == what Enter/Space send to the engine -----------------------------------------
    void keyboardNeverReplacesWithoutAnExplicitChoice_data() {
        QTest::addColumn<bool>("multiple");
        QTest::addColumn<QString>("keys");
        for(const bool multiple : {false, true})
            for(const char* keys : {"", "Tab", "Tab,Tab", "Tab,Tab,Tab", "Tab,Tab,Tab,Tab", "Backtab", "Backtab,Backtab", "Backtab,Backtab,Backtab",
                                    "Down", "Down,Down", "Down,Down,Down", "Up", "Up,Up", "Up,Up,Up", "Tab,Backtab", "Down,Up,Tab", "Tab,Tab,Backtab"})
                QTest::newRow(qPrintable(QStringLiteral("%1 [%2]").arg(multiple ? QStringLiteral("vários") : QStringLiteral("um"), QString::fromLatin1(keys))))
                    << multiple << QString::fromLatin1(keys);
    }
    void keyboardNeverReplacesWithoutAnExplicitChoice() {
        QFETCH(bool, multiple);
        QFETCH(QString, keys);
        using R = ExplorerConflictDialog::Result;
        std::unique_ptr<ExplorerConflictDialog> dlg(multiple ? ExplorerConflictDialog::multiple(QStringLiteral("x"), 5)
                                                             : ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        dlg->show();
        for(const QString& k : keys.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            if(k == QLatin1String("Tab")) press(dlg.get(), Qt::Key_Tab);
            else if(k == QLatin1String("Backtab")) press(dlg.get(), Qt::Key_Backtab, Qt::ShiftModifier);
            else if(k == QLatin1String("Down")) press(dlg.get(), Qt::Key_Down);
            else press(dlg.get(), Qt::Key_Up);
        }
        const int focused = dlg->focusedOption();
        // the drawn highlight is on the focused row and on no other one
        const QImage img = render(dlg.get());
        const auto t = ExplorerDialogTheme::of(true);
        for(int i = 0; i < 3; ++i) {
            const QRect r = dlg->optionButton(i)->geometry();
            QCOMPARE(px(img, r.right() - 12, r.center().y()) == t.optionFill, i == focused);
        }
        press(dlg.get(), Qt::Key_Return);
        if(focused < 0) {   // the focus left the rows (it is on the window's own controls): Enter must not have chosen a row
            QVERIFY(dlg->result() != R::Replace);
            return;
        }
        const R expected[3] = {R::Replace, R::Skip, R::DecideEach};
        QCOMPARE(dlg->result(), expected[focused]);                        // the action sent is the one of the focused (highlighted) row
        if(dlg->result() == R::Replace) QVERIFY2(!keys.isEmpty(), "replace without any key pressed");
        if(keys.isEmpty()) QCOMPARE(dlg->result(), R::Skip);               // a bare Enter on the freshly opened page only skips
    }

    void spaceActsOnTheFocusedRowLikeEnter_data() {
        QTest::addColumn<int>("tabs");
        QTest::addColumn<int>("expected");
        QTest::newRow("opens on Ignorar") << 0 << int(ExplorerConflictDialog::Result::Skip);
        QTest::newRow("Tab to Comparar") << 1 << int(ExplorerConflictDialog::Result::DecideEach);
    }
    void spaceActsOnTheFocusedRowLikeEnter() {
        QFETCH(int, tabs);
        QFETCH(int, expected);
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        dlg->show();
        for(int i = 0; i < tabs; ++i) press(dlg.get(), Qt::Key_Tab);
        press(dlg.get(), Qt::Key_Space);
        QCOMPARE(int(dlg->result()), expected);
    }

    void pointerMovementMovesTheFocusSoEnterAndSpaceActOnTheRowUnderIt() {
        using R = ExplorerConflictDialog::Result;
        for(const int key : {int(Qt::Key_Space), int(Qt::Key_Return)}) {
            std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
            dlg->show();
            QMouseEvent move(QEvent::MouseMove, QPointF(30, 10), dlg->optionButton(2)->mapToGlobal(QPointF(30, 10)), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(dlg->optionButton(2), &move);          // the pointer moves over "Comparar"
            QCOMPARE(dlg->focusedOption(), 2);                              // highlight and focus moved together
            press(dlg.get(), key);
            QCOMPARE(dlg->result(), R::DecideEach);                         // (the old code sent the row focused by Tab, not the hovered one)
        }
    }

    void aPointerRestingUnderTheNewPageDoesNotMoveTheFocus() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        dlg->show();
        QEnterEvent enter(QPointF(30, 10), QPointF(30, 10), QPointF(30, 10));
        QApplication::sendEvent(dlg->optionButton(0), &enter);              // the pointer was already over "Substituir" when the page opened
        QCOMPARE(dlg->focusedOption(), 1);
        press(dlg.get(), Qt::Key_Return);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Skip);
    }

    void aHeldEnterDoesNotRepeatAndEscapeAfterTabCancels() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::multiple(QStringLiteral("x"), 5));
        dlg->show();
        QKeyEvent repeat(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString(), true);   // auto-repeat of a key held from before
        QApplication::sendEvent(dlg->focusWidget(), &repeat);
        QVERIFY(dlg->isVisible());                                           // not answered by the repeat
        press(dlg.get(), Qt::Key_Up);                                        // focus on "Substituir"
        QCOMPARE(dlg->focusedOption(), 0);
        press(dlg.get(), Qt::Key_Escape);
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Cancel);     // Esc is a cancel, never the focused row
        QVERIFY(!dlg->isVisible());
    }

    void closeButtonIsACancelNeverAReplace() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        dlg->show();
        dlg->close();
        QCOMPARE(dlg->result(), ExplorerConflictDialog::Result::Cancel);
    }

    // ---- what the engine receives (askRename), driven through the real modal pages ---------------------------------------------------
    void engineGetsSkipFromABareEnterAndOverwriteOnlyFromAnExplicitReplace() {
        using A = Fm::FileOperationJob;
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Return); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::SKIP);
        }
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Up); press(d, Qt::Key_Return); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::OVERWRITE);
        }
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Up); press(d, Qt::Key_Escape); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::CANCEL);              // Esc on the Replace row still cancels
        }
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            drivePage([](ExplorerConflictDialog* d) { d->close(); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::CANCEL);              // X
        }
    }

    void ignoreTheseFilesIsRememberedAndTheEnterDefaultOfTheManyPageIsTheSafeRow() {
        using A = Fm::FileOperationJob;
        ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                           {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
        QString headline;
        drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Return); });
        QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::SKIP);
        QCOMPARE(headline, QStringLiteral("O destino tem 2 arquivos com os mesmos nomes"));
        QVERIFY(!runsEventLoop([&] { QCOMPARE(fx.ask(QStringLiteral("b.txt")), A::SKIP); }));   // remembered: no second page
    }

    void cancelOnTheManyPageStopsAndOverwriteAllIsOnlyAnExplicitChoice() {
        using A = Fm::FileOperationJob;
        {
            ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                               {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Up); press(d, Qt::Key_Escape); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::CANCEL);
        }
        {
            ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                               {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Up); press(d, Qt::Key_Return); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), A::OVERWRITE);
            QVERIFY(!runsEventLoop([&] { QCOMPARE(fx.ask(QStringLiteral("b.txt")), A::OVERWRITE); }));
        }
    }

    void theAnnouncedCountIncludesTheFilesInsideCollidingFolders() {
        // "Substituir todos" also overwrites what is inside the folders that exist on both sides: the headline counts those files.
        ConflictFixture fx({QStringLiteral("pasta/um.txt"), QStringLiteral("pasta/dois.txt"), QStringLiteral("pasta/novo.txt"), QStringLiteral("pasta/sub/tres.txt")},
                           {QStringLiteral("pasta/um.txt"), QStringLiteral("pasta/dois.txt"), QStringLiteral("pasta/sub/tres.txt"), QStringLiteral("pasta/so-destino.txt")},
                           {QStringLiteral("pasta")});
        fx.dialog->setCollisionLimitsForTesting(20000, 0);
        QString headline;
        drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Escape); });
        QCOMPARE(fx.ask(QStringLiteral("pasta/um.txt")), Fm::FileOperationJob::CANCEL);
        QCOMPARE(headline, QStringLiteral("O destino tem 3 arquivos com os mesmos nomes"));
        const QByteArrayList src{fx.root.filePath(QStringLiteral("src/pasta")).toUtf8()};
        const QByteArray dst = fx.root.filePath(QStringLiteral("dst1")).toUtf8();
        const auto exact = ExplorerTransferDialog::countCollisions(src, dst, 20000, 0);   // no time budget: a loaded machine must not make it inexact
        QCOMPARE(exact.collisions, 3);
        QVERIFY(!exact.truncated);
        // the bound counts every entry read: at exactly the number of entries it is still exact, one less is a lower bound
        QVERIFY(!ExplorerTransferDialog::countCollisions(src, dst, exact.visited, 0).truncated);
        const auto cut = ExplorerTransferDialog::countCollisions(src, dst, exact.visited - 1, 0);
        QVERIFY(cut.truncated);
        QVERIFY(cut.collisions <= 3);                                       // a lower bound (which entry is last depends on the directory order)
    }

    // ---- R-1/R-2: the count runs on the GUI thread with the job parked: bounded in entries AND time, and honest about it ---------------
    void aHugeSourceAgainstAnEmptyDestinationIsCutShortInsteadOfFreezingTheWindow() {
        QTemporaryDir root;
        QVERIFY(QDir().mkpath(root.filePath(QStringLiteral("src/grande"))));
        QVERIFY(QDir().mkpath(root.filePath(QStringLiteral("dst/grande"))));   // exists on both sides, but holds none of the names
        const int total = 30000;
        for(int i = 0; i < total; ++i) {
            const QByteArray path = root.filePath(QStringLiteral("src/grande/arquivo-%1").arg(i)).toUtf8();
            const int fd = ::open(path.constData(), O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
            QVERIFY(fd >= 0);
            ::close(fd);
        }
        const QByteArrayList src{root.filePath(QStringLiteral("src/grande")).toUtf8()};
        const QByteArray dst = root.filePath(QStringLiteral("dst")).toUtf8();
        QElapsedTimer t;
        t.start();
        const auto r = ExplorerTransferDialog::countCollisions(src, dst);
        QVERIFY2(t.elapsed() < 1500, qPrintable(QStringLiteral("took %1 ms").arg(t.elapsed())));
        QVERIFY(r.truncated);                       // 30 000 entries read > the 20 000 limit, although none of them exists in the destination
        QVERIFY2(r.visited <= 20000, qPrintable(QStringLiteral("visited %1").arg(r.visited)));
        QCOMPARE(r.collisions, 0);
        // The time budget cuts it too, whatever the entry limit says (0 = no entry limit).
        const auto timed = ExplorerTransferDialog::countCollisions(src, dst, 0, 1);
        QVERIFY(timed.truncated);
        QVERIFY2(timed.visited < total, qPrintable(QStringLiteral("visited %1").arg(timed.visited)));
        // Control: neither bound hit -> the whole tree was read and the answer is exact.
        const auto all = ExplorerTransferDialog::countCollisions(src, dst, 0, 0);
        QVERIFY(!all.truncated);
        QCOMPARE(all.visited, total + 1);
        QCOMPARE(all.collisions, 0);
    }

    void aTruncatedCountIsAnnouncedAsAtLeastNeverAsExact() {
        const QStringList names{QStringLiteral("pasta/a.txt"), QStringLiteral("pasta/b.txt"), QStringLiteral("pasta/c.txt"), QStringLiteral("pasta/d.txt"), QStringLiteral("pasta/e.txt")};
        {   // positive control: the whole tree fits the limits -> exact
            ConflictFixture fx(names, names, {QStringLiteral("pasta")});
            fx.dialog->setCollisionLimitsForTesting(20000, 0);
            QString headline;
            drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Escape); });
            QCOMPARE(fx.ask(QStringLiteral("pasta/a.txt")), Fm::FileOperationJob::CANCEL);
            QCOMPARE(headline, QStringLiteral("O destino tem 5 arquivos com os mesmos nomes"));
        }
        {   // the walk is cut after 4 entries (the folder and 3 files): 3 are known, there are more
            ConflictFixture fx(names, names, {QStringLiteral("pasta")});
            fx.dialog->setCollisionLimitsForTesting(4, 0);
            QString headline;
            drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Escape); });
            QCOMPARE(fx.ask(QStringLiteral("pasta/a.txt")), Fm::FileOperationJob::CANCEL);
            QCOMPARE(headline, QStringLiteral("Há pelo menos 3 arquivos com os mesmos nomes"));
        }
    }

    void collisionHeadlineAgreesInNumberAndStatesTheMinimum() {
        const auto h = [](int n, bool atLeast) {
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::multiple(QStringLiteral("x"), n, nullptr, atLeast));
            return d->headline();
        };
        QCOMPARE(h(1, false), QStringLiteral("O destino tem 1 arquivo com o mesmo nome"));
        QCOMPARE(h(2, false), QStringLiteral("O destino tem 2 arquivos com os mesmos nomes"));
        QCOMPARE(h(1, true), QStringLiteral("Há pelo menos 1 arquivo com o mesmo nome"));
        QCOMPARE(h(2, true), QStringLiteral("Há pelo menos 2 arquivos com os mesmos nomes"));
        QCOMPARE(h(20000, true), QStringLiteral("Há pelo menos 20.000 arquivos com os mesmos nomes"));
        QCOMPARE(h(1234567, false), QStringLiteral("O destino tem 1.234.567 arquivos com os mesmos nomes"));
        // the longest sentence the limit itself can produce fits on one line (an elided headline keeps the full text only as a tooltip)
        std::unique_ptr<ExplorerConflictDialog> longest(ExplorerConflictDialog::multiple(QStringLiteral("x"), 20000, nullptr, true));
        QVERIFY2(longest->findChild<QLabel*>(QStringLiteral("conflictHeadline"))->toolTip().isEmpty(), "headline elided");
    }

    void aTruncatedCountBelowTwoStaysOnTheSingleFilePage() {
        // Cut short with 0 or 1 known collisions: nothing says "many", so the page of this one file is shown (as for any single conflict).
        ConflictFixture fx({QStringLiteral("pasta/a.txt"), QStringLiteral("pasta/b.txt"), QStringLiteral("pasta/c.txt"), QStringLiteral("pasta/d.txt")},
                           {QStringLiteral("pasta/a.txt")}, {QStringLiteral("pasta")});
        fx.dialog->setCollisionLimitsForTesting(3, 0);
        QString headline;
        drivePage([&headline](ExplorerConflictDialog* d) { headline = d->headline(); press(d, Qt::Key_Return); });
        QCOMPARE(fx.ask(QStringLiteral("pasta/a.txt")), Fm::FileOperationJob::SKIP);
        QVERIFY2(headline.startsWith(QStringLiteral("O destino já tem um arquivo chamado")), qPrintable(headline));
    }

    // ---- R-3: "Tentar novamente" only where a retry can succeed ---------------------------------------------------------------------
    void anErrorThatNoRetryCanFixOffersOnlyIgnoreAndCancel() {
        using A = Fm::Job::ErrorAction;
        const auto run = [](GQuark domain, int code, const QString& how, bool* hasRetry, bool* hasSkip) {
            DialogFixture fx;
            drivePage([&](ExplorerConflictDialog* d) {
                *hasRetry = d->retryButton() != nullptr;
                *hasSkip = d->skipButton() != nullptr;
                if(how == QLatin1String("enter")) press(d, Qt::Key_Return);
                else if(how == QLatin1String("cancel")) d->cancelButton()->click();
                else d->skipButton()->click();
            });
            GError* e = g_error_new_literal(domain, code, "Cannot copy a directory into itself!");
            const A got = fx.dialog->error(e, Fm::Job::ErrorSeverity::MODERATE);
            g_error_free(e);
            return got;
        };
        bool retry = true, skip = false;
        QCOMPARE(run(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, QStringLiteral("enter"), &retry, &skip), A::CONTINUE);   // the focus is on the harmless choice
        QVERIFY(!retry);
        QVERIFY(skip);
        QCOMPARE(run(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, QStringLiteral("skip"), &retry, &skip), A::CONTINUE);
        QCOMPARE(run(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, QStringLiteral("cancel"), &retry, &skip), A::ABORT);
        // control: a permission or I/O error can be fixed by the user and retried
        retry = false;
        QCOMPARE(run(G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, QStringLiteral("enter"), &retry, &skip), A::RETRY);
        QVERIFY(retry);
    }

    void skipCancelErrorPageHasNoRetryButtonAndKeepsTheLayout() {
        std::unique_ptr<ExplorerConflictDialog> dlg(ExplorerConflictDialog::error(QStringLiteral("Erro"), QStringLiteral("x"), {}, nullptr,
                                                                                 ExplorerConflictDialog::ErrorChoices::SkipCancel));
        dlg->show();
        QVERIFY(!dlg->retryButton());
        QVERIFY(dlg->skipButton() && dlg->cancelButton());
        QCOMPARE(dlg->skipButton()->text(), QStringLiteral("Ignorar"));
        QCOMPARE(dlg->cancelButton()->text(), QStringLiteral("Cancelar"));
        QVERIFY(dlg->skipButton()->geometry().right() < dlg->cancelButton()->geometry().left());
        QCOMPARE(dlg->skipButton()->geometry().right() + 1, dlg->chrome()->margin() + 318);   // the right edge of the measured "Tentar novamente" slot
        QCOMPARE(dlg->focusWidget(), dlg->skipButton());
    }

    // ---- R-5: a double click on "Substituir" must not answer the page that opens in its place ----------------------------------------
    void aDoubleClickOnSubstituirCannotAnswerTheNextPage() {
        using R = ExplorerConflictDialog::Result;
        ExplorerConflictDialog::setInputShieldMsForTesting(400);
        std::unique_ptr<ExplorerConflictDialog> a(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        a->show();
        QTest::qWait(450);                                                   // the user looked at page A and clicked "Substituir" (explicit)
        QTest::mouseClick(a->optionButton(0), Qt::LeftButton);
        QCOMPARE(a->result(), R::Replace);
        std::unique_ptr<ExplorerConflictDialog> b(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
        b->show();                                                           // page B opens in the same place, the 2nd click of the double click follows
        QTest::mouseClick(b->optionButton(0), Qt::LeftButton);
        QTest::mouseDClick(b->optionButton(0), Qt::LeftButton);
        QVERIFY(b->isVisible());
        QCOMPARE(b->result(), R::Cancel);                                    // nothing was answered
        QTest::keyClick(b.get(), Qt::Key_Return);                            // nor does an Enter / Space typed meanwhile
        QTest::keyClick(b.get(), Qt::Key_Space);
        QVERIFY(b->isVisible());
        QTest::qWait(450);                                                   // positive control: after the shield the same click answers
        QTest::mouseClick(b->optionButton(0), Qt::LeftButton);
        QCOMPARE(b->result(), R::Replace);
        QVERIFY(!b->isVisible());
    }

    void theInputShieldCoversEveryAnsweringButtonButNeverEscapeOrClose() {
        using R = ExplorerConflictDialog::Result;
        ExplorerConflictDialog::setInputShieldMsForTesting(400);
        {
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::error(QStringLiteral("Erro"), QStringLiteral("x"), {}, nullptr,
                                                                                   ExplorerConflictDialog::ErrorChoices::RetrySkipCancel));
            d->show();
            QTest::mouseClick(d->retryButton(), Qt::LeftButton);
            QTest::mouseClick(d->skipButton(), Qt::LeftButton);
            QTest::mouseClick(d->cancelButton(), Qt::LeftButton);
            QTest::keyClick(d.get(), Qt::Key_Return);
            QVERIFY(d->isVisible());
            QCOMPARE(d->result(), R::Cancel);
            QTest::qWait(450);
            QTest::mouseClick(d->retryButton(), Qt::LeftButton);
            QCOMPARE(d->result(), R::Retry);
        }
        {
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::multiple(QStringLiteral("x"), 3));
            d->show();
            QTest::keyClick(d.get(), Qt::Key_Escape);                         // giving up is never held back
            QVERIFY(!d->isVisible());
            QCOMPARE(d->result(), R::Cancel);
        }
        {
            std::unique_ptr<ExplorerConflictDialog> d(ExplorerConflictDialog::single(QStringLiteral("x"), {}, {}));
            d->show();
            QTest::keyClick(d.get(), Qt::Key_Down);                           // arrows only move the focus, also inside the shield
            QCOMPARE(d->focusedOption(), 2);
            d->close();
            QVERIFY(!d->isVisible());
        }
    }

    // ---- R-6/R-7: minimised progress window, and the progress window destroyed while a page is open -----------------------------------
    void aMinimisedProgressWindowIsRestoredBeforeAConflictOrErrorPage() {
        {
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            fx.dialog->show();
            fx.dialog->showMinimized();
            QVERIFY(fx.dialog->isMinimized());
            bool minimisedWhilePageIsOpen = true;
            drivePage([&](ExplorerConflictDialog* d) { minimisedWhilePageIsOpen = fx.dialog->isMinimized(); press(d, Qt::Key_Return); });
            QCOMPARE(fx.ask(QStringLiteral("a.txt")), Fm::FileOperationJob::SKIP);
            QVERIFY(!minimisedWhilePageIsOpen);
        }
        {
            DialogFixture fx;
            fx.dialog->show();
            fx.dialog->showMinimized();
            QVERIFY(fx.dialog->isMinimized());
            bool minimisedWhilePageIsOpen = true;
            drivePage([&](ExplorerConflictDialog* d) { minimisedWhilePageIsOpen = fx.dialog->isMinimized(); d->cancelButton()->click(); });
            GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "falhou");
            QCOMPARE(fx.dialog->error(e, Fm::Job::ErrorSeverity::MODERATE), Fm::Job::ErrorAction::ABORT);
            g_error_free(e);
            QVERIFY(!minimisedWhilePageIsOpen);
        }
    }

    void theProgressWindowDestroyedWhileAPageIsOpenCancelsWithoutAPageDeletedTwice() {
        using A = Fm::FileOperationJob;
        const auto destroyLater = [](std::function<void()> kill) { QTimer::singleShot(40, qApp, std::move(kill)); };
        {   // single-file page
            ConflictFixture fx({QStringLiteral("a.txt")}, {QStringLiteral("a.txt")}, {QStringLiteral("a.txt")});
            destroyLater([&fx] { fx.dialog.reset(); });
            Fm::FilePath unused;
            const auto got = fx.dialog->askRename(fx.info(QStringLiteral("src/a.txt")), fx.info(QStringLiteral("dst1/a.txt")), unused);
            QCOMPARE(got, A::CANCEL);
            QVERIFY(!fx.dialog);
        }
        {   // many-files page
            ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                               {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
            destroyLater([&fx] { fx.dialog.reset(); });
            Fm::FilePath unused;
            QCOMPARE(fx.dialog->askRename(fx.info(QStringLiteral("src/a.txt")), fx.info(QStringLiteral("dst1/a.txt")), unused), A::CANCEL);
            QVERIFY(!fx.dialog);
        }
        {   // error page
            DialogFixture fx;
            destroyLater([&fx] { fx.dialog.reset(); });
            GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "falhou");
            QCOMPARE(fx.dialog->error(e, Fm::Job::ErrorSeverity::MODERATE), Fm::Job::ErrorAction::ABORT);
            g_error_free(e);
            QVERIFY(!fx.dialog);
        }
        {   // the comparison page ("Conflito de Arquivo") opened by "Deixe-me decidir para cada arquivo"
            ConflictFixture fx({QStringLiteral("a.txt"), QStringLiteral("b.txt")}, {QStringLiteral("a.txt"), QStringLiteral("b.txt")},
                               {QStringLiteral("a.txt"), QStringLiteral("b.txt")});
            drivePage([](ExplorerConflictDialog* d) { press(d, Qt::Key_Down); press(d, Qt::Key_Return); });   // Ignorar -> Deixe-me decidir
            auto* watch = new QTimer(qApp);
            watch->setInterval(5);
            bool compareShown = false;
            QObject::connect(watch, &QTimer::timeout, watch, [&] {
                for(QWidget* w : QApplication::topLevelWidgets())
                    if(w->objectName() == QLatin1String("explorerTransferCompare") && w->isVisible()) {
                        compareShown = true;
                        watch->stop();
                        fx.dialog.reset();                                  // the owner dies inside the nested comparison loop
                        return;
                    }
            });
            watch->start();
            Fm::FilePath unused;
            QCOMPARE(fx.dialog->askRename(fx.info(QStringLiteral("src/a.txt")), fx.info(QStringLiteral("dst1/a.txt")), unused), A::CANCEL);
            delete watch;
            QVERIFY(compareShown);
            QVERIFY(!fx.dialog);
        }
    }

    // ---- error() by severity -------------------------------------------------------------------------------------------------------
    void errorsBelowModerateAreSwallowedWithoutAPage() {
        using Sev = Fm::Job::ErrorSeverity;
        DialogFixture fx;
        for(const Sev severity : {Sev::UNKNOWN, Sev::WARNING, Sev::MILD}) {
            GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "pasta ilegível");
            Fm::Job::ErrorAction got = Fm::Job::ErrorAction::ABORT;
            QPointer<QTimer> watchdog = drivePage([](ExplorerConflictDialog* d) { d->close(); });   // a page here is a failure: close it instead of hanging
            const bool ranLoop = runsEventLoop([&] { got = fx.dialog->error(e, severity); });
            delete watchdog.data();
            QVERIFY(!ranLoop);                                                       // no modal page, nothing to answer
            QCOMPARE(got, Fm::Job::ErrorAction::CONTINUE);                           // the copy goes on (never an abort of the whole job)
            g_error_free(e);
        }
    }

    void moderateErrorOffersRetryIgnoreAndCancelWithTheRightActions_data() {
        QTest::addColumn<int>("severity");
        QTest::addColumn<QString>("how");
        QTest::addColumn<int>("expected");
        using A = Fm::Job::ErrorAction;
        for(const auto sev : {Fm::Job::ErrorSeverity::MODERATE, Fm::Job::ErrorSeverity::SEVERE}) {
            const QString n = sev == Fm::Job::ErrorSeverity::MODERATE ? QStringLiteral("moderado") : QStringLiteral("grave");
            QTest::newRow(qPrintable(n + QStringLiteral(" Tentar novamente"))) << int(sev) << QStringLiteral("retry") << int(A::RETRY);
            QTest::newRow(qPrintable(n + QStringLiteral(" Ignorar"))) << int(sev) << QStringLiteral("skip") << int(A::CONTINUE);
            QTest::newRow(qPrintable(n + QStringLiteral(" Cancelar"))) << int(sev) << QStringLiteral("cancel") << int(A::ABORT);
            QTest::newRow(qPrintable(n + QStringLiteral(" Esc"))) << int(sev) << QStringLiteral("esc") << int(A::ABORT);
            QTest::newRow(qPrintable(n + QStringLiteral(" X"))) << int(sev) << QStringLiteral("close") << int(A::ABORT);
            QTest::newRow(qPrintable(n + QStringLiteral(" Enter (foco inicial)"))) << int(sev) << QStringLiteral("enter") << int(A::RETRY);
        }
    }
    void moderateErrorOffersRetryIgnoreAndCancelWithTheRightActions() {
        QFETCH(int, severity);
        QFETCH(QString, how);
        QFETCH(int, expected);
        DialogFixture fx;
        bool hasSkip = false;
        drivePage([&](ExplorerConflictDialog* d) {
            hasSkip = d->skipButton() && d->retryButton() && d->cancelButton();
            if(how == QLatin1String("retry")) d->retryButton()->click();
            else if(how == QLatin1String("skip")) d->skipButton()->click();
            else if(how == QLatin1String("cancel")) d->cancelButton()->click();
            else if(how == QLatin1String("esc")) press(d, Qt::Key_Escape);
            else if(how == QLatin1String("close")) d->close();
            else press(d, Qt::Key_Return);
        });
        GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "falhou");
        const auto got = fx.dialog->error(e, Fm::Job::ErrorSeverity(severity));
        g_error_free(e);
        QVERIFY(hasSkip);
        QCOMPARE(int(got), expected);
    }

    void criticalErrorOnlyAcknowledges() {
        DialogFixture fx;
        bool onlyOk = false;
        QString okText;
        drivePage([&](ExplorerConflictDialog* d) {
            onlyOk = !d->retryButton() && !d->skipButton() && d->cancelButton();
            okText = d->cancelButton()->text();
            press(d, Qt::Key_Return);
        });
        GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "disco cheio");
        const auto got = fx.dialog->error(e, Fm::Job::ErrorSeverity::CRITICAL);
        g_error_free(e);
        QVERIFY(onlyOk);
        QCOMPARE(okText, QStringLiteral("OK"));
        QCOMPARE(got, Fm::Job::ErrorAction::ABORT);      // the job is already cancelled by the engine; there is nothing to retry
    }

    void errorMessageFromTheSystemIsSanitisedLikeFileNames() {
        DialogFixture fx;
        QString shown;
        drivePage([&](ExplorerConflictDialog* d) { shown = d->headline(); d->cancelButton()->click(); });
        GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, "falha em \xE2\x80\xAE" "txt.exe");   // U+202E right-to-left override
        fx.dialog->error(e, Fm::Job::ErrorSeverity::MODERATE);
        g_error_free(e);
        QVERIFY(!shown.contains(QChar(0x202E)));
        QVERIFY(shown.contains(QChar(0xFFFD)));
    }

    // ---- "Manter ambos": names ------------------------------------------------------------------------------------------------------
    void numberedNamesHandleDotfilesFoldersAndMultipleExtensions_data() {
        QTest::addColumn<QByteArray>("name");
        QTest::addColumn<bool>("directory");
        QTest::addColumn<QByteArray>("expected");
        QTest::newRow("extension") << QByteArray("relatório.txt") << false << QByteArray("relatório (2).txt");
        QTest::newRow("no extension") << QByteArray("LEIAME") << false << QByteArray("LEIAME (2)");
        QTest::newRow("dotfile") << QByteArray(".bashrc") << false << QByteArray(".bashrc (2)");
        QTest::newRow("dotfile with extension") << QByteArray(".config.json") << false << QByteArray(".config (2).json");
        QTest::newRow("tar.gz") << QByteArray("backup.tar.gz") << false << QByteArray("backup (2).tar.gz");
        QTest::newRow("TAR.XZ") << QByteArray("Backup.TAR.xz") << false << QByteArray("Backup (2).TAR.xz");
        QTest::newRow("two dots") << QByteArray("a.b.c") << false << QByteArray("a.b (2).c");
        QTest::newRow("trailing dot") << QByteArray("a.") << false << QByteArray("a. (2)");
        QTest::newRow("folder with a dot") << QByteArray("relatório.2026") << true << QByteArray("relatório.2026 (2)");
        QTest::newRow("not utf-8") << QByteArray("caf\xE9.txt") << false << QByteArray("caf\xE9 (2).txt");
    }
    void numberedNamesHandleDotfilesFoldersAndMultipleExtensions() {
        QFETCH(QByteArray, name);
        QFETCH(bool, directory);
        QFETCH(QByteArray, expected);
        QCOMPARE(ExplorerConflictDialog::numberedNameBytes(name, 2, directory), expected);
        if(QString::fromUtf8(name).toUtf8() == name)
            QCOMPARE(ExplorerConflictDialog::numberedName(QString::fromUtf8(name), 2, directory), QString::fromUtf8(expected));
    }

    void keepBothUsesTheRealNameBytesAndTheFirstFreeNumber() {
        QTemporaryDir root;
        const QByteArray dir = root.path().toLocal8Bit();
        const auto touch = [&](const QByteArray& name) { const int fd = ::open(QByteArray(dir + "/" + name).constData(), O_CREAT | O_WRONLY, 0600); QVERIFY(fd >= 0); ::close(fd); };
        const auto target = [&](const QByteArray& name, bool isDir = false) {
            const Fm::FilePath existing = Fm::FilePath::fromLocalPath(QByteArray(dir + "/" + name).constData());
            return QByteArray(ExplorerTransferDialog::keepBothTarget(existing, isDir).baseName().get());
        };
        touch("caf\xE9.txt");                                    // invalid UTF-8: displayName() would alter it, the path bytes do not
        QCOMPARE(target("caf\xE9.txt"), QByteArray("caf\xE9 (2).txt"));
        touch("caf\xE9 (2).txt");
        touch("caf\xE9 (3).txt");
        QCOMPARE(target("caf\xE9.txt"), QByteArray("caf\xE9 (4).txt"));
        touch(".bashrc");
        QCOMPARE(target(".bashrc"), QByteArray(".bashrc (2)"));
        touch(".bashrc (2)");
        QCOMPARE(target(".bashrc"), QByteArray(".bashrc (3)"));
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral("relatório.2026")));
        QCOMPARE(target("relatório.2026", true), QByteArray("relatório.2026 (2)"));
        touch("a.tar.gz");
        QCOMPARE(target("a.tar.gz"), QByteArray("a (2).tar.gz"));
        QVERIFY(::symlink("/nonexistent", QByteArray(dir + "/b (2).txt").constData()) == 0);   // a dangling link occupies the name as well
        touch("b.txt");
        QCOMPARE(target("b.txt"), QByteArray("b (3).txt"));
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
