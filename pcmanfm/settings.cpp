/*

    Copyright (C) 2013  Hong Jen Yee (PCMan) <pcman.tw@gmail.com>

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with this program; if not, write to the Free Software Foundation, Inc.,
    51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/


#include "settings.h"
#include "explorerasyncsave.h"
#include <memory>
#include "explorercontent.h"
#include "explorerlanguage.h"
#include "explorerlibraries.h"
#include "explorerquickaccess.h"
#include "explorerresetdefaults.h"
#include <QDir>
#include <QFile>
#include <QStringBuilder>
#include <QSettings>
#include <QApplication>

#include <libfm-qt6/utilities.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/core/terminal.h>
#include "explorerterminal.h"
#include "explorerzoom.h"
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QDateTime>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QTimer>
#include <QDebug>

#include <algorithm>
#include <optional>
#include <pthread.h>
#include <sys/stat.h>

namespace PCManFM {

inline static const char* bookmarkOpenMethodToString(OpenDirTargetType value);
inline static OpenDirTargetType bookmarkOpenMethodFromString(const QString str);

inline static const char* wallpaperModeToString(int value);

inline static const char* viewModeToString(Fm::FolderView::ViewMode value);
inline static Fm::FolderView::ViewMode viewModeFromString(const QString str);

inline static const char* sidePaneModeToString(Fm::SidePane::Mode value);
inline static Fm::SidePane::Mode sidePaneModeFromString(const QString& str);

inline static const char* sortOrderToString(Qt::SortOrder order);
inline static Qt::SortOrder sortOrderFromString(const QString str);

inline static const char* sortColumnToString(Fm::FolderModel::ColumnId value);
inline static Fm::FolderModel::ColumnId sortColumnFromString(const QString str);

// `id` when it is a view mode folders have, else `fallback`
static QByteArray folderModeOr(const QByteArray& id, const QByteArray& fallback) {
    const ExplorerViewModeSpec* spec = explorerViewModeSpec(id.constData());
    return spec && spec->available ? id : fallback;
}

Settings::Settings():
    QObject(),
    fallbackIconThemeName_(),
    useFallbackIconTheme_(QIcon::themeName().isEmpty() || QIcon::themeName() == QLatin1String("hicolor")),
    singleWindowMode_(false),
    bookmarkOpenMethod_(OpenInCurrentTab),
    suCommand_(),
    terminal_(),
    mountOnStartup_(false),
    mountRemovable_(false),
    autoRun_(false),
    closeOnUnmount_(false),
    wallpaperMode_(0),
    wallpaper_(),
    wallpaperDialogSize_(QSize(700, 500)),
    wallpaperDialogSplitterPos_(200),
    lastSlide_(),
    wallpaperDir_(),
    slideShowInterval_(0),
    wallpaperRandomize_(false),
    transformWallpaper_(false),
    perScreenWallpaper_(false),
    desktopBgColor_(),
    desktopFgColor_(),
    desktopShadowColor_(),
    desktopIconSize_(48),
    desktopShowHidden_(false),
    desktopHideItems_(false),
    desktopSortOrder_(Qt::AscendingOrder),
    desktopSortColumn_(Fm::FolderModel::ColumnFileMTime),
    desktopSortFolderFirst_(true),
    desktopSortHiddenLast_(false),
    desktopNoTooltip_(false),
    alwaysShowTabs_(true),
    showTabClose_(true),
    switchToNewTab_(true),
    reopenLastTabs_(false),
    splitViewTabsNum_(0),
    rememberWindowSize_(true),
    fixedWindowWidth_(1120),
    fixedWindowHeight_(650),
    lastWindowWidth_(1120),
    lastWindowHeight_(650),
    lastWindowMaximized_(false),
    splitterPos_(180),
    sidePaneVisible_(true),
    sidePaneMode_(Fm::SidePane::ModePlaces),
    showMenuBar_(false),
    splitView_(false),
    folderViewDefault_(factoryFolderViewDefault()),
    showHidden_(false),
    sortFolderFirst_(true),
    sortHiddenLast_(false),
    sortCaseSensitive_(false),
    showFilter_(false),
    pathBarButtons_(true),
    // settings for use with libfm
    singleClick_(false),
    autoSelectionDelay_(600),
    ctrlRightClick_(false),
    useTrash_(true),
    confirmDelete_(true),
    noUsbTrash_(false),
    confirmTrash_(false),
    confirmDeleteYesDefault_(false),
    quickExec_(false),
    selectNewFiles_(false),
    showThumbnails_(true),
    archiver_(),
    siUnit_(false),
    backupAsHidden_(false),
    showFullNames_(true),
    shadowHidden_(true),
    noItemTooltip_(false),
    scrollPerPixel_(true),
    bigIconSize_(48),
    smallIconSize_(16),
    sidePaneIconSize_(16),
    thumbnailIconSize_(96),   // R2: Windows "Ícones grandes" = 96 px icons (A09 L); 128 was the PCManFM default
    onlyUserTemplates_(false),
    templateTypeOnce_(false),
    templateRunApp_(false),
    folderViewCellMargins_(QSize(3, 3)),
    desktopCellMargins_(QSize(3, 1)),
    workAreaMargins_(QMargins(12, 12, 12, 12)),
    openWithDefaultFileManager_(false),
    allSticky_(false),
    searchNameCaseInsensitive_(false),
    searchContentCaseInsensitive_(false),
    searchNameRegexp_(true),
    searchContentRegexp_(true),
    searchRecursive_(false),
    searchTextCache_(true),
    searchTextCacheMb_(256),
    searchIdleRefresh_(false),
    searchhHidden_(false),
    maxSearchHistory_(0),
    recentFilesNumber_(0) {
}

// ---- trash:/// support, asked off the GUI thread -----------------------------------------------------------------------------------------
// What the worker and the Settings share. The worker can outlive the Settings (and the process' interest in the answer) for as long as the
// daemon keeps it blocked, so everything it touches lives here, behind a shared_ptr it owns a copy of; the Settings reach the worker only
// through `cancellable`, and the worker reaches the Settings only through `receiver`, under `mutex`, which ~Settings clears.
struct Settings::TrashProbeState {
    QMutex mutex;
    QObject* receiver = nullptr;      // the Settings, or nullptr once destroyed
    GCancellable* cancellable = g_cancellable_new();
    ~TrashProbeState() { g_object_unref(cancellable); }
};

namespace {
QMutex g_trashProbeHookMutex;
Settings::TrashProbe g_trashProbeHook;
int g_trashProbeBudgetMs = 0;

Settings::TrashAnswer queryTrashUri(GCancellable* cancellable) {
    // the semantics of Fm::uriExists(): any failure but a cancellation means "not there"
    GFile* file = g_file_new_for_uri("trash:///");
    GError* error = nullptr;
    GFileInfo* info = g_file_query_info(file, "standard::type", G_FILE_QUERY_INFO_NONE, cancellable, &error);
    Settings::TrashAnswer answer = Settings::TrashAnswer::Yes;
    if(info) {
        g_object_unref(info);
    }
    else {
        answer = g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED) ? Settings::TrashAnswer::Unknown : Settings::TrashAnswer::No;
    }
    g_clear_error(&error);
    g_object_unref(file);
    return answer;
}

struct TrashProbeJob {
    std::shared_ptr<Settings::TrashProbeState> state;
    Settings::TrashProbe probe;
};
}  // namespace

void Settings::setTrashProbeForTesting(TrashProbe probe) {
    QMutexLocker lock(&g_trashProbeHookMutex);
    g_trashProbeHook = std::move(probe);
}

void Settings::setTrashProbeBudgetMsForTesting(int ms) {
    QMutexLocker lock(&g_trashProbeHookMutex);
    g_trashProbeBudgetMs = ms;
}

void Settings::startTrashProbe() {
    if(trashProbe_) {
        return;
    }
    TrashProbe probe;
    int budget;
    {
        QMutexLocker lock(&g_trashProbeHookMutex);
        probe = g_trashProbeHook;
        budget = g_trashProbeBudgetMs > 0 ? g_trashProbeBudgetMs : 1500;
    }
    if(!probe) {
        probe = queryTrashUri;
    }
    trashProbe_ = std::make_shared<TrashProbeState>();
    trashProbe_->receiver = this;

    auto* job = new TrashProbeJob{trashProbe_, std::move(probe)};
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t thread;
    const int rc = pthread_create(&thread, &attr, [](void* arg) -> void* {
        std::unique_ptr<TrashProbeJob> job(static_cast<TrashProbeJob*>(arg));
        const TrashAnswer answer = job->probe(job->state->cancellable);
        QMutexLocker lock(&job->state->mutex);
        if(job->state->receiver) {   // still alive: ~Settings cannot run while the lock is held
            QMetaObject::invokeMethod(job->state->receiver, [receiver = static_cast<Settings*>(job->state->receiver), answer] {
                receiver->onTrashProbeAnswer(answer);
            }, Qt::QueuedConnection);
        }
        return nullptr;
    }, job);
    pthread_attr_destroy(&attr);
    if(rc != 0) {   // no thread: keep the provisional value
        delete job;
        return;
    }
    // The GUI side never waits: after the budget the query is cancelled (a stuck call that honours the cancellable returns by itself; one
    // that does not stays in its thread, harmless) and the provisional value stands. A late answer is still applied.
    QTimer::singleShot(budget, this, [this, state = trashProbe_] {
        if(!trashResolved_) {
            trashProbeTimedOut_ = true;
            qWarning().noquote() << "explorerqt: trash:/// did not answer in time; assuming it is available (the Lixeira is checked per item)";
        }
        g_cancellable_cancel(state->cancellable);
    });
}

void Settings::onTrashProbeAnswer(TrashAnswer answer) {
    if(answer == TrashAnswer::Unknown) {
        return;
    }
    trashResolved_ = true;
    const bool supported = answer == TrashAnswer::Yes;
    if(supported != supportTrash_) {
        supportTrash_ = supported;
        Q_EMIT supportTrashChanged(supported);
    }
}

Settings::~Settings() {
    if(trashProbe_) {
        QMutexLocker lock(&trashProbe_->mutex);
        trashProbe_->receiver = nullptr;
        g_cancellable_cancel(trashProbe_->cancellable);
    }
}

QString Settings::xdgUserConfigDir() {
    QString dirName;
    // WARNING: Don't use XDG_CONFIG_HOME with root because it might
    // give the user config directory if gksu-properties is set to su.
    if(geteuid() != 0) { // non-root user
        dirName = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    }
    if(dirName.isEmpty()) {
        dirName = QDir::homePath() + QLatin1String("/.config");
    }
    return dirName;
}

QString Settings::profileDir(QString profile, bool useFallback) {
    static const QRegularExpression safeProfile(QStringLiteral("^[A-Za-z0-9_-]+$"));
    if(!safeProfile.match(profile).hasMatch()) {
        profile = QStringLiteral("default");
    }
    // try user-specific config file first
    QString dirName = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                      + QStringLiteral("/explorerqt/") + profile;
    QDir dir(dirName);

    // if user config dir does not exist, try system-wide config dirs instead
    if(!dir.exists() && useFallback) {
        QString fallbackDir;
        const QStringList confList = QStandardPaths::standardLocations(QStandardPaths::ConfigLocation);
        for(const auto &thisConf : confList) {
            fallbackDir = thisConf + QStringLiteral("/explorerqt/") + profile;
            if(fallbackDir == dirName) {
                continue;
            }
            dir.setPath(fallbackDir);
            if(dir.exists()) {
                dirName = fallbackDir;
                break;
            }
        }
    }
    return dirName;
}

// ---- what a save writes -----------------------------------------------------------------------------------------------------------------
// Each process of the application keeps its own copy of the Settings and used to write ALL of it: a second instance (another D-Bus session, a window
// that outlived a change made elsewhere) put every key it had read at start-up back over the file when it saved, undoing the other one's choices
// ("untick the classic context menus" came back ticked). The writer below hands a key to the file only when this process changed it since it last
// read or wrote the file, or when the file does not have it yet.
namespace {
class ChangedKeysWriter {
public:
    ChangedKeysWriter() = default;   // recording only: no file, `current()` is the whole state
    ChangedKeysWriter(QSettings* target, const QMap<QString, QVariant>* persisted) : target_(target), persisted_(persisted) {}

    void beginGroup(const QString& group) { groups_.append(group); if(target_) target_->beginGroup(group); }
    void endGroup() { groups_.removeLast(); if(target_) target_->endGroup(); }
    void remove(const QString& key) { if(target_) target_->remove(key); }
    void setValue(const QString& key, const QVariant& value) {
        const QString full = groups_.isEmpty() ? key : groups_.join(QLatin1Char('/')) + QLatin1Char('/') + key;
        current_.insert(full, value);
        if(!target_) return;
        if(persisted_ && persisted_->contains(full) && persisted_->value(full) == value && target_->contains(key)) return;   // not ours to write
        target_->setValue(key, value);
    }
    // A key the file has only while the value is not the factory one (missing = factory). Touched only when this process changed it: a file without the
    // key may be another process going back to the factory value.
    void setChoice(const QString& key, const QVariant& value, const QVariant& factory) {
        const QString full = groups_.isEmpty() ? key : groups_.join(QLatin1Char('/')) + QLatin1Char('/') + key;
        current_.insert(full, value);
        if(!target_ || (persisted_ && persisted_->contains(full) && persisted_->value(full) == value)) return;
        if(value == factory) target_->remove(key);
        else target_->setValue(key, value);
    }
    const QMap<QString, QVariant>& current() const { return current_; }

private:
    QSettings* target_ = nullptr;
    const QMap<QString, QVariant>* persisted_ = nullptr;
    QStringList groups_;
    QMap<QString, QVariant> current_;
};

// Does the value read back from the file (a QString or QStringList, whatever the type that was written) say what `memory` holds? Only the plain types are
// compared; for the others (sizes, lists) the loader keeps the file's value as it is.
bool sameAsOnDisk(const QVariant& onDisk, const QVariant& memory) {
    switch(memory.typeId()) {
    case QMetaType::Bool:
        return onDisk.toString() == (memory.toBool() ? QLatin1String("true") : QLatin1String("false"));
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::QString:
        return onDisk.toString() == memory.toString();
    case QMetaType::QStringList:
        return onDisk.toStringList() == memory.toStringList();
    default:
        return true;
    }
}

// The lines of `keys` ("Group/key") that the file has, read as plain text: a QSettings object would share one parsed copy per path with the writer
// thread's pending ones, and its sync() could write that thread's keys from the GUI thread. A key that is not there is missing from the answer; no
// value at all when the file cannot be read.
std::optional<QHash<QString, QString>> valuesOnDisk(const QString& filePath, const QStringList& keys) {
    QFile file(filePath);
    if(!file.open(QIODevice::ReadOnly)) return std::nullopt;
    QHash<QString, QString> found;
    QString group;
    for(const QByteArray& raw : file.readAll().split('\n')) {
        const QByteArray line = raw.trimmed();
        if(line.startsWith('[')) {
            group = QString::fromUtf8(line.mid(1, line.size() - 2));
            continue;
        }
        const qsizetype equals = line.indexOf('=');
        if(equals <= 0) continue;
        const QString key = group + QLatin1Char('/') + QString::fromUtf8(line.left(equals));
        if(keys.contains(key)) found.insert(key, QString::fromUtf8(line.mid(equals + 1).trimmed()));
    }
    return found;
}

QString wheelMode(const ExplorerScroll::Choice& choice) { return choice.custom ? QStringLiteral("custom") : QStringLiteral("windows"); }
const QStringList kWheelKeys{QStringLiteral("FolderView/WheelScroll"), QStringLiteral("FolderView/WheelLines"), QStringLiteral("FolderView/WheelPage"),
                             QStringLiteral("FolderView/WheelSmooth"), QStringLiteral("FolderView/WheelSpeed"), QStringLiteral("FolderView/SmoothScrolling"),
                             QStringLiteral("FolderView/ScrollPerPixel")};
ExplorerScroll::Choice wheelFrom(const std::function<QVariant(const QString& key)>& value) {
    ExplorerScroll::Choice c;
    const auto flag = [&](int key, bool missing) { const QVariant v = value(kWheelKeys.at(key)); return v.isValid() ? v.toBool() : missing; };
    const auto number = [&](int key, int missing, int low, int high) {
        bool fine = false;
        const int n = value(kWheelKeys.at(key)).toInt(&fine);
        return fine ? std::clamp(n, low, high) : missing;
    };
    const QVariant mode = value(kWheelKeys.at(0));
    const bool old = !mode.isValid() && !flag(6, true);   // the check box of 0.6.0 and older
    c.custom = old || mode.toString() == QLatin1String("custom");
    c.lines = number(1, c.lines, 1, ExplorerScroll::Choice::kMaxLines);
    c.page = flag(2, c.page);
    c.smooth = flag(3, !old);
    c.speed = number(4, c.speed, ExplorerScroll::Choice::kSlow, ExplorerScroll::Choice::kFast);
    c.classic = flag(5, c.classic);
    return c;
}

const QString kClassicMenuKey = QStringLiteral("Behavior/ClassicContextMenu");
const QString kDarkFilterMarkKey = QStringLiteral("FolderView/DarkFilterMark");
const QString kDefaultViewKey = QStringLiteral("FolderView/DefaultView");
const QString kDefaultIconSizeKey = QStringLiteral("FolderView/DefaultIconSize");
const QString kDefaultSortColumnKey = QStringLiteral("FolderView/DefaultSortColumn");
const QString kDefaultSortOrderKey = QStringLiteral("FolderView/DefaultSortOrder");
const QString kHiddenPlacesKey = QStringLiteral("Places/HiddenPlaces");
const QString kResetMarkKey = QStringLiteral("Reset/Last");   // written by a reset only, "<ms since epoch>[-folders]"
}  // namespace

Settings::DiskStamp Settings::stampOf(const QString& path) {
    struct stat st;
    if(::stat(QFile::encodeName(path).constData(), &st) != 0) return {};
    return {qint64(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec, qint64(st.st_size), quint64(st.st_ino)};
}

void Settings::refreshSharedChoices() {
    if(persistedFile_.isEmpty()) return;
    const DiskStamp now = stampOf(persistedFile_);
    if(now == DiskStamp{} || now == diskStamp_) return;   // no such file, or the one this process already knows
    diskStamp_ = now;   // taken before reading: a file replaced while it is read has another stamp at the next call
    const auto onDisk = valuesOnDisk(persistedFile_, QStringList{kClassicMenuKey, kDarkFilterMarkKey, kDefaultViewKey, kDefaultIconSizeKey, kDefaultSortColumnKey, kDefaultSortOrderKey} + kWheelKeys);
    if(!onDisk) {
        diskStamp_ = {};
        return;
    }
    // `mine` = the value in force here, `theirs` = the file's, both as the file stores them. Taken only when another process changed it (it differs from
    // what this one last read or wrote) and this one has no unsaved choice to keep; then it is not ours to write back.
    const auto adopt = [this](const QString& key, const QVariant& mine, const QVariant& theirs) {
        const QVariant known = persisted_.contains(key) ? persisted_.value(key) : mine;
        if(theirs == known || mine != known) return false;
        persisted_.insert(key, theirs);
        return true;
    };
    const bool classic = QVariant(onDisk->value(kClassicMenuKey)).toBool();   // false when the key is absent
    if(adopt(kClassicMenuKey, classicContextMenu_, classic)) classicContextMenu_ = classic;
    const bool mark = QVariant(onDisk->value(kDarkFilterMarkKey)).toBool();
    if(adopt(kDarkFilterMarkKey, darkFilterMark_, mark)) darkFilterMark_ = mark;

    const FolderViewDefault factory = factoryFolderViewDefault();   // a missing key is the factory value
    const QByteArray mode = folderModeOr(onDisk->value(kDefaultViewKey).toLatin1(), factory.mode);
    const auto column = onDisk->contains(kDefaultSortColumnKey) ? sortColumnFromString(onDisk->value(kDefaultSortColumnKey)) : factory.sortColumn;
    const auto order = onDisk->contains(kDefaultSortOrderKey) ? sortOrderFromString(onDisk->value(kDefaultSortOrderKey)) : factory.sortOrder;
    if(adopt(kDefaultViewKey, QString::fromLatin1(folderViewDefault_.mode), QString::fromLatin1(mode))) folderViewDefault_.mode = mode;
    const int written = onDisk->value(kDefaultIconSizeKey).toInt(), iconPx = ExplorerZoom::sizeIn(mode, written);
    if(adopt(kDefaultIconSizeKey, folderViewDefault_.iconPx, iconPx)) folderViewDefault_.iconPx = iconPx;
    if(written != iconPx && folderViewDefault_.iconPx == 0) persisted_.remove(kDefaultIconSizeKey);   // left from another mode: the next save takes it out
    if(adopt(kDefaultSortColumnKey, QString::fromLatin1(sortColumnToString(folderViewDefault_.sortColumn)), QString::fromLatin1(sortColumnToString(column))))
        folderViewDefault_.sortColumn = column;
    if(adopt(kDefaultSortOrderKey, QString::fromLatin1(sortOrderToString(folderViewDefault_.sortOrder)), QString::fromLatin1(sortOrderToString(order))))
        folderViewDefault_.sortOrder = order;

    // the wheel: all of it or nothing (setWheelScroll() leaves no key in persisted_ while its choice is not written)
    if(persisted_.contains(kWheelKeys.first())) {
        const ExplorerScroll::Choice theirs = wheelFrom([&onDisk](const QString& key) { return onDisk->contains(key) ? QVariant(onDisk->value(key)) : QVariant(); });
        if(theirs != wheelScroll_) {
            wheelScroll_ = theirs;
            scrollPerPixel_ = QVariant(onDisk->value(kWheelKeys.last(), QStringLiteral("true"))).toBool();
            ChangedKeysWriter now;
            writeValues(now);
            for(const QString& key : kWheelKeys) persisted_.insert(key, now.current().value(key));
        }
    }
}

ExplorerScroll::Choice Settings::readWheelScroll(const QSettings& settings) {
    return wheelFrom([&settings](const QString& key) { return settings.value(key); });
}

// The keys are written together or not at all: a part of them beside what another process saved would be a choice nobody made.
void Settings::setWheelScroll(const ExplorerScroll::Choice& choice) {
    if(choice == wheelScroll_) return;
    wheelScroll_ = choice;
    scrollPerPixel_ = !choice.own() || choice.smooth;
    for(const QString& key : kWheelKeys) persisted_.remove(key);
}

const ExplorerScroll::Choice& Settings::refreshWheelScroll() {
    refreshSharedChoices();
    return wheelScroll_;
}

bool Settings::readDarkFilterMark(const QSettings& settings) {
    return settings.value(kDarkFilterMarkKey, false).toBool();
}

bool Settings::refreshDarkFilterMark() {
    refreshSharedChoices();
    return darkFilterMark_;
}

bool Settings::refreshClassicContextMenu() {
    refreshSharedChoices();
    return classicContextMenu_;
}

const Settings::FolderViewDefault& Settings::refreshFolderViewDefault() {
    refreshSharedChoices();
    return folderViewDefault_;
}

// "Details", by name, A to Z: what a common folder opens with in the Explorer of Windows 11.
const Settings::FolderViewDefault& Settings::factoryFolderViewDefault() {
    static const FolderViewDefault factory{QByteArrayLiteral("details"), Fm::FolderModel::ColumnFileName, Qt::AscendingOrder};
    return factory;
}

void Settings::setFolderViewDefault(const FolderViewDefault& value) {
    folderViewDefault_ = value;
    folderViewDefault_.mode = folderModeOr(value.mode, factoryFolderViewDefault().mode);
    folderViewDefault_.iconPx = ExplorerZoom::sizeIn(folderViewDefault_.mode, value.iconPx);
}

bool Settings::load(QString profile) {
    profileName_ = profile;
    QString fileName = profileDir(profile, true) + QStringLiteral("/settings.conf");
    bool ret = loadFile(fileName);
    loadRecentFiles();
    ExplorerResetDefaults::follow(this);
    return ret;
}

// ---- "Reset everything" (docs/fidelity/reset-defaults.md) ---------------------------------------------------------------------------------
bool Settings::staysOnReset(const QString& key) {
    static const QSet<QString> stays{
        QStringLiteral("UI/Language"),
        kHiddenPlacesKey,   // what was unpinned from the pane (all but the libraries: resetToDefaults())
        // where the user was, not how the application behaves
        QStringLiteral("Window/LastWindowWidth"), QStringLiteral("Window/LastWindowHeight"), QStringLiteral("Window/LastWindowMaximized"),
        QStringLiteral("Window/TabPaths"), QStringLiteral("Window/SplitViewTabsNum"),
        // recent searches
        QStringLiteral("Search/NamePatterns"), QStringLiteral("Search/ContentPatterns"),
        kResetMarkKey,
    };
    return stays.contains(key);
}

// What load() would read if this profile did not exist: the file an administrator may have put in a system folder, else none.
static QString fileOfANewProfile(const QString& own) {
    const QStringList places = QStandardPaths::standardLocations(QStandardPaths::ConfigLocation);
    for(const QString& place : places) {
        const QString dir = place + QStringLiteral("/explorerqt/") + QFileInfo(own).fileName();
        if(dir != own && QDir(dir).exists()) return dir + QStringLiteral("/settings.conf");
    }
    return QStringLiteral("/dev/null/settings.conf");   // there can be no such file
}

bool Settings::resetToDefaults(bool foldersForgotten) {
    const QString folder = profileDir(profileName_), file = folder + QStringLiteral("/settings.conf");
    ExplorerAsyncSave::waitIdle();
    if(!saveFile(file)) return false;   // what stays must be in the file as it is now
    bool written = false;
    {
        const ExplorerFolderLock lock(folder);
        QTemporaryFile work(file + QStringLiteral(".XXXXXX"));   // put together apart: settings.conf is replaced whole or not at all
        QFile now(file);
        if(now.open(QIODevice::ReadOnly) && work.open() && work.write(now.readAll()) == now.size() && work.flush()) {
            work.close();
            QSettings next(work.fileName(), QSettings::IniFormat);
            QMap<QString, QVariant> kept;
            const QStringList keys = next.allKeys();
            for(const QString& key : keys) if(staysOnReset(key)) kept.insert(key, next.value(key));
            QStringList unpinned = kept.take(kHiddenPlacesKey).toStringList();
            for(int i = 0; i < ExplorerLibraries::kCount; ++i) unpinned.removeAll(ExplorerLibraries::placeOf(ExplorerLibraries::defaultPath(ExplorerLibraries::Id(i))));
            if(!unpinned.isEmpty()) kept.insert(kHiddenPlacesKey, unpinned);
            next.clear();   // (also what older versions left)
            Settings fresh;
            fresh.loadFile(fileOfANewProfile(folder));
            ChangedKeysWriter writer(&next, nullptr);
            fresh.writeValues(writer);
            const QStringList known = writer.current().keys();
            for(const QString& key : known) if(staysOnReset(key)) next.remove(key);
            for(auto it = kept.cbegin(); it != kept.cend(); ++it) next.setValue(it.key(), it.value());
            next.setValue(kResetMarkKey, QStringLiteral("%1%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(foldersForgotten ? QStringLiteral("-folders") : QString()));
            next.sync();
            QFile done(work.fileName());
            QSaveFile out(file);   // (through a link, with the permissions the file has)
            if(next.status() == QSettings::NoError && done.open(QIODevice::ReadOnly) && out.open(QIODevice::WriteOnly)) {
                const QByteArray text = done.readAll();
                written = !text.isEmpty() && out.write(text) == text.size() && out.commit();
            }
        }
    }
    loadFile(file);   // also when it was not written: loading `fresh` set the process-wide values of libfm
    return written;
}

#ifdef EXPLORER_TEST_HOOKS
QStringList Settings::keysForTests() {
    ChangedKeysWriter all;
    writeValues(all);
    return all.current().keys();
}
#endif

bool Settings::adoptReset(bool* foldersForgotten) {
    if(persistedFile_.isEmpty()) return false;
    const auto onDisk = valuesOnDisk(persistedFile_, {kResetMarkKey});
    if(!onDisk) return false;
    const QString mark = onDisk->value(kResetMarkKey);
    if(mark.isEmpty() || mark == resetMark_) return false;
    if(foldersForgotten) *foldersForgotten = mark.endsWith(QLatin1String("-folders"));
    return loadFile(persistedFile_);
}

bool Settings::save(QString profile) {
    QString fileName = profileDir(profile.isEmpty() ? profileName_ : profile) + QStringLiteral("/settings.conf");
    bool ret = saveFile(fileName);
    saveRecentFiles();
    return ret;
}

// w28 (B6): the debounced save of the running application. The values are put into the QSettings here (a snapshot of this moment); the file is
// written (fdatasync included) by the settings writer thread. When the writer is not enabled it is exactly save().
bool Settings::saveDeferred() {
    if(!ExplorerAsyncSave::enabled()) return save();
    const QString fileName = profileDir(profileName_) + QStringLiteral("/settings.conf");
    const bool ret = saveFile(fileName, true);
    saveRecentFiles(true);
    return ret;
}

bool Settings::loadFile(QString filePath) {
    const DiskStamp stamp = stampOf(filePath);   // before the read: a file replaced meanwhile is seen as new by refreshSharedChoices()
    QSettings settings(filePath, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("System"));
    fallbackIconThemeName_ = settings.value(QStringLiteral("FallbackIconThemeName")).toString();
    if(fallbackIconThemeName_.isEmpty()) {
        // FIXME: we should choose one from installed icon themes or get
        // the value from XSETTINGS instead of hard code a fallback value.
        fallbackIconThemeName_ = QLatin1String("explorerqt"); // legacy bundled theme, only a preference: Application keeps win11-fluent as the icon theme
    }
    suCommand_ = settings.value(QStringLiteral("SuCommand"), QStringLiteral("lxqt-sudo %s")).toString();
    setTerminal(settings.value(QStringLiteral("Terminal"), QStringLiteral("xterm")).toString());
    setArchiver(settings.value(QStringLiteral("Archiver"), QStringLiteral("file-roller")).toString());
    setSiUnit(settings.value(QStringLiteral("SIUnit"), false).toBool());

    setOnlyUserTemplates(settings.value(QStringLiteral("OnlyUserTemplates"), false).toBool());
    setTemplateTypeOnce(settings.value(QStringLiteral("TemplateTypeOnce"), false).toBool());
    setTemplateRunApp(settings.value(QStringLiteral("TemplateRunApp"), false).toBool());

    settings.endGroup();

    settings.beginGroup(QStringLiteral("Appearance"));
    // Appearance/IconTheme: "windows" only when written exactly so; anything else (absent, unknown, the old Appearance/IconSet key
    // of the removed "clean" theme) is Fluent. Reading never triggers a download: the app verifies the cache before it applies it.
    windowsIconTheme_ = settings.value(QStringLiteral("IconTheme")).toString().trimmed().compare(QStringLiteral("windows"), Qt::CaseInsensitive) == 0;
    preferDownloadedIcons_ = settings.value(QStringLiteral("PreferDownloadedIcons"), false).toBool();
    themePreference_ = ExplorerTheme::fromString(settings.value(QStringLiteral("Theme")).toString());
    settings.endGroup();

    settings.beginGroup(QStringLiteral("UI"));
    {
        const QString language = ExplorerLanguage::normalize(settings.value(QStringLiteral("Language")).toString());
        language_ = language.isEmpty() ? ExplorerLanguage::englishCode() : language;
    }
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Behavior"));
    classicContextMenu_ = settings.value(QStringLiteral("ClassicContextMenu"), false).toBool();
    centeredStatusInfo_ = settings.value(QStringLiteral("CenteredStatusInfo"), false).toBool();
    newTabOpensHome_ = settings.value(QStringLiteral("NewTabOpensHome"), true).toBool();
    singleWindowMode_ = settings.value(QStringLiteral("SingleWindowMode"), false).toBool();
    bookmarkOpenMethod_ = bookmarkOpenMethodFromString(settings.value(QStringLiteral("BookmarkOpenMethod")).toString());
    // settings for use with libfm
    useTrash_ = settings.value(QStringLiteral("UseTrash"), true).toBool();
    openActivatedFoldersInNewWindow_ = settings.value(QStringLiteral("OpenActivatedFoldersInNewWindow"), false).toBool();
    singleClick_ = settings.value(QStringLiteral("SingleClick"), false).toBool();
    autoSelectionDelay_ = settings.value(QStringLiteral("AutoSelectionDelay"), 600).toInt();
    ctrlRightClick_ = settings.value(QStringLiteral("CtrlRightClick"), false).toBool();
    confirmDelete_ = settings.value(QStringLiteral("ConfirmDelete"), true).toBool();
    setNoUsbTrash(settings.value(QStringLiteral("NoUsbTrash"), false).toBool());
    confirmTrash_ = settings.value(QStringLiteral("ConfirmTrash"), false).toBool();
    confirmDeleteYesDefault_ = settings.value(QStringLiteral("ConfirmDeleteYesDefault"), false).toBool();
    setQuickExec(settings.value(QStringLiteral("QuickExec"), false).toBool());
    selectNewFiles_ = settings.value(QStringLiteral("SelectNewFiles"), false).toBool();
    recentFilesNumber_ = std::clamp(settings.value(QStringLiteral("RecentFilesNumber"), 0).toInt(), 0, 50);
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Desktop"));
    screenNames_ = settings.value(QStringLiteral("ScreenNames")).toStringList();
    screenNames_.removeDuplicates();
    wallpaperMode_ = wallpaperModeFromString(settings.value(QStringLiteral("WallpaperMode")).toString());
    wallpaper_ = settings.value(QStringLiteral("Wallpaper")).toString();
    wallpaperDialogSize_ = settings.value(QStringLiteral("WallpaperDialogSize"), QSize(700, 500)).toSize();
    wallpaperDialogSplitterPos_ = settings.value(QStringLiteral("WallpaperDialogSplitterPos"), 200).toInt();
    lastSlide_ = settings.value(QStringLiteral("LastSlide")).toString();
    wallpaperDir_ = settings.value(QStringLiteral("WallpaperDirectory")).toString();
    slideShowInterval_ = settings.value(QStringLiteral("SlideShowInterval"), 0).toInt();
    wallpaperRandomize_ = settings.value(QStringLiteral("WallpaperRandomize")).toBool();
    transformWallpaper_ = settings.value(QStringLiteral("TransformWallpaper")).toBool();
    perScreenWallpaper_ = settings.value(QStringLiteral("PerScreenWallpaper")).toBool();
    desktopBgColor_ = QColor::fromString(settings.value(QStringLiteral("BgColor"), QStringLiteral("#000000")).toString());
    desktopFgColor_ = QColor::fromString(settings.value(QStringLiteral("FgColor"), QStringLiteral("#ffffff")).toString());
    desktopShadowColor_ = QColor::fromString(settings.value(QStringLiteral("ShadowColor"), QStringLiteral("#000000")).toString());
    if(settings.contains(QStringLiteral("Font"))) {
        desktopFont_.fromString(settings.value(QStringLiteral("Font")).toString());
    }
    else {
        desktopFont_ = QApplication::font();
    }
    desktopIconSize_ = settings.value(QStringLiteral("DesktopIconSize"), 48).toInt();
    desktopShortcuts_ = settings.value(QStringLiteral("DesktopShortcuts")).toStringList();
    desktopShowHidden_ = settings.value(QStringLiteral("ShowHidden"), false).toBool();

    // X11
    desktopHideItems_ = settings.value(QStringLiteral("HideItems"), false).toBool();
    // Wayland
    for(const auto& screenName : std::as_const(screenNames_)) {
        desktopHideItemsOnScreens_.insert(screenName, settings.value(QStringLiteral("HideItems-%1").arg(screenName), false).toBool());
    }

    desktopSortOrder_ = sortOrderFromString(settings.value(QStringLiteral("SortOrder")).toString());
    desktopSortColumn_ = sortColumnFromString(settings.value(QStringLiteral("SortColumn")).toString());
    desktopSortFolderFirst_ = settings.value(QStringLiteral("SortFolderFirst"), true).toBool();
    desktopSortHiddenLast_ = settings.value(QStringLiteral("SortHiddenLast"), false).toBool();
    desktopNoTooltip_ = settings.value(QStringLiteral("NoItemTooltip"), false).toBool();

    desktopCellMargins_ = (settings.value(QStringLiteral("DesktopCellMargins"), QSize(3, 1)).toSize()
                           .expandedTo(QSize(0, 0))).boundedTo(QSize(48, 48));
    auto l = settings.value(QStringLiteral("WorkAreaMargins")).toList();
    if(l.size() >= 4) {
        workAreaMargins_.setLeft(std::clamp(l.at(0).toInt(), 0, 200));
        workAreaMargins_.setTop(std::clamp(l.at(1).toInt(), 0, 200));
        workAreaMargins_.setRight(std::clamp(l.at(2).toInt(), 0, 200));
        workAreaMargins_.setBottom(std::clamp(l.at(3).toInt(), 0, 200));
    }

    openWithDefaultFileManager_ = settings.value(QStringLiteral("OpenWithDefaultFileManager"), false).toBool();
    allSticky_ = settings.value(QStringLiteral("AllSticky"), false).toBool();
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Volume"));
    mountOnStartup_ = false;
    mountRemovable_ = false;
    autoRun_ = false;
    closeOnUnmount_ = settings.value(QStringLiteral("CloseOnUnmount"), true).toBool();
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Thumbnail"));
    showThumbnails_ = settings.value(QStringLiteral("ShowThumbnails"), true).toBool();
    setMaxThumbnailFileSize(settings.value(QStringLiteral("MaxThumbnailFileSize"), 4096).toInt());
    setMaxExternalThumbnailFileSize(settings.value(QStringLiteral("MaxExternalThumbnailFileSize"), -1).toInt());
    setThumbnailLocalFilesOnly(settings.value(QStringLiteral("ThumbnailLocalFilesOnly"), true).toBool());
    setThumbnailCacheEnabled(settings.value(QStringLiteral("CacheEnabled"), true).toBool());
    settings.endGroup();

    settings.beginGroup(QStringLiteral("FolderView"));
    folderViewDefault_ = factoryFolderViewDefault();
    folderViewDefault_.mode = folderModeOr(settings.value(QStringLiteral("DefaultView")).toString().toLatin1(), folderViewDefault_.mode);
    folderViewDefault_.iconPx = ExplorerZoom::sizeIn(folderViewDefault_.mode, settings.value(QStringLiteral("DefaultIconSize")).toInt());
    if(settings.contains(QStringLiteral("DefaultSortColumn"))) folderViewDefault_.sortColumn = sortColumnFromString(settings.value(QStringLiteral("DefaultSortColumn")).toString());
    if(settings.contains(QStringLiteral("DefaultSortOrder"))) folderViewDefault_.sortOrder = sortOrderFromString(settings.value(QStringLiteral("DefaultSortOrder")).toString());
    rememberFolderViews_ = settings.value(QStringLiteral("RememberViews"), true).toBool();
    showHidden_ = settings.value(QStringLiteral("ShowHidden"), false).toBool();
    sortFolderFirst_ = settings.value(QStringLiteral("SortFolderFirst"), true).toBool();
    sortHiddenLast_ = settings.value(QStringLiteral("SortHiddenLast"), false).toBool();
    sortCaseSensitive_ = settings.value(QStringLiteral("SortCaseSensitive"), false).toBool();
    showFilter_ = settings.value(QStringLiteral("ShowFilter"), false).toBool();

    setBackupAsHidden(settings.value(QStringLiteral("BackupAsHidden"), false).toBool());
    showFullNames_ = settings.value(QStringLiteral("ShowFullNames"), true).toBool();
    shadowHidden_ = settings.value(QStringLiteral("ShadowHidden"), true).toBool();
    noItemTooltip_ = settings.value(QStringLiteral("NoItemTooltip"), false).toBool();
    scrollPerPixel_ = settings.value(QStringLiteral("ScrollPerPixel"), true).toBool();
    wheelScroll_ = readWheelScroll(QSettings(filePath, QSettings::IniFormat));
    darkFilterMark_ = readDarkFilterMark(QSettings(filePath, QSettings::IniFormat));

    // override config in libfm's FmConfig
    bigIconSize_ = toIconSize(settings.value(QStringLiteral("BigIconSize"), 48).toInt(), Big);
    smallIconSize_ = toIconSize(settings.value(QStringLiteral("SmallIconSize"), 16).toInt(), Small);
    sidePaneIconSize_ = toIconSize(settings.value(QStringLiteral("SidePaneIconSize"), 16).toInt(), Small);
    thumbnailIconSize_ = toIconSize(settings.value(QStringLiteral("ThumbnailIconSize"), 96).toInt(), Thumbnail);

    folderViewCellMargins_ = (settings.value(QStringLiteral("FolderViewCellMargins"), QSize(3, 3)).toSize()
                              .expandedTo(QSize(0, 0))).boundedTo(QSize(48, 48));

    // detailed list columns
    customColumnWidths_ = settings.value(QStringLiteral("CustomColumnWidths"), QVariantList{258,144,120,80,180,180,100,100}).toList();
    // One-time migration of the PCManFM defaults this fork changed (saveFile always writes every key, so existing profiles
    // carry the OLD defaults): only when the profile predates the marker AND the value is still EXACTLY the old default
    // (256,144,120,80,180,180,100,100 / 128); anything the user set differently is kept. saveFile() writes the marker.
    QStringList migratedKeys;   // the file still holds the old value: the next save must write the new one (see persisted_)
    if(settings.value(QStringLiteral("ExplorerDefaultsVersion"), 0).toInt() < 2) {
        if(thumbnailIconSize_ == 128) {
            thumbnailIconSize_ = 96;
            migratedKeys << QStringLiteral("FolderView/ThumbnailIconSize");
        }
        const QList<int> oldWidths{256, 144, 120, 80, 180, 180, 100, 100};
        QList<int> cur;
        bool ok = true;
        for(const QVariant& v : std::as_const(customColumnWidths_)) {
            bool conv = false;
            cur << v.toInt(&conv);
            ok = ok && conv;
        }
        if(ok && cur == oldWidths) {
            customColumnWidths_ = QVariantList{258,144,120,80,180,180,100,100};
            migratedKeys << QStringLiteral("FolderView/CustomColumnWidths");
        }
    }
    if(settings.contains(QStringLiteral("HiddenColumns"))) hiddenColumns_ = settings.value(QStringLiteral("HiddenColumns")).toList();
    else setHiddenColumns(defaultHiddenColumns());

    settings.endGroup();

    settings.beginGroup(QStringLiteral("Places"));
    QStringList hiddenPlacesList = settings.value(QStringLiteral("HiddenPlaces")).toStringList();
    hiddenPlaces_ = QSet<QString>(hiddenPlacesList.begin(), hiddenPlacesList.end());
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Window"));
    fixedWindowWidth_ = settings.value(QStringLiteral("FixedWidth"), 1120).toInt();
    fixedWindowHeight_ = settings.value(QStringLiteral("FixedHeight"), 650).toInt();
    lastWindowWidth_ = settings.value(QStringLiteral("LastWindowWidth"), 1120).toInt();
    lastWindowHeight_ = settings.value(QStringLiteral("LastWindowHeight"), 650).toInt();
    lastWindowMaximized_ = settings.value(QStringLiteral("LastWindowMaximized"), false).toBool();
    rememberWindowSize_ = settings.value(QStringLiteral("RememberWindowSize"), true).toBool();
    alwaysShowTabs_ = settings.value(QStringLiteral("AlwaysShowTabs"), true).toBool();
    showTabClose_ = settings.value(QStringLiteral("ShowTabClose"), true).toBool();
    switchToNewTab_ = settings.value(QStringLiteral("SwitchToNewTab"), true).toBool();
    reopenLastTabs_ = settings.value(QStringLiteral("ReopenLastTabs"), false).toBool();
    tabPaths_ = settings.value(QStringLiteral("TabPaths")).toStringList();
    splitViewTabsNum_ = settings.value(QStringLiteral("SplitViewTabsNum")).toInt();
    splitterPos_ = settings.value(QStringLiteral("SplitterPos"), 180).toInt();
    navPaneWidth_ = settings.value(QStringLiteral("NavPaneWidth"), 0).toInt();
    if(navPaneWidth_ < 0 || navPaneWidth_ > 10000) navPaneWidth_ = 0;   // a hand-edited / corrupt value: back to the default
    detailsPaneVisible_ = settings.value(QStringLiteral("DetailsPaneVisible"), false).toBool();
    detailsPaneWidth_ = settings.value(QStringLiteral("DetailsPaneWidth"), 302).toInt();
    roundedWindowCorners_ = settings.value(QStringLiteral("RoundedWindowCorners"), true).toBool();
    sidePaneVisible_ = settings.value(QStringLiteral("SidePaneVisible"), true).toBool();
    sidePaneMode_ = sidePaneModeFromString(settings.value(QStringLiteral("SidePaneMode")).toString());
    showMenuBar_ = settings.value(QStringLiteral("ShowMenuBar"), false).toBool();
    splitView_ = settings.value(QStringLiteral("SplitView"), false).toBool();
    pathBarButtons_ = settings.value(QStringLiteral("PathBarButtons"), true).toBool();
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Search"));
    searchNameCaseInsensitive_ = settings.value(QStringLiteral("searchNameCaseInsensitive"), false).toBool();
    searchContentCaseInsensitive_ = settings.value(QStringLiteral("searchContentCaseInsensitive"), false).toBool();
    searchNameRegexp_ = settings.value(QStringLiteral("searchNameRegexp"), true).toBool();
    searchContentRegexp_ = settings.value(QStringLiteral("searchContentRegexp"), true).toBool();
    searchRecursive_ = settings.value(QStringLiteral("searchRecursive"), false).toBool();
    searchTextCache_ = settings.value(QStringLiteral("TextCache"), true).toBool();
    searchTextCacheMb_ = std::clamp(settings.value(QStringLiteral("TextCacheMaxMB"), 256).toInt(), 16, 16384);
    searchIdleRefresh_ = settings.value(QStringLiteral("IdleRefresh"), false).toBool();
    searchhHidden_ = settings.value(QStringLiteral("searchhHidden"), false).toBool();
    maxSearchHistory_ = std::clamp(settings.value(QStringLiteral("MaxSearchHistory"), 0).toInt(), 0, 50);
    namePatterns_ = settings.value(QStringLiteral("NamePatterns")).toStringList();
    namePatterns_.removeDuplicates();
    contentPatterns_ = settings.value(QStringLiteral("ContentPatterns")).toStringList();
    contentPatterns_.removeDuplicates();
    settings.endGroup();

    resetMark_ = settings.value(kResetMarkKey).toString();

    ChangedKeysWriter loaded;
    writeValues(loaded);
    persisted_ = loaded.current();
    for(const QString& key : std::as_const(migratedKeys)) {
        persisted_.remove(key);
    }
    // A value the loader normalised (clamped size, unknown theme name read as the default, "Windows" in another case, ...) is not what the file says:
    // it is ours to write at the next save, as it always was.
    const QSettings onDisk(filePath, QSettings::IniFormat);
    for(auto it = persisted_.begin(); it != persisted_.end();) {
        if(onDisk.contains(it.key()) && !sameAsOnDisk(onDisk.value(it.key()), it.value())) it = persisted_.erase(it);
        else ++it;
    }
    persistedFile_ = filePath;
    diskStamp_ = stamp;
    return true;
}

template<class Writer>
void Settings::writeValues(Writer& settings) {

    settings.beginGroup(QStringLiteral("System"));
    settings.setValue(QStringLiteral("FallbackIconThemeName"), fallbackIconThemeName_);
    settings.setValue(QStringLiteral("SuCommand"), suCommand_);
    settings.setValue(QStringLiteral("Terminal"), terminal_);
    settings.setValue(QStringLiteral("Archiver"), archiver_);
    settings.setValue(QStringLiteral("SIUnit"), siUnit_);

    settings.setValue(QStringLiteral("OnlyUserTemplates"), onlyUserTemplates_);
    settings.setValue(QStringLiteral("TemplateTypeOnce"), templateTypeOnce_);
    settings.setValue(QStringLiteral("TemplateRunApp"), templateRunApp_);

    settings.endGroup();

    settings.beginGroup(QStringLiteral("Appearance"));
    settings.remove(QStringLiteral("IconSet"));   // the old "clean" theme key
    settings.setValue(QStringLiteral("IconTheme"), windowsIconTheme_ ? QStringLiteral("windows") : QStringLiteral("fluent"));
    settings.setValue(QStringLiteral("PreferDownloadedIcons"), preferDownloadedIcons_);
    settings.setValue(QStringLiteral("Theme"), ExplorerTheme::toString(themePreference_));
    settings.endGroup();

    settings.beginGroup(QStringLiteral("UI"));
    settings.setValue(QStringLiteral("Language"), language_);
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Behavior"));
    settings.setValue(QStringLiteral("ClassicContextMenu"), classicContextMenu_);
    settings.setValue(QStringLiteral("CenteredStatusInfo"), centeredStatusInfo_);
    settings.setValue(QStringLiteral("NewTabOpensHome"), newTabOpensHome_);
    settings.setValue(QStringLiteral("SingleWindowMode"), singleWindowMode_);
    settings.setValue(QStringLiteral("BookmarkOpenMethod"), QString::fromUtf8(bookmarkOpenMethodToString(bookmarkOpenMethod_)));
    // settings for use with libfm
    settings.setValue(QStringLiteral("UseTrash"), useTrash_);
    settings.setValue(QStringLiteral("OpenActivatedFoldersInNewWindow"), openActivatedFoldersInNewWindow_);
    settings.setValue(QStringLiteral("SingleClick"), singleClick_);
    settings.setValue(QStringLiteral("AutoSelectionDelay"), autoSelectionDelay_);
    settings.setValue(QStringLiteral("CtrlRightClick"), ctrlRightClick_);
    settings.setValue(QStringLiteral("ConfirmDelete"), confirmDelete_);
    settings.setValue(QStringLiteral("NoUsbTrash"), noUsbTrash_);
    settings.setValue(QStringLiteral("ConfirmTrash"), confirmTrash_);
    settings.setValue(QStringLiteral("ConfirmDeleteYesDefault"), confirmDeleteYesDefault_);
    settings.setValue(QStringLiteral("QuickExec"), quickExec_);
    settings.setValue(QStringLiteral("SelectNewFiles"), selectNewFiles_);
    settings.setValue(QStringLiteral("RecentFilesNumber"), recentFilesNumber_);
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Desktop"));
    settings.setValue(QStringLiteral("ScreenNames"), screenNames_);
    settings.setValue(QStringLiteral("WallpaperMode"), QString::fromUtf8(wallpaperModeToString(wallpaperMode_)));
    settings.setValue(QStringLiteral("Wallpaper"), wallpaper_);
    settings.setValue(QStringLiteral("WallpaperDialogSize"), wallpaperDialogSize_);
    settings.setValue(QStringLiteral("WallpaperDialogSplitterPos"), wallpaperDialogSplitterPos_);
    settings.setValue(QStringLiteral("LastSlide"), lastSlide_);
    settings.setValue(QStringLiteral("WallpaperDirectory"), wallpaperDir_);
    settings.setValue(QStringLiteral("SlideShowInterval"), slideShowInterval_);
    settings.setValue(QStringLiteral("WallpaperRandomize"), wallpaperRandomize_);
    settings.setValue(QStringLiteral("TransformWallpaper"), transformWallpaper_);
    settings.setValue(QStringLiteral("PerScreenWallpaper"), perScreenWallpaper_);
    settings.setValue(QStringLiteral("BgColor"), desktopBgColor_.name());
    settings.setValue(QStringLiteral("FgColor"), desktopFgColor_.name());
    settings.setValue(QStringLiteral("ShadowColor"), desktopShadowColor_.name());
    settings.setValue(QStringLiteral("Font"), desktopFont_.toString());
    settings.setValue(QStringLiteral("DesktopIconSize"), desktopIconSize_);
    settings.setValue(QStringLiteral("DesktopShortcuts"), desktopShortcuts_);
    settings.setValue(QStringLiteral("ShowHidden"), desktopShowHidden_);

    // X11
    settings.setValue(QStringLiteral("HideItems"), desktopHideItems_);
    // Wayland
    for(const auto& screenName : std::as_const(screenNames_)) {
        settings.setChoice(QStringLiteral("HideItems-%1").arg(screenName), desktopHideItemsOnScreens_.value(screenName, false), false);   // (missing = shown: not put back after a reset)
    }

    settings.setValue(QStringLiteral("SortOrder"), QString::fromUtf8(sortOrderToString(desktopSortOrder_)));
    settings.setValue(QStringLiteral("SortColumn"), QString::fromUtf8(sortColumnToString(desktopSortColumn_)));
    settings.setValue(QStringLiteral("SortFolderFirst"), desktopSortFolderFirst_);
    settings.setValue(QStringLiteral("SortHiddenLast"), desktopSortHiddenLast_);
    settings.setValue(QStringLiteral("NoItemTooltip"), desktopNoTooltip_);
    settings.setValue(QStringLiteral("DesktopCellMargins"), desktopCellMargins_);
    QList<QVariant> l{workAreaMargins_.left(),
                      workAreaMargins_.top(),
                      workAreaMargins_.right(),
                      workAreaMargins_.bottom()};
    settings.setValue(QStringLiteral("WorkAreaMargins"), l);
    settings.setValue(QStringLiteral("OpenWithDefaultFileManager"), openWithDefaultFileManager_);
    settings.setValue(QStringLiteral("AllSticky"), allSticky_);
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Volume"));
    settings.setValue(QStringLiteral("MountOnStartup"), mountOnStartup_);
    settings.setValue(QStringLiteral("MountRemovable"), mountRemovable_);
    settings.setValue(QStringLiteral("AutoRun"), autoRun_);
    settings.setValue(QStringLiteral("CloseOnUnmount"), closeOnUnmount_);
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Thumbnail"));
    settings.setValue(QStringLiteral("ShowThumbnails"), showThumbnails_);
    settings.setValue(QStringLiteral("MaxThumbnailFileSize"), maxThumbnailFileSize());
    settings.setValue(QStringLiteral("MaxExternalThumbnailFileSize"), maxExternalThumbnailFileSize());
    settings.setValue(QStringLiteral("ThumbnailLocalFilesOnly"), thumbnailLocalFilesOnly());
    settings.setValue(QStringLiteral("CacheEnabled"), thumbnailCacheEnabled());
    settings.endGroup();

    settings.beginGroup(QStringLiteral("FolderView"));
    // (Mode, ExplorerMode, SortColumn and SortOrder, the last view and sort used of 0.4.1 and older, stay in the file as they are.)
    settings.setChoice(QStringLiteral("DefaultView"), QString::fromLatin1(folderViewDefault_.mode), QString::fromLatin1(factoryFolderViewDefault().mode));
    settings.setChoice(QStringLiteral("DefaultIconSize"), folderViewDefault_.iconPx, 0);
    settings.setChoice(QStringLiteral("DefaultSortColumn"), QString::fromLatin1(sortColumnToString(folderViewDefault_.sortColumn)), QString::fromLatin1(sortColumnToString(factoryFolderViewDefault().sortColumn)));
    settings.setChoice(QStringLiteral("DefaultSortOrder"), QString::fromLatin1(sortOrderToString(folderViewDefault_.sortOrder)), QString::fromLatin1(sortOrderToString(factoryFolderViewDefault().sortOrder)));
    settings.setValue(QStringLiteral("RememberViews"), rememberFolderViews_);
    settings.setValue(QStringLiteral("ShowHidden"), showHidden_);
    settings.setValue(QStringLiteral("SortFolderFirst"), sortFolderFirst_);
    settings.setValue(QStringLiteral("SortHiddenLast"), sortHiddenLast_);
    settings.setValue(QStringLiteral("SortCaseSensitive"), sortCaseSensitive_);
    settings.setValue(QStringLiteral("ShowFilter"), showFilter_);

    settings.setValue(QStringLiteral("BackupAsHidden"), backupAsHidden_);
    settings.setValue(QStringLiteral("ShowFullNames"), showFullNames_);
    settings.setValue(QStringLiteral("ShadowHidden"), shadowHidden_);
    settings.setValue(QStringLiteral("NoItemTooltip"), noItemTooltip_);
    settings.setValue(QStringLiteral("ScrollPerPixel"), scrollPerPixel_);
    const ExplorerScroll::Choice wheel;
    settings.setChoice(QStringLiteral("WheelScroll"), wheelMode(wheelScroll_), wheelMode(wheel));
    settings.setChoice(QStringLiteral("WheelLines"), wheelScroll_.lines, wheel.lines);
    settings.setChoice(QStringLiteral("WheelPage"), wheelScroll_.page, wheel.page);
    settings.setChoice(QStringLiteral("WheelSmooth"), wheelScroll_.smooth, wheel.smooth);
    settings.setChoice(QStringLiteral("WheelSpeed"), wheelScroll_.speed, wheel.speed);
    settings.setChoice(QStringLiteral("SmoothScrolling"), wheelScroll_.classic, wheel.classic);
    settings.setChoice(QStringLiteral("DarkFilterMark"), darkFilterMark_, false);

    // override config in libfm's FmConfig
    settings.setValue(QStringLiteral("BigIconSize"), bigIconSize_);
    settings.setValue(QStringLiteral("SmallIconSize"), smallIconSize_);
    settings.setValue(QStringLiteral("SidePaneIconSize"), sidePaneIconSize_);
    settings.setValue(QStringLiteral("ThumbnailIconSize"), thumbnailIconSize_);

    settings.setValue(QStringLiteral("FolderViewCellMargins"), folderViewCellMargins_);

    // detailed list columns
    settings.setValue(QStringLiteral("CustomColumnWidths"), customColumnWidths_);
    settings.setValue(QStringLiteral("ExplorerDefaultsVersion"), 2);
    QList<int> columns = getHiddenColumns();
    std::sort(columns.begin(), columns.end());
    QList<QVariant> hiddenColumns;
    for(int i = 0; i < columns.size(); ++i) {
        hiddenColumns << QVariant(columns.at(i));
    }
    settings.setValue(QStringLiteral("HiddenColumns"), hiddenColumns);

    settings.endGroup();

    // ([Places] HiddenPlaces is only read here. ExplorerQuickAccess writes it, one place at a time over what the file says: written from this copy, a
    // process that had not heard of another one's change would undo it.)

    settings.beginGroup(QStringLiteral("Window"));
    settings.setValue(QStringLiteral("FixedWidth"), fixedWindowWidth_);
    settings.setValue(QStringLiteral("FixedHeight"), fixedWindowHeight_);
    settings.setValue(QStringLiteral("LastWindowWidth"), lastWindowWidth_);
    settings.setValue(QStringLiteral("LastWindowHeight"), lastWindowHeight_);
    settings.setValue(QStringLiteral("LastWindowMaximized"), lastWindowMaximized_);
    settings.setValue(QStringLiteral("RememberWindowSize"), rememberWindowSize_);
    settings.setValue(QStringLiteral("AlwaysShowTabs"), alwaysShowTabs_);
    settings.setValue(QStringLiteral("ShowTabClose"), showTabClose_);
    settings.setValue(QStringLiteral("SwitchToNewTab"), switchToNewTab_);
    settings.setValue(QStringLiteral("ReopenLastTabs"), reopenLastTabs_);
    settings.setValue(QStringLiteral("TabPaths"), tabPaths_);
    settings.setValue(QStringLiteral("SplitViewTabsNum"), splitViewTabsNum_);
    settings.setValue(QStringLiteral("SplitterPos"), splitterPos_);
    settings.setValue(QStringLiteral("NavPaneWidth"), navPaneWidth_);
    settings.setValue(QStringLiteral("DetailsPaneVisible"), detailsPaneVisible_);
    settings.setValue(QStringLiteral("DetailsPaneWidth"), detailsPaneWidth_);
    settings.setValue(QStringLiteral("RoundedWindowCorners"), roundedWindowCorners_);
    settings.setValue(QStringLiteral("SidePaneVisible"), sidePaneVisible_);
    settings.setValue(QStringLiteral("SidePaneMode"), QString::fromUtf8(sidePaneModeToString(sidePaneMode_)));
    settings.setValue(QStringLiteral("ShowMenuBar"), showMenuBar_);
    settings.setValue(QStringLiteral("SplitView"), splitView_);
    settings.setValue(QStringLiteral("PathBarButtons"), pathBarButtons_);
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Search"));
    settings.setValue(QStringLiteral("searchNameCaseInsensitive"), searchNameCaseInsensitive_);
    settings.setValue(QStringLiteral("searchContentCaseInsensitive"), searchContentCaseInsensitive_);
    settings.setValue(QStringLiteral("searchNameRegexp"), searchNameRegexp_);
    settings.setValue(QStringLiteral("searchContentRegexp"), searchContentRegexp_);
    settings.setValue(QStringLiteral("searchRecursive"), searchRecursive_);
    settings.setValue(QStringLiteral("TextCache"), searchTextCache_);
    settings.setValue(QStringLiteral("TextCacheMaxMB"), searchTextCacheMb_);
    settings.setValue(QStringLiteral("IdleRefresh"), searchIdleRefresh_);
    settings.setValue(QStringLiteral("searchhHidden"), searchhHidden_);
    settings.setValue(QStringLiteral("MaxSearchHistory"), maxSearchHistory_);
    settings.setValue(QStringLiteral("NamePatterns"), namePatterns_);
    settings.setValue(QStringLiteral("ContentPatterns"), contentPatterns_);
    settings.endGroup();
}

bool Settings::saveFile(QString filePath, bool deferSync) {
    std::unique_ptr<QSettings> filled(new QSettings(filePath, QSettings::IniFormat));
    // Another file than the one this process read (a save under another profile name) is written whole.
    const bool patch = filePath == persistedFile_;
    ChangedKeysWriter writer(filled.get(), patch ? &persisted_ : nullptr);
    writeValues(writer);

    // save per-folder settings
    Fm::FolderConfig::saveCache();

    // A deferred write lands later: the stamp stays that of the file as it is now, and the writer's replacement is then read once (it says what this
    // process holds). After a write of its own right here the stamp is unknown, so the next refresh reads the file once.
    const auto remember = [&] {
        persisted_ = writer.current();
        if(!deferSync || filePath != persistedFile_) diskStamp_ = {};
        persistedFile_ = filePath;
    };
    if(deferSync) {   // the writer thread syncs and deletes it; the status of a deferred write is not known here
        const bool fine = filled->status() == QSettings::NoError;
        if(fine) remember();
        ExplorerAsyncSave::adoptSettings(filled.release());
        return fine;
    }
    filled->sync();
    const bool fine = filled->status() == QSettings::NoError;
    if(fine) remember();
    return fine;
}

void Settings::setRecentFilesNumber(int n) {
    n = std::clamp(n, 0, 50);
    if(n == recentFilesNumber_) return;   // (OK in Preferences after a reset, which leaves the list alone, is not the choice of 0)
    recentFilesNumber_ = n;
    if(recentFilesNumber_ == 0) {
        clearRecentFiles();
    }
    else if(!recentFilesKnown_) {
        loadRecentFiles();
    }
}

void Settings::clearRecentFiles() {
    recentFilesKnown_ = true;
    recentFiles_.clear();
    saveRecentFiles();
}

void Settings::addRecentFile(const QString& file) {
    if(recentFilesNumber_ > 0) {
        recentFiles_.removeAll(file);
        recentFiles_.prepend(file);
        while(recentFiles_.size() > recentFilesNumber_)
            recentFiles_.removeLast();
    }
}

void Settings::loadRecentFiles() {
    recentFilesKnown_ = recentFilesNumber_ > 0;
    if(recentFilesNumber_ == 0) {
        return;
    }
    // load only from the user-specific ppath
    QString fileName = profileDir(profileName_) + QStringLiteral("/recent-files.conf");
    QSettings settings(fileName, QSettings::IniFormat);

    settings.beginGroup(QStringLiteral("Recent"));
    recentFiles_ = settings.value(QStringLiteral("Files")).toStringList();
    settings.endGroup();

    recentFiles_.removeAll(QString());
    recentFiles_.removeDuplicates();
    while(recentFiles_.count() > recentFilesNumber_) {
        recentFiles_.removeLast();
    }
}

void Settings::saveRecentFiles(bool deferSync) {
    if(!recentFilesKnown_) return;   // the option is 0 and the list, if there is one, was not read
    QString fileName = profileDir(profileName_) + QStringLiteral("/recent-files.conf");
    if(deferSync) {
        auto* settings = new QSettings(fileName, QSettings::IniFormat);
        settings->beginGroup(QStringLiteral("Recent"));
        settings->setValue(QStringLiteral("Files"), recentFiles_);
        settings->endGroup();
        ExplorerAsyncSave::adoptSettings(settings);
        return;
    }
    QSettings settings(fileName, QSettings::IniFormat);

    settings.beginGroup(QStringLiteral("Recent"));
    settings.setValue(QStringLiteral("Files"), recentFiles_);
    settings.endGroup();
}

void Settings::clearSearchHistory() {
    namePatterns_.clear();
    contentPatterns_.clear();
}

void Settings::setMaxSearchHistory(int max) {
    if(max == maxSearchHistory_) return;   // (as in setRecentFilesNumber)
    maxSearchHistory_ = std::max(max, 0);
    if(maxSearchHistory_ == 0) {
        namePatterns_.clear();
        contentPatterns_.clear();
    }
    else {
        while(namePatterns_.size() > maxSearchHistory_) {
            namePatterns_.removeLast();
        }
        while(contentPatterns_.size() > maxSearchHistory_) {
            contentPatterns_.removeLast();
        }
    }
}

void Settings::addNamePattern(const QString& pattern) {
    if(maxSearchHistory_ == 0 || pattern.isEmpty()
       // "*" is too trivial with a regex search
       || (searchNameRegexp_ && pattern == QLatin1String("*"))) {
        return;
    }
    namePatterns_.removeOne(pattern);
    namePatterns_.prepend(pattern);
    while(namePatterns_.size() > maxSearchHistory_) {
        namePatterns_.removeLast();
    }
}

void Settings::addContentPattern(const QString& pattern) {
    if(maxSearchHistory_ == 0 || pattern.isEmpty()
       || (searchContentRegexp_ && pattern == QLatin1String("*"))) {
        return;
    }
    contentPatterns_.removeOne(pattern);
    contentPatterns_.prepend(pattern);
    while(contentPatterns_.size() > maxSearchHistory_) {
        contentPatterns_.removeLast();
    }
}

const QList<int> & Settings::iconSizes(IconType type) {
    static const QList<int> sizes_big = {96, 72, 64, 48, 32};
    static const QList<int> sizes_thumbnail = {256, 224, 192, 160, 128, 96, 64};
    static const QList<int> sizes_small = {48, 32, 24, 22, 16};
    switch(type) {
    case Big:
        return sizes_big;
        break;
    case Thumbnail:
        return sizes_thumbnail;
        break;
    case Small:
    default:
        return sizes_small;
        break;
    }
}

int Settings::toIconSize(int size, IconType type) const {
    const QList<int> & sizes = iconSizes(type);
    for (const auto & s : sizes) {
        if(size >= s) {
            return s;
        }
    }
    return sizes.back();
}

static const char* bookmarkOpenMethodToString(OpenDirTargetType value) {
    switch(value) {
    case OpenInCurrentTab:
    default:
        return "current_tab";
    case OpenInNewTab:
        return "new_tab";
    case OpenInNewWindow:
        return "new_window";
    case OpenInLastActiveWindow:
        return "last_window";
    }
    return "";
}

static OpenDirTargetType bookmarkOpenMethodFromString(const QString str) {

    if(str == QStringLiteral("new_tab")) {
        return OpenInNewTab;
    }
    else if(str == QStringLiteral("new_window")) {
        return OpenInNewWindow;
    }
    else if(str == QStringLiteral("last_window")) {
        return OpenInLastActiveWindow;
    }
    return OpenInCurrentTab;
}

static const char* viewModeToString(Fm::FolderView::ViewMode value) {
    const char* ret;
    switch(value) {
    case Fm::FolderView::IconMode:
    default:
        ret = "icon";
        break;
    case Fm::FolderView::CompactMode:
        ret = "compact";
        break;
    case Fm::FolderView::DetailedListMode:
        ret = "detailed";
        break;
    case Fm::FolderView::ThumbnailMode:
        ret = "thumbnail";
        break;
    }
    return ret;
}

Fm::FolderView::ViewMode viewModeFromString(const QString str) {
    Fm::FolderView::ViewMode ret;
    if(str == QLatin1String("icon")) {
        ret = Fm::FolderView::IconMode;
    }
    else if(str == QLatin1String("compact")) {
        ret = Fm::FolderView::CompactMode;
    }
    else if(str == QLatin1String("detailed")) {
        ret = Fm::FolderView::DetailedListMode;
    }
    else if(str == QLatin1String("thumbnail")) {
        ret = Fm::FolderView::ThumbnailMode;
    }
    else {
        ret = Fm::FolderView::IconMode;
    }
    return ret;
}

static const char* sortOrderToString(Qt::SortOrder order) {
    return (order == Qt::DescendingOrder ? "descending" : "ascending");
}

static Qt::SortOrder sortOrderFromString(const QString str) {
    return (str == QLatin1String("descending") ? Qt::DescendingOrder : Qt::AscendingOrder);
}

static const char* sortColumnToString(Fm::FolderModel::ColumnId value) {
    const char* ret;
    switch(value) {
    case Fm::FolderModel::ColumnFileName:
    default:
        ret = "name";
        break;
    case Fm::FolderModel::ColumnFileType:
        ret = "type";
        break;
    case Fm::FolderModel::ColumnFileSize:
        ret = "size";
        break;
    case Fm::FolderModel::ColumnFileMTime:
        ret = "mtime";
        break;
    case Fm::FolderModel::ColumnFileCrTime:
        ret = "crtime";
        break;
    case Fm::FolderModel::ColumnFileDTime:
        ret = "dtime";
        break;
    case Fm::FolderModel::ColumnFileOwner:
        ret = "owner";
        break;
    case Fm::FolderModel::ColumnFileGroup:
        ret = "group";
        break;
    }
    return ret;
}

static Fm::FolderModel::ColumnId sortColumnFromString(const QString str) {
    Fm::FolderModel::ColumnId ret;
    if(str == QLatin1String("name")) {
        ret = Fm::FolderModel::ColumnFileName;
    }
    else if(str == QLatin1String("type")) {
        ret = Fm::FolderModel::ColumnFileType;
    }
    else if(str == QLatin1String("size")) {
        ret = Fm::FolderModel::ColumnFileSize;
    }
    else if(str == QLatin1String("mtime")) {
        ret = Fm::FolderModel::ColumnFileMTime;
    }
    else if(str == QLatin1String("crtime")) {
        ret = Fm::FolderModel::ColumnFileCrTime;
    }
    else if(str == QLatin1String("dtime")) {
        ret = Fm::FolderModel::ColumnFileDTime;
    }
    else if(str == QLatin1String("owner")) {
        ret = Fm::FolderModel::ColumnFileOwner;
    }
    else if(str == QLatin1String("group")) {
        ret = Fm::FolderModel::ColumnFileGroup;
    }
    else {
        ret = Fm::FolderModel::ColumnFileName;
    }
    return ret;
}

static const char* wallpaperModeToString(int value) {
    const char* ret;
    switch(value) {
    case 0:
    default:
        ret = "none";
        break;
    case 1:
        ret = "stretch";
        break;
    case 2:
        ret = "fit";
        break;
    case 3:
        ret = "center";
        break;
    case 4:
        ret = "tile";
        break;
    case 5:
        ret = "zoom";
        break;
    }
    return ret;
}

int Settings::wallpaperModeFromString(const QString str) {
    int ret;
    if(str == QLatin1String("stretch")) {
        ret = 1;
    }
    else if(str == QLatin1String("fit")) {
        ret = 2;
    }
    else if(str == QLatin1String("center")) {
        ret = 3;
    }
    else if(str == QLatin1String("tile")) {
        ret = 4;
    }
    else if(str == QLatin1String("zoom")) {
        ret = 5;
    }
    else {
        ret = 0;
    }
    return ret;
}

static const char* sidePaneModeToString(Fm::SidePane::Mode value) {
    const char* ret;
    switch(value) {
    case Fm::SidePane::ModePlaces:
    default:
        ret = "places";
        break;
    case Fm::SidePane::ModeDirTree:
        ret = "dirtree";
        break;
    case Fm::SidePane::ModeNone:
        ret = "none";
        break;
    }
    return ret;
}

static Fm::SidePane::Mode sidePaneModeFromString(const QString& str) {
    Fm::SidePane::Mode ret;
    if(str == QLatin1String("none")) {
        ret = Fm::SidePane::ModeNone;
    }
    else if(str == QLatin1String("dirtree")) {
        ret = Fm::SidePane::ModeDirTree;
    }
    else {
        ret = Fm::SidePane::ModePlaces;
    }
    return ret;
}

void Settings::setTerminal(QString terminalCommand) {
    terminal_ = terminalCommand;
    // p13: libfm's own terminal launches ("Open with" programs with Terminal=true) get the terminal that is really installed (the configured
    // one, else the fallback of "Open in Terminal"), by its program name; the setting keeps what the user wrote. libfm only knows the
    // emulators of its terminals.list: others still end in its hard-coded xterm (docs/fidelity/open-in-terminal.md).
    const QString effective = explorerChooseTerminal(terminal_);
    QString name = effective.isEmpty() ? terminal_ : QProcess::splitCommand(effective).value(0, effective);
    if(!effective.isEmpty()) {
        // the real emulator behind a link (x-terminal-emulator -> win11terminal), when PATH reaches that same file by its own name: libfm
        // then uses its terminals.list entry (libfm-qt patch 0012 adds win11terminal and x-terminal-emulator, and runs a name it does not
        // know with "-e" instead of a hard-coded xterm)
        const QString program = explorerResolveProgram(name);
        const QString kind = program.isEmpty() ? QString() : explorerTerminalKind(program);
        if(!kind.isEmpty() && kind != QFileInfo(name).fileName()) {
            const QString direct = explorerResolveProgram(kind);
            if(!direct.isEmpty() && QFileInfo(direct).canonicalFilePath() == QFileInfo(program).canonicalFilePath()) name = kind;
        }
    }
    Fm::setDefaultTerminal(name.toStdString());
}


// per-folder settings
FolderSettings Settings::loadFolderSettings(const Fm::FilePath& path) const {
    FolderSettings settings;
    Fm::FolderConfig cfg(path);
    bool customized = !cfg.isEmpty();
    Fm::FilePath inheritedPath;
    if(!customized
       && !path.isParentOf(path)) { // WARNING: menu://applications/ is its own parent
        inheritedPath = path.parent();
        while(inheritedPath.isValid()) {
            Fm::GErrorPtr err;
            cfg.close(err);
            cfg.open(inheritedPath);
            if(!cfg.isEmpty()) {
                bool recursive;
                if(cfg.getBoolean("Recursive", &recursive) && recursive) {
                    break;
                }
            }
            if(inheritedPath.isParentOf(inheritedPath)) {
                inheritedPath = Fm::FilePath(); // invalidate it
                break;
            }
            inheritedPath = inheritedPath.parent();
        }
    }
    if(!customized && !inheritedPath.isValid()) {
        // the folder is not customized and does not inherit settings; use the general settings
        settings.setSortOrder(folderViewDefault_.sortOrder);
        settings.setSortColumn(folderViewDefault_.sortColumn);
        settings.setViewMode(explorerViewModeSpec(folderViewDefault_.mode.constData())->libfmMode);
        settings.setShowHidden(showHidden());
        settings.setSortFolderFirst(sortFolderFirst());
        settings.setSortHiddenLast(sortHiddenLast());
        settings.setSortCaseSensitive(sortCaseSensitive());
    }
    else {
        // either the folder is customized or it inherits settings; load folder-specific settings
        if(!inheritedPath.isValid()) {
            settings.setCustomized(true);
        }
        else {
            settings.seInheritedPath(inheritedPath);
        }

        char* str;
        // load sorting
        str = cfg.getString("SortOrder");
        if(str != nullptr) {
            settings.setSortOrder(sortOrderFromString(QString::fromUtf8(str)));
            g_free(str);
        }

        str = cfg.getString("SortColumn");
        if(str != nullptr) {
            settings.setSortColumn(sortColumnFromString(QString::fromUtf8(str)));
            g_free(str);
        }

        str = cfg.getString("ViewMode");
        if(str != nullptr) {
            // set view mode
            settings.setViewMode(viewModeFromString(QString::fromUtf8(str)));
            g_free(str);
        }

        bool show_hidden;
        if(cfg.getBoolean("ShowHidden", &show_hidden)) {
            settings.setShowHidden(show_hidden);
        }

        bool folder_first;
        if(cfg.getBoolean("SortFolderFirst", &folder_first)) {
            settings.setSortFolderFirst(folder_first);
        }

        bool hidden_last;
        if(cfg.getBoolean("SortHiddenLast", &hidden_last)) {
            settings.setSortHiddenLast(hidden_last);
        }

        bool case_sensitive;
        if(cfg.getBoolean("SortCaseSensitive", &case_sensitive)) {
            settings.setSortCaseSensitive(case_sensitive);
        }

        bool recursive;
        if(cfg.getBoolean("Recursive", &recursive)) {
            settings.setRecursive(recursive);
        }
    }
    return settings;
}

void Settings::saveFolderSettings(const Fm::FilePath& path, const FolderSettings& settings) {
    if(path) {
        // ensure that we have the libfm dir
        QString dirName = xdgUserConfigDir() + QStringLiteral("/libfm");
        QDir().mkpath(dirName);  // if libfm config dir does not exist, create it

        Fm::FolderConfig cfg(path);
        cfg.setString("SortOrder", sortOrderToString(settings.sortOrder()));
        cfg.setString("SortColumn", sortColumnToString(settings.sortColumn()));
        cfg.setString("ViewMode", viewModeToString(settings.viewMode()));
        cfg.setBoolean("ShowHidden", settings.showHidden());
        cfg.setBoolean("SortFolderFirst", settings.sortFolderFirst());
        cfg.setBoolean("SortHiddenLast", settings.sortHiddenLast());
        cfg.setBoolean("SortCaseSensitive", settings.sortCaseSensitive());
        cfg.setBoolean("Recursive", settings.recursive());
    }
}

void Settings::clearFolderSettings(const Fm::FilePath& path) const {
    if(path) {
        Fm::FolderConfig cfg(path);
        cfg.purge();
    }
}


} // namespace PCManFM
