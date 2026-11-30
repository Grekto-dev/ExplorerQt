// SPDX-License-Identifier: GPL-2.0-or-later
// Text-fit audit: measures every text-bearing widget of a shown window against the geometry it really has and reports
// text that does not fit (clipped by its own size, by an ancestor, or elided without being declared). It never relaxes a
// limit to make something pass; see docs/fidelity/text-fit.md for the rules.
#pragma once

#include "explorertextfit.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QComboBox>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QTabBar>
#include <QTextDocument>
#include <QTreeView>
#include <QFontMetricsF>

#include <QCheckBox>
#include <QRadioButton>
#include <QStyleOptionComboBox>
#include <QScreen>
#include <QListView>
#include <QAbstractScrollArea>
#include <functional>
#include <cmath>

namespace TextFit {

struct Issue {
    QString window;   // objectName / title of the window being audited
    QString widget;   // "QLabel#propsAccessed" ...
    QString text;
    QString reason;
    QString str() const { return QStringLiteral("[%1] %2 \"%3\": %4").arg(window, widget, text.left(60), reason); }
};

// A text that does not fit ONLY because its window already fills the (virtual) screen. It is never dropped silently: the audit records it with the
// full problem, and the caller must either name it (screenLimitProblems with an explicit allowance list) or fail.
struct Limited {
    QString window, widget, text, problem;
    QString key() const { return widget + QLatin1Char('|') + text.left(60); }
    QString str() const { return QStringLiteral("[%1] %2 \"%3\": limitado pela tela e não declarado: %4").arg(window, widget, text.left(60), problem); }
};

// Verdict on the screen-limited cases of one audit: every one must be named in `allowed` (keys "Widget#name|text") and the number of
// allowed ones may not exceed `cap`. Returns the failures (empty when the audit is clean).
inline QStringList screenLimitProblems(const QList<Limited>& items, const QStringList& allowed, int cap) {
    QStringList out;
    int named = 0;
    for(const Limited& l : items) {
        if(allowed.contains(l.key())) ++named;
        else out << l.str();
    }
    if(named > cap) out << QStringLiteral("%1 casos limitados pela tela dentro da lista nomeada, o teto é %2").arg(named).arg(cap);
    return out;
}

inline QString plain(QString s) {
    s.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    s.remove(QLatin1Char('&'));
    s.replace(QLatin1Char('\x01'), QLatin1Char('&'));
    return s;
}

inline QString nameOf(const QWidget* w) {
    return QStringLiteral("%1#%2").arg(QString::fromLatin1(w->metaObject()->className()), w->objectName());
}

inline QFontMetricsF metricsFor(const QWidget* w) { return QFontMetricsF(w->font(), w); }

// Size of the part of `w` that survives the clipping of its ancestors. Scroll-area content is exempt: it scrolls.
inline bool clippedByAncestors(const QWidget* w, QSize* visible) {
    QRect r = w->rect();
    const QWidget* cur = w;
    while(cur && !cur->isWindow() && cur->parentWidget()) {
        const QWidget* p = cur->parentWidget();
        if(const auto* area = qobject_cast<const QAbstractScrollArea*>(p->parentWidget()); area && p == area->viewport()) return false;
        r = QRect(cur->mapToParent(r.topLeft()), r.size()) & p->rect();
        cur = p;
        if(r.isEmpty()) break;
    }
    *visible = r.size();
    return r.size() != w->size();
}

class Audit {
public:
    explicit Audit(QString window) : window_(std::move(window)) {}
    const QList<Issue>& issues() const { return issues_; }
    int checked() const { return checked_; }
    int screenLimited() const { return int(limited_.size()); }
    const QList<Limited>& limited() const { return limited_; }

    void run(QWidget* top) {
        const auto all = top->findChildren<QWidget*>();
        visit(top, top);
        for(QWidget* w : all) visit(w, top);
    }

private:
    QList<Issue> issues_;
    QString window_;
    int checked_ = 0;
    QList<Limited> limited_;
    void limit(const QWidget* w, const QString& text, const QString& why) { limited_.append({window_, nameOf(w), text, why}); }

