// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 23: the gear of the "Opções" item of the "···" menu is the SVG SUPPLIED BY THE PROJECT OWNER (icons/clean/source/icone-engrenagem.svg, the
// attachment of wave 22b, byte for byte): the criterion is "the pixel of the menu = the supplied SVG rendered", in both schemes and at DPR 1, 1.5, 2 and 4,
// in both icon layers (Fluent: the app's painter; Windows theme: the redrawn art of the resource tree). The wave 21 test fixed the geometry of the OLD gear
// (measured in the VM, hand-made polygon); it is replaced by this one (the old gear fails every comparison here).
// The attachment has 15 units of margin around the gear in a 64-unit viewBox; the shipped art crops the viewBox to the ink box (+ half the stroke) so the
// 16 px glyph box is filled like the Windows one (ink 16x16): the reference below renders the VERBATIM attachment with that same crop (setViewBox),
// colours as supplied in the dark scheme, derived (#3B3B3B ring #0067C0) in the light one.
#include "application.h"
#include "mainwindow.h"
#include "explorerchrome.h"
#include "exploreranimation.h"
#include "explorertokens.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QDir>
#include <QIcon>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QToolButton>
#include <cmath>
#include <csignal>

using namespace Qt::StringLiterals;

namespace {
const QRectF kCrop(14.21, 14.21, 35.58, 35.58);   // ink box of the supplied drawing (15.21..48.79) + half the 2-unit stroke

QPalette paletteFor(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
double luminance(const QColor& c) {
    auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}
double contrast(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
}
QByteArray suppliedSvg() {
    QFile f(QString::fromUtf8(OPTIONS_ICON_SVG));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// The supplied drawing, verbatim, in the colours of the scheme (dark = as supplied; light = derived), cropped to the ink box, rendered at DEVICE size.
QImage reference(bool dark, double dpr) {
    QByteArray svg = suppliedSvg();
    if(!dark) { svg.replace("#C6C6C6", "#3B3B3B"); svg.replace("#49B6EE", "#0067C0"); }
    QSvgRenderer renderer(svg);
    renderer.setViewBox(kCrop);
    const int side = qRound(16 * dpr);
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    renderer.render(&p, QRectF(0, 0, side, side));
    return image;
}
QImage iconImage(const QIcon& icon, double dpr) {
    return icon.pixmap(QSize(16, 16), dpr).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
QString redrawnFile(bool dark) {
    return QStringLiteral(":/icons/") + (dark ? QStringLiteral("win11-redrawn-dark") : QStringLiteral("win11-redrawn")) + QStringLiteral("/scalable/actions/settings.svg");
}
struct Diff { int maxChannel = 0; double mean = 0; };
Diff compare(const QImage& a, const QImage& b) {
    Diff d;
    if(a.size() != b.size()) { d.maxChannel = 999; return d; }
    double sum = 0;
    for(int y = 0; y < a.height(); ++y) for(int x = 0; x < a.width(); ++x) {
        const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
        const int m = qMax(qMax(qAbs(qRed(p) - qRed(q)), qAbs(qGreen(p) - qGreen(q))), qMax(qAbs(qBlue(p) - qBlue(q)), qAbs(qAlpha(p) - qAlpha(q))));
        d.maxChannel = qMax(d.maxChannel, m); sum += m;
    }
    d.mean = sum / (double(a.width()) * a.height());
    return d;
}
}   // namespace

class OptionsIconTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder_;
    QString shots_ = qEnvironmentVariable("OPTIONS_ICON_SHOTS");
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    WinPtr open() {
        QDir(folder_.path()).mkdir(u"Documentos"_s);
        WinPtr w(new PCManFM::MainWindow(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData())));
        w->resize(1104, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(200);
        return w;
    }
    QAction* optionsAction(PCManFM::MainWindow* w) {
        auto* more = w->findChild<QToolButton*>(u"explorerMore"_s);
        if(!more || !more->menu()) return nullptr;
        for(QAction* a : more->menu()->actions()) if(a->text() == u"Opções"_s) return a;
        return nullptr;
    }
    void save(const QImage& g, const QString& name) {
        if(shots_.isEmpty()) return;
        QDir().mkpath(shots_);
        g.save(shots_ + u'/' + name + u".png"_s);
    }
    // an enlarged copy next to the supplied drawing for the eye
    void sheet(const QImage& mine, const QImage& ref, const QString& name) {
        if(shots_.isEmpty()) return;
        const int k = qMax(1, 256 / qMax(mine.width(), 1));
        QImage out(mine.width() * k * 2 + 8, mine.height() * k, QImage::Format_ARGB32);
        out.fill(QColor(128, 128, 128));
        QPainter p(&out);
        p.drawImage(QRect(0, 0, mine.width() * k, mine.height() * k), mine);
        p.drawImage(QRect(mine.width() * k + 8, 0, mine.width() * k, mine.height() * k), ref);
        p.end();
        save(out, name);
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(folder_.isValid()); QVERIFY2(!suppliedSvg().isEmpty(), OPTIONS_ICON_SVG); }

    // The shipped files carry the supplied drawing untouched: same path data, same circle, same stroke widths; only the viewBox is cropped and the light
    // scheme's two colours differ.
    void shippedArtIsTheSuppliedDrawing() {
        const QString supplied = QString::fromUtf8(suppliedSvg());
        static const QRegularExpression pathRe(u" d=\"([^\"]+)\""_s), circleRe(u"<circle cx=\"32\" cy=\"32\" r=\"6\"[^>]*stroke-width=\"2\""_s);
        const QString path = pathRe.match(supplied).captured(1);
        QVERIFY(path.startsWith(u"M28.76 19.93"_s));
        for(const bool dark : {false, true}) {
            QFile f(redrawnFile(dark));
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
            const QString shipped = QString::fromUtf8(f.readAll());
            QCOMPARE(pathRe.match(shipped).captured(1), path);
            QVERIFY(shipped.contains(u"stroke-width=\"2\""_s) && circleRe.match(shipped).hasMatch());
            QVERIFY(shipped.contains(u"viewBox=\"14.21 14.21 35.58 35.58\""_s));
            QVERIFY(shipped.contains(dark ? u"#C6C6C6"_s : u"#3B3B3B"_s) && shipped.contains(dark ? u"#49B6EE"_s : u"#0067C0"_s));
        }
    }
    // Windows theme, layer 2: the redrawn SVG of the resource tree IS the supplied drawing.
    void redrawnLayerIsTheSuppliedSvg() {
        for(const bool dark : {false, true}) for(const double dpr : {1.0, 1.5, 2.0, 4.0}) {
            const QImage mine = QIcon(redrawnFile(dark)).pixmap(QSize(qRound(16 * dpr), qRound(16 * dpr))).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
            const QImage ref = reference(dark, dpr);
            const QString where = u"redrawn %1 dpr %2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr);
            sheet(mine, ref, u"redrawn-%1-%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr));
            const Diff d = compare(mine, ref);
            QVERIFY2(d.maxChannel <= 4 && d.mean <= 0.6, qPrintable(where + u" max %1 mean %2"_s.arg(d.maxChannel).arg(d.mean)));
        }
    }
    // Fluent (the default theme): the icon the Options row of the "···" menu asks for, at the device size = the supplied SVG rendered.
    void fluentIconIsTheSuppliedSvg() {
        auto w = open();
        QAction* action = optionsAction(w.get());
        QVERIFY(action);
        for(const bool dark : {false, true}) {
            QApplication::setPalette(paletteFor(dark));
            QVERIFY(PCManFM::ExplorerAnimation::darkMode() == dark);
            for(const double dpr : {1.0, 1.5, 2.0, 4.0}) {
                const QImage mine = iconImage(action->icon(), dpr), ref = reference(dark, dpr);
                const QString where = u"fluent %1 dpr %2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr);
                QCOMPARE(mine.size(), QSize(qRound(16 * dpr), qRound(16 * dpr)));
                sheet(mine, ref, u"fluent-%1-%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr));
                const Diff d = compare(mine, ref);
                QVERIFY2(d.maxChannel <= 4 && d.mean <= 0.6, qPrintable(where + u" max %1 mean %2"_s.arg(d.maxChannel).arg(d.mean)));
            }
        }
        QApplication::setPalette(paletteFor(false));
    }
    // The pixels of the OPEN menu (what the user sees, at the DPR of this run): the glyph box of the row = the reference composited on the menu fill.
    void theOpenMenuShowsTheSuppliedSvg() {
        auto w = open();
        auto* more = w->findChild<QToolButton*>(u"explorerMore"_s);
        QVERIFY(more && more->menu());
        QMenu* menu = more->menu();
        QAction* action = optionsAction(w.get());
        QVERIFY(action);
        for(const bool dark : {false, true}) {
            QApplication::setPalette(paletteFor(dark));
            menu->popup(w->mapToGlobal(QPoint(300, 80)));
            QVERIFY(QTest::qWaitForWindowExposed(menu));
            QTest::qWait(150);
            const QPixmap shot = menu->grab();
            const double dpr = shot.devicePixelRatio();
            const QImage img = shot.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
            const QRect row = menu->actionGeometry(action);
            const QColor fill = img.pixelColor(qRound((row.right() - 4) * dpr), qRound(row.center().y() * dpr));
            const QImage ref = reference(dark, dpr);
            // composite the reference on the fill, then find the offset in the row's left 40 logical px that matches best
            QImage flat(ref.size(), QImage::Format_ARGB32_Premultiplied);
            flat.fill(fill);
            { QPainter p(&flat); p.drawImage(0, 0, ref); }
            const int span = qRound(40 * dpr);
            Diff best; best.maxChannel = 999; best.mean = 1e9; QPoint at;
            for(int oy = qRound((row.top() - 2) * dpr); oy <= qRound((row.bottom() - 16 + 2) * dpr); ++oy)
                for(int ox = qRound(row.left() * dpr); ox <= qRound(row.left() * dpr) + span; ++ox) {
                    if(ox + flat.width() > img.width() || oy + flat.height() > img.height()) continue;
                    const Diff d = compare(img.copy(ox, oy, flat.width(), flat.height()), flat);
                    if(d.mean < best.mean) { best = d; at = QPoint(ox, oy); }
                }
            const QString where = u"menu %1 dpr %2 at %3,%4"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr).arg(at.x()).arg(at.y());
            if(!shots_.isEmpty()) { save(shot.toImage(), u"menu-%1-dpr%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr)); sheet(img.copy(QRect(at, flat.size())), flat, u"menu-glyph-%1-dpr%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr)); }
            QVERIFY2(best.maxChannel <= 8 && best.mean <= 1.0, qPrintable(where + u" max %1 mean %2"_s.arg(best.maxChannel).arg(best.mean)));
            // the glyph is centred vertically on the row and sits in the icon column (left of the text)
            QVERIFY2(qAbs((at.y() + flat.height() / 2.0) / dpr - row.center().y()) <= 1.5, qPrintable(where + u" not centred on the row"_s));
            menu->close();
        }
        QApplication::setPalette(paletteFor(false));
    }
    // 3:1 of the ink and of the ring against the menu fill of the scheme, on the pixels the menu draws.
    void inkAndRingKeepThreeToOne() {
        auto w = open();
        QAction* action = optionsAction(w.get());
        QVERIFY(action);
        struct Case { bool dark; QColor fill, ink, ring; };
        for(const Case& c : {Case{false, QColor(0xf9, 0xf9, 0xf9), QColor(0x3B, 0x3B, 0x3B), QColor(0x00, 0x67, 0xC0)}, Case{true, QColor(0x2c, 0x2c, 0x2c), QColor(0xC6, 0xC6, 0xC6), QColor(0x49, 0xB6, 0xEE)}}) {
            QApplication::setPalette(paletteFor(c.dark));
            QVERIFY2(contrast(c.ink, c.fill) >= 3.0 && contrast(c.ring, c.fill) >= 3.0, qPrintable(u"declared colours %1"_s.arg(c.dark)));
            // and the pixels: the most saturated accent pixel and the strongest neutral pixel of the 4x icon over the menu fill
            const QImage g = iconImage(action->icon(), 4.0);
            double bestInk = 0, bestRing = 0;
            for(int y = 0; y < g.height(); ++y) for(int x = 0; x < g.width(); ++x) {
                const QColor px = g.pixelColor(x, y);
                if(px.alpha() < 250) continue;
                const bool accent = qMax(px.red(), qMax(px.green(), px.blue())) - qMin(px.red(), qMin(px.green(), px.blue())) > 40;
                (accent ? bestRing : bestInk) = qMax(accent ? bestRing : bestInk, contrast(px, c.fill));
            }
            QVERIFY2(bestInk >= 3.0 && bestRing >= 3.0, qPrintable(u"pixel contrast ink %1 ring %2 (%3)"_s.arg(bestInk).arg(bestRing).arg(c.dark)));
        }
        QApplication::setPalette(paletteFor(false));
    }
    // Disabled keeps the shape (faded), it must not turn into another glyph.
    void disabledKeepsTheShape() {
        auto w = open();
        QAction* action = optionsAction(w.get());
        QVERIFY(action);
        const QImage normal = action->icon().pixmap(QSize(16, 16), 2.0, QIcon::Normal).toImage().convertToFormat(QImage::Format_ARGB32);
        const QImage off = action->icon().pixmap(QSize(16, 16), 2.0, QIcon::Disabled).toImage().convertToFormat(QImage::Format_ARGB32);
        int maxNormal = 0, maxOff = 0;
        for(int y = 0; y < normal.height(); ++y) for(int x = 0; x < normal.width(); ++x) { maxNormal = qMax(maxNormal, qAlpha(normal.pixel(x, y))); maxOff = qMax(maxOff, qAlpha(off.pixel(x, y))); }
        QVERIFY(maxNormal >= 250);
        QVERIFY2(maxOff >= 80 && maxOff <= 105, qPrintable(u"disabled alpha %1 (36 %% of 255 = 92)"_s.arg(maxOff)));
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
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(u"options-icon-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    OptionsIconTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_optionsicon.moc"
