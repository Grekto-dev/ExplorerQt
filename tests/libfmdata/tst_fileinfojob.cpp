// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// patches/libfm-qt/0010-fileinfojob-no-can-trash.patch: Fm::FileInfoJob (what Fm::Folder runs for every file the monitor reports: new, changed) asks GIO
// for the attributes of ONE file at a time. With `access::*` in the list, GIO looks for the Trash directory of the file's folder for every call
// (g_unix_mount_at(): the mount table is read and parsed again), ~45 % of the CPU of a burst of 10 000 new files, and nothing in libfm-qt or in the app
// reads `access::can-trash` from a Fm::FileInfo (the app asks GIO itself, in ExplorerFilePrompts). The job now lists the other access::* attributes.
//
//  1. sameAnswerExceptCanTrash: for every kind of entry the job's GFileInfo has EVERY attribute the old query gave, with the same value, except
//     `access::can-trash`; the Fm::FileInfo built from it says the same about name, type, size, mode, link target...
//  2. costsLessThanTheOldQuery: CPU time (thread, not wall) of the job over 1500 files in /dev/shm (GIO only reads the mount table for a folder that
//     is not on the filesystem of ~/.local/share/Trash) against the old query (`access::*`) over the same files in the same thread, best of 3:
//     the job must need < 75 % of it (see the numbers next to the slot). Self-calibrating: a loaded machine slows both sides.
#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <libfm-qt6/libfmqt.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/fileinfojob.h>
#include <libfm-qt6/core/filepath.h>
#include <gio/gio.h>
#include <ctime>
#include <string>
#include <unistd.h>
#include <sys/stat.h>

using namespace Qt::StringLiterals;

namespace {

// the query the job used before the patch (== Fm::defaultGFileInfoQueryAttribs)
const char kOldAttribs[] = "standard::*,unix::*,time::*,access::*,trash::deletion-date,id::filesystem,id::file,metadata::emblems,"
                           "mountable::can-mount,mountable::can-unmount,mountable::can-eject,metadata::trust";

double threadCpuMs() {
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

Fm::FilePath pathOf(const QString& p) {
    return Fm::FilePath::fromLocalPath(p.toUtf8().constData());
}

bool touch(const QString& path, int size = 0, int mode = 0644) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write(QByteArray(size, 'x'));
    f.close();
    return ::chmod(QFile::encodeName(path).constData(), mode_t(mode)) == 0;
}

}  // namespace

class FileInfoJobTest : public QObject {
    Q_OBJECT
    std::unique_ptr<Fm::LibFmQt> libfm_;

private Q_SLOTS:
    void initTestCase() { libfm_ = std::make_unique<Fm::LibFmQt>(); }
    void cleanupTestCase() { libfm_.reset(); }

