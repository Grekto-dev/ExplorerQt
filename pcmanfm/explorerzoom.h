// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Ctrl + mouse wheel changes the size of the icons, then the view mode (docs/fidelity/ctrl-wheel-zoom.md: measured on Windows 11).
// The ONE place of the sequence; the folder views, This PC and the Open/Save dialog walk it, each leaving out what it does not have.
#ifndef EXPLORERZOOM_H
#define EXPLORERZOOM_H

#include <QByteArray>
#include <QElapsedTimer>
#include <functional>
#include <optional>

class QWheelEvent;

namespace PCManFM {

namespace ExplorerZoom {

struct Stop {
    QByteArray mode;   // explorerViewModeSpec id
    int px = 0;        // edge of the icons
    bool operator==(const Stop& other) const = default;
};

// The sizes are positions 0..kPositions on a logarithmic scale from 16 to 256 px; a notch is two positions. (All the 241 sizes from 16 to 256 were
// measured one notch up and one notch down: this is the rule that gives every one of them.)
inline constexpr int kPositions = 78, kNotchPositions = 2;
int sizeAt(int position);
int positionOf(int px);   // the last position that is not bigger than px

// The row of the View menu a size belongs to: up to 32 px "s" (the name beside the icon), from 33 px on the name is under it.
QByteArray modeOfSize(int px);

// The sizes from 33 px on are one layout, whatever row of the menu they belong to; every other mode is its own.
QByteArray layoutOf(const QByteArray& mode);

// Where `steps` notches (> 0: away from the user, bigger) lead from `from`. Below 16 px come List, Details, Tiles and Content; a mode `has` answers false for
// is passed over. Nothing at the ends of the way.
std::optional<Stop> walk(const Stop& from, int steps, const std::function<bool(const QByteArray& mode)>& has);
// The same way over named modes only (a page that has a layout per mode and no sizes in between).
std::optional<Stop> walkNamed(const QByteArray& from, int steps);

// Turns wheel events into steps: -1, 0 or 1 per event. Windows makes one step per wheel message whatever its delta (measured: 30 and 600 alike), and so does
// a whole notch (120) or more here. Smaller deltas add up to a notch first, which Windows does not do: on Linux a high resolution wheel or a touchpad sends
// many of them for one turn. What is left over is forgotten when the direction changes, when the wheel rests, and when a touchpad gesture ends; the
// momentum after a gesture does nothing.
class Wheel {
public:
    int feed(const QWheelEvent& event);
    void reset() { rest_ = 0; }
    static constexpr int kNotch = 120, kRestMs = 1000;
private:
    int rest_ = 0;
    QElapsedTimer last_;
};

// Ctrl held: the event is a size change, not a scroll.
bool wants(const QWheelEvent& event);

}   // namespace ExplorerZoom
}   // namespace PCManFM

#endif
