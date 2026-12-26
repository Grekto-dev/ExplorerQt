// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 19: EVERY dialog of the app follows the application's light/dark scheme (Preferences and Folder Options included), with rounded
// corners, the X in the theme, Windows' button order (OK, Cancel, Apply) and Fluent controls. The same sweep drives the inventory of
// docs/fidelity/dialog-theme-audit.md: `DIALOGTHEME_SHOTS=<dir>` writes a capture of each dialog and every case prints an `AUDIT|` line.
#include "application.h"
#include "bulkrename.h"
#include "connectserverdialog.h"
#include "desktopentrydialog.h"
#include "explorerchooser.h"
#include "explorerchrome.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerfolderoptions.h"
#include "explorerframeddialog.h"
#include "explorermenueditor.h"
#include "explorermessagebox.h"
#include "explorerproperties.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "textfit.h"
#include "exploreraboutdialog.h"
#include "ui_shortcuts.h"

#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/editbookmarksdialog.h>
#include <libfm-qt6/filesearchdialog.h>

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include "explorerfiledialog.h"
#include <QFontDialog>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QProgressDialog>
#include <QProxyStyle>
#include <QPushButton>
#include <QRadioButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <cmath>
#include <functional>
#include <gio/gio.h>

namespace {
double linear(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor& c) { return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue()); }
double contrastOf(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
qreal dprNow() { return qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble(); }

QPalette appPalette(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3), text = dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black);
    const QColor base = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white), button = dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text); p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, base);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, button); p.setColor(QPalette::ButtonText, text); p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Link, dark ? QColor(0x60, 0xcd, 0xff) : QColor(0, 0x67, 0xb8)); p.setColor(QPalette::ToolTipBase, base); p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, dark ? QColor(0xa0, 0xa0, 0xa0) : QColor(0x60, 0x60, 0x60));
    return p;
}

// What the GTK3 platform theme does to the button box: the GNOME order (Apply, Cancel, OK).
class GnomeButtonStyle : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle;
    int styleHint(StyleHint hint, const QStyleOption* o, const QWidget* w, QStyleHintReturn* r) const override {
        if(hint == SH_DialogButtonLayout) return QDialogButtonBox::GnomeLayout;
        return QProxyStyle::styleHint(hint, o, w, r);
    }
};

std::shared_ptr<const Fm::FileInfo> infoFor(const QString& path) {
    GFile* gf = g_file_new_for_path(QFile::encodeName(path).constData());
    GFileInfo* gi = g_file_query_info(gf, "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
    Fm::GFileInfoPtr ptr{gi, false};
    auto fi = std::make_shared<Fm::FileInfo>(ptr, Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData()));
    g_object_unref(gf);
    return fi;
}

bool showAndWait(QWidget* w) {
    w->show();
    const bool ok = QTest::qWaitForWindowExposed(w);
    QTest::qWait(60);   // fonts / palette events rebuild panels in the first ~80 ms of a show
    return ok;
}
}  // namespace

using namespace PCManFM;

class DialogThemeTest : public QObject {
    Q_OBJECT
    QTemporaryDir home_, work_;
    QPalette oldPalette_;
    QString shotDir_;

