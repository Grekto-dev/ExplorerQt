// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorericons.h"
#include <QApplication>
#include <QFile>
#include <QPainter>
#include <QTest>
#include <core/iconinfo.h>
#include <utility>

using PCManFM::ExplorerIcons;

namespace {
const auto library = QStringLiteral("library-pictures");
const auto folder = QStringLiteral("folder");
const auto refresh = QStringLiteral("refresh");

bool pinnedQt() { return qstrcmp(qVersion(), "6.8.3") == 0; }

void setContext(bool dark, bool clean) {
    QPalette palette = QApplication::palette();
    palette.setColor(QPalette::Window, dark ? Qt::black : Qt::white);
    palette.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
    QApplication::setPalette(palette);
    ExplorerIcons::setCleanSetPreferred(clean);
    ExplorerIcons::installTheme();
    Fm::IconInfo::updateQIcons();
}

QIcon artwork(const QString& name, int variant, bool dark = false, bool clean = true) {
    const QString theme = clean ? QStringLiteral(":/icons/win11-clean") : QStringLiteral(":/icons/win11-fluent");
    const QString directory = variant ? QStringLiteral("%1x%1").arg(variant) : QStringLiteral("scalable");
    const auto context = name == folder ? QStringLiteral("places") : QStringLiteral("actions");
    const QString path = QStringLiteral("%1%2/%3/%4/%5.svg")
        .arg(theme, dark ? QStringLiteral("-dark") : QString(), directory, context, name);
    return QFile::exists(path) ? QIcon(path) : QIcon();
}

QImage pixels(const QPixmap& pixmap) {
    auto image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(1);   // compare physical pixels; the public DPR is asserted separately
    return image;
}

QImage paint(const QIcon& icon, QSize logical, qreal dpr, QIcon::Mode mode = QIcon::Normal,
             QIcon::State state = QIcon::Off) {
    QImage image(logical * dpr, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    icon.paint(&painter, QRect(QPoint(), logical), Qt::AlignCenter, mode, state);
    painter.end();
    return image;
}

int maximumAlpha(const QImage& image) {
    int result = 0;
    for(int y = 0; y < image.height(); ++y)
        for(int x = 0; x < image.width(); ++x) result = qMax(result, qAlpha(image.pixel(x, y)));
    return result;
}
}

class CleanDprTest final : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() {
        qunsetenv("EXPLORER_ICON_SET");
        QIcon::setThemeSearchPaths({QStringLiteral(":/icons")});
        QIcon::setFallbackSearchPaths({});
        QVERIFY(ExplorerIcons::cleanSetAvailable());
        qInfo("Qt em execução: %s", qVersion());
    }

    void init() { setContext(false, true); }

    void neighboringDpr_data() {
        QTest::addColumn<bool>("ascending");
        QTest::newRow("47-then-48") << true;
        QTest::newRow("48-then-47") << false;
    }

    void neighboringDpr() {
        QFETCH(bool, ascending);
        const QIcon icon = ExplorerIcons::icon(library);
        QVERIFY(!icon.isNull());
        const QSize logical(27, 27);
        for(bool hinted : {!ascending, ascending, !ascending}) {
            const qreal dpr = hinted ? 1.761 : 1.758;
            const QSize physical(hinted ? 48 : 47, hinted ? 48 : 47);
            const QIcon expected = artwork(library, hinted ? 48 : 0);
            QVERIFY(!expected.isNull());
            const QPixmap pm = icon.pixmap(logical, dpr);
            QCOMPARE(pm.size(), physical);
            QCOMPARE(pm.devicePixelRatio(), dpr);
            QCOMPARE(pixels(pm), pixels(expected.pixmap(physical, 1.0)));
            QCOMPARE(paint(icon, logical, dpr), paint(expected, logical, dpr));
        }
    }

    void rectangularBox_data() {
        QTest::addColumn<QSize>("logical");
        QTest::newRow("portrait") << QSize(32, 48);
        QTest::newRow("landscape") << QSize(48, 32);
    }

