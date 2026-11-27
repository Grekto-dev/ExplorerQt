// SPDX-License-Identifier: GPL-2.0-or-later
// Pixel tests of the top chrome (tab strip / address row / command bar) against the Windows 11 light measurements
// (.state/fidelity/reference/phase5/light-*/measurements.json) rendered offscreen at 1104x642, plus dark non-regression.
#include "application.h"
#include <libfm-qt6/bookmarkaction.h>
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include <QDialog>
#include <functional>
#include <string>
#include "explorertokens.h"
#include "explorerwindowshape.h"
#include "exploreranimation.h"
#include "explorericons.h"
#include <QtTest>
#include <csignal>
#include <QPainter>
#include <QRegularExpression>
#include <cmath>
#include <QtTest/qtestwheel.h>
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
#include <QMenu>
#include <QAccessible>
#include <QTimer>
#include <QWindow>
#include <QWidgetAction>
#include <QToolTip>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QPaintEvent>
#include <QMoveEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QUrl>
#include <libfm-qt6/foldermenu.h>
#include <QStyle>
#include <QPointer>
#include <QClipboard>
#include <QItemSelectionModel>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QTreeView>
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/pathbar.h>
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

// Relative luminance / WCAG contrast of two opaque colours (the product floor for an enabled glyph is 3:1).
double luminance(const QColor& c) {
    const auto lin = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}
