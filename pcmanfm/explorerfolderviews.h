// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Lembrar as configurações de exibição de cada pasta" (Folder Options > View): the view mode the user picked in View (Extra grandes,
// Grandes, Medium, Pequenos, Lista, Details; This PC has its own ids) and the sort column/order, remembered PER FOLDER in
// <profile>/folder-views.json. Keys are path strings (native paths and URIs alike): nothing here ever touches the disk or the network except the
// store's own file, written atomically (QSaveFile) the moment a choice is made so a killed app loses nothing. Independent of libfm's
// dir-settings.conf (that one only holds folders the user "customized").
//
// Wave 26: the same store also remembers the COLUMNS of the details views (widths, order, hidden ones; by logical column id, widths in logical
// px) per folder and, under "defaults", one set for the folders that have no choice yet ("details", "computer" = This PC, "home" =
// Home). Column changes arrive in bursts (a divider being dragged): they are written 300 ms after the last one, and flush() / aboutToQuit /
// the destructor write what is pending. File version 2; a version 1 file is read as it is; a file of a LATER version (or an unreadable one) is
// ignored and moved to <file>.bak before the first write, never overwritten blindly. At most kMaxEntries folders (the oldest go first), at most
// 8 MiB read, every number clamped, every unknown field dropped.
//
// p19: several processes of one profile share the file. Each used to write its whole copy, so the folders another one had remembered since were lost
// (and then followed the default view). Now a use of the store starts with one stat() of the file: when another process replaced it, it is read again
// (keeping the column changes still waiting here), so what is written always starts from what is on disk. A deferred write is recognised as our own.
// The write itself reads the file once more, under a lock of its folder, and puts only the changed folders over it: two processes that choose at the same
// instant both keep their choice.
//
// p20 (Ctrl + mouse wheel, docs/fidelity/ctrl-wheel-zoom.md): a folder may also have an icon SIZE between those of the named modes: the optional field
// "px" beside "mode". The file version stays 2: 0.5.0 ignores the field and shows the named mode (and drops the size when it writes the file). The
// steps of the wheel are written like the columns, once, after the last one.
#ifndef EXPLORERFOLDERVIEWS_H
#define EXPLORERFOLDERVIEWS_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <memory>
#include <optional>

class QTimer;

namespace PCManFM {

class ExplorerFolderViews {
public:
    static constexpr int kMaxEntries = 4000;   // the oldest choices go first
    static constexpr int kVersion = 2;
    static constexpr int kMinColumnWidth = 20, kMaxColumnWidth = 4000, kMaxColumns = 64;
    static constexpr int kWriteDelayMs = 300;
    static constexpr int kMinIconPx = 16, kMaxIconPx = 256;

    // Columns of a details view, by LOGICAL column id (Fm::FolderModel::ColumnId; the virtual pages use their own ids)
    struct Columns {
        QMap<int, int> widths;      // id -> width in logical px (kMinColumnWidth..kMaxColumnWidth); a missing id = not chosen
        QList<int> order;           // ids in visual order; empty = not chosen
        QList<int> hidden;          // ids the user hid
        bool hiddenChosen = false;  // true when `hidden` was chosen (an empty list then means "show all")
        bool isEmpty() const { return widths.isEmpty() && order.isEmpty() && !hiddenChosen; }
        bool operator==(const Columns& o) const { return widths == o.widths && order == o.order && hidden == o.hidden && hiddenChosen == o.hiddenChosen; }
    };

    struct Entry {
        QByteArray mode;          // explorerViewModeSpec id ("xl", "l", "m", "s", "list", "details"; "tiles"/"content" on This PC); empty = not chosen
        int iconPx = 0;           // p20: the size of the icons when it is not the one of `mode` (kMinIconPx..kMaxIconPx); 0 = the size of the mode
        int sortColumn = -1;      // Fm::FolderModel::ColumnId; -1 = not chosen
        int sortOrder = 0;        // Qt::SortOrder
        qint64 stamp = 0;         // last change (ms since epoch), for the size cap
        Columns columns;          // Wave 26
    };

    static ExplorerFolderViews* instance();                       // file of the application's profile
    explicit ExplorerFolderViews(const QString& file = QString());   // tests: any file
    ~ExplorerFolderViews();

    std::optional<Entry> lookup(const QString& key);
    // Merge: an empty mode / sortColumn -1 keeps what was stored (a mode without a size forgets the size of before). Returns true when something changed (and the file was rewritten).
    bool remember(const QString& key, const QByteArray& mode, int sortColumn = -1, int sortOrder = 0);

    // p20: the mode and the size a turn of the wheel arrived at (iconPx 0 = the size of the mode). In memory at once, in the file kWriteDelayMs after the last
    // step (flush() writes it now).
    bool rememberZoom(const QString& key, const QByteArray& mode, int iconPx);

    // Wave 26: the columns of a folder / of a default set ("details", "computer", "home"); the write is debounced (kWriteDelayMs)
    std::optional<Columns> columnsFor(const QString& key);
    bool rememberColumns(const QString& key, const Columns& columns);
    Columns defaultColumns(const QString& set);
    bool rememberDefaultColumns(const QString& set, const Columns& columns);
    // Writes what is pending now (aboutToQuit, closing a window).
    void flush();
    bool hasPendingWrite() const { return dirty_; }
    // Keeps a value inside what the file format allows (also applied to everything read from disk).
    static Columns sanitized(const Columns& c);

    // "Redefinir Pastas": forget every folder (modes, sorts, columns) and the column defaults.
    void clear();
    // Drops the memory and reads the file again (what a restart does).
    void reload();
    // Test hook: switches the writing off (the RED mutation of the persistence tests).
    static void setWritingEnabled(bool enabled);
    int size() { ensureLoaded(); return entries_.size(); }
    QString file() const { return file_; }

private:
    QString fileName() const;
    bool write();
    QString file_;
    QHash<QString, Entry> entries_;
    QHash<QString, Columns> defaults_;
    bool loaded_ = false;
    bool keepOldFile_ = false;   // the file on disk is of a later version / unreadable: moved to <file>.bak before the first write
    bool dirty_ = false;         // column changes waiting for the debounce
    QTimer* timer_ = nullptr;
    // Which file it was (a write replaces it, so the inode changes); {} = none / not known
    struct Stamp {
        qint64 mtimeNs = -1, size = -1;
        quint64 inode = 0;
        bool operator==(const Stamp&) const = default;
    };
    static Stamp stampOf(const QString& file);
    struct Landed;               // the last write of this process that reached the disk (filled by the settings writer thread)
    std::shared_ptr<Landed> landed_;
    Stamp known_;                // the file `entries_` comes from / was written to
    QSet<QString> waitingFolders_, waitingZooms_, waitingDefaults_;   // changes (columns, wheel steps, column defaults) not written yet: they survive reading the file again, and go over what it says then
    bool replaceAll_ = false;    // the next write replaces the file: everything was forgotten
    void ensureLoaded();
    bool replacedByAnotherProcess();
    bool readFile();
    void scheduleWrite();
    void trimToCap(const QString& keep);
};

}   // namespace PCManFM

#endif
