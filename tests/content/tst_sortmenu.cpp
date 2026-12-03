// SPDX-License-Identifier: GPL-2.0-or-later
// Debug 6 (QA2 V1): the Classificar menu marks the active column AND the active direction (Crescente / Decrescente) with the same mark, and the
// marks move when the user clicks. Pixels of the real popup, light and dark, left-to-right and right-to-left, at DPR 1 / 1.5 / 2 (QT_SCALE_FACTOR).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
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
            QVERIFY2(!markBox(menu, img, desc).isEmpty(), "Decrescente is marked after the click");
            QVERIFY2(markBox(menu, img, asc).isEmpty(), "Crescente is not");
            QVERIFY2(!markBox(menu, img, byName).isEmpty(), "the column mark stays");
        });
        if(QTest::currentTestFailed()) return;

        // another column: its mark appears, the old one goes, the direction is kept
        byDate->trigger();
        QTRY_COMPARE(int(page->sortColumn()), int(Fm::FolderModel::ColumnFileMTime));
        withSortMenu(w.get(), [&](QMenu* menu, const QImage& img) {
            QVERIFY2(!markBox(menu, img, byDate).isEmpty(), "the new column is marked");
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
