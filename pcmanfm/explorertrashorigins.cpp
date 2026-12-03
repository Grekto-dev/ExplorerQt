// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorertrashorigins.h"
#include "explorersafetext.h"

#include <QCollator>
#include <QPointer>
#include <algorithm>
#include <ctime>
#include <gio/gio.h>
#include <memory>
#include <numeric>

namespace PCManFM {

const QString ExplorerTrashOrigins::emptyText_;

QString explorerTrashOriginalLocation(const QByteArray& origPath) {
    if(origPath.isEmpty()) return QString();
    const qsizetype slash = origPath.lastIndexOf('/');
    if(slash < 0) return explorerSafeText(QString::fromUtf8(origPath));            // not an absolute path: shown as it is
    return explorerSafeText(QString::fromUtf8(slash == 0 ? QByteArrayView("/") : QByteArrayView(origPath).first(slash)));
}

namespace {
qint64 threadCpuNs() {
    timespec ts;
    return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0 ? qint64(ts.tv_sec) * 1000000000 + ts.tv_nsec : 0;
}
}   // namespace

// One enumeration. Owned by its own callbacks: it is freed by the last one (a cancelled run still gets its callback, with G_IO_ERROR_CANCELLED).
struct ExplorerTrashOrigins::Run {
    QPointer<ExplorerTrashOrigins> owner;
    GCancellable* cancel = g_cancellable_new();
    GFileEnumerator* enumerator = nullptr;
    QHash<QByteArray, int> names;
    QStringList texts{QString()};
    QHash<QByteArray, int> byDir;   // raw folder bytes -> index in texts
    ~Run() {
        if(enumerator) g_object_unref(enumerator);
        g_object_unref(cancel);
    }
    bool live() const { return owner && owner->run_ == this && !g_cancellable_is_cancelled(cancel); }

    static void onOpen(GObject* source, GAsyncResult* res, gpointer user) {
        std::unique_ptr<Run> keep(static_cast<Run*>(user));
        Run* r = keep.get();
        GError* error = nullptr;
        GFileEnumerator* en = g_file_enumerate_children_finish(G_FILE(source), res, &error);
        const bool cancelled = error && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
        if(error) g_error_free(error);
        if(!r->live()) { if(en) g_object_unref(en); return; }
        if(!en) {   // no trash / not readable: the answer is "nothing known" (the owner retries a few times for the rows that ask)
            Q_UNUSED(cancelled)
            ExplorerTrashOrigins* o = r->owner;
            keep.release();
            o->finishRun(r);
            return;
        }
        r->enumerator = en;
        g_file_enumerator_next_files_async(en, kBatch, G_PRIORITY_LOW, r->cancel, onBatch, keep.release());
    }

