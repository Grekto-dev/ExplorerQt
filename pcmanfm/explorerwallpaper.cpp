// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerwallpaper.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <gio/gio.h>

namespace PCManFM {
namespace ExplorerWallpaper {

namespace {
Seams g_seams;

QString findProgram(const QString& name) {
    if(!g_seams.programDirectory.isEmpty()) {
        const QString path = g_seams.programDirectory + QLatin1Char('/') + name;
        return QFileInfo(path).isExecutable() ? path : QString();
    }
    return QStandardPaths::findExecutable(name);
}

bool schemaHasKeys(const QString& schema, const QStringList& keys) {
    if(g_seams.schemasSet) {
        const auto it = g_seams.schemas.constFind(schema);
        if(it == g_seams.schemas.constEnd()) return false;
        for(const QString& k : keys) if(!it->contains(k)) return false;
        return true;
    }
    GSettingsSchemaSource* source = g_settings_schema_source_get_default();
    if(!source) return false;
    GSettingsSchema* s = g_settings_schema_source_lookup(source, schema.toUtf8().constData(), TRUE);
    if(!s) return false;
    bool all = true;
    for(const QString& k : keys) if(!g_settings_schema_has_key(s, k.toUtf8().constData())) all = false;
    g_settings_schema_unref(s);
    return all;
}
bool schemaHasKey(const QString& schema, const QString& key) { return schemaHasKeys(schema, {key}); }

}  // namespace

Seams& seams() { return g_seams; }
void resetSeams() { g_seams = Seams(); }

Environment environmentOfProcess() {
    Environment e;
    e.currentDesktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    e.session = qEnvironmentVariable("DESKTOP_SESSION");
    return e;
}

Desktop detect(const Environment& environment) {
    const auto of = [](const QString& token) {
        const QString t = token.trimmed().toLower();
        if(t == QLatin1String("x-cinnamon") || t == QLatin1String("cinnamon")) return Desktop::Cinnamon;
        if(t == QLatin1String("gnome") || t == QLatin1String("gnome-classic") || t == QLatin1String("unity") || t == QLatin1String("budgie")) return Desktop::Gnome;
        if(t == QLatin1String("mate")) return Desktop::Mate;
        if(t == QLatin1String("kde") || t == QLatin1String("plasma")) return Desktop::Kde;
        if(t == QLatin1String("xfce")) return Desktop::Xfce;
        if(t == QLatin1String("lxqt")) return Desktop::Lxqt;
        return Desktop::None;
    };
    for(const QString& token : environment.currentDesktop.split(QLatin1Char(':'), Qt::SkipEmptyParts)) {
        const Desktop d = of(token);
        if(d != Desktop::None) return d;
    }
    if(environment.currentDesktop.trimmed().isEmpty()) {   // no XDG name: the session name (cinnamon, gnome-xorg, plasma, ...)
        QString s = environment.session.trimmed().toLower();
        if(s.startsWith(QLatin1String("gnome"))) s = QStringLiteral("gnome");
        return of(s);
    }
    return Desktop::None;
}

namespace { int g_capabilityRuns = 0; }
int capabilityComputations() { return g_capabilityRuns; }

#ifdef EXPLORER_TEST_HOOKS
// Test builds only: a mutation run switches the cache off to prove the budget test notices it. The shipped binary never reads this variable.
bool capabilityCacheOffForTests() { return qEnvironmentVariableIsSet("EXPLORER_NO_CAPABILITY_CACHE"); }
#else
constexpr bool capabilityCacheOffForTests() { return false; }
#endif

Capability capabilityCached() {
    static Capability last;
    static Environment lastEnvironment;
    static QElapsedTimer age;
    static bool have = false;
    const bool armed = g_seams.environmentSet || g_seams.schemasSet || !g_seams.programDirectory.isEmpty();
    const Environment now = environmentOfProcess();
    if(!armed && have && age.isValid() && age.elapsed() < 20000 && now.currentDesktop == lastEnvironment.currentDesktop && now.session == lastEnvironment.session
       && !capabilityCacheOffForTests()) return last;
    const Capability c = capability();
    if(!armed) { last = c; lastEnvironment = now; age.start(); have = true; }
    return c;
}

Capability capability() {
    ++g_capabilityRuns;
    Capability c;
    const Environment env = g_seams.environmentSet ? g_seams.environment : environmentOfProcess();
    c.desktop = detect(env);
    const auto missing = [&c](const QString& text) { c.available = false; c.reason = text; return c; };
    const auto ok = [&c] { c.available = true; return c; };
    const QString unavailable = QCoreApplication::translate("PCManFM::ExplorerWallpaper", "Definir como fundo de tela não é possível neste ambiente de área de trabalho.");
    switch(c.desktop) {
    case Desktop::None: return missing(unavailable);
    case Desktop::Cinnamon:
        if(findProgram(QStringLiteral("gsettings")).isEmpty() || !schemaHasKeys(QStringLiteral("org.cinnamon.desktop.background"), {QStringLiteral("picture-uri"), QStringLiteral("picture-options")})) return missing(unavailable);
        return ok();
    case Desktop::Gnome:
        if(findProgram(QStringLiteral("gsettings")).isEmpty() || !schemaHasKeys(QStringLiteral("org.gnome.desktop.background"), {QStringLiteral("picture-uri"), QStringLiteral("picture-options")})) return missing(unavailable);
        return ok();
    case Desktop::Mate:
        if(findProgram(QStringLiteral("gsettings")).isEmpty() || !schemaHasKeys(QStringLiteral("org.mate.background"), {QStringLiteral("picture-filename"), QStringLiteral("picture-options")})) return missing(unavailable);
        return ok();
    case Desktop::Kde:
        if(findProgram(QStringLiteral("plasma-apply-wallpaperimage")).isEmpty()) return missing(unavailable);
        return ok();
    case Desktop::Xfce:
        if(findProgram(QStringLiteral("xfconf-query")).isEmpty()) return missing(unavailable);
        return ok();
    case Desktop::Lxqt:
        if(findProgram(QStringLiteral("pcmanfm-qt")).isEmpty()) return missing(unavailable);
        return ok();
    }
    return missing(unavailable);
}

bool mimeSupported(const QByteArray& mime) {
    static const QList<QByteArray> types = {"image/jpeg", "image/png", "image/bmp", "image/x-bmp", "image/x-ms-bmp", "image/webp", "image/tiff", "image/gif", "image/svg+xml", "image/avif"};
    return types.contains(mime);
}

QString uriOf(const QString& absolutePath) {
    QString uri = QString::fromLatin1(QUrl::fromLocalFile(absolutePath).toEncoded(QUrl::FullyEncoded));
    uri.replace(QLatin1Char('\''), QStringLiteral("%27"));   // a sub-delimiter QUrl leaves as it is; it must never reach a GVariant literal
    uri.replace(QLatin1Char('\\'), QStringLiteral("%5C"));
    return uri;
}

QString gvariantString(const QString& value) {
    QString out = QStringLiteral("'");
    for(const QChar c : value) {
        const ushort u = c.unicode();
        if(c == QLatin1Char('\\')) out += QStringLiteral("\\\\");
        else if(c == QLatin1Char('\'')) out += QStringLiteral("\\'");
        else if(u < 0x20 || u == 0x7f) out += QStringLiteral("\\u%1").arg(u, 4, 16, QLatin1Char('0'));
        else out += c;
    }
    return out + QLatin1Char('\'');
}

// ---- the job ----------------------------------------------------------------------------------------------------------------------------------------------------
Job::Job(QObject* parent) : QObject(parent) {
    timer_ = new QTimer(this);
    timer_->setSingleShot(true);
    connect(timer_, &QTimer::timeout, this, [this] {
        timedOut_ = true;
        if(process_) process_->kill();
    });
}

Job::~Job() {
    if(process_) {
        process_->disconnect(this);
        if(process_->state() != QProcess::NotRunning) { process_->kill(); process_->waitForFinished(1000); }
    }
}

QString Job::detail(const QString& standardError) {
    QString line;
    for(const QString& l : standardError.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) { line = l.trimmed(); if(!line.isEmpty()) break; }
    QString clean;
    for(const QChar c : line) clean += (c.unicode() < 0x20 || c.unicode() == 0x7f) ? QLatin1Char(' ') : c;
    return clean.left(240);
}

void Job::queue(const QString& program, const QStringList& arguments, std::function<void(const QString&)> then) {
    queue_.append({program, arguments, std::move(then)});
}
void Job::queueNext(const QString& program, const QStringList& arguments) { queue_.prepend({program, arguments, {}}); }

void Job::planGSettings(const QString& schema, const QString& pictureKey, const QString& value, bool darkKey) {
    const QString gsettings = QStringLiteral("gsettings");
    // 1. "none" would show nothing: "zoom" is Windows' "Preencher"; any other choice of the user stays
    queue(gsettings, {QStringLiteral("get"), schema, QStringLiteral("picture-options")}, [this, gsettings, schema](const QString& out) {
        if(out.trimmed() == QLatin1String("'none'")) queueNext(gsettings, {QStringLiteral("set"), schema, QStringLiteral("picture-options"), QStringLiteral("'zoom'")});
    });
    // 2. the picture
    queue(gsettings, {QStringLiteral("set"), schema, pictureKey, value});
    // 3. a desktop with a dark variant of the key: also that one when the dark style is the one in use
    if(darkKey) {
        queue(gsettings, {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("color-scheme")}, [this, gsettings, schema, value](const QString& out) {
            if(out.contains(QLatin1String("prefer-dark"))) queueNext(gsettings, {QStringLiteral("set"), schema, QStringLiteral("picture-uri-dark"), value});
        });
    }
}

void Job::start(const QString& path) {
    if(running_) return;
    running_ = true;
    timedOut_ = false;
    queue_.clear();
    const QString canonical = QFileInfo(path).canonicalFilePath();
    if(canonical.isEmpty() || !QFileInfo(canonical).isFile()) {
        end(false, QCoreApplication::translate("PCManFM::ExplorerWallpaper", "O arquivo de imagem não foi encontrado."));
        return;
    }
    path_ = canonical;
    uri_ = uriOf(canonical);
    const Capability cap = capability();
    if(!cap.available) { end(false, cap.reason); return; }
    switch(cap.desktop) {
    case Desktop::Cinnamon: planGSettings(QStringLiteral("org.cinnamon.desktop.background"), QStringLiteral("picture-uri"), gvariantString(uri_), schemaHasKey(QStringLiteral("org.cinnamon.desktop.background"), QStringLiteral("picture-uri-dark"))); break;
    case Desktop::Gnome: planGSettings(QStringLiteral("org.gnome.desktop.background"), QStringLiteral("picture-uri"), gvariantString(uri_), schemaHasKey(QStringLiteral("org.gnome.desktop.background"), QStringLiteral("picture-uri-dark"))); break;
    case Desktop::Mate: planGSettings(QStringLiteral("org.mate.background"), QStringLiteral("picture-filename"), gvariantString(path_), false); break;
    case Desktop::Kde: queue(QStringLiteral("plasma-apply-wallpaperimage"), {path_}); break;
    case Desktop::Lxqt: queue(QStringLiteral("pcmanfm-qt"), {QStringLiteral("--set-wallpaper"), path_}); break;
    case Desktop::Xfce:
        queue(QStringLiteral("xfconf-query"), {QStringLiteral("-c"), QStringLiteral("xfce4-desktop"), QStringLiteral("-l")}, [this](const QString& out) {
            static const QRegularExpression property(QStringLiteral("^/backdrop/screen[0-9]+/monitor[A-Za-z0-9_.:-]+/workspace[0-9]+/last-image$"));
            QStringList found;
            for(const QString& l : out.split(QLatin1Char('\n'))) if(property.match(l.trimmed()).hasMatch() && found.size() < 64) found << l.trimmed();
            if(found.isEmpty()) { queue_.clear(); end(false, QCoreApplication::translate("PCManFM::ExplorerWallpaper", "Nenhuma tela do Xfce foi encontrada para receber a imagem.")); return; }
            for(int i = found.size() - 1; i >= 0; --i)
                queueNext(QStringLiteral("xfconf-query"), {QStringLiteral("-c"), QStringLiteral("xfce4-desktop"), QStringLiteral("-p"), found[i], QStringLiteral("-s"), path_});
        });
        break;
    case Desktop::None: break;
    }
    next();
}

void Job::next() {
    if(!running_) return;
    if(queue_.isEmpty()) { end(true, QString()); return; }
    const Step step = queue_.takeFirst();
    const QString program = findProgram(step.program);
    if(program.isEmpty()) { end(false, QCoreApplication::translate("PCManFM::ExplorerWallpaper", "Definir como fundo de tela não é possível neste ambiente de área de trabalho.")); return; }
    if(process_) { process_->disconnect(this); process_->deleteLater(); }
    process_ = new QProcess(this);
    process_->setProcessChannelMode(QProcess::SeparateChannels);
    process_->setProgram(program);
    process_->setArguments(step.arguments);   // one argument stays one argument: no shell anywhere
    const auto then = step.then;
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if(error == QProcess::FailedToStart && running_) { timer_->stop(); end(false, QCoreApplication::translate("PCManFM::ExplorerWallpaper", "Não foi possível executar o programa que define o fundo de tela.")); }
    });
    connect(process_, &QProcess::finished, this, [this, then](int code, QProcess::ExitStatus status) {
        if(!running_) return;
        timer_->stop();
        const QString out = QString::fromUtf8(process_->readAllStandardOutput());
        const QString err = QString::fromUtf8(process_->readAllStandardError());
        if(timedOut_) { end(false, QCoreApplication::translate("PCManFM::ExplorerWallpaper", "O programa que define o fundo de tela não respondeu a tempo.")); return; }
        if(status != QProcess::NormalExit || code != 0) {
            const QString why = detail(err);
            end(false, why.isEmpty() ? QCoreApplication::translate("PCManFM::ExplorerWallpaper", "Não foi possível definir o fundo de tela.")
                                     : QCoreApplication::translate("PCManFM::ExplorerWallpaper", "Não foi possível definir o fundo de tela: %1").arg(why));
            return;
        }
        if(then) then(out);
        QTimer::singleShot(0, this, [this] { next(); });
    });
    timer_->start(g_seams.stepTimeoutMs);
    process_->start();
    process_->closeWriteChannel();
}

void Job::end(bool ok, const QString& message) {
    if(!running_) return;
    running_ = false;
    queue_.clear();
    timer_->stop();
    Q_EMIT finished(ok, message);
}

}  // namespace ExplorerWallpaper
}  // namespace PCManFM
