// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 / content front. Measurements: .state/fidelity/reference/phase5/light-20261114T193431Z
//  - rows are 28 px; the selection "pill" is 24 px tall (2 px inset), spans all columns, 1 px short of
//    the last divider on the right (A03/A07: x 175..772, y 279..302 on a 277..305 row)
//  - header: 25 px tall dividers #e5e5e5, text #6d6d6d, hover fill #d9ebf9, sort chevron 8x5 at the top edge
//  - type/date/size text #6d6d6d when unselected, black when selected; names black
#include "explorercontent.h"
#include "explorerlibraries.h"
#include "explorersearchmodel.h"
#include "explorerzoom.h"
#include "explorersafetext.h"
#include "explorerdatetime.h"
#include "explorertrashorigins.h"
#include "application.h"
#include "exploreranimation.h"
#include "explorericons.h"
#include "tabpage.h"
#include "mainwindow.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/fileinfo.h>
#include <QAbstractItemView>
#include <QCoreApplication>
#include <QCursor>
#include <QHoverEvent>
#include <QDateTime>
#include <QFileInfo>
#include <QCache>
#include <QHash>
#include <QHeaderView>
#include <QIcon>
#include "explorerfileicon.h"
#include "explorerappicons.h"
#include <QIconEngine>
#include <QLayout>
#include <QDir>
#include <QImageReader>
#include <QFile>
#include <QMutex>
#include <QWaitCondition>
#include <atomic>
#include <cstring>
#include <memory>
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#include <QItemSelectionModel>
#include <QListView>
#include <QMetaMethod>
#include <QSet>
#include <libfm-qt6/folderitemdelegate.h>
#include <QRegion>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScrollBar>
#include <QStyleOption>
#include <QTreeView>
#include <cmath>
#include <QHelpEvent>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <algorithm>
#include <QToolTip>
#include <QApplication>
#include <QLabel>
#include <QTextLayout>
#include <QTextOption>
#include "explorercontextmenu.h"
#include "explorerfoldersize.h"
#include <QTimer>
#include <QMouseEvent>
#include <libfm-qt6/proxyfoldermodel.h>

namespace PCManFM {
namespace {
QString ctr(const char* source) { return QCoreApplication::translate("ExplorerContent", source); }

constexpr int kRowHeight = 28;      // measured
constexpr int kPillInsetY = 2;      // measured (24 px pill in a 28 px row)
constexpr int kPillShortRight = 4;  // measured: pill ends 4 px before the last column edge
constexpr qreal kHoverRadius = 2.0;  // w7h: the hover plate's corner pixel is ~35 % covered in every mode == radius 2 (fit error < 1e-3)
constexpr qreal kPillRadius = 1.0;  // R2: A03/A05/A07 corner = ONE blended pixel (radius ~1); the previous 4 px was a guess
constexpr int kListIndent = 15;     // A03: list area starts at x=160, header/rows at x=175
constexpr int kIconBoxLeft = 4;     // B00: row starts 343, folder ink 347 (16 px box at +4), file ink 349 (12 px glyph in the box)
constexpr int kTextOriginLeft = 24; // B00: text ink starts at +25 (368-343); glyph bearing 1 px
constexpr int kTextPad = 8;         // measured: 14/11/2026 starts 8 px after the divider
constexpr int kHeaderHeight = 29;   // 25 px of header (136..160) + 4 px gap before the first row (165)
constexpr int kHeaderDrawHeight = 25;
constexpr int kFirstTitleInset = 24;
constexpr char kHeaderMargin[] = "explorerHeaderMargin";   // px of the first title that lie left of the header widget
constexpr int kHeaderLabelLift = 4;       // text rect shortened at the bottom: the centred label rises 2 px (bars-alignment.md)

// ---- clean set: header sort arrows ------------------------------------------------------------------------------------
// header-sort-asc (8x5 "^", stroke 0.71, butt) and header-sort-desc (7x4 "v", stroke 0.58, round) are two different drawings on one
// 16x16 canvas (Windows: the descending chevron is NOT the mirror image). True when the clean set is in effect and draws `name`.
bool cleanArt(const QString& name) {
    return ExplorerIcons::hasRedrawnArt(name);
}
// Ink box of the art on its canvas in DEVICE pixels (alpha >= 48 of the icon rasterised at this DPR), cached per set and DPR: the arrow
// is placed by its ink, not by the canvas, so a redrawn SVG moves with it.
QRect inkBoxOnCanvas(const QString& name, const QIcon& icon, qreal dpr) {
    static QHash<QString, QRect> cache;
    const QString key = ExplorerIcons::iconSetName() + QLatin1Char('/') + name + QLatin1Char('@') + QString::number(dpr, 'f', 3);
    const auto hit = cache.constFind(key);
    if(hit != cache.cend()) return hit.value();
    const QImage img = icon.pixmap(QSize(16, 16), dpr, QIcon::Normal, QIcon::Off).toImage().convertToFormat(QImage::Format_ARGB32);
    int x0 = img.width(), x1 = -1, y0 = img.height(), y1 = -1;
    for(int y = 0; y < img.height(); ++y)
        for(int x = 0; x < img.width(); ++x)
            if(qAlpha(img.pixel(x, y)) >= 48) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); }
    const QRect box = x1 < 0 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
    cache.insert(key, box);
    return box;
}
// Paints header-sort-asc/-desc around `slot` (the section's arrow rect: centred horizontally, touching its top edge like the Windows
// A08 chevron, apex y=136 / feet y=140). Both arrows share ONE canvas offset taken from the ascending ink box (ink top on the slot's
// top row, ink centred on the slot), so their relative placement is the artist's. The offset is a whole number of DEVICE pixels (a
// logical-pixel offset clipped the top row of the arrow at 2x). False when there is nothing to paint.
bool paintCleanSortArrow(QPainter* painter, const QRect& slot, bool ascending) {
    const QString name = ascending ? QStringLiteral("header-sort-asc") : QStringLiteral("header-sort-desc");
    const QString anchor = QStringLiteral("header-sort-asc");
    if(!cleanArt(name) || !cleanArt(anchor)) return false;
    const QIcon icon = ExplorerIcons::icon(name), anchorIcon = ExplorerIcons::icon(anchor);
    if(icon.isNull() || anchorIcon.isNull()) return false;
    const qreal dpr = painter->device()->devicePixelRatioF();
    const QRect ink = inkBoxOnCanvas(anchor, anchorIcon, dpr);
    if(ink.isEmpty()) return false;
    const int dx = int(std::floor(((slot.center().x() + 0.5) * dpr) - (ink.x() + ink.width() / 2.0) + 0.5));   // device px
    const int dy = int(std::lround(slot.top() * dpr)) - ink.y();
    const QPixmap pm = icon.pixmap(QSize(16, 16), dpr, QIcon::Normal, QIcon::Off);
    painter->save();
    painter->translate(QPointF(dx / dpr, dy / dpr));
    painter->drawPixmap(QPointF(0, 0), pm);
    painter->restore();
    return true;
}
}

QString explorerSizeText(quint64 bytes, const QLocale& locale) {
    // Explorer's Details column always counts KB (rounded up) with the thousands separator.
    // Observed: 2..90 KB. Rounding up / separator / "always KB" follow the contract (UNMEASURED > 90 KB).
    const quint64 kb = (bytes + 1023) / 1024;
    return QLocale(locale).toString(kb) + QStringLiteral(" KB");
}

QString explorerDateText(qint64 secs) {
    return explorerDateTextCached(secs);   // w28 (A5): cached per instant, dropped when the language or the time zone changes
}

namespace {
// What QFileInfo(name).suffix() answers for a bare name (the text after the last '.' of the part after the last '/'), without building a
// QFileInfo: Details asks it for every visible row of the "Tipo" column on every paint of a 50 000-entry folder.
template <class Text> Text suffixOfName(Text name) {
    const auto slash = name.lastIndexOf(u'/');
    const auto dot = name.lastIndexOf(u'.');
    return dot < 0 || dot < slash ? Text() : name.mid(dot + 1);
}
// The label of a file whose suffix is `ext` (own table; the suffix keeps the case the file has)
QString typeTextOfSuffix(const QString& ext) {
    // Own table. Labels copied from what was observed in the reference (pt-BR): folder, zip, txt and the
    // generic "Arquivo <EXT>" form (pptx, csv, jpg, mp3, xlsx, docx, py, mp4).
    if(ext.isEmpty()) return ctr("File");
    if(ext.size() == 3) {   // zip / txt in any case, no lowered copy of the suffix
        if(ext.compare(QLatin1String("zip"), Qt::CaseInsensitive) == 0 && ext.toLower() == QLatin1String("zip")) return ctr("Compressed folder");
        if(ext.compare(QLatin1String("txt"), Qt::CaseInsensitive) == 0 && ext.toLower() == QLatin1String("txt")) return ctr("Text Document");
    }
    return ctr("%1 File").arg(ext.toUpper());
}
}

QString explorerTypeText(const QString& fileName, bool isDir) {
    if(isDir) return ctr("File folder");
    return typeTextOfSuffix(suffixOfName(QStringView(fileName)).toString());
}

QString explorerTypeTextOfName(const std::string& utf8Name, bool isDir) {
    if(isDir) return ctr("File folder");
    // '.' and '/' are ASCII: the byte positions cut the UTF-8 name exactly where the decoded text would be cut (no QString of the whole name)
    const std::string_view name(utf8Name);
    const auto slash = name.rfind('/');
    const auto dot = name.rfind('.');
    if(dot == std::string_view::npos || (slash != std::string_view::npos && dot < slash)) return ctr("File");
    return typeTextOfSuffix(QString::fromUtf8(name.data() + dot + 1, qsizetype(name.size() - dot - 1)));
}

QString explorerTypeTextOfSuffix(const std::string& utf8Suffix) {
    return typeTextOfSuffix(QString::fromUtf8(utf8Suffix.data(), qsizetype(utf8Suffix.size())));
}

QString explorerTypeTextWithApp(const QString& typeText, const QString& appName) {
    if(appName.isEmpty()) return typeText;
    return QObject::tr("%1 (%2)").arg(typeText, appName);   // the pattern the interface already translates (the paragraph of a name with its count)
}

QString explorerTypeTextOfInfo(const Fm::FileInfo& info) {
    const QString label = explorerTypeTextOfName(info.name(), info.isDir());
    return info.isDir() ? label : explorerTypeTextWithApp(label, ExplorerAppIcons::appNameFor(info));
}

ExplorerContentTokens explorerContentTokens(bool dark) {
    ExplorerContentTokens t;
    if(!dark) {
        t.background = QColor(0xff, 0xff, 0xff);
        t.text = QColor(0x00, 0x00, 0x00);
        t.secondaryText = QColor(0x6d, 0x6d, 0x6d);
        t.selectedActive = QColor(0xcc, 0xe8, 0xff);
        t.selectedHover = QColor(0xcc, 0xe8, 0xff);   // measured: hover+selected == selected
        t.selectedNonCurrent = QColor(0xcc, 0xe8, 0xff);   // w7h: light non-current rows have the same fill, only the border differs
        t.selectedInactive = QColor(0xd9, 0xd9, 0xd9);
        t.hover = QColor(0xe5, 0xf3, 0xff);   // w7h (VM 2026-11-25, every mode): #e5f3ff; the older #d9eeff was not reproducible
        t.focusRect = QColor(0x00, 0x00, 0x00);   // R2: A07 pixel read #000000 (was #1b1b1b)
        t.selectedBorder = QColor(0x00, 0x78, 0xd4);
        t.dropFill = QColor(0xcc, 0xe8, 0xff); t.dropBorder = QColor(0x00, 0x78, 0xd4);
        t.selectedBorderCurrent = QColor(0x00, 0x00, 0x00);
        t.selectedBorderInactive = QColor(0x94, 0x94, 0x94);
        t.editorBorder = QColor(0x00, 0x00, 0x00);   // L3, measured (M-C): the rename editor's border is black on light
        t.headerDivider = QColor(0xe5, 0xe5, 0xe5);
        t.headerText = QColor(0x4c, 0x60, 0x7a); t.headerHover = QColor(0xd9, 0xeb, 0xf9); t.headerPressed = QColor(0xbc, 0xdc, 0xf4);   // p21: tests/content/header-hover.json
        t.headerArrow = QColor(0x7f, 0x7f, 0x7f);
        t.scrollTrack = QColor(0xf0, 0xf0, 0xf0);
        t.scrollThumb = QColor(0x85, 0x85, 0x85);
        t.scrollThumbHover = QColor(0x85, 0x85, 0x85);  // hover colour not measured
    }
    else {
        // 2026-11-18, vm-dark-{details,selected}.png: base, active selection, current border, header divider.
        // w7h (VM 2026-11-25, .state/p8/w7h-ref): hover #4d4d4d, selected current #505050 + #c3c3c3, selected non-current #626262 + #60cdff,
        // inactive window #333333 + #2a2a2a, hovered selection == current look. Ink and standalone keyboard focus remain unmeasured.
        t.background = QColor(0x19, 0x19, 0x19);
        t.text = QColor(0xff, 0xff, 0xff);
        t.secondaryText = QColor(0xa0, 0xa0, 0xa0);
        t.selectedActive = QColor(0x50, 0x50, 0x50);
        t.selectedHover = t.selectedActive;  // measured (w7h): hover over a selected item == the current look
        t.selectedNonCurrent = QColor(0x62, 0x62, 0x62);
        t.selectedInactive = QColor(0x33, 0x33, 0x33);
        t.hover = QColor(0x4d, 0x4d, 0x4d);
        t.focusRect = QColor(0xff, 0xff, 0xff);
        t.selectedBorder = QColor(0x60, 0xcd, 0xff);
        t.dropFill = QColor(0x62, 0x62, 0x62); t.dropBorder = QColor(0x60, 0xcd, 0xff);
        t.selectedBorderCurrent = QColor(0xc3, 0xc3, 0xc3);
        t.selectedBorderInactive = QColor(0x2a, 0x2a, 0x2a);
        t.editorBorder = QColor(0xff, 0xff, 0xff);   // L3, measured (M-C): white on dark
        t.headerDivider = QColor(0x63, 0x63, 0x63);
        t.headerText = QColor(0xde, 0xde, 0xde); t.headerHover = QColor(0x43, 0x43, 0x43); t.headerPressed = QColor(0x83, 0x83, 0x83);
        t.headerArrow = QColor(0xa0, 0xa0, 0xa0);
        t.scrollTrack = QColor(0x17, 0x17, 0x17); // measured in the overflowing nav pane; reused for content
        t.scrollThumb = QColor(0x9a, 0x9a, 0x9a);
        t.scrollThumbHover = QColor(0xb4, 0xb4, 0xb4);
    }
    return t;
}

