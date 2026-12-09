// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "application.h"
#include "explorerappicon.h"
#include "exploreraboutdialog.h"
#include "explorerorigindata.h"
#include "explorertheme.h"
#include "mainwindow.h"

#include <QAction>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPainter>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScreen>
#include <QSvgRenderer>
#include <QStandardPaths>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QTranslator>
#include <QtTest>

using namespace Qt::StringLiterals;

namespace {

template<typename Check>
void inspectAbout(Check check) {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(directory.path().toUtf8().constData()));
    auto* action = window.findChild<QAction*>(u"actionAbout"_s);
    QVERIFY(action);
    QVERIFY(action->isEnabled());
    bool inspected = false;
    QTimer::singleShot(0, &window, [&] {
        auto* dialog = qobject_cast<ExplorerAboutDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        const auto close = qScopeGuard([&] { dialog->reject(); });
        QCOMPARE(dialog->objectName(), u"AboutDialog"_s);
        inspected = true;
        check(dialog);
    });
    action->trigger();
    QVERIFY(inspected);
}

QString plain(const QTextBrowser* b) { return b->toPlainText(); }
QString num(qlonglong n) { return QLocale().toString(n); }
QString pct(double v) { return QLocale().toString(v, 'f', 1); }

double ratio(const QColor& a, const QColor& b) { return ExplorerAboutDialog::contrastRatio(a, b); }

// Background = the commonest colour of the picture; ink = the pixel that contrasts most with it.
struct Ink { QColor background, ink; double contrast = 0; int inkPixels = 0; };
Ink measure(const QImage& img) {
    QHash<QRgb, int> count;
    for(int y = 0; y < img.height(); ++y)
        for(int x = 0; x < img.width(); ++x) ++count[img.pixel(x, y)];
    QRgb bg = 0;
    int best = -1;
    for(auto it = count.cbegin(); it != count.cend(); ++it) if(it.value() > best) { best = it.value(); bg = it.key(); }
    Ink r;
    r.background = QColor::fromRgb(bg);
    for(auto it = count.cbegin(); it != count.cend(); ++it) {
        const double c = ratio(QColor::fromRgb(it.key()), r.background);
        if(c > r.contrast) { r.contrast = c; r.ink = QColor::fromRgb(it.key()); }
        if(c >= 3.0) r.inkPixels += it.value();
    }
    return r;
}

// The application icon as QtSvg can draw it (packaging/icons/qt/explorerqt.svg, derived from packaging/icons/explorerqt.svg) at a device size: the reference
// the window icon and the About logo are compared with. Nothing here goes through the app's own icon code.
QImage packagedIcon(const QSize& size) {
    QSvgRenderer renderer(QStringLiteral(EXPLORER_APP_ICON_SVG));
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    renderer.render(&painter);
    return image;
}

// Mean absolute difference per channel (0..255) of two pictures of the same size, over premultiplied ARGB.
double meanDifference(const QImage& a, const QImage& b) {
    const QImage x = a.convertToFormat(QImage::Format_ARGB32_Premultiplied), y = b.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if(x.size() != y.size()) return 1e9;
    qint64 sum = 0;
    for(int row = 0; row < x.height(); ++row) {
        const uchar* p = x.constScanLine(row);
        const uchar* q = y.constScanLine(row);
        for(int i = 0; i < x.width() * 4; ++i) sum += qAbs(int(p[i]) - int(q[i]));
    }
    return double(sum) / (double(x.width()) * x.height() * 4);
}

// The artwork this icon replaced (a yellow folder with a blue disc and an arrow), kept here only as the negative control of the check above.
QByteArray formerAppIconSvg() {
    return QByteArray(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"256\" height=\"256\" viewBox=\"0 0 256 256\">\n"
        "  <defs>\n"
        "    <linearGradient id=\"back\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">\n"
        "      <stop offset=\"0\" stop-color=\"#e0a82e\"/><stop offset=\"1\" stop-color=\"#c88a12\"/>\n"
        "    </linearGradient>\n"
        "    <linearGradient id=\"front\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\">\n"
        "      <stop offset=\"0\" stop-color=\"#ffd662\"/><stop offset=\"1\" stop-color=\"#f2b930\"/>\n"
        "    </linearGradient>\n"
        "  </defs>\n"
        "  <path d=\"M24 56a14 14 0 0 1 14-14h58l22 24h98a14 14 0 0 1 14 14v112a14 14 0 0 1-14 14H38a14 14 0 0 1-14-14z\" fill=\"url(#back)\"/>\n"
        "  <rect x=\"24\" y=\"92\" width=\"208\" height=\"122\" rx=\"14\" fill=\"url(#front)\"/>\n"
        "  <rect x=\"44\" y=\"112\" width=\"70\" height=\"14\" rx=\"7\" fill=\"#fff\" opacity=\".55\"/>\n"
        "  <circle cx=\"196\" cy=\"168\" r=\"26\" fill=\"#0f6cbd\"/>\n"
        "  <path d=\"M184 168h24m-10-10 10 10-10 10\" fill=\"none\" stroke=\"#fff\" stroke-width=\"6\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>\n"
        "</svg>\n"
        "\n");
}

