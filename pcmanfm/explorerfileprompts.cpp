// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfileicon.h"
#include "explorerfileprompts.h"
#include "explorerundo.h"
#include "application.h"
#include "settings.h"
#include "explorercontent.h"
#include "explorersafetext.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QEventLoop>
#include <QThread>
#include <QFile>
#include <QImage>
#include <QAction>
#include <QKeyEvent>
#include <QMenu>
#include <QTimer>
#include <QMutex>
#include <QPainter>
#include <QPointer>
#include <QSvgRenderer>
#include <QWaitCondition>
#include <QWidget>
#include <QDeadlineTimer>
#include <atomic>
#include <memory>
#include <pthread.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/core/legacy/fm-config.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/iconinfo.h>
#include <gio/gio.h>

namespace PCManFM {

namespace {

using Sev = ExplorerMessageBoxSpec::Severity;

ExplorerFilePrompts::OperationHook& hook() { static ExplorerFilePrompts::OperationHook h; return h; }
ExplorerFilePrompts::CanTrashHook& canTrashHook() { static ExplorerFilePrompts::CanTrashHook h; return h; }
ExplorerFilePrompts::ProbeHook& probeHook() { static ExplorerFilePrompts::ProbeHook h; return h; }
ExplorerMessageBoxSpec::Appearance g_appearance = ExplorerMessageBoxSpec::Appearance::FollowApp;
bool g_open = false;        // a box is on screen
bool g_preparing = false;   // the properties of the items are being read / the box is being built
bool g_deciding = false;    // the can-trash answer of a trashFiles is being awaited

// ------------------------------------------------------------------------------------------------------------------------------
// Reading the items: a worker thread (never the GUI thread: a hung mount or a trash of a million files must not freeze the window) the
// GUI waits for at most the budget. A worker that outlives the wait is cancelled and left to finish alone, its result dropped; at most
// kMaxStuck can be left that way (same scheme as the infotip probes of explorercontent.cpp).
// ------------------------------------------------------------------------------------------------------------------------------
constexpr int kMaxStuck = 8;
std::atomic<int> g_running{0};
const char* const kAttrs = "standard::name,standard::display-name,standard::type,standard::size,standard::icon,standard::content-type,"
                           "standard::fast-content-type,time::modified,time::created,trash::orig-path";

struct Job {
    QMutex mutex;
    QWaitCondition done;
    bool finished = false;
    QEventLoop* loop = nullptr;  // the GUI thread's wait (set and cleared under `mutex`): the worker wakes it
    Fm::FilePath path;
    bool countTrash = false;
    Fm::FilePathList paths;      // checkTrash: every item to be asked about
    bool checkTrash = false;
    ExplorerFilePrompts::ProbeHook probe;   // tests: runs first, in the worker
    bool noUsbTrash = false;     // libfm's configuration: no Recycle Bin on removable media (its trash job refuses them)
    ExplorerFilePrompts::TrashSupport support = ExplorerFilePrompts::TrashSupport::Unknown;
    Fm::GCancellablePtr cancel{g_cancellable_new(), false};
    Fm::GFileInfoPtr info;       // the item (or the only child of the trash)
    Fm::FilePath infoPath;       // where `info` lives
    int count = -1;
};

void runJob(Job* job) {
    if(job->probe) job->probe();
    GCancellable* c = job->cancel.get();
    GFile* file = job->path.gfile().get();
    GError* err = nullptr;
    if(job->checkTrash) {
        using TS = ExplorerFilePrompts::TrashSupport;
        bool unknown = false;
        for(const Fm::FilePath& p : job->paths) {
            GFile* gf = p.gfile().get();
            GFileInfo* info = g_file_query_info(gf, "access::can-trash", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, c, &err);
            if(!info) { unknown = true; g_clear_error(&err); if(g_cancellable_is_cancelled(c)) break; continue; }
            // GIO answers for local files; a backend that does not (GVfs sftp, ...) cannot trash either: g_file_trash would fail with NOT_SUPPORTED
            bool can = g_file_info_has_attribute(info, "access::can-trash") ? bool(g_file_info_get_attribute_boolean(info, "access::can-trash")) : false;
            if(!can && !g_file_info_has_attribute(info, "access::can-trash") && p.isNative()) { can = true; unknown = true; }
            g_object_unref(info);
            if(can && job->noUsbTrash) {
                if(GMount* mnt = g_file_find_enclosing_mount(gf, c, nullptr)) {
                    if(g_mount_can_unmount(mnt)) can = false;      // removable medium: libfm's trash job refuses it (unsupportedFiles)
                    g_object_unref(mnt);
                }
            }
            if(!can) { job->support = TS::No; return; }
        }
        job->support = unknown ? TS::Unknown : TS::Yes;
        return;
    }
    if(!job->countTrash) {
        if(GFileInfo* info = g_file_query_info(file, kAttrs, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, c, &err)) {
            job->info = Fm::GFileInfoPtr(info, false);
            job->infoPath = job->path;
        }
        g_clear_error(&err);
        return;
    }
    int declared = -1;
    if(GFileInfo* root = g_file_query_info(file, "trash::item-count", G_FILE_QUERY_INFO_NONE, c, &err)) {
        if(g_file_info_has_attribute(root, "trash::item-count")) declared = int(g_file_info_get_attribute_uint32(root, "trash::item-count"));
        g_object_unref(root);
    }
    g_clear_error(&err);
    if(declared > 1) { job->count = declared; return; }      // the number is all a "several items" box needs
    // 0 / 1 / unknown: enumerate (cheap for 0 and 1; the only way to count when the attribute is missing, bounded)
    int counted = 0;
    if(GFileEnumerator* en = g_file_enumerate_children(file, kAttrs, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, c, &err)) {
        while(counted < ExplorerFilePrompts::kMaxCounted) {
            GFileInfo* child = g_file_enumerator_next_file(en, c, &err);
            if(!child) break;
            if(counted == 0) {
                job->info = Fm::GFileInfoPtr(child, false);
                const char* name = g_file_info_get_name(child);
                job->infoPath = name ? job->path.child(name) : job->path;
            } else {
                g_object_unref(child);
            }
            ++counted;
        }
        const bool failed = err != nullptr;
        g_clear_error(&err);
        g_file_enumerator_close(en, nullptr, nullptr);
        g_object_unref(en);
        if(failed && declared >= 0) counted = declared;
        else if(failed && counted == 0) counted = -1;
    } else {
        g_clear_error(&err);
        counted = declared;
    }
    job->count = counted;
    if(counted != 1) { job->info = Fm::GFileInfoPtr(); }
}

void* jobMain(void* arg) {
    auto* holder = static_cast<std::shared_ptr<Job>*>(arg);
    const std::shared_ptr<Job> job = *holder;
    delete holder;
    runJob(job.get());
    {
        QMutexLocker lock(&job->mutex);
        job->finished = true;
        if(job->loop) QMetaObject::invokeMethod(job->loop, &QEventLoop::quit, Qt::QueuedConnection);   // posted: safe from any thread
        job->done.wakeAll();
    }
    --g_running;
    return nullptr;
}

// Starts the worker; false when it could not (too many stuck ones, no thread).
bool startJob(const std::shared_ptr<Job>& job) {
    if(g_running.load() >= kMaxStuck) return false;
    auto* holder = new std::shared_ptr<Job>(job);
    ++g_running;
    pthread_t th;
    if(pthread_create(&th, nullptr, jobMain, holder) != 0) {
        --g_running;
        delete holder;
        return false;
    }
    pthread_detach(th);
    return true;
}

// Waits for a started worker at most `budgetMs`; true when it finished. The job is NOT cancelled when the budget runs out (the caller decides:
// runWithBudget cancels, the late-properties path of a confirmation box keeps waiting while the box is up).
// The GUI thread does not sleep while it waits: a nested event loop that skips user input runs (timers, repaints, queued work of the rest of
// the app), so a hung mount costs the budget but never freezes the window.
bool waitJob(const std::shared_ptr<Job>& job, int budgetMs) {
    QCoreApplication* app = QCoreApplication::instance();
    if(app && QThread::currentThread() == app->thread()) {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        bool already = false;
        {
            QMutexLocker lock(&job->mutex);
            already = job->finished;
            if(!already) job->loop = &loop;
        }
        if(!already) {
            timer.start(qMax(1, budgetMs));
            loop.exec(QEventLoop::ExcludeUserInputEvents);
        }
        QMutexLocker lock(&job->mutex);
        job->loop = nullptr;
        return job->finished;
    }
    QMutexLocker lock(&job->mutex);       // no event loop to run (not the GUI thread): plain wait
    if(!job->finished) job->done.wait(&job->mutex, QDeadlineTimer(budgetMs));
    return job->finished;
}

bool jobFinished(const std::shared_ptr<Job>& job) {
    QMutexLocker lock(&job->mutex);
    return job->finished;
}

// null when the worker could not start or did not finish within the budget (then it is cancelled and left to finish alone, its result dropped).
std::shared_ptr<Job> runWithBudget(std::shared_ptr<Job> job, int budgetMs) {
    if(!startJob(job)) return nullptr;
    if(!waitJob(job, budgetMs)) { g_cancellable_cancel(job->cancel.get()); return nullptr; }
    return job;
}

std::shared_ptr<Job> newJob() {
    auto job = std::make_shared<Job>();
    job->probe = probeHook();      // a copy: the worker never reads the global
    return job;
}

ExplorerFilePrompts::Facts factsFromInfo(const Fm::FilePath& path, const Fm::GFileInfoPtr& info) {
    ExplorerFilePrompts::Facts f;
    if(!info) return f;
    GFileInfo* gi = info.get();
    f.valid = true;
    f.isDir = g_file_info_get_file_type(gi) == G_FILE_TYPE_DIRECTORY;      // a symbolic link is deleted as the link it is: a file
    const char* display = g_file_info_get_display_name(gi);
    f.name = display ? QString::fromUtf8(display) : QString();
    f.size = g_file_info_get_size(gi);
    f.modified = qint64(g_file_info_get_attribute_uint64(gi, "time::modified"));
    f.created = qint64(g_file_info_get_attribute_uint64(gi, "time::created"));
    if(const char* orig = g_file_info_get_attribute_byte_string(gi, "trash::orig-path")) f.originalPath = QFile::decodeName(orig);
    Fm::FileInfo fi(info, path);
    if(const auto& icon = fi.icon()) f.icon = ExplorerFileIcon::fromInfo(icon);
    return f;
}

// ------------------------------------------------------------------------------------------------------------------------------
// The icons of the slot (37 x 39 px): hand-drawn from the M-B captures (a recycle bin with the blue arrows, a sheet and a folder with the
// orange X). The same in the light and the dark box, as in Windows. The yellow triangle of "several items, permanently" is the engine's
// own Warning icon.
// ------------------------------------------------------------------------------------------------------------------------------
const char* const kSvgHead = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 37 39\">";
const char* const kOrangeX =
    "<path d=\"M19.8 20.8 L35.4 36.4 M35.4 20.8 L19.8 36.4\" stroke=\"#df4f1c\" stroke-width=\"2\" stroke-linecap=\"butt\" fill=\"none\"/>";
// Recycle arrows: one arc with its head, rotated three times round the centre (18, 19.6).
const char* const kSvgBin =
    "<defs>"
    "<linearGradient id=\"b\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\"><stop offset=\"0\" stop-color=\"#f6f8fa\"/><stop offset=\"1\" stop-color=\"#dfe3e8\"/></linearGradient>"
    "<g id=\"a\"><path d=\"M17.0 14.1 A5.6 5.6 0 0 1 22.8 16.8\" stroke=\"#1470cc\" stroke-width=\"2.7\" fill=\"none\"/><path d=\"M25.0 15.6 L24.6 19.9 L20.7 18.1 Z\" fill=\"#1470cc\"/></g>"
    "</defs>"
    "<path d=\"M6.4 5.6 L29.6 5.6 L27.4 32.2 Q27.3 33 26.5 33 L9.5 33 Q8.7 33 8.6 32.2 Z\" fill=\"url(#b)\" stroke=\"#b9c0c8\" stroke-width=\"0.9\"/>"
    "<path d=\"M7.6 5.2 C8 3.2 9.6 3.8 10.6 3.9 C11.6 2.7 13.4 3.4 14.2 3.8 C15.4 2.9 17 3.5 17.6 3.9 C18.8 3.1 20.4 3.4 21 3.9 C22.4 3.2 23.8 3.6 24.4 4 C25.8 3.5 27.4 4 28.6 5.2 Z\" fill=\"#fcfdfe\" stroke=\"#c9ced4\" stroke-width=\"0.6\"/>"
    "<rect x=\"9.2\" y=\"31.4\" width=\"18.6\" height=\"2\" rx=\"0.6\" fill=\"#a9b0b8\"/>"
    "<use href=\"#a\"/><use href=\"#a\" transform=\"rotate(120 18 19.6)\"/><use href=\"#a\" transform=\"rotate(240 18 19.6)\"/>";
const char* const kSvgFile =
    "<path d=\"M5.5 2.6 H22.6 L31.4 11.4 V35.4 H5.5 Z\" fill=\"#fbfbfb\" stroke=\"#9c9c9c\" stroke-width=\"1\" stroke-linejoin=\"round\"/>"
    "<path d=\"M22.6 2.6 V11.4 H31.4\" fill=\"#e4e4e4\" stroke=\"#9c9c9c\" stroke-width=\"1\" stroke-linejoin=\"round\"/>";
const char* const kSvgFolder =
    "<defs><linearGradient id=\"f\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\"><stop offset=\"0\" stop-color=\"#ffe9a6\"/><stop offset=\"1\" stop-color=\"#ffcc4f\"/></linearGradient>"
    "<linearGradient id=\"t\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\"><stop offset=\"0\" stop-color=\"#ffd25c\"/><stop offset=\"1\" stop-color=\"#f6b92a\"/></linearGradient></defs>"
    "<path d=\"M2.4 7 Q2.4 5.4 4 5.4 H10.2 Q11.4 5.4 12 6.3 L12.9 8.4 H2.4 Z\" fill=\"url(#t)\"/>"
    "<rect x=\"2.4\" y=\"8.2\" width=\"32.3\" height=\"22.6\" rx=\"1.4\" fill=\"url(#f)\" stroke=\"#f2c25a\" stroke-width=\"0.5\"/>";

// A key that reaches the box in its first kInputShieldMs is dropped (Esc excepted: it answers No, which is always safe), together with the
// shortcuts (Alt+S). Installed on the application for the lifetime of the box: the key goes to the focused button, not to the dialog.
class ConfirmShield final : public QObject {
public:
    explicit ConfirmShield(QWidget* box) : box_(box) { clock_.start(); }
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(!box_) return false;
        const QEvent::Type type = event->type();
        if(type == QEvent::Show && watched == box_) { clock_.restart(); return false; }
        if(type != QEvent::KeyPress && type != QEvent::KeyRelease && type != QEvent::Shortcut) return false;
        if(clock_.hasExpired(ExplorerFilePrompts::kInputShieldMs)) return false;
        const auto* w = qobject_cast<QWidget*>(watched);
        if(!w || !(w == box_ || box_->isAncestorOf(w))) return false;
        if(type != QEvent::Shortcut && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) return false;
        return true;
    }
private:
    QPointer<QWidget> box_;
    QElapsedTimer clock_;
};

}  // namespace

