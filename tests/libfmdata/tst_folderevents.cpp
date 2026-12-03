// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// patches/libfm-qt/0007-folder-event-queues.patch: Fm::Folder keeps its pending monitor events (files to add / update / delete) in three
// hash-indexed insertion-ordered queues (core/pathqueue_p.h). They were three std::vector<FilePath> searched with std::find (g_file_equal) for EVERY
// event: another process creating 10 000 files froze the window ~4 s (docs/fidelity/live-updates.md, LACUNAS 1).
//
//  1. pathQueueIsTheOldVectorLogic: the queue logic equals the old vector logic (eventFileAdded / eventFileChanged / eventFileDeleted /
//     the deletion loop of processPendingChanges), op by op and for the ORDER of what is queued, over 300 000 random events (the oracle is a
//     copy of the old code, kept here).
//  2. folderFollowsRandomSequences: the REAL Fm::Folder + Fm::FolderModel, fed by the real GFileMonitor, ends equal to the directory (names, sizes) after
//     random bursts of create / delete / rename / modify / replace (delete+create of one name) / mkdir / rmdir made by this process and by
//     another one.
//  3. burstCostsLittleMainThreadCpu / deleteBurstCostsLittleMainThreadCpu: another process creates N files in a folder that has 2000: CPU time of the main thread (CLOCK_THREAD_CPUTIME_ID, not
//     wall time) until the model shows them all (or, after the files are deleted, until it has dropped them). Debug build, library -O0, machine loaded:
//     see the tables next to the data rows for the limits.
//  4. batchRemovalIsTheSameAsOneByOne (patches/libfm-qt/0009-foldermodel-batch-remove.patch): FolderModel::onFilesRemoved() takes a whole batch out in
//     one pass and in blocks of consecutive rows; the rows left (and their order) are what the one-by-one removal left, also with repeated names.
#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/libfmqt.h>
#include <libfm-qt6/core/folder.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/pathqueue_p.h>
#include <QSignalSpy>
#include <glib.h>
#include <gio/gio.h>
#include <algorithm>
#include <ctime>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

Fm::FilePath pathOf(const std::string& name) {
    return Fm::FilePath::fromLocalPath(("/w45/folder/" + name).c_str());
}
std::string nameOf(const Fm::FilePath& p) {
    return p.baseName().get();
}