void explorerApplyContentTheme(QAbstractItemView* view, bool dark) {
    if(!view) return;
    const ExplorerContentTokens t = explorerContentTokens(dark);
    // QStyleSheetStyle restores the palette it saved when the PREVIOUS sheet was applied: setPalette followed by setStyleSheet put the old ink back
    // under a new background after a live theme change (wave 22). Drop the sheet first (that restores it), set the palette, then the sheet again
    // (which saves THIS palette and overlays its rules).
    view->setStyleSheet(QString());
    QPalette p = view->palette();
    for(const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        p.setColor(group, QPalette::Base, t.background);
        p.setColor(group, QPalette::AlternateBase, t.background);
        p.setColor(group, QPalette::Text, t.text);
        p.setColor(group, QPalette::HighlightedText, t.text);
        p.setColor(group, QPalette::Highlight, group == QPalette::Active ? t.selectedActive : t.selectedInactive);
    }
    view->setPalette(p);
    view->setProperty("explorerContent", true);
    view->setAlternatingRowColors(false);
    view->setStyleSheet(explorerContentStyleSheet(dark));
    // A03: 15 px indent left of the list (header + rows). QSS padding / contents margins are ignored by the item views, so the
    // owning FolderView layout carries the margin and paints the same white/dark base behind it.
    if(QWidget* owner = view->parentWidget()) {
        if(owner->layout()) owner->layout()->setContentsMargins(kListIndent, 0, 0, 0);
        QPalette op = owner->palette();
        op.setColor(QPalette::Window, t.background);
        owner->setPalette(op);
        owner->setAutoFillBackground(true);
    }
    explorerInstallScrollBarHover();
}

// ---- model ------------------------------------------------------------------------------------------------

namespace {
// A picture painted at its own (device independent) size, centred in whatever box the view hands out: no stretching at any device pixel ratio.
class CentredPixmapIconEngine final : public QIconEngine {
public:
    explicit CentredPixmapIconEngine(const QPixmap& pixmap) : pixmap_(pixmap), icon_(pixmap) {}
    QIconEngine* clone() const override { return new CentredPixmapIconEngine(pixmap_); }
    QString key() const override { return QStringLiteral("explorer-centred-pixmap"); }
    bool isNull() override { return pixmap_.isNull(); }
    QSize actualSize(const QSize&, QIcon::Mode, QIcon::State) override { return pixmap_.deviceIndependentSize().toSize(); }
    QPixmap pixmap(const QSize&, QIcon::Mode mode, QIcon::State state) override { return icon_.pixmap(pixmap_.deviceIndependentSize().toSize(), pixmap_.devicePixelRatio(), mode, state); }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const QPixmap px = pixmap(QSize(), mode, state);
        const QSizeF size = px.deviceIndependentSize();
        painter->drawPixmap(QPointF(rect.x() + (rect.width() - size.width()) / 2.0, rect.y() + (rect.height() - size.height()) / 2.0), px);
    }
private:
    QPixmap pixmap_;
    QIcon icon_;
};
}

ExplorerFolderProxy::ExplorerFolderProxy(QObject* parent) : Fm::ProxyFolderModel(parent) {
    connect(this, &Fm::ProxyFolderModel::sortFilterChanged, this, [this] { ranks_.clear(); });   // the base class changed the order or the rows
    // The icon of a file follows the default application of its type (explorerappicons.h): when a batch of answers lands, or the user's choice changes,
    // the icon column of every proxy repaints (a signal; the views only touch the rows they show).
    connect(ExplorerAppIcons::notifier(), &ExplorerAppIcons::Notifier::changed, this, [this] {
        const int rows = rowCount();
        if(rows > 0) Q_EMIT dataChanged(index(0, 0), index(rows - 1, 0), {Qt::DecorationRole});
    });
    // ... and so does the Type column when the application of a type got a name (or another one): the text, and the order by it, follow without F5
    connect(ExplorerAppIcons::notifier(), &ExplorerAppIcons::Notifier::namesChanged, this, [this] { onAppNamesChanged(); });
    // ... and the folders that are libraries with a picture of their own (explorerlibraries.h)
    connect(ExplorerLibraries::instance(), &ExplorerLibraries::changed, this, [this] {
        const int rows = rowCount();
        if(rows > 0) Q_EMIT dataChanged(index(0, 0), index(rows - 1, 0), {Qt::DecorationRole});
    });
}

void ExplorerFolderProxy::onAppNamesChanged() {
    typeTexts_.clear();
    ranks_.clear();   // the texts of a column moved
    const int column = Fm::FolderModel::ColumnFileType;
    refilterColumn(column);
    const int rows = rowCount();
    if(rows <= 0) return;
    Q_EMIT dataChanged(index(0, column), index(rows - 1, column), {Qt::DisplayRole});
    if(sortColumn() == column) invalidate();   // the order is by the text shown: it moved with the names
}

namespace {
// The "Folder" column of search results, written the way Explorer writes it: "<folder name> (<path of its parent>)", so the useful part
// survives the elision of a narrow column ("Trabalho (/home/ana/Documentos)"); "/" alone for the root
QString searchFolderText(const Fm::FileInfo& info) {
    const auto local = info.dirPath().localPath();
    if(!local) return QString();
    const QString dir = QString::fromUtf8(local.get());
    const qsizetype slash = dir.lastIndexOf(QLatin1Char('/'));
    if(slash < 0 || dir.size() == 1) return dir;
    const QString parent = slash == 0 ? QStringLiteral("/") : dir.left(slash);
    return dir.mid(slash + 1) + QStringLiteral(" (") + parent + QLatin1Char(')');
}
}

QVariant ExplorerFolderProxy::data(const QModelIndex& index, int role) const {
    const int col = index.column();
    if(index.isValid() && role == Qt::ToolTipRole) {
        // Explorer's infotip (w7): Type / Size / Date modified, on any cell of the row
        if(auto info = fileInfoFromIndex(index)) {
            const auto local = info->path().localPath();
            return explorerInfoTipText(QString::fromStdString(info->name()), info->isDir(), quint64(info->size()), qint64(info->mtime()),
                                       qint64(info->crtime()), local ? QString::fromUtf8(local.get()) : QString(), info->isDir() ? QString() : ExplorerAppIcons::appNameFor(*info));
        }
    }
    if(index.isValid() && (role == Qt::DisplayRole || role == Qt::TextAlignmentRole)) {
        if(role == Qt::TextAlignmentRole) {
            if(col == Fm::FolderModel::ColumnFileSize) return int(Qt::AlignRight | Qt::AlignVCenter);
        }
        else if(search_ && col == Fm::FolderModel::ColumnFileOwner) {
            if(auto info = fileInfoFromIndex(index)) return searchFolderText(*info);
        }
        else if(trashRoot_ && (col == Fm::FolderModel::ColumnFileOwner || col == Fm::FolderModel::ColumnFileDTime)) {
            if(auto info = fileInfoFromIndex(index)) {
                if(col == Fm::FolderModel::ColumnFileDTime) return info->dtime() ? QVariant(explorerDateText(qint64(info->dtime()))) : QVariant(QString());
                if(origins_) {
                    if(!origins_->isKnown(info->name())) origins_->noteMiss(info->name());
                    return origins_->textOf(info->name());
                }
                return QString();
            }
        }
        else if(col == Fm::FolderModel::ColumnFileType || col == Fm::FolderModel::ColumnFileSize
                || col == Fm::FolderModel::ColumnFileMTime) {
            if(auto info = fileInfoFromIndex(index)) {
                switch(col) {
                case Fm::FolderModel::ColumnFileType:
                    return explorerTypeTextOfInfo(*info);
                case Fm::FolderModel::ColumnFileSize:
                    return info->isDir() ? QString() : explorerSizeText(info->size());
                default:
                    return explorerDateText(qint64(info->mtime()));
                }
            }
        }
    }
    const bool decoration = role == Qt::DecorationRole && col == 0;
    // p20: while the size changes libfm is not asked for a picture (the question itself starts loading it)
    QVariant base = decoration && (holding_ || !asking_) ? QSortFilterProxyModel::data(index, role) : Fm::ProxyFolderModel::data(index, role);
    if(decoration && !kept_.empty()) {
        if(base.metaType() == QMetaType::fromType<QImage>()) kept_.erase(fileInfoFromIndex(index).get());   // its own picture arrived
        else if(const QImage picture = keptThumbnail(index); !picture.isNull()) base = picture;
    }
    // The icon of a file or folder comes from the same layers and the same frame as every other icon of the app (explorerfileicon.h); a
    // thumbnail (a QImage) is not an icon and stays as libfm made it.
    if(role == Qt::DecorationRole && col == 0 && base.metaType() == QMetaType::fromType<QIcon>()) {
        if(auto info = fileInfoFromIndex(index)) {
            // the own picture of a library folder; nobody who never chose one pays more than this test
            if(ExplorerLibraries::hasCustomIcons() && info->isDir()) {
                if(const auto local = info->path().localPath()) {
                    const QIcon own = ExplorerLibraries::iconForPath(QString::fromUtf8(local.get()));
                    if(!own.isNull()) return own;
                }
            }
            const QIcon app = ExplorerAppIcons::forFile(*info);   // the default application of the type, once per type (explorerappicons.h)
            if(!app.isNull()) return app;
            const QIcon icon = ExplorerFileIcon::fromInfo(info->icon());
            if(!icon.isNull()) return icon;
        }
    }
    if(role == Qt::DecorationRole && col == 0 && base.metaType() == QMetaType::fromType<QImage>()) {
        // the frame of a video keeps its place; the icon of the application that opens the type is its stamp (explorerappicons.h)
        if(auto info = fileInfoFromIndex(index)) {
            const QIcon stamped = ExplorerAppIcons::stampThumbnail(*info, qvariant_cast<QImage>(base));
            if(!stamped.isNull()) return QVariant::fromValue(stamped);
        }
    }
    if(centreThumbnails_ && role == Qt::DecorationRole && col == 0 && base.metaType() == QMetaType::fromType<QImage>()) {
        return QVariant::fromValue(QIcon(new CentredPixmapIconEngine(QPixmap::fromImage(qvariant_cast<QImage>(base)))));
    }
    return base;
}

#ifdef EXPLORER_TEST_HOOKS
static int g_typeTextBuilds = 0;
int explorerTypeTextBuildsForTests() { return g_typeTextBuilds; }
#endif

const QString& ExplorerFolderProxy::typeTextOfInfo(const Fm::FileInfo& info) const {
    if(info.isDir()) {
        if(folderTypeText_.isEmpty()) folderTypeText_ = explorerTypeTextOfName(std::string(), true);
        return folderTypeText_;
    }
    const std::string& name = info.name();
    const auto slash = name.rfind('/');
    const auto dot = name.rfind('.');
    TypeKey key{info.mimeType().get(), (dot == std::string::npos || (slash != std::string::npos && dot < slash)) ? std::string() : name.substr(dot + 1)};
    auto it = typeTexts_.find(key);
    if(it == typeTexts_.end()) {
        QString text = explorerTypeTextWithApp(explorerTypeTextOfSuffix(key.suffix), ExplorerAppIcons::appNameFor(info));   // the type is asked once per (type, suffix)
#ifdef EXPLORER_TEST_HOOKS
        ++g_typeTextBuilds;
#endif
        it = typeTexts_.emplace(std::move(key), std::move(text)).first;
    }
    return it->second;
}

void ExplorerFolderProxy::sort(int column, Qt::SortOrder order) {
    typeTexts_.clear();   // the labels follow the language: a translator installed since the last sort must be seen
    folderTypeText_.clear();
    ranks_.clear();
    Fm::ProxyFolderModel::sort(column, order);
}

bool ExplorerFolderProxy::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const {
    if(search_) {
        const auto info = search_->fileInfoFromIndex(search_->index(sourceRow, 0));
        if(info && search_->isGone(info.get())) return false;
    }
    if(!Fm::ProxyFolderModel::filterAcceptsRow(sourceRow, sourceParent)) return false;
    return columnFilters_.isEmpty() || passesColumnFilters(sourceRow, -1);   // no filter: one test per row
}

// ---- the filter of the column titles --------------------------------------------------------------------------------------------------------
bool ExplorerFolderProxy::isFilterColumn(int column) const {
    if(column < 0 || column >= columnCount()) return false;
    return !(search_ && column == kRelevanceColumn);
}

#ifdef EXPLORER_TEST_HOOKS
static int g_columnGroupCalls = 0;
int explorerColumnGroupCallsForTests() { return g_columnGroupCalls; }
#endif

// The group of one item in one column.
ExplorerFilterGroup ExplorerFolderProxy::groupOf(int column, int sourceRow, bool label) const {
#ifdef EXPLORER_TEST_HOOKS
    ++g_columnGroupCalls;
#endif
    auto* source = static_cast<Fm::FolderModel*>(sourceModel());
    const QModelIndex index = source->index(sourceRow, column);
    const auto info = source->fileInfoFromIndex(index);
    if(!info) return ExplorerFilterGroup();
    switch(column) {
    case Fm::FolderModel::ColumnFileName: return ExplorerFilterRules::nameGroup(info->displayName(), label);
    case Fm::FolderModel::ColumnFileSize: return info->isDir() ? ExplorerFilterRules::unspecifiedGroup(label) : ExplorerFilterRules::sizeGroup(quint64(info->size()), label);
    case Fm::FolderModel::ColumnFileType: return ExplorerFilterRules::textGroup(typeTextOfInfo(*info), label);
    case Fm::FolderModel::ColumnFileMTime: return ExplorerFilterRules::dateGroup(qint64(info->mtime()), calendar_, label);
    case Fm::FolderModel::ColumnFileCrTime: return ExplorerFilterRules::dateGroup(qint64(info->crtime()), calendar_, label);
    case Fm::FolderModel::ColumnFileDTime: return ExplorerFilterRules::dateGroup(qint64(info->dtime()), calendar_, label);
    default: break;
    }
    if(column == Fm::FolderModel::ColumnFileOwner) {
        if(search_) return ExplorerFilterRules::textGroup(searchFolderText(*info), label);
        if(trashRoot_ && origins_) return ExplorerFilterRules::textGroup(origins_->textOf(info->name()), label);
    }
    return ExplorerFilterRules::textGroup(index.data(Qt::DisplayRole).toString(), label);
}

bool ExplorerFolderProxy::passesColumnFilters(int sourceRow, int exceptColumn) const {
    for(auto it = columnFilters_.cbegin(), end = columnFilters_.cend(); it != end; ++it) {
        if(it.key() == exceptColumn) continue;
        if(!it.value().contains(groupOf(it.key(), sourceRow, false).key)) return false;
    }
    return true;
}

QVector<ExplorerFilterGroup> ExplorerFolderProxy::columnFilterGroups(int column) const {
    auto* source = qobject_cast<Fm::FolderModel*>(sourceModel());
    if(!source || !isFilterColumn(column)) return {};
    if(columnFilters_.isEmpty()) calendar_ = ExplorerFilterRules::Calendar::at(QDateTime::currentDateTime(), QLocale().firstDayOfWeek());
    QHash<QString, ExplorerFilterGroup> found;
    for(int row = 0, rows = source->rowCount(); row < rows; ++row) {
        if(search_) {
            const auto info = search_->fileInfoFromIndex(search_->index(row, 0));
            if(info && search_->isGone(info.get())) continue;
        }
        if(!Fm::ProxyFolderModel::filterAcceptsRow(row, QModelIndex()) || !passesColumnFilters(row, column)) continue;
        const ExplorerFilterGroup group = groupOf(column, row, true);
        if(!group.label.isEmpty() && !found.contains(group.key)) found.insert(group.key, group);
    }
    QVector<ExplorerFilterGroup> groups(found.cbegin(), found.cend());
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(groups.begin(), groups.end(), [&collator](const ExplorerFilterGroup& a, const ExplorerFilterGroup& b) {
        return a.order != b.order ? a.order < b.order : collator.compare(a.label, b.label) < 0;
    });
    return groups;
}

