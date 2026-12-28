// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerhomepage.h"
#include "explorerhomestore.h"
#include "exploreranimation.h"
#include "application.h"
#include "explorerchrome.h"
#include "explorercomputerpage.h"
#include "explorercontextmenu.h"
#include "explorerzip.h"
#include "launcher.h"
#include "view.h"
#include "explorercleanicon.h"
#include "explorerdatetime.h"
#include "explorerfileicon.h"
#include "explorericons.h"
#include "explorerlibraries.h"
#include "explorerlibraryrename.h"
#include "explorersafetext.h"
#include "explorerstyle_nav.h"

#include <libfm-qt6/core/filepath.h>

#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/utilities.h>
#include "explorerscroll.h"
#include <QApplication>
#include <QPointer>
#include <QTimer>
#include <gio/gio.h>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QTextDocument>
#include <QToolTip>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace PCManFM {

using namespace ExplorerHomeMetrics;

struct ExplorerHomePage::Tokens {
    QColor bg, text, secondary, chevron, pin, link;
    QColor hoverFill, hoverBorder, selFill, selBorder, selHoverFill, selHoverBorder;   // tiles: hover = fill + 2 px border; rows: hover = fill only
    QColor accent, pillFill, pillBorder, pillHoverFill, pillHoverBorder, pillText, pillSelText, ring, buttonHover, buttonGlyph;
    explicit Tokens(bool dark) {
        // every value of this table is measured (.state/p8/w19-ref/home/RESUMO.md §1) except the keyboard ring (INFERRED: the plate of a selection)
        if(dark) {
            bg = QColor(0x19, 0x19, 0x19); text = QColor(0xFF, 0xFF, 0xFF); secondary = QColor(0xCB, 0xCB, 0xCB); chevron = QColor(0xEE, 0xEE, 0xEE); pin = QColor(0x97, 0x97, 0x97);
            link = QColor(0x99, 0xEB, 0xFF);
            hoverFill = QColor(0x27, 0x27, 0x27); hoverBorder = QColor(0x34, 0x34, 0x34);
            selFill = QColor(0x27, 0x27, 0x27); selBorder = QColor(0x4C, 0xC2, 0xFF); selHoverFill = QColor(0x22, 0x22, 0x22); selHoverBorder = QColor(0x47, 0xB2, 0xE9);
            accent = QColor(0x4C, 0xC2, 0xFF); pillFill = QColor(0x27, 0x27, 0x27); pillBorder = QColor(0x21, 0x21, 0x21);
            pillHoverFill = QColor(0x22, 0x22, 0x22); pillHoverBorder = QColor(0x1E, 0x1E, 0x1E);
            pillText = QColor(0xFF, 0xFF, 0xFF); pillSelText = QColor(0, 0, 0);
            ring = QColor(0x4C, 0xC2, 0xFF); buttonHover = QColor(0x2F, 0x2F, 0x2F); buttonGlyph = QColor(0xE0, 0xDF, 0xDF);
        } else {
            bg = QColor(0xFF, 0xFF, 0xFF); text = QColor(0x1B, 0x1B, 0x1B); secondary = QColor(0x61, 0x61, 0x61); chevron = QColor(0x3A, 0x3A, 0x3A); pin = QColor(0x88, 0x88, 0x88);
            link = QColor(0x00, 0x67, 0xC0);   // INFERRED: the light link colour was not captured
            hoverFill = QColor(0xF6, 0xF6, 0xF6); hoverBorder = QColor(0xED, 0xED, 0xED);
            selFill = QColor(0xF6, 0xF6, 0xF6); selBorder = QColor(0x00, 0x67, 0xC0); selHoverFill = QColor(0xF9, 0xF9, 0xF9); selHoverBorder = QColor(0x18, 0x75, 0xC5);
            accent = QColor(0x00, 0x67, 0xC0); pillFill = QColor(0xF6, 0xF6, 0xF6); pillBorder = QColor(0xFA, 0xFA, 0xFA);
            pillHoverFill = QColor(0xF9, 0xF9, 0xF9); pillHoverBorder = QColor(0xFC, 0xFC, 0xFC);
            pillText = QColor(0x1A, 0x1A, 0x1A); pillSelText = QColor(0xFF, 0xFF, 0xFF);
            ring = QColor(0x00, 0x67, 0xC0); buttonHover = QColor(0xF0, 0xF0, 0xF0); buttonGlyph = QColor(0x55, 0x55, 0x55);
        }
    }
};

bool ExplorerHomePage::isHomePath(const Fm::FilePath& path) { return path && path.hasUriScheme("home") && !path.hasParent(); }

ExplorerHomePage::ExplorerHomePage(ExplorerHomeSource* source, QWidget* parent) : QAbstractScrollArea(parent), source_(source) {
    setObjectName(QStringLiteral("explorerHomePage"));
    setAccessibleName(tr("Início"));
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_Hover, true);
    viewport()->setAutoFillBackground(false);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);   // no horizontal scrolling: everything is laid out inside the width
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    verticalScrollBar()->setSingleStep(kRowPitch);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, viewport(), qOverload<>(&QWidget::update));
    ExplorerScroll::Area::watch(this, {{}, {}, true});
    if(source_) connect(source_, &ExplorerHomeSource::changed, this, &ExplorerHomePage::reload);
    connect(ExplorerLibraries::instance(), &ExplorerLibraries::changed, viewport(), qOverload<>(&QWidget::update));
    reload();
}

ExplorerHomePage::~ExplorerHomePage() = default;

QFont ExplorerHomePage::textFont(int px) const {
    QFont f = font();
    f.setFamilies({QStringLiteral("Selawik"), QStringLiteral("Noto Sans"), f.family()});
    f.setPixelSize(px);
    f.setWeight(QFont::Normal);
    return f;
}

QFont ExplorerHomePage::headerFont() const {
    QFont f = textFont(kUiPx);
    f.setWeight(QFont::DemiBold);
    return f;
}

void ExplorerHomePage::setDark(bool dark) { darkForced_ = true; dark_ = dark; viewport()->update(); }
bool ExplorerHomePage::dark() const { return darkForced_ ? dark_ : ExplorerAnimation::darkMode(); }

void ExplorerHomePage::changeEvent(QEvent* event) {
    QAbstractScrollArea::changeEvent(event);
    if(event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::FontChange) {
        if(event->type() == QEvent::FontChange) relayout();
        viewport()->update();
    }
}

QString ExplorerHomePage::matchText(const QString& s) const {
    QString d = s.normalized(QString::NormalizationForm_D);
    QString out;
    for(const QChar c : d) if(c.category() != QChar::Mark_NonSpacing) out.append(c);
    return out.toCaseFolded();
}

// ------------------------------------------------------------------------------------------------------------------ data

void ExplorerHomePage::windowActivated() {
    if(source_) source_->viewed();
}

void ExplorerHomePage::reload() {
    snap_ = source_ ? source_->snapshot() : ExplorerHomeSnapshot();
    // file names and paths are attacker-controlled: sanitized once, here
    for(auto& f : snap_.quick) { f.name = explorerSafeText(f.name); f.subtitle = explorerSafeText(f.subtitle); }
    for(auto* list : {&snap_.recent, &snap_.favorites, &snap_.shared}) {
        for(auto& f : *list) { f.name = explorerSafeText(f.name); f.location = explorerSafeText(f.location); }
    }
    const QString needle = matchText(filter_.trimmed());
    tiles_.clear();
    rows_.clear();
    if(!quickHidden()) for(const auto& f : std::as_const(snap_.quick)) if(needle.isEmpty() || matchText(f.name).contains(needle)) tiles_.append(f);   // a type filter hides the whole group
    const QList<ExplorerHomeFile>& src = pill_ == Pill::Recent ? snap_.recent : pill_ == Pill::Favorites ? snap_.favorites : snap_.shared;
    for(const auto& f : src) if((needle.isEmpty() || matchText(f.name).contains(needle)) && ExplorerHomeFilter::matches(typeFilter_, f.name)) rows_.append(f);
    // drop the selection / current / hover of items that are gone
    QSet<QString> keys;
    for(const auto& t : std::as_const(tiles_)) keys.insert(tileKey(t.uri));
    for(const auto& r : std::as_const(rows_)) keys.insert(rowKey(r.uri));
    for(auto it = selection_.begin(); it != selection_.end();) it = keys.contains(*it) ? ++it : selection_.erase(it);
    if(!keys.contains(current_)) current_.clear();
    if(!keys.contains(anchor_)) anchor_.clear();
    if(!keys.contains(hoverKey_)) hoverKey_.clear();
    relayout();
    notifyStatus();
}

void ExplorerHomePage::refresh() { if(source_) source_->refresh(); }

void ExplorerHomePage::setActive(bool active) {
    active_ = active;
    if(source_) source_->setActive(active);
}

void ExplorerHomePage::setFilter(const QString& text) {
    if(text == filter_) return;
    filter_ = text;
    reload();
}

void ExplorerHomePage::setTypeFilter(HomeTypeFilter type) {
    if(type == typeFilter_) return;
    typeFilter_ = type;
    verticalScrollBar()->setValue(0);
    reload();
    Q_EMIT typeFilterChanged();
}

