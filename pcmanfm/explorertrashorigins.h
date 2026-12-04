// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Local Original" column of the Recycle Bin: where each trashed item came from. libfm lists trash:/// without the attribute (`trash::orig-path` is
// not in its query), so the app asks for it itself: ONE asynchronous enumeration of trash:/// (GFileEnumerator, `standard::name,trash::orig-path`,
// batches of kBatch items, low priority, on the GUI thread's main loop: every callback is a few hundred items of hashing, nothing waits for gvfs)
// per load of the Recycle Bin, and one more whenever a row shows up that the answer did not hold (an item that arrived later: the Recycle Bin is live).
// The answer is a table "item name -> folder text" plus a rank of each distinct folder text (sorting by the column compares two integers, not
// two strings: a Recycle Bin of 20 000 items has a handful of distinct folders). Nothing here exists outside trash:/// (the owner creates it only
// for that folder), so ordinary folders pay nothing.
#ifndef PCMANFM_EXPLORERTRASHORIGINS_H
#define PCMANFM_EXPLORERTRASHORIGINS_H

#include <QByteArray>
#include <QHash>
#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <string>

namespace PCManFM {

// The folder text of an original path as the Windows column shows it: the folder that held the item (the path without its last component, "/"
// for an item that sat in the root), cleaned by explorerSafeText. `origPath` is the raw byte string of `trash::orig-path` (already percent-decoded
// by gvfs). Empty input = empty text.
QString explorerTrashOriginalLocation(const QByteArray& origPath);

class ExplorerTrashOrigins : public QObject {
    Q_OBJECT
public:
    static constexpr int kBatch = 400;         // items per callback (a callback never works on more)
    static constexpr int kMaxRetries = 5;      // a row the answer lacked is asked for again after 2x, 4x ... 32x the debounce (gvfsd-trash may lag behind its own monitor)
    static constexpr int kGiveUpMs = 30000;
    explicit ExplorerTrashOrigins(QObject* parent = nullptr);
    ~ExplorerTrashOrigins() override;

    // Starts a fresh enumeration (the one in flight is cancelled and its answers dropped). Always asynchronous.
    void start();
    // A row asked for `name` and the table does not hold it: schedules (debounced, bounded) one more enumeration. Cheap; safe to call per paint.
    void noteMiss(const std::string& name);

    // "" while unknown or when the item has no `trash::orig-path`.
    const QString& textOf(const std::string& name) const;
    // Position of the item's folder text among the distinct texts (case-insensitive, natural order); -1 while unknown.
    int rankOf(const std::string& name) const;
    bool isKnown(const std::string& name) const { return names_.contains(QByteArray::fromRawData(name.data(), qsizetype(name.size()))); }
    bool isRunning() const { return running_; }
    bool isLoaded() const { return loaded_; }
    int size() const { return int(names_.size()); }
    int runsStarted() const { return runs_; }
    // Test instrumentation: CPU time of this thread spent inside the enumeration callbacks (total and the longest single one), nanoseconds.
    qint64 callbackCpuNs() const { return cpuTotalNs_; }
    qint64 callbackMaxCpuNs() const { return cpuMaxNs_; }
    static int debounceMs() { return 120; }

Q_SIGNALS:
    // The table changed (a run finished with a different answer).
    void changed();

private:
    struct Run;
    friend struct Run;
    void beginRun();
    void finishRun(Run* run);
    void cancelRun();
    void accountCpu(qint64 ns);

    QHash<QByteArray, int> names_;   // item name -> index in texts_ (0 = "no original path")
    QStringList texts_{QString()};
    QList<int> ranks_{0};
    bool running_ = false, loaded_ = false;
    int runs_ = 0, retries_ = 0;
    Run* run_ = nullptr;
    QSet<QByteArray> missing_;                // asked for and not there yet
    QHash<QByteArray, qint64> absent_;        // given up on (ms on clock_ at the time): asked again only after kGiveUpMs, or at the next start()
    QElapsedTimer clock_;
    QTimer timer_;
    qint64 cpuTotalNs_ = 0, cpuMaxNs_ = 0;
    static const QString emptyText_;
};

}   // namespace PCManFM

#endif
