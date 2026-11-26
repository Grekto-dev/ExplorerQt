// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Free space of the drive that holds the folder shown in a window, for the optional centred status-bar text ("9 itens, 52,5 GB livres").
// The question is asked on a worker thread of its own per query (QStorageInfo for local paths, GIO for the others), never on the GUI thread: a stale
// network mount can block for minutes. A query that takes longer than queryTimeoutMs() is given up on (the window shows no space for it); its
// thread is left to finish by itself, nothing new is started for the same path meanwhile, and at most a few such threads exist at any time.
// Nothing is asked while the option is off or the window is hidden/minimised (MainWindow turns setActive off then). Answers are tagged with a generation so a slow answer for the previous folder is dropped.
#ifndef PCMANFM_EXPLORERFREESPACE_H
#define PCMANFM_EXPLORERFREESPACE_H

#include <QObject>
#include <QSet>
#include <QString>
#include <functional>

class QTimer;

namespace PCManFM {

class ExplorerFreeSpace : public QObject {
    Q_OBJECT
public:
    struct Info {
        bool valid = false;            // false: the place has no capacity to report (virtual folder, network without size, error): omit the text
        qulonglong freeBytes = 0;      // available to the user
        qulonglong totalBytes = 0;
        bool operator==(const Info&) const = default;
    };
    // The blocking query: `where` is a local path or a URI. Invalid for virtual schemes and for places that report no (or a zero) capacity.
    // Runs on the worker; public so tests can exercise it directly.
    static Info query(const QString& where);
    // True for the folders that have no drive behind them (Este Computador, Lixeira, busca, recentes, rede...): never queried.
    static bool isVirtualLocation(const QString& where);
    // Test seam: replaces query() on the worker thread (nullptr = the real one). The function must be thread-safe.
    static void setQueryOverride(std::function<Info(const QString&)> fn);

    explicit ExplorerFreeSpace(QObject* parent = nullptr);
    ~ExplorerFreeSpace() override;

    // The folder now shown ("" or a virtual one = no free space). Debounced: the query starts `debounceMs()` after the LAST call.
    void setLocation(const QString& where);
    // Ask again for the same place (a folder changed its content / the periodic tick): coalesced with any pending request and never
    // more often than minInterval().
    void refresh();
    // While inactive nothing is queried and no timer runs (option off, window hidden).
    void setActive(bool active);
    bool active() const { return active_; }
    Info info() const { return info_; }
    QString location() const { return location_; }
    int generation() const { return generation_; }
    // Worker -> GUI hand-over (queued by the job; public only so the job in the .cpp can reach it). Stale generations are dropped.
    void deliver(int generation, const Info& info);

    // Timings (ms): wait after the LAST location change before asking; periodic re-ask while active; least gap between two asks for the same place.
    static int debounceMs();
    static int periodMs();
    static int minIntervalMs();
    // Threads still out (a stuck one included): the number of worker slots in use. For tests and diagnostics.
    static int workersOut();
    // Hand-over gate. The application object is where late workers post their answer; once the application starts to be destroyed (a post routine
    // closes the gate for good) a worker that comes back finds it shut and drops its answer, instead of posting to an object that is going away.
    // resumeDelivering() is the test seam that opens it again.
    static void stopDelivering();
    static void resumeDelivering();

    // Test seam: shorter timings (0/negative = the default of that one).
    static void setTimings(int debounce, int period, int minInterval);
    // How long a query may run before its answer is given up on (ms; 0/negative = the default, 5000). Test seam as well.
    static void setQueryTimeout(int ms);
    static int queryTimeoutMs();

Q_SIGNALS:
    // Emitted on the GUI thread whenever the known answer for the current location changes (also to "no answer" on a folder change).
    void changed(const PCManFM::ExplorerFreeSpace::Info& info);

private:
    void start();
    void onQueryEnded(const QString& where);   // GUI thread: a worker came back (late or not)
    void onTimeout();                          // GUI thread: the current query has taken too long

    QString location_;
    Info info_;
    bool active_ = false;
    int generation_ = 0;
    qint64 lastStartMs_ = -1000000;
    QTimer* debounce_ = nullptr;
    QTimer* periodic_ = nullptr;
    QTimer* timeout_ = nullptr;
    QSet<QString> running_;                // paths with a worker still out (a stuck one stays here until it returns: never a second one beside it)
    bool pending_ = false;                 // asked again while one was still out: one more ask when it returns
};

}   // namespace PCManFM

Q_DECLARE_METATYPE(PCManFM::ExplorerFreeSpace::Info)

#endif
