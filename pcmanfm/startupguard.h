// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QWaitCondition>
#include <functional>
#include <memory>
#include <vector>

namespace PCManFM {
namespace StartupGuard {

// Asks, in parallel and off the GUI thread, which of the NATIVE paths answer a stat() within `budgetMs` (all of them share the one budget)
// and returns the ones that did not. A path on a dead network mount parks its thread in the kernel for as long as the server is away; that
// thread is left behind (it only owns a shared state, nothing of the caller) and the caller carries on. The wait is a condition variable, not
// a poll. Used for the paths a window is going to be opened on without the user having just typed them (the restored tabs), so that one dead
// mount cannot keep every window from opening (docs/fidelity/startup-blocking.md).
//
// w20 (T1): a path that did not answer in time is not necessarily dead (a slow NFS/autofs, a sleeping disk): when `late` is given, a handle
// of the still-running stat() of each silent path is appended to it, so that the caller can open the tab as soon as the answer comes
// (answered()) instead of losing it, and keep the path in the saved session while it has not.
struct LateAnswer;
//
// Debugging 4: when `found` is given it receives, per path (same order), 1 if the stat() answered within the budget AND found the path, else 0
// (also for a path that stayed silent). TabPage uses it to pick the nearest ancestor that still exists after the shown folder was removed.
QStringList unresponsiveNativePaths(const QStringList& paths, int budgetMs, std::vector<LateAnswer>* late = nullptr, std::vector<char>* found = nullptr);

// Everything a worker touches; the workers keep a shared_ptr, so the caller may return (and the answer of a late worker be dropped).
struct SharedState {
    QMutex mutex;
    QWaitCondition changed;
    std::vector<char> done;
    std::vector<char> exists;   // the stat() found the path (a late answer of ENOENT: the folder is gone, nothing to open)
    int pending = 0;
};
struct LateAnswer {
    QString path;
    std::shared_ptr<SharedState> state;
    int index = 0;
    bool answered() const;   // the stat() of this path has returned (any answer, ENOENT included)
    bool exists() const;     // ... and it found the path
};

// Test seam: replaces stat(); runs on the worker thread. Empty: the real one.
void setStatHookForTesting(std::function<void(const QByteArray& path)> hook);

}  // namespace StartupGuard
}  // namespace PCManFM
