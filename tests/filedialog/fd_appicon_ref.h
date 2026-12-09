// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// Reference of the file dialog's icon tests: the packaged application icon (packaging/icons/qt/explorerqt.svg: the copy QtSvg can draw of the folder
// whose blue handle is a penguin's face) rendered straight by QtSvg at a device size, and a mean per-channel difference. Nothing here goes through the app's own icon code (ExplorerAppIcon).
#pragma once

#include <QImage>
#include <QPainter>
#include <QSize>
#include <QString>
#include <QSvgRenderer>

namespace FdAppIconRef {

inline QImage packaged(const QSize& size) {
    QSvgRenderer renderer(QStringLiteral(EXPLORER_APP_ICON_SVG));
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    renderer.render(&painter);
    return image;
}

// Mean absolute difference per channel (0..255) over premultiplied ARGB; 1e9 when the sizes differ.
inline double meanDifference(const QImage& a, const QImage& b) {
    const QImage x = a.convertToFormat(QImage::Format_ARGB32_Premultiplied), y = b.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if(x.isNull() || x.size() != y.size()) return 1e9;
    qint64 sum = 0;
    for(int row = 0; row < x.height(); ++row) {
        const uchar* p = x.constScanLine(row);
        const uchar* q = y.constScanLine(row);
        for(int i = 0; i < x.width() * 4; ++i) sum += qAbs(int(p[i]) - int(q[i]));
    }
    return double(sum) / (double(x.width()) * x.height() * 4);
}

}  // namespace FdAppIconRef