    void fail(const QWidget* w, const QString& text, const QString& why) { issues_.append({window_, nameOf(w), text, why}); }

    void visit(QWidget* w, QWidget* top) {
        if(!w->isVisibleTo(top) || w->width() <= 0 || w->height() <= 0) return;
        if(auto* provider = dynamic_cast<PCManFM::TextFitProvider*>(w)) { cells(w, provider); clipped(w, QString()); return; }
        if(auto* l = qobject_cast<QLabel*>(w)) label(l);
        else if(auto* b = qobject_cast<QAbstractButton*>(w)) button(b);
        else if(auto* t = qobject_cast<QTabBar*>(w)) tabbar(t);
        else if(auto* g = qobject_cast<QGroupBox*>(w)) group(g);
        else if(auto* c = qobject_cast<QComboBox*>(w)) combo(c);
        else if(auto* e = qobject_cast<QLineEdit*>(w)) lineEdit(e);
        else if(auto* h = qobject_cast<QHeaderView*>(w)) header(h);
        else if(auto* v = qobject_cast<QAbstractItemView*>(w)) items(v);
    }

    // Whole widget must be inside every ancestor (no text hidden behind a parent's edge).
    void clipped(const QWidget* w, const QString& text) {
        QSize vis;
        if(clippedByAncestors(w, &vis)) fail(w, text, QStringLiteral("cortado pela geometria do ancestral: visível %1x%2 de %3x%4")
                                                           .arg(vis.width()).arg(vis.height()).arg(w->width()).arg(w->height()));
    }

    // text laid out in `box` (width×height available); returns an empty string when it fits.
    static QString fitProblem(const QFontMetricsF& fm, const QString& text, QSizeF box, bool wrap) {
        if(text.isEmpty()) return {};
        if(wrap) {
            const QRectF r = fm.boundingRect(QRectF(0, 0, box.width(), 1e6), Qt::TextWordWrap | Qt::AlignLeft, text);
            if(r.width() > box.width() + 0.5) return QStringLiteral("uma palavra (%1px) é mais larga que a coluna (%2px)").arg(r.width(), 0, 'f', 1).arg(box.width());
            // the leading under the last line is blank, not ink: only the glyph height of the last line has to fit
            const double ink = r.height() - (fm.lineSpacing() - fm.height());
            if(ink > box.height() + 0.5) return QStringLiteral("quebra em %1px de altura, só há %2px").arg(ink, 0, 'f', 1).arg(box.height());
            return {};
        }
        const int lines = text.count(QLatin1Char('\n')) + 1;
        double widest = 0;
        for(const QString& line : text.split(QLatin1Char('\n'))) widest = qMax(widest, fm.horizontalAdvance(line));
        if(widest > box.width() + 0.5) return QStringLiteral("texto de %1px não cabe em %2px").arg(widest, 0, 'f', 1).arg(box.width());
        if(fm.height() * lines > box.height() + 0.5) return QStringLiteral("altura %1px não cabe em %2px").arg(fm.height() * lines, 0, 'f', 1).arg(box.height());
        return {};
    }

    void cells(QWidget* w, PCManFM::TextFitProvider* provider) {
        const auto fm = metricsFor(w);
        for(const auto& c : provider->textFitCells()) {
            ++checked_;
            if(!c.fullText.isEmpty() && c.fullText != c.text) {   // declared elision
                if(w->toolTip() != c.fullText) fail(w, c.fullText, QStringLiteral("elisão declarada sem tooltip com o texto completo"));
                const int dots = c.text.indexOf(QChar(0x2026));
                if(c.elideAtEnd ? (dots <= 0 || dots != c.text.size() - 1) : (dots <= 0 || dots >= c.text.size() - 1)) fail(w, c.text, c.elideAtEnd ? QStringLiteral("elisão declarada no fim, mas o … não está no fim") : QStringLiteral("elisão que não é do meio"));
                if(const QString p = fitProblem(fm, c.text, c.rect.size(), false); !p.isEmpty()) fail(w, c.text, p);
                continue;
            }
            if(const QString p = fitProblem(fm, c.text, c.rect.size(), c.wraps); !p.isEmpty()) fail(w, c.text, p);
            if(!QRectF(w->rect()).contains(c.rect.adjusted(0.5, 0.5, -0.5, -0.5))) fail(w, c.text, QStringLiteral("célula fora do widget"));
        }
    }