// The icon of 0.2.1 to 0.2.5 (a folder with a Tux-style penguin), kept here only as a second negative control of the check below.
QByteArray penguinAppIconSvg() {
    return QByteArray(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!-- SPDX-License-Identifier: GPL-2.0-or-later -->\n"
        "<!-- Application icon of ExplorerQt, provided by the project owner; the penguin is a Tux-style rendition (Tux was created by Larry Ewing). -->\n"
        "<svg width=\"512\" height=\"512\" viewBox=\"0 0 120 120\" fill=\"none\" xmlns=\"http://www.w3.org/2000/svg\">\n"
        "  <defs>\n"
        "    <linearGradient id=\"folderBack\" x1=\"60\" y1=\"17\" x2=\"60\" y2=\"102\" gradientUnits=\"userSpaceOnUse\">\n"
        "      <stop offset=\"0\" stop-color=\"#E3A100\"/>\n"
        "      <stop offset=\"1\" stop-color=\"#C98700\"/>\n"
        "    </linearGradient>\n"
        "\n"
        "    <linearGradient id=\"folderFront\" x1=\"60\" y1=\"27\" x2=\"60\" y2=\"102\" gradientUnits=\"userSpaceOnUse\">\n"
        "      <stop offset=\"0\" stop-color=\"#F7D564\"/>\n"
        "      <stop offset=\"1\" stop-color=\"#F4C433\"/>\n"
        "    </linearGradient>\n"
        "\n"
        "    <linearGradient id=\"penguinBody\" x1=\"60\" y1=\"55\" x2=\"60\" y2=\"105\" gradientUnits=\"userSpaceOnUse\">\n"
        "      <stop offset=\"0\" stop-color=\"#2D323A\"/>\n"
        "      <stop offset=\"1\" stop-color=\"#171A1F\"/>\n"
        "    </linearGradient>\n"
        "\n"
        "    <linearGradient id=\"penguinBelly\" x1=\"60\" y1=\"66\" x2=\"60\" y2=\"95\" gradientUnits=\"userSpaceOnUse\">\n"
        "      <stop offset=\"0\" stop-color=\"#FFFFFF\"/>\n"
        "      <stop offset=\"1\" stop-color=\"#ECECEC\"/>\n"
        "    </linearGradient>\n"
        "\n"
        "    <linearGradient id=\"beak\" x1=\"60\" y1=\"69\" x2=\"60\" y2=\"75\" gradientUnits=\"userSpaceOnUse\">\n"
        "      <stop offset=\"0\" stop-color=\"#F9C23C\"/>\n"
        "      <stop offset=\"1\" stop-color=\"#EAA51A\"/>\n"
        "    </linearGradient>\n"
        "\n"
        "    <linearGradient id=\"feet\" x1=\"60\" y1=\"98\" x2=\"60\" y2=\"106\" gradientUnits=\"userSpaceOnUse\">\n"
        "      <stop offset=\"0\" stop-color=\"#F6B93A\"/>\n"
        "      <stop offset=\"1\" stop-color=\"#E49811\"/>\n"
        "    </linearGradient>\n"
        "  </defs>\n"
        "\n"
        "  <!-- Folder back -->\n"
        "  <path\n"
        "    d=\"M8 24C8 20.134 11.134 17 15 17H49C52.3 17 54.7 18.2 57.2 20.8L63 27H106C109.866 27 113 30.134 113 34V46H8V24Z\"\n"
        "    fill=\"url(#folderBack)\"\n"
        "  />\n"
        "\n"
        "  <!-- Folder front -->\n"
        "  <path\n"
        "    d=\"M8 39C8 35.134 11.134 32 15 32H50C53.2 32 55.5 31 58 28.5L61.5 25H105C108.866 25 112 28.134 112 32V96C112 99.866 108.866 103 105 103H15C11.134 103 8 99.866 8 96V39Z\"\n"
        "    fill=\"url(#folderFront)\"\n"
        "  />\n"
        "\n"
        "  <!-- Penguin body -->\n"
        "  <ellipse cx=\"60\" cy=\"78.5\" rx=\"25\" ry=\"29.5\" fill=\"url(#penguinBody)\"/>\n"
        "\n"
        "  <!-- Penguin wings -->\n"
        "  <ellipse cx=\"44.5\" cy=\"79\" rx=\"9.5\" ry=\"20\" fill=\"#1B73B8\"/>\n"
        "  <ellipse cx=\"75.5\" cy=\"79\" rx=\"9.5\" ry=\"20\" fill=\"#1B73B8\"/>\n"
        "\n"
        "  <!-- Penguin belly -->\n"
        "  <ellipse cx=\"60\" cy=\"84\" rx=\"16.5\" ry=\"20\" fill=\"url(#penguinBelly)\"/>\n"
        "\n"
        "  <!-- Eyes -->\n"
        "  <ellipse cx=\"53.5\" cy=\"63.5\" rx=\"5.5\" ry=\"7\" fill=\"white\"/>\n"
        "  <ellipse cx=\"66.5\" cy=\"63.5\" rx=\"5.5\" ry=\"7\" fill=\"white\"/>\n"
        "  <circle cx=\"54.5\" cy=\"64.5\" r=\"2.1\" fill=\"#202020\"/>\n"
        "  <circle cx=\"65.5\" cy=\"64.5\" r=\"2.1\" fill=\"#202020\"/>\n"
        "\n"
        "  <!-- Beak -->\n"
        "  <path\n"
        "    d=\"M60 68.5C56.5 68.5 53.5 69.4 50.8 71.1C53 74 56.2 75.7 60 75.7C63.8 75.7 67 74 69.2 71.1C66.5 69.4 63.5 68.5 60 68.5Z\"\n"
        "    fill=\"url(#beak)\"\n"
        "  />\n"
        "\n"
        "  <!-- Feet -->\n"
        "  <ellipse cx=\"49.5\" cy=\"102.5\" rx=\"10.5\" ry=\"4.8\" fill=\"url(#feet)\"/>\n"
        "  <ellipse cx=\"70.5\" cy=\"102.5\" rx=\"10.5\" ry=\"4.8\" fill=\"url(#feet)\"/>\n"
        "</svg>");
}

