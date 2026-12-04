// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerappicons.h"
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/mimetype.h>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QImage>
#include <QImageReader>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QThread>
#include <QTimer>
#include <QVector>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <gio/gio.h>
#include <pthread.h>

namespace PCManFM {
namespace ExplorerAppIcons {
namespace {

quint64 g_nameGeneration = 1;   // bumped (GUI thread only) when any type's application name changed or the table was dropped: texts cached from it are stale

// ---------------------------------------------------------------- the icon files of an application in the system theme

// One icon file of the theme (freedesktop icon theme specification, "Directory Layout"): where it is and how its directory sizes it.
struct Candidate {
    QString path;
    int size = 0;
    int scale = 1;
    int minSize = 0;
    int maxSize = 0;
    int threshold = 2;
    char type = 'T';   // F(ixed), S(calable), T(hreshold)
    bool svg = false;
    bool operator==(const Candidate& o) const { return path == o.path && size == o.size && scale == o.scale && type == o.type; }
};

// What the worker learned about the default application of a type.
struct Spec {
    QString desktopId;       // empty: the type has no application
    QString appName;         // Name= of the .desktop file (empty: none; then the Type column shows no application)
    QString themedName;      // the Icon= name when the theme has no file for it (hicolor and the pixmaps still may: QIcon::fromTheme)
    QString absolutePath;    // Icon=/some/file.png
    QVector<Candidate> candidates;
    bool operator==(const Spec& o) const { return desktopId == o.desktopId && appName == o.appName && themedName == o.themedName && absolutePath == o.absolutePath && candidates == o.candidates; }
    bool hasApp() const { return !desktopId.isEmpty(); }
};

struct Dir {
    QString rel;
    int size = 0;
    int scale = 1;
    int minSize = 0;
    int maxSize = 0;
    int threshold = 2;
    char type = 'T';
};

struct Theme {
    QString name;
    QStringList roots;   // every <search path>/<name> that exists
    QVector<Dir> dirs;   // only the directories that hold application icons
};

// Minimal index.theme reader: [section] key=value, nothing else of the format is needed.
QHash<QString, QHash<QString, QString>> readIni(const QString& path) {
    QHash<QString, QHash<QString, QString>> out;
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) return out;
    QString section;
    const QByteArray data = f.readAll();
    for(const QByteArray& raw : data.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if(line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
        if(line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) { section = line.mid(1, line.size() - 2); continue; }
        const int eq = line.indexOf(QLatin1Char('='));
        if(eq > 0) out[section].insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return out;
}

QStringList searchPaths() {
    QStringList paths;
    const QString home = QDir::homePath();
    if(!home.isEmpty()) paths << home + QStringLiteral("/.icons");
    const QStringList data = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    for(const QString& d : data) paths << d + QStringLiteral("/icons");
    paths.removeDuplicates();
    return paths;
}

// The theme and the themes it inherits from, in lookup order, hicolor last (as the specification says).
QVector<Theme> themeChain(const QString& first, const QStringList& paths) {
    QVector<Theme> chain;
    QStringList queue;
    if(!first.isEmpty()) queue << first;
    QSet<QString> seen;
    bool hicolorSeen = false;
    for(int i = 0; i < queue.size() && chain.size() < 12; ++i) {
        const QString name = queue.at(i);
        if(seen.contains(name)) continue;
        seen.insert(name);
        Theme theme;
        theme.name = name;
        QHash<QString, QHash<QString, QString>> ini;
        for(const QString& p : paths) {
            const QString root = p + QLatin1Char('/') + name;
            if(!QFileInfo(root).isDir()) continue;
            theme.roots << root;
            if(ini.isEmpty()) ini = readIni(root + QStringLiteral("/index.theme"));
        }
        if(theme.roots.isEmpty()) { if(name == QLatin1String("hicolor")) hicolorSeen = true; continue; }
        const auto head = ini.value(QStringLiteral("Icon Theme"));
        QStringList dirNames = head.value(QStringLiteral("Directories")).split(QLatin1Char(','), Qt::SkipEmptyParts);
        dirNames << head.value(QStringLiteral("ScaledDirectories")).split(QLatin1Char(','), Qt::SkipEmptyParts);
        for(const QString& rel : dirNames) {
            const auto sec = ini.value(rel.trimmed());
            const QString context = sec.value(QStringLiteral("Context"));
            // Application icons live in the "Applications" context; a theme without Context keys names them ".../apps/..."
            if(!(context == QLatin1String("Applications") || (context.isEmpty() && rel.contains(QLatin1String("apps"))))) continue;
            Dir d;
            d.rel = rel.trimmed();
            d.size = sec.value(QStringLiteral("Size")).toInt();
            d.scale = qMax(1, sec.value(QStringLiteral("Scale"), QStringLiteral("1")).toInt());
            const QString type = sec.value(QStringLiteral("Type"), QStringLiteral("Threshold"));
            d.type = type == QLatin1String("Fixed") ? 'F' : type == QLatin1String("Scalable") ? 'S' : 'T';
            d.minSize = sec.contains(QStringLiteral("MinSize")) ? sec.value(QStringLiteral("MinSize")).toInt() : d.size;
            d.maxSize = sec.contains(QStringLiteral("MaxSize")) ? sec.value(QStringLiteral("MaxSize")).toInt() : d.size;
            d.threshold = sec.contains(QStringLiteral("Threshold")) ? sec.value(QStringLiteral("Threshold")).toInt() : 2;
            theme.dirs << d;
        }
        if(name == QLatin1String("hicolor")) hicolorSeen = true;
        chain << theme;
        const QStringList parents = head.value(QStringLiteral("Inherits")).split(QLatin1Char(','), Qt::SkipEmptyParts);
        for(const QString& p : parents) queue << p.trimmed();
    }
    if(!hicolorSeen && chain.size() < 13) {
        const QVector<Theme> hicolor = themeChain(QStringLiteral("hicolor"), paths);
        if(!hicolor.isEmpty()) chain << hicolor.first();
    }
    return chain;
}

// The files of `name` in the first theme of the chain that has any, then in pixmaps. No Qt GUI call: runs on the worker.
QVector<Candidate> findCandidates(const QString& name, const QVector<Theme>& chain) {
    QVector<Candidate> found;
    static const char* const exts[] = {"svg", "png"};
    for(const Theme& theme : chain) {
        for(const Dir& d : theme.dirs) {
            for(const QString& root : theme.roots) {
                bool hit = false;
                for(const char* ext : exts) {
                    const QString path = root + QLatin1Char('/') + d.rel + QLatin1Char('/') + name + QLatin1Char('.') + QLatin1String(ext);
                    if(!QFile::exists(path)) continue;
                    Candidate c;
                    c.path = path; c.size = d.size; c.scale = d.scale; c.minSize = d.minSize; c.maxSize = d.maxSize; c.threshold = d.threshold; c.type = d.type;
                    c.svg = ext[0] == 's';
                    found << c;
                    hit = true;
                    break;
                }
                if(hit) break;
            }
        }
        if(!found.isEmpty()) return found;
    }
    for(const char* ext : exts) {
        const QString path = QStringLiteral("/usr/share/pixmaps/") + name + QLatin1Char('.') + QLatin1String(ext);
        if(!QFile::exists(path)) continue;
        Candidate c;
        c.path = path; c.size = 48; c.type = 'T'; c.svg = ext[0] == 's';
        found << c;
        break;
    }
    return found;
}

// "Distance" of a directory to a wanted size, in device pixels; a source smaller than the box costs double (it would be enlarged).
int distanceOf(const Candidate& c, int wantedPx) {
    const int scale = qMax(1, c.scale);
    int lo = 0, hi = 0;
    switch(c.type) {
    case 'F': lo = hi = c.size * scale; break;
    case 'S': lo = c.minSize * scale; hi = c.maxSize * scale; break;
    default: lo = (c.size - c.threshold) * scale; hi = (c.size + c.threshold) * scale; break;
    }
    if(wantedPx < lo) return lo - wantedPx;
    if(wantedPx > hi) return (wantedPx - hi) * 2;
    return 0;
}

const Candidate* bestCandidate(const QVector<Candidate>& cands, int wantedPx) {
    const Candidate* best = nullptr;
    int bestDist = 0;
    for(const Candidate& c : cands) {
        const int d = distanceOf(c, wantedPx);
        if(!best || d < bestDist || (d == bestDist && c.svg && !best->svg)) { best = &c; bestDist = d; }
    }
    return best;
}

// ---------------------------------------------------------------- the icon

class AppIconEngine final : public QIconEngine {
public:
    explicit AppIconEngine(Spec spec) : spec_(std::move(spec)) {}
    QIconEngine* clone() const override { return new AppIconEngine(spec_); }
    QString key() const override { return QStringLiteral("explorer-app-icon"); }
    QString iconName() override { return {}; }
    bool isNull() override { return spec_.candidates.isEmpty(); }
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return render(size, mode, state, 1.0); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
        return render(size, mode, state, scale);   // QIcon passed a device-pixel size to this virtual before Qt 6.8
#else
        return render(size * scale, mode, state, scale);
#endif
    }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        const QPixmap px = render(rect.size() * dpr, mode, state, dpr);
        // An integer logical rectangle, as every other icon engine of the app draws: the painter then maps it to the same device pixels at 1.5x.
        const int lw = qRound(px.width() / dpr), lh = qRound(px.height() / dpr);
        painter->drawPixmap(QRect(rect.x() + (rect.width() - lw) / 2, rect.y() + (rect.height() - lh) / 2, lw, lh), px);
    }
private:
    struct Key {
        int w, h, mode, state;
        qreal dpr;
        bool operator==(const Key& o) const { return w == o.w && h == o.h && mode == o.mode && state == o.state && dpr == o.dpr; }
    };
    static size_t hashOf(const Key& k) { return qHashMulti(0, k.w, k.h, k.mode, k.state, k.dpr); }
    // `box` is in device pixels. The application icon is drawn to fill the box (a square logo), like the executable icon of the reference.
    QPixmap render(const QSize& box, QIcon::Mode mode, QIcon::State state, qreal dpr) {
        const int px = qMin(box.width(), box.height());
        if(px <= 0 || spec_.candidates.isEmpty()) return {};
        for(const auto& e : cache_) if(e.key == Key{px, px, int(mode), int(state), dpr}) return e.pixmap;
        const Candidate* c = bestCandidate(spec_.candidates, px);
        QImage img;
        if(c->svg) {
            QSvgRenderer r(c->path);
            if(r.isValid()) {
                img = QImage(px, px, QImage::Format_ARGB32_Premultiplied);
                img.fill(Qt::transparent);
                QPainter p(&img);
                const QSizeF vb = r.viewBoxF().size();
                const qreal f = vb.isEmpty() ? 1.0 : qMin(px / vb.width(), px / vb.height());
                const QSizeF target(vb.width() * f, vb.height() * f);
                r.render(&p, QRectF((px - target.width()) / 2.0, (px - target.height()) / 2.0, target.width(), target.height()));
            }
        }
        else {
            QImageReader reader(c->path);
            reader.setAutoTransform(false);
            const QImage src = reader.read();
            if(!src.isNull()) {
                const QImage fitted = (src.width() == px && src.height() == px) ? src : src.scaled(px, px, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                img = QImage(px, px, QImage::Format_ARGB32_Premultiplied);
                img.fill(Qt::transparent);
                QPainter p(&img);
                p.drawImage((px - fitted.width()) / 2, (px - fitted.height()) / 2, fitted);
            }
        }
        QPixmap pm = QPixmap::fromImage(img);
        if(mode == QIcon::Disabled && !pm.isNull()) {
            QImage g = pm.toImage().convertToFormat(QImage::Format_ARGB32);
            g = g.convertToFormat(QImage::Format_ARGB32);
            for(int y = 0; y < g.height(); ++y) {
                QRgb* line = reinterpret_cast<QRgb*>(g.scanLine(y));
                for(int x = 0; x < g.width(); ++x) { const int gray = qGray(line[x]); line[x] = qRgba(gray, gray, gray, qAlpha(line[x]) / 2); }
            }
            pm = QPixmap::fromImage(g);
        }
        pm.setDevicePixelRatio(dpr);
        if(cache_.size() >= 16) cache_.clear();
        cache_.push_back(Entry{Key{px, px, int(mode), int(state), dpr}, pm});
        return pm;
    }
    struct Entry { Key key; QPixmap pixmap; };
    Spec spec_;
    std::vector<Entry> cache_;
};


// A thumbnail at its own (device independent) size, centred in the box the view hands out, with the application's icon on its lower right corner.
class StampedThumbnailEngine final : public QIconEngine {
public:
    StampedThumbnailEngine(const QPixmap& thumbnail, const QIcon& app) : thumbnail_(thumbnail), app_(app) {}
    QIconEngine* clone() const override { return new StampedThumbnailEngine(thumbnail_, app_); }
    QString key() const override { return QStringLiteral("explorer-stamped-thumbnail"); }
    bool isNull() override { return thumbnail_.isNull(); }
    QSize actualSize(const QSize&, QIcon::Mode, QIcon::State) override { return thumbnail_.deviceIndependentSize().toSize(); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap out(size.isEmpty() ? thumbnail_.size() : size);
        out.fill(Qt::transparent);
        QPainter p(&out);
        paint(&p, QRect(QPoint(0, 0), out.deviceIndependentSize().toSize()), mode, state);
        return out;
    }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const QSizeF size = thumbnail_.deviceIndependentSize();
        const QPointF origin(rect.x() + (rect.width() - size.width()) / 2.0, rect.y() + (rect.height() - size.height()) / 2.0);
        painter->drawPixmap(origin, thumbnail_);
        const qreal edge = qMax(size.width(), size.height());
        const int stamp = edge <= 64 ? 16 : edge <= 128 ? 24 : 48;
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        const QPixmap mark = app_.pixmap(QSize(stamp, stamp), dpr, mode, state);
        painter->drawPixmap(QPointF(origin.x() + size.width() - stamp, origin.y() + size.height() - stamp), mark);
    }
private:
    QPixmap thumbnail_;
    QIcon app_;
};

// ---------------------------------------------------------------- the worker

struct Job {
    std::vector<std::shared_ptr<const Fm::MimeType>> mimes;   // keeps the identity of the cache keys alive
    std::vector<Spec> specs;
    quint64 epoch = 0;
    QString theme;
    int resolutions = 0;
};

std::atomic<int> g_resolutions{0};

// Theme chains are parsed once per (theme, search paths) for the whole process; only the single worker thread at a time reads them.
QMutex g_chainMutex;
QString g_chainKey;
QVector<Theme> g_chain;

QVector<Theme> cachedChain(const QString& theme) {
    const QStringList paths = searchPaths();
    const QString key = theme + QLatin1Char('\n') + paths.join(QLatin1Char('\n'));
    QMutexLocker lock(&g_chainMutex);
    if(g_chainKey != key) { g_chain = themeChain(theme, paths); g_chainKey = key; }
    return g_chain;
}

Spec resolveOne(const char* mimeName, const QVector<Theme>& chain, QHash<QString, QVector<Candidate>>& byName) {
    Spec spec;
    ++g_resolutions;
    GAppInfo* app = g_app_info_get_default_for_type(mimeName, FALSE);
    if(!app) return spec;
    const char* id = g_app_info_get_id(app);
    spec.desktopId = id ? QString::fromUtf8(id) : QStringLiteral("?");
    if(const char* name = g_app_info_get_name(app)) spec.appName = QString::fromUtf8(name).trimmed();
    if(GIcon* icon = g_app_info_get_icon(app)) {   // owned by `app`
        if(G_IS_THEMED_ICON(icon)) {
            const gchar* const* names = g_themed_icon_get_names(G_THEMED_ICON(icon));
            for(; names && *names && spec.candidates.isEmpty(); ++names) {
                const QString name = QString::fromUtf8(*names);
                if(spec.themedName.isEmpty()) spec.themedName = name;
                auto it = byName.find(name);
                if(it == byName.end()) it = byName.insert(name, findCandidates(name, chain));
                spec.candidates = it.value();
            }
        }
        else if(G_IS_FILE_ICON(icon)) {
            GFile* file = g_file_icon_get_file(G_FILE_ICON(icon));
            if(char* path = file ? g_file_get_path(file) : nullptr) { spec.absolutePath = QString::fromUtf8(path); g_free(path); }
        }
    }
    g_object_unref(app);
    if(!spec.absolutePath.isEmpty()) {   // Icon=/abs/file.png: the file is the icon at every size
        if(QFile::exists(spec.absolutePath)) {
            Candidate c;
            c.path = spec.absolutePath; c.type = 'S'; c.minSize = 1; c.maxSize = 4096; c.svg = spec.absolutePath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive);
            spec.candidates << c;
        }
    }
    return spec;
}

}   // namespace