    static void onBatch(GObject* source, GAsyncResult* res, gpointer user) {
        std::unique_ptr<Run> keep(static_cast<Run*>(user));
        Run* r = keep.get();
        const qint64 t0 = threadCpuNs();
        GError* error = nullptr;
        GList* list = g_file_enumerator_next_files_finish(G_FILE_ENUMERATOR(source), res, &error);
        if(error) g_error_free(error);
        if(!r->live()) { g_list_free_full(list, g_object_unref); return; }
        for(GList* l = list; l; l = l->next) {
            GFileInfo* info = G_FILE_INFO(l->data);
            const char* name = g_file_info_get_name(info);
            if(!name) continue;
            const char* orig = g_file_info_get_attribute_byte_string(info, "trash::orig-path");
            int index = 0;
            if(orig && *orig) {
                const QByteArray path(orig);
                const qsizetype slash = path.lastIndexOf('/');
                const QByteArray dir = slash < 0 ? path : (slash == 0 ? QByteArray("/") : path.first(slash));
                auto it = r->byDir.constFind(dir);
                if(it == r->byDir.cend()) {
                    r->texts << explorerTrashOriginalLocation(path);
                    it = r->byDir.insert(dir, int(r->texts.size()) - 1);
                }
                index = it.value();
            }
            r->names.insert(QByteArray(name), index);
        }
        const bool more = list != nullptr;
        g_list_free_full(list, g_object_unref);
        ExplorerTrashOrigins* o = r->owner;
        o->accountCpu(threadCpuNs() - t0);
        if(more) {
            g_file_enumerator_next_files_async(G_FILE_ENUMERATOR(source), kBatch, G_PRIORITY_LOW, r->cancel, onBatch, keep.release());
            return;
        }
        g_file_enumerator_close_async(G_FILE_ENUMERATOR(source), G_PRIORITY_LOW, nullptr, nullptr, nullptr);
        keep.release();
        o->finishRun(r);
    }
};

ExplorerTrashOrigins::ExplorerTrashOrigins(QObject* parent) : QObject(parent) {
    clock_.start();
    timer_.setSingleShot(true);
    timer_.setInterval(debounceMs());
    connect(&timer_, &QTimer::timeout, this, [this] { if(!running_) beginRun(); });   // keeps retries_ / absent_
}

ExplorerTrashOrigins::~ExplorerTrashOrigins() {
    cancelRun();
}

void ExplorerTrashOrigins::cancelRun() {
    if(!run_) return;
    Run* r = run_;
    run_ = nullptr;
    running_ = false;
    r->owner = nullptr;
    g_cancellable_cancel(r->cancel);   // its callback arrives with an error and frees it
}

void ExplorerTrashOrigins::start() {
    absent_.clear();
    retries_ = 0;
    beginRun();
}

void ExplorerTrashOrigins::beginRun() {
    cancelRun();
    timer_.stop();
    ++runs_;
    running_ = true;
    run_ = new Run;
    run_->owner = this;
    GFile* root = g_file_new_for_uri("trash:///");
    g_file_enumerate_children_async(root, "standard::name,trash::orig-path", G_FILE_QUERY_INFO_NONE, G_PRIORITY_LOW, run_->cancel, &Run::onOpen, run_);
    g_object_unref(root);
}

void ExplorerTrashOrigins::accountCpu(qint64 ns) {
    cpuTotalNs_ += ns;
    cpuMaxNs_ = std::max(cpuMaxNs_, ns);
}

void ExplorerTrashOrigins::finishRun(Run* run) {
    const qint64 t0 = threadCpuNs();
    std::unique_ptr<Run> keep(run);   // the last callback of this run hands it over
    if(run_ != run) return;
    run_ = nullptr;
    running_ = false;
    // does the new answer differ from the old one?
    bool same = loaded_ && run->names.size() == names_.size();
    if(same) {
        for(auto it = run->names.cbegin(); it != run->names.cend(); ++it) {
            const auto old = names_.constFind(it.key());
            if(old == names_.cend() || texts_.at(old.value()) != run->texts.at(it.value())) { same = false; break; }
        }
    }
    if(!same) {
        // rank of each distinct text: case-insensitive natural order, equal texts share a rank
        QCollator collator;
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        QList<int> order(run->texts.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return collator.compare(run->texts.at(a), run->texts.at(b)) < 0; });
        QList<int> ranks(run->texts.size(), 0);
        int rank = 0;
        for(int i = 0; i < order.size(); ++i) {
            if(i > 0 && collator.compare(run->texts.at(order.at(i - 1)), run->texts.at(order.at(i))) != 0) rank = i;
            ranks[order.at(i)] = rank;
        }
        names_ = std::move(run->names);
        texts_ = std::move(run->texts);
        ranks_ = std::move(ranks);
    }
    const bool first = !loaded_;
    loaded_ = true;
    // names a row asked for: found now, or ask again a few times (the item may be younger than the answer), then give up until the next start()
    for(auto it = missing_.begin(); it != missing_.end();) it = names_.contains(*it) ? missing_.erase(it) : std::next(it);
    if(!missing_.isEmpty()) {
        if(++retries_ <= kMaxRetries) timer_.start(debounceMs() * (1 << retries_));
        else {
            const qint64 now = clock_.elapsed();
            for(const QByteArray& name : std::as_const(missing_)) absent_.insert(name, now);
            missing_.clear();
            retries_ = 0;
        }
    }
    else retries_ = 0;
    accountCpu(threadCpuNs() - t0);
    if(!same || first) Q_EMIT changed();
}

void ExplorerTrashOrigins::noteMiss(const std::string& name) {
    if(isKnown(name)) return;
    const QByteArray key(name.data(), qsizetype(name.size()));
    if(missing_.size() >= 2000) return;
    const auto given = absent_.constFind(key);
    if(given != absent_.cend()) {
        if(clock_.elapsed() - given.value() < kGiveUpMs) return;
        absent_.erase(given);
    }
    missing_.insert(key);
    if(!running_ && !timer_.isActive()) timer_.start();
}

const QString& ExplorerTrashOrigins::textOf(const std::string& name) const {
    const auto it = names_.constFind(QByteArray::fromRawData(name.data(), qsizetype(name.size())));
    return it == names_.cend() ? emptyText_ : texts_.at(it.value());
}

int ExplorerTrashOrigins::rankOf(const std::string& name) const {
    const auto it = names_.constFind(QByteArray::fromRawData(name.data(), qsizetype(name.size())));
    return it == names_.cend() ? -1 : ranks_.at(it.value());
}

}   // namespace PCManFM
