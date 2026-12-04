// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 49: the "Tipo" column follows the default application of the type, "<label of the type> (<application>)", like the Windows file manager does for
// an application that describes its types (measured: "AVI Video File (VLC)", docs/fidelity/app-file-icons.md). Real GIO, real libfm model, real proxy,
// PRIVATE XDG directories with fake applications and a private mimeapps.list: nothing of the user's profile is read and nothing is ever launched.
#include "application.h"
#include "explorerappicons.h"
#include "explorercontent.h"
#include "explorerdetailspane.h"
#include "settings.h"
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folder.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QTemporaryDir>
#include <time.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QString g_root;

bool writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

QString desktopFile(const QString& name, const QString& icon, const QStringList& mimes) {
    return u"[Desktop Entry]\nType=Application\nName="_s + name + u"\nExec=/bin/true %f\nIcon="_s + icon + u"\nMimeType="_s + mimes.join(u';') + u";\n"_s;
}

QString mimeapps(const QStringList& lines) { return u"[Default Applications]\n"_s + lines.join(u'\n') + u'\n'; }

double threadCpuMs() {
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

const QStringList kBase = {u"text/plain=fake-notepad.desktop"_s, u"video/mp4=fake-player.desktop"_s, u"audio/mpeg=fake-player.desktop"_s,
                           u"image/png=fake-viewer.desktop"_s, u"application/pdf=fake-noicon.desktop"_s,
                           u"inode/directory=fake-notepad.desktop"_s, u"application/x-shellscript=fake-notepad.desktop"_s};
}   // namespace

class AppTypeTest : public QObject {
    Q_OBJECT
    QTemporaryDir files_;
    QString dir_;

    static std::shared_ptr<Fm::Folder> load(const QString& path, Fm::FolderModel& model) {
        auto folder = Fm::Folder::fromPath(Fm::FilePath::fromLocalPath(path.toLocal8Bit().constData()));
        model.setFolder(folder);
        return folder;
    }
    static QModelIndex find(const QAbstractItemModel& m, const QString& name) {
        for(int r = 0; r < m.rowCount(); ++r) if(m.index(r, 0).data(Qt::EditRole).toString() == name) return m.index(r, 0);
        return {};
    }
    static QString typeOf(const QAbstractItemModel& m, const QString& name) {
        const QModelIndex i = find(m, name);
        return i.isValid() ? m.index(i.row(), Fm::FolderModel::ColumnFileType).data(Qt::DisplayRole).toString() : QStringLiteral("<no row>");
    }
    static QStringList order(const QAbstractItemModel& m) {
        QStringList names;
        for(int r = 0; r < m.rowCount(); ++r) names << m.index(r, 0).data(Qt::EditRole).toString();
        return names;
    }
    static void setMimeapps(const QStringList& lines) {   // replaced by rename, as the real writers do
        QSaveFile f(g_root + u"/config/mimeapps.list"_s);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(mimeapps(lines).toUtf8());
        QVERIFY(f.commit());
    }
    static std::shared_ptr<const Fm::FileInfo> infoOf(const QAbstractItemModel& m, const QString& name) {
        return find(m, name).data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>();
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(files_.isValid());
        dir_ = files_.path() + u"/f"_s;
        QVERIFY(QDir().mkpath(dir_ + u"/sub"_s));
        for(const char* n : {"a.txt", "b.mp4", "c.png", "e.mp3", "f.pdf"}) QVERIFY(writeFile(dir_ + u'/' + QString::fromLatin1(n), "x"));
        QVERIFY(writeFile(dir_ + u"/d.zzz9"_s, QByteArray("\x00\x01\x02\x03\xff\xfe", 6)));
        QVERIFY(writeFile(dir_ + u"/run.sh"_s, "#!/bin/sh\nexit 0\n"));
        // two files with NO extension: the label of the type is the same ("File"), only the application tells them apart (content decides the type)
        QVERIFY(writeFile(dir_ + u"/plain"_s, "just some text\n"));
        QVERIFY(writeFile(dir_ + u"/pic"_s, QByteArray("\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR\x00\x00\x00\x01\x00\x00\x00\x01\x08\x06\x00\x00\x00\x1f\x15\xc4\x89", 33)));
        ExplorerAppIcons::setInvalidateDelayMsForTests(400);
        ExplorerAppIcons::setEnabledForTests(true);
        ExplorerAppIcons::resetForTests();
    }