// ---------------------------------------------------------------- the hub

class Hub;
QMutex g_hubMutex;
Hub* g_hub = nullptr;

class Hub final : public QObject {
public:
    struct Entry {
        std::shared_ptr<const Fm::MimeType> mime;
        QIcon icon;
        Spec spec;
        bool eligible = true;
        bool ready = false;   // `icon` is the application's icon
        QString appName;      // the application's name for the Type column (the type may have an application whose icon is not found: no icon, still a name)
    };
    Hub() {
        notifier_ = new Notifier(this);
        batchTimer_.setSingleShot(true);
        batchTimer_.setInterval(0);
        connect(&batchTimer_, &QTimer::timeout, this, [this] { startBatch(); });
        invalidateTimer_.setSingleShot(true);
        invalidateTimer_.setInterval(invalidateDelayMs_);
        connect(&invalidateTimer_, &QTimer::timeout, this, [this] { invalidate(); });
        { QMutexLocker lock(&g_hubMutex); g_hub = this; }
#ifdef EXPLORER_TEST_HOOKS
        // A/B on one binary (docs/perf): EXPLORER_APPICONS_OFF=1 starts the process with the feature off. Not in the shipped builds (no test hooks).
        if(qEnvironmentVariableIsSet("EXPLORER_APPICONS_OFF")) { enabled_ = false; return; }
#endif
        setupWatches();
    }
    ~Hub() override {
        { QMutexLocker lock(&g_hubMutex); g_hub = nullptr; }   // a worker still in flight posts nothing to a dead hub
        for(GFileMonitor* m : monitors_) { g_signal_handlers_disconnect_by_data(m, this); g_file_monitor_cancel(m); g_object_unref(m); }
    }