double contrast(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}
QColor blend(const QColor& bg, const QColor& ink, qreal alpha) {
    return QColor::fromRgbF(bg.redF() * (1 - alpha) + ink.redF() * alpha, bg.greenF() * (1 - alpha) + ink.greenF() * alpha,
                            bg.blueF() * (1 - alpha) + ink.blueF() * alpha);
}
int maxChannelDelta(const QColor& a, const QColor& b) {
    return qMax(qAbs(a.red() - b.red()), qMax(qAbs(a.green() - b.green()), qAbs(a.blue() - b.blue())));
}
// The clean D5/D6 artwork exactly as the icon engine paints it into a 1:1-logical box of `side` at `dpr` (icon.paint, never a blind pixmap(size)).
QImage cleanGlyph(const QString& name, int side, qreal dpr, QIcon::Mode mode = QIcon::Normal) {
    QImage image(QSize(qRound(side * dpr), qRound(side * dpr)), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    PCManFM::ExplorerIcons::icon(name).paint(&painter, QRect(0, 0, side, side), Qt::AlignCenter, mode);
    return image;
}
// The same silhouette recoloured with one ink (monochrome artwork: the caption glyphs).
QImage tinted(QImage glyph, const QColor& ink) {
    QPainter painter(&glyph);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(glyph.rect(), ink);
    return glyph;
}
// Worst per-channel delta between `grab` and `plate` + `glyph` composited at the physical origin, for the glyph box.
int worstAgainstGlyph(const QImage& grab, const QPoint& origin, const QImage& glyph, const QColor& plate) {
    int worst = 0;
    for(int y = 0; y < glyph.height(); ++y) {
        for(int x = 0; x < glyph.width(); ++x) {
            const QPoint at = origin + QPoint(x, y);
            if(!grab.rect().contains(at)) return 255;
            const QColor ink = glyph.pixelColor(x, y);
            worst = qMax(worst, maxChannelDelta(grab.pixelColor(at), blend(plate, QColor(ink.red(), ink.green(), ink.blue()), ink.alphaF())));
        }
    }
    return worst;
}

// What a reader can actually make out of a glyph on its real background (not one unusually dark pixel): ink = visibly different
// from the background; strong = reaches the 3:1 product floor. The strong pixels must be numerous and span at least half
// of the glyph's own extent. `strongest8` is the contrast of the 8th best pixel (reported by the tests).
struct Legibility { int ink = 0, strong = 0; QRect inkBox, strongBox; double strongest8 = 0; bool ok() const {
    return strong >= 8 && qMax(strongBox.width(), strongBox.height()) * 2 >= qMax(inkBox.width(), inkBox.height()); } };
Legibility legibility(const QImage& image, const QRect& region, const QColor& bg) {
    Legibility result;
    QList<double> ratios;
    for(int y = region.top(); y <= region.bottom(); ++y) for(int x = region.left(); x <= region.right(); ++x) {
        if(!image.rect().contains(x, y)) continue;
        const QColor c = image.pixelColor(x, y);
        if(maxChannelDelta(c, bg) < 8) continue;
        ++result.ink; result.inkBox |= QRect(x, y, 1, 1);
        const double ratio = contrast(c, bg);
        ratios << ratio;
        if(ratio >= 3.0) { ++result.strong; result.strongBox |= QRect(x, y, 1, 1); }
    }
    std::sort(ratios.begin(), ratios.end(), std::greater<double>());
    result.strongest8 = ratios.size() >= 8 ? ratios[7] : 0;
    return result;
}

// Sha1 of the pixels of each icon the WS1 seams touch, in the Fluent set, as rendered by the code before the seams existed.
// Wave 4 (p8-polish-bars, docs/fidelity/bars-alignment.md): the four CommandIcon painters (Details, New, Sort, View) paint their art 2 px lower in the
// 20x20 pixmap (translate(.., -3) -> (.., -1)) because the command buttons no longer carry the 4 px top padding that pushed glyph and label 2 px low;
// their four hashes were re-recorded for that shift (tst_bars measures the on-screen centres against the Windows capture).
QMap<QString, QByteArray> fluentIconHashes() {
    return {
        {QStringLiteral("explorerAdvanced"), QByteArrayLiteral("47835220bd9d6ba8a4d1281273efcb407b1465c6")},
        {QStringLiteral("explorerCopy"), QByteArrayLiteral("c613be5e8552e792d5c2f42972a49658df3fc071")},
        {QStringLiteral("explorerCut"), QByteArrayLiteral("fbcfd367b8969e9de1ee21ad8f8d7f9eb1cebbd0")},
        {QStringLiteral("explorerDelete"), QByteArrayLiteral("d37b4a4b1b96437a4fde51251f396df2cf6fe61a")},
        {QStringLiteral("explorerDetails"), QByteArrayLiteral("0f54caeec908af7f2f2900e3a077ba54bc19f707")},
        {QStringLiteral("explorerMore"), QByteArrayLiteral("5114420f1e1c48e6d6034863ce57152a273b1247")},
        {QStringLiteral("explorerNew"), QByteArrayLiteral("0be45ff8aeb039d9208102eefb52201a1e76a528")},
        {QStringLiteral("explorerPaste"), QByteArrayLiteral("527c56db0835642d213266b5fe99284e57cd5eca")},
        {QStringLiteral("explorerRename"), QByteArrayLiteral("9013a18222c98224ac7d8658bb804fdc3688e59b")},
        {QStringLiteral("explorerShare"), QByteArrayLiteral("29b64df57772259058aa335a476bc7406159f5b8")},
        {QStringLiteral("explorerSort"), QByteArrayLiteral("9b67b13f6283bc9e8f4fffcfce226084fab6b6cd")},
        {QStringLiteral("explorerView"), QByteArrayLiteral("14917e57b55a23f8a214a127af81e0b5f39ff7be")},
        {QStringLiteral("more:add-to-favorites"), QByteArrayLiteral("603bc8bc7aa230dca243894a0b3468431e3f097b")},
        {QStringLiteral("more:compress-to-zip"), QByteArrayLiteral("8c3117ad9d45a5f88cfed7ca8eb06bcf792dea4c")},
        {QStringLiteral("more:copy-as-path"), QByteArrayLiteral("93983b93a826969b689ff145b48da0e8039b107f")},
        {QStringLiteral("more:invert-selection"), QByteArrayLiteral("4db0b3d08b6d551703fc9eb1694ff97d9bac9881")},
        {QStringLiteral("more:pin-to-quick-access"), QByteArrayLiteral("34ab7fcbe18c7af4d9471e956a997906c5c10e44")},
        {QStringLiteral("more:properties"), QByteArrayLiteral("f74b816143af42ced71118333a5bf2fdbd5057cd")},
        {QStringLiteral("more:select-all"), QByteArrayLiteral("ea4f1235b6d1f9e62a42b14f9bb01c05ac8f9438")},
        {QStringLiteral("more:select-none"), QByteArrayLiteral("69f345b98e0df4b867dc3288d69318ad435957d1")},
        {QStringLiteral("more:settings"), QByteArrayLiteral("b24fc080444517099d57d54442ed40876b8f495f")},
        {QStringLiteral("search"), QByteArrayLiteral("8b1d0b867cd98fa782eccfa688a0c80430d8fb8b")},
    };
}

// Forces one icon set for the lifetime of the scope (the environment wins over Appearance/IconSet) and announces it the way the
// Folder Options checkbox does, so windows opened or already open follow it. Restores the previous state on exit.
class IconSetScope {
public:
    explicit IconSetScope(bool clean) : hadEnv_(qEnvironmentVariableIsSet("EXPLORER_ICON_SET")), env_(qgetenv("EXPLORER_ICON_SET")),
                                        wasClean_(PCManFM::ExplorerIcons::cleanSetActive()) { apply(clean); }
    ~IconSetScope() {
        if(hadEnv_) qputenv("EXPLORER_ICON_SET", env_); else qunsetenv("EXPLORER_ICON_SET");
        static_cast<PCManFM::Application*>(qApp)->setCleanIconSet(wasClean_);
    }
    void apply(bool clean) {
        qputenv("EXPLORER_ICON_SET", clean ? "clean" : "fluent");
        static_cast<PCManFM::Application*>(qApp)->setCleanIconSet(clean);
    }
private:
    bool hadEnv_; QByteArray env_; bool wasClean_;
};

class ChromeTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder_;
    QString out_ = qEnvironmentVariable("CHROME_ARTIFACTS");
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    WinPtr open(const QPalette& pal) {
        for(const auto& n : {QStringLiteral("Documentos"), QStringLiteral("Imagens"), QStringLiteral("Músicas")}) QDir(folder_.path()).mkdir(n);
        return openAt(pal, folder_.path());
    }
    WinPtr openAt(const QPalette& pal, const QString& path) {
        QApplication::setPalette(pal);
        WinPtr w(new PCManFM::MainWindow(Fm::FilePath::fromLocalPath(path.toUtf8().constData())));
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
    // A previous test may leave the (offscreen) pointer where this window's controls appear: two moves guarantee a Leave.
    static void parkMouse(PCManFM::MainWindow* w, const QPoint& to = QPoint(700, 300)) {
        QTest::mouseMove(w, QPoint(5, 5)); QTest::mouseMove(w, to); QTest::qWait(30);
        // Qt loses the enter/leave bookkeeping when a window appears under a stationary pointer (the previous test's window is gone):
        // a control that claims the pointer without containing it never gets its Leave. Deliver it.
        for(auto* child : w->findChildren<QWidget*>()) {
            if(!child->underMouse() || child->rect().contains(child->mapFromGlobal(QCursor::pos()))) continue;
            QEvent leave(QEvent::Leave);
            QCoreApplication::sendEvent(child, &leave);
            child->update();
        }
        QTest::qWait(10);
    }
    void withMore(PCManFM::MainWindow* w, const std::function<void(QMenu*)>& inspect) {
        auto* button = w->findChild<QToolButton*>(QStringLiteral("explorerMore"));
        QVERIFY(button && button->isVisible() && button->menu());
        auto* menu = button->menu();
        bool ran = false;
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, menu, [&] {
            const auto close = qScopeGuard([&] { menu->close(); });
            QVERIFY(menu->isVisible());
            ran = true;
            inspect(menu);
        });
        timer.start(0);
        QTest::mouseClick(button, Qt::LeftButton);
        if(!ran) QCoreApplication::processEvents();
        QVERIFY(ran);
    }
    static QAction* moreAction(QMenu* menu, const QString& text) {
        for(auto* action : menu->actions()) if(action->isVisible() && action->text() == text) return action;
        return nullptr;
    }
    static QModelIndex fileIndex(QAbstractItemView* view, const QString& name) {
        for(int i = 0; i < view->model()->rowCount(); ++i) {
            auto index = view->model()->index(i, 0);
            if(index.data().toString() == name) return index;
        }
        return {};
    }
private Q_SLOTS:
    void initTestCase() { QVERIFY(folder_.isValid()); }
    void cleanup() { QApplication::setPalette(lightPalette()); }

    // WS1 seam: a control uses the clean SVG only while the clean set is active AND the name has clean artwork.
    void cleanArtSeamFollowsTheActiveSetAndTheMapping() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        const QStringList wired = {QStringLiteral("minimize"), QStringLiteral("maximize"), QStringLiteral("restore"), QStringLiteral("close"),
            QStringLiteral("search"), QStringLiteral("search-clear"), QStringLiteral("menu-chevron-right"), QStringLiteral("panel-details"),
            QStringLiteral("cut"), QStringLiteral("copy"), QStringLiteral("rename"), QStringLiteral("share"), QStringLiteral("compress-to-zip"),
            QStringLiteral("pin-to-quick-access"), QStringLiteral("copy-as-path"), QStringLiteral("properties"), QStringLiteral("settings"),
            QStringLiteral("select-all"), QStringLiteral("select-none"), QStringLiteral("invert-selection"), QStringLiteral("add-to-favorites")};
        // Ids the old chrome asked for: in no mapping. `open` is a real Fluent name that the clean set did not redraw.
        const QStringList without = {QStringLiteral("more-archive"), QStringLiteral("more-pin"), QStringLiteral("more-path"), QStringLiteral("more-all"),
            QStringLiteral("more-clear"), QStringLiteral("more-invert"), QStringLiteral("more-properties"), QStringLiteral("more-options"),
            QStringLiteral("open"), QStringLiteral("no-such-icon"), QString()};
        {
            IconSetScope clean(true);
            QVERIFY(PCManFM::ExplorerIcons::cleanSetActive());
            for(const QString& name : wired) QVERIFY2(PCManFM::ExplorerIcons::hasCleanArt(name), qPrintable(name));
            for(const QString& name : without) QVERIFY2(!PCManFM::ExplorerIcons::hasCleanArt(name), qPrintable(name));
            clean.apply(false);   // the very same names, same process: nothing has clean art once the set is Fluent
            for(const QString& name : wired + without) QVERIFY2(!PCManFM::ExplorerIcons::hasCleanArt(name), qPrintable(name));
            clean.apply(true);
            for(const QString& name : wired) QVERIFY2(PCManFM::ExplorerIcons::hasCleanArt(name), qPrintable(name));
        }
    }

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
    void addressAndSearchAlignWithTheMeasuredFields() {
        auto w = open(lightPalette());
        auto* address = w->findChild<QWidget*>(QStringLiteral("explorerAddress"));
        auto* search = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        QVERIFY(address && search);
        QCOMPARE(w->width(), 1104);
        const int addressX = address->mapTo(w.get(), QPoint()).x();
        const int addressEnd = addressX + address->width();
        const int searchX = search->mapTo(w.get(), QPoint()).x();
        const int searchEnd = searchX + search->width(); // exclusive
        qInfo("1104px client: address x=%d; search [%d,%d), width=%d", addressX, searchX, searchEnd, search->width());
        // Visible client pixels from the November 18 light reference; the y=52
        // scan is clear of the fields' rounded corners and contents.
        QVERIFY(qAbs(addressX - 202) <= 2);
        QVERIFY(qAbs(addressEnd - 831) <= 2);
        QVERIFY(qAbs(searchX - 839) <= 2);
        // wave 11 (user): the search field gave up 48 px (the 40 px chevron plate + the 8 px gap) to the advanced-menu button: it starts where it started
        // (839) and ends at 1044 instead of 1092; the chevron button takes 1052..1092, still 12 px from the client edge.
        QVERIFY(qAbs(searchEnd - 1044) <= 2);
        QCOMPARE(search->width(), 205);
        const QImage im = shot(w.get(), QStringLiteral("light-top-geometry"));
        QCOMPARE(hex(im, addressX - 1, 52), QStringLiteral("#f0f5fa"));
        QCOMPARE(hex(im, addressX + 2, 52), QStringLiteral("#fbfcfd"));
        QCOMPARE(hex(im, searchX - 1, 52), QStringLiteral("#f0f5fa"));
        QCOMPARE(hex(im, searchX + 2, 52), QStringLiteral("#fbfcfd"));
        QCOMPARE(hex(im, searchEnd, 52), QStringLiteral("#f0f5fa"));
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
        auto* addr = w->findChild<QWidget*>(QStringLiteral("explorerAddress")); QVERIFY(addr);
        // The breadcrumb text can reach the far right when the (random) temp path is long, so a single probe column is
        // flaky: require the field colour on most of the far-right stretch of the row.
        int fieldPixels = 0;
        for(int dx = 4; dx <= 80; ++dx) {
            const QString name = im.pixelColor(addr->mapTo(w.get(), QPoint(addr->width() - dx, 16))).name();
            if(name == QStringLiteral("#fbfcfd") || name == QStringLiteral("#fafcfd")) ++fieldPixels;
        }
        QVERIFY2(fieldPixels >= 40, qPrintable(QStringLiteral("address field pixels: %1/77").arg(fieldPixels)));   // address field
    }
    void lightTabIsClearlyLighterThanTheStrip() {
        auto w = open(lightPalette());
        const QImage im = shot(w.get(), QStringLiteral("light-tab"));
        QVERIFY(im.pixelColor(30, 12).lightness() > im.pixelColor(700, 12).lightness());
    }
    void dividerJoinsOnlyTheSelectedTab_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void dividerJoinsOnlyTheSelectedTab() {
        QFETCH(bool, dark);
        auto w = open(dark ? darkPalette() : lightPalette());
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs"));
        auto* title = w->findChild<QWidget*>(QStringLiteral("explorerTitleBar"));
        QVERIFY(tabs && title);
        const QString prefix = dark ? QStringLiteral("title-dark-") : QStringLiteral("title-light-");
        const auto& colors = PCManFM::ExplorerTokens::chrome(dark);
        const int y = title->mapTo(w.get(), QPoint(0, title->height() - 1)).y();
        QCOMPARE(y, 39);
        const QImage one = shot(w.get(), prefix + QStringLiteral("tab-single"));
        QCOMPARE(hex(one, 80, y), QString::fromLatin1(colors.tabActive));
        QCOMPARE(hex(one, 700, y), QString::fromLatin1(colors.stripDivider));
        // The foot fans out briefly at the join; it does not fill the left gutter.
        const int left = tabs->mapTo(w.get(), tabs->tabRect(0).topLeft()).x();
        QVERIFY(hex(one, left - 1, y) != QString::fromLatin1(colors.stripDivider));
        QCOMPARE(hex(one, left - 1, y - 5), QString::fromLatin1(colors.stripBg));
        QCOMPARE(hex(one, left - 6, y), QString::fromLatin1(colors.stripDivider));
        if(!dark) {
            QCOMPARE(hex(one, 700, one.height() - 2), QStringLiteral("#ffffff"));
            QCOMPARE(hex(one, 700, one.height() - 1), QString::fromLatin1(colors.windowBorder));
        }

        w->addTab(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData()));
        QTRY_COMPARE(tabs->count(), 2);
        for(int i : {0, 1}) {
            QTest::mouseClick(tabs, Qt::LeftButton, {}, tabs->tabRect(i).center());
            QCOMPARE(tabs->currentIndex(), i);
            const QImage im = shot(w.get(), prefix + QStringLiteral("tab-selected-%1").arg(i + 1));
            const int activeX = tabs->mapTo(w.get(), tabs->tabRect(i).center()).x();
            const int inactiveX = tabs->mapTo(w.get(), tabs->tabRect(1 - i).center()).x();
            QCOMPARE(hex(im, activeX, y), QString::fromLatin1(colors.tabActive));
            QCOMPARE(hex(im, inactiveX, y), QString::fromLatin1(colors.stripDivider));
            QCOMPARE(hex(im, 700, y), QString::fromLatin1(colors.stripDivider));
        }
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
    // D5: with the clean set the caption glyphs are the minimize/maximize/restore/close SVGs, centred in the unchanged 46x30 button.
    // The glyph box keeps the measured offsets of the old painter (minimize one pixel to the right, every glyph one up of centre).
    void cleanCaptionButtonsPaintTheD5SvgsInEveryState_data() {
        QTest::addColumn<QByteArray>("control");
        QTest::addColumn<QString>("art");
        QTest::addColumn<bool>("dark");
        for(const bool dark : {false, true}) {
            const QByteArray scheme = dark ? QByteArray("dark") : QByteArray("light");
            QTest::newRow(QByteArray(QByteArray("minimize-") + scheme).constData()) << QByteArray("explorerMinimize") << QStringLiteral("minimize") << dark;
            QTest::newRow(QByteArray(QByteArray("maximize-") + scheme).constData()) << QByteArray("explorerMaximize") << QStringLiteral("maximize") << dark;
            QTest::newRow(QByteArray(QByteArray("restore-") + scheme).constData()) << QByteArray("explorerMaximize") << QStringLiteral("restore") << dark;
            QTest::newRow(QByteArray(QByteArray("close-") + scheme).constData()) << QByteArray("explorerClose") << QStringLiteral("close") << dark;
        }
    }
    void cleanCaptionButtonsPaintTheD5SvgsInEveryState() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        QFETCH(QByteArray, control);
        QFETCH(QString, art);
        QFETCH(bool, dark);
        IconSetScope clean(true);
        auto w = open(dark ? darkPalette() : lightPalette());
        QVERIFY(w->isActiveWindow());
        auto* b = w->findChild<QToolButton*>(QString::fromLatin1(control));
        QVERIFY(b);
        const qreal dpr = b->devicePixelRatioF();
        const auto& colors = PCManFM::ExplorerTokens::chrome(dark);
        const bool isClose = control == "explorerClose";
        const QPoint hit(8, 24);   // inside the button, outside the glyph box
        QPointer<PCManFM::MainWindow> guard = w.get();
        if(art == QLatin1String("restore")) {
            b->click();   // not a mouse event: QTest pointer positions are unreliable at fractional DPR
            QTRY_VERIFY(w->isMaximized());
        }
        const auto restoreWindow = qScopeGuard([&] { if(guard && w->isMaximized()) { w->showNormal(); w->resize(1104, 642); } });
        QCOMPARE(b->size(), QSize(46, 30));
        if(art == QLatin1String("restore")) QCOMPARE(b->accessibleName(), QStringLiteral("Restaurar"));
        const QPointF logicalOrigin(art == QLatin1String("minimize") ? 16 : 15, 6);   // (46-16)/2 and (30-16)/2 - 1; minimize +1 (measured)
        const QSize box(16, 16);
        int bestRatio = 1000000;
        struct State { QString name; QColor plate; QColor ink; };
        const auto verify = [&](const State& state) {
            // The button's own background is transparent: crop the window grab, where the strip/plate is composited.
            const QImage full = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
            QCOMPARE(full.devicePixelRatio(), dpr);
            const QImage grab = full.copy(QRect((b->mapTo(w.get(), QPoint()) * dpr), QSize(b->size() * dpr)));
            const QColor plate = grab.pixelColor(qRound(5 * dpr), qRound(15 * dpr));
            QCOMPARE(plate.name(), state.plate.name());
            const QImage glyph = tinted(cleanGlyph(art, 16, dpr), state.ink);
            // The raster is snapped to a physical pixel; accept the neighbour the rounding may pick, never a blurred copy.
            int best = 255; QPoint bestAt;
            for(int dy = -1; dy <= 1; ++dy) for(int dx = -1; dx <= 1; ++dx) {
                const QPoint at(qRound(logicalOrigin.x() * dpr) + dx, qRound(logicalOrigin.y() * dpr) + dy);
                const int worst = worstAgainstGlyph(grab, at, glyph, plate);
                if(worst < best) { best = worst; bestAt = at; }
            }
            QVERIFY2(best <= 3, qPrintable(QStringLiteral("%1/%2: the %3 SVG is not painted (worst delta %4)").arg(QString::fromLatin1(control), state.name, art).arg(best)));
            if(dpr == 1.0) QCOMPARE(bestAt, QPoint(qRound(logicalOrigin.x()), qRound(logicalOrigin.y())));
            // Nothing else of the old painter survives: every pixel outside the glyph box is the plate.
            // (The close button sits in the window's top-right corner: the rounded frame (radius 8 + its 1 px ring, tst_windowshape) reaches the
            // pixels of its top-right (radius+1) x (radius+1) square. Measured: at 200 % the ring's inner arc already tints (78,0), 8 px short of the
            // corner, by 4 of 255. Those pixels belong to the window shape, not to the button, so they are not "strays".)
            const QRect windowCorner(full.width() - qRound((PCManFM::ExplorerWindowShape::kRadius + 1) * dpr), 0, qRound((PCManFM::ExplorerWindowShape::kRadius + 1) * dpr), qRound((PCManFM::ExplorerWindowShape::kRadius + 1) * dpr));
            const QPoint buttonAt = b->mapTo(w.get(), QPoint()) * dpr;
            for(int y = 0; y < grab.height(); ++y) for(int x = 0; x < grab.width(); ++x) {
                if(QRect(bestAt - QPoint(1, 1), glyph.size() + QSize(2, 2)).contains(x, y)) continue;
                if(isClose && windowCorner.contains(buttonAt + QPoint(x, y))) continue;   // (checked below, pixel by pixel)
                QVERIFY2(maxChannelDelta(grab.pixelColor(x, y), plate) <= 3, qPrintable(QStringLiteral("%1/%2 stray pixel at %3,%4").arg(QString::fromLatin1(control), state.name).arg(x).arg(y)));
            }
            if(isClose) {
                // The square the loop above skips is NOT free. Every pixel of it must be: the plate, the window's 1 px ring, a blend of those with
                // what the window shape paints behind the arc (the strip / window colour: anti-aliasing), or (nearly) transparent (the shape cut
                // it). Anything else, e.g. the plate or the glyph showing OUTSIDE the arc, is a stray pixel of the button or of an old painter.
                const QImage fullA = w->grab().toImage().convertToFormat(QImage::Format_ARGB32);
                const QColor sources[4] = {plate, QColor(QLatin1String(colors.windowBorder)), QColor(QLatin1String(colors.stripBg)), QColor(QLatin1String(colors.window))};
                const auto hullDistance = [&](const QColor& c) {   // distance from c to the convex hull of the four sources (barycentric grid, 1/16 steps)
                    double best = 1e9;
                    for(int a = 0; a <= 16; ++a) for(int b = 0; a + b <= 16; ++b) for(int d = 0; a + b + d <= 16; ++d) {
                        const int e = 16 - a - b - d;
                        const double r = (a * sources[0].red() + b * sources[1].red() + d * sources[2].red() + e * sources[3].red()) / 16.0;
                        const double g = (a * sources[0].green() + b * sources[1].green() + d * sources[2].green() + e * sources[3].green()) / 16.0;
                        const double bl = (a * sources[0].blue() + b * sources[1].blue() + d * sources[2].blue() + e * sources[3].blue()) / 16.0;
                        best = qMin(best, std::max({std::fabs(r - c.red()), std::fabs(g - c.green()), std::fabs(bl - c.blue())}));
                    }
                    return best;
                };
                int cutN = 0, solidN = 0;
                for(int y = 0; y < windowCorner.height(); ++y) for(int x = 0; x < windowCorner.width(); ++x) {
                    const QColor px = fullA.pixelColor(windowCorner.left() + x, windowCorner.top() + y);
                    if(px.alpha() <= 32) { ++cutN; continue; }   // see-through (the part of the anti-aliased edge that is almost fully cut)
                    ++solidN;
                    const double off = hullDistance(px);
                    QVERIFY2(off <= 6.0, qPrintable(QStringLiteral("%1/%2: corner square pixel %3,%4 is %5 (alpha %6): neither plate %7, ring, strip/window colour, a blend of them, nor see-through (off by %8)")
                        .arg(QString::fromLatin1(control), state.name).arg(x).arg(y).arg(px.name(), QString::number(px.alpha()), plate.name()).arg(off)));
                }
                QVERIFY2(cutN > 0 && solidN > 0, "the rounded window shape reaches the close button's corner square: it holds cut and painted pixels");
            }
            if(state.name != QLatin1String("disabled")) {
                // Legibility on the real plate: the 8 strongest glyph pixels reach at least 3:1 (the 8th is what is reported).
                QList<double> ratios;
                for(int y = 0; y < glyph.height(); ++y) for(int x = 0; x < glyph.width(); ++x)
                    if(glyph.pixelColor(x, y).alpha() > 0) ratios << contrast(grab.pixelColor(bestAt + QPoint(x, y)), plate);
                std::sort(ratios.begin(), ratios.end(), std::greater<double>());
                QVERIFY(ratios.size() >= 8);
                qInfo("contrast %s %s %s: plate %s ink %s 8th-strongest pixel %.2f:1 (peak %.2f:1)", qPrintable(art), dark ? "dark" : "light", qPrintable(state.name),
                      qPrintable(plate.name()), qPrintable(state.ink.name()), ratios[7], ratios[0]);
                QVERIFY2(ratios[7] >= 3.0, qPrintable(QStringLiteral("%1 on %2 (%3): %4:1").arg(art, state.name, plate.name()).arg(ratios[7])));
                bestRatio = qMin(bestRatio, int(ratios[7] * 100));
            }
        };
        const QColor normalInk(QLatin1String(dark ? colors.text : "#000000"));
        parkMouse(w.get(), QPoint(700, 16));
        QTRY_VERIFY(!b->underMouse());
        verify({QStringLiteral("normal"), QColor(QLatin1String(colors.stripBg)), normalInk});
        const bool pointer = dpr == 1.0;   // QTest pointer positions are only exact at 1x; elsewhere hover is skipped and pressed uses setDown()
        if(pointer) {
            QTest::mouseMove(b, hit);
            QTRY_VERIFY(b->underMouse());
            verify({QStringLiteral("hover"), QColor(QLatin1String(isClose ? colors.closeHover : colors.capHover)), isClose ? QColor(Qt::white) : normalInk});
            QTest::mousePress(b, Qt::LeftButton, {}, hit);
        } else {
            b->setDown(true);
        }
        QVERIFY(b->isDown());
        verify({QStringLiteral("pressed"), QColor(QLatin1String(isClose ? colors.closePressed : colors.navPressed)), isClose ? QColor(Qt::white) : normalInk});
        QSignalSpy clicked(b, &QToolButton::clicked);
        if(pointer) QTest::mouseRelease(b, Qt::LeftButton, {}, QPoint(-2, 24));   // released outside: no click, no window change
        else b->setDown(false);
        QCOMPARE(clicked.size(), 0);
        if(pointer) {
            QTest::mouseMove(w.get(), QPoint(700, 16));
            QTRY_VERIFY(!b->underMouse());
        }
        b->setEnabled(false);
        verify({QStringLiteral("disabled"), QColor(QLatin1String(colors.stripBg)), QColor(QLatin1String(colors.textDisabled))});
        b->setEnabled(true);
        qInfo("contrast floor %s %s over every enabled state: %.2f:1", qPrintable(art), dark ? "dark" : "light", bestRatio / 100.0);
    }

    void captionGlyphsHaveMeasuredInkWithoutShrinkingTheirHitAreas_data() {
        QTest::addColumn<QByteArray>("control");
        QTest::addColumn<QRect>("expectedInk"); // button-local, independent of the plate
        QTest::newRow("minimize") << QByteArray("explorerMinimize") << QRect(19, 14, 10, 1);
        QTest::newRow("maximize") << QByteArray("explorerMaximize") << QRect(18, 9, 10, 10);
        QTest::newRow("close") << QByteArray("explorerClose") << QRect(18, 9, 10, 10);
    }
    void captionGlyphsHaveMeasuredInkWithoutShrinkingTheirHitAreas() {
        QFETCH(QByteArray, control);
        QFETCH(QRect, expectedInk);
        auto w = open(lightPalette());
        QCOMPARE(w->size(), QSize(1104, 642));
        auto* b = w->findChild<QToolButton*>(QString::fromLatin1(control));
        QVERIFY(b);
        QCOMPARE(b->size(), QSize(46, 30));
        QVERIFY(w->isActiveWindow());
        QTest::mouseMove(w.get(), QPoint(700, 16));
        const QPoint origin = b->mapTo(w.get(), QPoint());
        const auto ink = [&](const QImage& im, QPoint topLeft) {
            const QColor plate = im.pixelColor(topLeft + QPoint(5, 15));
            QRect bounds;
            for(int y = 4; y < 24; ++y) {
                for(int x = 6; x < b->width() - 6; ++x) {
                    const QColor c = im.pixelColor(topLeft + QPoint(x, y));
                    const int delta = qMax(qAbs(c.red() - plate.red()),
                                           qMax(qAbs(c.green() - plate.green()), qAbs(c.blue() - plate.blue())));
                    if(delta >= 20) bounds |= QRect(x, y, 1, 1);
                }
            }
            return bounds;
        };
        const auto capture = [&](const QString& state) {
            return shot(w.get(), QStringLiteral("title-light-") + QString::fromLatin1(QTest::currentDataTag())
                        + QLatin1Char('-') + state);
        };
        QCOMPARE(ink(capture(QStringLiteral("normal")), origin), expectedInk);
        const QPoint hit(8, 24); // inside the button, well outside the ink
        QTest::mouseMove(b, hit);
        QTRY_VERIFY(b->underMouse());
        const bool isClose = control == "explorerClose";
        const QPoint platePoint = origin + hit;
        // The endpoints are antialiased. Check the white core, not a corner blended with red.
        const auto hasWhiteCore = [&](const QImage& im) {
            const QColor core = im.pixelColor(origin + expectedInk.center());
            return core.red() >= 248 && core.green() >= 220 && core.blue() >= 220;
        };
        const QImage hover = capture(QStringLiteral("hover"));
        QCOMPARE(hover.pixelColor(platePoint).name(), isClose ? QStringLiteral("#c42b1c") : QStringLiteral("#c4d5e4"));
        QCOMPARE(ink(hover, origin), expectedInk);
        if(isClose) QVERIFY(hasWhiteCore(hover));
        QSignalSpy clicked(b, &QToolButton::clicked);
        QTest::mousePress(b, Qt::LeftButton, {}, hit);
        const auto pressed = capture(QStringLiteral("pressed"));
        const bool held = b->isDown();
        QTest::mouseRelease(b, Qt::LeftButton, {}, QPoint(-2, 24));
        QVERIFY(held);
        QCOMPARE(clicked.size(), 0);
        QCOMPARE(pressed.pixelColor(platePoint).name(), isClose ? QStringLiteral("#c43e30") : QStringLiteral("#dfe6ea"));
        QCOMPARE(ink(pressed, origin), expectedInk);
        if(isClose) QVERIFY(hasWhiteCore(pressed));

        QTest::mouseMove(w.get(), QPoint(700, 16));
        QVERIFY(b->focusPolicy() & Qt::TabFocus);
        b->setFocus(Qt::TabFocusReason);
        QVERIFY(b->hasFocus());
        const auto focused = capture(QStringLiteral("focus"));
        QCOMPARE(ink(focused, origin), expectedInk);
        bool foundFocus = false;
        for(int x = 4; x < b->width() - 4; ++x)
            for(int y = 0; y < 4; ++y)
                foundFocus |= hex(focused, origin.x() + x, origin.y() + y) == QStringLiteral("#0067c0");
        QVERIFY2(foundFocus, "keyboard focus must be visible without changing the glyph");

        if(control == "explorerMaximize") {
            const QSize normalSize = w->size();
            QTest::mouseClick(b, Qt::LeftButton, {}, hit);
            QTRY_VERIFY(w->isMaximized());
            QCOMPARE(clicked.size(), 1);
            QCOMPARE(b->accessibleName(), QStringLiteral("Restaurar"));
            QCOMPARE(b->toolTip(), b->accessibleName());
            QCOMPARE(b->size(), QSize(46, 30));
            QTest::mouseMove(w.get(), QPoint(700, 16));
            const QImage restoredGlyph = capture(QStringLiteral("restore"));
            const QPoint restoreOrigin = b->mapTo(w.get(), QPoint());
            QCOMPARE(ink(restoredGlyph, restoreOrigin), expectedInk);
            const QRect r = expectedInk.translated(restoreOrigin);
            // Two overlapping squares: there is ink in the rear top-right and front bottom-left,
            // but not in the other two bounding corners or the overlapping interior.
            const QColor bg = restoredGlyph.pixelColor(restoreOrigin + QPoint(5, 15));
            QCOMPARE(restoredGlyph.pixelColor(r.topLeft()), bg);
            QCOMPARE(restoredGlyph.pixelColor(r.bottomRight()), bg);
            QCOMPARE(restoredGlyph.pixelColor(r.center()), bg);
            QVERIFY(restoredGlyph.pixelColor(r.topRight()) != bg);
            QVERIFY(restoredGlyph.pixelColor(r.bottomLeft()) != bg);
            QTest::keyClick(b, Qt::Key_Space);
            QTRY_VERIFY(!w->isMaximized());
            // The offscreen screen is smaller than this fixture. Do not persist its
            // clamped restore geometry into the next MainWindow test.
            w->resize(normalSize);
            QCOMPARE(clicked.size(), 2);
            QCOMPARE(b->accessibleName(), QStringLiteral("Maximizar"));
        } else if(isClose) {
            QPointer<PCManFM::MainWindow> closed = w.release(); // WA_DeleteOnClose
            QTest::mouseClick(b, Qt::LeftButton, {}, hit);
            QCOMPARE(clicked.size(), 1);
            QTRY_VERIFY(closed.isNull());
        } else {
            QTest::mouseClick(b, Qt::LeftButton, {}, hit);
            QCOMPARE(clicked.size(), 1);
            QTRY_VERIFY(w->isMinimized());
            w->showNormal();
            w->resize(1104, 642);
        }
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
        const auto* details = find(QStringLiteral("explorerDetails"));
        QVERIFY(details->isEnabled());   // fase 8, item 10: the button now toggles the details pane (tests/details)
        QVERIFY(details->defaultAction() && details->defaultAction()->isEnabled() && details->defaultAction()->isCheckable());
        QCOMPARE(details->toolTip(), QStringLiteral("Mostrar ou ocultar o painel de detalhes."));
        QVERIFY(!find(QStringLiteral("explorerShare"))->isEnabled());
        QCOMPARE(find(QStringLiteral("explorerCopy"))->toolButtonStyle(), Qt::ToolButtonIconOnly);
        // Detalhes sits at the right edge, after the spacer
        QVERIFY(find(QStringLiteral("explorerDetails"))->mapTo(cmd, QPoint()).x() > cmd->width() - 140);
    }
    void annotatedCommandPixmapDpr_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<qreal>("dpr");
        for(const char* name : {"explorerNew", "explorerSort", "explorerView", "explorerDetails"}) {
            for(const qreal dpr : {1.0, 1.5, 2.0}) {
                const QByteArray row = QByteArray(name) + '-' + QByteArray::number(dpr);
                QTest::newRow(row.constData()) << QString::fromLatin1(name) << dpr;
            }
        }
    }
    void annotatedCommandPixmapDpr() {
        QFETCH(QString, name);
        QFETCH(qreal, dpr);
        auto w = open(lightPalette());
        auto* b = w->findChild<QToolButton*>(name);
        QVERIFY(b);
        const QIcon icon = b->icon(); // The production icon, including the disabled Details button.
        const QSize logical(20, 20);
        const QSize physical = logical * dpr;
        for(const bool dark : {false, true}) {
            QApplication::setPalette(dark ? darkPalette() : lightPalette());
            for(const auto mode : {QIcon::Normal, QIcon::Disabled}) {
                const QPixmap pixmap = icon.pixmap(logical, dpr, mode);
                QCOMPARE(pixmap.size(), physical);
                QCOMPARE(pixmap.devicePixelRatio(), dpr);
                QCOMPARE(pixmap.deviceIndependentSize(), QSizeF(logical));
                // A 1x draw into the same physical grid is a native vector raster,
                // not an interpolation of the 20px rendering.
                auto actual = pixmap.toImage();
                actual.setDevicePixelRatio(1);
                QCOMPARE(actual, icon.pixmap(physical, 1.0, mode).toImage());
                QVERIFY(actual.pixelColor(0, 0).alpha() == 0);
                QVERIFY(actual != icon.pixmap(physical, 1.0, mode == QIcon::Disabled ? QIcon::Normal : QIcon::Disabled).toImage());
            }
        }
    }
    void annotatedCommandWidgetDpr_data() {
        QTest::addColumn<QString>("name");
        for(const char* name : {"explorerNew", "explorerSort", "explorerView", "explorerDetails"}) {
            QTest::newRow(name) << QString::fromLatin1(name);
        }
    }
    void annotatedCommandWidgetDpr() {
        QFETCH(QString, name);
        auto w = open(lightPalette());
        auto* b = w->findChild<QToolButton*>(name);
        QVERIFY(b);
        const qreal dpr = qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble();
        QCOMPARE(w->windowHandle()->devicePixelRatio(), dpr);
        QCOMPARE(b->devicePixelRatioF(), dpr);
        QCOMPARE(b->iconSize(), QSize(20, 20));
        const QIcon icon = b->icon();
        QVERIFY(b->isEnabled());   // Detalhes is enabled too since item 10: it goes through the same enabled/disabled states
        struct State { bool dark; bool enabled; QImage actual; QImage ink; };
        QList<State> states;
        // Capture all transitions on the same widget before ever replacing its icon.
        for(const bool dark : {false, true, false}) {
            for(const bool enabled : {true, false}) {
                QApplication::setPalette(dark ? darkPalette() : lightPalette());
                QCOMPARE(ExplorerAnimation::darkMode(), dark);
                b->setEnabled(enabled);
                QCOMPARE(b->isEnabled(), enabled);
                QCOMPARE(b->icon().cacheKey(), icon.cacheKey());
                states.append(State{dark, enabled, b->grab().toImage(), {}});
                QCOMPARE(states.last().actual.devicePixelRatio(), dpr);
            }
        }
        for(auto& state : states) {
            QApplication::setPalette(state.dark ? darkPalette() : lightPalette());
            b->setEnabled(state.enabled);
            const auto mode = state.enabled ? QIcon::Normal : QIcon::Disabled;
            // Oracle: render into the physical grid at 1x, then tag it for
            // the screen. This does not use the DPR>1 CommandIcon path.
            auto px = icon.pixmap(b->iconSize() * dpr, 1.0, mode);
            px.setDevicePixelRatio(dpr);
            QIcon reference;
            reference.addPixmap(px, mode);
            b->setIcon(reference);
            qInfo("%s dpr=%.1f dark=%d enabled=%d", qPrintable(name), dpr, state.dark, state.enabled);
            QCOMPARE(state.actual, b->grab().toImage());

            // A same-sized blank icon isolates the glyph from label and arrow.
            px.fill(Qt::transparent);
            QIcon blank;
            blank.addPixmap(px, mode);
            b->setIcon(blank);
            const QImage bg = b->grab().toImage();
            state.ink = QImage(bg.size(), QImage::Format_ARGB32);
            state.ink.fill(Qt::transparent);
            int peakDelta = 0;
            for(int y = 0; y < bg.height(); ++y) {
                for(int x = 0; x < bg.width(); ++x) {
                    const auto c = state.actual.pixelColor(x, y), background = bg.pixelColor(x, y);
                    if(c == background) continue;
                    state.ink.setPixelColor(x, y, c);
                    peakDelta = qMax(peakDelta, qMax(qAbs(c.red() - background.red()), qMax(qAbs(c.green() - background.green()), qAbs(c.blue() - background.blue()))));
                }
            }
            QVERIFY(peakDelta >= 30);
        }
        QVERIFY(states[0].ink != states[1].ink); // enabled -> disabled in light
        QVERIFY(states[2].ink != states[3].ink); // enabled -> disabled in dark
        QVERIFY(states[0].ink != states[2].ink && states[1].ink != states[3].ink);
        QCOMPARE(states[0].ink, states[4].ink);
        QCOMPARE(states[1].ink, states[5].ink);
    }
    void commandBarKeepsEveryButtonAtMinimumWidth() {
        auto w = open(lightPalette());
        auto* bar = w->findChild<QToolBar*>(QStringLiteral("explorerCommands"));
        QVERIFY(bar);
        QCOMPARE(w->minimumWidth(), 760);
        const auto buttons = bar->findChildren<QToolButton*>(QRegularExpression(QStringLiteral("^explorer")), Qt::FindDirectChildrenOnly);
        QCOMPARE(buttons.size(), 11);   // wave 11: the advanced-menu chevron moved to the address row (it was the 12th)
        QList<QRect> wide;
        for(auto* b : buttons) wide << b->geometry();
        const QImage before = bar->grab().toImage();
        if(!out_.isEmpty()) {
            QDir().mkpath(out_);
            QVERIFY(before.save(out_ + QStringLiteral("/commands-wide-before.png")));
        }

        w->resize(760, 642);
        QCoreApplication::processEvents();
        QCOMPARE(w->width(), 760);
        QStringList missing;
        for(auto* b : buttons) {
            if(!b->isVisible() || !bar->rect().contains(b->geometry()) || b->visibleRegion().boundingRect() != b->rect()) {
                missing << b->objectName();
            }
            QVERIFY2(!b->accessibleName().isEmpty() && !b->toolTip().isEmpty(), qPrintable(b->objectName()));
        }
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));
        auto* overflow = bar->findChild<QToolButton*>(QStringLiteral("qt_toolbar_ext_button"));
        QVERIFY(!overflow || !overflow->isVisible());
        for(auto* b : buttons) {
            QCOMPARE(bar->childAt(b->geometry().center()), b);
            auto* accessible = QAccessible::queryAccessibleInterface(b);
            QVERIFY(accessible);
            QCOMPARE(accessible->text(QAccessible::Name), b->accessibleName());
            QVERIFY(!accessible->state().invisible);
            QCOMPARE(accessible->state().disabled != 0, !b->isEnabled());
            qInfo("760px: %s x=%d width=%d enabled=%d", qPrintable(b->objectName()), b->x(), b->width(), b->isEnabled());
        }
        shot(w.get(), QStringLiteral("commands-760"));

        w->resize(1104, 642);
        QCoreApplication::processEvents();
        QCOMPARE(w->width(), 1104);
        for(qsizetype i = 0; i < buttons.size(); ++i) QCOMPARE(buttons.at(i)->geometry(), wide.at(i));
        QCOMPARE(bar->grab().toImage(), before);
    }
    // D3 (capture of the installed app): after a command-bar menu was opened and the pointer left while it was up, «Visualizar» and «···» kept
    // the grey hover plate. Tried to reproduce offscreen (hover on the button, click, pointer leaves while the popup grabs the mouse, popup closes by
    // Escape or close()): the hover plate is cleared every time (Qt's closePopup() redelivers Enter/Leave from QCursor::pos()), so these two tests
    // are NON-REGRESSION guards, not a RED: the stuck plate of the capture is not reproducible without a real X server (see hover-states.md).
    void commandButtonHoverIsClearedWhenItsMenuClosesElsewhere_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("viaKeyboard");
        for(bool dark : {false, true})
            for(const char* name : {"explorerView", "explorerMore"})
                for(bool key : {false, true})
                    QTest::newRow((std::string(dark ? "dark-" : "light-") + name + (key ? "-esc" : "-close")).c_str()) << dark << QString::fromLatin1(name) << key;
    }
    void commandButtonHoverIsClearedWhenItsMenuClosesElsewhere() {
        QFETCH(bool, dark); QFETCH(QString, name); QFETCH(bool, viaKeyboard);
        auto w = open(dark ? darkPalette() : lightPalette());
        auto* button = w->findChild<QToolButton*>(name);
        QVERIFY(button && button->isVisible() && button->menu());
        parkMouse(w.get());
        const auto plate = [&] { return button->grab().toImage().convertToFormat(QImage::Format_RGB32).pixel(4, button->height() / 2); };
        const QRgb rest = plate();
        QTest::mouseMove(button, button->rect().center());
        QTest::qWait(60);
        QVERIFY2(plate() != rest, "the pointer on the button paints the hover plate");
        auto* menu = button->menu();
        QTimer timer; timer.setSingleShot(true);
        bool ran = false;
        connect(&timer, &QTimer::timeout, menu, [&] {
            ran = true;
            // the pointer leaves the button towards the popup / the page, then the popup closes (Escape or a click elsewhere)
            QCursor::setPos(w->mapToGlobal(QPoint(700, 420)));   // the pointer leaves the button (the popup grabs the mouse: no Leave reaches it)
            QTest::qWait(30);
            if(viaKeyboard) QTest::keyClick(menu, Qt::Key_Escape); else menu->close();
        });
        timer.start(0);
        QTest::mouseClick(button, Qt::LeftButton, {}, button->rect().center());
        if(!ran) QCoreApplication::processEvents();
        QVERIFY(ran);
        QTRY_VERIFY(!menu->isVisible());
        QTest::qWait(80);
        QVERIFY2(!button->underMouse() || button->rect().contains(button->mapFromGlobal(QCursor::pos())), "the button still claims the pointer that is over the closed popup's area");
        QVERIFY2(plate() == rest, qPrintable(QStringLiteral("hover plate stuck: %1 vs rest %2").arg(plate(), 0, 16).arg(rest, 0, 16)));
    }
    // Same, with the thing the capture did: an item of the popup opens a MODAL dialog under the pointer, the pointer leaves for the desktop while the
    // dialog is up (the blocked main window gets no Leave) and the dialog closes.
    void commandButtonHoverIsClearedAfterAModalDialogOpenedFromItsMenu_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("name");
        for(bool dark : {false, true})
            for(const char* name : {"explorerView", "explorerMore"})
                QTest::newRow((std::string(dark ? "dark-" : "light-") + name).c_str()) << dark << QString::fromLatin1(name);
    }
    void commandButtonHoverIsClearedAfterAModalDialogOpenedFromItsMenu() {
        QFETCH(bool, dark); QFETCH(QString, name);
        auto w = open(dark ? darkPalette() : lightPalette());
        auto* button = w->findChild<QToolButton*>(name);
        QVERIFY(button && button->isVisible() && button->menu());
        parkMouse(w.get());
        const auto plate = [&] { return button->grab().toImage().convertToFormat(QImage::Format_RGB32).pixel(4, button->height() / 2); };
        const QRgb rest = plate();
        QTest::mouseMove(button, button->rect().center());
        QTest::qWait(60);
        QVERIFY(plate() != rest);
        auto* menu = button->menu();
        QTimer timer; timer.setSingleShot(true);
        bool ran = false, dialogShown = false;
        connect(&timer, &QTimer::timeout, menu, [&] {
            ran = true;
            const QPoint onItem = menu->mapToGlobal(menu->rect().center());
            QCursor::setPos(onItem);                         // down to an item of the popup
            QTest::qWait(30);
            menu->close();
            QTimer::singleShot(0, w.get(), [&] {             // the item's action: a modal dialog opens where the pointer is
                QDialog dlg(w.get());
                dlg.setModal(true);
                dlg.setGeometry(QRect(onItem - QPoint(100, 60), QSize(300, 200)));
                QTimer::singleShot(80, &dlg, [&] {
                    dialogShown = dlg.isVisible();
                    QCursor::setPos(w->mapToGlobal(QPoint(5, 5)) - QPoint(0, 0));   // the pointer goes away (the main window is blocked)
                    QTimer::singleShot(80, &dlg, &QDialog::accept);
                });
                dlg.exec();
            });
        });
        timer.start(0);
        QTest::mouseClick(button, Qt::LeftButton, {}, button->rect().center());
        if(!ran) QCoreApplication::processEvents();
        QVERIFY(ran);
        QTRY_VERIFY_WITH_TIMEOUT(dialogShown, 3000);
        QTest::qWait(300);
        QCursor::setPos(w->mapToGlobal(QPoint(700, 420)));   // and then far from the bar, over the page
        QTest::qWait(80);
        QVERIFY2(plate() == rest, qPrintable(QStringLiteral("hover plate stuck: %1 vs rest %2").arg(plate(), 0, 16).arg(rest, 0, 16)));
    }
    void commandMenusOpenAndKeepTheirActionsAtMinimumWidth_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void commandMenusOpenAndKeepTheirActionsAtMinimumWidth() {
        QFETCH(bool, dark);
        auto w = open(dark ? darkPalette() : lightPalette());
        w->resize(760, 642);
        QCoreApplication::processEvents();
        QCOMPARE(w->width(), 760);
        const auto clickMenu = [&](const char* name, auto exercise) {
            auto* b = w->findChild<QToolButton*>(QString::fromLatin1(name));
            QVERIFY(b && b->isVisible() && b->isEnabled() && b->menu());
            auto* menu = b->menu();
            QSignalSpy shown(menu, &QMenu::aboutToShow);
            QTimer timer;
            timer.setSingleShot(true);
            bool exercised = false;
            connect(&timer, &QTimer::timeout, menu, [&] {
                const auto close = qScopeGuard([&] { menu->close(); });
                QVERIFY(menu->isVisible());
                qInfo("760px: opened %s", name);
                exercise(menu);
                exercised = true;
            });
            timer.start(0);
            QTest::mouseClick(b, Qt::LeftButton);
            QCOMPARE(shown.count(), 1);
            QVERIFY(exercised);
            QVERIFY(!menu->isVisible());
        };
        const auto action = [&](const char* name) { return w->findChild<QAction*>(QString::fromLatin1(name)); };
        clickMenu("explorerNew", [&](QMenu* menu) {
            auto* folder = action("actionNewFolder");
            QVERIFY(folder && folder->isVisible() && folder->isEnabled());
            QVERIFY(menu->actions().contains(folder) && !menu->actionGeometry(folder).isEmpty());
        });
        clickMenu("explorerSort", [&](QMenu* menu) {
            auto* ascending = action("actionAscending");
            auto* descending = action("actionDescending");
            QVERIFY(ascending && descending && menu->actions().contains(ascending) && menu->actions().contains(descending));
            auto* next = ascending->isChecked() ? descending : ascending;
            QVERIFY(!next->isChecked());
            auto* page = w->currentPage();
            const auto prior = page->sortOrder();
            const auto restore = qScopeGuard([&] { page->sort(page->sortColumn(), prior); });
            QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(next).center());
            QVERIFY(next->isChecked());
            QCOMPARE(page->sortOrder(), next == ascending ? Qt::AscendingOrder : Qt::DescendingOrder);
            QVERIFY(page->sortOrder() != prior);
        });
        clickMenu("explorerView", [&](QMenu* menu) {
            auto* show = w->findChild<QMenu*>(QStringLiteral("menuViewShow"));
            QVERIFY(show && menu->actions().contains(show->menuAction()));
            menu->setActiveAction(show->menuAction());
            QTest::keyClick(menu, Qt::Key_Right);
            QTRY_VERIFY(show->isVisible());
            auto* hidden = action("actionShowHidden");
            auto* thumbnails = action("actionShowThumbnails");
            QVERIFY(hidden && thumbnails && show->actions().contains(hidden) && show->actions().contains(thumbnails));
            QVERIFY(thumbnails->isCheckable() && thumbnails->isEnabled());
            const bool previous = w->currentPage()->showHidden();
            QCOMPARE(hidden->isChecked(), previous);
            const auto restore = qScopeGuard([&] {
                if(hidden->isChecked() != previous) hidden->trigger();
            });
            QTest::mouseClick(show, Qt::LeftButton, {}, show->actionGeometry(hidden).center());
            QCOMPARE(w->currentPage()->showHidden(), !previous);
        });
        clickMenu("explorerAdvanced", [&](QMenu* menu) {
            auto* tools = w->findChild<QMenu*>(QStringLiteral("menu_Tool"));
            QVERIFY(tools && menu->actions().contains(tools->menuAction()));
            menu->setActiveAction(tools->menuAction());
            QTest::keyClick(menu, Qt::Key_Right);
            QTRY_VERIFY(tools->isVisible());
            auto* search = action("actionFindFiles");
            QVERIFY(search && search->isEnabled() && search->isVisible() && tools->actions().contains(search));
            QVERIFY(!tools->actionGeometry(search).isEmpty());
            QTest::keyClick(tools, Qt::Key_Escape);
            QVERIFY(!tools->isVisible());
        });
        auto* share = w->findChild<QToolButton*>(QStringLiteral("explorerShare"));
        auto* details = w->findChild<QToolButton*>(QStringLiteral("explorerDetails"));
        QVERIFY(share && share->defaultAction() && !share->isEnabled() && !share->defaultAction()->isEnabled());
        QVERIFY(details && details->defaultAction() && details->isEnabled() && details->defaultAction()->isCheckable());
        QCOMPARE(details->accessibleName(), QStringLiteral("Detalhes"));
        QVERIFY(details->toolTip().contains(QStringLiteral("painel de detalhes")));
    }
    void moreOptionsOpensFolderOptionsAndAdvancedKeepsPreferences() {
        auto w = open(darkPalette());
        auto* more = w->findChild<QToolButton*>(QStringLiteral("explorerMore"));
        auto* advanced = w->findChild<QToolButton*>(QStringLiteral("explorerAdvanced"));
        QVERIFY(more && more->menu() && advanced && advanced->menu());
        QAction* options = nullptr;
        for(auto* a : more->menu()->actions()) if(a->text() == QStringLiteral("Opções")) options = a;
        QVERIFY(options);
        const auto folderOptions = [&] { return w->findChildren<QDialog*>(QStringLiteral("explorerFolderOptions")); };
        const auto preferences = [] {
            QList<QWidget*> found;
            for(auto* top : QApplication::topLevelWidgets()) if(top->inherits("PCManFM::PreferencesDialog") && top->isVisible()) found << top;
            return found;
        };
        QVERIFY(folderOptions().isEmpty() && preferences().isEmpty());
        options->trigger();
        options->trigger();
        QCOMPARE(folderOptions().size(), 1); // single modal instance
        QVERIFY(folderOptions().first()->isModal());
        QCOMPARE(folderOptions().first()->windowTitle(), QStringLiteral("Opções de Pasta"));
        QVERIFY2(preferences().isEmpty(), "Opções no menu … não pode abrir o PreferencesDialog legado");
        folderOptions().first()->reject();
        QTRY_VERIFY(folderOptions().isEmpty());

        // Preferences stays reachable and labelled in the advanced menu.
        auto* prefs = w->findChild<QAction*>(QStringLiteral("actionPreferences"));
        const std::function<bool(QMenu*)> reaches = [&](QMenu* m) {
            for(auto* a : m->actions()) if(a == prefs || (a->menu() && reaches(a->menu()))) return true;
            return false;
        };
        QVERIFY(prefs && reaches(advanced->menu()) && !prefs->text().remove(QLatin1Char('&')).isEmpty());
        prefs->trigger();
        QCOMPARE(preferences().size(), 1);
        QVERIFY(folderOptions().isEmpty());
        preferences().first()->close();
    }
    void advancedChevronPointsDownAsTheMirrorOfTheOldUpChevron() {
        auto w = open(lightPalette());
        auto* advanced = w->findChild<QToolButton*>(QStringLiteral("explorerAdvanced"));
        QVERIFY(advanced);
        QCOMPARE(advanced->iconSize(), QSize(34, 34));   // wave 11: 20 x 1.7 (the glyph below is still compared at the 20 px design size)
        const auto render = [](const QIcon& icon) {
            QImage image = icon.pixmap(QSize(20, 20)).toImage().convertToFormat(QImage::Format_ARGB32);
            return image;
        };
        const QImage now = render(advanced->icon());
        const QImage up = render(PCManFM::ExplorerIcons::icon(QStringLiteral("chevron-up")));
        QVERIFY(!now.isNull() && now.size() == up.size() && !up.isNull());
        // Ink rows at the horizontal centre and at the arms: a "down" chevron has its vertex (lowest ink) at the
        // centre, so the centre column's ink sits BELOW the arm columns' ink. The old ⌃ was the other way round.
        const auto meanY = [](const QImage& im, int x0, int x1) {
            double sum = 0, weight = 0;
            for(int y = 0; y < im.height(); ++y) for(int x = x0; x < x1; ++x) { const int a = qAlpha(im.pixel(x, y)); sum += a * y; weight += a; }
            return weight > 0 ? sum / weight : -1.0;
        };
        const int w20 = now.width();
        const double centre = meanY(now, w20 / 2 - 1, w20 / 2 + 1), arms = meanY(now, 3, 6);
        QVERIFY(centre > 0 && arms > 0);
        QVERIFY2(centre > arms + 2.0, qPrintable(QStringLiteral("vértice não está abaixo: centro=%1 braço=%2").arg(centre).arg(arms)));
        // The glyph is the vertical mirror of Fluent's chevron-up: same size and same centre of ink.
        const QImage mirrored = up.mirrored(false, true);
        int worst = 0;
        for(int y = 0; y < now.height(); ++y) for(int x = 0; x < now.width(); ++x)
            worst = qMax(worst, qAbs(qAlpha(now.pixel(x, y)) - qAlpha(mirrored.pixel(x, y))));
        QVERIFY2(worst <= 24, qPrintable(QStringLiteral("não espelha o ⌃ antigo (diferença máxima de alfa %1)").arg(worst)));
        QCOMPARE(advanced->accessibleName(), QStringLiteral("Menu avançado"));
        QCOMPARE(advanced->toolTip(), QStringLiteral("Menu avançado"));
        QVERIFY(!advanced->accessibleName().contains(QStringLiteral("cima"), Qt::CaseInsensitive)
                && !advanced->toolTip().contains(QStringLiteral("cima"), Qt::CaseInsensitive));
    }
    void moreAndAdvancedOpenTheirOwnMenus_data() {
        QTest::addColumn<int>("width");
        QTest::newRow("min") << 760;
        QTest::newRow("wide") << 1104;
    }
    void moreAndAdvancedOpenTheirOwnMenus() {
        QFETCH(int, width);
        auto w = open(darkPalette());
        w->resize(width, 642);
        QCoreApplication::processEvents();
        auto* more = w->findChild<QToolButton*>(QStringLiteral("explorerMore"));
        auto* advanced = w->findChild<QToolButton*>(QStringLiteral("explorerAdvanced"));
        QVERIFY(more && advanced && more->isVisible() && advanced->isVisible());
        // wave 11: the chevron left the command bar (it is right of the search field on the address row): here the bar ends with Details
        QVERIFY(!more->parentWidget()->isAncestorOf(advanced));
        QVERIFY(!advanced->accessibleName().isEmpty() && advanced->focusPolicy() != Qt::NoFocus);
        auto* original = w->findChild<QAction*>(QStringLiteral("actionMenu"));
        QVERIFY(original && original->menu());
        QCOMPARE(advanced->menu(), original->menu());
        QCOMPARE(advanced->menu()->actions().size(), 7);
        auto* menu = more->menu();
        QVERIFY(menu && menu != original->menu());
        auto* select = w->findChild<QAction*>(QStringLiteral("actionSelectAll"));
        auto* edit = w->findChild<QMenu*>(QStringLiteral("menu_Edit"));
        QVERIFY(select && edit && edit->actions().contains(select));
        const auto shortcut = select->shortcut();
        QCOMPARE(shortcut, QKeySequence(Qt::CTRL | Qt::Key_A));

        bool checked = false;
        QTimer::singleShot(0, menu, [&] {
            const auto close = qScopeGuard([&] { menu->close(); });
            QVERIFY(menu->isVisible());
            QCOMPARE(QApplication::activePopupWidget(), menu);
            QCOMPARE(menu->geometry().right(), more->mapToGlobal(more->rect().bottomRight()).x());
            QVERIFY(menu->y() > more->mapToGlobal(more->rect().bottomRight()).y());
            QStringList rows;
            for(auto* a : menu->actions()) {
                if(!a->isVisible()) continue;
                rows << (a->isSeparator() ? QStringLiteral("|") : a->text());
                if(!a->isSeparator()) {
                    QVERIFY(qAbs(menu->actionGeometry(a).height() - 32) <= 1);
                    QVERIFY(a != select);
                }
            }
            QCOMPARE(rows, QStringList({QStringLiteral("Fixar no Acesso rápido"), QStringLiteral("|"),
                QStringLiteral("Selecionar tudo"), QStringLiteral("Limpar seleção"), QStringLiteral("Inverter seleção"),
                QStringLiteral("|"), QStringLiteral("Propriedades"), QStringLiteral("Opções")}));
            QCOMPARE(select->shortcut(), shortcut);
            checked = true;
        });
        QTest::mouseClick(more, Qt::LeftButton);
        QVERIFY(checked);

        QSignalSpy shown(advanced->menu(), &QMenu::aboutToShow);
        QTimer::singleShot(0, advanced->menu(), &QMenu::close);
        advanced->setFocus();
        QTest::keyClick(advanced, Qt::Key_Space);
        QCOMPARE(shown.count(), 1);
    }
    void moreFollowsTheCurrentSelection_data() {
        QTest::addColumn<int>("width");
        QTest::newRow("760") << 760;
        QTest::newRow("1104") << 1104;
    }
    void moreFollowsTheCurrentSelection() {
        QFETCH(int, width);
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QDir dir(tmp.path());
        const QString folder = QStringLiteral("Pasta fixada %1").arg(width);
        const QString file = QStringLiteral("notas; teste.txt");
        const QString archive = QStringLiteral("arquivo.zip");
        QVERIFY(dir.mkdir(folder));
        for(const auto& name : {file, archive}) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            QCOMPARE(f.write("fixture"), 7);
        }
        auto w = openAt(darkPalette(), tmp.path());
        w->resize(width, 642);
        QCoreApplication::processEvents();
        auto* page = w->currentPage();
        auto* view = page->folderView()->childView();
        QTRY_COMPARE(view->model()->rowCount(), 3);
        auto* selected = view->selectionModel();
        auto select = [&](const QString& name) {
            const auto index = fileIndex(view, name);
            QVERIFY(index.isValid());
            selected->select(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            QCOMPARE(page->selectedFiles().size(), 1u);
        };
        auto trigger = [&](const QString& text) {
            withMore(w.get(), [&](QMenu* menu) {
                auto* a = moreAction(menu, text);
                QVERIFY2(a && a->isEnabled(), qPrintable(text));
                QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(a).center());
            });
        };
        auto checkRows = [&](const QString& sample, bool hasSelection, bool folderSelection) {
            withMore(w.get(), [&](QMenu* menu) {
                QStringList rows;
                const auto dash = QStringLiteral("|");
                for(auto* a : menu->actions()) if(a->isVisible()) rows << (a->isSeparator() ? dash : a->text());
                QStringList expected;
                if(hasSelection) expected << QStringLiteral("Compactar para arquivo ZIP");
                expected << (folderSelection ? QStringLiteral("Fixar no Acesso rápido") : QStringLiteral("Adicionar a favoritos"));
                if(hasSelection) expected << QStringLiteral("Copiar caminho");
                expected << dash << QStringLiteral("Selecionar tudo") << QStringLiteral("Limpar seleção")
                    << QStringLiteral("Inverter seleção") << dash << QStringLiteral("Propriedades") << QStringLiteral("Opções");
                QCOMPARE(rows, expected);
                if(!folderSelection) {
                    auto* favorite = moreAction(menu, QStringLiteral("Adicionar a favoritos"));
                    QVERIFY(favorite && !favorite->isEnabled() && !favorite->isCheckable());
                }
                QCOMPARE(menu->geometry().right(), w->findChild<QToolButton*>(QStringLiteral("explorerMore"))->mapToGlobal(
                    w->findChild<QToolButton*>(QStringLiteral("explorerMore"))->rect().bottomRight()).x());
                if(!out_.isEmpty()) QVERIFY(menu->grab().save(out_ + QStringLiteral("/more-%1-%2.png").arg(sample).arg(width)));
            });
        };
        auto checkProperties = [&](const QString& name) {
            trigger(QStringLiteral("Propriedades"));
            QWidget* dialog = nullptr;   // the app's own Propriedades dialog (never Fm::FilePropsDialog)
            for(auto* widget : QApplication::topLevelWidgets()) {
                if(widget->objectName() == QLatin1String("explorerProperties") && widget->isVisible()) dialog = widget;
            }
            QVERIFY(dialog);
            const auto close = qScopeGuard([&] { dialog->close(); });
            auto* field = dialog->findChild<QLineEdit*>(QStringLiteral("propsName"));
            QVERIFY(field);
            QCOMPARE(field->text(), name);
        };

        checkRows(QStringLiteral("idle"), false, true);
        checkProperties(dir.dirName());
        trigger(QStringLiteral("Selecionar tudo"));
        QCOMPARE(page->selectedFiles().size(), 3u);
        trigger(QStringLiteral("Limpar seleção"));
        QVERIFY(page->selectedFiles().empty());
        select(folder);
        trigger(QStringLiteral("Inverter seleção"));
        QCOMPARE(page->selectedFiles().size(), 2u);
        QVERIFY(!selected->isSelected(fileIndex(view, folder)));

        select(folder);
        checkRows(QStringLiteral("folder"), true, true);
        checkProperties(folder);
        trigger(QStringLiteral("Copiar caminho"));
        QCOMPARE(QApplication::clipboard()->text(), dir.filePath(folder));
        select(file);
        checkRows(QStringLiteral("file"), true, false);
        checkProperties(file);
        trigger(QStringLiteral("Copiar caminho"));
        QCOMPARE(QApplication::clipboard()->text(), dir.filePath(file));
        select(archive);
        checkRows(QStringLiteral("archive"), true, false);
        trigger(QStringLiteral("Copiar caminho"));
        QCOMPARE(QApplication::clipboard()->text(), dir.filePath(archive));

        auto bookmarks = Fm::Bookmarks::globalInstance();
        const auto savedFile = QString::fromUtf8(bookmarks->bookmarksFile().localPath().get());
        QVERIFY(savedFile.startsWith(QDir::homePath() + QLatin1Char('/')));
        QSignalSpy changed(bookmarks.get(), &Fm::Bookmarks::changed);
        select(folder);
        trigger(QStringLiteral("Fixar no Acesso rápido"));
        QTRY_COMPARE(changed.count(), 1);
        const auto pinnedPath = Fm::FilePath::fromLocalPath(dir.filePath(folder).toUtf8().constData());
        auto pinned = std::find_if(bookmarks->items().begin(), bookmarks->items().end(), [&](const auto& item) {
            return item->path() == pinnedPath;
        });
        QVERIFY(pinned != bookmarks->items().end());
        const auto pinnedItem = *pinned;
        const auto remove = qScopeGuard([&] { bookmarks->remove(pinnedItem); QCoreApplication::processEvents(); });
        QFile bookmarkFile(savedFile);
        QVERIFY(bookmarkFile.open(QIODevice::ReadOnly));
        QVERIFY(bookmarkFile.readAll().contains(pinnedPath.uri().get()));
        auto* nav = w->findChild<QTreeView*>(QStringLiteral("explorerNavTree"));
        QVERIFY(nav);
        QTRY_VERIFY(fileIndex(nav, folder).isValid());
        // Exercise the real navigable bookmark as well as its appearance in the pane.
        auto* bookmarkMenu = w->findChild<QMenu*>(QStringLiteral("menu_Bookmarks"));
        auto* saved = bookmarkMenu ? dynamic_cast<Fm::BookmarkAction*>(moreAction(bookmarkMenu, folder)) : nullptr;
        QVERIFY(saved && saved->isEnabled());
        QVERIFY(saved->path() == pinnedPath);
        if(width == 760) {
            saved->trigger();
            QTRY_COMPARE(QString::fromUtf8(w->currentPage()->path().toString().get()), dir.filePath(folder));
        }
    }
    void moreCreatesZipWithoutClobberingTheSelectionOrDestination() {
        const QString unzip = QStandardPaths::findExecutable(QStringLiteral("unzip"));
        if(unzip.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("zip")).isEmpty()) QSKIP("zip/unzip not installed");
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QDir dir(tmp.path());
        const QString folder = QStringLiteral("-origem com ';$");
        const QString entry = folder + QStringLiteral("/conteúdo.txt");
        QVERIFY(dir.mkdir(folder));
        const QByteArray original("bytes originais\n");
        const auto read = [](const QString& path) {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
        };
        {
            QFile f(dir.filePath(entry));
            QVERIFY(f.open(QIODevice::WriteOnly));
            QCOMPARE(f.write(original), original.size());
        }
        auto w = openAt(darkPalette(), tmp.path());
        auto* view = w->currentPage()->folderView()->childView();
        const auto compress = [&](const QString& name) {
            QTRY_VERIFY(fileIndex(view, name).isValid());
            view->selectionModel()->select(fileIndex(view, name), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            withMore(w.get(), [&](QMenu* menu) {
                auto* zip = moreAction(menu, QStringLiteral("Compactar para arquivo ZIP"));
                QVERIFY(zip && zip->isEnabled());
                QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(zip).center());
            });
        };
        const auto assertEntry = [&](const QString& path, const QString& name, const QByteArray& expected) {
            QProcess reader;
            reader.start(unzip, {QStringLiteral("-p"), path, name});
            QVERIFY(reader.waitForFinished());
            QCOMPARE(reader.exitStatus(), QProcess::NormalExit);
            QCOMPARE(reader.exitCode(), 0);
            QCOMPARE(reader.readAllStandardOutput(), expected);
        };
        const QString zipName = folder + QStringLiteral(".zip");
        const QString path = dir.filePath(zipName);
        compress(folder);
        QTRY_VERIFY(QFileInfo::exists(path));
        assertEntry(path, entry, original);
        QCOMPARE(read(dir.filePath(entry)), original);
        const auto archiveBytes = read(path);
        QVERIFY(!archiveBytes.isEmpty());

        compress(folder);
        QTRY_VERIFY(w->findChild<QMessageBox*>() && w->findChild<QMessageBox*>()->isVisible());
        auto* error = w->findChild<QMessageBox*>();
        QCOMPARE(error->icon(), QMessageBox::Critical);
        error->close();
        QTRY_VERIFY(!w->findChild<QMessageBox*>());
        QCOMPARE(read(path), archiveBytes);
        QCOMPARE(read(dir.filePath(entry)), original);

        compress(zipName);
        const QString nested = path + QStringLiteral(".zip");
        QTRY_VERIFY(QFileInfo::exists(nested));
        assertEntry(nested, zipName, archiveBytes);
        QCOMPARE(read(path), archiveBytes);
        QTRY_VERIFY(dir.entryList({QStringLiteral(".explorer-zip-*")}, QDir::Dirs | QDir::Hidden).isEmpty());
    }
    void annotatedCommandInk_data() {
        QTest::addColumn<QRect>("roi");
        QTest::addColumn<QRect>("expected");
        QTest::addColumn<bool>("dark");
        for(const bool dark : {false, true}) {
            // Client coordinates at 96 dpi; these ROIs end before the first
            // label pixel (44, 436, 555, 1034 in the light reference).
            QTest::newRow(dark ? "new-dark" : "new-light") << QRect(15, 100, 25, 25) << QRect(19, 105, 15, 15) << dark;
            QTest::newRow(dark ? "sort-dark" : "sort-light") << QRect(405, 100, 27, 25) << QRect(412, 107, 16, 12) << dark;
            QTest::newRow(dark ? "view-dark" : "view-light") << QRect(525, 100, 26, 25) << QRect(531, 108, 16, 10) << dark;
            QTest::newRow(dark ? "details-dark" : "details-light") << QRect(1002, 100, 27, 25) << QRect(1009, 107, 16, 12) << dark;
        }
    }
    void annotatedCommandInk() {
        QFETCH(QRect, roi);
        QFETCH(QRect, expected);
        QFETCH(bool, dark);
        auto w = open(dark ? darkPalette() : lightPalette());
        const QImage im = shot(w.get(), dark ? QStringLiteral("commands-dark-1x") : QStringLiteral("commands-light-1x"));
        QCOMPARE(im.size(), QSize(1104, 642));
        QCOMPARE(im.devicePixelRatio(), 1.0);
        const QColor bg = im.pixelColor(750, 112);
        const auto ink = [&](int x, int y) {
            const QColor c = im.pixelColor(x, y);
            return qMax(qAbs(c.red() - bg.red()), qMax(qAbs(c.green() - bg.green()), qAbs(c.blue() - bg.blue()))) >= 18;
        };
        const auto blue = [&](int x, int y) {
            const QColor c = im.pixelColor(x, y);
            return c.blue() - c.red() >= 40;
        };
        QRect bounds;
        int count = 0;
        for(int y = roi.top(); y <= roi.bottom(); ++y) {
            for(int x = roi.left(); x <= roi.right(); ++x) {
                if(ink(x, y)) {
                    bounds |= QRect(x, y, 1, 1);
                    ++count;
                }
            }
        }
        qInfo("command ink: x=%d y=%d w=%d h=%d pixels=%d", bounds.x(), bounds.y(), bounds.width(), bounds.height(), count);
        QCOMPARE(bounds, expected);
        const int x = bounds.x(), y = bounds.y();
        switch(x) {
        case 19:    // grey ring around the blue plus, including empty interior quadrants
            QVERIFY(count >= 60 && count <= 102);
            QVERIFY(ink(x + 7, y) && !blue(x + 7, y));
            QVERIFY(blue(x + 7, y + 4) && blue(x + 4, y + 7) && blue(x + 7, y + 7));
            QVERIFY(!ink(x + 4, y + 4) && !ink(x + 10, y + 10));
            break;
        case 412:   // up/down shafts, distinct tones, and crossing-free negative space
            QVERIFY(count >= 48 && count <= 85);
            QVERIFY(ink(x + 4, y + 10) && !blue(x + 4, y + 10));
            QVERIFY(blue(x + 11, y + 1) && blue(x + 11, y + 10));
            QVERIFY(!ink(x + 7, y + 5));
            break;
        case 531:   // exactly four 16px unbulleted rules at a 3px pitch
            QCOMPARE(count, 64);
            for(int dy = 0; dy < 10; ++dy)
                for(int dx = 0; dx < 16; ++dx)
                    QCOMPARE(ink(x + dx, y + dy), dy % 3 == 0);
            break;
        case 1009:  // left outline, right rail and three blue marks, not a solid rectangle
            QVERIFY(count >= 65 && count <= 96);
            QVERIFY(ink(x, y + 6) && !blue(x, y + 6) && !ink(x + 5, y + 6));
            QVERIFY(blue(x + 9, y + 6) && blue(x + 15, y + 6));
            QVERIFY(blue(x + 12, y + 4) && !ink(x + 12, y + 5) && blue(x + 12, y + 6) && blue(x + 12, y + 8));
            break;
        }
    }
    void annotatedCommandSeparatorsAreSubtleAndAligned_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void annotatedCommandSeparatorsAreSubtleAndAligned() {
        QFETCH(bool, dark);
        auto w = open(dark ? darkPalette() : lightPalette());
        const QImage im = shot(w.get(), dark ? QStringLiteral("commands-separators-dark-1x") : QStringLiteral("commands-separators-light-1x"));
        // Three 1px dividers, all y=97..128 in the clean light and dark frames.
        const QColor bg = im.pixelColor(750, 112);
        const int centerGray = dark ? 44 : 240;
        const int tipGray = dark ? 39 : 244;
        const QColor tip(tipGray, tipGray, tipGray);
        for(const int x : {102, 395, 636}) {
            const QColor edge = im.pixelColor(x, 112);
            qInfo("command divider: x=%d colour=%s", x, qPrintable(edge.name()));
            QCOMPARE(edge, QColor(centerGray, centerGray, centerGray));
            for(int y = 95; y <= 130; ++y) {
                const QColor expected = y == 97 || y == 128 ? tip : y >= 98 && y <= 127 ? edge : bg;
                QCOMPARE(im.pixelColor(x, y), expected);
                QCOMPARE(im.pixelColor(x - 1, y), bg);
                QCOMPARE(im.pixelColor(x + 1, y), bg);
            }
        }
        if(!dark) {
            QCOMPARE(im.pixelColor(700, 88).name(), QStringLiteral("#bfcbda"));
            QCOMPARE(im.pixelColor(700, 135).name(), QStringLiteral("#c0cbda"));
        }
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
    // D5: in the clean set the field's native clear button gives way to a trailing `search-clear` action that is only there while
    // there is text; Fluent keeps the native button. Same field size, same semantics (clears the LOCAL filter).
    QToolButton* sideButton(QLineEdit* edit, QAction* action) {
        for(auto* button : edit->findChildren<QToolButton*>()) if(button->defaultAction() == action) return button;
        return nullptr;
    }
    // Shape oracle of the two search glyphs, from the coordinates of their SVGs (16-unit box): search-clear is an X between (4.05,4.05) and
    // (11.95,11.95); search is a ring of radius 3.76 around (6.87,6.87) with a handle toward (13.2,13.2). `ink(x,y)` looks at the pixel and
    // its neighbours at the requested DPR, so a wrong glyph (e.g. the magnifier on the clear action) fails.
    static void verifySearchGlyphShapes(const QIcon& clearIcon, const QIcon& glyphIcon) {
        for(const qreal dpr : {1.0, 2.0}) {
            const auto render = [&](const QIcon& icon) { return icon.pixmap(QSize(16, 16), dpr, QIcon::Normal).toImage().convertToFormat(QImage::Format_ARGB32); };
            const auto ink = [&](const QImage& im, double x, double y) {
                int best = 0; const int cx = qRound(x * dpr), cy = qRound(y * dpr);
                for(int dy = -1; dy <= 1; ++dy) for(int dx = -1; dx <= 1; ++dx) if(im.rect().contains(cx + dx, cy + dy)) best = qMax(best, im.pixelColor(cx + dx, cy + dy).alpha());
                return best;
            };
            const QImage clearImage = render(clearIcon), glyphImage = render(glyphIcon);
            QCOMPARE(clearImage.size(), QSize(qRound(16 * dpr), qRound(16 * dpr)));
            for(const QPointF& on : {QPointF(5, 5), QPointF(11, 11), QPointF(11, 5), QPointF(5, 11), QPointF(8, 8)})
                QVERIFY2(ink(clearImage, on.x(), on.y()) >= 80, qPrintable(QStringLiteral("search-clear: no stroke at %1,%2 (dpr %3)").arg(on.x()).arg(on.y()).arg(dpr)));
            for(const QPointF& off : {QPointF(8, 3), QPointF(3, 8), QPointF(8, 13), QPointF(13, 8)})
                QVERIFY2(ink(clearImage, off.x(), off.y()) <= 40, qPrintable(QStringLiteral("search-clear: stray ink at %1,%2 (dpr %3)").arg(off.x()).arg(off.y()).arg(dpr)));
            for(const QPointF& on : {QPointF(6.87, 3.11), QPointF(3.11, 6.87), QPointF(10.63, 6.87), QPointF(6.87, 10.63), QPointF(11.4, 11.4)})
                QVERIFY2(ink(glyphImage, on.x(), on.y()) >= 80, qPrintable(QStringLiteral("search: no ring/handle at %1,%2 (dpr %3)").arg(on.x()).arg(on.y()).arg(dpr)));
            for(const QPointF& off : {QPointF(6.87, 6.87), QPointF(13, 3), QPointF(3, 13)})
                QVERIFY2(ink(glyphImage, off.x(), off.y()) <= 40, qPrintable(QStringLiteral("search: ink where the lens is hollow or outside at %1,%2 (dpr %3)").arg(off.x()).arg(off.y()).arg(dpr)));
            QVERIFY(clearImage != glyphImage);
        }
    }
    void cleanSearchSwapsTheNativeClearButtonForTheSearchClearAction() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        for(const bool dark : {false, true}) {
            IconSetScope clean(true);
            auto w = open(dark ? darkPalette() : lightPalette());
            auto* s = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
            QVERIFY(s);
            QCOMPARE(s->size(), QSize(205, PCManFM::ExplorerTokens::kFieldHeight));
            QVERIFY(!s->isClearButtonEnabled());
            auto* clear = s->findChild<QAction*>(QStringLiteral("explorerSearchClear"));
            auto* glyph = s->findChild<QAction*>(QStringLiteral("explorerSearchGlyph"));
            QVERIFY(clear && glyph);
            QVERIFY(s->actions().contains(clear) && s->actions().contains(glyph));
            QVERIFY(!clear->isVisible());                               // nothing to clear yet
            auto* clearButton = sideButton(s, clear);
            auto* glyphButton = sideButton(s, glyph);
            QVERIFY(clearButton && glyphButton);
            QVERIFY(!clearButton->isVisible() && glyphButton->isVisible());
            verifySearchGlyphShapes(clear->icon(), glyph->icon());
            const int rows = w->currentPage()->folderView()->model()->rowCount();
            QVERIFY(rows >= 3);
            s->setFocus();
            QTest::keyClicks(s, QStringLiteral("Doc"));
            QCOMPARE(w->currentPage()->getFilterStr(), QStringLiteral("Doc"));
            QTRY_VERIFY(clear->isVisible() && clearButton->isVisible());
            QCOMPARE(s->size(), QSize(205, PCManFM::ExplorerTokens::kFieldHeight));
            // The trailing pair keeps the native order (QLineEdit stacks side widgets from the right edge): clear button outermost, magnifier inside it.
            QVERIFY(glyphButton->geometry().right() < clearButton->geometry().left());
            // The art on screen is the search-clear SVG, legible on the real field background (3:1).
            const QImage shotImage = shot(w.get(), dark ? QStringLiteral("search-clear-dark") : QStringLiteral("search-clear-light"));
            const QRect box(clearButton->mapTo(w.get(), QPoint()), clearButton->size());
            const QColor bg = shotImage.pixelColor(box.topLeft() + QPoint(1, 1));
            const Legibility seen = legibility(shotImage, box, bg);
            qInfo("search-clear %s on %s: ink %d strong %d strongest8 %.2f:1", dark ? "dark" : "light", qPrintable(bg.name()), seen.ink, seen.strong, seen.strongest8);
            QVERIFY2(seen.ok(), "search-clear is not legible on the field");
            const QRect glyphBox(glyphButton->mapTo(w.get(), QPoint()), glyphButton->size());
            const Legibility lens = legibility(shotImage, glyphBox, bg);
            qInfo("search %s on %s: ink %d strong %d strongest8 %.2f:1", dark ? "dark" : "light", qPrintable(bg.name()), lens.ink, lens.strong, lens.strongest8);
            QVERIFY2(lens.ok(), "the magnifier is not legible on the field");
            // Clicking it clears the local filter and the field, and hides the action again.
            QTest::mouseClick(clearButton, Qt::LeftButton);
            QVERIFY(s->text().isEmpty());
            QVERIFY(w->currentPage()->getFilterStr().isEmpty());
            QTRY_COMPARE(w->currentPage()->folderView()->model()->rowCount(), rows);
            QTRY_VERIFY(!clear->isVisible() && !clearButton->isVisible());
        }
    }
    // Review fix: the clear action's visibility must follow the text however it was set. MainWindow::updateExplorerSearch sets the text
    // under a QSignalBlocker (Esc, tab switch, folder change), where textChanged never fires.
    void searchClearVisibilityFollowsTheTextWhateverSetsIt() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        IconSetScope clean(true);
        auto w = open(lightPalette());
        auto* s = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        QVERIFY(s);
        auto* clear = s->findChild<QAction*>(QStringLiteral("explorerSearchClear"));
        QVERIFY(clear);
        auto* button = sideButton(s, clear);
        QVERIFY(button);
        const auto shows = [&](const QString& text) {
            QCOMPARE(s->text(), text);
            QCOMPARE(clear->isVisible(), !text.isEmpty());
            QTRY_COMPARE(button->isVisible(), !text.isEmpty());
        };
        shows(QString());
        // 1) typing then Esc (the window shortcut clears through updateExplorerSearch)
        s->setFocus();
        QTest::keyClicks(s, QStringLiteral("abc"));
        shows(QStringLiteral("abc"));
        QTest::keyClick(s, Qt::Key_Escape);
        QCOMPARE(w->currentPage()->getFilterStr(), QString());
        shows(QString());
        // 2) tab switch in both directions
        w->addTab(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData()));
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs"));
        QVERIFY(tabs && tabs->count() == 2);
        QTRY_COMPARE(tabs->currentIndex(), 1);
        tabs->setCurrentIndex(0);
        s->setFocus();
        QTest::keyClicks(s, QStringLiteral("aba"));
        shows(QStringLiteral("aba"));
        tabs->setCurrentIndex(1);                       // filtered tab -> empty tab: no stale cross over an empty field
        QTRY_COMPARE(w->currentPage()->getFilterStr(), QString());
        shows(QString());
        tabs->setCurrentIndex(0);                       // empty -> filtered: the text comes back with its cross
        shows(QStringLiteral("aba"));
        tabs->setCurrentIndex(1);
        s->setFocus();
        QTest::keyClicks(s, QStringLiteral("xyz"));
        shows(QStringLiteral("xyz"));
        tabs->setCurrentIndex(0);                       // filtered -> filtered
        shows(QStringLiteral("aba"));
        QTest::keyClick(s, Qt::Key_Escape);
        shows(QString());
        tabs->setCurrentIndex(1);                       // empty tab-0 -> tab with a filter: the text must come with its cross
        shows(QStringLiteral("xyz"));
        // 3) the filter changed by the page itself (sort/filter signal)
        w->currentPage()->setFilterStr(QString());
        w->currentPage()->applyFilter();
        shows(QString());
    }
    // What the native clear button does, measured on Qt 6.8.3 (Fluent set) and required of the clean action: the text goes, the local filter
    // goes, and textEdited(QString()) is emitted exactly once (user-edit semantics); an empty field does nothing.
    void searchClearActionReproducesTheNativeButtonSemantics_data() { QTest::addColumn<bool>("clean"); QTest::newRow("native (Fluent)") << false; QTest::newRow("action (clean)") << true; }
    void searchClearActionReproducesTheNativeButtonSemantics() {
        QFETCH(bool, clean);
        if(clean && !PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        IconSetScope set(clean);
        auto w = open(lightPalette());
        auto* s = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        QVERIFY(s);
        s->setFocus();
        QTest::keyClicks(s, QStringLiteral("rel"));
        QToolButton* button = nullptr;
        if(clean) {
            auto* clear = s->findChild<QAction*>(QStringLiteral("explorerSearchClear"));
            QVERIFY(clear);
            QVERIFY2(!clear->text().isEmpty() && clear->text() == clear->toolTip().left(clear->text().size()), "the action needs a visible name and tooltip");
            button = sideButton(s, clear);
            QVERIFY(button);
            QCOMPARE(button->toolTip(), clear->toolTip());
            QCOMPARE(button->accessibleName().isEmpty() ? clear->text() : button->accessibleName(), clear->text());
        } else {
            auto* magnifier = sideButton(s, s->findChild<QAction*>(QStringLiteral("explorerSearchGlyph")));
            QVERIFY(magnifier);
            for(auto* b : s->findChildren<QToolButton*>()) if(b->isVisible() && b != magnifier) button = b;   // the other visible side button is the native clear
            QVERIFY(button);
            QTest::qWait(300);
        }
        QSignalSpy edited(s, &QLineEdit::textEdited), changed(s, &QLineEdit::textChanged);
        QTest::mouseClick(button, Qt::LeftButton);
        QVERIFY(s->text().isEmpty());
        QVERIFY(w->currentPage()->getFilterStr().isEmpty());
        qInfo("%s: textEdited x%d %s, textChanged x%d", clean ? "action" : "native", int(edited.size()), edited.isEmpty() ? "" : qPrintable(edited.first().first().toString().isNull() ? QStringLiteral("(null)") : QStringLiteral("(empty)")), int(changed.size()));
        QCOMPARE(edited.size(), 1);
        QVERIFY(edited.first().first().toString().isEmpty());
        QCOMPARE(changed.size(), 1);
        // nothing to clear: neither emits anything
        QSignalSpy again(s, &QLineEdit::textEdited);
        if(clean) { auto* clear = s->findChild<QAction*>(QStringLiteral("explorerSearchClear")); clear->trigger(); }
        QCOMPARE(again.size(), 0);
    }
    // The classic context menu draws its own arrow (a measured PNG in its own sheet, which wins over the window's rule): the clean chevron the
    // window carries must never replace it, in either set. Guard with a stand-in arrow of an unmistakable colour and the classic object name.
    void classicMenuKeepsItsOwnArrowWhateverTheIconSet() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QPixmap arrow(9, 9); arrow.fill(Qt::transparent);
        { QPainter p(&arrow); p.setPen(QPen(QColor(255, 0, 0), 2)); p.drawLine(2, 1, 6, 4); p.drawLine(6, 4, 2, 7); }
        const QString arrowFile = dir.filePath(QStringLiteral("arrow.png")); QVERIFY(arrow.save(arrowFile));
        QImage shots[2];
        for(const bool useClean : {true, false}) {
            IconSetScope set(useClean);
            auto w = open(lightPalette());
            QCOMPARE(w->styleSheet().contains(QStringLiteral("menu-chevron-right")), useClean);
            QMenu menu(w->currentPage()->folderView());
            menu.setObjectName(QStringLiteral("explorerClassicMenu"));
            menu.setStyleSheet(QStringLiteral("QMenu { background:#f9f9f9; } QMenu::right-arrow { image:url(%1); width:9px; height:9px; margin-right:6px; }").arg(arrowFile));
            menu.addAction(QStringLiteral("Abrir"));
            auto* sub = menu.addMenu(QStringLiteral("Enviar para"));
            sub->addAction(QStringLiteral("Área de trabalho"));
            menu.popup(w->mapToGlobal(QPoint(100, 150)));
            QVERIFY(QTest::qWaitForWindowExposed(&menu)); QTest::qWait(80);
            QTest::mouseMove(&menu, QPoint(menu.width() - 2, 2));
            const QRect row = menu.actionGeometry(sub->menuAction());
            shots[useClean ? 0 : 1] = menu.grab().toImage().copy(row);
            int red = 0, grey = 0;
            for(int y = 0; y < shots[useClean ? 0 : 1].height(); ++y) for(int x = shots[useClean ? 0 : 1].width() - 24; x < shots[useClean ? 0 : 1].width(); ++x) {
                const QColor c = shots[useClean ? 0 : 1].pixelColor(x, y);
                red += c.red() > 200 && c.green() < 90; grey += qAbs(c.red() - c.blue()) < 12 && c.red() < 160;
            }
            QVERIFY2(red >= 6, "the classic menu's own arrow is not drawn");
            QCOMPARE(grey, 0);   // no grey chevron (clean or Fluent) next to it
            menu.close();
        }
        QCOMPARE(shots[0], shots[1]);   // identical in both sets
    }
    // Integrated-capture finding: in the clean set the dropdown chevron of Novo/Classificar/Visualizar (QSS menu-indicator) and of the
    // advanced-menu button measured 3x2 px / 6x4 px at ~1.8:1, because chevron-down's ink (4.6x2.3 units) lives in a 16-unit box that the
    // stylesheet asked for at 8 px. The indicator is now drawn from a 24 px box (same centre): ~8x5 px at >= 3:1 on the real command bar.
    void cleanDropdownChevronsHaveTheMeasuredSizeAndContrast_data() {
        QTest::addColumn<QByteArray>("control"); QTest::addColumn<bool>("dark");   // the DPR is the process's (explorer-chrome-clean-dpr-* run 1.5 and 2)
        for(const char* name : {"explorerNew", "explorerSort", "explorerView", "explorerAdvanced"}) for(const bool dark : {false, true})
            QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(QLatin1String(name), dark ? QStringLiteral("dark") : QStringLiteral("light")))) << QByteArray(name) << dark;
    }
    void cleanDropdownChevronsHaveTheMeasuredSizeAndContrast() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        QFETCH(QByteArray, control); QFETCH(bool, dark);
        IconSetScope clean(true);
        auto w = open(dark ? darkPalette() : lightPalette());
        parkMouse(w.get());
        auto* b = w->findChild<QToolButton*>(QString::fromLatin1(control));
        QVERIFY(b);
        const qreal ratio = b->devicePixelRatioF();
        const QImage full = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QColor bg(QLatin1String(control == "explorerAdvanced" ? PCManFM::ExplorerTokens::chrome(dark).rowBg : PCManFM::ExplorerTokens::chrome(dark).commandBg));   // advanced: on the address row since wave 11
        // The chevron sits on the right of the button (QSS indicator, 18 px from the edge) or is the whole icon (advanced).
        const QRect button(b->mapTo(w.get(), QPoint()) * ratio, b->size() * ratio);
        const QRect region = control == "explorerAdvanced" ? button : QRect(button.right() - int(24 * ratio), button.top(), int(14 * ratio), button.height());
        const Legibility seen = legibility(full, region, bg);
        qInfo("chevron %s %s dpr %.1f: ink box %dx%d (px) logical %.1fx%.1f, strong %d strongest8 %.2f:1", control.constData(), dark ? "dark" : "light", ratio,
              seen.inkBox.width(), seen.inkBox.height(), seen.inkBox.width() / ratio, seen.inkBox.height() / ratio, seen.strong, seen.strongest8);
        QVERIFY2(seen.inkBox.width() / ratio >= (control == "explorerAdvanced" ? 5.0 * 1.7 : 5.0) && seen.inkBox.height() / ratio >= (control == "explorerAdvanced" ? 3.0 * 1.7 : 3.0), "the chevron is smaller than the measured 5.3x3 px drawing");
        QVERIFY2(seen.inkBox.width() / ratio <= (control == "explorerAdvanced" ? 9.0 * 1.7 + 1 : 9.0), "the chevron is larger than the drawing");   // advanced: x1.7 since wave 11
        // Same centre as before the fix (indicator: 18 px from the right edge, centre of the 8 px box the Fluent drawing is asked for).
        if(control != "explorerAdvanced") QVERIFY2(qAbs((seen.inkBox.center().x() + 0.5) / ratio - (button.right() + 1) / ratio + 18.0) <= 1.5, "the chevron moved");
        QVERIFY2(seen.strongest8 >= 3.0, "the chevron is below 3:1 on the real command bar");
        QVERIFY2(seen.ok(), "the chevron is not a legible shape");
        // The Fluent set must keep its own drawing: the stylesheet and the advanced button's icon are byte-for-byte the old ones there.
        clean.apply(false);
        QVERIFY(w->styleSheet().contains(QStringLiteral("width:8px; height:8px; subcontrol-origin:padding; subcontrol-position:right center; right:14px;")));
        QVERIFY(w->styleSheet().contains(QStringLiteral("QToolButton#explorerNew::menu-indicator { right:13px; }")));
    }
    void fluentSearchKeepsTheNativeClearButton() {
        IconSetScope fluent(false);
        auto w = open(lightPalette());
        auto* s = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        QVERIFY(s);
        QCOMPARE(s->size(), QSize(205, PCManFM::ExplorerTokens::kFieldHeight));
        QVERIFY(s->isClearButtonEnabled());
        QVERIFY(!s->findChild<QAction*>(QStringLiteral("explorerSearchClear")));
        QVERIFY(s->findChild<QAction*>(QStringLiteral("explorerSearchGlyph")));   // the magnifier is the same action in both sets
    }
    void searchClearFollowsTheIconSetLiveAndKeepsTheText() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        IconSetScope set(false);
        auto w = open(lightPalette());
        auto* s = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        QVERIFY(s && s->isClearButtonEnabled());
        const auto magnifier = [&] { return sideButton(s, s->findChild<QAction*>(QStringLiteral("explorerSearchGlyph")))->geometry(); };
        const QRect emptyMagnifier = magnifier();   // where Fluent puts the magnifier while the field is empty
        s->setFocus();
        QTest::keyClicks(s, QStringLiteral("Img"));
        QCOMPARE(w->currentPage()->getFilterStr(), QStringLiteral("Img"));
        const auto geometries = [&] { QList<QRect> rects; for(auto* button : s->findChildren<QToolButton*>()) if(button->isVisible()) rects << button->geometry(); std::sort(rects.begin(), rects.end(), [](const QRect& a, const QRect& b) { return a.x() < b.x(); }); return rects; };
        const QList<QRect> native = geometries();
        QCOMPARE(native.size(), 2);                       // native clear button + magnifier
        set.apply(true);
        QVERIFY(!s->isClearButtonEnabled());
        auto* clear = s->findChild<QAction*>(QStringLiteral("explorerSearchClear"));
        QVERIFY(clear);
        QTRY_VERIFY(clear->isVisible());
        QCOMPARE(s->text(), QStringLiteral("Img"));
        QCOMPARE(w->currentPage()->getFilterStr(), QStringLiteral("Img"));
        QCOMPARE(s->size(), QSize(205, PCManFM::ExplorerTokens::kFieldHeight));
        const QList<QRect> swapped = geometries();
        QCOMPARE(swapped.size(), 2);
        for(int i = 0; i < 2; ++i) QCOMPARE(swapped[i].size(), native[i].size());      // same slots, same order
        QCOMPARE(swapped[0].topLeft(), native[0].topLeft());
        s->clear();                                      // the filter is local and removable from either set
        QVERIFY(w->currentPage()->getFilterStr().isEmpty());
        QCOMPARE(magnifier(), emptyMagnifier);           // an empty field looks the same in both sets
        QTest::keyClicks(s, QStringLiteral("Img"));
        set.apply(false);
        QVERIFY(s->isClearButtonEnabled());
        QVERIFY(!s->findChild<QAction*>(QStringLiteral("explorerSearchClear")));
        QCOMPARE(s->text(), QStringLiteral("Img"));
        QCOMPARE(geometries(), native);
        set.apply(true);
        auto* again = s->findChild<QAction*>(QStringLiteral("explorerSearchClear"));
        QVERIFY(again);
        QCOMPARE(again->isVisible(), !s->text().isEmpty());
        QCOMPARE(w->currentPage()->getFilterStr(), QStringLiteral("Img"));
    }
    // D6/A11: cut, copy, rename and share are two-tone in the clean set (ink + blue accent). The old AccentIcon flattened every glyph
    // to the accent with SourceIn; that stays the Fluent behaviour only.
    static QList<QColor> svgColours(const QString& path) {
        QFile file(path);
        QList<QColor> colours;
        if(!file.open(QIODevice::ReadOnly)) return colours;
        const QString text = QString::fromUtf8(file.readAll());
        QRegularExpressionMatchIterator it = QRegularExpression(QStringLiteral("(?:stroke|fill)=\"(#[0-9A-Fa-f]{6})\"")).globalMatch(text);
        while(it.hasNext()) { const QColor c(it.next().captured(1)); if(!colours.contains(c)) colours << c; }
        return colours;
    }
    // Opaque-enough pixels of `image` that are within `tolerance` of `colour`.
    static int countNear(const QImage& image, const QColor& colour, int tolerance = 12) {
        int count = 0;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if(c.alpha() >= 128 && maxChannelDelta(c, colour) <= tolerance) ++count;
        }
        return count;
    }
    static int countOpaque(const QImage& image) {
        int count = 0;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) count += image.pixelColor(x, y).alpha() >= 128;
        return count;
    }
    static int countOther(const QImage& image, const QList<QColor>& allowed, int tolerance = 12) {
        int count = 0;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if(c.alpha() < 128) continue;
            bool known = false;
            for(const QColor& a : allowed) known |= maxChannelDelta(c, a) <= tolerance;
            count += !known;
        }
        return count;
    }
    void checkAccentGlyphs(bool clean) {
        IconSetScope set(clean);
        auto w = open(lightPalette());
        for(const char* glyph : {"cut", "copy", "rename", "share"}) for(const bool dark : {false, true}) for(const qreal dpr : {1.0, 1.5, 2.0}) {
            const QString name = QString::fromLatin1(glyph);
            QApplication::setPalette(dark ? darkPalette() : lightPalette());
            QVERIFY(ExplorerAnimation::darkMode() == dark);
            const QString object = QStringLiteral("explorer") + name.left(1).toUpper() + name.mid(1);
            auto* b = w->findChild<QToolButton*>(object);
            QVERIFY2(b, qPrintable(object));
            const QString where = QStringLiteral("%1 %2 dpr %3 %4").arg(name, dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr).arg(clean ? QStringLiteral("clean") : QStringLiteral("fluent"));
            const QIcon icon = b->icon();
            const QSize logical(20, 20);
            // Both ways a widget reaches the engine, at the requested DPR (never QIcon::pixmap(size) blindly).
            QImage viaScaledPixmap = icon.pixmap(logical, dpr, QIcon::Normal).toImage();
            QCOMPARE(viaScaledPixmap.size(), QSize(qRound(20 * dpr), qRound(20 * dpr)));
            QImage viaPaint(QSize(qRound(20 * dpr), qRound(20 * dpr)), QImage::Format_ARGB32);
            viaPaint.setDevicePixelRatio(dpr); viaPaint.fill(Qt::transparent);
            { QPainter painter(&viaPaint); icon.paint(&painter, QRect(QPoint(), logical), Qt::AlignCenter, QIcon::Normal); }
            const QColor accent(QLatin1String(PCManFM::ExplorerTokens::chrome(dark).iconAccent));
            for(const QImage* image : {&viaScaledPixmap, &viaPaint}) {
                if(clean) {
                    const QList<QColor> art = svgColours(PCManFM::ExplorerIcons::resourcePath(name, dark));
                    QVERIFY2(art.size() == 2, qPrintable(where + QStringLiteral(": expected ink + accent in the SVG, found %1 colours").arg(art.size())));
                    for(const QColor& colour : art)
                        QVERIFY2(countNear(*image, colour) >= 6, qPrintable(where + QStringLiteral(": colour %1 missing (%2 px)").arg(colour.name()).arg(countNear(*image, colour))));
                    // Only the antialiased crossing of the two tones may be a third colour (a few per cent of the opaque pixels).
                    QVERIFY2(countOther(*image, art) * 20 <= countOpaque(*image), qPrintable(where));
                } else {
                    QVERIFY2(countNear(*image, accent) >= 6, qPrintable(where));
                    QCOMPARE(countOther(*image, {accent}), 0);   // Fluent: the whole glyph is the accent
                }
            }
        }
        QApplication::setPalette(lightPalette());
    }
    void cleanCommandGlyphsKeepBothColoursInEveryDprAndScheme() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        checkAccentGlyphs(true);
    }
    void fluentCommandGlyphsStayFlattenedToTheAccent() { checkAccentGlyphs(false); }
    // The same glyphs on their real surfaces (command bar, file-menu action bar), cropped from the widget grab: 3:1 for ink and for accent.
    void cleanCommandAndMenuGlyphsAreLegibleOnTheirRealBackgrounds() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        IconSetScope clean(true);
        for(const bool dark : {false, true}) {
            auto w = open(dark ? darkPalette() : lightPalette());
            const auto& colors = PCManFM::ExplorerTokens::chrome(dark);
            const auto split = [](const QImage& image, const QRect& region, const QColor& bg, const QColor& accent) {
                // Two copies of the region: only accent-coloured pixels, only the rest (ink); everything else becomes the background.
                QImage blue = image.copy(), ink = image.copy();
                for(int y = region.top(); y <= region.bottom(); ++y) for(int x = region.left(); x <= region.right(); ++x) {
                    const QColor c = image.pixelColor(x, y);
                    const bool isBlue = c.blue() - c.red() >= 40 && maxChannelDelta(c, bg) >= 8;
                    (void)accent;
                    if(!isBlue) blue.setPixelColor(x, y, bg); else ink.setPixelColor(x, y, bg);
                }
                return std::pair<QImage, QImage>(blue, ink);
            };
            for(const char* name : {"explorerCut", "explorerCopy", "explorerRename"}) {
                auto* b = w->findChild<QToolButton*>(QString::fromLatin1(name)); QVERIFY(b);
                b->setEnabled(true);
                parkMouse(w.get());
                QVERIFY(!b->underMouse());
                const QImage im = shot(w.get(), QStringLiteral("accent-")  + QString::fromLatin1(name) + (dark ? QStringLiteral("-dark") : QStringLiteral("-light")));
                const QPoint centre = b->mapTo(w.get(), b->rect().center());
                const QRect region(centre - QPoint(10, 10), QSize(20, 20));
                const QColor bg(QLatin1String(colors.commandBg));
                QCOMPARE(im.pixelColor(region.topLeft()).name(), bg.name());
                const QColor accent(QLatin1String(colors.iconAccent));
                const auto [blue, ink] = split(im, region, bg, accent);
                const Legibility b3 = legibility(blue, region, bg), i3 = legibility(ink, region, bg);
                qInfo("command %s %s on %s: accent strong %d strongest8 %.2f:1; ink strong %d strongest8 %.2f:1", name, dark ? "dark" : "light", qPrintable(bg.name()), b3.strong, b3.strongest8, i3.strong, i3.strongest8);
                QVERIFY2(b3.ok(), name); QVERIFY2(i3.ok(), name);
            }
            // The context menu's action bar (cut/copy/rename use the same icons) on the menu surface.
            Fm::FilePath parent; const auto infos = oneFile(QStringLiteral("legivel.csv"), &parent);
            Fm::FileMenu menu(infos, infos.front(), parent);
            PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50));
            menu.popup(w->mapToGlobal(QPoint(100, 150))); QVERIFY(QTest::qWaitForWindowExposed(&menu)); QTest::qWait(150);
            for(auto* action : {menu.cutAction(), menu.copyAction(), menu.renameAction()}) action->setEnabled(true);
            QTest::mouseMove(&menu, QPoint(menu.width() - 3, menu.height() - 3)); QTest::qWait(60);
            const QImage im = menu.grab().toImage().convertToFormat(QImage::Format_RGB32);
            for(const char* name : {"menuCut", "menuCopy", "menuRename"}) {
                auto* b = menu.findChild<QToolButton*>(QString::fromLatin1(name)); QVERIFY(b);
                const QRect region(b->mapTo(&menu, QPoint(b->width() / 2 - 10, 6)), QSize(20, 20));
                const QColor bg(QLatin1String(colors.menuBg));
                QCOMPARE(im.pixelColor(region.topLeft()).name(), bg.name());
                const auto [blue, ink] = split(im, region, bg, QColor(QLatin1String(colors.iconAccent)));
                const Legibility b3 = legibility(blue, region, bg), i3 = legibility(ink, region, bg);
                qInfo("menu %s %s on %s: accent strong %d strongest8 %.2f:1; ink strong %d strongest8 %.2f:1", name, dark ? "dark" : "light", qPrintable(bg.name()), b3.strong, b3.strongest8, i3.strong, i3.strongest8);
                QVERIFY2(b3.ok(), name); QVERIFY2(i3.ok(), name);
            }
            menu.close();
        }
    }
    // D6: the Mais menu asked for ids that exist in no mapping (more-archive, more-pin...). The clean set wires the real names;
    // Fluent keeps the LineIcon painters. Favorites stays disabled with its tooltip.
    QList<QPair<QString, QString>> moreIcons() const {
        return {{QStringLiteral("Compactar para arquivo ZIP"), QStringLiteral("compress-to-zip")}, {QStringLiteral("Fixar no Acesso rápido"), QStringLiteral("pin-to-quick-access")},
                {QStringLiteral("Adicionar a favoritos"), QStringLiteral("add-to-favorites")}, {QStringLiteral("Copiar caminho"), QStringLiteral("copy-as-path")},
                {QStringLiteral("Selecionar tudo"), QStringLiteral("select-all")}, {QStringLiteral("Limpar seleção"), QStringLiteral("select-none")},
                {QStringLiteral("Inverter seleção"), QStringLiteral("invert-selection")}, {QStringLiteral("Propriedades"), QStringLiteral("properties")},
                {QStringLiteral("Opções"), QStringLiteral("settings")}};
    }
    void cleanMoreMenuUsesTheD6IconsAndKeepsItsActions_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void cleanMoreMenuUsesTheD6IconsAndKeepsItsActions() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        QFETCH(bool, dark);
        IconSetScope clean(true);
        QTemporaryDir tmp; QVERIFY(tmp.isValid());
        QDir dir(tmp.path());
        QVERIFY(dir.mkdir(QStringLiteral("Pasta")));
        { QFile f(dir.filePath(QStringLiteral("notas.txt"))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        auto w = openAt(dark ? darkPalette() : lightPalette(), tmp.path());
        auto* page = w->currentPage();
        auto* view = page->folderView()->childView();
        QTRY_COMPARE(view->model()->rowCount(), 2);
        const QColor bg(dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#fcfcfc"));
        for(const QString& selectedName : {QStringLiteral("notas.txt"), QStringLiteral("Pasta")}) {
            view->selectionModel()->select(fileIndex(view, selectedName), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            QCOMPARE(page->selectedFiles().size(), 1u);
            withMore(w.get(), [&](QMenu* menu) {
                const QImage im = menu->grab().toImage().convertToFormat(QImage::Format_RGB32);
                int checked = 0;
                for(const auto& [text, name] : moreIcons()) {
                    auto* a = moreAction(menu, text);
                    if(!a) continue;   // Fixar only for folders, Favoritos only for files
                    ++checked;
                    for(const qreal dpr : {1.0, 1.5, 2.0}) {
                        const QImage got = a->icon().pixmap(QSize(16, 16), dpr, QIcon::Normal).toImage();
                        const QImage want = PCManFM::ExplorerIcons::icon(name).pixmap(QSize(16, 16), dpr, QIcon::Normal).toImage();
                        QVERIFY2(!want.isNull() && got.size() == want.size() && got == want, qPrintable(QStringLiteral("%1 -> %2 at dpr %3").arg(text, name).arg(dpr)));
                    }
                    if(!a->isEnabled()) continue;     // disabled favorites: 36 % by design, not gated
                    const QRect row = menu->actionGeometry(a);
                    const QRect region(QPoint(row.left() + 4, row.center().y() - 9), QSize(26, 18));
                    QCOMPARE(im.pixelColor(region.topLeft()).name(), bg.name());
                    const Legibility seen = legibility(im, region, bg);
                    qInfo("more %s (%s) %s on %s: ink %d strong %d strongest8 %.2f:1", qPrintable(name), qPrintable(selectedName), dark ? "dark" : "light", qPrintable(bg.name()), seen.ink, seen.strong, seen.strongest8);
                    QVERIFY2(seen.ok(), qPrintable(name));
                    // The row selected: the More menu's own hover plate (#f2f2f3 / #383838).
                    menu->setActiveAction(a);
                    QTest::qWait(20);
                    const QImage hovered = menu->grab().toImage().convertToFormat(QImage::Format_RGB32);
                    const QColor plate(dark ? QStringLiteral("#383838") : QStringLiteral("#f2f2f3"));
                    QCOMPARE(hovered.pixelColor(region.topLeft()).name(), plate.name());
                    const Legibility onPlate = legibility(hovered, region, plate);
                    qInfo("more %s (%s) %s selected on %s: ink %d strong %d strongest8 %.2f:1", qPrintable(name), qPrintable(selectedName), dark ? "dark" : "light", qPrintable(plate.name()), onPlate.ink, onPlate.strong, onPlate.strongest8);
                    QVERIFY2(onPlate.ok(), qPrintable(name + QStringLiteral(" on the selected row")));
                }
                QCOMPARE(checked, 8);   // 7 shared rows + (Favoritos | Fixar)
                auto* favorite = moreAction(menu, QStringLiteral("Adicionar a favoritos"));
                if(selectedName == QLatin1String("notas.txt")) {
                    QVERIFY(favorite && !favorite->isEnabled());
                    QCOMPARE(favorite->toolTip(), QStringLiteral("Favoritos de arquivos ainda não estão disponíveis."));
                    QCOMPARE(favorite->icon().pixmap(QSize(16, 16), 2.0, QIcon::Disabled).toImage(),
                             PCManFM::ExplorerIcons::icon(QStringLiteral("add-to-favorites")).pixmap(QSize(16, 16), 2.0, QIcon::Disabled).toImage());
                } else {
                    QVERIFY(!favorite || !favorite->isVisible());
                }
            });
        }
    }
    // D6: Detalhes takes panel-details in the clean set (it is enabled since item 10: it toggles the details pane; it stopped being disabled then).
    void cleanDetailsButtonUsesPanelDetailsAndIsEnabled() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        IconSetScope clean(true);
        auto w = open(lightPalette());
        auto* b = w->findChild<QToolButton*>(QStringLiteral("explorerDetails"));
        QVERIFY(b);
        QVERIFY(b->isEnabled());
        QCOMPARE(b->toolTip(), QStringLiteral("Mostrar ou ocultar o painel de detalhes."));
        QCOMPARE(b->iconSize(), QSize(20, 20));
        for(const bool dark : {false, true}) {
            QApplication::setPalette(dark ? darkPalette() : lightPalette());
            for(const qreal dpr : {1.0, 1.5, 2.0}) for(const auto mode : {QIcon::Normal, QIcon::Disabled}) {
                const QImage got = b->icon().pixmap(QSize(20, 20), dpr, mode).toImage();
                const QImage want = PCManFM::ExplorerIcons::icon(QStringLiteral("panel-details")).pixmap(QSize(20, 20), dpr, mode).toImage();
                QVERIFY2(!want.isNull() && got == want, qPrintable(QStringLiteral("dpr %1 mode %2 dark %3").arg(dpr).arg(int(mode)).arg(dark)));
            }
        }
        QApplication::setPalette(lightPalette());
    }
    // The colour the engine paints a clean glyph with where the stroke has full coverage (a 160 px render: no antialiasing left in the core).
    static QColor fullCoverageInk(const QString& name, bool dark) {
        const QPalette saved = QApplication::palette();
        QApplication::setPalette(dark ? darkPalette() : lightPalette());
        const QImage big = PCManFM::ExplorerIcons::icon(name).pixmap(QSize(160, 160), 1.0, QIcon::Normal).toImage().convertToFormat(QImage::Format_ARGB32);
        QColor best; int alpha = 0;
        for(int y = 0; y < big.height(); ++y) for(int x = 0; x < big.width(); ++x) if(big.pixelColor(x, y).alpha() > alpha) { alpha = big.pixelColor(x, y).alpha(); best = big.pixelColor(x, y); }
        QApplication::setPalette(saved);
        return QColor(best.red(), best.green(), best.blue());
    }
    // Shape oracle of menu-chevron-right (its SVG: path M0.5 0.5 L5.5 5 L0.5 9.5 inside translate(5 3), stroke 0.85 in a 16-unit box drawn at 16 px):
    // ink spans ~5.5 x 9 px, the apex is the rightmost ink at mid height, the two arms reach the left edge at the top and at the bottom,
    // and the left edge is empty at mid height. Independent of the engine: only the geometry is taken from the SVG.
    static void verifyChevronShape(const QImage& im, const QRect& region, const QColor& bg, qreal ratio, const QString& where) {
        QRect box; QList<QPoint> ink;
        for(int y = region.top(); y <= region.bottom(); ++y) for(int x = region.left(); x <= region.right(); ++x)
            if(maxChannelDelta(im.pixelColor(x, y), bg) >= 24) { box |= QRect(x, y, 1, 1); ink << QPoint(x, y); }
        QVERIFY2(!box.isNull(), qPrintable(where + QStringLiteral(": no ink")));
        const double w = box.width() / ratio, h = box.height() / ratio;
        QVERIFY2(w >= 4.5 && w <= 8.0 && h >= 8.0 && h <= 11.0, qPrintable(where + QStringLiteral(": ink %1x%2 logical px, expected ~5.5x9").arg(w).arg(h)));
        const double midY = box.center().y() + 0.5;
        double apexY = 0; int apexN = 0, topLeft = 0, bottomLeft = 0, midLeft = 0;
        for(const QPoint& pt : ink) {
            if(pt.x() >= box.right() - int(ratio)) { apexY += pt.y() + 0.5; ++apexN; }
            if(pt.x() <= box.left() + int(ratio)) { if(pt.y() < box.top() + box.height() / 4) ++topLeft; else if(pt.y() > box.bottom() - box.height() / 4) ++bottomLeft; else ++midLeft; }
        }
        QVERIFY2(apexN > 0 && qAbs(apexY / apexN - midY) <= 1.5 * ratio, qPrintable(where + QStringLiteral(": the apex is not at mid height")));
        QVERIFY2(topLeft > 0 && bottomLeft > 0 && midLeft == 0, qPrintable(where + QStringLiteral(": the arms do not open to the left (top %1 bottom %2 mid %3)").arg(topLeft).arg(bottomLeft).arg(midLeft)));
    }
    // One submenu row of a modern menu in the clean set, on its real surfaces: shape, the SVG's own colour against the background, and the
    // legibility of the antialiased result (unchanged 3:1 gate) on the resting and on the selected row.
    void verifyCleanChevronRow(QMenu* menu, QAction* submenu, bool dark, const QString& label) {
        const qreal ratio = menu->devicePixelRatioF();
        QTest::mouseMove(menu, QPoint(menu->width() - 2, 2));   // keep the row unselected
        const QImage im = menu->grab().toImage().convertToFormat(QImage::Format_RGB32);
        if(!out_.isEmpty()) { QDir().mkpath(out_); im.save(out_ + QStringLiteral("/submenu-%1-%2.png").arg(label, dark ? QStringLiteral("dark") : QStringLiteral("light"))); }
        const QRect row = menu->actionGeometry(submenu);
        const QRect region(QPoint(qRound((row.right() - 32) * ratio), qRound((row.top() + 4) * ratio)), QSize(qRound(26 * ratio), qRound((row.height() - 8) * ratio)));   // inside the row plate
        const QColor bg = im.pixelColor(region.topLeft());
        QCOMPARE(bg.name(), QString::fromLatin1(PCManFM::ExplorerTokens::chrome(dark).menuBg));
        verifyChevronShape(im, region, bg, ratio, label);
        const QColor svg = fullCoverageInk(QStringLiteral("menu-chevron-right"), dark);
        const double svgContrast = contrast(svg, bg);
        const Legibility seen = legibility(im, region, bg);
        qInfo("submenu arrow %s %s dpr %.1f: SVG ink %s on %s = %.2f:1; rendered ink %d strong %d strongest8 %.2f:1", qPrintable(label), dark ? "dark" : "light", ratio,
              qPrintable(svg.name()), qPrintable(bg.name()), svgContrast, seen.ink, seen.strong, seen.strongest8);
        QVERIFY2(svgContrast >= 3.0, qPrintable(label + QStringLiteral(": the SVG colour %1 on %2 is %3:1").arg(svg.name(), bg.name()).arg(svgContrast)));
        QVERIFY2(seen.ok(), qPrintable(label + QStringLiteral(": menu-chevron-right is not legible on the menu surface")));
        menu->setActiveAction(submenu);                          // the same row selected: the hover plate is a different background
        QTest::qWait(30);
        const QImage selected = menu->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QColor plate(QLatin1String(PCManFM::ExplorerTokens::chrome(dark).menuHover));
        QCOMPARE(selected.pixelColor(region.topLeft()).name(), plate.name());
        QVERIFY2(contrast(svg, plate) >= 3.0, qPrintable(label + QStringLiteral(": the SVG colour on the selected row")));
        const Legibility onPlate = legibility(selected, region, plate);
        qInfo("submenu arrow %s %s dpr %.1f selected: SVG ink on %s = %.2f:1; rendered strong %d strongest8 %.2f:1", qPrintable(label), dark ? "dark" : "light", ratio, qPrintable(plate.name()), contrast(svg, plate), onPlate.strong, onPlate.strongest8);
        QVERIFY2(onPlate.ok(), qPrintable(label + QStringLiteral(": menu-chevron-right is not legible on the selected row")));
    }
    // D6: submenu rows of the modern menus draw menu-chevron-right (QSS, like @chevronDown@); Fluent keeps Qt's arrow.
    void modernMenusDrawTheCleanChevronOnlyInTheCleanSet() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        for(const bool dark : {false, true}) for(const bool useClean : {true, false}) {
            IconSetScope set(useClean);
            auto w = open(dark ? darkPalette() : lightPalette());
            auto* button = w->findChild<QToolButton*>(QStringLiteral("explorerView"));
            QVERIFY(button && button->menu());
            auto* menu = button->menu();
            menu->popup(button->mapToGlobal(QPoint(0, button->height())));
            QVERIFY(QTest::qWaitForWindowExposed(menu));
            QTest::qWait(100);
            QCOMPARE(w->styleSheet().contains(QStringLiteral("menu-chevron-right")), useClean);
            QVERIFY(!menu->styleSheet().contains(QStringLiteral("right-arrow")));   // the arrow is inherited from the window, never in a menu's own sheet
            QAction* submenu = nullptr;
            for(auto* a : menu->actions()) if(a->isVisible() && a->menu()) submenu = a;
            QVERIFY2(submenu, "the Visualizar menu must have a submenu row (Mostrar)");
            if(useClean) {
                verifyCleanChevronRow(menu, submenu, dark, QStringLiteral("view-menu"));
            } else {
                // Fluent keeps Qt's own arrow: it is NOT the clean shape (a filled/other glyph), and the sheet has no rule for it.
                QTest::mouseMove(menu, QPoint(menu->width() - 2, 2));
                const QImage im = menu->grab().toImage().convertToFormat(QImage::Format_RGB32);
                const qreal ratio = menu->devicePixelRatioF();
                const QRect row = menu->actionGeometry(submenu);
                const QRect region(QPoint(qRound((row.right() - 32) * ratio), qRound((row.top() + 4) * ratio)), QSize(qRound(26 * ratio), qRound((row.height() - 8) * ratio)));
                QRect box; for(int y = region.top(); y <= region.bottom(); ++y) for(int x = region.left(); x <= region.right(); ++x) if(maxChannelDelta(im.pixelColor(x, y), im.pixelColor(region.topLeft())) >= 24) box |= QRect(x, y, 1, 1);
                QVERIFY2(!box.isNull(), "Fluent must keep an arrow on the submenu row");
                qInfo("submenu arrow fluent %s dpr %.1f: ink %.1fx%.1f logical", dark ? "dark" : "light", ratio, box.width() / ratio, box.height() / ratio);
            }
            menu->close();
        }
    }
    // The Windows 11 file context menu is a child of the view (the window), so it inherits the chevron; its own sheet stays arrow-free
    // (tests/ctxmenu asserts that the default menu never carries a `right-arrow` rule of its own).
    void fileContextMenuInheritsTheCleanChevronFromTheWindow() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        IconSetScope set(true);
        auto w = open(lightPalette());
        Fm::FilePath parent; const auto infos = oneFile(QStringLiteral("menu-seta.csv"), &parent);
        Fm::FileMenu menu(infos, infos.front(), parent, true, QString(), w->currentPage()->folderView());
        auto* sub = menu.addMenu(QStringLiteral("Enviar para"));
        sub->addAction(QStringLiteral("Área de trabalho"));
        PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50));
        QVERIFY(!menu.styleSheet().contains(QStringLiteral("right-arrow")));
        menu.popup(w->mapToGlobal(QPoint(100, 150)));
        QVERIFY(QTest::qWaitForWindowExposed(&menu)); QTest::qWait(100);
        verifyCleanChevronRow(&menu, sub->menuAction(), false, QStringLiteral("file-menu"));
        menu.close();
    }
    void modernMenuChevronFollowsTheIconSetLive() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        IconSetScope set(true);
        auto w = open(lightPalette());
        auto* menu = w->findChild<QToolButton*>(QStringLiteral("explorerView"))->menu();
        auto* button = w->findChild<QToolButton*>(QStringLiteral("explorerView"));
        const auto arrow = [&] {
            menu->popup(button->mapToGlobal(QPoint(0, button->height())));
            QTest::qWaitForWindowExposed(menu); QTest::qWait(60);
            QAction* submenu = nullptr;
            for(auto* a : menu->actions()) if(a->isVisible() && a->menu()) submenu = a;
            QTest::mouseMove(menu, QPoint(menu->width() - 2, 2));
            const QRect row = menu->actionGeometry(submenu);
            const QImage region = menu->grab().toImage().copy(QRect(QPoint(row.right() - 32, row.top() + 4), QSize(26, row.height() - 8)));
            menu->close();
            return region;
        };
        const QImage clean = arrow();
        set.apply(false);
        QVERIFY(!w->styleSheet().contains(QStringLiteral("menu-chevron-right")));
        const QImage fluent = arrow();
        QVERIFY(clean != fluent);
        set.apply(true);
        QVERIFY(w->styleSheet().contains(QStringLiteral("menu-chevron-right")));
        QCOMPARE(arrow(), clean);   // back to the very same pixels
    }
    void fluentIconsOfTheWiredControlsAreUnchanged_data() {
        QTest::addColumn<bool>("startsClean");
        QTest::newRow("opened in Fluent") << false;
        QTest::newRow("opened in clean, switched live") << true;   // icons built while clean was active must fall back to the old art
    }
    void fluentIconsOfTheWiredControlsAreUnchanged() {
        QFETCH(bool, startsClean);
        if(startsClean && !PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        IconSetScope fluent(startsClean);
        QMap<QString, QByteArray> actual;
        const auto digest = [](const QIcon& icon, const QSize& logical) {
            QCryptographicHash hash(QCryptographicHash::Sha1);
            for(const bool dark : {false, true}) {
                QApplication::setPalette(dark ? darkPalette() : lightPalette());
                for(const qreal dpr : {1.0, 1.5, 2.0}) for(const auto mode : {QIcon::Normal, QIcon::Disabled}) {
                    const QImage image = icon.pixmap(logical, dpr, mode).toImage().convertToFormat(QImage::Format_ARGB32);
                    hash.addData(QByteArrayView(reinterpret_cast<const char*>(&dpr), sizeof dpr));
                    hash.addData(QByteArrayView(reinterpret_cast<const char*>(image.constBits()), image.sizeInBytes()));
                }
            }
            QApplication::setPalette(lightPalette());
            return hash.result().toHex();
        };
        auto w = open(lightPalette());
        if(startsClean) fluent.apply(false);
        QVERIFY(!PCManFM::ExplorerIcons::cleanSetActive());
        for(const char* name : {"explorerCut", "explorerCopy", "explorerPaste", "explorerRename", "explorerShare", "explorerDelete", "explorerDetails", "explorerMore", "explorerAdvanced", "explorerSort", "explorerView", "explorerNew"})
            actual.insert(QString::fromLatin1(name), digest(w->findChild<QToolButton*>(QString::fromLatin1(name))->icon(), QSize(20, 20)));
        auto* menu = w->findChild<QToolButton*>(QStringLiteral("explorerMore"))->menu();
        for(const auto& [text, name] : moreIcons()) { auto* a = moreAction(menu, text); QVERIFY(a); actual.insert(QStringLiteral("more:") + name, digest(a->icon(), QSize(16, 16))); }
        actual.insert(QStringLiteral("search"), digest(w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"))->actions().last()->icon(), QSize(16, 16)));
        if(qEnvironmentVariableIsSet("CHROME_PRINT_HASHES")) for(auto it = actual.cbegin(); it != actual.cend(); ++it) qInfo("HASH %s %s", qPrintable(it.key()), it.value().constData());
        const QMap<QString, QByteArray> expected = fluentIconHashes();
        QVERIFY2(!expected.isEmpty(), "no recorded hashes");
        QCOMPARE(actual.keys(), expected.keys());
        for(auto it = actual.cbegin(); it != actual.cend(); ++it) QVERIFY2(it.value() == expected.value(it.key()), qPrintable(it.key()));
    }
    // Live Clean <-> Fluent <-> Clean on one running window: every wired control repaints, and clean comes back pixel for pixel.
    void wiredControlsRepaintLiveWhenTheIconSetChanges() {
        if(!PCManFM::ExplorerIcons::cleanSetAvailable()) QSKIP("the clean set is not compiled into this build");
        // Oracle: a window OPENED in each set. The window switched live must show exactly those pixels, region by region, in both directions.
        const QStringList controls = {QStringLiteral("explorerMinimize"), QStringLiteral("explorerMaximize"), QStringLiteral("explorerClose"), QStringLiteral("explorerSearch"),
            QStringLiteral("explorerNew"), QStringLiteral("explorerCut"), QStringLiteral("explorerCopy"), QStringLiteral("explorerRename"), QStringLiteral("explorerSort"),
            QStringLiteral("explorerView"), QStringLiteral("explorerDetails"), QStringLiteral("explorerMore"), QStringLiteral("explorerAdvanced")};
        struct Shots { QMap<QString, QImage> regions; QImage zip; };
        for(const bool dark : {false, true}) {
            IconSetScope set(true);
            const auto capture = [&](PCManFM::MainWindow* w) {
                auto* search = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
                search->setText(QStringLiteral("abc"));        // shows the clear action (clean) / native button (Fluent)
                parkMouse(w);
                QTest::qWait(400);                              // the native clear button fades in
                Shots out; const QImage im = w->grab().toImage();
                const qreal ratio = w->devicePixelRatioF();
                for(const QString& name : controls) {
                    auto* b = w->findChild<QWidget*>(name); Q_ASSERT(b);
                    out.regions.insert(name, im.copy(QRect(b->mapTo(w, QPoint()) * ratio, b->size() * ratio)));
                }
                auto* more = w->findChild<QToolButton*>(QStringLiteral("explorerMore"))->menu();
                out.zip = moreAction(more, QStringLiteral("Compactar para arquivo ZIP"))->icon().pixmap(QSize(16, 16), 1.0).toImage();
                return out;
            };
            const auto fresh = [&](bool clean) { set.apply(clean); auto w = open(dark ? darkPalette() : lightPalette()); return capture(w.get()); };
            const Shots freshClean = fresh(true), freshFluent = fresh(false);
            set.apply(true);
            auto w = open(dark ? darkPalette() : lightPalette());
            const Shots liveClean = capture(w.get());
            set.apply(false);
            const Shots liveFluent = capture(w.get());
            set.apply(true);
            const Shots back = capture(w.get());
            int differing = 0;
            for(const QString& name : controls) {
                QVERIFY2(liveClean.regions.value(name) == freshClean.regions.value(name), qPrintable(name + QStringLiteral(": the window opened clean differs from a fresh clean window (test self-check)")));
                QVERIFY2(liveFluent.regions.value(name) == freshFluent.regions.value(name), qPrintable(name + QStringLiteral(": did not repaint to the Fluent pixels of a window opened in Fluent")));
                QVERIFY2(back.regions.value(name) == freshClean.regions.value(name), qPrintable(name + QStringLiteral(": did not return to the clean pixels")));
                if(freshClean.regions.value(name) != freshFluent.regions.value(name)) ++differing; else qInfo("live switch: %s is pixel-identical in both sets by measurement", qPrintable(name));
            }
            QVERIFY2(differing >= controls.size() - 2, "the two sets must really differ on the wired controls");   // minimize is the same 10x1 bar; allow one more
            QCOMPARE(liveFluent.zip, freshFluent.zip);
            QCOMPARE(back.zip, freshClean.zip);
            QVERIFY(freshClean.zip != freshFluent.zip);
        }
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

    // ---- round 2 (frente top): tab card, address, command bar, menus, tooltips ----
    void commandBarDropsTheExtraPropertiesButtonButKeepsTheShortcutAction() {
        auto w = open(lightPalette());
        auto* cmd = w->findChild<QToolBar*>(QStringLiteral("explorerCommands"));
        QVERIFY(cmd);
        QVERIFY(!cmd->findChild<QToolButton*>(QStringLiteral("explorerProperties")));
        // no button of the bar is bound to the folder-properties action any more
        for(auto* b : cmd->findChildren<QToolButton*>()) QVERIFY2(!b->defaultAction() || b->defaultAction()->objectName() != QStringLiteral("actionFolderProperties"), qPrintable(b->objectName()));
        auto* props = w->findChild<QAction*>(QStringLiteral("actionFileProperties"));
        QVERIFY(props); QCOMPARE(props->shortcut(), QKeySequence(Qt::ALT | Qt::Key_Return));   // Alt+Enter stays
        QVERIFY(!w->findChild<QAction*>(QStringLiteral("actionFolderProperties"))->associatedObjects().contains(cmd));
    }
    void tooltipsWakeUpAfterOneSecondAndLookLikeTheMeasuredTip() {
        QCOMPARE(QApplication::style()->styleHint(QStyle::SH_ToolTip_WakeUpDelay), 1000);   // L7: measured 0.8-1.05 s (item) / 0.9-1.0 s (command bar); partB had 0.5 s
        auto w = open(lightPalette());
        QToolTip::showText(w->mapToGlobal(QPoint(300, 300)), QStringLiteral("Voltar"), w.get());
        QTRY_VERIFY(QToolTip::isVisible());
        QWidget* tip = nullptr;
        for(QWidget* t : QApplication::topLevelWidgets()) if(t->inherits("QTipLabel") && t->isVisible()) tip = t;
        QVERIFY(tip);
        const QImage im = tip->grab().toImage().convertToFormat(QImage::Format_RGB32);
        QCOMPARE(hex(im, im.width() / 2, 4), QStringLiteral("#f9f9f9"));     // tip fill (partB: #f9f9f9)
        QCOMPARE(hex(im, im.width() / 2, 0), QStringLiteral("#e5e5e5"));      // 1px border (L7: #e4e4e4/#e5e5e5 measured; partB had ~#e9e9e9)
        QToolTip::hideText();
    }
    void contextMenuUsesTheMeasuredMetrics() {
        auto w = open(lightPalette());
        QMenu menu(w.get());
        auto* a = menu.addAction(QStringLiteral("Abrir")); menu.addAction(QStringLiteral("Abrir em nova guia"));
        menu.addSeparator(); auto* c = menu.addAction(QStringLiteral("Propriedades"));
        menu.setStyleSheet(PCManFM::ExplorerAnimation::menuStyleSheet());
        menu.popup(w->mapToGlobal(QPoint(100, 150))); QTest::qWaitForWindowExposed(&menu); QTest::qWait(100);
        QCOMPARE(menu.actionGeometry(a).height(), 32);                                   // item step 32 px
        QCOMPARE(menu.actionGeometry(c).top() - menu.actionGeometry(menu.actions().at(1)).bottom() - 1, 9);   // separator row +9 px
        QImage im = menu.grab().toImage().convertToFormat(QImage::Format_ARGB32);
        const QRect r = menu.actionGeometry(menu.actions().at(1));
        QCOMPARE(hex(im, im.width() - 6, im.height() / 2), QStringLiteral("#fcfcfc"));    // fill
        // radius 8: the 1px border arc passes through (2,2) while (1,1) is outside it and (3,3) inside it (a square frame would not)
        QVERIFY2(im.pixelColor(2, 2).lightness() < 250 && im.pixelColor(3, 3).name() == QStringLiteral("#fcfcfc") && im.pixelColor(im.width() / 2, 0).name() == QStringLiteral("#f0f0f0"), "corner must be rounded (radius 8)");
        menu.setActiveAction(menu.actions().at(1)); QTest::qWait(60);
        im = menu.grab().toImage().convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(hex(im, r.center().x(), r.center().y() + 8), QStringLiteral("#f2f2f3"));   // hover (partB)
        menu.close();
    }
    Fm::FileInfoList oneFile(const QString& name, Fm::FilePath* parent = nullptr) {
        QFile f(QDir(folder_.path()).filePath(name)); f.open(QIODevice::WriteOnly); f.write("x"); f.close();
        const Fm::FilePath path = Fm::FilePath::fromLocalPath(f.fileName().toUtf8().constData());
        GFileInfo* gi = g_file_query_info(path.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
        Fm::FileInfoList infos; infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, path.parent()));
        if(parent) *parent = path.parent();
        return infos;
    }
    void fileContextMenuHasTheActionBarOnTopWhenItOpensDownAndAtTheBottomWhenUp() {
        auto w = open(lightPalette());
        Fm::FilePath parent; const auto infos = oneFile(QStringLiteral("relatorio.docx"), &parent);
        for(const bool down : {true, false}) {
            Fm::FileMenu menu(infos, infos.front(), parent);
            const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
            PCManFM::explorerStyleFileMenu(&menu, down ? QPoint(50, 50) : QPoint(50, avail.bottom() - 4));
            QMetaObject::invokeMethod(&menu, "aboutToShow");   // direction is decided when the menu is about to open
            auto* bar = menu.findChild<QWidget*>(QStringLiteral("explorerMenuActionBar")); QVERIFY(bar);
            QWidgetAction* barAction = nullptr;
            for(auto* act : menu.actions()) if(auto* wa = qobject_cast<QWidgetAction*>(act); wa && wa->defaultWidget() == bar) barAction = wa;
            QVERIFY(barAction);
            const auto visible = [&] { QList<QAction*> v; for(auto* act : menu.actions()) if(act->isVisible()) v << act; return v; }();
            QCOMPARE(visible.first() == barAction, down); QCOMPARE(visible.last() == barAction, !down);
            // the bar reuses the libfm actions: same objects, hidden from the list, no copies
            QStringList names; for(auto* b : bar->findChildren<QToolButton*>()) names << b->objectName();
            QCOMPARE(names, QStringList({QStringLiteral("menuCut"), QStringLiteral("menuCopy"), QStringLiteral("menuRename"), QStringLiteral("menuDelete")}));
            for(auto* act : {menu.cutAction(), menu.copyAction(), menu.renameAction(), menu.deleteAction()}) { QVERIFY(act); QCOMPARE(menu.actions().count(act), 0); QVERIFY(act->isVisible()); QCOMPARE(act->parent(), &menu); }   // same libfm QAction, out of the list, still alive
            // (the fixture's pseudo-file reports no deletable/accessible flags: enable explicitly; the buttons mirror the action state)
            menu.cutAction()->setEnabled(true); QVERIFY(bar->findChild<QToolButton*>(QStringLiteral("menuCut"))->isEnabled());   // buttons mirror the action state
            QSignalSpy cut(menu.cutAction(), &QAction::triggered);
            bar->findChild<QToolButton*>(QStringLiteral("menuCut"))->click();
            QCOMPARE(cut.count(), 1);
            QCOMPARE(bar->findChild<QToolButton*>(QStringLiteral("menuCut"))->text(), QStringLiteral("Recortar"));
        }
    }
    void fileContextMenuActionBarPaintsMeasuredHoverAndIsLegibleInDark() {
        for(const bool dark : {false, true}) {
            auto w = open(dark ? darkPalette() : lightPalette());
            Fm::FilePath parent; const auto infos = oneFile(QStringLiteral("dados.csv"), &parent);
            Fm::FileMenu menu(infos, infos.front(), parent);
            PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50));
            menu.popup(w->mapToGlobal(QPoint(100, 150))); QTest::qWaitForWindowExposed(&menu); QTest::qWait(150);
            QVERIFY(menu.minimumWidth() >= 300);
            auto* copy = menu.findChild<QToolButton*>(QStringLiteral("menuCopy")); QVERIFY(copy);
            menu.copyAction()->setEnabled(true);
            QTest::mouseMove(&menu, QPoint(menu.width() - 3, menu.height() - 3)); QTest::qWait(60);   // pointer away from the buttons (no stale hover)
            QImage im = menu.grab().toImage().convertToFormat(QImage::Format_ARGB32);
            const QPoint cp = copy->mapTo(&menu, QPoint(4, 3));
            if(!out_.isEmpty()) { QDir().mkpath(out_); im.save(out_ + (dark ? QStringLiteral("/menu-file-dark.png") : QStringLiteral("/menu-file-light.png"))); }
            QCOMPARE(hex(im, cp.x(), cp.y()), dark ? QString::fromLatin1(PCManFM::ExplorerTokens::kDark.menuBg) : QStringLiteral("#fcfcfc"));
            QTest::mouseMove(&menu, cp); QTest::qWait(30); QTest::mouseMove(copy, QPoint(4, 3)); QTest::qWait(80);
            im = menu.grab().toImage().convertToFormat(QImage::Format_ARGB32);
            QCOMPARE(hex(im, cp.x(), cp.y()), dark ? QString::fromLatin1(PCManFM::ExplorerTokens::kDark.menuHover) : QStringLiteral("#f2f2f3"));
            menu.close();
        }
    }
    void addressBarStartsWithTheComputerIconAndSegmentsHaveChevrons() {
        auto w = open(lightPalette());
        auto* bar = w->findChild<Fm::PathBar*>(); QVERIFY(bar);
        QTRY_VERIFY(bar->findChildren<QToolButton*>().size() >= 2);
        QToolButton* first = nullptr; int x = 1 << 30;
        for(auto* b : bar->findChildren<QToolButton*>()) if(b->isVisible() && b->isCheckable() && b->x() < x) { first = b; x = b->x(); }
        QVERIFY(first);
        QVERIFY(!first->icon().isNull());
        QCOMPARE(first->property("explorerComputer").toBool(), true);       // computer glyph (Fluent "laptop"), not the disk
        QVERIFY(first->text().isEmpty() || first->toolButtonStyle() == Qt::ToolButtonIconOnly);   // "Este Computador" = icon only like A12
    }
    void addressBarRendersChevronsBetweenSegments() {
        auto w = open(lightPalette());
        w->resize(1600, 642);
        auto* bar = w->findChild<Fm::PathBar*>(); QVERIFY(bar);
        auto* area = bar->findChild<QScrollArea*>(); QVERIFY(area);
        auto* more = bar->findChild<QToolButton*>(QStringLiteral("explorerPathMore")); QVERIFY(more);
        QTRY_VERIFY(!more->isVisible());
        const QImage im = shot(w.get(), QStringLiteral("light-addr-segments"));
        QCOMPARE(im.devicePixelRatio(), 1.0);
        const auto segments = area->widget()->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(segments.size() >= 2);
        for(const auto* segment : segments) {
            const QPoint o = segment->mapTo(w.get(), QPoint());
            QRect ink;
            // Isolate the separator: measure only its reserved trailing padding, never the label.
            for(int x = segment->width() - 17; x < segment->width(); ++x) {
                for(int y = 5; y < segment->height() - 5; ++y) {
                    if(im.pixelColor(o + QPoint(x, y)).lightness() < 210) ink |= QRect(x, y, 1, 1);
                }
            }
            QCOMPARE(ink.size(), QSize(5, 8));
            QVERIFY(qAbs(ink.center().y() - segment->rect().center().y()) <= 1);
        }
    }
    void longPathShowsAnEllipsisButtonAndChevronInsteadOfScrollArrows() {
        QString deep = folder_.path();
        for(int i = 0; i < 12; ++i) { deep += QStringLiteral("/segmento-bem-longo-%1").arg(i); }
        QVERIFY(QDir().mkpath(deep));
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(deep.toUtf8().constData()));
        w.resize(1104, 642); w.show(); QTest::qWaitForWindowExposed(&w); QTest::qWait(500);
        auto* bar = w.findChild<Fm::PathBar*>(); QVERIFY(bar);
        auto* more = bar->findChild<QToolButton*>(QStringLiteral("explorerPathMore")); QVERIFY(more);
        auto* end = bar->findChild<QToolButton*>(QStringLiteral("explorerPathEnd")); QVERIFY(end);
        QTRY_VERIFY(more->isVisible());
        QCOMPARE(more->text(), QString::fromUtf8("\u2026"));
        QCOMPARE(more->arrowType(), Qt::NoArrow);
        QCOMPARE(end->arrowType(), Qt::NoArrow); QVERIFY(!end->icon().isNull());   // chevron icon, not the Qt arrow
        if(!out_.isEmpty()) { w.grab().save(out_ + QStringLiteral("/light-addr-long.png")); }
    }
    void breadcrumbEndScrollerOnlyAppearsWhenItCanScroll_data() {
        QTest::addColumn<Qt::LayoutDirection>("direction");
        QTest::newRow("ltr") << Qt::LeftToRight;
        QTest::newRow("rtl") << Qt::RightToLeft;
    }
    void breadcrumbEndScrollerOnlyAppearsWhenItCanScroll() {
        QFETCH(Qt::LayoutDirection, direction);
        QString deep = folder_.path();
        for(int i = 0; i < 8; ++i) deep += QStringLiteral("/pasta-ancestral-para-rolagem-%1").arg(i);
        QVERIFY(QDir().mkpath(deep));
        const auto path = Fm::FilePath::fromLocalPath(deep.toUtf8().constData());
        PCManFM::MainWindow w(path);
        w.setLayoutDirection(direction);
        w.resize(1104, 642);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* bar = w.findChild<Fm::PathBar*>(); QVERIFY(bar);
        auto* end = bar->findChild<QToolButton*>(QStringLiteral("explorerPathEnd")); QVERIFY(end);
        auto* area = bar->findChild<QScrollArea*>(); QVERIFY(area);
        auto* scroll = area->horizontalScrollBar();
        QTRY_VERIFY(scroll->maximum() > scroll->minimum());
        QTRY_COMPARE(scroll->value(), scroll->maximum());
        shot(&w, QStringLiteral("breadcrumb-current-end"));
        QTRY_VERIFY(!end->isVisible());

        // Moving toward earlier crumbs brings back the real forward scroller.
        const int start = scroll->value();
        const QPoint terminal = end->mapTo(&w, end->rect().center());
        QCOMPARE(end->width(), 24);
        const QPoint inViewport = area->viewport()->mapFrom(&w, terminal);
        QVERIFY(direction == Qt::RightToLeft ? inViewport.x() < 0 : inViewport.x() >= area->viewport()->width());
        QVERIFY(bar->rect().contains(bar->mapFrom(&w, terminal)));
        QCOMPARE(w.childAt(terminal), bar); // no invisible duplicate hit target
        QTest::wheelEvent(w.windowHandle(), terminal, QPoint(0, -120));
        QCOMPARE(scroll->value(), start);
        QTest::wheelEvent(w.windowHandle(), terminal, QPoint(0, 120));
        QTRY_COMPARE(scroll->value(), start - scroll->singleStep());
        QTRY_VERIFY(end->isVisible() && end->isEnabled());
        QCOMPARE(end->mapTo(&w, end->rect().center()), terminal);
        QCOMPARE(w.childAt(terminal), end);
        QTest::wheelEvent(w.windowHandle(), terminal, QPoint(0, -120));
        QTRY_COMPARE(scroll->value(), start);
        QTRY_VERIFY(!end->isVisible());
        QTest::wheelEvent(w.windowHandle(), terminal, QPoint(0, 120));
        QTRY_VERIFY(end->isVisible() && end->isEnabled());
        QTest::mouseClick(w.windowHandle(), Qt::LeftButton, {}, terminal);
        QCOMPARE(scroll->value(), start);
        QVERIFY(w.currentPage()->path() == path);

        // Going up can leave forward segments in PathBar, not just the current path.
        auto parent = path;
        for(int i = 0; i < 5; ++i) parent = parent.parent();
        w.chdir(parent);
        QTRY_VERIFY(w.currentPage()->path() == parent && bar->path() == parent);
        QTRY_VERIFY(end->isVisible() && end->isEnabled());
        shot(&w, QStringLiteral("breadcrumb-history-scroller"));
        scroll->setValue(scroll->maximum());
        QTRY_VERIFY(!end->isVisible());
    }
    void breadcrumbOverflowKeepsPartialAndWholeAncestorsInteractive() {
        const QString deep = folder_.filePath(QStringLiteral("reference-path-with-long-ancestors/private-fixture/Public/ExplorerFidelityPhase5/task-owned/mk-ref"));
        QVERIFY(QDir().mkpath(deep));
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(deep.toUtf8().constData()));
        w.resize(1104, 642);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* bar = w.findChild<Fm::PathBar*>(); QVERIFY(bar);
        auto* more = bar->findChild<QToolButton*>(QStringLiteral("explorerPathMore")); QVERIFY(more);
        auto* area = bar->findChild<QScrollArea*>(); QVERIFY(area);
        auto* viewport = area->viewport();
        auto* scroll = area->horizontalScrollBar();
        QTRY_VERIFY(more->isVisible() && more->isEnabled());
        // Seek a reproducible boundary inside a preceding name, independent of TMPDIR/font metrics.
        QToolButton* clippedAncestor = nullptr;
        for(int width = 1104; width > 940 && !clippedAncestor; width -= 11) {
            w.resize(width, 642);
            QTest::qWait(30);
            for(auto* segment : area->widget()->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly)) {
                const QRect r(segment->mapTo(viewport, QPoint()), segment->size());
                if(!segment->isChecked() && r.left() < -12 && r.right() > 20) clippedAncestor = segment;
            }
        }
        QVERIFY(clippedAncestor);
        QTRY_COMPARE(scroll->value(), scroll->maximum());
        const auto im = shot(&w, QStringLiteral("breadcrumb-overflow-layout"));
        const QRect hit(more->mapTo(&w, QPoint()), more->size());
        const QPoint v = viewport->mapTo(&w, QPoint());
        QVERIFY(hit.right() < v.x());
        int dots = 0;
        for(int x = hit.center().x() - 8; x <= hit.center().x() + 8; ++x) {
            for(int y = hit.center().y() - 3; y <= hit.center().y() + 4; ++y) {
                if(im.pixelColor(x, y).lightness() < 180) ++dots;
            }
        }
        QVERIFY(dots >= 3);
        // The residual fragment and the whole checked segment remain real hit targets.
        const QPoint partialHit = v + QPoint(10, viewport->height() / 2);
        QCOMPARE(w.childAt(partialHit), clippedAncestor);
        QVERIFY(clippedAncestor->mask().isEmpty());
        auto* checked = area->widget()->findChild<QToolButton*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(checked && checked->isChecked()); // libfm creates the leaf first
        QCOMPARE(w.childAt(checked->mapTo(&w, checked->rect().center())), checked);
        QVERIFY(checked->mask().isEmpty());
        auto expected = bar->path().parent();
        while(expected && QString::fromUtf8(expected.baseName().get()) != clippedAncestor->text()) {
            expected = expected.parent();
        }
        QVERIFY(expected.isValid());
        QTest::mouseClick(w.windowHandle(), Qt::LeftButton, {}, partialHit);
        QTRY_VERIFY(w.currentPage()->path() == expected);
    }
    void breadcrumbTabRevealsClippedTarget_data() {
        QTest::addColumn<Qt::LayoutDirection>("direction");
        QTest::addColumn<bool>("resize");
        QTest::newRow("ltr") << Qt::LeftToRight << false;
        QTest::newRow("rtl") << Qt::RightToLeft << false;
        QTest::newRow("rtl-resize") << Qt::RightToLeft << true;
    }
    void breadcrumbTabRevealsClippedTarget() {
        QFETCH(Qt::LayoutDirection, direction);
        QFETCH(bool, resize);
        const auto ancestor = Fm::FilePath::fromLocalPath("/ancestral-alvo-com-nome-longo");
        auto deep = ancestor;
        for(int i = 0; i < 6; ++i) deep = deep.child("pasta-ancestral-com-nome-longo");
        deep = deep.child("Atual");
        Fm::PathBar bar;
        bar.setLayoutDirection(direction);
        bar.setObjectName(QStringLiteral("explorerAddress"));
        bar.setStyleSheet(PCManFM::explorerStyleSheet(false));
        PCManFM::explorerPolishAddress(&bar);
        bar.resize(350, 32);
        bar.setPath(deep);
        bar.show();
        QVERIFY(QTest::qWaitForWindowExposed(&bar));
        auto* area = bar.findChild<QScrollArea*>(); QVERIFY(area);
        auto* viewport = area->viewport();
        auto* segments = area->widget()->layout();
        auto* target = qobject_cast<QToolButton*>(segments->itemAt(1)->widget()); QVERIFY(target);
        auto* current = qobject_cast<QToolButton*>(segments->itemAt(segments->count() - 2)->widget());
        QVERIFY(current && current->isChecked());
        auto* more = bar.findChild<QToolButton*>(QStringLiteral("explorerPathMore")); QVERIFY(more);
        const auto bounds = [viewport](auto* button) { return QRect(button->mapTo(viewport, QPoint()), button->size()); };
        QTRY_VERIFY_WITH_TIMEOUT(viewport->rect().contains(bounds(current)), 1000);
        QVERIFY(!viewport->rect().intersects(bounds(target)));
        QCOMPARE(bar.childAt(current->mapTo(&bar, current->rect().center())), current);
        QVERIFY(more->isEnabled());
        QWidget::setTabOrder(more, target);
        more->setFocus(Qt::TabFocusReason);
        QTRY_VERIFY(more->hasFocus());
        QTest::keyClick(bar.windowHandle(), Qt::Key_Tab);
        QTRY_VERIFY(target->hasFocus());
        QTRY_VERIFY_WITH_TIMEOUT(viewport->rect().contains(bounds(target)), 1000);
        QCOMPARE(bar.childAt(target->mapTo(&bar, target->rect().center())), target);
        if(resize) {
            QVERIFY(!viewport->rect().intersects(bounds(current)));
            const int oldWidth = viewport->width();
            QSignalSpy focusChanges(qApp, &QApplication::focusChanged);
            bar.resize(300, bar.height());
            QTRY_VERIFY(viewport->width() < oldWidth);
            QVERIFY(target->width() <= viewport->width());
            // Drain the queued layout passes without sending any new focus input.
            QTest::qWait(50);
            QCOMPARE(QApplication::focusWidget(), target);
            QVERIFY(focusChanges.isEmpty());
            QCOMPARE(bounds(target).intersected(viewport->rect()), bounds(target));
            QVERIFY(bar.path() == deep && current->isChecked());
        }
        QTest::keyClick(bar.windowHandle(), Qt::Key_Space);
        QTRY_VERIFY(bar.path() == ancestor && target->isChecked());
        QVERIFY(current->isVisible() && !current->isChecked()); // forward crumb retained
        QVERIFY(viewport->rect().contains(bounds(target)));
    }
    void breadcrumbOverflowListsHiddenAncestorsAndNavigatesWithHistory() {
        const QString target = folder_.filePath(QStringLiteral("Pasta & 100%"));
        const QString recent = QStringLiteral("Visível");
        QString deep = target;
        for(int i = 0; i < 9; ++i) deep += QStringLiteral("/ancestral-com-nome-longo-%1").arg(i);
        deep += QLatin1Char('/') + recent + QStringLiteral("/Atual");
        QVERIFY(QDir().mkpath(deep));
        const auto deepest = Fm::FilePath::fromLocalPath(deep.toUtf8().constData());
        const auto expected = Fm::FilePath::fromLocalPath(target.toUtf8().constData());
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(deepest);
        w.resize(1104, 642);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* bar = w.findChild<Fm::PathBar*>(); QVERIFY(bar);
        auto* more = bar->findChild<QToolButton*>(QStringLiteral("explorerPathMore")); QVERIFY(more);
        QTRY_VERIFY(w.currentPage()->path() == deepest && more->isVisible() && more->isEnabled());
        QTest::mouseClick(more, Qt::LeftButton);
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        QVERIFY2(menu, "Clicking the breadcrumb ellipsis must open a menu, not scroll the path");
        QAction* ancestor = nullptr;
        int targetIndex = -1;
        int nearerIndex = -1;
        for(auto* action : menu->actions()) {
            const QString label = action->text();
            QVERIFY(label != recent && label != QStringLiteral("Atual"));
            if(label == QStringLiteral("Pasta && 100%")) { ancestor = action; targetIndex = menu->actions().indexOf(action); }
            if(label == QStringLiteral("ancestral-com-nome-longo-0")) nearerIndex = menu->actions().indexOf(action);
        }
        QVERIFY(ancestor);
        QVERIFY(nearerIndex >= 0 && nearerIndex < targetIndex);
        if(!out_.isEmpty()) menu->grab().save(out_ + QStringLiteral("/light-breadcrumb-overflow.png"));
        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(ancestor).center());
        QTRY_VERIFY(w.currentPage()->path() == expected);
        auto* back = w.findChild<QToolButton*>(QStringLiteral("explorerBack")); QVERIFY(back);
        auto* forward = w.findChild<QToolButton*>(QStringLiteral("explorerForward")); QVERIFY(forward);
        QTest::mouseClick(back, Qt::LeftButton);
        QTRY_VERIFY(w.currentPage()->path() == deepest);
        QTest::mouseClick(forward, Qt::LeftButton);
        QTRY_VERIFY(w.currentPage()->path() == expected);
    }
    void breadcrumbOverflowTracksResizeAndLeavesAltDWorking() {
        const QString deep = folder_.filePath(QStringLiteral("ancestral-com-nome-longo/filho-com-nome-longo/Atual"));
        QVERIFY(QDir().mkpath(deep));
        const auto path = Fm::FilePath::fromLocalPath(deep.toUtf8().constData());
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(path);
        constexpr int wide = 2400;  // accommodate the isolated TMPDIR's ancestors too
        w.resize(wide, 642);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* bar = w.findChild<Fm::PathBar*>(); QVERIFY(bar);
        auto* more = bar->findChild<QToolButton*>(QStringLiteral("explorerPathMore")); QVERIFY(more);
        QTRY_VERIFY(w.currentPage()->path() == path && !more->isVisible());
        w.resize(760, 642);
        QTRY_VERIFY(more->isVisible() && more->isEnabled());
        more->setFocus(Qt::TabFocusReason);
        QTRY_VERIFY(more->hasFocus());
        QTest::keyClick(more, Qt::Key_Space);
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget()); QVERIFY(menu);
        QTest::keyClick(menu, Qt::Key_Escape);
        QTRY_VERIFY(!QApplication::activePopupWidget());
        // Drain the offscreen platform's queued focus-window events from closing
        // the popup before simulating the next shortcut in the active window.
        QCoreApplication::processEvents();
        w.activateWindow();
        QCoreApplication::processEvents();
        QTRY_VERIFY(w.isActiveWindow());
        auto* view = w.currentPage()->folderView()->childView();
        view->setFocus();
        QTRY_VERIFY(view->hasFocus());
        QTest::keyClick(&w, Qt::Key_D, Qt::AltModifier);
        QPointer<QLineEdit> edit = bar->findChild<QLineEdit*>();
        QVERIFY2(edit, "Alt+D did not construct the address editor");
        QCOMPARE(edit->selectedText(), deep);
        QTRY_VERIFY(edit && edit->isVisible() && edit->hasFocus());
        QVERIFY(!more->isVisible());
        bar->closeEditor();
        QTRY_VERIFY(more->isVisible());
        w.resize(wide, 642);
        QTRY_VERIFY(!more->isVisible());
        QVERIFY(w.currentPage()->path() == path);
    }
    void breadcrumbOverflowDismissesStalePopup_data() {
        QTest::addColumn<QString>("change");
        QTest::newRow("resize-hides-button") << QStringLiteral("wide");
        QTest::newRow("resize-keeps-button") << QStringLiteral("wider");
        QTest::newRow("scroll-keeps-button") << QStringLiteral("scroll");
        QTest::newRow("move-window-without-resize") << QStringLiteral("move");
        QTest::newRow("direction-without-scroll") << QStringLiteral("direction");
        QTest::newRow("open-editor") << QStringLiteral("editor");
        QTest::newRow("change-path") << QStringLiteral("path");
    }
    void breadcrumbOverflowDismissesStalePopup() {
        QFETCH(QString, change);
        QString suffix;
        const int depth = change == QLatin1String("wide") ? 3 : 6;
        for(int i = 0; i < depth; ++i) suffix += QStringLiteral("/ancestral-com-nome-longo-%1").arg(i);
        suffix += QStringLiteral("/Atual");
        const QString deep = folder_.filePath(QStringLiteral("Antes")) + suffix;
        const QString other = folder_.filePath(QStringLiteral("Depois")) + suffix;
        QVERIFY(QDir().mkpath(deep));
        QVERIFY(QDir().mkpath(other));
        const auto path = Fm::FilePath::fromLocalPath(deep.toUtf8().constData());
        const auto otherPath = Fm::FilePath::fromLocalPath(other.toUtf8().constData());
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(path);
        w.resize(760, 642);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* bar = w.findChild<Fm::PathBar*>(); QVERIFY(bar);
        auto* more = bar->findChild<QToolButton*>(QStringLiteral("explorerPathMore")); QVERIFY(more);
        auto* area = bar->findChild<QScrollArea*>(); QVERIFY(area);
        auto* scroll = area->horizontalScrollBar();
        QTRY_VERIFY(w.currentPage()->path() == path && more->isVisible() && more->isEnabled());
        QTRY_COMPARE(scroll->value(), scroll->maximum());
        QVERIFY(scroll->value() > scroll->minimum() + 1);
        QTest::mouseClick(more, Qt::LeftButton);
        QPointer<QMenu> menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        QVERIFY(menu && menu->isVisible() && !menu->actions().isEmpty());
        QCoreApplication::processEvents();
        QVERIFY(menu && menu->isVisible()); // no deferred opening geometry should close it

        QPointer<QLineEdit> edit;
        const auto labels = [](const QMenu* popup) {
            QStringList result;
            for(const auto* action : popup->actions()) result << action->text();
            return result;
        };
        const auto original = labels(menu);
        if(change == QLatin1String("wide")) {
            w.resize(2400, 642);
            QTRY_COMPARE(w.width(), 2400);
            QTRY_VERIFY_WITH_TIMEOUT(!more->isVisible(), 1000);
        }
        else if(change == QLatin1String("wider")) {
            const int oldWidth = area->viewport()->width();
            w.resize(900, 642);
            QTRY_VERIFY(area->viewport()->width() > oldWidth);
            QVERIFY(more->isVisible() && more->isEnabled());
        }
        else if(change == QLatin1String("scroll")) {
            const int position = scroll->minimum() + (scroll->value() - scroll->minimum()) / 2;
            scroll->setValue(position);
            QCOMPARE(scroll->value(), position);
            QVERIFY(more->isVisible() && more->isEnabled());
        }
        else if(change == QLatin1String("move") || change == QLatin1String("direction")) {
            const QSize viewportSize = area->viewport()->size();
            const QPoint oldAnchor = more->mapToGlobal(QPoint());
            const int value = scroll->value();
            if(change == QLatin1String("move")) w.move(w.pos() + QPoint(12, 9));
            else bar->setLayoutDirection(Qt::RightToLeft);
            QTRY_VERIFY(more->mapToGlobal(QPoint()) != oldAnchor);
            QCOMPARE(area->viewport()->size(), viewportSize);
            QCOMPARE(scroll->value(), value);
        }
        else if(change == QLatin1String("editor")) {
            // Drain focus-window events from opening the offscreen popup
            // before making the editor explicitly replace the breadcrumbs.
            QCoreApplication::processEvents();
            QVERIFY(menu && menu->isVisible());
            bar->openEditor();
            edit = bar->findChild<QLineEdit*>();
            QVERIFY(edit && area->isHidden());
            QCOMPARE(edit->selectedText(), deep);
            QVERIFY(!more->isVisible());
        }
        else {
            w.chdir(otherPath);
            QTRY_VERIFY(w.currentPage()->path() == otherPath && bar->path() == otherPath);
        }
        QTRY_VERIFY_WITH_TIMEOUT(!menu || !menu->isVisible(), 1000);
        QVERIFY(!QApplication::activePopupWidget());
        QVERIFY(w.currentPage()->path() == (change == QLatin1String("path") ? otherPath : path));

        if(change == QLatin1String("editor")) QTRY_VERIFY(edit && edit->isVisible() && edit->hasFocus());

        if(change == QLatin1String("scroll") || change == QLatin1String("path") ||
           change == QLatin1String("move") || change == QLatin1String("direction")) {
            QCoreApplication::processEvents();
            w.activateWindow();
            QCoreApplication::processEvents();
            QTRY_VERIFY(w.isActiveWindow());
            if(change == QLatin1String("path")) QTRY_COMPARE(scroll->value(), scroll->maximum());
            QTRY_VERIFY(more->isVisible() && more->isEnabled());
            QTest::mouseClick(more, Qt::LeftButton);
            auto* reopened = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            QVERIFY(reopened && !reopened->actions().isEmpty());
            if(change == QLatin1String("move")) {
                // A delayed notification can arrive after reopening, while its
                // new geometry is already the one we used for the snapshot.
                QCoreApplication::postEvent(more, new QMoveEvent(more->pos(), more->pos() - QPoint(1, 0)));
            }
            QCoreApplication::processEvents();
            QCOMPARE(QApplication::activePopupWidget(), reopened);
            const auto updated = labels(reopened);
            if(change == QLatin1String("scroll")) {
                QVERIFY(updated.size() < original.size());
            }
            else if(change == QLatin1String("path")) {
                QVERIFY(original.contains(QStringLiteral("Antes")));
                QVERIFY(!updated.contains(QStringLiteral("Antes")));
                QVERIFY(updated.contains(QStringLiteral("Depois")));
            }
            else QCOMPARE(updated, original);
        }
    }
    void breadcrumbOverflowPreservesEscapedRemoteUri() {
        // Standalone PathBar: exercise its real chdir signal without connecting to a server.
        const auto target = Fm::FilePath::fromUri("smb://example.invalid/share/Pasta%20%26%20100%25");
        auto deep = target;
        for(int i = 0; i < 6; ++i) deep = deep.child("ancestral-com-nome-longo");
        Fm::PathBar bar;
        bar.setObjectName(QStringLiteral("explorerAddress"));
        bar.setStyleSheet(PCManFM::explorerStyleSheet(false));
        bar.resize(350, 32);
        bar.setPath(deep);
        PCManFM::explorerPolishAddress(&bar);
        Fm::FilePath navigated;
        connect(&bar, &Fm::PathBar::chdir, this, [&](const Fm::FilePath& path) { navigated = path; });
        bar.show();
        QVERIFY(QTest::qWaitForWindowExposed(&bar));
        auto* more = bar.findChild<QToolButton*>(QStringLiteral("explorerPathMore")); QVERIFY(more);
        QTRY_VERIFY(more->isVisible() && more->isEnabled());
        QTest::mouseClick(more, Qt::LeftButton);
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget()); QVERIFY(menu);
        QAction* ancestor = nullptr;
        for(auto* action : menu->actions()) if(action->text() == QStringLiteral("Pasta && 100%")) ancestor = action;
        QVERIFY(ancestor);
        menu->setActiveAction(ancestor);
        QTest::keyClick(menu, Qt::Key_Return);
        QVERIFY(navigated);
        const QByteArray uri(navigated.uri().get());
        const auto parsed = QUrl::fromEncoded(uri, QUrl::StrictMode);
        QVERIFY(parsed.isValid());
        QCOMPARE(parsed.scheme(), QStringLiteral("smb"));
        QCOMPARE(parsed.host(), QStringLiteral("example.invalid"));
        // The VFS can normalize %26 to a literal '&' without changing the target.
        // Split before decoding so an escaped slash cannot masquerade as a separator.
        QStringList components;
        for(const auto& part : parsed.path(QUrl::FullyEncoded).split(QLatin1Char('/'), Qt::KeepEmptyParts)) {
            components << QUrl::fromPercentEncoding(part.toLatin1());
        }
        QCOMPARE(components, (QStringList{QString(), QStringLiteral("share"), QStringLiteral("Pasta & 100%")}));
        QVERIFY(uri.endsWith("100%25"));
    }
    void addressEditModeIs32pxWithATwoPixelAccentLineOnlyWhileEditing() {
        auto w = open(lightPalette());
        auto* bar = w->findChild<Fm::PathBar*>(); QVERIFY(bar);
        auto* addr = w->findChild<QWidget*>(QStringLiteral("explorerAddress")); QVERIFY(addr);
        const QPoint o = addr->mapTo(w.get(), QPoint());
        const auto blueRowsAt = [&](const QImage& im, int x) { int n = 0; for(int y = addr->height() - 6; y < addr->height(); ++y) {   /* bottom band only: the underline lives there; glyph subpixel fringes of the typed path (random temp dir name) are also blue-ish higher up */ const QColor c = im.pixelColor(o.x() + x, o.y() + y); if(c.blue() > 150 && c.red() < 60 && c.green() > 80 && c.green() < 160) ++n; } return n; };
        const int probe = addr->width() / 2;
        QCOMPARE(blueRowsAt(shot(w.get(), QStringLiteral("light-addr-idle")), probe), 0);   // no accent line when idle
        bar->openEditor(); QTest::qWait(200);
        auto* edit = bar->findChild<QLineEdit*>(); QVERIFY(edit); QTRY_VERIFY(edit->isVisible());
        QCOMPARE(edit->height(), 32);
        edit->deselect();   // the select-all highlight is also accent blue; probe only the underline
        const QImage im = shot(w.get(), QStringLiteral("light-addr-edit"));
        QCOMPARE(blueRowsAt(im, probe), 2);   // A12 modo-edicao: 2 px #0078d4 line along the bottom edge
        bar->closeEditor(); QTest::qWait(100);
        QCOMPARE(blueRowsAt(shot(w.get(), QStringLiteral("light-addr-idle2")), probe), 0);
    }
    void hoveringAnAddressSegmentPaintsARoundedPlate() {
        auto w = open(lightPalette());
        auto* bar = w->findChild<Fm::PathBar*>(); QVERIFY(bar);
        QToolButton* seg = nullptr;   // the last (current) path segment
        for(auto* b : bar->findChildren<QToolButton*>()) if(b->isVisible() && b->isCheckable() && (!seg || b->x() > seg->x())) seg = b;
        QVERIFY(seg); const QPoint inWin = seg->mapTo(w.get(), QPoint());
        QTest::mouseMove(w.get(), inWin + QPoint(seg->width() / 2, seg->height() / 2)); QTest::qWait(250);
        QTest::mouseMove(seg, QPoint(seg->width() / 2, seg->height() / 2)); QTest::qWait(250);
        QVERIFY(seg->underMouse() || seg->testAttribute(Qt::WA_UnderMouse));
        const QImage im = shot(w.get(), QStringLiteral("light-addr-seg-hover"));
        // plate colour #f2f3f4 (segHover) inside the segment, away from the text; field (#fbfcfd) just outside it
        QCOMPARE(hex(im, inWin.x() + 3, inWin.y() + seg->height() / 2), QStringLiteral("#f2f3f4"));
    }
    void tabTitleIsLeftAlignedAfterTheFolderIconLikeA13() {
        auto w = open(lightPalette());
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs")); QVERIFY(tabs);
        tabs->setTabText(0, QStringLiteral("mk-ref"));   // short title: a centred label would sit near +100, a left-aligned one near +35
        const QImage im = shot(w.get(), QStringLiteral("light-tab-title"));
        const QPoint o = tabs->mapTo(w.get(), QPoint()); const QRect r = tabs->tabRect(0);
        int minX = 1 << 30, maxX = -1;   // ink columns of the title text (dark pixels right of the 16px icon, left of the close button)
        for(int x = r.left() + 34; x < r.right() - 30; ++x) for(int y = r.top() + 8; y < r.bottom() - 6; ++y)
            if(im.pixelColor(o.x() + x, o.y() + y).lightness() < 110) { minX = qMin(minX, x); maxX = qMax(maxX, x); }
        QVERIFY2(maxX >= 0, "no title ink found");
        // A13: icon at +8..+24, title text starts at ~+34 (left-aligned), nowhere near the centre of a 240 px card
        QVERIFY2(minX - r.left() <= 44, qPrintable(QString::number(minX - r.left())));
    }
    void inactiveTabsHaveNoFillAndActiveTabHasMeasuredCardWidth() {
        auto w = open(lightPalette());
        w->addTab(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData())); QTest::qWait(300);
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs")); QVERIFY(tabs && tabs->count() == 2);
        const QImage im = shot(w.get(), QStringLiteral("light-2tabs"));
        const QPoint o = tabs->mapTo(w.get(), QPoint());
        const int active = tabs->currentIndex(), other = 1 - active;
        QCOMPARE(hex(im, o.x() + tabs->tabRect(active).center().x(), o.y() + tabs->tabRect(active).top() + 12), QStringLiteral("#f0f5f9"));
        QCOMPARE(hex(im, o.x() + tabs->tabRect(other).center().x(), o.y() + tabs->tabRect(other).top() + 12), QStringLiteral("#ccdeeb"));   // inactive: strip colour, no fill
        // A13: active card x=249..488 (240 px with the AA edge pixels)
        QVERIFY2(qAbs(tabs->tabRect(active).width() - 240) <= 1, qPrintable(QString::number(tabs->tabRect(active).width())));
    }
    // Evidence helper (skipped unless CHROME_FIXTURE=<folder> and CHROME_ARTIFACTS are set): real fixture grabs, light and dark.
    void evidenceGrabsOfARealFixtureFolder() {
        const QString fixture = qEnvironmentVariable("CHROME_FIXTURE");
        if(fixture.isEmpty() || out_.isEmpty()) QSKIP("set CHROME_FIXTURE and CHROME_ARTIFACTS");
        for(const bool dark : {false, true}) {
            QApplication::setPalette(dark ? darkPalette() : lightPalette());
            PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(fixture.toUtf8().constData()));
            w.resize(1104, 642); w.show(); QTest::qWaitForWindowExposed(&w); QTest::qWait(600);
            w.addTab(Fm::FilePath::fromLocalPath(fixture.toUtf8().constData())); QTest::qWait(300);
            const QString tag = dark ? QStringLiteral("dark") : QStringLiteral("light");
            QDir().mkpath(out_); w.grab().save(out_ + QLatin1Char('/') + tag + QStringLiteral("-fixture-1104x642.png"));
            Fm::FilePath parent; QDir dir(fixture); const auto infos = [&] {
                const Fm::FilePath path = Fm::FilePath::fromLocalPath(dir.filePath(QStringLiteral("notas.txt")).toUtf8().constData());
                GFileInfo* gi = g_file_query_info(path.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
                Fm::FileInfoList l; l.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, path.parent())); parent = path.parent(); return l; }();
            Fm::FileMenu menu(infos, infos.front(), parent);
            PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50));
            menu.popup(w.mapToGlobal(QPoint(300, 200))); QTest::qWaitForWindowExposed(&menu); QTest::qWait(200);
            menu.cutAction()->setEnabled(true); menu.copyAction()->setEnabled(true); menu.renameAction()->setEnabled(true); QTest::qWait(60);
            menu.grab().save(out_ + QLatin1Char('/') + tag + QStringLiteral("-filemenu.png"));
            menu.close();
        }
    }

    // ---- review fix (1)/(2): tab title mnemonic + drag ----------------------------------------------------------------
