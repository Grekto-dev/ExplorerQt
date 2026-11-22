// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerproperties.h"
#include "explorericons.h"

#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QEvent>
#include <QFontMetrics>
#include <QHeaderView>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QWindow>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QDir>

#include <gio/gio.h>
#include <dirent.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace PCManFM {
namespace ExplorerProps {

// =================================================================== pure helpers ===================================
QLocale defaultLocale() {
    const QLocale sys = QLocale::system();
    if(sys.language() == QLocale::C || sys.language() == QLocale::English) {
        return QLocale(QLocale::Portuguese, QLocale::Brazil);
    }
    return sys;
}

QString formatSize(qulonglong bytes, const QLocale& locale) {
    const QString exact = locale.toString(bytes);
    if(bytes < 1024) {
        return bytes == 1 ? QStringLiteral("1 byte") : QStringLiteral("%1 bytes").arg(exact);
    }
    static const char* units[] = {"KB", "MB", "GB", "TB", "PB"};
    double value = double(bytes);
    int unit = -1;
    while(value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    // 3 significant digits, truncated like Explorer (1,999 KB -> 1,99 KB).
    const int decimals = value < 10 ? 2 : (value < 100 ? 1 : 0);
    double scale = 1;
    for(int i = 0; i < decimals; ++i) scale *= 10;
    const double truncated = std::floor(value * scale + 1e-9) / scale;
    return QStringLiteral("%1 %2 (%3 bytes)").arg(locale.toString(truncated, 'f', decimals), QLatin1String(units[unit]), exact);
}

QString formatDate(const QDateTime& when, const QLocale& locale) {
    // "dddd, d 'de' MMMM 'de' yyyy, HH:mm:ss" is the pt-BR long date; other locales use their own long format.
    if(locale.language() == QLocale::Portuguese) {
        return locale.toString(when, QStringLiteral("dddd, d 'de' MMMM 'de' yyyy, HH:mm:ss"));
    }
    return locale.toString(when, QLocale::LongFormat);
}

QList<QList<int>> layoutTabRows(const QList<int>& widths, int available, int current) {
    QList<QList<int>> rows;
    int used = 0;
    for(int i = 0; i < widths.size(); ++i) {
        if(rows.isEmpty() || (used + widths[i] > available && !rows.last().isEmpty())) {
            rows.append(QList<int>());
            used = 0;
        }
        rows.last().append(i);
        used += widths[i];
    }
    for(int r = 0; r < rows.size(); ++r) {
        if(rows[r].contains(current)) {
            rows.move(r, rows.size() - 1);
            break;
        }
    }
    return rows;
}

StatInfo statPath(const QString& path) {
    StatInfo info;
    const QByteArray raw = QFile::encodeName(path);
    struct statx sx;
    if(statx(AT_FDCWD, raw.constData(), AT_SYMLINK_NOFOLLOW, STATX_BASIC_STATS | STATX_BTIME, &sx) != 0) {
        return info;
    }
    info.valid = true;
    info.mode = sx.stx_mode;
    info.uid = sx.stx_uid;
    info.gid = sx.stx_gid;
    info.size = sx.stx_size;
    info.disk = qulonglong(sx.stx_blocks) * 512;
    info.mtime = sx.stx_mtime.tv_sec;
    info.atime = sx.stx_atime.tv_sec;
    info.btime = (sx.stx_mask & STATX_BTIME) ? qint64(sx.stx_btime.tv_sec) : -1;
    info.isDir = S_ISDIR(sx.stx_mode);
    info.isLink = S_ISLNK(sx.stx_mode);
    return info;
}

bool isReadOnlyMode(mode_t mode) { return (mode & 0222) == 0; }

bool changeMode(const QString& path, mode_t newMode, QString* error) {
    const QByteArray raw = QFile::encodeName(path);
    struct stat st;
    if(lstat(raw.constData(), &st) != 0 || S_ISLNK(st.st_mode)) {   // never chmod through a symlink
        if(error) *error = QStringLiteral("%1: não é possível alterar permissões (link simbólico ou inexistente)").arg(path);
        return false;
    }
    if(chmod(raw.constData(), newMode & 07777) != 0) {
        if(error) *error = QStringLiteral("%1: %2").arg(path, QString::fromLocal8Bit(strerror(errno)));
        return false;
    }
    return true;
}

static bool setReadOnlyOne(const QString& path, bool readOnly, QString* error) {
    const StatInfo st = statPath(path);
    if(!st.valid || st.isLink) return true;   // links carry no permissions of their own
    const mode_t mode = readOnly ? (st.mode & ~mode_t(0222)) : (st.mode | S_IWUSR);
    return mode == st.mode || changeMode(path, mode, error);
}

bool setReadOnly(const QString& path, bool readOnly, bool recursive, QString* error) {
    if(!setReadOnlyOne(path, readOnly, error)) return false;
    const StatInfo st = statPath(path);
    if(!recursive || !st.isDir) return true;
    // Contents first when making things writable is not needed here: the folder itself was handled above, and we only
    // descend while the folder is readable+searchable.
    const QByteArray raw = QFile::encodeName(path);
    if(!readOnly && !(access(raw.constData(), X_OK) == 0)) return true;
    QDir dir(path);
    const auto entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    bool ok = true;
    for(const auto& entry : entries) {
        if(entry.isSymLink()) continue;
        ok = setReadOnly(entry.absoluteFilePath(), readOnly, true, error) && ok;
    }
    return ok;
}

bool renameEntry(const QString& path, const QString& newName, QString* newPath, QString* error) {
    if(newName.isEmpty() || newName == QLatin1String(".") || newName == QLatin1String("..") || newName.contains(QLatin1Char('/'))
       || newName.contains(QChar(0))) {
        if(error) *error = QStringLiteral("O nome do arquivo não pode ser vazio nem conter “/”.");
        return false;
    }
    const QFileInfo fi(path);
    const QString target = fi.absoluteDir().filePath(newName);
    if(renameat2(AT_FDCWD, QFile::encodeName(path).constData(), AT_FDCWD, QFile::encodeName(target).constData(), RENAME_NOREPLACE) != 0) {
        if(error) {
            *error = errno == EEXIST ? QStringLiteral("Já existe um item chamado “%1” nesta pasta.").arg(newName)
                                     : QStringLiteral("Não foi possível renomear: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        }
        return false;
    }
    if(newPath) *newPath = target;
    return true;
}

Prompts& prompts() {
    static Prompts p = [] {
        Prompts d;
        d.confirm = [](QWidget* parent, const QString& title, const QString& text) {
            QMessageBox box(QMessageBox::Question, title, text, QMessageBox::NoButton, parent);
            auto* yes = box.addButton(QStringLiteral("Sim"), QMessageBox::YesRole);
            box.addButton(QStringLiteral("Não"), QMessageBox::NoRole);
            box.exec();
            return box.clickedButton() == yes;
        };
        d.recursiveChoice = [](QWidget* parent) {
            QMessageBox box(QMessageBox::Question, QStringLiteral("Confirmar Alterações de Atributos"),
                            QStringLiteral("Você escolheu alterar os atributos desta pasta.\nDeseja aplicar a alteração somente a esta pasta "
                                           "ou também a todas as subpastas e arquivos?"), QMessageBox::NoButton, parent);
            auto* only = box.addButton(QStringLiteral("Aplicar alterações somente a esta pasta"), QMessageBox::AcceptRole);
            auto* all = box.addButton(QStringLiteral("Aplicar alterações a esta pasta, subpastas e arquivos"), QMessageBox::AcceptRole);
            box.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
            box.exec();
            return box.clickedButton() == only ? 1 : (box.clickedButton() == all ? 2 : 0);
        };
        d.error = [](QWidget* parent, const QString& text) {
            QMessageBox box(QMessageBox::Warning, QStringLiteral("Propriedades"), text, QMessageBox::Ok, parent);
            // D6 `dialog-warning`: Clean art only while that set is active and has it; otherwise the style's Warning icon stays.
            // Question/Critical have no captured art. The pixmap takes the box's own device pixel ratio (physical 32 x DPR).
            if(ExplorerIcons::cleanSetActive() && ExplorerIcons::resourcePath(QStringLiteral("dialog-warning"), false).contains(QStringLiteral("win11-clean"))) {
                const QPixmap art = ExplorerIcons::icon(QStringLiteral("dialog-warning")).pixmap(QSize(32, 32), box.devicePixelRatioF());
                if(!art.isNull()) box.setIconPixmap(art);
            }
            box.exec();
        };
        return d;
    }();
    return p;
}

// =================================================================== recursive counter ==============================
TreeCounter::TreeCounter(QStringList roots, bool includeRoots, QObject* parent) :
    QThread(parent), roots_(std::move(roots)), includeRoots_(includeRoots) {
    qRegisterMetaType<PCManFM::ExplorerProps::Totals>();
}

TreeCounter::~TreeCounter() {
    cancel();
    wait();
}

namespace {
struct Walker {
    Totals totals;
    const std::atomic<bool>* cancel;
    std::function<void()> tick;
    std::set<std::pair<dev_t, ino_t>> seenLinks;
    bool canceled = false;

    void account(const struct stat& st, bool isRoot, bool includeRoot) {
        if(S_ISDIR(st.st_mode)) {
            if(!isRoot || includeRoot) ++totals.dirs;
            return;
        }
        if(st.st_nlink > 1 && !seenLinks.insert({st.st_dev, st.st_ino}).second) {
            ++totals.files;   // listed, but its data is counted once
            return;
        }
        ++totals.files;
        if(S_ISREG(st.st_mode)) totals.bytes += qulonglong(st.st_size);
        totals.disk += qulonglong(st.st_blocks) * 512;
    }

    void walk(const std::string& path, bool isRoot, bool includeRoot) {
        if(cancel && cancel->load()) { canceled = true; return; }
        struct stat st;
        if(lstat(path.c_str(), &st) != 0) return;
        account(st, isRoot, includeRoot);
        if(tick) tick();
        if(!S_ISDIR(st.st_mode)) return;   // symlinks (even to folders) are never followed
        DIR* d = opendir(path.c_str());
        if(!d) return;
        while(auto* e = readdir(d)) {
            if(e->d_name[0] == '.' && (e->d_name[1] == 0 || (e->d_name[1] == '.' && e->d_name[2] == 0))) continue;
            walk(path + "/" + e->d_name, false, includeRoot);
            if(canceled) break;
        }
        closedir(d);
    }
};
}   // namespace

bool TreeCounter::count(const QStringList& roots, bool includeRoots, Totals* out, const std::atomic<bool>* cancel) {
    Walker w;
    w.cancel = cancel;
    for(const auto& root : roots) {
        w.walk(QFile::encodeName(root).toStdString(), true, includeRoots);
        if(w.canceled) break;
    }
    if(out) *out = w.totals;
    return !w.canceled;
}

void TreeCounter::run() {
    Walker w;
    w.cancel = &cancel_;
    QElapsedTimer clock;
    clock.start();
    qint64 last = 0;
    w.tick = [&] {
        if(clock.elapsed() - last >= 100) {
            last = clock.elapsed();
            Q_EMIT progress(w.totals);
        }
    };
    for(const auto& root : roots_) {
        w.walk(QFile::encodeName(root).toStdString(), true, includeRoots_);
        if(w.canceled) break;
    }
    totals_ = w.totals;
    canceled_ = w.canceled;
    Q_EMIT done(w.totals, w.canceled);
}

}   // namespace ExplorerProps

// =================================================================== dialog =========================================
namespace {
using namespace ExplorerProps;

constexpr int kWidth = 363, kHeight = 498, kTitleH = 31;

QString ownerName(uid_t uid) {
    if(const passwd* pw = getpwuid(uid)) return QString::fromLocal8Bit(pw->pw_name);
    return QString::number(uid);
}
QString groupName(gid_t gid) {
    if(const group* gr = getgrgid(gid)) return QString::fromLocal8Bit(gr->gr_name);
    return QString::number(gid);
}

// Win32-style check box: 13x13 box, tri-state square, text at x=19. Painted by hand so no platform style (dark) leaks in.
class ClassicCheck final : public QCheckBox {
public:
    using QCheckBox::QCheckBox;
    QSize sizeHint() const override { return {19 + fontMetrics().horizontalAdvance(text()) + 2, 16}; }
protected:
    QString cleanCheckboxArt() const {
        if(!isEnabled() || checkState() == Qt::PartiallyChecked || !ExplorerIcons::cleanSetActive()) return {};
        const QString name = isChecked() ? QStringLiteral("checkbox-checked") : QStringLiteral("checkbox-unchecked");
        return ExplorerIcons::resourcePath(name, false).contains(QStringLiteral("win11-clean")) ? name : QString();
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF box(0.5, (height() - 13) / 2 + 0.5, 12, 12);
        // D5 `checkbox-unchecked` / `checkbox-checked` (13x13, same art in both schemes) while the clean set is active and has them.
        // PartiallyChecked and disabled boxes have no captured art: they keep the painter.
        const QString art = cleanCheckboxArt();
        if(!art.isEmpty()) {
            ExplorerIcons::icon(art).paint(&p, QRect(0, (height() - 13) / 2, 13, 13));
        } else {
            const bool on = checkState() != Qt::Unchecked;
            const QColor accent(0x00, 0x67, 0xc0);
            p.setPen(QPen(on ? accent : QColor(isEnabled() ? 0x333333 : 0xbbbbbb), 1));
            p.setBrush(on ? accent : (isEnabled() ? QColor(0xfdfdfd) : QColor(0xf0f0f0)));
            p.drawRoundedRect(box, 2.5, 2.5);
            p.setPen(QPen(Qt::white, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            if(checkState() == Qt::Checked) {
                p.drawPolyline(QPolygonF({box.center() + QPointF(-3.2, 0.2), box.center() + QPointF(-1, 2.6), box.center() + QPointF(3.4, -2.6)}));
            } else if(checkState() == Qt::PartiallyChecked) {
                p.drawLine(box.center() + QPointF(-3, 0), box.center() + QPointF(3, 0));
            }
        }
        p.setPen(isEnabled() ? QColor(0x1b1b1b) : QColor(0x8a8a8a));
        p.drawText(QRect(19, 0, width() - 19, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
        if(hasFocus()) {
            p.setPen(QPen(QColor(0x5e6570), 1, Qt::DotLine));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(17.5, 0.5, width() - 19, height() - 1));
        }
    }
};

class CloseButton final : public QAbstractButton {
public:
    explicit CloseButton(QWidget* parent) : QAbstractButton(parent) { setFixedSize(46, 30); setFocusPolicy(Qt::NoFocus); setMouseTracking(true); }
protected:
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const bool hot = underMouse();
        if(hot) p.fillRect(rect(), QColor(0xc4, 0x2b, 0x1c));
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(hot ? Qt::white : QColor(0x1b1b1b), 1));
        const QPointF c(width() / 2.0, height() / 2.0);
        p.drawLine(c + QPointF(-5, -5), c + QPointF(5, 5));
        p.drawLine(c + QPointF(-5, 5), c + QPointF(5, -5));
    }
};

// The tab strip. Reproduces TCS_MULTILINE: rows of tabs, the row that owns the active tab sits right above the page.
class TabStrip final : public QWidget {
public:
    explicit TabStrip(QWidget* parent) : QWidget(parent) { setObjectName(QStringLiteral("propsTabs")); setMouseTracking(true); }
    static constexpr int kRowH = 18;
    int addTab(const QString& label) { labels_ << label; relayout(); return labels_.size() - 1; }
    int current() const { return current_; }
    void setCurrent(int index) { if(index != current_ && index >= 0 && index < labels_.size()) { current_ = index; relayout(); changed(index); } }
    int rowCount() const { return rows_.size(); }
    QList<QList<int>> rows() const { return rows_; }
    QRect tabRect(int index) const { return rects_.value(index); }
    QList<int> tabWidths() const { QList<int> w; for(const auto& l : labels_) w << fontMetrics().horizontalAdvance(l) + 18; return w; }
    std::function<void(int)> changed = [](int) {};
    void relayout() {
        rows_ = layoutTabRows(tabWidths(), width(), current_);
        rects_.assign(labels_.size(), QRect());
        const auto widths = tabWidths();
        for(int r = 0; r < rows_.size(); ++r) {
            int sum = 0;
            for(int i : rows_[r]) sum += widths[i];
            const int extra = rows_.size() > 1 ? width() - sum : 0;   // justified only in multi-row mode
            int x = 0, left = extra;
            for(int n = 0; n < rows_[r].size(); ++n) {
                const int i = rows_[r][n];
                int w = widths[i];
                if(extra > 0) { const int add = n == rows_[r].size() - 1 ? left : extra / rows_[r].size(); w += add; left -= add; }
                rects_[i] = QRect(x, r * kRowH, w, kRowH + 1);
                x += w;
            }
        }
        setFixedHeight(rows_.size() * kRowH + 1);
        update();
    }
protected:
    void resizeEvent(QResizeEvent*) override { relayout(); }
    void mousePressEvent(QMouseEvent* e) override {
        for(int i = 0; i < rects_.size(); ++i) if(rects_[i].contains(e->pos())) { setCurrent(i); setFocus(); return; }
    }
    void keyPressEvent(QKeyEvent* e) override {
        if(e->key() == Qt::Key_Right || e->key() == Qt::Key_Left) setCurrent((current_ + (e->key() == Qt::Key_Right ? 1 : labels_.size() - 1)) % labels_.size());
        else QWidget::keyPressEvent(e);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QColor border(0xe5, 0xe5, 0xe5);
        for(int i = 0; i < labels_.size(); ++i) {
            if(i == current_) continue;
            const QRect r = rects_[i];
            p.setPen(border);
            p.setBrush(QColor(0xf3, 0xf3, 0xf3));
            p.drawRect(r.adjusted(0, 0, -1, -1));
            p.setPen(QColor(0x1b, 0x1b, 0x1b));
            p.drawText(r.adjusted(0, 0, 0, -1), Qt::AlignCenter, labels_[i]);
        }
        if(current_ >= 0) {   // active tab: page colour, no bottom edge, 1px wider on each side like Win32
            QRect r = rects_[current_].adjusted(-1, -1, 1, 0);
            r.setTop(std::max(0, r.top()));
            p.setPen(border);
            p.setBrush(QColor(0xf9, 0xf9, 0xf9));
            p.drawRect(r.adjusted(0, 0, -1, -1));
            p.setPen(QColor(0xf9, 0xf9, 0xf9));
            p.drawLine(r.left() + 1, r.bottom(), r.right() - 1, r.bottom());
            p.setPen(QColor(0x1b, 0x1b, 0x1b));
            p.drawText(r.adjusted(0, 0, 0, -1), Qt::AlignCenter, labels_[current_]);
            if(hasFocus()) {
                p.setPen(QPen(QColor(0x5e6570), 1, Qt::DotLine));
                p.setBrush(Qt::NoBrush);
                p.drawRect(r.adjusted(4, 3, -5, -4));
            }
        }
    }
private:
    QStringList labels_;
    QList<QRect> rects_;
    QList<QList<int>> rows_;
    int current_ = 0;
};

// Draws Permitir/Negar marks for the Security page.
class PermissionView final : public QWidget {
public:
    explicit PermissionView(QWidget* parent) : QWidget(parent) { setObjectName(QStringLiteral("propsPermissions")); }
    struct Row { QString label; bool allowed; };
    void setRows(QList<Row> rows) { rows_ = std::move(rows); update(); }
    const QList<Row>& rows() const { return rows_; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), Qt::white);
        p.setPen(QColor(0x83, 0x83, 0x83));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.setRenderHint(QPainter::Antialiasing);
        for(int i = 0; i < rows_.size(); ++i) {
            const int y = 3 + i * 18;
            p.setPen(QColor(0x1b, 0x1b, 0x1b));
            p.drawText(QRect(10, y, 180, 18), Qt::AlignVCenter, rows_[i].label);
            const int markX = rows_[i].allowed ? 211 : 274;
            p.setPen(QPen(QColor(0x8a, 0x8a, 0x8a), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({QPointF(markX - 5, y + 9), QPointF(markX - 2, y + 12), QPointF(markX + 4, y + 5)}));
        }
    }
private:
    QList<Row> rows_;
};

// Win32 buttons are 75x23 boxes drawn as a 73x21 rounded rectangle: the 1px margin is part of the widget (reference).
const char* kStyleSheet = R"(
QDialog#explorerProperties { background:#f0f0f0; }
QDialog#explorerProperties QLabel { color:#1b1b1b; background:transparent; }
QDialog#explorerProperties QLabel:disabled { color:#8a8a8a; }
QWidget#propsTitle { background:#f0f4f9; }
QFrame#propsPage { background:#f9f9f9; border:1px solid #e5e5e5; }
QFrame#propsPage QWidget#propsPageBody { background:#f9f9f9; }
QDialog#explorerProperties QPushButton { background:#fdfdfd; color:#1b1b1b; border:1px solid #d0d0d0; border-radius:3px; margin:1px; padding:0; }
QDialog#explorerProperties QPushButton:default { border-color:#0078d4; }
QDialog#explorerProperties QPushButton:hover { background:#e5f1fb; border-color:#0078d4; }
QDialog#explorerProperties QPushButton:pressed { background:#cce4f7; border-color:#005499; }
QDialog#explorerProperties QPushButton:disabled { background:#f9f9f9; color:#a0a0a0; border-color:#e9e9e9; }
QDialog#explorerProperties QLineEdit { background:#fff; color:#1b1b1b; border:1px solid #ececec; border-bottom:1px solid #838383; border-radius:3px; padding:0 3px; selection-background-color:#0078d4; selection-color:#fff; }
QDialog#explorerProperties QLineEdit:read-only { background:#f9f9f9; }
QDialog#explorerProperties QListWidget, QDialog#explorerProperties QTreeWidget { background:#fff; color:#1b1b1b; border:1px solid #838383; outline:0; }
QDialog#explorerProperties QListWidget::item:selected { background:#0078d4; color:#fff; }
QDialog#explorerProperties QTreeWidget::item:selected { background:#cce8ff; color:#1b1b1b; }
QDialog#explorerProperties QHeaderView::section { background:#fff; color:#1b1b1b; border:0; border-right:1px solid #e5e5e5; padding:0 4px; height:23px; }
QDialog#explorerProperties QScrollBar:vertical { background:#f0f0f0; width:10px; margin:0; }
QDialog#explorerProperties QScrollBar::handle:vertical { background:#cdcdcd; min-height:20px; border-radius:2px; }
QDialog#explorerProperties QScrollBar::add-line, QDialog#explorerProperties QScrollBar::sub-line { height:0; }
QToolTip { background:#f9f9f9; color:#1b1b1b; border:1px solid #e9e9e9; }
)";

QFont propsFont() {
    QFont f = QApplication::font();
    f.setPixelSize(12);
    return f;
}

QString kindText(const Fm::FileInfo& fi) {
    if(fi.isDir()) return QStringLiteral("Pasta de arquivos");
    QString desc = QString::fromUtf8(fi.mimeType() ? fi.mimeType()->desc() : "");
    if(desc.isEmpty()) desc = QStringLiteral("Arquivo");
    const QString suffix = QFileInfo(fi.displayName()).suffix();
    return suffix.isEmpty() ? desc : QStringLiteral("%1 (.%2)").arg(desc, suffix.toLower());
}

class PropertiesDialog final : public QDialog {
public:
    PropertiesDialog(const Fm::FileInfoList& files, QWidget* parent) :
        QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint), files_(files), locale_(defaultLocale()) {
        setObjectName(QStringLiteral("explorerProperties"));
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_AlwaysShowToolTips);
        setFixedSize(kWidth, kHeight);
        setFont(propsFont());
        // Reference dialog is Win32 light even when Explorer is dark: pin a light palette on this widget tree only.
        QPalette light;
        light.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0));
        light.setColor(QPalette::Base, Qt::white);
        light.setColor(QPalette::Button, QColor(0xfd, 0xfd, 0xfd));
        for(auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) light.setColor(role, QColor(0x1b, 0x1b, 0x1b));
        light.setColor(QPalette::Highlight, QColor(0x00, 0x78, 0xd4));
        light.setColor(QPalette::HighlightedText, Qt::white);
        light.setColor(QPalette::ToolTipBase, QColor(0xf9, 0xf9, 0xf9));
        light.setColor(QPalette::ToolTipText, QColor(0x1b, 0x1b, 0x1b));
        setPalette(light);
        setStyleSheet(QString::fromLatin1(kStyleSheet));

        for(const auto& f : files_) {
            paths_ << (f->isNative() ? QString::fromUtf8(f->path().localPath().get()) : QString());
        }
        single_ = files_.size() == 1;
        local_ = !paths_.contains(QString());
        buildTitle();
        buildTabs();
        buildFooter();
        loadGeneral();
        refreshFileIcons();
        if(!files_.empty()) move(QCursor::pos() - QPoint(width() / 2, 40));
    }
    ~PropertiesDialog() override { stopCounter(); }

protected:
    bool event(QEvent* event) override {
        if(event->type() == QEvent::ThemeChange) refreshFileIcons();
        return QDialog::event(event);
    }
    void paintEvent(QPaintEvent* e) override {
        QDialog::paintEvent(e);
        QPainter p(this);
        p.setPen(QColor(0x4a, 0x4a, 0x4a));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == title_ && event->type() == QEvent::MouseButtonPress && windowHandle() &&
           static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton && windowHandle()->startSystemMove()) {
            return true;
        }
        return QDialog::eventFilter(watched, event);
    }
    void accept() override {
        if(!dirty() || applyChanges()) {
            QDialog::accept();
        }
    }
    void done(int r) override {
        stopCounter();
        QDialog::done(r);
    }

