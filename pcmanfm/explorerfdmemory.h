// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// What the common file dialog remembers per KEY (the caller's: `explorerqt --file-dialog ... --remember-key K`, for a portal request the app id of the asking
// application, like Windows' SetClientGuid): the window frame (size and position), the width of the navigation pane and the widths of the list's columns
// THE USER gave them. One small JSON array in the profile folder, `file-dialog-windows.json`:
//
//   [{"key":"com.google.Chrome","x":120,"y":80,"w":981,"h":690,"nav":201,"cols":[238,0,142,0]}, ...]
//
// `nav` and `cols` are optional; `cols` has one number per column (Name, Data, Type, Size), 0 = automatic (the user never changed that one: it keeps
// following the window and the language, so a calculated width is NEVER written). Nothing else is stored in it: no folder, no file name, no history (viewsFile() below is about folders).
//
// Safety (the writer runs in the CLI a portal backend starts for another application, and in the app):
//  * the folder must already exist, be a directory owned by the user and not writable by others, nor by a group with anybody else in it: the user's own
//    private group (same name, nobody else; umask 0002 of Mint / Ubuntu makes a 775 folder) may write (a profile that was never created is not created
//    here, an unsafe one is left alone); the file is reached through that folder's descriptor, never followed through a link, read only when it is a
//    regular file of the user (FIFO-safe, at most 64 KiB), replaced only when it is one too (and is not read-only);
//  * the write is a temporary file (O_EXCL, mode 0600) + rename: a reader never sees half a file, a crash leaves the old one;
//  * several dialogs at the same time (two apps, or the app and the CLI): the folder is locked (flock, at most ~1 s, no hang) around "read, merge OUR key,
//    write", so an update of another key made in between is not lost;
//  * on load every value is validated (limits below); an invalid entry is skipped and the rest is kept; at most 64 keys (the oldest one goes).
#include <QByteArray>
#include <QList>
#include <QRect>
#include <QString>

#include <functional>

namespace ExplorerFdMemory {

constexpr int kMaxEntries = 64;
constexpr int kMaxKey = 80;
constexpr qint64 kMaxFileBytes = 64 * 1024;
constexpr int kColumnCount = 4;                       // Name, Date modified, Type, Size
constexpr int kMinColumn = 40, kMaxColumn = 4000;     // a width outside these is not a width somebody dragged to
constexpr int kMaxNav = 10000;

struct Entry {
    QString key;
    QRect rect;               // the visible frame, screen coordinates
    int nav = 0;              // the pane width the user dragged to (0: none)
    QList<int> cols;          // kColumnCount widths (0 = automatic) or empty (none)
};

// Letters, digits and "-_.{}:", 1..80 characters.
bool validKey(const QString& key);
// A key a command line may carry: validKey() and not starting with '-' or '.'.
bool validCliKey(const QString& key);

QString fileName();
// p20: the size of the icons per folder (Ctrl + wheel in the list) is in a file of its own, `file-dialog-views.json`, in the format of folder-views.json
// (ExplorerFolderViews). It holds the paths of the folders where the wheel was turned, and is written only then, for a dialog with a valid key. This is its
// path under the rules above: empty unless the folder exists and is safe, and the file is a writable regular one of the user or not there yet.
QString viewsFile(const QString& dir);
// JSON -> entries. Hostile input (wrong types, huge or negative numbers, 1000 `cols`, a key with '/') is dropped entry by entry or field by field.
QList<Entry> parse(const QByteArray& json);
QByteArray serialize(const QList<Entry>& entries);

// Read the file of `dir` (empty list for anything unusual). Never creates, never writes.
QList<Entry> load(const QString& dir);
// Read-merge-write of `entry.key` only. False when nothing was written (no folder, unsafe folder, locked for too long, read-only file...).
bool store(const QString& dir, const Entry& entry);

// What the user database says about the user of this process and the primary group of that user.
struct Groups {
    quint32 primaryGroup = 0;
    QByteArray user, group;        // their names
    QList<QByteArray> members;     // the users listed in the group
};
// Tests only: answers instead of the user database (false = the question failed); also forgets what was asked before. Null: the database again.
void setGroupLookupForTesting(std::function<bool(Groups* out)> lookup);
// Tests only: called while the lock is held, between the read and the write (an interleaved writer shows up here).
void setBetweenReadAndWriteHookForTesting(std::function<void()> hook);
// Tests only: do not take the lock (the mutation that must lose an update).
void setLockingForTesting(bool on);
// Tests only: the mutation "overwrite the other keys" (the file is written with ONLY our key).
void setReplaceWholeFileForTesting(bool on);

}  // namespace ExplorerFdMemory
