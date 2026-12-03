// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Girar para a esquerda / direita" on REAL files in a private folder (explorerimagerotate.*, docs/fidelity/image-actions.md): JPEG without recompression
// (EXIF Orientation: every one of the eight values, both byte orders, with / without the tag, with / without EXIF), PNG / BMP pixels, alpha, text, depth;
// refusals (link, read-only, GIF, animated PNG, damaged), atomic write (disk full, somebody else changed the file), left + right = the original.
// The oracle for the orientation table is Qt's own decoder with auto-transform, not the table of the code under test.
#include "explorerimagerotate.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QBuffer>
#include <QFile>
#include <QDir>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <cerrno>
#include <ctime>
#include <fcntl.h>
#include <unistd.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;
namespace IR = ExplorerImageRotate;

namespace {
QImage stored(int w = 24, int h = 16) {
    QImage im(w, h, QImage::Format_RGB32);
    for(int y = 0; y < h; ++y) for(int x = 0; x < w; ++x) im.setPixel(x, y, qRgb(x * 255 / w, y * 255 / h, (x * 7 + y * 13) & 255));
    return im;
}
QByteArray encode(const QImage& im, const char* fmt, int quality = -1) {
    QBuffer b; b.open(QIODevice::WriteOnly);
    QImageWriter w(&b, fmt);
    if(quality >= 0) w.setQuality(quality);
    if(!w.write(im)) qFatal("encode failed");
    return b.data();
}
QImage decodeFile(const QString& path, bool autoTransform = true) {
    QImageReader r(path);
    r.setAutoTransform(autoTransform);
    return r.read();
}
QImage decodeBytes(const QByteArray& data, bool autoTransform = true) {
    QBuffer b; QByteArray copy = data; b.setBuffer(&copy); b.open(QIODevice::ReadOnly);
    QImageReader r(&b);
    r.setAutoTransform(autoTransform);
    return r.read();
}
void put16(QByteArray& out, quint16 v, bool le) { if(le) { out += char(v & 0xff); out += char(v >> 8); } else { out += char(v >> 8); out += char(v & 0xff); } }
void put32(QByteArray& out, quint32 v, bool le) { for(int i = 0; i < 4; ++i) out += char((v >> (le ? 8 * i : 8 * (3 - i))) & 0xff); }

// A TIFF block of EXIF: IFD0 = Make (ASCII, out of line), [Orientation], Software (ASCII, out of line), with an IFD1 behind it (a thumbnail's entry).
QByteArray tiffBlock(bool le, int orientation) {
    const int n = orientation ? 3 : 2;
    const quint32 ifd0 = 8, ifd0Size = 2 + n * 12 + 4;
    const quint32 make = ifd0 + ifd0Size, soft = make + 5, ifd1 = soft + 5;
    QByteArray t;
    t += le ? "II" : "MM"; put16(t, 42, le); put32(t, ifd0, le);
    put16(t, quint16(n), le);
    put16(t, 0x010F, le); put16(t, 2, le); put32(t, 5, le); put32(t, make, le);
    if(orientation) { put16(t, 0x0112, le); put16(t, 3, le); put32(t, 1, le); put16(t, quint16(orientation), le); put16(t, 0, le); }
    put16(t, 0x0131, le); put16(t, 2, le); put32(t, 5, le); put32(t, soft, le);
    put32(t, ifd1, le);
    t += QByteArray("Test\0", 5); t += QByteArray("Soft\0", 5);
    put16(t, 1, le); put16(t, 0x0103, le); put16(t, 3, le); put32(t, 1, le); put16(t, 6, le); put16(t, 0, le); put32(t, 0, le);
    return t;
}
QByteArray withExif(const QByteArray& jpeg, const QByteArray& tiff) {   // after the JFIF APP0 Qt writes
    QByteArray seg; seg += char(0xFF); seg += char(0xE1);
    put16(seg, quint16(2 + 6 + tiff.size()), false);
    seg += QByteArray("Exif\0\0", 6); seg += tiff;
    qsizetype at = 2;
    if(jpeg.size() > 6 && quint8(jpeg[2]) == 0xFF && quint8(jpeg[3]) == 0xE0) at = 2 + 2 + ((quint8(jpeg[4]) << 8) | quint8(jpeg[5]));
    return jpeg.left(at) + seg + jpeg.mid(at);
}
QByteArray tailFromScan(const QByteArray& jpeg) { return jpeg.mid(jpeg.indexOf(QByteArray("\xFF\xDA", 2))); }
QByteArray slurp(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
bool spit(const QString& path, const QByteArray& data) { QFile f(path); if(!f.open(QIODevice::WriteOnly)) return false; f.write(data); return true; }
QTransform turn(IR::Direction d) { return QTransform().rotate(d == IR::Direction::Left ? -90 : 90); }
}  // namespace

class ImageRotateTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    int serial_ = 0;
    QString fresh(const QString& ext) { return dir_.filePath(u"f%1.%2"_s.arg(++serial_).arg(ext)); }
    QStringList leftovers() const { return IR::temporariesIn(dir_.path()); }

private Q_SLOTS:
    void initTestCase() { QVERIFY(dir_.isValid()); }
    void cleanup() {
        IR::setWriteLimitForTesting(-1);
        IR::setBeforeReplaceHookForTesting({});
        QDir d(dir_.path());   // a folder made read-only by a slot must be removable
        chmod(dir_.path().toLocal8Bit().constData(), 0700);
    }

