// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-1 (logic core, no GUI): L0 scaffold. The batch writes its RED table here BEFORE the bodies of pcmanfm/explorerfdcore.cpp.
#include "explorerfdcore.h"

#include <QtTest>

class TstFdCore : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void scaffoldLinks() {
        bool ok = true;
        QString why;
        Q_UNUSED(ExplorerFd::parseNameFilters(QStringList(), false));
        Q_UNUSED(ExplorerFd::splitTypedNames(QString(), &ok));
        Q_UNUSED(ExplorerFd::validComponent(QString(), &why));
        Q_UNUSED(ExplorerFd::resolveTyped(QString(), QString(), ExplorerFd::FileMode::AnyFile, ExplorerFd::AcceptMode::AcceptOpen,
                                          ExplorerFd::Fs::real(), ExplorerFd::Policy()));
        Q_UNUSED(ExplorerFd::overwritePolicy(ExplorerFd::FileFacts(), true));
        Q_UNUSED(ExplorerFd::commit(QStringList(), QList<ExplorerFd::Confirmation>(), ExplorerFd::FileMode::AnyFile,
                                    ExplorerFd::AcceptMode::AcceptSave, true, ExplorerFd::Fs::real()));
        QVERIFY(true);
    }
};

QTEST_APPLESS_MAIN(TstFdCore)
#include "tst_fdcore.moc"
