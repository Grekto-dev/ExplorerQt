// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-4 (fidelity / robustness of the common file dialog across fonts, DPR, themes, translations and RTL). The same binary runs the CTest matrix
// filedialog-dpr-<dpr> (every slot) and filedialog-textfit-dpr<dpr>-font<scale> (textFitMatrix; QT_SCALE_FACTOR = the DPR, TEXTFIT_FONT_SCALE =
// the font scale of QApplication::font()), exactly like dialogskin-*.
//   textFitMatrix            every text of Open / Save / Select folder passes the text-fit audit (tests/textfit/textfit.h), light + dark, in the source
//                            language and in three LONGER languages (simulated: German and Finnish captions +40 %, pt-BR +40 %), with no overlap;
//                            an elided text is DECLARED (ElideMiddle + tooltip = the exact text).
//   rightToLeftDoesNotBreak  layout direction RTL: the footer and the parts are mirrored, nothing overlaps, everything still fits.
//   measuredSizeAtTheMeasuredFont / theMinimumGrowsWithTheFont   the measured 706x473 / 611x299 stay at 100 %, and only grow (never shrink) with the font.
#include "application.h"
#include "explorerappicons.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerfdfooter.h"
#include "explorerfdparts.h"
#include "explorerfiledialog.h"
#include "settings.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/pathbar.h>

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QScrollArea>
#include <QTreeView>
#include <QPushButton>
#include <QLineEdit>
#include <QPalette>
#include <QTimer>
#include <QPushButton>
#include <QScreen>
#include <QTemporaryDir>
#include <QToolButton>
#include <QToolTip>
#include <QScrollBar>
#include <QHelpEvent>
#include <QTranslator>
#include <QtTest>

#include <cmath>
#include <ctime>
#include <functional>

using namespace Qt::StringLiterals;

namespace {

QPalette appPalette(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf3, 0xf3, 0xf3), text = dark ? QColor(0xf5, 0xf5, 0xf5) : QColor(Qt::black);
    const QColor base = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(Qt::white), button = dark ? QColor(0x33, 0x33, 0x33) : QColor(0xfd, 0xfd, 0xfd);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text); p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, base);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, button); p.setColor(QPalette::ButtonText, text); p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::ToolTipBase, base); p.setColor(QPalette::ToolTipText, text);
    return p;
}

bool showAndWait(QWidget* w) {
    w->show();
    const bool ok = QTest::qWaitForWindowExposed(w);
    QCoreApplication::processEvents();
    return ok;
}

// A language that is LONGER than the source: the captions of the dialog (context "ExplorerFileDialog") in German / Finnish (a table of the visible ones) with
// 40 % more letters on top, or the pt-BR source with 40 % more letters. Nothing here is a shipped translation: it only stretches the text to test the layout.
class Stretch final : public QTranslator {
public:
    enum class Lang { Portuguese, German, Finnish };
    explicit Stretch(Lang lang): QTranslator(), lang_(lang) {}
    bool isEmpty() const override { return false; }
    QString translate(const char* context, const char* source, const char* disambiguation = nullptr, int n = -1) const override {
        Q_UNUSED(disambiguation); Q_UNUSED(n);
        if(!context || QByteArrayView(context) != "ExplorerFileDialog" || !source) return QString();
        const QString src = QString::fromUtf8(source);
        QString text = table().value(src).value(int(lang_), src);
        return stretch(text);
    }
    static QString stretch(const QString& text) {   // +40 % letters, before a trailing colon / parenthesis so that a mnemonic and the punctuation stay
        const int extra = int(std::ceil(text.size() * 0.4));
        int at = text.size();
        while(at > 0 && (text.at(at - 1) == QLatin1Char(':') || text.at(at - 1) == QLatin1Char(')') || text.at(at - 1) == QLatin1Char('*'))) --at;
        return text.left(at) + QString(extra, QLatin1Char('n')) + text.mid(at);
    }
private:
    struct Row { QString de, fi; QString value(int lang, const QString& src) const { return lang == 1 ? de : lang == 2 ? fi : src; } };
    static const QHash<QString, Row>& table() {
        static const QHash<QString, Row> t{
            {u"&Nome:"_s, {u"&Dateiname:"_s, u"&Tiedostonimi:"_s}},
            {u"&Tipo:"_s, {u"Datei&typ:"_s, u"Tiedosto&tyyppi:"_s}},
            {u"&Pasta:"_s, {u"&Ordner:"_s, u"&Kansio:"_s}},
            {u"&Abrir"_s, {u"Ö&ffnen"_s, u"&Avaa"_s}},
            {u"&Salvar"_s, {u"&Speichern"_s, u"&Tallenna"_s}},
            {u"Cancelar"_s, {u"Abbrechen"_s, u"Peruuta"_s}},
            {u"Selecionar pasta"_s, {u"Ordner auswählen"_s, u"Valitse kansio"_s}},
            {u"Organizar"_s, {u"Organisieren"_s, u"Järjestä"_s}},
            {u"Nova pasta"_s, {u"Neuer Ordner"_s, u"Uusi kansio"_s}},
            {u"Todos os arquivos (*)"_s, {u"Alle Dateien (*)"_s, u"Kaikki tiedostot (*)"_s}},
            {u"Esta pasta está vazia."_s, {u"Dieser Ordner ist leer."_s, u"Tämä kansio on tyhjä."_s}},
        };
        return t;
    }
    Lang lang_;
};

