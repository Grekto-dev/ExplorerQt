// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerwindowsicondownload.h"
#include "explorerwindowsicons.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <memory>

namespace PCManFM {
namespace {
constexpr int kMaxRedirects = 3;

struct FinalizeOutcome {
    bool ok = false;
    QString why;
};

bool sameEndpoint(const QUrl& url, const WindowsIcons::Manifest& m) {
    const int port = url.port(-1);
    return url.scheme() == m.scheme && url.host().compare(m.host, Qt::CaseInsensitive) == 0 && (port == m.port || (m.port < 0 && port == 443 && m.scheme == QLatin1String("https")))
           && url.userInfo().isEmpty();
}
}   // namespace

WindowsIconDownloader::WindowsIconDownloader(QObject* parent) : QObject(parent) {
    nam_ = new QNetworkAccessManager(this);
    nam_->setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    nam_->setAutoDeleteReplies(false);
    fileTimer_ = new QTimer(this);
    fileTimer_->setSingleShot(true);
    totalTimer_ = new QTimer(this);
    totalTimer_->setSingleShot(true);
    connect(fileTimer_, &QTimer::timeout, this, [this] {
        if(!running_) return;
        if(reply_) { timedOut_ = true; reply_->abort(); } else fail(Result::Timeout);
    });
    connect(totalTimer_, &QTimer::timeout, this, [this] { if(running_ && !finalizing_) { timedOut_ = true; fail(Result::Timeout); } });
}

WindowsIconDownloader::~WindowsIconDownloader() {
    aborting_ = true;
    if(reply_) { reply_->abort(); reply_->deleteLater(); }
    if(worker_) { worker_->wait(); }
    if(running_) WindowsIcons::discardStage(stage_);
}

int WindowsIconDownloader::filesTotal() const { return WindowsIcons::manifest().files.size(); }

void WindowsIconDownloader::start() {
    if(running_) return;
    result_ = Result::None; failedPath_.clear(); detail_.clear();
    index_ = 0; totalBytes_ = 0; hops_ = 0; aborting_ = false; timedOut_ = false; finalizing_ = false;
    running_ = true;
    const WindowsIcons::Manifest& m = WindowsIcons::manifest();
    if(!m.valid()) { fail(Result::BadManifest); return; }
    if(!WindowsIcons::endpointAllowed(m)) { fail(Result::HostRefused); return; }
    stage_ = WindowsIcons::makeStageDir();
    if(stage_.isEmpty()) { fail(Result::DiskError, QString(), tr("pasta de dados")); return; }
    totalTimer_->start(totalMs_);
    Q_EMIT progress(0, filesTotal());
    QTimer::singleShot(0, this, [this] { if(running_) fetchNext(); });   // the caller sees the dialog before the first request
}

void WindowsIconDownloader::cancel() {
    if(!running_ || finalizing_) return;
    fail(Result::Cancelled);
}

void WindowsIconDownloader::fetchNext() {
    const WindowsIcons::Manifest& m = WindowsIcons::manifest();
    if(index_ >= m.files.size()) { finalize(); return; }
    hops_ = 0;
    fetch(m.urlFor(m.files.at(index_).path), 0);
}

void WindowsIconDownloader::fetch(const QString& urlText, int hops) {
    const WindowsIcons::Manifest& m = WindowsIcons::manifest();
    const QUrl url(urlText);
    const QString path = m.files.at(index_).path;
    if(!sameEndpoint(url, m)) { fail(hops ? Result::RedirectRefused : Result::HostRefused, path, url.host()); return; }
    hops_ = hops;
    buffer_.clear();
    timedOut_ = false;
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("win11-explorer-qt-icons"));
    request.setRawHeader("Accept", "image/x-icon, application/octet-stream");
    request.setTransferTimeout(perFileMs_);
    reply_ = nam_->get(request);
    fileTimer_->start(perFileMs_);
    connect(reply_, &QNetworkReply::readyRead, this, &WindowsIconDownloader::onReadyRead);
    connect(reply_, &QNetworkReply::metaDataChanged, this, [this] {
        if(!reply_ || !running_) return;
        const int status = reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(status != 200) return;
        const qlonglong length = reply_->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        if(length > WindowsIcons::manifest().maxFileBytes) fail(Result::TooLarge, WindowsIcons::manifest().files.at(index_).path);
    });
    connect(reply_, &QNetworkReply::finished, this, &WindowsIconDownloader::onReplyFinished);
}

void WindowsIconDownloader::onReadyRead() {
    if(!reply_ || !running_) return;
    const int status = reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray chunk = reply_->readAll();
    if(status != 200) return;   // an error page or a redirect body is dropped, never kept
    buffer_ += chunk;
    const WindowsIcons::Manifest& m = WindowsIcons::manifest();
    if(buffer_.size() > m.maxFileBytes || totalBytes_ + buffer_.size() > m.maxTotalBytes) fail(Result::TooLarge, m.files.at(index_).path);
}