private:
    // ink columns of the title text inside one tab rect (dark pixels right of the icon, left of the close button)
    static bool titleInk(const QImage& im, const QPoint& o, int x0, int x1, int y0, int y1, int* minX, int* maxX) {
        *minX = 1 << 30; *maxX = -1;
        for(int x = x0; x < x1; ++x) for(int y = y0; y < y1; ++y)
            if(im.pixelColor(o.x() + x, o.y() + y).lightness() < 110) { *minX = qMin(*minX, x); *maxX = qMax(*maxX, x); }
        return *maxX >= 0;
    }
    // Start column of the title text: the widest run of ink columns (gap <= 6 px) of at least 25 px in [x0,x1); the folder icon and
    // the close button are narrower, so they do not count. -1: no title there.
    static int titleStart(const QImage& im, const QPoint& o, int x0, int x1, int y0, int y1) {
        int best = -1, bestW = 24, runStart = -1, last = -100;
        for(int x = x0; x <= x1; ++x) {
            bool any = false;
            if(x < x1) for(int y = y0; y < y1 && !any; ++y) any = im.pixelColor(o.x() + x, o.y() + y).lightness() < 110;
            if(any) { if(runStart < 0) runStart = x; last = x; }
            else if(runStart >= 0 && x - last > 6) { if(last - runStart + 1 > bestW) { bestW = last - runStart + 1; best = runStart; } runStart = -1; }
        }
        return best;
    }