// What distinguishes the current picture (a yellow folder whose blue handle is a penguin's face: two eyes, a beak, two legs) from the former ones:
// probe points at fixed places of the 1200 x 1200 drawing. The gap between the legs is folder yellow, not blue: a renderer that ignores the
// clip path of the owner's file (QtSvg) paints a blue rectangle there. `image` is a square picture of the whole icon.
bool looksLikeTheFolderWithThePenguinFace(const QImage& image, QString* why) {
    const auto at = [&](double x, double y) { return image.pixelColor(int(x / 1200.0 * image.width()), int(y / 1200.0 * image.height())); };
    const QColor handle = at(600, 690), eye = at(430, 720), pupil = at(510, 720), beak = at(600, 800), gap = at(600, 960), leg = at(330, 1000),
                 folder = at(160, 600), below = at(600, 1045);
    const auto near = [](const QColor& c, int r, int g, int b, int tol) { return qAbs(c.red() - r) <= tol && qAbs(c.green() - g) <= tol && qAbs(c.blue() - b) <= tol; };
    const bool ok = near(handle, 0x14, 0x8B, 0xD9, 30) && near(eye, 0xF8, 0xF8, 0xF8, 20) && pupil.lightness() < 80 && near(beak, 0xF2, 0xA2, 0x0C, 40)
        && near(gap, 0xFF, 0xC6, 0x34, 40) && near(leg, 0x06, 0x76, 0xD1, 40) && near(folder, 0xFF, 0xD0, 0x50, 40) && below.alpha() < 32;
    if(!ok && why)
        *why = QStringLiteral("handle %1 eye %2 pupil %3 beak %4 gap %5 leg %6 folder %7 below-alpha %8")
                   .arg(handle.name(), eye.name(), pupil.name(), beak.name(), gap.name(), leg.name(), folder.name()).arg(below.alpha());
    return ok;
}

QImage renderSvg(const QByteArray& svg) {
    QSvgRenderer renderer(svg);
    QImage image(256, 256, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    renderer.render(&painter);
    return image;
}

class UrlSink : public QObject {
    Q_OBJECT
public:
    QList<QUrl> urls;
public Q_SLOTS:
    void record(const QUrl& u) { urls << u; }
};

QStringList hrefs(const QString& html) {
    QStringList out;
    static const QRegularExpression re(u"href=\"([^\"]*)\""_s);
    auto it = re.globalMatch(html);
    while(it.hasNext()) out << it.next().captured(1);
    return out;
}

void setScheme(bool dark) {
    PCManFM::ExplorerTheme::apply(dark ? PCManFM::ThemePreference::Dark : PCManFM::ThemePreference::Light);
    QCoreApplication::processEvents();
    QTest::qWait(60);
    QCoreApplication::processEvents();
}

bool pageIsDark(ExplorerAboutDialog* d, ExplorerAboutDialog::Page p) {
    return measure(d->browser(p)->viewport()->grab().toImage()).background.lightness() < 128;
}

}  // namespace

class AboutTest : public QObject {
    Q_OBJECT