void ExplorerHomePage::setPill(Pill pill) {
    if(pill == pill_) return;
    pill_ = pill;
    // rows of the other pill leave: their keys are dropped by reload()
    reload();
    viewport()->update();
}

void ExplorerHomePage::setQuickCollapsed(bool c) {
    if(c == quickCollapsed_) return;
    quickCollapsed_ = c;
    if(c) for(const auto& t : std::as_const(tiles_)) { selection_.remove(tileKey(t.uri)); if(current_ == tileKey(t.uri)) current_.clear(); }
    relayout();
    notifyStatus();
    viewport()->update();
}

void ExplorerHomePage::setListCollapsed(bool c) {
    if(c == listCollapsed_) return;
    listCollapsed_ = c;
    if(c) for(const auto& r : std::as_const(rows_)) { selection_.remove(rowKey(r.uri)); if(current_ == rowKey(r.uri)) current_.clear(); }
    relayout();
    notifyStatus();
    viewport()->update();
}

int ExplorerHomePage::libraryOfTile(const QString& key) const {
    if(!keyIsTile(key) || !ExplorerLibraries::keepsChoices()) return -1;
    const auto of = [this, &key](int i) { return i >= 0 && i < tiles_.size() && tiles_.at(i).known && tileKey(tiles_.at(i).uri) == key ? ExplorerLibraries::idOfKey(tiles_.at(i).iconRole) : -1; };
    if(const int pointed = of(pointedTile_); pointed >= 0) return pointed;
    for(int i = 0; i < tiles_.size(); ++i)
        if(const int library = of(i); library >= 0) return library;
    return -1;
}

void ExplorerHomePage::renameLibraryTile(const QString& key) {
    const int library = libraryOfTile(key);
    if(library < 0) return;
    const QPointer<ExplorerHomePage> self(this);
    ExplorerLibraryRename::start(this, ExplorerLibraries::Id(library), [self, library] {
        if(!self) return QRect();
        for(int i = 0; i < self->tiles_.size(); ++i) {
            const auto& tile = self->tiles_.at(i);
            if(!tile.known || ExplorerLibraries::idOfKey(tile.iconRole) != library) continue;
            const QRect box = self->tileHitRect(i);
            return QRect(box.x() + kTileTextX - 5, box.y() + kTileNameY - 3, box.width() - kTileTextX - 3, kTileLineH + 6);
        }
        return QRect();
    });
}

QStringList ExplorerHomePage::tileUris() const { QStringList l; for(const auto& t : tiles_) l << t.uri; return l; }
QStringList ExplorerHomePage::rowUris() const { QStringList l; for(const auto& r : rows_) l << r.uri; return l; }

// ------------------------------------------------------------------------------------------------------------------ layout

int ExplorerHomePage::pillWidth(int pill) const {
    static const int measured[3] = {kPillW0, kPillW1, kPillW2};
    static const char* const labels[3] = {QT_TR_NOOP("Recentes"), QT_TR_NOOP("Favoritos"), QT_TR_NOOP("Compartilhado")};
    const QFontMetrics fm(textFont(kUiPx), viewport());
    return std::max(measured[pill], kPillTextX + fm.horizontalAdvance(tr(labels[pill])) + kPillRightPad);
}

QMap<int, int> ExplorerHomePage::columnWidths() const {
    return {{0, dateX_ - kColNameHeaderX}, {1, activityX_ - dateX_}};
}

void ExplorerHomePage::setColumnWidths(const QMap<int, int>& widths) {
    const int n = widths.contains(0) ? qBound(60, widths.value(0), 4000) : nameColW_;
    const int d = widths.contains(1) ? qBound(60, widths.value(1), 4000) : dateColW_;
    if(n == nameColW_ && d == dateColW_) return;
    nameColW_ = n; dateColW_ = d;
    relayout();
    viewport()->update();
}

// the dividers sit 8 px before the text of the next column (no line is drawn, like the Windows ones); only while the list and its header are shown
int ExplorerHomePage::dividerAt(const QPoint& vp) const {
    if(listCollapsed_ || rows_.isEmpty() || !columnHeaderRect().contains(vp)) return -1;
    if(qAbs(vp.x() - (dateX_ - 8)) <= 4) return 0;
    if(activityX_ + 90 <= viewport()->width() - kRowSideMargin && qAbs(vp.x() - (activityX_ - 8)) <= 4) return 1;
    return -1;
}

void ExplorerHomePage::fitColumn(int i) {
    const QFontMetrics fm(textFont(), viewport());
    int need = 0;
    for(const auto& row : std::as_const(rows_)) {
        if(i == 0) need = std::max({need, fm.horizontalAdvance(row.name), fm.horizontalAdvance(row.location)});
        else if(row.accessed.isValid()) need = std::max(need, fm.horizontalAdvance(explorerShortDateTime(row.accessed.toLocalTime())));
    }
    if(i == 0) need += kColNameX - kColNameHeaderX + 16;
    else need += 16;
    const QFontMetrics hm(textFont(kUiPx), viewport());
    need = std::max(need, hm.horizontalAdvance(i == 0 ? tr("Nome") : tr("Data de acesso")) + 24);
    if(i == 0) nameColW_ = qBound(60, need, 4000); else dateColW_ = qBound(60, need, 4000);
    relayout();
    viewport()->update();
    Q_EMIT columnsResized();
}

void ExplorerHomePage::relayout() {
    const int w = viewport()->width();
    cols_ = std::max(1, (w - 37 + 14) / kTilePitchX);
    quickRows_ = quickCollapsed_ ? 0 : (tiles_.size() + cols_ - 1) / cols_;
    const int quickH = quickRows_ > 0 ? quickRows_ * kTilePitchY + kQuickBottomPad : 0;
    listTop_ = quickHidden() ? kFilteredListTop : kQuickTop + (quickCollapsed_ ? kGapCollapsed : quickH + kGapExpanded);
    dateX_ = std::min({kColDateX, std::max(300, w * 51 / 100), std::max(150, w - kRowSideMargin - 125)});
    if(nameColW_ > 0) dateX_ = qBound(kColNameX + 60, kColNameHeaderX + nameColW_, std::max(kColNameX + 60, w - kRowSideMargin - 100));
    activityX_ = dateX_ + (dateColW_ > 0 ? dateColW_ : kColActivityX - kColDateX);
    if(listCollapsed_) contentHeight_ = listTop_ + kPillDY + kPillH + 6;
    else if(rows_.isEmpty()) contentHeight_ = listTop_ + kEmptyBodyDY + 140;
    else contentHeight_ = listTop_ + kRowsDY + rows_.size() * kRowPitch + 6;
    auto* sb = verticalScrollBar();
    sb->setRange(0, std::max(0, contentHeight_ - viewport()->height()));
    sb->setPageStep(std::max(1, viewport()->height() - kRowPitch));
    viewport()->update();
}

void ExplorerHomePage::resizeEvent(QResizeEvent* e) {
    QAbstractScrollArea::resizeEvent(e);
    relayout();
}

int ExplorerHomePage::rowTop(int i) const { return listTop_ + kRowsDY + i * kRowPitch; }

QRect ExplorerHomePage::quickHeaderRect() const { return toViewport(QRect(kTileX, kHeaderTop, viewport()->width() - 2 * kTileX, kHeaderH)); }
QRect ExplorerHomePage::quickChevronRect() const { return toViewport(QRect(kChevronBoxX, kHeaderTop + kChevronBoxDY, kChevronBox, kChevronBox)); }
QRect ExplorerHomePage::listChevronRect() const { return toViewport(QRect(kChevronBoxX, listTop_ + kPillGroupChevronDY, kChevronBox, kChevronBox)); }
QRect ExplorerHomePage::pillRect(Pill pill) const {
    int x = kPillX;
    for(int i = 0; i < int(pill); ++i) x += pillWidth(i) + kPillGap;
    return toViewport(QRect(x, listTop_ + kPillDY, pillWidth(int(pill)), kPillH));
}
QRect ExplorerHomePage::tileHitRect(int i) const {
    return toViewport(QRect(kTileX + (i % cols_) * kTilePitchX, kQuickTop + (i / cols_) * kTilePitchY, kTileW, kTileH));
}
QRect ExplorerHomePage::tilePlateRect(int i) const { return tileHitRect(i).adjusted(kPlateInset, kPlateInset, -kPlateInset, -kPlateInset); }
QRect ExplorerHomePage::rowHitRect(int i) const { return toViewport(QRect(kRowX, rowTop(i), viewport()->width() - kRowSideMargin, kRowH)); }
QRect ExplorerHomePage::rowPlateRect(int i) const { return rowHitRect(i).adjusted(kPlateInset, kPlateInset, -kPlateInset, -kPlateInset); }
QRect ExplorerHomePage::rowLocationButtonRect(int i) const {
    const QRect r = rowHitRect(i);
    return QRect(dateX_ - 68 - kRowButton / 2, r.y() + 8, kRowButton, kRowButton);
}
QRect ExplorerHomePage::rowMoreButtonRect(int i) const {
    const QRect r = rowHitRect(i);
    return QRect(dateX_ - 28 - kRowButton / 2, r.y() + 8, kRowButton, kRowButton);
}
QRect ExplorerHomePage::columnHeaderRect() const { return toViewport(QRect(kRowX, listTop_ + kColHeaderDY, viewport()->width() - kRowSideMargin, kColHeaderH)); }

