// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Renomear" where an item is shown as a library (the row of the navigation pane, the tile of the Home page): an editor over its label that
// changes the name ExplorerQt shows, with the rules of the Name field of Preferences > Libraries. The folder on disk is never touched
// (renaming a folder seen in a file listing is another thing, and stays the file rename).
#ifndef PCMANFM_EXPLORERLIBRARYRENAME_H
#define PCMANFM_EXPLORERLIBRARYRENAME_H

#include "explorerlibraries.h"

#include <QLineEdit>
#include <QPointer>
#include <functional>

class QAbstractScrollArea;
class QLabel;

namespace PCManFM {

class ExplorerLibraryRename final : public QLineEdit {
public:
    // Where the label of the item is now, in viewport coordinates; empty when the item is gone (the renaming is then dropped).
    using Place = std::function<QRect()>;

    // Opens the editor over `view`. Nothing in a process that keeps no choices (it could not remember the name).
    static void start(QAbstractScrollArea* view, ExplorerLibraries::Id id, Place place);
    ~ExplorerLibraryRename() override;

protected:
    bool event(QEvent* e) override;
    bool eventFilter(QObject* watched, QEvent* e) override;   // the view paints again (scrolled, resized, rows changed): follow the item
    void keyPressEvent(QKeyEvent* e) override;
    void focusOutEvent(QFocusEvent* e) override;

private:
    ExplorerLibraryRename(QAbstractScrollArea* view, ExplorerLibraries::Id id, Place place);
    void follow();
    void showProblem();
    void finish(bool keep, bool giveFocusBack);

    QPointer<QAbstractScrollArea> view_;
    ExplorerLibraries::Id id_;
    Place place_;
    QPointer<QLabel> warning_;   // in the window, not in the view: a narrow pane must not cut it
    bool done_ = false;
};

}  // namespace PCManFM

#endif
