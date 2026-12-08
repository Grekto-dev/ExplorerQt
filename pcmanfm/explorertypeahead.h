// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Type-ahead of the file lists, as the Windows Explorer does it: one letter jumps to the first item that starts with it, the same letter
// again goes to the next one (and back to the first after the last), different letters typed less than a second apart form a prefix.
// Widget-free: the caller gives the names in the order the list shows them and the clock, and gets the row to go to.
#ifndef PCMANFM_EXPLORERTYPEAHEAD_H
#define PCMANFM_EXPLORERTYPEAHEAD_H

#include <QString>
#include <QtGlobal>
#include <functional>

namespace PCManFM {
namespace ExplorerTypeAhead {

// Case and accent insensitive form used to compare names with what was typed ("É" and "e" are the same letter).
QString fold(const QString& s);

constexpr qint64 kIntervalMs = 1000;   // a pause longer than this starts a new search

class Search {
public:
    // True while a search typed less than kIntervalMs before `nowMs` is still going on.
    bool active(qint64 nowMs) const { return !buffer_.isEmpty() && nowMs - lastMs_ <= kIntervalMs; }
    QString buffer() const { return buffer_; }
    void reset() { buffer_.clear(); }

    // `text` was typed at `nowMs`. `nameAt(row)` is the name of row `row` (0 <= row < count) in the order shown, `current` the current row or -1.
    // Returns the row to go to, or -1 when no name starts with what was typed (the caller changes nothing).
    int type(const QString& text, qint64 nowMs, int count, const std::function<QString(int)>& nameAt, int current);

private:
    QString buffer_;
    qint64 lastMs_ = 0;
};

}  // namespace ExplorerTypeAhead
}  // namespace PCManFM

#endif