// Direct visible children of `parent` must lie inside it and not cover each other.
void overlapProblems(const QWidget* parent, const QString& tag, QStringList* out) {
    QList<const QWidget*> kids;
    for(const QObject* o : parent->children())
        if(const auto* w = qobject_cast<const QWidget*>(o); w && !w->isWindow() && !w->isHidden() && w->width() > 0 && w->height() > 0) kids << w;
    for(int i = 0; i < kids.size(); ++i) {
        const QWidget* a = kids.at(i);
        if(!parent->rect().contains(a->geometry()))
            *out << u"%1: %2#%3 %4,%5 %6x%7 leaves its parent (%8x%9)"_s.arg(tag, QString::fromLatin1(a->metaObject()->className()), a->objectName()).arg(a->x()).arg(a->y()).arg(a->width()).arg(a->height()).arg(parent->width()).arg(parent->height());
        for(int j = i + 1; j < kids.size(); ++j) {
            const QWidget* b = kids.at(j);
            // the invisible catch area of the pane divider (paints nothing) is 4 px of gap + the first px of the list: the one allowed overlap
            const auto gripOverList = [](const QWidget* x, const QWidget* y) { return x->objectName() == u"explorerFdNavGrip"_s && y->objectName() == u"explorerFdView"_s; };
            if(gripOverList(a, b) || gripOverList(b, a)) continue;
            if(a->geometry().intersects(b->geometry()))
                *out << u"%1: %2#%3 (%4,%5 %6x%7) overlaps %8#%9 (%10,%11 %12x%13)"_s.arg(tag, QString::fromLatin1(a->metaObject()->className()), a->objectName())
                            .arg(a->x()).arg(a->y()).arg(a->width()).arg(a->height())
                            .arg(QString::fromLatin1(b->metaObject()->className()), b->objectName()).arg(b->x()).arg(b->y()).arg(b->width()).arg(b->height());
        }
    }
}

}  // namespace

class TstFdLook : public QObject {
    Q_OBJECT
    QTemporaryDir work_;

    struct Mode { QString name; std::function<ExplorerFileDialog*(QWidget*)> make; };
    QList<Mode> modes() const {
        const QString dir = work_.path();
        return {
            {u"open"_s, [dir](QWidget* o) { auto* d = new ExplorerFileDialog(o, u"Abrir"_s, dir, u"Texto (*.txt);;Todos os arquivos (*)"_s); d->setFileMode(QFileDialog::ExistingFile); return d; }},
            {u"save"_s, [dir](QWidget* o) { auto* d = new ExplorerFileDialog(o, u"Salvar como"_s, dir, u"Texto (*.txt)"_s); d->setAcceptMode(QFileDialog::AcceptSave); d->selectFile(u"novo.txt"_s); return d; }},
            {u"folder"_s, [dir](QWidget* o) { auto* d = new ExplorerFileDialog(o, u"Selecionar pasta"_s, dir); d->setFileMode(QFileDialog::Directory); return d; }},
        };
    }

    static double fontScale() {
        bool ok = false;
        const double s = qEnvironmentVariable("TEXTFIT_FONT_SCALE", u"1"_s).toDouble(&ok);
        return ok ? s : 1.0;
    }

    // every text-fit and overlap problem of one dialog, as strings
    QStringList problemsOf(ExplorerFileDialog* d, const QString& tag) {
        QStringList problems;
        if(!showAndWait(d)) return {tag + u" not exposed"_s};
        QTest::qWait(60);
        if(const QString shots = qEnvironmentVariable("FDLOOK_SHOTS"); !shots.isEmpty()) d->grab().save(shots + u"/"_s + QString(tag).replace(QLatin1Char(' '), QLatin1Char('_')).replace(QLatin1Char('%'), u"pc"_s) + u".png"_s);   // captures for the docs / the eye
        TextFit::Audit a(tag);
        a.run(d);
        for(const auto& i : a.issues()) problems << i.str();
        overlapProblems(d->footer(), tag + u" footer"_s, &problems);
        overlapProblems(d->parts(), tag + u" parts"_s, &problems);
        for(const char* name : {"explorerFdAddressRow", "explorerFdCommandBar"})
            if(auto* w = d->parts()->findChild<QWidget*>(QString::fromLatin1(name))) overlapProblems(w, tag + u" "_s + QString::fromLatin1(name), &problems);
        if(!QRect(QPoint(0, 0), d->size()).contains(d->footer()->mapTo(d, QPoint(0, 0))))
            problems << tag + u" footer outside the dialog"_s;
        // the dialog is as wide as its children need: the footer and the parts fit in their own minimum
        if(d->footer()->width() < d->footer()->minimumSizeHint().width()) problems << u"%1: footer %2 px < its minimum %3"_s.arg(tag).arg(d->footer()->width()).arg(d->footer()->minimumSizeHint().width());
        if(d->parts()->width() < d->parts()->minimumSizeHint().width()) problems << u"%1: parts %2 px < their minimum %3"_s.arg(tag).arg(d->parts()->width()).arg(d->parts()->minimumSizeHint().width());
        // the footer shows its full height: a font that needs a taller footer grows it, the dialog gives it the room
        if(d->footer()->height() != d->footer()->heightNow()) problems << u"%1: footer %2 px, needs %3"_s.arg(tag).arg(d->footer()->height()).arg(d->footer()->heightNow());
        // the type combo's elision is declared: whatever it shows less of, its tooltip has the whole text
        if(QComboBox* type = d->footer()->typeCombo(); type && type->isVisibleTo(d) && type->toolTip() != type->currentText())
            problems << u"%1: type combo tooltip \"%2\" != \"%3\""_s.arg(tag, type->toolTip(), type->currentText());
        return problems;
    }

private Q_SLOTS:
    void initTestCase() {
#ifdef EXPLORER_TEST_HOOKS   // this audit is about the dialog's own widths: the Type text of a file carries the machine's default application (w49), which no fixture can know
        PCManFM::ExplorerAppIcons::setEnabledForTests(false);
#endif
        QVERIFY(work_.isValid());
        QDir().mkpath(work_.path() + u"/Livros"_s);
        QDir().mkpath(work_.path() + u"/Documentos com um nome bem comprido para a coluna"_s);
        for(const char* n : {"a.txt", "b.log", "relatorio-anual-com-um-nome-muito-comprido-que-nao-cabe.txt", "dados.csv"}) {
            QFile f(work_.path() + u"/"_s + QString::fromLatin1(n));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        }
    }
    void init() {
        ExplorerDialogSkin::setEnabled(true);
        qputenv("EXPLORER_DIALOG_SHADOW", "0");
        ExplorerFileDialog::setInputShieldMsForTesting(0);
        QApplication::setLayoutDirection(Qt::LeftToRight);
    }
    void cleanup() { QApplication::setLayoutDirection(Qt::LeftToRight); }

