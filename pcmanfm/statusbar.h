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
    // Opções de Pasta > "Mostrar o número de itens e o espaço livre na barra de status": while on, the two left texts give way to ONE line
    // ("9 itens, 52,5 GB livres" / "2 itens selecionados (1,2 MB), 52,5 GB livres") centred on the middle of the WHOLE bar, i.e. of the window
    // (not of the space left between the other items). Off (the default) leaves the bar exactly as it was.
    void setCenteredInfo(bool on);
    bool centeredInfo() const { return centered_; }
    // Free space of the folder's drive in bytes; < 0 = unknown / no capacity (virtual folder, network without size): the part is omitted.
    void setFreeSpace(qint64 bytes);
    // The centred line (objectName "explorerStatusCenter"), its text as painted and the full text (tooltip when it had to be elided).
    QLabel* centerLabel() const { return centerLabel_; }
    QString centerFullText() const { return centerFull_; }

public Q_SLOTS:
    void showMessage(const QString &message, int timeout = 0);

protected Q_SLOTS:
    void reallyShowMessage();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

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
    void updateCenter();                // text, elision and geometry of the centred line; also which left texts are visible
    QLabel* centerLabel_ = nullptr;     // a free child of the bar (laid out by hand: QStatusBar's layout cannot centre on the whole bar)
    bool centered_ = false;
    qint64 freeBytes_ = -1;
    QString total_, selection_, fsTip_, centerFull_;
    QTimer* messageTimer_;
    QString lastMessage_;
    int lastTimeOut_;
};

}

#endif // FM_STATUSBAR_H
