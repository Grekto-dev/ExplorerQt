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
//
// API for the next batches (L2 delete confirmations, L3 rename, L4 errors, L5, L7, L8, L9) -- details and the measurements in
// docs/fidelity/message-boxes.md:
//   1. Pick the profile of the box you want:
//        Profile::Win32    Windows' MessageBox() (errors, warnings, information, "Sim/Não" questions): 75 x 23 buttons, light even in a dark app,
//                          centred on the monitor, first button = default, Sim/Não without Cancelar cannot be closed with Esc / X.
//        Profile::Confirm  "Excluir Arquivo / Pasta / Vários Arquivos" (482 px wide, icon slot 37 x 39, data block with a 60 x 60 thumbnail, 89 x 26
//                          buttons, body = strip colour, follows the dark theme, centred on the owner): Esc / X = Não.
//        Profile::Shell    "Renomear" / "Renomear Arquivo" TaskDialogs (66 x 21 buttons, strip with a line, optional 12 pt instruction): Esc / X = Não.
//   2. Build with the builder (ExplorerMessageBox box(parent); box.setProfile(...); setSeverity / setIconPixmap / setTitle / setText /
//      setInformativeText / setDataLines(lines, thumbnail) / setStandardButtons or addButton(text, Role, id) / setDefaultButton(id) /
//      setEscapeButton(id) / setInstruction(bool) / exec()) or with the QMessageBox-like statics (information / warning / critical / question /
//      about: Profile::Shell, default Esc rules of the spec). exec() returns the id of the clicked button: the QMessageBox::StandardButton for the
//      standard ones, the id addButton() returned (>= ExplorerMessageBoxSpec::kFirstNamedId) for the named ones.
//   3. ALWAYS declare the default of a destructive box (setDefaultButton): a declared default is honoured whatever it is (Windows' "Excluir
//      Arquivo" defaults to Sim, measured). An undeclared one is the first button for Win32 and the negative one for Shell / Confirm with the
//      Warning / Critical icon (setSafeDefault(false) turns that off).
//   4. Existing QMessageBox call sites need nothing: ExplorerMessageBoxFilter (installed by Application, kEnabledByDefault) dresses them as
//      Profile::Win32 when they are first shown; a box opts out with setProperty("explorerNativeMessageBox", true); EXPLORER_MSGBOX_SKIN=0 switches
//      the whole filter off. Boxes with detailed text or a custom check box are left alone (reason via notDressedReason()).
//   5. Tests for a new batch: ExplorerMessageBoxPanel exposes frameRect / iconRect / textRect / dataRect / footerRect / buttons() for geometry
//      assertions (see tests/msgbox/tst_msgbox.cpp, confirmProfileMatchesTheMeasuredDeleteBoxes), and tests/msgbox has the Xephyr harness.
#include <QDialog>
#include <QIcon>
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
class QKeyEvent;
class QLabel;
class QScrollArea;

struct ExplorerMessageBoxSpec {
    enum class Severity { None, Information, Warning, Critical, Question };
    // Accept: affirmative (OK, Yes, Retry...); Reject: negative / cancelling (No, Cancel, Abort...); Destructive: the button that
    // does the irreversible thing (never the automatic default); Normal: anything else.
    enum class Role { Accept, Reject, Destructive, Normal };
    // Shell: the Explorer's own boxes ("Renomear", "Excluir Arquivo": 66 x 21 buttons, 40 px strip, measured; they follow the dark
    // theme). Win32: the classic MessageBox() (75 x 23 slots, 42 px strip, no line; measured by the M-A session, IDENTICAL in light and
    // dark: Windows does not darken it).
    // Confirm: the Explorer's "Excluir Arquivo / Pasta / Vários Arquivos" family (M-B: 482 px wide, body and button strip the same #F0F0F0 /
    // #2C2C2C, 89 x 26 buttons 12 px apart, 61 px text column, 60 x 60 thumbnail): same rules as Shell (Esc / X = No), another layout.
    enum class Profile { Shell, Win32, Confirm };
    // FollowApp: dark when the application palette is dark, EXCEPT for Profile::Win32, which is light like Windows' own. Light / Dark force.
    enum class Appearance { FollowApp, Light, Dark };

    struct Button {
        int id = 0;               // QMessageBox::StandardButton value for the standard ones, any other int (>= kFirstNamedId) for named ones
        QString text;             // may carry a '&' mnemonic (Alt+key works; no underline is painted, like Windows without keyboard cues)
        Role role = Role::Normal;
        bool enabled = true;
        QIcon icon;               // optional 16 px glyph left of the text (the UAC shield of "Continuar", L4)
    };

