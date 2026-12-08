// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// Deleting the freedesktop thumbnail cache ($XDG_CACHE_HOME/thumbnails, the folder Fm::ThumbnailJob reads and writes) when the user unticks
// "Keep a cache of thumbnails" in Folder Options. The folder is SHARED with other programs, so the rules are narrow and every one has a test:
//   * only regular files named <32 lower-case hex digits>.png inside the four size folders (normal, large, x-large, xx-large) and inside
//     fail/explorerqt/ (the failure markers of this application); nothing else, no recursion, no other fail/ subfolder, no parent folder;
//   * never through a symbolic link: the thumbnails folder itself must not be one (the purge refuses), every folder is opened relative to its
//     parent's descriptor with O_NOFOLLOW, every entry is judged with fstatat(AT_SYMLINK_NOFOLLOW) and removed with unlinkat;
//   * a folder or a file on another filesystem than the thumbnails folder (a mount point, a bind-mounted file) is left alone.
// The deletion runs on a detached low-priority thread: the GUI thread only receives the result.
#pragma once

#include <QObject>
#include <QString>

#include <functional>

namespace PCManFM {
namespace ExplorerThumbCache {

struct Result {
    bool refused = false;      // nothing was touched (see `error`)
    QString error;             // why it was refused (English; for the log)
    int deleted = 0;           // files removed
    int ignored = 0;           // entries that are not ours to delete (links, folders, other names, other filesystem)
    int errors = 0;            // unlinkat failures (permissions...)
    bool threaded = true;      // false: the thread could not be started and the purge ran on the calling thread
};

// $XDG_CACHE_HOME/thumbnails, from the same call Fm::ThumbnailJob uses (g_get_user_cache_dir()), never QStandardPaths (it adds the application name).
QString defaultRoot();

// The whole purge on the calling thread. `root` is the thumbnails folder itself (absolute, last component "thumbnails").
Result purge(const QString& root);

// Starts the purge on a detached thread (nice 10) after giving the in-flight thumbnail jobs up to 1.5 s to finish, and calls `done` on the GUI thread
// (queued; skipped when `context` is gone). When the thread cannot be started the purge runs on the calling thread and `done` is still queued.
void purgeAsync(const QString& root, QObject* context, std::function<void(const Result&)> done);

#ifdef EXPLORER_TEST_HOOKS
// Called by the purge thread before every unlinkat(): `dir` is the folder's name relative to the root ("normal", "fail/explorerqt"), `name` the entry.
void setBeforeUnlinkHookForTests(std::function<void(const QString& dir, const QString& name)> hook);
// Called once after the thumbnails folder is open and before the first size folder is opened (a place to swap folders for links).
void setAfterRootOpenHookForTests(std::function<void()> hook);
#endif

} // namespace ExplorerThumbCache
} // namespace PCManFM
