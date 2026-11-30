// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfdparts.h"

// L0 SCAFFOLD (batch FD-2b fills this file): state is stored and read back, no child widgets yet.

class ExplorerFdParts::Private {
public:
    QString directory;
    ExplorerFd::NameFilter filter;
    bool showOnlyDirs = false;
    bool multi = false;
    bool readOnly = false;
    QString search;
    ViewMode mode = ViewMode::Details;
    ExplorerFdView* view = nullptr;
};

ExplorerFdView::ExplorerFdView(QWidget* parent): Fm::FolderView(Fm::FolderView::DetailedListMode, parent) {}
ExplorerFdView::~ExplorerFdView() = default;

ExplorerFdParts::ExplorerFdParts(QWidget* parent): QWidget(parent), d(new Private) {}
ExplorerFdParts::~ExplorerFdParts() = default;

void ExplorerFdParts::setDirectory(const QString& path) { d->directory = path; }
QString ExplorerFdParts::directory() const { return d->directory; }
QStringList ExplorerFdParts::selection() const { return QStringList(); }
void ExplorerFdParts::setNameFilter(const ExplorerFd::NameFilter& filter) { d->filter = filter; }
void ExplorerFdParts::setShowOnlyDirs(bool on) { d->showOnlyDirs = on; }
bool ExplorerFdParts::showOnlyDirs() const { return d->showOnlyDirs; }
void ExplorerFdParts::setMultiSelection(bool on) { d->multi = on; }
void ExplorerFdParts::setReadOnly(bool on) { d->readOnly = on; }
void ExplorerFdParts::setSearchText(const QString& text) { d->search = text; }
QString ExplorerFdParts::searchText() const { return d->search; }
void ExplorerFdParts::setViewMode(ViewMode mode) { d->mode = mode; }
ExplorerFdParts::ViewMode ExplorerFdParts::viewMode() const { return d->mode; }
ExplorerFdView* ExplorerFdParts::view() const { return d->view; }
