// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Windows 11 confirmations of "Excluir Arquivo / Pasta / Vários Arquivos" and of "Esvaziar Lixeira" (wave 8, batch L2;
// docs/fidelity/message-boxes.md §11, measurements M-B in .state/p8/w8-ref/M-B/RESUMO.md).
//
// The overlay libfm used to ask by itself inside FileOperation::deleteFiles / trashFiles (a stock QMessageBox, "Do you want to delete the
// selected file(s)?", default Não). The overlay cannot change, but both functions take `prompt = false`: the app now asks FIRST, with
// the engine's Confirm box (ExplorerMessageBox), and only a "Sim" reaches libfm -- called with prompt = false, so libfm never asks twice.
//
// Safety policy (the reason this file exists, not just the looks):
//   * nothing is deleted or trashed without an explicit "Sim": No, Esc, the X and Alt+F4 all answer No and libfm is not called;
//   * "Não" is the default button (focus and Enter) unless the user turned on the setting ConfirmDeleteYesDefault ("Sim" as the default, as
//     Windows does, measured): see yesIsDefault(); Esc, the X and Alt+F4 answer No in both cases;
//   * a 400 ms input shield (kInputShieldMs) swallows every key but Esc that reaches the box right after it opens (whichever button is the default), so the
//     Enter / Space of a user who typed ahead (Delete, then Enter for something else) cannot confirm by accident;
//   * the settings stay as they were: Delete -> Recycle Bin asks only with ConfirmTrash (default off, like Windows), Shift+Delete and the
//     permanent deletion ask with ConfirmDelete (default on); the sidebar's Delete and Esvaziar Recycle Bin always ask.
#include <QCoreApplication>
#include <QIcon>
#include <QList>
#include <QPixmap>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>
#include <vector>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/gioptrs.h>

#include "explorermessagebox.h"

class QWidget;
namespace Fm { class FileOperation; class FileMenu; class FolderMenu; }

namespace PCManFM {

// What the user saw when they answered Yes to \"too large for the Lixeira\": the item as a FILE (not as a path). Read with statx, links not followed.
struct ItemIdentity {
    bool local = false;       // the item has a local path (anything else cannot be compared: the path alone is what there is)
    bool known = false;       // statx answered
    quint64 dev = 0, ino = 0;
    qint64 mtimeSec = 0;
    qint32 mtimeNsec = 0;
    quint32 type = 0;         // st_mode & S_IFMT
    bool operator==(const ItemIdentity& o) const {
        return local == o.local && known == o.known && dev == o.dev && ino == o.ino && mtimeSec == o.mtimeSec && mtimeNsec == o.mtimeNsec && type == o.type;
    }
    bool operator!=(const ItemIdentity& o) const { return !(*this == o); }
};

// The items the user agreed to delete permanently because they do not fit in the Recycle Bin, kept until the trash operation has ended. Owned (shared)
// by the progress window and by the finished() handler of ExplorerFilePrompts::deleteAfterOperation. EXPLICIT state: every way of giving the operation
// up (Cancel of the window or of an error page, the X, Alt+F4, Esc, a critical error) calls cancel(); a cancelled list never deletes anything and
// refuses new items -- nothing is inferred from \"the list happens to be empty\".
class DeferredDeletes {
public:
    struct Entry { Fm::FilePath path; ItemIdentity identity; };
    void add(const Fm::FilePath& path, const ItemIdentity& identity) { if(!cancelled_) entries_.push_back({path, identity}); }
    void cancel() { cancelled_ = true; entries_.clear(); }
    bool cancelled() const { return cancelled_; }
    bool empty() const { return entries_.empty(); }
    size_t size() const { return entries_.size(); }
    std::vector<Entry> take() { std::vector<Entry> out; out.swap(entries_); return out; }
private:
    bool cancelled_ = false;
    std::vector<Entry> entries_;
};

class ExplorerFilePrompts {
    Q_DECLARE_TR_FUNCTIONS(PCManFM::ExplorerFilePrompts)
public:
    enum class Kind { MoveToTrash, DeletePermanently, EmptyTrash, TooLargeForTrash };   // TooLargeForTrash: one item only (see askTooLargeForTrash)
    enum class IconKind { RecycleBin, FileX, FolderX, Warning };

