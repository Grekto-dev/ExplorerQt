// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The thumbnails of the file dialog (W70): any view mode, only the rows on (or one screen around) the screen, loaded by one or two workers.
//
// WHY NOT libfm's own loader (Fm::FolderModel::thumbnailFromIndex, switched on by ProxyFolderModel::setShowThumbnails): it queues a job for a row the first
// time the row's decoration is read, keeps the answer in the model item for ever (no limit), has ONE shared worker thread, and a queued job is never
// withdrawn, so a quick scroll through a folder of pictures leaves the worker busy with pages nobody sees for as long as it takes. The dialog needs the
// opposite: the work follows the screen. So the dialog leaves libfm's loader OFF (setShowThumbnails(false): the model does nothing) and asks THIS object:
//  * image(info) answers from a small LRU cache and NEVER starts work: it is called while the rows are painted;
//  * setWanted(rows) is told which rows are on or next to the screen (nearest first), withdraws the queued requests and cancels the running ones of the rows
//    that left, and hands the missing ones to the workers (Fm::ThumbnailJob, the same reader as the main window: freedesktop cache of
//    ~/.cache/thumbnails first, then the picture / the external thumbnailer, both honouring the app's size limits and "local files only");
//  * the cache is bounded in entries AND bytes (nothing is kept for rows far from the screen: they are re-read from the freedesktop cache when needed).
// No timer lives here; the owner coalesces its calls to setWanted().
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/gioptrs.h>

#include <QImage>
#include <QObject>
#include <QStringList>

#include <deque>
#include <functional>
#include <list>
#include <memory>
#include <unordered_map>
#include <vector>

class ExplorerFdThumbs : public QObject {
    Q_OBJECT
public:
    using Info = std::shared_ptr<const Fm::FileInfo>;

    // Bounds of the cache (bytes of pixels, and entries: a "no picture" answer counts as an entry, so a folder of unreadable files cannot grow it either).
    static constexpr int kMaxEntries = 1024;
    static constexpr qint64 kMaxBytes = qint64(16) * 1024 * 1024;
    // Rows asked for at once (visible + a screen on each side) never exceed this, nor half the byte limit: the visible ones always fit in the cache.
    static constexpr int kMaxWanted = 512;

    explicit ExplorerFdThumbs(QObject* parent = nullptr);
    ~ExplorerFdThumbs() override;

    // The edge of the thumbnails in device pixels (the icon of the view mode x the device pixel ratio). A new edge forgets the cache and the requests;
    // 0 = nothing is asked for.
    void setEdge(int devicePixels);
    int edge() const { return edge_; }

    // The picture of a row, or a null image (not read yet / not a picture / failed). Touches the entry (LRU). Starts nothing.
    QImage image(const Info& info) const;

    // The rows on and around the screen, the visible ones first; see the file comment. Rows beyond what the cache can hold are ignored.
    void setWanted(const std::vector<Info>& rows);

    // The folder changed (or the dialog left it): cache and requests are dropped, running jobs cancelled.
    void reset();

    // Called (same thread) when the picture of `info` arrived: the view repaints that row.
    std::function<void(const Info&)> onReady;

    // Two workers at most, one on a single core (QThread::idealThreadCount()).
    static int workerCount();

    struct Stats {
        int started = 0, cancelled = 0, loaded = 0, failed = 0, pending = 0, inflight = 0, cacheEntries = 0;
        qint64 cacheBytes = 0;
    };
    Stats stats() const;
#ifdef EXPLORER_TEST_HOOKS
    static void setDelayForTests(int ms);   // every job sleeps this long before it reads (a slow disk, a big picture)
    // What the workers did, for the tests that prove a rule instead of a number: the file names whose job STARTED / actually READ (a job withdrawn while it waited
    // for a worker is started but never read), and the priority the workers took (count of workers that lowered theirs, the nice value one of them had after).
    static QStringList startedNamesForTests();
    static QStringList readNamesForTests();
    static void resetLogsForTests();
    struct WorkerNice { int lowered = 0; int nice = 0; };
    static WorkerNice workerNiceForTests();
    void insertForTests(const Info& info, const QImage& image) { insert(info, image); }   // the cache's own invariants (a second answer for one file)
#endif

private:
    struct Entry {
        Info info;       // keeps the FileInfo alive: its address is the key
        QImage image;    // null = the loader answered "no picture"
        qint64 bytes = 0;
    };
    struct Flight {
        Info info;
        Fm::GCancellablePtr cancel;
        quint64 id = 0;
    };
    void pump();
    void start(const Info& info);
    void onLoaded(quint64 id, const Info& info, int size, const QImage& image);
    void insert(const Info& info, const QImage& image);

    int edge_ = 0;
    mutable std::list<Entry> lru_;   // most recently used first
    mutable std::unordered_map<const Fm::FileInfo*, std::list<Entry>::iterator> cache_;
    qint64 bytes_ = 0;
    std::deque<Info> pending_;
    std::vector<Flight> inflight_;
    quint64 nextId_ = 0;
    int started_ = 0, cancelled_ = 0, loaded_ = 0, failed_ = 0;
};