private:
    // ------------------------------------------------------------------ frame
    void buildTitle() {
        title_ = new QWidget(this);
        title_->setObjectName(QStringLiteral("propsTitle"));
        title_->setGeometry(1, 1, kWidth - 2, kTitleH - 1);
        title_->installEventFilter(this);
        icon_ = new QLabel(title_);
        icon_->setGeometry(9, 7, 16, 16);
        titleText_ = new QLabel(title_);
        titleText_->setObjectName(QStringLiteral("propsTitleText"));
        titleText_->setGeometry(29, 0, 280, 30);
        titleText_->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto* close = new CloseButton(title_);
        close->move(title_->width() - 46, 0);
        close->setObjectName(QStringLiteral("propsClose"));
        close->setToolTip(QStringLiteral("Fechar"));
        connect(close, &QAbstractButton::clicked, this, &QDialog::reject);
    }

    void refreshFileIcons() {
        if(!icon_ || !iconLabel_ || files_.empty()) return;
        const auto& info = files_.front()->icon();
        const QIcon icon = info ? info->qicon() : QIcon();
        icon_->setPixmap(icon.pixmap(16, 16));
        iconLabel_->setPixmap(icon.pixmap(32, 32));
    }

    void updateTitle() {
        QString name;
        if(single_) name = files_.front()->displayName();
        else name = QStringLiteral("%1 itens").arg(files_.size());
        const QString text = QStringLiteral("Propriedades de %1").arg(single_ && !currentName_.isEmpty() ? currentName_ : name);
        setWindowTitle(text);
        titleText_->setText(QFontMetrics(font()).elidedText(text, Qt::ElideMiddle, titleText_->width()));
    }

    QWidget* addPage(const QString& label) {
        auto* body = new QWidget(pageFrame_);
        body->setObjectName(QStringLiteral("propsPageBody"));
        body->setGeometry(1, 1, pageFrame_->width() - 2, pageFrame_->height() - 2);
        body->setVisible(strip_->rowCount() == 0 || pages_.isEmpty());
        pages_ << body;
        strip_->addTab(label);
        return body;
    }

    void buildTabs() {
        strip_ = new TabStrip(this);
        strip_->setGeometry(7, 40, 347, 19);
        // page frame sits right under the strip: top edge shared with the tab row border
        pageFrame_ = new QFrame(this);
        pageFrame_->setObjectName(QStringLiteral("propsPage"));
        pageFrame_->setFrameShape(QFrame::NoFrame);
        pageFrame_->setGeometry(7, 58, 347, 461 - 58);
        general_ = addPage(QStringLiteral("Geral"));
        buildGeneral(general_);
        if(local_ && single_) {
            security_ = addPage(QStringLiteral("Segurança"));
            buildSecurity(security_);
            if(!files_.front()->isDir()) {
                details_ = addPage(QStringLiteral("Detalhes"));
                buildDetails(details_);
            }
        }
        strip_->setGeometry(7, 40, 347, strip_->height());
        pageFrame_->setGeometry(7, 40 + strip_->height() - 1, 347, 461 - (40 + strip_->height() - 1));
        for(auto* page : pages_) page->setGeometry(1, 1, pageFrame_->width() - 2, pageFrame_->height() - 2);
        strip_->raise();
        strip_->changed = [this](int index) {
            for(int i = 0; i < pages_.size(); ++i) pages_[i]->setVisible(i == index);
        };
        strip_->setFocusPolicy(Qt::StrongFocus);
        strip_->setFocus();
    }

    QPushButton* footerButton(const QString& text, int x, const QString& name) {
        auto* b = new QPushButton(text, this);
        b->setObjectName(name);
        b->setGeometry(x, 468, 75, 23);
        b->setAutoDefault(false);
        return b;
    }

    void buildFooter() {
        ok_ = footerButton(QStringLiteral("OK"), 119, QStringLiteral("propsOk"));
        auto* cancel = footerButton(QStringLiteral("Cancelar"), 200, QStringLiteral("propsCancel"));
        apply_ = footerButton(QStringLiteral("Aplicar"), 281, QStringLiteral("propsApply"));
        ok_->setDefault(true);
        apply_->setEnabled(false);
        connect(ok_, &QPushButton::clicked, this, &QDialog::accept);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(apply_, &QPushButton::clicked, this, [this] { applyChanges(); });
    }

    // ------------------------------------------------------------------ General
    QLabel* label(QWidget* page, const QString& text, QRect r, const QString& name = {}, bool selectable = false) {
        auto* l = new QLabel(text, page);
        l->setGeometry(r);
        l->setWordWrap(!selectable);
        if(!name.isEmpty()) l->setObjectName(name);
        if(selectable) l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return l;
    }
    void separator(QWidget* page, int y) {
        auto* line = new QFrame(page);
        line->setGeometry(15, y, 316, 1);
        line->setStyleSheet(QStringLiteral("background:#d5d5d5;"));
        line->setObjectName(QStringLiteral("propsSeparator"));
    }
    // One "label: value" row; `center` is the vertical centre in page coordinates (reference).
    QLabel* row(QWidget* page, const QString& caption, const QString& name, int center, int labelH = 16) {
        label(page, caption, QRect(15, center - labelH / 2, 70, labelH));
        return label(page, {}, QRect(87, center - 8, 245, 16), name, true);
    }

    void buildGeneral(QWidget* page) {
        iconLabel_ = new QLabel(page);
        iconLabel_->setGeometry(15, 11, 32, 32);
        iconLabel_->setObjectName(QStringLiteral("propsIcon"));
        nameEdit_ = new QLineEdit(page);
        nameEdit_->setObjectName(QStringLiteral("propsName"));
        nameEdit_->setGeometry(88, 19, 244, 23);
        separator(page, 54);
        const bool isDir = single_ && files_.front()->isDir();
        type_ = row(page, isDir || !single_ ? QStringLiteral("Tipo:") : QStringLiteral("Tipo de arquivo:"), QStringLiteral("propsType"), 72, single_ && !isDir ? 32 : 16);
        int y = 98;
        if(single_ && !isDir) {   // "Abre com:" with its Alterar… button
            label(page, QStringLiteral("Abre com:"), QRect(15, 90, 70, 16));
            opens_ = label(page, {}, QRect(87, 90, 150, 16), QStringLiteral("propsOpensWith"), true);
            change_ = new QPushButton(QStringLiteral("Alterar…"), page);
            change_->setObjectName(QStringLiteral("propsChange"));
            change_->setGeometry(246, 84, 75, 23);
            change_->setAutoDefault(false);
            connect(change_, &QPushButton::clicked, this, &PropertiesDialog::changeOpensWith);
            y = 122;
        }
        const int top = y;
        location_ = row(page, QStringLiteral("Local:"), QStringLiteral("propsLocation"), top + (single_ && !isDir ? 0 : 0));
        size_ = row(page, QStringLiteral("Tamanho:"), QStringLiteral("propsSize"), top + 27);
        disk_ = row(page, QStringLiteral("Tamanho em disco:"), QStringLiteral("propsDisk"), top + 55, 32);
        disk_->move(87, top + 47);
        int next = top + 80;
        if(!single_ || isDir) {
            contains_ = row(page, QStringLiteral("Contém:"), QStringLiteral("propsContains"), next);
            next += 20;
        }
        sepDates_ = next;
        separator(page, next);
        next += 19;
        const StatInfo st = single_ && local_ ? statPath(paths_.front()) : StatInfo();
        // pitch measured in the reference: Criado -> Modificado (two-line caption) 31 px, -> Acessado 27 px
        auto dateRow = [&](const QString& caption, const QString& name, qint64 when, int advance, bool wrap = false) {
            if(when < 0) return;   // the filesystem does not have this timestamp: omit instead of inventing it
            auto* v = row(page, caption, name, next, wrap ? 32 : 16);
            v->setGeometry(87, next - 8, 245, 16);
            v->setText(formatDate(QDateTime::fromSecsSinceEpoch(when), locale_));
            next += advance;
        };
        if(st.valid) {
            dateRow(QStringLiteral("Criado em:"), QStringLiteral("propsCreated"), st.btime, isDir ? 20 : 30);
            if(!isDir) {
                dateRow(QStringLiteral("Modificado em:"), QStringLiteral("propsModified"), st.mtime, 31, true);
                dateRow(QStringLiteral("Acessado em:"), QStringLiteral("propsAccessed"), st.atime, 20);
            }
        }
        const int dateEnd = next;
        if(dateEnd == sepDates_ + 19) {   // nothing was added (next never moved)   // no date at all: drop the empty block and its separator
            findChildren<QFrame*>(QStringLiteral("propsSeparator")).last()->hide();
            next = sepDates_;
        } else {
            next += 0;
        }
        separator(page, next);
        attrY_ = next + 18;
        label(page, QStringLiteral("Atributos:"), QRect(15, attrY_ - 8, 70, 16));
        readOnly_ = new ClassicCheck(QStringLiteral("Somente leitura"), page);
        readOnly_->setObjectName(QStringLiteral("propsReadOnly"));
        readOnly_->setGeometry(87, attrY_ - 8, 230, 16);
        hidden_ = new ClassicCheck(QStringLiteral("Oculto"), page);
        hidden_->setObjectName(QStringLiteral("propsHidden"));
        if(single_ && !isDir) hidden_->setGeometry(204, attrY_ - 8, 90, 16);   // files: same row as in the reference
        else hidden_->setGeometry(87, attrY_ + 12, 90, 16);
        // Linux has no hidden attribute; the app has no ".hidden"/rename-to-dot function either, so it only mirrors the state.
        hidden_->setEnabled(false);
        hidden_->setToolTip(QStringLiteral("No Linux, ocultar um item é uma questão do nome (iniciar com ponto). Renomeie o item para alterar."));
        connect(nameEdit_, &QLineEdit::textChanged, this, [this] { updateDirty(); });
        connect(readOnly_, &QCheckBox::stateChanged, this, [this] { updateDirty(); });
    }

    void loadGeneral() {
        const bool isDir = single_ && files_.front()->isDir();
        if(single_) {
            const auto& fi = files_.front();
            currentName_ = fi->displayName();
            nameEdit_->setText(currentName_);
            nameEdit_->setReadOnly(!local_);
            type_->setText(kindText(*fi));
            const QString parent = local_ ? QFileInfo(paths_.front()).absolutePath() : QString::fromUtf8(fi->dirPath().displayName().get());
            location_->setText(parent);
            location_->setToolTip(parent);
            hidden_->setChecked(fi->isHidden() || currentName_.startsWith(QLatin1Char('.')));
            if(opens_) {
                updateOpensWith();
            }
        } else {
            QStringList names;
            for(const auto& f : files_) names << f->displayName();
            nameEdit_->setText(names.join(QStringLiteral(", ")));
            nameEdit_->setReadOnly(true);
            nameEdit_->setToolTip(names.join(QLatin1Char('\n')));
            QString mime = files_.front()->mimeType() ? QString::fromUtf8(files_.front()->mimeType()->name()) : QString();
            bool same = true, sameDir = true;
            const QString firstParent = local_ ? QFileInfo(paths_.front()).absolutePath() : QString();
            for(int i = 0; i < files_.size(); ++i) {
                if((files_[i]->mimeType() ? QString::fromUtf8(files_[i]->mimeType()->name()) : QString()) != mime || files_[i]->isDir() != files_.front()->isDir()) same = false;
                if(local_ && QFileInfo(paths_[i]).absolutePath() != firstParent) sameDir = false;
            }
            type_->setText(same ? QStringLiteral("Todos de tipo %1").arg(kindText(*files_.front())) : QStringLiteral("Vários tipos"));
            location_->setText(local_ ? (sameDir ? QStringLiteral("Todos em %1").arg(firstParent) : QStringLiteral("Vários locais")) : QString());
        }
        // sizes
        if(single_ && !isDir) {
            const StatInfo st = local_ ? statPath(paths_.front()) : StatInfo();
            qulonglong bytes = local_ ? st.size : files_.front()->size();
            size_->setText(formatSize(bytes, locale_));
            disk_->setText(local_ ? formatSize(st.disk, locale_) : QString());
        } else if(local_) {
            size_->setText(QStringLiteral("Calculando…"));
            disk_->setText(QStringLiteral("Calculando…"));
            if(contains_) contains_->setText(QStringLiteral("Calculando…"));
            counter_ = new TreeCounter(paths_, !single_, this);
            connect(counter_, &TreeCounter::progress, this, [this](Totals t) { showTotals(t, false); });
            connect(counter_, &TreeCounter::done, this, [this](Totals t, bool canceled) { if(!canceled) showTotals(t, true); });
            counter_->start();
        }
        // attributes
        if(local_) {
            int ro = 0;
            for(const auto& p : paths_) ro += isReadOnlyMode(statPath(p).mode) ? 1 : 0;
            initialReadOnly_ = ro == 0 ? Qt::Unchecked : (ro == paths_.size() ? Qt::Checked : Qt::PartiallyChecked);
            readOnly_->setTristate(initialReadOnly_ == Qt::PartiallyChecked);
            readOnly_->setCheckState(initialReadOnly_);
        } else {
            readOnly_->setEnabled(false);
            readOnly_->setToolTip(QStringLiteral("Atributos só podem ser alterados em itens locais."));
        }
        updateTitle();
        dirtyReset();
    }

    void showTotals(const Totals& t, bool final) {
        if(single_ && !files_.front()->isDir()) return;
        size_->setText(formatSize(t.bytes, locale_));
        disk_->setText(formatSize(t.disk, locale_));
        if(contains_) {
            contains_->setText(QStringLiteral("%1 %2, %3 %4").arg(locale_.toString(t.files), t.files == 1 ? QStringLiteral("Arquivo") : QStringLiteral("Arquivos"),
                locale_.toString(t.dirs), t.dirs == 1 ? QStringLiteral("Pasta") : QStringLiteral("Pastas")));
        }
        Q_UNUSED(final);
    }

    void stopCounter() {
        if(counter_) {
            counter_->cancel();
            counter_->wait();
            counter_->disconnect(this);
            delete counter_;
            counter_ = nullptr;
        }
    }

    // ------------------------------------------------------------------ Open with (GIO)
    QString mimeName() const { return files_.front()->mimeType() ? QString::fromUtf8(files_.front()->mimeType()->name()) : QString(); }
    void updateOpensWith() {
        GAppInfo* app = g_app_info_get_default_for_type(mimeName().toUtf8().constData(), FALSE);
        opens_->setText(app ? QString::fromUtf8(g_app_info_get_display_name(app)) : QStringLiteral("(nenhum aplicativo)"));
        if(app) g_object_unref(app);
    }
    void changeOpensWith() {
        const QByteArray mime = mimeName().toUtf8();
        GList* all = g_app_info_get_all_for_type(mime.constData());
        QDialog chooser(this, Qt::Dialog | Qt::FramelessWindowHint);
        chooser.setObjectName(QStringLiteral("explorerPropertiesChooser"));
        chooser.setWindowTitle(QStringLiteral("Abrir com"));
        chooser.setFixedSize(300, 300);
        auto* list = new QListWidget(&chooser);
        list->setObjectName(QStringLiteral("propsAppList"));
        list->setGeometry(10, 36, 280, 210);
        auto* caption = new QLabel(QStringLiteral("Escolha um aplicativo para abrir arquivos %1").arg(kindText(*files_.front())), &chooser);
        caption->setGeometry(10, 8, 280, 24);
        auto* ok = new QPushButton(QStringLiteral("OK"), &chooser);
        ok->setGeometry(133, 266, 75, 23);
        auto* cancel = new QPushButton(QStringLiteral("Cancelar"), &chooser);
        cancel->setGeometry(214, 266, 75, 23);
        std::vector<GAppInfo*> apps;
        for(GList* l = all; l; l = l->next) {
            auto* app = G_APP_INFO(l->data);
            auto* item = new QListWidgetItem(QString::fromUtf8(g_app_info_get_display_name(app)), list);
            item->setData(Qt::UserRole, int(apps.size()));
            apps.push_back(app);
        }
        if(apps.empty()) {
            prompts().error(this, QStringLiteral("Nenhum aplicativo instalado declara suporte a este tipo de arquivo."));
        } else {
            list->setCurrentRow(0);
            connect(ok, &QPushButton::clicked, &chooser, &QDialog::accept);
            connect(cancel, &QPushButton::clicked, &chooser, &QDialog::reject);
            connect(list, &QListWidget::itemDoubleClicked, &chooser, &QDialog::accept);
            if(chooser.exec() == QDialog::Accepted && list->currentItem()) {
                GError* err = nullptr;
                auto* app = apps[list->currentItem()->data(Qt::UserRole).toInt()];
                if(!g_app_info_set_as_default_for_type(app, mime.constData(), &err)) {
                    prompts().error(this, QString::fromUtf8(err ? err->message : "Não foi possível definir o aplicativo padrão."));
                    if(err) g_error_free(err);
                }
                updateOpensWith();
            }
        }
        g_list_free_full(all, g_object_unref);
    }

    // ------------------------------------------------------------------ Security
    void buildSecurity(QWidget* page) {
        const StatInfo st = statPath(paths_.front());
        securityMode_ = st.mode;
        label(page, QStringLiteral("Nome do objeto:"), QRect(12, 9, 100, 16));
        auto* object = label(page, paths_.front(), QRect(112, 9, 220, 16), QStringLiteral("propsObjectName"), true);
        object->setToolTip(paths_.front());
        label(page, QStringLiteral("Nomes de grupo ou de usuário:"), QRect(12, 40, 300, 16));
        classes_ = new QListWidget(page);
        classes_->setObjectName(QStringLiteral("propsClasses"));
        classes_->setGeometry(13, 58, 319, 88);
        classes_->setIconSize({16, 16});
        const QIcon users = QIcon::fromTheme(QStringLiteral("system-users"), QIcon::fromTheme(QStringLiteral("user-info")));
        for(const auto& text : {QStringLiteral("%1 (Dono)").arg(ownerName(st.uid)), QStringLiteral("%1 (Grupo)").arg(groupName(st.gid)), QStringLiteral("Outros")}) {
            auto* item = new QListWidgetItem(users, text, classes_);
            item->setSizeHint({0, 17});
        }
        label(page, QStringLiteral("Para alterar permissões, clique em Editar."), QRect(12, 151, 242, 16))->setWordWrap(false);
        edit_ = new QPushButton(QStringLiteral("Editar…"), page);
        edit_->setObjectName(QStringLiteral("propsEditPermissions"));
        edit_->setGeometry(256, 148, 75, 23);
        edit_->setAutoDefault(false);
        const bool mayEdit = geteuid() == 0 || geteuid() == st.uid;
        edit_->setEnabled(mayEdit);
        if(!mayEdit) edit_->setToolTip(QStringLiteral("Somente o dono ou o administrador pode alterar permissões."));
        connect(edit_, &QPushButton::clicked, this, &PropertiesDialog::editPermissions);
        permFor_ = label(page, {}, QRect(12, 178, 190, 32), QStringLiteral("propsPermissionsFor"));
        label(page, QStringLiteral("Permitir"), QRect(188, 189, 60, 16));
        label(page, QStringLiteral("Negar"), QRect(262, 189, 60, 16));
        perms_ = new PermissionView(page);
        perms_->setGeometry(13, 208, 319, 3 + 3 * 18 + 3);
        label(page, QStringLiteral("As permissões acima são os bits de acesso do sistema de arquivos (dono, grupo e outros). “Negar” indica bit ausente."),
              QRect(12, 280, 320, 48), QStringLiteral("propsPermissionsNote"));
        connect(classes_, &QListWidget::currentRowChanged, this, [this](int) { refreshPermissions(); });
        classes_->setCurrentRow(0);
    }

    void refreshPermissions() {
        const int cls = classes_->currentRow();
        if(cls < 0) return;
        const int shift = (2 - cls) * 3;   // 0=dono(rwx<<6) 1=grupo(<<3) 2=outros
        const bool dir = files_.front()->isDir();
        const mode_t m = securityMode_;
        const QString name = classes_->currentItem()->text();
        permFor_->setText(QStringLiteral("Permissões para\n%1").arg(name));
        perms_->setRows({{QStringLiteral("Leitura"), bool((m >> shift) & 4)},
                         {QStringLiteral("Gravação"), bool((m >> shift) & 2)},
                         {dir ? QStringLiteral("Acessar a pasta (execução)") : QStringLiteral("Execução"), bool((m >> shift) & 1)}});
    }

    void editPermissions() {
        QDialog dlg(this, Qt::Dialog | Qt::FramelessWindowHint);
        dlg.setObjectName(QStringLiteral("explorerPropertiesPermissions"));
        dlg.setWindowTitle(QStringLiteral("Permissões"));
        dlg.setFixedSize(300, 190);
        const char* names[] = {"Dono", "Grupo", "Outros"};
        const char* bits[] = {"Leitura", "Gravação", "Execução"};
        ClassicCheck* box[3][3];
        for(int c = 0; c < 3; ++c) {
            auto* l = new QLabel(QString::fromUtf8(names[c]), &dlg);
            l->setGeometry(12, 12 + c * 40, 60, 16);
            for(int b = 0; b < 3; ++b) {
                box[c][b] = new ClassicCheck(QString::fromUtf8(bits[b]), &dlg);
                box[c][b]->setObjectName(QStringLiteral("perm_%1_%2").arg(c).arg(b));
                box[c][b]->setGeometry(80 + b * 70, 12 + c * 40, 68, 16);
                box[c][b]->setChecked((securityMode_ >> ((2 - c) * 3)) & (4 >> b));
            }
        }
        auto* ok = new QPushButton(QStringLiteral("OK"), &dlg);
        ok->setGeometry(139, 156, 75, 23);
        auto* cancel = new QPushButton(QStringLiteral("Cancelar"), &dlg);
        cancel->setGeometry(220, 156, 75, 23);
        connect(ok, &QPushButton::clicked, &dlg, &QDialog::accept);
        connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
        if(dlg.exec() != QDialog::Accepted) return;
        mode_t mode = securityMode_ & ~mode_t(0777);
        for(int c = 0; c < 3; ++c) for(int b = 0; b < 3; ++b) if(box[c][b]->isChecked()) mode |= mode_t((4 >> b) << ((2 - c) * 3));
        if(mode == securityMode_) return;
        if(!prompts().confirm(this, QStringLiteral("Alterar permissões"),
                              QStringLiteral("Alterar as permissões de “%1” de %2 para %3?").arg(QFileInfo(paths_.front()).fileName(),
                                  QString::number(securityMode_ & 0777, 8), QString::number(mode & 0777, 8)))) return;
        QString err;
        if(!changeMode(paths_.front(), mode, &err)) {
            prompts().error(this, err);
            return;
        }
        securityMode_ = statPath(paths_.front()).mode;
        refreshPermissions();
    }

    // ------------------------------------------------------------------ Details
    void buildDetails(QWidget* page) {
        auto* tree = new QTreeWidget(page);
        tree->setObjectName(QStringLiteral("propsDetails"));
        tree->setGeometry(8, 8, 330, page->height() - 16);
        tree->setColumnCount(2);
        tree->setHeaderLabels({QStringLiteral("Propriedade"), QStringLiteral("Valor")});
        tree->setRootIsDecorated(false);
        tree->setIndentation(0);
        tree->setUniformRowHeights(true);
        tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
        tree->header()->setStretchLastSection(true);
        tree->header()->setSectionsMovable(false);
        tree->setColumnWidth(0, 135);
        tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        const auto& fi = files_.front();
        const StatInfo st = statPath(paths_.front());
        auto group = [&](const QString& title, const QList<QPair<QString, QString>>& rows) {
            auto* g = new QTreeWidgetItem(tree, QStringList{title});
            g->setFlags(Qt::ItemIsEnabled);
            g->setForeground(0, QColor(0x1e, 0x3a, 0x8a));
            QFont f = tree->font();
            g->setFont(0, f);
            g->setSizeHint(0, {0, 22});
            for(const auto& r : rows) {
                auto* it = new QTreeWidgetItem(g, QStringList{r.first, r.second});
                it->setSizeHint(0, {0, 18});
            }
            g->setExpanded(true);
        };
        group(QStringLiteral("Descrição"), {{QStringLiteral("Título"), {}}, {QStringLiteral("Assunto"), {}}, {QStringLiteral("Classificação"), {}},
                                            {QStringLiteral("Marcas"), {}}, {QStringLiteral("Comentários"), {}}});
        QImageReader reader(paths_.front());
        if(fi->mimeType() && fi->mimeType()->isImage() && reader.canRead()) {
            const QSize sz = reader.size();
            QString hdpi, vdpi, depth;
            if(st.size <= 20 * 1024 * 1024) {   // pixel data is needed for resolution and depth; skip big files
                const QImage img = QImageReader(paths_.front()).read();
                if(!img.isNull()) {
                    const auto dpi = [](int dpm) { return dpm > 0 ? QStringLiteral("%1 dpi").arg(qRound(dpm * 0.0254)) : QString(); };
                    hdpi = dpi(img.dotsPerMeterX());
                    vdpi = dpi(img.dotsPerMeterY());
                    depth = QString::number(img.depth());
                }
            }
            group(QStringLiteral("Imagem"), {{QStringLiteral("Dimensões"), sz.isValid() ? QStringLiteral("%1 x %2").arg(sz.width()).arg(sz.height()) : QString()},
                                             {QStringLiteral("Largura"), sz.isValid() ? QStringLiteral("%1 pixels").arg(sz.width()) : QString()},
                                             {QStringLiteral("Altura"), sz.isValid() ? QStringLiteral("%1 pixels").arg(sz.height()) : QString()},
                                             {QStringLiteral("Resolução horizontal"), hdpi}, {QStringLiteral("Resolução vertical"), vdpi},
                                             {QStringLiteral("Profundidade de bits"), depth}});
        }
        QList<QPair<QString, QString>> file{{QStringLiteral("Nome"), fi->displayName()}, {QStringLiteral("Tipo de item"), kindText(*fi)},
                                            {QStringLiteral("Caminho da pasta"), QFileInfo(paths_.front()).absolutePath()}};
        if(st.btime >= 0) file.append({QStringLiteral("Data de criação"), formatDate(QDateTime::fromSecsSinceEpoch(st.btime), locale_)});
        file.append({{QStringLiteral("Data de modificação"), formatDate(QDateTime::fromSecsSinceEpoch(st.mtime), locale_)},
                     {QStringLiteral("Último acesso"), formatDate(QDateTime::fromSecsSinceEpoch(st.atime), locale_)},
                     {QStringLiteral("Tamanho"), formatSize(st.size, locale_)},
                     {QStringLiteral("Atributos"), isReadOnlyMode(st.mode) ? QStringLiteral("Somente leitura") : QStringLiteral("Normal")},
                     {QStringLiteral("Proprietário"), ownerName(st.uid)}, {QStringLiteral("Grupo"), groupName(st.gid)}});
        group(QStringLiteral("Arquivo"), file);
    }

    // ------------------------------------------------------------------ dirty / apply
    bool dirty() const { return dirty_; }
    void dirtyReset() { dirty_ = false; apply_->setEnabled(false); }
    void updateDirty() {
        if(!nameEdit_ || !readOnly_ || !apply_) return;
        const bool nameChanged = single_ && local_ && nameEdit_->text() != currentName_;
        const bool attrChanged = local_ && readOnly_->checkState() != initialReadOnly_ && readOnly_->checkState() != Qt::PartiallyChecked;
        dirty_ = nameChanged || attrChanged;
        apply_->setEnabled(dirty_);
    }

    bool applyChanges() {
        if(!local_) return true;
        // 1. attributes
        const auto state = readOnly_->checkState();
        if(state != initialReadOnly_ && state != Qt::PartiallyChecked) {
            bool recursive = false;
            bool anyDir = false;
            for(const auto& p : paths_) anyDir = anyDir || statPath(p).isDir;
            if(anyDir) {
                const int choice = prompts().recursiveChoice(this);
                if(choice == 0) return false;   // canceled: nothing is touched
                recursive = choice == 2;
            }
            QString err;
            bool ok = true;
            for(const auto& p : paths_) ok = setReadOnly(p, state == Qt::Checked, recursive, &err) && ok;
            if(!ok) {
                prompts().error(this, err);
                return false;
            }
            initialReadOnly_ = state;
            readOnly_->setTristate(false);
        }
        // 2. rename (single item)
        if(single_ && nameEdit_->text() != currentName_) {
            QString newPath, err;
            if(!renameEntry(paths_.front(), nameEdit_->text(), &newPath, &err)) {
                prompts().error(this, err);
                return false;
            }
            paths_[0] = newPath;
            currentName_ = nameEdit_->text();
            if(security_) {
                if(auto* obj = security_->findChild<QLabel*>(QStringLiteral("propsObjectName"))) { obj->setText(newPath); obj->setToolTip(newPath); }
            }
            updateTitle();
        }
        dirtyReset();
        return true;
    }

    Fm::FileInfoList files_;
    QStringList paths_;
    QLocale locale_;
    bool single_ = true, local_ = true, dirty_ = false;
    QString currentName_;
    Qt::CheckState initialReadOnly_ = Qt::Unchecked;
    mode_t securityMode_ = 0;
    int sepDates_ = 0, attrY_ = 0;
    QWidget *title_ = nullptr, *general_ = nullptr, *security_ = nullptr, *details_ = nullptr;
    QLabel *icon_ = nullptr, *titleText_ = nullptr, *iconLabel_ = nullptr, *type_ = nullptr, *location_ = nullptr, *size_ = nullptr, *disk_ = nullptr,
           *contains_ = nullptr, *opens_ = nullptr, *permFor_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QCheckBox *readOnly_ = nullptr, *hidden_ = nullptr;
    QPushButton *ok_ = nullptr, *apply_ = nullptr, *change_ = nullptr, *edit_ = nullptr;
    TabStrip* strip_ = nullptr;
    QFrame* pageFrame_ = nullptr;
    QList<QWidget*> pages_;
    QListWidget* classes_ = nullptr;
    PermissionView* perms_ = nullptr;
    TreeCounter* counter_ = nullptr;
};
}   // namespace

