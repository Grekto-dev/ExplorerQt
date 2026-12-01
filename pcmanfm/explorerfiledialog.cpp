// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfiledialog.h"

// FD-2a: the shell of the common file dialog. It owns NO decision about names (that is ExplorerFd:: / ExplorerFdFooter) and NO file listing (that is
// ExplorerFdParts): it keeps the QFileDialog-compatible state, composes the two children, wires their signals, and is the WINDOW: measured size /
// minimum / first position / owner / memory under an explicit key / Esc, X and Alt+F4 / input shield / initial focus / Tab order / footer band.
// Everything the user chooses reaches the caller only through ExplorerFdFooter::acceptRequested (already resolved and confirmed).

#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerfdcore.h"
#include "explorerfdfooter.h"
#include "explorerfdparts.h"
#include "explorerframeddialog.h"
#include "explorericons.h"
#include "explorerwindowshape.h"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMap>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QTimer>
#include <QScreen>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

namespace {
std::function<void(ExplorerFileDialog&)>& scriptHook() {
    static std::function<void(ExplorerFileDialog&)> hook;
    return hook;
}
int g_shieldMs = ExplorerFileDialog::kDefaultInputShieldMs;

QString tr_(const char* source) { return QCoreApplication::translate("ExplorerFileDialog", source); }

ExplorerFd::FileMode coreMode(QFileDialog::FileMode m) {
    switch(int(m)) {
    case 1: return ExplorerFd::FileMode::ExistingFile;
    case 2: case 4: return ExplorerFd::FileMode::Directory;   // 4 = the deprecated DirectoryOnly
    case 3: return ExplorerFd::FileMode::ExistingFiles;
    default: return ExplorerFd::FileMode::AnyFile;
    }
}

QString homeDir() {
    const QString h = ExplorerFd::environment().homeDir;
    return QDir::cleanPath(QDir::current().absoluteFilePath(h.isEmpty() ? QDir::homePath() : h));
}
bool isRemote(const QString& path) {
    const auto& fn = ExplorerFd::environment().isRemoteMount;
    return fn && fn(path);
}
// A local path from a URL: `file:` only, never the UNC / host forms (`file://host/x` becomes `//host/x`: not a silent network access).
QString localFileOf(const QUrl& url) {
    if(!url.isLocalFile()) return QString();
    const QString p = url.toLocalFile();
    return p.startsWith(QLatin1String("//")) ? QString() : p;
}

// ---- the footer band: #F0F0F0 light / #383838 dark (measured), painted under the footer's own widgets, following the live theme -----------------------
class FooterBand final : public QWidget {
public:
    FooterBand(QDialog* dialog, QWidget* parent): QWidget(parent), dialog_(dialog) { setObjectName(QStringLiteral("explorerFdFooterBand")); }
protected:
    void paintEvent(QPaintEvent*) override {
        const bool dark = dialog_ && ExplorerDialogSkin::isDressed(dialog_) ? ExplorerDialogSkin::darkOf(dialog_) : ExplorerDialogTheme::paletteIsDark();
        QPainter p(this);
        p.fillRect(rect(), dark ? QColor(0x38, 0x38, 0x38) : QColor(0xf0, 0xf0, 0xf0));
    }
    void changeEvent(QEvent* e) override {
        QWidget::changeEvent(e);
        if(e->type() == QEvent::PaletteChange || e->type() == QEvent::StyleChange) update();
    }
private:
    QPointer<QDialog> dialog_;
};

// ---- size / position memory ------------------------------------------------------------------------------------------------------------------------
constexpr int kMaxRemembered = 64;
constexpr qint64 kMaxMemoryFile = 64 * 1024;

bool validKey(const QString& key) {
    if(key.isEmpty() || key.size() > 80) return false;
    for(const QChar c : key) {
        const ushort u = c.unicode();
        const bool ok = (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == '-' || u == '_' || u == '.' || u == '{' || u == '}' || u == ':';
        if(!ok) return false;
    }
    return true;
}
QString memoryFile() {
    const QString dir = ExplorerFd::environment().storageDir;
    return dir.isEmpty() ? QString() : dir + QStringLiteral("/file-dialog-windows.json");
}
struct Remembered { QString key; QRect rect; int nav = 0; };   // nav: the pane width the user dragged to (0: none)
QList<Remembered> loadMemory() {
    QList<Remembered> out;
    const QString path = memoryFile();
    if(path.isEmpty()) return out;
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly) || f.size() > kMaxMemoryFile) return out;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if(!doc.isArray()) return out;
    for(const QJsonValue& v : doc.array()) {
        const QJsonObject o = v.toObject();
        const QString key = o.value(QLatin1String("key")).toString();
        if(!validKey(key)) continue;
        const auto num = [&](const char* name) { return o.value(QLatin1String(name)).toDouble(0); };
        const double x = num("x"), y = num("y"), w = num("w"), h = num("h");
        if(w < 1 || h < 1 || w > 100000 || h > 100000 || x < -1e6 || x > 1e6 || y < -1e6 || y > 1e6) continue;
        const double nav = num("nav");
        out.push_back({key, QRect(int(x), int(y), int(w), int(h)), (nav >= 1 && nav <= 10000) ? int(nav) : 0});
        if(out.size() >= kMaxRemembered) break;
    }
    return out;
}
void saveMemory(const QString& key, const QRect& rect, int nav) {
    const QString path = memoryFile();
    if(path.isEmpty() || !validKey(key)) return;
    QList<Remembered> all = loadMemory();
    all.erase(std::remove_if(all.begin(), all.end(), [&](const Remembered& r) { return r.key == key; }), all.end());
    all.push_back({key, rect, nav});
    while(all.size() > kMaxRemembered) all.removeFirst();   // the oldest goes
    QJsonArray arr;
    for(const Remembered& r : all) {
        QJsonObject o{{QStringLiteral("key"), r.key}, {QStringLiteral("x"), r.rect.x()}, {QStringLiteral("y"), r.rect.y()}, {QStringLiteral("w"), r.rect.width()}, {QStringLiteral("h"), r.rect.height()}};
        if(r.nav > 0) o.insert(QStringLiteral("nav"), r.nav);
        arr.append(o);
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);   // owner only: it is the user's window layout
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    f.commit();
}

