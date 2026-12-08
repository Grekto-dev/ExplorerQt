// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// patches/libfm-qt/0011-thumbnail-disk-cache-switch.patch: Fm::ThumbnailJob (what the main window's FolderModel and the file dialog's loader run)
//   * cache ON  (default): reads and writes $XDG_CACHE_HOME/thumbnails/{normal,large,x-large} exactly as before, and remembers the files nothing could
//     make a picture of in thumbnails/fail/explorerqt/<md5 of the URI>.png (freedesktop "Failed thumbnailing": 1x1 PNG with Thumb::URI and
//     Thumb::MTime): the second visit does not start the thumbnailer again; a changed mtime tries again; other programs' fail/ folders are never read;
//   * cache OFF: nothing is read from or written to thumbnails/ (no PNG, no marker); an external thumbnailer writes a private temporary file that is gone
//     afterwards.
// Everything runs in a private XDG_CACHE_HOME / XDG_DATA_HOME / TMPDIR in /dev/shm; a fake `.thumbnailer` (a shell script) counts its calls.
#include <QtTest>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <libfm-qt6/libfmqt.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/fileinfojob.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/thumbnailjob.h>
#include <glib.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

QString g_root;   // the private world: <root>/{cache,data,tmp,files}

QImage solid(QColor c, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    img.fill(c);
    return img;
}

QStringList listing(const QString& dir) {
    QStringList out;
    QDirIterator it(dir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    const QDir base(dir);
    while(it.hasNext()) {
        it.next();
        out << base.relativeFilePath(it.filePath()) + u" "_s + QString::number(it.fileInfo().size()) + u" "_s
                   + QString::number(it.fileInfo().lastModified().toMSecsSinceEpoch());
    }
    out.sort();
    return out;
}

QString thumbsDir() { return g_root + u"/cache/thumbnails"_s; }
QString filesDir() { return g_root + u"/files"_s; }

QString md5OfUri(const QString& path) {
    const Fm::FilePath p = Fm::FilePath::fromLocalPath(path.toUtf8().constData());
    const Fm::CStrPtr uri = p.uri();
    return QString::fromLatin1(QCryptographicHash::hash(QByteArray(uri.get()), QCryptographicHash::Md5).toHex());
}

QString uriOf(const QString& path) {
    return QString::fromUtf8(Fm::FilePath::fromLocalPath(path.toUtf8().constData()).uri().get());
}

void setMtime(const QString& path, time_t t) {
    timeval tv[2] = {{t, 0}, {t, 0}};
    ::utimes(QFile::encodeName(path).constData(), tv);
}

time_t mtimeOf(const QString& path) {
    struct stat st;
    ::stat(QFile::encodeName(path).constData(), &st);
    return st.st_mtime;
}

// Runs one Fm::ThumbnailJob over the file (synchronously, like the worker does) and returns the picture (null = none).
QImage thumbOf(const QString& path, int size = 128) {
    Fm::FilePathList paths;
    paths.push_back(Fm::FilePath::fromLocalPath(path.toUtf8().constData()));
    Fm::FileInfoJob infoJob(paths);
    infoJob.setAutoDelete(false);
    infoJob.run();
    if(infoJob.files().empty()) return QImage();
    Fm::FileInfoList list;
    list.push_back(infoJob.files().front());
    Fm::ThumbnailJob job(list, size);
    job.setAutoDelete(false);
    QImage out;
    QObject::connect(&job, &Fm::ThumbnailJob::thumbnailLoaded, &job, [&](const std::shared_ptr<const Fm::FileInfo>&, int, QImage image) { out = image; });
    job.run();
    return out;
}

QImage readPng(const QString& path) { return QImage(path); }

QStringList callLog() {
    QFile f(g_root + u"/calls.log"_s);
    if(!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll()).split(u'\n', Qt::SkipEmptyParts);
}

QRgb center(const QImage& img) { return img.pixel(img.width() / 2, img.height() / 2); }

bool near(QRgb a, QColor b) { return qAbs(qRed(a) - b.red()) < 6 && qAbs(qGreen(a) - b.green()) < 6 && qAbs(qBlue(a) - b.blue()) < 6; }

// A picture file whose mtime is fixed, and the thumbnail PNG another program (or an earlier run) would have left for it.
QString makePicture(const QString& name, QColor color, int w = 400, int h = 300) {
    const QString path = filesDir() + u"/"_s + name;
    solid(color, w, h).save(path, "PNG");
    setMtime(path, 1700000000);
    return path;
}

void plant(const QString& sub, const QString& file, QColor color, quint64 mtime) {
    const QString dir = thumbsDir() + u"/"_s + sub;
    QDir().mkpath(dir);
    QImage img = solid(color, 128, 96);
    img.setText(u"Thumb::URI"_s, uriOf(file));
    img.setText(u"Thumb::MTime"_s, QString::number(mtime));
    QVERIFY(img.save(dir + u"/"_s + md5OfUri(file) + u".png"_s, "PNG"));
}

} // namespace

