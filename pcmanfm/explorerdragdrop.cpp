// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerdragdrop.h"
#include "explorerundo.h"
#include "explorerbreadcrumb.h"
#include "explorermessagebox.h"
#include "exploreranimation.h"
#include "explorersafetext.h"
#include "explorerwindowshape.h"
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/utilities.h>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QCoreApplication>
#include <QCursor>
#include <QDrag>
#include <QDir>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QItemSelectionModel>
#include <QMimeData>
#include <QHash>
#include <QPainter>
#include <QPointer>
#include <QSet>
#include <QPainterPath>
#include <QRegion>
#include <QScreen>
#include <QScrollBar>
#include <QUrl>
#include <QWindow>
#include <algorithm>

namespace PCManFM {
namespace ExplorerDnd {

namespace {
std::function<void(const Plan&, const QStringList&, const QString&)>& performHook() {
    static std::function<void(const Plan&, const QStringList&, const QString&)> h;
    return h;
}
QString tr(const char* s) { return QCoreApplication::translate("PCManFM::ExplorerDnd", s); }
QString parentOf(const QString& p) { const int i = p.lastIndexOf(QLatin1Char('/')); return i <= 0 ? QStringLiteral("/") : p.left(i); }
}  // namespace

QByteArray cachedMountOf(const QByteArray& path) { return CrumbIO::realPlaceOfCached(path).mountPoint; }
QString cachedCanonicalOf(const QString& path) {
    const CrumbIO::RealPlace place = CrumbIO::realPlaceOfCached(path.toUtf8());
    return place.ok ? QString::fromUtf8(place.canonical) : QString();
}

bool isKnownGioScheme(const QString& scheme) {
    // Not \"recent\" (a list of other places, not a folder to read from), not \"http\", not \"file\" (the local case has its own, stricter rules).
    static const QSet<QString> known = {QStringLiteral("trash"), QStringLiteral("smb"), QStringLiteral("sftp"), QStringLiteral("ftp"), QStringLiteral("mtp"),
                                        QStringLiteral("gphoto2"), QStringLiteral("afp"), QStringLiteral("nfs"), QStringLiteral("dav"), QStringLiteral("davs"),
                                        QStringLiteral("google-drive"), QStringLiteral("onedrive")};
    return known.contains(scheme);
}

namespace {
quint64 g_classifications = 0;
struct Cached {
    QPointer<const QMimeData> mime;
    QList<QUrl> urls;
    DropUrls result;
};
Cached& cache() { static Cached c; return c; }

DropUrls rejected(int count) { DropUrls d; d.count = count; return d; }

DropUrls analyse(const QList<QUrl>& urls) {
    ++g_classifications;
    DropUrls out;
    out.count = int(urls.size());
    if(urls.isEmpty()) return out;
    QSet<QString> seen;
    seen.reserve(urls.size());
    QStringList paths, folders;
    QSet<QString> seenFolders;
    paths.reserve(urls.size());
    bool anyFile = false, anyOther = false, allTrash = true;
    for(const QUrl& u : urls) {
        if(!u.isValid() || u.hasQuery() || u.hasFragment()) return rejected(out.count);
        const bool isFile = u.isLocalFile();   // (scheme "file", no allocation)
        const QString scheme = isFile ? QString() : u.scheme();
        if(isFile) {
            // only file:///abs/path (host empty or "localhost"): nothing else is a local file, and nothing else may start a file job from here
            const QString host = u.host();   // (empty for file:///x: no allocation)
            if(!host.isEmpty() && host != QLatin1String("localhost")) return rejected(out.count);
            const QString raw = u.path();    // file://localhost/x: Qt's own toLocalFile() would answer "//localhost/x"
            if(raw.isEmpty() || !raw.startsWith(QLatin1Char('/'))) return rejected(out.count);
            // (library calls on purpose: they are compiled with optimisation, a loop here is not)
            if(raw.contains(QChar(0))) return rejected(out.count);
            const bool clean = !raw.endsWith(QLatin1Char('/')) && !raw.endsWith(QLatin1String("/.")) && !raw.endsWith(QLatin1String("/.."))
                               && !raw.contains(QLatin1String("//")) && !raw.contains(QLatin1String("/./")) && !raw.contains(QLatin1String("/../"));
            const QString path = clean ? raw : QDir::cleanPath(raw);   // (most paths are clean already: no copy, no second pass)
            if(path == QLatin1String("/") || !path.startsWith(QLatin1Char('/'))) return rejected(out.count);
            anyFile = true;
            allTrash = false;
            if(!seen.contains(path)) {
                seen.insert(path);
                paths << path;
                const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
                const QStringView dir = QStringView(path).left(slash <= 0 ? 1 : slash);
                if(folders.isEmpty() || QStringView(folders.last()) != dir) {   // (neighbours share a folder: no hash, no copy)
                    const QString d = dir.toString();
                    if(!seenFolders.contains(d)) { seenFolders.insert(d); folders << d; }
                }
            }
        }
        else if(isKnownGioScheme(scheme)) {
            if(u.path().contains(QChar(0))) return rejected(out.count);
            anyOther = true;
            if(scheme != QLatin1String("trash")) allTrash = false;
        }
        else return rejected(out.count);
    }
    if(anyOther) { out.kind = UrlKind::Gio; out.allTrash = allTrash; return out; }   // (a mix of local files and the others goes to GIO as it is)
    if(anyFile) { out.kind = UrlKind::LocalFiles; out.paths = std::move(paths); out.pathSet = std::move(seen); out.folders = std::move(folders); }
    return out;
}
}  // namespace

quint64 dropClassificationsForTests() { return g_classifications; }

namespace {
// Whether `b` is the list `a` the cache was made from. The data of a drag does not change while it lasts, and a list of 50 000 URLs compared one
// by one costs more than everything else a move does: the sizes and 66 samples (the ends and an even spread) decide.
bool sameUrls(const QList<QUrl>& a, const QList<QUrl>& b) {
    if(a.size() != b.size()) return false;
    const qsizetype n = a.size();
    if(n == 0) return true;
    const qsizetype step = std::max<qsizetype>(1, n / 64);
    for(qsizetype i = 0; i < n; i += step) if(a.at(i) != b.at(i)) return false;
    return a.at(n - 1) == b.at(n - 1);
}
}  // namespace

DropUrls classifyDrop(const QMimeData* mime) {
    if(!mime || !mime->hasUrls()) return DropUrls();
    const QList<QUrl> urls = mime->urls();
    Cached& c = cache();
    if(c.mime == mime && sameUrls(c.urls, urls)) return c.result;   // (the same drag: every move asks again)
    DropUrls r = analyse(urls);
    c.mime = mime;
    c.urls = urls;
    c.result = r;
    return r;
}

QStringList localPathsOf(const QMimeData* mime, bool* rejected) {
    const DropUrls d = classifyDrop(mime);
    if(rejected) *rejected = d.kind != UrlKind::LocalFiles;
    return d.kind == UrlKind::LocalFiles ? d.paths : QStringList();
}

Plan planDrop(const Request& r, const MountOf& mountOf, const CanonOf& canonOf) {
    Plan plan;
    if(r.sources.isEmpty() && !r.nonLocalSources) { plan.refusal = Refusal::NoSources; return plan; }
    // The set of the sources and the (few) folders they live in: everything below is per folder or per ancestor of the destination, never per file.
    QSet<QString> set = r.sourceSet;
    QStringList parents = r.sourceFolders;
    if(!r.nonLocalSources && (set.isEmpty() || parents.isEmpty())) {
        set.clear(); parents.clear();
        QSet<QString> seenFolders;
        for(const QString& s : r.sources) {
            set.insert(s);
            const QString d = parentOf(s);
            if(!seenFolders.contains(d)) { seenFolders.insert(d); parents << d; }
        }
    }
    const bool fewFolders = parents.size() <= kMaxSourceFolders;   // (more folders than that: nothing is looked up on disk, and the drop copies)
    QString destReal;
    QHash<QString, QString> real;   // folder of the sources -> its real path (empty: unknown)
    if(!r.destLocal.isEmpty() && !r.nonLocalSources) {
        // the destination is a source, or inside one: some ancestor of it (itself included) is in the set
        for(QString a = r.destLocal;;) {
            if(set.contains(a)) { plan.refusal = Refusal::IntoItself; return plan; }
            const qsizetype slash = a.lastIndexOf(QLatin1Char('/'));
            if(slash <= 0) break;
            a.truncate(slash);
        }
        // The same by REAL paths: a link to the source (or to something inside it) is the source. A source that is itself a link is a leaf (the
        // job copies / moves the link, it does not enter it), so only the folder it lives in is resolved.
        if(fewFolders) destReal = canonOf(r.destLocal);
        if(!destReal.isEmpty()) {
            for(const QString& p : std::as_const(parents)) real.insert(p, canonOf(p));
            for(QString a = destReal;;) {
                const qsizetype slash = a.lastIndexOf(QLatin1Char('/'));
                const QString above = slash <= 0 ? QStringLiteral("/") : a.left(slash), name = a.mid(slash + 1);
                for(const QString& p : std::as_const(parents)) {
                    if(real.value(p) != above) continue;
                    if(set.contains(p == QLatin1String("/") ? QString(QLatin1Char('/') + name) : QString(p + QLatin1Char('/') + name))) { plan.refusal = Refusal::IntoItself; return plan; }
                }
                if(slash <= 0) break;
                a.truncate(slash);
            }
        }
    }
    const bool ctrl = r.modifiers.testFlag(Qt::ControlModifier), shift = r.modifiers.testFlag(Qt::ShiftModifier), alt = r.modifiers.testFlag(Qt::AltModifier);
    Qt::DropAction want;
    if(alt || (ctrl && shift)) want = Qt::LinkAction;
    else if(ctrl) want = Qt::CopyAction;
    else if(shift) want = Qt::MoveAction;
    else if(r.nonLocalSources) want = r.fromTrash ? Qt::MoveAction : Qt::CopyAction;   // a share, a phone: never moved (deleted at its origin) unasked
    else {
        // the same volume moves, another one copies; unknown (no mount table yet, a remote file system, a non-local destination) COPIES.
        // The decision is by folder: where the files are (their folder), not what each one is.
        bool same = !r.destLocal.isEmpty() && fewFolders;
        if(same) {
            const QByteArray dm = mountOf(r.destLocal.toUtf8());   // (the default answer follows the links itself)
            same = !dm.isEmpty();
            for(const QString& p : std::as_const(parents)) {
                if(!same) break;
                same = mountOf(p.toUtf8()) == dm;
            }
        }
        want = same ? Qt::MoveAction : Qt::CopyAction;
    }
    // what the source allows: fall back Move -> Copy -> Link, never to something nobody asked for
    const bool canLink = !r.destLocal.isEmpty() && !r.nonLocalSources;   // symlinks are made in local folders, to local files
    if(!r.possible.testFlag(want)) {
        const Qt::DropAction order[] = {Qt::MoveAction, Qt::CopyAction, Qt::LinkAction};
        want = Qt::IgnoreAction;
        for(auto a : order) if(r.possible.testFlag(a) && !(a == Qt::LinkAction && !canLink)) { want = a; break; }
    }
    if(want == Qt::LinkAction && !canLink) want = Qt::IgnoreAction;
    if(want == Qt::MoveAction && !r.destLocal.isEmpty() && !r.nonLocalSources) {
        bool allHere = fewFolders;
        for(const QString& p : std::as_const(parents)) {
            if(!allHere) break;
            if(p == r.destLocal) continue;
            if(!destReal.isEmpty() && real.value(p) == destReal) continue;
            allHere = false;
            break;
        }
        if(allHere) { plan.refusal = Refusal::AlreadyThere; return plan; }   // moving onto where it already is: nothing (Explorer shows no label)
    }
    plan.action = want;
    return plan;
}

QString tipText(Qt::DropAction action, const QString& name) {
    const QString safe = explorerSafeText(name).simplified();
    switch(action) {
    case Qt::MoveAction: return tr("Mover para %1").arg(safe);
    case Qt::CopyAction: return tr("Copiar para %1").arg(safe);
    case Qt::LinkAction: return tr("Criar link em %1").arg(safe);
    default: return QString();
    }
}

std::function<void(const QString&)>& refusalHook() { static std::function<void(const QString&)> h; return h; }
void setRefusalHookForTests(std::function<void(const QString&)> hook) { refusalHook() = std::move(hook); }

void showRefusal(Refusal refusal, QWidget* parent, const QString& sourceName) {
    if(refusal != Refusal::IntoItself) return;
    const QString text = tr("Não é possível mover ou copiar a pasta \"%1\" para dentro dela mesma ou de uma de suas subpastas.").arg(explorerSafeText(sourceName));
    if(refusalHook()) { refusalHook()(text); return; }
    ExplorerMessageBox::warning(parent, tr("Operação de arrastar e soltar"), text);
}

void setPerformHookForTests(std::function<void(const Plan&, const QStringList&, const QString&)> hook) { performHook() = std::move(hook); }

void perform(const Plan& plan, const QStringList& sources, const Fm::FilePath& dest) {
    if(!plan.ok() || sources.isEmpty() || !dest) return;
    if(performHook()) { performHook()(plan, sources, QString::fromUtf8(dest.toString().get())); return; }
    Fm::FilePathList list;
    for(const QString& s : sources) list.emplace_back(Fm::FilePath::fromLocalPath(s.toUtf8().constData()));
    switch(plan.action) {
    case Qt::MoveAction: ExplorerUndo::watch(Fm::FileOperation::moveFiles(list, dest), list, dest); break;
    case Qt::CopyAction: ExplorerUndo::watch(Fm::FileOperation::copyFiles(list, dest), list, dest); break;
    case Qt::LinkAction: Fm::FileOperation::symlinkFiles(list, dest); break;
    default: break;
    }
}

void performUrls(const Plan& plan, const QList<QUrl>& urls, const Fm::FilePath& dest) {
    if(!plan.ok() || urls.isEmpty() || !dest || plan.action == Qt::LinkAction) return;
    const Fm::FilePathList list = Fm::pathListFromQUrls(urls);
    if(list.empty()) return;
    if(performHook()) {
        QStringList text;
        for(const Fm::FilePath& p : list) text << QString::fromUtf8(p.toString().get());
        performHook()(plan, text, QString::fromUtf8(dest.toString().get()));
        return;
    }
    switch(plan.action) {
    case Qt::MoveAction: ExplorerUndo::watch(Fm::FileOperation::moveFiles(list, dest), list, dest); break;
    case Qt::CopyAction: ExplorerUndo::watch(Fm::FileOperation::copyFiles(list, dest), list, dest); break;
    default: break;
    }
}

// ============================ DragOverlay ============================
QColor DragOverlay::tipBackground() { return QColor(0xf9, 0xf9, 0xf9); }
QColor DragOverlay::tipBorder() { return QColor(0xe5, 0xe5, 0xe5); }
QColor DragOverlay::tipInk() { return QColor(0x1b, 0x1b, 0x1b); }
QColor DragOverlay::cardBadge() { return QColor(0x00, 0x74, 0xcc); }
QColor DragOverlay::cardBorder() { return ExplorerAnimation::darkMode() ? QColor(0x2b, 0x2b, 0x2b) : QColor(0x58, 0x58, 0x58); }

DragOverlay::DragOverlay(QWidget* parent) : QWidget(parent, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput
                                                        | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setObjectName(QStringLiteral("explorerDragOverlay"));
    setAttribute(Qt::WA_OpaquePaintEvent);   // the shape comes from the mask (also right without a compositing manager)
    relayout();
}

void DragOverlay::setCard(const QIcon& icon, int count) {
    hasCard_ = count > 0;
    count_ = count;
    icon_ = icon;
    relayout();
    update();
}

void DragOverlay::setTip(Qt::DropAction action, const QString& name) {
    tipAction_ = action;
    tipText_ = tipText(action, name);
    tipWidth_ = 0;
    if(!tipText_.isEmpty()) {
        QFont f = font(); f.setPixelSize(12);
        tipWidth_ = 20 + QFontMetrics(f).horizontalAdvance(tipText_) + 8;
    }
    relayout();
    update();
}

QRect DragOverlay::cardRect() const { return hasCard_ ? QRect(origin_.x() - kCardHotX, origin_.y() - kCardHotY, kCardSize, kCardSize) : QRect(); }
QRect DragOverlay::tipRect() const { return tipText_.isEmpty() ? QRect() : QRect(origin_.x() + kTipDX, origin_.y() + kTipDY, tipWidth_, kTipHeight); }

void DragOverlay::relayout() {
    const QPoint pointerNow = isVisible() ? pos() + origin_ : QPoint();
    // the widget covers the card and the tip; `origin_` is where the pointer lies inside it
    QRect card = hasCard_ ? QRect(-kCardHotX, -kCardHotY, kCardSize, kCardSize) : QRect();
    QRect tip = tipText_.isEmpty() ? QRect() : QRect(kTipDX, kTipDY, tipWidth_, kTipHeight);
    QRect all = card.united(tip);
    if(all.isEmpty()) all = QRect(0, 0, 1, 1);
    origin_ = -all.topLeft();
    resize(all.size());
    // shape: both rectangles with trimmed corners (3 px cards, 4 px tip)
    const auto rounded = [](const QRect& r, int c) {
        QRegion g(r);
        for(int i = 0; i < c; ++i) {
            const int w = c - i;   // cut a quarter-ish disc: 3,2,1 px rows at each corner
            g -= QRegion(QRect(r.left(), r.top() + i, w - (i ? 1 : 0), 1));
            g -= QRegion(QRect(r.right() - (w - (i ? 1 : 0)) + 1, r.top() + i, w - (i ? 1 : 0), 1));
            g -= QRegion(QRect(r.left(), r.bottom() - i, w - (i ? 1 : 0), 1));
            g -= QRegion(QRect(r.right() - (w - (i ? 1 : 0)) + 1, r.bottom() - i, w - (i ? 1 : 0), 1));
        }
        return g;
    };
    QRegion shape;
    if(hasCard_) {
        shape += rounded(cardRect(), 3);
        // The card lies over the pointer (it ends 8 px below it). The window takes no input (setVisible), so an XDND source looks through it;
        // the pointer pixel (and one around it, hidden by the cursor arrow) is left out of the shape too, for whatever looks at the bounding
        // shape only (docs/fidelity/drag-drop.md).
        shape -= QRegion(QRect(origin_ - QPoint(1, 1), QSize(3, 3)));
    }
    if(!tip.isEmpty()) shape += rounded(tipRect(), 4);
    if(shape.isEmpty()) shape = QRegion(QRect(0, 0, 1, 1));
    setMask(shape);
    if(!pointerNow.isNull()) moveToPointer(pointerNow);
}

void DragOverlay::moveToPointer(const QPoint& g) { move(g - origin_); }

// Qt 6.8 loses Qt::WindowTransparentForInput when it re-creates the native window while showing it for the first time (the new X window keeps
// the whole rectangle as input). The card follows the pointer with a delay, so while the pointer moved it was the window under it: the drag
// left the real target for our own card, and a button released right after a movement dropped on nothing. An empty input region, set again at
// every show (after the base call, which may re-create the window), makes the XDND source look through it.
void DragOverlay::setVisible(bool visible) {
    QWidget::setVisible(visible);
    if(visible) ExplorerWindowShape::setInputRect(this, QRect());
}

void DragOverlay::paintEvent(QPaintEvent*) {
    QPainter p(this);
    paintInto(p);
}

QPixmap DragOverlay::renderForTest(qreal dpr) const {
    QPixmap pm(size() * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(QColor(0x19, 0x19, 0x19));
    QPainter p(&pm);
    paintInto(p);
    return pm;
}

void DragOverlay::paintInto(QPainter& p) const {
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRect card = cardRect();
    if(!card.isEmpty()) {
        // white in both themes (measured); 1 px outline: #585858 on a light desktop (measured), a dark #2b2b2b one on a dark desktop (INFERRED from a
        // graded #131313 > #202020 > #2b2b2b edge)
        p.setPen(QPen(cardBorder(), 1));
        p.setBrush(Qt::white);
        p.drawRoundedRect(QRectF(card).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
        const QRect inner = card.adjusted(8, 8, -8, -8);
        if(count_ <= 1) {
            if(!icon_.isNull()) {
                const qreal dpr = devicePixelRatioF();
                const QPixmap pm = icon_.pixmap(QSize(84, 84), dpr);
                const QSizeF sz = pm.deviceIndependentSize();
                p.drawPixmap(QPointF(card.center().x() + 0.5 - sz.width() / 2, card.center().y() + 0.5 - sz.height() / 2), pm);
            }
        } else {
            // three sheets one behind the other (measured: a stack of pages), the count on a blue square in the middle of the card
            const QColor edge(0xc8, 0xc8, 0xc8), paper(0xfa, 0xfa, 0xfa);
            for(int i = 2; i >= 0; --i) {
                const QRectF sheet(inner.left() + 8 - i * 4, inner.top() + 2 + i * 2, inner.width() - 22, inner.height() - 10);
                p.setPen(QPen(edge, 1)); p.setBrush(paper);
                p.drawRoundedRect(sheet.adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
            }
            const QString digits = QString::number(std::min(count_, 999));
            QFont f = font(); f.setPixelSize(11); f.setBold(true);
            const int w = std::max(kBadgeSize, QFontMetrics(f).horizontalAdvance(digits) + 6);
            const QRect badge(card.left() + 42 + (kBadgeSize - w) / 2, card.top() + 42, w, kBadgeSize);
            p.setPen(Qt::NoPen); p.setBrush(cardBadge());
            p.drawRect(badge);
            p.setPen(Qt::white); p.setFont(f);
            p.drawText(badge, Qt::AlignCenter, digits);
        }
    }
    const QRect tip = tipRect();
    if(!tip.isEmpty()) {
        p.setPen(QPen(tipBorder(), 1));
        p.setBrush(tipBackground());
        p.drawRoundedRect(QRectF(tip).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
        // glyph: 12 px box, 3 px from the border (+, ->, up-right arrow)
        const QPointF c(tip.left() + 3 + 6.0, tip.top() + 10.0);
        p.setPen(QPen(tipInk(), 1.1, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(Qt::NoBrush);
        switch(tipAction_) {
        case Qt::CopyAction: p.drawLine(QPointF(c.x() - 5.5, c.y()), QPointF(c.x() + 5.5, c.y())); p.drawLine(QPointF(c.x(), c.y() - 5.5), QPointF(c.x(), c.y() + 5.5)); break;
        case Qt::MoveAction:
            p.drawLine(QPointF(c.x() - 6, c.y()), QPointF(c.x() + 5.5, c.y()));
            p.drawLine(QPointF(c.x() + 5.5, c.y()), QPointF(c.x() + 1, c.y() - 4.5)); p.drawLine(QPointF(c.x() + 5.5, c.y()), QPointF(c.x() + 1, c.y() + 4.5)); break;
        case Qt::LinkAction:
            p.drawLine(QPointF(c.x() - 5, c.y() + 5), QPointF(c.x() + 4.5, c.y() - 4.5));
            p.drawLine(QPointF(c.x() + 4.5, c.y() - 4.5), QPointF(c.x() - 1, c.y() - 4.5)); p.drawLine(QPointF(c.x() + 4.5, c.y() - 4.5), QPointF(c.x() + 4.5, c.y() + 1)); break;
        default: break;
        }
        QFont f = font(); f.setPixelSize(12);
        p.setFont(f); p.setPen(tipInk());
        p.drawText(QRect(tip.left() + 20, tip.top(), tip.width() - 20 - 4, tip.height()), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, tipText_);
    }
}

// ============================ Session ============================
Session& Session::instance() { static Session* s = new Session(qApp); return *s; }

QPixmap Session::arrowCursor(qreal dpr) {
    // the plain arrow: during a drag Explorer keeps it (the action sign lives in the tip label); white fill, 1 px black edge, hot spot (0,0)
    QPixmap pm(QSize(16, 24) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    path.moveTo(0.5, 0.5); path.lineTo(0.5, 16.5); path.lineTo(4.2, 13.2); path.lineTo(6.8, 19.5); path.lineTo(9.2, 18.5); path.lineTo(6.6, 12.4); path.lineTo(11.5, 12.4); path.closeSubpath();
    p.setPen(QPen(Qt::black, 1)); p.setBrush(Qt::white);
    p.drawPath(path);
    return pm;
}

void Session::watchChild(QObject* child, QAbstractItemView* view) {
    if(!child || !view) return;
    QPointer<QObject> c(child);
    QPointer<QAbstractItemView> v(view);
    // delivered from inside the QObject constructor of the QDrag: wait one turn of the (nested) event loop, when the drag is complete
    QMetaObject::invokeMethod(this, [this, c, v] {
        if(auto* d = qobject_cast<QDrag*>(c.data())) begin(d, v);
    }, Qt::QueuedConnection);
}

void Session::ensureOverlay() {
    if(!overlay_) overlay_ = new DragOverlay();
    if(!timer_) { timer_ = new QTimer(this); timer_->setInterval(16); connect(timer_, &QTimer::timeout, this, &Session::tick); }
}

void Session::begin(QDrag* drag, QAbstractItemView* view) {
    if(!drag || !view) return;
    (void)CrumbIO::realPlaceOfCached(QByteArray("/"));   // a mount table older than 2 s is read again NOW (off the GUI thread): the first move/copy decision of this drag then has it
    ensureOverlay();
    drag_ = drag;
    ownDrag_ = true;
    int count = 0; QIcon icon;
    if(auto* sm = view->selectionModel()) {
        const QModelIndexList rows = sm->selectedRows();
        count = int(rows.size());
        const QModelIndex first = !rows.isEmpty() ? rows.first() : (sm->selectedIndexes().isEmpty() ? QModelIndex() : sm->selectedIndexes().first());
        if(first.isValid() && view->model()) icon = view->model()->data(first.siblingAtColumn(0), Qt::DecorationRole).value<QIcon>();
        if(count == 0 && first.isValid()) count = 1;
    }
    if(count == 0) count = 1;
    overlay_->setCard(icon, count);
    overlay_->setTip(Qt::IgnoreAction, QString());
    overlay_->moveToPointer(QCursor::pos());
    overlay_->show();
    // the arrow stays an arrow whatever the action (Explorer); "ignore" keeps the system's "not allowed" cursor
    const QPixmap arrow = arrowCursor(view->devicePixelRatioF());
    for(auto a : {Qt::MoveAction, Qt::CopyAction, Qt::LinkAction}) drag->setDragCursor(arrow, a);
    // Qt's own drag image (the translucent selection) is replaced by the card: make its window invisible (it is shaped by a mask)
    qtIconWindow_.clear();
    const auto windows = QGuiApplication::allWindows();
    for(QWindow* w : windows) {
        if(w->metaObject() && QByteArrayView(w->metaObject()->className()) == "QShapedPixmapWindow") {
            w->setMask(QRegion(0, 0, 1, 1));
            qtIconWindow_ = w;
        }
    }
    connect(drag, &QObject::destroyed, this, &Session::end, Qt::UniqueConnection);
    timer_->start();
}

void Session::tick() {
    if(!overlay_) { if(timer_) timer_->stop(); return; }
    overlay_->moveToPointer(QCursor::pos());
    if(ownDrag_ && !forceWindows_) {
        // the drag is over when Qt's icon window goes away (drop / Esc / released outside): the card vanishes at once, no flight back
        if(qtIconWindow_ ? !qtIconWindow_->isVisible() : !drag_) end();
    }
}

void Session::end() {
    if(timer_) timer_->stop();
    ownDrag_ = false;
    drag_.clear();
    qtIconWindow_.clear();
    if(overlay_) { overlay_->hide(); overlay_->setCard(QIcon(), 0); overlay_->setTip(Qt::IgnoreAction, QString()); }
    Q_EMIT ended();
}

void Session::showTip(Qt::DropAction action, const QString& name) {
    ensureOverlay();
    overlay_->setTip(action, name);
    if(!overlay_->isVisible() && !overlay_->tipLabel().isEmpty()) { overlay_->moveToPointer(QCursor::pos()); overlay_->show(); if(timer_ && !ownDrag_) timer_->start(); }
}

void Session::hideTip() {
    if(!overlay_) return;
    overlay_->setTip(Qt::IgnoreAction, QString());
    if(!ownDrag_) { overlay_->hide(); if(timer_) timer_->stop(); }
}

void Session::dropped() {
    if(overlay_) overlay_->hide();   // the card and the label go away in the same frame as the drop
    if(timer_ && !ownDrag_) timer_->stop();
}

// ============================ HoverDwell / AutoScroller ============================
HoverDwell::HoverDwell(QObject* parent) : QObject(parent) {
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, [this] { const quint64 k = key_; if(k) Q_EMIT activated(k); });
}
void HoverDwell::pointerOver(quint64 key) {
    if(key == key_ && timer_.isActive()) return;
    if(key == key_ && key != 0 && !timer_.isActive()) return;   // already fired for this key: once per visit
    key_ = key;
    timer_.stop();
    if(key) timer_.start(delayOverride_ > 0 ? delayOverride_ : kSpringDelayMs);
}
void HoverDwell::cancel() { key_ = 0; timer_.stop(); }

AutoScroller::AutoScroller(QAbstractScrollArea* area, QObject* parent) : QObject(parent), area_(area) {
    timer_.setSingleShot(false);
    connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
}
int AutoScroller::rowStep() const {
    if(auto* v = qobject_cast<QAbstractItemView*>(area_.data())) {
        if(v->model() && v->model()->rowCount() > 0) { const QModelIndex i = v->indexAt(QPoint(4, 4)); if(i.isValid()) return std::max(16, v->visualRect(i).height()); }
    }
    return 28;
}
void AutoScroller::pointerMoved(const QPoint& pos) {
    if(!area_) return;
    const QRect vp = area_->viewport()->rect();
    int d = 0;
    if(area_->verticalScrollBar() && area_->verticalScrollBar()->maximum() > area_->verticalScrollBar()->minimum()) {
        if(pos.y() >= vp.bottom() - kScrollZonePx + 1) d = 1;
        else if(pos.y() < vp.top() + kScrollZonePx) d = -1;
    }
    if(d == dir_) return;
    dir_ = d;
    timer_.stop();
    if(!d) return;
    timer_.setInterval(stepOverride_ > 0 ? stepOverride_ : kScrollStepMs);
    QTimer::singleShot(firstOverride_ > 0 ? firstOverride_ : kScrollFirstMs, this, [this, d] { if(dir_ == d) { tick(); timer_.start(); } });
}
void AutoScroller::tick() {
    if(!area_ || !dir_) return;
    QScrollBar* sb = area_->verticalScrollBar();
    if(!sb) return;
    sb->setValue(sb->value() + dir_ * rowStep());
}
void AutoScroller::stop() { dir_ = 0; timer_.stop(); }

}  // namespace ExplorerDnd
}  // namespace PCManFM
