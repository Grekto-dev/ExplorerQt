// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Windows 11 "Painel de detalhes": see explorerdetailspane.h and docs/fidelity/details-pane.md.
#include "explorerfileicon.h"
#include "explorerscroll.h"
#include "explorerlanguage.h"
#include "explorerappicons.h"
#include "explorerdetailspane.h"
#include "explorerlibraries.h"
#include "explorercontent.h"
#include "explorerdatetime.h"

#include "application.h"
#include "exploreranimation.h"
#include "explorercomputerpage.h"
#include "explorericons.h"
#include "explorerproperties.h"
#include "explorertextfit.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "ui_main-win.h"
#include "view.h"

#include <libfm-qt6/core/iconinfo.h>
#include <libfm-qt6/core/mimetype.h>
#include <libfm-qt6/core/thumbnailjob.h>
#include <libfm-qt6/folderview.h>

#include <algorithm>

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QImageReader>
#include <QItemSelectionModel>
#include <QPointer>
#include <QRunnable>
#include <QLinearGradient>
#include <QMimeDatabase>
#include <QMimeType>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QThreadPool>
#include <QTextLayout>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

__extension__ typedef unsigned __int128 DetailsU128;   // 64-bit byte counts times 100 do not fit in 64 bits

namespace PCManFM {

// ===================================================================================================================
// pure helpers
// ===================================================================================================================
namespace ExplorerDetails {

QLocale paneLocale() { return ExplorerProps::defaultLocale(); }

QString formatSize(qulonglong bytes, const QLocale& locale) {
    if(bytes < 1024) return QString::number(bytes) + QStringLiteral(" bytes");   // Windows has no singular ("1 bytes")
    static const char* const units[] = {"KB", "MB", "GB", "TB", "PB", "EB"};
    int unit = 0;
    // hundredths of the unit, truncated (3 significant digits, never rounded up: 1023,99 KB stays "1023 KB")
    const auto scaled = [bytes](int u) { return static_cast<qulonglong>(static_cast<DetailsU128>(bytes) * 100 / (static_cast<DetailsU128>(1) << (10 * (u + 1)))); };
    qulonglong h = scaled(0);
    while(h >= 102400 && unit < 5) { ++unit; h = scaled(unit); }
    QString number;
    const QString point = locale.decimalPoint();
    if(h >= 10000) number = QString::number(h / 100);                                                               // 100..1023
    else if(h >= 1000) number = QString::number(h / 100) + point + QString::number((h / 10) % 10);                   // 10,0..99,9
    else number = QString::number(h / 100) + point + QStringLiteral("%1").arg(h % 100, 2, 10, QLatin1Char('0'));     // 1,00..9,99
    return number + QLatin1Char(' ') + QLatin1String(units[unit]);
}

int usedPercent(qulonglong total, qulonglong freeBytes) {
    if(total == 0) return 0;
    const qulonglong used = total - qMin(total, freeBytes);
    const DetailsU128 percent = (static_cast<DetailsU128>(used) * 100 + total - 1) / total;   // rounded UP (see the header)
    return int(qMin<DetailsU128>(percent, 100));
}

QThreadPool* previewPool() {
    static QThreadPool* pool = [] { auto* p = new QThreadPool; p->setMaxThreadCount(1); return p; }();
    return pool;
}
QThreadPool* dimensionsPool() {
    static QThreadPool* pool = [] { auto* p = new QThreadPool; p->setMaxThreadCount(1); return p; }();
    return pool;
}

QString formatDate(const QDateTime& when, const QLocale& locale) {
    return explorerShortDateTime(when, locale);
}

QSize imageDimensions(const QString& path) {
    if(path.isEmpty()) return {};
    const QFileInfo info(path);
    if(!info.isFile()) return {};
    // QtSvg parses the WHOLE document to answer size(): a huge SVG (or a .svgz that inflates a thousand-fold) is never measured
    const QString suffix = info.suffix().toLower();
    if(suffix == QLatin1String("svgz") || (suffix == QLatin1String("svg") && info.size() > kMaxSvgBytesForDimensions)) return {};
    QImageReader reader(path);
    if(!reader.canRead()) return {};
    const QByteArray format = reader.format();   // by content: a big SVG under another name is caught here
    if((format == "svg" || format == "svgz") && info.size() > kMaxSvgBytesForDimensions) return {};
    return reader.size();   // header only: no pixel is decoded
}

namespace {
QString localPathOf(const Fm::FilePath& path) {
    if(!path) return {};
    if(path.isNative()) return QString::fromUtf8(path.localPath().get());
    return QString::fromUtf8(path.toString().get());
}

QString typeName(const Fm::FileInfo& fi) {
    if(fi.isDesktopEntry()) return QObject::tr("Atalho");
    const auto& mime = fi.mimeType();
    const QString name = mime ? QString::fromUtf8(mime->name()) : QString();
    const QString desc = mime ? ExplorerLanguage::mimeDescription(name, QString::fromUtf8(mime->desc())) : QString();
    if(!desc.isEmpty() && !fi.isUnknownType() && name != QLatin1String("application/octet-stream") && name != QLatin1String("application/x-zerosize")) return desc;
    // an empty file has no content to sniff: the name decides, as in Windows ("t0-vazio.txt" is still a text document)
    const QMimeType byName = QMimeDatabase().mimeTypeForFile(fi.displayName(), QMimeDatabase::MatchExtension);
    if(byName.isValid() && !byName.isDefault() && !byName.comment().isEmpty()) return byName.comment();
    const QString ext = QFileInfo(fi.displayName()).suffix().toUpper();   // "Arquivo XYZ" / "Arquivo": as the Windows pane
    return ext.isEmpty() ? QObject::tr("Arquivo") : QObject::tr("Arquivo %1").arg(ext);
}

QString selectOneHint() {
    return QObject::tr("Selecione um único arquivo para obter mais informações e compartilhar seu conteúdo de nuvem.");
}

QString itemsText(int n) { return n == 1 ? QObject::tr("1 item") : QObject::tr("%1 itens").arg(n); }

QIcon fileIcon(const Fm::FileInfo& fi) {
    const QIcon app = ExplorerAppIcons::forFile(fi);   // the application of the type, as in the file list
    if(!app.isNull()) return app;
    if(const auto& icon = fi.icon()) return ExplorerFileIcon::fromInfo(icon);
    return QIcon();
}
}  // namespace

Content describeMany(int count) {
    Content c;
    c.kind = Content::Kind::Multiple;
    c.title = QObject::tr("%1 itens selecionados").arg(count);
    c.info = selectOneHint();
    return c;
}

Content describe(const Fm::FileInfoList& selection, const Fm::FilePath& folder, int itemCount, const QLocale& locale) {
    Content c;
    const QString info = selectOneHint();
    if(selection.empty()) {
        c.kind = Content::Kind::Location;
        QString name = folder ? QString::fromUtf8(folder.baseName().get()) : QString();
        if(name.isEmpty() || name == QLatin1String("/")) name = folder ? localPathOf(folder) : QString();
        if(folder && folder.isNative()) {   // a renamed or moved library: the place is titled with its name
            if(const QString library = ExplorerLibraries::titleForFolder(localPathOf(folder)); !library.isEmpty()) name = library;
        }
        const QString uri = folder ? QString::fromUtf8(folder.uri().get()) : QString();
        const QString scheme = uri.section(QLatin1Char(':'), 0, 0);
        QString iconName = QStringLiteral("folder");
        if(scheme == QLatin1String("trash")) { name = QObject::tr("Lixeira"); iconName = QStringLiteral("trash"); }
        else if(scheme == QLatin1String("computer")) { name = QObject::tr("Este Computador"); iconName = QStringLiteral("computer"); }
        else if(scheme == QLatin1String("network")) { name = QObject::tr("Rede"); iconName = QStringLiteral("network"); }
        else if(scheme == QLatin1String("home")) { name = QObject::tr("Início"); iconName = QStringLiteral("home"); }   // the Home page (home:///)
        else if(folder && folder.isNative() && QDir::cleanPath(localPathOf(folder)) == QDir::homePath()) iconName = QStringLiteral("home");
        c.title = QObject::tr("%1 (%2)").arg(name, itemsText(itemCount));
        c.icon = ExplorerIcons::icon(iconName);
        if(uri == QLatin1String("trash:///")) c.icon = ExplorerIcons::trashIcon(itemCount > 0);   // the empty / the full bin, by what the folder lists now
        c.info = info;
        return c;
    }
    if(selection.size() > 1) return describeMany(int(selection.size()));
    const auto& fi = selection.front();
    c.title = fi->displayName();
    c.icon = fileIcon(*fi);
    c.properties = true;
    const Fm::FilePath parent = fi->dirPath() ? fi->dirPath() : fi->path().parent();
    const Row where{QObject::tr("Local do arquivo"), localPathOf(parent)};
    const Row when{QObject::tr("Data de modificação"), fi->mtime() ? formatDate(QDateTime::fromSecsSinceEpoch(qint64(fi->mtime())), locale) : QString()};

    if(fi->isDir()) {
        c.kind = Content::Kind::Folder;
        c.rows = {{QObject::tr("Tipo"), QObject::tr("Pasta de arquivos")}, where, when};
        return c;
    }
    c.kind = Content::Kind::File;
    c.titleIcon = true;
    c.share = true;
    c.rows = {{QObject::tr("Tipo"), explorerTypeTextWithApp(typeName(*fi), ExplorerAppIcons::appNameFor(*fi))}, {QObject::tr("Tamanho"), formatSize(fi->size(), locale)}, where, when};
    if(fi->path().isNative() && fi->isImage()) {
        const QString local = QString::fromUtf8(fi->path().localPath().get());
        c.imagePath = local;   // its "Dimensões" row is added by the pane once a worker thread has read the header
        c.imageMtime = qint64(fi->mtime());
        c.imageSize = qulonglong(fi->size());
    }
    return c;
}

Content describeComputerPage(const ExplorerComputerPage& page, const QLocale& locale) {
    const QStringList ids = page.selectedIds();
    if(ids.isEmpty()) return describe(Fm::FileInfoList(), Fm::FilePath::fromUri("computer:///"), page.itemCount(), locale);
    Content c;
    if(ids.size() > 1) return describeMany(int(ids.size()));
    ExplorerDriveEntry e;
    bool found = false;
    if(page.source()) {
        for(const ExplorerDriveEntry& candidate : page.source()->entries()) {
            if(candidate.id == ids.first()) { e = candidate; found = true; break; }
        }
    }
    if(!found) return describe(Fm::FileInfoList(), Fm::FilePath::fromUri("computer:///"), page.itemCount(), locale);
    c.kind = Content::Kind::Drive;
    c.title = e.name;
    c.icon = ExplorerComputerPage::iconForEntry(e);
    c.properties = e.mounted && e.native && !e.uri.isEmpty();   // the same condition as the tile menu's Properties
    c.rows.append({QObject::tr("Tipo"), e.typeText()});
    if(e.hasCapacity()) {   // the one capacity test of the page (a mounted entry with total 0 / free -1 has none: never "0 bytes")
        const qulonglong total = qulonglong(e.total), freeBytes = qMin(qulonglong(e.free), total);
        // VM: the CD lists Type, Free space, Total size, File system (no "Espaço usado", as its tile has no bar)
        if(e.kind != ExplorerDriveEntry::Optical) c.rows.append({QObject::tr("Espaço usado"), QString::number(usedPercent(total, freeBytes)) + QLatin1Char('%')});
        c.rows.append({QObject::tr("Espaço livre"), formatSize(freeBytes, locale)});
        c.rows.append({QObject::tr("Tamanho total"), formatSize(total, locale)});
    }
    if(!e.fsType.isEmpty()) c.rows.append({QObject::tr("Sistema de arquivos"), e.fsType});
    return c;
}

namespace {
class MarginPin final : public QObject {
public:
    explicit MarginPin(QToolBar* bar) : QObject(bar), bar_(bar) { bar->installEventFilter(this); apply(); }
    void apply() {
        auto* l = bar_->layout();
        if(!l) return;
        // QToolBarLayout applies contentsMargins() transposed on a horizontal bar: "left" is the offset from the top, "top" the offset
        // from the left, "bottom" the bottom. Measured with a probe on Qt 6.8.3 (detailsButtonGeometryMatchesWindows): (6, 8, 14, 5) puts
        // the buttons at x 8, y 6, 4 px above the border row and 12 px from the right edge. The 14 is NOT the wanted 12 plus a guess: the
        // layout shows its right margin 2 px smaller than set (the same 2 px the extension-button gap takes from the free width), and 12
        // was measured to leave 10. The Qt source is not on this machine to cite the line; the test pins the visible 12.
        const QMargins wanted(6, 8, 14, 5);
        if(l->contentsMargins() != wanted) l->setContentsMargins(wanted);
    }
protected:
    bool eventFilter(QObject* watched, QEvent* e) override {
        if(watched != bar_) return false;
        switch(e->type()) {
        case QEvent::LayoutRequest:   // the filter runs BEFORE the layout handles the request: the pass that follows already uses our margins
        case QEvent::Show:
        case QEvent::Polish:
            apply();
            break;
        case QEvent::StyleChange:     // a theme switch: now, and once more after the bar itself has handled the change (no frame with the style's margins)
            apply();
            QTimer::singleShot(0, this, [this] { apply(); });
            break;
        default:
            break;
        }
        return false;
    }
private:
    QToolBar* bar_;
};
}  // namespace

void pinCommandBarMargins(QToolBar* bar) { if(bar) new MarginPin(bar); }

}  // namespace ExplorerDetails

// ===================================================================================================================
// colours/geometry: the VM measurements (docs/fidelity/details-pane.md)
// ===================================================================================================================
namespace {
using ExplorerDetails::kGripWidth;
using ExplorerDetails::kHeroHeight;

struct Palette {
    QColor hero, card, text, secondary, separator, separatorSide, buttonFill, buttonBorder, buttonBottom, buttonHover, buttonPressed, infoBorder;
};
const Palette& paletteFor(bool dark) {
    static const Palette light{QColor(0xf9, 0xf9, 0xf9), QColor(0xff, 0xff, 0xff), QColor(0x1b, 0x1b, 0x1b), QColor(0x61, 0x61, 0x61), QColor(0xf7, 0xf7, 0xf7),
                               QColor(0xff, 0xff, 0xff), QColor(0xff, 0xff, 0xff), QColor(0xf0, 0xf0, 0xf0), QColor(0xd6, 0xd6, 0xd6), QColor(0xf6, 0xf6, 0xf6),
                               QColor(0xee, 0xee, 0xee), QColor(0xf0, 0xf0, 0xf0)};
    static const Palette darkP{QColor(0x22, 0x22, 0x22), QColor(0x19, 0x19, 0x19), QColor(0xff, 0xff, 0xff), QColor(0xcb, 0xcb, 0xcb), QColor(0x2b, 0x2b, 0x2b),
                               QColor(0x20, 0x20, 0x20), QColor(0x27, 0x27, 0x27), QColor(0x2f, 0x2f, 0x2f), QColor(0x29, 0x29, 0x29), QColor(0x32, 0x32, 0x32),
                               QColor(0x2c, 0x2c, 0x2c), QColor(0x29, 0x29, 0x29)};
    return dark ? darkP : light;
}

constexpr int kMargin = 21;          // VM: text, buttons and the information box start 21 px from the content edge and end 21 px before the other
constexpr int kTitleBaseline = 264;  // first title baseline (px below the pane top)
constexpr int kTitleLine = 21;
constexpr int kTitleIconBox = 32, kTitleIconLeft = 19, kTitleTextLeftWithIcon = 61;
constexpr int kButtonTop = 288, kButtonHeight = 29;
constexpr int kRowPitch = 22;
constexpr int kInfoLineHalfPx = 37;  // info line pitch: 18.5 px

QFont paneFont(const QWidget* w, int pixels, QFont::Weight weight = QFont::Normal) {
    QFont f = w->font();
    f.setPixelSize(pixels);
    f.setWeight(weight);
    return f;
}

QStringList wrap(const QString& text, const QFont& font, int width) {
    QStringList lines;
    QTextLayout layout(text, font);
    QTextOption option; option.setWrapMode(QTextOption::WordWrap);
    layout.setTextOption(option);
    layout.beginLayout();
    for(;;) {
        QTextLine line = layout.createLine();
        if(!line.isValid()) break;
        line.setLineWidth(width);
        lines << text.mid(line.textStart(), line.textLength()).trimmed();
    }
    layout.endLayout();
    if(lines.isEmpty()) lines << QString();
    return lines;
}
}  // namespace

// ===================================================================================================================
// the body: paints hero, title, rows, buttons and the information box
// ===================================================================================================================

// One painted string as its own widget: the elided ones carry their whole text as tooltip and declare the elision (text-fit audit).
class CellWidget final : public QWidget, public TextFitProvider {
public:
    explicit CellWidget(QWidget* parent) : QWidget(parent) {}
    void setCell(const QString& text, const QString& full, const QRect& rect, const QFont& font, const QColor& color, bool right, int baseline) {
        text_ = text; full_ = full; color_ = color; right_ = right; baseline_ = baseline;
        setFont(font);
        setGeometry(rect);
        setToolTip(full);
        setAttribute(Qt::WA_TransparentForMouseEvents, full.isEmpty());   // plain text lets the pane's own hover/clicks through
        show();
        update();
    }
    QList<TextFitCell> textFitCells() const override { return {{text_, QRectF(rect()), false, full_, !full_.isEmpty()}}; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setFont(font());
        p.setPen(color_);
        const int x = right_ ? width() - QFontMetrics(font()).horizontalAdvance(text_) : 0;
        p.drawText(QPoint(x, baseline_ - geometry().top()), text_);
    }
private:
    QString text_, full_;
    QColor color_;
    bool right_ = false;
    int baseline_ = 0;
};

class DetailsBody final : public QWidget {
public:
    enum Button { None, Share, Properties };
    struct Cell {
        QString text, full;
        QRect rect;
        QFont font;
        QColor color;
        bool right = false;
        int baseline = -1;   // the text is drawn on this baseline
    };
    struct Layout {
        QList<Cell> cells;
        QRect hero, shareButton, propsButton, infoBox, titleIcon;
        QPoint infoIcon;
        int height = 0;
    };

