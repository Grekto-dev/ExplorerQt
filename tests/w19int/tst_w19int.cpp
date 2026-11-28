// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 19 integration. The four lots of the wave were written apart:
//   * w19-home built ExplorerHomeStore (showRecent / showFrequent / clearHistory) and the Início page;
//   * w19-dialogs left the privacy boxes and the Limpar button of Opções de Pasta disabled / bound to the old Settings lists;
//   * w19-chrome moved the advanced menu to the top-left corner, resized "···" and shrank the command-bar icons;
//   * w19-trash made the start-up independent of the trash daemon (tests/startup).
// Here: the boxes and the button are LIVE, and the page, the corner button, "···" and the themed dialogs work together.
#include "application.h"
#include "explorerdialogchrome.h"
#include "explorerfolderoptions.h"
#include "explorerhomepage.h"
#include "explorerhomesource.h"
#include "explorerhomestore.h"
#include "explorericons.h"
#include "explorertokens.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "tabpage.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QCheckBox>
#include <functional>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QPalette appPalette(bool dark) {
    QPalette p = QApplication::palette();
    if(dark) {
        p.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); p.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); p.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
    }
    else {
        p.setColor(QPalette::Window, QColor(0xf3, 0xf3, 0xf3)); p.setColor(QPalette::WindowText, QColor(0x1b, 0x1b, 0x1b));
        p.setColor(QPalette::Base, Qt::white); p.setColor(QPalette::Text, QColor(0x1b, 0x1b, 0x1b));
    }
    return p;
}
QColor bodyOf(const QImage& img) {
    QHash<QRgb, int> hist;
    for(int y = 0; y < img.height(); y += 2)
        for(int x = 0; x < img.width(); x += 2)
            if(qAlpha(img.pixel(x, y)) == 255) ++hist[img.pixel(x, y)];
    QRgb best = 0; int n = -1;
    for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) if(it.value() > n) { n = it.value(); best = it.key(); }
    return QColor::fromRgb(best);
}
Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
Fm::FilePath homeUri() { return Fm::FilePath::fromUri("home:///"); }
}  // namespace

