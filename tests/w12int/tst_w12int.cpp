// SPDX-License-Identifier: GPL-2.0-or-later
// Integration of wave 12: the boxes of L2 / L3 / L4 (engine L1: ExplorerMessageBox) and the framed dialogs of L8 (ExplorerFramedDialog) live next to
// the generic-dialog filter of L5 (ExplorerDialogSkin) and the transient-popup filter of L7, all installed by Application::init() as in the app.
//   * no double frame: none of those windows is dressed by ExplorerDialogSkin, each has exactly ONE ExplorerDialogChrome, and a plain QMessageBox
//     is left to the L1 filter (the skin says so);
//   * contrast >= 4.5:1 measured on pixels with the REAL style sheet of the app (light and dark) in the new boxes.
#include "application.h"
#include "explorerchrome.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerfileprompts.h"
#include "explorerframeddialog.h"
#include "explorermessagebox.h"
#include "explorerneterrors.h"
#include "explorerrenameprompts.h"
#include "settings.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractButton>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QtTest>
#include <gio/gio.h>
#include <cmath>
#include <memory>

using namespace PCManFM;
namespace NE = PCManFM::ExplorerNetErrors;
namespace ER = ExplorerRename;

namespace {
double linear(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor& c) { return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue()); }
double contrastOf(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
struct Ink { QColor bg, fg; double ratio = 0; };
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
QPalette appPalette(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3), text = dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black);
    const QColor base = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white), button = dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text); p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, base);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, button); p.setColor(QPalette::ButtonText, text); p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Link, dark ? QColor(0x60, 0xcd, 0xff) : QColor(0, 0x67, 0xb8));
    return p;
}

struct Named { QString name; std::unique_ptr<ExplorerMessageBox> box; };

// One box of every new family: L2 (move to Recycle Bin with facts, permanent delete of several, empty the Recycle Bin), L3 (extension change, name taken,
// merge, in use, access denied), L4 (not found, no permission, eject in use).
std::vector<Named> newBoxes(QWidget* owner) {
    std::vector<Named> out;
    auto add = [&](const QString& n, ExplorerMessageBox* b) { out.push_back({n, std::unique_ptr<ExplorerMessageBox>(b)}); };
    const qreal dpr = owner->devicePixelRatioF();
    using FP = ExplorerFilePrompts;
    FP::Facts facts;
    facts.valid = true; facts.name = QStringLiteral("relatorio.txt"); facts.size = 12345; facts.modified = 1700000000; facts.created = 1690000000;
    const FP::Plan plans[] = {FP::plan(FP::Kind::MoveToTrash, 1, facts), FP::plan(FP::Kind::DeletePermanently, 7, {}), FP::plan(FP::Kind::EmptyTrash, -1, {})};
    const char* planNames[] = {"l2-trash-one", "l2-delete-many", "l2-empty-trash"};
    for(int i = 0; i < 3; ++i) {
        auto* b = new ExplorerMessageBox(owner);
        FP::configure(*b, plans[i], dpr);
        add(QString::fromLatin1(planNames[i]), b);
    }
    ER::FileFacts a, m;
    a.name = QStringLiteral("a.txt"); a.type = QStringLiteral("Documento de Texto"); a.size = 10; a.created = QStringLiteral("01/01/2026 10:00"); a.modified = a.created;
    m = a; m.name = QStringLiteral("docs"); m.isDir = true;
    add(QStringLiteral("l3-extension"), ER::extensionChangeBox(owner).release());
    add(QStringLiteral("l3-exists"), ER::renameExistsBox(owner, QStringLiteral("a.txt"), QStringLiteral("a (2).txt"), false, false).release());
    add(QStringLiteral("l3-merge"), ER::mergeFolderBox(owner, m, m).release());
    add(QStringLiteral("l3-inuse"), ER::inUseBox(owner, a, QStringLiteral("editor")).release());
    add(QStringLiteral("l3-denied"), ER::accessDeniedBox(owner, a, false).release());
    NE::Input in;
    in.operation = NE::Operation::Navigate; in.code = G_IO_ERROR_NOT_FOUND; in.typedText = QStringLiteral("c:\\naoexiste"); in.location = QStringLiteral("/naoexiste"); in.name = QStringLiteral("naoexiste");
    add(QStringLiteral("l4-notfound"), NE::createBox(NE::boxFor(in), owner));
    in.code = G_IO_ERROR_PERMISSION_DENIED; in.typedText.clear(); in.location = QStringLiteral("/home/u/semacesso"); in.name = QStringLiteral("semacesso");
    add(QStringLiteral("l4-denied"), NE::createBox(NE::boxFor(in), owner));
    in.operation = NE::Operation::Eject; in.code = G_IO_ERROR_BUSY; in.name = QStringLiteral("USB");
    add(QStringLiteral("l4-eject"), NE::createBox(NE::boxFor(in), owner));
    return out;
}
}