// ------------------------------------------------------------------------------------------------------------------------------
QPixmap ExplorerFilePrompts::iconPixmap(IconKind kind, qreal dpr) {
    QByteArray svg(kSvgHead);
    switch(kind) {
    case IconKind::RecycleBin: svg += kSvgBin; break;
    case IconKind::FileX: svg += kSvgFile; svg += kOrangeX; break;
    case IconKind::FolderX: svg += kSvgFolder; svg += kOrangeX; break;
    case IconKind::Warning: return ExplorerMessageBoxPanel::severityPixmap(Sev::Warning, 32, dpr);
    }
    svg += "</svg>";
    QSvgRenderer renderer(svg);
    dpr = std::max<qreal>(1.0, dpr);
    QImage img(qRound(37 * dpr), qRound(39 * dpr), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        renderer.render(&p, QRectF(QPointF(0, 0), QSizeF(img.size())));
    }
    QPixmap pm = QPixmap::fromImage(img);
    pm.setDevicePixelRatio(dpr);
    return pm;
}

ExplorerFilePrompts::Facts ExplorerFilePrompts::factsOf(const Fm::FilePath& path, int budgetMs) {
    Facts none;
    if(!path.isValid()) return none;
    auto job = newJob();
    job->path = path;
    if(const auto done = runWithBudget(job, budgetMs); done && done->info) return factsFromInfo(done->infoPath, done->info);
    return none;
}

