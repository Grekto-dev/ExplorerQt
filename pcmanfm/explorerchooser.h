// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The Windows 11 application chooser ("Selecione um aplicativo para abrir este .zzz arquivo", batch L8; measurements in
// docs/fidelity/dialogs-l8.md, taken from the VM session M-G): a 448 x 371 window with NO title strip and no X, rounded corners, a wide shadow,
// a heading, a list of applications (32 px icon + name, 52 px rows, the selected one with a 3 x 16 accent bar), two links and a footer with the
// buttons "Sempre" and "Só uma vez" (disabled until a row is chosen) -- or only "Definir padrão" when it is asked from Properties > Alterar...
// Esc closes it without choosing, and so does losing the focus. It replaces the English "No application associated" box and the libfm
// chooser (an AppChooserDialog built on libmenu-cache) at every call site of the app.
//
//  * ExplorerAppChooser   - the window; knows nothing about GIO (entries in, index and choice out), so the tests can drive it.
//  * ExplorerChooser::choose() - lists the applications of a MIME type through GIO, shows the window, and (when the user asked for "always" /
//                          "set default") records the choice with g_app_info_set_as_default_for_type.
#include "explorerframeddialog.h"

#include <QIcon>
#include <QList>
#include <QString>
#include <functional>
#include <memory>

#include <gio/gio.h>

class QLabel;
class QListWidget;
class QPushButton;
class QListWidgetItem;

class ExplorerAppChooser : public ExplorerFramedDialog {
    Q_OBJECT
public:
    // AlwaysOrOnce: double click / "Abrir com" ("Sempre" + "Só uma vez"). OnceOnly: no MIME type to remember ("Só uma vez" only).
    // SetDefault: Properties > Alterar... ("Definir padrão" only).
    enum class Mode { AlwaysOrOnce, OnceOnly, SetDefault };
    enum class Choice { None, Always, Once, SetDefault };
    struct Entry {
        QString name;
        QIcon icon;
        QString toolTip;   // must be exactly the full name when set (the text-fit audit reads it as the declared elision); empty = the name
    };
    // Measured size (M-G): 448 x 371 with two rows; each further row (up to five visible) adds 52 px.
    static constexpr int kWidth = 448;
    static constexpr int kBaseHeight = 371;
    static constexpr int kRowHeight = 52;

    ExplorerAppChooser(QWidget* parent, const QString& heading, Mode mode, bool dark);

    void setApps(const QList<Entry>& apps);
    int appCount() const;
    // `more` (the "Mostrar mais aplicativos" link; hidden when null) returns further entries to append to the list; `browse` (the "Escolha um
    // aplicativo no seu PC" link) returns one entry to append and select, or an entry with an empty name for "nothing chosen".
    void setMoreProvider(std::function<QList<Entry>()> more);
    void setBrowseProvider(std::function<Entry()> browse);
    int selectedIndex() const;
    void selectIndex(int index);
    Choice choice() const { return choice_; }
    Mode mode() const { return mode_; }
    bool dark() const { return dark_; }

    static ExplorerDialogTheme chooserTheme(bool dark);

    // What "Sempre" / "Definir padrão" would record: the association is for the WHOLE MIME type. `tip` names that type (tooltip of the button).
    // `locked` (a generic type such as application/octet-stream: every unknown file would change its application) disables the button for good,
    // with `tip` as the reason; "Só uma vez" is then the only way to choose.
    void setAssociationNote(const QString& tip, bool locked);
    bool associationLocked() const { return associationLocked_; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void relayout();
    void applyStyle();
    void finish(Choice choice);
    void appended(const QList<Entry>& entries, int selectRow);
    void updateButtons();
    Mode mode_;
    bool dark_;
    Choice choice_ = Choice::None;
    QLabel* heading_ = nullptr;
    QLabel* empty_ = nullptr;
    QListWidget* list_ = nullptr;
    QPushButton* more_ = nullptr;
    QPushButton* browse_ = nullptr;
    QPushButton* always_ = nullptr;
    QPushButton* once_ = nullptr;
    QPushButton* setDefault_ = nullptr;
    std::function<QList<Entry>()> moreProvider_;
    std::function<Entry()> browseProvider_;
    int headingHeight_ = 0;
    bool associationLocked_ = false;
};

namespace ExplorerChooser {

using AppPtr = std::shared_ptr<GAppInfo>;

struct Result {
    AppPtr app;                  // null = the user closed the chooser without choosing
    bool remembered = false;     // "Sempre" / "Definir padrão": the application was recorded as the default of the MIME type
    QString error;               // why recording it failed (the app is still returned for "Sempre": it just is not the default)
};

// The heading of the window: "Selecione um aplicativo para abrir este .zzz arquivo" (Mode::AlwaysOrOnce / OnceOnly) or, for SetDefault,
// "Selecione um aplicativo padrão para arquivos do tipo <typeDescription>" (the association is of the MIME type, not of the extension: a .txt
// is "Documento de texto", and "arquivos .txt" would not tell that every plain text file changes) or, without a type, "... para este tipo de arquivo".
// `extension` without the dot ("zzz"); empty when the file has none.
QString headingFor(ExplorerAppChooser::Mode mode, const QString& extension, bool multiple, const QString& typeDescription = QString());
// application/octet-stream and inode/*: "the type of every file nobody knows": never recorded as the default of a single file.
bool isGenericMime(const QString& mimeName);
// Human description of a MIME type as GIO knows it (the type name itself when it has none).
QString mimeDescription(const QString& mimeName);
// Shows the chooser for `mimeName` (empty: nothing to remember, Mode::OnceOnly is forced) and blocks until it closes.
Result choose(QWidget* parent, const QString& mimeName, const QString& extension, ExplorerAppChooser::Mode mode, bool multiple = false);
// Applications that declare support for the MIME type (the preferred first) and every other installed application, as GIO reports them.
QList<AppPtr> appsForType(const QString& mimeName);
// Applications that declare the type in a .desktop file of an applications/ folder whose mimeinfo.cache is missing or older than the folder:
// GIO does not list those for the type (appsForType adds them after GIO's own).
QList<AppPtr> unindexedAppsForType(const QString& mimeName);
QList<AppPtr> otherApps(const QString& mimeName, const QList<AppPtr>& already);
// A throwaway application for an executable the user picked ("Escolha um aplicativo no seu PC"); null on failure.
AppPtr appFromExecutable(const QString& path);

}  // namespace ExplorerChooser
