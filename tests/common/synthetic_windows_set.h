// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// A SYNTHETIC "Windows" icon set for tests: the real role table of the app (names, aliases, file paths) but every file is an ICO the test
// generates itself (a solid colour per file, PNG frames 16/32/48/256). No Windows icon is used. It goes through the production code path:
// the manifest is replaced by the test hook (hashes recomputed, still verified), the files are written with the production stage/install
// functions into a private cache root and loaded with WindowsIcons::load(). Needs a build with EXPLORER_TEST_HOOKS.
#pragma once
#include "explorerwindowsicons.h"
#include "fake_server.h"
#include <QBuffer>
#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QImage>
#include <QTemporaryDir>

namespace SyntheticWindows {

inline QByteArray le(quint32 v, int bytes) { QByteArray b; for(int i = 0; i < bytes; ++i) b.append(char((v >> (8 * i)) & 0xff)); return b; }

inline QByteArray makeIco(const QColor& color, const QList<int>& sizes) {
    QList<QByteArray> frames;
    for(int s : sizes) {
        QImage image(s, s, QImage::Format_ARGB32);
        image.fill(color);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        frames << png;
    }
    QByteArray out = le(0, 2) + le(1, 2) + le(sizes.size(), 2);
    quint32 offset = 6 + 16 * sizes.size();
    for(int i = 0; i < sizes.size(); ++i) {
        const int s = sizes.at(i);
        const char dim = char(s >= 256 ? 0 : s);
        out += QByteArray(1, dim) + QByteArray(1, dim) + QByteArray(2, '\0') + le(1, 2) + le(32, 2) + le(frames.at(i).size(), 4) + le(offset, 4);
        offset += frames.at(i).size();
    }
    for(const QByteArray& f : frames) out += f;
    return out;
}

// A vivid colour per file of the manifest, its own hue: two files never look alike (and `folder` is never a Fluent colour by accident). Not a hash of
// the path: qHash differs from one process to another, and now and then gave two roles the same colour.
inline QColor colorFor(const QString& path) {
    const auto& files = PCManFM::WindowsIcons::manifest().files;
    int at = 0;
    while(at < files.size() && files.at(at).path != path) ++at;
    return QColor::fromHsv(at * 360 / (files.size() + 1), 230, 215);
}

class Set {
public:
    // `root` (optional): where the cache goes, e.g. <XDG_DATA_HOME>/explorerqt/icons-windows, so that a real child process finds it.
    explicit Set(const QString& root = QString()) {
        if(!dir_.isValid()) return;
        const PCManFM::WindowsIcons::Manifest real = PCManFM::WindowsIcons::manifest();
        PCManFM::WindowsIcons::Manifest m = real;
        QHash<QString, QByteArray> bytes;
        for(auto& f : m.files) {
            const QByteArray ico = makeIco(colorFor(f.path), {16, 32, 48, 256});
            bytes.insert(f.path, ico);
            f.size = ico.size();
            f.sha256 = PCManFM::WindowsIcons::sha256Hex(ico);
        }
        PCManFM::WindowsIcons::setManifestForTest(m);
        PCManFM::WindowsIcons::setCacheRootForTest(root.isEmpty() ? dir_.filePath(QStringLiteral("icons-windows")) : root);
        const QString stage = PCManFM::WindowsIcons::makeStageDir();
        if(stage.isEmpty()) return;
        for(const auto& f : std::as_const(m.files))
            if(!PCManFM::WindowsIcons::writeStagedFile(stage, f, bytes.value(f.path))) return;
        ok_ = PCManFM::WindowsIcons::installStagedCache(stage);
    }
    ~Set() {
        PCManFM::WindowsIcons::removeCache();
        PCManFM::WindowsIcons::setManifestForTest(PCManFM::WindowsIcons::Manifest());
        PCManFM::WindowsIcons::setCacheRootForTest(QString());
    }
    bool ok() const { return ok_; }
private:
    QTemporaryDir dir_;
    bool ok_ = false;
};

// The real role table served by a loopback HTTP server: what a download of the app talks to in the tests. Files are synthetic.
class Served {
public:
    Served() {
        if(!server.listening()) return;
        PCManFM::WindowsIcons::Manifest m = PCManFM::WindowsIcons::manifest();
        const QString commit = QStringLiteral("0123456789abcdef0123456789abcdef01234567");
        m.commit = commit; m.scheme = QStringLiteral("http"); m.host = QStringLiteral("127.0.0.1"); m.port = server.port();
        m.basePath = QStringLiteral("/Synthetic/") + commit + QLatin1Char('/');
        for(auto& f : m.files) {
            const QByteArray ico = makeIco(colorFor(f.path), {16, 32, 48, 256});
            files.insert(f.path, ico);
            f.size = ico.size();
            f.sha256 = PCManFM::WindowsIcons::sha256Hex(ico);
        }
        manifest = m;
        PCManFM::WindowsIcons::setManifestForTest(m);
        PCManFM::WindowsIcons::setCacheRootForTest(dir.filePath(QStringLiteral("icons-windows")));
        server.handler = [this, commit](const QString& path) {
            FakeReply r;
            const QString prefix = QStringLiteral("/Synthetic/") + commit + QLatin1Char('/');
            const QString rel = path.startsWith(prefix) ? path.mid(prefix.size()) : QString();
            if(!files.contains(rel)) { r.status = 404; return r; }
            r.body = files.value(rel);
            return r;
        };
    }
    ~Served() {
        PCManFM::WindowsIcons::removeCache();
        PCManFM::WindowsIcons::setManifestForTest(PCManFM::WindowsIcons::Manifest());
        PCManFM::WindowsIcons::setCacheRootForTest(QString());
    }
    bool ok() const { return server.listening() && dir.isValid(); }
    QTemporaryDir dir;
    FakeServer server;
    QHash<QString, QByteArray> files;
    PCManFM::WindowsIcons::Manifest manifest;
};

}   // namespace SyntheticWindows
