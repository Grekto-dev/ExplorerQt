// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfdparts.h"

// RED scaffold: state is stored and read back, no child widgets (the first test run is meant to fail on every slot that needs them).
class ExplorerFdView::Private {};
class ExplorerFdParts::Private {
public:
    QString directory;
    ExplorerFdView* view = nullptr;
};

ExplorerFdView::ExplorerFdView(QWidget* parent): Fm::FolderView(Fm::FolderView::DetailedListMode, parent), d(new Private) {}
ExplorerFdView::~ExplorerFdView() = default;
void ExplorerFdView::setMode(Fm::FolderView::ViewMode) {}
ExplorerFdView::Plate ExplorerFdView::selectionPlate(bool) const { return {}; }
ExplorerFdView::Plate ExplorerFdView::hoverPlate() const { return {}; }
bool ExplorerFdView::dark() const { return false; }
int ExplorerFdView::hoverRow() const { return -1; }
void ExplorerFdView::setDarkOverride(int) {}
void ExplorerFdView::contextMenuEvent(QContextMenuEvent*) {}
void ExplorerFdView::childDragEnterEvent(QDragEnterEvent*) {}
void ExplorerFdView::childDragMoveEvent(QDragMoveEvent*) {}
void ExplorerFdView::childDropEvent(QDropEvent*) {}
void ExplorerFdView::onFileClicked(int, const std::shared_ptr<const Fm::FileInfo>&) {}
bool ExplorerFdView::eventFilter(QObject* w, QEvent* e) { return Fm::FolderView::eventFilter(w, e); }
bool ExplorerFdView::event(QEvent* e) { return Fm::FolderView::event(e); }

ExplorerFdParts::ExplorerFdParts(QWidget* parent): QWidget(parent), d(new Private) {}
ExplorerFdParts::~ExplorerFdParts() = default;
void ExplorerFdParts::setDirectory(const QString& path) { d->directory = path; }
QString ExplorerFdParts::directory() const { return d->directory; }
QStringList ExplorerFdParts::selection() const { return {}; }
void ExplorerFdParts::setNameFilter(const ExplorerFd::NameFilter&) {}
void ExplorerFdParts::setShowOnlyDirs(bool) {}
bool ExplorerFdParts::showOnlyDirs() const { return false; }
void ExplorerFdParts::setMultiSelection(bool) {}
void ExplorerFdParts::setReadOnly(bool) {}
void ExplorerFdParts::setSearchText(const QString&) {}
QString ExplorerFdParts::searchText() const { return {}; }
void ExplorerFdParts::setViewMode(ViewMode) {}
ExplorerFdParts::ViewMode ExplorerFdParts::viewMode() const { return ViewMode::Details; }
ExplorerFdView* ExplorerFdParts::view() const { return d->view; }
bool ExplorerFdParts::canGoBack() const { return false; }
bool ExplorerFdParts::canGoForward() const { return false; }
bool ExplorerFdParts::canGoUp() const { return false; }
void ExplorerFdParts::goBack() {}
void ExplorerFdParts::goForward() {}
void ExplorerFdParts::goUp() {}
QStringList ExplorerFdParts::backHistory() const { return {}; }
QString ExplorerFdParts::createNewFolder() { return {}; }
void ExplorerFdParts::setNavigationPaneVisible(bool) {}
bool ExplorerFdParts::navigationPaneVisible() const { return false; }
QString ExplorerFdParts::emptyText() const { return {}; }
QStringList ExplorerFdParts::visibleNames() const { return {}; }
int ExplorerFdParts::itemCount() const { return 0; }
bool ExplorerFdParts::isLoading() const { return false; }
QWidget* ExplorerFdParts::addressRow() const { return nullptr; }
QWidget* ExplorerFdParts::commandBar() const { return nullptr; }
QWidget* ExplorerFdParts::navPane() const { return nullptr; }
QTreeView* ExplorerFdParts::navTree() const { return nullptr; }
Fm::PathBar* ExplorerFdParts::pathBar() const { return nullptr; }
QToolButton* ExplorerFdParts::backButton() const { return nullptr; }
QToolButton* ExplorerFdParts::forwardButton() const { return nullptr; }
QToolButton* ExplorerFdParts::recentButton() const { return nullptr; }
QToolButton* ExplorerFdParts::upButton() const { return nullptr; }
QLineEdit* ExplorerFdParts::searchBox() const { return nullptr; }
QToolButton* ExplorerFdParts::organizeButton() const { return nullptr; }
QToolButton* ExplorerFdParts::newFolderButton() const { return nullptr; }
QToolButton* ExplorerFdParts::viewModeButton() const { return nullptr; }
QMenu* ExplorerFdParts::organizeMenu() const { return nullptr; }
QMenu* ExplorerFdParts::viewMenu() const { return nullptr; }
void ExplorerFdParts::changeEvent(QEvent* e) { QWidget::changeEvent(e); }