// ---- where an owner's visible frame starts ---------------------------------------------------------------------------------------------------------------
QPoint visibleTopLeftOf(QWidget* owner) {
    if(auto* framed = qobject_cast<ExplorerFramedDialog*>(owner)) return framed->geometry().topLeft() + framed->visibleFrame().topLeft();
    if(auto* dlg = qobject_cast<QDialog*>(owner))
        if(ExplorerDialogChrome* c = ExplorerDialogSkin::chromeOf(dlg)) return dlg->geometry().topLeft() + c->frameRect().topLeft();
    if(PCManFM::ExplorerWindowShapeController::of(owner)) return PCManFM::ExplorerWindowShapeController::visibleFrameGlobal(owner).topLeft();
    return owner->frameGeometry().topLeft();
}
}  // namespace

// The first 400 ms after a show: Enter / Space / shortcuts / mouse presses aimed at the dialog are swallowed (a double click or a held Enter from the
// window that opened it must not press a button here). Printable keys and Esc pass: Esc only cancels, and typing a name right away must work.
class ExplorerFileDialog::Shield final : public QObject {
public:
    explicit Shield(ExplorerFileDialog* dialog): dialog_(dialog) {}
    void restart() { clock_.start(); running_ = true; }
    bool active() const { return running_ && g_shieldMs > 0 && !clock_.hasExpired(g_shieldMs); }
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(!dialog_ || !active()) return false;
        switch(event->type()) {
        case QEvent::KeyPress: case QEvent::KeyRelease: {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if(key != Qt::Key_Return && key != Qt::Key_Enter && key != Qt::Key_Space) return false;
            break;
        }
        case QEvent::Shortcut: case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::MouseButtonDblClick: break;
        default: return false;
        }
        const auto* w = qobject_cast<QWidget*>(watched);
        return w && (w == dialog_ || dialog_->isAncestorOf(w));
    }
private:
    QPointer<ExplorerFileDialog> dialog_;
    QElapsedTimer clock_;
    bool running_ = false;
};

class ExplorerFileDialog::Private {
public:
    explicit Private(ExplorerFileDialog* dialog): q(dialog) {}
    ExplorerFileDialog* q;
    ExplorerFdParts* parts = nullptr;
    ExplorerFdFooter* footer = nullptr;
    QWidget* band = nullptr;
    Shield* shield = nullptr;
    const ExplorerFd::Fs* fs = nullptr;

    FileMode fileMode = QFileDialog::AnyFile;
    AcceptMode acceptMode = QFileDialog::AcceptOpen;
    Options options;
    QString directory;
    QStringList rawFilters;                     // as the caller gave them (split at ";;"), the labels selectedNameFilter() returns
    QList<ExplorerFd::NameFilter> parsed;       // what the core made of them (or of the default "all files" when the caller gave none)
    int filterIndex = -1;
    QString defaultSuffix;
    QMap<int, QString> labels;
    QStringList schemes{QStringLiteral("file")};
    QStringList selectedFiles;
    QList<QUrl> selectedUrls;
    QString rememberKey;
    bool explicitTitle = false, settingTitle = false, placed = false, typedFilterActive = false;
    bool foldersHidden = false;      // Save as: "Ocultar pastas" used (the window is the short one)
    QSize restoreVisible;            // the visible size to go back to when the folders are shown again
    // FD-10: the measured width (706 / 611) is for a 154 px nav pane. A pane that needs more room (pt-BR labels, a scroll bar) widens the window by
    // the same amount, so the LIST keeps its measured width (Nome 272 / Data 144 / Tipo 120). The minimum always follows; the opening width follows while
    // the places fill in (followNav), until the user's own sizing (hiding the folders) or the settle timer ends it.
    bool followNav = false;
    int navExtraApplied = 0;

    // what was last pushed to the children (they may do real work on a setter: only changes go through)
    struct Pushed { int fileMode = -1, acceptMode = -1, filter = -2; bool dirsOnly = false, multi = false, readOnly = false, confirm = true, haveBool = false; QString suffix; } pushed;

    ExplorerDialogChrome* chrome() const { return ExplorerDialogSkin::chromeOf(q); }
    QSize outerFor(const QSize& visible) const { const auto* c = chrome(); return c ? visible + QSize(2 * c->margin(), 2 * c->margin()) : visible - QSize(2, ExplorerDialogChrome::kTitleHeight + 1); }
    int margin() const { const auto* c = chrome(); return c ? c->margin() : 0; }
    QSize visibleNow() const { const auto* c = chrome(); return c ? c->visibleSize() : q->size() + QSize(2, ExplorerDialogChrome::kTitleHeight + 1); }

    QString defaultTitle() const {
        if(fileMode == QFileDialog::Directory) return tr_("Selecionar pasta");
        return acceptMode == QFileDialog::AcceptSave ? tr_("Salvar como") : tr_("Abrir");
    }
    void applyTitle() {
        if(explicitTitle) return;
        settingTitle = true;
        q->setWindowTitle(defaultTitle());
        settingTitle = false;
    }
    bool dirsOnly() const { return coreMode(fileMode) == ExplorerFd::FileMode::Directory; }   // the folder picker lists only folders (Windows), ShowDirsOnly or not

