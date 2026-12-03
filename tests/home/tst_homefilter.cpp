// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 22 (user): "na página início há uma opção filtro na barra superior que não replicamos". Measured on the Windows 11 VM
// (.state/p8/w22-ref/filtro/RESUMO.md): button, popup, type matching, effect on the page, per-page state. Real offscreen widgets, pixels read from
// grabs, DPR 1 / 1.5 / 2 (QT_SCALE_FACTOR from CTest), light and dark. W22_SHOTS=<dir> writes the captures.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerhomefilter.h"
#include "explorerhomepage.h"
#include "explorerhomesource.h"
#include "exploreranimation.h"
#include "explorerdialogskin.h"
#include "explorertheme.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QTranslator>
#include <QToolButton>
#include <cmath>
#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
class FakeSource : public ExplorerHomeSource {
public:
    using ExplorerHomeSource::ExplorerHomeSource;
    ExplorerHomeSnapshot snap;
    ExplorerHomeSnapshot snapshot() const override { return snap; }
    void refresh() override { Q_EMIT changed(); }
    void setActive(bool) override {}
    bool isPinned(const QString&) const override { return false; }
    void setPinned(const QString&, bool) override {}
};
ExplorerHomeFile file(const QString& name, int n) {
    ExplorerHomeFile f;
    f.name = name; f.uri = u"file:///fx/"_s + name; f.location = u"pedro/w22-fixture/Relatorios22"_s; f.mime = u"application/octet-stream"_s;
    f.accessed = QDateTime(QDate(2026, 11, 28), QTime(21, 0), QTimeZone::UTC).addSecs(-n);
    f.size = 24;
    return f;
}
ExplorerHomeFolder folder(const QString& name) {
    ExplorerHomeFolder f; f.uri = u"file:///fx/"_s + name; f.name = name; f.iconRole = u"folder"_s; f.pinned = true; f.known = true; f.subtitle = u"Armazenado localmente"_s;
    return f;
}
// the fixture of the VM: ten recent files of every kind
ExplorerHomeSnapshot vmFixture() {
    ExplorerHomeSnapshot s;
    for(const char* n : {"Área de Trabalho", "Downloads", "Documentos", "Imagens", "Músicas", "Vídeos", "Capturas de Tela", "mg", "Público"}) s.quick << folder(QString::fromUtf8(n));
    int i = 0;
    for(const char* n : {"arquivo.zip", "dados.csv", "musica.mp3", "notas.txt", "video.mp4", "apresentacao.pptx", "foto.png", "relatorio-anual.docx", "planilha.xlsx", "contrato.pdf", "RELATORIO.PDF", "sem-extensao"})
        s.recent << file(QString::fromUtf8(n), i++);
    s.favorites << file(u"contrato.pdf"_s, 1) << file(u"tese.docx"_s, 2);
    return s;
}
double dpr() { return QGuiApplication::primaryScreen()->devicePixelRatio(); }
QColor px(const QImage& img, int x, int y) {
    const double r = img.devicePixelRatio();
    return QColor(img.pixel(int(std::lround((x + 0.5) * r - 0.5)), int(std::lround((y + 0.5) * r - 0.5))));
}
bool near(const QColor& a, const QColor& b, int tol = 3) { return std::abs(a.red() - b.red()) <= tol && std::abs(a.green() - b.green()) <= tol && std::abs(a.blue() - b.blue()) <= tol; }
QString hex(const QColor& c) { return c.name().toUpper(); }
void setScheme(bool dark) { ExplorerTheme::apply(dark ? ThemePreference::Dark : ThemePreference::Light); QTest::qWait(60); }
}   // namespace

class HomeFilterTest : public QObject {
    Q_OBJECT
    QTranslator translator_;
    QString shots_ = qEnvironmentVariable("W22_SHOTS");
    void save(const QImage& img, const QString& name) const { if(shots_.isEmpty()) return; QDir().mkpath(shots_); img.save(shots_ + u'/' + name + u".png"_s); }

private Q_SLOTS:
    void initTestCase() {
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        QVERIFY(translator_.load(u"pcmanfm-qt_pt_BR"_s, QStringLiteral(APP_QM_DIR)));
        QVERIFY(QCoreApplication::installTranslator(&translator_));
    }
    void cleanupTestCase() { QCoreApplication::removeTranslator(&translator_); ExplorerTheme::apply(ThemePreference::System); }

