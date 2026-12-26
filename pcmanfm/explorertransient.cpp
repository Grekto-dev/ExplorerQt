// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorertransient.h"
#include "explorerscroll.h"
#include "explorercontextmenu.h"
#include "exploreranimation.h"
#include "explorericons.h"
#include "explorertokens.h"

#include <QApplication>
#include <QCompleter>
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QHelpEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>
#include <QSet>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QWindow>

namespace PCManFM {
namespace ExplorerTransient {

// ---- texts ------------------------------------------------------------------------------------------------------------------------
// Literals go straight to translate() so that lupdate sees them (docs: i18n catalogue notes).
QString copyHereText() { return QCoreApplication::translate("PCManFM::ExplorerTransient", "&Copiar aqui"); }
QString moveHereText() { return QCoreApplication::translate("PCManFM::ExplorerTransient", "&Mover para cá"); }
QString linkHereText() { return QCoreApplication::translate("PCManFM::ExplorerTransient", "Criar &atalhos aqui"); }
QString cancelText() { return QCoreApplication::translate("PCManFM::ExplorerTransient", "Ca&ncelar"); }
QString closeTabText() { return QCoreApplication::translate("PCManFM::ExplorerTransient", "Fechar guia"); }
QString closeOthersText() { return QCoreApplication::translate("PCManFM::ExplorerTransient", "Fechar outras guias"); }
QString closeRightText() { return QCoreApplication::translate("PCManFM::ExplorerTransient", "Fechar guias à direita"); }
QString duplicateTabText() { return QCoreApplication::translate("PCManFM::ExplorerTransient", "Duplicar guia"); }

// ---- drop menu --------------------------------------------------------------------------------------------------------------------
DropMenuActions fillDropMenu(QMenu* menu, Qt::DropActions possible) {
    DropMenuActions a;
    if(possible.testFlag(Qt::CopyAction)) a.copy = menu->addAction(copyHereText());
    if(possible.testFlag(Qt::MoveAction)) a.move = menu->addAction(moveHereText());
    if(possible.testFlag(Qt::LinkAction)) a.link = menu->addAction(linkHereText());
    menu->addSeparator();
    a.cancel = menu->addAction(cancelText());
    // Windows draws this menu as a classic one in every configuration (measured, dark and light): same as the navigation pane menu.
    ExplorerContextMenu::applyClassicStyle(menu);
    return a;
}

Qt::DropAction askDropAction(Qt::DropActions possible, const QPoint& globalPos, QWidget* parent) {
    QMenu menu(parent);
    const DropMenuActions a = fillDropMenu(&menu, possible);
    const QAction* chosen = menu.exec(globalPos);
    if(chosen && chosen == a.copy) return Qt::CopyAction;
    if(chosen && chosen == a.move) return Qt::MoveAction;
    if(chosen && chosen == a.link) return Qt::LinkAction;
    return Qt::IgnoreAction;
}

bool isLibfmDropMenu(const QObject* menu) {
    return menu && qstrcmp(menu->metaObject()->className(), "Fm::DndActionMenu") == 0;
}

void dressLibfmDropMenu(QMenu* menu) {
    if(!menu || menu->property("explorerDropDressed").toBool()) return;
    menu->setProperty("explorerDropDressed", true);
    // libfm builds the rows in its constructor with its own (source or translated) words; they are recognised by those words.
    const auto words = [](const char* source) {
        return QSet<QString>{QString::fromLatin1(source), QCoreApplication::translate("Fm::DndActionMenu", source)};
    };
    const QSet<QString> copy = words("Copy here"), move = words("Move here"), link = words("Create symlink here"), cancel = words("Cancel");
    for(QAction* action : menu->actions()) {
        if(action->isSeparator()) continue;
        const QString text = action->text();
        if(copy.contains(text)) { action->setText(copyHereText()); action->setIcon(QIcon()); }   // libfm's copy row carries a theme icon; Windows' has none
        else if(move.contains(text)) action->setText(moveHereText());
        else if(link.contains(text)) action->setText(linkHereText());
        else if(cancel.contains(text)) action->setText(cancelText());
    }
    ExplorerContextMenu::applyClassicStyle(menu);
}

// ---- tab menu ---------------------------------------------------------------------------------------------------------------------
TabMenu buildTabMenu(QWidget* parent, int tabCount, int tabIndex) {
    TabMenu t;
    t.menu = new QMenu(parent);
    t.menu->setObjectName(QStringLiteral("explorerTabMenu"));
    // The shortcut is part of the text (after a tab: right-aligned column) and not a registered shortcut: the window already owns Ctrl+W.
    t.close = t.menu->addAction(ExplorerIcons::icon(QStringLiteral("close")),
                                closeTabText() + QLatin1Char('\t') + QKeySequence(Qt::CTRL | Qt::Key_W).toString(QKeySequence::NativeText));
    t.closeOthers = t.menu->addAction(closeOthersText());
    t.closeRight = t.menu->addAction(closeRightText());
    t.duplicate = t.menu->addAction(ExplorerIcons::icon(QStringLiteral("copy")), duplicateTabText());
    t.closeOthers->setEnabled(tabCount > 1);
    t.closeRight->setEnabled(tabIndex >= 0 && tabIndex < tabCount - 1);
    ExplorerAnimation::styleContextMenu(t.menu);   // the same menu constants as every modern menu of the app; a right-click menu: no fade
    // The 8 px corners of the sheet need a translucent window: only where the window system composites (else the popup stays square).
    if(ExplorerContextMenu::popupCompositingAvailable()) t.menu->setAttribute(Qt::WA_TranslucentBackground, true);
    return t;
}

// ---- tooltips ---------------------------------------------------------------------------------------------------------------------
QString tooltipStyleSheet(bool dark) {
    const auto& c = ExplorerTokens::chrome(dark);
    // Measured on the VM (M-F f3 + 2-tooltips): dark fill #2c2c2c/#2b2b2b, text #ffffff, 1 px border #767676 (item tip); light fill #f9f9f9,
    // border #e4e4e4/#e5e5e5, text #1b1b1b (command bar; the list's infotip is #575757 there: the app keeps one ink). Radius: light 3-4 px;
    // dark: square on the item tip, command-bar tip INFERRED 4 px like light. Item tip: 6-7 px between border and ink, height 15 N + 5.
    // Command-bar tip: 64 x 29 around "Recortar" (ink 10 px from the left border).
    const QString text = dark ? QStringLiteral("#ffffff") : QString::fromLatin1(c.text);
    const QString border = dark ? QString::fromLatin1(c.tipBorder) : QStringLiteral("#e5e5e5");
    const QString radius = dark ? QStringLiteral("0") : QStringLiteral("3");
    return QStringLiteral(
        "QToolTip { background:%1; color:%2; border:1px solid %3; border-radius:%4px; padding:0 2px; }")
        .arg(QLatin1String(c.tipBg), text, border, radius);
}

// The command-bar kind (XAML tip in the VM): measured dark fill #2c2c2c with NO visible border and ~4 px corners; light fill #f9f9f9, border
// #e5e5e5, ~4 px corners. It is a widget-level sheet of that one tip label (a dynamic-property selector is not re-evaluated for tips).
static QString commandTipStyleSheet(bool dark, bool rounded) {
    const auto& c = ExplorerTokens::chrome(dark);
    const QString fill = dark ? QStringLiteral("#2c2c2c") : QString::fromLatin1(c.tipBg);
    const QString border = dark ? fill : QStringLiteral("#e5e5e5");
    const QString text = dark ? QStringLiteral("#ffffff") : QString::fromLatin1(c.text);
    return QStringLiteral("QToolTip { background:%1; color:%2; border:1px solid %3; border-radius:%4px; padding:%5px %6px; }")
        .arg(fill, text, border).arg(rounded ? 4 : 0).arg(kCommandTipPadY).arg(kCommandTipPadX);
}

namespace {

QWidget* visibleTipLabel() {
    for(QWidget* w : QApplication::topLevelWidgets())
        if(w->isVisible() && w->inherits("QTipLabel")) return w;
    return nullptr;
}

class TipPlacer final : public QObject {
public:
    TipPlacer(QWidget* tip, QToolButton* owner) : QObject(tip), tip_(tip), owner_(owner) { tip->installEventFilter(this); }
    static void place(QWidget* tip, QToolButton* owner) {
        if(!owner || !tip) return;
        tip->ensurePolished();
        if(tip->size() != tip->sizeHint() + QSize(1, 1) && tip->size() != tip->sizeHint()) tip->adjustSize();
        const QPoint top = owner->mapToGlobal(QPoint(owner->width() / 2, 0));
        QPoint at(top.x() - tip->width() / 2, top.y() - kTipGapAboveButton - tip->height());
        if(const QScreen* screen = owner->screen()) {
            const QRect area = screen->availableGeometry();
            if(at.y() < area.top()) at.setY(owner->mapToGlobal(QPoint(0, owner->height())).y() + kTipGapAboveButton);   // no room above: below
            at.setX(qBound(area.left(), at.x(), qMax(area.left(), area.right() - tip->width() + 1)));
        }
        at -= tip->geometry().topLeft() - tip->pos();   // move() positions the frame; the box we place is the client area (they differ on some platforms)
        if(tip->pos() != at) tip->move(at);
    }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == tip_ && event->type() == QEvent::Resize) place(tip_, owner_);
        return false;
    }
private:
    QPointer<QWidget> tip_;
    QPointer<QToolButton> owner_;
};

// Command-bar buttons: the tip is centred on the button and sits above it (measured). Other buttons keep Qt's placement (not measured).
bool showCommandTip(QToolButton* button, const QHelpEvent* he) {
    const QString text = button->toolTip();
    if(text.isEmpty()) return false;
    QToolTip::showText(he->globalPos(), text, button, button->rect());
    QWidget* tip = visibleTipLabel();
    if(!tip) return true;
    const QString sheet = commandTipStyleSheet(ExplorerAnimation::darkMode(), ExplorerContextMenu::popupCompositingAvailable());
    if(tip->styleSheet() != sheet) tip->setStyleSheet(sheet);
    // The sheet and Qt's own sizing change the box after this call returns: the tip keeps itself above the button whenever it is resized.
    if(!tip->property("explorerTipPlacer").toBool()) {
        tip->setProperty("explorerTipPlacer", true);
        new TipPlacer(tip, button);
    }
    TipPlacer::place(tip, button);
    QTimer::singleShot(0, tip, [tip = QPointer<QWidget>(tip), owner = QPointer<QToolButton>(button)] { TipPlacer::place(tip, owner); });
    return true;
}

bool isCommandBarButton(const QObject* o) {
    const auto* button = qobject_cast<const QToolButton*>(o);
    if(!button) return false;
    const auto* bar = qobject_cast<const QToolBar*>(button->parentWidget());
    return bar && bar->objectName() == QLatin1String("explorerCommands");
}

// ---- suggestion popup -------------------------------------------------------------------------------------------------------------
QWidget* anchorOf(QLineEdit* edit) {
    for(QWidget* w = edit; w; w = w->parentWidget())
        if(w->objectName() == QLatin1String("explorerAddress") && !qobject_cast<QLineEdit*>(w)) return w;
    return edit;
}

// Owned by the popup. Puts the popup under the address field with the field's width, paints the surface (rounded bottom corners when
// the window system composites), keeps the placement when the window moves or is resized.
class SuggestPopup final : public QObject {
public:
    SuggestPopup(QLineEdit* edit, QCompleter* completer, QListView* popup)
        : QObject(popup), edit_(edit), completer_(completer), popup_(popup) {
        popup_->setObjectName(QStringLiteral("explorerSuggest"));
        translucent_ = ExplorerContextMenu::popupCompositingAvailable();
        if(translucent_) popup_->setAttribute(Qt::WA_TranslucentBackground, true);
        completer_->setMaxVisibleItems(kSuggestMaxRows);
        popup_->setMouseTracking(true);
        popup_->setTextElideMode(Qt::ElideMiddle);
        popup_->installEventFilter(this);
        popup_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        ExplorerScroll::Area::watch(popup_, {{}, {}, true});
        restyle();
    }
    void place() {
        if(!edit_ || !popup_ || !popup_->isVisible()) return;
        QWidget* anchor = anchorOf(edit_);
        const int rows = popup_->model() ? popup_->model()->rowCount() : 0;
        const int visible = qMin(rows, completer_->maxVisibleItems());
        const int rowH = qMax(popup_->sizeHintForRow(0), 1);
        const int height = visible * rowH + 2 * kSuggestFrame;
        QPoint topLeft = anchor->mapToGlobal(QPoint(0, anchor->height()));
        if(const QScreen* screen = anchor->screen()) {
            const QRect area = screen->availableGeometry();
            if(topLeft.y() + height > area.bottom() + 1) topLeft.setY(anchor->mapToGlobal(QPoint(0, 0)).y() - height);   // no room below: above
        }
        const QRect want(topLeft, QSize(anchor->width(), height));
        if(popup_->geometry() != want) popup_->setGeometry(want);
    }
    void restyle() {
        const bool dark = ExplorerAnimation::darkMode();
        if(styled_ == (dark ? 1 : 0)) return;
        styled_ = dark ? 1 : 0;
        popup_->setStyleSheet(suggestStyleSheet(dark, translucent_));
    }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == popup_) {
            switch(event->type()) {
            case QEvent::Show: {
                restyle();
                place();
                if(QWidget* w = edit_ ? edit_->window() : nullptr) if(w != window_) {
                    if(window_) window_->removeEventFilter(this);
                    window_ = w;
                    window_->installEventFilter(this);
                }
                break;
            }
            case QEvent::Resize: case QEvent::Move: place(); break;   // QCompleter sizes the popup its own way after showing it
            case QEvent::Paint:
                if(translucent_) paintSurface();
                break;
            default: break;
            }
        }
        else if(watched == window_ && (event->type() == QEvent::Resize || event->type() == QEvent::Move)) {
            place();
        }
        return false;
    }
