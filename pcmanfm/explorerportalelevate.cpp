// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerportalelevate.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

#include <signal.h>
#include <sys/types.h>

namespace ExplorerPortalElevate {

// ---- the two files root writes: byte for byte packaging/portal/explorerqt.portal and ...service.in (with @PREFIX@ = the prefix) ----------------
// Compared with the files of the repository by tests/portalprefs (the script is run against a sandbox root) and tests/test_portal_elevation.py: a
// change of a template that is not made here breaks them. They contain no `$`, backtick or backslash (the service text goes through an unquoted
// here-document); the test checks that too.
#define EXPLORERQT_PORTAL_TEXT R"TXT(# Installed by ExplorerQt (package explorerqt, or scripts/portal-system-files.sh). Inert on its own: xdg-desktop-portal picks a backend for
# an interface only from portals.conf; this file just says what the backend CAN do. It is used only after the user turns the option on
# (explorerqt-portal --enable writes ~/.config/xdg-desktop-portal/portals.conf) and the portal is restarted.
[portal]
DBusName=org.freedesktop.impl.portal.desktop.explorerqt
Interfaces=org.freedesktop.impl.portal.FileChooser;
# UseIn is the old way of choosing a backend by desktop name (used only when no portals.conf exists at all). A name no desktop uses keeps
# this backend from ever being chosen that way: the opt-in is the portals.conf line, nothing else.
UseIn=x-explorerqt-optin
)TXT"
#define EXPLORERQT_SERVICE_HEAD R"TXT(# Installed by ExplorerQt (package explorerqt, or scripts/portal-system-files.sh). The bus starts the backend only when a portal call
# reaches it, which happens only after the user turned the option on. The install prefix is filled in when the file is installed:
# /opt/explorerqt in the package, the prefix given to the script for a copy under ~/.local/opt/explorerqt. Exec is not run by a shell:
# absolute path, arguments split at blanks.
[D-BUS Service]
Name=org.freedesktop.impl.portal.desktop.explorerqt
Exec=)TXT"
#define EXPLORERQT_SERVICE_TAIL R"TXT(/libexec/explorerqt-portal --backend
)TXT"

// ---- the script root runs to INSTALL ---------------------------------------------------------------------------------------------------------
// CONSTANT: nothing of the user is interpolated, and root opens NO file the user controls. The only datum from the user is $1, the prefix.
//  1. the first line is a readable comment: polkit shows the first 38 and last 37 characters of the command line, so the window says what this is
//     (it shows the command; it does not authenticate who asked for it);
//  2. $1 must be absolute, [A-Za-z0-9_./-], no "..", "//", "/./", at most 200 bytes, not below /tmp, /var/tmp, /run, /dev, /proc, /sys;
//  3. each of the two fixed destinations, if it exists, must be a regular file that is not a link, carries our marker and is not listed by the
//     explorerqt package (a file of somebody else, or of the .deb, is refused: exit 3, nothing written);
//  4. the two files are generated into a 0700 directory made by root (mktemp -d) from the templates above and then put in place with install
//     (-m 0644 -o root -g root; install replaces a link at the destination, it does not write through it).
// Status of every command is checked (`set -e` is not used: it ignores what sits inside `if`); grep exit 2 is an error, not "no match".
const char kInstallScript[] =
    R"SH(# ExplorerQt: instalar arquivos do portal
