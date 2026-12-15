// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerchooser.h"
#include "explorerlanguage.h"
#include "explorertextfit.h"
#include "explorersafetext.h"

#include <QApplication>
#include <QCoreApplication>
#include "explorerfiledialog.h"
#include <QEventLoop>
#include <QFileInfo>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QStyledItemDelegate>
#include <libfm-qt6/core/iconinfo.h>
#include <libfm-qt6/core/gioptrs.h>
#include <gio/gdesktopappinfo.h>
#include <QDir>
#include <QFileInfo>
#include <algorithm>

namespace {

struct Palette {
    QColor body, footer, border, text, textDim, selected, hover, bar, link, fill, fillBorder, fillHover, fillPressed, disabledText;
    QColor primary, primaryText, primaryHover, primaryPressed, focus;
};

Palette paletteOf(bool dark) {
    Palette p;
    if(dark) {   // MEASURED (M-G): body, footer, border, selected row, accent bar, link, button fill/border; the rest INFERRED
        p.body = QColor(0x32, 0x32, 0x32);       p.footer = QColor(0x2b, 0x2b, 0x2b);   p.border = QColor(0x3b, 0x3b, 0x3b);
        p.text = QColor(0xff, 0xff, 0xff);       p.textDim = QColor(0xc5, 0xc5, 0xc5);
        p.selected = QColor(0x3b, 0x3b, 0x3b);   p.hover = QColor(0x3a, 0x3a, 0x3a);    p.bar = QColor(0x4c, 0xc2, 0xff);
        p.link = QColor(0x99, 0xeb, 0xff);
        p.fill = QColor(0x37, 0x37, 0x37);       p.fillBorder = QColor(0x3f, 0x3f, 0x3f);
        p.fillHover = QColor(0x3d, 0x3d, 0x3d);  p.fillPressed = QColor(0x2f, 0x2f, 0x2f);
        p.disabledText = QColor(0x8f, 0x8f, 0x8f);
        p.primary = QColor(0x4c, 0xc2, 0xff);    p.primaryText = QColor(0, 0, 0);
        p.primaryHover = QColor(0x47, 0xb1, 0xe8); p.primaryPressed = QColor(0x42, 0xa1, 0xd2);
        p.focus = QColor(0xff, 0xff, 0xff);
    } else {
        p.body = QColor(0xfd, 0xfd, 0xfd);       p.footer = QColor(0xfc, 0xfc, 0xfc);   p.border = QColor(0xae, 0xae, 0xae);
        p.text = QColor(0x1b, 0x1b, 0x1b);       p.textDim = QColor(0x5b, 0x5b, 0x5b);
        p.selected = QColor(0xf7, 0xf7, 0xf7);   p.hover = QColor(0xf3, 0xf3, 0xf3);    p.bar = QColor(0x00, 0x67, 0xc0);
        p.link = QColor(0x00, 0x3e, 0x92);
        p.fill = QColor(0xfe, 0xfe, 0xfe);       p.fillBorder = QColor(0xed, 0xed, 0xed);
        p.fillHover = QColor(0xf6, 0xf6, 0xf6);  p.fillPressed = QColor(0xf0, 0xf0, 0xf0);
        p.disabledText = QColor(0x8c, 0x8c, 0x8c);
        p.primary = QColor(0x00, 0x67, 0xc0);    p.primaryText = QColor(0xff, 0xff, 0xff);
        p.primaryHover = QColor(0x19, 0x75, 0xc5); p.primaryPressed = QColor(0x31, 0x83, 0xca);
        p.focus = QColor(0x00, 0x00, 0x00);
    }
    return p;
}

// A row of the list: icon 32 px at x + 14, name at x + 56, the chosen row on a plate with a 3 x 16 accent bar.
class RowDelegate final : public QStyledItemDelegate {
public:
    RowDelegate(const Palette* p, QObject* parent) : QStyledItemDelegate(parent), p_(p) {}
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override { return QSize(option.rect.width(), ExplorerAppChooser::kRowHeight); }
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect row = option.rect;
        const QRectF plate = QRectF(row).adjusted(0, 2, 0, -2);
        const bool selected = option.state & QStyle::State_Selected;
        if(selected || (option.state & QStyle::State_MouseOver)) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(selected ? p_->selected : p_->hover);
            painter->drawRoundedRect(plate, 4, 4);
        }
        if(selected) {
            painter->setBrush(p_->bar);
            painter->drawRoundedRect(QRectF(plate.left() + 1, plate.center().y() - 8, 3, 16), 1.5, 1.5);
        }
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        if(!icon.isNull()) icon.paint(painter, QRect(row.left() + 14, row.center().y() - 16 + 1, 32, 32));
        painter->setPen(p_->text);
        painter->setFont(option.font);
        const QRect textRect(row.left() + 56, row.top(), row.width() - 56 - 8, row.height());
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                          QFontMetrics(option.font).elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideMiddle, textRect.width()));
        painter->restore();
    }
