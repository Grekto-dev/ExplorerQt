// SPDX-License-Identifier: GPL-2.0-or-later
// Windows 11 Propriedades dialog: real functions + measured geometry. Env: HOME/XDG/bus private (set in main()).
#include "application.h"
#include "explorericons.h"
#include "explorercleanicon.h"
#include "explorerproperties.h"
#include "explorertextfit.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/filepropsdialog.h>

#include <QAccessible>
#include <QCheckBox>
#include <QClipboard>
#include <QGuiApplication>
#include <QPointer>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QListWidget>
#include <QSignalSpy>
#include <QAbstractItemView>
#include <QTimer>
#include <QContextMenuEvent>
#include <QTest>
#include <QToolButton>
#include <QTreeWidget>
#include <QWindow>
#include <gio/gio.h>
#include <array>
#include <cmath>
#include <QtMath>
#include <sys/stat.h>
#include <unistd.h>

using namespace PCManFM;
using namespace PCManFM::ExplorerProps;

static const QLocale kBr(QLocale::Portuguese, QLocale::Brazil);

static std::shared_ptr<const Fm::FileInfo> infoFor(const QString& path) {
    GFile* gf = g_file_new_for_path(QFile::encodeName(path).constData());
    GFileInfo* gi = g_file_query_info(gf, "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
    Fm::GFileInfoPtr ptr{gi, false};
    auto fi = std::make_shared<Fm::FileInfo>(ptr, Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData()));
    g_object_unref(gf);
    return fi;
}
static bool touch(const QString& path, const QByteArray& data = {}) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static QDialog* open(const QStringList& paths) {
    Fm::FileInfoList list;
    for(const auto& p : paths) list.push_back(infoFor(p));
    return showExplorerProperties(list, nullptr);
}
template<class T> static T* child(QDialog* d, const char* name) { return d->findChild<T*>(QString::fromLatin1(name)); }

// Read already-painted pixels from the offscreen backing store. QWidget::grab() would force a repaint.
static QImage paintedRegion(QWidget* widget, const QRect& region) {
    if(!widget->isVisible() || region.isEmpty() || !widget->rect().contains(region)) return {};
    auto* top = widget->window();
    const QPoint origin = widget->mapTo(top, region.topLeft());
    return top->screen()->grabWindow(top->winId(), origin.x(), origin.y(), region.width(), region.height()).toImage();
}

// ---- Caixas D5 (checkbox-unchecked/checkbox-checked) e aviso D6 (dialog-warning) ----
static const std::function<void(QWidget*, const QString&)> kDefaultError = prompts().error;   // antes de initTestCase() trocá-lo
static double luminance(const QColor& c) {
    const auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}
static double contrast(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}
static int countRgb(const QImage& image, QRgb rgb) {
    int n = 0;
    for(int y = 0; y < image.height(); ++y)
        for(int x = 0; x < image.width(); ++x) n += (image.pixel(x, y) & 0xffffff) == (rgb & 0xffffff);
    return n;
}
// The 13x13 box ClassicCheck owns, in the check box's logical coordinates.
static QRect boxRect(QCheckBox* check) { return QRect(0, (check->height() - 13) / 2, 13, 13); }
// Crop of the real window grab() (what the user sees: the page behind the box, the window's own DPR), in the check box's logical coordinates.
static QImage grabRegion(QWidget* widget, const QRect& logical) {
    QWidget* top = widget->window();
    const QImage image = top->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const qreal dpr = image.devicePixelRatio();
    const QPoint origin = widget->mapTo(top, logical.topLeft());
    return image.copy(QRect(QPoint(qFloor(origin.x() * dpr), qFloor(origin.y() * dpr)), QSize(qRound(logical.width() * dpr), qRound(logical.height() * dpr))));
}
// `expected` (the art over the page) is somewhere in `logical` of the real window grab, pixel for pixel. A widget's physical position at a
// fractional DPR is rounded by Qt, so ±3 px around the predicted one are searched instead of assuming the rounding.
static bool windowContains(QWidget* widget, const QRect& logical, const QImage& expected) {
    QWidget* top = widget->window();
    const QImage image = top->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const qreal dpr = image.devicePixelRatio();
    const QPoint origin = widget->mapTo(top, logical.topLeft());
    const QImage want = expected.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for(int dy = -3; dy <= 3; ++dy)
        for(int dx = -3; dx <= 3; ++dx) {
            const QPoint at(qFloor(origin.x() * dpr) + dx, qFloor(origin.y() * dpr) + dy);
            if(at.x() < 0 || at.y() < 0 || at.x() + want.width() > image.width() || at.y() + want.height() > image.height()) continue;
            bool same = true;
            for(int y = 0; same && y < want.height(); ++y)
                for(int x = 0; x < want.width(); ++x)
                    if(image.pixel(at.x() + x, at.y() + y) != want.pixel(x, y)) { same = false; break; }
            if(same) return true;
        }
    return false;
}
// A widget at a fractional DPR sits at a fractional physical position (logical x DPR); the art is painted from there, so the expected
// raster must be painted with the same sub-pixel phase (in logical units for a painter whose device has this DPR).
static QPointF subPixelPhase(QWidget* widget, const QRect& logical) {
    QWidget* top = widget->window();
    const qreal dpr = top->devicePixelRatioF();
    const QPoint origin = widget->mapTo(top, logical.topLeft());
    return QPointF((origin.x() * dpr - qFloor(origin.x() * dpr)) / dpr, (origin.y() * dpr - qFloor(origin.y() * dpr)) / dpr);
}
static QImage grabBox(QCheckBox* check) { return grabRegion(check, boxRect(check)); }
static QColor surroundOf(QCheckBox* check) { return grabRegion(check, QRect(-2, check->height() / 2, 1, 1)).pixelColor(0, 0); }
// The environment wins over the preference, so tests switch both and restore the original value.
struct SetOverride {
    QByteArray previous = qgetenv("EXPLORER_ICON_SET");
    bool had = qEnvironmentVariableIsSet("EXPLORER_ICON_SET");
    void set(bool clean) { qputenv("EXPLORER_ICON_SET", clean ? "clean" : "fluent"); static_cast<Application*>(qApp)->setCleanIconSet(clean); }
    ~SetOverride() {
        if(had) qputenv("EXPLORER_ICON_SET", previous); else qunsetenv("EXPLORER_ICON_SET");
        static_cast<Application*>(qApp)->setCleanIconSet(true);
    }
};
// Opens the real default error prompt and hands the QMessageBox to `inspect` inside its event loop.
static void withErrorBox(const std::function<void(QMessageBox*)>& inspect) {
    bool seen = false;
    QTimer poll;
    poll.setInterval(10);
    QObject::connect(&poll, &QTimer::timeout, [&] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if(!box || !box->isVisible()) return;
        poll.stop();
        seen = true;
        inspect(box);
        box->accept();
    });
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, [] { if(auto* m = QApplication::activeModalWidget()) m->close(); });
    guard.start(8000);
    poll.start();
    kDefaultError(nullptr, QStringLiteral("Não foi possível aplicar."));
    QVERIFY2(seen, "o aviso padrão não apareceu");
}

struct ChromeEnv {   // EXPLORER_PROPS_CHROME / EXPLORER_PROPS_SHADOW for one dialog
    QByteArray chrome = qgetenv("EXPLORER_PROPS_CHROME"), shadow = qgetenv("EXPLORER_PROPS_SHADOW");
    ChromeEnv(const char* c, const char* s) {
        if(c) qputenv("EXPLORER_PROPS_CHROME", c); else qunsetenv("EXPLORER_PROPS_CHROME");
        if(s) qputenv("EXPLORER_PROPS_SHADOW", s); else qunsetenv("EXPLORER_PROPS_SHADOW");
    }
    ~ChromeEnv() {
        if(chrome.isEmpty()) qunsetenv("EXPLORER_PROPS_CHROME"); else qputenv("EXPLORER_PROPS_CHROME", chrome);
        if(shadow.isEmpty()) qunsetenv("EXPLORER_PROPS_SHADOW"); else qputenv("EXPLORER_PROPS_SHADOW", shadow);
    }
};
// The opaque-pixel run along the top row / left column gives the corner radius the user sees.
static int cornerRadiusOf(const QImage& image, int origin) {
    int firstOpaqueX = 0;
    while(firstOpaqueX < image.width() && qAlpha(image.pixel(origin + firstOpaqueX, origin)) < 200) ++firstOpaqueX;
    return firstOpaqueX;
}

// ---- "Executar" helpers
static QString octal(const QString& path) { return QString::number(statPath(path).mode & 07777, 8); }
static void openSecurity(QDialog* d) {
    auto* strip = d->findChild<QWidget*>(QStringLiteral("propsTabs"));
    auto* provider = dynamic_cast<PCManFM::TextFitProvider*>(strip);
    QVERIFY(provider);
    const auto cells = provider->textFitCells();
    int index = -1;
    for(int i = 0; i < cells.size(); ++i) if(cells[i].text == QStringLiteral("Segurança")) index = i;
    QVERIFY2(index >= 0, "no Segurança tab");
    QTest::mouseClick(strip, Qt::LeftButton, {}, cells[index].rect.center().toPoint());
}
static QCheckBox* executeBox(QDialog* d) { return child<QCheckBox>(d, "propsExecute"); }
// as the user does it: through the Aplicar button
static bool clickApply(QDialog* d) { auto* b = child<QPushButton>(d, "propsApply"); if(!b->isEnabled()) return false; b->click(); return true; }


class PropertiesTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    QString p(const QString& rel) const { return dir_.filePath(rel); }
    QString p(const char* rel) const { return dir_.filePath(QString::fromUtf8(rel)); }

