// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Tema de ícones: Fluent (padrão) | Windows": the disclaimer popup, the download flow, the live switch in every open window, the two settings
// pages, the settings key (old keys never start a download) and the start-up fallback. Real Application / MainWindow / pages / popup,
// driven like a user; the network is a loopback server with SYNTHETIC icons (no Windows icon anywhere).
#include "application.h"
#include "exploreraddressicon.h"
#include "explorericontheme.h"
#include "explorerappicons.h"
#include "explorerfileprompts.h"
#include "explorerrenameprompts.h"
#include "explorerhomepage.h"
#include "explorerhomesource.h"
#include "explorericonframe.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include "explorermessagebox.h"
#include "explorerwindowsicons.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "explorerresetdefaults.h"
#include "synthetic_windows_set.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QToolButton>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QMimeDatabase>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QTest>
#include <QTimer>
#include <QTranslator>
#include <cmath>
#include <functional>
#include <memory>

using namespace PCManFM;

static Application* g_app = nullptr;

namespace {
QPalette palette(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Button, dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd));
    p.setColor(QPalette::ButtonText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
double luminance(const QColor& c) {
    const auto lin = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}
double contrast(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}
bool near(const QColor& a, const QColor& b, int tol = 6) { return qAbs(a.red() - b.red()) <= tol && qAbs(a.green() - b.green()) <= tol && qAbs(a.blue() - b.blue()) <= tol; }
int countNear(const QImage& image, const QColor& c) {
    int n = 0;
    for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) if(near(image.pixelColor(x, y), c, 8)) ++n;
    return n;
}

