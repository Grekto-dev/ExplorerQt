// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Windows 11 message-box engine: spec rules (order, default, Esc), frame / strip / button pixels per DPR, hand-drawn severity icons,
// keyboard, the opt-in application filter over real QMessageBox objects, light/dark, and text fit. DPR comes from QT_SCALE_FACTOR.
#include "application.h"
#include "explorerdialogchrome.h"
#include "explorermessagebox.h"
#include "settings.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractButton>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QTemporaryDir>
#include <QTimer>
#include <QWindow>
#include <QtTest>
#include <cmath>
#include <memory>

using Spec = ExplorerMessageBoxSpec;
using Sev = Spec::Severity;
constexpr int kNamed = 0x10000000;

namespace {
qreal dprNow() { return qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble(); }

Spec baseSpec(Sev sev, QMessageBox::StandardButtons buttons, bool dark, const QString& text = QStringLiteral("Texto curto.")) {
    Spec s;
    s.severity = sev;
    s.title = QStringLiteral("Título");
    s.text = text;
    s.appearance = dark ? Spec::Appearance::Dark : Spec::Appearance::Light;
    for(QMessageBox::StandardButton b : {QMessageBox::Ok, QMessageBox::Yes, QMessageBox::No, QMessageBox::Cancel, QMessageBox::Retry, QMessageBox::Abort, QMessageBox::Ignore})
        if(buttons & b) s.buttons.append(Spec::standard(b));
    return s;
}

QPixmap shotOf(QWidget* w) { return w->grab(); }

// Pixel of a logical point of the grabbed window.
QColor px(const QPixmap& pm, qreal x, qreal y) {
    const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    const qreal dpr = pm.devicePixelRatio();
    return QColor::fromRgba(img.pixel(qBound(0, int(std::floor(x * dpr)), img.width() - 1), qBound(0, int(std::floor(y * dpr)), img.height() - 1)));
}
// Any pixel of the logical column x between y0 and y1 (half a device pixel apart) close to `c`: a 1 px line sits on a fractional logical row at 150 %.
bool lineNear(const QPixmap& pm, qreal x, qreal y0, qreal y1, const QColor& c, int tol = 8);
bool near(const QColor& a, const QColor& b, int tol = 6) {
    return std::abs(a.red() - b.red()) <= tol && std::abs(a.green() - b.green()) <= tol && std::abs(a.blue() - b.blue()) <= tol;
}
bool lineNear(const QPixmap& pm, qreal x, qreal y0, qreal y1, const QColor& c, int tol) {
    for(qreal y = y0; y <= y1; y += 0.25 / std::max<qreal>(1.0, pm.devicePixelRatio())) if(near(px(pm, x, y), c, tol)) return true;
    return false;
}
QString show(QWidget* w) {
    w->show();
    if(!QTest::qWaitForWindowExposed(w)) return QStringLiteral("not exposed");
    QCoreApplication::processEvents();
    return QString();
}
// Sends a key to what has the focus inside `box`, like a keyboard does.
void key(QWidget* box, Qt::Key k) {
    QWidget* target = box->focusWidget() ? box->focusWidget() : box;
    QTest::keyClick(target, k);
}
}  // namespace

class MsgBoxTest : public QObject {
    Q_OBJECT
    QTemporaryDir shots_;
    QString shotDir_;

