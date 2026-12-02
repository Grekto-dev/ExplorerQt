// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The START of the address bar (wave 23) against the Windows 11 measurements of .state/p8/w23-ref/address-start/RESUMO.md (docs/fidelity/address-bar-start.md).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include "exploreranimation.h"
#include <QtTest>
#include <QDir>
#include <QLineEdit>
#include "explorerbreadcrumb.h"
#include "exploreraddressicon.h"
#include <QScrollArea>
#include <QTemporaryDir>
#include <QToolButton>
#include <QImage>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/core/folderconfig.h>
#include <csignal>

using namespace Qt::StringLiterals;

namespace {
QPalette paletteFor(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
}   // namespace

class AddressStartTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    QString shots_ = qEnvironmentVariable("ADDRESS_START_SHOTS");
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    WinPtr openAt(bool dark, const QString& uri) {
        QApplication::setPalette(paletteFor(dark));
        const Fm::FilePath path = uri.startsWith(u'/') ? Fm::FilePath::fromLocalPath(uri.toUtf8().constData()) : Fm::FilePath::fromUri(uri.toUtf8().constData());
        WinPtr w(new PCManFM::MainWindow(path));
        w->resize(1280, 700); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(500);
        return w;
    }
    static Fm::PathBar* barOf(PCManFM::MainWindow* w) { return w->findChild<Fm::PathBar*>(); }
    void shot(PCManFM::MainWindow* w, const QString& name) {
        if(shots_.isEmpty()) return;
        QDir().mkpath(shots_);
        w->grab(QRect(0, 0, 700, 90)).save(shots_ + u'/' + name + u".png"_s);
    }
    // ---- helpers ---------------------------------------------------------------------------------------------------------------------
    static QToolButton* firstSeg(PCManFM::MainWindow* w) {
        auto* bar = barOf(w);
        auto* layout = bar->findChild<QScrollArea*>()->widget()->layout();
        for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) return b;
        return nullptr;
    }
    static QWidget* flyoutOf() {
        for(auto* top : QApplication::topLevelWidgets()) if(top->objectName() == u"explorerCrumbFlyout"_s && top->isVisible()) return top;
        return nullptr;
    }
    // A previous test's window may have been gone with the pointer over this window's bar: two moves guarantee a Leave, and widgets that
    // still claim the pointer without containing it get theirs delivered by hand.
    static void park(PCManFM::MainWindow* w) {
        QTest::mouseMove(w, QPoint(5, 5)); QTest::mouseMove(w, QPoint(700, 400)); QTest::qWait(30);
        for(auto* child : w->findChildren<QWidget*>()) {
            if(!child->underMouse() || child->rect().contains(child->mapFromGlobal(QCursor::pos()))) continue;
            QEvent leave(QEvent::Leave);
            QCoreApplication::sendEvent(child, &leave);
            child->update();
        }
        QTest::qWait(10);
    }
    // grab of the window as an image + the logical->device factor
    struct Shot { QImage im; double dpr; QPoint origin; QRgb at(double x, double y) const { return im.pixel(qBound(0, qRound((origin.x() + x) * dpr), im.width() - 1), qBound(0, qRound((origin.y() + y) * dpr), im.height() - 1)); } };
    Shot take(PCManFM::MainWindow* w, QWidget* seg) {
        QCoreApplication::processEvents();
        Shot s; s.im = w->grab().toImage().convertToFormat(QImage::Format_RGB32); s.dpr = w->devicePixelRatioF(); s.origin = seg->mapTo(w, QPoint(0, 0));
        return s;
    }
    static int lumAt(const Shot& s, double x, double y) { const QColor c = QColor::fromRgb(s.at(x, y)); return (c.red() + c.green() + c.blue()) / 3; }
    // bounding box (logical px, relative to the segment) of the pixels of region `r` that differ from `bg` by more than `thr`
    static QRectF inkBox(const Shot& s, QRect r, QRgb bg, int thr = 40) {
        double x0 = 1e9, y0 = 1e9, x1 = -1, y1 = -1;
        for(int y = qRound(r.top() * s.dpr); y < qRound(r.bottom() * s.dpr); ++y) for(int x = qRound(r.left() * s.dpr); x < qRound(r.right() * s.dpr); ++x) {
            const int px = qRound(s.origin.x() * s.dpr) + x, py = qRound(s.origin.y() * s.dpr) + y;
            if(px < 0 || py < 0 || px >= s.im.width() || py >= s.im.height()) continue;
            const QRgb c = s.im.pixel(px, py);
            if(qMax(qMax(qAbs(qRed(c) - qRed(bg)), qAbs(qGreen(c) - qGreen(bg))), qAbs(qBlue(c) - qBlue(bg))) <= thr) continue;
            x0 = qMin(x0, x / s.dpr); x1 = qMax(x1, (x + 1) / s.dpr); y0 = qMin(y0, y / s.dpr); y1 = qMax(y1, (y + 1) / s.dpr);
        }
        return x1 < 0 ? QRectF() : QRectF(QPointF(x0, y0), QPointF(x1, y1));
    }
    static bool oneX() { return qFuzzyCompare(qApp->devicePixelRatio(), 1.0); }
    static QString name(bool dark) { return dark ? u"dark"_s : u"light"_s; }