void ExplorerFolderProxy::setColumnFilter(int column, const QSet<QString>& keys) {
    if(!isFilterColumn(column) || columnFilters_.value(column) == keys) return;
    if(columnFilters_.isEmpty()) calendar_ = ExplorerFilterRules::Calendar::at(QDateTime::currentDateTime(), QLocale().firstDayOfWeek());
    takeRanks();
    Q_EMIT columnFilterAboutToChange();
    if(keys.isEmpty()) columnFilters_.remove(column);
    else columnFilters_.insert(column, keys);
    refilter();
    Q_EMIT columnFilterChanged();
}

void ExplorerFolderProxy::restoreColumnFilters(const QHash<int, QSet<QString>>& filters) {
    if(columnFilters_ == filters) return;
    calendar_ = ExplorerFilterRules::Calendar::at(QDateTime::currentDateTime(), QLocale().firstDayOfWeek());
    takeRanks();
    Q_EMIT columnFilterAboutToChange();
    columnFilters_ = filters;
    refilter();
    Q_EMIT columnFilterChanged();
}

void ExplorerFolderProxy::clearColumnFilters() {
    if(columnFilters_.isEmpty()) return;
    takeRanks();
    Q_EMIT columnFilterAboutToChange();
    columnFilters_.clear();
    refilter();
    Q_EMIT columnFilterChanged();
}

void ExplorerFolderProxy::takeRanks() {
    auto* source = sourceModel();
    if(!ranks_.empty() || !source || sortColumn() < 0) return;
    const int shown = rowCount();
    const bool ascending = sortOrder() == Qt::AscendingOrder;
    ranks_.assign(size_t(source->rowCount()), -1);
    for(int row = 0; row < shown; ++row) ranks_[size_t(mapToSource(index(row, 0)).row())] = ascending ? row : shown - 1 - row;
}

// One new layout for any change: a row-by-row removal would cost a pass of the view for every run of hidden rows.
void ExplorerFolderProxy::refilter() {
    byRank_ = !ranks_.empty();
    invalidate();
    byRank_ = false;
}

void ExplorerFolderProxy::refilterColumn(int column) {
    if(!columnFilters_.contains(column)) return;
    Q_EMIT columnFilterAboutToChange();
    invalidate();
    Q_EMIT columnFilterChanged();
}

bool ExplorerFolderProxy::lessThan(const QModelIndex& left, const QModelIndex& right) const {
    if(byRank_) {   // a column filter is being applied: rows whose places are known keep them
        const int l = ranks_[size_t(left.row())], r = ranks_[size_t(right.row())];
        if(l >= 0 && r >= 0) return l < r;
    }
    if(search_) {
        if(sortColumn() == kRelevanceColumn) {   // relevance: one integer per row (tier, depth, newest); equal keys keep the arrival order
            const quint64 l = search_->keyOfRow(left.row()), r = search_->keyOfRow(right.row());
            return l != r ? l < r : left.row() < right.row();
        }
        if(sortColumn() == Fm::FolderModel::ColumnFileOwner) {   // "Pasta": the text of the folder, then the name
            const auto li = search_->fileInfoFromIndex(left), ri = search_->fileInfoFromIndex(right);
            if(li && ri) {
                if(!collatorReady_) { collator_.setNumericMode(true); collatorReady_ = true; }
                const int c = collator_.compare(searchFolderText(*li), searchFolderText(*ri));
                if(c != 0) return c < 0;
                return collator_.compare(li->displayName(), ri->displayName()) < 0;
            }
        }
    }
    auto* source = static_cast<Fm::FolderModel*>(sourceModel());
    const bool byType = sortColumn() == Fm::FolderModel::ColumnFileType;
    const bool byOrigin = trashRoot_ && origins_ && sortColumn() == Fm::FolderModel::ColumnFileOwner;   // "Local Original": the text of the folder
    if(!(byType || byOrigin) || !source) return Fm::ProxyFolderModel::lessThan(left, right);
    const auto leftInfo = source->fileInfoFromIndex(left);
    const auto rightInfo = source->fileInfoFromIndex(right);
    if(!leftInfo || !rightInfo) return Fm::ProxyFolderModel::lessThan(left, right);
    auto* self = const_cast<ExplorerFolderProxy*>(this);   // the base getters are not const
    const bool ascending = sortOrder() == Qt::AscendingOrder;
    // the same two rules, in the same order, as Fm::ProxyFolderModel::lessThan (they stay in force when the order is reversed)
    if(self->folderFirst() && leftInfo->isDir() != rightInfo->isDir()) return ascending ? leftInfo->isDir() : rightInfo->isDir();
    if(self->hiddenLast() && leftInfo->isHidden() != rightInfo->isHidden()) return ascending ? rightInfo->isHidden() : leftInfo->isHidden();
    if(byOrigin) {
        const int l = origins_->rankOf(leftInfo->name()), r = origins_->rankOf(rightInfo->name());
        if(l < 0) origins_->noteMiss(leftInfo->name());
        if(r < 0) origins_->noteMiss(rightInfo->name());
        if(l != r) return l < r;   // the distinct folders were ranked once; unknown items (-1) go first until the answer arrives
    }
    if(!collatorReady_ || collatorCase_ != sortCaseSensitivity()) {   // what the base class sorts names with
        collatorCase_ = sortCaseSensitivity();
        collator_.setCaseSensitivity(collatorCase_);
        collator_.setNumericMode(true);
        collatorReady_ = true;
    }
    if(byType) {
        const QString& leftText = typeTextOfInfo(*leftInfo);
        const QString& rightText = typeTextOfInfo(*rightInfo);
        if(&leftText != &rightText) {   // the same cache entry is the same text (most pairs of a big folder): no collation of two equal strings
            const int comp = collator_.compare(leftText, rightText);
            if(comp != 0) return comp < 0;
        }
    }
    return collator_.compare(leftInfo->displayName(), rightInfo->displayName()) < 0;   // same type text: by name, like every other column
}

Qt::ItemFlags ExplorerFolderProxy::flags(const QModelIndex& index) const {
    if(!index.isValid() || !folderModelSource_) return Fm::ProxyFolderModel::flags(index);
    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemNeverHasChildren;   // = Fm::FolderModel::flags() + "no children"
    if(index.column() == Fm::FolderModel::ColumnFileName) f |= Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled | Qt::ItemIsEditable;
    return f;
}

void ExplorerFolderProxy::setSourceModel(QAbstractItemModel* model) {
    if(model != sourceModel()) {   // another folder: what was checked for the last one is not about this one
        columnFilters_.clear();
    }
    folderModelSource_ = qobject_cast<Fm::FolderModel*>(model) != nullptr;
    kept_.clear();   // the pictures of another folder
    holding_ = false;
    search_ = qobject_cast<ExplorerSearchModel*>(model);   // before the base class sorts/filters the new rows
    if(model != sourceModel()) {
        ranks_.clear();
        for(const auto& connection : std::as_const(rankWatch_)) disconnect(connection);
        rankWatch_.clear();
        if(model) {   // the rows of the source move or change: their places are not known any more
            const auto drop = [this] { ranks_.clear(); };
            rankWatch_ << connect(model, &QAbstractItemModel::rowsInserted, this, drop) << connect(model, &QAbstractItemModel::rowsRemoved, this, drop)
                       << connect(model, &QAbstractItemModel::dataChanged, this, drop) << connect(model, &QAbstractItemModel::modelReset, this, drop)
                       << connect(model, &QAbstractItemModel::layoutChanged, this, drop) << connect(model, &QAbstractItemModel::rowsMoved, this, drop);
        }
    }
    Fm::ProxyFolderModel::setSourceModel(model);
    if(search_) { if(model && rowCount() > 0) Q_EMIT headerDataChanged(Qt::Horizontal, 0, columnCount() - 1); }
    bool trash = false;
    if(auto* folderModel = qobject_cast<Fm::FolderModel*>(model)) {
        trash = explorerIsTrashRoot(folderModel->path());   // the root only: a folder inside has no original paths
    }
    if(trash == trashRoot_ && (trash == (origins_ != nullptr))) {
        if(trash) origins_->start();   // the same Recycle Bin loaded again: one more answer for this load
        return;
    }
    trashRoot_ = trash;
    if(trash) {
        origins_ = new ExplorerTrashOrigins(this);
        connect(origins_, &ExplorerTrashOrigins::changed, this, [this] { onOriginsChanged(); });
        origins_->start();
    }
    else {
        delete origins_;
        origins_ = nullptr;
    }
    if(model && rowCount() > 0) Q_EMIT headerDataChanged(Qt::Horizontal, 0, columnCount() - 1);
}

void ExplorerFolderProxy::onOriginsChanged() {
    refilterColumn(Fm::FolderModel::ColumnFileOwner);
    const int rows = rowCount();
    if(rows <= 0) return;
    Q_EMIT dataChanged(index(0, Fm::FolderModel::ColumnFileOwner), index(rows - 1, Fm::FolderModel::ColumnFileOwner), {Qt::DisplayRole});
    if(sortColumn() == Fm::FolderModel::ColumnFileOwner) invalidate();   // the order depends on the answer
}

void ExplorerFolderProxy::holdThumbnails() {
    if(holding_) return;
    holding_ = true;
    auto* source = qobject_cast<Fm::FolderModel*>(sourceModel());
    const int size = thumbnailSize();
    if(!source || !showThumbnails() || size <= 0) return;
    // what an earlier turn kept is still better than nothing for an item whose picture did not arrive in between
    for(int row = 0, rows = source->rowCount(); row < rows; ++row) {
        const auto* item = source->itemFromIndex(source->index(row, 0));
        if(!item) continue;
        for(const auto& thumbnail : item->thumbnails) {
            if(thumbnail.size == size && thumbnail.status == Fm::FolderModelItem::ThumbnailLoaded && !thumbnail.image.isNull())
                kept_[item->info.get()] = KeptThumbnail{item->info, thumbnail.image, QImage(), size, 0};
        }
    }
}

void ExplorerFolderProxy::releaseThumbnails() { holding_ = false; }

bool ExplorerFolderProxy::pictureArriving() const {
    static const int arrived = QMetaMethod::fromSignal(&Fm::FolderModel::thumbnailLoaded).methodIndex();
    return sender() && sender() == sourceModel() && senderSignalIndex() == arrived;
}

void explorerHoldLayout(QAbstractItemView* view) {
    if(auto* list = qobject_cast<QListView*>(view)) {
        list->setLayoutMode(QListView::Batched);
        list->setBatchSize(1);
    }
}

bool explorerReleaseLayout(QAbstractItemView* view) {
    auto* list = qobject_cast<QListView*>(view);
    if(!list || list->layoutMode() != QListView::Batched) return false;
    if(list->isHidden() && list->parentWidget() && list->parentWidget()->isVisible()) list->show();
    list->setLayoutMode(QListView::SinglePass);
    return true;
}

namespace {
struct ListSlots : QAbstractItemView {   // (the slot is protected)
    static constexpr auto changed() { return &ListSlots::dataChanged; }
};
}

void explorerPaintPicturesOnly(QAbstractItemView* view) {
    auto* list = qobject_cast<QListView*>(view);
    auto* model = list ? list->model() : nullptr;
    // the connection that QAbstractItemView::setModel made; there is none left when this ran already
    if(!model || !QObject::disconnect(model, &QAbstractItemModel::dataChanged, list, ListSlots::changed())) return;
    const auto* proxy = qobject_cast<const ExplorerFolderProxy*>(model);
    QObject::connect(model, &QAbstractItemModel::dataChanged, list, [list, model, proxy](const QModelIndex& from, const QModelIndex& to, const QList<int>& roles) {
        if(list->model() != model) return;
        const bool picture = from == to && (roles == QList<int>{Qt::DecorationRole} || (proxy && proxy->pictureArriving()));
        if(picture && list->viewMode() == QListView::ListMode) list->update(from);
        else (list->*ListSlots::changed())(from, to, roles);
    });
}

// The kept picture of an item at the size of now.
QImage ExplorerFolderProxy::keptThumbnail(const QModelIndex& index) const {
    const auto info = fileInfoFromIndex(index);
    const auto it = kept_.find(info.get());
    const int box = const_cast<ExplorerFolderProxy*>(this)->thumbnailSize();   // (the base getter is not const)
    if(it == kept_.end() || box <= 0) return QImage();
    KeptThumbnail& k = it->second;
    if(k.scaledFor != box) {
        k.scaled = ExplorerZoom::pictureFor(k.image, k.size, box);
        k.scaled.setDevicePixelRatio(qApp->devicePixelRatio());
        k.scaledFor = box;
    }
    return k.scaled;
}

void ExplorerFolderProxy::setCentreThumbnails(bool on) {
    if(on == centreThumbnails_) return;
    centreThumbnails_ = on;
    if(rowCount() > 0) Q_EMIT dataChanged(index(0, 0), index(rowCount() - 1, 0), {Qt::DecorationRole});
}

QVariant ExplorerFolderProxy::headerData(int section, Qt::Orientation orientation, int role) const {
    if(orientation == Qt::Horizontal && role == Qt::DisplayRole) {
        if(search_ && section == Fm::FolderModel::ColumnFileOwner) return QCoreApplication::translate("ExplorerContent", "Pasta");   // search results: the folder of each item
        if(trashRoot_) {   // the Recycle Bin's own names, as Explorer writes them there
            switch(section) {
            case Fm::FolderModel::ColumnFileOwner: return QCoreApplication::translate("ExplorerContent", "Local Original");
            case Fm::FolderModel::ColumnFileDTime: return QCoreApplication::translate("ExplorerContent", "Data de Exclusão");
            case Fm::FolderModel::ColumnFileType: return QCoreApplication::translate("PCManFM::ExplorerProperties", "Tipo de item");
            default: break;
            }
        }
        switch(section) {
        case Fm::FolderModel::ColumnFileName: return ctr("Name");
        case Fm::FolderModel::ColumnFileMTime: return ctr("Date modified");
        case Fm::FolderModel::ColumnFileType: return ctr("Type");
        case Fm::FolderModel::ColumnFileSize: return ctr("Size");
        default: break;
        }
    }
    if(orientation == Qt::Horizontal && role == Qt::TextAlignmentRole) return int(Qt::AlignLeft | Qt::AlignVCenter);
    return Fm::ProxyFolderModel::headerData(section, orientation, role);
}

// ---- style ------------------------------------------------------------------------------------------------

ExplorerContentStyle::ExplorerContentStyle(const QString& baseStyleName) : QProxyStyle(baseStyleName) {}

