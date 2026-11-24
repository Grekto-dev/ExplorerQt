// SPDX-License-Identifier: GPL-2.0-or-later
// Rasterises SVG files the way the application does: QIcon(file) -> QSvgIconEngine (QtSvg) -> pixmap(size), as in
// ThemedSvgEngine::rasterize() (pcmanfm/explorericons.cpp), and writes each result as an ARGB PNG.  QtSvg is the renderer of the
// product, so this is the only renderer that proves what the user sees: rsvg/cairosvg honour constructs (clip-path, mask,
// filters, ...) that QtSvg 6.8 ignores or draws differently.
//
// Build (the tests/icons CMake does this for the `clean-d1-qt` / `clean-qtsvg-subset` tests; by hand:)
//   g++ -fPIC -std=c++17 qt_svg_raster.cpp -o qt_svg_raster -I$QT/include -I$QT/include/QtCore -I$QT/include/QtGui
//       -L$QT/lib -lQt6Gui -lQt6Core -Wl,-rpath,$QT/lib
// Run:  QT_QPA_PLATFORM=offscreen QT_PLUGIN_PATH=$QT/plugins qt_svg_raster <jobs.tsv>
// jobs.tsv: one job per line, tab separated: <in.svg> <out.png> <width> <height> [<dpr>]   (dpr default 1; the pixmap holds width*dpr px)
// Prints "<out.png> <w>x<h> engine=<name>" per job; exits non-zero when anything could not be loaded or written.
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QStringList>
#include <QTextStream>
#include <cstdio>

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if(argc != 2) {
        std::fprintf(stderr, "usage: %s jobs.tsv\n", argv[0]);
        return 2;
    }
    QFile jobs(QString::fromLocal8Bit(argv[1]));
    if(!jobs.open(QIODevice::ReadOnly | QIODevice::Text)) {
        std::fprintf(stderr, "cannot open %s\n", argv[1]);
        return 2;
    }
    QTextStream in(&jobs);
    int failures = 0, count = 0;
    while(!in.atEnd()) {
        const QString line = in.readLine();
        if(line.trimmed().isEmpty()) continue;
        const QStringList f = line.split(QLatin1Char('\t'));
        if(f.size() < 4) { std::fprintf(stderr, "bad job line: %s\n", qPrintable(line)); ++failures; continue; }
        const QIcon icon(f[0]);
        if(icon.isNull()) { std::fprintf(stderr, "cannot load %s\n", qPrintable(f[0])); ++failures; continue; }
        const qreal dpr = f.size() > 4 ? f[4].toDouble() : 1.0;
        QImage img = icon.pixmap(QSize(f[2].toInt(), f[3].toInt()), dpr, QIcon::Normal, QIcon::Off).toImage().convertToFormat(QImage::Format_ARGB32);
        img.setDevicePixelRatio(1.0);
        if(img.isNull() || !img.save(f[1], "PNG")) { std::fprintf(stderr, "cannot write %s\n", qPrintable(f[1])); ++failures; continue; }
        std::printf("%s %dx%d\n", qPrintable(f[1]), img.width(), img.height());
        ++count;
    }
    std::fprintf(stderr, "qt_svg_raster: %d rendered with Qt %s, %d failed\n", count, qVersion(), failures);
    return failures ? 1 : 0;
}
