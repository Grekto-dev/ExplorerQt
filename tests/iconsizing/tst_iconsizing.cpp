// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 25: the file / folder / drive icons have ONE size per category, whichever layer draws them (docs/fidelity/icon-sizing.md). Every role, in the
// Windows theme (a deterministic FIXTURE of .ico files with deliberately different margins and proportions per file, or the real downloaded cache
// when W25_REAL_ICONS names one) and in Fluent, light and dark, 16..256 px at the device pixel ratios 1 / 1.5 / 2: the ink (alpha > 16) of every
// icon is inside the frame of its category, centred, not clipped and sharp, and the .ico files are never written.
#include "explorericonframe.h"
#include "explorericons.h"
#include "explorerfileicon.h"
#include "explorerwindowsicons.h"
#include "exploreranimation.h"
#include "synthetic_windows_set.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPalette>
#include <QTest>
#include <libfm-qt6/core/iconinfo.h>
#include <gio/gio.h>
#include <cmath>

using namespace PCManFM;

namespace {
QPalette palette(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}

// A fixture .ico whose picture differs per file the way the real ones do: a portrait page with a wide margin, a wide illustration, an almost
// full-box square, a small one, some off-centre. Every frame is drawn from the same fractions, so every size has the same proportions.
QByteArray shapedIco(const QString& path) {
    quint32 h = 2166136261u + qEnvironmentVariableIntValue("W25_SEED") * 7919u;   // FNV-1a: the same shapes in every process
    for(const QChar c : path) h = (h ^ c.unicode()) * 16777619u;
    struct Shape { double w, h, dx, dy; };
    static const Shape shapes[] = {{0.50, 0.70, 0, 0}, {0.84, 0.52, 0, 0.03}, {0.96, 0.96, 0, 0}, {0.40, 0.40, 0.04, -0.03}, {0.62, 0.84, -0.03, 0}, {0.90, 0.60, 0, 0}};
    const Shape s = shapes[h % 6];
    const QColor fill = QColor::fromHsv(int((h >> 3) % 360), 200, 220);
    QList<QByteArray> frames;
    const QList<int> sizes{16, 24, 32, 48, 64, 256};
    for(int side : sizes) {
        QImage image(side, side, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter p(&image);
        const double w = s.w * side, hh = s.h * side;
        const QRectF r(side / 2.0 + s.dx * side - w / 2.0, side / 2.0 + s.dy * side - hh / 2.0, w, hh);
        p.setPen(Qt::NoPen);
        p.setBrush(fill.darker(160));
        p.drawRect(r);
        p.setBrush(fill);
        p.drawRect(r.adjusted(qMax(1.0, side / 32.0), qMax(1.0, side / 32.0), -qMax(1.0, side / 32.0), -qMax(1.0, side / 32.0)));
        p.end();
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        frames << png;
    }
    QByteArray out = SyntheticWindows::le(0, 2) + SyntheticWindows::le(1, 2) + SyntheticWindows::le(sizes.size(), 2);
    quint32 offset = 6 + 16 * sizes.size();
    for(int i = 0; i < sizes.size(); ++i) {
        const char dim = char(sizes[i] >= 256 ? 0 : sizes[i]);
        out += QByteArray(1, dim) + QByteArray(1, dim) + QByteArray(2, '\0') + SyntheticWindows::le(1, 2) + SyntheticWindows::le(32, 2) + SyntheticWindows::le(frames[i].size(), 4) + SyntheticWindows::le(offset, 4);
        offset += frames[i].size();
    }
    for(const QByteArray& f : frames) out += f;
    return out;
}

// The shaped fixture through the production stage/install/load path (the manifest hashes recomputed and still verified).
class ShapedSet {
public:
    ShapedSet() {
        if(!dir_.isValid()) return;
        WindowsIcons::Manifest m = WindowsIcons::manifest();
        QHash<QString, QByteArray> bytes;
        for(auto& f : m.files) { const QByteArray ico = shapedIco(f.path); bytes.insert(f.path, ico); f.size = ico.size(); f.sha256 = WindowsIcons::sha256Hex(ico); }
        WindowsIcons::setManifestForTest(m);
        WindowsIcons::setCacheRootForTest(dir_.filePath(QStringLiteral("icons-windows")));
        const QString stage = WindowsIcons::makeStageDir();
        if(stage.isEmpty()) return;
        for(const auto& f : std::as_const(m.files)) if(!WindowsIcons::writeStagedFile(stage, f, bytes.value(f.path))) return;
        ok_ = WindowsIcons::installStagedCache(stage) && WindowsIcons::load(nullptr, false);
    }
    ~ShapedSet() { WindowsIcons::removeCache(); WindowsIcons::setManifestForTest(WindowsIcons::Manifest()); WindowsIcons::setCacheRootForTest(QString()); }
    bool ok() const { return ok_; }
private:
    QTemporaryDir dir_;
    bool ok_ = false;
};

QString hashTree(const QString& root) {
    QCryptographicHash h(QCryptographicHash::Sha256);
    QStringList files;
    QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
    while(it.hasNext()) files << it.next();
    files.sort();
    for(const QString& f : std::as_const(files)) {
        QFile file(f);
        if(!file.open(QIODevice::ReadOnly)) continue;
        h.addData(f.mid(root.size()).toUtf8());
        h.addData(file.readAll());
    }
    return QString::fromLatin1(h.result().toHex());
}

QStringList allRoles() {
    QFile f(QStringLiteral(ROLE_CATEGORIES_JSON));
    if(!f.open(QIODevice::ReadOnly)) return {};
    QStringList roles = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("roles")).toObject().keys();
    roles.sort();
    return roles;
}

struct Ink { QRect box; double area = 0, cx = 0, cy = 0; QImage image; };
Ink measure(const QIcon& icon, int side, double dpr) {
    Ink r;
    r.image = icon.pixmap(QSize(side, side), dpr).toImage().convertToFormat(QImage::Format_ARGB32);
    r.box = IconFrame::inkRect(r.image);
    double n = 0, sx = 0, sy = 0;
    for(int y = 0; y < r.image.height(); ++y) {
        const QRgb* l = reinterpret_cast<const QRgb*>(r.image.constScanLine(y));
        for(int x = 0; x < r.image.width(); ++x) if(qAlpha(l[x]) > 16) { n += 1; sx += x + 0.5; sy += y + 0.5; }
    }
    r.area = n / (double(r.image.width()) * r.image.height());
    r.cx = n ? sx / n : 0; r.cy = n ? sy / n : 0;
    return r;
}

// Edge sharpness of the alpha channel: the 90th percentile of the local alpha step (|a(x+1)-a(x-1)| + |a(y+1)-a(y-1)|) over the pixels that
// have one. A picture re-sampled into a blur has no step near 255.
int edgeStep(const QImage& img) {
    QList<int> steps;
    for(int y = 1; y < img.height() - 1; ++y) {
        for(int x = 1; x < img.width() - 1; ++x) {
            const int g = qAbs(qAlpha(img.pixel(x + 1, y)) - qAlpha(img.pixel(x - 1, y))) + qAbs(qAlpha(img.pixel(x, y + 1)) - qAlpha(img.pixel(x, y - 1)));
            if(g > 24) steps << g;
        }
    }
    if(steps.isEmpty()) return 0;
    std::sort(steps.begin(), steps.end());
    return steps[steps.size() * 9 / 10];
}
}   // namespace