namespace {
bool isOurView(const QWidget* w) { return qobject_cast<const QAbstractItemView*>(w) != nullptr; }

// first section that is actually visible (visual order)
int firstVisibleLogical(const QHeaderView* h) {
    for(int v = 0; v < h->count(); ++v) {
        const int l = h->logicalIndex(v);
        if(!h->isSectionHidden(l)) return l;
    }
    return 0;
}

// Wave 6, item 3. QCommonStyle paints the icon of a selected row with QIcon::Selected, which Qt "generates" by tinting the pixmap with the
// palette's highlight (a yellow folder came out olive/grey). Windows keeps the icon's own colours and only changes the background, so the
// item is painted with an icon whose Selected mode is the Normal pixmap (Disabled and Active are untouched).
class NoSelectionTintIconEngine final : public QIconEngine {
public:
    explicit NoSelectionTintIconEngine(const QIcon& inner) : inner_(inner) {}
    static QIcon::Mode plain(QIcon::Mode m) { return m == QIcon::Selected ? QIcon::Normal : m; }
    void paint(QPainter* p, const QRect& r, QIcon::Mode m, QIcon::State s) override { inner_.paint(p, r, Qt::AlignCenter, plain(m), s); }
    QPixmap pixmap(const QSize& size, QIcon::Mode m, QIcon::State s) override { return inner_.pixmap(size, plain(m), s); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode m, QIcon::State s, qreal scale) override {
        return inner_.pixmap(size, scale, plain(m), s);
    }
    QSize actualSize(const QSize& size, QIcon::Mode m, QIcon::State s) override { return inner_.actualSize(size, plain(m), s); }
    QIconEngine* clone() const override { return new NoSelectionTintIconEngine(inner_); }
private:
    QIcon inner_;
};

void paintRowPill(const QStyleOptionViewItem* vo, QPainter* painter, const QAbstractItemView* view) {
        const bool dark = ExplorerAnimation::darkMode();
    const ExplorerContentTokens t = explorerContentTokens(dark);
    QRect rect = vo->rect;
    bool sliceToCell = false;
    const auto* tree = qobject_cast<const QTreeView*>(view);
    if(tree) {
        // One pill spans the whole row, but EVERY cell paints its own slice of it (clipped to the cell rectangle).
        // QTreeView::drawRow skips the cells that lie outside the bounding rectangle of the dirty region, so a pill
        // painted by the first column alone vanished whenever only the columns to its right were repainted -- e.g.
        // by the rubber band moving over them (libfm draws the band after QTreeView::paintEvent, inside the dirty
        // region only): the row fill was cleared to the background and the band came out opaque over selected rows.
        // The slices do not overlap, so translucent fills are blended exactly once per pixel.
        const int first = firstVisibleLogical(tree->header());
        const int left = tree->header()->sectionViewportPosition(first);
        rect = QRect(left, vo->rect.top(), qMax(0, tree->header()->length() - kPillShortRight), vo->rect.height());
        sliceToCell = true;
    }
    else {
        rect = vo->rect;
    }
    const QRect pill = rect.adjusted(0, kPillInsetY, 0, -kPillInsetY);
    const bool selected = vo->state & QStyle::State_Selected;
    const int row = vo->index.row();
    // Hover follows the REAL cursor (View::eventFilter keeps explorerHoverRow); never Qt's State_MouseOver, which the item views keep
    // from a pointer position that is long gone (a window opened under the old cursor lit an item that nobody was hovering).
    const bool hover = view->property("explorerHoverRow").toInt() == row + 1;   // 1-based, 0/unset = none; Qt's State_MouseOver can be stale
    QColor fill, border;
    const bool dropTarget = view->property("explorerDropRow").toInt() == row + 1;   // 1-based, set by View while a drag is over this folder
    const bool active = vo->state & QStyle::State_Active;
    // "current" = the view's current ROW while the view has focus. State_HasFocus is only set on the cell of
    // currentIndex() (one column), so a click in Data/Type/Size would otherwise lose the black border of column 0.
    const bool current = view->hasFocus() && view->currentIndex().isValid() && view->currentIndex().row() == row
                         && view->currentIndex().parent() == vo->index.parent();
    qreal radius = kPillRadius;
    if(dropTarget) { fill = t.dropFill; border = t.dropBorder; }
    else if(selected) {
        // w7h, measured in every mode: the current item OR a hovered one has the emphasised look (fill of the active selection and
        // the strong border); a selected item that is neither keeps its own fill and the accent border; an inactive window greys
        // the selection out, EXCEPT under the pointer (hover wakes it up, even in an inactive window).
        if(hover || (active && current)) { fill = t.selectedActive; border = t.selectedBorderCurrent; }
        else if(!active) { fill = t.selectedInactive; border = t.selectedBorderInactive; }
        else { fill = t.selectedNonCurrent; border = t.selectedBorder; }
    }
    else if(hover) { fill = t.hover; radius = kHoverRadius; }
    painter->save();
    if(sliceToCell) painter->setClipRect(vo->rect, Qt::IntersectClip);
    painter->setRenderHint(QPainter::Antialiasing, true);
    if(fill.isValid()) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(pill), radius, radius);
    }
    if(border.isValid()) {   // 1 px border drawn inside the 24 px pill
        painter->setPen(QPen(border, 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(QRectF(pill).adjusted(0.5, 0.5, -0.5, -0.5), kPillRadius, kPillRadius);
    }
    // keyboard focus on an UNSELECTED row: 1 px rectangle without fill (A07), only after keyboard navigation
    else if(current && view->property("explorerKeyboardFocus").toBool()) {
        painter->setPen(QPen(t.focusRect, 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(QRectF(pill).adjusted(0.5, 0.5, -0.5, -0.5), kPillRadius, kPillRadius);
    }
    painter->restore();
}
}

int ExplorerContentStyle::styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                                    QStyleHintReturn* returnData) const {
    // This local proxy has an independent base style: it never reaches Application::ProxyStyle.
    if(hint == SH_ItemView_ActivateItemOnSingleClick) {
        if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) {
            return app->settings().singleClick();
        }
    }
    return QProxyStyle::styleHint(hint, option, widget, returnData);
}

void ExplorerContentStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                                         const QWidget* widget) const {
    const auto* view = qobject_cast<const QAbstractItemView*>(widget);
    if(view && option && (element == PE_PanelItemViewItem || element == PE_PanelItemViewRow || element == PE_FrameFocusRect)) {
        if(element == PE_FrameFocusRect) return;   // drawn together with the pill below
        const bool isTree = qobject_cast<const QTreeView*>(widget) != nullptr;
        // QTreeView paints PE_PanelItemViewRow per cell (hover tint over neighbours) and then ...Item;
        // we swallow the row primitive and let the first column's item primitive paint the whole pill.
        if(element == PE_PanelItemViewRow) return;
        // Details: the pill is painted from CE_ItemViewItem (a QSS ::item rule of an ancestor would otherwise win).
        // Icon/compact/thumbnail: libfm's FolderItemDelegate never calls CE_ItemViewItem; it asks this primitive for the
        // selection/hover background of the LABEL rectangle only (the icon is not highlighted: libfm exposes no item rect).
        // w7: the vertical layouts (icon modes) no longer paint a label-only pill here. Explorer lights the whole item, so the view paints
        // the plate under the delegate (explorerPaintCellPlates, driven by View::eventFilter). Horizontal modes (compact/list) reach
        // CE_ItemViewItem, whose pill is painted by drawControl.
        return;
    }
    if(element == PE_IndicatorHeaderArrow && qobject_cast<const QHeaderView*>(widget)) {
        const auto* ho = qstyleoption_cast<const QStyleOptionHeader*>(option);
        if(!ho) return;
        // QStyleSheetStyle also paints the sort arrow itself (right-aligned in the section) through this primitive;
        // only the chevron requested from our own CE_HeaderSection (centred, Windows A08) is drawn.
        if(!drawingOwnHeaderArrow_) return;
        // Qt: SortDown == ascending order. Clean set: the redrawn art in its own ink (see paintCleanSortArrow); Fluent keeps the
        // painter below with the headerArrow token.
        if(paintCleanSortArrow(painter, option->rect, ho->sortIndicator == QStyleOptionHeader::SortDown)) return;
        const QColor c = explorerContentTokens(ExplorerAnimation::darkMode()).headerArrow;
        // 8 px wide, 5 px tall chevron touching the top edge (A08: apex y=136, feet y=140)
        const qreal cx = option->rect.center().x() + 0.5;
        const bool up = ho->sortIndicator == QStyleOptionHeader::SortDown;  // Qt: SortDown == ascending order
        QPainterPath path;
        if(up) { path.moveTo(cx - 4, 4.5); path.lineTo(cx, 0.5); path.lineTo(cx + 4, 4.5); }
        else   { path.moveTo(cx - 4, 0.5); path.lineTo(cx, 4.5); path.lineTo(cx + 4, 0.5); }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(QPen(c, 1.0));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
        painter->restore();
        return;
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void explorerPaintRubberBand(QPainter* painter, const QRect& rect) {
    painter->save();
    // SourceOver inferred from held/released reference pixels: white
    // -> (170,204,238), black -> (0,34,68). Keep backing text/icons.
    painter->fillRect(rect, QColor(0, 102, 204, 85));
    painter->setPen(QColor(0, 120, 212));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(rect.adjusted(0, 0, -1, -1));
    painter->restore();
}

void explorerPaintHeaderPlate(QPainter* painter, const QRect& cell, bool pressed, bool dark) {
    const ExplorerContentTokens t = explorerContentTokens(dark);
    painter->save();
    painter->fillRect(QRect(cell.right(), cell.top(), 1, cell.height()), t.background);   // the divider of the cell is under the plate, not beside it
    const QColor fill = pressed ? t.headerPressed : t.headerHover;
    if(dark) painter->fillRect(cell, fill);   // measured: soft corners in the light theme only
    else {
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(cell), kHoverRadius, kHoverRadius);
    }
    painter->restore();
}

void ExplorerContentStyle::drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                                       const QWidget* widget) const {
    if(element == CE_RubberBand && option) {
        explorerPaintRubberBand(painter, option->rect);
        return;
    }
    const auto* header = qobject_cast<const QHeaderView*>(widget);
    if(header && option && (element == CE_Header || element == CE_HeaderSection || element == CE_HeaderLabel)) {
        const auto* ho = qstyleoption_cast<const QStyleOptionHeader*>(option);
        if(!ho) return;
        const ExplorerContentTokens t = explorerContentTokens(ExplorerAnimation::darkMode());
        if(element == CE_Header) {
            drawControl(CE_HeaderSection, option, painter, widget);
            drawControl(CE_HeaderLabel, option, painter, widget);
            return;
        }
        // Right to left, Qt hands over each title a pixel to the right of the place it repaints: repainting one title erased the divider of the one on its left
        // and left its own on the plate. Drawn in its place, it needs nothing else.
        const QRect box = header->isRightToLeft() ? option->rect.translated(-1, 0) : option->rect;
        if(element == CE_HeaderSection) {
            QRect r = box;
            r.setHeight(qMin(r.height(), kHeaderDrawHeight));
            painter->save();
            painter->fillRect(box, t.background);
            if(!header->isRightToLeft() || r.right() < header->viewport()->width() - 1)   // (there the first title ends at the edge of the list)
                painter->fillRect(QRect(r.right(), r.top(), 1, r.height()), t.headerDivider);
            const int margin = r.left() <= 0 ? header->property(kHeaderMargin).toInt() : 0;   // the first title begins at the edge of the list (HeaderTracker)
            if(option->state & (State_MouseOver | State_Sunken))
                explorerPaintHeaderPlate(painter, r.adjusted(-margin, 0, 0, 0), option->state & State_Sunken, ExplorerAnimation::darkMode());
            explorerPaintFilterTitle(painter, header, ho->section, r.adjusted(-margin, 0, 0, 0), option->state, ExplorerAnimation::darkMode());
            painter->restore();
            if(ho->sortIndicator != QStyleOptionHeader::None) {
                QStyleOptionHeader arrow = *ho;
                // measured: the first title is centred on what follows its indent (24 px from the edge of the list)
                const bool first = !header->isRightToLeft() && (ho->position == QStyleOptionHeader::Beginning || ho->position == QStyleOptionHeader::OnlyOneSection);
                const int left = first ? r.left() + kFirstTitleInset - header->property(kHeaderMargin).toInt() : r.left();
                arrow.rect = QRect((left + r.right()) / 2 - 5, r.top(), 10, 6);
                drawingOwnHeaderArrow_ = true;
                drawPrimitive(PE_IndicatorHeaderArrow, &arrow, painter, widget);
                drawingOwnHeaderArrow_ = false;
            }
            return;
        }
        // label
        const bool first = ho->position == QStyleOptionHeader::Beginning || ho->position == QStyleOptionHeader::OnlyOneSection;
        QRect textRect = box.adjusted(first ? kTextPad + 8 : kTextPad - 1, 0, -kTextPad, 0);
        textRect.setHeight(qMin(textRect.height(), kHeaderDrawHeight) - kHeaderLabelLift);   // lifts the label: VM ink centre 12.0 below the header top, was 14.0
        if(const int room = explorerFilterTitleRoom(header, ho->section, option->state); room > 0) {   // the title ends where the arrow's line is
            if(header->isRightToLeft()) textRect.setLeft(qMax(textRect.left(), box.left() + room + 2));
            else textRect.setRight(qMin(textRect.right(), box.right() - room - 2));
        }
        painter->save();
        painter->setPen(t.headerText);
        painter->setFont(ho->fontMetrics.height() > 0 ? painter->font() : painter->font());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                          ho->fontMetrics.elidedText(ho->text, Qt::ElideRight, textRect.width()));
        painter->restore();
        return;
    }
    if(element == CE_ItemViewItem && option) {
        const auto* vo = qstyleoption_cast<const QStyleOptionViewItem*>(option);
        const auto* tree = qobject_cast<const QTreeView*>(widget);
        if(vo && isOurView(widget)) paintRowPill(vo, painter, static_cast<const QAbstractItemView*>(widget));
        // the background of a selected row is ours (paintRowPill); the icon keeps its colours (no Selected-mode tint)
        QStyleOptionViewItem plainIcon;
        if(vo && isOurView(widget) && (vo->state & State_Selected) && !vo->icon.isNull()) {
            plainIcon = *vo;
            plainIcon.icon = QIcon(new NoSelectionTintIconEngine(vo->icon));
            option = &plainIcon; vo = &plainIcon;
        }
        if(vo && tree && vo->index.column() != Fm::FolderModel::ColumnFileName) {
            QStyleOptionViewItem opt(*vo);
            const ExplorerContentTokens t = explorerContentTokens(ExplorerAnimation::darkMode());
            const QColor c = (vo->state & State_Selected) ? t.text : t.secondaryText;
            opt.palette.setColor(QPalette::Text, c);
            opt.palette.setColor(QPalette::HighlightedText, c);
            QProxyStyle::drawControl(element, &opt, painter, widget);
            return;
        }
        if(option == &plainIcon) {   // the local copy dies with this block
            QProxyStyle::drawControl(element, option, painter, widget);
            return;
        }
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

int ExplorerContentStyle::pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const {
    if(isOurView(widget)) {
        // QCommonStyle's text margin is PM_FocusFrameHMargin+1: 8 px as measured (A03: icon/text 8 px in)
        if(metric == PM_FocusFrameHMargin) return 7;
    }
    return QProxyStyle::pixelMetric(metric, option, widget);
}

QRect ExplorerContentStyle::subElementRect(SubElement element, const QStyleOption* option, const QWidget* widget) const {
    QRect r = QProxyStyle::subElementRect(element, option, widget);
    const auto* tree = qobject_cast<const QTreeView*>(widget);
    const auto* vo = qstyleoption_cast<const QStyleOptionViewItem*>(option);
    if(tree && vo && vo->index.column() == Fm::FolderModel::ColumnFileName
       && (element == SE_ItemViewItemDecoration || element == SE_ItemViewItemText)) {
        const int left = vo->rect.left();
        if(element == SE_ItemViewItemDecoration) r.moveLeft(left + kIconBoxLeft);
        else {
            // text rect starts after the icon box (+4 +16) plus a 4 px gap; QCommonStyle draws text inset by PM_FocusFrameHMargin+1 (8)
            const int origin = left + kTextOriginLeft;
            r.setLeft(origin - (pixelMetric(PM_FocusFrameHMargin, option, widget) + 1));
        }
    }
    return r;
}

QSize ExplorerContentStyle::sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& size,
                                             const QWidget* widget) const {
    if(type == CT_ItemViewItem && isOurView(widget)) {
        QSize s = QProxyStyle::sizeFromContents(type, option, size, widget);
        s.setHeight(kRowHeight);
        // p20: "Small icons" of 17 to 32 px: the row grows with the icon, a pixel for a pixel, as on Windows (every row of Details keeps the one height)
        const auto* item = qstyleoption_cast<const QStyleOptionViewItem*>(option);
        if(item && qobject_cast<const QListView*>(widget)) s.rheight() += qMax(0, item->decorationSize.height() - 16);
        return s;
    }
    if(type == CT_HeaderSection && qobject_cast<const QHeaderView*>(widget)) {
        QSize s = QProxyStyle::sizeFromContents(type, option, size, widget);
        s.setHeight(kHeaderHeight);
        return s;
    }
    return QProxyStyle::sizeFromContents(type, option, size, widget);
}

