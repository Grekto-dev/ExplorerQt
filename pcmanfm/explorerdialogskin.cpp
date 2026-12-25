// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerdialogskin.h"
#include "explorerdialogchrome.h"
#include "explorerfiledialog.h"
#include "explorerwindowshape.h"

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QGuiApplication>
#include <QEvent>
#include <QFile>
#include <QColorDialog>
#include <QFileDialog>
#include <QFontDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLayout>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeView>
#include <QWindow>
#include <algorithm>

#include <private/qguiapplication_p.h>
#include <qpa/qplatformtheme.h>

namespace {
bool g_enabled = ExplorerDialogSkin::kEnabledByDefault;
ExplorerDialogSkin* g_filter = nullptr;

constexpr int kGrabOutside = 6;    // px outside the frame (the transparent shadow margin) that still grab the border
constexpr int kGrabInside = 5;     // px inside the frame
constexpr int kStripPad = 8;       // px above a bottom button box that belong to the button strip (Win32: 10, boxes carry their own margin)

// ---- colours: the measured palettes of ExplorerDialogTheme where there is one, declared extras otherwise (INFERRED, docs/fidelity/dialog-skin.md)
struct Colors {
    QColor body, footer, text, textDim, disabled, disabledBorder, field, fieldBorder, accent, accentOn, sep, selBg, selFg, link;
    QColor btnFill, btnBorder, btnBottom, btnHover, btnHoverBorder, btnPressed, btnPressedBorder, btnDefault, btnDefaultBottom;
    QColor tab, tabHover, scroll, scrollHover, menuBg, menuBorder, menuHover, tipBg, barTrack, barChunk;
    QColor ctrl, ctrlHover, ctrlBorder, ctrlBottom, tabSel;   // Fluent single-line controls (fields, combo, spin) and the pivot tabs (w19)
};

Colors colorsFor(bool dark) {
    const ExplorerDialogTheme t = ExplorerDialogTheme::of(dark);
    Colors c;
    c.body = t.body; c.footer = t.footer; c.text = t.text; c.link = t.link; c.sep = dark ? QColor(0x4d, 0x4d, 0x4d) : QColor(0xd0, 0xd0, 0xd0);
    c.btnFill = t.msgButtonFill; c.btnBorder = t.msgButtonBorder; c.btnBottom = t.msgButtonBorderBottom;
    c.btnHover = t.msgButtonHover; c.btnHoverBorder = t.msgButtonHoverBorder; c.btnPressed = t.msgButtonPressed; c.btnPressedBorder = t.msgButtonPressedBorder;
    c.btnDefault = t.msgDefaultBorder; c.btnDefaultBottom = t.accentDark; c.accent = t.accent;
    if(dark) {
        c.textDim = QColor(0xa0, 0xa0, 0xa0); c.disabled = QColor(0x8a, 0x8a, 0x8a); c.disabledBorder = QColor(0x5a, 0x5a, 0x5a);
        c.field = QColor(0x1f, 0x1f, 0x1f); c.fieldBorder = QColor(0x9b, 0x9b, 0x9b); c.accentOn = QColor(0, 0, 0);
        c.selBg = QColor(0x1b, 0x5e, 0x96); c.selFg = QColor(255, 255, 255);
        c.tab = QColor(0x25, 0x25, 0x25); c.tabHover = QColor(0x33, 0x33, 0x33);
        c.scroll = QColor(0x7a, 0x7a, 0x7a); c.scrollHover = QColor(0xa0, 0xa0, 0xa0);
        c.menuBg = QColor(0x2b, 0x2b, 0x2b); c.menuBorder = t.border; c.menuHover = QColor(0x3d, 0x3d, 0x3d); c.tipBg = QColor(0x2b, 0x2b, 0x2b);
        c.barTrack = QColor(0x38, 0x38, 0x38); c.barChunk = t.accent;   // (w19: the old #0A6AAB on #383838 measured 2.05:1; a non-text part needs 3:1)
        c.ctrl = QColor(0x32, 0x32, 0x32); c.ctrlHover = QColor(0x3a, 0x3a, 0x3a); c.ctrlBorder = QColor(0x4a, 0x4a, 0x4a); c.ctrlBottom = QColor(0x8a, 0x8a, 0x8a);
        c.tabSel = QColor(0x38, 0x38, 0x38);
    } else {
        c.textDim = QColor(0x6b, 0x6b, 0x6b); c.disabled = QColor(0x8a, 0x8a, 0x8a); c.disabledBorder = QColor(0xc8, 0xc8, 0xc8);
        c.field = QColor(255, 255, 255); c.fieldBorder = QColor(0x7a, 0x7a, 0x7a); c.accentOn = QColor(255, 255, 255);
        c.selBg = QColor(0xcc, 0xe8, 0xff); c.selFg = QColor(0, 0, 0);
        c.tab = QColor(0xf0, 0xf0, 0xf0); c.tabHover = QColor(0xe5, 0xf1, 0xfb);
        c.scroll = QColor(0xa6, 0xa6, 0xa6); c.scrollHover = QColor(0x7a, 0x7a, 0x7a);
        c.menuBg = QColor(0xf9, 0xf9, 0xf9); c.menuBorder = QColor(0xad, 0xad, 0xad); c.menuHover = QColor(0xe5, 0xe5, 0xe5); c.tipBg = QColor(0xf9, 0xf9, 0xf9);
        c.barTrack = QColor(0xe6, 0xe6, 0xe6); c.barChunk = QColor(0x8c, 0xcd, 0xf5);
        c.ctrl = QColor(0xfd, 0xfd, 0xfd); c.ctrlHover = QColor(0xf5, 0xf5, 0xf5); c.ctrlBorder = QColor(0xc8, 0xc8, 0xc8); c.ctrlBottom = QColor(0x86, 0x86, 0x86);
        c.tabSel = QColor(0xf6, 0xf6, 0xf6);
    }
    return c;
}

// A QSS `image:` needs a file: the few glyphs are written once per colour into the cache directory (like the context menu's arrows).
QString glyphFile(const QString& kind, const QColor& ink, const QString& svg) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if(dir.isEmpty() || !QDir().mkpath(dir)) return {};
    const QString file = QStringLiteral("%1/dialogskin-%2-v1-%3.svg").arg(dir, kind, ink.name().mid(1));
    if(!QFile::exists(file)) {
        QFile f(file);
        if(!f.open(QIODevice::WriteOnly)) return {};
        f.write(svg.arg(ink.name()).toUtf8());
    }
    return file;
}
QString checkGlyph(const QColor& ink) {
    return glyphFile(QStringLiteral("check"), ink, QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'><path d='M3.6 8.4l3 3 5.8-6.4' fill='none' stroke='%1' stroke-width='1.7' stroke-linecap='round' stroke-linejoin='round'/></svg>"));
}
QString dashGlyph(const QColor& ink) {
    return glyphFile(QStringLiteral("dash"), ink, QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'><path d='M4 8h8' fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round'/></svg>"));
}
QString dotGlyph(const QColor& ink) {
    return glyphFile(QStringLiteral("dot"), ink, QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'><circle cx='8' cy='8' r='4' fill='%1'/></svg>"));
}
QString chevron(const QString& kind, const QColor& ink, const QString& path) {
    return glyphFile(kind, ink, QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'><path d='%1' fill='none' stroke='%2' stroke-width='1.6' stroke-linecap='round' stroke-linejoin='round'/></svg>").arg(path, QStringLiteral("%1")));
}

QString sheetOf(bool dark) {
    const Colors c = colorsFor(dark);
    QString s = QStringLiteral(R"CSS(
QWidget { color:@text@; }
QWidget:disabled { color:@disabled@; }
QLabel { color:@text@; background:transparent; }
QDialogButtonBox { background:transparent; }
QCheckBox, QRadioButton { color:@text@; background:transparent; spacing:8px; }
QCheckBox:disabled, QRadioButton:disabled { color:@disabled@; }
QCheckBox::indicator { width:16px; height:16px; border:1px solid @fieldBorder@; border-radius:3px; background:@field@; }
QRadioButton::indicator { width:16px; height:16px; border:1px solid @fieldBorder@; border-radius:9px; background:@field@; }
QCheckBox::indicator:hover, QRadioButton::indicator:hover, QCheckBox::indicator:focus, QRadioButton::indicator:focus { border-color:@accent@; }   /* hover AND the keyboard focus ring */
QCheckBox::indicator:checked { background:@accent@; border-color:@accent@; @checkImage@ }
QCheckBox::indicator:indeterminate { background:@accent@; border-color:@accent@; @dashImage@ }
QCheckBox::indicator:checked:focus, QCheckBox::indicator:indeterminate:focus { border-color:@text@; }   /* a CHECKED box is accent-filled: the accent focus ring above would not show; the text colour does (integration w19: the privacy boxes are checked by default) */
QRadioButton::indicator:checked { @dotImage@ }
QCheckBox::indicator:disabled, QRadioButton::indicator:disabled { border-color:@disabledBorder@; background:transparent; }
QPushButton { color:@text@; background:@btnFill@; border:1px solid @btnBorder@; border-bottom-color:@btnBottom@; border-radius:4px; padding:2px 12px; }
QDialogButtonBox QPushButton { min-width:49px; }   /* QSS min-width is the CONTENT box: 49 + 2 x 12 padding + 2 border = the measured 75 */
QPushButton:hover { background:@btnHover@; border-color:@btnHoverBorder@; }
QPushButton:pressed { background:@btnPressed@; border-color:@btnPressedBorder@; }
QPushButton:default { border-color:@btnDefault@; border-bottom-color:@btnDefaultBottom@; }
QPushButton:focus { border-color:@btnDefault@; }
QPushButton:checked { background:@btnPressed@; border-color:@btnPressedBorder@; }
QPushButton:disabled { color:@disabled@; background:transparent; border-color:@disabledBorder@; }
QPushButton:flat { border:0; background:transparent; }
QToolButton { color:@text@; background:transparent; border:1px solid transparent; border-radius:4px; padding:2px; }
QToolButton:hover { background:@btnHover@; }
QToolButton:pressed, QToolButton:checked { background:@btnPressed@; }
QToolButton:disabled { color:@disabled@; }
QLineEdit, QSpinBox, QDoubleSpinBox, QDateTimeEdit, QComboBox { color:@text@; background:@ctrl@; border:1px solid @ctrlBorder@; border-bottom-color:@ctrlBottom@; border-radius:4px; selection-background-color:@selBg@; selection-color:@selFg@; }
QPlainTextEdit, QTextEdit, QTextBrowser { color:@text@; background:@field@; border:1px solid @ctrlBorder@; border-radius:4px; selection-background-color:@selBg@; selection-color:@selFg@; }
QLineEdit, QSpinBox, QDoubleSpinBox, QDateTimeEdit, QComboBox { padding:2px 6px; }   /* padding, not min-height: a QSS min-height becomes the real minimum size of the widget and squeezes the text at 150 % */
QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QDateTimeEdit:hover, QComboBox:hover { background:@ctrlHover@; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QDateTimeEdit:focus { background:@ctrl@; border-bottom:2px solid @accent@; padding-bottom:1px; }   /* Fluent: the focused field gets the accent underline (the extra border pixel comes out of the padding: nothing moves) */
QComboBox:focus, QComboBox:on { border-color:@accent@; }
QComboBox { combobox-popup:0; }   /* the drop-down is an item view (styled by the ::item rules below), not the platform's menu-like popup */
QPlainTextEdit:focus, QTextEdit:focus, QTextBrowser:focus { border-color:@accent@; }
QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled, QPlainTextEdit:disabled, QTextEdit:disabled { color:@disabled@; background:transparent; border-color:@disabledBorder@; }
QComboBox::drop-down { subcontrol-origin:padding; subcontrol-position:center right; width:22px; border:0; background:transparent; }
QComboBox::down-arrow { @downImage@ width:10px; height:10px; }
QComboBox QAbstractItemView { color:@text@; background:@menuBg@; border:1px solid @menuBorder@; border-radius:6px; padding:3px; selection-background-color:@menuHover@; selection-color:@text@; outline:0; }
QComboBox QAbstractItemView::item { min-height:22px; padding:2px 8px; border-radius:4px; margin:1px 2px; }
QComboBox QAbstractItemView::item:selected, QComboBox QAbstractItemView::item:hover { background:@menuHover@; color:@text@; }
QSpinBox, QDoubleSpinBox { padding-right:20px; }
QSpinBox::up-button, QDoubleSpinBox::up-button { subcontrol-origin:border; subcontrol-position:top right; width:18px; border:0; background:transparent; margin:1px 1px 0 0; }
QSpinBox::down-button, QDoubleSpinBox::down-button { subcontrol-origin:border; subcontrol-position:bottom right; width:18px; border:0; background:transparent; margin:0 1px 1px 0; }
QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { @upImage@ width:8px; height:8px; }
QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { @downImage@ width:8px; height:8px; }
QAbstractItemView { color:@text@; background:@field@; border:1px solid @sep@; selection-background-color:@selBg@; selection-color:@selFg@; outline:0; }
QAbstractItemView:disabled { color:@disabled@; }
QTreeView::branch:closed:has-children { @rightImage@ }
QTreeView::branch:open:has-children { @downImage@ }
QHeaderView { background:@body@; }
QHeaderView::section { color:@text@; background:@body@; border:0; border-bottom:1px solid @sep@; border-right:1px solid @sep@; padding:3px 6px; }
QTableCornerButton::section { background:@body@; border:0; }
QGroupBox { color:@text@; background:transparent; border:1px solid @sep@; border-radius:6px; margin-top:9px; padding-top:6px; }
QGroupBox::indicator { width:16px; height:16px; border:1px solid @fieldBorder@; border-radius:3px; background:@field@; }
QGroupBox::indicator:checked { background:@accent@; border-color:@accent@; @checkImage@ }
QGroupBox::indicator:disabled { border-color:@disabledBorder@; background:transparent; }
/* the check boxes of the rows of Preferences > Libraries: the style's own empty box cannot be seen on the dark field */
QTreeView#librariesList::indicator { width:16px; height:16px; border:1px solid @fieldBorder@; border-radius:3px; background:@field@; }
QTreeView#librariesList::indicator:checked { background:@accent@; border-color:@accent@; @checkImage@ }
QGroupBox::title { subcontrol-origin:margin; subcontrol-position:top left; left:8px; padding:0 3px; color:@text@; }
QTabWidget::pane { border:1px solid @sep@; border-top-left-radius:0; border-radius:6px; top:-1px; background:@tabSel@; }
QTabBar { background:transparent; }
QTabBar::tab { color:@textDim@; background:transparent; border:1px solid transparent; border-bottom:0; border-top-left-radius:6px; border-top-right-radius:6px; padding:5px 14px; margin:2px 1px 0 0; }
QTabBar::tab:hover:!selected { background:@tabHover@; color:@text@; }
QTabBar::tab:selected { color:@text@; background:@tabSel@; border-color:@sep@; border-top:2px solid @accent@; margin-top:0; padding-top:6px; }
QTabBar::tab:selected:focus { border-color:@accent@; border-top:2px solid @accent@; background:@tabHover@; }   /* keyboard focus on the tab strip: the selected tab outlines in the accent */
QScrollBar:vertical { background:transparent; width:12px; margin:0; }
QScrollBar:horizontal { background:transparent; height:12px; margin:0; }
QScrollBar::handle:vertical { background:@scroll@; min-height:24px; border-radius:3px; margin:2px; }
QScrollBar::handle:horizontal { background:@scroll@; min-width:24px; border-radius:3px; margin:2px; }
QScrollBar::handle:vertical:hover, QScrollBar::handle:horizontal:hover { background:@scrollHover@; }
QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; border:0; background:transparent; }
QScrollBar::add-page, QScrollBar::sub-page { background:transparent; }
QProgressBar { color:@text@; background:@barTrack@; border:0; border-radius:3px; text-align:center; }
QProgressBar::chunk { background:@barChunk@; border-radius:3px; }
QSplitter::handle { background:transparent; }
QMenu { color:@text@; background:@menuBg@; border:1px solid @menuBorder@; padding:3px; }
QMenu::item { color:@text@; padding:4px 24px 4px 12px; border-radius:3px; }
QMenu::item:selected { background:@menuHover@; color:@text@; }
QMenu::item:disabled { color:@disabled@; }
QMenu::separator { height:1px; background:@sep@; margin:3px 6px; }
QToolTip { color:@text@; background:@tipBg@; border:1px solid @menuBorder@; padding:2px 4px; }
)CSS");
    auto sub = [&](const QString& key, const QString& value) { s.replace(QLatin1Char('@') + key + QLatin1Char('@'), value); };
    auto img = [](const QString& file) { return file.isEmpty() ? QString() : QStringLiteral("image:url(%1);").arg(file); };
    sub(QStringLiteral("checkImage"), img(checkGlyph(c.accentOn)));
    sub(QStringLiteral("dashImage"), img(dashGlyph(c.accentOn)));
    sub(QStringLiteral("dotImage"), img(dotGlyph(c.accent)));
    const QString down = chevron(QStringLiteral("down"), c.text, QStringLiteral("M3.5 6l4.5 4.5L12.5 6"));
    const QString up = chevron(QStringLiteral("up"), c.text, QStringLiteral("M3.5 10l4.5-4.5L12.5 10"));
    const QString right = chevron(QStringLiteral("right"), c.text, QStringLiteral("M6 3.5l4.5 4.5L6 12.5"));
    // the chevron path above carries a '%1' placeholder for the colour (see chevron()): filled by glyphFile()
    sub(QStringLiteral("downImage"), img(down));
    sub(QStringLiteral("upImage"), img(up));
    sub(QStringLiteral("rightImage"), img(right));
    const QPair<const char*, QColor> table[] = {
        {"text", c.text}, {"disabled", c.disabled}, {"disabledBorder", c.disabledBorder}, {"field", c.field}, {"fieldBorder", c.fieldBorder},
        {"accent", c.accent}, {"sep", c.sep}, {"selBg", c.selBg}, {"selFg", c.selFg}, {"btnFill", c.btnFill}, {"btnBorder", c.btnBorder},
        {"btnBottom", c.btnBottom}, {"btnHover", c.btnHover}, {"btnHoverBorder", c.btnHoverBorder}, {"btnPressed", c.btnPressed},
        {"btnPressedBorder", c.btnPressedBorder}, {"btnDefault", c.btnDefault}, {"btnDefaultBottom", c.btnDefaultBottom}, {"body", c.body},
        {"tab", c.tab}, {"tabHover", c.tabHover}, {"ctrl", c.ctrl}, {"ctrlHover", c.ctrlHover}, {"ctrlBorder", c.ctrlBorder}, {"ctrlBottom", c.ctrlBottom}, {"tabSel", c.tabSel}, {"textDim", c.textDim}, {"scrollHover", c.scrollHover}, {"scroll", c.scroll}, {"menuBg", c.menuBg},
        {"menuBorder", c.menuBorder}, {"menuHover", c.menuHover}, {"tipBg", c.tipBg}, {"barTrack", c.barTrack}, {"barChunk", c.barChunk}};
    for(const auto& kv : table) sub(QString::fromLatin1(kv.first), kv.second.name());
    return s;
}

class Skin;
// The frame is painted by a child widget lowered under the dialog's content: the dialog's own paintEvent (and any subclass's) is untouched.
class Underlay final : public QWidget {
public:
    Underlay(QDialog* dialog, Skin* skin);
protected:
    void paintEvent(QPaintEvent*) override;
private:
    Skin* skin_;
};

class Skin final : public QObject {
public:
    explicit Skin(QDialog* dialog) : QObject(dialog), dialog_(dialog), dialogObject_(dialog) { setObjectName(QStringLiteral("explorerDialogSkin")); }

    QPointer<QDialog> dialog_;
    QPointer<QObject> dialogObject_;   // the same object, read WITHOUT the QDialog downcast (eventFilter runs while the dialog is being destroyed)
    ExplorerDialogChrome* chrome_ = nullptr;
    Underlay* underlay_ = nullptr;
    QString reason_;
    QString baseSheet_;
    bool dark_ = false;
    bool light_ = false;      // the dialog stays light in a dark application
    bool resizable_ = false;
    bool progress_ = false;
    bool relayoutPending_ = false, inRelayout_ = false;
    int footer_ = -1;
    Qt::Edges edges_;
    bool cursorSet_ = false;

    static Skin* of(const QDialog* d) {   // (no Q_OBJECT: findChild<Skin*> cannot be used)
        if(!d) return nullptr;
        for(QObject* o : d->children()) if(o->objectName() == QLatin1String("explorerDialogSkin")) return static_cast<Skin*>(o);
        return nullptr;
    }

    void dress();
    void applyLook();
    void syncFooter();
    void scheduleRelayout();
    void relayoutProgress();
    void scheduleFileColumns();
    void fitFileColumns();
    bool columnsPending_ = false;
    bool sizedOnce_ = false;
    QSize extra() const { return QSize(2 * chrome_->margin() + 2, 2 * chrome_->margin() + ExplorerDialogChrome::kTitleHeight + 1); }
    Qt::Edges edgesAt(const QPoint& pos) const;
    void updateCursor(Qt::Edges edges);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
};

Underlay::Underlay(QDialog* dialog, Skin* skin) : QWidget(dialog), skin_(skin) {
    setObjectName(QStringLiteral("explorerDialogUnderlay"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    setGeometry(dialog->rect());
    lower();
}

void Underlay::paintEvent(QPaintEvent*) {
    if(!skin_->chrome_) return;
    skin_->syncFooter();
    QPainter p(this);
    skin_->chrome_->paint(p);
}

// Qt shows QFileDialog / QColorDialog / QFontDialog through the platform (the Portal, GTK ...) when the theme provides one and the application did
// not opt out; the dialog is then never painted as widgets (QFileDialog::setVisible keeps WA_DontShowOnScreen), but it is already POLISHED by its
// constructor, so the decision cannot wait for the show: mirror Qt's own `canBeNativeDialog()` and leave those to the platform. A subclass is never
// native; with no native theme (offscreen, plain xcb) the widget dialog is what the user sees and it is dressed.
bool platformMayShowNatively(const QDialog* d) {
    QPlatformTheme* theme = QGuiApplicationPrivate::platformTheme();
    if(!theme || QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs)) return false;
    const QByteArray cls = d->metaObject()->className();
    if(auto* f = qobject_cast<const QFileDialog*>(d))
        return cls == "QFileDialog" && !(f->options() & QFileDialog::DontUseNativeDialog) && theme->usePlatformNativeDialog(QPlatformTheme::FileDialog);
    if(auto* c = qobject_cast<const QColorDialog*>(d))
        return cls == "QColorDialog" && !(c->options() & QColorDialog::DontUseNativeDialog) && theme->usePlatformNativeDialog(QPlatformTheme::ColorDialog);
    if(auto* fo = qobject_cast<const QFontDialog*>(d))
        return cls == "QFontDialog" && !(fo->options() & QFontDialog::DontUseNativeDialog) && theme->usePlatformNativeDialog(QPlatformTheme::FontDialog);
    return false;
}

// Two kinds of "common file dialog" are dressed. The app's own ExplorerFileDialog (property `explorerFileDialog`, a plain QDialog: it sizes itself to the
// measured 706 x 473, lays out its own children and paints its own band) and the toolkit's QFileDialog (EXPLORER_FILE_DIALOG=qt: the way back), whose
// children are Qt's and need the sheet rules, the measured size at the first show and the column fix. Nothing about the first depends on the second.
bool isAppFileDialog(const QDialog* d) { return d->property("explorerFileDialog").toBool(); }
bool isToolkitFileDialog(const QDialog* d) { return qobject_cast<const QFileDialog*>(d) != nullptr; }

// The common dialog's list, header, navigation tree and scroll bars are painted by the app's own content style at the MEASURED sizes (25 px header, 28 px
// rows, no frame line, 17 px bars). The generic sheet's rules for item views / headers / scroll bars (1 px frame, 3+3 px section padding, 12 px bars) would
// reach them through the dialog and change those numbers: they are taken out of the sheet of THIS dialog (the combo pop-ups' own rules stay).
QString withoutViewRules(const QString& sheet) {
    static const QStringList prefixes{QStringLiteral("QAbstractItemView"), QStringLiteral("QHeaderView"), QStringLiteral("QTreeView"), QStringLiteral("QScrollBar")};
    QStringList kept;
    for(const QString& line : sheet.split(QLatin1Char('\n'))) {
        bool drop = false;
        for(const QString& p : prefixes) drop = drop || line.startsWith(p);
        if(!drop) kept << line;
    }
    return kept.join(QLatin1Char('\n'));
}

bool eligibleWindow(const QDialog* d) {
    return d->isWindow() && d->windowType() == Qt::Dialog;
}

QString unsupportedReason(QDialog* d) {
    if(qobject_cast<QMessageBox*>(d)) return QStringLiteral("a QMessageBox (ExplorerMessageBoxFilter dresses it)");
    if(d->property("explorerNativeDialog").toBool()) return QStringLiteral("declared native (explorerNativeDialog)");
    if(!eligibleWindow(d)) return QStringLiteral("not a plain dialog window");
    if(d->windowFlags() & Qt::FramelessWindowHint) return QStringLiteral("already frameless (draws its own chrome)");
    if(d->testAttribute(Qt::WA_DontShowOnScreen)) return QStringLiteral("shown natively by the platform (Portal / GTK)");
    if(platformMayShowNatively(d)) return QStringLiteral("the platform shows it natively (Portal / GTK)");
    if(!d->layout() && !qobject_cast<QProgressDialog*>(d)) return QStringLiteral("no layout to move inside the frame");
    return {};
}

void Skin::applyLook() {
    QDialog* d = dialog_;
    if(!d || !chrome_) return;
    const QString mode = d->property("explorerDialogLook").toString();
    light_ = mode == QLatin1String("light");   // opt-in only (property explorerDialogLook): no dialog of the app is light in a dark application any more (w19)
    dark_ = mode == QLatin1String("dark") ? true : (light_ ? false : ExplorerDialogTheme::paletteIsDark());
    ExplorerDialogTheme theme = ExplorerDialogTheme::of(dark_);
    QString extra;
    if(isToolkitFileDialog(d)) {
        // Open / Save as (M-E): 86 x 24 buttons; dark: list #191919, column header #333333, fields + button strip #383838 (light: as the others).
        extra = QStringLiteral("QFileDialog QDialogButtonBox QPushButton { min-width:60px; max-width:60px; padding-top:3px; padding-bottom:3px; }");
        if(dark_) {
            extra += QStringLiteral("QFileDialog QAbstractItemView { background:#191919; } QFileDialog QHeaderView { background:#333333; } QFileDialog QHeaderView::section { background:#333333; }");
            theme.footer = QColor(0x38, 0x38, 0x38);
        }
    }
    else if(isAppFileDialog(d) && dark_) {
        theme.footer = QColor(0x38, 0x38, 0x38);   // the same measured dark band; the dialog paints its own children (list, fields, buttons): no sheet rule of the toolkit's
    }
    else if(d->property("explorerPropertySheet").toBool()) {   // a classic property sheet (Folder Options): one flat body, no strip under the buttons
        if(!dark_) theme.body = QColor(0xf0, 0xf0, 0xf0);
        theme.footer = theme.body;
        theme.footerSeparator = QColor(Qt::transparent);
    }
    chrome_->setTheme(theme);
    d->setPalette(ExplorerDialogSkin::paletteFor(dark_));
    QString generic = ExplorerDialogSkin::styleSheetFor(dark_);
    if(isAppFileDialog(d)) generic = withoutViewRules(generic);
    d->setStyleSheet(baseSheet_ + generic + extra);
    if(underlay_) underlay_->update();
}

void Skin::dress() {
    QDialog* d = dialog_;
    progress_ = qobject_cast<QProgressDialog*>(d) != nullptr;
    const QSize old = d->size();
    const bool wasResized = d->testAttribute(Qt::WA_Resized);
    const QSize lo = d->minimumSize(), hi = d->maximumSize();
    resizable_ = !(lo == hi && lo.isValid() && lo.width() > 0);
    const bool onTop = d->windowFlags() & Qt::WindowStaysOnTopHint;
    baseSheet_ = d->styleSheet();
    if(d->isSizeGripEnabled()) d->setSizeGripEnabled(false);   // a grip would sit in the transparent shadow margin: the frame edges resize instead

    // The visible frame starts as the dialog plus the frame (title strip + border); ExplorerDialogChrome sets the frameless flags.
    chrome_ = new ExplorerDialogChrome(d, old.width() + 2, old.height() + ExplorerDialogChrome::kTitleHeight + 1, ExplorerDialogChrome::Mode::Dialog,
                                       "EXPLORER_DIALOG", resizable_);
    chrome_->setCaption(ExplorerDialogChrome::Caption::CloseOnly);
    chrome_->setCrisp(true);
    if(onTop) d->setWindowFlag(Qt::WindowStaysOnTopHint, true);
    // Qt may have created the native window already: one made without the alpha attribute keeps its opaque visual (see ExplorerMessageBoxFilter).
    if(chrome_->translucent() && !d->isVisible())
        if(QWindow* w = d->windowHandle()) w->destroy();

    const int m = chrome_->margin();
    const QMargins orig = d->contentsMargins();
    d->setContentsMargins(orig.left() + m + 1, orig.top() + m + ExplorerDialogChrome::kTitleHeight, orig.right() + m + 1, orig.bottom() + m + 1);
    if(resizable_) {
        if(wasResized || progress_) d->resize(progress_ ? d->sizeHint() + extra() : old + extra());
        chrome_->setVisibleSize(d->width() - 2 * m, d->height() - 2 * m);
        d->setMouseTracking(true);
    }
    if(auto* fd = isToolkitFileDialog(d) ? static_cast<QFileDialog*>(d) : nullptr)   // Qt's detail list elides its date column ("26 Nov ...1:00:49"): keep every column readable
        if(QTreeView* tv = fd->findChild<QTreeView*>(QStringLiteral("treeView")))
            if(QAbstractItemModel* m = tv->model())
            {
                QObject::connect(m, &QAbstractItemModel::rowsInserted, this, [this] { scheduleFileColumns(); });
                QObject::connect(m, &QAbstractItemModel::layoutChanged, this, [this] { scheduleFileColumns(); });
            }
    underlay_ = new Underlay(d, this);
    underlay_->show();
    underlay_->lower();
    chrome_->setTitle(d->windowTitle().isEmpty() ? QGuiApplication::applicationDisplayName() : d->windowTitle());   // a bare dialog (QProgressDialog) is named after the app
    const QString close = QCoreApplication::translate("ExplorerDialogSkin", "Fechar");   // lupdate follows only a literal passed to translate()
    chrome_->closeButton()->setToolTip(close);
    chrome_->closeButton()->setAccessibleName(close);
    QObject::connect(chrome_, &ExplorerDialogChrome::closeRequested, d, [d] { d->close(); });
    d->installEventFilter(this);
    applyLook();
    if(progress_) scheduleRelayout();
}

void Skin::syncFooter() {
    QDialog* d = dialog_;
    if(!d || !chrome_) return;
    int height = 0;
    QDialogButtonBox* best = nullptr;
    int bestY = -1;
    const QList<QDialogButtonBox*> boxes = d->findChildren<QDialogButtonBox*>();
    for(QDialogButtonBox* box : boxes) {
        if(!box->isVisibleTo(d)) continue;
        const int y = box->mapTo(d, QPoint(0, 0)).y();
        if(y > bestY) { bestY = y; best = box; }
    }
    if(best) {
        const QRect fr = chrome_->frameRect();
        const int bottom = bestY + best->height();
        const int stripTop = std::max(bestY - kStripPad, fr.y() + ExplorerDialogChrome::kTitleHeight);
        if(bottom >= fr.y() + fr.height() - 42) height = fr.y() + fr.height() - 1 - stripTop;
    }
    if(height != footer_) { footer_ = height; chrome_->setFooter(height); }
}

// ---- QProgressDialog positions its label, bar and button by hand against the dialog's WHOLE rect (no layout): put them inside the frame again.
void Skin::scheduleRelayout() {
    if(relayoutPending_ || inRelayout_) return;
    relayoutPending_ = true;
    QTimer::singleShot(0, this, [this] { relayoutPending_ = false; relayoutProgress(); });
}

void Skin::relayoutProgress() {
    QDialog* d = dialog_;
    if(!d || !progress_ || !chrome_) return;
    QLabel* label = nullptr;
    QProgressBar* bar = nullptr;
    QPushButton* cancel = nullptr;
    for(QWidget* w : d->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
        if(w == underlay_ || w == chrome_->closeButton()) continue;
        if(auto* l = qobject_cast<QLabel*>(w)) label = l;
        else if(auto* b = qobject_cast<QProgressBar*>(w)) bar = b;
        else if(auto* p = qobject_cast<QPushButton*>(w)) cancel = p;
        else continue;
        w->installEventFilter(this);   // Qt lays them out again when the text or the size changes: catch that
    }
    const int side = 14, top = 12, gap = 10;
    inRelayout_ = true;
    {   // the label (its text grows with the font or setLabelText) and the controls must fit: grow the dialog, never squeeze the text
        const QRect cr = d->contentsRect();
        int needW = 200, needH = 2 * top;
        if(label) { needW = std::max(needW, label->sizeHint().width() + 2 * side); needH += std::max(16, label->sizeHint().height()); }
        if(bar) { needW = std::max(needW, bar->sizeHint().width() + 2 * side); needH += gap + std::max(bar->sizeHint().height(), 15); }
        if(cancel && !cancel->isHidden()) { const QSize cs = cancel->sizeHint().expandedTo(QSize(75, 23)); needW = std::max(needW, cs.width() + 2 * side); needH += gap + cs.height(); }
        if(cr.width() < needW || cr.height() < needH) d->resize(d->width() + std::max(0, needW - cr.width()), d->height() + std::max(0, needH - cr.height()));
    }
    const QRect r = d->contentsRect();
    int y = r.bottom() + 1 - top;
    if(cancel && !cancel->isHidden()) {
        const QSize s = cancel->sizeHint().expandedTo(QSize(75, 23));
        y -= s.height();
        cancel->setGeometry(r.right() + 1 - side - s.width(), y, s.width(), s.height());
        y -= gap;
    }
    if(bar) {
        const int h = std::max(bar->sizeHint().height(), 15);
        y -= h;
        bar->setGeometry(r.x() + side, y, r.width() - 2 * side, h);
        y -= gap;
    }
    if(label) label->setGeometry(r.x() + side, r.y() + top, r.width() - 2 * side, std::max(16, y - (r.y() + top)));
    inRelayout_ = false;
}

void Skin::scheduleFileColumns() {
    if(columnsPending_) return;
    columnsPending_ = true;
    QTimer::singleShot(0, this, [this] { columnsPending_ = false; fitFileColumns(); });
}

void Skin::fitFileColumns() {
    QDialog* d = dialog_;
    if(!d) return;
    QTreeView* tv = d->findChild<QTreeView*>(QStringLiteral("treeView"));
    if(!tv || !tv->header() || !tv->isVisible()) return;
    QHeaderView* h = tv->header();
    int total = 0;
    for(int c = 1; c < h->count(); ++c) {
        if(h->isSectionHidden(c)) continue;
        int want = h->sectionSizeHint(c);
        const QFontMetrics fm(tv->font());
        QAbstractItemModel* m = tv->model();
        for(int r = 0; m && r < std::min(m->rowCount(tv->rootIndex()), 400); ++r) want = std::max(want, fm.horizontalAdvance(m->index(r, c, tv->rootIndex()).data().toString()) + 20);
        if(h->sectionSize(c) < want) h->resizeSection(c, want);
    }
    for(int c = 0; c < h->count(); ++c) if(!h->isSectionHidden(c)) total += h->sectionSize(c);
    const int over = total - tv->viewport()->width();
    if(over > 0) h->resizeSection(0, std::max(120, h->sectionSize(0) - over));   // the name column gives way before a scroll bar appears
}

Qt::Edges Skin::edgesAt(const QPoint& pos) const {
    if(!resizable_ || !chrome_ || !dialog_ || dialog_->isMaximized() || dialog_->isFullScreen()) return {};
    if(dialog_->minimumSize() == dialog_->maximumSize()) return {};   // a layout that fixes the size (QLayout::SetFixedSize) after the dress: nothing to grab
    const QRect fr = chrome_->frameRect();
    const QRect outer = fr.adjusted(-kGrabOutside, -kGrabOutside, kGrabOutside, kGrabOutside);
    if(!outer.contains(pos)) return {};
    Qt::Edges e;
    if(pos.x() < fr.left() + kGrabInside) e |= Qt::LeftEdge;
    if(pos.x() > fr.right() - kGrabInside) e |= Qt::RightEdge;
    if(pos.y() < fr.top() + kGrabInside) e |= Qt::TopEdge;
    if(pos.y() > fr.bottom() - kGrabInside) e |= Qt::BottomEdge;
    return e;
}

void Skin::updateCursor(Qt::Edges edges) {
    QDialog* d = dialog_;
    if(!d) return;
    edges_ = edges;
    if(!edges) {
        if(cursorSet_) { d->unsetCursor(); cursorSet_ = false; }
        return;
    }
    const bool h = edges & (Qt::LeftEdge | Qt::RightEdge), v = edges & (Qt::TopEdge | Qt::BottomEdge);
    Qt::CursorShape shape = h && v ? (((edges & Qt::LeftEdge) && (edges & Qt::TopEdge)) || ((edges & Qt::RightEdge) && (edges & Qt::BottomEdge)) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor)
                                   : (h ? Qt::SizeHorCursor : Qt::SizeVerCursor);
    d->setCursor(shape);
    cursorSet_ = true;
}

bool Skin::eventFilter(QObject* watched, QEvent* event) {
    // ~QWidget / ~QObject of a dialog (and of its children) still send events through this filter after ~QDialog has run: the QPointer is not
    // null yet, but the object is a plain QWidget and QPointer<QDialog>::data() would be a downcast of it (UBSan vptr). So: never convert
    // dialog_ before qobject_cast (virtual metaObject(), valid at every stage of the destruction) says it still is a QDialog.
    QObject* dialogObject = dialogObject_.data();
    if(!dialogObject || !chrome_) return false;
    const QEvent::Type t = event->type();
    if(watched != dialogObject) {   // a QProgressDialog's own children
        if((t == QEvent::Resize || t == QEvent::Move || t == QEvent::Show) && !inRelayout_) scheduleRelayout();
        return false;
    }
    QDialog* d = qobject_cast<QDialog*>(watched);
    if(!d) return false;   // the dialog is already being destroyed
    switch(t) {
    case QEvent::Resize:
        if(underlay_) underlay_->setGeometry(d->rect());
        if(resizable_) chrome_->setVisibleSize(d->width() - 2 * chrome_->margin(), d->height() - 2 * chrome_->margin());
        chrome_->onResize();
        if(progress_) scheduleRelayout();
        if(underlay_) underlay_->update();
        break;
    case QEvent::Show:
        // M-E: the common dialog's frame (Open / Save as) is 706 x 473 measured on Windows, opened at the size of the user's capture (981 x 690). QFileDialog sizes itself to its own sizeHint AFTER it is polished (in
        // its constructor), so the measured size goes in at the first show.
        if(resizable_ && !sizedOnce_ && isToolkitFileDialog(d)) {   // (the app's own dialog sets its size, minimum and position in ExplorerFileDialog::setVisible)
            sizedOnce_ = true;
            d->resize(QSize(ExplorerFileDialog::kVisibleWidth, ExplorerFileDialog::kVisibleHeight) + QSize(2 * chrome_->margin(), 2 * chrome_->margin()));
        }
        if(underlay_) { underlay_->setGeometry(d->rect()); underlay_->lower(); }
        chrome_->onShow();
        if(progress_) relayoutProgress();
        if(isToolkitFileDialog(d)) scheduleFileColumns();
        break;
    case QEvent::WindowTitleChange:
        if(!d->windowTitle().isEmpty()) chrome_->setTitle(d->windowTitle());
        break;
    case QEvent::LayoutRequest:
        if(underlay_) underlay_->update();
        break;
    case QEvent::MouseMove: {
        if(!resizable_) break;
        updateCursor(edgesAt(static_cast<QMouseEvent*>(event)->position().toPoint()));
        break;
    }
    case QEvent::Leave:
        if(resizable_ && cursorSet_) updateCursor({});
        break;
    case QEvent::MouseButtonPress: {
        auto* me = static_cast<QMouseEvent*>(event);
        if(!resizable_ || me->button() != Qt::LeftButton) break;
        const Qt::Edges edges = edgesAt(me->position().toPoint());
        if(edges && d->windowHandle() && d->windowHandle()->startSystemResize(edges)) return true;
        break;
    }
    default:
        break;
    }
    return false;
}
}  // namespace

void ExplorerDialogSkin::install(QObject* application) {
    if(g_filter || !application) return;
    g_filter = new ExplorerDialogSkin();
    g_filter->setParent(application);
    application->installEventFilter(g_filter);
}

bool ExplorerDialogSkin::enabled() {
    const QByteArray env = qgetenv("EXPLORER_DIALOG_SKIN");
    if(env == "0" || env == "false" || env == "off") return false;
    if(env == "1" || env == "true" || env == "on") return true;
    return g_enabled;
}
void ExplorerDialogSkin::setEnabled(bool on) { g_enabled = on; }

bool ExplorerDialogSkin::isDressed(const QDialog* dialog) { Skin* s = Skin::of(dialog); return s && s->chrome_; }
QString ExplorerDialogSkin::notDressedReason(const QDialog* dialog) { Skin* s = Skin::of(dialog); return s ? s->reason_ : QString(); }
ExplorerDialogChrome* ExplorerDialogSkin::chromeOf(const QDialog* dialog) { Skin* s = Skin::of(dialog); return s ? s->chrome_ : nullptr; }
bool ExplorerDialogSkin::darkOf(const QDialog* dialog) { Skin* s = Skin::of(dialog); return s && s->chrome_ && s->dark_; }
bool ExplorerDialogSkin::resizableOf(const QDialog* dialog) { Skin* s = Skin::of(dialog); return s && s->chrome_ && s->resizable_; }
Qt::Edges ExplorerDialogSkin::edgesAt(const QDialog* dialog, const QPoint& pos) { Skin* s = Skin::of(dialog); return s ? s->edgesAt(pos) : Qt::Edges(); }
QString ExplorerDialogSkin::styleSheetFor(bool dark) { return sheetOf(dark); }

QPalette ExplorerDialogSkin::paletteFor(bool dark) {
    const Colors c = colorsFor(dark);
    QPalette p;
    p.setColor(QPalette::Window, c.body); p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.field); p.setColor(QPalette::AlternateBase, c.field);
    p.setColor(QPalette::Text, c.text); p.setColor(QPalette::Button, c.btnFill); p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::BrightText, Qt::white); p.setColor(QPalette::PlaceholderText, c.textDim);
    p.setColor(QPalette::Highlight, c.selBg); p.setColor(QPalette::HighlightedText, c.selFg);
    p.setColor(QPalette::Link, c.link); p.setColor(QPalette::LinkVisited, c.link);
    p.setColor(QPalette::ToolTipBase, c.tipBg); p.setColor(QPalette::ToolTipText, c.text);
    for(QPalette::ColorRole r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(QPalette::Disabled, r, c.disabled);
    return p;
}

bool ExplorerDialogSkin::eventFilter(QObject* watched, QEvent* event) {
    const QEvent::Type t = event->type();
    if(t == QEvent::ApplicationPaletteChange && watched == QCoreApplication::instance()) {
        // The system / application theme changed: dialogs that follow it are repainted in the new colours.
        // allWidgets() is a snapshot: applyLook() restyles a whole dialog, and a child of it (the panel of an ExplorerMessageBox that is open over a
        // Preferences window, for one) rebuilds its buttons on that style change, so a widget later in the snapshot may be gone: QPointer, not raw pointers.
        QList<QPointer<QWidget>> snapshot;
        for(QWidget* w : QApplication::allWidgets()) snapshot << w;
        for(const QPointer<QWidget>& w : snapshot)
            if(auto* d = qobject_cast<QDialog*>(w.data()))
                if(Skin* s = Skin::of(d))
                    if(s->chrome_ && !s->light_ && d->property("explorerDialogLook").toString().isEmpty()) s->applyLook();
        return false;
    }
    if(t != QEvent::Polish || !watched->isWidgetType() || !enabled()) return false;
    auto* d = qobject_cast<QDialog*>(watched);
    if(!d || Skin::of(d)) return false;
    Skin* skin = new Skin(d);
    skin->reason_ = unsupportedReason(d);
    if(!skin->reason_.isEmpty()) return false;
    skin->dress();
    return false;
}
