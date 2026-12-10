// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "portalservice.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include "../pcmanfm/explorerportaloptin.h"
#include <QTextStream>

#include <limits>

#include <signal.h>
#include <sys/prctl.h>
#include <unistd.h>

using namespace PortalConvert;

namespace {

void logEvent(const char* event, const QString& reason = {})
{
    // Never a path, a title or a file name: only what happened.
    QTextStream(stderr) << "explorerqt-portal: " << event << (reason.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(reason)) << Qt::endl;
}

bool validDisplay(const QString& v)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_.:/-]{1,100}$"));
    return re.match(v).hasMatch();
}
bool validWayland(const QString& v)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_./-]{1,200}$"));
    return re.match(v).hasMatch();
}
bool validXauth(const QString& v)
{
    if(!v.startsWith(QLatin1Char('/')) || v.size() > 4096) {
        return false;
    }
    for(const QChar c : v) {
        if(c.unicode() < 0x20 || c.unicode() == 0x7f) {
            return false;
        }
    }
    return true;
}

}  // namespace

struct ChoicePair {
    QString id, value;
};
Q_DECLARE_METATYPE(ChoicePair)
Q_DECLARE_METATYPE(QList<ChoicePair>)
QDBusArgument& operator<<(QDBusArgument& a, const ChoicePair& c)
{
    a.beginStructure();
    a << c.id << c.value;
    a.endStructure();
    return a;
}
const QDBusArgument& operator>>(const QDBusArgument& a, ChoicePair& c)
{
    a.beginStructure();
    a >> c.id >> c.value;
    a.endStructure();
    return a;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// One call (OpenFile / SaveFile / SaveFiles) from the moment it arrives until its reply is sent.
class PortalRequest : public QObject {
    Q_OBJECT
public:
    PortalRequest(PortalService* svc, Kind kind, const QString& handle, const QString& appId, const QDBusMessage& msg)
        : QObject(svc), m_svc(svc), m_kind(kind), m_handle(handle), m_appId(appId), m_msg(msg), m_args(msg.arguments())
    {
        m_since.start();
    }

    void run(const QString& parentWindow, const QString& title, const QVariantMap& options, bool exported)
    {
        m_exported = exported;
        m_opts = parseOptions(m_kind, parentWindow, title, options);
        if(m_kind == Kind::SaveFiles) {
            return delegate(QStringLiteral("save-files"));  // a folder + names flow the dialog does not have (phase 1)
        }
        if(m_opts.hasChoices) {
            return delegate(QStringLiteral("choices"));
        }
        const QString program = dialogProgram();
        if(program.isEmpty()) {
            return delegate(QStringLiteral("dialog-missing"));
        }
        bool hasDisplay = false;
        const QProcessEnvironment env = m_svc->dialogEnvironment(&hasDisplay);
        if(!hasDisplay) {
            return delegate(QStringLiteral("no-display"));
        }
        m_cliFilters = toCliFilters(m_opts.filters);
        // The profile of the app the user turned the option on from (read at EVERY request, read only: "Usar o perfil atual" in Preferences takes
        // effect at once). Without a valid one the CLI reads the default profile, as before.
        const QString profile = m_svc->tuning().passProfile ? ExplorerPortalOptIn::recordedProfile(ExplorerPortalOptIn::Dirs::fromEnvironment()) : QString();
        // The dialog remembers its size, the pane and the columns per asking application (Windows: per client GUID): the app id, sanitized.
        const QString rememberKey = m_svc->tuning().passKey ? rememberKeyFor(m_appId) : QString();
        const QStringList args = buildArguments(m_opts, m_cliFilters, m_svc->tuning().passParent, profile, rememberKey);

        m_proc = new QProcess(this);
        m_proc->setProcessEnvironment(env);
        m_proc->setProgram(program);
        m_proc->setArguments(args);
        m_proc->setStandardInputFile(QProcess::nullDevice());
        m_proc->setChildProcessModifier([] {
            ::prctl(PR_SET_PDEATHSIG, SIGTERM);  // the dialog never outlives the backend
            ::setsid();
        });
        connect(m_proc, &QProcess::readyReadStandardOutput, this, [this] {
            if(m_stdoutDone) {
                return;
            }
            m_out += m_proc->readAllStandardOutput();
            if(m_out.size() > PortalLimits::kMaxOutputBytes) {
                abandonChild();
                delegate(QStringLiteral("output-too-big"));
            }
        });
        connect(m_proc, &QProcess::readyReadStandardError, this, [this] {
            if(m_err.size() < 4096) {
                m_err += m_proc->readAllStandardError();
            } else {
                m_proc->readAllStandardError();
            }
        });
        connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if(e == QProcess::FailedToStart && !m_replied && !m_delegated) {
                m_proc->deleteLater();
                m_proc = nullptr;
                delegate(QStringLiteral("dialog-start-failed"));
            }
        });
        connect(m_proc, &QProcess::finished, this, &PortalRequest::onFinished);
        m_maxTimer.setSingleShot(true);
        connect(&m_maxTimer, &QTimer::timeout, this, [this] {
            abandonChild();
            logEvent("cancel", QStringLiteral("dialog-timeout"));
            finish(1, {});
        });
        m_maxTimer.start(m_svc->tuning().maxDialogMs);
        m_proc->start();
    }

    void rejectOnly(const char* why)
    {
        logEvent("reject", QString::fromLatin1(why));
        finish(2, {});
    }

    void closeRequested()
    {
        if(m_replied) {
            return;
        }
        m_closing = true;
        if(m_svc->tuning().killOnClose) {
            abandonChild();
        }
        if(m_delegated) {
            QDBusMessage close = QDBusMessage::createMethodCall(QString::fromLatin1(PortalLimits::kGtkBackend), m_handle,
                                                                QStringLiteral("org.freedesktop.impl.portal.Request"), QStringLiteral("Close"));
            QDBusConnection::sessionBus().asyncCall(close, 3000);
        }
        logEvent("closed");
        finish(1, {});
    }

    bool hasChild() const { return m_proc && m_proc->state() != QProcess::NotRunning; }
    qint64 childPid() const { return m_proc ? m_proc->processId() : 0; }

