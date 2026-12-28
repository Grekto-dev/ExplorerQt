// SPDX-License-Identifier: GPL-2.0-or-later
// gvfsd-trash of a PRIVATE session still lists the Recycle Bin of every volume of the machine ($topdir/.Trash-$uid), so "Empty Trash" in a
// test would permanently delete the files of whoever runs it. A test empties trash:/// only while every item in it came from a temporary folder.
#pragma once
#include <QDir>
#include <QString>
#include <QStringList>
#include <gio/gio.h>

// What trash:/// holds that no test put there (original path outside QDir::tempPath(), or unknown). A bin that cannot be listed counts too.
inline QStringList foreignBinItems() {
    QStringList foreign;
    const QString own = QDir::tempPath() + QLatin1Char('/');
    GFile* bin = g_file_new_for_uri("trash:///");
    GError* error = nullptr;
    GFileEnumerator* items = g_file_enumerate_children(bin, G_FILE_ATTRIBUTE_STANDARD_NAME "," G_FILE_ATTRIBUTE_TRASH_ORIG_PATH,
                                                      G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, &error);
    while(items && !error) {
        GFileInfo* info = g_file_enumerator_next_file(items, nullptr, &error);
        if(!info) break;
        const char* from = g_file_info_get_attribute_byte_string(info, G_FILE_ATTRIBUTE_TRASH_ORIG_PATH);
        if(!from || !QString::fromUtf8(from).startsWith(own)) foreign << QString::fromUtf8(from ? from : g_file_info_get_name(info));
        g_object_unref(info);
    }
    if(error) { foreign << QString::fromUtf8(error->message); g_error_free(error); }
    if(items) g_object_unref(items);
    g_object_unref(bin);
    return foreign;
}
