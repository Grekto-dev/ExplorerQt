// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-4 (fidelity / robustness: pixels, focus, Tab order, text fit, DPR x font x theme): L0 scaffold. FD-4 adds the DPR / font CTest matrix
// (like dialogskin-*) in tests/filedialog/CMakeLists.txt once FD-2a/b/c have a first version.
#include "explorerfiledialog.h"

#include <QtTest>

class TstFdLook : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void scaffoldLinks() { QVERIFY(true); }
};

QTEST_MAIN(TstFdLook)
#include "tst_fdlook.moc"
