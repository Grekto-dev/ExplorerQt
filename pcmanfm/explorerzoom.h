// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Ctrl + mouse wheel changes the size of the icons, then the view mode (docs/fidelity/ctrl-wheel-zoom.md: measured on Windows 11).
// The ONE place of the sequence; the folder views, This PC and the Open/Save dialog walk it, each leaving out what it does not have.
#ifndef EXPLORERZOOM_H
#define EXPLORERZOOM_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QImage>
#include <QItemSelection>
#include <QPointer>
#include <QScrollBar>
#include <functional>
#include <memory>
#include <optional>

class QAbstractItemView;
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

// The row of the View menu that is marked for a size: the biggest named size that is not bigger (44 px is "Small icons", 239 px "Large icons").
QByteArray modeOfSize(int px);
// `px` when icons of `mode` can have that size, else 0 (the size of the mode): what is read from a file may be left from another mode
int sizeIn(const QByteArray& mode, int px);

// How a stop is laid out. The name is under the icon from 33 px on, whatever row of the menu is marked, and beside it up to 32 px; every other mode is a
// layout of its own.
inline constexpr int kFirstIconsPx = 33;
QByteArray layoutOf(const Stop& stop);

// Where `steps` notches (> 0: away from the user, bigger) lead from `from`. Below 16 px come List, Details, Tiles and Content; a mode `has` answers false for
// is passed over. Nothing at the ends of the way.
std::optional<Stop> walk(const Stop& from, int steps, const std::function<bool(const QByteArray& mode)>& has);
// The same way over named modes only (a page that has a layout per mode and no sizes in between).
std::optional<Stop> walkNamed(const QByteArray& from, int steps);

// Turns wheel events into steps: -1, 0 or 1 per event. Windows makes one step per wheel message whatever its delta (measured: 30 and 600 alike), and so does
// a whole notch (120) or more here. Smaller deltas add up to a notch first, which Windows does not do: on Linux a high resolution wheel or a touchpad sends
// many of them for one turn. What is left over is forgotten when the direction changes, when Ctrl is released, when the wheel rests, and when a touchpad
// gesture ends; the momentum after a gesture does nothing.
class Wheel {
public:
    int feed(const QWheelEvent& event);
    void reset() { rest_ = 0; }
    bool partial() const { return rest_ != 0; }   // a part of a notch is waiting for the rest
    static constexpr int kNotch = 120, kRestMs = 1000;
private:
    int rest_ = 0;
    QElapsedTimer last_;
};

// A thumbnail made for a box of `madeFor` device pixels, for one of `edge`. A picture smaller than its box is as big as the file: it does not grow.
QImage pictureFor(const QImage& picture, int madeFor, int edge);

// What a step leaves as it is in a list of files: the selection, the current item and the focus. (The size changes in the list that is there; libfm makes
// another one only between Details and the rest, and that one starts with nothing selected and nothing current.) The list is then placed as Windows does:
// it scales the scroll position with the height of the rows around one EDGE of the list, whatever is under the pointer or selected: the bottom one when the
// list was last scrolled down, the top one when it was scrolled up or its scroll bar was dragged. A list at its top stays there, and another layout starts
// at the top.
class ListState {
public:
    explicit ListState(const QAbstractItemView* view);
    void restore(QAbstractItemView* view, bool sameLayout) const;   // lays the list out
private:
    struct Place {
        QPointer<QScrollBar> bar;
        int value = 0, reach = 0;   // where it stands; the part of the viewport under the top of the first row
        double unit = 0;            // the length of a row (icons) or of everything (small icons: the columns are as wide as their names)
    };
    static Place placeOf(const QAbstractItemView* view);
    QItemSelection selection_;
    QModelIndex current_;
    bool focused_ = false;
    Place place_;
};

// Ctrl held, and no button of the mouse (a rubber band goes on scrolling): the event is a size change, not a scroll.
bool wants(const QWheelEvent& event);

// Hears Ctrl + wheel over everything of a list of files: the items, the empty area and the margin, the scroll bars, the header of Details. The pointer
// decides, not the focus. A name being edited is saved first, as a click beside it does; if it cannot be, or a question had to be asked about it, nothing
// changes. Also knows which edge of the list a change of size leaves in place (the last scrolling decides). Belongs to the list and goes
// with it: `turn` must not change the mode at once (libfm deletes the list that is handling the event).
class WheelArea final : public QObject {
public:
    // Call it again after installing other event filters on the list: the last one is asked first. `turn` hears 0 for a turn that is no step yet.
    static void watch(QAbstractItemView* list, const std::function<void(int steps)>& turn);
    static WheelArea* of(const QAbstractItemView* list);
    bool keepsTop() const { return keepsTop_; }
    void setPlacing(bool on) { placing_ = on; }   // the zoom itself moves the bars: not a scrolling of the user
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    void follow(QScrollBar* bar);
    bool keepsTop_ = false, placing_ = false;
    std::unique_ptr<QObject> release_;   // hears Ctrl being released, only while a part of a notch waits
    WheelArea(QAbstractItemView* list, std::function<void(int)> turn);
    QAbstractItemView* list_;
    std::function<void(int)> turn_;
    Wheel wheel_;
};

}   // namespace ExplorerZoom
}   // namespace PCManFM

#endif
