// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorermenurules.h"

#include <QHash>
#include <algorithm>
#include <initializer_list>
#include <gio/gio.h>

namespace PCManFM {
namespace ExplorerMenuRules {
namespace {

// One line per (place, kind). "|" = next group; a row ending in "*" only shows with Shift + right click: they are functions of this application that
// the Windows menu of that target does not have (Windows keeps its own extra rows behind Shift too).
struct Rule { Place place; Kind kind; const char* modern; const char* classic; };

// "location" is "Abrir local do arquivo": of a search result / recent file in its own group near the end of the classic menu, of a link ("target...")
// right after Open. In the modern list both sit in the same place.
#define CLASSIC_TAIL " | copyPath | extras | sendTo | cut copy | shortcut delete rename | location | properties"
#define CLASSIC_FOLDER_TAIL " | copyPath | extras | sendTo create* | cut copy paste | shortcut delete rename | location | properties"
#define CLASSIC_HOME_TAIL " | copyPath | extras | sendTo | copy | shortcut rename | location | properties"   // rename: a library tile only (its shown name)
#define MODERN_LOCATION " targetLocation location"
#define MODERN_TAIL " compress copyPath properties | editor terminal | more"

constexpr Rule kRules[] = {
    {Place::Folder, Kind::File, "open openWith sendTo" MODERN_LOCATION " favorite" MODERN_TAIL, "open targetLocation editor favorite openWith" CLASSIC_TAIL},
    {Place::Folder, Kind::Unassociated, "openWithDefault sendTo" MODERN_LOCATION " favorite" MODERN_TAIL, "openWithDefault targetLocation editor favorite" CLASSIC_TAIL},
    {Place::Folder, Kind::Files, "open sendTo favorite" MODERN_TAIL, "open editor favorite" CLASSIC_TAIL},
    {Place::Folder, Kind::Picture, "open openWith sendTo wallpaper rotateRight rotateLeft" MODERN_LOCATION " favorite" MODERN_TAIL,
                                   "open targetLocation wallpaper editor favorite | rotateRight rotateLeft | openWith" CLASSIC_TAIL},
    {Place::Folder, Kind::Pictures, "open sendTo wallpaper rotateRight rotateLeft favorite" MODERN_TAIL, "open wallpaper editor favorite | rotateRight rotateLeft" CLASSIC_TAIL},
    {Place::Folder, Kind::Archive, "open openWith sendTo extractTo" MODERN_LOCATION " favorite" MODERN_TAIL,
                                   "open targetLocation favorite | extractTo extractHere openWith" CLASSIC_TAIL},
    {Place::Folder, Kind::DiskImage, "open mount | openWith sendTo" MODERN_LOCATION " favorite" MODERN_TAIL, "open mount targetLocation favorite openWith" CLASSIC_TAIL},
    // (on purpose not as measured: Windows has no Open with on a program; here it is how a .exe gets its Wine and a program its sandbox or debugger)
    {Place::Folder, Kind::Program, "open openWith sendTo" MODERN_LOCATION " favorite" MODERN_TAIL, "open openWith targetLocation favorite" CLASSIC_TAIL},
    {Place::Folder, Kind::Font, "open openWith sendTo" MODERN_LOCATION " favorite" MODERN_TAIL, "open targetLocation favorite installFont openWith" CLASSIC_TAIL},
    {Place::Folder, Kind::Folder, "open newTab newWindow location pin" MODERN_TAIL, "open newTab newWindow pin terminal openWith*" CLASSIC_FOLDER_TAIL},
    {Place::Folder, Kind::Folders, "open newWindow pin" MODERN_TAIL, "open newWindow pin terminal openWith*" CLASSIC_FOLDER_TAIL},
    {Place::Folder, Kind::FolderLink, "open newTab newWindow" MODERN_LOCATION " pin compress copyPath properties | more",
                                      "open targetLocation newTab newWindow pin terminal openWith*" CLASSIC_FOLDER_TAIL},
    {Place::Folder, Kind::Mixed, "open newWindow pin" MODERN_TAIL, "open newWindow pin editor terminal" CLASSIC_TAIL},
    {Place::Folder, Kind::Background, "view sort | undo redo create properties | terminal | more",
                                      "view sort refresh | paste undo redo terminal | selectAll* showHidden* | extras | create | properties"},
    {Place::Search, Kind::Background, "view sort | undo redo | more", "view sort refresh | paste undo redo | selectAll* showHidden*"},
    {Place::Trash, Kind::TrashItem, "restore properties | more", "restore | cut | delete | extras | properties"},
    {Place::Trash, Kind::Background, "view sort | extras undo redo properties | terminal | more",
                                     "view sort refresh | paste undo redo extras | terminal | selectAll* showHidden* | properties"},
    {Place::Network, Kind::Folder, "open newTab newWindow pin properties | terminal | more", "open newTab newWindow pin terminal | extras | copy | shortcut | properties"},
    {Place::Network, Kind::Folders, "open newWindow pin properties | terminal | more", "open newWindow pin terminal | extras | copy | shortcut | properties"},
    {Place::Network, Kind::Background, "view sort | more", "view sort refresh | paste | selectAll* showHidden* | extras"},
    {Place::Computer, Kind::Background, "view sort group | addNetwork | more", "view sort group refresh | paste | addNetwork"},
    {Place::Home, Kind::Folder, "open newTab newWindow pin remove" MODERN_TAIL, "open newTab newWindow pin remove terminal" CLASSIC_HOME_TAIL},
    {Place::Home, Kind::Folders, "open newWindow pin" MODERN_TAIL, "open newWindow pin terminal" CLASSIC_HOME_TAIL},
    {Place::Home, Kind::File, "open openWith sendTo location remove favorite" MODERN_TAIL, "open editor favorite remove openWith" CLASSIC_HOME_TAIL},
    {Place::Home, Kind::Unassociated, "openWithDefault sendTo location remove favorite" MODERN_TAIL, "openWithDefault editor favorite remove" CLASSIC_HOME_TAIL},
    {Place::Home, Kind::Files, "open sendTo remove favorite" MODERN_TAIL, "open editor favorite remove" CLASSIC_HOME_TAIL},
    {Place::Home, Kind::Mixed, "open" MODERN_TAIL, "open" CLASSIC_HOME_TAIL},
    {Place::Home, Kind::Background, "view sort group | more", "view sort group refresh | paste"},
};

const Rule* find(Place place, Kind kind) {
    for(const Rule& r : kRules) if(r.place == place && r.kind == kind) return &r;
    return nullptr;
}

// A (place, kind) without a line of its own: on the Home page every file has the rows of a file (only text files were measured there); anywhere
// else the rows of a common folder.
const Rule& ruleOf(Place place, Kind kind) {
    if(const Rule* r = find(place, kind)) return *r;
    if(place == Place::Home) return *find(place, kind == Kind::Pictures ? Kind::Files : Kind::File);
    if(const Rule* r = find(Place::Folder, kind)) return *r;
    return kRules[0];
}

QList<QStringList> parse(const char* line, bool extended) {
    QList<QStringList> groups;
    for(const QString& group : QString::fromLatin1(line).split(QLatin1Char('|'))) {
        QStringList names;
        for(QString name : group.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            if(name.endsWith(QLatin1Char('*'))) { if(!extended) continue; name.chop(1); }
            names << name;
        }
        if(!names.isEmpty()) groups << names;
    }
    return groups;
}

bool anyOf(const QString& mime, std::initializer_list<const char*> list) {
    for(const char* m : list) if(mime == QLatin1String(m)) return true;
    return false;
}
// A picture Windows edits: a vector drawing has the rows of any other file there.
bool isPicture(const QString& mime) { return mime.startsWith(QLatin1String("image/")) && !mime.startsWith(QLatin1String("image/svg")); }
// Types that opening runs when the file has the executable bit (a script is one; on a mount where every file has the bit, a sheet or a sound is not).
bool canRun(const QString& mime) { return g_content_type_can_be_executable(mime.toUtf8().constData()); }
bool isText(const QString& mime) { return mime.startsWith(QLatin1String("text/")) || g_content_type_is_a(mime.toUtf8().constData(), "text/plain"); }

}  // namespace

bool isDiskImage(const QString& mime) { return anyOf(mime, {"application/x-cd-image", "application/vnd.efi.iso", "application/x-iso9660-image", "application/x-raw-disk-image", "application/vnd.efi.img"}); }
bool isFont(const QString& mime) {
    return anyOf(mime, {"font/ttf", "font/otf", "font/collection", "application/x-font-ttf", "application/x-font-otf", "application/x-font-truetype", "application/vnd.ms-opentype"});
}

Kind kindOf(const Facts& f) {
    if(f.files + f.folders == 0) return Kind::Background;
    if(f.trash) return Kind::TrashItem;
    if(f.folders && f.files) return Kind::Mixed;
    if(f.folders) return f.folders > 1 ? Kind::Folders : f.link ? Kind::FolderLink : Kind::Folder;
    const bool pictures = !f.mimes.isEmpty() && std::all_of(f.mimes.begin(), f.mimes.end(), isPicture);
    if(f.files > 1) return pictures ? Kind::Pictures : Kind::Files;
    const QString mime = f.mimes.value(0);
    // the kinds with rows of their own keep them with or without a program associated
    if(isDiskImage(mime)) return Kind::DiskImage;
    if(f.archive) return Kind::Archive;
    if(isFont(mime)) return Kind::Font;
    if(!f.associated && !(f.runnable && canRun(mime)) && mime != QLatin1String("inode/symlink")) return Kind::Unassociated;   // (a broken link opens nothing with anything)
    if(pictures) return Kind::Picture;
    if(f.runnable && canRun(mime) && !isText(mime)) return Kind::Program;
    return Kind::File;
}

const QList<QStringList>& rows(Place place, Kind kind, Look look, bool extended) {
    static QHash<const char*, QList<QStringList>> parsed[2];   // a line is parsed once per process
    const Rule& rule = ruleOf(place, kind);
    const char* line = look == Look::Modern ? rule.modern : rule.classic;
    auto& cache = parsed[extended ? 1 : 0];
    auto it = cache.constFind(line);
    if(it == cache.constEnd()) it = cache.insert(line, parse(line, extended));
    return it.value();
}

QStringList allRowNames() {
    QStringList names;
    for(const Rule& r : kRules)
        for(const char* line : {r.modern, r.classic})
            for(const QStringList& group : parse(line, true)) names << group;
    names.removeDuplicates();
    return names;
}

}  // namespace ExplorerMenuRules
}  // namespace PCManFM
