// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Original window chrome; icons are the MIT-licensed Fluent UI System Icons (icons/fluent/NOTICE), no Windows assets.
#include "mainwindow.h"
#include "application.h"
#include "tabpage.h"
#include "explorerappicon.h"
#include "explorericons.h"
#include "explorerfolderoptions.h"
#include "explorerpopupmotion.h"
#include "exploreranimation.h"
#include "explorerchrome.h"
#include "explorercontextmenu.h"
#include "explorerbreadcrumb.h"
#include "explorertransient.h"
#include "exploreraddressicon.h"
#include "explorertokens.h"
#include "explorerwindowshape.h"
#include "explorercomputerpage.h"
#include "explorerejecttarget.h"
#include "explorernewmenu.h"
#include <QPointer>
#include <memory>
#include <algorithm>
#include <QFontDatabase>
#include <QApplication>
#include <QCoreApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include "explorerstyle_nav.h"
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTreeView>
#include <QToolBar>
#include <QToolButton>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QStyleOptionToolButton>
#include <QIconEngine>
#include <QWindow>
#include <QComboBox>
#include <QLineEdit>
#include <QMenuBar>
#include <QSignalBlocker>
#include <QShortcut>
#include <QStyleHints>
#include <QGuiApplication>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/utilities.h>
#include <QMimeData>
#include <libfm-qt6/core/bookmarks.h>
#include <QMenu>
#include <QWidgetAction>
#include <QScreen>
#include <QCursor>
#include <QTimer>
#include <QKeyEvent>
#include <QKeySequence>
#include <QtMath>
#include <QScrollArea>
#include <QScrollBar>
#include <climits>
#include <QPointer>
#include "explorerhomefilter.h"
#include "explorercommandbarmodel.h"
#include "explorerimageactions.h"
#include "explorerfileprompts.h"
#include "explorercomputerpage.h"
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/folder.h>
#include <functional>
#include <QScopedValueRollback>
#include "explorerhomepage.h"
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

namespace PCManFM {
namespace {
// The "Opções" gear of the "···" menu is art supplied by the project owner (icons/clean/source/icone-engrenagem.svg, shipped as
// icons/clean/svg/settings[.dark].svg with the viewBox cropped to the ink box; docs/fidelity/icon-themes.md): it is not painted by hand here, the very
// SVG of the Windows theme's redrawn layer is rendered by QSvgRenderer into the box, in device pixels (the painter's transform carries the DPR), so
// Fluent and Windows show the same pixels. The command-bar -15 % scale does not apply (menu glyph).
void paintOptionsGear(QPainter* p, const QRect& rect, QIcon::Mode mode) {
    static QSvgRenderer light, dark;
    QSvgRenderer& renderer = ExplorerAnimation::darkMode() ? dark : light;
    if(!renderer.isValid()) renderer.load(ExplorerIcons::redrawnArtPath(QStringLiteral("settings"), ExplorerAnimation::darkMode()));
    if(!renderer.isValid()) return;
    p->save(); p->setRenderHint(QPainter::Antialiasing);
    if(mode == QIcon::Disabled) p->setOpacity(0.36);
    renderer.render(p, QRectF(rect));
    p->restore();
}
class LineIcon : public QIconEngine {
public:
    explicit LineIcon(QString name) : name_(std::move(name)) {}
    QIconEngine* clone() const override { return new LineIcon(name_); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap image(size); image.fill(Qt::transparent);
        QPainter painter(&image); paint(&painter, QRect(QPoint(), size), mode, state);
        return image;
    }
    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State) override {
        if(name_ == QLatin1String("more-options")) { paintOptionsGear(p, rect, mode); return; }
        p->save(); p->setRenderHint(QPainter::Antialiasing);
        p->translate(rect.x(), rect.y()); p->scale(rect.width()/24.0,rect.height()/24.0);
        const QColor ink = mode == QIcon::Disabled ? QColor(160,160,160) : (ExplorerAnimation::darkMode() ? QColor(235,235,235) : QColor(45,45,45));
        p->setPen(QPen(ink,1.35,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin)); p->setBrush(Qt::NoBrush);
        auto line = [p](qreal a,qreal b,qreal c,qreal d) { p->drawLine(QPointF(a,b),QPointF(c,d)); };
        if(name_ == QLatin1String("back") || name_ == QLatin1String("forward")) {
            if(name_ == QLatin1String("forward")) { p->translate(24,0); p->scale(-1,1); }
            line(5,12,19,12); line(5,12,11,6); line(5,12,11,18);
        } else if(name_ == QLatin1String("up")) {
            line(12,5,12,19); line(12,5,6,11); line(12,5,18,11);
        } else if(name_ == QLatin1String("refresh")) {
            p->drawArc(QRectF(5,5,14,14),40*16,300*16); line(19,4,19,9); line(19,9,14,9);
        } else if(name_ == QLatin1String("plus")) {
            line(12,5,12,19); line(5,12,19,12);
        } else if(name_ == QLatin1String("cut")) {
            p->drawEllipse(QRectF(4,14,5,5)); p->drawEllipse(QRectF(15,14,5,5)); line(8,15,17,4); line(16,15,7,4);
        } else if(name_ == QLatin1String("copy")) {
            if(mode != QIcon::Disabled) p->setPen(QPen(QColor(0,103,192),1.35));
            p->drawRoundedRect(QRectF(8,4,11,13),1.5,1.5);
            QPainterPath path; path.moveTo(5,8); path.lineTo(5,19); path.lineTo(15,19); p->drawPath(path);
        } else if(name_ == QLatin1String("paste")) {
            p->drawRoundedRect(QRectF(6,6,12,14),1.5,1.5); p->drawRoundedRect(QRectF(9,3,6,5),1,1);
        } else if(name_ == QLatin1String("rename")) {
            p->drawRoundedRect(QRectF(3,7,18,11),1.5,1.5);
            if(mode != QIcon::Disabled) p->setPen(QPen(QColor(0,103,192),1.35));
            line(14,4,14,21); line(12,4,16,4); line(12,21,16,21); line(6,12,10,12);
        } else if(name_ == QLatin1String("delete")) {
            if(mode != QIcon::Disabled) p->setPen(QPen(QColor(190,43,43),1.35));
            line(4,7,20,7); line(9,4,15,4); line(6,7,7,20); line(7,20,17,20); line(17,20,18,7); line(10,10,10,17); line(14,10,14,17);
        } else if(name_ == QLatin1String("sort")) {
            line(7,4,7,20); line(4,17,7,20); line(7,20,10,17); line(13,6,20,6); line(13,12,18,12); line(13,18,16,18);
        } else if(name_ == QLatin1String("view")) {
            p->drawRoundedRect(QRectF(3,5,18,14),1,1); line(3,10,21,10); line(9,10,9,19); line(15,10,15,19);
        } else if(name_ == QLatin1String("more")) {
            p->setBrush(ink); p->setPen(Qt::NoPen);
            for(int x : {5,12,19}) p->drawEllipse(QPointF(x,12),1.2,1.2);
        } else if(name_.startsWith(QLatin1String("more-"))) {
            const QColor accent = mode == QIcon::Disabled ? ink : QColor(QLatin1String(ExplorerTokens::chrome(ExplorerAnimation::darkMode()).iconAccent));

            if(name_ == QLatin1String("more-archive")) {
                p->drawRoundedRect(QRectF(2, 6, 20, 14), 2, 2);
                line(3, 5, 9, 5); line(9, 5, 11, 7);
                p->setPen(QPen(accent, 1.5));
                for(int y : {8, 11, 14, 17}) line(15, y, 17, y);
            } else if(name_ == QLatin1String("more-pin")) {
                p->translate(12,12); p->rotate(42);
                p->setPen(QPen(accent,1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                p->drawPolygon(QPolygonF(QList<QPointF>{{-5,-10},{5,-10},{3,-7},{3,-2},{6,2},{-6,2},{-3,-2},{-3,-7}}));
                line(0, 2, 0, 11);
            } else if(name_ == QLatin1String("more-path")) {
                p->drawRoundedRect(QRectF(2, 5, 20, 14), 2, 2);
                p->setPen(QPen(accent, 1.5));
                line(5,9,8,15); line(10,9,13,15); line(15,9,18,15);
            } else if(name_ == QLatin1String("more-properties")) {
                QPainterPath wrench; wrench.moveTo(21, 3); wrench.lineTo(17, 7); wrench.lineTo(14, 7); wrench.lineTo(14, 4); wrench.lineTo(18, 0.8);
                wrench.cubicTo(12, 0.5, 10, 4, 10, 9); wrench.lineTo(2.5, 17.5);
                wrench.cubicTo(0, 20.5, 3.5, 24, 6.5, 21); wrench.lineTo(15, 12.5);
                wrench.cubicTo(20.5, 13, 24, 8.5, 21, 3); p->drawPath(wrench);
            } else {
                const bool clear = name_ == QLatin1String("more-clear");
                if(!clear) {
                    p->setPen(QPen(ink, 1, Qt::DashLine)); p->drawRoundedRect(QRectF(1,1,22,22),2,2);
                }
                p->setPen(QPen(ink,1.25));
                for(int i = 0; i < 4; ++i) {
                    p->setBrush(!clear && (name_ == QLatin1String("more-all") || i == 1 || i == 2) ? QBrush(accent) : QBrush(Qt::NoBrush));
                    p->drawRoundedRect(QRectF(4 + 9 * (i % 2), 4 + 9 * (i / 2), 6, 6),1,1);
                }
            }
        } else if(name_ == QLatin1String("search")) {
            p->drawEllipse(QRectF(4,4,11,11)); line(14,14,20,20);
        } else if(name_ == QLatin1String("folder")) {
            p->setPen(Qt::NoPen); p->setBrush(mode == QIcon::Disabled ? QColor(180,180,180) : QColor(241,170,38));
            QPainterPath back; back.moveTo(2,6); back.quadTo(2,4,4,4); back.lineTo(10,4); back.lineTo(12,7); back.lineTo(20,7); back.quadTo(22,7,22,9); back.lineTo(22,19); back.lineTo(2,19); back.closeSubpath(); p->drawPath(back);
            p->setBrush(mode == QIcon::Disabled ? QColor(200,200,200) : QColor(255,207,82)); p->drawRoundedRect(QRectF(2,9,20,11),2,2);
        }
        p->restore();
    }
private:
    QString name_;
};
// Command-bar glyph tinted with the accent while enabled (A11: cut/copy/rename/share/new are blue in Windows; the
// Fluent set has no two-tone glyphs, so the whole glyph is tinted - an approximation, not the two-tone original).
class AccentIcon : public QIconEngine {
public:
    explicit AccentIcon(QString name, QString colour = QString()) : name_(std::move(name)), colour_(std::move(colour)) {}
    QIconEngine* clone() const override { return new AccentIcon(name_, colour_); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap px = ExplorerIcons::icon(name_).pixmap(size, mode, state);
        if(mode == QIcon::Disabled || px.isNull()) return px;
        QPainter q(&px); q.setCompositionMode(QPainter::CompositionMode_SourceIn);
        q.fillRect(px.rect(), colour_.isEmpty() ? QColor(QLatin1String(ExplorerTokens::chrome(ExplorerAnimation::darkMode()).iconAccent)) : QColor(colour_));
        return px;
    }
    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const QPixmap px = pixmap(rect.size() * (p->device() ? p->device()->devicePixelRatio() : 1.0), mode, state);
        p->drawPixmap(rect, px);
    }
private:
    QString name_, colour_;   // colour_: a fixed tint (the modern context menu's measured accent) instead of the command bar's
};
// The clean chevron-down keeps 4.6x2.3 units of ink in a 16-unit box; drawn this much larger it reads as the 5-7 px Windows chevron.
// Wave 19: the "Menu avançado" button moved to the top-left of the title strip (Chrome-style, ExplorerTokens::kTabMenu*), so the search field has its measured
// 253 px back (wave 11 had taken 40 + 8 from it for the button that used to sit on the right of the search field).
constexpr int kRowGap = 8;
constexpr int kSearchWidth = 253;
constexpr qreal kCleanChevronScale = 1.5;   // design box 16 -> 24; the 20 px icon of the advanced button is drawn at 24/20 so it matches the QSS indicator
// The seam between a legacy painter/icon and the clean artwork: the clean SVG is used only while the clean set is active AND `cleanName`
// has clean art, decided at every use (a QIcon built once follows a live Clean <-> Fluent switch); otherwise the legacy icon answers
// exactly as before. The clean icon is the icon engine of ExplorerIcons (sizes, DPR, dark variant, Disabled fade).
class SeamIcon final : public QIconEngine {
public:
    // `cleanScale` > 1 draws the clean art that much larger around the same centre inside the requested box (glyphs whose ink is a small part of
    // their 16-unit design box, like the dropdown chevron); the legacy icon is never scaled.
    SeamIcon(QString cleanName, QIcon legacy, qreal cleanScale = 1.0) : cleanName_(std::move(cleanName)), legacy_(std::move(legacy)), scale_(cleanScale) {}
    QIconEngine* clone() const override { return new SeamIcon(cleanName_, legacy_, scale_); }
    QString key() const override { return QStringLiteral("explorer-seam"); }
    QString iconName() override { return {}; }
    bool isNull() override { return false; }
    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return current().actualSize(size, mode, state); }
    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override { return current().availableSizes(mode, state); }
    // Qt calls pixmap() for a 1x request and scaledPixmap() for others; both answer through render(). pixmap() takes a device-pixel box, which
    // QIcon::pixmap(size, mode, state) would resolve against the application DPR itself, so ask for 1x explicitly.
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return render(size, 1.0, mode, state); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
        return render(QSizeF(size / scale).toSize(), scale, mode, state);   // device-pixel size before Qt 6.8
#else
        return render(size, scale, mode, state);
#endif
    }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        QRect target = rect;
        if(scale_ != 1.0 && ExplorerIcons::hasRedrawnArt(cleanName_)) {
            const QSize grown(qRound(rect.width() * scale_), qRound(rect.height() * scale_));
            target = QRect(rect.center() - QPoint(grown.width() / 2, grown.height() / 2), grown);
        }
        current().paint(painter, target, Qt::AlignCenter, mode, state);
    }
private:
    // `size` is logical; the result is size x dpr device pixels. A clean glyph with cleanScale > 1 is drawn that much larger and cut from the centre.
    QPixmap render(const QSize& size, qreal dpr, QIcon::Mode mode, QIcon::State state) {
        const bool enlarge = scale_ != 1.0 && ExplorerIcons::hasRedrawnArt(cleanName_);
        if(!enlarge) return current().pixmap(size, dpr, mode, state);
        const QPixmap big = current().pixmap(QSize(qRound(size.width() * scale_), qRound(size.height() * scale_)), dpr, mode, state);
        const QSize box(qRound(size.width() * dpr), qRound(size.height() * dpr));
        QPixmap out = big.copy(QRect(QPoint((big.width() - box.width()) / 2, (big.height() - box.height()) / 2), box));
        out.setDevicePixelRatio(dpr);
        return out;
    }
    QIcon current() {
        if(!ExplorerIcons::hasRedrawnArt(cleanName_)) return legacy_;
        if(clean_.isNull()) clean_ = ExplorerIcons::icon(cleanName_);   // the engine itself follows the set/scheme afterwards
        return clean_;
    }
    QString cleanName_;
    QIcon legacy_;
    qreal scale_;
    QIcon clean_;
};
QIcon seamIcon(const char* cleanName, const QIcon& legacy, qreal cleanScale = 1.0) { return QIcon(new SeamIcon(QString::fromLatin1(cleanName), legacy, cleanScale)); }
// Wave 19: the command-bar glyph at ExplorerTokens::kCommandGlyphScale of its icon box (user: -15 %), same centre. Whatever the source engine is (the three
// layers of the Windows theme or Fluent, SeamIcon/AccentIcon/CommandIcon painters) it is drawn into an offscreen image of the box in DEVICE pixels, the glyph
// snapped to a whole number of device pixels (rounded, centre kept to the device pixel), and that image is copied 1:1 to the button: the size is crisp at 1x, 1.5x
// and 2x. Only the command-bar buttons use it (the same QActions feed menus, whose icons keep their size). Tests may override the scale through the
// application property "explorerCommandGlyphScale" (1.0 = the old size) to measure the 0.85 ratio against the same glyph.
class ScaledGlyphIcon final : public QIconEngine {
public:
    explicit ScaledGlyphIcon(QIcon source) : source_(std::move(source)) {}
    QIconEngine* clone() const override { return new ScaledGlyphIcon(source_); }
    QString key() const override { return QStringLiteral("explorer-glyph-scale"); }
    QString iconName() override { return {}; }
    bool isNull() override { return source_.isNull(); }
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }
    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override { return source_.availableSizes(mode, state); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return QPixmap::fromImage(render(size, mode, state)); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
        QPixmap out = QPixmap::fromImage(render(size, mode, state));   // device-pixel size before Qt 6.8
#else
        QPixmap out = QPixmap::fromImage(render(QSize(qRound(size.width() * scale), qRound(size.height() * scale)), mode, state));
#endif
        out.setDevicePixelRatio(scale);
        return out;
    }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        const QSize box(qRound(rect.width() * dpr), qRound(rect.height() * dpr));
        painter->drawImage(QRectF(rect.topLeft(), QSizeF(box.width() / dpr, box.height() / dpr)), render(box, mode, state));
    }
    static qreal scale() {
        const QVariant override = qApp->property("explorerCommandGlyphScale");
        return override.isValid() ? override.toReal() : ExplorerTokens::kCommandGlyphScale;
    }
private:
    // `box` in device pixels; the glyph is round(box * scale) device pixels wide/high, centred (floor on odd differences).
    QImage render(const QSize& box, QIcon::Mode mode, QIcon::State state) const {
        QImage image(box, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        if(box.isEmpty()) return image;
        const QSize glyph(qMax(1, qRound(box.width() * scale())), qMax(1, qRound(box.height() * scale())));
        QPainter q(&image);
        q.setRenderHint(QPainter::SmoothPixmapTransform);
        source_.paint(&q, QRect(QPoint((box.width() - glyph.width()) / 2, (box.height() - glyph.height()) / 2), glyph), Qt::AlignCenter, mode, state);
        return image;
    }
    QIcon source_;
};
QIcon commandGlyph(const QIcon& source) { return QIcon(new ScaledGlyphIcon(source)); }
// Wave 19 (B): the glyph of "···" (Ver mais): three dots drawn to the Windows measure (ExplorerTokens::kMoreDot*), at their final size - the -15 % of the other command-bar
// glyphs (kCommandGlyphScale) is NOT applied to it, the dots are the measured ones. When the user's downloaded Windows art has a "more" icon that art is shown (scaled like
// the other command glyphs). Painted in logical px, antialiased (the Windows dots sit on fractional positions too).
class MoreDotsIcon final : public QIconEngine {
public:
    QIconEngine* clone() const override { return new MoreDotsIcon; }
    QString key() const override { return QStringLiteral("explorer-more-dots"); }
    QString iconName() override { return {}; }
    bool isNull() override { return false; }
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap out(size); out.fill(Qt::transparent);
        QPainter p(&out); paint(&p, QRect(QPoint(), size), mode, state);
        return out;
    }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
        QPixmap out(size);   // device-pixel size before Qt 6.8
#else
        QPixmap out(QSize(qRound(size.width() * scale), qRound(size.height() * scale)));
#endif
        out.fill(Qt::transparent); out.setDevicePixelRatio(scale);
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing);
        draw(&p, QRectF(QPointF(), QSizeF(out.width() / scale, out.height() / scale)), mode);
        return out;
    }
    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        if(ExplorerIcons::hasWindowsArt(QStringLiteral("more"))) { commandGlyph(ExplorerIcons::icon(QStringLiteral("more"))).paint(p, rect, Qt::AlignCenter, mode, state); return; }
        p->save(); p->setRenderHint(QPainter::Antialiasing);
        draw(p, QRectF(rect), mode);
        p->restore();
    }