    // the seven items, exactly, in order; only the types of the family and only by extension
    void theItemsAndTheTypeMatching() {
        using F = HomeTypeFilter;
        const QStringList items{u"Todos os Tipos de Arquivo"_s, u"Documentos"_s, u"Planilhas"_s, u"Apresentações"_s, u"Imagens"_s, u"Vídeos"_s, u"PDF"_s};
        for(int i = 0; i < ExplorerHomeFilter::kCount; ++i) QCOMPARE(ExplorerHomeFilter::itemText(F(i)), items.at(i));
        QCOMPARE(ExplorerHomeFilter::buttonText(F::All), u"Filtro"_s);
        QCOMPARE(ExplorerHomeFilter::buttonText(F::Pdf), u"PDF"_s);
        // measured on the VM
        QVERIFY(ExplorerHomeFilter::matches(F::Word, u"relatorio-anual.docx"_s));
        QVERIFY(ExplorerHomeFilter::matches(F::Excel, u"planilha.xlsx"_s));
        QVERIFY(ExplorerHomeFilter::matches(F::PowerPoint, u"apresentacao.pptx"_s));
        QVERIFY(ExplorerHomeFilter::matches(F::Images, u"foto.png"_s));
        QVERIFY(ExplorerHomeFilter::matches(F::Videos, u"video.mp4"_s));
        QVERIFY(ExplorerHomeFilter::matches(F::Pdf, u"contrato.pdf"_s));
        // what the VM left OUT of every type
        for(const char* n : {"notas.txt", "dados.csv", "arquivo.zip", "musica.mp3", "sem-extensao", "pdf."})
            for(int t = 1; t < ExplorerHomeFilter::kCount; ++t) QVERIFY2(!ExplorerHomeFilter::matches(F(t), QString::fromUtf8(n)), n);
        QVERIFY(ExplorerHomeFilter::matches(F::Pdf, u"RELATORIO.PDF"_s));   // case-insensitive
        QVERIFY(ExplorerHomeFilter::matches(F::All, u"anything"_s));
    }

    // effect on the page: rows by type in every pill, "Acesso rápido" gone, pills up at y 21, status counts the rows, All brings everything back
    void theFilterHidesQuickAccessAndFiltersEveryPill() {
        const std::unique_ptr<FakeSource> keepSource(new FakeSource);   // the page only watches its source (QPointer): the test owns it
        FakeSource* source = keepSource.get();
        source->snap = vmFixture();
        ExplorerHomePage page(source);
        page.resize(1280, 684);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        QCOMPARE(page.tileCount(), 9);
        QCOMPARE(page.rowCount(), 12);
        QCOMPARE(page.statusText(), u"21 itens"_s);
        const int pillTopAll = page.pillRect(ExplorerHomePage::Pill::Recent).top();
        QCOMPARE(pillTopAll, 243);   // viewport y 243 = screen y 379 in the frames
        page.setTypeFilter(HomeTypeFilter::Pdf);
        QCOMPARE(page.tileCount(), 0);
        QCOMPARE(page.rowUris(), QStringList({u"file:///fx/contrato.pdf"_s, u"file:///fx/RELATORIO.PDF"_s}));
        QCOMPARE(page.pillRect(ExplorerHomePage::Pill::Recent).top(), 21);   // frames: pills at screen y 157..187 = viewport 21..51
        QCOMPARE(page.statusText(), u"2 itens"_s);
        QVERIFY(page.hit(QPoint(200, 20)) != ExplorerHomePage::HitKind::QuickHeader);
        page.setTypeFilter(HomeTypeFilter::Word);
        QCOMPARE(page.rowUris(), QStringList({u"file:///fx/relatorio-anual.docx"_s}));
        QCOMPARE(page.statusText(), u"1 item"_s);
        page.setTypeFilter(HomeTypeFilter::Videos);
        QCOMPARE(page.rowUris(), QStringList({u"file:///fx/video.mp4"_s}));   // the mp3 stays out
        // Favoritos follow the same filter and keep it when the pill changes
        page.setPill(ExplorerHomePage::Pill::Favorites);
        QCOMPARE(page.typeFilter(), HomeTypeFilter::Videos);
        QCOMPARE(page.rowCount(), 0);
        QVERIFY(page.showsEmptyState());
        QCOMPARE(page.emptyTitle(), u"Seus favoritos aparecerão aqui."_s);   // the same empty state of the pill (frames)
        page.setTypeFilter(HomeTypeFilter::Word);
        QCOMPARE(page.rowUris(), QStringList({u"file:///fx/tese.docx"_s}));
        page.setPill(ExplorerHomePage::Pill::Shared);
        QCOMPARE(page.rowCount(), 0);
        // everything back
        page.setTypeFilter(HomeTypeFilter::All);
        page.setPill(ExplorerHomePage::Pill::Recent);
        QCOMPARE(page.tileCount(), 9);
        QCOMPARE(page.rowCount(), 12);
        QCOMPARE(page.pillRect(ExplorerHomePage::Pill::Recent).top(), pillTopAll);
    }