    static Hub* instance() {
        static Hub* hub = nullptr;
        if(!hub) hub = new Hub();   // lives to the end of the process (its watchers die with it)
        return hub;
    }

    Notifier* notifier() const { return notifier_; }

    // The cache entry of `info`'s type (created, and queued for the worker, the first time the type is seen); null for a file that never gets an application.
    const Entry* entryFor(const Fm::FileInfo& info) {
        if(!enabled_ || info.isDir() || info.isShortcut() || info.isDesktopEntry()) return nullptr;   // three pointer compares: never a folder, a link or a launcher
        const std::shared_ptr<const Fm::MimeType>& mime = info.mimeType();   // by reference: no atomic count per painted row
        if(!mime) return nullptr;
        auto it = entries_.constFind(mime.get());
        if(it != entries_.constEnd()) return &it.value();
        Entry e;
        e.mime = mime;
        // Folders (inode/directory), shortcuts, desktop entries and programs are all decided by their TYPE, once.
        e.eligible = eligible(mime->name());
        const bool wanted = e.eligible;
        auto ins = entries_.insert(mime.get(), e);
        if(wanted) queue(mime);
        return &ins.value();
    }

    QIcon forFile(const Fm::FileInfo& info) {
        const Entry* e = entryFor(info);
        return e && e->ready ? e->icon : QIcon();
    }