    void theTableOfOrientationsMatchesWhatTheDecoderShows_data() {
        QTest::addColumn<int>("orientation"); QTest::addColumn<bool>("littleEndian"); QTest::addColumn<bool>("left");
        for(int o = 1; o <= 8; ++o) for(bool le : {true, false}) for(bool left : {true, false})
            QTest::newRow(qPrintable(u"o%1-%2-%3"_s.arg(o).arg(le ? u"II"_s : u"MM"_s).arg(left ? u"esq"_s : u"dir"_s))) << o << le << left;
    }
    void theTableOfOrientationsMatchesWhatTheDecoderShows() {
        QFETCH(int, orientation); QFETCH(bool, littleEndian); QFETCH(bool, left);
        const IR::Direction d = left ? IR::Direction::Left : IR::Direction::Right;
        const QByteArray plain = encode(stored(), "jpeg", 100);
        const QByteArray original = withExif(plain, tiffBlock(littleEndian, orientation));
        const QString path = fresh(u"jpg"_s);
        QVERIFY(spit(path, original));
        const QImage before = decodeFile(path);
        QVERIFY(!before.isNull());
        QCOMPARE(IR::jpegOrientation(original), orientation);
        const IR::Outcome r = IR::rotateFile(path, d);
        QVERIFY2(r.ok, qPrintable(r.message));
        const QByteArray now = slurp(path);
        // what Qt shows is the picture turned a quarter, to the last pixel (no recompression: same entropy-coded data)
        const QImage after = decodeFile(path);
        QCOMPARE(after.size(), QSize(before.height(), before.width()));
        QVERIFY(after == before.transformed(turn(d)));
        QCOMPARE(tailFromScan(now), tailFromScan(original));
        QCOMPARE(IR::jpegOrientation(now), IR::rotatedOrientation(orientation, d));
        // the other way brings back the original BYTES (the tag existed: two bytes changed and changed back)
        const IR::Outcome back = IR::rotateFile(path, left ? IR::Direction::Right : IR::Direction::Left);
        QVERIFY2(back.ok, qPrintable(back.message));
        QCOMPARE(slurp(path), original);
        QVERIFY(leftovers().isEmpty());
    }