private:
    QString dialogProgram() const
    {
        QString p = m_svc->tuning().dialogProgram;
        if(p.isEmpty()) {
            // <prefix>/libexec/explorerqt-portal  ->  <prefix>/bin/explorerqt (the launcher: private Qt, -style Fusion)
            p = QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../bin/explorerqt"));
        }
        const QFileInfo fi(p);
        return fi.isFile() && fi.isExecutable() ? fi.absoluteFilePath() : QString();
    }

    void abandonChild()
    {
        m_maxTimer.stop();
        m_stdoutDone = true;
        if(!m_proc) {
            return;
        }
        disconnect(m_proc, nullptr, this, nullptr);
        QProcess* p = m_proc;
        m_proc = nullptr;
        if(p->state() == QProcess::NotRunning) {
            p->deleteLater();
            return;
        }
        // SIGTERM now, SIGKILL after the grace period; the QProcess object outlives this request until the child is gone.
        p->setParent(nullptr);
        p->terminate();
        QTimer::singleShot(PortalLimits::kKillGraceMs, p, [p] {
            if(p->state() != QProcess::NotRunning) {
                p->kill();
            }
        });
        connect(p, &QProcess::finished, p, &QObject::deleteLater);
    }

    void onFinished(int code, QProcess::ExitStatus st)
    {
        if(m_replied || m_delegated || m_closing) {
            return;
        }
        m_maxTimer.stop();
        m_out += m_proc->readAllStandardOutput();
        if(st == QProcess::NormalExit && code == 1) {
            logEvent("cancel");
            return finish(1, {});
        }
        if(st == QProcess::NormalExit && code == 0) {
            const CliResult r = parseCliOutput(m_out, m_opts.multiple);
            if(!r.ok) {
                return delegate(QStringLiteral("bad-output:") + r.error);
            }
            if(!r.accepted) {
                return finish(1, {});
            }
            QStringList uris;
            for(const QString& f : r.files) {
                const QString u = fileUri(f);
                if(u.isEmpty()) {
                    return delegate(QStringLiteral("bad-output:unsafe-path"));
                }
                uris << u;
            }
            QVariantMap results;
            results.insert(QStringLiteral("uris"), uris);
            Filter chosen;
            if(!r.filter.isEmpty() && matchFilter(m_cliFilters, r.filter, &chosen)) {
                results.insert(QStringLiteral("current_filter"), QVariant::fromValue(chosen));
            }
            results.insert(QStringLiteral("choices"), QVariant::fromValue(QList<ChoicePair>()));
            logEvent("accepted");
            return finish(0, results);
        }
        delegate(st == QProcess::CrashExit ? QStringLiteral("dialog-crashed") : QStringLiteral("dialog-exit-%1").arg(code));
    }

    // Safe failure mode: hand the SAME call to the reference backend; if that fails too, cancel. Never silence.
    void delegate(const QString& reason)
    {
        if(m_replied || m_delegated) {
            return;
        }
        if(m_closing || !m_svc->tuning().delegate) {
            logEvent("cancel", reason + QStringLiteral(",no-delegation"));
            return finish(1, {});
        }
        m_delegated = true;
        logEvent("delegating", reason);
        QDBusMessage call = QDBusMessage::createMethodCall(QString::fromLatin1(PortalLimits::kGtkBackend), QStringLiteral("/org/freedesktop/portal/desktop"),
                                                            QStringLiteral("org.freedesktop.impl.portal.FileChooser"), m_msg.member());
        call.setArguments(m_args);
        QDBusPendingCall pc = QDBusConnection::sessionBus().asyncCall(call, std::numeric_limits<int>::max());
        auto* w = new QDBusPendingCallWatcher(pc, this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* watcher) {
            watcher->deleteLater();
            if(m_replied) {
                return;
            }
            QDBusPendingReply<uint, QVariantMap> reply = *watcher;
            if(reply.isError()) {
                logEvent("cancel", QStringLiteral("delegation-failed:") + reply.error().name());
                return finish(1, {});
            }
            finish(reply.argumentAt<0>(), reply.argumentAt<1>());
        });
    }

    void finish(uint response, const QVariantMap& results)
    {
        if(m_replied || m_finishing) {
            return;
        }
        m_finishing = true;
        if(m_proc && !m_delegated && m_svc->tuning().killOnClose) {  // (killOnClose is only ever false in a mutation run of the tests)
            abandonChild();
        }
        const qint64 elapsed = m_since.elapsed();
        const qint64 wait = qMax<qint64>(0, m_svc->tuning().minReplyMs - elapsed);
        QTimer::singleShot(int(wait), this, [this, response, results] { send(response, results); });
    }

    void send(uint response, const QVariantMap& results)
    {
        if(m_replied) {
            return;
        }
        m_replied = true;
        QDBusConnection bus = QDBusConnection::sessionBus();
        if(m_exported) {
            bus.unregisterObject(m_handle);
        }
        bus.send(m_msg.createReply(QVariantList{QVariant::fromValue(response), QVariant::fromValue(results)}));
        m_svc->requestDone(this);
        deleteLater();
    }

    PortalService* m_svc;
    Kind m_kind;
    QString m_handle;
    QString m_appId;
    QDBusMessage m_msg;
    QVariantList m_args;
    QElapsedTimer m_since;
    Options m_opts;
    QList<CliFilter> m_cliFilters;
    QProcess* m_proc = nullptr;
    QTimer m_maxTimer;
    QByteArray m_out, m_err;
    bool m_exported = false;
    bool m_replied = false, m_finishing = false, m_delegated = false, m_closing = false, m_stdoutDone = false;
};

