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

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

struct _GFileMonitor;

namespace Fm { class Bookmarks; class FilePath; }
class QTimer;

namespace PCManFM {

class ExplorerQuickAccess : public QObject {
    Q_OBJECT
public:
    static ExplorerQuickAccess* instance();
    ~ExplorerQuickAccess() override;

    // ---- pinned folders ----
    static bool isPinned(const Fm::FilePath& path);
    static void pin(const Fm::FilePath& path, const QString& name = {});   // at the end; nothing when it is there already. No name = the folder's
    static void unpin(const Fm::FilePath& path);      // every duplicate goes
    static bool movePinned(const Fm::FilePath& path, int from, int to);   // the pinned folder shown at `from` goes to `to`
    // What cannot be written is not shown as done, and a warning says so. While another process holds the lock the change is shown and written a
    // little later; flush() writes what still waits (the process is about to end).
    static void flush();

    // ---- unpinned places (named as the pane names them, ExplorerLibraries::placeOf) ----
    QStringList hiddenPlaces() const { return hidden_; }
    bool isHidden(const QString& place) const { return hidden_.contains(place); }
    void setHidden(const QString& place, bool hidden);

    // Follows the profile (idempotent). A process without a profile (a test, a tool) follows and writes nothing.
    void follow();

    // The folder of the profile, about to be written for the first time by whoever gets here first; true when the settings of the former name were
    // brought over for it. Any thread.
    static bool createProfile(const QString& folder);

    // The HiddenPlaces list in the text of a settings.conf, decoded as QSettings writes it. Read as text: a QSettings of this file shares one
    // parsed copy with the writer thread's pending ones, and tells a new version of the file only by its size and its time.
    static QStringList hiddenPlacesIn(const QByteArray& settingsText);

Q_SIGNALS:
    // Emitted for every change, made here or by another process.
    void hiddenChanged(const QStringList& added, const QStringList& removed);
    void settingsFileChanged();   // settings.conf of the profile was replaced, whoever did it

private:
    explicit ExplorerQuickAccess(QObject* parent);
    using PinChange = std::function<void(Fm::Bookmarks&)>;
    struct HiddenChange { QString folder, place; bool hidden; };
    void useRightBookmarks();
    void stopWatchingGtk();
    void editPinned(PinChange change);
    bool writePinned(int waitMs, bool always);
    bool writeHidden(int waitMs, bool always);
    void writeWaiting(bool always);
    void retryLater();
    void warnNotSaved(const QString& file);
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

    std::shared_ptr<Fm::Bookmarks> bookmarks_;
    _GFileMonitor* gtkMonitor_ = nullptr;   // gtk-3.0/bookmarks, while the older file is the one in use
    QList<PinChange> pinChanges_;           // waiting for the lock
    QList<HiddenChange> hiddenChanges_;
    QTimer* retry_ = nullptr;
    int tries_ = 0;
    QPointer<QObject> warning_;
};

// Holds the lock of a folder (flock on the folder itself: no lock file) while a file in it is read, changed and written.
class ExplorerFolderLock {
public:
    explicit ExplorerFolderLock(const QString& folder, int waitMs = -1);   // -1: 200 ms on the interface thread, 2 s on another
    bool busy() const { return busy_; }   // somebody else holds it
    ~ExplorerFolderLock();
    ExplorerFolderLock(const ExplorerFolderLock&) = delete;
    ExplorerFolderLock& operator=(const ExplorerFolderLock&) = delete;
private:
    int fd_;
    bool busy_ = false;
};

}  // namespace PCManFM

#endif