private:
    static void draw(QPainter* p, const QRectF& box, QIcon::Mode mode) {
        QColor ink(QLatin1String(ExplorerTokens::morePlate(ExplorerAnimation::darkMode()).dots));
        if(mode == QIcon::Disabled) ink = QColor(QLatin1String(ExplorerTokens::chrome(ExplorerAnimation::darkMode()).textDisabled));
        p->setPen(Qt::NoPen); p->setBrush(ink);
        const QPointF c = box.center() + QPointF(0, ExplorerTokens::kMoreDotsBelowCentre);
        for(const int i : {-1, 0, 1}) p->drawEllipse(QPointF(c.x() + i * ExplorerTokens::kMoreDotPitch, c.y()), ExplorerTokens::kMoreDotDiameter / 2, ExplorerTokens::kMoreDotDiameter / 2);
    }
};
// The icon of a command-bar button that follows an action: the ACTION keeps the full-size icon (menus show it), the button shows the scaled one, again after every
// change of the action (QToolButton copies the action's icon first on ActionChanged, `changed` is emitted after that).
void scaleCommandGlyph(QToolButton* button, QAction* action) {
    if(!button || !action) return;
    // The scaled QIcon is kept while the action's icon is the same object (cacheKey): the button's icon is not replaced by every enable/disable/text change.
    struct State { qint64 sourceKey = 0; QIcon scaled; };
    auto state = std::make_shared<State>();
    const auto apply = [button, action, state] {
        const QIcon source = action->icon();
        if(state->sourceKey != source.cacheKey() || state->scaled.isNull()) { state->sourceKey = source.cacheKey(); state->scaled = commandGlyph(source); }
        button->setIcon(state->scaled);
    };
    apply();
    QObject::connect(action, &QAction::changed, button, apply);
}
QIcon accentIcon(const char* name, const char* tint = nullptr) {
    const QString id = QString::fromLatin1(name);
    // Clean: two-tone art as drawn (ink + accent, `.dark` twin). Fluent has no two-tone glyphs: the whole glyph is tinted (AccentIcon).
    return ExplorerIcons::icon(id).isNull() ? QIcon(new LineIcon(id)) : seamIcon(name, QIcon(new AccentIcon(id, tint ? QString::fromLatin1(tint) : QString())));
}
QIcon icon(const char* name) {
    const QString id = QString::fromLatin1(name);
    const QIcon svg = ExplorerIcons::icon(id);
    return svg.isNull() ? QIcon(new LineIcon(id)) : svg;
}
// "Mais" menu rows: the real D6 name while the clean set has art for it, otherwise the glyph of the old id (a LineIcon painter, or the
// Fluent icon for `favorites`) exactly as before.
QIcon moreIcon(const char* cleanName, const char* legacyName) { return seamIcon(cleanName, icon(legacyName)); }

// The search field's trailing pair: the magnifier (always `search`) and the way to clear it. The clean set draws the clear button itself
// (a `search-clear` action that is only visible while there is text, same effect as the native button: clear() empties the field and
// textChanged applies the empty local filter); Fluent keeps QLineEdit's native clear button. Idempotent, so a live set switch can call it
// again. Qt lays trailing side widgets out in insertion order, hence the magnifier is always re-added last (native order: clear, magnifier).
// textChanged is not the only way the text changes: MainWindow::updateExplorerSearch sets it with the signals blocked (so that restoring the
// page's filter does not re-apply it), which is how Esc, a tab switch and a folder change reach the field. Whoever sets the text that way
// calls this afterwards. No-op in the Fluent set (the native button follows the text by itself).
void syncSearchClearVisibility(QLineEdit* edit) {
    if(auto* clear = edit->findChild<QAction*>(QStringLiteral("explorerSearchClear"), Qt::FindDirectChildrenOnly))
        clear->setVisible(!edit->text().isEmpty());
}

void syncSearchActions(QLineEdit* edit) {
    const auto child = [edit](const char* name) { return edit->findChild<QAction*>(QString::fromLatin1(name), Qt::FindDirectChildrenOnly); };
    QAction* glyph = child("explorerSearchGlyph");
    if(!glyph) {
        glyph = new QAction(edit);
        glyph->setObjectName(QStringLiteral("explorerSearchGlyph"));
        glyph->setIcon(icon("search"));
    }
    QAction* clear = child("explorerSearchClear");
    const bool clean = ExplorerIcons::hasRedrawnArt(QStringLiteral("search-clear"));
    if(clear && !clean) { edit->removeAction(clear); delete clear; clear = nullptr; }
    if(clean && !clear) {
        clear = new QAction(edit);
        clear->setObjectName(QStringLiteral("explorerSearchClear"));
        clear->setIcon(icon("search-clear"));
        clear->setText(QObject::tr("Limpar"));
        clear->setToolTip(QObject::tr("Limpar filtro"));
        // Same effect as the native button (measured on Qt 6.8.3): clear() empties the field (one textChanged, which drops the local
        // filter) and, as a user edit, textEdited(QString()) is emitted once. Nothing happens on an empty field.
        QObject::connect(clear, &QAction::triggered, edit, [edit] {
            if(edit->text().isEmpty()) return;
            edit->clear();
            Q_EMIT edit->textEdited(QString());
        });
        QObject::connect(edit, &QLineEdit::textChanged, clear, [clear](const QString& text) { clear->setVisible(!text.isEmpty()); });
    }
    edit->removeAction(glyph);
    if(clean) {
        edit->setClearButtonEnabled(false);
        if(!edit->actions().contains(clear)) { clear->setVisible(true); edit->addAction(clear, QLineEdit::TrailingPosition); }
        clear->setVisible(!edit->text().isEmpty());   // after addAction: the side widget follows the action's changes
    } else {
        edit->setClearButtonEnabled(true);
    }
    edit->addAction(glyph, QLineEdit::TrailingPosition);
}

// Measured at 96 dpi: 10x1/10x10 logical px of ink in the existing 46x30 button.
// Paint only the vector here; QToolButton still handles its plate, focus and input.
class CaptionButton : public QToolButton {
public:
    enum Glyph { Minimize, Maximize, Close };
    CaptionButton(Glyph glyph, QWidget* parent) : QToolButton(parent), glyph_(glyph) {
        setFocusPolicy(Qt::TabFocus);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        QToolButton::paintEvent(event);
        QStyleOptionToolButton option;
        initStyleOption(&option);
        const bool dark = ExplorerAnimation::darkMode();
        const auto& colors = ExplorerTokens::chrome(dark);
        const bool onRed = glyph_ == Close && isEnabled()
            && (option.state & (QStyle::State_MouseOver | QStyle::State_Sunken));
        const QColor ink = onRed ? QColor(Qt::white)
            : QColor(QLatin1String(isEnabled() ? (dark ? colors.text : "#000000") : colors.textDisabled));
        QPainter p(this);
        // QToolButton's complex-control paint does not draw the QSS focus outline here.
        if(option.state.testFlag(QStyle::State_HasFocus)) {
            p.setPen(QColor(QLatin1String(colors.accent)));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRect(2, 2, width() - 5, height() - 5));
        }
        const int x = (width() - 10) / 2;
        const int y = (height() - 10) / 2 - 1;
        // Clean set: the D5 SVG (16 px box, ink 10x10 at 3..13) replaces the painter below; same plate, hit area and measured offsets.
        const QString art = glyph_ == Minimize ? QStringLiteral("minimize") : glyph_ == Close ? QStringLiteral("close")
                          : window()->isMaximized() ? QStringLiteral("restore") : QStringLiteral("maximize");
        if(ExplorerIcons::hasRedrawnArt(art)) {
            paintCleanGlyph(p, art, ink, QPointF((width() - 16) / 2 + (glyph_ == Minimize ? 1 : 0), (height() - 16) / 2 - 1));
            return;
        }
        if(glyph_ == Minimize) {
            p.fillRect(QRect(x + 1, y + 5, 10, 1), ink);
            return;
        }

        p.translate(x, y);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(ink, 1, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
        if(glyph_ == Close) {
            p.setClipRect(QRect(0, 0, 10, 10));
            p.setPen(QPen(ink, 1.15, Qt::SolidLine, Qt::SquareCap));
            p.drawLine(QPointF(0.5, 0.5), QPointF(9.5, 9.5));
            p.drawLine(QPointF(9.5, 0.5), QPointF(0.5, 9.5));
        } else if(window()->isMaximized()) {
            // Draw just the visible portion of the back square; no strokes through the front.
            QPainterPath back;
            back.moveTo(2.5, 2.5);
            back.lineTo(2.5, 0.5);
            back.lineTo(9.5, 0.5);
            back.lineTo(9.5, 7.5);
            back.lineTo(7.5, 7.5);
            p.drawPath(back);
            p.drawRect(QRectF(0.5, 2.5, 7, 7));
        } else {
            p.drawRoundedRect(QRectF(0.5, 0.5, 9, 9), 0.6, 0.6);
        }
    }

private:
    // Rasterised for this device (icon.paint into an image that carries the DPR, then recoloured: the glyph is monochrome),
    // and placed on a physical pixel so a fractional DPR does not blur the 1 px strokes.
    void paintCleanGlyph(QPainter& painter, const QString& art, const QColor& ink, const QPointF& origin) {
        const qreal dpr = painter.device()->devicePixelRatio();
        if(cleanArt_ != art) { cleanIcon_ = ExplorerIcons::icon(art); cleanArt_ = art; }
        QImage glyph(QSize(qRound(16 * dpr), qRound(16 * dpr)), QImage::Format_ARGB32_Premultiplied);
        glyph.setDevicePixelRatio(dpr);
        glyph.fill(Qt::transparent);
        {
            QPainter g(&glyph);
            cleanIcon_.paint(&g, QRect(0, 0, 16, 16), Qt::AlignCenter, QIcon::Normal);   // disabled = the disabled text colour, not the 36 % fade
            g.setCompositionMode(QPainter::CompositionMode_SourceIn);
            g.fillRect(QRect(0, 0, 16, 16), ink);
        }
        painter.drawImage(QPointF(qRound(origin.x() * dpr) / dpr, qRound(origin.y() * dpr) / dpr), glyph);
    }

    const Glyph glyph_;
    QIcon cleanIcon_;
    QString cleanArt_;
};

enum class CommandGlyph { New, Sort, View, Details, Restore, RotateLeft, RotateRight, Eject };

// Original vector drawings on the 20 logical px command grid. Keep the
// enabled and disabled artwork separate from Qt's generated icon tint.
class CommandIcon final : public QIconEngine {
public:
    explicit CommandIcon(CommandGlyph glyph) : glyph_(glyph) {}
    QIconEngine* clone() const override { return new CommandIcon(glyph_); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);
    }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        // Before 6.8 QIcon already passed physical pixels. Since 6.8 it
        // passes the logical size, so rasterize at physical size here.
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
        QPixmap px(size);
#else
        QPixmap px(size * scale);
#endif
        px.fill(Qt::transparent);
        {
            QPainter p(&px);
            paint(&p, px.rect(), mode, state);
        }
        px.setDevicePixelRatio(scale);
        return px;
    }
    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State) override {
        const bool dark = ExplorerAnimation::darkMode();
        const auto& palette = ExplorerTokens::chrome(dark);
        QColor ink(dark ? 211 : 85, dark ? 211 : 85, dark ? 211 : 85);
        QColor blue(QLatin1String(palette.iconAccent));
        if(mode == QIcon::Disabled) {
            ink = QColor(QLatin1String(palette.textDisabled));
            blue.setAlphaF(0.5);
        }

        p->save();
        p->translate(rect.topLeft());
        p->scale(rect.width() / 20.0, rect.height() / 20.0);
        // Centre the ink in the row; leave the label gap in the icon box.
        p->translate(glyph_ == CommandGlyph::Sort ? 0 : -1, -1);   // was -3: the button padding no longer pushes the glyph 2 px down (bars-alignment.md)
        p->setRenderHint(QPainter::Antialiasing);
        p->setBrush(Qt::NoBrush);
        const auto pen = [p](const QColor& color) { p->setPen(QPen(color, 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); };
        const auto line = [p](qreal x, qreal y, qreal x2, qreal y2) { p->drawLine(QPointF(x, y), QPointF(x2, y2)); };
        pen(ink);
        switch(glyph_) {
        case CommandGlyph::New:
            p->drawEllipse(QPointF(9.5, 10.5), 6.8, 6.8);
            pen(blue);
            line(9.5, 7.5, 9.5, 13.5);
            line(6.5, 10.5, 12.5, 10.5);
            break;
        case CommandGlyph::Sort: {
            QPainterPath up;
            up.moveTo(3.2, 9.35); up.lineTo(6.5, 5.6); up.lineTo(10.3, 9.35);
            p->drawPath(up);
            line(6.5, 5.65, 6.5, 16.35);
            pen(blue);
            QPainterPath down;
            down.moveTo(9.75, 12.65); down.lineTo(13.5, 16.35); down.lineTo(17.25, 12.65);
            p->drawPath(down);
            line(13.5, 5.65, 13.5, 16.35);
            break;
        }
        case CommandGlyph::View:
            for(int y : {6, 9, 12, 15}) p->fillRect(QRect(2, y, 16, 1), ink);
            break;
        case CommandGlyph::Restore: {   // wave 34: an arc that turns back, arrow head on its start (Restaurar...)
            QPainterPath arc;
            arc.moveTo(4.5, 9.5);
            arc.arcTo(QRectF(4.5, 5.0, 11.0, 9.0), 180, -250);
            p->drawPath(arc);
            line(4.5, 9.5, 4.5, 5.2);
            line(4.5, 9.5, 8.8, 9.5);
            break;
        }
        case CommandGlyph::RotateLeft:
        case CommandGlyph::RotateRight: {   // wave 34: three quarters of a circle with an arrow head; the right one is the mirror image
            if(glyph_ == CommandGlyph::RotateRight) { p->translate(20, 0); p->scale(-1, 1); }
            QPainterPath arc;
            arc.moveTo(4.2, 10.0);
            arc.arcTo(QRectF(4.2, 4.5, 11.0, 11.0), 180, -270);
            p->drawPath(arc);
            line(4.2, 10.0, 4.2, 5.9);
            line(4.2, 10.0, 8.3, 10.0);
            break;
        }
        case CommandGlyph::Eject: {   // wave 35: the triangle over its bar (own drawing; the clean set has the measured one, `eject`)
            pen(blue);
            QPainterPath up;
            up.moveTo(9.5, 3.8); up.lineTo(16.4, 10.4); up.lineTo(2.6, 10.4); up.closeSubpath();
            p->drawPath(up);
            line(2.6, 14.4, 16.4, 14.4);
            break;
        }
        case CommandGlyph::Details: {
            const QRectF outline(2.5, 5.5, 15, 11);
            p->save();
            p->setClipRect(QRect(0, 0, 11, 20));
            p->drawRoundedRect(outline, 2.2, 2.2);
            p->restore();
            p->setClipRect(QRect(11, 0, 9, 20));
            pen(blue);
            p->drawRoundedRect(outline, 2.2, 2.2);
            p->fillRect(QRect(11, 5, 1, 12), blue);
            for(int y : {9, 11, 13}) p->fillRect(QRect(13, y, 3, 1), blue);
            break;
        }
        }
        p->restore();
    }
private:
    CommandGlyph glyph_;
};

class CommandDivider final : public QWidget {
public:
    explicit CommandDivider(QWidget* parent) : QWidget(parent) {
        setFixedSize(5, 36);   // the 36 px height of the buttons: the 32 px line sits at +2, as the plates did before the bar moved (item 12)
    }
private:
    void paintEvent(QPaintEvent*) override {
        const bool dark = ExplorerAnimation::darkMode();
        const int body = dark ? 44 : 240;
        const int end = dark ? 39 : 244;
        QPainter p(this);
        p.fillRect(3, 2, 1, 32, QColor(end, end, end));
        p.fillRect(3, 3, 1, 30, QColor(body, body, body));
    }
};

class CommandToolBar final : public QToolBar {
public:
    explicit CommandToolBar(QWidget* parent) : QToolBar(parent) {}

    std::function<void()> onResized;   // wave 34: the width decides what the bar keeps (explorercommandbarmodel)
    void addOperationButton(QToolButton* button) {
        operationButtons_.append(button);
        button->setFixedSize(kWidePitch, ExplorerTokens::kCommandBarHeight - 10);
    }

private:
    void resizeEvent(QResizeEvent* event) override {
        // Keep both menu buttons and Details visible at 760px by reclaiming
        // width from the six icon-only buttons, without shrinking the glyphs.
        const int pitch = event->size().width() < kCompactBelow ? kCompactPitch : kWidePitch;
        for(auto* button : operationButtons_) {
            if(button->minimumWidth() != pitch) button->setFixedWidth(pitch);
        }
        QToolBar::resizeEvent(event);
        if(onResized) onResized();
    }

    static constexpr int kCompactBelow = 820;
    static constexpr int kWidePitch = 48;
    static constexpr int kCompactPitch = 38;
    QList<QToolButton*> operationButtons_;
};

class ExplorerMoreMenu final : public QMenu {
public:
    explicit ExplorerMoreMenu(QToolBar* bar) : QMenu(bar), bar_(bar) {
        setObjectName(QStringLiteral("explorerMoreMenu"));
        setMinimumWidth(190);
        applyStyle();
        ExplorerPopupMotion::attach(this, ExplorerPopupMotion::Kind::CommandMenu);   // the "..." drop-down is a command-bar flyout too
    }
    void setAnchor(QToolButton* button) { anchor_ = button; }

    void applyStyle() {
        const bool dark = ExplorerAnimation::darkMode();
        setStyleSheet(QStringLiteral(
            "QMenu#explorerMoreMenu { background:%1; color:%2; border:1px solid %3; border-radius:8px; padding:4px 4px; }"
            "QMenu#explorerMoreMenu::item { min-height:22px; padding:4px 10px 4px 10px; margin:1px 3px; border-radius:4px; }"
            "QMenu#explorerMoreMenu::item:selected { background:%4; color:%2; }"
            "QMenu#explorerMoreMenu::item:disabled { color:%5; }"
            "QMenu#explorerMoreMenu::separator { height:1px; margin:4px 0; background:%6; }")
            .arg(dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#fcfcfc"),
                 dark ? QStringLiteral("#ffffff") : QStringLiteral("#202020"),
                 dark ? QStringLiteral("#3d3d3d") : QStringLiteral("#e9e9e9"),
                 dark ? QStringLiteral("#383838") : QStringLiteral("#f2f2f3"),
                 dark ? QStringLiteral("#969696") : QStringLiteral("#707070"),
                 dark ? QStringLiteral("#3d3d3d") : QStringLiteral("#ededed")));
    }

    // The popup is placed (right edge on the button's, under the bar) BEFORE it becomes visible, from the size Qt gave it in popup(). It used to be moved
    // from showEvent(): at that point the widget is already "visible" but its native window still has the size it was CREATED with (the QMenu's
    // never-shown 190 x 30), so Qt handed the window system the final position with that stale size, then the final size: two geometries for one
    // opening, only on the first one. The first opening of "···" could end up as that 190 x 30 box showing nothing but its first row. Moved while hidden,
    // the window is configured once, with its final geometry, like every other dropdown of the bars.
    void setVisible(bool visible) override {
        if(visible && !isVisible()) place();
        QMenu::setVisible(visible);
    }

private:
    void place() {
        if(!anchor_) return;
        const QPoint buttonEnd = anchor_->mapToGlobal(anchor_->rect().bottomRight());
        const auto bounds = anchor_->screen()->availableGeometry();
        const int below = bar_->mapToGlobal(QPoint(0, bar_->height() + 2)).y();
        const int above = bar_->mapToGlobal(QPoint()).y() - height() - 2;
        const int y = below + height() - 1 <= bounds.bottom() ? below : above;
        move(qBound(bounds.left(), buttonEnd.x() - width() + 1, qMax(bounds.left(), bounds.right() - width() + 1)),
             qBound(bounds.top(), y, qMax(bounds.top(), bounds.bottom() - height() + 1)));
    }
    QToolBar* bar_;
    QToolButton* anchor_ = nullptr;
};

bool allFolders(const Fm::FileInfoList& files) {
    return std::all_of(files.begin(), files.end(), [](const auto& file) { return file->isDir(); });
}

void pinFolder(Fm::Bookmarks& bookmarks, const Fm::FilePath& path) {
    if(!path || !path.isNative()) return;
    const auto& items = bookmarks.items();
    if(std::any_of(items.begin(), items.end(), [&](const auto& item) { return item->path() == path; })) return;
    auto name = QString::fromUtf8(path.baseName().get());
    // The existing libfm bookmark store is line-based.
    name.replace(QLatin1Char('\n'), QLatin1Char(' ')).replace(QLatin1Char('\r'), QLatin1Char(' '));
    bookmarks.insert(path, name, -1);
}