    void save(const QPixmap& pm, const QString& name) {
        if(shotDir_.isEmpty()) return;
        pm.save(QStringLiteral("%1/%2-dpr%3.png").arg(shotDir_, name).arg(dprNow()));
    }

private Q_SLOTS:
    void initTestCase() {
        shotDir_ = qEnvironmentVariable("MSGBOX_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        qputenv("EXPLORER_MSGBOX_CHROME", "translucent");   // like every compositing display; the opaque-mask path has its own test
        qputenv("EXPLORER_MSGBOX_SHADOW", "0");
    }
    void init() { qputenv("EXPLORER_MSGBOX_SHADOW", "0"); }
    void cleanup() {
        for(QWidget* w : QApplication::topLevelWidgets()) if(w->isVisible() && (qobject_cast<QMessageBox*>(w) || qobject_cast<ExplorerMessageBox*>(w))) w->close();
    }

    // ---- the spec -------------------------------------------------------------------------------------------------------------
    void windowsButtonOrder() {
        Spec s = baseSpec(Sev::Question, QMessageBox::Cancel | QMessageBox::No | QMessageBox::Yes, false);
        QList<int> ids;
        for(const auto& b : s.orderedButtons()) ids << b.id;
        QCOMPARE(ids, (QList<int>{QMessageBox::Yes, QMessageBox::No, QMessageBox::Cancel}));
        Spec arc = baseSpec(Sev::Warning, QMessageBox::Ignore | QMessageBox::Abort | QMessageBox::Retry, false);
        ids.clear();
        for(const auto& b : arc.orderedButtons()) ids << b.id;
        QCOMPARE(ids, (QList<int>{QMessageBox::Abort, QMessageBox::Retry, QMessageBox::Ignore}));
        Spec named;
        named.buttons = {{kNamed+2, QStringLiteral("Cancelar"), Spec::Role::Reject}, {kNamed+0, QStringLiteral("Tudo"), Spec::Role::Accept},
                         {kNamed+1, QStringLiteral("Só as minhas"), Spec::Role::Normal}};
        ids.clear();
        for(const auto& b : named.orderedButtons()) ids << b.id;
        QCOMPARE(ids, (QList<int>{kNamed + 0, kNamed + 1, kNamed + 2}));   // accept, normal (creation order), reject
    }
    void escapeButtonRules() {
        QCOMPARE(baseSpec(Sev::Information, QMessageBox::Ok, false).resolvedEscapeId(), int(QMessageBox::Ok));            // a lone button
        QCOMPARE(baseSpec(Sev::Question, QMessageBox::Ok | QMessageBox::Cancel, false).resolvedEscapeId(), int(QMessageBox::Cancel));
        QCOMPARE(baseSpec(Sev::Question, QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, false).resolvedEscapeId(), int(QMessageBox::Cancel));
        QCOMPARE(baseSpec(Sev::Question, QMessageBox::Yes | QMessageBox::No, false).resolvedEscapeId(), int(QMessageBox::No));   // a lone No / Reject
        Spec none;
        none.buttons = {{kNamed+0, QStringLiteral("A"), Spec::Role::Accept}, {kNamed+1, QStringLiteral("B"), Spec::Role::Accept}};
        QCOMPARE(none.resolvedEscapeId(), -1);   // two ordinary choices: no Esc, the X is disabled (as the Win32 box)
        Spec declared = baseSpec(Sev::Question, QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, false);
        declared.escapeId = QMessageBox::No;
        QCOMPARE(declared.resolvedEscapeId(), int(QMessageBox::No));   // declared wins
    }
    void defaultButtonRules() {
        // Declared default: honoured even when it is the destructive-looking one (Windows' "Excluir Arquivo" defaults to Sim).
        Spec del = baseSpec(Sev::Warning, QMessageBox::Yes | QMessageBox::No, false);
        del.defaultId = QMessageBox::Yes;
        QCOMPARE(del.resolvedDefaultId(), int(QMessageBox::Yes));
        // Not declared + a Reject button + Warning/Critical: the safe one, never the Accept.
        for(Sev sev : {Sev::Warning, Sev::Critical}) {
            Spec s = baseSpec(sev, QMessageBox::Yes | QMessageBox::No, false);
            QCOMPARE(s.resolvedDefaultId(), int(QMessageBox::No));
        }
        // Not declared, plain information / question: the first button (Windows), i.e. the Accept.
        QCOMPARE(baseSpec(Sev::Information, QMessageBox::Ok | QMessageBox::Cancel, false).resolvedDefaultId(), int(QMessageBox::Ok));
        QCOMPARE(baseSpec(Sev::Question, QMessageBox::Yes | QMessageBox::No, false).resolvedDefaultId(), int(QMessageBox::Yes));
        Spec off = baseSpec(Sev::Warning, QMessageBox::Yes | QMessageBox::No, false);
        off.safeDefault = false;
        QCOMPARE(off.resolvedDefaultId(), int(QMessageBox::Yes));
        // A destructive named button is never picked automatically.
        Spec d;
        d.severity = Sev::Warning;
        d.buttons = {{kNamed+0, QStringLiteral("Excluir"), Spec::Role::Destructive}, {kNamed+1, QStringLiteral("Cancelar"), Spec::Role::Reject}};
        QCOMPARE(d.resolvedDefaultId(), kNamed+1);
    }
    void standardButtonsAreTranslatedByQt() {
        const Spec::Button ok = Spec::standard(QMessageBox::Ok);
        QVERIFY(!ok.text.isEmpty());
        QCOMPARE(ok.id, int(QMessageBox::Ok));
        QCOMPARE(Spec::standard(QMessageBox::Yes).role, Spec::Role::Accept);
        QCOMPARE(Spec::standard(QMessageBox::No).role, Spec::Role::Reject);
        QCOMPARE(Spec::standard(QMessageBox::Cancel).role, Spec::Role::Reject);
    }

    // ---- frame, strip, buttons ----------------------------------------------------------------------------------------------
    void frameColoursLight() { frameColours(false); }
    void frameColoursDark() { frameColours(true); }
    void frameColours(bool dark) {
        ExplorerMessageBox box;
        Spec s = baseSpec(Sev::Warning, QMessageBox::Yes | QMessageBox::No, dark, QStringLiteral("Se a extensão de um nome de arquivo for alterada, o arquivo poderá se tornar inutilizável."));
        s.informativeText = QStringLiteral("Tem certeza de que deseja alterá-la?");
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        box.setSeverity(s.severity); box.setTitle(s.title); box.setText(s.text); box.setInformativeText(s.informativeText); box.setAppearance(s.appearance);
        QVERIFY2(show(&box).isEmpty(), "box must be exposed");
        auto* panel = box.panel();
        QVERIFY(panel);
        const ExplorerDialogTheme t = ExplorerDialogTheme::of(dark);
        const QPixmap pm = shotOf(&box);
        save(pm, dark ? QStringLiteral("frame-dark") : QStringLiteral("frame-light"));
        const QRect fr = panel->frameRect();
        QCOMPARE(box.size(), panel->outerSize());
        QCOMPARE(fr.height() - 0, panel->visibleSize().height());
        // Body, title strip, footer strip, separator.
        const int right = fr.right() - 6;
        QVERIFY2(near(px(pm, right, fr.y() + 60), t.body), qPrintable(px(pm, right, fr.y() + 60).name()));
        QVERIFY2(near(px(pm, fr.right() - 70, fr.y() + 6), t.titleBar), qPrintable(px(pm, fr.right() - 70, fr.y() + 6).name()));
        const QRect foot = panel->footerRect();
        QVERIFY2(near(px(pm, fr.x() + 6, foot.y() + 3), t.footer), qPrintable(px(pm, fr.x() + 6, foot.y() + 3).name()));
        if(!dark) QVERIFY2(lineNear(pm, fr.x() + 6, foot.y() - 0.6, foot.y() + 1.6, t.footerSeparator), qPrintable(px(pm, fr.x() + 6, foot.y() + 0.2).name()));
        else QVERIFY(near(px(pm, fr.x() + 6, foot.y() + 0.6), t.body));   // the dark strip has no line
        QVERIFY(near(px(pm, fr.x() + 6, foot.y() - 3), t.body));          // and the body ends right above it
        // Title strip is 30 px under the 1 px border (31 together), footer below it, nothing of the body in the strip.
        QCOMPARE(ExplorerDialogChrome::kTitleHeight, 31);
        // Rounded top-left corner: the corner pixel is outside the arc (transparent), the border is opaque a few px along the edge.
        QCOMPARE(qAlpha(pm.toImage().pixel(0, 0)), 0);
        QVERIFY(px(pm, fr.x() + 40, fr.y() + 0.2).alpha() > 150);
        // The X is the only caption button and it is a 46 x 30 target in the strip's right end.
        QVERIFY(panel->chrome()->closeButton()->isVisible());
        QVERIFY(!panel->chrome()->minimizeButton()->isVisible());
        QCOMPARE(panel->chrome()->closeButtonRect().size(), QSize(46, 30));
        QCOMPARE(panel->chrome()->caption(), ExplorerDialogChrome::Caption::CloseOnly);
    }
    void buttonMetricsShell() { buttonMetrics(Spec::Profile::Shell, QSize(66, 21), 8, 40); }
    void buttonMetricsWin32() { buttonMetrics(Spec::Profile::Win32, QSize(75, 23), 8, 42); }
    void buttonMetrics(Spec::Profile profile, QSize size, int gap, int strip) {
        ExplorerMessageBox box;
        box.setProfile(profile);
        box.setSeverity(Sev::Question);
        box.setText(QStringLiteral("Deseja salvar?"));
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        QVERIFY(show(&box).isEmpty());
        auto* panel = box.panel();
        const auto btns = panel->buttons();
        QCOMPARE(btns.size(), 2);
        QCOMPARE(btns[0]->size(), size);
        QCOMPARE(btns[1]->size(), size);
        QCOMPARE(btns[1]->x() - (btns[0]->x() + btns[0]->width()), gap);
        const QRect fr = panel->frameRect();
        QCOMPARE(btns[1]->geometry().right() + 1, fr.right() + 1 - ExplorerMessageBoxMetrics::of(profile).buttonRight);
        QCOMPARE(btns[0]->y(), btns[1]->y());
        const QRect foot = panel->footerRect();
        QVERIFY(foot.contains(btns[0]->geometry()));
        QCOMPARE(foot.height(), strip);   // the strip (without the line over it) from the measured layout
        // Order: Sim, Não.
        QVERIFY(btns[0]->x() < btns[1]->x());
        QCOMPARE(panel->idOf(btns[0]), int(QMessageBox::Yes));
    }
    void widthFollowsTextAndStaysWithinTheLimit() {
        ExplorerMessageBox shortBox, longBox;
        shortBox.setText(QStringLiteral("Curto."));
        shortBox.setStandardButtons(QMessageBox::Ok);
        longBox.setText(QString(400, QLatin1Char('x')).replace(QLatin1Char('x'), QStringLiteral("palavra ")));
        longBox.setStandardButtons(QMessageBox::Ok);
        shortBox.ensureBuilt(); longBox.ensureBuilt();
        QVERIFY(shortBox.panel()->visibleSize().width() < longBox.panel()->visibleSize().width());
        const auto m = ExplorerMessageBoxMetrics::of(Spec::Profile::Shell);
        const qreal scale = std::max<qreal>(1.0, QFontInfo(QApplication::font()).pixelSize() / 12.0);
        QVERIFY(longBox.panel()->visibleSize().width() <= m.textX + int(m.maxTextWidth * scale) + m.textRight + 2);
        QVERIFY(longBox.panel()->visibleSize().height() > shortBox.panel()->visibleSize().height() + 30);   // it wrapped
        QVERIFY(show(&longBox).isEmpty());
        QVERIFY(longBox.width() < QGuiApplication::primaryScreen()->availableGeometry().width());
    }

    // ---- severity icons ---------------------------------------------------------------------------------------------------
    void severityIconsHaveTheirColours() {
        struct Case { Sev sev; int dx, dy; std::function<bool(const QColor&)> ok; const char* name; };
        const QList<Case> cases = {
            {Sev::Critical, 16, 6, [](const QColor& c) { return c.red() > 150 && c.green() < 110 && c.blue() < 110; }, "critical: red disc"},
            {Sev::Warning, 9, 26, [](const QColor& c) { return c.red() > 235 && c.green() > 160 && c.blue() < 60; }, "warning: yellow triangle"},
            {Sev::Information, 16, 5, [](const QColor& c) { return c.blue() > 150 && c.red() < 110; }, "information: blue disc"},
            {Sev::Question, 16, 5, [](const QColor& c) { return c.blue() > 150 && c.red() < 110; }, "question: blue disc"},
        };
        for(const Case& c : cases) {
            const QPixmap pm = ExplorerMessageBoxPanel::severityPixmap(c.sev, 32, dprNow());
            QCOMPARE(pm.devicePixelRatio(), dprNow());
            QCOMPARE(pm.size(), QSize(qRound(32 * dprNow()), qRound(32 * dprNow())));
            const QColor got = px(pm, c.dx, c.dy);
            QVERIFY2(c.ok(got), qPrintable(QStringLiteral("%1 sampled %2").arg(QLatin1String(c.name), got.name())));
            QCOMPARE(qAlpha(pm.toImage().pixel(0, 0)), 0);   // the corner of the 32 px slot is empty
        }
        // None draws nothing and the text moves left.
        QVERIFY(ExplorerMessageBoxPanel::severityPixmap(Sev::None, 32, 1).isNull());
    }
    void iconsAreDistinctAndSymmetricEnough() {
        QList<QImage> imgs;
        for(Sev s : {Sev::Critical, Sev::Warning, Sev::Information, Sev::Question}) imgs << ExplorerMessageBoxPanel::severityPixmap(s, 32, 1).toImage();
        for(int i = 0; i < imgs.size(); ++i)
            for(int j = i + 1; j < imgs.size(); ++j) QVERIFY(imgs[i] != imgs[j]);
        // Every icon has ink in the middle and stays inside its 32 x 32 slot with a margin of at least 1 px on each side.
        for(const QImage& img : imgs) {
            int minx = 99, maxx = -1, miny = 99, maxy = -1;
            for(int y = 0; y < img.height(); ++y) for(int x = 0; x < img.width(); ++x) if(qAlpha(img.pixel(x, y)) > 40) { minx = std::min(minx, x); maxx = std::max(maxx, x); miny = std::min(miny, y); maxy = std::max(maxy, y); }
            QVERIFY(minx >= 0 && maxx <= img.width() - 1 && minx <= 3 && maxx >= img.width() - 4);
            QVERIFY(miny <= 3 && maxy >= img.height() - 5);
        }
    }
    void customIconPixmapWins() {
        ExplorerMessageBox box;
        QPixmap pm(20, 20);
        pm.fill(QColor(10, 200, 30));
        box.setIconPixmap(pm);
        box.setText(QStringLiteral("x"));
        box.setStandardButtons(QMessageBox::Ok);
        QVERIFY(show(&box).isEmpty());
        const QPixmap shot = shotOf(&box);
        const QRect ic = box.panel()->iconRect();
        QVERIFY(near(px(shot, ic.center().x(), ic.center().y()), QColor(10, 200, 30), 30));
    }

    // ---- keyboard / focus -------------------------------------------------------------------------------------------------------
    void enterPressesTheDeclaredDefault() {
        ExplorerMessageBox box;
        box.setSeverity(Sev::Warning);
        box.setText(QStringLiteral("Excluir?"));
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        box.setDefaultButton(QMessageBox::Yes);   // measured on Windows
        QVERIFY(show(&box).isEmpty());
        QCOMPARE(box.panel()->defaultButton(), box.panel()->buttonForId(QMessageBox::Yes));
        QVERIFY(box.panel()->buttonForId(QMessageBox::Yes)->hasFocus() || box.focusWidget() == box.panel()->buttonForId(QMessageBox::Yes));
        QTimer::singleShot(0, &box, [&] { key(&box, Qt::Key_Return); });
        QCOMPARE(box.exec(), int(QMessageBox::Yes));
        QCOMPARE(box.clickedId(), int(QMessageBox::Yes));
    }
    void safeDefaultOnDestructiveWarnings() {
        ExplorerMessageBox box;
        box.setSeverity(Sev::Warning);
        box.setText(QStringLiteral("Excluir permanentemente?"));
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);   // nothing declared
        QVERIFY(show(&box).isEmpty());
        QCOMPARE(box.panel()->defaultButton(), box.panel()->buttonForId(QMessageBox::No));
        QTimer::singleShot(0, &box, [&] { key(&box, Qt::Key_Enter); });
        QCOMPARE(box.exec(), int(QMessageBox::No));
    }
    void escapeClosesAsCancel() {
        ExplorerMessageBox box;
        box.setText(QStringLiteral("Salvar?"));
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        QVERIFY(show(&box).isEmpty());
        QVERIFY(box.panel()->chrome()->closeEnabled());
        QTimer::singleShot(0, &box, [&] { key(&box, Qt::Key_Escape); });
        QCOMPARE(box.exec(), int(QMessageBox::Cancel));
    }
    void closeButtonIsTheEscapeButton() {
        ExplorerMessageBox box;
        box.setText(QStringLiteral("Salvar?"));
        box.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
        QVERIFY(show(&box).isEmpty());
        QTimer::singleShot(0, &box, [&] { box.panel()->chrome()->closeButton()->setFocus(); QTest::mouseClick(box.panel()->chrome()->closeButton(), Qt::LeftButton); });
        QCOMPARE(box.exec(), int(QMessageBox::Cancel));
    }
    void withoutAnEscapeButtonEscAndXDoNothing() {
        ExplorerMessageBox box;
        box.setText(QStringLiteral("Escolha."));
        box.addButton(QStringLiteral("A"), ExplorerMessageBox::Role::Accept);
        box.addButton(QStringLiteral("B"), ExplorerMessageBox::Role::Accept);
        QVERIFY(show(&box).isEmpty());
        QVERIFY(!box.panel()->chrome()->closeEnabled());
        key(&box, Qt::Key_Escape);
        box.close();
        QVERIFY(box.isVisible());
        QTimer::singleShot(0, &box, [&] { box.panel()->buttonForId(box.spec().buttons.at(1).id)->click(); });
        QCOMPARE(box.exec(), box.spec().buttons.at(1).id);
    }
    void arrowsAndTabMoveBetweenButtonsAndSpaceActivates() {
        ExplorerMessageBox box;
        box.setSeverity(Sev::Question);
        box.setText(QStringLiteral("Salvar?"));
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        box.setDefaultButton(QMessageBox::Yes);
        QVERIFY(show(&box).isEmpty());
        auto* p = box.panel();
        key(&box, Qt::Key_Right);
        QCOMPARE(box.focusWidget(), p->buttonForId(QMessageBox::No));
        key(&box, Qt::Key_Right);
        QCOMPARE(box.focusWidget(), p->buttonForId(QMessageBox::Cancel));
        key(&box, Qt::Key_Left);
        QCOMPARE(box.focusWidget(), p->buttonForId(QMessageBox::No));
        QTimer::singleShot(0, &box, [&] { key(&box, Qt::Key_Space); });
        QCOMPARE(box.exec(), int(QMessageBox::No));
    }
    void staticApiReturnsTheClickedStandardButton() {
        QTimer::singleShot(50, [] {
            for(QWidget* w : QApplication::topLevelWidgets())
                if(auto* b = qobject_cast<ExplorerMessageBox*>(w)) if(b->isVisible()) { b->panel()->buttonForId(QMessageBox::No)->click(); return; }
        });
        const auto r = ExplorerMessageBox::question(nullptr, QStringLiteral("T"), QStringLiteral("Pergunta?"));
        QCOMPARE(r, QMessageBox::No);
        QTimer::singleShot(50, [] {
            for(QWidget* w : QApplication::topLevelWidgets())
                if(auto* b = qobject_cast<ExplorerMessageBox*>(w)) if(b->isVisible()) { QTest::keyClick(b->focusWidget() ? b->focusWidget() : b, Qt::Key_Return); return; }
        });
        QCOMPARE(ExplorerMessageBox::information(nullptr, QStringLiteral("T"), QStringLiteral("Info")), QMessageBox::Ok);
    }