    static bool isRich(const QLabel* l) {
        return l->textFormat() == Qt::RichText || (l->textFormat() == Qt::AutoText && Qt::mightBeRichText(l->text()));
    }

    void label(QLabel* l) {
        if(l->text().isEmpty() || !l->pixmap().isNull() || l->movie()) return;
        ++checked_;
        clipped(l, l->text());
        const QRect cr = l->contentsRect().adjusted(l->margin(), l->margin(), -l->margin(), -l->margin());
        // A mid-string ellipsis in a label is elision somebody forgot to declare (declared elision goes through TextFitProvider).
        // a label with a buddy shows its "&x" as an underlined mnemonic, not as an extra glyph
        const QString txt = l->buddy() && !isRich(l) ? plain(l->text()) : l->text();
        const int dots = txt.indexOf(QChar(0x2026));
        if(dots > 0 && dots < txt.size() - 1 && !isRich(l)) fail(l, txt, QStringLiteral("elisão não declarada (… no meio do texto)"));
        if(isRich(l)) {
            QTextDocument doc;
            doc.setDefaultFont(l->font());
            doc.setDocumentMargin(0);
            doc.setHtml(txt);
            if(l->wordWrap()) doc.setTextWidth(cr.width());
            else doc.setTextWidth(-1);
            const QSizeF sz = doc.size();
            const double needW = l->wordWrap() ? doc.idealWidth() : sz.width();
            if(needW > cr.width() + 0.5) fail(l, doc.toPlainText(), QStringLiteral("texto rico de %1px não cabe em %2px").arg(needW, 0, 'f', 1).arg(cr.width()));
            if(sz.height() > cr.height() + 0.5) fail(l, doc.toPlainText(), QStringLiteral("texto rico de %1px de altura não cabe em %2px").arg(sz.height(), 0, 'f', 1).arg(cr.height()));
            return;
        }
        if(const QString p = fitProblem(metricsFor(l), txt, cr.size(), l->wordWrap()); !p.isEmpty()) fail(l, txt, p);
    }

    void button(QAbstractButton* b) {
        const QString t = plain(b->text());
        if(t.isEmpty()) return;
        ++checked_;
        clipped(b, t);
        const auto fm = metricsFor(b);
        const double adv = fm.horizontalAdvance(t);
        const bool check = qobject_cast<QCheckBox*>(b) || qobject_cast<QRadioButton*>(b);
        const bool fixed = b->minimumWidth() == b->maximumWidth();
        // A message box can never be wider than the screen: the offscreen screen is 800x600 physical, so at DPR 2 / font 150 % a box that
        // already fills the whole screen width is reported as screen-limited (counted, printed) instead of as a layout defect.
        const QScreen* screen = b->screen();
        const bool fillsScreen = !fixed && screen && b->window()->width() + 8 >= screen->availableGeometry().width();
        const bool tooNarrow = check ? b->sizeHint().width() > b->width() : (adv + 4 > b->width() + 0.5 || (!fixed && b->sizeHint().width() > b->width()));
        if(tooNarrow && fillsScreen) {
            limit(b, t, QStringLiteral("legenda de %1px, botão de %2px (sizeHint %3px), janela de %4px = largura da tela").arg(adv, 0, 'f', 1).arg(b->width()).arg(b->sizeHint().width()).arg(b->window()->width()));
            return;
        }
        if(check) {
            if(b->sizeHint().width() > b->width()) fail(b, t, QStringLiteral("sizeHint %1px > largura real %2px").arg(b->sizeHint().width()).arg(b->width()));
        } else {
            // Buttons whose size we fixed need 6px of air on each side of the caption; style-sized buttons must at least get their sizeHint.
            if(fixed && adv + 12 > b->width() + 0.5) fail(b, t, QStringLiteral("legenda de %1px em botão fixo de %2px (precisa de 6px de cada lado)").arg(adv, 0, 'f', 1).arg(b->width()));
            if(adv + 4 > b->width() + 0.5) fail(b, t, QStringLiteral("legenda de %1px em botão de %2px").arg(adv, 0, 'f', 1).arg(b->width()));
            if(!fixed && b->sizeHint().width() > b->width()) fail(b, t, QStringLiteral("sizeHint %1px > largura real %2px").arg(b->sizeHint().width()).arg(b->width()));
        }
        if(fm.height() > b->height() + 0.5) fail(b, t, QStringLiteral("altura da fonte %1px > altura do botão %2px").arg(fm.height(), 0, 'f', 1).arg(b->height()));
    }

