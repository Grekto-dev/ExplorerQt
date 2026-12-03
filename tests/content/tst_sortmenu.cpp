// SPDX-License-Identifier: GPL-2.0-or-later
// Debug 6 (QA2 V1) + w45: the Classificar menu marks the active column AND the active direction (Crescente / Decrescente) with the same mark, a DOT as
// on the Windows 11 VM (measured on the dark Classificar menu of the Lixeira, 100 %: a 6 x 6 px box holding a circle of diameter 5, its left edge 18 px
// inside the menu's inner left edge = 19 px from the outer edge, vertically centred on the row, colour = the secondary text colour: white 77.2 % in dark,
// black 62 % in light), and the marks move when the user clicks. Pixels of the real popup, light and dark, left-to-right (dot on the left) and
// right-to-left (mirrored), at DPR 1 / 1.5 / 2 (QT_SCALE_FACTOR). The non-exclusive rows of the menu (Pastas primeiro ...) are not touched.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "preferencesdialog.h"
#include <QComboBox>
#include <QPainter>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QAction>
#include <QImage>
#include <QMenu>
#include <QScreen>
#include <QTemporaryDir>
#include <QToolButton>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QPalette paletteFor(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : QColor(Qt::black));
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white));
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : QColor(Qt::black));
    return p;
}
}   // namespace

class SortMenuTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_{u"/dev/shm/sm-XXXXXX"_s};
    using WinPtr = std::unique_ptr<MainWindow>;
    int shotCount_ = 0;

    struct Marks { QRect column, direction; QRect otherColumn, otherDirection; };

    static double dpr() { return QGuiApplication::primaryScreen()->devicePixelRatio(); }
    static QAction* act(MainWindow* w, const char* name) { return w->findChild<QAction*>(QString::fromLatin1(name)); }

    // device-pixel box of what the row draws in its leading strip (the side the mark is on) beyond the row's own background
    QRect markBox(QMenu* menu, const QImage& img, QAction* a) {
        const QRect row = menu->actionGeometry(a);
        const double d = dpr();
        const bool rtl = menu->layoutDirection() == Qt::RightToLeft;
        const int stripW = 26;   // logical px: icon / mark column
        const int y0 = qRound((row.top() + 3) * d), y1 = qRound((row.bottom() - 3) * d);
        const int x0 = rtl ? qRound((row.right() - stripW) * d) : qRound((row.left() + 3) * d);
        const int x1 = rtl ? qRound((row.right() - 3) * d) : qRound((row.left() + stripW) * d);
        const QColor bg = img.pixelColor(qRound((row.center().x()) * d), y0);   // between the text lines of the row: its own background... use the strip's corner instead
        Q_UNUSED(bg)
        const QColor ref = img.pixelColor(x0, y0);
        int bx0 = 1 << 30, by0 = 1 << 30, bx1 = -1, by1 = -1;
        for(int y = y0; y <= y1; ++y)
            for(int x = x0; x <= x1; ++x) {
                const QColor c = img.pixelColor(x, y);
                if(qAbs(c.red() - ref.red()) > 40 || qAbs(c.green() - ref.green()) > 40 || qAbs(c.blue() - ref.blue()) > 40) { bx0 = qMin(bx0, x); by0 = qMin(by0, y); bx1 = qMax(bx1, x); by1 = qMax(by1, y); }
            }
        return bx1 < 0 ? QRect() : QRect(QPoint(bx0, by0), QPoint(bx1, by1));
    }
    // The dot of a row against the Windows one. "" = it is there and it is that dot; otherwise what is wrong. `expectMark` false: the row has none.
    QString dotProblems(QMenu* menu, const QImage& img, QAction* a, bool dark, bool rtl, bool expectMark) {
        const QRect box = markBox(menu, img, a);
        if(!expectMark) return box.isEmpty() ? QString() : u"a mark where none is expected (%1x%2 at %3,%4)"_s.arg(box.width()).arg(box.height()).arg(box.x()).arg(box.y());
        if(box.isEmpty()) return u"no mark"_s;
        const double d = dpr();
        const QRect row = menu->actionGeometry(a);
        const auto near = [&](double got, double want, double tol) { return qAbs(got - want) <= tol; };
        // 6 x 6 logical px (5 of ink + the anti-aliased rim): at DPR 1 exactly 6 x 6, at 1.5 / 2 within a device pixel of 6 * dpr
        // (the circle itself is 5 logical px: at 100 % it straddles pixel boundaries and the box is 6 x 6, at 200 % it can sit on them and be 10 x 10)
        const bool sizeOk = d == 1 ? (box.width() == 6 && box.height() == 6)
                                   : (box.width() >= qFloor(5 * d) && box.width() <= qCeil(6 * d) && box.height() >= qFloor(5 * d) && box.height() <= qCeil(6 * d));
        if(!sizeOk) return u"the mark is %1x%2 device px, the Windows dot is 6 x 6 logical px (5 of ink)"_s.arg(box.width()).arg(box.height());
        // 18 px inside the inner edge + the 1 px frame = 19 logical px from the outer edge of the popup (mirrored in right-to-left)
        const double edge = rtl ? img.width() - (box.right() + 1) : box.left();
        if(!near(edge, 19 * d, d > 1 ? 1.5 : 0)) return u"the dot sits %1 device px from the popup's %2 edge, the Windows one %3"_s.arg(edge).arg(rtl ? u"right"_s : u"left"_s).arg(19 * d);
        const double centreY = box.top() + box.height() / 2.0, rowY = (row.top() + row.height() / 2.0) * d;
        if(!near(centreY, rowY, d > 1 ? 1.5 : 1.0)) return u"the dot is centred at y=%1, its row at y=%2"_s.arg(centreY).arg(rowY);
        // the picture: a circle of diameter 5 logical px centred in the box, filled with the text colour at 77.2 % / 62 %
        const QColor ink = dark ? QColor(255, 255, 255) : QColor(0, 0, 0);
        const double alpha = dark ? 0.772 : 0.62;
        const int x0 = rtl ? qRound((row.right() - 26) * d) : qRound((row.left() + 3) * d), y0 = qRound((row.top() + 3) * d);
        const QColor bg = img.pixelColor(x0, y0);
        const double cx = box.left() + box.width() / 2.0, cy = box.top() + box.height() / 2.0, r = 2.5 * d;
        const int tol = d > 1 ? 26 : qRound(0.04 * qAbs(ink.red() - bg.red()));   // the rim pixels: the style's coverage vs 8 x 8 supersampling, <= 4 % of the colour span at 100 %
        int worst = 0;
        QPoint worstAt;
        for(int y = box.top() - 1; y <= box.bottom() + 1; ++y)
            for(int x = box.left() - 1; x <= box.right() + 1; ++x) {
                int in = 0;
                for(int sy = 0; sy < 8; ++sy) for(int sx = 0; sx < 8; ++sx) { const double px = x + (sx + 0.5) / 8 - cx, py = y + (sy + 0.5) / 8 - cy; in += px * px + py * py <= r * r; }
                const double cov = in / 64.0 * alpha;
                const QColor got = img.pixelColor(x, y);
                const int dr = qAbs(got.red() - qRound(bg.red() + (ink.red() - bg.red()) * cov)), dg = qAbs(got.green() - qRound(bg.green() + (ink.green() - bg.green()) * cov)),
                          db = qAbs(got.blue() - qRound(bg.blue() + (ink.blue() - bg.blue()) * cov));
                if(qMax(dr, qMax(dg, db)) > worst) { worst = qMax(dr, qMax(dg, db)); worstAt = QPoint(x, y); }
            }
        if(worst > tol) return u"the dot's pixels differ from a circle of diameter 5 in the text colour at %1 %: worst %2 at %3,%4 (tolerance %5)"_s.arg(alpha * 100).arg(worst).arg(worstAt.x()).arg(worstAt.y()).arg(tol);
        // the middle of the dot is the Windows colour (dark: 207 on 44; light: 95 on 249)
        const QColor mid = img.pixelColor(qRound(cx), qRound(cy));
        const int want = qRound(bg.red() + (ink.red() - bg.red()) * alpha);
        if(qAbs(mid.red() - want) > (d > 1 ? 10 : 4)) return u"the middle of the dot is %1, the Windows colour %2"_s.arg(mid.red()).arg(want);
        return QString();
    }
    // opens the Classificar popup of `w`, hands the grabbed image to `body`, closes it
    template <class F> void withSortMenu(MainWindow* w, F body) {
        auto* button = w->findChild<QToolButton*>(u"explorerSort"_s);
        QVERIFY(button && button->menu());
        QMenu* menu = button->menu();
        menu->popup(button->mapToGlobal(QPoint(0, button->height())));
        QTRY_VERIFY(menu->isVisible());
        menu->setActiveAction(nullptr);
        QTest::qWait(150);
        const QImage img = menu->grab().toImage().convertToFormat(QImage::Format_RGB32);
        if(const QString dir = qEnvironmentVariable("SORTMENU_SHOTS"); !dir.isEmpty()) img.save(dir + u"/menu-"_s + QString::number(shotCount_++) + u".png"_s);
        body(menu, img);
        menu->close();
        QTRY_VERIFY(!menu->isVisible());
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(fixture_.isValid()); QFile f(fixture_.path() + u"/a.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); }
    void cleanup() { QApplication::setLayoutDirection(Qt::LeftToRight); QApplication::setPalette(paletteFor(false)); }

    // Debug 6 (QA2 V4): no access-key underline in a menu until a key is pressed in it (Windows draws it only once the keyboard drives the menu)
    void menusShowNoMnemonicUnderlineUntilAKeyIsPressed() {
        WinPtr w(new MainWindow(Fm::FilePath::fromLocalPath(fixture_.path().toUtf8().constData())));
        w->resize(1104, 642);
        w->show();
        QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(400);
        auto* button = w->findChild<QToolButton*>(u"explorerSort"_s);
        QVERIFY(button && button->menu());
        QMenu* menu = button->menu();
        QStringList original;
        for(QAction* a : menu->actions()) original << a->text();
        QVERIFY2(std::any_of(original.begin(), original.end(), [](const QString& t) { return t.contains(u'&'); }), "the menu has mnemonics to hide");
        const auto grabOpen = [&]() -> QImage {
            menu->popup(button->mapToGlobal(QPoint(0, button->height())));
            QTest::qWaitFor([&] { return menu->isVisible(); }, 5000);
            menu->setActiveAction(nullptr);
            QTest::qWait(150);
            return menu->grab().toImage();
        };
        // the reference: the same menu with the ampersands removed (nothing to underline)
        for(QAction* a : menu->actions()) { QString t = a->text(); t.remove(u'&'); a->setText(t); }
        const QImage plain = grabOpen();
        menu->close();
        for(int i = 0; i < menu->actions().size(); ++i) menu->actions().at(i)->setText(original.at(i));
        QTRY_VERIFY(!menu->isVisible());
        const QImage fresh = grabOpen();
        QVERIFY2(fresh == plain, "a freshly opened menu draws no underline");
        QTest::keyClick(menu, Qt::Key_Down);
        QTest::qWait(150);
        QVERIFY2(menu->grab().toImage() != plain, "after a key press the access keys are underlined");
        menu->close();
        QTRY_VERIFY(!menu->isVisible());
        QVERIFY2(grabOpen() == plain, "closing the menu hides them again");
        menu->close();
    }

    // Debug 6 (QA2 V3): in a right-to-left layout the icon-size combos read "48 x 48", not "x 48 48"
    void theIconSizeComboOfAnRtlPreferencesWindowKeepsItsDigitsInOrder() {
        QApplication::setLayoutDirection(Qt::RightToLeft);
        PreferencesDialog dialog(QStringLiteral("display"));
        auto* combo = dialog.findChild<QComboBox*>(QStringLiteral("bigIconSize"));
        QVERIFY(combo && combo->count() > 0);
        const auto render = [](const QString& text, Qt::LayoutDirection direction) {
            QImage image(200, 30, QImage::Format_RGB32);
            image.fill(Qt::white);
            QPainter painter(&image);
            painter.setLayoutDirection(direction);
            painter.setPen(Qt::black);
            painter.drawText(QRect(0, 0, 200, 30), (direction == Qt::RightToLeft ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter, text);   // both end at the right edge (Qt mirrors the left of an RTL line)
            // the ink only: Qt mirrors the alignment of a right-to-left line, the order of the glyphs is what is compared
            int x0 = image.width(), x1 = -1;
            for(int y = 0; y < image.height(); ++y)
                for(int x = 0; x < image.width(); ++x)
                    if(image.pixel(x, y) != qRgb(255, 255, 255)) { x0 = qMin(x0, x); x1 = qMax(x1, x); }
            return x1 < 0 ? QImage() : image.copy(QRect(x0, 0, x1 - x0 + 1, image.height()));
        };
        for(int i = 0; i < combo->count(); ++i) {
            const QString text = combo->itemText(i);
            const int size = combo->itemData(i).toInt();
            QVERIFY(size > 0);
            const QImage shown = render(text, Qt::RightToLeft);
            const QImage expected = render(QStringLiteral("%1 x %1").arg(size), Qt::LeftToRight);   // the order a reader expects
            if(const QString dir = qEnvironmentVariable("SORTMENU_SHOTS"); !dir.isEmpty() && i == 0) { shown.save(dir + u"/rtl-size-shown.png"_s); expected.save(dir + u"/rtl-size-expected.png"_s); }
            QVERIFY2(shown == expected, qPrintable(u"'%1' does not read as %2 x %2"_s.arg(text).arg(size)));
        }
        // a left-to-right session keeps the plain text
        QApplication::setLayoutDirection(Qt::LeftToRight);
        PreferencesDialog ltr(QStringLiteral("display"));
        auto* plain = ltr.findChild<QComboBox*>(QStringLiteral("bigIconSize"));
        QVERIFY(plain && plain->count() > 0);
        QCOMPARE(plain->itemText(0), QStringLiteral("%1 x %1").arg(plain->itemData(0).toInt()));
    }

    void theActiveColumnAndTheActiveDirectionAreMarkedAndTheMarksMove_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<bool>("rtl");
        QTest::newRow("light") << false << false;
        QTest::newRow("dark") << true << false;
        QTest::newRow("light rtl") << false << true;
        QTest::newRow("dark rtl") << true << true;
    }
    void theActiveColumnAndTheActiveDirectionAreMarkedAndTheMarksMove() {
        QFETCH(bool, dark);
        QFETCH(bool, rtl);
        QApplication::setLayoutDirection(rtl ? Qt::RightToLeft : Qt::LeftToRight);
        QApplication::setPalette(paletteFor(dark));
        WinPtr w(new MainWindow(Fm::FilePath::fromLocalPath(fixture_.path().toUtf8().constData())));
        w->resize(1104, 642);
        w->show();
        QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(400);
        QAction *byName = act(w.get(), "actionByFileName"), *byDate = act(w.get(), "actionByMTime"), *asc = act(w.get(), "actionAscending"), *desc = act(w.get(), "actionDescending");
        QVERIFY(byName && byDate && asc && desc);
        TabPage* page = w->currentPage();
        QVERIFY(page);
        page->sort(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder);
        QTRY_VERIFY(byName->isChecked() && asc->isChecked());

        QRect nameMark, ascMark;
        withSortMenu(w.get(), [&](QMenu* menu, const QImage& img) {
            nameMark = markBox(menu, img, byName);
            ascMark = markBox(menu, img, asc);
            QVERIFY2(!nameMark.isEmpty(), "the active column has a mark");
            QVERIFY2(!ascMark.isEmpty(), "the active direction (Crescente) has a mark");
            QVERIFY2(markBox(menu, img, byDate).isEmpty(), "an inactive column has none");
            QVERIFY2(markBox(menu, img, desc).isEmpty(), "the inactive direction (Decrescente) has none");
            // and the mark is the Windows dot
            QVERIFY2(dotProblems(menu, img, byName, dark, rtl, true).isEmpty(), qPrintable(u"column: "_s + dotProblems(menu, img, byName, dark, rtl, true)));
            QVERIFY2(dotProblems(menu, img, asc, dark, rtl, true).isEmpty(), qPrintable(u"direction: "_s + dotProblems(menu, img, asc, dark, rtl, true)));
            QVERIFY2(dotProblems(menu, img, byDate, dark, rtl, false).isEmpty(), "an inactive column row has nothing");
            QVERIFY2(dotProblems(menu, img, desc, dark, rtl, false).isEmpty(), "an inactive direction row has nothing");
            // the same mark: same size, and drawn in the same column of the row
            QVERIFY2(qAbs(nameMark.width() - ascMark.width()) <= 1 && qAbs(nameMark.height() - ascMark.height()) <= 1,
                     qPrintable(u"column mark %1x%2, direction mark %3x%4"_s.arg(nameMark.width()).arg(nameMark.height()).arg(ascMark.width()).arg(ascMark.height())));
            QVERIFY2(qAbs(nameMark.x() - ascMark.x()) <= 1, qPrintable(u"x %1 vs %2"_s.arg(nameMark.x()).arg(ascMark.x())));
        });
        if(QTest::currentTestFailed()) return;

        // Decrescente: the direction mark moves, the column mark stays
        desc->trigger();
        QTRY_COMPARE(page->sortOrder(), Qt::DescendingOrder);
        withSortMenu(w.get(), [&](QMenu* menu, const QImage& img) {
            QVERIFY2(dotProblems(menu, img, desc, dark, rtl, true).isEmpty(), qPrintable(u"Decrescente after the click: "_s + dotProblems(menu, img, desc, dark, rtl, true)));
            QVERIFY2(markBox(menu, img, asc).isEmpty(), "Crescente is not");
            QVERIFY2(!markBox(menu, img, byName).isEmpty(), "the column mark stays");
        });
        if(QTest::currentTestFailed()) return;

        // another column: its mark appears, the old one goes, the direction is kept
        byDate->trigger();
        QTRY_COMPARE(int(page->sortColumn()), int(Fm::FolderModel::ColumnFileMTime));
        withSortMenu(w.get(), [&](QMenu* menu, const QImage& img) {
            QVERIFY2(dotProblems(menu, img, byDate, dark, rtl, true).isEmpty(), qPrintable(u"the new column: "_s + dotProblems(menu, img, byDate, dark, rtl, true)));
            QVERIFY2(markBox(menu, img, byName).isEmpty(), "the old column is not");
            QVERIFY2(!markBox(menu, img, desc).isEmpty(), "the direction is kept");
        });
        QVERIFY2(w->currentPage()->sortOrder() == Qt::DescendingOrder, "the click on a column kept the direction");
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
    app.settings().load(u"sort-menu-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    SortMenuTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_sortmenu.moc"
