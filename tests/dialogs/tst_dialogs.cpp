// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Batch L8 / L9 (docs/fidelity/dialogs-l8.md): the frame of the Properties sub-dialogs ("Permissões para ...", "Abrir com > Alterar..."), the
// Windows 11 application chooser, "Confirmar Alterações de Atributo" and the context-menu editor's import windows.
//  * every dialog: a real frame (strip, X, border), moves by the strip, closes by the X / Esc / the close request, focus, texts;
//  * legibility MEASURED ON PIXELS (WCAG >= 4.5:1) with the application's REAL style sheet on the owner and both palettes (the lesson of L1:
//    `QWidget { color: ... }` of the main window cascades into a child window and wins over a palette);
//  * text fit (tests/textfit) at DPR 1 / 1.5 / 2 x font 100 / 120 / 150 %.
#include "application.h"
#include "explorerchooser.h"
#include "explorerchrome.h"
#include "explorerdialogchrome.h"
#include "explorerframeddialog.h"
#include "explorermenuconfig.h"
#include "explorermenueditor.h"
#include "explorermenustore.h"
#include "explorermessagebox.h"
#include "explorerproperties.h"
#include "explorertextfit.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractButton>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTreeWidget>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QWindow>
#include <QPushButton>
#include <QRadioButton>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollBar>
#include <QSignalSpy>
#include <QFileInfo>
#include <memory>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <cmath>
#include <functional>
#include <gio/gio.h>

using namespace PCManFM;
using ExplorerProps::prompts;
namespace EMC = PCManFM::ExplorerMenuConfig;

namespace {

// ---- helpers ------------------------------------------------------------------------------------------------------------------------
QString show(QWidget* w) {
    w->show();
    if(!QTest::qWaitForWindowExposed(w)) return QStringLiteral("not exposed");
    QCoreApplication::processEvents();
    return QString();
}

double linear(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor& c) { return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue()); }
double contrastOf(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
struct Ink { QColor bg, fg; double ratio = 0; };
// Background (commonest colour) of a logical rect of a grab and the ink on it (the pixel farthest from the background).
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
    return ink;
}
QColor px(const QPixmap& pm, qreal x, qreal y) {
    const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    const qreal dpr = pm.devicePixelRatio();
    return QColor::fromRgba(img.pixel(qBound(0, int(std::floor(x * dpr)), img.width() - 1), qBound(0, int(std::floor(y * dpr)), img.height() - 1)));
}
bool near(const QColor& a, const QColor& b, int tol = 6) {
    return std::abs(a.red() - b.red()) <= tol && std::abs(a.green() - b.green()) <= tol && std::abs(a.blue() - b.blue()) <= tol;
}
// A widget's rect in the coordinates of `dlg`.
QRect rectIn(QWidget* dlg, QWidget* w) { return QRect(w->mapTo(dlg, QPoint(0, 0)), w->size()); }

QPalette appPalette(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3), text = dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black);
    const QColor base = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white), button = dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text); p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, base);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, button); p.setColor(QPalette::ButtonText, text); p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Link, dark ? QColor(0x60, 0xcd, 0xff) : QColor(0, 0x67, 0xb8)); p.setColor(QPalette::ToolTipBase, base); p.setColor(QPalette::ToolTipText, text);
    return p;
}

// The widget a test must drive: the application-modal one (the Properties sub-dialogs and the confirmations use exec()) or the application chooser, which
// is no longer modal (a flyout: a click outside dismisses it, ExplorerChooser::choose() waits for it with a local event loop; docs/fidelity/dialog-dismiss.md).
QWidget* dialogToDrive() {
    if(QWidget* modal = QApplication::activeModalWidget()) return modal;
    for(QWidget* w : QApplication::topLevelWidgets())
        if(w->isVisible() && qobject_cast<ExplorerAppChooser*>(w)) return w;
    return nullptr;
}

// Runs `inspect` on the dialog as soon as it shows up (QDialog::exec() / the chooser's local loop block the caller), then dismisses it unless
// `inspect` already did.
bool driveModal(const std::function<void(QWidget*)>& inspect, const std::function<void()>& trigger) {
    bool seen = false;
    QTimer poll;
    poll.setInterval(10);
    QObject::connect(&poll, &QTimer::timeout, [&] {
        QWidget* modal = dialogToDrive();
        if(!modal || !modal->isVisible()) return;
        poll.stop();
        seen = true;
        QCoreApplication::processEvents();
        inspect(modal);
        if(modal->isVisible()) { if(auto* d = qobject_cast<QDialog*>(modal)) d->reject(); else modal->close(); }
    });
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, [] { if(auto* m = dialogToDrive()) m->close(); });
    guard.start(8000);
    poll.start();
    trigger();
    return seen;
}

// ---- the application chooser dismissed by a click outside (docs/fidelity/dialog-dismiss.md) ----
// Real mouse events through the QWindow (QWindowSystemInterface: the path that does the hit test and, for a window blocked by a modal one, discards the
// event); the overloads of QTest for widgets skip it and would pass against a modal chooser too.
struct ChooserRun {
    ExplorerChooser::Result result;
    bool returned = false;
    bool timedOut = false;
    int presses = 0;   // presses that reached the watched window(s)
};

class PressCounter : public QObject {
public:
    int presses = 0;
    bool eventFilter(QObject*, QEvent* e) override {
        if(e->type() == QEvent::MouseButtonPress) ++presses;
        return false;
    }
};

// choose() blocks until the chooser is gone: `act` runs once the chooser is on screen and active, `guard` kills it after 5 s so a failing run does not hang.
ChooserRun runChooser(QWidget* parent, ExplorerAppChooser::Mode mode, const std::function<void(ExplorerAppChooser*)>& act) {
    ChooserRun run;
    QTimer poll;
    poll.setInterval(10);
    QObject::connect(&poll, &QTimer::timeout, [&] {
        QWidget* w = dialogToDrive();
        auto* c = qobject_cast<ExplorerAppChooser*>(w);
        if(!c || !c->isVisible() || !c->windowHandle() || !c->windowHandle()->isExposed()) return;
        poll.stop();
        c->activateWindow();
        QTest::qWaitFor([&] { return c->isActiveWindow(); }, 2000);
        QTest::qWait(150);   // past the first activation turn
        act(c);
    });
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, [&] { run.timedOut = true; if(auto* w = dialogToDrive()) w->close(); });
    guard.start(5000);
    poll.start();
    run.result = ExplorerChooser::choose(parent, QStringLiteral("text/plain"), QStringLiteral("txt"), mode);
    run.returned = true;
    return run;
}

void clickWindow(QWidget* w, const QPoint& local, Qt::MouseButton button = Qt::LeftButton) {
    QTest::mouseClick(w->windowHandle(), button, {}, local);
}

// The measured heading is two 24 px lines (Segoe UI Semibold 14 pt); Selawik is taller, and the window grows by the difference (declared: docs).
int headingExtra(ExplorerAppChooser* c) { return std::max(0, c->findChild<QLabel*>(QStringLiteral("chooserHeading"))->height() - 48); }

// The description of a MIME type as GIO gives it (what the chooser names in its heading).
QString typeOf(const QString& mime) {
    char* d = g_content_type_get_description(mime.toUtf8().constData());
    const QString text = d ? QString::fromUtf8(d) : mime;
    g_free(d);
    return text;
}

bool touch(const QString& path, const QByteArray& data = {}) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

}  // namespace