bool ExplorerHomePage::showsEmptyState() const { return !listCollapsed_ && rows_.isEmpty(); }

bool ExplorerHomePage::recentsAreOff() const { return pill_ == Pill::Recent && !ExplorerHomeStore::instance()->showRecent(); }

QString ExplorerHomePage::emptyTitle() const {
    if(!filter_.trimmed().isEmpty()) return QString();
    switch(pill_) {
    case Pill::Recent: return recentsAreOff() ? tr("Não é possível mostrar a atividade recente") : tr("Seus arquivos recentes aparecerão aqui.");   // off: measured (RESUMO §2); on + empty: INFERRED
    case Pill::Favorites: return tr("Seus favoritos aparecerão aqui.");
    case Pill::Shared: return tr("Ainda não há arquivos compartilhados");
    }
    return QString();
}
QString ExplorerHomePage::emptyBody() const {
    if(!filter_.trimmed().isEmpty()) return tr("Nenhum item corresponde à sua pesquisa.");
    switch(pill_) {
    case Pill::Recent: return recentsAreOff() ? tr("O gerenciador de arquivos precisa de permissão para mostrar seus arquivos usados recentemente aqui.")
                                              : tr("Os arquivos que você abrir aparecerão aqui para acesso rápido.");
    case Pill::Favorites: return tr("Selecione um arquivo e selecione Adicionar aos Favoritos para acessar aqui.");
    case Pill::Shared: return tr("Quando um arquivo for compartilhado com sua conta, você poderá acessar rapidamente aqui.");
    }
    return QString();
}
QString ExplorerHomePage::emptyLinkText() const {
    return showsEmptyState() && recentsAreOff() && filter_.trimmed().isEmpty() ? tr("Abrir configurações de privacidade em Opções de Pasta") : QString();
}
// word wrap by hand: the Windows body lines are 20 px apart (a QTextOption wrap would use the 16 px font height)
QStringList ExplorerHomePage::emptyBodyLines() const {
    const QFontMetrics fm(textFont(), viewport());
    QStringList lines;
    QString cur;
    for(const QString& word : emptyBody().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        const QString next = cur.isEmpty() ? word : cur + QLatin1Char(' ') + word;
        if(!cur.isEmpty() && fm.horizontalAdvance(next) > kEmptyBodyW) { lines << cur; cur = word; } else cur = next;
    }
    if(!cur.isEmpty()) lines << cur;
    return lines;
}
QRect ExplorerHomePage::emptyLinkRect() const {
    const QString text = emptyLinkText();
    if(text.isEmpty()) return QRect();
    const QFontMetrics fm(textFont(), viewport());
    const int w = fm.horizontalAdvance(text);
    const int top = listTop_ + kEmptyBodyDY + int(emptyBodyLines().size()) * kEmptyLine + kEmptyLinkGap - verticalScrollBar()->value();
    return QRect((viewport()->width() - w) / 2, top, w, 16);
}

ExplorerHomePage::HitKind ExplorerHomePage::hit(const QPoint& pos, int* index) const {
    if(index) *index = -1;
    if(!quickHidden() && (quickChevronRect().contains(pos) || quickHeaderRect().contains(pos))) return HitKind::QuickHeader;
    if(!quickCollapsed_) {
        for(int i = 0; i < tiles_.size(); ++i) {
            if(tilePlateRect(i).contains(pos)) { if(index) *index = i; return HitKind::Tile; }
        }
    }
    if(listChevronRect().contains(pos)) return HitKind::ListHeader;
    if(!emptyLinkRect().isEmpty() && emptyLinkRect().adjusted(-4, -2, 4, 2).contains(pos)) return HitKind::PrivacyLink;
    for(int p = 0; p < 3; ++p) if(pillRect(Pill(p)).contains(pos)) { if(index) *index = p; return HitKind::Pill; }
    if(!listCollapsed_ && !rows_.isEmpty()) {
        const int first = std::max(0, (pos.y() + verticalScrollBar()->value() - (listTop_ + kRowsDY)) / kRowPitch);
        if(first < rows_.size() && rowPlateRect(first).contains(pos)) {
            if(index) *index = first;
            if(rowLocationButtonRect(first).contains(pos)) return HitKind::RowLocationButton;
            if(rowMoreButtonRect(first).contains(pos)) return HitKind::RowMoreButton;
            return HitKind::Row;
        }
    }
    return HitKind::None;
}

// ------------------------------------------------------------------------------------------------------------------ status

QString ExplorerHomePage::statusText() const { return explorerStatusTotalText(itemCount()); }
QString ExplorerHomePage::selectionStatusText() const {
    const int n = selection_.size();
    if(n == 0) return QString();
    qint64 bytes = 0;
    bool known = false;
    if(n == 1) {
        const QString key = *selection_.begin();
        for(const auto& r : rows_) if(rowKey(r.uri) == key && r.size >= 0 && !r.isDir) { bytes = r.size; known = true; }
    }
    return explorerStatusSelectionText(n, bytes, known);
}
void ExplorerHomePage::notifyStatus() { Q_EMIT statusChanged(); }

QString ExplorerHomePage::tileToolTip(int i) const {
    const auto t = tiles_.value(i);
    if(t.uri.isEmpty()) return QString();
    return (t.pinned ? tr("Fixo") + QLatin1Char('\n') : QString()) + tr("Caminho: %1").arg(t.subtitle);
}
QString ExplorerHomePage::rowToolTip(int i) const {
    const auto r = rows_.value(i);
    return r.uri.isEmpty() ? QString() : tr("Caminho: %1").arg(r.location);
}

// ------------------------------------------------------------------------------------------------------------------ selection / keyboard

QStringList ExplorerHomePage::orderedKeys() const {
    QStringList keys;
    if(!quickCollapsed_) for(const auto& t : tiles_) keys << tileKey(t.uri);
    if(!listCollapsed_) for(const auto& r : rows_) keys << rowKey(r.uri);
    return keys;
}

QString ExplorerHomePage::uriOfKey(const QString& key) const { return key.mid(2); }

QRect ExplorerHomePage::rectOfKey(const QString& key) const {
    if(keyIsTile(key)) { for(int i = 0; i < tiles_.size(); ++i) if(tileKey(tiles_[i].uri) == key) return tileHitRect(i); }
    else { for(int i = 0; i < rows_.size(); ++i) if(rowKey(rows_[i].uri) == key) return rowHitRect(i); }
    return QRect();
}

void ExplorerHomePage::ensureVisible(const QString& key) {
    const QRect r = rectOfKey(key);
    if(r.isEmpty()) return;
    auto* sb = verticalScrollBar();
    if(r.top() < 0) sb->setValue(sb->value() + r.top());
    else if(r.bottom() > viewport()->height()) sb->setValue(sb->value() + r.bottom() - viewport()->height() + 1);
}

void ExplorerHomePage::setCurrentKey(const QString& key, bool select) {
    current_ = key;
    if(select) { selection_.clear(); if(!key.isEmpty()) selection_.insert(key); anchor_ = key; }
    ensureVisible(key);
    viewport()->update();
    notifyStatus();
}

void ExplorerHomePage::clearSelection() {
    if(selection_.isEmpty()) return;
    selection_.clear();
    viewport()->update();
    notifyStatus();
}

void ExplorerHomePage::selectAll() {
    selection_.clear();
    for(const QString& k : orderedKeys()) selection_.insert(k);
    viewport()->update();
    notifyStatus();
}

void ExplorerHomePage::select(const QString& key, Qt::KeyboardModifiers mods) {
    const QStringList order = orderedKeys();
    if((mods & Qt::ShiftModifier) && !anchor_.isEmpty() && order.contains(anchor_)) {
        const int a = order.indexOf(anchor_), b = order.indexOf(key);
        if(!(mods & Qt::ControlModifier)) selection_.clear();
        for(int i = std::min(a, b); i <= std::max(a, b) && i >= 0; ++i) selection_.insert(order.at(i));
    } else if(mods & Qt::ControlModifier) {
        if(!selection_.remove(key)) selection_.insert(key);
        anchor_ = key;
    } else {
        selection_.clear();
        selection_.insert(key);
        anchor_ = key;
    }
    current_ = key;
    viewport()->update();
    notifyStatus();
}

void ExplorerHomePage::moveCurrent(int dx, int dy, Qt::KeyboardModifiers mods) {
    const QStringList order = orderedKeys();
    if(order.isEmpty()) return;
    int pos = order.indexOf(current_);
    const int nTiles = quickCollapsed_ ? 0 : int(tiles_.size());
    const int last = int(order.size()) - 1;
    int target;
    if(pos < 0) target = 0;
    else if(pos < nTiles) {   // inside the tile grid
        if(dx) target = std::clamp(pos + dx, 0, last);
        else if(dy > 0) target = (pos + cols_ < nTiles) ? pos + cols_ : (nTiles < int(order.size()) ? nTiles : pos);
        else target = (pos - cols_ >= 0) ? pos - cols_ : pos;
    } else {                  // in the list
        if(dx) return;
        if(dy > 0) target = std::min(pos + 1, last);
        else if(pos == nTiles && nTiles > 0) target = std::min(nTiles - 1, ((nTiles - 1) / cols_) * cols_);   // last tile row, first column
        else target = std::max(pos - 1, nTiles > 0 ? 0 : pos);
    }
    if(mods & Qt::ControlModifier) { current_ = order.at(target); ensureVisible(current_); viewport()->update(); return; }
    select(order.at(target), mods & Qt::ShiftModifier ? Qt::ShiftModifier : Qt::NoModifier);
    ensureVisible(current_);
}

