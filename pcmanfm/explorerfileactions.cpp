// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfileactions.h"
#include "explorerbounded.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <libfm-qt6/fileoperation.h>

namespace PCManFM {
namespace ExplorerFileActions {
namespace {
QString mounter() { return QStandardPaths::findExecutable(QStringLiteral("gnome-disk-image-mounter")); }
void tell(QWidget* parent, const QString& text, QMessageBox::Icon icon = QMessageBox::Warning) {
    auto* box = new QMessageBox(icon, QCoreApplication::applicationName(), text, QMessageBox::Ok, parent ? parent->window() : nullptr);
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
    // The font itself, not a link to it: the copy job copies a link as a link, and a relative one leads nowhere from the fonts folder.
    const QString name = QFile::decodeName(font.localPath().get());
    const QPointer<QWidget> window(parent ? parent->window() : nullptr);
    const bool hadWindow = parent != nullptr;
    explorerFindDetached([name] { const QFileInfo real(QFileInfo(name).canonicalFilePath()); return real.isFile() && real.isReadable() ? real.filePath() : QString(); }, name, window,
                         [name, dir, window, hadWindow](const QString& real) {
        if(hadWindow && !window) return;
        const QString shown = QDir(name).dirName();
        if(real.isEmpty()) { tell(window, QCoreApplication::translate("PCManFM::ExplorerFileActions", "Não foi possível instalar %1: o arquivo da fonte não foi encontrado ou não pode ser lido.").arg(shown)); return; }
        if(QFileInfo(real).path() == QFileInfo(dir).canonicalFilePath()) { tell(window, QCoreApplication::translate("PCManFM::ExplorerFileActions", "%1 já está instalada.").arg(shown), QMessageBox::Information); return; }
        // the copy job of the application (its own thread, its own question when the font is already there); fontconfig sees the folder change by itself
        Fm::FilePathList files; files.push_back(Fm::FilePath::fromLocalPath(QFile::encodeName(real).constData()));
        Fm::FileOperation::copyFiles(std::move(files), Fm::FilePath::fromLocalPath(QFile::encodeName(dir).constData()), window);
    });
}

}  // namespace ExplorerFileActions
}  // namespace PCManFM