void WindowsIconDownloader::onReplyFinished() {
    QNetworkReply* reply = qobject_cast<QNetworkReply*>(sender());
    if(!reply) return;
    reply->deleteLater();
    if(reply != reply_.data() || !running_) return;
    fileTimer_->stop();
    const WindowsIcons::Manifest& m = WindowsIcons::manifest();
    const WindowsIcons::FileEntry& entry = m.files.at(index_);
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if(status >= 300 && status < 400) {
        const QUrl location = reply->url().resolved(QUrl(QString::fromUtf8(reply->rawHeader("Location"))));
        if(hops_ >= kMaxRedirects) { fail(Result::RedirectRefused, entry.path, QStringLiteral("too many")); return; }
        if(!sameEndpoint(location, m)) { fail(Result::RedirectRefused, entry.path, location.host()); return; }
        const int hops = hops_ + 1;
        reply_.clear();
        fetch(location.toString(QUrl::FullyEncoded), hops);
        return;
    }
    if(timedOut_) { fail(Result::Timeout, entry.path); return; }
    if(reply->error() != QNetworkReply::NoError && status == 0) {
        const auto e = reply->error();
        if(e == QNetworkReply::OperationCanceledError || e == QNetworkReply::TimeoutError) fail(Result::Timeout, entry.path);
        else fail(Result::Offline, entry.path, reply->errorString());
        return;
    }
    if(status == 404 || status == 410) { fail(Result::NotFound, entry.path); return; }
    if(status != 200) { fail(Result::HttpError, entry.path, QString::number(status)); return; }
    buffer_ += reply->readAll();
    // The three checks, in this order, BEFORE anything is written: size limit, ICO container, the pinned sha256 (and exact size).
    if(buffer_.size() > m.maxFileBytes) { fail(Result::TooLarge, entry.path); return; }
    QString why;
    if(!WindowsIcons::validIco(buffer_, &why)) { fail(Result::BadFormat, entry.path, why); return; }
    if(buffer_.size() != entry.size || WindowsIcons::sha256Hex(buffer_) != entry.sha256) { fail(Result::HashMismatch, entry.path); return; }
    totalBytes_ += buffer_.size();
    if(totalBytes_ > m.maxTotalBytes) { fail(Result::TooLarge, entry.path, QStringLiteral("total")); return; }
    if(!WindowsIcons::writeStagedFile(stage_, entry, buffer_, &why)) { fail(Result::DiskError, entry.path, why); return; }
    buffer_.clear();
    reply_.clear();
    ++index_;
    Q_EMIT progress(index_, filesTotal());
    QTimer::singleShot(0, this, [this] { if(running_) fetchNext(); });
}

void WindowsIconDownloader::finalize() {
    finalizing_ = true;
    totalTimer_->stop();
    fileTimer_->stop();
    auto outcome = std::make_shared<FinalizeOutcome>();
    const QString stage = stage_;
    worker_ = QThread::create([outcome, stage] { outcome->ok = WindowsIcons::installStagedCache(stage, &outcome->why); });
    connect(worker_, &QThread::finished, this, [this, outcome] {
        worker_->deleteLater();
        worker_ = nullptr;
        if(!running_) return;
        if(!outcome->ok) { finalizing_ = false; fail(Result::DiskError, QString(), outcome->why); return; }
        running_ = false;
        finalizing_ = false;
        result_ = Result::Ok;
        stage_.clear();
        Q_EMIT finished(Result::Ok);
    });
    worker_->start();
}

void WindowsIconDownloader::fail(Result result, const QString& path, const QString& detail) {
    if(!running_) return;
    running_ = false;
    finalizing_ = false;
    aborting_ = true;
    fileTimer_->stop();
    totalTimer_->stop();
    if(reply_) { QPointer<QNetworkReply> r = reply_; reply_.clear(); r->disconnect(this); r->abort(); r->deleteLater(); }
    WindowsIcons::discardStage(stage_);
    stage_.clear();
    result_ = result;
    failedPath_ = path;
    detail_ = detail;
    Q_EMIT finished(result);
}

QString WindowsIconDownloader::messageFor(Result result, const QString& path, const QString& detail) {
    const QString file = path.isEmpty() ? QString() : path.section(QLatin1Char('/'), -1);
    switch(result) {
    case Result::Ok: return QString();
    case Result::None: return QString();
    case Result::Cancelled: return tr("O download foi cancelado.");
    case Result::Offline: return tr("Não foi possível acessar a internet. Verifique a conexão e tente de novo.");
    case Result::Timeout: return tr("O download demorou demais e foi interrompido.");
    case Result::NotFound: return tr("O arquivo %1 não existe mais no repositório. O repositório é de terceiros e pode ter sido alterado ou removido.").arg(file);
    case Result::HttpError: return tr("O servidor respondeu com um erro (%1) ao baixar %2.").arg(detail, file);
    case Result::HostRefused: return tr("O endereço do download não está na lista permitida e foi recusado.");
    case Result::RedirectRefused: return tr("O servidor tentou redirecionar o download para outro endereço. Por segurança, isso foi recusado.");
    case Result::TooLarge: return tr("O arquivo %1 é maior do que o limite permitido e foi recusado.").arg(file);
    case Result::BadFormat: return tr("O arquivo %1 não é um ícone (.ico) válido e foi recusado.").arg(file);
    case Result::HashMismatch: return tr("O arquivo %1 não confere com a verificação (sha256) fixada neste programa e foi recusado.").arg(file);
    case Result::DiskError: return tr("Não foi possível gravar os ícones na sua pasta de dados.");
    case Result::BadManifest: return tr("A lista de ícones deste programa é inválida.");
    }
    return QString();
}

}   // namespace PCManFM