    ExplorerFd::NameFilter effectiveFilter() const {
        if(dirsOnly()) return ExplorerFd::NameFilter();   // no Type combo in the folder picker: nothing to filter by
        return parsed.value(std::max(0, filterIndex));
    }
    void reparse() {
        QStringList src = rawFilters;
        if(src.isEmpty()) src << QCoreApplication::translate("ExplorerFileDialog", "Todos os arquivos (*)");
        parsed = ExplorerFd::parseNameFilters(src, options.testFlag(QFileDialog::HideNameFilterDetails));
    }
    void pushFilters() {
        const int idx = std::max(0, filterIndex);
        footer->setNameFilters(parsed);
        footer->setCurrentFilter(idx);
        parts->setNameFilter(effectiveFilter());
        typedFilterActive = false;   // the Type combo (re)decides the filter: a typed pattern is gone
        pushed.filter = idx;
    }
    void pushMode() {
        const int fm = int(coreMode(fileMode)), am = int(acceptMode);
        if(fm != pushed.fileMode) { footer->setFileMode(coreMode(fileMode)); pushed.fileMode = fm; }
        if(am != pushed.acceptMode) { footer->setAcceptMode(acceptMode == QFileDialog::AcceptSave ? ExplorerFd::AcceptMode::AcceptSave : ExplorerFd::AcceptMode::AcceptOpen); pushed.acceptMode = am; }
        const bool d = dirsOnly(), m = coreMode(fileMode) == ExplorerFd::FileMode::ExistingFiles, ro = options.testFlag(QFileDialog::ReadOnly), c = !options.testFlag(QFileDialog::DontConfirmOverwrite);
        if(!pushed.haveBool || d != pushed.dirsOnly) parts->setShowOnlyDirs(d);
        if(!pushed.haveBool || m != pushed.multi) parts->setMultiSelection(m);
        if(!pushed.haveBool || ro != pushed.readOnly) parts->setReadOnly(ro);
        if(!pushed.haveBool || c != pushed.confirm) footer->setConfirmOverwrite(c);
        const bool filterChangedByMode = pushed.haveBool && d != pushed.dirsOnly;
        pushed.dirsOnly = d; pushed.multi = m; pushed.readOnly = ro; pushed.confirm = c; pushed.haveBool = true;
        if(filterChangedByMode) parts->setNameFilter(effectiveFilter());
        applyTitle();
        updateMinimum();   // the footer changed height / width with the mode
    }
    void pushDirectory() {
        footer->setDirectory(directory);
        parts->setDirectory(directory);
    }
    void pushSuffix() { if(pushed.suffix != defaultSuffix) { footer->setDefaultSuffix(defaultSuffix); pushed.suffix = defaultSuffix; } }

    QString normalised(const QString& path) const {
        if(path.isEmpty()) return QString();
        return QDir::cleanPath(QDir::current().absoluteFilePath(path));
    }
    // QFileDialog's rule for the starting point: a folder = enter it; a file (existing or not) = its folder and its name pre-filled.
    void setInitial(const QString& path) {
        if(path.isEmpty()) { directory = homeDir(); return; }
        const QString abs = normalised(path);
        const bool trailing = path.endsWith(QLatin1Char('/'));
        const bool isDir = !isRemote(abs) && QFileInfo(abs).isDir();
        if(isDir) { directory = abs; return; }
        const QString parent = QFileInfo(abs).path();
        if(!trailing && !isRemote(parent) && QFileInfo(parent).isDir()) {
            directory = parent;
            footer->setFileName(QFileInfo(abs).fileName());
        }
        else directory = homeDir();
    }

    void finish(const QStringList& pathsIn) {
        if(pathsIn.isEmpty()) return;
        for(const QString& p : pathsIn)
            if(p.isEmpty() || !QDir::isAbsolutePath(p)) return;   // a footer bug must never become a relative or empty answer
        QStringList paths = pathsIn;
        if(coreMode(fileMode) != ExplorerFd::FileMode::ExistingFiles) paths = QStringList{pathsIn.constFirst()};   // one-file modes: one file
        selectedFiles = paths;
        selectedUrls.clear();
        for(const QString& p : paths) selectedUrls.push_back(QUrl::fromLocalFile(p));
        Q_EMIT q->filesSelected(paths);
        if(paths.size() == 1) Q_EMIT q->fileSelected(paths.constFirst());
        q->done(QDialog::Accepted);
    }

    // "Ocultar pastas" / "Procurar Pasta" (MEASURED, save-light): the folders (pane + list) go and the window shrinks to the address row + the footer;
    // the second use brings the same size back.
    void setFoldersHidden(bool hidden) {
        if(hidden == foldersHidden) return;
        const QSize before = visibleNow();
        foldersHidden = hidden;
        followNav = false;   // the user decides the width from here on
        parts->setBrowserHidden(hidden);
        if(hidden) restoreVisible = before;
        if(!placed) return;
        updateMinimum();
        if(hidden) q->resize(outerFor(QSize(before.width(), scaledHiddenHeight())));
        else if(restoreVisible.isValid()) q->resize(outerFor(restoreVisible.expandedTo(minimumVisible())));
    }

    // The short window of "Ocultar pastas" (address row + footer) is the measured one times the same factor as the opening size (the user's request);
    // never under the minimum, which is not scaled.
    int scaledHiddenHeight() const {
        const int minH = minimumVisible().height();
        return std::max(minH, ExplorerFileDialog::scaledOpening(minH));
    }

