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
    QString kind = QStringLiteral("question"), icon, buttons;
    bool dark = false;
    for(int i = 1; i < argc; ++i) {
        if(!std::strncmp(argv[i], "--kind=", 7)) kind = QString::fromLocal8Bit(argv[i] + 7);
        else if(!std::strncmp(argv[i], "--icon=", 7)) icon = QString::fromLocal8Bit(argv[i] + 7);          // info | warning | error | question (the matrix mode)
        else if(!std::strncmp(argv[i], "--buttons=", 10)) buttons = QString::fromLocal8Bit(argv[i] + 10);   // ok | okcancel | yesno | yesnocancel
        else if(!std::strcmp(argv[i], "--dark")) dark = true;
    }
    if(dark) {   // a dark application palette: the Win32 box must stay light
        QPalette pal;
        pal.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); pal.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        app.setPalette(pal);
    }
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
            std::printf("FOCUS %s\n", box.focusWidget() ? qPrintable(box.focusWidget()->objectName()) : "none");
            std::fflush(stdout);
        });
        if(!icon.isEmpty()) {
            box.setIcon(icon == QLatin1String("warning") ? QMessageBox::Warning : icon == QLatin1String("error") ? QMessageBox::Critical
                        : icon == QLatin1String("question") ? QMessageBox::Question : QMessageBox::Information);
            box.setText(QStringLiteral("Texto curto."));
            box.setStandardButtons(buttons == QLatin1String("okcancel") ? QMessageBox::Ok | QMessageBox::Cancel
                                   : buttons == QLatin1String("yesno") ? QMessageBox::Yes | QMessageBox::No
                                   : buttons == QLatin1String("yesnocancel") ? QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel : QMessageBox::Ok);
            box.setDefaultButton(QMessageBox::NoButton);
        }
        const int r = box.exec();
        std::printf("RESULT %d\n", r);
        std::fflush(stdout);
        app.quit();
    });
    return app.exec();
}