class DialogsTest : public QObject {
    Q_OBJECT
    QTemporaryDir work_;
    QString shotDir_;
    QString p(const QString& rel) const { return work_.filePath(rel); }
    void save(const QPixmap& pm, const QString& name) {
        if(shotDir_.isEmpty()) return;
        pm.save(QStringLiteral("%1/%2-dpr%3.png").arg(shotDir_, name).arg(QGuiApplication::primaryScreen()->devicePixelRatio()));
    }
    static QDialog* openProps(const QStringList& paths) {
        Fm::FileInfoList list;
        for(const auto& path : paths) {
            GFile* gf = g_file_new_for_path(QFile::encodeName(path).constData());
            GFileInfo* gi = g_file_query_info(gf, "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
            Fm::GFileInfoPtr ptr{gi, false};
            list.push_back(std::make_shared<Fm::FileInfo>(ptr, Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData())));
            g_object_unref(gf);
        }
        return showExplorerProperties(list, nullptr);
    }
    // Clicks the tab `index` of the Properties window.
    static void selectTab(QDialog* d, int index) {
        auto* strip = d->findChild<QWidget*>(QStringLiteral("propsTabs"));
        auto* provider = dynamic_cast<TextFitProvider*>(strip);
        QVERIFY(provider);
        QTest::mouseClick(strip, Qt::LeftButton, {}, provider->textFitCells().at(index).rect.center().toPoint());
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(work_.isValid());
        shotDir_ = qEnvironmentVariable("DIALOGS_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        QVERIFY(touch(p(QStringLiteral("ro.txt")), "hello"));
        QVERIFY(QDir().mkpath(p(QStringLiteral("pasta/sub"))));
        QVERIFY(touch(p(QStringLiteral("pasta/sub/x.txt")), "x"));
    }
    void init() { QApplication::setPalette(appPalette(false)); }

    // =================================================================== the base frame ==========================================================
    void framedDialogHasAFrame() {
        ExplorerFramedDialog d(nullptr, QStringLiteral("Permissões para teste.zzz"), ExplorerFramedDialog::classicTheme());
        d.setClientSize(QSize(300, 120));
        auto* ok = new QPushButton(QStringLiteral("OK"), d.client());
        ok->setGeometry(20, 20, 75, 23);
        QVERIFY(show(&d).isEmpty());
        QVERIFY(d.windowFlags() & Qt::FramelessWindowHint);
        const int m = d.chrome()->margin();
        const QRect frame = d.visibleFrame();
        QCOMPARE(frame.size(), QSize(302, 120 + ExplorerDialogChrome::kTitleHeight + 1));
        QVERIFY(d.chrome()->closeButton()->isVisible() && d.chrome()->closeButton()->isEnabled());
        QCOMPARE(d.chrome()->margin(), m);
        const QPixmap pm = d.grab();
        const ExplorerDialogTheme t = ExplorerFramedDialog::classicTheme();
        QVERIFY2(near(px(pm, frame.center().x(), frame.top() + 40), t.body), "body colour");
        QVERIFY2(near(px(pm, frame.left() + 150, frame.top() + 12), t.titleBar) || near(px(pm, frame.right() - 60, frame.top() + 12), t.titleBar), "strip colour");
        QVERIFY2(near(px(pm, frame.left() + 150, frame.top()), t.border, 10), "top border");
        QVERIFY2(near(px(pm, frame.left(), frame.top() + 80), t.border, 10), "left border");
        const Ink title = inkOf(pm, QRect(frame.left() + 10, frame.top() + 6, 200, 18));
        QVERIFY2(title.ratio >= 4.5, qPrintable(QStringLiteral("title %1").arg(title.ratio)));
        save(pm, QStringLiteral("framed-classic"));
    }
    void framedDialogMovesByTheTitleStrip() {
        ExplorerFramedDialog d(nullptr, QStringLiteral("Permissões"), ExplorerFramedDialog::classicTheme());
        d.setClientSize(QSize(300, 120));
        d.setAutoPlace(false);
        d.move(200, 150);
        QVERIFY(show(&d).isEmpty());
        const QPoint before = d.pos();
        const int m = d.chrome()->margin();
        QTest::mousePress(&d, Qt::LeftButton, {}, QPoint(m + 120, m + 12));
        QTest::mouseMove(&d, QPoint(m + 160, m + 42));
        QTest::mouseRelease(&d, Qt::LeftButton, {}, QPoint(m + 160, m + 42));
        QVERIFY2(d.pos() != before, "the strip did not move the window");
        QCOMPARE(d.pos() - before, QPoint(40, 30));
        // a press in the BODY does not move it
        const QPoint at = d.pos();
        QTest::mousePress(&d, Qt::LeftButton, {}, QPoint(m + 120, m + 100));
        QTest::mouseMove(&d, QPoint(m + 150, m + 130));
        QTest::mouseRelease(&d, Qt::LeftButton, {}, QPoint(m + 150, m + 130));
        QCOMPARE(d.pos(), at);
    }
    void framedDialogClosesByXEscAndTheCloseRequest() {
        for(int how = 0; how < 3; ++how) {
            ExplorerFramedDialog d(nullptr, QStringLiteral("Permissões"), ExplorerFramedDialog::classicTheme());
            d.setClientSize(QSize(300, 120));
            auto* ok = new QPushButton(QStringLiteral("OK"), d.client());
            ok->setGeometry(20, 20, 75, 23);
            QVERIFY(show(&d).isEmpty());
            QSignalSpy rejected(&d, &QDialog::rejected);
            switch(how) {
            case 0: QTest::mouseClick(d.chrome()->closeButton(), Qt::LeftButton); break;
            case 1: QTest::keyClick(&d, Qt::Key_Escape); break;
            default: QVERIFY(d.close()); break;   // what the window manager's Alt+F4 / close request does
            }
            QVERIFY2(!d.isVisible(), qPrintable(QStringLiteral("still open (%1)").arg(how)));
            QCOMPARE(rejected.count(), 1);
            QCOMPARE(d.result(), int(QDialog::Rejected));
        }
    }
    void framedDialogTakesTheFocus() {
        ExplorerFramedDialog d(nullptr, QStringLiteral("Permissões"), ExplorerFramedDialog::classicTheme());
        d.setClientSize(QSize(300, 120));
        auto* ok = new QPushButton(QStringLiteral("OK"), d.client());
        ok->setGeometry(20, 20, 75, 23);
        ok->setDefault(true);
        ok->setFocus();
        QVERIFY(show(&d).isEmpty());
        QCOMPARE(d.focusWidget(), ok);
        QVERIFY(d.isActiveWindow() || QTest::qWaitFor([&] { return d.isActiveWindow(); }, 2000));
    }
    void frameKeepsItsShapeInDarkAndLight() {
        for(bool dark : {false, true}) {
            QApplication::setPalette(appPalette(dark));
            ExplorerFramedDialog d(nullptr, QStringLiteral("Tema"), ExplorerFramedDialog::themedTheme(dark));
            d.setClientSize(QSize(260, 80));
            QVERIFY(show(&d).isEmpty());
            const QRect frame = d.visibleFrame();
            const QPixmap pm = d.grab();
            const ExplorerDialogTheme t = ExplorerDialogTheme::of(dark);
            QVERIFY2(near(px(pm, frame.center().x(), frame.top() + 50), t.body), "body");
            QVERIFY2(inkOf(pm, QRect(frame.left() + 10, frame.top() + 6, 120, 18)).ratio >= 4.5, "title legible");
        }
    }

    // =================================================================== Properties > Segurança > Editar... ======================================
    void permissionsSubdialogIsFramed() {
        auto* d = openProps({p(QStringLiteral("ro.txt"))});
        QVERIFY(d);
        d->show();
        selectTab(d, 1);
        auto* edit = d->findChild<QPushButton*>(QStringLiteral("propsEditPermissions"));
        QVERIFY(edit && edit->isEnabled());
        QStringList problems;
        const bool seen = driveModal([&](QWidget* m) {
            auto* fd = qobject_cast<ExplorerFramedDialog*>(m);
            if(!fd) { problems << QStringLiteral("sub-dialog is a %1, not an ExplorerFramedDialog (no frame, no title, no way to move it)").arg(QString::fromLatin1(m->metaObject()->className())); return; }
            if(!(m->windowFlags() & Qt::FramelessWindowHint)) problems << QStringLiteral("not frameless");
            if(fd->windowTitle() != QStringLiteral("Permissões para ro.txt")) problems << QStringLiteral("title: ") + fd->windowTitle();
            if(!fd->chrome()->closeButton()->isVisible()) problems << QStringLiteral("no X");
            const QPixmap pm = fd->grab();
            const QRect frame = fd->visibleFrame();
            const Ink title = inkOf(pm, QRect(frame.left() + 10, frame.top() + 6, 200, 18));
            if(title.ratio < 4.5) problems << QStringLiteral("title contrast %1").arg(title.ratio);
            if(!near(px(pm, frame.left() + frame.width() / 2, frame.top() + 3), ExplorerFramedDialog::classicTheme().titleBar, 8)) problems << QStringLiteral("no title strip");
            if(!m->focusWidget()) problems << QStringLiteral("no focus");
            save(pm, QStringLiteral("permissions"));
        }, [&] { edit->click(); });
        QVERIFY2(seen, "the sub-dialog did not open");
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        delete d;
    }
    void permissionsSubdialogMovesAndClosesEveryWay() {
        auto* d = openProps({p(QStringLiteral("ro.txt"))});
        QVERIFY(d);
        d->show();
        selectTab(d, 1);
        auto* edit = d->findChild<QPushButton*>(QStringLiteral("propsEditPermissions"));
        QVERIFY(edit);
        for(int how = 0; how < 4; ++how) {
            QStringList problems;
            const bool seen = driveModal([&](QWidget* m) {
                auto* fd = qobject_cast<ExplorerFramedDialog*>(m);
                if(!fd) { problems << QStringLiteral("not framed"); return; }
                const int mg = fd->chrome()->margin();
                const QPoint before = fd->pos();
                QTest::mousePress(fd, Qt::LeftButton, {}, QPoint(mg + 80, mg + 12));
                QTest::mouseMove(fd, QPoint(mg + 110, mg + 32));
                QTest::mouseRelease(fd, Qt::LeftButton, {}, QPoint(mg + 110, mg + 32));
                if(fd->pos() == before) problems << QStringLiteral("the title strip does not move the dialog");
                switch(how) {
                case 0: QTest::mouseClick(fd->chrome()->closeButton(), Qt::LeftButton); break;
                case 1: QTest::keyClick(fd, Qt::Key_Escape); break;
                case 2: fd->close(); break;
                default: QTest::mouseClick(fd->findChild<QPushButton*>(QStringLiteral("permCancel")), Qt::LeftButton); break;
                }
                if(fd->isVisible()) problems << QStringLiteral("did not close (%1)").arg(how);
            }, [&] { edit->click(); });
            QVERIFY2(seen, "the sub-dialog did not open");
            QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        }
        delete d;
    }


    // Review M3: a file name (and the path it sits in) is text. A label left on AutoText would render "<b>x</b>" as HTML.
    void propertiesShowsNamesAndPathsAsPlainText() {
        const QString hostile = QStringLiteral("<b>x&amp;.txt");
        QDir().mkpath(p(QStringLiteral("<i>dir")));
        QVERIFY(touch(p(QStringLiteral("<i>dir/%1").arg(hostile)), "x"));
        auto* d = openProps({p(QStringLiteral("<i>dir/%1").arg(hostile))});
        QVERIFY(d);
        d->show();
        int seen = 0;
        QStringList problems;
        for(int tab : {0, 1}) {
            selectTab(d, tab);
            for(QLabel* l : d->findChildren<QLabel*>()) {
                if(!l->text().contains(QStringLiteral("<b>x")) && !l->text().contains(QStringLiteral("<i>dir"))) continue;
                ++seen;
                if(l->textFormat() != Qt::PlainText) problems << QStringLiteral("%1 (%2): %3").arg(l->objectName(), QString::fromLatin1(l->metaObject()->className()), l->text());
            }
        }
        QVERIFY2(seen >= 2, "no label showing the name or its path was found");
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        delete d;
    }

    // =================================================================== Properties > Abrir com > Alterar... =====================================
    void alterarOpensTheWindows11Chooser() {
        auto* d = openProps({p(QStringLiteral("ro.txt"))});
        QVERIFY(d);
        d->show();
        auto* change = d->findChild<QPushButton*>(QStringLiteral("propsChange"));
        QVERIFY(change);
        QStringList problems;
        const bool seen = driveModal([&](QWidget* m) {
            auto* c = qobject_cast<ExplorerAppChooser*>(m);
            if(!c) { problems << QStringLiteral("sub-dialog is a %1, not the Windows 11 chooser").arg(QString::fromLatin1(m->metaObject()->className())); return; }
            if(c->mode() != ExplorerAppChooser::Mode::SetDefault) problems << QStringLiteral("not the set-default mode");
            if(c->visibleFrame().size() != QSize(448, 371 + headingExtra(c))) problems << QStringLiteral("size %1x%2").arg(c->visibleFrame().width()).arg(c->visibleFrame().height());
            auto* heading = c->findChild<QLabel*>(QStringLiteral("chooserHeading"));
            if(!heading || heading->text() != QStringLiteral("Selecione um aplicativo padrão para arquivos do tipo ") + typeOf(QStringLiteral("text/plain"))) problems << QStringLiteral("heading: ") + (heading ? heading->text() : QString());
            auto* def = c->findChild<QPushButton*>(QStringLiteral("chooserSetDefault"));
            if(!def || def->isEnabled() || def->text() != QStringLiteral("Definir padrão")) problems << QStringLiteral("Definir padrão must exist and be disabled until a row is chosen");
            if(c->findChild<QPushButton*>(QStringLiteral("chooserAlways"))) problems << QStringLiteral("only 'Definir padrão' belongs here");
            save(c->grab(), QStringLiteral("props-alterar"));
        }, [&] { change->click(); });
        QVERIFY2(seen, "the chooser did not open");
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        delete d;
    }

    // =================================================================== the chooser =============================================================
    void chooserMatchesTheMeasuredFrame_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("dark") << true;
        QTest::newRow("light") << false;
    }
    void chooserMatchesTheMeasuredFrame() {
        QFETCH(bool, dark);
        QApplication::setPalette(appPalette(dark));
        ExplorerAppChooser c(nullptr, ExplorerChooser::headingFor(ExplorerAppChooser::Mode::AlwaysOrOnce, QStringLiteral("zzz"), false), ExplorerAppChooser::Mode::AlwaysOrOnce, dark);
        c.setApps({{QStringLiteral("Bloco de notas"), QIcon(), {}}, {QStringLiteral("Versão Prévia do Windows Media Player"), QIcon(), {}}});
        c.setMoreProvider([] { return QList<ExplorerAppChooser::Entry>(); });
        c.setBrowseProvider([] { return ExplorerAppChooser::Entry(); });
        QVERIFY(show(&c).isEmpty());
        QCOMPARE(c.visibleFrame().size(), QSize(448, 371 + headingExtra(&c)));   // MEASURED 448 x 371 (+ what the font's taller heading needs)
        QVERIFY(!c.hasTitleStrip());
        QVERIFY(!c.chrome()->closeButton()->isVisible());                      // no X: Esc and losing the focus close it
        QCOMPARE(c.findChild<QLabel*>(QStringLiteral("chooserHeading"))->text(), QStringLiteral("Selecione um aplicativo para abrir este .zzz arquivo"));
        const QRect f = c.visibleFrame();
        const int dy = headingExtra(&c);
        auto at = [&](int x, int y) { return QPoint(f.left() + x, f.top() + y); };
        // buttons: 195 x 32 at frame (26, 325) and (229, 325)
        auto* always = c.findChild<QPushButton*>(QStringLiteral("chooserAlways"));
        auto* once = c.findChild<QPushButton*>(QStringLiteral("chooserOnce"));
        QVERIFY(always && once);
        QCOMPARE(always->text(), QStringLiteral("Sempre"));
        QCOMPARE(once->text(), QStringLiteral("Só uma vez"));
        QCOMPARE(rectIn(&c, always), QRect(at(26, 325 + dy), QSize(195, 32)));
        QCOMPARE(rectIn(&c, once), QRect(at(229, 325 + dy), QSize(195, 32)));
        QVERIFY(!always->isEnabled() && !once->isEnabled());                  // MEASURED: disabled until a row is chosen
        // rows: 52 px, the first at frame y 92, 422 wide
        auto* list = c.findChild<QListWidget*>(QStringLiteral("chooserList"));
        QCOMPARE(rectIn(&c, list).topLeft(), at(13, 92 + dy));
        QCOMPARE(list->visualItemRect(list->item(0)).height(), 52);
        QCOMPARE(list->visualItemRect(list->item(0)).width(), 422);
        const QPixmap pm = c.grab();
        // colours (MEASURED): body, footer, border
        const QColor body = dark ? QColor(0x32, 0x32, 0x32) : QColor(0xfd, 0xfd, 0xfd);
        const QColor footer = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(0xfc, 0xfc, 0xfc);
        const QColor border = dark ? QColor(0x3b, 0x3b, 0x3b) : QColor(0xae, 0xae, 0xae);
        QVERIFY2(near(px(pm, at(300, 70).x(), at(300, 70).y()), body, 3), qPrintable(px(pm, at(300, 70).x(), at(300, 70).y()).name()));
        QVERIFY2(near(px(pm, at(10, 340 + dy).x(), at(10, 340 + dy).y()), footer, 3), qPrintable(px(pm, at(10, 340 + dy).x(), at(10, 340 + dy).y()).name()));
        QVERIFY2(near(px(pm, at(200, 0).x(), at(200, 0).y()), border, 10), qPrintable(px(pm, at(200, 0).x(), at(200, 0).y()).name()));
        // the chosen row: plate and 3 x 16 accent bar (dark #3B3B3B / #4CC2FF, light #F7F7F7 / #0067C0)
        c.selectIndex(0);
        QCoreApplication::processEvents();
        const QPixmap sel = c.grab();
        const QColor plate = dark ? QColor(0x3b, 0x3b, 0x3b) : QColor(0xf7, 0xf7, 0xf7), bar = dark ? QColor(0x4c, 0xc2, 0xff) : QColor(0x00, 0x67, 0xc0);
        QVERIFY2(near(px(sel, at(200, 100 + dy).x(), at(200, 100 + dy).y()), plate, 3), qPrintable(px(sel, at(200, 100 + dy).x(), at(200, 100 + dy).y()).name()));
        bool foundBar = false;
        for(int x = 13; x < 20 && !foundBar; ++x) for(int y = 100 + dy; y < 140 + dy && !foundBar; ++y) foundBar = near(px(sel, at(x, y).x(), at(x, y).y()), bar, 6);
        QVERIFY2(foundBar, "accent bar of the chosen row");
        QVERIFY(always->isEnabled() && once->isEnabled());
        save(sel, dark ? QStringLiteral("chooser-dark") : QStringLiteral("chooser-light"));
    }
    void chooserGrowsWithMoreApplications() {
        ExplorerAppChooser c(nullptr, QStringLiteral("Selecione um aplicativo para abrir este .txt arquivo"), ExplorerAppChooser::Mode::AlwaysOrOnce, false);
        QList<ExplorerAppChooser::Entry> apps;
        for(int i = 0; i < 8; ++i) apps.push_back({QStringLiteral("Aplicativo %1").arg(i), QIcon(), {}});
        c.setApps(apps);
        c.setMoreProvider([] { return QList<ExplorerAppChooser::Entry>(); });
        c.setBrowseProvider([] { return ExplorerAppChooser::Entry(); });
        QVERIFY(show(&c).isEmpty());
        QCOMPARE(c.visibleFrame().height(), 371 + headingExtra(&c) + 3 * 52);   // five rows are visible, the rest scroll
        auto* list = c.findChild<QListWidget*>(QStringLiteral("chooserList"));
        QCOMPARE(list->count(), 8);
        QVERIFY(list->verticalScrollBar()->maximum() > 0);
    }
    void chooserKeyboardEscAndDoubleClick() {
        auto make = [](ExplorerAppChooser::Mode mode) {
            auto* c = new ExplorerAppChooser(nullptr, QStringLiteral("Selecione um aplicativo"), mode, true);
            c->setApps({{QStringLiteral("Um"), QIcon(), {}}, {QStringLiteral("Dois"), QIcon(), {}}});
            return c;
        };
        {   // Esc closes without choosing; Enter without a row does nothing
            std::unique_ptr<ExplorerAppChooser> c(make(ExplorerAppChooser::Mode::AlwaysOrOnce));
            QVERIFY(show(c.get()).isEmpty());
            QTest::keyClick(c.get(), Qt::Key_Return);
            QVERIFY(c->isVisible());
            QSignalSpy rejected(c.get(), &QDialog::rejected);
            QTest::keyClick(c.get(), Qt::Key_Escape);
            QVERIFY(!c->isVisible());
            QCOMPARE(rejected.count(), 1);
            QCOMPARE(c->choice(), ExplorerAppChooser::Choice::None);
        }
        {   // arrows choose, Enter = "Só uma vez"
            std::unique_ptr<ExplorerAppChooser> c(make(ExplorerAppChooser::Mode::AlwaysOrOnce));
            QVERIFY(show(c.get()).isEmpty());
            auto* list = c->findChild<QListWidget*>(QStringLiteral("chooserList"));
            list->setFocus();
            QTest::keyClick(list, Qt::Key_Down);
            QCOMPARE(c->selectedIndex(), 0);
            QTest::keyClick(list, Qt::Key_Down);
            QCOMPARE(c->selectedIndex(), 1);
            QTest::keyClick(list, Qt::Key_Return);
            QCOMPARE(c->result(), int(QDialog::Accepted));
            QCOMPARE(c->choice(), ExplorerAppChooser::Choice::Once);
        }
        {   // "Sempre"
            std::unique_ptr<ExplorerAppChooser> c(make(ExplorerAppChooser::Mode::AlwaysOrOnce));
            QVERIFY(show(c.get()).isEmpty());
            c->selectIndex(1);
            QTest::mouseClick(c->findChild<QPushButton*>(QStringLiteral("chooserAlways")), Qt::LeftButton);
            QCOMPARE(c->choice(), ExplorerAppChooser::Choice::Always);
            QCOMPARE(c->selectedIndex(), 1);
        }
        {   // Properties > Alterar: only "Definir padrão"
            std::unique_ptr<ExplorerAppChooser> c(make(ExplorerAppChooser::Mode::SetDefault));
            QVERIFY(show(c.get()).isEmpty());
            QVERIFY(!c->findChild<QPushButton*>(QStringLiteral("chooserAlways")) && !c->findChild<QPushButton*>(QStringLiteral("chooserOnce")));
            c->selectIndex(0);
            QTest::mouseClick(c->findChild<QPushButton*>(QStringLiteral("chooserSetDefault")), Qt::LeftButton);
            QCOMPARE(c->choice(), ExplorerAppChooser::Choice::SetDefault);
        }
    }
    void chooserClosesWhenItLosesTheFocus() {
        ExplorerAppChooser c(nullptr, QStringLiteral("Selecione um aplicativo"), ExplorerAppChooser::Mode::AlwaysOrOnce, false);
        c.setApps({{QStringLiteral("Um"), QIcon(), {}}});
        QVERIFY(show(&c).isEmpty());
        c.activateWindow();
        QVERIFY2(QTest::qWaitFor([&] { return c.isActiveWindow(); }, 3000), "the chooser never became active");
        QSignalSpy rejected(&c, &QDialog::rejected);
        QWidget other;
        other.setGeometry(c.x() + 600, c.y(), 200, 100);
        other.show();
        other.activateWindow();
        QVERIFY2(QTest::qWaitFor([&] { return rejected.count() == 1; }, 3000), "the chooser stayed open after another window took the focus");
        QVERIFY(!c.isVisible());
    }
    void chooserStaysWhenItsOwnChildTakesTheFocus() {
        ExplorerAppChooser c(nullptr, QStringLiteral("Selecione um aplicativo"), ExplorerAppChooser::Mode::AlwaysOrOnce, false);
        c.setApps({{QStringLiteral("Um"), QIcon(), {}}});
        QVERIFY(show(&c).isEmpty());
        c.activateWindow();
        QVERIFY(QTest::qWaitFor([&] { return c.isActiveWindow(); }, 3000));
        QDialog child(&c);
        child.show();
        child.activateWindow();
        QTest::qWait(300);
        QVERIFY2(c.isVisible(), "a window of its own (an error box, a file picker) must not dismiss the chooser");
    }

