// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Preferences > "Reset everything…" (docs/fidelity/reset-defaults.md, which has the table of every place where the application keeps something and
// what happens to it). One question, a copy of the files it is about to change, then everything that is an option is what a new profile has, at once
// in every window, also in those of another process of the same profile.
//
// What goes back is not a list written by hand: Settings::resetToDefaults() takes the values of a Settings built and loaded like the one of a new
// profile, and only what is not an option (Settings::staysOnReset) is named. An option added later goes back too.
#ifndef EXPLORERRESETDEFAULTS_H
#define EXPLORERRESETDEFAULTS_H

#include <QString>
#include <QStringList>

class ExplorerMessageBox;
class QWidget;

namespace PCManFM {

class Settings;

namespace ExplorerResetDefaults {

// The two check boxes of the question, both unticked when it opens.
struct Choice {
    bool folderViews = false;   // also forget the view, the sort and the columns remembered for each folder
    bool contextMenu = false;   // also delete the user's own context menu
};

struct Result {
    bool done = false;          // false: nothing was reset, `error` says why
    QString backup;             // the folder with the copy of the files as they were
    QString error;
    bool nextStart = false;     // something that changed is only seen in windows opened from now on
};

// Copies, resets and shows the result in every window. Never partly: when the copy or the settings cannot be written, nothing is reset.
Result run(const Choice& choice);

// The question. Cancel has the focus, is what Enter and Esc press, and the box is not shown yet; finished() gives kBoxReset or kBoxCancel.
inline constexpr int kBoxReset = 1;
inline constexpr int kBoxCancel = 2;
ExplorerMessageBox* createQuestion(QWidget* parent);
Choice choiceIn(const ExplorerMessageBox* question);
// The notice after run(): where the copy is, or why nothing was reset. Not shown yet.
ExplorerMessageBox* createNotice(const Result& result, QWidget* parent);

// The application's own settings were loaded: from now on a reset made by another process of this profile is taken over here too. Without it this
// process would go on with the old choices and write them back (home.conf is written whole).
void follow(const Settings* settings);

inline constexpr int kBackupsKept = 3;
// "backup-YYYYMMDD-HHMMSS" folders of a profile, the oldest first.
QStringList backupsIn(const QString& profileDirectory);

}  // namespace ExplorerResetDefaults
}  // namespace PCManFM

#endif