int ExplorerFilePrompts::trashItemCount(const Fm::FilePath& trashRoot, Facts* only, int budgetMs) {
    if(only) *only = Facts();
    if(!trashRoot.isValid()) return -1;
    auto job = newJob();
    job->path = trashRoot;
    job->countTrash = true;
    const auto done = runWithBudget(job, budgetMs);
    if(!done) return -1;
    if(only && done->count == 1 && done->info) *only = factsFromInfo(done->infoPath, done->info);
    return done->count;
}

ExplorerFilePrompts::Plan ExplorerFilePrompts::plan(Kind kind, int count, const Facts& single, bool uncertain) {
    Plan p;
    p.count = count;
    p.facts = single;
    const bool permanent = kind != Kind::MoveToTrash;
    p.uncertain = uncertain && kind == Kind::DeletePermanently;
    if(count == 1) {
        const bool dir = single.valid && single.isDir;
        p.thumbnail = true;
        p.title = dir ? tr("Excluir Pasta") : tr("Excluir Arquivo");
        if(kind == Kind::TooLargeForTrash)     // file: MEASURED (M-B, two paragraphs); folder: INFERRED (same sentence, feminine)
            p.text = dir ? tr("Esta pasta é muito grande para a Lixeira.\n\nDeseja excluí-la permanentemente?")
                         : tr("Este arquivo é muito grande para a Lixeira.\n\nDeseja excluí-lo permanentemente?");
        else if(!permanent) p.text = dir ? tr("Tem certeza de que deseja mover esta pasta para a Lixeira?") : tr("Tem certeza de que deseja mover este arquivo para a Lixeira?");
        else if(p.uncertain) p.text = dir ? tr("Não foi possível verificar se esta pasta pode ir para a Lixeira. Tem certeza de que deseja excluí-la permanentemente?")
                                          : tr("Não foi possível verificar se este arquivo pode ir para a Lixeira. Tem certeza de que deseja excluí-lo permanentemente?");
        else p.text = dir ? tr("Tem certeza de que deseja excluir a pasta permanentemente?") : tr("Tem certeza de que deseja excluir este arquivo permanentemente?");
        p.icon = !permanent ? IconKind::RecycleBin : (dir ? IconKind::FolderX : IconKind::FileX);
        p.dataLines << explorerSafeText(single.name);           // a name is attacker-controlled text: bidi / control characters never reach the box
        if(single.valid) {
            if(dir) {
                // Windows shows the creation date of a folder; a file system that does not keep one gets the modification date, under its own name
                if(single.created > 0) p.dataLines << tr("Data da criação: %1").arg(explorerDateText(single.created));
                else if(single.modified > 0) p.dataLines << tr("Data de modificação: %1").arg(explorerDateText(single.modified));
            } else {
                p.dataLines << tr("Tipo: %1").arg(explorerTypeText(explorerSafeText(single.name), false));
                p.dataLines << tr("Tamanho: %1").arg(explorerInfoTipSize(single.size, explorerInfoTipLocale()));
                if(single.modified > 0) p.dataLines << tr("Data de modificação: %1").arg(explorerDateText(single.modified));
            }
        }
        if(!single.originalPath.isEmpty()) p.dataLines << tr("Local original:") << explorerSafeText(single.originalPath);
        return p;
    }
    p.title = tr("Excluir Vários Arquivos");
    if(!permanent) {
        p.text = tr("Tem certeza de que deseja mover estes %1 itens para a Lixeira?").arg(count);
        p.icon = IconKind::RecycleBin;
    } else {
        p.text = p.uncertain ? tr("Não foi possível verificar se estes %1 itens podem ir para a Lixeira. Tem certeza de que deseja excluí-los permanentemente?").arg(count)
               : count > 1 ? tr("Tem certeza de que deseja excluir permanentemente estes %1 itens?").arg(count)
                           : tr("Tem certeza de que deseja excluir permanentemente todos os itens da Lixeira?");    // INFERRED: count unknown
        p.icon = IconKind::Warning;
    }
    return p;
}