    void aJpegWithExifButWithoutTheTagGetsItInPlaceOfNothingElse_data() {
        QTest::addColumn<bool>("littleEndian"); QTest::addColumn<bool>("left");
        for(bool le : {true, false}) for(bool left : {true, false}) QTest::newRow(qPrintable(u"%1-%2"_s.arg(le ? u"II"_s : u"MM"_s).arg(left ? u"esq"_s : u"dir"_s))) << le << left;
    }
    void aJpegWithExifButWithoutTheTagGetsItInPlaceOfNothingElse() {
        QFETCH(bool, littleEndian); QFETCH(bool, left);
        const IR::Direction d = left ? IR::Direction::Left : IR::Direction::Right;
        const QByteArray tiffOld = tiffBlock(littleEndian, 0);
        const QByteArray original = withExif(encode(stored(), "jpeg", 100), tiffOld);
        QCOMPARE(IR::jpegOrientation(original), 0);
        const QString path = fresh(u"jpg"_s);
        QVERIFY(spit(path, original));
        const QImage before = decodeFile(path);
        const IR::Outcome r = IR::rotateFile(path, d);
        QVERIFY2(r.ok, qPrintable(r.message));
        const QByteArray now = slurp(path);
        QCOMPARE(IR::jpegOrientation(now), IR::rotatedOrientation(1, d));
        QVERIFY(decodeFile(path) == before.transformed(turn(d)));
        QCOMPARE(tailFromScan(now), tailFromScan(original));
        // every old byte of the EXIF block is still where it was (Make / Software strings, the entry of IFD1 and the offsets that point at them): only the header's
        // pointer to IFD0 moved, to the copy at the end
        const qsizetype at = now.indexOf(QByteArray("Exif\0\0", 6)) + 6;
        const QByteArray tiffNew = now.mid(at, tiffOld.size() + 40);
        QCOMPARE(tiffNew.left(4), tiffOld.left(4));
        QCOMPARE(tiffNew.mid(8, tiffOld.size() - 8), tiffOld.mid(8));
        QVERIFY(now.contains("Test") && now.contains("Soft"));
        // and back: pixel for pixel the original
        QVERIFY(IR::rotateFile(path, left ? IR::Direction::Right : IR::Direction::Left).ok);
        QVERIFY(decodeFile(path) == before);
        QCOMPARE(IR::jpegOrientation(slurp(path)), 1);
        QVERIFY(leftovers().isEmpty());
    }

    void aJpegWithoutExifGetsAMinimalSegmentAndTheRestIsUntouched() {
        for(bool left : {true, false}) {
            const IR::Direction d = left ? IR::Direction::Left : IR::Direction::Right;
            const QByteArray original = encode(stored(), "jpeg", 95);
            QVERIFY(!original.contains("Exif"));
            const QString path = fresh(u"jpg"_s);
            QVERIFY(spit(path, original));
            const QImage before = decodeFile(path);
            QVERIFY(IR::rotateFile(path, d).ok);
            const QByteArray now = slurp(path);
            QCOMPARE(now.size(), original.size() + 34 + 2);   // the whole cost of the rotation: one 36-byte segment
            QCOMPARE(tailFromScan(now), tailFromScan(original));
            QVERIFY(decodeFile(path) == before.transformed(turn(d)));
            QVERIFY(IR::rotateFile(path, left ? IR::Direction::Right : IR::Direction::Left).ok);
            QVERIFY(decodeFile(path) == before);
            QVERIFY(leftovers().isEmpty());
        }
    }

    void pngKeepsAlphaDepthTextAndComesBackBitForBit() {
        QImage im(20, 12, QImage::Format_ARGB32);
        for(int y = 0; y < 12; ++y) for(int x = 0; x < 20; ++x) im.setPixel(x, y, qRgba(x * 12, y * 20, (x + y) * 5, (x * 13 + y * 7) % 256));
        im.setText(u"Comment"_s, u"olá, mundo"_s); im.setText(u"Author"_s, u"Test"_s);
        im.setDotsPerMeterX(3780); im.setDotsPerMeterY(5000);
        const QString path = fresh(u"png"_s);
        QVERIFY(im.save(path, "PNG"));
        const QByteArray original = slurp(path);
        for(bool left : {true, false}) {
            const IR::Direction d = left ? IR::Direction::Left : IR::Direction::Right;
            const IR::Outcome r = IR::rotateFile(path, d);
            QVERIFY2(r.ok, qPrintable(r.message));
            const QImage now(path);
            QCOMPARE(now.size(), QSize(12, 20));
            QVERIFY(now.hasAlphaChannel());
            QVERIFY(now == im.transformed(turn(d)));    // every pixel, alpha included (it is a plain ARGB comparison)
            QCOMPARE(now.text(u"Comment"_s), u"olá, mundo"_s);
            QCOMPARE(now.text(u"Author"_s), u"Test"_s);
            QCOMPARE(now.dotsPerMeterX(), 5000); QCOMPARE(now.dotsPerMeterY(), 3780);   // the resolution turns with the picture
            QVERIFY(IR::rotateFile(path, left ? IR::Direction::Right : IR::Direction::Left).ok);
            const QImage again(path);
            QVERIFY(again == im);
            QCOMPARE(again.dotsPerMeterX(), 3780);
            QCOMPARE(slurp(path), original);             // left + right: the same file, byte for byte
        }
        QVERIFY(leftovers().isEmpty());
    }