    explicit DetailsBody(ExplorerDetailsPane* pane) : QWidget(nullptr), pane_(pane) {
        setObjectName(QStringLiteral("explorerDetailsBody"));
        setMouseTracking(true);
        setAttribute(Qt::WA_OpaquePaintEvent);
    }

    Layout layout() const {
        const Palette& pal = paletteFor(ExplorerAnimation::darkMode());
        const auto& c = pane_->content_;
        const int w = width();
        Layout l;
        l.hero = QRect(0, 0, w, kHeroHeight);
        const QFont regular = paneFont(this, 12), semibold = paneFont(this, 12, QFont::DemiBold), titleFont = paneFont(this, 16, QFont::DemiBold), infoFont = paneFont(this, 14);
        const QFontMetrics rm(regular), tm(titleFont), im(infoFont);

        // title
        const int titleLeft = c.titleIcon ? kTitleTextLeftWithIcon : kMargin;
        const int titleWidth = qMax(20, w - kMargin - titleLeft);
        int lastBaseline = kTitleBaseline;
        if(c.titleIcon) l.titleIcon = QRect(kTitleIconLeft, 258 - kTitleIconBox / 2, kTitleIconBox, kTitleIconBox);
        if(c.kind == ExplorerDetails::Content::Kind::File) {   // file names stay on one line and are elided at the end
            const QString shown = tm.elidedText(c.title, Qt::ElideRight, titleWidth);
            Cell t{shown, shown != c.title ? c.title : QString(), QRect(titleLeft, kTitleBaseline - tm.ascent(), titleWidth, tm.height()), titleFont, pal.text};
            t.baseline = kTitleBaseline;
            l.cells << t;
        } else {
            const QStringList lines = wrap(c.title, titleFont, titleWidth);
            for(int i = 0; i < lines.size(); ++i) {
                const int base = kTitleBaseline + i * kTitleLine;
                Cell t{lines[i], QString(), QRect(titleLeft, base - tm.ascent(), titleWidth, tm.height()), titleFont, pal.text};
                t.baseline = base;
                l.cells << t;
                lastBaseline = base;
            }
        }
        const int extraTitle = lastBaseline - kTitleBaseline;
        int bottom = lastBaseline + 20;

        if(c.share) {
            const QString text = QObject::tr("Compartilhar");
            const int bw = 12 + 16 + 8 + rm.horizontalAdvance(text) + 14;
            l.shareButton = QRect(kMargin, kButtonTop + extraTitle, bw, kButtonHeight);
            Cell t{text, QString(), QRect(l.shareButton.left() + 36, l.shareButton.top(), bw - 36 - 6, kButtonHeight), regular, pal.secondary};   // unavailable: dimmed
            t.baseline = l.shareButton.top() + (kButtonHeight + rm.ascent() - rm.descent()) / 2;
            l.cells << t;
            bottom = l.shareButton.bottom() + 1;
        }
        if(!c.rows.isEmpty()) {
            const int headingBase = kButtonTop + extraTitle + (c.share ? kButtonHeight + 45 : 9);
            Cell head{QObject::tr("Detalhes"), QString(), QRect(kMargin, headingBase - rm.ascent(), w - 2 * kMargin, rm.height()), semibold, pal.text};
            head.baseline = headingBase;
            l.cells << head;
            const int labelW = (w - 2 * kMargin - 5) / 3;   // VM: "Local do arqui…" fits, "Data de modif…" does not (84 px at 299)
            const int valueLeft = kMargin + labelW + 10;
            int base = headingBase + 28;
            for(const auto& row : c.rows) {
                const QString label = rm.elidedText(row.label, Qt::ElideRight, labelW);
                Cell lc{label, label != row.label ? row.label : QString(), QRect(kMargin, base - rm.ascent(), labelW, rm.height()), regular, pal.secondary};
                lc.baseline = base;
                l.cells << lc;
                const int valueW = qMax(10, w - kMargin - valueLeft);
                const QString value = rm.elidedText(row.value, Qt::ElideRight, valueW);
                Cell vc{value, value != row.value ? row.value : QString(), QRect(valueLeft, base - rm.ascent(), valueW, rm.height()), regular, pal.secondary, true};
                vc.baseline = base;
                l.cells << vc;
                base += kRowPitch;
            }
            const int lastRow = base - kRowPitch;
            if(c.properties) {
                const QString text = QObject::tr("Propriedades");
                const int bw = 12 + 16 + 8 + rm.horizontalAdvance(text) + 14;
                l.propsButton = QRect(kMargin, lastRow + kRowPitch, bw, kButtonHeight);
                Cell t{text, QString(), QRect(l.propsButton.left() + 36, l.propsButton.top(), bw - 36 - 6, kButtonHeight), regular, pal.text};
                t.baseline = l.propsButton.top() + (kButtonHeight + rm.ascent() - rm.descent()) / 2;
                l.cells << t;
                bottom = l.propsButton.bottom() + 1;
            } else bottom = lastRow + 12;
        }
        if(!c.info.isEmpty()) {
            const int textLeft = 62, pad = 12;
            const int infoW = w - 2 * kMargin;
            const int textW = w - pad - kMargin - textLeft;
            const QStringList lines = wrap(c.info, infoFont, textW);
            const int top = lastBaseline + 20;
            const int boxH = qRound(lines.size() * kInfoLineHalfPx / 2.0) + 27;
            l.infoBox = QRect(kMargin, top, infoW, boxH);
            l.infoIcon = QPoint(kMargin + 13, top + boxH / 2);
            for(int i = 0; i < lines.size(); ++i) {
                const int base = top + 28 + qRound(i * kInfoLineHalfPx / 2.0);
                Cell t{lines[i], QString(), QRect(textLeft, base - im.ascent(), textW, im.height()), infoFont, pal.text};
                t.baseline = base;
                l.cells << t;
            }
            bottom = l.infoBox.bottom() + 1;
        }
        l.height = bottom + 20;
        return l;
    }

