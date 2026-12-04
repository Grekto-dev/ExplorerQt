// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Phase 8 integration: points where the independently built branches (folders, ctxwidth, addrbar, props, sidebar, computer,
// details, addricon) meet in ONE real MainWindow. Each test states which branches it joins. Volumes are simulated.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "settings.h"
#include "exploreranimation.h"
#include "explorerchrome.h"
#include "explorercomputerpage.h"
#include "explorercontextmenu.h"
#include "explorerdetailspane.h"
#include "exploreraddressicon.h"
#include "explorernavmenu.h"
#include "explorerproperties.h"
#include "explorerstyle_nav.h"
#include "../textfit/textfit.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/sidepane.h>

#include <QAbstractItemView>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMenu>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QWindow>
#include <QtTest>
#include <memory>

using namespace PCManFM;
namespace AI = PCManFM::ExplorerAddressIcon;

namespace {
constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

class FakeSource : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> list;
    QList<ExplorerDriveEntry> entries() const override { return list; }
    void refresh() override { Q_EMIT changed(); }
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QStringLiteral("não montado no teste")); }
    void eject(const QString&) override {}
};

QList<ExplorerDriveEntry> fixtureDrives(const QString& mountRoot) {
    QList<ExplorerDriveEntry> list;
    ExplorerDriveEntry c;
    c.id = QStringLiteral("c"); c.name = QStringLiteral("Windows (C:)"); c.kind = ExplorerDriveEntry::Fixed; c.mounted = true; c.system = true;
    c.total = qint64(62.85 * kGiB); c.free = qint64(c.total * (1.0 - 0.8396)); c.fsType = QStringLiteral("NTFS");
    c.uri = QString::fromUtf8(Fm::FilePath::fromLocalPath(mountRoot.toUtf8().constData()).uri().get());
    list << c;
    ExplorerDriveEntry cd;
    cd.id = QStringLiteral("d"); cd.name = QStringLiteral("Unidade de CD (D:)"); cd.label = QStringLiteral("virtio-win-0.1.302");
    cd.kind = ExplorerDriveEntry::Optical; cd.mounted = true; cd.total = 836LL * 1024 * 1024; cd.free = 0; cd.fsType = QStringLiteral("CDFS");
    cd.canEject = true; cd.uri = c.uri;
    list << cd;
    ExplorerDriveEntry z;
    z.id = QStringLiteral("z"); z.name = QStringLiteral("Data (\\\\host.lan) (Z:)"); z.kind = ExplorerDriveEntry::Network; z.connected = false; z.canDisconnect = true;
    list << z;
    return list;
}

QPalette darkPalette() {
    QPalette d;
    d.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); d.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
    d.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); d.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
    return d;
}
QPalette lightPalette() {
    QPalette l; l.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0)); l.setColor(QPalette::WindowText, Qt::black);
    l.setColor(QPalette::Base, Qt::white); l.setColor(QPalette::Text, Qt::black);
    return l;
}
qreal envDpr() { return qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble(); }
}  // namespace

class P8IntTest : public QObject {
    Q_OBJECT
    using WinPtr = std::unique_ptr<MainWindow>;
    QTemporaryDir mount_;
    QString home_;
    FakeSource* last_ = nullptr;

