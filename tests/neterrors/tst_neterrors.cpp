// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Lote L4: GIO errors -> the Windows 11 boxes measured in the VM (docs/fidelity/net-errors.md).
//  * the PURE table (Input -> BoxSpec): code, texts pt-BR / en-US, buttons, default, Esc, Windows code, inferred flag;
//  * the boxes (ExplorerMessageBox): Esc / X / Alt+F4 are safe, "Continuar" does nothing but close, Retry runs once;
//  * a REAL tab (MainWindow): a folder without permission, a typed path that does not exist, several in a row, a remote scheme;
//    the tab goes back to the previous folder, the breadcrumb too, and the history gets nothing; one non-modal box per tab;
//  * mount / eject failures of Este Computador;
//  * pixels: contrast >= 4.5:1 with the REAL style sheet of the app (light and dark), text fit, DPR 1 / 1.5 / 2.
#include "application.h"
#include "explorerchrome.h"
#include "explorercomputerpage.h"
#include "explorerdialogchrome.h"
#include "explorermessagebox.h"
#include "explorerneterrors.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/pathedit.h>

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QScreen>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <QWindow>
#include <QtTest>
#include <gio/gio.h>
#include <cmath>
#include <unistd.h>

using namespace PCManFM;
namespace NE = PCManFM::ExplorerNetErrors;
using Spec = ExplorerMessageBoxSpec;

namespace {
qreal dprNow() { return qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble(); }

QList<ExplorerMessageBox*> visibleBoxes() {
    QList<ExplorerMessageBox*> out;
    for(QWidget* w : QApplication::topLevelWidgets())
        if(auto* b = qobject_cast<ExplorerMessageBox*>(w); b && b->isVisible()) out << b;
    return out;
}
ExplorerMessageBox* theBox() {
    const auto boxes = visibleBoxes();
    return boxes.size() == 1 ? boxes.first() : nullptr;
}
void closeAllBoxes() {
    for(ExplorerMessageBox* b : visibleBoxes()) { b->hide(); b->deleteLater(); }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}
QStringList buttonTexts(ExplorerMessageBox* b) {
    QStringList out;
    for(QAbstractButton* x : b->panel()->buttons()) out << x->text();
    return out;
}
QString show(QWidget* w) {
    w->show();
    if(!QTest::qWaitForWindowExposed(w)) return QStringLiteral("not exposed");
    QCoreApplication::processEvents();
    return QString();
}
Fm::FilePath fp(const QString& path) { return Fm::FilePath::fromLocalPath(path.toUtf8().constData()); }

// ---- legibility measured on pixels (WCAG contrast ratio), like tests/msgbox ---------------------------------------------------------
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

// One input per kind of box, with a name long enough to wrap and one that is short.
struct Sample { const char* name; NE::Input in; };
QList<Sample> samples() {
    auto make = [](NE::Operation op, int code, const QString& scheme, const QString& typed, const QString& location, const QString& name, const QString& msg = QString()) {
        NE::Input in;
        in.operation = op; in.code = code; in.scheme = scheme; in.typedText = typed; in.location = location; in.name = name; in.message = msg;
        return in;
    };
    return {
        {"notfound", make(NE::Operation::Navigate, G_IO_ERROR_NOT_FOUND, QString(), QStringLiteral("c:\\naoexiste"), QStringLiteral("/naoexiste"), QStringLiteral("naoexiste"))},
        {"notfound-pipe", make(NE::Operation::Navigate, G_IO_ERROR_NOT_FOUND, QString(), QStringLiteral("a|b"), QStringLiteral("/a|b"), QStringLiteral("a|b"))},
        {"notfound-long", make(NE::Operation::Navigate, G_IO_ERROR_NOT_FOUND, QString(), QStringLiteral("/home/usuario/Documentos/Pasta com nome muito comprido/Subpasta/relatorio-trimestral-final-revisado-2026-versao-definitiva"), QString(), QString())},
        {"permission", make(NE::Operation::Navigate, G_IO_ERROR_PERMISSION_DENIED, QString(), QString(), QStringLiteral("/home/u/semacesso"), QStringLiteral("semacesso"))},
        {"permission-long", make(NE::Operation::Navigate, G_IO_ERROR_PERMISSION_DENIED, QString(), QString(), QStringLiteral("/x"), QStringLiteral("Uma pasta com um nome muito comprido que não cabe na faixa de título da caixa de diálogo"))},
        {"network-name", make(NE::Operation::Navigate, G_IO_ERROR_HOST_NOT_FOUND, QStringLiteral("smb"), QStringLiteral("\\\\servidor-inexistente\\x"), QStringLiteral("smb://servidor-inexistente/x"), QStringLiteral("x"))},
        {"network-path", make(NE::Operation::Navigate, G_IO_ERROR_TIMED_OUT, QStringLiteral("sftp"), QString(), QStringLiteral("sftp://host.lan/home/pedro"), QStringLiteral("pedro"))},
        {"network-long", make(NE::Operation::Navigate, G_IO_ERROR_HOST_NOT_FOUND, QStringLiteral("smb"), QString(), QStringLiteral("smb://um-servidor-com-um-nome-extremamente-comprido.exemplo.invalido/compartilhamento-com-nome-longo/subpasta"), QString())},
        {"folder-in-use", make(NE::Operation::Navigate, G_IO_ERROR_BUSY, QString(), QString(), QStringLiteral("/mnt/dados"), QStringLiteral("dados"))},
        {"device-in-use", make(NE::Operation::Eject, G_IO_ERROR_BUSY, QString(), QString(), QString(), QStringLiteral("KINGSTON"))},
        {"unavailable", make(NE::Operation::Navigate, G_IO_ERROR_NOT_MOUNTED, QString(), QString(), QStringLiteral("/media/pedro/DISCO"), QStringLiteral("DISCO"))},
        {"generic", make(NE::Operation::Navigate, G_IO_ERROR_NOT_SUPPORTED, QString(), QString(), QStringLiteral("/x"), QStringLiteral("x"), QStringLiteral("Operation not supported"))},
    };
}

// A tab that is on `root`, with a window that is exposed.
struct Window {
    std::unique_ptr<MainWindow> w;
    Fm::FilePath root;
    explicit Window(const QString& dir) : w(new MainWindow(fp(dir))), root(fp(dir)) {}
    TabPage* page() { return w->currentPage(); }
};
}  // namespace