    QString appNameFor(const Fm::FileInfo& info) {
        const Entry* e = entryFor(info);
        return e ? e->appName : QString();
    }

    static bool eligible(const char* name) {
        if(!name || !*name) return false;
        const std::string n(name);
        if(n.compare(0, 6, "inode/") == 0) return false;
        if(n == "application/x-ms-shortcut" || n == "application/x-powershell" || n == "application/x-desktop" || n == "application/x-executable"
           || n == "application/x-pie-executable" || n == "application/x-sharedlib" || n == "application/x-msdownload" || n == "application/x-ms-dos-executable")
            return false;
        // Programs and scripts (a shell script is a sub-class of application/x-executable in the shared MIME database) keep the icon they have today.
        if(g_content_type_is_a(name, "application/x-executable")) return false;
        return true;
    }

    void setSystemTheme(const QString& name) {
        if(name == systemTheme_) return;
        systemTheme_ = name;
        if(!entries_.isEmpty()) requeueAll();
    }

    void scheduleInvalidate() { invalidateTimer_.start(invalidateDelayMs_); }

    void invalidate() {   // the user's choice or the installed applications changed: look again at every type already known, once
        invalidateTimer_.stop();
        ++epoch_;
        { QMutexLocker lock(&g_chainMutex); g_chainKey.clear(); }   // a theme directory may have gained the icon of a new application
        requeueAll();
    }

#ifdef EXPLORER_TEST_HOOKS
    bool enabled_ = true;
#else
    static constexpr bool enabled_ = true;
#endif
    int invalidateDelayMs_ = 400;
    int batches_ = 0;
    QHash<const Fm::MimeType*, Entry> entries_;
    QVector<GFileMonitor*> monitors_;
    QString systemTheme_;