    void pngWithoutAlphaGrayIndexedAndSixteenBitKeepTheirFormat_data() {
        QTest::addColumn<int>("format");
        QTest::newRow("rgb32") << int(QImage::Format_RGB32);
        QTest::newRow("gray8") << int(QImage::Format_Grayscale8);
        QTest::newRow("indexed8") << int(QImage::Format_Indexed8);
        QTest::newRow("rgba64") << int(QImage::Format_RGBA64);
    }
    void pngWithoutAlphaGrayIndexedAndSixteenBitKeepTheirFormat() {
        QFETCH(int, format);
        QImage base = stored();
        QImage im = QImage::Format(format) == QImage::Format_Indexed8 ? base.convertToFormat(QImage::Format_Indexed8, Qt::ThresholdDither) : base.convertToFormat(QImage::Format(format));
        const QString path = fresh(u"png"_s);
        QVERIFY(im.save(path, "PNG"));
        const QImage loaded(path);
        const IR::Outcome r = IR::rotateFile(path, IR::Direction::Left);
        QVERIFY2(r.ok, qPrintable(r.message));
        const QImage now(path);
        QCOMPARE(now.format(), loaded.format());      // depth and kind of pixel as the loader gives them: no 8-bit, no alpha added or dropped
        QCOMPARE(now.hasAlphaChannel(), loaded.hasAlphaChannel());
        QVERIFY(now == loaded.transformed(turn(IR::Direction::Left)));
        QVERIFY(leftovers().isEmpty());
    }

    void bmpIsTurnedToo() {
        const QImage im = stored();
        const QString path = fresh(u"bmp"_s);
        QVERIFY(im.save(path, "BMP"));
        const QImage loaded(path);
        QVERIFY(IR::rotateFile(path, IR::Direction::Right).ok);
        QVERIFY(QImage(path) == loaded.transformed(turn(IR::Direction::Right)));
        QVERIFY(IR::rotateFile(path, IR::Direction::Left).ok);
        QVERIFY(QImage(path) == loaded);
    }

    void typesThisQtCannotWriteAreNotOfferedAtAll() {
        // the button asks by mime type only; a type without a writer (or that is not a still picture) never enables it
        QCOMPARE(int(IR::kindOfMime("image/gif")), int(IR::Kind::Unsupported));
        QCOMPARE(int(IR::kindOfMime("image/svg+xml")), int(IR::Kind::Unsupported));
        QCOMPARE(int(IR::kindOfMime("image/heic")), int(IR::Kind::Unsupported));
        QCOMPARE(int(IR::kindOfMime("image/vnd.microsoft.icon")), int(IR::Kind::Unsupported));
        QCOMPARE(int(IR::kindOfMime("application/pdf")), int(IR::Kind::Unsupported));
        QCOMPARE(int(IR::kindOfMime("image/jpeg")), int(IR::Kind::Jpeg));
        QCOMPARE(int(IR::kindOfMime("image/png")), int(IR::Kind::Png));
        QCOMPARE(int(IR::kindOfMime("image/x-ms-bmp")), int(IR::Kind::Bmp));
        QVERIFY(IR::anySupported({"image/gif", "image/png"}));
        QVERIFY(!IR::anySupported({"image/gif", "image/svg+xml"}));
        QVERIFY(!IR::anySupported({}));
        const bool webp = QImageWriter::supportedImageFormats().contains("webp"), tiff = QImageWriter::supportedImageFormats().contains("tiff");
        QCOMPARE(IR::kindOfMime("image/webp") == IR::Kind::Webp, webp);
        QCOMPARE(IR::kindOfMime("image/tiff") == IR::Kind::Tiff, tiff);
    }

