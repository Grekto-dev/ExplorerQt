// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QByteArray>
#include <QStringList>
#include <functional>

namespace PCManFM {
namespace StartupGuard {

// Asks, in parallel and off the GUI thread, which of the NATIVE paths answer a stat() within `budgetMs` (all of them share the one budget)
// and returns the ones that did not. A path on a dead network mount parks its thread in the kernel for as long as the server is away; that
// thread is left behind (it only owns a shared state, nothing of the caller) and the caller carries on. The wait is a condition variable, not
// a poll. Used for the paths a window is going to be opened on without the user having just typed them (the restored tabs), so that one dead
// mount cannot keep every window from opening (docs/fidelity/startup-blocking.md).
QStringList unresponsiveNativePaths(const QStringList& paths, int budgetMs);

// Test seam: replaces stat(); runs on the worker thread. Empty: the real one.
void setStatHookForTesting(std::function<void(const QByteArray& path)> hook);

}  // namespace StartupGuard
}  // namespace PCManFM