// ---- w16: the three layers of the Windows theme ------------------------------------------------------------------------------------------
// Independent references (not the engine's own path logic): the redrawn art is read straight from the compiled resource tree, Fluent from its own.
QString fromNames(const QString& names, const QString& role) {   // role -> "<context>/<canonical name>" in a generated names.json
    QFile f(names);
    if(!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object().value(role).toString();
}
QImage redrawnReference(const QString& role, bool dark, int side, bool framed = true) {
    const QString file = fromNames(QStringLiteral(":/icons/redrawn-names.json"), role);
    if(file.isEmpty()) return {};
    const QString theme = QStringLiteral(":/icons/") + (dark ? QStringLiteral("win11-redrawn-dark") : QStringLiteral("win11-redrawn")) + QLatin1Char('/');
    const QString sized = theme + QString::number(side) + QLatin1Char('x') + QString::number(side) + QLatin1Char('/') + file + QStringLiteral(".svg");
    // A small page is framed from the drawing made by hand for 32 px (the text document up to 48 px, and from its 16 px one below 24).
    const bool textPage = file == QLatin1String("mimetypes/text-document");
    const bool handDrawn = framed && IconFrame::categoryOf(role) == IconFrame::Category::Sheet && side > 16 && side <= (textPage ? 48 : 32);
    return IconFrame::normalize([&](int px) {   // the engine frames the file / folder / drive roles (docs/fidelity/icon-sizing.md): so does the reference (unless `framed` is false: a plain Qt theme lookup)
        const int art = handDrawn ? (textPage && side < 24 ? 16 : 32) : px;
        const QString sizedPx = theme + QString::number(art) + QLatin1Char('x') + QString::number(art) + QLatin1Char('/') + file + QStringLiteral(".svg");
        return QIcon(QFile::exists(sizedPx) ? sizedPx : theme + QStringLiteral("scalable/") + file + QStringLiteral(".svg")).pixmap(px, px).toImage();
    }, framed ? IconFrame::categoryOf(role) : IconFrame::Category::None, side);
}
QImage fluentReference(const QString& role, bool dark, int side) {
    const QString file = fromNames(QStringLiteral(":/icons/names.json"), role);
    if(file.isEmpty()) return {};
    const QIcon art(QStringLiteral(":/icons/") + (dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent")) + QStringLiteral("/scalable/") + file + QStringLiteral(".svg"));
    return IconFrame::normalize([&](int px) { return art.pixmap(px, px).toImage(); }, IconFrame::categoryOf(role), side);
}
QImage drawn(const QString& role, int side = 32) { return ExplorerIcons::icon(role).pixmap(side, side).toImage(); }
bool hasInk(const QImage& image) {
    for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) if(qAlpha(image.pixel(x, y)) > 128) return true;
    return false;
}
// The ruled lines of a page: how many times the middle column of the drawing goes from paper to a clearly darker line and back.
int textLines(const QImage& picture) {
    const QImage image = picture.convertToFormat(QImage::Format_ARGB32);
    const QRect ink = IconFrame::inkRect(image, 128);
    int lines = 0;
    bool dark = false;
    for(int y = ink.top() + 2; y <= ink.bottom() - 2; ++y) {   // inside the outline
        const int grey = qGray(image.pixel(ink.center().x() - 1, y));
        if(!dark && grey < 200) { dark = true; ++lines; }
        else if(dark && grey > 215) dark = false;
    }
    return lines;
}
class OneListHome : public ExplorerHomeSource {
public:
    using ExplorerHomeSource::ExplorerHomeSource;
    ExplorerHomeSnapshot snap;
    ExplorerHomeSnapshot snapshot() const override { return snap; }
    void refresh() override { Q_EMIT changed(); }
};
// Roles by the layer the Windows theme must answer them from (docs/fidelity/icon-themes.md, table "papel -> fonte").
const QStringList kHaydenRoles = {QStringLiteral("folder"), QStringLiteral("trash"), QStringLiteral("drive"), QStringLiteral("pictures"), QStringLiteral("computer"), QStringLiteral("archive"), QStringLiteral("image"), QStringLiteral("recycle-bin-full")};
// Not in the Hayden table but redrawn: command bar, navigation, tree, file types, window and dialogs.
const QStringList kRedrawnRoles = {QStringLiteral("cut"), QStringLiteral("copy"), QStringLiteral("paste"), QStringLiteral("delete"), QStringLiteral("rename"), QStringLiteral("back"), QStringLiteral("chevron-right"),
                                   QStringLiteral("search"), QStringLiteral("pdf"), QStringLiteral("code"), QStringLiteral("spreadsheet"), QStringLiteral("document-word"), QStringLiteral("home"), QStringLiteral("expand"),
                                   QStringLiteral("minimize"), QStringLiteral("close"), QStringLiteral("panel-details"), QStringLiteral("view-details"), QStringLiteral("checkbox-checked"), QStringLiteral("terminal")};
// Neither Hayden nor redrawn (the redrawn mapping has no file for them: they stay the Fluent glyph).
const QStringList kFluentRoles = {QStringLiteral("usb"), QStringLiteral("filter"), QStringLiteral("link"), QStringLiteral("open"), QStringLiteral("new-folder")};
QColor windowsFolderColour() { return SyntheticWindows::colorFor(QStringLiteral("Icons/folders/folder.ico")); }
}   // namespace

class WindowsThemeTest : public QObject {
    Q_OBJECT
    struct Handlers {
        std::function<void(ExplorerMessageBox*)> popup;
        std::function<void(QDialog*)> progress;
        std::function<void(ExplorerMessageBox*)> error;
    };
    bool hung_ = false;
    struct Seen { int popups = 0, progress = 0, errors = 0; QString errorText, popupTitle; };

    // Runs ExplorerIconTheme::requestWindows(parent) with a poller that plays the user (nothing is clicked unless a handler does it).
    bool request(QWidget* parent, const Handlers& h, Seen* seen) {
        QTimer poll;
        poll.setInterval(15);
        QPointer<QWidget> last;
        QElapsedTimer watchdog;
        watchdog.start();
        connect(&poll, &QTimer::timeout, &poll, [&] {
            QWidget* modal = QApplication::activeModalWidget();
            if(modal && watchdog.elapsed() > 12000) { hung_ = true; modal->close(); if(auto* d = qobject_cast<QDialog*>(modal)) d->reject(); return; }
            if(!modal || !modal->isVisible() || modal == last.data()) return;
            if(auto* box = qobject_cast<ExplorerMessageBox*>(modal)) {
                if(box->objectName() == QLatin1String("windowsIconsDisclaimer")) {
                    last = modal; ++seen->popups; seen->popupTitle = box->spec().title;
                    if(h.popup) h.popup(box); else QTest::mouseClick(box->button(ExplorerIconTheme::kBoxCancel), Qt::LeftButton);
                } else {
                    last = modal; ++seen->errors; seen->errorText = box->spec().text;
                    if(h.error) h.error(box); else box->close();
                }
            } else if(modal->objectName() == QLatin1String("windowsIconsDownload")) {
                last = modal; ++seen->progress;
                if(h.progress) h.progress(static_cast<QDialog*>(modal));
            }
        });
        poll.start();
        const bool result = ExplorerIconTheme::requestWindows(parent);
        if(hung_) { hung_ = false; QTest::qFail("a modal window stayed open for 12 s", __FILE__, __LINE__); }
        return result;
    }
    static void clickDownload(ExplorerMessageBox* box) { QTest::mouseClick(box->button(ExplorerIconTheme::kBoxDownload), Qt::LeftButton); }

    void resetToFluent() {
        g_app->setPreferDownloadedIcons(false);
        g_app->setWindowsIconTheme(false);
        WindowsIcons::removeCache();
        QApplication::setPalette(palette(false));
    }

private Q_SLOTS:
    void initTestCase() { qunsetenv("EXPLORER_ICON_SET"); }
    void init() {
        served_ = std::make_unique<SyntheticWindows::Served>();
        QVERIFY(served_->ok());
        QApplication::setPalette(palette(false));
        QFile::remove(g_app->settings().profileDir(QStringLiteral("w15-ui")) + QStringLiteral("/settings.conf"));
        g_app->settings().load(QStringLiteral("w15-ui"));
        g_app->setWindowsIconTheme(false);
        g_app->setPreferDownloadedIcons(false);
    }
    void cleanup() {
        resetToFluent();
        served_.reset();
        for(QWidget* w : QApplication::topLevelWidgets())
            if(qobject_cast<PreferencesDialog*>(w)) delete w;
    }

    // ---- the popup -------------------------------------------------------------------------------------------------------------------
    void theDisclaimerSaysWhatTheUserMustKnowInPortuguese() {
        QScopedPointer<ExplorerMessageBox> box(ExplorerIconTheme::createDisclaimer(nullptr));
        box->ensureBuilt();
        QCOMPARE(box->spec().title, QStringLiteral("Usar ícones do Windows"));
        const QString all = box->spec().text + QLatin1Char('\n') + box->spec().informativeText;
        for(const char* phrase : {"propriedade da Microsoft", "NÃO fazem parte deste software", "não são distribuídos por ele", "baixados agora da internet",
                                  "repositório de terceiros", "HaydenReeve/WindowsIcons", "não declara licença", "não tem relação com este projeto nem com a Microsoft",
                                  "por sua conta e risco", "uso pessoal", "termos da Microsoft", "lei do seu país", "Nada sobre você é enviado", "voltar ao tema Fluent", "apagar os ícones baixados"})
            QVERIFY2(all.contains(QString::fromUtf8(phrase)), phrase);
        QVERIFY2(all.contains(WindowsIcons::manifest().commit.left(7)), "the pinned commit is named");
        QCOMPARE(box->spec().buttons.size(), 2);
        QStringList texts;
        for(const auto& b : box->spec().buttons) texts << b.text;
        QVERIFY(texts.contains(QStringLiteral("&Baixar e usar")));
        QVERIFY(texts.contains(QStringLiteral("Cancelar")));
    }
    void theDisclaimerIsInEnglishToo() {
        QTranslator tr;
        QVERIFY2(tr.load(QStringLiteral("pcmanfm-qt_en"), QStringLiteral(EXPLORER_QM_DIR)), "run the translations build first");
        QVERIFY(QCoreApplication::installTranslator(&tr));
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&tr); });
        QScopedPointer<ExplorerMessageBox> box(ExplorerIconTheme::createDisclaimer(nullptr));
        box->ensureBuilt();
        QCOMPARE(box->spec().title, QStringLiteral("Use Windows icons"));
        const QString all = box->spec().text + QLatin1Char('\n') + box->spec().informativeText;
        for(const char* phrase : {"property of Microsoft", "NOT part of this software", "not distributed by it", "downloaded now from the internet", "third-party repository",
                                  "HaydenReeve/WindowsIcons", "declares no license", "not affiliated with this project or with Microsoft", "at your own risk",
                                  "personal use", "Microsoft's terms", "law of your country", "Nothing about you is sent", "back to the Fluent theme", "delete the downloaded icons"})
            QVERIFY2(all.contains(QString::fromUtf8(phrase)), phrase);
        QStringList texts;
        for(const auto& b : box->spec().buttons) texts << b.text;
        QVERIFY2(texts.contains(QStringLiteral("&Download and use")) && texts.contains(QStringLiteral("Cancel")), qPrintable(texts.join(QLatin1Char('|'))));
        for(const char* accent : {"ç", "ã", "õ", "é", "ê", "ó", "í", "á"}) QVERIFY2(!all.contains(QString::fromUtf8(accent)), "Portuguese text left in the English box");
    }
    void cancelIsTheDefaultAndEscCancels() {
        Seen seen;
        QElapsedTimer clock;
        const bool applied = request(nullptr, {[&](ExplorerMessageBox* box) {
            QCOMPARE(box->spec().defaultId, ExplorerIconTheme::kBoxCancel);
            QCOMPARE(box->spec().escapeId, ExplorerIconTheme::kBoxCancel);
            auto* def = box->panel()->defaultButton();
            QVERIFY(def);
            QCOMPARE(box->panel()->idOf(def), ExplorerIconTheme::kBoxCancel);
            QVERIFY(def->hasFocus() || box->focusWidget() == def);
            QTest::qWait(450);                                   // the shield is over: Esc and Enter are real
            QTest::keyClick(box->focusWidget() ? box->focusWidget() : box, Qt::Key_Escape);
        }, {}, {}}, &seen);
        QVERIFY(!applied);
        QCOMPARE(seen.popups, 1);
        QCOMPARE(seen.progress, 0);
        QVERIFY(!ExplorerIcons::windowsSetActive());
    }
    void enterOnTheDefaultNeverDownloads() {
        Seen seen;
        QVERIFY(!request(nullptr, {[&](ExplorerMessageBox* box) { QTest::qWait(450); QTest::keyClick(box->focusWidget() ? box->focusWidget() : box, Qt::Key_Return); }, {}, {}}, &seen));
        QCOMPARE(seen.progress, 0);
        QVERIFY(served_->server.requests.isEmpty());
        QVERIFY(!ExplorerIcons::windowsSetActive());
    }
    void theCloseButtonAndAltF4CancelToo() {
        Seen seen;
        QVERIFY(!request(nullptr, {[&](ExplorerMessageBox* box) { QTest::qWait(450); box->close(); }, {}, {}}, &seen));   // the X / Alt+F4 reach closeEvent
        QCOMPARE(seen.progress, 0);
        QVERIFY(served_->server.requests.isEmpty());
        QVERIFY(!ExplorerIcons::windowsSetActive());
    }
    void anEnterInTheFirst400MillisecondsIsSwallowed() {
        Seen seen;
        bool stillOpen = false;
        QVERIFY(!request(nullptr, {[&](ExplorerMessageBox* box) {
            // Tab to "Baixar e usar" would be too slow; put the focus there directly, then Enter at once: the shield must eat it
            box->button(ExplorerIconTheme::kBoxDownload)->setFocus();
            QTest::keyClick(box->focusWidget() ? box->focusWidget() : box, Qt::Key_Return);
            QTest::keyClick(box->button(ExplorerIconTheme::kBoxDownload), Qt::Key_Space);
            QTest::qWait(60);
            stillOpen = box->isVisible();
            QTest::qWait(420);
            QTest::keyClick(box->focusWidget() ? box->focusWidget() : box, Qt::Key_Escape);
        }, {}, {}}, &seen));
        QVERIFY2(stillOpen, "Enter / Space within 400 ms must not press a button");
        QCOMPARE(seen.progress, 0);
        QVERIFY(served_->server.requests.isEmpty());
    }
    void theButtonsAreTheClickTargetsAndDownloadWorksByKeyAfterTheShield() {
        Seen seen;
        QVERIFY(request(nullptr, {[&](ExplorerMessageBox* box) {
            QTest::qWait(450);
            box->button(ExplorerIconTheme::kBoxDownload)->setFocus();
            QTest::keyClick(box->focusWidget() ? box->focusWidget() : box, Qt::Key_Return);     // Enter presses the FOCUSED button only
        }, {}, {}}, &seen));
        QVERIFY(ExplorerIcons::windowsSetActive());
    }
    void thePopupIsAlwaysShownWhenSwitchingFromFluentEvenWithAValidCache() {
        Seen first;
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, &first));
        QCOMPARE(first.popups, 1);
        QVERIFY(ExplorerIconTheme::windowsActive());
        const int requests = served_->server.requests.size();
        QVERIFY(requests > 0);
        ExplorerIconTheme::useFluent();                                              // back to Fluent, the files stay
        QVERIFY(!ExplorerIconTheme::windowsActive());
        QVERIFY(ExplorerIconTheme::hasDownloaded());
        Seen second;
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, &second));
        QCOMPARE(second.popups, 1);                                                  // asked again ...
        QCOMPARE(second.progress, 0);                                                // ... but nothing is downloaded again
        QCOMPARE(served_->server.requests.size(), requests);
        QVERIFY(ExplorerIconTheme::windowsActive());
        Seen third;                                                                   // already Windows: no popup
        QVERIFY(request(nullptr, {}, &third));
        QCOMPARE(third.popups, 0);
    }

    // ---- the flow ----------------------------------------------------------------------------------------------------------------------
    void cancellingThePopupKeepsFluentAndTouchesNothing() {
        Seen seen;
        QVERIFY(!request(nullptr, {}, &seen));
        QCOMPARE(seen.popups, 1);
        QCOMPARE(seen.popupTitle, QStringLiteral("Usar ícones do Windows"));
        QVERIFY(served_->server.requests.isEmpty());
        QVERIFY(!ExplorerIconTheme::hasDownloaded());
        QVERIFY(!g_app->settings().windowsIconTheme());
        QCOMPARE(ExplorerIcons::iconSetName(), QStringLiteral("fluent"));
    }
    void acceptingDownloadsAppliesSavesAndAnnounces() {
        QSignalSpy changed(ExplorerIconTheme::instance(), &ExplorerIconTheme::changed);
        Seen seen;
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, &seen));
        QCOMPARE(seen.errors, 0);
        QVERIFY(ExplorerIcons::windowsSetActive());
        QVERIFY(g_app->settings().windowsIconTheme());
        QVERIFY(changed.count() >= 1);
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Valid);
        QSettings conf(g_app->settings().profileDir(QStringLiteral("w15-ui")) + QStringLiteral("/settings.conf"), QSettings::IniFormat);
        QCOMPARE(conf.value(QStringLiteral("Appearance/IconTheme")).toString(), QStringLiteral("windows"));
        QVERIFY(!conf.contains(QStringLiteral("Appearance/IconSet")));
        QCOMPARE(served_->server.requests.size(), served_->manifest.files.size());   // exactly the subset, nothing else
    }
    void everyOpenWindowFollowsLive() {
        QTemporaryDir root; QVERIFY(root.isValid());
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral("Documentos")));
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral("Imagens")));
        MainWindow one(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
        MainWindow two(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
        for(MainWindow* w : {&one, &two}) { w->show(); QVERIFY(QTest::qWaitForWindowExposed(w)); }
        const auto folders = [&](MainWindow& w) {
            auto* view = w.currentPage()->folderView();
            for(int i = 0; i < 100 && view->model()->rowCount() < 2; ++i) QTest::qWait(50);
            QTest::qWait(200);
            return countNear(view->childView()->viewport()->grab().toImage(), windowsFolderColour());
        };
        QCOMPARE(folders(one), 0);
        QCOMPARE(folders(two), 0);
        g_app->setPreferDownloadedIcons(true);   // the colour of the downloaded folder is what tells the switch on screen
        QVERIFY(request(&one, {clickDownload, {}, {}}, new Seen));
        QTRY_VERIFY2(folders(one) > 40, "the open window did not redraw its folders with the Windows icon");
        QTRY_VERIFY(folders(two) > 40);
        // w62: the window icon is the application's own (packaging/icons/explorerqt.svg), not the folder of the icon theme: it never turns into the Windows folder
        QVERIFY(!near(one.windowIcon().pixmap(32, 32).toImage().pixelColor(16, 16), windowsFolderColour()));
        ExplorerIconTheme::useFluent();
        QTRY_COMPARE(folders(one), 0);
        QTRY_COMPARE(folders(two), 0);
        QVERIFY(!near(one.windowIcon().pixmap(32, 32).toImage().pixelColor(16, 16), windowsFolderColour()));
    }
    void aFailedDownloadShowsAClearBoxAndFallsBackToFluent() {
        const QString victim = QStringLiteral("Icons/files/generic.ico");
        served_->files[victim] = SyntheticWindows::makeIco(QColor(5, 6, 7), {16, 32, 48, 256});   // valid ICO, not the pinned hash
        Seen seen;
        QVERIFY(!request(nullptr, {clickDownload, {}, {}}, &seen));
        QCOMPARE(seen.errors, 1);
        QVERIFY2(seen.errorText.contains(QStringLiteral("generic.ico")) && seen.errorText.contains(QStringLiteral("sha256")), qPrintable(seen.errorText));
        QVERIFY(seen.errorText.contains(QStringLiteral("Fluent")));
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(!g_app->settings().windowsIconTheme());
        QVERIFY(!ExplorerIconTheme::hasDownloaded());                                  // the partial files were deleted
    }
    void offlineSaysSoAndKeepsFluent() {
        served_->server.close();
        Seen seen;
        QVERIFY(!request(nullptr, {clickDownload, {}, {}}, &seen));
        QCOMPARE(seen.errors, 1);
        QVERIFY2(seen.errorText.contains(QStringLiteral("internet")), qPrintable(seen.errorText));
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(!ExplorerIconTheme::hasDownloaded());
    }
    void cancellingTheProgressWindowKeepsFluentWithoutAnError() {
        const auto original = served_->server.handler;
        served_->server.handler = [original](const QString& path) { FakeReply r = original(path); if(path.endsWith(QStringLiteral("folder.ico"))) r.mode = FakeReply::Stall; return r; };
        ExplorerIconTheme::setTimeoutsForTesting(20000, 60000);
        const auto restore = qScopeGuard([] { ExplorerIconTheme::setTimeoutsForTesting(30000, 180000); });
        Seen seen;
        QVERIFY(!request(nullptr, {clickDownload, [](QDialog* dialog) {
            auto* cancel = dialog->findChild<QPushButton*>(QStringLiteral("windowsIconsCancel"));
            QVERIFY(cancel);
            auto* bar = dialog->findChild<QWidget*>(QStringLiteral("windowsIconsProgress"));
            QVERIFY(bar);
            QTest::qWait(150);
            QTest::mouseClick(cancel, Qt::LeftButton);
        }, {}}, &seen));
        QCOMPARE(seen.progress, 1);
        QCOMPARE(seen.errors, 0);
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(!ExplorerIconTheme::hasDownloaded());
    }
    void removeDownloadedGoesBackToFluentAndDeletesTheCache() {
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        QVERIFY(ExplorerIconTheme::hasDownloaded());
        QSignalSpy changed(ExplorerIconTheme::instance(), &ExplorerIconTheme::changed);
        QVERIFY(ExplorerIconTheme::removeDownloaded());
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(!g_app->settings().windowsIconTheme());
        QVERIFY(!QFileInfo::exists(WindowsIcons::cacheRoot()));
        QVERIFY(changed.count() >= 1);
    }

    // ---- the settings key ----------------------------------------------------------------------------------------------------------------
    void theKeyDefaultsToFluentAndOldOrUnknownValuesNeverSelectWindows_data() {
        QTest::addColumn<QString>("line");
        QTest::addColumn<bool>("windows");
        QTest::newRow("absent") << QString() << false;
        QTest::newRow("old clean key") << QStringLiteral("IconSet=clean") << false;
        QTest::newRow("old fluent key") << QStringLiteral("IconSet=fluent") << false;
        QTest::newRow("windows") << QStringLiteral("IconTheme=windows") << true;
        QTest::newRow("Windows (case)") << QStringLiteral("IconTheme=Windows") << true;
        QTest::newRow("fluent") << QStringLiteral("IconTheme=fluent") << false;
        QTest::newRow("unknown") << QStringLiteral("IconTheme=clean") << false;
        QTest::newRow("empty") << QStringLiteral("IconTheme=") << false;
        QTest::newRow("both, old says clean") << QStringLiteral("IconSet=clean\nIconTheme=fluent") << false;
    }
    void theKeyDefaultsToFluentAndOldOrUnknownValuesNeverSelectWindows() {
        QFETCH(QString, line);
        QFETCH(bool, windows);
        const QString dir = g_app->settings().profileDir(QStringLiteral("w15-ui"));
        QVERIFY(QDir().mkpath(dir));
        QFile f(dir + QStringLiteral("/settings.conf"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(("[Appearance]\n" + line.toUtf8() + "\n"));
        f.close();
        g_app->settings().load(QStringLiteral("w15-ui"));
        QCOMPARE(g_app->settings().windowsIconTheme(), windows);
        QVERIFY(g_app->settings().save());
        QSettings conf(f.fileName(), QSettings::IniFormat);
        QCOMPARE(conf.value(QStringLiteral("Appearance/IconTheme")).toString(), windows ? QStringLiteral("windows") : QStringLiteral("fluent"));
        QVERIFY2(!conf.contains(QStringLiteral("Appearance/IconSet")), "the old key of the removed theme is dropped");
        QVERIFY(served_->server.requests.isEmpty());                       // reading a setting can never reach the network
    }
    void startingWithWindowsSelectedButNoVerifiedCacheFallsBackAndSaysSo() {
        g_app->settings().setWindowsIconTheme(true);
        QVERIFY(g_app->settings().save());
        QVERIFY(!ExplorerIconTheme::hasDownloaded());
        g_app->applyIconThemeAtStartup();
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(!g_app->settings().windowsIconTheme());
        QVERIFY2(!g_app->takeIconThemeNotice().isEmpty(), "the user must be told why Fluent is back");
        QVERIFY(!ExplorerIcons::hasRedrawnArt(QStringLiteral("cut")));      // no verified cache: pure Fluent, the redraw does not appear alone
        QCOMPARE(drawn(QStringLiteral("cut")), fluentReference(QStringLiteral("cut"), false, 32));
        QVERIFY(served_->server.requests.isEmpty());                       // never a download at start-up
        QSettings conf(g_app->settings().profileDir(QStringLiteral("w15-ui")) + QStringLiteral("/settings.conf"), QSettings::IniFormat);
        QCOMPARE(conf.value(QStringLiteral("Appearance/IconTheme")).toString(), QStringLiteral("fluent"));
    }
    void startingWithAVerifiedCacheAppliesItOffline() {
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        const int requests = served_->server.requests.size();
        served_->server.close();                                            // offline from now on
        g_app->settings().setWindowsIconTheme(true);
        WindowsIcons::unload();
        ExplorerIcons::setWindowsSetPreferred(false);
        ExplorerIcons::installTheme();
        QVERIFY(!ExplorerIcons::windowsSetActive());
        g_app->applyIconThemeAtStartup();
        QVERIFY(ExplorerIcons::windowsSetActive());
        QVERIFY(g_app->takeIconThemeNotice().isEmpty());
        QCOMPARE(served_->server.requests.size(), requests);
    }
    void aCorruptedCacheAtStartDeletesItAndGoesBackToFluent() {
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        const QString victim = WindowsIcons::icoDir() + QLatin1Char('/') + WindowsIcons::icoFileName(QStringLiteral("Icons/folders/folder.ico"));
        QFile f(victim);
        QVERIFY(f.open(QIODevice::ReadWrite));
        f.seek(30); f.write("\x01\x02\x03");
        f.close();
        WindowsIcons::unload();
        ExplorerIcons::setWindowsSetPreferred(false);
        g_app->settings().setWindowsIconTheme(true);
        g_app->applyIconThemeAtStartup();
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(!g_app->settings().windowsIconTheme());
        QVERIFY(!QFileInfo::exists(WindowsIcons::cacheRoot()));
        QVERIFY(!ExplorerIcons::hasRedrawnArt(QStringLiteral("pdf")));      // invalid hash: back to pure Fluent, no half Windows theme
        QCOMPARE(drawn(QStringLiteral("pdf")), fluentReference(QStringLiteral("pdf"), false, 32));
        QVERIFY(!g_app->takeIconThemeNotice().isEmpty());
    }

    // ---- the two settings pages ------------------------------------------------------------------------------------------------------------
    void preferencesShowsAndDrivesTheChoice() {
        PreferencesDialog prefs(QStringLiteral("display"));
        prefs.show();
        QVERIFY(QTest::qWaitForWindowExposed(&prefs));
        auto* combo = prefs.findChild<QComboBox*>(QStringLiteral("iconTheme"));
        auto* remove = prefs.findChild<QPushButton*>(QStringLiteral("iconThemeRemove"));
        auto* note = prefs.findChild<QLabel*>(QStringLiteral("iconThemeNote"));
        QVERIFY(combo && remove && note && combo->isVisible() && remove->isVisible() && note->isVisible());
        QCOMPARE(combo->count(), 2);
        QCOMPARE(combo->itemText(0), QStringLiteral("Fluent (padrão)"));
        QCOMPARE(combo->itemText(1), QStringLiteral("Windows"));
        QCOMPARE(combo->currentIndex(), 0);                                           // Fluent by default
        QCOMPARE(note->text(), QStringLiteral("Os ícones do Windows são baixados após sua confirmação."));
        QVERIFY(!remove->toolTip().isEmpty());
        QVERIFY(!remove->isEnabled());                                                // nothing downloaded yet
        const auto answer = [](int which, int* count) {   // the popup, answered with a click
            auto* timer = new QTimer(qApp);
            timer->setInterval(15);
            connect(timer, &QTimer::timeout, timer, [which, count] {
                auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget());
                if(box && box->isVisible() && box->objectName() == QLatin1String("windowsIconsDisclaimer")) { ++*count; QTest::mouseClick(box->button(which), Qt::LeftButton); }
            });
            timer->start();
            return timer;
        };
        // picking Windows opens the popup; Cancel puts the combo back on Fluent
        int popups = 0;
        QTimer* cancel = answer(ExplorerIconTheme::kBoxCancel, &popups);
        QTimer::singleShot(0, [&] { combo->setCurrentIndex(1); Q_EMIT combo->activated(1); });
        QTRY_COMPARE_WITH_TIMEOUT(popups, 1, 5000);
        QTRY_COMPARE(combo->currentIndex(), 0);
        QVERIFY(!ExplorerIcons::windowsSetActive());
        delete cancel;
        // accepting downloads and applies; the remove button lights up
        int accepted = 0;
        QTimer* download = answer(ExplorerIconTheme::kBoxDownload, &accepted);
        QTimer::singleShot(0, [&] { combo->setCurrentIndex(1); Q_EMIT combo->activated(1); });
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerIcons::windowsSetActive(), 15000);
        delete download;
        QCOMPARE(combo->currentIndex(), 1);
        QVERIFY(remove->isEnabled());
        // Remover: back to Fluent, cache gone
        QTest::mouseClick(remove, Qt::LeftButton);
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QCOMPARE(combo->currentIndex(), 0);
        QVERIFY(!remove->isEnabled());
        QVERIFY(!QFileInfo::exists(WindowsIcons::cacheRoot()));
    }
    void theIconThemeComboIsLegibleInBothSchemes_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void theIconThemeComboIsLegibleInBothSchemes() {
        QFETCH(bool, dark);
        QApplication::setPalette(palette(dark));
        PreferencesDialog prefs(QStringLiteral("display"));
        prefs.show();
        QVERIFY(QTest::qWaitForWindowExposed(&prefs));
        QTest::qWait(150);
        auto* combo = prefs.findChild<QComboBox*>(QStringLiteral("iconTheme"));
        QVERIFY(combo);
        const QImage shot = combo->grab().toImage();
        QHash<QRgb, int> histogram;
        for(int y = 3; y < shot.height() - 3; ++y) for(int x = 3; x < shot.width() - 24; ++x) ++histogram[shot.pixel(x, y)];
        QRgb background = 0; int best = -1;
        for(auto it = histogram.cbegin(); it != histogram.cend(); ++it) if(it.value() > best) { best = it.value(); background = it.key(); }
        double worst = 0;
        for(int y = 3; y < shot.height() - 3; ++y) for(int x = 3; x < shot.width() - 24; ++x) worst = qMax(worst, contrast(QColor(shot.pixel(x, y)), QColor(background)));
        QVERIFY2(worst >= 4.5, qPrintable(QStringLiteral("combo text contrast %1:1").arg(worst)));
    }

    // Tools > Open in Terminal has the app's drawing, not the system theme's, in a window opened before the switch and in one opened after it.
    void theTerminalActionOfTheMenuHasTheDrawingOfTheApp() {
        QTemporaryDir root; QVERIFY(root.isValid());
        const auto here = Fm::FilePath::fromLocalPath(root.path().toUtf8().constData());
        const auto image = [](const QIcon& icon) { return icon.pixmap(QSize(16, 16), 1.0).toImage().convertToFormat(QImage::Format_ARGB32); };
        MainWindow before(here);
        before.show();
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        QVERIFY(ExplorerIcons::windowsSetActive());
        QCoreApplication::processEvents();
        MainWindow after(here);
        const QImage want = image(ExplorerIcons::icon(QStringLiteral("terminal")));
        QVERIFY(!want.isNull());
        for(MainWindow* w : {&before, &after}) {
            auto* action = w->findChild<QAction*>(QStringLiteral("actionOpenTerminal"));
            QVERIFY(action);
            QVERIFY2(image(action->icon()) == want, w == &before ? "window opened before the switch" : "window opened after the switch");
        }
    }

    // ---- legibility, text fit, DPR ---------------------------------------------------------------------------------------------------------
    void theDisclaimerIsLegibleAndFitsInLightAndDark_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void theDisclaimerIsLegibleAndFitsInLightAndDark() {
        QFETCH(bool, dark);
        QApplication::setPalette(palette(dark));
        QVERIFY(ExplorerAnimation::darkMode() == dark);
        QScopedPointer<ExplorerMessageBox> box(ExplorerIconTheme::createDisclaimer(nullptr));
        box->show();
        QVERIFY(QTest::qWaitForWindowExposed(box.data()));
        QTest::qWait(150);
        auto* panel = box->panel();
        QVERIFY(panel);
        const QImage shot = box->grab().toImage();
        const qreal dpr = shot.devicePixelRatio();
        QCOMPARE(box->devicePixelRatioF(), qApp->devicePixelRatio());
        const QRect screen = box->screen()->availableGeometry();
        QVERIFY2(box->frameGeometry().height() <= screen.height(), "the popup is taller than the screen");
        for(QLabel* label : {panel->textLabel(), panel->informativeLabel()}) {
            QVERIFY(label && label->isVisible());
            QVERIFY2(!label->text().isEmpty(), "label");
            // textfit: the whole wrapped text is inside the label
            const int need = label->fontMetrics().boundingRect(QRect(0, 0, label->width(), 100000), Qt::TextWordWrap, label->text()).height();
            QVERIFY2(label->height() + 1 >= need, qPrintable(QStringLiteral("text clipped: label %1 px, text %2 px").arg(label->height()).arg(need)));
            // contrast measured in PIXELS of the real window with the real style sheet: background = the dominant colour of the label area,
            // ink = the pixel farthest from it
            const QPoint at = label->mapTo(box.data(), QPoint(0, 0));
            const QRect area(QPoint(qRound(at.x() * dpr), qRound(at.y() * dpr)), QSize(qRound(label->width() * dpr), qRound(label->height() * dpr)));
            QHash<QRgb, int> histogram;
            for(int y = area.top(); y <= area.bottom(); y += 2) for(int x = area.left(); x <= area.right(); x += 2) ++histogram[shot.pixel(x, y)];
            QRgb background = 0; int best = -1;
            for(auto it = histogram.cbegin(); it != histogram.cend(); ++it) if(it.value() > best) { best = it.value(); background = it.key(); }
            double worst = 0;
            for(int y = area.top(); y <= area.bottom(); ++y) for(int x = area.left(); x <= area.right(); ++x) worst = qMax(worst, contrast(QColor(shot.pixel(x, y)), QColor(background)));
            QVERIFY2(worst >= 4.5, qPrintable(QStringLiteral("contrast %1:1 (< 4.5) in %2").arg(worst).arg(dark ? QStringLiteral("dark") : QStringLiteral("light"))));
        }
        // the buttons are legible too (text colour vs plate)
        for(QAbstractButton* b : panel->buttons()) {
            const QPoint at = b->mapTo(box.data(), QPoint(0, 0));
            const QRect area(QPoint(qRound(at.x() * dpr), qRound(at.y() * dpr)), QSize(qRound(b->width() * dpr), qRound(b->height() * dpr)));
            QHash<QRgb, int> histogram;
            for(int y = area.top(); y <= area.bottom(); y += 2) for(int x = area.left(); x <= area.right(); x += 2) ++histogram[shot.pixel(x, y)];
            QRgb background = 0; int best = -1;
            for(auto it = histogram.cbegin(); it != histogram.cend(); ++it) if(it.value() > best) { best = it.value(); background = it.key(); }
            double worst = 0;
            for(int y = area.top() + 3; y < area.bottom() - 3; ++y) for(int x = area.left() + 3; x < area.right() - 3; ++x) worst = qMax(worst, contrast(QColor(shot.pixel(x, y)), QColor(background)));
            QVERIFY2(worst >= 4.5, qPrintable(b->text() + QStringLiteral(": button text contrast ") + QString::number(worst)));
        }
        if(qEnvironmentVariableIsSet("W15_SHOT_DIR"))
            QVERIFY(shot.save(QStringLiteral("%1/disclaimer-%2-dpr%3.png").arg(qEnvironmentVariable("W15_SHOT_DIR"), dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(dpr)));
    }


    // ---- redrawn > downloaded > Fluent, role by role ("Prefer downloaded icons" swaps the first two) ------------------------------------------
    void eachRoleComesFromItsLayer_data() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<bool>("prefer");
        for(const bool dark : {false, true})
            for(const bool prefer : {false, true})
                QTest::addRow("%s%s", dark ? "dark" : "light", prefer ? " prefer-downloaded" : "") << dark << prefer;
    }
    void eachRoleComesFromItsLayer() {
        QFETCH(bool, dark);
        QFETCH(bool, prefer);
        QApplication::setPalette(palette(dark));
        QHash<QString, QImage> fluent;   // the pure Fluent pixels, taken while Fluent is the theme
        for(const QStringList* list : {&kHaydenRoles, &kRedrawnRoles, &kFluentRoles})
            for(const QString& role : *list) fluent.insert(role, drawn(role));
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        QVERIFY(ExplorerIcons::windowsSetActive());
        g_app->setPreferDownloadedIcons(prefer);
        for(const QString& role : kHaydenRoles) {      // downloaded AND redrawn: ours, unless the user prefers the downloaded ones
            const QImage got = drawn(role);
            const QColor downloaded = SyntheticWindows::colorFor(WindowsIcons::manifest().fileFor(role));
            QVERIFY2(ExplorerIcons::hasRedrawnArt(role), qPrintable(role));
            QCOMPARE(ExplorerIcons::hasWindowsArt(role), prefer);
            if(prefer) QVERIFY2(countNear(got, downloaded) > 40, qPrintable(role + QStringLiteral(": not the downloaded icon")));
            else QVERIFY2(got == redrawnReference(role, dark, 32), qPrintable(role + QStringLiteral(": not the redrawn SVG")));
            QVERIFY2(got != fluent.value(role), qPrintable(role));
        }
        for(const QString& role : kRedrawnRoles) {     // no downloaded icon: OUR redraw either way, not Fluent
            QVERIFY2(!ExplorerIcons::hasWindowsArt(role), qPrintable(role));
            QVERIFY2(ExplorerIcons::hasRedrawnArt(role), qPrintable(role));
            const QImage got = drawn(role);
            const QImage reference = redrawnReference(role, dark, 32);
            QVERIFY2(!reference.isNull() && hasInk(reference), qPrintable(role + QStringLiteral(": no redrawn art in the resource")));
            QVERIFY2(got == reference, qPrintable(role + QStringLiteral(": not the redrawn SVG")));
            // `terminal` is the one redrawn role Fluent shows too (tst_terminalicon.cpp)
            if(role == QLatin1String("terminal")) QVERIFY2(got == fluent.value(role), "terminal: not the same drawing in both themes");
            else if(!fluent.value(role).isNull()) QVERIFY2(got != fluent.value(role), qPrintable(role + QStringLiteral(": still Fluent")));
        }
        for(const QString& role : kFluentRoles) {      // nothing above has the role
            QVERIFY2(!ExplorerIcons::hasWindowsArt(role) && !ExplorerIcons::hasRedrawnArt(role), qPrintable(role));
            QVERIFY2(hasInk(drawn(role)), qPrintable(role));
            QVERIFY2(drawn(role) == fluent.value(role), qPrintable(role + QStringLiteral(": not Fluent")));
            QVERIFY2(drawn(role) == fluentReference(role, dark, 32), qPrintable(role));
        }
    }
    // EVERY name of the downloaded table (roles and their freedesktop aliases), through both ways the app asks for an icon (the role engine and a plain
    // theme lookup, which is what libfm does): our drawing where we have one, the downloaded file only where we have none; the box swaps them.
    void ourDrawingsGoBeforeTheDownloadedFiles_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void ourDrawingsGoBeforeTheDownloadedFiles() {
        QFETCH(bool, dark);
        QApplication::setPalette(palette(dark));
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        const QStringList names = WindowsIcons::manifest().roles.keys();
        QVERIFY(names.size() > 60);
        QStringList withoutDrawing;
        for(const bool prefer : {false, true, false}) {
            g_app->setPreferDownloadedIcons(prefer);
            QStringList bad;
            for(const QString& name : names) {
                const QColor downloaded = SyntheticWindows::colorFor(WindowsIcons::manifest().fileFor(name));
                const bool ours = ExplorerIcons::hasRedrawnArt(name);
                if(!ours && !withoutDrawing.contains(name)) withoutDrawing << name;
                const QImage engine = drawn(name);
                const QImage lookup = QIcon::fromTheme(name).pixmap(32, 32).toImage();
                if(prefer || !ours) {
                    if(countNear(engine, downloaded) <= 40) bad << name + QStringLiteral(": the engine does not draw the downloaded icon");
                    if(countNear(lookup, downloaded) <= 40) bad << name + QStringLiteral(": the theme lookup does not find the downloaded icon");
                } else {
                    if(engine != redrawnReference(name, dark, 32)) bad << name + QStringLiteral(": the engine does not draw ours");
                    if(lookup != redrawnReference(name, dark, 32, false)) bad << name + QStringLiteral(": the theme lookup does not find ours");
                }
            }
            QVERIFY2(bad.isEmpty(), qPrintable(QStringLiteral("prefer=%1: %2").arg(prefer).arg(bad.join(QStringLiteral("; ")))));
        }
        withoutDrawing.sort();
        qInfo("names without a drawing of ours: %s", qPrintable(withoutDrawing.join(QLatin1Char(' '))));
        QCOMPARE(withoutDrawing, (QStringList{QStringLiteral("cloud"), QStringLiteral("onedrive")}));   // the one role the project has not drawn (and its alias)
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Valid);   // the files stay on disk
    }
    // Preferences > "Prefer downloaded icons": off by default, enabled only with downloaded files, applied at once in every open window, saved, not undone
    // by another process of the profile, and off again after "Reset everything".
    void thePreferDownloadedBoxAppliesAtOnceInEveryWindow() {
        QTemporaryDir root; QVERIFY(root.isValid());
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral("a folder")));
        PreferencesDialog prefs(QStringLiteral("display"));
        prefs.show();
        QVERIFY(QTest::qWaitForWindowExposed(&prefs));
        auto* box = prefs.findChild<QCheckBox*>(QStringLiteral("iconThemePreferDownloaded"));
        QVERIFY(box && !box->isEnabled() && !box->isChecked());   // nothing downloaded yet
        QCOMPARE(box->text(), QStringLiteral("Preferir os ícones baixados"));
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        QTRY_VERIFY(box->isEnabled());
        QVERIFY(!box->isChecked() && !g_app->settings().preferDownloadedIcons());

        MainWindow first(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData())), second(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
        first.show(); second.show();
        QVERIFY(QTest::qWaitForWindowExposed(&first) && QTest::qWaitForWindowExposed(&second));
        const QColor folder = windowsFolderColour();
        const auto shows = [&](MainWindow& window) { return countNear(window.currentPage()->folderView()->childView()->viewport()->grab().toImage(), folder); };
        QTest::qWait(1200);
        QVERIFY2(shows(first) == 0 && shows(second) == 0, "box off: the downloaded folder is on screen");

        const QString conf = g_app->settings().profileDir(QStringLiteral("w15-ui")) + QStringLiteral("/settings.conf");
        const auto saved = [&conf] { return QSettings(conf, QSettings::IniFormat).value(QStringLiteral("Appearance/PreferDownloadedIcons")).toBool(); };
        Settings other;   // another process of the same profile, started before the box was ticked
        other.load(QStringLiteral("w15-ui"));
        box->click();
        QVERIFY(box->isChecked());
        QTRY_VERIFY(shows(first) > 100);
        QTRY_VERIFY(shows(second) > 100);
        QVERIFY(saved());
        QVERIFY(other.save(QStringLiteral("w15-ui")));
        QVERIFY2(saved(), "the other process put its old choice back");
        box->click();
        QTRY_COMPARE(shows(first), 0);
        QTRY_COMPARE(shows(second), 0);
        QVERIFY(!saved());

        box->click();
        QTRY_VERIFY(shows(first) > 100);
        QVERIFY(ExplorerResetDefaults::run({}).done);
        QVERIFY(!g_app->settings().preferDownloadedIcons() && !ExplorerIcons::downloadedIconsPreferred());
        QTRY_VERIFY(!box->isChecked());
        QVERIFY(!saved());
    }
    // A text file is a page with lines, at every size and in every place that shows it. The pages of 20 to 48 px were drawn from the large art, whose
    // hairlines disappear there: with the project's drawings before the downloaded icons, Home showed a text file as a blank sheet.
    void aTextFileKeepsItsLinesOnEverySurface_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void aTextFileKeepsItsLinesOnEverySurface() {
        QFETCH(bool, dark);
        QApplication::setPalette(palette(dark));
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        QStringList blank, other;
        for(const QString& name : {QStringLiteral("text-plain"), QStringLiteral("text-markdown"), QStringLiteral("text-x-log")})
            for(const int side : {16, 20, 24, 32, 40, 48}) {
                const QImage got = drawn(name, side);
                if(textLines(got) < 3) blank << QStringLiteral("%1 at %2: %3 lines").arg(name).arg(side).arg(textLines(got));
                if(got != redrawnReference(name, dark, side)) other << QStringLiteral("%1 at %2").arg(name).arg(side);
            }
        QVERIFY2(blank.isEmpty(), qPrintable(blank.join(QStringLiteral("; "))));
        QVERIFY2(other.isEmpty(), qPrintable(other.join(QStringLiteral("; "))));

        QTemporaryDir root; QVERIFY(root.isValid());
        const QStringList files = {QStringLiteral("a.txt"), QStringLiteral("b.md"), QStringLiteral("c.log"), QStringLiteral("d.pdf"), QStringLiteral("e.zip"), QStringLiteral("f.jpg"),
                                   QStringLiteral("g.mp3"), QStringLiteral("h.mp4"), QStringLiteral("noextension"), QStringLiteral("i.sh")};
        ExplorerHomeFile row;
        OneListHome source;
        const QMimeDatabase db;
        for(const QString& name : files) {
            QFile file(root.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            // (the list reads the start of a file without an extension, Home goes by the name alone: binary bytes are "unknown" both ways)
            QCOMPARE(file.write(QByteArray("\x00\x01\x02\x03", 4)), 4);
            file.close();
            row.name = name;
            row.uri = QUrl::fromLocalFile(file.fileName()).toString();
            row.location = QStringLiteral("x");
            row.mime = db.mimeTypeForFile(name, QMimeDatabase::MatchExtension).name();
            row.accessed = QDateTime::currentDateTime();
            source.snap.recent << row;
        }
        ExplorerAppIcons::setEnabledForTests(false);   // the list may show the default application of a type: this machine's programs
        const auto appIcons = qScopeGuard([] { ExplorerAppIcons::setEnabledForTests(true); });
        for(const QString& mode : {QStringLiteral("ours"), QStringLiteral("downloaded"), QStringLiteral("fluent")}) {
            g_app->setPreferDownloadedIcons(mode == QLatin1String("downloaded"));
            if(mode == QLatin1String("fluent")) g_app->setWindowsIconTheme(false);
            // the list: what the view's model hands to the delegate
            MainWindow window(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto* view = window.currentPage()->folderView();
            QTRY_COMPARE(view->model()->rowCount(), int(files.size()));
            QHash<QString, QIcon> listed;
            for(int i = 0; i < view->model()->rowCount(); ++i) {
                const QModelIndex index = view->model()->index(i, 0);
                const auto info = view->model()->fileInfoFromIndex(index);
                listed.insert(QString::fromStdString(info->name()), qvariant_cast<QIcon>(index.data(Qt::DecorationRole)));
            }
            // Home: the real page, its own way from the MIME type to the picture, pixel by pixel against the list's icon on the same ground
            ExplorerHomePage home(&source);
            home.setDark(dark);
            home.resize(1200, 800);
            home.show();
            QVERIFY(QTest::qWaitForWindowExposed(&home));
            QTRY_COMPARE(home.rowCount(), int(files.size()));
            const QImage screen = home.viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
            QStringList different;
            for(int i = 0; i < files.size(); ++i) {
                using namespace ExplorerHomeMetrics;
                const QRect hit = home.rowHitRect(i);
                const QRect box(hit.x() + kRowIconX - kRowX, hit.y() + kRowIconY, kRowIcon, kRowIcon);
                QVERIFY(screen.rect().contains(box));
                QImage want(box.size(), QImage::Format_RGB32);
                want.fill(screen.pixel(box.x() - 2, box.y() + kRowIcon / 2));
                QPainter painter(&want);
                painter.drawPixmap(0, 0, listed.value(files.at(i)).pixmap(kRowIcon, kRowIcon));
                painter.end();
                if(screen.copy(box) != want) different << files.at(i);
                // the delete box and the replace box ask for the icon of the file on their own
                const auto facts = ExplorerFilePrompts::factsOf(Fm::FilePath::fromLocalPath(root.filePath(files.at(i)).toUtf8().constData()), 5000);
                const auto replace = ExplorerRename::factsOf(Fm::FilePath::fromLocalPath(root.filePath(files.at(i)).toUtf8().constData()));
                if(replace.icon.toImage() != listed.value(files.at(i)).pixmap(60, 60).toImage()) different << files.at(i) + QStringLiteral(" (replace box)");
                for(const int side : {16, 32, 48})
                    if(facts.icon.pixmap(side, side).toImage() != listed.value(files.at(i)).pixmap(side, side).toImage()) different << files.at(i) + QStringLiteral(" (box %1)").arg(side);
            }
            QVERIFY2(different.isEmpty(), qPrintable(QStringLiteral("%1: %2").arg(mode).arg(different.join(QStringLiteral(", ")))));
            if(mode == QLatin1String("ours")) QVERIFY2(textLines(listed.value(QStringLiteral("a.txt")).pixmap(32, 32).toImage()) >= 3, "the list at 32 px");
        }
    }
    void aRoleWithoutADownloadedIconUsesTheRedrawnArtNotFluentInTheSameWindow() {
        const QImage fluentPdf = drawn(QStringLiteral("pdf"), 24);
        const QImage fluentChevron = drawn(QStringLiteral("chevron-right"), 24);
        const QImage fluentUsb = drawn(QStringLiteral("usb"), 24);
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        QVERIFY(drawn(QStringLiteral("pdf"), 24) != fluentPdf);
        QVERIFY(drawn(QStringLiteral("chevron-right"), 24) != fluentChevron);
        QVERIFY(drawn(QStringLiteral("pdf"), 24).pixelColor(12, 12).isValid());
        QCOMPARE(drawn(QStringLiteral("usb"), 24), fluentUsb);                // neither downloaded nor redrawn: Fluent
        QVERIFY(!ExplorerIcons::hasWindowsArt(QStringLiteral("pdf")));
        QVERIFY(!ExplorerIcons::hasWindowsArt(QStringLiteral("folder")));
        // the freedesktop names the file views resolve go through the same order: redrawn theme -> downloaded theme -> Fluent
        QVERIFY(QIcon::themeName().startsWith(QLatin1String("win11-redrawn")));
        QVERIFY(QIcon::fallbackThemeName().startsWith(QLatin1String("win11-fluent")));
        QCOMPARE(QIcon::fromTheme(QStringLiteral("text-x-python")).pixmap(32, 32).toImage(), redrawnReference(QStringLiteral("code"), false, 32, false));   // an alias of the redrawn `code`
        QCOMPARE(QIcon::fromTheme(QStringLiteral("inode-directory")).pixmap(32, 32).toImage(), redrawnReference(QStringLiteral("folder"), false, 32, false));
        g_app->setPreferDownloadedIcons(true);   // downloaded theme -> redrawn theme -> Fluent
        QVERIFY(ExplorerIcons::hasWindowsArt(QStringLiteral("folder")));
        QCOMPARE(QIcon::themeName(), WindowsIcons::themeName());
        QVERIFY(QIcon::fallbackThemeName().startsWith(QLatin1String("win11-redrawn")));
        QCOMPARE(QIcon::fromTheme(QStringLiteral("text-x-python")).pixmap(32, 32).toImage(), redrawnReference(QStringLiteral("code"), false, 32, false));
        QVERIFY(countNear(QIcon::fromTheme(QStringLiteral("inode-directory")).pixmap(32, 32).toImage(), windowsFolderColour()) > 40);
    }
    void theFluentThemeNeverUsesTheRedrawnArt_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void theFluentThemeNeverUsesTheRedrawnArt() {
        QFETCH(bool, dark);
        QApplication::setPalette(palette(dark));
        // also after a trip through the Windows theme: switching back leaves no redrawn state behind
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        ExplorerIconTheme::useFluent();
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QCOMPARE(QIcon::themeName(), ExplorerIcons::themeName(dark));
        QCOMPARE(QIcon::fallbackThemeName(), dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent"));
        QVERIFY(!ExplorerAddressIcon::silhouetteActive());                      // the root crumb keeps the coloured Fluent `computer`
        for(const QStringList* list : {&kHaydenRoles, &kRedrawnRoles, &kFluentRoles})
            for(const QString& role : *list) {
                if(role == QLatin1String("terminal")) {   // the one role both themes share
                    QVERIFY2(drawn(role) == redrawnReference(role, dark, 32), "terminal: not the project's drawing in Fluent");
                    continue;
                }
                QVERIFY2(!ExplorerIcons::hasRedrawnArt(role) && !ExplorerIcons::hasWindowsArt(role), qPrintable(role));
                QVERIFY2(!ExplorerIcons::resourcePath(role, dark).contains(QLatin1String("redrawn")), qPrintable(role));
                // w33: the two states of the Recycle Bin exist in Fluent too (the outline / the filled Delete glyph), framed as the role they stand for
                if(role.startsWith(QLatin1String("recycle-bin"))) {
                    const QString stand = role == QLatin1String("recycle-bin-full") ? QStringLiteral("trash") : QStringLiteral("delete");
                    const QString file = fromNames(QStringLiteral(":/icons/names.json"), stand);
                    QVERIFY2(!file.isEmpty() && !ExplorerIcons::icon(role).isNull(), qPrintable(role));
                    const QIcon art(QStringLiteral(":/icons/") + (dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent")) + QStringLiteral("/scalable/") + file + QStringLiteral(".svg"));
                    const QImage reference = IconFrame::normalize([&](int px) { return art.pixmap(px, px).toImage(); }, IconFrame::categoryOf(role), 32);
                    QVERIFY2(drawn(role) == reference, qPrintable(role + QStringLiteral(": not the Fluent Delete glyph of its state")));
                    continue;
                }
                const QImage fluent = fluentReference(role, dark, 32);
                if(fluent.isNull()) { QVERIFY2(ExplorerIcons::icon(role).isNull(), qPrintable(role + QStringLiteral(": a redrawn-only name must not resolve in Fluent"))); continue; }
                QVERIFY2(drawn(role) == fluent, qPrintable(role + QStringLiteral(": not pure Fluent")));
            }
        QVERIFY(ExplorerIcons::icon(QStringLiteral("checkbox-checked")).isNull());   // only the redrawn set draws these
        QVERIFY(ExplorerIcons::icon(QStringLiteral("view-details")).isNull());
    }
    void anIconCreatedBeforeTheSwitchFollowsItBothWays() {
        const QIcon cut = ExplorerIcons::icon(QStringLiteral("cut"));
        const QIcon pdf = ExplorerIcons::icon(QStringLiteral("pdf"));
        const QIcon folder = ExplorerIcons::icon(QStringLiteral("folder"));
        const QImage cutF = cut.pixmap(32, 32).toImage(), pdfF = pdf.pixmap(32, 32).toImage(), folderF = folder.pixmap(32, 32).toImage();
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        QCOMPARE(cut.pixmap(32, 32).toImage(), redrawnReference(QStringLiteral("cut"), false, 32));
        QCOMPARE(pdf.pixmap(32, 32).toImage(), redrawnReference(QStringLiteral("pdf"), false, 32));
        QCOMPARE(folder.pixmap(32, 32).toImage(), redrawnReference(QStringLiteral("folder"), false, 32));
        g_app->setPreferDownloadedIcons(true);
        QVERIFY(countNear(folder.pixmap(32, 32).toImage(), windowsFolderColour()) > 40);
        g_app->setPreferDownloadedIcons(false);
        QCOMPARE(folder.pixmap(32, 32).toImage(), redrawnReference(QStringLiteral("folder"), false, 32));
        ExplorerIconTheme::useFluent();
        QCOMPARE(cut.pixmap(32, 32).toImage(), cutF);
        QCOMPARE(pdf.pixmap(32, 32).toImage(), pdfF);
        QCOMPARE(folder.pixmap(32, 32).toImage(), folderF);
    }
    void theRealWindowDrawsItsChromeFromTheRedrawnLayerAndBackToFluent() {
        QTemporaryDir root; QVERIFY(root.isValid());
        MainWindow window(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* back = window.findChild<QToolButton*>(QStringLiteral("explorerBack"));
        QVERIFY(back);
        const auto glyph = [&] { return back->icon().pixmap(16, 16).toImage(); };
        const QImage fluentBack = glyph();
        QVERIFY(request(&window, {clickDownload, {}, {}}, new Seen));
        QTRY_VERIFY(glyph() != fluentBack);
        QCOMPARE(glyph(), redrawnReference(QStringLiteral("back"), false, 16));
        QVERIFY(ExplorerAddressIcon::silhouetteActive());
        ExplorerIconTheme::useFluent();
        QTRY_COMPARE(glyph(), fluentBack);
    }
    // The 3:1 floor of the command / navigation / window glyphs, measured on the pixels the engine really draws, in both schemes and at the
    // sizes the bars use. The monochrome set (category `action`, not `colored`) takes its ink from the palette per scheme.
    void redrawnCommandGlyphsKeepContrastOfThreeToOneInBothSchemes() {
        QFile mapping(QStringLiteral(REDRAWN_MAPPING_JSON));
        QVERIFY(mapping.open(QIODevice::ReadOnly));
        const QJsonArray icons = QJsonDocument::fromJson(mapping.readAll()).object().value(QStringLiteral("icons")).toArray();
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        int checked = 0;
        for(const bool dark : {false, true}) {
            QApplication::setPalette(palette(dark));
            const QColor surface = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xff, 0xff, 0xff);
            for(const QJsonValue& v : icons) {
                const QJsonObject e = v.toObject();
                if(e.value(QStringLiteral("category")).toString() != QLatin1String("action") || e.value(QStringLiteral("file")).toString().isEmpty() || e.value(QStringLiteral("colored")).toBool()) continue;
                const QString role = e.value(QStringLiteral("name")).toString();
                if(ExplorerIcons::hasWindowsArt(role)) continue;   // a Hayden icon wins; none of these has one
                for(const int side : {16, 24, 32}) {
                    const QImage img = ExplorerIcons::icon(role).pixmap(side, side).toImage().convertToFormat(QImage::Format_ARGB32);
                    int solid = 0;
                    double worst = 21.0;
                    for(int y = 0; y < img.height(); ++y) for(int x = 0; x < img.width(); ++x) {
                        const QColor c = img.pixelColor(x, y);
                        if(c.alpha() < 250) continue;           // fully inked pixels only: the anti-aliased edge is not the ink
                        ++solid;
                        worst = qMin(worst, contrast(c, surface));
                    }
                    if(solid < 2) continue;                      // thin 1 px strokes at 16 px are all edge: the 24/32 raster carries them
                    ++checked;
                    QVERIFY2(worst >= 3.0, qPrintable(QStringLiteral("%1 %2px %3: contrast %4:1").arg(role).arg(side).arg(dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(worst, 0, 'f', 2)));
                }
            }
        }
        QVERIFY2(checked > 150, "the contrast test looked at too few glyphs");
    }
    void withoutAVerifiedCacheTheRedrawnArtIsNotUsedEither() {   // decision: Windows is only ever active after a validated download; otherwise pure Fluent
        QVERIFY(!ExplorerIcons::windowsSetActive());
        qputenv("EXPLORER_ICON_SET", "windows");                   // the variable never makes the redraw appear without a loaded, verified cache
        const auto restore = qScopeGuard([] { qunsetenv("EXPLORER_ICON_SET"); });
        QVERIFY(!WindowsIcons::loaded());
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QVERIFY(!ExplorerIcons::hasRedrawnArt(QStringLiteral("cut")));
        QVERIFY(ExplorerIcons::icon(QStringLiteral("checkbox-checked")).isNull());
        QCOMPARE(drawn(QStringLiteral("cut")), fluentReference(QStringLiteral("cut"), false, 32));
    }

private:
    std::unique_ptr<SyntheticWindows::Served> served_;
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("EXPLORER_ICON_SET");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=").append((config.path() + QStringLiteral("/no-session-bus")).toUtf8()));
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + QStringLiteral("/state")).toUtf8());
    QByteArray a0 = argv[0], a1 = "-p", a2 = "w15-ui";
    char* appArgv[] = {a0.data(), a1.data(), a2.data(), nullptr};
    int appArgc = 3;
    Application app(appArgc, appArgv);
    g_app = &app;
    app.init();
    app.settings().load(QStringLiteral("w15-ui"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    WindowsThemeTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_windowstheme.moc"