    void applyTabOrder() {
        // measured (round2/F): Nome, Tipo, Abrir, Cancelar, then the upper part (Subir ... the list last). The footer's editable combos take the
        // focus themselves; the parts report their own measured chain (it changes when the crumbs or the list are recreated: they re-chain themselves).
        QList<QWidget*> seq{footer->nameCombo(), footer->typeCombo(), footer->foldersLink(), footer->acceptButton(), footer->cancelButton()};
        seq << parts->tabChain();
        QWidget* prev = nullptr;
        for(QWidget* w : std::as_const(seq)) {
            if(!w) continue;
            if(prev) QWidget::setTabOrder(prev, w);
            prev = w;
        }
    }

    // The measured Tab stops in order. Qt's own chain is NOT trusted for the walk (it jumped from Cancelar straight to the list in the real
    // dialog although nextInFocusChain() had Subir next): the dialog walks THIS list in focusNextPrevChild().
    QList<QWidget*> tabSequence() const {
        QList<QWidget*> seq{footer->nameCombo(), footer->typeCombo(), footer->foldersLink(), footer->acceptButton(), footer->cancelButton()};
        seq << parts->tabChain();
        QList<QWidget*> out;
        for(QWidget* w : std::as_const(seq))
            if(w && !out.contains(w)) out << w;
        return out;
    }
    bool walk(bool next) {
        const QList<QWidget*> seq = tabSequence();
        QWidget* cur = QApplication::focusWidget();
        if(!cur || !q->isAncestorOf(cur)) return false;
        int at = -1;
        for(int i = 0; i < seq.size() && at < 0; ++i) if(seq.at(i) == cur) at = i;
        for(int i = 0; i < seq.size() && at < 0; ++i) if(seq.at(i)->isAncestorOf(cur)) at = i;   // an inner widget (the line edit of a combo, a header, a crumb flyout)
        if(at < 0) return false;
        for(int k = 1; k <= seq.size(); ++k) {
            QWidget* w = seq.at(((at + (next ? k : -k)) % seq.size() + seq.size()) % seq.size());
            if(w == cur || !w->isVisibleTo(q) || !w->isEnabled() || w->focusPolicy() == Qt::NoFocus) continue;
            w->setFocus(next ? Qt::TabFocusReason : Qt::BacktabFocusReason);
            return true;
        }
        return false;
    }

    // The measured minimum (611x299) is for the measured font. What the children need beyond it (a bigger font, a longer translation: a wider
    // footer, a pane that widens, a taller footer) makes the minimum grow, so nothing ever overlaps or is cut.
    QSize minimumVisible() const {
        const QSize partsMin = parts->minimumSizeHint(), footerMin = footer->minimumSizeHint();
        const int w = std::max({int(kMinimumVisibleWidth) + parts->navExtraWidth(), std::max(partsMin.width(), footerMin.width()) + 2});
        const int need = ExplorerDialogChrome::kTitleHeight + partsMin.height() + footer->heightNow() + 1;
        const int h = foldersHidden ? need : std::max(int(kMinimumVisibleHeight), need);   // hidden folders: the short window (address row + footer)
        return QSize(w, h);
    }
    void updateMinimum() {
        if(!placed) return;
        q->setMinimumSize(outerFor(minimumVisible()));
    }

    // the owner's / the app's icon before the title (MEASURED: 16 px, the Windows common dialog shows the application's); the folder art when there is none
    void applyTitleIcon() {
        ExplorerDialogChrome* c = chrome();
        if(!c) return;
        QIcon icon = q->windowIcon();
        if(icon.isNull()) icon = PCManFM::ExplorerIcons::icon(QStringLiteral("folder"));
        c->setTitleIcon(icon);
    }

    void firstShow() {
        q->ensurePolished();   // ExplorerDialogSkin dresses (frame, margins, resizable) at the polish: sizes below are computed after it
        applyTitleIcon();
        QWidget* owner = q->parentWidget() ? q->parentWidget()->window() : QApplication::activeWindow();
        if(owner == q || (owner && (!owner->isVisible() || owner->isMinimized()))) owner = nullptr;
        QScreen* screen = owner && owner->screen() ? owner->screen() : QGuiApplication::screenAt(QCursor::pos());
        if(!screen) screen = QGuiApplication::primaryScreen();
        const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);

        QSize vis(kVisibleWidth, kVisibleHeight);
        QPoint remembered;
        bool haveRemembered = false;
        if(validKey(rememberKey)) {
            for(const Remembered& r : loadMemory()) {
                if(r.key != rememberKey) continue;
                vis = r.rect.size();
                if(r.nav > 0) parts->setNavWidth(r.nav);   // the pane the user dragged: before the minimum is computed
                remembered = r.rect.topLeft();
                haveRemembered = true;
            }
        }
        const QSize minVis = minimumVisible();
        if(!haveRemembered) {   // the default opens as wide as the measured size PLUS what the pane needs beyond its measured 154 px (the places may still fill in: followNav)
            navExtraApplied = parts->navExtraWidth();
            vis.setWidth(vis.width() + navExtraApplied);
            followNav = true;
            QTimer::singleShot(2500, q, [this] { followNav = false; });
        }
        vis = QSize(std::min(vis.width(), std::max(minVis.width(), avail.width())), std::min(vis.height(), std::max(minVis.height(), avail.height()))).expandedTo(minVis);   // never under the minimum, never bigger than the screen
        q->setMinimumSize(outerFor(minVis));
        q->resize(outerFor(vis).expandedTo(outerFor(minVis)));

