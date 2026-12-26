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
    bool operator==(const Choice& other) const = default;
};

}   // namespace ExplorerScroll
}   // namespace PCManFM

#endif
