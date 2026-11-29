// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Lembrar as configurações de exibição de cada pasta" (Opções de Pasta > Exibição): the view mode the user picked in Visualizar (Extra grandes,
// Grandes, Médios, Pequenos, Lista, Detalhes; Este Computador has its own ids) and the sort column/order, remembered PER FOLDER in
// <profile>/folder-views.json. Keys are path strings (native paths and URIs alike): nothing here ever touches the disk or the network except the
// store's own file, written atomically (QSaveFile) the moment a choice is made so a killed app loses nothing. Independent of libfm's
// dir-settings.conf (that one only holds folders the user "customized").
//
// Wave 26: the same store also remembers the COLUMNS of the details views (widths, order, hidden ones; by logical column id, widths in logical
// px) per folder and, under "defaults", one set for the folders that have no choice yet ("details", "computer" = Este Computador, "home" =
// Início). Column changes arrive in bursts (a divider being dragged): they are written 300 ms after the last one, and flush() / aboutToQuit /
// the destructor write what is pending. File version 2; a version 1 file is read as it is; a file of a LATER version (or an unreadable one) is
// ignored and moved to <file>.bak before the first write, never overwritten blindly. At most kMaxEntries folders (the oldest go first), at most
// 8 MiB read, every number clamped, every unknown field dropped.
#ifndef EXPLORERFOLDERVIEWS_H
#define EXPLORERFOLDERVIEWS_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <optional>

class QTimer;

namespace PCManFM {

class ExplorerFolderViews {
public:
    static constexpr int kMaxEntries = 4000;   // the oldest choices go first
    static constexpr int kVersion = 2;
    static constexpr int kMinColumnWidth = 20, kMaxColumnWidth = 4000, kMaxColumns = 64;
    static constexpr int kWriteDelayMs = 300;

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
        QByteArray mode;          // explorerViewModeSpec id ("xl", "l", "m", "s", "list", "details"; "tiles"/"content" on Este Computador); empty = not chosen
        int sortColumn = -1;      // Fm::FolderModel::ColumnId; -1 = not chosen
        int sortOrder = 0;        // Qt::SortOrder
        qint64 stamp = 0;         // last change (ms since epoch), for the size cap
        Columns columns;          // Wave 26
    };

    static ExplorerFolderViews* instance();                       // file of the application's profile
    explicit ExplorerFolderViews(const QString& file = QString());   // tests: any file
    ~ExplorerFolderViews();

    std::optional<Entry> lookup(const QString& key);
    // Merge: an empty mode / sortColumn -1 keeps what was stored. Returns true when something changed (and the file was rewritten).
    bool remember(const QString& key, const QByteArray& mode, int sortColumn = -1, int sortOrder = 0);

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
    void ensureLoaded();
    void scheduleWrite();
    void trimToCap(const QString& keep);
};

}   // namespace PCManFM

#endif