    Severity severity = Severity::None;
    QPixmap iconPixmap;           // overrides the drawn severity icon (any size; drawn into the 32 x 32 slot)
    QString title, text, informativeText;
    Qt::TextFormat textFormat = Qt::AutoText;
    QStringList dataLines;        // "existe.txt", "Tipo: Documento de Texto", ... one row each, to the right of dataPixmap
    QPixmap dataPixmap;           // thumbnail left of the data lines
    // Room kept for data lines / a thumbnail that ARRIVE AFTER the box is up (the properties of the item are read by a worker): the block takes
    // the height and the column width of `reserveDataLines` rows (and of a thumbnail slot) from the first paint, so filling it in later
    // (ExplorerMessageBox::updateLateContent) changes neither the size of the window nor its buttons, focus or default.
    int reserveDataLines = 0;
    bool reserveDataThumb = false;
    QList<Button> buttons;        // any order: the panel arranges them like Windows (see orderedButtons())
    int defaultId = -1;           // -1: not declared (see safeDefault)
    int escapeId = -1;            // -1: derived (Cancel, a lone Reject/No, a lone button)
    // Not declared default + a Reject button + Warning/Critical severity: the Reject button is the default, never an Accept one
    // (Qt's own rule would pick the first Accept, i.e. "Yes"). A DECLARED default is always honoured, whatever it is. Profile::Win32 never
    // applies it: Windows' MessageBox (and stock Qt) default to the first button, measured with every icon (M-A).
    bool safeDefault = true;
    int minButtonWidth = 0;       // 0 = the profile's (66 / 75)
    // TaskDialog look of the main text (Windows' "Renomear Arquivo": 12 pt, #003399 in light): the secondary text stays 9 pt black.
    bool instruction = false;
    // Layout overrides in frame px (-1 = the profile's): for boxes whose measured layout differs from the profile ("Excluir Arquivo":
    // iconX 17, iconTop 13, textX 62, buttonHeight 24).
    int iconX = -1, iconTop = -1, textX = -1, buttonHeight = -1;
    int maxTextWidth = 0;         // 0 = the profile's; a narrower text column wraps earlier (the permission box wraps its 352 px frame, L4)
    Profile profile = Profile::Shell;
    Appearance appearance = Appearance::FollowApp;
    // A SUBCLASS of QMessageBox (libfm's mount-operation question: every button AcceptRole, a closeEvent that answers "aborted") owns the
    // close request: the X stays enabled and Esc / Alt+F4 / the X reach the subclass untouched instead of following the Win32 rule above.
    bool hostOwnsClose = false;

    // Windows order of the buttons (OK / Yes / ... / No / ... / Cancel / Help), stable for the named ones.
    QList<Button> orderedButtons() const;
    int resolvedEscapeId() const;     // -1 = none: the X is disabled and Esc does nothing (Windows with only Yes / No)
    int resolvedDefaultId() const;    // -1 only when there is no button
    static constexpr int kFirstNamedId = 0x10000000;   // above every QMessageBox::StandardButton value
    static int standardRank(int id);
    static Button standard(QMessageBox::StandardButton button, const QString& text = QString());
};