namespace {
class ScrollBarHoverFilter final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::Enter || event->type() == QEvent::Leave || event->type() == QEvent::Hide) {
            if(auto* sb = qobject_cast<QScrollBar*>(watched)) {
                const bool on = event->type() == QEvent::Enter;   // Leave and Hide (a bar hidden under the pointer gets no Leave) clear
                if(sb->property("explorerHover").toBool() != on) {
                    sb->setProperty("explorerHover", on);
                    sb->style()->unpolish(sb);   // QSS re-evaluates dynamic-property selectors on polish
                    sb->style()->polish(sb);
                    sb->update();
                }
            }
        }
        return false;
    }
};
}

void explorerInstallScrollBarHover() {
    static QPointer<ScrollBarHoverFilter> filter;
    if(!filter && qApp) {
        filter = new ScrollBarHoverFilter(qApp);
        qApp->installEventFilter(filter);
    }
}


// ---- wave 7 (hover): icon-mode plates and infotips ------------------------------------------------------------------------
namespace {
constexpr int kMediumIconEdge = 48, kMediumPlateWidth = 74;   // measured plate width in Medium icons

// p10: the laid-out label size is asked for every plate on every repaint and for every pointer move over an icon view, and the exact
// QTextLayout of explorerIconLabelSize doubled that CPU (Debug, one core: 2 000 selected items, a 7 700-point pointer sweep 14 -> 29 ms).
// A small LRU cache keeps the result per (text, layout context). The context holds EVERY input of the layout besides the text: the view's
// font (leading), the item's font (model font, italic for hidden files), the line width and the height left for the label, the logical
// DPI and the device pixel ratio; a font, DPR, view-mode or icon-size change therefore looks up other keys, and a rename is another text.
// Nothing is invalidated by a signal or a timer: stale contexts simply age out of the bounded LRU.
struct LabelContext {
    QFont viewFont, itemFont;
    qreal width = 0, height = 0, dpr = 1;
    int dpi = 0;
    quint32 id = 0;
    bool same(const QFont& vf, const QFont& itf, qreal w, qreal h, qreal r, int d) const {
        return width == w && height == h && dpr == r && dpi == d && viewFont == vf && itemFont == itf;
    }
};
struct LabelKey {
    QString text;
    quint32 context = 0;
    bool operator==(const LabelKey& o) const { return context == o.context && text == o.text; }
};
size_t qHash(const LabelKey& k, size_t seed = 0) { return qHashMulti(seed, k.text, k.context); }
constexpr int kLabelCacheEntries = 2048;   // > the cells of a 4K screen in Medium icons; a 50 000-item folder never fills it with all its names
constexpr int kLabelContexts = 8;          // tabs/windows in different modes or fonts keep their own context without thrashing
struct LabelCache {
    QCache<LabelKey, QSizeF> sizes{kLabelCacheEntries};
    QList<LabelContext> contexts;   // most recently used first
    quint32 nextId = 1;
    quint32 contextFor(const QFont& vf, const QFont& itf, qreal w, qreal h, qreal r, int d) {
        for(int i = 0; i < contexts.size(); ++i) {
            if(!contexts.at(i).same(vf, itf, w, h, r, d)) continue;
            if(i > 0) contexts.move(i, 0);
            return contexts.constFirst().id;
        }
        if(contexts.size() >= kLabelContexts) contexts.removeLast();   // its entries age out of the LRU (its id is never reused)
        contexts.prepend(LabelContext{vf, itf, w, h, r, d, nextId++});
        return contexts.constFirst().id;
    }
};
LabelCache& labelCache() {
    static LabelCache cache;   // GUI thread only (paint and pointer events)
    return cache;
}
#ifdef EXPLORER_TEST_HOOKS
bool g_labelCacheOff = false;
#endif
}

#ifdef EXPLORER_TEST_HOOKS
int explorerPlateLabelCacheForTests(int command) {
    LabelCache& c = labelCache();
    switch(command) {
    case 1: c.sizes.clear(); c.contexts.clear(); return 0;
    case 2: g_labelCacheOff = true; return 0;
    case 3: g_labelCacheOff = false; return 0;
    case 4: return c.sizes.maxCost();
    default: return int(c.sizes.size());
    }
}
#endif

// The label exactly as libfm's FolderItemDelegate::drawText lays it out (same font, wrap mode, line width, leading and line limit): the size of
// the visible lines, the box its selection rectangle is built from. A plate measured any other way (wrap ANYWHERE, a 3-line cap) was one
// line short of a name that wraps at its spaces ('Gravando 2026-12-09 085902.mp4' is 2 lines that way and 3 in the delegate).
static QSizeF explorerIconLabelSize(const QListView* list, const QModelIndex& index, const Fm::FolderItemDelegate* d, const QSize& margins) {
    QSize itemSize = list->gridSize();
    if(d && d->itemSize().isValid()) itemSize = d->itemSize();
    if(!itemSize.isValid()) itemSize = list->visualRect(index).size();
    // textRect = the cell minus the margins, below the icon, adjusted by (2, 2, -2, -2)
    const qreal w = itemSize.width() - 2 * margins.width() - 4;
    const qreal h = itemSize.height() - 2 * margins.height() - list->iconSize().height() - 4;
    const QString text = index.data(Qt::DisplayRole).toString();
    if(w <= 0 || text.isEmpty()) return QSizeF(0, 0);
    // QStyledItemDelegate::initStyleOption + libfm: the model's font, italic for hidden files (the leading keeps the view's metrics)
    const QFont viewFont = list->font();
    QFont font = viewFont;
    if(const QVariant v = index.data(Qt::FontRole); v.isValid()) font = qvariant_cast<QFont>(v).resolve(font);
    if(const auto file = index.data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>(); file && file->isHidden()) font.setItalic(true);
    LabelCache& cache = labelCache();
    LabelKey key;
#ifdef EXPLORER_TEST_HOOKS
    const bool useCache = !g_labelCacheOff;
#else
    constexpr bool useCache = true;
#endif
    if(useCache) {
        key = LabelKey{text, cache.contextFor(viewFont, font, w, h, list->devicePixelRatioF(), list->logicalDpiY())};
        if(const QSizeF* hit = cache.sizes.object(key)) return *hit;
    }
    const QFontMetrics fm(viewFont);
    QTextLayout layout(text, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    option.setTextDirection(text.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight);
    layout.setTextOption(option);
    qreal height = 0, width = 0;
    int visible = 0;
    QString elided;
    layout.beginLayout();
    for(;;) {
        QTextLine line = layout.createLine();
        if(!line.isValid()) break;
        line.setLineWidth(w);
        height += fm.leading();
        line.setPosition(QPointF(0, height));
        if(height + line.height() > h) {
            if(visible > 0) {
                elided = fm.elidedText(text.mid(layout.lineAt(visible - 1).textStart()), Qt::ElideRight, int(w));
                if(visible == 1) width = w;
            }
            break;
        }
        height += line.height();
        width = std::max(width, line.naturalTextWidth());
        ++visible;
    }
    layout.endLayout();
    if(!elided.isEmpty()) width = std::max(width, qreal(fm.horizontalAdvance(elided)));
    const QSizeF size(width, height);
    if(useCache) cache.sizes.insert(key, new QSizeF(size));
    return size;
}

QRect explorerCellPlateRect(const QListView* list, const QModelIndex& index) {
    const QRect cell = list->visualRect(index);
    QSize margins(3, 3);   // libfm's FolderItemDelegate margins (its default); the delegate is libfm's own class, queried when present
    const auto* d = dynamic_cast<const Fm::FolderItemDelegate*>(list->itemDelegateForColumn(Fm::FolderModel::ColumnFileName));
    if(d) margins = d->getMargins();
    // libfm: the label starts 2 px below the icon box; its selection rectangle is the laid-out text +/- 2 px
    const QSizeF label = explorerIconLabelSize(list, index, d, margins);
    const int textH = int(std::ceil(label.height()));
    // Medium icons (48 px; w17, .state/p8/w11-ref/4-hover-placa): the Windows plate is 74 px wide, centred on the icon (the libfm cell is
    // wider). Its height (68 with a one-line label, 83 with two) is NOT reproduced: libfm's delegate puts the label ~3-4 px lower than
    // Explorer does, so the plate keeps the height that covers icon and label (71 / 87), see docs/fidelity/hover-states.md. A line wider
    // than 74 px (libfm wraps at the cell width, Explorer at the plate's) widens the plate to the label's selection rectangle.
    QRect plate(cell.left(), cell.top(), cell.width(), 0);
    if(list->iconSize().height() == kMediumIconEdge && cell.width() > kMediumPlateWidth) {
        const int want = qMin(cell.width(), qMax(kMediumPlateWidth, int(std::ceil(label.width())) + 4));   // libfm: selection rectangle = text +/- 2 px
        plate.setWidth(want);
        plate.moveLeft(cell.left() + (cell.width() - want) / 2);
    }
    const int h = margins.height() + list->iconSize().height() + 2 + textH + 2;
    plate.setHeight(qMin(h, cell.height()));
    return plate;
}

QModelIndex explorerItemAt(QAbstractItemView* view, const QPoint& pos) {
    if(!view) return QModelIndex();
    if(auto* list = qobject_cast<QListView*>(view); list && list->viewMode() == QListView::IconMode) {
        const QModelIndex idx = list->QListView::indexAt(pos);   // the cell, not libfm's icon+label hit test
        return (idx.isValid() && explorerCellPlateRect(list, idx).contains(pos)) ? idx : QModelIndex();
    }
    return view->indexAt(pos);
}

int explorerHoverRowAt(QAbstractItemView* view, const QPoint& pos) {
    const QModelIndex idx = explorerItemAt(view, pos);
    return idx.isValid() ? idx.row() + 1 : 0;
}

QPoint explorerLibfmHitPoint(const QListView* list, const QModelIndex& index) {
    const QRect cell = list->visualRect(index);
    QSize margins(3, 3);
    if(const auto* d = dynamic_cast<const Fm::FolderItemDelegate*>(list->itemDelegateForColumn(Fm::FolderModel::ColumnFileName))) margins = d->getMargins();
    return QPoint(cell.center().x(), cell.top() + margins.height() + list->iconSize().height() / 2);
}

ExplorerPlateSelectionModel::ExplorerPlateSelectionModel(QListView* list, QAbstractItemModel* model) : QItemSelectionModel(model, list), list_(list) {}

QPoint ExplorerPlateSelectionModel::originOffset() const {
    // QListView scrolls its icon grid by pixels; the bars' values are the content offset (as QAbstractItemView's own band uses)
    const int x = list_->horizontalScrollBar() ? list_->horizontalScrollBar()->value() : 0;
    const int y = list_->verticalScrollBar() ? list_->verticalScrollBar()->value() : 0;
    return QPoint(-x, -y);
}

void ExplorerPlateSelectionModel::beginBand(const QPoint& viewportPos, bool keepAnchor) {
    // Shift+press keeps Qt's previous pressed position as the band's anchor (QAbstractItemView: a Current command does not move it)
    if(!keepAnchor || !hasAnchor_) anchor_ = viewportPos - originOffset();
    hasAnchor_ = true;
    banding_ = true;
    current_ = viewportPos;
}
void ExplorerPlateSelectionModel::moveBand(const QPoint& viewportPos) { current_ = viewportPos; }
void ExplorerPlateSelectionModel::endBand() { banding_ = false; }

QRect ExplorerPlateSelectionModel::bandRect() const { return QRect(anchor_ + originOffset(), current_).normalized(); }

void ExplorerPlateSelectionModel::select(const QModelIndex& index, QItemSelectionModel::SelectionFlags command) {
    QItemSelectionModel::select(index, command);   // QItemSelectionModel routes it to the range overload below
}

void ExplorerPlateSelectionModel::select(const QItemSelection& selection, QItemSelectionModel::SelectionFlags command) {
    // QListView::setSelection hands the rows whose CELLS the band touches, always with the Current flag while dragging; keep the ones whose
    // plate it touches. Only the rows Qt already found are looked at (no walk of the folder).
    if(!banding_ || !(command & QItemSelectionModel::Current) || list_->viewMode() != QListView::IconMode) {
        QItemSelectionModel::select(selection, command);
        return;
    }
    const QRect band = bandRect();
    QItemSelection kept;
    for(const QItemSelectionRange& range : selection) {
        if(!range.isValid()) continue;
        int start = -1;
        const auto flush = [&](int endRow) {
            if(start >= 0) kept.append(QItemSelectionRange(range.model()->index(start, range.left(), range.parent()), range.model()->index(endRow, range.right(), range.parent())));
            start = -1;
        };
        for(int r = range.top(); r <= range.bottom(); ++r) {
            const QModelIndex idx = range.model()->index(r, Fm::FolderModel::ColumnFileName, range.parent());
            if(explorerCellPlateRect(list_, idx).intersects(band)) { if(start < 0) start = r; }
            else flush(r - 1);
        }
        flush(range.bottom());
    }
    QItemSelectionModel::select(kept, command);
}

void explorerPaintCellPlates(QListView* list, QPainter* painter, const QRegion& clip) {
    if(!list || !painter || list->viewMode() != QListView::IconMode || !list->model()) return;   // libfm Icon and Thumbnail modes
    // Only the cells that touch the clip are worth a text layout. The selection can be every item of a 50 000-item folder (Ctrl+A) and
    // this runs on EVERY repaint: walk the selected ranges (no list of 50 000 indexes) and test the cheap visualRect against the clip
    // first; the plate (visualRect + wrapped label metrics) is computed only for the few cells that remain.
    const QRect bounds = clip.boundingRect().adjusted(-2, -2, 2, 2);
    QSet<int> rows;
    const auto consider = [&](const QModelIndex& idx) {
        if(idx.isValid() && list->visualRect(idx).intersects(bounds)) rows.insert(idx.row());
    };
    if(auto* sm = list->selectionModel()) {
        for(const QItemSelectionRange& range : sm->selection()) {
            if(!range.isValid() || range.left() > Fm::FolderModel::ColumnFileName || range.right() < Fm::FolderModel::ColumnFileName) continue;
            for(int r = range.top(); r <= range.bottom(); ++r) consider(range.model()->index(r, Fm::FolderModel::ColumnFileName, range.parent()));
        }
    }
    const int hoverRow = list->property("explorerHoverRow").toInt() - 1;
    if(hoverRow >= 0) consider(list->model()->index(hoverRow, Fm::FolderModel::ColumnFileName));
    const int dropRow = list->property("explorerDropRow").toInt() - 1;
    if(dropRow >= 0) consider(list->model()->index(dropRow, Fm::FolderModel::ColumnFileName));
    const QModelIndex cur = list->currentIndex();
    if(cur.isValid() && list->hasFocus() && list->property("explorerKeyboardFocus").toBool()) consider(cur.siblingAtColumn(Fm::FolderModel::ColumnFileName));
    painter->save();
    painter->setClipRegion(clip);
    for(const int r : rows) {
        const QModelIndex idx = list->model()->index(r, Fm::FolderModel::ColumnFileName);
        if(!idx.isValid()) continue;
        QStyleOptionViewItem vo;
        vo.initFrom(list->viewport());
        vo.widget = list;
        vo.index = idx;
        const QRect plate = explorerCellPlateRect(list, idx);
        if(!clip.intersects(plate.adjusted(-1, -1, 1, 1))) continue;
        vo.rect = plate.adjusted(0, -kPillInsetY, 0, kPillInsetY);   // paintRowPill insets its rectangle by kPillInsetY: the pill IS the plate
        vo.state = QStyle::State_Enabled | (list->window()->isActiveWindow() ? QStyle::State_Active : QStyle::State_None);
        if(list->selectionModel() && list->selectionModel()->isSelected(idx)) vo.state |= QStyle::State_Selected;
        paintRowPill(&vo, painter, list);
    }
    painter->restore();
}

// ---- w61: Explorer shows the COMPLETE name in the item tip when the label is cut (docs/fidelity/icon-label-expand.md) ----------------
#ifdef EXPLORER_TEST_HOOKS
namespace { std::atomic<int> g_labelCutCalls{0}; }
int explorerLabelCutCallsForTests(bool reset) { return reset ? g_labelCutCalls.exchange(0) : g_labelCutCalls.load(); }
#endif
bool explorerLabelIsCut(const QAbstractItemView* view, const QModelIndex& index) {
#ifdef EXPLORER_TEST_HOOKS
    g_labelCutCalls.fetch_add(1, std::memory_order_relaxed);
#endif
    // One item, asked on a help event: never per item at rest or on paint (a folder of 50 000 names costs nothing until the pointer rests).
    if(!view || !index.isValid() || index.column() != Fm::FolderModel::ColumnFileName) return false;
    const QString text = index.data(Qt::DisplayRole).toString();
    if(text.isEmpty()) return false;
    const auto* list = qobject_cast<const QListView*>(view);
    if(list && list->viewMode() == QListView::IconMode) {
        // libfm's FolderItemDelegate::drawText, step by step: the label gets the cell minus the margins, below the icon; the lines that
        // fit are drawn and the last one carries the ellipsis. The text is cut exactly when a line does not fit.
        QSize margins(3, 3), itemSize = list->gridSize(), iconSize = list->iconSize();
        if(const auto* d = dynamic_cast<const Fm::FolderItemDelegate*>(list->itemDelegateForColumn(Fm::FolderModel::ColumnFileName))) {
            margins = d->getMargins();
            if(d->itemSize().isValid()) itemSize = d->itemSize();
            if(d->iconSize().isValid()) iconSize = d->iconSize();
        }
        if(!itemSize.isValid()) return false;
        const QFont font = list->font();
        const QFontMetrics fm(font);
        // textRect = (0, 0, W, H) adjusted by (2, 2, -2, -2): width W - 4, bottom edge H - 2, the first line at y = 2
        const qreal w = itemSize.width() - 2 * margins.width() - 4;
        const qreal bottom = itemSize.height() - 2 * margins.height() - iconSize.height() - 2;
        if(w <= 0) return false;
        QTextLayout layout(text, font);
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(option);
        bool cut = false;
        qreal height = 0;
        layout.beginLayout();
        for(;;) {
            QTextLine line = layout.createLine();
            if(!line.isValid()) break;
            line.setLineWidth(w);
            height += fm.leading();
            line.setPosition(QPointF(0, height));
            if(height + line.height() + 2 > bottom) { cut = true; break; }
            height += line.height();
        }
        layout.endLayout();
        return cut;
    }
    // Details and the compact modes: one line, elided at the width of the text rectangle
    QStyleOptionViewItem opt;
    opt.initFrom(view->viewport());
    opt.widget = view;
    opt.index = index;
    opt.rect = view->visualRect(index);
    opt.font = view->font();
    opt.fontMetrics = QFontMetrics(opt.font);
    opt.decorationSize = view->iconSize();
    opt.decorationPosition = QStyleOptionViewItem::Left;
    opt.features = QStyleOptionViewItem::HasDisplay | QStyleOptionViewItem::HasDecoration;
    opt.text = text;
    QStyle* style = view->style();
    const QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, view);
    const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &opt, view) + 1;   // QCommonStyle insets the text by this much
    return opt.fontMetrics.horizontalAdvance(text) > textRect.width() - 2 * margin;
}

