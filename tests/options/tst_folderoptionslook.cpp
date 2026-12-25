// SPDX-License-Identifier: GPL-2.0-or-later
// The look of Folder Options against the numbers measured on the Windows 11 property sheet (docs/fidelity/folder-options-look.md). Rectangles are
// pixels of the 382 x 488 frame at 100 % text; the colours are those of the light window (Windows has no dark one). Our own rows shift some groups:
// the table says so where it happens. The rows that move to Preferences (block "folderOptionsMovedRows") are hidden first: Windows does not have them.
#include "application.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerfolderoptions.h"
#include "explorermessagebox.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFontInfo>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStyle>
#include <QStyleOptionButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>
#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QPalette scheme(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(0xf3, 0xf3, 0xf3));
    p.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(28, 28, 28) : Qt::white);
    p.setColor(QPalette::Text, dark ? Qt::white : Qt::black);
    return p;
}
double textScale() { return qEnvironmentVariable("TEXTFIT_FONT_SCALE", u"1"_s).toDouble(); }
QString str(const QRect& r) { return u"(%1,%2 %3x%4)"_s.arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); }

// One open Folder Options window over a real main window.
struct Sheet {
    QTemporaryDir dir;
    std::unique_ptr<MainWindow> window;
    QPointer<QDialog> dialog;
    QTabWidget* tabs = nullptr;
    explicit Sheet(bool movedRows = false) {
        window = std::make_unique<MainWindow>(Fm::FilePath::fromLocalPath(dir.path().toUtf8().constData()));
        window->show();
        if(const double scale = textScale(); scale != 1.0) {   // after the window: its chrome puts the application font back to 9 pt
            QFont f = QApplication::font();
            f.setPointSizeF(9 * scale);
            QApplication::setFont(f);
        }
        showExplorerFolderOptions(window.get());
        dialog = window->findChild<QDialog*>(u"explorerFolderOptions"_s);
        if(!dialog) return;
        (void)QTest::qWaitForWindowExposed(dialog);
        tabs = dialog->findChild<QTabWidget*>();
        if(!movedRows) for(auto* w : dialog->findChildren<QWidget*>(u"folderOptionsMovedRows"_s)) w->hide();
        QTest::qWait(100);
    }
    ~Sheet() { delete dialog.data(); }
    QPoint origin() const { return ExplorerDialogSkin::chromeOf(dialog)->frameRect().topLeft(); }
    QRect rect(const QWidget* w) const { return QRect(w->mapTo(dialog, QPoint(0, 0)) - origin(), w->size()); }
    template<class T = QWidget> T* get(const char* name) const { return dialog->findChild<T*>(QString::fromLatin1(name)); }
    QImage grab() const { return dialog->grab().toImage().convertToFormat(QImage::Format_ARGB32); }
    QRect mark(const QAbstractButton* b) const {
        QStyleOptionButton o;
        o.initFrom(b);
        const bool check = qobject_cast<const QCheckBox*>(b);
        const QRect r = b->style()->subElementRect(check ? QStyle::SE_CheckBoxIndicator : QStyle::SE_RadioButtonIndicator, &o, b);
        return r.translated(rect(b).topLeft());
    }
    // The four lines of a group box: the frame starts at half the height of the title.
    QRect lines(const QGroupBox* g) const { const int half = QFontMetrics(g->font()).height() / 2; return rect(g).adjusted(0, half, 0, 0); }
    QGroupBox* group(int page, int index) const {
        const auto all = tabs->widget(page)->findChildren<QGroupBox*>();
        QList<QGroupBox*> sorted = all;
        std::sort(sorted.begin(), sorted.end(), [this](auto* a, auto* b) { return rect(a).y() < rect(b).y(); });
        return sorted.value(index);
    }
};
}  // namespace

class FolderOptionsLookTest : public QObject {
    Q_OBJECT
    QStringList problems_;
    void same(const QString& what, const QRect& got, const QRect& want) { if(got != want) problems_ << u"%1: %2, Windows %3"_s.arg(what, str(got), str(want)); }
    void done() { const QStringList p = std::exchange(problems_, {}); QVERIFY2(p.isEmpty(), qPrintable(u'\n' + p.join(u'\n'))); }
    static Application* app() { return static_cast<Application*>(qApp); }

private Q_SLOTS:
    void init() {
        problems_.clear();
        QFile::remove(app()->settings().profileDir(u"folder-options-look"_s) + u"/settings.conf"_s);
        app()->settings().load(u"folder-options-look"_s);
        QApplication::setPalette(scheme(false));
    }