    // RED -> GREEN core: with the feature off (same binary) the column is what it was; on, the label of the type is followed by the application.
    void theTypeColumnFollowsTheDefaultApplication() {
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 10, 10000);

        ExplorerAppIcons::setEnabledForTests(false);   // BEFORE: today's texts
        QCOMPARE(typeOf(proxy, u"a.txt"_s), u"Text Document"_s);
        QCOMPARE(typeOf(proxy, u"b.mp4"_s), u"MP4 File"_s);
        ExplorerAppIcons::setEnabledForTests(true);    // AFTER
        // the first look queues the types; the batch lands by itself and the column is told
        (void)typeOf(proxy, u"a.txt"_s);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"a.txt"_s), u"Text Document (Fake Notepad)"_s, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"b.mp4"_s), u"MP4 File (Fake Player)"_s, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"e.mp3"_s), u"MP3 File (Fake Player)"_s, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"c.png"_s), u"PNG File (Fake Viewer)"_s, 5000);
        // an application whose icon cannot be found still names the type
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"f.pdf"_s), u"PDF File (No Icon App)"_s, 5000);
        // a type with no application, a folder, a script: exactly today's text, even when the private mimeapps.list names an application for them
        QCOMPARE(typeOf(proxy, u"d.zzz9"_s), u"ZZZ9 File"_s);
        QCOMPARE(typeOf(proxy, u"sub"_s), u"File folder"_s);
        QCOMPARE(typeOf(proxy, u"run.sh"_s), u"SH File"_s);
    }

    // The pieces of the format: the pattern the interface already translates, an empty name leaves the label alone.
    void theFormatIsLabelThenApplicationInParentheses() {
        QCOMPARE(explorerTypeTextWithApp(u"AVI File"_s, u"VLC"_s), u"AVI File (VLC)"_s);
        QCOMPARE(explorerTypeTextWithApp(u"AVI File"_s, QString()), u"AVI File"_s);
        QCOMPARE(explorerTypeText(u"x.avi"_s, false), u"AVI File"_s);   // the plain label is untouched
    }

    // The tooltip, the details pane and the other readers of the type show the same text.
    void theTooltipAndTheDetailsPaneFollowToo() {
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 10, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"a.txt"_s), u"Text Document (Fake Notepad)"_s, 5000);
        const QString tip = proxy.data(find(proxy, u"a.txt"_s), Qt::ToolTipRole).toString();
        QVERIFY2(tip.contains(u"Text Document (Fake Notepad)"_s), qPrintable(tip));
        const QString folderTip = proxy.data(find(proxy, u"sub"_s), Qt::ToolTipRole).toString();
        QVERIFY2(!folderTip.contains(u"Fake"_s), qPrintable(folderTip));

        Fm::FileInfoList selection;
        selection.push_back(infoOf(proxy, u"a.txt"_s));
        const auto after = ExplorerDetails::describe(selection, folder->path(), 10, QLocale::c());
        ExplorerAppIcons::setEnabledForTests(false);
        const auto before = ExplorerDetails::describe(selection, folder->path(), 10, QLocale::c());
        ExplorerAppIcons::setEnabledForTests(true);
        QVERIFY(!before.rows.isEmpty() && !after.rows.isEmpty());
        QVERIFY2(!before.rows.first().value.contains(u"Fake"_s), qPrintable(before.rows.first().value));
        QCOMPARE(after.rows.first().value, before.rows.first().value + u" (Fake Notepad)"_s);
        // a folder keeps its row
        Fm::FileInfoList dirs;
        dirs.push_back(infoOf(proxy, u"sub"_s));
        const auto dirContent = ExplorerDetails::describe(dirs, folder->path(), 10, QLocale::c());
        QVERIFY(!dirContent.rows.first().value.contains(u"Fake"_s));
    }

    // Changing the choice from outside (mimeapps.list replaced by rename) changes the TEXT and, in the Tipo order, the ORDER, without F5.
    void changingTheChoiceFromOutsideChangesTheTextAndTheOrder() {
        setMimeapps(kBase);
        QTest::qWait(900);
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 10, 10000);
        proxy.sort(Fm::FolderModel::ColumnFileType, Qt::AscendingOrder);
        (void)typeOf(proxy, u"plain"_s);
        // "plain" (text) and "pic" (a PNG) have the same label, "File": the application decides their order
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"plain"_s), u"File (Fake Notepad)"_s, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"pic"_s), u"File (Fake Viewer)"_s, 5000);
        QStringList names = order(proxy);
        QVERIFY2(names.indexOf(u"plain"_s) < names.indexOf(u"pic"_s), qPrintable(names.join(u','))); // Notepad < Viewer
        // the same sort again with the names already known: the order of the shown texts
        QStringList shown;
        for(int r = 0; r < proxy.rowCount(); ++r)   // folders come first by the rule of the view: the files are what follows the text
            if(proxy.index(r, 0).data(Qt::EditRole).toString() != u"sub"_s) shown << proxy.index(r, Fm::FolderModel::ColumnFileType).data().toString();
        QCollator c; c.setNumericMode(true); c.setCaseSensitivity(Qt::CaseInsensitive);
        for(int r = 1; r < shown.size(); ++r) QVERIFY2(c.compare(shown.at(r - 1), shown.at(r)) <= 0, qPrintable(shown.at(r - 1) + u" | "_s + shown.at(r)));

        QSignalSpy dc(&proxy, &QAbstractItemModel::dataChanged);
        QStringList next = kBase;
        next.replace(0, u"text/plain=fake-zed.desktop"_s);
        setMimeapps(next);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"plain"_s), u"File (Zed Editor)"_s, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"a.txt"_s), u"Text Document (Zed Editor)"_s, 5000);
        QVERIFY(dc.count() >= 1);
        names = order(proxy);
        QVERIFY2(names.indexOf(u"pic"_s) < names.indexOf(u"plain"_s), qPrintable(names.join(u',')));   // the order followed the new text: Viewer < Zed
        // and back (the watcher survived the first replacement)
        setMimeapps(kBase);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"plain"_s), u"File (Fake Notepad)"_s, 5000);
        names = order(proxy);
        QVERIFY2(names.indexOf(u"plain"_s) < names.indexOf(u"pic"_s), qPrintable(names.join(u',')));
        // descending is the exact reverse for the pair
        proxy.sort(Fm::FolderModel::ColumnFileType, Qt::DescendingOrder);
        names = order(proxy);
        QVERIFY2(names.indexOf(u"pic"_s) < names.indexOf(u"plain"_s), qPrintable(names.join(u',')));
    }

    // Removing the application's .desktop file puts the plain text back; installing it again brings the name back.
    void removingTheApplicationGoesBackToTheTextOfToday() {
        setMimeapps(kBase);
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 10, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"c.png"_s), u"PNG File (Fake Viewer)"_s, 5000);
        const QString desktop = g_root + u"/share/applications/fake-viewer.desktop"_s;
        const QByteArray content = [&] { QFile f(desktop); f.open(QIODevice::ReadOnly); return f.readAll(); }();
        QVERIFY(QFile::remove(desktop));
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"c.png"_s), u"PNG File"_s, 5000);
        QVERIFY(writeFile(desktop, content));
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"c.png"_s), u"PNG File (Fake Viewer)"_s, 5000);
    }

    // A rewrite that changes nothing (a burst of writes of the same choice) does not touch the column, nor re-sorts.
    void aRewriteThatChangesNothingLeavesTheColumnAlone() {
        setMimeapps(kBase);
        Fm::FolderModel model;
        const auto folder = load(dir_, model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 10, 10000);
        proxy.sort(Fm::FolderModel::ColumnFileType, Qt::AscendingOrder);
        QTRY_COMPARE_WITH_TIMEOUT(typeOf(proxy, u"a.txt"_s), u"Text Document (Fake Notepad)"_s, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 5000);
        QTest::qWait(800);
        QSignalSpy names(ExplorerAppIcons::notifier(), &ExplorerAppIcons::Notifier::namesChanged);
        QSignalSpy layout(&proxy, &QAbstractItemModel::layoutChanged);
        const int batches = ExplorerAppIcons::batchCountForTests();
        for(int i = 0; i < 4; ++i) {
            setMimeapps(kBase + QStringList{u"# rewrite %1"_s.arg(i)});
            QTest::qWait(60);
        }
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerAppIcons::batchCountForTests() > batches, 5000);   // the refresh DID run ...
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 5000);
        QTest::qWait(300);
        QCOMPARE(names.count(), 0);                                                         // ... and found no new name
        QCOMPARE(layout.count(), 0);
    }

    // The cache is by type, never by file: 50 000 files of 30 extensions resolve at most 30 times for the column too, and sorting them by Tipo costs no more
    // than 5 % over the same sort with the feature off (same binary, thread CPU, best of 3).
    void sortingFiftyThousandByTypeCostsTheSameAndResolvesOncePerType() {
        QTemporaryDir big;
        QVERIFY(big.isValid());
        const QStringList exts = {u"txt"_s, u"mp4"_s, u"png"_s, u"mp3"_s, u"pdf"_s, u"zip"_s, u"html"_s, u"json"_s, u"md"_s, u"csv"_s, u"xml"_s, u"jpg"_s, u"gif"_s, u"svg"_s, u"flac"_s,
                                  u"ogg"_s, u"wav"_s, u"webm"_s, u"mkv"_s, u"avi"_s, u"doc"_s, u"odt"_s, u"ods"_s, u"tar"_s, u"gz"_s, u"7z"_s, u"iso"_s, u"log"_s, u"ini"_s, u"zzz9"_s};
        for(int i = 0; i < 50000; ++i) {
            QFile f(big.path() + u"/n"_s + QString::number(i) + u'.' + exts.at(i % exts.size()));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        }
        setMimeapps(kBase);
        QTest::qWait(900);
        Fm::FolderModel model;
        const auto folder = load(big.path(), model);
        ExplorerFolderProxy proxy;
        proxy.setSourceModel(&model);
        QTRY_COMPARE_WITH_TIMEOUT(proxy.rowCount(), 50000, 120000);
        ExplorerAppIcons::setEnabledForTests(true);
        ExplorerAppIcons::resetForTests();
        const int before = ExplorerAppIcons::resolutionCountForTests();
        proxy.sort(Fm::FolderModel::ColumnFileType, Qt::AscendingOrder);   // asks every type: queues the batch
        (void)proxy.index(0, 0).data();
        QTRY_COMPARE_WITH_TIMEOUT(ExplorerAppIcons::pendingForTests(), 0, 20000);
        QTest::qWait(300);
        const int resolutions = ExplorerAppIcons::resolutionCountForTests() - before;
        qInfo() << "50 000 files sorted by Tipo:" << resolutions << "resolutions," << ExplorerAppIcons::batchCountForTests() << "batches in total";
        QVERIFY2(resolutions <= 30 && resolutions >= 5, qPrintable(u"%1 resolutions"_s.arg(resolutions)));
        QCOMPARE(typeOf(proxy, u"n0.txt"_s), u"Text Document (Fake Notepad)"_s);
        QCOMPARE(typeOf(proxy, u"n3.mp3"_s), u"MP3 File (Fake Player)"_s);

        // the texts of the sort are built once per (type, suffix), never per comparison (50 000 rows ask ~1.6 million times)
        const int builds0 = explorerTypeTextBuildsForTests();
        proxy.sort(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder);
        proxy.sort(Fm::FolderModel::ColumnFileType, Qt::AscendingOrder);
        const int builds = explorerTypeTextBuildsForTests() - builds0;
        qInfo() << "type texts built by one sort of 50 000 rows:" << builds;
        QVERIFY2(builds <= 60, qPrintable(u"%1 texts built"_s.arg(builds)));

        double on = 1e18, off = 1e18;
        for(int round = 0; round < 3; ++round) {
            ExplorerAppIcons::setEnabledForTests(true);
            QTest::qWait(50);
            proxy.sort(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder);   // a different order to start from
            double t = threadCpuMs();
            proxy.sort(Fm::FolderModel::ColumnFileType, Qt::AscendingOrder);
            (void)proxy.index(0, 0).data();
            on = qMin(on, threadCpuMs() - t);
            ExplorerAppIcons::setEnabledForTests(false);
            proxy.sort(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder);
            t = threadCpuMs();
            proxy.sort(Fm::FolderModel::ColumnFileType, Qt::AscendingOrder);
            (void)proxy.index(0, 0).data();
            off = qMin(off, threadCpuMs() - t);
        }
        ExplorerAppIcons::setEnabledForTests(true);
        qInfo() << "sort by Tipo, 50 000 rows (thread CPU, best of 3): feature on" << on << "ms, off" << off << "ms, ratio" << on / off;
        QVERIFY2(on <= off * 1.05 + 5.0, qPrintable(u"on %1 ms vs off %2 ms"_s.arg(on).arg(off)));
        QCOMPARE(ExplorerAppIcons::resolutionCountForTests() - before, resolutions);   // the sorts resolved nothing more
    }
};