    // ---- the application filter over real QMessageBox objects -----------------------------------------------------------------
    void filterDressesAQMessageBoxAndKeepsItsContract() {
        QVERIFY(ExplorerMessageBoxFilter::enabled());
        QMessageBox box(QMessageBox::Warning, QStringLiteral("Excluir"), QStringLiteral("Excluir o arquivo?"), QMessageBox::Yes | QMessageBox::No);
        box.setDefaultButton(QMessageBox::No);
        QVERIFY(show(&box).isEmpty());
        auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
        QVERIFY2(panel, qPrintable(ExplorerMessageBoxFilter::notDressedReason(&box)));
        QVERIFY(box.windowFlags() & Qt::FramelessWindowHint);
        QCOMPARE(box.size(), panel->outerSize());
        QCOMPARE(panel->textLabel()->text(), QStringLiteral("Excluir o arquivo?"));
        QCOMPARE(panel->defaultButton(), panel->buttonForId(QMessageBox::No));
        // The original buttons are still there, hidden, and clicking ours drives them.
        QVERIFY(box.button(QMessageBox::Yes) && !box.button(QMessageBox::Yes)->isVisible());
        QTimer::singleShot(0, &box, [&] { panel->buttonForId(QMessageBox::Yes)->click(); });
        QCOMPARE(box.exec(), int(QMessageBox::Yes));
        QCOMPARE(box.clickedButton(), box.button(QMessageBox::Yes));
        QCOMPARE(box.standardButton(box.clickedButton()), QMessageBox::Yes);
    }
    void filterEscAndEnterAndX() {
        {   // Enter fires the declared default (the original box would have done the same), Esc the Cancel
            QMessageBox box(QMessageBox::Question, QStringLiteral("T"), QStringLiteral("Salvar?"), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
            box.setDefaultButton(QMessageBox::Save);
            QVERIFY(show(&box).isEmpty());
            QTimer::singleShot(0, &box, [&] { key(&box, Qt::Key_Return); });
            QCOMPARE(box.exec(), int(QMessageBox::Save));
        }
        {
            QMessageBox box(QMessageBox::Question, QStringLiteral("T"), QStringLiteral("Salvar?"), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
            QVERIFY(show(&box).isEmpty());
            QTimer::singleShot(0, &box, [&] { key(&box, Qt::Key_Escape); });
            QCOMPARE(box.exec(), int(QMessageBox::Cancel));
        }
        {   // the X
            QMessageBox box(QMessageBox::Information, QStringLiteral("T"), QStringLiteral("Feito."), QMessageBox::Ok);
            QVERIFY(show(&box).isEmpty());
            auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
            QVERIFY(panel && panel->chrome()->closeEnabled());
            QTimer::singleShot(0, &box, [&] { QTest::mouseClick(panel->chrome()->closeButton(), Qt::LeftButton); });
            QCOMPARE(box.exec(), int(QMessageBox::Ok));
        }
        {   // two plain choices: X disabled and Esc ignored, like Qt's own box
            QMessageBox box;
            box.setText(QStringLiteral("Escolha"));
            box.addButton(QStringLiteral("A"), QMessageBox::AcceptRole);
            box.addButton(QStringLiteral("B"), QMessageBox::AcceptRole);
            QVERIFY(show(&box).isEmpty());
            auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
            QVERIFY(panel);
            QVERIFY(!panel->chrome()->closeEnabled());
            key(&box, Qt::Key_Escape);
            QVERIFY(box.isVisible());
            box.close();
        }
    }
    void filterNeverMakesAnUndeclaredDefaultDestructive() {
        QMessageBox box(QMessageBox::Warning, QStringLiteral("T"), QStringLiteral("Tem certeza?"), QMessageBox::Yes | QMessageBox::No);   // no default declared
        QVERIFY(show(&box).isEmpty());
        auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
        QVERIFY(panel);
        QCOMPARE(panel->defaultButton(), panel->buttonForId(QMessageBox::No));
        box.close();
    }
    void filterKeepsButtonOrderCustomButtonsAndTextFormat() {
        QMessageBox box(QMessageBox::Question, QStringLiteral("Exportar menu"), QStringLiteral("O que exportar?"));
        auto* all = box.addButton(QStringLiteral("Tudo (padrão + personalizadas)"), QMessageBox::AcceptRole);
        auto* mine = box.addButton(QStringLiteral("Só entradas personalizadas"), QMessageBox::ActionRole);
        auto* cancel = box.addButton(QMessageBox::Cancel);
        box.setTextFormat(Qt::PlainText);
        box.setText(QStringLiteral("<b>não é negrito</b>"));
        QVERIFY(show(&box).isEmpty());
        auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
        QVERIFY(panel);
        QCOMPARE(panel->buttons().size(), 3);
        QCOMPARE(panel->buttons()[0]->text(), all->text());
        QCOMPARE(panel->buttons()[1]->text(), mine->text());
        QCOMPARE(panel->buttons()[2]->text(), cancel->text());
        QCOMPARE(panel->textLabel()->textFormat(), Qt::PlainText);
        QTimer::singleShot(0, &box, [&] { panel->buttons()[1]->click(); });
        box.exec();
        QCOMPARE(box.clickedButton(), mine);
    }
    void filterOptOutAndUnsupportedBoxesStayNative() {
        {
            QMessageBox box(QMessageBox::Information, QStringLiteral("T"), QStringLiteral("nativa"), QMessageBox::Ok);
            box.setProperty("explorerNativeMessageBox", true);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(!ExplorerMessageBoxFilter::panelOf(&box));
            QVERIFY(!(box.windowFlags() & Qt::FramelessWindowHint));
        }
        {
            QMessageBox box(QMessageBox::Information, QStringLiteral("T"), QStringLiteral("com detalhes"), QMessageBox::Ok);
            box.setDetailedText(QStringLiteral("linha 1\nlinha 2"));
            QVERIFY(show(&box).isEmpty());
            QVERIFY(!ExplorerMessageBoxFilter::panelOf(&box));
            QVERIFY(ExplorerMessageBoxFilter::notDressedReason(&box).contains(QStringLiteral("detailed")));
        }
    }
    void filterCanBeSwitchedOff() {
        ExplorerMessageBoxFilter::setEnabled(false);
        {
            QMessageBox box(QMessageBox::Information, QStringLiteral("T"), QStringLiteral("x"), QMessageBox::Ok);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(!ExplorerMessageBoxFilter::panelOf(&box));
            QVERIFY(!(box.windowFlags() & Qt::FramelessWindowHint));
        }
        ExplorerMessageBoxFilter::setEnabled(true);
        {
            QMessageBox box(QMessageBox::Information, QStringLiteral("T"), QStringLiteral("x"), QMessageBox::Ok);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(ExplorerMessageBoxFilter::panelOf(&box));
        }
    }
    void theAppsOwnErrorBoxAndQtStaticsAreDressed() {
        {
            std::unique_ptr<QMessageBox> box(PCManFM::Application::makeErrorBox(nullptr, QStringLiteral("Erro"), QStringLiteral("O emulador de terminal não foi definido.")));
            QVERIFY(show(box.get()).isEmpty());
            QVERIFY(ExplorerMessageBoxFilter::panelOf(box.get()));
            QCOMPARE(ExplorerMessageBoxFilter::panelOf(box.get())->spec().severity, Sev::Critical);
            QCOMPARE(ExplorerMessageBoxFilter::panelOf(box.get())->textLabel()->textFormat(), Qt::PlainText);   // GIO text stays plain
        }
        bool dressed = false;
        QTimer::singleShot(80, [&] {
            for(QWidget* w : QApplication::topLevelWidgets())
                if(auto* b = qobject_cast<QMessageBox*>(w)) if(b->isVisible()) {
                    dressed = ExplorerMessageBoxFilter::panelOf(b) != nullptr;
                    if(dressed) ExplorerMessageBoxFilter::panelOf(b)->buttonForId(QMessageBox::No)->click();
                    else b->button(QMessageBox::No)->click();
                    return;
                }
        });
        const auto r = QMessageBox::question(nullptr, QStringLiteral("Muitos arquivos"), QStringLiteral("Deseja abrir esses 25 arquivos?"));
        QVERIFY(dressed);
        QCOMPARE(r, QMessageBox::No);
    }
    void filterFollowsTheLightAndDarkPalette() {
        const QPalette old = QApplication::palette();
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); dark.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(dark);
        {
            QMessageBox box(QMessageBox::Information, QStringLiteral("T"), QStringLiteral("escuro"), QMessageBox::Ok);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(ExplorerMessageBoxFilter::panelOf(&box)->dark());
            const QPixmap pm = shotOf(&box);
            const QRect fr = ExplorerMessageBoxFilter::panelOf(&box)->frameRect();
            QVERIFY(near(px(pm, fr.right() - 6, fr.y() + 60), QColor(44, 44, 44)));
        }
        QPalette light;
        light.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0)); light.setColor(QPalette::WindowText, Qt::black);
        QApplication::setPalette(light);
        {
            QMessageBox box(QMessageBox::Information, QStringLiteral("T"), QStringLiteral("claro"), QMessageBox::Ok);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(!ExplorerMessageBoxFilter::panelOf(&box)->dark());
            const QPixmap pm = shotOf(&box);
            const QRect fr = ExplorerMessageBoxFilter::panelOf(&box)->frameRect();
            QVERIFY(near(px(pm, fr.right() - 6, fr.y() + 60), QColor(255, 255, 255)));
        }
        QApplication::setPalette(old);
    }

    // ---- shadow margin and the opaque fallback -----------------------------------------------------------------------------------
    void shadowMarginIsTransparentAndShapeIsKept() {
        qputenv("EXPLORER_MSGBOX_SHADOW", "1");
        ExplorerMessageBox box;
        box.setText(QStringLiteral("Sombra."));
        box.setStandardButtons(QMessageBox::Ok);
        QVERIFY(show(&box).isEmpty());
        QCOMPARE(box.panel()->chrome()->margin(), 12);
        QCOMPARE(box.size(), box.panel()->visibleSize() + QSize(24, 24));
        QCOMPARE(box.panel()->frameRect().topLeft(), QPoint(12, 12));
        const QPixmap pm = shotOf(&box);
        QVERIFY(px(pm, 1, box.height() / 2).alpha() < 40);                        // outside the frame: shadow only (faint)
        QVERIFY(px(pm, 12 + 40, 12 + 12).alpha() == 255);                         // inside the frame
        qputenv("EXPLORER_MSGBOX_SHADOW", "0");
    }

    // ---- captures: 4 severities x 4 button sets x light/dark -----------------------------------------------------------------------
    void captureMatrix() {
        const QList<QPair<QString, QMessageBox::StandardButtons>> sets = {
            {QStringLiteral("ok"), QMessageBox::Ok}, {QStringLiteral("okcancel"), QMessageBox::Ok | QMessageBox::Cancel},
            {QStringLiteral("yesno"), QMessageBox::Yes | QMessageBox::No}, {QStringLiteral("yesnocancel"), QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel}};
        const QList<QPair<QString, Sev>> sevs = {{QStringLiteral("error"), Sev::Critical}, {QStringLiteral("warning"), Sev::Warning},
                                                 {QStringLiteral("info"), Sev::Information}, {QStringLiteral("question"), Sev::Question}};
        int n = 0;
        QSet<QByteArray> hashes;
        for(bool dark : {false, true})
            for(const auto& sv : sevs)
                for(const auto& set : sets)
                    for(auto profile : {Spec::Profile::Shell, Spec::Profile::Win32}) {
                        ExplorerMessageBox box;
                        Spec s = baseSpec(sv.second, set.second, dark, QStringLiteral("Texto curto."));
                        s.profile = profile;
                        box.setProfile(profile); box.setAppearance(s.appearance); box.setSeverity(s.severity); box.setTitle(s.title);
                        box.setText(s.text); box.setStandardButtons(set.second);
                        QVERIFY(show(&box).isEmpty());
                        const QPixmap pm = shotOf(&box);
                        QVERIFY(!pm.isNull());
                        QCOMPARE(box.size(), box.panel()->outerSize());
                        save(pm, QStringLiteral("%1-%2-%3-%4").arg(dark ? QStringLiteral("dark") : QStringLiteral("light"), sv.first, set.first,
                                                   profile == Spec::Profile::Shell ? QStringLiteral("shell") : QStringLiteral("win32")));
                        QCryptographicHash h(QCryptographicHash::Sha1);
                        h.addData(QByteArrayView(reinterpret_cast<const char*>(pm.toImage().constBits()), qsizetype(pm.toImage().sizeInBytes())));
                        hashes.insert(h.result());
                        ++n;
                    }
        QCOMPARE(n, 64);
        QCOMPARE(hashes.size(), 64);   // every combination looks different (icon, buttons, colours)
    }
    void captureRichBox() {   // the "Excluir Arquivo" shape: question, data block with a thumbnail, Sim default
        for(bool dark : {false, true}) {
            ExplorerMessageBox box;
            box.setProfile(Spec::Profile::Shell);
            box.setAppearance(dark ? Spec::Appearance::Dark : Spec::Appearance::Light);
            box.setTitle(QStringLiteral("Excluir Arquivo"));
            box.setSeverity(Sev::Warning);
            box.setText(QStringLiteral("Tem certeza de que deseja excluir este arquivo permanentemente?"));
            QPixmap thumb(40, 52);
            thumb.fill(QColor(235, 235, 235));
            box.setDataLines({QStringLiteral("existe.txt"), QStringLiteral("Tipo: Documento de Texto"), QStringLiteral("Tamanho: 14 bytes"),
                              QStringLiteral("Data de modificação: 21/11/2026 22:14")}, thumb);
            box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
            box.setDefaultButton(QMessageBox::Yes);
            QVERIFY(show(&box).isEmpty());
            QCOMPARE(box.panel()->dataLabels().size(), 4);
            QVERIFY(box.panel()->dataRect().isValid());
            QVERIFY(box.panel()->dataRect().bottom() < box.panel()->footerRect().top());
            QVERIFY(box.panel()->dataLabels()[0]->x() > box.panel()->textLabel()->x());
            save(shotOf(&box), dark ? QStringLiteral("rich-dark") : QStringLiteral("rich-light"));
        }
    }

    // ---- text fit (the CTest matrix sets DPR and the font scale) -----------------------------------------------------------------
    void textFitMatrix() {
        const QStringList texts = {
            QStringLiteral("Texto curto."),
            QStringLiteral("Não foi possível criar o arquivo ZIP porque o programa zip não foi encontrado neste computador. Instale-o e tente de novo; nada foi alterado."),
            QStringLiteral("The operation could not be completed because the destination folder is read-only and the file system did not report any further details about it."),
            QStringLiteral("Der Vorgang konnte nicht abgeschlossen werden, weil der Zielordner schreibgeschützt ist: Donaudampfschifffahrtsgesellschaftskapitänsmütze."),
            QStringLiteral("Не удалось выполнить операцию: целевая папка доступна только для чтения, а файловая система не сообщила подробностей."),
            QStringLiteral("操作を完了できませんでした。コピー先のフォルダーは読み取り専用で、ファイルシステムから詳細は報告されませんでした。"),
            QStringLiteral("/home/usuario/Documentos/Pasta com nome muito comprido/Subpasta/relatorio-trimestral-final-revisado-2026-versao-definitiva.txt"),
        };
        const QList<QMessageBox::StandardButtons> sets = {QMessageBox::Ok, QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Yes | QMessageBox::No,
                                                          QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Retry | QMessageBox::Cancel};
        int audited = 0, checked = 0;
        QStringList problems;
        for(bool dark : {false, true})
            for(Sev sev : {Sev::Critical, Sev::Warning, Sev::Information, Sev::Question})
                for(const QString& text : texts)
                    for(auto profile : {Spec::Profile::Shell, Spec::Profile::Win32}) {
                        const auto buttons = sets.at(audited % sets.size());
                        ExplorerMessageBox box;
                        box.setProfile(profile);
                        box.setAppearance(dark ? Spec::Appearance::Dark : Spec::Appearance::Light);
                        box.setSeverity(sev);
                        box.setTitle(QStringLiteral("Um título de janela razoavelmente comprido para a faixa"));
                        box.setText(text);
                        if(audited % 3 == 0) box.setInformativeText(QStringLiteral("Tem certeza de que deseja continuar com esta operação agora mesmo?"));
                        if(audited % 5 == 0) box.setDataLines({QStringLiteral("relatorio-trimestral-final-revisado-2026-versao-definitiva-do-ano.txt"), QStringLiteral("Tipo: Documento de Texto"),
                                                               QStringLiteral("Tamanho: 14 bytes"), QStringLiteral("Data de modificação: segunda-feira, 23 de novembro de 2026, 19:35:28")}, QPixmap());
                        box.setStandardButtons(buttons);
                        QVERIFY(show(&box).isEmpty());
                        TextFit::Audit a(QStringLiteral("msgbox(%1,%2,%3,%4)").arg(dark).arg(int(sev)).arg(audited).arg(int(profile)));
                        a.run(&box);
                        for(const auto& i : a.issues()) problems << i.str();
                        checked += a.checked();
                        const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
                        if(box.width() > avail.width() || box.height() > avail.height()) problems << QStringLiteral("box %1 larger than the screen: %2x%3").arg(audited).arg(box.width()).arg(box.height());
                        // The text label shows all its text: its height covers the wrapped lines and its width the longest word.
                        auto* l = box.panel()->textLabel();
                        if(l->heightForWidth(l->width()) > l->height()) problems << QStringLiteral("text label %1 too short").arg(audited);
                        ++audited;
                    }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY(checked > audited * 3);   // the audit really looked at labels and buttons
        // Dressed QMessageBox (what the app really shows) with a long GIO-like text.
        QMessageBox real(QMessageBox::Critical, QStringLiteral("Erro"), texts.at(1), QMessageBox::Ok | QMessageBox::Cancel);
        QVERIFY(show(&real).isEmpty());
        TextFit::Audit b(QStringLiteral("QMessageBox dressed"));
        b.run(&real);
        QStringList realProblems;
        for(const auto& i : b.issues()) realProblems << i.str();
        QVERIFY2(realProblems.isEmpty(), qPrintable(realProblems.join(QLatin1Char('\n'))));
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
    qunsetenv("EXPLORER_MSGBOX_SKIN");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("msgbox-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    MsgBoxTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_msgbox.moc"