    void webpAndTiffAreTurnedWhenThisQtWritesThem() {
        const bool webp = QImageWriter::supportedImageFormats().contains("webp"), tiff = QImageWriter::supportedImageFormats().contains("tiff");
        if(!webp && !tiff) QSKIP("this Qt has neither the WebP nor the TIFF plugin: the button stays dimmed for them (checked above)");
        for(const char* f : {"webp", "tiff"}) {
            if(!QImageWriter::supportedImageFormats().contains(f)) continue;
            const QString path = fresh(QString::fromLatin1(f));
            QVERIFY(stored().save(path, f, 100));
            const QImage loaded(path);
            QVERIFY2(IR::rotateFile(path, IR::Direction::Left).ok, f);
            QVERIFY(QImage(path) == loaded.transformed(turn(IR::Direction::Left)));
        }
    }

    void refusalsLeaveTheFileAlone() {
        struct Case { QString name; QByteArray data; };
        QByteArray apng = encode(stored(), "png");
        { // an animation control chunk before the first IDAT: the Qt loader would keep only the first frame
            const qsizetype idat = apng.indexOf("IDAT") - 4;
            QByteArray chunk; put32(chunk, 8, false); chunk += "acTL"; chunk += QByteArray(8, '\0'); chunk += QByteArray(4, '\0');
            apng = apng.left(idat) + chunk + apng.mid(idat);
        }
        const QList<Case> cases = {
            {u"gif"_s, QByteArray("GIF89a\x01\x00\x01\x00\x80\x00\x00\xff\xff\xff\x00\x00\x00;", 20)},
            {u"apng"_s, apng},
            {u"svg"_s, QByteArray("<svg xmlns='http://www.w3.org/2000/svg' width='4' height='4'/>")},
            {u"text"_s, QByteArray("not a picture at all")},
            {u"truncated-jpeg"_s, encode(stored(), "jpeg").left(120)},
            {u"junk-jpeg"_s, QByteArray("\xFF\xD8\xFF\xE0\x00\x10JFIF", 10) + QByteArray(200, 'x')},
            {u"empty"_s, QByteArray()},
        };
        for(const Case& c : cases) {
            const QString path = fresh(u"img"_s);
            QVERIFY(spit(path, c.data));
            const IR::Outcome r = IR::rotateFile(path, IR::Direction::Left);
            QVERIFY2(!r.ok && !r.message.isEmpty(), qPrintable(c.name));
            QCOMPARE(slurp(path), c.data);
        }
        QVERIFY(leftovers().isEmpty());
    }

    void aDamagedExifIsRefusedNotGuessed() {
        for(const int bad : {0, 9, 99}) {
            QByteArray tiff = tiffBlock(true, 1);
            const qsizetype at = tiff.indexOf(QByteArray("\x12\x01\x03\x00\x01\x00\x00\x00", 8)) + 8;   // the orientation value
            tiff[at] = char(bad); tiff[at + 1] = 0;
            const QByteArray original = withExif(encode(stored(), "jpeg"), tiff);
            const QString path = fresh(u"jpg"_s);
            QVERIFY(spit(path, original));
            QVERIFY2(!IR::rotateFile(path, IR::Direction::Left).ok, qPrintable(QString::number(bad)));
            QCOMPARE(slurp(path), original);
        }
        // IFD0 pointing outside the block
        QByteArray tiff = tiffBlock(true, 1);
        tiff[4] = char(0xF0); tiff[5] = 0x7F;
        const QByteArray original = withExif(encode(stored(), "jpeg"), tiff);
        const QString path = fresh(u"jpg"_s);
        QVERIFY(spit(path, original));
        QVERIFY(!IR::rotateFile(path, IR::Direction::Left).ok);
        QCOMPARE(slurp(path), original);
    }