private:
    const Palette* p_;
};

// The list's own palette outlives the delegate: one per dialog, owned by the dialog (a QObject child holding it).
struct PaletteHolder : QObject {
    explicit PaletteHolder(bool dark, QObject* parent) : QObject(parent), p(paletteOf(dark)) {}
    Palette p;
};

constexpr int kTextX = 24;           // heading / links (frame x 25 less the 1 px border)
constexpr int kHeadingTop = 27;      // client y of the heading (frame y 28)
constexpr int kHeadingGap = 16;      // heading -> first row
constexpr int kListX = 12;           // rows are 422 px wide, 13 px from each side
constexpr int kLinkFromList = 22;    // list bottom -> top of the first link box (text at +7)
constexpr int kLinkPitch = 40;
constexpr int kLinkH = 28;
constexpr int kBodyToFooter = 26;
constexpr int kFooterH = 59;         // rows 576..634 of the VM frame (border row included)
constexpr int kButtonTop = 13;       // footer top -> button top
constexpr int kButtonW = 195, kButtonH = 32;

}  // namespace

ExplorerDialogTheme ExplorerAppChooser::chooserTheme(bool dark) {
    ExplorerDialogTheme t = ExplorerDialogTheme::of(dark);
    const Palette p = paletteOf(dark);
    t.body = p.body;
    t.titleBar = p.body;
    t.footer = p.footer;
    t.footerSeparator = dark ? QColor(Qt::transparent) : QColor(0xe5, 0xe5, 0xe5);
    t.border = p.border;
    t.titleText = p.text;
    return t;
}