    int pendingCount() const { return int(pending_.size()) + inFlight_; }

    void reset() {
        entries_.clear();
        pending_.clear();
        ++epoch_;
        ++g_nameGeneration;
    }

private:
    void queue(const std::shared_ptr<const Fm::MimeType>& mime) {
        pending_.push_back(mime);
        if(!running_ && !batchTimer_.isActive()) batchTimer_.start();
    }

    void requeueAll() {
        pending_.clear();
        for(auto it = entries_.cbegin(); it != entries_.cend(); ++it)
            if(it->eligible) pending_.push_back(it->mime);
        if(!running_ && !batchTimer_.isActive() && !pending_.empty()) batchTimer_.start();
    }

    static void* workerMain(void* arg) {
        std::unique_ptr<Job> job(static_cast<Job*>(arg));
        const QVector<Theme> chain = cachedChain(job->theme);
        QHash<QString, QVector<Candidate>> byName;
        job->specs.reserve(job->mimes.size());
        for(const auto& m : job->mimes) job->specs.push_back(resolveOne(m->name(), chain, byName));
        Job* done = job.release();
        QMutexLocker lock(&g_hubMutex);
        if(g_hub) {
            QMetaObject::invokeMethod(g_hub, [done] {
                std::unique_ptr<Job> own(done);
                if(g_hub) g_hub->finish(std::move(own));
            }, Qt::QueuedConnection);
        }
        else delete done;
        return nullptr;
    }

