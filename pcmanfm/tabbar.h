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


#ifndef FM_TABBAR_H
#define FM_TABBAR_H

#include <QTabBar>
#include <QPointer>

class QMouseEvent;
class QPainter;
class QIcon;

namespace PCManFM {

class TabBar : public QTabBar {
Q_OBJECT

public:
    explicit TabBar(QWidget *parent = nullptr);
    void finishMouseMoveEvent();
    void releaseMouse();

    void setDetachable(bool detachable) {
        detachable_ = detachable;
        // also, reset drag info
        dragStarted_ = false;
        dragStartPosition_ = QPoint();
    }

    // Title as shown on the tab: undo the '&&' mnemonic escape MainWindow applies for QTabBar.
    static QString displayTitle(const QString& tabText);
    void enableExplorerTabs();

    // Visual geometry for the title strip's join; tabRect() alone misses the drag offset.
    QRect activeCardRect() const;
    QRegion scrollButtonRegion() const;

    // An object property used for knowing whether
    // a tab is dropped into one of our windows:
    static const char* tabDropped;

Q_SIGNALS:
    void tabDetached();
    void activeCardGeometryChanged();

protected:
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    QSize tabSizeHint (int index) const override;
    QSize minimumTabSizeHint (int index) const override;
    void tabInserted(int index) override;
    void tabLayoutChange() override;

private:
    void paintLabel(QPainter* p, const QRect& card, const QIcon& icon, const QString& text) const;
    QWidget* floatingTab() const;
    int slideOffset(int index) const;
    void watchFloatingTab();
    void addSlideAnchor(int index);
    void watchActiveAnchor();
    ButtonPosition slideAnchorSide() const;
    QPointer<QWidget> floatingWatched_;
    QPointer<QWidget> activeAnchor_;
    QPoint dragStartPosition_;
    bool dragStarted_;
    bool detachable_;
};

}

#endif // FM_TABBAR_H
