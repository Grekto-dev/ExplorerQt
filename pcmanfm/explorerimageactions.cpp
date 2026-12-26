// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// MainWindow's side of "Definir como fundo de tela" and "Girar para a esquerda / direita" (wave 37; docs/fidelity/image-actions.md).
#include "explorerimageactions.h"
#include "explorerimagerotate.h"
#include "explorerwallpaper.h"
#include "explorercommandbarmodel.h"
#include "explorermessagebox.h"
#include "mainwindow.h"
#include "tabpage.h"
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/filepath.h>
#include <QAbstractButton>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMetaObject>
#include <QSet>
#include <QStatusBar>
#include <QTimer>
#include <memory>
#include <pthread.h>

namespace PCManFM {

namespace {
namespace CB = ExplorerCommandBarModel;
namespace IR = ExplorerImageRotate;
std::function<void(const QString&, const QString&)> g_report;

struct RotateRun {
    QStringList paths;
    IR::Direction direction = IR::Direction::Left;
    QList<IR::Outcome> results;     // filled by the worker thread; the GUI thread reads it only after the worker's last (queued) message
    QElapsedTimer started;
    bool noteShown = false;
};

QString localPathOf(const std::shared_ptr<const Fm::FileInfo>& file) {
    const Fm::FilePath path = file->path();
    if(!path || !path.isNative()) return QString();
    return QString::fromUtf8(path.localPath().get());
}
// The selection without repeats: the libfm view hands out one entry per selected COLUMN of a row in some selection states (a status bar that counts "24 items" for
// three), and a file named twice would be turned twice (= not at all). Order of the first appearance is kept.
Fm::FileInfoList uniqueSelection(TabPage* page) {
    Fm::FileInfoList out;
    if(!page) return out;
    QSet<QByteArray> seen;
    for(const auto& file : page->selectedFiles()) {
        const QByteArray key = QByteArray(file->path().toString().get());
        if(seen.contains(key)) continue;
        seen.insert(key);
        out.push_back(file);
    }
    return out;
}
}  // namespace

namespace ExplorerImageActions {
void setReportForTesting(std::function<void(const QString&, const QString&)> report) { g_report = std::move(report); }
}

static void report(QWidget* parent, const QString& title, const QString& text) {
    if(g_report) g_report(title, text);
    else ExplorerMessageBox::warning(parent, title, text);
}

void MainWindow::syncExplorerImageActions(const CB::Layout& lay, const CB::Context& ctx) {
    QAction* background = explorerCommandActions_.value(int(CB::Id::SetAsBackground));
    QAction* left = explorerCommandActions_.value(int(CB::Id::RotateLeft));
    QAction* right = explorerCommandActions_.value(int(CB::Id::RotateRight));
    if(!background || !left || !right) return;
    const auto modelAllows = [&](CB::Id id) {
        for(const CB::Button& b : lay.bar) if(b.id == id) return b.enabled;
        for(const CB::Button& b : lay.overflow) if(b.id == id) return b.enabled;
        return false;
    };
    const bool images = ctx.allImages && ctx.selected > 0 && (ctx.place == CB::Place::Folder || ctx.place == CB::Place::DriveRoot || ctx.place == CB::Place::Gallery);
    bool canRotate = false, canBackground = false;
    QString backgroundWhy;
    if(images) {
        TabPage* page = currentPage();
        const auto files = uniqueSelection(page);
        QList<QByteArray> mimes;
        bool allLocal = !files.empty();
        for(const auto& file : files) {
            if(localPathOf(file).isEmpty()) { allLocal = false; continue; }
            if(!file->isSymlink()) {   // a link is refused at run time (nothing outside the folder is rewritten): it does not enable the button
                const auto type = file->mimeType();
                if(type) mimes << QByteArray(type->name());
            }
        }
        canRotate = IR::anySupported(mimes) && explorerRotateRunning_ == 0;
        // the background: exactly one picture, local, a still image, a desktop that has a way to set it
        if(files.size() != 1) backgroundWhy = tr("Definir como fundo de tela (selecione uma só imagem)");
        else if(!allLocal) backgroundWhy = tr("Definir como fundo de tela (somente arquivos locais)");
        else {
            const auto type = files.front()->mimeType();
            const ExplorerWallpaper::Capability cap = ExplorerWallpaper::capability();
            if(!type || !ExplorerWallpaper::mimeSupported(QByteArray(type->name()))) backgroundWhy = tr("Definir como fundo de tela (não suportado para este tipo de arquivo)");
            else if(!cap.available) backgroundWhy = cap.reason;
            else if(explorerWallpaperJob_) backgroundWhy = tr("Definir como fundo de tela (em andamento)");
            else canBackground = true;
        }
    }
    const auto apply = [&](CB::Id id, QAction* a, bool enabled, const QString& tip) {
        setExplorerCommandCan(int(id), enabled);
        if(a->toolTip() != tip) a->setToolTip(tip);
        if(QAbstractButton* b = explorerCommandButtons_.value(int(id)); b && b->toolTip() != tip) b->setToolTip(tip);
    };
    const QString rotateUnavailable = explorerRotateRunning_ > 0 ? tr("%1 (em andamento)") : tr("%1 (não suportado para este tipo de arquivo)");
    const auto rotateTip = [&](CB::Id id, bool ok) { return ok ? CB::sourceText(id) : rotateUnavailable.arg(CB::sourceText(id)); };
    if(qEnvironmentVariableIsSet("EXPLORER_CMDBAR_DEBUG")) qWarning("imageactions images=%d canRotate=%d modelRight=%d modelLeft=%d overflow=%lld", images, canRotate, modelAllows(CB::Id::RotateRight), modelAllows(CB::Id::RotateLeft), qint64(lay.overflow.size()));
    apply(CB::Id::SetAsBackground, background, modelAllows(CB::Id::SetAsBackground) && canBackground, canBackground ? CB::sourceText(CB::Id::SetAsBackground) : (backgroundWhy.isEmpty() ? CB::sourceText(CB::Id::SetAsBackground) : backgroundWhy));
    apply(CB::Id::RotateLeft, left, modelAllows(CB::Id::RotateLeft) && canRotate, rotateTip(CB::Id::RotateLeft, canRotate));
    apply(CB::Id::RotateRight, right, modelAllows(CB::Id::RotateRight) && canRotate, rotateTip(CB::Id::RotateRight, canRotate));
}

void MainWindow::rotateSelectedImages(bool left) {
    TabPage* page = currentPage();
    if(!page || explorerRotateRunning_ > 0) return;
    auto run = std::make_shared<RotateRun>();
    run->direction = left ? IR::Direction::Left : IR::Direction::Right;
    run->started.start();
    for(const auto& file : uniqueSelection(page)) {
        const QString path = localPathOf(file);
        if(!path.isEmpty()) run->paths << path;
    }
    if(run->paths.isEmpty()) return;
    ++explorerRotateRunning_;
    syncExplorerCommandBar();   // the buttons are dimmed while the run goes on
    struct Ctx { std::shared_ptr<RotateRun> run; QPointer<MainWindow> window; };
    auto* ctx = new Ctx{run, this};
    // One file after the other in a worker (the UI never waits for a photo); the results come back to the GUI thread as queued calls.
    const auto work = [](void* arg) -> void* {
        std::unique_ptr<Ctx> c(static_cast<Ctx*>(arg));
        const auto run = c->run;
        const QPointer<MainWindow> w = c->window;
        for(int i = 0; i < run->paths.size(); ++i) {
            run->results << IR::rotateFile(run->paths[i], run->direction);
            QCoreApplication* app = QCoreApplication::instance();   // the process may be shutting down: the files are already safe (atomic), only the report is lost
            if(!app) return nullptr;
            QMetaObject::invokeMethod(app, [w, run, i] {
                if(!w || run->paths.size() < 2 || run->started.elapsed() < 700 || i + 1 >= run->paths.size()) return;   // a discreet note only when it takes a while
                run->noteShown = true;
                w->statusBar()->showMessage(MainWindow::tr("Girando imagens… %1 de %2").arg(i + 2).arg(run->paths.size()));
            }, Qt::QueuedConnection);
        }
        QCoreApplication* app = QCoreApplication::instance();
        if(!app) return nullptr;
        QMetaObject::invokeMethod(app, [w, run] {
            if(!w) return;
            if(run->noteShown) w->statusBar()->clearMessage();
            --w->explorerRotateRunning_;
            w->syncExplorerCommandBar();
            QStringList problems;
            for(int i = 0; i < run->paths.size() && i < run->results.size(); ++i)
                if(!run->results[i].ok) problems << QStringLiteral("%1: %2").arg(QFileInfo(run->paths[i]).fileName(), run->results[i].message);
            if(problems.isEmpty()) return;
            const int more = problems.size() - 12;
            if(more > 0) { problems = problems.mid(0, 12); problems << MainWindow::tr("… e mais %1.").arg(more); }
            report(w, MainWindow::tr("Girar imagens"), problems.join(QLatin1Char('\n')));
        }, Qt::QueuedConnection);
        return nullptr;
    };
    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    const int created = pthread_create(&thread, &attr, work, ctx);
    pthread_attr_destroy(&attr);
    if(created != 0) {
        delete ctx;
        --explorerRotateRunning_;
        syncExplorerCommandBar();
        report(this, tr("Girar imagens"), tr("Não foi possível iniciar a operação."));
    }
}

void MainWindow::setSelectedImageAsBackground() {
    TabPage* page = currentPage();
    if(!page || explorerWallpaperJob_) return;
    const auto files = uniqueSelection(page);
    if(files.size() != 1) return;
    const QString path = localPathOf(files.front());
    if(path.isEmpty()) return;
    auto* job = new ExplorerWallpaper::Job(this);
    explorerWallpaperJob_ = job;
    connect(job, &ExplorerWallpaper::Job::finished, this, [this, job](bool ok, const QString& message) {
        job->deleteLater();
        explorerWallpaperJob_.clear();
        syncExplorerCommandBar();
        if(!ok) report(this, tr("Definir como fundo de tela"), message);
    });
    syncExplorerCommandBar();
    job->start(path);   // asynchronous (QProcess, each step with a time limit)
}

}  // namespace PCManFM
