// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Folders whose file monitor is blind (docs/fidelity/live-updates.md): inotify refused by the system (the per-user limit of instances) or a file
// system whose changes are made by someone else (FUSE: sshfs and friends, NFS, SMB/CIFS, 9p...: the server's changes never raise an inotify event
// on the mount). libfm-qt already updates every other folder by itself, the instant the kernel says so: for those this class NEVER wakes up.
// For the blind ones, and only for the folder of the visible tab of an active window, it looks at the modification time of the directory (one
// statx on a worker thread: a dead mount hangs the worker, never the interface) every few seconds, slower and slower while nothing changes, and
// asks libfm to reload the folder when it moved. No option: it costs nothing where it is not needed.
#pragma once
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <functional>
#include <memory>

namespace Fm { class Folder; }

namespace PCManFM {

class TabPage;

class ExplorerLiveWatch : public QObject {
    Q_OBJECT
public:
    // What one look at a folder from a worker thread learns.
    struct Probe {
        bool ok = false;          // the directory answered
        bool remote = false;      // the file system is one whose changes inotify cannot see (FUSE, NFS, SMB/CIFS, 9p, ...)
        bool watched = true;      // one of this process's inotify instances holds a watch on the directory (false: the system refused it, e.g. max_user_watches)
        qint64 mtimeNs = -1;      // modification time of the directory, nanoseconds
    };
    static constexpr int kFirstMs = 8000, kMaxMs = 32000, kMinGapMs = 2000;

    explicit ExplorerLiveWatch(QObject* parent = nullptr);
    ~ExplorerLiveWatch() override;
    // The visible tab (null: none). Called on every change of tab, folder or content; cheap when nothing changes.
    void setPage(TabPage* page);
    // The window is shown, not minimised and the active one (or not): nothing is watched otherwise.
    void setActive(bool active);
    // The user came back to the window: look now (at most once per kMinGapMs).
    void kick();
    // The folder is being polled (not just "might be"): blind and the window active (tests, status).
    bool polling() const { return state_ == State::Blind && active_ && timer_.isActive(); }
    bool blind() const { return state_ == State::Blind; }
    int intervalMs() const { return intervalMs_; }
    quint64 looksTaken() const { return looks_; }   // statx workers started since creation (tests: the proof that a local folder costs none)

    // Tests: shorter intervals and a stand-in for the statx/statfs of the worker.
    static void setIntervalsForTests(int firstMs, int maxMs, int minGapMs);
    static void setProbeHookForTests(std::function<Probe(const QString&)> hook);

private:
    enum class State { None, Probing, Local, Blind };
    void classify();
    void arm();
    void look();
    void answered(quint64 generation, const QString& dir, const Probe& probe);

    QPointer<TabPage> page_;
    std::shared_ptr<Fm::Folder> folder_;
    QString dir_;
    State state_ = State::None;
    bool active_ = false;
    bool inFlight_ = false;
    bool rechecked_ = false;
    bool catchUp_ = false;
    quint64 generation_ = 0;
    quint64 looks_ = 0;
    qint64 lastMtimeNs_ = -1;
    qint64 lastLookMs_ = 0;
    int intervalMs_ = kFirstMs;
    QTimer timer_;
};

}  // namespace PCManFM
