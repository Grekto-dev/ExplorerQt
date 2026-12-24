// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Data of the "Início" page (docs/fidelity/home-page.md): Quick access tiles, Recent, Favorites, Shared.
// ExplorerHomeSource is the replaceable interface (tests use a fixture); ExplorerGioHomeSource is the production one: it reads the
// system's recently-used.xbel and checks that local entries still exist on a DETACHED worker thread, so a dead network mount can delay
// the list but never the window. Nothing is mounted, no cookie or network is read; non-local URIs are listed without being touched.
#ifndef EXPLORERHOMESOURCE_H
#define EXPLORERHOMESOURCE_H

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

class QIODevice;

namespace PCManFM {

// One tile of Quick access.
struct ExplorerHomeFolder {
    QString uri;          // file:///... or a remote URI
    QString name;         // display name
    QString subtitle;     // "Armazenado localmente" for the known folders, else the location of the parent
    QString iconRole;     // ExplorerIcons role ("downloads", "folder", ...)
    bool pinned = false;  // pinned (pin glyph, "Fixo" tooltip, "Desafixar") or frequent
    bool known = false;   // a known folder (Desktop, Downloads, ...): cannot be unpinned by the page, it is part of the set
    bool local = true;
};

// One row of Recent / Favorites / Shared.
struct ExplorerHomeFile {
    QString uri;
    QString name;
    QString location;     // the parent folder, Windows style ("pedro/w8-fixture")
    QString mime;
    QDateTime accessed;   // invalid = unknown (Favorites, Shared)
    qint64 size = -1;     // bytes, -1 = unknown
    bool local = true;
    bool isDir = false;
    bool favorite = false;
};

struct ExplorerHomeSnapshot {
    QList<ExplorerHomeFolder> quick;
    QList<ExplorerHomeFile> recent;      // newest first, already limited to kMaxRecent
    QList<ExplorerHomeFile> favorites;
    QList<ExplorerHomeFile> shared;
};

constexpr int kExplorerHomeMaxRecent = 100;   // Recent shows at most this many rows (UNMEASURED in the Windows reference: the VM had < 30)
constexpr int kExplorerHomeMaxFrequent = 20;  // frequent folders after the pinned ones (UNMEASURED)

class ExplorerHomeSource : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual ExplorerHomeSnapshot snapshot() const = 0;
    virtual void refresh() = 0;                 // asks again (Refresh); never blocks
    virtual void setActive(bool active) { Q_UNUSED(active); }
    // The window became the active one again while Home is shown: other programs may have deleted/moved files meanwhile. One cheap, coalesced
    // re-read (a worker stats the rows); no timer.
    virtual void viewed() { refresh(); }
    // "Fixar no Acesso rápido" / "Desafixar" of a local folder (the same list as the sidebar's pinned folders)
    virtual bool isPinned(const QString& uri) const { Q_UNUSED(uri); return false; }
    virtual void setPinned(const QString& uri, bool pinned) { Q_UNUSED(uri); Q_UNUSED(pinned); }
Q_SIGNALS:
    void changed();
};

// recently-used.xbel -> rows (unverified, newest first). `maxBytes` bounds what is read, `maxEntries` what is kept (a truncated or broken file
// keeps what parsed before the error). Directories (inode/directory) and non-file URIs without a name are skipped.
QList<ExplorerHomeFile> explorerParseRecentXbel(QIODevice* device, qint64 maxBytes, int maxEntries);
// "pedro/w8-fixture" for a folder inside the home, the localized name of a known folder, else the absolute path.
QString explorerHomeLocationText(const QString& localDir);
// A name from a URI (percent-decoded) and the display text of its parent, for non-local entries.
QString explorerHomeNameOfUri(const QString& uri);
QString explorerHomeParentTextOfUri(const QString& uri);

// What the worker needs (plain data: the worker never touches a QObject).
struct ExplorerHomeInput {
    struct Pin { QString path; QString name; QString role; bool known = false; bool keepMissing = false; };   // keepMissing: a chosen library folder
    QList<Pin> pins;                    // known folders first, then the user's pinned ones
    QStringList frequent;               // frequent folder URIs, most used first
    QString xbelPath;                   // empty = no system list
    QList<ExplorerHomeFile> opened;     // files opened through the app (uri + accessed)
    QStringList favorites;              // URIs
    int maxXbelBytes = 8 * 1024 * 1024;
    int maxCandidates = 300;            // entries examined for the existence check
    // w20 (H3): the disk budget of one build. Entries on a remote/user-space file system are never stat()ed (a dead mount would park the
    // thread for good); after statBudgetMs the remaining entries are kept unverified (the next refresh checks them).
    int statBudgetMs = 2000;
    QByteArray mountInfoText;           // null = /proc/self/mountinfo (test seam)
};
// Test seams: reads of the system list (xbel) and stat() calls the builds made so far; a hook run before every stat (it may sleep).
int explorerHomeXbelReadsForTesting();
void explorerHomeSetStatHookForTesting(std::function<void(const QString&)> hook);
// Pure and blocking: the production source runs it on a detached thread. The check of local entries is a stat each.
ExplorerHomeSnapshot explorerBuildHomeSnapshot(const ExplorerHomeInput& input);

// The production source.
class ExplorerGioHomeSource final : public ExplorerHomeSource {
    Q_OBJECT
public:
    explicit ExplorerGioHomeSource(QObject* parent = nullptr);
    ~ExplorerGioHomeSource() override;
    ExplorerHomeSnapshot snapshot() const override;
    void refresh() override;
    void setActive(bool active) override;
    bool isPinned(const QString& uri) const override;
    void setPinned(const QString& uri, bool pinned) override;
    bool loading() const;
    // test seam: where the system list lives (default ~/.local/share/recently-used.xbel)
    static void setXbelPathForTesting(const QString& path);
    void deliver(quint64 generation, const ExplorerHomeSnapshot& snap);   // called on the GUI thread by the worker (queued)
private:
    struct Private;
    Private* d;
};

// The source a TabPage uses; tests install a fixture factory.
ExplorerHomeSource* explorerCreateHomeSource(QObject* parent);
void explorerSetHomeSourceFactory(std::function<ExplorerHomeSource*(QObject*)> factory);

}  // namespace PCManFM

#endif