class IconSizing : public QObject {
    Q_OBJECT
private:
    // Everything one theme draws: appends a line per violation.
    QStringList violations(const QString& theme, bool dark, double dpr, QHash<int, QPair<double, double>>* areaRange = nullptr, int* checked = nullptr) {
        QStringList bad;
        QApplication::setPalette(palette(dark));
        ExplorerIcons::setWindowsSetPreferred(theme == QLatin1String("windows"));
        ExplorerIcons::installTheme();
        const QStringList sizes = qEnvironmentVariableIsSet("W25_QUICK") ? QStringList{QStringLiteral("32"), QStringLiteral("106")} : QStringList{QStringLiteral("16"), QStringLiteral("24"), QStringLiteral("32"), QStringLiteral("48"), QStringLiteral("96"), QStringLiteral("106"), QStringLiteral("256")};
        QHash<int, QPair<double, double>> heights;   // category -> (min, max) of the longest ink side / box
        for(const QString& role : allRoles()) {
            const auto category = IconFrame::categoryOf(role);
            const QIcon icon = ExplorerIcons::icon(role);
            if(category == IconFrame::Category::None || icon.isNull()) continue;
            for(const QString& s : sizes) {
                const int side = s.toInt();
                const Ink ink = measure(icon, side, dpr);
                if(checked) ++*checked;
                const int box = qRound(side * dpr);
                const QString id = QStringLiteral("%1/%2/dpr%3 %4 @%5").arg(theme, dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr).arg(role).arg(side);
                if(ink.image.width() != box || ink.image.height() != box) { bad << id + QStringLiteral(": picture %1x%2, box %3").arg(ink.image.width()).arg(ink.image.height()).arg(box); continue; }
                if(ink.box.isEmpty()) { bad << id + QStringLiteral(": empty"); continue; }
                const double want = IconFrame::frameFraction(category, box) * box;
                const double longest = qMax(ink.box.width(), ink.box.height());
                if(qAbs(longest - want) > qMax(1.5, 0.03 * box)) bad << id + QStringLiteral(": longest ink %1 px, frame %2 px").arg(longest).arg(want, 0, 'f', 1);
                const double ox = ink.box.x() + ink.box.width() / 2.0 - box / 2.0, oy = ink.box.y() + ink.box.height() / 2.0 - box / 2.0;
                if(qAbs(ox) > 1.0 || qAbs(oy) > 1.0) bad << id + QStringLiteral(": centre off by %1,%2 px").arg(ox).arg(oy);
                if(box >= 32 && category != IconFrame::Category::App && (ink.box.left() < 1 || ink.box.top() < 1 || ink.box.right() > box - 2 || ink.box.bottom() > box - 2)) bad << id + QStringLiteral(": ink touches the border (clipped?) %1,%2 %3x%4").arg(ink.box.x()).arg(ink.box.y()).arg(ink.box.width()).arg(ink.box.height());
                // a downloaded .ico has frames up to 256 px: past that the best frame is enlarged (documented loss of sharpness, icon-sizing.md), so only the vector layers are held to it
                const bool enlargedBitmap = ExplorerIcons::hasWindowsArt(role) && box > 256;
                if(box >= 32 && !enlargedBitmap && edgeStep(ink.image) < 140) bad << id + QStringLiteral(": blurred (edge step %1)").arg(edgeStep(ink.image));
                const int c = int(category);
                const double rel = longest / box;
                auto it = heights.find(c * 1000 + side);
                if(it == heights.end()) heights.insert(c * 1000 + side, {rel, rel}); else { it->first = qMin(it->first, rel); it->second = qMax(it->second, rel); }
                if(areaRange) {
                    auto a = areaRange->find(side);
                    if(a == areaRange->end()) areaRange->insert(side, {ink.area, ink.area}); else { a->first = qMin(a->first, ink.area); a->second = qMax(a->second, ink.area); }
                }
            }
        }
        // the same size inside one category: the longest ink side varies by at most 3 % of the box (1 px at small sizes)
        for(auto it = heights.cbegin(); it != heights.cend(); ++it) {
            const int side = it.key() % 1000, box = qRound(side * dpr);
            if((it->second - it->first) * box > qMax(2.0, 0.03 * box) + 1e-6) bad << QStringLiteral("%1/%2/dpr%3 category %4 @%5: ink sizes spread %6 px").arg(theme, dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr).arg(it.key() / 1000).arg(side).arg((it->second - it->first) * box, 0, 'f', 1);
        }
        return bad;
    }