void showZipError(QWidget* parent, const QString& details) {
    if(!parent) return;
    auto* error = new QMessageBox(QMessageBox::Critical, MainWindow::tr("Não foi possível criar o arquivo ZIP"), details,
                                  QMessageBox::Ok, parent);
    error->setTextFormat(Qt::PlainText);
    error->setAttribute(Qt::WA_DeleteOnClose);
    error->open();
}

// Publish only a complete archive and never replace an existing directory entry, even if
// another process created it while zip was running. The stage lives on the destination FS.
bool publishZip(const QString& stage, const QString& destination) {
    const auto source = QFile::encodeName(stage);
    const auto target = QFile::encodeName(destination);
#ifdef RENAME_NOREPLACE
    if(::renameat2(AT_FDCWD, source.constData(), AT_FDCWD, target.constData(), RENAME_NOREPLACE) == 0) return true;
    if(errno != ENOSYS && errno != EINVAL && errno != EOPNOTSUPP) return false;
#endif
    // POSIX no-clobber fallback where renameat2 is unavailable. QTemporaryDir removes the staging link.
    return ::link(source.constData(), target.constData()) == 0;
}

void compressSelectionToZip(QWidget* parent, const Fm::FilePath& folder, const Fm::FileInfoList& files) {
    if(files.empty() || !folder || !folder.isNative()) return;
    const auto zip = QStandardPaths::findExecutable(QStringLiteral("zip"));
    if(zip.isEmpty()) {
        showZipError(parent, MainWindow::tr("O programa zip não foi encontrado."));
        return;
    }
    const QDir directory(QFile::decodeName(folder.localPath().get()));
    QStringList inputs;
    for(const auto& file : files) {
        const auto path = file->path();
        if(!path.isNative() || path.parent() != folder) {
            showZipError(parent, MainWindow::tr("Selecione itens locais da mesma pasta."));
            return;
        }
        const QByteArray basename(path.baseName().get());
        const auto name = QFile::decodeName(basename);
        if(name.isEmpty() || QFile::encodeName(name) != basename) {
            showZipError(parent, MainWindow::tr("Um dos nomes selecionados não pode ser representado no processo local."));
            return;
        }
        // ./ also prevents the legitimate filename '-' from being read as stdin by Info-ZIP.
        inputs.append(QStringLiteral("./") + name);
    }
    const QFileInfo first(inputs.front());
    auto stem = files.front()->isDir() ? first.fileName() : first.completeBaseName();
    if(stem.isEmpty() || first.suffix().compare(QLatin1String("zip"), Qt::CaseInsensitive) == 0) stem = first.fileName();
    const auto destination = directory.filePath(stem + QStringLiteral(".zip"));
    const QFileInfo existing(destination);
    if(existing.exists() || existing.isSymLink()) {
        showZipError(parent, MainWindow::tr("Já existe um item em %1.").arg(destination));
        return;
    }
    auto staging = std::make_shared<QTemporaryDir>(directory.filePath(QStringLiteral(".explorer-zip-XXXXXX")));
    if(!staging->isValid()) {
        showZipError(parent, MainWindow::tr("Não foi possível criar um arquivo temporário em %1.").arg(directory.path()));
        return;
    }
    const auto archive = QDir(staging->path()).filePath(QStringLiteral("archive.zip"));
    auto* process = new QProcess(qApp);
    process->setWorkingDirectory(directory.path());
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove(QStringLiteral("ZIPOPT"));
    environment.remove(QStringLiteral("ZIP"));
    process->setProcessEnvironment(environment);
    const QPointer<QWidget> owner(parent);
    QObject::connect(process, &QProcess::errorOccurred, process, [process, owner](QProcess::ProcessError error) {
        if(error != QProcess::FailedToStart) return; // Crashes are handled by finished().
        showZipError(owner, process->errorString());
        process->deleteLater();
    });
    QObject::connect(process, &QProcess::finished, process, [process, owner, staging, archive, destination](int code, QProcess::ExitStatus status) {
        if(status != QProcess::NormalExit || code != 0) {
            const auto details = QString::fromLocal8Bit(process->readAllStandardError()).trimmed();
            showZipError(owner, details.isEmpty() ? MainWindow::tr("O programa zip terminou sem criar o arquivo.") : details);
        } else if(!publishZip(archive, destination)) {
            showZipError(owner, MainWindow::tr("Não foi possível gravar %1 sem substituir um item existente.").arg(destination));
        }
        staging->remove();
        process->deleteLater();
    });
    // No shell, no wildcard expansion, no symlink traversal, and fail on unreadable/missing input.
    process->start(zip, QStringList{QStringLiteral("-q"), QStringLiteral("-r"), QStringLiteral("-y"), QStringLiteral("-nw"),
                                   QStringLiteral("-MM"), archive, QStringLiteral("--")} + inputs);
}

// Wave 19: "Menu avançado" at the top-left of the strip, next to the first tab, like Chrome's tab-search button: a 28x28 rounded square (radius 8) with a
// chevron. Painted by hand (plate + vector chevron, in logical px so every DPR scales it), colours from ExplorerTokens::tabMenu per theme:
// normal plate / hover plate (dark blue in the dark theme) / pressed (also while its menu is open) / keyboard focus ring.
class TabMenuButton final : public QToolButton {
public:
    explicit TabMenuButton(QWidget* parent) : QToolButton(parent) {
        setFixedSize(ExplorerTokens::kTabMenuSize, ExplorerTokens::kTabMenuSize);
        setFocusPolicy(Qt::StrongFocus); setAutoRaise(true); setCursor(Qt::ArrowCursor);
        setPopupMode(QToolButton::InstantPopup); setToolButtonStyle(Qt::ToolButtonIconOnly);
        setAttribute(Qt::WA_Hover);
    }
protected:
    void focusInEvent(QFocusEvent* e) override {
        keyboardFocus_ = e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason || e->reason() == Qt::ShortcutFocusReason;
        QToolButton::focusInEvent(e);
    }
    void focusOutEvent(QFocusEvent* e) override { keyboardFocus_ = false; QToolButton::focusOutEvent(e); }
    // The menu is a popup that grabs the pointer: when the pointer left the button meanwhile, Qt never delivers the Leave and underMouse() stays
    // true after the menu closes (the plate kept its hover colour until the pointer crossed the button again). When the menu goes away the real
    // pointer position decides; any pointer event on the button after that is the truth again.
public:
    void watchMenu(QMenu* menu) {
        connect(menu, &QMenu::aboutToHide, this, [this] {
            QTimer::singleShot(0, this, [this] {
                hoverStale_ = !rect().contains(mapFromGlobal(QCursor::pos()));
                update();
            });
        });
    }
protected:
    bool event(QEvent* e) override {
        switch(e->type()) {
        case QEvent::Enter: case QEvent::HoverEnter: case QEvent::HoverMove: case QEvent::MouseMove:
            hoverStale_ = false;
            break;
        default: break;
        }
        return QToolButton::event(e);
    }
    void paintEvent(QPaintEvent*) override {
        const auto& t = ExplorerTokens::tabMenu(ExplorerAnimation::darkMode());
        const bool open = isDown() || (menu() && menu()->isVisible());
        const bool hot = open || (underMouse() && !hoverStale_ && isEnabled());
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF box(0, 0, width(), height());
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QLatin1String(open ? t.pressed : hot ? t.hover : t.plate)));
        p.drawRoundedRect(box, ExplorerTokens::kTabMenuRadius, ExplorerTokens::kTabMenuRadius);
        if(hasFocus() && keyboardFocus_) {   // 2 px ring inside the plate edge
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(QLatin1String(t.focus)), 2));
            p.drawRoundedRect(box.adjusted(1, 1, -1, -1), ExplorerTokens::kTabMenuRadius - 1, ExplorerTokens::kTabMenuRadius - 1);
        }
        // Chevron measured on the reference (28 px plate): arms 45 degrees, 7 px wide, ~1.7 px stroke, ink centred 0.3 px above the plate centre.
        const QPointF c = box.center();
        QPainterPath chevron;
        chevron.moveTo(c.x() - 3.5, c.y() - 1.9); chevron.lineTo(c.x(), c.y() + 1.4); chevron.lineTo(c.x() + 3.5, c.y() - 1.9);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(QLatin1String(hot ? t.glyphHover : t.glyph)), 1.7, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        p.drawPath(chevron);
    }
private:
    bool keyboardFocus_ = false;
    bool hoverStale_ = false;
};

class TitleBar : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(PCManFM::TitleBar)
public:
    TitleBar(QWidget* parent, TabBar* tabs, QAction* newTab) : QWidget(parent), tabs_(tabs) {
        setObjectName(QStringLiteral("explorerTitleBar")); setFixedHeight(ExplorerTokens::kStripHeight + 1);   // 38 + 1px divider (painted below)
        setAttribute(Qt::WA_StyledBackground, false);
        auto* row = new QHBoxLayout(this); row->setContentsMargins(8,0,0,0); row->setSpacing(0);
        tabs->setObjectName(QStringLiteral("explorerTabs"));
        tabs->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Preferred);
        tabs->setAutoHide(false); tabs->setIconSize(QSize(0,0));   // icon+title are painted by TabBar (paintEvent and the floating drag tab; left-aligned, A13)
        tabs->setExpanding(false); tabs->setDrawBase(false);
        row->addWidget(tabs,0,Qt::AlignBottom);
        tabs->enableExplorerTabs();
        tabs->installEventFilter(this);
        connect(tabs, &TabBar::activeCardGeometryChanged, this, &TitleBar::updateJoin);
        connect(tabs, &QTabBar::tabMoved, this, &TitleBar::updateJoin);
        auto* addHost = new QWidget(this); addHost->setFixedSize(40,ExplorerTokens::kStripHeight);   // "+" ink centre 24.0 rows below the window top (VM, bars-alignment.md)
        auto* addRow = new QHBoxLayout(addHost); addRow->setContentsMargins(6,11,0,0); addRow->setSpacing(0);   // plate 32 x 24 on window rows 13..36 (VM AddButton rect 32 x 24; 2 rows of strip stay under it)
        auto* add = new QToolButton(addHost); add->setObjectName(QStringLiteral("explorerNewTab"));
        newTab->setIcon(icon("plus")); add->setDefaultAction(newTab); ExplorerAnimation::styleButton(add); add->setAccessibleName(tr("Nova guia")); add->setFixedSize(32,24);
        addRow->addWidget(add, 0, Qt::AlignTop | Qt::AlignLeft);
        row->addWidget(addHost,0,Qt::AlignBottom); row->addStretch(1);
        auto button = [this,row](const char* name, CaptionButton::Glyph glyph, const QString& label) {
            auto* b = new CaptionButton(glyph, this); b->setObjectName(QString::fromLatin1(name));
            b->setToolTip(label); b->setAccessibleName(label); ExplorerAnimation::styleButton(b); b->setFixedSize(46,30);
            row->addWidget(b,0,Qt::AlignTop); return b;
        };
        auto* minimize = button("explorerMinimize", CaptionButton::Minimize, tr("Minimizar"));
        connect(minimize,&QToolButton::clicked,this,[this] { window()->showMinimized(); });
        maximize_ = button("explorerMaximize", CaptionButton::Maximize, tr("Maximizar"));
        connect(maximize_,&QToolButton::clicked,this,[this] { toggleMaximized(); });
        auto* close = button("explorerClose", CaptionButton::Close, tr("Fechar"));
        connect(close,&QToolButton::clicked,this,[this] { window()->close(); });
        window()->installEventFilter(this);
        syncMaximizeButton();
    }
    // Wave 19: the "Menu avançado" button, before the first tab (plate kTabMenuTop below the strip top, kTabMenuGap to the tab). The left margin
    // of the strip (8) stays; the tabs start 28 + 6 px further right.
    void setLeadingButton(QToolButton* button) {
        auto* host = new QWidget(this);
        host->setFixedSize(ExplorerTokens::kTabMenuSize + ExplorerTokens::kTabMenuGap, ExplorerTokens::kStripHeight);
        auto* lay = new QHBoxLayout(host); lay->setContentsMargins(0, ExplorerTokens::kTabMenuTop, ExplorerTokens::kTabMenuGap, 0); lay->setSpacing(0);
        lay->addWidget(button, 0, Qt::AlignTop | Qt::AlignLeft);
        static_cast<QHBoxLayout*>(layout())->insertWidget(0, host, 0, Qt::AlignTop);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        const auto& c = ExplorerTokens::chrome(ExplorerAnimation::darkMode());
        QPainter p(this); p.fillRect(rect(),QColor(QLatin1String(c.stripBg)));
        const int y = height() - 1;
        p.fillRect(QRect(0,y,width(),1),QColor(QLatin1String(c.stripDivider)));
        if(tabs_->isHidden()) return;
        const QRect card = tabs_->activeCardRect();
        if(card.isEmpty()) return;

        // Paint behind the real tab, where the feet can spread beyond the QTabBar's clip.
        const int l = tabs_->x() + card.left(), r = l + card.width();
        QPainterPath foot;
        foot.moveTo(l, y - 4);
        foot.lineTo(r, y - 4);
        foot.cubicTo(r, y - 1, r + 1, y, r + joinFoot, y + 1);
        foot.lineTo(l - joinFoot, y + 1);
        foot.cubicTo(l - 1, y, l, y - 1, l, y - 4);
        foot.closeSubpath();
        p.setRenderHint(QPainter::Antialiasing);
        p.setClipRegion(QRegion(QRect(l - joinFoot, y - 4, card.width() + 2 * joinFoot, 5))
                        - tabs_->scrollButtonRegion().translated(tabs_->pos()));
        p.fillPath(foot, QColor(QLatin1String(c.tabActive)));
    }
    bool eventFilter(QObject* watched,QEvent* event) override {
        if(watched == tabs_) {
            const auto type = event->type();
            if(type == QEvent::Move || type == QEvent::Resize || type == QEvent::Show || type == QEvent::Hide) updateJoin();
        }
        if(watched == window() && event->type() == QEvent::WindowStateChange) syncMaximizeButton();
        return QWidget::eventFilter(watched,event);
    }
    void mousePressEvent(QMouseEvent* event) override {
        if(event->button() == Qt::LeftButton && window()->windowHandle()) { window()->windowHandle()->startSystemMove(); event->accept(); }
        else QWidget::mousePressEvent(event);
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if(event->button() == Qt::LeftButton) { toggleMaximized(); event->accept(); }
        else QWidget::mouseDoubleClickEvent(event);
    }
private:
    static constexpr int joinFoot = 4;
    void updateJoin() { update(0, height() - 5, width(), 5); }
    void syncMaximizeButton() {
        const auto label = window()->isMaximized() ? tr("Restaurar") : tr("Maximizar");
        maximize_->setToolTip(label);
        maximize_->setAccessibleName(label);
        maximize_->update();
    }
    void toggleMaximized() { if(window()->isMaximized()) window()->showNormal(); else window()->showMaximized(); }
    TabBar* tabs_;
    QToolButton* maximize_;
};

// Native WM resizing is retained with a client-drawn title strip.
class FrameController : public QObject {
public:
    explicit FrameController(QWidget* window) : QObject(window),window_(window) { window_->setMouseTracking(true); qApp->installEventFilter(this); }
protected:
    bool eventFilter(QObject* watched,QEvent* event) override {
        auto* w = qobject_cast<QWidget*>(watched);
        if(!w || w->window() != window_ || window_->isMaximized()) return false;
        if(event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseMove) return false;
        auto* mouse = static_cast<QMouseEvent*>(event);
        // Edges are those of the VISIBLE frame; the transparent shadow margin around it is part of the edge (like a GTK client-side window).
        const QPoint p = window_->mapFromGlobal(mouse->globalPosition().toPoint());
        Qt::Edges edges;
        if(auto* shape = ExplorerWindowShapeController::of(window_)) edges = shape->resizeEdgesAt(p);
        else {
            if(p.x() < 5) edges |= Qt::LeftEdge;
            if(p.x() >= window_->width()-5) edges |= Qt::RightEdge;
            if(p.y() < 5) edges |= Qt::TopEdge;
            if(p.y() >= window_->height()-5) edges |= Qt::BottomEdge;
        }
        if(event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton && edges && window_->windowHandle()) return window_->windowHandle()->startSystemResize(edges);
        if(event->type() == QEvent::MouseMove) {
            if(cursorWidget_ && (cursorWidget_ != w || !edges)) cursorWidget_->unsetCursor();
            cursorWidget_.clear();
            if(edges) {
                const bool h = edges.testFlag(Qt::LeftEdge) || edges.testFlag(Qt::RightEdge);
                const bool v = edges.testFlag(Qt::TopEdge) || edges.testFlag(Qt::BottomEdge);
                Qt::CursorShape shape = h ? Qt::SizeHorCursor : Qt::SizeVerCursor;
                if(h && v) shape = (edges.testFlag(Qt::TopEdge) == edges.testFlag(Qt::LeftEdge)) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
                w->setCursor(shape); cursorWidget_ = w;
            }
        }
        return false;
    }
private:
    QWidget* window_;
    QPointer<QWidget> cursorWidget_;
};

}  // namespace
}  // namespace PCManFM

extern int qInitResources_selawik_fonts();