    // DECISION (message-boxes.md §11.4): the default button (initial focus, Enter, the accent outline) is "Não" -- the safe answer. The
    // user can choose "Sim" (what Windows does, measured in M-B) in Preferences > Comportamento: setting ConfirmDeleteYesDefault, off by
    // default. Read from the live settings at every box, so a change applies to the next box with no restart.
    static bool yesIsDefault();
    // Keys that reach the box in this long after it is shown (except Esc) are dropped: the user typed them for the window that was there.
    static constexpr int kInputShieldMs = 400;
    // The properties of ONE item (name, type, size, date, original location) are read by a worker; the budget of the functions below when the
    // caller names none. A wait is NEVER a frozen window: the GUI thread waits in a nested event loop that skips user input (timers, repaints and
    // the heartbeat of the rest of the app keep running).
    static constexpr int kQueryBudgetMs = 1200;
    // What a person waits for before a confirmation box (the properties of the item, \"can it go to the Lixeira?\", the count of the Recycle Bin): at most
    // this long, then the box opens without what is still missing (named by its path) and \"can it go to the Lixeira?\" is treated as Unknown.
    static constexpr int kInteractiveBudgetMs = 150;
    // An empty-trash count that has to enumerate (no "trash::item-count" attribute) stops at this many entries.
    static constexpr int kMaxCounted = 200000;

    // What one item looks like to the box. `valid` is false when the properties could not be read in time (the box then names it by its path).
    struct Facts {
        bool valid = false;
        bool isDir = false;
        QString name;
        quint64 size = 0;
        qint64 modified = 0, created = 0;   // seconds since the epoch, 0 = unknown
        QString originalPath;               // "trash::orig-path" of an item of the Recycle Bin
        QIcon icon;
    };
    // Pure description of a box (no widget): what the tests and the captures check. `count` = how many items the box is about.
    struct Plan {
        bool uncertain = false;             // permanent deletion asked because the Recycle Bin could not be verified (TrashSupport::Unknown)
        QString title, text;
        QStringList dataLines;              // empty for several items
        IconKind icon = IconKind::RecycleBin;
        bool thumbnail = false;
        int count = 1;
        Facts facts;
        // The properties of the item had not come back when the box was prepared: the box reserves the room of `reserveLines` data rows and of the
        // thumbnail (so what arrives later changes nothing of its size) -- see LateSource.
        int reserveLines = 0;
        bool reserveThumb = false;
    };
    // count == 1 uses `single` (file or folder box, with the original location of an item that comes from the Recycle Bin); count > 1 is the
    // "Vários Arquivos" box; count < 0 (unknown) is the generic empty-the-Recycle Bin text.
    // `uncertain` (permanent kinds, count >= 1): the question is \"could not verify that it can go to the Lixeira; delete it permanently?\".
    static Plan plan(Kind kind, int count, const Facts& single, bool uncertain = false);

    static Facts factsOf(const Fm::FilePath& path, int budgetMs = kQueryBudgetMs);
    // Items of the Recycle Bin (trash:///): the count ("trash::item-count", else counted up to kMaxCounted) and, when exactly one, its facts.
    static int trashItemCount(const Fm::FilePath& trashRoot, Facts* only, int budgetMs = kQueryBudgetMs);
    static QPixmap iconPixmap(IconKind kind, qreal dpr);   // 37 x 39 logical px, the slot of the measured box

    // What the box shows can arrive AFTER it is on screen (the worker that reads the item took longer than kInteractiveBudgetMs): the source is
    // polled every kLatePollMs while the box is open and answers Wait (not yet), Ready (`*plan` is the complete description: the box is filled
    // IN PLACE -- no rebuild, so focus, default button, input shield and window size stay) or Gone (nothing will come: the box stays as it is).
    // M5 of the review of wave 13; see message-boxes.md section 11.9.
    enum class Late { Wait, Ready, Gone };
    using LateSource = std::function<Late(Plan*)>;
    static constexpr int kLatePollMs = 40;
    // The question. true only for "Sim". One prompt at a time: a second call while one is open (or being prepared) answers false.
    static bool ask(const Plan& plan, QWidget* owner, LateSource late = {});

    // Can every item go to the Recycle Bin? Read from GIO (ACCESS_CAN_TRASH of the item itself, links not followed; a removable medium too when
    // libfm is configured not to trash there) by a worker the GUI waits for at most `budgetMs`. No = at least one item cannot (libfm would then
    // ask by itself, after the fact, with its own box); Unknown = the answer could not be had in time / the item could not be read.
    enum class TrashSupport { Yes, No, Unknown };
    static TrashSupport trashSupport(const Fm::FilePathList& paths, int budgetMs = kQueryBudgetMs);

