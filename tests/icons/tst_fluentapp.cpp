// SPDX-License-Identifier: GPL-2.0-or-later
// The real Application::init() + MainWindow must list a folder with the Fluent theme (offscreen only).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QAbstractItemView>

class FluentAppTest : public QObject {
    Q_OBJECT
    static QColor paletteColour(const QString& key, bool dark) {
        QFile f(QStringLiteral(FLUENT_PALETTE_JSON));
        if(!f.open(QIODevice::ReadOnly)) return {};
        const QJsonObject cats = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("categories")).toObject();
        return QColor(cats.value(key).toObject().value(dark ? QStringLiteral("dark") : QStringLiteral("light")).toString());
    }
    static int countNear(const QImage& img, const QColor& c) {
        int n = 0;
        for(int y = 0; y < img.height(); ++y)
            for(int x = 0; x < img.width(); ++x) {
                const QColor p = img.pixelColor(x, y);
                if(qAbs(p.red() - c.red()) <= 3 && qAbs(p.green() - c.green()) <= 3 && qAbs(p.blue() - c.blue()) <= 3) ++n;
            }
        return n;
    }
    void listingShowsTheFluentFolder(bool dark) {
        const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
        QPalette p;
        p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
        p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        QApplication::setPalette(p);
        PCManFM::ExplorerIcons::installTheme();      // what Application::init() does at start-up and on a scheme change
        QTemporaryDir root; QVERIFY(root.isValid());
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral("mk-ref")));
        QDir sub(root.filePath(QStringLiteral("mk-ref")));
        QVERIFY(sub.mkdir(QStringLiteral("Documentos")));
        QVERIFY(sub.mkdir(QStringLiteral("Imagens")));
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(sub.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* view = window.currentPage()->folderView();
        QTRY_COMPARE(view->model()->rowCount(), 2);
        QTest::qWait(300);
        const QImage shot = view->childView()->viewport()->grab().toImage();
        const QColor folder = paletteColour(QStringLiteral("folder"), dark);
        QVERIFY(folder.isValid());
        const int hits = countNear(shot, folder);
        if(qEnvironmentVariableIsSet("FLUENT_APP_SHOT_DIR"))
            QVERIFY(window.grab().save(QStringLiteral("%1/mk-ref-%2.png").arg(qEnvironmentVariable("FLUENT_APP_SHOT_DIR"), dark ? QStringLiteral("dark") : QStringLiteral("light"))));
        QVERIFY2(hits >= 40, qPrintable(QStringLiteral("folder colour %1 found in %2 px (dark=%3)").arg(folder.name()).arg(hits).arg(dark)));
    }
private Q_SLOTS:
    void applicationInitSelectsTheFluentTheme() {
        QCOMPARE(QIcon::themeName().startsWith(QStringLiteral("win11-fluent")), true);
        QCOMPARE(QIcon::fallbackThemeName().startsWith(QStringLiteral("win11-fluent")), true);
        QVERIFY(QIcon::hasThemeIcon(QStringLiteral("inode-directory")));
    }
    // Evidence only: FLUENT_APP_LIST_DIR=/tmp/mk-ref FLUENT_APP_SHOT_DIR=<dir> saves the real window listing that folder.
    void savesWindowScreenshotsOfTheRequestedFolder() {
        const QString dir = qEnvironmentVariable("FLUENT_APP_LIST_DIR"), out = qEnvironmentVariable("FLUENT_APP_SHOT_DIR");
        if(dir.isEmpty() || out.isEmpty()) QSKIP("evidence run only");
        for(bool dark : {false, true}) {
            const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
            QPalette p;
            p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
            p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
            p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
            p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
            QApplication::setPalette(p);
            PCManFM::ExplorerIcons::installTheme();
            PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(dir.toUtf8().constData()));
            window.resize(1104, 642);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            QTRY_VERIFY(window.currentPage()->folderView()->model()->rowCount() > 0);
            QTest::qWait(500);
            QVERIFY(window.grab().save(QStringLiteral("%1/window-%2-%3.png").arg(out, QFileInfo(dir).fileName(), dark ? QStringLiteral("dark") : QStringLiteral("light"))));
        }
    }
    void listingMkRefShowsTheFolderColourLight() { listingShowsTheFluentFolder(false); }
    void listingMkRefShowsTheFolderColourDark() { listingShowsTheFluentFolder(true); }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + QStringLiteral("/state")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("fluent-ui-test"));
    const auto folderConfig = (config.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    FluentAppTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_fluentapp.moc"