namespace PCManFM {
bool explorerInstallFonts() {
    static bool loaded = false;
    if(!loaded) {
        ::qInitResources_selawik_fonts();
        int ok = 0;
        for(const char* f : {"selawk.ttf", "selawkb.ttf", "selawksb.ttf"}) {
            if(QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/selawik/") + QString::fromLatin1(f)) >= 0) ++ok;
        }
        loaded = ok == 3;
    }
    if(!loaded) return false;
    QFont font = QApplication::font();
    if(font.family() != QLatin1String("Selawik") || font.pointSize() != ExplorerTokens::kFontPointSize) {
        QFont selawik(QStringLiteral("Selawik"), ExplorerTokens::kFontPointSize);
        selawik.setFamilies({QStringLiteral("Selawik"), QStringLiteral("Noto Sans")});   // fallback for other scripts
        QApplication::setFont(selawik);
    }
    return true;
}

namespace {
using CtxColors = ExplorerTokens::ContextMenu;
bool g_keyboardContextMenu = false;   // set by View around the context-menu event of the Menu key / Shift+F10

// Style sheet of the modern context menus (file, folder, background): the measured 28 px pill in a 32 px step, the 4+1+4 separator that starts 3 px
// inside the border, the icon / text columns at x 16 / 42. Built once per colour scheme (a popup only assigns the cached string).
QString modernContextMenuSheet(bool dark) {
    static QString cache[2];
    QString& sheet = cache[dark ? 1 : 0];
    if(sheet.isEmpty()) {
        const CtxColors& c = ExplorerTokens::contextMenu(dark);
        sheet = QStringLiteral(
            "QMenu { background:%1; color:%2; border:1px solid %3; border-radius:8px; padding:0px; font-size:14px; }"
            "QMenu::item { min-height:%8px; padding:4px 10px 4px 17px; border-radius:4px; margin:2px %9px; }"   // 17 = the label column: text ink at x 43 with the icon box at 16..31
            "QMenu::icon { margin-left:%10px; }"
            "QMenu::item:selected { background:%4; color:%2; }"
            "QMenu::item:disabled { color:%5; }"
            "QMenu::separator { height:1px; background:%6; margin:4px %7px; }")
            .arg(QLatin1String(c.surface), QLatin1String(c.text), QLatin1String(c.border), QLatin1String(c.rowHover), QLatin1String(c.disabled), QLatin1String(c.divider))
            .arg(ExplorerTokens::kCtxDividerInset).arg(20).arg(ExplorerTokens::kCtxPillMargin).arg(2 * ExplorerTokens::kCtxIconShift);
        // submenu chevron (6 x 10 ink, 19 px from the right edge) and the option mark of the sort / view submenus
        const QString chevron = ExplorerContextMenu::modernChevronImage(QColor(dark ? QLatin1String("#bdbdbd") : QLatin1String("#7f7f7f")));
        const QString bullet = ExplorerContextMenu::modernBulletImage(QColor(QLatin1String(c.text)));
        if(!chevron.isEmpty()) sheet += QStringLiteral("QMenu::right-arrow { image:url(%1); width:8px; height:10px; margin-right:11px; }").arg(chevron);
        if(!bullet.isEmpty())
            sheet += QStringLiteral("QMenu::indicator { width:8px; height:8px; left:5px; }"
                                    "QMenu::indicator:non-exclusive:checked, QMenu::indicator:exclusive:checked { image:url(%1); }"
                                    "QMenu::indicator:exclusive:unchecked { image:none; }").arg(bullet);
    }
    return sheet;
}

// One button of the icon row. It is painted by hand: hover, pressed and keyboard focus are three different looks on Windows (a 56 x 48 plate in two
// colours and a 2 px ring), and the cells are 64 / 75 px with a 16 px glyph and a 12 px label, none of which a toolbar-button style sheet can say.
class IconRowButton : public QToolButton {
public:
    IconRowButton(QWidget* parent, const CtxColors& c) : QToolButton(parent), plateHover_(QLatin1String(c.plateHover)), platePressed_(QLatin1String(c.platePressed)), ring_(QLatin1String(c.ring)), text_(QLatin1String(c.text)), disabled_(QLatin1String(c.disabled)) {
        setFocusPolicy(Qt::TabFocus);   // reachable from the keyboard (MenuBarKeys drives it); a mouse click does not leave a focus ring behind
        setAttribute(Qt::WA_Hover);
        setAutoRaise(true);
    }
    void setLabel(const QString& plain, const QString& withMnemonic) { label_ = plain; mnemonic_ = withMnemonic; }
    QSize sizeHint() const override { return QSize(ExplorerTokens::kCtxCellWidth, ExplorerTokens::kCtxRowHeight); }
protected:
    void paintEvent(QPaintEvent*) override {
        namespace T = ExplorerTokens;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool on = isEnabled();
        const QRectF plate(T::kCtxPlateInsetX, T::kCtxPlateInsetY, width() - 2 * T::kCtxPlateInsetX, T::kCtxRowHeight - 2 * T::kCtxPlateInsetY);
        if(on && (isDown() || underMouse())) {
            p.setPen(Qt::NoPen); p.setBrush(isDown() ? platePressed_ : plateHover_);
            p.drawRoundedRect(plate, T::kCtxPlateRadius, T::kCtxPlateRadius);
        }
        if(on && hasFocus()) {   // keyboard focus: a 2 px ring of 52 x 48 around the button, not a fill
            const qreal t = T::kCtxRingThickness;
            const QRectF ring(plate.center().x() - T::kCtxRingWidth / 2.0 + t / 2, plate.top() + t / 2, T::kCtxRingWidth - t, plate.height() - t);
            p.setPen(QPen(ring_, t)); p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(ring, T::kCtxPlateRadius - 1, T::kCtxPlateRadius - 1);
        }
        // The glyph is rendered once per mode and device pixel ratio (the icon engines of the themes rasterise an SVG on every pixmap() call and a
        // hover repaints the button): the menu lives for one popup, so the cache needs no invalidation.
        const QIcon::Mode mode = on ? QIcon::Normal : QIcon::Disabled;
        QPixmap& glyph = glyph_[on ? 0 : 1];
        if(glyph.isNull() || glyph.devicePixelRatio() != devicePixelRatioF()) glyph = icon().pixmap(QSize(T::kCtxGlyph, T::kCtxGlyph), devicePixelRatioF(), mode);
        if(!glyph.isNull()) p.drawPixmap(QPointF((width() - T::kCtxGlyph) / 2, T::kCtxGlyphTop), glyph);
        QFont f = font(); f.setPixelSize(T::kCtxLabelPx);
        p.setFont(f); p.setPen(on ? text_ : disabled_);
        const QFontMetrics fm(f);
        const bool keys = window() && window()->property("explorerShowMnemonics").toBool();   // Alt held: the access key is underlined (Windows: no underline without Alt)
        p.drawText(QRectF(0, T::kCtxLabelBaseline - fm.ascent(), width(), fm.height()), Qt::AlignHCenter | Qt::AlignTop | Qt::TextSingleLine | (keys ? Qt::TextShowMnemonic : Qt::TextHideMnemonic),
                   mnemonic_.isEmpty() ? label_ : mnemonic_);
    }
private:
    QColor plateHover_, platePressed_, ring_, text_, disabled_;
    QString label_, mnemonic_;
    QPixmap glyph_[2];
};

// The row itself: 58 px of cells (left to right, fixed width, 1 px dividers between them) + the 1 px divider that closes it + 3 px of air; upside down
// (menu opened upward) the same block is mirrored: air, divider, cells. QMenu gives the widget the full interior width.
class IconRow : public QWidget {
public:
    IconRow(QMenu* menu, const CtxColors& c) : QWidget(menu), divider_(QLatin1String(c.divider)), vertical_(QLatin1String(c.verticalDivider)) {
        setObjectName(QStringLiteral("explorerMenuActionBar"));
        setFixedHeight(ExplorerTokens::kCtxRowBlock);
    }
    void addCell(IconRowButton* b, int width) { cells_ << Cell{b, width}; }
    int naturalWidth() const { int w = 1; for(const auto& c : cells_) w += c.width + 1; return w; }
    void setFlipped(bool up) { if(flipped_ == up) return; flipped_ = up; layoutCells(); update(); }
    QSize sizeHint() const override { return QSize(naturalWidth(), ExplorerTokens::kCtxRowBlock); }
    QSize minimumSizeHint() const override { return sizeHint(); }
    void layoutCells() {
        const int y = rowTop();
        int x = 1;
        for(const auto& c : cells_) { c.button->setGeometry(mirrored(QRect(x, y, c.width, ExplorerTokens::kCtxRowHeight))); x += c.width + 1; }
    }
protected:
    void resizeEvent(QResizeEvent* e) override { QWidget::resizeEvent(e); layoutCells(); }
    void showEvent(QShowEvent* e) override { QWidget::showEvent(e); layoutCells(); }
    void paintEvent(QPaintEvent*) override {
        namespace T = ExplorerTokens;
        QPainter p(this);
        const int line = flipped_ ? 3 : T::kCtxRowHeight;   // the closing divider is the edge of the row that faces the list
        p.fillRect(mirrored(QRect(T::kCtxDividerInset, line, width() - 2 * T::kCtxDividerInset, 1)), divider_);
        int x = 1;
        for(int i = 0; i + 1 < cells_.size(); ++i) {
            x += cells_[i].width;
            p.fillRect(mirrored(QRect(x, rowTop() + T::kCtxVDividerTop, 1, T::kCtxVDividerHeight)), vertical_);
            x += 1;
        }
    }
private:
    struct Cell { IconRowButton* button; int width; };
    int rowTop() const { return flipped_ ? ExplorerTokens::kCtxRowBlock - ExplorerTokens::kCtxRowHeight : 0; }
    QRect mirrored(const QRect& r) const { return QStyle::visualRect(layoutDirection(), rect(), r); }
    QList<Cell> cells_; QColor divider_, vertical_; bool flipped_ = false;
};

// Keyboard model of the icon row (measured on the VM, docs/fidelity/context-menu-modern-reference.md section 5). The libfm actions leave the list (they
// are drawn as buttons), so what the list used to give for free is kept here:
//  - Menu key / Shift+F10: the first button takes the focus (2 px ring); with the mouse nothing is focused until Down/Up reaches the row;
//  - Left/Right walk the buttons WITHOUT wrapping (the fifth Right stays on Excluir), Home/End jump; Down/Up also step one button at a time and, at
//    the end of the row, go on into the list (Up on the first button wraps to the last row, as QMenu does for every first entry);
//  - Tab / Shift+Tab close the menu; Enter/Return/Space activate the focused button (once);
//  - the libfm mnemonics of the removed entries ("&Move to Trash"/"&Delete" -> T/D, no modifier, as QMenu does) still work; when another entry
//    shares the letter ("Open in New Win&dow" next to "&Delete") the key cycles through all the candidates, bar button included, like QMenu does for
//    ordinary entries, instead of shadowing either of them.
class MenuBarKeys : public QObject {
public:
    struct Item { QAction* action; QToolButton* button; };
    MenuBarKeys(QMenu* menu, QWidgetAction* barAction, QList<Item> items) : QObject(menu), menu_(menu), barAction_(barAction), items_(std::move(items)) {
        menu->installEventFilter(this);
        for(const auto& it : items_) it.button->installEventFilter(this);
        QObject::connect(menu, &QMenu::aboutToHide, this, [this] { cycle_ = -1; });
    }
    void focusFirst() { if(!menu_->isVisible()) return; menu_->setActiveAction(barAction_); focusEnabled(true); }
    bool eventFilter(QObject* o, QEvent* e) override {
        if(e->type() != QEvent::KeyPress) return false;
        auto* ke = static_cast<QKeyEvent*>(e);
        const int k = ke->key();
        if(k == Qt::Key_Tab || k == Qt::Key_Backtab) { menu_->close(); return true; }   // Windows closes the menu on Tab
        if(auto* b = qobject_cast<QToolButton*>(o)) {   // focus is inside the bar
            if(k == Qt::Key_Left || k == Qt::Key_Right) { step(b, ((k == Qt::Key_Right) == (b->layoutDirection() == Qt::LeftToRight)) ? 1 : -1); return true; }
            if(k == Qt::Key_Home || k == Qt::Key_End) { focusEnabled(k == Qt::Key_Home); return true; }
            if(k == Qt::Key_Return || k == Qt::Key_Enter) { if(b->isEnabled()) b->click(); return true; }
            if(k == Qt::Key_Down || k == Qt::Key_Up) {   // one button per press; past the end of the row the menu takes over
                const auto l = enabledButtons(); const int i = l.indexOf(b), j = i + (k == Qt::Key_Down ? 1 : -1);
                if(i >= 0 && j >= 0 && j < l.size()) { l.at(j)->setFocus(Qt::TabFocusReason); return true; }
            }
            // Space: QAbstractButton clicks on its own; the rest travels on to the QMenu.
        }
        if(k == Qt::Key_Down || k == Qt::Key_Up) {
            if(o == menu_) QTimer::singleShot(0, this, [this, up = (k == Qt::Key_Up)] { arrive(up); });   // after the menu moved its active entry
            return false;
        }
        if(!(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) return mnemonic(k);
        return false;
    }
private:
    struct Cand { QAction* list; int bar; };
    QList<QToolButton*> enabledButtons() const { QList<QToolButton*> l; for(const auto& it : items_) if(it.button->isEnabled()) l << it.button; return l; }
    void focusEnabled(bool first) { const auto l = enabledButtons(); if(!l.isEmpty()) (first ? l.first() : l.last())->setFocus(Qt::TabFocusReason); }
    void step(QToolButton* from, int dir) {   // no wrap: the end of the row stays where it is
        const auto l = enabledButtons(); if(l.isEmpty()) return;
        const int i = l.indexOf(from);
        l.at(i < 0 ? 0 : qBound(0, i + dir, int(l.size()) - 1))->setFocus(Qt::TabFocusReason);
    }
    void arrive(bool up) {
        if(!menu_->isVisible()) return;
        if(menu_->activeAction() == barAction_) { focusEnabled(!up); return; }
        QWidget* f = QApplication::focusWidget();   // moved on to a list entry: give the keyboard back to the menu
        if(f && f != menu_ && barAction_->defaultWidget() && barAction_->defaultWidget()->isAncestorOf(f)) menu_->setFocus(Qt::OtherFocusReason);
    }
    static int mnemonicKey(const QString& text) { const QKeySequence m = QKeySequence::mnemonic(text); return m.isEmpty() ? 0 : int(m[0].key()); }
    void activate(const Cand& c) {
        if(c.list) { menu_->close(); c.list->trigger(); return; }
        items_[c.bar].button->click();
    }
    bool mnemonic(int key) {
        if(key < Qt::Key_A || key > Qt::Key_Z) return false;
        QList<Cand> barCands, listCands; bool barFirst = true, seenBar = false;
        for(int i = 0; i < items_.size(); ++i) if(items_[i].button->isEnabled() && mnemonicKey(items_[i].action->text()) == key) barCands << Cand{nullptr, i};
        if(barCands.isEmpty()) return false;   // not ours: QMenu handles the letter as usual
        for(QAction* a : menu_->actions()) {
            if(a == barAction_) { seenBar = true; continue; }
            if(a->isSeparator() || !a->isVisible() || !a->isEnabled() || qobject_cast<QWidgetAction*>(a) || mnemonicKey(a->text()) != key) continue;
            if(!seenBar) barFirst = false;
            listCands << Cand{a, -1};
        }
        QList<Cand> cands = barFirst ? barCands + listCands : listCands + barCands;
        if(cands.size() == 1) { activate(cands.first()); return true; }
        cycle_ = (cycle_ + 1) % cands.size();
        const Cand c = cands.at(cycle_);
        if(c.list) { menu_->setActiveAction(c.list); menu_->setFocus(Qt::OtherFocusReason); }
        else { menu_->setActiveAction(barAction_); items_[c.bar].button->setFocus(Qt::TabFocusReason); }
        return true;
    }
    QMenu* menu_; QWidgetAction* barAction_; QList<Item> items_; int cycle_ = -1;
};

// The label with an `&` before the letter the action's own mnemonic names, when the label contains that letter (the key then does what the underline
// says: MenuBarKeys runs the button for it). An action without a mnemonic, or whose letter is not in the label, leaves the label plain.
QString labelWithAccessKey(const QString& label, const QString& actionText) {
    const QKeySequence m = QKeySequence::mnemonic(actionText);
    if(m.isEmpty()) return QString();
    const int i = label.indexOf(QChar(int(m[0].key())), 0, Qt::CaseInsensitive);
    return i < 0 ? QString() : label.left(i) + QLatin1Char('&') + label.mid(i);
}

struct RowEntry { QAction* action; QByteArray id; QByteArray glyph; QString label; QString tip; bool accent; int cell; bool leaveList; const char* menuSlot = nullptr; };   // menuSlot: the slot of the menu itself that the action was wired to (see installModernContextMenu)

bool clipboardHasFiles() {
    const QClipboard* cb = QApplication::clipboard();
    const QMimeData* data = cb ? cb->mimeData() : nullptr;
    return data && data->hasUrls();
}
QString withShortcut(const QString& label, const QString& shortcut) { return shortcut.isEmpty() ? label : label + QStringLiteral(" (") + shortcut + QLatin1Char(')'); }
QString nativeKeys(QKeySequence::StandardKey k) { return QKeySequence(k).toString(QKeySequence::NativeText); }

// The icon row (+ its keyboard model) of a modern context menu, and the sheet. `entries` are in display order; a libfm action leaves the list
// (removeAction, NOT setVisible(false): a hidden QAction is also disabled by Qt and trigger() would do nothing). No entry: no row, only the sheet.
void installModernContextMenu(QMenu* menu, const QList<RowEntry>& entries, const QPoint& popupPos) {
    menu->setStyleSheet(modernContextMenuSheet(ExplorerAnimation::darkMode()));
    const CtxColors& c = ExplorerTokens::contextMenu(ExplorerAnimation::darkMode());
    for(const auto& e : entries) {
        if(!e.action || !e.leaveList) continue;
        menu->removeAction(e.action);
        // QMenu::actionEvent(ActionRemoved) runs action->disconnect(menu): every connection from the action to the MENU itself is gone, and libfm wires Cut /
        // Copy / Paste exactly so (FileMenu::onCutTriggered...). Without this the buttons forward to an action that does nothing.
        if(e.menuSlot) QObject::connect(e.action, &QAction::triggered, menu, [menu, slot = QByteArray(e.menuSlot)] { QMetaObject::invokeMethod(menu, slot.constData()); });
    }
    menu->setContentsMargins(0, ExplorerTokens::kCtxListPadding, 0, ExplorerTokens::kCtxListPadding);
    if(entries.isEmpty()) return;
    auto* row = new IconRow(menu, c);
    QList<MenuBarKeys::Item> items;
    for(const auto& e : entries) {
        auto* b = new IconRowButton(row, c);
        b->setObjectName(QString::fromLatin1(e.id)); b->setText(e.label); b->setAccessibleName(e.label); b->setToolTip(e.tip);
        b->setLabel(e.label, labelWithAccessKey(e.label, e.action->text()));   // the access key of the action underlined while Alt is held
        b->setIcon(e.accent ? accentIcon(e.glyph.constData(), c.accent) : icon(e.glyph.constData()));
        QAction* act = e.action;   // THE libfm action: the button only forwards to it (no duplicate behaviour)
        const auto sync = [b, act] { b->setEnabled(act->isEnabled()); };
        sync(); QObject::connect(act, &QAction::changed, b, sync);
        QObject::connect(b, &QToolButton::clicked, act, [act, menu, b, row] {
            // where an action that opens another menu (Compartilhar) puts it: under the button, above it when the row is at the bottom
            const bool up = menu->property("explorerRowUp").toBool();
            menu->setProperty("explorerRowAnchor", QPoint(b->mapToGlobal(QPoint(ExplorerTokens::kCtxPlateInsetX, 0)).x(), up ? b->mapToGlobal(QPoint(0, ExplorerTokens::kCtxPlateInsetY)).y() : b->mapToGlobal(QPoint(0, b->height() - ExplorerTokens::kCtxPlateInsetY)).y()));
            Q_UNUSED(row)
            menu->close(); act->trigger();
        });
        // The cells are measured with the pt-BR labels (64 px, 75 for Compartilhar: the width follows the label there too). A label that does not fit its
        // cell (another language; at DPR 2 "Compartilhar" is 75 px wide, exactly its cell) widens it, with 2 px of air on each side, instead of being clipped.
        QFont labelFont = b->font(); labelFont.setPixelSize(ExplorerTokens::kCtxLabelPx);
        const int advance = QFontMetrics(labelFont).horizontalAdvance(e.label);
        row->addCell(b, advance > e.cell ? advance + 4 : e.cell); items << MenuBarKeys::Item{act, b};
    }
    menu->setMinimumWidth(qMax(menu->minimumWidth(), row->naturalWidth() + 2));
    auto* barAction = new QWidgetAction(menu); barAction->setDefaultWidget(row);
    auto* keys = new MenuBarKeys(menu, barAction, items);
    const bool keyboard = g_keyboardContextMenu;
    // The popup direction is only known when the menu opens: below the pointer if it fits, otherwise above it.
    const QPoint override = popupPos;
    QObject::connect(menu, &QMenu::aboutToShow, menu, [menu, barAction, row, keys, override, keyboard] {
        const QList<QAction*> others = [&] { QList<QAction*> l; for(auto* a : menu->actions()) if(a != barAction) l << a; return l; }();
        menu->removeAction(barAction);
        menu->addAction(barAction);   // measure with the row below
        const QPoint pos = override.x() == INT_MIN ? QCursor::pos() : override;
        const QScreen* screen = QGuiApplication::screenAt(pos); if(!screen) screen = QGuiApplication::primaryScreen();
        const bool down = pos.y() + menu->sizeHint().height() <= screen->availableGeometry().bottom();
        menu->removeAction(barAction);
        if(down && !others.isEmpty()) menu->insertAction(others.first(), barAction);
        else if(down) menu->addAction(barAction);
        else menu->addAction(barAction);
        row->setFlipped(!down); menu->setProperty("explorerRowUp", !down);
        // 3 px of air between the border and the list on the side where the row is not
        menu->setContentsMargins(0, down ? 0 : ExplorerTokens::kCtxListPadding, 0, down ? ExplorerTokens::kCtxListPadding : 0);
        if(keyboard) QTimer::singleShot(0, keys, [keys] { keys->focusFirst(); });
    });
}
}  // namespace

void explorerSetKeyboardContextMenu(bool keyboard) { g_keyboardContextMenu = keyboard; }

void explorerInstallMenuIconRow(QMenu* menu, const QList<ExplorerMenuRowButton>& buttons) {
    if(!menu || menu->property("explorerFileMenuStyled").toBool()) return;
    menu->setProperty("explorerFileMenuStyled", true);
    QList<RowEntry> entries;
    for(const auto& b : buttons) {
        if(!b.action) continue;
        entries << RowEntry{b.action, b.id.toLatin1(), b.glyph.toLatin1(), b.label, b.tip, b.accent, ExplorerTokens::kCtxCellWidth, false};
    }
    installModernContextMenu(menu, entries, QPoint(INT_MIN, INT_MIN));
}

void explorerStyleFileMenu(Fm::FileMenu* menu) { explorerStyleFileMenu(menu, QPoint(INT_MIN, INT_MIN)); }

void explorerStyleFileMenu(Fm::FileMenu* menu, const QPoint& popupPos) {
    // Idempotent: the bar widget is parentless until the menu first shows (QWidgetAction owns it), so findChild cannot guard.
    if(!menu || menu->property("explorerFileMenuStyled").toBool()) return;
    menu->setProperty("explorerFileMenuStyled", true);
    // (no constant minimum width: the icon row's own width and the widest list row decide, as on the reference)
    namespace T = ExplorerTokens;
    const auto& files = menu->files();
    const bool allTrash = !files.empty() && std::all_of(files.begin(), files.end(), [](const auto& f) { return f->path().hasUriScheme("trash"); });
    bool allFilesOnDisk = !files.empty();   // Compartilhar: only when EVERY item is a local file (a folder or a remote item takes it away, as on Windows)
    for(const auto& f : files) if(f->isDir() || !f->isNative() || f->path().hasUriScheme("trash")) allFilesOnDisk = false;
    const QString lCut = QObject::tr("Recortar"), lCopy = QObject::tr("Copiar"), lRename = QObject::tr("Renomear"), lDelete = QObject::tr("Excluir"), lShare = QObject::tr("Compartilhar");
    const QString lPaste = QCoreApplication::translate("PCManFM::MainWindow", "Colar");   // existing catalogue entry (the command bar's Colar)
    QAction* cut = menu->cutAction();
    if(!cut && allTrash && menu->deleteAction()) {   // an item of the Lixeira: Recortar + Excluir (measured); libfm has no Cut there, so the app's own action moves it out via the clipboard
        cut = new QAction(QIcon(), QObject::tr("R&ecortar"), menu);
        Fm::FilePathList paths; for(const auto& f : files) paths.push_back(f->path());
        QObject::connect(cut, &QAction::triggered, cut, [paths] { Fm::cutFilesToClipboard(paths); });
    }
    QAction* share = nullptr;
    if(allFilesOnDisk && ExplorerContextMenu::hasSendToTargets()) {
        share = new QAction(QIcon(), QObject::tr("Compartilhar"), menu);
        QPointer<QWidget> owner(menu->parentWidget());
        const Fm::FileInfoList list = files;
        QObject::connect(share, &QAction::triggered, share, [owner, list, menu] {
            // the menu is already closed: its row is where the "Enviar para" menu opens (below the button, above it when the row is at the bottom)
            ExplorerContextMenu::popupSendToMenu(owner, list, menu->property("explorerRowAnchor").toPoint(), menu->property("explorerRowUp").toBool());
        });
    }
    QAction* paste = nullptr;   // Colar in the row: only for ONE folder, and only while the clipboard holds files (never greyed, never a second row in the list)
    if(menu->pasteAction() && files.size() == 1 && files.front()->isDir() && menu->pasteAction()->isEnabled() && clipboardHasFiles()) paste = menu->pasteAction();
    QList<RowEntry> entries;
    const auto add = [&](QAction* a, const char* id, const char* glyph, const QString& label, const QString& tip, bool accent, int cell, bool leave, const char* menuSlot = nullptr) {
        if(!a) return;
        // An action that does not apply to this item (libfm disables Cut / Rename / Delete in a read-only folder, Copy of an unreadable file) has no
        // button: measured, a folder on read-only media has only Copiar and a file there Copiar + Compartilhar; "removed, never greyed".
        if(!a->isEnabled()) { if(leave) menu->removeAction(a); return; }
        entries << RowEntry{a, id, glyph, label, tip, accent, cell, leave, menuSlot};
    };
    // Rename and Delete are wired to other receivers by View (inline edit, the app's own confirmation), which survive the removal from the list
    add(cut, "menuCut", "cut", lCut, withShortcut(lCut, nativeKeys(QKeySequence::Cut)), true, T::kCtxCellWidth, menu->cutAction() != nullptr, "onCutTriggered");
    add(menu->copyAction(), "menuCopy", "copy", lCopy, withShortcut(lCopy, nativeKeys(QKeySequence::Copy)), true, T::kCtxCellWidth, true, "onCopyTriggered");
    add(paste, "menuPaste", "paste", lPaste, withShortcut(lPaste, nativeKeys(QKeySequence::Paste)), true, T::kCtxCellWidth, true, "onPasteTriggered");
    add(menu->renameAction(), "menuRename", "rename", lRename, withShortcut(lRename, QKeySequence(Qt::Key_F2).toString(QKeySequence::NativeText)), true, T::kCtxCellWidth, true);
    add(share, "menuShare", "share", lShare, lShare, true, T::kCtxShareCellWidth, false);
    add(menu->deleteAction(), "menuDelete", "delete", lDelete, withShortcut(lDelete, QStringLiteral("Delete")), false, T::kCtxCellWidth, true);
    if(menu->pasteAction() && !paste) menu->removeAction(menu->pasteAction());   // not applicable: removed, not greyed
    installModernContextMenu(menu, entries, popupPos);
}

void explorerStyleFolderMenu(Fm::FolderMenu* menu) { explorerStyleFolderMenu(menu, QPoint(INT_MIN, INT_MIN)); }

void explorerStyleFolderMenu(Fm::FolderMenu* menu, const QPoint& popupPos) {
    if(!menu || menu->property("explorerFileMenuStyled").toBool()) return;
    menu->setProperty("explorerFileMenuStyled", true);
    QAction* paste = menu->pasteAction();
    QList<RowEntry> entries;
    if(paste && paste->isEnabled() && clipboardHasFiles()) {
        const QString lPaste = QCoreApplication::translate("PCManFM::MainWindow", "Colar");
        entries << RowEntry{paste, "menuPaste", "paste", lPaste, withShortcut(lPaste, nativeKeys(QKeySequence::Paste)), true, ExplorerTokens::kCtxCellWidth, true, "onPasteActionTriggered"};
    }
    else if(paste) menu->removeAction(paste);   // no files to paste: the row is gone, not greyed
    installModernContextMenu(menu, entries, popupPos);
}

namespace {
// The address separator is ink, not a 16px icon or a separate hit target.
// Paint in logical pixels so the 5x8 outline also scales on HiDPI screens.
void paintBreadcrumbChevron(QPainter& painter, const QRect& box, const QColor& ink, bool rtl) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(ink, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPoint topLeft(box.x() + (box.width() - 5) / 2, box.y() + (box.height() - 8) / 2);
    painter.translate(topLeft);
    if(rtl) { painter.translate(5, 0); painter.scale(-1, 1); }
    QPainterPath line(QPointF(0.75, 0.75));
    line.lineTo(4.25, 4);
    line.lineTo(0.75, 7.25);
    painter.drawPath(line);
    painter.restore();
}

class BreadcrumbControlIcon : public QIconEngine {
public:
    BreadcrumbControlIcon(QToolButton* button, bool ellipsis) : button_(button), ellipsis_(ellipsis) {}
    QIconEngine* clone() const override { return new BreadcrumbControlIcon(button_, ellipsis_); }
    void paint(QPainter* painter, const QRect& box, QIcon::Mode mode, QIcon::State) override {
        if(!button_) return;
        const auto group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
        const auto ink = button_->palette().color(group, QPalette::ButtonText);
        if(ellipsis_) {
            const QPoint center = box.center();
            for(int dx : {-4, 0, 4}) painter->fillRect(QRect(center + QPoint(dx, 0), QSize(2, 2)), ink);
        }
        else paintBreadcrumbChevron(*painter, box, ink, button_->layoutDirection() == Qt::RightToLeft);
    }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        const QSize pixels = size * scale;
        if(pixels.isEmpty()) return {};
        QPixmap pixmap(pixels);
        pixmap.setDevicePixelRatio(scale);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return pixmap;
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);
    }
private:
    QPointer<QToolButton> button_;
    bool ellipsis_;
};

class BreadcrumbPopupInvalidator : public QObject {
public:
    BreadcrumbPopupInvalidator(QMenu* menu, QScrollArea* area, QToolButton* anchor)
        : QObject(menu), menu_(menu), area_(area), anchor_(anchor) {
        area_->installEventFilter(this);
        area_->viewport()->installEventFilter(this);
        area_->widget()->installEventFilter(this);
    }

    void open() {
        // An ancestor can move the global anchor without a Move on the button.
        for(QWidget* widget = anchor_; widget; widget = widget->parentWidget()) {
            widget->installEventFilter(this);
            if(widget->isWindow()) break;
        }
        snapshot_ = geometry();
        menu_->popup(anchor_->mapToGlobal(QPoint(0, anchor_->height())));
    }

protected:
    bool eventFilter(QObject*, QEvent* event) override {
        if(!menu_->isVisible()) return false;
        switch(event->type()) {
        case QEvent::Hide:
            menu_->close();
            break;
        case QEvent::Move:
        case QEvent::Resize:
        case QEvent::LayoutDirectionChange:
            // Ignore deferred notifications for the geometry already in use.
            if(geometry() != snapshot_) menu_->close();
            break;
        default:
            break;
        }
        return false;
    }

private:
    struct Geometry {
        QRect anchor;
        QRect viewport;
        QRect content;
        Qt::LayoutDirection direction;
        bool operator==(const Geometry&) const = default;
    };
    Geometry geometry() const {
        auto* viewport = area_->viewport();
        return {QRect(anchor_->mapToGlobal(QPoint()), anchor_->size()),
                QRect(viewport->mapToGlobal(QPoint()), viewport->size()),
                area_->widget()->geometry(), area_->layoutDirection()};
    }
    QMenu* menu_;
    QScrollArea* area_;
    QToolButton* anchor_;
    Geometry snapshot_{};
};

void setupBreadcrumbOverflow(Fm::PathBar* bar, QScrollArea* area, QToolButton* more) {
    // Keep libfm's visibility/enabled state and wheel scrolling. Only replace
    // the start arrow's click; do not remove or reparent any path segment.
    QObject::disconnect(more, &QToolButton::clicked, bar, nullptr);
    more->setAutoRepeat(false);
    more->setFocusPolicy(Qt::TabFocus);
    more->setAccessibleName(QObject::tr("Pastas ancestrais ocultas"));
    more->setToolTip(more->accessibleName());
    auto* menu = new QMenu(more);
    ExplorerPopupMotion::attach(menu, ExplorerPopupMotion::Kind::Flyout);   // the hidden-ancestors flyout of the address bar
    // Each opening snapshots which ancestors are clipped. Dismiss that
    // snapshot if the viewport changes or the anchor is hidden (e.g. editing).
    auto* popup = new BreadcrumbPopupInvalidator(menu, area, more);
    QObject::connect(area->horizontalScrollBar(), &QScrollBar::valueChanged, menu, &QMenu::close);
    QObject::connect(bar, &Fm::PathBar::chdir, menu, &QMenu::close);
    QObject::connect(more, &QToolButton::clicked, menu, [area, menu, popup] {
        menu->clear();
        auto* viewport = area->viewport();
        auto* segments = area->widget()->layout();
        const QRect visible = viewport->rect();
        const bool rtl = area->layoutDirection() == Qt::RightToLeft;
        for(int i = 0; i < segments->count(); ++i) {
            auto* segment = qobject_cast<QToolButton*>(segments->itemAt(i)->widget());
            // PathBar can retain later segments after navigating up. Only
            // entries before the checked segment are its ancestors.
            if(!segment || segment->isChecked()) break;
            const QRect rect(segment->mapTo(viewport, QPoint()), segment->size());
            if(rtl ? rect.right() <= visible.right() : rect.left() >= visible.left()) continue;
            const QString label = segment->text().isEmpty() ? segment->toolTip() : segment->text();
            auto* action = new QAction(label, menu); // libfm already escaped '&' for display
            menu->insertAction(menu->actions().value(0), action); // nearest ancestor first
            // Use the real segment's navigation, not a URI assembled from its label.
            QObject::connect(action, &QAction::triggered, segment, &QToolButton::click);
        }
        if(menu->isEmpty()) {
            // E.g. an oversized current segment with no hidden ancestors.
            area->horizontalScrollBar()->triggerAction(QAbstractSlider::SliderSingleStepSub);
            return;
        }
        popup->open();
    });
}

class BreadcrumbSeparators : public QWidget {
public:
    BreadcrumbSeparators(Fm::PathBar* bar, QScrollArea* area, QWidget* endSlot, QToolButton* end)
        : QWidget(area->viewport()), bar_(bar), area_(area), endSlot_(endSlot), end_(end) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
        setObjectName(QStringLiteral("explorerAddressWatcher"));
        bar_->installEventFilter(this);
        area_->installEventFilter(this);
        area_->viewport()->installEventFilter(this);
        area_->widget()->installEventFilter(this);
        auto* scroll = area_->horizontalScrollBar();
        connect(scroll, &QScrollBar::valueChanged, this, [this](int value) { lastValue_ = value; scheduleUpdate(); });
        // A bar that was showing its end (the current folder) keeps showing it when the content grows later: a live theme change re-polishes the
        // crumbs and widens them by a few pixels after the viewport was placed, which left the bar 8 px short of the end with the "scroll to end"
        // arrow shown and a second chevron after the last crumb (docs/fidelity/integration-w24.md). Not for RTL, whose end is the other side.
        connect(scroll, &QScrollBar::rangeChanged, this, [this](int, int max) {
            if(area_->layoutDirection() == Qt::LeftToRight && lastMax_ > 0 && lastValue_ >= lastMax_ && max > lastMax_)
                area_->horizontalScrollBar()->setValue(max);
            lastMax_ = max;
            scheduleUpdate();
        });
        connect(bar, &Fm::PathBar::chdir, this, [this] {
            scheduleUpdate();
            scheduleRtlLayoutReveal();
        });
        // Hover/press/flyout/cursor behaviour of the segments (docs/fidelity/address-bar-behavior.md).
        behavior_ = new BreadcrumbBehavior(bar, area, this);
        // Size the existing root before the first PathBar layout and popup.
        sync();
        show();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == bar_) {
            if(event->type() == QEvent::Wheel && endSlot_ && end_ && endSlot_->isHidden() && !end_->isHidden() && area_->isVisible()) {
                auto* wheel = static_cast<QWheelEvent*>(event);
                if(endSlot_->geometry().contains(wheel->position().toPoint())) {
                    // At the end, the reserved strip is blank and hits PathBar.
                    if(wheel->angleDelta().y() > 0) {
                        area_->horizontalScrollBar()->triggerAction(QAbstractSlider::SliderSingleStepSub);
                    }
                    wheel->accept();
                    return true;
                }
            }
            return false;
        }
        if(event->type() == QEvent::FocusIn) {
            auto* segment = qobject_cast<QToolButton*>(watched);
            const auto reason = static_cast<QFocusEvent*>(event)->reason();
            if(segment && (reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason ||
                           reason == Qt::ShortcutFocusReason || reason == Qt::OtherFocusReason)) {
                // Let Qt finish focus traversal. A mouse press must not move
                // a partial crumb before its release arrives.
                QTimer::singleShot(0, this, [this, button = QPointer<QToolButton>(segment)] {
                    if(button && button->hasFocus()) reveal(button);
                });
            }
        }
        if(watched == area_) {
            if(event->type() == QEvent::LayoutDirectionChange) {
                // Reposition the content using Qt's own alignment/scroll
                // mapping even when the slider retains its old value.
                area_->setAlignment(area_->alignment());
                scheduleRtlLayoutReveal();
            }
            else if(event->type() == QEvent::Resize || event->type() == QEvent::Show) scheduleRtlLayoutReveal();
        }
        // A crumb is hooked as soon as libfm shows it (not at the next sync): a click may come before that sync.
        if(event->type() == QEvent::ChildPolished && watched == area_->widget())
            if(auto* segment = qobject_cast<QToolButton*>(static_cast<QChildEvent*>(event)->child())) noteActivationOf(segment);
        switch(event->type()) {
        case QEvent::ChildAdded:
        case QEvent::LayoutRequest:
        case QEvent::Move:
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::Hide:
        case QEvent::LayoutDirectionChange:
            scheduleUpdate();
            break;
        default:
            break;
        }
        return false;
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        auto* layout = area_->widget()->layout();
        for(int i = 0; i < layout->count(); ++i) {
            auto* segment = qobject_cast<QToolButton*>(layout->itemAt(i)->widget());
            if(!segment || !segment->isVisible()) continue;
            const QRect bounds(segment->mapTo(parentWidget(), QPoint()), segment->size());
            if(!bounds.intersects(rect())) continue;
            behavior_->paintSegment(painter, segment, bounds);   // state fills, outline and the (turning) chevron
        }
    }

private:
    void reveal(QToolButton* segment) const {
        if(!segment->isVisible()) return;
        auto* viewport = area_->viewport();
        const QRect bounds(segment->mapTo(viewport, QPoint()), segment->size());
        const QRect visible = viewport->rect();
        if(visible.isEmpty() || visible.contains(bounds)) return;
        const bool rtl = area_->layoutDirection() == Qt::RightToLeft;
        int dx = 0;
        if(bounds.width() > visible.width()) {
            dx = rtl ? bounds.right() - visible.right() : bounds.left() - visible.left();
        }
        else if(bounds.left() < visible.left()) dx = bounds.left() - visible.left();
        else if(bounds.right() > visible.right()) dx = bounds.right() - visible.right();
        auto* scroll = area_->horizontalScrollBar();
        // Increasing the slider moves content left in LTR, right in RTL.
        scroll->setValue(scroll->value() + (rtl ? -dx : dx));
    }

