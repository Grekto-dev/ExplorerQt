// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorericonframe.h"
#include <QHash>
#include <QPainter>
#include <QtGlobal>
#include <algorithm>
#include <atomic>

namespace PCManFM {
namespace IconFrame {
namespace {
using Category = IconFrame::Category;
std::atomic<int> g_enabled{-1};   // -1: read the environment once
std::atomic<quint64> g_epoch{1};

const QHash<QString, Category>& table() {
    static const QHash<QString, Category> map = [] {
        QHash<QString, Category> m;
        const std::pair<QString, Category> entries[] = {
#include "explorericonframe_table.inc"
        };
        for(const auto& e : entries) m.insert(e.first, e.second);
        return m;
    }();
    return map;
}
}   // namespace

Category categoryOf(const QString& name) { return table().value(name, Category::None); }

bool enabled() {
    int v = g_enabled.load();
    if(v < 0) {
        v = qEnvironmentVariable("EXPLORER_ICON_FRAME").trimmed() == QLatin1String("0") ? 0 : 1;
        g_enabled.store(v);
    }
    return v != 0;
}
void setEnabled(bool on) { g_enabled.store(on ? 1 : 0); }
void bumpEpoch() { ++g_epoch; }
quint64 epoch() { return g_epoch.load(); }

double frameFraction(Category category, int side) {
    if(category == Category::None) return 1.0;
    // Windows, measured (docs/fidelity/icon-sizing.md): ink 16/16 at 16 px, 22/24 at 24, 28/32 at 32, 42/48, 84/96, 224/256.
    double f;
    if(side <= 16) f = 1.0;
    else if(side <= 24) f = 1.0 - (side - 16) / 8.0 * (1.0 - 0.917);
    else if(side <= 32) f = 0.917 - (side - 24) / 8.0 * (0.917 - 0.875);
    else f = 0.875;
    // programs are drawn wider (96 of 96 in Windows); half the margin here so that they never touch the border above 16 px
    if(category == Category::App && side > 16) f = qMin(f + 0.0625, (side - 2.0) / side);
    return f;
}

QRect inkRect(const QImage& image, int threshold) {
    if(image.isNull()) return {};
    const QImage img = image.format() == QImage::Format_ARGB32_Premultiplied || image.format() == QImage::Format_ARGB32 ? image : image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    int x0 = img.width(), y0 = img.height(), x1 = -1, y1 = -1;
    for(int y = 0; y < img.height(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for(int x = 0; x < img.width(); ++x) {
            if(qAlpha(line[x]) <= threshold) continue;
            x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y);
        }
    }
    return x1 < 0 ? QRect() : QRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

namespace {
QImage square(const QImage& in) { return in.format() == QImage::Format_ARGB32_Premultiplied ? in : in.convertToFormat(QImage::Format_ARGB32_Premultiplied); }

// `img` drawn so that the middle of `ink` (its own ink box) lands in the middle of a side x side image; nothing is resampled (whole pixels).
QImage centred(const QImage& img, const QRect& ink, int side) {
    QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const int dx = qRound(side / 2.0 - (ink.x() + ink.width() / 2.0));
    const int dy = qRound(side / 2.0 - (ink.y() + ink.height() / 2.0));
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(dx, dy, img);
    p.end();
    return out;
}
}   // namespace

QImage normalize(const std::function<QImage(int)>& render, Category category, int side) {
    if(side <= 0) return {};
    QImage base = square(render(side));
    if(category == Category::None || !enabled() || base.isNull()) return base;
    QRect ink = inkRect(base);
    if(ink.isEmpty()) return base;
    const double target = frameFraction(category, side) * side;   // the longest side of the ink, in device pixels
    // The picture of the box is already in the frame (within half a pixel or 1.5 %): only centre it, with the hinted pixels of that very size.
    const auto longest = [](const QRect& r) { return double(qMax(r.width(), r.height())); };
    double k = target / longest(ink);
    if(qAbs(longest(ink) - target) <= qMax(0.5, 0.015 * target)) return centred(base, ink, side);
    // Re-render the SOURCE at the size that makes the ink fit (a vector is redrawn, an .ico frame is the nearest larger one, scaled smoothly).
    // The first guess comes from the ink of the box. Up to 64 px each frame of an .ico has its own hinting and margins, so the size is searched
    // one pixel at a time for the ink nearest to the frame; above that one correction is enough.
    int pixels = qMax(1, qRound(side * k));
    QImage best = square(render(pixels));
    QRect bestInk = inkRect(best);
    if(best.isNull() || bestInk.isEmpty()) return base;
    double bestErr = qAbs(longest(bestInk) - target);
    if(side <= 64) {
        const int dir = longest(bestInk) < target ? 1 : -1;
        int p = pixels;
        for(int step = 0; step < 8 && (bestErr > 0.5 || longest(bestInk) > target + 0.5); ++step) {
            p += dir;
            if(p < 1) break;
            QImage img = square(render(p));
            const QRect r = inkRect(img);
            if(img.isNull() || r.isEmpty()) break;
            const double err = qAbs(longest(r) - target);
            const bool crossed = (dir > 0) == (longest(r) >= target);
            // on a tie the smaller picture wins: the ink never ends up past the frame
            if(err < bestErr || (err == bestErr && longest(r) < longest(bestInk))) { best = img; bestInk = r; bestErr = err; }
            if(crossed) break;
        }
    } else if(bestErr > 0.5) {
        const int next = qMax(1, qRound(pixels * target / longest(bestInk)));
        if(next != pixels) {
            QImage img = square(render(next));
            const QRect r = inkRect(img);
            if(!img.isNull() && !r.isEmpty() && qAbs(longest(r) - target) < bestErr) { best = img; bestInk = r; }
        }
    }
    return centred(best, bestInk, side);
}

}   // namespace IconFrame
}   // namespace PCManFM
