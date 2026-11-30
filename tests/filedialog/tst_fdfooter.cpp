// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-2c (footer: name, type, buttons, autocomplete, boxes): L0 scaffold. The batch writes its RED slots here BEFORE explorerfdfooter.cpp.
#include "explorerfdfooter.h"

#include <QtTest>

class TstFdFooter : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void scaffoldLinks() {
        ExplorerFdFooter footer;
        footer.setFileName(QStringLiteral("a.txt"));
        QCOMPARE(footer.fileName(), QStringLiteral("a.txt"));
    }
};

QTEST_MAIN(TstFdFooter)
#include "tst_fdfooter.moc"
