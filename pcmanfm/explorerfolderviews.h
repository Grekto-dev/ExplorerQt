// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Lembrar as configurações de exibição de cada pasta" (Opções de Pasta > Exibição): the view mode the user picked in Visualizar (Extra grandes,
// Grandes, Médios, Pequenos, Lista, Detalhes; Este Computador has its own ids) and the sort column/order, remembered PER FOLDER in
// <profile>/folder-views.json. Keys are path strings (native paths and URIs alike): nothing here ever touches the disk or the network except the
// store's own file, written atomically (QSaveFile) the moment a choice is made so a killed app loses nothing. Independent of libfm's
// dir-settings.conf (that one only holds folders the user "customized").
#ifndef EXPLORERFOLDERVIEWS_H
#define EXPLORERFOLDERVIEWS_H

#include <QByteArray>
#include <QHash>
#include <QString>
#include <optional>

namespace PCManFM {

class ExplorerFolderViews {
public:
    static constexpr int kMaxEntries = 4000;   // the oldest choices go first

    struct Entry {
        QByteArray mode;          // explorerViewModeSpec id ("xl", "l", "m", "s", "list", "details"; "tiles"/"content" on Este Computador); empty = not chosen
        int sortColumn = -1;      // Fm::FolderModel::ColumnId; -1 = not chosen
        int sortOrder = 0;        // Qt::SortOrder
        qint64 stamp = 0;         // last change (ms since epoch), for the size cap
    };

    static ExplorerFolderViews* instance();                       // file of the application's profile
    explicit ExplorerFolderViews(const QString& file = QString());   // tests: any file

    std::optional<Entry> lookup(const QString& key);
    // Merge: an empty mode / sortColumn -1 keeps what was stored. Returns true when something changed (and the file was rewritten).
    bool remember(const QString& key, const QByteArray& mode, int sortColumn = -1, int sortOrder = 0);
    // "Redefinir Pastas": forget every folder.
    void clear();
    // Drops the memory and reads the file again (what a restart does).
    void reload();
    // Test hook: switches the writing off (the RED mutation of the persistence test).
    static void setWritingEnabled(bool enabled);
    int size() { ensureLoaded(); return entries_.size(); }
    QString file() const { return file_; }

private:
    QString fileName() const;
    bool write() const;
    QString file_;
    QHash<QString, Entry> entries_;
    bool loaded_ = false;
    void ensureLoaded();
};

}   // namespace PCManFM

#endif
