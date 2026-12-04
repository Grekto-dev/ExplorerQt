// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 8 / wave 4 (polish-bars): (1) the group divider of the navigation pane follows the pane width, (2) the glyphs of the bars sit
// on the vertical centre measured on Windows 11 (docs/fidelity/bars-alignment.md). Run at DPR 1 / 1.5 / 2 and with both icon sets.
#include "appcatalogue.h"
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "exploreranimation.h"
#include "explorerstyle_nav.h"
#include "explorericons.h"
#include "explorertokens.h"
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QImage>
#include <QPalette>
#include <QScopeGuard>
#include <QSplitter>
#include <QTemporaryDir>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>
#include <QTimer>
#include <cmath>
#include <QTreeView>

using namespace PCManFM;

namespace {
Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
double dpr() { return qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble(); }
int dev(double logical) { return qRound(logical * dpr()); }
bool near(int a, int b, int tol = 1) { return qAbs(a - b) <= tol; }
struct GlyphMeasure { QRectF box; double soft = 0; QColor peak; int textLeft = -1; };   // wave 19: device px of a command glyph cluster; textLeft = first column of the next cluster (-1 if none)

void setScheme(bool dark) {
    QPalette p = QApplication::palette();
    if(dark) {
        p.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); p.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); p.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
    } else {
        p.setColor(QPalette::Window, QColor(0xf3, 0xf3, 0xf3)); p.setColor(QPalette::WindowText, QColor(0x1b, 0x1b, 0x1b));
        p.setColor(QPalette::Base, Qt::white); p.setColor(QPalette::Text, QColor(0x1b, 0x1b, 0x1b));
    }
    QApplication::setPalette(p);
    ExplorerIcons::installTheme();
}
}

class BarsTest : public QObject {
    Q_OBJECT
    QPalette original_;

    static QTreeView* navTree(MainWindow& w) { auto* pane = w.findChild<Fm::SidePane*>(); return pane ? explorerNavTree(pane) : nullptr; }
    static QModelIndex findRow(QTreeView* v, const QString& text) {
        QModelIndex found;
        std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& parent) {
            for(int r = 0; r < v->model()->rowCount(parent); ++r) {
                const QModelIndex i = v->model()->index(r, 0, parent);
                if(!found.isValid() && i.data().toString() == text) found = i;
                walk(i);
            }
        };
        walk(QModelIndex());
        return found;
    }
    static void show(MainWindow& w) {
        w.resize(1104, 642); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.activateWindow(); QTest::qWait(80);
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(30);
    }
    // Horizontal extent [first, last] (device px, inclusive) of `colour` on the divider row of "Este Computador" in a grab of the tree.
    struct Run { int row = -1, first = -1, last = -1, imageWidth = 0; };   // imageWidth: device px of the viewport grab (= the pane's useful columns)
    static Run dividerRun(QTreeView* tree, const QColor& colour, const QString& rowText = QStringLiteral("Este Computador")) {
        const QModelIndex pc = findRow(tree, rowText);
        Run run; if(!pc.isValid()) return run;
        const QRect r = tree->visualRect(pc);
        const QImage img = tree->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
        run.imageWidth = img.width();
        const int y0 = dev(r.top()), y1 = dev(r.top() + kExplorerNavDividerExtra);
        for(int y = y0; y < y1 && y < img.height(); ++y) {
            int first = -1, last = -1;
            for(int x = 0; x < img.width(); ++x) if(QColor(img.pixel(x, y)) == colour) { if(first < 0) first = x; last = x; }
            if(first >= 0 && last - first > 20) { run.row = y; run.first = first; run.last = last; break; }
        }
        return run;
    }

private Q_SLOTS:
    void initTestCase() {
        original_ = QApplication::palette(); QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        const QString home = qEnvironmentVariable("HOME");
        for(const char* n : {"Downloads", "Documents", "Pictures", "Music", "Videos", "Desktop"}) QDir().mkpath(home + QLatin1Char('/') + QString::fromLatin1(n));
    }
    void cleanup() {
        for(QWidget* t : QApplication::topLevelWidgets()) if(qobject_cast<MainWindow*>(t)) { t->close(); t->deleteLater(); }
        QTest::qWait(30);
        QApplication::setPalette(original_);
    }

    // Item 1 (+ wave 7 item G, + wave 11 item J). The 1 px group divider starts kExplorerNavDividerLeft (10 px, Windows measured) right of the
    // pane edge and follows the pane width. History of the right inset: 28 px measured on Windows -> 0 (wave 5, the line to the edge) -> back to
    // 28 (wave 7) -> wave 11, the user's third word: "2 igual ao 1", the right inset EQUALS the left one (10 px: the last column is
    // `pane width - 11`, 10 free columns on both sides, at every width and DPR; it still grows with the pane).
    // Colour #d6d6d6 light / #383838 dark.
    void groupDividerFollowsThePaneWidth_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false; QTest::newRow("dark") << true;
    }
    void groupDividerFollowsThePaneWidth() {
        QFETCH(bool, dark);
        setScheme(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid()); QVERIFY(QDir(fx.path()).mkdir(QStringLiteral("sub")));
        MainWindow w(fp(fx.path()));
        auto* tree = navTree(w); QVERIFY(tree);
        show(w);
        auto* split = w.findChild<QSplitter*>(QStringLiteral("splitter")); QVERIFY(split);
        const QColor colour = explorerNavTokens(dark).divider;
        QCOMPARE(kExplorerNavDividerRight, kExplorerNavDividerLeft);   // the single constant: the right inset IS the left inset (user, wave 11)
        for(const int paneW : {158, 258, 358, 458}) {
            split->setSizes({paneW, split->width() - split->handleWidth() - paneW});
            QTest::qWait(120);
            QCOMPARE(tree->width(), paneW);
            QVERIFY2(!tree->verticalScrollBar()->isVisible(), "the fixture must not need a scroll bar here");
            const Run run = dividerRun(tree, colour);
            const QByteArray tag = QByteArray("pane ") + QByteArray::number(paneW) + (dark ? " dark" : " light");
            QVERIFY2(run.row >= 0, tag.constData());
            QVERIFY2(near(run.first, dev(10)), qPrintable(QStringLiteral("%1: first %2 want %3").arg(QString::fromLatin1(tag)).arg(run.first).arg(dev(10))));
            // the last column of the line is the one 28 logical px before the pane's right edge (width - 11: 10 free columns, as at the left), not the edge
            QCOMPARE(run.imageWidth, dev(paneW));
            QVERIFY2(near(run.last, dev(paneW - 10) - 1), qPrintable(QStringLiteral("%1: last %2 want %3 (width - 11: 10 free columns, as at the left)").arg(QString::fromLatin1(tag)).arg(run.last).arg(dev(paneW - 10) - 1)));
            // wave 11: the free space at the right of the line equals the free space at its left (both 10 logical px), at every width
            QVERIFY2(near(run.imageWidth - 1 - run.last, run.first), qPrintable(QStringLiteral("%1: %2 free columns at the right, %3 at the left").arg(QString::fromLatin1(tag)).arg(run.imageWidth - 1 - run.last).arg(run.first)));
        }
    }
    // Wave 6, item 1. Windows paints a SECOND divider after Início/Galeria/OneDrive, above the pinned folders (VM: same colour, same 10 px left
    // inset, same 33 px gap, line at +16 of the gap; .state/p8/polish-ref/full/nav-*-w0-default.png y=294 and y=614). The app has no Galeria/OneDrive,
    // so it sits between Início and the first pinned folder (Downloads here) and obeys the same right inset (kExplorerNavDividerRight = kExplorerNavDividerLeft = 10: ends at width - 11).
    void firstGroupDividerSitsBetweenInicioAndThePinnedFolders_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false; QTest::newRow("dark") << true;
    }
    void firstGroupDividerSitsBetweenInicioAndThePinnedFolders() {
        QFETCH(bool, dark);
        setScheme(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        auto* tree = navTree(w); QVERIFY(tree);
        show(w);
        auto* split = w.findChild<QSplitter*>(QStringLiteral("splitter")); QVERIFY(split);
        const QColor colour = explorerNavTokens(dark).divider;
        const QModelIndex home = findRow(tree, QStringLiteral("Início")), dl = findRow(tree, QStringLiteral("Downloads")), doc = findRow(tree, QStringLiteral("Documentos"));
        QVERIFY(home.isValid() && dl.isValid() && doc.isValid());
        // geometry: Início -> Downloads is a 32 + 26 = 58 px pitch since wave 47 (the owner asked for Início 7 px lower while the divider and the
        // folders stayed: .state/p8/w47/inicio-{hoje,quero}.png; it was the 65 px = 32 + 33 pitch of the divider above Este Computador, which keeps 65),
        // and ordinary rows keep 32
        QCOMPARE(tree->visualRect(dl).bottom() - tree->visualRect(home).bottom(), kExplorerNavItemHeight + 26);
        QCOMPARE(tree->visualRect(doc).bottom() - tree->visualRect(dl).bottom(), kExplorerNavItemHeight);
        for(const int paneW : {158, 258}) {
            split->setSizes({paneW, split->width() - split->handleWidth() - paneW});
            QTest::qWait(120);
            QVERIFY2(!tree->verticalScrollBar()->isVisible(), "the fixture must not need a scroll bar here");
            const Run run = dividerRun(tree, colour, QStringLiteral("Downloads"));
            const QByteArray tag = QByteArray("pane ") + QByteArray::number(paneW) + (dark ? " dark" : " light");
            QVERIFY2(run.row >= 0, tag.constData());
            QCOMPARE(run.row, dev(tree->visualRect(dl).top() + 9));     // 17 px above Downloads' 32 px, the same distance as above Este Computador (top + 16 of 33): y 54 of the pane
            QVERIFY2(near(run.first, dev(10)), qPrintable(QStringLiteral("%1: first %2 want %3").arg(QString::fromLatin1(tag)).arg(run.first).arg(dev(10))));
            QVERIFY2(near(run.last, dev(paneW - 10) - 1), qPrintable(QStringLiteral("%1: last %2 want %3 (width - 11: 10 free columns, as at the left)").arg(QString::fromLatin1(tag)).arg(run.last).arg(dev(paneW - 10) - 1)));
            QVERIFY2(near(run.imageWidth - 1 - run.last, run.first), qPrintable(QStringLiteral("%1: %2 free columns at the right, %3 at the left").arg(QString::fromLatin1(tag)).arg(run.imageWidth - 1 - run.last).arg(run.first)));
            // no divider inside the group: neither above the other pinned folders nor above Início
            QCOMPARE(dividerRun(tree, colour, QStringLiteral("Documentos")).row, -1);
            QCOMPARE(dividerRun(tree, colour, QStringLiteral("Início")).row, -1);
            // and the one of Este Computador is still there
            QVERIFY(dividerRun(tree, colour).row >= 0);
        }
    }
    // An odd width (a fractional device width at 150 %): still width - 11 (10 free columns), to the device pixel.
    void groupDividerKeepsTheSymmetricRightInsetOfAnOddPane() {
        setScheme(false);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        auto* tree = navTree(w); QVERIFY(tree);
        show(w);
        auto* split = w.findChild<QSplitter*>(QStringLiteral("splitter")); QVERIFY(split);
        const QColor colour = explorerNavTokens(false).divider;
        for(const int paneW : {201, 257, 333}) {
            split->setSizes({paneW, split->width() - split->handleWidth() - paneW});
            QTest::qWait(120);
            QCOMPARE(tree->width(), paneW);
            const Run run = dividerRun(tree, colour);
            QVERIFY2(run.row >= 0, qPrintable(QString::number(paneW)));
            QVERIFY2(near(run.last, dev(paneW - 10) - 1, dpr() == 1.0 ? 0 : 1), qPrintable(QStringLiteral("pane %1: last %2 of %3 columns, want %4").arg(paneW).arg(run.last).arg(run.imageWidth).arg(dev(paneW - 10) - 1)));
            QVERIFY2(near(run.imageWidth - 1 - run.last, run.first), qPrintable(QStringLiteral("pane %1: %2 free columns at the right, %3 at the left").arg(paneW).arg(run.imageWidth - 1 - run.last).arg(run.first)));
        }
    }
    // With a vertical scroll bar the pane's useful columns end where the bar starts: the line keeps its 10 px inset from THAT edge and never
    // paints under the bar.
    void groupDividerStopsBeforeAVisibleScrollBar() {
        setScheme(false);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        auto* tree = navTree(w); QVERIFY(tree);
        show(w);
        tree->expandAll();
        tree->setMaximumHeight(110);   // far fewer rows than the tree has: the bar must appear
        auto* split = w.findChild<QSplitter*>(QStringLiteral("splitter")); QVERIFY(split);
        split->setSizes({258, split->width() - split->handleWidth() - 258});
        QTest::qWait(150);
        QVERIFY2(tree->verticalScrollBar()->isVisible(), "the fixture must show the scroll bar");
        tree->scrollTo(findRow(tree, QStringLiteral("Este Computador")), QAbstractItemView::PositionAtCenter);
        QTest::qWait(60);
        const int barLeft = tree->verticalScrollBar()->mapTo(tree, QPoint(0, 0)).x();   // the bar lives in a container: map it into the tree's own coordinates
        const Run run = dividerRun(tree, explorerNavTokens(false).divider);
        QVERIFY(run.row >= 0);
        QCOMPARE(run.imageWidth, dev(tree->viewport()->width()));
        QVERIFY2(near(run.last, dev(tree->viewport()->width() - 10) - 1), qPrintable(QStringLiteral("last %1 of %2 (viewport - 11 wanted)").arg(run.last).arg(run.imageWidth)));
        QVERIFY2(near(run.imageWidth - 1 - run.last, run.first), qPrintable(QStringLiteral("%1 free columns at the right of the viewport, %2 at the left").arg(run.imageWidth - 1 - run.last).arg(run.first)));
        QVERIFY2(barLeft >= tree->viewport()->width() - 1 && barLeft < tree->width(), "the bar sits at the right of the viewport");
        QVERIFY2(run.last < dev(barLeft), qPrintable(QStringLiteral("the line must end before the scroll bar: last %1, bar left %2 px, viewport %3, tree %4").arg(run.last).arg(dev(barLeft)).arg(tree->viewport()->width()).arg(tree->width())));
    }

    // Wave 7, item H1. "Excluir" of the command bar owns the glyph of the ACTIVE icon set (Fluent or clean, light/dark): applying the
    // settings (OK / Aplicar in the Options) rebuilt it from the system theme ("user-trash" / "edit-delete", the blue bin). The pixels of
    // the button's icon, and the icon the action carries, must be exactly what they were before, with the trash switch on AND off.
    static QImage paintIcon(const QIcon& icon, int side) {
        QImage image(QSize(qRound(side * dpr()), qRound(side * dpr())), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr());
        image.fill(Qt::transparent);
        QPainter painter(&image);
        icon.paint(&painter, QRect(0, 0, side, side), Qt::AlignCenter, QIcon::Normal, QIcon::Off);
        return image;
    }
    static bool hasInk(const QImage& image) {
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) if(qAlpha(image.pixel(x, y)) > 64) return true;
        return false;
    }
