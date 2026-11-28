// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Windows 11 message-box engine: spec rules (order, default, Esc), frame / strip / button pixels per DPR, hand-drawn severity icons,
// keyboard, the opt-in application filter over real QMessageBox objects, light/dark, and text fit. DPR comes from QT_SCALE_FACTOR.
#include "application.h"
#include "explorerchrome.h"
#include "explorerdialogchrome.h"
#include "explorermessagebox.h"
#include "explorerwindowshape.h"
#include "settings.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractButton>
#include <QCheckBox>
#include <QTextEdit>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QTemporaryDir>
#include <QTimer>
#include <QWindow>
#include <QtTest>
#include <cmath>
#include <memory>

using Spec = ExplorerMessageBoxSpec;
using Sev = Spec::Severity;
using Role = Spec::Role;
constexpr int kNamed = 0x10000000;

// libfm's MountOperationQuestionDialog in miniature: a QMessageBox subclass whose buttons are all AcceptRole and whose closeEvent is the only way out.
class AbortingBox : public QMessageBox {
public:
    using QMessageBox::QMessageBox;
    int closeEvents = 0;
protected:
    void closeEvent(QCloseEvent* e) override { ++closeEvents; e->accept(); }
};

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

void fillConfirm(ExplorerMessageBox& b, bool dark, bool fromBin) {
    b.setProfile(Spec::Profile::Confirm);
    b.setAppearance(dark ? Spec::Appearance::Dark : Spec::Appearance::Light);
    b.setTitle(QStringLiteral("Excluir Arquivo"));
    b.setSeverity(fromBin ? Sev::Warning : Sev::Question);
    b.setText(fromBin ? QStringLiteral("Tem certeza de que deseja excluir este arquivo permanentemente?")
                      : QStringLiteral("Tem certeza de que deseja mover este arquivo para a Lixeira?"));
    QPixmap thumb(60, 60);
    thumb.fill(QColor(235, 235, 235));
    QStringList lines = {QStringLiteral("documento.txt"), QStringLiteral("Tipo: Documento de Texto"), QStringLiteral("Tamanho: 1,87 KB"),
                         QStringLiteral("Data de modificação: 25/11/2026 22:46")};
    if(fromBin) lines << QStringLiteral("Local original:") << QStringLiteral("C:\\Users\\Public\\ExplorerFidelityPhase5\\task-owned\\pass2");
    b.setDataLines(lines, thumb);
    b.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    b.setDefaultButton(QMessageBox::Yes);   // measured: Sim is the default of "Excluir Arquivo" (documented in message-boxes.md)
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

// ---- legibility measured on pixels (WCAG contrast ratio) --------------------------------------------------------------------------
double linear(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor& c) { return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue()); }
double contrastOf(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
// The background of a logical rect of a grab (its commonest colour) and the ink on it (the pixel farthest from the background).
struct Ink { QColor bg, fg; double ratio = 0; int distinct = 0; };
Ink inkOf(const QPixmap& pm, QRect logical) {
    const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    const qreal dpr = pm.devicePixelRatio();
    const QRect r = QRect(QPoint(int(std::floor(logical.left() * dpr)), int(std::floor(logical.top() * dpr))),
                          QPoint(int(std::ceil((logical.right() + 1) * dpr)) - 1, int(std::ceil((logical.bottom() + 1) * dpr)) - 1)).intersected(img.rect());
    QHash<QRgb, int> hist;
    for(int y = r.top(); y <= r.bottom(); ++y)
        for(int x = r.left(); x <= r.right(); ++x) ++hist[img.pixel(x, y)];
    Ink ink;
    int best = -1;
    for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) if(it.value() > best) { best = it.value(); ink.bg = QColor::fromRgba(it.key()); }
    ink.fg = ink.bg;
    for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) {
        const double c = contrastOf(QColor::fromRgba(it.key()), ink.bg);
        if(c > ink.ratio) { ink.ratio = c; ink.fg = QColor::fromRgba(it.key()); }
    }
    ink.distinct = int(hist.size());
    return ink;
}
QPalette appPalette(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3), text = dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black);
    const QColor base = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white), button = dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text); p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, base);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, button); p.setColor(QPalette::ButtonText, text); p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Link, dark ? QColor(0x60, 0xcd, 0xff) : QColor(0, 0x67, 0xb8)); p.setColor(QPalette::ToolTipBase, base); p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, dark ? QColor(0xa0, 0xa0, 0xa0) : QColor(0x60, 0x60, 0x60));
    return p;
}
}  // namespace

