// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Gives the heap back to the system after the big allocations of a large folder are gone (w28, docs/perf/proposals.md A2).
//
// glibc keeps the freed memory of a 50 000-entry folder in the main arena (273 MB resident with 16 MB in use); one malloc_trim(0) returns it
// (measured: 273 -> 83 MB, < 10 ms). The call only releases FREE pages: no data of the program is read, written or moved. It runs from ONE
// single-shot timer (re-armed by each request, so a burst of closes costs one trim), never periodically: an idle app still sleeps.
#ifndef PCMANFM_EXPLORERMEMTRIM_H
#define PCMANFM_EXPLORERMEMTRIM_H

#include <Qt>

namespace PCManFM {
namespace ExplorerMemTrim {

constexpr int kBigFolderRows = 5000;     // a folder shown with more rows than this is "big"
constexpr int kDefaultDelayMs = 2000;    // after the folder/tab is gone: the folder object and its model are released by then
constexpr int kIdleDelayMs = 5000;       // after the application stopped being the active one (window minimised / other desktop / other app)

// A folder of `rows` rows is being left or closed: when it was big, trim once the memory is free.
void noteFolderLeft(int rows);
// A tab was closed (any size: the call is cheap and coalesced).
void noteTabClosed();
// The application is no longer active (connect once; also callable by tests).
void onApplicationStateChanged(Qt::ApplicationState state);
void installIdleHook();

// Runs the trim now. Returns false when the C library has no malloc_trim.
bool trimNow();

// Tests
int trimCountForTests();
bool trimPendingForTests();
void setDelaysForTests(int folderMs, int idleMs);   // <= 0 restores the defaults

}  // namespace ExplorerMemTrim
}  // namespace PCManFM

#endif