    void startBatch() {
        if(running_ || pending_.empty()) return;
        auto job = std::make_unique<Job>();
        QSet<const Fm::MimeType*> seen;
        for(const auto& m : pending_) {
            if(seen.contains(m.get())) continue;
            seen.insert(m.get());
            job->mimes.push_back(m);
        }
        pending_.clear();
        job->epoch = epoch_;
        job->theme = systemTheme_;
        inFlight_ = int(job->mimes.size());
        running_ = true;
        ++batches_;
        Job* raw = job.release();
        pthread_t tid;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        const int rc = pthread_create(&tid, &attr, &Hub::workerMain, raw);
        pthread_attr_destroy(&attr);
        if(rc != 0) {   // no thread to be had: do the (millisecond) work here rather than never
            workerMain(raw);
        }
    }

    void finish(std::unique_ptr<Job> job) {
        running_ = false;
        inFlight_ = 0;
        bool changed = false, namesChanged = false;
        if(job->epoch == epoch_) {
            for(size_t i = 0; i < job->mimes.size(); ++i) {
                auto it = entries_.find(job->mimes[i].get());
                if(it == entries_.end()) continue;
                const Spec& spec = job->specs[i];
                const bool hadIcon = it->ready;
                if(it->ready && it->spec == spec) continue;
                QIcon icon;
                if(spec.hasApp()) {
                    if(!spec.candidates.isEmpty()) icon = QIcon(new AppIconEngine(spec));
                    else if(!spec.themedName.isEmpty()) icon = QIcon::fromTheme(spec.themedName);   // hicolor / pixmaps through Qt
                }
                if(it->appName != spec.appName) { it->appName = spec.appName; namesChanged = true; }
                it->spec = spec;
                it->icon = icon;
                it->ready = !icon.isNull();
                if(it->ready || hadIcon) changed = true;
            }
        }
        if(namesChanged) ++g_nameGeneration;
        // else: the answers are older than the last invalidation; requeueAll already queued everything again
        if(!pending_.empty()) batchTimer_.start();
        if(changed) Q_EMIT notifier_->changed();
        if(namesChanged) Q_EMIT notifier_->namesChanged();
    }

    static void onMonitor(GFileMonitor*, GFile* file, GFile* other, GFileMonitorEvent, gpointer data) {
        const auto relevant = [](GFile* f) {
            if(!f) return false;
            char* base = g_file_get_basename(f);
            const QString name = base ? QString::fromUtf8(base) : QString();
            g_free(base);
            return name.endsWith(QLatin1String(".desktop")) || name == QLatin1String("mimeinfo.cache") || name == QLatin1String("mimeapps.list")
                   || name == QLatin1String("defaults.list");
        };
        if(relevant(file) || relevant(other)) static_cast<Hub*>(data)->scheduleInvalidate();
    }

