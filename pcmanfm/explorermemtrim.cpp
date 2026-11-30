// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorermemtrim.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPointer>
#include <QTimer>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace PCManFM {
namespace ExplorerMemTrim {

namespace {
int g_folderDelay = kDefaultDelayMs;
int g_idleDelay = kIdleDelayMs;
int g_count = 0;
bool g_hooked = false;

QTimer* timer() {
    static QPointer<QTimer> t;
    if(!t) {
        QCoreApplication* app = QCoreApplication::instance();
        if(!app) return nullptr;
        t = new QTimer(app);
        t->setSingleShot(true);
        QObject::connect(t.data(), &QTimer::timeout, t.data(), [] { trimNow(); });
    }
    return t.data();
}

void schedule(int delayMs) {
    if(QTimer* t = timer()) {
        // a request that is already waiting keeps the EARLIER deadline's spirit: restarting would postpone a trim for ever under a stream of
        // tab closes, so only (re)start when nothing is pending or the new deadline is sooner
        if(!t->isActive() || t->remainingTime() > delayMs) t->start(delayMs);
    }
}
}  // namespace

bool trimNow() {
    ++g_count;
#if defined(__GLIBC__)
    malloc_trim(0);
    return true;
#else
    return false;
#endif
}

void noteFolderLeft(int rows) {
    if(rows > kBigFolderRows) schedule(g_folderDelay);
}

void noteTabClosed() { schedule(g_folderDelay); }

void onApplicationStateChanged(Qt::ApplicationState state) {
    if(state != Qt::ApplicationActive) schedule(g_idleDelay);
}

void installIdleHook() {
    if(g_hooked || !qGuiApp) return;
    g_hooked = true;
    QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, qGuiApp, [](Qt::ApplicationState s) { onApplicationStateChanged(s); });
}

int trimCountForTests() { return g_count; }
bool trimPendingForTests() { QTimer* t = timer(); return t && t->isActive(); }
void setDelaysForTests(int folderMs, int idleMs) {
    g_folderDelay = folderMs > 0 ? folderMs : kDefaultDelayMs;
    g_idleDelay = idleMs > 0 ? idleMs : kIdleDelayMs;
}

}  // namespace ExplorerMemTrim
}  // namespace PCManFM