    // ---- geometry (100 % text)
    void frameTabsAndButtonsAreTheMeasuredOnes() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        const QSize frame = ExplorerDialogSkin::chromeOf(s.dialog)->visibleSize();
        if(frame != QSize(382, 488)) problems_ << u"frame %1x%2, Windows 382x488"_s.arg(frame.width()).arg(frame.height());
        if(s.tabs->count() != 3) problems_ << u"%1 tabs, Windows 3"_s.arg(s.tabs->count());
        same(u"page"_s, s.rect(s.tabs->currentWidget()), {8, 59, 364, 390});     // inside its 1 px border (7,58 366x392)
        auto* box = s.dialog->findChild<QDialogButtonBox*>();
        same(u"OK"_s, s.rect(box->button(QDialogButtonBox::Ok)), {139, 458, 73, 21});
        same(u"Cancel"_s, s.rect(box->button(QDialogButtonBox::Cancel)), {220, 458, 73, 21});
        same(u"Apply"_s, s.rect(box->button(QDialogButtonBox::Apply)), {301, 458, 73, 21});
        const QRect bar = s.rect(s.tabs->tabBar());
        if(bar.top() != 38 || bar.bottom() != 58) problems_ << u"tab bar rows %1..%2, Windows 38..58"_s.arg(bar.top()).arg(bar.bottom());
        done();
    }
    void generalPageIsTheMeasuredOne() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs && s.group(0, 2));
        same(u"start combo"_s, s.rect(s.tabs->widget(0)->findChild<QComboBox*>()), {173, 71, 178, 21});   // (Windows cuts it at the page's edge)
        same(u"group Browse"_s, s.lines(s.group(0, 0)), {22, 102, 329, 55});
        const auto radios = s.group(0, 0)->findChildren<QRadioButton*>();
        same(u"same window"_s, s.mark(radios.at(0)), {73, 113, 13, 13});
        same(u"own window"_s, s.mark(radios.at(1)), {73, 134, 13, 13});
        // Windows has a second underline row (18 px) that we do not
        same(u"group Click"_s, s.lines(s.group(0, 1)), {22, 175, 329, 91 - 18});
        same(u"single click"_s, s.mark(s.get<QRadioButton>("openSingleClick")), {73, 189, 13, 13});
        if(auto* underline = s.get<QRadioButton>("underlineOnHover")) same(u"underline"_s, s.mark(underline), {92, 207, 13, 13});
        else problems_ << u"no radio button for the underline row"_s;
        // ... and a fourth, two-line row in Privacy (21 + 13 px)
        same(u"group Privacy"_s, s.lines(s.group(0, 2)), {22, 284 - 18, 329, 136 - 34});
        same(u"recent"_s, s.mark(s.get<QCheckBox>("showRecentFiles")), {73, 295 - 18, 13, 13});
        same(u"frequent"_s, s.mark(s.get<QCheckBox>("showFrequentFolders")), {73, 316 - 18, 13, 13});
        same(u"Clear"_s, s.rect(s.get("clearAppHistory")), {282, 391 - 18 - 34, 61, 21});
        same(u"Restore"_s, s.rect(s.get("restoreGeneralDefaults")), {243, 422, 106, 21});
        done();
    }
    void viewPageIsTheMeasuredOne() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        s.tabs->setCurrentIndex(1);
        QTest::qWait(30);
        same(u"group"_s, s.lines(s.group(1, 0)), {26, 74, 330, 91});
        same(u"Apply to Folders"_s, s.rect(s.get("applyFolderView")), {96, 134, 114, 22});
        same(u"Reset Folders"_s, s.rect(s.get("resetFolderView")), {227, 134, 114, 22});
        same(u"list"_s, s.rect(s.dialog->findChild<QScrollArea*>()), {26, 190, 330, 195});
        same(u"Restore"_s, s.rect(s.get("restoreViewDefaults")), {252, 402, 103, 21});
        // rows of 16 px, first box of level 2 at x 50, of level 3 at x 69 (row 0 is the folder "Arquivos e Pastas")
        const auto boxes = s.dialog->findChild<QScrollArea*>()->findChildren<QAbstractButton*>();
        QVERIFY(boxes.size() >= 6);
        const int rowOf[] = {1, 2, 3, 5, 6, 7};
        for(int i = 0; i < 6; ++i) same(u"list row \"%1\""_s.arg(boxes.at(i)->text()), s.mark(boxes.at(i)), {i == 3 || i == 4 ? 69 : 50, 193 + 16 * rowOf[i], 13, 13});
        done();
    }
    void searchPageIsTheMeasuredOne() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        s.tabs->setCurrentIndex(2);
        QTest::qWait(30);
        same(u"group How"_s, s.lines(s.group(2, 0)), {22, 77, 336, 53});
        same(u"index"_s, s.mark(s.get<QCheckBox>("windowsSearchIndexer")), {41, 92, 13, 13});
        same(u"group When"_s, s.lines(s.group(2, 1)), {22, 149, 336, 89});
        same(u"subfolders"_s, s.mark(s.get<QCheckBox>("searchRecursive")), {41, 162, 13, 13});
        same(u"hidden"_s, s.mark(s.get<QCheckBox>("searchHidden")), {41, 180, 13, 13});
        const QRect restore = s.rect(s.get("restoreSearchDefaults"));
        if(restore.x() != 221 || restore.size() != QSize(136, 21)) problems_ << u"Restore %1, Windows x 221, 136x21"_s.arg(str(restore));
        done();
    }

    // ---- type: 8 pt captions under the 9 pt title. The faces differ (Selawik here), so the advances agree within 4 %; a 9 pt caption is 13 % wider.
    void captionsHaveTheMeasuredWidths() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        const QFontMetricsF tab(s.tabs->tabBar()->font()), check(s.get("showRecentFiles")->font()), button(s.get("restoreGeneralDefaults")->font());
        const auto near = [this](const QString& text, const QFontMetricsF& fm, double want) {
            const double got = fm.horizontalAdvance(text);
            if(qAbs(got - want) > want * 0.04) problems_ << u"\"%1\" is %2 px wide, Windows %3"_s.arg(text).arg(got).arg(want);
        };
        near(u"Modo de Exibição"_s, tab, 84);
        near(u"Mostrar arquivos usados recentemente"_s, check, 182);
        near(u"Restaurar Padrões"_s, button, 87);
        done();
    }

    // ---- pixels of the light window
    void lightColoursAreTheMeasuredOnes() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        s.get<QCheckBox>("showRecentFiles")->setChecked(true);
        s.get<QCheckBox>("showFrequentFolders")->setChecked(false);
        QTest::mouseMove(s.dialog, QPoint(1, 1));
        const auto box = s.dialog->findChild<QDialogButtonBox*>();
        const auto check = [&](const QImage& image, const QString& what, QPointF at, QRgb want) {   // `at`: centre of a pixel of the frame
            const qreal dpr = s.dialog->devicePixelRatioF();
            const QPointF p = (at + QPointF(s.origin())) * dpr;
            const QColor got = image.pixelColor(int(p.x()), int(p.y())), expected(want);
            if(qMax(qMax(qAbs(got.red() - expected.red()), qAbs(got.green() - expected.green())), qAbs(got.blue() - expected.blue())) > 2)
                problems_ << u"%1 at %2,%3: %4, Windows %5"_s.arg(what).arg(at.x()).arg(at.y()).arg(got.name(), expected.name());
        };
        const auto centre = [&](const QRect& r) { return QRectF(r).center(); };
        s.tabs->tabBar()->clearFocus();
        QTest::qWait(30);
        QImage g = s.grab();
        check(g, u"body"_s, {4.5, 300.5}, 0xf0f0f0);
        check(g, u"body under the page"_s, {60.5, 470.5}, 0xf0f0f0);
        check(g, u"page"_s, {14.5, 300.5}, 0xf9f9f9);
        check(g, u"page border left"_s, {7.5, 300.5}, 0xe5e5e5);
        check(g, u"page border bottom"_s, {200.5, 449.5}, 0xe5e5e5);
        check(g, u"selected tab"_s, {11.5, 52.5}, 0xf9f9f9);
        check(g, u"selected tab is open below"_s, {30.5, 58.5}, 0xf9f9f9);
        check(g, u"other tab"_s, {54.5, 53.5}, 0xf3f3f3);
        check(g, u"above the other tabs"_s, {100.5, 38.5}, 0xf0f0f0);
        check(g, u"group line, left"_s, {22.5, 140.5}, 0xdcdcdc);
        check(g, u"group line, bottom"_s, {200.5, 156.5}, 0xdcdcdc);
        const QRect on = s.mark(s.get<QCheckBox>("showRecentFiles")), off = s.mark(s.get<QCheckBox>("showFrequentFolders"));
        check(g, u"ticked box"_s, QPointF(on.topLeft()) + QPointF(2.5, 3.5), 0x005fb8);
        check(g, u"empty box"_s, centre(off), 0xf3f3f3);
        check(g, u"empty box, border"_s, QPointF(off.topLeft()) + QPointF(0.5, 6.5), 0x626262);
        const QRect dot = s.mark(s.group(0, 0)->findChildren<QRadioButton*>().first());
        check(g, u"radio, dot"_s, centre(dot), 0xffffff);
        check(g, u"radio, disc"_s, QPointF(dot.topLeft()) + QPointF(2.5, 6.5), 0x005fb8);
        const auto button = [&](QWidget* b, const QString& name, QRgb fill, QRgb side, QRgb bottom) {
            const QRect r = s.rect(b);
            check(g, name + u" fill"_s, {r.left() + 5.5, r.top() + 5.5}, fill);
            check(g, name + u" left"_s, {r.left() + 0.5, r.top() + 10.5}, side);
            check(g, name + u" bottom"_s, {r.left() + 12.5, r.bottom() + 0.5}, bottom);
        };
        button(box->button(QDialogButtonBox::Ok), u"OK (default)"_s, 0xfdfdfd, 0x0078d4, 0x006bbe);
        button(box->button(QDialogButtonBox::Cancel), u"Cancel"_s, 0xfdfdfd, 0xd0d0d0, 0xbababa);
        s.get<QCheckBox>("showFrequentFolders")->setChecked(true);   // back to what is saved: Apply is off again
        QTest::qWait(30);
        g = s.grab();
        QVERIFY(!box->button(QDialogButtonBox::Apply)->isEnabled());
        button(box->button(QDialogButtonBox::Apply), u"Apply (disabled)"_s, 0xf9f9f9, 0xe9e9e9, 0xe9e9e9);
        s.tabs->setCurrentIndex(1);
        QTest::qWait(30);
        g = s.grab();
        check(g, u"list"_s, {330.5, 199.5}, 0xffffff);
        check(g, u"list border"_s, {26.5, 300.5}, 0x828790);
        check(g, u"scroll track"_s, {341.5, 300.5}, 0xf0f0f0);
        check(g, u"scroll thumb"_s, {346, 225.5}, 0x858585);
        done();
    }

    // ---- both schemes, live
    void theSheetFollowsTheSchemeWhileItIsOpen() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        const auto page = [&] { return s.grab().pixelColor(((QPointF(14.5, 300.5) + s.origin()) * s.dialog->devicePixelRatioF()).toPoint()); };
        QVERIFY2(page().lightness() > 200, qPrintable(page().name()));
        QApplication::setPalette(scheme(true));
        QTest::qWait(120);
        QVERIFY2(page().lightness() < 70, qPrintable(page().name()));
        const QImage live = s.grab();
        delete s.dialog.data();
        Sheet fresh;
        fresh.dialog->activateWindow();
        QTest::qWait(50);
        const QImage opened = fresh.grab();
        QCOMPARE(live.size(), opened.size());
        int differ = 0;
        for(int y = 0; y < live.height(); ++y) for(int x = 0; x < live.width(); ++x) differ += live.pixel(x, y) != opened.pixel(x, y);
        QVERIFY2(differ < live.width(), qPrintable(u"%1 pixels of the live sheet differ from one opened in the dark"_s.arg(differ)));
    }

    // ---- every enabled control answers to a real click at its mark and turns Apply on; the way back turns it off
    void everyControlAnswersToTheMouse() {
        Sheet s(true);
        QVERIFY(s.dialog && s.tabs);
        auto* apply = s.dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply);
        int clicked = 0;
        for(int page = 0; page < s.tabs->count(); ++page) {
            s.tabs->setCurrentIndex(page);
            QTest::qWait(30);
            for(auto* b : s.tabs->widget(page)->findChildren<QAbstractButton*>()) {
                if(!b->isEnabled() || !b->isCheckable() || (qobject_cast<QRadioButton*>(b) && b->isChecked())) continue;
                if(auto* list = s.dialog->findChild<QScrollArea*>(); list->isAncestorOf(b)) list->ensureWidgetVisible(b, 0, 0);
                QAbstractButton* back = b;
                if(qobject_cast<QRadioButton*>(b)) for(auto* other : b->parentWidget()->findChildren<QRadioButton*>()) if(other->isChecked()) back = other;
                const auto click = [&](QAbstractButton* target) {
                    const QPoint at = s.mark(target).center() + s.origin();
                    QWidget* hit = s.dialog->childAt(at);
                    if(hit != target) problems_ << u"\"%1\" is covered at its mark"_s.arg(target->text());
                    QTest::mouseClick(s.dialog->windowHandle(), Qt::LeftButton, {}, at);
                };
                const bool before = b->isChecked();
                click(b);
                if(b->isChecked() == before) problems_ << u"\"%1\" did not change"_s.arg(b->text());
                if(!apply->isEnabled()) problems_ << u"\"%1\" did not enable Apply"_s.arg(b->text());
                click(back);
                if(apply->isEnabled()) problems_ << u"\"%1\": Apply is still on after the way back"_s.arg(b->text());
                ++clicked;
            }
        }
        QVERIFY2(clicked >= 11, qPrintable(QString::number(clicked)));
        done();
    }

    // ---- keyboard
    void tabWalksThePageInReadingOrderAndTheArrowsWalkTheList() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        s.dialog->activateWindow();
        QTRY_VERIFY(s.dialog->isActiveWindow());
        QCOMPARE(s.dialog->focusWidget(), static_cast<QWidget*>(s.tabs->tabBar()));
        QStringList seen;
        for(int i = 0; i < 24; ++i) {
            QTest::keyClick(s.dialog->focusWidget(), Qt::Key_Tab);
            QWidget* w = s.dialog->focusWidget();
            if(w == s.tabs->tabBar()) break;
            seen << (w->objectName().isEmpty() ? qobject_cast<QAbstractButton*>(w)->text() : w->objectName());
        }
        const QStringList want{u"Abrir pastas na mesma janela"_s, u"Clicar duas vezes para abrir um item"_s, u"showRecentFiles"_s, u"showFrequentFolders"_s,
                               u"clearAppHistory"_s, u"openPreferences"_s, u"restoreGeneralDefaults"_s, u"OK"_s, u"Cancelar"_s};
        QCOMPARE(seen, want);
        // Ctrl+Tab turns the page; the settings list: arrows move without choosing, Space chooses, End shows the last row that can be changed
        QTest::keyClick(s.dialog->focusWidget(), Qt::Key_Tab, Qt::ControlModifier);
        QCOMPARE(s.tabs->currentIndex(), 1);
        auto* hide = s.dialog->findChild<QRadioButton*>(u"showHiddenFolders"_s)->parentWidget()->findChildren<QRadioButton*>().at(1);
        auto* show = s.get<QRadioButton>("showHiddenFolders");
        QVERIFY(hide->isChecked());
        hide->setFocus(Qt::TabFocusReason);
        QTest::keyClick(hide, Qt::Key_Up);
        QVERIFY(show->hasFocus());
        QVERIFY2(hide->isChecked(), "an arrow key must not change a setting of the list");
        QTest::keyClick(show, Qt::Key_Space);
        QVERIFY(show->isChecked());
        QTest::keyClick(show, Qt::Key_End);
        auto* last = s.get<QCheckBox>("rememberFolderViews");
        QVERIFY(last->hasFocus());
        QVERIFY2(!last->visibleRegion().isEmpty(), "the focused row is scrolled into view");
        const bool before = last->isChecked();
        QTest::keyClick(last, Qt::Key_Space);
        QCOMPARE(last->isChecked(), !before);
        QTest::keyClick(last, Qt::Key_Home);
        QVERIFY(show->hasFocus());
        QVERIFY(!show->visibleRegion().isEmpty());
    }

    // ---- states, with a real pointer: box and radio button under the pointer and pressed, a pressed button
    void statesHaveTheMeasuredColours() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        const auto at = [&](QPointF p) {
            const QPointF pixel = (p + QPointF(s.origin())) * s.dialog->devicePixelRatioF();
            return s.grab().pixelColor(int(pixel.x()), int(pixel.y()));
        };
        const auto expect = [&](const QString& what, QPointF p, QRgb want) {
            const QColor got = at(p), w(want);
            if(qAbs(got.red() - w.red()) + qAbs(got.green() - w.green()) + qAbs(got.blue() - w.blue()) > 6) problems_ << u"%1: %2, Windows %3"_s.arg(what, got.name(), w.name());
        };
        auto* window = s.dialog->windowHandle();
        s.get<QCheckBox>("showFrequentFolders")->setChecked(false);
        struct Case { QString name; QAbstractButton* button; QPointF point; QRgb hover, pressed; };
        const auto radios = s.group(0, 0)->findChildren<QRadioButton*>();
        for(const Case& c : {Case{u"empty box"_s, s.get<QCheckBox>("showFrequentFolders"), {3.5, 6.5}, 0xeaeaea, 0xe2e2e2}, Case{u"ticked box"_s, s.get<QCheckBox>("showRecentFiles"), {2.5, 3.5}, 0x196ebf, 0x327ec5},
                             Case{u"empty radio"_s, radios.at(1), {3, 6.5}, 0xeaeaea, 0xe2e2e2}, Case{u"chosen radio"_s, radios.at(0), {2, 6.5}, 0x196ebf, 0x327ec5}}) {
            const QRect mark = s.mark(c.button);
            QTest::mouseMove(window, QPoint(2, 2) + s.origin());
            QTest::mouseMove(window, mark.center() + s.origin());
            QTest::qWait(30);
            expect(c.name + u" under the pointer"_s, mark.topLeft() + c.point, c.hover);
            QTest::mousePress(window, Qt::LeftButton, {}, mark.center() + s.origin());
            QTest::qWait(30);
            expect(c.name + u" pressed"_s, mark.topLeft() + c.point, c.pressed);
            if(qobject_cast<QRadioButton*>(c.button)) expect(c.name + u" pressed, centre"_s, QRectF(mark).center(), 0xffffff);
            QTest::mouseMove(window, QPoint(2, 2) + s.origin());
            QTest::mouseRelease(window, Qt::LeftButton, {}, QPoint(2, 2) + s.origin());   // outside: nothing changes
        }
        const QRect clear = s.rect(s.get("clearAppHistory"));
        QTest::mouseMove(window, clear.center() + s.origin());
        QTest::qWait(30);
        expect(u"button under the pointer"_s, {clear.left() + 6.5, clear.top() + 5.5}, 0xe0eef9);
        QTest::mousePress(window, Qt::LeftButton, {}, clear.center() + s.origin());
        QTest::qWait(30);
        expect(u"pressed button"_s, {clear.left() + 6.5, clear.top() + 5.5}, 0xcce4f7);
        expect(u"pressed button, border"_s, {clear.left() + 0.5, clear.top() + 10.5}, 0x005499);
        QTest::mouseRelease(window, Qt::LeftButton, {}, QPoint(2, 2) + s.origin());
        done();
    }

    // ---- focus: dotted, around the caption of a box and inside a button, only from the keyboard; the blue border goes with the focus; the list's row is blue
    void theFocusLooksLikeWindows() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        s.dialog->activateWindow();
        QTRY_VERIFY(s.dialog->isActiveWindow());
        const auto dark = [&](const QRect& logical) {   // dark pixels of a one-pixel line of the frame
            const QImage image = s.grab();
            const qreal d = s.dialog->devicePixelRatioF();
            const QPoint o = s.origin();
            int n = 0;
            for(int y = qFloor((logical.top() + o.y()) * d); y < qCeil((logical.bottom() + 1 + o.y()) * d); ++y)
                for(int x = qFloor((logical.left() + o.x()) * d); x < qCeil((logical.right() + 1 + o.x()) * d); ++x) n += image.pixelColor(x, y).lightness() < 140;
            return n;
        };
        auto* box = s.get<QCheckBox>("showRecentFiles");
        const QRect mark = s.mark(box);
        const QRect left(mark.right() + 3, mark.top() + 1, 1, 11);   // the left side of the rectangle around the caption
        box->setFocus(Qt::MouseFocusReason);
        QTest::qWait(30);
        QCOMPARE(dark(left), 0);
        s.tabs->tabBar()->setFocus();
        box->setFocus(Qt::TabFocusReason);
        QTest::qWait(30);
        QVERIFY2(dark(left) >= 4, "no dotted rectangle around the caption");
        QVERIFY2(dark(left) < 11 * 2 * qCeil(s.dialog->devicePixelRatioF()) * qCeil(s.dialog->devicePixelRatioF()), "the rectangle is solid");
        auto* restore = s.get<QPushButton>("restoreGeneralDefaults");
        auto* ok = qobject_cast<QPushButton*>(s.dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok));
        QVERIFY(ok->isDefault() && !restore->isDefault());
        restore->setFocus(Qt::TabFocusReason);
        QTest::qWait(30);
        QCOMPARE(dark(left), 0);
        const QRect r = s.rect(restore);
        QVERIFY2(dark({r.left() + 3, r.top() + 5, 1, 11}) >= 4, "no dotted rectangle inside the button");
        QVERIFY2(restore->isDefault() && !ok->isDefault(), "the blue border does not go with the focus");
        s.tabs->tabBar()->setFocus();
        QVERIFY2(ok->isDefault(), "OK is the default button again");
        s.tabs->setCurrentIndex(1);
        auto* row = s.get<QCheckBox>("alwaysIcons");
        s.dialog->findChild<QScrollArea*>()->ensureWidgetVisible(row, 0, 0);
        row->setFocus(Qt::TabFocusReason);
        QTest::qWait(30);
        const QImage image = s.grab();
        const QRect m = s.mark(row);
        const QColor blue = image.pixelColor(((QPointF(m.right() + 3.5, m.top() - 0.5) + QPointF(s.origin())) * s.dialog->devicePixelRatioF()).toPoint());
        QCOMPARE(blue, QColor(0x00, 0x78, 0xd4));
    }

    // ---- the way to Preferences
    void theLinkToPreferencesIsOnTheFirstPageAndOpensThem() {
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        auto* link = s.get<QPushButton>("openPreferences");
        QVERIFY(link && link->isVisible());
        const QRect r = s.rect(link), restore = s.rect(s.get("restoreGeneralDefaults"));
        QCOMPARE(r.top(), restore.top());
        QVERIFY(r.right() < restore.left());
        QTest::mouseClick(link, Qt::LeftButton);
        PreferencesDialog* prefs = nullptr;
        for(auto* w : QApplication::topLevelWidgets()) if(auto* p = qobject_cast<PreferencesDialog*>(w); p && p->isVisible()) prefs = p;
        QVERIFY(prefs);
        QCOMPARE(prefs->parentWidget(), s.dialog.data());
        prefs->close();
    }

    // ---- right to left: pictures at the right, captions inside their groups, nothing over the text
    void mirroredSheetKeepsThePicturesBesideTheText() {
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
        const auto restore = qScopeGuard([] { QGuiApplication::setLayoutDirection(Qt::LeftToRight); });
        Sheet s;
        QVERIFY(s.dialog && s.tabs);
        for(int page = 0; page < 2; ++page) {
            s.tabs->setCurrentIndex(page);
            QTest::qWait(30);
            for(auto* g : s.tabs->widget(page)->findChildren<QGroupBox*>()) {
                auto* art = g->findChild<QWidget*>(u"folderOptionsGlyph"_s);
                QVERIFY(art);
                if(art->geometry().left() < g->width() / 2 || art->geometry().right() >= g->width()) problems_ << g->title() + u": picture at "_s + str(art->geometry());
                for(auto* b : g->findChildren<QAbstractButton*>())
                    if(s.rect(b).intersects(s.rect(art))) problems_ << g->title() + u": the picture covers "_s + b->text();
            }
        }
        const QRect bar = s.rect(s.tabs->tabBar());
        if(bar.right() < 360) problems_ << u"the tabs stay at the left: "_s + str(bar);
        done();
    }

    // ---- text: every language of the catalogues, both schemes, every page. Windows cuts long captions at the edge of the page; we never do.
    void textFitsInEveryLanguage() {
        const QDir qm(QString::fromUtf8(APP_QM_DIR));
        QStringList langs{u"pt_BR"_s};
        for(const QString& n : qm.entryList({u"pcmanfm-qt_*.qm"_s}, QDir::Files, QDir::Name)) langs << n.mid(11, n.size() - 14);
        langs.removeDuplicates();
        QVERIFY2(langs.size() >= 50, qPrintable(QString::number(langs.size())));
        const auto restore = qScopeGuard([] { QGuiApplication::setLayoutDirection(Qt::LeftToRight); });
        int widest = 0, tallest = 0;
        QStringList wide;
        for(const QString& lang : langs) {
            QTranslator translator;
            if(translator.load(qm.filePath(u"pcmanfm-qt_"_s + lang + u".qm"_s))) QCoreApplication::installTranslator(&translator);
            QGuiApplication::setLayoutDirection(QLocale(lang).textDirection());
            {
                Sheet s;   // (the rows on their way out have their own page in Preferences)
                for(int page = 0; page < s.tabs->count(); ++page) {
                    s.tabs->setCurrentIndex(page);
                    QTest::qWait(1);
                    TextFit::Audit audit(u"%1 page %2"_s.arg(lang).arg(page));
                    audit.run(s.dialog);
                    for(const auto& issue : audit.issues()) problems_ << issue.str();
                }
                const QSize size = ExplorerDialogSkin::chromeOf(s.dialog)->visibleSize();
                if(size.width() > qRound(382 * textScale())) {
                    QStringList need;
                    for(int page = 0; page < s.tabs->count(); ++page) need << QString::number(s.tabs->widget(page)->minimumSizeHint().width());
                    wide << u"%1 %2 (%3)"_s.arg(lang).arg(size.width()).arg(need.join(u'/'));
                }
                // the captions wrap instead of widening the window (a few pixels of rounding at 125 / 150 % text)
                if((lang == u"pt_BR" || lang == u"en" || lang == u"de") && qAbs(size.width() - 382 * textScale()) > 4) problems_ << u"%1: %2 px wide"_s.arg(lang).arg(size.width());
                widest = qMax(widest, size.width());
                tallest = qMax(tallest, size.height());
                if(size.height() > 1080) problems_ << u"%1: %2 px high"_s.arg(lang).arg(size.height());
            }
            QCoreApplication::removeTranslator(&translator);
        }
        qInfo().noquote() << u"largest window over %1 languages: %2 x %3"_s.arg(langs.size()).arg(widest).arg(tallest) << u"; wider than Windows':"_s << wide.join(u", "_s);
        done();
    }

    // Captures for the eye (FOLDEROPTIONS_SHOTS=<dir>): the pages, light and dark, without the rows that are on their way out.
    void captures() {
        const QString out = qEnvironmentVariable("FOLDEROPTIONS_SHOTS");
        if(out.isEmpty()) QSKIP("FOLDEROPTIONS_SHOTS is not set");
        QTranslator translator;
        if(const QString lang = qEnvironmentVariable("FOLDEROPTIONS_LANG"); !lang.isEmpty()) {
            QVERIFY(translator.load(QDir(QString::fromUtf8(APP_QM_DIR)).filePath(u"pcmanfm-qt_"_s + lang + u".qm"_s)));
            QCoreApplication::installTranslator(&translator);
            QGuiApplication::setLayoutDirection(QLocale(lang).textDirection());
        }
        for(const bool moved : {false, true}) for(const bool dark : {false, true}) {
            QApplication::setPalette(scheme(dark));
            Sheet s(moved);
            for(int page = 0; page < s.tabs->count(); ++page) {
                s.tabs->setCurrentIndex(page);
                QTest::qWait(40);
                QVERIFY(s.grab().save(QDir(out).filePath(u"%1-%2%3.png"_s.arg(dark ? u"dark"_s : u"light"_s).arg(page).arg(moved ? u"-moved"_s : QString()))));
            }
        }
        for(const bool dark : {false, true}) {   // the keyboard cues
            QApplication::setPalette(scheme(dark));
            Sheet s;
            s.dialog->activateWindow();
            int n = 0;
            for(QWidget* w : std::initializer_list<QWidget*>{s.tabs->tabBar(), s.get("showRecentFiles"), s.get("openPreferences"), s.get("restoreGeneralDefaults"), s.group(0, 0)->findChildren<QRadioButton*>().first()}) {
                w->setFocus(Qt::TabFocusReason);
                QTest::qWait(30);
                QVERIFY(s.grab().save(QDir(out).filePath(u"focus-%1-%2.png"_s.arg(dark ? u"dark"_s : u"light"_s).arg(n++))));
            }
        }
        QCoreApplication::removeTranslator(&translator);
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    for(const auto& [key, dir] : {std::pair{"XDG_CONFIG_HOME", "/.config"}, {"XDG_CACHE_HOME", "/.cache"}, {"XDG_DATA_HOME", "/.local/share"}, {"XDG_STATE_HOME", "/.state"}}) {
        QDir().mkpath(home.path() + QString::fromLatin1(dir));
        qputenv(key, (home.path() + QString::fromLatin1(dir)).toUtf8());
    }
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("EXPLORER_DIALOG_CHROME", "translucent");
    qputenv("EXPLORER_DIALOG_SHADOW", "0");
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("EXPLORERQT_LANG", "pt_BR");
    qunsetenv("LANGUAGE");
    Application app(argc, argv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init((home.path() + u"/folders.conf"_s).toUtf8().constData());
    FolderOptionsLookTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_folderoptionslook.moc"