    void tabbar(QTabBar* bar) {
        const auto fm = metricsFor(bar);
        for(int i = 0; i < bar->count(); ++i) {
            const QString t = plain(bar->tabText(i));
            if(t.isEmpty()) continue;
            ++checked_;
            const QRect r = bar->tabRect(i);
            if(r.width() < fm.horizontalAdvance(t) + 10) fail(bar, t, QStringLiteral("aba %1: texto %2px em aba de %3px").arg(i).arg(fm.horizontalAdvance(t), 0, 'f', 1).arg(r.width()));
            if(r.height() < fm.height()) fail(bar, t, QStringLiteral("aba %1: altura %2px > aba %3px").arg(i).arg(fm.height(), 0, 'f', 1).arg(r.height()));
            if(r.right() > bar->width() || r.left() < 0) fail(bar, t, QStringLiteral("aba %1 fora da barra (rolagem/corte)").arg(i));
        }
    }

    void group(QGroupBox* g) {
        if(g->title().isEmpty()) return;
        ++checked_;
        clipped(g, g->title());
        if(metricsFor(g).horizontalAdvance(plain(g->title())) + 20 > g->width()) fail(g, g->title(), QStringLiteral("título maior que o grupo"));
    }

    void combo(QComboBox* c) {
        if(c->isEditable() || c->currentText().isEmpty()) return;
        ++checked_;
        clipped(c, c->currentText());
        // the room the style gives the text: its own edit-field sub-control (excludes the arrow and the padding)
        QStyleOptionComboBox opt;
        opt.initFrom(c);
        opt.editable = false;
        opt.frame = c->hasFrame();
        const QRect field = c->style()->subControlRect(QStyle::CC_ComboBox, &opt, QStyle::SC_ComboBoxEditField, c);
        const double adv = metricsFor(c).horizontalAdvance(c->currentText());
        // Same screen-limit rule as for buttons: a window that already fills the (offscreen 800 px) screen cannot grow to give the box more room.
        const QScreen* screen = c->screen();
        if(adv > field.width() + 0.5 && screen && c->window()->width() + 8 >= screen->availableGeometry().width()) {
            limit(c, c->currentText(), QStringLiteral("texto de %1px, campo de %2px, janela de %3px = largura da tela").arg(adv, 0, 'f', 1).arg(field.width()).arg(c->window()->width()));
            return;
        }
        // Declared elision (a field that paints ElideMiddle): the tooltip and the "textFitFullText" property carry the exact text, and what is left of the
        // field still shows something of it (more than the ellipsis alone).
        if(adv > field.width() + 0.5 && c->property("textFitFullText").toString() == c->currentText() && c->toolTip() == c->currentText()) {
            if(field.width() < 3 * metricsFor(c).horizontalAdvance(QChar(0x2026))) fail(c, c->currentText(), QStringLiteral("elisão declarada, mas o campo de %1px não mostra nada do texto").arg(field.width()));
            return;
        }
        if(adv > field.width() + 0.5) fail(c, c->currentText(), QStringLiteral("texto de %1px, campo de texto da caixa tem %2px (caixa %3px, sizeHint %4px, política %5)").arg(adv, 0, 'f', 1).arg(field.width()).arg(c->width()).arg(c->sizeHint().width()).arg(int(c->sizeAdjustPolicy())));
    }