double threadCpuMs() {
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

// ---- the OLD logic (patch-less Fm::Folder::eventFileAdded/Changed/Deleted + the deletion loop), verbatim on std::vector ------------------------
struct OldQueues {
    Fm::FilePathList add, upd, del;
    bool queued = false;  // stands for queueUpdate()
    static bool has(const Fm::FilePathList& v, const Fm::FilePath& p) { return std::find(v.cbegin(), v.cend(), p) != v.cend(); }
    bool added(const Fm::FilePath& path) {
        bool added = true;
        if(has(del, path)) {
            del.erase(std::remove(del.begin(), del.end(), path), del.cend());
            if(!has(upd, path)) upd.push_back(path);
        }
        else if(!has(add, path)) add.push_back(path);
        else added = false;
        if(added) queued = true;
        return added;
    }
    bool changed(const Fm::FilePath& path) {
        bool added;
        if(!has(upd, path) && !has(add, path)) { upd.push_back(path); added = true; queued = true; }
        else added = false;
        return added;
    }
    void deleted(const Fm::FilePath& path) {
        bool deleted = true;
        if(!has(del, path)) {
            del.push_back(path);
            upd.erase(std::remove(upd.begin(), upd.end(), path), upd.cend());
        }
        else deleted = false;
        if(deleted) queued = true;
    }
    // processPendingChanges(): the info job gets add + upd, both emptied; deleted names that the folder knows leave the queue, the others stay
    Fm::FilePathList process(const std::set<std::string>& known) {
        Fm::FilePathList job;
        if(!upd.empty() || !add.empty()) {
            job.insert(job.end(), add.cbegin(), add.cend());
            job.insert(job.end(), upd.cbegin(), upd.cend());
            upd.clear();
            add.clear();
        }
        auto it = del.begin();
        while(it != del.end()) {
            if(known.count(nameOf(*it))) it = del.erase(it); else ++it;
        }
        return job;
    }
};

// ---- the same, on the new queues, exactly as folder.cpp does it ------------------------------------------------------------------------------
struct NewQueues {
    Fm::PathQueue add, upd, del;
    bool queued = false;
    bool added(const Fm::FilePath& path) {
        bool added = true;
        if(del.erase(path)) upd.append(path);
        else if(!add.append(path)) added = false;
        if(added) queued = true;
        return added;
    }
    bool changed(const Fm::FilePath& path) {
        bool added;
        if(!upd.contains(path) && !add.contains(path)) { upd.append(path); added = true; queued = true; }
        else added = false;
        return added;
    }
    void deleted(const Fm::FilePath& path) {
        bool deleted = true;
        if(del.append(path)) upd.erase(path);
        else deleted = false;
        if(deleted) queued = true;
    }
    Fm::FilePathList process(const std::set<std::string>& known) {
        Fm::FilePathList job;
        if(!upd.empty() || !add.empty()) {
            job.reserve(add.size() + upd.size());
            job.insert(job.end(), add.cbegin(), add.cend());
            job.insert(job.end(), upd.cbegin(), upd.cend());
            upd.clear();
            add.clear();
        }
        auto it = del.begin();
        while(it != del.end()) {
            if(known.count(nameOf(*it))) it = del.erase(it); else ++it;
        }
        return job;
    }
};

std::vector<std::string> names(const Fm::FilePathList& v) {
    std::vector<std::string> out;
    for(const auto& p : v) out.push_back(nameOf(p));
    return out;
}
std::vector<std::string> names(const Fm::PathQueue& q) {
    std::vector<std::string> out;
    for(const auto& p : q) out.push_back(nameOf(p));
    return out;
}

using Info = std::shared_ptr<const Fm::FileInfo>;

Info makeInfo(const std::string& name, const std::string& dir = "/w45") {
    Fm::GFileInfoPtr gi{g_file_info_new(), false};
    g_file_info_set_name(gi.get(), name.c_str());
    g_file_info_set_display_name(gi.get(), name.c_str());
    g_file_info_set_file_type(gi.get(), G_FILE_TYPE_REGULAR);
    g_file_info_set_size(gi.get(), 1);
    return std::make_shared<Fm::FileInfo>(gi, Fm::FilePath::fromLocalPath((dir + "/" + name).c_str()), Fm::FilePath::fromLocalPath(dir.c_str()));
}

// the protected slots, public for the test
class TestModel : public Fm::FolderModel {
public:
    using Fm::FolderModel::onFilesAdded;
    using Fm::FolderModel::onFilesRemoved;
};

std::vector<std::string> namesOf(const Fm::FolderModel& m) {
    std::vector<std::string> out;
    for(int r = 0; r < m.rowCount(); ++r) out.push_back(m.fileInfoFromIndex(m.index(r, 0))->name());
    return out;
}

}  // namespace

class FolderEventsTest : public QObject {
    Q_OBJECT
    std::unique_ptr<Fm::LibFmQt> libfm_;

    // the model's names and sizes, and the directory's
    static QMap<QString, qint64> modelContent(const Fm::FolderModel& m) {
        QMap<QString, qint64> out;
        for(int r = 0; r < m.rowCount(); ++r) {
            const auto info = m.fileInfoFromIndex(m.index(r, 0));
            if(info) out.insert(QString::fromStdString(info->name()), qint64(info->size()));
        }
        return out;
    }
    static QMap<QString, qint64> diskContent(const QString& dir) {
        QMap<QString, qint64> out;
        const auto list = QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for(const QFileInfo& fi : list) out.insert(fi.fileName(), fi.isDir() ? qint64(fi.size()) : fi.size());
        return out;
    }
    static bool sameDirsAndFiles(const QMap<QString, qint64>& model, const QMap<QString, qint64>& disk, const QString& dir) {
        if(model.keys() != disk.keys()) return false;
        for(auto it = disk.cbegin(); it != disk.cend(); ++it) {
            if(QFileInfo(dir + u"/"_s + it.key()).isDir()) continue;   // a folder's size is not kept in step by the monitor
            if(model.value(it.key()) != it.value()) return false;
        }
        return true;
    }

private Q_SLOTS:
    void initTestCase() { libfm_ = std::make_unique<Fm::LibFmQt>(); }
    void cleanupTestCase() { libfm_.reset(); }

