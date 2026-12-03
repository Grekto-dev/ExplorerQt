// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// w41: the system drive of the "Windows" icon theme is the project owner's own drawing (Tux sitting on a grey drive with a green LED,
// icons/clean/source/tux-drive-owner.svg -> icons/clean/svg/drive-system.svg), never the downloaded icon whose picture is the Windows logo.
//   * the manifest names 40 files and not Icons/devices/drives/windows.ico;
//   * a cache made by the previous version (41 files, the logo file included) stays valid (no new download), the retired file is deleted and
//     what 'drive-system' resolves to is the Tux, in 7 sizes x light/dark x DPR 1/1.5/2, through the real engine;
//   * QtSvg draws the shipped art like the reference renderer (rsvg of the ORIGINAL with its two blur filters, tests/icons/data/tux-reference):
//     mean difference per channel, and a tighter one over the LED halo and the shadow, which a flat disc / hard ellipse would fail.
// The "logo" file of the old cache is SYNTHETIC here (a solid colour): no Windows icon is used by any test.
#include "explorercomputerpage.h"
#include "explorericonframe.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include "explorerwindowsicons.h"
#include <QApplication>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QScopeGuard>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <functional>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QByteArray le(quint32 v, int bytes) { QByteArray b; for(int i = 0; i < bytes; ++i) b.append(char((v >> (8 * i)) & 0xff)); return b; }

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

const QColor kFakeLogo(255, 0, 255);                           // the retired file of the SYNTHETIC old cache: every pixel this colour
const QString kRetired = u"Icons/devices/drives/windows.ico"_s;
const QString kRetiredFlat = u"devices__drives__windows.ico"_s;
const QList<int> kSizes = {16, 20, 24, 32, 48, 64, 256};

QString artPath(bool dark) { return u":/icons/%1/scalable/places/drive-system.svg"_s.arg(dark ? u"win11-redrawn-dark"_s : u"win11-redrawn"_s); }

QImage overBackground(const QImage& image, const QColor& bg) {
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(bg);
    QPainter p(&out);
    p.drawImage(0, 0, image);
    p.end();
    return out.convertToFormat(QImage::Format_ARGB32);
}

// QtSvg's picture of the shipped art, `side` x `side`, over `bg`.
QImage qtRender(const QString& path, int side, const QColor& bg) {
    QSvgRenderer r(path);
    QImage img(side, side, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    r.render(&p, QRectF(0, 0, side, side));
    p.end();
    return overBackground(img, bg);
}

double meanDiff(const QImage& a, const QImage& b, QRect box = QRect()) {
    if(a.size() != b.size()) return 1e9;
    if(box.isNull()) box = a.rect();
    box &= a.rect();
    double sum = 0;
    for(int y = box.top(); y <= box.bottom(); ++y)
        for(int x = box.left(); x <= box.right(); ++x) {
            const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
            sum += qAbs(qRed(p) - qRed(q)) + qAbs(qGreen(p) - qGreen(q)) + qAbs(qBlue(p) - qBlue(q));
        }
    return sum / (3.0 * box.width() * box.height());
}

// Region of the 1254-unit drawing at `side` px.
QRect region(int side, double x0, double y0, double x1, double y1) {
    const double s = side / 1254.0;
    return QRect(QPoint(int(x0 * s), int(y0 * s)), QPoint(int(x1 * s), int(y1 * s)));
}

struct Counts { int green = 0, yellow = 0, fakeLogo = 0, colours = 0; };
Counts countsOf(const QImage& img) {
    Counts c;
    QSet<QRgb> seen;
    const QImage a = img.convertToFormat(QImage::Format_ARGB32);
    for(int y = 0; y < a.height(); ++y)
        for(int x = 0; x < a.width(); ++x) {
            const QRgb p = a.pixel(x, y);
            if(qAlpha(p) < 200) continue;
            const int r = qRed(p), g = qGreen(p), b = qBlue(p);
            if(g >= 130 && g - r >= 40 && g - b >= 70) ++c.green;           // the LED (and its glow core)
            if(r >= 200 && g >= 140 && b <= 90) ++c.yellow;                  // Tux's beak and feet
            if(qAbs(r - kFakeLogo.red()) <= 8 && qAbs(g - kFakeLogo.green()) <= 8 && qAbs(b - kFakeLogo.blue()) <= 8) ++c.fakeLogo;
            seen.insert(p);
        }
    c.colours = int(seen.size());
    return c;
}
}   // namespace

class TuxDriveTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    QString cache_;

    static QPalette palette(bool dark) {
        QPalette p;
        p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
        p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        return p;
    }

    // A cache the way the app makes it: the REAL role table (names, aliases, file paths) with synthetic ICO files and recomputed hashes, put in
    // place by the production stage/install functions. `old41`: the cache of the previous version, which also held the retired file (and named
    // it for 'drive-system'); the 40-file manifest is then the one the app loads, as after an upgrade.
    bool installCache(bool old41) {
        WindowsIcons::setManifestForTest(WindowsIcons::Manifest());
        WindowsIcons::setCacheRootForTest(cache_);
        WindowsIcons::Manifest m = WindowsIcons::manifest();
        if(m.files.size() != 40) return false;
        QHash<QString, QByteArray> bytes;
        for(auto& f : m.files) {
            const QByteArray ico = makeIco(QColor::fromHsv(int(qHash(f.path, 7u) % 360), 220, 210), {16, 32, 48, 256});
            bytes.insert(f.path, ico);
            f.size = ico.size();
            f.sha256 = WindowsIcons::sha256Hex(ico);
        }
        WindowsIcons::Manifest installed = m;
        if(old41) {
            WindowsIcons::FileEntry logo;
            const QByteArray ico = makeIco(kFakeLogo, {16, 32, 48, 256});
            logo.path = kRetired; logo.size = ico.size(); logo.sha256 = WindowsIcons::sha256Hex(ico);
            bytes.insert(logo.path, ico);
            installed.files.append(logo);
            installed.roles.insert(u"drive-system"_s, kRetired);
            installed.roleNames << u"drive-system"_s;
        }
        WindowsIcons::setManifestForTest(installed);
        const QString stage = WindowsIcons::makeStageDir();
        if(stage.isEmpty()) return false;
        for(const auto& f : std::as_const(installed.files))
            if(!WindowsIcons::writeStagedFile(stage, f, bytes.value(f.path))) return false;
        if(!WindowsIcons::installStagedCache(stage)) return false;
        WindowsIcons::setManifestForTest(m);   // what the new version loads
        return true;
    }

    void resetTheme() {
        QApplication::setPalette(QPalette());
        ExplorerIcons::setWindowsSetPreferred(false);
        ExplorerIcons::installTheme();
    }

    // The picture the engine must give for 'drive-system' at `px` device pixels: the shipped art, framed as the Device category.
    static QImage expectedFramed(bool dark, int px) {
        const QString path = artPath(dark);
        const auto render = [&](int side) { return QIcon(path).pixmap(QSize(side, side), 1.0, QIcon::Normal, QIcon::Off).toImage(); };
        return IconFrame::normalize(render, IconFrame::Category::Device, px).convertToFormat(QImage::Format_ARGB32);
    }

    void checkEngine(const char* cacheKind) {
        for(bool dark : {false, true}) {
            QApplication::setPalette(palette(dark));
            ExplorerIcons::setWindowsSetPreferred(true);
            ExplorerIcons::installTheme();
            QVERIFY2(ExplorerAnimation::darkMode() == dark, cacheKind);
            QVERIFY2(ExplorerIcons::windowsSetActive(), cacheKind);
            // the layer that answers: never the downloaded file, the project's own art
            QVERIFY2(!WindowsIcons::hasRole(u"drive-system"_s), cacheKind);
            QVERIFY2(!ExplorerIcons::hasWindowsArt(u"drive-system"_s), cacheKind);
            QVERIFY2(ExplorerIcons::hasRedrawnArt(u"drive-system"_s), cacheKind);
            QCOMPARE(ExplorerIcons::resourcePath(u"drive-system"_s, dark), artPath(dark));
            QCOMPARE(ExplorerIcons::resourcePath(u"drive-system"_s, dark, 16), artPath(dark));   // no hand-hinted @16 of the old Windows-derived art
            QVERIFY(QFileInfo::exists(artPath(dark)));
            const QIcon icon = ExplorerIcons::icon(u"drive-system"_s);
            QVERIFY2(!icon.isNull(), cacheKind);
            for(qreal dpr : {1.0, 1.5, 2.0}) {
                for(int s : kSizes) {
                    const int px = qRound(s * dpr);
                    const QString what = u"%1 %2 px dpr %3 %4"_s.arg(QLatin1String(cacheKind)).arg(s).arg(dpr).arg(dark ? u"dark"_s : u"light"_s);
                    const QPixmap pm = icon.pixmap(QSize(s, s), dpr);
                    QVERIFY2(!pm.isNull() && pm.size() == QSize(px, px), qPrintable(what));
                    QImage got = pm.toImage().convertToFormat(QImage::Format_ARGB32);
                    got.setDevicePixelRatio(1);   // physical pixels are what is compared and counted
                    // (1) exactly the shipped art through the category frame
                    const QImage expect = expectedFramed(dark, px);
                    QVERIFY2(got == expect, qPrintable(what + u": not the shipped drive-system art"_s));
                    // (2) it is the Tux on the drive: a green LED and yellow feet are there, nothing is the synthetic logo, not a flat block
                    const Counts c = countsOf(overBackground(got, dark ? QColor(0x20, 0x20, 0x20) : QColor(Qt::white)));
                    QVERIFY2(c.green >= 1, qPrintable(what + u": no LED"_s));
                    QVERIFY2(c.yellow >= 2, qPrintable(what + u": no Tux feet"_s));
                    QVERIFY2(c.fakeLogo == 0, qPrintable(what + u": the downloaded logo file was drawn"_s));
                    QVERIFY2(c.colours >= 12, qPrintable(what + u": a flat picture"_s));
                }
            }
            // the file views resolve theme names: win11-windows (no drive-system) -> the redrawn theme
            const QImage viaTheme = QIcon::fromTheme(u"drive-system"_s).pixmap(48, 48).toImage();
            QVERIFY2(!viaTheme.isNull(), cacheKind);
            const Counts t = countsOf(overBackground(viaTheme, dark ? QColor(0x20, 0x20, 0x20) : QColor(Qt::white)));
            QVERIFY2(t.green >= 1 && t.yellow >= 2 && t.fakeLogo == 0, cacheKind);
        }
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        cache_ = root_.filePath(u"icons-windows"_s);
        qputenv("EXPLORER_ICON_SET", "");
    }
    void cleanup() {
        resetTheme();
        WindowsIcons::removeCache();
        WindowsIcons::setManifestForTest(WindowsIcons::Manifest());
        WindowsIcons::setCacheRootForTest(QString());
        QDir(root_.path()).removeRecursively();
        QDir().mkpath(root_.path());
    }

    // ---- the manifest ---------------------------------------------------------------------------------------------------------
    void theManifestNamesFortyFilesAndNotTheLogoFile() {
        WindowsIcons::setManifestForTest(WindowsIcons::Manifest());
        const WindowsIcons::Manifest& m = WindowsIcons::manifest();
        QVERIFY(m.valid());
        QCOMPARE(m.files.size(), 40);
        qint64 total = 0;
        for(const auto& f : m.files) {
            QVERIFY2(f.path != kRetired && !f.path.endsWith(u"drives/windows.ico"_s), qPrintable(f.path));
            total += f.size;
        }
        QVERIFY(total <= m.maxTotalBytes && total > 0);
        QVERIFY(!m.roles.contains(u"drive-system"_s));
        for(auto it = m.roles.cbegin(); it != m.roles.cend(); ++it) QVERIFY2(it.value() != kRetired, qPrintable(it.key()));
        QVERIFY(m.roles.contains(u"drive"_s));
        QVERIFY(m.roles.contains(u"onedrive"_s));   // the OneDrive icon is untouched
        QFile repoManifest(QStringLiteral(SHIPPED_MANIFEST_JSON));   // and the manifest compiled in is the repository's
        QFile compiled(u":/data/windows-icons-manifest.json"_s);
        QVERIFY(repoManifest.open(QIODevice::ReadOnly) && compiled.open(QIODevice::ReadOnly));
        QCOMPARE(compiled.readAll(), repoManifest.readAll());
    }

    // ---- the cache of the previous version and a fresh one ----------------------------------------------------------------------
    void aFortyFileCacheDrawsTheTux() {
        QVERIFY(installCache(false));
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Valid);
        QVERIFY(WindowsIcons::load());
        QVERIFY(!QFileInfo::exists(cache_ + u"/ico/"_s + kRetiredFlat));
        checkEngine("40 files");
    }
    void aFortyOneFileCacheOfThePreviousVersionStaysValidAndNeverDrawsTheLogoFile() {
        QVERIFY(installCache(true));
        const QString retired = cache_ + u"/ico/"_s + kRetiredFlat;
        QVERIFY(QFileInfo::exists(retired));
        // the extra file does not make the cache invalid (the verification looks at the manifest's 40) and nothing is downloaded:
        // this build has no downloader running at all, load() works on the files that are there
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Valid);
        const int before = WindowsIcons::fullVerificationCountForTests();
        QString why;
        QVERIFY2(WindowsIcons::load(&why), qPrintable(why));
        QCOMPARE(WindowsIcons::fullVerificationCountForTests(), before + 1);   // the stamp of the 41-file manifest no longer matches: ONE full check, valid
        QVERIFY(WindowsIcons::loaded());
        QVERIFY2(!QFileInfo::exists(retired), "the retired file is deleted at load");
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Valid);
        // a second start trusts the new stamp (no full check) and is still valid
        QVERIFY(WindowsIcons::load());
        QVERIFY(WindowsIcons::lastLoadUsedStampForTests());
        // the generated theme of the old cache held drive-system.png from the logo file: it was regenerated
        const QString themeDir = WindowsIcons::themeRoot() + u"/"_s + WindowsIcons::themeName();
        for(const QString& sub : QDir(themeDir).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            for(const QString& sub2 : QDir(themeDir + u"/"_s + sub).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                QVERIFY2(!QFileInfo::exists(themeDir + u"/"_s + sub + u"/"_s + sub2 + u"/drive-system.png"_s), qPrintable(sub + u"/"_s + sub2));
        checkEngine("41 files (old cache)");
        // the file comes back (an old backup restored by hand): still not a role, still never drawn, and the cache is still valid
        QFile f(retired);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(makeIco(kFakeLogo, {16, 32}));
        f.close();
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Valid);
        checkEngine("41 files (file put back)");
    }

    // ---- the places that ask for it ---------------------------------------------------------------------------------------------
    // "Este Computador" (every view and the details pane share iconForEntry): the system volume gets the Tux in the Windows theme, the other
    // fixed drives keep their own icon, OneDrive is still the downloaded one; the Fluent theme has no Tux and no logo (the generic drive).
    void thisComputerShowsTheTuxForTheSystemVolumeOnlyAndFluentIsUntouched() {
        QVERIFY(installCache(true));
        QVERIFY(WindowsIcons::load());
        ExplorerDriveEntry sys, data, usb;
        sys.system = true; sys.kind = ExplorerDriveEntry::Fixed;
        data.kind = ExplorerDriveEntry::Fixed;
        usb.kind = ExplorerDriveEntry::Removable;
        const auto pix = [](const ExplorerDriveEntry& e, int s, qreal dpr) {
            QImage im = ExplorerComputerPage::iconForEntry(e).pixmap(QSize(s, s), dpr).toImage().convertToFormat(QImage::Format_ARGB32);
            im.setDevicePixelRatio(1);
            return im;
        };
        for(bool dark : {false, true}) {
            QApplication::setPalette(palette(dark));
            ExplorerIcons::setWindowsSetPreferred(true);
            ExplorerIcons::installTheme();
            for(qreal dpr : {1.0, 1.5, 2.0})
                for(int s : kSizes) {
                    const QImage tux = pix(sys, s, dpr);
                    const QString what = u"%1 px dpr %2 %3"_s.arg(s).arg(dpr).arg(dark ? u"dark"_s : u"light"_s);
                    if(qEnvironmentVariableIsSet("TUX_SHOTS"))   // captures for the report: what the Este Computador page draws (physical pixels)
                        tux.save(qEnvironmentVariable("TUX_SHOTS") + u"/thispc-%1-%2px-dpr%3.png"_s.arg(dark ? u"dark"_s : u"light"_s).arg(s).arg(dpr), "PNG");
                    QVERIFY2(tux == expectedFramed(dark, qRound(s * dpr)), qPrintable(what));
                    const Counts c = countsOf(overBackground(tux, dark ? QColor(0x20, 0x20, 0x20) : QColor(Qt::white)));
                    QVERIFY2(c.green >= 1 && c.yellow >= 2 && c.fakeLogo == 0, qPrintable(what));
                    QVERIFY2(pix(data, s, dpr) != tux, qPrintable(what + u": a data drive must not be the Tux"_s));
                    QVERIFY2(pix(usb, s, dpr) != tux, qPrintable(what));
                }
            // OneDrive: still the downloaded file (the synthetic one: a solid colour that is a function of its path)
            const QColor one = QColor::fromHsv(int(qHash(u"Icons/folders/onedrive.ico"_s, 7u) % 360), 220, 210);
            const QImage od = ExplorerIcons::icon(u"onedrive"_s).pixmap(32, 32).toImage().convertToFormat(QImage::Format_ARGB32);
            const QRgb c = od.pixel(16, 16);
            QVERIFY2(qAbs(qRed(c) - one.red()) <= 3 && qAbs(qGreen(c) - one.green()) <= 3 && qAbs(qBlue(c) - one.blue()) <= 3, "the OneDrive icon changed");
        }
        // Fluent: no downloaded set, no redrawn layer: drive-system is not an icon and the page falls back to the generic drive, no Tux
        ExplorerIcons::setWindowsSetPreferred(false);
        QApplication::setPalette(palette(false));
        ExplorerIcons::installTheme();
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(ExplorerIcons::icon(u"drive-system"_s).isNull());
        for(int s : kSizes) {
            const QImage fluent = pix(sys, s, 1.0);
            QVERIFY(!fluent.isNull());
            QVERIFY2(fluent == pix(data, s, 1.0), "Fluent: the system drive is the same generic drive");
            const Counts c = countsOf(overBackground(fluent, Qt::white));
            QVERIFY2(c.yellow == 0 && c.fakeLogo == 0, "Fluent shows no Tux");
        }
    }

    // ---- QtSvg against the reference renderer -----------------------------------------------------------------------------------
    void qtSvgDrawsTheShippedArtLikeTheReferenceRendererOfTheOriginal() {
        for(bool dark : {false, true}) {
            const QColor bg = dark ? QColor(0x20, 0x20, 0x20) : QColor(Qt::white);
            for(int s : kSizes) {
                QImage ref(QStringLiteral(TUX_REFERENCE_DIR "/tux-%1.png").arg(s));
                QVERIFY2(!ref.isNull() && ref.size() == QSize(s, s), qPrintable(QString::number(s)));
                const QImage want = overBackground(ref.convertToFormat(QImage::Format_ARGB32_Premultiplied), bg);
                const QImage got = qtRender(artPath(dark), s, bg);
                const double d = meanDiff(got, want);
                QVERIFY2(d <= 3.0, qPrintable(u"%1 px %2: mean difference %3 per channel"_s.arg(s).arg(dark ? u"dark"_s : u"light"_s).arg(d)));
                if(s == 256) {   // the two blurs: a flat green disc (2.35) / a hard black ellipse (5.47), QtSvg before 6.7 without the filters, are far off
                    const double led = meanDiff(got, want, region(s, 78, 910, 278, 1110));
                    const double shadow = meanDiff(got, want, region(s, 40, 540, 560, 700));
                    QVERIFY2(led <= 0.8, qPrintable(u"%1 px LED halo %2"_s.arg(s).arg(led)));
                    QVERIFY2(shadow <= 2.6, qPrintable(u"%1 px shadow %2"_s.arg(s).arg(shadow)));
                }
            }
        }
    }
    void theShippedArtNeedsNoSvgFilterAndTheOriginalHasNoPlaceInTheResources() {
        QFile f(artPath(false));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray svg = f.readAll();
        QVERIFY(svg.size() > 3000 && svg.size() < 16 * 1024);
        QFile repo(QStringLiteral(SHIPPED_DRIVE_SYSTEM_SVG));   // the build compiled the file of the repository into the executable's resources
        QVERIFY(repo.open(QIODevice::ReadOnly));
        QCOMPARE(svg, repo.readAll());
        QFile dark(artPath(true));
        QVERIFY(dark.open(QIODevice::ReadOnly));
        QCOMPARE(dark.readAll(), svg);   // the same drawing in both schemes
        QVERIFY(!svg.contains("<filter") && !svg.contains("filter=") && !svg.contains("feGaussianBlur"));
        QVERIFY(svg.contains("viewBox=\"0 0 1254 1254\""));
        QVERIFY2(!QFileInfo::exists(u":/icons/win11-redrawn/16x16/places/drive-system.svg"_s), "the hand-hinted art of the old (Windows-derived) drive is gone");
        QVERIFY(!QFileInfo::exists(u":/icons/win11-redrawn/scalable/places/drive-system@16.svg"_s));
    }
};

QTEST_MAIN(TuxDriveTest)
#include "tst_tuxdrive.moc"
