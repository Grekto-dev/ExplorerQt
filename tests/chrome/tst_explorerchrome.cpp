// SPDX-License-Identifier: GPL-2.0-or-later
// Pixel tests of the top chrome (tab strip / address row / command bar) against the Windows 11 light measurements
// (.state/fidelity/reference/phase5/light-*/measurements.json) rendered offscreen at 1104x642, plus dark non-regression.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include "explorertokens.h"
#include "exploreranimation.h"
#include "explorericons.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QLineEdit>
#include <QTabBar>
#include <QImage>
#include <QCryptographicHash>
#include <QFontInfo>
#include <QDirIterator>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QScopeGuard>
#include <libfm-qt6/core/folderconfig.h>

using PCManFM::ExplorerAnimation;
namespace {
QString hex(const QImage& im, int x, int y) { return im.pixelColor(x, y).name(); }
QPalette darkPalette() {
    QPalette d;
    d.setColor(QPalette::Window, QColor(0x20,0x20,0x20)); d.setColor(QPalette::WindowText, QColor(0xf0,0xf0,0xf0));
    d.setColor(QPalette::Base, QColor(0x2b,0x2b,0x2b)); d.setColor(QPalette::Text, QColor(0xf0,0xf0,0xf0));
    return d;
}
QPalette lightPalette() {
    QPalette l; l.setColor(QPalette::Window, QColor(0xf0,0xf0,0xf0)); l.setColor(QPalette::WindowText, Qt::black);
    l.setColor(QPalette::Base, Qt::white); l.setColor(QPalette::Text, Qt::black);
    return l;
}
}

class ChromeTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder_;
    QString out_ = qEnvironmentVariable("CHROME_ARTIFACTS");
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    WinPtr open(const QPalette& pal) {
        QApplication::setPalette(pal);
        for(const auto& n : {QStringLiteral("Documentos"), QStringLiteral("Imagens"), QStringLiteral("Músicas")}) QDir(folder_.path()).mkdir(n);
        WinPtr w(new PCManFM::MainWindow(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData())));
        w->resize(1104, 642); w->show();
        QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(400);
        return w;
    }
    QImage shot(PCManFM::MainWindow* w, const QString& name) {
        QCoreApplication::processEvents();
        const QImage img = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
        if(!out_.isEmpty()) { QDir().mkpath(out_); img.save(out_ + QLatin1Char('/') + name + QStringLiteral(".png")); }
        return img;
    }