    void scheduleRtlLayoutReveal() {
        if(rtlRevealPending_ || area_->layoutDirection() != Qt::RightToLeft) return;
        rtlRevealPending_ = true;
        // Wait beyond libfm's queued ensureWidgetVisible on setPath/resize.
        QTimer::singleShot(0, this, [this] {
            QTimer::singleShot(0, this, [this] {
                rtlRevealPending_ = false;
                if(!area_->isVisible() || area_->layoutDirection() != Qt::RightToLeft) return;
                // An overflow popup opened between the layout passes already
                // reflects its viewport; don't invalidate it by scrolling now.
                if(auto* popup = QApplication::activePopupWidget()) {
                    auto* anchor = popup->parentWidget();
                    if(anchor && anchor->parentWidget() == bar_) return;
                }
                auto* focus = QApplication::focusWidget();
                QToolButton* checked = nullptr;
                auto* layout = area_->widget()->layout();
                for(int i = 0; i < layout->count(); ++i) {
                    auto* segment = qobject_cast<QToolButton*>(layout->itemAt(i)->widget());
                    if(!segment) continue;
                    if(focus && (segment == focus || segment->isAncestorOf(focus))) {
                        reveal(segment);
                        return;
                    }
                    if(segment->isChecked()) checked = segment;
                }
                if(checked) reveal(checked);
            });
        });
    }

    void scheduleUpdate() {
        if(pending_) return;
        pending_ = true;
        QTimer::singleShot(0, this, [this] {
            pending_ = false;
            sync();
        });
    }

    // libfm's PathBar keeps the crumbs that were ahead of the current one whenever the path goes to an ancestor, whatever made it go (Back, Up,
    // a typed path, the navigation pane...): the bar went on showing the sub-folder that had just been left (found in 0.2.4). Windows keeps
    // them only when the user clicked (or activated by the keyboard) an earlier crumb of the bar itself: the bar then still reads
    // "pedro > Downloads >" with pedro active (docs/fidelity/address-bar-behavior.md, f84). So a crumb that is activated notes itself
    // (`clicked` is emitted by a click, Space and click(), never by setChecked() from PathBar::setPath, which is what every other
    // navigation uses), and the sync that follows the change of the checked crumb keeps what is ahead only for that crumb. The note is used up
    // by that sync, so a later navigation (Up after the click, Back) shows only the path it reaches. What goes is hidden now and deleted
    // once the layout is done with it.
    void noteActivationOf(QToolButton* segment) {
        if(segment->property("explorerActivationNoted").toBool()) return;
        segment->setProperty("explorerActivationNoted", true);
        connect(segment, &QAbstractButton::clicked, this, [this, button = QPointer<QToolButton>(segment)] { activated_ = button; });
    }

    void dropCrumbsAfterTheCurrentOne(QLayout* layout) {
        QToolButton* checked = nullptr;
        int checkedIndex = -1;
        for(int i = 0; i < layout->count(); ++i) {
            auto* segment = qobject_cast<QToolButton*>(layout->itemAt(i)->widget());
            if(segment && segment->isChecked() && !segment->isHidden()) { checked = segment; checkedIndex = i; }
        }
        if(!checked) return;
        const bool moved = checked != checkedBefore_;
        const bool activatedByTheUser = checked == activated_;
        checkedBefore_ = checked;
        activated_ = nullptr;
        if(!moved || activatedByTheUser) return;
        for(int i = checkedIndex + 1; i < layout->count(); ++i) {
            auto* segment = qobject_cast<QToolButton*>(layout->itemAt(i)->widget());
            if(!segment || segment->isHidden()) continue;
            segment->hide();
            segment->deleteLater();
        }
    }