    // ---- click outside: the user's request ("clicar fora do seletor deve fechá-lo") ----
    // Qt discards the mouse events of a window blocked by an application-modal dialog before any filter, activation change or the window itself sees
    // them, so a modal (exec()) chooser can never notice a click on its owner: the chooser is shown non-modal and awaited with a local loop.
    void chooserClosesWhenItsOwnerIsClickedWithAnyButton() {
        if(QGuiApplication::primaryScreen()->devicePixelRatio() != 1.0) QSKIP("mouse tests live in the DPR 1 entry");
        for(Qt::MouseButton button : {Qt::LeftButton, Qt::RightButton, Qt::MiddleButton}) {
            QWidget owner;
            owner.setWindowTitle(QStringLiteral("Dono"));
            owner.setGeometry(20, 20, 300, 260);
            PressCounter counter;
            owner.installEventFilter(&counter);
            owner.show();
            QVERIFY(QTest::qWaitForWindowExposed(&owner));
            const ChooserRun run = runChooser(&owner, ExplorerAppChooser::Mode::AlwaysOrOnce, [&](ExplorerAppChooser*) { clickWindow(&owner, QPoint(10, 10), button); });
            QVERIFY2(run.returned && !run.timedOut, qPrintable(QStringLiteral("button %1: a click on the owner did not close the chooser").arg(int(button))));
            QVERIFY2(!run.result.app && !run.result.remembered, "dismissing chooses nothing");
            QCOMPARE(counter.presses, 0);   // the click that dismisses is consumed: it cannot act on the window behind
            QVERIFY(owner.isVisible());
            QVERIFY(!dialogToDrive());
        }
    }
    void chooserFromPropertiesClosesWhenThePropertiesOrItsOwnerIsClicked() {
        if(QGuiApplication::primaryScreen()->devicePixelRatio() != 1.0) QSKIP("mouse tests live in the DPR 1 entry");
        QWidget owner;
        owner.setGeometry(20, 20, 300, 260);
        owner.show();
        QDialog props(&owner);   // Properties: a window of its own that has a parent
        props.setWindowTitle(QStringLiteral("Propriedades"));
        props.setGeometry(360, 20, 200, 200);
        props.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner) && QTest::qWaitForWindowExposed(&props));
        for(QWidget* target : {static_cast<QWidget*>(&props), static_cast<QWidget*>(&owner)}) {
            const ChooserRun run = runChooser(&props, ExplorerAppChooser::Mode::SetDefault, [&](ExplorerAppChooser*) { clickWindow(target, QPoint(8, 8)); });
            QVERIFY2(run.returned && !run.timedOut, target == &props ? "click on Properties" : "click on the window that opened Properties");
            QVERIFY(!run.result.app);
            QVERIFY(props.isVisible() && owner.isVisible());
        }
    }
    void chooserStaysOnClicksInsideItsMarginItsPopupAndItsChildWindow() {
        if(QGuiApplication::primaryScreen()->devicePixelRatio() != 1.0) QSKIP("mouse tests live in the DPR 1 entry");
        QWidget owner;
        owner.setGeometry(20, 20, 300, 260);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        bool stayed = true;
        QString why;
        const ChooserRun run = runChooser(&owner, ExplorerAppChooser::Mode::AlwaysOrOnce, [&](ExplorerAppChooser* c) {
            auto stays = [&](const char* what) {
                QTest::qWait(250);   // longer than the zero-turn the dismissal waits
                if(!c->isVisible()) { stayed = false; why = QString::fromLatin1(what); }
                return c->isVisible();
            };
            clickWindow(c, QPoint(2, 2));                                  // the transparent margin / shadow belongs to the window
            if(!stays("margin")) return;
            auto* heading = c->findChild<QLabel*>(QStringLiteral("chooserHeading"));
            for(Qt::MouseButton b : {Qt::LeftButton, Qt::RightButton, Qt::MiddleButton}) {
                clickWindow(c, heading->mapTo(c, QPoint(4, 4)), b);        // its own body
                if(!stays("body")) return;
            }
            QMenu menu;                                                    // a popup (no parent): not an outside window while it is open
            menu.addAction(QStringLiteral("Um"));
            menu.popup(c->mapToGlobal(QPoint(40, 40)));
            QVERIFY(QTest::qWaitForWindowExposed(&menu));
            QVERIFY(QApplication::activePopupWidget() == &menu);
            clickWindow(&menu, QPoint(6, 6));
            QTest::qWait(250);
            menu.close();
            if(!stays("popup")) return;
            QDialog child(c);                                              // an error box / the file picker: a window the chooser owns
            child.setGeometry(c->x() + c->width() + 10, c->y(), 120, 80);
            child.show();
            QVERIFY(QTest::qWaitForWindowExposed(&child));
            child.activateWindow();
            clickWindow(&child, QPoint(5, 5));
            if(!stays("child window")) return;
            child.close();
            c->reject();                                                   // Esc / reject still closes it
        });
        QVERIFY2(stayed, qPrintable(QStringLiteral("a click on the chooser's %1 dismissed it").arg(why)));
        QVERIFY2(run.returned && !run.timedOut, "reject() must end choose()");
        QVERIFY(!run.result.app);
    }
    void chooserDismissedOnceEvenWithSeveralPresses() {
        if(QGuiApplication::primaryScreen()->devicePixelRatio() != 1.0) QSKIP("mouse tests live in the DPR 1 entry");
        QWidget owner;
        owner.setGeometry(20, 20, 300, 260);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        ExplorerAppChooser c(&owner, QStringLiteral("Selecione um aplicativo"), ExplorerAppChooser::Mode::AlwaysOrOnce, false);
        c.setApps({{QStringLiteral("Um"), QIcon(), {}}});
        QSignalSpy finished(&c, &QDialog::finished);
        c.show();
        QVERIFY(QTest::qWaitForWindowExposed(&c));
        c.activateWindow();
        QVERIFY(QTest::qWaitFor([&] { return c.isActiveWindow(); }, 3000));
        clickWindow(&owner, QPoint(10, 10));
        clickWindow(&owner, QPoint(10, 10));   // a double click before the dismissal turn ran
        QVERIFY(QTest::qWaitFor([&] { return finished.count() >= 1; }, 3000));
        QTest::qWait(200);
        QCOMPARE(finished.count(), 1);
        QCOMPARE(c.result(), int(QDialog::Rejected));
        QCOMPARE(c.choice(), ExplorerAppChooser::Choice::None);
    }
    void chooseSurvivesItsParentBeingDestroyedWhileOpen() {
        auto* owner = new QWidget;
        owner->setGeometry(20, 20, 300, 260);
        owner->show();
        QVERIFY(QTest::qWaitForWindowExposed(owner));
        QPointer<QWidget> guard(owner);
        const ChooserRun run = runChooser(owner, ExplorerAppChooser::Mode::AlwaysOrOnce, [&](ExplorerAppChooser*) { delete owner; });
        QVERIFY2(run.returned && !run.timedOut, "choose() must return when the parent (and with it the chooser) is destroyed");
        QVERIFY(!run.result.app);
        QVERIFY(!guard);
    }
    void chooseStillReturnsTheAnswerOfARealChoice() {
        // the local loop gives the same result / codes as exec() did: a row + "Só uma vez" returns that application and records nothing
        QWidget owner;
        owner.setGeometry(20, 20, 300, 260);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        const ChooserRun run = runChooser(&owner, ExplorerAppChooser::Mode::AlwaysOrOnce, [&](ExplorerAppChooser* c) {
            if(c->appCount() < 1) { c->reject(); return; }
            c->selectIndex(0);
            QTest::mouseClick(c->findChild<QPushButton*>(QStringLiteral("chooserOnce")), Qt::LeftButton);
        });
        QVERIFY(run.returned && !run.timedOut);
        QVERIFY(run.result.app && !run.result.remembered);
    }
    void chooseRecordsTheDefaultOnlyForAlways() {
        const QString mime = QStringLiteral("text/plain");
        auto defaultId = [&] {
            GAppInfo* a = g_app_info_get_default_for_type(mime.toUtf8().constData(), FALSE);
            const QString id = a ? QString::fromUtf8(g_app_info_get_id(a)) : QString();
            if(a) g_object_unref(a);
            return id;
        };
        const QString initial = defaultId();
        ExplorerChooser::Result once;
        bool seen = driveModal([&](QWidget* m) {
            auto* c = qobject_cast<ExplorerAppChooser*>(m);
            QVERIFY(c);
            QVERIFY(c->appCount() >= 2);
            c->selectIndex(1);
            QTest::mouseClick(c->findChild<QPushButton*>(QStringLiteral("chooserOnce")), Qt::LeftButton);
        }, [&] { once = ExplorerChooser::choose(nullptr, mime, QStringLiteral("txt"), ExplorerAppChooser::Mode::AlwaysOrOnce); });
        QVERIFY(seen);
        QVERIFY(once.app && !once.remembered);
        QCOMPARE(defaultId(), initial);   // "Só uma vez" changes nothing
        ExplorerChooser::Result always;
        QString chosen;
        seen = driveModal([&](QWidget* m) {
            auto* c = qobject_cast<ExplorerAppChooser*>(m);
            QVERIFY(c);
            c->selectIndex(1);
            QTest::mouseClick(c->findChild<QPushButton*>(QStringLiteral("chooserAlways")), Qt::LeftButton);
        }, [&] { always = ExplorerChooser::choose(nullptr, mime, QStringLiteral("txt"), ExplorerAppChooser::Mode::AlwaysOrOnce); });
        QVERIFY(seen);
        QVERIFY(always.app && always.remembered);
        QCOMPARE(defaultId(), QString::fromUtf8(g_app_info_get_id(always.app.get())));
    }


    // Review M6: "Sempre" / "Definir padrão" record the whole MIME type. A generic one (application/octet-stream, inode/*) would change every
    // unknown file of the user: it is never offered, and the heading names the real type instead of the extension.
    void aGenericTypeIsNeverRecordedAsTheDefault_data() {
        QTest::addColumn<int>("mode");
        QTest::addColumn<bool>("dark");
        QTest::newRow("Sempre / Só uma vez, light") << int(ExplorerAppChooser::Mode::AlwaysOrOnce) << false;
        QTest::newRow("Sempre / Só uma vez, dark") << int(ExplorerAppChooser::Mode::AlwaysOrOnce) << true;
        QTest::newRow("Definir padrão, light") << int(ExplorerAppChooser::Mode::SetDefault) << false;
        QTest::newRow("Definir padrão, dark") << int(ExplorerAppChooser::Mode::SetDefault) << true;
    }
    void aGenericTypeIsNeverRecordedAsTheDefault() {
        QFETCH(int, mode);
        QFETCH(bool, dark);
        QApplication::setPalette(appPalette(dark));
        const auto m = ExplorerAppChooser::Mode(mode);
        const QString mime = QStringLiteral("application/octet-stream");
        auto defaultId = [&] {
            GAppInfo* a = g_app_info_get_default_for_type(mime.toUtf8().constData(), FALSE);
            const QString id = a ? QString::fromUtf8(g_app_info_get_id(a)) : QString();
            if(a) g_object_unref(a);
            return id;
        };
        const QString initial = defaultId();
        ExplorerChooser::Result r;
        QStringList problems;
        const bool seen = driveModal([&](QWidget* w) {
            auto* c = qobject_cast<ExplorerAppChooser*>(w);
            if(!c) { problems << QStringLiteral("not the chooser"); return; }
            if(c->appCount() == 0) {
                if(auto* more = c->findChild<QPushButton*>(QStringLiteral("chooserMore"))) QTest::mouseClick(more, Qt::LeftButton);
            }
            if(c->appCount() == 0) { problems << QStringLiteral("no application to choose"); return; }
            c->selectIndex(0);
            auto* record = c->findChild<QPushButton*>(m == ExplorerAppChooser::Mode::SetDefault ? QStringLiteral("chooserSetDefault") : QStringLiteral("chooserAlways"));
            auto* once = c->findChild<QPushButton*>(QStringLiteral("chooserOnce"));
            if(!record) { problems << QStringLiteral("no button that records"); return; }
            const QString heading = c->findChild<QLabel*>(QStringLiteral("chooserHeading"))->text();
            if(m == ExplorerAppChooser::Mode::SetDefault && !heading.contains(typeOf(mime))) problems << QStringLiteral("heading does not name the type: ") + heading;
            if(record->isEnabled()) { problems << QStringLiteral("the button that records the association is enabled for a generic type"); return; }   // NOT clicked
            if(record->toolTip().isEmpty()) problems << QStringLiteral("the disabled button has no reason");
            save(c->grab(), QStringLiteral("chooser-generic-%1-%2").arg(m == ExplorerAppChooser::Mode::SetDefault ? QStringLiteral("setdefault") : QStringLiteral("always"), dark ? QStringLiteral("dark") : QStringLiteral("light")));
            QTest::mouseClick(record, Qt::LeftButton);
            QTest::keyClick(c->findChild<QListWidget*>(QStringLiteral("chooserList")), Qt::Key_Return);   // itemActivated: the harmless answer only
            if(m == ExplorerAppChooser::Mode::SetDefault) { if(!c->isVisible()) problems << QStringLiteral("Enter in 'Definir padrão' mode closed it (recorded?)"); return; }
            if(!c->isVisible() && c->choice() != ExplorerAppChooser::Choice::Once) problems << QStringLiteral("Enter chose something else than 'Só uma vez'");
            if(c->isVisible()) {
                if(!once || !once->isEnabled()) { problems << QStringLiteral("'Só uma vez' is not available"); return; }
                QTest::mouseClick(once, Qt::LeftButton);
            }
        }, [&] { r = ExplorerChooser::choose(nullptr, mime, QStringLiteral("zzz"), m); });
        QVERIFY2(seen, "the chooser did not open");
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY(!r.remembered);
        QCOMPARE(defaultId(), initial);
        if(m == ExplorerAppChooser::Mode::AlwaysOrOnce) QVERIFY(r.app);
    }
    void aSpecificTypeStillOffersAlwaysAndNamesTheType() {
        QStringList problems;
        QVERIFY(driveModal([&](QWidget* w) {
            auto* c = qobject_cast<ExplorerAppChooser*>(w);
            if(!c) { problems << QStringLiteral("not the chooser"); return; }
            c->selectIndex(0);
            auto* always = c->findChild<QPushButton*>(QStringLiteral("chooserAlways"));
            if(!always || !always->isEnabled()) problems << QStringLiteral("'Sempre' must stay available for text/plain");
            else if(!always->toolTip().contains(typeOf(QStringLiteral("text/plain")))) problems << QStringLiteral("the tooltip does not say which type: ") + always->toolTip();
        }, [&] { ExplorerChooser::choose(nullptr, QStringLiteral("text/plain"), QStringLiteral("txt"), ExplorerAppChooser::Mode::AlwaysOrOnce); }));
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QStringList more;
        QVERIFY(driveModal([&](QWidget* w) {
            auto* c = qobject_cast<ExplorerAppChooser*>(w);
            if(!c) { more << QStringLiteral("not the chooser"); return; }
            const QString heading = c->findChild<QLabel*>(QStringLiteral("chooserHeading"))->text();
            if(heading != QStringLiteral("Selecione um aplicativo padrão para arquivos do tipo ") + typeOf(QStringLiteral("text/plain"))) more << heading;
        }, [&] { ExplorerChooser::choose(nullptr, QStringLiteral("text/plain"), QStringLiteral("txt"), ExplorerAppChooser::Mode::SetDefault); }));
        QVERIFY2(more.isEmpty(), qPrintable(more.join(QLatin1Char('\n'))));
    }

    void chooserEntriesFromGioDeclareTheirElision() {
        // the text-fit audit reads an elided name as declared only when its tooltip is exactly the full name (textfit-dpr*-font1.5 failed on this)
        bool ok = false;
        QVERIFY(driveModal([&](QWidget* m) {
            auto* list = m->findChild<QListWidget*>(QStringLiteral("chooserList"));
            QVERIFY(list && list->count() >= 2);
            ok = true;
            for(int i = 0; i < list->count(); ++i)
                if(list->item(i)->toolTip() != list->item(i)->text() || !list->item(i)->data(PCManFM::kTextFitElidableRole).toBool()) ok = false;
        }, [&] { ExplorerChooser::choose(nullptr, QStringLiteral("text/plain"), QStringLiteral("txt"), ExplorerAppChooser::Mode::AlwaysOrOnce); }));
        QVERIFY2(ok, "every GIO row must have toolTip == name and the elidable role");
    }

    // =================================================================== Confirmar Alterações de Atributo ========================================
    void attributesDialogHasTheMeasuredTextsAndFrame() {
        for(bool set : {true, false}) {
            int result = -1;
            QStringList problems;
            const bool seen = driveModal([&](QWidget* m) {
                auto* fd = qobject_cast<ExplorerFramedDialog*>(m);
                if(!fd) { problems << QStringLiteral("not framed"); return; }
                if(fd->windowTitle() != QStringLiteral("Confirmar Alterações de Atributo")) problems << QStringLiteral("title ") + fd->windowTitle();
                auto* radioAll = fd->findChild<QRadioButton*>(QStringLiteral("attrAll"));
                const int expectedW = std::max(388, 2 + 54 + (radioAll ? radioAll->width() : 0) + 20);   // MEASURED 388; the font's wider text may need more
                if(fd->visibleFrame().width() != expectedW) problems << QStringLiteral("width %1, expected %2").arg(fd->visibleFrame().width()).arg(expectedW);
                const int line = QFontMetrics(fd->font()).height();
                if(fd->visibleFrame().height() < 247 || fd->visibleFrame().height() > 247 + 6 * std::max(0, line - 15) + 40) problems << QStringLiteral("height %1").arg(fd->visibleFrame().height());
                const auto text = [&](const char* name) { auto* l = fd->findChild<QLabel*>(QString::fromLatin1(name)); return l ? l->text() : QStringLiteral("<missing %1>").arg(QString::fromLatin1(name)); };
                if(text("attrLead") != QStringLiteral("Você optou por fazer as seguintes alterações de atributo:")) problems << text("attrLead");
                if(text("attrWhat") != (set ? QStringLiteral("definir como somente leitura") : QStringLiteral("remover definição somente leitura"))) problems << text("attrWhat");
                if(text("attrQuestion") != QStringLiteral("Deseja aplicar esta alteração apenas à pasta ou também a todas as subpastas e arquivos?")) problems << text("attrQuestion");
                auto* only = fd->findChild<QRadioButton*>(QStringLiteral("attrOnlyFolder"));
                auto* all = fd->findChild<QRadioButton*>(QStringLiteral("attrAll"));
                if(!only || !all) { problems << QStringLiteral("radio buttons missing"); return; }
                if(only->text() != QStringLiteral("Aplicar as alterações apenas a esta pasta")) problems << only->text();
                if(all->text() != QStringLiteral("Aplicar as alterações a esta pasta, subpastas e arquivos")) problems << all->text();
                if(!all->isChecked() || only->isChecked()) problems << QStringLiteral("the default is 'esta pasta, subpastas e arquivos' (measured)");
                auto* ok = fd->findChild<QPushButton*>(QStringLiteral("attrOk"));
                auto* cancel = fd->findChild<QPushButton*>(QStringLiteral("attrCancel"));
                if(!ok || !cancel || ok->text() != QStringLiteral("OK") || cancel->text() != QStringLiteral("Cancelar")) problems << QStringLiteral("buttons");
                else if(!ok->isDefault() || fd->focusWidget() != ok) problems << QStringLiteral("OK must be the default and have the focus");
                save(fd->grab(), set ? QStringLiteral("attributes-set") : QStringLiteral("attributes-clear"));
                QTest::mouseClick(ok, Qt::LeftButton);
            }, [&] { result = prompts().recursiveChoice(nullptr, set); });
            QVERIFY(seen);
            QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
            QCOMPARE(result, 2);
        }
    }
    void attributesDialogAnswers() {
        struct Case { const char* name; int expected; std::function<void(QWidget*)> act; };
        const QList<Case> cases = {
            {"only", 1, [](QWidget* m) { m->findChild<QRadioButton*>(QStringLiteral("attrOnlyFolder"))->click(); QTest::mouseClick(m->findChild<QPushButton*>(QStringLiteral("attrOk")), Qt::LeftButton); }},
            {"all", 2, [](QWidget* m) { QTest::mouseClick(m->findChild<QPushButton*>(QStringLiteral("attrOk")), Qt::LeftButton); }},
            {"cancel", 0, [](QWidget* m) { QTest::mouseClick(m->findChild<QPushButton*>(QStringLiteral("attrCancel")), Qt::LeftButton); }},
            {"esc", 0, [](QWidget* m) { QTest::keyClick(m, Qt::Key_Escape); }},
            {"x", 0, [](QWidget* m) { QTest::mouseClick(static_cast<ExplorerFramedDialog*>(m)->chrome()->closeButton(), Qt::LeftButton); }},
            {"closeRequest", 0, [](QWidget* m) { m->close(); }},
        };
        for(const Case& c : cases) {
            int result = -1;
            QVERIFY(driveModal([&](QWidget* m) { c.act(m); }, [&] { result = prompts().recursiveChoice(nullptr, true); }));
            QVERIFY2(result == c.expected, qPrintable(QStringLiteral("%1: %2").arg(QString::fromLatin1(c.name)).arg(result)));
        }
    }
    void readOnlyOnAFolderAsksThroughTheFramedDialog() {
        // Propriedades de uma pasta > Somente leitura > OK: the confirmation is the framed dialog and its answer decides what changes.
        // the folder ends up read-only: give it back its write bit however the test ends (the temporary directory must be removable)
        const auto restore = qScopeGuard([&] { QFile::setPermissions(p(QStringLiteral("pasta")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); });
        auto* d = openProps({p(QStringLiteral("pasta"))});
        QVERIFY(d);
        d->show();
        auto* ro = d->findChild<QCheckBox*>(QStringLiteral("propsReadOnly"));
        QVERIFY(ro);
        ro->setChecked(true);
        bool framed = false;
        QPointer<QWidget> parentSeen;
        const bool seen = driveModal([&](QWidget* m) {
            framed = qobject_cast<ExplorerFramedDialog*>(m) && m->objectName() == QStringLiteral("explorerPropertiesAttributes");
            parentSeen = m->parentWidget();
            m->findChild<QRadioButton*>(QStringLiteral("attrOnlyFolder"))->click();
            QTest::mouseClick(m->findChild<QPushButton*>(QStringLiteral("attrOk")), Qt::LeftButton);
        }, [&] { QTest::mouseClick(d->findChild<QPushButton*>(QStringLiteral("propsApply")), Qt::LeftButton); });
        QVERIFY(seen);
        QVERIFY(framed);
        QVERIFY(parentSeen == d);
        QVERIFY(QFileInfo(p(QStringLiteral("pasta/sub/x.txt"))).permissions() & QFile::WriteOwner);   // "apenas esta pasta": the contents keep their mode
        delete d;
    }

    // =================================================================== legibility on pixels, real style sheet, both palettes ===================
    void everyDialogIsLegibleWithTheRealStyleSheetInBothThemes_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("dark") << true;
        QTest::newRow("light") << false;
    }
    void everyDialogIsLegibleWithTheRealStyleSheetInBothThemes() {
        QFETCH(bool, dark);
        QApplication::setPalette(appPalette(dark));
        QStringList problems;
        int measured = 0;
        auto check = [&](const QString& tag, const QPixmap& pm, const QRect& r, double min = 4.5) {
            const Ink i = inkOf(pm, r);
            ++measured;
            if(i.ratio < min) problems << QStringLiteral("%1: %2 on %3 = %4:1 < %5").arg(tag, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2).arg(min);
        };
        // the chooser, a child of a window that carries the main window's real sheet
        {
            QWidget owner;
            owner.setStyleSheet(PCManFM::explorerStyleSheet(dark));
            ExplorerAppChooser c(&owner, QStringLiteral("Selecione um aplicativo para abrir este .zzz arquivo"), ExplorerAppChooser::Mode::AlwaysOrOnce, dark);
            c.setApps({{QStringLiteral("Bloco de notas"), QIcon(), {}}, {QStringLiteral("Versão Prévia do Windows Media Player"), QIcon(), {}}, {QStringLiteral("Terceiro"), QIcon(), {}}});
            c.setMoreProvider([] { return QList<ExplorerAppChooser::Entry>(); });
            c.setBrowseProvider([] { return ExplorerAppChooser::Entry(); });
            QVERIFY(show(&c).isEmpty());
            c.selectIndex(0);
            c.findChild<QListWidget*>(QStringLiteral("chooserList"))->setCurrentRow(0);
            QCoreApplication::processEvents();
            const QPixmap pm = c.grab();
            for(const char* name : {"chooserHeading", "chooserMore", "chooserBrowse", "chooserAlways", "chooserOnce"})
                check(QStringLiteral("chooser ") + QString::fromLatin1(name), pm, rectIn(&c, c.findChild<QWidget*>(QString::fromLatin1(name))).adjusted(4, 4, -4, -4));
            auto* list = c.findChild<QListWidget*>(QStringLiteral("chooserList"));
            for(int row = 0; row < 3; ++row) {
                const QRect r = list->visualItemRect(list->item(row));
                check(QStringLiteral("chooser row %1 text").arg(row), pm, QRect(rectIn(&c, list).topLeft() + r.topLeft() + QPoint(56, 8), QSize(140, r.height() - 16)));
            }
            save(pm, QStringLiteral("legible-chooser-") + (dark ? QStringLiteral("dark") : QStringLiteral("light")));
        }
        // Confirmar Alterações de Atributo + Permissões: classic light dialogs, children of an owner with the real sheet
        for(const char* which : {"attributes", "permissions"}) {
            QWidget owner;
            owner.setStyleSheet(PCManFM::explorerStyleSheet(dark));
            owner.setObjectName(QStringLiteral("MainWindow"));
            owner.show();
            QVERIFY(driveModal([&](QWidget* m) {
                QCoreApplication::processEvents();
                const QPixmap pm = m->grab();
                auto* fd = qobject_cast<ExplorerFramedDialog*>(m);
                if(!fd) { problems << QStringLiteral("%1: not framed").arg(QString::fromLatin1(which)); return; }
                const QRect frame = fd->visibleFrame();
                check(QStringLiteral("%1 title").arg(QString::fromLatin1(which)), pm, QRect(frame.left() + 10, frame.top() + 6, 180, 18));
                for(QLabel* l : fd->client()->findChildren<QLabel*>()) check(QStringLiteral("%1 label %2").arg(QString::fromLatin1(which), l->text().left(20)), pm, rectIn(fd, l));
                for(QAbstractButton* b : fd->client()->findChildren<QAbstractButton*>()) {
                    if(qobject_cast<QPushButton*>(b)) check(QStringLiteral("%1 button %2").arg(QString::fromLatin1(which), b->text()), pm, rectIn(fd, b).adjusted(5, 5, -5, -5));
                    else check(QStringLiteral("%1 option %2").arg(QString::fromLatin1(which), b->text()), pm, rectIn(fd, b).adjusted(18, 0, 0, 0));
                }
                save(pm, QStringLiteral("legible-%1-%2").arg(QString::fromLatin1(which), dark ? QStringLiteral("dark") : QStringLiteral("light")));
            }, [&] {
                if(std::string(which) == "attributes") prompts().recursiveChoice(&owner, true);
                else {
                    // Segurança > Editar...: the sub-dialog is a child of the Properties window, which is a top-level of its own: it carries the
                    // light sheet of Properties. A dark main-window sheet cannot reach it, but the dialog must read right regardless.
                    auto* d = openProps({p(QStringLiteral("ro.txt"))});
                    d->show();
                    selectTab(d, 1);
                    d->findChild<QPushButton*>(QStringLiteral("propsEditPermissions"))->click();
                    delete d;
                }
            }));
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY(measured > 20);
    }


    // =================================================================== L9: the context-menu editor's boxes and import windows ===================
private:
    // A configuration with a shell command that would leave a marker file if anything ever ran it, a long non-ASCII argument and a plain command.
    EMC::Config importSeed(const QString& marker) {
        EMC::Config c = EMC::defaultConfig();
        EMC::Entry sh;
        sh.id = QStringLiteral("custom.sh"); sh.kind = EMC::Kind::Custom; sh.label = QStringLiteral("Marcar (shell)");
        sh.command.program = QStringLiteral("touch \"%1\"; echo fim").arg(marker);
        sh.command.useShell = true;
        sh.command.args = {QStringLiteral("%f")};
        EMC::Entry odd;
        odd.id = QStringLiteral("custom.odd"); odd.kind = EMC::Kind::Custom; odd.label = QStringLiteral("Convers\u00e3o");
        odd.command.program = QStringLiteral("convert");
        odd.command.args = {QStringLiteral("%f"), QStringLiteral("a\u00e7\u00e3o-") + QString(900, QLatin1Char('x')) + QStringLiteral("FIM-DO-ARGUMENTO-LONGO")};
        c.item.insert(2, sh);
        c.item.insert(3, odd);
        return c;
    }
    struct EditorGuard {
        PCManFM::ExplorerMenuEditor* ed = nullptr;
        ~EditorGuard() { if(ed) { ed->setAttribute(Qt::WA_DeleteOnClose, false); ed->setConfig(EMC::defaultConfig()); delete ed; } ExplorerMenuStore::setFilePathOverride(QString()); }
    };
    // The dressed box: the QMessageBox the editor opened, its panel, and every text / button of it measured on pixels.
    static void inspectBox(QWidget* m, const QString& tag, QStringList& problems, int& measured, bool wantDressed = true) {
        auto* box = qobject_cast<QMessageBox*>(m);
        if(!box) { problems << tag + QStringLiteral(": not a QMessageBox (") + QString::fromLatin1(m->metaObject()->className()) + QLatin1Char(')'); return; }
        auto* panel = ExplorerMessageBoxFilter::panelOf(box);
        if(!panel) { if(wantDressed) problems << tag + QStringLiteral(": not dressed with the L1 frame: ") + ExplorerMessageBoxFilter::notDressedReason(box); return; }
        QCoreApplication::processEvents();
        const QPixmap pm = box->grab();
        auto check = [&](const QString& what, const QRect& r, double min) {
            const Ink i = inkOf(pm, r);
            ++measured;
            if(i.ratio < min) problems << QStringLiteral("%1 %2: %3 on %4 = %5:1 < %6").arg(tag, what, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2).arg(min);
        };
        check(QStringLiteral("text"), panel->textRect(), 4.5);
        for(QAbstractButton* b : panel->buttons()) check(QStringLiteral("button '%1'").arg(b->text().left(24)), rectIn(box, b).adjusted(4, 4, -4, -4), 4.5);
        check(QStringLiteral("title"), QRect(panel->frameRect().left() + 10, panel->frameRect().top() + 6, 100, 18), 4.5);
    }
private Q_SLOTS:
    void menuEditorBoxesAreDressedAndLegible_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("dark") << true;
        QTest::newRow("light") << false;
    }
    void menuEditorBoxesAreDressedAndLegible() {
        QFETCH(bool, dark);
        QApplication::setPalette(appPalette(dark));
        ExplorerMenuStore::setFilePathOverride(p(QStringLiteral("menu-editor-%1/context-menu.json").arg(dark)));
        QVERIFY(ExplorerMenuStore::setCurrent(EMC::defaultConfig()));
        EditorGuard g;
        g.ed = PCManFM::ExplorerMenuEditor::showFor(nullptr);
        QVERIFY(g.ed);
        QStringList problems;
        int measured = 0;
        // "Restaurar padrão…": Sim / Não
        QVERIFY(driveModal([&](QWidget* m) { inspectBox(m, QStringLiteral("restore"), problems, measured); save(m->grab(), QStringLiteral("editor-restore-") + (dark ? QStringLiteral("dark") : QStringLiteral("light"))); },
                           [&] { QTest::mouseClick(g.ed->findChild<QPushButton*>(QStringLiteral("menuEditorRestore")), Qt::LeftButton); }));
        // "Exportar…": what to export (named buttons)
        QVERIFY(driveModal([&](QWidget* m) { inspectBox(m, QStringLiteral("export"), problems, measured); save(m->grab(), QStringLiteral("editor-export-") + (dark ? QStringLiteral("dark") : QStringLiteral("light"))); },
                           [&] { QTest::mouseClick(g.ed->findChild<QPushButton*>(QStringLiteral("menuEditorExport")), Qt::LeftButton); }));
        // Aplicar after the file changed under the editor: Recarregar / Sobrescrever / Cancelar
        EMC::Config other = EMC::defaultConfig();
        EMC::Entry e;
        e.id = QStringLiteral("custom.other"); e.kind = EMC::Kind::Custom; e.label = QStringLiteral("Outra janela");
        e.command.program = QStringLiteral("true");
        other.item.insert(2, e);
        QVERIFY(ExplorerMenuStore::setCurrent(other));
        QVERIFY(driveModal([&](QWidget* m) { inspectBox(m, QStringLiteral("conflict"), problems, measured); save(m->grab(), QStringLiteral("editor-conflict-") + (dark ? QStringLiteral("dark") : QStringLiteral("light"))); },
                           [&] { g.ed->apply(); }));
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY(measured >= 12);
    }

    void importReviewWindowIsFramedAndKeepsItsSecurityRules_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("dark") << true;
        QTest::newRow("light") << false;
    }
    void importReviewWindowIsFramedAndKeepsItsSecurityRules() {
        QFETCH(bool, dark);
        QApplication::setPalette(appPalette(dark));
        const QString tag = dark ? QStringLiteral("dark") : QStringLiteral("light");
        const QString marker = p(QStringLiteral("marker-%1").arg(tag));
        ExplorerMenuStore::setFilePathOverride(p(QStringLiteral("menu-import-%1/context-menu.json").arg(tag)));
        QVERIFY(ExplorerMenuStore::setCurrent(EMC::defaultConfig()));
        EditorGuard g;
        g.ed = PCManFM::ExplorerMenuEditor::showFor(nullptr);
        QVERIFY(g.ed);
        const EMC::Config before = g.ed->config();
        const EMC::Config seed = importSeed(marker);
        const QString file = p(QStringLiteral("import-%1.json").arg(tag));
        QVERIFY(touch(file, EMC::toJson(seed)));
        {
            const EMC::ParseResult pr = EMC::parseJson(EMC::toJson(seed));
            QStringList why;
            for(const auto& e : pr.errors) why << EMC::describe(e);
            QVERIFY2(pr.ok(), qPrintable(why.join(QLatin1Char('\n'))));
        }
        QPointer<PCManFM::ExplorerMenuImportDialog> review = g.ed->importFile(file);
        QVERIFY(review);
        QVERIFY(QTest::qWaitForWindowExposed(review.data()));
        QCoreApplication::processEvents();
        // frame: title, X, border, shadow margin, drag
        auto* fd = static_cast<ExplorerFramedDialog*>(review.data());
        QCOMPARE(review->windowTitle(), QStringLiteral("Importar menu de contexto"));
        QVERIFY(review->windowFlags() & Qt::FramelessWindowHint);
        QVERIFY(fd->chrome()->closeButton()->isVisible());
        const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
        QVERIFY2(fd->visibleFrame().width() <= avail.width() && fd->visibleFrame().height() <= avail.height(), "the review fits the screen");
        // EVERY command in full, nothing abbreviated: the detail pane has the whole text of each, the list flags the dangerous ones
        const QString detail = review->detailPane()->toPlainText();
        QVERIFY2(detail.contains(QStringLiteral("touch \"%1\"; echo fim").arg(marker)), "the whole shell command is shown");
        QVERIFY2(detail.contains(QStringLiteral("FIM-DO-ARGUMENTO-LONGO")), "the end of a very long argument is shown");
        QVERIFY(detail.contains(QStringLiteral("x")) && detail.count(QLatin1Char('x')) >= 900);
        bool sawShell = false, sawLong = false, sawNonAscii = false;
        for(int i = 0; i < review->commandTree()->topLevelItemCount(); ++i) {
            const QString t = review->commandTree()->topLevelItem(i)->text(2);
            sawShell = sawShell || t.contains(QStringLiteral("[SHELL]"));
            sawLong = sawLong || t.contains(QStringLiteral("[LINHA LONGA]"));
            sawNonAscii = sawNonAscii || t.contains(QStringLiteral("[NÃO ASCII]"));
        }
        QVERIFY2(sawShell && sawLong && sawNonAscii, "the [SHELL] / [LINHA LONGA] / [NÃO ASCII] marks");
        // explicit confirmation before accepting a command: Importar is off until the box is ticked; Cancelar is the default
        auto* cancel = review->findChild<QPushButton*>(QStringLiteral("menuEditorImportCancel"));
        QVERIFY(cancel && cancel->isDefault());
        QVERIFY(review->understood() && !review->understood()->isChecked());
        QVERIFY2(!review->importButton()->isEnabled(), "Importar must be disabled until the user confirms the commands");
        // legibility with the editor's real sheet, in this theme
        {
            const QPixmap pm = review->grab();
            QStringList problems;
            int measured = 0;
            // 4.5:1 everywhere; the editor's secondary text (#6D6D6D, 4.66:1 on its #F3F3F3 by construction) is thin at 100 % and its anti-aliased
            // strokes never reach the full colour, so the pixel measure of those notes allows 4.0.
            auto check = [&](const QString& what, const QRect& r, double min = 4.5) {
                const Ink i = inkOf(pm, r);
                ++measured;
                if(i.ratio < min) problems << QStringLiteral("%1: %2 on %3 = %4:1").arg(what, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2);
            };
            const QRect frame = fd->visibleFrame();
            check(QStringLiteral("title"), QRect(frame.left() + 10, frame.top() + 6, 180, 18));
            for(QLabel* l : review->findChildren<QLabel*>()) if(l->isVisible() && !l->text().isEmpty())
                check(QStringLiteral("label '%1'").arg(l->text().left(24)), rectIn(review, l), l->objectName() == QStringLiteral("menuEditorNote") ? 4.0 : 4.5);
            check(QStringLiteral("detail text"), rectIn(review, review->detailPane()).adjusted(8, 8, -24, -8));
            check(QStringLiteral("command list"), rectIn(review, review->commandTree()).adjusted(4, 26, -4, -4));
            check(QStringLiteral("understood"), rectIn(review, review->understood()).adjusted(24, 0, 0, 0));
            for(QPushButton* b : review->findChildren<QPushButton*>()) if(b->isVisible() && b->isEnabled()) check(QStringLiteral("button %1").arg(b->text()), rectIn(review, b).adjusted(5, 5, -5, -5));
            for(QRadioButton* r : review->findChildren<QRadioButton*>()) check(QStringLiteral("mode %1").arg(r->text()), rectIn(review, r).adjusted(22, 0, 0, 0));
            QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
            QVERIFY(measured >= 8);
            save(pm, QStringLiteral("import-review-") + tag);
        }
        // the strip drags the window
        const int mg = fd->chrome()->margin();
        const QPoint at = review->pos();
        QTest::mousePress(review.data(), Qt::LeftButton, {}, QPoint(mg + 200, mg + 12));
        QTest::mouseMove(review.data(), QPoint(mg + 230, mg + 32));
        QTest::mouseRelease(review.data(), Qt::LeftButton, {}, QPoint(mg + 230, mg + 32));
        QVERIFY2(review->pos() != at, "the import window cannot be moved");
        // Esc closes without importing anything; nothing ran
        QTest::keyClick(review.data(), Qt::Key_Escape);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!review);
        QCOMPARE(g.ed->config(), before);
        QVERIFY(!QFileInfo::exists(marker));
        // Alt+F4 / the X reach the same Cancelar
        for(int how = 0; how < 2; ++how) {
            QPointer<PCManFM::ExplorerMenuImportDialog> again = g.ed->importFile(file);
            QVERIFY(again);
            QVERIFY(QTest::qWaitForWindowExposed(again.data()));
            if(how == 0) QTest::mouseClick(static_cast<ExplorerFramedDialog*>(again.data())->chrome()->closeButton(), Qt::LeftButton);
            else again->close();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QVERIFY2(!again, "closed");
            QCOMPARE(g.ed->config(), before);
        }
        // confirm and import: the commands land in the menu and STILL nothing is executed
        QPointer<PCManFM::ExplorerMenuImportDialog> ok = g.ed->importFile(file);
        QVERIFY(ok);
        QVERIFY(QTest::qWaitForWindowExposed(ok.data()));
        ok->understood()->setChecked(true);
        QVERIFY(ok->importButton()->isEnabled());
        QTest::mouseClick(ok->importButton(), Qt::LeftButton);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(g.ed->config() != before);
        QVERIFY2(!QFileInfo::exists(marker), "importing must never execute a command");
    }

    void importRefusedWindowIsFramed() {
        for(bool dark : {true, false}) {
            QApplication::setPalette(appPalette(dark));
            ExplorerMenuStore::setFilePathOverride(p(QStringLiteral("menu-refused/context-menu.json")));
            QVERIFY(ExplorerMenuStore::setCurrent(EMC::defaultConfig()));
            EditorGuard g;
            g.ed = PCManFM::ExplorerMenuEditor::showFor(nullptr);
            QVERIFY(g.ed);
            const QString bad = p(QStringLiteral("bad.json"));
            QVERIFY(touch(bad, "{ \"item\": [ { \"kind\": \"custom\" } ], \"oops\": }"));
            QVERIFY(!g.ed->importFile(bad));
            QDialog* win = nullptr;
            for(QWidget* w : QApplication::topLevelWidgets()) if(w->isVisible() && w->objectName() == QStringLiteral("menuEditorImportErrors")) win = qobject_cast<QDialog*>(w);
            QVERIFY2(win, "the refusal window did not open");
            auto* fd = qobject_cast<ExplorerFramedDialog*>(win);
            QVERIFY2(fd, "the refusal window has no frame");
            QCOMPARE(fd->windowTitle(), QStringLiteral("Importação recusada"));
            QVERIFY(fd->chrome()->closeButton()->isVisible());
            QCoreApplication::processEvents();
            const QPixmap pm = fd->grab();
            const QRect frame = fd->visibleFrame();
            QStringList problems;
            auto check = [&](const QString& what, const QRect& r) {
                const Ink i = inkOf(pm, r);
                if(i.ratio < 4.5) problems << QStringLiteral("%1: %2 on %3 = %4:1").arg(what, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2);
            };
            check(QStringLiteral("title"), QRect(frame.left() + 10, frame.top() + 6, 150, 18));
            for(QLabel* l : fd->findChildren<QLabel*>()) if(l->isVisible() && !l->text().isEmpty()) check(QStringLiteral("label"), rectIn(fd, l));
            check(QStringLiteral("error list"), rectIn(fd, fd->findChild<QPlainTextEdit*>()).adjusted(8, 8, -24, -8));
            for(QPushButton* b : fd->findChildren<QPushButton*>()) check(QStringLiteral("button"), rectIn(fd, b).adjusted(5, 5, -5, -5));
            QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
            save(pm, QStringLiteral("import-refused-") + (dark ? QStringLiteral("dark") : QStringLiteral("light")));
            QPointer<QDialog> guard(win);
            QTest::keyClick(win, Qt::Key_Escape);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QVERIFY(!guard);
        }
    }

    // =================================================================== text fit =================================================================
    void textFitMatrix() {
        QStringList problems;
        int checked = 0;
        auto audit = [&](const QString& name, QWidget* w) {
            TextFit::Audit a(name);
            a.run(w);
            for(const auto& i : a.issues()) problems << i.str();
            checked += a.checked();
        };
        for(int variant = 0; variant < 4; ++variant) {
            const bool dark = variant & 1;
            const bool setDefault = variant & 2;   // "Definir padrão" with the type named in the heading and a generic type (locked)
            QApplication::setPalette(appPalette(dark));
            const auto mode = setDefault ? ExplorerAppChooser::Mode::SetDefault : ExplorerAppChooser::Mode::AlwaysOrOnce;
            ExplorerAppChooser c(nullptr, setDefault ? ExplorerChooser::headingFor(mode, QStringLiteral("zzz"), false, QStringLiteral("Documento de dados binários arbitrários de um tipo muito comprido"))
                                                     : ExplorerChooser::headingFor(mode, QStringLiteral("extensao-muito-comprida-zzz"), false),
                                 mode, dark);
            if(setDefault) c.setAssociationNote(QStringLiteral("Este arquivo é de um tipo genérico (Dados binários): escolher um aplicativo padrão mudaria o aplicativo de todos os arquivos desse tipo."), true);
            QList<ExplorerAppChooser::Entry> apps;
            for(int i = 0; i < 6; ++i) apps.push_back({QStringLiteral("Aplicativo de nome muito comprido número %1 para o seletor de aplicativos do sistema").arg(i), QIcon(), {}});
            c.setApps(apps);
            c.setMoreProvider([] { return QList<ExplorerAppChooser::Entry>(); });
            c.setBrowseProvider([] { return ExplorerAppChooser::Entry(); });
            QVERIFY(show(&c).isEmpty());
            audit(QStringLiteral("chooser(dark=%1, setDefault=%2)").arg(dark).arg(setDefault), &c);
            const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
            if(c.width() > avail.width() || c.height() > avail.height()) problems << QStringLiteral("chooser larger than the screen");
        }
        for(bool set : {true, false}) {
            QVERIFY(driveModal([&](QWidget* m) { audit(QStringLiteral("attributes(%1)").arg(set), m); }, [&] { prompts().recursiveChoice(nullptr, set); }));
        }
        {   // the editor's import windows
            ExplorerMenuStore::setFilePathOverride(p(QStringLiteral("menu-textfit/context-menu.json")));
            QVERIFY(ExplorerMenuStore::setCurrent(EMC::defaultConfig()));
            EditorGuard g;
            g.ed = PCManFM::ExplorerMenuEditor::showFor(nullptr);
            QVERIFY(g.ed);
            const QString file = p(QStringLiteral("import-textfit.json"));
            QVERIFY(touch(file, EMC::toJson(importSeed(p(QStringLiteral("marker-textfit"))))));
            auto* review = g.ed->importFile(file);
            QVERIFY(review);
            QVERIFY(QTest::qWaitForWindowExposed(review));
            audit(QStringLiteral("import review"), review);
            review->reject();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        auto* d = openProps({p(QStringLiteral("ro.txt"))});
        d->show();
        selectTab(d, 1);
        QVERIFY(driveModal([&](QWidget* m) { audit(QStringLiteral("permissions"), m); }, [&] { d->findChild<QPushButton*>(QStringLiteral("propsEditPermissions"))->click(); }));
        delete d;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY(checked > 10);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    for(auto [k, v] : {std::pair{"HOME", "home"}, {"XDG_CONFIG_HOME", "config"}, {"XDG_DATA_HOME", "data"}, {"XDG_CACHE_HOME", "cache"},
                       {"XDG_STATE_HOME", "state"}, {"XDG_RUNTIME_DIR", "runtime"}}) {
        const auto d = isolated.filePath(QString::fromLatin1(v));
        if(!QDir().mkpath(d)) return 2;
        qputenv(k, d.toUtf8());
    }
    QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    // Two text/plain handlers so the chooser has something to list (GIO reads mimeinfo.cache).
    const QString apps = isolated.filePath(QStringLiteral("data/applications"));
    QDir().mkpath(apps);
    touch(apps + QStringLiteral("/dialogs-fake-a.desktop"), "[Desktop Entry]\nType=Application\nName=Editor A de Teste\nExec=true %f\nMimeType=text/plain;\n");
    touch(apps + QStringLiteral("/dialogs-fake-b.desktop"), "[Desktop Entry]\nType=Application\nName=Editor B de Teste\nExec=true %f\nMimeType=text/plain;\n");
    touch(apps + QStringLiteral("/mimeinfo.cache"), "[MIME Cache]\ntext/plain=dialogs-fake-a.desktop;dialogs-fake-b.desktop;\n");
    qputenv("XDG_DATA_DIRS", isolated.filePath(QStringLiteral("data")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=" + isolated.filePath(QStringLiteral("no-bus")).toUtf8()));
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    if(!qEnvironmentVariable("QT_QPA_PLATFORM").startsWith(QLatin1String("offscreen"))) qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("EXPLORER_ICON_SET");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qunsetenv("LANGUAGE");
    qunsetenv("EXPLORER_MSGBOX_SKIN");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.settings().load(QStringLiteral("dialogs-test"));
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    DialogsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_dialogs.moc"