        if(!q->testAttribute(Qt::WA_Moved)) {   // a position the caller set stays
            QPoint tl;
            bool fits = false;
            if(haveRemembered) {   // the title strip must be reachable on some screen
                for(const QScreen* s : QGuiApplication::screens()) {
                    const QRect strip = QRect(remembered, QSize(vis.width(), ExplorerDialogChrome::kTitleHeight)).intersected(s->availableGeometry());
                    if(strip.width() >= 100 && strip.height() >= ExplorerDialogChrome::kTitleHeight) fits = true;
                }
            }
            if(fits) tl = remembered;
            else if(owner) tl = visibleTopLeftOf(owner) + QPoint(8, ExplorerDialogChrome::kTitleHeight);   // measured: owner's corner + (8, 31)
            else tl = avail.center() - QPoint(vis.width() / 2, vis.height() / 2);   // unmeasured: no owner = centred on the screen of the pointer
            tl.setX(std::max(avail.left(), std::min(tl.x(), avail.right() + 1 - vis.width())));
            tl.setY(std::max(avail.top(), std::min(tl.y(), avail.bottom() + 1 - vis.height())));
            const int m = margin();
            q->move(tl.x() - m, tl.y() - m);
        }
        if(!q->parentWidget() && owner) {   // without a parent widget the window manager still needs the owner: transient = over it and off the taskbar
            q->create();
            if(q->windowHandle() && owner->windowHandle()) q->windowHandle()->setTransientParent(owner->windowHandle());
        }
        applyTabOrder();
    }

    void remember() {
        if(!placed || foldersHidden || !q->isVisible() || q->isMaximized() || q->isFullScreen() || !validKey(rememberKey)) return;   // the short window (hidden folders) is not the layout to remember
        saveMemory(rememberKey, q->visibleFrameGlobal(), parts->chosenNavWidth());
    }
};

ExplorerFileDialog::ExplorerFileDialog(QWidget* parent, const QString& caption, const QString& directory, const QString& filter):
    QDialog(parent),
    d(new Private(this)) {
    setProperty("explorerFileDialog", true);   // ExplorerDialogSkin dresses it by this property (FD-3), not by qobject_cast<QFileDialog*>
    setModal(true);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);

    // Footer first, parts second: the default focus chain is then Name, Type, Accept, Cancel, upper part (the measured Tab order); applyTabOrder() pins it.
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    d->band = new FooterBand(this, this);
    auto* bandLayout = new QVBoxLayout(d->band);
    bandLayout->setContentsMargins(0, 0, 0, 0);
    bandLayout->setSpacing(0);
    d->footer = new ExplorerFdFooter(d->band);
    bandLayout->addWidget(d->footer);
    d->band->setMinimumHeight(kBandMinHeight);   // measured: 82 px band including the 1 px bottom border
    d->parts = new ExplorerFdParts(this);
    layout->addWidget(d->parts, 1);
    layout->addWidget(d->band, 0);
    d->shield = new Shield(this);

    connect(d->parts, &ExplorerFdParts::navWidthDragged, this, [this](int) {
        d->followNav = false;   // the user chose the width: the window does not follow the rows any more
        d->updateMinimum();
        d->remember();
    });
    connect(d->parts, &ExplorerFdParts::navExtraWidthChanged, this, [this](int extra) {
        if(!d->placed) return;
        d->updateMinimum();
        if(!d->followNav || d->foldersHidden || isMaximized() || isFullScreen()) return;
        const int delta = extra - d->navExtraApplied;
        d->navExtraApplied = extra;
        if(delta != 0) resize(qMax(minimumWidth(), width() + delta), height());
    });
    connect(d->parts, &ExplorerFdParts::directoryChanged, this, [this](const QString& path) {
        const QString p = d->normalised(path);
        if(p.isEmpty() || p == d->directory) return;
        d->directory = p;
        d->footer->setDirectory(p);
        Q_EMIT directoryEntered(p);
    });
    connect(d->parts, &ExplorerFdParts::selectionChanged, this, [this] {
        const QStringList sel = d->parts->selectionInListOrder();
        if(!sel.isEmpty()) d->footer->setSelectionFromView(sel, int(sel.indexOf(d->parts->currentPath())));   // an emptied selection leaves what the user typed alone
        Q_EMIT currentChanged(sel.value(0));
    });
    connect(d->parts, &ExplorerFdParts::activated, this, [this](const QString& path, bool isDir) {
        if(path.isEmpty()) return;
        if(isDir) {   // entering a folder never accepts
            const QString p = d->normalised(path);
            if(p != d->directory) { d->directory = p; d->pushDirectory(); Q_EMIT directoryEntered(p); }
            return;
        }
        if(coreMode(d->fileMode) == ExplorerFd::FileMode::Directory) return;
        QStringList sel = d->parts->selectionInListOrder();
        if(!sel.contains(path)) sel = QStringList{path};
        d->footer->setSelectionFromView(sel, int(sel.indexOf(path)));
        d->footer->submit();   // the footer resolves, asks (overwrite / not found) and only then emits acceptRequested
    });
    connect(d->parts, &ExplorerFdParts::currentPathEdited, this, [this](const QString& text) {
        // the address bar was edited by hand: a folder that exists is entered; anything else is the parts' own business
        const ExplorerFd::Resolved r = ExplorerFd::resolveTyped(text, d->directory, ExplorerFd::FileMode::Directory, ExplorerFd::AcceptMode::AcceptOpen, d->fs ? *d->fs : ExplorerFd::Fs::real(), ExplorerFd::Policy());
        if(r.kind == ExplorerFd::Typed::ExistingFolder && !r.path.isEmpty() && r.path != d->directory) {
            d->directory = r.path;
            d->pushDirectory();
            Q_EMIT directoryEntered(r.path);
        }
    });
    connect(d->footer, &ExplorerFdFooter::acceptRequested, this, [this](const QStringList& paths) { d->finish(paths); });
    connect(d->footer, &ExplorerFdFooter::rejectRequested, this, [this] { reject(); });
    connect(d->footer, &ExplorerFdFooter::foldersToggled, this, [this](bool hidden) { d->setFoldersHidden(hidden); });
    connect(d->footer, &ExplorerFdFooter::directoryChanged, this, [this](const QString& path) {   // a typed folder was resolved: go there
        const QString p = d->normalised(path);
        if(p.isEmpty()) return;
        const bool changed = p != d->directory;
        d->directory = p;
        d->parts->setDirectory(p);
        if(changed) Q_EMIT directoryEntered(p);
    });
    connect(d->footer, &ExplorerFdFooter::wildcardApplied, this, [this](const QString& pattern) {
        // a typed `*.log` + Enter filters the list and the filter PERSISTS while the user navigates (measured); the Type combo replaces it
        const ExplorerFd::NameFilter f = ExplorerFd::filterFromWildcard(pattern);
        if(f.patterns.isEmpty()) return;
        d->typedFilterActive = true;
        d->parts->setNameFilter(f);
    });
    connect(d->footer, &ExplorerFdFooter::filterChanged, this, [this](int index) {
        if(index < 0 || index >= d->rawFilters.size()) return;
        if(index == d->filterIndex && !d->typedFilterActive) return;
        d->typedFilterActive = false;
        d->filterIndex = index;
        d->parts->setNameFilter(d->effectiveFilter());
        Q_EMIT filterSelected(d->rawFilters.at(index));
    });

    d->pushMode();
    if(!filter.isEmpty()) setNameFilter(filter);
    else { d->reparse(); d->pushFilters(); }
    d->setInitial(directory);
    d->pushDirectory();
    if(!caption.isEmpty()) setWindowTitle(caption);   // explicit: the event below marks it
    d->applyTitle();
}

