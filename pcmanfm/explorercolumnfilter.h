// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The filter of a column of the Details view (docs/fidelity/column-filter.md): the arrow of a column title, the list of groups with check boxes and
// the groups themselves. The filter is a predicate of the folder proxy (ExplorerFolderProxy, explorercontent.h): the list of files is never copied,
// and while no group is checked a row costs one test of a flag.
#ifndef EXPLORERCOLUMNFILTER_H
#define EXPLORERCOLUMNFILTER_H

#include <QDateTime>
#include <QPointer>
#include <QRect>
#include <QSet>
#include <QString>
#include <QStyle>
#include <QVector>
#include <QWidget>

class QHeaderView;
class QPainter;
class QScrollBar;
class QTreeView;

namespace PCManFM {

class ExplorerFolderProxy;

struct ExplorerFilterGroup {
    QString key;        // identity of the group: independent of the language
    QString label;      // what the list shows
    qint64 order = 0;   // place in the list (ties: by label)
};

// The groups of a value. Pure functions: tst_columnfilter walks them.
namespace ExplorerFilterRules {
// The day boundaries of one list / filter, taken once: every row is classified against the same "today".
struct Calendar {
    static Calendar at(const QDateTime& now, Qt::DayOfWeek firstDayOfWeek);
    qint64 afterNextWeek = 0, nextWeek = 0, afterTomorrow = 0, tomorrow = 0, today = 0, yesterday = 0, week = 0, lastWeek = 0, month = 0, lastMonth = 0, year = 0;
};
// `label` false: only the key and the place are wanted (the test of one row of a big folder: nothing is translated or built)
ExplorerFilterGroup nameGroup(const QString& displayName, bool label = true);
ExplorerFilterGroup sizeGroup(quint64 bytes, bool label = true);
ExplorerFilterGroup dateGroup(qint64 secs, const Calendar& calendar, bool label = true);
ExplorerFilterGroup textGroup(const QString& text, bool label = true);
ExplorerFilterGroup unspecifiedGroup(bool label = true);   // what has no value in the column (a folder has no size)
}

// The list under the arrow of a title: a check box, a picture and the name of each group. White in both themes, as measured.
class ExplorerColumnFilterPopup : public QWidget {
    Q_OBJECT
public:
    struct Row {
        QString key, label;
        bool checked = false;
    };
    explicit ExplorerColumnFilterPopup(QWidget* parent = nullptr);
    void setRows(const QVector<Row>& rows);
    int rowCount() const { return int(rows_.size()); }
    const Row& row(int i) const { return rows_.at(i); }
    int currentRow() const { return current_; }
    // `corner` is the global point of the arrow's line under the header: the list starts there (to its left in a right-to-left layout). `anchor`
    // is the arrow itself (global): a press on it closes the list and is not passed on, so it does not open again.
    void popupAt(const QPoint& corner, int headerHeight, const QRect& anchor);
    // Measured: a click outside closes the list AND does its work where it landed. Done for these widgets only (the files and the titles), so a
    // click that was meant to close the list never presses a command.
    void passClicksTo(const QList<QWidget*>& widgets) { through_.clear(); for(QWidget* w : widgets) through_.append(w); }
    QRect listRect() const;           // the list itself: the widget is larger by the shadow right of it and under it (with a compositor)
    QRect rowRect(int row) const;     // widget coordinates; empty when scrolled out of the list
    QRect checkRect(int row) const;
    void toggle(int row);       // its check box: the list stays
    void chooseOnly(int row);   // its name: this group alone, and the list is closed
    QSet<QString> checkedKeys() const;
Q_SIGNALS:
    void changed(const QSet<QString>& keys);   // every checked row of the list
    void closed(bool cancelled);               // cancelled = Esc: what was checked since it opened is undone
protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void hideEvent(QHideEvent*) override;
private:
    int rowAt(const QPoint& pos) const;
    int visibleRows() const;
    void setCurrent(int row);
    void ensureVisible(int row);
    QVector<Row> rows_;
    QScrollBar* bar_ = nullptr;
    QList<QPointer<QWidget>> through_;
    QRect anchor_;
    int current_ = -1, pressed_ = -1, wheelRest_ = 0, shadow_ = 0;
    bool cancelled_ = false;
};

// The arrows of one header. It follows the header's model when that is the folder proxy; a header of anything else has no arrows. A change of
// filter clears the selection (as on Windows), so nothing hidden is ever selected.
class ExplorerColumnFilterHeader : public QObject {
    Q_OBJECT
public:
    static constexpr int kArrowWidth = 15;   // measured
    static void install(QTreeView* tree);    // idempotent
    static ExplorerColumnFilterHeader* of(const QHeaderView* header);
    ExplorerFolderProxy* proxy() const;
    bool hasArrow(int section) const;
    QRect cellRect(int section) const;       // the title, in the header viewport
    QRect arrowRect(int section) const;      // its arrow zone there
    int arrowAt(const QPoint& viewportPos) const;   // the section whose arrow is under the point, -1 = none
    int focusSection() const { return focus_; }     // the column with the frame: the list is open, or was closed with Esc
    void open(int section);
    // The titles become a Tab stop after the list (measured in a folder window): Left / Right walk the columns, Down opens the filter,
    // Space and Enter sort.
    void setKeyboardReach(QWidget* list);
    ExplorerColumnFilterPopup* popup() const { return popup_; }
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    explicit ExplorerColumnFilterHeader(QTreeView* tree);
    void setFocusSection(int section);
    void clearSelection();
    void watchProxy();
    bool keyOnTitles(QEvent* event);
    int lastColumn_ = -1;   // where the keyboard was on the titles
    QTreeView* tree_;
    QHeaderView* header_;
    QPointer<ExplorerColumnFilterPopup> popup_;
    QPointer<ExplorerFolderProxy> watched_;
    int pressedArrow_ = -1, focus_ = -1;
};

// The option of Preferences for the dark theme: a filtered title has the check mark there too. Off as on Windows. One for the whole process;
// a change repaints every window.
void explorerSetDarkFilterMark(bool on);

// Called by ExplorerContentStyle for one title, after the plate of the pointer: the frame of the focused column, the line and the arrow.
// `cell` ends on the pixel of the column's divider.
void explorerPaintFilterTitle(QPainter* painter, const QHeaderView* header, int section, const QRect& cell, QStyle::State state, bool dark);
// The width the title text has to leave free for the arrow (0 while there is none to see).
int explorerFilterTitleRoom(const QHeaderView* header, int section, QStyle::State state);
// The line and the glyph of an arrow alone, for a title row that is not a QHeaderView (This PC). The glyph of a filtered column is a check mark.
void explorerPaintFilterArrow(QPainter* painter, const QRect& cell, bool rightToLeft, bool hover, bool pressed, bool focus, bool filtered, bool dark);
// The frame alone (the piece of the first title that lies left of the header widget).
void explorerPaintFilterFocus(QPainter* painter, const QRect& cell, bool dark);

} // namespace PCManFM
#endif
