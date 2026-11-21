// SPDX-License-Identifier: GPL-2.0-or-later
// Built with EXPLORER_ICON_THEME_CLEAN (what -DEXPLORER_ICON_THEME=clean does to pcmanfm-core) against the SYNTHETIC theme
// generated from tests/icons/fixtures/clean: no real icon and no reference image is involved.
#include "explorericons.h"
#include "exploreranimation.h"
#include <QApplication>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QPalette>
#include <QScopeGuard>
#include <QTest>
using namespace PCManFM;

class CleanIconsTest : public QObject {
    Q_OBJECT
private slots:
    void cleanThemeIsEmbeddedAndInheritsFluent();
    void installThemeUsesCleanThemeInLightAndDark();
    void syntheticMonochromeIconTakesThePaletteColourPerScheme();
    void syntheticColoredIconKeepsItsColoursAndHasADarkVariant();
    void aliasResolvesToTheSameCleanArtwork();
    void sizedVariantIsUsedForItsExactSizeThroughTheTheme();
    void notRedrawnNamesFallBackToFluentInLightAndDark();
    void entriesWithoutAFileFallBackToFluentOrStayUnknown();
    void disabledStateStillUsesTheNormalGlyphAt036();
};

namespace {
void setScheme(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    QApplication::setPalette(p);
}
QRgb centre(const QPixmap& pm) {
    const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    return img.pixel(img.width() / 2, img.height() / 2);
}
QString rgb(QRgb c) { return QStringLiteral("#%1").arg(c & 0xffffff, 6, 16, QLatin1Char('0')); }
const QString kMono = QStringLiteral("synthetic-clean-test");
const QString kAlias = QStringLiteral("synthetic-clean-alias");
const QString kColored = QStringLiteral("synthetic-clean-colored");
}

void CleanIconsTest::cleanThemeIsEmbeddedAndInheritsFluent() {
    ExplorerIcons::installTheme();
    for(const char* theme : {"win11-clean", "win11-clean-dark"}) {
        QFile index(QStringLiteral(":/icons/") + QString::fromLatin1(theme) + QStringLiteral("/index.theme"));
        QVERIFY2(index.open(QIODevice::ReadOnly), theme);
        const QString text = QString::fromLatin1(index.readAll());
        QVERIFY(text.contains(QStringLiteral("Inherits=") + QString::fromLatin1(theme).replace(QStringLiteral("clean"), QStringLiteral("fluent")) + QLatin1Char('\n')));
    }
    QVERIFY(QFile::exists(QStringLiteral(":/icons/win11-fluent/index.theme")));   // the fallback is always embedded too
    QVERIFY(QFile::exists(QStringLiteral(":/icons/win11-fluent-dark/index.theme")));
}

void CleanIconsTest::installThemeUsesCleanThemeInLightAndDark() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    setScheme(false);
    ExplorerIcons::installTheme();
    QCOMPARE(ExplorerIcons::themeName(false), QStringLiteral("win11-clean"));
    QCOMPARE(ExplorerIcons::themeName(true), QStringLiteral("win11-clean-dark"));
    QCOMPARE(QIcon::themeName(), QStringLiteral("win11-clean"));
    QCOMPARE(QIcon::fallbackThemeName(), QStringLiteral("win11-clean"));
    setScheme(true);
    ExplorerIcons::installTheme();
    QCOMPARE(QIcon::themeName(), QStringLiteral("win11-clean-dark"));
    QCOMPARE(QIcon::fallbackThemeName(), QStringLiteral("win11-clean-dark"));
}

void CleanIconsTest::syntheticMonochromeIconTakesThePaletteColourPerScheme() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    QVERIFY(ExplorerIcons::resourcePath(kMono, false).contains(QStringLiteral("/win11-clean/scalable/actions/synthetic-clean-test.svg")));
    QVERIFY(ExplorerIcons::resourcePath(kMono, true).contains(QStringLiteral("/win11-clean-dark/scalable/actions/synthetic-clean-test.svg")));
    for(bool dark : {false, true}) {
        setScheme(dark);
        ExplorerIcons::installTheme();
        const QIcon engineIcon = ExplorerIcons::icon(kMono);
        QVERIFY(!engineIcon.isNull());
        QCOMPARE(rgb(centre(engineIcon.pixmap(24, 24))), dark ? QStringLiteral("#ebebeb") : QStringLiteral("#424242"));
        const QIcon themed = QIcon::fromTheme(kMono);   // through the freedesktop theme lookup
        QVERIFY2(!themed.isNull(), "theme lookup");
        QCOMPARE(rgb(centre(themed.pixmap(24, 24))), dark ? QStringLiteral("#ebebeb") : QStringLiteral("#424242"));
    }
}

