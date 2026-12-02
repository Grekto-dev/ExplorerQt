// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Integration of wave 22 (live theme preference, Início > Filtro) with wave 23 (gear of the "···" menu = the user's SVG, new start of the address
// bar): everything the theme dropdown has to repaint, checked on REAL windows. The reference of a live switch is ALWAYS a window opened fresh in
// the target scheme: the live window must be pixel-equal to it (so a colour cached at construction, a stale QSvgRenderer, a pixmap cache keyed
// without the scheme show up as a diff). docs/fidelity/integration-w24.md.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "preferencesdialog.h"
#include "explorertheme.h"
#include "exploreranimation.h"
#include "explorerhomefilter.h"
#include "explorerhomepage.h"
#include "explorerbreadcrumb.h"
#include "settings.h"
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QComboBox>
#include <QDir>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QToolButton>
#include <csignal>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
const QRectF kCrop(14.21, 14.21, 35.58, 35.58);   // ink box of the supplied gear + half the stroke (as tests/chrome/tst_optionsicon.cpp)

QByteArray suppliedSvg() {
    QFile f(QString::fromUtf8(OPTIONS_ICON_SVG));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QImage referenceGear(bool dark, double dpr) {
    QByteArray svg = suppliedSvg();
    if(!dark) { svg.replace("#C6C6C6", "#3B3B3B"); svg.replace("#49B6EE", "#0067C0"); }
    QSvgRenderer renderer(svg);
    renderer.setViewBox(kCrop);
    const int side = qRound(16 * dpr);
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    renderer.render(&p, QRectF(0, 0, side, side));
    return image;
}
int maxDiff(const QImage& a, const QImage& b, double* mean = nullptr) {
    if(a.size() != b.size()) return 999;
    int worst = 0; double sum = 0;
    for(int y = 0; y < a.height(); ++y) for(int x = 0; x < a.width(); ++x) {
        const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
        const int m = qMax(qMax(qAbs(qRed(p) - qRed(q)), qAbs(qGreen(p) - qGreen(q))), qMax(qAbs(qBlue(p) - qBlue(q)), qAbs(qAlpha(p) - qAlpha(q))));
        worst = qMax(worst, m); sum += m;
    }
    if(mean) *mean = sum / (double(a.width()) * a.height());
    return worst;
}
QImage rgb(const QPixmap& p) { return p.toImage().convertToFormat(QImage::Format_RGB32); }
}   // namespace