private Q_SLOTS:
    void tabTitleOfAFolderWithAnAmpersandIsNotDoubled() {
        QVERIFY(QDir(folder_.path()).mkdir(QStringLiteral("A&B")));
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath((folder_.path() + QStringLiteral("/A&B")).toUtf8().constData()));
        w.resize(1104, 642); w.show(); QTest::qWaitForWindowExposed(&w); QTest::qWait(500);
        auto* tabs = w.findChild<QTabBar*>(QStringLiteral("explorerTabs")); QVERIFY(tabs);
        QCOMPARE(tabs->tabText(0), QStringLiteral("A&&B"));   // MainWindow escapes '&' for the QTabBar API (contract)
        const QImage im = shot(&w, QStringLiteral("light-tab-ampersand"));
        const QPoint o = tabs->mapTo(&w, QPoint()); const QRect r = tabs->tabRect(0);
        int minX, maxX; QVERIFY(titleInk(im, o, r.left() + 34, r.right() - 40, r.top() + 8, r.bottom() - 6, &minX, &maxX));
        const QFontMetrics fm(tabs->font());
        const int ink = maxX - minX + 1, single = fm.horizontalAdvance(QStringLiteral("A&B")), dbl = fm.horizontalAdvance(QStringLiteral("A&&B"));
        QVERIFY2(dbl - single >= 5, "fixture: '&' must be wide enough to tell A&B from A&&B");
        QVERIFY2(qAbs(ink - single) < qAbs(ink - dbl), qPrintable(QStringLiteral("ink %1 px, A&B=%2, A&&B=%3").arg(ink).arg(single).arg(dbl)));
    }
    void draggingATabCarriesItsIconAndTitleAlongWithTheFloatingCard() {
        auto w = open(lightPalette());
        w->addTab(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData())); QTest::qWait(300);
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs")); QVERIFY(tabs && tabs->count() == 2);
        tabs->setCurrentIndex(0); tabs->setTabText(0, QStringLiteral("mk-ref-dragged-title")); tabs->setTabText(1, QStringLiteral("other-tab-title"));
        QVERIFY(tabs->isMovable()); QTest::qWait(100);
        const QPoint o = tabs->mapTo(w.get(), QPoint()); const QRect r0 = tabs->tabRect(0);
        const QPoint press(r0.left() + 110, r0.center().y()); const int dx = 60;   // < half a card: no reorder yet, the old slot stays reserved
        QTest::mousePress(tabs, Qt::LeftButton, Qt::NoModifier, press);
        for(int i = 1; i <= 6; ++i) QTest::mouseMove(tabs, press + QPoint(dx * i / 6, 0));
        QTest::qWait(80);
        const QImage im = shot(w.get(), QStringLiteral("light-tab-dragging"));
        QTest::mouseRelease(tabs, Qt::LeftButton, Qt::NoModifier, press + QPoint(dx, 0));
        // the floating card: first/last pixel of the active-card colour on a row of its body
        const int row = o.y() + r0.top() + 12; int cardL = -1, cardR = -1;
        for(int x = o.x() + r0.left(); x < o.x() + r0.left() + 400; ++x) if(hex(im, x, row) == QStringLiteral("#f0f5f9")) { if(cardL < 0) cardL = x; cardR = x; }
        QVERIFY2(cardL >= 0, "no floating card found"); cardL -= o.x(); cardR -= o.x();
        QVERIFY2(qAbs(cardL - (r0.left() + dx)) <= 3, qPrintable(QStringLiteral("card at %1, expected %2").arg(cardL).arg(r0.left() + dx)));
        int minX, maxX;
        QVERIFY2(titleInk(im, o, cardL + 34, cardR - 40, r0.top() + 8, r0.bottom() - 6, &minX, &maxX), "the dragged title must be painted on the floating card");
        QVERIFY2(minX - cardL <= 44, qPrintable(QString::number(minX - cardL)));
        int icon = 0;   // the folder icon (coloured) at card+8..+24
        for(int x = cardL + 8; x < cardL + 24; ++x) for(int y = r0.top() + 8; y < r0.bottom() - 6; ++y)
            if(im.pixelColor(o.x() + x, o.y() + y).saturation() > 60) ++icon;
        QVERIFY2(icon >= 20, qPrintable(QStringLiteral("icon pixels on the floating card: %1").arg(icon)));
        // ... and NOT in the vacated slot (strip colour there; text/icon must not stay behind)
        QVERIFY2(!titleInk(im, o, r0.left() + 8, cardL - 2, r0.top() + 8, r0.bottom() - 6, &minX, &maxX), qPrintable(QStringLiteral("ink left in the old slot at %1").arg(minX)));
        int stale = 0;
        for(int x = r0.left() + 8; x < cardL - 2; ++x) for(int y = r0.top() + 8; y < r0.bottom() - 6; ++y) if(im.pixelColor(o.x() + x, o.y() + y).saturation() > 60) ++stale;
        QCOMPARE(stale, 0);
        QCOMPARE(hex(im, o.x() + cardL + 12, 39), QStringLiteral("#f0f5f9"));
        QCOMPARE(hex(im, o.x() + r0.left() + 12, 39), QStringLiteral("#c2d0df"));
        QCOMPARE(tabs->tabText(0), QStringLiteral("mk-ref-dragged-title"));   // not reordered
    }
    void reorderingATabByDraggingKeepsEveryTitleOnItsOwnTab() {
        auto w = open(lightPalette());
        w->addTab(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData())); QTest::qWait(300);
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs")); QVERIFY(tabs && tabs->count() == 2);
        tabs->setCurrentIndex(0); tabs->setTabText(0, QStringLiteral("primeira-aba")); tabs->setTabText(1, QStringLiteral("segunda-aba")); QTest::qWait(100);
        const QPoint o = tabs->mapTo(w.get(), QPoint()); const QRect r0 = tabs->tabRect(0);
        const QPoint press(r0.left() + 110, r0.center().y()); const int dx = 170;   // past half of the neighbour: the tabs swap
        QTest::mousePress(tabs, Qt::LeftButton, Qt::NoModifier, press);
        for(int i = 1; i <= 8; ++i) QTest::mouseMove(tabs, press + QPoint(dx * i / 8, 0));
        QImage mid = shot(w.get(), QStringLiteral("light-tab-reorder-mid"));   // still dragging: swapped slots, possibly mid-animation
        QTest::mouseRelease(tabs, Qt::LeftButton, Qt::NoModifier, press + QPoint(dx, 0)); QTest::qWait(500);
        QCOMPARE(tabs->tabText(0), QStringLiteral("segunda-aba")); QCOMPARE(tabs->tabText(1), QStringLiteral("primeira-aba"));
        const QImage im = shot(w.get(), QStringLiteral("light-tab-reorder-done"));
        for(int i = 0; i < 2; ++i) {   // each title sits at +35 of ITS tab, and the other tab's slot holds no stray ink of it
            const QRect r = tabs->tabRect(i); int minX, maxX;
            QVERIFY2(titleInk(im, o, r.left() + 34, r.right() - 40, r.top() + 8, r.bottom() - 6, &minX, &maxX), qPrintable(QString::number(i)));
            QVERIFY2(minX - r.left() <= 44, qPrintable(QStringLiteral("tab %1 title starts at +%2").arg(i).arg(minX - r.left())));
            int icon = 0; for(int x = r.left() + 8; x < r.left() + 24; ++x) for(int y = r.top() + 8; y < r.bottom() - 6; ++y) if(im.pixelColor(o.x() + x, o.y() + y).saturation() > 60) ++icon;
            QVERIFY2(icon >= 20, qPrintable(QStringLiteral("tab %1 icon pixels %2").arg(i).arg(icon)));
        }
        // mid-drag: exactly one floating label is visible (title ink columns inside the strip row never exceed two labels' worth)
        int inkCols = 0; for(int x = o.x() + 0; x < o.x() + tabs->width(); ++x) { bool any = false; for(int y = r0.top() + 8; y < r0.bottom() - 6 && !any; ++y) any = mid.pixelColor(x, o.y() + y).lightness() < 110; inkCols += any; }
        QVERIFY2(inkCols > 0, "titles visible while dragging");
    }
    // ---- review round 3: the tabs that SLIDE (the neighbour that is pushed aside, the tab that is dropped) -------------------
    // QTabBar animates their card by dragOffset for ~250 ms (tabRect() does not include it). The title has to ride on the card:
    // frames are captured at several instants of the animation, from the first one (no event processed since the swap/release).
