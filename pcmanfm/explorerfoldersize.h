// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * ExplorerQt: the size of a folder for the item tip ("Size: 2.51 GB"), added up in the background.
 *
 * Widget-free (QtCore only) so it can be tested on its own. One worker thread for the whole process, created on the first request and
 * then parked on a wait condition (no timer, no wakeup while nobody hovers a folder); it runs at nice 19 and in the idle I/O class.
 * The walk uses openat/fdopendir/fstatat(AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT): it never follows a symbolic link, never enters another
 * file system (st_dev differs from the hovered folder's), counts a hard-linked file once, adds the APPARENT size (st_size, what the
 * Windows "Size" line shows: a sparse file counts its length) and checks a cancel flag at every entry.
 * Remote and pseudo file systems (CIFS/SMB, NFS, FUSE other than fuseblk, 9p, Ceph, AFS..., proc, sysfs, cgroup, autofs...) are not
 * walked at all: listing them would cost network/API calls (or mean nothing).
 */
#ifndef PCMANFM_EXPLORERFOLDERSIZE_H
#define PCMANFM_EXPLORERFOLDERSIZE_H

#include <QByteArray>
#include <QtGlobal>
#include <atomic>

namespace PCManFM {

// What a walk has counted so far; written by the walking thread, read by anyone (relaxed atomics: a progress display, not a protocol)
struct ExplorerFolderSizeProgress {
    std::atomic<quint64> bytes{0}, files{0}, folders{0};
    std::atomic<quint64> unreadable{0};     // sub-folders that could not be opened (permission denied, vanished): their content is not counted
    std::atomic<quint64> otherDevice{0};    // sub-folders on another file system, not entered
    std::atomic<bool> cancel{false};        // set by the requester; the walk returns at its next entry
};

enum class ExplorerFolderSizeOutcome { Complete, Cancelled, NotAFolder, Remote, Pseudo };

// Where a folder lives, by statfs(2) magic (fuse needs the mount table: fuseblk = a local block device such as ntfs-3g, the rest is remote)
enum class ExplorerFsKind { Local, Remote, Pseudo };
ExplorerFsKind explorerFsKindOfMagic(qint64 fsMagic, const QByteArray& fsTypeName = QByteArray());
// The same decision from the TEXT of /proc/self/mountinfo and a path (no system call: usable on the GUI thread)
ExplorerFsKind explorerFsKindOfPath(const QByteArray& absolutePath, const QByteArray& mountInfoText);

// The same decision for an open file descriptor (fstatfs; FUSE asks the mount table whether it is fuseblk)
ExplorerFsKind explorerFsKindOfFd(int fd);

// Background threads of the app lower their own priority with this (CPU nice of the calling thread + its I/O class)
enum class ExplorerIoClass { BestEffortLowest, Idle };
void explorerLowerThreadPriority(int nice, ExplorerIoClass io);

// Synchronous walk of one folder (the worker's body; tests call it directly). Fills `progress` as it goes.
ExplorerFolderSizeOutcome explorerFolderSizeWalk(const QByteArray& path, ExplorerFolderSizeProgress& progress);

// ---- the service used by the item tip (GUI thread) ------------------------------------------------------------------------------------
struct ExplorerFolderSizeStatus {
    enum Kind { None, Walking, Done, NotComputed };
    Kind kind = None;
    quint64 bytes = 0;          // Walking: counted so far; Done: the total
    quint64 files = 0, folders = 0;
    bool walking = false;       // the worker is adding the tree up (not only checking a cached total)
    bool haveCached = false;    // a previous complete total of this folder is known (shown while it is recounted)
    quint64 cachedBytes = 0;
};

namespace ExplorerFolderSize {
// Starts (or answers from the cache) the size of `localPath`; cancels whatever was running. Never blocks: no system call on the folder
// is made by the caller's thread. Returns a ticket (never 0).
quint64 request(const QByteArray& localPath);
ExplorerFolderSizeStatus status(quint64 ticket);
// Stops the walk of `ticket` (no-op when another request replaced it already)
void cancel(quint64 ticket);
// How long a complete total is trusted without a recount when the folder itself did not change (mtime/ctime of the folder)
constexpr int kTrustMs = 60000;
constexpr int kCacheEntries = 256;

#ifdef EXPLORER_TEST_HOOKS
bool workerIdleForTests();
int threadsStartedForTests();
long workerTidForTests();
void clearCacheForTests();
// time between the cancel request of the last cancelled walk and the moment the walk returned (ns; -1 = none yet)
qint64 lastCancelLatencyNsForTests();
quint64 walksStartedForTests();
// the mount table text the GUI-side check reads (empty = the real /proc/self/mountinfo)
void setMountInfoForTests(const QByteArray& text);
// the walk sleeps this long (us) after every 64 entries: a slow disk, so a test can watch the size grow (0 = off)
void setBatchDelayUsForTests(int us);
#endif
}

} // namespace PCManFM

#endif