bool ExplorerFilePrompts::yesIsDefault() {
    // the user's choice, read now (not cached): the next box follows a change made in the settings window
    auto* app = qobject_cast<Application*>(qApp);
    return app && app->settings().confirmDeleteYesDefault();
}

namespace {
QPixmap thumbnailOf(const ExplorerFilePrompts::Plan& plan, qreal dpr) {
    QPixmap thumb;
    if(plan.thumbnail) {
        QIcon icon = plan.facts.icon;
        if(icon.isNull()) icon = QIcon::fromTheme(plan.facts.isDir ? QStringLiteral("folder") : QStringLiteral("text-x-generic"));
        if(!icon.isNull()) thumb = icon.pixmap(QSize(60, 60), dpr);
    }
    return thumb;
}
}  // namespace

void ExplorerFilePrompts::configure(ExplorerMessageBox& box, const Plan& plan, qreal dpr) {
    box.setProfile(ExplorerMessageBoxSpec::Profile::Confirm);
    box.setAppearance(g_appearance);
    box.setTitle(plan.title);
    box.setText(plan.text);
    if(plan.icon == IconKind::Warning) box.setSeverity(Sev::Warning);
    else box.setIconPixmap(iconPixmap(plan.icon, dpr));
    if(plan.reserveLines > 0 || plan.reserveThumb) box.reserveDataBlock(plan.reserveLines, plan.reserveThumb);   // the properties are still being read
    if(!plan.dataLines.isEmpty()) box.setDataLines(plan.dataLines, thumbnailOf(plan, dpr));
    box.addButton(tr("&Sim"), ExplorerMessageBoxSpec::Role::Accept, QMessageBox::Yes);
    box.addButton(tr("&Não"), ExplorerMessageBoxSpec::Role::Reject, QMessageBox::No);
    box.setDefaultButton(yesIsDefault() ? int(QMessageBox::Yes) : int(QMessageBox::No));   // No unless the user chose Yes
    box.setEscapeButton(QMessageBox::No);       // Esc, the X and Alt+F4: No
}