// ---------------------------------------------------------------------------------------------------------------------------------------
FileChooserAdaptor::FileChooserAdaptor(PortalService* service) : QDBusAbstractAdaptor(service), m_service(service) {}

void FileChooserAdaptor::OpenFile(const QDBusObjectPath& handle, const QString& appId, const QString& parentWindow, const QString& title,
                                  const QVariantMap& options, const QDBusMessage& message)
{
    message.setDelayedReply(true);
    m_service->call(Kind::Open, handle, appId, parentWindow, title, options, message);
}

void FileChooserAdaptor::SaveFile(const QDBusObjectPath& handle, const QString& appId, const QString& parentWindow, const QString& title,
                                  const QVariantMap& options, const QDBusMessage& message)
{
    message.setDelayedReply(true);
    m_service->call(Kind::Save, handle, appId, parentWindow, title, options, message);
}

void FileChooserAdaptor::SaveFiles(const QDBusObjectPath& handle, const QString& appId, const QString& parentWindow, const QString& title,
                                   const QVariantMap& options, const QDBusMessage& message)
{
    message.setDelayedReply(true);
    m_service->call(Kind::SaveFiles, handle, appId, parentWindow, title, options, message);
}

RequestAdaptor::RequestAdaptor(QObject* object, PortalService* service, const QString& handle)
    : QDBusAbstractAdaptor(object), m_service(service), m_handle(handle)
{
}