ExplorerAppChooser::ExplorerAppChooser(QWidget* parent, const QString& heading, Mode mode, bool dark)
    : ExplorerFramedDialog(parent, heading, chooserTheme(dark), /*titleStrip=*/false), mode_(mode), dark_(dark) {
    setObjectName(QStringLiteral("explorerAppChooser"));
    setAttribute(Qt::WA_DeleteOnClose, false);
    setCloseOnDeactivate(true);
    chrome()->setFooter(kFooterH - 1);
    auto* holder = new PaletteHolder(dark, this);
    QWidget* c = client();

    heading_ = new QLabel(heading, c);
    heading_->setObjectName(QStringLiteral("chooserHeading"));
    heading_->setWordWrap(true);
    heading_->setTextFormat(Qt::PlainText);
    heading_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    heading_->setAccessibleName(heading);

    list_ = new QListWidget(c);
    list_->setObjectName(QStringLiteral("chooserList"));
    list_->setItemDelegate(new RowDelegate(&holder->p, list_));
    list_->setFrameShape(QFrame::NoFrame);
    list_->setUniformItemSizes(true);
    list_->setMouseTracking(true);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setTextElideMode(Qt::ElideMiddle);
    list_->setAccessibleName(tr("Aplicativos"));
    list_->viewport()->setAutoFillBackground(false);

    empty_ = new QLabel(tr("Nenhum aplicativo instalado declara suporte a este tipo de arquivo."), c);
    empty_->setObjectName(QStringLiteral("chooserEmpty"));
    empty_->setWordWrap(true);
    empty_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    empty_->hide();

    more_ = new QPushButton(tr("Mostrar mais aplicativos"), c);
    more_->setObjectName(QStringLiteral("chooserMore"));
    browse_ = new QPushButton(tr("Escolha um aplicativo no seu PC"), c);
    browse_->setObjectName(QStringLiteral("chooserBrowse"));
    for(QPushButton* b : {more_, browse_}) {
        b->setFlat(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::StrongFocus);
    }
    more_->hide();
    browse_->hide();

    if(mode_ == Mode::AlwaysOrOnce) {
        always_ = new QPushButton(tr("Sempre"), c);
        always_->setObjectName(QStringLiteral("chooserAlways"));
    }
    if(mode_ == Mode::SetDefault) {
        setDefault_ = new QPushButton(tr("Definir padrão"), c);
        setDefault_->setObjectName(QStringLiteral("chooserSetDefault"));
    } else {
        once_ = new QPushButton(tr("Só uma vez"), c);
        once_->setObjectName(QStringLiteral("chooserOnce"));
    }
    for(QPushButton* b : {always_, once_, setDefault_})
        if(b) { b->setFixedSize(kButtonW, kButtonH); b->setEnabled(false); b->setAutoDefault(false); b->setDefault(false); }

    if(always_) connect(always_, &QPushButton::clicked, this, [this] { finish(Choice::Always); });
    if(once_) connect(once_, &QPushButton::clicked, this, [this] { finish(Choice::Once); });
    if(setDefault_) connect(setDefault_, &QPushButton::clicked, this, [this] { finish(Choice::SetDefault); });
    connect(list_, &QListWidget::currentRowChanged, this, [this] { updateButtons(); });
    connect(list_, &QListWidget::itemSelectionChanged, this, [this] { updateButtons(); });
    // Double click / Enter on a row: the harmless answer (this once, or "set default" where that is the only button).
    connect(list_, &QListWidget::itemActivated, this, [this](QListWidgetItem*) {
        if(selectedIndex() < 0) return;
        finish(mode_ == Mode::SetDefault ? Choice::SetDefault : Choice::Once);
    });
    connect(more_, &QPushButton::clicked, this, [this] {
        if(!moreProvider_) return;
        const QList<Entry> extra = moreProvider_();
        moreProvider_ = nullptr;   // one expansion: everything installed is listed now
        appended(extra, -1);
    });
    connect(browse_, &QPushButton::clicked, this, [this] {
        if(!browseProvider_) return;
        const Entry e = browseProvider_();
        if(e.name.isEmpty()) return;
        appended({e}, list_->count());
    });
    list_->installEventFilter(this);
    applyStyle();
    relayout();
    list_->setFocus();
}

bool ExplorerAppChooser::eventFilter(QObject* watched, QEvent* event) {
    // Nothing is chosen when the window opens (the buttons are disabled): the first arrow key chooses the first / last row instead of the
    // list's own "current but not selected" row, which made Down land on the second application.
    if(watched == list_ && event->type() == QEvent::KeyPress && list_->count() > 0 && selectedIndex() < 0) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if(key == Qt::Key_Down || key == Qt::Key_Up) {
            selectIndex(key == Qt::Key_Down ? 0 : list_->count() - 1);
            return true;
        }
    }
    return ExplorerFramedDialog::eventFilter(watched, event);
}