    void lineEdit(QLineEdit* e) {
        // Editable fields scroll (a long file name is legitimate there); a read-only one is a label in disguise.
        if(!e->isReadOnly() || e->text().isEmpty()) return;
        ++checked_;
        clipped(e, e->text());
        const double adv = metricsFor(e).horizontalAdvance(e->text());
        // Declared elision: the field shows the middle-elided text, its tooltip and the "textFitFullText" property carry the whole one.
        const QString full = e->property("textFitFullText").toString();
        if(!full.isEmpty() && full != e->text()) {
            if(e->toolTip() != full) fail(e, full, QStringLiteral("elisão declarada sem tooltip com o texto completo"));
            const int dots = e->text().indexOf(QChar(0x2026));
            if(dots <= 0 || dots >= e->text().size() - 1) fail(e, e->text(), QStringLiteral("elisão que não é do meio"));
            if(adv + 6 > e->width()) fail(e, e->text(), QStringLiteral("texto elidido de %1px ainda não cabe em %2px").arg(adv, 0, 'f', 1).arg(e->width()));
            return;
        }
        if(adv + 6 > e->width()) fail(e, e->text(), QStringLiteral("campo somente leitura de %1px mostra %2px de texto").arg(e->width()).arg(adv, 0, 'f', 1));
    }

    void header(QHeaderView* h) {
        if(!h->model()) return;
        const auto fm = metricsFor(h);
        for(int i = 0; i < h->count(); ++i) {
            if(h->isSectionHidden(i)) continue;
            const QString t = h->model()->headerData(i, h->orientation()).toString();
            if(t.isEmpty()) continue;
            ++checked_;
            if(fm.horizontalAdvance(t) + 10 > h->sectionSize(i)) fail(h, t, QStringLiteral("seção %1: texto %2px, seção %3px").arg(i).arg(fm.horizontalAdvance(t), 0, 'f', 1).arg(h->sectionSize(i)));
        }
    }

    void items(QAbstractItemView* v) {
        auto* m = v->model();
        if(!m) return;
        const auto fm = metricsFor(v);
        const bool wrap = [&] { if(auto* tv = qobject_cast<QTreeView*>(v)) return tv->wordWrap(); if(auto* lv = qobject_cast<QListView*>(v)) return lv->wordWrap(); return false; }();
        int seen = 0;
        std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& parent) {
            for(int r = 0; r < m->rowCount(parent) && seen < 400; ++r) {
                for(int c = 0; c < qMax(1, m->columnCount(parent)); ++c) {
                    const QModelIndex idx = m->index(r, c, parent);
                    const QString t = idx.data(Qt::DisplayRole).toString();
                    const QRect rect = v->visualRect(idx);
                    if(t.isEmpty() || !rect.isValid() || !v->viewport()->rect().intersects(rect)) continue;
                    ++seen;
                    ++checked_;
                    // the style's own text margin (PM_FocusFrameHMargin + 1 on each side)
                    double avail = rect.width() - 2 * (v->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, v) + 1);
                    if(!idx.data(Qt::DecorationRole).isNull()) avail -= v->iconSize().width() + 4;
                    const bool declared = v->textElideMode() == Qt::ElideMiddle && idx.data(Qt::ToolTipRole).toString() == t && idx.data(PCManFM::kTextFitElidableRole).toBool();
                    if(declared) continue;
                    const QScreen* screen = v->screen();
                    const bool fillsScreen = screen && v->window()->width() + 8 >= screen->availableGeometry().width();
                    const QString p = fitProblem(fm, t, QSizeF(avail, wrap ? rect.height() : 1e6), wrap);
                    if(p.isEmpty()) continue;
                    const QString what = QStringLiteral("item (%1,%2) em %4x%5: %3").arg(r).arg(c).arg(p).arg(rect.width()).arg(rect.height());
                    if(fillsScreen) limit(v, t, what);
                    else fail(v, t, what);
                }
                if(m->hasChildren(m->index(r, 0, parent))) walk(m->index(r, 0, parent));
            }
        };
        walk(QModelIndex());
    }
};

}   // namespace TextFit