    int contentHeight() const { return layout().height; }
    QStringList texts() const { QStringList out; for(const auto& c : layout().cells) out << c.text; return out; }
    // child widgets for the strings (created on demand), laid out from layout(); the rest of the pane is painted here
    void sync() {
        const Layout l = layout();
        while(cells_.size() < l.cells.size()) cells_.append(new CellWidget(this));
        for(int i = 0; i < l.cells.size(); ++i) {
            const Cell& c = l.cells[i];
            cells_[i]->setCell(c.text, c.full, c.rect, c.font, c.color, c.right, c.baseline);
        }
        for(int i = l.cells.size(); i < cells_.size(); ++i) cells_[i]->hide();
    }

    void setHover(Button b) { if(hover_ != b) { hover_ = b; update(); } }

protected:
    void paintEvent(QPaintEvent*) override {
        const Palette& pal = paletteFor(ExplorerAnimation::darkMode());
        const auto& c = pane_->content_;
        const Layout l = layout();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.fillRect(rect(), pal.card);
        p.fillRect(l.hero, pal.hero);
        // hero: the preview of an image, the stack for several items, the large icon otherwise
        const qreal dpr = devicePixelRatioF();
        if(!pane_->preview_.isNull() && !c.imagePath.isEmpty() && pane_->previewKey_.path == c.imagePath) {
            const QSize box(qRound(l.hero.width() * dpr), qRound(l.hero.height() * dpr));
            QImage scaled = pane_->preview_.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            scaled.setDevicePixelRatio(dpr);
            const QSizeF logical = QSizeF(scaled.size()) / dpr;
            p.drawImage(QPointF((l.hero.width() - logical.width()) / 2, (l.hero.height() - logical.height()) / 2), scaled);
        } else if(c.kind == ExplorerDetails::Content::Kind::Multiple) {
            paintStack(p, l.hero);
        } else if(!c.icon.isNull()) {
            c.icon.paint(&p, QRect((l.hero.width() - 96) / 2, (kHeroHeight - 96) / 2, 96, 96));
        }
        if(c.titleIcon && !c.icon.isNull()) c.icon.paint(&p, l.titleIcon);
        if(!l.shareButton.isNull()) paintButton(p, l.shareButton, pal, QStringLiteral("share"), false, hover_ == Share, pressed_ == Share);
        if(!l.propsButton.isNull()) paintButton(p, l.propsButton, pal, QStringLiteral("properties"), true, hover_ == Properties, pressed_ == Properties);
        if(!l.infoBox.isNull()) {
            p.setPen(QPen(pal.infoBorder, 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(l.infoBox).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
            p.setPen(Qt::NoPen);
            p.setBrush(pal.secondary);
            p.drawEllipse(QPointF(l.infoIcon.x() + 7.5, l.infoIcon.y() + 0.5), 7.5, 7.5);
            p.setBrush(pal.card);
            p.drawEllipse(QPointF(l.infoIcon.x() + 7.5, l.infoIcon.y() - 3.5), 1.1, 1.1);
            p.drawRoundedRect(QRectF(l.infoIcon.x() + 6.6, l.infoIcon.y() - 1, 1.8, 6.2), 0.5, 0.5);
        }
    }

    void mouseMoveEvent(QMouseEvent* e) override { setHover(buttonAt(e->position().toPoint())); }
    void leaveEvent(QEvent*) override { setHover(None); pressed_ = None; update(); }
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button() == Qt::LeftButton) { pressed_ = buttonAt(e->position().toPoint()); update(); }
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        const Button b = buttonAt(e->position().toPoint());
        const Button was = pressed_;
        pressed_ = None;
        update();
        if(e->button() == Qt::LeftButton && b == Properties && was == Properties) Q_EMIT pane_->propertiesRequested();
        // "Compartilhar": this build has no sharing back end (the toolbar one is disabled too), nothing happens
    }
    bool event(QEvent* e) override {
        if(e->type() == QEvent::ToolTip) {
            const auto* he = static_cast<QHelpEvent*>(e);
            const Layout l = layout();
            QString tip;
            if(l.shareButton.contains(he->pos())) tip = QObject::tr("Compartilhar (indisponível nesta versão)");
            if(tip.isEmpty()) QToolTip::hideText(); else QToolTip::showText(he->globalPos(), tip, this);
            return true;
        }
        return QWidget::event(e);
    }

private:
    Button buttonAt(const QPoint& pos) const {
        const Layout l = layout();
        if(l.shareButton.contains(pos)) return Share;
        if(l.propsButton.contains(pos)) return Properties;
        return None;
    }
    void paintButton(QPainter& p, const QRect& r, const Palette& pal, const QString& icon, bool enabled, bool hover, bool pressed) const {
        QColor fill = pal.buttonFill;
        if(enabled && pressed) fill = pal.buttonPressed; else if(enabled && hover) fill = pal.buttonHover;
        p.setPen(Qt::NoPen);
        p.setBrush(pal.buttonBottom);                     // bottom edge colour shows below the fill (VM: 214 / 41)
        p.drawRoundedRect(QRectF(r), 4, 4);
        p.setBrush(pal.buttonBorder);
        p.drawRoundedRect(QRectF(r).adjusted(0, 0, 0, -1), 4, 4);
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -2), 3, 3);
        const QIcon glyph = ExplorerIcons::icon(icon);
        glyph.paint(&p, QRect(r.left() + 12, r.top() + (r.height() - 16) / 2, 16, 16), Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
    }
    static void paintStack(QPainter& p, const QRect& hero) {
        const int cw = 66, ch = 84, step = 6;
        const int left = (hero.width() - (cw + 2 * step)) / 2, top = (hero.height() - (ch + 2 * step)) / 2;
        for(int i = 0; i < 3; ++i) {   // back card (up, right) first, the front one (down, left) last
            const QRectF card(left + (2 - i) * step, top + i * step, cw, ch);
            QLinearGradient g(card.topLeft(), card.bottomRight());
            g.setColorAt(0, QColor(0x5c, 0xe6, 0xff)); g.setColorAt(1, QColor(0x17, 0x90, 0xe0));
            p.setPen(Qt::NoPen); p.setBrush(g);
            p.drawRoundedRect(card, 6, 6);
        }
    }