class W24IntTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder_;
    QString shots_ = qEnvironmentVariable("W24_SHOTS");
    using WinPtr = std::unique_ptr<MainWindow>;
    Settings& st() { return static_cast<Application*>(qApp)->settings(); }
    static void setScheme(ThemePreference pref) { ExplorerTheme::apply(pref); QTest::qWait(250); }
    static ThemePreference prefOf(bool dark) { return dark ? ThemePreference::Dark : ThemePreference::Light; }
    void save(const QImage& img, const QString& name) const { if(shots_.isEmpty()) return; QDir().mkpath(shots_); img.save(shots_ + u'/' + name + u".png"_s); }

    WinPtr openAt(const QString& where) {
        const Fm::FilePath path = where.startsWith(u'/') ? Fm::FilePath::fromLocalPath(where.toUtf8().constData()) : Fm::FilePath::fromUri(where.toUtf8().constData());
        WinPtr w(new MainWindow(path));
        w->resize(1100, 660); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(400);
        return w;
    }
    static QToolButton* firstSeg(MainWindow* w) {
        auto* bar = w->findChild<Fm::PathBar*>();
        if(!bar || !bar->findChild<QScrollArea*>()) return nullptr;
        auto* layout = bar->findChild<QScrollArea*>()->widget()->layout();
        for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) return b;
        return nullptr;
    }
    static QWidget* flyout() {
        for(auto* top : QApplication::topLevelWidgets()) if(top->objectName() == u"explorerCrumbFlyout"_s && top->isVisible()) return top;
        return nullptr;
    }
    static void park(QWidget* w) {
        QTest::mouseMove(w, QPoint(5, 5)); QTest::mouseMove(w, QPoint(w->width() - 40, w->height() - 40)); QTest::qWait(40);
        for(auto* child : w->findChildren<QWidget*>()) {
            if(!child->underMouse() || child->rect().contains(child->mapFromGlobal(QCursor::pos()))) continue;
            QEvent leave(QEvent::Leave);
            QCoreApplication::sendEvent(child, &leave);
        }
        QTest::qWait(10);
    }
    static void hover(QWidget* target, QPoint at) { QTest::mouseMove(target, QPoint(at.x() - 3, at.y())); QTest::mouseMove(target, at); QTest::qWait(500); }
    QImage barImage(MainWindow* w) { QCoreApplication::processEvents(); return rgb(w->findChild<Fm::PathBar*>()->grab()); }
    // the "···" menu popped up and grabbed; the gear is searched in the row's left 40 px against the verbatim SVG of the scheme
    void checkGear(MainWindow* w, bool dark, const QString& why) {
        auto* more = w->findChild<QToolButton*>(u"explorerMore"_s);
        QVERIFY(more && more->menu());
        QMenu* menu = more->menu();
        QAction* action = nullptr;
        for(QAction* a : menu->actions()) if(a->text() == u"Opções"_s) action = a;
        QVERIFY(action);
        menu->popup(w->mapToGlobal(QPoint(300, 80)));
        QVERIFY(QTest::qWaitForWindowExposed(menu));
        QTest::qWait(150);
        const QPixmap shot = menu->grab();
        const double dpr = shot.devicePixelRatio();
        const QImage img = shot.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const QRect row = menu->actionGeometry(action);
        const QColor fill = img.pixelColor(qRound((row.right() - 4) * dpr), qRound(row.center().y() * dpr));
        const QImage ref = referenceGear(dark, dpr);
        QImage flat(ref.size(), QImage::Format_ARGB32_Premultiplied);
        flat.fill(fill);
        { QPainter p(&flat); p.drawImage(0, 0, ref); }
        double bestMean = 1e9; int bestMax = 999; QPoint at;
        const int span = qRound(40 * dpr);
        for(int oy = qRound((row.top() - 2) * dpr); oy <= qRound((row.bottom() - 16 + 2) * dpr); ++oy)
            for(int ox = qRound(row.left() * dpr); ox <= qRound(row.left() * dpr) + span; ++ox) {
                if(ox + flat.width() > img.width() || oy + flat.height() > img.height()) continue;
                double mean = 0; const int m = maxDiff(img.copy(ox, oy, flat.width(), flat.height()), flat, &mean);
                if(mean < bestMean) { bestMean = mean; bestMax = m; at = QPoint(ox, oy); }
            }
        save(shot.toImage(), u"menu-%1"_s.arg(why));
        QVERIFY2(bestMax <= 8 && bestMean <= 1.0, qPrintable(u"%1: the gear is not the user's SVG in the %2 scheme (max %3, mean %4)"_s.arg(why, dark ? u"dark"_s : u"light"_s).arg(bestMax).arg(bestMean)));
        // the menu itself repainted too: its fill is the scheme's (not the other one's)
        QVERIFY2((fill.lightness() < 110) == dark, qPrintable(u"%1: menu fill %2 in the %3 scheme"_s.arg(why, fill.name(), dark ? u"dark"_s : u"light"_s)));
        menu->close();
        QTest::qWait(60);
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(folder_.isValid());
        QVERIFY2(!suppliedSvg().isEmpty(), OPTIONS_ICON_SVG);
        QVERIFY(QDir(folder_.path()).mkdir(u"Documentos"_s));
    }
    void cleanupTestCase() { ExplorerTheme::apply(ThemePreference::System); }
    void init() { st().setThemePreference(ThemePreference::System); ExplorerTheme::apply(ThemePreference::System); QApplication::setPalette(QPalette()); QTest::qWait(30); }

    // (i) the real dropdown of Preferências flips an OPEN window's "···" gear light <-> dark <-> system without a restart
    void theDropdownRepaintsTheGearOfTheOpenMenu() {
        auto w = openAt(folder_.path());
        QVERIFY(!ExplorerAnimation::darkMode());
        checkGear(w.get(), false, u"folder-system-light"_s);
        static_cast<Application*>(qApp)->preferences(QString());
        PreferencesDialog* prefs = nullptr;
        for(auto* top : QApplication::topLevelWidgets()) if(auto* p = qobject_cast<PreferencesDialog*>(top)) if(p->isVisible()) prefs = p;
        QVERIFY(prefs);
        auto* combo = prefs->findChild<QComboBox*>(u"themeMode"_s);
        QVERIFY(combo && combo->count() == 3);
        const auto choose = [&](int index) { combo->setCurrentIndex(index); Q_EMIT combo->activated(index); QTest::qWait(300); };
        choose(2);   // Escuro
        QVERIFY(ExplorerAnimation::darkMode());
        checkGear(w.get(), true, u"dropdown-dark"_s);
        choose(1);   // Claro
        QVERIFY(!ExplorerAnimation::darkMode());
        checkGear(w.get(), false, u"dropdown-light"_s);
        choose(2);
        choose(0);   // Sistema (offscreen: light)
        QVERIFY(!ExplorerAnimation::darkMode());
        checkGear(w.get(), false, u"dropdown-system"_s);
        prefs->close();
    }

    // (ii) the new start of the address bar on Início: a live switch gives the pixels of a window opened in the target scheme (rest, both hovers, flyout)
    void theAddressStartOnInicioFollowsTheLiveScheme_data() {
        QTest::addColumn<bool>("toDark");
        QTest::newRow("light-to-dark") << true;
        QTest::newRow("dark-to-light") << false;
    }
    void theAddressStartOnInicioFollowsTheLiveScheme() {
        QFETCH(bool, toDark);
        setScheme(prefOf(!toDark));
        auto live = openAt(u"home:///"_s);
        auto* liveSeg = firstSeg(live.get());
        QVERIFY(liveSeg && liveSeg->text() == u"Início"_s && BreadcrumbBehavior::isLead(liveSeg));
        park(live.get());
        const QImage before = barImage(live.get());
        setScheme(prefOf(toDark));
        // One window at a time (a second top-level steals the pointer of the first under the offscreen platform): the images of the LIVE window
        // are taken, the window is closed, and a window opened afterwards in the target scheme gives the reference.
        struct Frames { QImage rest, chevronHover, nameHover, flyout; QSize seg; };
        const auto capture = [&](MainWindow* w) {
            Frames f;
            auto* seg = firstSeg(w);
            f.seg = seg->size();
            const int mid = seg->height() / 2;
            park(w);
            f.rest = barImage(w);
            hover(seg, QPoint(51, mid)); f.chevronHover = barImage(w);
            park(w);
            hover(seg, QPoint(90, mid)); f.nameHover = barImage(w);
            park(w);
            QTest::mouseClick(seg, Qt::LeftButton, {}, QPoint(51, mid));
            if(QTest::qWaitFor([] { return flyout() != nullptr; }, 3000)) {
                QTest::qWait(250);
                f.flyout = rgb(flyout()->grab());
                flyout()->close();
            }
            QTest::qWait(150);
            return f;
        };
        const Frames a = capture(live.get());
        live.reset();
        QTest::qWait(100);
        auto fresh = openAt(u"home:///"_s);
        QVERIFY(firstSeg(fresh.get()) && BreadcrumbBehavior::isLead(firstSeg(fresh.get())));
        const Frames b = capture(fresh.get());
        const QString dir = toDark ? u"dark"_s : u"light"_s;
        QCOMPARE(a.seg, b.seg);
        save(a.rest, u"bar-live-%1"_s.arg(dir)); save(b.rest, u"bar-fresh-%1"_s.arg(dir));
        save(a.chevronHover, u"hover51-live-%1"_s.arg(dir)); save(b.chevronHover, u"hover51-fresh-%1"_s.arg(dir));
        save(a.flyout, u"flyout-live-%1"_s.arg(dir)); save(b.flyout, u"flyout-fresh-%1"_s.arg(dir));
        double mean = 0;
        QVERIFY2(maxDiff(before, a.rest) > 40, "the bar did not change at all with the scheme (test blind)");
        QVERIFY2(maxDiff(a.rest, b.rest, &mean) <= 4, qPrintable(u"rest %1: live bar differs from a fresh one (max %2, mean %3)"_s.arg(dir).arg(maxDiff(a.rest, b.rest)).arg(mean)));
        QVERIFY2(maxDiff(a.chevronHover, a.rest) > 6, "the live window shows no plate on the chevron");
        QVERIFY2(maxDiff(a.nameHover, a.rest) > 6, "the live window shows no plate on the name");
        QVERIFY2(maxDiff(a.chevronHover, b.chevronHover, &mean) <= 4, qPrintable(u"chevron hover %1: live differs from a fresh one (max %2, mean %3)"_s.arg(dir).arg(maxDiff(a.chevronHover, b.chevronHover)).arg(mean)));
        QVERIFY2(maxDiff(a.nameHover, b.nameHover, &mean) <= 4, qPrintable(u"name hover %1: live differs from a fresh one (max %2, mean %3)"_s.arg(dir).arg(maxDiff(a.nameHover, b.nameHover)).arg(mean)));
        QVERIFY2(!a.flyout.isNull() && !b.flyout.isNull(), "the places flyout did not open");
        QVERIFY2(maxDiff(a.flyout, b.flyout, &mean) <= 4, qPrintable(u"flyout %1: live differs from a fresh one (max %2, mean %3)"_s.arg(dir).arg(maxDiff(a.flyout, b.flyout)).arg(mean)));
        QVERIFY2((a.flyout.pixelColor(a.flyout.width() / 2, a.flyout.height() - 6).lightness() < 110) == toDark, "flyout body is in the other scheme");
    }

    // (ii-b) the bar of an ordinary deep folder (the start of the bar scrolled out, the chevron after the last crumb): same rule
    void theBarOfAFolderFollowsTheLiveScheme_data() {
        QTest::addColumn<bool>("fromDark");
        QTest::addColumn<bool>("toDark");
        QTest::newRow("light-to-dark") << false << true;
        QTest::newRow("dark-to-light") << true << false;
        QTest::newRow("control-dark-stays") << true << true;   // no switch at all: tells the way there from the switch
    }
    void theBarOfAFolderFollowsTheLiveScheme() {
        QFETCH(bool, fromDark);
        QFETCH(bool, toDark);
        const QString deep = folder_.filePath(u"Documentos"_s);
        QVERIFY(QDir(deep).mkpath(u"pasta1"_s));   // a folder WITH sub-folders: its crumb shows the chevron after the name
        setScheme(prefOf(fromDark));
        // the user's way there: a folder, up to its parent, then into a sibling (the bar keeps the tail of the way back in between)
        const QString sibling = folder_.filePath(u"Outra"_s), siblingChild = sibling + u"/pasta1"_s;
        QVERIFY(QDir().mkpath(siblingChild));
        auto live = openAt(sibling);
        QTest::qWait(200);
        live->chdir(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData()));
        QTest::qWait(500);
        live->chdir(Fm::FilePath::fromLocalPath(deep.toUtf8().constData()));
        QTest::qWait(500);
        park(live.get());
        QTest::qWait(300);
        setScheme(prefOf(toDark));
        park(live.get());
        QTest::qWait(300);
        const QImage a = barImage(live.get());
        { auto* sb = live->findChild<Fm::PathBar*>()->findChild<QScrollArea*>()->horizontalScrollBar();
          QVERIFY2(sb->value() == sb->maximum(), qPrintable(u"the live bar is %1 px short of the end of the path (the \"scroll to end\" arrow and a second chevron show)"_s.arg(sb->maximum() - sb->value()))); }
        live.reset();
        QTest::qWait(100);
        auto fresh = openAt(deep);
        park(fresh.get());
        QTest::qWait(300);
        const QImage b = barImage(fresh.get());

        const QString dir = toDark ? u"dark"_s : u"light"_s;
        save(a, u"folderbar-live-%1"_s.arg(dir)); save(b, u"folderbar-fresh-%1"_s.arg(dir));
        double mean = 0;
        QVERIFY2(maxDiff(a, b, &mean) <= 4, qPrintable(u"folder bar %1: live differs from a fresh one (max %2, mean %3)"_s.arg(dir).arg(maxDiff(a, b)).arg(mean)));
    }

    // (iii) Início with the active Filtro: a live switch keeps the filter (state, button label, page) and repaints the button like a fresh window; the
    // address bar start is not touched by the filter
    void theFilterAndTheAddressStartCoexistThroughALiveSwitch() {
        setScheme(ThemePreference::Light);
        auto w = openAt(u"home:///"_s);
        auto* button = w->findChild<ExplorerHomeFilterButton*>(u"explorerFilter"_s);
        QVERIFY(button && button->isVisible());
        QMetaObject::invokeMethod(button, "clicked");
        auto* popup = w->findChild<ExplorerHomeFilterPopup*>();
        QVERIFY(popup && popup->isVisible());
        Q_EMIT popup->typeChosen(int(HomeTypeFilter::Pdf));
        popup->hide();
        QTest::qWait(200);
        auto* home = w->currentPage()->homePage();
        QVERIFY(home && home->typeFilter() == HomeTypeFilter::Pdf && button->type() == HomeTypeFilter::Pdf);
        const QString labelPdf = button->text();
        QVERIFY(!labelPdf.isEmpty());
        auto* seg = firstSeg(w.get());
        QVERIFY(seg && BreadcrumbBehavior::isLead(seg) && seg->text() == u"Início"_s);
        for(const bool dark : {true, false, true}) {
            setScheme(prefOf(dark));
            QVERIFY(home->typeFilter() == HomeTypeFilter::Pdf && button->type() == HomeTypeFilter::Pdf);
            QCOMPARE(button->text(), labelPdf);
            QVERIFY(BreadcrumbBehavior::isLead(firstSeg(w.get())) && firstSeg(w.get())->text() == u"Início"_s);
            park(w.get());
            const QImage live = rgb(button->grab());
            save(rgb(w->grab()), u"home-filter-%1"_s.arg(dark ? u"dark"_s : u"light"_s));
            auto fresh = openAt(u"home:///"_s);
            auto* freshButton = fresh->findChild<ExplorerHomeFilterButton*>(u"explorerFilter"_s);
            QVERIFY(freshButton);
            freshButton->setType(HomeTypeFilter::Pdf);
            park(fresh.get());
            QTest::qWait(80);
            double mean = 0;
            QVERIFY2(maxDiff(live, rgb(freshButton->grab()), &mean) <= 4, qPrintable(u"Filtro button, %1: live differs from a fresh one (mean %2)"_s.arg(dark ? u"dark"_s : u"light"_s).arg(mean)));
            // the folder strips the button and the bar back to the plain crumbs, and Início brings the lead start back with the filter reset
            w->chdir(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData()));
            QTest::qWait(400);
            QVERIFY(!button->isVisible());
            QTRY_VERIFY_WITH_TIMEOUT(!BreadcrumbBehavior::isLead(firstSeg(w.get())) || BreadcrumbBehavior::isLeadFolders(firstSeg(w.get())), 3000);   // the root "/" is the same start group, icon only
            { auto* bar = w->findChild<Fm::PathBar*>(); QStringList seen; auto* lay = bar->findChild<QScrollArea*>()->widget()->layout();
              for(int i = 0; i < lay->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(lay->itemAt(i)->widget())) seen << u"%1[%2,lead=%3,vis=%4]"_s.arg(b->text()).arg(i).arg(BreadcrumbBehavior::isLead(b)).arg(b->isVisible());
              QVERIFY2(!BreadcrumbBehavior::isLead(firstSeg(w.get())) || BreadcrumbBehavior::isLeadFolders(firstSeg(w.get())), qPrintable(u"a plain folder keeps the place start: "_s + seen.join(u' '))); }
            w->chdir(Fm::FilePath::fromUri("home:///"));
            QTest::qWait(400);
            QVERIFY(button->isVisible() && BreadcrumbBehavior::isLead(firstSeg(w.get())));
            home = w->currentPage()->homePage();
            QVERIFY(home);
            QCOMPARE(home->typeFilter(), HomeTypeFilter::All);
            home->setTypeFilter(HomeTypeFilter::Pdf);
            QTest::qWait(100);
            QCOMPARE(button->type(), HomeTypeFilter::Pdf);
        }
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
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(u"w24-int-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    W24IntTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_w24int.moc"
