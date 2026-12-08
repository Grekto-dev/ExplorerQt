// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorertypeahead.h"

namespace PCManFM {
namespace ExplorerTypeAhead {

QString fold(const QString& s) {
    QString out;
    for(const QChar c : s.normalized(QString::NormalizationForm_D))
        if(c.category() != QChar::Mark_NonSpacing) out.append(c);
    return out.toCaseFolded();
}

int Search::type(const QString& text, qint64 nowMs, int count, const std::function<QString(int)>& nameAt, int current) {
    if(text.isEmpty()) return -1;
    if(!active(nowMs)) buffer_.clear();
    lastMs_ = nowMs;

    // the same letter again (the buffer is one letter, typed once or more): the search stays on that letter and moves to the next item
    bool repeat = false;
    if(!buffer_.isEmpty()) {
        const QString first = fold(buffer_.left(1));
        repeat = true;
        for(const QChar c : text) {
            if(fold(QString(c)) != first) { repeat = false; break; }
        }
        if(repeat) {
            for(int i = 1; i < buffer_.size(); ++i) if(fold(buffer_.mid(i, 1)) != first) { repeat = false; break; }
        }
    }
    if(!repeat) buffer_ += text;

    const QString needle = fold(buffer_);
    const int start = (repeat && current >= 0 && current < count) ? current + 1 : 0;
    for(int n = 0; n < count; ++n) {
        const int row = (start + n) % count;
        if(fold(nameAt(row)).startsWith(needle)) return row;
    }
    return -1;
}

}  // namespace ExplorerTypeAhead
}  // namespace PCManFM
