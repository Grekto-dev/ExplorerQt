// SPDX-License-Identifier: GPL-2.0-or-later
// Instalação pessoal opcional do Folder11 (Opções de Pasta > Geral): servidor HTTP local de teste (127.0.0.1) só com
// conteúdo SINTÉTICO próprio; nunca rede externa e nunca o ~/.config real (HOME/XDG privados criados em main()).
#include "application.h"
#include "explorerfolder11_install.h"
#include "explorerfolderoptions.h"
#include "mainwindow.h"
#include "folder11_fixture.h"

#include <libfm-qt6/core/folderconfig.h>
#include <QAbstractButton>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <array>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

using namespace PCManFM;
namespace F = PCManFM::Folder11Install;

namespace {
struct Route {
    int status = 200;
    QByteArray body;
    QByteArray location;
    bool hang = false;           // sends headers + a little body, then goes silent
    bool closeDelimited = false; // no Content-Length
};

class Server final : public QTcpServer {
public:
    QMap<QString, Route> routes;
    int connections = 0;
    QStringList requests;
    int hungStarted = 0;
protected:
    void incomingConnection(qintptr handle) override {
        ++connections;
        auto* socket = new QTcpSocket(this);
        socket->setSocketDescriptor(handle);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            QByteArray data = socket->property("buf").toByteArray() + socket->readAll();
            socket->setProperty("buf", data);
            if(!data.contains("\r\n\r\n")) return;
            const QString path = QString::fromLatin1(data.split(' ').value(1));
            requests << path;
            const Route route = routes.value(path.mid(1), Route{404, "nope", {}, false, false});
            QByteArray head = "HTTP/1.1 " + QByteArray::number(route.status) + " X\r\nConnection: close\r\n";
            if(!route.location.isEmpty()) head += "Location: " + route.location + "\r\n";
            if(route.hang) {
                head += "Content-Length: 100000\r\n\r\n";
                socket->write(head + QByteArray(512, 'x'));
                socket->flush();
                ++hungStarted;
                return; // never finishes; the client must be able to cancel
            }
            if(!route.closeDelimited) head += "Content-Length: " + QByteArray::number(route.body.size()) + "\r\n";
            socket->write(head + "\r\n" + route.body);
            socket->disconnectFromHost();
        });
    }
};

QByteArray synth(const char* colour) {
    QByteArray svg(kSyntheticFolder);
    svg.replace("#273852", colour);
    return svg;
}
QString sha(const QByteArray& data) { return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()); }

struct Fixture {
    Server server;
    F::Config config;
    QMap<QString, QByteArray> content; // local name -> bytes
    Fixture() {
        if(!server.listen(QHostAddress::LocalHost, 0)) qFatal("sem porta local");
        const QList<std::array<const char*, 3>> rows{{"svg/downloads.svg", "downloads.svg", "#2f6fb3"}, {"svg/music.svg", "music.svg", "#b3362f"},
                                                     {"svg/pictures.svg", "pictures.svg", "#2fb35f"}, {"svg/movie-1.svg", "videos.svg", "#8a2fb3"}};
        config.base = QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort()));
        config.allowLoopbackHttp = true;
        config.timeoutMs = 4000;
        for(const auto& row : rows) {
            const QByteArray bytes = synth(row[2]);
            content[QString::fromLatin1(row[1])] = bytes;
            config.pins.append({QString::fromLatin1(row[0]), QString::fromLatin1(row[1]), sha(bytes)});
            server.routes[QString::fromLatin1(row[0])].body = bytes;
        }
    }
};

QStringList sl(std::initializer_list<const char*> items) {
    QStringList list;
    for(const char* item : items) list << QString::fromUtf8(item);
    return list;
}
void wipePack() {
    if(QFileInfo(F::packDirectory()).isSymLink()) QFile::remove(F::packDirectory());
    QDir(F::packDirectory()).removeRecursively();
}
QString pack() { return F::packDirectory(); }
QStringList packFiles() { return QDir(pack()).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name); }
}

