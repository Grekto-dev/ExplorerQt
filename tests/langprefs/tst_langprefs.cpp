// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 31: choosing ANOTHER language in Preferences > Language warns that the program has to restart: a modal box (ExplorerMessageBox) over
// Preferences, with «Reiniciar agora» (Restart now) and «Reiniciar depois» (Restart later); the default, Esc and the X mean "later" (never close the program by accident). "Now" calls
// Application::restartForLanguage(), swapped here for a hook (EXPLORER_TEST_HOOKS) that only records the call: the test process never restarts.
// "Later" keeps the saved choice and leaves the note embedded in the page («A mudança vale na próxima abertura.» + «Reiniciar agora») as a reminder.
// No warning for: the same language that is already in use, EXPLORERQT_LANG set (it wins over the choice, a restart would change nothing), building/restoring the
// page. Everything runs with a private HOME/XDG.
//   LANGPREFS_SHOTS=<dir>  writes the page and the box (light/dark, pt and en) so you can look at them yourself.
#include "application.h"
#include "explorerlanguage.h"
#include "explorermessagebox.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QAbstractButton>
#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <QtTest>

#include <cmath>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {

double linear(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor& c) { return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue()); }
double contrastOf(const QColor& a, const QColor& b) { const double x = luminance(a), y = luminance(b); return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05); }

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

QString stripped(QString t) { t.remove(u'&'); return t; }

struct Language { QString name; QString lang; };   // "pt" = the source language, "en" = pcmanfm-qt_en.qm

}  // namespace

class LangPrefsTest : public QObject {
    Q_OBJECT
    QPalette oldPalette_;
    QString shotDir_;
    QPointer<PreferencesDialog> dialog_;
    QTranslator translator_;
    int restarts_ = 0;
    int shots_ = 0;