LC_ALL=C; export LC_ALL
set -u
umask 077
[ $# -eq 1 ] || exit 2
case "$1" in
    ""|[!/]*|*[!A-Za-z0-9_./-]*|*..*|*//*|*/./*|*/.|*/) exit 2;;
    /tmp|/tmp/*|/var/tmp|/var/tmp/*|/run|/run/*|/dev|/dev/*|/proc|/proc/*|/sys|/sys/*) exit 2;;
esac
[ ${#1} -le 200 ] || exit 2
p="$1"
portal=/usr/share/xdg-desktop-portal/portals/explorerqt.portal
service=/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service
for f in "$portal" "$service"; do
    if [ -L "$f" ]; then exit 3; fi
    [ -e "$f" ] || continue
    [ -f "$f" ] || exit 3
    /usr/bin/grep -qF -e 'Installed by ExplorerQt' -- "$f"; r=$?
    case $r in 0) ;; 1) exit 3;; *) exit 5;; esac
    for l in /var/lib/dpkg/info/explorerqt.list /var/lib/dpkg/info/explorerqt:*.list; do
        [ -f "$l" ] || continue
        /usr/bin/grep -qxF -e "$f" -- "$l"; r=$?
        case $r in 1) ;; 0) exit 3;; *) exit 5;; esac
    done
done
d=$(/usr/bin/mktemp -d) || exit 5
trap '/usr/bin/rm -rf -- "$d"' EXIT
/usr/bin/cat > "$d/p" <<'EOT' || exit 5
)SH" EXPLORERQT_PORTAL_TEXT R"SH(EOT
/usr/bin/cat > "$d/s" <<EOT || exit 5
)SH" EXPLORERQT_SERVICE_HEAD R"SH(${p})SH" EXPLORERQT_SERVICE_TAIL R"SH(EOT
/usr/bin/install -D -m 0644 -o root -g root -- "$d/p" "$portal" || exit 5
/usr/bin/install -D -m 0644 -o root -g root -- "$d/s" "$service" || exit 5
exit 0
)SH";

// ---- the script root runs to REMOVE ----------------------------------------------------------------------------------------------------------
// Constant too, no arguments. For EACH of the two fixed paths root itself checks: not a link, a regular file, our marker, not listed by the
// package. Only if both pass (an absent one is skipped) it removes them; otherwise exit 3 and nothing is removed.
const char kRemoveScript[] =
    R"SH(# ExplorerQt: remover arquivos do portal
LC_ALL=C; export LC_ALL
set -u
umask 077
[ $# -eq 0 ] || exit 2
portal=/usr/share/xdg-desktop-portal/portals/explorerqt.portal
service=/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service
for f in "$portal" "$service"; do
    if [ -L "$f" ]; then exit 3; fi
    [ -e "$f" ] || continue
    [ -f "$f" ] || exit 3
    /usr/bin/grep -qF -e 'Installed by ExplorerQt' -- "$f"; r=$?
    case $r in 0) ;; 1) exit 3;; *) exit 5;; esac
    for l in /var/lib/dpkg/info/explorerqt.list /var/lib/dpkg/info/explorerqt:*.list; do
        [ -f "$l" ] || continue
        /usr/bin/grep -qxF -e "$f" -- "$l"; r=$?
        case $r in 1) ;; 0) exit 3;; *) exit 5;; esac
    done
done
for f in "$portal" "$service"; do
    /usr/bin/rm -f -- "$f" || exit 5
done
exit 0
)SH";

namespace {

constexpr qint64 kMaxFile = 64 * 1024;

using SignalFn = int (*)(long pid, int signal);
int realSignal(long pid, int signal) { return ::kill(static_cast<pid_t>(pid), signal); }
SignalFn g_signal = realSignal;
int g_maxWaitMs = Job::kMaxWaitMs;
int g_escalationMs = 1500;

// pid <= 1 would be a broadcast / init: never signalled
int sendSignal(long pid, int signal) { return pid > 1 ? g_signal(pid, signal) : -1; }

QString L(const char* s) { return QString::fromLatin1(s); }

QString trimmedPrefix(QString prefix) {
    while(prefix.size() > 1 && prefix.endsWith(QLatin1Char('/'))) prefix.chop(1);
    return prefix;
}

// Jobs that were let go while their process still runs. The QProcess must not be destroyed while it runs (Qt 6.4's destructor kills it and waits up
// to 30 s in the UI thread: root's process cannot be killed by us, so that is a frozen window), so this object keeps it until it ends and then
// deletes itself. Nothing is connected to the page that was dropped. The registry is never destroyed (nothing is "leaked" at exit).
QSet<QObject*>* pendingReapers() {
    static auto* set = new QSet<QObject*>;
    return set;
}

class Reaper : public QObject {
public:
    Reaper(QProcess* process, bool killLater) : process_(process) {
        process->setParent(this);
        pendingReapers()->insert(this);
        connect(process, &QProcess::finished, this, [this] { done(); });
        connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if(e == QProcess::FailedToStart) done(); });
        if(killLater) {
            QTimer::singleShot(g_escalationMs, this, [this] {
                if(process_->state() != QProcess::NotRunning) sendSignal(long(process_->processId()), SIGKILL);   // failing is fine: nobody waits
            });
        }
    }
    ~Reaper() override { pendingReapers()->remove(this); }

private:
    void done() { deleteLater(); }
    QProcess* process_;
};

}  // namespace

int releasedJobsPending() { return int(pendingReapers()->size()); }

#ifdef EXPLORER_TEST_HOOKS
void setSignalFunctionForTesting(SignalFunction function) { g_signal = function ? function : realSignal; }
void setMaxWaitForTesting(int milliseconds) { g_maxWaitMs = milliseconds > 0 ? milliseconds : Job::kMaxWaitMs; }
void setEscalationForTesting(int milliseconds) { g_escalationMs = milliseconds > 0 ? milliseconds : 1500; }
#endif

bool prefixIsValid(const QString& prefixIn) {
    const QString prefix = trimmedPrefix(prefixIn);
    // \A ... \z: `$` would accept a trailing newline
    static const QRegularExpression accepted(QStringLiteral("\\A/[A-Za-z0-9_./-]+\\z"));
    if(!accepted.match(prefix).hasMatch() || prefix.size() > kMaxPrefix) return false;
    if(prefix.contains(QStringLiteral("..")) || prefix.contains(QStringLiteral("//")) || prefix.contains(QStringLiteral("/./")) || prefix.endsWith(QStringLiteral("/."))) return false;
    for(const char* dir : {"/tmp", "/var/tmp", "/run", "/dev", "/proc", "/sys"}) {
        const QString d = L(dir);
        if(prefix == d || prefix.startsWith(d + QLatin1Char('/'))) return false;
    }
    return true;
}

QByteArray expectedPortal() { return QByteArray(EXPLORERQT_PORTAL_TEXT); }

QByteArray expectedService(const QString& prefix) {
    return QByteArray(EXPLORERQT_SERVICE_HEAD) + trimmedPrefix(prefix).toUtf8() + QByteArray(EXPLORERQT_SERVICE_TAIL);
}

QStringList installProgramArguments(const QString& prefix) {
    return {L(kSh), QStringLiteral("-c"), L(kInstallScript), QStringLiteral("explorerqt-system-files"), trimmedPrefix(prefix)};
}

QStringList removeProgramArguments() {
    return {L(kSh), QStringLiteral("-c"), L(kRemoveScript), QStringLiteral("explorerqt-system-files")};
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

// ---------------------------------------------------------------------------------------------------------------------------------------------

Job::Job(QObject* parent) : QObject(parent) {
    limit_ = new QTimer(this);
    limit_->setSingleShot(true);
    connect(limit_, &QTimer::timeout, this, [this] { if(running_) { timedOut_ = true; stopRequest(); } });
    escalate_ = new QTimer(this);
    escalate_->setSingleShot(true);
    connect(escalate_, &QTimer::timeout, this, [this] { escalate(); });
}

// NEVER waits: no waitForFinished, no kill-and-wait. A running process gets a polite SIGTERM (works before the password: pkexec is ours; after it
// the child is root's and the signal fails) and is handed to a Reaper that deletes it when it ends.
Job::~Job() {
    if(!running_ || !process_) return;
    process_->disconnect(this);
    if(process_->state() == QProcess::NotRunning) return;   // a child of this object: destroyed with it, nothing runs
    const bool signalled = sendSignal(long(process_->processId()), SIGTERM) == 0;
    new Reaper(process_, signalled);
    process_ = nullptr;
}

bool Job::begin(const QString& elevator, const QStringList& program, Kind kind, QString* error) {
    const auto refuse = [&](const char* code) { if(error) *error = L(code); return false; };
    if(running_) return refuse("busy");
    if(!elevator.startsWith(QLatin1Char('/')) || program.isEmpty() || !program.first().startsWith(QLatin1Char('/'))) return refuse("not-absolute");
    kind_ = kind;
    cancelling_ = timedOut_ = notStarted_ = false;
    step_ = 0;
    process_ = new QProcess(this);
    process_->setProcessChannelMode(QProcess::SeparateChannels);
    process_->setStandardInputFile(QProcess::nullDevice());
    connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) { onFinished(code, int(status)); });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { onError(int(e)); });
    running_ = true;
    limit_->start(g_maxWaitMs);
    // --disable-internal-agent: without a graphical agent pkexec must fail (127), not start a text prompt on the terminal that launched the app
    process_->start(elevator, QStringList{QStringLiteral("--disable-internal-agent")} + program);
    return true;
}

bool Job::startInstall(const QString& elevator, const QString& prefix, QString* error) {
    if(running_) { if(error) *error = L("busy"); return false; }
    if(!prefixIsValid(prefix)) { if(error) *error = L("prefix-invalid"); return false; }
    return begin(elevator, installProgramArguments(prefix), Kind::Install, error);
}

bool Job::startRemove(const QString& elevator, QString* error) {
    return begin(elevator, removeProgramArguments(), Kind::Remove, error);
}

bool Job::cancel() {
    if(!running_ || !process_ || process_->state() == QProcess::NotRunning) return false;
    if(sendSignal(long(process_->processId()), SIGTERM) != 0) {
        // the request is already root's (EPERM): do not promise anything; let go one turn later so the caller's own call has returned
        QTimer::singleShot(0, this, [this] { if(running_) letGo(Result::StillRunning); });
        return false;
    }
    cancelling_ = true;
    step_ = 1;
    escalate_->start(g_escalationMs);
    return true;
}

// the time limit: the same as a cancel, but the result says "nobody answered"
void Job::stopRequest() {
    if(!process_ || process_->state() == QProcess::NotRunning) return;   // the failed start answers by itself
    if(sendSignal(long(process_->processId()), SIGTERM) != 0) { letGo(Result::StillRunning); return; }
    step_ = 1;
    escalate_->start(g_escalationMs);
}

// TERM was sent and the child is still there: KILL, and if that does not end it either, let it go (the UI is never held)
void Job::escalate() {
    if(!running_ || !process_ || process_->state() == QProcess::NotRunning) return;
    if(step_ == 1) {
        step_ = 2;
        if(sendSignal(long(process_->processId()), SIGKILL) != 0) { letGo(Result::StillRunning); return; }
        escalate_->start(g_escalationMs);
        return;
    }
    letGo(Result::StillRunning);
}

void Job::letGo(Result result) {
    if(process_) {
        process_->disconnect(this);
        if(process_->state() == QProcess::NotRunning) process_->deleteLater();
        else new Reaper(process_, false);
        process_ = nullptr;
    }
    finish(result, -1);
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
    else if(exitCode == kRefused) result = Result::Refused;
    else result = Result::Failed;
    finish(result, exitCode);
}

void Job::finish(Result result, int exitCode) {
    limit_->stop();
    escalate_->stop();
    running_ = false;
    QString text;
    if(process_) {
        text = QString::fromUtf8(process_->readAllStandardError().left(2000)).trimmed();
        process_->disconnect(this);
        process_->deleteLater();
        process_ = nullptr;
    }
    Q_EMIT finished(kind_, result, exitCode, text);
}

}  // namespace ExplorerPortalElevate