ExplorerFileDialog::~ExplorerFileDialog() {
    if(qApp && d->shield) qApp->removeEventFilter(d->shield);
}

void ExplorerFileDialog::setFileMode(FileMode mode) { d->fileMode = mode; d->pushMode(); }
ExplorerFileDialog::FileMode ExplorerFileDialog::fileMode() const { return d->fileMode; }
void ExplorerFileDialog::setAcceptMode(AcceptMode mode) { d->acceptMode = mode; d->pushMode(); }
ExplorerFileDialog::AcceptMode ExplorerFileDialog::acceptMode() const { return d->acceptMode; }
void ExplorerFileDialog::setOption(Option option, bool on) { setOptions(on ? (d->options | option) : (d->options & ~Options(option))); }
void ExplorerFileDialog::setOptions(Options options) {
    const bool hideChanged = options.testFlag(QFileDialog::HideNameFilterDetails) != d->options.testFlag(QFileDialog::HideNameFilterDetails);
    d->options = options;
    if(hideChanged) { d->reparse(); d->pushFilters(); }
    d->pushMode();
}
ExplorerFileDialog::Options ExplorerFileDialog::options() const { return d->options; }
bool ExplorerFileDialog::testOption(Option option) const { return d->options.testFlag(option); }

void ExplorerFileDialog::setDirectory(const QString& directory) {
    const QString p = d->normalised(directory);
    if(p.isEmpty()) return;
    d->directory = p;
    d->pushDirectory();
}
void ExplorerFileDialog::setDirectory(const QUrl& directory) {
    const QString local = localFileOf(directory);   // phase 1: local folders only
    if(!local.isEmpty()) setDirectory(local);
}
QString ExplorerFileDialog::directoryPath() const { return d->directory; }
QUrl ExplorerFileDialog::directoryUrl() const { return QUrl::fromLocalFile(d->directory); }

void ExplorerFileDialog::selectFile(const QString& nameOrPath) {
    if(nameOrPath.isEmpty()) return;
    if(!nameOrPath.contains(QLatin1Char('/'))) { d->footer->setFileName(nameOrPath); return; }   // a bare name: in the folder being shown
    const QString abs = d->normalised(QDir::isAbsolutePath(nameOrPath) ? nameOrPath : d->directory + QLatin1Char('/') + nameOrPath);
    if(nameOrPath.endsWith(QLatin1Char('/'))) { setDirectory(abs); return; }
    setDirectory(QFileInfo(abs).path());
    d->footer->setFileName(QFileInfo(abs).fileName());
}
void ExplorerFileDialog::selectUrl(const QUrl& url) {
    const QString local = localFileOf(url);
    if(!local.isEmpty()) selectFile(local);
}

void ExplorerFileDialog::setNameFilters(const QStringList& filters) {
    d->rawFilters.clear();
    for(const QString& f : filters)
        for(const QString& one : f.split(QStringLiteral(";;"), Qt::SkipEmptyParts)) {
            const QString t = one.trimmed();
            if(!t.isEmpty()) d->rawFilters << t;
        }
    d->filterIndex = d->rawFilters.isEmpty() ? -1 : 0;
    d->reparse();
    d->pushFilters();
}
void ExplorerFileDialog::setNameFilter(const QString& filter) { setNameFilters(QStringList{filter}); }
QStringList ExplorerFileDialog::nameFilters() const { return d->rawFilters; }
void ExplorerFileDialog::selectNameFilter(const QString& filter) {
    const int i = d->rawFilters.indexOf(filter.trimmed());
    if(i < 0 || i == d->filterIndex) return;
    d->filterIndex = i;
    d->pushFilters();
    Q_EMIT filterSelected(d->rawFilters.at(i));
}
QString ExplorerFileDialog::selectedNameFilter() const { return d->rawFilters.value(d->filterIndex); }

