// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerimagerotate.h"

#include <QBuffer>
#include <QColorSpace>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QSet>
#include <QTransform>

#include <cerrno>
#include <ctime>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/xattr.h>
#include <unistd.h>

namespace PCManFM {
namespace ExplorerImageRotate {

namespace {
qint64 g_writeLimit = -1;
std::function<void(const QString&)> g_beforeReplace;
constexpr qint64 kMaxBytes = 512LL * 1024 * 1024;

bool supportsWriting(const char* format) {
    static const QSet<QByteArray> formats = [] {
        QSet<QByteArray> set;
        for(const QByteArray& f : QImageWriter::supportedImageFormats()) set.insert(f.toLower());
        return set;
    }();
    return formats.contains(QByteArray(format));
}
bool supportsReading(const char* format) {
    static const QSet<QByteArray> formats = [] {
        QSet<QByteArray> set;
        for(const QByteArray& f : QImageReader::supportedImageFormats()) set.insert(f.toLower());
        return set;
    }();
    return formats.contains(QByteArray(format));
}

// ---- EXIF orientation as a 2x2 matrix (stored pixel position -> displayed position; x right, y down) -------------------------------------------------------------
struct Mat { int a, b, c, d; };   // [[a b][c d]]
constexpr Mat kOrientation[9] = {
    {0, 0, 0, 0},
    {1, 0, 0, 1},      // 1 normal
    {-1, 0, 0, 1},     // 2 mirrored horizontally
    {-1, 0, 0, -1},    // 3 turned 180
    {1, 0, 0, -1},     // 4 mirrored vertically
    {0, 1, 1, 0},      // 5 transposed
    {0, -1, 1, 0},     // 6 turned 90 clockwise to be shown
    {0, -1, -1, 0},    // 7 transversed
    {0, 1, -1, 0},     // 8 turned 90 counter-clockwise to be shown
};
Mat times(const Mat& l, const Mat& r) { return {l.a * r.a + l.b * r.c, l.a * r.b + l.b * r.d, l.c * r.a + l.d * r.c, l.c * r.b + l.d * r.d}; }
bool same(const Mat& l, const Mat& r) { return l.a == r.a && l.b == r.b && l.c == r.c && l.d == r.d; }

// ---- big/little endian reads -------------------------------------------------------------------------------------------------------------------------------------
struct Bytes {
    const uchar* p; qsizetype n;
    bool le;
    bool has(qsizetype off, qsizetype len) const { return off >= 0 && len >= 0 && off <= n && len <= n - off; }
    quint16 u16(qsizetype o) const { return le ? quint16(p[o] | (p[o + 1] << 8)) : quint16((p[o] << 8) | p[o + 1]); }
    quint32 u32(qsizetype o) const { return le ? quint32(p[o]) | (quint32(p[o + 1]) << 8) | (quint32(p[o + 2]) << 16) | (quint32(p[o + 3]) << 24)
                                               : (quint32(p[o]) << 24) | (quint32(p[o + 1]) << 16) | (quint32(p[o + 2]) << 8) | quint32(p[o + 3]); }
};
void put16(QByteArray& out, quint16 v, bool le) { if(le) { out.append(char(v & 0xff)); out.append(char(v >> 8)); } else { out.append(char(v >> 8)); out.append(char(v & 0xff)); } }
void put32(QByteArray& out, quint32 v, bool le) {
    if(le) for(int i = 0; i < 4; ++i) out.append(char((v >> (8 * i)) & 0xff));
    else for(int i = 3; i >= 0; --i) out.append(char((v >> (8 * i)) & 0xff));
}

// ---- the JPEG segments up to the scan ---------------------------------------------------------------------------------------------------------------------------
struct Exif {
    bool found = false;
    qsizetype segment = -1;     // offset of the 0xFF of the APP1 marker
    qsizetype length = 0;       // the segment's length field (counts itself, not the marker)
    qsizetype tiff = -1;        // offset of the TIFF header (after "Exif\0\0")
    qsizetype tiffLength = 0;
};
struct Scan {
    bool ok = false;
    qsizetype insertAt = 2;     // where a new APP1 goes: after SOI and after a leading JFIF APP0
    Exif exif;
};
Scan scanJpeg(const QByteArray& jpeg) {
    Scan s;
    const uchar* p = reinterpret_cast<const uchar*>(jpeg.constData());
    const qsizetype n = jpeg.size();
    if(n < 4 || p[0] != 0xFF || p[1] != 0xD8) return s;
    qsizetype i = 2;
    bool first = true;
    while(i + 2 <= n) {
        if(p[i] != 0xFF) return s;
        while(i + 1 < n && p[i + 1] == 0xFF) ++i;   // fill bytes
        if(i + 1 >= n) return s;
        const int marker = p[i + 1];
        if(marker == 0xDA || marker == 0xD9) { s.ok = true; return s; }   // the scan (or the end): nothing after it is looked at
        if(marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8) || marker == 0x00) { i += 2; continue; }
        if(i + 4 > n) return s;
        const qsizetype len = (p[i + 2] << 8) | p[i + 3];
        if(len < 2 || i + 2 + len > n) return s;
        const qsizetype data = i + 4, dataLen = len - 2;
        if(marker == 0xE0 && first && dataLen >= 5 && memcmp(p + data, "JFIF\0", 5) == 0) s.insertAt = i + 2 + len;
        if(marker == 0xE1 && !s.exif.found && dataLen >= 6 && memcmp(p + data, "Exif\0\0", 6) == 0) {
            s.exif.found = true; s.exif.segment = i; s.exif.length = len; s.exif.tiff = data + 6; s.exif.tiffLength = dataLen - 6;
        }
        first = false;
        i += 2 + len;
    }
    return s;
}

struct Ifd0 {
    bool ok = false;
    bool le = false;
    qsizetype ifd = 0;          // offset of IFD0 inside the TIFF block
    quint16 count = 0;
    qsizetype orientationEntry = -1;   // offset (TIFF block) of the entry, -1 = none
};
Ifd0 readIfd0(const QByteArray& jpeg, const Exif& e) {
    Ifd0 r;
    const uchar* base = reinterpret_cast<const uchar*>(jpeg.constData()) + e.tiff;
    if(e.tiffLength < 8) return r;
    Bytes b{base, e.tiffLength, true};
    if(base[0] == 'I' && base[1] == 'I') b.le = true; else if(base[0] == 'M' && base[1] == 'M') b.le = false; else return r;
    if(b.u16(2) != 42) return r;
    const quint32 off = b.u32(4);
    if(!b.has(off, 2)) return r;
    r.le = b.le; r.ifd = off; r.count = b.u16(off);
    if(!b.has(off + 2, qsizetype(r.count) * 12 + 4)) return r;
    for(quint16 k = 0; k < r.count; ++k) {
        const qsizetype entry = off + 2 + qsizetype(k) * 12;
        if(b.u16(entry) == 0x0112) { r.orientationEntry = entry; break; }
    }
    r.ok = true;
    return r;
}

struct Identity {
    dev_t dev = 0; ino_t ino = 0; qint64 size = -1; timespec mtime{};
    bool operator==(const Identity& o) const { return dev == o.dev && ino == o.ino && size == o.size && mtime.tv_sec == o.mtime.tv_sec && mtime.tv_nsec == o.mtime.tv_nsec; }
};
Identity identityOf(const struct stat& st) { Identity i; i.dev = st.st_dev; i.ino = st.st_ino; i.size = st.st_size; i.mtime = st.st_mtim; return i; }

bool writeAll(int fd, const QByteArray& data) {
    qint64 done = 0;
    while(done < data.size()) {
        qint64 chunk = qMin<qint64>(data.size() - done, 1 << 20);
        if(g_writeLimit >= 0) {
            if(done >= g_writeLimit) { errno = ENOSPC; return false; }
            chunk = qMin<qint64>(chunk, g_writeLimit - done);
        }
        const ssize_t w = ::write(fd, data.constData() + done, size_t(chunk));
        if(w < 0) { if(errno == EINTR) continue; return false; }
        if(w == 0) { errno = ENOSPC; return false; }
        done += w;
    }
    if(g_writeLimit >= 0 && done >= g_writeLimit) { errno = ENOSPC; return false; }   // a limit equal to the size is a full disk as well
    return true;
}

void copyAttributes(int from, int to) {
    const ssize_t size = flistxattr(from, nullptr, 0);
    if(size <= 0) return;
    QByteArray names(size, '\0');
    if(flistxattr(from, names.data(), size_t(size)) != size) return;
    for(const QByteArray& name : names.split('\0')) {
        if(name.isEmpty() || name.startsWith("security.")) continue;   // labels come with the new file's context
        const ssize_t vs = fgetxattr(from, name.constData(), nullptr, 0);
        if(vs < 0) continue;
        QByteArray value(vs, '\0');
        if(vs > 0 && fgetxattr(from, name.constData(), value.data(), size_t(vs)) != vs) continue;
        fsetxattr(to, name.constData(), value.constData(), size_t(vs), 0);   // best effort
    }
}

// ---- the pixel path (PNG, BMP, WebP, TIFF) ----------------------------------------------------------------------------------------------------------------------
bool pngIsAnimated(const QByteArray& d) {
    qsizetype i = 8;
    while(i + 12 <= d.size()) {
        const quint32 len = (quint8(d[i]) << 24) | (quint8(d[i + 1]) << 16) | (quint8(d[i + 2]) << 8) | quint8(d[i + 3]);
        const QByteArray type = d.mid(i + 4, 4);
        if(type == "acTL") return true;
        if(type == "IDAT" || type == "IEND") return false;
        i += 12 + qsizetype(len);
    }
    return false;
}
bool webpIsAnimated(const QByteArray& d) {
    // RIFF....WEBPVP8X<size><flags>: bit 1 (0x02) = animation
    return d.size() >= 21 && d.mid(12, 4) == "VP8X" && (quint8(d[20]) & 0x02);
}
const char* formatName(Kind k) {
    switch(k) {
    case Kind::Png: return "png";
    case Kind::Bmp: return "bmp";
    case Kind::Webp: return "webp";
    case Kind::Tiff: return "tiff";
    default: return nullptr;
    }
}
QImage turned(const QImage& img, Direction d) {
    QImage out = img.transformed(QTransform().rotate(d == Direction::Left ? -90 : 90));   // quarter turns are exact in Qt (no resampling)
    for(const QString& key : img.textKeys()) out.setText(key, img.text(key));
    out.setColorSpace(img.colorSpace());
    out.setDotsPerMeterX(img.dotsPerMeterY());
    out.setDotsPerMeterY(img.dotsPerMeterX());
    return out;
}
QImage canonical(const QImage& img) { return img.format() == QImage::Format_RGBA8888 ? img : img.convertToFormat(QImage::Format_RGBA8888); }

// bytes in -> bytes out for the pixel path. `error` set when not possible.
bool rotatePixels(const QByteArray& data, Kind kind, Direction d, QByteArray* out, QString* error) {
    const char* fmt = formatName(kind);
    if(!fmt || !supportsWriting(fmt) || !supportsReading(fmt)) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Tipo de arquivo não suportado para girar."); return false; }
    if((kind == Kind::Png && pngIsAnimated(data)) || (kind == Kind::Webp && webpIsAnimated(data))) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Imagem animada ou com várias páginas: não suportado."); return false; }
    QImage img;
    {
        QBuffer in; in.setData(data); in.open(QIODevice::ReadOnly);
        QImageReader reader(&in, fmt);
        reader.setAutoTransform(true);   // a stored orientation is baked into the pixels: the writer does not keep the tag
        if(reader.imageCount() > 1) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Imagem animada ou com várias páginas: não suportado."); return false; }
        img = reader.read();
    }
    if(img.isNull()) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "A imagem está danificada ou não pode ser lida com segurança."); return false; }
    const QImage rotated = turned(img, d);
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, fmt);
    if(kind == Kind::Webp) writer.setQuality(100);   // Qt's WebP writer is lossless at 100: no second lossy pass
    if(!writer.write(rotated)) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Não foi possível codificar a imagem girada."); return false; }
    buffer.close();
    // check before anything touches the disk: the new bytes read back as the rotated picture
    QBuffer check; check.setData(buffer.data()); check.open(QIODevice::ReadOnly);
    QImageReader back(&check, fmt);
    const QImage again = back.read();
    if(again.isNull() || again.size() != QSize(img.height(), img.width()) || canonical(again) != canonical(rotated)) {
        *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "A imagem girada não passou na verificação; o original não foi alterado."); return false;
    }
    *out = buffer.data();
    return true;
}

