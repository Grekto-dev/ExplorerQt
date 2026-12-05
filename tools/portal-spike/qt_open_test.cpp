// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Qt test client: static QFileDialog. Usage: qt_open_test [open|openmulti|save|dir]
// Prints what the QFileDialog returned and whether the "native" (portal) dialog was used.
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
    // The xdgdesktopportal theme reads FileChooser.version ASYNCHRONOUSLY (qxdgdesktopportaltheme.cpp);
    // without running the event loop first, the 1st dialog falls back to the base theme (GTK3). A real app has already spun the loop.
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