bool ExplorerFilePrompts::ask(const Plan& plan, QWidget* owner, LateSource late) {
    if(g_open) return false;
    g_open = true;
    QWidget* top = owner ? owner->window() : nullptr;
    const qreal dpr = top ? top->devicePixelRatioF() : qApp->devicePixelRatio();
    int answer = 0;
    {
        // on the heap behind a QPointer: if the owner window goes away while the box is open Qt deletes the box with it (a stack box would be
        // destroyed twice); the answer is then "not Sim"
        QPointer<ExplorerMessageBox> box = new ExplorerMessageBox(top);
        configure(*box, plan, dpr);
        if(late) {
            // Properties that come in after the box is up: filled IN PLACE (no rebuild), the buttons / focus / default / shield stay as they are.
            auto* poll = new QTimer(box);
            QObject::connect(poll, &QTimer::timeout, box.data(), [box, poll, late, plan, dpr]() mutable {
                Plan next = plan;
                const Late state = late(&next);
                if(state == Late::Wait) return;
                poll->stop();
                if(state != Late::Ready || !box) return;
                ExplorerMessageBoxPanel::LateContent c;
                c.title = next.title;
                c.text = next.text;
                if(next.icon != IconKind::Warning) c.iconPixmap = iconPixmap(next.icon, dpr);
                c.setData = !next.dataLines.isEmpty();
                c.dataLines = next.dataLines;
                c.dataPixmap = thumbnailOf(next, dpr);
                box->updateLateContent(c);
            });
            poll->start(kLatePollMs);
        }
        ConfirmShield shield(box);
        qApp->installEventFilter(&shield);
        answer = box->exec();
        qApp->removeEventFilter(&shield);
        if(box) delete box;
    }
    g_open = false;
    return answer == QMessageBox::Yes;
}

bool ExplorerFilePrompts::isTooLargeForTrash(const GError* error) {
    return error && error->domain == G_IO_ERROR && error->code == G_IO_ERROR_NO_SPACE;
}

bool ExplorerFilePrompts::askTooLargeForTrash(const Fm::FilePath& item, QWidget* owner) {
    if(g_preparing || g_open || !item.isValid()) return false;      // one question at a time: the item is simply left alone
    g_preparing = true;
    Facts facts = factsOf(item, kInteractiveBudgetMs);
    if(!facts.valid) {
        const Fm::CStrPtr base = item.baseName();
        facts.name = base ? QString::fromUtf8(base.get()) : QString();
    }
    const Plan p = plan(Kind::TooLargeForTrash, 1, facts);
    g_preparing = false;
    return ask(p, owner);
}