class ThumbCacheLibfmTest : public QObject {
    Q_OBJECT
    std::unique_ptr<Fm::LibFmQt> libfm_;

private Q_SLOTS:
    void initTestCase() {
        libfm_ = std::make_unique<Fm::LibFmQt>();
        QVERIFY(Fm::ThumbnailJob::diskCacheEnabled());   // the default is the old behaviour
    }
    void cleanupTestCase() {
        Fm::ThumbnailJob::setDiskCacheEnabled(true);
        libfm_.reset();
    }
    void init() {
        Fm::ThumbnailJob::setDiskCacheEnabled(true);
        Fm::ThumbnailJob::setMaxThumbnailFileSize(4096);
        QDir(thumbsDir()).removeRecursively();
        QDir(filesDir()).removeRecursively();
        QDir(g_root + u"/tmp"_s).removeRecursively();
        QDir().mkpath(filesDir());
        QDir().mkpath(g_root + u"/tmp"_s);
        QFile::remove(g_root + u"/calls.log"_s);
    }

    void switchDefaultsOnAndFlips() {
        QVERIFY(Fm::ThumbnailJob::diskCacheEnabled());
        Fm::ThumbnailJob::setDiskCacheEnabled(false);
        QVERIFY(!Fm::ThumbnailJob::diskCacheEnabled());
        Fm::ThumbnailJob::setDiskCacheEnabled(true);
        QVERIFY(Fm::ThumbnailJob::diskCacheEnabled());
    }

    void cacheOnWritesTheFreedesktopPng() {
        const QString pic = makePicture(u"red.png"_s, Qt::red);
        const QImage t = thumbOf(pic);
        QVERIFY(!t.isNull());
        QVERIFY(near(center(t), Qt::red));
        const QString file = thumbsDir() + u"/normal/"_s + md5OfUri(pic) + u".png"_s;
        QVERIFY2(QFileInfo::exists(file), qPrintable(listing(thumbsDir()).join(u'|')));
        const QImage png = readPng(file);
        QCOMPARE(png.text(u"Thumb::MTime"_s), QString::number(1700000000));
        QCOMPARE(png.text(u"Thumb::URI"_s), uriOf(pic));
    }

    void cacheOnReadsAPlantedPng() {
        // a picture whose cached thumbnail (another colour) is valid: the thumbnail IS the cached one, proving the read
        const QString pic = makePicture(u"red.png"_s, Qt::red);
        plant(u"normal"_s, pic, Qt::blue, 1700000000);
        const QImage t = thumbOf(pic);
        QVERIFY(!t.isNull());
        QVERIFY2(near(center(t), Qt::blue), "a valid cached PNG must be used");
        // a stale one (other mtime) is not
        plant(u"normal"_s, pic, Qt::blue, 1600000000);
        const QImage fresh = thumbOf(pic);
        QVERIFY(near(center(fresh), Qt::red));
    }

