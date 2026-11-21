// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorerfolder11_install.h"

#include "explorericons.h"
#include "explorericons_personal.h"
#include "mainwindow.h"

#include <libfm-qt6/core/iconinfo.h>

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QPixmapCache>
#include <QProgressBar>
#include <QPushButton>
#include <QScopeGuard>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <optional>
#include <utility>

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace PCManFM::Folder11Install {
namespace {
using namespace Qt::StringLiterals;

constexpr const char* kRawHost = "raw.githubusercontent.com";
constexpr const char* kRawPrefix = "/icon11-community/Folder11/";

// Pins: kept in sync with scripts/folder11-install-personal.py FILES (tests/options/test_folder11_pins.py parses
// these four rows and compares them with the script). Role = local name without ".svg".
struct PinRow {
    const char* upstream;
    const char* local;
    const char* sha256;
};
constexpr PinRow kPins[] = {
    {"svg/downloads.svg", "downloads.svg", "b8ef83f934e856d3cc6be92713f4e2c793a393c218e1f491df4f54add388a80d"},
    {"svg/music.svg", "music.svg", "90a27137a1f682f6f9eae572323be1abd4a9d734866fbf241eea98fa351d622b"},
    {"svg/pictures.svg", "pictures.svg", "6cad43e7b7ad8d0c712e8be4f14cecc5e3fb1351675d78df506b7a1a43d787c8"},
    {"svg/movie-1.svg", "videos.svg", "353002a43776b4f7eda1745b02e6aa3c47df4cad7e7b6c8e53a148f4e5f20a4a"},
};

std::optional<Config> g_testConfig;

QString configHome() {
    const QString path = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return path.startsWith(u'/') ? path : QString{};
}

constexpr int kDirFlags = O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW;

struct Fd {
    int fd = -1;
    Fd() = default;
    explicit Fd(int value) : fd(value) {}
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    Fd(Fd&& other) noexcept : fd(std::exchange(other.fd, -1)) {}
    Fd& operator=(Fd&& other) noexcept {
        if(this != &other) { if(fd >= 0) ::close(fd); fd = std::exchange(other.fd, -1); }
        return *this;
    }
    ~Fd() { if(fd >= 0) ::close(fd); }
    explicit operator bool() const { return fd >= 0; }
};

// Opens <config>/win11-explorer-qt/folder11-personal without following symlinks. create: make missing directories 0700.
// On failure *error is pt-BR and errno-like *missing tells "does not exist" (only when !create).
Fd openPack(bool create, QString* error, bool* missing = nullptr) {
    if(missing) *missing = false;
    const QString config = configHome();
    if(config.isEmpty()) {
        *error = u"A pasta de configuração não é um caminho absoluto; nada foi gravado."_s;
        return {};
    }
    if(create) {
        // mkdir -p with 0700 (parents that are symlinks are fine; only the config dir itself is refused below).
        QString built;
        for(const QString& part : config.split(u'/', Qt::SkipEmptyParts)) {
            built += u'/' + part;
            if(::mkdir(QFile::encodeName(built).constData(), 0700) != 0 && errno != EEXIST) break;
        }
    }
    Fd root(::open(QFile::encodeName(config).constData(), kDirFlags));
    if(!root) {
        if(errno == ENOENT && missing) *missing = true;
        *error = (errno == ELOOP || errno == ENOTDIR)
            ? u"%1 é um link simbólico (ou não é uma pasta); recusado por segurança."_s.arg(config)
            : u"Não foi possível abrir %1: %2."_s.arg(config, QString::fromLocal8Bit(::strerror(errno)));
        return {};
    }
    Fd current = std::move(root);
    for(const char* name : {"win11-explorer-qt", "folder11-personal"}) {
        int next = ::openat(current.fd, name, kDirFlags);
        if(next < 0 && errno == ENOENT && create) {
            if(::mkdirat(current.fd, name, 0700) == 0 || errno == EEXIST) next = ::openat(current.fd, name, kDirFlags);
        }
        if(next < 0) {
            if(errno == ENOENT && missing) *missing = true;
            *error = (errno == ELOOP || errno == ENOTDIR)
                ? u"%1 é um link simbólico (ou não é uma pasta); recusado por segurança."_s.arg(QString::fromLatin1(name))
                : u"Não foi possível abrir %1: %2."_s.arg(QString::fromLatin1(name), QString::fromLocal8Bit(::strerror(errno)));
            return {};
        }
        // Keep the app dir fd alive only as long as needed: the pack fd is all callers use, plus its parent for rmdir.
        current = Fd(next);
    }
    return current;
}

enum class Kind { Missing, Regular, Refused };
Kind kindOf(int dir, const QByteArray& name) {
    struct stat st{};
    if(::fstatat(dir, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) return errno == ENOENT ? Kind::Missing : Kind::Refused;
    return S_ISREG(st.st_mode) ? Kind::Regular : Kind::Refused; // symlink, directory, FIFO...
}

QByteArray readRegular(int dir, const QByteArray& name, qint64 limit) {
    const int fd = ::openat(dir, name.constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if(fd < 0) return {};
    const auto close = qScopeGuard([fd] { ::close(fd); });
    struct stat st{};
    if(::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > limit) return {};
    QByteArray data(int(st.st_size), Qt::Uninitialized);
    qint64 got = 0;
    while(got < data.size()) {
        const ssize_t n = ::read(fd, data.data() + got, size_t(data.size() - got));
        if(n <= 0) return {};
        got += n;
    }
    return data;
}

QString hashOf(const QByteArray& data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

bool writeAll(int fd, const QByteArray& data) {
    qint64 done = 0;
    while(done < data.size()) {
        const ssize_t n = ::write(fd, data.constData() + done, size_t(data.size() - done));
        if(n < 0 && errno == EINTR) continue;
        if(n <= 0) return false;
        done += n;
    }
    return true;
}

// All-or-nothing preflight, then tmp + rename per file. The bytes were already verified against the pins.
QString writePack(const Config& config, const QList<QByteArray>& blobs) {
    QString error;
    const Fd pack = openPack(true, &error);
    if(!pack) return error;
    for(const Pin& pin : config.pins) {
        if(kindOf(pack.fd, pin.local.toLatin1()) == Kind::Refused)
            return u"%1 já existe e não é um arquivo regular (link simbólico?); recusado. Nada foi gravado."_s.arg(pin.local);
    }
    for(qsizetype i = 0; i < config.pins.size(); ++i) {
        const QByteArray name = config.pins[i].local.toLatin1();
        const QByteArray tmp = '.' + name + ".tmp." + QByteArray::number(qint64(::getpid()));
        const int fd = ::openat(pack.fd, tmp.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if(fd < 0) return u"Não foi possível criar o arquivo temporário de %1: %2."_s.arg(config.pins[i].local, QString::fromLocal8Bit(::strerror(errno)));
        const bool ok = ::fchmod(fd, 0600) == 0 && writeAll(fd, blobs[i]) && ::fsync(fd) == 0;
        ::close(fd);
        if(!ok || ::renameat(pack.fd, tmp.constData(), pack.fd, name.constData()) != 0) {
            const QString why = QString::fromLocal8Bit(::strerror(errno));
            ::unlinkat(pack.fd, tmp.constData(), 0);
            return u"Não foi possível gravar %1: %2."_s.arg(config.pins[i].local, why);
        }
    }
    return {};
}

} // namespace

Config productionConfig() {
    Config config;
    config.base = QUrl(u"https://"_s + QString::fromLatin1(kRawHost) + QString::fromLatin1(kRawPrefix)
                       + QString::fromLatin1(kCommit) + u"/"_s);
    for(const auto& row : kPins)
        config.pins.append({QString::fromLatin1(row.upstream), QString::fromLatin1(row.local), QString::fromLatin1(row.sha256)});
    return config;
}

Config activeConfig() {
    return g_testConfig ? *g_testConfig : productionConfig();
}

bool setTestConfig(const Config& config) {
    if(!qApp || !qApp->property("grektoFolder11TestSeam").toBool()) return false;
    if(!config.allowLoopbackHttp || config.base.scheme() != u"http"_s || config.base.host() != u"127.0.0.1"_s) return false;
    g_testConfig = config;
    return true;
}

void clearTestConfig() {
    g_testConfig.reset();
}

QString packDirectory() {
    const QString config = configHome();
    return config.isEmpty() ? QString{} : config + u"/win11-explorer-qt/folder11-personal"_s;
}

QString consentText() {
    return QObject::tr(
        "Uso pessoal. O README do Folder11 permite uso pessoal e NÃO permite redistribuição.\n\n"
        "• Os ícones podem conter marcas de terceiros. Serão baixados só 4 arquivos conferidos por hash "
        "(Downloads, Músicas, Imagens e Vídeos).\n"
        "• Os arquivos vêm diretamente do GitHub da Icon11 Community (raw.githubusercontent.com, repositório "
        "icon11-community/Folder11, commit fixo) para a sua pasta de configuração:\n%1\n"
        "• Nada vem junto com este aplicativo. Não copie esses arquivos para repositórios, pacotes ou instaladores.\n\n"
        "Deseja baixar e aplicar agora?").arg(packDirectory());
}

QString validateConfig(const Config& config) {
    if(config.pins.isEmpty()) return QObject::tr("Nenhum arquivo configurado para baixar.");
    if(!config.base.isValid() || !config.base.path().endsWith(u'/')) return QObject::tr("Endereço de download inválido.");
    if(config.allowLoopbackHttp) {
        if(config.base.scheme() != u"http"_s || config.base.host() != u"127.0.0.1"_s)
            return QObject::tr("Endereço de teste recusado: só http://127.0.0.1 é aceito.");
    }
    else if(config.base.scheme() != u"https"_s || config.base.host() != QString::fromLatin1(kRawHost)
            || !config.base.path().startsWith(QString::fromLatin1(kRawPrefix))) {
        return QObject::tr("Endereço de download recusado: só https://raw.githubusercontent.com/icon11-community/Folder11/ é aceito.");
    }
    if(config.maxBytes <= 0 || config.maxBytes > 128 * 1024) return QObject::tr("Limite de tamanho inválido.");
    for(const Pin& pin : config.pins) {
        if(pin.sha256.size() != 64 || pin.local.contains(u'/') || pin.local.startsWith(u'.') || pin.upstream.contains(u".."_s)
           || !pin.local.endsWith(u".svg"_s))
            return QObject::tr("Configuração de arquivo inválida: %1.").arg(pin.local);
    }
    return {};
}

Status status(const Config& config) {
    Status result;
    result.total = int(config.pins.size());
    QString error;
    bool missing = false;
    const Fd pack = openPack(false, &error, &missing);
    if(!pack) {
        if(!missing) result.problems << error;
        return result;
    }
    for(const Pin& pin : config.pins) {
        const QByteArray name = pin.local.toLatin1();
        switch(kindOf(pack.fd, name)) {
        case Kind::Missing: break;
        case Kind::Refused:
            result.problems << QObject::tr("%1 não é um arquivo regular (link simbólico?).").arg(pin.local);
            break;
        case Kind::Regular: {
            ++result.present;
            const QByteArray data = readRegular(pack.fd, name, config.maxBytes);
            if(!data.isEmpty() && hashOf(data) == pin.sha256) ++result.hashOk;
            else result.problems << QObject::tr("%1 não confere com o hash esperado.").arg(pin.local);
        }
        }
    }
    return result;
}

bool removeInstalled(const Config& config, QString* error) {
    QString why;
    bool missing = false;
    const Fd pack = openPack(false, &why, &missing);
    if(!pack) {
        if(missing) return true; // nada a remover
        if(error) *error = why;
        return false;
    }
    for(const Pin& pin : config.pins) {
        if(kindOf(pack.fd, pin.local.toLatin1()) == Kind::Refused) {
            if(error) *error = QObject::tr("%1 não é um arquivo regular (link simbólico?); recusado. Nada foi removido.").arg(pin.local);
            return false;
        }
    }
    for(const Pin& pin : config.pins) {
        if(::unlinkat(pack.fd, pin.local.toLatin1().constData(), 0) != 0 && errno != ENOENT) {
            if(error) *error = QObject::tr("Não foi possível remover %1: %2.").arg(pin.local, QString::fromLocal8Bit(::strerror(errno)));
            return false;
        }
    }
    // The pack directory goes only if now empty (rmdir fails otherwise). Needs its parent.
    const QString config_ = configHome();
    Fd root(::open(QFile::encodeName(config_).constData(), kDirFlags));
    if(root) {
        Fd app(::openat(root.fd, "win11-explorer-qt", kDirFlags));
        if(app) ::unlinkat(app.fd, "folder11-personal", AT_REMOVEDIR);
    }
    return true;
}

bool applyLive() {
    // 1) re-read the pack (explicit, user-initiated), 2) reinstall the theme (updates grektoFolder11PersonalActive),
    // 3) drop libfm-qt's per-icon caches and Qt's pixmap cache, 4) tell the open windows to restyle and repaint.
    Folder11Personal::reload();
    ExplorerIcons::installTheme();
    Fm::IconInfo::updateQIcons();
    QPixmapCache::clear();
    for(QWidget* widget : QApplication::topLevelWidgets()) {
        if(auto* window = qobject_cast<MainWindow*>(widget)) {
            QEvent change(QEvent::ThemeChange);
            QCoreApplication::sendEvent(window, &change);
        }
    }
    for(QWidget* widget : QApplication::allWidgets()) widget->update();
    return qApp->property("grektoFolder11PersonalActive").toBool();
}

// ---------------------------------------------------------------- Installer

Installer::Installer(const Config& config, QObject* parent) : QObject(parent), config_(config) {
    manager_ = new QNetworkAccessManager(this);
}

Installer::~Installer() {
    if(reply_) {
        reply_->disconnect(this);
        reply_->abort();
        delete reply_;
    }
}

void Installer::start() {
    if(running_) return;
    const QString invalid = validateConfig(config_);
    if(!invalid.isEmpty()) {
        finish(Result::Failed, invalid);
        return;
    }
    if(!config_.allowLoopbackHttp && !QSslSocket::supportsSsl()) {
        finish(Result::Failed, tr("Este aplicativo não tem suporte a HTTPS (TLS) disponível; instale o pacote libssl3t64 e tente de novo."));
        return;
    }
    running_ = true;
    index_ = 0;
    blobs_.clear();
    Q_EMIT progress(0, int(config_.pins.size()));
    fetchNext();
}

void Installer::cancel() {
    if(!running_) return;
    abortReply();
    finish(Result::Cancelled, tr("Instalação cancelada. Nada foi gravado."));
}

void Installer::abortReply() {
    if(!reply_) return;
    QNetworkReply* reply = reply_;
    reply_.clear();
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
}

void Installer::fetchNext() {
    const Pin& pin = config_.pins[index_];
    QNetworkRequest request(config_.base.resolved(QUrl(pin.upstream)));
    // Resolved URL must still be inside the pinned base (no "//host" or absolute tricks).
    if(request.url().host() != config_.base.host() || request.url().port() != config_.base.port()
       || request.url().scheme() != config_.base.scheme() || !request.url().path().startsWith(config_.base.path())) {
        finish(Result::Failed, tr("Endereço de download fora da origem permitida; recusado."));
        return;
    }
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setRawHeader("User-Agent", "win11-explorer-qt-folder11-personal");
    request.setTransferTimeout(config_.timeoutMs);
    buffer_.clear();
    reply_ = manager_->get(request);
    connect(reply_, &QNetworkReply::readyRead, this, &Installer::onReadyRead);
    connect(reply_, &QNetworkReply::finished, this, &Installer::onReplyFinished);
}

void Installer::onReadyRead() {
    if(!reply_ || !running_) return;
    const int status = reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if(status >= 300 && status < 400) {
        fail(tr("O servidor tentou redirecionar o download (HTTP %1); redirecionamentos são recusados. Nada foi gravado.").arg(status));
        return;
    }
    bool ok = false;
    const qint64 declared = reply_->header(QNetworkRequest::ContentLengthHeader).toLongLong(&ok);
    if(ok && declared > config_.maxBytes) {
        fail(tr("%1 é maior que o limite de %2 KiB; recusado. Nada foi gravado.").arg(config_.pins[index_].local).arg(config_.maxBytes / 1024));
        return;
    }
    buffer_ += reply_->read(config_.maxBytes + 1 - buffer_.size() > 0 ? config_.maxBytes + 1 - buffer_.size() : 1);
    if(buffer_.size() > config_.maxBytes)
        fail(tr("%1 é maior que o limite de %2 KiB; recusado. Nada foi gravado.").arg(config_.pins[index_].local).arg(config_.maxBytes / 1024));
}

void Installer::onReplyFinished() {
    if(!reply_ || !running_) return;
    QNetworkReply* reply = reply_;
    const Pin& pin = config_.pins[index_];
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if(status >= 300 && status < 400) {
        fail(tr("O servidor tentou redirecionar o download (HTTP %1); redirecionamentos são recusados. Nada foi gravado.").arg(status));
        return;
    }
    if(reply->error() != QNetworkReply::NoError) {
        if(reply->error() == QNetworkReply::OperationCanceledError || reply->error() == QNetworkReply::TimeoutError)
            fail(tr("Tempo esgotado ao baixar %1. Verifique a conexão e tente de novo. Nada foi gravado.").arg(pin.local));
        else if(status == 404)
            fail(tr("%1 não foi encontrado no servidor (HTTP 404). Nada foi gravado.").arg(pin.local));
        else
            fail(tr("Falha ao baixar %1: %2. Nada foi gravado.").arg(pin.local, reply->errorString()));
        return;
    }
    if(status != 200) {
        fail(tr("Resposta inesperada do servidor para %1 (HTTP %2). Nada foi gravado.").arg(pin.local).arg(status));
        return;
    }
    buffer_ += reply->readAll();
    if(buffer_.size() > config_.maxBytes) {
        fail(tr("%1 é maior que o limite de %2 KiB; recusado. Nada foi gravado.").arg(pin.local).arg(config_.maxBytes / 1024));
        return;
    }
    const QString actual = hashOf(buffer_);
    if(actual != pin.sha256) {
        fail(tr("%1 não confere com o hash esperado (recebido %2…). O arquivo foi descartado; nada foi gravado.").arg(pin.local, actual.left(12)));
        return;
    }
    blobs_.append(buffer_);
    buffer_.clear();
    reply->deleteLater();
    reply_.clear();
    ++index_;
    Q_EMIT progress(index_, int(config_.pins.size()));
    if(index_ < config_.pins.size()) {
        fetchNext();
        return;
    }
    // Every file is downloaded AND verified: only now does anything touch the disk.
    const QString error = writePack(config_, blobs_);
    if(error.isEmpty()) finish(Result::Installed, tr("Ícones baixados, conferidos por hash e gravados em %1.").arg(packDirectory()));
    else finish(Result::Failed, error);
}

void Installer::fail(const QString& message) {
    abortReply();
    finish(Result::Failed, message);
}

void Installer::finish(Result result, const QString& message) {
    running_ = false;
    blobs_.clear();
    buffer_.clear();
    Q_EMIT finished(result, message);
}

// ---------------------------------------------------------------- Section

Section::Section(QWidget* parent) : QGroupBox(tr("Ícones de pasta Folder11 (uso pessoal)"), parent) {
    setObjectName(u"folder11Section"_s);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 5, 7, 6);
    layout->setSpacing(3);
    note_ = new QLabel(tr("Opcional: baixa 4 ícones (Downloads, Músicas, Imagens, Vídeos) direto do GitHub da Icon11 "
                          "Community para a sua pasta de configuração. Nada vem junto com o app."));
    note_->setObjectName(u"folder11Note"_s);
    note_->setWordWrap(true);
    layout->addWidget(note_);
    state_ = new QLabel;
    state_->setObjectName(u"folder11InstallState"_s);
    state_->setWordWrap(true);
    layout->addWidget(state_);
    result_ = new QLabel;
    result_->setObjectName(u"folder11Result"_s);
    result_->setWordWrap(true);
    result_->hide();
    layout->addWidget(result_);
    bar_ = new QProgressBar;
    bar_->setObjectName(u"folder11Progress"_s);
    bar_->setTextVisible(false);
    bar_->setFixedHeight(6);
    bar_->hide();
    layout->addWidget(bar_);
    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(6);
    const auto make = [this, buttons](const QString& text, const QString& name) {
        auto* button = new QPushButton(text);
        button->setObjectName(name);
        button->setFixedHeight(21);
        button->setAutoDefault(false);
        buttons->addWidget(button);
        return button;
    };
    install_ = make(tr("Instalar e aplicar"), u"folder11Install"_s);
    remove_ = make(tr("Remover"), u"folder11Remove"_s);
    cancel_ = make(tr("Cancelar"), u"folder11Cancel"_s);
    cancel_->hide();
    buttons->addStretch();
    layout->addLayout(buttons);
    connect(install_, &QPushButton::clicked, this, &Section::askAndInstall);
    connect(remove_, &QPushButton::clicked, this, &Section::remove);
    connect(cancel_, &QPushButton::clicked, this, [this] { if(installer_) installer_->cancel(); });
    refresh();
}

void Section::setBusy(bool busy) {
    install_->setEnabled(!busy);
    remove_->setEnabled(!busy);
    cancel_->setVisible(busy);
    bar_->setVisible(busy);
}

void Section::setMessage(const QString& text, bool error) {
    result_->setText(text);
    result_->setStyleSheet(error ? u"color:#a4262c;"_s : u"color:#0e700e;"_s);
    result_->setVisible(!text.isEmpty());
}

void Section::refresh() {
    const Config config = activeConfig();
    const Status now = status(config);
    const bool active = qApp->property("grektoFolder11PersonalActive").toBool();
    QString text;
    if(now.installed())
        text = active ? tr("Estado: instalado, hashes conferidos (%1/%1). Ativo nesta sessão.").arg(now.total)
                      : tr("Estado: instalado, hashes conferidos (%1/%1). Ativo após reiniciar o app.").arg(now.total);
    else if(now.present > 0 || !now.problems.isEmpty())
        text = tr("Estado: incompleto ou inválido (%1 de %2 com hash conferido). %3 Use Instalar e aplicar para refazer.")
                   .arg(now.hashOk).arg(now.total).arg(now.problems.join(u' '));
    else
        text = tr("Estado: não instalado. O app usa os ícones padrão (Fluent).");
    state_->setText(text);
    state_->setAccessibleName(text);
    remove_->setEnabled(!(installer_ && installer_->running()) && (now.present > 0 || !now.problems.isEmpty()));
}

void Section::askAndInstall() {
    if(installer_ && installer_->running()) return;
    auto* box = new QMessageBox(QMessageBox::Warning, tr("Ícones Folder11 — uso pessoal"), consentText(),
                                QMessageBox::NoButton, window());
    box->setObjectName(u"folder11Consent"_s);
    box->setAttribute(Qt::WA_DeleteOnClose);
    auto* accept = box->addButton(tr("Aceitar e baixar"), QMessageBox::AcceptRole);
    accept->setObjectName(u"folder11ConsentAccept"_s);
    auto* decline = box->addButton(tr("Cancelar"), QMessageBox::RejectRole);
    decline->setObjectName(u"folder11ConsentDecline"_s);
    box->setDefaultButton(decline);
    box->setEscapeButton(decline);
    connect(box, &QDialog::finished, this, [this, box, accept](int) {
        if(box->clickedButton() == accept) startInstall();
    });
    box->open();
}

void Section::startInstall() {
    setMessage({}, false);
    setBusy(true);
    bar_->setRange(0, int(activeConfig().pins.size()));
    bar_->setValue(0);
    installer_ = new Installer(activeConfig(), this);
    connect(installer_, &Installer::progress, this, [this](int done, int) { bar_->setValue(done); });
    connect(installer_, &Installer::finished, this, &Section::onFinished);
    installer_->start();
}

void Section::onFinished(Result result, const QString& message) {
    if(installer_) installer_.data()->deleteLater();
    setBusy(false);
    if(result == Result::Installed) {
        const bool active = applyLive();
        setMessage(active ? message + u' ' + tr("Ícones aplicados nesta sessão; se alguma janela não mudar, reabra-a ou reinicie o app.")
                          : message + u' ' + tr("Não foi possível aplicar agora (arquivo recusado pelo carregador): reinicie o app."),
                   !active);
    }
    else {
        setMessage(message, result == Result::Failed);
    }
    refresh();
}

void Section::remove() {
    QString error;
    if(!removeInstalled(activeConfig(), &error)) {
        setMessage(error, true);
        refresh();
        return;
    }
    applyLive();
    setMessage(tr("Ícones Folder11 removidos; voltaram os ícones padrão (Fluent)."), false);
    refresh();
}

} // namespace PCManFM::Folder11Install