    void aSymbolicLinkIsNotFollowedAndAReadOnlyFileIsNotTouched() {
        const QString target = fresh(u"png"_s);
        QVERIFY(stored().save(target, "PNG"));
        const QByteArray before = slurp(target);
        const QString link = fresh(u"png"_s);
        QVERIFY(QFile::link(target, link));
        const IR::Outcome r = IR::rotateFile(link, IR::Direction::Left);
        QVERIFY(!r.ok);
        QVERIFY(QFileInfo(link).isSymLink());
        QCOMPARE(slurp(target), before);
        // read-only
        QVERIFY(QFile::setPermissions(target, QFileDevice::ReadOwner));
        QVERIFY(!IR::rotateFile(target, IR::Direction::Left).ok);
        QCOMPARE(slurp(target), before);
        QVERIFY(QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
        // a folder without write permission cannot host the temporary file
        const QString sub = dir_.filePath(u"ro"_s); QVERIFY(QDir().mkpath(sub));
        const QString inside = sub + u"/a.png"_s; QVERIFY(stored().save(inside, "PNG"));
        const QByteArray insideBytes = slurp(inside);
        chmod(sub.toLocal8Bit().constData(), 0500);
        const IR::Outcome ro = IR::rotateFile(inside, IR::Direction::Left);
        chmod(sub.toLocal8Bit().constData(), 0700);
        QVERIFY(!ro.ok);
        QCOMPARE(slurp(inside), insideBytes);
        QVERIFY(IR::temporariesIn(sub).isEmpty());
        // a relative path, a folder
        QVERIFY(!IR::rotateFile(u"a.png"_s, IR::Direction::Left).ok);
        QVERIFY(!IR::rotateFile(sub, IR::Direction::Left).ok);
    }

    void aFullDiskLeavesTheOriginalAndNoTemporary_data() {
        QTest::addColumn<QString>("kind"); QTest::addColumn<qint64>("limit");
        for(const QString& k : {u"png"_s, u"jpg"_s}) for(qint64 l : {qint64(0), qint64(10), qint64(100)}) QTest::newRow(qPrintable(k + u"-"_s + QString::number(l))) << k << l;
    }
    void aFullDiskLeavesTheOriginalAndNoTemporary() {
        QFETCH(QString, kind); QFETCH(qint64, limit);
        const QString path = fresh(kind);
        QVERIFY(stored(64, 48).save(path, kind == u"png"_s ? "PNG" : "JPEG", 100));
        const QByteArray before = slurp(path);
        const QDateTime mtime = QFileInfo(path).lastModified();
        IR::setWriteLimitForTesting(limit);
        const IR::Outcome r = IR::rotateFile(path, IR::Direction::Left);
        IR::setWriteLimitForTesting(-1);
        QVERIFY(!r.ok);
        QVERIFY(!r.message.isEmpty());
        QCOMPARE(slurp(path), before);
        QCOMPARE(QFileInfo(path).lastModified(), mtime);
        QVERIFY2(leftovers().isEmpty(), "the temporary file of a failed write is removed");
        QCOMPARE(QDir(dir_.path()).entryList(QDir::Files | QDir::Hidden).filter(u".rotate"_s).size(), 0);
    }

    void aFileChangedByAnotherProgramMeanwhileIsNotReplaced() {
        const QString path = fresh(u"png"_s);
        QVERIFY(stored().save(path, "PNG"));
        QByteArray edited;
        IR::setBeforeReplaceHookForTesting([&](const QString& temp) {
            QVERIFY(QFileInfo(temp).exists());
            QVERIFY(QFileInfo(temp).path() == QFileInfo(path).path());   // the same folder: rename(2) is atomic
            QVERIFY(QFileInfo(temp).fileName().startsWith(u"."_s));
            QFile f(path); QVERIFY(f.open(QIODevice::Append)); f.write("more");   // somebody appends: size and mtime change
            f.close();
            edited = slurp(path);
        });
        const IR::Outcome r = IR::rotateFile(path, IR::Direction::Left);
        IR::setBeforeReplaceHookForTesting({});
        QVERIFY(!r.ok);
        QCOMPARE(slurp(path), edited);
        QVERIFY(leftovers().isEmpty());
        // the same for a swap of the file by a rename of another one onto it
        const QString path2 = fresh(u"png"_s);
        QVERIFY(stored().save(path2, "PNG"));
        const QString other = fresh(u"png"_s);
        QVERIFY(stored(7, 9).save(other, "PNG"));
        const QByteArray otherBytes = slurp(other);
        IR::setBeforeReplaceHookForTesting([&](const QString&) { QVERIFY(QFile::rename(other, path2) || (QFile::remove(path2) && QFile::rename(other, path2))); });
        const IR::Outcome r2 = IR::rotateFile(path2, IR::Direction::Left);
        IR::setBeforeReplaceHookForTesting({});
        QVERIFY(!r2.ok);
        QCOMPARE(slurp(path2), otherBytes);
        QVERIFY(leftovers().isEmpty());
    }

    void modeIsKeptModificationTimeMovesAndTheFolderGainsNothing() {
        const QString path = fresh(u"png"_s);
        QVERIFY(stored().save(path, "PNG"));
        QVERIFY(QFile::setPermissions(path, QFileDevice::Permissions(0x6000 | 0x0040 | 0x0004)));   // ReadOwner|WriteOwner|ReadGroup|ReadOther
        struct stat a; QVERIFY(stat(path.toLocal8Bit().constData(), &a) == 0);
        timespec old[2] = {{a.st_atim}, {a.st_mtim}}; old[1].tv_sec = time(nullptr) - 86400 * 40;   // an old photo
        QVERIFY(utimensat(AT_FDCWD, path.toLocal8Bit().constData(), old, 0) == 0);
        QVERIFY(setxattr(path.toLocal8Bit().constData(), "user.keep", "yes", 3, 0) == 0 || errno == ENOTSUP);
        const QStringList before = QDir(dir_.path()).entryList(QDir::Files | QDir::Hidden);
        QVERIFY(IR::rotateFile(path, IR::Direction::Right).ok);
        struct stat b; QVERIFY(stat(path.toLocal8Bit().constData(), &b) == 0);
        QCOMPARE(b.st_mode & 07777, a.st_mode & 07777);
        QCOMPARE(b.st_uid, a.st_uid);
        QVERIFY2(b.st_mtim.tv_sec >= time(nullptr) - 5, "the rotation is a modification: the date is now");
        char v[8] = {};
        if(getxattr(path.toLocal8Bit().constData(), "user.keep", v, 8) >= 0) QCOMPARE(QByteArray(v, 3), QByteArray("yes"));
        QCOMPARE(QDir(dir_.path()).entryList(QDir::Files | QDir::Hidden), before);
        // modified in the SAME second as the old one (a test, a script): the new time is still different (the thumbnail cache is keyed by the second)
        timespec fresh2[2] = {{a.st_atim}, {}}; clock_gettime(CLOCK_REALTIME, &fresh2[1]); fresh2[1].tv_nsec = 0;
        QVERIFY(utimensat(AT_FDCWD, path.toLocal8Bit().constData(), fresh2, 0) == 0);
        QVERIFY(IR::rotateFile(path, IR::Direction::Left).ok);
        struct stat c; QVERIFY(stat(path.toLocal8Bit().constData(), &c) == 0);
        QVERIFY(c.st_mtim.tv_sec > fresh2[1].tv_sec);
    }

    void rotatedOrientationSpotChecks() {
        QCOMPARE(IR::rotatedOrientation(1, IR::Direction::Left), 8);
        QCOMPARE(IR::rotatedOrientation(1, IR::Direction::Right), 6);
        QCOMPARE(IR::rotatedOrientation(6, IR::Direction::Left), 1);
        QCOMPARE(IR::rotatedOrientation(8, IR::Direction::Right), 1);
        QCOMPARE(IR::rotatedOrientation(3, IR::Direction::Left), 6);
        QCOMPARE(IR::rotatedOrientation(0, IR::Direction::Left), 0);
        QCOMPARE(IR::rotatedOrientation(9, IR::Direction::Right), 0);
        for(int o = 1; o <= 8; ++o) {   // four quarter turns are the identity, left undoes right
            int x = o; for(int i = 0; i < 4; ++i) x = IR::rotatedOrientation(x, IR::Direction::Left);
            QCOMPARE(x, o);
            QCOMPARE(IR::rotatedOrientation(IR::rotatedOrientation(o, IR::Direction::Left), IR::Direction::Right), o);
        }
    }
};

QTEST_GUILESS_MAIN(ImageRotateTest)
#include "tst_imagerotate.moc"
