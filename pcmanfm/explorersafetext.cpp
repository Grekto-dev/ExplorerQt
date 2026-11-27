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

}  // namespace PCManFM