    void rectangularBox() {
        QFETCH(QSize, logical);
        const QIcon expected = artwork(library, 0);
        const QIcon wrong = artwork(library, 48);
        QVERIFY(!expected.isNull());
        QVERIFY(!wrong.isNull());
        const QSize physical(32, 32);
        const auto oracle = pixels(expected.pixmap(physical, 1.0));
        QVERIFY(oracle != pixels(wrong.pixmap(physical, 1.0)));
        const QIcon icon = ExplorerIcons::icon(library);
        const QPixmap pm = icon.pixmap(logical, 1.0);
        QCOMPARE(pm.size(), physical);
        QCOMPARE(pixels(pm), oracle);
        const auto fitted = paint(expected, logical, 1.0);
        QCOMPARE(paint(icon, logical, 1.0), fitted);

        const auto themed = QIcon::fromTheme(library);
        const auto info = Fm::IconInfo::fromName("library-pictures");
        QVERIFY(info);
        const auto fm = info->qicon();
        QCOMPARE(pixels(themed.pixmap(logical, 1.0)), oracle);
        QCOMPARE(pixels(fm.pixmap(logical, 1.0)), oracle);
        const auto themedPaint = paint(themed, logical, 1.0);
        QCOMPARE(paint(fm, logical, 1.0), themedPaint);
        if(pinnedQt()) {
            // Qt's scalable theme entry keeps the rectangular target for paint.
            QImage stretched(logical, QImage::Format_ARGB32_Premultiplied);
            stretched.fill(Qt::transparent);
            QPainter painter(&stretched);
            painter.drawPixmap(stretched.rect(), expected.pixmap(physical, 1.0));
            painter.end();
            QVERIFY(stretched != fitted);
            QCOMPARE(themedPaint, stretched);
        }
    }