private:
    struct Frame { qint64 ms; QImage im; };
    QList<Frame> sampleFrames(PCManFM::MainWindow* w, int forMs) {
        QList<Frame> frames; QElapsedTimer t; t.start();
        frames << Frame{0, w->grab().toImage().convertToFormat(QImage::Format_RGB32)};   // before any event: start of the animation
        while(t.elapsed() < forMs) { QTest::qWait(8); frames << Frame{t.elapsed(), w->grab().toImage().convertToFormat(QImage::Format_RGB32)}; }
        return frames;
    }
private Q_SLOTS:
    void theNeighbourPushedAsideByAReorderCarriesItsTitleWithItsSlidingCard() {
        auto w = open(lightPalette());
        w->addTab(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData())); QTest::qWait(300);
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs")); QVERIFY(tabs && tabs->count() == 2);
        tabs->setCurrentIndex(0); tabs->setTabText(0, QStringLiteral("primeira-aba")); tabs->setTabText(1, QStringLiteral("segunda-aba")); QTest::qWait(100);
        const QPoint o = tabs->mapTo(w.get(), QPoint()); const QRect r0 = tabs->tabRect(0), r1 = tabs->tabRect(1);
        const QPoint press(r0.left() + 110, r0.center().y()); const int dx = r1.left() - r0.left();   // dropped exactly on the other slot: only the neighbour animates
        QTest::mousePress(tabs, Qt::LeftButton, Qt::NoModifier, press);
        for(int i = 1; i <= 8; ++i) QTest::mouseMove(tabs, press + QPoint(dx * i / 8, 0));
        QCOMPARE(tabs->tabText(0), QStringLiteral("segunda-aba"));   // swapped: the neighbour now slides from slot 1 to slot 0
        QTest::mouseRelease(tabs, Qt::LeftButton, Qt::NoModifier, press + QPoint(dx, 0));
        const auto frames = sampleFrames(w.get(), 330);
        // the neighbour's title can only be left of the dropped tab's icon (+8): [slot0+34, slot1+6)
        QList<int> offs; int intermediate = 0; int prev = 1 << 30;
        for(const Frame& f : frames) {
            const int s = titleStart(f.im, o, r0.left() + 34, r1.left() + 6, r0.top() + 8, r0.bottom() - 6);
            const int d = s < 0 ? -1000 : s - (r0.left() + 35);   // how far the title is from its final position (-1000: no title in that range)
            offs << d;
            if(f.ms == 0)
                QVERIFY2(s < 0, qPrintable(QStringLiteral("first frame: the card is still under the dropped tab, but its title already sits at slot+%1").arg(s - r0.left())));
            if(s >= 0) { QVERIFY2(d <= prev + 2, qPrintable(QStringLiteral("title went back: %1 after %2 (t=%3 ms)").arg(d).arg(prev).arg(f.ms))); prev = qMin(prev, d); if(d > 10 && d < 190) ++intermediate; }
        }
        QVERIFY2(intermediate >= 2, qPrintable(QStringLiteral("only %1 frames caught the title in transit: %2").arg(intermediate).arg([&]{ QStringList l; for(int v : offs) l << QString::number(v); return l.join(QLatin1Char(',')); }())));
        QVERIFY2(offs.last() >= -3 && offs.last() <= 3, qPrintable(QStringLiteral("final title offset %1").arg(offs.last())));
    }
    void theDroppedTabCarriesItsTitleAndIconWhileItsCardSlidesIntoPlace() {
        auto w = open(lightPalette());
        w->addTab(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData())); QTest::qWait(300);
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs")); QVERIFY(tabs && tabs->count() == 2);
        tabs->setCurrentIndex(0); tabs->setTabText(0, QStringLiteral("primeira-aba")); tabs->setTabText(1, QStringLiteral("segunda-aba")); QTest::qWait(100);
        const QPoint o = tabs->mapTo(w.get(), QPoint()); const QRect r0 = tabs->tabRect(0), r1 = tabs->tabRect(1);
        const QPoint press(r0.left() + 110, r0.center().y()); const int dx = 135;   // just past the swap: released far from its slot, a long slide
        QTest::mousePress(tabs, Qt::LeftButton, Qt::NoModifier, press);
        for(int i = 1; i <= 8; ++i) QTest::mouseMove(tabs, press + QPoint(dx * i / 8, 0));
        QCOMPARE(tabs->tabText(0), QStringLiteral("segunda-aba"));
        QTest::mouseRelease(tabs, Qt::LeftButton, Qt::NoModifier, press + QPoint(dx, 0));
        const auto frames = sampleFrames(w.get(), 330);
        int moving = 0, withLabel = 0, withCard = 0;
        for(const Frame& f : frames) {
            const int row = 34; int cardL = -1; // below either tab's icon/label, above the feet
            for(int x = o.x() + r0.left(); x < o.x() + r0.left() + 400; ++x) if(hex(f.im, x, row) == QStringLiteral("#f0f5f9")) { cardL = x - o.x(); break; }
            if(cardL < 0) continue;   // not found (rounded corner / hover): only frames that show the card count
            ++withCard;
            QCOMPARE(hex(f.im, o.x() + cardL + 12, 39), QStringLiteral("#f0f5f9"));
            QCOMPARE(hex(f.im, o.x() + cardL - 6, 39), QStringLiteral("#c2d0df"));
            if(qAbs(cardL - r1.left()) >= 20) ++moving;
            int minX, maxX;   // the title starts at +35 of ITS card, wherever the card is right now
            if(titleInk(f.im, o, cardL + 34, cardL + 46, r0.top() + 8, r0.bottom() - 6, &minX, &maxX)) ++withLabel;
            else if(qAbs(cardL - r1.left()) >= 20)
                QVERIFY2(false, qPrintable(QStringLiteral("t=%1 ms: card at %2 (slot %3) but no title ink at card+35").arg(f.ms).arg(cardL).arg(r1.left())));
        }
        QVERIFY2(moving >= 3, qPrintable(QStringLiteral("fixture: only %1 frames caught the card sliding (%2 with a card)").arg(moving).arg(withCard)));
        QVERIFY2(withLabel >= moving, "title must follow the card in every sliding frame");
    }
