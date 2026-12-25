// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// X11: a button released right after the pointer reached another program must still drop (docs/fidelity/drag-drop.md, "Dropping onto other
// programs").
//
// XDND is a conversation: the source sends XdndPosition, the target answers XdndStatus (yes / no) and the source drops only on a yes. Qt (6.8)
// decides with whatever it has at the release (no answer yet = cancel) and only speaks again when the pointer moves. A web browser says no to the
// first position (it has not asked its page yet) and yes to the next one, so a pointer that came to rest, or left at once, never got its yes.
//
// While a drag of files or text is running (nothing exists otherwise: no timer, no native filter) the guard
//  - repeats the position when the answer may not be the one for where the pointer is: a "no", or a movement Qt did not report because it was
//    still waiting. A few repeats with growing pauses, then silence until the pointer moves;
//  - holds a release over another program until that program has said yes for the final position, or a short deadline has passed
//    (kRefusedMs once it keeps saying no, kSilentMs if it says nothing), and only then lets Qt drop or cancel. Meanwhile the keyboard
//    (all but Escape) is swallowed, so that the action stays the one of the moment the button was released.
// Closing or hiding the window the drag came from ends the wait (and cancels a drag whose button is still down).
// Targets inside this application answer at once and are never affected.
#pragma once

class QObject;

namespace PCManFM {
namespace ExplorerDnd {

// Once per process, after the application object exists. Does nothing outside X11.
void installReleaseGuard(QObject* application);

constexpr int kRefusedMs = 500;    // released over a place that keeps saying no: the drag is cancelled after this long
constexpr int kSilentMs = 2000;    // released over a program that does not answer at all

}  // namespace ExplorerDnd
}  // namespace PCManFM