// The window's Copy acts on the file list, which is empty behind this page: the key belongs to the page.
bool ExplorerHomePage::event(QEvent* e) {
    if(e->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent*>(e)->matches(QKeySequence::Copy)) { e->accept(); return true; }
    if(e->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent*>(e)->key() == Qt::Key_F2 && static_cast<QKeyEvent*>(e)->modifiers() == Qt::NoModifier
       && libraryOfTile(current_) >= 0) { e->accept(); return true; }
    return QAbstractScrollArea::event(e);
}

QStringList ExplorerHomePage::selectedInOrder() const {
    QStringList keys;
    for(const QString& k : orderedKeys()) if(selection_.contains(k)) keys << k;
    return keys;
}

void ExplorerHomePage::copySelection() {
    Fm::FilePathList paths;
    for(const QString& k : selectedInOrder()) paths.push_back(Fm::FilePath::fromUri(uriOfKey(k).toUtf8().constData()));
    if(!paths.empty()) Fm::copyFilesToClipboard(paths);
}

void ExplorerHomePage::keyPressEvent(QKeyEvent* e) {
    if(e->matches(QKeySequence::Copy)) { copySelection(); return; }
    const auto mods = e->modifiers();
    const QStringList order = orderedKeys();
    switch(e->key()) {
    case Qt::Key_Left: moveCurrent(-1, 0, mods); return;
    case Qt::Key_Right: moveCurrent(1, 0, mods); return;
    case Qt::Key_Up: moveCurrent(0, -1, mods); return;
    case Qt::Key_Down: moveCurrent(0, 1, mods); return;
    case Qt::Key_Home: if(!order.isEmpty()) { select(order.first(), mods & Qt::ShiftModifier ? Qt::ShiftModifier : Qt::NoModifier); ensureVisible(current_); } return;
    case Qt::Key_End: if(!order.isEmpty()) { select(order.last(), mods & Qt::ShiftModifier ? Qt::ShiftModifier : Qt::NoModifier); ensureVisible(current_); } return;
    case Qt::Key_PageDown: case Qt::Key_PageUp: {
        const int n = std::max(1, viewport()->height() / kRowPitch - 1);
        const bool down = e->key() == Qt::Key_PageDown;
        const int pos = order.indexOf(current_);
        if(order.isEmpty()) return;
        select(order.at(std::clamp((pos < 0 ? 0 : pos) + (down ? n : -n), 0, int(order.size()) - 1)), mods & Qt::ShiftModifier ? Qt::ShiftModifier : Qt::NoModifier);
        ensureVisible(current_);
        return;
    }
    case Qt::Key_Return: case Qt::Key_Enter:
        if(!current_.isEmpty()) {
            if(mods & Qt::ControlModifier) activateKey(current_, OpenTarget::NewTab);
            else if(selection_.contains(current_)) openKeys(selectedInOrder());   // as in a folder: Enter opens the selection
            else activateKey(current_, OpenTarget::Here);
        }
        else openKeys(selectedInOrder());
        return;
    case Qt::Key_Space:
        if((mods & Qt::ControlModifier) && !current_.isEmpty()) { select(current_, Qt::ControlModifier); return; }
        break;
    case Qt::Key_Delete:   // Recent / Favorites: take the selected rows off the list (the same as the menu); the files are never touched
        if(!listCollapsed_) {
            QStringList uris;
            for(const auto& r : std::as_const(rows_)) if(selection_.contains(rowKey(r.uri))) uris << r.uri;
            auto* store = ExplorerHomeStore::instance();
            for(const QString& u : std::as_const(uris)) { if(pill_ == Pill::Favorites) store->removeFavorite(u); else if(pill_ == Pill::Recent) store->removeRecent(u); }
            if(!uris.isEmpty()) return;
        }
        break;
    case Qt::Key_A:
        if(mods & Qt::ControlModifier) { selectAll(); return; }
        break;
    case Qt::Key_F2:
        if(mods == Qt::NoModifier && libraryOfTile(current_) >= 0) { renameLibraryTile(current_); return; }
        break;
    case Qt::Key_Menu:
        if(!current_.isEmpty()) {
            const QRect r = rectOfKey(current_);
            showMenuFor(current_, viewport()->mapToGlobal(r.center()));
            return;
        }
        break;
    case Qt::Key_Backspace: Q_EMIT backRequested(); return;
    default: break;
    }
    if(e->key() == Qt::Key_F10 && (mods & Qt::ShiftModifier) && !current_.isEmpty()) { showMenuFor(current_, viewport()->mapToGlobal(rectOfKey(current_).center())); return; }
    QAbstractScrollArea::keyPressEvent(e);
}

void ExplorerHomePage::focusInEvent(QFocusEvent* e) {
    QAbstractScrollArea::focusInEvent(e);
    viewport()->update();
}
void ExplorerHomePage::focusOutEvent(QFocusEvent* e) {
    QAbstractScrollArea::focusOutEvent(e);
    viewport()->update();
}

// ------------------------------------------------------------------------------------------------------------------ mouse

void ExplorerHomePage::mousePressEvent(QMouseEvent* e) {
    if(e->button() == Qt::BackButton) { Q_EMIT backRequested(); return; }
    if(e->button() == Qt::ForwardButton) { Q_EMIT forwardRequested(); return; }
    setFocus(Qt::MouseFocusReason);
    if(e->button() == Qt::LeftButton && dividerAt(e->position().toPoint()) >= 0) {   // Wave 26: a column divider
        colDrag_ = dividerAt(e->position().toPoint()); dragStartX_ = e->position().toPoint().x();
        dragStartW_ = colDrag_ == 0 ? dateX_ - kColNameHeaderX : activityX_ - dateX_;
        pressedKey_.clear();
        return;
    }
    int idx = -1;
    const HitKind kind = hit(e->position().toPoint(), &idx);
    pressedKey_.clear();
    if(kind == HitKind::Tile) pointedTile_ = idx;
    if(e->button() == Qt::MiddleButton) {
        if(kind == HitKind::Tile) { select(tileKey(tiles_.at(idx).uri), Qt::NoModifier); activateKey(current_, OpenTarget::NewTab); }
        return;
    }
    if(e->button() != Qt::LeftButton) {
        if(e->button() == Qt::RightButton && (kind == HitKind::Tile || kind == HitKind::Row)) {
            const QString key = kind == HitKind::Tile ? tileKey(tiles_.at(idx).uri) : rowKey(rows_.at(idx).uri);
            if(!selection_.contains(key)) select(key, Qt::NoModifier);
            current_ = key;
        }
        return;
    }
    switch(kind) {
    case HitKind::QuickHeader: setQuickCollapsed(!quickCollapsed_); break;
    case HitKind::ListHeader: setListCollapsed(!listCollapsed_); break;
    case HitKind::Pill: setPill(Pill(idx)); break;
    case HitKind::Tile: pressedKey_ = tileKey(tiles_.at(idx).uri); select(pressedKey_, e->modifiers()); break;
    case HitKind::Row: pressedKey_ = rowKey(rows_.at(idx).uri); select(pressedKey_, e->modifiers()); break;
    case HitKind::RowLocationButton: case HitKind::RowMoreButton: pressedKey_ = rowKey(rows_.at(idx).uri) + (kind == HitKind::RowMoreButton ? QStringLiteral("#more") : QStringLiteral("#loc")); break;
    case HitKind::PrivacyLink: Q_EMIT privacySettingsRequested(); break;
    case HitKind::None: if(!(e->modifiers() & Qt::ControlModifier)) clearSelection(); break;
    }
}

void ExplorerHomePage::mouseReleaseEvent(QMouseEvent* e) {
    if(colDrag_ >= 0) { colDrag_ = -1; return; }
    if(e->button() != Qt::LeftButton || pressedKey_.isEmpty()) return;
    int idx = -1;
    const HitKind kind = hit(e->position().toPoint(), &idx);
    const QString pressed = pressedKey_;
    pressedKey_.clear();
    if(idx < 0 || idx >= rows_.size()) return;
    const QString key = rowKey(rows_.at(idx).uri);
    if(kind == HitKind::RowLocationButton && pressed == key + QStringLiteral("#loc")) Q_EMIT openLocationRequested(rows_.at(idx).uri, int(OpenTarget::Here));
    else if(kind == HitKind::RowMoreButton && pressed == key + QStringLiteral("#more")) {
        select(key, Qt::NoModifier);
        showMenuFor(key, viewport()->mapToGlobal(rowMoreButtonRect(idx).bottomLeft()));
    }
}

void ExplorerHomePage::mouseDoubleClickEvent(QMouseEvent* e) {
    if(e->button() != Qt::LeftButton) return;
    if(const int d = dividerAt(e->position().toPoint()); d >= 0) { colDrag_ = -1; fitColumn(d); return; }
    int idx = -1;
    const HitKind kind = hit(e->position().toPoint(), &idx);
    if(kind == HitKind::Tile) activateKey(tileKey(tiles_.at(idx).uri));
    else if(kind == HitKind::Row) activateKey(rowKey(rows_.at(idx).uri));
}

