// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerzoom.h"

#include <QList>
#include <QWheelEvent>
#include <cmath>
#include <iterator>

namespace PCManFM {
namespace ExplorerZoom {

// 16 * 16^(position / 78), rounded up: 16 px at 0, 256 px at 78
int sizeAt(int position) {
    return int(std::ceil(16.0 * std::exp2(4.0 * qBound(0, position, kPositions) / kPositions) - 1e-9));
}

int positionOf(int px) {
    return qBound(0, int(std::floor(kPositions * std::log2(qBound(16, px, 256) / 16.0) / 4.0 + 1e-9)), kPositions);
}

QByteArray modeOfSize(int px) {
    return px <= 32 ? "s" : px < 72 ? "m" : px < 176 ? "l" : "xl";
}

QByteArray layoutOf(const QByteArray& mode) { return mode == "m" || mode == "l" || mode == "xl" ? QByteArray("icons") : mode; }

// the modes under the smallest icons, from the nearest one down
static const QByteArray kBelow[] = {"list", "details", "tiles", "content"};
static constexpr int kBelowCount = int(std::size(kBelow));

static int belowIndex(const QByteArray& mode) {
    for(int i = 0; i < kBelowCount; ++i) if(mode == kBelow[i]) return i;
    return -1;   // a mode with a size
}

std::optional<Stop> walk(const Stop& from, int steps, const std::function<bool(const QByteArray& mode)>& has) {
    Stop now = from;
    for(int n = qAbs(steps); n > 0; --n) {
        const int below = belowIndex(now.mode);
        if(below < 0 && !(steps < 0 && now.px <= 16)) {
            const int px = sizeAt(positionOf(now.px) + (steps > 0 ? kNotchPositions : -kNotchPositions));
            if(px == now.px) break;
            now = {modeOfSize(px), px};
            continue;
        }
        int i = below;
        do i += steps > 0 ? -1 : 1; while(i >= 0 && i < kBelowCount && !has(kBelow[i]));
        if(i >= kBelowCount) break;
        now = i < 0 ? Stop{modeOfSize(16), 16} : Stop{kBelow[i], 0};
    }
    return now == from ? std::nullopt : std::optional(now);
}

std::optional<Stop> walkNamed(const QByteArray& from, int steps) {
    static const QList<QByteArray> way{"content", "tiles", "details", "list", "s", "m", "l", "xl"};
    const int at = int(way.indexOf(from));
    const int to = at < 0 ? at : qBound(0, at + steps, int(way.size()) - 1);
    return to == at ? std::nullopt : std::optional(Stop{way.at(to), 0});
}

int Wheel::feed(const QWheelEvent& event) {
    if(event.phase() == Qt::ScrollBegin || event.phase() == Qt::ScrollEnd || event.phase() == Qt::ScrollMomentum) rest_ = 0;
    const int delta = event.angleDelta().y();
    if(delta == 0 || event.phase() == Qt::ScrollEnd || event.phase() == Qt::ScrollMomentum) return 0;
    if((delta > 0) != (rest_ > 0) || !last_.isValid() || last_.elapsed() > kRestMs) rest_ = 0;
    last_.start();
    rest_ += delta;
    if(std::abs(rest_) < kNotch) return 0;
    rest_ = std::abs(delta) < kNotch ? rest_ % kNotch : 0;
    return delta > 0 ? 1 : -1;
}

bool wants(const QWheelEvent& event) {
    return event.modifiers().testFlag(Qt::ControlModifier);
}

}   // namespace ExplorerZoom
}   // namespace PCManFM