void CleanIconsTest::syntheticColoredIconKeepsItsColoursAndHasADarkVariant() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    for(bool dark : {false, true}) {
        setScheme(dark);
        ExplorerIcons::installTheme();
        const QString want = dark ? QStringLiteral("#0000ff") : QStringLiteral("#ff0000");
        QCOMPARE(rgb(centre(ExplorerIcons::icon(kColored).pixmap(48, 48))), want);
        QCOMPARE(rgb(centre(QIcon::fromTheme(kColored).pixmap(48, 48))), want);
    }
}

void CleanIconsTest::aliasResolvesToTheSameCleanArtwork() {
    QCOMPARE(ExplorerIcons::resourcePath(kAlias, false), ExplorerIcons::resourcePath(kMono, false));   // aliases share the canonical file
    QVERIFY(!ExplorerIcons::icon(kAlias).isNull());
    QVERIFY(QIcon::hasThemeIcon(kAlias));
}

void CleanIconsTest::sizedVariantIsUsedForItsExactSizeThroughTheTheme() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    setScheme(false);
    ExplorerIcons::installTheme();
    // 16x16/places/synthetic-clean-colored.svg is green, the scalable file red: the exact size wins, others scale the red.
    QCOMPARE(rgb(centre(QIcon::fromTheme(kColored).pixmap(16, 16))), QStringLiteral("#00ff00"));
    QCOMPARE(rgb(centre(QIcon::fromTheme(kColored).pixmap(32, 32))), QStringLiteral("#ff0000"));
}

void CleanIconsTest::notRedrawnNamesFallBackToFluentInLightAndDark() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    for(bool dark : {false, true}) {
        setScheme(dark);
        ExplorerIcons::installTheme();
        const QString fluent = QStringLiteral(":/icons/") + (dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent"));
        for(const QString& name : {QStringLiteral("cut"), QStringLiteral("folder"), QStringLiteral("trash")}) {
            QVERIFY2(ExplorerIcons::resourcePath(name, dark).startsWith(fluent + QStringLiteral("/scalable/")), qPrintable(name));
            QVERIFY2(QFile::exists(ExplorerIcons::resourcePath(name, dark)), qPrintable(name));
            const QIcon engine = ExplorerIcons::icon(name);
            QVERIFY2(!engine.isNull(), qPrintable(name));
            QVERIFY2(!engine.pixmap(24, 24).isNull(), qPrintable(name));
        }
        // plain freedesktop names reach the Fluent artwork through Inherits=win11-fluent[-dark]
        for(const QString& name : {QStringLiteral("inode-directory"), QStringLiteral("text-x-generic"), QStringLiteral("user-trash"), QStringLiteral("application-pdf")}) {
            QVERIFY2(QIcon::hasThemeIcon(name), qPrintable(name));
            QVERIFY2(!QIcon::fromTheme(name).pixmap(32, 32).isNull(), qPrintable(name));
        }
        // Fluent's own palette ink proves it is the Fluent file, not a clean one
        QImage cut = ExplorerIcons::icon(QStringLiteral("cut")).pixmap(48, 48).toImage();
        bool sawInk = false;
        for(int y = 0; y < cut.height() && !sawInk; ++y)
            for(int x = 0; x < cut.width(); ++x)
                if(qAlpha(cut.pixel(x, y)) == 255 && (cut.pixel(x, y) & 0xffffff) == (dark ? 0xebebeb : 0x424242)) { sawInk = true; break; }
        QVERIFY2(sawInk, "Fluent cut glyph in the Fluent palette ink");
    }
}

void CleanIconsTest::entriesWithoutAFileFallBackToFluentOrStayUnknown() {
    // synthetic-clean-pending is in the clean mapping with an empty file and exists in neither theme
    QVERIFY(ExplorerIcons::resourcePath(QStringLiteral("synthetic-clean-pending"), false).isEmpty());
    QVERIFY(ExplorerIcons::icon(QStringLiteral("synthetic-clean-pending")).isNull());
    QVERIFY(!QIcon::hasThemeIcon(QStringLiteral("synthetic-clean-pending")));
    QVERIFY(ExplorerIcons::icon(QStringLiteral("not-an-explorer-icon")).isNull());
}

void CleanIconsTest::disabledStateStillUsesTheNormalGlyphAt036() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    setScheme(false);
    ExplorerIcons::installTheme();
    const QIcon icon = ExplorerIcons::icon(kMono);
    const int normal = qAlpha(centre(icon.pixmap(QSize(24, 24), QIcon::Normal)));
    const int disabled = qAlpha(centre(icon.pixmap(QSize(24, 24), QIcon::Disabled)));
    QCOMPARE(normal, 255);
    QVERIFY2(qAbs(disabled - qRound(255 * 0.36)) <= 2, qPrintable(QString::number(disabled)));
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    CleanIconsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_cleanicons.moc"
