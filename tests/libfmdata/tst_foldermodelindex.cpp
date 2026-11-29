// SPDX-License-Identifier: GPL-2.0-or-later
// w28 (B1, patches/libfm-qt/0006): Fm::FolderModel::findItemByFileInfo() answers from a hash index. Whatever happens to the list -- files added,
// removed (by name, which with duplicate names removes the FIRST one), replaced by a rename/refresh, the list emptied, the same FileInfo shown twice --
// the answer must stay what the linear scan answers: the first row whose info IS that pointer, nothing for a pointer that is not shown.
// The oracle is a plain std::vector mirror of the model's list searched linearly; every mutation goes through the model's real slots.
#include <QtTest>
#include <QApplication>
#include <QImage>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/libfmqt.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/gioptrs.h>
#include <glib.h>
#include <gio/gio.h>
#include <random>
#include <memory>
#include <vector>

using Info = std::shared_ptr<const Fm::FileInfo>;

namespace {
Info makeInfo(const QString& name) {
    Fm::GFileInfoPtr gi{g_file_info_new(), false};
    g_file_info_set_name(gi.get(), name.toUtf8().constData());
    g_file_info_set_display_name(gi.get(), name.toUtf8().constData());
    g_file_info_set_file_type(gi.get(), G_FILE_TYPE_REGULAR);
    g_file_info_set_size(gi.get(), 1);
    return std::make_shared<Fm::FileInfo>(gi, Fm::FilePath::fromLocalPath((QStringLiteral("/w28/") + name).toUtf8().constData()), Fm::FilePath::fromLocalPath("/w28"));
}

// the protected slots and the protected lookup, public for the test
class TestModel : public Fm::FolderModel {
public:
    using Fm::FolderModel::onFilesAdded;
    using Fm::FolderModel::onFilesChanged;
    using Fm::FolderModel::onFilesRemoved;
    using Fm::FolderModel::onStartLoading;
    using Fm::FolderModel::onThumbnailLoaded;
    int rowOf(const Fm::FileInfo* info) {
        int row = -12345;
        findItemByFileInfo(info, &row);
        return row == -12345 ? -1 : row;
    }
};

class Mirror {   // what the model's `items` hold, row by row
public:
    std::vector<Info> rows;
    int firstRowOf(const Fm::FileInfo* p) const {
        for(size_t i = 0; i < rows.size(); ++i) if(rows[i].get() == p) return int(i);
        return -1;
    }
    int firstRowNamed(const std::string& name) const {
        for(size_t i = 0; i < rows.size(); ++i) if(rows[i]->name() == name) return int(i);
        return -1;
    }
};
}  // namespace

class FolderModelIndexTest : public QObject {
    Q_OBJECT
    std::unique_ptr<Fm::LibFmQt> libfm_;

    static void add(TestModel& m, Mirror& mirror, const std::vector<Info>& infos) {
        Fm::FileInfoList list;
        for(const Info& i : infos) { list.push_back(i); mirror.rows.push_back(i); }
        m.onFilesAdded(list);
    }
    static void removeByName(TestModel& m, Mirror& mirror, const Info& victim) {
        Fm::FileInfoList list;
        list.push_back(victim);
        const int row = mirror.firstRowNamed(victim->name());   // libfm removes the FIRST item with that name
        m.onFilesRemoved(list);
        if(row >= 0) mirror.rows.erase(mirror.rows.begin() + row);
    }
    static void replace(TestModel& m, Mirror& mirror, const Info& oldInfo, const Info& newInfo) {
        std::vector<Fm::FileInfoPair> changes;
        changes.emplace_back(oldInfo, newInfo);
        const int row = mirror.firstRowOf(oldInfo.get());
        m.onFilesChanged(changes);
        if(row >= 0) mirror.rows[row] = newInfo;
    }
    static void verify(TestModel& m, const Mirror& mirror, const std::vector<Info>& strangers, bool all) {
        QCOMPARE(m.rowCount(), int(mirror.rows.size()));
        if(all) {
            for(size_t i = 0; i < mirror.rows.size(); ++i) QCOMPARE(m.rowOf(mirror.rows[i].get()), mirror.firstRowOf(mirror.rows[i].get()));
        }
        for(const Info& s : strangers) QCOMPARE(m.rowOf(s.get()), mirror.firstRowOf(s.get()));
    }

private Q_SLOTS:
    void initTestCase() { libfm_ = std::make_unique<Fm::LibFmQt>(); }
    void cleanupTestCase() { libfm_.reset(); }