    // Same contract as Fm::FileOperation::trashFiles / deleteFiles, minus libfm's own prompt: with prompt == false the operation starts at
    // once, with prompt == true the box decides. nullptr when the user said No (libfm was not called) or nothing was selected.
    // trashFiles NEVER hands libfm an item that cannot go to the Recycle Bin (libfm would ask "delete them instead?" itself, in English, with Yes as
    // the default and no shield): when trashSupport() says No -- or Unknown (the answer did not come in kInteractiveBudgetMs: a hung mount, a
    // query that failed) -- the app's own box asks to delete PERMANENTLY (always, whatever `prompt` and ConfirmDelete say: the user asked for the
    // Recycle Bin, not for this; No is the default, the shield is on; for Unknown the text says that the Recycle Bin could not be verified) and only a
    // Yes runs deleteFiles(prompt = false) on ALL the items. The wait for the answer never freezes the window (see kInteractiveBudgetMs).
    static Fm::FileOperation* trashFiles(Fm::FilePathList paths, bool prompt, QWidget* parent = nullptr);
    static Fm::FileOperation* deleteFiles(Fm::FilePathList paths, bool prompt, QWidget* parent = nullptr);
    // The Delete command of every surface that has no key state of its own (context menus, the desktop): the Recycle Bin when UseTrash is on and the
    // items are not already in it, else the permanent deletion; `permanent` (Shift) forces the second. Questions per the settings, as above.
    static Fm::FileOperation* deleteSelection(Fm::FilePathList paths, bool permanent, QWidget* parent = nullptr);
    // The menus of the views and of the side pane are libfm's: take the delete action (and the "Empty Trash" entry of the folder menu of the
    // Recycle Bin) away from libfm's own handler, which asks in English with no shield, and give them to the functions above.
    static void interceptFileMenu(Fm::FileMenu* menu, QWidget* owner);
    static void interceptFolderMenu(Fm::FolderMenu* menu, const Fm::FilePath& folder, QWidget* owner);
    // "Esvaziar Lixeira": always asks (1 item: the file box with its original location; N: "estes N itens"), then deletes the whole root.
    static Fm::FileOperation* emptyTrash(const Fm::FilePath& trashRoot, QWidget* owner = nullptr);

    // "Este arquivo é muito grande para a Lixeira. Deseja excluí-lo permanentemente?" (measured in M-B). GIO has no size limit to ask about in
    // advance, so the app REACTS: the progress window of a Recycle Bin operation (ExplorerTransferDialog::error) calls this when the trash job
    // reports G_IO_ERROR_NO_SPACE (no room / quota in the trash location) for an item. Same box as the other deletions: No is the default
    // (Yes with ConfirmDeleteYesDefault), Esc / X / Alt+F4 answer No, the 400 ms shield is on. true only for Yes; nothing is deleted here.
    static bool isTooLargeForTrash(const GError* error);
    static bool askTooLargeForTrash(const Fm::FilePath& item, QWidget* owner);
    // Deletes `*items` permanently (deleteFiles, prompt = false: the user already said Yes, in the box above) when `op` has finished WITHOUT being
    // cancelled (items->cancelled() or op->isCancelled(): nothing is deleted). Each item is deleted only if it is still the same file the user saw
    // (identityOf at the Yes == identityOf now); a changed one is not deleted and the user is told (an app box). The libfm job is never asked to
    // delete anything before that Yes.
    static void deleteAfterOperation(Fm::FileOperation* op, std::shared_ptr<DeferredDeletes> items, QWidget* parent);
    // (device, inode, mtime in ns, type) of the item itself, links not followed (statx).
    static ItemIdentity identityOf(const Fm::FilePath& item);

    // Tests and captures only.
    using OperationHook = std::function<void(Kind, const Fm::FilePathList&)>;
    static void setOperationHook(OperationHook hook);              // replaces the libfm call (receives what would be run)
    // Replaces the GIO answer "can this item be trashed?" (a file system without a Recycle Bin, simulated).
    using CanTrashHook = std::function<bool(const Fm::FilePath&)>;
    static void setCanTrashHook(CanTrashHook hook);
    // Runs at the start of every worker (in the worker thread): the test of a hung mount makes it sleep. Copied into each job when it is created.
    using ProbeHook = std::function<void()>;
    static void setProbeHook(ProbeHook hook);
    static void setAppearance(ExplorerMessageBoxSpec::Appearance appearance);   // FollowApp by default
    // The box as the user would see it (not shown): for the captures.
    static void configure(ExplorerMessageBox& box, const Plan& plan, qreal dpr);
};

}  // namespace PCManFM