void ExplorerFileDialog::setDefaultSuffix(const QString& suffix) {
    d->defaultSuffix = suffix.startsWith(QLatin1Char('.')) ? suffix.mid(1) : suffix;
    d->pushSuffix();
}
QString ExplorerFileDialog::defaultSuffix() const { return d->defaultSuffix; }
void ExplorerFileDialog::setLabelText(DialogLabel label, const QString& text) {
    d->labels.insert(int(label), text);
    d->footer->setLabelText(label, text);
}
QString ExplorerFileDialog::labelText(DialogLabel label) const { return d->labels.value(int(label)); }
void ExplorerFileDialog::setSupportedSchemes(const QStringList& schemes) { d->schemes = schemes; }   // stored: phase 1 only lists / returns local files
QStringList ExplorerFileDialog::supportedSchemes() const { return d->schemes; }
void ExplorerFileDialog::setConfirmOverwrite(bool on) { setOption(QFileDialog::DontConfirmOverwrite, !on); }
bool ExplorerFileDialog::confirmOverwrite() const { return !d->options.testFlag(QFileDialog::DontConfirmOverwrite); }

QStringList ExplorerFileDialog::selectedFiles() const { return d->selectedFiles; }
QList<QUrl> ExplorerFileDialog::selectedUrls() const { return d->selectedUrls; }

void ExplorerFileDialog::setRememberKey(const QString& key) { d->rememberKey = validKey(key) ? key : QString(); }
QString ExplorerFileDialog::rememberKey() const { return d->rememberKey; }
QSize ExplorerFileDialog::visibleSize() const { return d->visibleNow(); }
QRect ExplorerFileDialog::visibleFrameGlobal() const {
    if(const auto* c = d->chrome()) return QRect(geometry().topLeft() + c->frameRect().topLeft(), c->visibleSize());
    return QRect(geometry().topLeft(), d->visibleNow());
}
ExplorerFdParts* ExplorerFileDialog::parts() const { return d->parts; }
ExplorerFdFooter* ExplorerFileDialog::footer() const { return d->footer; }
void ExplorerFileDialog::setFsForTesting(const ExplorerFd::Fs* fs) { d->fs = fs; d->footer->setFs(fs); }
void ExplorerFileDialog::setInputShieldMsForTesting(int ms) { g_shieldMs = ms; }
int ExplorerFileDialog::inputShieldMs() { return g_shieldMs; }
bool ExplorerFileDialog::inputShielded() const { return d->shield->active(); }

void ExplorerFileDialog::accept() {
    if(coreMode(d->fileMode) == ExplorerFd::FileMode::Directory && d->footer->fileName().trimmed().isEmpty()) {
        d->finish(QStringList{d->directory});   // "Selecionar pasta" with an empty field picks the folder being shown (measured)
        return;
    }
    d->footer->submit();   // resolves what was typed, asks when needed, then acceptRequested -> finish()
}

void ExplorerFileDialog::done(int result) {
    if(result != QDialog::Accepted) {
        d->selectedFiles.clear();
        d->selectedUrls.clear();
    }
    d->remember();   // Windows keeps the layout of a SetClientGuid dialog even when it is cancelled
    QDialog::done(result);
}

int ExplorerFileDialog::exec() {
    d->selectedFiles.clear();
    d->selectedUrls.clear();
    if(scriptHook()) {   // tests and the CLI: the script drives the dialog INSTEAD of an event loop (same hook as the statics; instances built by hand use exec())
        setResult(QDialog::Rejected);
        scriptHook()(*this);
        return result();
    }
    return QDialog::exec();
}

void ExplorerFileDialog::setVisible(bool visible) {
    if(visible && !d->placed) {
        d->placed = true;
        d->firstShow();
    }
    QDialog::setVisible(visible);
}

bool ExplorerFileDialog::event(QEvent* e) {
    if(e->type() == QEvent::WindowIconChange && d) d->applyTitleIcon();
    if(e->type() == QEvent::WindowTitleChange && !d->settingTitle) {
        d->explicitTitle = !windowTitle().isEmpty();   // a title the caller set stays; clearing it goes back to the mode's own
        if(!d->explicitTitle) d->applyTitle();
    }
    return QDialog::event(e);
}

void ExplorerFileDialog::showEvent(QShowEvent* e) {
    QDialog::showEvent(e);
    d->shield->restart();
    qApp->removeEventFilter(d->shield);
    qApp->installEventFilter(d->shield);
    d->applyTabOrder();
    if(QComboBox* name = d->footer->nameCombo()) {   // measured: the first focus is the "Name" field (the "Folder" field in the picker)
        name->setFocus(Qt::OtherFocusReason);
        if(QLineEdit* edit = name->lineEdit())
            if(!edit->text().isEmpty()) edit->selectAll();   // a suggested name is selected WHOLE, extension included
    }
}

bool ExplorerFileDialog::focusNextPrevChild(bool next) {
    if(d->walk(next)) return true;
    return QDialog::focusNextPrevChild(next);
}

void ExplorerFileDialog::hideEvent(QHideEvent* e) {
    qApp->removeEventFilter(d->shield);
    QDialog::hideEvent(e);
}

namespace {
// Common tail of every static: run the script (tests / CLI) or exec(), report whether something was accepted.
// EXPLORER_FILE_DIALOG=qt: the statics hand the call to the toolkit's QFileDialog (the way the app asked for the common dialog before this one
// existed; kept for one version). Read at every call: nothing is cached, nothing is stored.
bool useQtDialog() { return qgetenv("EXPLORER_FILE_DIALOG").trimmed().toLower() == "qt"; }

bool runStatic(ExplorerFileDialog& dlg, QString* selectedFilter) {
    const int result = dlg.exec();   // exec() runs the test script when one is set
    if(result != QDialog::Accepted || dlg.selectedFiles().isEmpty()) {
        return false;
    }
    if(selectedFilter) {
        *selectedFilter = dlg.selectedNameFilter();
    }
    return true;
}
void preselect(ExplorerFileDialog& dlg, const QString* selectedFilter) {
    if(selectedFilter && !selectedFilter->isEmpty()) dlg.selectNameFilter(*selectedFilter);
}
}  // namespace

