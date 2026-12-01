// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerportalelevate.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>

namespace ExplorerPortalElevate {

// The script root runs. CONSTANT: nothing of the user is interpolated, $1 and $2 are only ever used inside double quotes as arguments of install.
// Why each step:
//  1. root copies each source ONCE into its own 0700 directory (install -m 0600): from then on only root-owned copies are read, so a swap of the
//     user's file after the password (a link to /etc/shadow, a different .service) cannot change what is checked or written;
//  2. the copies must carry our marker, every line must be one of the expected ones and the ONE Exec= line must be exactly
//     Exec=$3/libexec/explorerqt-portal --backend, where $3 is the prefix the app put in argv (checked again here: absolute, [A-Za-z0-9_./-], no "..").
//     A foreign file fails here and nothing is written; a service file swapped for another prefix fails too;
//  3. only then the two copies are installed at the two FIXED destinations, 0644 root:root.
// Exit 3 = the content was refused (nothing written). The patterns are the ones of contentIsAcceptable() (tests compare both).
const char kInstallScript[] =
    "set -eu;umask 077;[ $# -eq 3 ] || exit 2;"
    "case \"$3\" in *[!A-Za-z0-9_./-]*|*..*|\"\") exit 2;; /*) ;; *) exit 2;; esac;"
    "d=$(/usr/bin/mktemp -d);trap '/usr/bin/rm -rf \"$d\"' EXIT;"
    "i=/usr/bin/install;g=/usr/bin/grep;"
    "$i -m 0600 -- \"$1\" \"$d/p\";$i -m 0600 -- \"$2\" \"$d/s\";"
    "n='org\\.freedesktop\\.impl\\.portal\\.desktop\\.explorerqt';"
    "$g -q 'Installed by ExplorerQt' \"$d/p\" || exit 3;$g -q 'Installed by ExplorerQt' \"$d/s\" || exit 3;"
    "if $g -qvE \"^(#.*|\\[portal\\]|DBusName=$n|Interfaces=org\\.freedesktop\\.impl\\.portal\\.FileChooser;|UseIn=x-explorerqt-optin)?\\$\" \"$d/p\";then exit 3;fi;"
    "if $g -qvE \"^(#.*|\\[D-BUS Service\\]|Name=$n|Exec=/[A-Za-z0-9_./-]+ --backend)?\\$\" \"$d/s\";then exit 3;fi;"
    "$g -qE \"^DBusName=$n\\$\" \"$d/p\" || exit 3;"
    "[ \"$($g -c '^Exec=' \"$d/s\")\" = 1 ] || exit 3;"
    "$g -qxF \"Exec=$3/libexec/explorerqt-portal --backend\" \"$d/s\" || exit 3;"
    "$i -D -m 0644 -o root -g root -- \"$d/p\" /usr/share/xdg-desktop-portal/portals/explorerqt.portal;"
    "$i -D -m 0644 -o root -g root -- \"$d/s\" /usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service";

namespace {

constexpr qint64 kMaxFile = 64 * 1024;
constexpr int kMaxRendered = 4096;

QString L(const char* s) { return QString::fromLatin1(s); }

bool lineAllowed(const QString& line, const QRegularExpression& keyword, const QRegularExpression& comment) {
    return line.isEmpty() || comment.match(line).hasMatch() || keyword.match(line).hasMatch();
}

bool fail(QString* why, const char* code) {
    if(why) *why = L(code);
    return false;
}

QString trimmedPrefix(QString prefix) {
    while(prefix.size() > 1 && prefix.endsWith(QLatin1Char('/'))) prefix.chop(1);
    return prefix;
}

}  // namespace

bool prefixIsValid(const QString& prefixIn) {
    const QString prefix = trimmedPrefix(prefixIn);
    // \A ... \z: `$` would accept a trailing newline
    static const QRegularExpression accepted(QStringLiteral("\\A/[A-Za-z0-9_./-]+\\z"));
    return accepted.match(prefix).hasMatch() && !prefix.contains(QStringLiteral(".."));
}

bool contentIsAcceptable(const QByteArray& portal, const QByteArray& service, const QString& prefixIn, QString* why) {
    const QString prefix = trimmedPrefix(prefixIn);
    if(!prefixIsValid(prefix)) return fail(why, "prefix-invalid");
    if(portal.isEmpty() || service.isEmpty() || portal.size() > kMaxRendered || service.size() > kMaxRendered) return fail(why, "size");
    if(!portal.contains(kMarker) || !service.contains(kMarker)) return fail(why, "marker-missing");
    for(const QByteArray& data : {portal, service}) {
        if(data.contains('\0') || data.contains('\r')) return fail(why, "control-character");
        if(QString::fromUtf8(data).contains(QChar::ReplacementCharacter)) return fail(why, "not-utf8");
    }
    const QString n = QRegularExpression::escape(L("org.freedesktop.impl.portal.desktop.explorerqt"));
    // comments: printable text only (no control and no bidi override can hide a command in a comment)
    static const QRegularExpression comment(QStringLiteral("\\A#[^\\x{0}-\\x{8}\\x{b}-\\x{1f}\\x{7f}-\\x{9f}\\x{200b}-\\x{200f}\\x{202a}-\\x{202e}\\x{2066}-\\x{2069}]*\\z"));
    const QRegularExpression portalKeys(QStringLiteral("\\A(\\[portal\\]|DBusName=%1|Interfaces=org\\.freedesktop\\.impl\\.portal\\.FileChooser;|UseIn=x-explorerqt-optin)\\z").arg(n));
    const QRegularExpression serviceKeys(QStringLiteral("\\A(\\[D-BUS Service\\]|Name=%1)\\z").arg(n));
    const QString execLine = L("Exec=") + prefix + L("/libexec/explorerqt-portal --backend");
    bool dbusName = false;
    for(const QString& line : QString::fromUtf8(portal).split(QLatin1Char('\n'))) {
        if(!lineAllowed(line, portalKeys, comment)) return fail(why, "portal-line");
        if(line == L("DBusName=org.freedesktop.impl.portal.desktop.explorerqt")) dbusName = true;
    }
    if(!dbusName) return fail(why, "portal-dbusname");
    int execs = 0;
    for(const QString& line : QString::fromUtf8(service).split(QLatin1Char('\n'))) {
        if(line.startsWith(QLatin1String("Exec="))) {
            if(line != execLine) return fail(why, "service-exec");
            ++execs;
        } else if(!lineAllowed(line, serviceKeys, comment)) {
            return fail(why, "service-line");
        }
    }
    if(execs != 1) return fail(why, "service-exec");
    if(why) why->clear();
    return true;
}

Rendered render(const QString& templatesDir, const QString& prefixIn) {
    Rendered out;
    const QString prefix = trimmedPrefix(prefixIn);
    if(!prefixIsValid(prefix)) { out.problem = L("prefix-invalid"); return out; }
    const auto read = [&](const QString& name, QByteArray* data) {
        QFile f(templatesDir + QLatin1Char('/') + name);
        if(!QFileInfo(f).isFile()) return L("template-missing");
        if(!f.open(QIODevice::ReadOnly) || f.size() > kMaxRendered) return L("template-unreadable");
        *data = f.readAll();
        return QString();
    };
    QByteArray portal, tmpl;
    QString problem = read(L("explorerqt.portal"), &portal);
    if(problem.isEmpty()) problem = read(L("org.freedesktop.impl.portal.desktop.explorerqt.service.in"), &tmpl);
    if(!problem.isEmpty()) { out.problem = problem; return out; }
    QByteArray service = tmpl;
    service.replace("@PREFIX@", prefix.toUtf8());
    if(QRegularExpression(QStringLiteral("@[A-Z_]*@")).match(QString::fromUtf8(service)).hasMatch()) { out.problem = L("unexpanded-variable"); return out; }
    QString why;
    if(!contentIsAcceptable(portal, service, prefix, &why)) { out.problem = L("content-refused"); return out; }
    out.ok = true;
    out.portal = portal;
    out.service = service;
    out.prefix = prefix;
    return out;
}

QStringList installProgramArguments(const QString& portalFile, const QString& serviceFile, const QString& prefix) {
    return {L(kSh), QStringLiteral("-c"), L(kInstallScript), QStringLiteral("explorerqt-system-files"), portalFile, serviceFile, prefix};
}

QStringList removeProgramArguments() {
    return {L(kRm), QStringLiteral("-f"), QStringLiteral("--"), L(kPortalDest), L(kServiceDest)};
}

FileState inspect(const QString& path, const QString& dpkgInfoDir) {
    FileState st;
    st.path = path;
    const QFileInfo fi(path);
    if(fi.isSymLink()) { st.kind = FileState::Symlink; return st; }
    if(!fi.exists()) return st;
    // a file of the .deb: the package manager owns it
    const QDir info(dpkgInfoDir);
    const QStringList lists = info.entryList({QStringLiteral("explorerqt.list"), QStringLiteral("explorerqt:*.list")}, QDir::Files);
    for(const QString& name : lists) {
        QFile list(info.filePath(name));
        if(!list.open(QIODevice::ReadOnly)) continue;
        while(!list.atEnd()) {
            if(QString::fromUtf8(list.readLine(8192)).trimmed() == path) { st.kind = FileState::Package; return st; }
        }
    }
    QFile f(path);
    if(!fi.isFile() || fi.size() > kMaxFile || !f.open(QIODevice::ReadOnly)) { st.kind = FileState::Foreign; return st; }
    const QByteArray data = f.readAll();
    if(data.contains(kMarker)) { st.kind = FileState::Ours; st.content = data; }
    else st.kind = FileState::Foreign;
    return st;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------

Job::Job(QObject* parent) : QObject(parent) {
    process_ = new QProcess(this);
    process_->setProcessChannelMode(QProcess::SeparateChannels);
    process_->setStandardInputFile(QProcess::nullDevice());
    connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) { onFinished(code, int(status)); });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { onError(int(e)); });
    limit_ = new QTimer(this);
    limit_->setSingleShot(true);
    limit_->setInterval(kMaxWaitMs);
    connect(limit_, &QTimer::timeout, this, [this] { timedOut_ = true; cancel(); });
}

