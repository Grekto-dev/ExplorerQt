// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Context-menu customisation: the data MODEL. No widgets, no libfm, no process launching (docs/fidelity/context-menu-customization.md).
//   * Config / Entry: a tree per menu surface (items = files, folders, drives; background = empty area of a folder).
//     Built-in entries (the menu the application always had) are identified by a stable id and can only be REORDERED; custom entries,
//     submenus and separators are the user's.
//   * parseJson / toJson: versioned (schemaVersion), strict, size/depth/count limited, errors reported by JSON pointer. Nothing is executed.
//   * normalize: the one place that guarantees "no built-in entry is ever missing" (re-inserts the absent ones at their factory place).
//   * matches / plan: which custom entries show up for a given selection, and in which order (pure; the QMenu glue is explorermenuengine).
//   * buildInvocation: command + selection -> program and ARGUMENT LIST (never a shell line).
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace PCManFM {
namespace ExplorerMenuConfig {

inline constexpr int kSchemaVersion = 1;
inline constexpr int kMaxSubmenuDepth = 3;       // submenus inside submenus: a submenu at the root is level 1
inline constexpr int kMaxEntries = 500;          // every node of every surface
inline constexpr qint64 kMaxFileBytes = 1 << 20; // 1 MiB
inline constexpr int kMaxLabel = 128;
inline constexpr int kMaxIcon = 128;
inline constexpr int kMaxId = 64;
inline constexpr int kMaxArgs = 64;
inline constexpr int kMaxArgLength = 4096;
inline constexpr int kMaxPatterns = 64;
inline constexpr int kMaxPatternLength = 64;      // a name glob
inline constexpr int kMaxMimePatternLength = 128; // a MIME glob (type/subtype); real types reach ~75 characters
inline constexpr qint64 kGlobBaseSteps = 2000000; // work (comparison steps) one menu may spend on globs: this + kGlobStepsPerItem x items; then the entry is hidden
inline constexpr qint64 kGlobStepsPerItem = 8000;
inline constexpr int kMaxGlobStars = 4;          // '*' in one pattern (each one multiplies the work of a comparison)
inline constexpr int kMaxGlobQuestions = 16;
inline constexpr int kMaxGlobClasses = 8;
inline constexpr int kMaxSelectionBound = 100000;
inline constexpr int kMaxItemsForCustomEntries = 5000;   // a selection larger than this gets the standard menu (in the configured order) without custom entries

enum class Surface { Item, Background };
enum class Kind { Builtin, Custom, Submenu, Separator };
// What a menu is opened on. A selection of several items of different kinds belongs to every kind it holds.
enum class TargetType { File, Folder, Drive, Background };

QString surfaceId(Surface s);                     // "item" / "background"
bool surfaceFromId(const QString& id, Surface* out);
QString kindId(Kind k);                           // "builtin" / "custom" / "submenu" / "separator"
QString targetTypeId(TargetType t);               // "file" / "folder" / "drive" / "background"
bool targetTypeFromId(const QString& id, TargetType* out);

struct Command {
    QString program;            // argv[0] (or, with useShell, the shell script text)
    QStringList args;           // one argv element each; placeholders below
    QString workDir;            // empty = the folder being shown
    bool inTerminal = false;
    bool wait = false;          // keep the process attached and report a failure (otherwise detached)
    bool useShell = false;      // DANGEROUS and off by default: /bin/sh -c <program> sh <args...> (args are positional parameters, never interpolated)
};

struct Filter {
    QStringList types;          // empty = every kind valid for the surface
    QStringList include;        // name globs (*.png) or MIME globs (image/*); empty = no restriction; EVERY selected item must match one
    QStringList exclude;        // same syntax; ANY selected item matching one hides the entry
    int minSelected = 0;        // 0 = no minimum
    int maxSelected = 0;        // 0 = no maximum
    bool classic = true;        // shows in the classic (Windows 10 style) menu
    bool modern = true;         // shows in the Windows 11 style menu
};

struct Entry {
    QString id;                 // stable, unique inside a surface: [A-Za-z0-9._:-]{1,64}
    Kind kind = Kind::Custom;
    QString label;              // custom / submenu; '&' marks the accelerator like any Qt label
    QString icon;               // icon THEME name, optional
    bool enabled = true;        // custom / submenu: false keeps it in the list but never shows it
    bool onlyCompatible = true; // built-in "editor" only: show it only when every selected file is text (isTextEditableMime); false = on every
                                // file, as before the option existed. JSON key "onlyCompatibleFiles", written only when false (absent = true)
    Command command;            // custom
    Filter filter;              // custom / submenu
    QList<Entry> children;      // submenu
};

struct Config {
    int schemaVersion = kSchemaVersion;
    QList<Entry> item;
    QList<Entry> background;
    QList<Entry>& layout(Surface s) { return s == Surface::Item ? item : background; }
    const QList<Entry>& layout(Surface s) const { return s == Surface::Item ? item : background; }
};

bool operator==(const Command& a, const Command& b);
bool operator==(const Filter& a, const Filter& b);
bool operator==(const Entry& a, const Entry& b);
bool operator==(const Config& a, const Config& b);
inline bool operator!=(const Config& a, const Config& b) { return !(a == b); }

// ---- factory catalogue -----------------------------------------------------------------------------------------------------------
// Targets a built-in entry can appear for (bit mask of 1 << TargetType).
constexpr unsigned typeBit(TargetType t) { return 1u << int(t); }
struct BuiltinInfo {
    const char* id;
    const char* label;          // pt-BR source (QT_TRANSLATE_NOOP, context PCManFM::ExplorerMenuEditor; translate() it to show it)
    Surface surface;
    unsigned types;             // targets where it can appear (used by the preview; the real menu decides what is applicable)
};
const QList<BuiltinInfo>& builtinCatalog();
const BuiltinInfo* builtinInfo(Surface surface, const QString& id);
inline constexpr const char* kExtrasId = "extras";   // the group of everything the system adds that has no own entry (archiver, plugins...)
inline constexpr const char* kSeparatorMarker = "-"; // in a base order (see plan)
QList<Entry> defaultLayout(Surface s);               // factory order, separators "sep.f<N>"
Config defaultConfig();
bool isFactorySeparatorId(const QString& id);
// Does the configuration change the menu of this surface at all? False for exactly the factory layout (no custom entry, no user separator, factory
// order): then nothing has to be computed about the selection. True otherwise.
bool changesMenu(const Config& c, Surface s);
// "Editar no editor de texto" (built-in "editor" of the item menu): is the option "only on compatible files" on? True when the entry is absent too.
inline constexpr const char* kEditorId = "editor";
bool editorOnlyCompatible(const Config& c);
void setEditorOnlyCompatible(Config* c, bool on);
// A file of this MIME type is worth opening in a text editor: the type is text/plain or inherits from it (source code, scripts, JSON, XML and
// +xml types such as SVG, YAML, TOML, .desktop, subtitles, logs, CSV, HTML...), or it is an empty file (application/x-zerosize: an empty .txt
// is typed that way by GIO). Not: images, audio, video, PDF, office documents, archives, executables, application/octet-stream. Decided only
// from the type the file information already carries (no read, no stat).
bool isTextEditableMime(const char* mime);
// Does any entry of this surface filter by MIME type (a pattern with '/')? Only then does the selection need its MIME types.
bool filtersByMime(const Config& c, Surface s);
// True when the sequence of built-in entries and factory separators at the ROOT equals the factory one (custom entries and the user's own
// separators do not count). Then the menu keeps the arrangement it already has and the custom entries are only inserted.
bool isFactoryOrder(const QList<Entry>& layout, Surface s);

// ---- ids -------------------------------------------------------------------------------------------------------------------------
QString newCustomId();                               // "custom.<12 hex>", unlikely to collide
QString newSeparatorId();                            // "sep.u<12 hex>"
bool isValidId(const QString& id);

// ---- validation / parse / serialise ----------------------------------------------------------------------------------------------
struct Problem { QString pointer; QString message; };   // pointer: RFC 6901 JSON pointer into the document ("/menus/item/3/command/args/1")
QString describe(const Problem& p);                  // "/menus/item/3: message"
// Checks one entry (and its children) by itself: labels, command, placeholders, filter, depth. Does not know the catalogue.
QList<Problem> validateEntry(const Entry& e, Surface s, const QString& pointer, int depth = 0);
// Whole config: every entry, built-ins against the catalogue, unique ids, limits.
QList<Problem> validate(const Config& c);

struct ParseResult {
    Config config;
    QList<Problem> errors;      // any error = nothing may be used
    QList<Problem> warnings;
    int fileVersion = 0;
    bool migrated = false;
    bool ok() const { return errors.isEmpty(); }
};
// strict; migrates older versions; rejects future ones; NEVER executes anything. `lenient` is for the file the application itself stored (not for an
// import the user is looking at): an entry that fails validation is DISABLED with a warning that names it and says why (the rest of the file and every
// standard item stay); only what cannot be tied to one entry (not JSON, wrong structure, too many entries) still refuses the whole document.
ParseResult parseJson(const QByteArray& json, bool lenient = false);
enum class ExportScope { All, CustomOnly };
QByteArray toJson(const Config& c, ExportScope scope = ExportScope::All);

// Guarantees the invariant: every catalogue entry is present exactly once, at the root. Missing ones go back to their factory position
// (right after the nearest preceding factory entry that is present); duplicates, nested and unknown built-ins are dropped; duplicate
// custom ids are renewed. Returns what it did (pt-BR messages).
QStringList normalize(Config* c);
// Import. Merge: the imported custom entries/submenus are appended to the current menu (ids renewed on collision); the order of the
// built-in entries stays. Replace: the document wins, normalised.
enum class ImportMode { Merge, Replace };
Config importInto(const Config& current, const Config& imported, ImportMode mode, QStringList* notes = nullptr);

// What an import would run: for the confirmation dialog.
struct CommandInfo {
    QString pointer;
    QString label;
    QString commandLine;        // for display only (arguments are quoted/escaped); never executed from this string
    bool shell = false;         // runs a shell/interpreter script: shell:true, OR an interpreter given inline code (sh -c, python -c, perl -e, node -e...)
    bool interpreter = false;   // the second case alone (the program is not marked "shell" in the file but behaves like one)
    bool terminal = false;
    Command command;            // everything the review panel shows IN FULL (nothing is elided)
    Filter filter;
};
// True when `program args...` hands a piece of code to an interpreter (best effort: sh/bash/zsh/... -c, python -c, perl -e, ruby -e, node -e, php -r,
// lua -e, also behind env/sudo/nohup/timeout...). A heuristic for the warning only; the command itself is always shown in full.
bool runsInlineCode(const QString& program, const QStringList& args);
QList<CommandInfo> commandList(const Config& c);
int countEntries(const QList<Entry>& entries);       // every node, children included
int countCustom(const Config& c);

// ---- commands --------------------------------------------------------------------------------------------------------------------
// Placeholders (each expands to separate ARGUMENTS, never to shell text):
//   %f path of the first item     %F paths of all items (whole argument only)   %d the folder being shown
//   %n name of the first item     %N names of all items (whole argument only)   %p parent of the first item
//   %u URL of the first item      %U URLs of all items (whole argument only)    %% a literal %
// For the background menu "the item" is the folder itself.
QString placeholderHelp();
// Empty = valid; otherwise the reason (pt-BR).
QString checkCommand(const Command& c);
QString commandLineForDisplay(const Command& c);

// ---- what the menu is opened on --------------------------------------------------------------------------------------------------
struct Item {
    QString name;               // base name
    QString path;               // absolute local path (empty for a non-local item)
    QString url;                // file:// URL or the item's URI
    TargetType type = TargetType::File;
    QStringList mimes;          // the MIME type and its ancestors ("image/png", "image/*" is a pattern, not an entry)
    bool lossy = false;         // the real name is not valid UTF-8: path/name/url are NOT faithful and must not be passed on
};
struct Context {
    Surface surface = Surface::Item;
    QList<Item> items;          // selection (background: the folder)
    QString folder;             // the folder being shown
    bool classic = true;
    int count() const { return surface == Surface::Background ? 0 : int(items.size()); }
    // Glob work left for THIS menu (a plan() asks every entry; the whole menu shares one budget). -1 = not started; set by the first match.
    mutable qint64 globStepsLeft = -1;
    mutable bool globBudgetExhausted = false;   // true: some entry was hidden because its filter would have cost more than the budget
};
// Custom entry or submenu: does the filter accept this context? (Built-in entries are not filtered.)
bool matches(const Entry& e, const Context& ctx);
bool matchesPattern(const QString& pattern, const Item& item);
QString validatePattern(const QString& pattern);     // empty = fine

struct Invocation {
    QString program;
    QStringList args;
    QString workDir;
    bool wait = false;
    bool inTerminal = false;
    bool shell = false;
    QString error;              // non-empty: do NOT run
};
// Expands the command for the context. The result is a program plus an argument list; with useShell the program is /bin/sh and the
// script text is the first argument after -c (positional parameters carry the expanded arguments).
Invocation buildInvocation(const Command& c, const Context& ctx);
// Runs `inv` inside the terminal emulator named by `terminalSetting` (the application's terminal command); `error` on failure.
Invocation wrapInTerminal(const Invocation& inv, const QString& terminalSetting);

// ---- plan: the order of a menu ---------------------------------------------------------------------------------------------------
struct PlanNode {
    enum class Type { Builtin, Extras, Separator, Custom, Submenu } type = Type::Separator;
    QString id;                 // built-in id / entry id
    Entry entry;                // Custom / Submenu
    QList<PlanNode> children;   // Submenu
};
// `base` is the arrangement the menu already has (ids of the built-in entries present, kExtrasId, kSeparatorMarker). The result keeps
// every base built-in entry exactly once. With the factory order the base arrangement is kept and custom entries are inserted after the
// nearest preceding built-in entry; with a user order the layout wins. Separators are collapsed (none first/last/doubled).
QList<PlanNode> plan(const Config& c, const Context& ctx, const QStringList& base, QStringList* warnings = nullptr);

}  // namespace ExplorerMenuConfig
}  // namespace PCManFM