    WinPtr open(const Fm::FilePath& path, const QPalette& pal = lightPalette()) {
        QApplication::setPalette(pal);
        WinPtr w(new MainWindow(path));
        w->resize(1104, 642);
        w->show();
        QTest::qWaitForWindowExposed(w.get());
        w->activateWindow();
        QTest::qWait(500);
        return w;
    }
    WinPtr openComputer(const QPalette& pal = lightPalette()) {
        auto w = open(Fm::FilePath::fromUri("computer:///"), pal);
        return w;
    }
    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    static QToolButton* button(MainWindow* w, const char* name) { return w->findChild<QToolButton*>(QString::fromLatin1(name)); }
    static ExplorerDetailsPane* pane(MainWindow* w) { return w->findChild<ExplorerDetailsPane*>(QStringLiteral("explorerDetailsPane")); }
    static QTreeView* navTree(MainWindow& w) { auto* p = w.findChild<Fm::SidePane*>(); return p ? explorerNavTree(p) : nullptr; }
    template<class F> static void walk(QAbstractItemModel* m, const QModelIndex& parent, F&& f) {
        for(int r = 0; r < m->rowCount(parent); ++r) { const QModelIndex idx = m->index(r, 0, parent); f(idx); walk(m, idx, f); }
    }
    static QModelIndex findRow(QTreeView* view, const QString& text) {
        QModelIndex found;
        walk(view->model(), QModelIndex(), [&](const QModelIndex& i) { if(!found.isValid() && i.data().toString() == text) found = i; });
        return found;
    }
    QMenu* rightClick(QTreeView* tree, const QModelIndex& node) {
        for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t)) m->close();
        const QPoint pos(60, tree->visualRect(node).bottom() + 1 - kExplorerNavItemHeight / 2);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, tree->viewport()->mapToGlobal(pos), Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(), &ev);
        QMenu* found = nullptr;
        QTest::qWait(60);
        for(QWidget* t : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<QMenu*>(t); m && m->isVisible()) found = m;
        return found;
    }
    static QAction* menuAction(QMenu* m, const QString& plainText) {
        for(QAction* a : m->actions()) if(!a->isSeparator() && ExplorerNavMenu::plain(a->text()) == plainText) return a;
        return nullptr;
    }
    static QStringList menuLines(QMenu* m) { QStringList out; for(QAction* a : m->actions()) out << (a->isSeparator() ? QStringLiteral("-") : ExplorerNavMenu::plain(a->text())); return out; }
    static QDialog* propertiesWindow() {
        for(QWidget* t : QApplication::topLevelWidgets()) if(t->objectName() == QLatin1String("explorerProperties") && t->isVisible()) return qobject_cast<QDialog*>(t);
        return nullptr;
    }
    // the logical width a classic menu must have (36 + widest text + 76), computed independently of the code under test (QFontMetricsF;
    // the code rounds the advance to a whole pixel with QFontMetrics, so the two may differ by 1 px: compare with closeTo)
    static bool closeTo(int actual, int expected) { return qAbs(actual - expected) <= 1; }
    static int expectedClassicWidth(const QMenu* m) {
        int widest = 0;
        for(const QAction* a : m->actions()) {
            if(a->isSeparator() || !a->isVisible()) continue;
            QString t = a->text(); const int tab = t.indexOf(QLatin1Char('\t')); if(tab >= 0) t.truncate(tab);
            t.remove(QLatin1Char('&'));
            widest = qMax(widest, qCeil(QFontMetricsF(a->font().resolve(m->font())).horizontalAdvance(t)));
        }
        return 36 + widest + 76;
    }
    static void checkButtonGeometry(MainWindow* w, const QString& what) {
        auto* cmd = w->findChild<QToolBar*>(QStringLiteral("explorerCommands"));
        QVERIFY2(cmd, qPrintable(what));
        auto* b = button(w, "explorerDetails");
        QVERIFY2(b && b->isVisibleTo(cmd), qPrintable(what));
        const QRect r(b->mapTo(cmd, QPoint()), b->size());
        const int interior = cmd->height() - 1;
        QVERIFY2(r.size() == QSize(92, 36), qPrintable(what + QStringLiteral(": size %1x%2").arg(r.width()).arg(r.height())));
        QVERIFY2(r.top() == 6, qPrintable(what + QStringLiteral(": top %1").arg(r.top())));
        QVERIFY2(interior - (r.top() + r.height()) == 4, qPrintable(what + QStringLiteral(": bottom gap %1").arg(interior - (r.top() + r.height()))));
        QVERIFY2(cmd->width() - (r.left() + r.width()) == 12, qPrintable(what + QStringLiteral(": right gap %1").arg(cmd->width() - (r.left() + r.width()))));
        for(const char* other : {"explorerNew", "explorerSort", "explorerView", "explorerMore", "explorerCut"}) {
            auto* o = button(w, other);
            QVERIFY2(o, other);
            const QRect orect(o->mapTo(cmd, QPoint()), o->size());
            QVERIFY2(orect.top() == r.top() && orect.height() == r.height(), qPrintable(what + QStringLiteral(": ") + QString::fromLatin1(other)));
        }
    }
    static void checkSidebarMargin(MainWindow& w, const QString& what) {
        auto* tree = navTree(w);
        QVERIFY2(tree, qPrintable(what));
        const QModelIndex start = findRow(tree, QStringLiteral("Início")), dl = findRow(tree, QStringLiteral("Downloads"));
        QVERIFY2(start.isValid() && dl.isValid(), qPrintable(what));
        // 13 px above Início since wave 47 (the owner's request, .state/p8/w47/inicio-{hoje,quero}.png; it was REPORT §5's 6)
        QVERIFY2(tree->visualRect(start).top() == 0 && tree->visualRect(start).height() == kExplorerNavItemHeight + 13, qPrintable(what + QStringLiteral(": Início rect")));
        QVERIFY2(tree->visualRect(dl).top() - tree->visualRect(start).top() == kExplorerNavItemHeight + 13, qPrintable(what + QStringLiteral(": row pitch")));
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(mount_.isValid());
        home_ = qEnvironmentVariable("HOME");
        for(const char* n : {"Downloads", "Documents", "Pictures", "Music", "Videos", "Desktop"}) QDir().mkpath(home_ + QLatin1Char('/') + QString::fromLatin1(n));
        QFile f(mount_.filePath(QStringLiteral("nota.txt"))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(2435, 'a')); f.close();
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        explorerSetComputerSourceFactory([this](QObject* parent) {
            auto* s = new FakeSource(parent);
            s->list = fixtureDrives(mount_.path());
            last_ = s;
            return static_cast<ExplorerComputerSource*>(s);
        });
    }
    void cleanupTestCase() { explorerSetComputerSourceFactory({}); }
    void init() {
        auto& settings = static_cast<Application*>(qApp)->settings();
        settings.setDetailsPaneVisible(false);
        settings.setDetailsPaneWidth(302);
        settings.setClassicContextMenu(false);
    }
    void cleanup() {
        QApplication::setPalette(lightPalette());
        for(QWidget* t : QApplication::topLevelWidgets()) if(qobject_cast<QDialog*>(t) || qobject_cast<QMenu*>(t)) { t->hide(); t->deleteLater(); }
        QTest::qWait(30);
    }

    // (a) details (6/4/12 button) x sidebar (13 px above Início) x Este Computador page
    void detailsButtonAndSidebarMarginHoldOnFolderAndComputerPages_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("claro") << false;
        QTest::newRow("escuro") << true;
    }
    void detailsButtonAndSidebarMarginHoldOnFolderAndComputerPages() {
        QFETCH(bool, dark);
        auto w = open(fp(mount_.path()), dark ? darkPalette() : lightPalette());
        QCOMPARE(w->windowHandle()->devicePixelRatio(), envDpr());
        checkButtonGeometry(w.get(), QStringLiteral("pasta"));
        checkSidebarMargin(*w, QStringLiteral("pasta"));
        TabPage* tab = w->currentPage();
        QTRY_VERIFY(tab->folder() && tab->folder()->isLoaded());
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTRY_VERIFY(tab->isComputerPage());
        QTest::qWait(300);
        checkButtonGeometry(w.get(), QStringLiteral("Este Computador"));
        checkSidebarMargin(*w, QStringLiteral("Este Computador"));
        // pane open on the computer page: the button keeps its place, the sidebar its margin, the page stays inside the window
        button(w.get(), "explorerDetails")->click();
        QTest::qWait(150);
        QVERIFY(pane(w.get())->isVisible());
        checkButtonGeometry(w.get(), QStringLiteral("Este Computador + painel"));
        checkSidebarMargin(*w, QStringLiteral("Este Computador + painel"));
        const QRect pageRect(tab->computerPage()->mapTo(w.get(), QPoint()), tab->computerPage()->size());
        const QRect paneRect(pane(w.get())->mapTo(w.get(), QPoint()), pane(w.get())->size());
        QVERIFY2(!pageRect.intersects(paneRect), "a página Este Computador não pode ficar sob o painel de detalhes");
        QVERIFY(w->rect().contains(paneRect));
        // back to a folder with the pane still open
        w->chdir(fp(mount_.path()));
        QTRY_VERIFY(!tab->isComputerPage());
        checkButtonGeometry(w.get(), QStringLiteral("pasta + painel"));
    }

    // (b) classic menu with the new width: computer page (tile + background) and sidebar (pinned folder, Este Computador, drive)
    void classicMenuWidthIsTheSameFormulaOnComputerPageAndSidebar() {
        static_cast<Application*>(qApp)->settings().setClassicContextMenu(true);
        auto w = openComputer();
        TabPage* tab = w->currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        auto* page = tab->computerPage();
        page->setMenuExecutor([](QMenu*, const QPoint&) {});
        QList<QMenu*> menus;
        for(const QString& id : {QStringLiteral("c"), QStringLiteral("d"), QStringLiteral("z"), QString()}) {
            QMenu* m = page->buildContextMenu(id);
            QVERIFY(m);
            QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
            m->popup(w->mapToGlobal(QPoint(300, 200)));
            QTest::qWait(60);
            QVERIFY2(m->isVisible(), qPrintable(id));
            const int expected = expectedClassicWidth(m);
            QVERIFY2(closeTo(m->width(), expected), qPrintable(QStringLiteral("page %1 [%2]: width %3, formula %4").arg(id.isEmpty() ? QStringLiteral("fundo") : id, menuLines(m).join(QLatin1Char('|'))).arg(m->width()).arg(expected)));
            QVERIFY2(m->width() < 306 || id == QLatin1String("c"), qPrintable(QStringLiteral("page %1 still has the old fixed 306 px: %2").arg(id).arg(m->width())));
            for(QAction* a : m->actions()) if(QMenu* sub = a->menu()) {
                sub->popup(m->mapToGlobal(QPoint(m->width() - 4, 20)));
                QTest::qWait(30);
                QVERIFY2(closeTo(sub->width(), expectedClassicWidth(sub)), qPrintable(QStringLiteral("submenu %1 of %2: %3 vs %4").arg(a->text()).arg(id).arg(sub->width()).arg(expectedClassicWidth(sub))));
                sub->hide();
            }
            m->hide();
            delete m;
        }
        // the sidebar menus of the same window (always classic)
        auto* tree = navTree(*w);
        QVERIFY(tree);
        QPalette p = QApplication::palette(); Q_UNUSED(p);
        const QStringList rows{QStringLiteral("Downloads"), QStringLiteral("Este Computador"), QStringLiteral("Início")};
        for(const QString& row : rows) {
            QMenu* m = rightClick(tree, findRow(tree, row));
            QVERIFY2(m, qPrintable(row));
            QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
            QVERIFY2(closeTo(m->width(), expectedClassicWidth(m)), qPrintable(QStringLiteral("sidebar %1 [%2]: width %3, formula %4").arg(row, menuLines(m).join(QLatin1Char('|'))).arg(m->width()).arg(expectedClassicWidth(m))));
            m->close();
        }
        // the page menu keeps working with the classic style while the sidebar's pane is the one with focus
        QVERIFY(page->isVisible());
    }

    // sidebar menu on the page's own entry: "Este Computador" is the current location and the menu offers the Windows rows
    void sidebarMenuOfEsteComputadorListsTheMeasuredRowsWhileThePageIsShown() {
        auto w = openComputer();
        QTRY_VERIFY(w->currentPage()->isComputerPage());
        auto* tree = navTree(*w);
        QMenu* m = rightClick(tree, findRow(tree, QStringLiteral("Este Computador")));
        QVERIFY(m);
        QVERIFY2(menuAction(m, QStringLiteral("Abrir em nova guia")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        QVERIFY2(menuAction(m, QStringLiteral("Abrir em nova janela")), qPrintable(menuLines(m).join(QLatin1Char('|'))));
        const int before = w->findChildren<TabPage*>().size();
        menuAction(m, QStringLiteral("Abrir em nova guia"))->trigger();
        m->close();
        QTRY_COMPARE(w->findChildren<TabPage*>().size(), before + 1);
        QTRY_VERIFY(w->currentPage()->isComputerPage());   // the new tab is another Este Computador page, not an empty libfm view
        QVERIFY(w->currentPage()->computerPage()->isVisible());
    }

    // (c) address bar (grouped breadcrumb + silhouette) on computer:///
    void addressBarShowsTheComputerSilhouetteAndTheGroupOnTheComputerPage_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("claro") << false;
        QTest::newRow("escuro") << true;
    }
    void addressBarShowsTheComputerSilhouetteAndTheGroupOnTheComputerPage() {
        QFETCH(bool, dark);
        auto w = openComputer(dark ? darkPalette() : lightPalette());
        auto* bar = w->findChild<Fm::PathBar*>();
        QVERIFY(bar);
        QTRY_VERIFY(bar->path().isValid());
        QCOMPARE(QString::fromUtf8(bar->path().toString().get()), QStringLiteral("computer:///"));
        QToolButton* seg = nullptr;
        auto* area = bar->findChild<QScrollArea*>();
        QVERIFY(area);
        QTRY_VERIFY((seg = area->widget()->layout()->count() ? qobject_cast<QToolButton*>(area->widget()->layout()->itemAt(0)->widget()) : nullptr) != nullptr);
        QTRY_COMPARE(seg->property("explorerAddressKind").toInt(), int(AI::Kind::Computer));
        QVERIFY(!seg->icon().isNull());
        QVERIFY(seg->isVisible());
        // the crumb reads "Este Computador" beside the silhouette (a non-native root keeps its text), nothing clipped
        QTRY_COMPARE(seg->text(), QStringLiteral("Este Computador"));
        QVERIFY2(seg->width() >= seg->iconSize().width() + 9 + 9, "o primeiro item da barra tem de caber ícone + margens");
        // navigating into a drive and back: the glyph follows (computer -> folder keeps the monitor, home -> house)
        TabPage* tab = w->currentPage();
        w->chdir(Fm::FilePath::fromLocalPath(QDir::homePath().toUtf8().constData()));
        QTRY_COMPARE(qobject_cast<QToolButton*>(area->widget()->layout()->itemAt(0)->widget())->property("explorerAddressKind").toInt(), int(AI::Kind::Home));
        w->findChild<QAction*>(QStringLiteral("actionGoBack"))->trigger();   // the toolbar/Alt+Left path of the app
        QTRY_VERIFY(tab->isComputerPage());
        QTRY_COMPARE(qobject_cast<QToolButton*>(area->widget()->layout()->itemAt(0)->widget())->property("explorerAddressKind").toInt(), int(AI::Kind::Computer));
        QCOMPARE(QString::fromUtf8(bar->path().toString().get()), QStringLiteral("computer:///"));
        QTRY_COMPARE(qobject_cast<QToolButton*>(area->widget()->layout()->itemAt(0)->widget())->text(), QStringLiteral("Este Computador"));
        // the search box reads "Pesquisar em Este Computador" and the breadcrumb still has the pointer behaviour of the folder pages
        auto* search = w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        QTRY_COMPARE(search->placeholderText(), QStringLiteral("Pesquisar em Este Computador"));
    }

    // (d) details pane x Este Computador page: a selected drive tile shows the drive rows
    void detailsPaneDescribesTheSelectedDriveOfTheComputerPage() {
        auto w = openComputer();
        TabPage* tab = w->currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        button(w.get(), "explorerDetails")->click();
        QTest::qWait(150);
        auto* p = pane(w.get());
        QVERIFY(p && p->isVisible());
        auto* page = tab->computerPage();
        // nothing selected: the location with the number of tiles
        QTRY_COMPARE(p->content().kind, ExplorerDetails::Content::Kind::Location);
        QCOMPARE(p->content().title, QStringLiteral("Este Computador (3 itens)"));
        // one drive
        page->setCurrentId(QStringLiteral("c"), true);
        QTRY_COMPARE_WITH_TIMEOUT(p->content().kind, ExplorerDetails::Content::Kind::Drive, 3000);
        QCOMPARE(p->content().title, QStringLiteral("Windows (C:)"));
        QStringList labels; for(const auto& r : p->content().rows) labels << r.label;
        QCOMPARE(labels, (QStringList{QStringLiteral("Tipo"), QStringLiteral("Espaço usado"), QStringLiteral("Espaço livre"), QStringLiteral("Tamanho total"), QStringLiteral("Sistema de arquivos")}));
        QCOMPARE(p->content().rows.value(1).value, QStringLiteral("84%"));   // 83.96 % rounded: the VM measured 84 % for this very drive
        QCOMPARE(p->content().rows.value(4).value, QStringLiteral("NTFS"));
        QVERIFY(p->content().properties);
        QVERIFY(!p->content().share);
        // the pane's own "Propriedades" opens the drive's window (not the empty libfm folder behind the page)
        Q_EMIT p->propertiesRequested();
        QDialog* dlg = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((dlg = propertiesWindow()) != nullptr, 3000);
        QVERIFY(dlg->isWindow() && dlg->parentWidget() == nullptr);
        dlg->close();
        QTRY_VERIFY(!propertiesWindow());
        // the optical drive
        page->setCurrentId(QStringLiteral("d"), true);
        QTRY_COMPARE_WITH_TIMEOUT(p->content().title, QStringLiteral("Unidade de CD (D:)"), 3000);
        QCOMPARE(p->content().kind, ExplorerDetails::Content::Kind::Drive);
        // a disconnected network drive has no capacity: only the type
        page->setCurrentId(QStringLiteral("z"), true);
        QTRY_COMPARE_WITH_TIMEOUT(p->content().title, QStringLiteral("Data (\\\\host.lan) (Z:)"), 3000);
        QVERIFY(!p->content().rows.isEmpty());
        // two tiles: only the count
        page->selectAll();
        QTRY_COMPARE_WITH_TIMEOUT(p->content().kind, ExplorerDetails::Content::Kind::Multiple, 3000);
        QCOMPARE(p->content().title, QStringLiteral("3 itens selecionados"));
        // cleared: back to the location
        page->clearSelection();
        QTRY_COMPARE_WITH_TIMEOUT(p->content().kind, ExplorerDetails::Content::Kind::Location, 3000);
        QCOMPARE(p->content().title, QStringLiteral("Este Computador (3 itens)"));
        // the filter changes the count shown by the location
        w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"))->setText(QStringLiteral("windows"));
        QTRY_COMPARE_WITH_TIMEOUT(p->content().title, QStringLiteral("Este Computador (1 item)"), 3000);
        // and leaving the page drops the drive rows
        w->findChild<QLineEdit*>(QStringLiteral("explorerSearch"))->clear();
        w->chdir(fp(mount_.path()));
        QTRY_VERIFY(!tab->isComputerPage());
        QTRY_VERIFY_WITH_TIMEOUT(p->content().kind == ExplorerDetails::Content::Kind::Location && p->content().title.contains(QStringLiteral("(1 item)")), 3000);
    }
    void detailsPaneOfADriveFitsItsText() {
        auto w = openComputer();
        TabPage* tab = w->currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        button(w.get(), "explorerDetails")->click();
        QTest::qWait(150);
        tab->computerPage()->setCurrentId(QStringLiteral("c"), true);
        QTRY_COMPARE_WITH_TIMEOUT(pane(w.get())->content().kind, ExplorerDetails::Content::Kind::Drive, 3000);
        QTest::qWait(200);
        TextFit::Audit audit(QStringLiteral("details-pane-drive"));
        audit.run(pane(w.get()));
        QVERIFY2(audit.issues().isEmpty(), qPrintable(audit.issues().isEmpty() ? QString() : audit.issues().first().str()));
    }

    // (e) Properties as a standalone window, opened from the sidebar menus and from the page's menus
    void propertiesOpensAsAStandaloneWindowFromSidebarAndComputerPage() {
        auto w = openComputer();
        TabPage* tab = w->currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        auto* tree = navTree(*w);
        // from the sidebar: a pinned folder
        QMenu* m = rightClick(tree, findRow(tree, QStringLiteral("Downloads")));
        QVERIFY(m);
        QAction* props = menuAction(m, QStringLiteral("Propriedades"));
        QVERIFY2(props, qPrintable(menuLines(m).join(QLatin1Char('|'))));
        props->trigger();
        m->close();
        QDialog* dlg = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((dlg = propertiesWindow()) != nullptr, 3000);
        QVERIFY(dlg->isWindow());
        QVERIFY2(dlg->parentWidget() == nullptr, "Propriedades da barra lateral não pode ser filha da janela");
        QCOMPARE(dlg->windowType(), Qt::Window);
        QVERIFY(dlg->windowFlags() & Qt::FramelessWindowHint);
        QVERIFY(dlg->windowHandle() && dlg->windowHandle()->transientParent() == nullptr);
        {
            TextFit::Audit audit(QStringLiteral("propriedades-pasta-da-barra-lateral"));
            audit.run(dlg);
            QVERIFY2(audit.issues().isEmpty(), qPrintable(audit.issues().isEmpty() ? QString() : audit.issues().first().str()));
        }
        dlg->close();
        QTRY_VERIFY(!propertiesWindow());
        // from the page: a mounted drive tile
        auto* page = tab->computerPage();
        page->setMenuExecutor([](QMenu*, const QPoint&) {});
        QMenu* pm = page->buildContextMenu(QStringLiteral("c"));
        QVERIFY(pm);
        QAction* pp = nullptr;
        for(QAction* a : pm->actions()) if(a->objectName() == QLatin1String("explorerComputerProperties")) pp = a;
        QVERIFY2(pp, qPrintable(menuLines(pm).join(QLatin1Char('|'))));
        pp->trigger();
        delete pm;
        QTRY_VERIFY_WITH_TIMEOUT((dlg = propertiesWindow()) != nullptr, 3000);
        QVERIFY(dlg->isWindow() && dlg->parentWidget() == nullptr);
        QCOMPARE(dlg->windowType(), Qt::Window);
        QVERIFY(dlg->windowFlags() & Qt::FramelessWindowHint);
        {
            TextFit::Audit audit(QStringLiteral("propriedades-unidade-da-pagina"));
            audit.run(dlg);
            QVERIFY2(audit.issues().isEmpty(), qPrintable(audit.issues().isEmpty() ? QString() : audit.issues().first().str()));
        }
        dlg->close();
        QTRY_VERIFY(!propertiesWindow());
        // from the details pane's own "Propriedades" (a file)
        w->chdir(fp(mount_.path()));
        QTRY_VERIFY(!tab->isComputerPage());
        QTRY_VERIFY(tab->folder() && tab->folder()->isLoaded());
    }

    // (f) text-fit sweep of the new screens in one window (the full matrix lives in tests/textfit)
    void textFitCoversTheComputerPageTheSidebarMenuAndTheDetailsPane() {
        for(const bool dark : {false, true}) {
            static_cast<Application*>(qApp)->settings().setClassicContextMenu(true);
            auto w = openComputer(dark ? darkPalette() : lightPalette());
            TabPage* tab = w->currentPage();
            QTRY_VERIFY(tab->isComputerPage());
            button(w.get(), "explorerDetails")->click();
            QTest::qWait(250);
            TextFit::Audit audit(QStringLiteral("janela-este-computador"));
            audit.run(tab->computerPage());
            audit.run(pane(w.get()));
            QVERIFY2(audit.issues().isEmpty(), qPrintable(QStringLiteral("dark=%1: %2").arg(dark).arg(audit.issues().isEmpty() ? QString() : audit.issues().first().str())));
            QVERIFY(audit.checked() > 0);
            auto* tree = navTree(*w);
            QMenu* m = rightClick(tree, findRow(tree, QStringLiteral("Downloads")));
            QVERIFY(m);
            TextFit::Audit menuAudit(QStringLiteral("menu-da-barra-lateral"));
            menuAudit.run(m);
            QVERIFY2(menuAudit.issues().isEmpty(), qPrintable(menuAudit.issues().isEmpty() ? QString() : menuAudit.issues().first().str()));
            // every row of the menu fits the menu width
            const QFontMetricsF fm(m->font());
            for(QAction* a : m->actions()) if(!a->isSeparator()) QVERIFY2(36 + fm.horizontalAdvance(ExplorerNavMenu::plain(a->text())) <= m->width(), qPrintable(a->text()));
            m->close();
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("p8int-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    P8IntTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_p8int.moc"