private Q_SLOTS:
    void deleteIconKeepsTheSetAfterTheOptionsAreApplied_data() {
        QTest::addColumn<bool>("dark"); QTest::addColumn<bool>("trash");
        QTest::newRow("light/trash") << false << true; QTest::newRow("light/delete") << false << false;
        QTest::newRow("dark/trash") << true << true;   QTest::newRow("dark/delete") << true << false;
    }
    void deleteIconKeepsTheSetAfterTheOptionsAreApplied() {
        QFETCH(bool, dark); QFETCH(bool, trash);
        setScheme(dark);
        auto& settings = static_cast<Application*>(qApp)->settings();
        const bool originalTrash = settings.useTrash();
        const auto restore = qScopeGuard([&] { settings.setUseTrash(originalTrash); });
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path())); startWindow(w);
        auto* button = named<QToolButton>(w, "explorerDelete"); QVERIFY(button);
        const QIcon before = button->icon();
        const QImage beforePixels = paintIcon(before, 20);
        // wave 19: the button shows the command glyph at 0.85 of the box, the ACTION (shown by menus) keeps the full-size icon: compare each with itself
        const QImage beforeActionPixels = paintIcon(w.findChild<QAction*>(QStringLiteral("actionDelete"))->icon(), 20);
        QVERIFY2(hasInk(beforePixels), "the Excluir glyph of the set must be visible to begin with");
        const qint64 beforeKey = before.cacheKey();
        const QString setName = ExplorerIcons::iconSetName();
        for(const bool value : {trash, !trash, trash}) {
            settings.setUseTrash(value);
            w.updateFromSettings(settings);   // what OK / Aplicar in the Options does for every window
            QTest::qWait(30);
            const QByteArray tag = QByteArray(value ? "trash" : "delete") + (dark ? " dark" : " light") + " " + setName.toLatin1();
            QCOMPARE(ExplorerIcons::iconSetName(), setName);
            QVERIFY2(paintIcon(button->icon(), 20) == beforePixels, tag.constData());
            QVERIFY2(button->icon().cacheKey() == beforeKey, tag.constData());
            QVERIFY2(paintIcon(w.findChild<QAction*>(QStringLiteral("actionDelete"))->icon(), 20) == beforeActionPixels, tag.constData());
            QCOMPARE(button->toolTip(), value ? QStringLiteral("Mover para a Lixeira") : QStringLiteral("Excluir"));   // the label still follows the switch
        }
        // and the glyph still follows the colour scheme afterwards (the icon engine, not a snapshot of one scheme)
        setScheme(!dark);
        const QImage flipped = paintIcon(button->icon(), 20);
        QVERIFY(hasInk(flipped));
        QVERIFY2(flipped != beforePixels, "the glyph must change with the scheme");
    }

private:
    // Wave 7, L-01. Two entries of one menu must not share a mnemonic (Alt+letter would only ever reach the first): "Data de &modificação"
    // and "Ta&manho" both used M in Classificar, and "mai&úsculas" needed a key a pt-BR keyboard does not have. Letters compare case- and
    // accent-insensitively, as the user types them.
    static QChar mnemonicOf(const QString& text, bool fold = true) {
        for(int i = 0; i + 1 < text.size(); ++i) {
            if(text.at(i) != QLatin1Char('&')) continue;
            if(text.at(i + 1) == QLatin1Char('&')) { ++i; continue; }   // "&&" is a literal ampersand
            if(!fold) return text.at(i + 1);
            const QString folded = QString(text.at(i + 1)).normalized(QString::NormalizationForm_D);
            return folded.at(0).toLower();
        }
        return QChar();
    }
    static QStringList mnemonicClashes(const QList<QAction*>& actions) {
        QHash<QChar, QString> seen; QStringList clashes;
        for(QAction* a : actions) {
            if(a->isSeparator()) continue;
            const QChar m = mnemonicOf(a->text());
            if(m.isNull()) continue;
            if(seen.contains(m)) clashes << QStringLiteral("'%1': \"%2\" and \"%3\"").arg(m).arg(seen.value(m), a->text());
            else seen.insert(m, a->text());
        }
        return clashes;
    }
private Q_SLOTS:
    void mnemonicsAreUniqueInEveryMenuOfTheWindow() {
        // pt-BR (the source) and English (W7R-09: Classificar read "Tam&anho" against "&Ascending" in en before the catalogue followed the source)
        for(const QString& locale : {QString(), QStringLiteral("en")}) {
            AppCatalogue catalogue(locale);
            QVERIFY2(catalogue.ok(), qPrintable(locale));
            setScheme(false);
            QTemporaryDir fx; QVERIFY(fx.isValid());
            MainWindow w(fp(fx.path())); startWindow(w);
            QStringList report; int menus = 0;
            const QString tag = locale.isEmpty() ? QStringLiteral("pt_BR/") : locale + QLatin1Char('/');
            const auto check = [&](const QString& name, const QList<QAction*>& actions) { ++menus; for(const QString& c : mnemonicClashes(actions)) report << tag + name + QStringLiteral(": ") + c; };
            for(QMenu* menu : w.findChildren<QMenu*>()) check(menu->objectName().isEmpty() ? menu->title() : menu->objectName(), menu->actions());
            for(QMenuBar* bar : w.findChildren<QMenuBar*>()) check(QStringLiteral("menubar"), bar->actions());
            QVERIFY2(menus >= 10, "the window's menus must be found");
            QVERIFY2(report.isEmpty(), qPrintable(QStringLiteral("repeated mnemonics:\n") + report.join(QLatin1Char('\n'))));
        }
    }
    // Classificar: every entry has a mnemonic and it is a plain letter (the Alt+key of a pt-BR keyboard), not an accented one.
    void sortMenuMnemonicsAreDistinctPlainLetters() {
        setScheme(false);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path())); startWindow(w);
        auto* sorting = w.findChild<QMenu*>(QStringLiteral("menuSorting")); QVERIFY(sorting);
        QSet<QChar> letters; int entries = 0;
        for(QAction* a : sorting->actions()) {
            if(a->isSeparator()) continue;
            ++entries;
            const QChar raw = mnemonicOf(a->text(), false), m = mnemonicOf(a->text());
            QVERIFY2(!m.isNull(), qPrintable(a->text()));
            QVERIFY2(raw.toLower() >= QLatin1Char('a') && raw.toLower() <= QLatin1Char('z'), qPrintable(QStringLiteral("not a plain letter: ") + a->text()));
            QVERIFY2(!QKeySequence::mnemonic(a->text()).isEmpty(), qPrintable(a->text()));
            QVERIFY2(!letters.contains(m), qPrintable(QStringLiteral("repeated: ") + a->text()));
            letters.insert(m);
        }
        QVERIFY2(entries >= 12, "Classificar lists the sort fields and options");
    }