void RequestAdaptor::Close()
{
    m_service->close(m_handle);
}

// ---------------------------------------------------------------------------------------------------------------------------------------
PortalService::Tuning PortalService::tuningFromEnvironment()
{
    Tuning t;
#ifdef EXPLORER_TEST_HOOKS
    // ONLY in test builds. Mutations switch a protection off so the tests can be seen failing without it.
    const auto num = [](const char* name, int def) {
        bool ok = false;
        const int v = qEnvironmentVariable(name).toInt(&ok);
        return ok ? v : def;
    };
    t.maxDialogMs = num("EXPLORERQT_PORTAL_MAX_DIALOG_MS", t.maxDialogMs);
    t.idleExitMs = num("EXPLORERQT_PORTAL_IDLE_MS", t.idleExitMs);
    t.maxConcurrent = num("EXPLORERQT_PORTAL_MAX_CONCURRENT", t.maxConcurrent);
    t.dialogProgram = qEnvironmentVariable("EXPLORERQT_PORTAL_DIALOG");
    t.systemctl = qEnvironmentVariable("EXPLORERQT_PORTAL_SYSTEMCTL");
    if(const QString pass = qEnvironmentVariable("EXPLORERQT_PORTAL_PASS_PARENT"); pass == QLatin1String("0") || pass == QLatin1String("1")) {
        t.passParent = pass == QLatin1String("1");
    }
    const QStringList mutate = qEnvironmentVariable("EXPLORERQT_PORTAL_MUTATE").split(QLatin1Char(','), Qt::SkipEmptyParts);
    if(mutate.contains(QLatin1String("nodelay"))) {
        t.minReplyMs = 0;
    }
    if(mutate.contains(QLatin1String("nodelegate"))) {
        t.delegate = false;
    }
    if(mutate.contains(QLatin1String("nolimit"))) {
        t.maxConcurrent = 1 << 20;
    }
    if(mutate.contains(QLatin1String("noprofile"))) {
        t.passProfile = false;
    }
    if(mutate.contains(QLatin1String("nokey"))) {
        t.passKey = false;
    }
    if(mutate.contains(QLatin1String("noclosekill"))) {
        t.killOnClose = false;
    }
#endif
    return t;
}

