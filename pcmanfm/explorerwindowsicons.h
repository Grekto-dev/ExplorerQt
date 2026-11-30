// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The optional "Windows" icon theme (docs/fidelity/icon-themes.md).
//
// NO Windows icon is part of this program: not in the repository, not in a resource, not in a package. The theme exists only after the
// user accepted the disclaimer popup, and then ONLY the ~40 files this table names are downloaded from a pinned commit of a third-party
// repository, each checked against a sha256 compiled in (pcmanfm/data/windows-icons-manifest.json), into the user's own data
// directory. This module is the part that needs no network: the manifest, the cache directory (verification, removal), the ICO
// reader and the freedesktop theme generated from the verified files (so the file views, which resolve theme names, follow too).
#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PCManFM {
namespace WindowsIcons {

struct FileEntry {
    QString path;          // "Icons/folders/folder.ico" (relative to the repository root)
    QString sha256;        // lower-case hex
    qint64 size = 0;
};

struct Manifest {
    QString repository;    // "https://github.com/HaydenReeve/WindowsIcons" (shown in the disclaimer)
    QString commit;        // 40 hex digits
    QString scheme;        // "https"
    QString host;          // "raw.githubusercontent.com"
    int port = -1;
    QString basePath;      // "/HaydenReeve/WindowsIcons/<commit>/"
    qint64 maxFileBytes = 512 * 1024;
    qint64 maxTotalBytes = 8 * 1024 * 1024;
    QVector<FileEntry> files;
    QHash<QString, QString> roles;     // role name or freedesktop alias -> file path
    QStringList roleNames;             // canonical role names, in file order
    bool valid() const { return !files.isEmpty() && !commit.isEmpty(); }
    const FileEntry* file(const QString& path) const;
    // The URL of one file: scheme://host[:port]<basePath><percent-encoded path>.
    QString urlFor(const QString& path) const;
    // The files of the manifest that back `name` (a role or an alias): the file path or an empty string.
    QString fileFor(const QString& name) const { return roles.value(name); }
};

// The only host the production manifest may name. A manifest that names another one is refused (and with it any download).
constexpr const char* kAllowedHost = "raw.githubusercontent.com";

// Parses and validates a manifest (hex lengths, safe relative paths, limits, host in the allow list unless the test hook is compiled
// in). Returns an invalid Manifest and sets *error on failure.
Manifest parseManifest(const QByteArray& json, QString* error = nullptr);
// The compiled-in manifest (resource :/data/windows-icons-manifest.json), or the test override.
const Manifest& manifest();

// ICO container check run on every file BEFORE it is written and again when the cache is loaded: header, directory, frame bounds.
bool validIco(const QByteArray& data, QString* why = nullptr);
QString sha256Hex(const QByteArray& data);

// ---- the cache directory: <AppDataLocation>/icons-windows (0700), regular files only, nothing is executed or followed ------------
QString cacheRoot();
QString icoDir();             // <root>/ico
QString themeRoot();          // <root>/theme   (a freedesktop theme search path)
QString themeName();          // "win11-windows"
QString icoFileName(const QString& path);   // "Icons/folders/folder.ico" -> "folders__folder.ico"
// Verifies the WHOLE cache against the manifest (root is a real directory of the user without group/other access, every file is a
// regular file, exactly the manifest's size, a valid ICO, the pinned sha256). Does not modify anything.
enum class CacheState { Absent, Valid, Invalid };
CacheState cacheState(QString* why = nullptr);
// ---- w28 (B5): load() skips re-hashing the ICO files when a stamp of an earlier full verification still matches every file's identity
// (device, inode, size, mtime AND ctime, same manifest, same root); anything else is verified in full again. cacheState() always verifies in full.
int fullVerificationCountForTests();     // how many complete verifications ran in this process
bool lastLoadUsedStampForTests();        // did the last load() trust the stamp
QString stampPathForTests();
// Deletes the cache (the directory with everything below it, no symlink is followed). True when nothing is left.
bool removeCache();
// Moves a fully staged directory into place (verified by the caller) and generates the theme inside it. Replaces an existing cache
// atomically enough: old -> .old, new -> root, .old removed. False (and the stage deleted) on any error.
bool installStagedCache(const QString& stageDir, QString* why = nullptr);
// Deletes a staging directory (no link is followed).
void discardStage(const QString& stageDir);
// True when the manifest names exactly the endpoint the app may talk to: https + raw.githubusercontent.com (+ in a test-hook build a
// loopback http server).
bool endpointAllowed(const Manifest& manifest);
// A fresh private staging directory next to the cache root (0700); empty on failure.
QString makeStageDir();
// Writes data to <dir>/<flat name> through a temporary file + rename. The directory must be a stage made by makeStageDir().
bool writeStagedFile(const QString& stageDir, const FileEntry& entry, const QByteArray& data, QString* why = nullptr);

// ---- loading ------------------------------------------------------------------------------------------------------------------
// Verifies the cache and makes it the source of the Windows roles (frames are decoded lazily). On failure the cache is deleted when
// `deleteIfInvalid`, loaded() stays false and *why tells the reason.
bool load(QString* why = nullptr, bool deleteIfInvalid = true);
// The same check for a process that only LOOKS (the `--file-dialog` of another application's request): verifies in full when the stamp does not
// match, but never deletes, renews the stamp, regenerates the theme or writes anything; an invalid / absent cache or a stale generated theme = false.
bool loadReadOnly(QString* why = nullptr);
void unload();
bool loaded();
// Role/alias -> the decoded frames of its ICO ({} when not loaded or without equivalent). Sizes are the real frame sizes.
bool hasRole(const QString& name);
QVector<QImage> frames(const QString& name);
// The frame of the role that serves a square device-pixel box: the smallest one that is not smaller, else the largest; scaled
// smoothly to the box when it does not match exactly. Null when there is nothing.
QImage bestFrame(const QString& name, int pixelSide);

// ---- test hooks: only in a build with EXPLORER_TEST_HOOKS --------------------------------------------------------------------
#ifdef EXPLORER_TEST_HOOKS
// Replaces the manifest (own host/port/scheme allowed: a loopback HTTP server) and optionally the cache root. The sha256 of every file
// is STILL verified. Call with an invalid Manifest to go back to the compiled-in one.
void setManifestForTest(const Manifest& manifest);
void setCacheRootForTest(const QString& root);
#endif

}   // namespace WindowsIcons
}   // namespace PCManFM