QStringList explorerWrapTipName(const QString& name, const QFont& font, int maxWidth) {
    // Explorer wraps the name in the tip at word boundaries and, inside a token with no space, at any character (measured)
    QTextLayout layout(name, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    QStringList lines;
    layout.beginLayout();
    for(;;) {
        QTextLine line = layout.createLine();
        if(!line.isValid()) break;
        line.setLineWidth(qMax(1, maxWidth));
        QString piece = name.mid(line.textStart(), line.textLength());
        while(piece.endsWith(QLatin1Char(' ')) && piece.size() > 1 && line.textStart() + line.textLength() < name.size()) piece.chop(1);   // the blank at a break
        lines << piece;
    }
    layout.endLayout();
    if(lines.isEmpty()) lines << name;
    return lines;
}

QLocale explorerInfoTipLocale() {
    // the decimal separator follows the user's locale; the C locale ("no language chosen") keeps the app's source language, pt-BR
    const QLocale l;
    return l.language() == QLocale::C ? QLocale(QLocale::Portuguese, QLocale::Brazil) : l;
}

QString explorerInfoTipSize(quint64 bytes, const QLocale& locale) {
    // StrFormatByteSize: "N bytes" below 1 KB, then 3 significant digits TRUNCATED (4,885 KB -> "4,88 KB", measured), binary units
    if(bytes < 1024) return QCoreApplication::translate("ExplorerContent", "%1 bytes").arg(bytes);
    static const char* units[] = {"KB", "MB", "GB", "TB", "PB"};
    double v = double(bytes) / 1024.0;
    int u = 0;
    while(v >= 1024.0 && u < 4) { v /= 1024.0; ++u; }
    const int decimals = v < 10 ? 2 : (v < 100 ? 1 : 0);
    const double scale = std::pow(10.0, decimals);
    const double t = std::floor(v * scale + 1e-9) / scale;
    return QLocale(locale).toString(t, 'f', decimals) + QLatin1Char(' ') + QLatin1String(units[u]);
}

namespace {
// The infotip is built in the GUI thread, but what it asks of the file system is not the GUI thread's to wait for: a FIFO named
// "foto.png" blocks open(2) until a writer comes, a stale network or FUSE mount blocks stat/open/readdir for minutes, and a folder
// of a million entries is not ours to list. Every probe therefore (1) only touches what lstat/stat proves to be a regular file or a
// directory, (2) opens without waiting (O_NONBLOCK) and re-checks the descriptor, (3) reads the least it needs (the header of an
// image under a size cap; the first entry of a folder) and (4) runs in a worker the GUI waits for at most kProbeWaitMs. A worker
// that outlives the wait is left to finish on its own (the result is dropped); at most kMaxStuckProbes can be left that way.
constexpr int kProbeWaitMs = 100;
constexpr int kMaxStuckProbes = 8;
constexpr qint64 kMaxImageBytesForTip = 256LL * 1024 * 1024;   // larger files do not get a "Dimensions" line
constexpr int kMaxTipNames = 3;               // names listed per kind
constexpr int kMaxTipScan = 5000;             // directory entries read for the names (the rest only counts as "more")
constexpr int kTipWorkMs = 70;                // the worker's own budget, inside the GUI's kProbeWaitMs
std::atomic<int> g_probesRunning{0};

struct ProbeJob {
    QByteArray path;
    bool folder = false;
    QMutex mutex;
    QWaitCondition done;
    bool finished = false;
    bool ok = false;      // the probe could tell
    QSize size;           // image
    bool empty = false;   // folder
    // folder: what the tip lists (w17, measured: creation date, size, up to 3 folder names, up to 3 file names ending in "...")
    QStringList folders, files;
    bool moreFolders = false, moreFiles = false;
    std::atomic<bool> abandoned{false};   // the GUI stopped waiting: the worker gives up at its next step
};

// natural order (digit runs by value, letters case-insensitively): "arquivo2" before "arquivo10"
bool tipNameLess(const QString& a, const QString& b) {
    int i = 0, j = 0;
    while(i < a.size() && j < b.size()) {
        if(a.at(i).isDigit() && b.at(j).isDigit()) {
            int ie = i, je = j;
            while(ie < a.size() && a.at(ie).isDigit()) ++ie;
            while(je < b.size() && b.at(je).isDigit()) ++je;
            // the digit runs without their leading ASCII zeros, compared as views (no copy, no regular expression built per comparison)
            int ia = i, ib = j;
            while(ia < ie && a.at(ia) == QLatin1Char('0')) ++ia;
            while(ib < je && b.at(ib) == QLatin1Char('0')) ++ib;
            const QStringView da = QStringView(a).mid(ia, ie - ia), db = QStringView(b).mid(ib, je - ib);
            if(da.size() != db.size()) return da.size() < db.size();
            if(const int c = da.compare(db)) return c < 0;
            i = ie; j = je;
            continue;
        }
        const QChar ca = a.at(i).toCaseFolded(), cb = b.at(j).toCaseFolded();
        if(ca != cb) return ca < cb;
        ++i; ++j;
    }
    return (a.size() - i) < (b.size() - j);
}
void sortedHead(QStringList& names, bool& more) {
    std::sort(names.begin(), names.end(), tipNameLess);
    more = names.size() > kMaxTipNames;
    while(names.size() > kMaxTipNames) names.removeLast();
}

// folder: one pass over the entries (names, emptiness). The size line is added up by ExplorerFolderSize in the background (p11).
void probeFolder(ProbeJob* job) {
    struct stat st {};
    if(::stat(job->path.constData(), &st) != 0 || !S_ISDIR(st.st_mode)) return;
    DIR* d = ::opendir(job->path.constData());
    if(!d) return;
    QElapsedTimer clock;
    clock.start();
    bool any = false;
    int scanned = 0;
    QStringList folders, files;
    while(const dirent* e = ::readdir(d)) {
        if(job->abandoned.load()) { ::closedir(d); return; }
        if(qstrcmp(e->d_name, ".") == 0 || qstrcmp(e->d_name, "..") == 0) continue;
        any = true;
        if(++scanned > kMaxTipScan || clock.elapsed() > kTipWorkMs) break;
        struct stat es {};
        if(::fstatat(::dirfd(d), e->d_name, &es, 0) != 0) continue;   // follows links, like the name the user sees
        const bool hidden = e->d_name[0] == '.';
        if(S_ISDIR(es.st_mode)) {
            if(!hidden) folders << QFile::decodeName(e->d_name);
        }
        else if(!hidden) files << QFile::decodeName(e->d_name);
    }
    ::closedir(d);
    job->empty = !any;
    sortedHead(folders, job->moreFolders);
    sortedHead(files, job->moreFiles);
    // names are attacker-controlled text and the tip is split on '\n' (one row per line, its height is the line count): a line break or a bidi
    // control in a name would forge rows / reorder them. What is listed passes explorerSafeText (control and bidi characters become U+FFFD).
    for(QString& n : folders) n = explorerSafeText(n);
    for(QString& n : files) n = explorerSafeText(n);
    job->folders = folders;
    job->files = files;
    job->ok = true;
}

void runProbe(ProbeJob* job) {
    if(job->folder) { probeFolder(job); return; }
    struct stat st {};
    if(::stat(job->path.constData(), &st) != 0 || !S_ISREG(st.st_mode)) return;   // FIFO, socket, device, folder: never opened
    const int fd = ::open(job->path.constData(), O_RDONLY | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
    if(fd < 0) return;
    struct stat fst {};
    if(::fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) || fst.st_size > kMaxImageBytesForTip) { ::close(fd); return; }   // swapped after the stat
    QFile file;
    if(!file.open(fd, QIODevice::ReadOnly, QFile::AutoCloseHandle)) { ::close(fd); return; }
    QImageReader reader(&file);
    job->size = reader.size();
    job->ok = job->size.isValid();
}

void* probeMain(void* arg) {
    auto* holder = static_cast<std::shared_ptr<ProbeJob>*>(arg);
    const std::shared_ptr<ProbeJob> job = *holder;
    delete holder;
    runProbe(job.get());
    {
        QMutexLocker lock(&job->mutex);
        job->finished = true;
        job->done.wakeAll();
    }
    --g_probesRunning;
    return nullptr;
}

// Runs the probe; false when it could not tell (refused, still running after kProbeWaitMs, or the file is not what the name says)
std::shared_ptr<ProbeJob> probe(const QString& localPath, bool folder) {
    if(localPath.isEmpty() || g_probesRunning.load() >= kMaxStuckProbes) return nullptr;
    auto job = std::make_shared<ProbeJob>();
    job->path = QFile::encodeName(localPath);
    job->folder = folder;
    auto* holder = new std::shared_ptr<ProbeJob>(job);
    ++g_probesRunning;
    pthread_t th;
    if(pthread_create(&th, nullptr, probeMain, holder) != 0) {
        --g_probesRunning;
        delete holder;
        return nullptr;
    }
    pthread_detach(th);
    QMutexLocker lock(&job->mutex);
    if(!job->finished) job->done.wait(&job->mutex, QDeadlineTimer(kProbeWaitMs));
    if(!job->finished) job->abandoned = true;
    return (job->finished && job->ok) ? job : nullptr;
}
}

bool explorerTipNameLess(const QString& a, const QString& b) { return tipNameLess(a, b); }

QString explorerInfoTipText(const QString& fileName, bool isDir, quint64 sizeBytes, qint64 mtimeSecs, qint64 crtimeSecs, const QString& localPath, const QString& appName) {
    // Measured on the VM (dark-tip-type-*.png, pt-BR). Folder: creation date (+ "Pasta vazia" for an empty one; the listing of a
    // non-empty folder was NOT captured). Documents: Type / Size / Date modified. Images and media: "Tipo de item",
    // (images: Dimensions), Size, no date.
    const QString nl = QStringLiteral("\n");
    if(isDir) {
        QString t = QCoreApplication::translate("ExplorerContent", "Data da criação: %1").arg(explorerDateText(crtimeSecs > 0 ? crtimeSecs : mtimeSecs));
        if(const auto job = probe(localPath, true)) {
            if(job->empty) return t + nl + QCoreApplication::translate("ExplorerContent", "Pasta vazia");
            // Explorer: creation date, size of the whole folder, up to three folder names, up to three file names (ellipsis when more)
            // (the "Tamanho" line goes right here when the tip is shown: explorerShowItemTip asks ExplorerFolderSize for it)
            const QString sep = QStringLiteral(", "), more = QStringLiteral("...");
            const auto list = [&](const QStringList& names, bool tooMany) { return names.join(sep) + (tooMany ? sep + more : QString()); };
            if(!job->folders.isEmpty()) t += nl + QCoreApplication::translate("ExplorerContent", "Pastas: %1").arg(list(job->folders, job->moreFolders));
            if(!job->files.isEmpty()) t += nl + QCoreApplication::translate("ExplorerContent", "Arquivos: %1").arg(list(job->files, job->moreFiles));
        }
        return t;
    }
    const QString ext = QFileInfo(fileName).suffix().toLower();
    static const QSet<QString> images{QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"), QStringLiteral("bmp"),
                                      QStringLiteral("webp"), QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("ico")};
    static const QSet<QString> media{QStringLiteral("mp3"), QStringLiteral("wav"), QStringLiteral("flac"), QStringLiteral("m4a"), QStringLiteral("ogg"),
                                     QStringLiteral("wma"), QStringLiteral("aac"), QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("avi"),
                                     QStringLiteral("mov"), QStringLiteral("wmv"), QStringLiteral("webm")};
    const bool isImage = images.contains(ext), isMedia = isImage || media.contains(ext);
    QStringList lines;
    lines << (isMedia ? QCoreApplication::translate("ExplorerContent", "Tipo de item: %1") : QCoreApplication::translate("ExplorerContent", "Tipo: %1")).arg(explorerTypeTextWithApp(explorerTypeText(fileName, false), appName));
    if(isImage) {
        if(const auto job = probe(localPath, false)) {
            const QSize dim = job->size;
            lines << QCoreApplication::translate("ExplorerContent", "Dimensões: %1 x %2").arg(dim.width()).arg(dim.height());
        }
    }
    lines << QCoreApplication::translate("ExplorerContent", "Tamanho: %1").arg(explorerInfoTipSize(sizeBytes, explorerInfoTipLocale()));
    if(!isMedia) lines << QCoreApplication::translate("ExplorerContent", "Data de modificação: %1").arg(explorerDateText(mtimeSecs));
    return lines.join(nl);
}

namespace {
constexpr int kTipLineHeight = 15, kTipPadX = 6, kTipPadTop = 2, kTipPadBottom = 1, kTipBelowPointer = 18;   // measured (2-tooltips)
constexpr int kTipNameMaxWidth = 399;   // w61 measured: wrapped tips are 409-413 px wide = text <= ~399 px + 2 x 6 padding + 2 border
QWidget* visibleTipLabel() {
    for(QWidget* w : QApplication::topLevelWidgets())
        if(w->isVisible() && w->inherits("QTipLabel")) return w;
    return nullptr;
}
// QLabel rich text with a fixed 15 px line pitch (the app's font is 16 px high per line) that never wraps
QString itemTipHtml(const QString& text) {
    // Qt's rich text takes only a PERCENTAGE as line height (px is ignored): 15 px out of the font's own line
    const double pct = 100.0 * kTipLineHeight / qMax(1.0, QFontMetricsF(QToolTip::font()).lineSpacing());
    QString html = QStringLiteral("<html><body style=\"white-space:nowrap; margin:0\">");
    for(const QString& line : text.split(QLatin1Char('\n')))
        html += QStringLiteral("<div style=\"line-height:%1%; white-space:nowrap\">%2</div>").arg(pct, 0, 'f', 3).arg(line.toHtmlEscaped());
    return html + QStringLiteral("</body></html>");
}
}

QString explorerItemTipStyleSheet(bool dark, bool rounded) {
    const QString bg = dark ? QStringLiteral("#2b2b2b") : QStringLiteral("#f9f9f9");
    const QString border = dark ? QStringLiteral("#767676") : QStringLiteral("#e5e5e5");
    const QString ink = dark ? QStringLiteral("#ffffff") : QStringLiteral("#575757");
    const int radius = (!dark && rounded) ? 3 : 0;   // measured: 3 px light, square dark
    return QStringLiteral("QToolTip { background:%1; color:%2; border:1px solid %3; border-radius:%4px; padding:%5px %6px %7px %6px; }")
        .arg(bg, ink, border).arg(radius).arg(kTipPadTop).arg(kTipPadX).arg(kTipPadBottom);
}

namespace {
// Shows `lines` as the item tip at `pos` (the box measured in w17); returns the HTML now in the tip (to recognise it later)
QString showItemTipLines(QAbstractItemView* view, const QPoint& pos, const QRect& rect, const QStringList& lines) {
    const QString html = itemTipHtml(lines.join(QLatin1Char('\n')));
    // Qt reuses a visible tip in place (no hide/show, same position) when only its text changes
    QToolTip::showText(pos, html, view->viewport(), rect);
    QWidget* tip = visibleTipLabel();
    if(!tip) return html;
    const QString sheet = explorerItemTipStyleSheet(ExplorerAnimation::darkMode(), ExplorerContextMenu::popupCompositingAvailable());
    if(tip->styleSheet() != sheet) tip->setStyleSheet(sheet);
    if(auto* label = qobject_cast<QLabel*>(tip)) label->setMargin(0);   // the QSS padding is the whole distance between the border and the ink
    tip->adjustSize();
    // Qt's proportional line height leaves the block a pixel or so off: the measured box is exactly 15 px per line + 2 border + 3 padding
    tip->setFixedHeight(kTipLineHeight * int(lines.size()) + 2 + kTipPadTop + kTipPadBottom);
    return html;
}

// The "Tamanho" (Size) line of a folder tip, kept up to date while ExplorerFolderSize adds the tree up in its worker thread. Lives only while
// a folder tip is up: no timer, no event filter and no connection are left behind once the tip is gone or the total is known.
class FolderSizeTip : public QObject {
public:
    static FolderSizeTip* instance() {
        static QPointer<FolderSizeTip> self;
        if(!self) self = new FolderSizeTip(QCoreApplication::instance());
        return self;
    }
    // the line for the current state ("" = no line); `request` starts or continues the count for `path`
    QString begin(QAbstractItemView* view, const QModelIndex& idx, const QByteArray& path) {
        const bool same = active_ && view_ == view && path_ == path && idx_ == QPersistentModelIndex(idx);
        if(!same) {
            stop();
            view_ = view;
            model_ = view->model();
            idx_ = QPersistentModelIndex(idx);
            path_ = path;
            ticket_ = ExplorerFolderSize::request(path);
            active_ = true;
            watch();
        }
        else if(ExplorerFolderSize::status(ticket_).kind == ExplorerFolderSizeStatus::None) ticket_ = ExplorerFolderSize::request(path);
        return lineFor(ExplorerFolderSize::status(ticket_));
    }
    // what the tip shows around the size line, and where it was put
    void shown(const QStringList& before, const QStringList& after, const QString& line, const QPoint& pos, const QRect& rect, const QString& html) {
        before_ = before; after_ = after; line_ = line; pos_ = pos; rect_ = rect; html_ = html;
        if(!active_) return;
        const auto kind = ExplorerFolderSize::status(ticket_).kind;
        if(kind == ExplorerFolderSizeStatus::Walking) { if(!timer_.isActive()) timer_.start(kFirstTickMs); }
        else finish();
    }
    void stop() {
        if(active_) ExplorerFolderSize::cancel(ticket_);
        finish();
    }
    static QString lineFor(const ExplorerFolderSizeStatus& s) {
        const QLocale loc = explorerInfoTipLocale();
        switch(s.kind) {
        case ExplorerFolderSizeStatus::Done:
            return QCoreApplication::translate("ExplorerContent", "Tamanho: %1").arg(explorerInfoTipSize(s.bytes, loc));
        case ExplorerFolderSizeStatus::Walking:
            // a known total of this folder is shown at once; while it is recounted it says so, and it is replaced only by the new TOTAL
            // (never by a partial sum smaller than what was on screen)
            if(s.haveCached)
                return s.walking ? QCoreApplication::translate("ExplorerContent", "Tamanho: %1 (calculando…)").arg(explorerInfoTipSize(s.cachedBytes, loc))
                                 : QCoreApplication::translate("ExplorerContent", "Tamanho: %1").arg(explorerInfoTipSize(s.cachedBytes, loc));
            if(s.files == 0 && s.folders == 0) return QCoreApplication::translate("ExplorerContent", "Tamanho: calculando…");
            return QCoreApplication::translate("ExplorerContent", "Tamanho: %1 (calculando…)").arg(explorerInfoTipSize(s.bytes, loc));
        default:
            return QString();   // remote/pseudo file system, not a folder, cancelled: no line
        }
    }
#ifdef EXPLORER_TEST_HOOKS
    bool activeForTests() const { return active_; }
    bool timerActiveForTests() const { return timer_.isActive(); }
    int updatesForTests() const { return updates_; }
#endif

protected:
    bool eventFilter(QObject* o, QEvent* e) override {
        if(active_) {
            if(o == tipWidget_ && (e->type() == QEvent::Hide || e->type() == QEvent::Close)) stop();
            else if(view_ && o == view_->viewport()) {
                if(e->type() == QEvent::Leave || e->type() == QEvent::Hide) stop();
                else if(e->type() == QEvent::MouseMove && !rect_.contains(static_cast<QMouseEvent*>(e)->position().toPoint())) stop();
            }
        }
        return QObject::eventFilter(o, e);
    }

private:
    explicit FolderSizeTip(QObject* parent) : QObject(parent) {
        timer_.setSingleShot(true);
        connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
    }
    static constexpr int kFirstTickMs = 40, kTickMs = 250;   // <= 4 updates a second
    void watch() {
        if(view_) view_->viewport()->installEventFilter(this);
        if(model_) {
            conns_ << connect(model_, &QAbstractItemModel::modelAboutToBeReset, this, [this] { stop(); });
            conns_ << connect(model_, &QAbstractItemModel::layoutAboutToBeChanged, this, [this] { stop(); });
            conns_ << connect(model_, &QAbstractItemModel::rowsRemoved, this, [this] { if(!idx_.isValid()) stop(); });
        }
        if(view_) conns_ << connect(view_, &QObject::destroyed, this, [this] { stop(); });
    }
    void finish() {
        active_ = false;
        timer_.stop();
        for(const auto& c : std::as_const(conns_)) disconnect(c);
        conns_.clear();
        if(view_) view_->viewport()->removeEventFilter(this);
        if(tipWidget_) tipWidget_->removeEventFilter(this);
        tipWidget_ = nullptr;
    }
    void tick() {
        if(!active_) return;
        QWidget* tip = visibleTipLabel();
        // the tip went away, shows something else now, or the folder view changed under it: stop counting
        if(!view_ || view_->model() != model_ || !idx_.isValid() || !tip || QToolTip::text() != html_) { stop(); return; }
        if(tip != tipWidget_) {
            if(tipWidget_) tipWidget_->removeEventFilter(this);
            tipWidget_ = tip;
            tip->installEventFilter(this);
        }
        const ExplorerFolderSizeStatus s = ExplorerFolderSize::status(ticket_);
        const QString line = lineFor(s);
        if(line != line_) {
            QStringList lines = before_;
            if(!line.isEmpty()) lines << line;
            lines << after_;
            line_ = line;
            html_ = showItemTipLines(view_, pos_, rect_, lines);
            ++updates_;
        }
        if(s.kind == ExplorerFolderSizeStatus::Walking) timer_.start(kTickMs);
        else finish();
    }
    bool active_ = false;
    QPointer<QAbstractItemView> view_;
    QPointer<QAbstractItemModel> model_;
    QPersistentModelIndex idx_;
    QByteArray path_;
    quint64 ticket_ = 0;
    QStringList before_, after_;
    QString line_, html_;
    QPoint pos_;
    QRect rect_;
    QTimer timer_;
    QPointer<QWidget> tipWidget_;
    QList<QMetaObject::Connection> conns_;
    int updates_ = 0;
};
}

#ifdef EXPLORER_TEST_HOOKS
bool explorerFolderSizeTipActiveForTests() { return FolderSizeTip::instance()->activeForTests(); }
bool explorerFolderSizeTipTimerActiveForTests() { return FolderSizeTip::instance()->timerActiveForTests(); }
int explorerFolderSizeTipUpdatesForTests() { return FolderSizeTip::instance()->updatesForTests(); }
#endif

QString explorerFolderSizeTipLine(const ExplorerFolderSizeStatus& status) { return FolderSizeTip::lineFor(status); }

bool explorerShowItemTip(QAbstractItemView* view, const QHelpEvent* he) {
    if(!view || !he || !view->property("explorerContent").toBool()) return false;
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance()); app && app->settings().noItemTooltip()) return false;   // the user's choice (Preferences)
    const QModelIndex idx = explorerItemAt(view, he->pos());   // p12: the plate in the icon modes (nothing under a short label)
    if(!idx.isValid()) { FolderSizeTip::instance()->stop(); return false; }
    const QString text = idx.data(Qt::ToolTipRole).toString();
    if(text.isEmpty()) { FolderSizeTip::instance()->stop(); return false; }
    QStringList base = text.split(QLatin1Char('\n'));
    // p11: a folder's tip says how big the whole folder is ("Tamanho", right after the creation date, like Explorer), counted in the
    // background and growing while it is counted. An empty folder keeps "Pasta vazia" alone; a folder without a local path (Lixeira,
    // network, other virtual places) has no line.
    QByteArray sizePath;
    if(auto* proxy = qobject_cast<Fm::ProxyFolderModel*>(view->model())) {
        if(const auto info = proxy->fileInfoFromIndex(idx); info && info->isDir()) {
            // only once the tip's own listing answered (it says "Pasta vazia" or lists names): a listing that ran out of its time budget
            // shows the date alone, and a size line there could stand for an empty folder
            const bool listed = base.size() >= 2;
            const bool empty = listed && base.at(1) == QCoreApplication::translate("ExplorerContent", "Pasta vazia");
            if(const auto local = info->path().localPath(); local && listed && !empty) sizePath = QByteArray(local.get());
        }
    }
    QString sizeLine;
    if(!sizePath.isEmpty()) sizeLine = FolderSizeTip::instance()->begin(view, idx, sizePath);
    else FolderSizeTip::instance()->stop();
    // w61: the label is cut (ellipsis) => the first lines of the tip are the whole name, wrapped like Explorer does
    QStringList head;
    if(explorerLabelIsCut(view, idx)) head << explorerSafeText(idx.data(Qt::DisplayRole).toString());
    head << base.takeFirst();
    // Explorer wraps every line of the tip at its maximum width (measured on the name and on a long "Tipo:" line)
    const auto wrap = [](const QStringList& in) {
        QStringList out;
        for(const QString& line : in) out << explorerWrapTipName(line, QToolTip::font(), kTipNameMaxWidth);
        return out;
    };
    const QStringList before = wrap(head), after = wrap(base);
    QStringList lines = before;
    if(!sizeLine.isEmpty()) lines << sizeLine;
    lines << after;
    // Qt places a tip at pointer + (2, 16); Explorer's box starts at pointer + (0, 18)
    const QPoint pos = he->globalPos() + QPoint(-2, kTipBelowPointer - 16);
    const auto* iconList = qobject_cast<const QListView*>(view);
    const QRect rect = iconList && iconList->viewMode() == QListView::IconMode ? explorerCellPlateRect(iconList, idx) : view->visualRect(idx);   // the tip lives while the pointer stays on the item
    const QString html = showItemTipLines(view, pos, rect, lines);
    if(!sizePath.isEmpty()) FolderSizeTip::instance()->shown(before, after, sizeLine, pos, rect, html);
    return true;
}

