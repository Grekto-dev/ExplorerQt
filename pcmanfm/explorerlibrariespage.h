// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Preferences > Libraries (docs/fidelity/libraries.md): name, location, visibility, order and icon of the six user folders of the navigation pane.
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
    // False while the Name field holds a refused name (the field is then given the focus): OK / Apply wait for it to be mended.
    bool namesAccepted();

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;   // Enter / Esc of the Name field

private:
    using Id = ExplorerLibraries::Id;
    using State = ExplorerLibraries::State;

    QString pathIn(const State& state, Id id) const;
    bool isHiddenPlace(const QString& place) const;
    bool shownIn(const State& state, Id id) const;
    Id currentId() const;
    static State merged(const State& base, const State& edited, const State& current);

    void fitList();          // room for every row
    void rebuild();          // the list from pending_
    void syncDetails();      // the controls of the selected library
    void onItemChanged(QTreeWidgetItem* item, int column);
    void onDragged();
    void move(int delta);
    QString nameIn(const State& state, Id id) const;
    QString nameProblem(Id id, const QString& text) const;   // empty = the name may be used
    void onNameEdited(const QString& text);
    void showNameProblem(const QString& problem);
    void commitName();
    void startRenaming();
    void chooseFolder();
    void chooseIcon();
    void defaultIcon();
    void restoreItem();
    void askRestoreAll();
    void restoreAll();

    State base_;             // what was in use when the editing started
    State pending_;          // what OK / Apply will take into use
    QStringList unhide_;     // places unpinned on the pane that a "restore" shows again
    QString nameBefore_;     // the name of the selected library before the field was typed in (Esc, a refused name)
    bool filling_ = false;

    QTreeWidget* list_ = nullptr;
    QPushButton* up_ = nullptr;
    QPushButton* down_ = nullptr;
    QLineEdit* path_ = nullptr;
    QLineEdit* name_ = nullptr;
    QLabel* nameWarning_ = nullptr;
    QLabel* preview_ = nullptr;
    QPushButton* iconDefault_ = nullptr;
    QPushButton* restoreItem_ = nullptr;
};

}  // namespace PCManFM

#endif