    void randomMutationsAgreeWithTheLinearScan_data() {
        QTest::addColumn<bool>("sameInfoTwice");
        QTest::addColumn<int>("operations");
        QTest::newRow("distinct infos, 100000 operations") << false << 100000;
        QTest::newRow("the same FileInfo may be shown twice") << true << 20000;
    }
    void randomMutationsAgreeWithTheLinearScan() {
        QFETCH(bool, sameInfoTwice);
        QFETCH(int, operations);
        TestModel model;
        Mirror mirror;
        std::mt19937 rng(sameInfoTwice ? 7u : 20260129u);
        const auto roll = [&](int n) { return int(rng() % unsigned(n)); };
        // a SMALL pool of names: duplicates are the norm (search results, trash, network folders list the same name more than once)
        const auto nameFor = [&] { return QStringLiteral("name-%1.txt").arg(roll(40)); };
        std::vector<Info> gone;   // pointers that were shown once and are not any more (plus never shown ones): the lookups of strangers
        const auto keepGone = [&](const Info& i) { gone.push_back(i); if(gone.size() > 64) gone.erase(gone.begin()); };
        for(int op = 0; op < operations; ++op) {
            const int what = roll(100);
            if(what < 34 || mirror.rows.size() < 3) {            // files appear
                std::vector<Info> batch;
                const int n = 1 + roll(sameInfoTwice ? 3 : 6);
                for(int i = 0; i < n; ++i) {
                    if(sameInfoTwice && !mirror.rows.empty() && roll(5) == 0) batch.push_back(mirror.rows[roll(int(mirror.rows.size()))]);   // the very same FileInfo again
                    else batch.push_back(makeInfo(nameFor()));
                }
                add(model, mirror, batch);
            }
            else if(what < 62) {                                  // a file goes away (by name: the first one of that name)
                const Info victim = roll(4) == 0 ? makeInfo(nameFor()) : mirror.rows[roll(int(mirror.rows.size()))];
                const int row = mirror.firstRowNamed(victim->name());
                if(row >= 0) keepGone(mirror.rows[row]);
                removeByName(model, mirror, victim);
            }
            else if(what < 92) {                                  // a rename / refresh: the info of a row is replaced by a new one
                const Info old = roll(10) == 0 ? makeInfo(nameFor()) : mirror.rows[roll(int(mirror.rows.size()))];   // sometimes an info that is not shown
                const Info fresh = roll(6) == 0 && !mirror.rows.empty() ? mirror.rows[roll(int(mirror.rows.size()))] : makeInfo(nameFor());   // (rarely one that is shown already)
                if(sameInfoTwice || mirror.firstRowOf(fresh.get()) < 0) {
                    const int row = mirror.firstRowOf(old.get());
                    if(row >= 0) keepGone(old);
                    replace(model, mirror, old, fresh);
                }
            }
            else if(what < 93 && roll(3) == 0) {                  // the folder is reloaded: everything goes
                for(const Info& i : mirror.rows) keepGone(i);
                model.onStartLoading();
                mirror.rows.clear();
            }
            else {                                                // a thumbnail arrives: only a shown info is found
                const Info who = roll(3) == 0 ? (gone.empty() ? makeInfo(nameFor()) : gone[roll(int(gone.size()))]) : mirror.rows[roll(int(mirror.rows.size()))];
                QSignalSpy spy(&model, &Fm::FolderModel::thumbnailLoaded);
                QImage image(4, 4, QImage::Format_ARGB32);
                image.fill(Qt::red);
                model.onThumbnailLoaded(who, 32, image);
                const int row = mirror.firstRowOf(who.get());
                QCOMPARE(spy.count(), row >= 0 ? 1 : 0);
                if(row >= 0) QCOMPARE(spy.at(0).at(0).value<QModelIndex>().row(), row);
            }
            // a few lookups after every operation, everything now and then
            std::vector<Info> probe;
            for(int k = 0; k < 3 && !gone.empty(); ++k) probe.push_back(gone[roll(int(gone.size()))]);
            for(int k = 0; k < 3 && !mirror.rows.empty(); ++k) probe.push_back(mirror.rows[roll(int(mirror.rows.size()))]);
            verify(model, mirror, probe, op % 997 == 0);
            if(QTest::currentTestFailed()) { qWarning("failed at operation %d (%zu rows)", op, mirror.rows.size()); return; }
        }
        verify(model, mirror, gone, true);
    }

    void aBigFolderAnswersThumbnailsWithoutScanningTheList() {
        TestModel model;
        Mirror mirror;
        std::vector<Info> all;
        for(int i = 0; i < 50000; ++i) all.push_back(makeInfo(QStringLiteral("file-%1.png").arg(i, 6, 10, QLatin1Char('0'))));
        add(model, mirror, all);
        QCOMPARE(model.rowCount(), 50000);
        QImage image(4, 4, QImage::Format_ARGB32);
        image.fill(Qt::blue);
        std::mt19937 rng(1);
        QSignalSpy spy(&model, &Fm::FolderModel::thumbnailLoaded);
        QElapsedTimer clock;
        clock.start();
        for(int i = 0; i < 10000; ++i) model.onThumbnailLoaded(all[rng() % all.size()], 32, image);
        const qint64 ms = clock.elapsed();
        qInfo("10 000 thumbnails delivered to a 50 000-row model: %lld ms", (long long)ms);
        QCOMPARE(spy.count(), 10000);
        QVERIFY2(ms < 700, qPrintable(QStringLiteral("%1 ms: the lookup scans the list").arg(ms)));
        // after a removal (rows move up) the answers are still right and cheap
        removeByName(model, mirror, all[100]);
        QCOMPARE(model.rowOf(all[101].get()), 100);
        QCOMPARE(model.rowOf(all[100].get()), -1);
        clock.restart();
        for(int i = 0; i < 10000; ++i) model.onThumbnailLoaded(all[1000 + int(rng() % 40000)], 32, image);
        QVERIFY2(clock.elapsed() < 700, qPrintable(QString::number(clock.elapsed())));
    }
};

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    FolderModelIndexTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_foldermodelindex.moc"