    void sameAnswerExceptCanTrash() {
        QTemporaryDir tmp(QDir::tempPath() + u"/fij-XXXXXX"_s);
        QVERIFY(tmp.isValid());
        const QString d = tmp.path();
        QVERIFY(touch(d + u"/plain.txt"_s, 123, 0644));
        QVERIFY(touch(d + u"/script.sh"_s, 10, 0755));
        QVERIFY(touch(d + u"/private.bin"_s, 5, 0600));
        QVERIFY(touch(d + u"/readonly.txt"_s, 7, 0444));
        QVERIFY(touch(d + u"/img.png"_s, 3, 0644));
        QVERIFY(QDir().mkdir(d + u"/folder"_s));
        QVERIFY(::symlink("plain.txt", QFile::encodeName(d + u"/link"_s).constData()) == 0);
        QVERIFY(::symlink("nowhere", QFile::encodeName(d + u"/broken"_s).constData()) == 0);
        QVERIFY(::mkfifo(QFile::encodeName(d + u"/fifo"_s).constData(), 0600) == 0);
        const QStringList names = {u"plain.txt"_s, u"script.sh"_s, u"private.bin"_s, u"readonly.txt"_s, u"img.png"_s, u"folder"_s, u"link"_s, u"broken"_s, u"fifo"_s};

        Fm::FilePathList paths;
        for(const QString& n : names) paths.push_back(pathOf(d + u"/"_s + n));
        Fm::FileInfoJob job(paths);
        job.setAutoDelete(false);
        job.run();
        const auto& infos = job.files();
        QCOMPARE(int(infos.size()), int(names.size()));

        for(size_t i = 0; i < infos.size(); ++i) {
            const QString what = names[int(i)];
            Fm::GFileInfoPtr ref{g_file_query_info(paths[i].gfile().get(), kOldAttribs, G_FILE_QUERY_INFO_NONE, nullptr, nullptr), false};
            QVERIFY2(ref, qPrintable(what));
            const Fm::GFileInfoPtr got = infos[i]->gFileInfo();
            QVERIFY2(got, qPrintable(what));
            QVERIFY2(!g_file_info_has_attribute(got.get(), "access::can-trash"), qPrintable(what + u": still asks for can-trash"_s));
            QVERIFY2(g_file_info_has_attribute(ref.get(), "access::can-trash"), "the reference query should have it");
            char** attrs = g_file_info_list_attributes(ref.get(), nullptr);
            int checked = 0;
            for(char** a = attrs; a && *a; ++a) {
                if(g_strcmp0(*a, "access::can-trash") == 0 || g_str_has_prefix(*a, "time::access")) continue;   // (the access time moves with every read)
                QVERIFY2(g_file_info_has_attribute(got.get(), *a), qPrintable(what + u": lost "_s + QString::fromUtf8(*a)));
                if(g_file_info_get_attribute_type(ref.get(), *a) == G_FILE_ATTRIBUTE_TYPE_OBJECT) {   // icons: equal objects, not equal pointers
                    GObject* wo = g_file_info_get_attribute_object(ref.get(), *a);
                    GObject* ho = g_file_info_get_attribute_object(got.get(), *a);
                    QVERIFY2(wo && ho && (G_IS_ICON(wo) ? g_icon_equal(G_ICON(wo), G_ICON(ho)) : wo == ho), qPrintable(what + u": "_s + QString::fromUtf8(*a)));
                    ++checked;
                    continue;
                }
                char* want = g_file_info_get_attribute_as_string(ref.get(), *a);
                char* have = g_file_info_get_attribute_as_string(got.get(), *a);
                QVERIFY2(g_strcmp0(want, have) == 0, qPrintable(what + u": "_s + QString::fromUtf8(*a) + u" "_s + QString::fromUtf8(want) + u" != "_s + QString::fromUtf8(have)));
                g_free(want);
                g_free(have);
                ++checked;
            }
            g_strfreev(attrs);
            QVERIFY(checked > 15);
            // and the Fm::FileInfo made from either says the same
            Fm::FileInfo refInfo(ref, paths[i]);
            QCOMPARE(infos[i]->name(), refInfo.name());
            QCOMPARE(infos[i]->size(), refInfo.size());
            QCOMPARE(infos[i]->mode(), refInfo.mode());
            QCOMPARE(infos[i]->isDir(), refInfo.isDir());
            QCOMPARE(infos[i]->isSymlink(), refInfo.isSymlink());
            QCOMPARE(infos[i]->target(), refInfo.target());
            QCOMPARE(infos[i]->mtime(), refInfo.mtime());
            QCOMPARE(infos[i]->isWritable(), refInfo.isWritable());
            QCOMPARE(infos[i]->canSetName(), refInfo.canSetName());
        }
    }

    void costsLessThanTheOldQuery() {
        // GIO only needs the mount table for a folder that is NOT on the filesystem of the user's own Trash (~/.local/share/Trash): a tmpfs here
        if(!QFileInfo(u"/dev/shm"_s).isDir()) QSKIP("no /dev/shm");
        QTemporaryDir tmp(u"/dev/shm/fij-XXXXXX"_s);
        QVERIFY(tmp.isValid());
        const QString d = tmp.path();
        const int n = 1500;
        Fm::FilePathList paths;
        for(int i = 0; i < n; ++i) {
            const QString p = d + u"/f"_s + QString::number(i) + u".txt"_s;
            QVERIFY(touch(p));
            paths.push_back(pathOf(p));
        }
        double bestJob = 1e18, bestOld = 1e18;
        for(int round = 0; round < 3; ++round) {
            double c0 = threadCpuMs();
            for(const auto& p : paths) {
                Fm::GFileInfoPtr ref{g_file_query_info(p.gfile().get(), kOldAttribs, G_FILE_QUERY_INFO_NONE, nullptr, nullptr), false};
                QVERIFY(ref);
            }
            bestOld = qMin(bestOld, threadCpuMs() - c0);
            Fm::FileInfoJob job(paths);
            job.setAutoDelete(false);
            c0 = threadCpuMs();
            job.run();
            bestJob = qMin(bestJob, threadCpuMs() - c0);
            QCOMPARE(int(job.files().size()), n);
        }
        qInfo().nospace() << n << " files: job " << int(bestJob) << " ms of thread CPU, the old query " << int(bestOld) << " ms (ratio " << bestJob / bestOld << ")";
        QVERIFY2(bestJob < 0.75 * bestOld, qPrintable(u"the job needs %1 ms against %2 ms of the old query: it still asks for access::can-trash"_s.arg(int(bestJob)).arg(int(bestOld))));
    }
};

QTEST_MAIN(FileInfoJobTest)
#include "tst_fileinfojob.moc"
