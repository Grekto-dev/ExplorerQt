// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The mouse wheel without Ctrl, everywhere in the application (docs/fidelity/wheel-scroll.md: measured on Windows 11). The ONE place that says how far a
// turn goes and how it gets there; it hears the wheel before the list and libfm (which has a smooth scrolling of its own).
// The lists of Windows jump: three rows a notch, in one frame, a whole row at the edge the list moves towards. Its newer pages (Home, the details pane, the
// suggestions of the address bar) glide by a part of their height. The user's own choice in Preferences goes over both.
#ifndef EXPLORERSCROLL_H
#define EXPLORERSCROLL_H

#include "explorerscrollchoice.h"

#include <QBasicTimer>
#include <QElapsedTimer>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <functional>
#include <optional>

class QAbstractScrollArea;
class QScrollBar;
class QWheelEvent;

namespace PCManFM {
namespace ExplorerScroll {

// The choice in force, for every area of the process
void setChoice(const Choice& choice);
const Choice& choice();

// What the wheel counts in an area: rows, or columns where the content flows in columns. One entry per item, in the order of the screen; the items of a row
// have the same start. In px from the beginning of the content (the value of the scroll bar that puts it at the edge).
struct Units {
    int count = 0;
    std::function<int(int item)> start, end;
    bool columns = false;
    bool atTop = false;    // going down, too, the row it goes to comes to the top (the navigation pane)
    int covered = 0;       // px at the top of the screen that something fixed covers
};

// Where `notches` (> 0: down / right) lead from `value`, with `extent` px on the screen. Never more rows than fit whole, less one; the row it goes to ends up
// against the edge the list moves towards, or at the top with a screen per notch; a column always at the left. Going up to the first row shows the margin
// above it as well.
int destination(const Units& units, int value, int extent, int maximum, int notches, const Choice& choice);

// Angle deltas into whole notches, as Windows does: they add up to 120, and what is beyond a whole notch is thrown away; another direction starts again; time
// does not matter.
class Notches {
public:
    int feed(int delta);
    void reset() { sum_ = 0; }
    static constexpr int kNotch = 120;
private:
    int sum_ = 0;
};

// A finger on a touchpad: the content goes with it, pixel by pixel. (Not every event with a pixelDelta: on X11 a plain mouse has one too, of 120 "px" a
// notch, since libinput reports its wheel in 120ths.)
bool fromTouchpad(const QWheelEvent& event);

// Length of the glide of a choice, 0 = a jump. `page`: one of the newer pages.
int glideMs(const Choice& choice, bool page = false);
inline constexpr double kPagePart = 0.15;   // of the visible height, for a notch on one of those

class Area final : public QObject {
public:
    struct Hooks {
        std::function<std::optional<Units>(Qt::Orientation)> units;   // an area that is no item view: its rows; without it a line is the single step of the bar
        std::function<void()> turned;                                 // before anything moves, also when nothing will
        bool page;                                                    // one of the newer pages: parts of a notch count, and it glides
    };
    // Again for the same area after installing other event filters: the last one is asked first.
    static Area* watch(QAbstractScrollArea* area, Hooks hooks = {});
    static Area* of(const QAbstractScrollArea* area);
    bool gliding() const { return frames_.isActive(); }
    void settle();   // be there now
    void stop();     // stay where it is
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void timerEvent(QTimerEvent* event) override;
private:
    Area(QAbstractScrollArea* area, Hooks hooks);
    bool wheel(QWheelEvent* event);
    void turn(QScrollBar* bar, int notches);
    void push(QScrollBar* bar, int delta);
    void go(QScrollBar* bar, double goal);
    void follow(QScrollBar* bar, double px);
    void hoverAgain();
    void moveTo(QScrollBar* bar, int value);
    void moved(QScrollBar* bar, int value);
    double notchPx(const QScrollBar* bar) const;
    bool mirrored(const QScrollBar* bar) const;
    int valueOf(const QScrollBar* bar) const;          // from the beginning of the content, also where it is at the right
    void setValueOf(QScrollBar* bar, int value);
    std::optional<Units> unitsFor(Qt::Orientation orientation) const;
    QAbstractScrollArea* area_;
    Hooks hooks_;
    Notches notches_;
    double finger_ = 0;           // the part of a px the finger went further
    bool setting_ = false, banding_ = false;
    // the glide
    QPointer<QScrollBar> bar_;
    QBasicTimer frames_;          // only while it lasts
    QElapsedTimer since_;
    int from_ = 0, last_ = 0, duration_ = 0;
    double goal_ = 0;             // stays after it: the part of a px that is still to come
    QMetaObject::Connection reset_;
};

}   // namespace ExplorerScroll
}   // namespace PCManFM

#endif
