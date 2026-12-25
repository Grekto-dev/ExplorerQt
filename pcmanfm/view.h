/*

    Copyright (C) 2013  Hong Jen Yee (PCMan) <pcman.tw@gmail.com>

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with this program; if not, write to the Free Software Foundation, Inc.,
    51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/


#ifndef PCMANFM_FOLDERVIEW_H
#define PCMANFM_FOLDERVIEW_H

#include <libfm-qt6/folderview.h>
#include <libfm-qt6/core/filepath.h>
#include "explorercontextmenu.h"
#include <QUrl>
#include <QPointer>

class QLabel;


namespace Fm {
class FileMenu;
class FolderMenu;
}

namespace PCManFM {

namespace ExplorerDnd { class AutoScroller; }
class Settings;


class View : public Fm::FolderView {
    Q_OBJECT
public:

    explicit View(Fm::FolderView::ViewMode _mode = IconMode, QWidget* parent = nullptr);
    virtual ~View();

    void updateFromSettings(Settings& settings);
    void setViewMode(Fm::FolderView::ViewMode mode);
    // Wave 21. These HIDE the libfm members (the app always calls them through View). `size` is the NOMINAL edge of the mode: the thumbnail edge of the
    // thumbnail modes. In the "Ícones grandes" mode (libfm thumbnail mode below the 256 px of "Ícones extra grandes") libfm gets the icon edge
    // iconEdgeFor(size) = size x ExplorerTokens::kLargeIconScale (cell, grid, delegate and hover plate follow it) while the thumbnails are still
    // loaded and drawn at the nominal edge, centred in the same cell.
    void setIconSize(Fm::FolderView::ViewMode mode, QSize size);
    void setModel(Fm::ProxyFolderModel* model);
    QSize nominalIconSize(Fm::FolderView::ViewMode mode) const { return nominalIcon_[mode - FirstViewMode]; }
    static int iconEdgeFor(Fm::FolderView::ViewMode mode, int nominalEdge);

    // "Mostrar mais opções" of the Windows 11 context menu: the CLASSIC menu of the same target (files empty = the folder background) at `globalPos`.
    void showClassicMenu(const Fm::FileInfoList& files, const QPoint& globalPos);
    QSize  getMargins() const {
        return Fm::FolderView::getMargins();
    }
    void setMargins(QSize size) {
        Fm::FolderView::setMargins(size);
    }

protected Q_SLOTS:
    void onNewWindow();
    void onNewTab();
    void onOpenInTerminal();
    void onSearch();

protected:
    bool event(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    virtual void onFileClicked(int type, const std::shared_ptr<const Fm::FileInfo>& fileInfo);
    virtual void prepareFileMenu(Fm::FileMenu* menu);
    virtual void prepareFolderMenu(Fm::FolderMenu* menu);

private Q_SLOTS:
    void updateEmptyLabel();

public:
    // More than 20 items are opened at once only after a question (the folders and the Home page ask the same one). True = go on.
    static bool confirmOpenMany(QWidget* window, qsizetype count);

private:
    void selectForMenu(const QPoint& pos);
    void syncSearchHidden();
    QMetaObject::Connection hiddenConnection_;
    ExplorerContextMenu::ModernListHooks modernListHooks(const Fm::FileInfoList& files);
    std::shared_ptr<Fm::Folder> safeFolder() const;
    void healUniformRows();
    void scheduleEmptyLabelUpdate();
    void watchEmptyLabelSources();
    void watchFolderForEmptyLabel();
    bool emptyUpdateQueued_ = false;
    QList<QMetaObject::Connection> emptyConnections_;
    QPointer<Fm::Folder> watchedFolder_;
    void reapplyContentTheme();
    bool themeRecheckQueued_ = false;

private:
    QPointer<QLabel> emptyLabel_;   // owned by the child view's viewport, which libfm-qt recreates on mode changes
    bool explorerDark_ = false;
    QSize nominalIcon_[NumViewModes];
    void syncThumbnailSize();
    bool leftGesture_ = false;
    ExplorerDnd::AutoScroller* autoScroll_ = nullptr;
    QPointer<QAbstractItemView> autoScrollArea_;
    bool handleDrag(QEvent* event);
    // p12 (hit area): the icon-mode plate is the item for every pointer use (explorerItemAt); see routePointer in view.cpp
    void installPlateSelection();
    bool routePointer(QAbstractItemView* child, QEvent* event);
    bool routing_ = false;         // a re-sent (moved) event is being delivered
    bool pressRouted_ = false;     // the current press landed on a plate outside libfm's icon/label hit area: its moves/release follow it
    QPoint routeDelta_;
    void clearDropFeedback();
    void applyRubberBandStyle();
    void launchFiles(Fm::FileInfoList files, bool inNewTabs = false);
    void openFolderAndSelectFile(const std::shared_ptr<const Fm::FileInfo>& fileInfo, bool inNewTab = false);

};

}
#endif // PCMANFM_FOLDERVIEW_H