    // ---- 1. the queue logic ---------------------------------------------------------------------------------------------------------------------
    void pathQueueIsTheOldVectorLogic_data() {
        QTest::addColumn<int>("pool");
        QTest::addColumn<int>("operations");
        QTest::newRow("12 names: every event hits a queued path") << 12 << 120000;
        QTest::newRow("400 names") << 400 << 120000;
        QTest::newRow("3000 names: mostly new paths") << 3000 << 60000;
    }
    void pathQueueIsTheOldVectorLogic() {
        QFETCH(int, pool);
        QFETCH(int, operations);
        std::mt19937 rng(unsigned(pool) * 7919u + 13u);
        OldQueues oldQ;
        NewQueues newQ;
        std::set<std::string> known;  // names the "folder" already lists (what files_ holds)
        auto pick = [&] { return "n" + std::to_string(rng() % unsigned(pool)); };
        for(int i = 0; i < operations; ++i) {
            const std::string name = pick();
            const Fm::FilePath path = pathOf(name);
            const Fm::FilePath same = pathOf(name);  // a DIFFERENT GFile for the same path: equality is by path, not by pointer
            switch(rng() % 10) {
            case 0: case 1: case 2:
                QCOMPARE(newQ.added(path), oldQ.added(same));
                break;
            case 3: case 4:
                QCOMPARE(newQ.changed(path), oldQ.changed(same));
                break;
            case 5: case 6: case 7:
                oldQ.deleted(same);
                newQ.deleted(path);
                break;
            case 8: {  // the folder lists / forgets some names (the info job finished)
                if(rng() % 2) known.insert(name); else known.erase(name);
                break;
            }
            default: {  // processPendingChanges()
                const auto a = names(oldQ.process(known));
                const auto b = names(newQ.process(known));
                QCOMPARE(b, a);
                break;
            }
            }
            if(i % 97 == 0 || pool <= 12) {
                QCOMPARE(names(newQ.add), names(oldQ.add));
                QCOMPARE(names(newQ.upd), names(oldQ.upd));
                QCOMPARE(names(newQ.del), names(oldQ.del));
                QCOMPARE(newQ.queued, oldQ.queued);
            }
        }
        QCOMPARE(names(newQ.add), names(oldQ.add));
        QCOMPARE(names(newQ.upd), names(oldQ.upd));
        QCOMPARE(names(newQ.del), names(oldQ.del));
        // the index and the list agree: contains() == "appears in the list"
        for(int i = 0; i < pool; ++i) {
            const std::string name = "n" + std::to_string(i);
            const auto v = names(oldQ.del);
            QCOMPARE(newQ.del.contains(pathOf(name)), std::find(v.begin(), v.end(), name) != v.end());
        }
    }

