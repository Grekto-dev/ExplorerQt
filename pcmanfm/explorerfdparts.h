// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// File dialog, upper and middle part: address bar + navigation pane + file view + command bar (docs/fidelity/file-dialog-design.md 3.2, FD-2b).
//
// L0 SCAFFOLD: interface only (batch FD-2b fills explorerfdparts.cpp). No `Application*>(qApp)` here: the configuration comes from
// ExplorerFd::environment() (explorerfdcore.h). No drag out, no app context menu, no thumbnails by default.
#include "explorerfdcore.h"

#include <libfm-qt6/folderview.h>

#include <QString>
#include <QStringList>
#include <QWidget>

#include <memory>

// Minimal view of the dialog: Fm::FolderView without the main window's behaviour (context menus, DnD, launcher, opening on the 2nd click).
class ExplorerFdView : public Fm::FolderView {
    Q_OBJECT
public:
    explicit ExplorerFdView(QWidget* parent = nullptr);
    ~ExplorerFdView() override;
};

class ExplorerFdParts : public QWidget {
    Q_OBJECT
public:
    enum class ViewMode { Details, List, Icons };

    explicit ExplorerFdParts(QWidget* parent = nullptr);
    ~ExplorerFdParts() override;

    void setDirectory(const QString& path);
    QString directory() const;
    QStringList selection() const;                          // absolute paths, in the view's selection order
    void setNameFilter(const ExplorerFd::NameFilter& filter);   // what the "Type" combo selected; an empty filter shows everything
    void setShowOnlyDirs(bool on);                          // Directory mode + ShowDirsOnly
    bool showOnlyDirs() const;
    void setMultiSelection(bool on);                        // ExistingFiles
    void setReadOnly(bool on);                              // no "New folder", no rename / delete
    void setSearchText(const QString& text);                // phase 1: filters the CURRENT folder by substring (no recursion)
    QString searchText() const;
    void setViewMode(ViewMode mode);
    ViewMode viewMode() const;
    ExplorerFdView* view() const;

Q_SIGNALS:
    void activated(const QString& path, bool isDir);        // double click / Enter on an item
    void currentPathEdited(const QString& text);            // the address bar was edited by hand
    void directoryChanged(const QString& path);             // navigation finished (also when the footer asked for it)
    void selectionChanged();

private:
    class Private;
    std::unique_ptr<Private> d;
};