    void sync() {
        auto* scroll = area_->horizontalScrollBar();
        // The wrapper owns presentation only: libfm still enables the actual
        // button and drives wheel/click. Toggling it must not move the viewport.
        if(endSlot_) endSlot_->setVisible(!area_->isHidden() && scroll->value() < scroll->maximum());
        setGeometry(parentWidget()->rect());

        auto* layout = area_->widget()->layout();
        dropCrumbsAfterTheCurrentOne(layout);
        QToolButton* first = nullptr;
        for(int i = 0; i < layout->count(); ++i) {
            auto* segment = qobject_cast<QToolButton*>(layout->itemAt(i)->widget());
            if(!segment) continue;
            segment->installEventFilter(this);
            noteActivationOf(segment);
            behavior_->adopt(segment);
            // The first crumb carries the Windows-style monochrome root silhouette of the current location (house, picture,
            // globe+monitor, monitor): pcmanfm/exploreraddressicon.cpp, docs/fidelity/icons-clean-d7.md.
            if(i == 0 && bar_->path().isValid()) ExplorerAddressIcon::apply(segment, bar_->path());
            // The crumb right after the icon-only root "/" starts its text where the label that follows the start group does in Windows
            // (its plate begins at the end of the 64 px group and the text 9 px in): 4 px less padding than a crumb in the middle of the path.
            const bool afterRoot = i == 1 && first && BreadcrumbBehavior::isLeadFolders(first);
            if(i >= 1 && segment->property("explorerAfterLead").toBool() != afterRoot) {
                segment->setProperty("explorerAfterLead", afterRoot);
                segment->style()->unpolish(segment); segment->style()->polish(segment); segment->updateGeometry();
            }
            if(i == 0) first = segment;
        }
        behavior_->refresh();
        update();
    }

    Fm::PathBar* bar_;
    BreadcrumbBehavior* behavior_ = nullptr;
    QScrollArea* area_;
    QPointer<QWidget> endSlot_;
    QPointer<QToolButton> end_;
    QPointer<QToolButton> checkedBefore_;   // the crumb that was checked at the last sync
    QPointer<QToolButton> activated_;       // the crumb the user has just clicked/activated, until the sync that follows it
    bool pending_ = false;
    bool rtlRevealPending_ = false;
    int lastValue_ = 0, lastMax_ = 0;   // the scroll bar before the range changes (see the constructor)
};
} // namespace

void explorerPolishAddress(QWidget* pathBar) {
    auto* bar = qobject_cast<Fm::PathBar*>(pathBar);
    if(!bar || bar->findChild<QObject*>(QStringLiteral("explorerAddressWatcher"))) return;
    auto* area = bar->findChild<QScrollArea*>();
    QWidget* buttons = area ? area->widget() : nullptr;
    if(!buttons || !buttons->layout()) return;
    // The pinned libfm-qt exposes no overflow API. Its start/end scrollers
    // are the two direct tool buttons; the actual segments stay in its viewport.
    const auto direct = bar->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly);
    if(direct.size() != 2) return;
    auto* more = direct.first(); auto* end = direct.last();
    auto* endSlot = new QWidget(bar);
    auto policy = endSlot->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    endSlot->setSizePolicy(policy);
    auto* replaced = bar->layout()->replaceWidget(end, endSlot, Qt::FindDirectChildrenOnly);
    if(!replaced) { delete endSlot; return; }
    delete replaced;
    auto* endLayout = new QHBoxLayout(endSlot);
    endLayout->setContentsMargins(0, 0, 0, 0);
    endLayout->addWidget(end); // keep the pointer/signal connections owned by PathBar
    end->show();
    endSlot->hide();
    more->setObjectName(QStringLiteral("explorerPathMore")); more->setArrowType(Qt::NoArrow);
    more->setText(QStringLiteral("\u2026")); more->setToolButtonStyle(Qt::ToolButtonIconOnly); more->setFixedWidth(28);
    more->setIcon(QIcon(new BreadcrumbControlIcon(more, true))); more->setIconSize(QSize(16, 16));
    setupBreadcrumbOverflow(bar, area, more);
    end->setObjectName(QStringLiteral("explorerPathEnd")); end->setArrowType(Qt::NoArrow);
    end->setIcon(QIcon(new BreadcrumbControlIcon(end, false))); end->setIconSize(QSize(16, 16));
    end->setToolButtonStyle(Qt::ToolButtonIconOnly); end->setFixedWidth(24);
    end->setAccessibleName(QObject::tr("Rolar para o fim do caminho"));
    end->setToolTip(end->accessibleName());
    new BreadcrumbSeparators(bar, area, endSlot, end);
}

namespace {
QString applyTokens(QString css, const ExplorerTokens::Chrome& c, bool dark) {
    const QPair<const char*, const char*> map[] = {
        {"window", c.window}, {"stripBg", c.stripBg}, {"stripDivider", c.stripDivider}, {"tabActive", c.tabActive},
        {"tabHover", c.tabHover}, {"rowBg", c.rowBg}, {"rowDivider", c.rowDivider}, {"field", c.field},
        {"fieldHover", c.fieldHover}, {"fieldEditBorder", c.fieldEditBorder}, {"fieldEdit", c.fieldEdit},
        {"accent", c.accent}, {"commandBg", c.commandBg}, {"commandDivider", c.commandDivider}, {"commandSep", c.commandSep},
        {"navHover", c.navHover}, {"navPressed", c.navPressed}, {"cmdHover", c.cmdHover}, {"cmdPressed", c.cmdPressed},
        {"capHover", c.capHover}, {"closeHover", c.closeHover}, {"closePressed", c.closePressed}, {"textSecondary", c.textSecondary},
        {"textDisabled", c.textDisabled}, {"text", c.text}, {"menuBg", c.menuBg}, {"menuBorder", c.menuBorder},
        {"menuHover", c.menuHover}, {"segHover", c.segHover}, {"windowBorder", c.windowBorder},
        {"menuSep", c.menuSep}, {"tipBg", c.tipBg}, {"tipBorder", c.tipBorder}};
    for(const auto& [key, value] : map) css.replace(QLatin1Char('@') + QLatin1String(key) + QLatin1Char('@'), QLatin1String(value));
    css.replace(QStringLiteral("@chevronDown@"), ExplorerIcons::resourcePath(QStringLiteral("chevron-down"), dark));
    // The clean chevron-down draws 4.6x2.3 units of ink inside a 16-unit box (the Fluent one fills its box): at the 8 px the Fluent drawing is
    // asked for it came out 3x2 px at ~1.8:1. The clean box is the glyph scale (kCleanChevronScale) of the 16 px design box, same centre.
    const bool cleanChevron = ExplorerIcons::hasRedrawnArt(QStringLiteral("chevron-down"));
    css.replace(QStringLiteral("@chevronBox@"), cleanChevron ? QString::number(qRound(16 * kCleanChevronScale)) : QStringLiteral("8"));
    css.replace(QStringLiteral("@chevronRight@"), cleanChevron ? QString::number(14 + 4 - qRound(8 * kCleanChevronScale)) : QStringLiteral("14"));
    css.replace(QStringLiteral("@chevronRightNew@"), cleanChevron ? QString::number(13 + 4 - qRound(8 * kCleanChevronScale)) : QStringLiteral("13"));
    css.replace(QStringLiteral("@ejectPaddingLeft@"), QString::number(5 + ExplorerCommandBarModel::kEjectPaddingLeftAskedByUser));   // the bar's 5 px padding + the request
    css.replace(QStringLiteral("@tabClose@"), ExplorerIcons::resourcePath(QStringLiteral("tab-close"), dark));
    css.replace(QStringLiteral("@searchIcon@"), ExplorerIcons::resourcePath(QStringLiteral("search"), dark));
    return css;
}
}  // namespace

