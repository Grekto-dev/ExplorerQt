// SPDX-License-Identifier: GPL-2.0-or-later
// "Compressed (zipped) folder" (Send to) and "Compress to > ZIP file" (command bar, modern menu): one implementation that does not depend on the
// archiver configured in Preferences (file-roller by default, often not installed). It runs the system `zip` tool (a Recommends of the package)
// asynchronously, without a shell, and puts "<first item>.zip" beside the items (" (2)", " (3)"... when the name is taken), like Windows.
#pragma once

#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/filepath.h>

#include <QString>

class QWidget;

namespace ExplorerZip {

// Compresses `files` (all children of `folder`, local) into a new archive in `folder`. Every failure is told in a message box (zip missing:
// install the "zip" package; nothing is created then). When the archive is published, the folder view of `parent` (or of its window) that shows
// `folder` selects it and opens the name editor, like Windows. Returns false when the work could not even start (the box is already up).
bool compress(QWidget* parent, const Fm::FilePath& folder, const Fm::FileInfoList& files);

// "name.zip", "name (2).zip"...: the first free archive name for the first item `first` (a folder keeps its whole name, a file loses its last
// extension, "x.zip" stays "x.zip" + ".zip") inside `dir`. Empty when none of the first 9999 is free.
QString freeArchiveName(const QString& dir, const QString& first, bool firstIsDir);

// The configured archiver (Preferences, libfm) can create archives AND its program is on PATH. A configured but missing archiver used to make
// "Compressed folder" do nothing at all.
bool archiverCanCreate();
// Runs the configured archiver's own create-archive dialog; tells the user when it cannot be started.
void runArchiverCreate(QWidget* parent, const Fm::FilePathList& sources);

}  // namespace ExplorerZip
