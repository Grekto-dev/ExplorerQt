// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The glyph at the left of the address bar is a monochrome silhouette chosen by the type of location, as in the Windows 11 Explorer
// (docs/fidelity/icons-clean-d7.md, .state/p8/ref/REPORT.md section 7). Offscreen widget tests on the real MainWindow/PathBar:
// pixels of the icon (light/dark, the DPR the process runs at, rest and hover) against the app's own raster of each glyph, ink-only
// colour (no hue), the 3:1 contrast gate, and the location -> glyph table. QT_SCALE_FACTOR from CTest sets the DPR.
#include "application.h"
#include "exploreraddressicon.h"
#include "explorericons.h"
#include "mainwindow.h"
#include "tabpage.h"
#include <QtTest>
#include <QDir>
#include <QImage>
#include <QScopeGuard>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QToolButton>
#include <QWidget>
#include <cmath>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/pathbar.h>

using PCManFM::ExplorerAddressIcon::Kind;
namespace AI = PCManFM::ExplorerAddressIcon;

Q_DECLARE_METATYPE(Kind)

namespace {
QPalette darkPalette() {
    QPalette d;
    d.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); d.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
    d.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); d.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
    d.setColor(QPalette::ButtonText, QColor(0xf0, 0xf0, 0xf0));
    return d;
}
QPalette lightPalette() {
    QPalette l; l.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0)); l.setColor(QPalette::WindowText, Qt::black);
    l.setColor(QPalette::Base, Qt::white); l.setColor(QPalette::Text, Qt::black); l.setColor(QPalette::ButtonText, Qt::black);
    return l;
}
double luminance(const QColor& c) {
    auto f = [](double v) { v /= 255.0; return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(c.red()) + 0.7152 * f(c.green()) + 0.0722 * f(c.blue());
}
double contrast(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}
int saturation(const QColor& c) { return qMax(c.red(), qMax(c.green(), c.blue())) - qMin(c.red(), qMin(c.green(), c.blue())); }

// Coverage map (0..1) of an RGBA render
struct Coverage {
    int w = 0, h = 0;
    QVector<double> a;
    double at(int x, int y) const { return (x < 0 || y < 0 || x >= w || y >= h) ? 0.0 : a[y * w + x]; }
};
Coverage coverageOf(const QImage& im) {
    const QImage img = im.convertToFormat(QImage::Format_ARGB32);
    Coverage c; c.w = img.width(); c.h = img.height(); c.a.resize(c.w * c.h);
    for(int y = 0; y < c.h; ++y) for(int x = 0; x < c.w; ++x) c.a[y * c.w + x] = qAlpha(img.pixel(x, y)) / 255.0;
    return c;
}
// Crops a coverage map to the bounding box of its pixels above `thr`.
Coverage tight(const Coverage& c, double thr, QRect* box = nullptr) {
    int x0 = c.w, y0 = c.h, x1 = -1, y1 = -1;
    for(int y = 0; y < c.h; ++y) for(int x = 0; x < c.w; ++x) if(c.at(x, y) > thr) { x0 = qMin(x0, x); y0 = qMin(y0, y); x1 = qMax(x1, x); y1 = qMax(y1, y); }
    Coverage o;
    if(x1 < 0) return o;
    o.w = x1 - x0 + 1; o.h = y1 - y0 + 1; o.a.resize(o.w * o.h);
    for(int y = 0; y < o.h; ++y) for(int x = 0; x < o.w; ++x) o.a[y * o.w + x] = c.at(x0 + x, y0 + y);
    if(box) *box = QRect(x0, y0, o.w, o.h);
    return o;
}
// IoU of the >0.25 masks, both anchored at their top-left corners (the widget places the icon on an integer offset)
double iou(const Coverage& a, const Coverage& b) {
    int inter = 0, uni = 0;
    for(int y = 0; y < qMax(a.h, b.h); ++y) for(int x = 0; x < qMax(a.w, b.w); ++x) {
        const bool pa = a.at(x, y) > 0.25, pb = b.at(x, y) > 0.25;
        inter += pa && pb; uni += pa || pb;
    }
    return uni ? double(inter) / uni : 0.0;
}
}  // namespace

class AddressIconTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    QString dir(const QString& rel) const { return root_.filePath(rel); }
    qreal dpr() const { return qApp->devicePixelRatio(); }
    WinPtr openAt(const QPalette& pal, const Fm::FilePath& path) {
        QApplication::setPalette(pal);
        WinPtr w(new PCManFM::MainWindow(path));
        w->resize(1800, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(400);
        return w;
    }
    static Fm::PathBar* barOf(PCManFM::MainWindow* w) { return w->findChild<Fm::PathBar*>(); }
    static QToolButton* firstSegment(Fm::PathBar* bar) {
        auto* layout = bar->findChild<QScrollArea*>()->widget()->layout();
        for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) return b;
        return nullptr;
    }
    static void park(QWidget* w) {
        QTest::mouseMove(w, QPoint(5, 5)); QTest::mouseMove(w, QPoint(700, 400)); QTest::qWait(30);
        for(auto* child : w->findChildren<QWidget*>()) {
            if(!child->underMouse() || child->rect().contains(child->mapFromGlobal(QCursor::pos()))) continue;
            QEvent leave(QEvent::Leave);
            QCoreApplication::sendEvent(child, &leave);
            child->update();
        }
        QTest::qWait(10);
    }
    static QImage grabWindow(QWidget* w) { QCoreApplication::processEvents(); return w->grab().toImage().convertToFormat(QImage::Format_ARGB32); }

    // What the first crumb paints for its icon: the window is grabbed with the icon and again with a transparent icon of the same
    // size (so nothing moves); every changed pixel inside the segment is icon ink over whatever the bar paints there.
    struct IconPixels {
        bool found = false;
        int changed = 0;
        int maxResidual = 0;        // distance of a changed pixel from the line background -> ink (hue and tint test)
        double minCoreContrast = 99.0;
        QColor ink, core;           // theme text ink, mean colour of the pixels covered >= 90 %
        Coverage cover;             // ink coverage 0..1 (tight box)
    };
    IconPixels iconPixels(PCManFM::MainWindow* w, QToolButton* seg, bool hover) {
        IconPixels r;
        if(hover) { QTest::mouseMove(w, seg->mapTo(w, QPoint(4, seg->height() / 2))); QTest::mouseMove(w, seg->mapTo(w, QPoint(6, seg->height() / 2))); }
        else park(w);
        QTest::qWait(80);
        const QImage with = grabWindow(w);
        const QIcon saved = seg->icon();
        QPixmap blank(seg->iconSize()); blank.fill(Qt::transparent);
        seg->setIcon(QIcon(blank));
        QTest::qWait(80);
        const QImage without = grabWindow(w);
        seg->setIcon(saved);
        QTest::qWait(40);
        if(with.size() != without.size()) return r;
        const qreal d = dpr();
        const QRect box(seg->mapTo(w, QPoint()) * d, seg->size() * d);
        const QString artifacts = qEnvironmentVariable("ADDRESSICON_ARTIFACTS");
        if(!artifacts.isEmpty()) {
            QDir().mkpath(artifacts);
            const QString tag = QStringLiteral("%1/%2-%3-%4").arg(artifacts, QString::number(qHash(seg->property("explorerAddressKind").toInt() + qint64(w->palette().color(QPalette::Window).rgb()) * 31 + hover), 16), QString::number(d), hover ? QStringLiteral("hover") : QStringLiteral("rest"));
            with.copy(box).save(tag + QStringLiteral("-with.png")); without.copy(box).save(tag + QStringLiteral("-without.png"));
        }
        r.ink = seg->palette().color(QPalette::Active, QPalette::ButtonText);
        Coverage cover; cover.w = box.width(); cover.h = box.height(); cover.a.fill(0.0, cover.w * cover.h);
        double sr = 0, sg = 0, sb = 0; int ncore = 0;
        for(int y = box.top(); y <= box.bottom(); ++y) for(int x = box.left(); x <= box.right(); ++x) {
            const QColor p = with.pixelColor(x, y), bg = without.pixelColor(x, y);
            if(qMax(qAbs(p.red() - bg.red()), qMax(qAbs(p.green() - bg.green()), qAbs(p.blue() - bg.blue()))) <= 6) continue;
            ++r.changed;
            const double dr = r.ink.red() - bg.red(), dg = r.ink.green() - bg.green(), db = r.ink.blue() - bg.blue();
            const double n2 = dr * dr + dg * dg + db * db;
            if(n2 < 1) continue;
            const double a = qBound(0.0, ((p.red() - bg.red()) * dr + (p.green() - bg.green()) * dg + (p.blue() - bg.blue()) * db) / n2, 1.0);
            cover.a[(y - box.top()) * cover.w + (x - box.left())] = a;
            const int res = qMax(qAbs(int(std::lround(bg.red() + a * dr)) - p.red()), qMax(qAbs(int(std::lround(bg.green() + a * dg)) - p.green()), qAbs(int(std::lround(bg.blue() + a * db)) - p.blue())));
            r.maxResidual = qMax(r.maxResidual, res);
            if(a >= 0.9) { sr += p.red(); sg += p.green(); sb += p.blue(); ++ncore; r.minCoreContrast = qMin(r.minCoreContrast, contrast(p, bg)); }
        }
        r.found = r.changed > 20 && ncore > 5;
        if(ncore) r.core = QColor(int(sr / ncore + 0.5), int(sg / ncore + 0.5), int(sb / ncore + 0.5));
        r.cover = tight(cover, 0.1);
        return r;
    }
    void expectSilhouette(PCManFM::MainWindow* w, Kind expected, const QString& what) {
        auto* bar = barOf(w); QVERIFY2(bar, qPrintable(what));
        QToolButton* seg = nullptr;
        QTRY_VERIFY2((seg = firstSegment(bar)) != nullptr && seg->isVisible(), qPrintable(what));
        QTRY_COMPARE_WITH_TIMEOUT(seg->property("explorerAddressKind").toInt(), int(expected), 5000);
        QVERIFY2(!seg->icon().isNull(), qPrintable(what));
        if(qEnvironmentVariableIsSet("ADDRESSICON_DEBUG")) qInfo() << "iconSize" << seg->iconSize() << "seg" << seg->size() << "dpr" << dpr() << seg->devicePixelRatioF();
        const IconPixels rest = iconPixels(w, seg, false), hov = iconPixels(w, seg, true);
        for(const IconPixels* shot : {&rest, &hov}) {
            const QString state = what + (shot == &rest ? QStringLiteral(" rest") : QStringLiteral(" hover"));
            QVERIFY2(shot->found, qPrintable(state + QStringLiteral(": no icon ink found (changed %1)").arg(shot->changed)));
            // ink only: every changed pixel lies on the segment bg -> theme ink line (no hue, no second colour)
            QVERIFY2(shot->maxResidual <= 3, qPrintable(state + QStringLiteral(": colour residual %1").arg(shot->maxResidual)));
            // the core of the strokes is the theme's text ink and nothing else, whatever the hover fill below it
            // (pixels covered >= 90 % are within 10 % of the ink-to-surface distance of it: <= 24 of 255 for these themes)
            QVERIFY2(qAbs(shot->core.red() - shot->ink.red()) <= 24 && qAbs(shot->core.green() - shot->ink.green()) <= 24 && qAbs(shot->core.blue() - shot->ink.blue()) <= 24,
                     qPrintable(state + QStringLiteral(": core %1 vs ink %2").arg(shot->core.name(), shot->ink.name())));
            QVERIFY2(saturation(shot->core) <= saturation(shot->ink) + 4, qPrintable(state));
            // the 3:1 gate against the surface under the icon
            QVERIFY2(shot->minCoreContrast >= 3.0, qPrintable(state + QStringLiteral(": contrast %1").arg(shot->minCoreContrast)));
            // which glyph: the best IoU against the app's own raster of all four kinds must be the expected one
            const qreal d = dpr();
            double best = -1, expectedIou = 0; Kind bestKind = expected;
            for(Kind k : {Kind::Home, Kind::Gallery, Kind::Computer, Kind::Network}) {
                const double v = iou(shot->cover, tight(coverageOf(AI::render(k, QSize(16, 16), d, shot->ink)), 0.1));
                if(qEnvironmentVariableIsSet("ADDRESSICON_DEBUG")) { const Coverage t = tight(coverageOf(AI::render(k, QSize(16, 16), d, shot->ink)), 0.1); qInfo() << AI::kindName(k) << v << "cover" << shot->cover.w << shot->cover.h << "render" << t.w << t.h; }
                if(k == expected) expectedIou = v;
                if(v > best) { best = v; bestKind = k; }
            }
            QVERIFY2(bestKind == expected && expectedIou >= 0.8, qPrintable(state + QStringLiteral(": expected %1 iou %2, best %3 (%4)").arg(AI::kindName(expected)).arg(expectedIou).arg(AI::kindName(bestKind)).arg(best)));
        }
        // no colour change from rest to hover
        QVERIFY2(qAbs(rest.core.red() - hov.core.red()) <= 12 && qAbs(rest.core.green() - hov.core.green()) <= 12 && qAbs(rest.core.blue() - hov.core.blue()) <= 12,
                 qPrintable(what + QStringLiteral(": ink changed on hover %1 -> %2").arg(rest.core.name(), hov.core.name())));
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        for(const char* n : {"Downloads", "Documentos", "Imagens", "Musicas", "Videos", "Area de Trabalho", "Biblioteca/Documentos", "Pasta comum/x"})
            QVERIFY(QDir().mkpath(dir(QString::fromUtf8(n))));
        qRegisterMetaType<Kind>("Kind");
    }
    void cleanup() { QApplication::setPalette(lightPalette()); QCoreApplication::processEvents(); }

    // kSilhouetteInFluent is the single revert point: nothing here depends on its value being true. The tests that need the silhouette
    // skip (never pass vacuously) when the constant says otherwise; theRevertPointWorksInBothPositions drives both branches.
    void theConstantAndTheActiveSetAgree() {
        QCOMPARE(AI::silhouetteInFluent(), AI::kSilhouetteInFluent);
        QCOMPARE(AI::silhouetteActive(), AI::kSilhouetteInFluent || PCManFM::ExplorerIcons::cleanSetActive());
    }
    static int maxSaturationOf(const QImage& im) {
        int m = 0;
        for(int y = 0; y < im.height(); ++y) for(int x = 0; x < im.width(); ++x) { const QColor c = im.pixelColor(x, y); if(c.alpha() > 128) m = qMax(m, saturation(c)); }
        return m;
    }
    void theRevertPointWorksInBothPositions() {
        const auto restore = qScopeGuard([] { AI::setSilhouetteInFluentOverride(std::nullopt); });
        auto w = openAt(lightPalette(), Fm::FilePath::fromLocalPath(dir(QStringLiteral("Downloads")).toUtf8().constData()));
        auto* seg = firstSegment(barOf(w.get())); QVERIFY(seg);
        const QSize size(24, 24); const qreal d = dpr();
        const QImage previous = PCManFM::ExplorerIcons::icon(QStringLiteral("computer")).pixmap(size, d).toImage();
        QVERIFY(!previous.isNull());
        QImage silhouette;
        for(const bool on : {true, false, true}) {
            AI::setSilhouetteInFluentOverride(on);
            QCOMPARE(AI::silhouetteInFluent(), on);
            const bool cleanSet = PCManFM::ExplorerIcons::cleanSetActive();
            QCOMPARE(AI::silhouetteActive(), on || cleanSet);      // the Clean set always shows the silhouette
            const QImage got = seg->icon().pixmap(size, d).toImage();    // decided at every paint: no reload, no new window
            QVERIFY(!got.isNull());
            if(on || cleanSet) {
                QVERIFY2(maxSaturationOf(got) <= 12, "the silhouette has a hue");
                QVERIFY2(got != previous, "the silhouette equals the previous icon");
                if(silhouette.isNull()) silhouette = got; else QCOMPARE(got, silhouette);
            } else {
                QCOMPARE(got, previous);                            // Fluent set, switch off: the previous coloured computer icon, pixel for pixel
            }
        }
    }
    // Qt without a working SVG image plugin: the first crumb must keep an icon (the previous one) instead of turning into nothing.
    void aSvgThatCannotBeRasterisedFallsBackToThePreviousIcon() {
        const auto restore = qScopeGuard([] { AI::setSvgSourceOverride(std::nullopt); });
        AI::setSvgSourceOverride(QByteArray("this is not an svg"));
        QVERIFY(AI::render(Kind::Computer, QSize(16, 16), 1.0, Qt::black).isNull());
        auto w = openAt(lightPalette(), Fm::FilePath::fromLocalPath(dir(QStringLiteral("Downloads")).toUtf8().constData()));
        auto* seg = firstSegment(barOf(w.get())); QVERIFY(seg);
        QVERIFY(seg->property("explorerComputer").toBool());       // native root: icon only, no text beside it - the icon is all there is
        const QSize size(24, 24); const qreal d = dpr();
        const QImage got = seg->icon().pixmap(size, d).toImage();
        QVERIFY2(!got.isNull(), "the crumb has no icon at all");
        QCOMPARE(got, PCManFM::ExplorerIcons::icon(QStringLiteral("computer")).pixmap(size, d).toImage());
        const IconPixels rest = iconPixels(w.get(), seg, false);
        QVERIFY2(rest.changed > 20, qPrintable(QStringLiteral("nothing painted for the first crumb (changed %1)").arg(rest.changed)));
    }

    // --- the location -> glyph table (REPORT section 7): the monitor serves every folder, drive, CD, library and the Lixeira
    void kindTable_data() {
        QTest::addColumn<QString>("uri");
        QTest::addColumn<bool>("native");
        QTest::addColumn<Kind>("kind");
        const QString home = root_.path();
        QTest::newRow("Inicio (home folder)") << home << true << Kind::Home;
        QTest::newRow("Inicio, trailing slash") << (home + QLatin1Char('/')) << true << Kind::Home;
        QTest::newRow("Downloads") << dir(QStringLiteral("Downloads")) << true << Kind::Computer;
        QTest::newRow("Documentos") << dir(QStringLiteral("Documentos")) << true << Kind::Computer;
        QTest::newRow("Imagens") << dir(QStringLiteral("Imagens")) << true << Kind::Computer;
        QTest::newRow("Musicas") << dir(QStringLiteral("Musicas")) << true << Kind::Computer;
        QTest::newRow("Videos") << dir(QStringLiteral("Videos")) << true << Kind::Computer;
        QTest::newRow("Area de Trabalho") << dir(QStringLiteral("Area de Trabalho")) << true << Kind::Computer;
        QTest::newRow("Biblioteca") << dir(QStringLiteral("Biblioteca/Documentos")) << true << Kind::Computer;
        QTest::newRow("pasta comum") << dir(QStringLiteral("Pasta comum/x")) << true << Kind::Computer;
        QTest::newRow("unidade / (drive)") << QStringLiteral("/") << true << Kind::Computer;
        QTest::newRow("unidade montada") << QStringLiteral("/media") << true << Kind::Computer;
        QTest::newRow("Lixeira") << QStringLiteral("trash:///") << false << Kind::Computer;
        QTest::newRow("Este Computador") << QStringLiteral("computer:///") << false << Kind::Computer;
        QTest::newRow("Rede") << QStringLiteral("network:///") << false << Kind::Network;
        QTest::newRow("smb") << QStringLiteral("smb://host/share") << false << Kind::Network;
        QTest::newRow("sftp") << QStringLiteral("sftp://host/dir") << false << Kind::Network;
        QTest::newRow("ftp") << QStringLiteral("ftp://host/") << false << Kind::Network;
        QTest::newRow("Galeria") << QStringLiteral("gallery:///") << false << Kind::Gallery;
    }
    void kindTable() {
        QFETCH(QString, uri); QFETCH(bool, native); QFETCH(Kind, kind);
        const Fm::FilePath path = native ? Fm::FilePath::fromLocalPath(uri.toUtf8().constData()) : Fm::FilePath::fromUri(uri.toUtf8().constData());
        QVERIFY(path.isValid());
        QCOMPARE(AI::kindFor(path, root_.path()), kind);
    }
    void invalidPathFallsBackToTheMonitor() { QCOMPARE(AI::kindFor(Fm::FilePath(), root_.path()), Kind::Computer); }

    // --- the glyph raster itself
    void rasterIsInkOnlyAndScalesWithDpr_data() {
        QTest::addColumn<Kind>("kind");
        QTest::newRow("home") << Kind::Home; QTest::newRow("gallery") << Kind::Gallery;
        QTest::newRow("computer") << Kind::Computer; QTest::newRow("network") << Kind::Network;
    }
    void rasterIsInkOnlyAndScalesWithDpr() {
        QFETCH(Kind, kind);
        QVERIFY(QFile::exists(AI::resourcePath(kind)));
        const QColor ink(0x63, 0x62, 0x62);
        double mass1 = 0;
        for(const qreal d : {1.0, 1.5, 2.0}) {
            const QImage im = AI::render(kind, QSize(16, 16), d, ink);
            QCOMPARE(im.size(), QSize(qRound(16 * d), qRound(16 * d)));
            QCOMPARE(im.devicePixelRatio(), d);
            const QImage img = im.convertToFormat(QImage::Format_ARGB32);
            double mass = 0; int x0 = 99, y0 = 99, x1 = -1, y1 = -1;
            for(int y = 0; y < img.height(); ++y) for(int x = 0; x < img.width(); ++x) {
                const QRgb p = img.pixel(x, y);
                if(qAlpha(p) == 0) continue;
                mass += qAlpha(p) / 255.0;
                if(qAlpha(p) > 40) { x0 = qMin(x0, x); y0 = qMin(y0, y); x1 = qMax(x1, x); y1 = qMax(y1, y); }
                // the 8-bit premultiplied store quantises the colour of faint pixels: judge the hue where alpha is meaningful
                const QColor c = QColor::fromRgba(p);
                const int tol = qAlpha(p) >= 250 ? 2 : (qAlpha(p) >= 64 ? 5 : 255);
                QVERIFY2(qAbs(c.red() - ink.red()) <= tol && qAbs(c.green() - ink.green()) <= tol && qAbs(c.blue() - ink.blue()) <= tol,
                         qPrintable(QStringLiteral("pixel (%1,%2) alpha %3 is %4, not the ink %5").arg(x).arg(y).arg(qAlpha(p)).arg(c.name(), ink.name())));
            }
            QVERIFY(mass > 10);
            QVERIFY2(x0 >= 0 && y0 >= 0 && x1 < img.width() && y1 < img.height(), "ink leaves the box");
            // the drawn size is that of the reference glyph (14..16 px at 100 %), scaled
            QVERIFY2((x1 - x0 + 1) >= 13 * d - 1 && (x1 - x0 + 1) <= 16 * d + 0.5, qPrintable(QStringLiteral("width %1 at dpr %2").arg(x1 - x0 + 1).arg(d)));
            if(d == 1.0) mass1 = mass; else QVERIFY2(qAbs(mass / (mass1 * d * d) - 1.0) < 0.12, qPrintable(QStringLiteral("ink mass %1 vs %2 at dpr %3").arg(mass).arg(mass1 * d * d).arg(d)));
        }
    }

    // --- the real address bar, per type of location, light and dark (the DPR is the process' own: CTest runs 1, 1.5 and 2)
    void firstCrumbPaintsTheSilhouette_data() {
        QTest::addColumn<QString>("uri");
        QTest::addColumn<bool>("native");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<Kind>("kind");
        for(bool dark : {false, true}) {
            const QString s = dark ? QStringLiteral(" dark") : QStringLiteral(" light");
            QTest::newRow(qPrintable(QStringLiteral("Inicio") + s)) << QDir::homePath() << true << dark << Kind::Home;
            QTest::newRow(qPrintable(QStringLiteral("Downloads") + s)) << dir(QStringLiteral("Downloads")) << true << dark << Kind::Computer;
            QTest::newRow(qPrintable(QStringLiteral("Documentos") + s)) << dir(QStringLiteral("Documentos")) << true << dark << Kind::Computer;
            QTest::newRow(qPrintable(QStringLiteral("Biblioteca") + s)) << dir(QStringLiteral("Biblioteca/Documentos")) << true << dark << Kind::Computer;
            QTest::newRow(qPrintable(QStringLiteral("Lixeira") + s)) << QStringLiteral("trash:///") << false << dark << Kind::Computer;
            QTest::newRow(qPrintable(QStringLiteral("Este Computador") + s)) << QStringLiteral("computer:///") << false << dark << Kind::Computer;
            QTest::newRow(qPrintable(QStringLiteral("Rede") + s)) << QStringLiteral("network:///") << false << dark << Kind::Network;
        }
    }
    void firstCrumbPaintsTheSilhouette() {
        QFETCH(QString, uri); QFETCH(bool, native); QFETCH(bool, dark); QFETCH(Kind, kind);
        if(!AI::silhouetteActive()) QSKIP("kSilhouetteInFluent is false: the Fluent set keeps its coloured icon (theRevertPointWorksInBothPositions covers that branch)");
        const Fm::FilePath path = native ? Fm::FilePath::fromLocalPath(uri.toUtf8().constData()) : Fm::FilePath::fromUri(uri.toUtf8().constData());
        auto w = openAt(dark ? darkPalette() : lightPalette(), path);
        QTRY_VERIFY(barOf(w.get()) && barOf(w.get())->path().isValid());
        expectSilhouette(w.get(), kind, QStringLiteral("%1 %2 dpr %3").arg(uri, dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr()));
    }

    void nativeRootKeepsItsIconOnlyForm() {
        auto w = openAt(lightPalette(), Fm::FilePath::fromLocalPath(dir(QStringLiteral("Downloads")).toUtf8().constData()));
        auto* seg = firstSegment(barOf(w.get())); QVERIFY(seg);
        QVERIFY(seg->property("explorerComputer").toBool());
        QVERIFY(seg->text().isEmpty());
        QCOMPARE(seg->toolButtonStyle(), Qt::ToolButtonIconOnly);
    }
    void theGlyphFollowsNavigationFromHomeToAFolderAndBack() {
        auto w = openAt(lightPalette(), Fm::FilePath::fromLocalPath(QDir::homePath().toUtf8().constData()));
        auto* bar = barOf(w.get());
        auto* seg = firstSegment(bar); QVERIFY(seg);
        QCOMPARE(seg->property("explorerAddressKind").toInt(), int(Kind::Home));
        bar->setPath(Fm::FilePath::fromLocalPath(dir(QStringLiteral("Downloads")).toUtf8().constData()));
        QTRY_COMPARE(firstSegment(bar)->property("explorerAddressKind").toInt(), int(Kind::Computer));
        bar->setPath(Fm::FilePath::fromLocalPath(QDir::homePath().toUtf8().constData()));
        QTRY_COMPARE(firstSegment(bar)->property("explorerAddressKind").toInt(), int(Kind::Home));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    const QByteArray noBus = QByteArray("unix:path=") + QByteArray((config.path() + QStringLiteral("/no-session-bus")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", noBus);
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + QStringLiteral("/state")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("addressicon-test"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    AddressIconTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_addressicon.moc"
