// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Windows 11 message boxes (docs/fidelity/message-boxes.md): the engine every "caixa de mensagem" of the app goes through.
//
//  * ExplorerMessageBox — a QDialog with a QMessageBox-like static API plus a builder for rich boxes (severity icon, title, main text,
//    secondary text, optional data lines with a thumbnail, named buttons, default / Esc button). Frameless Windows 11 frame (30 px
//    title strip, radius 8, border, shadow, only the X), body and button-strip colours, 66 x 21 push buttons, light and dark.
//  * ExplorerMessageBoxFilter — an opt-in application-wide filter that re-dresses every EXISTING QMessageBox (the app's own, libfm's,
//    Qt's static helpers) with the same frame and content when it is first shown, without touching a call site: the box stays the
//    real QMessageBox (exec(), open(), buttons, clickedButton(), escapeButton() and the result codes keep working); only what is
//    painted, the window flags and the keyboard handling of the visible buttons change.
//  * ExplorerMessageBoxPanel — the widget both of them share (frame + content), exposed for the tests.
#include <QDialog>
#include <QList>
#include <QMessageBox>
#include <QObject>
#include <QPixmap>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>

class ExplorerDialogChrome;
struct ExplorerDialogTheme;
class QAbstractButton;
class QLabel;

struct ExplorerMessageBoxSpec {
    enum class Severity { None, Information, Warning, Critical, Question };
    // Accept: affirmative (OK, Yes, Retry...); Reject: negative / cancelling (No, Cancel, Abort...); Destructive: the button that
    // does the irreversible thing (never the automatic default); Normal: anything else.
    enum class Role { Accept, Reject, Destructive, Normal };
    // Shell: the Explorer's own boxes ("Renomear", "Excluir Arquivo": 66 x 21 buttons, 40 px strip, measured). Win32: the classic
    // MessageBox() (75 x 23 buttons, 42 px strip, no line; measured by the M-A session).
    enum class Profile { Shell, Win32 };
    // FollowApp: dark when the application palette is dark. Light: always light (what the Win32 MessageBox does even in dark mode).
    enum class Appearance { FollowApp, Light, Dark };

    struct Button {
        int id = 0;               // QMessageBox::StandardButton value for the standard ones, any other int (>= 0x10000) for named ones
        QString text;             // may carry a '&' mnemonic (Alt+key works; no underline is painted, like Windows without keyboard cues)
        Role role = Role::Normal;
        bool enabled = true;
    };

    Severity severity = Severity::None;
    QPixmap iconPixmap;           // overrides the drawn severity icon (any size; drawn into the 32 x 32 slot)
    QString title, text, informativeText;
    Qt::TextFormat textFormat = Qt::AutoText;
    QStringList dataLines;        // "existe.txt", "Tipo: Documento de Texto", ... one row each, to the right of dataPixmap
    QPixmap dataPixmap;           // thumbnail left of the data lines
    QList<Button> buttons;        // any order: the panel arranges them like Windows (see orderedButtons())
    int defaultId = -1;           // -1: not declared (see safeDefault)
    int escapeId = -1;            // -1: derived (Cancel, a lone Reject/No, a lone button)
    // Not declared default + a Reject button + Warning/Critical severity: the Reject button is the default, never an Accept one
    // (Qt's own rule would pick the first Accept, i.e. "Yes"). A DECLARED default is always honoured, whatever it is.
    bool safeDefault = true;
    int minButtonWidth = 0;       // 0 = the profile's (66 / 75)
    Profile profile = Profile::Shell;
    Appearance appearance = Appearance::FollowApp;

    // Windows order of the buttons (OK / Yes / ... / No / ... / Cancel / Help), stable for the named ones.
    QList<Button> orderedButtons() const;
    int resolvedEscapeId() const;     // -1 = none: the X is disabled and Esc does nothing (Windows with only Yes / No)
    int resolvedDefaultId() const;    // -1 only when there is no button
    static int standardRank(int id);
    static Button standard(QMessageBox::StandardButton button, const QString& text = QString());
};

