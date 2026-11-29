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
            icon = ExplorerIcons::icon(QString::fromUtf8(*name));
            if(!icon.isNull()) break;
        }
    }
    if(icon.isNull()) icon = info->qicon();
    if(cache.size() > 2048) cache.clear();
    cache.insert(info.get(), Entry{info, icon, IconFrame::epoch()});
    return icon;
}

}   // namespace ExplorerFileIcon
}   // namespace PCManFM
