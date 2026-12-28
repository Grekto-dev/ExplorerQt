// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "exploreraddressicon.h"
#include "explorericons.h"
#include "explorerbreadcrumb.h"
#include "explorerlibraries.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIconEngine>
#include <QImageReader>
#include <QPaintDevice>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QStyle>
#include <QToolButton>
#include <QtGlobal>

static void initializeAddressGlyphResources() {
    static const bool initialized = [] {
        Q_INIT_RESOURCE(address_glyphs);   // icons/clean/svg/addressbar-*.svg, embedded in every build (also Fluent-only)
        return true;
    }();
    Q_UNUSED(initialized)
}

namespace PCManFM {
namespace ExplorerAddressIcon {
namespace {

struct RasterKey {
    int kind;
    QRgb ink;
    int alpha;
    QSize physical;
    int dprMilli;
    bool operator==(const RasterKey& o) const { return kind == o.kind && ink == o.ink && alpha == o.alpha && physical == o.physical && dprMilli == o.dprMilli; }
};
size_t qHash(const RasterKey& k, size_t seed = 0) noexcept {
    return qHashMulti(seed, k.kind, k.ink, k.alpha, k.physical.width(), k.physical.height(), k.dprMilli);
}

std::optional<bool> g_silhouetteOverride;

QHash<RasterKey, QImage>& renderCache() {
    static QHash<RasterKey, QImage> cache;
    return cache;
}

const QByteArray& source(Kind kind) {
    static QHash<int, QByteArray> sources;
    auto it = sources.find(int(kind));
    if(it == sources.end()) {
        initializeAddressGlyphResources();
        QFile file(resourcePath(kind));
        it = sources.insert(int(kind), file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray());
    }
    return it.value();
}

class AddressGlyphEngine final : public QIconEngine {
public:
    AddressGlyphEngine(QToolButton* owner, Kind kind, const QIcon& art = QIcon()) : owner_(owner), kind_(kind), art_(art) {}
    QIconEngine* clone() const override { return new AddressGlyphEngine(owner_, kind_, art_); }
    QString key() const override { return QStringLiteral("explorer-address-glyph"); }
    QString iconName() override { return {}; }
    bool isNull() override { return false; }
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }
    QList<QSize> availableSizes(QIcon::Mode, QIcon::State) override { return {}; }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        painter->drawPixmap(rect.topLeft(), scaledPixmap(rect.size(), mode, state, dpr));
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return scaledPixmap(size, mode, state, 1.0); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        if(size.isEmpty()) return {};
        // The previous coloured `computer` icon: what the crumb showed before the silhouette. Used when the silhouette is switched off for the
        // Fluent set, and when the SVG cannot be rasterised (no working SVG image plugin): the first crumb must never turn into nothing.
        const auto previous = [&] {
            const QIcon coloured = ExplorerIcons::icon(kind_ == Kind::Home && owner_ && owner_->property("explorerHomePage").toBool() ? QStringLiteral("home") : QStringLiteral("computer"));
            if(!(owner_ && owner_->property("explorerLead").toBool()) || size.width() <= size.height()) return coloured.pixmap(size, scale, mode, state);
            // wide lead box: the 16 px icon at its left edge
            const QSize cell(size.height(), size.height());
            QImage canvas(QSize(qRound(size.width() * scale), qRound(size.height() * scale)), QImage::Format_ARGB32_Premultiplied);
            canvas.fill(Qt::transparent);
            QPainter q(&canvas);
            const QPixmap art = coloured.pixmap(cell, scale, mode, state);
            q.drawPixmap(QRect(0, 0, qRound(cell.width() * scale), qRound(cell.height() * scale)), art);   // physical pixels (the canvas is tagged with its ratio afterwards)
            q.end();
            canvas.setDevicePixelRatio(scale);
            return QPixmap::fromImage(canvas);
        };
        if(!art_.isNull()) {   // the own picture of the library that is the current folder, in the same 16 px cell
            const QSize cell(qMin(16, size.width()), qMin(16, size.height()));
            QImage canvas(QSize(qRound(size.width() * scale), qRound(size.height() * scale)), QImage::Format_ARGB32_Premultiplied);
            canvas.fill(Qt::transparent);
            QPainter p(&canvas);
            const bool lead = owner_ && owner_->property("explorerLead").toBool();
            const QSize physical(qRound(cell.width() * scale), qRound(cell.height() * scale));
            p.drawPixmap(QRect(QPoint(lead ? 0 : (canvas.width() - physical.width()) / 2, (canvas.height() - physical.height()) / 2), physical), art_.pixmap(cell, scale, mode, state));
            p.end();
            canvas.setDevicePixelRatio(scale);
            return QPixmap::fromImage(canvas);
        }
        if(!silhouetteActive()) return previous();
        const auto group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
        const QColor ink = owner_ ? owner_->palette().color(group, QPalette::ButtonText) : QColor(0x20, 0x20, 0x20);
        // The glyph is a fixed 16 logical px cell (as in Explorer) centred in the box the style asks for: QToolButton draws the
        // pixmap of iconSize (24 after Fm::PathButton's PM_ToolBarIconSize), it does not call paint().
        const QSize cell(qMin(16, size.width()), qMin(16, size.height()));
        QImage glyph = render(kind_, cell, scale, ink);
        if(glyph.isNull()) return previous();
        glyph.setDevicePixelRatio(1.0);   // composed in physical pixels below: a dpr-tagged image would be drawn at its logical size
        QImage canvas(QSize(qRound(size.width() * scale), qRound(size.height() * scale)), QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        QPainter p(&canvas);
        // The leading crumb of Home / This PC has a wider icon box (the room of the chevron that follows the icon): glyph at its left edge.
        const bool lead = owner_ && owner_->property("explorerLead").toBool();
        p.drawImage(lead ? 0 : (canvas.width() - glyph.width()) / 2, (canvas.height() - glyph.height()) / 2, glyph);
        p.end();
        canvas.setDevicePixelRatio(scale);
        return QPixmap::fromImage(canvas);
    }
private:
    QPointer<QToolButton> owner_;
    Kind kind_;
    QIcon art_;
};

}  // namespace

bool silhouetteInFluent() {
    return g_silhouetteOverride ? *g_silhouetteOverride : kSilhouetteInFluent;
}

bool silhouetteActive() {
    return silhouetteInFluent() || ExplorerIcons::windowsSetActive();
}

void setSilhouetteInFluentOverride(std::optional<bool> value) {
    g_silhouetteOverride = value;
}

QString kindName(Kind kind) {
    switch(kind) {
    case Kind::Home: return QStringLiteral("addressbar-home");
    case Kind::Gallery: return QStringLiteral("addressbar-gallery");
    case Kind::Network: return QStringLiteral("addressbar-network");
    case Kind::Computer: break;
    }
    return QStringLiteral("addressbar-computer");
}

QString resourcePath(Kind kind) {
    return QStringLiteral(":/address-glyphs/") + kindName(kind) + QStringLiteral(".svg");
}

Kind kindFor(const Fm::FilePath& current, const QString& homePath) {
    if(!current.isValid()) return Kind::Computer;
    if(current.isNative()) {
        const QString local = QDir::cleanPath(QString::fromUtf8(current.localPath().get()));
        const QString home = QDir::cleanPath(homePath);
        // The symlink-to-Home test touches the file system on the GUI thread: never on a remote / user-space mount (a dead one would freeze the
        // window that is being opened on it) nor before the mount table is known (docs/fidelity/startup-blocking.md).
        const bool maybeLink = !home.isEmpty() && CrumbIO::mountTableParseCount() > 0 && !CrumbIO::isRemoteMountCached(local.toUtf8());
        if(!home.isEmpty() && (local == home || (maybeLink && QFileInfo::exists(local) && QFileInfo(local).canonicalFilePath() == QFileInfo(home).canonicalFilePath()))) {
            return Kind::Home;
        }
        return Kind::Computer;
    }
    if(current.hasUriScheme("home")) return Kind::Home;   // Home (home:///): the house glyph
    for(const char* scheme : {"trash", "computer", "menu", "recent", "search"}) {
        if(current.hasUriScheme(scheme)) return Kind::Computer;
    }
    if(current.hasUriScheme("gallery")) return Kind::Gallery;
    return Kind::Network;   // network://, smb://, sftp://, ftp://, dav://... (no mapped network drive was measured: UNMEASURED in the reference)
}

Kind kindFor(const Fm::FilePath& current) {
    return kindFor(current, QDir::homePath());
}

namespace {
struct VirtualPlace { const char* uri; const char* source; };
// the strings are the navigation pane's (context PCManFM::ExplorerNav): the bar and the pane never name a place differently
const VirtualPlace kPlaces[] = {
    {"home:///", QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Início")},
    {"computer:///", QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Este Computador")},
    {"trash:///", QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Lixeira")},
    {"network:///", QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Rede")},
};
QString nameOf(const VirtualPlace& place) { return QCoreApplication::translate("PCManFM::ExplorerNav", place.source); }
}   // namespace

QString virtualRootUri(const Fm::FilePath& current) {
    if(!current.isValid() || current.isNative()) return {};
    Fm::FilePath root = current;
    for(int depth = 0; depth < 256; ++depth) {   // a bounded walk: some URI types return the path itself as its own parent
        const Fm::FilePath parent = root.parent();
        if(!parent.isValid() || parent == root) break;
        root = parent;
    }
    const QString uri = QString::fromUtf8(root.uri().get());
    for(const VirtualPlace& place : kPlaces) if(uri == QLatin1String(place.uri)) return uri;
    return {};
}

QString virtualRootName(const Fm::FilePath& current) {
    const QString uri = virtualRootUri(current);
    for(const VirtualPlace& place : kPlaces) if(uri == QLatin1String(place.uri)) return nameOf(place);
    return {};
}

Fm::FilePath desktopUpTarget(const Fm::FilePath& current) {
    if(!current.isValid() || current.isNative()) return Fm::FilePath();
    const QString uri = QString::fromUtf8(current.uri().get());
    if(virtualRootUri(current) != uri) return Fm::FilePath();   // a folder inside the Recycle Bin, a remote host...: its own parent
    const QString desktop = ExplorerLibraries::path(ExplorerLibraries::Desktop);
    if(desktop.isEmpty()) return Fm::FilePath();
    const QByteArray local = QFile::encodeName(QDir::cleanPath(desktop));
    // A folder the user chose is never looked at here: it may be on (or link into) a mount that does not answer, and this runs on the GUI
    // thread while the first window opens. Going there reports what is wrong with it.
    if(!ExplorerLibraries::isCustomPath(ExplorerLibraries::Desktop) && (CrumbIO::isRemoteMountCached(local) || !QFileInfo(desktop).isDir()))
        return Fm::FilePath();
    return Fm::FilePath::fromLocalPath(local.constData());
}

QString desktopUpName(const Fm::FilePath& current) {
    const Fm::FilePath target = desktopUpTarget(current);
    if(!target.isValid()) return QString();
    if(ExplorerLibraries::isCustomPath(ExplorerLibraries::Desktop) || !ExplorerLibraries::customName(ExplorerLibraries::Desktop).isEmpty())
        return ExplorerLibraries::name(ExplorerLibraries::Desktop);
    return QFileInfo(QString::fromUtf8(target.localPath().get())).fileName();
}

QString upToolTip(const Fm::FilePath& current) {
    const QString desktop = desktopUpName(current);
    // the context is MainWindow's: the same string the navigation row was always named with
    if(desktop.isEmpty()) return QCoreApplication::translate("PCManFM::MainWindow", "Uma pasta acima");
    return QCoreApplication::translate("PCManFM::MainWindow", "Até \"%1\" (Alt + Seta para Cima)").arg(desktop);
}

QString uriForTypedName(const QString& typed) {
    const QString text = typed.trimmed();
    if(text.isEmpty()) return {};
    for(const VirtualPlace& place : kPlaces) if(text.compare(nameOf(place), Qt::CaseInsensitive) == 0) return QString::fromLatin1(place.uri);
    return ExplorerLibraries::folderForTypedName(text);   // a library by its name (the user's own or the usual one): its folder
}

QImage render(Kind kind, const QSize& logical, qreal dpr, const QColor& ink) {
    if(logical.isEmpty() || dpr <= 0) return {};
    QHash<RasterKey, QImage>& cache = renderCache();
    const QSize physical(qRound(logical.width() * dpr), qRound(logical.height() * dpr));
    const RasterKey key{int(kind), ink.rgb(), ink.alpha(), physical, qRound(dpr * 1000)};
    const auto hit = cache.constFind(key);
    if(hit != cache.cend()) return hit.value();
    QByteArray svg = source(kind);
    if(svg.isEmpty()) return {};
    svg.replace("currentColor", ink.name(QColor::HexRgb).toLatin1());
    // The art is a square 16-unit cell: fit the box's shorter side, centred.
    const int side = qMin(physical.width(), physical.height());
    QBuffer buffer(&svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    reader.setScaledSize(QSize(side, side));
    const QImage art = reader.read();
    if(art.isNull()) return {};
    QImage out(physical, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.drawImage((physical.width() - side) / 2, (physical.height() - side) / 2, art);
    if(ink.alpha() < 255) {
        painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        painter.fillRect(out.rect(), QColor(0, 0, 0, ink.alpha()));
    }
    painter.end();
    out.setDevicePixelRatio(dpr);
    if(cache.size() > 256) cache.clear();
    cache.insert(key, out);
    return out;
}

QIcon icon(QToolButton* owner, Kind kind) {
    return QIcon(new AddressGlyphEngine(owner, kind));
}

void apply(QToolButton* segment, const Fm::FilePath& current) {
    if(!segment || !current.isValid()) return;
    const Kind kind = kindFor(current);
    const QString rootName = virtualRootName(current);   // Home, This PC, Recycle Bin, Network: the place the bar starts at, if it is one of them
    {   // the leading crumb of those places: icon + its own chevron + name (docs/fidelity/address-bar-start.md; the Recycle Bin and Network in the same form: trash-live.md)
        // EVERY first crumb has the same start (Windows: FirstCrumbStackPanel is the same in every folder, only the glyph changes): the places, the
        // root of the file system ("/", icon only: `leadFolders`) and a remote host (sftp://, smb://...: its name beside the icon). docs/fidelity/address-first-crumb.md.
        const bool leadFolders = rootName.isEmpty() && current.isNative();
        const bool lead = true;
        // Windows (VM, address-bar-by-folder.md): no chevron after the name of Home, Recycle Bin, Gallery and Network; This PC keeps it (it lists the
        // drives). Only while the name is the LAST crumb: inside the Recycle Bin (trash:///pasta) the chevron is what separates it from the folder.
        const QString rootUri = virtualRootUri(current);
        const bool noChevron = rootUri == QLatin1String("home:///") || rootUri == QLatin1String("trash:///") || rootUri == QLatin1String("network:///");
        if(segment->property("explorerLead").toBool() != lead || segment->property("explorerNoChevron").toBool() != noChevron || segment->property("explorerLeadFolders").toBool() != leadFolders) {
            segment->setProperty("explorerLead", lead);
            segment->setProperty("explorerNoChevron", noChevron);
            segment->setProperty("explorerLeadFolders", leadFolders);
            // the icon-only root is exactly the width of the start group (13 + icon + chevron plate = 64): the crumb after it starts where Windows' label does
            if(leadFolders) segment->setFixedWidth(BreadcrumbBehavior::kLeadWidth);
            else { segment->setMinimumWidth(0); segment->setMaximumWidth(QWIDGETSIZE_MAX); }
            segment->style()->unpolish(segment);
            segment->style()->polish(segment);
            segment->updateGeometry();
        }
    }
    {
        // The lead crumb's icon box is 59 px wide with 11 px of padding (QToolButton puts the glyph 2 px in: at +13; the room of the chevron that follows it); Fm::PathButton puts 24 back on a style change.
        const QSize want = segment->property("explorerLeadFolders").toBool() ? QSize(BreadcrumbBehavior::kLeadWidth - BreadcrumbBehavior::kLeadPadLeft, 16)
                         : segment->property("explorerLead").toBool() ? QSize(59, 16) : QSize();
        if(want.isValid() && segment->iconSize() != want) segment->setIconSize(want);
    }
    segment->setProperty("explorerHomePage", current.hasUriScheme("home"));   // the Home page: the coloured house in the Fluent set (the other roots keep the monitor)
    const QIcon own = ExplorerLibraries::hasCustomIcons() && current.isNative() ? ExplorerLibraries::iconForPath(QString::fromUtf8(current.localPath().get())) : QIcon();
    const qint64 ownKey = own.isNull() ? 0 : own.cacheKey();
    const QVariant applied = segment->property("explorerAddressKind");
    if(!applied.isValid() || applied.toInt() != int(kind) || segment->property("explorerAddressLibrary").toLongLong() != ownKey) {
        segment->setProperty("explorerAddressKind", int(kind));
        segment->setProperty("explorerAddressLibrary", ownKey);
        segment->setIcon(own.isNull() ? icon(segment, kind) : QIcon(new AddressGlyphEngine(segment, kind, own)));
        // Fm::PathButton re-applies PM_ToolBarIconSize (24) on a style change; the glyph is painted as a fixed 16 px cell anyway
        // (AddressGlyphEngine::paint), so this is NOT repeated on every refresh: a geometry change would close the overflow popup.
        segment->setIconSize(segment->property("explorerLeadFolders").toBool() ? QSize(BreadcrumbBehavior::kLeadWidth - BreadcrumbBehavior::kLeadPadLeft, 16)
                             : segment->property("explorerLead").toBool() ? QSize(59, 16) : QSize(16, 16));
    }
    if(current.isNative()) {
        if(!segment->property("explorerComputer").toBool()) {
            // Only the real local '/' is represented by the glyph. Don't invent a new location or substitute this icon on SMB.
            segment->setProperty("explorerComputer", true);
            segment->setToolTip(segment->text());
            segment->setAccessibleName(QObject::tr("Raiz do sistema de arquivos"));
            segment->setText(QString());
            segment->setToolButtonStyle(Qt::ToolButtonIconOnly);
        }
    }
    else {
        if(segment->toolButtonStyle() != Qt::ToolButtonTextBesideIcon) segment->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        // The PathBar names a root by its URI (computer:///, trash:///): the crumb reads like the Windows one (monitor > This PC, monitor > Recycle Bin).
        if(!rootName.isEmpty() && segment->text() != rootName) segment->setText(rootName);
    }
}

}  // namespace ExplorerAddressIcon
}  // namespace PCManFM
