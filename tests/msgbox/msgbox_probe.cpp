// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Probe for tests/msgbox/msgbox_x11.py: an owner window and a REAL QMessageBox exec()'d on top of it, dressed by ExplorerMessageBoxFilter.
// Prints "RESULT <button id>" when the box closes and exits; the script drives it through a private X server. Not part of the product.
#include "explorermessagebox.h"

#include <QApplication>
#include <QMessageBox>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QString kind = QStringLiteral("question");
    for(int i = 1; i < argc; ++i) if(!std::strncmp(argv[i], "--kind=", 7)) kind = QString::fromLocal8Bit(argv[i] + 7);
    ExplorerMessageBoxFilter::install(&app);
    QWidget owner;
    owner.setWindowTitle(QStringLiteral("Dono"));
    owner.setGeometry(60, 60, 420, 300);
    owner.show();
    QTimer::singleShot(400, [&] {
        QMessageBox box(&owner);
        box.setWindowTitle(QStringLiteral("Título"));
        box.setText(QStringLiteral("Deseja salvar as alterações?"));
        if(kind == QLatin1String("question")) { box.setIcon(QMessageBox::Question); box.setStandardButtons(QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel); box.setDefaultButton(QMessageBox::Yes); }
        else if(kind == QLatin1String("error")) { box.setIcon(QMessageBox::Critical); box.setStandardButtons(QMessageBox::Ok); }
        else if(kind == QLatin1String("warning")) { box.setIcon(QMessageBox::Warning); box.setStandardButtons(QMessageBox::Yes | QMessageBox::No); }
        else { box.setIcon(QMessageBox::Information); box.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel); }
        QTimer::singleShot(500, &box, [&box] {   // what the window was created with (the script compares it with the X11 visual depth)
            std::printf("ALPHA %d TRANSLUCENT %d VISIBLE %d CREATED %d WINID %llx\n", box.windowHandle() ? box.windowHandle()->format().alphaBufferSize() : -1, int(box.testAttribute(Qt::WA_TranslucentBackground)), int(box.isVisible()), int(box.testAttribute(Qt::WA_WState_Created)), (unsigned long long)box.winId());
            std::fflush(stdout);
        });
        const int r = box.exec();
        std::printf("RESULT %d\n", r);
        std::fflush(stdout);
        app.quit();
    });
    return app.exec();
}