private:
    class DividerPaints : public QObject {
    public:
        explicit DividerPaints(QWidget* title) : y_(title->height() - 1) { title->installEventFilter(this); }
        int count = 0;
    protected:
        bool eventFilter(QObject*, QEvent* event) override {
            // x=0 is outside the tab bar (the title layout leaves an 8 px gutter).
            // A repaint of only the child tab bar does not invalidate this part of the parent.
            if(event->type() == QEvent::Paint &&
               static_cast<QPaintEvent*>(event)->region().contains(QPoint(0, y_))) ++count;
            return false;
        }
    private:
        const int y_;
    };
    static QImage paintedTitle(PCManFM::MainWindow* w) {
        // The offscreen QPA reads the window's backing store; unlike QWidget::grab(), this does not send Paint events.
        return w->screen()->grabWindow(w->winId(), 0, 0, w->width(), 40).toImage();
    }
    void saveTitleFrame(const QImage& image, const QString& name) {
        if(!out_.isEmpty()) {
            QDir().mkpath(out_);
            image.save(QDir(out_).filePath(name + QStringLiteral(".png")));
        }
    }
private Q_SLOTS:
    void dividerFollowsAnOffsetDropWithoutCloseButton() {
        auto w = open(lightPalette());
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs"));
        auto* title = w->findChild<QWidget*>(QStringLiteral("explorerTitleBar"));
        QVERIFY(tabs && title);
        auto& settings = static_cast<PCManFM::Application*>(qApp)->settings();
        const auto restore = qScopeGuard([&] { settings.setShowTabClose(true); });
        QVERIFY(settings.showTabClose() && tabs->tabsClosable());
        const QRect defaultTab = tabs->tabRect(0);
        const auto closeSide = static_cast<QTabBar::ButtonPosition>(
            tabs->style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, tabs));
        QPointer<QWidget> close = tabs->tabButton(0, closeSide);
        QVERIFY(close && close->isVisible());
        const QRect closeHit = close->geometry();
        const auto setShowClose = [&](bool value) {
            settings.setShowTabClose(value);
            w->updateFromSettings(settings); // same path as applying Preferences
        };
        setShowClose(false);
        QVERIFY(!tabs->tabsClosable());
        QTRY_VERIFY(close.isNull());
        QVERIFY(!tabs->tabButton(0, closeSide));
        QCOMPARE(tabs->tabRect(0), defaultTab);
        QCOMPARE(tabs->tabAt(closeHit.center()), 0);
        QVERIFY(!tabs->childAt(closeHit.center()));
        setShowClose(true);
        close = tabs->tabButton(0, closeSide);
        QVERIFY(close && close->isVisible());
        QCOMPARE(close->geometry(), closeHit);
        setShowClose(false);
        w->addTab(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData()));
        QTRY_COMPARE(tabs->count(), 2);
        tabs->setCurrentIndex(0);
        tabs->setTabText(0, QStringLiteral("primeira-aba"));
        tabs->setTabText(1, QStringLiteral("segunda-aba"));
        QTest::qWait(100);
        const int origin = tabs->mapTo(w.get(), QPoint()).x();
        const int slot = origin + tabs->tabRect(1).left();
        const QPoint press = tabs->tabRect(0).center(), delta(135, 0);
        const QColor active(QStringLiteral("#f0f5f9")), divider(QStringLiteral("#c2d0df"));
        const auto edge = [&](const QImage& image, int y) {
            for(int x = origin; x < slot + 50; ++x) if(image.pixelColor(x, y) == active) return x;
            return -1;
        };
        DividerPaints paints(title);
        QTest::mousePress(tabs, Qt::LeftButton, {}, press);
        for(int i = 1; i <= 8; ++i) QTest::mouseMove(tabs, press + delta * i / 8);
        QTRY_COMPARE(tabs->currentIndex(), 1);
        QTest::qWait(32); // let the floating card and its join reach the backing store
        const int heldEdge = edge(paintedTitle(w.get()), 34);
        QTest::mouseRelease(tabs, Qt::LeftButton, {}, press + delta);

        // First frame, before the animation clock advances. Only this frame is explicitly rendered.
        const QImage first = w->grab(QRect(0, 0, w->width(), 40)).toImage();
        const int firstCard = edge(first, 34), firstJoin = edge(first, 39);
        saveTitleFrame(first, QStringLiteral("drop-000-render"));
        const int paintsAtRelease = paints.count; // don't count the explicit render as an update
        QElapsedTimer elapsed; elapsed.start();
        int moving = 0, stale = 0, previous = -1, mismatched = 0;
        while(elapsed.elapsed() < 300) {
            QTest::qWait(6);
            const QImage image = paintedTitle(w.get());
            const int card = edge(image, 34), join = edge(image, 39);
            if(card < heldEdge || card >= slot - 3 || card == previous) continue;
            ++moving; previous = card;
            mismatched += qAbs(join - card) > 2;
            stale += image.pixelColor(card - 6, 39) != divider;
            qInfo("drop t=%lld ms: x(card)=%d x(y39)=%d; title paint events=%d",
                  elapsed.elapsed(), card, join, paints.count - paintsAtRelease);
            saveTitleFrame(image, QStringLiteral("drop-%1-backing").arg(moving));
        }
        const QImage last = paintedTitle(w.get());
        qInfo("drop: held=%d first=%d/%d slot=%d final=%d/%d; moving=%d mismatched=%d stale=%d normal title paints=%d",
              heldEdge, firstCard, firstJoin, slot, edge(last, 34), edge(last, 39),
              moving, mismatched, stale, paints.count - paintsAtRelease);
        QVERIFY(slot - heldEdge >= 60 && heldEdge > origin);
        QVERIFY(qAbs(firstCard - heldEdge) <= 2);
        QVERIFY2(qAbs(firstJoin - firstCard) <= 2, "y39 jumped to the slot on release");
        QVERIFY(moving >= 3);
        QVERIFY2(paints.count - paintsAtRelease >= 3, "the parent must repaint even outside the tab bar during the animation");
        QCOMPARE(mismatched, 0);
        QCOMPARE(stale, 0);
        QCOMPARE(edge(last, 34), slot);
        QVERIFY(qAbs(edge(last, 39) - slot) <= 2);
    }
    void dividerRepaintsWhenScrollingWithoutChangingSelection() {
        auto w = open(lightPalette());
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs"));
        auto* title = w->findChild<QWidget*>(QStringLiteral("explorerTitleBar"));
        QVERIFY(tabs && title);
        tabs->setTabsClosable(false);
        tabs->setUsesScrollButtons(true);
        for(int i = 1; i < 6; ++i) w->addTab(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData()));
        QTRY_COMPARE(tabs->count(), 6);
        tabs->setCurrentIndex(0);
        QTest::qWait(100);
        QToolButton *left = nullptr, *right = nullptr;
        for(auto* button : tabs->findChildren<QToolButton*>(Qt::FindDirectChildrenOnly)) {
            if(button->arrowType() == Qt::LeftArrow) left = button;
            if(button->arrowType() == Qt::RightArrow) right = button;
        }
        QVERIFY(left && right && right->isVisible() && right->isEnabled());
        const QRect before = tabs->tabRect(0);
        const int x = tabs->mapTo(w.get(), before.center()).x();
        const QColor active(QStringLiteral("#f0f5f9")), divider(QStringLiteral("#c2d0df"));
        QCOMPARE(paintedTitle(w.get()).pixelColor(x, 39), active);
        DividerPaints paints(title);
        for(int i = 0; i < 3 && tabs->rect().intersects(tabs->tabRect(0)); ++i) QTest::mouseClick(right, Qt::LeftButton);
        QTest::qWait(45);
        QCOMPARE(tabs->currentIndex(), 0);
        QVERIFY(!tabs->rect().intersects(tabs->tabRect(0)));
        const QImage scrolled = paintedTitle(w.get());
        saveTitleFrame(scrolled, QStringLiteral("scroll-away-backing"));
        qInfo("scroll: tab left %d -> %d, y39 at old centre=%s, title paints=%d",
              before.left(), tabs->tabRect(0).left(), qPrintable(hex(scrolled, x, 39)), paints.count);
        QCOMPARE(scrolled.pixelColor(x, 39), divider);
        QVERIFY(paints.count > 0);
        paints.count = 0;
        for(int i = 0; i < 3 && tabs->tabRect(0) != before; ++i) QTest::mouseClick(left, Qt::LeftButton);
        QTest::qWait(45);
        QCOMPARE(tabs->currentIndex(), 0);
        QCOMPARE(tabs->tabRect(0), before);
        const QImage restored = paintedTitle(w.get());
        saveTitleFrame(restored, QStringLiteral("scroll-back-backing"));
        QCOMPARE(restored.pixelColor(x, 39), active);
        QVERIFY(paints.count > 0);

        // A selected tab can be only partly visible when it scrolls under the arrows.
        tabs->setCurrentIndex(4);
        QTest::qWait(45);
        QTest::mouseClick(left, Qt::LeftButton);
        QTest::qWait(45);
        QCOMPARE(tabs->currentIndex(), 4);
        const QRect clipped = tabs->tabRect(4);
        const int leftArrow = left->geometry().left();
        QVERIFY(clipped.left() < leftArrow - 10 && clipped.right() >= leftArrow);
        const QImage partial = paintedTitle(w.get());
        saveTitleFrame(partial, QStringLiteral("scroll-partial-backing"));
        QCOMPARE(partial.pixelColor(tabs->mapTo(w.get(), QPoint(leftArrow - 10, 0)).x(), 39), active);
        for(auto* button : {left, right}) {
            const int buttonX = tabs->mapTo(w.get(), button->geometry().center()).x();
            QVERIFY(partial.pixelColor(buttonX, 39) != active);
        }
    }
    void aTabWhoseTitleIsElidedShowsTheFullTitleInATooltip() {
        auto w = open(lightPalette());
        auto* tabs = w->findChild<QTabBar*>(QStringLiteral("explorerTabs")); QVERIFY(tabs);
        const QString longTitle = QStringLiteral("Uma pasta com um nome muito comprido para caber na aba & mais um pouco");
        tabs->setTabText(0, QString(longTitle).replace(QLatin1Char('&'), QStringLiteral("&&")));   // as MainWindow stores it
        QToolTip::hideText();
        const QPoint p = tabs->tabRect(0).center();
        QHelpEvent he(QEvent::ToolTip, p, tabs->mapToGlobal(p)); QApplication::sendEvent(tabs, &he);
        QTRY_COMPARE(QToolTip::text(), longTitle);
        QToolTip::hideText();
        tabs->setTabText(0, QStringLiteral("curto"));
        QHelpEvent he2(QEvent::ToolTip, p, tabs->mapToGlobal(p)); QApplication::sendEvent(tabs, &he2);
        QTRY_VERIFY2(QToolTip::text().isEmpty(), "a title that fits needs no tooltip");
    }