class Folder11InstallTest : public QObject {
    Q_OBJECT
    static Application* app() { return static_cast<Application*>(qApp); }
    static Fm::FilePath path(const QString& name) { return Fm::FilePath::fromLocalPath(name.toUtf8().constData()); }
    static QImage themed() { return QIcon::fromTheme(QStringLiteral("folder-downloads")).pixmap(32, 32).toImage(); }
    static F::Result run(const F::Config& config, QString* message = nullptr) {
        F::Installer installer(config);
        QSignalSpy done(&installer, &F::Installer::finished);
        installer.start();
        if(done.isEmpty() && !done.wait(8000)) return F::Result::Failed;
        if(message) *message = done.first().at(1).toString();
        return done.first().at(0).value<F::Result>();
    }
    struct Opened { std::unique_ptr<QTemporaryDir> dir; std::unique_ptr<MainWindow> window; QDialog* dialog; };
    Opened openDialog() {
        Opened o;
        o.dir = std::make_unique<QTemporaryDir>();
        o.window = std::make_unique<MainWindow>(path(o.dir->path()));
        o.window->show();
        showExplorerFolderOptions(o.window.get());
        o.dialog = o.window->findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        return o;
    }
    template<class T = QAbstractButton> static T* child(QWidget* root, const char* name) { return root->findChild<T*>(QString::fromLatin1(name)); }
    static QMessageBox* consent() {
        for(auto* top : QApplication::topLevelWidgets())
            if(top->objectName() == QStringLiteral("folder11Consent") && top->isVisible()) return qobject_cast<QMessageBox*>(top);
        return nullptr;
    }

private Q_SLOTS:
    void initTestCase() {
        qRegisterMetaType<F::Result>();
        // Safety net: the whole run must stay inside the private config home created by main().
        QVERIFY(qEnvironmentVariable("XDG_CONFIG_HOME").contains(QStringLiteral("/config")));
        QVERIFY(!pack().isEmpty());
        QVERIFY2(!QStandardPaths::writableLocation(QStandardPaths::ConfigLocation).startsWith(QDir::homePath() + QStringLiteral("/.config")),
                 "o teste não pode tocar o ~/.config real");
    }
    void init() {
        F::clearTestConfig();
        wipePack();
        app()->setProperty("grektoFolder11TestSeam", true);
        QFile::remove(app()->settings().profileDir(QStringLiteral("folder11-install-test")) + QStringLiteral("/settings.conf"));
        app()->settings().load(QStringLiteral("folder11-install-test"));
    }
    void cleanup() {
        F::clearTestConfig();
        wipePack();
        F::applyLive();
    }

    // ---- configuração e travas ----
    void productionConfigIsHttpsRawGithubPinnedOnly() {
        const auto c = F::productionConfig();
        QCOMPARE(c.base.toString(), QStringLiteral("https://raw.githubusercontent.com/icon11-community/Folder11/0eda4269bea53c3a4f16f47827146a254cf2c967/"));
        QCOMPARE(c.pins.size(), 4);
        QCOMPARE(c.maxBytes, qint64(128 * 1024));
        QVERIFY(!c.allowLoopbackHttp);
        QVERIFY(F::validateConfig(c).isEmpty());
        auto http = c; http.base = QUrl(QStringLiteral("http://raw.githubusercontent.com/icon11-community/Folder11/x/"));
        QVERIFY(!F::validateConfig(http).isEmpty());
        auto other = c; other.base = QUrl(QStringLiteral("https://example.com/icon11-community/Folder11/x/"));
        QVERIFY(!F::validateConfig(other).isEmpty());
        auto loop = c; loop.base = QUrl(QStringLiteral("http://127.0.0.1:1/")); // sem allowLoopbackHttp: recusado
        QVERIFY(!F::validateConfig(loop).isEmpty());
        loop.allowLoopbackHttp = true;
        QVERIFY(F::validateConfig(loop).isEmpty());
        loop.base = QUrl(QStringLiteral("http://localhost:1/"));
        QVERIFY(!F::validateConfig(loop).isEmpty());
        auto big = c; big.maxBytes = 1024 * 1024;
        QVERIFY(!F::validateConfig(big).isEmpty());
    }
    void testSeamNeedsTheTestPropertyAndLoopback() {
        Fixture f;
        app()->setProperty("grektoFolder11TestSeam", QVariant());
        QVERIFY(!F::setTestConfig(f.config));
        QCOMPARE(F::activeConfig().base, F::productionConfig().base);
        app()->setProperty("grektoFolder11TestSeam", true);
        auto remote = f.config; remote.base = QUrl(QStringLiteral("http://example.com/"));
        QVERIFY(!F::setTestConfig(remote));
        auto notLoop = f.config; notLoop.allowLoopbackHttp = false;
        QVERIFY(!F::setTestConfig(notLoop));
        QVERIFY(F::setTestConfig(f.config));
        F::clearTestConfig();
        QCOMPARE(F::activeConfig().base, F::productionConfig().base);
    }
    void consentTextCarriesTheReadmeWarning() {
        const QString text = F::consentText();
        for(const char* needle : {"uso pessoal", "NÃO permite redistribuição", "marcas", "diretamente do GitHub da Icon11 Community",
                                  "pasta de configuração", "Nada vem junto com este aplicativo"})
            QVERIFY2(text.contains(QString::fromUtf8(needle)), needle);
        QVERIFY(text.contains(pack()));
    }

