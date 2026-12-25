// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerbounded.h"
#include "explorerbreadcrumb.h"
#include "explorerlibraries.h"
#include "explorermessagebox.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QPointer>
#include <QSemaphore>
#include <QThread>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <memory>
#include <pthread.h>
#include <sys/stat.h>

namespace PCManFM {

bool explorerMayHang(const QString& dir) {
    return ExplorerLibraries::isChosenFolder(dir) || CrumbIO::isRemoteMountCached(QFile::encodeName(dir));
}

// pthread: the build has no exceptions and std::thread would terminate the program when no thread is left
bool explorerRunDetached(std::function<void()> fn) {
    auto* job = new std::function<void()>(std::move(fn));
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t id;
    const int rc = pthread_create(&id, &attr, [](void* arg) -> void* {
        std::unique_ptr<std::function<void()>> owned(static_cast<std::function<void()>*>(arg));
        (*owned)();
        return nullptr;
    }, job);
    pthread_attr_destroy(&attr);
    if(rc != 0) delete job;
    return rc == 0;
}

bool explorerRunBounded(std::function<void()> fn, int ms) {
    auto finished = std::make_shared<QSemaphore>();
    if(!explorerRunDetached([finished, fn = std::move(fn)] { fn(); finished->release(); })) return false;
    return finished->tryAcquire(1, ms);
}

bool explorerAnswers(const QString& path, QWidget* parent) {
    if(path.isEmpty() || !explorerMayHang(path)) return true;
    const QByteArray encoded = QFile::encodeName(path);
    if(explorerRunBounded([encoded] { struct stat st {}; ::stat(encoded.constData(), &st); }, 500)) return true;
    explorerShowNotAnswering(path, parent);
    return false;
}

void explorerShowNotAnswering(const QString& path, QWidget* parent) {
    const QString name = QDir(path).dirName();
    auto* box = new ExplorerMessageBox(ExplorerMessageBox::Severity::Warning, name,
        QCoreApplication::translate("PCManFM::ExplorerBounded", "Não foi possível acessar “%1”: o local não respondeu.").arg(name),
        QMessageBox::Ok, parent);
    box->setObjectName(QStringLiteral("explorerNotAnswering"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

#ifdef EXPLORER_TEST_HOOKS
namespace { std::atomic<int> sProbeDelayMs{0}; }
#endif

void explorerFindDetached(std::function<QString()> find, const QString& path, QWidget* parent, std::function<void(const QString&)> done) {
    // `ask` lives on the GUI thread until the answer or the five seconds, whichever comes first
    auto* ask = new QObject(qApp);
    const QPointer<QObject> open(ask);
    const QPointer<QWidget> owner(parent);
    const bool started = explorerRunDetached([find = std::move(find), open, done] {
#ifdef EXPLORER_TEST_HOOKS
        if(const int ms = sProbeDelayMs) QThread::msleep(ms);
#endif
        const QString found = find();
        QMetaObject::invokeMethod(qApp, [open, done, found] {
            if(!open) return;
            delete open.data();
            done(found);
        }, Qt::QueuedConnection);
    });
    if(!started) { delete ask; done(QString()); return; }
    QTimer::singleShot(5000, ask, [ask, path, owner] { ask->deleteLater(); explorerShowNotAnswering(path, owner); });
}

#ifdef EXPLORER_TEST_HOOKS
void explorerSetProbeDelayForTests(int ms) { sProbeDelayMs = ms; }
int explorerProbeDelayForTests() { return sProbeDelayMs; }
#endif

}  // namespace PCManFM