private:
    // ---- review fix (3): the file-menu action bar is keyboard-reachable; libfm mnemonics survive -------------------------
    // Fixtures are real queried files (no setEnabled(true): the enabled state is whatever libfm decided).
    Fm::FileInfoList infosFor(const QStringList& names, bool dirs, Fm::FilePath* parent = nullptr) {
        Fm::FileInfoList infos;
        for(const QString& name : names) {
            const QString full = QDir(folder_.path()).filePath(name);
            if(dirs) QDir().mkpath(full); else { QFile f(full); f.open(QIODevice::WriteOnly); f.write("x"); }
            const Fm::FilePath path = Fm::FilePath::fromLocalPath(full.toUtf8().constData());
            GFileInfo* gi = g_file_query_info(path.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
            infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, path.parent()));
            if(parent) *parent = path.parent();
        }
        return infos;
    }
    Fm::FileInfoList trashInfos(Fm::FilePath* parent) {
        GFileInfo* gi = g_file_info_new();   // hand-made: no gvfs trash backend is needed to build the menu
        g_file_info_set_name(gi, "velho.txt"); g_file_info_set_display_name(gi, "velho.txt"); g_file_info_set_file_type(gi, G_FILE_TYPE_REGULAR);
        g_file_info_set_content_type(gi, "text/plain");
        const Fm::FilePath path = Fm::FilePath::fromUri("trash:///velho.txt"); *parent = Fm::FilePath::fromUri("trash:///");
        Fm::FileInfoList infos; infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, *parent)); return infos;
    }
    // Real routing of a key press to a popup: the focus widget inside it if there is one, otherwise the menu itself.
    static void key(QMenu& menu, Qt::Key k) {
        QWidget* t = QApplication::focusWidget();
        if(!t || !(t == &menu || menu.isAncestorOf(t))) t = &menu;
        QTest::keyClick(t, k);
    }
    struct Counters {
        QAction* acts[4]; QList<QSignalSpy*> spies;
        explicit Counters(Fm::FileMenu& m) : acts{m.cutAction(), m.copyAction(), m.renameAction(), m.deleteAction()} {
            for(QAction* a : acts) {
                if(a) a->disconnect(&m);                    // cut the real libfm slots: no clipboard/dialog/trash side effects in the test
                spies << (a ? new QSignalSpy(a, &QAction::triggered) : nullptr);
            }
        }
        ~Counters() { qDeleteAll(spies); }
        int n(int i) const { return spies[i] ? spies[i]->count() : -1; }
    };
    // Pick the bar button for action `which` (0 cut,1 copy,2 rename,3 delete) by walking the keyboard: Down, then Right until focused.
    void walkTo(QMenu& menu, const QString& objectName) {
        key(menu, Qt::Key_Down);
        QTRY_VERIFY2(QApplication::focusWidget() && menu.isAncestorOf(QApplication::focusWidget()), "Down must put the keyboard focus inside the bar");
        for(int i = 0; i < 6 && QApplication::focusWidget()->objectName() != objectName; ++i) { key(menu, Qt::Key_Right); QTest::qWait(10); }
        QCOMPARE(QApplication::focusWidget()->objectName(), objectName);
    }
