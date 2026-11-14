// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 "nav" front: navigation pane (libfm PlacesView restyled as the Windows 11 tree) and status bar helpers.
#include "explorerstyle_nav.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/placesview.h>
#include <libfm-qt6/placesmodel.h>
#include <libfm-qt6/placesmodelitem.h>
#include <QApplication>
#include <QHelpEvent>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QSplitter>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QToolTip>
#include <QTimer>
#include <QTreeView>
#include <QDir>

namespace PCManFM {

namespace {

constexpr int kRoleKey = Qt::UserRole + 100;     // semantic icon role we attach to items we create/rename
constexpr int kPinnedKey = Qt::UserRole + 101;   // bool: show the pin glyph
constexpr int kIconLeft = 36;                    // measured: icon box starts at x=37 in the crop (pane at x=1)
constexpr int kTextLeft = 55;                    // measured: label ink starts at x~56 in the crop
constexpr int kLabelRightPad = 4;
constexpr int kPinWidth = 18;

QString trNav(const char* s) { return QCoreApplication::translate("PCManFM::ExplorerNav", s); }

// Windows 11 light values measured on the reference (A10); dark are our own legible counterparts (UNMEASURED).
const ExplorerNavTokens kLight{
    QColor(0xff, 0xff, 0xff), QColor(0xe5, 0xf3, 0xff), QColor(0xcc, 0xe8, 0xff), QColor(0xd9, 0xd9, 0xd9),
    QColor(0xd6, 0xd6, 0xd6), QColor(0xf7, 0xf7, 0xf7), QColor(0x1b, 0x1b, 0x1b), QColor(0x55, 0x55, 0x55),
    QColor(0xf0, 0xf0, 0xf0), QColor(0x85, 0x85, 0x85), QColor(0xe5, 0xf3, 0xfb), QColor(0x00, 0x78, 0xd4),
    QColor(0xf0, 0xf0, 0xf0), QColor(0xf7, 0xf7, 0xf7)};
const ExplorerNavTokens kDark{                  // UNMEASURED
    QColor(0x27, 0x27, 0x27), QColor(0x33, 0x33, 0x33), QColor(0x1d, 0x4e, 0x7a), QColor(0x3a, 0x3a, 0x3a),
    QColor(0x45, 0x45, 0x45), QColor(0x2e, 0x2e, 0x2e), QColor(0xf0, 0xf0, 0xf0), QColor(0xc0, 0xc0, 0xc0),
    QColor(0x2b, 0x2b, 0x2b), QColor(0x7d, 0x7d, 0x7d), QColor(0x1d, 0x4e, 0x7a), QColor(0x60, 0xcd, 0xff),
    QColor(0x38, 0x38, 0x38), QColor(0x2e, 0x2e, 0x2e)};

Fm::PlacesModelItem* placesItem(const QModelIndex& proxyIndex) {
    auto* proxy = qobject_cast<QSortFilterProxyModel*>(const_cast<QAbstractItemModel*>(proxyIndex.model()));
    if(!proxy) return nullptr;
    auto* src = qobject_cast<QStandardItemModel*>(proxy->sourceModel());
    if(!src) return nullptr;
    QStandardItem* item = src->itemFromIndex(proxy->mapToSource(proxyIndex));
    if(!item || item->type() < Fm::PlacesModelItem::Places) return nullptr;
    return static_cast<Fm::PlacesModelItem*>(item);
}

QString semanticRole(const QModelIndex& index) {
    Fm::PlacesModelItem* item = placesItem(index);
    if(!item) return {};
    const QString key = item->data(kRoleKey).toString();
    if(!key.isEmpty()) return key;
    switch(item->type()) {
    case Fm::PlacesModelItem::Volume:
    case Fm::PlacesModelItem::Mount: return QStringLiteral("drive");
    case Fm::PlacesModelItem::Bookmark: return QStringLiteral("folder");
    default: return QStringLiteral("folder");
    }
}

class NavDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    static bool isRoot(const QModelIndex& i) { return !i.parent().isValid(); }
    static bool startsGroup(const QModelIndex& i) { return i.data(kRoleKey).toString() == QLatin1String("computer"); }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        if(isRoot(index)) return QSize(0, 0);                       // "Locais/Dispositivos/Favoritos" headers take no pixels
        const int h = kExplorerNavItemHeight + (startsGroup(index) ? kExplorerNavDividerExtra : 0);
        return QSize(option.rect.width(), h);
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        if(isRoot(index)) return;
        const ExplorerNavTokens& t = explorerNavTokens(ExplorerAnimation::darkMode());
        QRect row = option.rect;
        if(startsGroup(index)) {
            p->fillRect(row.left() + 10, row.top() + kExplorerNavDividerExtra / 2, 121, 1, t.divider);
            row.setTop(row.bottom() + 1 - kExplorerNavItemHeight);
        }
        const bool selected = option.state & QStyle::State_Selected;
        const bool hover = option.state & QStyle::State_MouseOver;
        const QWidget* w = option.widget;
        const bool focused = w && w->hasFocus() && w->window()->isActiveWindow();
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        if(selected || hover) {
            const QColor fill = selected ? (focused ? t.selectedFocus : t.selectedBlur) : t.hover;
            p->setPen(Qt::NoPen); p->setBrush(fill);
            p->drawRoundedRect(QRectF(row.adjusted(3, 0, -2, 0)), 4, 4);
        }
        p->setRenderHint(QPainter::Antialiasing, false);
        const QString role = semanticRole(index);
        const QIcon icon = ExplorerIcons::icon(role);
        const QRect iconRect(kIconLeft, row.top() + (kExplorerNavItemHeight - kExplorerNavIconSize) / 2, kExplorerNavIconSize, kExplorerNavIconSize);
        if(!icon.isNull()) icon.paint(p, iconRect, Qt::AlignCenter, QIcon::Normal);
        const bool pinned = index.data(kPinnedKey).toBool();
        const int right = row.right() - kLabelRightPad - (pinned ? kPinWidth : 0);
        const QRect textRect(kTextLeft, row.top(), qMax(0, right - kTextLeft + 1), kExplorerNavItemHeight);
        p->setPen(t.text);
        p->setFont(option.font);
        p->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, option.fontMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textRect.width()));
        if(pinned) drawPin(p, QPoint(row.right() - 10, row.top() + kExplorerNavItemHeight / 2), t.glyph);
        p->restore();
    }

    bool helpEvent(QHelpEvent* event, QAbstractItemView* view, const QStyleOptionViewItem& option, const QModelIndex& index) override {
        // No duplicate tooltip: the label is the tooltip, shown only when it is elided.
        if(event->type() == QEvent::ToolTip && index.isValid() && !isRoot(index)) {
            const QString text = index.data(Qt::DisplayRole).toString();
            const bool pinned = index.data(kPinnedKey).toBool();
            const int avail = view->viewport()->width() - kLabelRightPad - (pinned ? kPinWidth : 0) - kTextLeft;
            if(option.fontMetrics.horizontalAdvance(text) > avail) QToolTip::showText(event->globalPos(), text, view);
            else QToolTip::hideText();
            return true;
        }
        return QStyledItemDelegate::helpEvent(event, view, option, index);
    }