private:
    // ---- items 2/3: glyph centres against the Windows 11 measurement (VM, 100 %, dark = light) --------------------------------------
    // Every reference is the vertical centre of the ink box in rows from the top of the window (outer border = row 0), measured on the
    // VM and written in the same row-index convention as ink.py ((first + last) / 2). Tolerance 1 logical px (+ half a device px when the
    // pixel ratio is fractional). Windows does NOT centre most glyphs: the command-bar glyphs sit 1 px and the labels 1-1.5 px under the
    // bar's geometric centre, and the references keep that.
    struct Cluster { double x0, x1, cy; };       // logical, window coordinates; cy in the row-index convention of the references
    // Ink clusters (columns separated by >= gap logical px) of `roi` (logical, window coordinates) in a grab of the window.
    static QList<Cluster> clusters(const QImage& img, QRectF roi, double gap = 3, int thr = 60) {
        const double d = img.devicePixelRatio();
        const QRect r = QRectF(roi.x() * d, roi.y() * d, roi.width() * d, roi.height() * d).toAlignedRect().intersected(img.rect());
        QHash<QRgb, int> freq; QRgb bg = 0; int best = 0;
        for(int y = r.top(); y <= r.bottom(); ++y) for(int x = r.left(); x <= r.right(); ++x) { const QRgb c = img.pixel(x, y) & 0xffffff; if(++freq[c] > best) { best = freq[c]; bg = c; } }
        const auto ink = [&](int x, int y) { const QRgb c = img.pixel(x, y); return qAbs(qRed(c) - qRed(bg)) + qAbs(qGreen(c) - qGreen(bg)) + qAbs(qBlue(c) - qBlue(bg)) > thr; };
        QList<Cluster> out; int start = -1, prev = -1;
        const auto flush = [&] {
            if(start < 0) return;
            int top = INT_MAX, bottom = -1;
            for(int x = start; x <= prev; ++x) for(int y = r.top(); y <= r.bottom(); ++y) if(ink(x, y)) { top = qMin(top, y); bottom = qMax(bottom, y); }
            out.append({start / d, (prev + 1) / d, (top + bottom) / (2.0 * d) + (1.0 - 1.0 / d) / 2.0 * 0});
            // continuous centre (top + bottom + 1) / 2d minus half a logical px = the row-index convention (identical at d = 1)
            out.last().cy = (top + bottom + 1) / (2.0 * d) - 0.5;
            start = -1;
        };
        for(int x = r.left(); x <= r.right(); ++x) {
            bool any = false; for(int y = r.top(); y <= r.bottom() && !any; ++y) any = ink(x, y);
            if(!any) continue;
            if(start < 0) start = x; else if(x - prev > gap * d) { flush(); start = x; }
            prev = x;
        }
        flush();
        return out;
    }
    static void saveArtifact(const QImage& img, const QString& name) {
        const QString dir = qEnvironmentVariable("EXPLORER_BARS_ARTIFACTS");
        if(!dir.isEmpty()) img.save(QDir(dir).filePath(ExplorerIcons::iconSetName() + QLatin1Char('-') + name));
    }
    // Text ink at a pixel ratio other than 1 is positioned by the font rasteriser (hinting, baseline rounding to device pixels) and the Windows
    // references exist only at 100 %: labels get 0.5 logical px more there (glyphs keep the plain tolerance).
    static double tol() { return 1.0 + (dpr() == 1.0 ? 0.0 : 0.5 / dpr()); }
    static QRectF rectIn(MainWindow& w, QWidget* x) { return QRectF(x->mapTo(&w, QPoint(0, 0)), QSizeF(x->size())); }
    template<class T> static T* named(MainWindow& w, const char* name) { return w.findChild<T*>(QString::fromLatin1(name)); }
    static void startWindow(MainWindow& w) {
        show(w);
        QTRY_VERIFY_WITH_TIMEOUT(named<QToolButton>(w, "explorerDetails") != nullptr, 2000);
        QTest::qWait(150);
    }
    QStringList misses_;
    void check(const QString& surface, const QString& item, double ref, const Cluster* c, bool text = false) {
        if(!c) { misses_ << QStringLiteral("%1 / %2: no ink found").arg(surface, item); return; }
        const double dev = c->cy - ref;
        qInfo().noquote() << QStringLiteral("AUDIT %1 | %2 | ref %3 | got %4 | dev %5").arg(surface, item).arg(ref, 0, 'f', 1).arg(c->cy, 0, 'f', 1).arg(dev, 0, 'f', 1);
        if(qAbs(dev) > tol() + (text && dpr() != 1.0 ? 0.5 : 0.0) + 1e-6) misses_ << QStringLiteral("%1 / %2: centre %3 want %4 (dev %5)").arg(surface, item).arg(c->cy, 0, 'f', 2).arg(ref, 0, 'f', 1).arg(dev, 0, 'f', 2);
    }
    // icon = first cluster, label = the one after it
    void checkButton(MainWindow& w, const QImage& img, const char* name, double iconRef, double labelRef = qQNaN()) {
        auto* b = named<QWidget>(w, name); QVERIFY2(b, name);
        const QList<Cluster> cs = clusters(img, rectIn(w, b).adjusted(1, 2, -1, -1));   // 2 px under the top: the window border is not a glyph
        if(cs.isEmpty()) { misses_ << QStringLiteral("%1: no ink").arg(QString::fromLatin1(name)); return; }
        check(QStringLiteral("bar"), QString::fromLatin1(name) + QStringLiteral(" glyph"), iconRef, &cs[0]);
        if(!qIsNaN(labelRef)) { if(cs.size() < 2) misses_ << QStringLiteral("%1: no label").arg(QString::fromLatin1(name)); else check(QStringLiteral("bar"), QString::fromLatin1(name) + QStringLiteral(" label"), labelRef, &cs[1], true); }
    }

