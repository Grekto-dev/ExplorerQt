// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Real actions on a volume, shared by the This PC page and the navigation pane: what may be renamed / formatted, the label rename
// (UDisks2 over D-Bus, asynchronous, polkit decides), the system's disk tool for "Format...", and a shortcut on the Desktop.
//
// Nothing here formats, unmounts or writes to a device by itself. The facts are read from text files only (fstab, sysfs, the udev
// database): no query of a mount point, so a hung mount cannot block the GUI.
#ifndef PCMANFM_EXPLORERVOLUMEACTIONS_H
#define PCMANFM_EXPLORERVOLUMEACTIONS_H

#include <QString>
#include <functional>

class QObject;

namespace PCManFM {
namespace ExplorerVolume {

struct Facts {
    QString device;         // /dev/sdb1 (empty: not a block device)
    QString mountPoint;     // empty while unmounted
    QString fsType;         // udev ID_FS_TYPE ("vfat", "ntfs", "ext4"); empty = unknown
    QString label;          // the file system label (may be empty)
    QString uuid, partUuid; // identity of the file system and of its partition (udev; may be empty)
    qint64 size = -1;       // bytes of the block device (sysfs)
    bool system = false;    // holds the running system (/, /boot, /home, ...)
    bool inFstab = false;   // managed by /etc/fstab
};

// `mountPoint` empty = unmounted. `isSystemVolume`: the caller already knows it is the system volume.
Facts probe(const QString& device, const QString& mountPoint, bool isSystemVolume = false);

// The label can be changed from here: a block device with a supported file system that is neither the system's nor in fstab; some file
// systems (FAT, exFAT, NTFS, XFS, ...) only while unmounted.
bool canRename(const Facts& facts);
// Longest label the file system accepts, in characters (0 = unknown file system).
int labelLimit(const QString& fsType);

// The system's disk tool ("gnome-disks") found in the absolute entries of PATH; empty when there is none.
QString formatTool();
// "Format..." is offered: a tool exists and the volume is a block device that is neither the system's nor in fstab.
bool canFormat(const Facts& facts);
// Opens the disk tool on the device (its own window asks what to do; nothing is formatted by this program). False when refused or not started.
bool openFormatTool(const Facts& facts);
// `facts` were read when the menu or the name box opened; asked again now, the device name may hold another volume. rename() and
// openFormatTool() ask this themselves.
bool isStillTheSame(const Facts& facts);

// Sets the file system label through UDisks2. `done(ok, error)` runs once, unless `context` dies first; ok = false with an empty error
// means the authentication was cancelled.
void rename(const Facts& facts, const QString& newLabel, QObject* context, std::function<void(bool ok, const QString& error)> done);

// A "Link" desktop entry on the Desktop of the libraries, "<name> - Atalho.desktop" (" (2)" ... while the name is taken: nothing is overwritten).
// Returns the path of the new file, empty on failure (with `error`). It looks at and writes into that folder: from the GUI thread only
// when explorerMayHang() of it is false (thread safe, so a worker can call it).
QString createDesktopShortcut(const QString& name, const QString& uri, const QString& iconName, QString* error);

#ifdef EXPLORER_TEST_HOOKS
// Prefix of /etc/fstab, /sys/class/block and /run/udev/data (empty = the real system).
void setSystemRootForTests(const QString& root);
// Name of a QtDBus connection to use instead of the system bus (empty = the system bus).
void setBusForTests(const QString& connectionName);
#endif

}  // namespace ExplorerVolume
}  // namespace PCManFM

#endif
