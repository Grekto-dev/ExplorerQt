// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Probe for tests/dialogs/dialogs_x11.py: an owner window and one of the framed dialogs (batch L8) exec()'d over it. Prints "RESULT <n>" when it
// closes and exits; the script drives it through a private X server. Not part of the product.
#include "explorerchooser.h"
#include "explorerframeddialog.h"
#include "explorerproperties.h"

#include <QApplication>
#include <QPushButton>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QString kind = QStringLiteral("framed");
    bool dark = false;
    for(int i = 1; i < argc; ++i) {
        if(!std::strncmp(argv[i], "--kind=", 7)) kind = QString::fromLocal8Bit(argv[i] + 7);
        else if(!std::strcmp(argv[i], "--dark")) dark = true;
    }
    if(dark) {
        QPalette pal;
        pal.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); pal.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        app.setPalette(pal);
    }
    if(kind == QLatin1String("other")) {   // another application's window: what takes the focus away from the chooser
        QWidget other;
        other.setWindowTitle(QStringLiteral("Outro"));
        other.setGeometry(760, 100, 300, 200);
        other.show();
        return app.exec();
    }
    QWidget owner;
    owner.setWindowTitle(QStringLiteral("Dono"));
    owner.setGeometry(60, 60, 640, 420);
    owner.show();
    QTimer::singleShot(400, [&] {
        int r = 0;
        if(kind == QLatin1String("chooser")) {
            ExplorerAppChooser c(&owner, QStringLiteral("Selecione um aplicativo para abrir este .zzz arquivo"), ExplorerAppChooser::Mode::AlwaysOrOnce, dark);
            QList<ExplorerAppChooser::Entry> apps;
            for(const char* n : {"Bloco de notas", "Versão Prévia do Windows Media Player", "Editor de texto"}) apps.push_back({QString::fromUtf8(n), QIcon::fromTheme(QStringLiteral("text-x-generic")), {}});
            c.setApps(apps);
            c.setMoreProvider([] { return QList<ExplorerAppChooser::Entry>(); });
            c.setBrowseProvider([] { return ExplorerAppChooser::Entry(); });
            QTimer::singleShot(500, &c, [&c] {
                std::printf("ALPHA %d FOCUS %s\n", c.windowHandle() ? c.windowHandle()->format().alphaBufferSize() : -1, c.focusWidget() ? qPrintable(c.focusWidget()->objectName()) : "none");
                std::fflush(stdout);
            });
            r = c.exec() == QDialog::Accepted ? 1 + int(c.choice()) : 0;
        } else if(kind == QLatin1String("attributes")) {
            r = PCManFM::ExplorerProps::askRecursiveAttributes(&owner, true);
        } else {
            ExplorerFramedDialog d(&owner, QStringLiteral("Permissões para teste.zzz"), ExplorerFramedDialog::classicTheme());
            d.setClientSize(QSize(340, 160));
            auto* ok = new QPushButton(QStringLiteral("OK"), d.client());
            ok->setGeometry(170, 120, 75, 23);
            ok->setDefault(true);
            auto* cancel = new QPushButton(QStringLiteral("Cancelar"), d.client());
            cancel->setGeometry(255, 120, 75, 23);
            QObject::connect(ok, &QPushButton::clicked, &d, &QDialog::accept);
            QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
            QTimer::singleShot(500, &d, [&d] {
                std::printf("ALPHA %d FOCUS %s\n", d.windowHandle() ? d.windowHandle()->format().alphaBufferSize() : -1, d.focusWidget() ? qPrintable(d.focusWidget()->objectName()) : "none");
                std::fflush(stdout);
            });
            r = d.exec() == QDialog::Accepted ? 1 : 0;
        }
        std::printf("RESULT %d\n", r);
        std::fflush(stdout);
        app.quit();
    });
    return app.exec();
}