private:
    // Small pin glyph (UNMEASURED shape: the Windows one is a pushpin tilted 45 degrees).
    static void drawPin(QPainter* p, QPoint c, const QColor& colour) {
        p->save(); p->setRenderHint(QPainter::Antialiasing, true);
        p->translate(c); p->rotate(45);
        p->setPen(Qt::NoPen); p->setBrush(colour);
        p->drawRoundedRect(QRectF(-2.5, -6, 5, 7), 1, 1);       // head
        p->drawRect(QRectF(-4, 0.5, 8, 1.5));                    // flange
        p->drawRect(QRectF(-0.5, 2, 1, 4.5));                    // needle
        p->restore();
    }
};

struct Pinned { QStandardPaths::StandardLocation loc; const char* role; const char* label; };

void installItems(Fm::PlacesModel* model) {
    QStandardItem* root = model->item(0);
    if(!root) return;
    // rename the stock items to the Windows names, tag them with their icon role
    for(int i = 0; i < root->rowCount(); ++i) {
        auto* item = static_cast<Fm::PlacesModelItem*>(root->child(i, 0));
        if(!item || item->data(kRoleKey).isValid()) continue;
        const QString uri = item->path() ? QString::fromUtf8(item->path().toString().get()) : QString();
        const QString local = item->path() && item->path().isNative() ? QString::fromUtf8(item->path().localPath().get()) : QString();
        if(i == 0) { item->setText(trNav("Início")); item->setData(QStringLiteral("home"), kRoleKey); }
        else if(uri == QLatin1String("trash:///")) { item->setText(trNav("Lixeira")); item->setData(QStringLiteral("trash"), kRoleKey); }
        else if(uri == QLatin1String("computer:///")) { item->setText(trNav("Este Computador")); item->setData(QStringLiteral("computer"), kRoleKey); }
        else if(uri == QLatin1String("network:///")) { item->setText(trNav("Rede")); item->setData(QStringLiteral("network"), kRoleKey); }
        else if(uri.startsWith(QLatin1String("menu:"))) { item->setData(QStringLiteral("hidden"), kRoleKey); }
        else if(!local.isEmpty() && local == QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)) {
            item->setText(trNav("Área de Trabalho")); item->setData(QStringLiteral("desktop"), kRoleKey); item->setData(true, kPinnedKey);
        }
    }
    // pinned XDG folders (only those that exist and are not the home itself), right after "Início"
    static const Pinned pins[] = {
        {QStandardPaths::DownloadLocation, "downloads", "Downloads"}, {QStandardPaths::DocumentsLocation, "documents", "Documentos"},
        {QStandardPaths::PicturesLocation, "pictures", "Imagens"}, {QStandardPaths::MusicLocation, "music", "Músicas"},
        {QStandardPaths::MoviesLocation, "videos", "Vídeos"}};
    const QString home = QDir::homePath();
    int at = 1;
    for(const Pinned& pin : pins) {
        const QString dir = QStandardPaths::writableLocation(pin.loc);
        if(dir.isEmpty() || dir == home || !QDir(dir).exists()) continue;
        bool have = false;
        for(int i = 0; i < root->rowCount(); ++i) {
            QStandardItem* it = root->child(i, 0);
            if(it && it->data(kRoleKey).toString() == QLatin1String(pin.role)) { have = true; break; }
        }
        if(have) { ++at; continue; }
        auto* item = new Fm::PlacesModelItem(QIcon(), trNav(pin.label), Fm::FilePath::fromLocalPath(dir.toLocal8Bit().constData()));
        item->setData(QString::fromLatin1(pin.role), kRoleKey); item->setData(true, kPinnedKey);
        root->insertRow(at++, item);
    }
    // the desktop is pinned after the XDG folders
    for(int i = 0; i < root->rowCount(); ++i) {
        QStandardItem* it = root->child(i, 0);
        if(it && it->data(kRoleKey).toString() == QLatin1String("desktop") && i != at && at < root->rowCount()) {
            const QList<QStandardItem*> row = root->takeRow(i);
            root->insertRow(at, row);
            break;
        }
    }
}