// A source of Este Computador whose eject fails with GIO's BUSY.
class FailingSource : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> list;
    int ejects = 0;
    QList<ExplorerDriveEntry> entries() const override { return list; }
    void refresh() override {}
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
    void eject(const QString& id) override {
        ++ejects;
        NE::Input in;
        in.operation = NE::Operation::Eject;
        in.code = G_IO_ERROR_BUSY;
        for(const auto& e : list) if(e.id == id) in.name = e.name;
        Q_EMIT operationFailed(in, [this, id] { eject(id); });
    }
};

class NetErrorsTest : public QObject {
    Q_OBJECT
    QString shotDir_;
    void save(const QPixmap& pm, const QString& name) {
        if(shotDir_.isEmpty()) return;
        pm.save(QStringLiteral("%1/%2-dpr%3.png").arg(shotDir_, name).arg(dprNow()));
    }

private Q_SLOTS:
    void initTestCase() {
        shotDir_ = qEnvironmentVariable("NETERRORS_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        qputenv("EXPLORER_MSGBOX_CHROME", "translucent");
        qputenv("EXPLORER_MSGBOX_SHADOW", "0");
    }
    void cleanup() { closeAllBoxes(); }

    // ---- the pure table ------------------------------------------------------------------------------------------------------------
    void mappingTable_data() {
        QTest::addColumn<int>("domain");
        QTest::addColumn<int>("code");
        QTest::addColumn<QString>("scheme");
        QTest::addColumn<int>("operation");
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("windowsCode");
        QTest::addColumn<bool>("failsNavigation");
        using D = NE::Domain; using O = NE::Operation;
        auto row = [](const char* name, D d, int code, const char* scheme, O op, const char* kind, const char* wc, bool fails) {
            QTest::newRow(name) << int(d) << code << QString::fromLatin1(scheme) << int(op) << QString::fromLatin1(kind) << QString::fromLatin1(wc) << fails;
        };
        row("not-found-local", D::Gio, G_IO_ERROR_NOT_FOUND, "", O::Navigate, "PathNotFound", "", true);
        row("not-found-file-scheme", D::Gio, G_IO_ERROR_NOT_FOUND, "file", O::Navigate, "PathNotFound", "", true);
        row("invalid-filename", D::Gio, G_IO_ERROR_INVALID_FILENAME, "", O::Navigate, "PathNotFound", "", true);
        row("filename-too-long", D::Gio, G_IO_ERROR_FILENAME_TOO_LONG, "", O::Navigate, "PathNotFound", "", true);
        row("invalid-argument", D::Gio, G_IO_ERROR_INVALID_ARGUMENT, "", O::Navigate, "PathNotFound", "", true);
        row("not-a-directory", D::Gio, G_IO_ERROR_NOT_DIRECTORY, "", O::Navigate, "PathNotFound", "", true);
        row("permission-local", D::Gio, G_IO_ERROR_PERMISSION_DENIED, "", O::Navigate, "NoPermission", "", true);
        row("permission-smb", D::Gio, G_IO_ERROR_PERMISSION_DENIED, "smb", O::Navigate, "NoPermission", "", true);
        row("not-found-smb", D::Gio, G_IO_ERROR_NOT_FOUND, "smb", O::Navigate, "NetworkError", "0x80070043", true);
        row("not-found-sftp-upper", D::Gio, G_IO_ERROR_NOT_FOUND, "SFTP", O::Navigate, "NetworkError", "0x80070043", true);
        row("host-not-found", D::Gio, G_IO_ERROR_HOST_NOT_FOUND, "smb", O::Navigate, "NetworkError", "0x80070043", true);
        row("host-not-found-no-scheme", D::Gio, G_IO_ERROR_HOST_NOT_FOUND, "", O::Navigate, "NetworkError", "0x80070043", true);
        row("timed-out", D::Gio, G_IO_ERROR_TIMED_OUT, "sftp", O::Navigate, "NetworkError", "0x80070035", true);
        row("connection-refused", D::Gio, G_IO_ERROR_CONNECTION_REFUSED, "sftp", O::Navigate, "NetworkError", "0x80070035", true);
        row("host-unreachable", D::Gio, G_IO_ERROR_HOST_UNREACHABLE, "smb", O::Navigate, "NetworkError", "0x80070035", true);
        row("network-unreachable", D::Gio, G_IO_ERROR_NETWORK_UNREACHABLE, "ftp", O::Navigate, "NetworkError", "0x80070035", true);
        row("not-connected", D::Gio, G_IO_ERROR_NOT_CONNECTED, "dav", O::Navigate, "NetworkError", "0x80070035", true);
        row("proxy-failed", D::Gio, G_IO_ERROR_PROXY_FAILED, "http", O::Navigate, "NetworkError", "0x80070035", true);
        row("not-mounted-remote", D::Gio, G_IO_ERROR_NOT_MOUNTED, "smb", O::Navigate, "NetworkError", "0x80070035", true);
        row("not-mounted-local", D::Gio, G_IO_ERROR_NOT_MOUNTED, "", O::Navigate, "Unavailable", "", true);
        row("failed-remote", D::Gio, G_IO_ERROR_FAILED, "smb", O::Navigate, "NetworkError", "0x80070035", true);
        row("failed-local", D::Gio, G_IO_ERROR_FAILED, "", O::Navigate, "Generic", "", false);
        row("busy-navigate", D::Gio, G_IO_ERROR_BUSY, "", O::Navigate, "FolderInUse", "", true);
        row("busy-eject", D::Gio, G_IO_ERROR_BUSY, "", O::Eject, "DeviceInUse", "", false);
        row("busy-mount", D::Gio, G_IO_ERROR_BUSY, "", O::Mount, "FolderInUse", "", false);
        row("cancelled", D::Gio, G_IO_ERROR_CANCELLED, "smb", O::Navigate, "None", "", false);
        row("failed-handled", D::Gio, G_IO_ERROR_FAILED_HANDLED, "smb", O::Mount, "None", "", false);
        row("is-directory", D::Gio, G_IO_ERROR_IS_DIRECTORY, "", O::Navigate, "Generic", "", false);
        row("not-supported", D::Gio, G_IO_ERROR_NOT_SUPPORTED, "", O::Navigate, "Generic", "", false);
        row("too-many-open", D::Gio, G_IO_ERROR_TOO_MANY_OPEN_FILES, "", O::Navigate, "Generic", "", false);
        row("permission-eject", D::Gio, G_IO_ERROR_PERMISSION_DENIED, "", O::Eject, "Generic", "", false);
        row("mount-not-found-smb", D::Gio, G_IO_ERROR_NOT_FOUND, "smb", O::Mount, "NetworkError", "0x80070043", false);
        row("mount-not-found-local", D::Gio, G_IO_ERROR_NOT_FOUND, "", O::Mount, "Unavailable", "", false);
        row("resolver-not-found", D::Resolver, G_RESOLVER_ERROR_NOT_FOUND, "smb", O::Mount, "NetworkError", "0x80070043", false);
        row("resolver-temporary", D::Resolver, G_RESOLVER_ERROR_TEMPORARY_FAILURE, "smb", O::Mount, "NetworkError", "0x80070035", false);
        row("resolver-internal", D::Resolver, G_RESOLVER_ERROR_INTERNAL, "smb", O::Mount, "Generic", "", false);
        row("other-domain", D::Other, 3, "", O::Navigate, "Generic", "", false);
    }
    void mappingTable() {
        QFETCH(int, domain); QFETCH(int, code); QFETCH(QString, scheme); QFETCH(int, operation);
        QFETCH(QString, kind); QFETCH(QString, windowsCode); QFETCH(bool, failsNavigation);
        NE::Input in;
        in.domain = NE::Domain(domain); in.code = code; in.scheme = scheme; in.operation = NE::Operation(operation);
        in.name = QStringLiteral("alvo"); in.location = QStringLiteral("/caminho/alvo");
        const NE::BoxSpec b = NE::boxFor(in);
        QCOMPARE(NE::kindName(b.kind), kind);
        QCOMPARE(b.windowsCode, windowsCode);
        // a mount / eject failure never rolls a tab back; a navigation one does (except the unmapped ones)
        QCOMPARE(b.failsNavigation, failsNavigation);
        if(b.kind == NE::Kind::None) { QVERIFY(b.buttons.isEmpty()); return; }
        QVERIFY(!b.title.isEmpty());
        QVERIFY(!b.text.isEmpty());
        QVERIFY(!b.buttons.isEmpty());
        int defaults = 0, escapes = 0;
        for(const auto& x : b.buttons) { defaults += x.isDefault; escapes += x.isEscape; QVERIFY(!x.text.isEmpty()); }
        QCOMPARE(defaults, 1);
        QCOMPARE(escapes, 1);
        QVERIFY(!b.key.isEmpty());
    }

    // Review M3/M4: what the user typed and the names of remote shares are text: the box is built PlainText and bidi / control characters are neutralised.
    void namesInTheBoxesAreNeutralisedAndPlain() {
        NE::Input in;
        in.code = G_IO_ERROR_NOT_FOUND;
        in.typedText = QStringLiteral("fdp\u202Etxt.exe <b>x</b>\u2066");
        NE::BoxSpec b = NE::boxFor(in);
        QVERIFY2(!b.text.contains(QChar(0x202E)) && !b.text.contains(QChar(0x2066)), qPrintable(b.text));
        QVERIFY(b.text.contains(QStringLiteral("<b>x</b>")));              // literal: the box shows it as text
        in = NE::Input();
        in.code = G_IO_ERROR_PERMISSION_DENIED;
        in.name = QStringLiteral("share\u202Egpj.exe");
        in.location = QStringLiteral("smb://h/share\u202Egpj.exe");
        b = NE::boxFor(in);
        const QString all = b.title + b.text + b.informative + b.details.join(QLatin1Char('|'));
        QVERIFY2(!all.contains(QChar(0x202E)), qPrintable(all));
    }

    // ---- the measured texts, pt-BR (the source language) --------------------------------------------------------------------------
    void measuredPortugueseTexts() {
        NE::Input in;
        in.code = G_IO_ERROR_NOT_FOUND;
        in.typedText = QStringLiteral("c:\\naoexiste");
        NE::BoxSpec b = NE::boxFor(in);   // M-D, "C:\naoexiste"
        QCOMPARE(b.title, QStringLiteral("Gerenciador de Arquivos"));
        QCOMPARE(b.text, QStringLiteral("O sistema não pode localizar 'c:\\naoexiste'. Verifique a ortografia e tente novamente."));
        QCOMPARE(b.buttons.size(), 1);
        QCOMPARE(b.buttons.first().text, QStringLiteral("OK"));
        QVERIFY(!b.inferred);
        in.typedText = QStringLiteral("a|b");
        QCOMPARE(NE::boxFor(in).text, QStringLiteral("O sistema não pode localizar 'a|b'. Verifique a ortografia e tente novamente."));

        in = NE::Input();   // w11-ref/1-pasta-sem-acesso
        in.code = G_IO_ERROR_PERMISSION_DENIED;
        in.name = QStringLiteral("semacesso");
        b = NE::boxFor(in);
        QCOMPARE(b.title, QStringLiteral("semacesso"));
        QCOMPARE(b.text, QStringLiteral("No momento, você não tem permissão para acessar esta pasta."));
        QCOMPARE(b.informative, QStringLiteral("Clique em Continuar para obter acesso permanente a esta pasta."));
        QCOMPARE(b.buttons.size(), 2);
        QCOMPARE(b.buttons[0].text, QStringLiteral("Continuar"));
        QVERIFY(b.buttons[0].isDefault && b.buttons[0].shield && !b.buttons[0].isEscape);
        QCOMPARE(b.buttons[1].text, QStringLiteral("Cancelar"));
        QVERIFY(b.buttons[1].isEscape && !b.buttons[1].isDefault);
        QVERIFY(b.instruction);
        QCOMPARE(b.severity, Spec::Severity::Warning);
        QVERIFY(!b.inferred);

        in = NE::Input();   // M-D, \\servidor-inexistente\x
        in.code = G_IO_ERROR_HOST_NOT_FOUND;
        in.scheme = QStringLiteral("smb");
        in.typedText = QStringLiteral("\\\\servidor-inexistente\\x");
        b = NE::boxFor(in);
        QCOMPARE(b.title, QStringLiteral("Erro de rede"));
        QCOMPARE(b.text, QStringLiteral("O sistema não pode acessar \\\\servidor-inexistente\\x"));
        QCOMPARE(b.informative, QStringLiteral("Verifique a ortografia do nome. Caso contrário, pode ocorrer um problema na rede. Para tentar identificar e resolver problemas de rede, clique em Diagnosticar."));
        QCOMPARE(b.details, QStringList({QStringLiteral("Código de erro: 0x80070043"), QStringLiteral("O nome da rede não foi encontrado.")}));
        QCOMPARE(b.buttons.size(), 2);
        QCOMPARE(b.buttons[0].text, QStringLiteral("Diagnosticar"));
        QVERIFY(b.buttons[0].isDefault);
        QCOMPARE(b.buttons[1].text, QStringLiteral("Cancelar"));
        QVERIFY(b.buttons[1].isEscape);
        QVERIFY(b.instruction);
        QVERIFY(!b.inferred);   // the host-not-found / 0x80070043 pairing is the measured one

        in.code = G_IO_ERROR_TIMED_OUT;   // the other network failures: the text of "Restaurando Conexões de Rede" is measured, the code is not
        b = NE::boxFor(in);
        QCOMPARE(b.details.at(1), QStringLiteral("O caminho da rede não foi encontrado."));
        QVERIFY(b.inferred);

        in = NE::Input();   // M-C "Pasta em Uso"
        in.code = G_IO_ERROR_BUSY;
        in.name = QStringLiteral("dados");
        b = NE::boxFor(in);
        QCOMPARE(b.title, QStringLiteral("Pasta em Uso"));
        QCOMPARE(b.text, QStringLiteral("A ação não pode ser concluída porque o arquivo ou a pasta está aberto em outro programa."));
        QCOMPARE(b.informative, QStringLiteral("Feche o arquivo ou a pasta e tente novamente."));
        QCOMPARE(b.buttons[0].text, QStringLiteral("Tentar novamente"));
        QVERIFY(b.buttons[0].action == NE::ButtonSpec::Action::Retry && b.buttons[0].isDefault);
        QVERIFY(b.inferred);   // applying it to opening a folder is not measured
    }
    // The text that is inferred says so, and nothing measured is flagged by mistake.
    void inferredFlagsMatchTheDocument() {
        auto kindOf = [](int code, const char* scheme, NE::Operation op) { NE::Input in; in.code = code; in.scheme = QString::fromLatin1(scheme); in.operation = op; return NE::boxFor(in); };
        QVERIFY(!kindOf(G_IO_ERROR_NOT_FOUND, "", NE::Operation::Navigate).inferred);
        QVERIFY(!kindOf(G_IO_ERROR_PERMISSION_DENIED, "", NE::Operation::Navigate).inferred);
        QVERIFY(kindOf(G_IO_ERROR_NOT_DIRECTORY, "", NE::Operation::Navigate).inferred);
        QVERIFY(kindOf(G_IO_ERROR_BUSY, "", NE::Operation::Eject).inferred);
        QVERIFY(kindOf(G_IO_ERROR_NOT_MOUNTED, "", NE::Operation::Navigate).inferred);
        QVERIFY(kindOf(G_IO_ERROR_NOT_SUPPORTED, "", NE::Operation::Navigate).inferred);
    }
    // The English wording is the real Windows en-US text (the permission one is given verbatim by the product owner).
    void englishTexts() {
        QTranslator tr;
        QVERIFY2(tr.load(QStringLiteral("pcmanfm-qt_en"), QStringLiteral(EXPLORER_QM_DIR)), "pcmanfm-qt_en.qm is built next to the tests");
        QVERIFY(QCoreApplication::installTranslator(&tr));
        const auto restore = qScopeGuard([&] { QCoreApplication::removeTranslator(&tr); });
        NE::Input in;
        in.code = G_IO_ERROR_PERMISSION_DENIED;
        in.name = QStringLiteral("noaccess");
        NE::BoxSpec b = NE::boxFor(in);
        QCOMPARE(b.text, QStringLiteral("You don't currently have permission to access this folder."));
        QCOMPARE(b.informative, QStringLiteral("Click Continue to permanently get access to this folder."));
        QCOMPARE(b.buttons[0].text, QStringLiteral("Continue"));
        QCOMPARE(b.buttons[1].text, QStringLiteral("Cancel"));
        in = NE::Input();
        in.code = G_IO_ERROR_NOT_FOUND;
        in.typedText = QStringLiteral("c:\\nothere");
        b = NE::boxFor(in);
        QCOMPARE(b.title, QStringLiteral("File Manager"));
        QCOMPARE(b.text, QStringLiteral("The system can't find 'c:\\nothere'. Check the spelling and try again."));
        in = NE::Input();
        in.code = G_IO_ERROR_HOST_NOT_FOUND;
        in.scheme = QStringLiteral("smb");
        in.typedText = QStringLiteral("\\\\no-server\\x");
        b = NE::boxFor(in);
        QCOMPARE(b.title, QStringLiteral("Network Error"));
        QCOMPARE(b.text, QStringLiteral("The system can't access \\\\no-server\\x"));
        QCOMPARE(b.informative, QStringLiteral("Check the spelling of the name. Otherwise, there might be a problem with your network. To try to identify and resolve network problems, click Diagnose."));
        QCOMPARE(b.details, QStringList({QStringLiteral("Error code: 0x80070043"), QStringLiteral("The network name cannot be found.")}));
        QCOMPARE(b.buttons[0].text, QStringLiteral("Diagnose"));
        // nothing is left in Portuguese in any box of the table
        static const QRegularExpression pt(QStringLiteral("[áàâãéêíóôõúç]|\\b(não|você|pasta|rede|erro|Tentar|Cancelar)\\b"));
        for(const Sample& s : samples()) {
            const NE::BoxSpec x = NE::boxFor(s.in);
            QStringList all = {x.text, x.informative};
            all << x.details;
            for(const auto& bt : x.buttons) all << bt.text;
            if(x.title != s.in.name) all << x.title;
            for(const QString& t : std::as_const(all))
                if(s.in.name.isEmpty() || !t.contains(s.in.name)) QVERIFY2(!pt.match(t).hasMatch(), qPrintable(QStringLiteral("%1: Portuguese left in '%2'").arg(QLatin1String(s.name), t)));
        }
    }

    // ---- the boxes -------------------------------------------------------------------------------------------------------------------
    // Esc, the X and Alt+F4 close a box and do nothing else: no Retry, no navigation; the ids declared are the Cancel / OK ones.
    void escXAndAltF4AreSafe() {
        for(const Sample& s : samples()) {
            for(int how = 0; how < 3; ++how) {
                const NE::BoxSpec spec = NE::boxFor(s.in);
                int retries = 0;
                QPointer<ExplorerMessageBox> box = NE::createBox(spec, nullptr, [&retries] { ++retries; });
                QVERIFY(show(box).isEmpty());
                const QString what = QStringLiteral("%1 how=%2").arg(QLatin1String(s.name)).arg(how);
                QVERIFY2(box->panel()->chrome()->closeEnabled(), qPrintable(what + QStringLiteral(": the X is enabled")));
                const int expectedEsc = box->spec().resolvedEscapeId();
                QVERIFY2(expectedEsc != -1, qPrintable(what + QStringLiteral(": Esc maps to a button")));
                const QString escText = box->button(expectedEsc)->text();
                QVERIFY2(escText == QStringLiteral("Cancelar") || escText == QStringLiteral("OK"), qPrintable(what + QStringLiteral(": Esc answers ") + escText));
                if(how == 0) QTest::keyClick(box->panel()->defaultButton() ? box->panel()->defaultButton() : static_cast<QWidget*>(box), Qt::Key_Escape);
                else if(how == 1) QTest::mouseClick(box->panel()->chrome()->closeButton(), Qt::LeftButton);
                else { QVERIFY(box->windowHandle()); box->windowHandle()->close(); }   // a spontaneous close request, like Alt+F4
                QVERIFY2(!box || !box->isVisible(), qPrintable(what + QStringLiteral(": closes")));
                QCOMPARE(retries, 0);
                if(box) { box->deleteLater(); }
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            }
        }
    }
    // The default button of the permission box is "Continuar" (measured); on Linux it closes the box and does nothing else.
    void continuarOnlyCloses() {
        NE::Input in;
        in.code = G_IO_ERROR_PERMISSION_DENIED;
        in.name = QStringLiteral("semacesso");
        int retries = 0;
        QPointer<ExplorerMessageBox> box = NE::createBox(NE::boxFor(in), nullptr, [&retries] { ++retries; });
        QVERIFY(show(box).isEmpty());
        QCOMPARE(buttonTexts(box), QStringList({QStringLiteral("Continuar"), QStringLiteral("Cancelar")}));
        QCOMPARE(box->panel()->defaultButton()->text(), QStringLiteral("Continuar"));
        QVERIFY2(!box->panel()->buttons().first()->icon().isNull(), "the shield");
        QTest::mouseClick(box->panel()->buttons().first(), Qt::LeftButton);
        QVERIFY(!box || !box->isVisible());
        QCOMPARE(retries, 0);
    }
    // "Tentar novamente" runs the retry once, and only that button does.
    void retryRunsOnceAndOnlyFromItsButton() {
        NE::Input in;
        in.code = G_IO_ERROR_BUSY;
        in.name = QStringLiteral("dados");
        int retries = 0;
        QPointer<ExplorerMessageBox> box = NE::createBox(NE::boxFor(in), nullptr, [&retries] { ++retries; });
        QVERIFY(show(box).isEmpty());
        QCOMPARE(buttonTexts(box), QStringList({QStringLiteral("Tentar novamente"), QStringLiteral("Cancelar")}));
        QTest::mouseClick(box->panel()->buttons().first(), Qt::LeftButton);
        QTRY_COMPARE(retries, 1);
        QTest::qWait(50);
        QCOMPARE(retries, 1);
    }
    // A box is not modal: the window behind it keeps answering.
    void theBoxIsNotModal() {
        NE::Input in;
        in.code = G_IO_ERROR_NOT_FOUND;
        in.typedText = QStringLiteral("x");
        QWidget owner;
        QPointer<ExplorerMessageBox> box = NE::createBox(NE::boxFor(in), &owner);
        QVERIFY(show(&owner).isEmpty());
        QVERIFY(show(box).isEmpty());
        QCOMPARE(box->windowModality(), Qt::NonModal);
        QVERIFY(owner.isEnabled());
        QVERIFY(!owner.isModal());
    }
    // The Presenter keeps ONE box per owner: another error replaces it, the same one is not shown twice.
    void oneBoxPerOwner() {
        QWidget owner;
        QVERIFY(show(&owner).isEmpty());
        NE::Presenter presenter(&owner);
        NE::Input a;
        a.code = G_IO_ERROR_NOT_FOUND;
        a.typedText = QStringLiteral("/um");
        presenter.report(a);
        QCOMPARE(visibleBoxes().size(), 1);
        presenter.report(a);                       // the same error again: dropped
        QCOMPARE(presenter.shown(), 1);
        for(const char* p : {"/dois", "/tres", "/quatro"}) {
            a.typedText = QString::fromLatin1(p);
            presenter.report(a);
            QCOMPARE(visibleBoxes().size(), 1);    // never two at a moment (the replaced one is gone at once)
        }
        QCOMPARE(presenter.shown(), 4);
        QVERIFY(presenter.box()->spec().text.contains(QStringLiteral("/quatro")));
        NE::Input none;
        none.code = G_IO_ERROR_CANCELLED;
        QCOMPARE(presenter.report(none).kind, NE::Kind::None);   // nothing to say: the open box stays, nothing new
        QCOMPARE(visibleBoxes().size(), 1);
        QCOMPARE(presenter.shown(), 4);
    }

    // ---- a REAL tab ------------------------------------------------------------------------------------------------------------------
    void folderWithoutPermissionInARealTab() {
        if(geteuid() == 0) QSKIP("root can open any folder");
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString denied = dir.filePath(QStringLiteral("semacesso"));
        QVERIFY(QDir().mkpath(denied));
        QVERIFY(QFile::setPermissions(denied, QFileDevice::Permissions()));
        struct Restore { QString p; ~Restore() { QFile::setPermissions(p, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); } } restore{denied};
        Window win(dir.path());
        QVERIFY(show(win.w.get()).isEmpty());
        QTRY_VERIFY(win.page()->path() == win.root);
        win.w->chdir(fp(denied));
        QTRY_VERIFY_WITH_TIMEOUT(theBox() != nullptr, 15000);
        ExplorerMessageBox* box = theBox();
        const auto& spec = box->spec();
        QCOMPARE(spec.title, QStringLiteral("semacesso"));           // the NAME of the folder, no path (measured)
        QCOMPARE(spec.text, QStringLiteral("No momento, você não tem permissão para acessar esta pasta."));
        QCOMPARE(spec.informativeText, QStringLiteral("Clique em Continuar para obter acesso permanente a esta pasta."));
        QCOMPARE(buttonTexts(box), QStringList({QStringLiteral("Continuar"), QStringLiteral("Cancelar")}));
        QCOMPARE(box->panel()->defaultButton()->text(), QStringLiteral("Continuar"));
        QVERIFY(!box->isModal());
        // the tab and the breadcrumb are back on the folder it came from; the failed one is not in the history
        QTRY_VERIFY_WITH_TIMEOUT(win.page()->path() == win.root, 5000);
        auto* bar = win.w->findChild<Fm::PathBar*>();
        QVERIFY(bar);
        QTRY_VERIFY(bar->path() == win.root);
        QVERIFY(!win.page()->canBackward());
        QVERIFY(!win.page()->canForward());
        // Esc: closes, nothing else happens (still the same folder, no second box)
        QTest::keyClick(box, Qt::Key_Escape);
        QTRY_VERIFY(visibleBoxes().isEmpty());
        QTest::qWait(200);
        QVERIFY(visibleBoxes().isEmpty());
        QVERIFY(win.page()->path() == win.root);
    }
    // The breadcrumb's editor: type a path that does not exist, Enter (M-D).
    void typedPathThatDoesNotExistInARealTab() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        Window win(dir.path());
        QVERIFY(show(win.w.get()).isEmpty());
        QTRY_VERIFY(win.page()->path() == win.root);
        auto* bar = win.w->findChild<Fm::PathBar*>();
        QVERIFY(bar);
        for(const QString& typed : QStringList{dir.path() + QStringLiteral("/Nao Existe-ZZ"), QStringLiteral("a|b")}) {
            QMetaObject::invokeMethod(bar, "openEditor");
            Fm::PathEdit* edit = nullptr;
            QTRY_VERIFY((edit = bar->findChild<Fm::PathEdit*>()) != nullptr);
            QTest::qWait(50);
            edit->setText(typed);
            QTest::keyClick(edit, Qt::Key_Return);
            QTRY_VERIFY_WITH_TIMEOUT(theBox() != nullptr, 15000);
            ExplorerMessageBox* box = theBox();
            QCOMPARE(box->spec().title, QStringLiteral("Gerenciador de Arquivos"));
            QCOMPARE(box->spec().text, QStringLiteral("O sistema não pode localizar '%1'. Verifique a ortografia e tente novamente.").arg(typed));   // the echo of what was typed
            QCOMPARE(buttonTexts(box), QStringList({QStringLiteral("OK")}));
            QCOMPARE(box->spec().severity, Spec::Severity::Critical);
            QTRY_VERIFY_WITH_TIMEOUT(win.page()->path() == win.root, 5000);
            QTRY_VERIFY_WITH_TIMEOUT(bar->path() == win.root, 5000);      // the breadcrumb is back on the valid path
            QVERIFY(!win.page()->canBackward());                          // the typed one is not in the history
            QTest::keyClick(box, Qt::Key_Escape);                         // Esc closes (measured)
            QTRY_VERIFY(visibleBoxes().isEmpty());
        }
    }
    // Typing quickly: several wrong paths in a row never stack windows; the last one is what the box says.
    void severalWrongPathsDoNotStackBoxes() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        Window win(dir.path());
        QVERIFY(show(win.w.get()).isEmpty());
        QTRY_VERIFY(win.page()->path() == win.root);
        int most = 0;
        QTimer sampler;
        connect(&sampler, &QTimer::timeout, &sampler, [&most] { most = std::max<int>(most, int(visibleBoxes().size())); });
        sampler.start(5);
        const QStringList wrong = {dir.path() + QStringLiteral("/a-1"), dir.path() + QStringLiteral("/a-2"), dir.path() + QStringLiteral("/a-3"),
                                   dir.path() + QStringLiteral("/a-4"), dir.path() + QStringLiteral("/a-5")};
        for(const QString& p : wrong) win.w->chdir(fp(p));
        QTRY_VERIFY_WITH_TIMEOUT(theBox() != nullptr, 15000);
        QTest::qWait(1500);   // late errors of the others
        sampler.stop();
        QVERIFY2(most <= 1, qPrintable(QStringLiteral("at most %1 boxes at a moment").arg(most)));
        QCOMPARE(visibleBoxes().size(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(win.page()->path() == win.root, 5000);
        QVERIFY(!win.page()->canBackward());
        QVERIFY(win.page()->errorPresenter()->shown() <= int(wrong.size()));
    }
    // The tab owns its box: it goes away with the tab.
    void theBoxGoesAwayWithItsTab() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        auto* page = new TabPage;
        page->resize(400, 300);
        page->show();
        page->chdir(fp(dir.path() + QStringLiteral("/nao-1")));
        QPointer<ExplorerMessageBox> keep;
        QTRY_VERIFY_WITH_TIMEOUT((keep = page->errorPresenter()->box()) != nullptr && keep->isVisible(), 15000);
        QCOMPARE(page->errorPresenter()->shown(), 1);
        delete page;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!keep);
    }
    // A remote scheme with nobody there (opt-in, see below): whatever GIO answers in this sandbox, the user gets ONE Windows box, the tab goes back and the
    // history stays clean. (With a gvfs backend the box is "Erro de rede"; without one GIO has no handler and the generic box says so.)
    void remoteLocationThatCannotBeReached() {
        // Opt-in (NETERRORS_REMOTE=1): a real sftp:// navigation starts gvfs, goa and keyring daemons inside the test's session (each holds inotify
        // instances: ~3 sessions in parallel plus the other users of the machine exhaust the per-user limit and break unrelated tests) and may
        // wait for a resolver. The mapping of every remote code is in mappingTable; this is the end-to-end proof, run by hand.
        if(qEnvironmentVariableIsEmpty("NETERRORS_REMOTE")) QSKIP("opt-in: set NETERRORS_REMOTE=1 (starts gvfs / sftp daemons)");
        QTemporaryDir dir; QVERIFY(dir.isValid());
        Window win(dir.path());
        QVERIFY(show(win.w.get()).isEmpty());
        QTRY_VERIFY(win.page()->path() == win.root);
        win.w->chdir(Fm::FilePath::fromUri("sftp://servidor-inexistente.invalid/x"));
        QTRY_VERIFY_WITH_TIMEOUT(theBox() != nullptr, 60000);
        const QString title = theBox()->spec().title;
        qInfo() << "remote navigation ended with the box" << title << theBox()->spec().text;
        QVERIFY(title == QStringLiteral("Erro de rede") || title == QStringLiteral("Gerenciador de Arquivos") || title == QStringLiteral("Local não disponível"));
        QVERIFY(!theBox()->isModal());
        QTRY_VERIFY_WITH_TIMEOUT(win.page()->path() == win.root, 10000);
        QVERIFY(!win.page()->canBackward());
    }
    // The failed navigation does not leave the breadcrumb on the failed path when the address was typed in the toolbar editor either: the same
    // "restore" bookkeeping, seen from the history.
    void failedNavigationKeepsTheForwardHistoryClean() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("filha")));
        Window win(dir.path());
        QVERIFY(show(win.w.get()).isEmpty());
        QTRY_VERIFY(win.page()->path() == win.root);
        win.w->chdir(fp(dir.path() + QStringLiteral("/filha")));
        QTRY_VERIFY(win.page()->path() == fp(dir.path() + QStringLiteral("/filha")));
        QTRY_VERIFY(win.page()->canBackward());
        QTRY_VERIFY(win.page()->folder() && win.page()->folder()->isLoaded());   // "filha" is a loaded folder now: it is where a failure goes back to
        win.w->chdir(fp(dir.path() + QStringLiteral("/filha/inexistente")));
        QTRY_VERIFY_WITH_TIMEOUT(theBox() != nullptr, 15000);
        QTRY_VERIFY_WITH_TIMEOUT(win.page()->path() == fp(dir.path() + QStringLiteral("/filha")), 5000);
        QVERIFY(win.page()->canBackward());
        QVERIFY(!win.page()->canForward());
    }

    // ---- Este Computador: eject in use ---------------------------------------------------------------------------------------------------
    void ejectInUseShowsTheBoxAndRetryEjectsAgain() {
        FailingSource* source = nullptr;
        explorerSetComputerSourceFactory([&source](QObject* parent) {
            auto* s = new FailingSource(parent);
            ExplorerDriveEntry e;
            e.id = QStringLiteral("k"); e.name = QStringLiteral("KINGSTON"); e.kind = ExplorerDriveEntry::Removable; e.mounted = true; e.uri = QStringLiteral("file:///"); e.canEject = true;
            s->list << e;
            source = s;
            return static_cast<ExplorerComputerSource*>(s);
        });
        const auto reset = qScopeGuard([] { explorerSetComputerSourceFactory({}); });
        MainWindow w(Fm::FilePath::fromUri("computer:///"));
        QVERIFY(show(&w).isEmpty());
        TabPage* tab = w.currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        QVERIFY(source);
        source->eject(QStringLiteral("k"));
        QTRY_VERIFY(theBox() != nullptr);
        ExplorerMessageBox* box = theBox();
        QCOMPARE(box->spec().title, QStringLiteral("Problema ao Ejetar Dispositivo de Armazenamento em Massa USB"));
        QVERIFY(box->spec().text.startsWith(QStringLiteral("Este dispositivo está em uso no momento.")));
        QCOMPARE(buttonTexts(box), QStringList({QStringLiteral("Tentar novamente"), QStringLiteral("Cancelar")}));
        QCOMPARE(source->ejects, 1);
        QTest::mouseClick(box->panel()->buttons().first(), Qt::LeftButton);
        QTRY_COMPARE(source->ejects, 2);          // the retry ejects again
        QTRY_VERIFY(theBox() != nullptr);         // and fails again: ONE box, not two
        QCOMPARE(visibleBoxes().size(), 1);
        QTest::keyClick(theBox(), Qt::Key_Escape);
        QTRY_VERIFY(visibleBoxes().isEmpty());
        QCOMPARE(source->ejects, 2);
    }

    // The "Erro de rede" box opens COLLAPSED (520 x 164 in the VM) with "Ver detalhes" at the left of the footer; the lines come with the click.
    void detailsExpanderOpensAndClosesLikeTheMeasuredBox() {
        NE::Input in;
        in.code = G_IO_ERROR_HOST_NOT_FOUND;
        in.scheme = QStringLiteral("smb");
        in.typedText = QStringLiteral("\\\\servidor-inexistente\\x");
        QPointer<ExplorerMessageBox> box = NE::createBox(NE::boxFor(in), nullptr);
        QVERIFY(show(box).isEmpty());
        auto* panel = box->panel();
        auto* toggle = panel->findChild<QAbstractButton*>(QStringLiteral("explorerMsgDetailsToggle"));
        QVERIFY(toggle);
        QCOMPARE(toggle->text(), QStringLiteral("Ver detalhes"));
        QVERIFY(panel->dataLabels().isEmpty());
        const int collapsedH = box->height();
        save(box->grab(), QStringLiteral("network-name-collapsed"));
        QVERIFY(panel->footerRect().contains(toggle->geometry()));
        QVERIFY(toggle->geometry().right() < panel->buttons().first()->geometry().left());   // the corner opposite the buttons
        QTest::mouseClick(toggle, Qt::LeftButton);
        QCOMPARE(toggle->text(), QStringLiteral("Ocultar detalhes"));
        QCOMPARE(panel->dataLabels().size(), 2);
        QCOMPARE(panel->dataLabels().at(0)->text(), QStringLiteral("Código de erro: 0x80070043"));
        QCOMPARE(panel->dataLabels().at(1)->text(), QStringLiteral("O nome da rede não foi encontrado."));
        const int expandedH = box->height();
        save(box->grab(), QStringLiteral("network-name-expanded"));
        QVERIFY2(expandedH - collapsedH >= 40 && expandedH - collapsedH <= 90, qPrintable(QStringLiteral("grew %1 px (the VM: 65)").arg(expandedH - collapsedH)));
        QVERIFY(panel->footerRect().contains(toggle->geometry()));   // it followed the footer down
        toggle->setFocus();
        QTest::keyClick(toggle, Qt::Key_Space);                      // the keyboard closes it again
        QCOMPARE(toggle->text(), QStringLiteral("Ver detalhes"));
        QVERIFY(panel->dataLabels().isEmpty());
        QCOMPARE(box->height(), collapsedH);
        QTest::keyClick(box, Qt::Key_Escape);                        // Esc still answers Cancelar
        QVERIFY(!box || !box->isVisible());
    }

    // ---- pixels: contrast with the REAL style sheet of the app, light and dark -------------------------------------------------------------
    void boxesAreLegibleInLightAndDarkApps() {
        const QPalette old = QApplication::palette();
        QStringList problems;
        int measured = 0;
        for(bool darkApp : {true, false}) {
            QApplication::setPalette(appPalette(darkApp));
            for(const Sample& s : samples()) {
                // The owner carries the main window's real style sheet (`QWidget { color: ... }` cascades into every child window and used to win
                // over the labels' palette: light text on a white body, the lesson of L1).
                QWidget owner;
                owner.setStyleSheet(PCManFM::explorerStyleSheet(darkApp));
                owner.show();
                const NE::BoxSpec spec = NE::boxFor(s.in);
                QPointer<ExplorerMessageBox> box = NE::createBox(spec, &owner);
                if(!show(box).isEmpty()) { problems << QLatin1String(s.name) + QStringLiteral(": not exposed"); continue; }
                auto* panel = box->panel();
                const QPixmap pm = box->grab();
                const QString tag = QStringLiteral("%1 app=%2").arg(QLatin1String(s.name), darkApp ? QStringLiteral("dark") : QStringLiteral("light"));
                save(pm, QStringLiteral("%1-%2").arg(QLatin1String(s.name), darkApp ? QStringLiteral("dark") : QStringLiteral("light")));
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
                if(panel->chrome()->closeEnabled()) text(QStringLiteral("close X"), panel->chrome()->closeButton()->geometry().adjusted(12, 8, -12, -8), 3.0);
                for(QAbstractButton* b : panel->buttons()) text(QStringLiteral("button \"%1\"").arg(b->text()), b->geometry().adjusted(5, 5, -5, -5), 4.5);
                if(auto* t = panel->findChild<QAbstractButton*>(QStringLiteral("explorerMsgDetailsToggle"))) text(QStringLiteral("expander"), t->geometry().adjusted(2, 2, -2, -2), 4.5);
                // the instruction of a TaskDialog is blue (#003399) on white in the light boxes: read from the label's own colour
                if(spec.instruction && !panel->dark()) {
                    const Ink i = inkOf(pm, panel->textLabel()->geometry());
                    ++measured;
                    if(contrastOf(QColor(0x00, 0x33, 0x99), i.bg) < 4.5) problems << tag + QStringLiteral(" instruction blue on ") + i.bg.name();
                }
                box->hide();
                box->deleteLater();
            }
        }
        QApplication::setPalette(old);
        QVERIFY(measured > 100);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }
    // The Win32-looking boxes are light in a dark app too (measured: Windows does not darken them); the "in use" family follows the app.
    void measuredColoursOfTheBodies() {
        const QPalette old = QApplication::palette();
        for(bool darkApp : {true, false}) {
            QApplication::setPalette(appPalette(darkApp));
            for(const Sample& s : samples()) {
                const NE::BoxSpec spec = NE::boxFor(s.in);
                QPointer<ExplorerMessageBox> box = NE::createBox(spec, nullptr);
                QVERIFY(show(box).isEmpty());
                const QPixmap pm = box->grab();
                const QRect fr = box->panel()->frameRect();
                const bool expectDark = darkApp && spec.appearance == Spec::Appearance::FollowApp;
                const QColor body = inkOf(pm, QRect(fr.x() + 4, fr.y() + 40, 12, 12)).bg;
                QVERIFY2(expectDark ? body.lightness() < 80 : body.lightness() > 230, qPrintable(QStringLiteral("%1 body %2 in a %3 app").arg(QLatin1String(s.name), body.name(), darkApp ? QStringLiteral("dark") : QStringLiteral("light"))));
                box->hide(); box->deleteLater();
            }
        }
        QApplication::setPalette(old);
    }
    // The shield is the measured one: blue top-left / bottom-right, yellow top-right / bottom-left.
    void shieldHasTheMeasuredColours() {
        QPixmap pm(32, 32);
        pm.fill(Qt::white);
        QPainter p(&pm);
        NE::shieldIcon().paint(&p, QRect(0, 0, 32, 32));
        p.end();
        const QImage img = pm.toImage();
        auto near = [](QColor a, QColor b) { return std::abs(a.red() - b.red()) < 40 && std::abs(a.green() - b.green()) < 40 && std::abs(a.blue() - b.blue()) < 40; };
        QVERIFY(near(img.pixelColor(10, 10), QColor(0x1f, 0xa3, 0xe5)));
        QVERIFY(near(img.pixelColor(22, 10), QColor(0xff, 0xd4, 0x00)));
        QVERIFY(near(img.pixelColor(10, 20), QColor(0xff, 0xcc, 0x00)));
        QVERIFY(near(img.pixelColor(21, 20), QColor(0x0f, 0x8d, 0xdc)));
        QCOMPARE(img.pixelColor(1, 1), QColor(Qt::white));   // the corner outside the shield stays untouched
    }

    // ---- text fit (the CTest matrix sets the DPR and the font scale) -------------------------------------------------------------------------
    void textFitMatrix() {
        int audited = 0, checked = 0;
        QStringList problems;
        for(bool dark : {false, true}) {
            QApplication::setPalette(appPalette(dark));
            for(const Sample& s : samples()) {
                QPointer<ExplorerMessageBox> box = NE::createBox(NE::boxFor(s.in), nullptr);
                QVERIFY(show(box).isEmpty());
                TextFit::Audit a(QStringLiteral("neterrors(%1,%2)").arg(QLatin1String(s.name)).arg(dark));
                a.run(box);
                for(const auto& i : a.issues()) problems << i.str();
                checked += a.checked();
                if(auto* t = box->panel()->findChild<QAbstractButton*>(QStringLiteral("explorerMsgDetailsToggle"))) {   // the details open: audit that state too
                    t->click();
                    QCoreApplication::processEvents();
                    TextFit::Audit open(QStringLiteral("neterrors(%1,%2,details)").arg(QLatin1String(s.name)).arg(dark));
                    open.run(box);
                    for(const auto& i : open.issues()) problems << i.str();
                    checked += open.checked();
                }
                const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
                if(box->width() > avail.width() || box->height() > avail.height()) problems << QStringLiteral("%1 larger than the screen").arg(QLatin1String(s.name));
                auto* l = box->panel()->textLabel();
                if(l->heightForWidth(l->width()) > l->height()) problems << QStringLiteral("text label of %1 too short").arg(QLatin1String(s.name));
                ++audited;
                box->hide(); box->deleteLater();
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY(checked > audited * 3);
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
    app.settings().load(QStringLiteral("neterrors-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    NetErrorsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_neterrors.moc"
