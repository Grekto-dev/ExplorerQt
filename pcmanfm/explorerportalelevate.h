// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Installing / removing the two INERT system files of the FileChooser portal backend through polkit (pkexec) from the Preferences page
// (docs/fidelity/file-dialog-portal.md §10.1). QtCore only. The security design, in short (the doc has the reasons):
//  * the elevated program is ONLY a system binary by absolute path (/usr/bin/sh with a constant script, /usr/bin/rm) with fixed destinations.
//    Never a file the user can write (the rootless copy and the script live in ~/.local/opt: swapping one before the password would be root);
//  * the content comes from two files rendered by the app in a private 0700 temporary directory, but root does NOT trust them: it copies each
//    one ONCE into its own private directory and checks the COPY (marker, only the expected lines, a plain Exec= path) before writing /usr/share
//    (the user's process could swap the file, or turn it into a link to /etc/shadow, while the password window is open);
//  * one password for the whole installation (one pkexec, a constant `sh -c`); removal is a plain `rm -f` of the two fixed paths;
//  * no polkit action of ours, nothing read from the environment: only tests can change the elevator (EXPLORER_TEST_HOOKS builds).
#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>

class QProcess;
class QTemporaryDir;
class QTimer;

namespace ExplorerPortalElevate {

constexpr const char* kPkexec = "/usr/bin/pkexec";
constexpr const char* kSh = "/usr/bin/sh";
constexpr const char* kRm = "/usr/bin/rm";
constexpr const char* kPortalDest = "/usr/share/xdg-desktop-portal/portals/explorerqt.portal";
constexpr const char* kServiceDest = "/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service";
constexpr const char* kMarker = "Installed by ExplorerQt";
// Constant text of `sh -c` (no interpolation: the only variable parts are $1 and $2 (two file names) and $3 (the validated prefix), always inside double quotes).
extern const char kInstallScript[];
// Exit status of that script when the copied content is not what the app rendered (nothing was written).
constexpr int kContentRefused = 3;

// The same rule as scripts/portal-system-files.sh: absolute, only [A-Za-z0-9_./-], no "..", no blanks (the bus splits Exec at blanks, there
// is no shell). A trailing "/" is dropped. Newline, quotes, bidi controls: refused.
bool prefixIsValid(const QString& prefix);

struct Rendered {
    bool ok = false;
    QString problem;       // stable code: "prefix-invalid", "template-missing", "template-unreadable", "unexpanded-variable", "content-refused"
    QByteArray portal;     // content of explorerqt.portal (the template, byte for byte)
    QByteArray service;    // content of the .service (the template with @PREFIX@ replaced)
    QString prefix;        // the validated prefix
};
// Renders from <templatesDir>/{explorerqt.portal, org.freedesktop.impl.portal.desktop.explorerqt.service.in} and checks the result.
Rendered render(const QString& templatesDir, const QString& prefix);
// The check both the app (before asking) and root (on its own copy) make; `why` gets a stable code.
bool contentIsAcceptable(const QByteArray& portal, const QByteArray& service, const QString& prefix, QString* why = nullptr);

// What `pkexec` is given after its own options (the program and its arguments).
QStringList installProgramArguments(const QString& portalFile, const QString& serviceFile, const QString& prefix);
QStringList removeProgramArguments();

enum class Kind { Install, Remove };
enum class Result {
    Success,       // exit 0
    NotAuthorized, // 126: the window was dismissed / the user is not authorised
    NoAgent,       // 127: no authentication agent (or pkexec could not run the program)
    NotStarted,    // pkexec itself could not be started
    ContentRefused,// the root side refused the copied content (kContentRefused)
    Failed,        // any other exit status or a crash
    Interrupted,   // the user cancelled while waiting
    TimedOut,      // nobody answered in time (kMaxWaitMs)
};

// One elevated action at a time, asynchronous (QProcess): the UI never blocks. Destroying it while it runs stops pkexec (SIGTERM, then SIGKILL)
// without emitting anything; the temporary directory goes with it.
class Job : public QObject {
    Q_OBJECT
public:
    static constexpr int kMaxWaitMs = 10 * 60 * 1000;
    explicit Job(QObject* parent = nullptr);
    ~Job() override;
    bool running() const { return running_; }
    // `elevator`: always kPkexec in a normal build. Returns false (nothing started; `*error` = stable code) when a precondition fails.
    bool startInstall(const QString& elevator, const Rendered& content, QString* error = nullptr);
    bool startRemove(const QString& elevator, QString* error = nullptr);
    void cancel();   // asks pkexec to stop (SIGTERM); finished(Interrupted) follows
    QString workDirectory() const;   // the private directory of a running install (tests)

Q_SIGNALS:
    void finished(ExplorerPortalElevate::Kind kind, ExplorerPortalElevate::Result result, int exitCode, const QString& errorText);

private:
    bool begin(const QString& elevator, const QStringList& program, Kind kind, QString* error);
    void onFinished(int exitCode, int exitStatus);
    void onError(int error);
    void finish(Result result, int exitCode);
    void stopProcess();

    QProcess* process_ = nullptr;
    QTimer* limit_ = nullptr;
    std::unique_ptr<QTemporaryDir> work_;
    Kind kind_ = Kind::Install;
    bool running_ = false;
    bool cancelling_ = false;
    bool timedOut_ = false;
    bool notStarted_ = false;
};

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