void ExplorerHomePage::mouseMoveEvent(QMouseEvent* e) {
    if(colDrag_ >= 0 && (e->buttons() & Qt::LeftButton)) {
        const int w = qBound(60, dragStartW_ + e->position().toPoint().x() - dragStartX_, 4000);
        if(colDrag_ == 0 ? w != dateX_ - kColNameHeaderX : w != activityX_ - dateX_) {
            if(colDrag_ == 0) nameColW_ = w; else dateColW_ = w;
            relayout();
            viewport()->update();
            Q_EMIT columnsResized();
        }
        return;
    }
    viewport()->setCursor(dividerAt(e->position().toPoint()) >= 0 ? Qt::SplitHCursor : Qt::ArrowCursor);
    int idx = -1;
    const HitKind kind = hit(e->position().toPoint(), &idx);
    QString key;
    int button = 0, header = 0;
    switch(kind) {
    case HitKind::Tile: key = tileKey(tiles_.at(idx).uri); break;
    case HitKind::Row: key = rowKey(rows_.at(idx).uri); break;
    case HitKind::RowLocationButton: key = rowKey(rows_.at(idx).uri); button = 1; break;
    case HitKind::RowMoreButton: key = rowKey(rows_.at(idx).uri); button = 2; break;
    case HitKind::QuickHeader: header = 1; break;
    case HitKind::ListHeader: header = 2; break;
    case HitKind::Pill: header = 3 + idx; break;
    case HitKind::PrivacyLink: header = 6; break;
    default: break;
    }
    if(key != hoverKey_ || button != hoverButton_ || header != hoverHeader_) {
        hoverKey_ = key; hoverButton_ = button; hoverHeader_ = header;
        viewport()->setCursor(kind == HitKind::PrivacyLink ? Qt::PointingHandCursor : Qt::ArrowCursor);
        viewport()->update();
    }
}

void ExplorerHomePage::leaveEvent(QEvent* e) {
    QAbstractScrollArea::leaveEvent(e);
    hoverKey_.clear(); hoverButton_ = 0; hoverHeader_ = 0;
    viewport()->update();
}

bool ExplorerHomePage::viewportEvent(QEvent* e) {
    if(e->type() == QEvent::ToolTip) {
        auto* he = static_cast<QHelpEvent*>(e);
        int idx = -1;
        const HitKind kind = hit(he->pos(), &idx);
        QString text;
        QRect area;
        if(kind == HitKind::Tile) { text = tileToolTip(idx); area = tilePlateRect(idx); }
        else if(kind == HitKind::Row) { text = rowToolTip(idx); area = rowPlateRect(idx); }
        else if(kind == HitKind::RowLocationButton) { text = tr("Abrir o local do arquivo"); area = rowLocationButtonRect(idx); }
        else if(kind == HitKind::RowMoreButton) { text = tr("Confira mais ações para esse arquivo"); area = rowMoreButtonRect(idx); }
        if(text.isEmpty()) QToolTip::hideText();
        else QToolTip::showText(he->globalPos(), Qt::convertFromPlainText(text, Qt::WhiteSpaceNormal), viewport(), area);   // plain text: a name like "<b>x" stays text
        return true;
    }
    return QAbstractScrollArea::viewportEvent(e);
}

void ExplorerHomePage::contextMenuEvent(QContextMenuEvent* e) {
    int idx = -1;
    const HitKind kind = hit(viewport()->mapFromGlobal(e->globalPos()), &idx);
    QString key;
    if(kind == HitKind::Tile) { key = tileKey(tiles_.at(idx).uri); pointedTile_ = idx; }
    else if(kind == HitKind::Row || kind == HitKind::RowLocationButton || kind == HitKind::RowMoreButton) key = rowKey(rows_.at(idx).uri);
    if(e->reason() == QContextMenuEvent::Keyboard && key.isEmpty()) key = current_;
    if(!key.isEmpty() && !selection_.contains(key)) select(key, Qt::NoModifier);
    if(!key.isEmpty()) current_ = key;
    const bool shift = e->reason() == QContextMenuEvent::Mouse && e->modifiers().testFlag(Qt::ShiftModifier);   // Shift + right click: the classic menu at once (as on Windows)
    showMenuFor(key, e->globalPos(), shift || ExplorerContextMenu::classicEnabled(), shift);
    e->accept();
}

// ------------------------------------------------------------------------------------------------------------------ actions

void ExplorerHomePage::activateKey(const QString& key, OpenTarget target) {
    if(key.isEmpty()) return;
    const QString uri = uriOfKey(key);
    if(keyIsTile(key)) { Q_EMIT openFolderRequested(uri, int(target)); return; }
    for(const auto& r : std::as_const(rows_)) {
        if(r.uri != uri) continue;
        if(r.isDir) Q_EMIT openFolderRequested(uri, int(target));
        else Q_EMIT openFileRequested(uri);
        return;
    }
}

void ExplorerHomePage::openKeys(const QStringList& keys) {
    if(keys.isEmpty()) return;
    const QPointer<ExplorerHomePage> self(this);
    if(!View::confirmOpenMany(window(), keys.size()) || !self) return;
    // read before anything opens: a file that opens becomes a recent one and the page lists its rows again
    QStringList files, folders;
    for(const QString& k : keys) {
        const QString uri = uriOfKey(k);
        bool folder = keyIsTile(k);
        for(const auto& r : std::as_const(rows_)) if(!folder && r.uri == uri) folder = r.isDir;
        (folder ? folders : files) << uri;
    }
    for(const QString& uri : std::as_const(files)) Q_EMIT openFileRequested(uri);
    if(folders.isEmpty()) return;
    // the first folder takes this tab; the window goes there from the event loop, and a new tab takes the focus: the others wait for their turn
    Q_EMIT openFolderRequested(folders.takeFirst(), int(OpenTarget::Here));
    if(!folders.isEmpty()) QTimer::singleShot(0, this, [this, folders] { for(const QString& uri : folders) Q_EMIT openFolderRequested(uri, int(OpenTarget::NewTab)); });
}

// What the page knows of an item, as the file menus want it: no I/O (a recent file may be on a mount that does not answer).
static std::shared_ptr<const Fm::FileInfo> homeItemInfo(const QString& uri, const QString& name, const QString& mime) {
    const Fm::FilePath path = Fm::FilePath::fromUri(uri.toUtf8().constData());
    GFileInfo* gi = g_file_info_new();
    const Fm::CStrPtr base = path.baseName();
    g_file_info_set_name(gi, base ? base.get() : "");
    g_file_info_set_display_name(gi, name.toUtf8().constData());
    const bool dir = mime == QLatin1String("inode/directory");
    // (not G_FILE_TYPE_DIRECTORY: for a local folder libfm then looks for its ".directory" file; the content type alone says "folder")
    g_file_info_set_file_type(gi, dir ? G_FILE_TYPE_UNKNOWN : G_FILE_TYPE_REGULAR);
    g_file_info_set_content_type(gi, mime.toUtf8().constData());
    GIcon* icon = g_content_type_get_icon(mime.toUtf8().constData());
    g_file_info_set_icon(gi, icon);
    g_object_unref(icon);
    return std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path);
}

QMenu* ExplorerHomePage::buildContextMenu(const QString& key) { return buildContextMenu(key, ExplorerContextMenu::classicEnabled(), false); }

QMenu* ExplorerHomePage::buildBackgroundMenu(bool classic, bool extended) {   // measured: View / Sort by (grey) / Group by (grey), and in the classic menu Refresh || Paste (grey)
    auto* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("explorerHomeMenu"));
    const auto sub = [&](const QString& label, const char* icon, bool enabled) {
        auto* m = new QMenu(label, menu);
        m->menuAction()->setEnabled(enabled);
        if(!classic) m->menuAction()->setIcon(ExplorerContextMenu::modernRowIcon(QString::fromLatin1(icon)));
        return m;
    };
    QMenu* view = sub(tr("E&xibir"), "view-small-icons", true);
    view->setObjectName(QStringLiteral("explorerHomeView"));
    QAction* tiles = view->addAction(tr("Blocos"));
    tiles->setCheckable(true);
    tiles->setChecked(true);
    view->addAction(tr("Conteúdo"))->setEnabled(false);   // the Home page has the one layout
    auto* refresh = new QAction(tr("&Atualizar"), menu);
    refresh->setObjectName(QStringLiteral("explorerHomeRefresh"));
    connect(refresh, &QAction::triggered, this, [this] { this->refresh(); });
    auto* paste = new QAction(tr("&Colar"), menu);
    paste->setEnabled(false);
    ExplorerContextMenu::arrangeByRule(menu, {{QStringLiteral("view"), view->menuAction()}, {QStringLiteral("sort"), sub(tr("Classificar &por"), "sort", false)->menuAction()},
                                              {QStringLiteral("group"), sub(tr("Agrupar po&r"), "group", false)->menuAction()}, {QStringLiteral("refresh"), refresh}, {QStringLiteral("paste"), paste}},
                                       ExplorerMenuRules::Place::Home, ExplorerMenuRules::Kind::Background, classic, extended);
    if(classic) ExplorerContextMenu::applyClassicStyle(menu);
    else {
        ExplorerContextMenu::addShowMoreRow(menu, [this](const QPoint& at) { showMenuFor(QString(), at, true, false); });
        ExplorerAnimation::styleContextMenu(menu);
        ExplorerContextMenu::useModernListStyle(menu);
    }
    return menu;
}