    // a row that the filter drops loses its selection; the name filter ("Pesquisar em Início") still combines with the type
    void selectionAndSearchCombineWithTheType() {
        const std::unique_ptr<FakeSource> keepSource(new FakeSource);   // the page only watches its source (QPointer): the test owns it
        FakeSource* source = keepSource.get();
        source->snap = vmFixture();
        ExplorerHomePage page(source);
        page.resize(1280, 684);
        page.show();
        page.setCurrentKey(ExplorerHomePage::rowKey(u"file:///fx/notas.txt"_s));
        QCOMPARE(page.selectedCount(), 1);
        page.setTypeFilter(HomeTypeFilter::Pdf);
        QCOMPARE(page.selectedCount(), 0);
        page.setFilter(u"contr"_s);
        QCOMPARE(page.rowUris(), QStringList({u"file:///fx/contrato.pdf"_s}));
        page.setFilter(QString());
        QCOMPARE(page.rowCount(), 2);
    }

    // The button: geometry of the measured plate, the fills of every state, the funnel (outline / filled accent), the text, light and dark
    void theButtonMatchesTheMeasuredPixels_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("dark") << true;
        QTest::newRow("light") << false;
    }
    void theButtonMatchesTheMeasuredPixels() {
        QFETCH(bool, dark);
        setScheme(dark);
        QWidget host;
        host.setAttribute(Qt::WA_StyledBackground, false);
        QPalette hp = host.palette(); hp.setColor(QPalette::Window, dark ? QColor(0x19, 0x19, 0x19) : QColor(0xff, 0xff, 0xff)); host.setPalette(hp); host.setAutoFillBackground(true);
        auto* button = new ExplorerHomeFilterButton(&host);
        button->move(20, 10);
        host.resize(160, 56);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        const QColor bar = dark ? QColor(0x19, 0x19, 0x19) : QColor(0xff, 0xff, 0xff);
        const QColor hover = dark ? QColor(0x27, 0x27, 0x27) : QColor(0xf6, 0xf6, 0xf6), pressed = dark ? QColor(0x22, 0x22, 0x22) : QColor(0xf9, 0xf9, 0xf9);
        const QColor ink = dark ? QColor(0xff, 0xff, 0xff) : QColor(0x1b, 0x1b, 0x1b), accent = dark ? QColor(0x4c, 0xc2, 0xff) : QColor(0x00, 0x78, 0xd4);
        const auto grab = [&] { QCoreApplication::processEvents(); QTest::qWait(40); return button->grab().toImage(); };
        // geometry: the widget is the UIA rectangle (plate + 2 px each side), the plate is 59 px + the text, 36 px high
        const int textW = button->fontMetrics().horizontalAdvance(u"Filtro"_s);
        QCOMPARE(button->plateRect().width(), 59 + textW);
        QCOMPARE(button->width(), 59 + textW + 4);
        QCOMPARE(button->height(), 36);
        // rest: no plate
        QImage rest = grab();
        QVERIFY2(near(px(rest, button->plateRect().x() + 3, 3), bar), qPrintable(hex(px(rest, 5, 3))));
        save(rest, u"button-%1-rest"_s.arg(dark ? u"dark"_s : u"light"_s));
        // hover / menu open: the hover fill over exactly the plate
        button->setMenuOpen(true);
        QImage open = grab();
        const QRect plate = button->plateRect();
        QVERIFY2(near(px(open, plate.x() + 3, 3), hover), qPrintable(hex(px(open, plate.x() + 3, 3)) + u" vs "_s + hex(hover)));
        QVERIFY(near(px(open, plate.x() + 1, 18), hover));            // inside the plate edge
        QVERIFY(near(px(open, plate.x() - 1, 18), bar));              // outside: the 2 px slack
        QVERIFY(near(px(open, plate.right() + 2, 18), bar));
        save(open, u"button-%1-menu-open"_s.arg(dark ? u"dark"_s : u"light"_s));
        button->setMenuOpen(false);
        // funnel outline x 10..25 of the plate, ink colour of the theme somewhere in the icon box
        QRect box(plate.x() + 10, 10, 16, 16);
        int inked = 0;
        for(int y = box.top(); y <= box.bottom(); ++y) for(int x = box.left(); x <= box.right(); ++x) if(!near(px(rest, x, y), bar, 40)) ++inked;
        QVERIFY2(inked > 15, "no funnel outline");
        // text starts 35 px into the plate and is the theme ink
        QColor tx = bar; int best = 0;
        for(int y = 8; y < 28; ++y) for(int x = plate.x() + 35; x < plate.x() + 35 + textW; ++x) { const int d = std::abs(px(rest, x, y).lightness() - bar.lightness()); if(d > best) { best = d; tx = px(rest, x, y); } }
        QVERIFY2(near(tx, ink, 40), qPrintable(hex(tx)));
        // active: filled accent funnel, the name of the type, narrower plate (PDF is shorter than "Filtro"), the plate keeps 2 px of slack
        button->setType(HomeTypeFilter::Pdf);
        QCOMPARE(button->plateRect().width(), 59 + button->fontMetrics().horizontalAdvance(u"PDF"_s));
        QVERIFY(button->width() < 59 + textW + 4);
        QImage on = grab();
        save(on, u"button-%1-pdf"_s.arg(dark ? u"dark"_s : u"light"_s));
        int accentPixels = 0;
        for(int y = 8; y < 30; ++y) for(int x = button->plateRect().x() + 8; x < button->plateRect().x() + 28; ++x) if(near(px(on, x, y), accent, 4)) ++accentPixels;
        QVERIFY2(accentPixels > 70, qPrintable(QString::number(accentPixels)));
        button->setType(HomeTypeFilter::All);
        Q_UNUSED(pressed);
    }

    // pressed fill (mouse tests: DPR 1 only, the offscreen screen is too small to hold the pointer otherwise)
    void thePressedPlateIsTheMeasuredOne() {
        if(dpr() != 1.0) QSKIP("pointer tests run at DPR 1");
        for(bool dark : {true, false}) {
            setScheme(dark);
            QWidget host; host.resize(160, 56);
            QPalette hp = host.palette(); hp.setColor(QPalette::Window, dark ? QColor(0x19, 0x19, 0x19) : QColor(0xff, 0xff, 0xff)); host.setPalette(hp); host.setAutoFillBackground(true);
            auto* button = new ExplorerHomeFilterButton(&host); button->move(20, 10);
            host.show();
            QVERIFY(QTest::qWaitForWindowExposed(&host));
            QTest::mouseMove(button, QPoint(40, 18));
            QTest::qWait(60);
            QVERIFY(near(px(button->grab().toImage(), button->plateRect().x() + 3, 3), dark ? QColor(0x27, 0x27, 0x27) : QColor(0xf6, 0xf6, 0xf6)));   // hover
            QTest::mousePress(button, Qt::LeftButton, {}, QPoint(40, 18));
            QTest::qWait(60);
            QVERIFY(near(px(button->grab().toImage(), button->plateRect().x() + 3, 3), dark ? QColor(0x22, 0x22, 0x22) : QColor(0xf9, 0xf9, 0xf9)));   // pressed
            QTest::mouseRelease(button, Qt::LeftButton, {}, QPoint(40, 18));
        }
    }

    // The popup: size, rows, the bullet on the active one, hover plate, text, light and dark, keyboard
    void theMenuMatchesTheMeasuredPixels_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("dark") << true;
        QTest::newRow("light") << false;
    }
    void theMenuMatchesTheMeasuredPixels() {
        QFETCH(bool, dark);
        setScheme(dark);
        ExplorerHomeFilterPopup popup;
        QCOMPARE(popup.size(), QSize(224, 230));
        for(int i = 0; i < 7; ++i) QCOMPARE(popup.itemRect(i), QRect(1, 3 + 32 * i, 222, 32));
        popup.setType(HomeTypeFilter::Pdf);
        popup.setHoverIndex(1);
        popup.move(50, 50);
        popup.show();
        QVERIFY(QTest::qWaitForWindowExposed(&popup));
        const QImage img = popup.grab().toImage();
        save(img, u"menu-%1-pdf-hover-word"_s.arg(dark ? u"dark"_s : u"light"_s));
        const QColor fill = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(0xfc, 0xfc, 0xfc);
        const QColor hover = dark ? QColor(0x37, 0x37, 0x37) : QColor(0xf3, 0xf3, 0xf3);   // 6 % white / 3.9 % black over the fill (VM: #373737 / #F3F3F3)
        const QColor bullet = dark ? QColor(0xcf, 0xcf, 0xcf) : QColor(0x60, 0x60, 0x60);
        QVERIFY2(near(px(img, 100, 130), fill), qPrintable(hex(px(img, 100, 130))));                 // an empty spot of the Excel row... (no hover)
        QVERIFY2(near(px(img, 150, popup.itemRect(1).center().y()), hover, 4), qPrintable(hex(px(img, 150, popup.itemRect(1).center().y())) + u" vs "_s + hex(hover)));   // hover plate of Word
        QVERIFY(near(px(img, 4, popup.itemRect(1).center().y()), fill));                           // plate inset 4 px
        QVERIFY(near(px(img, 5, popup.itemRect(1).center().y()), hover, 4));
        QVERIFY(near(px(img, 218, popup.itemRect(1).center().y()), hover, 4));
        QVERIFY(near(px(img, 220, popup.itemRect(1).center().y()), fill));
        // the bullet: 6 x 6 at +19, centred on the PDF row (the active one); none on the others
        const int pdfY = popup.itemRect(6).center().y() + 1;
        QVERIFY2(near(px(img, 21, pdfY - 1), bullet, 10), qPrintable(hex(px(img, 21, pdfY - 1))));
        QVERIFY(near(px(img, 21, popup.itemRect(0).center().y()), fill));
        // text: the ink colour of the theme at +43 on the first row
        QColor ink = fill; int best = 0;
        for(int y = 148 - 50 + 6; y < 148 - 50 + 20; ++y) for(int x = 43; x < 200; ++x) { const int d = std::abs(px(img, x, y).lightness() - fill.lightness()); if(d > best) { best = d; ink = px(img, x, y); } }
        QVERIFY2(near(ink, dark ? QColor(0xff, 0xff, 0xff) : QColor(0x1b, 0x1b, 0x1b), 30), qPrintable(hex(ink)));
        // the border: 1 px, darker than the fill in both schemes (VM: #121212 / #E3E3E3)
        const QColor border = px(img, 112, 0);
        QVERIFY2(dark ? border.lightness() < 40 : border.lightness() < 240 && border.lightness() > 200, qPrintable(hex(border)));
        popup.hide();
    }

    void theMenuKeyboardAndPointer() {
        if(dpr() != 1.0) QSKIP("pointer tests run at DPR 1");
        setScheme(true);
        ExplorerHomeFilterPopup popup;
        popup.move(50, 50);
        popup.show();
        QVERIFY(QTest::qWaitForWindowExposed(&popup));
        QSignalSpy chosen(&popup, &ExplorerHomeFilterPopup::typeChosen);
        QTest::keyClick(&popup, Qt::Key_Down);
        QCOMPARE(popup.hoverIndex(), 0);
        QTest::keyClick(&popup, Qt::Key_Down);
        QTest::keyClick(&popup, Qt::Key_Down);
        QCOMPARE(popup.hoverIndex(), 2);
        QTest::keyClick(&popup, Qt::Key_End);
        QCOMPARE(popup.hoverIndex(), 6);
        QTest::keyClick(&popup, Qt::Key_Return);
        QCOMPARE(chosen.size(), 1);
        QCOMPARE(chosen.first().first().toInt(), int(HomeTypeFilter::Pdf));
        QVERIFY(!popup.isVisible());
        popup.show();
        QVERIFY(QTest::qWaitForWindowExposed(&popup));
        QTest::mouseClick(&popup, Qt::LeftButton, {}, popup.itemRect(4).center());
        QCOMPARE(chosen.size(), 2);
        QCOMPARE(chosen.last().first().toInt(), int(HomeTypeFilter::Images));
        popup.show();
        QVERIFY(QTest::qWaitForWindowExposed(&popup));
        QTest::keyClick(&popup, Qt::Key_Escape);
        QVERIFY(!popup.isVisible());
        QCOMPARE(chosen.size(), 2);
    }

    // The real window: the button is there on Início only, between Visualizar and the divider; the popup filters the real page; coming back resets
    void theCommandBarOfTheWindow() {
        setScheme(true);
        MainWindow window(Fm::FilePath::fromUri("home:///"));
        window.resize(1100, 700);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(300);
        auto* button = window.findChild<ExplorerHomeFilterButton*>(u"explorerFilter"_s);
        QVERIFY(button);
        QVERIFY(button->isVisible());
        QCOMPARE(button->type(), HomeTypeFilter::All);
        auto* view = window.findChild<QToolButton*>(u"explorerView"_s);
        QVERIFY(view && view->geometry().right() < button->mapTo(button->parentWidget(), QPoint(0, 0)).x() + 6);   // right after Visualizar
        QCOMPARE(button->parentWidget(), view->parentWidget());
        QVERIFY(button->geometry().left() > view->geometry().right());
        save(window.grab().toImage(), u"window-%1-home"_s.arg(u"dark"_s));
        // open the popup the way a click does
        QMetaObject::invokeMethod(button, "clicked");
        auto* popup = window.findChild<ExplorerHomeFilterPopup*>();
        QVERIFY(popup && popup->isVisible());
        const QPoint bottomCentre = button->mapToGlobal(QPoint(button->width() / 2, button->height()));
        QCOMPARE(popup->width(), 224);
        QCOMPARE(popup->mapToGlobal(QPoint(0, 0)).y(), bottomCentre.y() + 10);                              // 10 px under the plate (VM)
        QCOMPARE(popup->mapToGlobal(QPoint(0, 0)).x() + 112, bottomCentre.x());                              // centred under the button
        QCOMPARE(popup->type(), HomeTypeFilter::All);
        save(window.grab().toImage(), u"window-dark-home-menu-open"_s);
        Q_EMIT popup->typeChosen(int(HomeTypeFilter::Pdf));
        popup->hide();
        QTest::qWait(150);
        auto* page = window.currentPage()->homePage();
        QVERIFY(page);
        QCOMPARE(page->typeFilter(), HomeTypeFilter::Pdf);
        QCOMPARE(button->type(), HomeTypeFilter::Pdf);
        QCOMPARE(page->tileCount(), 0);
        save(window.grab().toImage(), u"window-dark-home-pdf"_s);
        // a folder: no button
        QTemporaryDir dir;
        window.currentPage()->chdir(Fm::FilePath::fromLocalPath(dir.path().toUtf8().constData()));
        QTest::qWait(400);
        QVERIFY(!button->isVisible());
        // back to Início: no filter, "Filtro"
        window.currentPage()->chdir(Fm::FilePath::fromUri("home:///"));
        QTest::qWait(400);
        QVERIFY(button->isVisible());
        QCOMPARE(window.currentPage()->homePage()->typeFilter(), HomeTypeFilter::All);
        QCOMPARE(button->type(), HomeTypeFilter::All);
        // the theme changes live: the button repaints (light)
        setScheme(false);
        QTest::qWait(300);
        save(window.grab().toImage(), u"window-light-home"_s);
        QVERIFY(near(px(button->grab().toImage(), 4, 3), QColor(0xff, 0xff, 0xff), 8));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"home-filter-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    HomeFilterTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_homefilter.moc"
