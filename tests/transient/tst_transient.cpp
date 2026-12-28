// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Lot L7: transient menus and popups (drop menu, tab menu, tooltips, suggestion popup of the address bar), light and dark, pt-BR and en,
// at the device pixel ratio / font scale the ctest entry sets. Measurements: .state/p8/w8-ref/M-F/RESUMO.md, .state/p8/w11-ref/2-tooltips.
// The windows carry the app's REAL style sheet (a bare QWidget{color} rule overrides palettes: the L1 lesson), so every contrast below is
// read from pixels of the real thing, never from a palette. Captures: TRANSIENT_SHOTS=<dir>.
#include "explorerscroll.h"
#include "application.h"
#include "appcatalogue.h"
#include "exploreranimation.h"
#include "explorercontextmenu.h"
#include "explorerchrome.h"
#include "explorericons.h"
#include "explorermessagebox.h"
#include "explorertokens.h"
#include "explorertransient.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/pathedit.h>

#include <QCompleter>
#include <QDir>
#include <QFile>
#include <QHelpEvent>
#include <QHoverEvent>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QSignalSpy>
#include <QStringListModel>
#include <QTabBar>
#include <QTemporaryDir>
#include <QToolButton>
#include <QToolTip>
#include <QtTest>
#include <cmath>

using namespace PCManFM;
namespace ET = PCManFM::ExplorerTransient;

namespace {
Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
double dprNow() { return qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble(); }
double fontScale() { return qEnvironmentVariable("TRANSIENT_FONT_SCALE", QStringLiteral("1")).toDouble(); }
bool near(int a, int b, int tol = 1) { return qAbs(a - b) <= tol; }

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

double luminance(const QColor& c) {
    const auto lin = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}
double contrast(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}
// Pixel at a LOGICAL position of a grab (device pixels = logical x devicePixelRatio).
QColor px(const QImage& im, double x, double y) {
    const double r = im.devicePixelRatio();
    return im.pixelColor(qBound(0, qRound(x * r), im.width() - 1), qBound(0, qRound(y * r), im.height() - 1));
}
// The ink of a text: the pixel of `logical` (a rect in logical px) that differs most from `bg`; its contrast against `bg`.
double inkContrast(const QImage& im, const QRectF& logical, const QColor& bg) {
    double best = 1.0;
    const double r = im.devicePixelRatio();
    for(int y = qRound(logical.top() * r); y <= qRound(logical.bottom() * r); ++y)
        for(int x = qRound(logical.left() * r); x <= qRound(logical.right() * r); ++x) {
            if(x < 0 || y < 0 || x >= im.width() || y >= im.height()) continue;
            best = qMax(best, contrast(im.pixelColor(x, y), bg));
        }
    return best;
}
QString hexOf(const QColor& c) { return c.name(); }
bool closeTo(const QColor& a, const QString& hex, int tol = 2) {
    const QColor b(hex);
    return qAbs(a.red() - b.red()) <= tol && qAbs(a.green() - b.green()) <= tol && qAbs(a.blue() - b.blue()) <= tol;
}
QChar mnemonicOf(const QString& text) {
    for(int i = 0; i + 1 < text.size(); ++i)
        if(text[i] == QLatin1Char('&')) { if(text[i + 1] == QLatin1Char('&')) { ++i; continue; } return text[i + 1].toLower(); }
    return QChar();
}
QString plain(QString text) {
    const int tab = text.indexOf(QLatin1Char('\t'));
    if(tab >= 0) text.truncate(tab);
    text.replace(QLatin1String("&&"), QLatin1String("\x01"));
    text.remove(QLatin1Char('&'));
    return text.replace(QLatin1Char('\x01'), QLatin1Char('&'));
}
QStringList labels(const QMenu* menu) {
    QStringList out;
    for(const QAction* a : menu->actions()) out << (a->isSeparator() ? QStringLiteral("-") : plain(a->text()));
    return out;
}
QWidget* visibleTip() {
    for(QWidget* w : QApplication::topLevelWidgets())
        if(w->isVisible() && w->inherits("QTipLabel")) return w;
    return nullptr;
}
QString hotRowReport(const QImage& im, QListView* pop, double w0, const QString& want) {
    const QRect r = pop->visualRect(pop->model()->index(1, 0));
    return QStringLiteral("the current row is highlighted: %1 / %2, want %3 (dpr %4, popup %5x%6, row1 at %7,%8 %9x%10)")
        .arg(hexOf(px(im, w0 / 2, 60)), hexOf(px(im, w0 - 20, 60)), want).arg(im.devicePixelRatio()).arg(pop->width()).arg(pop->height())
        .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
}
}  // namespace

// A faithful copy of libfm's Fm::DndActionMenu (the class is not exported by the library, so the test cannot instantiate the real one;
// the end-to-end test below drives the real one through a drop on the folder view). Same class name, same rows, same context for tr().
namespace Fm {
class DndActionMenu : public QMenu {
    Q_OBJECT
public:
    explicit DndActionMenu(Qt::DropActions possible, QWidget* parent = nullptr) : QMenu(parent) {
        if(possible.testFlag(Qt::CopyAction)) addAction(QIcon::fromTheme(QStringLiteral("edit-copy")), tr("Copy here"));
        if(possible.testFlag(Qt::MoveAction)) addAction(tr("Move here"));
        if(possible.testFlag(Qt::LinkAction)) addAction(tr("Create symlink here"));
        addSeparator();
        addAction(possible ? tr("Cancel") : tr("Cannot drop here"));
    }
};
}  // namespace Fm

class TransientTest : public QObject {
    Q_OBJECT
    QString shots_ = qEnvironmentVariable("TRANSIENT_SHOTS");
    QTemporaryDir fx_;
    std::unique_ptr<MainWindow> win_;

