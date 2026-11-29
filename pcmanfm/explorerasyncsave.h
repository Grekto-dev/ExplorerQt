// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Writes of the settings files without a disk wait on the GUI thread (w28, docs/perf/proposals.md B6).
//
// QSettings::sync() and QSaveFile::commit() end in fdatasync(): 6-34 ms of a frozen window per write on an SSD (13 writes = 163 ms in one
// session of 10 flows), much more on a disk. The data of a write is built on the GUI thread as before (so it is a consistent snapshot); only the
// file I/O runs on ONE writer thread, in the order the writes were requested, each file still replaced atomically with mode 0600.
// Nothing is lost by closing: waitIdle() (called when the application quits and before anything reads a file back) blocks until every queued
// write is on disk. A process killed between the request and the write loses it exactly as it did before inside the debounce delay.
//
// Off by default: only the real application (pcmanfm.cpp) enables it, so every other process (tests, tools) keeps writing synchronously and
// can read a file right after the call that wrote it.
#ifndef PCMANFM_EXPLORERASYNCSAVE_H
#define PCMANFM_EXPLORERASYNCSAVE_H

#include <functional>

class QSettings;

namespace PCManFM {
namespace ExplorerAsyncSave {

void setEnabled(bool enabled);
bool enabled();

// Runs `job` on the writer thread when enabled, otherwise right now on the caller's thread. Returns true when it was deferred.
bool run(std::function<void()> job);
// A QSettings that was filled on the GUI thread: sync() + delete happen on the writer thread (or right now when not enabled).
void adoptSettings(QSettings* settings);
// Blocks until every queued write has finished (GUI thread only).
void waitIdle();
// waitIdle() and stop the writer thread (the application is quitting).
void shutdown();

// Tests
void setJobDelayForTests(int ms);   // the writer sleeps this long before each job: a slow disk
int jobsDoneForTests();
unsigned long writerThreadIdForTests();   // pthread_self of the writer (0 before the first job)

}  // namespace ExplorerAsyncSave
}  // namespace PCManFM

#endif