// ---- A09 view modes ------------------------------------------------------------------------------
// Pitches: UIA distinct item origins of /tmp A09 fixture (xl 303x277, l 116x132, m 77x84, s 309x31, list 33 rows, details
// 28 rows, tiles 254x56, content 48 rows). Icon edges 256/96/48/16/16/16/48/32 are the Windows sizes of those modes.
// libfm-qt equivalents: thumbnail (any 64..256), icon (32..96), compact (16..48 flowing top-to-bottom), detailed.
// Tiles (icon + 2 text lines beside it) and Content (rows with a thumbnail and metadata) have no libfm-qt layout.
const QVector<ExplorerViewModeSpec>& explorerViewModeSpecs() {
    static const QVector<ExplorerViewModeSpec> specs = {
        {"xl", 256, QSize(303, 277), true, Fm::FolderView::ThumbnailMode, 256, "thumbnail mode at its 256 px size"},
        {"l", 96, QSize(116, 132), true, Fm::FolderView::ThumbnailMode, 96, "thumbnail mode at 96 px (our default)"},
        {"m", 48, QSize(77, 84), true, Fm::FolderView::IconMode, 48, "icon mode at 48 px"},
        {"s", 16, QSize(309, 31), true, Fm::FolderView::CompactMode, 16, "approximation: libfm compact flows top-to-bottom; Windows small icons flow left-to-right"},
        {"list", 16, QSize(0, 33), true, Fm::FolderView::CompactMode, 16, "compact mode (columns flowing top-to-bottom, like Windows List)"},
        {"details", 16, QSize(0, 28), true, Fm::FolderView::DetailedListMode, 16, "detailed list"},
        {"tiles", 48, QSize(254, 56), false, Fm::FolderView::IconMode, 48, "NOT AVAILABLE: libfm-qt has no icon-with-two-text-lines tile layout"},
        {"content", 32, QSize(0, 48), false, Fm::FolderView::DetailedListMode, 32, "NOT AVAILABLE: libfm-qt has no content rows (thumbnail + metadata lines)"},
    };
    return specs;
}

