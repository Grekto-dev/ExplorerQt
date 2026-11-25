/*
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

#ifndef FM_STATUSBAR_H
#define FM_STATUSBAR_H

#include <QStatusBar>
#include <QLabel>
#include <QTimer>

class QAction;
class QToolButton;

namespace PCManFM {

class Label : public QLabel {
Q_OBJECT

public:
    explicit Label(QWidget *parent = nullptr, Qt::WindowFlags f = Qt::WindowFlags());

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString elidedText_;
    QString lastText_;
    int lastWidth_;
};

class StatusBar : public QStatusBar {
Q_OBJECT

public:
    explicit StatusBar(QWidget *parent = nullptr);
    ~StatusBar();

    // Windows 11 layout: "14 itens" | "1 item selecionado  90,0 KB" on the left, two mode buttons on the right.
    // `selection` empty hides the second part. showMessage() keeps working for transient texts.
    void setStatus(const QString& total, const QString& selection);
    // Free space is not shown in the bar (Windows does not); it is the tooltip of the item count.
    void setFsInfo(const QString& text);
    // Detailed list / large icons buttons mirror these checkable actions (the group keeps them exclusive).
    void setModeActions(QAction* details, QAction* largeIcons);

public Q_SLOTS:
    void showMessage(const QString &message, int timeout = 0);

protected Q_SLOTS:
    void reallyShowMessage();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    Label* statusLabel_; // for a stable (elided) text
    QLabel* totalLabel_;
    QWidget* separator_;
    QWidget* trailingSeparator_;
    QLabel* selectionLabel_;
    QToolButton* detailsButton_ = nullptr;
    QToolButton* largeButton_ = nullptr;
    QWidget* modeBox_ = nullptr;        // the two mode buttons: a free child of the bar (QStatusBar's layout would push them down 3 px)
    QWidget* modeReserve_ = nullptr;    // keeps their width in the bar's layout; modeBox_ is laid over it
    QTimer* messageTimer_;
    QString lastMessage_;
    int lastTimeOut_;
};

}

#endif // FM_STATUSBAR_H