void ExplorerAppChooser::applyStyle() {
    const Palette p = paletteOf(dark_);
    QFont headingFont = font();
    headingFont.setPixelSize(18);   // Segoe UI Semibold 14 pt = 18.7 px (M-G); Selawik runs taller and wider, so 18 px keeps the two measured lines inside 48 px
    headingFont.setWeight(QFont::DemiBold);
    heading_->setFont(headingFont);
    const auto rgb = [](const QColor& c) { return c.name(QColor::HexRgb); };
    // Every colour is declared here, per object name: the main window's `QWidget { color: ... }` cascades into a window that is its child and would
    // otherwise win over the palette (the lesson of the message boxes, docs/fidelity/message-boxes.md 7b).
    const QString css = QStringLiteral(
        "QDialog#explorerAppChooser { background: %1; }"
        "QLabel#chooserHeading { color: %2; background: transparent; }"
        "QLabel#chooserEmpty { color: %2; background: transparent; }"
        "QListWidget#chooserList { background: transparent; border: 0; outline: 0; color: %2; }"
        "QListWidget#chooserList QScrollBar:vertical { background: transparent; width: 8px; margin: 2px 0; }"
        "QListWidget#chooserList QScrollBar::handle:vertical { background: %14; min-height: 24px; border-radius: 3px; }"
        "QListWidget#chooserList QScrollBar::add-line, QListWidget#chooserList QScrollBar::sub-line { height: 0; }"
        "QPushButton#chooserMore, QPushButton#chooserBrowse { background: transparent; color: %3; border: 0; text-align: left; padding: 0; }"
        "QPushButton#chooserMore:hover, QPushButton#chooserBrowse:hover { text-decoration: underline; }"
        "QPushButton#chooserMore:focus, QPushButton#chooserBrowse:focus { border-bottom: 1px solid %13; }"
        "QPushButton#chooserOnce, QPushButton#chooserSetDefault, QPushButton#chooserAlways { background: %4; color: %2; border: 1px solid %5; border-radius: 4px; padding: 0; }"
        "QPushButton#chooserOnce:hover, QPushButton#chooserSetDefault:hover { background: %6; }"
        "QPushButton#chooserOnce:pressed, QPushButton#chooserSetDefault:pressed { background: %7; }"
        "QPushButton#chooserOnce:focus, QPushButton#chooserSetDefault:focus, QPushButton#chooserAlways:focus { border: 2px solid %13; }"
        "QPushButton#chooserAlways:enabled { background: %9; color: %10; border: 1px solid %9; }"
        "QPushButton#chooserAlways:enabled:hover { background: %11; border-color: %11; }"
        "QPushButton#chooserAlways:enabled:pressed { background: %12; border-color: %12; }"
        "QPushButton#chooserOnce:disabled, QPushButton#chooserSetDefault:disabled, QPushButton#chooserAlways:disabled { background: %4; color: %8; border: 1px solid %5; }")
        .arg(rgb(p.body), rgb(p.text), rgb(p.link), rgb(p.fill), rgb(p.fillBorder), rgb(p.fillHover), rgb(p.fillPressed), rgb(p.disabledText))
        .arg(rgb(p.primary), rgb(p.primaryText), rgb(p.primaryHover), rgb(p.primaryPressed), rgb(p.focus), rgb(dark_ ? QColor(0x6b, 0x6b, 0x6b) : QColor(0xc2, 0xc2, 0xc2)));
    setStyleSheet(css);
}

void ExplorerAppChooser::setApps(const QList<Entry>& apps) {
    list_->clear();
    for(const Entry& e : apps) {
        auto* item = new QListWidgetItem(e.name, list_);
        item->setIcon(e.icon);
        item->setToolTip(e.toolTip.isEmpty() ? e.name : e.toolTip);
        item->setData(PCManFM::kTextFitElidableRole, true);
        item->setSizeHint(QSize(ExplorerAppChooser::kWidth - 26, kRowHeight));
    }
    relayout();
}

int ExplorerAppChooser::appCount() const { return list_->count(); }

void ExplorerAppChooser::setMoreProvider(std::function<QList<Entry>()> more) {
    moreProvider_ = std::move(more);
    relayout();
}

void ExplorerAppChooser::setBrowseProvider(std::function<Entry()> browse) {
    browseProvider_ = std::move(browse);
    relayout();
}

int ExplorerAppChooser::selectedIndex() const { return list_->currentItem() && list_->currentItem()->isSelected() ? list_->currentRow() : -1; }

void ExplorerAppChooser::selectIndex(int index) {
    if(index < 0 || index >= list_->count()) { list_->clearSelection(); list_->setCurrentRow(-1); return; }
    list_->setCurrentRow(index);
    list_->item(index)->setSelected(true);
    list_->scrollToItem(list_->item(index));
}

