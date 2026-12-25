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
#include <algorithm>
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
        const quint64 h = quint64(qHash(QByteArrayView(r.path), size_t(0x9e3779b97f4a7c15ULL)));
        const auto it = byPath_.find(h);
        if(r.gone) {
            if(it != byPath_.end() && !gone_.contains(it->second)) { gone_.insert(it->second); goneChanged = true; }
            continue;
        }
        if(it != byPath_.end()) {   // seen before: back from "gone" (a folder that came back), otherwise a duplicate
            if(gone_.remove(it->second)) goneChanged = true;
            continue;
        }
        if(!r.info) continue;
        auto info = std::static_pointer_cast<const Fm::FileInfo>(r.info);
        byPath_.emplace(h, info.get());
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
    // The session is a child of its TabPage: it is destroyed from inside ~TabPage (QWidget::deleteChildren), when the page is no longer a
    // TabPage. stop() emits progressChanged, connected to TabPage::updateSearchStatus: nothing may reach the page from here (Debug asserted
    // "Called object is not of the correct type"). The threads are still cancelled; the queued calls of the job check a QPointer to this.
    blockSignals(true);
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

void ExplorerSearchSession::setShowHidden(bool show) {
    if(!active_) return;
    if(!show || showHidden_) { Q_EMIT progressChanged(); return; }   // (the number of items on screen changed)
    showHidden_ = true;
    startNow();
}

void ExplorerSearchSession::stop() {
    debounce_->stop();
    throttle_->stop();
    backlog_.clear();
    turnPending_ = false;
    interval_ = 100;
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
    pdfWithoutTool_ = 0;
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
    if(throttle_->isActive() || turnPending_) return;   // the next batch is already planned: it takes these results too
    // the first batch at once, then one batch per interval (see applyPending)
    if(lastApply_.isValid() && lastApply_.elapsed() < interval_) {
        throttle_->start(int(interval_ - lastApply_.elapsed()));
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
    // Every insertion makes QTreeView lay ALL its rows out again (O(rows shown), ~0.1 us a row once flags() is cheap): what costs is the NUMBER of
    // batches, not their size. So a batch takes everything that waits (in relevance order an insertion is a binary search on one integer per
    // row); with a column chosen by the user (a collation per comparison) at most kRowsPerSortedApply.
    const size_t cap = sortedByRelevance_ && !sortedByRelevance_() ? size_t(kRowsPerSortedApply) : size_t(kRowsPerApply);
    if(!backlog_.empty()) {
        std::vector<ExplorerSearch::Result> now;
        if(backlog_.size() <= cap) now.swap(backlog_);
        else {
            now.assign(std::make_move_iterator(backlog_.begin()), std::make_move_iterator(backlog_.begin() + qsizetype(cap)));
            backlog_.erase(backlog_.begin(), backlog_.begin() + qsizetype(cap));
        }
        if(model_->apply(now)) Q_EMIT rowsGone();   // a full re-filter only when something really went away
        Q_EMIT resultsArrived();
    }
    if(backlog_.empty() && finishedNow) {
        pdfWithoutTool_ = ExplorerSearch::stats(job_).pdfWithoutTool;
        job_.reset();   // both threads are leaving: nothing of this search runs any more
        --g_runningSearches;
        throttle_->stop();
    }
    else {
        // The cost of this batch is the whole turn: the insertion now, then the relayout and the paint that Qt runs after it. A queued call
        // posted now runs after them; the next batch waits 3x that cost (100 ms .. 1 s), so the GUI thread is at least 3/4 free for input.
        turnPending_ = true;
        QPointer<ExplorerSearchSession> self(this);
        const quint64 gen = generation_;
        QMetaObject::invokeMethod(this, [self, gen] {
            if(!self) return;
            self->turnPending_ = false;
            if(gen != self->generation_ || !self->job_) return;
            self->interval_ = int(std::clamp<qint64>(3 * self->lastApply_.elapsed(), 100, 1000));
            if(!self->throttle_->isActive()) self->throttle_->start(std::max(0, int(self->interval_ - self->lastApply_.elapsed())));
        }, Qt::QueuedConnection);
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