bool rotateJpeg(const QByteArray& data, Direction d, QByteArray* out, QString* error) {
    if(!supportsReading("jpeg")) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Tipo de arquivo não suportado para girar."); return false; }
    // the picture must decode (a damaged file is not touched) and its displayed size is what the check below compares
    QImage before;
    {
        QBuffer in; in.setData(data); in.open(QIODevice::ReadOnly);
        QImageReader reader(&in, "jpeg");
        reader.setAutoTransform(true);
        before = reader.read();
    }
    if(before.isNull()) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "A imagem está danificada ou não pode ser lida com segurança."); return false; }
    if(!jpegRotateOrientation(data, d, out, error)) return false;
    QBuffer in; in.setData(*out); in.open(QIODevice::ReadOnly);
    QImageReader reader(&in, "jpeg");
    reader.setAutoTransform(true);
    const QImage after = reader.read();
    if(after.isNull() || after.size() != QSize(before.height(), before.width())) {
        *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "A imagem girada não passou na verificação; o original não foi alterado."); return false;
    }
    return true;
}

}  // namespace

Kind kindOfMime(const QByteArray& mime) {
    if(mime == "image/jpeg") return supportsReading("jpeg") ? Kind::Jpeg : Kind::Unsupported;
    if(mime == "image/png") return supportsWriting("png") ? Kind::Png : Kind::Unsupported;
    if(mime == "image/bmp" || mime == "image/x-bmp" || mime == "image/x-ms-bmp") return supportsWriting("bmp") ? Kind::Bmp : Kind::Unsupported;
    if(mime == "image/webp") return supportsWriting("webp") ? Kind::Webp : Kind::Unsupported;
    if(mime == "image/tiff") return supportsWriting("tiff") ? Kind::Tiff : Kind::Unsupported;
    return Kind::Unsupported;
}