class W12IntTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() {
        qputenv("EXPLORER_DIALOG_SHADOW", "0");
        QVERIFY(ExplorerDialogSkin::enabled());          // L5 filter active (Application::init)
        QVERIFY(ExplorerMessageBoxFilter::enabled());    // L1 filter active
    }

    // (i) the boxes of L2 / L3 / L4: one frame, the one of the L1 engine; the L5 filter leaves them alone.
    void newBoxesAreNotDressedTwice() {
        QWidget owner;
        owner.show();
        auto boxes = newBoxes(&owner);
        QVERIFY(boxes.size() >= 11);
        for(auto& n : boxes) {
            ExplorerMessageBox* b = n.box.get();
            QVERIFY2(b, qPrintable(n.name));
            b->show();
            QVERIFY2(QTest::qWaitForWindowExposed(b), qPrintable(n.name));
            QVERIFY2(!qobject_cast<QMessageBox*>(b), qPrintable(n.name));
            QVERIFY2(!ExplorerDialogSkin::isDressed(b), qPrintable(n.name + QStringLiteral(": dressed by the L5 filter too")));
            QVERIFY2(!ExplorerDialogSkin::chromeOf(b), qPrintable(n.name));
            QCOMPARE(b->findChildren<ExplorerDialogChrome*>().size() + (qobject_cast<ExplorerDialogChrome*>(b) ? 1 : 0), 1);
            QVERIFY2(b->windowFlags() & Qt::FramelessWindowHint, qPrintable(n.name));
            QVERIFY2(b->panel() && b->panel()->chrome(), qPrintable(n.name));
            b->hide();
        }
    }

    // L8's own frame (ExplorerFramedDialog: Properties sub-dialogs, application chooser, menu editor) is not dressed by L5 either, and a plain
    // QMessageBox (what libfm / Qt statics build) belongs to the L1 filter only.
    void framedDialogsAndQMessageBoxHaveOneFrame() {
        ExplorerFramedDialog dlg(nullptr, QStringLiteral("Permissões"), ExplorerFramedDialog::classicTheme());
        auto* lay = new QVBoxLayout(dlg.client());
        lay->addWidget(new QLabel(QStringLiteral("Conteúdo")));
        lay->addWidget(new QPushButton(QStringLiteral("OK")));
        dlg.fitToLayout(300);
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        QVERIFY(!ExplorerDialogSkin::isDressed(&dlg));
        QCOMPARE(dlg.findChildren<ExplorerDialogChrome*>().size(), 1);
        dlg.hide();

        QMessageBox mb(QMessageBox::Question, QStringLiteral("Excluir"), QStringLiteral("Texto"), QMessageBox::Yes | QMessageBox::No);
        mb.show();
        QVERIFY(QTest::qWaitForWindowExposed(&mb));
        QVERIFY(!ExplorerDialogSkin::isDressed(&mb));
        QVERIFY(ExplorerDialogSkin::notDressedReason(&mb).contains(QStringLiteral("QMessageBox")));
        QCOMPARE(mb.findChildren<ExplorerDialogChrome*>().size(), 1);   // dressed once, by the L1 filter
        mb.hide();

        // a generic dialog is still dressed (once) next to them
        QDialog generic;
        auto* gl = new QVBoxLayout(&generic);
        gl->addWidget(new QLabel(QStringLiteral("Texto")));
        generic.show();
        QVERIFY(QTest::qWaitForWindowExposed(&generic));
        QVERIFY(ExplorerDialogSkin::isDressed(&generic));
        generic.hide();
    }

    // (iii) contrast >= 4.5:1 on pixels with the real style sheet of the app, light and dark, in every new box.
    void newBoxesAreLegibleInLightAndDarkApps() {
        const QPalette old = QApplication::palette();
        QStringList problems;
        int measured = 0;
        for(bool dark : {true, false}) {
            QApplication::setPalette(appPalette(dark));
            QWidget owner;
            owner.setStyleSheet(explorerStyleSheet(dark));   // `QWidget { color: ... }` cascades into the child windows: the lesson of L1
            owner.show();
            auto boxes = newBoxes(&owner);
            for(auto& n : boxes) {
                ExplorerMessageBox* b = n.box.get();
                b->show();
                if(!QTest::qWaitForWindowExposed(b)) { problems << n.name + QStringLiteral(": not exposed"); continue; }
                QCoreApplication::processEvents();
                auto* panel = b->panel();
                const QPixmap pm = b->grab();
                const QString tag = QStringLiteral("%1 app=%2").arg(n.name, dark ? QStringLiteral("dark") : QStringLiteral("light"));
                auto text = [&](const QString& what, const QRect& r, double min) {
                    const Ink i = inkOf(pm, r);
                    ++measured;
                    if(i.ratio < min) problems << QStringLiteral("%1 %2: %3 on %4 = %5:1 < %6").arg(tag, what, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2).arg(min);
                };
                text(QStringLiteral("text"), panel->textLabel()->geometry(), 4.5);
                if(panel->informativeLabel()->isVisibleTo(panel)) text(QStringLiteral("informative"), panel->informativeLabel()->geometry(), 4.5);
                for(QLabel* l : panel->dataLabels()) text(QStringLiteral("detail"), l->geometry(), 4.5);
                const QRect fr = panel->frameRect();
                text(QStringLiteral("title"), QRect(fr.x() + 8, fr.y() + 6, 80, 18), 4.5);
                for(QAbstractButton* btn : panel->buttons()) text(QStringLiteral("button \"%1\"").arg(btn->text()), btn->geometry().adjusted(5, 5, -5, -5), 4.5);
                b->hide();
            }
        }
        QApplication::setPalette(old);
        QVERIFY(measured > 60);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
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
    qunsetenv("EXPLORER_DIALOG_SKIN");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("w12int-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    W12IntTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_w12int.moc"