// The menu of the tiles / recent files is the file menu of the folders (explorercontextmenu.cpp) with the rows of Place::Home: they are references to
// items that live somewhere else, so nothing here cuts, deletes or renames.
QMenu* ExplorerHomePage::buildContextMenu(const QString& key, bool classic, bool extended) {
    if(key.isEmpty()) return buildBackgroundMenu(classic, extended);
    const bool tiles = keyIsTile(key);
    QStringList keys;   // the selection the item belongs to (tiles with tiles, files with files)
    if(selection_.contains(key)) { for(const QString& k : orderedKeys()) if(selection_.contains(k) && keyIsTile(k) == tiles) keys << k; }
    else keys << key;
    Fm::FileInfoList files;
    QStringList uris;
    bool local = true, known = true, pinned = true, frequent = true, dirs = true;   // of every item
    for(const QString& k : std::as_const(keys)) {
        const QString uri = uriOfKey(k);
        if(tiles) {
            const ExplorerHomeFolder* tile = nullptr;   // (a known folder that is also a frequent one: the last tile)
            for(const auto& t : std::as_const(tiles_)) if(t.uri == uri) tile = &t;
            if(!tile) continue;
            files.push_back(homeItemInfo(uri, tile->name, QStringLiteral("inode/directory")));
            local &= tile->local; known &= tile->known; frequent &= !tile->pinned;
            pinned &= tile->known || (source_ && source_->isPinned(uri));
            uris << uri;
        }
        else for(const auto& r : std::as_const(rows_)) {
            if(r.uri != uri) continue;
            static const QMimeDatabase db;
            const QString mime = r.isDir ? QStringLiteral("inode/directory") : r.mime.isEmpty() ? db.mimeTypeForFile(r.name, QMimeDatabase::MatchExtension).name() : r.mime;
            files.push_back(homeItemInfo(uri, r.name, mime));
            local &= r.local; dirs &= r.isDir;
            uris << uri;
            break;
        }
    }
    if(files.empty()) return nullptr;
    const bool one = uris.size() == 1;
    const Fm::FileInfoPtr first = files.front();
    auto* menu = new Fm::FileMenu(files, first, first->path().parent() ? first->path().parent() : first->path(), false, QString(), this);
    menu->setObjectName(QStringLiteral("explorerHomeMenu"));
    Launcher::guardFileMenu(menu, window());
    const auto row = [&](const QString& text, const char* name, std::function<void()> fn) {
        auto* a = new QAction(text, menu);
        a->setObjectName(QString::fromLatin1(name));
        connect(a, &QAction::triggered, a, std::move(fn));
        return a;
    };
    // libfm's Open and Properties work on what it knows of the file (nothing, here): the page's own ways take their place
    const auto takeOver = [&](QAction* a, const char* name, std::function<void()> fn) {
        a->setProperty("explorerOwnHandler", true);   // arrange() takes libfm's handler off every row; this one does not get it back (rewireLibfmRows)
        a->setObjectName(QString::fromLatin1(name));
        connect(a, &QAction::triggered, this, std::move(fn));
    };
    takeOver(menu->openAction(), "explorerHomeOpen", [this, keys, shown = QPointer<Fm::FileMenu>(menu)] {
        // the row says "Open with" on a file no program opens: the list of programs, also for a program (whose execute bit the page does not know)
        if(shown && shown->property("explorerOpensChooser").toBool() && shown->openWithAction()) shown->openWithAction()->trigger();
        else openKeys(keys);
    });
    takeOver(menu->propertiesAction(), "explorerHomeProperties", [this, uris] { if(showProperties) showProperties(uris); });
    menu->propertiesAction()->setVisible(local && bool(showProperties));
    menu->copyAction()->setObjectName(QStringLiteral("explorerHomeCopy"));
    for(QAction* a : {menu->cutAction(), menu->deleteAction(), menu->renameAction(), menu->pasteAction(), menu->createAction()}) if(a) a->setEnabled(false);
    // the one exception: the tile of a library offers its shown name (arrange() takes libfm's handler, which renames the folder, off the row)
    if(QAction* rename = menu->renameAction(); rename && tiles && one && libraryOfTile(key) >= 0) {
        takeOver(rename, "explorerHomeRename", [this, key] { QTimer::singleShot(0, this, [this, key] { renameLibraryTile(key); }); });   // after the menu
        rename->setEnabled(true);
    }

    ExplorerContextMenu::FileMenuParts parts;
    parts.place = ExplorerMenuRules::Place::Home;
    parts.extended = extended;
    auto* app = qobject_cast<Application*>(QCoreApplication::instance());
    if(tiles || dirs) {
        parts.newTab = row(tr("Abrir em nova &guia"), "explorerHomeNewTab", [this, key] { activateKey(key, OpenTarget::NewTab); });
        parts.newWindow = row(tr("Abrir em nova jan&ela"), "explorerHomeNewWindow", [this, keys] { for(const QString& k : keys) activateKey(k, OpenTarget::NewWindow); });
        if(app && local) parts.terminal = row(tr("Abrir no &Terminal"), "explorerHomeTerminal", [files] {
            if(auto* a = qobject_cast<Application*>(QCoreApplication::instance())) for(const auto& f : files) a->openFolderInTerminal(f->path());
        });
        if(parts.terminal) parts.terminal->setIcon(ExplorerCleanIcon::cleanArt(QStringLiteral("terminal")));
    }
    if(tiles && local && source_) {
        if(pinned) parts.pin = row(tr("&Desafixar do Acesso rápido"), "explorerHomeUnpin", [this, uris] {
            for(const QString& uri : uris) {   // a known folder is always pinned: unpinning hides it on the page
                bool isKnown = false;
                for(const auto& t : std::as_const(tiles_)) if(t.uri == uri) isKnown = t.known;   // the last tile, as above
                if(isKnown) ExplorerHomeStore::instance()->setKnownUnpinned(uri, true);
                else if(source_) source_->setPinned(uri, false);
            }
        });
        else parts.pin = row(tr("Fixar no &Acesso rápido"), "explorerHomePin", [this, uris] {
            for(const QString& uri : uris) {
                if(ExplorerHomeStore::instance()->isKnownUnpinned(uri)) ExplorerHomeStore::instance()->setKnownUnpinned(uri, false);   // a known folder comes back
                else if(source_ && !source_->isPinned(uri)) source_->setPinned(uri, true);
            }
        });
        if(frequent && !known && one) parts.remove = row(tr("&Remover do Acesso rápido"), "explorerHomeRemoveFrequent", [uris] { for(const QString& uri : uris) ExplorerHomeStore::instance()->forgetFolder(uri); });
    }
    if(!tiles) {
        const auto* store = ExplorerHomeStore::instance();
        const bool favorite = std::all_of(uris.begin(), uris.end(), [store](const QString& u) { return store->isFavorite(u); });
        if(favorite) parts.favorite = row(tr("Remover dos &Favoritos"), "explorerHomeUnfavorite", [uris] { for(const QString& u : uris) ExplorerHomeStore::instance()->removeFavorite(u); });
        else parts.favorite = row(tr("&Adicionar aos Favoritos"), "explorerHomeFavorite", [uris] { for(const QString& u : uris) ExplorerHomeStore::instance()->addFavorite(u); });
        if(pill_ == Pill::Recent) parts.remove = row(tr("&Remover da lista"), "explorerHomeRemove", [uris] { for(const QString& u : uris) ExplorerHomeStore::instance()->removeRecent(u); });
        if(local && one && !dirs) parts.openLocation = row(tr("Abrir &local do arquivo"), "explorerHomeOpenLocation", [this, uris] { Q_EMIT openLocationRequested(uris.first(), int(OpenTarget::Here)); });
    }

    const bool terminal = app && !app->settings().terminal().isEmpty();
    if(classic) { ExplorerContextMenu::styleClassicFileMenu(menu, parts, terminal); return menu; }
    ExplorerContextMenu::ModernListHooks hooks;
    const QPointer<ExplorerHomePage> self(this);
    if(local) hooks.compressToZip = [self, files] { ExplorerZip::compress(self, files.front()->path().parent(), files); };
    hooks.showMore = [self, key](const QPoint& at) { QTimer::singleShot(0, qApp, [self, key, at] { if(self) self->showMenuFor(key, at, true, false); }); };
    explorerStyleFileMenu(menu);
    ExplorerContextMenu::styleModernFileList(menu, parts, terminal, hooks);
    ExplorerContextMenu::customizeModernFileMenu(menu, parts);
    return menu;
}

void ExplorerHomePage::showMenuFor(const QString& key, const QPoint& globalPos) { showMenuFor(key, globalPos, ExplorerContextMenu::classicEnabled(), false); }

void ExplorerHomePage::showMenuFor(const QString& key, const QPoint& globalPos, bool classic, bool extended) {
    QMenu* menu = buildContextMenu(key, classic, extended);
    if(!menu) return;
    menu->setAttribute(Qt::WA_DeleteOnClose);
    if(menuExec_) { menuExec_(menu, globalPos); return; }
    menu->popup(globalPos);
}

