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
#include <QMenu>
#include <QWidgetAction>
#include <QToolTip>
#include <QStyle>
#include <QPointer>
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
        auto* addr = w->findChild<QWidget*>(QStringLiteral("explorerAddress")); QVERIFY(addr);
        const QColor field = im.pixelColor(addr->mapTo(w.get(), QPoint(addr->width() - 40, 16)));   // far right: never under the breadcrumb text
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
    void tooltipsWakeUpAfter500msAndLookLikeTheMeasuredTip() {
        QCOMPARE(QApplication::style()->styleHint(QStyle::SH_ToolTip_WakeUpDelay), 500);   // partB: ~0.5 s
        auto w = open(lightPalette());
        QToolTip::showText(w->mapToGlobal(QPoint(300, 300)), QStringLiteral("Voltar"), w.get());
        QTRY_VERIFY(QToolTip::isVisible());
        QWidget* tip = nullptr;
        for(QWidget* t : QApplication::topLevelWidgets()) if(t->inherits("QTipLabel") && t->isVisible()) tip = t;
        QVERIFY(tip);
        const QImage im = tip->grab().toImage().convertToFormat(QImage::Format_RGB32);
        QCOMPARE(hex(im, im.width() / 2, 4), QStringLiteral("#f9f9f9"));     // tip fill (partB: #f9f9f9)
        QCOMPARE(hex(im, im.width() / 2, 0), QStringLiteral("#e9e9e9"));      // 1px border (partB ~#e9e9e9)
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
        auto* a = w->findChild<QWidget*>(QStringLiteral("explorerAddress")); QVERIFY(a);
        const QImage im = shot(w.get(), QStringLiteral("light-addr-segments"));
        // a segment button is followed by a chevron glyph: dark ink pixels inside the last 20px of some segment
        int inked = 0; const QPoint o = a->mapTo(w.get(), QPoint());
        for(int px = 0; px < a->width(); ++px) for(int py = 8; py < 24; ++py) if(im.pixelColor(o.x() + px, o.y() + py).lightness() < 120) ++inked;
        QVERIFY2(inked > 40, qPrintable(QString::number(inked)));
    }
    void longPathShowsAnEllipsisButtonAndChevronInsteadOfScrollArrows() {
        QString deep = folder_.path();
        for(int i = 0; i < 12; ++i) { deep += QStringLiteral("/segmento-bem-longo-%1").arg(i); }
        QVERIFY(QDir().mkpath(deep));
        QApplication::setPalette(lightPalette());
        PCManFM::MainWindow w(Fm::FilePath::fromLocalPath(deep.toUtf8().constData()));
        w.resize(1104, 642); w.show(); QTest::qWaitForWindowExposed(&w); QTest::qWait(500);
        auto* bar = w.findChild<Fm::PathBar*>(); QVERIFY(bar);
        const auto direct = bar->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly);
        QVERIFY(direct.size() >= 2);
        QToolButton* more = direct.first();   // Fm::PathBar scroll-to-start button, shown as the A12 "…" disclosure
        QTRY_VERIFY(more->isVisible());
        QCOMPARE(more->text(), QString::fromUtf8("\u2026"));
        QCOMPARE(more->arrowType(), Qt::NoArrow);
        QVERIFY(more->objectName() == QLatin1String("explorerPathMore"));
        QToolButton* end = direct.last(); QCOMPARE(end->arrowType(), Qt::NoArrow); QVERIFY(!end->icon().isNull());   // chevron icon, not the Qt arrow
        if(!out_.isEmpty()) { w.grab().save(out_ + QStringLiteral("/light-addr-long.png")); }
    }
    void addressEditModeIs32pxWithATwoPixelAccentLineOnlyWhileEditing() {
        auto w = open(lightPalette());
        auto* bar = w->findChild<Fm::PathBar*>(); QVERIFY(bar);
        auto* addr = w->findChild<QWidget*>(QStringLiteral("explorerAddress")); QVERIFY(addr);
        const QPoint o = addr->mapTo(w.get(), QPoint());
        const auto blueRowsAt = [&](const QImage& im, int x) { int n = 0; for(int y = 0; y < addr->height(); ++y) { const QColor c = im.pixelColor(o.x() + x, o.y() + y); if(c.blue() > 150 && c.red() < 60 && c.green() > 80 && c.green() < 160) ++n; } return n; };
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