Kind kindOfData(const QByteArray& head) {
    if(head.size() >= 3 && quint8(head[0]) == 0xFF && quint8(head[1]) == 0xD8 && quint8(head[2]) == 0xFF) return Kind::Jpeg;
    if(head.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8))) return Kind::Png;
    if(head.startsWith("BM")) return Kind::Bmp;
    if(head.size() >= 12 && head.startsWith("RIFF") && head.mid(8, 4) == "WEBP") return Kind::Webp;
    if(head.startsWith(QByteArray("II*\0", 4)) || head.startsWith(QByteArray("MM\0*", 4))) return Kind::Tiff;
    return Kind::Unsupported;
}

bool anySupported(const QList<QByteArray>& mimes) {
    for(const QByteArray& m : mimes) if(kindOfMime(m) != Kind::Unsupported) return true;
    return false;
}

int rotatedOrientation(int orientation, Direction direction) {
    if(orientation < 1 || orientation > 8) return 0;
    // turning the shown picture 90 degrees: counter-clockwise (x, y) -> (y, -x), clockwise (x, y) -> (-y, x); the new orientation is that applied after the old one
    const Mat turn = direction == Direction::Left ? Mat{0, 1, -1, 0} : Mat{0, -1, 1, 0};
    const Mat wanted = times(turn, kOrientation[orientation]);
    for(int o = 1; o <= 8; ++o) if(same(kOrientation[o], wanted)) return o;
    return 0;
}