void refreshView(QTreeView* view) {
    if(!view) return;
    QAbstractItemModel* m = view->model();
    for(int r = 0; r < m->rowCount(); ++r) {
        const QModelIndex root = m->index(r, 0);
        for(int c = 0; c < m->rowCount(root); ++c) {
            const QModelIndex idx = m->index(c, 0, root);
            view->setRowHidden(c, root, idx.data(kRoleKey).toString() == QLatin1String("hidden"));
        }
    }
    view->setColumnHidden(1, true);     // eject column: "Ejetar" stays in the context menu (Windows has no button here)
}

void styleView(QTreeView* view, bool dark) {
    view->setIndentation(0);
    view->setRootIsDecorated(false);
    view->setIconSize(QSize(kExplorerNavIconSize, kExplorerNavIconSize));
    view->setMouseTracking(true);
    view->setFrameShape(QFrame::NoFrame);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setStyleSheet(explorerNavStyleSheet(dark));
}

} // namespace

const ExplorerNavTokens& explorerNavTokens(bool dark) { return dark ? kDark : kLight; }

QString explorerNavStyleSheet(bool dark) {
    const ExplorerNavTokens& t = explorerNavTokens(dark);
    return QStringLiteral(
        "QTreeView { background:%1; border:0; outline:0; }\n"
        "QTreeView::item { min-height:0; padding:0; border:0; }\n"
        "QScrollBar:vertical { background:%2; width:16px; margin:0; border:0; }\n"
        "QScrollBar::handle:vertical { background:%3; min-height:24px; margin:0 7px; border-radius:1px; }\n"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; width:0; border:0; background:none; }\n"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background:%2; }\n"
        "QStatusBar { background:%1; border:0; min-height:%4px; max-height:%4px; }\n"
        "QStatusBar::item { border:0; }\n")
        .arg(t.background.name(), t.scrollTrack.name(), t.scrollThumb.name()).arg(kExplorerStatusBarHeight);
}

