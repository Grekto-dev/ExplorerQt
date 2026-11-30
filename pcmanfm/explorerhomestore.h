// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// State of the "Início" page that belongs to this app (docs/fidelity/home-page.md): the privacy switches, the favourites, the folders the
// user opens often and the files opened through the app. Stored in <profile>/home.conf; nothing here reads the network or the system's
// own recent list (that is ExplorerHomeSource's job).
//
// Settings keys a preferences dialog binds to (the same getters/setters; the dialog owns the check boxes):
//   [Privacy] ShowRecentFiles (default true)   -> showRecent()    "Mostrar arquivos usados recentemente"
//   [Privacy] ShowFrequentFolders (default true) -> showFrequent()  "Mostrar pastas usadas frequentemente"
//   clearHistory()                                                   "Limpar"
#ifndef EXPLORERHOMESTORE_H
#define EXPLORERHOMESTORE_H

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

namespace PCManFM {

class ExplorerHomeStore : public QObject {
    Q_OBJECT
public:
    struct Frequent {
        QString uri;
        int count = 0;
        QDateTime last;
    };
    struct Opened {
        QString uri;
        QDateTime when;
    };
    static constexpr int kMaxFrequentTracked = 100;   // folders remembered
    static constexpr int kMaxOpened = 100;            // files opened through the app remembered
    static constexpr int kFrequentThreshold = 3;      // opens before a folder counts as "frequent" (UNMEASURED: Windows' rule is not public)

    // `path` empty = <profile>/home.conf of the running app. Tests pass their own file.
    explicit ExplorerHomeStore(const QString& path = QString(), QObject* parent = nullptr);
    ~ExplorerHomeStore() override;
    // The store the app uses (created on first use, flushed at exit). A test installs its own first with setInstance().
    static ExplorerHomeStore* instance();
    static void setInstance(ExplorerHomeStore* store);   // the caller keeps the ownership; nullptr = back to the default

    bool showRecent() const { return showRecent_; }
    void setShowRecent(bool show);
    bool showFrequent() const { return showFrequent_; }
    void setShowFrequent(bool show);

    // favourites ("Adicionar aos Favoritos"): URIs in the order they were added
    QStringList favorites() const { return favorites_; }
    bool isFavorite(const QString& uri) const { return favorites_.contains(uri); }
    void addFavorite(const QString& uri);
    void removeFavorite(const QString& uri);

    // folders opened by the user (TabPage::chdir): counted only while showFrequent() is on
    void recordFolderOpened(const QString& uri);
    QList<Frequent> frequentFolders(int max) const;   // count >= kFrequentThreshold, most used first, ties: most recent
    void forgetFolder(const QString& uri);            // "Remover do Acesso rápido" of a frequent tile

    // files opened through the app: recorded only while showRecent() is on
    void recordFileOpened(const QString& uri);
    QList<Opened> openedFiles() const { return opened_; }

    // Acesso rápido: the known folders (Área de Trabalho, Downloads, ...) are pinned by default; "Desafixar do Acesso rápido" hides one of them
    // on the page (the navigation pane keeps its fixed list), "Fixar no Acesso rápido" brings it back.
    bool isKnownUnpinned(const QString& uri) const { return unpinnedKnown_.contains(uri); }
    QStringList unpinnedKnown() const { return unpinnedKnown_; }
    void setKnownUnpinned(const QString& uri, bool unpinned);

    // "Remover da lista": the file stays out of the Recentes list until it is opened again after this moment
    void removeRecent(const QString& uri);
    bool isRecentHidden(const QString& uri, const QDateTime& accessed) const;
    // everything the page remembers about use (frequent counts, opened files, hidden entries); everything accessed before now is hidden
    // from the system list too. Favourites are NOT history and stay.
    void clearHistory();
    QDateTime clearedBefore() const { return clearedBefore_; }

    void flush();       // hands the write to the settings writer (a short timer does it otherwise); synchronous unless the application enabled the writer
    void flushNow();    // writes now and returns when the file is on disk (quit, tests)
    QString filePath() const { return path_; }

Q_SIGNALS:
    void changed();
    void privacyChanged();

private:
    struct Snapshot {
        bool showRecent = true, showFrequent = true;
        QStringList favorites, unpinnedKnown;
        QDateTime clearedBefore;
        QList<Frequent> frequent;
        QList<Opened> opened;
        QHash<QString, QDateTime> removed;
    };
    static void writeSnapshot(const QString& path, const Snapshot& snapshot);
    void load();
    void scheduleSave();
    QString path_;
    bool showRecent_ = true;
    bool showFrequent_ = true;
    QStringList favorites_;
    QStringList unpinnedKnown_;
    QList<Frequent> frequent_;
    QList<Opened> opened_;
    QHash<QString, QDateTime> removed_;
    QDateTime clearedBefore_;
    QTimer saveTimer_;
    bool dirty_ = false;
};

}  // namespace PCManFM

#endif