QDialog* showExplorerProperties(const Fm::FileInfoList& files, QWidget* parent) {
    if(files.empty()) return nullptr;
    auto* dialog = new PropertiesDialog(files, parent ? parent->window() : nullptr);
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
    return dialog;
}

QDialog* showExplorerProperties(const std::shared_ptr<const Fm::FileInfo>& file, QWidget* parent) {
    Fm::FileInfoList list;
    list.push_back(file);
    return showExplorerProperties(list, parent);
}

void explorerInterceptProperties(Fm::FileMenu* menu, QWidget* parent) {
    if(!menu || !menu->propertiesAction()) return;
    QAction* action = menu->propertiesAction();
    QObject::disconnect(action, &QAction::triggered, menu, nullptr);   // drop Fm::FileMenu::onFilePropertiesTriggered
    const auto files = menu->files();
    QPointer<QWidget> owner(parent);
    QObject::connect(action, &QAction::triggered, action, [files, owner] { showExplorerProperties(files, owner); });
}

void explorerInterceptProperties(Fm::FolderMenu* menu, const std::shared_ptr<const Fm::FileInfo>& folder, QWidget* parent) {
    if(!menu || !menu->propertiesAction() || !folder) return;
    QAction* action = menu->propertiesAction();
    QObject::disconnect(action, &QAction::triggered, menu, nullptr);
    QPointer<QWidget> owner(parent);
    QObject::connect(action, &QAction::triggered, action, [folder, owner] { showExplorerProperties(folder, owner); });
}

}   // namespace PCManFM
