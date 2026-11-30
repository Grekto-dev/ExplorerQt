// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorersafetext.h"

namespace PCManFM {

QString explorerSafeText(const QString& text) {
    QString out = text;
    for(QChar& c : out) {
        if(c.unicode() == 0x200C || c.unicode() == 0x200D) continue;
        const auto cat = c.category();
        if(cat == QChar::Other_Control || cat == QChar::Other_Format || cat == QChar::Separator_Line
           || cat == QChar::Separator_Paragraph)
            c = QChar(0xFFFD);
    }
    return out;
}

bool explorerHasUnsafeText(const QString& text) {
    for(int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        char32_t cp = c.unicode();
        if(c.isHighSurrogate()) {
            if(i + 1 >= text.size() || !text.at(i + 1).isLowSurrogate()) return true;
            cp = QChar::surrogateToUcs4(c, text.at(i + 1));
            ++i;
        }
        else if(c.isLowSurrogate()) return true;
        if(cp == 0x200C || cp == 0x200D) continue;
        const auto cat = QChar::category(cp);
        if(cat == QChar::Other_Control || cat == QChar::Other_Format || cat == QChar::Separator_Line
           || cat == QChar::Separator_Paragraph)
            return true;
    }
    return false;
}

}  // namespace PCManFM
