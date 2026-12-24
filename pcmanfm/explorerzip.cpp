// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorerzip.h"
#include "explorerbounded.h"
#include "explorerundo.h"

#include "explorerrenameprompts.h"
#include "mainwindow.h"
#include "tabpage.h"

#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/folder.h>
#include <libfm-qt6/folderview.h>

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <memory>
#include <unistd.h>

namespace ExplorerZip {
namespace {

// The strings keep the context they had in explorerchrome.cpp (the catalogues already translate them).
QString tx(const char* text) { return QCoreApplication::translate("PCManFM::MainWindow", text); }

void showError(QWidget* parent, const QString& details) {
    // Never silent: a menu that is gone (Send to of a closed popup) still gets a box, over the active window.
    parent = parent ? parent->window() : QApplication::activeWindow();   // a top-level owner: a deep view may die first
    auto* error = new QMessageBox(QMessageBox::Critical, QCoreApplication::translate("PCManFM::MainWindow", "Não foi possível criar o arquivo ZIP"), details,
                                  QMessageBox::Ok, parent);
    error->setObjectName(QStringLiteral("explorerZipError"));
    error->setTextFormat(Qt::PlainText);
    error->setAttribute(Qt::WA_DeleteOnClose);
    error->open();
}

// Publish only a complete archive and never replace an existing directory entry, even if
// another process created it while zip was running. The stage lives on the destination FS.
bool publishZip(const QString& stage, const QString& destination) {
    const auto source = QFile::encodeName(stage);
    const auto target = QFile::encodeName(destination);
#ifdef RENAME_NOREPLACE
    if(::renameat2(AT_FDCWD, source.constData(), AT_FDCWD, target.constData(), RENAME_NOREPLACE) == 0) return true;
    if(errno != ENOSYS && errno != EINVAL && errno != EOPNOTSUPP) return false;
#endif
    // POSIX no-clobber fallback where renameat2 is unavailable. QTemporaryDir removes the staging link.
    return ::link(source.constData(), target.constData()) == 0;
}

// The folder view that shows `folder`: the one the menu belongs to, else the current tab of the window.
Fm::FolderView* viewShowing(QWidget* parent, const Fm::FilePath& folder) {
    for(QWidget* w = parent; w; w = w->parentWidget()) {
        if(auto* view = qobject_cast<Fm::FolderView*>(w)) return view->path() == folder ? view : nullptr;
    }
    if(auto* win = parent ? qobject_cast<PCManFM::MainWindow*>(parent->window()) : nullptr) {
        if(auto* page = win->currentPage()) {
            auto* view = page->folderView();
            if(view && view->path() == folder) return view;
        }
    }
    return nullptr;
}

}  // namespace

QString freeArchiveName(const QString& dir, const QString& first, bool firstIsDir) {
    const QFileInfo item(first);
    QString stem = firstIsDir ? item.fileName() : item.completeBaseName();
    if(stem.isEmpty() || item.suffix().compare(QLatin1String("zip"), Qt::CaseInsensitive) == 0) stem = item.fileName();
    const QDir d(dir);
    for(int n = 1; n < 10000; ++n) {
        const QString name = n < 2 ? stem + QStringLiteral(".zip") : QStringLiteral("%1 (%2).zip").arg(stem).arg(n);
        const QFileInfo taken(d.filePath(name));
        if(!taken.exists() && !taken.isSymLink()) return name;   // a dangling link takes the name too
    }
    return QString();
}

bool compress(QWidget* parent, const Fm::FilePath& folder, const Fm::FileInfoList& files) {
    if(files.empty() || !folder || !folder.isNative()) return false;
    // "Compressed folder" of a library row of the pane: the archive would be written beside a folder that may not answer
    if(files.front()->path().isNative() && !PCManFM::explorerAnswers(QString::fromUtf8(files.front()->path().localPath().get()), parent)) return false;
    const auto zip = QStandardPaths::findExecutable(QStringLiteral("zip"));
    if(zip.isEmpty()) {
        showError(parent, tx(QT_TRANSLATE_NOOP("PCManFM::MainWindow", "O programa zip não foi encontrado.")) + QStringLiteral("\n\n") +
                          QCoreApplication::translate("PCManFM::MainWindow", "Instale o pacote “zip” para criar pastas compactadas."));
        return false;
    }
    const QDir directory(QFile::decodeName(folder.localPath().get()));
    QStringList inputs;
    for(const auto& file : files) {
        const auto path = file->path();
        if(!path.isNative() || path.parent() != folder) {
            showError(parent, tx(QT_TRANSLATE_NOOP("PCManFM::MainWindow", "Selecione itens locais da mesma pasta.")));
            return false;
        }
        const QByteArray basename(path.baseName().get());
        const auto name = QFile::decodeName(basename);
        if(name.isEmpty() || QFile::encodeName(name) != basename) {
            showError(parent, tx(QT_TRANSLATE_NOOP("PCManFM::MainWindow", "Um dos nomes selecionados não pode ser representado no processo local.")));
            return false;
        }
        // ./ also prevents the legitimate filename '-' from being read as stdin by Info-ZIP (and "-r" from being an option).
        inputs.append(QStringLiteral("./") + name);
    }
    const QString firstName = QFile::decodeName(QByteArray(files.front()->path().baseName().get()));
    const bool firstIsDir = files.front()->isDir();
    if(freeArchiveName(directory.path(), firstName, firstIsDir).isEmpty()) {
        showError(parent, tx(QT_TRANSLATE_NOOP("PCManFM::MainWindow", "Já existe um item em %1.")).arg(directory.filePath(firstName + QStringLiteral(".zip"))));
        return false;
    }
    auto staging = std::make_shared<QTemporaryDir>(directory.filePath(QStringLiteral(".explorer-zip-XXXXXX")));
    if(!staging->isValid()) {
        showError(parent, tx(QT_TRANSLATE_NOOP("PCManFM::MainWindow", "Não foi possível criar um arquivo temporário em %1.")).arg(directory.path()));
        return false;
    }
    const auto archive = QDir(staging->path()).filePath(QStringLiteral("archive.zip"));
    auto* process = new QProcess(qApp);
    process->setObjectName(QStringLiteral("explorerZipProcess"));
    process->setWorkingDirectory(directory.path());
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove(QStringLiteral("ZIPOPT"));
    environment.remove(QStringLiteral("ZIP"));
    process->setProcessEnvironment(environment);
    const QPointer<QWidget> owner(parent);
    QObject::connect(process, &QProcess::errorOccurred, process, [process, owner](QProcess::ProcessError error) {
        if(error != QProcess::FailedToStart) return; // Crashes are handled by finished().
        showError(owner, process->errorString());
        process->deleteLater();
    });
    QObject::connect(process, &QProcess::finished, process,
                     [process, owner, staging, archive, folder, dir = directory.path(), firstName, firstIsDir](int code, QProcess::ExitStatus status) {
        QString published;
        if(status != QProcess::NormalExit || code != 0) {
            const auto details = QString::fromLocal8Bit(process->readAllStandardError()).trimmed();
            showError(owner, details.isEmpty() ? tx(QT_TRANSLATE_NOOP("PCManFM::MainWindow", "O programa zip terminou sem criar o arquivo.")) : details);
        } else {
            // The name is chosen when the archive is complete; another process may take it in between: try the next free one.
            for(int attempt = 0; attempt < 8 && published.isEmpty(); ++attempt) {
                const QString name = freeArchiveName(dir, firstName, firstIsDir);
                if(name.isEmpty()) break;
                const QString destination = QDir(dir).filePath(name);
                if(publishZip(archive, destination)) published = destination;
                else if(errno != EEXIST) break;
            }
            if(published.isEmpty())
                showError(owner, tx(QT_TRANSLATE_NOOP("PCManFM::MainWindow", "Não foi possível gravar %1 sem substituir um item existente.")).arg(QDir(dir).filePath(firstName + QStringLiteral(".zip"))));
        }
        staging->remove();
        process->deleteLater();
        if(published.isEmpty()) return;
        ExplorerUndo::recordCreated(Fm::FilePath::fromLocalPath(QFile::encodeName(published).constData()));   // Ctrl+Z history (Novo)
        // like libfm: reload a folder that is shown without a file monitor; then select the archive and open its name editor (Windows does).
        if(auto f = Fm::Folder::findByPath(folder)) {
            if(f->isValid() && f->isLoaded() && !f->hasFileMonitor()) f->reload();
        }
        if(auto* view = viewShowing(owner, folder))
            ExplorerRename::editWhenListed(view, Fm::FilePath::fromLocalPath(QFile::encodeName(published).constData()));
    });
    // No shell, no wildcard expansion, no symlink traversal, and fail on unreadable/missing input.
    process->start(zip, QStringList{QStringLiteral("-q"), QStringLiteral("-r"), QStringLiteral("-y"), QStringLiteral("-nw"),
                                   QStringLiteral("-MM"), archive, QStringLiteral("--")} + inputs);
    return true;
}

bool archiverCanCreate() {
    auto* archiver = Fm::Archiver::defaultArchiver();
    if(!archiver || !archiver->canCreateArchive() || !archiver->program()) return false;
    return !QStandardPaths::findExecutable(QString::fromUtf8(archiver->program())).isEmpty();
}

void runArchiverCreate(QWidget* parent, const Fm::FilePathList& sources) {
    auto* archiver = Fm::Archiver::defaultArchiver();
    if(archiver && archiver->program() && !QStandardPaths::findExecutable(QString::fromUtf8(archiver->program())).isEmpty() &&
       archiver->createArchive(nullptr, sources))
        return;
    const QString program = archiver && archiver->program() ? QString::fromUtf8(archiver->program()) : QString();
    parent = parent ? parent->window() : QApplication::activeWindow();
    auto* box = new QMessageBox(QMessageBox::Warning, QCoreApplication::translate("PCManFM::MainWindow", "Não foi possível criar o arquivo ZIP"),
                                QCoreApplication::translate("PCManFM::MainWindow", "O arquivador “%1” não está instalado.").arg(program),
                                QMessageBox::Ok, parent);
    box->setObjectName(QStringLiteral("explorerArchiverError"));
    box->setTextFormat(Qt::PlainText);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

}  // namespace ExplorerZip
