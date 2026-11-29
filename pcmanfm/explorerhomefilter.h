// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Filtro" of the Início page (wave 22; measured on the Windows 11 VM, .state/p8/w22-ref/filtro/RESUMO.md): a command-bar button that is only there
// on Início, its popup (7 mutually exclusive types, a bullet marks the active one) and the type matching used by the page.
//   button   plate 85x36 (59 + text), funnel outline / filled accent funnel while a filter is active, text "Filtro" or the filter's name, chevron
//   popup    224x230, 7 rows of 32 px, hover plate inset 4, bullet 6x6 at +19, text at +43
#ifndef EXPLORERHOMEFILTER_H
#define EXPLORERHOMEFILTER_H

#include <QAbstractButton>
#include <QStringList>
#include <QWidget>

namespace PCManFM {

enum class HomeTypeFilter { All = 0, Word, Excel, PowerPoint, Images, Videos, Pdf };

namespace ExplorerHomeFilter {
inline constexpr int kCount = 7;
// popup (logical px; the page and the tests share them)
inline constexpr int kPopupW = 224, kPopupH = 230, kItemH = 32, kPopupPad = 3;   // 1 px border + 2 px padding above/below the rows
inline constexpr int kHoverInset = 4, kHoverRadius = 4, kBulletX = 19, kBulletSize = 6, kTextX = 43, kPopupRadius = 8;
// button
inline constexpr int kButtonH = 36, kPlateInset = 2, kIconX = 10, kIconSize = 16, kTextGap = 9, kChevronGap = 7, kChevronW = 6, kChevronH = 4, kRightPad = 11;

QString itemText(HomeTypeFilter type);             // "Todos os Tipos de Arquivo", "Word", ... (popup rows, translated)
QString buttonText(HomeTypeFilter type);           // "Filtro" while nothing is filtered, otherwise the name of the type
QStringList extensions(HomeTypeFilter type);       // lower case, no dot; empty for All
bool matches(HomeTypeFilter type, const QString& fileName);   // All matches everything; otherwise by extension, case-insensitively
}

class ExplorerHomeFilterButton : public QAbstractButton {
    Q_OBJECT
public:
    explicit ExplorerHomeFilterButton(QWidget* parent = nullptr);
    HomeTypeFilter type() const { return type_; }
    void setType(HomeTypeFilter type);
    void setMenuOpen(bool open);            // the plate keeps its hover fill while the popup is up
    QRect plateRect() const;                // in widget coordinates
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
    void changeEvent(QEvent*) override;
    void focusInEvent(QFocusEvent*) override;
    void focusOutEvent(QFocusEvent*) override;
private:
    int textWidth() const;
    bool keyFocus_ = false;
    HomeTypeFilter type_ = HomeTypeFilter::All;
    bool hover_ = false, menuOpen_ = false;
};

class ExplorerHomeFilterPopup : public QWidget {
    Q_OBJECT
public:
    explicit ExplorerHomeFilterPopup(QWidget* parent = nullptr);
    HomeTypeFilter type() const { return type_; }
    void setType(HomeTypeFilter type);
    int hoverIndex() const { return hover_; }
    QRect itemRect(int index) const;        // the row (widget coordinates), border and padding excluded
    // Centred under `button`, ten pixels below its plate (the Windows frames); kept on the screen.
    void popupBelow(QWidget* button);
    void setHoverIndex(int index);
Q_SIGNALS:
    void typeChosen(int type);              // HomeTypeFilter
    void closed();
protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void hideEvent(QHideEvent*) override;
private:
    int indexAt(const QPoint& pos) const;
    HomeTypeFilter type_ = HomeTypeFilter::All;
    int hover_ = -1;
    bool pressed_ = false;
    bool translucent_ = false;
};

}   // namespace PCManFM

#endif