QString explorerStyleSheet(bool dark) {
    const auto& c = ExplorerTokens::chrome(dark);
    // Chrome (tokens: measured light / own dark). Geometry: strip 38 (+1 divider painted by TitleBar), address row 48
    // (+1 border), command bar 46 (+1 border); fields 32 px; radii UNMEASURED (partB) use 4 px controls, 8 px tabs/menus.
    const QString chrome = applyTokens(QStringLiteral(R"CSS(
QMainWindow#MainWindow { background:@window@; border:1px solid @windowBorder@; }
QMainWindow#MainWindow[explorerShaped="true"] { background:transparent; border:0; }
QWidget { color:@text@; }
QToolBar { border:0; spacing:4px; background:@window@; }
QToolBar#explorerTitleToolbar, QWidget#explorerTitleBar { background:@stripBg@; padding:0; margin:0; border:0; }
QToolBar#explorerNavigation { min-height:48px; max-height:48px; padding:0 3px; spacing:0; background:@rowBg@; border-bottom:1px solid @rowDivider@; }
QToolBar#explorerCommands { min-height:46px; max-height:46px; background:@commandBg@; padding:0 8px; spacing:0; border-bottom:1px solid @commandDivider@; }
QToolButton { border:0; background:transparent; border-radius:4px; padding:5px; }
QToolButton:hover { background:@cmdHover@; }
QToolButton:pressed, QToolButton:checked { background:@cmdPressed@; }
QToolButton:disabled { color:@textDisabled@; }
QToolBar#explorerCommands QToolButton { padding:0 5px 0 5px; }   /* glyph/label centred on the 36 px plate: VM measured glyph +1 / label +1.5 below the bar centre (bars-alignment.md); was 4px top = 2 px too low */
QToolBar#explorerCommands QToolButton::menu-indicator { image:url(@chevronDown@); width:@chevronBox@px; height:@chevronBox@px; subcontrol-origin:padding; subcontrol-position:right center; right:@chevronRight@px; }
QToolBar#explorerCommands QToolButton[popupMode="2"] { padding-right:20px; }
QToolBar#explorerCommands QToolButton#explorerNew { padding-left:7px; }
QToolBar#explorerCommands QToolButton#explorerNew::menu-indicator { right:@chevronRightNew@px; }
QToolBar#explorerCommands QToolButton#explorerSort { padding-left:11px; }
QToolBar#explorerCommands QToolButton#explorerView { padding-left:12px; }
QToolBar#explorerCommands QToolButton#explorerDetails { padding-left:7px; padding-right:0; }
QToolBar#explorerCommands QToolButton#explorerEject { padding-left:@ejectPaddingLeft@px; }   /* user request: 14 px more on the left than the other buttons' 5 (docs/fidelity/eject-commandbar.md, section on the user request) */
QToolBar#explorerCommands QToolButton#explorerMore { padding-right:5px; }
QToolBar#explorerCommands QToolButton#explorerMore::menu-indicator { image:none; width:0; height:0; }
QToolBar#explorerNavigation QToolButton#explorerAdvanced { padding:0; }
QToolBar#explorerNavigation QToolButton#explorerAdvanced::menu-indicator { image:none; width:0; height:0; }
QToolBar::separator { background:@commandSep@; width:1px; margin:11px 8px; }
QToolBar#explorerNavigation::separator { background:transparent; width:0; margin:0; }
QTabBar#explorerTabs { background:transparent; }
QTabBar#explorerTabs::tab { background:transparent; border:0; border-top-left-radius:8px; border-top-right-radius:8px; padding:0; height:31px; margin:0; min-width:176px; max-width:238px; color:transparent; }
QTabBar#explorerTabs::tab:selected { background:@tabActive@; }
QTabBar#explorerTabs::tab:!selected:hover { background:@tabHover@; }
QTabBar#explorerTabs::close-button { image:url(@tabClose@); width:16px; height:16px; border-radius:4px; subcontrol-position:right; }
QTabBar#explorerTabs::close-button:hover { background:@navHover@; }
QWidget#explorerAddress { background:@field@; border:0; border-radius:4px; }
QWidget#explorerAddress[explorerBarHot="true"] { background:@fieldHover@; }
QWidget#explorerAddress QToolButton { background:transparent; border:0; border-radius:4px; padding:0 33px 0 9px; margin:0; min-height:32px; max-height:32px; color:@text@; }
QWidget#explorerAddress QToolButton[explorerChevron="false"] { padding-right:9px; }
/* the leading crumb (every first crumb: the places, a remote host; the root "/" below): 11 px + the 59 px icon box (the glyph, painted 2 px in by QToolButton = at +13, as in
   Windows, + the room of the chevron plate), the name; QToolButton paints the name 4 px after the icon box and reserves 14, so the right padding is 0 (nothing after the
   name) / 24 (the chevron box) instead of 9 / 33: the name gets the Windows 9 px of room */
QWidget#explorerAddress QToolButton[explorerLead="true"] { padding:0 24px 0 11px; }
QWidget#explorerAddress QToolButton[explorerLead="true"][explorerLeadFolders="true"] { padding:0 0 0 13px; }
QWidget#explorerAddress QToolButton[explorerAfterLead="true"] { padding-left:5px; }
QWidget#explorerAddress QToolButton[explorerLead="true"][explorerChevron="false"] { padding-right:0; }
QWidget#explorerAddress QToolButton[explorerLead="true"][layoutDirection="RightToLeft"] { padding:0 11px 0 24px; }
QWidget#explorerAddress QToolButton[explorerLead="true"][layoutDirection="RightToLeft"][explorerChevron="false"] { padding-left:0; }
QWidget#explorerAddress QToolButton[explorerLead="true"][explorerLeadFolders="true"][layoutDirection="RightToLeft"] { padding:0 13px 0 0; }
QWidget#explorerAddress QToolButton[layoutDirection="RightToLeft"] { padding:0 9px 0 33px; }
QWidget#explorerAddress QToolButton[layoutDirection="RightToLeft"][explorerChevron="false"] { padding-left:9px; }
QWidget#explorerAddress QToolButton[explorerAfterLead="true"][layoutDirection="RightToLeft"] { padding-right:5px; }
QWidget#explorerAddress QToolButton#explorerPathMore, QWidget#explorerAddress QToolButton#explorerPathEnd { padding:0; margin:2px 0; min-height:28px; max-height:28px; }
QWidget#explorerAddress QToolButton#explorerPathMore:hover, QWidget#explorerAddress QToolButton#explorerPathEnd:hover { background-color:@segHover@; }
QWidget#explorerAddress QToolButton#explorerPathMore:pressed, QWidget#explorerAddress QToolButton#explorerPathEnd:pressed { background-color:@navPressed@; }
QWidget#explorerAddress QLineEdit, QLineEdit#explorerAddress { background:@fieldEdit@; border:1px solid @fieldEditBorder@; border-bottom:2px solid @accent@; border-radius:4px; padding:0 8px; min-height:29px; max-height:29px; selection-background-color:@accent@; selection-color:#ffffff; }
QLineEdit#explorerSearch { background:@field@; border:1px solid @field@; border-radius:4px; padding:0 6px 0 10px; color:@text@; selection-background-color:@accent@; selection-color:#ffffff; }
QLineEdit#explorerSearch:hover { background:@fieldHover@; border-color:@fieldHover@; }
QLineEdit#explorerSearch:focus { background:@fieldEdit@; border:1px solid @fieldEditBorder@; border-bottom:2px solid @accent@; }
QMenu { background:@menuBg@; color:@text@; border:1px solid @menuBorder@; border-radius:8px; padding:4px; }
QMenu::item { min-height:22px; padding:4px 28px 4px 12px; border-radius:4px; margin:1px 2px; }
QMenu::item:selected { background:@menuHover@; }
QMenu::item:disabled { color:@textDisabled@; }
QMenu::separator { height:1px; background:@menuSep@; margin:4px 8px; }
)CSS"), c, dark);
    // Not chrome, but no front owns them: application-wide defaults for dialogs/popups. File list rules live in
    // explorerContentStyleSheet() (widget-level sheet on the file view), navigation pane + status bar + splitter in
    // explorerNavStyleSheet() (widget-level sheets), so nothing here may style QWidget#sidePane, QHeaderView, ::item,
    // QStatusBar or QSplitter::handle.
    const QString rest = ExplorerAnimation::themed(QStringLiteral(R"CSS(
QLineEdit { background:#fdfdfd; border:1px solid #dfdfdf; padding:4px 8px; border-radius:4px; selection-background-color:#cce8ff; }
QAbstractItemView { background:white; border:0; selection-background-color:#cce8ff; selection-color:#202020; outline:0; }
)CSS"), dark);
    // The generic QLineEdit rule must not win over the specific chrome ones (equal specificity -> later wins).
    // Clean set: the D6 chevron on the submenu rows of the modern menus. It lives in the window sheet (not in ExplorerAnimation::menuStyleSheet(),
    // which the file context menu carries as its own sheet): menus below the window inherit it, while the classic context menu keeps its own,
    // more specific `QMenu::right-arrow` (measured PNG arrows) and so never sees this one. Known limit: QSS cannot unset an inherited image,
    // so a classic menu whose arrow PNG could not be written (no writable cache dir: arrowImage() empty, no own rule) would show this chevron.
    QString chevron;
    if(ExplorerIcons::hasRedrawnArt(QStringLiteral("menu-chevron-right")))
        chevron = QStringLiteral("QMenu::right-arrow { image:url(%1); width:16px; height:16px; }").arg(ExplorerIcons::resourcePath(QStringLiteral("menu-chevron-right"), dark));
    return rest + chrome + chevron + ExplorerTransient::tooltipStyleSheet(dark);   // L7: measured tooltip (colour, border, radius, padding per kind)
}
QString explorerStyleSheet() { return explorerStyleSheet(ExplorerAnimation::darkMode()); }

ViewFrame* MainWindow::viewFrameForTabBar(TabBar* tabBar) {
    for(int i=0;i<ui.viewSplitter->count();++i) {
        auto* frame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i));
        if(frame && frame->getTabBar() == tabBar) return frame;
    }
    return nullptr;
}

void MainWindow::compressSelectedToZip() {
    if(auto* page = currentPage()) compressSelectionToZip(this, page->path(), page->selectedFiles());
}

void MainWindow::updateExplorerSearch() {
    if(explorerSearch_ && currentPage()) {
        const QSignalBlocker blocker(explorerSearch_);
        explorerSearch_->setText(currentPage()->getFilterStr());
        syncSearchClearVisibility(explorerSearch_);   // the blocker above also muted textChanged, the clear action's only trigger
        explorerSearch_->setPlaceholderText(tr("Pesquisar em %1").arg(currentPage()->title()));
    }
}

void MainWindow::updateExplorerDeleteLabel() {
    // Inside the trash the Delete action removes items permanently (it never trashes again).
    TabPage* page = currentPage();
    const bool inTrash = page && page->path() && page->path().hasUriScheme("trash");
    const bool trash = static_cast<Application*>(qApp)->settings().useTrash() && !inTrash;
    const QString label = trash ? tr("Mover para a Lixeira") : tr("Excluir");
    ui.actionDelete->setToolTip(label);
    if(auto* button = findChild<QToolButton*>(QStringLiteral("explorerDelete"))) {
        button->setToolTip(label); button->setAccessibleName(label);
    }
}

void MainWindow::syncExplorerFilter() {
    auto* page = currentPage();
    auto* home = page && page->isHomePage() ? page->homePage() : nullptr;
    if(!explorerFilterAction_) return;
    explorerFilterAction_->setVisible(home != nullptr);
    if(!home) return;
    explorerFilter_->setType(home->typeFilter());
    connect(home, &ExplorerHomePage::typeFilterChanged, this, &MainWindow::syncExplorerFilter, Qt::UniqueConnection);
}

void MainWindow::openExplorerFilterMenu() {
    auto* page = currentPage();
    auto* home = page && page->isHomePage() ? page->homePage() : nullptr;
    if(!home || !explorerFilter_) return;
    if(!explorerFilterPopup_) {
        explorerFilterPopup_ = new ExplorerHomeFilterPopup(this);
        connect(explorerFilterPopup_, &ExplorerHomeFilterPopup::closed, explorerFilter_, [this] { explorerFilter_->setMenuOpen(false); });
        connect(explorerFilterPopup_, &ExplorerHomeFilterPopup::typeChosen, this, [this](int type) {
            if(auto* current = currentPage(); current && current->isHomePage()) current->homePage()->setTypeFilter(HomeTypeFilter(type));
        });
    }
    explorerFilterPopup_->setType(home->typeFilter());
    explorerFilter_->setMenuOpen(true);
    explorerFilterPopup_->popupBelow(explorerFilter_);
}

void MainWindow::applyExplorerTheme() {
    const bool dark = ExplorerAnimation::darkMode();
    const QString iconSet = ExplorerIcons::iconSetName();   // fluent <-> windows (Application::setWindowsIconTheme sends ThemeChange)
    if(dark == explorerDark_ && iconSet == explorerIconSet_) return;
    explorerDark_ = dark;
    explorerIconSet_ = iconSet;
    ExplorerIcons::installTheme();   // views/places follow with the matching generated icon theme (the stylesheet below embeds icon files)
    setStyleSheet(explorerStyleSheet());
    for(auto* button : findChildren<QToolButton*>()) {
        if(!button->styleSheet().isEmpty()) ExplorerAnimation::styleButton(button);
        button->update();   // icons repaint with the new ink (they read the scheme when painted)
    }
    for(auto* menu : findChildren<QMenu*>()) {
        if(menu->objectName() == QLatin1String("explorerMoreMenu")) static_cast<ExplorerMoreMenu*>(menu)->applyStyle();
        else if(menu->property("explorerCommandMenu").toBool()) ExplorerAnimation::styleCommandMenu(menu);
        else if(!menu->styleSheet().isEmpty()) menu->setStyleSheet(ExplorerAnimation::menuStyleSheet());   // the sheet only: the motion kind stays
    }
    if(explorerSearch_) { syncSearchActions(explorerSearch_); explorerSearch_->update(); }
    applyExplorerNavStyle(ui.sidePane, ui.statusbar, dark);   // nav front
    if(ui.splitter) ui.splitter->setStyleSheet(QStringLiteral("QSplitter::handle { background:%1; width:1px; }").arg(explorerNavTokens(dark).splitter.name()));   // same rule as setupExplorerNav()
    // The window icon is the application's own and does not follow the icon theme (setupExplorerChrome): nothing to refresh here.
}

void MainWindow::setupExplorerChrome() {
    setWindowFlag(Qt::FramelessWindowHint); setContentsMargins(1,1,1,1); setMinimumSize(760,420);
    if(!explorerInstallFonts()) setFont(QFont(QStringLiteral("Noto Sans"),ExplorerTokens::kFontPointSize));   // Selawik 9 pt = application font when embedded
    setWindowIcon(ExplorerAppIcon::icon());   // the taskbar / Alt+Tab picture: the app's icon, not the folder of the icon theme
    explorerDark_ = ExplorerAnimation::darkMode();
    explorerIconSet_ = ExplorerIcons::iconSetName();
    // QToolBar caches style-derived layout metrics at polish time.
    ui.toolBar->setObjectName(QStringLiteral("explorerNavigation"));
    auto* commands = new CommandToolBar(this);
    explorerCommands_ = commands;
    explorerCommands_->setObjectName(QStringLiteral("explorerCommands"));
    ExplorerWindowShapeController::attach(this, static_cast<Application*>(qApp)->settings().roundedWindowCorners());   // before the stylesheet: it reads [explorerShaped]
    setStyleSheet(explorerStyleSheet());
    new FrameController(this);
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { applyExplorerTheme(); });
    // Windows-style: Ctrl+E reaches the folder filter, F6 the address bar (Ctrl+L/Alt+D/F4/Ctrl+F stay upstream).
    connect(new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_E),this), &QShortcut::activated, this, [this] { explorerSearch_->setFocus(); explorerSearch_->selectAll(); });
    connect(new QShortcut(QKeySequence(Qt::Key_F6),this), &QShortcut::activated, this, &MainWindow::focusPathEntry);
    ui.menubar->hide(); ui.actionMenu_bar->setVisible(false);
    ui.toolBar->clear();
    ui.toolBar->setFixedHeight(49); ui.toolBar->setIconSize(QSize(18,18)); ui.toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    auto nav = [this](QAction* action,const char* name,const char* glyph,const QString& label) {
        action->setIcon(icon(glyph)); action->setToolTip(label); action->setText(label); ui.toolBar->addAction(action);
        auto* b = qobject_cast<QToolButton*>(ui.toolBar->widgetForAction(action));
        b->setObjectName(QString::fromLatin1(name)); b->setAccessibleName(label); ExplorerAnimation::styleButton(b); b->setFixedSize(48,36);   // 48 px pitch; the 32 px hover plate comes from transparent side borders (ExplorerAnimation)
        if(action == ui.actionGoBack || action == ui.actionGoForward) {
            b->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(b,&QToolButton::customContextMenuRequested,this,&MainWindow::onBackForwardContextMenu);
        }
    };
    nav(ui.actionGoBack,"explorerBack","back",tr("Voltar")); nav(ui.actionGoForward,"explorerForward","forward",tr("Avançar"));
    nav(ui.actionGoUp,"explorerUp","up",tr("Uma pasta acima")); nav(ui.actionReload,"explorerRefresh","refresh",tr("Atualizar"));
    if(auto* page = currentPage()) {   // a page that was already showing when the chrome came up keeps the name of its own Up (updateUIForCurrentPage ran before the button existed)
        const QString up = ExplorerAddressIcon::upToolTip(page->path());
        ui.actionGoUp->setToolTip(up);
        if(auto* b = qobject_cast<QToolButton*>(ui.toolBar->widgetForAction(ui.actionGoUp))) b->setAccessibleName(up);
    }
    // Keep the four navigation hit targets on a 48 px pitch; the address
    // field is inserted before actionGo, after this extra inset.
    auto* addressInset = new QWidget(ui.toolBar);
    addressInset->setFixedWidth(6);
    ui.toolBar->addWidget(addressInset);
    ui.toolBar->addAction(ui.actionGo); ui.actionGo->setVisible(false);
    explorerSearch_ = new QLineEdit(this); explorerSearch_->setObjectName(QStringLiteral("explorerSearch"));
    // Label matches Windows ("Pesquisar em <pasta>"), behaviour stays the LOCAL name filter of the current folder (no recursive
    // search): the tooltip says so and recursive search remains "Buscar arquivos" in the advanced menu.
    explorerSearch_->setPlaceholderText(tr("Pesquisar em %1").arg(tr("esta pasta"))); explorerSearch_->setAccessibleName(tr("Filtrar arquivos nesta pasta"));
    explorerSearch_->setToolTip(tr("Filtro local por nome nesta pasta. Para pesquisa recursiva, use Buscar arquivos no menu avançado."));
    explorerSearch_->setFixedSize(kSearchWidth,ExplorerTokens::kFieldHeight);
    syncSearchActions(explorerSearch_);   // magnifier + the clear button of the active set
    auto* searchHost = new QWidget(ui.toolBar);
    auto* searchLayout = new QHBoxLayout(searchHost);
    searchLayout->setContentsMargins(kRowGap, 0, kRowGap, 0);
    searchLayout->setSizeConstraint(QLayout::SetFixedSize);
    searchLayout->addWidget(explorerSearch_);
    ui.toolBar->addWidget(searchHost);
    connect(explorerSearch_, &QLineEdit::textChanged, this, [this](const QString& text) {
        if(auto* page = currentPage()) {
            page->setFilterStr(text);
            page->applyFilter();
        }
    });
    auto* titleToolbar = new QToolBar(this); titleToolbar->setObjectName(QStringLiteral("explorerTitleToolbar"));
    titleToolbar->setMovable(false); titleToolbar->setFloatable(false); titleToolbar->setFixedHeight(ExplorerTokens::kStripHeight + 1);
    auto* tabs = activeViewFrame_->getTabBar(); activeViewFrame_->layout()->removeWidget(tabs);
    auto* titleBar = new TitleBar(titleToolbar,tabs,ui.actionNewTab); explorerTitle_ = titleBar; explorerTitle_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    titleToolbar->addWidget(explorerTitle_); insertToolBar(ui.toolBar,titleToolbar); insertToolBarBreak(ui.toolBar);
    explorerCommands_->setMovable(false); explorerCommands_->setFloatable(false); explorerCommands_->setFixedHeight(ExplorerTokens::kCommandBarHeight + 1); explorerCommands_->setIconSize(QSize(20,20));
    namespace CB = ExplorerCommandBarModel;
    static_cast<CommandToolBar*>(commands)->onResized = [this] { syncExplorerCommandBar(); };
    const auto divider = [this] { return explorerCommands_->addWidget(new CommandDivider(explorerCommands_)); };
    // wave 34: every button of the bar is known by its model id, to show/hide/enable it when the folder or the selection changes
    const auto reg = [this](CB::Id id, QAbstractButton* button, QAction* action) {
        explorerCommandButtons_.insert(int(id), button);
        explorerCommandActions_.insert(int(id), action);
    };
    auto command = [commands](QAction* action,const char* name,const char* glyph,const QString& label) {
        const QString g = QString::fromLatin1(glyph);
        action->setIcon(g == QLatin1String("cut") || g == QLatin1String("copy") || g == QLatin1String("rename") || g == QLatin1String("share") ? accentIcon(glyph) : icon(glyph));
        action->setToolTip(label); commands->addAction(action);
        auto* b = qobject_cast<QToolButton*>(commands->widgetForAction(action));
        b->setObjectName(QString::fromLatin1(name)); b->setAccessibleName(label); ExplorerAnimation::styleButton(b);
        scaleCommandGlyph(b, action);   // wave 19: glyph at kCommandGlyphScale (-15 %); the action keeps the full-size icon for the menus
        commands->addOperationButton(b);
    };
    auto menuButton = [this](QMenu* menu, const char* name, const QIcon& glyph, const QString& label, int width, bool standardStyle = true, bool iconColumn = true, bool inCommands = true) {
        if(standardStyle) { if(iconColumn) ExplorerAnimation::styleCommandMenu(menu); else ExplorerAnimation::styleMenu(menu); }
        ExplorerPopupMotion::attach(menu, ExplorerPopupMotion::Kind::CommandMenu);   // every drop-down of the bar fades in and out (VM)
        auto* b = new QToolButton(explorerCommands_); b->setObjectName(QString::fromLatin1(name)); b->setIcon(commandGlyph(glyph));   // wave 19: -15 % glyph
        b->setIconSize(QSize(20,20)); ExplorerAnimation::styleButton(b);
        b->setText(label); b->setAccessibleName(label); b->setToolTip(label); b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); b->setPopupMode(QToolButton::InstantPopup);
        b->setMenu(menu); b->setMinimumWidth(width); b->setFixedHeight(ExplorerTokens::kCommandBarHeight-10);
        if(inCommands) b->setProperty("explorerBarAction", QVariant::fromValue(static_cast<QObject*>(explorerCommands_->addWidget(b))));
        return b;
    };
    // 96 dpi group spacing from A11; minimums leave room for wider translations.
    const auto regMenu = [&](CB::Id id, QToolButton* b) { reg(id, b, static_cast<QAction*>(b->property("explorerBarAction").value<QObject*>())); };
    const auto regAction = [&](CB::Id id, QAction* a) { reg(id, qobject_cast<QToolButton*>(explorerCommands_->widgetForAction(a)), a); };
    regMenu(CB::Id::New, menuButton(ui.menuCreateNew,"explorerNew",QIcon(new CommandIcon(CommandGlyph::New)),tr("Novo"),90)); explorerCommandDividers_ << divider();
    {   // the Windows "Novo" rows (shared with the context menus); "Pasta" / "Documento de Texto" stay the window's actions (shortcuts, slots)
        QPointer<MainWindow> self(this);
        const auto view = [self]() -> Fm::FolderView* { TabPage* page = self ? self->currentPage() : nullptr; return page ? page->folderView() : nullptr; };
        ExplorerNewMenu::install(ui.menuCreateNew, ExplorerNewMenu::Target{view, [view] { Fm::FolderView* v = view(); return v ? v->path() : Fm::FilePath(); },
                                                                           [self]() -> QWidget* { return self.data(); }},
                                 ui.actionNewFolder, ui.actionNewBlankFile);
    }
    command(ui.actionCut,"explorerCut","cut",tr("Recortar")); command(ui.actionCopy,"explorerCopy","copy",tr("Copiar")); command(ui.actionPaste,"explorerPaste","paste",tr("Colar"));
    command(ui.actionRename,"explorerRename","rename",tr("Renomear"));
    regAction(CB::Id::Cut, ui.actionCut); regAction(CB::Id::Copy, ui.actionCopy); regAction(CB::Id::Paste, ui.actionPaste); regAction(CB::Id::Rename, ui.actionRename);
    // "Compartilhar" exists in the measured Windows bar; Linux has no share target, so it is shown disabled (not invented).
    explorerShare_ = new QAction(icon("share"),tr("Compartilhar"),this); explorerShare_->setEnabled(false);
    command(explorerShare_,"explorerShare","share",tr("Compartilhar")); explorerShare_->setToolTip(tr("Compartilhar (indisponível nesta versão)"));
    if(auto* b = qobject_cast<QToolButton*>(explorerCommands_->widgetForAction(explorerShare_))) b->setToolTip(explorerShare_->toolTip());
    regAction(CB::Id::Share, explorerShare_);
    command(ui.actionDelete,"explorerDelete","delete",tr("Mover para a Lixeira")); updateExplorerDeleteLabel(); explorerCommandDividers_ << divider();
    regAction(CB::Id::Delete, ui.actionDelete);
    regMenu(CB::Id::Sort, menuButton(ui.menuSorting,"explorerSort",QIcon(new CommandIcon(CommandGlyph::Sort)),tr("Classificar"),119)); // Hidden/thumbnails live in the View submenu (shared with the toolbar button); drop the duplicates from the parent View menu.
    ui.menu_View_2->addAction(ui.actionShowHidden); ui.menu_View_2->addAction(ui.actionShowThumbnails);
    ui.menu_View->removeAction(ui.actionShowHidden); ui.menu_View->removeAction(ui.actionShowThumbnails);
    regMenu(CB::Id::View, menuButton(ui.menu_View_2,"explorerView",QIcon(new CommandIcon(CommandGlyph::View)),tr("Visualizar"),117));
    // Wave 22: "Filtro", only on Home (VM: no such button on a folder). Hidden until the page asks for it (syncExplorerFilter).
    explorerFilter_ = new ExplorerHomeFilterButton(explorerCommands_);
    explorerFilterAction_ = explorerCommands_->addWidget(explorerFilter_);
    explorerFilterAction_->setVisible(false);
    connect(explorerFilter_, &QAbstractButton::clicked, this, &MainWindow::openExplorerFilterMenu);
    reg(CB::Id::Filter, explorerFilter_, explorerFilterAction_);
    // Wave 34: the buttons that belong to the selection (after a divider that shows only when one of them does). They are created hidden; syncExplorerCommandBar
    // decides. Empty Recycle Bin / Restore... call what the Recycle Bin already does; Set as desktop background and Rotate are the wave 37 actions.
    explorerCommandDividers_ << divider();
    const auto extra = [&](CB::Id id, const char* name, const QIcon& glyph, const QString& tip, const std::function<void()>& run) {
        auto* action = new QAction(glyph, CB::sourceText(id), this);
        action->setToolTip(tip.isEmpty() ? CB::sourceText(id) : tip);
        explorerCommands_->addAction(action);
        auto* b = qobject_cast<QToolButton*>(explorerCommands_->widgetForAction(action));
        b->setObjectName(QString::fromLatin1(name)); b->setAccessibleName(CB::sourceText(id)); b->setToolTip(action->toolTip());
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); b->setIconSize(QSize(20,20)); b->setMinimumWidth(CB::measuredWidth(id)); b->setFixedHeight(ExplorerTokens::kCommandBarHeight-10);
        ExplorerAnimation::styleButton(b);
        scaleCommandGlyph(b, action);
        action->setVisible(false);
        if(run) connect(action, &QAction::triggered, this, [run] { run(); });
        reg(id, b, action);
        return action;
    };
    extra(CB::Id::EmptyTrash, "explorerEmptyTrash", icon("delete"), QString(), [this] { ExplorerFilePrompts::emptyTrash(Fm::FilePath::fromUri("trash:///"), this); });
    extra(CB::Id::RestoreAll, "explorerRestoreAll", QIcon(new CommandIcon(CommandGlyph::Restore)), QString(), [this] { restoreFromTrash(true); });
    extra(CB::Id::RestoreSelected, "explorerRestoreSelected", QIcon(new CommandIcon(CommandGlyph::Restore)), QString(), [this] { restoreFromTrash(false); });
    extra(CB::Id::SetAsBackground, "explorerSetBackground", icon("image"), QString(), [this] { setSelectedImageAsBackground(); });   // wave 37: real (explorerimageactions.cpp); syncExplorerImageActions decides when it is on
    extra(CB::Id::RotateLeft, "explorerRotateLeft", QIcon(new CommandIcon(CommandGlyph::RotateLeft)), QString(), [this] { rotateSelectedImages(true); });
    // "Girar para a direita" never sits on the bar: it is the entry of "···" that fillExplorerMoreLead copies from this action (no widget, so it is not in explorerCommandButtons_)
    explorerRotateRight_ = new QAction(icon("refresh"), CB::sourceText(CB::Id::RotateRight), this);
    explorerRotateRight_->setToolTip(CB::sourceText(CB::Id::RotateRight));
    connect(explorerRotateRight_, &QAction::triggered, this, [this] { rotateSelectedImages(false); });
    explorerCommandActions_.insert(int(CB::Id::RotateRight), explorerRotateRight_);
    extra(CB::Id::ExtractAll, "explorerExtractAll", icon("archive"), QString(), [this] { extractSelectedArchive(); });
    extra(CB::Id::Eject, "explorerEject", seamIcon("eject", QIcon(new CommandIcon(CommandGlyph::Eject))), tr("Ejetar ou remover a unidade ou dispositivo selecionado."), [this] { ejectFromCommandBar(); });   // the Windows tooltip
    divider();   // before "···": the VM has it in every folder (the matrix' own divider flags only mark the wider gaps), after the selection group as well
    auto* moreMenu = new ExplorerMoreMenu(explorerCommands_);
    auto* more = menuButton(moreMenu, "explorerMore", icon("more"), tr("Ver mais"), ExplorerTokens::kMoreButtonWidth, false);   // wave 19 (B): measured 40 x 36 plate, "Ver mais" like the Windows tooltip
    more->setToolButtonStyle(Qt::ToolButtonIconOnly);
    more->setFixedWidth(ExplorerTokens::kMoreButtonWidth);
    more->setIcon(QIcon(new MoreDotsIcon));   // the measured dots at their final size: not scaled by kCommandGlyphScale (menuButton wrapped the stock icon)
    more->setFocusPolicy(Qt::StrongFocus);
    moreMenu->setAnchor(more);
    regMenu(CB::Id::More, more);
    // Wave 19: "Menu avançado" at the top-left of the title strip, before the first tab (Chrome's tab-search position). Same menu as before (the legacy
    // application menu, styled like every plain menu); it opens below the button. It is the FIRST stop of the focus chain (explicitly: see setTabOrder below);
    // the old explicit "search -> chevron" order is gone.
    auto* advanced = new TabMenuButton(titleBar);
    advanced->setObjectName(QStringLiteral("explorerAdvanced"));
    advanced->setAccessibleName(tr("Menu avançado")); advanced->setToolTip(tr("Menu avançado"));
    ExplorerAnimation::styleMenu(ui.actionMenu->menu());
    advanced->setMenu(ui.actionMenu->menu());
    advanced->watchMenu(ui.actionMenu->menu());
    titleBar->setLeadingButton(advanced);
    // w20 (C1): FIRST stop of the Tab chain (before Back), as the comment above and the Windows order say. Being created after the command bar it was the LAST one;
    // the chain starts right after the window itself.
    // (QWidget::setTabOrder ignores a first widget without a focus policy, which a window has: give it one for the call.) Applied again once the event loop
    // runs: the view and the pages created afterwards must not slip in before it.
    const auto firstStop = [this, advanced] {
        const Qt::FocusPolicy policy = focusPolicy();
        setFocusPolicy(Qt::StrongFocus);
        QWidget::setTabOrder(this, advanced);
        setFocusPolicy(policy);
    };
    firstStop();
    QTimer::singleShot(0, advanced, firstStop);

    auto* zipAction = moreMenu->addAction(moreIcon("compress-to-zip", "more-archive"), tr("Compactar para arquivo ZIP"));
    auto* pinAction = moreMenu->addAction(moreIcon("pin-to-quick-access", "more-pin"), tr("Fixar no Acesso rápido"));
    auto* favoriteAction = moreMenu->addAction(moreIcon("add-to-favorites", "favorites"), tr("Adicionar a favoritos"));
    favoriteAction->setEnabled(false); // No persistent file favorites with an opening surface yet.
    favoriteAction->setToolTip(tr("Favoritos de arquivos ainda não estão disponíveis."));
    auto* pathAction = moreMenu->addAction(moreIcon("copy-as-path", "more-path"), tr("Copiar caminho"));
    moreMenu->setToolTipsVisible(true);
    connect(moreMenu, &QMenu::aboutToShow, this, [this, moreMenu] { fillExplorerMoreLead(moreMenu); });
    connect(moreMenu, &QMenu::aboutToShow, this, [this, moreMenu, zipAction, pinAction, favoriteAction, pathAction] {
        auto* page = currentPage();
        const auto selected = page ? page->selectedFiles() : Fm::FileInfoList{};
        const bool hasSelection = !selected.empty();
        const bool folders = allFolders(selected);
        const bool local = page && page->path() && page->path().isNative();
        moreMenu->setMinimumWidth(hasSelection ? 224 : 190);
        zipAction->setVisible(hasSelection);
        zipAction->setEnabled(local);
        // Home (home:///) has no folder of its own to pin and nothing to show properties of (Windows: "Propriedades" greyed there).
        const bool home = page && page->isHomePage();
        pinAction->setVisible(folders && !home);
        pinAction->setEnabled(local);
        if(auto* properties = moreMenu->findChild<QAction*>(QStringLiteral("explorerMoreProperties"))) properties->setEnabled(!home);
        favoriteAction->setVisible(!folders);
        pathAction->setVisible(hasSelection);
    });
    connect(zipAction, &QAction::triggered, this, [this] {
        if(auto* page = currentPage()) compressSelectionToZip(this, page->path(), page->selectedFiles());
    });
    connect(pinAction, &QAction::triggered, this, [this] {
        if(auto* page = currentPage()) {
            const auto selected = page->selectedFiles();
            if(selected.empty()) pinFolder(*bookmarks_, page->path());
            else if(allFolders(selected)) for(const auto& file : selected) pinFolder(*bookmarks_, file->path());
        }
    });
    connect(pathAction, &QAction::triggered, this, [this] {
        if(auto* page = currentPage()) {
            const auto paths = page->selectedFilePaths();
            if(paths.size() == 1) on_actionCopyFullPath_triggered();
            else if(!paths.empty()) {
                QStringList text;
                for(const auto& path : paths) text.append(QString::fromUtf8(path.toString().get()));
                QApplication::clipboard()->setText(text.join(QLatin1Char('\n')), QClipboard::Clipboard);
            }
        }
    });
    moreMenu->addSeparator();
    // Proxies retain the original QActions (and their shortcuts) in the original menus.
    const auto proxy = [moreMenu](const char* cleanName, const char* glyph, const QString& text, QAction* source) {
        auto* action = moreMenu->addAction(moreIcon(cleanName, glyph), text);
        QObject::connect(action, &QAction::triggered, source, &QAction::trigger);
    };
    proxy("select-all", "more-all", tr("Selecionar tudo"), ui.actionSelectAll);
    proxy("select-none", "more-clear", tr("Limpar seleção"), ui.actionDeselectAll);
    proxy("invert-selection", "more-invert", tr("Inverter seleção"), ui.actionInvertSelection);
    moreMenu->addSeparator();
    auto* propertiesAction = moreMenu->addAction(moreIcon("properties", "more-properties"), tr("Propriedades"));
    propertiesAction->setObjectName(QStringLiteral("explorerMoreProperties"));
    connect(propertiesAction, &QAction::triggered, this, [this] {
        if(auto* page = currentPage(); page && !page->selectedFiles().empty()) on_actionFileProperties_triggered();
        else on_actionFolderProperties_triggered();
    });
    const auto moreOptions = [this] {
        showExplorerFolderOptions(this); // "Opções de Pasta"; the legacy Preferences stay in the ⌄ menu (actionPreferences)
    };
    connect(moreMenu->addAction(moreIcon("settings", "more-options"), tr("Opções")), &QAction::triggered, this, moreOptions);
    auto* spacer = new QWidget(explorerCommands_); spacer->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred); explorerCommands_->addWidget(spacer);
    // No separate "Propriedades" button (A11 has none): the QActions stay in the context menus and on Alt+Enter.
    // "Detalhes" shows/hides the details pane (explorerdetailspane.cpp makes the action checkable, adds Alt+Shift+P and the tooltip).
    explorerDetails_ = new QAction(seamIcon("panel-details", QIcon(new CommandIcon(CommandGlyph::Details))),tr("Detalhes"),this);
    explorerCommands_->addAction(explorerDetails_);
    if(auto* b = qobject_cast<QToolButton*>(explorerCommands_->widgetForAction(explorerDetails_))) {
        scaleCommandGlyph(b, explorerDetails_);
        b->setObjectName(QStringLiteral("explorerDetails")); b->setProperty("plainChecked", true); b->setAccessibleName(tr("Detalhes")); b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setIconSize(QSize(20,20)); b->setMinimumWidth(92); b->setFixedHeight(ExplorerTokens::kCommandBarHeight-10); ExplorerAnimation::styleButton(b);
        reg(CB::Id::Details, b, explorerDetails_);
    }
    addToolBarBreak(Qt::TopToolBarArea); addToolBar(Qt::TopToolBarArea,explorerCommands_);
    setupExplorerDetails();
    ui.statusbar->setSizeGripEnabled(false); ui.splitter->setHandleWidth(1); ui.splitter->setSizes({180,924}); ui.sidePane->setIconSize(QSize(16,16));
    if(auto* combo = ui.sidePane->findChild<QComboBox*>()) combo->hide();
    if(auto* layout = ui.sidePane->layout()) layout->setContentsMargins(0,0,0,0);
    setupExplorerNav(ui.sidePane, ui.splitter);   // nav front: Windows-like places tree (replaces ExplorerPlacesDelegate)
    applyExplorerNavStyle(ui.sidePane, ui.statusbar, ExplorerAnimation::darkMode());
    connect(ui.sidePane, &Fm::SidePane::modeChanged, this, [this] { QTimer::singleShot(0, this, [this] { setupExplorerNav(ui.sidePane, nullptr); }); });
}

