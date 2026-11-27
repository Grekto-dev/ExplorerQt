// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// File names are attacker-controlled text. Anything that puts one in front of the user (boxes, labels, headings) passes it through here, and
// shows it as PLAIN text (never Qt::AutoText: "<b>x</b>" would be rendered as HTML and, in a label that opens links, "<a href=...>" could be clicked).
#include <QChar>
#include <QString>

namespace ExplorerSafeText {

// Control characters, line breaks and bidi/format characters (U+202A..202E, U+2066..2069, U+200E/F, U+061C, ... BMP only; astral tag
// characters are not handled) are replaced by U+FFFD so they cannot reorder or hide the text around them. ZWNJ/ZWJ (U+200C/200D) are Cf but
// legitimate (composed emoji, Persian/Indic scripts) and cannot reorder text.
inline QString safeName(const QString& name) {
    QString out = name;
    for(QChar& c : out) {
        if(c.unicode() == 0x200C || c.unicode() == 0x200D) continue;
        const auto cat = c.category();
        if(cat == QChar::Other_Control || cat == QChar::Other_Format || cat == QChar::Separator_Line || cat == QChar::Separator_Paragraph)
            c = QChar(0xFFFD);
    }
    return out;
}

}  // namespace ExplorerSafeText