    void watch(const QString& path, bool directory) {
        GFile* file = g_file_new_for_path(path.toUtf8().constData());
        GError* err = nullptr;
        GFileMonitor* m = directory ? g_file_monitor_directory(file, G_FILE_MONITOR_WATCH_MOVES, nullptr, &err)
                                    : g_file_monitor_file(file, G_FILE_MONITOR_WATCH_MOVES, nullptr, &err);
        g_object_unref(file);
        if(!m) { if(err) g_error_free(err); return; }   // the system refused a watch: the answers stay valid until the next restart
        g_signal_connect(m, "changed", G_CALLBACK(&Hub::onMonitor), this);
        monitors_ << m;
    }

    void setupWatches() {
        // The user's choice (the file is replaced by rename: GIO follows the NAME) and every place a .desktop file or a mime cache can appear.
        watch(QString::fromUtf8(g_get_user_config_dir()) + QStringLiteral("/mimeapps.list"), false);
        watch(QString::fromUtf8(g_get_user_data_dir()) + QStringLiteral("/applications"), true);
        for(const gchar* const* d = g_get_system_data_dirs(); d && *d; ++d) watch(QString::fromUtf8(*d) + QStringLiteral("/applications"), true);
        for(const gchar* const* d = g_get_system_config_dirs(); d && *d; ++d) watch(QString::fromUtf8(*d) + QStringLiteral("/mimeapps.list"), false);
    }

    Notifier* notifier_ = nullptr;
    QTimer batchTimer_;
    QTimer invalidateTimer_;
    std::vector<std::shared_ptr<const Fm::MimeType>> pending_;
    bool running_ = false;
    int inFlight_ = 0;
    quint64 epoch_ = 1;

public:
    int resolutions() const { return g_resolutions.load(); }
    int watchCount() const { return int(monitors_.size()); }
};

Notifier* notifier() { return Hub::instance()->notifier(); }

QString appNameFor(const Fm::FileInfo& info) {
    if(QThread::currentThread() != QCoreApplication::instance()->thread()) return {};
    return Hub::instance()->appNameFor(info);
}

quint64 nameGeneration() { return g_nameGeneration; }

QIcon stampThumbnail(const Fm::FileInfo& info, const QImage& thumbnail) {
    if(thumbnail.isNull() || QThread::currentThread() != QCoreApplication::instance()->thread()) return {};
    const std::shared_ptr<const Fm::MimeType>& mime = info.mimeType();
    if(!mime || std::strncmp(mime->name(), "video/", 6) != 0) return {};
    const QIcon app = Hub::instance()->forFile(info);
    if(app.isNull()) return {};
    return QIcon(new StampedThumbnailEngine(QPixmap::fromImage(thumbnail), app));
}

QIcon forFile(const Fm::FileInfo& info) {
    if(QThread::currentThread() != QCoreApplication::instance()->thread()) return {};
    return Hub::instance()->forFile(info);
}

void rememberSystemTheme(const QString& themeName) {
    static QString remembered;
    if(themeName.isEmpty() || themeName.startsWith(QLatin1String("win11-"))) return;
    if(remembered == themeName) return;
    remembered = themeName;
    Hub::instance()->setSystemTheme(themeName);
}

#ifdef EXPLORER_TEST_HOOKS
void setEnabledForTests(bool on) {
    Hub* h = Hub::instance();
    h->enabled_ = on;
    ++g_nameGeneration;
    Q_EMIT h->notifier()->changed();
    Q_EMIT h->notifier()->namesChanged();
}
void resetForTests() { Hub::instance()->reset(); }
void setSystemThemeForTests(const QString& name) { Hub::instance()->setSystemTheme(name); }
void setInvalidateDelayMsForTests(int ms) { Hub::instance()->invalidateDelayMs_ = ms; }
int resolutionCountForTests() { return Hub::instance()->resolutions(); }
int batchCountForTests() { return Hub::instance()->batches_; }
int pendingForTests() { return Hub::instance()->pendingCount(); }
int watchCountForTests() { return Hub::instance()->watchCount(); }
int knownTypesForTests() { return int(Hub::instance()->entries_.size()); }
bool ineligibleForTests(const QString& mimeName) { return !Hub::eligible(mimeName.toUtf8().constData()); }
void invalidateForTests() { Hub::instance()->invalidate(); }
#endif

}   // namespace ExplorerAppIcons
}   // namespace PCManFM
