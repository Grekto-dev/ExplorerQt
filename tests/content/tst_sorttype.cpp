// SPDX-License-Identifier: GPL-2.0-or-later
// Debug 6 (QA2 F1): "Classificar > Tipo" orders by the TEXT the Type column shows (explorerTypeText), as Explorer does, not by the description of
// the MIME type that libfm compares; same-type items fall back to the name; folders-first / hidden-last keep their meaning in both directions;
// a 20 000-row sort costs no more than twice what the MIME-description sort cost (thread CPU, best of 3).
#include "application.h"
#include "explorercontent.h"
#include "settings.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <libfm-qt6/core/folder.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QCollator>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <time.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
double threadCpuMs() {
    timespec ts;
    ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

struct Entry {
    QString name;
    bool dir = false, hidden = false;
};

// the reference: written from the contract ("the order of the shown text, then of the name"), without the proxy's code
QStringList expected(const QList<Entry>& entries, Qt::SortOrder order, bool folderFirst, bool hiddenLast) {
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    const bool asc = order == Qt::AscendingOrder;
    QList<Entry> list = entries;
    std::sort(list.begin(), list.end(), [&](const Entry& a, const Entry& b) {
        if(folderFirst && a.dir != b.dir) return a.dir;                // folders stay first in both directions
        if(hiddenLast && a.hidden != b.hidden) return b.hidden;        // hidden stay last in both directions
        int c = collator.compare(explorerTypeText(a.name, a.dir), explorerTypeText(b.name, b.dir));
        if(c == 0) c = collator.compare(a.name, b.name);
        return asc ? c < 0 : c > 0;
    });
    QStringList names;
    for(const Entry& e : list) names << e.name;
    return names;
}
}   // namespace

class SortTypeTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_{u"/dev/shm/st-XXXXXX"_s};
    QTemporaryDir bigDir_{u"/dev/shm/st-XXXXXX"_s};

    static std::shared_ptr<Fm::Folder> load(const QString& path, Fm::FolderModel& model) {
        auto folder = Fm::Folder::fromPath(Fm::FilePath::fromLocalPath(path.toLocal8Bit().constData()));
        model.setFolder(folder);
        return folder;
    }
    static QStringList namesOf(const QAbstractItemModel& proxy) {
        QStringList names;
        for(int row = 0; row < proxy.rowCount(); ++row) names << proxy.index(row, 0).data(Qt::EditRole).toString();
        return names;
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(dir_.isValid() && bigDir_.isValid()); }

    void sortingByTypeFollowsTheShownTextInBothDirections_data() {
        QTest::addColumn<bool>("folderFirst");
        QTest::addColumn<bool>("hiddenLast");
        QTest::newRow("folders first") << true << false;
        QTest::newRow("folders first, hidden last") << true << true;
        QTest::newRow("mixed") << false << false;
        QTest::newRow("mixed, hidden last") << false << true;
    }
    void sortingByTypeFollowsTheShownTextInBothDirections() {
        QFETCH(bool, folderFirst);
        QFETCH(bool, hiddenLast);
        // the report's folder (txt, doc, md, zip) plus the cases of the type table: upper case, no suffix, trailing dot, dotted names, UTF-8, folders, hidden
        QList<Entry> entries;
        for(const QString& n : {u"a.txt"_s, u"b.doc"_s, u"c.md"_s, u"d.zip"_s, u"e.ZIP"_s, u"f.Zip"_s, u"g.TXT"_s, u"h"_s, u"i."_s, u"j.tar.gz"_s,
                                u"k.png"_s, u"l.mp3"_s, u"m.docx"_s, u"n.py"_s, u"o.çã"_s, u"p v2.txt"_s, u"q10.txt"_s, u"q9.txt"_s, u"r.csv"_s, u".s.zip"_s,
                                u".t"_s, u"u.md"_s, u"v.doc"_s, u"w.xlsx"_s}) {
            entries.append({n, false, n.startsWith(u'.')});
        }
        for(const QString& n : {u"pasta1"_s, u"Pasta2"_s, u"pasta10"_s, u".oculta"_s}) entries.append({n, true, n.startsWith(u'.')});
        const QString root = dir_.path() + u"/f"_s + QString::number(int(folderFirst)) + QString::number(int(hiddenLast));
        QVERIFY(QDir().mkpath(root));
        for(const Entry& e : entries) {
            if(e.dir) QVERIFY(QDir().mkpath(root + u'/' + e.name));
            else { QFile f(root + u'/' + e.name); QVERIFY(f.open(QIODevice::WriteOnly)); }
        }
        Fm::FolderModel model;
        const auto folder = load(root, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        proxy.setShowHidden(true);
        proxy.setFolderFirst(folderFirst);
        proxy.setHiddenLast(hiddenLast);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), int(entries.size()), 10000);
        for(const Qt::SortOrder order : {Qt::AscendingOrder, Qt::DescendingOrder}) {
            proxy.sort(Fm::FolderModel::ColumnFileType, order);
            const QStringList got = namesOf(proxy), want = expected(entries, order, folderFirst, hiddenLast);
            QVERIFY2(got == want, qPrintable(u"order %1\n got: %2\nwant: %3"_s.arg(int(order)).arg(got.join(u' ')).arg(want.join(u' '))));
        }
        // the shown cell of each row agrees with the label the order used (the column and the order cannot drift apart again)
        proxy.sort(Fm::FolderModel::ColumnFileType, Qt::AscendingOrder);
        QCollator collator;
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        for(int row = 1; row < proxy.rowCount(); ++row) {
            const QString a = proxy.index(row - 1, Fm::FolderModel::ColumnFileType).data().toString();
            const QString b = proxy.index(row, Fm::FolderModel::ColumnFileType).data().toString();
            const bool sameGroup = !folderFirst || (a == explorerTypeText(u"x"_s, true)) == (b == explorerTypeText(u"x"_s, true));
            if(sameGroup && !hiddenLast) QVERIFY2(collator.compare(a, b) <= 0, qPrintable(u"row %1: '%2' then '%3'"_s.arg(row).arg(a, b)));
        }
    }

    void theReportsFolderIsInTheOrderOfTheTexts() {
        const QString root = dir_.path() + u"/report"_s;
        QVERIFY(QDir().mkpath(root));
        for(const QString& n : {u"a.txt"_s, u"b.doc"_s, u"c.md"_s, u"d.zip"_s}) { QFile f(root + u'/' + n); QVERIFY(f.open(QIODevice::WriteOnly)); }
        Fm::FolderModel model;
        const auto folder = load(root, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 4, 10000);
        proxy.sort(Fm::FolderModel::ColumnFileType, Qt::AscendingOrder);
        QStringList texts;
        for(int row = 0; row < proxy.rowCount(); ++row) texts << proxy.index(row, Fm::FolderModel::ColumnFileType).data().toString();
        QStringList sorted = texts;
        QCollator collator;
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(sorted.begin(), sorted.end(), [&](const QString& a, const QString& b) { return collator.compare(a, b) < 0; });
        QVERIFY2(texts == sorted, qPrintable(texts.join(u" | "_s)));
    }

    void otherColumnsKeepTheirOrder() {
        // Name / Size / Date still go through the base class: a 3-file folder sorted by size
        const QString root = dir_.path() + u"/size"_s;
        QVERIFY(QDir().mkpath(root));
        for(const auto& [n, size] : {std::pair{u"big.txt"_s, 300}, std::pair{u"small.zip"_s, 1}, std::pair{u"mid.doc"_s, 20}}) {
            QFile f(root + u'/' + n); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(size, 'x'));
        }
        Fm::FolderModel model;
        const auto folder = load(root, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 3, 10000);
        proxy.sort(Fm::FolderModel::ColumnFileSize, Qt::AscendingOrder);
        QCOMPARE(namesOf(proxy), (QStringList{u"small.zip"_s, u"mid.doc"_s, u"big.txt"_s}));
        proxy.sort(Fm::FolderModel::ColumnFileName, Qt::DescendingOrder);
        QCOMPARE(namesOf(proxy), (QStringList{u"small.zip"_s, u"mid.doc"_s, u"big.txt"_s}));
    }

    void aBigFolderSortsInNoMoreThanTwiceTheTimeOfTheMimeDescriptionSort() {
        constexpr int kCount = 20000;
        const QStringList suffixes{u"txt"_s, u"doc"_s, u"md"_s, u"zip"_s, u"png"_s, u"mp3"_s, u"docx"_s, u"py"_s, u"csv"_s, u""_s, u"TXT"_s, u"gz"_s};
        for(int i = 0; i < kCount; ++i) {
            const QString suffix = suffixes.at(i % suffixes.size());
            QFile f(bigDir_.path() + u"/f"_s + QString::number(i) + (suffix.isEmpty() ? QString() : u'.' + suffix));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        Fm::FolderModel model;
        const auto folder = load(bigDir_.path(), model);
        Fm::ProxyFolderModel reference;      // the base class: compares the MIME description (what the app did before)
        ExplorerFolderProxy proxy;
        reference.setSourceModel(&model);
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), kCount, 60000);
        QCOMPARE(reference.rowCount(), kCount);
        const auto best = [&](QSortFilterProxyModel& p) {
            double b = 1e18;
            for(int rep = 0; rep < 3; ++rep) {
                p.sort(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder);   // a different order first: every run really sorts
                const double t0 = threadCpuMs();
                p.sort(Fm::FolderModel::ColumnFileType, Qt::DescendingOrder);
                b = qMin(b, threadCpuMs() - t0);
            }
            return b;
        };
        const double before = best(reference), after = best(proxy);
        qInfo("sort by Type, %d rows: MIME-description sort %.0f ms, text sort %.0f ms (thread CPU, best of 3)", kCount, before, after);
        QVERIFY2(after <= 2.0 * before, qPrintable(u"%1 ms > 2 x %2 ms"_s.arg(after).arg(before)));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"sort-type-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    SortTypeTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_sorttype.moc"
