// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The libraries: the six user folders of the navigation pane (Desktop, Downloads, Documents, Pictures, Music, Videos). One source of truth
// for where each one is, what the interface calls it, whether the pane shows it, in which order and with which icon (docs/fidelity/libraries.md). The choices belong to
// THIS program only: user-dirs.dirs and the rest of the system are never written and no file is moved. They are kept in libraries.json in
// the folder of the profile, written atomically; a missing or damaged file means the standard libraries. changed() lets every window follow.
//
// path(), isCustomPath(), name(), customName() and titleForFolder() may be called from worker threads (the Home page builds its list off the
// GUI thread); everything else is for the GUI thread. Nothing here ever touches a library folder: a chosen folder on a dead mount costs nothing.
#ifndef PCMANFM_EXPLORERLIBRARIES_H
#define PCMANFM_EXPLORERLIBRARIES_H

#include <QIcon>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <array>
#include <optional>

namespace PCManFM {

class ExplorerLibraries : public QObject {
    Q_OBJECT
public:
    enum Id { Desktop, Downloads, Documents, Pictures, Music, Videos };
    static constexpr int kCount = 6;
    static constexpr qint64 kMaxIconBytes = 1024 * 1024;
    static constexpr int kMaxIconEdge = 2048;   // pixels of a PNG / ICO
    static constexpr int kMaxNameLength = 255;

    struct Library {
        QString path;                // empty = the XDG folder of the system
        std::optional<bool> shown;   // unset = as before: shown, unless it was unpinned (hidden place) on the pane
        QString icon;                // file name under library-icons/, empty = the standard icon
        QByteArray iconData;         // a chosen icon not written yet (Preferences, before OK / Apply)
        QString name;                // what the interface calls it; empty = the usual name, which follows the language
        bool operator==(const Library& o) const { return path == o.path && shown == o.shown && icon == o.icon && name == o.name; }
        bool operator!=(const Library& o) const { return !(*this == o); }
    };
    struct State {
        std::array<Library, kCount> libraries;
        QList<Id> order = defaultOrder();
        bool operator==(const State& o) const { return libraries == o.libraries && order == o.order; }
        bool operator!=(const State& o) const { return !(*this == o); }
    };

    static ExplorerLibraries* instance();

    static const char* key(Id id);                 // "desktop", "downloads", ... (also the icon role of the pane)
    static int idOfKey(const QString& key);        // -1 = not a library
    static QString name(Id id);                    // the name in the interface, whatever the folder is called: the user's own or the usual one
    static QString usualName(Id id);               // "Documentos", in the language in use
    static QString customName(Id id);              // the user's own name; empty = none
    static bool isValidName(const QString& name);  // no '/', line break or other control character, not longer than kMaxNameLength
    // The rules of a typed name, one place for every editor of names (empty = the usual one). Why `typed` may not be the name of `id` among
    // the names of `state` (empty = it may), and `state` with it taken: the usual name is not stored, so it goes on following the language.
    static QString nameIn(const State& state, Id id);
    static QString nameProblem(const State& state, Id id, const QString& typed);
    static void setName(State& state, Id id, const QString& typed);
    // What to call the folder `dir` where the interface titles a place: the name of the library that IS this folder, when that library has a
    // name of its own or was moved. Empty otherwise: the folder keeps its name (text only, nothing is looked at).
    static QString titleForFolder(const QString& dir);
    // The folder of the library called `typed` (a name of the user's own first, then a usual one; any letter case). Empty = none.
    static QString folderForTypedName(const QString& typed);
    static QList<Id> defaultOrder();               // the order the pane always had
    static QString defaultPath(Id id);             // the XDG folder
    static QString path(Id id);                    // the folder in effect (thread safe)
    static bool isCustomPath(Id id);               // thread safe
    static bool isChosenFolder(const QString& dir);   // `dir` is the folder the user chose for some library (thread safe, text only)

    // A library moved to a folder of the user's choice whose row the pane shows IS that folder in Quick access: nothing pins it a
    // second time, and unpinning it there switches the library off (GUI thread; text only, the folder is never looked at).
    static bool isMovedHere(const QString& dir);   // such a library is shown at `dir`
    static bool unpinMovedHere(const QString& dir);   // switches every one off; false when there was none
    static bool showMovedHere(const QString& dir);    // shows one that was switched off again; false when there was none
    static bool hasCustomIcons();                  // false for who never chose one: callers test this first
    static QIcon customIcon(Id id);                // null = the standard icon
    static QIcon iconForPath(const QString& localPath);   // the custom icon of the library that IS this folder (first in the order)

    // Reads and checks a picture the user chose (SVG, PNG or ICO, at most kMaxIconBytes) into `library`; nothing is written.
    static bool readIcon(const QString& file, Library& library, QString* error);
    static QIcon iconOf(const Library& library);   // of a pending choice or a stored file; null = the standard icon

    const State& state() const { return state_; }
    // Takes `next` into use and writes it. `unhide` = places (as the pane names them) to show again besides those of the libraries that
    // `next` turns visible or moves.
    void apply(const State& next, const QStringList& unhide = {});
    void setShown(Id id, bool shown);
    static QString placeOf(const QString& localPath);   // how the pane and the settings name a place (HiddenPlaces)

    // The profile of a process without an Application (the file dialog of other programs).
    static void setProfile(const QString& profile);
    static QString directory();                    // the folder of the profile (it may not exist yet)
    static bool keepsChoices();                    // false in a process that was given no profile (a test, a tool): it writes and follows nothing
    static QByteArray readRegularFile(const QString& file, qint64 limit);   // never a FIFO, a device or more than `limit` bytes: empty then
    // The file of the profile changed: takes over what another process of the same profile chose.
    void refresh();
#ifdef EXPLORER_TEST_HOOKS
    static void setDirectoryForTests(const QString& directory);   // empty = the profile again
#endif

Q_SIGNALS:
    void changed();

private:
    explicit ExplorerLibraries(QObject* parent);
    void load();
    void publish();
    void written();
    static State normalized(State state);
    static State stored(const QString& folder);
    static State merged(State disk, const State& before, const State& after);

    State state_;
    State onDisk_;                 // as the file said when it was last read (a stored icon that cannot be drawn is still in it)
    int writing_ = 0;              // own changes on their way to the disk
    bool behind_ = false;          // the file changed meanwhile
    QString loadedFrom_;
    QString loadedProfile_;
};

}  // namespace PCManFM

#endif
