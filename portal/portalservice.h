// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The D-Bus side of explorerqt-portal: org.freedesktop.impl.portal.FileChooser + org.freedesktop.impl.portal.Request.
// Design, limits and failure modes: docs/fidelity/file-dialog-portal.md.
#include "portalconvert.h"

#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>

class PortalService;
class PortalRequest;

// Constants of the contract (each one has a test; the test hooks of a build with EXPLORER_TEST_HOOKS may lower the long ones).
namespace PortalLimits {
constexpr int kMinReplyMs = 150;              // Qt 6.8 subscribes to Response only after it got the handle: answer later than that, ALWAYS
constexpr int kMaxConcurrent = 4;             // dialogs (or delegated calls) alive at once
constexpr int kMaxDialogMs = 30 * 60 * 1000;  // a dialog nobody closes for half an hour is cancelled
constexpr int kKillGraceMs = 1500;            // SIGTERM -> SIGKILL
constexpr qint64 kMaxOutputBytes = 4 << 20;
constexpr int kIdleExitMs = 2 * 60 * 1000;    // the bus restarts us on the next call
// An `x11:<hex>` parent goes to the dialog as `--parent-xid N`: it stays over the caller's window and is listed on the taskbar under the caller's
// button (explorerfdcli.cpp adoptCaller; docs/fidelity/file-dialog-taskbar.md). `wayland:` handles are not passed.
constexpr bool kPassParentWindow = true;
constexpr const char* kGtkBackend = "org.freedesktop.impl.portal.desktop.gtk";
}  // namespace PortalLimits

// Exported at /org/freedesktop/portal/desktop
class FileChooserAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
    Q_CLASSINFO("D-Bus Introspection",
                "  <interface name=\"org.freedesktop.impl.portal.FileChooser\">\n"
                "    <method name=\"OpenFile\">\n"
                "      <arg type=\"o\" name=\"handle\" direction=\"in\"/><arg type=\"s\" name=\"app_id\" direction=\"in\"/>\n"
                "      <arg type=\"s\" name=\"parent_window\" direction=\"in\"/><arg type=\"s\" name=\"title\" direction=\"in\"/>\n"
                "      <arg type=\"a{sv}\" name=\"options\" direction=\"in\"/>\n"
                "      <arg type=\"u\" name=\"response\" direction=\"out\"/><arg type=\"a{sv}\" name=\"results\" direction=\"out\"/>\n"
                "    </method>\n"
                "    <method name=\"SaveFile\">\n"
                "      <arg type=\"o\" name=\"handle\" direction=\"in\"/><arg type=\"s\" name=\"app_id\" direction=\"in\"/>\n"
                "      <arg type=\"s\" name=\"parent_window\" direction=\"in\"/><arg type=\"s\" name=\"title\" direction=\"in\"/>\n"
                "      <arg type=\"a{sv}\" name=\"options\" direction=\"in\"/>\n"
                "      <arg type=\"u\" name=\"response\" direction=\"out\"/><arg type=\"a{sv}\" name=\"results\" direction=\"out\"/>\n"
                "    </method>\n"
                "    <method name=\"SaveFiles\">\n"
                "      <arg type=\"o\" name=\"handle\" direction=\"in\"/><arg type=\"s\" name=\"app_id\" direction=\"in\"/>\n"
                "      <arg type=\"s\" name=\"parent_window\" direction=\"in\"/><arg type=\"s\" name=\"title\" direction=\"in\"/>\n"
                "      <arg type=\"a{sv}\" name=\"options\" direction=\"in\"/>\n"
                "      <arg type=\"u\" name=\"response\" direction=\"out\"/><arg type=\"a{sv}\" name=\"results\" direction=\"out\"/>\n"
                "    </method>\n"
                "  </interface>\n")
public:
    explicit FileChooserAdaptor(PortalService* service);

public Q_SLOTS:
    // Asynchronous: the reply is sent later with the message saved here (setDelayedReply).
    void OpenFile(const QDBusObjectPath& handle, const QString& appId, const QString& parentWindow, const QString& title,
                  const QVariantMap& options, const QDBusMessage& message);
    void SaveFile(const QDBusObjectPath& handle, const QString& appId, const QString& parentWindow, const QString& title,
                  const QVariantMap& options, const QDBusMessage& message);
    void SaveFiles(const QDBusObjectPath& handle, const QString& appId, const QString& parentWindow, const QString& title,
                   const QVariantMap& options, const QDBusMessage& message);

private:
    PortalService* m_service;
};

// Exported at the request `handle` while a call is pending
class RequestAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    RequestAdaptor(QObject* object, PortalService* service, const QString& handle);

public Q_SLOTS:
    void Close();

private:
    PortalService* m_service;
    QString m_handle;
};

class PortalService : public QObject {
    Q_OBJECT
public:
    explicit PortalService(QObject* parent = nullptr);
    ~PortalService() override;
    // false (with a message on stderr) when the bus name is taken or the objects cannot be exported
    bool start();

    void call(PortalConvert::Kind kind, const QDBusObjectPath& handle, const QString& appId, const QString& parentWindow, const QString& title,
              const QVariantMap& options, const QDBusMessage& message);
    void close(const QString& handle);
    int activeCount() const { return m_requests.size(); }

    // test hooks (EXPLORER_TEST_HOOKS builds read them from the environment; a release build has constant defaults)
    struct Tuning {
        int minReplyMs = PortalLimits::kMinReplyMs;
        int maxConcurrent = PortalLimits::kMaxConcurrent;
        int maxDialogMs = PortalLimits::kMaxDialogMs;
        int idleExitMs = PortalLimits::kIdleExitMs;
        bool delegate = true;
        bool killOnClose = true;
        bool passProfile = true;   // test builds only switch it off (mutation `noprofile`)
        bool passKey = true;       // test builds only switch it off (mutation `nokey`)
        bool passParent = PortalLimits::kPassParentWindow;
        QString dialogProgram;     // empty: <dir of this program>/../bin/explorerqt
        QString systemctl;         // empty: /usr/bin/systemctl
    };
    static Tuning tuningFromEnvironment();
    const Tuning& tuning() const { return m_tuning; }
    // the environment the dialog gets (display variables resolved: own environment, systemctl --user, the gtk backend's); `ok` false = none found
    QProcessEnvironment dialogEnvironment(bool* hasDisplay);

public Q_SLOTS:
    void onBusGone();   // the session bus went away: nothing left to serve (and nobody would reap us)

private:
    friend class PortalRequest;
    void requestDone(PortalRequest* r);
    void scheduleIdle();

    QHash<QString, PortalRequest*> m_requests;
    Tuning m_tuning;
    QTimer m_idle;
    bool m_registered = false;
    QObject m_root;
    QProcessEnvironment m_cachedEnv;
    QElapsedTimer m_cachedAt;
    bool m_cachedHasDisplay = false;
};
