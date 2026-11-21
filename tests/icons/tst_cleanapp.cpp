// SPDX-License-Identifier: GPL-2.0-or-later
// Only built with -DEXPLORER_ICON_THEME=clean: links the production pcmanfm-core (compiled with EXPLORER_ICON_THEME_CLEAN and the
// REAL icons/clean set, in which nothing is redrawn yet) and checks that the app installs win11-clean[-dark] and that every name
// still resolves, through the Fluent fallback.
#include "explorericons.h"
#include <QApplication>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QPalette>
#include <QScopeGuard>
#include <QTest>
using namespace PCManFM;

class CleanAppTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void productionBuildInstallsTheCleanThemeAndFallsBackToFluent();
};

void CleanAppTest::productionBuildInstallsTheCleanThemeAndFallsBackToFluent() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    for(bool dark : {false, true}) {
        QPalette p;
        p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        QApplication::setPalette(p);
        ExplorerIcons::installTheme();
        const QString clean = dark ? QStringLiteral("win11-clean-dark") : QStringLiteral("win11-clean");
        const QString fluent = dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent");
        QCOMPARE(QIcon::themeName(), clean);
        QCOMPARE(QIcon::fallbackThemeName(), clean);
        QVERIFY(QFile::exists(QStringLiteral(":/icons/") + clean + QStringLiteral("/index.theme")));
        for(const QString& name : {QStringLiteral("folder"), QStringLiteral("cut"), QStringLiteral("trash"), QStringLiteral("computer"), QStringLiteral("unknown")}) {
            QVERIFY2(ExplorerIcons::resourcePath(name, dark).startsWith(QStringLiteral(":/icons/") + fluent + QStringLiteral("/")), qPrintable(name));
            QVERIFY2(!ExplorerIcons::icon(name).pixmap(32, 32).isNull(), qPrintable(name));
        }
        for(const QString& name : {QStringLiteral("inode-directory"), QStringLiteral("text-x-generic"), QStringLiteral("drive-harddisk"), QStringLiteral("user-trash")}) {
            QVERIFY2(QIcon::hasThemeIcon(name), qPrintable(name));
            QVERIFY2(!QIcon::fromTheme(name).pixmap(32, 32).isNull(), qPrintable(name));
        }
        QVERIFY(ExplorerIcons::icon(QStringLiteral("not-an-explorer-icon")).isNull());
    }
}

QTEST_MAIN(CleanAppTest)
#include "tst_cleanapp.moc"