// ------------------------------------------------------------------------------------------------------------------ painting

// The picture the file lists show for this type (explorerfileicon.h), not a lookup of its own.
QIcon ExplorerHomePage::iconForRow(const ExplorerHomeFile& f) const {
    if(f.isDir) return ExplorerIcons::icon(QStringLiteral("folder"));
    static const QMimeDatabase db;
    const QIcon icon = ExplorerFileIcon::fromContentType(f.mime.isEmpty() ? db.mimeTypeForFile(f.name, QMimeDatabase::MatchExtension).name() : f.mime);
    return icon.isNull() ? ExplorerIcons::icon(QStringLiteral("file")) : icon;
}

static void drawIconIn(QPainter& p, const QIcon& icon, const QRect& box, qreal dpr) {
    const QPixmap pm = icon.pixmap(box.size(), dpr);
    if(pm.isNull()) return;
    const QSizeF logical = pm.deviceIndependentSize();
    p.drawPixmap(QPointF(box.x() + (box.width() - logical.width()) / 2.0, box.y() + (box.height() - logical.height()) / 2.0), pm);
}

static int baselineIn(const QFontMetrics& fm, int top, int h) { return top + (h - (fm.ascent() + fm.descent())) / 2 + fm.ascent(); }

// Tiles: hover = fill + 2 px border; selected = fill + 2 px accent border (hover changes both); rows: hover = fill only (RESUMO §1). Radius 6.
void ExplorerHomePage::paintPlate(QPainter& p, const QRect& plate, bool selected, bool hover, bool current, const Tokens& t, bool borderOnHover) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    if(selected || hover) {
        QPainterPath path;
        path.addRoundedRect(QRectF(plate), 6, 6);
        p.fillPath(path, selected ? (hover ? t.selHoverFill : t.selFill) : t.hoverFill);
        const bool border = selected || borderOnHover;
        if(border) {
            p.setPen(QPen(selected ? (hover ? t.selHoverBorder : t.selBorder) : t.hoverBorder, 2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(plate).adjusted(1, 1, -1, -1), 5, 5);
        }
    }
    if(!selected && current && hasFocus()) {   // keyboard focus without selection: the plate of a selection (INFERRED; "foco por teclado = mesmo desenho da seleção", RESUMO §1)
        p.setPen(QPen(t.ring, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(plate).adjusted(1, 1, -1, -1), 5, 5);
    }
    p.restore();
}

void ExplorerHomePage::paintHeader(QPainter& p, const QRect& box, const QString& title, bool collapsed, bool hovered, const Tokens& t) {
    if(hovered) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath path;
        path.addRoundedRect(QRectF(box), 4, 4);
        p.fillPath(path, t.hoverFill);
        p.restore();
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(t.chevron, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal cx = box.x() + (box.width() - kChevronW) / 2.0, cy = box.y() + (box.height() - kChevronH) / 2.0;
    if(!collapsed) p.drawPolyline(QPolygonF({QPointF(cx + 0.5, cy + 0.5), QPointF(cx + 5.5, cy + 5.5), QPointF(cx + 10.5, cy + 0.5)}));
    else p.drawPolyline(QPolygonF({QPointF(cx + 3.5, cy - 2.5), QPointF(cx + 8.5, cy + 2.5), QPointF(cx + 3.5, cy + 7.5)}));
    p.restore();
    if(!title.isEmpty()) {
        p.setFont(headerFont());
        p.setPen(t.text);
        const QFontMetrics fm(headerFont(), viewport());
        p.drawText(QPoint(kHeaderTextX, baselineIn(fm, box.y() - kChevronBoxDY + kHeaderTextDY, 19)), title);
    }
}

void ExplorerHomePage::paintTile(QPainter& p, int i, const Tokens& t) {
    const auto& tile = tiles_.at(i);
    const QRect hitR = tileHitRect(i);
    const QString key = tileKey(tile.uri);
    paintPlate(p, hitR.adjusted(kPlateInset, kPlateInset, -kPlateInset, -kPlateInset), selection_.contains(key), hoverKey_ == key, current_ == key, t, true);
    QIcon icon = ExplorerIcons::icon(tile.iconRole);
    if(icon.isNull()) icon = ExplorerIcons::icon(QStringLiteral("folder"));
    if(ExplorerLibraries::hasCustomIcons() && tile.local) {
        const int library = tile.known ? ExplorerLibraries::idOfKey(tile.iconRole) : -1;
        const QIcon own = library >= 0 ? ExplorerLibraries::customIcon(ExplorerLibraries::Id(library)) : ExplorerLibraries::iconForPath(QUrl(tile.uri).toLocalFile());
        if(!own.isNull()) icon = own;
    }
    drawIconIn(p, icon, QRect(hitR.x() + kTileIconX, hitR.y() + kTileIconY, kTileIcon, kTileIcon), devicePixelRatioF());
    const QFont f = textFont();
    const QFontMetrics fm(f, viewport());
    p.setFont(f);
    const int maxW = tile.pinned ? kTileTextMaxPinned : kTileTextMax;
    const int x = hitR.x() + kTileTextX;
    p.setPen(t.text);
    p.drawText(QPoint(x, baselineIn(fm, hitR.y() + kTileNameY, kTileLineH)), fm.elidedText(tile.name, Qt::ElideRight, maxW + 20));
    p.setPen(t.secondary);
    p.drawText(QPoint(x, baselineIn(fm, hitR.y() + kTileSubY, kTileLineH)), fm.elidedText(tile.subtitle, Qt::ElideRight, maxW));
    if(tile.pinned) {   // the pin under the subtitle: the redrawn "pin-nav" of the Windows theme, else the same vector pin as the navigation pane
        const QPoint c(hitR.x() + kTilePinX, hitR.y() + kTilePinY);
        if(ExplorerIcons::hasRedrawnArt(QStringLiteral("pin-nav"))) {
            const QIcon pin = ExplorerIcons::icon(QStringLiteral("pin-nav"));
            drawIconIn(p, pin, QRect(c.x() - 8, c.y() - 8, 16, 16), devicePixelRatioF());
        } else {
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.translate(c);
            p.rotate(45);
            p.setPen(Qt::NoPen);
            p.setBrush(t.pin);
            p.drawRoundedRect(QRectF(-2.5, -6, 5, 7), 1, 1);
            p.drawRect(QRectF(-4, 0.5, 8, 1.5));
            p.drawRect(QRectF(-0.5, 2, 1, 4.5));
            p.restore();
        }
    }
}

void ExplorerHomePage::paintRow(QPainter& p, int i, const Tokens& t) {
    const auto& row = rows_.at(i);
    const QRect hitR = rowHitRect(i);
    const QString key = rowKey(row.uri);
    const bool hover = hoverKey_ == key, selected = selection_.contains(key);
    paintPlate(p, hitR.adjusted(kPlateInset, kPlateInset, -kPlateInset, -kPlateInset), selected, hover, current_ == key, t, false);
    drawIconIn(p, iconForRow(row), QRect(hitR.x() + kRowIconX - kRowX, hitR.y() + kRowIconY, kRowIcon, kRowIcon), devicePixelRatioF());
    const QFont f = textFont();
    const QFontMetrics fm(f, viewport());
    p.setFont(f);
    const int nameW = std::max(40, dateX_ - kColNameX - 16);
    p.setPen(t.text);
    p.drawText(QPoint(kColNameX, baselineIn(fm, hitR.y() + kRowNameY, kTileLineH)), fm.elidedText(row.name, Qt::ElideRight, nameW));
    p.setPen(t.secondary);
    p.drawText(QPoint(kColNameX, baselineIn(fm, hitR.y() + kRowLocY, kTileLineH)), fm.elidedText(row.location, Qt::ElideMiddle, nameW));
    if(row.accessed.isValid()) {
        const int dateW = std::max(20, viewport()->width() - kRowSideMargin - dateX_);
        p.drawText(QPoint(dateX_, baselineIn(fm, hitR.y() + kRowDateY, kTileLineH)), fm.elidedText(explorerShortDateTime(row.accessed.toLocalTime()), Qt::ElideRight, dateW));
    }
    if(hover || selected) {   // inline buttons (RESUMO: 24x24, glyph 16 px, hover fill radius 4): open the folder of the file, more options
        for(int b = 1; b <= 2; ++b) {
            const QRect br = b == 1 ? rowLocationButtonRect(i) : rowMoreButtonRect(i);
            if(hover && hoverButton_ == b) {
                p.save(); p.setRenderHint(QPainter::Antialiasing, true);
                QPainterPath path; path.addRoundedRect(QRectF(br), 4, 4); p.fillPath(path, t.buttonHover); p.restore();
            }
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(t.buttonGlyph, 1.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            const QPointF c = QPointF(br.center()) + QPointF(0.5, 0.5);
            if(b == 1) {   // an open folder
                QPainterPath f1;
                f1.moveTo(c.x() - 6.5, c.y() - 4); f1.lineTo(c.x() - 6.5, c.y() + 5); f1.lineTo(c.x() + 6.5, c.y() + 5); f1.lineTo(c.x() + 6.5, c.y() - 3);
                f1.lineTo(c.x() + 1, c.y() - 3); f1.lineTo(c.x() - 1, c.y() - 5); f1.lineTo(c.x() - 5.5, c.y() - 5); f1.closeSubpath();
                p.drawPath(f1);
            } else {       // three dots
                p.setPen(Qt::NoPen); p.setBrush(t.buttonGlyph);
                for(int d = -1; d <= 1; ++d) p.drawEllipse(QPointF(c.x() + d * 5, c.y()), 1.2, 1.2);
            }
            p.restore();
        }
    }
}

void ExplorerHomePage::paintPill(QPainter& p, int pill, const Tokens& t) {
    const QRect r = pillRect(Pill(pill));
    const bool selected = int(pill_) == pill, hovered = hoverHeader_ == 3 + pill;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    path.addRoundedRect(QRectF(r), r.height() / 2.0, r.height() / 2.0);
    p.fillPath(path, selected ? t.accent : (hovered ? t.pillHoverFill : t.pillFill));
    if(!selected) {   // the inactive capsule has a 1 px border barely off its fill
        p.setPen(QPen(hovered ? t.pillHoverBorder : t.pillBorder, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), r.height() / 2.0 - 0.5, r.height() / 2.0 - 0.5);
    }
    const QColor ink = selected ? t.pillSelText : t.pillText;
    p.setPen(QPen(ink, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const QPointF c(r.x() + kPillIconX + 8, r.y() + r.height() / 2.0);
    if(pill == 0) {   // clock
        p.drawEllipse(c, 6.5, 6.5);
        p.drawPolyline(QPolygonF({QPointF(c.x(), c.y() - 3.5), QPointF(c.x(), c.y()), QPointF(c.x() + 2.8, c.y() + 1.8)}));
    } else if(pill == 1) {   // star
        QPolygonF star;
        for(int k = 0; k < 10; ++k) {
            const double a = -M_PI / 2 + k * M_PI / 5, rad = k % 2 ? 3.4 : 7.4;
            star << QPointF(c.x() + rad * std::cos(a), c.y() + 0.5 + rad * std::sin(a));
        }
        p.drawPolygon(star);
    } else {         // two people
        p.drawEllipse(QPointF(c.x() - 2, c.y() - 3.2), 2.6, 2.6);
        p.drawArc(QRectF(c.x() - 7, c.y() + 0.5, 10, 8), 0, 180 * 16);
        p.drawEllipse(QPointF(c.x() + 4.2, c.y() - 3.8), 2.0, 2.0);
        p.drawArc(QRectF(c.x() + 1.5, c.y() - 0.5, 7, 6.5), 0, 180 * 16);
    }
    p.restore();
    static const char* const labels[3] = {QT_TR_NOOP("Recentes"), QT_TR_NOOP("Favoritos"), QT_TR_NOOP("Compartilhado")};
    const QFont f = textFont(kUiPx);
    const QFontMetrics fm(f, viewport());
    p.setFont(f);
    p.setPen(ink);
    p.drawText(QPoint(r.x() + kPillTextX, baselineIn(fm, r.y(), r.height())), tr(labels[pill]));
}

void ExplorerHomePage::paintEmpty(QPainter& p, const Tokens& t) {
    const int cx = viewport()->width() / 2;
    const int top = listTop_ + kEmptyIllustrationDY - verticalScrollBar()->value();
    // illustration (the Windows ones are bitmaps, 117 px wide): two sheets and an accent badge, drawn as vectors
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(cx, top + 55);                 // the Windows bitmaps are 117 px wide: the vector art is scaled to match
    p.scale(1.25, 1.25);
    p.translate(-cx, -(top + 47));
    const QColor sheet = QColor(244, 246, 249), edge = QColor(190, 196, 204), badge = dark() ? QColor(0x4C, 0xC2, 0xFF) : QColor(0, 120, 212);
    p.setPen(QPen(edge, 1));
    p.setBrush(sheet);
    p.save(); p.translate(cx - 18, top + 42); p.rotate(-12);
    p.drawRoundedRect(QRectF(-26, -34, 52, 66), 4, 4); p.restore();
    p.drawRoundedRect(QRectF(cx - 36, top + 14, 62, 66), 4, 4);
    p.setPen(QPen(edge, 2));
    for(int k = 0; k < 3; ++k) p.drawLine(QPointF(cx - 28, top + 32 + k * 10), QPointF(cx + 18, top + 32 + k * 10));
    p.setPen(Qt::NoPen);
    p.setBrush(badge);
    const QPointF bc(cx + 26, top + 36);
    if(pill_ == Pill::Favorites) {
        QPolygonF star;
        for(int k = 0; k < 10; ++k) { const double a = -M_PI / 2 + k * M_PI / 5, rad = k % 2 ? 6.0 : 13.0; star << QPointF(bc.x() + rad * std::cos(a), bc.y() + rad * std::sin(a)); }
        p.drawPolygon(star);
    } else if(pill_ == Pill::Shared) {
        p.drawEllipse(QPointF(bc.x() + 2, bc.y() - 8), 6, 6);
        p.drawRoundedRect(QRectF(bc.x() - 9, bc.y() + 1, 22, 11), 5, 5);
    } else if(recentsAreOff()) {   // a sheet with an "i"
        p.drawEllipse(bc, 12, 12);
        p.setPen(QPen(QColor(255, 255, 255), 2.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(bc.x(), bc.y() - 1), QPointF(bc.x(), bc.y() + 6));
        p.drawPoint(QPointF(bc.x(), bc.y() - 6));
    } else {
        p.drawEllipse(bc, 12, 12);
        p.setPen(QPen(QColor(255, 255, 255), 2, Qt::SolidLine, Qt::RoundCap));
        p.drawPolyline(QPolygonF({QPointF(bc.x(), bc.y() - 6), bc, QPointF(bc.x() + 5, bc.y() + 3)}));
    }
    p.restore();
    QFont bold = textFont();
    bold.setBold(true);
    const QFontMetrics bm(bold, viewport());
    const QString title = emptyTitle();
    const int titleTop = listTop_ + kEmptyTitleDY - verticalScrollBar()->value();
    p.setFont(bold);
    p.setPen(t.text);
    if(!title.isEmpty()) p.drawText(QRect(cx - kEmptyBodyW / 2, titleTop, kEmptyBodyW, bm.height() + 2), Qt::AlignHCenter | Qt::AlignTop, bm.elidedText(title, Qt::ElideRight, kEmptyBodyW));
    const QFont small = textFont();
    const QFontMetrics sm(small, viewport());
    p.setFont(small);
    const QStringList lines = emptyBodyLines();
    const int bodyTop = title.isEmpty() ? titleTop : listTop_ + kEmptyBodyDY - verticalScrollBar()->value();
    for(int i = 0; i < lines.size(); ++i) p.drawText(QRect(cx - kEmptyBodyW / 2, bodyTop + i * kEmptyLine, kEmptyBodyW, 18), Qt::AlignHCenter | Qt::AlignTop, lines.at(i));
    const QRect link = emptyLinkRect();
    if(!link.isEmpty()) {
        p.setPen(t.link);
        p.drawText(QPoint(link.x(), baselineIn(sm, link.y(), link.height())), emptyLinkText());
        if(hoverHeader_ == 6) p.drawLine(link.bottomLeft() + QPoint(0, -1), link.bottomRight() + QPoint(0, -1));
    }
}

void ExplorerHomePage::paintEvent(QPaintEvent*) {
    const Tokens t(dark());
    QPainter p(viewport());
    p.fillRect(viewport()->rect(), t.bg);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const QRect clip = viewport()->rect();
    // Quick access
    if(!quickHidden()) paintHeader(p, quickChevronRect(), tr("Acesso rápido"), quickCollapsed_, hoverHeader_ == 1, t);
    if(!quickCollapsed_) {
        for(int i = 0; i < tiles_.size(); ++i) {
            if(!tileHitRect(i).intersects(clip)) continue;
            paintTile(p, i, t);
        }
    }
    // pills + list
    paintHeader(p, listChevronRect(), QString(), listCollapsed_, hoverHeader_ == 2, t);
    for(int k = 0; k < 3; ++k) paintPill(p, k, t);
    if(listCollapsed_) return;
    if(rows_.isEmpty()) { paintEmpty(p, t); return; }
    p.setFont(textFont(kUiPx));
    p.setPen(t.text);
    const QFontMetrics fm(textFont(kUiPx), viewport());
    const QRect ch = columnHeaderRect();
    const int hb = baselineIn(fm, ch.y(), ch.height());
    p.drawText(QPoint(kColNameHeaderX, hb), tr("Nome"));
    p.drawText(QPoint(dateX_, hb), tr("Data de acesso"));
    if(activityX_ + 90 <= viewport()->width() - kRowSideMargin) p.drawText(QPoint(activityX_, hb), tr("Atividade"));
    // virtual rows: only the visible range is painted
    const int vs = verticalScrollBar()->value();
    const int first = std::max(0, (vs - (listTop_ + kRowsDY)) / kRowPitch);
    const int last = std::min<int>(rows_.size() - 1, (vs + viewport()->height() - (listTop_ + kRowsDY)) / kRowPitch);
    for(int i = first; i <= last; ++i) paintRow(p, i, t);
}

}  // namespace PCManFM
