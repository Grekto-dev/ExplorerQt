// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Not a test: the measured inventory of docs/fidelity/icon-sizing.md. Draws every role of tools/icons/role_sources.py --json through the app's own
// icon engine (ExplorerIcons::icon, the path of every surface) in the themes windows / fluent, light / dark, at the sizes of the file views, and
// measures the ink of each picture (alpha > 16): box, area, centre of mass. One CSV row per picture, and one contact sheet PNG per theme.
//   iconsheet <roles.json> <icons-windows cache dir> <out dir> [dprs, default 1]
// EXPLORER_ICON_FRAME=0 draws what the layers give on their own (the "before").
#include "explorericonframe.h"
#include "explorericons.h"
#include "explorerwindowsicons.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPalette>
#include <cstdio>

using namespace PCManFM;

namespace {
QPalette palette(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    if(argc < 4) { std::fprintf(stderr, "usage: iconsheet <roles.json> <icons-windows dir> <out dir> [dprs]\n"); return 2; }
    QFile in(QString::fromLocal8Bit(argv[1]));
    if(!in.open(QIODevice::ReadOnly)) return 2;
    const QJsonArray roles = QJsonDocument::fromJson(in.readAll()).object().value(QStringLiteral("roles")).toArray();
    const QString out = QString::fromLocal8Bit(argv[3]);
    QDir().mkpath(out);
    WindowsIcons::setCacheRootForTest(QString::fromLocal8Bit(argv[2]));
    QString why;
    if(!WindowsIcons::load(&why, false)) { std::fprintf(stderr, "cache refused: %s\n", qPrintable(why)); return 3; }
    QList<double> dprs{1.0};
    if(argc > 4) { dprs.clear(); for(const QString& d : QString::fromLocal8Bit(argv[4]).split(QLatin1Char(','))) dprs << d.toDouble(); }
    const QList<int> sizes{16, 24, 32, 48, 96, 106, 256};
    QFile csv(out + QStringLiteral("/measure.csv"));
    if(!csv.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 2;
    csv.write("theme,scheme,role,category,frame,layer,size,dpr,box,ink_x,ink_y,ink_w,ink_h,w_frac,h_frac,area_frac,cx,cy\n");
    for(const bool windows : {true, false}) {
        ExplorerIcons::setWindowsSetPreferred(windows);
        for(const bool dark : {false, true}) {
            QApplication::setPalette(palette(dark));
            ExplorerIcons::installTheme();
            const QString themeName = windows ? QStringLiteral("windows") : QStringLiteral("fluent");
            const QString scheme = dark ? QStringLiteral("dark") : QStringLiteral("light");
            // contact sheet: file-ish roles (rows) x sizes (columns), every cell its picture on a box outline
            QList<QJsonObject> shown;
            for(const QJsonValue& v : roles) {
                const QJsonObject o = v.toObject();
                if(ExplorerIcons::icon(o.value(QStringLiteral("role")).toString()).isNull()) continue;
                if(IconFrame::categoryOf(o.value(QStringLiteral("role")).toString()) != IconFrame::Category::None || o.value(QStringLiteral("category")).toString() == QLatin1String("tipos-de-arquivo")) shown << o;
            }
            const int cols = sizes.size(), cell = 110, label = 150;
            QImage sheet(label + cols * cell, shown.size() * cell + 4, QImage::Format_ARGB32_Premultiplied);
            sheet.fill(palette(dark).color(QPalette::Window));
            QPainter painter(&sheet);
            painter.setPen(palette(dark).color(QPalette::WindowText));
            int row = 0;
            for(const QJsonValue& v : roles) {
                const QJsonObject o = v.toObject();
                const QString role = o.value(QStringLiteral("role")).toString();
                const QIcon icon = ExplorerIcons::icon(role);
                if(icon.isNull()) continue;
                const auto category = IconFrame::categoryOf(role);
                const char* catName = category == IconFrame::Category::Sheet ? "sheet" : category == IconFrame::Category::Folder ? "folder" : category == IconFrame::Category::Device ? "device" : category == IconFrame::Category::App ? "app" : "none";
                const QString layer = windows ? (ExplorerIcons::hasWindowsArt(role) ? QStringLiteral("hayden") : ExplorerIcons::hasRedrawnArt(role) ? QStringLiteral("redrawn") : QStringLiteral("fluent")) : QStringLiteral("fluent");
                const bool inSheet = row < shown.size() && shown[row].value(QStringLiteral("role")).toString() == role;
                if(inSheet) painter.drawText(4, row * cell + 20, role + QLatin1Char(' ') + QLatin1String(catName));
                for(int si = 0; si < sizes.size(); ++si) for(const double dpr : dprs) {
                    const int box = qRound(sizes[si] * dpr);
                    const QImage img = icon.pixmap(QSize(sizes[si], sizes[si]), dpr).toImage().convertToFormat(QImage::Format_ARGB32);
                    const QRect ink = IconFrame::inkRect(img);
                    double area = 0, sx = 0, sy = 0;
                    for(int y = 0; y < img.height(); ++y) { const QRgb* l = reinterpret_cast<const QRgb*>(img.constScanLine(y)); for(int x = 0; x < img.width(); ++x) if(qAlpha(l[x]) > 16) { area += 1; sx += x + 0.5; sy += y + 0.5; } }
                    const double W = img.width(), H = img.height();
                    csv.write(QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13,%14,%15,%16,%17,%18\n").arg(themeName, scheme, role, QLatin1String(catName), QString::number(IconFrame::frameFraction(category, box), 'f', 3), layer)
                              .arg(sizes[si]).arg(dpr).arg(box).arg(ink.x()).arg(ink.y()).arg(ink.width()).arg(ink.height())
                              .arg(ink.isEmpty() ? 0 : ink.width() / W, 0, 'f', 3).arg(ink.isEmpty() ? 0 : ink.height() / H, 0, 'f', 3)
                              .arg(area / (W * H), 0, 'f', 3).arg(area ? sx / area / W : 0, 0, 'f', 3).arg(area ? sy / area / H : 0, 0, 'f', 3).toUtf8());
                    if(inSheet && dpr == dprs.first()) {
                        const int x = label + si * cell + (cell - sizes[si]) / 2, y = row * cell + (cell - sizes[si]) / 2;
                        painter.setPen(QColor(255, 0, 255, 90));
                        painter.drawRect(x - 1, y - 1, sizes[si] + 1, sizes[si] + 1);
                        painter.drawImage(x, y, img);
                        painter.setPen(palette(dark).color(QPalette::WindowText));
                    }
                }
                if(inSheet) ++row;
            }
            // The path the file views took BEFORE wave 25: libfm looked the freedesktop name up in the generated theme (QIcon::fromTheme), where an
            // .ico frame is a fixed-size entry that Qt never enlarges: a 64 px frame stays 64 px in a 106 px box.
            if(qEnvironmentVariableIsSet("ICONSHEET_THEME_PATH") && !dark) {
                QFile tcsv(out + QStringLiteral("/measure-theme-%1.csv").arg(themeName));
                if(tcsv.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    tcsv.write("theme,role,size,box,ink_w,ink_h,w_frac,h_frac\n");
                    for(const QJsonValue& v : roles) {
                        const QString role = v.toObject().value(QStringLiteral("role")).toString();
                        const QIcon icon = QIcon::fromTheme(role);
                        if(icon.isNull()) continue;
                        for(const int side : sizes) {
                            const QImage img = icon.pixmap(QSize(side, side)).toImage().convertToFormat(QImage::Format_ARGB32);
                            const QRect ink = IconFrame::inkRect(img);
                            tcsv.write(QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8\n").arg(themeName, role).arg(side).arg(img.width()).arg(ink.width()).arg(ink.height())
                                           .arg(ink.isEmpty() ? 0 : double(ink.width()) / img.width(), 0, 'f', 3).arg(ink.isEmpty() ? 0 : double(ink.height()) / img.height(), 0, 'f', 3).toUtf8());
                        }
                    }
                }
            }
            // the strip of the file types of the user's screenshot (and a few neighbours), at 96 / 48 / 24 px
            {
                const QStringList key{QStringLiteral("video"), QStringLiteral("pdf"), QStringLiteral("file-ps1"), QStringLiteral("text-document"), QStringLiteral("audio"), QStringLiteral("image"),
                                      QStringLiteral("document-word"), QStringLiteral("spreadsheet"), QStringLiteral("presentation"), QStringLiteral("code"), QStringLiteral("document-generic"),
                                      QStringLiteral("shortcut"), QStringLiteral("executable"), QStringLiteral("file-bat"), QStringLiteral("archive"), QStringLiteral("folder"),
                                      QStringLiteral("drive"), QStringLiteral("computer"), QStringLiteral("recycle-bin-empty")};
                const QList<int> rowSizes{96, 48, 24};
                QImage strip(key.size() * 112, 112 + 64 + 40 + 20, QImage::Format_ARGB32_Premultiplied);
                strip.fill(palette(dark).color(QPalette::Window));
                QPainter sp(&strip);
                int y = 4;
                for(const int side : rowSizes) {
                    for(int i = 0; i < key.size(); ++i) {
                        const QIcon icon = ExplorerIcons::icon(key[i]);
                        if(icon.isNull()) continue;
                        const int x = i * 112 + (112 - side) / 2;
                        sp.setPen(QColor(255, 0, 255, 110));
                        sp.drawRect(x - 1, y - 1, side + 1, side + 1);
                        sp.drawImage(x, y, icon.pixmap(QSize(side, side), 1.0).toImage());
                    }
                    y += side + 8;
                }
                sp.end();
                strip.save(QStringLiteral("%1/strip-%2-%3.png").arg(out, themeName, scheme));
            }
            painter.end();
            sheet.save(QStringLiteral("%1/sheet-%2-%3.png").arg(out, themeName, scheme));
            std::printf("%s %s: %lld rows in the sheet\n", qPrintable(themeName), qPrintable(scheme), qint64(row));
        }
    }
    return 0;
}