PortalService::PortalService(QObject* parent) : QObject(parent), m_tuning(tuningFromEnvironment())
{
    registerDBusTypes();
    qDBusRegisterMetaType<ChoicePair>();
    qDBusRegisterMetaType<QList<ChoicePair>>();
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, [this] {
        if(!m_requests.isEmpty()) {
            return scheduleIdle();
        }
        // give the name up first, so a call that arrives later activates a fresh instance instead of reaching a process that is leaving
        QDBusConnection::sessionBus().unregisterService(QString::fromLatin1("org.freedesktop.impl.portal.desktop.explorerqt"));
        QTimer::singleShot(300, this, [this] {
            if(m_requests.isEmpty()) {
                logEvent("idle-exit");
                QCoreApplication::quit();
            } else {
                QDBusConnection::sessionBus().registerService(QString::fromLatin1("org.freedesktop.impl.portal.desktop.explorerqt"));
                scheduleIdle();
            }
        });
    });
}

PortalService::~PortalService() = default;

bool PortalService::start()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if(!bus.isConnected()) {
        logEvent("error", QStringLiteral("no session bus"));
        return false;
    }
    new FileChooserAdaptor(this);
    if(!bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), this, QDBusConnection::ExportAdaptors)) {
        logEvent("error", QStringLiteral("cannot export /org/freedesktop/portal/desktop"));
        return false;
    }
    if(!bus.interface()->registerService(QString::fromLatin1("org.freedesktop.impl.portal.desktop.explorerqt"), QDBusConnectionInterface::DontQueueService)) {
        logEvent("error", QStringLiteral("bus name taken"));
        return false;
    }
    // the bus connection closed (session ended, bus restarted): leave, a new bus activates a new backend
    bus.connect(QString(), QStringLiteral("/org/freedesktop/DBus/Local"), QStringLiteral("org.freedesktop.DBus.Local"), QStringLiteral("Disconnected"),
                this, SLOT(onBusGone()));
    m_registered = true;
    scheduleIdle();
    return true;
}

void PortalService::onBusGone()
{
    logEvent("bus-gone");
    QCoreApplication::quit();
}

void PortalService::scheduleIdle()
{
    if(m_tuning.idleExitMs > 0) {
        m_idle.start(m_tuning.idleExitMs);
    }
}

void PortalService::call(Kind kind, const QDBusObjectPath& handle, const QString& appId, const QString& parentWindow, const QString& title,
                         const QVariantMap& options, const QDBusMessage& message)
{
    m_idle.stop();
    const QString h = handle.path();
    auto* req = new PortalRequest(this, kind, h, appId, message);
    if(m_requests.size() >= m_tuning.maxConcurrent) {
        req->rejectOnly("too-many-dialogs");
        return;
    }
    if(h == QLatin1String("/") || m_requests.contains(h)) {
        req->rejectOnly("duplicate-handle");
        return;
    }
    auto* obj = new QObject(req);
    new RequestAdaptor(obj, this, h);
    if(!QDBusConnection::sessionBus().registerObject(h, obj, QDBusConnection::ExportAdaptors)) {
        req->rejectOnly("handle-in-use");
        return;
    }
    m_requests.insert(h, req);
    req->run(parentWindow, title, options, true);
}

void PortalService::close(const QString& handle)
{
    PortalRequest* r = m_requests.value(handle);
    if(r) {
        r->closeRequested();
    }
}

void PortalService::requestDone(PortalRequest* r)
{
    for(auto it = m_requests.begin(); it != m_requests.end();) {
        if(it.value() == r) {
            it = m_requests.erase(it);
        } else {
            ++it;
        }
    }
    if(m_requests.isEmpty()) {
        scheduleIdle();
    }
}

