// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Navigation, network and mount errors as the Windows 11 boxes measured in the VM (docs/fidelity/net-errors.md, lote L4):
//
//   * boxFor(Input) is a PURE function: a GIO error (domain, code) plus the context (what was typed, scheme of the location, folder name)
//     becomes a BoxSpec -- title, texts in the session language, buttons, default, Esc, Windows error code. No widget is created, so the
//     whole mapping table is testable without a GUI. Texts that came from the VM carry `inferred == false`; the others are the most
//     probable Windows wording and say so (`inferred == true`, listed in the doc).
//   * Presenter owns AT MOST ONE non-modal ExplorerMessageBox per owner widget (a tab): a new error replaces the open box (or is dropped
//     when it is the same error), so typing quickly never stacks windows.
//   * Nothing here elevates anything or runs a command: "Continuar" / "Diagnosticar" only close the box (divergence documented).
#include "explorermessagebox.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <functional>

namespace Fm { class MountOperation; }

namespace PCManFM {
namespace ExplorerNetErrors {

enum class Operation { Navigate, Mount, Eject };
// None: nothing to show (the user cancelled, or GIO says the failure was already reported).
// PathNotFound: "O Windows não pode localizar '...'" (typed path that does not exist / is invalid).
// NoPermission: the "No momento, você não tem permissão para acessar esta pasta." box with Continuar / Cancelar.
// NetworkError: "Erro de rede" (host or share not found, unreachable, timed out, refused).
// FolderInUse / DeviceInUse: "Pasta em Uso" (GIO BUSY while opening) / "Problema ao Ejetar ..." (BUSY while ejecting).
// Unavailable: "Local não disponível" (the volume is not mounted / the device is gone).
// Generic: no measured equivalent; "O Windows não pode acessar '...'" with GIO's own text as detail.
enum class Kind { None, PathNotFound, NoPermission, NetworkError, FolderInUse, DeviceInUse, Unavailable, Generic };
enum class Domain { Gio, Resolver, Other };

struct Input {
    Operation operation = Operation::Navigate;
    Domain domain = Domain::Gio;
    int code = 0;             // GIOErrorEnum / GResolverError value (the macros of <gio/gio.h>)
    QString scheme;           // URI scheme of the failing location, lower case; empty or "file" = a local path
    QString typedText;        // what the user typed in the address bar (Windows echoes it); empty when the navigation was not typed
    QString location;         // display path / URI of the failing location
    QString name;             // folder or device name (the title of the permission box)
    QString message;          // GIO's own message (English): kept as a detail of the Generic box and in the log, never the headline
};

struct ButtonSpec {
    enum class Action { Dismiss, Retry };
    QString text;
    Action action = Action::Dismiss;
    bool isDefault = false;
    bool isEscape = false;
    bool shield = false;      // the UAC shield glyph of "Continuar"
};

struct BoxSpec {
    Kind kind = Kind::None;
    bool inferred = false;    // wording not measured in the VM (the most probable Windows text)
    bool failsNavigation = false;   // the folder could not be opened: a tab that came from another folder goes back to it
    ExplorerMessageBoxSpec::Profile profile = ExplorerMessageBoxSpec::Profile::Shell;
    ExplorerMessageBoxSpec::Appearance appearance = ExplorerMessageBoxSpec::Appearance::Light;
    ExplorerMessageBoxSpec::Severity severity = ExplorerMessageBoxSpec::Severity::None;
    bool instruction = false; // the main text is a TaskDialog instruction (12 pt, #003399)
    QString title, text, informative;
    QStringList details;      // lines under the texts ("Código de erro: 0x80070043", "O nome da rede não foi encontrado.")
    bool detailsCollapsed = false;   // the lines are behind the "Ver detalhes" expander of the footer (collapsed when the box opens, measured)
    QString windowsCode;      // "0x80070043": the Windows error the GIO error stands for; empty when the box has none
    QList<ButtonSpec> buttons;
    int minButtonWidth = 0;
    int maxTextWidth = 0;     // text column limit (px at 100 %); 0 = the profile's
    QString key;              // identifies "the same error" (kind + texts): a second identical report is dropped
};

// The mapping. Never creates a widget.
BoxSpec boxFor(const Input& input);
// The domain of a GError (its quark) in the terms of Input::domain.
Domain domainOf(quint32 quark);
// Short name of a kind, for the tests and the log.
QString kindName(Kind kind);
// True when the scheme means "not a local path" (smb, sftp, ftp, dav, nfs, network ...).
bool isRemoteScheme(const QString& scheme);

// The 16 px UAC shield (blue / yellow quadrants, measured in 02b-dblclick-dialog.png), drawn at any scale.
QIcon shieldIcon();

// Builds the (hidden) box of a spec, parented to `parent`; `onRetry` runs when a Retry button closes it. Non-modal, deleted on close.
ExplorerMessageBox* createBox(const BoxSpec& spec, QWidget* parent, std::function<void()> onRetry = {});

// One non-modal box per owner (a tab).
class Presenter : public QObject {
    Q_OBJECT
public:
    explicit Presenter(QWidget* owner);
    // Shows the box of `input`, replacing the open one. Returns the spec (kind None: nothing was shown).
    BoxSpec report(const Input& input, std::function<void()> onRetry = {});
    ExplorerMessageBox* box() const { return box_; }
    void closeBox();
    int shown() const { return shown_; }     // boxes opened so far (tests)
private:
    QPointer<QWidget> owner_;
    QPointer<ExplorerMessageBox> box_;
    QString key_;
    int shown_ = 0;
};

// Mount / eject operations: connects `op` (create it NON interactive, so libfm does not open its own "Error" box) so that a failure is
// reported through `presenter` with the mapped text. `name` is the device / share name.
void reportOperation(Fm::MountOperation* op, Presenter* presenter, Operation operation, const QString& name);

}  // namespace ExplorerNetErrors
}  // namespace PCManFM
