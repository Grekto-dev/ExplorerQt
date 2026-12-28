// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Windows 11 delete / Recycle Bin confirmations (batch L2, pcmanfm/explorerfileprompts.*): the texts and the geometry measured in M-B, and above
// all the SAFETY policy -- nothing is deleted without an explicit "Sim"; No / Esc / X / Alt+F4 / a cancelled box never reach libfm; Enter and
// Space typed before the box is up cannot confirm (400 ms input shield); the ConfirmDelete / ConfirmTrash settings are honoured.
// The default button is "Não" (safe, focus and Enter) unless the user turns on ConfirmDeleteYesDefault ("Sim" as the default, as measured in
// Windows): both states are driven through the real settings, read again at every box (message-boxes.md §11.4).
// DPR comes from QT_SCALE_FACTOR, the font scale from TEXTFIT_FONT_SCALE (CTest matrix); captures go to $FILEPROMPTS_SHOTS when it is set.
#include "application.h"
#include "../common/ownbin.h"
#include "explorerfileprompts.h"
#include "explorermessagebox.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "tabpage.h"
#include "textfit.h"
#include "explorerdialogchrome.h"
#include "explorerchrome.h"
#include "explorerconflictdialog.h"
#include "explorerspeedgraph.h"
#include "explorertransferdialog.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/proxyfoldermodel.h>

#include <QAbstractButton>
#include <QCheckBox>
#include <QPointer>
#include <QProgressBar>
#include <QSettings>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QScreen>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <QWindow>
#include <QtTest>
#include <gio/gio.h>
#include <functional>
#include <sys/stat.h>
#include <memory>

using namespace PCManFM;
using Prompts = ExplorerFilePrompts;
using Kind = Prompts::Kind;

namespace {

// The GVfs trash daemon of the session sees the XDG_DATA_HOME it was started with, not the one main() sets: the real-bin test only runs when the
// session was ALREADY private (a CTest shard with its own HOME / XDG_DATA_HOME and dbus: they are siblings, the data dir is not under $HOME/.local).
bool g_privateSession = false;

Fm::FilePath fp(const QString& path) { return Fm::FilePath::fromLocalPath(path.toUtf8().constData()); }

bool writeFile(const QString& path, int bytes = 1914) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write(QByteArray(bytes, 'x'));
    return true;
}

// What an open prompt looks like from outside.
struct Seen {
    bool seen = false;
    QString title, text;
    QStringList dataLines;
    int defaultId = 0;
    bool defaultHasFocus = false;
    QSize visible;
    bool stillOpenAfterEarlyKeys = false;
};

ExplorerMessageBox* promptBox() { return qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget()); }

// Runs `act` once, the first time a prompt is up (polled from the event loop that exec() runs), with the box and the time since it appeared.
class Driver {
public:
    explicit Driver(std::function<void(ExplorerMessageBox*)> act) : act_(std::move(act)) {
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [this] {
            if(done_) return;
            if(ExplorerMessageBox* box = promptBox()) {
                done_ = true;
                seen_ = true;
                act_(box);
                // a driver that left the box open must not hang the suite
                if(auto* still = promptBox(); still == box) { stuck_ = true; box->close(); }
            } else if(++ticks_ > 600) {   // 12 s
                done_ = true;
                if(QWidget* m = QApplication::activeModalWidget()) m->close();
            }
        });
        timer_.start(20);
    }
    bool seen() const { return seen_; }
    bool stuck() const { return stuck_; }
private:
    std::function<void(ExplorerMessageBox*)> act_;
    QTimer timer_;
    bool done_ = false, seen_ = false, stuck_ = false;
    int ticks_ = 0;
};

void tapKey(ExplorerMessageBox* box, Qt::Key k, Qt::KeyboardModifiers mod = Qt::NoModifier) {
    QWidget* target = box->focusWidget() ? box->focusWidget() : box;
    QTest::keyClick(target, k, mod);
}

QString dumpLines(const Prompts::Plan& p) { return p.dataLines.join(QStringLiteral(" | ")); }

QImage grabImage(QWidget* w) { return w->grab().toImage().convertToFormat(QImage::Format_ARGB32); }
QColor pixelAt(const QPixmap& pm, qreal x, qreal y) {
    const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    const qreal dpr = pm.devicePixelRatio();
    return QColor::fromRgba(img.pixel(qBound(0, int(x * dpr), img.width() - 1), qBound(0, int(y * dpr), img.height() - 1)));
}
bool near(const QColor& a, const QColor& b, int tol = 6) {
    return std::abs(a.red() - b.red()) <= tol && std::abs(a.green() - b.green()) <= tol && std::abs(a.blue() - b.blue()) <= tol;
}

// ---- legibility measured on pixels (WCAG contrast ratio) ----------------------------------------------------------------------------
double linearOf(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminanceOf(const QColor& c) { return 0.2126 * linearOf(c.red()) + 0.7152 * linearOf(c.green()) + 0.0722 * linearOf(c.blue()); }
double contrastOf(const QColor& a, const QColor& b) {
    const double x = luminanceOf(a), y = luminanceOf(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
// The background of a logical rect of a grab (its commonest colour) and the ink on it (the pixel farthest from the background).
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
QPalette appPaletteOf(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3), text = dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black);
    const QColor base = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white), button = dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text); p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, base);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, button); p.setColor(QPalette::ButtonText, text); p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Link, dark ? QColor(0x60, 0xcd, 0xff) : QColor(0, 0x67, 0xb8));
    return p;
}
GError* gioError(int code, const char* message) { return g_error_new_literal(G_IO_ERROR, code, message); }

// A Recycle Bin operation on `list` with its real progress window (never run: the tests hand it the errors and the end).
struct TrashRun {
    Fm::FileOperation op;
    std::unique_ptr<ExplorerTransferDialog> d;
    explicit TrashRun(const Fm::FilePathList& list) : op(Fm::FileOperation::Trash, list), d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op))) { d->setSourceFiles(list); }
    Fm::Job::ErrorAction error(int code, Fm::Job::ErrorSeverity severity = Fm::Job::ErrorSeverity::MODERATE) {
        GError* err = gioError(code, "scripted");
        const auto action = d->error(err, severity);
        g_error_free(err);
        return action;
    }
    // "muito grande para a Lixeira" for the item: answers Yes in the real box.
    bool answerSim() {
        Driver drv([](ExplorerMessageBox* b) { QTest::qWait(450); b->button(QMessageBox::Yes)->click(); });
        const auto action = error(G_IO_ERROR_NO_SPACE);
        return drv.seen() && action == Fm::Job::ErrorAction::CONTINUE;
    }
    // The end of the operation as libfm does it: the window goes first (onJobFinish), then finished(). `box` is driven while the app answers.
    void finish(bool windowGoesFirst, std::function<void(ExplorerMessageBox*)> box = {}) {
        if(windowGoesFirst) d.reset();
        Driver drv(box ? std::move(box) : [](ExplorerMessageBox* b) { b->close(); });
        Q_EMIT op.finished();
        QTest::qWait(box ? 400 : 100);
    }
};

}  // namespace

class FilePromptsTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    QList<QPair<Kind, QStringList>> ops_;
    QTranslator translator_, ptTranslator_;   // en (installed by the tests that ask for English) and the pt-BR catalogue the file-type names come from

    // One catalogue at a time, like the app (the English one has no entry for the English source strings of the file-type names, so a pt-BR
    // catalogue left under it would answer for them).
    void useEnglish(bool english) {
        QCoreApplication::removeTranslator(&translator_);
        QCoreApplication::removeTranslator(&ptTranslator_);
        QCoreApplication::installTranslator(english ? &translator_ : &ptTranslator_);
    }
    // The user's option "Usar Sim como botão padrão" (off = the app default); read by the next box, no restart.
    static void yesDefault(bool on) { static_cast<Application*>(qApp)->settings().setConfirmDeleteYesDefault(on); }
    void resetHook() {
        ops_.clear();
        Prompts::setCanTrashHook([](const Fm::FilePath&) { return true; });   // these tests are about the box, not about the file system of the scratch dir (w13-del: tests/delpaths)
        Prompts::setOperationHook([this](Kind k, const Fm::FilePathList& paths) {
            QStringList l;
            for(const auto& p : paths) l << QString::fromUtf8(p.toString().get());
            ops_.append({k, l});
        });
    }
    // A file of 1,87 KB modified "now" (the facts the Windows box shows).
    QString makeFile(const QString& name = QStringLiteral("documento.txt")) {
        const QString path = root_.filePath(name);
        [&] { QVERIFY(writeFile(path)); }();
        return path;
    }
    // Opens the prompt of `kind` for `paths` through the real call; `act` drives the box. Returns what the call returned.
    bool run(Kind kind, const Fm::FilePathList& paths, std::function<void(ExplorerMessageBox*)> act, bool* seenOut = nullptr) {
        Driver d(std::move(act));
        Fm::FileOperation* op = kind == Kind::MoveToTrash ? Prompts::trashFiles(paths, true) : Prompts::deleteFiles(paths, true);
        Q_UNUSED(op);
        if(seenOut) *seenOut = d.seen();
        return !ops_.isEmpty();
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        QVERIFY2(translator_.load(QStringLiteral("pcmanfm-qt_en"), QStringLiteral(EXPLORER_QM_DIR)), "pcmanfm-qt_en.qm not built");
        QVERIFY2(ptTranslator_.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)), "pcmanfm-qt_pt_BR.qm not built");
        QVERIFY(QCoreApplication::installTranslator(&ptTranslator_));      // like the app of a pt-BR user ("Documento de Texto")
    }
    void cleanupTestCase() { yesDefault(false); QCoreApplication::removeTranslator(&ptTranslator_); }
    void init() { yesDefault(false); resetHook(); Prompts::setAppearance(ExplorerMessageBoxSpec::Appearance::FollowApp); }
    void cleanup() { yesDefault(false); Prompts::setOperationHook({}); Prompts::setCanTrashHook({}); if(QWidget* m = QApplication::activeModalWidget()) m->close(); }

    // ---- texts (M-B RESUMO.md, pt-BR) ---------------------------------------------------------------------------------------------
    void plansMatchTheMeasuredTexts() {
        Prompts::Facts file; file.valid = true; file.name = QStringLiteral("documento.txt"); file.size = 1917;
        file.modified = QDateTime(QDate(2026, 11, 25), QTime(22, 46)).toSecsSinceEpoch();
        Prompts::Facts dir; dir.valid = true; dir.isDir = true; dir.name = QStringLiteral("Pasta com conteudo");
        dir.created = QDateTime(QDate(2026, 11, 25), QTime(22, 50)).toSecsSinceEpoch();
        Prompts::Facts bin = file; bin.originalPath = QStringLiteral("/home/pedro/Documentos/documento.txt");

        auto p = Prompts::plan(Kind::MoveToTrash, 1, file);
        QCOMPARE(p.title, QStringLiteral("Excluir Arquivo"));
        QCOMPARE(p.text, QStringLiteral("Tem certeza de que deseja mover este arquivo para a Lixeira?"));
        QCOMPARE(p.dataLines, (QStringList{QStringLiteral("documento.txt"), QStringLiteral("Tipo: Documento de Texto"), QStringLiteral("Tamanho: 1,87 KB"),
                                           QStringLiteral("Data de modificação: 25/11/2026 22:46")}));
        QCOMPARE(p.icon, Prompts::IconKind::RecycleBin);
        p = Prompts::plan(Kind::MoveToTrash, 1, dir);
        QCOMPARE(p.title, QStringLiteral("Excluir Pasta"));
        QCOMPARE(p.text, QStringLiteral("Tem certeza de que deseja mover esta pasta para a Lixeira?"));
        QCOMPARE(p.dataLines, (QStringList{QStringLiteral("Pasta com conteudo"), QStringLiteral("Data da criação: 25/11/2026 22:50")}));
        p = Prompts::plan(Kind::MoveToTrash, 3, {});
        QCOMPARE(p.title, QStringLiteral("Excluir Vários Arquivos"));
        QCOMPARE(p.text, QStringLiteral("Tem certeza de que deseja mover estes 3 itens para a Lixeira?"));
        QVERIFY(p.dataLines.isEmpty());
        QCOMPARE(p.icon, Prompts::IconKind::RecycleBin);

        p = Prompts::plan(Kind::DeletePermanently, 1, file);
        QCOMPARE(p.title, QStringLiteral("Excluir Arquivo"));
        QCOMPARE(p.text, QStringLiteral("Tem certeza de que deseja excluir este arquivo permanentemente?"));
        QCOMPARE(p.icon, Prompts::IconKind::FileX);
        p = Prompts::plan(Kind::DeletePermanently, 1, dir);
        QCOMPARE(p.title, QStringLiteral("Excluir Pasta"));
        QCOMPARE(p.text, QStringLiteral("Tem certeza de que deseja excluir a pasta permanentemente?"));
        QCOMPARE(p.icon, Prompts::IconKind::FolderX);
        p = Prompts::plan(Kind::DeletePermanently, 3, {});
        QCOMPARE(p.title, QStringLiteral("Excluir Vários Arquivos"));
        QCOMPARE(p.text, QStringLiteral("Tem certeza de que deseja excluir permanentemente estes 3 itens?"));
        QCOMPARE(p.icon, Prompts::IconKind::Warning);

        // the Recycle Bin: one item shows its original location in the next two lines, several items are only counted
        p = Prompts::plan(Kind::EmptyTrash, 1, bin);
        QCOMPARE(p.title, QStringLiteral("Excluir Arquivo"));
        QCOMPARE(p.text, QStringLiteral("Tem certeza de que deseja excluir este arquivo permanentemente?"));
        QCOMPARE(p.dataLines.size(), 6);
        QCOMPARE(p.dataLines.at(4), QStringLiteral("Local original:"));
        QCOMPARE(p.dataLines.at(5), QStringLiteral("/home/pedro/Documentos/documento.txt"));
        for(int n : {3, 50}) {
            p = Prompts::plan(Kind::EmptyTrash, n, {});
            QCOMPARE(p.title, QStringLiteral("Excluir Vários Arquivos"));
            QCOMPARE(p.text, QStringLiteral("Tem certeza de que deseja excluir permanentemente estes %1 itens?").arg(n));
            QVERIFY(p.dataLines.isEmpty());
            QCOMPARE(p.icon, Prompts::IconKind::Warning);
        }
        // a folder whose file system keeps no creation date: the modification date, under its own name (never a wrong label)
        dir.created = 0; dir.modified = QDateTime(QDate(2026, 11, 25), QTime(22, 51)).toSecsSinceEpoch();
        QCOMPARE(Prompts::plan(Kind::MoveToTrash, 1, dir).dataLines.at(1), QStringLiteral("Data de modificação: 25/11/2026 22:51"));
        // properties not read in time: the box still names the item
        Prompts::Facts unknown; unknown.name = QStringLiteral("x.bin");
        p = Prompts::plan(Kind::MoveToTrash, 1, unknown);
        QCOMPARE(p.dataLines, QStringList{QStringLiteral("x.bin")});
    }

    // (N4) the Recycle Bin could not be verified: the same permanent-deletion box, with a text that says what happened (No stays the default)
    void theUncertainPlanSaysTheLixeiraCouldNotBeVerified() {
        Prompts::Facts file; file.valid = true; file.name = QStringLiteral("documento.txt"); file.size = 1917;
        Prompts::Facts dir; dir.valid = true; dir.isDir = true; dir.name = QStringLiteral("Pasta");
        auto p = Prompts::plan(Kind::DeletePermanently, 1, file, true);
        QVERIFY(p.uncertain);
        QCOMPARE(p.title, QStringLiteral("Excluir Arquivo"));
        QCOMPARE(p.text, QStringLiteral("Não foi possível verificar se este arquivo pode ir para a Lixeira. Tem certeza de que deseja excluí-lo permanentemente?"));
        QCOMPARE(p.icon, Prompts::IconKind::FileX);
        QCOMPARE(p.dataLines.value(0), QStringLiteral("documento.txt"));
        p = Prompts::plan(Kind::DeletePermanently, 1, dir, true);
        QCOMPARE(p.text, QStringLiteral("Não foi possível verificar se esta pasta pode ir para a Lixeira. Tem certeza de que deseja excluí-la permanentemente?"));
        QCOMPARE(p.icon, Prompts::IconKind::FolderX);
        p = Prompts::plan(Kind::DeletePermanently, 3, {}, true);
        QCOMPARE(p.title, QStringLiteral("Excluir Vários Arquivos"));
        QCOMPARE(p.text, QStringLiteral("Não foi possível verificar se estes 3 itens podem ir para a Lixeira. Tem certeza de que deseja excluí-los permanentemente?"));
        QCOMPARE(p.icon, Prompts::IconKind::Warning);
        // the flag means nothing for the other kinds and is off by default
        QVERIFY(!Prompts::plan(Kind::DeletePermanently, 1, file).uncertain);
        QVERIFY(!Prompts::plan(Kind::MoveToTrash, 1, file, true).uncertain);
        QVERIFY(!Prompts::plan(Kind::EmptyTrash, 3, {}, true).uncertain);
        QCOMPARE(Prompts::plan(Kind::EmptyTrash, 3, {}, true).text, QStringLiteral("Tem certeza de que deseja excluir permanentemente estes 3 itens?"));
        // the box built from it: No is the default (focus and Enter), Esc answers No
        ExplorerMessageBox box;
        Prompts::configure(box, Prompts::plan(Kind::DeletePermanently, 1, file, true), 1.0);
        box.ensureBuilt();
        QCOMPARE(box.spec().defaultId, int(QMessageBox::No));
        QCOMPARE(box.spec().escapeId, int(QMessageBox::No));
    }

    void englishTextsFollowWindowsAndLeaveNoPortuguese() {
        useEnglish(true);
        const auto remove = qScopeGuard([&] { useEnglish(false); });
        Prompts::Facts file; file.valid = true; file.name = QStringLiteral("documento.txt"); file.size = 1914; file.modified = 1795000000;
        file.originalPath = QStringLiteral("/home/a/b.txt");
        Prompts::Facts dir; dir.valid = true; dir.isDir = true; dir.name = QStringLiteral("d"); dir.created = 1795000000;
        QStringList all;
        const auto add = [&](const Prompts::Plan& p) { all << p.title << p.text << p.dataLines; };
        add(Prompts::plan(Kind::MoveToTrash, 1, file)); add(Prompts::plan(Kind::MoveToTrash, 1, dir)); add(Prompts::plan(Kind::MoveToTrash, 3, {}));
        add(Prompts::plan(Kind::DeletePermanently, 1, file)); add(Prompts::plan(Kind::DeletePermanently, 1, dir)); add(Prompts::plan(Kind::DeletePermanently, 3, {}));
        add(Prompts::plan(Kind::EmptyTrash, 1, file)); add(Prompts::plan(Kind::EmptyTrash, 50, {})); add(Prompts::plan(Kind::EmptyTrash, -1, {}));
        add(Prompts::plan(Kind::DeletePermanently, 1, file, true)); add(Prompts::plan(Kind::DeletePermanently, 1, dir, true)); add(Prompts::plan(Kind::DeletePermanently, 3, {}, true));
        QCOMPARE(Prompts::plan(Kind::DeletePermanently, 1, file, true).text, QStringLiteral("Couldn't verify that this file can be moved to the Recycle Bin. Are you sure you want to permanently delete it?"));
        QCOMPARE(Prompts::plan(Kind::DeletePermanently, 1, dir, true).text, QStringLiteral("Couldn't verify that this folder can be moved to the Recycle Bin. Are you sure you want to permanently delete it?"));
        QCOMPARE(Prompts::plan(Kind::DeletePermanently, 3, {}, true).text, QStringLiteral("Couldn't verify that these 3 items can be moved to the Recycle Bin. Are you sure you want to permanently delete them?"));
        QCOMPARE(Prompts::plan(Kind::MoveToTrash, 1, file).title, QStringLiteral("Delete File"));
        QCOMPARE(Prompts::plan(Kind::MoveToTrash, 1, dir).title, QStringLiteral("Delete Folder"));
        QCOMPARE(Prompts::plan(Kind::MoveToTrash, 3, {}).title, QStringLiteral("Delete Multiple Items"));
        QCOMPARE(Prompts::plan(Kind::MoveToTrash, 1, file).text, QStringLiteral("Are you sure you want to move this file to the Recycle Bin?"));
        QCOMPARE(Prompts::plan(Kind::DeletePermanently, 1, dir).text, QStringLiteral("Are you sure you want to permanently delete this folder?"));
        QCOMPARE(Prompts::plan(Kind::EmptyTrash, 50, {}).text, QStringLiteral("Are you sure you want to permanently delete these 50 items?"));
        QCOMPARE(Prompts::plan(Kind::EmptyTrash, 1, file).dataLines.at(4), QStringLiteral("Original location:"));
        QVERIFY(Prompts::plan(Kind::MoveToTrash, 1, file).dataLines.at(1).startsWith(QStringLiteral("Type: ")));
        QVERIFY(Prompts::plan(Kind::MoveToTrash, 1, file).dataLines.at(2).startsWith(QStringLiteral("Size: ")));
        QVERIFY(Prompts::plan(Kind::MoveToTrash, 1, file).dataLines.at(3).startsWith(QStringLiteral("Date modified: ")));
        QVERIFY(Prompts::plan(Kind::MoveToTrash, 1, dir).dataLines.at(1).startsWith(QStringLiteral("Date created: ")));
        // buttons: the engine builds "&Yes" / "&No"
        ExplorerMessageBox box;
        Prompts::configure(box, Prompts::plan(Kind::MoveToTrash, 1, file), 1.0);
        box.ensureBuilt();
        QCOMPARE(box.button(QMessageBox::Yes)->text(), QStringLiteral("&Yes"));
        QCOMPARE(box.button(QMessageBox::No)->text(), QStringLiteral("&No"));
        static const QRegularExpression pt(QStringLiteral("Tem certeza|Excluir|Lixeira|Arquivo|Pasta|Tipo:|Tamanho:|Data d|Local original|permanentemente|itens"));
        for(const QString& s : all) QVERIFY2(!pt.match(s).hasMatch() && !s.contains(QRegularExpression(QStringLiteral("[À-ÿ]"))), qPrintable(s));
    }

    // ---- geometry (M-B): 482 x 182 / 212 / 111, buttons 89 x 26, thumbnail 60 x 60, light and dark, any DPR -------------------------
    void boxesHaveTheMeasuredGeometryInLightAndDark() {
        Prompts::Facts file; file.valid = true; file.name = QStringLiteral("documento.txt"); file.size = 1914; file.modified = 1795000000;
        Prompts::Facts dir; dir.valid = true; dir.isDir = true; dir.name = QStringLiteral("Pasta"); dir.created = 1795000000;
        Prompts::Facts bin = file; bin.originalPath = QStringLiteral("/home/pedro/Documentos/documento.txt");
        struct Case { const char* name; Prompts::Plan plan; int h; };
        const QList<Case> cases = {
            {"file", Prompts::plan(Kind::MoveToTrash, 1, file), 182},   {"folder", Prompts::plan(Kind::MoveToTrash, 1, dir), 182},
            {"3 items", Prompts::plan(Kind::MoveToTrash, 3, {}), 111},  {"perm file", Prompts::plan(Kind::DeletePermanently, 1, file), 182},
            {"perm folder", Prompts::plan(Kind::DeletePermanently, 1, dir), 182}, {"perm 3", Prompts::plan(Kind::DeletePermanently, 3, {}), 111},
            {"bin item", Prompts::plan(Kind::EmptyTrash, 1, bin), 212}, {"bin 50", Prompts::plan(Kind::EmptyTrash, 50, {}), 111},
        };
        for(const bool dark : {false, true}) {
            Prompts::setAppearance(dark ? ExplorerMessageBoxSpec::Appearance::Dark : ExplorerMessageBoxSpec::Appearance::Light);
            for(const Case& c : cases) {
                ExplorerMessageBox box;
                Prompts::configure(box, c.plan, qApp->devicePixelRatio());
                box.show();
                QVERIFY(QTest::qWaitForWindowExposed(&box));
                auto* p = box.panel();
                const QString what = QStringLiteral("%1 dark=%2").arg(QString::fromLatin1(c.name)).arg(dark);
                const QPoint o = p->frameRect().topLeft();
                QVERIFY2(p->visibleSize() == QSize(482, c.h), qPrintable(what + QStringLiteral(" %1x%2").arg(p->visibleSize().width()).arg(p->visibleSize().height())));
                QCOMPARE(p->iconRect(), QRect(o + QPoint(12, 42), QSize(37, 39)));
                QCOMPARE(p->buttons().size(), 2);
                QVERIFY2(p->buttons()[0]->geometry() == QRect(o + QPoint(276, c.h - 39), QSize(89, 26)), qPrintable(what));
                QVERIFY2(p->buttons()[1]->geometry() == QRect(o + QPoint(377, c.h - 39), QSize(89, 26)), qPrintable(what));
                QCOMPARE(p->idOf(p->buttons()[0]), int(QMessageBox::Yes));
                QCOMPARE(p->idOf(p->buttons()[1]), int(QMessageBox::No));
                const QColor body = dark ? QColor(0x2c, 0x2c, 0x2c) : QColor(0xf0, 0xf0, 0xf0);
                const QPixmap pm = box.grab();
                QVERIFY2(near(pixelAt(pm, o.x() + 8.5, o.y() + c.h - 5.5), body), qPrintable(what + QStringLiteral(" body colour")));
                if(!c.plan.dataLines.isEmpty()) {
                    QCOMPARE(p->dataLabels()[0]->x() - o.x(), 132);
                    QVERIFY2(p->dataRect().top() - o.y() == 68, qPrintable(what));
                }
                const int shownIcon = c.plan.icon == Prompts::IconKind::Warning ? 0 : 1;
                Q_UNUSED(shownIcon);
                QVERIFY2(!box.spec().iconPixmap.isNull() || c.plan.icon == Prompts::IconKind::Warning, qPrintable(what + QStringLiteral(" icon")));
            }
        }
    }
    // does the default (accent) outline show on this button? The border of the default button is msgDefaultBorder (a different colour from
    // the plain button border): look for it in the left columns of the button, at mid height.
    static bool hasDefaultOutline(const QPixmap& pm, QAbstractButton* b, const QColor& accent) {
        const QRect r = b->geometry();
        const qreal dpr = pm.devicePixelRatio();
        for(int dx = 0; dx < int(4 * dpr) + 2; ++dx)       // every DEVICE pixel of the first ~4 logical px
            if(near(pixelAt(pm, r.left() + (dx + 0.5) / dpr, r.center().y() + 0.5), accent, 10)) return true;
        return false;
    }
    void theDefaultButtonIsNaoUnlessTheOptionIsOnAndHasTheFocus() {
        QCOMPARE(Settings().confirmDeleteYesDefault(), false);            // a new configuration
        QCOMPARE(Prompts::yesIsDefault(), false);                          // so the app default is No
        for(const bool english : {false, true}) {
            useEnglish(english);
            const auto remove = qScopeGuard([&] { useEnglish(false); });
            for(const bool dark : {false, true}) {
                Prompts::setAppearance(dark ? ExplorerMessageBoxSpec::Appearance::Dark : ExplorerMessageBoxSpec::Appearance::Light);
                for(const bool yes : {false, true}) {
                    yesDefault(yes);
                    QCOMPARE(Prompts::yesIsDefault(), yes);
                    ExplorerMessageBox box;
                    Prompts::configure(box, Prompts::plan(Kind::DeletePermanently, 3, {}), qApp->devicePixelRatio());
                    box.show();
                    QVERIFY(QTest::qWaitForWindowExposed(&box));
                    QTest::qWait(30);
                    const QString what = QStringLiteral("english=%1 dark=%2 yes=%3").arg(english).arg(dark).arg(yes);
                    const int expected = yes ? int(QMessageBox::Yes) : int(QMessageBox::No), other = yes ? int(QMessageBox::No) : int(QMessageBox::Yes);
                    auto* panel = box.panel();
                    QVERIFY2(box.spec().resolvedDefaultId() == expected, qPrintable(what));
                    QVERIFY2(panel->defaultButton() == panel->buttonForId(expected), qPrintable(what));
                    QVERIFY2(box.focusWidget() == static_cast<QWidget*>(panel->buttonForId(expected)), qPrintable(what + QStringLiteral(" focus")));
                    QCOMPARE(box.spec().resolvedEscapeId(), int(QMessageBox::No));   // whatever the default: Esc / X = No
                    QVERIFY(panel->chrome()->closeEnabled());                         // the X exists and answers No
                    // the accent outline of the default button follows the ACTIVE default
                    const QPixmap pm = box.grab();
                    const QColor accent = dark ? QColor(255, 255, 255) : QColor(0, 120, 212);
                    QVERIFY2(hasDefaultOutline(pm, panel->buttonForId(expected), accent), qPrintable(what + QStringLiteral(" outline missing on the default")));
                    QVERIFY2(!hasDefaultOutline(pm, panel->buttonForId(other), accent), qPrintable(what + QStringLiteral(" outline on the other button")));
                }
            }
        }
    }
    void theOptionIsReadAtEveryBoxWithoutRestart() {
        const QString f = makeFile();
        QList<int> seen;
        const auto look = [&](ExplorerMessageBox* b) {
            seen << b->spec().resolvedDefaultId();
            QVERIFY(b->focusWidget() == static_cast<QWidget*>(b->panel()->defaultButton()));
            b->button(QMessageBox::No)->click();
        };
        run(Kind::MoveToTrash, {fp(f)}, look);
        yesDefault(true);                                   // the user ticks the option in the settings window; nothing is restarted
        run(Kind::MoveToTrash, {fp(f)}, look);
        run(Kind::DeletePermanently, {fp(f)}, look);
        yesDefault(false);
        run(Kind::DeletePermanently, {fp(f)}, look);
        QCOMPARE(seen, (QList<int>{int(QMessageBox::No), int(QMessageBox::Yes), int(QMessageBox::Yes), int(QMessageBox::No)}));
        QVERIFY(ops_.isEmpty());
    }

    // ---- the policy: nothing happens without an explicit Yes ----------------------------------------------------------------------
    void simIsTheOnlyAnswerThatReachesLibfm() {
        const QString f = makeFile();
        const Fm::FilePathList paths{fp(f)};
        // yesOff / yesOn: does libfm run when the option "Sim como padrão" is off (the default) / on?
        struct Way { const char* name; bool yesOff, yesOn; std::function<void(ExplorerMessageBox*)> act; };
        const auto afterShield = [] { QTest::qWait(450); };
        const QList<Way> ways = {
            {"Não (click)", false, false, [](ExplorerMessageBox* b) { b->button(QMessageBox::No)->click(); }},
            {"Esc", false, false, [](ExplorerMessageBox* b) { tapKey(b, Qt::Key_Escape); }},
            {"X (chrome)", false, false, [](ExplorerMessageBox* b) { QTest::mouseClick(b->panel()->chrome()->closeButton(), Qt::LeftButton); }},
            {"Alt+F4 (spontaneous close)", false, false, [](ExplorerMessageBox* b) { QVERIFY(b->windowHandle()); b->windowHandle()->close(); }},
            {"close() from code", false, false, [](ExplorerMessageBox* b) { b->close(); }},
            {"N (accelerator) after the shield", false, false, [=](ExplorerMessageBox* b) { afterShield(); tapKey(b, Qt::Key_N); }},
            {"Sim (click)", true, true, [](ExplorerMessageBox* b) { b->button(QMessageBox::Yes)->click(); }},
            {"S (accelerator) after the shield", true, true, [=](ExplorerMessageBox* b) { afterShield(); tapKey(b, Qt::Key_S); }},
            // the default button decides Enter and Space: No unless the option is on
            {"Enter after the shield", false, true, [=](ExplorerMessageBox* b) { afterShield(); tapKey(b, Qt::Key_Return); }},
            {"Enter (keypad) after the shield", false, true, [=](ExplorerMessageBox* b) { afterShield(); tapKey(b, Qt::Key_Enter); }},
            {"Space after the shield", false, true, [=](ExplorerMessageBox* b) { afterShield(); tapKey(b, Qt::Key_Space); }},
            // Tab moves to the OTHER button: Yes is then reached by Tab+Enter when it is not the default
            {"Tab, Enter after the shield", true, false, [=](ExplorerMessageBox* b) {
                 afterShield();
                 const QWidget* before = b->focusWidget();
                 tapKey(b, Qt::Key_Tab);
                 QVERIFY(b->focusWidget() && b->focusWidget() != before);
                 tapKey(b, Qt::Key_Return);
             }},
        };
        for(const bool yesOn : {false, true}) {
            yesDefault(yesOn);
            for(const Kind kind : {Kind::MoveToTrash, Kind::DeletePermanently})
                for(const Way& w : ways) {
                    ops_.clear();
                    bool seen = false;
                    const bool ran = run(kind, paths, w.act, &seen);
                    const bool want = yesOn ? w.yesOn : w.yesOff;
                    const QString what = QStringLiteral("%1 (option %2)").arg(QString::fromLatin1(w.name), yesOn ? QStringLiteral("on") : QStringLiteral("off"));
                    QVERIFY2(seen, qPrintable(what));
                    QVERIFY2(ran == want, qPrintable(QStringLiteral("%1: libfm %2 called").arg(what, ran ? QStringLiteral("WAS") : QStringLiteral("was not"))));
                    if(want) {
                        QCOMPARE(ops_.size(), 1);
                        QCOMPARE(ops_[0].first, kind);
                        QCOMPARE(ops_[0].second, QStringList{f});
                    }
                    QVERIFY(QFileInfo::exists(f));       // the hook replaced libfm: the file is untouched either way
                }
        }
    }
    void enterOrSpaceTypedBeforeTheBoxIsUpDoNotConfirm() {      // the shield holds with the option off AND on
        const QString f = makeFile();
        for(const bool yesOn : {false, true}) {
        yesDefault(yesOn);
        for(const Kind kind : {Kind::MoveToTrash, Kind::DeletePermanently}) {
            ops_.clear();
            Seen s;
            const bool ran = run(kind, {fp(f)}, [&](ExplorerMessageBox* b) {
                // the user pressed Delete and, before the box was there, Enter / Space / Alt+S for the window that was: all of them arrive now
                QElapsedTimer t; t.start();
                tapKey(b, Qt::Key_Return);
                tapKey(b, Qt::Key_Enter);
                tapKey(b, Qt::Key_Space);
                tapKey(b, Qt::Key_S, Qt::AltModifier);
                tapKey(b, Qt::Key_S);
                QWidget* w = b->button(QMessageBox::Yes);
                QTest::keyClick(w, Qt::Key_Return);
                QTest::keyClick(w, Qt::Key_Space);
                s.stillOpenAfterEarlyKeys = promptBox() == b && b->isVisible();
                if(t.elapsed() < Prompts::kInputShieldMs) QTest::qWait(Prompts::kInputShieldMs - int(t.elapsed()) + 60);
                b->button(QMessageBox::No)->click();      // then answer No: it must have been the shield, not luck
            });
            QVERIFY(s.stillOpenAfterEarlyKeys);
            QVERIFY2(!ran, qPrintable(QStringLiteral("an early Enter / Space confirmed the deletion (option %1)").arg(yesOn)));
            QVERIFY(ops_.isEmpty());
        }
        // the shield ends: the very same keys press the default button -- Yes only with the option on, No otherwise
        ops_.clear();
        QCOMPARE(run(Kind::DeletePermanently, {fp(f)}, [](ExplorerMessageBox* b) { QTest::qWait(Prompts::kInputShieldMs + 80); tapKey(b, Qt::Key_Space); }), yesOn);
        QCOMPARE(ops_.size(), yesOn ? 1 : 0);
        // Esc and the mouse are never shielded (both are safe / deliberate): Esc within the shield closes at once
        ops_.clear();
        bool seen = false;
        QVERIFY(!run(Kind::MoveToTrash, {fp(f)}, [](ExplorerMessageBox* b) { tapKey(b, Qt::Key_Escape); }, &seen));
        QVERIFY(seen);
        }
    }
    void aSecondPromptWhileOneIsOpenAnswersNo() {
        const QString f = makeFile();
        bool nested = true;
        QVERIFY(!run(Kind::MoveToTrash, {fp(f)}, [&](ExplorerMessageBox* b) {
            QTimer::singleShot(0, [&] { nested = Prompts::ask(Prompts::plan(Kind::DeletePermanently, 3, {}), nullptr); });
            QTest::qWait(30);
            QVERIFY(promptBox() == b);
            b->button(QMessageBox::No)->click();
        }));
        QVERIFY2(!nested, "a second box confirmed while the first was open");
    }
    void anOwnerDestroyedWhileTheBoxIsOpenAnswersNoWithoutCrashing() {
        const QString f = makeFile();
        auto* owner = new QWidget;
        owner->show();
        QVERIFY(QTest::qWaitForWindowExposed(owner));
        Driver d([&](ExplorerMessageBox*) { delete owner; QTest::qWait(30); });     // Qt deletes the child box with its parent
        Fm::FileOperation* op = Prompts::deleteFiles({fp(f)}, true, owner);
        QVERIFY(d.seen());
        QVERIFY(!op);
        QVERIFY(ops_.isEmpty());
        QVERIFY(QFileInfo::exists(f));
        QVERIFY(!QApplication::activeModalWidget());
        // and the next prompt works (the "one at a time" guard was released)
        QVERIFY(run(Kind::DeletePermanently, {fp(f)}, [](ExplorerMessageBox* b) { QTest::qWait(450); b->button(QMessageBox::Yes)->click(); }));
    }
    void withoutPromptLibfmIsCalledAtOnceAndNoBoxAppears() {
        const QString f = makeFile();
        QVERIFY(!QApplication::activeModalWidget());
        Prompts::trashFiles({fp(f)}, false);
        Prompts::deleteFiles({fp(f)}, false);
        QCOMPARE(ops_.size(), 2);
        QCOMPARE(ops_[0].first, Kind::MoveToTrash);
        QCOMPARE(ops_[1].first, Kind::DeletePermanently);
        QVERIFY(!QApplication::activeModalWidget());
        // an empty selection never asks and never runs
        ops_.clear();
        QVERIFY(!Prompts::trashFiles({}, true));
        QVERIFY(!Prompts::deleteFiles({}, true));
        QVERIFY(ops_.isEmpty());
    }
    void libfmReallyDeletesOnlyAfterSimAndNeverAsksAgain() {
        Prompts::setOperationHook({});          // the real libfm call
        const QString f = makeFile(QStringLiteral("real-1.txt"));
        const QString g = makeFile(QStringLiteral("real-2.txt"));
        { Driver d([](ExplorerMessageBox* b) { b->button(QMessageBox::No)->click(); });
          QVERIFY(!Prompts::deleteFiles({fp(f), fp(g)}, true)); QVERIFY(d.seen()); }
        QTest::qWait(300);
        QVERIFY(QFileInfo::exists(f) && QFileInfo::exists(g));
        QStringList texts; int boxes = 0;
        Driver d([&](ExplorerMessageBox* b) { ++boxes; texts << b->spec().text; QTest::qWait(450); b->button(QMessageBox::Yes)->click(); });
        Fm::FileOperation* op = Prompts::deleteFiles({fp(f), fp(g)}, true);
        QVERIFY(op);
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(f) && !QFileInfo::exists(g), 10000);
        QTest::qWait(300);
        QCOMPARE(boxes, 1);           // libfm got prompt = false: its own "Do you want to delete..." never showed
        QCOMPARE(texts, QStringList{QStringLiteral("Tem certeza de que deseja excluir permanentemente estes 2 itens?")});
    }

    // ---- reading the items --------------------------------------------------------------------------------------------------------
    void factsOfAFileAndAFolder() {
        const QString f = makeFile(QStringLiteral("facts.txt"));
        const auto a = Prompts::factsOf(fp(f));
        QVERIFY(a.valid);
        QVERIFY(!a.isDir);
        QCOMPARE(a.name, QStringLiteral("facts.txt"));
        QCOMPARE(a.size, quint64(1914));
        QVERIFY(qAbs(a.modified - QDateTime::currentSecsSinceEpoch()) < 120);
        QVERIFY(a.originalPath.isEmpty());
        QVERIFY(!a.icon.isNull());
        const QString d = root_.filePath(QStringLiteral("a folder"));
        QVERIFY(QDir().mkpath(d + QStringLiteral("/inner")));
        const auto b = Prompts::factsOf(fp(d));
        QVERIFY(b.valid && b.isDir);
        QCOMPARE(b.name, QStringLiteral("a folder"));
        // a symbolic link to a folder is deleted as the link: a file
        const QString link = root_.filePath(QStringLiteral("link-to-folder"));
        QVERIFY(QFile::link(d, link));
        QVERIFY(!Prompts::factsOf(fp(link)).isDir);
        // a path that is not there: the box still opens (named by the caller), nothing crashes
        QVERIFY(!Prompts::factsOf(fp(root_.filePath(QStringLiteral("nope")))).valid);
    }
    void theCountOfTheBinIsReadWithoutListingMoreThanItNeeds() {
        // a disposable stand-in for the bin (the real trash:/// is never touched): any folder is enumerated and counted
        const QString bin = root_.filePath(QStringLiteral("bin"));
        QVERIFY(QDir().mkpath(bin));
        Prompts::Facts only;
        QCOMPARE(Prompts::trashItemCount(fp(bin), &only), 0);
        QVERIFY(!only.valid);
        QVERIFY(writeFile(bin + QStringLiteral("/um.txt")));
        QCOMPARE(Prompts::trashItemCount(fp(bin), &only), 1);
        QVERIFY(only.valid);
        QCOMPARE(only.name, QStringLiteral("um.txt"));
        for(int i = 0; i < 49; ++i) QVERIFY(writeFile(bin + QStringLiteral("/f%1.txt").arg(i, 2, 10, QLatin1Char('0')), 10));
        QCOMPARE(Prompts::trashItemCount(fp(bin), &only), 50);
        QVERIFY(!only.valid);          // no item is read when there are several
        QCOMPARE(Prompts::trashItemCount(Fm::FilePath(), &only), -1);
    }
    void emptyTheBinAsksWithTheRightTextsAndOnlySimDeletes() {
        const QString bin = root_.filePath(QStringLiteral("bin-ask"));
        QVERIFY(QDir().mkpath(bin));
        // empty: no question, no job
        QVERIFY(!Prompts::emptyTrash(fp(bin)));
        QVERIFY(ops_.isEmpty());
        QVERIFY(writeFile(bin + QStringLiteral("/um.txt")));
        QStringList texts;
        const auto ask = [&](std::function<void(ExplorerMessageBox*)> act) {
            ops_.clear();
            Driver d([&, act](ExplorerMessageBox* b) { texts << b->spec().title + QLatin1Char('|') + b->spec().text; act(b); });
            Prompts::emptyTrash(fp(bin));
            return d.seen();
        };
        QVERIFY(ask([](ExplorerMessageBox* b) { b->button(QMessageBox::No)->click(); }));
        QVERIFY(ops_.isEmpty());
        QCOMPARE(texts.last(), QStringLiteral("Excluir Arquivo|Tem certeza de que deseja excluir este arquivo permanentemente?"));
        QVERIFY(ask([](ExplorerMessageBox* b) { tapKey(b, Qt::Key_Escape); }));
        QVERIFY(ops_.isEmpty());
        for(int i = 0; i < 2; ++i) QVERIFY(writeFile(bin + QStringLiteral("/f%1.txt").arg(i), 10));
        QVERIFY(ask([](ExplorerMessageBox* b) { b->windowHandle()->close(); }));
        QVERIFY(ops_.isEmpty());
        QCOMPARE(texts.last(), QStringLiteral("Excluir Vários Arquivos|Tem certeza de que deseja excluir permanentemente estes 3 itens?"));
        // Enter after the shield: No with the default option (nothing is emptied), Yes only when the user turned the option on
        QVERIFY(ask([](ExplorerMessageBox* b) { QTest::qWait(450); tapKey(b, Qt::Key_Return); }));
        QVERIFY(ops_.isEmpty());
        yesDefault(true);
        QVERIFY(ask([](ExplorerMessageBox* b) { QTest::qWait(450); tapKey(b, Qt::Key_Return); }));
        QCOMPARE(ops_.size(), 1);
        QCOMPARE(ops_[0].first, Kind::EmptyTrash);
        QCOMPARE(ops_[0].second, QStringList{bin});
    }
    void theItemOfTheRealBinShowsItsOriginalLocation() {
        // the GVfs trash backend is needed for trash:/// ; skipped where the session has none, or is not a private one (the real bin is never touched)
        if(!g_privateSession) QSKIP("not an isolated session (private HOME / XDG_DATA_HOME / dbus): the real Recycle Bin is not touched");
        if(!foreignBinItems().isEmpty()) QSKIP("trash:/// lists items of this machine's volumes: emptying it would delete them");
        // the bin of this session is shared with the other tests of the shard (nav, delpaths): start from an empty one, as the count below needs
        const Fm::FilePath bin0 = Fm::FilePath::fromUri("trash:///");
        if(Prompts::trashItemCount(bin0, nullptr) > 0) {
            Prompts::setOperationHook({});
            { Driver d([](ExplorerMessageBox* b) { QTest::qWait(450); b->button(QMessageBox::Yes)->click(); }); Prompts::emptyTrash(bin0); }
            QTRY_COMPARE_WITH_TIMEOUT(Prompts::trashItemCount(bin0, nullptr), 0, 10000);
            resetHook();
        }
        const QString f = makeFile(QStringLiteral("para-a-lixeira.txt"));
        GError* err = nullptr;
        GFile* g = g_file_new_for_path(f.toUtf8().constData());
        const bool trashed = g_file_trash(g, nullptr, &err);
        if(err) g_error_free(err);
        g_object_unref(g);
        if(!trashed) QSKIP("this session cannot trash a file (no home trash on this file system)");
        const Fm::FilePath bin = Fm::FilePath::fromUri("trash:///");
        Prompts::Facts only;
        const int n = Prompts::trashItemCount(bin, &only);
        if(n < 1) QSKIP("trash:/// is not served in this session (GVfs missing)");
        QCOMPARE(n, 1);                                 // a private session: ours is the only item
        QCOMPARE(only.name, QStringLiteral("para-a-lixeira.txt"));
        QCOMPARE(only.originalPath, f);
        const auto plan = Prompts::plan(Kind::EmptyTrash, n, only);
        QCOMPARE(plan.dataLines.mid(plan.dataLines.size() - 2), (QStringList{QStringLiteral("Local original:"), f}));
        // clean the private bin (the test HOME is disposable, but leave nothing behind)
        Prompts::setOperationHook({});
        Driver d([](ExplorerMessageBox* b) { QTest::qWait(450); b->button(QMessageBox::Yes)->click(); });
        QVERIFY(Prompts::emptyTrash(bin));
        QTRY_COMPARE_WITH_TIMEOUT(Prompts::trashItemCount(bin, nullptr), 0, 10000);
    }

    // ---- (M5) properties that arrive AFTER the box is up: filled in place, nothing else moves --------------------------------------
    // The worker that reads the item is made slow (probe hook): the box opens at once with the item's name and the room of the rows to come; when
    // the worker answers the rows appear. The size, the buttons (same objects), the focus, the default button and the shield are exactly as they were.
    void lateProperties_fillTheBoxInPlaceAndKeepFocusDefaultAndShield() {
        const QString f = makeFile(QStringLiteral("late.txt"));
        Prompts::setProbeHook([] { QThread::msleep(700); });
        const auto restore = qScopeGuard([] { Prompts::setProbeHook({}); });
        // (identities only: the box is gone when they are compared)
        struct Snap { QSize size; QList<const QAbstractButton*> buttons; const QWidget* focus = nullptr; bool defaultFocused = false; QStringList lines; QString title, text; bool open = false; };
        Snap before, after, duringShield;
        QPointer<ExplorerMessageBox> seen;
        enum { WaitBox, ShieldKey, WaitFill, Done } phase = WaitBox;
        QElapsedTimer sinceOpen, sinceStart;
        const auto snap = [](ExplorerMessageBox* b) {
            Snap x; auto* p = b->panel();
            x.open = true; x.size = p->visibleSize(); x.focus = b->focusWidget();
            for(auto* btn : p->buttons()) x.buttons << btn;
            x.defaultFocused = p->defaultButton() && b->focusWidget() == static_cast<QWidget*>(p->defaultButton());
            for(auto* l : p->dataLabels()) x.lines << l->text();
            x.title = b->spec().title; x.text = b->spec().text;
            return x;
        };
        QTimer poll;
        QObject::connect(&poll, &QTimer::timeout, &poll, [&] {
            ExplorerMessageBox* b = promptBox();
            if(phase == WaitBox && b) {
                seen = b; sinceOpen.start(); phase = ShieldKey;
            } else if(phase == ShieldKey && b) {
                if(sinceOpen.elapsed() > 80) {                   // (the platform's font / palette events of the first moments rebuild the panel once: settled by now)
                    before = snap(b);
                    tapKey(b, Qt::Key_Return); tapKey(b, Qt::Key_Space);   // inside the 400 ms shield: Enter and Space must not answer anything
                    duringShield = snap(b);
                    phase = WaitFill;
                }
            } else if(phase == WaitFill && b) {
                const Snap now = snap(b);
                if(now.lines.value(1).startsWith(QStringLiteral("Tipo:")) || sinceOpen.elapsed() > 4000) {
                    after = now; phase = Done;
                    tapKey(b, Qt::Key_Return);                    // Enter on the focused default (No): closes the box with No
                }
            } else if(sinceStart.elapsed() > 9000 && b) { b->close(); phase = Done; }
        });
        sinceStart.start(); poll.start(15);
        const bool sim = Prompts::deleteFiles({fp(f)}, true);
        poll.stop();
        QVERIFY2(before.open, "no box");
        QVERIFY(!sim); QVERIFY(ops_.isEmpty());
        // it opened at once, naming the item by its path, with the room of 4 rows + the thumbnail already taken
        QCOMPARE(before.lines.value(0), QStringLiteral("late.txt"));
        QCOMPARE(before.title, QStringLiteral("Excluir Arquivo"));
        QVERIFY(before.defaultFocused);
        QCOMPARE(before.size, QSize(482, 182));                // the height of the measured file box, before the rows exist
        // the shield held (the box was still open and unchanged after Enter / Space typed inside it)
        QVERIFY2(duringShield.open && duringShield.lines == before.lines, "a key typed inside the shield changed something");
        // the rows arrived, in place
        QCOMPARE(after.lines.value(0), QStringLiteral("late.txt"));
        QVERIFY2(after.lines.value(1).startsWith(QStringLiteral("Tipo:")), qPrintable(after.lines.join(QLatin1Char('|'))));
        QCOMPARE(after.lines.value(2), QStringLiteral("Tamanho: 1,86 KB"));
        QVERIFY(after.lines.value(3).startsWith(QStringLiteral("Data de modificação:")));
        QCOMPARE(after.size, before.size);                      // no abrupt change of size
        QCOMPARE(after.buttons.size(), before.buttons.size());
        for(int i = 0; i < before.buttons.size(); ++i) QVERIFY2(before.buttons[i] && before.buttons[i] == after.buttons[i], "a button was recreated by the update");
        QVERIFY(before.focus && after.focus == before.focus);      // the focus never moved
        QVERIFY(after.defaultFocused);
        QVERIFY(ops_.isEmpty());                                // Enter after the update answered No (the default), not Yes
    }
    // the same on the engine, with every default / pixel of the box: the update changes the rows and nothing else; setDataLines (before the box is up) rebuilds
    void lateContentOfTheEngineNeverRebuildsTheBox() {
        for(const bool dark : {false, true}) {
            Prompts::setAppearance(dark ? ExplorerMessageBoxSpec::Appearance::Dark : ExplorerMessageBoxSpec::Appearance::Light);
            Prompts::Facts none; none.name = QStringLiteral("late.txt");
            Prompts::Plan p = Prompts::plan(Kind::DeletePermanently, 1, none);
            p.reserveLines = 4; p.reserveThumb = true;
            ExplorerMessageBox box;
            Prompts::configure(box, p, qApp->devicePixelRatio());
            box.show();
            QVERIFY(QTest::qWaitForWindowExposed(&box));
            auto* panel = box.panel();
            const QSize size = panel->visibleSize();
            const QList<QAbstractButton*> buttons = panel->buttons();
            const QList<QLabel*> labels = panel->dataLabels();
            QCOMPARE(size, QSize(482, 182));
            QCOMPARE(labels.size(), 4);
            QVERIFY(panel->defaultButton()->hasFocus());
            const QWidget* focus = box.focusWidget();
            // only the name is known: three empty rows, no text of them
            QCOMPARE(labels[0]->text(), QStringLiteral("late.txt"));
            for(int i = 1; i < 4; ++i) QVERIFY(labels[i]->text().isEmpty());
            const QRect dataRect = panel->dataRect();
            // the folder it turned out to be: title, sentence, icon and rows change in place
            Prompts::Facts dir; dir.valid = true; dir.isDir = true; dir.name = QStringLiteral("late.txt"); dir.created = 1795000000;
            const Prompts::Plan real = Prompts::plan(Kind::DeletePermanently, 1, dir);
            ExplorerMessageBoxPanel::LateContent c;
            c.title = real.title; c.text = real.text; c.iconPixmap = Prompts::iconPixmap(real.icon, qApp->devicePixelRatio());
            c.setData = true; c.dataLines = real.dataLines;
            QVERIFY(box.updateLateContent(c));
            QCOMPARE(panel, box.panel());
            QCOMPARE(panel->visibleSize(), size);
            QCOMPARE(panel->buttons(), buttons);
            QCOMPARE(panel->dataLabels(), labels);
            QCOMPARE(panel->dataRect(), dataRect);
            QCOMPARE(box.focusWidget(), focus);
            QVERIFY(panel->defaultButton()->hasFocus());
            QCOMPARE(box.spec().title, QStringLiteral("Excluir Pasta"));
            QCOMPARE(box.spec().text, QStringLiteral("Tem certeza de que deseja excluir a pasta permanentemente?"));
            QCOMPARE(panel->textLabel()->text(), box.spec().text);
            QCOMPARE(labels[1]->text(), real.dataLines.value(1));
            QVERIFY(labels[2]->text().isEmpty());
            // more rows than were reserved do not fit: nothing is changed and the caller is told
            ExplorerMessageBoxPanel::LateContent big; big.setData = true; big.dataLines = QStringList{QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"), QStringLiteral("4"), QStringLiteral("5")};
            QVERIFY(!box.updateLateContent(big));
            QCOMPARE(labels[1]->text(), real.dataLines.value(1));
            QCOMPARE(panel->visibleSize(), size);
            // the rebuilding setter (what the box did before) recreates the buttons: the difference this API exists for
            const QPointer<QAbstractButton> oldYes = buttons[0];
            box.setDataLines({QStringLiteral("x")});
            QVERIFY(oldYes.isNull());
        }
    }
    // (M5) the count of the Recycle Bin arrives while the box already says "todos os itens da Lixeira": the number is put in place
    void lateCountOfTheBinFillsTheSentenceInPlace() {
        const QString bin = root_.filePath(QStringLiteral("bin-late"));
        QVERIFY(QDir().mkpath(bin));
        for(int i = 0; i < 3; ++i) QVERIFY(writeFile(bin + QStringLiteral("/f%1.txt").arg(i), 10));
        Prompts::setProbeHook([] { QThread::msleep(700); });
        const auto restore = qScopeGuard([] { Prompts::setProbeHook({}); });
        QString first, last; QSize size1, size2; QPointer<QAbstractButton> btn1, btn2;
        QTimer poll; QElapsedTimer t; t.start(); bool got = false;
        QObject::connect(&poll, &QTimer::timeout, &poll, [&] {
            ExplorerMessageBox* b = promptBox();
            if(!b) return;
            if(first.isEmpty()) { first = b->spec().text; size1 = b->panel()->visibleSize(); btn1 = b->panel()->defaultButton(); }
            if(b->spec().text.contains(QStringLiteral("3 itens")) || t.elapsed() > 4000) {
                got = true; last = b->spec().text; size2 = b->panel()->visibleSize(); btn2 = b->panel()->defaultButton();
                b->button(QMessageBox::No)->click();
            }
        });
        poll.start(15);
        QVERIFY(!Prompts::emptyTrash(fp(bin)));
        poll.stop();
        QVERIFY(got);
        QCOMPARE(first, QStringLiteral("Tem certeza de que deseja excluir permanentemente todos os itens da Lixeira?"));
        QCOMPARE(last, QStringLiteral("Tem certeza de que deseja excluir permanentemente estes 3 itens?"));
        QCOMPARE(size2, size1);
        QCOMPARE(btn1.data(), btn2.data());
        QVERIFY(ops_.isEmpty());
    }
    // an answer that never comes (a hung mount) leaves the box as it was and the worker is cancelled when the box closes
    void lateRowsThatNeverComeLeaveTheBoxAsItWasAndDoNotBlockTheAnswer() {
        const QString f = makeFile(QStringLiteral("never.txt"));
        Prompts::setProbeHook([] { QThread::msleep(2500); });
        const auto restore = qScopeGuard([] { Prompts::setProbeHook({}); });
        QStringList lines; QSize size;
        QElapsedTimer t; t.start();
        bool sim = true;
        {
            Driver d([&](ExplorerMessageBox* b) { QTest::qWait(300); lines = [&] { QStringList l; for(auto* x : b->panel()->dataLabels()) l << x->text(); return l; }(); size = b->panel()->visibleSize(); b->button(QMessageBox::No)->click(); });
            sim = Prompts::deleteFiles({fp(f)}, true);
            QVERIFY(d.seen());
        }
        QVERIFY(!sim);
        QVERIFY2(t.elapsed() < 1500, qPrintable(QString::number(t.elapsed())));
        QCOMPARE(lines.value(0), QStringLiteral("never.txt"));
        QCOMPARE(lines.value(1), QString());
        QCOMPARE(size, QSize(482, 182));
    }

    // ---- "Este arquivo é muito grande para a Lixeira" (M-B, measured) -----------------------------------------------------------------
    void theTooLargeForTrashBoxSaysWhatWindowsSaysInPortugueseAndEnglish() {
        Prompts::Facts file; file.valid = true; file.name = QStringLiteral("grande.bin"); file.size = 5 * 1024 * 1024;
        file.modified = QDateTime(QDate(2026, 11, 25), QTime(22, 54)).toSecsSinceEpoch();
        Prompts::Facts dir; dir.valid = true; dir.isDir = true; dir.name = QStringLiteral("Pasta"); dir.created = file.modified;
        auto p = Prompts::plan(Kind::TooLargeForTrash, 1, file);
        QCOMPARE(p.title, QStringLiteral("Excluir Arquivo"));
        QCOMPARE(p.text, QStringLiteral("Este arquivo é muito grande para a Lixeira.\n\nDeseja excluí-lo permanentemente?"));      // MEASURED
        QCOMPARE(p.dataLines, (QStringList{QStringLiteral("grande.bin"), QStringLiteral("Tipo: Arquivo BIN"), QStringLiteral("Tamanho: 5,00 MB"),
                                           QStringLiteral("Data de modificação: 25/11/2026 22:54")}));                                      // MEASURED
        QCOMPARE(p.icon, Prompts::IconKind::FileX);
        p = Prompts::plan(Kind::TooLargeForTrash, 1, dir);                                                                                 // INFERRED
        QCOMPARE(p.title, QStringLiteral("Excluir Pasta"));
        QCOMPARE(p.text, QStringLiteral("Esta pasta é muito grande para a Lixeira.\n\nDeseja excluí-la permanentemente?"));
        QCOMPARE(p.icon, Prompts::IconKind::FolderX);
        useEnglish(true);
        const auto remove = qScopeGuard([&] { useEnglish(false); });
        p = Prompts::plan(Kind::TooLargeForTrash, 1, file);                                                                                // NOT MEASURED (en)
        QCOMPARE(p.title, QStringLiteral("Delete File"));
        QCOMPARE(p.text, QStringLiteral("This file is too large for the Recycle Bin.\n\nDo you want to permanently delete it?"));
        QCOMPARE(Prompts::plan(Kind::TooLargeForTrash, 1, dir).text, QStringLiteral("This folder is too large for the Recycle Bin.\n\nDo you want to permanently delete it?"));
        static const QRegularExpression pt(QStringLiteral("muito grande|Excluir|Lixeira|permanentemente|Deseja|Tipo:|Tamanho:"));
        for(const QString& l : p.dataLines + QStringList{p.title, p.text}) QVERIFY2(!pt.match(l).hasMatch(), qPrintable(l));
    }
    // the box: No is the default (Yes with the option), the shield is on, Esc / X answer No, light and dark, legible with the app's real style sheet
    void theTooLargeForTrashBoxHasTheSafetyOfTheOtherDeleteBoxesAndIsLegible() {
        Prompts::Facts file; file.valid = true; file.name = QStringLiteral("grande.bin"); file.size = 5 * 1024 * 1024; file.modified = 1795000000;
        const QPalette old = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(old); });
        QStringList problems;
        for(const bool dark : {false, true}) {
            QApplication::setPalette(appPaletteOf(dark));
            Prompts::setAppearance(dark ? ExplorerMessageBoxSpec::Appearance::Dark : ExplorerMessageBoxSpec::Appearance::Light);
            for(const bool yes : {false, true}) {
                yesDefault(yes);
                QWidget owner;
                owner.setStyleSheet(PCManFM::explorerStyleSheet(dark));      // the real `QWidget { color: ... }` of the main window
                ExplorerMessageBox box(&owner);
                Prompts::configure(box, Prompts::plan(Kind::TooLargeForTrash, 1, file), qApp->devicePixelRatio());
                box.show();
                QVERIFY(QTest::qWaitForWindowExposed(&box));
                QTest::qWait(30);
                auto* panel = box.panel();
                const QString what = QStringLiteral("dark=%1 yes=%2").arg(dark).arg(yes);
                QCOMPARE(box.spec().resolvedDefaultId(), yes ? int(QMessageBox::Yes) : int(QMessageBox::No));
                QVERIFY2(box.focusWidget() == static_cast<QWidget*>(panel->buttonForId(yes ? QMessageBox::Yes : QMessageBox::No)), qPrintable(what));
                QCOMPARE(box.spec().resolvedEscapeId(), int(QMessageBox::No));
                QVERIFY(panel->chrome()->closeEnabled());
                QCOMPARE(panel->visibleSize().width(), 482);
                QVERIFY2(panel->visibleSize().height() >= 182, qPrintable(QString::number(panel->visibleSize().height())));      // the sentence takes more lines than the plain box
                const QPixmap pm = box.grab();
                const auto check = [&](const QString& part, const QRect& r, double min) {
                    const Ink i = inkOf(pm, r);
                    if(i.ratio < min) problems << QStringLiteral("%1 %2: %3 on %4 = %5:1").arg(what, part, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2);
                };
                check(QStringLiteral("text"), panel->textLabel()->geometry(), 4.5);
                for(QLabel* l : panel->dataLabels()) check(QStringLiteral("data"), l->geometry(), 4.5);
                for(QAbstractButton* b : panel->buttons()) check(QStringLiteral("button"), b->geometry().adjusted(5, 5, -5, -5), 4.5);
                const QRect fr = panel->frameRect();
                check(QStringLiteral("title"), QRect(fr.x() + 8, fr.y() + 6, 80, 18), 4.5);
                if(!qEnvironmentVariableIsEmpty("FILEPROMPTS_SHOTS")) pm.save(QDir(qEnvironmentVariable("FILEPROMPTS_SHOTS")).filePath(QStringLiteral("toolarge-%1-%2-dpr%3.png").arg(dark ? QStringLiteral("dark") : QStringLiteral("light"), yes ? QStringLiteral("sim") : QStringLiteral("nao")).arg(qApp->devicePixelRatio())));
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        // the answers of the real call: only Yes says yes; Enter inside the shield, Esc, X and the close of the window all say no
        yesDefault(false);
        const QString f = makeFile(QStringLiteral("grande.bin"));
        const auto answer = [&](std::function<void(ExplorerMessageBox*)> act) { bool r = true; Driver d(std::move(act)); r = Prompts::askTooLargeForTrash(fp(f), nullptr); return r; };
        QVERIFY(!answer([](ExplorerMessageBox* b) { tapKey(b, Qt::Key_Return); QTest::qWait(450); tapKey(b, Qt::Key_Escape); }));     // the Enter was swallowed, then Esc
        QVERIFY(!answer([](ExplorerMessageBox* b) { QTest::qWait(450); tapKey(b, Qt::Key_Return); }));                                  // the default is No
        QVERIFY(!answer([](ExplorerMessageBox* b) { b->windowHandle()->close(); }));
        QVERIFY(answer([](ExplorerMessageBox* b) { QTest::qWait(450); b->button(QMessageBox::Yes)->click(); }));
        yesDefault(true);
        QVERIFY(answer([](ExplorerMessageBox* b) { QTest::qWait(450); tapKey(b, Qt::Key_Return); }));                                   // Yes is the default only by the user's option
        QVERIFY(ops_.isEmpty());                                                                                                        // asking never deletes
    }
    // the real chain: the dialog of a Recycle Bin operation gets "no room in the Lixeira" for an item -> the box -> a Yes notes it, the item is deleted
    // ONLY after the operation has ended; a No, a cancel, any other error or another operation never reach libfm
    void aTrashOperationAsksTooLargeAndDeletesOnlyAfterSimAndTheEnd() {
        const QString f = makeFile(QStringLiteral("grande2.bin"));
        const Fm::FilePathList list{fp(f)};
        const auto runCase = [&](Fm::FileOperation::Type type, int code, std::function<void(ExplorerMessageBox*)> act, bool finish, bool cancelAfter, bool* boxSeen) {
            ops_.clear();
            Fm::FileOperation op(type, list);
            std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
            d->setSourceFiles(list);
            GError* err = gioError(code, "scripted");
            Fm::Job::ErrorAction action;
            { Driver drv(std::move(act)); action = d->error(err, Fm::Job::ErrorSeverity::MODERATE); if(boxSeen) *boxSeen = drv.seen(); }
            g_error_free(err);
            QCOMPARE(int(action), int(Fm::Job::ErrorAction::CONTINUE));      // the job goes on with the next item
            QVERIFY2(ops_.isEmpty(), "libfm was called before the operation ended");
            if(cancelAfter) d->reject();
            if(finish) { Q_EMIT op.finished(); QTest::qWait(50); }
        };
        bool seen = false;
        // Yes, then the end of the operation: the item is deleted permanently (once, as that item alone)
        runCase(Fm::FileOperation::Trash, G_IO_ERROR_NO_SPACE, [](ExplorerMessageBox* b) { QTest::qWait(450); QVERIFY(b->spec().text.startsWith(QStringLiteral("Este arquivo é muito grande para a Lixeira."))); b->button(QMessageBox::Yes)->click(); }, true, false, &seen);
        QVERIFY(seen);
        QCOMPARE(ops_.size(), 1);
        QCOMPARE(ops_[0].first, Kind::DeletePermanently);
        QCOMPARE(ops_[0].second, QStringList{f});
        // No / Esc / default Enter: nothing is deleted
        runCase(Fm::FileOperation::Trash, G_IO_ERROR_NO_SPACE, [](ExplorerMessageBox* b) { QTest::qWait(450); b->button(QMessageBox::No)->click(); }, true, false, &seen);
        QVERIFY(seen); QVERIFY(ops_.isEmpty());
        runCase(Fm::FileOperation::Trash, G_IO_ERROR_NO_SPACE, [](ExplorerMessageBox* b) { QTest::qWait(450); tapKey(b, Qt::Key_Return); }, true, false, &seen);
        QVERIFY(seen); QVERIFY(ops_.isEmpty());
        // Yes, then the user cancels the operation: nothing is deleted behind it
        runCase(Fm::FileOperation::Trash, G_IO_ERROR_NO_SPACE, [](ExplorerMessageBox* b) { QTest::qWait(450); b->button(QMessageBox::Yes)->click(); }, true, true, &seen);
        QVERIFY(seen); QVERIFY(ops_.isEmpty());
        // Yes, but the operation never ends normally (the dialog is dropped without finished()): nothing happens
        runCase(Fm::FileOperation::Trash, G_IO_ERROR_NO_SPACE, [](ExplorerMessageBox* b) { QTest::qWait(450); b->button(QMessageBox::Yes)->click(); }, false, false, &seen);
        QVERIFY(seen); QVERIFY(ops_.isEmpty());
        // other errors of a Recycle Bin operation, and the same error of other operations, keep the ordinary error page: no deletion box
        int pages = 0;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind k) { if(k == ExplorerConflictDialog::Kind::Error) ++pages; return ExplorerConflictDialog::Result::Skip; };
        ExplorerConflictDialog::setScriptForTesting(&script);
        const auto restoreScript = qScopeGuard([] { ExplorerConflictDialog::setScriptForTesting(nullptr); });
        for(const auto& c : QList<QPair<Fm::FileOperation::Type, int>>{{Fm::FileOperation::Trash, G_IO_ERROR_PERMISSION_DENIED}, {Fm::FileOperation::Delete, G_IO_ERROR_NO_SPACE},
                                                                          {Fm::FileOperation::Move, G_IO_ERROR_NO_SPACE}}) {
            pages = 0; seen = false;
            runCase(c.first, c.second, [](ExplorerMessageBox* b) { b->close(); }, true, false, &seen);
            QVERIFY2(!seen, "a deletion box opened for something that is not 'too large for the Lixeira'");
            QCOMPARE(pages, 1);
            QVERIFY(ops_.isEmpty());
        }
    }

    // B1 (w17 review): "Cancelar" in ANY form after the Yes to "muito grande para a Lixeira" discards the noted item. The operation then ends
    // (libfm emits finished() whatever the way it ended) and nothing may be deleted.
    void everyWayOfGivingUpTheOperationDiscardsWhatWasNotedForPermanentDeletion() {
        ExplorerTransferDialog::setExtraShowDelayMs(0);
        const auto restore = qScopeGuard([] { ExplorerConflictDialog::setScriptForTesting(nullptr); ExplorerTransferDialog::setExtraShowDelayMs(ExplorerTransferDialog::kExtraShowDelayMs); });
        ExplorerConflictDialog::Script cancelPage;
        cancelPage.choicePage = [](ExplorerConflictDialog::Kind) { return ExplorerConflictDialog::Result::Cancel; };
        struct Way { const char* name; std::function<void(TrashRun&)> act; };
        const QList<Way> ways{
            {"reject() (Esc / the window's Cancelar)", [](TrashRun& r) { r.d->reject(); }},
            {"Cancelar of the progress window", [](TrashRun& r) {
                r.d->showNow();
                auto* cancel = r.d->findChild<QAbstractButton*>(QStringLiteral("transferCancelButton"));
                QVERIFY(cancel && cancel->isEnabled());
                cancel->click(); }},
            {"closing the window (X / Alt+F4)", [](TrashRun& r) { r.d->showNow(); QVERIFY(r.d->isVisible()); r.d->close(); }},
            {"the window's own X (windowHandle)", [](TrashRun& r) { r.d->showNow(); QVERIFY(r.d->windowHandle()); r.d->windowHandle()->close(); }},
            {"Cancelar on the error page of ANOTHER item (ABORT)", [&cancelPage](TrashRun& r) {
                ExplorerConflictDialog::setScriptForTesting(&cancelPage);
                QCOMPARE(int(r.error(G_IO_ERROR_PERMISSION_DENIED)), int(Fm::Job::ErrorAction::ABORT));
                ExplorerConflictDialog::setScriptForTesting(nullptr); }},
            {"a critical error", [&cancelPage](TrashRun& r) {
                ExplorerConflictDialog::setScriptForTesting(&cancelPage);
                QCOMPARE(int(r.error(G_IO_ERROR_FAILED, Fm::Job::ErrorSeverity::CRITICAL)), int(Fm::Job::ErrorAction::ABORT));
                ExplorerConflictDialog::setScriptForTesting(nullptr); }},
            {"the job cancelled from outside (op.cancel())", [](TrashRun& r) { r.op.cancel(); QVERIFY(r.op.isCancelled()); }},
        };
        QStringList problems;
        for(const bool windowGoesFirst : {true, false}) {
            for(const Way& way : ways) {
                const QString what = QStringLiteral("%1 (window gone first: %2)").arg(QString::fromUtf8(way.name)).arg(windowGoesFirst);
                ops_.clear();
                const QString f = makeFile(QStringLiteral("grande-cancel.bin"));
                TrashRun run(Fm::FilePathList{fp(f)});
                QVERIFY2(run.answerSim(), qPrintable(what));
                way.act(run);
                if(QTest::currentTestFailed()) return;
                run.finish(windowGoesFirst);
                if(!ops_.isEmpty()) problems << QStringLiteral("deleted after a cancel: ") + what;
                QVERIFY2(QFileInfo::exists(f), qPrintable(what));
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }
    // ... and the way that is not a cancel still deletes exactly the noted item (with a Pular error in between)
    void aFinishedOperationDeletesOnlyTheNotedItemEvenAfterASkippedError() {
        ExplorerConflictDialog::Script skipPage;
        skipPage.choicePage = [](ExplorerConflictDialog::Kind) { return ExplorerConflictDialog::Result::Skip; };
        const auto restore = qScopeGuard([] { ExplorerConflictDialog::setScriptForTesting(nullptr); });
        for(const bool windowGoesFirst : {true, false}) {
            ops_.clear();
            const QString f = makeFile(QStringLiteral("grande-ok.bin")), other = makeFile(QStringLiteral("outro-ok.bin"));
            TrashRun run(Fm::FilePathList{fp(f)});
            ExplorerConflictDialog::setScriptForTesting(&skipPage);
            QCOMPARE(int(run.error(G_IO_ERROR_PERMISSION_DENIED)), int(Fm::Job::ErrorAction::CONTINUE));      // another item failed and was skipped
            ExplorerConflictDialog::setScriptForTesting(nullptr);
            QVERIFY(run.answerSim());
            run.finish(windowGoesFirst);
            QCOMPARE(ops_.size(), 1);
            QCOMPARE(ops_[0].first, Kind::DeletePermanently);
            QCOMPARE(ops_[0].second, QStringList{f});                                                       // only the noted item
            QVERIFY(QFileInfo::exists(other));
        }
    }
    // B2: the deletion is of the FILE the user was asked about (device, inode, mtime, type), not of whatever is at the path at the end
    void aFileSwappedForAnotherBetweenTheSimAndTheEndIsNotDeletedAndTheUserIsTold() {
        struct Swap { const char* name; std::function<void(const QString&)> act; };
        const QList<Swap> swaps{
            {"another file under the same name", [](const QString& f) { QVERIFY(QFile::rename(f, f + QStringLiteral(".orig"))); QVERIFY(writeFile(f, 77)); }},
            {"a folder under the same name", [](const QString& f) { QVERIFY(QFile::rename(f, f + QStringLiteral(".orig"))); QVERIFY(QDir().mkdir(f)); }},
            {"a link under the same name", [](const QString& f) { QVERIFY(QFile::rename(f, f + QStringLiteral(".orig"))); QVERIFY(QFile::link(f + QStringLiteral(".orig"), f)); }},
            {"the same file written to", [](const QString& f) { QFile file(f); QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Append)); file.write("more"); file.close();
                                                                  QVERIFY(file.open(QIODevice::ReadWrite)); QVERIFY(file.setFileTime(QDateTime::currentDateTimeUtc().addDays(-3), QFileDevice::FileModificationTime)); }},
        };
        for(const Swap& swap : swaps) {
            ops_.clear();
            const QString f = makeFile(QStringLiteral("grande-troca.bin"));
            QFile::remove(f + QStringLiteral(".orig"));
            TrashRun run(Fm::FilePathList{fp(f)});
            QVERIFY(run.answerSim());
            swap.act(f);
            if(QTest::currentTestFailed()) return;
            bool told = false;
            run.finish(true, [&](ExplorerMessageBox* b) {
                told = b->spec().text.startsWith(QStringLiteral("O item mudou depois da sua resposta e não foi excluído:")) && b->spec().text.contains(QStringLiteral("grande-troca.bin"));
                b->button(QMessageBox::Ok)->click();
            });
            QVERIFY2(ops_.isEmpty(), swap.name);
            QVERIFY2(told, swap.name);
            QVERIFY2(QFileInfo(f).exists() || QFileInfo(f).isSymLink(), swap.name);
            QDir().rmdir(f);                                                                                // a folder swapped in
            QFile::remove(f); QFile::remove(f + QStringLiteral(".orig"));
        }
        // nothing changed: deleted, and no box
        ops_.clear();
        const QString f = makeFile(QStringLiteral("grande-igual.bin"));
        TrashRun run(Fm::FilePathList{fp(f)});
        QVERIFY(run.answerSim());
        bool boxOpened = false;
        run.finish(true, [&](ExplorerMessageBox* b) { boxOpened = true; b->close(); });
        QVERIFY(!boxOpened);
        QCOMPARE(ops_.size(), 1);
        QCOMPARE(ops_[0].second, QStringList{f});
    }
    void theIdentityOfAnItemIsDeviceInodeMtimeAndTypeWithoutFollowingLinks() {
        const QString f = makeFile(QStringLiteral("identidade.bin"));
        const QString link = root_.filePath(QStringLiteral("identidade.lnk"));
        QFile::remove(link);
        QVERIFY(QFile::link(f, link));
        const auto a = Prompts::identityOf(fp(f)), l = Prompts::identityOf(fp(link));
        QVERIFY(a.local && a.known && l.local && l.known);
        QCOMPARE(a.type, quint32(S_IFREG));
        QCOMPARE(l.type, quint32(S_IFLNK));                       // the link itself
        QVERIFY(a != l);
        QCOMPARE(Prompts::identityOf(fp(f)), a);
        QVERIFY(!Prompts::identityOf(fp(root_.filePath(QStringLiteral("nao-existe")))).known);
        QVERIFY(!Prompts::identityOf(Fm::FilePath()).local);
    }

    // ---- "Excluindo": the delete / recycle window (the app's progress dialog in items mode) opens after the measured delay ----------------
    void theDeleteWindowOpensAbout1p2SecondsAfterTheStartLikeWindowsAndTheCopyWindowIsNotDelayed() {
        QCOMPARE(ExplorerTransferDialog::kExtraShowDelayMs + 1000, 1200);        // libfm's own 1.0 s + ours = inside the measured 1.11 .. 1.40 s
        const QString f = makeFile(QStringLiteral("delay.bin"));
        const Fm::FilePathList list{fp(f)};
        for(const auto type : {Fm::FileOperation::Delete, Fm::FileOperation::Trash}) {
            Fm::FileOperation op(type, list);
            std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
            d->setSourceFiles(list);
            QElapsedTimer t; t.start();
            d->show();                                   // what libfm does at 1.0 s
            QVERIFY(!d->isVisible());
            QVERIFY(d->showPending());
            QTest::qWait(100);
            QVERIFY(!d->isVisible());                    // still waiting
            QTRY_VERIFY_WITH_TIMEOUT(d->isVisible(), 2000);
            QVERIFY2(t.elapsed() >= ExplorerTransferDialog::kExtraShowDelayMs - 15, qPrintable(QString::number(t.elapsed())));
            QVERIFY2(t.elapsed() < ExplorerTransferDialog::kExtraShowDelayMs + 600, qPrintable(QString::number(t.elapsed())));
            QVERIFY(!d->showPending());
        }
        {   // an operation that ends within the delay never shows the window (libfm deletes the one that was never shown)
            Fm::FileOperation op(Fm::FileOperation::Delete, list);
            auto* d = qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op));
            d->show();
            QPointer<ExplorerTransferDialog> gone(d);
            QVERIFY(!d->isVisible());
            delete d;
            QTest::qWait(ExplorerTransferDialog::kExtraShowDelayMs + 100);
            QVERIFY(gone.isNull());
        }
        {   // copy and move are not delayed (their delay was not measured)
            Fm::FileOperation op(Fm::FileOperation::Copy, list);
            std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
            d->show();
            QVERIFY(d->isVisible());
        }
        {   // showNow(), and an error page, show it at once
            Fm::FileOperation op(Fm::FileOperation::Delete, list);
            std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
            d->show();
            QVERIFY(!d->isVisible());
            d->showNow();
            QVERIFY(d->isVisible());
            Fm::FileOperation op2(Fm::FileOperation::Delete, list);
            std::unique_ptr<ExplorerTransferDialog> d2(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op2)));
            d2->show();
            bool visibleWithThePage = false;
            ExplorerConflictDialog::Script script;
            script.choicePage = [&](ExplorerConflictDialog::Kind) { visibleWithThePage = d2->isVisible(); return ExplorerConflictDialog::Result::Skip; };
            ExplorerConflictDialog::setScriptForTesting(&script);
            GError* err = gioError(G_IO_ERROR_PERMISSION_DENIED, "denied");
            d2->error(err, Fm::Job::ErrorSeverity::MODERATE);
            g_error_free(err);
            ExplorerConflictDialog::setScriptForTesting(nullptr);
            QVERIFY(visibleWithThePage);
        }
    }
    // X1 (w17 review): show -> hide -> show before the delay is over must still end with the window on screen
    void aHideThenShowDuringTheDelayStillShowsTheDeleteWindow() {
        const QString f = makeFile(QStringLiteral("hide-show.bin"));
        const Fm::FilePathList list{fp(f)};
        for(const auto type : {Fm::FileOperation::Delete, Fm::FileOperation::Trash}) {
            Fm::FileOperation op(type, list);
            std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
            d->setSourceFiles(list);
            d->show();
            QVERIFY(!d->isVisible() && d->showPending());
            d->hide();
            QVERIFY(!d->showPending());
            d->show();
            QVERIFY(d->showPending());
            QTRY_VERIFY_WITH_TIMEOUT(d->isVisible(), 2000);
            QVERIFY(!d->showPending());
            d->hide();                      // and once more after it was shown: it comes back at once (shown once)
            d->show();
            QVERIFY(d->isVisible());
        }
    }
    // a real deletion: the window of "Excluindo" has Cancel, no Pausar (libfm's delete job has no pause), and Cancel stops the job between items
    void cancelOnTheDeleteWindowStopsTheRealDeletionBetweenItemsAndPausarIsNotOffered() {
        const QString dir = root_.filePath(QStringLiteral("cancel-del"));
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/locked")));
        const QStringList names{QStringLiteral("a-locked"), QStringLiteral("b.txt"), QStringLiteral("c.txt"), QStringLiteral("d.txt")};
        // item 1 cannot be deleted (its folder is read-only): the job raises an error and WAITS for the answer, which is when the user clicks Cancel
        QVERIFY(writeFile(dir + QStringLiteral("/locked/a-locked"), 10));
        for(int i = 1; i < names.size(); ++i) QVERIFY(writeFile(dir + QLatin1Char('/') + names[i], 10));
        QVERIFY(QFile::setPermissions(dir + QStringLiteral("/locked"), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const auto unlock = qScopeGuard([&] { QFile::setPermissions(dir + QStringLiteral("/locked"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); });
        Fm::FilePathList list{fp(dir + QStringLiteral("/locked/a-locked")), fp(dir + QStringLiteral("/b.txt")), fp(dir + QStringLiteral("/c.txt")), fp(dir + QStringLiteral("/d.txt"))};
        Fm::FileOperation::setDialogFactory(&createExplorerTransferDialog);
        ExplorerTransferDialog::setExtraShowDelayMs(0);
        bool offeredPause = true, hadCancel = false, cancelled = false;
        QString remainingLine;
        ExplorerConflictDialog::Script script;
        script.choicePage = [&](ExplorerConflictDialog::Kind) {
            // the error page is up and the job is blocked on it: the window of the operation is there; click its Cancel, then answer Ignorar
            for(QWidget* w : QApplication::topLevelWidgets()) {
                auto* d = qobject_cast<ExplorerTransferDialog*>(w);
                if(!d || !d->isVisible()) continue;
                auto* pause = d->findChild<QAbstractButton*>(QStringLiteral("pauseButton"));
                offeredPause = pause && pause->isVisibleTo(d);
                auto* cancel = d->findChild<QAbstractButton*>(QStringLiteral("transferCancelButton"));
                hadCancel = cancel && cancel->isVisibleTo(d) && cancel->isEnabled();
                d->setFilesProcessed(1, 4);       // libfm's tick: the remaining line names the bytes the delete job knows (measured: "27.017 (26,3 KB)")
                remainingLine = d->findChild<QLabel*>(QStringLiteral("transferDetailItems"))->text();
                if(hadCancel) { cancel->click(); cancelled = true; }
            }
            return ExplorerConflictDialog::Result::Skip;
        };
        ExplorerConflictDialog::setScriptForTesting(&script);
        const auto restore = qScopeGuard([] { ExplorerConflictDialog::setScriptForTesting(nullptr); Fm::FileOperation::setDialogFactory(nullptr); ExplorerTransferDialog::setExtraShowDelayMs(ExplorerTransferDialog::kExtraShowDelayMs); });
        Prompts::setOperationHook({});
        QPointer<Fm::FileOperation> op = Prompts::deleteFiles(list, false);
        QVERIFY(op);
        QTRY_VERIFY_WITH_TIMEOUT(op.isNull(), 8000);       // the operation destroys itself when the job ended
        QVERIFY2(hadCancel, "the window of the deletion had no usable Cancelar");
        QVERIFY2(!offeredPause, "Pausar is offered for a deletion the engine cannot pause");
        QVERIFY(cancelled);
        QVERIFY2(QRegularExpression(QStringLiteral("^Itens restantes: [0-9.]+ \\([0-9,.]+ (bytes|KB)\\)$")).match(remainingLine).hasMatch(), qPrintable(remainingLine));
        QVERIFY2(QFileInfo::exists(dir + QStringLiteral("/c.txt")) && QFileInfo::exists(dir + QStringLiteral("/d.txt")), "Cancelar did not stop the deletion between items");
    }

    // contrast >= 4.5:1 measured on the pixels of the delete window, light and dark, with the application's real style sheet on the active window
    void theDeleteWindowIsLegibleInLightAndDarkWithTheRealStyleSheet() {
        ExplorerTransferDialog::setExtraShowDelayMs(0);
        const QPalette old = QApplication::palette();
        const QString oldSheet = qApp->styleSheet();
        const auto restore = qScopeGuard([&] { ExplorerTransferDialog::setExtraShowDelayMs(ExplorerTransferDialog::kExtraShowDelayMs); QApplication::setPalette(old); qApp->setStyleSheet(oldSheet); });
        const QString f = makeFile(QStringLiteral("legible.dat"));
        const Fm::FilePathList list{fp(f)};
        QStringList problems;
        for(const bool dark : {false, true}) {
            QApplication::setPalette(appPaletteOf(dark));
            qApp->setStyleSheet(PCManFM::explorerStyleSheet(dark));       // the real `QWidget { color: ... }` cascades into every window of the app
            for(const bool expanded : {false, true})
                for(const auto type : {Fm::FileOperation::Delete, Fm::FileOperation::Trash}) {
                    Fm::FileOperation op(type, list);
                    std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
                    d->setDarkTheme(dark);
                    d->setSourceFiles(list);
                    d->setCurFile(f);
                    qint64 now = 0;
                    d->setClockForTesting([&now] { return now; });
                    d->setFilesProcessed(0, 30021);
                    for(int i = 1; i <= 5; ++i) { now += 1000; d->setFilesProcessed(quint64(i) * 3000, 30021); }
                    d->setPercent(50); d->setRemainingTime(5);
                    d->setDetailsExpanded(expanded, false);
                    d->show();
                    QVERIFY(QTest::qWaitForWindowExposed(d.get()));
                    QTest::qWait(40);
                    const QPixmap pm = d->grab();
                    const QString tag = QStringLiteral("dark=%1 expanded=%2 type=%3").arg(dark).arg(expanded).arg(int(type));
                    const auto check = [&](const QString& what, QWidget* w, double min) {
                        if(!w || !w->isVisibleTo(d.get())) { problems << tag + QStringLiteral(" ") + what + QStringLiteral(": not visible"); return; }
                        const QRect r = QRect(w->mapTo(d.get(), QPoint(0, 0)), w->size()).translated(-d->chrome()->margin(), -d->chrome()->margin());
                        const Ink i = inkOf(pm, r.translated(d->chrome()->margin(), d->chrome()->margin()));
                        if(i.ratio < min) problems << QStringLiteral("%1 %2: %3 on %4 = %5:1").arg(tag, what, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2);
                    };
                    check(QStringLiteral("summary"), d->findChild<QLabel*>(QStringLiteral("transferSummary")), 4.5);
                    check(QStringLiteral("percent"), d->findChild<QLabel*>(QStringLiteral("transferPercent")), 4.5);
                    check(QStringLiteral("details button"), d->findChild<QAbstractButton*>(QStringLiteral("transferDetailsButton")), 4.5);
                    if(expanded) for(const char* n : {"transferDetailName", "transferDetailRemaining", "transferDetailItems"}) check(QString::fromLatin1(n), d->findChild<QLabel*>(QString::fromLatin1(n)), 4.5);
                    check(QStringLiteral("cancel glyph"), d->findChild<QAbstractButton*>(QStringLiteral("transferCancelButton")), 3.0);
                }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }
    // captures of the delete window ("Excluindo 30.021 itens de f4", the VM's w11-ref/5-excluindo) in both themes, collapsed and expanded, running and paused
    void capturesOfTheDeleteWindow() {
        const QString shots = qEnvironmentVariable("FILEPROMPTS_SHOTS");
        if(shots.isEmpty()) QSKIP("FILEPROMPTS_SHOTS not set");
        ExplorerTransferDialog::setExtraShowDelayMs(0);
        const auto restore = qScopeGuard([] { ExplorerTransferDialog::setExtraShowDelayMs(ExplorerTransferDialog::kExtraShowDelayMs); });
        const QString dir = root_.filePath(QStringLiteral("f4"));
        QVERIFY(QDir().mkpath(dir));
        const QString f = dir + QStringLiteral("/f1127.dat");
        QVERIFY(writeFile(f, 10));
        const Fm::FilePathList list{fp(f)};
        for(const bool dark : {false, true})
            for(const bool expanded : {false, true})
                for(const bool paused : {false, true}) {
                    if(paused && !expanded) continue;
                    Fm::FileOperation op(Fm::FileOperation::Delete, list);
                    std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
                    d->setDarkTheme(dark);
                    d->setSourceFiles(list);
                    d->setCurFile(f);
                    qint64 now = 0;
                    d->setClockForTesting([&now] { return now; });
                    d->setFilesProcessed(0, 30021);
                    for(int i = 1; i <= 7; ++i) { now += 1000; d->setFilesProcessed(quint64(i) * 3000, 30021); }
                    d->setPercent(70);
                    d->setRemainingTime(5);
                    d->setDetailsExpanded(expanded, false);
                    d->speedGraph()->setCurrentSpeed(1047);
                    if(paused) d->applyTransferState(ExplorerTransferController::State::Paused, true);
                    d->show();
                    QVERIFY(QTest::qWaitForWindowExposed(d.get()));
                    QTest::qWait(60);
                    d->grab().save(QDir(shots).filePath(QStringLiteral("excluindo-%1-%2%3-dpr%4.png").arg(dark ? QStringLiteral("dark") : QStringLiteral("light"), expanded ? QStringLiteral("expanded") : QStringLiteral("collapsed"), paused ? QStringLiteral("-paused") : QString()).arg(qApp->devicePixelRatio())));
                }
    }

    // ---- the settings, through the real main window ----------------------------------------------------------------------------------
    void theMainWindowHonoursConfirmTrashConfirmDeleteAndUseTrash() {
        auto& settings = static_cast<Application*>(qApp)->settings();
        const bool useTrash = settings.useTrash(), confirmTrash = settings.confirmTrash(), confirmDelete = settings.confirmDelete();
        const auto restore = qScopeGuard([&] { settings.setUseTrash(useTrash); settings.setConfirmTrash(confirmTrash); settings.setConfirmDelete(confirmDelete); });
        QCOMPARE(Settings().confirmTrash(), false);          // the defaults stay what they were: Delete -> Recycle Bin does not ask (Windows) ...
        QCOMPARE(Settings().confirmDelete(), true);          // ... and a permanent deletion does
        QCOMPARE(Settings().useTrash(), true);
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString f = dir.filePath(QStringLiteral("a.txt"));
        QVERIFY(writeFile(f));
        MainWindow window(fp(dir.path()));
        window.show(); QVERIFY(QTest::qWaitForWindowExposed(&window)); window.activateWindow();
        auto* model = window.currentPage()->folderView()->model();
        for(int i = 0; i < 100 && model->rowCount() < 1; ++i) QTest::qWait(20);
        QVERIFY(model->rowCount() >= 1);
        window.currentPage()->selectAll();
        QTest::qWait(450);                                    // libfm-qt coalesces selection events for 200 ms
        const auto press = [&](Qt::KeyboardModifiers m, std::function<void(ExplorerMessageBox*)> act, bool* seen) {
            ops_.clear();
            window.activateWindow();
            QTRY_VERIFY(window.isActiveWindow());       // after a box closed the activation comes back a moment later
            Driver d(std::move(act));
            QTest::keyClick(&window, Qt::Key_Delete, m);
            QTest::qWait(150);
            *seen = d.seen();
        };
        bool seen = true;
        // Delete, useTrash, ConfirmTrash off (the default): Recycle Bin at once, no box
        settings.setUseTrash(true); settings.setConfirmTrash(false); settings.setConfirmDelete(true);
        press(Qt::NoModifier, [](ExplorerMessageBox* b) { b->close(); }, &seen);
        QVERIFY2(!seen, "Delete asked although ConfirmTrash is off");
        QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::MoveToTrash);
        // Delete, ConfirmTrash on: the Windows box; No leaves everything, Yes (after the shield) trashes
        settings.setConfirmTrash(true);
        QString text;
        press(Qt::NoModifier, [&](ExplorerMessageBox* b) { text = b->spec().title + QLatin1Char('|') + b->spec().text; b->button(QMessageBox::No)->click(); }, &seen);
        QVERIFY(seen); QVERIFY(ops_.isEmpty());
        QCOMPARE(text, QStringLiteral("Excluir Arquivo|Tem certeza de que deseja mover este arquivo para a Lixeira?"));
        // the default button is No: Enter after the shield does NOT trash; Yes by the accelerator does
        press(Qt::NoModifier, [](ExplorerMessageBox* b) { QTest::qWait(450); tapKey(b, Qt::Key_Return); }, &seen);
        QVERIFY(seen); QVERIFY(ops_.isEmpty());
        press(Qt::NoModifier, [](ExplorerMessageBox* b) { QTest::qWait(450); tapKey(b, Qt::Key_S); }, &seen);
        QVERIFY(seen); QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::MoveToTrash);
        // the user turns the option on (this very window, no restart): Yes is the default and Enter trashes
        yesDefault(true);
        press(Qt::NoModifier, [](ExplorerMessageBox* b) { QTest::qWait(450); tapKey(b, Qt::Key_Return); }, &seen);
        QVERIFY(seen); QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::MoveToTrash);
        yesDefault(false);
        // Shift+Delete, ConfirmDelete on: "permanentemente", No is the default, an early Enter does nothing, a late Enter answers No
        text.clear();
        press(Qt::ShiftModifier, [&](ExplorerMessageBox* b) {
            text = b->spec().text;
            QVERIFY(b->panel()->defaultButton() == b->panel()->buttonForId(QMessageBox::No));
            QVERIFY(b->focusWidget() == static_cast<QWidget*>(b->button(QMessageBox::No)));
            tapKey(b, Qt::Key_Return);
            QTest::qWait(30);
            QVERIFY(promptBox() == b);
            b->button(QMessageBox::No)->click();
        }, &seen);
        QVERIFY(seen); QVERIFY(ops_.isEmpty());
        QCOMPARE(text, QStringLiteral("Tem certeza de que deseja excluir este arquivo permanentemente?"));
        press(Qt::ShiftModifier, [](ExplorerMessageBox* b) { QTest::qWait(450); tapKey(b, Qt::Key_Return); }, &seen);
        QVERIFY(seen); QVERIFY2(ops_.isEmpty(), "Enter with Não as the default deleted");
        yesDefault(true);
        press(Qt::ShiftModifier, [](ExplorerMessageBox* b) {
            QVERIFY(b->panel()->defaultButton() == b->panel()->buttonForId(QMessageBox::Yes));
            tapKey(b, Qt::Key_Return);                       // inside the shield, also with Yes as the default: nothing
            QTest::qWait(30);
            QVERIFY(promptBox() == b);
            QTest::qWait(450); tapKey(b, Qt::Key_Return);
        }, &seen);
        QVERIFY(seen); QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::DeletePermanently);
        yesDefault(false);
        // ConfirmDelete off: permanent deletion without a question, as the user chose
        settings.setConfirmDelete(false);
        press(Qt::ShiftModifier, [](ExplorerMessageBox* b) { b->close(); }, &seen);
        QVERIFY(!seen); QCOMPARE(ops_.size(), 1); QCOMPARE(ops_[0].first, Kind::DeletePermanently);
        // UseTrash off: Delete is a permanent deletion and follows ConfirmDelete
        settings.setUseTrash(false); settings.setConfirmDelete(true);
        press(Qt::NoModifier, [](ExplorerMessageBox* b) { b->button(QMessageBox::No)->click(); }, &seen);
        QVERIFY(seen); QVERIFY(ops_.isEmpty());
        QVERIFY(QFileInfo::exists(f));
    }

    // ---- the option that makes Yes the default button (message-boxes.md §11.4): off by default, saved, read again ---------------------
    void theOptionIsOffInAFreshConfigurationAndIsSavedAndReloaded() {
        QCOMPARE(Settings().confirmDeleteYesDefault(), false);          // a brand-new Settings: the safe answer is the default
        const QString profile = QStringLiteral("fileprompts-option");
        Settings fresh;
        fresh.load(profile);                                              // no file yet
        QVERIFY(!fresh.confirmDeleteYesDefault());
        const QString file = fresh.profileDir(profile) + QStringLiteral("/settings.conf");
        QVERIFY(QDir().mkpath(fresh.profileDir(profile)));
        // an older file that never heard of the key reads as off
        { QSettings raw(file, QSettings::IniFormat); raw.setValue(QStringLiteral("Behavior/ConfirmDelete"), true); raw.sync(); }
        Settings old; old.load(profile);
        QVERIFY(!old.confirmDeleteYesDefault());
        old.setConfirmDeleteYesDefault(true);
        QVERIFY(old.save(profile));
        QSettings raw(file, QSettings::IniFormat);
        QVERIFY(raw.contains(QStringLiteral("Behavior/ConfirmDeleteYesDefault")));
        QCOMPARE(raw.value(QStringLiteral("Behavior/ConfirmDeleteYesDefault")).toString(), QStringLiteral("true"));
        Settings again; again.load(profile);
        QVERIFY(again.confirmDeleteYesDefault());
        again.setConfirmDeleteYesDefault(false);
        QVERIFY(again.save(profile));
        raw.sync();
        QCOMPARE(raw.value(QStringLiteral("Behavior/ConfirmDeleteYesDefault")).toString(), QStringLiteral("false"));
        Settings third; third.load(profile);
        QVERIFY(!third.confirmDeleteYesDefault());
        QFile::remove(file);
    }
    void thePreferencesWindowOffersTheOptionOffByDefaultSavesItAndShowsItAgain() {
        auto& settings = static_cast<Application*>(qApp)->settings();
        const bool before = settings.confirmDeleteYesDefault();
        const auto restore = qScopeGuard([&] { settings.setConfirmDeleteYesDefault(before); settings.save(); });
        settings.setConfirmDeleteYesDefault(false);
        const QString diskKey = QStringLiteral("Behavior/ConfirmDeleteYesDefault");
        const auto onDisk = [&] {
            QSettings raw(settings.profileDir(settings.profileName()) + QStringLiteral("/settings.conf"), QSettings::IniFormat);
            return raw.value(diskKey, false).toBool();
        };
        const auto open = [&]() {
            QPointer<PreferencesDialog> dlg = new PreferencesDialog(QStringLiteral("behavior"));
            dlg->show();
            if(!QTest::qWaitForWindowExposed(dlg.data())) { delete dlg.data(); return QPointer<PreferencesDialog>(); }
            return dlg;
        };
        {
            QPointer<PreferencesDialog> dlg = open();
            QVERIFY(dlg);
            const auto close = qScopeGuard([&] { delete dlg.data(); });
            auto* option = dlg->findChild<QCheckBox*>(QStringLiteral("confirmYesDefault"));
            QVERIFY2(option, "the option is not in the Preferences window");
            QVERIFY(option->isVisible() && option->isEnabled());
            QVERIFY2(!option->isChecked(), "the option must be OFF in a fresh configuration");
            QCOMPARE(option->text(), QStringLiteral("Usar \"Sim\" como botão padrão nas confirmações de exclusão"));
            QVERIFY(option->toolTip().contains(QStringLiteral("padrão seguro")) && option->toolTip().contains(QStringLiteral("\"Não\"")));
            QVERIFY2(option->sizeHint().width() <= option->width(), "the option text is clipped");
            // beside the other confirmation options, in the same group
            auto* confirmDelete = dlg->findChild<QCheckBox*>(QStringLiteral("configmDelete"));
            auto* confirmTrash = dlg->findChild<QCheckBox*>(QStringLiteral("confirmTrash"));
            QVERIFY(confirmDelete && confirmTrash);
            QCOMPARE(option->parentWidget(), confirmDelete->parentWidget());
            QCOMPARE(option->parentWidget(), confirmTrash->parentWidget());
            option->click();
            QVERIFY(option->isChecked());
            QVERIFY2(!settings.confirmDeleteYesDefault(), "the option took effect before OK / Apply");
            dlg->accept();
        }
        QVERIFY(settings.confirmDeleteYesDefault());
        QVERIFY2(onDisk(), "the option was not written to the settings file");
        {   // reopened: it shows the saved value; turn it off again
            QPointer<PreferencesDialog> dlg = open();
            QVERIFY(dlg);
            const auto close = qScopeGuard([&] { delete dlg.data(); });
            auto* option = dlg->findChild<QCheckBox*>(QStringLiteral("confirmYesDefault"));
            QVERIFY(option && option->isChecked());
            option->click();
            dlg->accept();
        }
        QVERIFY(!settings.confirmDeleteYesDefault());
        QVERIFY(!onDisk());
        {
            QPointer<PreferencesDialog> dlg = open();
            QVERIFY(dlg);
            const auto close = qScopeGuard([&] { delete dlg.data(); });
            QVERIFY(!dlg->findChild<QCheckBox*>(QStringLiteral("confirmYesDefault"))->isChecked());
        }
    }
    void theOptionIsTranslatedAndLeavesNoPortugueseInEnglish() {
        useEnglish(true);
        const auto remove = qScopeGuard([&] { useEnglish(false); });
        PreferencesDialog dlg(QStringLiteral("behavior"));
        auto* option = dlg.findChild<QCheckBox*>(QStringLiteral("confirmYesDefault"));
        QVERIFY(option);
        QCOMPARE(option->text(), QStringLiteral("Use \"Yes\" as the default button in delete confirmations"));
        QVERIFY(option->toolTip().contains(QStringLiteral("safe default")) && option->toolTip().contains(QStringLiteral("\"No\"")));
        static const QRegularExpression pt(QStringLiteral("\\bUsar\\b|bot[ãa]o|padr[ãa]o|confirma[çc]|exclus[ãa]o|Desligado|\\bLigado|\\bfoco\\b|\\bN[ãa]o\\b|\\bSim\\b"));
        QVERIFY2(!pt.match(option->text() + option->toolTip()).hasMatch(), qPrintable(option->text() + option->toolTip()));
    }

    // ---- text fit (the CTest matrix sets DPR and the font scale) ------------------------------------------------------------------
    void textFit() {
        Prompts::Facts file; file.valid = true; file.name = QStringLiteral("relatorio-trimestral-final-revisado-2026-versao-definitiva-do-ano-com-um-nome-absurdamente-comprido.txt");
        file.size = 123456789; file.modified = 1795000000;
        file.originalPath = QStringLiteral("/home/usuario/Documentos/Pasta com nome muito comprido/Subpasta/relatorio-trimestral-final-revisado-2026-versao-definitiva.txt");
        Prompts::Facts dir = file; dir.isDir = true; dir.created = 1795000000; dir.originalPath.clear();
        // plans are built inside the loop: the language of the moment applies
        const auto plans = [&] {
            return QList<Prompts::Plan>{
                Prompts::plan(Kind::MoveToTrash, 1, file), Prompts::plan(Kind::MoveToTrash, 1, dir), Prompts::plan(Kind::MoveToTrash, 123456, {}),
                Prompts::plan(Kind::DeletePermanently, 1, file), Prompts::plan(Kind::DeletePermanently, 1, dir), Prompts::plan(Kind::DeletePermanently, 3, {}),
                Prompts::plan(Kind::EmptyTrash, 1, file), Prompts::plan(Kind::EmptyTrash, 50, {}), Prompts::plan(Kind::EmptyTrash, -1, {})};
        };
        QStringList problems;
        int n = 0, checked = 0;
        for(const bool english : {false, true}) {
            useEnglish(english);
            const auto remove = qScopeGuard([&] { useEnglish(false); });
            for(const bool dark : {false, true}) {
                Prompts::setAppearance(dark ? ExplorerMessageBoxSpec::Appearance::Dark : ExplorerMessageBoxSpec::Appearance::Light);
                yesDefault(dark);          // light with the default option (No), dark with Yes as the default: both states are audited
                for(const Prompts::Plan& p : plans()) {
                    ExplorerMessageBox box;
                    Prompts::configure(box, p, qApp->devicePixelRatio());
                    box.show();
                    QVERIFY(QTest::qWaitForWindowExposed(&box));
                    TextFit::Audit a(QStringLiteral("fileprompt(%1,%2,%3)").arg(english).arg(dark).arg(n));
                    a.run(&box);
                    for(const auto& i : a.issues()) problems << i.str();
                    checked += a.checked();
                    const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
                    if(box.width() > avail.width() || box.height() > avail.height()) problems << QStringLiteral("box %1 larger than the screen").arg(n);
                    auto* l = box.panel()->textLabel();
                    if(l->heightForWidth(l->width()) > l->height()) problems << QStringLiteral("text label %1 too short").arg(n);
                    ++n;
                }
            }
        }
        // the Preferences window, behaviour page, where the option lives (pt-BR and English: the option text is the longest of its group)
        for(const bool english : {false, true}) {
            useEnglish(english);
            const auto remove = qScopeGuard([&] { useEnglish(false); });
            QPointer<PreferencesDialog> dlg = new PreferencesDialog(QStringLiteral("behavior"));
            const auto close = qScopeGuard([&] { delete dlg.data(); });
            dlg->show();
            QVERIFY(QTest::qWaitForWindowExposed(dlg.data()));
            auto* option = dlg->findChild<QCheckBox*>(QStringLiteral("confirmYesDefault"));
            QVERIFY(option && option->isVisible());
            if(option->sizeHint().width() > option->width()) problems << QStringLiteral("preferences option %1 clipped").arg(english);
            TextFit::Audit a(QStringLiteral("preferences(%1)").arg(english));
            a.run(dlg.data());
            for(const auto& i : a.issues()) problems << i.str();
            checked += a.checked();
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY(checked > n * 3);
    }

    // ---- captures for the eye (FILEPROMPTS_SHOTS=<dir>) ----------------------------------------------------------------------------
    void captures() {
        const QString dir = qEnvironmentVariable("FILEPROMPTS_SHOTS");
        if(dir.isEmpty()) QSKIP("FILEPROMPTS_SHOTS not set");
        QDir().mkpath(dir);
        Prompts::Facts file; file.valid = true; file.name = QStringLiteral("documento.txt"); file.size = 1917;
        file.modified = QDateTime(QDate(2026, 11, 25), QTime(22, 46)).toSecsSinceEpoch();
        Prompts::Facts folder; folder.valid = true; folder.isDir = true; folder.name = QStringLiteral("Pasta com conteudo");
        folder.created = QDateTime(QDate(2026, 11, 25), QTime(22, 50)).toSecsSinceEpoch();
        Prompts::Facts bin = file; bin.originalPath = QStringLiteral("/home/pedro/w8-fixture/mb/light-d1e-del-1file-enter");
        struct C { QString key; Kind kind; int n; Prompts::Facts f; };
        const QList<C> all = {
            {QStringLiteral("d1-trash-file"), Kind::MoveToTrash, 1, file}, {QStringLiteral("d2-trash-folder"), Kind::MoveToTrash, 1, folder},
            {QStringLiteral("d3-trash-3"), Kind::MoveToTrash, 3, {}}, {QStringLiteral("s1-perm-file"), Kind::DeletePermanently, 1, file},
            {QStringLiteral("s2-perm-folder"), Kind::DeletePermanently, 1, folder}, {QStringLiteral("s3-perm-3"), Kind::DeletePermanently, 3, {}},
            {QStringLiteral("e1-empty-1"), Kind::EmptyTrash, 1, bin}, {QStringLiteral("e3-empty-3"), Kind::EmptyTrash, 3, {}},
            {QStringLiteral("e50-empty-50"), Kind::EmptyTrash, 50, {}},
        };
        // one file per box: <box>-<light|dark>-<pt|en>-<nao|sim>.png, "nao" = the app default, "sim" = the option turned on
        for(const bool english : {false, true}) {
            useEnglish(english);
            const auto remove = qScopeGuard([&] { useEnglish(false); });
            for(const bool dark : {false, true}) {
                Prompts::setAppearance(dark ? ExplorerMessageBoxSpec::Appearance::Dark : ExplorerMessageBoxSpec::Appearance::Light);
                for(const bool yes : {false, true}) {
                    yesDefault(yes);
                    for(const C& c : all) {
                        ExplorerMessageBox box;
                        Prompts::configure(box, Prompts::plan(c.kind, c.n, c.f), qApp->devicePixelRatio());
                        box.show();
                        QVERIFY(QTest::qWaitForWindowExposed(&box));
                        QTest::qWait(60);
                        box.panel()->grab().save(QStringLiteral("%1/%2-%3-%4-%5.png").arg(dir, c.key, dark ? QStringLiteral("dark") : QStringLiteral("light"), english ? QStringLiteral("en") : QStringLiteral("pt"), yes ? QStringLiteral("sim") : QStringLiteral("nao")));
                    }
                }
            }
            // the Preferences window with the option, off (the default) and on
            for(const bool yes : {false, true}) {
                yesDefault(yes);
                PreferencesDialog dlg(QStringLiteral("behavior"));
                dlg.setAttribute(Qt::WA_DeleteOnClose, false);
                dlg.show();
                QVERIFY(QTest::qWaitForWindowExposed(&dlg));
                QTest::qWait(80);
                dlg.grab().save(QStringLiteral("%1/preferences-%2-%3.png").arg(dir, english ? QStringLiteral("en") : QStringLiteral("pt"), yes ? QStringLiteral("on") : QStringLiteral("off")));
            }
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    const QByteArray origHome = qgetenv("HOME"), origData = qgetenv("XDG_DATA_HOME");
    g_privateSession = !origHome.isEmpty() && !origData.isEmpty() && !origData.startsWith(QByteArray(origHome + QByteArray("/.local"))) && qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    if(!g_privateSession) qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());     // else: the bin the session's GVfs sees
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    qunsetenv("EXPLORER_MSGBOX_SKIN");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("fileprompts-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    FilePromptsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_fileprompts.moc"
