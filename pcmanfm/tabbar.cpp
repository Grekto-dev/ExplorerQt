/*

	Copyright (C) 2014  Kuzma Shapran <kuzma.shapran@gmail.com>

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with this program; if not, write to the Free Software Foundation, Inc.,
    51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/


#include "tabbar.h"
#include "explorertokens.h"
#include "exploreranimation.h"
#include "explorerwindowshape.h"
#include <QPainter>
#include <QRegion>
#include <QPaintEvent>
#include <QPointer>
#include <QMouseEvent>
#include <QApplication>
#include <QDrag>
#include <QStyleOptionTab>
#include <QToolTip>
#include <QToolButton>
#include <QHelpEvent>
#include <QFontMetrics>
#include <QMimeData>
#include <algorithm>
#include <cstring>
#include <typeinfo>

namespace PCManFM {

const char* TabBar::tabDropped = "_pcmanfm_tab_dropped";

TabBar::TabBar(QWidget *parent):
    QTabBar(parent),
    dragStarted_(false),
    detachable_(true)
{
    setElideMode(Qt::ElideRight); // works with minimumTabSizeHint()
    connect(this, &QTabBar::currentChanged, this, &TabBar::watchActiveAnchor);
}

void TabBar::enableExplorerTabs() {
    setProperty("explorerTabs", true);
    for(int i = 0; i < count(); ++i) addSlideAnchor(i);
    watchActiveAnchor();
}

QTabBar::ButtonPosition TabBar::slideAnchorSide() const {
    return style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, this) == LeftSide ? RightSide : LeftSide;
}

void TabBar::addSlideAnchor(int index) {
    const auto side = slideAnchorSide();
    if(tabButton(index, side)) return;
    // Let QTabBar lay out this point with the card, including drag animation and scrolling.
    // Qt only replaces/removes the widget on the close side when tabsClosable changes.
    auto* anchor = new QWidget(this);
    anchor->setFixedSize(0, 0);
    anchor->setFocusPolicy(Qt::NoFocus);
    anchor->setAttribute(Qt::WA_TransparentForMouseEvents);
    setTabButton(index, side, anchor);
}

void TabBar::mousePressEvent(QMouseEvent *event) {
    QTabBar::mousePressEvent(event);
    if(detachable_) {
        if(event->button() == Qt::LeftButton && tabAt(event->pos()) > -1) {
            dragStartPosition_ = event->pos();
        }
        else {
            dragStartPosition_ = QPoint();
        }
        dragStarted_ = false;
    }
}

void TabBar::mouseMoveEvent(QMouseEvent *event)
{
    if(!detachable_) {
        QTabBar::mouseMoveEvent(event);
        watchFloatingTab();
        return;
    }

    if(!dragStarted_ && !dragStartPosition_.isNull()
       && (event->pos() - dragStartPosition_).manhattanLength() >= QApplication::startDragDistance()) {
        dragStarted_ = true;
    }

    if((event->buttons() & Qt::LeftButton)
       && dragStarted_
       && !QRect(window()->mapToGlobal(ExplorerWindowShapeController::visibleFrame(window()).topLeft()), ExplorerWindowShapeController::visibleFrame(window()).size()).contains(event->globalPosition().toPoint())) {
        if(currentIndex() == -1) {
            return;
        }

        // NOTE: To be on the safe side (especially under Wayland), we detach or drop the tab
        // only after finishing the DND; see MainWindow::dropEvent and the queued connection
        // to TabBar::tabDetached in MainWindow.

        QPointer<QDrag> drag = new QDrag(this);
        QMimeData *mimeData = new QMimeData;
        mimeData->setData(QStringLiteral("application/pcmanfm-qt-tab"), QByteArray());
        drag->setMimeData(mimeData);
        int N = count();
        Qt::DropAction dragged = drag->exec(Qt::MoveAction);
        if(dragged != Qt::MoveAction) {
            // The drop was not accepted (by any PCManFM-Qt window).
            // The tab will be detached if there is more than one tab.
            if(N > 1) {
                Q_EMIT tabDetached();
            }
            else {
                finishMouseMoveEvent();
            }
        }
        else {
            // Since another app can also accept this drop, we check if the object property
            // "_pcmanfm_tab_dropped" is set (by MainWindow::dropEvent) and detach the tab
            // if it is not; otherwise, the tab will be dropped into one of our windows.
            if(property(tabDropped).toBool()) {
                setProperty(tabDropped, QVariant()); // reset the property
            }
            else {
                if(N > 1)
                    Q_EMIT tabDetached();
                else
                    finishMouseMoveEvent();
            }
        }
        event->accept();
        drag->deleteLater();
    }
    else {
        QTabBar::mouseMoveEvent(event);
        watchFloatingTab();
    }
}

void TabBar::finishMouseMoveEvent() {
    QMouseEvent finishingEvent(QEvent::MouseMove, QPoint(), QCursor::pos(), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    mouseMoveEvent(&finishingEvent);
}

void TabBar::releaseMouse() {
    QMouseEvent releasingEvent(QEvent::MouseButtonRelease, QPoint(), QCursor::pos(), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    mouseReleaseEvent(&releasingEvent);
}

void TabBar::mouseReleaseEvent(QMouseEvent *event) {
    if(detachable_) { // reset drag info
        dragStarted_ = false;
        dragStartPosition_ = QPoint();
    }

#if (QT_VERSION < QT_VERSION_CHECK(6,11,0))
    if (event->button() == Qt::MiddleButton) {
        int index = tabAt(event->pos());
        if (index != -1) {
            Q_EMIT tabCloseRequested(index);
        }
    }
#else
    if (!tabsClosable() && event->button() == Qt::MiddleButton) {
        int index = tabAt(event->pos());
        if (index != -1) {
            Q_EMIT tabCloseRequested(index);
        }
    }
#endif
    QTabBar::mouseReleaseEvent(event);
}

// Let the main window receive dragged tabs!
void TabBar::dragEnterEvent(QDragEnterEvent *event) {
    if(detachable_ && event->mimeData()->hasFormat(QStringLiteral("application/pcmanfm-qt-tab"))) {
        event->ignore();
    }
}

// Explorer look (A13): QSS paints the card (title colour transparent there); icon and title are painted here.
// '&&' is the escape MainWindow applies for the QTabBar API: undo it and draw without mnemonic processing.
QString TabBar::displayTitle(const QString& tabText) {
    QString t = tabText;
    t.replace(QStringLiteral("&&"), QStringLiteral("&"));
    return t;
}

// icon at +8 and title at +35 from the card edge; the close button keeps the right 40 px (A13)
void TabBar::paintLabel(QPainter* p, const QRect& card, const QIcon& icon, const QString& text) const {
    if(!icon.isNull()) {
        p->drawPixmap(QRect(card.left() + 8, card.top() + (card.height() - 16) / 2, 16, 16), icon.pixmap(QSize(16, 16), devicePixelRatioF()));
    }
    const auto& c = ExplorerTokens::chrome(ExplorerAnimation::darkMode());
    const QRect textRect(card.left() + 35, card.top(), qMax(0, card.width() - 35 - 40), card.height());
    p->setPen(QColor(QLatin1String(c.text)));
    p->setFont(font());
    p->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                QFontMetrics(font()).elidedText(displayTitle(text), Qt::ElideRight, textRect.width()));
}

// QTabBar renders the tab being dragged (movable tabs) into a floating child, QMovableTabWidget, through the style - not
// through paintEvent - so the card shows up there without icon/title (they are transparent/zero-sized in QSS). Complete the
// floating child with the same label, and leave the dragged tab out of paintEvent (it would be painted twice: once on its
// old slot, once on the card).
// (QMovableTabWidget has no Q_OBJECT, so metaObject() says "QWidget": recognise it by its RTTI name.)
static bool isFloatingTab(const QObject* o) {
    const auto* w = qobject_cast<const QWidget*>(o);
    return w && std::strstr(typeid(*w).name(), "QMovableTabWidget") != nullptr;
}

QWidget* TabBar::floatingTab() const {
    for(QObject* o : children()) {
        if(isFloatingTab(o) && static_cast<QWidget*>(o)->isVisible()) return static_cast<QWidget*>(o);
    }
    return nullptr;
}

void TabBar::watchFloatingTab() {
    for(QObject* o : children()) {
        if(isFloatingTab(o) && o != floatingWatched_) {
            o->installEventFilter(this);
            floatingWatched_ = static_cast<QWidget*>(o);
            Q_EMIT activeCardGeometryChanged();
        }
    }
}

bool TabBar::eventFilter(QObject* watched, QEvent* event) {
    if((watched == floatingWatched_ || watched == activeAnchor_)
       && (event->type() == QEvent::Move || event->type() == QEvent::Show || event->type() == QEvent::Hide)) {
        Q_EMIT activeCardGeometryChanged();
    }
    if(event->type() == QEvent::Paint && watched == floatingWatched_ && property("explorerTabs").toBool() && currentIndex() >= 0) {
        auto* w = static_cast<QWidget*>(watched);
        watched->event(event);   // its own painting first (the card), then the label on top of it
        const int overlap = qMax(0, (w->width() - tabRect(currentIndex()).width()) / 2);   // QTabBar grows the pixmap by the tab overlap
        QPainter p(w);
        paintLabel(&p, QRect(overlap, 0, w->width() - 2 * overlap, w->height()), tabIcon(currentIndex()), tabText(currentIndex()));
        return true;
    }
    return QTabBar::eventFilter(watched, event);
}

QRect TabBar::activeCardRect() const {
    const int i = currentIndex();
    if(i < 0 || !isTabVisible(i)) return {};
    const QRect slot = tabRect(i);
    if(const QWidget* floating = floatingTab()) {
        const int overlap = qMax(0, (floating->width() - slot.width()) / 2);
        return floating->geometry().adjusted(overlap, 0, -overlap, 0).intersected(rect());
    }
    return slot.translated(slideOffset(i), 0).intersected(rect());
}

QRegion TabBar::scrollButtonRegion() const {
    QRegion blocked;
    if(usesScrollButtons()) {
        // Qt's direct tool-button children are its scroll arrows, not its tab close buttons.
        for(const auto* button : findChildren<QToolButton*>(Qt::FindDirectChildrenOnly)) {
            if(!button->isHidden()) blocked += button->geometry();
        }
    }
    return blocked;
}

void TabBar::watchActiveAnchor() {
    if(!property("explorerTabs").toBool()) return;
    QWidget* anchor = tabButton(currentIndex(), slideAnchorSide());
    if(anchor != activeAnchor_) {
        if(activeAnchor_) activeAnchor_->removeEventFilter(this);
        activeAnchor_ = anchor;
        if(activeAnchor_) activeAnchor_->installEventFilter(this);
    }
    Q_EMIT activeCardGeometryChanged();
}

void TabBar::tabLayoutChange() {
    QTabBar::tabLayoutChange();
    watchActiveAnchor();
}

// tabRect() includes scrolling but not the animated displacement. Qt's side widgets
// move with the painted tab; subtract the style's undisplaced position to get the slide.
int TabBar::slideOffset(int index) const {
    if(shape() != QTabBar::RoundedNorth && shape() != QTabBar::TriangularNorth && shape() != QTabBar::RoundedSouth && shape() != QTabBar::TriangularSouth) {
        return 0;
    }
    const auto side = slideAnchorSide();
    const QWidget* anchor = tabButton(index, side);
    if(!anchor) return 0;
    QStyleOptionTab opt;
    initStyleOption(&opt, index);
    const auto home = side == LeftSide ? QStyle::SE_TabBarTabLeftButton : QStyle::SE_TabBarTabRightButton;
    return anchor->x() - style()->subElementRect(home, &opt, this).x();
}

void TabBar::paintEvent(QPaintEvent* event) {
    QTabBar::paintEvent(event);
    if(!property("explorerTabs").toBool()) {
        return;
    }
    const bool dragging = floatingTab() != nullptr;
    QPainter p(this);
    for(int i = 0; i < count(); ++i) {
        const QRect r = tabRect(i).translated(slideOffset(i), 0);   // where the card is drawn right now
        if(!r.intersects(event->rect()) || (dragging && i == currentIndex())) {
            continue;
        }
        paintLabel(&p, r, tabIcon(i), tabText(i));
    }
}

bool TabBar::event(QEvent* event) {
    if(event->type() == QEvent::ToolTip && property("explorerTabs").toBool()) {
        auto* help = static_cast<QHelpEvent*>(event);
        const int i = tabAt(help->pos());
        if(i >= 0 && tabToolTip(i).isEmpty()) {   // an explicit tooltip wins; otherwise show the full title when it is elided
            const QString title = displayTitle(tabText(i));
            if(QFontMetrics(font()).horizontalAdvance(title) > qMax(0, tabRect(i).width() - 35 - 40)) {
                QToolTip::showText(help->globalPos(), title, this, tabRect(i));
            }
            else {
                QToolTip::hideText();
            }
            return true;
        }
    }
    return QTabBar::event(event);
}

// Limit the size of large tabs to 2/3 of the width of the tabbar.
QSize TabBar::tabSizeHint(int index) const {
    if(property("explorerTabs").toBool()) {
        return QSize(240, 32);
    }
    switch (shape()) {
    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        return QSize(QTabBar::tabSizeHint(index).width(),
                     std::min(2 * height() / 3, QTabBar::tabSizeHint(index).height()));
    default:
        return QSize(std::min(2 * width() / 3, QTabBar::tabSizeHint(index).width()),
                     QTabBar::tabSizeHint(index).height());
    }
}

// Set minimumTabSizeHint to tabSizeHint to keep tabs from shrinking with eliding.
QSize TabBar::minimumTabSizeHint(int index) const {
    return tabSizeHint(index);
}

void TabBar::tabInserted(int index) {
    if(property("explorerTabs").toBool()) addSlideAnchor(index);
    // WARNING: Qt6 has a bug that does not show the tabbar in our window on inserting the first
    // tab unless the tab layout is updated after its insertion. Usually, the tab text is reset
    // in MainWindow and the layout is updated, but it is also possible that the text is never
    // touched after the insertion. Therefore, we need the following workaround.
    if(!autoHide() && index == 0 && count() == 1) {
        updateGeometry();
    }
}

}
