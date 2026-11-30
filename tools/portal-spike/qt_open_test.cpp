// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Cliente Qt de teste: QFileDialog estático. Uso: qt_open_test [open|openmulti|save|dir]
// Imprime o que o QFileDialog devolveu e se o diálogo "nativo" (portal) foi usado.
#include <QApplication>
#include <QFileDialog>
#include <QTimer>
#include <QDebug>
#include <QStringList>
#include <QElapsedTimer>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#ifdef HAVE_QPA
#include <qpa/qplatformtheme.h>
#include <private/qguiapplication_p.h>
#endif

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTimer::singleShot(30000, &app, [] { fprintf(stderr, "WATCHDOG 30s: sem resposta\n"); _exit(9); });
    const char *mode = argc > 1 ? argv[1] : "open";
    fprintf(stderr, "Qt %s platform=%s\n", qVersion(), qPrintable(QGuiApplication::platformName()));
#ifdef HAVE_QPA
    if (auto *th = QGuiApplicationPrivate::platformTheme())
        fprintf(stderr, "platformTheme name=%s usePlatformNativeDialog(FileDialog)=%d\n",
                qPrintable(th->name()), th->usePlatformNativeDialog(QPlatformTheme::FileDialog));
#endif
    // O tema xdgdesktopportal lê FileChooser.version de forma ASSÍNCRONA (qxdgdesktopportaltheme.cpp);
    // sem rodar o event loop antes, o 1o diálogo cai no tema base (GTK3). Um app real já girou o loop.
    if (qEnvironmentVariableIsEmpty("SPIKE_NO_WARMUP")) {
        QElapsedTimer et; et.start();
        while (et.elapsed() < 600) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    QString sel;
    QStringList many;
    if (!strcmp(mode, "open"))
        sel = QFileDialog::getOpenFileName(nullptr, "Abrir (Qt spike)", "/home/pedro",
                                           "Texto (*.txt *.md);;Todos (*)");
    else if (!strcmp(mode, "openmulti"))
        many = QFileDialog::getOpenFileNames(nullptr, "Abrir vários (Qt spike)", "/home/pedro", "Todos (*)");
    else if (!strcmp(mode, "save"))
        sel = QFileDialog::getSaveFileName(nullptr, "Salvar (Qt spike)", "/home/pedro/novo.txt", "Texto (*.txt)");
    else
        sel = QFileDialog::getExistingDirectory(nullptr, "Pasta (Qt spike)", "/home/pedro");
    for (const QString &s : many) printf("RESULT %s\n", qPrintable(s));
    printf("RESULT %s\n", qPrintable(sel));
    return 0;
}
