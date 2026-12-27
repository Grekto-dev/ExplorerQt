// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Windows icon theme: manifest, cache, downloader and the live theme -- against a loopback HTTP server and SYNTHETIC icons.
// No Windows icon is used or needed by this test; the hashes of the synthetic files are verified exactly like the real ones (the hook
// swaps the manifest and the endpoint only).
#include "explorericons.h"
#include "exploreranimation.h"
#include "explorerwindowsicondownload.h"
#include "explorerwindowsicons.h"
#include "fake_server.h"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QApplication>
#include <sys/stat.h>
#include <unistd.h>

using namespace PCManFM;
using Result = WindowsIconDownloader::Result;

namespace {
QByteArray le(quint32 v, int bytes) { QByteArray b; for(int i = 0; i < bytes; ++i) b.append(char((v >> (8 * i)) & 0xff)); return b; }

// A real ICO container with PNG-compressed frames, every pixel `color`.
QByteArray makeIco(const QColor& color, const QList<int>& sizes) {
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
        out += char(s >= 256 ? 0 : s) + QByteArray(1, char(s >= 256 ? 0 : s)) + QByteArray(2, '\0') + le(1, 2) + le(32, 2) + le(frames.at(i).size(), 4) + le(offset, 4);
        offset += frames.at(i).size();
    }
    for(const QByteArray& f : frames) out += f;
    return out;
}

struct Fixture {
    QHash<QString, QByteArray> files;   // repository path -> bytes
    WindowsIcons::Manifest manifest;
};
}   // namespace

class WindowsIconsTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    QString cache_;
    FakeServer* server_ = nullptr;
    Fixture fx_;
    const QString commit_ = QStringLiteral("0123456789abcdef0123456789abcdef01234567");
    const QColor red_{200, 30, 30}, blue_{30, 30, 200}, green_{30, 180, 30}, yellow_{220, 200, 30};

    static WindowsIcons::FileEntry entryOf(const QString& path, const QByteArray& data) {
        WindowsIcons::FileEntry e;
        e.path = path; e.size = data.size(); e.sha256 = WindowsIcons::sha256Hex(data);
        return e;
    }
    void buildFixture() {
        fx_ = Fixture();
        fx_.files.insert(QStringLiteral("Icons/folders/folder.ico"), makeIco(red_, {16, 32, 48, 256}));
        fx_.files.insert(QStringLiteral("Icons/files/generic.ico"), makeIco(blue_, {16, 32, 48}));
        fx_.files.insert(QStringLiteral("Icons/devices/drives/drive.ico"), makeIco(green_, {16, 32}));
        fx_.files.insert(QStringLiteral("Icons/objects/recyclebinempty.ico"), makeIco(yellow_, {16, 32, 256}));
        WindowsIcons::Manifest& m = fx_.manifest;
        m.repository = QStringLiteral("https://github.com/example/synthetic");
        m.commit = commit_;
        m.scheme = QStringLiteral("http");
        m.host = QStringLiteral("127.0.0.1");
        m.port = server_->port();
        m.basePath = QStringLiteral("/Synthetic/") + commit_ + QLatin1Char('/');
        m.maxFileBytes = 512 * 1024;
        m.maxTotalBytes = 8 * 1024 * 1024;
        const QStringList order = {QStringLiteral("Icons/folders/folder.ico"), QStringLiteral("Icons/files/generic.ico"),
                                   QStringLiteral("Icons/devices/drives/drive.ico"), QStringLiteral("Icons/objects/recyclebinempty.ico")};
        for(const QString& p : order) m.files.append(entryOf(p, fx_.files.value(p)));
        const auto role = [&](const QString& name, const QString& file, const QStringList& aliases) {
            m.roleNames << name; m.roles.insert(name, file);
            for(const QString& a : aliases) m.roles.insert(a, file);
        };
        role(QStringLiteral("folder"), order.at(0), {QStringLiteral("inode-directory")});
        role(QStringLiteral("document-generic"), order.at(1), {QStringLiteral("text-x-generic")});
        role(QStringLiteral("drive"), order.at(2), {QStringLiteral("drive-harddisk")});
        role(QStringLiteral("trash"), order.at(3), {QStringLiteral("user-trash")});
        WindowsIcons::setManifestForTest(m);
        server_->handler = [this](const QString& path) {
            const QString prefix = QStringLiteral("/Synthetic/") + commit_ + QLatin1Char('/');
            FakeReply r;
            const QString rel = path.startsWith(prefix) ? path.mid(prefix.size()) : QString();
            if(!fx_.files.contains(rel)) { r.status = 404; return r; }
            r.body = fx_.files.value(rel);
            return r;
        };
    }
    QString stageLeftovers() const {
        QStringList left;
        for(const QString& n : QDir(root_.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot))
            if(n.startsWith(QStringLiteral("icons-windows.")) ) left << n;
        return left.join(QLatin1Char(','));
    }
    struct Outcome { Result result = Result::None; QString path, detail; int progress = 0; bool finished = false; };
    Outcome download(int perFileMs = 4000, int totalMs = 20000, const std::function<void(WindowsIconDownloader&, QSignalSpy&)>& during = {}) {
        Outcome o;
        WindowsIconDownloader dl;
        dl.setTimeouts(perFileMs, totalMs);
        QSignalSpy finished(&dl, &WindowsIconDownloader::finished);
        QSignalSpy progress(&dl, &WindowsIconDownloader::progress);
        dl.start();
        if(during) during(dl, progress);
        if(finished.isEmpty()) finished.wait(30000);
        o.finished = !finished.isEmpty();
        o.result = dl.result(); o.path = dl.failedPath(); o.detail = dl.detail(); o.progress = progress.count();
        return o;
    }
    void verifyNothingAppliedAndNothingLeft(const char* what) {
        QVERIFY2(WindowsIcons::cacheState() == WindowsIcons::CacheState::Absent, what);
        QVERIFY2(!WindowsIcons::loaded(), what);
        QVERIFY2(stageLeftovers().isEmpty(), qPrintable(QStringLiteral("%1: leftovers %2").arg(QLatin1String(what), stageLeftovers())));
    }
    static QRgb centre(const QImage& image) { return image.convertToFormat(QImage::Format_ARGB32).pixel(image.width() / 2, image.height() / 2); }
    static bool near(QRgb px, const QColor& c) { return qAbs(qRed(px) - c.red()) <= 3 && qAbs(qGreen(px) - c.green()) <= 3 && qAbs(qBlue(px) - c.blue()) <= 3 && qAlpha(px) > 240; }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        qputenv("EXPLORER_ICON_SET", "");
    }
    void init() {
        server_ = new FakeServer(this);
        QVERIFY(server_->listening());
        cache_ = root_.filePath(QStringLiteral("icons-windows"));
        WindowsIcons::setCacheRootForTest(cache_);
        buildFixture();
        ExplorerIcons::setWindowsSetPreferred(false);
        ExplorerIcons::setDownloadedIconsPreferred(true);   // these tests are about the downloaded layer; the default order: tst_windowstheme
    }
    void cleanup() {
        ExplorerIcons::setDownloadedIconsPreferred(false);
        ExplorerIcons::setWindowsSetPreferred(false);
        WindowsIcons::removeCache();
        for(const QString& n : QDir(root_.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot)) { QDir d(root_.filePath(n)); if(d.exists()) d.removeRecursively(); else QFile::remove(root_.filePath(n)); }
        WindowsIcons::setManifestForTest(WindowsIcons::Manifest());
        delete server_; server_ = nullptr;
        ExplorerIcons::installTheme();
    }

    // ---- the manifest compiled into the app ------------------------------------------------------------------------------------
    void theCompiledInManifestIsPinnedAndSmall() {
        WindowsIcons::setManifestForTest(WindowsIcons::Manifest());
        const WindowsIcons::Manifest& m = WindowsIcons::manifest();
        QVERIFY(m.valid());
        QCOMPARE(m.scheme, QStringLiteral("https"));
        QCOMPARE(m.host, QStringLiteral("raw.githubusercontent.com"));
        QCOMPARE(m.commit, QStringLiteral("9442e3ef014520d4337409a24be10b970a36d66b"));
        QCOMPARE(m.basePath, QStringLiteral("/HaydenReeve/WindowsIcons/9442e3ef014520d4337409a24be10b970a36d66b/"));
        QVERIFY2(m.files.size() >= 30 && m.files.size() <= 120, qPrintable(QString::number(m.files.size())));   // the subset the app uses, never the 521
        QCOMPARE(m.files.size(), 40);   // w41: 41 -> 40, the system-drive file (the Windows logo) left the download
        qint64 total = 0;
        for(const auto& f : m.files) {
            QVERIFY2(f.sha256.size() == 64, qPrintable(f.path));
            QVERIFY2(f.size > 0 && f.size <= 512 * 1024, qPrintable(f.path));
            QVERIFY2(f.path.startsWith(QStringLiteral("Icons/")) && f.path.endsWith(QStringLiteral(".ico")), qPrintable(f.path));
            QVERIFY2(m.urlFor(f.path).startsWith(QStringLiteral("https://raw.githubusercontent.com/HaydenReeve/WindowsIcons/9442e3ef014520d4337409a24be10b970a36d66b/Icons/")), qPrintable(f.path));
            total += f.size;
        }
        QVERIFY2(total < 6 * 1024 * 1024, "a few MB, not the 83 MB of the repository");
        QVERIFY(WindowsIcons::endpointAllowed(m));
        for(const char* role : {"folder", "documents", "downloads", "computer", "trash", "user-trash-full", "inode-directory", "drive"})
            QVERIFY2(m.roles.contains(QString::fromLatin1(role)), role);
        QVERIFY(!m.roles.contains(QStringLiteral("drive-system")));   // the system drive is the project's own art (tst_tuxdrive), never a downloaded file
        for(const auto& f : m.files) QVERIFY2(!f.path.endsWith(QStringLiteral("drives/windows.ico")), qPrintable(f.path));
    }
    void aManifestOutsideThePolicyIsRefused() {
        WindowsIcons::setManifestForTest(WindowsIcons::Manifest());
        QFile f(QStringLiteral(":/data/windows-icons-manifest.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray good = f.readAll();
        QVERIFY(WindowsIcons::parseManifest(good).valid());
        const auto bad = [&](const QByteArray& from, const QByteArray& to, const char* why) {
            QByteArray text = good; text.replace(from, to);
            QString error;
            QVERIFY2(!WindowsIcons::parseManifest(text, &error).valid(), why);
        };
        bad("\"scheme\": \"https\"", "\"scheme\": \"http\"", "http downgrade");
        bad("\"host\": \"raw.githubusercontent.com\"", "\"host\": \"example.com\"", "host outside the allow list");
        bad("\"host\": \"raw.githubusercontent.com\"", "\"host\": \"raw.githubusercontent.com.evil.example\"", "look-alike host");
        bad("\"base_path\": \"/HaydenReeve/", "\"base_path\": \"/Other/", "another repository");
        bad("\"path\": \"Icons/folders/folder.ico\"", "\"path\": \"Icons/../etc/passwd.ico\"", "path traversal");
        bad("\"path\": \"Icons/folders/folder.ico\"", "\"path\": \"/Icons/folders/folder.ico\"", "absolute path");
        bad("\"path\": \"Icons/folders/folder.ico\"", "\"path\": \"Icons/folders/folder.ico?x=1\"", "query string");
        bad("\"max_file_bytes\": 524288", "\"max_file_bytes\": 99999999", "limit out of range");
        // w41: the file whose picture is the Windows logo may never come back into the manifest (it is refused by name, not for another reason)
        QByteArray logo = good; logo.replace("\"path\": \"Icons/folders/folder.ico\"", "\"path\": \"Icons/devices/drives/windows.ico\"");
        QString why;
        QVERIFY(!WindowsIcons::parseManifest(logo, &why).valid());
        QVERIFY2(why.contains(QStringLiteral("retired file")), qPrintable(why));
    }
    void urlsEncodePathsWithSpacesAndSubfolders() {
        WindowsIcons::Manifest m = fx_.manifest;
        const QString url = m.urlFor(QStringLiteral("Icons/folders/my folder#1.ico"));
        QVERIFY2(url.endsWith(QStringLiteral("/Icons/folders/my%20folder%231.ico")), qPrintable(url));
        QVERIFY(url.startsWith(QStringLiteral("http://127.0.0.1:")));
    }
    void onlyHttpsToTheAllowedHostIsAnEndpoint() {
        WindowsIcons::setManifestForTest(WindowsIcons::Manifest());
        WindowsIcons::Manifest m = WindowsIcons::manifest();
        QVERIFY(WindowsIcons::endpointAllowed(m));
        m.scheme = QStringLiteral("http"); QVERIFY(!WindowsIcons::endpointAllowed(m));
        m.scheme = QStringLiteral("https"); m.host = QStringLiteral("github.com"); QVERIFY(!WindowsIcons::endpointAllowed(m));
        m.host = QStringLiteral("raw.githubusercontent.com"); m.port = 8443; QVERIFY(!WindowsIcons::endpointAllowed(m));
    }

    // ---- download: the success path ---------------------------------------------------------------------------------------------
    void aCleanDownloadVerifiesInstallsAndLoads() {
        const Outcome o = download();
        QVERIFY(o.finished);
        QCOMPARE(o.result, Result::Ok);
        QCOMPARE(server_->requests.size(), 4);                                         // one request per manifest file, nothing else
        for(const QString& p : std::as_const(server_->requests)) QVERIFY2(p.startsWith(QStringLiteral("/Synthetic/") + commit_ + QStringLiteral("/Icons/")), qPrintable(p));
        QVERIFY(o.progress >= 4);
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Valid);
        struct stat st;
        QCOMPARE(::lstat(QFile::encodeName(cache_).constData(), &st), 0);
        QCOMPARE(int(st.st_mode & 07777), 0700);
        QCOMPARE(::lstat(QFile::encodeName(WindowsIcons::icoDir()).constData(), &st), 0);
        QCOMPARE(int(st.st_mode & 07777), 0700);
        for(const auto& f : fx_.manifest.files) {
            QFile file(WindowsIcons::icoDir() + QLatin1Char('/') + WindowsIcons::icoFileName(f.path));
            QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(f.path));
            QCOMPARE(file.readAll(), fx_.files.value(f.path));                       // byte for byte what the server sent
            QVERIFY(!QFileInfo::exists(file.fileName() + QStringLiteral(".part")));   // temp files are renamed away
        }
        QVERIFY(stageLeftovers().isEmpty());
        QVERIFY(WindowsIcons::load());
        QVERIFY(WindowsIcons::hasRole(QStringLiteral("inode-directory")));
        QVERIFY(WindowsIcons::hasRole(QStringLiteral("user-trash")));
        QVERIFY(!WindowsIcons::hasRole(QStringLiteral("pdf")));
    }
    void bestFrameChoosesBySizeAndScalesTheRest() {
        QCOMPARE(download().result, Result::Ok);
        QVERIFY(WindowsIcons::load());
        QList<int> sizes;
        for(const QImage& f : WindowsIcons::frames(QStringLiteral("folder"))) sizes << f.width();
        std::sort(sizes.begin(), sizes.end());
        QCOMPARE(sizes, (QList<int>{16, 32, 48, 256}));
        QCOMPARE(WindowsIcons::bestFrame(QStringLiteral("folder"), 16).size(), QSize(16, 16));
        QCOMPARE(WindowsIcons::bestFrame(QStringLiteral("folder"), 20).size(), QSize(20, 20));     // from the 32 px frame
        QCOMPARE(WindowsIcons::bestFrame(QStringLiteral("folder"), 64).size(), QSize(64, 64));     // from the 256 px frame
        QCOMPARE(WindowsIcons::bestFrame(QStringLiteral("folder"), 300).size(), QSize(300, 300));  // nothing bigger: the largest, scaled
        QVERIFY(near(centre(WindowsIcons::bestFrame(QStringLiteral("folder"), 24)), red_));
        QVERIFY(WindowsIcons::bestFrame(QStringLiteral("pdf"), 16).isNull());
        QVERIFY(WindowsIcons::bestFrame(QStringLiteral("folder"), 0).isNull());
    }
    void theFreedesktopThemeIsGeneratedFromTheVerifiedFiles() {
        QCOMPARE(download().result, Result::Ok);
        QVERIFY(WindowsIcons::load());
        const QString index = WindowsIcons::themeRoot() + QLatin1Char('/') + WindowsIcons::themeName() + QStringLiteral("/index.theme");
        QVERIFY(QFileInfo::exists(index));
        QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << WindowsIcons::themeRoot());
        QIcon::setThemeName(WindowsIcons::themeName());
        const QIcon dir = QIcon::fromTheme(QStringLiteral("inode-directory"));          // an alias
        QVERIFY(!dir.isNull());
        QVERIFY(near(centre(dir.pixmap(32, 32).toImage()), red_));
        QVERIFY(near(centre(QIcon::fromTheme(QStringLiteral("text-x-generic")).pixmap(48, 48).toImage()), blue_));
        QVERIFY(near(centre(QIcon::fromTheme(QStringLiteral("drive")).pixmap(16, 16).toImage()), green_));
    }
    void aSecondDownloadReplacesTheCacheAtomically() {
        QCOMPARE(download().result, Result::Ok);
        QCOMPARE(download().result, Result::Ok);
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Valid);
        QVERIFY2(stageLeftovers().isEmpty(), qPrintable(stageLeftovers()));
    }

    // ---- download: every failure applies NOTHING --------------------------------------------------------------------------------
    void aDivergentHashAbortsAndNothingIsApplied() {
        fx_.files[QStringLiteral("Icons/files/generic.ico")] = makeIco(QColor(1, 2, 3), {16, 32, 48});   // valid ICO, not the pinned one
        const Outcome o = download();
        QCOMPARE(o.result, Result::HashMismatch);
        QVERIFY(o.path.endsWith(QStringLiteral("generic.ico")));
        verifyNothingAppliedAndNothingLeft("hash mismatch");
    }
    void aHashMismatchOnTheLastFileStillLeavesNoCache() {
        // the first three files are fine and are already staged when the fourth fails: the stage is deleted, no cache exists
        fx_.files[QStringLiteral("Icons/objects/recyclebinempty.ico")] = makeIco(QColor(9, 9, 9), {16, 32, 256});
        QCOMPARE(download().result, Result::HashMismatch);
        verifyNothingAppliedAndNothingLeft("late hash mismatch");
    }
    void aHostOutsideTheAllowListIsRefusedBeforeAnyRequest() {
        fx_.manifest.host = QStringLiteral("example.invalid");
        WindowsIcons::setManifestForTest(fx_.manifest);
        QCOMPARE(download().result, Result::HostRefused);
        QVERIFY(server_->requests.isEmpty());
        verifyNothingAppliedAndNothingLeft("host");
    }
    void aRedirectToAnotherHostIsRefused() {
        const auto original = server_->handler;
        server_->handler = [this, original](const QString& path) {
            if(path.endsWith(QStringLiteral("folder.ico"))) { FakeReply r; r.status = 302; r.location = "http://localhost:" + QByteArray::number(server_->port()) + "/evil.ico"; return r; }
            return original(path);
        };
        const Outcome o = download();
        QCOMPARE(o.result, Result::RedirectRefused);
        QVERIFY2(!server_->requests.contains(QStringLiteral("/evil.ico")), "the redirect must not be followed to another host");
        verifyNothingAppliedAndNothingLeft("redirect");
    }
    void aRedirectToAnotherSchemeIsRefused() {
        const auto original = server_->handler;
        server_->handler = [this, original](const QString& path) {
            if(path.endsWith(QStringLiteral("folder.ico"))) { FakeReply r; r.status = 301; r.location = "https://127.0.0.1:" + QByteArray::number(server_->port()) + "/x.ico"; return r; }
            return original(path);
        };
        QCOMPARE(download().result, Result::RedirectRefused);
        verifyNothingAppliedAndNothingLeft("scheme redirect");
    }
    void aRedirectOnTheSameHostIsFollowedAndStillVerified() {
        const auto original = server_->handler;
        server_->handler = [this, original](const QString& path) {
            if(path.endsWith(QStringLiteral("folder.ico")) && !path.contains(QStringLiteral("moved"))) {
                FakeReply r; r.status = 302; r.location = QByteArray(path.toUtf8()).replace("folder.ico", "folder.ico?moved=1"); return r;
            }
            return original(QString(path).remove(QStringLiteral("?moved=1")));
        };
        QCOMPARE(download().result, Result::Ok);
        // and an endless redirect loop on the same host gives up
        server_->handler = [](const QString& path) { FakeReply r; r.status = 302; r.location = path.toUtf8() + "x"; return r; };
        WindowsIcons::removeCache();
        QCOMPARE(download().result, Result::RedirectRefused);
        verifyNothingAppliedAndNothingLeft("redirect loop");
    }
    void aFileOverThePerFileLimitIsRefused() {
        fx_.manifest.maxFileBytes = 64 * 1024;
        WindowsIcons::setManifestForTest(fx_.manifest);
        const auto original = server_->handler;
        server_->handler = [original](const QString& path) {
            FakeReply r = original(path);
            if(path.endsWith(QStringLiteral("generic.ico"))) r.body = QByteArray(200 * 1024, 'x');
            return r;
        };
        const Outcome o = download();
        QCOMPARE(o.result, Result::TooLarge);
        verifyNothingAppliedAndNothingLeft("too large");
    }
    void anEndlessAnswerIsCutOffAtTheLimit() {
        fx_.manifest.maxFileBytes = 64 * 1024;
        WindowsIcons::setManifestForTest(fx_.manifest);
        server_->handler = [](const QString&) { FakeReply r; r.mode = FakeReply::Endless; return r; };
        const Outcome o = download(4000, 10000);
        QCOMPARE(o.result, Result::TooLarge);
        verifyNothingAppliedAndNothingLeft("endless");
    }
    void aLyingContentLengthDoesNotHelp() {
        fx_.manifest.maxFileBytes = 64 * 1024;
        WindowsIcons::setManifestForTest(fx_.manifest);
        const auto original = server_->handler;
        server_->handler = [original](const QString& path) { FakeReply r = original(path); r.body = QByteArray(300 * 1024, 'y'); r.contentLength = "100"; return r; };
        const Outcome o = download();
        QVERIFY2(o.result == Result::TooLarge || o.result == Result::HttpError || o.result == Result::Offline || o.result == Result::BadFormat, qPrintable(QString::number(int(o.result))));
        verifyNothingAppliedAndNothingLeft("lying length");
    }
    void theTotalLimitIsEnforced() {
        qint64 sum = 0;
        for(const auto& f : fx_.manifest.files) sum += f.size;
        fx_.manifest.maxTotalBytes = sum - 1;
        WindowsIcons::setManifestForTest(fx_.manifest);
        QCOMPARE(download().result, Result::TooLarge);
        verifyNothingAppliedAndNothingLeft("total");
    }
    void aFileWithoutAnIcoHeaderIsRefusedEvenWithAMatchingHash() {
        const QByteArray junk = QByteArray("MZ\x90\x00 this is not an icon at all, it only has the right hash") + QByteArray(64, 'j');
        fx_.files[QStringLiteral("Icons/devices/drives/drive.ico")] = junk;
        for(auto& f : fx_.manifest.files) if(f.path == QStringLiteral("Icons/devices/drives/drive.ico")) f = entryOf(f.path, junk);   // the hash MATCHES
        WindowsIcons::setManifestForTest(fx_.manifest);
        const Outcome o = download();
        QCOMPARE(o.result, Result::BadFormat);
        verifyNothingAppliedAndNothingLeft("bad header");
    }
    void theIcoValidatorRejectsTruncatedAndOutOfBoundsContainers() {
        const QByteArray good = makeIco(red_, {16, 32});
        QVERIFY(WindowsIcons::validIco(good));
        QVERIFY(!WindowsIcons::validIco(good.left(30)));                                  // frames cut off
        QVERIFY(!WindowsIcons::validIco(QByteArray(good).replace(2, 2, le(2, 2))));       // wrong type (cursor)
        QVERIFY(!WindowsIcons::validIco(QByteArray(good).replace(4, 2, le(0, 2))));       // no images
        QVERIFY(!WindowsIcons::validIco(QByteArray(good).replace(4, 2, le(900, 2))));     // too many
        QByteArray far = good; far.replace(6 + 12, 4, le(0x7fffffff, 4));                 // offset outside
        QVERIFY(!WindowsIcons::validIco(far));
        QVERIFY(!WindowsIcons::validIco(QByteArray()));
    }
    void aMissingFileOnTheArchivedRepositoryFailsClearly() {
        const auto original = server_->handler;
        server_->handler = [original](const QString& path) { return path.endsWith(QStringLiteral("drives/drive.ico")) ? FakeReply{FakeReply::Normal, 404, {}, {}, {}} : original(path); };
        const Outcome o = download();
        QCOMPARE(o.result, Result::NotFound);
        QVERIFY(o.path.endsWith(QStringLiteral("drives/drive.ico")));
        QVERIFY(WindowsIconDownloader::messageFor(o.result, o.path).contains(QStringLiteral("drive.ico")));
        verifyNothingAppliedAndNothingLeft("404");
    }
    void aServerErrorIsReportedWithItsStatus() {
        server_->handler = [](const QString&) { FakeReply r; r.status = 503; return r; };
        const Outcome o = download();
        QCOMPARE(o.result, Result::HttpError);
        QCOMPARE(o.detail, QStringLiteral("503"));
        verifyNothingAppliedAndNothingLeft("503");
    }
    void offlineLeavesFluentAndSaysSo() {
        server_->close();   // nothing listens: connection refused
        const Outcome o = download();
        QCOMPARE(o.result, Result::Offline);
        QVERIFY(!WindowsIconDownloader::messageFor(o.result).isEmpty());
        verifyNothingAppliedAndNothingLeft("offline");
    }
    void aStalledServerTimesOut() {
        server_->handler = [](const QString&) { FakeReply r; r.mode = FakeReply::Stall; return r; };
        const Outcome o = download(700, 20000);
        QCOMPARE(o.result, Result::Timeout);
        verifyNothingAppliedAndNothingLeft("stall");
    }
    void theTotalTimeoutStopsASlowTransfer() {
        server_->handler = [this](const QString& path) { FakeReply r; r.mode = FakeReply::Slow; r.body = fx_.files.value(path.mid(path.indexOf(QStringLiteral("Icons/")))); return r; };
        const Outcome o = download(20000, 250);
        QCOMPARE(o.result, Result::Timeout);
        verifyNothingAppliedAndNothingLeft("total timeout");
    }
    void cancellingStopsTheTransferAndDeletesTheStage() {
        const auto original = server_->handler;
        server_->handler = [this, original](const QString& path) {
            FakeReply r = original(path);
            if(path.endsWith(QStringLiteral("generic.ico"))) r.mode = FakeReply::Stall;   // the second file never arrives
            return r;
        };
        QElapsedTimer clock;
        const Outcome o = download(20000, 60000, [&](WindowsIconDownloader& dl, QSignalSpy& progress) {
            QTRY_VERIFY_WITH_TIMEOUT(progress.count() >= 2, 10000);   // the first file is done and staged
            QVERIFY(dl.running());
            clock.start();
            dl.cancel();
        });
        QCOMPARE(o.result, Result::Cancelled);
        QVERIFY2(clock.elapsed() < 1500, "cancel returns at once");
        verifyNothingAppliedAndNothingLeft("cancel");
    }
    void theEventLoopKeepsRunningWhileDownloading() {
        server_->handler = [this](const QString& path) { FakeReply r; r.mode = FakeReply::Slow; r.body = fx_.files.value(path.mid(path.indexOf(QStringLiteral("Icons/")))); return r; };
        QElapsedTimer clock; clock.start();
        qint64 worstGap = 0, last = 0;
        QTimer heartbeat;
        connect(&heartbeat, &QTimer::timeout, this, [&] { const qint64 now = clock.elapsed(); worstGap = qMax(worstGap, now - last); last = now; });
        heartbeat.start(10);
        const Outcome o = download(20000, 60000);
        QCOMPARE(o.result, Result::Ok);
        QVERIFY2(worstGap < 500, qPrintable(QStringLiteral("GUI thread blocked for %1 ms").arg(worstGap)));
    }

    // ---- the cache: verified at every load ---------------------------------------------------------------------------------------
    void aCorruptedCacheFileIsDeletedAndTheThemeFallsBack() {
        QCOMPARE(download().result, Result::Ok);
        const QString victim = WindowsIcons::icoDir() + QLatin1Char('/') + WindowsIcons::icoFileName(QStringLiteral("Icons/files/generic.ico"));
        QFile f(victim);
        QVERIFY(f.open(QIODevice::ReadWrite));
        f.seek(40); f.write("\xff");
        f.close();
        QString why;
        QCOMPARE(WindowsIcons::cacheState(&why), WindowsIcons::CacheState::Invalid);
        QVERIFY2(why.contains(QStringLiteral("sha256")), qPrintable(why));
        QVERIFY(!WindowsIcons::load(&why));
        verifyNothingAppliedAndNothingLeft("corrupt");   // deleted, not loaded
        QVERIFY(!QFileInfo::exists(cache_));
    }
    void aSymlinkInTheCacheIsNeverFollowed() {
        QCOMPARE(download().result, Result::Ok);
        const QString victim = WindowsIcons::icoDir() + QLatin1Char('/') + WindowsIcons::icoFileName(QStringLiteral("Icons/folders/folder.ico"));
        const QString outside = root_.filePath(QStringLiteral("outside.ico"));
        QVERIFY(QFile::copy(victim, outside));
        QVERIFY(QFile::remove(victim));
        QVERIFY(QFile::link(outside, victim));                         // same bytes, but behind a link
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Invalid);
        QVERIFY(!WindowsIcons::load());
        QVERIFY2(QFileInfo::exists(outside), "removing the cache must delete the link, never its target");
    }
    void aCacheOthersCanWriteIsNotTrusted() {
        QCOMPARE(download().result, Result::Ok);
        QVERIFY(QFile::setPermissions(cache_, QFileDevice::Permissions(0x7755)));   // rwxr-xr-x
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Invalid);
        QVERIFY(!WindowsIcons::load());
    }
    void aTruncatedOrMissingFileInvalidatesTheWholeCache() {
        QCOMPARE(download().result, Result::Ok);
        QVERIFY(QFile::remove(WindowsIcons::icoDir() + QLatin1Char('/') + WindowsIcons::icoFileName(QStringLiteral("Icons/objects/recyclebinempty.ico"))));
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Invalid);
        QVERIFY(!WindowsIcons::load());
        QVERIFY(!QFileInfo::exists(cache_));
    }
    void removingTheCacheDeletesEverythingAndFallsBack() {
        QCOMPARE(download().result, Result::Ok);
        QVERIFY(WindowsIcons::load());
        QVERIFY(WindowsIcons::removeCache());
        QVERIFY(!QFileInfo::exists(cache_));
        QVERIFY(!WindowsIcons::loaded());
        QVERIFY(!WindowsIcons::load());
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Absent);
    }

    // ---- applying it: the engine, live ------------------------------------------------------------------------------------------
    void theEngineDrawsTheWindowsIconOnlyWhileTheThemeIsActiveAndKeepsFluentForTheRest() {
        QCOMPARE(download().result, Result::Ok);
        const QImage fluentFolder = ExplorerIcons::icon(QStringLiteral("folder")).pixmap(32, 32).toImage();
        const QImage fluentPdf = ExplorerIcons::icon(QStringLiteral("pdf")).pixmap(32, 32).toImage();
        const QImage fluentUsb = ExplorerIcons::icon(QStringLiteral("usb")).pixmap(32, 32).toImage();
        QVERIFY(!fluentFolder.isNull() && !fluentPdf.isNull() && !fluentUsb.isNull());
        QVERIFY(!near(centre(fluentFolder), red_));
        QVERIFY(ExplorerIcons::icon(QStringLiteral("drive-system")).isNull());          // a role only the Windows set knows is no icon in Fluent
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QCOMPARE(ExplorerIcons::iconSetName(), QStringLiteral("fluent"));

        const QIcon live = ExplorerIcons::icon(QStringLiteral("folder"));              // made BEFORE the switch: follows it live
        ExplorerIcons::setWindowsSetPreferred(true);
        QVERIFY(WindowsIcons::load());
        ExplorerIcons::installTheme();
        QVERIFY(ExplorerIcons::windowsSetActive());
        QCOMPARE(ExplorerIcons::iconSetName(), QStringLiteral("windows"));
        QVERIFY(near(centre(live.pixmap(32, 32).toImage()), red_));
        QVERIFY(near(centre(ExplorerIcons::icon(QStringLiteral("inode-directory")).pixmap(24, 24).toImage()), red_));   // aliases too
        QVERIFY(near(centre(ExplorerIcons::icon(QStringLiteral("drive")).pixmap(16, 16).toImage()), green_));   // a role of the downloaded set
        // the system drive is not in the downloaded set any more: our own art answers (the pixels are tst_tuxdrive's business)
        QVERIFY(!ExplorerIcons::icon(QStringLiteral("drive-system")).isNull());
        QVERIFY(!near(centre(ExplorerIcons::icon(QStringLiteral("drive-system")).pixmap(16, 16).toImage()), green_));
        // w16: no Hayden icon -> OUR redraw (not Fluent); only a role with neither (usb) keeps its Fluent icon, unchanged
        QVERIFY(ExplorerIcons::icon(QStringLiteral("pdf")).pixmap(32, 32).toImage() != fluentPdf);
        QCOMPARE(ExplorerIcons::icon(QStringLiteral("usb")).pixmap(32, 32).toImage(), fluentUsb);
        QCOMPARE(QIcon::themeName(), WindowsIcons::themeName());
        QVERIFY(QIcon::fallbackThemeName().startsWith(QStringLiteral("win11-redrawn")));   // which inherits Fluent
        QVERIFY(near(centre(QIcon::fromTheme(QStringLiteral("text-x-generic")).pixmap(32, 32).toImage()), blue_));      // file views resolve through the theme

        ExplorerIcons::setWindowsSetPreferred(false);
        ExplorerIcons::installTheme();
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(!near(centre(live.pixmap(32, 32).toImage()), red_));                  // the same QIcon went back to Fluent
        QCOMPARE(QIcon::themeName(), QStringLiteral("win11-fluent"));
        QVERIFY(ExplorerIcons::icon(QStringLiteral("drive-system")).isNull());
    }
    void windowsIconsHonourDprAndDisabledMode() {
        QCOMPARE(download().result, Result::Ok);
        ExplorerIcons::setWindowsSetPreferred(true);
        QVERIFY(WindowsIcons::load());
        ExplorerIcons::installTheme();
        const QIcon icon = ExplorerIcons::icon(QStringLiteral("folder"));
        for(qreal dpr : {1.0, 1.5, 2.0}) {
            const QPixmap px = icon.pixmap(QSize(24, 24), dpr);
            QCOMPARE(px.size(), QSize(qRound(24 * dpr), qRound(24 * dpr)));
            QCOMPARE(px.devicePixelRatio(), dpr);
            QVERIFY(near(centre(px.toImage()), red_));
        }
        const QImage disabled = icon.pixmap(QSize(24, 24), QIcon::Disabled).toImage();
        QVERIFY2(qAlpha(centre(disabled)) < 140, "Disabled is the artwork at 36 % opacity, like Fluent");
    }
    void theWindowsThemeFollowsTheDarkSchemeThroughItsRedrawnAndFluentFallback() {
        QCOMPARE(download().result, Result::Ok);
        const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20));
        dark.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        dark.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b));
        dark.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(dark);
        ExplorerIcons::setWindowsSetPreferred(true);
        QVERIFY(WindowsIcons::load());
        ExplorerIcons::installTheme();
        QVERIFY(ExplorerAnimation::darkMode());
        QCOMPARE(QIcon::themeName(), WindowsIcons::themeName());
        QCOMPARE(QIcon::fallbackThemeName(), QStringLiteral("win11-redrawn-dark"));   // w16: Windows -> redrawn (dark twin) -> Fluent (dark)
        QFile index(QStringLiteral(":/icons/win11-redrawn-dark/index.theme"));
        QVERIFY(index.open(QIODevice::ReadOnly));
        QVERIFY(index.readAll().contains("Inherits=win11-windows,win11-fluent-dark"));
        QVERIFY(near(centre(ExplorerIcons::icon(QStringLiteral("folder")).pixmap(32, 32).toImage()), red_));   // colour art: the same in both schemes
    }
    void theEnvironmentCanPinFluentButNeverStartsADownload() {
        QCOMPARE(download().result, Result::Ok);
        QVERIFY(WindowsIcons::load());
        ExplorerIcons::setWindowsSetPreferred(true);
        qputenv("EXPLORER_ICON_SET", "fluent");
        QVERIFY(!ExplorerIcons::windowsSetActive());
        qputenv("EXPLORER_ICON_SET", "");
        QVERIFY(ExplorerIcons::windowsSetActive());
        // `windows` in the environment with nothing loaded: Fluent (no cache, no download, no crash)
        WindowsIcons::removeCache();
        qputenv("EXPLORER_ICON_SET", "windows");
        QVERIFY(!ExplorerIcons::windowsSetActive());
        qputenv("EXPLORER_ICON_SET", "");
        QVERIFY(server_->requests.size() == 4);   // the one download above, nothing since
    }
};

QTEST_MAIN(WindowsIconsTest)
#include "tst_windowsicons.moc"