    ExplorerDetailsPane* pane_;
    QList<CellWidget*> cells_;
    Button hover_ = None, pressed_ = None;
};

// the 3 px separator: dragging it resizes the pane
class DetailsGrip final : public QWidget {
public:
    explicit DetailsGrip(ExplorerDetailsPane* pane) : QWidget(pane), pane_(pane) {
        setObjectName(QStringLiteral("explorerDetailsGrip"));
        setFixedWidth(kGripWidth);
        setCursor(Qt::SizeHorCursor);
        setAttribute(Qt::WA_OpaquePaintEvent);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        const Palette& pal = paletteFor(ExplorerAnimation::darkMode());
        QPainter p(this);
        p.fillRect(rect(), pal.separatorSide);
        // the line is 1 logical px (whole physical pixels: 1 at DPR 1, 2 at 1,5 and 2) in the middle of the grip
        const qreal dpr = devicePixelRatioF();
        const int physWidth = qRound(width() * dpr), lineWidth = qMax(1, qRound(dpr));
        p.fillRect(QRectF((physWidth - lineWidth) / 2 / dpr, 0, lineWidth / dpr, height()), pal.separator);
    }
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button() != Qt::LeftButton) return;
        dragging_ = true; startX_ = e->globalPosition().x(); startWidth_ = pane_->paneWidth();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if(dragging_) pane_->setPaneWidth(startWidth_ + int(startX_ - e->globalPosition().x()));
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if(e->button() == Qt::LeftButton) dragging_ = false;
    }
