// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// TabPage side of the Home page (home:///): creates the page on first use, wires it to the window and keeps the status text.
// Kept out of tabpage.cpp so that file only gets the small branches next to the This PC ones.
#include "explorerbounded.h"
#include "tabpage.h"
#include "explorerhomepage.h"
#include "explorerhomesource.h"
#include "explorerfolderoptions.h"
#include "explorerproperties.h"
#include "launcher.h"
#include "mainwindow.h"

#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <QApplication>
#include <QScrollBar>
#include <gio/gio.h>

namespace PCManFM {

void TabPage::enterHome() {
    if(!homePage_) {
        homePage_ = new ExplorerHomePage(explorerCreateHomeSource(this), this);
        verticalLayout->insertWidget(0, homePage_);
        // folders: the window navigates (same signal as the This PC page: 0 here, 1 new tab, 2 new window)
        connect(homePage_, &ExplorerHomePage::openFolderRequested, this, [this](const QString& uri, int target) {
            Q_EMIT computerOpenRequested(Fm::FilePath::fromUri(uri.toUtf8().constData()), target);
        });
        connect(homePage_, &ExplorerHomePage::openFileRequested, this, [this](const QString& uri) {
            Fm::FilePathList paths;
            paths.push_back(Fm::FilePath::fromUri(uri.toUtf8().constData()));
            Launcher(qobject_cast<MainWindow*>(window())).launchPaths(window(), paths);
        });
        connect(homePage_, &ExplorerHomePage::openLocationRequested, this, [this](const QString& uri, int target) {
            const Fm::FilePath file = Fm::FilePath::fromUri(uri.toUtf8().constData());
            if(const Fm::FilePath parent = file.parent()) {
                if(target == 0) {
                    Fm::FilePathList files;
                    files.push_back(file);
                    setFilesToSelect(files);   // selected once the folder is loaded
                }
                Q_EMIT computerOpenRequested(parent, target);
            }
        });
        connect(homePage_, &ExplorerHomePage::privacySettingsRequested, this, [this] {   // the link of the "Recentes desativado" state
            if(auto* mw = qobject_cast<MainWindow*>(window())) showExplorerFolderOptions(mw);
        });
        connect(homePage_, &ExplorerHomePage::statusChanged, this, &TabPage::updateHomeStatus);
        connect(homePage_, &ExplorerHomePage::columnsResized, this, [this] { recordPageColumns(true); });
        connect(homePage_, &ExplorerHomePage::backRequested, this, &TabPage::backwardRequested);
        connect(homePage_, &ExplorerHomePage::forwardRequested, this, &TabPage::forwardRequested);
        homePage_->showProperties = [this](const QStringList& uris) {   // an explicit user action on local items
            Fm::FileInfoList infos;
            for(const QString& uri : uris) {
                const Fm::FilePath p = Fm::FilePath::fromUri(uri.toUtf8().constData());
                if(p.isNative() && !explorerAnswers(QString::fromUtf8(p.localPath().get()), window())) return;   // a library on a dead mount
                if(GFileInfo* gi = g_file_query_info(p.gfile().get(), "standard::*,filesystem::*,time::*,access::*,unix::*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr))
                    infos.push_back(std::make_shared<const Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, p));
            }
            if(infos.size() == 1) showExplorerProperties(infos.front(), window());
            else if(!infos.empty()) showExplorerProperties(infos, window());
        };
    }
    if(!emptyModel_) {
        emptyModel_ = new Fm::FolderModel();
    }
    proxyModel_->setSourceModel(emptyModel_);   // no rows, no folder: the libfm view stays alive but hidden
    homeActive_ = true;
    folderView_->hide();
    folderView_->childView()->setFocusProxy(homePage_);   // MainWindow focuses folderView()->childView(): the page gets it
    homePage_->setFilter(QString());
    homePage_->setTypeFilter(HomeTypeFilter::All);   // w22 (VM): coming back to Home starts without a type filter, on Recent
    homePage_->setPill(ExplorerHomePage::Pill::Recent);
    applyPageColumns(true);   // wave 26: the widths of the Recent columns
    homePage_->show();
    homePage_->setActive(true);   // the source reads the lists again while the page is shown
    statusText_[StatusTextFSInfo].clear();
    Q_EMIT statusChanged(StatusTextFSInfo, QString());
    updateHomeStatus();
}

void TabPage::leaveHome() {
    if(!homeActive_) {
        return;
    }
    homeActive_ = false;
    if(homePage_) {
        homePage_->hide();
        homePage_->setActive(false);
    }
    folderView_->childView()->setFocusProxy(nullptr);
    folderView_->show();
}

void TabPage::updateHomeStatus() {
    if(!homeActive_ || !homePage_) {
        return;
    }
    statusText_[StatusTextNormal] = homePage_->statusText();
    statusText_[StatusTextSelectedFiles] = homePage_->selectionStatusText();
    Q_EMIT statusChanged(StatusTextNormal, statusText_[StatusTextNormal]);
    Q_EMIT statusChanged(StatusTextSelectedFiles, statusText_[StatusTextSelectedFiles]);
}

}  // namespace PCManFM