// Logical pixels at 100 % and 96 dpi, from the VM captures (docs/fidelity/message-boxes.md has the table with the source of each).
struct ExplorerMessageBoxMetrics {
    int iconSlotW, iconSlotH;   // box reserved for the icon (0 = iconSize); a severity icon is drawn iconSize wide, centred in it
    bool fixedLines;          // one text line and the data lines take dataLinePitch (Segoe UI's 15 px) even where the font is taller (Selawik: 17)
    int dataGap;              // gap between the texts and the data block
    int thumbW, thumbH;       // the thumbnail fits this box (aspect kept)
    int titleHeight, iconSize, iconX, iconTop, textX, textXNoIcon, textTop, textRight, textRightNoIcon, textBottom, minBodyHeight;
    int instructionTop;       // y of the instruction line under the strip when the main text is an instruction
    int footerPadTop, footerPadBottom, buttonHeight, buttonMinWidth, buttonGap, buttonRight, buttonLeftMin, buttonTextPad;
    int buttonInset;          // the visible button is the slot minus this on every side (Win32: 73 x 21 drawn in a 75 x 23 slot)
    int buttonGapAlt;         // every second gap is this much wider (Win32: 8, 9, 8, ... by rounding)
    int minWidthWithIcon;     // frame width below which a box with an icon never goes (Win32: 154)
    int textTopCentered;      // one line next to the icon: centred on it plus this bias (Win32: 33 for a 15 px line); else textTop
    bool multiLineAtIconTop;  // text taller than the icon starts at iconTop (Win32) instead of textTop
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
    // In-place update of what arrives late (see ExplorerMessageBoxSpec::reserveDataLines): NO rebuild, so the buttons, the focus, the default
    // and the size stay as they are. Each part is applied only if it fits the room the box already has; the return value is true when all did.
    struct LateContent {
        QString title, text;              // empty = unchanged
        QPixmap iconPixmap;               // null = unchanged
        bool setData = false;             // true: dataLines / dataPixmap replace the block
        QStringList dataLines;
        QPixmap dataPixmap;
    };
    bool updateLateContent(const LateContent& content);
    bool pressMnemonic(const QKeyEvent* event);   // a bare letter that is a button's mnemonic clicks it (Windows dialogs do)
    // Moves `host` so that the visible frame is centred on the screen of `reference` (or of the cursor) -- Windows' MessageBox -- or, with
    // `overOwner`, on the owner's window when it is visible (the Explorer's own boxes, M-B).
    static void centerOnScreen(QWidget* host, const QSize& visible, int margin, const QWidget* reference, bool overOwner = false);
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
    QScrollArea* scroll_ = nullptr;   // only when the text is taller than ~90 % of the screen: holds the two labels and scrolls them
    QList<QLabel*> dataLabels_;
    QList<QAbstractButton*> buttons_;
    QList<int> ids_;
    QRect iconRect_, dataRect_, thumbRect_;
    int dataWidth_ = 0;               // width of every data label (the reserved column when room was reserved)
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
    // Rebuilds the visible panel (focus is carried over, but the size can change): for what is known before the box is shown.
    void setDataLines(const QStringList& lines, const QPixmap& thumbnail = QPixmap());
    // Reserve the room of lines / a thumbnail that will arrive later; call BEFORE the box is shown. updateLateContent() then fills the box
    // without rebuilding it (nothing moves, the focus, the default button and the input shield of the caller are untouched).
    void reserveDataBlock(int lines, bool thumbnail);
    bool updateLateContent(const ExplorerMessageBoxPanel::LateContent& content);
    // Returns the id: the standard one for addStandardButton, `id` (or the next free one >= 0x10000) for named buttons.
    int addButton(const QString& text, Role role = Role::Normal, int id = -1);
    int addStandardButton(QMessageBox::StandardButton button);
    void setButtonIcon(int id, const QIcon& icon);   // glyph left of the text of a button already added (L4)
    void setStandardButtons(QMessageBox::StandardButtons buttons);
    void setDefaultButton(int id);            // declared default (honoured whatever it is)
    void setEscapeButton(int id);
    void setSafeDefault(bool safe);
    void setMinimumButtonWidth(int px);
    void setInstruction(bool instruction);                                  // TaskDialog look of the main text
    void setMaxTextWidth(int px);                                           // text column limit at 100 % (0 = the profile's)
    void setLayoutOverrides(int iconX, int iconTop, int textX, int buttonHeight);   // -1 keeps the profile's
    void setProfile(Profile profile);
    void setAppearance(Appearance appearance);
    const ExplorerMessageBoxSpec& spec() const { return spec_; }

    // Windows centres a message box on the MONITOR, not on its owner (M-A: the box stayed put when the owner moved). Set to keep the
    // position the caller chose.
    void setKeepPosition(bool keep) { keepPosition_ = keep; }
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
    int nextId_ = 0x10000000;
    bool dirty_ = true;
    bool keepPosition_ = false;
};

// Application-wide, opt-in: dress every QMessageBox that does not opt out. Install once (Application's constructor does it).
//  * constant default: kEnabledByDefault; runtime: setEnabled(); the environment (EXPLORER_MSGBOX_SKIN=0|1) wins over both.
//  * a box opts out with setProperty("explorerNativeMessageBox", true); boxes with detailed text or a custom check box (not yet
//    supported by the panel) are left as Qt draws them.
class ExplorerMessageBoxFilter : public QObject {
    Q_OBJECT
public:
    static constexpr bool kEnabledByDefault = true;
    // What an existing QMessageBox is dressed as: Windows' MessageBox (measured by M-A). The L2/L3 builders ask for Profile::Shell.
    static constexpr ExplorerMessageBoxSpec::Profile kDefaultProfile = ExplorerMessageBoxSpec::Profile::Win32;
    static void install(QObject* application);          // idempotent
    static bool enabled();
    static void setEnabled(bool enabled);                // ignored while EXPLORER_MSGBOX_SKIN is set
    static void setProfile(ExplorerMessageBoxSpec::Profile profile);
    static ExplorerMessageBoxSpec::Profile profile();
    // App policy for the EXISTING Yes / No questions without Cancel (libfm's \"Confirm\" prompts, the app's own): Esc / X answer No -- the safe
    // answer, as before the boxes were dressed -- instead of Windows' MessageBox rule (Esc ignored, X disabled). Default off (the measured
    // rule); Application turns it on. A box that declares its own escape button (setEscapeButton) is never affected.
    static void setYesNoEscapeIsNo(bool on);
    static bool yesNoEscapeIsNo();
    static void setAppearance(ExplorerMessageBoxSpec::Appearance appearance);
    // After a box has been shown: the panel dressing it (null when it was left alone) and why not.
    static ExplorerMessageBoxPanel* panelOf(const QMessageBox* box);
    static QString notDressedReason(const QMessageBox* box);   // empty = dressed or never seen

    // The spec a QMessageBox describes (exposed for the tests): buttons in Qt's order with their roles mapped.
    static ExplorerMessageBoxSpec specFor(const QMessageBox* box);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
};