Job::~Job() { stopProcess(); }

void Job::stopProcess() {
    if(!process_) return;
    process_->disconnect(this);
    if(process_->state() != QProcess::NotRunning) {
        process_->terminate();
        if(!process_->waitForFinished(1500)) {
            process_->kill();
            process_->waitForFinished(1000);
        }
    }
}

QString Job::workDirectory() const { return work_ ? work_->path() : QString(); }

bool Job::begin(const QString& elevator, const QStringList& program, Kind kind, QString* error) {
    const auto refuse = [&](const char* code) { if(error) *error = L(code); return false; };
    if(running_) return refuse("busy");
    if(!elevator.startsWith(QLatin1Char('/')) || program.isEmpty() || !program.first().startsWith(QLatin1Char('/'))) return refuse("not-absolute");
    kind_ = kind;
    cancelling_ = timedOut_ = notStarted_ = false;
    running_ = true;
    limit_->start();
    // --disable-internal-agent: without a graphical agent pkexec must fail (127), not start a text prompt on the terminal that launched the app
    process_->start(elevator, QStringList{QStringLiteral("--disable-internal-agent")} + program);
    return true;
}

bool Job::startInstall(const QString& elevator, const Rendered& content, QString* error) {
    const auto refuse = [&](const char* code) { if(error) *error = L(code); return false; };
    if(running_) return refuse("busy");
    if(!content.ok) return refuse("content-refused");
    QString why;
    if(!contentIsAcceptable(content.portal, content.service, content.prefix, &why)) return refuse("content-refused");
    work_ = std::make_unique<QTemporaryDir>(QDir::tempPath() + QStringLiteral("/explorerqt-portal-XXXXXX"));
    if(!work_->isValid()) { work_.reset(); return refuse("temp-dir"); }
    // mkdtemp already gives 0700; say it again, a umask or a filesystem quirk must not widen it
    QFile::setPermissions(work_->path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QString portalFile = work_->filePath(QStringLiteral("explorerqt.portal"));
    const QString serviceFile = work_->filePath(QStringLiteral("org.freedesktop.impl.portal.desktop.explorerqt.service"));
    const auto write = [](const QString& path, const QByteArray& data) {
        QFile f(path);
        if(!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        return f.write(data) == data.size() && f.flush();
    };
    if(!write(portalFile, content.portal) || !write(serviceFile, content.service)) { work_.reset(); return refuse("temp-write"); }
    if(!begin(elevator, installProgramArguments(portalFile, serviceFile, content.prefix), Kind::Install, error)) { work_.reset(); return false; }
    return true;
}

bool Job::startRemove(const QString& elevator, QString* error) {
    return begin(elevator, removeProgramArguments(), Kind::Remove, error);
}

void Job::cancel() {
    if(!running_) return;
    cancelling_ = true;
    if(process_->state() == QProcess::NotRunning) return;
    process_->terminate();   // pkexec is setuid but its REAL uid is ours: we may signal it (like Ctrl-C in a terminal)
    QTimer::singleShot(1500, this, [this] { if(running_ && process_->state() != QProcess::NotRunning) process_->kill(); });
}

void Job::onError(int error) {
    if(error != int(QProcess::FailedToStart) || !running_) return;
    notStarted_ = true;
    // Qt reports a failed exec from inside start(): answer one turn later so the caller's own call has returned
    QTimer::singleShot(0, this, [this] { if(running_) finish(Result::NotStarted, -1); });
}

void Job::onFinished(int exitCode, int exitStatus) {
    if(!running_ || notStarted_) return;
    Result result;
    if(timedOut_) result = Result::TimedOut;
    else if(cancelling_) result = Result::Interrupted;
    else if(exitStatus != int(QProcess::NormalExit)) result = Result::Failed;
    else if(exitCode == 0) result = Result::Success;
    else if(exitCode == 126) result = Result::NotAuthorized;
    else if(exitCode == 127) result = Result::NoAgent;
    else if(exitCode == kContentRefused && kind_ == Kind::Install) result = Result::ContentRefused;
    else result = Result::Failed;
    finish(result, exitCode);
}

void Job::finish(Result result, int exitCode) {
    limit_->stop();
    running_ = false;
    const QString text = QString::fromUtf8(process_->readAllStandardError().left(2000)).trimmed();
    work_.reset();   // the private directory goes away with the job
    Q_EMIT finished(kind_, result, exitCode, text);
}

}  // namespace ExplorerPortalElevate
