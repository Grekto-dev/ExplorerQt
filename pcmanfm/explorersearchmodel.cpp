// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * ExplorerQt: search results model and the per-tab search session (see explorersearchmodel.h).
 */
#include "explorersearchmodel.h"
#include "application.h"
#include "explorerfoldersize.h"
#include "explorermemtrim.h"
#include "settings.h"

#include <libfm-qt6/core/fileinfo.h>

#include <QCoreApplication>
#include <QFile>
#include <QLabel>
#include <QMetaObject>
#include <QThread>
#include <QEvent>

#include <gio/gio.h>

namespace PCManFM {

ExplorerSearchModel::ExplorerSearchModel(QObject* parent) : Fm::FolderModel() {
    setParent(parent);
}

bool ExplorerSearchModel::apply(std::vector<ExplorerSearch::Result>& results) {
    Fm::FileInfoList added;
    bool goneChanged = false;
    for(auto& r : results) {
        const auto it = byPath_.constFind(r.path);
        if(r.gone) {
            if(it != byPath_.cend() && !gone_.contains(it.value())) { gone_.insert(it.value()); goneChanged = true; }
            continue;
        }
        if(it != byPath_.cend()) {   // seen before: back from "gone" (a folder that came back), otherwise a duplicate
            if(gone_.remove(it.value())) goneChanged = true;
            continue;
        }
        if(!r.info) continue;
        auto info = std::static_pointer_cast<const Fm::FileInfo>(r.info);
        byPath_.insert(r.path, info.get());
        keys_.push_back(r.key);
        held_.push_back(info);
        added.push_back(std::move(info));
    }
    if(!added.empty()) insertFiles(rowCount(), added);   // libfm appends (one beginInsertRows for the batch)
    return goneChanged;
}

void ExplorerSearchModel::clear() {
    const int rows = rowCount();
    if(rows > 0) removeAll();   // drops the model's references only: the objects live on in held_
    keys_.clear();
    byPath_.clear();
    gone_.clear();
    if(held_.empty()) return;
    // 100 000 FileInfo + GFileInfo take ~0.2 s to free on one core: that work goes to a nice-19 thread, not to the Esc / the next folder
    auto* doomed = new std::vector<std::shared_ptr<const Fm::FileInfo>>(std::move(held_));
    held_ = {};
    QThread* t = QThread::create([doomed] {
        explorerLowerThreadPriority(19, ExplorerIoClass::Idle);
        delete doomed;
    });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
    ExplorerMemTrim::noteFolderLeft(rows);   // the memory goes back to the system (one coalesced malloc_trim)
}

// ---- session ---------------------------------------------------------------------------------------------------------------------------
int ExplorerSearchSession::debounceMs = 300;
int ExplorerSearchSession::idleMs = 5 * 60 * 1000;
namespace { int g_runningSearches = 0; }
int ExplorerSearchSession::runningSearches() { return g_runningSearches; }

void ExplorerSearchSession::clearCacheAsync() {
    QThread* t = QThread::create([] { ExplorerSearch::TextCache::clear(ExplorerSearch::TextCache::defaultDir()); });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start(QThread::LowestPriority);
}

namespace {
// ---- idle refresh ----
class IdleRefresh : public QObject {
public:
    QTimer timer;
    QElapsedTimer lastInput;
    std::shared_ptr<ExplorerSearch::Job> job;
    QList<QByteArray> pending;
    bool doneSinceInput = false;
    int runs = 0;
    IdleRefresh() {
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, this, [this] { onTimeout(); });
        lastInput.start();
    }
    bool eventFilter(QObject* o, QEvent* e) override {
        switch(e->type()) {
        case QEvent::KeyPress: case QEvent::MouseButtonPress: case QEvent::MouseMove: case QEvent::Wheel: case QEvent::TouchBegin:
            lastInput.start();
            if(job) stopJob();   // the user is back: pause at once
            doneSinceInput = false;
            if(!timer.isActive()) timer.start(ExplorerSearchSession::idleMs);
            break;
        default: break;
        }
        return QObject::eventFilter(o, e);
    }
    void stopJob() {
        ExplorerSearch::cancel(job);
        job.reset();
        pending.clear();
    }
    void onTimeout() {
        const qint64 quiet = lastInput.elapsed();
        if(quiet < ExplorerSearchSession::idleMs) { timer.start(int(ExplorerSearchSession::idleMs - quiet)); return; }   // input meanwhile: wait the rest
        if(g_runningSearches > 0 || job || doneSinceInput) return;   // a search runs (its end does not re-arm: the next input does)
        pending = ExplorerSearch::recentRoots();
        doneSinceInput = true;
        next();
    }
    void next() {
        if(pending.isEmpty() || !static_cast<Application*>(qApp)->settings().searchTextCache()) { job.reset(); return; }
        const QByteArray root = pending.takeFirst();
        ExplorerSearch::Options opt;
        opt.cacheDir = ExplorerSearch::TextCache::defaultDir();
        opt.cacheMaxBytes = ExplorerSearchSession::cacheMaxBytes();
        ++runs;
        QPointer<IdleRefresh> self(this);
        // an empty query: the walk (or the snapshot's revalidation) only queues documents, the content thread only fills the cache
        job = ExplorerSearch::start(root, ExplorerSearch::Query(), opt, nullptr, [self] {
            QMetaObject::invokeMethod(qApp, [self] {
                if(self && self->job && ExplorerSearch::stats(self->job).finished()) { ExplorerSearch::take(self->job); self->next(); }
                else if(self && self->job) ExplorerSearch::take(self->job);
            }, Qt::QueuedConnection);
        });
    }
};
QPointer<IdleRefresh> g_idle;
}