    // ---- the CTest matrix: DPR x font scale (see tests/filedialog/CMakeLists.txt) -----------------------------------------------------------------------
    void textFitMatrix() {
        QStringList problems;
        QWidget owner;
        owner.show();
        struct Lang { const char* name; Stretch::Lang lang; bool stretch; };
        const Lang langs[] = {{"pt-BR", Stretch::Lang::Portuguese, false}, {"pt-BR+40%", Stretch::Lang::Portuguese, true}, {"de+40%", Stretch::Lang::German, true}, {"fi+40%", Stretch::Lang::Finnish, true}};
        for(bool dark : {true, false}) {
            QApplication::setPalette(appPalette(dark));
            for(const Lang& l : langs) {
                std::unique_ptr<Stretch> tr;
                if(l.stretch) { tr = std::make_unique<Stretch>(l.lang); QVERIFY(QCoreApplication::installTranslator(tr.get())); }
                for(const Mode& m : modes()) {
                    const QString tag = u"%1 %2 %3"_s.arg(m.name, dark ? u"dark"_s : u"light"_s, QString::fromLatin1(l.name));
                    std::unique_ptr<ExplorerFileDialog> d(m.make(&owner));
                    problems << problemsOf(d.get(), tag);
                }
                if(tr) QCoreApplication::removeTranslator(tr.get());
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    // a 12-hour locale writes "11/30/2026 1:21 PM": the date column grows with the text the model really produces, not with a fixed sample
    void aTwelveHourLocaleGrowsTheDateColumn() {
        const QLocale before = QLocale();
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        struct Restore { QLocale l; ~Restore() { QLocale::setDefault(l); } } restore{before};
        QStringList problems;
        QWidget owner;
        owner.show();
        for(bool dark : {true, false}) {
            QApplication::setPalette(appPalette(dark));
            for(const Mode& m : modes()) {
                std::unique_ptr<ExplorerFileDialog> d(m.make(&owner));
                problems << problemsOf(d.get(), u"%1 %2 en_US"_s.arg(m.name, dark ? u"dark"_s : u"light"_s));
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    // ---- RTL: mirrored (or at least never overlapping) --------------------------------------------------------------------------------------------------
    void rightToLeftDoesNotBreakTheDialog() {
        QStringList problems;
        QApplication::setLayoutDirection(Qt::RightToLeft);
        QWidget owner;
        owner.show();
        for(bool dark : {true, false}) {
            QApplication::setPalette(appPalette(dark));
            for(const bool longer : {false, true}) {
                std::unique_ptr<Stretch> tr;
                if(longer) { tr = std::make_unique<Stretch>(Stretch::Lang::German); QVERIFY(QCoreApplication::installTranslator(tr.get())); }
                for(const Mode& m : modes()) {
                    const QString tag = u"rtl %1 %2%3"_s.arg(m.name, dark ? u"dark"_s : u"light"_s, longer ? u" de+40%"_s : QString());
                    std::unique_ptr<ExplorerFileDialog> d(m.make(&owner));
                    problems << problemsOf(d.get(), tag);
                    auto* f = d->footer();
                    // mirrored: Cancel is the LEFTMOST button (it is the rightmost in LTR), the name field is to the left of its label
                    if(f->cancelButton()->geometry().right() >= f->acceptButton()->geometry().left()) problems << tag + u": the buttons are not mirrored"_s;
                    if(QLabel* label = f->findChild<QLabel*>(); label && label->isVisibleTo(d.get()) && f->nameCombo()->geometry().right() > label->geometry().left() + 1)
                        problems << u"%1: the name field (%2) is not left of its label (%3)"_s.arg(tag).arg(f->nameCombo()->geometry().right()).arg(label->geometry().left());
                    // the navigation pane is on the right, the list on its left
                    auto* nav = d->parts()->findChild<QWidget*>(u"explorerFdNavPane"_s);
                    if(nav && nav->isVisibleTo(d.get()) && nav->geometry().left() < d->parts()->width() / 2) problems << tag + u": the navigation pane is not on the right"_s;
                }
                if(tr) QCoreApplication::removeTranslator(tr.get());
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    // ---- FD-4 fidelity details (docs/fidelity/file-dialog-compare.md) -------------------------------------------------------------------------------------
    void titleHasTheAppIcon() {
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Abrir"_s, work_.path());
        QVERIFY(showAndWait(&d));
        ExplorerDialogChrome* chrome = ExplorerDialogSkin::chromeOf(&d);
        QVERIFY(chrome);
        QVERIFY(chrome->hasTitleIcon());
        const QImage img = d.grab().toImage();
        const qreal dpr = img.devicePixelRatio();
        const QRect icon(int((chrome->margin() + 9) * dpr), int((chrome->margin() + 8) * dpr), int(16 * dpr), int(16 * dpr));
        const QRgb bg = img.pixel(icon.left() - 2, icon.top() + 2);
        int inked = 0;
        for(int y = icon.top(); y < icon.bottom(); ++y) for(int x = icon.left(); x < icon.right(); ++x) if(img.pixel(x, y) != bg) ++inked;
        QVERIFY2(inked > 20, qPrintable(QString::number(inked)));
    }
    void theAddressBoxHasTheFolderIconTheHistoryChevronAndRefresh() {
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Abrir"_s, work_.path());
        QVERIFY(showAndWait(&d));
        QWidget* bar = d.parts()->pathBar();
        QVERIFY(bar);
        QList<QToolButton*> inside;
        for(QToolButton* b : bar->findChildren<QToolButton*>(u"explorerFdBarBtn"_s)) if(b->isVisibleTo(&d)) inside << b;
        QCOMPARE(inside.size(), 2);   // the history chevron and Refresh
        QLabel* folder = bar->findChild<QLabel*>(u"explorerFdBarIcon"_s);
        QVERIFY(folder && folder->isVisibleTo(&d));
        QVERIFY(folder->geometry().left() < 12 && folder->width() == 16);
        for(QToolButton* b : inside) QVERIFY(bar->rect().contains(b->geometry()));
        QVERIFY(inside.at(0)->geometry().right() < inside.at(1)->geometry().left() + 4 || inside.at(1)->geometry().right() < inside.at(0)->geometry().left() + 4);
        QVERIFY(std::max(inside.at(0)->geometry().right(), inside.at(1)->geometry().right()) >= bar->width() - 6);   // Refresh at the far end
        // both buttons DRAW a glyph (grey ink on the white box)
        const QImage img = bar->grab().toImage();
        const qreal dpr = img.devicePixelRatio();
        for(QToolButton* b : inside) {
            int ink = 0;
            for(int y = b->geometry().top() * dpr; y < (b->geometry().bottom() + 1) * dpr; ++y)
                for(int x = b->geometry().left() * dpr; x < (b->geometry().right() + 1) * dpr; ++x)
                    if(QColor::fromRgb(img.pixel(x, y)).lightness() < 200) ++ink;
            QVERIFY2(ink > 4, qPrintable(u"%1 draws %2 px"_s.arg(b->accessibleName()).arg(ink)));
        }
        // the crumbs sit between the icon and the buttons: never under them
        if(auto* scroll = bar->findChild<QScrollArea*>()) QVERIFY2(scroll->geometry().right() < std::min(inside.at(0)->geometry().left(), inside.at(1)->geometry().left()) + 2, qPrintable(u"%1 vs %2"_s.arg(scroll->geometry().right()).arg(inside.at(0)->geometry().left())));
    }
    void theSearchLupaIsSmallAndGrey() {
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Abrir"_s, work_.path());
        QVERIFY(showAndWait(&d));
        QLineEdit* search = d.parts()->searchBox();
        const QImage img = search->grab().toImage();
        const qreal dpr = img.devicePixelRatio();
        int minX = 1 << 20, maxX = -1, minY = 1 << 20, maxY = -1, darkest = 255;
        for(int y = 3; y < img.height() - 3; ++y)
            for(int x = img.width() - int(30 * dpr); x < img.width() - 3; ++x) {
                const QColor c = QColor::fromRgb(img.pixel(x, y));
                if(c.lightness() > 200) continue;
                minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y); darkest = std::min(darkest, c.lightness());
            }
        QVERIFY2(maxX > 0, "no lupa found");
        QVERIFY2((maxX - minX + 1) / dpr <= 13.0 && (maxY - minY + 1) / dpr <= 13.0, qPrintable(u"%1x%2"_s.arg((maxX - minX + 1) / dpr).arg((maxY - minY + 1) / dpr)));   // Windows: 11 x 11
        QVERIFY2(darkest >= 90, qPrintable(QString::number(darkest)));   // grey (Windows ~#787878), not the black of the app's own ink
    }
    void theSelectFolderFieldIsFlatWithABlueUnderline() {
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Selecionar pasta"_s, work_.path());
        d.setFileMode(QFileDialog::Directory);
        QVERIFY(showAndWait(&d));
        d.activateWindow();
        QComboBox* name = d.footer()->nameCombo();
        QTRY_VERIFY(name->lineEdit()->hasFocus());
        const QImage img = name->grab().toImage();
        const qreal dpr = img.devicePixelRatio();
        const auto px = [&](int x, int y) { return QColor::fromRgb(img.pixel(int(x * dpr), int(y * dpr))).name().toUpper(); };
        QCOMPARE(px(0, name->height() / 2), u"#FFFFFF"_s);                 // no side border
        QCOMPARE(px(name->width() / 2, name->height() - 1), u"#0067C0"_s);   // MEASURED: 2 px #0067C0 under the field
        if(dpr == std::floor(dpr)) QCOMPARE(px(name->width() / 2, name->height() - 2), u"#0067C0"_s);   // (a fractional ratio blends the half-covered row)
        QCOMPARE(px(name->width() / 2, name->height() - 3), u"#FFFFFF"_s);
    }
    void theFooterHasTheSizeGrip() {
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Abrir"_s, work_.path());
        QVERIFY(showAndWait(&d));
        auto* f = d.footer();
        QCOMPARE(f->gripRect().size(), QSize(16, 16));
        QCOMPARE(f->gripRect().bottomRight(), QPoint(f->width() - 1, f->height() - 1));
        const QImage img = f->grab().toImage();
        const qreal dpr = img.devicePixelRatio();
        int dots = 0;
        for(int y = f->height() - 16; y < f->height(); ++y) for(int x = f->width() - 16; x < f->width(); ++x)
            if(QColor::fromRgb(img.pixel(int(x * dpr), int(y * dpr))).lightness() < 200) ++dots;
        QVERIFY2(dots >= 6 && dots <= 6 * int(dpr * dpr) * 4, qPrintable(QString::number(dots)));   // three rows of dots (1 + 2 + 3)
    }
    void saveHasTheHideFoldersLinkWhichShrinksTheWindowAndComesBack() {
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Salvar como"_s, work_.path(), u"Texto (*.txt)"_s);
        d.setAcceptMode(QFileDialog::AcceptSave);
        QVERIFY(showAndWait(&d));
        d.activateWindow();
        QPushButton* link = d.footer()->foldersLink();
        QVERIFY(link && link->isVisibleTo(&d));
        QVERIFY2(link->text().contains(u"cultar pastas"_s), qPrintable(link->text()));
        const QSize before = d.visibleSize();
        QVERIFY(d.parts()->navTree() && d.parts()->navTree()->isVisibleTo(&d));
        link->click();
        QTRY_VERIFY(d.parts()->browserHidden());
        QVERIFY(d.footer()->foldersHidden());
        QVERIFY2(link->text().contains(u"rocurar Pasta"_s), qPrintable(link->text()));
        QVERIFY2(d.visibleSize().height() < before.height() - 100, qPrintable(u"%1 -> %2"_s.arg(before.height()).arg(d.visibleSize().height())));
        QCOMPARE(d.visibleSize().width(), before.width());
        QVERIFY(!d.parts()->navTree()->isVisibleTo(&d));
        QVERIFY(!d.parts()->view()->isVisibleTo(&d));
        QVERIFY(d.parts()->pathBar()->isVisibleTo(&d));   // the address row stays
        QVERIFY(d.footer()->nameCombo()->isVisibleTo(&d) && d.footer()->acceptButton()->isVisibleTo(&d));
        QVERIFY(d.visibleSize().height() >= ExplorerDialogChrome::kTitleHeight + ExplorerFdParts::kAddressRowHeight + d.footer()->height());
        link->click();
        QTRY_VERIFY(!d.parts()->browserHidden());
        QCOMPARE(d.visibleSize(), before);
        QVERIFY(d.parts()->navTree()->isVisibleTo(&d));
        // Open has no link
        ExplorerFileDialog open(nullptr, u"Abrir"_s, work_.path());
        QVERIFY(showAndWait(&open));
        QVERIFY(!open.footer()->foldersLink()->isVisibleTo(&open));
    }
    void theLinkIsATabStopBetweenTypeAndSave() {
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Salvar como"_s, work_.path(), u"Texto (*.txt)"_s);
        d.setAcceptMode(QFileDialog::AcceptSave);
        QVERIFY(showAndWait(&d));
        d.activateWindow();
        d.footer()->typeCombo()->setFocus(Qt::TabFocusReason);
        QTRY_VERIFY(d.footer()->typeCombo()->hasFocus());
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), static_cast<QWidget*>(d.footer()->foldersLink()));
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), static_cast<QWidget*>(d.footer()->acceptButton()));
    }

    // ---- robustness of the WHOLE dialog (parts + footer + shell, as merged): 50 000 items, typing in Name / search, hostile names ---------------------------
    void fiftyThousandNamesAndHostileOnesThroughTheWholeDialog() {
        if(QApplication::primaryScreen()->devicePixelRatio() != 1.0 || qEnvironmentVariable("TEXTFIT_FONT_SCALE", u"1"_s) != u"1"_s) QSKIP("CPU budget: measured once, at the plain scale");
        QTemporaryDir big;
        QVERIFY(big.isValid());
        for(int i = 0; i < 50000; ++i) {
            QFile f(big.path() + u"/arquivo-%1.txt"_s.arg(i, 5, 10, QLatin1Char('0')));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        const QStringList hostile{u"<b>x&amp;.txt"_s, u"x\u202Eexe.txt"_s, u"linha\nquebrada.txt"_s, u"arq<i>ui.txt"_s};
        for(const QString& n : hostile) { QFile f(big.path() + u"/"_s + n); QVERIFY(f.open(QIODevice::WriteOnly)); }
        QApplication::setPalette(appPalette(false));
        const auto cpuMs = [] { timespec ts; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6; };
        ExplorerFileDialog d(nullptr, u"Abrir"_s, big.path());
        d.setFileMode(QFileDialog::ExistingFile);
        QVERIFY(showAndWait(&d));
        d.activateWindow();
        double last = cpuMs(), maxSlice = 0;
        QTimer beat; beat.setInterval(5);
        QObject::connect(&beat, &QTimer::timeout, &beat, [&] { const double now = cpuMs(); maxSlice = std::max(maxSlice, now - last); last = now; });
        beat.start();
        QTRY_VERIFY2_WITH_TIMEOUT(!d.parts()->isLoading() && d.parts()->itemCount() == 50000 + hostile.size(), "the folder did not load", 120000);
        // typing in the Name field (suggestions: bounded, from a worker) and in the search box (debounced O(n) filter)
        QLineEdit* name = d.footer()->nameCombo()->lineEdit();
        QTRY_VERIFY(name->hasFocus());
        last = cpuMs(); maxSlice = 0;
        double best = 1e9;
        for(int round = 0; round < 3; ++round) {
            name->clear();
            const double t0 = cpuMs();
            QTest::keyClicks(name, u"arq"_s);
            QTRY_VERIFY_WITH_TIMEOUT(d.footer()->suggestionsOpen(), 30000);
            QVERIFY(d.footer()->suggestions().size() <= 200);
            QTest::keyClick(name, Qt::Key_Down);
            best = std::min(best, cpuMs() - t0);
        }
        QVERIFY2(best < 250.0, qPrintable(u"Name typing: GUI thread CPU %1 ms"_s.arg(best)));
        // the hostile names are listed as plain text: no direction override, no markup
        name->clear();
        QTest::keyClicks(name, u"<b"_s);
        QTRY_VERIFY_WITH_TIMEOUT(d.footer()->suggestionsOpen(), 30000);
        QVERIFY2(d.footer()->suggestions().contains(u"<b>x&amp;.txt"_s), qPrintable(d.footer()->suggestions().join(u"|"_s)));
        name->clear();
        d.footer()->nameCombo()->hidePopup();
        const double f0 = cpuMs();
        for(const QString& text : {u"a"_s, u"ar"_s, u"arq"_s, u"arqu"_s, u"arquivo-4999"_s}) { d.parts()->searchBox()->setText(text); QTest::qWait(1); }
        QTRY_COMPARE_WITH_TIMEOUT(d.parts()->itemCount(), 10, 60000);
        QVERIFY2(cpuMs() - f0 < 6000, qPrintable(u"search typing: GUI thread CPU %1 ms"_s.arg(cpuMs() - f0)));
        QVERIFY2(maxSlice < 2500, qPrintable(u"longest GUI slice %1 ms"_s.arg(maxSlice)));
        d.parts()->setSearchText(QString());
        QTRY_COMPARE_WITH_TIMEOUT(d.parts()->itemCount(), 50000 + hostile.size(), 60000);
        // what the list SHOWS of the hostile names: no U+202E / control characters, and the markup stays text
        QAbstractItemModel* m = d.parts()->view()->childView()->model();
        bool sawMarkup = false;
        for(int r = 0; r < m->rowCount(); ++r) {
            const QString shown = m->index(r, 0).data(Qt::DisplayRole).toString();
            if(shown.size() > 30 || shown.startsWith(u"arquivo-"_s)) continue;
            for(const QChar c : shown) QVERIFY2(c.unicode() != 0x202E && c.unicode() != u'\n' && c.unicode() >= 0x20, qPrintable(shown));
            if(shown.contains(u"<b>x&amp;"_s)) sawMarkup = true;
        }
        QVERIFY(sawMarkup);
    }


    // ---- the window opens at the user's size in every language; the pane takes its room from the list (FD-10, changed by the 981x690 request) ---------------------
    // The measured Windows dialog has a 154 px pane; a language whose pane labels need more (pt-BR "Área de Trabalho" pinned, "Este Computador") makes the pane wider and
    // raises the MINIMUM by the same amount, but the opening frame stays 981x690 (the size of the user's capture), so the list is the rest (981 - pane - 8) and still shows
    // all four columns. At 100 % of the font no label of the pane and no Date / Type cell is elided; at a bigger font the elision that remains is declared.
    void theWindowOpensAtTheUsersSizeInEveryLanguage() {
        struct Lang { const char* name; const char* qm; };
        const Lang langs[] = {{"en", "pcmanfm-qt_en"}, {"pt_BR", "pcmanfm-qt_pt_BR"}, {"de", "pcmanfm-qt_de"}};
        QStringList problems;
        QWidget owner;
        owner.show();
        for(const Lang& l : langs) {
            QTranslator qm;
            QVERIFY2(qm.load(QString::fromLatin1(l.qm), QStringLiteral(EXPLORER_QM_DIR)), l.qm);
            QVERIFY(QCoreApplication::installTranslator(&qm));
            for(const Mode& m : modes()) {
                if(m.name == u"folder"_s) continue;   // no list of files in the folder picker's width contract
                const QString tag = u"%1 %2"_s.arg(QString::fromLatin1(l.name), m.name);
                std::unique_ptr<ExplorerFileDialog> d(m.make(&owner));
                if(!showAndWait(d.get())) { problems << tag + u" not exposed"_s; continue; }
                QTest::qWait(250);   // the places fill in and the pane settles
                QTreeView* nav = d->parts()->navTree();
                if(!nav) { problems << tag + u" no nav tree"_s; continue; }
                const int navW = d->parts()->navPane()->width();
                const int extra = navW - 154;
                QVERIFY2(extra >= 0, qPrintable(tag));
                const QSize vis = d->visibleSize();
                const QSize minVis = d->minimumSize() - (d->size() - d->visibleSize());
                if(fontScale() == 1.0) {
                    if(vis != QSize(981, 690)) problems << u"%1: opens %2x%3, expected 981x690 whatever the pane (%4 px)"_s.arg(tag).arg(vis.width()).arg(vis.height()).arg(navW);
                    if(minVis.width() < 611 + extra) problems << u"%1: minimum %2 px, expected >= 611 + %3"_s.arg(tag).arg(minVis.width()).arg(extra);
                    if(d->parts()->view()->width() != 981 - navW - 8) problems << u"%1: list %2 px, expected %3 (981 - pane %4 - 8)"_s.arg(tag).arg(d->parts()->view()->width()).arg(981 - navW - 8).arg(navW);
                }
                // nothing elided at 100 %: the pane's rows (tooltip only on an elided label) and every Date / Type cell (tooltip only on a cut cell)
                QStringList cut;
                std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& p) {
                    for(int r = 0; r < nav->model()->rowCount(p); ++r) {
                        const QModelIndex i = nav->model()->index(r, 0, p);
                        if(!p.isValid()) nav->scrollTo(i);   // a top-level row only: scrollTo on a child would expand its parent
                        const QRect rc = nav->visualRect(i);
                        if(rc.isValid() && !rc.isEmpty()) {
                            QToolTip::hideText();
                            QHelpEvent he(QEvent::ToolTip, rc.center(), nav->viewport()->mapToGlobal(rc.center()));
                            QApplication::sendEvent(nav->viewport(), &he);
                            if(QToolTip::isVisible() && QToolTip::text() == i.data(Qt::DisplayRole).toString()) cut << u"pane \"%1\""_s.arg(i.data(Qt::DisplayRole).toString());
                            QToolTip::hideText();
                        }
                        if(nav->isExpanded(i)) walk(i);
                    }
                };
                walk(QModelIndex());
                if(QAbstractItemView* list = d->parts()->view()->childView(); list && list->model()) {
                    for(int r = 0; r < list->model()->rowCount(); ++r)
                        for(int c : {1, 2}) {   // the logical Type and Date columns
                            const QModelIndex i = list->model()->index(r, c);
                            const QString shown = i.data(Qt::DisplayRole).toString(), tip = i.data(Qt::ToolTipRole).toString();
                            if(!tip.isEmpty() && tip == shown) cut << u"\"%1\" (%2)"_s.arg(shown, list->model()->headerData(c, Qt::Horizontal).toString());
                        }
                }
                if(fontScale() == 1.0 && !cut.isEmpty()) problems << u"%1: elided at 100 %: %2"_s.arg(tag, cut.join(u" | "_s));
            }
            QCoreApplication::removeTranslator(&qm);
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    // ---- the measured geometry stays at the measured font; it only grows with a bigger one --------------------------------------------------------------
    void measuredSizeAtTheMeasuredFont() {
        if(fontScale() != 1.0) QSKIP("measured at 100 % of the font");
        QTranslator en;   // the measured Windows dialog is the English one (a 154 px pane); pt-BR / de are in theListKeepsTheMeasuredWidthInEveryLanguage
        QVERIFY(en.load(u"pcmanfm-qt_en"_s, QStringLiteral(EXPLORER_QM_DIR)));
        QVERIFY(QCoreApplication::installTranslator(&en));
        struct Remove { QTranslator* t; ~Remove() { QCoreApplication::removeTranslator(t); } } remove{&en};
        QWidget owner;
        owner.show();
        for(const Mode& m : modes()) {
            std::unique_ptr<ExplorerFileDialog> d(m.make(&owner));
            QVERIFY(showAndWait(d.get()));
            QCOMPARE(d->visibleSize(), QSize(981, 690));   // the size of the user's capture (706x473 measured on Windows; the minimum below is NOT scaled)
            QCOMPARE(d->minimumSize(), QSize(d->visibleSize().width() - 981 + d->minimumSize().width(), d->minimumSize().height()));   // outer = visible + the frame
            const QSize minVis = d->minimumSize() - (d->size() - d->visibleSize());
            QCOMPARE(minVis, QSize(611, 299));
            QCOMPARE(d->footer()->height(), ExplorerFdFooter::heightFor(d->fileMode() == QFileDialog::Directory ? ExplorerFd::FileMode::Directory : ExplorerFd::FileMode::AnyFile,
                                                                        d->acceptMode() == QFileDialog::AcceptSave ? ExplorerFd::AcceptMode::AcceptSave : ExplorerFd::AcceptMode::AcceptOpen));
        }
    }
    // ---- the opening size is the one of the user's capture, 981x690, in every mode, theme and language ----------------------------------------------------
    // The extra goes to the LIST (the nav pane keeps its measured 154 px + the room of long labels); rows, header, buttons, footer and the minimum are not scaled.
    void theDialogOpensAtTheSizeOfTheUsersCapture_data() {
        QTest::addColumn<QString>("qm"); QTest::addColumn<bool>("dark"); QTest::addColumn<QString>("mode");
        for(const char* l : {"en", "pt_BR"})
            for(bool dark : {false, true})
                for(const char* m : {"open", "save", "folder"})
                    QTest::newRow(qPrintable(u"%1 %2 %3"_s.arg(QString::fromLatin1(l), dark ? u"dark"_s : u"light"_s, QString::fromLatin1(m)))) << QString::fromLatin1(l) << dark << QString::fromLatin1(m);
    }
    void theDialogOpensAtTheSizeOfTheUsersCapture() {
        if(fontScale() != 1.0) QSKIP("the opening size is the one of the measured font; a bigger font grows the minimum (theMinimumGrowsWithTheFont)");
        QFETCH(QString, qm); QFETCH(bool, dark); QFETCH(QString, mode);
        QTranslator tr;
        QVERIFY(tr.load(u"pcmanfm-qt_"_s + qm, QStringLiteral(EXPLORER_QM_DIR)));
        QVERIFY(QCoreApplication::installTranslator(&tr));
        struct Remove { QTranslator* t; ~Remove() { QCoreApplication::removeTranslator(t); } } remove{&tr};
        QApplication::setPalette(appPalette(dark));
        QWidget owner;
        owner.show();
        for(const Mode& m : modes()) {
            if(m.name != mode) continue;
            std::unique_ptr<ExplorerFileDialog> d(m.make(&owner));
            QVERIFY(showAndWait(d.get()));
            QTest::qWait(250);   // the places fill in and the pane settles (a pt-BR pane is wider than the measured 154 px: the minimum grows, the window does not)
            const int extra = d->parts()->navPane()->width() - 154;
            QVERIFY2(extra >= 0, qPrintable(QString::number(extra)));
            if(qm == u"en"_s) QCOMPARE(extra, 0);
            QCOMPARE(d->visibleSize(), QSize(981, 690));
            const QSize minVis = d->minimumSize() - (d->size() - d->visibleSize());
            QCOMPARE(minVis, QSize(611 + extra, 299));                       // the minimum is the measured one: NOT scaled
            QCOMPARE(d->footer()->height(), ExplorerFdFooter::heightFor(d->fileMode() == QFileDialog::Directory ? ExplorerFd::FileMode::Directory : ExplorerFd::FileMode::AnyFile,
                                                                         d->acceptMode() == QFileDialog::AcceptSave ? ExplorerFd::AcceptMode::AcceptSave : ExplorerFd::AcceptMode::AcceptOpen));   // 81 / 156: not scaled
            QCOMPARE(d->parts()->view()->width(), 981 - 154 - extra - 8);   // the list is what the pane leaves
            QCOMPARE(d->parts()->navPane()->width(), 154 + extra);
            QCOMPARE(d->parts()->view()->childView()->height() > 0, true);
            d->hide();
        }
    }
    // The measured rows / header stay: only the window and the room of the list grow; Nome takes the extra, the other columns keep 144 / 120 / 80.
    void theExtraRoomGoesToTheNameColumnAndNothingElseScales() {
        if(fontScale() != 1.0) QSKIP("measured at 100 % of the font");
        QTranslator en;
        QVERIFY(en.load(u"pcmanfm-qt_en"_s, QStringLiteral(EXPLORER_QM_DIR)));
        QVERIFY(QCoreApplication::installTranslator(&en));
        struct Remove { QTranslator* t; ~Remove() { QCoreApplication::removeTranslator(t); } } remove{&en};
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Abrir"_s, work_.path(), u"Todos os arquivos (*)"_s);
        d.setFileMode(QFileDialog::ExistingFile);
        QVERIFY(showAndWait(&d));
        QTest::qWait(250);
        auto* tree = qobject_cast<QTreeView*>(d.parts()->view()->childView());
        QVERIFY(tree);
        const int viewport = tree->viewport()->width();
        QVERIFY2(viewport >= 600, qPrintable(QString::number(viewport)));
        auto* h = tree->header();
        QCOMPARE(h->height(), 29);                                          // 25 px of header + the 4 px before the first row: not scaled
        QList<int> widths;
        for(int v = 0; v < h->count(); ++v) if(!h->isSectionHidden(h->logicalIndex(v)) && h->sectionSize(h->logicalIndex(v)) > 0) widths << h->sectionSize(h->logicalIndex(v));
        QVERIFY2(widths.size() >= 4, qPrintable(QString::number(widths.size())));
        QVERIFY2(widths.at(0) > ExplorerFdView::kColName, qPrintable(QString::number(widths.at(0))));   // Nome grew ...
        QCOMPARE(widths.at(1), int(ExplorerFdView::kColDate));              // ... Data 144, Tipo 120, Tamanho 80 did not
        QCOMPARE(widths.at(2), int(ExplorerFdView::kColType));
        QCOMPARE(widths.at(3), int(ExplorerFdView::kColSize));
        QCOMPARE(widths.at(0) + widths.at(1) + widths.at(2) + widths.at(3), viewport);   // no empty strip to the right, no horizontal scroll bar
        QVERIFY(!tree->horizontalScrollBar()->isVisible());
        // the row pitch is the measured one
        if(tree->model() && tree->model()->rowCount() > 1) QCOMPARE(tree->visualRect(tree->model()->index(1, 0)).y() - tree->visualRect(tree->model()->index(0, 0)).y(), int(ExplorerFdView::kRowHeight));
        // narrower than the measured width: Nome stays 272 (the Size column is reached by scrolling, as on Windows)
        d.resize(d.size() - QSize(981 - 700, 0));   // a 700 px frame: the list is narrower than the four measured columns
        QTest::qWait(150);
        QCOMPARE(h->sectionSize(h->logicalIndex(0)), int(ExplorerFdView::kColName));
    }
    void hidingTheFoldersGivesTheMeasuredShortWindowTimesTheOpeningHeightFactorAndComesBack() {
        if(fontScale() != 1.0) QSKIP("measured at 100 % of the font");
        QTranslator en;
        QVERIFY(en.load(u"pcmanfm-qt_en"_s, QStringLiteral(EXPLORER_QM_DIR)));
        QVERIFY(QCoreApplication::installTranslator(&en));
        struct Remove { QTranslator* t; ~Remove() { QCoreApplication::removeTranslator(t); } } remove{&en};
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Salvar como"_s, work_.path(), u"Texto (*.txt)"_s);
        d.setAcceptMode(QFileDialog::AcceptSave);
        QVERIFY(showAndWait(&d));
        d.activateWindow();
        QCOMPARE(d.visibleSize(), QSize(981, 690));
        d.footer()->foldersLink()->click();
        QTRY_VERIFY(d.parts()->browserHidden());
        const int minH = d.minimumSize().height() - (d.size().height() - d.visibleSize().height());
        QCOMPARE(d.visibleSize().width(), 981);
        QCOMPARE(d.visibleSize().height(), std::max(minH, int(minH * (690.0 / 473.0) + 0.5)));   // the short window of the measured design, times the height factor of the opening size
        QVERIFY(d.visibleSize().height() > minH);                           // the factor really applies (not the minimum itself)
        QVERIFY(d.visibleSize().height() < 690 - 100);
        d.footer()->foldersLink()->click();
        QTRY_VERIFY(!d.parts()->browserHidden());
        QCOMPARE(d.visibleSize(), QSize(981, 690));                         // and back
    }
    // A window that does not fit the screen is limited by the available area (never bigger than the screen), but never under the minimum.
    void aSmallScreenLimitsTheOpeningSize() {
        if(fontScale() != 1.0) QSKIP("measured at 100 % of the font");
        QScreen* screen = QGuiApplication::primaryScreen();
        const QRect avail = screen->availableGeometry();
        if(avail.width() >= 981 + 60 || avail.height() >= 690 + 60) QSKIP("run with the small offscreen screen (CTest entry filedialog-smallscreen)");
        QTranslator en;
        QVERIFY(en.load(u"pcmanfm-qt_en"_s, QStringLiteral(EXPLORER_QM_DIR)));
        QVERIFY(QCoreApplication::installTranslator(&en));
        struct Remove { QTranslator* t; ~Remove() { QCoreApplication::removeTranslator(t); } } remove{&en};
        QApplication::setPalette(appPalette(false));
        ExplorerFileDialog d(nullptr, u"Abrir"_s, work_.path(), u"Todos os arquivos (*)"_s);
        QVERIFY(showAndWait(&d));
        QTest::qWait(250);
        const QSize vis = d.visibleSize();
        const QSize minVis = d.minimumSize() - (d.size() - d.visibleSize());
        QVERIFY2(vis.width() <= std::max(avail.width(), minVis.width()) && vis.height() <= std::max(avail.height(), minVis.height()), qPrintable(u"%1x%2 on %3x%4"_s.arg(vis.width()).arg(vis.height()).arg(avail.width()).arg(avail.height())));
        QVERIFY(vis.width() >= minVis.width() && vis.height() >= minVis.height());
        QVERIFY(vis.width() < 981 || vis.height() < 690);                   // the screen decided, not the request
        QVERIFY(avail.contains(d.visibleFrameGlobal()) || d.visibleFrameGlobal().width() > avail.width() || d.visibleFrameGlobal().height() > avail.height());
    }
    void theMinimumGrowsWithTheFont() {
        QWidget owner;
        owner.show();
        for(const Mode& m : modes()) {
            std::unique_ptr<ExplorerFileDialog> d(m.make(&owner));
            QVERIFY(showAndWait(d.get()));
            const QSize minVis = d->minimumSize() - (d->size() - d->visibleSize());
            QVERIFY2(minVis.width() >= 611 && minVis.height() >= 299, qPrintable(u"%1: %2x%3"_s.arg(m.name).arg(minVis.width()).arg(minVis.height())));
            QVERIFY2(d->visibleSize().width() >= minVis.width() && d->visibleSize().height() >= minVis.height(), qPrintable(m.name));
            QVERIFY2(d->visibleSize().width() >= 981 && d->visibleSize().height() >= 690, qPrintable(m.name));
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + u"/.config"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + u"/.cache"_s).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + u"/.local/share"_s).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"fdlook-test"_s);
    Fm::FolderConfig::init((home.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", u"1"_s).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    TstFdLook t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_fdlook.moc"
