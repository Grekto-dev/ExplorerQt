// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// What the user did to the navigation pane, shared by every process that shows it: the main window and the Open / Save dialog of
// `explorerqt --file-dialog` (also the one other programs get through the portal). Three stores, none of them new:
//   - the folders pinned by hand: the bookmarks file of the desktop (Fm::Bookmarks);
//   - the places unpinned: [Places] HiddenPlaces of the profile's settings.conf;
//   - the libraries: libraries.json of the profile (explorerlibraries.h).
// A change is written at once: the file is read again under a lock and only that change is put over it, so two processes never undo each
// other's. The folder of the profile is followed with one inotify monitor, no timer: a change made by another process shows by itself.
#ifndef PCMANFM_EXPLORERQUICKACCESS_H
#define PCMANFM_EXPLORERQUICKACCESS_H

#include <QObject>
#include <QString>
#include <QStringList>

struct _GFileMonitor;

namespace Fm { class FilePath; }

namespace PCManFM {

class ExplorerQuickAccess : public QObject {
    Q_OBJECT
public:
    static ExplorerQuickAccess* instance();
    ~ExplorerQuickAccess() override;

    // ---- pinned folders ----
    static bool isPinned(const Fm::FilePath& path);
    static void pin(const Fm::FilePath& path);        // at the end; nothing when it is there already
    static void unpin(const Fm::FilePath& path);      // every duplicate goes
    static bool movePinned(const Fm::FilePath& path, int from, int to);   // the pinned folder shown at `from` goes to `to`

    // ---- unpinned places (named as the pane names them, ExplorerLibraries::placeOf) ----
    QStringList hiddenPlaces() const { return hidden_; }
    bool isHidden(const QString& place) const { return hidden_.contains(place); }
    void setHidden(const QString& place, bool hidden);

    // Follows the profile (idempotent). A process without a profile (a test, a tool) follows and writes nothing.
    void follow();

    // The HiddenPlaces list in the text of a settings.conf, decoded as QSettings writes it. Read as text: a QSettings of this file shares one
    // parsed copy with the writer thread's pending ones, and tells a new version of the file only by its size and its time.
    static QStringList hiddenPlacesIn(const QByteArray& settingsText);

Q_SIGNALS:
    // Emitted for every change, made here or by another process.
    void hiddenChanged(const QStringList& added, const QStringList& removed);
    void settingsFileChanged();   // settings.conf of the profile was replaced, whoever did it

private:
    explicit ExplorerQuickAccess(QObject* parent);
    void refresh();
    void written();
    void unfollow();
    void onFileEvent(const QString& name);

    QStringList hidden_;
    QString folder_;               // the profile the list was read from
    _GFileMonitor* monitor_ = nullptr;
    QString monitored_;            // the profile, or the nearest folder above it while it does not exist
    int writing_ = 0;              // own changes on their way to the disk: until then the file is behind what is known here
    bool behind_ = false;          // the file changed meanwhile: read it when they are there
};

// Holds the lock of a folder (flock on the folder itself: no lock file) while a file in it is read, changed and written.
class ExplorerFolderLock {
public:
    explicit ExplorerFolderLock(const QString& folder);
    ~ExplorerFolderLock();
    ExplorerFolderLock(const ExplorerFolderLock&) = delete;
    ExplorerFolderLock& operator=(const ExplorerFolderLock&) = delete;
private:
    int fd_;
};

}  // namespace PCManFM

#endif