private Q_SLOTS:
    void barGlyphsSitOnTheMeasuredCentre_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false; QTest::newRow("dark") << true;
    }
    void barGlyphsSitOnTheMeasuredCentre() {
        QFETCH(bool, dark);
        setScheme(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        for(const char* n : {"a.txt", "b.txt"}) { QFile f(fx.filePath(QString::fromLatin1(n))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        MainWindow w(fp(fx.path())); startWindow(w);
        misses_.clear();
        const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        saveArtifact(img, QStringLiteral("bars-%1-dpr%2.png").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr()));
        // command bar (Windows: lines at rows 88 and 135; glyphs +1.0, labels +1.5 under the centre 111.5)
        checkButton(w, img, "explorerNew", 112.0, 113.5);
        for(const char* n : {"explorerCut", "explorerCopy", "explorerPaste", "explorerRename", "explorerShare", "explorerDelete"}) checkButton(w, img, n, 112.5);
        checkButton(w, img, "explorerSort", 112.5, 113.0);
        checkButton(w, img, "explorerView", 112.5, 113.0);
        checkButton(w, img, "explorerMore", 113.0);
        checkButton(w, img, "explorerDetails", 112.5, 113.0);       // the button the user pointed at (item 3)
        // address row (rows 40..87): glyphs +0.0 under 63.5 -> centred
        for(const char* n : {"explorerBack", "explorerForward", "explorerUp", "explorerRefresh"}) checkButton(w, img, n, 63.5);
        // title strip: caption glyphs, "+", tab icon and tab close
        checkButton(w, img, "explorerMinimize", 15.0); checkButton(w, img, "explorerMaximize", 14.5); checkButton(w, img, "explorerClose", 14.5);
        checkButton(w, img, "explorerNewTab", 24.0);
        if(auto* tabs = named<QTabBar>(w, "explorerTabs")) {
            const QRectF tr = QRectF(tabs->mapTo(&w, tabs->tabRect(0).topLeft()), QSizeF(tabs->tabRect(0).size()));
            const QList<Cluster> icon = clusters(img, QRectF(tr.left() + 6, tr.top() + 2, 30, tr.height() - 4));
            const QList<Cluster> close = clusters(img, QRectF(tr.right() - 36, tr.top() + 2, 30, tr.height() - 4));
            if(icon.isEmpty() || close.isEmpty()) misses_ << QStringLiteral("tab: no icon/close ink");
            else { check(QStringLiteral("tab"), QStringLiteral("icon"), 23.0, &icon.first()); check(QStringLiteral("tab"), QStringLiteral("close"), 23.0, &close.last()); }
        } else misses_ << QStringLiteral("tab bar missing");
        // search lupa (right end of the field) and the address silhouette icon (left end of the crumb bar)
        if(auto* s = named<QLineEdit>(w, "explorerSearch")) {
            const QRectF r = rectIn(w, s); const QList<Cluster> cs = clusters(img, QRectF(r.right() - 30, r.top() + 4, 26, r.height() - 8));
            if(cs.isEmpty()) misses_ << QStringLiteral("search lupa: no ink"); else check(QStringLiteral("search"), QStringLiteral("lupa"), 63.5, &cs.last());
        }
        if(auto* a = named<QWidget>(w, "explorerAddress")) {
            const QRectF r = rectIn(w, a); const QList<Cluster> cs = clusters(img, QRectF(r.left() + 2, r.top() + 4, 32, r.height() - 8));
            if(cs.isEmpty()) misses_ << QStringLiteral("address icon: no ink"); else check(QStringLiteral("address"), QStringLiteral("silhouette icon"), 63.0, &cs.first());
        }
        QVERIFY2(misses_.isEmpty(), qPrintable(misses_.join(QLatin1Char('\n'))));
    }

    // The hover plate of the "+" button is the Windows one (VM, 100 %, dark and light: AddButton rect 32 x 24, UIA; plate rows 13..36 of the
    // window, centred 0.5 px under the glyph at 24.0, 2 px of strip left under it before the divider; .state/p7/ref chrome/adicionar-nova-guia
    // control-tight hover): not a 36 x 32 plate that runs into the base of the strip.
    void newTabHoverPlateIs32x24AndLeavesTheBaseOfTheStrip_data() { barGlyphsSitOnTheMeasuredCentre_data(); }
    void newTabHoverPlateIs32x24AndLeavesTheBaseOfTheStrip() {
        QFETCH(bool, dark);
        setScheme(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path())); startWindow(w);
        auto* b = named<QToolButton>(w, "explorerNewTab"); QVERIFY(b);
        const QRectF br = rectIn(w, b);
        const QRect area = QRectF(br.left() - 14, 0, br.width() + 28, 41).toAlignedRect();   // the strip around the button, divider included
        const auto grabArea = [&] { return w.grab().toImage().convertToFormat(QImage::Format_RGB32).copy(QRectF(area.x() * dpr(), area.y() * dpr(), area.width() * dpr(), area.height() * dpr()).toAlignedRect()); };
        // (The offscreen platform keeps the pointer where an earlier window left it, so a real move cannot be relied on to enter/leave the
        // button of a new window: the hover STATE the style sheet paints from is set directly, which is what the real events do.)
        const auto setHover = [&](bool on) { b->setAttribute(Qt::WA_UnderMouse, on); b->update(); QTest::qWait(60); };
        setHover(false);
        const QImage idle = grabArea();
        setHover(true);
        const QImage hot = grabArea();
        saveArtifact(hot, QStringLiteral("newtab-hover-%1-dpr%2.png").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr()));
        QCOMPARE(hot.size(), idle.size());
        int x0 = hot.width(), x1 = -1, y0 = hot.height(), y1 = -1;
        for(int y = 0; y < hot.height(); ++y) for(int x = 0; x < hot.width(); ++x) {
            const QColor a = idle.pixelColor(x, y), c = hot.pixelColor(x, y);
            if(qAbs(a.red() - c.red()) + qAbs(a.green() - c.green()) + qAbs(a.blue() - c.blue()) > 6) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); }
        }
        QVERIFY2(x1 >= 0, "hovering the button paints a plate");
        const double t = 1.0 + (dpr() == 1.0 ? 0.0 : 0.5);   // device px
        // (the glyph changes colour on hover too: it lies inside the plate, so the box of the changed pixels is the plate's)
        const double left = area.x() + x0 / dpr(), top = area.y() + y0 / dpr(), width = (x1 - x0 + 1) / dpr(), height = (y1 - y0 + 1) / dpr();
        qInfo().noquote() << QStringLiteral("plus plate: x %1 y %2 w %3 h %4 (button %5,%6 %7x%8)").arg(left).arg(top).arg(width).arg(height).arg(br.x()).arg(br.y()).arg(br.width()).arg(br.height());
        QVERIFY2(qAbs(width * dpr() - 32 * dpr()) <= t && qAbs(height * dpr() - 24 * dpr()) <= t, qPrintable(QStringLiteral("plate %1 x %2 logical px, want 32 x 24").arg(width).arg(height)));
        QVERIFY2(qAbs(top * dpr() - 13 * dpr()) <= t, qPrintable(QStringLiteral("plate top at row %1, want 13").arg(top)));
        QVERIFY2(39 - (top + height) >= 2 - t / dpr(), qPrintable(QStringLiteral("the plate ends at row %1: it must leave 2 px of strip above the divider (row 39)").arg(top + height)));
        // the glyph stays where it was measured: centred in the plate horizontally (+-1) and 0.5 px above its centre vertically
        QVERIFY2(qAbs((left + width / 2) - br.center().x()) <= 1.0 + t / dpr(), "the plate is centred on the button's glyph");
    }

    // Item 2: the status bar's mode buttons fill the whole 24 px bar (Windows: box rows 708..731 of a bar 708..731) instead of starting
    // 3 px low and being cut off by the window edge; glyph centre relative to the bar top: details 12.5 (+1.0 under the middle), large 11.5.
    void statusModeButtonsAreCentredInTheStatusBar_data() { barGlyphsSitOnTheMeasuredCentre_data(); }
    void statusModeButtonsAreCentredInTheStatusBar() {
        QFETCH(bool, dark);
        setScheme(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path())); startWindow(w);
        auto* bar = w.findChild<QStatusBar*>(); QVERIFY(bar);
        auto* details = named<QToolButton>(w, "explorerStatusDetails"); auto* large = named<QToolButton>(w, "explorerStatusLargeIcons");
        QVERIFY(details && large);
        QCOMPARE(bar->height(), kExplorerStatusBarHeight);
        for(QToolButton* b : {details, large}) {
            QCOMPARE(b->mapTo(bar, QPoint(0, 0)).y(), 0);                                 // the bar's first row
            QCOMPARE(b->mapTo(bar, QPoint(0, b->height() - 1)).y(), bar->height() - 1);   // ... and its last: nothing is cut off
            QCOMPARE(b->size(), QSize(kExplorerStatusButtonSize, kExplorerStatusButtonSize));
        }
        QCOMPARE(large->x() - details->x(), kExplorerStatusButtonSize);
        QVERIFY(bar->width() - (large->mapTo(bar, QPoint(0, 0)).x() + large->width()) <= 6);
        misses_.clear();
        const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const double top = bar->mapTo(&w, QPoint(0, 0)).y();
        for(auto [b, ref] : {std::pair<QToolButton*, double>{details, 12.5}, std::pair<QToolButton*, double>{large, 11.5}}) {
            const QRectF r = rectIn(w, b).adjusted(3, 3, -3, -3);
            const QList<Cluster> cs = clusters(img, r, 8);
            if(cs.isEmpty()) { misses_ << b->objectName() + QStringLiteral(": no glyph ink"); continue; }
            Cluster c = cs.first(); c.cy -= top;
            check(QStringLiteral("status"), b->objectName(), ref, &c);
        }
        for(const char* n : {"explorerStatusTotal"}) {
            auto* l = named<QLabel>(w, n); QVERIFY(l);
            const QList<Cluster> cs = clusters(img, rectIn(w, l), 20);
            if(cs.isEmpty()) { misses_ << QStringLiteral("status text: no ink"); continue; }
            Cluster c = cs.first(); c.cy -= top; check(QStringLiteral("status"), QStringLiteral("N itens text"), 11.0, &c, true);   // VM: -0.5 under the bar centre 11.5
        }
        QVERIFY2(misses_.isEmpty(), qPrintable(misses_.join(QLatin1Char('\n'))));
    }

    // Detail-view column header: label ink centre 12.0 rows under the header top (VM rows 184..192 below a header at 176), the sort arrow 2.0.
    void columnHeaderLabelAndArrowSitOnTheMeasuredRows_data() { barGlyphsSitOnTheMeasuredCentre_data(); }
    void columnHeaderLabelAndArrowSitOnTheMeasuredRows() {
        QFETCH(bool, dark);
        setScheme(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        for(const char* n : {"a.txt", "b.txt"}) { QFile f(fx.filePath(QString::fromLatin1(n))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        MainWindow w(fp(fx.path())); startWindow(w);
        auto* tree = qobject_cast<QTreeView*>(w.currentPage()->folderView()->childView()); QVERIFY(tree);
        QTRY_VERIFY(tree->model()->rowCount() >= 2);
        QHeaderView* h = tree->header(); QVERIFY(h && h->isVisible());
        h->setSortIndicator(0, Qt::AscendingOrder); QTest::qWait(100);
        misses_.clear();
        const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QRectF hr = rectIn(w, h);
        const double top = hr.top();
        const int sx = h->sectionViewportPosition(0), sw = h->sectionSize(0);
        // label: the section's text (left part); arrow: the 10x6 box at the section centre, touching the header top
        const QList<Cluster> label = clusters(img, QRectF(hr.left() + sx + 4, top + 5, qMin(60, sw - 8), 18), 6);
        const QList<Cluster> arrow = clusters(img, QRectF(hr.left() + sx + sw / 2.0 - 8, top, 16, 6), 4, 40);
        if(label.isEmpty()) misses_ << QStringLiteral("header label: no ink"); else { Cluster c = label.first(); c.cy -= top; check(QStringLiteral("header"), QStringLiteral("Name label"), 12.0, &c, true); }
        if(arrow.isEmpty()) misses_ << QStringLiteral("header arrow: no ink"); else { Cluster c = arrow.first(); c.cy -= top; check(QStringLiteral("header"), QStringLiteral("sort arrow"), 2.0, &c); }
        QVERIFY2(misses_.isEmpty(), qPrintable(misses_.join(QLatin1Char('\n'))));
    }

    // Navigation rows: icon on the 32 px row's centre (VM 0.0), label -0.5, pin +0.5 (Windows centres the glyph, the label sits half a pixel up).
    void navigationRowsKeepTheirGlyphsOnTheRowCentre_data() { barGlyphsSitOnTheMeasuredCentre_data(); }
    void navigationRowsKeepTheirGlyphsOnTheRowCentre() {
        QFETCH(bool, dark);
        setScheme(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path())); startWindow(w);
        auto* tree = navTree(w); QVERIFY(tree);
        misses_.clear();
        const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QPoint origin = tree->viewport()->mapTo(&w, QPoint(0, 0));
        for(const QString& name : {QStringLiteral("Início"), QStringLiteral("Downloads"), QStringLiteral("Este Computador")}) {
            const QModelIndex i = findRow(tree, name); QVERIFY2(i.isValid(), qPrintable(name));
            const QRect vr = tree->visualRect(i);
            const double rowTop = origin.y() + vr.bottom() - kExplorerNavItemHeight + 1, rowC = rowTop + (kExplorerNavItemHeight - 1) / 2.0;
            const QList<Cluster> cs = clusters(img, QRectF(origin.x() + 20, rowTop, tree->viewport()->width() - 22, kExplorerNavItemHeight), 3);
            if(cs.size() < 2) { misses_ << name + QStringLiteral(": row has no icon+label"); continue; }
            Cluster icon = cs[0]; icon.cy -= rowC; check(QStringLiteral("nav"), name + QStringLiteral(" icon"), 0.0, &icon);
            if(name == QLatin1String("Este Computador")) continue;   // "p" has a descender: the ink centre is not comparable with the VM rows measured on pinned labels
            Cluster text = cs[1]; text.cy -= rowC; check(QStringLiteral("nav"), name + QStringLiteral(" label"), -0.5, &text, true);
            if(name == QLatin1String("Downloads")) { Cluster pin = cs.last(); pin.cy -= rowC; check(QStringLiteral("nav"), QStringLiteral("pin"), 0.5, &pin); }
        }
        QVERIFY2(misses_.isEmpty(), qPrintable(misses_.join(QLatin1Char('\n'))));
    }

private:
    // ---- wave 11, item K ----
    struct RowInk { QString text; QRect row; double iconBoxLeft = -1, textLeft = -1; };   // logical px, relative to the menu
    // Where the icon BOX (the 16 px the engine paints into) and the label start in a grab of the open menu: the icon box left is the first
    // inked column minus the left offset of the ink inside the icon's own pixmap (so art with gaps or a narrow glyph does not matter).
    static QList<RowInk> menuRowInk(QMenu* menu) {
        QList<RowInk> out;
        const qreal r = menu->devicePixelRatioF();
        const QImage im = menu->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const auto inkAt = [&](const QImage& img, int x, int y0, int y1, const QColor& bg) {
            for(int y = y0; y < y1 && y < img.height(); ++y) {
                const QColor c(img.pixel(x, y));
                if(qAbs(c.red() - bg.red()) + qAbs(c.green() - bg.green()) + qAbs(c.blue() - bg.blue()) > 60) return true;
            }
            return false;
        };
        for(QAction* a : menu->actions()) {
            if(a->isSeparator() || !a->isVisible()) continue;
            RowInk row; row.text = a->text(); row.row = menu->actionGeometry(a);
            const QColor bg(im.pixel(qRound((row.row.right() - 2) * r), qRound((row.row.top() + row.row.height() / 2.0) * r)));   // the row's own fill, away from the rounded corners
            const int y0 = qRound((row.row.top() + 4) * r), y1 = qRound((row.row.bottom() - 3) * r), x0 = qRound((row.row.left() + 3) * r);   // the plate itself starts 2 px inside actionGeometry (item margin)
            int first = -1;
            for(int x = x0; x < x0 + qRound(37 * r) && first < 0; ++x) if(inkAt(im, x, y0, y1, bg)) first = x;
            if(first >= 0 && !a->icon().isNull() && !a->property("explorerMenuMark").toBool()) {   // the dot of the Classificar rows is a mark (docs/fidelity/menu-dot.md), not an icon
                const QImage art = a->icon().pixmap(QSize(16, 16), r).toImage().convertToFormat(QImage::Format_ARGB32);
                int artLeft = -1;
                for(int x = 0; x < art.width() && artLeft < 0; ++x) for(int y = 0; y < art.height(); ++y) if(qAlpha(art.pixel(x, y)) > 60) { artLeft = x; break; }
                row.iconBoxLeft = (first - qMax(0, artLeft)) / r;
            }
            // label: first inked column right of the icon box (16 px) and a gap
            const int from = qRound(((row.iconBoxLeft >= 0 ? row.iconBoxLeft : row.row.left() + 3) + 18) * r);
            for(int x = from; x < im.width() - 4; ++x) if(inkAt(im, x, y0, y1, bg)) { row.textLeft = x / r; break; }
            out << row;
        }
        return out;
    }
private Q_SLOTS:
    // Wave 11, item K. User: "os ícones do dropdown de visualizar estão muito à esquerda, colados à margem do botão (...) uns 5px". The icon box
    // of the dropdown rows of the command bar (Novo, Classificar, Visualizar) started exactly at the left edge of the hover plate (2 px from the menu item rect; the plate starts there); it now starts 7 px from the item rect = 5 px inside the plate
    // (+5 logical px, scaling with the DPR) and the label moves with it (same 17 px between the icon box and the label, the menu is 5 px wider).
    void commandBarMenuIconsSitFiveLogicalPxFurtherRight_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void commandBarMenuIconsSitFiveLogicalPxFurtherRight() {
        QFETCH(bool, dark);
        setScheme(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        startWindow(w);
        int withIcon = 0;
        for(const char* name : {"explorerNew", "explorerSort", "explorerView"}) {
            auto* button = named<QToolButton>(w, name); QVERIFY(button);
            QMenu* menu = button->menu(); QVERIFY(menu);
            menu->popup(button->mapToGlobal(QPoint(0, button->height())));
            QVERIFY(QTest::qWaitForWindowExposed(menu)); QTest::qWait(100);
            QTest::mouseMove(menu, QPoint(menu->width() - 2, 2));
            if(qEnvironmentVariableIsSet("SHOTS")) menu->grab().save(QStringLiteral("/home/pedro/.hermes/cache/scratch/w11u-%1-%2-%3.png").arg(QLatin1String(name), QLatin1String(dark ? "dark" : "light")).arg(dpr()));
            const double tolerance = 1.0;
            for(const RowInk& r : menuRowInk(menu)) {
                qInfo("MENU %s %-24s plate x%d..%d iconBox %.1f text %.1f (menu width %d)", name, qPrintable(r.text), r.row.left(), r.row.right(), r.iconBoxLeft, r.textLeft, menu->width());
                if(r.iconBoxLeft < 0) continue;
                ++withIcon;
                QVERIFY2(qAbs(r.iconBoxLeft - r.row.left() - 7.0) <= tolerance, qPrintable(QStringLiteral("%1 / %2: icon box %3 px inside the plate, want 7 (2 + 5)").arg(QLatin1String(name), r.text).arg(r.iconBoxLeft - r.row.left())));
                QVERIFY2(qAbs(r.textLeft - (r.iconBoxLeft + 16) - 17.0) <= tolerance, qPrintable(QStringLiteral("%1 / %2: icon-label gap %3, want 17").arg(QLatin1String(name), r.text).arg(r.textLeft - (r.iconBoxLeft + 16))));
            }
            menu->close();
        }
        QVERIFY2(withIcon >= 6, "the Novo/Classificar/Visualizar menus must show icons");
    }

    // ---- wave 19, item A: "Menu avançado" moves to the top-left of the title strip, before the first tab (Chrome's tab-search button) ----
    // User: "vamos mover o menu avançado para o canto superior esquerdo, ao lado da primeira aba (...) como no chrome". These tests REPLACE the wave 11
    // ones on purpose (`advancedChevronSitsRightOfTheSearchOnTheAddressRow`, `advancedMenuIsAnchoredByItsRightCorner`,
    // `tabGoesFromTheSearchFieldToTheChevron`), which fixed the OLD position (right of the search field, 40x40, 34 px glyph, search 205 px, menu anchored by
    // its right corner, Tab order search -> chevron).
    static double lum(const QColor& c) {
        const auto ch = [](double v) { v /= 255.0; return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * ch(c.red()) + 0.7152 * ch(c.green()) + 0.0722 * ch(c.blue());
    }
    static double contrast(const QColor& a, const QColor& b) { const double x = lum(a), y = lum(b); return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05); }
    static QString hexOf(const QImage& im, int x, int y) { return im.pixelColor(x, y).name(); }
    void advancedButtonSitsBeforeTheFirstTabAtTheTopLeft_data() {
        QTest::addColumn<bool>("dark"); QTest::addColumn<int>("width");
        for(const int width : {760, 900, 1280, 1920}) {   // 760 = the window's minimum width
            QTest::newRow(qPrintable(QStringLiteral("light-%1").arg(width))) << false << width;
            QTest::newRow(qPrintable(QStringLiteral("dark-%1").arg(width))) << true << width;
        }
    }
    void advancedButtonSitsBeforeTheFirstTabAtTheTopLeft() {
        QFETCH(bool, dark); QFETCH(int, width);
        setScheme(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        startWindow(w);
        w.resize(width, 642); QTest::qWait(120);
        for(int i = 0; i < 6; ++i) w.addTab(fp(fx.path()));   // enough tabs to overflow the strip at 760 px (scroll buttons)
        QTest::qWait(200);
        auto* title = named<QWidget>(w, "explorerTitleBar");
        auto* tabs = named<QTabBar>(w, "explorerTabs");
        auto* nav = w.findChild<QToolBar*>(QStringLiteral("explorerNavigation"));
        auto* adv = named<QToolButton>(w, "explorerAdvanced");
        auto* plus = named<QToolButton>(w, "explorerNewTab");
        auto* minimize = named<QToolButton>(w, "explorerMinimize");
        auto* search = named<QLineEdit>(w, "explorerSearch");
        auto* address = named<QWidget>(w, "explorerAddress");
        QVERIFY(title && tabs && nav && adv && plus && minimize && search && address);
        const auto in = [&](QWidget* x, QWidget* ref) { return QRect(x->mapTo(ref, QPoint()), x->size()); };
        QVERIFY2(title->isAncestorOf(adv) && !nav->isAncestorOf(adv), "the button lives in the title strip, not in the address row");
        QVERIFY2(adv->isVisible(), "the button never disappears (760 px)");
        const QRect c = in(adv, title);
        // plate 28x28 (logical, scales with the DPR), 8 px from the strip's left edge, 8 below its top (centred on the 31 px tab body), above the divider
        QCOMPARE(c, QRect(8, 8, 28, 28));
        QVERIFY(c.bottom() < title->height() - 1);
        // before the first tab with the 6 px gap of the reference, and nothing overlaps it: not the tabs, not the + button, not the caption buttons
        const QRect t = in(tabs, title);
        QCOMPARE(t.left() - (c.right() + 1), 6);
        QVERIFY2(tabs->count() >= 7, "fixture");
        QVERIFY(in(plus, title).left() > c.right() && in(minimize, title).left() > c.right());
        for(int i = 0; i < tabs->count(); ++i) {
            const QRect tr = tabs->tabRect(i).translated(t.topLeft());
            if(tr.isValid() && tabs->rect().intersects(tabs->tabRect(i)))   // scrolled-out tabs are clipped by the tab bar itself
                QVERIFY2(tr.intersected(t).left() > c.right(), qPrintable(QStringLiteral("tab %1 overlaps the button").arg(i)));
        }
        QVERIFY2(!c.intersects(in(plus, title)) && !c.intersects(in(minimize, title)), "overlap with + / caption buttons");
        QVERIFY2(in(plus, title).left() >= t.left(), "the + button follows the tabs");
        // the search field has its measured 253 px back (wave 11 had taken 48) and ends 11 px from the window edge as before wave 11
        const QRect s = in(search, &w), a = in(address, &w);
        QCOMPARE(s.width(), 253);
        QCOMPARE(w.width() - 1 - (s.right() + 1), 11);
        QCOMPARE(s.left() - (a.right() + 1), 8);
        QVERIFY2(a.width() >= 160, "the address bar keeps its minimum width");
        // behaviour kept: name, tooltip, focus, menu (the same application menu: 7 entries), instant popup
        QCOMPARE(adv->accessibleName(), QStringLiteral("Menu avançado"));
        QCOMPARE(adv->toolTip(), QStringLiteral("Menu avançado"));
        QVERIFY(adv->focusPolicy() == Qt::StrongFocus && adv->menu());
        QCOMPARE(adv->popupMode(), QToolButton::InstantPopup);
        QCOMPARE(adv->menu()->actions().size(), 7);
        QCOMPARE(adv->menu(), named<QAction>(w, "actionMenu")->menu());
    }
    // Colours by pixel (normal / hover / menu open), plate radius, chevron size and centre, contrast and the keyboard focus ring, in both themes.
    // Dark values were measured on the user's references (.state/p8/w19-in/ref-menu-*.png: plate #3c3c3c, hover #004b74, chevron #d2e3fb, 28 px, r 8).
    void advancedButtonColoursGlyphAndFocusRing_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false; QTest::newRow("dark") << true;
    }
    void advancedButtonColoursGlyphAndFocusRing() {
        QFETCH(bool, dark);
        setScheme(dark);
        const auto& tk = ExplorerTokens::tabMenu(dark);
        const auto& strip = ExplorerTokens::chrome(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        startWindow(w);
        auto* adv = named<QToolButton>(w, "explorerAdvanced"); QVERIFY(adv);
        const qreal r = w.devicePixelRatioF();
        const QPoint origin = adv->mapTo(&w, QPoint());
        const auto px = [&](const QImage& im, double lx, double ly) { return im.pixelColor(qRound((origin.x() + lx) * r), qRound((origin.y() + ly) * r)); };
        const auto grab = [&] { return w.grab().toImage().convertToFormat(QImage::Format_RGB32); };
        const auto close = [](const QColor& a, const QString& hex, int tol = 3) { const QColor b(hex); return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue()) <= tol; };
        // glyph ink: pixels far from the plate colour inside the plate (rounded-corner AA pixels are excluded by the 6 px inset); returns bbox + the pixel closest to the glyph colour
        struct Ink { QRectF box; QColor peak; };
        const auto ink = [&](const QImage& im, const QString& plate, const QString& glyph) {
            Ink k; QRect bb; double best = 1e9; const QColor pl(plate), g(glyph);
            for(int y = qRound(6 * r); y < qRound(22 * r); ++y) for(int x = qRound(6 * r); x < qRound(22 * r); ++x) {
                const QColor p = im.pixelColor(qRound(origin.x() * r) + x, qRound(origin.y() * r) + y);
                if(qAbs(p.red() - pl.red()) + qAbs(p.green() - pl.green()) + qAbs(p.blue() - pl.blue()) > 60) bb |= QRect(x, y, 1, 1);
                const double d = qAbs(p.red() - g.red()) + qAbs(p.green() - g.green()) + qAbs(p.blue() - g.blue());
                if(d < best) { best = d; k.peak = p; }
            }
            k.box = QRectF(bb.x() / r, bb.y() / r, bb.width() / r, bb.height() / r);
            return k;
        };
        // ---- normal
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(60);
        QImage im = grab();
        QVERIFY2(close(px(im, 5, 14), QString::fromLatin1(tk.plate)), qPrintable(QStringLiteral("normal plate %1, want %2").arg(px(im, 5, 14).name(), QString::fromLatin1(tk.plate))));
        // radius 8: the plate corner pixel is the strip, the pixel 8 px along the top edge is plate
        QVERIFY2(close(px(im, 0.5, 0.5), QString::fromLatin1(strip.stripBg), 6), "square corner: the plate must be rounded (radius 8)");
        QVERIFY2(close(px(im, 8, 0.5), QString::fromLatin1(tk.plate), 12) || close(px(im, 9, 0.5), QString::fromLatin1(tk.plate), 12), "top edge reaches the plate after the radius");
        Ink k = ink(im, QString::fromLatin1(tk.plate), QString::fromLatin1(tk.glyph));
        // reference chevron: ~8 px wide, ~5 px tall (ink x 16..23, y 17..21 of a 28 px plate at 6,6), centred (+-1 px)
        QVERIFY2(k.box.width() >= 7 && k.box.width() <= 10, qPrintable(QStringLiteral("glyph width %1").arg(k.box.width())));
        QVERIFY2(k.box.height() >= 4 && k.box.height() <= 6.5, qPrintable(QStringLiteral("glyph height %1").arg(k.box.height())));
        QVERIFY2(qAbs(k.box.center().x() - 14) <= 1.0 && qAbs(k.box.center().y() - 14) <= 1.0, "glyph centred on the plate");
        QVERIFY2(close(k.peak, QString::fromLatin1(tk.glyph), 60), "glyph colour");
        QVERIFY2(contrast(QColor(QString::fromLatin1(tk.glyph)), QColor(QString::fromLatin1(tk.plate))) >= 3.0, "glyph contrast, normal");
        QVERIFY2(contrast(QColor(QString::fromLatin1(tk.glyphHover)), QColor(QString::fromLatin1(tk.hover))) >= 3.0, "glyph contrast, hover");
        QVERIFY2(contrast(QColor(QString::fromLatin1(tk.glyphHover)), QColor(QString::fromLatin1(tk.pressed))) >= 3.0, "glyph contrast, pressed");
        QVERIFY2(contrast(QColor(QString::fromLatin1(tk.focus)), QColor(QString::fromLatin1(tk.plate))) >= 3.0 && contrast(QColor(QString::fromLatin1(tk.focus)), QColor(QString::fromLatin1(strip.stripBg))) >= 3.0, "focus ring contrast");
        QVERIFY2(contrast(QColor(QString::fromLatin1(tk.plate)), QColor(QString::fromLatin1(strip.stripBg))) >= 1.1, "the plate is visible against the strip");
        QVERIFY(!close(px(im, 1, 14), QString::fromLatin1(tk.focus)));   // no ring without keyboard focus
        // ---- hover
        QTest::mouseMove(adv, QPoint(14, 14)); QTest::qWait(80);
        im = grab();
        QVERIFY2(close(px(im, 5, 14), QString::fromLatin1(tk.hover)), qPrintable(QStringLiteral("hover plate %1, want %2").arg(px(im, 5, 14).name(), QString::fromLatin1(tk.hover))));
        k = ink(im, QString::fromLatin1(tk.hover), QString::fromLatin1(tk.glyphHover));
        QVERIFY2(close(k.peak, QString::fromLatin1(tk.glyphHover), 60), "glyph colour, hover");
        QVERIFY2(qAbs(k.box.center().x() - 14) <= 1.0 && k.box.width() >= 7, "glyph unchanged by hover");
        // ---- menu open = pressed plate
        bool ran = false;
        QTimer::singleShot(200, adv->menu(), [&] {
            const auto closeMenu = qScopeGuard([&] { adv->menu()->close(); });
            ran = true;
            QVERIFY(adv->menu()->isVisible());
            const QImage open = grab();
            QVERIFY2(close(px(open, 5, 14), QString::fromLatin1(tk.pressed)), qPrintable(QStringLiteral("open plate %1, want %2").arg(px(open, 5, 14).name(), QString::fromLatin1(tk.pressed))));
        });
        adv->showMenu();
        QVERIFY(ran);
        // ---- keyboard focus ring: 2 px in the focus colour on the plate edge, only for keyboard focus
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(60);
        w.activateWindow();
        adv->setFocus(Qt::TabFocusReason); QTest::qWait(80);
        QVERIFY(adv->hasFocus());
        im = grab();
        QVERIFY2(close(px(im, 1.0, 14), QString::fromLatin1(tk.focus), 12), qPrintable(QStringLiteral("focus ring %1, want %2").arg(px(im, 1.0, 14).name(), QString::fromLatin1(tk.focus))));
        QVERIFY2(close(px(im, 14, 1.0), QString::fromLatin1(tk.focus), 12), "focus ring, top edge");
        QVERIFY2(close(px(im, 5, 14), QString::fromLatin1(tk.plate)), "the inside of the plate keeps its colour under the ring");
        qInfo("TABMENU %s dpr %.2f: plate %s hover %s glyph %.1fx%.1f", dark ? "dark" : "light", r, tk.plate, tk.hover, k.box.width(), k.box.height());
    }
    // The menu opens BELOW the button (left edge on the button's left edge, Chrome style) and stays on the screen.
    void advancedMenuOpensBelowTheButton() {
        setScheme(false);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        startWindow(w);
        w.resize(900, 642); w.move(0, 0); QTest::qWait(120);
        auto* adv = named<QToolButton>(w, "explorerAdvanced"); QVERIFY(adv && adv->menu());
        QMenu* menu = adv->menu();
        bool ran = false;
        QTimer::singleShot(150, menu, [&] {
            const auto close = qScopeGuard([&] { menu->close(); });
            ran = true;
            QVERIFY(menu->isVisible());
            const QPoint below = adv->mapToGlobal(adv->rect().bottomLeft());
            const QRect screen = adv->screen()->availableGeometry();
            QVERIFY2(qAbs(menu->geometry().left() - below.x()) <= 1, qPrintable(QStringLiteral("menu left %1, button left %2").arg(menu->geometry().left()).arg(below.x())));
            QVERIFY2(menu->geometry().top() >= below.y() - 2 && menu->geometry().top() <= below.y() + 6, qPrintable(QStringLiteral("menu top %1, button bottom %2").arg(menu->geometry().top()).arg(below.y())));
            QVERIFY2(menu->geometry().left() >= screen.left() && menu->geometry().right() <= screen.right(), "the menu stays on the screen");
        });
        adv->showMenu();
        QVERIFY(ran);
    }
    // Tab order = visual order, top-left first: the button is now the FIRST stop (the stop before it, wrapping around, is the last of the command
    // bar), no longer the one after the search field.
    void tabStartsAtTheAdvancedButton() {
        setScheme(false);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        startWindow(w);
        auto* adv = named<QToolButton>(w, "explorerAdvanced");
        auto* search = named<QLineEdit>(w, "explorerSearch");
        auto* more = named<QToolButton>(w, "explorerMore");
        QVERIFY(adv && search && more);
        const auto focusable = [&](QWidget* x) { return x->focusPolicy() != Qt::NoFocus && x->isVisibleTo(&w) && x->isEnabled(); };
        const auto step = [&](QWidget* from, bool forward) {
            QWidget* n = forward ? from->nextInFocusChain() : from->previousInFocusChain();
            while(n && n != from && (!focusable(n) || from->isAncestorOf(n))) n = forward ? n->nextInFocusChain() : n->previousInFocusChain();
            return n;
        };
        // w20 (C1): the FIRST stop of the Tab chain, counted from the window itself, is the button (before Voltar), not the last one after "Ver mais"
        QWidget* firstStop = w.nextInFocusChain();
        while(firstStop && firstStop != &w && !focusable(firstStop)) firstStop = firstStop->nextInFocusChain();
        QCOMPARE(firstStop, static_cast<QWidget*>(adv));
        QWidget* second = step(adv, true);
        QVERIFY(second && second != adv);
        QVERIFY2(second != more && second != search, qPrintable(second->objectName()));
        QVERIFY2(step(search, true) != adv, "the search field no longer leads to the chevron");
        QVERIFY(adv->focusPolicy() == Qt::StrongFocus);
    }
    // Window management the strip already had must not regress with the new button: double click on empty strip toggles maximise, the + button
    // opens a tab at the end of the strip, and a click on the button opens the menu instead of starting a window move/maximise.
    void titleStripKeepsDragNewTabAndMaximise() {
        setScheme(false);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        startWindow(w);
        auto* title = named<QWidget>(w, "explorerTitleBar");
        auto* tabs = named<QTabBar>(w, "explorerTabs");
        auto* plus = named<QToolButton>(w, "explorerNewTab");
        auto* adv = named<QToolButton>(w, "explorerAdvanced");
        QVERIFY(title && tabs && plus && adv);
        const int before = tabs->count();
        QTest::mouseClick(plus, Qt::LeftButton, {}, plus->rect().center()); QTest::qWait(150);
        QCOMPARE(tabs->count(), before + 1);
        QVERIFY2(plus->mapTo(title, QPoint()).x() >= tabs->mapTo(title, QPoint()).x() + tabs->tabRect(tabs->count() - 1).right(), "the + button follows the last tab");
        QVERIFY(!w.isMaximized());
        const QRect btn(adv->mapTo(title, QPoint()), adv->size());
        QTest::mouseDClick(title, Qt::LeftButton, {}, QPoint(title->width() - 200, 20));   // empty strip, right of the + button
        QTRY_VERIFY(w.isMaximized());
        QTest::mouseDClick(title, Qt::LeftButton, {}, QPoint(btn.right() + 3, 20));          // the 6 px gap between the button and the first tab
        QTRY_VERIFY(!w.isMaximized());
        w.resize(1104, 642);
    }
    // ---- wave 19, item C: the glyphs of the command bar are 15 % smaller (kCommandGlyphScale = 0.85: 16 -> 13.6), same centre / button / spacing ----
    // Glyph = the first cluster of ink columns of the button, measured on a window grab (so the bar's own background is the reference colour).
    static GlyphMeasure measureGlyph(MainWindow& w, QToolButton* b, const QColor&) {
        GlyphMeasure m;
        const qreal r = w.devicePixelRatioF();
        const QImage im = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QPoint o = b->mapTo(&w, QPoint());
        const QRect area(qRound(o.x() * r), qRound(o.y() * r), qRound(b->width() * r), qRound(b->height() * r));
        const QColor bg = im.pixelColor(area.center().x(), area.top() + 1);   // the button's own plate (hover / normal) at its top edge: the reference for "ink"
        const auto dist = [&](int x, int y) { const QColor p = im.pixelColor(x, y); return qAbs(p.red() - bg.red()) + qAbs(p.green() - bg.green()) + qAbs(p.blue() - bg.blue()); };
        // clusters of ink columns (gaps wider than 3 logical px split them); the glyph is the first cluster that is not a full-height line (the group divider
        // can fall inside the button's box when the device pixels are rounded) - the label is the next one
        struct Cluster { int x0, x1, y0, y1; };
        QList<Cluster> clusters; Cluster cur{-1, -1, 1 << 30, -1}; int gap = 0; const int gapMax = qMax(3, qRound(3 * r));
        const auto flush = [&] { if(cur.x0 >= 0) clusters << cur; cur = {-1, -1, 1 << 30, -1}; };
        for(int x = area.left(); x <= area.right(); ++x) {
            int y0 = 1 << 30, y1 = -1;
            for(int y = area.top(); y <= area.bottom(); ++y) if(dist(x, y) > 60) { y0 = qMin(y0, y); y1 = qMax(y1, y); }
            if(y1 >= 0) {
                if(cur.x0 >= 0 && gap > gapMax) flush();
                if(cur.x0 < 0) cur.x0 = x;
                cur.x1 = x; cur.y0 = qMin(cur.y0, y0); cur.y1 = qMax(cur.y1, y1); gap = 0;
            } else if(cur.x0 >= 0) ++gap;
        }
        flush();
        int glyph = -1;
        for(int i = 0; i < clusters.size() && glyph < 0; ++i) if(clusters[i].y1 - clusters[i].y0 + 1 < area.height() * 0.8) glyph = i;
        if(glyph < 0) return m;
        if(glyph + 1 < clusters.size()) m.textLeft = clusters[glyph + 1].x0 - area.left();
        const Cluster& c = clusters[glyph];
        double best = 0; int ink = 0, softPx = 0;
        for(int y = c.y0; y <= c.y1; ++y) for(int x = c.x0; x <= c.x1; ++x) { const int d = dist(x, y); if(d > 60) { ++ink; if(d > best) { best = d; m.peak = im.pixelColor(x, y); } } }
        for(int y = c.y0; y <= c.y1; ++y) for(int x = c.x0; x <= c.x1; ++x) { const int d = dist(x, y); if(d > 60 && d < 0.5 * best) ++softPx; }
        // extent of the glyph = the pixels with at least 40 % of the strongest ink (an antialiasing fringe of a fractional edge does not count as size)
        QRect bb; for(int y = c.y0; y <= c.y1; ++y) for(int x = c.x0; x <= c.x1; ++x) if(dist(x, y) >= 0.4 * best) bb |= QRect(x, y, 1, 1);
        m.box = QRectF(bb.x() - area.left(), bb.y() - area.top(), bb.width(), bb.height());
        m.soft = ink ? double(softPx) / ink : 0;
        return m;
    }
    void commandBarGlyphsAre85PercentOfTheOldSize_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false; QTest::newRow("dark") << true;
    }
    void commandBarGlyphsAre85PercentOfTheOldSize() {
        QFETCH(bool, dark);
        setScheme(dark);
        QCOMPARE(ExplorerTokens::kCommandGlyphScale, 0.85);   // the ONE constant (all layers of the Windows theme and Fluent draw under it)
        QVERIFY2(!qApp->property("explorerCommandGlyphScale").isValid(), "the test override must be off by default");
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        startWindow(w);
        const qreal r = w.devicePixelRatioF();
        for(const char* act : {"actionCopy", "actionCut", "actionRename", "actionDelete", "actionPaste"}) if(auto* a = w.findChild<QAction*>(QString::fromLatin1(act))) a->setEnabled(true);
        const QColor bg(QLatin1String(ExplorerTokens::chrome(dark).commandBg));
        parkMouseAway(w);
        const QStringList names{QStringLiteral("explorerNew"), QStringLiteral("explorerCut"), QStringLiteral("explorerCopy"), QStringLiteral("explorerPaste"), QStringLiteral("explorerRename"),
                                QStringLiteral("explorerShare"), QStringLiteral("explorerDelete"), QStringLiteral("explorerSort"), QStringLiteral("explorerView"), QStringLiteral("explorerDetails")};   // not "···": its dots are the Windows-measured ones at final size (moreButtonMatchesTheWindowsMeasure)
        QList<QToolButton*> buttons; for(const auto& n : names) { auto* b = w.findChild<QToolButton*>(n); QVERIFY2(b, qPrintable(n)); buttons << b; }
        QList<QSize> sizesBefore; for(auto* b : buttons) sizesBefore << b->size();
        // the same glyphs at the old size (override 1.0) and at the shipped size
        qApp->setProperty("explorerCommandGlyphScale", 1.0);
        const auto restore = qScopeGuard([] { qApp->setProperty("explorerCommandGlyphScale", QVariant()); });
        QList<GlyphMeasure> base; for(auto* b : buttons) { b->update(); base << measureGlyph(w, b, bg); }
        qApp->setProperty("explorerCommandGlyphScale", QVariant());
        QList<GlyphMeasure> now; for(auto* b : buttons) { b->update(); now << measureGlyph(w, b, bg); }
        QStringList problems;
        double ratioSum = 0; int ratioN = 0;
        for(int i = 0; i < buttons.size(); ++i) {
            const GlyphMeasure &o = base[i], &n = now[i];
            const QString name = names[i];
            if(o.box.isEmpty() || n.box.isEmpty()) { problems << name + QStringLiteral(": no glyph ink"); continue; }
            // 0.85 x the old ink (device px): the glyph is snapped to whole device pixels (+-1 px each side with the antialiasing edge)
            const double tolPx = 2.0;   // per glyph: the ink of 14-30 px glyphs is read to +-1 device px at each edge (antialiasing of fractional edges)
            if(qAbs(n.box.width() - 0.85 * o.box.width()) > tolPx || qAbs(n.box.height() - 0.85 * o.box.height()) > tolPx)
                problems << QStringLiteral("%1: ink %2x%3 -> %4x%5 device px, want 0.85x (%6x%7)").arg(name).arg(o.box.width()).arg(o.box.height()).arg(n.box.width()).arg(n.box.height()).arg(0.85 * o.box.width(), 0, 'f', 1).arg(0.85 * o.box.height(), 0, 'f', 1);
            // same centre (<= 1 device px: odd box differences at 1x are floored)
            if(qAbs(n.box.center().x() - o.box.center().x()) > 1.0 || qAbs(n.box.center().y() - o.box.center().y()) > 1.0)
                problems << QStringLiteral("%1: centre moved from %2,%3 to %4,%5").arg(name).arg(o.box.center().x()).arg(o.box.center().y()).arg(n.box.center().x()).arg(n.box.center().y());
            // spacing: the label (next ink cluster) did not move, the button kept its size
            if(o.textLeft != n.textLeft) problems << QStringLiteral("%1: label moved %2 -> %3").arg(name).arg(o.textLeft).arg(n.textLeft);
            if(buttons[i]->size() != sizesBefore[i]) problems << name + QStringLiteral(": button size changed");
            // legible: an enabled glyph keeps >= 3:1 against the bar (disabled ones are faded on purpose)
            if(buttons[i]->isEnabled() && contrast(n.peak, bg) < 3.0) problems << QStringLiteral("%1: glyph contrast %2 < 3").arg(name).arg(contrast(n.peak, bg), 0, 'f', 2);
            for(const auto& pair : {qMakePair(o.box.width(), n.box.width()), qMakePair(o.box.height(), n.box.height())}) if(pair.first >= 10) { ratioSum += pair.second / pair.first; ++ratioN; }
            qInfo("GLYPH %s dpr %.2f %s: old %.0fx%.0f new %.0fx%.0f (device px) ratio %.2f/%.2f soft %.2f -> %.2f contrast %.1f", dark ? "dark" : "light", r, qPrintable(name), o.box.width(), o.box.height(), n.box.width(), n.box.height(),
                  n.box.width() / o.box.width(), n.box.height() / o.box.height(), o.soft, n.soft, contrast(n.peak, bg));
            // sharpness: the glyph is snapped to whole device pixels, so only the art's own antialiasing is left (strokes of vector art at 13.6 are not on the
            // pixel grid): it must not turn into a smear (soft = share of the ink pixels that are not near full strength)
            if(n.soft > 0.85 || n.soft > o.soft + 0.7) problems << QStringLiteral("%1: edges too soft (soft %2 -> %3)").arg(name).arg(o.soft).arg(n.soft);
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("\n"))));
        QVERIFY(ratioN >= 12);
        QVERIFY2(qAbs(ratioSum / ratioN - 0.85) <= 0.04, qPrintable(QStringLiteral("mean glyph ratio %1 over %2 measures, want 0.85 +- 0.04").arg(ratioSum / ratioN).arg(ratioN)));
        // the dropdown menus keep their icons: the QActions' own icons (shown by menus) are not scaled by the command bar
        auto* more = w.findChild<QToolButton*>(QStringLiteral("explorerMore")); QVERIFY(more && more->menu());
        auto* copy = w.findChild<QAction*>(QStringLiteral("actionCopy")); QVERIFY(copy);
        const auto inkOf = [&](const QIcon& icon) {
            const QImage im = icon.pixmap(QSize(16, 16)).toImage().convertToFormat(QImage::Format_ARGB32);
            QRect bb; for(int y = 0; y < im.height(); ++y) for(int x = 0; x < im.width(); ++x) if(qAlpha(im.pixel(x, y)) > 40) bb |= QRect(x, y, 1, 1);
            return bb;
        };
        const QRect menuInk = inkOf(more->menu()->actions().first()->icon()), copyInk = inkOf(copy->icon());
        qApp->setProperty("explorerCommandGlyphScale", 1.0);
        QCOMPARE(inkOf(more->menu()->actions().first()->icon()), menuInk);
        QCOMPARE(inkOf(copy->icon()), copyInk);
    }
    // ---- wave 19, item B: the "···" button ("botão de configurações": its menu ends in Opções) recreated to the Windows 11 measure ----
    // Reference (VM, build 26300, 96 dpi, .state/p8/w19-ref/settings-btn/): 40x36 plate radius 4, hover #272727 / pressed #222222 on the #191919 bar (dark),
    // three dots d 3.1 px, pitch 6.23 px, row 0.74 px below the plate centre, tooltip "Ver mais".
    void moreButtonMatchesTheWindowsMeasure_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false; QTest::newRow("dark") << true;
    }
    void moreButtonMatchesTheWindowsMeasure() {
        QFETCH(bool, dark);
        setScheme(dark);
        const auto& pl = ExplorerTokens::morePlate(dark);
        QTemporaryDir fx; QVERIFY(fx.isValid());
        MainWindow w(fp(fx.path()));
        startWindow(w);
        auto* more = named<QToolButton>(w, "explorerMore"); QVERIFY(more && more->menu());
        QCOMPARE(more->size(), QSize(ExplorerTokens::kMoreButtonWidth, ExplorerTokens::kCommandBarHeight - 10));   // 40 x 36
        QCOMPARE(more->toolTip(), QStringLiteral("Ver mais"));   // the Windows tooltip (was "Mais")
        QCOMPARE(more->accessibleName(), QStringLiteral("Ver mais"));
        const qreal r = w.devicePixelRatioF();
        const QPoint o = more->mapTo(&w, QPoint());
        const QColor barBg(QLatin1String(ExplorerTokens::chrome(dark).commandBg));
        const QColor dotColour(QLatin1String(pl.dots));
        const auto grab = [&] { return w.grab().toImage().convertToFormat(QImage::Format_RGB32); };
        const auto px = [&](const QImage& im, double lx, double ly) { return im.pixelColor(qFloor((o.x() + lx) * r), qFloor((o.y() + ly) * r)); };   // the device pixel that CONTAINS the logical point
        const auto near = [](const QColor& a, const QString& hex, int tol = 3) { const QColor b(hex); return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue()) <= tol; };
        // ---- normal: three dots, measured by coverage
        QTest::mouseMove(more, more->rect().center()); QTest::qWait(80);   // enter + leave: no stale hover from a previous window at the same place
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(120);
        if(more->underMouse()) { QEvent leave(QEvent::Leave); QApplication::sendEvent(more, &leave); QTest::qWait(60); }   // a pointer left over by the previous test of the process
        QVERIFY2(!more->underMouse(), "pointer parked away");
        QImage im = grab();
        const auto dist = [](const QColor& a, const QColor& b) { return double(qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue())); };
        const double full = dist(dotColour, barBg);
        QVERIFY2(full > 150, "the dots must contrast with the bar");
        QList<double> colSum(qRound(more->width() * r), 0.0), colX(colSum.size(), 0.0), colY(colSum.size(), 0.0);
        for(int x = 0; x < colSum.size(); ++x) for(int y = 0; y < qRound(more->height() * r); ++y) {
            const QColor p = im.pixelColor(qRound(o.x() * r) + x, qRound(o.y() * r) + y);
            const double wgt = qBound(0.0, dist(p, barBg) / full, 1.0);
            colSum[x] += wgt; colY[x] += wgt * (y + 0.5);
        }
        struct Dot { double area = 0, cx = 0, cy = 0; };
        QList<Dot> dots; Dot cur; bool in = false;
        for(int x = 0; x <= colSum.size(); ++x) {
            const double v = x < colSum.size() ? colSum[x] : 0.0;
            if(v > 0.05) { in = true; cur.area += v; cur.cx += v * (x + 0.5); cur.cy += colY[x]; }
            else if(in) { cur.cx /= cur.area; cur.cy /= cur.area; dots << cur; cur = Dot(); in = false; }
        }
        if(dots.size() != 3) im.copy(QRect(QPoint(qRound(o.x() * r) - 10, qRound(o.y() * r) - 10), QSize(qRound(more->width() * r) + 20, qRound(more->height() * r) + 20))).save(QStringLiteral("/home/pedro/.hermes/cache/scratch/w19c-moredbg-%1.png").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
        QCOMPARE(dots.size(), 3);
        const double plateCx = more->width() / 2.0, plateCy = more->height() / 2.0;
        for(int i = 0; i < 3; ++i) {
            const double d = 2 * std::sqrt(dots[i].area / M_PI) / r;
            QVERIFY2(qAbs(d - ExplorerTokens::kMoreDotDiameter) <= 0.35, qPrintable(QStringLiteral("dot %1 diameter %2 px, Windows 3.1").arg(i).arg(d)));
            QVERIFY2(qAbs(dots[i].cx / r - (plateCx + (i - 1) * ExplorerTokens::kMoreDotPitch)) <= 0.5, qPrintable(QStringLiteral("dot %1 x %2 (centre %3 pitch %4)").arg(i).arg(dots[i].cx / r).arg(plateCx).arg(ExplorerTokens::kMoreDotPitch)));
            QVERIFY2(qAbs(dots[i].cy / r - (plateCy + ExplorerTokens::kMoreDotsBelowCentre)) <= 0.6, qPrintable(QStringLiteral("dot %1 y %2, plate centre %3 + 0.74").arg(i).arg(dots[i].cy / r).arg(plateCy)));
        }
        QVERIFY2(qAbs((dots[1].cx - dots[0].cx) / r - ExplorerTokens::kMoreDotPitch) <= 0.4 && qAbs((dots[2].cx - dots[1].cx) / r - ExplorerTokens::kMoreDotPitch) <= 0.4, "dot pitch 6.23");
        // ink colour: the core of the middle dot is the measured colour (#ffffff dark / #1b1b1b light)
        QVERIFY2(near(px(im, plateCx, plateCy + 0.74), QLatin1String(pl.dots), 40), qPrintable(px(im, plateCx, plateCy + 0.74).name()));
        // ---- hover plate = measured fill; radius 4 (corner pixel is the bar). At DPR 2 the 800 px offscreen screen does not reach the button (the pointer
        // cannot be placed on it): the plate colours are then checked at DPR 1 / 1.5 only.
        const bool reachable = more->screen()->geometry().contains(more->mapToGlobal(more->rect().center()));
        if(reachable) {
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(9, 7)); QTest::qWait(40);
        QTest::mouseMove(more, QPoint(10, 10)); QTest::qWait(120); QTest::mouseMove(more, more->rect().center()); QTest::qWait(120);
        if(!more->underMouse()) { QEnterEvent enter(more->rect().center(), more->mapTo(&w, more->rect().center()), more->mapToGlobal(more->rect().center())); QApplication::sendEvent(more, &enter); QTest::qWait(120); }
        im = grab();
        QVERIFY2(near(px(im, 8, 18), QLatin1String(pl.hover)), qPrintable(QStringLiteral("hover plate %1, want %2").arg(px(im, 8, 18).name(), QLatin1String(pl.hover))));
        QVERIFY2(near(px(im, 20, 3), QLatin1String(pl.hover)), "hover plate, top middle");
        QVERIFY2(more->underMouse(), qPrintable(QStringLiteral("hover not delivered; cursor %1,%2 button at %3,%4").arg(QCursor::pos().x()).arg(QCursor::pos().y()).arg(more->mapToGlobal(QPoint()).x()).arg(more->mapToGlobal(QPoint()).y())));
        QVERIFY2(dist(px(im, 0.5, 0.5), barBg) < dist(px(im, 0.5, 0.5), QColor(QLatin1String(pl.hover))), "radius 4: the plate corner pixel is the bar");
        QVERIFY2(near(px(im, 4.5, 0.5), QLatin1String(pl.hover), 8), "radius 4: the plate reaches the top edge 4 px in");
        // ---- pressed fill while the menu is open (the plate is held down)
        bool ran = false;
        QTimer::singleShot(250, more->menu(), [&] {
            const auto closeMenu = qScopeGuard([&] { more->menu()->close(); });
            ran = true;
            QVERIFY(more->menu()->isVisible());
            const QImage open = grab();
            QVERIFY2(near(px(open, 8, 18), QLatin1String(pl.pressed)), qPrintable(QStringLiteral("pressed plate %1, want %2").arg(px(open, 8, 18).name(), QLatin1String(pl.pressed))));
        });
        more->showMenu();
        QVERIFY(ran);
        }
        // ---- the menu is the one it was: same rows, Opções last, hanging from the button's right edge
        QStringList rows; for(auto* a : more->menu()->actions()) if(!a->isSeparator() && a->isVisible()) rows << a->text();
        QVERIFY2(rows.contains(QStringLiteral("Selecionar tudo")) && rows.contains(QStringLiteral("Limpar seleção")) && rows.contains(QStringLiteral("Inverter seleção")) && rows.contains(QStringLiteral("Propriedades")), qPrintable(rows.join(QLatin1Char('|'))));
        QCOMPARE(rows.last(), QStringLiteral("Opções"));
    }
