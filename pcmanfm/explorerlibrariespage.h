// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Preferences > Libraries (docs/fidelity/libraries.md): location, visibility, order and icon of the six user folders of the navigation pane.
// The page edits a copy; OK / Apply hand it to ExplorerLibraries (apply()), Cancel drops it. A change made meanwhile on the pane itself
// ("Desafixar") is taken in, field by field, without losing what is being edited here.
#ifndef PCMANFM_EXPLORERLIBRARIESPAGE_H
#define PCMANFM_EXPLORERLIBRARIESPAGE_H

#include "explorerlibraries.h"
#include <QStringList>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace PCManFM {

class ExplorerLibrariesPage : public QWidget {
    Q_OBJECT
public:
    explicit ExplorerLibrariesPage(QWidget* parent = nullptr);
    void apply();   // OK / Apply of the window

protected:
    void changeEvent(QEvent* event) override;

private:
    using Id = ExplorerLibraries::Id;
    using State = ExplorerLibraries::State;

    QString pathIn(const State& state, Id id) const;
    bool isHiddenPlace(const QString& place) const;
    bool shownIn(const State& state, Id id) const;
    Id currentId() const;
    static State merged(const State& base, const State& edited, const State& current);

    void rebuild();          // the list from pending_
    void syncDetails();      // the controls of the selected library
    void onItemChanged(QTreeWidgetItem* item, int column);
    void onDragged();
    void move(int delta);
    void chooseFolder();
    void chooseIcon();
    void defaultIcon();
    void restoreItem();
    void askRestoreAll();
    void restoreAll();

    State base_;             // what was in use when the editing started
    State pending_;          // what OK / Apply will take into use
    QStringList unhide_;     // places unpinned on the pane that a "restore" shows again
    bool filling_ = false;

    QTreeWidget* list_ = nullptr;
    QPushButton* up_ = nullptr;
    QPushButton* down_ = nullptr;
    QLineEdit* path_ = nullptr;
    QLabel* preview_ = nullptr;
    QPushButton* iconDefault_ = nullptr;
    QPushButton* restoreItem_ = nullptr;
};

}  // namespace PCManFM

#endif