    void save(const QImage& im, const QString& name) {
        if(shots_.isEmpty()) return;
        QDir().mkpath(shots_);
        im.save(shots_ + QLatin1Char('/') + name + QStringLiteral(".png"));
    }
    MainWindow* open(bool dark, const QString& path = QString()) {
        win_.reset();
        setScheme(dark);
        win_.reset(new MainWindow(fp(path.isEmpty() ? fx_.path() : path)));
        win_->resize(1104, 642);
        win_->show();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(win_.get())); }();
        win_->activateWindow();
        QTest::qWait(250);
        return win_.get();
    }
    // The window with a transient top-level (menu, tip, popup) drawn where it sits: for the side-by-side look against the VM captures.
    void composite(MainWindow* w, QWidget* top, const QString& name) {
        if(shots_.isEmpty() || !top) return;
        QImage base = w->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const QImage over = top->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter p(&base);
        const QPoint at = top->mapToGlobal(QPoint(0, 0)) - w->mapToGlobal(QPoint(0, 0));
        p.drawImage(QPointF(at) * base.devicePixelRatio(), over);
        p.end();
        save(base, name);
    }
    static QImage grabOf(QWidget* w) { return w->grab().toImage().convertToFormat(QImage::Format_ARGB32); }
    // Shows a menu without blocking, lets the style settle.
    static void showMenu(QMenu& menu, const QPoint& at) {
        menu.popup(at);
        QTest::qWaitForWindowExposed(&menu);
        QTest::qWait(80);
    }
    // The grab of a menu and the contrast of every enabled row's ink against the menu fill.
    void checkMenuContrast(QMenu& menu, const QString& what, double floor = 4.5) {
        const QImage im = grabOf(&menu);
        const QColor fill = px(im, menu.width() - 6, menu.height() / 2);
        for(QAction* a : menu.actions()) {
            if(a->isSeparator() || !a->isEnabled()) continue;
            const QRect r = menu.actionGeometry(a);
            const QRectF text(r.left() + 30, r.top() + 4, qMax(10, r.width() - 80), r.height() - 8);
            const double c = inkContrast(im, text, fill);
            QVERIFY2(c >= floor, qPrintable(QStringLiteral("%1 \"%2\": ink %3:1 < %4:1 on %5").arg(what, plain(a->text())).arg(c, 0, 'f', 2).arg(floor).arg(hexOf(fill))));
        }
        // the row under the pointer / keyboard (hover fill)
        for(QAction* a : menu.actions()) {
            if(a->isSeparator() || !a->isEnabled()) continue;
            menu.setActiveAction(a);
            QTest::qWait(30);
            const QImage hot = grabOf(&menu);
            const QRect r = menu.actionGeometry(a);
            const QColor rowFill = px(hot, r.right() - 8, r.center().y());
            const QRectF text(r.left() + 30, r.top() + 4, qMax(10, r.width() - 80), r.height() - 8);
            const double c = inkContrast(hot, text, rowFill);
            QVERIFY2(c >= floor, qPrintable(QStringLiteral("%1 hovered \"%2\": ink %3:1 < %4:1 on %5").arg(what, plain(a->text())).arg(c, 0, 'f', 2).arg(floor).arg(hexOf(rowFill))));
        }
        menu.setActiveAction(nullptr);
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fx_.isValid());
        QDir d(fx_.path());
        for(int i = 0; i < 3; ++i) d.mkdir(QStringLiteral("pasta%1").arg(i));
        for(int i = 0; i < 25; ++i) { QFile f(d.filePath(QStringLiteral("f%1.txt").arg(i, 3, 10, QLatin1Char('0')))); f.open(QIODevice::WriteOnly); f.write("x"); }
        if(fontScale() != 1.0) { QFont f = QApplication::font(); f.setPointSizeF(f.pointSizeF() * fontScale()); QApplication::setFont(f); }
    }
    void cleanup() { QToolTip::hideText(); }
    void cleanupTestCase() { win_.reset(); }

    // ================================================================ (1) drop menu ================================================
    void dropMenuTextsAndOrderInPortugueseAndEnglish() {
        for(const QString& locale : {QString(), QStringLiteral("en")}) {
            AppCatalogue cat(locale);
            QVERIFY2(cat.ok(), qPrintable(locale));
            QMenu menu;
            const auto a = ET::fillDropMenu(&menu, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction);
            const QStringList want = locale.isEmpty()
                ? QStringList{QStringLiteral("Copiar aqui"), QStringLiteral("Mover para cá"), QStringLiteral("Criar atalhos aqui"), QStringLiteral("-"), QStringLiteral("Cancelar")}
                : QStringList{QStringLiteral("Copy here"), QStringLiteral("Move here"), QStringLiteral("Create shortcuts here"), QStringLiteral("-"), QStringLiteral("Cancel")};
            QCOMPARE(labels(&menu), want);
            QVERIFY(a.copy && a.move && a.link && a.cancel);
            QVERIFY(menu.actions().at(3)->isSeparator());
        }
    }
    void dropMenuOffersOnlyWhatIsPossible() {
        QMenu m1; auto a1 = ET::fillDropMenu(&m1, Qt::CopyAction | Qt::MoveAction);
        QCOMPARE(labels(&m1), (QStringList{QStringLiteral("Copiar aqui"), QStringLiteral("Mover para cá"), QStringLiteral("-"), QStringLiteral("Cancelar")}));
        QVERIFY(!a1.link);
        QMenu m2; ET::fillDropMenu(&m2, Qt::MoveAction);
        QCOMPARE(labels(&m2), (QStringList{QStringLiteral("Mover para cá"), QStringLiteral("-"), QStringLiteral("Cancelar")}));
        QMenu m3; ET::fillDropMenu(&m3, Qt::IgnoreAction);
        QCOMPARE(labels(&m3), (QStringList{QStringLiteral("-"), QStringLiteral("Cancelar")}));
    }
    void dropMenuMnemonicsAreUniqueAndTheLetterActs() {
        for(const QString& locale : {QString(), QStringLiteral("en")}) {
            AppCatalogue cat(locale);
            MainWindow* w = open(false);
            QMenu menu(w);
            const auto a = ET::fillDropMenu(&menu, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction);
            QSet<QChar> seen;
            for(QAction* act : menu.actions()) {
                if(act->isSeparator()) continue;
                const QChar m = mnemonicOf(act->text());
                QVERIFY2(!m.isNull(), qPrintable(act->text()));
                QVERIFY2(!seen.contains(m), qPrintable(QStringLiteral("repeated mnemonic in \"%1\"").arg(act->text())));
                seen.insert(m);
            }
            QSignalSpy spy(a.move, &QAction::triggered);
            showMenu(menu, w->mapToGlobal(QPoint(300, 200)));
            QTest::keyClick(&menu, mnemonicOf(a.move->text()).toLatin1());
            QTRY_COMPARE(spy.count(), 1);
            QVERIFY(!menu.isVisible());
        }
    }
    void dropMenuOpensWithNothingChosenNothingBoldAndEnterDoesNothing() {
        MainWindow* w = open(false);
        QMenu menu(w);
        const auto a = ET::fillDropMenu(&menu, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction);
        QSignalSpy spy(&menu, &QMenu::triggered);
        showMenu(menu, w->mapToGlobal(QPoint(300, 200)));
        QVERIFY(!menu.activeAction());                       // nothing is the default: no destructive row is armed
        for(QAction* act : menu.actions()) QVERIFY2(!act->font().bold() && !act->isChecked(), qPrintable(act->text()));
        // Qt's QMenu answers the first Enter by arming the FIRST row (it does not trigger anything); that row is Copy, never Move
        QTest::keyClick(&menu, Qt::Key_Return);
        QTest::qWait(50);
        QCOMPARE(spy.count(), 0);
        QVERIFY(menu.isVisible());
        QCOMPARE(menu.activeAction(), a.copy);
        menu.setActiveAction(nullptr);
        // the destructive row (Move) is never the first one the arrow keys reach
        QTest::keyClick(&menu, Qt::Key_Down);
        QCOMPARE(menu.activeAction(), a.copy);
        menu.close();
    }
    void dropMenuKeyboardArrowsEnterAndEscape() {
        MainWindow* w = open(false);
        {   // arrows + Enter reach Criar atalhos (third row), Esc closes without a choice
            QMenu menu(w);
            const auto a = ET::fillDropMenu(&menu, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction);
            QSignalSpy spy(a.link, &QAction::triggered);
            showMenu(menu, w->mapToGlobal(QPoint(300, 200)));
            QTest::keyClick(&menu, Qt::Key_Down); QTest::keyClick(&menu, Qt::Key_Down); QTest::keyClick(&menu, Qt::Key_Down);
            QCOMPARE(menu.activeAction(), a.link);
            QTest::keyClick(&menu, Qt::Key_Down);                        // skips the separator
            QCOMPARE(menu.activeAction(), a.cancel);
            QTest::keyClick(&menu, Qt::Key_Up);
            QCOMPARE(menu.activeAction(), a.link);
            QTest::keyClick(&menu, Qt::Key_Return);
            QTRY_COMPARE(spy.count(), 1);
        }
        QMenu menu(w);
        ET::fillDropMenu(&menu, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction);
        QSignalSpy spy(&menu, &QMenu::triggered);
        showMenu(menu, w->mapToGlobal(QPoint(300, 200)));
        QTest::keyClick(&menu, Qt::Key_Down);
        QTest::keyClick(&menu, Qt::Key_Escape);
        QTRY_VERIFY(!menu.isVisible());
        QCOMPARE(spy.count(), 0);
        // modal flavour: Esc -> IgnoreAction, Cancel -> IgnoreAction, the rows -> their action
        for(const auto& tc : std::vector<std::pair<int, Qt::DropAction>>{{-1, Qt::IgnoreAction}, {1, Qt::CopyAction}, {2, Qt::MoveAction}, {3, Qt::LinkAction}, {4, Qt::IgnoreAction}}) {
            QTimer::singleShot(150, [tc] {
                QMenu* m = nullptr;
                for(QWidget* top : QApplication::topLevelWidgets()) if(auto* mm = qobject_cast<QMenu*>(top); mm && mm->isVisible()) m = mm;
                if(!m) return;
                if(tc.first < 0) { QTest::keyClick(m, Qt::Key_Escape); return; }
                for(int i = 0; i < tc.first; ++i) QTest::keyClick(m, Qt::Key_Down);
                QTest::keyClick(m, Qt::Key_Return);
            });
            QCOMPARE(ET::askDropAction(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, w->mapToGlobal(QPoint(300, 200)), w), tc.second);
        }
    }
    void libfmDropMenuIsDressedWithTheSameTextsAndStyle() {
        for(const QString& locale : {QString(), QStringLiteral("en")}) {
            AppCatalogue cat(locale);
            MainWindow* w = open(false);
            Fm::DndActionMenu menu(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, w);
            QVERIFY(ET::isLibfmDropMenu(&menu));
            showMenu(menu, w->mapToGlobal(QPoint(300, 200)));
            const QStringList want = locale.isEmpty()
                ? QStringList{QStringLiteral("Copiar aqui"), QStringLiteral("Mover para cá"), QStringLiteral("Criar atalhos aqui"), QStringLiteral("-"), QStringLiteral("Cancelar")}
                : QStringList{QStringLiteral("Copy here"), QStringLiteral("Move here"), QStringLiteral("Create shortcuts here"), QStringLiteral("-"), QStringLiteral("Cancel")};
            QCOMPARE(labels(&menu), want);
            QVERIFY(menu.actions().first()->icon().isNull());                 // libfm's copy row carried a theme icon
            QCOMPARE(menu.objectName(), QStringLiteral("explorerClassicMenu"));   // the same menu style as every classic menu
            QVERIFY(!menu.activeAction());
            menu.close();
        }
    }

    // The REAL libfm menu: a drop on a folder of the view (libfm's FolderView::childDropEvent -> DndActionMenu::askUser).
    void realDropOnAFolderShowsTheWindowsMenuAndEscapeCopiesNothing() {
        MainWindow* w = open(false);
        TabPage* page = w->currentPage();
        QVERIFY(page);
        auto* view = page->folderView()->childView();
        QTRY_VERIFY(view->model()->rowCount() >= 25);
        QModelIndex folder;
        for(int i = 0; i < view->model()->rowCount(); ++i) if(view->model()->index(i, 0).data().toString() == QStringLiteral("pasta0")) folder = view->model()->index(i, 0);
        QVERIFY(folder.isValid());
        QStringList seen; bool noIcon = false, classic = false, nothingArmed = false;
        QTimer::singleShot(300, [&] {
            for(QWidget* top : QApplication::topLevelWidgets()) {
                auto* m = qobject_cast<QMenu*>(top);
                if(!m || !m->isVisible() || !ET::isLibfmDropMenu(m)) continue;
                seen = labels(m);
                noIcon = m->actions().first()->icon().isNull();
                classic = m->objectName() == QLatin1String("explorerClassicMenu");
                nothingArmed = !m->activeAction();
                save(m->grab().toImage(), QStringLiteral("drop-menu-real"));
                QTest::keyClick(m, Qt::Key_Escape);
                return;
            }
        });
        auto* mime = new QMimeData;
        mime->setUrls({QUrl::fromLocalFile(fx_.path() + QStringLiteral("/f000.txt"))});
        const QPoint where = view->visualRect(folder).center();
        QDragEnterEvent enter(where, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &enter);
        QDragMoveEvent move(where, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &move);
        QDropEvent drop(QPointF(where), Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, mime, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &drop);
        QTest::qWait(700);
        delete mime;
        QCOMPARE(seen, (QStringList{QStringLiteral("Copiar aqui"), QStringLiteral("Mover para cá"), QStringLiteral("Criar atalhos aqui"), QStringLiteral("-"), QStringLiteral("Cancelar")}));
        QVERIFY(noIcon && classic && nothingArmed);
        QVERIFY(!QFile::exists(fx_.path() + QStringLiteral("/pasta0/f000.txt")));          // Esc: nothing was copied or moved
        QVERIFY(QFile::exists(fx_.path() + QStringLiteral("/f000.txt")));
    }

    // ================================================================ (2) tab menu =================================================
    void tabMenuTextsOrderAndStatesInPortugueseAndEnglish() {
        for(const QString& locale : {QString(), QStringLiteral("en")}) {
            AppCatalogue cat(locale);
            MainWindow* w = open(false);
            const QStringList want = locale.isEmpty()
                ? QStringList{QStringLiteral("Fechar guia"), QStringLiteral("Fechar outras guias"), QStringLiteral("Fechar guias à direita"), QStringLiteral("Duplicar guia")}
                : QStringList{QStringLiteral("Close tab"), QStringLiteral("Close other tabs"), QStringLiteral("Close tabs to the right"), QStringLiteral("Duplicate tab")};
            auto one = ET::buildTabMenu(w, 1, 0);
            QCOMPARE(labels(one.menu), want);
            QVERIFY(one.menu->actions().first()->text().endsWith(QStringLiteral("Ctrl+W")));   // the shortcut is shown on the right
            QVERIFY(one.close->isEnabled() && !one.closeOthers->isEnabled() && !one.closeRight->isEnabled() && one.duplicate->isEnabled());   // measured: 1 tab
            auto three0 = ET::buildTabMenu(w, 3, 0);
            QVERIFY(three0.closeOthers->isEnabled() && three0.closeRight->isEnabled());
            auto three2 = ET::buildTabMenu(w, 3, 2);
            QVERIFY(three2.closeOthers->isEnabled() && !three2.closeRight->isEnabled());      // nothing to the right of the last tab (INFERRED)
            QVERIFY(!one.close->icon().isNull() && !one.duplicate->icon().isNull());
            QVERIFY(one.closeOthers->icon().isNull() && one.closeRight->icon().isNull());     // measured: only Close tab and Duplicate tab have icons
            QCOMPARE(one.menu->actions().size(), 4);                                           // no separator, nothing else
            delete one.menu; delete three0.menu; delete three2.menu;
        }
    }
    // The tab menu is built for the frame of the CLICKED tab: "Fechar outras guias" / "Fechar guias à direita" act on that frame's tabs, never on
    // the other frame of a split view (review M7: they used activeViewFrame_).
    void tabMenuClosesTheTabsOfTheClickedFrameOfASplitView_data() {
        QTest::addColumn<int>("frame");
        QTest::addColumn<bool>("others");
        QTest::newRow("first frame, close others") << 0 << true;
        QTest::newRow("second frame, close others") << 1 << true;
        QTest::newRow("first frame, close right") << 0 << false;
        QTest::newRow("second frame, close right") << 1 << false;
    }
    void tabMenuClosesTheTabsOfTheClickedFrameOfASplitView() {
        QFETCH(int, frame);
        QFETCH(bool, others);
        MainWindow* w = open(false);
        QVERIFY(QMetaObject::invokeMethod(w, "on_actionSplitView_triggered", Qt::DirectConnection, Q_ARG(bool, true)));
        auto* splitter = w->findChild<QSplitter*>(QStringLiteral("viewSplitter"));
        QVERIFY(splitter);
        QList<ViewFrame*> frames;
        for(int i = 0; i < splitter->count(); ++i) if(auto* f = qobject_cast<ViewFrame*>(splitter->widget(i))) frames << f;
        QCOMPARE(frames.size(), 2);
        for(ViewFrame* f : frames) {
            while(f->getTabBar()->count() < 4) w->addTab(fp(fx_.path()), f);
            QCOMPARE(f->getTabBar()->count(), 4);
        }
        ViewFrame* clicked = frames.at(frame);
        ViewFrame* other = frames.at(1 - frame);
        // the clicked frame is NOT the one activeViewFrame_ points at in one of the two rows of each pair: both orders are exercised
        QTest::qWait(50);
        TabBar* bar = clicked->getTabBar();
        const QPoint at = bar->tabRect(1).center();
        bool used = false;
        QTimer poll;
        poll.setInterval(20);
        connect(&poll, &QTimer::timeout, this, [&] {
            for(QWidget* t : QApplication::topLevelWidgets()) {
                auto* m = qobject_cast<QMenu*>(t);
                if(!m || !m->isVisible() || m->objectName() != QLatin1String("explorerTabMenu")) continue;
                poll.stop();
                QAction* act = m->actions().value(others ? 1 : 2);   // Close other tabs / Close tabs to the right
                used = act && act->isEnabled();
                if(used) act->trigger();
                m->close();
                return;
            }
        });
        poll.start();
        Q_EMIT bar->customContextMenuRequested(at);
        poll.stop();
        QVERIFY2(used, "the tab menu did not open or the row was disabled");
        QCOMPARE(other->getTabBar()->count(), 4);                          // the other frame is untouched
        QCOMPARE(clicked->getTabBar()->count(), others ? 1 : 2);           // tabs 0..1 stay for "à direita", only the clicked one for "outras"
    }
    // (the same must hold with the frame that IS active: the second row of each pair above covers one order, this one forces the other)
    void tabMenuOfAnInactiveFrameDoesNotCloseTheActiveOnesTabs() {
        MainWindow* w = open(false);
        QVERIFY(QMetaObject::invokeMethod(w, "on_actionSplitView_triggered", Qt::DirectConnection, Q_ARG(bool, true)));
        auto* splitter = w->findChild<QSplitter*>(QStringLiteral("viewSplitter"));
        QVERIFY(splitter);
        ViewFrame* a = qobject_cast<ViewFrame*>(splitter->widget(0));
        ViewFrame* b = qobject_cast<ViewFrame*>(splitter->widget(1));
        QVERIFY(a && b);
        for(ViewFrame* f : {a, b}) while(f->getTabBar()->count() < 3) w->addTab(fp(fx_.path()), f);
        // make each frame active in turn through the focus the user would give it, click the OTHER one
        for(ViewFrame* active : {a, b}) {
            ViewFrame* inactive = active == a ? b : a;
            if(active->getStackedWidget()->currentWidget()) active->getStackedWidget()->currentWidget()->setFocus();
            QTest::qWait(30);
            const int activeTabs = active->getTabBar()->count();
            while(inactive->getTabBar()->count() < 3) w->addTab(fp(fx_.path()), inactive);
            const QPoint at = inactive->getTabBar()->tabRect(0).center();
            QTimer poll;
            poll.setInterval(20);
            connect(&poll, &QTimer::timeout, this, [&] {
                for(QWidget* t : QApplication::topLevelWidgets()) {
                    auto* m = qobject_cast<QMenu*>(t);
                    if(!m || !m->isVisible() || m->objectName() != QLatin1String("explorerTabMenu")) continue;
                    poll.stop();
                    if(QAction* act = m->actions().value(2)) act->trigger();   // Close tabs to the right of tab 0
                    m->close();
                    return;
                }
            });
            poll.start();
            Q_EMIT inactive->getTabBar()->customContextMenuRequested(at);
            poll.stop();
            QCOMPARE(active->getTabBar()->count(), activeTabs);
            QCOMPARE(inactive->getTabBar()->count(), 1);
            while(inactive->getTabBar()->count() < 3) w->addTab(fp(fx_.path()), inactive);
        }
    }
    // (N6) \"Fechar guia\" and \"Duplicar guia\" hold the frame of the click like the other two rows: if the frame is gone when the row is
    // chosen (split view switched off while the menu was open) they do nothing, they never touch a deleted frame.
    void tabMenuRowsOfAFrameThatWentAwayDoNothing_data() {
        QTest::addColumn<int>("row");
        QTest::newRow("Fechar guia") << 0;
        QTest::newRow("Duplicar guia") << 3;
    }
    void tabMenuRowsOfAFrameThatWentAwayDoNothing() {
        QFETCH(int, row);
        MainWindow* w = open(false);
        QVERIFY(QMetaObject::invokeMethod(w, "on_actionSplitView_triggered", Qt::DirectConnection, Q_ARG(bool, true)));
        auto* splitter = w->findChild<QSplitter*>(QStringLiteral("viewSplitter"));
        QVERIFY(splitter);
        ViewFrame* a = qobject_cast<ViewFrame*>(splitter->widget(0));
        ViewFrame* b = qobject_cast<ViewFrame*>(splitter->widget(1));
        QVERIFY(a && b);
        if(a->getStackedWidget()->currentWidget()) a->getStackedWidget()->currentWidget()->setFocus();
        QTest::qWait(30);
        while(b->getTabBar()->count() < 2) w->addTab(fp(fx_.path()), b);
        const int tabsOfA = a->getTabBar()->count();
        QPointer<ViewFrame> gone(b);
        bool acted = false, deleted = false;
        QTimer poll;
        poll.setInterval(20);
        connect(&poll, &QTimer::timeout, this, [&] {
            for(QWidget* t : QApplication::topLevelWidgets()) {
                auto* m = qobject_cast<QMenu*>(t);
                if(!m || !m->isVisible() || m->objectName() != QLatin1String("explorerTabMenu")) continue;
                poll.stop();
                QMetaObject::invokeMethod(w, "on_actionSplitView_triggered", Qt::DirectConnection, Q_ARG(bool, false));   // the frame is scheduled for deletion
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                deleted = gone.isNull();
                if(QAction* act = m->actions().value(row)) { acted = true; act->trigger(); }
                m->close();
                return;
            }
        });
        poll.start();
        Q_EMIT b->getTabBar()->customContextMenuRequested(b->getTabBar()->tabRect(0).center());
        poll.stop();
        QVERIFY2(acted, "the tab menu did not open");
        QVERIFY2(deleted, "the inactive frame was not deleted by switching the split view off");
        QTest::qWait(100);
        QCOMPARE(a->getTabBar()->count(), tabsOfA);                          // nothing happened to the surviving frame
    }
    void tabMenuHasNoDuplicateMnemonicsNoDestructiveDefaultAndKeysWork() {
        MainWindow* w = open(false);
        const auto t = ET::buildTabMenu(w, 3, 1);
        QSet<QChar> seen;
        for(QAction* a : t.menu->actions()) {
            const QChar m = mnemonicOf(a->text());
            if(m.isNull()) continue;
            QVERIFY2(!seen.contains(m), qPrintable(a->text()));
            seen.insert(m);
        }
        QSignalSpy closeSpy(t.close, &QAction::triggered), dupSpy(t.duplicate, &QAction::triggered);
        showMenu(*t.menu, w->mapToGlobal(QPoint(130, 40)));
        QVERIFY(!t.menu->activeAction());                    // nothing armed on open
        QTest::keyClick(t.menu, Qt::Key_Return);            // arms the first row, triggers nothing
        QTest::qWait(40);
        QCOMPARE(closeSpy.count(), 0);
        QVERIFY(t.menu->isVisible());
        t.menu->setActiveAction(nullptr);
        QTest::keyClick(t.menu, Qt::Key_Down);
        QCOMPARE(t.menu->activeAction(), t.close);
        QTest::keyClick(t.menu, Qt::Key_Up);                 // wraps to the last
        QCOMPARE(t.menu->activeAction(), t.duplicate);
        QTest::keyClick(t.menu, Qt::Key_Return);
        QTRY_COMPARE(dupSpy.count(), 1);
        QCOMPARE(closeSpy.count(), 0);
        QVERIFY(!t.menu->isVisible());
        QTest::keyClick(t.menu, Qt::Key_Escape);
        showMenu(*t.menu, w->mapToGlobal(QPoint(130, 40)));
        QTest::keyClick(t.menu, Qt::Key_Escape);             // Esc closes
        QTRY_VERIFY(!t.menu->isVisible());
        QCOMPARE(closeSpy.count(), 0);
        delete t.menu;
    }
    // Through the window: the real signal of the tab bar, the real handler, the real menu.
    void tabMenuInTheWindowClosesDuplicatesAndEscapeChangesNothing() {
        MainWindow* w = open(false);
        const QString dir = fx_.path();
        w->addTab(fp(dir + QStringLiteral("/pasta0")));
        w->addTab(fp(dir + QStringLiteral("/pasta1")));
        QTest::qWait(150);
        auto* tabBar = w->findChild<QTabBar*>();
        QVERIFY(tabBar);
        QTRY_COMPARE(tabBar->count(), 3);
        const auto drive = [&](int tab, const std::function<void(QMenu*)>& act) {
            QTimer::singleShot(200, [&] {
                for(QWidget* top : QApplication::topLevelWidgets())
                    if(auto* m = qobject_cast<QMenu*>(top); m && m->isVisible() && m->objectName() == QLatin1String("explorerTabMenu")) { act(m); return; }
            });
            Q_EMIT tabBar->customContextMenuRequested(tabBar->tabRect(tab).center());
        };
        drive(1, [](QMenu* m) { QTest::keyClick(m, Qt::Key_Escape); });
        QCOMPARE(tabBar->count(), 3);                                      // Esc: nothing changed
        drive(1, [](QMenu* m) { QTest::keyClick(m, Qt::Key_Up); QTest::keyClick(m, Qt::Key_Return); });   // Duplicate tab
        QTRY_COMPARE(tabBar->count(), 4);
        drive(1, [](QMenu* m) { QTest::keyClick(m, Qt::Key_Down); QTest::keyClick(m, Qt::Key_Return); }); // Close tab
        QTRY_COMPARE(tabBar->count(), 3);
        drive(0, [](QMenu* m) { QTest::keyClick(m, Qt::Key_Down); QTest::keyClick(m, Qt::Key_Down); QTest::keyClick(m, Qt::Key_Down); QTest::keyClick(m, Qt::Key_Return); });   // to the right
        QTRY_COMPARE(tabBar->count(), 1);
        drive(0, [](QMenu* m) { QVERIFY(!m->actions().at(1)->isEnabled()); QTest::keyClick(m, Qt::Key_Escape); });   // one tab: the middle rows are disabled
    }
    void tabMenuLooksLikeTheModernMenuOfTheApp() {
        for(bool dark : {false, true}) {
            MainWindow* w = open(dark);
            const auto t = ET::buildTabMenu(w, 3, 1);
            showMenu(*t.menu, w->mapToGlobal(QPoint(130, 40)));
            const auto& c = ExplorerTokens::chrome(dark);
            const QImage im = grabOf(t.menu);
            save(im, QStringLiteral("tab-menu-%1").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            composite(w, t.menu, QStringLiteral("win-tab-menu-%1").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            QVERIFY(closeTo(px(im, t.menu->width() - 6, t.menu->height() / 2), QString::fromLatin1(c.menuBg), 1));   // the same constants as every modern menu
            QCOMPARE(t.menu->actionGeometry(t.close).height(), 32);                                                 // item step 32 px
            checkMenuContrast(*t.menu, dark ? QStringLiteral("tab menu dark") : QStringLiteral("tab menu light"));
            // disabled rows stay readable (>= 2:1) but visibly dimmer than the enabled ones
            const auto s = ET::buildTabMenu(w, 1, 0);
            showMenu(*s.menu, w->mapToGlobal(QPoint(130, 40)));
            const QImage dis = grabOf(s.menu);
            const QRect r = s.menu->actionGeometry(s.closeOthers);
            const QRectF text(r.left() + 30, r.top() + 4, r.width() - 80, r.height() - 8);
            const QColor fill = px(dis, s.menu->width() - 6, s.menu->height() / 2);
            const double cDis = inkContrast(dis, text, fill), cOn = inkContrast(dis, QRectF(s.menu->actionGeometry(s.close)).adjusted(30, 4, -80, -4), fill);
            QVERIFY2(cDis >= 2.0 && cDis < cOn, qPrintable(QStringLiteral("disabled %1:1 enabled %2:1").arg(cDis).arg(cOn)));
            delete s.menu; delete t.menu;
        }
    }
    void dropMenuContrastLightAndDarkWithTheRealSheet() {
        for(bool dark : {false, true}) {
            MainWindow* w = open(dark);
            QMenu menu(w);                      // child of the window: the real sheet (QWidget{color:...}) is in force
            ET::fillDropMenu(&menu, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction);
            showMenu(menu, w->mapToGlobal(QPoint(300, 200)));
            const QImage im = grabOf(&menu);
            save(im, QStringLiteral("drop-menu-%1").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            composite(w, &menu, QStringLiteral("win-drop-menu-%1").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            const auto pal = ExplorerContextMenu::palette(dark);
            QVERIFY(closeTo(px(im, menu.width() - 12, menu.height() / 2), QString::fromLatin1(pal.bg), 1));
            checkMenuContrast(menu, dark ? QStringLiteral("drop menu dark") : QStringLiteral("drop menu light"));
        }
    }

    // ================================================================ (3) tooltips =================================================
    void tooltipDelayIsOneSecond() {
        QCOMPARE(QApplication::style()->styleHint(QStyle::SH_ToolTip_WakeUpDelay), 1000);   // measured 0.8-1.05 s (item) / 0.9-1.0 s (command bar)
        QCOMPARE(ET::kTipWakeUpDelayMs, 1000);
    }
    void commandBarTooltipIsCentredAboveTheButtonWithTheMeasuredLook() {
        for(bool dark : {false, true}) {
            MainWindow* w = open(dark);
            auto* cut = w->findChild<QToolButton*>(QStringLiteral("explorerCut"));
            QVERIFY(cut && cut->isVisible());
            QCOMPARE(cut->toolTip(), QStringLiteral("Recortar"));          // Windows: the label alone, no shortcut
            const QPoint local = cut->rect().center();
            QHelpEvent he(QEvent::ToolTip, local, cut->mapToGlobal(local));
            QApplication::sendEvent(cut, &he);
            QTRY_VERIFY(visibleTip());
            QWidget* tip = visibleTip();
            QTest::qWait(60);
            const QRect g = tip->geometry();
            const QPoint buttonTop = cut->mapToGlobal(QPoint(cut->width() / 2, 0));
            QVERIFY2(near(g.center().x(), buttonTop.x(), 2), qPrintable(QStringLiteral("centre %1 vs %2").arg(g.center().x()).arg(buttonTop.x())));
            QVERIFY2(g.bottom() + 1 + ET::kTipGapAboveButton == buttonTop.y(), qPrintable(QStringLiteral("tip %1,%2 %3x%4 button top %5 (centre x %6) screen %7").arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height()).arg(buttonTop.y()).arg(buttonTop.x()).arg(cut->screen()->availableGeometry().height())));   // 3 px above the button
            // size: 64 x 29 around "Recortar" in the VM (font differs: width = ink + 2 x 10, height 29 +-2)
            const int textW = QFontMetrics(tip->font()).horizontalAdvance(QStringLiteral("Recortar"));
            QVERIFY2(near(g.width(), textW + 18, 3), qPrintable(QStringLiteral("width %1 text %2").arg(g.width()).arg(textW)));
            QVERIFY2(near(g.height(), 29, 3), qPrintable(QStringLiteral("height %1").arg(g.height())));
            const QImage im = grabOf(tip);
            save(im, QStringLiteral("tip-command-%1").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            composite(w, tip, QStringLiteral("win-tip-command-%1").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            const QColor fill = px(im, im.width() / im.devicePixelRatio() / 2, 4);
            QVERIFY2(closeTo(fill, dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#f9f9f9"), 1), qPrintable(hexOf(fill)));
            // measured: the XAML tip of the command bar has no visible border in the dark theme (border = fill), #e5e5e5 in the light one
            QVERIFY2(closeTo(px(im, im.width() / im.devicePixelRatio() / 2, 0), dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#e5e5e5"), 2), qPrintable(hexOf(px(im, im.width() / 2, 0))));
            const double c = inkContrast(im, QRectF(8, 6, im.width() / im.devicePixelRatio() - 16, im.height() / im.devicePixelRatio() - 12), fill);
            QVERIFY2(c >= 4.5, qPrintable(QStringLiteral("tip ink %1:1").arg(c)));
            // rounded corners (4 px): the corner pixel of the translucent window is not the fill
            QVERIFY2(px(im, 0, 0).alpha() < 255 || !ExplorerContextMenu::popupCompositingAvailable(), "command tip corner must be rounded");
            QToolTip::hideText();
            QTest::qWait(50);
        }
    }
    void itemTooltipKeepsItsMeasuredLookAndTheSameInkAsTheCommandTip() {
        for(bool dark : {false, true}) {
            MainWindow* w = open(dark);
            QToolTip::showText(w->mapToGlobal(QPoint(300, 300)), QStringLiteral("Tipo: Documento de Texto\nTamanho: 11 bytes\nData de modificação: 26/11/2026 20:42"), w);
            QTRY_VERIFY(visibleTip());
            QWidget* tip = visibleTip();
            const QImage im = grabOf(tip);
            save(im, QStringLiteral("tip-item-%1").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            const double w0 = im.width() / im.devicePixelRatio();
            const QColor fill = px(im, w0 / 2, 6);
            QVERIFY2(closeTo(fill, dark ? QStringLiteral("#2b2b2b") : QStringLiteral("#f9f9f9"), 1), qPrintable(hexOf(fill)));
            QVERIFY2(closeTo(px(im, w0 / 2, 0), dark ? QStringLiteral("#767676") : QStringLiteral("#e5e5e5"), 2), qPrintable(hexOf(px(im, w0 / 2, 0))));
            const double h0 = im.height() / im.devicePixelRatio();
            QVERIFY2(inkContrast(im, QRectF(5, 3, w0 - 10, h0 - 6), fill) >= 4.5, "item tip ink contrast");
            // measured: item tip 15 N + 5 tall (3 lines = 50): the font here is not Segoe, so +-3 per line
            QVERIFY2(near(qRound(h0), 50, 9), qPrintable(QStringLiteral("height %1").arg(h0)));
            if(dark) QVERIFY2(px(im, 0, 0).alpha() == 255 || !ExplorerContextMenu::popupCompositingAvailable() || closeTo(px(im, 0, 0), QStringLiteral("#767676"), 3), "dark item tip has square corners");
            else QVERIFY2(px(im, 0, 0).alpha() < 255 || !ExplorerContextMenu::popupCompositingAvailable(), "light item tip has ~3 px corners");
            QToolTip::hideText();
        }
    }
    void tooltipTextFitsInItsBoxInBothLanguages() {
        for(const QString& locale : {QString(), QStringLiteral("en")}) {
            AppCatalogue cat(locale);
            MainWindow* w = open(false);
            for(const QString& name : {QStringLiteral("explorerCut"), QStringLiteral("explorerCopy"), QStringLiteral("explorerPaste"), QStringLiteral("explorerRename"), QStringLiteral("explorerNew"), QStringLiteral("explorerSort")}) {
                auto* b = w->findChild<QToolButton*>(name);
                QVERIFY2(b && !b->toolTip().isEmpty(), qPrintable(name));
                QHelpEvent he(QEvent::ToolTip, b->rect().center(), b->mapToGlobal(b->rect().center()));
                QApplication::sendEvent(b, &he);
                QTRY_VERIFY(visibleTip());
                QWidget* tip = visibleTip();
                QTest::qWait(30);
                const int need = QFontMetrics(tip->font()).horizontalAdvance(b->toolTip()) + 2 * 6;   // at least 6 px of air on each side of the ink
                QVERIFY2(tip->width() >= need, qPrintable(QStringLiteral("%1 \"%2\": box %3 < ink %4").arg(locale, b->toolTip()).arg(tip->width()).arg(need)));
                QVERIFY2(w->frameGeometry().adjusted(-40, -80, 40, 0).contains(tip->geometry().topLeft()), "tip near its button");
                QToolTip::hideText();
                QTest::qWait(30);
            }
        }
    }

    // ================================================================ (4) suggestion popup =========================================
    // The address editor of the real window (Alt+D / the breadcrumb's inline editor).
    Fm::PathEdit* addressEditor(MainWindow* w, QWidget** anchor) {
        auto* bar = w->findChild<Fm::PathBar*>();
        Fm::PathEdit* edit = nullptr;
        if(bar) {
            bar->openEditor();
            QTest::qWait(150);
            const auto edits = bar->findChildren<Fm::PathEdit*>();
            if(!edits.isEmpty()) edit = edits.first();
            *anchor = bar;
        }
        else {
            edit = w->findChild<Fm::PathEdit*>();
            *anchor = edit;
        }
        return edit;
    }
    // Fills the completer of `edit` with `rows` paths sharing the prefix and opens the popup.
    QListView* suggest(Fm::PathEdit* edit, int rows) {
        edit->setFocus();
        QTest::qWait(250);   // the focus-in job lists the folder in a thread and fills the model: let it land first
        auto* model = qobject_cast<QStringListModel*>(edit->completer()->model());
        if(!model) return nullptr;
        QStringList items;
        for(int i = 0; i < rows; ++i) items << QStringLiteral("/tmp/w12t-suggest/dir%1/").arg(i, 4, 10, QLatin1Char('0'));
        model->setStringList(items);
        edit->completer()->setCompletionPrefix(QStringLiteral("/tmp/w12t-suggest/"));
        edit->completer()->complete();
        QTest::qWait(120);
        return qobject_cast<QListView*>(edit->completer()->popup());
    }
    void suggestPopupHasTheMeasuredGeometryForZeroOneFifteenAndFiveHundredRows() {
        MainWindow* w = open(false);
        QWidget* anchor = nullptr;
        Fm::PathEdit* edit = addressEditor(w, &anchor);
        QVERIFY(edit && anchor);
        for(int rows : {0, 1, 3, 15, 500}) {
            QListView* pop = suggest(edit, rows);
            QVERIFY(pop);
            if(rows == 0) { QVERIFY(!pop->isVisible()); continue; }   // nothing to suggest: no empty box
            QVERIFY2(pop->isVisible(), qPrintable(QString::number(rows)));
            const int shown = qMin(rows, ET::kSuggestMaxRows);
            QCOMPARE(pop->width(), anchor->width());                                          // as wide as the address bar (852 on the VM)
            QCOMPARE(pop->height(), shown * ET::kSuggestRowHeight + 2 * ET::kSuggestFrame);  // 3 rows: 124 px (measured)
            QCOMPARE(pop->mapToGlobal(QPoint(0, 0)), anchor->mapToGlobal(QPoint(0, anchor->height())));   // docked under the field
            QCOMPARE(pop->sizeHintForRow(0), ET::kSuggestRowHeight);
            if(rows > ET::kSuggestMaxRows) QVERIFY(pop->verticalScrollBar()->isVisible());
            else QVERIFY(!pop->verticalScrollBar()->isVisible());
        }
        QCOMPARE(qobject_cast<QListView*>(edit->completer()->popup())->height(), ET::kSuggestMaxRows * ET::kSuggestRowHeight + 2 * ET::kSuggestFrame);
        edit->completer()->popup()->hide();
    }
    void suggestPopupFollowsTheWindowWhenItIsResized() {
        MainWindow* w = open(false);
        QWidget* anchor = nullptr;
        Fm::PathEdit* edit = addressEditor(w, &anchor);
        QVERIFY(edit);
        QListView* pop = suggest(edit, 3);
        QVERIFY(pop && pop->isVisible());
        const int before = pop->width();
        w->resize(w->width() - 220, w->height());
        QTest::qWait(250);
        QVERIFY2(pop->isVisible(), "the popup stays open while the window changes size");
        QCOMPARE(pop->width(), anchor->width());
        QVERIFY2(pop->width() < before, qPrintable(QStringLiteral("%1 -> %2").arg(before).arg(pop->width())));
        QCOMPARE(pop->mapToGlobal(QPoint(0, 0)), anchor->mapToGlobal(QPoint(0, anchor->height())));
        w->move(w->pos() + QPoint(37, 21));
        QTest::qWait(150);
        QCOMPARE(pop->mapToGlobal(QPoint(0, 0)), anchor->mapToGlobal(QPoint(0, anchor->height())));
        pop->hide();
    }
    // p21 (docs/fidelity/wheel-scroll.md): 15 % of the height a notch, gliding, as one of the newer pages of Windows
    void theWheelGlidesOverTheSuggestions() {
        MainWindow* w = open(false);
        QWidget* anchor = nullptr;
        Fm::PathEdit* edit = addressEditor(w, &anchor);
        QVERIFY(edit);
        QListView* pop = suggest(edit, 60);
        QVERIFY(pop && pop->isVisible());
        auto* bar = pop->verticalScrollBar();
        QVERIFY(bar->maximum() > 500);   // in px, not in rows
        bar->setValue(0);
        const int px = qRound(0.15 * pop->viewport()->height());
        QTest::wheelEvent(pop->windowHandle(), pop->rect().center(), QPoint(0, -120));
        QVERIFY(bar->value() < px);
        QTRY_COMPARE(bar->value(), px);
        QVERIFY(pop->isVisible());
        QTest::wheelEvent(pop->windowHandle(), pop->rect().center(), QPoint(0, 120));
        QTRY_COMPARE(bar->value(), 0);
        pop->hide();
    }
    // "Rolagem suave" (as up to 0.6.0): the list goes by whole rows, at once; back with the box off
    void theWheelOverTheSuggestionsWithSmoothScrolling() {
        ExplorerScroll::Choice classic;
        classic.classic = true;
        const auto restore = qScopeGuard([] { ExplorerScroll::setChoice({}); });
        MainWindow* w = open(false);
        ExplorerScroll::setChoice(classic);
        QWidget* anchor = nullptr;
        Fm::PathEdit* edit = addressEditor(w, &anchor);
        QVERIFY(edit);
        QListView* pop = suggest(edit, 60);
        QVERIFY(pop && pop->isVisible());
        QCOMPARE(pop->verticalScrollMode(), QAbstractItemView::ScrollPerItem);
        auto* bar = pop->verticalScrollBar();
        bar->setValue(0);
        QTest::wheelEvent(pop->windowHandle(), pop->rect().center(), QPoint(0, -120));
        QCOMPARE(bar->value(), 3);   // rows
        ExplorerScroll::setChoice({});
        QCOMPARE(pop->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
        pop->hide();
    }
    void suggestPopupDoesNotTakeTheFocusFromTheField() {
        MainWindow* w = open(false);
        QWidget* anchor = nullptr;
        Fm::PathEdit* edit = addressEditor(w, &anchor);
        QVERIFY(edit);
        QListView* pop = suggest(edit, 3);
        QVERIFY(pop && pop->isVisible());
        QVERIFY(edit->hasFocus());
        QCOMPARE(QApplication::focusWidget(), static_cast<QWidget*>(edit));
        QCOMPARE(pop->focusPolicy(), Qt::NoFocus);
        // typing still reaches the field
        const QString before = edit->text();
        QTest::keyClick(edit, Qt::Key_X);
        QVERIFY(edit->text().contains(QLatin1Char('x')) || edit->text() != before);
        QVERIFY(edit->hasFocus());
        // Down/Up move through the suggestions without changing the focus; Esc closes the popup first, the field keeps focus
        QTest::keyClick(edit, Qt::Key_Down);
        QVERIFY(edit->hasFocus());
        QTest::keyClick(edit->completer()->popup(), Qt::Key_Escape);
        QTRY_VERIFY(!pop->isVisible());
        QVERIFY(edit->hasFocus());
    }
    void suggestPopupLooksLikeTheVmLightAndDark() {
        for(bool dark : {false, true}) {
            MainWindow* w = open(dark);
            QWidget* anchor = nullptr;
            Fm::PathEdit* edit = addressEditor(w, &anchor);
            QVERIFY(edit);
            QListView* pop = suggest(edit, 3);
            QVERIFY(pop && pop->isVisible());
            {   // the pointer over row 1 (a hover event: setCurrentIndex would make the completer rewrite the field's text)
                const QPoint at = pop->visualRect(pop->model()->index(1, 0)).center();
                QHoverEvent hover(QEvent::HoverMove, QPointF(at), pop->viewport()->mapToGlobal(at), QPointF(at));
                QApplication::sendEvent(pop->viewport(), &hover);
            }
            QTest::qWait(80);
            const QImage im = grabOf(pop);
            save(im, QStringLiteral("suggest-%1").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            composite(w, pop, QStringLiteral("win-suggest-%1").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            const auto pal = ExplorerContextMenu::palette(dark);
            const double w0 = im.width() / im.devicePixelRatio(), h0 = im.height() / im.devicePixelRatio();
            // fill: #f9f9f9 / #2c2c2c measured; border #d2d2d2 / #121212; row 0 has no highlight
            const QColor fill = px(im, w0 - 20, 20);
            QVERIFY2(closeTo(fill, dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#f9f9f9"), 1), qPrintable(hexOf(fill)));
            QVERIFY2(closeTo(px(im, w0 / 2, h0 - 1), dark ? QStringLiteral("#121212") : QStringLiteral("#d2d2d2"), 3), qPrintable(hexOf(px(im, w0 / 2, h0 - 1))));
            const QString rowMsg = hotRowReport(im, pop, w0, QString::fromLatin1(pal.hover));
            QVERIFY2(closeTo(px(im, w0 / 2, 60), QString::fromLatin1(pal.hover), 2) || closeTo(px(im, w0 - 20, 60), QString::fromLatin1(pal.hover), 2), qPrintable(rowMsg));
            // contrast of each row's ink on its own fill (idle row and hovered row)
            for(int row = 0; row < 3; ++row) {
                const QRect vr = pop->visualRect(pop->model()->index(row, 0));
                const QColor rowFill = px(im, w0 - 20, vr.center().y());
                const double c = inkContrast(im, QRectF(vr.left() + 12, vr.top() + 8, qMin(300, vr.width() - 40), vr.height() - 16), rowFill);
                QVERIFY2(c >= 4.5, qPrintable(QStringLiteral("suggestion row %1 ink %2:1 on %3").arg(row).arg(c).arg(hexOf(rowFill))));
            }
            // text starts 16 px inside the popup (measured: x=226 for a popup at 210)
            const QRect first = pop->visualRect(pop->model()->index(0, 0));
            QVERIFY2(near(pop->mapFromGlobal(pop->viewport()->mapToGlobal(first.topLeft())).x() + 4 + 10, 16, 1) || near(first.left() + 4 + 10 + ET::kSuggestFrame, 16, 1), qPrintable(QString::number(first.left())));
            // bottom corners rounded (8 px) where the window system composites; the top edge stays flush with the field
            if(ExplorerContextMenu::popupCompositingAvailable()) {
                QVERIFY2(px(im, 0, h0 - 1).alpha() < 255, "bottom-left corner is rounded");
                QVERIFY2(px(im, w0 - 1, h0 - 1).alpha() < 255, "bottom-right corner is rounded");
                QVERIFY2(px(im, 0, 0).alpha() == 255, qPrintable(QStringLiteral("top corners are square: %1 a=%2").arg(hexOf(px(im, 0, 0))).arg(px(im, 0, 0).alpha())));
            }
            pop->hide();
        }
    }
    void suggestPopupInEnglishKeepsTheRealPathsAndFits() {
        AppCatalogue cat(QStringLiteral("en"));
        MainWindow* w = open(false);
        QWidget* anchor = nullptr;
        Fm::PathEdit* edit = addressEditor(w, &anchor);
        QVERIFY(edit);
        QListView* pop = suggest(edit, 3);
        QVERIFY(pop && pop->isVisible());
        const QFontMetrics fm(pop->font());
        for(int r = 0; r < 3; ++r) {
            const QString text = pop->model()->index(r, 0).data().toString();
            QVERIFY2(fm.horizontalAdvance(text) + 40 <= pop->width(), qPrintable(text));   // a path of the measured kind is shown whole
            QCOMPARE(pop->visualRect(pop->model()->index(r, 0)).height(), ET::kSuggestRowHeight);
        }
        pop->hide();
    }

    // ================================================================ (5) many files ===============================================
    // Windows opens only 15 of 25/100 selected files, silently (M-F §5). This app asks first (libfm/View: more than 20 files, default
    // "No", Esc = "No"): a deliberate, safer divergence (docs/fidelity/transient-menus.md §5). The box must be coherent.
    void manyFilesBoxAsksFirstDefaultsToNoAndEscDoesNotOpenAnything_data() {
        QTest::addColumn<QString>("locale"); QTest::addColumn<QString>("title"); QTest::addColumn<QString>("text");
        QTest::newRow("pt") << QString() << QStringLiteral("Muitos arquivos") << QStringLiteral("Deseja abrir esses 25 arquivos?");
        QTest::newRow("en") << QStringLiteral("en") << QStringLiteral("Many files") << QStringLiteral("Do you want to open these 25 files?");
    }
    void manyFilesBoxAsksFirstDefaultsToNoAndEscDoesNotOpenAnything() {
        QFETCH(QString, locale); QFETCH(QString, title); QFETCH(QString, text);
        AppCatalogue cat(locale.isEmpty() ? QStringLiteral("pt_BR") : locale);
        // the strings of View::onFileClicked, from the catalogue (the app's own pt_BR catalogue carries them: they are English-source upstream strings)
        QCOMPARE(QCoreApplication::translate("PCManFM::View", "Many files"), title);
        QCOMPARE(QCoreApplication::translate("PCManFM::View", "Do you want to open these %1 files?", nullptr, 25).arg(25), text);
        MainWindow* w = open(false);
        TabPage* page = w->currentPage();
        QVERIFY(page);
        QTRY_VERIFY(page->folderView()->childView()->model()->rowCount() >= 25);
        auto* view = page->folderView()->childView();
        view->selectionModel()->clearSelection();
        for(int i = 0; i < view->model()->rowCount(); ++i) {
            const QModelIndex idx = view->model()->index(i, 0);
            if(idx.data().toString().startsWith(QLatin1Char('f'))) view->selectionModel()->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
        QTest::qWait(80);
        QCOMPARE(int(page->selectedFiles().size()), 25);
        bool seen = false; QString gotTitle, gotText, defaultText, escText;
        QTimer::singleShot(400, [&] {
            for(QWidget* top : QApplication::topLevelWidgets()) {
                auto* box = qobject_cast<QMessageBox*>(top);
                if(!box || !box->isVisible()) continue;
                seen = true;
                gotTitle = box->windowTitle();
                gotText = box->text();
                auto* panel = ExplorerMessageBoxFilter::panelOf(box);
                if(panel) {
                    gotTitle = panel->spec().title.isEmpty() ? gotTitle : panel->spec().title;
                    gotText = panel->textLabel() ? panel->textLabel()->text() : gotText;
                    if(auto* d = panel->defaultButton()) defaultText = d->text().remove(QLatin1Char('&'));
                    if(auto* no = panel->buttonForId(QMessageBox::No)) escText = no->text().remove(QLatin1Char('&'));
                    QTest::keyClick(box, Qt::Key_Escape);
                }
                else {
                    defaultText = box->defaultButton() ? box->defaultButton()->text() : QString();
                    box->reject();
                }
                return;
            }
        });
        QTest::keyClick(view, Qt::Key_Return);       // Enter on the selection: a box, not a launch
        QTRY_VERIFY(seen);
        QCOMPARE(gotTitle, title);
        QCOMPARE(gotText, text);
        QVERIFY2(!defaultText.isEmpty(), "the safe answer (No) holds the focus");
        QCOMPARE(defaultText, escText);              // the default button IS the one that answers No
        QTest::qWait(150);
        QVERIFY(!QApplication::activeModalWidget());
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", (QStringLiteral("unix:path=") + home.path() + QStringLiteral("/no-session-bus")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("transient-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    TransientTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_transient.moc"