    const QString artifacts = qEnvironmentVariable("EXPLORER_ABOUT_ARTIFACTS");   // optional captures: about-<scheme>-<page>-dpr<n>.png

private Q_SLOTS:
    void init() { setScheme(false); }

    void headerHasNameVersionAndDescription() {
        inspectAbout([](ExplorerAboutDialog* d) {
            QCOMPARE(d->findChild<QLabel*>(u"aboutName"_s)->text(), u"ExplorerQt"_s);
            QCOMPARE(QCoreApplication::applicationVersion(), QStringLiteral(EXPECTED_FORK_VERSION));
            const QString version = d->findChild<QLabel*>(u"aboutVersion"_s)->text();
            QVERIFY2(version.contains(QStringLiteral(EXPECTED_FORK_VERSION)), qPrintable(version));
            if(!ExplorerAboutDialog::buildCommit().isEmpty()) QVERIFY2(version.contains(ExplorerAboutDialog::buildCommit()), qPrintable(version));
            else QVERIFY(!version.contains(u"commit"_s));
            const QString description = d->findChild<QLabel*>(u"aboutDescription"_s)->text();
            for(const char* word : {"nativo", "Linux", "Qt Widgets"}) QVERIFY2(description.contains(QLatin1String(word)), qPrintable(description));
            // w41: the description does not call the product by a brand (docs/fidelity/brand-text.md); the trademark notice of the first page does name it
            QVERIFY2(!description.contains(u"Windows"_s) && !description.contains(u"Explorador"_s), qPrintable(description));
            QVERIFY(d->windowTitle().contains(u"ExplorerQt"_s));
            QVERIFY(d->hasTitleStrip());   // the Windows 11 frame of the app's small dialogs
        });
    }

    void hasThePagesAboutOriginAndLicences() {
        inspectAbout([](ExplorerAboutDialog* d) {
            QTabWidget* tabs = d->tabs();
            QCOMPARE(tabs->count(), 3);
            QCOMPARE(tabs->tabText(0), u"Sobre"_s);
            QCOMPARE(tabs->tabText(1), u"Origem e créditos"_s);
            QCOMPARE(tabs->tabText(2), u"Licenças"_s);
            for(int i = 0; i < 3; ++i) QVERIFY(d->browser(ExplorerAboutDialog::Page(i))->isReadOnly());
            const QString about = plain(d->browser(ExplorerAboutDialog::PageAbout));
            QVERIFY(about.contains(u"independente"_s) && about.contains(u"Microsoft"_s));
            QVERIFY(about.contains(u"marcas"_s));
            QVERIFY(about.contains(u"https://github.com/Grekto-dev/ExplorerQt"_s));
            QVERIFY(about.contains(QStringLiteral(EXPECTED_FORK_VERSION)));
            QVERIFY(about.contains(u"ícones do Windows"_s, Qt::CaseInsensitive));
            QVERIFY(about.contains(u"não vão em nenhum pacote"_s));
        });
    }

    void originStatesTheMeasuredNumbers() {
        using namespace ExplorerOriginData;
        inspectAbout([](ExplorerAboutDialog* d) {
            const QString o = plain(d->browser(ExplorerAboutDialog::PageOrigin));
            for(const char* word : {"PCManFM-Qt", "libfm-qt", "LXQt", "Hong Jen Yee (PCMan)", "tsujan", "derivado", "AUTHORS", "git blame", "docs/ORIGIN.md"})
                QVERIFY2(o.contains(QString::fromUtf8(word)), word);
            // every figure of the measurement comes from the generated header, none is computed here or at run time
            for(const QString& n : {QString::fromLatin1(kBaseTag), QString::fromLatin1(kBaseCommit), QString::fromLatin1(kMeasuredAt), num(kHeadLines), num(kHeadFiles),
                                    num(kBaseLines), num(kBuiltFiles), num(kBuiltLines), num(kFilesNew), num(kFilesRewritten), num(kFilesRemoved), num(kFilesUnchanged),
                                    num(kTestFiles), num(kTestLines), num(kCtestEntries), num(kPatches), num(kPatchAdded), num(kPatchRemoved), num(kUpstreamAuthorNames),
                                    QString(pct(kPctNewLines) + u" %"_s), QString(pct(kPctOriginalOfHead) + u" %"_s), QString(pct(kPctBaseSurviving) + u" %"_s), QString(pct(kPctNewBuilt) + u" %"_s)})
                QVERIFY2(o.contains(n), qPrintable(n));
            // honest by construction: the summary sentence is only there while the numbers support it
            QVERIFY(kPctNewLines + kPctOriginalOfHead > 99.9 && kPctNewLines + kPctOriginalOfHead < 100.1);
            QVERIFY(o.contains(u"acrescentou muito mais código do que reescreveu"_s) == (kPctBaseSurviving > 50.0));
            QVERIFY(!o.contains(u"quase por inteiro"_s) && !o.contains(u"totalmente reescrito"_s));
            for(const char* p : {"0001:", "0002:", "0003:", "0004:", "0005:"}) QVERIFY2(o.contains(QLatin1String(p)), p);
            for(const char* c : {"Qt 6 (LGPL-3.0)", "Fluent System Icons (MIT", "Selawik (SIL OFL 1.1"}) QVERIFY2(o.contains(QLatin1String(c)), c);
            QVERIFY(o.contains(u"https://github.com/lxqt/pcmanfm-qt"_s));
            QVERIFY(o.contains(u"https://github.com/lxqt/libfm-qt"_s));
        });
    }