int jpegOrientation(const QByteArray& jpeg) {
    const Scan s = scanJpeg(jpeg);
    if(!s.ok) return -1;
    if(!s.exif.found) return 0;
    const Ifd0 ifd = readIfd0(jpeg, s.exif);
    if(!ifd.ok) return -1;
    if(ifd.orientationEntry < 0) return 0;
    const Bytes b{reinterpret_cast<const uchar*>(jpeg.constData()) + s.exif.tiff, s.exif.tiffLength, ifd.le};
    if(b.u16(ifd.orientationEntry + 2) != 3 || b.u32(ifd.orientationEntry + 4) != 1) return -1;
    return b.u16(ifd.orientationEntry + 8);
}

bool jpegRotateOrientation(const QByteArray& jpeg, Direction direction, QByteArray* out, QString* error) {
    const Scan s = scanJpeg(jpeg);
    if(!s.ok) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "A imagem está danificada ou não pode ser lida com segurança."); return false; }
    const auto bad = [&] { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Os metadados EXIF da foto estão danificados; o arquivo não foi alterado."); return false; };
    if(!s.exif.found) {   // no EXIF at all: a minimal APP1 (the orientation is the only entry) right after SOI / the JFIF segment
        QByteArray seg;
        seg.append(char(0xFF)); seg.append(char(0xE1));
        put16(seg, 2 + 6 + 8 + 2 + 12 + 4, false);
        seg.append("Exif\0\0", 6);
        seg.append("II", 2); put16(seg, 42, true); put32(seg, 8, true);
        put16(seg, 1, true);
        put16(seg, 0x0112, true); put16(seg, 3, true); put32(seg, 1, true); put16(seg, quint16(rotatedOrientation(1, direction)), true); put16(seg, 0, true);
        put32(seg, 0, true);
        *out = jpeg.left(s.insertAt) + seg + jpeg.mid(s.insertAt);
        return true;
    }
    const Ifd0 ifd = readIfd0(jpeg, s.exif);
    if(!ifd.ok) return bad();
    const Bytes b{reinterpret_cast<const uchar*>(jpeg.constData()) + s.exif.tiff, s.exif.tiffLength, ifd.le};
    if(ifd.orientationEntry >= 0) {   // the tag is there: two bytes change, in the copy
        if(b.u16(ifd.orientationEntry + 2) != 3 || b.u32(ifd.orientationEntry + 4) != 1) return bad();
        const int now = b.u16(ifd.orientationEntry + 8);
        const int next = rotatedOrientation(now, direction);
        if(next == 0) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "A orientação gravada na foto é inválida; o arquivo não foi alterado."); return false; }
        *out = jpeg;
        char* at = out->data() + s.exif.tiff + ifd.orientationEntry + 8;
        if(ifd.le) { at[0] = char(next & 0xff); at[1] = char(next >> 8); } else { at[0] = char(next >> 8); at[1] = char(next & 0xff); }
        return true;
    }
    // EXIF without the tag: IFD0 is copied to the END of the TIFF block with the new entry in its sorted place (the offsets of every other value stay valid),
    // the header points at the copy. Only this segment grows.
    QByteArray tiff = jpeg.mid(s.exif.tiff, s.exif.tiffLength);
    if(tiff.size() % 2) tiff.append('\0');
    const quint32 newIfd = quint32(tiff.size());
    QByteArray block;
    put16(block, quint16(ifd.count + 1), ifd.le);
    bool added = false;
    for(quint16 k = 0; k < ifd.count; ++k) {
        const qsizetype entry = ifd.ifd + 2 + qsizetype(k) * 12;
        if(!added && b.u16(entry) > 0x0112) {
            put16(block, 0x0112, ifd.le); put16(block, 3, ifd.le); put32(block, 1, ifd.le); put16(block, quint16(rotatedOrientation(1, direction)), ifd.le); put16(block, 0, ifd.le);
            added = true;
        }
        block.append(jpeg.constData() + s.exif.tiff + entry, 12);
    }
    if(!added) { put16(block, 0x0112, ifd.le); put16(block, 3, ifd.le); put32(block, 1, ifd.le); put16(block, quint16(rotatedOrientation(1, direction)), ifd.le); put16(block, 0, ifd.le); }
    block.append(jpeg.constData() + s.exif.tiff + ifd.ifd + 2 + qsizetype(ifd.count) * 12, 4);   // the pointer to IFD1 (thumbnail) stays
    tiff.append(block);
    const qsizetype segLength = 2 + 6 + tiff.size();
    if(segLength > 0xFFFF) { *error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Os metadados EXIF da foto não têm espaço para a orientação; o arquivo não foi alterado."); return false; }
    // header: the new offset of IFD0
    QByteArray off; put32(off, newIfd, ifd.le);
    tiff.replace(4, 4, off);
    QByteArray seg;
    seg.append(char(0xFF)); seg.append(char(0xE1)); put16(seg, quint16(segLength), false);
    seg.append("Exif\0\0", 6); seg.append(tiff);
    *out = jpeg.left(s.exif.segment) + seg + jpeg.mid(s.exif.segment + 2 + s.exif.length);
    return true;
}

