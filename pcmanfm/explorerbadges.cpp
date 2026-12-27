// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerbadges.h"
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/folderitemdelegate.h>
#include <libfm-qt6/foldermodel.h>
#include <QAbstractItemView>
#include <QIconEngine>
#include <QListView>
#include <QPainter>
#include <QPointer>

namespace {

// The delegate keeps its mark icons private and offers no setter. libfm is not patched for this: an explicit instantiation may name a private member
// (the usual access rules do not apply to its arguments), which hands us the two members to replace. A renamed member stops the build.
template<class Tag, QIcon Fm::FolderItemDelegate::*Member> struct Expose {
    friend QIcon Fm::FolderItemDelegate::*delegateIcon(Tag) { return Member; }
};
struct LinkMember { friend QIcon Fm::FolderItemDelegate::*delegateIcon(LinkMember); };
struct WarningMember { friend QIcon Fm::FolderItemDelegate::*delegateIcon(WarningMember); };
template struct Expose<LinkMember, &Fm::FolderItemDelegate::symlinkIcon_>;
template struct Expose<WarningMember, &Fm::FolderItemDelegate::untrustedIcon_>;

// The delegate's own icon, painted in another quadrant of the icon box than the one the delegate hands over.
class CornerMark final : public QIconEngine {
public:
    enum class Kind { Link, Warning };
    CornerMark(const QIcon& art, QAbstractItemView* view, Kind kind): art_(art), view_(view), kind_(kind) {}
    QIconEngine* clone() const override { return new CornerMark(*this); }
    QString key() const override { return QStringLiteral("explorer-corner-mark"); }
    bool isNull() override { return art_.isNull(); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return art_.pixmap(size, mode, state); }
    void paint(QPainter* painter, const QRect& quadrant, QIcon::Mode mode, QIcon::State state) override {
        art_.paint(painter, quadrant.translated(0, shift(quadrant)), Qt::AlignCenter, mode, state);
    }

private:
    int shift(const QRect& quadrant) const {
        const int box = view_ ? view_->iconSize().height() : 2 * quadrant.height();
        // the delegate hands over the top left quadrant for the link and the bottom left one for the warning
        if(kind_ == Kind::Link) return box - quadrant.height();
        return isLinkAt(quadrant.center()) ? -(box / 2) : 0;
    }
    bool isLinkAt(const QPoint& point) const {
        if(!view_) return false;
        const auto* list = qobject_cast<const QListView*>(view_.data());
        const QModelIndex index = list ? list->QListView::indexAt(point) : view_->indexAt(point);   // the whole cell, not libfm's hit area
        const auto file = index.data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>();
        return file && file->isSymlink();
    }
    QIcon art_;
    QPointer<QAbstractItemView> view_;
    Kind kind_;
};

}   // namespace

void PCManFM::explorerPlaceLinkBadge(QAbstractItemView* view) {
    if(!view) return;
    auto* delegate = qobject_cast<Fm::FolderItemDelegate*>(view->itemDelegateForColumn(Fm::FolderModel::ColumnFileName));
    constexpr const char* kPlaced = "explorerCornerMarks";
    if(!delegate || delegate->property(kPlaced).toBool()) return;
    delegate->setProperty(kPlaced, true);
    QIcon& link = delegate->*delegateIcon(LinkMember{});
    link = QIcon(new CornerMark(link, view, CornerMark::Kind::Link));
    QIcon& warning = delegate->*delegateIcon(WarningMember{});
    warning = QIcon(new CornerMark(warning, view, CornerMark::Kind::Warning));
}