    // ---- instalador ----
    void installsVerifiedFilesAtomicallyWith0600And0700() {
        Fixture f;
        QString message;
        QCOMPARE(run(f.config, &message), F::Result::Installed);
        QCOMPARE(packFiles(), sl({"downloads.svg", "music.svg", "pictures.svg", "videos.svg"}));
        for(auto it = f.content.cbegin(); it != f.content.cend(); ++it) {
            QFile file(pack() + u'/' + it.key());
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), it.value());
            struct stat st{};
            QCOMPARE(::stat(QFile::encodeName(file.fileName()).constData(), &st), 0);
            QCOMPARE(int(st.st_mode & 0777), 0600);
        }
        struct stat st{};
        QCOMPARE(::stat(QFile::encodeName(pack()).constData(), &st), 0);
        QCOMPARE(int(st.st_mode & 0777), 0700);
        QCOMPARE(::stat(QFile::encodeName(QFileInfo(pack()).path()).constData(), &st), 0);
        QCOMPARE(int(st.st_mode & 0777), 0700);
        QCOMPARE(f.server.requests, sl({"/svg/downloads.svg", "/svg/music.svg", "/svg/pictures.svg", "/svg/movie-1.svg"}));
        const auto s = F::status(f.config);
        QVERIFY(s.installed());
        QCOMPARE(s.hashOk, 4);
    }
    void wrongHashWritesNothing() {
        Fixture f;
        f.server.routes[QStringLiteral("svg/pictures.svg")].body = synth("#000001"); // 3º arquivo adulterado
        QString message;
        QCOMPARE(run(f.config, &message), F::Result::Failed);
        QVERIFY2(message.contains(QStringLiteral("hash")) && message.contains(QStringLiteral("nada foi gravado")), qPrintable(message));
        QVERIFY(!QFileInfo::exists(pack()));
        QVERIFY(!F::status(f.config).installed());
    }
    void redirectsAreRefusedAndNotFollowed_data() {
        QTest::addColumn<QString>("target");
        QTest::newRow("mesmo-host") << QStringLiteral("/svg/music.svg");
        QTest::newRow("outro-host") << QStringLiteral("OTHER");
    }
    void redirectsAreRefusedAndNotFollowed() {
        QFETCH(QString, target);
        Fixture f;
        Server other; QVERIFY(other.listen(QHostAddress::LocalHost, 0));
        other.routes[QStringLiteral("x")].body = f.content.value(QStringLiteral("downloads.svg"));
        auto& route = f.server.routes[QStringLiteral("svg/downloads.svg")];
        route.status = 302;
        route.body.clear();
        route.location = (target == QLatin1String("OTHER") ? QStringLiteral("http://127.0.0.1:%1/x").arg(other.serverPort()) : target).toLatin1();
        QString message;
        QCOMPARE(run(f.config, &message), F::Result::Failed);
        QVERIFY2(message.contains(QStringLiteral("redirecion")), qPrintable(message));
        QCOMPARE(other.connections, 0);
        QCOMPARE(f.server.requests, sl({"/svg/downloads.svg"})); // o alvo do redirecionamento nunca foi pedido
        QVERIFY(!QFileInfo::exists(pack()));
    }
    void oversizeIsRefused_data() {
        QTest::addColumn<bool>("closeDelimited");
        QTest::newRow("com-content-length") << false;
        QTest::newRow("sem-content-length") << true;
    }
    void oversizeIsRefused() {
        QFETCH(bool, closeDelimited);
        Fixture f;
        const QByteArray big = QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\">") + QByteArray(200 * 1024, ' ') + "</svg>";
        auto& route = f.server.routes[QStringLiteral("svg/music.svg")];
        route.body = big; route.closeDelimited = closeDelimited;
        f.config.pins[1].sha256 = sha(big); // até com hash "certo" o tamanho barra
        QString message;
        QCOMPARE(run(f.config, &message), F::Result::Failed);
        QVERIFY2(message.contains(QStringLiteral("limite de 128 KiB")), qPrintable(message));
        QVERIFY(!QFileInfo::exists(pack()));
    }
    void cancelStopsTheDownloadAndWritesNothing() {
        Fixture f;
        f.server.routes[QStringLiteral("svg/music.svg")].hang = true;
        F::Installer installer(f.config);
        QSignalSpy done(&installer, &F::Installer::finished);
        installer.start();
        QTRY_VERIFY_WITH_TIMEOUT(f.server.hungStarted == 1, 5000);
        QVERIFY(installer.running());
        installer.cancel();
        QCOMPARE(done.size(), 1);
        QCOMPARE(done.first().at(0).value<F::Result>(), F::Result::Cancelled);
        QVERIFY(done.first().at(1).toString().contains(QStringLiteral("cancelada")));
        QVERIFY(!installer.running());
        QVERIFY(!QFileInfo::exists(pack()));
    }
    void symlinkAtDestinationIsRefusedBeforeAnyWrite() {
        Fixture f;
        QTemporaryDir outside;
        QVERIFY(QDir().mkpath(pack()));
        QVERIFY(QFile::setPermissions(pack(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QFile target(outside.filePath(QStringLiteral("precious")));
        QVERIFY(target.open(QIODevice::WriteOnly)); target.write("intacto"); target.close();
        QVERIFY(QFile::link(target.fileName(), pack() + QStringLiteral("/videos.svg")));
        QString message;
        QCOMPARE(run(f.config, &message), F::Result::Failed);
        QVERIFY2(message.contains(QStringLiteral("videos.svg")) && message.contains(QStringLiteral("Nada foi gravado")), qPrintable(message));
        QCOMPARE(packFiles(), sl({"videos.svg"})); // só o link; os outros 3 não foram gravados
        QVERIFY(target.open(QIODevice::ReadOnly)); QCOMPARE(target.readAll(), QByteArray("intacto"));
        QVERIFY(!F::status(f.config).installed());
        QVERIFY(!F::status(f.config).problems.isEmpty());
    }
    void symlinkedPackDirectoryIsRefused() {
        Fixture f;
        QTemporaryDir outside;
        QVERIFY(QDir().mkpath(QFileInfo(pack()).path()));
        QVERIFY(QFile::link(outside.path(), pack()));
        QString message;
        QCOMPARE(run(f.config, &message), F::Result::Failed);
        QVERIFY2(message.contains(QStringLiteral("link simbólico")), qPrintable(message));
        QVERIFY(QDir(outside.path()).isEmpty());
        QString error;
        QVERIFY(!F::removeInstalled(f.config, &error));
        QVERIFY(QDir(outside.path()).isEmpty());
    }
    void removeDeletesOnlyTheFourFiles() {
        Fixture f;
        QCOMPARE(run(f.config), F::Result::Installed);
        QFile keep(pack() + QStringLiteral("/keep.txt"));
        QVERIFY(keep.open(QIODevice::WriteOnly)); keep.write("meu"); keep.close();
        QFile folderSvg(pack() + QStringLiteral("/folder.svg")); // papel que o instalador não gerencia
        QVERIFY(folderSvg.open(QIODevice::WriteOnly)); folderSvg.write("<svg/>"); folderSvg.close();
        QString error;
        QVERIFY2(F::removeInstalled(f.config, &error), qPrintable(error));
        QCOMPARE(packFiles(), sl({"folder.svg", "keep.txt"}));
        QVERIFY(QDir(pack()).exists()); // não vazia: fica
        QFile::remove(pack() + QStringLiteral("/keep.txt")); QFile::remove(pack() + QStringLiteral("/folder.svg"));
        QCOMPARE(run(f.config, &error), F::Result::Installed); // ^ mensagem em caso de falha
        QVERIFY(F::removeInstalled(f.config, &error));
        QVERIFY(!QDir(pack()).exists()); // vazia: removida
        QVERIFY(F::removeInstalled(f.config, &error)); // nada a remover: ok
    }

    // ---- diálogo ----
    void declinedConsentMakesZeroConnectionsAndWritesNothing() {
        Fixture f;
        QVERIFY(F::setTestConfig(f.config));
        auto o = openDialog();
        QVERIFY(o.dialog);
        auto* install = child(o.dialog, "folder11Install");
        QVERIFY(install && install->isEnabled());
        install->click();
        QTRY_VERIFY(consent());
        QVERIFY(consent()->text().contains(QStringLiteral("NÃO permite redistribuição")));
        QCOMPARE(f.server.connections, 0); // o aviso vem ANTES de qualquer rede
        child(consent(), "folder11ConsentDecline")->click();
        QTRY_VERIFY(!consent());
        QTest::qWait(300);
        QCOMPARE(f.server.connections, 0);
        QVERIFY(!QFileInfo::exists(pack()));
        QVERIFY(!qApp->property("grektoFolder11PersonalActive").toBool());
        // Esc também recusa.
        install->click();
        QTRY_VERIFY(consent());
        QTest::keyClick(consent(), Qt::Key_Escape);
        QTRY_VERIFY(!consent());
        QTest::qWait(200);
        QCOMPARE(f.server.connections, 0);
    }
    void acceptedConsentInstallsAppliesLiveAndAboutCreditsFolder11() {
        Fixture f;
        QVERIFY(F::setTestConfig(f.config));
        QVERIFY(!qApp->property("grektoFolder11PersonalActive").toBool());
        const QImage before = themed();
        auto o = openDialog();
        auto* state = child<QLabel>(o.dialog, "folder11InstallState");
        QVERIFY2(state && state->text().contains(QStringLiteral("não instalado")), qPrintable(state ? state->text() : QStringLiteral("sem label")));
        QVERIFY(!child(o.dialog, "folder11Remove")->isEnabled());
        child(o.dialog, "folder11Install")->click();
        QTRY_VERIFY(consent());
        child(consent(), "folder11ConsentAccept")->click();
        QTRY_VERIFY_WITH_TIMEOUT(state->text().contains(QStringLiteral("instalado, hashes conferidos (4/4). Ativo nesta sessão")), 10000);
        QCOMPARE(f.server.connections, 4);
        QVERIFY(qApp->property("grektoFolder11PersonalActive").toBool());
        QVERIFY(child(o.dialog, "folder11Remove")->isEnabled());
        QVERIFY(child<QLabel>(o.dialog, "folder11Result")->text().contains(QStringLiteral("aplicados nesta sessão")));
        QVERIFY2(themed() != before, "o tema não mudou ao vivo");
        // Sobre, no mesmo processo: o crédito do Folder11 aparece.
        auto* action = o.window->findChild<QAction*>(QStringLiteral("actionAbout"));
        QVERIFY(action);
        bool inspected = false;
        QTimer::singleShot(0, o.window.get(), [&] {
            auto* about = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(about);
            const auto close = qScopeGuard([&] { about->reject(); });
            auto* tabs = about->findChild<QTabWidget*>();
            auto* notices = about->findChild<QWidget*>(QStringLiteral("thirdPartyTab"));
            QVERIFY(tabs && notices);
            tabs->setCurrentWidget(notices); // o crédito fica na aba de avisos de terceiros
            auto* credit = about->findChild<QLabel*>(QStringLiteral("folder11Credit"));
            QVERIFY(credit && credit->isVisible());
            inspected = true;
        });
        // O diálogo de opções é modal da aplicação: fecha antes de abrir o Sobre.
        o.dialog->reject();
        action->trigger();
        QVERIFY(inspected);
        // Remover volta ao Fluent ao vivo e só apaga os 4.
        showExplorerFolderOptions(o.window.get());
        auto* again = o.window->findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(again);
        child(again, "folder11Remove")->click();
        QTRY_VERIFY(child<QLabel>(again, "folder11InstallState")->text().contains(QStringLiteral("não instalado")));
        QVERIFY(!qApp->property("grektoFolder11PersonalActive").toBool());
        QVERIFY(!QFileInfo::exists(pack()));
        QCOMPARE(themed(), before);
    }
    void failedDownloadShowsAClearPtBrError() {
        Fixture f;
        f.server.routes[QStringLiteral("svg/music.svg")].body = synth("#000002");
        QVERIFY(F::setTestConfig(f.config));
        auto o = openDialog();
        child(o.dialog, "folder11Install")->click();
        QTRY_VERIFY(consent());
        child(consent(), "folder11ConsentAccept")->click();
        auto* result = child<QLabel>(o.dialog, "folder11Result");
        QTRY_VERIFY_WITH_TIMEOUT(result->isVisible() && result->text().contains(QStringLiteral("hash")), 10000);
        QVERIFY(!QFileInfo::exists(pack()));
        QVERIFY(child(o.dialog, "folder11Install")->isEnabled());
        QVERIFY(!child(o.dialog, "folder11Cancel")->isVisible());
    }
    void cancelButtonStopsAnInstallInTheDialog() {
        Fixture f;
        f.server.routes[QStringLiteral("svg/music.svg")].hang = true;
        QVERIFY(F::setTestConfig(f.config));
        auto o = openDialog();
        auto* cancel = child(o.dialog, "folder11Cancel");
        QVERIFY(cancel && !cancel->isVisible());
        child(o.dialog, "folder11Install")->click();
        QTRY_VERIFY(consent());
        child(consent(), "folder11ConsentAccept")->click();
        QTRY_VERIFY_WITH_TIMEOUT(f.server.hungStarted == 1 && cancel->isVisible(), 8000);
        QVERIFY(!child(o.dialog, "folder11Install")->isEnabled()); // UI não travou: o botão responde
        cancel->click();
        auto* result = child<QLabel>(o.dialog, "folder11Result");
        QTRY_VERIFY(result->text().contains(QStringLiteral("cancelada")));
        QVERIFY(child(o.dialog, "folder11Install")->isEnabled());
        QVERIFY(!QFileInfo::exists(pack()));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    const auto env = [&](const char* key, const QString& suffix) {
        const auto dir = isolated.filePath(suffix);
        return QDir().mkpath(dir) && qputenv(key, dir.toUtf8());
    };
    if(!env("HOME", QStringLiteral("home")) || !env("XDG_CONFIG_HOME", QStringLiteral("config")) ||
       !env("XDG_DATA_HOME", QStringLiteral("data")) || !env("XDG_CACHE_HOME", QStringLiteral("cache")) ||
       !env("XDG_STATE_HOME", QStringLiteral("state")) || !env("XDG_RUNTIME_DIR", QStringLiteral("runtime"))) return 2;
    if(!QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return 2;
    QByteArray bus("unix:path=");
    bus.append(isolated.filePath(QStringLiteral("no-bus")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", bus);
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qunsetenv("http_proxy"); qunsetenv("HTTP_PROXY"); qunsetenv("https_proxy"); qunsetenv("HTTPS_PROXY"); qputenv("no_proxy", "127.0.0.1");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    Folder11InstallTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_folder11install.moc"