private:
    ExplorerDetailsPane* pane_;
    bool dragging_ = false;
    qreal startX_ = 0;
    int startWidth_ = 0;
};

// ===================================================================================================================
// the pane
// ===================================================================================================================
ExplorerDetailsPane::ExplorerDetailsPane(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("explorerDetailsPane"));
    setAccessibleName(tr("Painel de detalhes"));
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    grip_ = new DetailsGrip(this);
    row->addWidget(grip_);
    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(QStringLiteral("explorerDetailsScroll"));
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll_->setWidgetResizable(false);
    body_ = new DetailsBody(this);
    scroll_->setWidget(body_);
    scroll_->viewport()->installEventFilter(this);
    ExplorerScroll::Area::watch(scroll_, {{}, {}, true});
    row->addWidget(scroll_, 1);
    setFixedWidth(paneWidth_);
    hide();
    if(parent) parent->installEventFilter(this);   // the window's width bounds the pane
    // the title of a folder that is a library carries the library's name
    connect(ExplorerLibraries::instance(), &ExplorerLibraries::changed, this, [this] { scheduleRefresh(); });
}

ExplorerDetailsPane::~ExplorerDetailsPane() { cancelPreview(); }

int ExplorerDetailsPane::maximumPaneWidth() const {
    const QWidget* w = window();
    const int total = w ? w->width() : 1100;
    // the places pane stays as it is; the file list keeps at least ExplorerDetails::kMinListWidth
    int left = 0;
    if(w) if(auto* split = w->findChild<QSplitter*>(QStringLiteral("splitter"))) if(split->count() > 0 && split->widget(0)->isVisible()) left = split->widget(0)->width() + split->handleWidth();
    return qMax(int(ExplorerDetails::kMinWidth), total - left - ExplorerDetails::kMinListWidth);
}

