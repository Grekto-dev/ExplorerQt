// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfileactions.h"

#include <QCoreApplication>
#include <QDir>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <libfm-qt6/fileoperation.h>

namespace PCManFM {
namespace ExplorerFileActions {
namespace {
QString mounter() { return QStandardPaths::findExecutable(QStringLiteral("gnome-disk-image-mounter")); }
void tell(QWidget* parent, const QString& text) {
    auto* box = new QMessageBox(QMessageBox::Warning, QCoreApplication::applicationName(), text, QMessageBox::Ok, parent ? parent->window() : nullptr);
    box->setTextFormat(Qt::PlainText);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}
}  // namespace

bool canMountImages() { return !mounter().isEmpty(); }

void mountImage(QWidget* parent, const QString& path) {
    const QString program = mounter();
    if(program.isEmpty() || !QProcess::startDetached(program, {path}))   // the mounter shows its own errors
        tell(parent, QCoreApplication::translate("PCManFM::ExplorerFileActions", "Não foi possível montar %1.").arg(QDir(path).dirName()));
}

QString userFontsDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/fonts"); }

bool canInstallFont(const Fm::FilePath& font) {
    return font && font.isNative() && font.parent() && !(font.parent() == Fm::FilePath::fromLocalPath(userFontsDir().toLocal8Bit().constData()));
}

void installFont(QWidget* parent, const Fm::FilePath& font) {
    const QString dir = userFontsDir();
    if(!QDir().mkpath(dir)) {
        tell(parent, QCoreApplication::translate("PCManFM::ExplorerFileActions", "Não foi possível criar a pasta %1.").arg(dir));
        return;
    }
    // the copy job of the application (its own thread, its own question when the font is already there); fontconfig sees the folder change by itself
    Fm::FilePathList files; files.push_back(font);
    Fm::FileOperation::copyFiles(std::move(files), Fm::FilePath::fromLocalPath(dir.toLocal8Bit().constData()), parent ? parent->window() : nullptr);
}

}  // namespace ExplorerFileActions
}  // namespace PCManFM