void ExplorerSearchSession::syncIdleRefresh() {
    const bool on = static_cast<Application*>(qApp)->settings().searchIdleRefresh();
    if(on && !g_idle) {
        g_idle = new IdleRefresh;
        g_idle->setParent(qApp);
        qApp->installEventFilter(g_idle);
        g_idle->timer.start(idleMs);
    }
    else if(!on && g_idle) {
        qApp->removeEventFilter(g_idle);
        g_idle->stopJob();
        delete g_idle;
    }
}

#ifdef EXPLORER_TEST_HOOKS
int ExplorerSearchSession::idleRefreshRunsForTests() { return g_idle ? g_idle->runs : 0; }
bool ExplorerSearchSession::idleRefreshRunningForTests() { return g_idle && g_idle->job; }
#endif

namespace {
// Fm::FileInfo of one result, in the engine's worker thread (g_file_query_info is blocking I/O: never on the GUI thread). Same attributes as
// libfm's folder listing, minus metadata (a D-Bus round trip per file) and trash; links are not followed.
std::shared_ptr<const void> makeInfo(const QByteArray& path, bool) {
    GFile* gf = g_file_new_for_path(path.constData());
    // only what Fm::FileInfo::setFromGFileInfo reads (the GFileInfo stays in memory with every result: "standard::*,unix::*,time::*" made it
    // about twice as big)
    static const char kAttrs[] = "standard::type,standard::name,standard::display-name,standard::size,standard::content-type,standard::icon,"
                                 "standard::is-hidden,standard::is-backup,standard::is-symlink,standard::symlink-target,standard::target-uri,"
                                 "unix::mode,unix::uid,unix::gid,time::modified,time::access,time::changed,time::created,"
                                 "access::can-read,access::can-write,access::can-delete,access::can-rename,access::can-execute,access::can-trash,"
                                 "id::filesystem,id::file";
    GFileInfo* gi = g_file_query_info(gf, kAttrs, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
    if(!gi) { g_object_unref(gf); return nullptr; }
    Fm::FilePath fp{gf, false};
    auto info = std::make_shared<const Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, fp, fp.parent());
    return info;
}
Settings& appSettings() { return static_cast<Application*>(qApp)->settings(); }
}

bool ExplorerSearchSession::cacheEnabled() { return appSettings().searchTextCache(); }
qint64 ExplorerSearchSession::cacheMaxBytes() { return qint64(appSettings().searchTextCacheMb()) << 20; }

bool ExplorerSearchSession::roots(const Fm::FilePath& root, bool* contentAllowed) {
    *contentAllowed = false;
    if(!root || !root.isNative()) return false;   // trash:///, network, sftp://, search://, menu://: the local name filter stays
    const QByteArray path(root.localPath().get());
    QFile mi(QStringLiteral("/proc/self/mountinfo"));   // kernel memory: reading it never waits on a mount
    const QByteArray table = mi.open(QIODevice::ReadOnly) ? mi.readAll() : QByteArray();
    const ExplorerFsKind kind = explorerFsKindOfPath(path, table);
    if(kind == ExplorerFsKind::Pseudo) return false;
    *contentAllowed = kind == ExplorerFsKind::Local;   // remote/FUSE (CIFS, NFS, rclone, sshfs...): names only
    return true;
}

ExplorerSearchSession::ExplorerSearchSession(QObject* parent) : QObject(parent), model_(new ExplorerSearchModel(this)) {
    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    connect(debounce_, &QTimer::timeout, this, &ExplorerSearchSession::startNow);
    throttle_ = new QTimer(this);
    throttle_->setSingleShot(true);
    connect(throttle_, &QTimer::timeout, this, &ExplorerSearchSession::applyPending);
}

ExplorerSearchSession::~ExplorerSearchSession() {
    stop();
}

void ExplorerSearchSession::setText(const QString& text, const Fm::FilePath& root, bool showHidden) {
    text_ = text;
    root_ = root;
    showHidden_ = showHidden;
    if(ExplorerSearch::parseQuery(text).isEmpty()) {
        debounce_->stop();
        end();
        return;
    }
    stop();   // typing cancels at once; the next search starts after the pause
    debounce_->start(debounceMs);
}

void ExplorerSearchSession::stop() {
    debounce_->stop();
    throttle_->stop();
    backlog_.clear();
    if(job_) {
        ExplorerSearch::cancel(job_);
        job_.reset();
        --g_runningSearches;
        ++generation_;
        Q_EMIT progressChanged();
    }
}