    Application* app() { return static_cast<Application*>(qApp); }
    void useLanguage(const QString& lang) {
        QCoreApplication::removeTranslator(&translator_);
        if(lang == u"en"_s) {
            QVERIFY(translator_.load(u"pcmanfm-qt_en"_s, QStringLiteral(APP_QM_DIR)));
            QVERIFY(QCoreApplication::installTranslator(&translator_));
        }
    }
    // the dialog on the language page; `inUse` is the language the session counts as running in, `saved` the key already in the settings
    PreferencesDialog* open(const QString& inUse = u"en"_s, const QString& saved = QString()) {
        app()->setLanguageChoiceForTesting(inUse);
        app()->settings().setLanguage(saved);
        dialog_ = new PreferencesDialog(u"language"_s);
        dialog_->show();
        if(!QTest::qWaitForWindowExposed(dialog_)) return nullptr;
        QTest::qWait(60);   // fonts / palette events rebuild panels in the first ~80 ms of a show
        return dialog_;
    }
    QComboBox* combo() { return dialog_ ? dialog_->findChild<QComboBox*>(u"languageMode"_s) : nullptr; }
    QWidget* note() { return dialog_ ? dialog_->findChild<QWidget*>(u"languageRestart"_s) : nullptr; }
    void pick(const QString& code, int times = 1) {
        QComboBox* c = combo();
        QVERIFY(c);
        const int i = c->findData(code);
        QVERIFY2(i >= 0, qPrintable(code));
        c->setCurrentIndex(i);
        for(int n = 0; n < times; ++n) QMetaObject::invokeMethod(c, "activated", Q_ARG(int, i));
    }
    // every restart box that is on screen
    QList<ExplorerMessageBox*> boxes() {
        QList<ExplorerMessageBox*> out;
        for(QWidget* w : QApplication::topLevelWidgets())
            if(auto* b = qobject_cast<ExplorerMessageBox*>(w); b && b->isVisible()) out << b;
        return out;
    }
    ExplorerMessageBox* box() { const auto all = boxes(); return all.size() == 1 ? all.first() : nullptr; }
    ExplorerMessageBox* waitBox() {
        QTest::qWait(250);   // the panel rebuilds in the first ~80 ms of a show
        return box();
    }
    QAbstractButton* buttonNamed(ExplorerMessageBox* b, const QString& text) {
        for(QAbstractButton* x : b->panel()->buttons()) if(stripped(x->text()) == text) return x;
        return nullptr;
    }
    QStringList buttonTexts(ExplorerMessageBox* b) {
        QStringList t;
        for(QAbstractButton* x : b->panel()->buttons()) t << stripped(x->text());   // the two choices (not the X of the frame)
        return t;
    }
    QString savedKey() {
        return ExplorerLanguage::readFromFile(Settings::profileDir(app()->settings().profileName()) + u"/settings.conf"_s);
    }
    void closeEverything() {
        for(QWidget* w : QApplication::topLevelWidgets()) if(qobject_cast<QDialog*>(w) && w->isVisible()) w->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    void shot(QWidget* w, const QString& name, bool dark) {
        if(shotDir_.isEmpty() || !w) return;
        w->grab().save(shotDir_ + u'/' + name + (dark ? u"-dark"_s : u"-light"_s) + u".png"_s);
    }
    void setScheme(bool dark) { QApplication::setPalette(appPalette(dark)); QCoreApplication::processEvents(); }

private Q_SLOTS:
    void initTestCase() {
        shotDir_ = qEnvironmentVariable("LANGPREFS_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        qputenv("EXPLORER_DIALOG_CHROME", "translucent"); qputenv("EXPLORER_DIALOG_SHADOW", "0");
        qputenv("EXPLORER_MSGBOX_CHROME", "translucent"); qputenv("EXPLORER_MSGBOX_SHADOW", "0");
        oldPalette_ = QApplication::palette();
        ExplorerLanguage::setCatalogueDirsForTesting({QStringLiteral(APP_QM_DIR)});   // the .qm of the build: the combo offers every language
    }
    void init() {
        qunsetenv("EXPLORERQT_LANG");   // the harness pins it to "system"; the tests that need it set it themselves
        restarts_ = 0;
        Application::setRestartHookForTesting([this] { ++restarts_; });
    }
    void cleanup() {
        closeEverything();
        QCoreApplication::removeTranslator(&translator_);
        Application::setRestartHookForTesting({});
        qunsetenv("EXPLORERQT_LANG");
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
        QApplication::setPalette(oldPalette_);
    }

    // ---- choosing another language asks for the restart ---------------------------------------------------------------------------------------------------
    void anotherLanguageOpensTheBoxWithTwoButtonsAndLaterIsTheDefault() {
        QVERIFY(open());
        QVERIFY(boxes().isEmpty());            // building the page opens nothing
        pick(u"de"_s);
        ExplorerMessageBox* b = waitBox();
        QVERIFY2(b, qPrintable(QString::number(boxes().size())));
        QVERIFY(b->isModal());
        QCOMPARE(buttonTexts(b).size(), 2);
        QCOMPARE(buttonTexts(b), (QStringList{u"Reiniciar agora"_s, u"Reiniciar depois"_s}));   // Windows order: the affirmative one first
        // the default is "depois": the one that has the focus, the declared default and the escape button
        QAbstractButton* later = buttonNamed(b, u"Reiniciar depois"_s);
        QAbstractButton* now = buttonNamed(b, u"Reiniciar agora"_s);
        QVERIFY(later && now);
        QCOMPARE(b->focusWidget(), static_cast<QWidget*>(later));
        QCOMPARE(b->spec().resolvedDefaultId(), b->spec().resolvedEscapeId());
        QCOMPARE(b->button(b->spec().resolvedDefaultId()), later);
        // plain, simple words
        QVERIFY(!b->windowTitle().isEmpty());
        const QString text = b->findChild<QLabel*>(u"explorerMsgText"_s)->text();
        QVERIFY2(text.contains(u"reiniciar"_s) && text.contains(u"idioma"_s), qPrintable(text));
        QCOMPARE(b->findChild<QLabel*>(u"explorerMsgText"_s)->textFormat(), Qt::PlainText);
        // the choice is saved before the question, and the reminder is on the page behind the box
        QCOMPARE(savedKey(), u"de"_s);
        QVERIFY(note()->isVisibleTo(dialog_));
        QCOMPARE(restarts_, 0);
        QTest::keyClick(b->focusWidget(), Qt::Key_Return);   // Enter on the default = later
        QTest::qWait(100);
        QVERIFY(boxes().isEmpty());
        QCOMPARE(restarts_, 0);
    }
    void laterClosesTheBoxKeepsTheChoiceAndTheReminderAndDoesNotRestart() {
        QVERIFY(open());
        pick(u"de"_s);
        ExplorerMessageBox* b = waitBox();
        QVERIFY(b);
        buttonNamed(b, u"Reiniciar depois"_s)->click();
        QTest::qWait(100);
        QVERIFY(boxes().isEmpty());
        QCOMPARE(restarts_, 0);
        QCOMPARE(savedKey(), u"de"_s);
        QCOMPARE(app()->settings().language(), u"de"_s);
        QVERIFY(note()->isVisibleTo(dialog_));
        QVERIFY(dialog_->findChild<QLabel*>(u"languageRestartText"_s)->text().contains(u"próxima abertura"_s));
        QVERIFY(dialog_->findChild<QAbstractButton*>(u"languageRestartButton"_s)->isVisibleTo(dialog_));
        QVERIFY(dialog_->isVisible());
    }
    void nowRestartsOnceThroughTheApplication() {
        QVERIFY(open());
        pick(u"ja"_s);
        ExplorerMessageBox* b = waitBox();
        QVERIFY(b);
        buttonNamed(b, u"Reiniciar agora"_s)->click();
        QTest::qWait(100);
        QCOMPARE(restarts_, 1);
        QVERIFY(boxes().isEmpty());
        QCOMPARE(savedKey(), u"ja"_s);
    }
    void escapeAndTheXAreLater() {
        for(const bool escape : {true, false}) {
            QVERIFY(open());
            pick(u"de"_s);
            ExplorerMessageBox* b = waitBox();
            QVERIFY(b);
            if(escape) QTest::keyClick(b->focusWidget() ? b->focusWidget() : b, Qt::Key_Escape);
            else b->close();   // the X of the frame
            QTest::qWait(100);
            QVERIFY2(boxes().isEmpty(), escape ? "Esc" : "X");
            QCOMPARE(restarts_, 0);
            QCOMPARE(savedKey(), u"de"_s);
            QVERIFY(note()->isVisibleTo(dialog_));
            closeEverything();
        }
    }
    void theInlineRestartButtonStillRestarts() {
        QVERIFY(open());
        pick(u"de"_s);
        QVERIFY(waitBox());
        box()->close();
        QTest::qWait(100);
        dialog_->findChild<QAbstractButton*>(u"languageRestartButton"_s)->click();
        QCOMPARE(restarts_, 1);
    }
    void followTheSystemAsksToo() {
        QVERIFY(open());
        pick(u"system"_s);
        QVERIFY(waitBox());
        QCOMPARE(savedKey(), u"system"_s);
    }

    // ---- when it must not ask -----------------------------------------------------------------------------------------------------------------------------
    void theLanguageAlreadyInUseDoesNotAsk() {
        QVERIFY(open(u"en"_s, QString()));
        pick(u"en"_s);
        QTest::qWait(300);
        QVERIFY(boxes().isEmpty());
        QVERIFY(!note()->isVisibleTo(dialog_));
        closeEverything();
        QVERIFY(open(u"de"_s, u"de"_s));   // running in German, German saved: choosing German again changes nothing
        pick(u"de"_s);
        QTest::qWait(300);
        QVERIFY(boxes().isEmpty());
        QCOMPARE(restarts_, 0);
    }
    void goingBackToTheLanguageInUseDoesNotAskAndHidesTheReminder() {
        QVERIFY(open(u"en"_s));
        pick(u"de"_s);
        QVERIFY(waitBox());
        buttonNamed(box(), u"Reiniciar depois"_s)->click();
        QTest::qWait(100);
        QVERIFY(note()->isVisibleTo(dialog_));
        pick(u"en"_s);                      // back to what is running: nothing to restart
        QTest::qWait(300);
        QVERIFY(boxes().isEmpty());
        QVERIFY(!note()->isVisibleTo(dialog_));
        QCOMPARE(savedKey(), u"en"_s);
    }
    void theEnvironmentVariableWinsAndThenNothingIsAsked() {
        qputenv("EXPLORERQT_LANG", "de");
        QVERIFY(open(u"en"_s));           // the session counts as running in English, the variable says German: the variable still wins, nothing to ask
        pick(u"ja"_s);
        QTest::qWait(300);
        QVERIFY(boxes().isEmpty());       // restarting would change nothing: the variable wins in every session
        QCOMPARE(restarts_, 0);
        closeEverything();
        QVERIFY(open(u"de"_s));           // the usual case: started under the variable
        pick(u"ja"_s);
        QTest::qWait(300);
        QVERIFY(boxes().isEmpty());
        QVERIFY(dialog_->findChild<QLabel*>(u"languageEnvNote"_s)->isVisibleTo(dialog_));   // the existing note stays
        QCOMPARE(savedKey(), u"ja"_s);
    }
    void buildingOrRestoringThePageAsksNothing() {
        QVERIFY(open(u"en"_s, u"de"_s));  // a pending choice from an earlier session: saved German while English runs
        QTest::qWait(400);
        QVERIFY(boxes().isEmpty());
        dialog_->selectPage(u"language"_s);
        dialog_->syncFolderOptions();
        QTest::qWait(200);
        QVERIFY(boxes().isEmpty());
        QCOMPARE(combo()->currentData().toString(), u"de"_s);
    }

    // ---- one box per change, and a new evaluation after each answer ---------------------------------------------------------------------------------------
    void aDoubleSignalOpensOneBox() {
        QVERIFY(open());
        pick(u"de"_s, 3);
        pick(u"ja"_s);                      // another change while the box is still up: still one box
        QTest::qWait(300);
        QCOMPARE(boxes().size(), 1);
        QCOMPARE(int(dialog_->findChildren<ExplorerMessageBox*>().size()), 1);
    }
    void changingAgainAfterTheAnswerAsksAgain() {
        QVERIFY(open());
        pick(u"de"_s);
        QVERIFY(waitBox());
        buttonNamed(box(), u"Reiniciar depois"_s)->click();
        QTest::qWait(150);
        pick(u"ja"_s);                      // another language, the first box already answered
        QVERIFY(waitBox());
        buttonNamed(box(), u"Reiniciar depois"_s)->click();
        QTest::qWait(150);
        pick(u"en"_s);                      // the one in use: no box
        QTest::qWait(250);
        QVERIFY(boxes().isEmpty());
        pick(u"de"_s);                      // and away again: asks again
        QVERIFY(waitBox());
        QCOMPARE(restarts_, 0);
    }
    void closingThePreferencesWithTheBoxOpenDoesNotCrash() {
        QVERIFY(open());
        pick(u"de"_s);
        QVERIFY(waitBox());
        QPointer<ExplorerMessageBox> b = box();
        dialog_->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTest::qWait(200);
        QVERIFY(!dialog_);
        QVERIFY(!b || !b->isVisible());
        QVERIFY(boxes().isEmpty());
        QCOMPARE(restarts_, 0);
        QCOMPARE(savedKey(), u"de"_s);
        // and a new window works as before
        QVERIFY(open());
        pick(u"ja"_s);
        QVERIFY(waitBox());
    }

    // The application palette changes (system theme, or the Tema combo) while the box is up over the Preferences: the dialog skin restyles the Preferences
    // window, the panel of the box (its child) rebuilds its buttons on that, and the skin's walk over allWidgets() must not touch the buttons it deleted.
    void aThemeChangeWithTheBoxOpenDoesNotCrash() {
        QVERIFY(open());
        pick(u"de"_s);
        ExplorerMessageBox* b = waitBox();
        QVERIFY(b);
        for(const bool dark : {true, false, true}) { setScheme(dark); QTest::qWait(100); }
        QCOMPARE(boxes().size(), 1);
        QCOMPARE(buttonTexts(box()).size(), 2);
    }

    // ---- the box is in the language in use, never Portuguese inside English ---------------------------------------------------------------------------------
    void theBoxSpeaksTheLanguageInUse_data() {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<QString>("now");
        QTest::addColumn<QString>("later");
        QTest::addColumn<QString>("mustHave");
        QTest::newRow("en") << "en" << "Restart now" << "Restart later" << "restart";
        QTest::newRow("pt") << "pt" << "Reiniciar agora" << "Reiniciar depois" << "reiniciar";
    }
    void theBoxSpeaksTheLanguageInUse() {
        QFETCH(QString, lang); QFETCH(QString, now); QFETCH(QString, later); QFETCH(QString, mustHave);
        useLanguage(lang);
        QVERIFY(open());
        pick(u"de"_s);
        ExplorerMessageBox* b = waitBox();
        QVERIFY(b);
        QStringList texts = buttonTexts(b); std::sort(texts.begin(), texts.end());
        QStringList want{now, later}; std::sort(want.begin(), want.end());
        QCOMPARE(texts, want);
        QString all = b->windowTitle() + u"\n"_s + b->findChild<QLabel*>(u"explorerMsgText"_s)->text();
        if(auto* info = b->findChild<QLabel*>(u"explorerMsgInformative"_s)) all += u"\n"_s + info->text();
        QVERIFY2(all.contains(mustHave, Qt::CaseInsensitive), qPrintable(all));
        if(lang == u"en"_s) {
            const QRegularExpression portuguese(u"[áàâãéêíóôõúç]|\\b(reiniciar|idioma|programa|agora|depois|novo|aplicar)\\b"_s, QRegularExpression::CaseInsensitiveOption);
            const QString shown = all + u"\n"_s + texts.join(u'\n');
            QVERIFY2(!shown.contains(portuguese), qPrintable(shown));
        }
        // and the page behind it is in that language too
        QCOMPARE(dialog_->findChild<QGroupBox*>()->title().isEmpty(), false);
        QCOMPARE(dialog_->findChild<QAbstractButton*>(u"languageRestartButton"_s)->text(), now);
        for(const bool dark : {false, true}) {
            setScheme(dark);
            QTest::qWait(150);
            shot(b, QStringLiteral("box-%1").arg(lang), dark);
            shot(dialog_, QStringLiteral("page-%1").arg(lang), dark);
        }
    }

    // ---- text fit, light and dark, in both languages: the page and the box -----------------------------------------------------------------------------------
    void textFitMatrix() {
        QStringList problems;
        for(const QString& lang : {u"pt"_s, u"en"_s}) {
            useLanguage(lang);
            for(const bool dark : {true, false}) {
                setScheme(dark);
                const QString tag = lang + (dark ? u" dark"_s : u" light"_s);
                if(!open()) { problems << tag + u" not exposed"_s; continue; }
                pick(u"de"_s);
                ExplorerMessageBox* b = waitBox();
                if(!b) { problems << tag + u": no box"_s; closeEverything(); continue; }
                TextFit::Audit boxAudit(tag + u" box"_s);
                boxAudit.run(b);
                for(const auto& issue : boxAudit.issues()) problems << issue.str();
                problems += TextFit::screenLimitProblems(boxAudit.limited(), {}, 0);
                // the box shows both buttons whole, inside its frame
                for(QAbstractButton* x : b->panel()->buttons())
                    if(!b->rect().contains(QRect(x->mapTo(b, QPoint(0, 0)), x->size()))) problems << tag + u": button "_s + x->text() + u" outside the box"_s;
                // contrast of the box texts
                const QImage img = b->grab().toImage().convertToFormat(QImage::Format_ARGB32);
                QHash<QRgb, int> hist;
                for(int y = img.height() / 4; y < img.height() * 3 / 4; ++y) for(int x = img.width() / 4; x < img.width() * 3 / 4; ++x) ++hist[img.pixel(x, y)];
                QColor bg; int best = -1;
                for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) if(it.value() > best) { best = it.value(); bg = QColor::fromRgba(it.key()); }
                double top = 0;
                for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) top = std::max(top, contrastOf(QColor::fromRgba(it.key()), bg));
                if(top < 4.5) problems << tag + QStringLiteral(": box text contrast %1:1 < 4.5").arg(top, 0, 'f', 2);
                buttonNamed(b, stripped(buttonTexts(b).first()))->click();
                QTest::qWait(150);
                closeEverything();
                // the page (with the reminder visible)
                if(!open(u"en"_s, u"de"_s)) { problems << tag + u" page not exposed"_s; continue; }
                note()->setVisible(true);
                QTest::qWait(60);
                TextFit::Audit pageAudit(tag + u" page"_s);
                pageAudit.run(dialog_);
                for(const auto& issue : pageAudit.issues()) problems << issue.str();
                problems += TextFit::screenLimitProblems(pageAudit.limited(), {}, 0);
                closeEverything();
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
    }
    void aMirroredLayoutFits() {
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
        for(const QString& lang : {u"pt"_s, u"en"_s}) {
            useLanguage(lang);
            QVERIFY(open());
            pick(u"ar"_s);
            ExplorerMessageBox* b = waitBox();
            QVERIFY(b);
            QStringList problems;
            TextFit::Audit boxAudit(lang + u" rtl box"_s);
            boxAudit.run(b);
            for(const auto& issue : boxAudit.issues()) problems << issue.str();
            QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
            shot(b, QStringLiteral("box-rtl-%1").arg(lang), false);
            buttonNamed(b, stripped(buttonTexts(b).first()))->click();
            QTest::qWait(150);
            TextFit::Audit pageAudit(lang + u" rtl page"_s);
            pageAudit.run(dialog_);
            for(const auto& issue : pageAudit.issues()) problems << issue.str();
            QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
            shot(dialog_, QStringLiteral("page-rtl-%1").arg(lang), false);
            closeEverything();
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("XDG_STATE_HOME", (home.path() + QStringLiteral("/.local/state")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("EXPLORERQT_LANG", "system");   // with LC_ALL=C: the source language (Portuguese); each test sets what it needs
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("langprefs-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    LangPrefsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_langprefs.moc"
