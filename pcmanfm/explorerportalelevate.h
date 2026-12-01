// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Installing / removing the two INERT system files of the FileChooser portal backend through polkit (pkexec) from the Preferences page
// (docs/fidelity/file-dialog-portal.md §10.1). QtCore only. The security design, in short (the doc has the reasons):
//  * the elevated program is ONLY /usr/bin/sh with a CONSTANT script, by absolute path (never a file the user can write: the rootless copy lives in
//    ~/.local/opt, swapping one before the password would be root);
//  * root reads NOTHING the user controls: the content of the two files depends only on the install prefix, so the constant script GENERATES
//    both from templates embedded in it (byte for byte the ones of packaging/portal/, a test compares them) and the only datum from the user is
//    the prefix, validated again by the shell. Before writing/removing, root re-checks the two fixed destinations itself (not a link, a regular
//    file, our marker, not a file of the .deb);
//  * one password for the whole installation (one pkexec); removal is a second constant script;
//  * the polkit window shows the first and last characters of the command line: the script starts with a readable comment line so the first
//    ones say what is being done. The window shows the command; it does not authenticate who asked for it;
//  * the user interface NEVER blocks after pkexec started: a running job that is dropped (page closed) is released to a self-destroying object;
//  * no polkit action of ours, nothing read from the environment: only tests can change the elevator (EXPLORER_TEST_HOOKS builds).
#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>

#include <cstddef>

class QProcess;
class QTimer;

namespace ExplorerPortalElevate {

constexpr const char* kPkexec = "/usr/bin/pkexec";
constexpr const char* kSh = "/usr/bin/sh";
constexpr const char* kPortalDest = "/usr/share/xdg-desktop-portal/portals/explorerqt.portal";
constexpr const char* kServiceDest = "/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service";
constexpr const char* kMarker = "Installed by ExplorerQt";
constexpr const char* kDpkgList = "/var/lib/dpkg/info/explorerqt.list";
// Constant texts of `sh -c` (no interpolation). Install: the only variable datum is $1 (the validated prefix), always inside double quotes.
extern const char kInstallScript[];
extern const char kRemoveScript[];
// Exit statuses of both scripts: 0 done, 2 wrong arguments or a prefix the shell refuses, 3 REFUSED as root (a destination is not ours: somebody
// else's file, a link, a file of the .deb; nothing was written or removed), 5 a system tool failed.
constexpr int kRefused = 3;

// The same rule as the root script and as scripts/portal-system-files.sh (they must agree): absolute, only [A-Za-z0-9_./-], no "..", no "//", no
// "/./", at most 200 bytes, never below /tmp, /var/tmp, /run, /dev, /proc, /sys (anybody could plant the backend there). A trailing "/" is
// dropped. Newline, CR, NUL, quotes, bidi controls, blanks: refused.
bool prefixIsValid(const QString& prefix);
constexpr int kMaxPrefix = 200;

// The content root writes for `prefix` (byte for byte packaging/portal/explorerqt.portal and ...service.in with @PREFIX@ replaced). The app uses
// them only to tell whether the files at the destinations are already right.
QByteArray expectedPortal();
QByteArray expectedService(const QString& prefix);

// What `pkexec` is given after its own options (the program and its arguments).
QStringList installProgramArguments(const QString& prefix);
QStringList removeProgramArguments();

enum class Kind { Install, Remove };
enum class Result {
    Success,        // exit 0
    NotAuthorized,  // 126: the window was dismissed / the user is not authorised
    NoAgent,        // 127: no authentication agent (or pkexec could not run the program)
    NotStarted,     // pkexec itself could not be started
    Refused,        // root refused (kRefused): nothing was written / removed
    Failed,         // any other exit status or a crash
    Interrupted,    // the user cancelled while waiting and the request stopped
    TimedOut,       // nobody answered in time (kMaxWaitMs) and the request stopped
    StillRunning,   // the request could not be stopped (it is already root's): the job was let go, it ends by itself
};

// One elevated action at a time, asynchronous (QProcess): the UI never waits for it. Dropping it while it runs (the page closes) asks pkexec to
// stop with SIGTERM when that is possible and lets the process go: a self-destroying object keeps the QProcess until the child ends (nothing
// blocks, nothing is emitted to the dead page). The elevated program may well keep running after that: once the password was typed the
// request belongs to root and this process cannot signal it any more.
class Job : public QObject {
    Q_OBJECT
public:
    static constexpr int kMaxWaitMs = 10 * 60 * 1000;
    explicit Job(QObject* parent = nullptr);
    ~Job() override;
    bool running() const { return running_; }
    // `elevator`: always kPkexec in a normal build. Returns false (nothing started; `*error` = stable code) when a precondition fails.
    bool startInstall(const QString& elevator, const QString& prefix, QString* error = nullptr);
    bool startRemove(const QString& elevator, QString* error = nullptr);
    // Asks pkexec to stop (SIGTERM, then SIGKILL after 1.5 s). Returns true when the signal was delivered: finished(Interrupted) follows. Returns
    // false when there was nothing to stop or the signal could not be sent (EPERM: the request is already root's): the job is let go and
    // finished(StillRunning) follows at once.
    bool cancel();

Q_SIGNALS:
    void finished(ExplorerPortalElevate::Kind kind, ExplorerPortalElevate::Result result, int exitCode, const QString& errorText);

private:
    bool begin(const QString& elevator, const QStringList& program, Kind kind, QString* error);
    void onFinished(int exitCode, int exitStatus);
    void onError(int error);
    void stopRequest();        // the timeout and the user's cancel: TERM now, KILL later, let go at last
    void escalate();
    void letGo(Result result); // hands the QProcess over to a self-destroying object and reports `result`
    void finish(Result result, int exitCode);

    QProcess* process_ = nullptr;
    QTimer* limit_ = nullptr;
    QTimer* escalate_ = nullptr;
    Kind kind_ = Kind::Install;
    bool running_ = false;
    bool cancelling_ = false;
    bool timedOut_ = false;
    bool notStarted_ = false;
    int step_ = 0;
};

// Processes of dropped / abandoned jobs that did not end yet (tests wait for 0).
int releasedJobsPending();

#ifdef EXPLORER_TEST_HOOKS
// Tests only: the function that sends signals (to simulate EPERM, which a process of the user gets for a root process) and the time limit.
using SignalFunction = int (*)(long pid, int signal);
void setSignalFunctionForTesting(SignalFunction function);   // nullptr = ::kill
void setMaxWaitForTesting(int milliseconds);                 // <= 0 = kMaxWaitMs
void setEscalationForTesting(int milliseconds);              // <= 0 = 1500 ms between TERM, KILL and letting go
#endif

// State of one of the two destination files (read as the current user: /usr/share is world readable).
struct FileState {
    enum Kind { Absent, Ours, Foreign, Symlink, Package } kind = Absent;
    QString path;
    QByteArray content;   // when Ours
};
// `dpkgInfoDir`: /var/lib/dpkg/info. A file listed by the explorerqt package is Package (removing it is the package manager's job).
FileState inspect(const QString& path, const QString& dpkgInfoDir);

}  // namespace ExplorerPortalElevate

Q_DECLARE_METATYPE(ExplorerPortalElevate::Kind)
Q_DECLARE_METATYPE(ExplorerPortalElevate::Result)