void ExplorerDetailsPane::setPaneWidth(int width) {
    const int wanted = qBound(int(ExplorerDetails::kMinWidth), width, maximumPaneWidth());
    const bool changed = wanted != desiredWidth_;
    desiredWidth_ = wanted;
    clampToWindow();
    if(changed) Q_EMIT paneWidthChanged(wanted);
}

void ExplorerDetailsPane::restorePaneWidth(int width) {
    desiredWidth_ = qMax(int(ExplorerDetails::kMinWidth), width);   // not limited by the window: it is not at its final size yet
    clampToWindow();
}

// The shown width is the wanted one limited by the window as it is NOW: a smaller window squeezes the pane, a larger one gives it back.
void ExplorerDetailsPane::clampToWindow() {
    const int shown = qBound(int(ExplorerDetails::kMinWidth), desiredWidth_, maximumPaneWidth());
    if(shown == paneWidth_) return;
    paneWidth_ = shown;
    setFixedWidth(shown);
}

void ExplorerDetailsPane::setPaneVisible(bool visible) {
    if(visible == !isHidden()) return;
    setVisible(visible);
    if(visible) refresh();
    Q_EMIT paneVisibleChanged(visible);
}

void ExplorerDetailsPane::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    cancelPreview();          // nobody sees the picture: stop loading it (shown again, it is asked for again)
    pendingKey_ = ImageKey();
}

void ExplorerDetailsPane::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    clampToWindow();
    QTimer::singleShot(0, this, [this] { refresh(); });
}

void ExplorerDetailsPane::changeEvent(QEvent* e) {
    QWidget::changeEvent(e);
    if(e->type() == QEvent::PaletteChange || e->type() == QEvent::FontChange || e->type() == QEvent::ApplicationPaletteChange) { body_->sync(); body_->update(); grip_->update(); }
}

bool ExplorerDetailsPane::eventFilter(QObject* watched, QEvent* event) {
    if(event->type() == QEvent::Resize) {
        if(watched == parentWidget()) QTimer::singleShot(0, this, [this] { clampToWindow(); });
        else if(watched == scroll_->viewport()) QTimer::singleShot(0, this, [this] { relayoutBody(); });
    }
    return QWidget::eventFilter(watched, event);
}

