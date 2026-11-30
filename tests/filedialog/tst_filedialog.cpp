// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-2a (dialog shell, API / states): L0 scaffold. The batch writes its RED slots here BEFORE pcmanfm/explorerfiledialog.cpp.
#include "explorerfiledialog.h"

#include <QtTest>

class TstFileDialog : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void scaffoldLinks() {
        ExplorerFileDialog dlg(nullptr, QStringLiteral("t"));
        dlg.setFileMode(QFileDialog::ExistingFile);
        QCOMPARE(dlg.property("explorerFileDialog").toBool(), true);
        QCOMPARE(dlg.exec(), int(QDialog::Rejected));
        QVERIFY(ExplorerFileDialog::getOpenFileName().isEmpty());
    }
};

QTEST_MAIN(TstFileDialog)
#include "tst_filedialog.moc"