void setupExplorerNav(Fm::SidePane* pane, QSplitter* splitter) {
    if(!pane) return;
    if(auto* places = qobject_cast<Fm::PlacesView*>(pane->view())) {
        if(auto model = Fm::PlacesModel::globalInstance()) installItems(model.get());
        places->setItemDelegateForColumn(0, new NavDelegate(places));
        styleView(places, ExplorerAnimation::darkMode());
        refreshView(places);
        QPointer<QTreeView> guard(places);
        auto* timer = new QTimer(places); timer->setSingleShot(true); timer->setInterval(0);
        QObject::connect(timer, &QTimer::timeout, places, [guard] { refreshView(guard); });
        for(auto sig : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved}) {
            QObject::connect(places->model(), sig, timer, [timer] { timer->start(); });
        }
        QObject::connect(places->model(), &QAbstractItemModel::layoutChanged, timer, [timer] { timer->start(); });
    } else if(auto* tree = qobject_cast<QTreeView*>(pane->view())) {
        styleView(tree, ExplorerAnimation::darkMode());   // directory-tree mode keeps the libfm delegate, only the pane look changes
    }
    if(splitter) {
        splitter->setStyleSheet(QStringLiteral("QSplitter::handle { background:%1; width:1px; }")
                                    .arg(explorerNavTokens(ExplorerAnimation::darkMode()).splitter.name()));
        // the width is applied once the splitter has its real geometry (the saved "SplitterPos" of upstream is ignored)
        QPointer<QSplitter> sp(splitter);
        QTimer::singleShot(0, splitter, [sp] {
            if(!sp) return;
            const int total = sp->width() - sp->handleWidth();
            sp->setStretchFactor(0, 0); sp->setStretchFactor(1, 1);
            if(total > kExplorerNavPaneWidth) sp->setSizes({kExplorerNavPaneWidth, total - kExplorerNavPaneWidth});
        });
    }
}

void applyExplorerNavStyle(Fm::SidePane* pane, QWidget* statusBar, bool dark) {
    if(pane) if(auto* tree = qobject_cast<QTreeView*>(pane->view())) { tree->setStyleSheet(explorerNavStyleSheet(dark)); tree->viewport()->update(); }
    if(statusBar) { statusBar->setStyleSheet(explorerNavStyleSheet(dark)); statusBar->update(); }
}

QString explorerStatusTotalText(int items) {
    if(items == 1) return trNav("1 item");
    return trNav("%1 itens").arg(QLocale().toString(items));
}

QString explorerStatusSelectionText(int selected, qint64 bytes, bool sizeKnown) {
    if(selected <= 0) return {};
    QString text = selected == 1 ? trNav("1 item selecionado") : trNav("%1 itens selecionados").arg(QLocale().toString(selected));
    if(sizeKnown) text += QStringLiteral("  ") + explorerFormatSize(bytes);
    return text;
}

QString explorerFormatSize(qint64 bytes) {
    // Windows shows three significant digits with binary units: 90,0 KB / 1,50 MB / 130 KB; below 1 KB "512 bytes".
    if(bytes < 1024) return trNav("%1 bytes").arg(QLocale().toString(bytes));
    static const char* units[] = {"KB", "MB", "GB", "TB"};
    double v = bytes / 1024.0; int u = 0;
    while(v >= 1000.0 && u < 3) { v /= 1024.0; ++u; }
    const int decimals = v < 10.0 ? 2 : (v < 100.0 ? 1 : 0);
    return QLocale().toString(v, 'f', decimals) + QLatin1Char(' ') + QLatin1String(units[u]);
}

} // namespace PCManFM