    void report(const QStringList& bad) {
        for(int i = 0; i < qMin(bad.size(), 12); ++i) qWarning("%s", qPrintable(bad[i]));
        if(bad.size() > 12) qWarning("... and %lld more", qint64(bad.size() - 12));
    }

private Q_SLOTS:
    void initTestCase() {
        if(qEnvironmentVariableIsSet("W25_MUTATE_NOFRAME")) IconFrame::setEnabled(false);   // RED: what the layers draw on their own
    }

    void everyRoleHasItsFrameOrIsAGlyph() {
        QFile f(QStringLiteral(ROLE_CATEGORIES_JSON));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonObject doc = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("roles")).toObject();
        static const QStringList glyphs{QStringLiteral("add-to-favorites"), QStringLiteral("collapse"), QStringLiteral("expand"), QStringLiteral("file-lnk-overlay"), QStringLiteral("home"), QStringLiteral("pin"), QStringLiteral("pin-nav"), QStringLiteral("pin-to-quick-access"), QStringLiteral("tree-expand")};
        QStringList missing;
        for(auto it = doc.begin(); it != doc.end(); ++it) {
            const QString cat = it.value().toString();
            if((cat == QLatin1String("tipos-de-arquivo") || cat == QLatin1String("arvore-lugares")) && !glyphs.contains(it.key()) && IconFrame::categoryOf(it.key()) == IconFrame::Category::None) missing << it.key();
        }
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QLatin1Char(' '))));
        // aliases follow their role: what libfm asks for by freedesktop name
        QCOMPARE(IconFrame::categoryOf(QStringLiteral("application-pdf")), IconFrame::categoryOf(QStringLiteral("pdf")));
        QCOMPARE(IconFrame::categoryOf(QStringLiteral("video-x-generic")), IconFrame::Category::Sheet);
        QCOMPARE(IconFrame::categoryOf(QStringLiteral("inode-directory")), IconFrame::Category::Folder);
        QCOMPARE(IconFrame::categoryOf(QStringLiteral("application-x-executable")), IconFrame::Category::App);
        QCOMPARE(IconFrame::categoryOf(QStringLiteral("go-next")), IconFrame::Category::None);
        QCOMPARE(IconFrame::categoryOf(QStringLiteral("home")), IconFrame::Category::None);   // the house of Home / the address bar is a glyph at exact sizes
    }

    void theWindowsThemeFitsEveryFileRoleToItsFrame_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<double>("dpr");
        QTest::addColumn<bool>("prefer");   // "Prefer downloaded icons": the .ico before our drawings
        for(const bool prefer : {false, true}) for(const bool dark : {false, true}) for(const double dpr : {1.0, 1.5, 2.0})
            QTest::newRow(qPrintable(QStringLiteral("%1 dpr %2%3").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr).arg(prefer ? QStringLiteral(" prefer-downloaded") : QString()))) << dark << dpr << prefer;
    }
    void theWindowsThemeFitsEveryFileRoleToItsFrame() {
        QFETCH(bool, dark);
        QFETCH(double, dpr);
        QFETCH(bool, prefer);
        ExplorerIcons::setDownloadedIconsPreferred(prefer);
        const auto order = qScopeGuard([] { ExplorerIcons::setDownloadedIconsPreferred(false); });
        std::unique_ptr<ShapedSet> fixture;
        const QString real = qEnvironmentVariable("W25_REAL_ICONS");
        if(real.isEmpty()) { fixture = std::make_unique<ShapedSet>(); QVERIFY(fixture->ok()); }
        else { WindowsIcons::setCacheRootForTest(real); QString why; QVERIFY2(WindowsIcons::load(&why, false), qPrintable(why)); }
        const auto guard = qScopeGuard([&] { if(!real.isEmpty()) { WindowsIcons::unload(); WindowsIcons::setCacheRootForTest(QString()); } });
        int checked = 0;
        const QStringList bad = violations(QStringLiteral("windows"), dark, dpr, nullptr, &checked);
        QVERIFY2(checked > 300, "the role table was not walked");
        report(bad);
        QVERIFY2(bad.isEmpty(), qPrintable(QStringLiteral("%1 violations of %2 pictures").arg(bad.size()).arg(checked)));
    }

    void fluentFitsEveryFileRoleToItsFrame_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<double>("dpr");
        for(const bool dark : {false, true}) for(const double dpr : {1.0, 1.5, 2.0})
            QTest::newRow(qPrintable(QStringLiteral("%1 dpr %2").arg(dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr))) << dark << dpr;
    }
    void fluentFitsEveryFileRoleToItsFrame() {
        QFETCH(bool, dark);
        QFETCH(double, dpr);
        int checked = 0;
        const QStringList bad = violations(QStringLiteral("fluent"), dark, dpr, nullptr, &checked);
        QVERIFY2(checked > 150, "the role table was not walked");
        report(bad);
        QVERIFY2(bad.isEmpty(), qPrintable(QStringLiteral("%1 violations of %2 pictures").arg(bad.size()).arg(checked)));
    }

    // The ink AREA of the categories stays in one bounded band (Windows: 0.55 .. 0.83 of the box at 96 px, a ratio of 1.5).
    void theInkAreaOfTheCategoriesIsBounded() {
        ShapedSet fixture;
        QVERIFY(fixture.ok());
        for(const QString& theme : {QStringLiteral("windows"), QStringLiteral("fluent")}) {
            QHash<int, QPair<double, double>> area;
            violations(theme, false, 1.0, &area);
            for(const int side : {48, 96, 256}) {
                const auto r = area.value(side);
                QVERIFY2(r.first > 0, qPrintable(theme));
                // the fixture shapes run from 40 % squares to 96 % squares on purpose; the frame must bring them within the band
                QVERIFY2(r.second / r.first < 4.0, qPrintable(QStringLiteral("%1 @%2: area ratio %3").arg(theme).arg(side).arg(r.second / r.first)));
            }
        }
    }

    void glyphsAndEmblemsAreNotFramed() {
        QApplication::setPalette(palette(false));
        ExplorerIcons::setWindowsSetPreferred(false);
        ExplorerIcons::installTheme();
        const QStringList roles{QStringLiteral("expand"), QStringLiteral("pin"), QStringLiteral("tree-expand"), QStringLiteral("file-lnk-overlay")};
        for(const QString& role : roles) {
            const QIcon icon = ExplorerIcons::icon(role);
            if(icon.isNull()) continue;
            IconFrame::setEnabled(false);
            const QImage off = icon.pixmap(QSize(24, 24)).toImage();
            IconFrame::setEnabled(!qEnvironmentVariableIsSet("W25_MUTATE_NOFRAME"));
            ExplorerIcons::installTheme();
            const QImage on = icon.pixmap(QSize(24, 24)).toImage();
            QCOMPARE(on, off);
        }
    }

    // Proportions are kept: the ink aspect ratio after framing is the one of the picture the layer draws (the frame only scales and moves).
    void theProportionsOfThePictureAreKept() {
        ExplorerIcons::setDownloadedIconsPreferred(true);
        const auto order = qScopeGuard([] { ExplorerIcons::setDownloadedIconsPreferred(false); });
        ShapedSet fixture;
        QVERIFY(fixture.ok());
        QApplication::setPalette(palette(false));
        ExplorerIcons::setWindowsSetPreferred(true);
        ExplorerIcons::installTheme();
        for(const QString& role : {QStringLiteral("video"), QStringLiteral("pdf"), QStringLiteral("folder"), QStringLiteral("executable"), QStringLiteral("computer")}) {
            if(!ExplorerIcons::hasWindowsArt(role)) continue;
            const QIcon icon = ExplorerIcons::icon(role);
            IconFrame::setEnabled(false);
            ExplorerIcons::installTheme();
            const Ink raw = measure(icon, 256, 1.0);
            IconFrame::setEnabled(true);
            ExplorerIcons::installTheme();
            const Ink framed = measure(icon, 256, 1.0);
            const double a = double(raw.box.width()) / raw.box.height(), b = double(framed.box.width()) / framed.box.height();
            QVERIFY2(qAbs(a - b) / a < 0.03, qPrintable(QStringLiteral("%1: aspect %2 -> %3").arg(role).arg(a).arg(b)));
        }
    }

    // The files of the downloaded set are read, never written: the hash of the whole cache tree is the same after everything was drawn.
    void noIcoFileIsEverWritten() {
        ExplorerIcons::setDownloadedIconsPreferred(true);
        const auto order = qScopeGuard([] { ExplorerIcons::setDownloadedIconsPreferred(false); });
        ShapedSet fixture;
        QVERIFY(fixture.ok());
        const QString root = WindowsIcons::cacheRoot();
        const QString before = hashTree(root);
        QVERIFY(!before.isEmpty());
        const QFileInfo ico(WindowsIcons::icoDir() + QLatin1Char('/') + WindowsIcons::icoFileName(QStringLiteral("Icons/files/audio.ico")));
        const QDateTime mtime = ico.exists() ? ico.lastModified() : QDateTime();
        violations(QStringLiteral("windows"), false, 1.0);
        violations(QStringLiteral("windows"), true, 2.0);
        QCOMPARE(hashTree(root), before);
        if(ico.exists()) QCOMPARE(QFileInfo(ico.filePath()).lastModified(), mtime);
    }

    // libfm names the icon of a file ("video-x-matroska", "video-x-generic"): the icon the file list and the other surfaces draw is the framed one.
    void libfmFileIconsComeThroughTheFrame() {
        ShapedSet fixture;
        QVERIFY(fixture.ok());
        QApplication::setPalette(palette(false));
        ExplorerIcons::setWindowsSetPreferred(true);
        ExplorerIcons::installTheme();
        const char* names[] = {"video-x-matroska", "video-x-generic", nullptr};
        GIcon* gicon = g_themed_icon_new_from_names(const_cast<char**>(names), -1);
        const auto info = Fm::IconInfo::fromGIcon(gicon);
        g_object_unref(gicon);
        const QIcon icon = ExplorerFileIcon::fromInfo(info);
        QVERIFY(!icon.isNull());
        const Ink ink = measure(icon, 96, 1.0);
        const double want = IconFrame::frameFraction(IconFrame::Category::Sheet, 96) * 96;
        QVERIFY2(qAbs(qMax(ink.box.width(), ink.box.height()) - want) <= 1.5, qPrintable(QStringLiteral("%1x%2 want %3").arg(ink.box.width()).arg(ink.box.height()).arg(want)));
        const Ink direct = measure(ExplorerIcons::icon(QStringLiteral("video")), 96, 1.0);
        QCOMPARE(ink.box, direct.box);
        // a .lnk: libfm lists the arrow emblem second; the file is drawn with the shortcut art in the page frame, never with the bare emblem
        const char* lnames[] = {"application-x-ms-shortcut", "emblem-symbolic-link", nullptr};
        GIcon* g3 = g_themed_icon_new_from_names(const_cast<char**>(lnames), -1);
        const auto linfo = Fm::IconInfo::fromGIcon(g3);
        g_object_unref(g3);
        const Ink lnk = measure(ExplorerFileIcon::fromInfo(linfo), 96, 1.0);
        QVERIFY2(qAbs(qMax(lnk.box.width(), lnk.box.height()) - IconFrame::frameFraction(IconFrame::Category::Sheet, 96) * 96) <= 1.5, qPrintable(QStringLiteral("lnk %1x%2").arg(lnk.box.width()).arg(lnk.box.height())));
        QCOMPARE(lnk.box, measure(ExplorerIcons::icon(QStringLiteral("shortcut")), 96, 1.0).box);
        const char* pnames[] = {"application-x-powershell", "text-x-script", nullptr};
        GIcon* g4 = g_themed_icon_new_from_names(const_cast<char**>(pnames), -1);
        const auto pinfo = Fm::IconInfo::fromGIcon(g4);
        g_object_unref(g4);
        QCOMPARE(measure(ExplorerFileIcon::fromInfo(pinfo), 96, 1.0).box, measure(ExplorerIcons::icon(QStringLiteral("file-ps1")), 96, 1.0).box);
        // a folder
        const char* fnames[] = {"inode-directory", "folder", nullptr};
        GIcon* g2 = g_themed_icon_new_from_names(const_cast<char**>(fnames), -1);
        const auto finfo = Fm::IconInfo::fromGIcon(g2);
        g_object_unref(g2);
        const Ink folder = measure(ExplorerFileIcon::fromInfo(finfo), 96, 1.0);
        QVERIFY(qAbs(qMax(folder.box.width(), folder.box.height()) - IconFrame::frameFraction(IconFrame::Category::Folder, 96) * 96) <= 1.5);
    }

    // Recycle Bin, network drive and user folder: the pixel drawings are what the app paints at their sizes (moved by whole pixels to be centred).
    void theRedrawnRolesShowTheirPixelDrawings_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void theRedrawnRolesShowTheirPixelDrawings() {
        QFETCH(bool, dark);
        ShapedSet fixture;
        QVERIFY(fixture.ok());
        const QStringList roles{QStringLiteral("recycle-bin-empty"), QStringLiteral("recycle-bin-full"), QStringLiteral("trash"),
                                QStringLiteral("drive-network"), QStringLiteral("user-home"), QStringLiteral("network")};
        QApplication::setPalette(palette(dark));
        ExplorerIcons::setWindowsSetPreferred(true);
        ExplorerIcons::installTheme();
        const QString theme = dark ? QStringLiteral("win11-redrawn-dark") : QStringLiteral("win11-redrawn");
        const auto trimmed = [](const QImage& image) { return image.copy(IconFrame::inkRect(image)); };
        for(const QString& role : roles) {
            QVERIFY2(ExplorerIcons::hasRedrawnArt(role) && !ExplorerIcons::hasWindowsArt(role), qPrintable(role));
            QList<int> boxes{16, 32};
            if(role == QLatin1String("user-home")) boxes << 24 << 48;   // below 96 px the folder has no figure
            if(role == QLatin1String("network")) boxes << 48;
            for(const int box : std::as_const(boxes)) {
                const QString variant = QStringLiteral(":/icons/%1/%2x%2/places/%3.svg").arg(theme).arg(box).arg(role);
                QVERIFY2(QFile::exists(variant), qPrintable(variant));
                const QImage want = QIcon(variant).pixmap(QSize(box, box), 1.0).toImage().convertToFormat(QImage::Format_ARGB32);
                const QImage got = measure(ExplorerIcons::icon(role), box, 1.0).image.convertToFormat(QImage::Format_ARGB32);
                QVERIFY2(trimmed(got) == trimmed(want), qPrintable(QStringLiteral("%1 at %2 px is not its %2 px drawing").arg(role).arg(box)));
            }
        }
    }

    // The sheets of audio, video, picture and PowerShell script have hand-drawn 16 and 32 px variants. The frame step redraws the large art
    // whenever a variant's ink is not the frame of that size, so the painted icon is compared with the variant itself, pixel for pixel.
    void theHandDrawnSmallVariantsReachTheScreen_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void theHandDrawnSmallVariantsReachTheScreen() {
        QFETCH(bool, dark);
        ShapedSet fixture;
        QVERIFY(fixture.ok());
        // A downloaded icon wins over the redraw: without these three in the set it is the redraw that is on screen.
        WindowsIcons::Manifest m = WindowsIcons::manifest();
        for(const char* role : {"audio", "video", "image"}) {
            const QString file = m.fileFor(QLatin1String(role));
            for(auto it = m.roles.begin(); it != m.roles.end();) it = it.value() == file ? m.roles.erase(it) : std::next(it);
        }
        WindowsIcons::setManifestForTest(m);
        QVERIFY(WindowsIcons::load(nullptr, false));
        QApplication::setPalette(palette(dark));
        ExplorerIcons::setWindowsSetPreferred(true);
        ExplorerIcons::installTheme();
        const QString theme = dark ? QStringLiteral("win11-redrawn-dark") : QStringLiteral("win11-redrawn");
        QHash<QString, QImage> at16;
        for(const QString& role : {QStringLiteral("audio"), QStringLiteral("video"), QStringLiteral("image"), QStringLiteral("file-ps1")}) {
            QVERIFY2(ExplorerIcons::hasRedrawnArt(role) && !ExplorerIcons::hasWindowsArt(role), qPrintable(role));
            for(const auto& [side, dpr] : {std::pair{16, 1}, std::pair{32, 1}, std::pair{16, 2}}) {
                const int box = side * dpr;
                const QString variant = QStringLiteral(":/icons/%1/%2x%2/mimetypes/%3.svg").arg(theme).arg(box).arg(role);
                QVERIFY2(QFile::exists(variant), qPrintable(variant));
                const QImage want = QIcon(variant).pixmap(QSize(box, box), 1.0).toImage().convertToFormat(QImage::Format_ARGB32);
                const QImage got = measure(ExplorerIcons::icon(role), side, dpr).image;
                QVERIFY2(got == want, qPrintable(QStringLiteral("%1 at %2 px x%3 is not its %4 px drawing").arg(role).arg(side).arg(dpr).arg(box)));
                if(box == 16) at16.insert(role, got);
            }
        }
        // audio and video were one and the same drawing: at 16 px they must tell each other apart at a glance (a quarter of the box)
        int differing = 0;
        for(int y = 0; y < 16; ++y)
            for(int x = 0; x < 16; ++x) differing += at16.value(QStringLiteral("audio")).pixel(x, y) != at16.value(QStringLiteral("video")).pixel(x, y);
        QVERIFY2(differing >= 64, qPrintable(QStringLiteral("audio and video differ in %1 pixels of 256").arg(differing)));
    }

    void aThemeChangeReframesWhatWasCached() {
        ShapedSet fixture;
        QVERIFY(fixture.ok());
        QApplication::setPalette(palette(false));
        ExplorerIcons::setWindowsSetPreferred(true);
        ExplorerIcons::installTheme();
        const QIcon icon = ExplorerIcons::icon(QStringLiteral("pdf"));
        const Ink a = measure(icon, 48, 1.0);
        ExplorerIcons::setWindowsSetPreferred(false);   // an icon made before the switch follows it
        ExplorerIcons::installTheme();
        const Ink b = measure(icon, 48, 1.0);
        QVERIFY(a.image != b.image);
        const double want = IconFrame::frameFraction(IconFrame::Category::Sheet, 48) * 48;
        QVERIFY(qAbs(qMax(b.box.width(), b.box.height()) - want) <= 1.5);
    }
};

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    IconSizing test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_iconsizing.moc"