ItemIdentity ExplorerFilePrompts::identityOf(const Fm::FilePath& item) {
    ItemIdentity id;
    if(!item.isValid()) return id;
    const Fm::CStrPtr local = item.localPath();
    if(!local) return id;                                   // not a local file: nothing to compare
    id.local = true;
    struct statx st;
    if(statx(AT_FDCWD, local.get(), AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT, STATX_TYPE | STATX_INO | STATX_MTIME, &st) != 0) return id;
    if(!(st.stx_mask & STATX_TYPE) || !(st.stx_mask & STATX_INO) || !(st.stx_mask & STATX_MTIME)) return id;
    id.known = true;
    id.dev = makedev(st.stx_dev_major, st.stx_dev_minor);
    id.ino = st.stx_ino;
    id.mtimeSec = st.stx_mtime.tv_sec;
    id.mtimeNsec = st.stx_mtime.tv_nsec;
    id.type = st.stx_mode & S_IFMT;
    return id;
}

namespace {
// The app's own error box (Win32 profile, one OK) for permanent deletions the user agreed to but that were not carried out.
void reportNotDeleted(const QStringList& names, QWidget* parent) {
    if(names.isEmpty()) return;
    constexpr int kListed = 8;
    QString list;
    for(int i = 0; i < names.size() && i < kListed; ++i) list += QStringLiteral("\n") + ExplorerSafeText::safeName(names[i]);
    if(names.size() > kListed) list += QStringLiteral("\n") + ExplorerFilePrompts::tr("e mais %1").arg(names.size() - kListed);
    const QString text = (names.size() == 1 ? ExplorerFilePrompts::tr("O item mudou depois da sua resposta e não foi excluído:")
                                            : ExplorerFilePrompts::tr("Os itens mudaram depois da sua resposta e não foram excluídos:")) + list;
    QWidget* top = parent ? parent->window() : nullptr;
    auto* box = new ExplorerMessageBox(top);
    box->setProfile(ExplorerMessageBox::Profile::Win32);
    box->setSeverity(ExplorerMessageBox::Severity::Warning);
    box->setTitle(ExplorerFilePrompts::tr("Excluir"));
    box->setTextFormat(Qt::PlainText);                           // file names are text, never HTML
    box->setText(text);
    box->addButton(ExplorerFilePrompts::tr("OK"), ExplorerMessageBox::Role::Accept, QMessageBox::Ok);
    box->setDefaultButton(QMessageBox::Ok);
    box->setEscapeButton(QMessageBox::Ok);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}
}  // namespace

void ExplorerFilePrompts::deleteAfterOperation(Fm::FileOperation* op, std::shared_ptr<DeferredDeletes> items, QWidget* parent) {
    if(!op || !items) return;
    QPointer<QWidget> where(parent);
    QObject::connect(op, &Fm::FileOperation::finished, op, [op, items, where] {
        // Only an operation that ended on its own deletes anything: a cancel of any kind (the window's, an error page's Cancel, the X, Alt+F4, a
        // critical error) marks the list, and the job itself says it was cancelled.
        if(items->cancelled() || op->isCancelled()) { items->cancel(); return; }
        std::vector<DeferredDeletes::Entry> entries = items->take();
        if(entries.empty()) return;
        Fm::FilePathList list;
        QStringList changed;
        for(const auto& e : entries) {
            // still the file the user answered about? (an item that is not local can only be compared by its path)
            const bool same = !e.identity.local || (e.identity.known && identityOf(e.path) == e.identity);
            if(same) list.push_back(e.path);
            else {
                const Fm::CStrPtr base = e.path.baseName();
                changed << (base ? QString::fromUtf8(base.get()) : QString());
            }
        }
        // later, from the event loop: finished() is emitted inside the operation's own completion
        QTimer::singleShot(0, qApp, [list = std::move(list), changed, where]() mutable {
            if(!list.empty()) deleteFiles(std::move(list), false, where.data());
            reportNotDeleted(changed, where.data());
        });
    });
}

void ExplorerFilePrompts::setOperationHook(OperationHook h) { hook() = std::move(h); }
void ExplorerFilePrompts::setCanTrashHook(CanTrashHook h) { canTrashHook() = std::move(h); }
void ExplorerFilePrompts::setProbeHook(ProbeHook h) { probeHook() = std::move(h); }

ExplorerFilePrompts::TrashSupport ExplorerFilePrompts::trashSupport(const Fm::FilePathList& paths, int budgetMs) {
    if(paths.empty()) return TrashSupport::Yes;
    if(canTrashHook()) {                                       // tests: a file system with no Recycle Bin, simulated
        for(const auto& p : paths) if(!canTrashHook()(p)) return TrashSupport::No;
        return TrashSupport::Yes;
    }
    auto job = newJob();
    job->paths = paths;
    job->checkTrash = true;
    job->noUsbTrash = fm_config && fm_config->no_usb_trash;
    const auto done = runWithBudget(job, budgetMs);
    return done ? done->support : TrashSupport::Unknown;
}

void ExplorerFilePrompts::setAppearance(ExplorerMessageBoxSpec::Appearance a) { g_appearance = a; }