private:
    // Bottom corners rounded, top corners square (flush with the field). Built as a ring: the outer shape filled with the border colour, the
    // shape inset by 1 px filled with the surface, both on whole-pixel coordinates (a hairline stroke leaves the square corners half covered).
    static QPainterPath bottomRounded(const QRectF& r, qreal radius) {
        QPainterPath path;
        const qreal d = 2 * radius;
        path.moveTo(r.left(), r.top());
        path.lineTo(r.right(), r.top());
        path.lineTo(r.right(), r.bottom() - radius);
        path.arcTo(r.right() - d, r.bottom() - d, d, d, 0, -90);
        path.lineTo(r.left() + radius, r.bottom());
        path.arcTo(r.left(), r.bottom() - d, d, d, 270, -90);
        path.closeSubpath();
        return path;
    }
    void paintSurface() {
        const bool dark = ExplorerAnimation::darkMode();
        const auto pal = ExplorerContextMenu::palette(dark);
        const QRectF box(popup_->rect());
        QPainter p(popup_);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillPath(bottomRounded(box, kSuggestCornerRadius), QColor(dark ? QStringLiteral("#121212") : QStringLiteral("#d2d2d2")));
        p.fillPath(bottomRounded(box.adjusted(1, 1, -1, -1), kSuggestCornerRadius - 1), QColor(QLatin1String(pal.bg)));
    }
    QPointer<QLineEdit> edit_;
    QPointer<QCompleter> completer_;
    QPointer<QListView> popup_;
    QPointer<QWidget> window_;
    bool translucent_ = false;
    int styled_ = -1;
};

