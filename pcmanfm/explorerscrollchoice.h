// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// What the user chose for the mouse wheel (Preferences > Display). Apart from explorerscroll.h because settings.h needs it.
#ifndef EXPLORERSCROLLCHOICE_H
#define EXPLORERSCROLLCHOICE_H

namespace PCManFM {
namespace ExplorerScroll {

struct Choice {
    enum Speed { kSlow = 0, kNormal = 1, kFast = 2 };
    static constexpr int kMaxLines = 20;
    bool custom = false;   // false: as on Windows, whatever the rest says
    int lines = 3;         // of a turn (notch) of the wheel
    bool page = false;     // a screen per turn instead
    bool smooth = true;
    int speed = kNormal;   // of the smooth scrolling
    // Preferences > "Rolagem suave": everything scrolls as up to 0.6.0 (libfm's smooth scrolling and Qt's own wheel, pages that jump). It goes over
    // all of the above, which is kept for when it is turned off.
    bool classic = false;
    bool own() const { return custom && !classic; }   // the user's own numbers are the ones in force
    bool operator==(const Choice& other) const = default;
};

}   // namespace ExplorerScroll
}   // namespace PCManFM

#endif