private Q_SLOTS:
    void initTestCase() { QVERIFY(root_.isValid()); QVERIFY(QDir().mkpath(root_.filePath(u"A/B"_s))); QVERIFY(QDir().mkpath(root_.filePath(u"A/C"_s))); }
    void cleanup() { QApplication::setPalette(paletteFor(false)); QCoreApplication::processEvents(); }

    // Windows (VM, 96 dpi): Início = [icon 16 px at +13][chevron plate 26x24 at +38][label at +64: 9 + text + 9], NO chevron after the name.
    // The crumb is ONE button here, so the numbers are relative to its left edge (= the bar's left edge).
    void inicioIsIconChevronNameWithNothingAfter() {
        for(const bool dark : {false, true}) {
            auto w = openAt(dark, u"home:///"_s);
            auto* seg = firstSeg(w.get());
            QVERIFY(seg && seg->text() == u"Início"_s);
            QVERIFY(seg->property("explorerChevron").toBool() == false);
            park(w.get());
            const Shot s = take(w.get(), seg);
            const QRgb bg = s.at(2, seg->height() / 2);
            const QRectF icon = inkBox(s, QRect(0, 0, 36, seg->height()), bg), chev = inkBox(s, QRect(36, 0, 28, seg->height()), bg),
                         label = inkBox(s, QRect(64, 0, seg->width() - 64, seg->height()), bg);
            QVERIFY2(icon.isValid() && icon.left() >= 12.5 && icon.left() <= 18 && icon.right() <= 29.5 && icon.width() >= 10, qPrintable(name(dark) + u" icon ink %1,%2 %3x%4 (Windows: x 14..28)"_s.arg(icon.left()).arg(icon.top()).arg(icon.width()).arg(icon.height())));
            QVERIFY2(qAbs(icon.center().y() - seg->height() / 2.0) <= 2.0, qPrintable(name(dark) + u" icon centre"_s));
            QVERIFY2(chev.isValid() && qAbs(chev.width() - 5) <= 1.5 && qAbs(chev.height() - 8) <= 1.5 && qAbs(chev.center().x() - 51) <= 1.5, qPrintable(name(dark) + u" chevron ink %1,%2 %3x%4 (Windows: 5x8 centred at +51)"_s.arg(chev.left()).arg(chev.top()).arg(chev.width()).arg(chev.height())));
            QVERIFY2(label.isValid() && label.left() >= 73 && label.left() <= 77 && seg->width() - label.right() >= 8 && seg->width() - label.right() <= 11, qPrintable(name(dark) + u" name ink from %1 to %2 of %3 (Windows: starts at +74, ends 9 before the edge)"_s.arg(label.left()).arg(label.right()).arg(seg->width())));
            QCOMPARE(PCManFM::BreadcrumbBehavior::kLeadWidth, 64);
        }
    }
    // Este Computador: the same start, but the name keeps a chevron after it (Windows: `monitor › Este Computador ›`).
    void thisComputerKeepsItsTrailingChevron() {
        auto w = openAt(true, u"computer:///"_s);
        auto* seg = firstSeg(w.get());
        QVERIFY(seg && seg->text() == u"Este Computador"_s);
        park(w.get());
        const Shot s = take(w.get(), seg);
        const QRgb bg = s.at(2, seg->height() / 2);
        const QRectF last = inkBox(s, QRect(seg->width() - 24, 0, 24, seg->height()), bg), chev = inkBox(s, QRect(36, 0, 28, seg->height()), bg);
        QVERIFY2(last.isValid() && qAbs(last.width() - 5) <= 1.5, "chevron after the name");
        const QRectF nameInk = inkBox(s, QRect(64, 0, seg->width() - 64 - 24, seg->height()), bg);
        QVERIFY2(nameInk.isValid() && nameInk.left() >= 73 && nameInk.left() <= 77 && seg->width() - 24 - nameInk.right() >= 8 && seg->width() - 24 - nameInk.right() <= 11, qPrintable(u"name ink %1..%2 of %3"_s.arg(nameInk.left()).arg(nameInk.right()).arg(seg->width())));
        QVERIFY2(chev.isValid() && qAbs(chev.center().x() - 51) <= 1.5, "leading chevron");
    }
    // Hover / pressed (dark: +13 / +7 over the bar; light: -9 / -6), the icon is inert (no plate, no tint of the bar), the chevron plate is 26x24 at +38.
    void hoverPlatesAndInertIcon() {
        if(!oneX()) QSKIP("pointer events beyond the 800x600 device screen are dropped at DPR > 1");
        for(const bool dark : {false, true}) {
            auto w = openAt(dark, u"home:///"_s);
            auto* seg = firstSeg(w.get());
            const int mid = seg->height() / 2, under = mid + 8;
            park(w.get());
            const Shot rest = take(w.get(), seg);
            const QRgb farBar = rest.at(seg->width() + 300, mid);
            // icon: nothing changes
            QTest::mouseMove(seg, QPoint(18, mid)); QTest::mouseMove(seg, QPoint(19, mid)); QTest::qWait(40);
            const Shot onIcon = take(w.get(), seg);
            QCOMPARE(seg->cursor().shape(), Qt::ArrowCursor);
            for(const int x : {8, 20, 28, 37, 70, 90}) QVERIFY2(qAbs(lumAt(onIcon, x, under) - lumAt(rest, x, under)) <= 2, qPrintable(name(dark) + u" icon hover changed x=%1"_s.arg(x)));
            QVERIFY2(onIcon.at(seg->width() + 300, mid) == farBar, "the bar must not tint under the icon");
            // the chevron
            QTest::mouseMove(seg, QPoint(50, mid)); QTest::mouseMove(seg, QPoint(51, mid)); QTest::qWait(40);
            const Shot hov = take(w.get(), seg);
            const int d = lumAt(hov, 45, under) - lumAt(rest, 45, under);
            QVERIFY2(dark ? (d >= 10 && d <= 17) : (d <= -6 && d >= -13), qPrintable(name(dark) + u" chevron hover delta %1 (Windows +13 / -9)"_s.arg(d)));
            int left = -1, right = -1;
            for(int x = 0; x < seg->width(); ++x) if(qAbs(lumAt(hov, x, under) - lumAt(rest, x, under)) >= 4) { if(left < 0) left = x; right = x; }
            QVERIFY2(left >= 37 && left <= 39 && right >= 62 && right <= 64, qPrintable(name(dark) + u" plate x %1..%2 (Windows: 38..63, 26 wide)"_s.arg(left).arg(right)));
            int top = -1, bottom = -1;
            for(int y = 0; y < seg->height(); ++y) if(qAbs(lumAt(hov, 41, y) - lumAt(rest, 41, y)) >= 4) { if(top < 0) top = y; bottom = y; }
            QVERIFY2(top >= 3 && top <= 5 && bottom >= 26 && bottom <= 28, qPrintable(name(dark) + u" plate y %1..%2 (Windows: 4..27, 24 high)"_s.arg(top).arg(bottom)));
            QVERIFY2(qAbs(lumAt(hov, 80, under) - lumAt(rest, 80, under)) <= 2, "the label is not filled while the chevron is hovered, and nothing is outlined around it");
            // pressed is weaker than hover (WinUI)
            QTest::mousePress(seg, Qt::LeftButton, {}, QPoint(51, mid)); QTest::qWait(40);
            const Shot pr = take(w.get(), seg);
            const int dp = lumAt(pr, 45, under) - lumAt(rest, 45, under);
            QVERIFY2(qAbs(dp) < qAbs(d) && qAbs(dp) >= 3, qPrintable(name(dark) + u" pressed delta %1 vs hover %2"_s.arg(dp).arg(d)));
            QTest::mouseRelease(seg, Qt::LeftButton, {}, QPoint(51, mid));
            QTRY_VERIFY(flyoutOf());
            flyoutOf()->close();
            park(w.get());
            // the name
            QTest::mouseMove(seg, QPoint(80, mid)); QTest::mouseMove(seg, QPoint(81, mid)); QTest::qWait(40);
            const Shot lab = take(w.get(), seg);
            const int dl = lumAt(lab, 68, under) - lumAt(rest, 68, under);
            QVERIFY2(dark ? (dl >= 10 && dl <= 17) : (dl <= -6 && dl >= -13), qPrintable(name(dark) + u" name hover delta %1"_s.arg(dl)));
            QVERIFY2(qAbs(lumAt(lab, 45, under) - lumAt(rest, 45, under)) <= 2, "the leading chevron stays plain while the name is hovered");
            QTest::mouseMove(seg, QPoint(300, mid)); // away
        }
    }
    // No tooltip on the icon nor on the chevron (Windows: none after 2.2 s); the icon does not open a flyout or the editor; the chevron opens the places list.
    void clicksAndTheChevronMenu() {
        if(!oneX()) QSKIP("pointer events beyond the 800x600 device screen are dropped at DPR > 1");
        auto w = openAt(true, u"home:///"_s);
        auto* seg = firstSeg(w.get());
        const int mid = seg->height() / 2;
        QVERIFY2(seg->toolTip().isEmpty(), "no tooltip on the leading crumb");
        QTest::mouseClick(seg, Qt::LeftButton, {}, QPoint(20, mid));   // the icon: a plain click of the crumb (navigates to the crumb's own page), no flyout, no editor
        QTest::qWait(60);
        QVERIFY(!flyoutOf());
        QVERIFY(!barOf(w.get())->findChild<QLineEdit*>());
        QVERIFY(w->currentPage()->isHomePage());
        QTest::mouseClick(seg, Qt::LeftButton, {}, QPoint(51, mid));
        QTRY_VERIFY(flyoutOf());
        auto* fly = flyoutOf();
        const QStringList items = fly->property("explorerItems").toStringList();
        QVERIFY2(items.size() >= 3 && items.first() == u"Início"_s && items.contains(u"Este Computador"_s), qPrintable(items.join(u'|')));
        QVERIFY(!barOf(w.get())->findChild<QLineEdit*>());
        // anchored on the chevron plate (x = +38), under the bar
        QVERIFY2(qAbs(fly->mapToGlobal(QPoint(0, 0)).x() - seg->mapToGlobal(QPoint(38, 0)).x()) <= 2, "flyout left edge on the chevron plate");
        QTest::qWait(300);
        const int row = items.indexOf(u"Este Computador"_s);
        QTest::mouseClick(fly, Qt::LeftButton, {}, QPoint(fly->width() / 2, 4 + row * 34 + 17));
        QTRY_VERIFY(w->currentPage()->path() == Fm::FilePath::fromUri("computer:///"));
        QTRY_VERIFY(!flyoutOf());
    }
    // Windows, edit mode on Início: the field shows "Início" (selected), not the URI.
    void editorOnInicioShowsTheName() {
        auto w = openAt(true, u"home:///"_s);
        auto* bar = barOf(w.get());
        bar->openEditor();
        QTest::qWait(100);
        auto* edit = bar->findChild<QLineEdit*>();
        QVERIFY(edit);
        QCOMPARE(edit->text(), u"Início"_s);
        QCOMPARE(edit->selectedText(), u"Início"_s);
        bar->closeEditor();
    }
    // ---- w33: the Lixeira, Rede and the other places that are not folders read `glyph > name`, never their URI ------------------------------------
    // The user's capture: ours `monitor trash:///`, Windows `monitor > Lixeira` (the glyph is the monitor in Windows too: .state/p8/ref/REPORT.md §7).
    void virtualRootsReadGlyphChevronAndNameNeverTheUri_data() {
        QTest::addColumn<QString>("uri"); QTest::addColumn<QString>("name"); QTest::addColumn<int>("kind"); QTest::addColumn<bool>("dark");
        for(const bool dark : {false, true}) {
            const QByteArray t = dark ? QByteArray("-dark") : QByteArray("-light");
            QTest::newRow(qPrintable(u"trash"_s + QString::fromLatin1(t))) << u"trash:///"_s << u"Lixeira"_s << int(PCManFM::ExplorerAddressIcon::Kind::Computer) << dark;
            QTest::newRow(qPrintable(u"network"_s + QString::fromLatin1(t))) << u"network:///"_s << u"Rede"_s << int(PCManFM::ExplorerAddressIcon::Kind::Network) << dark;
            QTest::newRow(qPrintable(u"computer"_s + QString::fromLatin1(t))) << u"computer:///"_s << u"Este Computador"_s << int(PCManFM::ExplorerAddressIcon::Kind::Computer) << dark;
        }
    }
    void virtualRootsReadGlyphChevronAndNameNeverTheUri() {
        QFETCH(QString, uri); QFETCH(QString, name); QFETCH(int, kind); QFETCH(bool, dark);
        auto w = openAt(dark, uri);
        auto* seg = firstSeg(w.get());
        QVERIFY(seg);
        QCOMPARE(seg->text(), name);
        QVERIFY2(seg->property("explorerLead").toBool(), "icon + its own chevron + name, like Este Computador");
        QCOMPARE(seg->property("explorerAddressKind").toInt(), kind);
        for(auto* b : barOf(w.get())->findChildren<QToolButton*>()) QVERIFY2(!b->text().contains(u":///"_s), qPrintable(u"a crumb shows the raw URI: "_s + b->text()));
        park(w.get());
        const Shot s = take(w.get(), seg);
        const QRgb bg = s.at(2, seg->height() / 2);
        const QRectF icon = inkBox(s, QRect(0, 0, 36, seg->height()), bg), chev = inkBox(s, QRect(36, 0, 28, seg->height()), bg), label = inkBox(s, QRect(64, 0, seg->width() - 64 - 24, seg->height()), bg);
        QVERIFY2(icon.isValid() && icon.left() >= 12.5 && icon.left() <= 18 && icon.right() <= 32 && icon.width() >= 10, qPrintable(u"icon ink %1,%2 %3x%4 (Windows: x 14..28; the Fluent computer is 16 px wide)"_s.arg(icon.left()).arg(icon.top()).arg(icon.width()).arg(icon.height())));
        QVERIFY2(chev.isValid() && qAbs(chev.width() - 5) <= 1.5 && qAbs(chev.center().x() - 51) <= 1.5, "leading chevron 5 px wide centred at +51");
        QVERIFY2(label.isValid() && label.left() >= 73 && label.left() <= 77, qPrintable(u"name ink starts at %1 (Windows: +74)"_s.arg(label.left())));
        shot(w.get(), u"w33-"_s + uri.left(uri.indexOf(u':')) + u"-"_s + AddressStartTest::name(dark) + u"-dpr%1"_s.arg(qApp->devicePixelRatio()));
    }
    // a folder inside the Lixeira: `glyph > Lixeira > pasta`
    void aFolderInsideTheLixeiraReadsGlyphLixeiraFolder() {
        for(const bool dark : {false, true}) {
            auto w = openAt(dark, u"trash:///pasta"_s);
            auto* bar = barOf(w.get());
            auto* layout = bar->findChild<QScrollArea*>()->widget()->layout();
            QStringList texts;
            for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) texts << b->text();
            QCOMPARE(texts, (QStringList{u"Lixeira"_s, u"pasta"_s}));
            QVERIFY(firstSeg(w.get())->property("explorerLead").toBool());
            shot(w.get(), u"w33-trash-folder-"_s + name(dark) + u"-dpr%1"_s.arg(qApp->devicePixelRatio()));
        }
    }
    // edit mode: the field of the root place reads its name (INFERRED from Início / Este Computador, which were measured); a folder inside keeps its URI
    void editorOnTheLixeiraShowsTheNameAndAFolderInsideKeepsItsUri() {
        {
            auto w = openAt(true, u"trash:///"_s);
            auto* bar = barOf(w.get());
            bar->openEditor(); QTest::qWait(100);
            auto* edit = bar->findChild<QLineEdit*>();
            QVERIFY(edit);
            QCOMPARE(edit->text(), u"Lixeira"_s);
            QCOMPARE(edit->selectedText(), u"Lixeira"_s);
            bar->closeEditor();
        }
        auto w = openAt(true, u"trash:///pasta"_s);
        auto* bar = barOf(w.get());
        bar->openEditor(); QTest::qWait(100);
        auto* edit = bar->findChild<QLineEdit*>();
        QVERIFY(edit);
        QCOMPARE(edit->text(), u"trash:///pasta"_s);
        bar->closeEditor();
    }
    // typing the name (any case, spaces around) or the URI goes to the place
    void typingTheNameOrTheUriOfAPlaceGoesThere_data() {
        QTest::addColumn<QString>("typed"); QTest::addColumn<QString>("uri");
        QTest::newRow("Lixeira") << u"Lixeira"_s << u"trash:///"_s;
        QTest::newRow("lixeira  lower, spaces") << u"  lixeira "_s << u"trash:///"_s;
        QTest::newRow("trash:///") << u"trash:///"_s << u"trash:///"_s;
        QTest::newRow("Rede") << u"Rede"_s << u"network:///"_s;
        QTest::newRow("Este Computador") << u"este computador"_s << u"computer:///"_s;
        QTest::newRow("Início") << u"Início"_s << u"home:///"_s;
    }
    void typingTheNameOrTheUriOfAPlaceGoesThere() {
        QFETCH(QString, typed); QFETCH(QString, uri);
        const QString from = uri == u"computer:///"_s ? u"trash:///"_s : u"computer:///"_s;
        auto w = openAt(true, from);
        auto* bar = barOf(w.get());
        bar->openEditor(); QTest::qWait(100);
        auto* edit = bar->findChild<QLineEdit*>();
        QVERIFY(edit);
        edit->setText(typed);
        QTest::keyClick(edit, Qt::Key_Return);
        QTRY_VERIFY2(w->currentPage()->path() == Fm::FilePath::fromUri(uri.toUtf8().constData()), qPrintable(u"went to "_s + QString::fromUtf8(w->currentPage()->path().uri().get())));
    }
    // the pure mapping (and a folder of the file system is never one of the places)
    void virtualRootMappingIsExactAndOnlyForThePlaces() {
        using namespace PCManFM::ExplorerAddressIcon;
        QCOMPARE(virtualRootName(Fm::FilePath::fromUri("trash:///")), u"Lixeira"_s);
        QCOMPARE(virtualRootName(Fm::FilePath::fromUri("trash:///a/b")), u"Lixeira"_s);
        QCOMPARE(virtualRootName(Fm::FilePath::fromUri("network:///")), u"Rede"_s);
        QCOMPARE(virtualRootName(Fm::FilePath::fromUri("computer:///")), u"Este Computador"_s);
        QCOMPARE(virtualRootName(Fm::FilePath::fromUri("home:///")), u"Início"_s);
        QVERIFY(virtualRootName(Fm::FilePath::fromLocalPath("/usr")).isEmpty());
        QVERIFY(virtualRootName(Fm::FilePath::fromUri("sftp://host.invalid/x")).isEmpty());
        QVERIFY(virtualRootName(Fm::FilePath()).isEmpty());
        QVERIFY(uriForTypedName(u"Lixeira2"_s).isEmpty() && uriForTypedName(u""_s).isEmpty() && uriForTypedName(u"/usr"_s).isEmpty());
    }
    // The root of the file system has the SAME start group as the places (Windows: FirstCrumbStackPanel is the same in every folder; address-first-crumb.md):
    // icon + chevron in a 64 px crumb, and the crumb after it starts where the label of a place does. The positions in pixels are tests/chrome/tst_firstcrumb.cpp.
    void folderStartIsTheSameGroupAsThePlaces() {
        const QString dir = QStringLiteral("/dev/shm");
        auto w = openAt(true, dir);
        auto* seg = firstSeg(w.get());
        QVERIFY(seg->property("explorerLead").toBool() && seg->property("explorerLeadFolders").toBool());
        QCOMPARE(seg->width(), PCManFM::BreadcrumbBehavior::kLeadWidth);
        QVERIFY(seg->text().isEmpty());
        QVERIFY2(PCManFM::BreadcrumbBehavior::isLeadFolders(seg), "the sub-folder chevron sits in the lead box");
    }
    // evidence for the docs and the side-by-side with the VM (ADDRESS_START_SHOTS=<dir>): rest, hover of the chevron / name (DPR 1), the places list.
    void captures() {
        if(shots_.isEmpty()) QSKIP("ADDRESS_START_SHOTS not set");
        const QString shortDir = []{ QDir().mkpath(u"/dev/shm/w23-as/A/B"_s); return u"/dev/shm/w23-as/A/B"_s; }();
        for(const bool dark : {false, true}) {
            const QString t = dark ? u"dark"_s : u"light"_s;
            for(const auto& [name, uri] : {std::pair<QString, QString>{u"home"_s, u"home:///"_s}, {u"pc"_s, u"computer:///"_s}, {u"folder"_s, shortDir}}) {
                auto w = openAt(dark, uri);
                park(w.get());
                shot(w.get(), name + u"-"_s + t + u"-dpr%1"_s.arg(qApp->devicePixelRatio()));
                if(name == u"home"_s && oneX()) {
                    auto* seg = firstSeg(w.get());
                    const int mid = seg->height() / 2;
                    QTest::mouseMove(seg, QPoint(50, mid)); QTest::mouseMove(seg, QPoint(51, mid)); QTest::qWait(60);
                    shot(w.get(), name + u"-"_s + t + u"-hover-chevron"_s);
                    QTest::mouseMove(seg, QPoint(80, mid)); QTest::mouseMove(seg, QPoint(81, mid)); QTest::qWait(60);
                    shot(w.get(), name + u"-"_s + t + u"-hover-name"_s);
                    QTest::mouseClick(seg, Qt::LeftButton, {}, QPoint(51, mid));
                    QTRY_VERIFY(flyoutOf());
                    QTest::qWait(400);
                    shot(w.get(), name + u"-"_s + t + u"-flyout-bar"_s);
                    flyoutOf()->grab().save(shots_ + u"/"_s + name + u"-"_s + t + u"-flyout.png"_s);
                    flyoutOf()->close();
                }
            }
        }
        QDir(u"/dev/shm/w23-as"_s).removeRecursively();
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
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(u"address-start-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    AddressStartTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_addressstart.moc"