    void cacheOffIgnoresAndNeverWritesTheCache() {
        const QString pic = makePicture(u"red.png"_s, Qt::red);
        plant(u"normal"_s, pic, Qt::blue, 1700000000);
        const QString other = makePicture(u"green.png"_s, Qt::green);   // a file with no cached PNG
        const QStringList before = listing(thumbsDir());
        Fm::ThumbnailJob::setDiskCacheEnabled(false);
        const QImage t = thumbOf(pic);
        QVERIFY(!t.isNull());
        QVERIFY2(near(center(t), Qt::red), "with the cache off the planted PNG must be ignored");
        const QImage g = thumbOf(other);
        QVERIFY(near(center(g), Qt::green));
        QCOMPARE(listing(thumbsDir()), before);   // nothing new, nothing changed, nothing removed
        // switched back on: the planted PNG is read again, and new ones are written again
        Fm::ThumbnailJob::setDiskCacheEnabled(true);
        QVERIFY(near(center(thumbOf(pic)), Qt::blue));
        QVERIFY(near(center(thumbOf(other)), Qt::green));
        QVERIFY(QFileInfo::exists(thumbsDir() + u"/normal/"_s + md5OfUri(other) + u".png"_s));
    }

    void cacheOffWithNoCacheFolderCreatesNone() {
        const QString pic = makePicture(u"red.png"_s, Qt::red);
        Fm::ThumbnailJob::setDiskCacheEnabled(false);
        QVERIFY(near(center(thumbOf(pic)), Qt::red));
        QVERIFY2(!QFileInfo::exists(thumbsDir()), "the thumbnails folder must not even be created");
    }

    void theThumbnailerWritesToTheCacheOrToATemporaryFile() {
        const QString ok = filesDir() + u"/a-ok.torrent"_s;
        QVERIFY(QFile(ok).open(QIODevice::WriteOnly));
        { QFile f(ok); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("d8:announce"); }
        setMtime(ok, 1700000000);
        // ON: the thumbnailer's output file is the cache file; the second visit reads it (no new call)
        QVERIFY(!thumbOf(ok).isNull());
        QCOMPARE(callLog().size(), 1);
        QVERIFY(callLog().at(0).contains(thumbsDir() + u"/normal/"_s + md5OfUri(ok) + u".png"_s));
        QVERIFY(QFileInfo::exists(thumbsDir() + u"/normal/"_s + md5OfUri(ok) + u".png"_s));
        QVERIFY(!thumbOf(ok).isNull());
        QCOMPARE(callLog().size(), 1);
        // OFF: every visit starts it, always into a private temporary file that is deleted, never into the cache
        QDir(thumbsDir()).removeRecursively();
        Fm::ThumbnailJob::setDiskCacheEnabled(false);
        QVERIFY(!thumbOf(ok).isNull());
        QVERIFY(!thumbOf(ok).isNull());
        const QStringList calls = callLog();
        QCOMPARE(calls.size(), 3);
        for(int i = 1; i < 3; ++i) {
            QVERIFY2(calls.at(i).contains(g_root + u"/tmp/"_s), qPrintable(calls.at(i)));
            QVERIFY(!calls.at(i).contains(u"thumbnails"_s));
        }
        QVERIFY2(QDir(g_root + u"/tmp"_s).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty(), "the temporary output must be removed");
        QVERIFY(!QFileInfo::exists(thumbsDir()));
    }