private Q_SLOTS:
    // Evidence for docs/fidelity (not an assertion): with W11_SHOTS_DIR set, saves the whole window, the open Visualizar menu and the open chevron menu.
    void captureWave11Evidence() {
        const QByteArray dir = qgetenv("W11_SHOTS_DIR");
        if(dir.isEmpty()) QSKIP("W11_SHOTS_DIR not set");
        for(const bool dark : {false, true}) for(const int width : {1920, 1280}) {
            setScheme(dark);
            QTemporaryDir fx; QVERIFY(fx.isValid());
            MainWindow w(fp(fx.path()));
            startWindow(w);
            w.resize(width, 700); QTest::qWait(200);
            const QString tag = QStringLiteral("%1/%2-%3-dpr%4").arg(QString::fromUtf8(dir), dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(width).arg(dpr());
            parkMouseAway(w);
            QVERIFY(w.grab().save(tag + QStringLiteral("-window.png")));
            const auto popup = [&](const char* name, const QString& suffix) {
                auto* button = named<QToolButton>(w, name); QVERIFY(button && button->menu());
                QMenu* menu = button->menu();
                menu->popup(button->mapToGlobal(QPoint(0, button->height())));
                QVERIFY(QTest::qWaitForWindowExposed(menu)); QTest::qWait(100);
                QTest::mouseMove(menu, QPoint(menu->width() - 2, 2));
                QVERIFY(menu->grab().save(tag + suffix));
                menu->close();
            };
            popup("explorerView", QStringLiteral("-menu-view.png"));
            popup("explorerAdvanced", QStringLiteral("-menu-chevron.png"));
        }
    }
    // Evidence of wave 19 (not an assertion): with W19_SHOTS_DIR set, saves the whole window, the top-left strip in normal / hover / keyboard focus / menu
    // open, and the command bar (normal and hover on the Copiar/Colar/Mais buttons), per theme at the current DPR.
    void captureWave19Evidence() {
        const QByteArray dir = qgetenv("W19_SHOTS_DIR");
        if(dir.isEmpty()) QSKIP("W19_SHOTS_DIR not set");
        for(const bool dark : {false, true}) {
            setScheme(dark);
            QTemporaryDir fx; QVERIFY(fx.isValid());
            MainWindow w(fp(fx.path()));
            startWindow(w);
            w.resize(1104, 500); QTest::qWait(200);
            w.addTab(fp(fx.path())); w.addTab(fp(fx.path())); QTest::qWait(250);
            const QString tag = QStringLiteral("%1/%2-dpr%3").arg(QString::fromUtf8(dir), dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr());
            auto* adv = named<QToolButton>(w, "explorerAdvanced"); QVERIFY(adv);
            const qreal r = w.devicePixelRatioF();
            const auto strip = [&](const QString& name) {
                const QImage im = w.grab().toImage();
                QVERIFY(im.copy(0, 0, qRound(460 * r), qRound(90 * r)).save(tag + QStringLiteral("-strip-") + name + QStringLiteral(".png")));
            };
            parkMouseAway(w); QVERIFY(w.grab().save(tag + QStringLiteral("-window.png")));
            strip(QStringLiteral("normal"));
            QTest::mouseMove(adv, QPoint(14, 14)); QTest::qWait(80); strip(QStringLiteral("hover"));
            parkMouseAway(w); w.activateWindow(); adv->setFocus(Qt::TabFocusReason); QTest::qWait(80); strip(QStringLiteral("focus"));
            QTimer::singleShot(250, adv->menu(), [&] {
                const QImage im = w.grab().toImage();
                im.copy(0, 0, qRound(460 * r), qRound(90 * r)).save(tag + QStringLiteral("-strip-open.png"));
                adv->menu()->grab().save(tag + QStringLiteral("-menu.png"));
                adv->menu()->close();
            });
            adv->showMenu();
            adv->clearFocus(); parkMouseAway(w);
            const auto bar = [&](const QString& name) {
                auto* commands = w.findChild<QToolBar*>(QStringLiteral("explorerCommands")); QVERIFY(commands);
                const QImage im = w.grab().toImage();
                const QRect rc(commands->mapTo(&w, QPoint()), commands->size());
                QVERIFY(im.copy(QRect(rc.x() * r, rc.y() * r, rc.width() * r, rc.height() * r)).save(tag + QStringLiteral("-cmdbar-") + name + QStringLiteral(".png")));
            };
            bar(QStringLiteral("normal"));
            for(const char* n : {"explorerMore", "explorerNew"}) {
                auto* b = named<QToolButton>(w, n); QVERIFY(b);
                parkMouseAway(w); QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(9, 7)); QTest::qWait(40);
                QTest::mouseMove(b, QPoint(10, 10)); QTest::qWait(100); QTest::mouseMove(b, b->rect().center()); QTest::qWait(100);
                if(!b->underMouse()) { QEnterEvent enter(b->rect().center(), b->mapTo(&w, b->rect().center()), b->mapToGlobal(b->rect().center())); QApplication::sendEvent(b, &enter); QTest::qWait(100); }
                bar(QString::fromLatin1(n));
            }
            parkMouseAway(w);
            auto* more = named<QToolButton>(w, "explorerMore"); QVERIFY(more && more->menu());
            QTimer::singleShot(250, more->menu(), [&] { more->menu()->grab().save(tag + QStringLiteral("-more-menu.png")); more->menu()->close(); });
            more->showMenu();
        }
    }
private:
    static void parkMouseAway(MainWindow& w) { QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(40); }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("bars-test"));
    const auto folderConfig = (home.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    BarsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_bars.moc"