void ExplorerAppChooser::appended(const QList<Entry>& entries, int selectRow) {
    for(const Entry& e : entries) {
        auto* item = new QListWidgetItem(e.name, list_);
        item->setIcon(e.icon);
        item->setToolTip(e.toolTip.isEmpty() ? e.name : e.toolTip);
        item->setData(PCManFM::kTextFitElidableRole, true);
        item->setSizeHint(QSize(ExplorerAppChooser::kWidth - 26, kRowHeight));
    }
    relayout();
    if(selectRow >= 0) selectIndex(selectRow < list_->count() ? selectRow : list_->count() - 1);
}

void ExplorerAppChooser::updateButtons() {
    const bool chosen = selectedIndex() >= 0;
    for(QPushButton* b : {always_, once_, setDefault_}) if(b) b->setEnabled(chosen && !(associationLocked_ && b != once_));
}

void ExplorerAppChooser::setAssociationNote(const QString& tip, bool locked) {
    associationLocked_ = locked;
    for(QPushButton* b : {always_, setDefault_}) if(b) b->setToolTip(tip);
    updateButtons();
}

void ExplorerAppChooser::finish(Choice choice) {
    if(selectedIndex() < 0) return;
    if(associationLocked_ && choice != Choice::Once) return;   // a double click / Enter in "Definir padrão" mode must not record it either
    choice_ = choice;
    accept();
}

void ExplorerAppChooser::relayout() {
    const int innerW = kWidth - 2;
    const int textW = innerW - 2 * kTextX;
    // heading: two lines at least (the measured window), more when the text needs them
    const QFontMetrics hm(heading_->font());
    const int needed = hm.boundingRect(0, 0, textW, 10000, Qt::TextWordWrap, heading_->text()).height();
    headingHeight_ = std::max(48, needed + 2);
    heading_->setGeometry(kTextX, kHeadingTop, textW, headingHeight_);
    const int listTop = kHeadingTop + headingHeight_ + kHeadingGap;
    const int rows = std::clamp(list_->count(), 2, 5);
    const int listH = rows * kRowHeight;
    list_->setGeometry(kListX, listTop, innerW - 2 * kListX, listH);
    const bool none = list_->count() == 0;
    empty_->setVisible(none);
    empty_->setGeometry(kTextX, listTop + 4, textW, listH - 8);
    // links
    const bool hasMore = bool(moreProvider_);
    const bool hasBrowse = bool(browseProvider_);
    int y = listTop + listH + kLinkFromList;
    more_->setVisible(hasMore);
    browse_->setVisible(hasBrowse);
    if(hasMore) { more_->setGeometry(kTextX, y, textW, kLinkH); y += kLinkPitch; }
    if(hasBrowse) { browse_->setGeometry(kTextX, y, textW, kLinkH); y += kLinkPitch; }
    const int linksEnd = (hasMore || hasBrowse) ? y - kLinkPitch + kLinkH : listTop + listH;
    const int footerTop = linksEnd + kBodyToFooter;               // client coordinates
    const int frameH = footerTop + 1 + kFooterH;                  // + the border row above the client
    // Width/height are the visible frame minus the 1 px borders.
    setClientSize(QSize(innerW, frameH - 2));
    const int by = footerTop + kButtonTop;
    // w29: a translated caption wider than the reference 195 px ("Establecer como predeterminada", "Использовать по умолчанию") widens the button
    // (text + 6 px of padding each side + the border), keeping its right edge at the 24 px margin.
    for(QPushButton* b : {always_, once_, setDefault_}) {
        if(b) b->setFixedSize(qMax(kButtonW, b->fontMetrics().horizontalAdvance(b->text()) + 2 * 8 + 2), kButtonH);
    }
    const QPushButton* rightButton = once_ ? once_ : setDefault_;
    const int right = innerW - 23 - (rightButton ? rightButton->width() : kButtonW);   // x of the right-hand button (24 px margin)
    if(always_) always_->move(25, by);
    if(once_) once_->move(right, by);
    if(setDefault_) setDefault_->move(right, by);
    // Visible frame 448 x 371 with two rows and both links.
    chrome()->setFooter(kFooterH - 1);
    for(QWidget* w : {static_cast<QWidget*>(heading_), static_cast<QWidget*>(list_), static_cast<QWidget*>(empty_)}) w->raise();
}