void ExplorerDetailsPane::relayoutBody() {
    const int w = scroll_->viewport()->width();
    body_->resize(w, qMax(scroll_->viewport()->height(), body_->contentHeight()));
    body_->sync();
    body_->update();
}

QStringList ExplorerDetailsPane::paintedTexts() const { return body_->texts(); }

void ExplorerDetailsPane::setPage(TabPage* page) {
    QAbstractItemModel* model = nullptr;
    QItemSelectionModel* selection = nullptr;
    if(page && page->folderView() && page->folderView()->childView()) {
        model = page->folderView()->childView()->model();
        selection = page->folderView()->childView()->selectionModel();
    }
    ExplorerComputerPage* computer = page && page->isComputerPage() ? page->computerPage() : nullptr;
    if(page != page_ || model != model_ || selection != selection_ || computer != computer_) connectPage(page);
    scheduleRefresh();
}

void ExplorerDetailsPane::connectPage(TabPage* page) {
    if(model_) disconnect(model_, nullptr, this, nullptr);
    if(selection_) disconnect(selection_, nullptr, this, nullptr);
    if(computer_) disconnect(computer_, nullptr, this, nullptr);
    page_ = page;
    model_ = nullptr;
    selection_ = nullptr;
    computer_ = page && page->isComputerPage() ? page->computerPage() : nullptr;
    // This PC: the tiles' selection / filter / list changes (the hidden libfm view behind it has neither)
    if(computer_) connect(computer_, &ExplorerComputerPage::statusChanged, this, [this] { scheduleRefresh(); });
    if(!page || !page->folderView() || !page->folderView()->childView()) return;
    auto* view = page->folderView()->childView();
    model_ = view->model();
    selection_ = view->selectionModel();
    const auto poke = [this] { scheduleRefresh(); };
    if(selection_) connect(selection_, &QItemSelectionModel::selectionChanged, this, poke);
    if(model_) {
        // a folder that keeps changing (loading, thumbnails, sizes) fires dataChanged for rows nobody is looking at: only the selected ones matter
        connect(model_, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex& topLeft, const QModelIndex& bottomRight) {
            if(touchesSelection(topLeft, bottomRight)) scheduleRefresh();
        });
        connect(model_, &QAbstractItemModel::rowsInserted, this, poke);
        connect(model_, &QAbstractItemModel::rowsRemoved, this, poke);
        connect(model_, &QAbstractItemModel::modelReset, this, poke);
        connect(model_, &QAbstractItemModel::layoutChanged, this, poke);
    }
}

void ExplorerDetailsPane::scheduleRefresh() {
    if(refreshQueued_ || isHidden()) return;   // a hidden pane costs nothing; showing it refreshes
    refreshQueued_ = true;
    QTimer::singleShot(0, this, [this] { refreshQueued_ = false; refresh(); });
}

// Number of selected rows without building the FileInfo list: the ranges of the selection model, merged (the model can hold overlapping
// ranges while a rubber band is being dragged), counting those that cover column 0 (rows in the list view, column-0 cells in the icon view).
int ExplorerDetailsPane::selectionCount() const {
    if(!selection_) return 0;
    QList<QPair<int, int>> spans;
    for(const QItemSelectionRange& range : selection_->selection()) {
        if(range.parent().isValid() || range.left() > 0 || range.right() < 0) continue;
        spans.append({range.top(), range.bottom()});
    }
    std::sort(spans.begin(), spans.end());
    int count = 0, reached = -1;
    for(const auto& span : std::as_const(spans)) {
        const int from = qMax(span.first, reached + 1);
        if(span.second >= from) count += span.second - from + 1;
        reached = qMax(reached, span.second);
    }
    return count;
}

bool ExplorerDetailsPane::touchesSelection(const QModelIndex& topLeft, const QModelIndex& bottomRight) const {
    if(!selection_ || !topLeft.isValid() || !bottomRight.isValid()) return true;   // unknown range: be safe
    const int top = qMin(topLeft.row(), bottomRight.row()), bottom = qMax(topLeft.row(), bottomRight.row());
    for(const QItemSelectionRange& range : selection_->selection())
        if(range.parent() == topLeft.parent() && range.top() <= bottom && range.bottom() >= top) return true;
    return false;
}

void ExplorerDetailsPane::cancelPreview() {
    ++previewSerial_;   // whatever still arrives belongs to a picture nobody asked for
    if(!previewCancel_) return;
    g_cancellable_cancel(previewCancel_.get());   // not through the job: it may already be gone (autoDelete) in its worker thread
    previewCancel_.reset();
    ++previewCancelled_;
}

void ExplorerDetailsPane::startPreview(const ImageKey& key, const Fm::FileInfoList& file) {
    cancelPreview();
    if(previewKey_.path != key.path) preview_ = QImage();   // another picture: never show the old one meanwhile (the same path keeps its old version until the new one is ready)
    pendingKey_ = key;
    const quint64 serial = previewSerial_;
    auto* job = new Fm::ThumbnailJob(file, 512, false);
    job->setAutoDelete(true);
    previewCancel_ = job->cancellable();
    ++previewStarted_;
    connect(job, &Fm::ThumbnailJob::thumbnailLoaded, this, [this, serial, key](const std::shared_ptr<const Fm::FileInfo>&, int, QImage image) {
        if(serial != previewSerial_) return;
        previewCancel_.reset();   // finished: nothing left to cancel
        if(image.isNull()) return;   // unreadable: the icon stays, and the same picture is not retried on every refresh
        preview_ = image; previewKey_ = key; pendingKey_ = ImageKey();
        body_->update();
    }, Qt::QueuedConnection);
    ExplorerDetails::previewPool()->start(job);
}

namespace {
// Lives for the whole application in the GUI thread: the workers post their result through it instead of touching the pane directly.
QObject* resultRelay() {
    static QObject* relay = new QObject(qApp);
    return relay;
}
}  // namespace