Outcome rotateFile(const QString& path, Direction direction) {
    Outcome r;
    const auto fail = [&r](const QString& m) { r.ok = false; r.message = m; return r; };
    if(path.isEmpty() || !QDir::isAbsolutePath(path)) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Não foi possível ler o arquivo."));
    const QByteArray enc = QFile::encodeName(path);
    struct stat st;
    if(lstat(enc.constData(), &st) != 0) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Não foi possível ler o arquivo."));
    if(S_ISLNK(st.st_mode)) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "É um link simbólico; o arquivo não foi alterado."));
    if(!S_ISREG(st.st_mode)) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Não é um arquivo comum."));
    if(st.st_size > kMaxBytes) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "O arquivo é grande demais para girar."));
    if(access(enc.constData(), W_OK) != 0) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "O arquivo é somente leitura."));
    const QString folder = QFileInfo(path).absolutePath();
    const QByteArray folderEnc = QFile::encodeName(folder);
    if(access(folderEnc.constData(), W_OK | X_OK) != 0) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Sem permissão para gravar nesta pasta."));
    const Identity original = identityOf(st);

    const int in = open(enc.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if(in < 0) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Não foi possível ler o arquivo."));
    struct stat st2;
    QByteArray data;
    bool readOk = fstat(in, &st2) == 0 && identityOf(st2) == original;
    if(readOk) {
        data.resize(qsizetype(st2.st_size));
        qsizetype done = 0;
        while(done < data.size()) {
            const ssize_t n = ::read(in, data.data() + done, size_t(data.size() - done));
            if(n < 0 && errno == EINTR) continue;
            if(n <= 0) { readOk = false; break; }
            done += n;
        }
        if(done != data.size()) readOk = false;
    }
    ::close(in);
    if(!readOk) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Não foi possível ler o arquivo."));

    const Kind kind = kindOfData(data.left(16));
    QByteArray rotated;
    QString error;
    bool ok = false;
    if(kind == Kind::Jpeg) ok = rotateJpeg(data, direction, &rotated, &error);
    else if(kind == Kind::Unsupported) error = QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Tipo de arquivo não suportado para girar.");
    else ok = rotatePixels(data, kind, direction, &rotated, &error);
    if(!ok) return fail(error);

    // the temporary file: same folder (same file system: rename(2) is atomic), hidden, exclusive, the original's mode / owner / attributes
    QByteArray temp = folderEnc + "/.rotate-XXXXXX";
    const int out = mkstemp(temp.data());
    if(out < 0) return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Sem permissão para gravar nesta pasta."));
    const auto discard = [&](const QString& why) { ::close(out); ::unlink(temp.constData()); return fail(why); };
    const int srcAttr = open(enc.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if(fchmod(out, st.st_mode & 07777) != 0) { if(srcAttr >= 0) ::close(srcAttr); return discard(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Não foi possível gravar a imagem girada; o original não foi alterado.")); }
    if(fchown(out, st.st_uid, st.st_gid) != 0) { /* not the owner (group member): the file keeps the user's own */ }
    if(srcAttr >= 0) { copyAttributes(srcAttr, out); ::close(srcAttr); }
    if(!writeAll(out, rotated) || fsync(out) != 0) return discard(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Não foi possível gravar a imagem girada (disco cheio ou sem permissão); o original não foi alterado."));
    // modification time = now (Windows updates it when it turns a picture), and never equal to the old second: thumbnails are cached by that time
    timespec now; clock_gettime(CLOCK_REALTIME, &now);
    if(now.tv_sec <= original.mtime.tv_sec) { now.tv_sec = original.mtime.tv_sec + 1; now.tv_nsec = 0; }
    const timespec times[2] = {{0, UTIME_OMIT}, now};
    futimens(out, times);
    ::close(out);

    // the file read back from the disk is the rotated picture
    {
        QFile written(QFile::decodeName(temp));
        const QByteArray onDisk = written.open(QIODevice::ReadOnly) ? written.readAll() : QByteArray();
        if(onDisk != rotated) { ::unlink(temp.constData()); return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "A imagem girada não passou na verificação; o original não foi alterado.")); }
    }
    if(g_beforeReplace) g_beforeReplace(QFile::decodeName(temp));
    // somebody else changed or replaced the file while we worked: nothing is replaced
    struct stat st3;
    if(lstat(enc.constData(), &st3) != 0 || !(identityOf(st3) == original)) {
        ::unlink(temp.constData());
        return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "O arquivo foi modificado por outro programa durante a operação; nada foi alterado."));
    }
    if(rename(temp.constData(), enc.constData()) != 0) {
        ::unlink(temp.constData());
        return fail(QCoreApplication::translate("PCManFM::ExplorerImageRotate", "Não foi possível substituir o arquivo; o original não foi alterado."));
    }
    const int dir = open(folderEnc.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if(dir >= 0) { fsync(dir); ::close(dir); }
    r.ok = true;
    return r;
}

void setWriteLimitForTesting(qint64 bytes) { g_writeLimit = bytes; }
void setBeforeReplaceHookForTesting(std::function<void(const QString&)> hook) { g_beforeReplace = std::move(hook); }
QStringList temporariesIn(const QString& folder) {
    QStringList out;
    const QDir dir(folder);
    for(const QString& name : dir.entryList({QStringLiteral(".rotate-*")}, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot)) out << name;
    return out;
}

}  // namespace ExplorerImageRotate
}  // namespace PCManFM