private Q_SLOTS:
    void initTestCase() { QVERIFY(folder_.isValid()); }
    void cleanup() { QApplication::setPalette(lightPalette()); }

    void lightHeightsMatchTheMeasuredStrips() {
        auto w = open(lightPalette());
        auto* title = w->findChild<QWidget*>(QStringLiteral("explorerTitleBar"));
        auto* nav = w->findChild<QToolBar*>(QStringLiteral("explorerNavigation"));
        auto* cmd = w->findChild<QToolBar*>(QStringLiteral("explorerCommands"));
        QVERIFY(title && nav && cmd);
        QCOMPARE(title->mapTo(w.get(), QPoint()).y(), 1);
        QCOMPARE(title->height(), 38 + 1);                       // 38 strip + 1 divider (y=1..39)
        QCOMPARE(nav->mapTo(w.get(), QPoint()).y(), 40);
        QCOMPARE(nav->height(), 48 + 1);                         // 48 row + divider (y=40..88)
        QCOMPARE(cmd->mapTo(w.get(), QPoint()).y(), 89);
        QCOMPARE(cmd->height(), 46 + 1);                         // 46 bar + divider (y=89..135)
    }
    void lightColoursMatchTheMeasuredPixels() {
        auto w = open(lightPalette());
        const QImage im = shot(w.get(), QStringLiteral("light-1104x642"));
        QCOMPARE(im.size(), QSize(1104, 642));
        QCOMPARE(hex(im, 700, 12), QStringLiteral("#ccdeeb"));     // tab strip (Mica sample used as solid)
        QCOMPARE(hex(im, 700, 39), QStringLiteral("#c2d0df"));     // divider y=39
        QCOMPARE(hex(im, 700, 44), QStringLiteral("#f0f5fa"));     // address row
        QCOMPARE(hex(im, 700, 88), QStringLiteral("#bfcbda"));     // divider y=88
        QCOMPARE(hex(im, 700, 100), QStringLiteral("#ffffff"));    // command bar
        QCOMPARE(hex(im, 700, 135), QStringLiteral("#c0cbda"));    // divider y=135
        QCOMPARE(hex(im, 30, 12), QStringLiteral("#f0f5f9"));      // active tab (x=11..246 in the reference)
        QCOMPARE(hex(im, 30, 12 + 0), im.pixelColor(30, 30).name());   // tab continues down to the address row
        const QColor field = im.pixelColor(500, 64);
        QVERIFY2(field.name() == QStringLiteral("#fbfcfd") || field.name() == QStringLiteral("#fafcfd"), qPrintable(field.name()));   // address field
    }
    void lightTabIsClearlyLighterThanTheStrip() {
        auto w = open(lightPalette());
        const QImage im = shot(w.get(), QStringLiteral("light-tab"));
        QVERIFY(im.pixelColor(30, 12).lightness() > im.pixelColor(700, 12).lightness());
    }
    void tabHasRoundedTopCornersAndFolderIconAndClose() {
        auto w = open(lightPalette());
        const QImage im = shot(w.get(), QStringLiteral("light-tab-corner"));
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs"));
        QVERIFY(tabs); QVERIFY(!tabs->tabIcon(0).isNull()); QVERIFY(tabs->tabsClosable());
        const QPoint o = tabs->mapTo(w.get(), QPoint());
        // rounded top corners: the outermost top-left pixel of the tab shows the strip, a few px inside it is the tab colour
        const QRect r = tabs->tabRect(0);
        QCOMPARE(hex(im, o.x() + r.left(), o.y() + r.top()), QStringLiteral("#ccdeeb"));
        QCOMPARE(hex(im, o.x() + r.left() + 12, o.y() + r.top() + 2), QStringLiteral("#f0f5f9"));
        QCOMPARE(hex(im, o.x() + r.right(), o.y() + r.top()), QStringLiteral("#ccdeeb"));
        QCOMPARE(r.height() >= 30, true);
    }
    void captionButtonsHoverAndCloseIsRed() {
        auto w = open(lightPalette());
        const auto at = [&](const char* name) { auto* b = w->findChild<QToolButton*>(QString::fromLatin1(name)); return b; };
        QVERIFY(at("explorerMinimize") && at("explorerMaximize") && at("explorerClose"));
        QToolButton* close = at("explorerClose");
        const QPoint c = close->mapTo(w.get(), QPoint(3, 3));
        QTest::mouseMove(w.get(), c); QTest::qWait(60);
        QTest::mouseMove(close, QPoint(3, 3)); QTest::qWait(60);
        QImage im = shot(w.get(), QStringLiteral("light-close-hover"));
        QCOMPARE(hex(im, c.x(), c.y()), QStringLiteral("#c42b1c"));
        QToolButton* min = at("explorerMinimize");
        const QPoint m = min->mapTo(w.get(), QPoint(3, 3));
        QTest::mouseMove(min, QPoint(3, 3)); QTest::qWait(60);
        im = shot(w.get(), QStringLiteral("light-min-hover"));
        QCOMPARE(hex(im, m.x(), m.y()), QStringLiteral("#c4d5e4"));
    }
    void commandBarHasMeasuredButtonsInOrderWithPtBrLabels() {
        auto w = open(lightPalette());
        auto* cmd = w->findChild<QToolBar*>(QStringLiteral("explorerCommands"));
        const auto find = [&](const QString& name) { return cmd->findChild<QToolButton*>(name); };
        const QStringList names{QStringLiteral("explorerNew"), QStringLiteral("explorerCut"), QStringLiteral("explorerCopy"), QStringLiteral("explorerPaste"),
                                QStringLiteral("explorerRename"), QStringLiteral("explorerShare"), QStringLiteral("explorerDelete"), QStringLiteral("explorerSort"),
                                QStringLiteral("explorerView"), QStringLiteral("explorerMore"), QStringLiteral("explorerDetails")};
        int last = -1;
        for(const auto& n : names) {
            auto* b = find(n); QVERIFY2(b, qPrintable(n)); QVERIFY2(b->isVisibleTo(cmd), qPrintable(n));
            const int x = b->mapTo(cmd, QPoint()).x(); QVERIFY2(x > last, qPrintable(n)); last = x;
        }
        QCOMPARE(find(QStringLiteral("explorerNew"))->text(), QStringLiteral("Novo"));
        QCOMPARE(find(QStringLiteral("explorerSort"))->text(), QStringLiteral("Classificar"));
        QCOMPARE(find(QStringLiteral("explorerView"))->text(), QStringLiteral("Visualizar"));
        QCOMPARE(find(QStringLiteral("explorerDetails"))->text(), QStringLiteral("Detalhes"));
        QVERIFY(!find(QStringLiteral("explorerDetails"))->isEnabled());    // no details pane in this app: shown disabled, documented
        QVERIFY(!find(QStringLiteral("explorerShare"))->isEnabled());
        QCOMPARE(find(QStringLiteral("explorerCopy"))->toolButtonStyle(), Qt::ToolButtonIconOnly);
        // Detalhes sits at the right edge, after the spacer
        QVERIFY(find(QStringLiteral("explorerDetails"))->mapTo(cmd, QPoint()).x() > cmd->width() - 140);
    }
    void commandButtonHoverPaintsTheMeasuredPlate() {
        auto w = open(lightPalette());
        auto* copy = w->findChild<QToolButton*>(QStringLiteral("explorerCopy"));
        QVERIFY(copy);
        copy->setEnabled(true);
        const QPoint c = copy->mapTo(w.get(), QPoint(copy->width() / 2, 4));
        QTest::mouseMove(copy, QPoint(copy->width() / 2, 4)); QTest::qWait(80);
        QImage im = shot(w.get(), QStringLiteral("light-copy-hover"));
        QCOMPARE(hex(im, c.x(), c.y()), QStringLiteral("#f6f6f6"));   // A11-hover-copiar plate colour
        QTest::mousePress(copy, Qt::LeftButton, {}, QPoint(copy->width() / 2, 4)); QTest::qWait(60);
        im = shot(w.get(), QStringLiteral("light-copy-pressed"));
        QTest::mouseRelease(copy, Qt::LeftButton, {}, QPoint(copy->width() / 2, 4));
        QCOMPARE(hex(im, c.x(), c.y()), QStringLiteral("#f9f9f9"));   // A11-pressionado-copiar
    }
    void searchBoxSaysPesquisarEmAndStaysALocalFilter() {
        auto w = open(lightPalette());
        auto* s = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        QVERIFY(s);
        QVERIFY2(s->placeholderText().startsWith(QStringLiteral("Pesquisar em ")), qPrintable(s->placeholderText()));
        QVERIFY(s->toolTip().contains(QStringLiteral("Filtro local")));
        QVERIFY2(s->placeholderText().endsWith(w->currentPage()->title()), qPrintable(s->placeholderText()));   // "Pesquisar em <pasta>"
        QCOMPARE(s->height(), 32);
        const QPoint p = s->mapTo(w.get(), QPoint(4, 16));
        const QImage im = shot(w.get(), QStringLiteral("light-search"));
        QCOMPARE(hex(im, p.x(), p.y()), QStringLiteral("#fbfcfd"));    // (reference #fafcfd/#fbfcfd)
    }
    void addressRowButtonsAreFluentAndHoverPlateMatches() {
        auto w = open(lightPalette());
        auto* back = w->findChild<QToolButton*>(QStringLiteral("explorerRefresh"));
        QVERIFY(back);
        const QPoint c = back->mapTo(w.get(), QPoint(back->width() / 2, 4 + 2));
        QTest::mouseMove(back, QPoint(back->width() / 2, 6)); QTest::qWait(80);
        const QImage im = shot(w.get(), QStringLiteral("light-refresh-hover"));
        QCOMPARE(hex(im, c.x(), c.y()), QStringLiteral("#e7edf0"));    // A12-hover-atualizar plate
    }
    void addressFieldHasRoundedCornersAndNoNativeFrame() {
        auto w = open(lightPalette());
        auto* a = w->findChild<QWidget*>(QStringLiteral("explorerAddress"));
        QVERIFY(a); QCOMPARE(a->height(), 32);
        const QPoint tl = a->mapTo(w.get(), QPoint(0, 0));
        const QImage im = shot(w.get(), QStringLiteral("light-addr-corner"));
        QCOMPARE(hex(im, tl.x(), tl.y()), QStringLiteral("#f0f5fa"));        // rounded: corner pixel shows the row, not the field
        QCOMPARE(hex(im, tl.x() + 40, tl.y() + 2), QStringLiteral("#fbfcfd"));
    }
    void selawikIsTheApplicationFont() {
        QVERIFY(PCManFM::explorerInstallFonts());
        QCOMPARE(QFontInfo(QApplication::font()).family(), QStringLiteral("Selawik"));
        QCOMPARE(QApplication::font().pointSize(), 9);
        QCOMPARE(qRound(QFontInfo(QApplication::font()).pixelSize() * 96.0 / QGuiApplication::primaryScreen()->logicalDotsPerInchY()), 12);
        auto w = open(lightPalette());
        QCOMPARE(QFontInfo(w->findChild<QToolButton*>(QStringLiteral("explorerNew"))->font()).family(), QStringLiteral("Selawik"));
    }
    void onlyManifestedFontFilesAreEmbedded() {
        QFile mf(QStringLiteral(SELAWIK_DIR "/manifest.json")); QVERIFY(mf.open(QIODevice::ReadOnly));
        const auto files = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("files")).toObject();
        QStringList seen;
        QDirIterator it(QStringLiteral(":/fonts"), QDir::Files, QDirIterator::Subdirectories);
        while(it.hasNext()) {
            it.next(); seen << it.fileName();
            QVERIFY2(files.contains(it.fileName()), qPrintable(it.fileName()));
            QFile f(it.filePath()); QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex()),
                     files.value(it.fileName()).toObject().value(QStringLiteral("sha256")).toString());
        }
        QCOMPARE(seen.size(), files.size());
    }
    void darkChromeIsDarkAndLegible() {
        auto w = open(darkPalette());
        QTRY_VERIFY(ExplorerAnimation::darkMode());
        const QImage im = shot(w.get(), QStringLiteral("dark-1104x642"));
        QVERIFY2(im.pixelColor(700, 12).lightness() < 70, qPrintable(hex(im, 700, 12)));
        QVERIFY2(im.pixelColor(700, 44).lightness() < 70, qPrintable(hex(im, 700, 44)));
        QVERIFY2(im.pixelColor(700, 100).lightness() < 70, qPrintable(hex(im, 700, 100)));
        QVERIFY(im.pixelColor(30, 12).lightness() > im.pixelColor(700, 12).lightness());   // active tab still distinct
        auto* cmd = w->findChild<QToolBar*>(QStringLiteral("explorerCommands"));
        QCOMPARE(cmd->height(), 47);
        auto* s = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        const QPoint p = s->mapTo(w.get(), QPoint(40, 16));
        QVERIFY(im.pixelColor(p).lightness() < 90);
        // text colour of the command bar button is light on dark
        auto* nw = w->findChild<QToolButton*>(QStringLiteral("explorerNew"));
        QVERIFY(nw->palette().color(QPalette::ButtonText).lightness() > 150 || w->styleSheet().contains(QStringLiteral("#f0f0f0")));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("chrome-test"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    ChromeTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_explorerchrome.moc"
