// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Free space of the drive that holds the folder shown in a window, for the optional centred status-bar text ("9 itens, 52,5 GB livres").
// The question is asked on a worker thread (QStorageInfo for local paths, GIO for the others), never on the GUI thread: a stale network
// mount can block for minutes. Answers are tagged with a generation so a slow answer for the previous folder is dropped.
#ifndef PCMANFM_EXPLORERFREESPACE_H
#define PCMANFM_EXPLORERFREESPACE_H

#include <QObject>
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
    // Test seam: shorter timings (0/negative = the default of that one).
    static void setTimings(int debounce, int period, int minInterval);

Q_SIGNALS:
    // Emitted on the GUI thread whenever the known answer for the current location changes (also to "no answer" on a folder change).
    void changed(const PCManFM::ExplorerFreeSpace::Info& info);

private:
    void start();

    QString location_;
    Info info_;
    bool active_ = false;
    int generation_ = 0;
    qint64 lastStartMs_ = -1000000;
    QTimer* debounce_ = nullptr;
    QTimer* periodic_ = nullptr;
};

}   // namespace PCManFM

Q_DECLARE_METATYPE(PCManFM::ExplorerFreeSpace::Info)

#endif