// ---- Wave 34: the command bar by nature of folder and selection ------------------------------------------------------------------------------------------------
namespace {
namespace CB = ExplorerCommandBarModel;
bool isImageInfo(const Fm::FileInfo& file) {
    const auto type = file.mimeType();
    return type && QByteArray(type->name()).startsWith("image/");
}
bool isZipInfo(const Fm::FileInfo& file) {
    const auto type = file.mimeType();
    if(!type) return false;
    const QByteArray name(type->name());
    return name == "application/zip" || name == "application/x-zip-compressed" || name == "application/x-zip";
}
}

CB::Context MainWindow::explorerCommandContext() {
    CB::Context c;
    c.pasteable = true;   // the app has always enabled Paste on a writable folder whatever the clipboard holds: the model only decides WHERE it may be on
    // The width the buttons really take (icon-only ones: their pitch less the 8 px gap the model adds), so the order of retreat follows this bar and not the VM's.
    for(auto it = explorerCommandButtons_.cbegin(); it != explorerCommandButtons_.cend(); ++it) {
        QAbstractButton* b = it.value();
        if(!b) continue;
        const CB::Id id = CB::Id(it.key());
        const bool iconOnly = id >= CB::Id::Cut && id <= CB::Id::Delete;
        c.widths[it.key()] = iconOnly ? qMax(1, b->minimumWidth() - 8) : qMax(b->minimumWidth(), b->sizeHint().width());
    }
    // before the first layout the bar is as wide as its hint: no opinion about the width until the window gave it a real one
    c.width = explorerCommands_ && explorerCommands_->width() >= 600 ? explorerCommands_->width() : 0;
    explorerEjectIds_.clear();
    explorerEjectSourceOfIds_ = nullptr;
    TabPage* page = currentPage();
    if(!page) return c;
    const Fm::FilePath path = page->path();
    if(page->isHomePage()) {
        c.place = CB::Place::Home;
        if(auto* home = page->homePage()) c.selected = home->selectedCount();
        return c;
    }
    const auto takeEject = [&](const ExplorerEjectTarget::Target& t, ExplorerComputerSource* source) {
        c.ejectable = t.ejectable;
        c.removableDisk = t.drives.size() == 1 && t.drives.first().kind == ExplorerDriveEntry::Removable;
        c.atMediaRoot = t.atRoot;
        if(!t.ejectable) return;
        for(const ExplorerDriveEntry& e : t.drives) explorerEjectIds_ << e.id;
        explorerEjectSourceOfIds_ = source;
    };
    if(page->isComputerPage()) {
        c.place = CB::Place::Computer;
        if(auto* computer = page->computerPage()) {
            c.selected = computer->selectedCount();
            c.drivesSelected = c.selected;
            takeEject(ExplorerEjectTarget::ofSelection(computer->selectedEntries()), computer->source());
        }
        c.canRename = false;   // the app has no "set the label of a drive"
        return c;
    }
    const auto files = page->selectedFiles();
    c.selected = int(files.size());
    c.allImages = !files.empty();
    c.canRename = false;
    for(const auto& file : files) {
        if(file->isDir()) c.hasFolder = true;
        if(!isImageInfo(*file)) c.allImages = false;
        if(file->canSetName()) c.canRename = true;
    }
    c.singleArchive = files.size() == 1 && isZipInfo(*files.front());
    if(path && path.hasUriScheme("trash")) {
        c.place = CB::Place::Trash;
        if(c.selected > 0) c.trashEmpty = false;
        else if(explorerTrashFull_ >= 0) c.trashEmpty = explorerTrashFull_ == 0;   // the navigation pane's monitor of trash:/// (one monitor, one source)
        else c.trashEmpty = !(page->folder() && page->folder()->isLoaded() && !page->folder()->isEmpty());
    }
    else if(path && path.hasUriScheme("network")) c.place = CB::Place::Network;
    else if(path && path.isNative() && !path.parent()) c.place = CB::Place::DriveRoot;
    else c.place = CB::Place::Folder;
    if(c.place == CB::Place::Folder || c.place == CB::Place::DriveRoot) {
        if(ExplorerComputerSource* source = explorerEjectSource()) takeEject(ExplorerEjectTarget::ofFolder(source->entries(), path), source);
    }
    return c;
}

ExplorerComputerSource* MainWindow::explorerEjectSource() {
    // Created at the first folder the bar looks at, never at startup of a window that stays in Home; no capacity queries (GIO source). Never ejects by itself.
    if(!explorerEjectSource_) {
        explorerEjectSource_ = explorerCreateEjectSource(this);
        connect(explorerEjectSource_, &ExplorerComputerSource::changed, this, [this] { QTimer::singleShot(0, this, [this] { updateSelectedActions(); }); });
        connect(explorerEjectSource_, &ExplorerComputerSource::ejected, this, [this](const QString& uri) {
            // Windows closes the Explorer window that was inside the drive; this window goes to This PC instead (closing the last window would end the app)
            TabPage* page = currentPage();
            const Fm::FilePath root = uri.isEmpty() ? Fm::FilePath() : Fm::FilePath::fromUri(uri.toUtf8().constData());
            if(page && root && page->path() && (page->path() == root || root.isParentOf(page->path()))) chdir(Fm::FilePath::fromUri("computer:///"));
        });
        connect(explorerEjectSource_, &ExplorerComputerSource::operationFailed, this, [this](const ExplorerNetErrors::Input& input, std::function<void()> retry) {
            if(TabPage* page = currentPage()) page->errorPresenter()->report(input, std::move(retry));
        });
    }
    return explorerEjectSource_;
}

void MainWindow::ejectFromCommandBar() {
    // The drives were decided by the last explorerCommandContext(); the call is the one of the context menu of This PC (source->eject(id)): the
    // operation is asynchronous (GIO), a failure comes back through operationFailed() and is shown by the tab's non-modal box.
    ExplorerComputerSource* source = explorerEjectSourceOfIds_;
    const QStringList ids = explorerEjectIds_;
    if(!source) return;
    for(const QString& id : ids) source->eject(id);
}

void MainWindow::syncExplorerCommandBar() {
    if(!explorerCommands_ || explorerCommandButtons_.isEmpty() || explorerCommandSyncing_) return;
    const QScopedValueRollback<bool> guard(explorerCommandSyncing_, true);
    const CB::Context ctx = explorerCommandContext();
    const CB::Layout lay = CB::layout(ctx);
    if(qEnvironmentVariableIsSet("EXPLORER_CMDBAR_DEBUG")) qWarning("cmdbar place=%d sel=%d img=%d zip=%d width=%d bar=%lld overflow=%lld", int(ctx.place), ctx.selected, ctx.allImages, ctx.singleArchive, ctx.width, qint64(lay.bar.size()), qint64(lay.overflow.size()));
    QHash<int, CB::Button> onBar;
    explorerCommandEnabled_.clear();
    for(const CB::Button& b : lay.bar) {
        onBar.insert(int(b.id), b);
        if(lay.measured) explorerCommandEnabled_.insert(int(b.id), b.enabled);   // not measured (Network with an item): the app keeps what it did
    }
    QList<int> overflow;
    for(const CB::Button& b : lay.overflow) overflow << int(b.id);
    explorerOverflowIds_ = overflow;
    explorerOptimizeFormat_ = lay.optimizeFormat;
    explorerSortInMore_ = lay.sortAsSubmenu;
    explorerViewInMore_ = lay.viewAsSubmenu;

    // Visibility: nothing is rebuilt, the actions of the bar are shown and hidden (focus, Tab order and accessible names stay with the buttons).
    bool selectionGroup = false;
    for(auto it = explorerCommandActions_.cbegin(); it != explorerCommandActions_.cend(); ++it) {
        const CB::Id id = CB::Id(it.key());
        if(id == CB::Id::RotateRight) continue;   // no widget on the bar; an invisible QAction would also ignore setEnabled(true) (it only feeds the "···" entry)
        const bool always = id == CB::Id::New || (id >= CB::Id::Cut && id <= CB::Id::Delete) || id == CB::Id::More || id == CB::Id::Details;   // never retreat in this window (min 760 px)
        const bool visible = always || onBar.contains(it.key());
        if(it.value() && it.value()->isVisible() != visible) it.value()->setVisible(visible);
        if(visible && (id == CB::Id::EmptyTrash || id == CB::Id::RestoreAll || id == CB::Id::RestoreSelected || id == CB::Id::SetAsBackground
                       || id == CB::Id::RotateLeft || id == CB::Id::ExtractAll || id == CB::Id::Eject)) selectionGroup = true;
    }
    // Enabled: the generic actions get the model's word through explorerCommandAllows() in updateSelectedActions(); the buttons that are not actions follow it here.
    const auto setButton = [&](CB::Id id, bool enabled) {
        if(QAbstractButton* b = explorerCommandButtons_.value(int(id)); b && b->isEnabled() != enabled) b->setEnabled(enabled);
    };
    if(onBar.contains(int(CB::Id::Sort))) setButton(CB::Id::Sort, onBar[int(CB::Id::Sort)].enabled);
    if(onBar.contains(int(CB::Id::New))) setButton(CB::Id::New, onBar[int(CB::Id::New)].enabled && ui.menuCreateNew->isEnabled());
    for(CB::Id id : {CB::Id::EmptyTrash, CB::Id::RestoreAll, CB::Id::RestoreSelected, CB::Id::Eject}) {
        if(QAction* a = explorerCommandActions_.value(int(id)); a && a->isEnabled() != true) a->setEnabled(true);
    }
    if(QAction* a = explorerCommandActions_.value(int(CB::Id::ExtractAll)); a && onBar.contains(int(CB::Id::ExtractAll))) {
        auto* archiver = Fm::Archiver::defaultArchiver();
        const bool can = archiver && archiver->canExtractArchivesTo() && ctx.selected == 1;
        a->setEnabled(can);
        a->setToolTip(can ? CB::sourceText(CB::Id::ExtractAll) : tr("Extrair tudo (nenhum programa de arquivos compactados instalado)"));
        if(QAbstractButton* b = explorerCommandButtons_.value(int(CB::Id::ExtractAll))) b->setToolTip(a->toolTip());
    }
    syncExplorerImageActions(lay, ctx);   // wave 37: Set as desktop background / Rotate (enabled by what can really be done with the selection)
    // Dividers: after New; after Delete while Sort/View follow; before the group of the selection.
    if(explorerCommandDividers_.size() == 3) {
        const bool second = onBar.contains(int(CB::Id::Sort)) || onBar.contains(int(CB::Id::View));
        const bool flags[3] = {true, second, selectionGroup};
        for(int i = 0; i < 3; ++i) if(explorerCommandDividers_[i]->isVisible() != flags[i]) explorerCommandDividers_[i]->setVisible(flags[i]);
    }
}

void MainWindow::fillExplorerMoreLead(QMenu* menu) {
    for(QAction* a : std::as_const(explorerMoreLead_)) { menu->removeAction(a); delete a; }
    explorerMoreLead_.clear();
    QAction* first = menu->actions().value(0);
    const auto add = [&](QAction* a) { menu->insertAction(first, a); explorerMoreLead_ << a; };
    const auto submenu = [&](CB::Id id, QMenu* sub) {
        auto* a = new QAction(CB::sourceText(id), menu);
        a->setMenu(sub);
        add(a);
    };
    if(explorerSortInMore_) submenu(CB::Id::Sort, ui.menuSorting);
    if(explorerViewInMore_) submenu(CB::Id::View, ui.menu_View_2);
    for(int id : std::as_const(explorerOverflowIds_)) {
        QAction* bar = explorerCommandActions_.value(id);
        if(!bar) continue;
        auto* a = new QAction(bar->icon(), CB::sourceText(CB::Id(id)), menu);
        a->setEnabled(bar->isEnabled() || CB::Id(id) == CB::Id::Eject);   // Ejetar is always enabled when it exists (VM)
        a->setToolTip(bar->toolTip());
        connect(a, &QAction::triggered, bar, &QAction::trigger);
        add(a);
    }
    if(!explorerMoreLead_.isEmpty()) {
        auto* separator = new QAction(menu);
        separator->setSeparator(true);
        add(separator);
    }
    if(explorerOptimizeFormat_) {   // VM: "Otimizar" and "Formatar" for a removable disk; the app has neither (formatting is destructive, trimming needs a privileged tool): dimmed, honest
        const auto missing = [&](const QString& text, const QString& tip) {
            auto* a = new QAction(text, menu);
            a->setEnabled(false);
            a->setToolTip(tip);
            add(a);
        };
        missing(tr("Otimizar"), tr("Otimizar (indisponível nesta versão)"));
        missing(tr("Formatar"), tr("Formatar (indisponível nesta versão)"));
        auto* separator = new QAction(menu);
        separator->setSeparator(true);
        add(separator);
    }
}

void MainWindow::restoreFromTrash(bool all) {
    TabPage* page = currentPage();
    if(!page || !page->path() || !page->path().hasUriScheme("trash")) return;
    Fm::FilePathList paths;
    if(all) {
        if(page->folder()) for(const auto& file : page->folder()->files()) paths.push_back(file->path());
    }
    else paths = page->selectedFilePaths();
    if(!paths.empty()) Fm::FileOperation::unTrashFiles(paths, this);   // what the context menu's Restaurar calls (libfm asks about conflicts itself)
}

void MainWindow::extractSelectedArchive() {
    // "Extrair tudo": the system archiver, into a NEW folder beside the file named after it (nothing is overwritten; a taken name gets " (n)").
    TabPage* page = currentPage();
    auto* archiver = Fm::Archiver::defaultArchiver();
    if(!page || !archiver || !archiver->canExtractArchivesTo()) return;
    const auto files = page->selectedFiles();
    if(files.size() != 1 || !files.front()->path().isNative()) return;
    const QFileInfo zip(QString::fromUtf8(files.front()->path().localPath().get()));
    const QDir parent = zip.dir();
    QString name = zip.completeBaseName().isEmpty() ? zip.fileName() : zip.completeBaseName();
    QString dest = name;
    for(int n = 1; QFileInfo::exists(parent.filePath(dest)) && n < 1000; ++n) dest = QStringLiteral("%1 (%2)").arg(name).arg(n);
    if(QFileInfo::exists(parent.filePath(dest)) || !parent.mkdir(dest)) return;
    Fm::FilePathList sources;
    sources.push_back(files.front()->path());
    archiver->extractArchivesTo(nullptr, sources, Fm::FilePath::fromLocalPath(parent.filePath(dest).toLocal8Bit().constData()));
}
}