    // ---- 2. the real folder ---------------------------------------------------------------------------------------------------------------------
    void folderFollowsRandomSequences_data() {
        QTest::addColumn<int>("seed");
        for(int s = 1; s <= 6; ++s) QTest::newRow(qPrintable(u"seed %1"_s.arg(s))) << s;
    }
    void folderFollowsRandomSequences() {
        QFETCH(int, seed);
        QTemporaryDir tmp(QDir::tempPath() + u"/fev-XXXXXX"_s);
        QVERIFY(tmp.isValid());
        const QString dir = tmp.path();
        std::mt19937 rng(unsigned(seed) * 104729u);
        auto fileName = [&](int i) { return dir + u"/f"_s + QString::number(i); };
        auto write = [&](int i, int size) {
            QFile f(fileName(i));
            if(f.open(QIODevice::WriteOnly | QIODevice::Append)) f.write(QByteArray(size, 'x'));
        };
        for(int i = 0; i < 40; ++i) write(i, 10 + i);

        auto folder = Fm::Folder::fromPath(Fm::FilePath::fromLocalPath(dir.toUtf8().constData()));
        Fm::FolderModel model;
        model.setFolder(folder);
        QTRY_VERIFY_WITH_TIMEOUT(folder->isLoaded(), 20000);
        QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 40, 20000);