    void resolvers_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<int>("logical");
        QTest::addColumn<double>("dpr");
        QTest::addColumn<int>("variant");
        QTest::addColumn<int>("qtPixmapVariant"); // Qt 6.8.3 theme loader; 0 denotes scalable
        QTest::newRow("folder-16-at-1x") << folder << 16 << 1.0 << 16 << 16;
        QTest::newRow("folder-32-at-1x") << folder << 32 << 1.0 << 32 << 32;
        QTest::newRow("library-48-at-1x") << library << 48 << 1.0 << 48 << 48;
        QTest::newRow("library-32-at-1x") << library << 32 << 1.0 << 0 << 0;
        QTest::newRow("library-32-at-1.5x") << library << 32 << 1.5 << 48 << 0;
        QTest::newRow("library-32-at-2x") << library << 32 << 2.0 << 0 << 0;
        QTest::newRow("library-24-at-2x") << library << 24 << 2.0 << 48 << 48;
        QTest::newRow("folder-16-at-2x") << folder << 16 << 2.0 << 32 << 32;
        QTest::newRow("folder-21-at-1.5x") << folder << 21 << 1.5 << 32 << 0;
    }

    void resolvers() {
        QFETCH(QString, name);
        QFETCH(int, logical);
        QFETCH(double, dpr);
        QFETCH(int, variant);
        QFETCH(int, qtPixmapVariant);
        const QSize box(logical, logical);
        const QSize physical = box * dpr;
        const auto own = ExplorerIcons::icon(name);
        const auto themed = QIcon::fromTheme(name);
        const auto info = Fm::IconInfo::fromName(name.toUtf8().constData());
        QVERIFY(info);
        const auto fm = info->qicon();
        QVERIFY(!own.isNull());
        QVERIFY(!themed.isNull());
        QCOMPARE(themed.name(), name);
        QCOMPARE(fm.name(), name);
        const QPixmap ownPixmap = own.pixmap(box, dpr);
        const QPixmap themePixmap = themed.pixmap(box, dpr);
        const QPixmap fmPixmap = fm.pixmap(box, dpr);
        QCOMPARE(ownPixmap.size(), physical);
        QCOMPARE(ownPixmap.devicePixelRatio(), dpr);
        QCOMPARE(themePixmap.size(), physical);
        QCOMPARE(themePixmap.devicePixelRatio(), dpr);
        QCOMPARE(fmPixmap.size(), themePixmap.size());
        QCOMPARE(fmPixmap.devicePixelRatio(), themePixmap.devicePixelRatio());
        QCOMPARE(pixels(fmPixmap), pixels(themePixmap));
        const QImage ownPaint = paint(own, box, dpr);
        const QImage themePaint = paint(themed, box, dpr);
        QCOMPARE(paint(fm, box, dpr), themePaint);
        const auto oracle = artwork(name, variant);
        QVERIFY(!oracle.isNull());
        QCOMPARE(pixels(ownPixmap), pixels(oracle.pixmap(physical, 1.0)));
        QCOMPARE(ownPaint, paint(oracle, box, dpr));
        if(dpr == 1.0 || pinnedQt()) {
            const auto source = artwork(name, qtPixmapVariant);
            QVERIFY(!source.isNull());
            QCOMPARE(pixels(themePixmap), pixels(source.pixmap(physical, 1.0)));
            QCOMPARE(themePaint, ownPaint);
            if(variant != qtPixmapVariant) {
                QVERIFY(pixels(themePixmap) != pixels(ownPixmap));
                qInfo() << "Seleção distinta em pixmap (0 = escalável): motor próprio"
                        << variant << "; Qt/libfm" << qtPixmapVariant << "; paint coincide";
            }
        }
    }

    void switchesOnExistingIcons() {
        const QSize box(16, 16);
        const QSize physical(24, 24);
        constexpr qreal dpr = 1.5;
        const auto own = ExplorerIcons::icon(refresh);
        const auto themed = QIcon::fromTheme(refresh);
        const auto info = Fm::IconInfo::fromName("refresh");
        QVERIFY(info);
        const auto fm = info->qicon();
        QImage previous;
        // Keep the same QIcons as the scheme and set change in both directions.
        for(const auto& [dark, clean] : {std::pair{false, true}, std::pair{true, true},
                                        std::pair{true, false}, std::pair{false, false}, std::pair{false, true}}) {
            setContext(dark, clean);
            const auto source = artwork(refresh, 0, dark, clean);
            QVERIFY(!source.isNull());
            const auto normal = pixels(source.pixmap(physical, 1.0));
            QVERIFY(normal != previous);
            previous = normal;
            for(const auto mode : {QIcon::Normal, QIcon::Disabled, QIcon::Selected, QIcon::Normal}) {
                const auto ownPixmap = own.pixmap(box, dpr, mode, QIcon::On);
                const auto ownPaint = paint(own, box, dpr, mode, QIcon::On);
                const auto themedPixmap = themed.pixmap(box, dpr, mode, QIcon::On);
                const auto themedPaint = paint(themed, box, dpr, mode, QIcon::On);
                QCOMPARE(pixels(fm.pixmap(box, dpr, mode, QIcon::On)), pixels(themedPixmap));
                QCOMPARE(paint(fm, box, dpr, mode, QIcon::On), themedPaint);
                QCOMPARE(ownPixmap.size(), physical);
                QCOMPARE(ownPixmap.devicePixelRatio(), dpr);
                if(mode == QIcon::Disabled) {
                    QVERIFY(maximumAlpha(normal) > 0);
                    const int alpha = qRound(maximumAlpha(normal) * 0.36);
                    QVERIFY(qAbs(maximumAlpha(pixels(ownPixmap)) - alpha) <= 1);
                    QVERIFY(qAbs(maximumAlpha(ownPaint) - alpha) <= 1);
                } else {
                    QCOMPARE(pixels(ownPixmap), pixels(source.pixmap(physical, 1.0, mode, QIcon::On)));
                    QCOMPARE(ownPaint, paint(source, box, dpr, mode, QIcon::On));
                    if(mode == QIcon::Normal) {
                        QCOMPARE(pixels(themedPixmap), normal);
                        QCOMPARE(themedPaint, ownPaint);
                    }
                }
            }
        }
    }
};

QTEST_MAIN(CleanDprTest)
#include "tst_cleandpr.moc"