class TransientFilter final : public QObject {
public:
    using QObject::QObject;
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        switch(event->type()) {
        case QEvent::Polish:
            if(auto* menu = qobject_cast<QMenu*>(watched)) {
                if(isLibfmDropMenu(menu)) dressLibfmDropMenu(menu);
            }
            else if(auto* edit = qobject_cast<QLineEdit*>(watched)) {
                if(edit->completer() && qstrcmp(edit->metaObject()->className(), "Fm::PathEdit") == 0) dressCompleter(edit);
            }
            else if(auto* tip = qobject_cast<QWidget*>(watched); tip && tip->isWindow() && tip->inherits("QTipLabel")) {
                // Rounded corners need a translucent window: only where the window system composites (else square).
                if(ExplorerContextMenu::popupCompositingAvailable()) tip->setAttribute(Qt::WA_TranslucentBackground, true);
                else if(tip->styleSheet().isEmpty()) tip->setStyleSheet(QStringLiteral("QToolTip { border-radius:0; }"));
            }
            break;
        case QEvent::ToolTip:
            if(isCommandBarButton(watched)) return showCommandTip(static_cast<QToolButton*>(watched), static_cast<QHelpEvent*>(event));
            break;
        default: break;
        }
        return false;
    }
};

}  // namespace

QString suggestStyleSheet(bool dark, bool translucent) {
    const auto pal = ExplorerContextMenu::palette(dark);
    const QString text = dark ? QStringLiteral("#e0e0e0") : QString::fromLatin1(ExplorerTokens::chrome(false).text);
    const QString border = dark ? QStringLiteral("#121212") : QStringLiteral("#d2d2d2");
    // Translucent: the surface (rounded bottom corners, border) is painted by SuggestPopup and the list is transparent; opaque: a square
    // frame. Both leave 2 px between the outer edge and the rows. Rows: 40 px, ink 16 px from the outer edge (measured, M-F f4).
    const QString frame = translucent
        ? QStringLiteral("background:transparent; border:0; padding:%1px;").arg(kSuggestFrame)
        : QStringLiteral("background:%1; border:1px solid %2; padding:%3px;").arg(QLatin1String(pal.bg), border).arg(kSuggestFrame - 1);
    return QStringLiteral(
        "QListView#explorerSuggest { %1 outline:0; color:%2; }"
        "QListView#explorerSuggest::item { height:%3px; padding-left:%4px; margin:0 4px; border:0; border-radius:4px; background:transparent; color:%2; }"
        "QListView#explorerSuggest::item:hover, QListView#explorerSuggest::item:selected { background:%5; color:%2; }"
        "QListView#explorerSuggest QScrollBar:vertical { background:transparent; width:10px; margin:2px 2px 6px 0; border:0; }"
        "QListView#explorerSuggest QScrollBar::handle:vertical { background:%6; border-radius:3px; min-height:24px; margin:0 2px; }"
        "QListView#explorerSuggest QScrollBar::add-line:vertical, QListView#explorerSuggest QScrollBar::sub-line:vertical { height:0; }"
        "QListView#explorerSuggest QScrollBar::add-page:vertical, QListView#explorerSuggest QScrollBar::sub-page:vertical { background:transparent; }")
        .arg(frame, text).arg(kSuggestRowHeight).arg(10).arg(QLatin1String(pal.hover), QLatin1String(pal.disabled));
}

void dressCompleter(QLineEdit* edit) {
    if(!edit || !edit->completer() || edit->property("explorerSuggestDressed").toBool()) return;
    auto* popup = qobject_cast<QListView*>(edit->completer()->popup());
    if(!popup) return;
    edit->setProperty("explorerSuggestDressed", true);
    new SuggestPopup(edit, edit->completer(), popup);
}

void install(QObject* application) {
    if(!application || application->property("explorerTransientInstalled").toBool()) return;
    application->setProperty("explorerTransientInstalled", true);
    auto* filter = new TransientFilter(application);
    application->installEventFilter(filter);
}

}  // namespace ExplorerTransient
}  // namespace PCManFM
