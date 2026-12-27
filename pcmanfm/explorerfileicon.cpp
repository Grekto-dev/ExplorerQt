// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfileicon.h"
#include "explorericonframe.h"
#include "explorericons.h"
#include <QHash>
#include <QString>
#include <gio/gio.h>
#include <libfm-qt6/core/iconinfo.h>

namespace PCManFM {
namespace ExplorerFileIcon {
namespace {
struct Entry {
    std::shared_ptr<const Fm::IconInfo> info;   // keeps the key alive: a pointer is never reused for another icon
    QIcon icon;
    quint64 epoch = 0;
};
}

// File types the icon set knows under a role name, not under the freedesktop name the MIME database gives them (the shortcut and the PowerShell script
// have their own art; without this they fell to the generic page / an emblem).
static QString translated(const QString& name) {
    if(name == QLatin1String("application-x-ms-shortcut")) return QStringLiteral("shortcut");
    if(name == QLatin1String("application-x-powershell")) return QStringLiteral("file-ps1");
    // a broken link: the list paints the arrow over the picture, and in the Windows theme the art of this name has an arrow of its own (two, on top of each other)
    if(name == QLatin1String("inode-symlink") && ExplorerIcons::windowsSetActive()) return QStringLiteral("unknown");
    return name;
}

QIcon fromInfo(const std::shared_ptr<const Fm::IconInfo>& info) {
    if(!info) return {};
    static QHash<const Fm::IconInfo*, Entry> cache;
    auto it = cache.find(info.get());
    if(it != cache.end() && it->epoch == IconFrame::epoch()) return it->icon;
    QIcon icon;
    GIcon* gicon = info->gicon().get();
    if(gicon && G_IS_EMBLEMED_ICON(gicon)) gicon = g_emblemed_icon_get_icon(G_EMBLEMED_ICON(gicon));
    if(gicon && G_IS_THEMED_ICON(gicon)) {
        for(const gchar* const* name = g_themed_icon_get_names(G_THEMED_ICON(gicon)); name && *name; ++name) {
            const QString n = QString::fromUtf8(*name);
            // An emblem (the arrow libfm lists second for a .lnk) is an overlay, never the picture of a file; the symbolic variants are monochrome glyphs.
            if(n.startsWith(QLatin1String("emblem-")) || n.endsWith(QLatin1String("-symbolic"))) continue;
            icon = ExplorerIcons::icon(translated(n));
            if(!icon.isNull()) break;
        }
    }
    if(icon.isNull()) icon = info->qicon();
    if(cache.size() > 2048) cache.clear();
    cache.insert(info.get(), Entry{info, icon, IconFrame::epoch()});
    return icon;
}

QIcon fromContentType(const QString& mime) {
    static QHash<QString, std::shared_ptr<const Fm::IconInfo>> types;
    auto it = types.constFind(mime);
    if(it == types.cend()) {
        GIcon* icon = g_content_type_get_icon(mime.toUtf8().constData());
        it = types.insert(mime, Fm::IconInfo::fromGIcon(icon));
        g_object_unref(icon);
    }
    return fromInfo(*it);
}

}   // namespace ExplorerFileIcon
}   // namespace PCManFM