    void licencesAreExactlyTheOnesOfTheFiles() {
        inspectAbout([](ExplorerAboutDialog* d) {
            const QString l = plain(d->browser(ExplorerAboutDialog::PageLicenses));
            QVERIFY(l.contains(u"GPL-2.0-or-later"_s));
            QVERIFY(l.contains(u"versão 2 ou, a seu critério, qualquer versão posterior"_s));
            QVERIFY(l.contains(u"SEM NENHUMA GARANTIA"_s));
            for(const char* c : {"LGPL-2.1-or-later", "LGPL-3.0-only", "MIT", "SIL OFL 1.1", "Unicode/ICU", "THIRD_PARTY_NOTICES.md", "Microsoft Corporation"})
                QVERIFY2(l.contains(QLatin1String(c)), c);
            QVERIFY(l.contains(u"não tem afiliação"_s));
        });
    }

    void linksOpenOnlyFromTheAllowListAndOnlyThroughTheDesktop() {
        UrlSink sink;
        for(const char* s : {"https", "http", "file"}) QDesktopServices::setUrlHandler(QLatin1String(s), &sink, "record");
        const auto restore = qScopeGuard([] { for(const char* s : {"https", "http", "file"}) QDesktopServices::unsetUrlHandler(QLatin1String(s)); });
        inspectAbout([&](ExplorerAboutDialog* d) {
            QStringList all;
            for(int i = 0; i < 3; ++i) all << hrefs(d->browser(ExplorerAboutDialog::Page(i))->toHtml());
            QVERIFY(!all.isEmpty());
            for(const QString& h : std::as_const(all)) QVERIFY2(ExplorerAboutDialog::isAllowedLink(QUrl(h)), qPrintable(h));
            for(const char* must : {"https://github.com/Grekto-dev/ExplorerQt", "https://github.com/lxqt/pcmanfm-qt", "https://github.com/lxqt/libfm-qt"})
                QVERIFY2(all.contains(QLatin1String(must)), must);
            // a REAL click on the project link of the About page
            d->show();
            d->tabs()->setCurrentIndex(0);
            QTextBrowser* b = d->browser(ExplorerAboutDialog::PageAbout);
            QPoint where;
            for(int y = 0; y < b->viewport()->height() && where.isNull(); y += 3)
                for(int x = 0; x < b->viewport()->width(); x += 4)
                    if(b->anchorAt(QPoint(x, y)) == u"https://github.com/Grekto-dev/ExplorerQt"_s) { where = QPoint(x, y); break; }
            QVERIFY2(!where.isNull(), "the project link is not visible on the About page");
            QSignalSpy opened(d, &ExplorerAboutDialog::linkOpened);
            QTest::mouseClick(b->viewport(), Qt::LeftButton, Qt::NoModifier, where);
            QCOMPARE(opened.size(), 1);
            QCOMPARE(sink.urls, QList<QUrl>{QUrl(u"https://github.com/Grekto-dev/ExplorerQt"_s)});
            // anything else is ignored: other hosts, http, file:, javascript:, look-alike paths, a command
            sink.urls.clear();
            for(const char* bad : {"http://github.com/Grekto-dev/ExplorerQt", "https://example.com/", "https://github.com/Grekto-dev/ExplorerQt/../x",
                                   "file:///etc/passwd", "javascript:alert(1)", "https://github.com/lxqt/pcmanfm-qt?x=1", "ssh://host/", "/usr/bin/xterm", "exec:xterm"}) {
                d->activateLink(QUrl(QString::fromLatin1(bad)));
                QMetaObject::invokeMethod(b, "anchorClicked", Qt::DirectConnection, Q_ARG(QUrl, QUrl(QString::fromLatin1(bad))));
            }
            QCOMPARE(opened.size(), 1);
            QVERIFY(sink.urls.isEmpty());
            for(int i = 0; i < 3; ++i) {
                QVERIFY(!d->browser(ExplorerAboutDialog::Page(i))->openLinks());
                QVERIFY(!d->browser(ExplorerAboutDialog::Page(i))->openExternalLinks());
            }
        });
    }