    void aFailureIsRememberedAndNotRetried() {
        const QString bad = filesDir() + u"/b-bad.torrent"_s;
        { QFile f(bad); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("not a torrent"); }
        setMtime(bad, 1700000000);
        QVERIFY(thumbOf(bad).isNull());
        QCOMPARE(callLog().size(), 1);
        const QString marker = thumbsDir() + u"/fail/explorerqt/"_s + md5OfUri(bad) + u".png"_s;
        QVERIFY2(QFileInfo::exists(marker), qPrintable(listing(thumbsDir()).join(u'|')));
        const QImage m = readPng(marker);
        QCOMPARE(m.size(), QSize(1, 1));
        QCOMPARE(m.text(u"Thumb::URI"_s), uriOf(bad));
        QCOMPARE(m.text(u"Thumb::MTime"_s), QString::number(1700000000));
        // second visit: the thumbnailer is not started
        QVERIFY(thumbOf(bad).isNull());
        QVERIFY(thumbOf(bad).isNull());
        QCOMPARE(callLog().size(), 1);
        // the file changed (new mtime): tried again
        setMtime(bad, 1700000100);
        QVERIFY(thumbOf(bad).isNull());
        QCOMPARE(callLog().size(), 2);
        QCOMPARE(readPng(marker).text(u"Thumb::MTime"_s), QString::number(1700000100));
        // the markers' folder is private like the spec says
        QCOMPARE(QFileInfo(thumbsDir() + u"/fail/explorerqt"_s).permissions() & (QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther | QFileDevice::WriteOther), QFileDevice::Permissions());
    }

    void cacheOffNeitherReadsNorWritesFailures() {
        const QString bad = filesDir() + u"/b-bad.torrent"_s;
        { QFile f(bad); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("not a torrent"); }
        setMtime(bad, 1700000000);
        Fm::ThumbnailJob::setDiskCacheEnabled(false);
        QVERIFY(thumbOf(bad).isNull());
        QVERIFY(thumbOf(bad).isNull());
        QCOMPARE(callLog().size(), 2);                      // tried every time
        QVERIFY(!QFileInfo::exists(thumbsDir()));           // no marker, no folder
        // and a marker that exists (written while the cache was on) is not read
        Fm::ThumbnailJob::setDiskCacheEnabled(true);
        QVERIFY(thumbOf(bad).isNull());
        QCOMPARE(callLog().size(), 3);
        QVERIFY(QFileInfo::exists(thumbsDir() + u"/fail/explorerqt/"_s + md5OfUri(bad) + u".png"_s));
        Fm::ThumbnailJob::setDiskCacheEnabled(false);
        QVERIFY(thumbOf(bad).isNull());
        QCOMPARE(callLog().size(), 4);
    }

    void otherProgramsFailMarkersAreNotRead() {
        // a valid-looking marker of ANOTHER program for a file the thumbnailer can do: the file still gets its thumbnail
        const QString ok = filesDir() + u"/c-ok.torrent"_s;
        { QFile f(ok); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("d8:announce"); }
        setMtime(ok, 1700000000);
        plant(u"fail/gnome-thumbnail-factory"_s, ok, Qt::black, 1700000000);
        plant(u"fail"_s, ok, Qt::black, 1700000000);
        QVERIFY(!thumbOf(ok).isNull());
        QCOMPARE(callLog().size(), 1);
        // and OUR marker of the same file name is what skips: plant one for a file that would succeed
        const QString ok2 = filesDir() + u"/d-ok.torrent"_s;
        { QFile f(ok2); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("d8:announce"); }
        setMtime(ok2, 1700000000);
        plant(u"fail/explorerqt"_s, ok2, Qt::black, 1700000000);
        QVERIFY(thumbOf(ok2).isNull());
        QCOMPARE(callLog().size(), 1);                      // not even started
    }