    struct Case { QString name; std::function<QWidget*(MainWindow*)> make; bool chromeExpected = true; };
    QList<Case> cases() {
        return {
            {QStringLiteral("folderoptions"), [](MainWindow* w) -> QWidget* { showExplorerFolderOptions(w); return w->findChild<QDialog*>(QStringLiteral("explorerFolderOptions")); }},
            {QStringLiteral("preferences"), [](MainWindow* w) -> QWidget* { return new PreferencesDialog(QString(), w); }},
            {QStringLiteral("connect"), [](MainWindow* w) -> QWidget* { return new ConnectServerDialog(w); }},
            {QStringLiteral("launcher"), [](MainWindow* w) -> QWidget* { return new DesktopEntryDialog(w); }},
            {QStringLiteral("bulkrename"), [](MainWindow* w) -> QWidget* { return new BulkRenameDialog(w); }},
            {QStringLiteral("about"), [](MainWindow* w) -> QWidget* { return new ExplorerAboutDialog(w); }},
            {QStringLiteral("shortcuts"), [](MainWindow* w) -> QWidget* {
                auto* d = new QDialog(w); Ui::HiddenShortcutsDialog ui; ui.setupUi(d);
                ui.treeWidget->resizeColumnToContents(0);   // what MainWindow does before it shows the real one
                ui.treeWidget->setColumnWidth(0, ui.treeWidget->columnWidth(0) + 8);
                return d; }},
            {QStringLiteral("bookmarks"), [](MainWindow* w) -> QWidget* { return new Fm::EditBookmarksDialog(Fm::Bookmarks::globalInstance(), w); }},
            {QStringLiteral("search"), [](MainWindow* w) -> QWidget* { return new Fm::FileSearchDialog(QStringList(), w); }},
            {QStringLiteral("input"), [](MainWindow* w) -> QWidget* {
                auto* d = new QInputDialog(w); d->setLabelText(QStringLiteral("Digite um nome:")); d->setTextValue(QStringLiteral("texto")); d->setWindowTitle(QStringLiteral("Entrada")); return d; }},
            {QStringLiteral("color"), [](MainWindow* w) -> QWidget* { auto* d = new QColorDialog(QColor(0x20, 0x80, 0xc0), w); d->setOption(QColorDialog::DontUseNativeDialog); return d; }},
            {QStringLiteral("font"), [](MainWindow* w) -> QWidget* { auto* d = new QFontDialog(w); d->setOption(QFontDialog::DontUseNativeDialog); return d; }},
            {QStringLiteral("filedialog"), [](MainWindow* w) -> QWidget* { auto* d = new QFileDialog(w, QStringLiteral("Abrir"), QDir::rootPath()); d->setOption(QFileDialog::DontUseNativeDialog); return d; }},
            // the app's common dialog (FD-3): Open / Save as / Select folder, in the sweep like every other dialog
            {QStringLiteral("explorerfd-open"), [this](MainWindow* w) -> QWidget* {
                auto* d = new ExplorerFileDialog(w, QStringLiteral("Abrir"), work_.path(), QStringLiteral("Texto (*.txt);;Todos (*)")); d->setFileMode(QFileDialog::ExistingFile); return d; }},
            {QStringLiteral("explorerfd-save"), [this](MainWindow* w) -> QWidget* {
                auto* d = new ExplorerFileDialog(w, QStringLiteral("Salvar como"), work_.path(), QStringLiteral("Texto (*.txt)")); d->setAcceptMode(QFileDialog::AcceptSave); d->selectFile(QStringLiteral("novo.txt")); return d; }},
            {QStringLiteral("explorerfd-folder"), [this](MainWindow* w) -> QWidget* {
                auto* d = new ExplorerFileDialog(w, QStringLiteral("Selecionar pasta"), work_.path()); d->setFileMode(QFileDialog::Directory); return d; }},
            {QStringLiteral("progress"), [](MainWindow* w) -> QWidget* {
                auto* d = new QProgressDialog(QStringLiteral("Renomeando arquivos..."), QStringLiteral("Abortar"), 0, 10, w); d->setMinimumDuration(0); d->setValue(3); return d; }},
            {QStringLiteral("properties"), [this](MainWindow*) -> QWidget* {
                Fm::FileInfoList list; list.push_back(infoFor(work_.path() + QStringLiteral("/a.txt"))); return showExplorerProperties(list, nullptr); }},
            {QStringLiteral("propertiesfolder"), [this](MainWindow*) -> QWidget* {
                Fm::FileInfoList list; list.push_back(infoFor(work_.path())); return showExplorerProperties(list, nullptr); }},
            {QStringLiteral("menueditor"), [](MainWindow* w) -> QWidget* { return ExplorerMenuEditor::showFor(w); }},
            {QStringLiteral("messagebox"), [](MainWindow* w) -> QWidget* {
                auto* b = new ExplorerMessageBox(ExplorerMessageBox::Severity::Warning, QStringLiteral("Aviso"), QStringLiteral("Deseja continuar com a operação?"),
                                                 QMessageBox::Yes | QMessageBox::No, w); b->ensureBuilt(); return b; }},
            // w31: the question after choosing another interface language (Reiniciar agora / Reiniciar depois), the very box the Preferences open
            {QStringLiteral("languagerestart"), [](MainWindow* w) -> QWidget* {
                auto made = PreferencesDialog::makeLanguageRestartBox(w); made.box->ensureBuilt(); return made.box; }},
            {QStringLiteral("qmessagebox"), [](MainWindow* w) -> QWidget* {
                return new QMessageBox(QMessageBox::Warning, QStringLiteral("Aviso"), QStringLiteral("Texto do aviso."), QMessageBox::Ok | QMessageBox::Cancel, w); }},
        };
    }