namespace {
Fm::FileOperation* runOperation(ExplorerFilePrompts::Kind kind, Fm::FilePathList paths, QWidget* parent) {
    if(hook()) { hook()(kind, paths); return nullptr; }
    // prompt = false: the question was ours, libfm must not ask it again
    if(kind == ExplorerFilePrompts::Kind::MoveToTrash) return ExplorerUndo::watch(Fm::FileOperation::trashFiles(paths, false, parent), paths);   // Ctrl+Z history
    return Fm::FileOperation::deleteFiles(std::move(paths), false, parent);
}

// A worker that outlives the interactive wait but is still wanted while the box is up. Cancelled when the box is gone or the budget of the
// whole read (kQueryBudgetMs) has run out.
struct LateRead {
    std::shared_ptr<Job> job;
    QElapsedTimer age;
    LateRead() { age.start(); }
    ~LateRead() { if(job && !jobFinished(job)) g_cancellable_cancel(job->cancel.get()); }
    // Wait: still running within the budget; Gone: over budget (cancelled) or no usable answer; Ready: finished (the caller reads `job`).
    ExplorerFilePrompts::Late poll() {
        if(!jobFinished(job)) {
            if(!age.hasExpired(ExplorerFilePrompts::kQueryBudgetMs)) return ExplorerFilePrompts::Late::Wait;
            g_cancellable_cancel(job->cancel.get());
            return ExplorerFilePrompts::Late::Gone;
        }
        return ExplorerFilePrompts::Late::Ready;
    }
};

// Reads what the box needs and asks; true only for "Sim".
bool confirmPaths(ExplorerFilePrompts::Kind kind, const Fm::FilePathList& paths, QWidget* owner, bool uncertain = false) {
    if(g_preparing || g_open) return false;
    g_preparing = true;
    ExplorerFilePrompts::Facts facts;
    std::shared_ptr<LateRead> lateRead;
    if(paths.size() == 1) {
        // a person waits for the properties at most kInteractiveBudgetMs (a hung mount must not hold the box back): then the box names the item by
        // its path, keeps the room of the lines still to come and fills them in place if the worker answers while the box is up (M5)
        auto job = newJob();
        job->path = paths.front();
        const bool started = paths.front().isValid() && startJob(job);
        const bool done = started && waitJob(job, ExplorerFilePrompts::kInteractiveBudgetMs);
        if(done && job->info) facts = factsFromInfo(job->infoPath, job->info);
        if(started && !done) { lateRead = std::make_shared<LateRead>(); lateRead->job = job; }
        if(!facts.valid) {
            const Fm::CStrPtr base = paths.front().baseName();
            facts.name = base ? QString::fromUtf8(base.get()) : QString();
        }
    }
    auto plan = ExplorerFilePrompts::plan(kind, int(paths.size()), facts, uncertain);
    ExplorerFilePrompts::LateSource source;
    if(lateRead) {
        plan.reserveThumb = true;
        plan.reserveLines = paths.front().hasUriScheme("trash") ? 6 : 4;      // name / type / size / date (+ "Local original:" and the path, in the Recycle Bin)
        source = [lateRead, kind, uncertain](ExplorerFilePrompts::Plan* out) {
            const auto state = lateRead->poll();
            if(state != ExplorerFilePrompts::Late::Ready) return state;
            if(!lateRead->job->info) return ExplorerFilePrompts::Late::Gone;
            *out = ExplorerFilePrompts::plan(kind, 1, factsFromInfo(lateRead->job->infoPath, lateRead->job->info), uncertain);
            return ExplorerFilePrompts::Late::Ready;
        };
    }
    g_preparing = false;
    return ExplorerFilePrompts::ask(plan, owner, std::move(source));
}
}  // namespace

Fm::FileOperation* ExplorerFilePrompts::trashFiles(Fm::FilePathList paths, bool prompt, QWidget* parent) {
    if(paths.empty()) return nullptr;
    // An item that cannot go to the Recycle Bin must never reach libfm's trash job: it would ask "delete them instead?" itself, afterwards, with
    // its own box (English, Yes as the default, no 400 ms shield, not the option of the user). The question is ours, up front, and it is about the
    // PERMANENT deletion of every item (the box says so: "excluir permanentemente estes N itens"), whatever `prompt` and ConfirmDelete say.
    // The same when the answer could not be had (Unknown: the query did not finish in kInteractiveBudgetMs -- a hung mount -- or failed): not
    // being sure is not a reason to let libfm ask; the box says that the Recycle Bin could not be verified. No is the default, Esc / X are No.
    if(g_deciding) return nullptr;                   // re-entered while the answer is awaited (no user input is dispatched meanwhile): do nothing
    QPointer<QWidget> owner(parent);
    g_deciding = true;
    const TrashSupport support = trashSupport(paths, kInteractiveBudgetMs);
    g_deciding = false;
    if(parent && !owner) return nullptr;             // the window went away while the answer was awaited: nothing is deleted behind its back
    if(support != TrashSupport::Yes) {
        if(!confirmPaths(Kind::DeletePermanently, paths, owner.data(), support == TrashSupport::Unknown)) return nullptr;
        return runOperation(Kind::DeletePermanently, std::move(paths), owner.data());
    }
    if(prompt && !confirmPaths(Kind::MoveToTrash, paths, owner.data())) return nullptr;
    return runOperation(Kind::MoveToTrash, std::move(paths), owner.data());
}

Fm::FileOperation* ExplorerFilePrompts::deleteFiles(Fm::FilePathList paths, bool prompt, QWidget* parent) {
    if(paths.empty()) return nullptr;
    if(prompt && !confirmPaths(Kind::DeletePermanently, paths, parent)) return nullptr;
    return runOperation(Kind::DeletePermanently, std::move(paths), parent);
}