// Logical pixels at 100 % and 96 dpi, from the VM captures (docs/fidelity/message-boxes.md has the table with the source of each).
struct ExplorerMessageBoxMetrics {
    int titleHeight, iconSize, iconX, iconTop, textX, textXNoIcon, textTop, textRight, textBottom, minBodyHeight;
    int footerPadTop, footerPadBottom, buttonHeight, buttonMinWidth, buttonGap, buttonRight, buttonLeftMin, buttonTextPad;
    int footerSeparator;      // 1 = a line over the strip (Shell light), 0 = none
    int maxTextWidth, minWidth;
    int dataThumbX, dataTextX, dataLinePitch;
    static ExplorerMessageBoxMetrics of(ExplorerMessageBoxSpec::Profile profile);
};

// The shared widget: draws the frame (through ExplorerDialogChrome) and lays out icon, texts, data block and buttons inside a host
// QDialog it fills completely. The host sizes itself from outerSize().
class ExplorerMessageBoxPanel : public QWidget {
    Q_OBJECT
public:
    using Spec = ExplorerMessageBoxSpec;
    ExplorerMessageBoxPanel(QDialog* host, const Spec& spec, const char* envPrefix = "EXPLORER_MSGBOX");

    void setSpec(const Spec& spec);       // rebuilds everything; the host keeps its chrome
    const Spec& spec() const { return spec_; }
    ExplorerDialogChrome* chrome() const { return chrome_; }
    bool dark() const { return dark_; }
    QSize visibleSize() const;
    QSize outerSize() const;              // visibleSize() + the shadow margin on each side
    QSize minimumSizeHint() const override { return outerSize(); }
    QSize sizeHint() const override { return outerSize(); }

    QList<QAbstractButton*> buttons() const { return buttons_; }       // in on-screen order
    QAbstractButton* buttonForId(int id) const;
    int idOf(const QAbstractButton* button) const;
    QAbstractButton* defaultButton() const;
    // Geometry in panel (= host) coordinates, for the tests and the layout of the host.
    QRect frameRect() const;
    QRect iconRect() const { return iconRect_; }
    QRect textRect() const;               // union of the main and secondary text
    QRect dataRect() const { return dataRect_; }
    QRect footerRect() const;
    QLabel* textLabel() const { return text_; }
    QLabel* informativeLabel() const { return info_; }
    QList<QLabel*> dataLabels() const { return dataLabels_; }
    void focusDefaultButton();
    // Paints a severity icon (the hand-drawn SVG, or `custom`) into `target` of `painter`.
    static void paintIcon(QPainter* painter, const QRectF& target, Spec::Severity severity, const QPixmap& custom, qreal dpr);
    static QPixmap severityPixmap(Spec::Severity severity, int logicalSize, qreal dpr);

Q_SIGNALS:
    void activated(int id);               // a button was clicked / Enter / Space on it
    void closeRequested();                // the X

protected:
    void paintEvent(QPaintEvent*) override;
    void changeEvent(QEvent* event) override;

private:
    void build();
    void relayout();
    void applyTheme();
    QPointer<QDialog> host_;
    Spec spec_;
    ExplorerDialogChrome* chrome_ = nullptr;
    bool dark_ = false;
    ExplorerMessageBoxMetrics m_{};
    QLabel* text_ = nullptr;
    QLabel* info_ = nullptr;
    QList<QLabel*> dataLabels_;
    QList<QAbstractButton*> buttons_;
    QList<int> ids_;
    QRect iconRect_, dataRect_, thumbRect_;
    QSize visible_;
    bool hasIcon_ = false;
    bool rebuilding_ = false;
};

class ExplorerMessageBox : public QDialog {
    Q_OBJECT
public:
    using Severity = ExplorerMessageBoxSpec::Severity;
    using Role = ExplorerMessageBoxSpec::Role;
    using Profile = ExplorerMessageBoxSpec::Profile;
    using Appearance = ExplorerMessageBoxSpec::Appearance;

    explicit ExplorerMessageBox(QWidget* parent = nullptr);
    ExplorerMessageBox(Severity severity, const QString& title, const QString& text, QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                       QWidget* parent = nullptr);
    ~ExplorerMessageBox() override;