void ExplorerFileDialog::setScriptForTesting(std::function<void(ExplorerFileDialog&)> script) { scriptHook() = std::move(script); }

QString ExplorerFileDialog::getOpenFileName(QWidget* parent, const QString& caption, const QString& dir, const QString& filter, QString* selectedFilter, Options options) {
    if(useQtDialog()) return QFileDialog::getOpenFileName(parent, caption, dir, filter, selectedFilter, options);
    ExplorerFileDialog dlg(parent, caption, dir, filter);
    dlg.setFileMode(QFileDialog::ExistingFile);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    preselect(dlg, selectedFilter);
    return runStatic(dlg, selectedFilter) ? dlg.selectedFiles().constFirst() : QString();
}

QStringList ExplorerFileDialog::getOpenFileNames(QWidget* parent, const QString& caption, const QString& dir, const QString& filter, QString* selectedFilter, Options options) {
    if(useQtDialog()) return QFileDialog::getOpenFileNames(parent, caption, dir, filter, selectedFilter, options);
    ExplorerFileDialog dlg(parent, caption, dir, filter);
    dlg.setFileMode(QFileDialog::ExistingFiles);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    preselect(dlg, selectedFilter);
    return runStatic(dlg, selectedFilter) ? dlg.selectedFiles() : QStringList();
}

QString ExplorerFileDialog::getSaveFileName(QWidget* parent, const QString& caption, const QString& dir, const QString& filter, QString* selectedFilter, Options options) {
    if(useQtDialog()) return QFileDialog::getSaveFileName(parent, caption, dir, filter, selectedFilter, options);
    ExplorerFileDialog dlg(parent, caption, dir, filter);
    dlg.setFileMode(QFileDialog::AnyFile);
    dlg.setAcceptMode(QFileDialog::AcceptSave);
    dlg.setOptions(options);
    preselect(dlg, selectedFilter);
    return runStatic(dlg, selectedFilter) ? dlg.selectedFiles().constFirst() : QString();
}

QString ExplorerFileDialog::getExistingDirectory(QWidget* parent, const QString& caption, const QString& dir, Options options) {
    if(useQtDialog()) return QFileDialog::getExistingDirectory(parent, caption, dir, options);
    ExplorerFileDialog dlg(parent, caption, dir);
    dlg.setFileMode(QFileDialog::Directory);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    return runStatic(dlg, nullptr) ? dlg.selectedFiles().constFirst() : QString();
}

QUrl ExplorerFileDialog::getOpenFileUrl(QWidget* parent, const QString& caption, const QUrl& dir, const QString& filter, QString* selectedFilter, Options options, const QStringList& supportedSchemes) {
    if(useQtDialog()) return QFileDialog::getOpenFileUrl(parent, caption, dir, filter, selectedFilter, options, supportedSchemes);
    ExplorerFileDialog dlg(parent, caption, localFileOf(dir), filter);
    dlg.setFileMode(QFileDialog::ExistingFile);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    if(!supportedSchemes.isEmpty()) dlg.setSupportedSchemes(supportedSchemes);
    preselect(dlg, selectedFilter);
    return runStatic(dlg, selectedFilter) ? dlg.selectedUrls().constFirst() : QUrl();
}

QList<QUrl> ExplorerFileDialog::getOpenFileUrls(QWidget* parent, const QString& caption, const QUrl& dir, const QString& filter, QString* selectedFilter, Options options, const QStringList& supportedSchemes) {
    if(useQtDialog()) return QFileDialog::getOpenFileUrls(parent, caption, dir, filter, selectedFilter, options, supportedSchemes);
    ExplorerFileDialog dlg(parent, caption, localFileOf(dir), filter);
    dlg.setFileMode(QFileDialog::ExistingFiles);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    if(!supportedSchemes.isEmpty()) dlg.setSupportedSchemes(supportedSchemes);
    preselect(dlg, selectedFilter);
    return runStatic(dlg, selectedFilter) ? dlg.selectedUrls() : QList<QUrl>();
}

QUrl ExplorerFileDialog::getSaveFileUrl(QWidget* parent, const QString& caption, const QUrl& dir, const QString& filter, QString* selectedFilter, Options options, const QStringList& supportedSchemes) {
    if(useQtDialog()) return QFileDialog::getSaveFileUrl(parent, caption, dir, filter, selectedFilter, options, supportedSchemes);
    ExplorerFileDialog dlg(parent, caption, localFileOf(dir), filter);
    dlg.setFileMode(QFileDialog::AnyFile);
    dlg.setAcceptMode(QFileDialog::AcceptSave);
    dlg.setOptions(options);
    if(!supportedSchemes.isEmpty()) dlg.setSupportedSchemes(supportedSchemes);
    preselect(dlg, selectedFilter);
    return runStatic(dlg, selectedFilter) ? dlg.selectedUrls().constFirst() : QUrl();
}

QUrl ExplorerFileDialog::getExistingDirectoryUrl(QWidget* parent, const QString& caption, const QUrl& dir, Options options, const QStringList& supportedSchemes) {
    if(useQtDialog()) return QFileDialog::getExistingDirectoryUrl(parent, caption, dir, options, supportedSchemes);
    ExplorerFileDialog dlg(parent, caption, localFileOf(dir));
    dlg.setFileMode(QFileDialog::Directory);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setOptions(options);
    if(!supportedSchemes.isEmpty()) dlg.setSupportedSchemes(supportedSchemes);
    return runStatic(dlg, nullptr) ? dlg.selectedUrls().constFirst() : QUrl();
}