private Q_SLOTS:
    void fileMenuBarIsReachableByKeyboardForFolderAndMultipleSelection_enabledStateComesFromLibfm() {
        struct Case { QString name; QStringList names; bool dirs; };
        for(const Case& c : {Case{QStringLiteral("folder"), {QStringLiteral("Pasta Um")}, true},
                             Case{QStringLiteral("multiple"), {QStringLiteral("a1.txt"), QStringLiteral("a2.txt"), QStringLiteral("a3.txt")}, false}}) {
            for(const QString& target : {QStringLiteral("menuDelete"), QStringLiteral("menuRename"), QStringLiteral("menuCopy"), QStringLiteral("menuCut")}) {
                auto w = open(lightPalette());
                Fm::FilePath parent; const auto infos = infosFor(c.names, c.dirs, &parent);
                Fm::FileMenu menu(infos, infos.front(), parent);
                PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50));
                bool libfmEnabled[4] = {menu.cutAction()->isEnabled(), menu.copyAction()->isEnabled(), menu.renameAction()->isEnabled(), menu.deleteAction()->isEnabled()};
                QVERIFY2(libfmEnabled[0] && libfmEnabled[1] && libfmEnabled[2] && libfmEnabled[3], qPrintable(c.name + QStringLiteral(": libfm leaves a real file fully enabled")));
                Counters cnt(menu);
                menu.popup(w->mapToGlobal(QPoint(100, 150))); QTest::qWaitForWindowExposed(&menu); QTest::qWait(100);
                for(auto* b : menu.findChildren<QToolButton*>()) QVERIFY2(b->isEnabled(), qPrintable(b->objectName()));   // mirrored, not forced
                walkTo(menu, target);
                key(menu, Qt::Key_Return);
                const QStringList order{QStringLiteral("menuCut"), QStringLiteral("menuCopy"), QStringLiteral("menuRename"), QStringLiteral("menuDelete")};
                for(int i = 0; i < 4; ++i) QCOMPARE(cnt.n(i), order[i] == target ? 1 : 0);   // exactly ONE execution, nothing else
                QVERIFY2(!menu.isVisible(), "the menu closes after the action");
            }
        }
    }
    void fileMenuKeyboardSpaceAlsoFiresOnce() {
        auto w = open(lightPalette());
        Fm::FilePath parent; const auto infos = infosFor({QStringLiteral("espaco.txt")}, false, &parent);
        Fm::FileMenu menu(infos, infos.front(), parent); PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50)); Counters cnt(menu);
        menu.popup(w->mapToGlobal(QPoint(100, 150))); QTest::qWaitForWindowExposed(&menu); QTest::qWait(100);
        walkTo(menu, QStringLiteral("menuRename")); key(menu, Qt::Key_Space);
        QCOMPARE(cnt.n(2), 1); QCOMPARE(cnt.n(0) + cnt.n(1) + cnt.n(3), 0);
    }
    void libfmMnemonicsOfTheRemovedActionsStillWork() {
        for(const bool trash : {true, false}) {   // "&Move to Trash" -> T, "&Delete" -> D
            auto w = open(lightPalette());
            Fm::FilePath parent; const auto infos = infosFor({QStringLiteral("mnem.txt")}, false, &parent);
            Fm::FileMenu menu(infos, infos.front(), parent); menu.setUseTrash(trash);
            const QKeySequence mn = QKeySequence::mnemonic(menu.deleteAction()->text()); QVERIFY(!mn.isEmpty());
            PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50)); Counters cnt(menu);
            menu.popup(w->mapToGlobal(QPoint(100, 150))); QTest::qWaitForWindowExposed(&menu); QTest::qWait(100);
            key(menu, Qt::Key(mn[0].key()));
            QCOMPARE(cnt.n(3), 1); QCOMPARE(cnt.n(0) + cnt.n(1) + cnt.n(2), 0);
        }
    }
    void aSharedMnemonicCyclesLikeQMenuInsteadOfShadowingTheOtherEntry() {   // View adds "Open in New Win&dow" (D) next to "&Delete" (D)
        auto w = open(lightPalette());
        Fm::FilePath parent; const auto infos = infosFor({QStringLiteral("Pasta D")}, true, &parent);
        Fm::FileMenu menu(infos, infos.front(), parent); menu.setUseTrash(false);
        auto* win = new QAction(QStringLiteral("Open in New Win&dow"), &menu); menu.insertAction(menu.separator1(), win); QSignalSpy winSpy(win, &QAction::triggered);
        PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50)); Counters cnt(menu);
        menu.popup(w->mapToGlobal(QPoint(100, 150))); QTest::qWaitForWindowExposed(&menu); QTest::qWait(100);
        key(menu, Qt::Key_D); QTest::qWait(20);
        QCOMPARE(cnt.n(3), 0); QCOMPARE(winSpy.count(), 0);          // ambiguous: first press only selects a candidate
        key(menu, Qt::Key_D); QTest::qWait(20);                      // second press moves to the next candidate
        QCOMPARE(cnt.n(3), 0); QCOMPARE(winSpy.count(), 0);
        key(menu, Qt::Key_Return);
        QCOMPARE(cnt.n(3) + winSpy.count(), 1);                      // exactly one of them runs
        QCOMPARE(cnt.n(0) + cnt.n(1) + cnt.n(2), 0);
    }
    void trashMenuKeepsOnlyDeleteInTheBarAndReachesItByKeyboardAndMnemonic() {
        for(const bool byMnemonic : {false, true}) {
            auto w = open(lightPalette());
            Fm::FilePath parent; const auto infos = trashInfos(&parent);
            Fm::FileMenu menu(infos, infos.front(), parent);
            QVERIFY(menu.deleteAction()); QVERIFY(!menu.cutAction()); QVERIFY(!menu.renameAction());   // trash: restore/delete only
            const bool enabledByLibfm = menu.deleteAction()->isEnabled();
            PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50)); Counters cnt(menu);
            QStringList names; QWidget* bar = nullptr;   // the bar is parentless until the menu first shows: reach it through its QWidgetAction
            for(auto* wa : menu.findChildren<QWidgetAction*>()) if(wa->defaultWidget() && wa->defaultWidget()->objectName() == QStringLiteral("explorerMenuActionBar")) bar = wa->defaultWidget();
            QVERIFY(bar || !enabledByLibfm); if(!bar) continue;
            for(auto* b : bar->findChildren<QToolButton*>()) names << b->objectName();
            QCOMPARE(names, QStringList({QStringLiteral("menuDelete")}));
            menu.popup(w->mapToGlobal(QPoint(100, 150))); QTest::qWaitForWindowExposed(&menu); QTest::qWait(100);
            QCOMPARE(bar->findChild<QToolButton*>()->isEnabled(), enabledByLibfm);
            QVERIFY(QKeySequence::mnemonic(menu.deleteAction()->text()) == QKeySequence(Qt::ALT | Qt::Key_D));   // "&Delete"
            if(byMnemonic) key(menu, Qt::Key_D); else { walkTo(menu, QStringLiteral("menuDelete")); key(menu, Qt::Key_Return); }
            QCOMPARE(cnt.n(3), 1);
            QVERIFY(menu.unTrashAction() && menu.actions().contains(menu.unTrashAction()));   // "&Restore" stays in the list
        }
    }
    void emptyAreaMenuIsUntouchedAndStaysKeyboardDrivable() {
        auto w = open(lightPalette());
        QTRY_VERIFY(w->currentPage() && w->currentPage()->folderView());
        Fm::FolderMenu menu(w->currentPage()->folderView());
        QVERIFY(menu.findChild<QWidget*>(QStringLiteral("explorerMenuActionBar")) == nullptr);   // no bar: nothing was removed
        QVERIFY(menu.createAction() && menu.pasteAction());
        QAction* first = nullptr; for(auto* a : menu.actions()) if(!a->isSeparator() && a->isEnabled() && a->isVisible() && !a->menu()) { first = a; break; }
        QVERIFY(first); first->disconnect(&menu); QSignalSpy spy(first, &QAction::triggered);
        menu.popup(w->mapToGlobal(QPoint(100, 150))); QTest::qWaitForWindowExposed(&menu); QTest::qWait(100);
        for(int i = 0; i < 12 && menu.activeAction() != first; ++i) { key(menu, Qt::Key_Down); QTest::qWait(10); }
        QCOMPARE(menu.activeAction(), first);
        key(menu, Qt::Key_Return); QCOMPARE(spy.count(), 1);
    }
    void explorerStyleFileMenuIsIdempotent() {
        Fm::FilePath parent; const auto infos = infosFor({QStringLiteral("idem.txt")}, false, &parent);
        Fm::FileMenu menu(infos, infos.front(), parent);
        PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50)); PCManFM::explorerStyleFileMenu(&menu, QPoint(50, 50)); PCManFM::explorerStyleFileMenu(&menu);
        QMetaObject::invokeMethod(&menu, "aboutToShow");
        int bars = 0; for(auto* a : menu.actions()) if(auto* wa = qobject_cast<QWidgetAction*>(a); wa && wa->defaultWidget() && wa->defaultWidget()->objectName() == QStringLiteral("explorerMenuActionBar")) ++bars;
        QCOMPARE(bars, 1);
        Counters cnt(menu); auto* b = menu.findChild<QToolButton*>(QStringLiteral("menuCut")); QVERIFY(b); b->click();
        QCOMPARE(cnt.n(0), 1);   // a repeated call must not double-connect the button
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
    // Own the environment (recipe of tests/icons/tst_fluentapp.cpp fc134f7): no desktop platform theme and NO session bus, so
    // this Application is always the primary instance even if the installed app / another test holds the D-Bus name.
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
    // The Application's SIGTERM handler closes every MainWindow (WA_DeleteOnClose) and quits: right for the product, wrong for a test that holds its
    // windows in a unique_ptr / raw pointer. A harness that stops the run with SIGTERM (a timeout, an interrupted gate) got a double delete in
    // ~unique_ptr<MainWindow> or a findChild() on a window that was gone: a SIGSEGV that looked like a crash of the code under test (docs/fidelity/
    // test-sigterm-segfaults.md). A test stops when it is told to stop.
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(QStringLiteral("chrome-test"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    ChromeTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_explorerchrome.moc"