    // Builder.
    void setSeverity(Severity severity);
    void setIconPixmap(const QPixmap& pixmap);
    void setTitle(const QString& title);
    void setText(const QString& text);
    void setTextFormat(Qt::TextFormat format);
    void setInformativeText(const QString& text);
    void setDataLines(const QStringList& lines, const QPixmap& thumbnail = QPixmap());
    // Returns the id: the standard one for addStandardButton, `id` (or the next free one >= 0x10000) for named buttons.
    int addButton(const QString& text, Role role = Role::Normal, int id = -1);
    int addStandardButton(QMessageBox::StandardButton button);
    void setStandardButtons(QMessageBox::StandardButtons buttons);
    void setDefaultButton(int id);            // declared default (honoured whatever it is)
    void setEscapeButton(int id);
    void setSafeDefault(bool safe);
    void setMinimumButtonWidth(int px);
    void setProfile(Profile profile);
    void setAppearance(Appearance appearance);
    const ExplorerMessageBoxSpec& spec() const { return spec_; }

    int clickedId() const { return clicked_; }
    QAbstractButton* button(int id) const;
    QAbstractButton* clickedButton() const;
    ExplorerMessageBoxPanel* panel() const { return panel_; }
    // The window is rebuilt lazily from the spec (before it is shown, and on demand here for the tests).
    void ensureBuilt();
    // exec(): the id of the button that closed it (the Esc button for Esc / X; QDialog::Rejected = 0 never happens with an Esc button).
    int exec() override;
    void setVisible(bool visible) override;

    // QMessageBox-like statics. `defaultButton` NoButton = not declared (the safe-default rule of the spec applies).
    static QMessageBox::StandardButton information(QWidget* parent, const QString& title, const QString& text,
                                                   QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                                                   QMessageBox::StandardButton defaultButton = QMessageBox::NoButton);
    static QMessageBox::StandardButton warning(QWidget* parent, const QString& title, const QString& text,
                                               QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                                               QMessageBox::StandardButton defaultButton = QMessageBox::NoButton);
    static QMessageBox::StandardButton critical(QWidget* parent, const QString& title, const QString& text,
                                                QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                                                QMessageBox::StandardButton defaultButton = QMessageBox::NoButton);
    static QMessageBox::StandardButton question(QWidget* parent, const QString& title, const QString& text,
                                                QMessageBox::StandardButtons buttons = QMessageBox::Yes | QMessageBox::No,
                                                QMessageBox::StandardButton defaultButton = QMessageBox::NoButton);
    static void about(QWidget* parent, const QString& title, const QString& text);

protected:
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void rebuild();
    void finish(int id);
    ExplorerMessageBoxSpec spec_;
    ExplorerMessageBoxPanel* panel_ = nullptr;
    int clicked_ = 0;
    int nextId_ = 0x10000;
    bool dirty_ = true;
};

// Application-wide, opt-in: dress every QMessageBox that does not opt out. Install once (Application's constructor does it).
//  * constant default: kEnabledByDefault; runtime: setEnabled(); the environment (EXPLORER_MSGBOX_SKIN=0|1) wins over both.
//  * a box opts out with setProperty("explorerNativeMessageBox", true); boxes with detailed text or a custom check box (not yet
//    supported by the panel) are left as Qt draws them.
class ExplorerMessageBoxFilter : public QObject {
    Q_OBJECT
public:
    static constexpr bool kEnabledByDefault = true;
    static void install(QObject* application);          // idempotent
    static bool enabled();
    static void setEnabled(bool enabled);                // ignored while EXPLORER_MSGBOX_SKIN is set
    static void setProfile(ExplorerMessageBoxSpec::Profile profile);
    static ExplorerMessageBoxSpec::Profile profile();
    static void setAppearance(ExplorerMessageBoxSpec::Appearance appearance);
    // After a box has been shown: the panel dressing it (null when it was left alone) and why not.
    static ExplorerMessageBoxPanel* panelOf(const QMessageBox* box);
    static QString notDressedReason(const QMessageBox* box);   // empty = dressed or never seen

    // The spec a QMessageBox describes (exposed for the tests): buttons in Qt's order with their roles mapped.
    static ExplorerMessageBoxSpec specFor(const QMessageBox* box);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
};