Fm::FileOperation* ExplorerFilePrompts::emptyTrash(const Fm::FilePath& trashRoot, QWidget* owner) {
    if(!trashRoot.isValid() || g_preparing || g_open) return nullptr;
    g_preparing = true;
    Facts only;
    int count = -1;
    std::shared_ptr<LateRead> lateRead;
    {
        auto job = newJob();
        job->path = trashRoot;
        job->countTrash = true;
        const bool started = startJob(job);
        const bool done = started && waitJob(job, kInteractiveBudgetMs);
        if(done) {
            count = job->count;
            if(count == 1 && job->info) only = factsFromInfo(job->infoPath, job->info);
        } else if(started) {
            lateRead = std::make_shared<LateRead>();
            lateRead->job = job;
        }
    }
    g_preparing = false;
    if(count == 0) return nullptr;                                      // nothing to empty: no question, no job
    LateSource source;
    if(lateRead) {
        // the count arrives while the box says "todos os itens da Lixeira": with 2 or more the sentence gets its number in place (one item or
        // none would change the whole box -- title, icon, data rows -- and stays the generic, true sentence)
        source = [lateRead](Plan* out) {
            const auto state = lateRead->poll();
            if(state != Late::Ready) return state;
            if(lateRead->job->count < 2) return Late::Gone;
            *out = plan(Kind::EmptyTrash, lateRead->job->count, Facts());
            return Late::Ready;
        };
    }
    if(!ask(plan(Kind::EmptyTrash, count, only), owner, std::move(source))) return nullptr;
    return runOperation(Kind::EmptyTrash, Fm::FilePathList{trashRoot}, nullptr);
}

Fm::FileOperation* ExplorerFilePrompts::deleteSelection(Fm::FilePathList paths, bool permanent, QWidget* parent) {
    if(paths.empty()) return nullptr;
    auto* app = qobject_cast<Application*>(qApp);
    if(!app) return nullptr;
    Settings& settings = app->settings();
    const bool inTrash = paths.front().hasUriScheme("trash");       // what is in the Recycle Bin is deleted, not trashed again
    if(settings.useTrash() && !permanent && !inTrash) return trashFiles(std::move(paths), settings.confirmTrash(), parent);
    return deleteFiles(std::move(paths), settings.confirmDelete(), parent);
}

void ExplorerFilePrompts::interceptFileMenu(Fm::FileMenu* menu, QWidget* owner) {
    QAction* del = menu ? menu->deleteAction() : nullptr;
    if(!del || del->property("explorerDeleteIntercepted").toBool()) return;
    del->setProperty("explorerDeleteIntercepted", true);
    // libfm's handler (Fm::FileMenu::onDeleteTriggered) asks in English, with no shield and no option: it is cut off, the command is ours.
    QObject::disconnect(del, &QAction::triggered, menu, nullptr);
    const Fm::FilePathList paths = menu->files().paths();
    QPointer<QWidget> win(owner);
    // later, from the event loop: the box is a nested loop and must not run inside the slot of the menu (the menu is deleted after exec())
    QObject::connect(del, &QAction::triggered, del, [paths, win] {
        QTimer::singleShot(0, qApp, [paths, win] { deleteSelection(paths, false, win.data()); });
    });
}

void ExplorerFilePrompts::interceptFolderMenu(Fm::FolderMenu* menu, const Fm::FilePath& folder, QWidget* owner) {
    // The folder menu of the Recycle Bin starts with libfm's "Empty Trash" entry (added by its constructor, before anything else), wired to
    // deleteFiles(trash:///, prompt = true) -- but ONLY when the folder is not empty at the moment the menu is built. With the Recycle Bin empty
    // or still loading the first action is one of libfm's own typed entries ("Select All" in the multi-selection views): that one must keep
    // its handler. libfm exposes its entries by pointer, so the entry is recognised by what it is NOT, and by the separator libfm adds
    // right after it, never by its position alone (or by its text, which a translation changes).
    if(!menu || !folder.isValid() || !folder.hasUriScheme("trash")) return;
    const QList<QAction*> actions = menu->actions();
    QAction* empty = actions.value(0);
    if(!empty || empty->isSeparator() || empty->menu() || empty->property("explorerEmptyIntercepted").toBool()) return;
    for(const QAction* typed : {menu->createAction(), menu->pasteAction(), menu->selectAllAction(), menu->invertSelectionAction(), menu->sortAction(),
                                menu->showHiddenAction(), menu->propertiesAction()}) {
        if(typed && typed == empty) return;
    }
    if(QAction* next = actions.value(1); !next || !next->isSeparator()) return;
    empty->setProperty("explorerEmptyIntercepted", true);
    empty->setText(tr("Esvaziar Lixeira"));   // libfm's label is English ("Empty Trash"); Windows: Esvaziar Recycle Bin / Empty Recycle Bin
    empty->setObjectName(QStringLiteral("explorerEmptyTrash"));
    QObject::disconnect(empty, &QAction::triggered, nullptr, nullptr);
    QPointer<QWidget> win(owner);
    QObject::connect(empty, &QAction::triggered, empty, [win] {
        QTimer::singleShot(0, qApp, [win] { emptyTrash(Fm::FilePath::fromUri("trash:///"), win.data()); });
    });
}

}  // namespace PCManFM