    // The commonest opaque colour of the grab.
    static QColor bodyOf(const QImage& img) {
        QHash<QRgb, int> hist;
        for(int y = 0; y < img.height(); y += 2)
            for(int x = 0; x < img.width(); x += 2)
                if(qAlpha(img.pixel(x, y)) == 255) ++hist[img.pixel(x, y)];
        QRgb best = 0; int n = -1;
        for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) if(it.value() > n) { n = it.value(); best = it.key(); }
        return QColor::fromRgb(best);
    }
    static int roundedCorners(const QImage& img) {   // how many of the 4 corner pixels are not opaque
        const int w = img.width() - 1, h = img.height() - 1;
        int n = 0;
        for(QPoint p : {QPoint(0, 0), QPoint(w, 0), QPoint(0, h), QPoint(w, h)}) n += qAlpha(img.pixel(p)) < 255;
        return n;
    }
    static ExplorerDialogChrome* chromeOf(QWidget* d) {
        if(auto* dlg = qobject_cast<QDialog*>(d)) {
            if(auto* c = ExplorerDialogSkin::chromeOf(dlg)) return c;
            return dlg->findChild<ExplorerDialogChrome*>();
        }
        return nullptr;
    }
    static QString buttonOrder(QWidget* d) {
        QDialogButtonBox* box = d->findChild<QDialogButtonBox*>();
        if(!box) return QStringLiteral("-");
        QList<QPair<int, QString>> v;
        for(auto* b : box->buttons()) {
            if(!b->isVisibleTo(d)) continue;
            const auto role = box->standardButton(b);
            const QString what = role == QDialogButtonBox::Ok ? QStringLiteral("OK") : role == QDialogButtonBox::Cancel ? QStringLiteral("Cancelar")
                               : role == QDialogButtonBox::Apply ? QStringLiteral("Aplicar") : b->text();
            v << qMakePair(b->mapTo(d, QPoint(0, 0)).x(), what);
        }
        std::sort(v.begin(), v.end());
        QStringList s; for(const auto& p : v) s << p.second;
        return s.join(QLatin1Char('/'));
    }

    struct Probe {
        QString name; bool framed = false, chromeDark = false; QColor body; int corners = 0; QString order; QSize size; bool dark = false;
        bool followsApp() const { return dark ? luminance(body) < 0.12 : luminance(body) > 0.5; }
    };
    Probe probe(QWidget* d, const QString& name, bool dark) {
        Probe p; p.name = name; p.dark = dark; p.size = d->size();
        const QPixmap pm = d->grab();
        const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        p.body = bodyOf(img);
        p.corners = roundedCorners(img);
        if(ExplorerDialogChrome* c = chromeOf(d)) { p.framed = true; p.chromeDark = c->theme().dark; }
        else if(d->windowFlags() & Qt::FramelessWindowHint) { p.framed = true; p.chromeDark = luminance(p.body) < 0.12; }   // Properties / the menu editor paint their own rounded frame
        p.order = buttonOrder(d);
        if(!shotDir_.isEmpty()) pm.save(QStringLiteral("%1/%2-%3-dpr%4.png").arg(shotDir_, name, dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dprNow()));
        return p;
    }
    QString line(const Probe& p) const {
        return QStringLiteral("AUDIT|%1|%2|app=%3|body=%4|follows=%5|framed=%6|chromeDark=%7|cornersTransparent=%8/4|buttons=%9|size=%10x%11")
            .arg(p.name, p.dark ? QStringLiteral("dark") : QStringLiteral("light"), p.dark ? QStringLiteral("dark") : QStringLiteral("light"), p.body.name())
            .arg(p.followsApp()).arg(p.framed).arg(p.chromeDark).arg(p.corners).arg(p.order).arg(p.size.width()).arg(p.size.height());
    }
    // A dialog's visible text is legible (>= 4.5:1) on the pixels of its grab.
    QStringList legibility(QWidget* d, const QString& tag) {
        QStringList problems;
        const QPixmap pm = d->grab();
        const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        const qreal dpr = pm.devicePixelRatio();
        auto ink = [&](const QRect& logical, double min, const QString& what) {
            const QRect r = QRect(QPoint(int(logical.left() * dpr), int(logical.top() * dpr)), QPoint(int((logical.right() + 1) * dpr) - 1, int((logical.bottom() + 1) * dpr) - 1)).intersected(img.rect());
            if(r.width() < 4 || r.height() < 4) return;
            QHash<QRgb, int> hist;
            for(int y = r.top(); y <= r.bottom(); ++y) for(int x = r.left(); x <= r.right(); ++x) ++hist[img.pixel(x, y)];
            QColor bg; int best = -1;
            for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) if(it.value() > best) { best = it.value(); bg = QColor::fromRgba(it.key()); }
            double top = 0; QColor fg = bg;
            for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) { const double c = contrastOf(QColor::fromRgba(it.key()), bg); if(c > top) { top = c; fg = QColor::fromRgba(it.key()); } }
            if(top < min) problems << QStringLiteral("%1 %2: %3 on %4 = %5:1 < %6").arg(tag, what, fg.name(), bg.name()).arg(top, 0, 'f', 2).arg(min);
        };
        auto rectOf = [&](QWidget* w, QMargins m = {}) { return QRect(w->mapTo(d, QPoint(0, 0)), w->size()).marginsRemoved(m); };
        for(QWidget* w : d->findChildren<QWidget*>()) {
            if(!w->isVisibleTo(d) || !w->isEnabled() || w->objectName() == QLatin1String("explorerDialogUnderlay")) continue;
            if(w->visibleRegion().isEmpty()) continue;   // scrolled out / clipped away by its scroll area (the long-path crumbs behind the address bar's "..."): nothing is painted
            if(auto* l = qobject_cast<QLabel*>(w)) {
                if(l->text().trimmed().isEmpty() || !l->pixmap().isNull() || l->text().contains(QLatin1Char('<'))) continue;
                ink(rectOf(l), 4.5, QStringLiteral("label \"%1\"").arg(l->text().left(30)));
            } else if(auto* b = qobject_cast<QAbstractButton*>(w)) {
                if(b->text().isEmpty() || qobject_cast<QTabBar*>(b->parentWidget())) continue;
                const bool indicator = qobject_cast<QCheckBox*>(b) || qobject_cast<QRadioButton*>(b);
                ink(rectOf(b, indicator ? QMargins(24, 3, 2, 3) : QMargins(5, 4, 5, 4)), 4.5, QStringLiteral("button \"%1\"").arg(b->text()));
            } else if(auto* tb = qobject_cast<QTabBar*>(w)) {
                for(int i = 0; i < tb->count(); ++i) ink(QRect(tb->mapTo(d, tb->tabRect(i).topLeft()), tb->tabRect(i).size()).adjusted(6, 5, -6, -5), 4.5, QStringLiteral("tab \"%1\"").arg(tb->tabText(i)));
            }
        }
        return problems;
    }

    // closes every dialog and deletes `d` unless it deletes itself on close (it may be gone already: QPointer)
    void dispose(QWidget* d) {
        QPointer<QWidget> guard(d);
        const bool selfDeleting = d->testAttribute(Qt::WA_DeleteOnClose);
        closeAll();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if(guard && !selfDeleting) delete guard.data();
    }
    void setScheme(bool dark) { QApplication::setPalette(appPalette(dark)); QCoreApplication::processEvents(); }
    void closeAll() {
        for(QWidget* w : QApplication::topLevelWidgets()) if(qobject_cast<QDialog*>(w) && w->isVisible()) { if(w->testAttribute(Qt::WA_DeleteOnClose)) w->close(); else w->hide(); }
        QCoreApplication::processEvents();
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(home_.isValid() && work_.isValid());
        QFile f(work_.path() + QStringLiteral("/a.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        shotDir_ = qEnvironmentVariable("DIALOGTHEME_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        for(const char* p : {"EXPLORER_DIALOG", "EXPLORER_FRAMED", "EXPLORER_PROPS", "EXPLORER_MENUEDITOR", "EXPLORER_MSGBOX", "EXPLORER_TRANSFER"}) {
            qputenv(QByteArray(QByteArray(p) + "_CHROME").constData(), "translucent");
            qputenv(QByteArray(QByteArray(p) + "_SHADOW").constData(), "0");
        }
        oldPalette_ = QApplication::palette();
    }
    void cleanup() { closeAll(); QApplication::setPalette(oldPalette_); }

    // ---- the inventory (also prints the AUDIT lines of the document) ----
    void inventory_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void inventory() {
        QFETCH(bool, dark);
        setScheme(dark);
        MainWindow window(Fm::FilePath::fromLocalPath(work_.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        for(const Case& c : cases()) {
            QWidget* d = c.make(&window);
            QVERIFY2(d, qPrintable(c.name));
            QVERIFY2(showAndWait(d), qPrintable(c.name));
            const Probe p = probe(d, c.name, dark);
            qInfo().noquote() << line(p);
            dispose(d);
        }
    }

    // ---- the contract ----
    void everyDialogFollowsTheApp_data() {
        QTest::addColumn<QString>("name"); QTest::addColumn<bool>("dark");
        for(const Case& c : [this] { return cases(); }()) for(bool dark : {false, true}) QTest::newRow(qPrintable(c.name + (dark ? QStringLiteral(" dark") : QStringLiteral(" light")))) << c.name << dark;
    }
    void everyDialogFollowsTheApp() {
        QFETCH(QString, name); QFETCH(bool, dark);
        setScheme(dark);
        MainWindow window(Fm::FilePath::fromLocalPath(work_.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        for(const Case& c : cases()) {
            if(c.name != name) continue;
            QWidget* d = c.make(&window);
            QVERIFY(d);
            QVERIFY(showAndWait(d));
            const Probe p = probe(d, name, dark);
            QVERIFY2(p.followsApp(), qPrintable(line(p)));
            QVERIFY2(p.framed, qPrintable(line(p) + QStringLiteral(" (no ExplorerDialogChrome: window-manager frame / X outside the theme)")));
            QVERIFY2(p.chromeDark == dark, qPrintable(line(p)));
            QVERIFY2(p.corners >= 3, qPrintable(line(p) + QStringLiteral(" (square corners)")));
            const QStringList bad = legibility(d, name);
            QVERIFY2(bad.isEmpty(), qPrintable(bad.join(QLatin1Char('\n'))));
            dispose(d);
        }
    }

    // A theme change while the dialog is open repaints it (palette + style sheet), both directions.
    void aThemeChangeRepaintsOpenDialogs_data() { everyDialogFollowsTheApp_data(); }
    void aThemeChangeRepaintsOpenDialogs() {
        QFETCH(QString, name); QFETCH(bool, dark);
        setScheme(dark);
        MainWindow window(Fm::FilePath::fromLocalPath(work_.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        for(const Case& c : cases()) {
            if(c.name != name) continue;
            QWidget* d = c.make(&window);
            QVERIFY(d && showAndWait(d));
            setScheme(!dark);
            QTest::qWait(120);
            const Probe p = probe(d, name + QStringLiteral("-live"), !dark);
            QVERIFY2(p.followsApp(), qPrintable(line(p)));
            QVERIFY2(p.chromeDark == !dark, qPrintable(line(p)));
            dispose(d);
        }
    }

    // The GTK3 platform theme swaps the order of the buttons: the app lays them out the Windows way on its own.
    void buttonOrderIsWindowsWhateverThePlatformThemeSays_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void buttonOrderIsWindowsWhateverThePlatformThemeSays() {
        QFETCH(bool, dark);
        setScheme(dark);
        // the platform theme answers GNOME's order; the app's own style (ProxyStyle) is what decides
        QApplication::setStyle(new ProxyStyle(new GnomeButtonStyle(QStringLiteral("fusion"))));
        const auto restore = qScopeGuard([&] { QApplication::setStyle(new ProxyStyle()); });
        MainWindow window(Fm::FilePath::fromLocalPath(work_.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        for(const QString& name : {QStringLiteral("preferences"), QStringLiteral("folderoptions"), QStringLiteral("connect"), QStringLiteral("launcher")}) {
            for(const Case& c : cases()) {
                if(c.name != name) continue;
                QWidget* d = c.make(&window);
                QVERIFY(d && showAndWait(d));
                const QString order = buttonOrder(d);
                QStringList parts = order.split(QLatin1Char('/'));
                if(d->findChild<QPushButton*>(QStringLiteral("resetEverything")))   // at the other end of the footer, not one of the group
                    QCOMPARE(parts.takeFirst(), QStringLiteral("Redefinir tudo…"));
                QVERIFY2(parts.size() >= 2 && parts.first() == QStringLiteral("OK") && parts.at(1) == QStringLiteral("Cancelar") &&
                         (parts.size() < 3 || parts.at(2) == QStringLiteral("Aplicar") || parts.at(2) == QStringLiteral("Help")), qPrintable(name + QStringLiteral(": ") + order));
                dispose(d);
            }
        }
    }

    // The sub-windows that only exist while a modal runs: "Permissões para ..." (Properties > Editar...) and the "Abrir com" chooser.
    void subWindowsFollowTheApp_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void subWindowsFollowTheApp() {
        QFETCH(bool, dark);
        setScheme(dark);
        Fm::FileInfoList list;
        list.push_back(infoFor(work_.path() + QStringLiteral("/a.txt")));
        QDialog* props = showExplorerProperties(list, nullptr);
        QVERIFY(props && showAndWait(props));
        auto* edit = props->findChild<QPushButton*>(QStringLiteral("propsEditPermissions"));
        QVERIFY(edit && edit->isEnabled());
        Probe seen;
        bool opened = false;
        QTimer poll;
        poll.setInterval(20);
        connect(&poll, &QTimer::timeout, this, [&] {
            QWidget* m = QApplication::activeModalWidget();
            if(!m || !m->isVisible() || m == props) return;
            poll.stop();
            QTest::qWait(60);
            opened = true;
            seen = probe(m, QStringLiteral("permissions"), dark);
            if(auto* d = qobject_cast<QDialog*>(m)) d->reject();
        });
        poll.start();
        edit->click();
        QVERIFY2(opened, "Permissões did not open");
        QVERIFY2(seen.followsApp() || (!dark && luminance(seen.body) > 0.5), qPrintable(line(seen)));
        QVERIFY2(seen.framed && seen.chromeDark == dark && seen.corners >= 3, qPrintable(line(seen)));
        qInfo().noquote() << line(seen);
        props->close();

        ExplorerAppChooser chooser(nullptr, QStringLiteral("Selecione um aplicativo"), ExplorerAppChooser::Mode::AlwaysOrOnce, ExplorerDialogTheme::paletteIsDark());
        chooser.setApps({{QStringLiteral("Editor de texto"), QIcon(), QString()}, {QStringLiteral("Visualizador"), QIcon(), QString()}});
        QVERIFY(showAndWait(&chooser));
        const Probe c = probe(&chooser, QStringLiteral("chooser"), dark);
        qInfo().noquote() << line(c);
        QVERIFY2(c.followsApp() && c.chromeDark == dark && c.corners >= 3, qPrintable(line(c)));
    }

    // The drop-down list of a combo box is the dialog's own Fluent popup, not the platform's classic one: filled with the scheme, legible, and the highlighted row is not the
    // classic solid blue.
    void comboPopupsFollowTheApp_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void comboPopupsFollowTheApp() {
        QFETCH(bool, dark);
        setScheme(dark);
        MainWindow window(Fm::FilePath::fromLocalPath(work_.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        int popups = 0;
        for(const QString& name : {QStringLiteral("preferences"), QStringLiteral("folderoptions"), QStringLiteral("connect")}) {
            for(const Case& c : cases()) {
                if(c.name != name) continue;
                QWidget* d = c.make(&window);
                QVERIFY(d && showAndWait(d));
                QComboBox* combo = nullptr;
                for(auto* cb : d->findChildren<QComboBox*>()) if(cb->isVisibleTo(d) && cb->isEnabled() && !cb->isEditable() && cb->count() > 1) { combo = cb; break; }
                if(combo) {
                    combo->showPopup();
                    QTest::qWait(120);
                    QWidget* popup = combo->view()->window();
                    QVERIFY(popup && popup->isVisible());
                    const QPixmap pm = popup->grab();
                    if(!shotDir_.isEmpty()) pm.save(QStringLiteral("%1/combopopup-%2-%3-dpr%4.png").arg(shotDir_, name, dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dprNow()));
                    const QColor body = bodyOf(pm.toImage().convertToFormat(QImage::Format_ARGB32));
                    QVERIFY2(dark ? luminance(body) < 0.12 : luminance(body) > 0.5, qPrintable(name + QStringLiteral(" popup body ") + body.name()));
                    const QStringList bad = legibility(popup, name + QStringLiteral(" popup"));
                    QVERIFY2(bad.isEmpty(), qPrintable(bad.join(QLatin1Char('\n'))));
                    combo->hidePopup();
                    ++popups;
                }
                dispose(d);
            }
        }
        QVERIFY2(popups >= 2, "the sweep did not find the combo boxes");
    }

    // Keyboard focus is visible on every kind of control of the dressed dialogs: the pixels of the widget change when it takes the focus.
    void keyboardFocusIsVisible_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void keyboardFocusIsVisible() {
        QFETCH(bool, dark);
        setScheme(dark);
        MainWindow window(Fm::FilePath::fromLocalPath(work_.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QSet<QString> kinds;
        QStringList blind;
        for(const QString& name : {QStringLiteral("folderoptions"), QStringLiteral("connect"), QStringLiteral("launcher")}) {
            for(const Case& c : cases()) {
                if(c.name != name) continue;
                QWidget* d = c.make(&window);
                QVERIFY(d && showAndWait(d));
                d->activateWindow();
                QTest::qWait(30);
                QList<QWidget*> targets;
                for(auto* w : d->findChildren<QWidget*>()) {
                    if(!w->isVisibleTo(d) || !w->isEnabled() || w->focusPolicy() == Qt::NoFocus) continue;
                    if(qobject_cast<QCheckBox*>(w) || qobject_cast<QRadioButton*>(w) || qobject_cast<QPushButton*>(w) || qobject_cast<QComboBox*>(w) ||
                       qobject_cast<QTabBar*>(w) || (qobject_cast<QLineEdit*>(w) && !w->parentWidget()->inherits("QComboBox") && !w->parentWidget()->inherits("QAbstractSpinBox")))
                        targets << w;
                }
                for(QWidget* w : targets) {
                    const QString kind = QString::fromLatin1(w->metaObject()->className());
                    if(kinds.contains(kind)) continue;
                    QWidget* other = targets.first() != w ? targets.first() : targets.last();
                    other->setFocus(Qt::TabFocusReason);
                    QTest::qWait(30);
                    const QImage before = w->grab().toImage();
                    w->setFocus(Qt::TabFocusReason);
                    QTest::qWait(30);
                    const QImage after = w->grab().toImage();
                    kinds << kind;
                    if(before == after) blind << QStringLiteral("%1 \"%2\" in %3 (%4)").arg(kind, w->objectName(), name, dark ? QStringLiteral("dark") : QStringLiteral("light"));
                }
                dispose(d);
            }
        }
        QVERIFY2(kinds.size() >= 5, qPrintable(QStringList(kinds.values()).join(QLatin1Char(','))));
        QVERIFY2(blind.isEmpty(), qPrintable(QStringLiteral("no visible focus on: ") + blind.join(QStringLiteral("; "))));
    }

    // Text fit (DPR x font scale, see CMake): no text of any dialog of the sweep is clipped, squeezed or overlapping, light and dark.
    void textFitMatrix() {
        QStringList problems;
        for(bool dark : {true, false}) {
            setScheme(dark);
            MainWindow window(Fm::FilePath::fromLocalPath(work_.path().toUtf8().constData()));
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            for(const Case& c : cases()) {
                QWidget* d = c.make(&window);
                const QString tag = QStringLiteral("%1 %2").arg(c.name, dark ? QStringLiteral("dark") : QStringLiteral("light"));
                if(!d || !showAndWait(d)) { problems << tag + QStringLiteral(" not exposed"); continue; }
                if(c.name == QLatin1String("folderoptions")) {   // every page of Folder Options, not just the first
                    auto* tabs = d->findChild<QTabWidget*>();
                    for(int i = 0; tabs && i < tabs->count(); ++i) {
                        tabs->setCurrentIndex(i);
                        QTest::qWait(30);
                        TextFit::Audit a(tag + QStringLiteral(" tab %1").arg(i));
                        a.run(d);
                        for(const auto& issue : a.issues()) problems << issue.str();
                    }
                } else {
                    TextFit::Audit a(tag);
                    a.run(d);
                    for(const auto& issue : a.issues()) problems << issue.str();
                }
                dispose(d);
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("dialogtheme-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    DialogThemeTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_dialogtheme.moc"