class W19IntTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    ExplorerHomeStore* store_ = nullptr;
    QPalette oldPalette_;

    static Application* app() { return static_cast<Application*>(qApp); }
    static QDialog* options(MainWindow& w) {
        showExplorerFolderOptions(&w);
        return w.findChild<QDialog*>(u"explorerFolderOptions"_s);
    }
    static QAbstractButton* box(QDialog* d, QDialogButtonBox::StandardButton b) { return d->findChild<QDialogButtonBox*>()->button(b); }
    static void show(MainWindow& w) { w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); }
    template<class T> static T* named(QWidget& w, const char* name) { return w.findChild<T*>(QString::fromLatin1(name)); }
    void closeDialogs() {
        for(QWidget* w : QApplication::topLevelWidgets())
            if(qobject_cast<QDialog*>(w) && w->isVisible()) w->close();
        QCoreApplication::processEvents();
    }
    QString fileUri(const QString& name) {
        const QString path = dir_.filePath(name);
        QFile f(path);
        if(!f.exists() && f.open(QIODevice::WriteOnly)) { f.write("x"); f.close(); }
        return QUrl::fromLocalFile(path).toString();
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        store_ = new ExplorerHomeStore(dir_.filePath(u"home.conf"_s), this);
        ExplorerHomeStore::setInstance(store_);
        oldPalette_ = QApplication::palette();
    }
    void cleanupTestCase() { ExplorerHomeStore::setInstance(nullptr); }
    void init() { store_->clearHistory(); store_->setShowRecent(true); store_->setShowFrequent(true); }
    void cleanup() { closeDialogs(); QApplication::setPalette(oldPalette_); }

    // ---- (a) Opções de Pasta > Geral > Privacidade ----------------------------------------------------------------------------------------
    void privacyBoxesAreEnabledAndReflectTheStore() {
        store_->setShowRecent(false);
        MainWindow w(fp(dir_.path()));
        show(w);
        auto* d = options(w);
        QVERIFY(d);
        auto* recent = d->findChild<QCheckBox*>(u"showRecentFiles"_s);
        auto* frequent = d->findChild<QCheckBox*>(u"showFrequentFolders"_s);
        auto* clear = d->findChild<QPushButton*>(u"clearAppHistory"_s);
        QVERIFY(recent && frequent && clear);
        QCOMPARE(recent->text(), u"Mostrar arquivos usados recentemente"_s);
        QCOMPARE(frequent->text(), u"Mostrar pastas usadas frequentemente"_s);
        QVERIFY(recent->isEnabled() && frequent->isEnabled() && clear->isEnabled());
        QVERIFY(!recent->isChecked());
        QVERIFY(frequent->isChecked());
        QVERIFY(!box(d, QDialogButtonBox::Apply)->isEnabled());   // showing the state is not a change
    }

    void okAndApplyWriteCancelDoesNot() {
        MainWindow w(fp(dir_.path()));
        show(w);
        auto* d = options(w);
        QVERIFY(d);
        auto* recent = d->findChild<QCheckBox*>(u"showRecentFiles"_s);
        auto* frequent = d->findChild<QCheckBox*>(u"showFrequentFolders"_s);
        QVERIFY(recent && frequent);
        // Cancelar: nothing is written
        recent->setChecked(false);
        frequent->setChecked(false);
        QVERIFY(box(d, QDialogButtonBox::Apply)->isEnabled());
        QVERIFY(store_->showRecent() && store_->showFrequent());
        QTest::mouseClick(box(d, QDialogButtonBox::Cancel), Qt::LeftButton);
        QTRY_VERIFY(!w.findChild<QDialog*>(u"explorerFolderOptions"_s));
        QVERIFY(store_->showRecent() && store_->showFrequent());
        // Aplicar: written, dialog stays, Apply is disabled again
        d = options(w);
        QVERIFY(d);
        d->findChild<QCheckBox*>(u"showRecentFiles"_s)->setChecked(false);
        QTest::mouseClick(box(d, QDialogButtonBox::Apply), Qt::LeftButton);
        QVERIFY(!store_->showRecent() && store_->showFrequent());
        QVERIFY(!box(d, QDialogButtonBox::Apply)->isEnabled());
        QVERIFY(d->isVisible());
        // OK: written and closed
        d->findChild<QCheckBox*>(u"showFrequentFolders"_s)->setChecked(false);
        QTest::mouseClick(box(d, QDialogButtonBox::Ok), Qt::LeftButton);
        QVERIFY(!store_->showRecent() && !store_->showFrequent());
        QTRY_VERIFY(!w.findChild<QDialog*>(u"explorerFolderOptions"_s));
        // the store file has it (a new store on the same file reads the same switches)
        store_->flush();
        ExplorerHomeStore reread(store_->filePath());
        QVERIFY(!reread.showRecent() && !reread.showFrequent());
        // reopened: reflects the state; Restaurar Padrões turns both back on (pending until OK)
        d = options(w);
        QVERIFY(d);
        QVERIFY(!d->findChild<QCheckBox*>(u"showRecentFiles"_s)->isChecked());
        QTest::mouseClick(d->findChild<QPushButton*>(u"restoreGeneralDefaults"_s), Qt::LeftButton);
        QVERIFY(d->findChild<QCheckBox*>(u"showRecentFiles"_s)->isChecked() && d->findChild<QCheckBox*>(u"showFrequentFolders"_s)->isChecked());
        QVERIFY(!store_->showRecent());
        QTest::mouseClick(box(d, QDialogButtonBox::Ok), Qt::LeftButton);
        QVERIFY(store_->showRecent() && store_->showFrequent());
    }

    void limparClearsTheHomeHistoryWhenConfirmedNotOnCancel() {
        for(int i = 0; i < ExplorerHomeStore::kFrequentThreshold; ++i) store_->recordFolderOpened(fileUri(u"pasta"_s));
        store_->recordFileOpened(fileUri(u"a.txt"_s));
        store_->addFavorite(fileUri(u"fav"_s));
        QVERIFY(!store_->frequentFolders(10).isEmpty() && !store_->openedFiles().isEmpty());
        MainWindow w(fp(dir_.path()));
        show(w);
        auto* d = options(w);
        QVERIFY(d);
        auto* clear = d->findChild<QPushButton*>(u"clearAppHistory"_s);
        QVERIFY(clear && clear->isEnabled());   // always available, like the button of Windows (the system list cannot be counted here)
        QTest::mouseClick(clear, Qt::LeftButton);
        QCOMPARE(clear->text(), u"Pendente"_s);
        QVERIFY(!store_->frequentFolders(10).isEmpty() && !store_->openedFiles().isEmpty());   // nothing happens before Aplicar / OK
        QTest::mouseClick(box(d, QDialogButtonBox::Cancel), Qt::LeftButton);
        QTRY_VERIFY(!w.findChild<QDialog*>(u"explorerFolderOptions"_s));
        QVERIFY(!store_->frequentFolders(10).isEmpty() && !store_->openedFiles().isEmpty());
        d = options(w);
        QVERIFY(d);
        QTest::mouseClick(d->findChild<QPushButton*>(u"clearAppHistory"_s), Qt::LeftButton);
        QTest::mouseClick(box(d, QDialogButtonBox::Apply), Qt::LeftButton);
        QVERIFY(store_->frequentFolders(10).isEmpty());
        QVERIFY(store_->openedFiles().isEmpty());
        QVERIFY(store_->clearedBefore().isValid());
        QVERIFY(store_->isFavorite(fileUri(u"fav"_s)));   // favourites are not history
    }

    void theOpenInicioPageFollowsThePrivacyBoxesAndLimpar() {
        // the REAL source of the page (xbel of the private HOME + this store), not a fake
        QTest::qWait(20);   // clearHistory() hides everything accessed up to NOW (ms resolution): a file opened in the same millisecond would be hidden
        store_->recordFileOpened(fileUri(u"aberto.txt"_s));
        MainWindow w(homeUri());
        show(w);
        TabPage* tab = w.currentPage();
        QVERIFY(tab);
        QTRY_VERIFY(tab->isHomePage());
        ExplorerHomePage* page = tab->homePage();
        QVERIFY(page);
        page->setPill(ExplorerHomePage::Pill::Recent);
        QTRY_VERIFY_WITH_TIMEOUT(page->rowUris().contains(fileUri(u"aberto.txt"_s)), 5000);
        const int before = page->rowCount();
        QVERIFY(before > 0);
        // Limpar + OK: the page empties by itself (it listens to the store)
        auto* d = options(w);
        QVERIFY(d);
        QTest::mouseClick(d->findChild<QPushButton*>(u"clearAppHistory"_s), Qt::LeftButton);
        QTest::mouseClick(box(d, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_COMPARE_WITH_TIMEOUT(page->rowCount(), 0, 5000);
        QVERIFY(page->showsEmptyState());
        // recents off + OK: the page shows the permission state with the link, no reload by hand
        d = options(w);
        QVERIFY(d);
        d->findChild<QCheckBox*>(u"showRecentFiles"_s)->setChecked(false);
        QTest::mouseClick(box(d, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(page->recentsAreOff() && page->showsEmptyState(), 5000);
        QVERIFY(!page->emptyLinkText().isEmpty());
        // ... and the link of the page opens Opções de Pasta showing the boxes (the same dialog)
        QSignalSpy spy(page, &ExplorerHomePage::privacySettingsRequested);
        QTest::mouseClick(page->viewport(), Qt::LeftButton, Qt::NoModifier, page->emptyLinkRect().center());
        QCOMPARE(spy.count(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(w.findChild<QDialog*>(u"explorerFolderOptions"_s), 3000);
        QVERIFY(!w.findChild<QDialog*>(u"explorerFolderOptions"_s)->findChild<QCheckBox*>(u"showRecentFiles"_s)->isChecked());
    }

    // Opções de Pasta is centred on its window and inside the screen (its size is only known after the layout runs).
    void folderOptionsIsCentredOnItsWindowAndInsideTheScreen() {
        MainWindow w(fp(dir_.path()));
        w.show();
        w.setGeometry(100, 20, 700, 500);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* d = options(w);
        QVERIFY(d);
        QVERIFY(QTest::qWaitForWindowExposed(d));
        const QRect g = d->frameGeometry(), wg = w.frameGeometry();
        const QRect avail = d->screen()->availableGeometry();
        QVERIFY2(avail.contains(g.topLeft()), qPrintable(u"dialog at %1,%2 outside the screen"_s.arg(g.x()).arg(g.y())));
        if(g.height() <= avail.height()) QVERIFY2(g.bottom() <= avail.bottom(), "bottom edge off the screen");
        if(g.top() > avail.top()) QVERIFY2(qAbs(g.center().y() - wg.center().y()) <= 3, qPrintable(u"vertical centre %1 vs window %2"_s.arg(g.center().y()).arg(wg.center().y())));
        QVERIFY2(qAbs(g.center().x() - wg.center().x()) <= 3, qPrintable(u"horizontal centre %1 vs window %2"_s.arg(g.center().x()).arg(wg.center().x())));
    }

    // ---- (b) the corner button, the Início tab and the "+" ---------------------------------------------------------------------------------
    void cornerButtonTabsAndPlusLiveTogetherWithInicio_data() {
        QTest::addColumn<bool>("dark"); QTest::addColumn<int>("width");
        for(const int width : {760, 1280}) {
            QTest::newRow(qPrintable(u"light-%1"_s.arg(width))) << false << width;
            QTest::newRow(qPrintable(u"dark-%1"_s.arg(width))) << true << width;
        }
    }
    void cornerButtonTabsAndPlusLiveTogetherWithInicio() {
        QFETCH(bool, dark); QFETCH(int, width);
        QApplication::setPalette(appPalette(dark));
        ExplorerIcons::installTheme();
        MainWindow w(homeUri());
        show(w);
        w.resize(width, 642);
        QTest::qWait(120);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->isHomePage());
        auto* title = named<QWidget>(w, "explorerTitleBar");
        auto* tabs = named<QTabBar>(w, "explorerTabs");
        auto* adv = named<QToolButton>(w, "explorerAdvanced");
        auto* plus = named<QToolButton>(w, "explorerNewTab");
        auto* minimize = named<QToolButton>(w, "explorerMinimize");
        QVERIFY(title && tabs && adv && plus && minimize);
        QCOMPARE(tabs->count(), 1);
        QVERIFY2(!tabs->tabIcon(0).isNull(), "the Início tab has the house icon");
        // "+" opens Início (whatever the current tab shows), six times: the strip overflows at 760 px and scrolls
        for(int i = 0; i < 6; ++i) {
            plus->click();
            QTRY_COMPARE_WITH_TIMEOUT(tabs->count(), i + 2, 3000);
            QVERIFY(w.currentPage()->isHomePage());
            QCOMPARE(w.currentPage()->title(), u"Início"_s);
            QVERIFY2(!tabs->tabIcon(tabs->currentIndex()).isNull(), "house icon on every Início tab");
        }
        QTest::qWait(150);
        const auto in = [&](QWidget* x) { return QRect(x->mapTo(title, QPoint()), x->size()); };
        QVERIFY(adv->isVisible());
        const QRect c = in(adv), t = in(tabs);
        QCOMPARE(c, QRect(8, 8, 28, 28));
        QCOMPARE(t.left() - (c.right() + 1), 6);
        for(int i = 0; i < tabs->count(); ++i) {
            const QRect r = tabs->tabRect(i);
            if(tabs->rect().intersects(r))
                QVERIFY2(r.translated(t.topLeft()).intersected(t).left() > c.right(), qPrintable(u"tab %1 overlaps the corner button"_s.arg(i)));
        }
        QVERIFY(!c.intersects(in(plus)) && !c.intersects(in(minimize)) && in(plus).left() > c.right());
        // scrolling: the current (last) tab is on screen, then the first one
        tabs->setCurrentIndex(tabs->count() - 1);
        QTest::qWait(100);
        QVERIFY(tabs->rect().intersects(tabs->tabRect(tabs->count() - 1)));
        tabs->setCurrentIndex(0);
        QTest::qWait(100);
        QVERIFY(tabs->tabRect(0).left() >= 0);
        // the corner menu opens below the button with Preferências, over the page
        QVERIFY(adv->menu());
        adv->menu()->popup(adv->mapToGlobal(QPoint(0, adv->height())));
        QTRY_VERIFY(adv->menu()->isVisible());
        QAction* preferences = w.findChild<QAction*>(u"actionPreferences"_s);
        QVERIFY(preferences);
        const std::function<bool(QMenu*)> has = [&](QMenu* m) {
            for(QAction* a : m->actions()) if(a == preferences || (a->menu() && has(a->menu()))) return true;
            return false;
        };
        QVERIFY2(has(adv->menu()), "Preferências is in the corner menu");
        adv->menu()->close();
    }

    // The corner button must not keep its hover colour when its menu closes with the pointer somewhere else (Qt sends no Leave to a button whose
    // popup had the pointer grab).
    void cornerButtonLeavesHoverWhenTheMenuClosesAwayFromIt_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void cornerButtonLeavesHoverWhenTheMenuClosesAwayFromIt() {
        QFETCH(bool, dark);
        QApplication::setPalette(appPalette(dark));
        ExplorerIcons::installTheme();
        MainWindow w(fp(dir_.path()));
        show(w);
        auto* adv = named<QToolButton>(w, "explorerAdvanced");
        QVERIFY(adv && adv->menu());
        const auto& t = ExplorerTokens::tabMenu(dark);
        const auto plate = [&] { const QImage im = adv->grab().toImage().convertToFormat(QImage::Format_RGB32); return im.pixelColor(im.width() / 4, im.height() / 2); };
        const qreal r = w.devicePixelRatioF(); Q_UNUSED(r);
        QTest::mouseMove(adv, adv->rect().center());
        QTest::qWait(60);
        adv->menu()->popup(adv->mapToGlobal(QPoint(0, adv->height())));
        QTRY_VERIFY(adv->menu()->isVisible());
        QCursor::setPos(w.mapToGlobal(QPoint(w.width() - 20, w.height() - 20)));   // the pointer is somewhere else when the popup goes away
        QTest::qWait(60);
        adv->setAttribute(Qt::WA_UnderMouse, true);   // ... and Qt never told the button (no Leave while the popup had the grab): underMouse() is stale
        QVERIFY(adv->underMouse());
        adv->menu()->close();
        QTest::qWait(120);
        QTRY_COMPARE(plate().name(), QColor(QLatin1String(t.plate)).name());
    }

    // ---- (c) the command bar on the Início page --------------------------------------------------------------------------------------------
    void commandBarAndMoreButtonWorkOnTheInicioPage() {
        QApplication::setPalette(appPalette(true));
        ExplorerIcons::installTheme();
        MainWindow w(homeUri());
        show(w);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->isHomePage());
        QTest::qWait(150);
        QCOMPARE(ExplorerTokens::kCommandGlyphScale, 0.85);
        for(const char* n : {"explorerNew", "explorerCut", "explorerCopy", "explorerPaste", "explorerRename", "explorerShare", "explorerDelete", "explorerSort", "explorerView", "explorerDetails"}) {
            auto* b = named<QToolButton>(w, n);
            QVERIFY2(b, n);
            QVERIFY2(b->isVisible() && !b->icon().isNull(), n);
            QCOMPARE(b->iconSize(), QSize(20, 20));                  // the box is the same, the glyph inside is -15 %
        }
        auto* more = named<QToolButton>(w, "explorerMore");
        QVERIFY(more && more->menu());
        QCOMPARE(more->size(), QSize(ExplorerTokens::kMoreButtonWidth, ExplorerTokens::kCommandBarHeight - 10));
        more->menu()->popup(more->mapToGlobal(QPoint(0, more->height())));
        QTRY_VERIFY(more->menu()->isVisible());
        QStringList texts; QHash<QString, bool> enabled;
        for(QAction* a : more->menu()->actions()) if(!a->isSeparator() && a->isVisible()) { texts << a->text(); enabled[a->text()] = a->isEnabled(); }
        qInfo().noquote() << "more menu on Início:" << texts.join(u" | "_s);
        QVERIFY2(!texts.contains(u"Fixar no Acesso rápido"_s) && !texts.contains(u"Compactar para arquivo ZIP"_s) && !texts.contains(u"Copiar caminho"_s),
                 qPrintable(texts.join(u" | "_s)));   // nothing selected on Início: only the page-wide entries
        QVERIFY(!texts.isEmpty());
        bool properties = false, options = false;
        for(const QString& t : texts) { properties |= t.contains(u"Propriedades"_s); options |= t.contains(u"Opções"_s); }
        QVERIFY(properties && options);
        for(const QString& t : texts) if(t.contains(u"Propriedades"_s)) QVERIFY2(!enabled[t], "Propriedades is disabled on Início (Windows)");
        more->menu()->close();
        // Opções (the last item) opens the dialog with the privacy boxes
        for(QAction* a : more->menu()->actions()) if(a->text().contains(u"Opções"_s)) a->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(w.findChild<QDialog*>(u"explorerFolderOptions"_s), 3000);
        QVERIFY(w.findChild<QDialog*>(u"explorerFolderOptions"_s)->findChild<QCheckBox*>(u"showRecentFiles"_s)->isEnabled());
    }

    // ---- (f) the dark hover / pressed fills of every command-bar button are the measured ones (Detalhes, Classificar, Visualizar, Mais, ···) -----
    void darkCommandHoverAndPressedAreTheWindowsOnes() {
        QCOMPARE(QString::fromLatin1(ExplorerTokens::kDark.cmdHover), u"#272727"_s);
        QCOMPARE(QString::fromLatin1(ExplorerTokens::kDark.cmdPressed), u"#222222"_s);
        QCOMPARE(QString::fromLatin1(ExplorerTokens::morePlate(true).hover), u"#272727"_s);
        QCOMPARE(QString::fromLatin1(ExplorerTokens::morePlate(true).pressed), u"#222222"_s);
        QCOMPARE(QString::fromLatin1(ExplorerTokens::kLight.cmdHover), u"#f6f6f6"_s);
        QCOMPARE(QString::fromLatin1(ExplorerTokens::kLight.cmdPressed), u"#f9f9f9"_s);
    }

    // ---- (d) the themed dialogs follow the scheme with the Início page open ---------------------------------------------------------------
    void dialogsFollowTheSchemeWithInicioOpen_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void dialogsFollowTheSchemeWithInicioOpen() {
        QFETCH(bool, dark);
        QApplication::setPalette(appPalette(dark));
        ExplorerIcons::installTheme();
        MainWindow w(homeUri());
        show(w);
        QTRY_VERIFY(w.currentPage() && w.currentPage()->isHomePage());
        auto* d = options(w);
        QVERIFY(d);
        QVERIFY(QTest::qWaitForWindowExposed(d));
        QCOMPARE(ExplorerDialogTheme::paletteIsDark(), dark);
        const QColor body = bodyOf(d->grab().toImage());
        QVERIFY2(dark ? body.lightness() < 90 : body.lightness() > 190, qPrintable(body.name()));
        // the page below is themed too, and a live change reaches both
        QCOMPARE(w.currentPage()->homePage()->dark(), dark);
        QApplication::setPalette(appPalette(!dark));
        QTRY_COMPARE_WITH_TIMEOUT(w.currentPage()->homePage()->dark(), !dark, 3000);
        QTRY_VERIFY_WITH_TIMEOUT(dark ? bodyOf(d->grab().toImage()).lightness() > 190 : bodyOf(d->grab().toImage()).lightness() < 90, 3000);
        // "Abrir Preferências…" stacks the themed Preferências over it, button order OK / Cancelar / Aplicar of the app's style
        QApplication::setPalette(appPalette(dark));
        QTest::qWait(100);
        QTest::mouseClick(d->findChild<QPushButton*>(u"openPreferences"_s) ? d->findChild<QPushButton*>(u"openPreferences"_s) : nullptr, Qt::LeftButton);
        PreferencesDialog* prefs = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((prefs = [] { for(QWidget* x : QApplication::topLevelWidgets()) if(auto* p = qobject_cast<PreferencesDialog*>(x); p && p->isVisible()) return p; return static_cast<PreferencesDialog*>(nullptr); }()), 5000);
        const QColor pbody = bodyOf(prefs->grab().toImage());
        QVERIFY2(dark ? pbody.lightness() < 90 : pbody.lightness() > 190, qPrintable(pbody.name()));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + u"/.config"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + u"/.cache"_s).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + u"/.local/share"_s).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"w19int-test"_s);
    Fm::FolderConfig::init((home.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    W19IntTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_w19int.moc"
