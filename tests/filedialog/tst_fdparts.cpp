// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-2b (address bar + navigation pane + view + command bar): L0 scaffold. The batch writes its RED slots here BEFORE explorerfdparts.cpp.
#include "explorerfdparts.h"

#include <QtTest>

class TstFdParts : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void scaffoldLinks() {
        ExplorerFdParts parts;
        parts.setDirectory(QStringLiteral("/tmp"));
        QCOMPARE(parts.directory(), QStringLiteral("/tmp"));
    }
};

QTEST_MAIN(TstFdParts)
#include "tst_fdparts.moc"