void ExplorerDetailsPane::startDimensions(const ImageKey& key) {
    dimsPendingKey_ = key;
    ++dimensionsStarted_;
    QPointer<ExplorerDetailsPane> self(this);
    QObject* relay = resultRelay();
    auto* task = QRunnable::create([self, relay, key] {
        const QSize size = ExplorerDetails::imageDimensions(key.path);   // blocking I/O, off the GUI thread
        QMetaObject::invokeMethod(relay, [self, key, size] { if(self) self->onDimensions(key, size); }, Qt::QueuedConnection);
    });
    task->setAutoDelete(true);
    ExplorerDetails::dimensionsPool()->start(task);
}

void ExplorerDetailsPane::onDimensions(const ImageKey& key, const QSize& size) {
    if(key != dimsPendingKey_) return;   // the selection moved on while the header was read
    dimsPendingKey_ = ImageKey();
    dimsKey_ = key;
    dims_ = size;
    if(key == keyOf(content_)) { addDimensionsRow(content_); relayoutBody(); }
}

// "Dimensões" goes after the rows describe() built, once the header has been read (and again after every refresh of the same picture).
void ExplorerDetailsPane::addDimensionsRow(ExplorerDetails::Content& content) const {
    if(dimsKey_.isNull() || !dims_.isValid() || dimsKey_ != keyOf(content)) return;
    const QString label = QObject::tr("Dimensões");
    for(const auto& row : std::as_const(content.rows)) if(row.label == label) return;
    content.rows.append({label, QStringLiteral("%1 x %2").arg(dims_.width()).arg(dims_.height())});
}

void ExplorerDetailsPane::refresh() {
    ++refreshCount_;
    Fm::FileInfoList selected;
    Fm::FilePath folder;
    int count = 0, selectedCount = 0;
    if(page_ && !computer_) {
        selectedCount = selectionCount();
        if(selectedCount == 1) selected = page_->selectedFiles();   // one item is all the pane describes: never the list of a big selection
        folder = page_->path();
        if(model_) count = model_->rowCount();
    }
    const auto locale = ExplorerDetails::paneLocale();
    auto next = computer_ ? ExplorerDetails::describeComputerPage(*computer_, locale)
                      : selectedCount > 1 ? ExplorerDetails::describeMany(selectedCount)
                                          : ExplorerDetails::describe(selected, folder, count, locale);
    const ImageKey key = keyOf(next);
    addDimensionsRow(next);
    // nothing to show differently and no job to (re)start: a refresh caused by a change of the same item costs next to nothing
    const bool jobsInPlace = key.isNull() || ((key == previewKey_ || key == pendingKey_) && (key == dimsKey_ || key == dimsPendingKey_));
    if(jobsInPlace && next == content_) return;
    content_ = next;
    if(key.isNull()) {
        cancelPreview();
        preview_ = QImage(); previewKey_ = ImageKey(); pendingKey_ = ImageKey();
        dimsKey_ = ImageKey(); dimsPendingKey_ = ImageKey(); dims_ = QSize();
    } else {
        // the same picture (same path, mtime and size) never starts a second job, whether the first one is still running or done
        if(key != previewKey_ && key != pendingKey_) startPreview(key, selected);
        if(key != dimsKey_ && key != dimsPendingKey_) startDimensions(key);
    }
    relayoutBody();
}

}  // namespace PCManFM

// ===================================================================================================================
// MainWindow wiring (declared in mainwindow.h; kept here so the shared files only get one call)
// ===================================================================================================================
namespace PCManFM {

void MainWindow::setupExplorerDetails() {
    if(detailsPane_) return;
    Settings& settings = static_cast<Application*>(qApp)->settings();
    detailsPane_ = new ExplorerDetailsPane(centralWidget());
    // the pane sits to the right of the places/list splitter, full height of the content area
    ui.verticalLayout->removeWidget(ui.splitter);
    auto* row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(ui.splitter, 1);
    row->addWidget(detailsPane_, 0);
    ui.verticalLayout->insertLayout(0, row, 1);
    detailsPane_->restorePaneWidth(settings.detailsPaneWidth());   // the window is not at its final size yet: keep the saved value whole

    ExplorerDetails::pinCommandBarMargins(explorerCommands_);
    QAction* action = explorerDetails_;
    action->setEnabled(true);
    action->setCheckable(true);
    action->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+P")));
    action->setShortcutContext(Qt::WindowShortcut);
    action->setToolTip(tr("Mostrar ou ocultar o painel de detalhes."));
    addAction(action);   // the shortcut works with the focus anywhere in the window
    connect(action, &QAction::toggled, detailsPane_, [this](bool on) {
        Settings& s = static_cast<Application*>(qApp)->settings();
        detailsPane_->setPaneVisible(on);
        s.setDetailsPaneVisible(on);
        if(on) detailsPane_->setPage(currentPage());
    });
    connect(detailsPane_, &ExplorerDetailsPane::paneVisibleChanged, action, [action](bool on) { QSignalBlocker b(action); action->setChecked(on); });
    connect(detailsPane_, &ExplorerDetailsPane::paneWidthChanged, this, [](int width) { static_cast<Application*>(qApp)->settings().setDetailsPaneWidth(width); });
    connect(detailsPane_, &ExplorerDetailsPane::propertiesRequested, this, [this] {
        if(auto* page = currentPage(); page && page->isComputerPage()) {   // a drive tile: the page's own Properties (the libfm view behind it is empty)
            auto* computer = page->computerPage();
            const QStringList ids = computer->selectedIds();
            if(ids.size() == 1 && computer->source() && computer->showProperties) {
                for(const ExplorerDriveEntry& e : computer->source()->entries()) {
                    if(e.id == ids.first() && e.mounted && e.native && !e.uri.isEmpty()) { computer->showProperties(e.uri); break; }
                }
            }
        }
        else if(auto* page = currentPage(); page && !page->selectedFiles().empty()) on_actionFileProperties_triggered();
        else on_actionFolderProperties_triggered();
    });
    if(settings.detailsPaneVisible()) action->setChecked(true);
    if(auto* b = qobject_cast<QToolButton*>(explorerCommands_->widgetForAction(action))) b->setToolTip(action->toolTip());
}

}  // namespace PCManFM