const ExplorerViewModeSpec* explorerViewModeSpec(const char* id) {
    for(const auto& s : explorerViewModeSpecs())
        if(qstrcmp(s.id, id) == 0) return &s;
    return nullptr;
}

bool explorerApplyViewMode(TabPage* page, const char* id) {
    if(!page || !page->setExplorerViewMode(id)) return false;
    // same tail as MainWindow::on_action*_triggered: details layout of the recreated tree, tab icon, checked menu action
    if(auto* mw = qobject_cast<MainWindow*>(page->window())) mw->viewModeChanged(page);
    return true;
}

QList<int> explorerDefaultDetailsOrder(int count) {
    QList<int> want{Fm::FolderModel::ColumnFileName, Fm::FolderModel::ColumnFileMTime, Fm::FolderModel::ColumnFileType, Fm::FolderModel::ColumnFileSize};
    for(int l = 0; l < count; ++l) if(!want.contains(l)) want << l;
    return want;
}

bool explorerIsTrashRoot(const Fm::FilePath& path) {
    return path && path.hasUriScheme("trash") && std::strcmp(path.toString().get(), "trash:///") == 0;
}

ExplorerFolderViews::Columns explorerTrashColumns() {
    using C = Fm::FolderModel;
    ExplorerFolderViews::Columns c;
    c.order = {C::ColumnFileName, C::ColumnFileOwner, C::ColumnFileDTime, C::ColumnFileSize, C::ColumnFileType, C::ColumnFileMTime, C::ColumnFileCrTime, C::ColumnFileGroup};
    c.widths = {{C::ColumnFileName, 226}, {C::ColumnFileOwner, 240}, {C::ColumnFileDTime, 160}, {C::ColumnFileSize, 80}, {C::ColumnFileType, 120},
                {C::ColumnFileMTime, 144}, {C::ColumnFileCrTime, 144}, {C::ColumnFileGroup, 100}};
    c.hidden = {C::ColumnFileCrTime, C::ColumnFileGroup};
    c.hiddenChosen = true;
    return c;
}

void explorerApplyDetailsOrder(QTreeView* tree) {
    if(!tree) return;
    QHeaderView* h = tree->header();
    // Wave 26: the order the user chose for this folder (TabPage sets the property; the first column stays first) instead of the Windows one
    QList<int> want = explorerDefaultDetailsOrder(h->count());
    const QVariantList chosen = tree->property("explorerColumnOrder").toList();
    if(!chosen.isEmpty()) {
        QList<int> o;
        for(const QVariant& v : chosen) { const int id = v.toInt(); if(id >= 0 && id < h->count() && !o.contains(id)) o << id; }
        if(!o.isEmpty() && o.first() == Fm::FolderModel::ColumnFileName) {
            for(int id : std::as_const(want)) if(!o.contains(id)) o << id;
            want = o;
        }
    }
    bool moved = false;
    h->setProperty("explorerOrderApplying", true);   // sectionMoved of this loop is not the user's (TabPage records only the user's)
    for(int v = 0; v < want.size() && v < h->count(); ++v) {
        const int from = h->visualIndex(want.at(v));
        if(from >= 0 && from != v) { h->moveSection(from, v); moved = true; }
    }
    h->setProperty("explorerOrderApplying", false);
    // libfm keeps the widths per VISUAL column: a layout that ran before the move put them on the wrong columns (a fresh tab, where the
    // folder's rows may arrive before and after the move). layoutColumns() is libfm's private slot; this is its own idempotent relayout.
    if(moved) QMetaObject::invokeMethod(tree, "layoutColumns", Qt::QueuedConnection);
}

namespace {
// The title under the pointer. QHeaderView finds it by itself, in event(), that is from the hover events of the HEADER. The ones of its viewport (the
// widget the pointer is really on) never get there, so asking for them on the viewport alone, as was done here, lights nothing.
// What Windows does and Qt does not (measured, tests/content/header-hover.json):
// - where a divider can be dragged, the title that lights up is the one it resizes;
// - while a title or a divider is held down the pointer lights nothing else;
// - the first title begins at the edge of the list, to the left of the header widget (kListIndent): Margin is that piece of it.
// And Qt looks only when the pointer moves: a title that moves under a pointer that rests (scrolling, a column that changes) is looked up again here.
class HeaderTracker final : public QObject {
public:
    explicit HeaderTracker(QTreeView* tree) : QObject(tree->header()), tree_(tree), header_(tree->header()) {
        setObjectName(QStringLiteral("explorerHeaderTracker"));
        connect(tree->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { look(); if(margin_) margin_->update(); });
        connect(header_, &QHeaderView::sectionResized, this, &HeaderTracker::lookLater);
        connect(header_, &QHeaderView::sectionMoved, this, &HeaderTracker::lookLater);
        connect(header_, &QHeaderView::sectionPressed, this, [this](int section) {   // Qt repaints a title held down only when the columns cannot be moved
            pressed_ = section;
            repaint(section);
        });
        header_->installEventFilter(this);
        header_->viewport()->installEventFilter(this);
        tree->installEventFilter(this);
        placeMargin();
    }
    ~HeaderTracker() override { delete margin_; }

    bool eventFilter(QObject* watched, QEvent* event) override {
        const auto type = event->type();
        if(watched == tree_) {
            if(type == QEvent::Move || type == QEvent::Resize || type == QEvent::Show || type == QEvent::LayoutDirectionChange) placeMargin();
        }
        else if(watched == header_) {
            if(type == QEvent::HoverEnter || type == QEvent::HoverMove) {
                if(resending_) return false;
                if(type == QEvent::HoverMove && (QGuiApplication::mouseButtons() & Qt::LeftButton)) return true;
                const auto* hover = static_cast<QHoverEvent*>(event);
                const int x = hover->position().toPoint().x(), title = titleAt(x);
                lit(title);
                if(title == header_->logicalIndexAt(x)) return false;
                const QPointF inside(header_->sectionViewportPosition(title) + header_->sectionSize(title) / 2, hover->position().y());
                QHoverEvent moved(type, inside, hover->globalPosition(), hover->oldPosF(), hover->modifiers());
                resending_ = true;
                QCoreApplication::sendEvent(header_, &moved);
                resending_ = false;
                return true;
            }
            if(type == QEvent::HoverLeave || type == QEvent::Leave) lit(-1);
        }
        else if(type == QEvent::MouseButtonRelease) { released(); lookLater(); }
        return false;
    }

private:
    class Margin final : public QWidget {
    public:
        explicit Margin(HeaderTracker* tracker, QWidget* list) : QWidget(list), tracker_(tracker) {
            setObjectName(QStringLiteral("explorerHeaderMargin"));
            setMouseTracking(true);
        }
    protected:
        void paintEvent(QPaintEvent*) override {
            const QHeaderView* header = tracker_->header_;
            const int first = header->logicalIndexAt(0);
            const bool pressed = first >= 0 && first == tracker_->pressed_;
            const auto* filter = ExplorerColumnFilterHeader::of(header);
            const bool focus = first >= 0 && filter && filter->focusSection() == first;
            if(first < 0 || (!pressed && !focus && first != tracker_->lit_)) return;
            QPainter p(this);
            const QRect cell(0, 0, width() + header->sectionSize(first), kHeaderDrawHeight);
            if(focus && !pressed) explorerPaintFilterFocus(&p, cell, ExplorerAnimation::darkMode());
            else explorerPaintHeaderPlate(&p, cell, pressed, ExplorerAnimation::darkMode());
        }
        bool event(QEvent* event) override {   // it belongs to the title: so does what the pointer does here
            QWidget* titles = tracker_->header_->viewport();
            const auto there = [&](const QPoint& at) { const QPoint p = titles->mapFrom(parentWidget(), mapToParent(at)); return QPoint(qMax(p.x(), kInside), p.y()); };
            switch(event->type()) {
            case QEvent::Enter: case QEvent::Leave:
                tracker_->hover(event->type() == QEvent::Enter ? QEvent::HoverEnter : QEvent::HoverLeave, QPoint(kInside, 1));
                break;
            case QEvent::MouseButtonPress: case QEvent::MouseMove: case QEvent::MouseButtonRelease: {
                auto* mouse = static_cast<QMouseEvent*>(event);
                QMouseEvent same(mouse->type(), QPointF(there(mouse->position().toPoint())), mouse->scenePosition(), mouse->globalPosition(), mouse->button(), mouse->buttons(),
                                 mouse->modifiers(), mouse->pointingDevice());
                QCoreApplication::sendEvent(titles, &same);
                return true;
            }
            case QEvent::ContextMenu: {
                auto* menu = static_cast<QContextMenuEvent*>(event);
                QContextMenuEvent same(menu->reason(), there(menu->pos()), menu->globalPos(), menu->modifiers());
                QCoreApplication::sendEvent(titles, &same);
                return true;
            }
            default: break;
            }
            return QWidget::event(event);
        }
    private:
        static constexpr int kInside = 6;   // (past the place where a divider is held)
        HeaderTracker* tracker_;
    };

    int titleAt(int x) const {   // the title at x, or its neighbour when the divider between them would be the one that moves (QHeaderView's own rule)
        const int section = header_->logicalIndexAt(x);
        if(section < 0) return section;
        const int grip = header_->style()->pixelMetric(QStyle::PM_HeaderGripMargin, nullptr, header_), from = x - header_->sectionViewportPosition(section);
        const bool before = header_->isRightToLeft() ? from > header_->sectionSize(section) - grip : from < grip;
        if(!before) return section;
        for(int visual = header_->visualIndex(section) - 1; visual >= 0; --visual)
            if(const int other = header_->logicalIndex(visual); !header_->isSectionHidden(other)) return other;
        return section;
    }
    void lit(int section) {
        if(section == lit_) return;
        lit_ = section;
        if(margin_) margin_->update();
    }
    void released() {
        if(pressed_ < 0) return;
        repaint(std::exchange(pressed_, -1));
    }
    void repaint(int section) {
        if(section < 0) return;
        header_->viewport()->update(header_->sectionViewportPosition(section), 0, header_->sectionSize(section), header_->height());
        if(margin_) margin_->update();
    }
    void placeMargin() {
        QWidget* list = tree_->parentWidget();
        const int width = list && !tree_->isRightToLeft() ? tree_->x() : 0;
        if(width > 0 && !margin_) { margin_ = new Margin(this, list); margin_->show(); }
        if(margin_) margin_->setGeometry(0, tree_->y() + header_->y(), width, kHeaderDrawHeight);
        header_->setProperty(kHeaderMargin, width);
    }
    void hover(QEvent::Type type, const QPoint& at) {
        const QPointF p(at);
        QHoverEvent event(type, p, QPointF(header_->viewport()->mapToGlobal(at)), p);
        QCoreApplication::sendEvent(header_, &event);
    }
    void look() {
        if(margin_ && margin_->underMouse()) hover(QEvent::HoverMove, QPoint(6, 1));
        else if(header_->viewport()->underMouse()) hover(QEvent::HoverMove, header_->viewport()->mapFromGlobal(QCursor::pos()));
    }
    void lookLater() {   // (a layout resizes every column: once, when it is over)
        if(queued_ || !(header_->viewport()->underMouse() || (margin_ && margin_->underMouse()))) return;
        queued_ = true;
        QTimer::singleShot(0, this, [this] { queued_ = false; look(); });
    }

    QTreeView* tree_;
    QHeaderView* header_;
    QPointer<Margin> margin_;
    int lit_ = -1, pressed_ = -1;
    bool queued_ = false, resending_ = false;
};
}

void explorerTrackHeader(QTreeView* tree) {
    if(!tree) return;
    QHeaderView* header = tree->header();
    header->setMouseTracking(true);
    header->viewport()->setMouseTracking(true);
    header->setAttribute(Qt::WA_Hover, true);
    if(!header->findChild<QObject*>(QStringLiteral("explorerHeaderTracker"), Qt::FindDirectChildrenOnly)) new HeaderTracker(tree);
    ExplorerColumnFilterHeader::install(tree);   // the arrow of each title (its filter of the viewport runs before the tracker's)
}

void explorerKeepDetailsOrder(QTreeView* tree) {
    if(!tree || tree->property("explorerOrderKept").toBool()) return;
    tree->setProperty("explorerOrderKept", true);
    explorerApplyDetailsOrder(tree);
    // connected after the view's own slot (setModel() came first), so it runs after QHeaderView::reset() and before libfm's queued layout
    if(auto* model = tree->model())
        QObject::connect(model, &QAbstractItemModel::modelReset, tree, [tree] { explorerApplyDetailsOrder(tree); });
}

} // namespace PCManFM