// ============================================================================================================================
// GIO side
// ============================================================================================================================
namespace ExplorerChooser {

namespace {
AppPtr wrap(GAppInfo* app, bool transferFull) {
    if(!app) return {};
    if(!transferFull) g_object_ref(app);
    return AppPtr(app, [](GAppInfo* a) { if(a) g_object_unref(a); });
}
QString idOf(GAppInfo* app) {
    const char* id = g_app_info_get_id(app);
    return id ? QString::fromUtf8(id) : QString();
}
ExplorerAppChooser::Entry entryOf(GAppInfo* app) {
    ExplorerAppChooser::Entry e;
    e.name = PCManFM::ExplorerLanguage::appName(app);
    if(GIcon* gicon = g_app_info_get_icon(app)) e.icon = Fm::IconInfo::fromGIcon(gicon)->qicon();
    if(e.icon.isNull()) e.icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
    e.toolTip = e.name;   // text-fit contract: an elided name is declared by a tooltip that is exactly the full name
    return e;
}
}  // namespace

bool isGenericMime(const QString& mimeName) {
    return mimeName == QLatin1String("application/octet-stream") || mimeName.startsWith(QLatin1String("inode/"));
}

QString mimeDescription(const QString& mimeName) {
    if(mimeName.isEmpty()) return QString();
    char* desc = g_content_type_get_description(mimeName.toUtf8().constData());
    const QString text = PCManFM::ExplorerLanguage::mimeDescription(mimeName, desc ? QString::fromUtf8(desc) : QString());
    g_free(desc);
    return text.isEmpty() ? mimeName : text;
}

QString headingFor(ExplorerAppChooser::Mode mode, const QString& extension, bool multiple, const QString& typeDescription) {
    const QString dotted = extension.isEmpty() ? QString() : QStringLiteral(".") + extension;
    if(mode == ExplorerAppChooser::Mode::SetDefault && !typeDescription.isEmpty())
        return QCoreApplication::translate("ExplorerAppChooser", "Selecione um aplicativo padrão para arquivos do tipo %1").arg(ExplorerSafeText::safeName(typeDescription));
    if(mode == ExplorerAppChooser::Mode::SetDefault)
        return dotted.isEmpty() ? QCoreApplication::translate("ExplorerAppChooser", "Selecione um aplicativo padrão para este tipo de arquivo")
                                : QCoreApplication::translate("ExplorerAppChooser", "Selecione um aplicativo padrão para arquivos %1").arg(dotted);
    if(multiple) return QCoreApplication::translate("ExplorerAppChooser", "Selecione um aplicativo para abrir estes arquivos");
    return dotted.isEmpty() ? QCoreApplication::translate("ExplorerAppChooser", "Selecione um aplicativo para abrir este arquivo")
                            : QCoreApplication::translate("ExplorerAppChooser", "Selecione um aplicativo para abrir este %1 arquivo").arg(dotted);
}

// GIO maps a MIME type to applications through the mimeinfo.cache index of each applications/ folder (written by update-desktop-database,
// usually by a package's install script). A .desktop file put by hand in a folder that has no index, or one added after the index was
// written, is invisible to g_app_info_get_all_for_type() (GLib 2.80: measured, also when mimeapps.list names it the default; `gio mime`
// does not list it either), so "Abrir com" offered only "Outros aplicativos". Those folders, and only those, are read here: their files'
// own MimeType= key (a supertype counts, as in GIO). Normal case (every folder indexed and current): two stat() per data folder.
QList<AppPtr> unindexedAppsForType(const QString& mimeName) {
    QList<AppPtr> out;
    if(mimeName.isEmpty()) return out;
    const QByteArray type = mimeName.toUtf8();
    QStringList dataDirs{QString::fromUtf8(g_get_user_data_dir())};
    for(const char* const* d = g_get_system_data_dirs(); d && *d; ++d) dataDirs << QString::fromUtf8(*d);
    QSet<QString> seenIds;
    for(const QString& data : std::as_const(dataDirs)) {
        const QString apps = data + QStringLiteral("/applications");
        const QFileInfo folder(apps);
        if(!folder.isDir()) continue;
        const QFileInfo index(apps + QStringLiteral("/mimeinfo.cache"));
        // an index written by update-desktop-database is renamed into place after the scan: give the folder's own mtime a second of slack
        if(index.exists() && index.lastModified().addSecs(1) >= folder.lastModified()) continue;
        const QStringList files = QDir(apps).entryList({QStringLiteral("*.desktop")}, QDir::Files | QDir::Readable, QDir::Name);
        for(const QString& file : files) {
            if(seenIds.contains(file)) continue;   // the folder earlier in the search order wins, as in GIO
            seenIds.insert(file);
            // by desktop id: GIO answers with the file it would use for that id (Hidden=, NoDisplay=, TryExec= and a missing Exec program refused)
            GDesktopAppInfo* info = g_desktop_app_info_new(file.toUtf8().constData());
            if(!info) continue;
            AppPtr app = wrap(G_APP_INFO(info), true);
            if(!g_app_info_should_show(app.get())) continue;
            bool declares = false;
            for(const char* const* t = g_app_info_get_supported_types(app.get()); t && *t && !declares; ++t) {
                declares = g_content_type_is_a(type.constData(), *t);
            }
            if(declares) out.push_back(app);
        }
    }
    return out;
}

QList<AppPtr> appsForType(const QString& mimeName) {
    QList<AppPtr> out;
    if(mimeName.isEmpty()) return out;
    QSet<QString> seen;
    GList* all = g_app_info_get_all_for_type(mimeName.toUtf8().constData());
    for(GList* l = all; l; l = l->next) {
        auto* app = G_APP_INFO(l->data);
        if(!g_app_info_should_show(app)) continue;
        const QString id = idOf(app);
        if(!id.isEmpty() && seen.contains(id)) continue;
        seen.insert(id);
        out.push_back(wrap(app, false));
    }
    g_list_free_full(all, g_object_unref);
    for(const AppPtr& app : unindexedAppsForType(mimeName)) {
        const QString id = idOf(app.get());
        if(id.isEmpty() || seen.contains(id)) continue;
        seen.insert(id);
        out.push_back(app);
    }
    return out;
}

QList<AppPtr> otherApps(const QString&, const QList<AppPtr>& already) {
    QSet<QString> seen;
    for(const AppPtr& a : already) seen.insert(idOf(a.get()));
    QList<AppPtr> out;
    GList* all = g_app_info_get_all();
    for(GList* l = all; l; l = l->next) {
        auto* app = G_APP_INFO(l->data);
        if(!g_app_info_should_show(app)) continue;
        const QString id = idOf(app);
        if(id.isEmpty() || seen.contains(id)) continue;
        seen.insert(id);
        out.push_back(wrap(app, false));
    }
    g_list_free_full(all, g_object_unref);
    std::sort(out.begin(), out.end(), [](const AppPtr& a, const AppPtr& b) {
        return QString::fromUtf8(g_app_info_get_display_name(a.get())).localeAwareCompare(QString::fromUtf8(g_app_info_get_display_name(b.get()))) < 0;
    });
    return out;
}

AppPtr appFromExecutable(const QString& path) {
    if(path.isEmpty()) return {};
    gchar* quoted = g_shell_quote(path.toLocal8Bit().constData());
    const QByteArray cmd = QByteArray(quoted) + " %F";
    g_free(quoted);
    GError* err = nullptr;
    GAppInfo* app = g_app_info_create_from_commandline(cmd.constData(), nullptr, G_APP_INFO_CREATE_NONE, &err);
    if(err) g_error_free(err);
    return wrap(app, true);
}

Result choose(QWidget* parent, const QString& mimeName, const QString& extension, ExplorerAppChooser::Mode mode, bool multiple) {
    using Mode = ExplorerAppChooser::Mode;
    if(mimeName.isEmpty() && mode == Mode::AlwaysOrOnce) mode = Mode::OnceOnly;
    QList<AppPtr> apps = appsForType(mimeName);
    const bool dark = ExplorerDialogTheme::paletteIsDark();
    const QString typeText = mimeDescription(mimeName);
    const bool generic = isGenericMime(mimeName);
    // Not modal for the application (the flyout dismisses on a click outside, and Qt discards the clicks on a window blocked by a modal dialog before
    // any filter or activation change sees them: docs/fidelity/dialog-dismiss.md) but synchronous for the caller: show() + a local event loop that
    // ends when the dialog finishes. On the heap behind a QPointer: the parent (Properties, a main window) owns it and may be destroyed meanwhile.
    auto* created = new ExplorerAppChooser(parent, headingFor(mode, ExplorerSafeText::safeName(extension), multiple, typeText), mode, dark);
    QPointer<ExplorerAppChooser> dlg(created);
    if(!mimeName.isEmpty()) {
        dlg->setAssociationNote(generic ? QCoreApplication::translate("ExplorerAppChooser", "Este arquivo é de um tipo genérico (%1): escolher um aplicativo padrão mudaria o aplicativo de todos os arquivos desse tipo. Use \"Só uma vez\".").arg(typeText)
                                        : QCoreApplication::translate("ExplorerAppChooser", "Vale para todos os arquivos do tipo %1").arg(typeText),
                                generic);
    }
    QList<ExplorerAppChooser::Entry> entries;
    for(const AppPtr& a : apps) entries.push_back(entryOf(a.get()));
    dlg->setApps(entries);
    dlg->setMoreProvider([&]() -> QList<ExplorerAppChooser::Entry> {
        const QList<AppPtr> more = otherApps(mimeName, apps);
        QList<ExplorerAppChooser::Entry> out;
        for(const AppPtr& a : more) { apps.push_back(a); out.push_back(entryOf(a.get())); }
        return out;
    });
    dlg->setBrowseProvider([&apps, dlg]() -> ExplorerAppChooser::Entry {
        // A file picker child of the chooser keeps it open (it does not count as losing the focus). Not the native one: a portal window is not ours.
        // (a static with the chooser as PARENT: a widget child of the chooser, whose focus-loss rule walks the parent chain)
        if(!dlg) return {};
        const QString executable = ExplorerFileDialog::getOpenFileName(dlg.data(), QCoreApplication::translate("ExplorerAppChooser", "Escolher um aplicativo"), QStringLiteral("/usr/bin"),
                                                                       QString(), nullptr, QFileDialog::DontUseNativeDialog);
        if(executable.isEmpty()) return {};
        const AppPtr app = appFromExecutable(executable);
        if(!app) return {};
        apps.push_back(app);
        return entryOf(app.get());
    });
    Result r;
    {
        QEventLoop loop;
        QObject::connect(dlg.data(), &QDialog::finished, &loop, &QEventLoop::quit);
        QObject::connect(dlg.data(), &QObject::destroyed, &loop, &QEventLoop::quit);   // the parent went away with it: nothing will finish it
        dlg->setWindowModality(Qt::NonModal);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
        loop.exec();
    }
    if(!dlg) return r;   // destroyed with its parent: nothing was chosen
    struct Deleter { QPointer<ExplorerAppChooser>& d; ~Deleter() { delete d.data(); } } deleter{dlg};
    if(dlg->result() != QDialog::Accepted) return r;
    const int index = dlg->selectedIndex();
    if(index < 0 || index >= apps.size()) return r;
    r.app = apps.at(index);
    const auto choice = dlg->choice();
    if((choice == ExplorerAppChooser::Choice::Always || choice == ExplorerAppChooser::Choice::SetDefault) && !mimeName.isEmpty() && !generic) {
        GError* err = nullptr;
        if(g_app_info_set_as_default_for_type(r.app.get(), mimeName.toUtf8().constData(), &err)) r.remembered = true;
        else {
            r.error = err ? QString::fromUtf8(err->message) : QCoreApplication::translate("ExplorerAppChooser", "Não foi possível definir o aplicativo padrão.");
            if(err) g_error_free(err);
        }
    }
    return r;
}

}  // namespace ExplorerChooser
