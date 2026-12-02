// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Pure conversions of the ExplorerQt portal backend (QtCore + the D-Bus value types; no connection, no process): portal options -> argv of
// `explorerqt --file-dialog` and CLI result -> `uris`. See docs/fidelity/file-dialog-portal.md.
#include <QByteArray>
#include <QDBusArgument>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace PortalConvert {

// D-Bus `(us)`: kind 0 = glob, 1 = MIME type.
struct FilterSpec {
    uint kind = 0;
    QString value;
    bool operator==(const FilterSpec& o) const { return kind == o.kind && value == o.value; }
};
// D-Bus `(sa(us))`
struct Filter {
    QString name;
    QList<FilterSpec> specs;
    bool operator==(const Filter& o) const { return name == o.name && specs == o.specs; }
};
void registerDBusTypes();

enum class Kind { Open, Save, SaveFiles };

// What the portal asked for, after validation/limits (a hostile app can send anything the signature allows).
struct Options {
    Kind kind = Kind::Open;
    QString title;
    QString acceptLabel;
    bool multiple = false;
    bool directory = false;
    bool hasChoices = false;       // any `choices` entry: the dialog cannot show them (phase 1) -> delegate
    QString currentName;           // valid single path component or empty
    QString currentFolder;         // absolute path or empty
    QString currentFile;           // absolute path or empty (SaveFile)
    QList<Filter> filters;
    Filter currentFilter;
    bool hasCurrentFilter = false;
    qulonglong parentXid = 0;      // from `x11:<hex>`; 0 when none / not X11
    QStringList saveFilesNames;    // SaveFiles `files`, validated components
};

Options parseOptions(Kind kind, const QString& parentWindow, const QString& title, const QVariantMap& options);

// One entry of the CLI `--filter` string and the portal filter it came from (to map `filter` of the answer back).
struct CliFilter {
    Filter source;
    QString label;     // "Name (*.a *.b)"
};
QList<CliFilter> toCliFilters(const QList<Filter>& filters);
QString joinCliFilters(const QList<CliFilter>& filters);   // joined with ";;"

// argv (without the program) for `--file-dialog`. `passParent`: add `--parent-xid N` (only when the CLI accepts it, see kPassParentWindow).
// `profile`: the profile of the app the user turned the option on from (ExplorerPortalOptIn::recordedProfile). A valid name goes in front,
// `--profile NAME --file-dialog ...`, where the CLI looks for it (settings.conf: icon theme, light/dark, language); anything else adds nothing.
// `rememberKey`: the key of the dialog's memory (size, pane and column widths): the sanitized app id of the asking application, see rememberKeyFor().
// A key that the CLI would refuse is not passed (the dialog then remembers nothing); an empty one adds nothing.
QStringList buildArguments(const Options& o, const QList<CliFilter>& cliFilters, bool passParent, const QString& profile = QString(),
                           const QString& rememberKey = QString());

// The memory key of a request: the `app_id` the portal sends with OpenFile / SaveFile (a Flatpak id such as com.google.Chrome; empty for host applications),
// when it is a plain reverse-DNS-like name (letters, digits, '.', '_', '-'; 1..80; starts with a letter or digit), else "portal". Never anything that
// could be a path, an option, a space or a control character.
QString rememberKeyFor(const QString& appId);

// The CLI's `--json` output -> paths. ok=false for anything malformed or unsafe (relative, NUL, U+FFFD / unpaired surrogate, too long/many).
struct CliResult {
    bool ok = false;
    bool accepted = false;
    QStringList files;
    QString filter;
    QString error;     // short reason for the log (never a path)
};
CliResult parseCliOutput(const QByteArray& json, bool multiple);

// `file://` + percent-encoding of every byte except [A-Za-z0-9-._~/]; empty when the path is not safe to hand out.
QString fileUri(const QString& path);
bool isSafePath(const QString& path);
bool isSafeComponent(const QString& name);   // one file name: no '/', NUL, "." / ".." ; <= 255 bytes UTF-8; no control characters

// The portal-side value of the answer's `current_filter` for the CLI's `filter`; false when it matches none of ours.
bool matchFilter(const QList<CliFilter>& filters, const QString& cliFilter, Filter* out);

}  // namespace PortalConvert

Q_DECLARE_METATYPE(PortalConvert::FilterSpec)
Q_DECLARE_METATYPE(QList<PortalConvert::FilterSpec>)
Q_DECLARE_METATYPE(PortalConvert::Filter)
Q_DECLARE_METATYPE(QList<PortalConvert::Filter>)

QDBusArgument& operator<<(QDBusArgument& a, const PortalConvert::FilterSpec& s);
const QDBusArgument& operator>>(const QDBusArgument& a, PortalConvert::FilterSpec& s);
QDBusArgument& operator<<(QDBusArgument& a, const PortalConvert::Filter& f);
const QDBusArgument& operator>>(const QDBusArgument& a, PortalConvert::Filter& f);