    void readableInBothSchemesAndFollowsTheSchemeLive() {
        for(const bool dark : {false, true}) {
            setScheme(dark);
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(directory.path().toUtf8().constData()));
            ExplorerAboutDialog d(&window);
            d.show();
            QVERIFY(QTest::qWaitForWindowExposed(&d));
            QTest::qWait(60);
            for(int i = 0; i < 3; ++i) {
                d.tabs()->setCurrentIndex(i);
                QCoreApplication::processEvents();
                const Ink ink = measure(d.browser(ExplorerAboutDialog::Page(i))->viewport()->grab().toImage());
                QVERIFY2(ink.inkPixels > 200, qPrintable(u"page %1 has no text pixels"_s.arg(i)));
                QVERIFY2(ink.contrast >= 4.5, qPrintable(u"dark=%1 page %2: ink %3 on %4 = %5:1"_s.arg(dark).arg(i).arg(ink.ink.name(), ink.background.name()).arg(ink.contrast)));
                QCOMPARE(ink.background.lightness() < 128, dark);   // the page follows the scheme
                if(!artifacts.isEmpty())
                    QVERIFY(d.grab().save(QDir(artifacts).filePath(u"about-%1-%2-dpr%3.png"_s.arg(dark ? u"dark"_s : u"light"_s).arg(i).arg(d.devicePixelRatioF()))));
            }
            // the link colour actually used is readable on the page background (WCAG AA for normal text)
            const QColor base = d.browser(ExplorerAboutDialog::PageAbout)->palette().color(QPalette::Base);
            const QColor chosen = ExplorerAboutDialog::readableLink(dark ? QColor(0x60, 0xcd, 0xff) : QColor(0x00, 0x67, 0xc0), base);
            QVERIFY2(ratio(chosen, base) >= 4.5, qPrintable(QString::number(ratio(chosen, base))));
            // flip the scheme while the dialog is open: the pages re-render
            d.tabs()->setCurrentIndex(0);
            setScheme(!dark);
            QTRY_COMPARE(pageIsDark(&d, ExplorerAboutDialog::PageAbout), !dark);
            const Ink flipped = measure(d.browser(ExplorerAboutDialog::PageAbout)->viewport()->grab().toImage());
            QVERIFY2(flipped.contrast >= 4.5, qPrintable(QString::number(flipped.contrast)));
            if(!artifacts.isEmpty())
                QVERIFY(d.grab().save(QDir(artifacts).filePath(u"about-flipped-to-%1-dpr%2.png"_s.arg(dark ? u"light"_s : u"dark"_s).arg(d.devicePixelRatioF()))));
        }
    }

    void liveSchemeEqualsAFreshWindowOfThatScheme() {
        setScheme(false);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(directory.path().toUtf8().constData()));
        QImage live;
        {
            ExplorerAboutDialog d(&window);
            d.show();
            QVERIFY(QTest::qWaitForWindowExposed(&d));
            setScheme(true);
            QTRY_VERIFY(pageIsDark(&d, ExplorerAboutDialog::PageAbout));
            d.tabs()->setCurrentIndex(1);
            QTest::qWait(60);
            live = d.browser(ExplorerAboutDialog::PageOrigin)->viewport()->grab().toImage();
        }
        ExplorerAboutDialog fresh(&window);
        fresh.show();
        QVERIFY(QTest::qWaitForWindowExposed(&fresh));
        fresh.tabs()->setCurrentIndex(1);
        QTest::qWait(60);
        const QImage ref = fresh.browser(ExplorerAboutDialog::PageOrigin)->viewport()->grab().toImage();
        QCOMPARE(live.size(), ref.size());
        int worst = 0;
        for(int y = 0; y < live.height(); ++y)
            for(int x = 0; x < live.width(); ++x) {
                const QColor a = live.pixelColor(x, y), b = ref.pixelColor(x, y);
                worst = std::max({worst, std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
            }
        QVERIFY2(worst <= 4, qPrintable(QString::number(worst)));
    }

    void nothingIsClippedAtThisScale() {
        inspectAbout([](ExplorerAboutDialog* d) {
            QVERIFY(d->isVisible());
            const QRect avail = d->screen()->availableGeometry();
            const QSize outer = d->outerSize();
            // the dialog fits the screen (the screen caps its size; it never cuts a label)
            QVERIFY2(outer.width() <= avail.width() + 2 * 24 + 4, qPrintable(u"%1 > %2"_s.arg(outer.width()).arg(avail.width())));
            for(auto* label : d->findChildren<QLabel*>()) {
                if(!label->isVisibleTo(d) || label->text().isEmpty()) continue;
                if(label->wordWrap()) QVERIFY2(label->heightForWidth(label->width()) <= label->height() + 1, qPrintable(label->objectName()));
                else QVERIFY2(label->sizeHint().width() <= label->width() + 1, qPrintable(label->objectName() + u" "_s + label->text()));
            }
            QTabBar* bar = d->tabs()->tabBar();
            for(int i = 0; i < bar->count(); ++i)
                QVERIFY2(bar->tabRect(i).width() >= QFontMetrics(bar->font()).horizontalAdvance(bar->tabText(i)), qPrintable(bar->tabText(i)));
            QVERIFY(bar->tabRect(bar->count() - 1).right() <= bar->width() + 1);
        });
    }

    void englishComesFromTheTranslationFile() {
        QTranslator translator;
        QVERIFY2(translator.load(u"pcmanfm-qt_en"_s, QStringLiteral(EXPLORER_QM_DIR)), "pcmanfm-qt_en.qm is missing from the build tree");
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        inspectAbout([](ExplorerAboutDialog* d) {
            QCOMPARE(d->tabs()->tabText(0), u"About"_s);
            QCOMPARE(d->tabs()->tabText(1), u"Origin and credits"_s);
            QCOMPARE(d->tabs()->tabText(2), u"Licenses"_s);
            const QString about = plain(d->browser(ExplorerAboutDialog::PageAbout)), origin = plain(d->browser(ExplorerAboutDialog::PageOrigin)),
                          lic = plain(d->browser(ExplorerAboutDialog::PageLicenses));
            QVERIFY2(about.contains(u"independent project"_s), qPrintable(about));
            QVERIFY2(origin.contains(u"derivative (fork) of PCManFM-Qt"_s), qPrintable(origin));
            QVERIFY2(lic.contains(u"WITHOUT ANY WARRANTY"_s), qPrintable(lic));
            QVERIFY(d->findChild<QLabel*>(u"aboutDescription"_s)->text().contains(u"native file manager for Linux"_s));
            const QRegularExpression portuguese(u"não|são|você|ícones|Licença|código"_s);
            for(const QString& t : {about, origin, lic}) QVERIFY2(!t.contains(portuguese), qPrintable(t.mid(std::max<qsizetype>(0, t.indexOf(portuguese) - 20), 60)));
        });
    }

    // The page says nothing about the translations having been made by an AI model: that is in the public documents, not in the interface.
    void theAboutPageHasNoTranslationNotice() {
        for(const bool english : {false, true}) {
            QTranslator translator;
            if(english) {
                QVERIFY(translator.load(u"pcmanfm-qt_en"_s, QStringLiteral(EXPLORER_QM_DIR)));
                QVERIFY(QCoreApplication::installTranslator(&translator));
            }
            const auto remove = qScopeGuard([&] { if(english) QCoreApplication::removeTranslator(&translator); });
            inspectAbout([](ExplorerAboutDialog* d) {
                for(int i = 0; i < 3; ++i) {
                    const QString t = plain(d->browser(ExplorerAboutDialog::Page(i)));
                    for(const char* word : {"AI model", "native speakers", "modelo de IA", "inteligência artificial", "Translations other than", "Traduções"})
                        QVERIFY2(!t.contains(QLatin1String(word), Qt::CaseInsensitive), word);
                }
            });
        }
    }

    // The icon of the application is the owner's folder whose blue handle is a penguin's face (packaging/icons/explorerqt.svg); the program
    // compiles in packaging/icons/qt/explorerqt.svg, the same drawing with its clip path flattened for QtSvg.
    void theAppIconIsThePackagedArtwork() {
        for(const int edge : {16, 32, 48, 256}) {
            const QImage got = PCManFM::ExplorerAppIcon::icon().pixmap(QSize(edge, edge), 1.0).toImage();
            QCOMPARE(got.size(), QSize(edge, edge));
            const double diff = meanDifference(got, packagedIcon(QSize(edge, edge)));
            QVERIFY2(diff < 1.5, qPrintable(u"edge %1: mean difference %2"_s.arg(edge).arg(diff)));
        }
        QString why;
        QVERIFY2(looksLikeTheFolderWithThePenguinFace(PCManFM::ExplorerAppIcon::icon().pixmap(QSize(256, 256), 1.0).toImage(), &why), qPrintable(why));
        // controls: the check does tell the former artworks (0.2.0: folder with a blue disc and an arrow; 0.2.1-0.2.5: folder with a penguin)
        // from the new one, and so does the owner's file drawn by QtSvg as it is (clip path skipped: a blue rectangle between the legs)
        for(const QByteArray& former : {formerAppIconSvg(), penguinAppIconSvg()}) {
            QVERIFY(QSvgRenderer(former).isValid());
            QVERIFY(!looksLikeTheFolderWithThePenguinFace(renderSvg(former), nullptr));
        }
        QFile owners(QStringLiteral(EXPLORER_APP_ICON_PACKAGED_SVG));
        QVERIFY(owners.open(QIODevice::ReadOnly));
        const QByteArray ownersBytes = owners.readAll();
        QVERIFY(ownersBytes.contains("clip-path=\"url(#handle)\""));
        QVERIFY(!looksLikeTheFolderWithThePenguinFace(renderSvg(ownersBytes), nullptr));
        // the file the packages install is the very resource the program draws (byte for byte)
        QFile resource(PCManFM::ExplorerAppIcon::resourcePath()), packaged(QStringLiteral(EXPLORER_APP_ICON_SVG));
        QVERIFY(resource.open(QIODevice::ReadOnly) && packaged.open(QIODevice::ReadOnly));
        QCOMPARE(resource.readAll(), packaged.readAll());
    }

    void theWindowsOfTheAppCarryTheAppIconNotAFolder() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(directory.path().toUtf8().constData()));
        QDialog plain;   // every other top level (dialogs, the file dialog's title icon) inherits the application's icon
        const QList<QPair<QString, QIcon>> icons = {{u"application"_s, QGuiApplication::windowIcon()}, {u"main window"_s, window.windowIcon()},
                                                   {u"plain dialog"_s, plain.windowIcon()}};
        for(const auto& [what, icon] : icons) {
            QVERIFY2(!icon.isNull(), qPrintable(what));
            for(const int edge : {16, 32, 48, 256}) {
                const QImage got = icon.pixmap(QSize(edge, edge), 1.0).toImage();
                const double diff = meanDifference(got, packagedIcon(QSize(edge, edge)));
                QVERIFY2(diff < 1.5, qPrintable(u"%1 at %2 px: mean difference %3"_s.arg(what).arg(edge).arg(diff)));
            }
            QString why;
            QVERIFY2(looksLikeTheFolderWithThePenguinFace(icon.pixmap(QSize(256, 256), 1.0).toImage(), &why), qPrintable(what + u": "_s + why));
        }
        // it does not follow the icon theme (the Fluent / Windows folder is what a view draws, not what a window is)
        for(const bool dark : {true, false}) {
            setScheme(dark);
            QVERIFY(meanDifference(window.windowIcon().pixmap(QSize(48, 48), 1.0).toImage(), packagedIcon(QSize(48, 48))) < 1.5);
        }
    }

    void theAboutPageShowsTheAppIcon() {
        for(const bool dark : {false, true}) {
            setScheme(dark);
            inspectAbout([dark](ExplorerAboutDialog* d) {
                auto* logo = d->findChild<QLabel*>(u"aboutIcon"_s);
                QVERIFY(logo);
                QTRY_VERIFY(!logo->pixmap().isNull());
                const QImage got = logo->pixmap().toImage();
                QCOMPARE(got.width(), got.height());
                const double diff = meanDifference(got, packagedIcon(got.size()));
                QVERIFY2(diff < 1.5, qPrintable(u"%1: mean difference %2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(diff)));
                QString why;
                QVERIFY2(looksLikeTheFolderWithThePenguinFace(got, &why), qPrintable(why));
            });
        }
    }

    void runtimeIdentities() {
        QCOMPARE(QCoreApplication::applicationName(), u"explorerqt"_s);
        QCOMPARE(QGuiApplication::desktopFileName(), u"explorerqt"_s);
        QCOMPARE(QGuiApplication::applicationDisplayName(), u"ExplorerQt"_s);
        QCOMPARE(QCoreApplication::organizationName(), QString());
        QCOMPARE(QCoreApplication::applicationVersion(), u"0.3.0"_s);
        const auto& bus = QDBusConnection::sessionBus();
        QVERIFY(bus.isConnected());
        const auto owner = bus.interface()->serviceOwner(u"org.grekto.ExplorerQt"_s);
        QVERIFY(owner.isValid());
        QCOMPARE(owner.value(), bus.baseService());
        auto* app = static_cast<PCManFM::Application*>(qApp);
        QCOMPARE(app->settings().profileDir(u"default"_s), qEnvironmentVariable("XDG_CONFIG_HOME") + u"/explorerqt/default"_s);
        QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation), qEnvironmentVariable("XDG_DATA_HOME") + u"/explorerqt"_s);
        QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::CacheLocation), qEnvironmentVariable("XDG_CACHE_HOME") + u"/explorerqt"_s);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    for(const char* name : {"cfg", "cache", "data", "runtime"}) {
        if(!QDir(home.path()).mkdir(QString::fromLatin1(name))) return 2;
    }
    const QString runtime = home.filePath(u"runtime"_s);
    if(!QFile::setPermissions(runtime, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner)) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", home.filePath(u"cfg"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", home.filePath(u"cache"_s).toUtf8());
    qputenv("XDG_DATA_HOME", home.filePath(u"data"_s).toUtf8());
    qputenv("XDG_RUNTIME_DIR", runtime.toUtf8());
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("LANG", "C.UTF-8");
    qunsetenv("LANGUAGE"); // Qt message locale can otherwise come from the host's LANGUAGE.
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    PCManFM::Application app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.init();
    app.settings().load(u"about-test"_s);
    AboutTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_about.moc"
