// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// File system questions about a folder that may never answer (a library the user pointed at a dead mount, or a link into one): they run on
// a detached thread, and the GUI thread either does not wait at all or waits a bounded moment. A thread stuck on a dead mount is left there.
#ifndef PCMANFM_EXPLORERBOUNDED_H
#define PCMANFM_EXPLORERBOUNDED_H

#include <QString>
#include <functional>

class QWidget;

namespace PCManFM {

// The folder is one the user chose for a library, or sits on a remote / user-space mount: looking at it may never return. Text and the
// cached mount table only, no I/O.
bool explorerMayHang(const QString& dir);

// `fn` on a detached thread. False when no thread could be started (fn did not run).
bool explorerRunDetached(std::function<void()> fn);

// `fn` on a detached thread, waited for at most `ms`. False when it did not finish in time: it goes on alone, so it must own all it touches.
bool explorerRunBounded(std::function<void()> fn, int ms);

// Before an action that reads or writes `path` on the GUI thread: false (and a box over `parent` says so) when the place may hang and does
// not answer within half a second. True at once for any other place.
bool explorerAnswers(const QString& path, QWidget* parent);
void explorerShowNotAnswering(const QString& path, QWidget* parent);   // the box alone (non modal)

// `find` on a detached thread, then `done` with what it found on the GUI thread, which never waits. No answer in five seconds: the box above about
// `path`, and the late answer is dropped (the user is somewhere else by then).
void explorerFindDetached(std::function<QString()> find, const QString& path, QWidget* parent, std::function<void(const QString&)> done);

#ifdef EXPLORER_TEST_HOOKS
// The probe of a library folder takes this long (a disk that is spinning up).
void explorerSetProbeDelayForTests(int ms);
int explorerProbeDelayForTests();
#endif

}  // namespace PCManFM

#endif
