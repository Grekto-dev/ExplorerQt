// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The "About ExplorerQt" window (docs/ORIGIN.md): an ExplorerFramedDialog (Windows 11 frame, follows the application's light / dark scheme live)
// with three pages: About, Origin and credits (with the MEASURED share of the PCManFM-Qt code that is still here, from explorerorigindata.h, made by
// tools/origin_stats.py: nothing is computed while the app runs) and Licences.
//
// Links are clickable but only from a short allow-list of https addresses and are handed to the desktop's default application
// (QDesktopServices::openUrl): the app never runs anything for a link.
#include "explorerframeddialog.h"

#include <QColor>
#include <QList>
#include <QUrl>

class QLabel;
class QTabWidget;
class QTextBrowser;

class ExplorerAboutDialog final : public ExplorerFramedDialog {
    Q_OBJECT
public:
    enum Page { PageAbout = 0, PageOrigin = 1, PageLicenses = 2, PageCount = 3 };

    explicit ExplorerAboutDialog(QWidget* parent);

    // The only addresses the dialog opens.
    static QList<QUrl> allowedLinks();
    static bool isAllowedLink(const QUrl& url);
    // Body of one page for the given colours (pure: no window needed).
    static QString pageHtml(Page page, const QColor& text, const QColor& link);
    // `preferred` moved towards black or white until it reads at `minRatio`:1 on `background` (WCAG relative luminance).
    static QColor readableLink(const QColor& preferred, const QColor& background, double minRatio = 4.5);
    static double contrastRatio(const QColor& a, const QColor& b);
    // Short commit of the build ("" when git was not available at configure time).
    static QString buildCommit();

    QTabWidget* tabs() const { return tabs_; }
    QTextBrowser* browser(Page page) const { return browsers_[page]; }
    // After the allow-list; `linkOpened` is emitted just before QDesktopServices::openUrl().
    void activateLink(const QUrl& url);

Q_SIGNALS:
    void linkOpened(const QUrl& url);

protected:
    bool event(QEvent* event) override;

private:
    void refreshPages();
    QLabel* icon_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    QTextBrowser* browsers_[PageCount] = {};
    QColor shownText_, shownBase_;
};
