// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * ExplorerQt: the results of the recursive search of the address-row box (see explorersearch.h, docs/fidelity/search.md).
 *
 * ExplorerSearchModel is an Fm::FolderModel without a folder: the engine's results (Fm::FileInfo made in its worker threads) are appended as
 * they arrive, so the view, the selection, the context menus, drag and drop, copy and open work as in any folder. The relevance order is
 * the proxy's sort (ExplorerFolderProxy in search mode): a late result is inserted at its place by the proxy without moving the selection
 * or the scroll position. A result the engine reports as gone (a revalidated snapshot) is filtered out by the proxy.
 *
 * ExplorerSearchSession drives one tab's search: 300 ms after the last key (Explorer's pause), a new search replaces the running one; at most
 * one batch of results reaches the model every 100 ms; nothing runs (no timer, no thread) when no search is running.
 */
#ifndef PCMANFM_EXPLORERSEARCHMODEL_H
#define PCMANFM_EXPLORERSEARCHMODEL_H

#include "explorersearch.h"

#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/filepath.h>

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

class QLabel;
class QWidget;

namespace PCManFM {

class ExplorerSearchModel : public Fm::FolderModel {
    Q_OBJECT
public:
    explicit ExplorerSearchModel(QObject* parent = nullptr);
    // appends the new results, marks the gone ones; returns true when some row became gone (the proxy must filter again)
    bool apply(std::vector<ExplorerSearch::Result>& results);
    void clear();
    quint64 keyOfRow(int row) const { return row >= 0 && row < int(keys_.size()) ? keys_[size_t(row)] : ~quint64(0); }
    bool isGone(const Fm::FileInfo* info) const { return !gone_.isEmpty() && gone_.contains(info); }
    int liveCount() const { return rowCount() - int(gone_.size()); }
private:
    std::vector<quint64> keys_;                   // by source row (rows are only appended)
    std::vector<std::shared_ptr<const Fm::FileInfo>> held_;   // a second reference: clear() hands the last ones to a low-priority thread
    // 64-bit hash of the path -> row's info. Not a QHash<QByteArray>: its growth re-hashed every path (a 20-40 ms stall at ~65 000 rows)
    std::unordered_map<quint64, const Fm::FileInfo*> byPath_;
    QSet<const Fm::FileInfo*> gone_;
};

class ExplorerSearchSession : public QObject {
    Q_OBJECT
public:
    explicit ExplorerSearchSession(QObject* parent = nullptr);
    ~ExplorerSearchSession() override;

    // The typed text; an empty text ends the search at once, any other starts (or restarts) it after the debounce delay
    void setText(const QString& text, const Fm::FilePath& root, bool showHidden);
    // The view shows / hides hidden items now. They are only in the results when the search looked for them, so showing them searches again, at once;
    // hiding them is the work of the view's own filter.
    void setShowHidden(bool show);
    QString text() const { return text_; }
    bool active() const { return active_; }          // results are shown (the model replaces the folder's)
    bool running() const { return job_ != nullptr; }
    bool finished() const { return active_ && !job_; }
    void stop();                                     // cancels the running search (results stay)
    void end();                                      // stop + leave the results (active() false)
    ExplorerSearchModel* model() const { return model_; }
    int resultCount() const { return model_->liveCount(); }
    quint64 pdfWithoutTool() const { return pdfWithoutTool_; }   // of the last finished search
    // the message the view shows over an empty result list ("" while results exist or the search runs)
    QString emptyText() const;
    void attachEmptyLabel(QWidget* viewport);

    static int debounceMs;                           // 300 (Explorer); tests may lower it
    // Settings of the text cache (Folder Options > Search)
    static bool cacheEnabled();
    static qint64 cacheMaxBytes();
    static bool roots(const Fm::FilePath& root, bool* contentAllowed);   // false = not searchable recursively (not a local path / pseudo fs)
    static void clearCacheAsync();                   // deletes the text cache on a low-priority thread
    // "Update searched folders in the background when the computer is idle" (off by default): with it on, after kIdleMs without input and
    // with no search running, the folders searched recently (the session's snapshots, 10 at most) are revalidated and the documents that are new
    // or changed there are read into the text cache, one file at a time, nice 19 / idle I/O. The first input event cancels it. Nothing else is
    // ever walked. Called at start-up and when the option changes.
    static void syncIdleRefresh();
    static int idleMs;                               // 5 minutes; tests lower it
    static int runningSearches();
#ifdef EXPLORER_TEST_HOOKS
    static int idleRefreshRunsForTests();
    static bool idleRefreshRunningForTests();
#endif

Q_SIGNALS:
    void activeChanged(bool active);                 // the view must show model() (true) or the folder again (false)
    void progressChanged();                          // count or running state changed: status text
    void resultsArrived();                           // a batch was added
    void rowsGone();                                 // some shown rows were reported gone: the proxy must filter again

private:
    void startNow();
    void onNotify(quint64 generation);
    void applyPending();
    void updateEmptyLabel();

    QString text_;
    Fm::FilePath root_;
    bool showHidden_ = false;
    bool active_ = false;
    ExplorerSearchModel* model_ = nullptr;
    std::shared_ptr<ExplorerSearch::Job> job_;
    quint64 generation_ = 0;
    QTimer* debounce_ = nullptr;
    QTimer* throttle_ = nullptr;
    QElapsedTimer lastApply_;
    std::vector<ExplorerSearch::Result> backlog_;
    static constexpr int kRowsPerApply = 8000;
    static constexpr int kRowsPerSortedApply = 1000;
    int interval_ = 100;              // ms between two batches (3x the cost of the last one)
    bool turnPending_ = false;
    quint64 pdfWithoutTool_ = 0;        // the cost of the last batch is being measured
    std::function<bool()> sortedByRelevance_;
public:
    // the page tells whether the results are in relevance order (cheap insertions) or in a column's order
    void setSortedByRelevance(std::function<bool()> f) { sortedByRelevance_ = std::move(f); }
    QPointer<QLabel> emptyLabel_;
};

} // namespace PCManFM

#endif