QProcessEnvironment PortalService::dialogEnvironment(bool* hasDisplay)
{
    if(m_cachedAt.isValid() && m_cachedAt.elapsed() < 10000) {
        *hasDisplay = m_cachedHasDisplay;
        return m_cachedEnv;
    }
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // The child must not route its own pickers back to the portal (that would be us), nor inherit the theme of the app that asked.
    for(const char* name : {"QT_QPA_PLATFORMTHEME", "GTK_USE_PORTAL", "QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH"}) {
        env.remove(QString::fromLatin1(name));
    }
    QString display = env.value(QStringLiteral("DISPLAY")), wayland = env.value(QStringLiteral("WAYLAND_DISPLAY")), xauth = env.value(QStringLiteral("XAUTHORITY"));
    if(!validDisplay(display)) {
        display.clear();
    }
    if(!validWayland(wayland)) {
        wayland.clear();
    }
    if(!validXauth(xauth)) {
        xauth.clear();
    }
    const auto take = [&](const QString& key, const QString& value) {
        if(key == QLatin1String("DISPLAY") && display.isEmpty() && validDisplay(value)) {
            display = value;
        } else if(key == QLatin1String("WAYLAND_DISPLAY") && wayland.isEmpty() && validWayland(value)) {
            wayland = value;
        } else if(key == QLatin1String("XAUTHORITY") && xauth.isEmpty() && validXauth(value)) {
            xauth = value;
        }
    };
    // (1) the user's systemd manager: the bus daemon that started us has none of these (measured in the spike)
    if(display.isEmpty() && wayland.isEmpty()) {
        const QString systemctl = m_tuning.systemctl.isEmpty() ? QStringLiteral("/usr/bin/systemctl") : m_tuning.systemctl;
        if(QFileInfo(systemctl).isExecutable()) {
            QProcess p;
            p.setProgram(systemctl);
            p.setArguments({QStringLiteral("--user"), QStringLiteral("show-environment")});
            p.setStandardInputFile(QProcess::nullDevice());
            p.setStandardErrorFile(QProcess::nullDevice());
            p.start();
            if(p.waitForFinished(1500) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) {
                const QList<QByteArray> lines = p.readAllStandardOutput().left(1 << 20).split('\n');
                for(const QByteArray& line : lines) {
                    const int eq = line.indexOf('=');
                    if(eq > 0) {
                        take(QString::fromUtf8(line.left(eq)), QString::fromUtf8(line.mid(eq + 1)));
                    }
                }
            } else if(p.state() != QProcess::NotRunning) {
                p.kill();
                p.waitForFinished(500);
            }
        }
    }
    // (2) the environment of the running reference backend (same user, read only)
    if(display.isEmpty() && wayland.isEmpty()) {
        const QDBusReply<uint> pid = QDBusConnection::sessionBus().interface()->servicePid(QString::fromLatin1(PortalLimits::kGtkBackend));
        if(pid.isValid() && pid.value() > 1) {
            const QString proc = QStringLiteral("/proc/%1").arg(pid.value());
            if(QFileInfo(proc).ownerId() == ::getuid()) {
                QFile f(proc + QStringLiteral("/environ"));
                if(f.open(QIODevice::ReadOnly)) {
                    const QList<QByteArray> vars = f.read(1 << 20).split('\0');
                    for(const QByteArray& v : vars) {
                        const int eq = v.indexOf('=');
                        if(eq > 0) {
                            take(QString::fromUtf8(v.left(eq)), QString::fromUtf8(v.mid(eq + 1)));
                        }
                    }
                }
            }
        }
    }
    for(const char* k : {"DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY"}) {
        env.remove(QString::fromLatin1(k));
    }
    if(!display.isEmpty()) {
        env.insert(QStringLiteral("DISPLAY"), display);
    }
    if(!wayland.isEmpty()) {
        env.insert(QStringLiteral("WAYLAND_DISPLAY"), wayland);
    }
    if(!xauth.isEmpty()) {
        env.insert(QStringLiteral("XAUTHORITY"), xauth);
    }
    m_cachedEnv = env;
    m_cachedHasDisplay = !display.isEmpty() || !wayland.isEmpty();
    if(m_cachedHasDisplay) {  // a failure is looked up again on the next call (the display may appear later)
        m_cachedAt.start();
    } else {
        m_cachedAt.invalidate();
    }
    *hasDisplay = m_cachedHasDisplay;
    return env;
}

#include "portalservice.moc"