static double luminanceOf(const QColor& c) {
    const auto lin = [](double v) { v /= 255.0; return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.red()) + 0.7152 * lin(c.green()) + 0.0722 * lin(c.blue());
}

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
        ExplorerMessageBoxFilter::setYesNoEscapeIsNo(false);
        for(QWidget* w : QApplication::topLevelWidgets()) if(w->isVisible() && (qobject_cast<QMessageBox*>(w) || qobject_cast<ExplorerMessageBox*>(w))) w->hide();   // close() is ignored by a box without an escape button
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
        // Sim / Não: Windows' MessageBox has no Esc and a disabled X (M-A, measured); the Explorer's own boxes (Shell) close with Não.
        // (baseSpec() leaves the DEFAULT profile of a Spec, Shell: the Win32 rule has to be asked for.)
        Spec win32 = baseSpec(Sev::Question, QMessageBox::Yes | QMessageBox::No, false);
        win32.profile = Spec::Profile::Win32;
        QCOMPARE(win32.resolvedEscapeId(), -1);
        Spec shell = baseSpec(Sev::Question, QMessageBox::Yes | QMessageBox::No, false);
        shell.profile = Spec::Profile::Shell;
        QCOMPARE(shell.resolvedEscapeId(), int(QMessageBox::No));   // M-B: Esc / X on \"Excluir Arquivo\" (Sim / Nao) = Nao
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
        // Win32 (measured, M-A): the first button whatever the icon, even Yes / No with the error icon.
        for(Sev sev : {Sev::Warning, Sev::Critical}) {
            Spec w = baseSpec(sev, QMessageBox::Yes | QMessageBox::No, false);
            w.profile = Spec::Profile::Win32;
            QCOMPARE(w.resolvedDefaultId(), int(QMessageBox::Yes));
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
    void standardButtonMnemonicsMatchWindows() {   // M-A / M-B: "&Sim" "&Nao" underlined; "OK" and "Cancelar" are not
        for(auto b : {QMessageBox::Ok, QMessageBox::Cancel}) QVERIFY2(!Spec::standard(b).text.contains(QLatin1Char('&')), qPrintable(Spec::standard(b).text));
        for(auto b : {QMessageBox::Yes, QMessageBox::No}) QCOMPARE(Spec::standard(b).text.count(QLatin1Char('&')), 1);
        QMessageBox box(QMessageBox::Question, QStringLiteral("T"), QStringLiteral("?"), QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        QVERIFY(show(&box).isEmpty());
        auto* p = ExplorerMessageBoxFilter::panelOf(&box);
        QVERIFY(p);
        QCOMPARE(p->buttonForId(QMessageBox::Cancel)->text().count(QLatin1Char('&')), 0);
        QCOMPARE(p->buttonForId(QMessageBox::No)->text().count(QLatin1Char('&')), 1);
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
        QCOMPARE(panel->chrome()->closeButtonRect().size(), QSize(32, 30));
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

    void win32FramesMatchTheVmMeasurements() {
        // M-A (frame = client + 2 wide, + 32 high): 1 / 2 / 3 buttons with an icon and a short text: 154 / 202 / 286 x 152; no icon, OK: 119 x 133.
        struct Case { QMessageBox::StandardButtons buttons; Sev sev; int w, h; const char* name; };
        const QList<Case> cases = {
            {QMessageBox::Ok, Sev::Critical, 154, 152, "OK"}, {QMessageBox::Ok | QMessageBox::Cancel, Sev::Warning, 202, 152, "OK/Cancel"},
            {QMessageBox::Yes | QMessageBox::No, Sev::Question, 202, 152, "Yes/No"},
            {QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, Sev::Information, 286, 152, "Yes/No/Cancel"},
            {QMessageBox::Ok, Sev::None, 119, 133, "no icon"}};
        for(const Case& c : cases) {
            ExplorerMessageBox box;
            box.setProfile(Spec::Profile::Win32);
            box.setSeverity(c.sev);
            box.setText(QStringLiteral("Ok."));
            box.setStandardButtons(c.buttons);
            box.ensureBuilt();
            QCOMPARE_NE(box.panel(), nullptr);
            const int h = c.sev == Sev::None ? 31 + 23 + box.panel()->textLabel()->height() + 21 + 42 + 1 : c.h;   // no icon: body = 23 + text + 21 (133 with Segoe's 15 px line)
            QVERIFY2(box.panel()->visibleSize() == QSize(c.w, h), qPrintable(QStringLiteral("%1: %2x%3").arg(QLatin1String(c.name)).arg(box.panel()->visibleSize().width()).arg(box.panel()->visibleSize().height())));
        }
        // Geometry of the 1-button box: icon (22, 54) 32 x 32, OK slot 75 x 23 at (63, 119), strip from y = 109.
        ExplorerMessageBox box;
        box.setProfile(Spec::Profile::Win32);
        box.setSeverity(Sev::Critical);
        box.setText(QStringLiteral("Ok."));
        box.setStandardButtons(QMessageBox::Ok);
        QVERIFY(show(&box).isEmpty());
        const QPoint o = box.panel()->frameRect().topLeft();
        QCOMPARE(box.panel()->iconRect(), QRect(o + QPoint(22, 54), QSize(32, 32)));
        QCOMPARE(box.panel()->buttons()[0]->geometry(), QRect(o + QPoint(63, 119), QSize(75, 23)));
        QCOMPARE(box.panel()->footerRect().top() - o.y(), 109);
        QCOMPARE(box.panel()->textLabel()->x() - o.x(), 63);
        const QPixmap pm = shotOf(&box);
        const ExplorerDialogTheme t = ExplorerDialogTheme::of(false);
        QVERIFY(near(px(pm, o.x() + 63.4, o.y() + 119.4), t.footer));                    // the 1 px of the slot outside the drawn button
        QVERIFY2(lineNear(pm, o.x() + 100, o.y() + 119.5, o.y() + 121.5, t.msgDefaultBorder), "default button border (#0078D4) at y = 120");
        QVERIFY(near(px(pm, o.x() + 100, o.y() + 125), t.msgButtonFill));                // 73 x 21 drawn
    }
    void win32TextWrapsAt320AndTheBoxStopsAt412() {
        ExplorerMessageBox box;
        box.setProfile(Spec::Profile::Win32);
        box.setSeverity(Sev::Critical);
        box.setText(QStringLiteral("Não foi possível concluir a operação porque o arquivo está sendo usado por outro processo. Feche o programa que está usando o arquivo e tente novamente. Se o problema persistir, reinicie o computador ou entre em contato com o administrador do sistema para obter ajuda adicional sobre este assunto."));
        box.setStandardButtons(QMessageBox::Ok);
        box.ensureBuilt();
        auto* p = box.panel();
        const qreal scale = std::max<qreal>(1.0, QFontInfo(QApplication::font()).pixelSize() / 12.0);
        QCOMPARE(p->visibleSize().width(), 63 + qRound(320 * scale) + 29);   // 412 at 100 %
        QVERIFY(p->textLabel()->width() <= qRound(320 * scale));
        QCOMPARE(p->textLabel()->y() - p->frameRect().y(), 31 + 23);            // taller than the icon: the text starts at the icon's top
        // body = 23 + text + 21, strip 42, border 1
        QCOMPARE(p->visibleSize().height(), 31 + 23 + p->textLabel()->height() + 21 + 42 + 1);
    }
    void win32BoxFollowsADarkApp() {   // w19: it was light in a dark app (Windows' own MessageBox is); every dialog of the app follows the scheme now
        const QPalette old = QApplication::palette();
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); dark.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(dark);
        ExplorerMessageBox win32, shell;
        win32.setProfile(Spec::Profile::Win32);
        shell.setProfile(Spec::Profile::Shell);
        for(ExplorerMessageBox* b : {&win32, &shell}) { b->setText(QStringLiteral("x")); b->setStandardButtons(QMessageBox::Ok); b->ensureBuilt(); }
        QVERIFY(win32.panel()->dark());    // w19: follows the application (was: identical in light and dark)
        QVERIFY(shell.panel()->dark());    // Explorer's own boxes follow the theme ("Excluir Arquivo" is dark)
        QApplication::setPalette(old);
    }
    void boxesAreCentredOnTheMonitorNotOnTheirOwner() {
        QWidget owner;
        owner.setGeometry(10, 10, 300, 200);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        ExplorerMessageBox box(Sev::Information, QStringLiteral("T"), QStringLiteral("Ok."), QMessageBox::Ok, &owner);
        box.setProfile(Spec::Profile::Win32);
        QVERIFY(show(&box).isEmpty());
        const QRect screen = owner.screen()->geometry();
        const QRect visible(box.pos() + box.panel()->frameRect().topLeft(), box.panel()->visibleSize());
        QVERIFY2(std::abs(visible.center().x() - screen.center().x()) <= 1 && std::abs(visible.center().y() - screen.center().y()) <= 1,
                 qPrintable(QStringLiteral("box %1,%2 %3x%4 screen centre %5,%6").arg(visible.x()).arg(visible.y()).arg(visible.width()).arg(visible.height()).arg(screen.center().x()).arg(screen.center().y())));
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
        QVERIFY(box.isVisible());   // (Alt+F4, a spontaneous close, is ignored too: msgbox_x11.py presses it in a real window)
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
    void yesNoHasNoEscapeInTheWin32BoxButAShellBoxClosesWithNo() {
        {   // measured (M-A): Sim / Não, Esc and Alt+F4 are ignored and the X is disabled
            ExplorerMessageBox box;
            box.setProfile(Spec::Profile::Win32);
            box.setText(QStringLiteral("Salvar?"));
            box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(!box.panel()->chrome()->closeEnabled());
            key(&box, Qt::Key_Escape);
            QVERIFY(box.isVisible());
            QTimer::singleShot(0, &box, [&] { box.panel()->buttonForId(QMessageBox::Yes)->click(); });
            QCOMPARE(box.exec(), int(QMessageBox::Yes));
        }
        {   // the Explorer's own "Renomear Arquivo" has a working X
            ExplorerMessageBox box;
            box.setProfile(Spec::Profile::Shell);
            box.setText(QStringLiteral("Renomear?"));
            box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(box.panel()->chrome()->closeEnabled());
            QTimer::singleShot(0, &box, [&] { key(&box, Qt::Key_Escape); });
            QCOMPARE(box.exec(), int(QMessageBox::No));
        }
        {   // a real QMessageBox with Yes / No, dressed as the Win32 box: no Esc (stock Qt would close it with No)
            QMessageBox box(QMessageBox::Question, QStringLiteral("T"), QStringLiteral("?"), QMessageBox::Yes | QMessageBox::No);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(!ExplorerMessageBoxFilter::panelOf(&box)->chrome()->closeEnabled());
            key(&box, Qt::Key_Escape);
            QVERIFY(box.isVisible());
            box.close();
        }
    }
    // The app's policy (Application turns it on): an EXISTING Yes / No question without Cancel (libfm's "delete the selected file(s)?",
    // the app's own confirmations) closes with No on Esc / X -- as before the boxes were dressed -- and never answers Yes. The Windows rule
    // (Esc ignored, X disabled) stays the default of the filter and of every other kind of box.
    void escOnAYesNoDeleteQuestionClosesWithNoAndDeletesNothing() {
        ExplorerMessageBoxFilter::setYesNoEscapeIsNo(true);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString victim = dir.filePath(QStringLiteral("a.txt"));
        QFile f(victim);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
        f.close();
        // exactly what libfm's FileOperation::deleteFiles(prompt = true) does: a static warning(), Yes | No, default No
        auto prompt = [&] {
            return QMessageBox::warning(nullptr, QStringLiteral("Confirm"), QStringLiteral("Do you want to delete the selected file(s)?"),
                                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        };
        bool closedByEsc = false;
        QTimer::singleShot(100, qApp, [&] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            QVERIFY(box);
            auto* panel = ExplorerMessageBoxFilter::panelOf(box);
            QVERIFY(panel);
            QVERIFY(panel->chrome()->closeEnabled());   // the X works too
            closedByEsc = true;
            key(box, Qt::Key_Escape);
        });
        const int answer = prompt();
        QVERIFY(closedByEsc);
        QCOMPARE(answer, int(QMessageBox::No));
        if(answer == QMessageBox::Yes) QFile::remove(victim);   // the call site's own logic
        QVERIFY(QFile::exists(victim));
        // the X (close request of the window manager) too
        QTimer::singleShot(100, qApp, [&] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            QVERIFY(box);
            QTest::mouseClick(ExplorerMessageBoxFilter::panelOf(box)->chrome()->closeButton(), Qt::LeftButton);
        });
        QCOMPARE(prompt(), int(QMessageBox::No));
        // a box that declares its own escape button is not touched by the policy; Yes stays reachable by click / Enter on it
        QMessageBox own(QMessageBox::Warning, QStringLiteral("T"), QStringLiteral("?"), QMessageBox::Yes | QMessageBox::No);
        own.setDefaultButton(QMessageBox::Yes);
        own.setEscapeButton(QMessageBox::No);
        QVERIFY(show(&own).isEmpty());
        QCOMPARE(ExplorerMessageBoxFilter::panelOf(&own)->spec().resolvedEscapeId(), int(QMessageBox::No));
        own.hide();
        // named Sim / Nao buttons (YesRole / NoRole), as the Properties window builds them, close with Nao
        QMessageBox named(QMessageBox::Question, QStringLiteral("T"), QStringLiteral("?"), QMessageBox::NoButton);
        auto* yes = named.addButton(QStringLiteral("Sim"), QMessageBox::YesRole);
        auto* no = named.addButton(QStringLiteral("Não"), QMessageBox::NoRole);
        QVERIFY(show(&named).isEmpty());
        QTimer::singleShot(0, &named, [&] { key(&named, Qt::Key_Escape); });
        named.exec();
        QCOMPARE(named.clickedButton(), no);
        QVERIFY(named.clickedButton() != yes);
        // not Yes / No: two plain choices keep the Windows rule even with the policy on
        QMessageBox two;
        two.setText(QStringLiteral("Escolha"));
        two.addButton(QStringLiteral("A"), QMessageBox::AcceptRole);
        two.addButton(QStringLiteral("B"), QMessageBox::AcceptRole);
        QVERIFY(show(&two).isEmpty());
        QVERIFY(!ExplorerMessageBoxFilter::panelOf(&two)->chrome()->closeEnabled());
        key(&two, Qt::Key_Escape);
        QVERIFY(two.isVisible());
        two.hide();
        // and with the policy off (the measured Windows rule) Esc on the same delete question does nothing at all
        ExplorerMessageBoxFilter::setYesNoEscapeIsNo(false);
        QMessageBox off(QMessageBox::Warning, QStringLiteral("T"), QStringLiteral("?"), QMessageBox::Yes | QMessageBox::No);
        off.setDefaultButton(QMessageBox::No);
        QVERIFY(show(&off).isEmpty());
        key(&off, Qt::Key_Escape);
        QVERIFY(off.isVisible());
        off.hide();
        QVERIFY(QFile::exists(victim));
    }
    // The merged chrome keeps BOTH close-only looks: the message boxes' (32 x 30 X, title at x = 10) and the conflict comparison list's (46 x 30 X,
    // title at x = 12, setCloseOnly(true)); the transfer windows' Full caption is the default; one 24 px shadow margin for all of them.
    void dialogChromeKeepsTheTransferListAndTheMessageBoxCaptions() {
        QDialog d;
        auto* chrome = new ExplorerDialogChrome(&d, 500, 300);
        QCOMPARE(chrome->caption(), ExplorerDialogChrome::Caption::Full);
        QCOMPARE(chrome->closeButtonRect().size(), QSize(46, 30));
        QVERIFY(chrome->minimizeButton()->isVisibleTo(&d));
        QVERIFY(!chrome->closeOnly());
        QVERIFY(chrome->margin() == 0 || chrome->margin() == ExplorerDialogChrome::kShadowMargin);   // 24 under a compositor (xcb), 0 elsewhere
        chrome->setCloseOnly(true);   // the list page of the conflict dialog
        QCOMPARE(chrome->caption(), ExplorerDialogChrome::Caption::ListClose);
        QVERIFY(chrome->closeOnly());
        QCOMPARE(chrome->closeButtonRect().size(), QSize(46, 30));
        QVERIFY(!chrome->minimizeButton()->isVisibleTo(&d));
        QCOMPARE(chrome->closeButtonRect().right(), chrome->margin() + 500 - 2);   // ends on the column inside the right border
        chrome->setCaption(ExplorerDialogChrome::Caption::CloseOnly);   // a message box
        QVERIFY(!chrome->closeOnly());
        QCOMPARE(chrome->closeButtonRect().size(), QSize(32, 30));
        chrome->setCloseOnly(false);
        QCOMPARE(chrome->caption(), ExplorerDialogChrome::Caption::Full);
        QCOMPARE(chrome->closeButtonRect().size(), QSize(46, 30));
        QVERIFY(chrome->minimizeButton()->isVisibleTo(&d));
        QCOMPARE(ExplorerDialogChrome::kShadowMargin, PCManFM::ExplorerWindowShape::kDialogShadowMargin);
    }
    void codeCanAlwaysDismissABoxWithoutAnEscapeButton() {   // reject() / close() from code (tests, shutdown) must never hang on the Win32 rule
        {
            ExplorerMessageBox box;
            box.setProfile(Spec::Profile::Win32);
            box.setText(QStringLiteral("Salvar?"));
            box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
            QVERIFY(show(&box).isEmpty());
            box.close();
            QVERIFY(!box.isVisible());
        }
        {
            QMessageBox box(QMessageBox::Question, QStringLiteral("T"), QStringLiteral("?"), QMessageBox::Yes | QMessageBox::No);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(!ExplorerMessageBoxFilter::panelOf(&box)->chrome()->closeEnabled());
            QTimer::singleShot(0, &box, [&] { box.reject(); });
            box.exec();                                  // returns: the test would hang here otherwise
            QVERIFY(!box.isVisible());
        }
    }
    void bareMnemonicLetterFiresTheButton() {   // "tecla N -> Não" (M-A)
        ExplorerMessageBox box;
        box.setText(QStringLiteral("Salvar?"));
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        box.addButton(QStringLiteral("&Talvez"), Role::Normal);
        QVERIFY(show(&box).isEmpty());
        QVERIFY(!QKeySequence::mnemonic(box.panel()->buttonForId(QMessageBox::No)->text()).isEmpty());
        QTimer::singleShot(0, &box, [&] { QTest::keyClick(&box, Qt::Key_N); });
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
    void filterFollowsTheMeasuredDefaultAndKeepsTheSafeOneForTheExplorerProfiles() {
        {   // Windows' MessageBox (the filter's default profile): the first button, Sim, even with the warning icon (M-A) -- what stock Qt does too
            QMessageBox box(QMessageBox::Warning, QStringLiteral("T"), QStringLiteral("Tem certeza?"), QMessageBox::Yes | QMessageBox::No);   // no default declared
            QVERIFY(show(&box).isEmpty());
            auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
            QVERIFY(panel);
            QCOMPARE(panel->defaultButton(), panel->buttonForId(QMessageBox::Yes));
            box.close();
        }
        {   // a DECLARED default is honoured whatever the profile
            QMessageBox box(QMessageBox::Warning, QStringLiteral("T"), QStringLiteral("Tem certeza?"), QMessageBox::Yes | QMessageBox::No);
            box.setDefaultButton(QMessageBox::No);
            QVERIFY(show(&box).isEmpty());
            QCOMPARE(ExplorerMessageBoxFilter::panelOf(&box)->defaultButton(), ExplorerMessageBoxFilter::panelOf(&box)->buttonForId(QMessageBox::No));
            box.close();
        }
        ExplorerMessageBoxFilter::setProfile(Spec::Profile::Shell);
        {   // the Explorer's own profiles: an undeclared default is never the Yes of a warning
            QMessageBox box(QMessageBox::Warning, QStringLiteral("T"), QStringLiteral("Tem certeza?"), QMessageBox::Yes | QMessageBox::No);
            QVERIFY(show(&box).isEmpty());
            QCOMPARE(ExplorerMessageBoxFilter::panelOf(&box)->defaultButton(), ExplorerMessageBoxFilter::panelOf(&box)->buttonForId(QMessageBox::No));
            box.close();
        }
        ExplorerMessageBoxFilter::setProfile(ExplorerMessageBoxFilter::kDefaultProfile);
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
    void filterFollowsThePaletteForEveryProfile() {
        QCOMPARE(ExplorerMessageBoxFilter::profile(), Spec::Profile::Win32);   // the default of the filter (kDefaultProfile)
        const QPalette old = QApplication::palette();
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); dark.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(dark);
        {   // Win32 profile: dark in a dark app too (w19; it was white, like Windows' MessageBox)
            QMessageBox box(QMessageBox::Information, QStringLiteral("T"), QStringLiteral("escuro no escuro"), QMessageBox::Ok);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(ExplorerMessageBoxFilter::panelOf(&box)->dark());
            const QPixmap pm = shotOf(&box);
            const QRect fr = ExplorerMessageBoxFilter::panelOf(&box)->frameRect();
            QVERIFY(luminanceOf(px(pm, fr.right() - 6, fr.y() + 60)) < 0.12);
        }
        ExplorerMessageBoxFilter::setProfile(Spec::Profile::Shell);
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
        }
        ExplorerMessageBoxFilter::setProfile(ExplorerMessageBoxFilter::kDefaultProfile);
        QApplication::setPalette(old);
    }


    // ---- legibility: text and controls against the box's REAL background, in a light and a dark application (pixels of a grab) ------------
    // The dressed box paints its own body (white in Win32, the theme's in Shell / Confirm); every label and button must be readable on THAT,
    // whatever the application's palette says: text >= 4.5:1, controls (the close X, the button text, the boundary of a dark button) >= 3:1.
    void dressedBoxesAreLegibleInEveryProfileAndAppTheme() {
        struct Case { QString name; QMessageBox::Icon icon; QMessageBox::StandardButtons buttons; QString text, info; bool custom; };
        const QList<Case> cases = {
            {QStringLiteral("question-simnao"), QMessageBox::Question, QMessageBox::Yes | QMessageBox::No, QStringLiteral("Deseja excluir o arquivo selecionado?"), QString(), false},
            {QStringLiteral("warning-info"), QMessageBox::Warning, QMessageBox::Ok | QMessageBox::Cancel, QStringLiteral("Não foi possível abrir a pasta."), QStringLiteral("Verifique as permissões e tente de novo."), false},
            {QStringLiteral("critical"), QMessageBox::Critical, QMessageBox::Ok, QStringLiteral("Erro ao copiar: sem permissão."), QString(), false},
            {QStringLiteral("information-custom"), QMessageBox::Information, QMessageBox::NoButton, QStringLiteral("O que exportar?"), QStringLiteral("As entradas padrão não são alteradas."), true},
        };
        const QPalette old = QApplication::palette();
        QStringList problems;
        int measured = 0;
        for(bool darkApp : {true, false})
            for(auto profile : {Spec::Profile::Win32, Spec::Profile::Confirm, Spec::Profile::Shell}) {
                QApplication::setPalette(appPalette(darkApp));
                const QString appName = darkApp ? QStringLiteral("dark") : QStringLiteral("light");
                ExplorerMessageBoxFilter::setProfile(profile);
                for(const Case& c : cases) {
                    // The owner carries the main window's real stylesheet (`QWidget { color: ... }`), which cascades into every child window: in the
                    // app a QMessageBox is the child of the main window, and that rule used to override the labels' own palette.
                    QWidget owner;
                    owner.setStyleSheet(PCManFM::explorerStyleSheet(darkApp));
                    QMessageBox box(c.icon, QStringLiteral("Confirmar"), c.text, c.buttons, &owner);
                    if(!c.info.isEmpty()) box.setInformativeText(c.info);
                    if(c.custom) {
                        box.addButton(QStringLiteral("Tudo (padrão + personalizadas)"), QMessageBox::AcceptRole);
                        box.addButton(QStringLiteral("Só entradas personalizadas"), QMessageBox::ActionRole);
                        box.addButton(QMessageBox::Cancel);
                    }
                    if(!show(&box).isEmpty()) { problems << c.name + QStringLiteral(": not exposed"); continue; }
                    auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
                    if(!panel) { problems << c.name + QStringLiteral(": not dressed: ") + ExplorerMessageBoxFilter::notDressedReason(&box); continue; }
                    const QPixmap pm = shotOf(&box);
                    const QString tag = QStringLiteral("%1 app=%2 profile=%3").arg(c.name, appName).arg(int(profile));
                    save(pm, QStringLiteral("legible-%1-app%2-p%3").arg(c.name, appName).arg(int(profile)));
                    auto text = [&](const QString& what, const QRect& r, double min) {
                        const Ink i = inkOf(pm, r);
                        ++measured;
                        if(i.ratio < min) problems << QStringLiteral("%1 %2: %3 on %4 = %5:1 < %6").arg(tag, what, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2).arg(min);
                    };
                    text(QStringLiteral("text"), panel->textLabel()->geometry(), 4.5);
                    if(panel->informativeLabel()->isVisibleTo(panel)) text(QStringLiteral("informative text"), panel->informativeLabel()->geometry(), 4.5);
                    const QRect fr = panel->frameRect();
                    text(QStringLiteral("title"), QRect(fr.x() + 8, fr.y() + 6, 80, 18), 4.5);
                    if(panel->chrome()->closeEnabled())   // a disabled X (a Win32 Sim / Não box: M-A) is dimmed on purpose, like any disabled control
                        text(QStringLiteral("close X"), panel->chrome()->closeButton()->geometry().adjusted(12, 8, -12, -8), 3.0);
                    const QColor strip = inkOf(pm, panel->footerRect().adjusted(2, 4, -2, -2)).bg;
                    for(QAbstractButton* b : panel->buttons()) {
                        if(!b->isEnabled()) continue;
                        text(QStringLiteral("button \"%1\"").arg(b->text()), b->geometry().adjusted(5, 5, -5, -5), 4.5);
                        if(panel->dark()) {   // a dark push button must stand out of its strip (its border row at the top, 3:1)
                            const QRect top(b->x() + 8, b->y(), b->width() - 16, 3);
                            const double edge = std::max(contrastOf(inkOf(pm, top).fg, strip), contrastOf(inkOf(pm, top).bg, strip));
                            ++measured;
                            if(edge < 3.0) problems << QStringLiteral("%1 button \"%2\" boundary %3:1 < 3 against the strip %4").arg(tag, b->text(), QString::number(edge, 'f', 2), strip.name());
                        }
                    }
                }
            }
        QApplication::setPalette(old);
        ExplorerMessageBoxFilter::setProfile(ExplorerMessageBoxFilter::kDefaultProfile);
        QVERIFY(measured > 100);
        QVERIFY2(problems.isEmpty(), qPrintable(QStringLiteral("%1 measurements, %2 illegible:\n").arg(measured).arg(problems.size()) + problems.join(QLatin1Char('\n'))));
    }


    // Links and the boxes the filter leaves to Qt (custom check box, detailed text): the same rule on the same pixels.
    void linksAndNativeBoxesAreLegibleInEveryAppTheme() {
        const QPalette old = QApplication::palette();
        QStringList problems;
        int measured = 0;
        for(bool darkApp : {true, false})
            for(auto profile : {Spec::Profile::Win32, Spec::Profile::Confirm, Spec::Profile::Shell}) {
                QApplication::setPalette(appPalette(darkApp));
                ExplorerMessageBoxFilter::setProfile(profile);
                const QString tag = QStringLiteral("app=%1 profile=%2").arg(darkApp ? QStringLiteral("dark") : QStringLiteral("light")).arg(int(profile));
                QWidget owner;
                owner.setStyleSheet(PCManFM::explorerStyleSheet(darkApp));
                auto check = [&](const QPixmap& pm, const QString& what, const QRect& r, double min) {
                    const Ink i = inkOf(pm, r);
                    ++measured;
                    if(i.ratio < min) problems << QStringLiteral("%1 %2: %3 on %4 = %5:1 < %6").arg(tag, what, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2).arg(min);
                };
                {   // a link (rich text): its colour is the theme's link colour, on the box's body
                    QMessageBox box(QMessageBox::Information, QStringLiteral("Ajuda"), QStringLiteral("<a href=\"https://example.org\">Abrir a ajuda online</a>"), QMessageBox::Ok, &owner);
                    box.setTextFormat(Qt::RichText);
                    QVERIFY(show(&box).isEmpty());
                    auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
                    if(!panel) { problems << tag + QStringLiteral(" link box not dressed: ") + ExplorerMessageBoxFilter::notDressedReason(&box); }
                    else {
                        const QPixmap pm = shotOf(&box);
                        save(pm, QStringLiteral("legible-link-app%1-p%2").arg(darkApp ? QStringLiteral("dark") : QStringLiteral("light")).arg(int(profile)));
                        check(pm, QStringLiteral("link"), panel->textLabel()->geometry(), 4.5);
                    }
                }
                {   // a custom check box + detailed text: native, drawn by Qt from the application's palette
                    QMessageBox box(QMessageBox::Warning, QStringLiteral("Confirmar"), QStringLiteral("Deseja continuar com a operação?"), QMessageBox::Yes | QMessageBox::No, &owner);
                    auto* check1 = new QCheckBox(QStringLiteral("Não perguntar novamente"));
                    box.setCheckBox(check1);
                    box.setInformativeText(QStringLiteral("Nada será alterado até a confirmação."));
                    box.setDetailedText(QStringLiteral("Linha 1 do texto detalhado\nLinha 2 do texto detalhado\nLinha 3 do texto detalhado"));
                    QVERIFY(show(&box).isEmpty());
                    QVERIFY(!ExplorerMessageBoxFilter::panelOf(&box));
                    for(QAbstractButton* b : box.buttons()) if(box.buttonRole(b) == QMessageBox::ActionRole) b->click();   // "Show Details..."
                    QCoreApplication::processEvents();
                    const QPixmap pm = shotOf(&box);
                    save(pm, QStringLiteral("legible-native-app%1-p%2").arg(darkApp ? QStringLiteral("dark") : QStringLiteral("light")).arg(int(profile)));
                    auto region = [&](QWidget* w, const QMargins& m = QMargins()) { return QRect(w->mapTo(&box, QPoint(0, 0)), w->size()).marginsAdded(m); };
                    if(auto* l = box.findChild<QLabel*>(QStringLiteral("qt_msgbox_label"))) check(pm, QStringLiteral("native text"), region(l), 4.5);
                    if(auto* l = box.findChild<QLabel*>(QStringLiteral("qt_msgbox_informativelabel"))) check(pm, QStringLiteral("native informative text"), region(l), 4.5);
                    check(pm, QStringLiteral("native check box label"), region(check1, QMargins(-20, 0, 0, 0)), 4.5);
                    if(auto* t = box.findChild<QTextEdit*>()) check(pm, QStringLiteral("native detailed text"), region(t->viewport(), QMargins(0, 0, -20, 0)), 4.5);
                    else problems << tag + QStringLiteral(" no detailed text edit");
                    for(QAbstractButton* b : box.buttons()) {
                        if(!b->isVisible() || !b->isEnabled()) continue;
                        check(pm, QStringLiteral("native button \"%1\"").arg(b->text()), region(b, QMargins(-6, -5, -6, -5)), 4.5);
                    }
                }
            }
        QApplication::setPalette(old);
        ExplorerMessageBoxFilter::setProfile(ExplorerMessageBoxFilter::kDefaultProfile);
        QVERIFY(measured > 30);
        QVERIFY2(problems.isEmpty(), qPrintable(QStringLiteral("%1 measurements, %2 illegible:\n").arg(measured).arg(problems.size()) + problems.join(QLatin1Char('\n'))));
    }


    // F-02: a QMessageBox subclass keeps the X / Alt+F4 / Esc it handles itself (the GVfs mount question aborts the operation on close).
    void subclassOfQMessageBoxKeepsItsXAndAltF4() {
        for(const bool altF4 : {false, true}) {
            AbortingBox box;
            box.setText(QStringLiteral("Montar o volume?"));
            box.addButton(QStringLiteral("Anônimo"), QMessageBox::AcceptRole);
            box.addButton(QStringLiteral("Usuário registrado"), QMessageBox::AcceptRole);
            QVERIFY(show(&box).isEmpty());
            auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
            QVERIFY2(panel, "a subclass is still dressed");
            QVERIFY2(panel->chrome()->closeEnabled(), "the X of a subclass stays enabled");
            if(altF4) {   // the window manager's request is spontaneous
                QVERIFY(box.windowHandle());
                box.windowHandle()->close();   // QWindow::close() -> the platform's close request -> a SPONTANEOUS QCloseEvent, like Alt+F4
            } else {
                QTest::mouseClick(panel->chrome()->closeButton(), Qt::LeftButton);
            }
            QCOMPARE(box.closeEvents, 1);
            QVERIFY2(!box.isVisible(), altF4 ? "Alt+F4 closes the subclass" : "the X closes the subclass");
        }
        {   // the exact QMessageBox with the same buttons keeps the Win32 rule: nothing closes it
            QMessageBox box;
            box.setText(QStringLiteral("Escolha"));
            box.addButton(QStringLiteral("A"), QMessageBox::AcceptRole);
            box.addButton(QStringLiteral("B"), QMessageBox::AcceptRole);
            QVERIFY(show(&box).isEmpty());
            QVERIFY(!ExplorerMessageBoxFilter::panelOf(&box)->chrome()->closeEnabled());
            QVERIFY(box.windowHandle());
            box.windowHandle()->close();
            QVERIFY(box.isVisible());
        }
    }


    // F-03: the declared default (No) survives a second exec() of the same box: Enter must still answer No, never Yes.
    void declaredDefaultSurvivesAShowingTheSameBoxTwice() {
        QMessageBox box(QMessageBox::Warning, QStringLiteral("Excluir"), QStringLiteral("Excluir o arquivo?"), QMessageBox::Yes | QMessageBox::No);
        box.setDefaultButton(QMessageBox::No);
        for(int round = 1; round <= 3; ++round) {
            QTimer::singleShot(80, &box, [&] { QVERIFY(ExplorerMessageBoxFilter::panelOf(&box)); key(&box, Qt::Key_Return); });
            QCOMPARE(box.exec(), int(QMessageBox::No));
            QVERIFY2(ExplorerMessageBoxFilter::panelOf(&box)->defaultButton() == ExplorerMessageBoxFilter::panelOf(&box)->buttonForId(QMessageBox::No), qPrintable(QStringLiteral("round %1").arg(round)));
        }
    }


    // F-01: a text that does not fit the screen (a 255-character name without spaces, the output of a custom action: thousands of lines) must
    // not make the box bigger than the screen: it is capped at ~90 % of the available area, a long word breaks, a long text scrolls, and every
    // button stays on the screen and clickable.
    void boxesLargerThanTheScreenAreCappedWrappedAndScrollable() {
        const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
        QString longName;   // 255 wide characters, no space: wider than the screen at every font scale of the matrix
        for(int i = 0; i < 255; ++i) longName += QLatin1Char(i % 2 ? 'M' : 'W');
        QStringList lines;
        for(int i = 1; i <= 10000; ++i) lines << QStringLiteral("linha %1 da saída da ação personalizada").arg(i);
        const QString huge = lines.join(QLatin1Char('\n'));
        const QString big = QStringList(lines.mid(0, 2000)).join(QLatin1Char('\n'));   // (still 30 000 px tall: 28 screens; 10 000 lines in every cell would cost a minute)
        struct Case { QString name, text, info; QMessageBox::StandardButtons buttons; bool scrolls; };
        const QList<Case> cases = {
            {QStringLiteral("name255"), QStringLiteral("Não foi possível renomear \"%1\".").arg(longName), QString(), QMessageBox::Ok, false},
            {QStringLiteral("name255-only"), longName, QStringLiteral("Tente outro nome."), QMessageBox::Ok | QMessageBox::Cancel, false},
            {QStringLiteral("lines10000"), huge, QString(), QMessageBox::Ok, true},
            {QStringLiteral("info2000"), QStringLiteral("A ação terminou:"), big, QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, true},
        };
        QStringList problems;
        for(auto profile : {Spec::Profile::Win32, Spec::Profile::Confirm, Spec::Profile::Shell}) {
            ExplorerMessageBoxFilter::setProfile(profile);
            for(const Case& c : cases) {
                const QString tag = QStringLiteral("%1 profile=%2").arg(c.name).arg(int(profile));
                QMessageBox box(QMessageBox::Information, QStringLiteral("Ação"), c.text, c.buttons);
                if(!c.info.isEmpty()) box.setInformativeText(c.info);
                if(!show(&box).isEmpty()) { problems << tag + QStringLiteral(" not exposed"); continue; }
                auto* panel = ExplorerMessageBoxFilter::panelOf(&box);
                if(!panel) { problems << tag + QStringLiteral(" not dressed: ") + ExplorerMessageBoxFilter::notDressedReason(&box); box.close(); continue; }
                // the WINDOW is as big as the panel needs: Qt's own sizing of a QMessageBox (hard limit 1000 px wide) must not crop the frame
                if(box.size() != panel->outerSize()) problems << QStringLiteral("%1: the window is %2x%3 but the panel needs %4x%5 (cropped)").arg(tag).arg(box.width()).arg(box.height()).arg(panel->outerSize().width()).arg(panel->outerSize().height());
                const QRect frame = QRect(box.mapToGlobal(panel->frameRect().topLeft()), panel->frameRect().size());
                if(!avail.contains(frame)) problems << QStringLiteral("%1: frame %2x%3 at %4,%5 outside the %6x%7 screen").arg(tag).arg(frame.width()).arg(frame.height()).arg(frame.x()).arg(frame.y()).arg(avail.width()).arg(avail.height());
                if(frame.width() > avail.width() * 0.91 || frame.height() > avail.height() * 0.91) problems << QStringLiteral("%1: frame %2x%3 over ~90 % of the screen").arg(tag).arg(frame.width()).arg(frame.height());
                for(QAbstractButton* b : panel->buttons()) {
                    const QRect r(b->mapToGlobal(QPoint(0, 0)), b->size());
                    if(!avail.contains(r) || !QRect(frame).contains(r)) problems << QStringLiteral("%1: button \"%2\" at %3,%4 not inside the screen / frame").arg(tag, b->text()).arg(r.x()).arg(r.y());
                }
                const QRect closeR(panel->chrome()->closeButton()->mapToGlobal(QPoint(0, 0)), panel->chrome()->closeButton()->size());
                if(!avail.contains(closeR)) problems << tag + QStringLiteral(": the title bar's X is off the screen");
                QLabel* l = panel->textLabel();
                for(QLabel* label : {panel->textLabel(), panel->informativeLabel()}) {
                    if(!label->isVisibleTo(panel) || label->text().isEmpty()) continue;
                    const QRect lr(label->mapTo(panel, QPoint(0, 0)), label->size());
                    if(lr.right() > panel->frameRect().right() && !c.scrolls) problems << tag + QStringLiteral(": a text label sticks out of the frame (word not broken)");
                }
                if(c.scrolls) {
                    auto* area = panel->findChild<QScrollArea*>();
                    if(!area || !area->isVisibleTo(panel)) problems << tag + QStringLiteral(": the long text does not scroll");
                    else {
                        QScrollBar* sb = area->verticalScrollBar();
                        if(sb->maximum() <= 0) problems << tag + QStringLiteral(": nothing to scroll");
                        sb->setValue(sb->maximum());
                        QLabel* last = c.info.isEmpty() ? l : panel->informativeLabel();
                        const int bottom = last->mapTo(area->viewport(), QPoint(0, last->height())).y();
                        if(bottom > area->viewport()->height() + 1) problems << QStringLiteral("%1: the last line is not reachable (bottom %2 > view %3)").arg(tag).arg(bottom).arg(area->viewport()->height());
                    }
                }
                save(shotOf(&box), QStringLiteral("oversize-%1-p%2").arg(c.name).arg(int(profile)));
                // reachable: a click on the first button answers
                QAbstractButton* target = panel->defaultButton();
                QTimer::singleShot(0, &box, [&] { QTest::mouseClick(target, Qt::LeftButton); });
                const int rc = box.exec();
                if(rc != panel->idOf(target)) problems << QStringLiteral("%1: clicking the default button gave %2").arg(tag).arg(rc);
            }
        }
        ExplorerMessageBoxFilter::setProfile(ExplorerMessageBoxFilter::kDefaultProfile);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }


    // F-04: a link of a rich text still opens and the text can be selected. F-05: a widget added to the layout by hand makes the box stay native
    // (it would vanish under the panel); the panel is a snapshot taken at Show, which message-boxes.md documents.
    void linksOpenAndHandMadeLayoutsStayNative() {
        {
            QMessageBox box(QMessageBox::Information, QStringLiteral("Ajuda"), QStringLiteral("Veja <a href=\"https://example.org/ajuda\">a ajuda</a>."), QMessageBox::Ok);
            box.setTextFormat(Qt::RichText);
            QVERIFY(show(&box).isEmpty());
            QLabel* l = ExplorerMessageBoxFilter::panelOf(&box)->textLabel();
            QVERIFY(l->openExternalLinks());
            QVERIFY(l->textInteractionFlags().testFlag(Qt::LinksAccessibleByMouse));
            QVERIFY(l->textInteractionFlags().testFlag(Qt::TextSelectableByMouse));
            QVERIFY(l->text().contains(QStringLiteral("href=\"https://example.org/ajuda\"")));
        }
        {
            QMessageBox box(QMessageBox::Question, QStringLiteral("Nome"), QStringLiteral("Digite o nome:"), QMessageBox::Ok | QMessageBox::Cancel);
            auto* field = new QLineEdit(&box);
            static_cast<QGridLayout*>(box.layout())->addWidget(field, 3, 0, 1, -1);
            QVERIFY(show(&box).isEmpty());
            QVERIFY2(!ExplorerMessageBoxFilter::panelOf(&box), "a box with a hand-made field stays native");
            QVERIFY(ExplorerMessageBoxFilter::notDressedReason(&box).contains(QStringLiteral("custom widget")));
            QVERIFY(field->isVisible());
        }
    }

    // ---- shadow margin and the opaque fallback -----------------------------------------------------------------------------------
    void shadowMarginIsTransparentAndShapeIsKept() {
        qputenv("EXPLORER_MSGBOX_SHADOW", "1");
        ExplorerMessageBox box;
        box.setText(QStringLiteral("Sombra."));
        box.setStandardButtons(QMessageBox::Ok);
        QVERIFY(show(&box).isEmpty());
        const int mg = ExplorerDialogChrome::kShadowMargin;
        QCOMPARE(mg, PCManFM::ExplorerWindowShape::kShadowMargin);   // one shadow for the window and its dialogs (M-A: same DWM shadow)
        QCOMPARE(box.panel()->chrome()->margin(), mg);
        QCOMPARE(box.size(), box.panel()->visibleSize() + QSize(2 * mg, 2 * mg));
        QCOMPARE(box.panel()->frameRect().topLeft(), QPoint(mg, mg));
        const QPixmap pm = shotOf(&box);
        QVERIFY(px(pm, 1, box.height() / 2).alpha() < 40);                        // outside the frame: shadow only (faint)
        QVERIFY(px(pm, mg + 40, mg + 12).alpha() == 255);                         // inside the frame
        qputenv("EXPLORER_MSGBOX_SHADOW", "0");
    }

    void win32BoxInADarkAppIsDarkAndInALightAppIsLight() {   // w19 (was M-A: identical in both: Windows' MessageBox)
        const QList<QMessageBox::StandardButtons> sets = {QMessageBox::Ok, QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Yes | QMessageBox::No,
                                                          QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel};
        const QPalette old = QApplication::palette();
        auto grab = [&](bool darkApp, Sev sev, QMessageBox::StandardButtons b) {
            QPalette pal;
            pal.setColor(QPalette::Window, darkApp ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
            pal.setColor(QPalette::WindowText, darkApp ? QColor(0xf0, 0xf0, 0xf0) : QColor(Qt::black));
            QApplication::setPalette(pal);
            ExplorerMessageBox box;
            box.setProfile(Spec::Profile::Win32);
            box.setSeverity(sev);
            box.setTitle(QStringLiteral("Título"));
            box.setText(QStringLiteral("Texto curto."));
            box.setStandardButtons(b);
            show(&box);
            return shotOf(&box).toImage();
        };
        const QStringList setNames = {QStringLiteral("ok"), QStringLiteral("okcancel"), QStringLiteral("yesno"), QStringLiteral("yesnocancel")};
        const QList<QPair<Sev, QString>> sevs = {{Sev::Information, QStringLiteral("info")}, {Sev::Warning, QStringLiteral("warning")},
                                                 {Sev::Critical, QStringLiteral("error")}, {Sev::Question, QStringLiteral("question")}};
        for(const auto& sv : sevs)
            for(int i = 0; i < sets.size(); ++i) {
                const QImage light = grab(false, sv.first, sets[i]), dark = grab(true, sv.first, sets[i]);
                QVERIFY2(light != dark, "Win32 box does not follow the application scheme");
                QVERIFY2(luminanceOf(QColor::fromRgb(dark.pixel(dark.width() - 14, dark.height() / 2))) < 0.12 && luminanceOf(QColor::fromRgb(light.pixel(light.width() - 14, light.height() / 2))) > 0.5, "Win32 box body is not dark / light");
                save(QPixmap::fromImage(dark), QStringLiteral("darkapp-%1-%2-win32").arg(sv.second, setNames[i]));
            }
        QApplication::setPalette(old);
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

    void taskDialogInstructionLooksLikeRenomearArquivo() {
        ExplorerMessageBox box;
        box.setProfile(Spec::Profile::Shell);
        box.setAppearance(Spec::Appearance::Light);
        box.setTitle(QStringLiteral("Renomear Arquivo"));
        box.setSeverity(Sev::None);
        box.setText(QStringLiteral("Deseja renomear \"doc.txt\" como \"existe (2).txt\"?"));
        box.setInformativeText(QStringLiteral("Já há um arquivo com o mesmo nome neste local."));
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        box.setDefaultButton(QMessageBox::Yes);
        auto spec = box.spec();
        QVERIFY(!spec.instruction);
        box.setInstruction(true);
        QVERIFY(show(&box).isEmpty());
        auto* p = box.panel();
        const QPoint o = p->frameRect().topLeft();
        QCOMPARE(p->textLabel()->x() - o.x(), 11);                  // no icon: text at x = 11 (measured)
        QCOMPARE(p->textLabel()->y() - o.y(), 31 + 10);             // the instruction line 10 px under the strip
        QVERIFY(QFontInfo(p->textLabel()->font()).pixelSize() > QFontInfo(p->informativeLabel()->font()).pixelSize());   // 12 pt over 9 pt
        QVERIFY(!p->iconRect().isValid() || p->iconRect().isNull());
        QCOMPARE(p->visibleSize().width() - (p->textLabel()->x() - o.x() + p->textLabel()->width()), 15);   // 15 px of air to the right
        const QPixmap pm = shotOf(&box);
        save(pm, QStringLiteral("renomear-arquivo-light"));
        // The instruction is painted in #003399: some pixel of its label is close to it.
        bool blue = false;
        const QRect r = p->textLabel()->geometry();
        for(int y = r.top(); y < r.bottom() && !blue; ++y) for(int x = r.left(); x < r.right() && !blue; ++x) blue = near(px(pm, x, y), QColor(0, 51, 153), 18);
        QVERIFY(blue);
        // ... and the secondary text is black.
        bool black = false;
        const QRect r2 = p->informativeLabel()->geometry();
        for(int y = r2.top(); y < r2.bottom() && !black; ++y) for(int x = r2.left(); x < r2.right() && !black; ++x) black = near(px(pm, x, y), QColor(0, 0, 0), 30);
        QVERIFY(black);
    }
    void captureShellReferences() {
        for(bool dark : {false, true}) {
            {   // "Renomear": warning, two paragraphs, Sim / Não
                ExplorerMessageBox b;
                b.setProfile(Spec::Profile::Shell);
                b.setAppearance(dark ? Spec::Appearance::Dark : Spec::Appearance::Light);
                b.setTitle(QStringLiteral("Renomear"));
                b.setSeverity(Sev::Warning);
                b.setText(QStringLiteral("Se a extensão de um nome de arquivo for alterada, o arquivo poderá se tornar inutilizável."));
                b.setInformativeText(QStringLiteral("Tem certeza de que deseja alterá-la?"));
                b.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
                b.setDefaultButton(QMessageBox::Yes);
                QVERIFY(show(&b).isEmpty());
                save(shotOf(&b), dark ? QStringLiteral("renomear-dark") : QStringLiteral("renomear-light"));
            }
            {   // "Excluir Arquivo" (Profile::Confirm, M-B), the permanent-deletion variant of a Recycle Bin item: 482 x 212
                ExplorerMessageBox b;
                fillConfirm(b, dark, true);
                QVERIFY(show(&b).isEmpty());
                save(shotOf(&b), dark ? QStringLiteral("excluir-dark") : QStringLiteral("excluir-light"));
            }
            {   // 1 file, moved to the Recycle Bin: 482 x 182
                ExplorerMessageBox b;
                fillConfirm(b, dark, false);
                QVERIFY(show(&b).isEmpty());
                save(shotOf(&b), dark ? QStringLiteral("excluir1-dark") : QStringLiteral("excluir1-light"));
            }
            {   // several items: no data block, 482 x 111
                ExplorerMessageBox b;
                b.setProfile(Spec::Profile::Confirm);
                b.setAppearance(dark ? Spec::Appearance::Dark : Spec::Appearance::Light);
                b.setTitle(QStringLiteral("Excluir Vários Arquivos"));
                b.setSeverity(Sev::Warning);
                b.setText(QStringLiteral("Tem certeza de que deseja excluir permanentemente estes 3 itens?"));
                b.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
                b.setDefaultButton(QMessageBox::Yes);
                QVERIFY(show(&b).isEmpty());
                save(shotOf(&b), dark ? QStringLiteral("excluir3-dark") : QStringLiteral("excluir3-light"));
            }
        }
    }
    void confirmProfileMatchesTheMeasuredDeleteBoxes() {   // M-B: frame px, geometry identical in light and dark
        for(bool dark : {false, true}) {
            struct Case { bool fromBin; int h; };
            for(const Case c : {Case{false, 182}, Case{true, 212}}) {
                ExplorerMessageBox b;
                fillConfirm(b, dark, c.fromBin);
                QVERIFY(show(&b).isEmpty());
                auto* p = b.panel();
                const QPoint o = p->frameRect().topLeft();
                QCOMPARE(p->visibleSize(), QSize(482, c.h));
                QCOMPARE(p->iconRect(), QRect(o + QPoint(12, 42), QSize(37, 39)));
                QCOMPARE(p->textLabel()->geometry().center().y() - o.y(), 42 + 7);   // the 15 px line at y = 42 (the label may be taller than 15)
                QCOMPARE(p->textLabel()->x() - o.x(), 61);
                QCOMPARE(p->dataLabels()[0]->x() - o.x(), 132);
                QCOMPARE(p->dataLabels()[0]->geometry().center().y() - o.y(), 68 + 7);   // lines of 15 px from y = 68
                QCOMPARE(p->dataLabels()[1]->geometry().center().y() - o.y(), 83 + 7);
                QCOMPARE(p->dataRect().united(QRect()).top() - o.y(), 68);
                QCOMPARE(p->buttons().size(), 2);
                QCOMPARE(p->buttons()[0]->geometry(), QRect(o + QPoint(276, c.h - 39), QSize(89, 26)));
                QCOMPARE(p->buttons()[1]->geometry(), QRect(o + QPoint(377, c.h - 39), QSize(89, 26)));
                QCOMPARE(p->defaultButton(), p->buttonForId(QMessageBox::Yes));
                const QPixmap pm = shotOf(&b);
                const ExplorerDialogTheme t = ExplorerDialogTheme::of(dark);
                const QColor body = dark ? QColor(0x2c, 0x2c, 0x2c) : QColor(0xf0, 0xf0, 0xf0);
                QVERIFY(near(px(pm, o.x() + 8.5, o.y() + 100.5), body));          // body: #F0F0F0 / #2C2C2C
                QVERIFY(near(px(pm, o.x() + 240.5, o.y() + c.h - 5.5), body));    // and the button area is the same colour (no strip)
                QVERIFY(near(px(pm, o.x() + 400, o.y() + c.h - 39 + 12), t.msgButtonFill));   // the "Nao" slot: #FDFDFD / #333333
                // the "Nao" border is the plain one, "Sim" (default) draws #0078D4 / #FFFFFF
                QVERIFY2(lineNear(pm, o.x() + 320, o.y() + c.h - 39 + 0.5, o.y() + c.h - 39 + 2.5, t.msgDefaultBorder), "Sim: default border on its slot's 2nd row");
            }
        }
        {   // several items: 482 x 111, buttons at y = 72
            ExplorerMessageBox b;
            b.setProfile(Spec::Profile::Confirm);
            b.setSeverity(Sev::Warning);
            b.setText(QStringLiteral("Tem certeza de que deseja excluir permanentemente estes 3 itens?"));
            b.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
            QVERIFY(show(&b).isEmpty());
            QCOMPARE(b.panel()->visibleSize(), QSize(482, 111));
            QCOMPARE(b.panel()->buttons()[0]->y() - b.panel()->frameRect().y(), 72);
        }
        {   // Esc and the X are "Nao" (M-B), unlike the Win32 box
            ExplorerMessageBox b;
            fillConfirm(b, false, false);
            QVERIFY(show(&b).isEmpty());
            QVERIFY(b.panel()->chrome()->closeEnabled());
            QTimer::singleShot(0, &b, [&] { key(&b, Qt::Key_Escape); });
            QCOMPARE(b.exec(), int(QMessageBox::No));
        }
    }
    void confirmBoxIsCentredOverItsOwner() {
        QWidget owner;
        owner.setGeometry(150, 120, 700, 500);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        ExplorerMessageBox b(&owner);
        fillConfirm(b, false, false);
        QVERIFY(show(&b).isEmpty());
        const QRect visible(b.pos() + b.panel()->frameRect().topLeft(), b.panel()->visibleSize());
        QVERIFY2(std::abs(visible.center().x() - owner.frameGeometry().center().x()) <= 1 && std::abs(visible.center().y() - owner.frameGeometry().center().y()) <= 1,
                 qPrintable(QStringLiteral("box centre %1,%2 owner centre %3,%4").arg(visible.center().x()).arg(visible.center().y()).arg(owner.frameGeometry().center().x()).arg(owner.frameGeometry().center().y())));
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
                    for(auto profile : {Spec::Profile::Shell, Spec::Profile::Win32, Spec::Profile::Confirm}) {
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
