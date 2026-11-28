// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Somente leitura" applied to a tree, off the GUI thread (review finding M8, docs/fidelity/properties-attributes-job.md).
//
//  * The walk is descriptor based: every entry is opened with O_PATH|O_NOFOLLOW from its parent's descriptor, its type / device / mount id are
//    read with fstat on THAT descriptor and the mode is changed through the same descriptor (chmod on /proc/self/fd/N acts on the inode the
//    descriptor holds), so an entry swapped for a symlink after the check cannot redirect the change. A symlink is never followed and never
//    changed (it has no permissions of its own); a root that is a symlink is skipped the same way.
//  * A folder whose device or mount id differs from the root's is NOT entered (other filesystems, bind mounts); the root itself may be a mount
//    point. Depth is limited to kAttrMaxDepth levels below the root. Both are reported as "not entered", never as failures.
//  * Nothing here touches a widget: the thread only fills an AttrReport and emits queued progress signals.
//  * There is no rollback. A canceled or failed run leaves the items already processed changed; the report says so.
#ifndef PCMANFM_EXPLORERATTRJOB_H
#define PCMANFM_EXPLORERATTRJOB_H

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QThread>
#include <atomic>
#include <functional>
#include <sys/types.h>

namespace PCManFM {
namespace ExplorerProps {

constexpr int kAttrMaxDepth = 64;       // levels below the root that are entered
constexpr int kAttrMaxListed = 100;     // failures / skipped folders kept with their reason (the counters are exact)

struct AttrEntry {
    QString path;
    QString reason;
};

struct AttrReport {
    qulonglong changed = 0;      // entries whose mode was changed
    qulonglong unchanged = 0;    // entries that already had the wanted attribute
    qulonglong failed = 0;
    qulonglong links = 0;        // symbolic links left alone
    qulonglong notEntered = 0;   // folders not entered (other mount point / deeper than kAttrMaxDepth)
    bool canceled = false;
    QList<AttrEntry> failures;   // the first kAttrMaxListed
    QList<AttrEntry> skipped;    // the first kAttrMaxListed
    qulonglong processed() const { return changed + unchanged + failed; }
    // True when something may be left half done: a cancellation or at least one failure.
    bool partial() const { return canceled || failed > 0; }
};

struct AttrProgress {
    qulonglong done = 0;     // entries processed (or, while counting, found so far)
    qulonglong total = 0;    // entries found by the counting pass (0 while counting)
    bool counting = false;
    QString current;         // the entry being processed (raw path; the UI makes it safe to show)
};

struct AttrRequest {
    QStringList roots;
    bool readOnly = true;      // true: clear every write bit; false: give the owner write back
    bool recursive = false;    // false: the roots only
    bool countFirst = true;    // a first pass counts the entries so the progress has a total
    int maxDepth = kAttrMaxDepth;
};

// Synchronous core (the thread of AttributeJob, the tests and ExplorerProps::setReadOnly use it). `cancel` is polled once per entry.
AttrReport applyReadOnly(const AttrRequest& request, const std::atomic<bool>* cancel = nullptr,
                         const std::function<void(const AttrProgress&)>& progress = {});

// Changes the mode of ONE path without following a symlink (O_PATH|O_NOFOLLOW + the descriptor). False + `error` (pt-BR, with the path).
bool chmodNoFollow(const QString& path, mode_t newMode, QString* error);

// Test seam: the chmod() the walk calls on "/proc/self/fd/N" (null restores the real one).
void setAttrChmodForTest(int (*fn)(const char* path, mode_t mode));

class AttributeJob : public QThread {
    Q_OBJECT
public:
    explicit AttributeJob(AttrRequest request, QObject* parent = nullptr);
    ~AttributeJob() override;
    void cancel() { cancel_ = true; }
    bool wasCanceled() const { return cancel_; }
    // Valid once finished() was emitted.
    const AttrReport& report() const { return report_; }
Q_SIGNALS:
    void progress(PCManFM::ExplorerProps::AttrProgress progress);
protected:
    void run() override;
private:
    AttrRequest request_;
    std::atomic<bool> cancel_{false};
    AttrReport report_;
};

}   // namespace ExplorerProps
}   // namespace PCManFM

Q_DECLARE_METATYPE(PCManFM::ExplorerProps::AttrProgress)

#endif
