// SPDX-License-Identifier: GPL-2.0-or-later
// org.freedesktop.FileManager1 ("Show in folder" of browsers, the desktop portal's OpenDirectory, other programs): see
// docs/fidelity/show-items.md.
//
// The interface is served on /org/freedesktop/FileManager1 and the well-known name is asked for only while ExplorerQt is the
// EFFECTIVE default application for folders (inode/directory), i.e. after the user chose it (Preferences > Default file manager,
// or by hand). The name is requested with REPLACE_EXISTING | ALLOW_REPLACEMENT | DO_NOT_QUEUE: an owner that allowed replacement is
// replaced (it is put back by the bus when ExplorerQt quits), an owner that did not is left alone and ExplorerQt does not queue.
#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace PCManFM {

class ExplorerFileManager1 : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")

public:
    static constexpr const char* kName = "org.freedesktop.FileManager1";
    static constexpr const char* kPath = "/org/freedesktop/FileManager1";

    enum class Claim {
        Owner,        // the name is ours now
        Busy,         // another program owns it and does not allow replacement: nothing changed
        NotDefault,   // ExplorerQt is not the default for folders: the name was not asked for
        NoBus,        // no session bus / the object path is taken
    };
    Q_ENUM(Claim)

    // `showItems`, `showFolders`, `showItemProperties` receive the URIs exactly as the caller sent them.
    struct Handlers {
        std::function<void(const QStringList&)> showItems;
        std::function<void(const QStringList&)> showFolders;
        std::function<void(const QStringList&)> showItemProperties;
    };

    ExplorerFileManager1(Handlers handlers, QObject* parent = nullptr);
    ~ExplorerFileManager1() override;

    // Exports the object and asks for the name when `isDefault` (see isDefaultForFolders()). Synchronous: two bus round trips.
    Claim claim(const QDBusConnection& bus, bool isDefault);
    // Gives the name back (the bus hands it to the next owner in its queue, e.g. the one that was replaced) and unexports the object.
    void release();
    bool ownsName() const { return owns_; }

    // GIO's answer for inode/directory compared with `appId` ("explorerqt.desktop"). Reads the desktop files on the first call in the
    // process: call it off the GUI thread (claimWhenDefaultAsync).
    static bool isDefaultForFolders(const QString& appId);
    // Primary instance start-up: the default is looked up on a worker thread, the name is asked for on this object's thread afterwards.
    void claimWhenDefaultAsync(const QDBusConnection& bus, const QString& appId);
    // Waits for the worker started by claimWhenDefaultAsync (quit path).
    void waitForLookup();

    static QString claimName(Claim c);

public Q_SLOTS:
    Q_SCRIPTABLE void ShowFolders(const QStringList& uris, const QString& startupId);
    Q_SCRIPTABLE void ShowItems(const QStringList& uris, const QString& startupId);
    Q_SCRIPTABLE void ShowItemProperties(const QStringList& uris, const QString& startupId);

Q_SIGNALS:
    void claimFinished(PCManFM::ExplorerFileManager1::Claim result);

private Q_SLOTS:
    void onNameLost(const QString& name);

private:
    Handlers handlers_;
    QDBusConnection bus_{QString()};
    bool exported_ = false;
    bool owns_ = false;
    class QThread* lookup_ = nullptr;
};

}  // namespace PCManFM
