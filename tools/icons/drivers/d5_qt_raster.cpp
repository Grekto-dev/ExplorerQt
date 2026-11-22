// SPDX-License-Identifier: GPL-2.0-or-later
// Rasterises an SVG the way the app does (QIcon -> QSvgIconEngine -> pixmap(16x16 logical, dpr)) and writes it as an ARGB PNG.
// Measurement helper of d5_sort_contrast.py; not part of the product build.
//   g++ -fPIC -std=c++17 d5_qt_raster.cpp -o d5_qt_raster -I$QT/include -I$QT/include/QtCore -I$QT/include/QtGui \
//       -L$QT/lib -lQt6Gui -lQt6Core -Wl,-rpath,$QT/lib          (QT=<Qt 6 prefix>)
//   QT_QPA_PLATFORM=offscreen QT_PLUGIN_PATH=$QT/plugins ./d5_qt_raster <dpr> in.svg out.png [in.svg out.png ...]
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <cstdio>

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if(argc < 4 || argc % 2 != 0) { std::fprintf(stderr, "usage: %s dpr in.svg out.png [in.svg out.png ...]\n", argv[0]); return 2; }
    const double dpr = QString::fromLocal8Bit(argv[1]).toDouble();
    for(int i = 2; i < argc; i += 2) {
        const QIcon icon(QString::fromLocal8Bit(argv[i]));
        if(icon.isNull()) { std::fprintf(stderr, "cannot load %s\n", argv[i]); return 1; }
        QImage img = icon.pixmap(QSize(16, 16), dpr, QIcon::Normal, QIcon::Off).toImage().convertToFormat(QImage::Format_ARGB32);
        img.setDevicePixelRatio(1.0);
        if(img.isNull() || !img.save(QString::fromLocal8Bit(argv[i + 1]), "PNG")) return 1;
        std::printf("%dx%d\n", img.width(), img.height());
    }
    return 0;
}
