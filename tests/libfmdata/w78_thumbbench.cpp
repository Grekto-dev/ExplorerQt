// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// w78 bench (not a test): CPU cost of Fm::ThumbnailJob, the reader of the main window AND of the Open / Save dialog, with the SAME binary against two
// libfm-qt builds (LD_LIBRARY_PATH): the one before patch 0011 and the one with it. It only uses API that exists in both (the disk-cache switch is found
// with dlsym and is absent in the old library), so the two columns differ by the library only.
//
//   w78_thumbbench <dir> [pics=400] [bad=150] [off]     (private XDG_CACHE_HOME / XDG_DATA_HOME in the environment; `off` = switch the disk cache off)
//
// Phases (CPU time of the thread that runs the jobs; CPU of the thumbnailer processes it started is reported apart):
//   cold    pics pictures, empty cache: decode + scale + write one PNG each
//   warm    the same pictures, valid PNGs in the cache, 3 passes: what a revisit of a folder costs (main window, dialog)
//   bad1    `bad` files a fake thumbnailer cannot handle, first visit: one thumbnailer process per file
//   bad2    the same files again: the old library starts the thumbnailer again, the new one reads its failure markers
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <libfm-qt6/libfmqt.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/fileinfojob.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/thumbnailjob.h>

#include <atomic>
#include <cstdio>
#include <ctime>
#include <dlfcn.h>
#include <sys/resource.h>

static double cpuMs(clockid_t clock) {
    timespec ts;
    clock_gettime(clock, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static double childrenMs() {
    rusage ru;
    getrusage(RUSAGE_CHILDREN, &ru);
    return ru.ru_utime.tv_sec * 1e3 + ru.ru_utime.tv_usec / 1e3 + ru.ru_stime.tv_sec * 1e3 + ru.ru_stime.tv_usec / 1e3;
}

static Fm::FileInfoList infosOf(const QStringList& files) {
    Fm::FilePathList paths;
    for(const QString& f : files) paths.push_back(Fm::FilePath::fromLocalPath(f.toUtf8().constData()));
    Fm::FileInfoJob job(paths);
    job.setAutoDelete(false);
    job.run();
    return job.files();
}

// one ThumbnailJob per file like the dialog does; returns how many came back non-null
static int pass(const Fm::FileInfoList& infos, int size) {
    int ok = 0;
    for(const auto& info : infos) {
        Fm::FileInfoList one;
        one.push_back(info);
        Fm::ThumbnailJob job(one, size);
        job.setAutoDelete(false);
        QObject::connect(&job, &Fm::ThumbnailJob::thumbnailLoaded, &job, [&](const std::shared_ptr<const Fm::FileInfo>&, int, QImage image) { ok += !image.isNull(); });
        job.run();
    }
    return ok;
}

int main(int argc, char** argv) {
    if(argc < 2) return 2;
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    Fm::LibFmQt libfm;
    const QString dir = QString::fromLocal8Bit(argv[1]);
    const int pics = argc > 2 ? atoi(argv[2]) : 400;
    const int bad = argc > 3 ? atoi(argv[3]) : 150;
    const bool off = argc > 4 && QByteArray(argv[4]) == "off";
    auto* flag = static_cast<std::atomic<bool>*>(dlsym(RTLD_DEFAULT, "_ZN2Fm12ThumbnailJob10diskCache_E"));
    if(off) {
        if(!flag) { fprintf(stderr, "this libfm has no disk cache switch\n"); return 3; }
        flag->store(false);
    }
    QStringList pictureFiles, badFiles;
    for(int i = 0; i < pics; ++i) {
        const QString f = QStringLiteral("%1/p%2.png").arg(dir).arg(i, 5, 10, QLatin1Char('0'));
        if(!QFile::exists(f)) { QImage img(400, 300, QImage::Format_RGB32); img.fill(QColor::fromHsv((i * 37) % 360, 200, 220)); img.save(f, "PNG"); }
        pictureFiles << f;
    }
    for(int i = 0; i < bad; ++i) {
        const QString f = QStringLiteral("%1/bad%2.torrent").arg(dir).arg(i, 5, 10, QLatin1Char('0'));
        if(!QFile::exists(f)) { QFile q(f); q.open(QIODevice::WriteOnly); q.write("not a torrent"); }
        badFiles << f;
    }
    const auto pictures = infosOf(pictureFiles);
    const auto bads = infosOf(badFiles);
    const auto report = [](const char* name, double t0, double c0, int ok, int n) {
        printf("BENCH %s cpu_ms=%.1f children_ms=%.1f ok=%d/%d\n", name, cpuMs(CLOCK_THREAD_CPUTIME_ID) - t0, childrenMs() - c0, ok, n);
        fflush(stdout);
    };
    double t0 = cpuMs(CLOCK_THREAD_CPUTIME_ID), c0 = childrenMs();
    int ok = pass(pictures, 96);
    report("cold", t0, c0, ok, pics);
    for(int r = 0; r < 3; ++r) {
        t0 = cpuMs(CLOCK_THREAD_CPUTIME_ID); c0 = childrenMs();
        ok = pass(pictures, 96);
        report("warm", t0, c0, ok, pics);
    }
    t0 = cpuMs(CLOCK_THREAD_CPUTIME_ID); c0 = childrenMs();
    ok = pass(bads, 96);
    report("bad1", t0, c0, ok, bad);
    t0 = cpuMs(CLOCK_THREAD_CPUTIME_ID); c0 = childrenMs();
    ok = pass(bads, 96);
    report("bad2", t0, c0, ok, bad);
    return 0;
}