    void aCorruptImageIsMarkedAndSkippedUntilItChanges() {
        const QString bad = filesDir() + u"/broken.png"_s;
        { QFile f(bad); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("this is not a PNG at all"); }
        setMtime(bad, 1700000000);
        QVERIFY(thumbOf(bad).isNull());
        const QString marker = thumbsDir() + u"/fail/explorerqt/"_s + md5OfUri(bad) + u".png"_s;
        QVERIFY(QFileInfo::exists(marker));
        // the content becomes a good picture but the mtime is the one of the marker: the marker wins (it is what makes the visit cheap)
        solid(Qt::red, 300, 200).save(bad, "PNG");
        setMtime(bad, 1700000000);
        QVERIFY(thumbOf(bad).isNull());
        // a new mtime: generated
        setMtime(bad, 1700000500);
        const QImage t = thumbOf(bad);
        QVERIFY(!t.isNull());
        QVERIFY(near(center(t), Qt::red));
    }

    void nothingIsMarkedForTransientOrConfiguredOutcomes() {
        // (1) over the size limit
        const QString big = makePicture(u"big.png"_s, Qt::red, 1200, 1200);
        Fm::ThumbnailJob::setMaxThumbnailFileSize(0);
        QVERIFY(thumbOf(big).isNull());
        Fm::ThumbnailJob::setMaxThumbnailFileSize(4096);
        // (2) a type with no thumbnailer installed (text/plain: known type, nothing to run)
        const QString zip = filesDir() + u"/z.txt"_s;
        { QFile f(zip); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("plain text"); }
        QVERIFY(thumbOf(zip).isNull());
        // (3) an unreadable picture
        if(::geteuid() != 0) {
            const QString secret = makePicture(u"secret.png"_s, Qt::red);
            QVERIFY(QFile::setPermissions(secret, QFileDevice::WriteOwner));
            QVERIFY(thumbOf(secret).isNull());
            QFile::setPermissions(secret, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        }
        QVERIFY2(!QFileInfo::exists(thumbsDir() + u"/fail"_s), qPrintable(listing(thumbsDir()).join(u'|')));
        // and the big one is generated once the limit allows it
        QVERIFY(!thumbOf(big).isNull());
    }
};

int main(int argc, char** argv) {
    // The private world BEFORE glib reads the directories (it caches them on the first call).
    QTemporaryDir root{u"/dev/shm/w78lf-XXXXXX"_s};
    if(!root.isValid()) return 1;
    root.setAutoRemove(true);
    g_root = root.path();
    for(const char* d : {"cache", "data/thumbnailers", "tmp", "files", "home"}) QDir().mkpath(g_root + u"/"_s + QString::fromLatin1(d));
    // the thumbnailer: counts its calls (uri and output path), succeeds for a name that contains "ok"
    const QString script = g_root + u"/data/fake-thumbnailer.sh"_s;
    {
        QFile f(script);
        if(!f.open(QIODevice::WriteOnly)) return 1;
        f.write("#!/bin/sh\n"
                "echo \"CALL $1 $2\" >> \"$W78_CALLS\"\n"
                "case \"$1\" in *ok*) cp \"$W78_PNG\" \"$2\" ;; *) exit 1 ;; esac\n");
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    solid(Qt::magenta, 128, 96).save(g_root + u"/data/thumb-ok.png"_s, "PNG");
    {
        QFile f(g_root + u"/data/thumbnailers/w78fake.thumbnailer"_s);
        if(!f.open(QIODevice::WriteOnly)) return 1;
        f.write(("[Thumbnailer Entry]\nTryExec=/bin/sh\nExec=/bin/sh " + script.toUtf8() + " %u %o\nMimeType=application/x-bittorrent;\n"));
    }
    qputenv("HOME", (g_root + u"/home"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (g_root + u"/cache"_s).toUtf8());
    qputenv("XDG_DATA_HOME", (g_root + u"/data"_s).toUtf8());
    qputenv("XDG_DATA_DIRS", "/usr/share");
    qputenv("TMPDIR", (g_root + u"/tmp"_s).toUtf8());
    qputenv("W78_CALLS", (g_root + u"/calls.log"_s).toUtf8());
    qputenv("W78_PNG", (g_root + u"/data/thumb-ok.png"_s).toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    ThumbCacheLibfmTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_thumbcache_libfm.moc"