private Q_SLOTS:
    void initTestCase() { QVERIFY(dir_.isValid()); prompts().error = [](QWidget*, const QString&) {}; }
    void cleanup() {
        for(auto* w : QApplication::topLevelWidgets()) if(w->objectName() == QLatin1String("explorerProperties")) delete w;
    }

    // ---- pt-BR formats
    void formatSizePtBr() {
        QCOMPARE(formatSize(0, kBr), QStringLiteral("0 bytes"));
        QCOMPARE(formatSize(512, kBr), QStringLiteral("512 bytes"));
        QCOMPARE(formatSize(65536, kBr), QStringLiteral("64,0 KB (65.536 bytes)"));
        QCOMPARE(formatSize(1536, kBr), QStringLiteral("1,50 KB (1.536 bytes)"));
        QCOMPARE(formatSize(2047, kBr), QStringLiteral("1,99 KB (2.047 bytes)"));   // truncated, not rounded
        QCOMPARE(formatSize(123456789, kBr), QStringLiteral("117 MB (123.456.789 bytes)"));
    }
    void formatDatePtBr() {
        QCOMPARE(formatDate(QDateTime(QDate(2026, 11, 14), QTime(16, 35, 1)), kBr), QStringLiteral("sábado, 14 de novembro de 2026, 16:35:01"));
    }
    // ---- English: the window follows the session language, dates and numbers included (no Portuguese date under English captions)
    void formatsEnUs() {
        const QLocale us(QLocale::English, QLocale::UnitedStates);
        QCOMPARE(formatSize(2047, us), QStringLiteral("1.99 KB (2,047 bytes)"));
        QCOMPARE(formatSize(123456789, us), QStringLiteral("117 MB (123,456,789 bytes)"));
        QCOMPARE(formatDate(QDateTime(QDate(2026, 11, 14), QTime(16, 35, 1)), us), QStringLiteral("Saturday, November 14, 2026, 4:35:01 PM"));
    }
    void defaultLocaleKeepsEnglishAndMapsOnlyCToPtBr() {
        const QLocale before;
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        QCOMPARE(defaultLocale().language(), QLocale::English);
        QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
        QCOMPARE(defaultLocale().language(), QLocale::German);
        QLocale::setDefault(QLocale::c());
        QCOMPARE(defaultLocale().language(), QLocale::Portuguese);   // C: no language chosen, the source language
        QLocale::setDefault(before);
    }
    void tabRowsLikeReference() {
        // reference widths (px) of Geral, Compartilhamento, Segurança, Versões Anteriores, Personalizado in a 347px strip
        const QList<int> w{50, 120, 100, 130, 100};
        auto rows = layoutTabRows(w, 347, 0);
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows[1], (QList<int>{0, 1, 2}));   // active tab's row sits at the bottom, over the page
        QCOMPARE(rows[0], (QList<int>{3, 4}));
        rows = layoutTabRows(w, 347, 3);
        QCOMPARE(rows[1], (QList<int>{3, 4}));
        QCOMPARE(rows[0], (QList<int>{0, 1, 2}));
        QCOMPARE(layoutTabRows({40, 60, 70}, 347, 1).size(), 1);
    }

    // ---- geometry vs the reference (docs/fidelity/properties-reference.md)
    void measuredGeometry() {
        QVERIFY(touch(p("foto.jpg"), QByteArray(65536, 'x')));
        auto* d = open({p("foto.jpg")});
        QVERIFY(d);
        // 363x498 is the reference; the window grows sideways (never past +40 %) only when the locale's long date would not fit its column.
        QCOMPARE(d->height(), 498);
        QVERIFY2(d->width() >= 363 && d->width() <= 363 * 14 / 10, qPrintable(QString::number(d->width())));
        QCOMPARE(d->findChild<QWidget*>(QStringLiteral("propsFrame"))->size(), d->size());   // no shadow margin without a compositor request
        QCOMPARE(d->windowTitle(), QStringLiteral("Propriedades de foto.jpg"));
        for(const char* name : {"propsOk", "propsCancel", "propsApply"}) QCOMPARE(child<QPushButton>(d, name)->size(), QSize(75, 23));
        QCOMPARE(child<QPushButton>(d, "propsOk")->y(), 468);
        QCOMPARE(child<QLineEdit>(d, "propsName")->size(), QSize(d->width() - 119, 23));   // 244 at the reference width 363
        QVERIFY(child<QPushButton>(d, "propsOk")->isDefault());
        QVERIFY(!child<QPushButton>(d, "propsApply")->isEnabled());   // Aplicar starts disabled like the reference
        QCOMPARE(child<QLabel>(d, "propsSize")->text(), QStringLiteral("64,0 KB (65.536 bytes)"));
        QCOMPARE(child<QLabel>(d, "propsDisk")->text(), QStringLiteral("64,0 KB (65.536 bytes)"));
        QVERIFY(child<QLabel>(d, "propsModified"));
        QVERIFY(child<QLabel>(d, "propsOpensWith"));
        QVERIFY(child<QPushButton>(d, "propsChange"));
        QVERIFY(!child<QCheckBox>(d, "propsHidden")->isEnabled());   // no hidden attribute on Linux
        QVERIFY(child<QLabel>(d, "propsModified")->text().contains(QStringLiteral(" de ")));
        // values are selectable
        QVERIFY(child<QLabel>(d, "propsSize")->textInteractionFlags() & Qt::TextSelectableByMouse);
        // the path is elided in the middle when it is long, so it is copied through "Copiar"/Ctrl+C instead (see longPathIsElidedInTheMiddleWithTooltipAndCopy)
        QVERIFY(dynamic_cast<PCManFM::TextFitProvider*>(child<QLabel>(d, "propsLocation")));
        if(const char* out = getenv("PROPS_CAPTURE_DIR")) { QDir().mkpath(QString::fromUtf8(out)); d->grab().save(QString::fromUtf8(out) + QStringLiteral("/ours-file-general.png")); }
    }


    // ---- item 8: an independent top-level window with rounded corners -------------------------------------------------------
    void standaloneTopLevelWindow() {
        QVERIFY(touch(p("solo.txt"), "x"));
        PCManFM::MainWindow main(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        main.show();
        Fm::FileInfoList list;
        list.push_back(infoFor(p("solo.txt")));
        QPointer<QDialog> d = showExplorerProperties(list, &main);   // asked from a file manager window...
        QVERIFY(d);
        QVERIFY(d->isWindow());
        QVERIFY2(d->parentWidget() == nullptr, "Propriedades must not be a child of the file manager window");
        QCOMPARE(d->windowType(), Qt::Window);   // a normal window, not Qt::Dialog (which the WM glues to its parent and hides from the task list)
        QVERIFY(d->windowFlags() & Qt::FramelessWindowHint);
        QCOMPARE(d->windowModality(), Qt::NonModal);
        QVERIFY(QApplication::activeModalWidget() == nullptr);
        QVERIFY(d->windowHandle());
        QVERIFY2(d->windowHandle()->transientParent() == nullptr, "no transient-for: it is not drawn over / kept above the app");
        QCOMPARE(d->windowTitle(), QStringLiteral("Propriedades de solo.txt"));
        // several windows at once, independent of each other and of the file manager
        QPointer<QDialog> second = showExplorerProperties(list, &main);
        QVERIFY(second && second != d);
        QVERIFY(d->isVisible() && second->isVisible() && main.isVisible());
        second->close();
        QTRY_VERIFY(!second);
        QVERIFY(d && d->isVisible());
        main.close();
        QVERIFY2(d && d->isVisible(), "closing the file manager window does not take Propriedades down with it");
        delete d;
    }
    // A big system font made the fixed-size window taller than the screen (747 px at 150 %): the window is now capped to the usable area
    // (declared reduction) and its page scrolls, so nothing is cut or unreachable.
    void windowIsCappedToTheScreenAndThePageScrolls() {
        QVERIFY(touch(p("cap.txt"), "x"));
        struct Restore { QFont font = QApplication::font(); ~Restore() { QApplication::setFont(font); qputenv("EXPLORER_PROPS_SCREEN", "3000x2000"); } } restore;
        QFont big = QApplication::font();
        big.setPixelSize(18);   // scale 1.5: the reference window is 545 x 747
        QApplication::setFont(big);
        // no screen limit: the natural size, nothing scrolls
        qputenv("EXPLORER_PROPS_SCREEN", "3000x2000");
        auto* natural = open({p("cap.txt")});
        QVERIFY(natural);
        natural->show();
        const QSize free = natural->size();
        QVERIFY2(free.height() > 600, qPrintable(QString::number(free.height())));
        for(auto* a : natural->findChildren<QScrollArea*>(QStringLiteral("propsPageScroll")))   // (a page that was never shown has no layout yet)
            QVERIFY2(!a->isVisible() || a->verticalScrollBar()->maximum() == 0, qPrintable(QStringLiteral("area %1 visible %2 viewport %3 body %4 max %5").arg(a->geometry().height()).arg(a->isVisible()).arg(a->viewport()->height()).arg(a->widget()->height()).arg(a->verticalScrollBar()->maximum())));
        delete natural;
        // a 700 x 520 usable area
        qputenv("EXPLORER_PROPS_SCREEN", "700x520");
        auto* d = open({p("cap.txt")});
        QVERIFY(d);
        d->show();
        QVERIFY2(d->height() <= 520 && d->width() <= 700, qPrintable(QStringLiteral("window %1x%2 in a 700x520 area").arg(d->width()).arg(d->height())));
        QVERIFY(d->height() < free.height());
        QScrollArea* general = nullptr;
        for(auto* a : d->findChildren<QScrollArea*>(QStringLiteral("propsPageScroll"))) if(a->isVisible()) general = a;
        QVERIFY(general);
        QVERIFY2(general->verticalScrollBar()->maximum() > 0, "the General page needs more room than the capped window leaves: it must scroll");
        QWidget* body = general->widget();
        QCOMPARE(body->height() - general->viewport()->height(), general->verticalScrollBar()->maximum());
        // everything stays reachable: all children lie inside the body, and scrolled to the end the last one is inside the viewport
        QVERIFY(body->childrenRect().bottom() < body->height());
        general->verticalScrollBar()->setValue(general->verticalScrollBar()->maximum());
        QCoreApplication::processEvents();
        int lowest = 0;
        for(auto* child : body->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
            if(child->isVisibleTo(body)) lowest = qMax(lowest, child->mapTo(general->viewport(), QPoint(0, child->height() - 1)).y());
        }
        QVERIFY2(lowest < general->viewport()->height(), qPrintable(QStringLiteral("last row at %1, viewport %2").arg(lowest).arg(general->viewport()->height())));
        // the footer buttons stay inside the window
        for(auto* b : d->findChildren<QPushButton*>()) {
            if(b->objectName() == QStringLiteral("propsOk") || b->objectName() == QStringLiteral("propsCancel") || b->objectName() == QStringLiteral("propsApply"))
                QVERIFY2(b->mapTo(d, QPoint(0, b->height() - 1)).y() < d->height(), qPrintable(b->objectName()));
        }
        delete d;
    }
    void roundedCornersTranslucent() {
        ChromeEnv env("translucent", "0");
        QVERIFY(touch(p("round.txt"), "x"));
        auto* d = open({p("round.txt")});
        d->show();
        QVERIFY(d->testAttribute(Qt::WA_TranslucentBackground));
        const QImage shot = d->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        const qreal dpr = d->devicePixelRatioF();
        QVERIFY2(qAlpha(shot.pixel(0, 0)) == 0, "the very corner is see-through (no black corner)");
        QVERIFY(qAlpha(shot.pixel(shot.width() - 1, 0)) == 0 && qAlpha(shot.pixel(0, shot.height() - 1)) == 0 && qAlpha(shot.pixel(shot.width() - 1, shot.height() - 1)) == 0);
        QVERIFY(qAlpha(shot.pixel(shot.width() / 2, shot.height() / 2)) == 255);
        QVERIFY(qAlpha(shot.pixel(shot.width() / 2, 0)) == 255);   // the border itself is solid
        // radius 8 (measured on the Windows 11 reference: the border arc spans x 404..412 / y 297..305)
        const int radius = qRound(cornerRadiusOf(shot, 0) / dpr);
        QVERIFY2(radius >= 6 && radius <= 9, qPrintable(QStringLiteral("corner run %1 logical px").arg(radius)));
        // the title bar colour reaches the straight part of the top edge but is clipped by the arc
        QCOMPARE(QColor(shot.pixel(int(40 * dpr), int(10 * dpr))), QColor(0xf0, 0xf4, 0xf9));
    }
    void roundedCornersMaskWithoutCompositor() {
        ChromeEnv env("mask", "0");
        QVERIFY(touch(p("mask.txt"), "x"));
        auto* d = open({p("mask.txt")});
        d->show();
        QVERIFY(!d->testAttribute(Qt::WA_TranslucentBackground));   // opaque window + shape: no ARGB visual, so no black corners
        const QRegion mask = d->mask();
        QVERIFY(!mask.isEmpty());
        QVERIFY(!mask.contains(QPoint(0, 0)) && !mask.contains(QPoint(1, 1)) && !mask.contains(QPoint(d->width() - 1, d->height() - 1)));
        QVERIFY(mask.contains(QPoint(8, 8)) && mask.contains(QPoint(d->width() / 2, 0)) && mask.contains(QPoint(0, d->height() / 2)));
        QCOMPARE(mask.boundingRect(), QRect(QPoint(0, 0), d->size()));
    }
    void squareCornersOnRequest() {
        ChromeEnv env("plain", "0");
        QVERIFY(touch(p("plain.txt"), "x"));
        auto* d = open({p("plain.txt")});
        d->show();
        QVERIFY(d->mask().isEmpty() && !d->testAttribute(Qt::WA_TranslucentBackground));
    }
    void shadowMarginSurroundsTheFrame() {
        ChromeEnv env("translucent", "1");
        QVERIFY(touch(p("shadow.txt"), "x"));
        auto* d = open({p("shadow.txt")});
        d->show();
        auto* frame = d->findChild<QWidget*>(QStringLiteral("propsFrame"));
        QVERIFY(frame);
        const int m = frame->x();
        QCOMPARE(m, 12);
        QCOMPARE(frame->y(), m);
        QCOMPARE(d->size(), frame->size() + QSize(2 * m, 2 * m));
        QCOMPARE(frame->height(), 498);
        const qreal dpr = d->devicePixelRatioF();
        const QImage shot = d->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        auto alphaAt = [&](int x, int y) { return qAlpha(shot.pixel(qRound(x * dpr), qRound(y * dpr))); };
        QVERIFY2(alphaAt(0, 0) == 0, "the outer corner of the margin is clear");
        const int shade = alphaAt(m - 3, m + 200);
        QVERIFY2(shade > 0 && shade < 120, qPrintable(QString::number(shade)));   // the shadow: translucent, not a solid edge
        QVERIFY(alphaAt(m - 3, m + 200) > alphaAt(1, m + 200));   // and fading outwards
        QVERIFY(alphaAt(m, m) < 255);                              // frame corner still rounded inside the margin
        QCOMPARE(alphaAt(m + frame->width() / 2, m + 200), 255);
    }
    void windowAccessibilityAndKeys() {
        QVERIFY(touch(p("acc.txt"), "x"));
        auto* d = open({p("acc.txt")});
        d->show();
        auto* iface = QAccessible::queryAccessibleInterface(d);
        QVERIFY(iface);
        QCOMPARE(iface->text(QAccessible::Name), QStringLiteral("Propriedades de acc.txt"));
        QCOMPARE(iface->role(), QAccessible::Dialog);
        auto* close = d->findChild<QAbstractButton*>(QStringLiteral("propsClose"));
        QVERIFY(close);
        QCOMPARE(close->accessibleName(), QStringLiteral("Fechar"));
        QVERIFY(d->findChild<QWidget*>(QStringLiteral("propsTabs"))->focusPolicy() == Qt::StrongFocus);
        QPointer<QDialog> guard(d);
        QTest::mouseClick(close, Qt::LeftButton);   // the app-drawn close box
        QTRY_VERIFY(!guard);
    }
    void longPathIsElidedInTheMiddleWithTooltipAndCopy() {
        const QString deep = p(QStringLiteral("um/caminho/bastante/comprido/para/nao/caber/na/coluna/da/localizacao/de/uma/janela/de/propriedades"));
        QVERIFY(QDir().mkpath(deep));
        QVERIFY(touch(deep + QStringLiteral("/arquivo-com-nome-muito-comprido-para-testar-a-barra-de-titulo-da-janela.txt"), "x"));
        auto* d = open({deep + QStringLiteral("/arquivo-com-nome-muito-comprido-para-testar-a-barra-de-titulo-da-janela.txt")});
        d->show();
        auto* location = child<QLabel>(d, "propsLocation");
        QCOMPARE(location->text(), deep);                       // the label's text is the whole path
        QCOMPARE(location->toolTip(), deep);
        auto* cells = dynamic_cast<PCManFM::TextFitProvider*>(location);
        QVERIFY(cells);
        const auto shown = cells->textFitCells().at(0);
        QVERIFY(shown.text != deep && shown.fullText == deep);
        QVERIFY2(shown.text.indexOf(QChar(0x2026)) > 0 && shown.text.indexOf(QChar(0x2026)) < shown.text.size() - 1, "elided in the MIDDLE");
        QVERIFY(shown.text.startsWith(deep.left(10)) && shown.text.endsWith(deep.right(8)));
        QGuiApplication::clipboard()->setText(QStringLiteral("antes"));
        location->setFocus();
        QTest::keyClick(location, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), deep);   // copying gives the full path, not the elided text
        auto* title = child<QLabel>(d, "propsTitleText");
        QVERIFY(title->toolTip().startsWith(QStringLiteral("Propriedades de arquivo-com-nome-muito")));
        QVERIFY(dynamic_cast<PCManFM::TextFitProvider*>(title)->textFitCells().at(0).fullText == title->toolTip());
    }

    // (N9) names and paths are attacker-controlled text: no bidi / control character reaches a label (an RLO would make \"gpj.exe\" read \"exe.jpg\")
    void namesAndPathsOfTheLabelsAreSafeText() {
        const QString hostileDir = QStringLiteral("pasta\u202Etxt.exe\u2066x");
        const QString hostileFile = QStringLiteral("rel\u202Egpj.exe\nb");
        QVERIFY(QDir().mkpath(p(hostileDir)));
        QVERIFY(touch(p(hostileDir + QLatin1Char('/') + hostileFile), "x"));
        const auto isBad = [](const QString& t) {
            for(const QChar c : t) {
                const QChar::Category cat = c.category();
                if(cat == QChar::Other_Control || cat == QChar::Other_Format || cat == QChar::Separator_Line || cat == QChar::Separator_Paragraph)
                    if(c != QChar(0x200C) && c != QChar(0x200D)) return true;
            }
            return false;
        };
        auto* d = open({p(hostileDir + QLatin1Char('/') + hostileFile)});
        d->show();
        QStringList seen;
        int checked = 0;
        for(const char* name : {"propsTitleText", "propsLocation", "propsObjectName"}) {
            auto* l = child<QLabel>(d, name);
            QVERIFY2(l, name);
            ++checked;
            if(isBad(l->text()) || isBad(l->toolTip())) seen << QString::fromLatin1(name);
        }
        if(auto* tree = d->findChild<QTreeWidget*>(QStringLiteral("propsDetails"))) {
            for(int i = 0; i < tree->topLevelItemCount(); ++i)
                for(int j = 0; j < tree->topLevelItem(i)->childCount(); ++j) {
                    const QString v = tree->topLevelItem(i)->child(j)->text(1);
                    if(isBad(v)) seen << QStringLiteral("details:") + tree->topLevelItem(i)->child(j)->text(0);
                    ++checked;
                }
        }
        QVERIFY(checked >= 6);
        QVERIFY2(seen.isEmpty(), qPrintable(QStringLiteral("unsafe text in: ") + seen.join(QLatin1Char(' '))));
        QVERIFY(child<QLabel>(d, "propsLocation")->text().contains(QChar(0xFFFD)));      // replaced, not dropped
        // two items of one hostile folder: the \"Todos em ...\" location and the list of names
        QVERIFY(touch(p(hostileDir + QStringLiteral("/b\u202Eb.txt")), "x"));
        auto* d2 = open({p(hostileDir + QLatin1Char('/') + hostileFile), p(hostileDir + QStringLiteral("/b\u202Eb.txt"))});
        d2->show();
        QVERIFY2(!isBad(child<QLabel>(d2, "propsLocation")->text()), "multi-selection location");
        for(auto* e : d2->findChildren<QLineEdit*>()) { QVERIFY2(!isBad(e->text()), "multi-selection names"); for(const QString& line : e->toolTip().split(QLatin1Char('\n'))) QVERIFY2(!isBad(line), "multi-selection names tooltip (one name per line)"); }
    }

    // ---- captures for docs/fidelity/properties-reference.md (only when PROPS_CAPTURE_DIR is set)
    void captureAll() {
        const char* out = getenv("PROPS_CAPTURE_DIR");
        if(!out) QSKIP("PROPS_CAPTURE_DIR not set");
        const QString dir = QString::fromUtf8(out);
        QVERIFY(QDir().mkpath(p("cap/Documentos")));
        QVERIFY(touch(p("cap/foto.jpg"), QByteArray(65536, 'x')));
        auto* folder = open({p("cap/Documentos")});
        QTRY_VERIFY(child<QLabel>(folder, "propsContains")->text().startsWith(QStringLiteral("0 Arquivos")));
        folder->grab().save(dir + QStringLiteral("/ours-folder-general.png"));
        auto* strip = folder->findChild<QWidget*>(QStringLiteral("propsTabs"));
        QTest::mouseClick(strip, Qt::LeftButton, {}, QPoint(60, 9));
        folder->grab().save(dir + QStringLiteral("/ours-folder-security.png"));
        auto* file = open({p("cap/foto.jpg")});
        strip = file->findChild<QWidget*>(QStringLiteral("propsTabs"));
        file->grab().save(dir + QStringLiteral("/ours-file-general.png"));
        QTest::mouseClick(strip, Qt::LeftButton, {}, QPoint(60, 9));
        file->grab().save(dir + QStringLiteral("/ours-file-security.png"));
        QTest::mouseClick(strip, Qt::LeftButton, {}, QPoint(130, 9));
        file->grab().save(dir + QStringLiteral("/ours-file-details.png"));
    }

    // ---- rename
    void renameOnApplyOnly() {
        QVERIFY(touch(p("a.txt"), "hi"));
        auto* d = open({p("a.txt")});
        child<QLineEdit>(d, "propsName")->setText(QStringLiteral("b.txt"));
        QVERIFY(child<QPushButton>(d, "propsApply")->isEnabled());
        QVERIFY(QFile::exists(p("a.txt")));                 // nothing happens before Aplicar
        QTest::mouseClick(child<QPushButton>(d, "propsApply"), Qt::LeftButton);
        QVERIFY(!QFile::exists(p("a.txt")));
        QVERIFY(QFile::exists(p("b.txt")));
        QCOMPARE(d->windowTitle(), QStringLiteral("Propriedades de b.txt"));
        QVERIFY(!child<QPushButton>(d, "propsApply")->isEnabled());
    }
    void renameRefusesOverwriteAndSlash() {
        QVERIFY(touch(p("c.txt"), "1") && touch(p("d.txt"), "2"));
        QString err, np;
        QVERIFY(!renameEntry(p("c.txt"), QStringLiteral("d.txt"), &np, &err));
        QVERIFY(!renameEntry(p("c.txt"), QStringLiteral("x/y"), &np, &err));
        QVERIFY(!renameEntry(p("c.txt"), QString(), &np, &err));
        QFile d(p("d.txt")); QVERIFY(d.open(QIODevice::ReadOnly)); QCOMPARE(d.readAll(), QByteArray("2"));   // not clobbered
        auto* dlg = open({p("c.txt")});
        child<QLineEdit>(dlg, "propsName")->setText(QStringLiteral("d.txt"));
        QTest::mouseClick(child<QPushButton>(dlg, "propsApply"), Qt::LeftButton);
        QVERIFY(QFile::exists(p("c.txt")));
        QVERIFY(child<QPushButton>(dlg, "propsApply")->isEnabled());   // still dirty after the refusal
    }
    void cancelDoesNotChange() {
        QVERIFY(touch(p("e.txt"), "e"));
        auto* d = open({p("e.txt")});
        child<QLineEdit>(d, "propsName")->setText(QStringLiteral("zzz.txt"));
        child<QCheckBox>(d, "propsReadOnly")->setChecked(true);
        QTest::mouseClick(child<QPushButton>(d, "propsCancel"), Qt::LeftButton);
        QVERIFY(QFile::exists(p("e.txt")));
        QVERIFY(!QFile::exists(p("zzz.txt")));
        QVERIFY(!isReadOnlyMode(statPath(p("e.txt")).mode));
    }
    void escapeCancels() {
        QVERIFY(touch(p("f.txt")));
        auto* d = open({p("f.txt")});
        QPointer<QDialog> guard(d);
        child<QLineEdit>(d, "propsName")->setText(QStringLiteral("g.txt"));
        QTest::keyClick(d, Qt::Key_Escape);
        QTRY_VERIFY(!guard);
        QVERIFY(QFile::exists(p("f.txt")));
    }

    // ---- attributes
    void classicCheckUsesTheCleanCheckboxArtAndFallsBackToFluentPainter() {
        if(!ExplorerIcons::cleanSetAvailable()) QSKIP("este build não inclui o conjunto Clean");
        SetOverride set;
        set.set(true);
        QVERIFY(touch(p("art.txt"), "r"));
        auto* d = open({p("art.txt")});
        d->show();
        auto* ro = child<QCheckBox>(d, "propsReadOnly");
        QVERIFY(ro && ro->isEnabled());
        const qreal dpr = ro->devicePixelRatioF();
        if(qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) QCOMPARE(dpr, qEnvironmentVariable("QT_SCALE_FACTOR").toDouble());   // qreal, não int
        {   // o raster do motor sai na caixa física (13 x DPR, arredondado para cima) com o DPR pedido: não é 1x ampliado
            const QPixmap pm = ExplorerIcons::icon(QStringLiteral("checkbox-checked")).pixmap(QSize(13, 13), dpr);
            QCOMPARE(pm.size(), QSize(qCeil(13 * dpr), qCeil(13 * dpr)));
            QCOMPARE(pm.devicePixelRatio(), dpr);
        }
        const double area = dpr * dpr;
        const QColor surround = surroundOf(ro);   // fundo real da página, onde o contraste é medido
        const auto expectedArt = [&](const char* name) {
            QImage expected(QSize(15, 15) * dpr, QImage::Format_ARGB32_Premultiplied);   // 1 px de fundo além da arte (fase subpixel)
            expected.setDevicePixelRatio(dpr);
            expected.fill(surround);
            QPainter painter(&expected);
            painter.setRenderHint(QPainter::Antialiasing);   // as ClassicCheck::paintEvent
            painter.translate(subPixelPhase(ro, boxRect(ro)));
            ExplorerIcons::icon(QString::fromLatin1(name)).paint(&painter, QRect(0, 0, 13, 13));
            return expected;
        };
        QVERIFY(!ro->isChecked());
        const QImage off = grabBox(ro);
        QVERIFY2(countRgb(off, 0x626262) >= int(16 * area), qPrintable(QString::number(countRgb(off, 0x626262))));
        QCOMPARE(countRgb(off, 0x333333), 0);   // a borda do painter antigo
        QVERIFY2(windowContains(ro, boxRect(ro), expectedArt("checkbox-unchecked")), "a arte desmarcada não aparece pixel a pixel na janela real");
        ro->setChecked(true);
        const QImage on = grabBox(ro);
        QVERIFY2(countRgb(on, 0x005FB8) >= int(100 * area), qPrintable(QString::number(countRgb(on, 0x005FB8))));
        QCOMPARE(countRgb(on, 0x0067c0), 0);
        QVERIFY2(windowContains(ro, boxRect(ro), expectedArt("checkbox-checked")), "a arte marcada não aparece pixel a pixel na janela real");
        const double cBorder = contrast(QColor(0x626262), surround), cFill = contrast(QColor(0x005FB8), surround);
        qInfo().noquote() << QStringLiteral("contraste Propriedades (DPR %4, fundo medido no grab da janela): borda #626262 sobre %1 = %2:1; marcada #005FB8 = %3:1")
                             .arg(surround.name()).arg(cBorder, 0, 'f', 2).arg(cFill, 0, 'f', 2).arg(dpr);
        QVERIFY(cBorder >= 3.0 && cFill >= 3.0);
        // O tri-state não tem SVG: o painter atual (traço branco sobre #0067c0), nos dois conjuntos.
        ro->setTristate(true);
        ro->setCheckState(Qt::PartiallyChecked);
        const QImage partialClean = grabBox(ro);
        QCOMPARE(countRgb(partialClean, 0x005FB8), 0);
        QVERIFY(countRgb(partialClean, 0x0067c0) > 0);
        ro->setTristate(false);
        ro->setChecked(false);
        // Troca ao vivo com o diálogo aberto.
        set.set(false);
        const QImage fluentOff = grabBox(ro);
        QCOMPARE(countRgb(fluentOff, 0x626262), 0);
        QVERIFY(countRgb(fluentOff, 0x333333) > 0);
        ro->setChecked(true);
        QCOMPARE(countRgb(grabBox(ro), 0x005FB8), 0);
        QVERIFY(countRgb(grabBox(ro), 0x0067c0) > 0);
        ro->setChecked(false);
        set.set(true);
        QCOMPARE(grabBox(ro), off);
        // A caixa desabilitada (Oculto não existe no Linux) continua com o painter: não há arte capturada para ela.
        auto* hidden = child<QCheckBox>(d, "propsHidden");
        QVERIFY(hidden && !hidden->isEnabled());
        QCOMPARE(countRgb(grabBox(hidden), 0x626262), 0);
        // Alvo 2x explícito (só com DPR da janela inteiro: a 1,5 o fator do alvo não casa com o do widget e a checagem pixel a pixel acima cobre):
        // o widget desenhado nele tem a arte nítida (26 px, linhas de 2 px) sem reescala borrada.
        if(qFuzzyCompare(dpr, 1.0) || qFuzzyCompare(dpr, 2.0)) {
        QImage target(ro->size() * 2, QImage::Format_ARGB32_Premultiplied);
        target.setDevicePixelRatio(2);
        target.fill(surround);
        ro->render(&target);
        const QImage region = target.copy(QRect(0, (ro->height() - 13) / 2 * 2, 26, 26));
        QVERIFY2(countRgb(region, 0x626262) >= 80, qPrintable(QString::number(countRgb(region, 0x626262))));
        }
    }

    void classicCheckKeepsThePainterWhenTheEngineYieldsNoIcon() {
        if(!ExplorerIcons::cleanSetAvailable()) QSKIP("este build não inclui o conjunto Clean");
        SetOverride set;
        set.set(true);
        const auto restore = qScopeGuard([old = ExplorerCleanIcon::resolver()] { ExplorerCleanIcon::resolver() = old; });
        QVERIFY(touch(p("noart.txt"), "r"));
        auto* d = open({p("noart.txt")});
        d->show();
        auto* ro = child<QCheckBox>(d, "propsReadOnly");
        QVERIFY(ro);
        QVERIFY(countRgb(grabBox(ro), 0x626262) > 0);   // com o motor: arte Clean
        ExplorerCleanIcon::resolver() = [](const QString&) { return QIcon(); };
        QVERIFY(ExplorerIcons::cleanSetActive());
        QVERIFY(ExplorerCleanIcon::checkboxArt(ro).isNull());
        const QImage off = grabBox(ro);
        QCOMPARE(countRgb(off, 0x626262), 0);
        QVERIFY2(countRgb(off, 0x333333) > 0, "sem ícone o painter antigo precisa desenhar a borda");
        ro->setChecked(true);
        const QImage on = grabBox(ro);
        QCOMPARE(countRgb(on, 0x005FB8), 0);
        QVERIFY2(countRgb(on, 0x0067c0) > 0, "sem ícone o painter antigo precisa preencher a caixa marcada");
        ro->setChecked(false);
    }

    void errorPromptKeepsTheStyleWarningWhenTheEngineYieldsNoIcon() {
        if(!ExplorerIcons::cleanSetAvailable()) QSKIP("este build não inclui o conjunto Clean");
        SetOverride set;
        set.set(true);
        const auto restore = qScopeGuard([old = ExplorerCleanIcon::resolver()] { ExplorerCleanIcon::resolver() = old; });
        ExplorerCleanIcon::resolver() = [](const QString&) { return QIcon(); };
        withErrorBox([](QMessageBox* box) { QCOMPARE(box->icon(), QMessageBox::Warning); });
    }

    void errorPromptUsesTheCleanWarningIconAndFallsBack() {
        if(!ExplorerIcons::cleanSetAvailable()) QSKIP("este build não inclui o conjunto Clean");
        SetOverride set;
        set.set(true);
        withErrorBox([](QMessageBox* box) {
            const qreal dpr = box->devicePixelRatioF();
            qInfo().noquote() << QStringLiteral("aviso Clean (DPR %1): pixmap %2").arg(dpr).arg(box->iconPixmap().width());
            const QPixmap expected = ExplorerIcons::icon(QStringLiteral("dialog-warning")).pixmap(QSize(32, 32), dpr);
            QVERIFY(!expected.isNull());
            QCOMPARE(box->icon(), QMessageBox::NoIcon);   // setIconPixmap: arte Clean no lugar do ícone do estilo
            const QPixmap got = box->iconPixmap();
            QCOMPARE(got.size(), QSize(qRound(32 * dpr), qRound(32 * dpr)));
            QCOMPARE(got.devicePixelRatio(), dpr);
            QCOMPARE(got.toImage(), expected.toImage());
        });
        QVERIFY(!QTest::currentTestFailed());
        set.set(false);   // sem arte Clean ativa: o QMessageBox::Warning padrão do estilo
        withErrorBox([](QMessageBox* box) { QCOMPARE(box->icon(), QMessageBox::Warning); });
    }

    void readOnlyFileApplyAndRestore() {
        QVERIFY(touch(p("ro.txt"), "r"));
        auto* d = open({p("ro.txt")});
        const bool cleanArt = ExplorerIcons::cleanSetActive();   // grab() do widget real: a caixa D5 acompanha o estado real
        if(cleanArt) QVERIFY(countRgb(grabBox(child<QCheckBox>(d, "propsReadOnly")), 0x626262) > 0);
        child<QCheckBox>(d, "propsReadOnly")->setChecked(true);
        if(cleanArt) QVERIFY(countRgb(grabBox(child<QCheckBox>(d, "propsReadOnly")), 0x005FB8) > 0);
        QTest::mouseClick(child<QPushButton>(d, "propsOk"), Qt::LeftButton);
        QVERIFY(isReadOnlyMode(statPath(p("ro.txt")).mode));
        auto* d2 = open({p("ro.txt")});
        QCOMPARE(child<QCheckBox>(d2, "propsReadOnly")->checkState(), Qt::Checked);
        if(cleanArt) QVERIFY(countRgb(grabBox(child<QCheckBox>(d2, "propsReadOnly")), 0x005FB8) > 0);   // reaberto: lê o arquivo
        child<QCheckBox>(d2, "propsReadOnly")->setChecked(false);
        QTest::mouseClick(child<QPushButton>(d2, "propsApply"), Qt::LeftButton);
        QVERIFY(statPath(p("ro.txt")).mode & S_IWUSR);
    }
    void readOnlyFolderIsNotRecursiveWithoutConfirmation() {
        QVERIFY(QDir().mkpath(p("tree/sub")));
        QVERIFY(touch(p("tree/sub/x.txt")));
        int asked = 0;
        prompts().recursiveChoice = [&](QWidget*, bool) { ++asked; return 0; };   // user cancels
        auto* d = open({p("tree")});
        child<QCheckBox>(d, "propsReadOnly")->setChecked(true);
        QTest::mouseClick(child<QPushButton>(d, "propsApply"), Qt::LeftButton);
        QCOMPARE(asked, 1);
        QVERIFY(!isReadOnlyMode(statPath(p("tree")).mode));   // canceled: untouched
        prompts().recursiveChoice = [&](QWidget*, bool) { ++asked; return 1; };   // only this folder
        QTest::mouseClick(child<QPushButton>(d, "propsApply"), Qt::LeftButton);
        QVERIFY(isReadOnlyMode(statPath(p("tree")).mode));
        QVERIFY(!isReadOnlyMode(statPath(p("tree/sub/x.txt")).mode));   // contents untouched
        QString err;
        QVERIFY(setReadOnly(p("tree"), false, false, &err));
        // recursive
        QVERIFY(setReadOnly(p("tree"), true, true, &err));
        QVERIFY(isReadOnlyMode(statPath(p("tree/sub/x.txt")).mode));
        QVERIFY(isReadOnlyMode(statPath(p("tree/sub")).mode));
        QVERIFY(setReadOnly(p("tree"), false, true, &err));
        QVERIFY(statPath(p("tree/sub/x.txt")).mode & S_IWUSR);
    }

    // ---- recursive count
    void countSkipsSymlinksAndHardlinks() {
        QVERIFY(QDir().mkpath(p("cnt/a/b")));
        QVERIFY(QDir().mkpath(p("outside")));
        QVERIFY(touch(p("outside/big.bin"), QByteArray(100000, 'z')));
        QVERIFY(touch(p("cnt/f1"), QByteArray(10, 'a')) && touch(p("cnt/a/f2"), QByteArray(20, 'b')) && touch(p("cnt/a/b/f3"), QByteArray(30, 'c')));
        QVERIFY(QFile::link(p("outside"), p("cnt/linkdir")));        // symlink to a folder with a big file
        QVERIFY(QFile::link(p("cnt/f1"), p("cnt/linkfile")));
        QVERIFY(link(QFile::encodeName(p("cnt/f1")).constData(), QFile::encodeName(p("cnt/hard")).constData()) == 0);
        Totals t;
        QVERIFY(TreeCounter::count({p("cnt")}, false, &t));
        QCOMPARE(t.dirs, 2u);                 // a, b ; the folder itself is not counted
        QCOMPARE(t.files, 6u);                // f1 f2 f3 linkdir linkfile hard
        QCOMPARE(t.bytes, qulonglong(10 + 20 + 30));   // symlink target (100000 B) NOT followed, hard link counted once
        QVERIFY(t.disk > 0);
        TreeCounter thread({p("cnt")}, false);
        QSignalSpy spy(&thread, &TreeCounter::done);
        thread.start();
        QVERIFY(spy.wait(5000));
        QCOMPARE(thread.totals(), t);
        QVERIFY(!thread.wasCanceled());
    }
    void countCancel() {
        QVERIFY(QDir().mkpath(p("many")));
        for(int i = 0; i < 300; ++i) QVERIFY(touch(p(QStringLiteral("many/%1").arg(i))));
        std::atomic<bool> cancel{true};
        Totals t;
        QVERIFY(!TreeCounter::count({p("many")}, false, &t, &cancel));
        QVERIFY(t.files < 300);
        TreeCounter th({p("many")}, false);
        th.cancel();
        QSignalSpy spy(&th, &TreeCounter::done);
        th.start();
        QVERIFY(spy.wait(5000));
        QVERIFY(th.wasCanceled());
        QVERIFY(spy.at(0).at(1).toBool());
    }
    void folderGeneralShowsAsyncCounts() {
        QVERIFY(QDir().mkpath(p("dd/s1")) && QDir().mkpath(p("dd/s2")));
        QVERIFY(touch(p("dd/one"), QByteArray(2048, 'q')) && touch(p("dd/s1/two"), QByteArray(5, 'q')));
        auto* d = open({p("dd")});
        QCOMPARE(child<QLabel>(d, "propsType")->text(), QStringLiteral("Pasta de arquivos"));
        QTRY_COMPARE(child<QLabel>(d, "propsContains")->text(), QStringLiteral("2 Arquivos, 2 Pastas"));
        QCOMPARE(child<QLabel>(d, "propsSize")->text(), QStringLiteral("2,00 KB (2.053 bytes)"));
        QVERIFY(!child<QLabel>(d, "propsModified"));   // folders: only "Criado em" (and only with real btime)
        QVERIFY(!child<QPushButton>(d, "propsChange"));
        delete d;   // closing joins the counter thread
    }
    void closingCancelsCounter() {
        QVERIFY(QDir().mkpath(p("big")));
        for(int i = 0; i < 2000; ++i) touch(p(QStringLiteral("big/%1").arg(i)));
        auto* d = open({p("big")});
        QPointer<QDialog> guard(d);
        QTest::mouseClick(child<QPushButton>(d, "propsCancel"), Qt::LeftButton);
        QTRY_VERIFY(!guard);
    }
    void multipleItemsSum() {
        QVERIFY(touch(p("m1.txt"), QByteArray(1000, 'a')) && touch(p("m2.txt"), QByteArray(24, 'a')));
        auto* d = open({p("m1.txt"), p("m2.txt")});
        QTRY_COMPARE(child<QLabel>(d, "propsSize")->text(), QStringLiteral("1,00 KB (1.024 bytes)"));
        QTRY_COMPARE(child<QLabel>(d, "propsContains")->text(), QStringLiteral("2 Arquivos, 0 Pastas"));
        QVERIFY(child<QLabel>(d, "propsType")->text().startsWith(QStringLiteral("Todos de tipo")));
        QVERIFY(!child<QLineEdit>(d, "propsName")->isEnabled() || child<QLineEdit>(d, "propsName")->isReadOnly());
    }

    // ---- chmod fixture (Segurança)
    void chmodReal() {
        QVERIFY(touch(p("perm.sh"), "#!/bin/sh"));
        QString err;
        QVERIFY(changeMode(p("perm.sh"), 0640, &err));
        QCOMPARE(statPath(p("perm.sh")).mode & 0777, mode_t(0640));
        QVERIFY(QFile::link(p("perm.sh"), p("perm.lnk")));
        QVERIFY(!changeMode(p("perm.lnk"), 0600, &err));     // never through a symlink
        QCOMPARE(statPath(p("perm.sh")).mode & 0777, mode_t(0640));
        auto* d = open({p("perm.sh")});
        auto* strip = d->findChild<QWidget*>(QStringLiteral("propsTabs"));
        QVERIFY(strip);
        auto* perms = d->findChild<QWidget*>(QStringLiteral("propsPermissions"));
        QVERIFY(perms);
        QVERIFY(d->findChild<QPushButton*>(QStringLiteral("propsEditPermissions"))->isEnabled());
    }
    void securityListsOwnerGroupOthers() {
        QVERIFY(touch(p("sec.txt")));
        auto* d = open({p("sec.txt")});
        auto* list = d->findChild<QListWidget*>(QStringLiteral("propsClasses"));
        QVERIFY(list);
        QCOMPARE(list->count(), 3);
        QVERIFY(list->item(0)->text().endsWith(QStringLiteral("(Dono)")));
        QVERIFY(list->item(1)->text().endsWith(QStringLiteral("(Grupo)")));
        QCOMPARE(list->item(2)->text(), QStringLiteral("Outros"));
    }

    // ---- "Executar" (Segurança): Permitir execução do arquivo como um programa -------------------------------------------------
    // Semantics (docs/fidelity/properties-execute.md): Allow = x for every class that has r (the owner alone when nobody can read);
    // Forbid = no x at all; state Off = no x, On = x wherever r, Mixed = anything else (tri-state, changes nothing until the user picks).
    void executeStateTable_data() {
        QTest::addColumn<int>("mode");
        QTest::addColumn<int>("state");   // ExecState
        QTest::addColumn<int>("allowed");
        QTest::addColumn<int>("forbidden");
        const int off = int(ExecState::Off), on = int(ExecState::On), mixed = int(ExecState::Mixed);
        QTest::newRow("0644 rw-r--r--") << 0644 << off << 0755 << 0644;
        QTest::newRow("0600 owner only") << 0600 << off << 0700 << 0600;
        QTest::newRow("0640 group can read") << 0640 << off << 0750 << 0640;
        QTest::newRow("0755") << 0755 << on << 0755 << 0644;
        QTest::newRow("0700") << 0700 << on << 0700 << 0600;
        QTest::newRow("0744 only owner has x") << 0744 << mixed << 0755 << 0644;
        QTest::newRow("0645 only others have x") << 0645 << mixed << 0755 << 0644;
        QTest::newRow("0111 x without r") << 0111 << on << 0111 << 0000;     // nobody can read: the owner alone counts and has x
        QTest::newRow("0011 x of group+others only") << 0011 << mixed << 0111 << 0000;
        QTest::newRow("0000 nothing") << 0000 << off << 0100 << 0000;          // nobody reads: the owner gets it
        QTest::newRow("0444 read-only") << 0444 << off << 0555 << 0444;
        QTest::newRow("0555") << 0555 << on << 0555 << 0444;
        QTest::newRow("0200 write only") << 0200 << off << 0300 << 0200;
        // setuid/setgid on a file nobody could execute are INERT: allowing execution must not arm them (docs/fidelity/properties-execute.md)
        QTest::newRow("04644 inert setuid is cleared") << 04644 << off << 0755 << 04644;
        QTest::newRow("02644 inert setgid is cleared") << 02644 << off << 0755 << 02644;
        QTest::newRow("06644 both cleared") << 06644 << off << 0755 << 06644;
        QTest::newRow("04755 active setuid stays") << 04755 << on << 04755 << 04644;
        // «Permitir execução» never arms a NEW set-uid/gid for a class that could not run the file before (properties-execute.md)
        QTest::newRow("04744 group+others gain x: setuid cleared") << 04744 << mixed << 0755 << 04644;
        QTest::newRow("04754 others gain x: setuid cleared") << 04754 << mixed << 0755 << 04644;
        QTest::newRow("04745 group gains x: setuid cleared") << 04745 << mixed << 0755 << 04644;
        QTest::newRow("02754 others gain x, group already ran it: setgid cleared") << 02754 << mixed << 0755 << 02644;
        QTest::newRow("06754 both cleared when others gain x") << 06754 << mixed << 0755 << 06644;
        QTest::newRow("04655 only the owner gains x: setuid stays") << 04655 << mixed << 04755 << 04644;
        QTest::newRow("02654 owner+others gain x: setgid cleared") << 02654 << mixed << 0755 << 02644;
        QTest::newRow("02745 group gains x: setgid cleared") << 02745 << mixed << 0755 << 02644;
        // the kernel arms setuid with ANY x bit (not only the owner's): the owner cannot read, yet a group/others x would run it as the owner
        QTest::newRow("04040 owner cannot read, group reads: setuid cleared") << 04040 << off << 0050 << 04040;
        QTest::newRow("04004 only others read: setuid cleared") << 04004 << off << 0005 << 04004;
        QTest::newRow("04044 group+others read: setuid cleared") << 04044 << off << 0055 << 04044;
        QTest::newRow("06040 both: setuid and setgid cleared") << 06040 << off << 0050 << 06040;
        QTest::newRow("04050 setuid already acts for the group: kept") << 04050 << on << 04050 << 04040;
        QTest::newRow("04054 group has x, others gain it: setuid cleared") << 04054 << mixed << 0055 << 04044;
        QTest::newRow("01644 sticky is not touched") << 01644 << off << 01755 << 01644;
        QTest::newRow("02755 setgid kept") << 02755 << on << 02755 << 02644;
        QTest::newRow("01777 sticky kept") << 01777 << on << 01777 << 01666;
    }
    void executeStateTable() {
        QFETCH(int, mode); QFETCH(int, state); QFETCH(int, allowed); QFETCH(int, forbidden);
        QCOMPARE(int(execStateOf(mode_t(mode))), state);
        QCOMPARE(int(execApply(mode_t(mode), true)), allowed);
        QCOMPARE(int(execApply(mode_t(mode), false)), forbidden);
        // idempotent, and the result always reads back as the state that was asked for
        QCOMPARE(execApply(execApply(mode_t(mode), true), true), execApply(mode_t(mode), true));
        QCOMPARE(execStateOf(execApply(mode_t(mode), true)), ExecState::On);
        QCOMPARE(execStateOf(execApply(mode_t(mode), false)), ExecState::Off);
    }
    void executeAggregate() {
        QCOMPARE(execAggregate({}), ExecState::Off);
        QCOMPARE(execAggregate({ExecState::On, ExecState::On}), ExecState::On);
        QCOMPARE(execAggregate({ExecState::Off, ExecState::Off, ExecState::Off}), ExecState::Off);
        QCOMPARE(execAggregate({ExecState::On, ExecState::Off}), ExecState::Mixed);
        QCOMPARE(execAggregate({ExecState::On, ExecState::Mixed}), ExecState::Mixed);
        QCOMPARE(execAggregate({ExecState::Mixed}), ExecState::Mixed);
    }
    void executeEligibilityRules() {
        StatInfo reg; reg.valid = true; reg.mode = S_IFREG | 0644; reg.uid = 1000;
        QVERIFY(execEligibility(reg, 1000, false).ok);
        QVERIFY(execEligibility(reg, 0, false).ok);                                   // root may
        QVERIFY(execEligibility(reg, 1000, false).reason.isEmpty());
        const auto notOwner = execEligibility(reg, 1001, false);
        QVERIFY(!notOwner.ok); QVERIFY2(notOwner.reason.contains(QStringLiteral("dono")), qPrintable(notOwner.reason));
        const auto ro = execEligibility(reg, 1000, true);
        QVERIFY(!ro.ok); QVERIFY2(ro.reason.contains(QStringLiteral("somente leitura")), qPrintable(ro.reason));
        StatInfo dirInfo = reg; dirInfo.isDir = true; dirInfo.mode = S_IFDIR | 0755;
        QVERIFY(!execEligibility(dirInfo, 1000, false).ok); QVERIFY(execEligibility(dirInfo, 1000, false).reason.contains(QStringLiteral("Pastas")));
        StatInfo link = reg; link.isLink = true; link.mode = S_IFLNK | 0777;
        QVERIFY(!execEligibility(link, 1000, false).ok); QVERIFY(execEligibility(link, 1000, false).reason.contains(QStringLiteral("link simbólico")));
        StatInfo fifo = reg; fifo.mode = S_IFIFO | 0644;
        QVERIFY(!execEligibility(fifo, 1000, false).ok);
        QVERIFY(!execEligibility(StatInfo(), 1000, false).ok);
    }

    void executeMarkAndUnmarkAFile() {
        QVERIFY(touch(p("ex-mark.sh"), "#!/bin/sh\n"));
        QString err; QVERIFY(changeMode(p("ex-mark.sh"), 0644, &err));
        QPointer<QDialog> d = open({p("ex-mark.sh")});
        openSecurity(d);
        auto* box = executeBox(d);
        QVERIFY(box && box->isEnabled());
        QCOMPARE(box->text(), QStringLiteral("Permitir execução do arquivo como um programa"));
        QCOMPARE(box->checkState(), Qt::Unchecked);
        QVERIFY(!box->isTristate());
        QVERIFY(child<QLabel>(d, "propsExecuteCaption") && child<QLabel>(d, "propsExecuteCaption")->text() == QStringLiteral("Executar"));
        QVERIFY(!child<QPushButton>(d, "propsApply")->isEnabled());                  // reflects the file, nothing pending
        // mark: nothing happens to the file until Aplicar
        box->click();
        QCOMPARE(box->checkState(), Qt::Checked);
        QCOMPARE(octal(p("ex-mark.sh")), QStringLiteral("644"));
        QVERIFY(child<QPushButton>(d, "propsApply")->isEnabled());
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-mark.sh")), QStringLiteral("755"));                     // x for owner, group and others (all can read)
        // the Permissões list above shows the new mode too (Dono: Leitura+Gravação+Execução), not the one from when the window opened
        auto* classes = d->findChild<QListWidget*>(QStringLiteral("propsClasses"));
        QCOMPARE(d->findChild<QWidget*>(QStringLiteral("propsPermissions"))->property("allowedRows").toString(), QStringLiteral("111"));
        classes->setCurrentRow(2);                                                    // Outros: Leitura + Execução now
        QCOMPARE(d->findChild<QWidget*>(QStringLiteral("propsPermissions"))->property("allowedRows").toString(), QStringLiteral("101"));
        classes->setCurrentRow(0);
        QCOMPARE(box->checkState(), Qt::Checked);
        QVERIFY(!child<QPushButton>(d, "propsApply")->isEnabled());
        QVERIFY(access(QFile::encodeName(p("ex-mark.sh")).constData(), X_OK) == 0);   // it really runs
        // unmark
        box->click();
        QCOMPARE(box->checkState(), Qt::Unchecked);
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-mark.sh")), QStringLiteral("644"));
        QCOMPARE(d->findChild<QWidget*>(QStringLiteral("propsPermissions"))->property("allowedRows").toString(), QStringLiteral("110"));
        QVERIFY(access(QFile::encodeName(p("ex-mark.sh")).constData(), X_OK) != 0);
        // OK applies too and closes
        box->click();
        child<QPushButton>(d, "propsOk")->click();
        QCOMPARE(octal(p("ex-mark.sh")), QStringLiteral("755"));
        QTRY_VERIFY(!d);
    }
    void executeCancelChangesNothing() {
        QVERIFY(touch(p("ex-cancel.sh"), "x"));
        QString err; QVERIFY(changeMode(p("ex-cancel.sh"), 0600, &err));
        QPointer<QDialog> d = open({p("ex-cancel.sh")});
        openSecurity(d);
        executeBox(d)->click();
        child<QPushButton>(d, "propsCancel")->click();
        QTRY_VERIFY(!d);
        QCOMPARE(octal(p("ex-cancel.sh")), QStringLiteral("600"));
    }
    void executeKeepsOtherBitsAndFollowsReaders() {
        QVERIFY(touch(p("ex-bits.bin"), "x"));
        QString err; QVERIFY(changeMode(p("ex-bits.bin"), 01640, &err));              // sticky (kept), group can read, others cannot  [was 04640: set-user-ID is now cleared, see executeAllowedOnAFileWithInertSetuidDoesNotArmIt]
        QPointer<QDialog> d = open({p("ex-bits.bin")});
        openSecurity(d);
        executeBox(d)->click();
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-bits.bin")), QStringLiteral("1750"));                   // x for owner + group only: others had no r
        executeBox(d)->click();
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-bits.bin")), QStringLiteral("1640"));
    }
    void executeOnAReadOnlyFile() {
        QVERIFY(touch(p("ex-ro.txt"), "x"));
        QString err; QVERIFY(changeMode(p("ex-ro.txt"), 0444, &err));                 // Somente leitura (no write bit at all)
        QPointer<QDialog> d = open({p("ex-ro.txt")});
        openSecurity(d);
        QVERIFY(executeBox(d)->isEnabled());                                          // the owner may still chmod it
        QCOMPARE(executeBox(d)->checkState(), Qt::Unchecked);
        executeBox(d)->click();
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-ro.txt")), QStringLiteral("555"));                      // no write bit appeared
        QVERIFY(!(statPath(p("ex-ro.txt")).mode & 0222));
    }
    void executePartialStateIsATriStateAndChangesNothing() {
        QVERIFY(touch(p("ex-part.sh"), "x"));
        QString err; QVERIFY(changeMode(p("ex-part.sh"), 0744, &err));                // only the owner has x, the others can read
        QPointer<QDialog> d = open({p("ex-part.sh")});
        openSecurity(d);
        auto* box = executeBox(d);
        QVERIFY(box->isTristate());
        QCOMPARE(box->checkState(), Qt::PartiallyChecked);
        QVERIFY(!child<QPushButton>(d, "propsApply")->isEnabled());                   // leaving it Mixed is not a change
        QVERIFY(box->toolTip().contains(QStringLiteral("diferentes")));
        child<QPushButton>(d, "propsOk")->click();                                     // OK with nothing chosen
        QTRY_VERIFY(!d);
        QCOMPARE(octal(p("ex-part.sh")), QStringLiteral("744"));
        // now pick a side
        d = open({p("ex-part.sh")});
        openSecurity(d);
        box = executeBox(d);
        while(box->checkState() != Qt::Checked) box->click();                          // Qt's tri-state cycle reaches Marcado
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-part.sh")), QStringLiteral("755"));
        QVERIFY(!box->isTristate());
        QCOMPARE(box->checkState(), Qt::Checked);
    }
    void executeMultipleSelectionIsATriState() {
        for(const char* name : {"ex-m1.sh", "ex-m2.sh", "ex-m3.sh"}) QVERIFY(touch(p(name), "x"));
        QString err;
        QVERIFY(changeMode(p("ex-m1.sh"), 0644, &err)); QVERIFY(changeMode(p("ex-m2.sh"), 0755, &err)); QVERIFY(changeMode(p("ex-m3.sh"), 0600, &err));
        QPointer<QDialog> d = open({p("ex-m1.sh"), p("ex-m2.sh"), p("ex-m3.sh")});
        QVERIFY(d);
        openSecurity(d);                                                               // several items: the tab exists with the option only
        QVERIFY(!d->findChild<QListWidget*>(QStringLiteral("propsClasses")));
        auto* box = executeBox(d);
        QVERIFY(box && box->isEnabled() && box->isTristate());
        QCOMPARE(box->checkState(), Qt::PartiallyChecked);
        QVERIFY(!child<QPushButton>(d, "propsApply")->isEnabled());
        while(box->checkState() != Qt::Checked) box->click();
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-m1.sh")), QStringLiteral("755"));
        QCOMPARE(octal(p("ex-m2.sh")), QStringLiteral("755"));
        QCOMPARE(octal(p("ex-m3.sh")), QStringLiteral("700"));                        // owner only: nobody else could read it
        QCOMPARE(box->checkState(), Qt::Checked);                                     // all agree now: no tri-state any more
        QVERIFY(!box->isTristate());
        box->click();
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-m1.sh")), QStringLiteral("644"));
        QCOMPARE(octal(p("ex-m2.sh")), QStringLiteral("644"));
        QCOMPARE(octal(p("ex-m3.sh")), QStringLiteral("600"));
    }
    void executeMultipleSelectionSkipsFoldersLinksAndForeignFiles() {
        QVERIFY(touch(p("ex-s1.sh"), "x")); QVERIFY(touch(p("ex-outside.sh"), "x"));
        QVERIFY(QDir().mkpath(p("ex-folder")));
        QString err;
        QVERIFY(changeMode(p("ex-s1.sh"), 0644, &err)); QVERIFY(changeMode(p("ex-outside.sh"), 0644, &err));
        QVERIFY(changeMode(p("ex-folder"), 0750, &err));
        QVERIFY(QFile::link(p("ex-outside.sh"), p("ex-s1.lnk")));
        QPointer<QDialog> d = open({p("ex-s1.sh"), p("ex-folder"), p("ex-s1.lnk")});
        openSecurity(d);
        auto* box = executeBox(d);
        QVERIFY(box->isEnabled());
        QCOMPARE(box->checkState(), Qt::Unchecked);                                    // judged by the one regular file only
        QVERIFY2(box->toolTip().contains(QStringLiteral("2 de 3 itens não serão alterados")), qPrintable(box->toolTip()));
        box->click();
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-s1.sh")), QStringLiteral("755"));
        QCOMPARE(octal(p("ex-folder")), QStringLiteral("750"));                       // the folder was not touched
        QCOMPARE(octal(p("ex-outside.sh")), QStringLiteral("644"));                   // nor the file the link points to
    }
    void executeIsDisabledForAFolderWithTheReason() {
        QVERIFY(QDir().mkpath(p("ex-dir")));
        QPointer<QDialog> d = open({p("ex-dir")});
        openSecurity(d);
        auto* box = executeBox(d);
        QVERIFY(box);
        QVERIFY(!box->isEnabled());
        QVERIFY2(box->toolTip().contains(QStringLiteral("Pastas")), qPrintable(box->toolTip()));
        QCOMPARE(box->checkState(), Qt::Unchecked);
        QVERIFY(!child<QPushButton>(d, "propsApply")->isEnabled());
        // several folders: also disabled, one reason
        QVERIFY(QDir().mkpath(p("ex-dir2")));
        d = open({p("ex-dir"), p("ex-dir2")});
        openSecurity(d);
        QVERIFY(!executeBox(d)->isEnabled());
        QVERIFY(executeBox(d)->toolTip().contains(QStringLiteral("Pastas")));
    }
    void executeIsDisabledForASymlinkAndNeverFollowsIt() {
        QVERIFY(touch(p("ex-target.sh"), "x"));
        QString err; QVERIFY(changeMode(p("ex-target.sh"), 0644, &err));
        QVERIFY(QFile::link(p("ex-target.sh"), p("ex-link.sh")));
        // the Properties of the link: off, with the reason
        QPointer<QDialog> d = open({p("ex-link.sh")});
        openSecurity(d);
        QVERIFY(!executeBox(d)->isEnabled());
        QVERIFY2(executeBox(d)->toolTip().contains(QStringLiteral("link simbólico")), qPrintable(executeBox(d)->toolTip()));
        // and the primitive refuses it, whichever way it is called
        QString why;
        QVERIFY(!setExecutable(p("ex-link.sh"), true, &why));
        QVERIFY2(why.contains(QStringLiteral("link simbólico")), qPrintable(why));
        QCOMPARE(octal(p("ex-target.sh")), QStringLiteral("644"));
        // a link out of the folder (into a directory the test owns, away from the fixture's own)
        QTemporaryDir other; QVERIFY(other.isValid());
        const QString far = other.filePath(QStringLiteral("far.sh"));
        QVERIFY(touch(far, "x")); QVERIFY(changeMode(far, 0640, &err));
        QVERIFY(QFile::link(far, p("ex-far.lnk")));
        QVERIFY(!setExecutable(p("ex-far.lnk"), true, &why));
        QCOMPARE(octal(far), QStringLiteral("640"));
        // a dangling link and a link to a folder
        QVERIFY(QFile::link(p("does-not-exist"), p("ex-dangling.lnk")));
        QVERIFY(!setExecutable(p("ex-dangling.lnk"), true, &why));
        QVERIFY(QFile::link(dir_.path(), p("ex-dirlink")));
        QVERIFY(!setExecutable(p("ex-dirlink"), true, &why));
        // a folder / a FIFO are not files to run either
        QVERIFY(!setExecutable(dir_.path(), true, &why));
        QVERIFY(why.contains(QStringLiteral("não é um arquivo comum")));
        QVERIFY(mkfifo(QFile::encodeName(p("ex-fifo")).constData(), 0644) == 0);
        QVERIFY(::chmod(QFile::encodeName(p("ex-fifo")).constData(), 0644) == 0);       // mkfifo honours the umask of the process: the fixture must not depend on it
        QVERIFY(!setExecutable(p("ex-fifo"), true, &why));
        QCOMPARE(octal(p("ex-fifo")), QStringLiteral("644"));
    }
    // ---- review: setuid/setgid, the unreadable message without /proc, a chmod that did nothing ------------------------------------
    void executeAllowedOnAFileWithInertSetuidDoesNotArmIt() {
        QVERIFY(touch(p("ex-suid.sh"), "x"));
        QString err;
        QVERIFY(changeMode(p("ex-suid.sh"), 04644, &err));
        QCOMPARE(octal(p("ex-suid.sh")), QStringLiteral("4644"));
        QVERIFY2(setExecutable(p("ex-suid.sh"), true, &err), qPrintable(err));
        QCOMPARE(octal(p("ex-suid.sh")), QStringLiteral("755"));            // executable, and NOT set-user-ID
        QVERIFY(setExecutable(p("ex-suid.sh"), false, &err));
        QCOMPARE(octal(p("ex-suid.sh")), QStringLiteral("644"));
        // a set-user-ID file that already runs keeps it (the user did not ask to change that)
        QVERIFY(changeMode(p("ex-suid.sh"), 04755, &err));
        QVERIFY(setExecutable(p("ex-suid.sh"), true, &err));
        QCOMPARE(octal(p("ex-suid.sh")), QStringLiteral("4755"));
        // ... but one that ran only for the owner is NOT extended to group/others (04744 -> 755, 04754 -> 755, 02754 -> 755), on the real file
        for(const auto& c : {std::pair<int, const char*>{04744, "755"}, {04754, "755"}, {02754, "755"}, {04655, "4755"}}) {
            QVERIFY(changeMode(p("ex-suid.sh"), mode_t(c.first), &err));
            QVERIFY2(setExecutable(p("ex-suid.sh"), true, &err), qPrintable(err));
            QCOMPARE(octal(p("ex-suid.sh")), QString::fromLatin1(c.second));
        }
    }
    void executeWithoutProcExplainsItInsteadOfSayingNoSuchFile() {
        QVERIFY(touch(p("ex-noproc.sh"), "x"));
        QString err;
        QVERIFY(changeMode(p("ex-noproc.sh"), 0644, &err));
        setProcFdDirForTest(dir_.path() + QStringLiteral("/no-such-proc/self/fd"));
        const bool ok = setExecutable(p("ex-noproc.sh"), true, &err);
        setProcFdDirForTest(QString());
        QVERIFY(!ok);
        QVERIFY2(err.startsWith(p("ex-noproc.sh") + QStringLiteral(": ")), qPrintable(err));
        QVERIFY2(err.contains(QStringLiteral("/proc")), qPrintable(err));                       // says what is missing
        QVERIFY2(!err.contains(QStringLiteral("No such file")) && !err.contains(QStringLiteral("inexistente")), qPrintable(err));   // not the misleading errno text
        QCOMPARE(octal(p("ex-noproc.sh")), QStringLiteral("644"));
    }
    static int chmodThatDoesNothing(const char*, mode_t) { return 0; }
    void executeWarnsWhenTheFilesystemAcceptsChmodButKeepsTheMode() {
        QVERIFY(touch(p("ex-fixedmode.sh"), "x"));
        QString err;
        QVERIFY(changeMode(p("ex-fixedmode.sh"), 0644, &err));
        setChmodForTest(&chmodThatDoesNothing);               // what vfat / ntfs / some FUSE mounts do
        const bool ok = setExecutable(p("ex-fixedmode.sh"), true, &err);
        setChmodForTest(nullptr);
        QVERIFY2(!ok, "reported success although the file is not executable");
        QVERIFY2(err.startsWith(p("ex-fixedmode.sh") + QStringLiteral(": ")), qPrintable(err));
        QVERIFY2(err.contains(QStringLiteral("não aplicou")) && err.contains(QStringLiteral("vfat")), qPrintable(err));
        QCOMPARE(octal(p("ex-fixedmode.sh")), QStringLiteral("644"));
        // the real thing still works afterwards
        QVERIFY(setExecutable(p("ex-fixedmode.sh"), true, &err));
        QCOMPARE(octal(p("ex-fixedmode.sh")), QStringLiteral("755"));
    }
    void executeIsDisabledForAFileOfAnotherOwner() {
        if(geteuid() == 0) QSKIP("root may change any file");
        if(statPath(QStringLiteral("/proc/version")).uid == geteuid()) QSKIP("fixture is owned by this user");
        QPointer<QDialog> d = open({QStringLiteral("/proc/version")});
        openSecurity(d);
        QVERIFY(!executeBox(d)->isEnabled());
        QVERIFY2(executeBox(d)->toolTip().contains(QStringLiteral("dono")), qPrintable(executeBox(d)->toolTip()));
        QString why;
        QVERIFY(!setExecutable(QStringLiteral("/proc/version"), true, &why));          // the system says no: reported with the path, not swallowed
        QVERIFY2(why.startsWith(QStringLiteral("/proc/version: ")), qPrintable(why));
    }
    void executeErrorIsShownAndTheDialogStaysOpen() {
        QVERIFY(touch(p("ex-gone.sh"), "x"));
        QString err; QVERIFY(changeMode(p("ex-gone.sh"), 0644, &err));
        QPointer<QDialog> d = open({p("ex-gone.sh")});
        openSecurity(d);
        executeBox(d)->click();
        QVERIFY(child<QPushButton>(d, "propsApply")->isEnabled());
        QStringList shown;
        const auto saved = prompts().error;
        prompts().error = [&](QWidget*, const QString& text) { shown << text; };
        QVERIFY(QFile::remove(p("ex-gone.sh")));                                       // the file vanishes before Aplicar
        child<QPushButton>(d, "propsOk")->click();                                     // OK: the failure keeps the window
        prompts().error = saved;
        QCOMPARE(shown.size(), 1);
        QVERIFY2(shown.first().contains(QStringLiteral("ex-gone.sh")), qPrintable(shown.first()));
        QVERIFY(d && d->isVisible());
        QVERIFY(!child<QPushButton>(d, "propsApply")->isEnabled() || executeBox(d)->isEnabled());   // consistent with what is on disk now
        QVERIFY(!executeBox(d)->isEnabled());                                          // nothing left to change
    }
    void executeStatePartlyAppliedIsShownAsItIs() {
        // two files; the second cannot be changed (made unwritable-by-us is not possible for the owner, so remove it): the first is
        // changed, the error is reported, and the box shows what is on disk (the first changed, only one eligible item left)
        QVERIFY(touch(p("ex-p1.sh"), "x")); QVERIFY(touch(p("ex-p2.sh"), "x"));
        QString err; QVERIFY(changeMode(p("ex-p1.sh"), 0644, &err)); QVERIFY(changeMode(p("ex-p2.sh"), 0644, &err));
        QPointer<QDialog> d = open({p("ex-p1.sh"), p("ex-p2.sh")});
        openSecurity(d);
        executeBox(d)->click();
        QStringList shown;
        const auto saved = prompts().error;
        prompts().error = [&](QWidget*, const QString& text) { shown << text; };
        QVERIFY(QFile::remove(p("ex-p2.sh")));
        QVERIFY(clickApply(d));
        prompts().error = saved;
        QCOMPARE(octal(p("ex-p1.sh")), QStringLiteral("755"));
        QCOMPARE(shown.size(), 1);
        QVERIFY(shown.first().contains(QStringLiteral("ex-p2.sh")));
        QCOMPARE(executeBox(d)->checkState(), Qt::Checked);                            // what is on disk (the one remaining file)
    }
    void executeSurvivesTheRenameOfTheFile() {
        QVERIFY(touch(p("ex-rn.sh"), "x"));
        QString err; QVERIFY(changeMode(p("ex-rn.sh"), 0644, &err));
        QPointer<QDialog> d = open({p("ex-rn.sh")});
        auto* name = child<QLineEdit>(d, "propsName");
        name->setText(QStringLiteral("ex-renamed.sh"));
        openSecurity(d);
        executeBox(d)->click();
        QVERIFY(clickApply(d));
        QVERIFY(QFile::exists(p("ex-renamed.sh")));
        QCOMPARE(octal(p("ex-renamed.sh")), QStringLiteral("755"));
        executeBox(d)->click();                                                        // a second change after the rename hits the new path
        QVERIFY(clickApply(d));
        QCOMPARE(octal(p("ex-renamed.sh")), QStringLiteral("644"));
    }
    void executeBoxWrapsInsteadOfClipping() {
        QVERIFY(touch(p("ex-wrap.sh"), "x"));
        struct Restore { QFont font = QApplication::font(); ~Restore() { QApplication::setFont(font); qputenv("EXPLORER_PROPS_SCREEN", "3000x2000"); } } restore;
        qputenv("EXPLORER_PROPS_SCREEN", "3000x2000");
        for(const int px : {12, 15, 18, 24}) {
            QFont f = QApplication::font(); f.setPixelSize(px); QApplication::setFont(f);
            QPointer<QDialog> d = open({p("ex-wrap.sh")});
            d->show();
            openSecurity(d);
            auto* box = executeBox(d);
            QVERIFY(box);
            const QFontMetricsF fm(box->font(), box);
            const double need = fm.boundingRect(QRectF(0, 0, box->width() - qRound(19 * qMax(1.0, px / 12.0)) - 2, 1e5), Qt::TextWordWrap, box->text()).height();
            QVERIFY2(box->height() + 0.5 >= need, qPrintable(QStringLiteral("%1 px: box %2 px high, text needs %3").arg(px).arg(box->height()).arg(need)));
            QVERIFY2(box->sizeHint().width() <= box->width(), qPrintable(QString::number(px)));
            // fully inside its page (it may scroll, never be cut off by the page's frame)
            QVERIFY2(box->geometry().bottom() < box->parentWidget()->height(), qPrintable(QString::number(px)));
            QVERIFY2(box->geometry().right() < box->parentWidget()->width(), qPrintable(QString::number(px)));
            delete d;
        }
    }
    void executeBoxIsPaintedWithTheStateOfTheFile() {
        QVERIFY(touch(p("ex-paint.sh"), "x"));
        QString err; QVERIFY(changeMode(p("ex-paint.sh"), 0755, &err));
        QPointer<QDialog> d = open({p("ex-paint.sh")});
        d->show();
        openSecurity(d);
        QVERIFY(QTest::qWaitForWindowExposed(d));
        auto* box = executeBox(d);
        QVERIFY(box->isVisible());
        const QImage on = grabBox(box);
        QVERIFY(!on.isNull());
        box->click();                                                                   // -> Unchecked
        QCoreApplication::processEvents();
        const QImage off = grabBox(box);
        QVERIFY2(on != off, "marked and unmarked boxes look the same");
    }

    // ---- details
    void detailsHasReferenceGroups() {
        QVERIFY(touch(p("d.txt"), "x"));
        auto* d = open({p("d.txt")});
        auto* tree = d->findChild<QTreeWidget*>(QStringLiteral("propsDetails"));
        QVERIFY(tree);
        QStringList groups;
        for(int i = 0; i < tree->topLevelItemCount(); ++i) groups << tree->topLevelItem(i)->text(0);
        QCOMPARE(groups, (QStringList{QStringLiteral("Descrição"), QStringLiteral("Arquivo")}));
        QCOMPARE(tree->topLevelItem(0)->child(0)->text(1), QString());   // empty when unknown, nothing invented
    }
    void imageDetailsFromReader() {
        QImage img(7, 5, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(p("pic.png")));
        auto* d = open({p("pic.png")});
        auto* tree = d->findChild<QTreeWidget*>(QStringLiteral("propsDetails"));
        QStringList groups;
        for(int i = 0; i < tree->topLevelItemCount(); ++i) groups << tree->topLevelItem(i)->text(0);
        QVERIFY(groups.contains(QStringLiteral("Imagem")));
        auto* image = tree->topLevelItem(groups.indexOf(QStringLiteral("Imagem")));
        QCOMPARE(image->child(0)->text(1), QStringLiteral("7 x 5"));
    }

    // ---- theme isolation
    void lightThemeIsScoped() {
        const auto saved = QApplication::palette();
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(32, 32, 32));
        dark.setColor(QPalette::WindowText, Qt::white);
        QApplication::setPalette(dark);
        QWidget outsider;
        QVERIFY(touch(p("light.txt")));
        auto* d = open({p("light.txt")});
        QCOMPARE(d->palette().color(QPalette::Window), QColor(0xf0, 0xf0, 0xf0));
        QCOMPARE(d->findChild<QLineEdit*>()->palette().color(QPalette::Base), QColor(Qt::white));
        QCOMPARE(outsider.palette().color(QPalette::Window), QColor(32, 32, 32));
        QVERIFY(qApp->styleSheet().isEmpty() || !qApp->styleSheet().contains(QStringLiteral("explorerProperties")));
        QImage shot = d->grab().toImage();
        QVERIFY(qGray(shot.pixel(200, 250)) > 200);   // page body is light
        QApplication::setPalette(saved);
    }

    void openPropertiesRefreshesIconLabels_data() {
        QTest::addColumn<bool>("titleIcon");
        QTest::addColumn<bool>("securityOpen");
        QTest::newRow("title-16px") << true << false;
        QTest::newRow("general-32px") << false << false;
        QTest::newRow("general-32px-while-on-security") << false << true;
    }
    void openPropertiesRefreshesIconLabels() {
        QFETCH(bool, titleIcon);
        QFETCH(bool, securityOpen);
        if(!ExplorerIcons::cleanSetAvailable()) QSKIP("requires both icon sets");
        auto* app = static_cast<Application*>(qApp);
        const auto restore = qScopeGuard([app, previous = app->settings().cleanIconSet()] { app->setCleanIconSet(previous); });
        app->setCleanIconSet(true);
        QVERIFY(QDir().mkpath(p("live-props")));
        QVERIFY(touch(p("live-props/keep.txt")));
        const auto info = infoFor(p("live-props"));
        QVERIFY(info->icon());
        QPointer<QDialog> dialog = showExplorerProperties(info, nullptr);
        QVERIFY(dialog);
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        auto* generalIcon = child<QLabel>(dialog, "propsIcon");
        auto* title = child<QWidget>(dialog, "propsTitle");
        QVERIFY(generalIcon && title);
        QLabel* label = generalIcon;
        if(titleIcon) {
            label = nullptr;
            for(auto* candidate : title->findChildren<QLabel*>(QString(), Qt::FindDirectChildrenOnly)) {
                if(candidate->size() == QSize(16, 16)) label = candidate;
            }
        }
        QVERIFY(label);
        auto* name = child<QLineEdit>(dialog, "propsName");
        auto* readOnly = child<QCheckBox>(dialog, "propsReadOnly");
        auto* apply = child<QPushButton>(dialog, "propsApply");
        auto* tabs = child<QWidget>(dialog, "propsTabs");
        auto* classes = child<QListWidget>(dialog, "propsClasses");
        QVERIFY(name && readOnly && apply && tabs && classes);
        QTRY_COMPARE(child<QLabel>(dialog, "propsContains")->text(), QStringLiteral("1 Arquivo, 0 Pastas"));
        const QString originalTitle = dialog->windowTitle();
        const QString originalSize = child<QLabel>(dialog, "propsSize")->text();
        const auto cleanPixmap = label->pixmap().toImage();
        QVERIFY(!cleanPixmap.isNull());
        QCoreApplication::processEvents();
        const auto cleanPixels = paintedRegion(label, label->rect());
        QVERIFY(!cleanPixels.isNull());
        name->setFocus();
        name->selectAll();
        QTest::keyClicks(name, QStringLiteral("unsaved name"));
        name->setSelection(2, 4);
        readOnly->setChecked(true);
        QVERIFY(apply->isEnabled());
        if(securityOpen) {
            QTest::mouseClick(tabs, Qt::LeftButton, {}, QPoint(60, 9));
            QVERIFY(classes->isVisible());
            classes->setCurrentRow(1);
        }
        app->setCleanIconSet(false);
        const auto fluentPixmap = info->icon()->qicon().pixmap(label->size()).toImage();
        QVERIFY(!fluentPixmap.isNull());
        QVERIFY(cleanPixmap != fluentPixmap);   // fixture actually has different artwork at this size
        QVERIFY(dialog && dialog->isVisible());
        QCOMPARE(dialog->windowTitle(), originalTitle);
        QCOMPARE(child<QLabel>(dialog, "propsSize")->text(), originalSize);
        QCOMPARE(name->text(), QStringLiteral("unsaved name"));
        QVERIFY(readOnly->isChecked() && apply->isEnabled());
        if(securityOpen) {
            QVERIFY(classes->isVisible() && !label->isVisible());
            QCOMPARE(classes->currentRow(), 1);
        } else {
            QVERIFY(name->hasFocus());
            QCOMPARE(name->selectionStart(), 2);
            QCOMPARE(name->selectedText(), QStringLiteral("save"));
        }
        QVERIFY2(label->pixmap().toImage() == fluentPixmap, "O QLabel reteve o pixmap anterior à troca");
        if(securityOpen) QTest::mouseClick(tabs, Qt::LeftButton, {}, QPoint(20, 9));
        QVERIFY(label->isVisible());
        QTRY_VERIFY(!paintedRegion(label, label->rect()).isNull() && paintedRegion(label, label->rect()) != cleanPixels);
        app->setCleanIconSet(true);
        QCOMPARE(label->pixmap().toImage(), cleanPixmap);
        QTRY_COMPARE(paintedRegion(label, label->rect()), cleanPixels);
        QVERIFY(QFile::exists(p("live-props/keep.txt")));   // switching did not apply the pending edit
    }

    void existingWindowsRefreshSeparateSurfaces() {
        if(!ExplorerIcons::cleanSetAvailable()) QSKIP("requires both icon sets");
        auto* app = static_cast<Application*>(qApp);
        const auto restore = qScopeGuard([app, previous = app->settings().cleanIconSet()] { app->setCleanIconSet(previous); });
        app->setCleanIconSet(true);
        QVERIFY(QDir().mkpath(p("live-windows/folder")));
        QVERIFY(touch(p("live-windows/selected.txt")));
        const auto path = Fm::FilePath::fromLocalPath(QFile::encodeName(p("live-windows")).constData());
        MainWindow first(path), second(path);
        struct Surface {
            QToolButton* refresh;
            QAbstractItemView* list;
            QModelIndex folder;
            QMenu* more;
            QAction* favorite;
        };
        const auto capture = [](const Surface& s) {
            QCoreApplication::processEvents();
            const QRect row = s.list->visualRect(s.folder);
            const QImage bar = paintedRegion(s.refresh, s.refresh->rect());
            const QImage list = paintedRegion(s.list->viewport(), row.intersected(s.list->viewport()->rect()));
            s.more->popup(s.refresh->mapToGlobal(QPoint(0, s.refresh->height())));
            const bool exposed = QTest::qWaitForWindowExposed(s.more);
            QRect iconLane = s.more->actionGeometry(s.favorite);
            iconLane.setWidth(qMin(iconLane.width(), 30));
            const QImage popup = exposed ? paintedRegion(s.more, iconLane) : QImage();
            s.more->hide();
            QCoreApplication::processEvents();
            return std::array{bar, list, popup};
        };
        std::array<Surface, 2> surfaces;
        const std::array windows{&first, &second};
        for(size_t i = 0; i < windows.size(); ++i) {
            auto* window = windows[i];
            window->resize(900, 560);
            window->show();
            QVERIFY(QTest::qWaitForWindowExposed(window));
            auto* page = window->currentPage();
            QVERIFY(page);
            page->setViewMode(Fm::FolderView::DetailedListMode);
            auto* view = page->folderView();
            QTRY_VERIFY(view->childView()->model() && view->childView()->model()->rowCount() == 2);
            auto* refresh = window->findChild<QToolButton*>(QStringLiteral("explorerRefresh"));
            auto* list = view->childView();
            auto* more = window->findChild<QMenu*>(QStringLiteral("explorerMoreMenu"));
            QVERIFY(refresh && refresh->isVisible() && list->isVisible() && more);
            QAction* favorite = nullptr;
            for(auto* action : more->actions()) if(action->text() == window->tr("Adicionar a favoritos")) favorite = action;
            QVERIFY(favorite && !favorite->icon().isNull());
            auto* model = list->model();
            auto folder = model->index(0, 0);
            auto file = model->index(1, 0);
            if(folder.data().toString() != QStringLiteral("folder")) std::swap(folder, file);
            QCOMPARE(folder.data().toString(), QStringLiteral("folder"));
            QCOMPARE(file.data().toString(), QStringLiteral("selected.txt"));
            QVERIFY(!list->visualRect(folder).isEmpty());
            list->selectionModel()->select(file, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            surfaces[i] = {refresh, list, folder, more, favorite};
        }
        const auto info = infoFor(p("live-windows/folder"));
        QPointer<QDialog> dialog = showExplorerProperties(info, &first);
        QVERIFY(dialog && QTest::qWaitForWindowExposed(dialog));
        auto* label = child<QLabel>(dialog, "propsIcon");
        auto* name = child<QLineEdit>(dialog, "propsName");
        QVERIFY(label && name);
        name->setText(QStringLiteral("edição pendente"));
        QCoreApplication::processEvents();
        const auto cleanLabel = paintedRegion(label, label->rect());
        QVERIFY(!cleanLabel.isNull());
        const auto clean1 = capture(surfaces[0]);
        const auto clean2 = capture(surfaces[1]);
        const std::array<const char*, 3> regions{"botão de navegação", "linha da lista", "ícone do menu Mais reaberto"};
        for(const auto& shot : {clean1, clean2}) for(size_t i = 0; i < regions.size(); ++i) QVERIFY2(!shot[i].isNull(), regions[i]);
        const auto iconPixels = [](MainWindow* w) { return w->windowHandle()->icon().pixmap(32, 32).toImage(); };
        const auto cleanIcon = iconPixels(&first);
        QVERIFY(!cleanIcon.isNull());
        QCOMPARE(iconPixels(&second), cleanIcon);
        QSignalSpy firstIconChanged(&first, &QWidget::windowIconChanged);
        QSignalSpy secondIconChanged(&second, &QWidget::windowIconChanged);
        const auto firstKey = first.windowHandle()->icon().cacheKey();
        const auto secondKey = second.windowHandle()->icon().cacheKey();
        app->setCleanIconSet(false);
        const auto fluent1 = capture(surfaces[0]);
        const auto fluent2 = capture(surfaces[1]);
        QVERIFY(dialog && dialog->isVisible());
        QCOMPARE(name->text(), QStringLiteral("edição pendente"));
        for(size_t i = 0; i < regions.size(); ++i) {
            QVERIFY2(!fluent1[i].isNull() && fluent1[i] != clean1[i], regions[i]);
            QVERIFY2(!fluent2[i].isNull() && fluent2[i] != clean2[i], regions[i]);
            qInfo("Clean → Fluent nas duas janelas: %s", regions[i]);
        }
        QVERIFY(!iconPixels(&first).isNull() && iconPixels(&first) != cleanIcon);
        QCOMPARE(iconPixels(&second), iconPixels(&first));
        // The dynamic engine paints new pixels even with the old QIcon. It must also be republished to QWindow.
        QCOMPARE(firstIconChanged.count(), 1);
        QCOMPARE(secondIconChanged.count(), 1);
        QVERIFY(first.windowHandle()->icon().cacheKey() != firstKey);
        QVERIFY(second.windowHandle()->icon().cacheKey() != secondKey);
        QTRY_VERIFY(!paintedRegion(label, label->rect()).isNull() && paintedRegion(label, label->rect()) != cleanLabel);
        app->setCleanIconSet(true);
        QVERIFY(capture(surfaces[0]) == clean1);
        QVERIFY(capture(surfaces[1]) == clean2);
        QCOMPARE(iconPixels(&first), cleanIcon);
        QCOMPARE(iconPixels(&second), cleanIcon);
        QCOMPARE(firstIconChanged.count(), 2);
        QCOMPARE(secondIconChanged.count(), 2);
        QVERIFY(dialog && dialog->isVisible());
        QCOMPARE(name->text(), QStringLiteral("edição pendente"));
        QTRY_COMPARE(paintedRegion(label, label->rect()), cleanLabel);
        qInfo("Clean restaurado nas duas janelas, no menu e em Propriedades; ícones republicados em QWindow");
    }

    // ---- entry points really reach the new dialog (and never Fm::FilePropsDialog)
    static int legacyDialogs() {
        int n = 0;
        for(auto* w : QApplication::topLevelWidgets()) if(w->inherits("Fm::FilePropsDialog")) ++n;
        return n;
    }
    static QDialog* ours() {
        for(auto* w : QApplication::topLevelWidgets()) if(w->objectName() == QLatin1String("explorerProperties") && w->isVisible()) return static_cast<QDialog*>(w);
        return nullptr;
    }
    void dispatchFileMenu() {
        QVERIFY(touch(p("menu.txt")));
        Fm::FileInfoList list;
        list.push_back(infoFor(p("menu.txt")));
        Fm::FileMenu menu(list, list.front(), Fm::FilePath::fromLocalPath(QFile::encodeName(dir_.path()).constData()));
        explorerInterceptProperties(&menu, nullptr);
        QVERIFY(menu.propertiesAction());
        menu.propertiesAction()->trigger();
        QVERIFY(ours());
        QCOMPARE(ours()->windowTitle(), QStringLiteral("Propriedades de menu.txt"));
        QCOMPARE(legacyDialogs(), 0);
    }
    void dispatchMainWindowAltEnterAndMoreMenu() {
        QVERIFY(QDir().mkpath(p("win")));
        QVERIFY(touch(p("win/sel.txt")));
        MainWindow window(Fm::FilePath::fromLocalPath(QFile::encodeName(p("win")).constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* page = window.currentPage();
        QVERIFY(page);
        QTRY_VERIFY(page->folderView()->model() && page->folderView()->model()->rowCount() > 0);
        page->selectAll();
        QVERIFY(!page->selectedFiles().empty());
        // Alt+Enter: the real QShortcut of the window
        QTest::keyClick(&window, Qt::Key_Enter, Qt::AltModifier);
        QVERIFY2(ours(), "Alt+Enter did not open the new dialog");
        QCOMPARE(ours()->windowTitle(), QStringLiteral("Propriedades de sel.txt"));
        cleanup();
        // menu "…" -> Propriedades
        QAction* found = nullptr;
        for(auto* menu : window.findChildren<QMenu*>()) for(auto* a : menu->actions()) if(a->text() == QStringLiteral("Propriedades")) found = a;
        QVERIFY2(found, "Propriedades missing from the … menu");
        found->trigger();
        QVERIFY(ours());
        QCOMPARE(legacyDialogs(), 0);
        cleanup();
        // folder properties (no selection)
        QMetaObject::invokeMethod(&window, "on_actionFolderProperties_triggered");
        QVERIFY(ours());
        QCOMPARE(ours()->windowTitle(), QStringLiteral("Propriedades de win"));
        cleanup();
        // right-click: real context-menu event on the item view; the popup is the real Fm::FileMenu built by View::prepareFileMenu
        auto* childView = page->folderView()->childView();
        QVERIFY(childView);
        // menu->exec() returns at once on the offscreen platform (no popup grab), so catch the real menu when it is shown.
        struct Catcher : QObject {
            bool triggered = false;
            bool eventFilter(QObject* o, QEvent* e) override {
                if(e->type() == QEvent::Show && o->inherits("Fm::FileMenu") && !triggered) {
                    triggered = true;
                    static_cast<Fm::FileMenu*>(o)->propertiesAction()->trigger();
                }
                return false;
            }
        } catcher;
        qApp->installEventFilter(&catcher);
        const QModelIndex first = childView->model()->index(0, 0);
        const QPoint pos = childView->visualRect(first).center();
        const QPoint global = childView->viewport()->mapToGlobal(pos);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, page->folderView()->mapFromGlobal(global), global);
        QCoreApplication::sendEvent(page->folderView(), &ev);
        qApp->removeEventFilter(&catcher);
        QVERIFY2(catcher.triggered, "right-click did not build a Fm::FileMenu");
        QVERIFY2(ours(), "context-menu Propriedades did not open the new dialog");
        QCOMPARE(legacyDialogs(), 0);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    for(auto [k, v] : {std::pair{"HOME", "home"}, {"XDG_CONFIG_HOME", "config"}, {"XDG_DATA_HOME", "data"}, {"XDG_CACHE_HOME", "cache"},
                       {"XDG_STATE_HOME", "state"}, {"XDG_RUNTIME_DIR", "runtime"}}) {
        const auto d = isolated.filePath(QString::fromLatin1(v));
        if(!QDir().mkpath(d)) return 2;
        qputenv(k, d.toUtf8());
    }
    QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=" + isolated.filePath(QStringLiteral("no-bus")).toUtf8()));
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    // The offscreen screen is 800x600 physical (400x300 logical at DPR 2) and Properties is now capped to the usable screen; the pixel
    // suites measure the full-size window, so they run with a pretend big screen. windowIsCappedToTheScreenAndThePageScrolls sets its own.
    qputenv("EXPLORER_PROPS_SCREEN", "3000x2000");
    qunsetenv("EXPLORER_ICON_SET");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    PropertiesTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_explorerproperties.moc"