int main(int argc, char** argv) {
    QTemporaryDir root;
    if(!root.isValid()) return 2;
    g_root = root.path();
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + g_root + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", (g_root + u"/home"_s).toUtf8());
    qputenv("XDG_CONFIG_HOME", (g_root + u"/config"_s).toUtf8());
    qputenv("XDG_DATA_HOME", (g_root + u"/data"_s).toUtf8());
    qputenv("XDG_DATA_DIRS", (g_root + u"/share"_s).toUtf8());
    qputenv("XDG_CONFIG_DIRS", (g_root + u"/xdgconfig"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (g_root + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (g_root + u"/state"_s).toUtf8());
    qputenv("LANGUAGE", "");
    QDir().mkpath(g_root + u"/home"_s);
    QDir().mkpath(g_root + u"/config"_s);
    QDir().mkpath(g_root + u"/data"_s);
    QDir().mkpath(g_root + u"/share/applications"_s);
    QFile::link(u"/usr/share/mime"_s, g_root + u"/share/mime"_s);
    writeFile(g_root + u"/share/applications/fake-notepad.desktop"_s, desktopFile(u"Fake Notepad"_s, u"fake-notepad"_s, {u"text/plain"_s, u"text/markdown"_s}).toUtf8());
    writeFile(g_root + u"/share/applications/fake-player.desktop"_s, desktopFile(u"Fake Player"_s, u"fake-player"_s, {u"video/mp4"_s, u"audio/mpeg"_s, u"text/plain"_s}).toUtf8());
    writeFile(g_root + u"/share/applications/fake-viewer.desktop"_s, desktopFile(u"Fake Viewer"_s, u"fake-viewer"_s, {u"image/png"_s}).toUtf8());
    writeFile(g_root + u"/share/applications/fake-zed.desktop"_s, desktopFile(u"Zed Editor"_s, u"fake-zed"_s, {u"text/plain"_s}).toUtf8());
    writeFile(g_root + u"/share/applications/fake-noicon.desktop"_s, desktopFile(u"No Icon App"_s, u"no-such-icon-anywhere"_s, {u"application/pdf"_s}).toUtf8());
    writeFile(g_root + u"/config/mimeapps.list"_s, mimeapps(kBase).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"app-type-test"_s);
    Fm::FolderConfig::init((g_root + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    AppTypeTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_apptype.moc"
