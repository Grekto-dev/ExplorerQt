// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Text-fit contract for the app's own painted widgets (QLabel/QCheckBox/QPushButton/QTabBar are measured by the audit
// directly). A widget that draws its own text publishes every string it paints with the rectangle it paints it in, so
// tests/textfit can measure it like any stock widget. See docs/fidelity/text-fit.md.
#ifndef PCMANFM_EXPLORERTEXTFIT_H
#define PCMANFM_EXPLORERTEXTFIT_H

#include <Qt>
#include <QFont>
#include <QList>
#include <QRectF>
#include <QString>

namespace PCManFM {

// Item-view role: set (true) on an item whose text may be elided in the middle because it is a long path/name; the item must then
// also carry the full text as its tooltip and the view must use Qt::ElideMiddle. Without it an elided item is a text-fit failure.
constexpr int kTextFitElidableRole = Qt::UserRole + 100;

struct TextFitCell {
    QString text;       // what is painted
    QRectF rect;        // where, in the widget's own coordinates
    bool wraps = false; // painted with Qt::TextWordWrap
    // Deliberate elision (long paths): `text` is the elided form, `fullText` the real one; the widget must then offer the
    // full text as tooltip and copy it. Left empty for text that must be shown whole.
    QString fullText;
    // The elision is at the END ("C:\Usuários\Público\p8d-fixt…", as the Windows details pane does) instead of the middle.
    bool elideAtEnd = false;
};

class TextFitProvider {
public:
    virtual ~TextFitProvider() = default;
    virtual QList<TextFitCell> textFitCells() const = 0;
};

}   // namespace PCManFM

#endif