void ExplorerSearchSession::end() {
    stop();
    if(emptyLabel_) emptyLabel_->hide();
    if(active_) {
        active_ = false;
        Q_EMIT activeChanged(false);
        model_->clear();
        Q_EMIT progressChanged();
    }
}

void ExplorerSearchSession::startNow() {
    bool content = false;
    if(!roots(root_, &content)) return;
    stop();
    model_->clear();
    if(!active_) {
        active_ = true;
        Q_EMIT activeChanged(true);
    }
    ExplorerSearch::Options opt;
    opt.showHidden = showHidden_;
    opt.content = content;
    if(content && cacheEnabled()) {
        opt.cacheDir = ExplorerSearch::TextCache::defaultDir();
        opt.cacheMaxBytes = cacheMaxBytes();
    }
    const quint64 gen = ++generation_;
    QPointer<ExplorerSearchSession> self(this);
    lastApply_.invalidate();
    job_ = ExplorerSearch::start(QByteArray(root_.localPath().get()), ExplorerSearch::parseQuery(text_), opt, &makeInfo, [self, gen] {
        // worker thread: hand over to the GUI thread (queued); a stale generation is ignored there
        QMetaObject::invokeMethod(qApp, [self, gen] { if(self) self->onNotify(gen); }, Qt::QueuedConnection);
    });
    ++g_runningSearches;
    if(g_idle && g_idle->job) g_idle->stopJob();   // a search of the user goes first
    updateEmptyLabel();
    Q_EMIT progressChanged();
}

void ExplorerSearchSession::onNotify(quint64 generation) {
    if(generation != generation_ || !job_) return;
    if(!backlog_.empty()) return;   // the backlog's own 0 ms turns take the new results too
    // at most one batch every 100 ms (the first one at once): fewer, bigger inserts into the proxy
    if(lastApply_.isValid() && lastApply_.elapsed() < 100) {
        if(!throttle_->isActive()) throttle_->start(int(100 - lastApply_.elapsed()));
        return;
    }
    applyPending();
}

void ExplorerSearchSession::applyPending() {
    if(!job_) return;
    lastApply_.start();
    const bool finishedNow = ExplorerSearch::stats(job_).finished();   // read BEFORE take(): nothing can be added after a finished job's last take
    auto more = ExplorerSearch::take(job_);
    backlog_.insert(backlog_.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    // at most kRowsPerApply rows per turn of the event loop (one core: a 5 000-row insert into the sorted proxy held the GUI ~80 ms); the rest
    // follows at once in the next turns, input and paint events in between
    if(!backlog_.empty()) {
        std::vector<ExplorerSearch::Result> now;
        if(backlog_.size() <= size_t(kRowsPerApply)) now.swap(backlog_);
        else {
            now.assign(std::make_move_iterator(backlog_.begin()), std::make_move_iterator(backlog_.begin() + kRowsPerApply));
            backlog_.erase(backlog_.begin(), backlog_.begin() + kRowsPerApply);
        }
        if(model_->apply(now)) Q_EMIT rowsGone();   // a full re-filter only when something really went away
        Q_EMIT resultsArrived();
    }
    // Each insert into the sorted proxy also costs ~0.8 us per row ALREADY shown (Qt rebuilds its source->proxy map): with 60 000 rows a batch
    // takes ~50 ms. The next one waits twice as long as this one took, so the GUI thread stays at least two thirds free for input and paint.
    if(!backlog_.empty()) throttle_->start(int(std::min<qint64>(200, 2 * lastApply_.elapsed())));
    else if(finishedNow) {
        job_.reset();   // both threads are leaving: nothing of this search runs any more
        --g_runningSearches;
        throttle_->stop();
    }
    updateEmptyLabel();
    Q_EMIT progressChanged();
}

QString ExplorerSearchSession::emptyText() const {
    if(!active_ || job_ || model_->liveCount() > 0) return QString();
    return QCoreApplication::translate("ExplorerFileDialog", "Nenhum item corresponde à pesquisa.");
}

void ExplorerSearchSession::attachEmptyLabel(QWidget* viewport) {
    if(!viewport) return;
    if(!emptyLabel_ || emptyLabel_->parentWidget() != viewport) {
        delete emptyLabel_;
        emptyLabel_ = new QLabel(viewport);
        emptyLabel_->setObjectName(QStringLiteral("explorerSearchEmpty"));
        emptyLabel_->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        emptyLabel_->setTextFormat(Qt::PlainText);
        emptyLabel_->setAttribute(Qt::WA_TransparentForMouseEvents);
        emptyLabel_->hide();
    }
    updateEmptyLabel();
}

void ExplorerSearchSession::updateEmptyLabel() {
    if(!emptyLabel_) return;
    const QString t = emptyText();
    if(t.isEmpty()) { emptyLabel_->hide(); return; }
    emptyLabel_->setText(t);
    QWidget* vp = emptyLabel_->parentWidget();
    emptyLabel_->setGeometry(0, 24, vp->width(), emptyLabel_->sizeHint().height());
    emptyLabel_->show();
}

} // namespace PCManFM
