// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Tema de ícones: Fluent (padrão) | Windows": the disclaimer popup, the download flow, the live switch in every open window, the two settings
// pages, the settings key (old keys never start a download) and the start-up fallback. Real Application / MainWindow / pages / popup,
// driven like a user; the network is a loopback server with SYNTHETIC icons (no Windows icon anywhere).
#include "application.h"
#include "explorerfolderoptions.h"
#include "explorericontheme.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include "explorermessagebox.h"
#include "explorerwindowsicons.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "synthetic_windows_set.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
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
        QVERIFY(request(&one, {clickDownload, {}, {}}, new Seen));
        QTRY_VERIFY2(folders(one) > 40, "the open window did not redraw its folders with the Windows icon");
        QTRY_VERIFY(folders(two) > 40);
        QVERIFY(near(one.windowIcon().pixmap(32, 32).toImage().pixelColor(16, 16), windowsFolderColour()));
        ExplorerIconTheme::useFluent();
        QTRY_COMPARE(folders(one), 0);
        QTRY_COMPARE(folders(two), 0);
        QVERIFY(!near(one.windowIcon().pixmap(32, 32).toImage().pixelColor(16, 16), windowsFolderColour()));
    }
    void aRoleWithoutAWindowsEquivalentStaysFluentInTheSameWindow() {
        const QImage fluentPdf = ExplorerIcons::icon(QStringLiteral("pdf")).pixmap(24, 24).toImage();
        const QImage fluentChevron = ExplorerIcons::icon(QStringLiteral("chevron-right")).pixmap(24, 24).toImage();
        QVERIFY(request(nullptr, {clickDownload, {}, {}}, new Seen));
        QCOMPARE(ExplorerIcons::icon(QStringLiteral("pdf")).pixmap(24, 24).toImage(), fluentPdf);
        QCOMPARE(ExplorerIcons::icon(QStringLiteral("chevron-right")).pixmap(24, 24).toImage(), fluentChevron);
        QVERIFY(!ExplorerIcons::hasWindowsArt(QStringLiteral("pdf")));
        QVERIFY(ExplorerIcons::hasWindowsArt(QStringLiteral("folder")));
        QVERIFY(QIcon::fromTheme(QStringLiteral("application-pdf")).pixmap(24, 24).toImage().pixelColor(12, 12).isValid());   // resolves through the Fluent fallback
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
        QVERIFY(!g_app->takeIconThemeNotice().isEmpty());
    }

    // ---- the two settings pages ------------------------------------------------------------------------------------------------------------
    void preferencesAndFolderOptionsShowAndDriveTheSameChoice() {
        QTemporaryDir root; QVERIFY(root.isValid());
        MainWindow window(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        showExplorerFolderOptions(&window);
        auto* options = window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(options);
        PreferencesDialog prefs(QStringLiteral("display"));
        auto* prefsCombo = prefs.findChild<QComboBox*>(QStringLiteral("iconTheme"));
        auto* optionsCombo = options->findChild<QComboBox*>(QStringLiteral("iconTheme"));
        auto* prefsRemove = prefs.findChild<QPushButton*>(QStringLiteral("iconThemeRemove"));
        auto* optionsRemove = options->findChild<QPushButton*>(QStringLiteral("removeDownloadedIcons"));
        auto* prefsNote = prefs.findChild<QLabel*>(QStringLiteral("iconThemeNote"));
        QVERIFY(prefsCombo && optionsCombo && prefsRemove && optionsRemove && prefsNote);
        for(QComboBox* c : {prefsCombo, optionsCombo}) {
            QCOMPARE(c->count(), 2);
            QCOMPARE(c->itemText(0), QStringLiteral("Fluent (padrão)"));
            QCOMPARE(c->itemText(1), QStringLiteral("Windows"));
            QCOMPARE(c->currentIndex(), 0);                                           // Fluent by default
        }
        QCOMPARE(prefsNote->text(), QStringLiteral("Os ícones do Windows são baixados após sua confirmação."));
        // Opções de Pasta is a fixed 487 px page with no room for another line: the same note is the tooltip / description there
        QCOMPARE(optionsCombo->toolTip(), prefsNote->text());
        QCOMPARE(optionsCombo->accessibleDescription(), prefsNote->text());
        QVERIFY(optionsRemove->toolTip().contains(prefsNote->text()));
        QVERIFY(!prefsRemove->isEnabled() && !optionsRemove->isEnabled());           // nothing downloaded yet
        // picking Windows in Preferências opens the popup; Cancelar puts both combos back on Fluent
        Seen seen;
        QTimer::singleShot(0, [&] { prefsCombo->setCurrentIndex(1); Q_EMIT prefsCombo->activated(1); });
        QTimer poll; poll.setInterval(15);
        int popups = 0;
        connect(&poll, &QTimer::timeout, &poll, [&] {
            auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget());
            if(box && box->isVisible() && box->objectName() == QLatin1String("windowsIconsDisclaimer")) { ++popups; QTest::mouseClick(box->button(ExplorerIconTheme::kBoxCancel), Qt::LeftButton); }
        });
        poll.start();
        QTRY_COMPARE_WITH_TIMEOUT(popups, 1, 5000);
        QTRY_COMPARE(prefsCombo->currentIndex(), 0);
        QCOMPARE(optionsCombo->currentIndex(), 0);
        QVERIFY(!ExplorerIcons::windowsSetActive());
        poll.stop();
        // the same through Opções de Pasta, this time accepting: both pages follow, the remove buttons light up
        QTimer::singleShot(0, [&] { optionsCombo->setCurrentIndex(1); Q_EMIT optionsCombo->activated(1); });
        QTimer accept; accept.setInterval(15);
        connect(&accept, &QTimer::timeout, &accept, [&] {
            auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget());
            if(box && box->isVisible() && box->objectName() == QLatin1String("windowsIconsDisclaimer")) QTest::mouseClick(box->button(ExplorerIconTheme::kBoxDownload), Qt::LeftButton);
        });
        accept.start();
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerIcons::windowsSetActive(), 15000);
        accept.stop();
        QCOMPARE(prefsCombo->currentIndex(), 1);
        QCOMPARE(optionsCombo->currentIndex(), 1);
        QVERIFY(prefsRemove->isEnabled() && optionsRemove->isEnabled());
        // Remover (Preferências): back to Fluent, cache gone, both pages follow
        QTest::mouseClick(prefsRemove, Qt::LeftButton);
        QVERIFY(!ExplorerIcons::windowsSetActive());
        QCOMPARE(prefsCombo->currentIndex(), 0);
        QCOMPARE(optionsCombo->currentIndex(), 0);
        QVERIFY(!prefsRemove->isEnabled() && !optionsRemove->isEnabled());
        QVERIFY(!QFileInfo::exists(WindowsIcons::cacheRoot()));
        // choosing Fluent again is immediate and never asks
        QTest::mouseClick(optionsRemove, Qt::LeftButton);                                // disabled: nothing happens
        QVERIFY(!ExplorerIcons::windowsSetActive());
        delete options;
    }
    // The dialog is pinned light (a Windows property sheet), so the combo must not take the dark scheme's field colours: dark text on a dark field was ~2:1.
    void folderOptionsIconThemeComboIsLegibleInBothSchemes_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void folderOptionsIconThemeComboIsLegibleInBothSchemes() {
        QFETCH(bool, dark);
        QApplication::setPalette(palette(dark));
        QTemporaryDir root; QVERIFY(root.isValid());
        MainWindow window(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        showExplorerFolderOptions(&window);
        auto* options = window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(options);
        QTest::qWait(150);
        auto* combo = options->findChild<QComboBox*>(QStringLiteral("iconTheme"));
        QVERIFY(combo);
        const QImage shot = combo->grab().toImage();
        QHash<QRgb, int> histogram;
        for(int y = 3; y < shot.height() - 3; ++y) for(int x = 3; x < shot.width() - 24; ++x) ++histogram[shot.pixel(x, y)];
        QRgb background = 0; int best = -1;
        for(auto it = histogram.cbegin(); it != histogram.cend(); ++it) if(it.value() > best) { best = it.value(); background = it.key(); }
        double worst = 0;
        for(int y = 3; y < shot.height() - 3; ++y) for(int x = 3; x < shot.width() - 24; ++x) worst = qMax(worst, contrast(QColor(shot.pixel(x, y)), QColor(background)));
        QVERIFY2(worst >= 4.5, qPrintable(QStringLiteral("combo text contrast %1:1").arg(worst)));
        delete options;
    }
    void folderOptionsKeepsTheMeasuredPageSizeAndEveryControlWhole() {
        QTemporaryDir root; QVERIFY(root.isValid());
        MainWindow window(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        showExplorerFolderOptions(&window);
        auto* options = window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(options);
        QTest::qWait(100);
        for(auto* w : options->findChildren<QWidget*>()) {
            if(!w->isVisibleTo(options) || w->objectName().startsWith(QLatin1String("qt_"))) continue;
            if(auto* label = qobject_cast<QLabel*>(w)) {
                if(label->text().isEmpty() || label->pixmap().isNull() == false) continue;
                QVERIFY2(label->height() >= label->fontMetrics().height() - 1, qPrintable(label->text()));
            }
            if(auto* button = qobject_cast<QPushButton*>(w)) QVERIFY2(button->width() >= button->fontMetrics().horizontalAdvance(button->text()), qPrintable(button->text() + QStringLiteral(" is cut")));
        }
        for(const char* name : {"iconTheme", "removeDownloadedIcons", "classicContextMenu", "customizeContextMenu", "restoreGeneralDefaults"}) {
            auto* c = options->findChild<QWidget*>(QString::fromLatin1(name));
            QVERIFY2(c && c->isVisibleTo(options), name);
            QVERIFY2(options->rect().contains(c->mapTo(options, QPoint(0, 0))) && options->rect().contains(c->mapTo(options, c->rect().bottomRight())), name);
            QVERIFY2(c->height() >= c->fontMetrics().height(), name);
        }
        delete options;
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