        for(int round = 0; round < 6; ++round) {
            // a burst by this process: events pile up in the monitor before the folder's timer runs
            for(int k = 0; k < 150; ++k) {
                const int i = int(rng() % 200);
                switch(rng() % 7) {
                case 0: case 1: write(i, int(1 + rng() % 50)); break;                       // create or append (modify)
                case 2: QFile::remove(fileName(i)); break;                                    // delete
                case 3: QFile::rename(fileName(i), fileName(int(rng() % 200))); break;        // rename (over an existing one too)
                case 4: QFile::remove(fileName(i)); write(i, int(5 + rng() % 90)); break;     // replace: delete + create of one name
                case 5: QDir().mkdir(fileName(i)); break;                                     // a folder
                default: QDir().rmdir(fileName(i)); QFile::remove(fileName(i)); break;        // remove it again / a file
                }
            }
            if(round % 2) {  // the same by ANOTHER process
                QProcess p;
                p.start(u"sh"_s, {u"-c"_s, u"cd '%1' && for i in $(seq 200 260); do echo $i > n$i; done; rm -f n2[0-9][0-9]; for i in $(seq 261 280); do echo $i > m$i; mv m$i m$i.x; done"_s.arg(dir)});
                QVERIFY(p.waitForFinished(20000));
            }
            const auto want = diskContent(dir);
            QTRY_VERIFY2_WITH_TIMEOUT(sameDirsAndFiles(modelContent(model), diskContent(dir), dir),
                                      qPrintable(u"round %1: the model does not follow the directory (%2 vs %3 entries)"_s.arg(round).arg(modelContent(model).size()).arg(diskContent(dir).size())), 30000);
            Q_UNUSED(want);
            // no row twice
            QSet<QString> seen;
            for(int r = 0; r < model.rowCount(); ++r) {
                const auto info = model.fileInfoFromIndex(model.index(r, 0));
                QVERIFY(info);
                QVERIFY2(!seen.contains(QString::fromStdString(info->name())), qPrintable(u"row twice: "_s + QString::fromStdString(info->name())));
                seen.insert(QString::fromStdString(info->name()));
            }
        }
    }

    // ---- 3. the CPU cost of a burst -------------------------------------------------------------------------------------------------------------
    // Main-thread CPU until the model shows every new file (Fm::Folder + Fm::FolderModel, no view), Debug libfm-qt (-O0), this machine loaded by other
    // agents (load 6-13 on 12 cores). Measured with this very test, 3 runs each:
    //                       1 000 files    10 000 files
    //   without the patch    25-35 ms       2.6-3.6 s     (quadratic: std::find over three vectors per event; in the real app 4.7-5.4 s)
    //   with the patch        6-14 ms       0.08-0.10 s   (what is left is the model appending the rows)
    // The limit for 10 000 files is 0.7 s: ~7x the value with the patch (a loaded machine inflates CPU time too: cache misses, SMT siblings) and ~3.7x BELOW
    // the value without it; the 1 000-file row (0.25 s) only guards the linear part. CPU time, never wall time.
    void burstCostsLittleMainThreadCpu_data() {
        QTest::addColumn<int>("files");
        QTest::addColumn<double>("limitMs");
        QTest::newRow("1000") << 1000 << 250.0;
        QTest::newRow("10000") << 10000 << 700.0;
    }
    void burstCostsLittleMainThreadCpu() {
        QFETCH(int, files);
        QFETCH(double, limitMs);
        QTemporaryDir tmp(QDir::tempPath() + u"/fev-XXXXXX"_s);
        QVERIFY(tmp.isValid());
        const QString dir = tmp.path();
        {
            QProcess p;
            p.start(u"sh"_s, {u"-c"_s, u"cd '%1' && seq -f 'f%06g.txt' 1 2000 | xargs touch"_s.arg(dir)});
            QVERIFY(p.waitForFinished(60000));
        }
        auto folder = Fm::Folder::fromPath(Fm::FilePath::fromLocalPath(dir.toUtf8().constData()));
        Fm::FolderModel model;
        model.setFolder(folder);
        QTRY_VERIFY_WITH_TIMEOUT(folder->isLoaded(), 30000);
        QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 2000, 30000);
        QTest::qWait(300);  // let the monitor settle

        QProcess burst;
        const double c0 = threadCpuMs();
        QElapsedTimer wall;
        wall.start();
        burst.start(u"sh"_s, {u"-c"_s, u"cd '%1' && seq -f 'g%06g.txt' 1 %2 | xargs touch"_s.arg(dir).arg(files)});
        QVERIFY(burst.waitForStarted());
        QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 2000 + files, 120000);
        const double cpu = threadCpuMs() - c0;
        qInfo().nospace() << files << " files created by another process: main-thread CPU " << int(cpu) << " ms (limit " << int(limitMs) << "), wall " << wall.elapsed() << " ms";
        burst.waitForFinished(60000);
        QVERIFY2(cpu < limitMs, qPrintable(u"%1 files: %2 ms of main-thread CPU (limit %3): the burst is quadratic again"_s.arg(files).arg(int(cpu)).arg(int(limitMs))));
        // and every file is there once
        QCOMPARE(modelContent(model).size(), 2000 + files);
    }

    // ---- 4. FolderModel::onFilesRemoved, a batch ----------------------------------------------------------------------------------------------------
    // The oracle is the old loop on a plain vector: for every name in the list the FIRST row that shows it goes (a name that is not shown is ignored).
    void batchRemovalIsTheSameAsOneByOne_data() {
        QTest::addColumn<int>("pool");
        QTest::addColumn<bool>("duplicateNames");
        QTest::newRow("unique names") << 400 << false;
        QTest::newRow("a name may be shown twice (virtual folder)") << 60 << true;
    }
    void batchRemovalIsTheSameAsOneByOne() {
        QFETCH(int, pool);
        QFETCH(bool, duplicateNames);
        std::mt19937 rng(unsigned(pool) + 5u);
        TestModel model;
        std::vector<std::string> oracle;     // names, row by row
        std::vector<std::string> replay;     // the model's rows as the rowsAboutToBeRemoved signals say they go
        int serial = 0;
        auto addSome = [&](int n) {
            Fm::FileInfoList list;
            for(int i = 0; i < n; ++i) {
                std::string name = duplicateNames ? "d" + std::to_string(rng() % unsigned(pool)) : "u" + std::to_string(serial++);
                list.push_back(makeInfo(name, "/w45/" + std::to_string(i % 3)));
                oracle.push_back(name);
                replay.push_back(name);
            }
            model.onFilesAdded(list);
        };
        QObject::connect(&model, &QAbstractItemModel::rowsAboutToBeRemoved, &model, [&](const QModelIndex&, int first, int last) {
            QVERIFY(first >= 0 && last >= first && last < int(replay.size()));
            replay.erase(replay.begin() + first, replay.begin() + last + 1);
        });
        addSome(pool);
        for(int round = 0; round < 60; ++round) {
            Fm::FileInfoList victims;
            const int n = int(rng() % 120);
            for(int i = 0; i < n; ++i) {
                std::string name;
                if(oracle.empty() || rng() % 10 == 0) name = "never-shown-" + std::to_string(rng() % 7);
                else name = oracle[rng() % oracle.size()];
                victims.push_back(makeInfo(name, "/w45/9"));
            }
            for(const auto& v : victims) {   // the one-by-one loop
                auto it = std::find(oracle.begin(), oracle.end(), v->name());
                if(it != oracle.end()) oracle.erase(it);
            }
            model.onFilesRemoved(victims);
            QCOMPARE(namesOf(model), oracle);
            QCOMPARE(replay, oracle);
            if(round % 3 == 0) addSome(int(rng() % 80));
        }
    }
    void aContiguousBatchIsOneBlock() {
        TestModel model;
        Fm::FileInfoList all, gone;
        for(int i = 0; i < 3000; ++i) {
            all.push_back(makeInfo("c" + std::to_string(i)));
            if(i >= 1000 && i < 2500) gone.push_back(all.back());
        }
        model.onFilesAdded(all);
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);
        model.onFilesRemoved(gone);
        QCOMPARE(model.rowCount(), 1500);
        QCOMPARE(removed.count(), 1);
        QCOMPARE(removed.at(0).at(1).toInt(), 1000);
        QCOMPARE(removed.at(0).at(2).toInt(), 2499);
    }

    // The same for deleting: another process removes N of the files; main-thread CPU until the model has dropped them. Debug library, loaded machine,
    // this very test (no view), 2 runs each:   3 000 deleted     10 000 deleted
    //   one by one (before 0009)                0.87-1.1 s        9.2-9.7 s    (a linear name search + an erase from the middle + one signal PER file)
    //   in blocks (0009)                        20-30 ms          84-94 ms
    // Limits: 0.2 s and 0.8 s: ~8-10x the value with the patch, ~4-11x below the value without it.
    void deleteBurstCostsLittleMainThreadCpu_data() {
        QTest::addColumn<int>("files");
        QTest::addColumn<double>("limitMs");
        QTest::newRow("3000") << 3000 << 200.0;
        QTest::newRow("10000") << 10000 << 800.0;
    }
    void deleteBurstCostsLittleMainThreadCpu() {
        QFETCH(int, files);
        QFETCH(double, limitMs);
        QTemporaryDir tmp(QDir::tempPath() + u"/fev-XXXXXX"_s);
        QVERIFY(tmp.isValid());
        const QString dir = tmp.path();
        {
            QProcess p;
            p.start(u"sh"_s, {u"-c"_s, u"cd '%1' && seq -f 'f%06g.txt' 1 2000 | xargs touch && seq -f 'g%06g.txt' 1 %2 | xargs touch"_s.arg(dir).arg(files)});
            QVERIFY(p.waitForFinished(120000));
        }
        auto folder = Fm::Folder::fromPath(Fm::FilePath::fromLocalPath(dir.toUtf8().constData()));
        Fm::FolderModel model;
        model.setFolder(folder);
        QTRY_VERIFY_WITH_TIMEOUT(folder->isLoaded(), 60000);
        QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 2000 + files, 60000);
        QTest::qWait(300);

        QProcess burst;
        const double c0 = threadCpuMs();
        burst.start(u"sh"_s, {u"-c"_s, u"cd '%1' && seq -f 'g%06g.txt' 1 %2 | xargs rm"_s.arg(dir).arg(files)});
        QVERIFY(burst.waitForStarted());
        QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 2000, 120000);
        const double cpu = threadCpuMs() - c0;
        qInfo().nospace() << files << " files deleted by another process: main-thread CPU " << int(cpu) << " ms (limit " << int(limitMs) << ")";
        burst.waitForFinished(60000);
        QVERIFY2(cpu < limitMs, qPrintable(u"%1 deleted files: %2 ms of main-thread CPU (limit %3): the removal is quadratic again"_s.arg(files).arg(int(cpu)).arg(int(limitMs))));
        QCOMPARE(modelContent(model).size(), 2000);
    }
};

QTEST_MAIN(FolderEventsTest)
#include "tst_folderevents.moc"
