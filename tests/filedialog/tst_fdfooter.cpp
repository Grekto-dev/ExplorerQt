// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-2c (footer: name, type, buttons, autocomplete, boxes). Measured Windows 11 geometry (.state/p8/w31-ref: open-light, save-light,
// folder-light, dark, round2/B,C,F,I,J), suggestions without blocking the GUI thread, the boxes driven by keys, and a RED-by-mutation pair
// for the overwrite confirmation (the commit()'s identity re-check is the core's: tst_fdcore).
#include "explorerfdfooter.h"

#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorermessagebox.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDialog>
#include <QDirIterator>
#include <QVBoxLayout>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QScreen>
#include <QPushButton>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <QtTest>

#include <atomic>
#include <ctime>
#include <functional>
#include <unistd.h>

using namespace Qt::StringLiterals;
using ExplorerFd::AcceptMode;
using ExplorerFd::FileMode;

namespace {

QPalette makePalette(bool dark) {
    QPalette p;
    const QColor window = dark ? QColor(0x2c, 0x2c, 0x2c) : QColor(0xf0, 0xf0, 0xf0);
    const QColor text = dark ? QColor(Qt::white) : QColor(Qt::black);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, dark ? QColor(0x20, 0x20, 0x20) : QColor(Qt::white));
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, window);
    p.setColor(QPalette::ButtonText, text);
    return p;
}

QString hex(const QColor& c) { return c.name(QColor::HexRgb).toUpper(); }

double cpuMs() {
    timespec ts {};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return double(ts.tv_sec) * 1000.0 + double(ts.tv_nsec) / 1.0e6;
}

QList<ExplorerFd::NameFilter> filters() {
    ExplorerFd::NameFilter text;
    text.label = u"Documentos de Texto (*.txt)"_s;
    text.display = text.label;
    text.patterns = {u"*.txt"_s};
    ExplorerFd::NameFilter all;
    all.label = u"Todos os arquivos (*.*)"_s;
    all.display = all.label;
    all.patterns = {u"*"_s};
    return {text, all};
}

// Fs seam: real file system, but the listing is whatever the test says (50 000 names, a folder that never answers).
class ListFs : public ExplorerFd::Fs {
public:
    std::function<ExplorerFd::Listing(const QString&, int)> onList;
    ExplorerFd::FileFacts lstat(const QString& p) const override { return ExplorerFd::Fs::real().lstat(p); }
    ExplorerFd::FileFacts stat(const QString& p) const override { return ExplorerFd::Fs::real().stat(p); }
    ExplorerFd::Listing list(const QString& d, int limit) const override { return onList ? onList(d, limit) : ExplorerFd::Fs::real().list(d, limit); }
};

struct BoxRecord {
    QString title, text, info;
    QStringList buttons;
    QString defaultButton, escapeButton;
    Qt::TextFormat format = Qt::AutoText;
    ExplorerMessageBoxSpec::Profile profile = ExplorerMessageBoxSpec::Profile::Shell;
    qint64 openedMs = 0;
    QPoint center;
    bool fitsScreen = false;
};

// Drives every ExplorerMessageBox that opens (the one footer.submit() runs with exec()): records what the box says and calls `act`.
class BoxDriver : public QObject {
public:
    explicit BoxDriver(std::function<void(ExplorerMessageBox*, int)> act): act_(std::move(act)) {
        clock_.start();
        timer_.setInterval(15);
        connect(&timer_, &QTimer::timeout, this, [this] { poll(); });
        timer_.start();
    }
    QList<BoxRecord> seen;
private:
    void poll() {
        auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget());
        if(!box || box->property("fdDriven").toBool()) return;   // a box is marked, not remembered by address: the next one may reuse it (a stack object)
        box->setProperty("fdDriven", true);
        box->ensureBuilt();
        BoxRecord r;
        const auto& spec = box->spec();
        r.title = spec.title;
        r.text = spec.text;
        r.info = spec.informativeText;
        for(const auto& b : spec.orderedButtons()) {
            QString t = b.text;
            t.remove(u'&');
            r.buttons << t;
            if(b.id == spec.resolvedDefaultId()) r.defaultButton = t;
            if(b.id == spec.resolvedEscapeId()) r.escapeButton = t;
        }
        r.format = box->panel() && box->panel()->textLabel() ? box->panel()->textLabel()->textFormat() : spec.textFormat;
        r.profile = spec.profile;
        r.openedMs = clock_.elapsed();
        if(box->panel()) {
            const QRect frame = box->panel()->frameRect();
            r.center = box->mapToGlobal(frame.center());
            r.fitsScreen = box->screen() && box->screen()->availableGeometry().contains(QRect(box->mapToGlobal(frame.topLeft()), frame.size()));
        }
        seen << r;
        const int index = int(seen.size()) - 1;
        QPointer<ExplorerMessageBox> guard(box);
        QTimer::singleShot(0, this, [this, guard, index] { if(guard) act_(guard.data(), index); });
    }
    std::function<void(ExplorerMessageBox*, int)> act_;
    QTimer timer_;
    QElapsedTimer clock_;
};

// Enter goes to the widget that has the focus in the box (the default button), like a user's key
void enterOn(ExplorerMessageBox* box) {
    QWidget* target = box->focusWidget() ? box->focusWidget() : box;
    QTest::keyClick(target, Qt::Key_Return);
}

void clickBoxButton(ExplorerMessageBox* box, const QString& plainText) {
    for(const auto& b : box->spec().orderedButtons()) {
        QString t = b.text;
        t.remove(u'&');
        if(t == plainText) { box->button(b.id)->click(); return; }
    }
    QFAIL(qPrintable(u"no button "_s + plainText));
}

}  // namespace

class TstFdFooter : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    QTimer* watchdog_ = nullptr;
    bool stuck_ = false;
    QString p(const QString& name) const { return dir_.filePath(name); }
    void touchFile(const QString& name, const QByteArray& content = "x") {
        QFile f(p(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(content);
    }
    // a footer at its measured width, shown and active, field focused
    std::unique_ptr<ExplorerFdFooter> make(FileMode fm, AcceptMode am, int width = 704) {
        auto f = std::make_unique<ExplorerFdFooter>();
        f->setFileMode(fm);
        f->setAcceptMode(am);
        f->setDirectory(dir_.path());
        f->setNameFilters(filters());
        f->setCurrentFilter(0);
        if(!f->nameCombo() || !f->nameCombo()->lineEdit() || !f->typeCombo() || !f->acceptButton() || !f->cancelButton()) {
            QTest::qFail("the footer has no child widgets", __FILE__, __LINE__);
            return nullptr;
        }
        f->resize(width, f->height());
        f->move(200, 200);
        f->show();
        f->activateWindow();
        if(!QTest::qWaitForWindowExposed(f.get())) { QTest::qFail("not exposed", __FILE__, __LINE__); return nullptr; }
        f->nameCombo()->lineEdit()->setFocus();
        return f;
    }
    QRect rel(const ExplorerFdFooter& f, QWidget* w) const { return QRect(w->mapTo(&f, QPoint(0, 0)), w->size()); }
    QLabel* labelOf(const ExplorerFdFooter& f, const QString& text) {
        for(QLabel* l : f.findChildren<QLabel*>()) { QString t = l->text(); t.remove(u'&'); if(t == text) return l; }
        return nullptr;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        bool okScale = false;   // the CTest matrix of FD-4 runs this binary at font 100 / 120 / 150 %: the logical geometry must not move
        const double fontScale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", u"1"_s).toDouble(&okScale);
        if(okScale && fontScale != 1.0) {
            QFont font = QApplication::font();
            font.setPointSizeF(font.pointSizeF() * fontScale);
            QApplication::setFont(font);
        }
        qunsetenv("EXPLORER_TRANSFER_THEME");
        QApplication::setPalette(makePalette(false));
        ExplorerFdFooter::setBoxShieldMsForTesting(0);
        ExplorerFdFooter::setCompletionTimeoutMsForTesting(4000);
        QDir().mkpath(p(u"Livros"_s));
        QDir().mkpath(p(u"Documentos"_s));
        for(const char* n : {"a.txt", "b.log", "leia-me.txt", "lista.txt", "dados.csv", "relatorio.txt"}) touchFile(QString::fromLatin1(n));
    }
    void init() {
        // a box that no driver answers would hang the CTest: close it after 6 s and fail the slot
        watchdog_ = new QTimer(this);
        watchdog_->setInterval(6000);
        connect(watchdog_, &QTimer::timeout, this, [this] {
            if(auto* w = QApplication::activeModalWidget()) { stuck_ = true; w->close(); }
        });
        watchdog_->start();
        stuck_ = false;
        ExplorerFdFooter::setBoxShieldMsForTesting(0);
        qunsetenv("EXPLORER_TRANSFER_THEME");
        QApplication::setPalette(makePalette(false));
    }
    void cleanup() {
        delete watchdog_;
        watchdog_ = nullptr;
        QVERIFY2(!stuck_, "a modal box nobody answered had to be closed by the watchdog");
    }

    // ---- geometry (measured; logical px, so it holds at DPR 1 / 1.5 / 2 and at any font) -------------------------------------------
    void openFooterHasTheMeasuredGeometry() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QCOMPARE(f->height(), 81);
        QCOMPARE(ExplorerFdFooter::heightFor(FileMode::ExistingFile, AcceptMode::AcceptOpen), 81);
        QVERIFY(f->nameCombo() && f->typeCombo() && f->acceptButton() && f->cancelButton());
        QCOMPARE(rel(*f, f->nameCombo()), QRect(171, 9, 316, 24));
        QCOMPARE(rel(*f, f->typeCombo()), QRect(499, 9, 188, 23));
        QCOMPARE(rel(*f, f->acceptButton()), QRect(499, 38, 88, 26));
        QCOMPARE(rel(*f, f->cancelButton()), QRect(599, 38, 88, 26));
        QCOMPARE(f->width() - (599 + 88), 17);
        QCOMPARE(f->nameCombo()->isEditable(), true);
        QCOMPARE(f->acceptButton()->text().remove(u'&'), u"Abrir"_s);
        QCOMPARE(f->cancelButton()->text().remove(u'&'), u"Cancelar"_s);
        QVERIFY(f->acceptButton()->isEnabled());   // measured: an empty field leaves "Abrir" enabled
        QLabel* nome = labelOf(*f, u"Nome:"_s);
        QVERIFY(nome);
        QVERIFY(nome->isVisible());
        QCOMPARE(nome->textFormat(), Qt::PlainText);
        QVERIFY(nome->geometry().right() < f->nameCombo()->x());
        QVERIFY(std::abs(nome->geometry().center().y() - rel(*f, f->nameCombo()).center().y()) <= 1);   // measured: centred on the field
        QVERIFY(nome->geometry().x() >= 100);   // measured x = 130 (36 px wide)
    }
    void typeComboFollowsTheRightEdgeWhenTheDialogGrows() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen, 904);
        QVERIFY(f);
        QCOMPARE(rel(*f, f->typeCombo()), QRect(699, 9, 188, 23));
        QCOMPARE(rel(*f, f->acceptButton()).x(), 699);
        QCOMPARE(rel(*f, f->cancelButton()).right() + 1, 904 - 17);
        QCOMPARE(rel(*f, f->nameCombo()).x(), 171);
        QCOMPARE(rel(*f, f->nameCombo()).right() + 1, 699 - 12);
    }
    void folderFooterHasNoTypeComboAndTheWideButton() {
        auto f = make(FileMode::Directory, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QCOMPARE(f->height(), 81);
        QVERIFY(!f->typeCombo()->isVisible());
        QVERIFY(labelOf(*f, u"Pasta:"_s));
        QCOMPARE(rel(*f, f->nameCombo()), QRect(166, 10, 521, 23));
        QCOMPARE(rel(*f, f->acceptButton()), QRect(462, 38, 125, 26));
        QCOMPARE(rel(*f, f->cancelButton()), QRect(599, 38, 88, 26));
        QCOMPARE(f->acceptButton()->text().remove(u'&'), u"Selecionar pasta"_s);
        QVERIFY(f->acceptButton()->isEnabled());   // measured: stays enabled with the field empty
    }
    void saveFooterHasTwoRowsAndTheButtonStrip() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        QCOMPARE(f->height(), 156);
        QCOMPARE(rel(*f, f->nameCombo()), QRect(125, 10, 574, 24));
        QCOMPARE(rel(*f, f->typeCombo()), QRect(125, 35, 574, 23));
        QCOMPARE(rel(*f, f->acceptButton()), QRect(499, 113, 88, 26));
        QCOMPARE(rel(*f, f->cancelButton()), QRect(599, 113, 88, 26));
        QCOMPARE(f->acceptButton()->text().remove(u'&'), u"Salvar"_s);
        QLabel* tipo = labelOf(*f, u"Tipo:"_s);   // "Tipo:", not "Salvar como tipo:"
        QVERIFY(tipo && tipo->isVisible());
        QVERIFY(labelOf(*f, u"Nome:"_s)->isVisible());
        QVERIFY(tipo->geometry().right() < f->typeCombo()->x());
    }
    // FD-10: the Windows pt-BR Save dialog says "Tipo:" like Open (measured, save-light/RESUMO.md), so only English tells the two apart.
    void theTypeLabelOfSaveIsSaveAsTypeOnlyInEnglish() {
        struct Lang { const char* qm; QString open, save; };
        const Lang langs[] = {{"pcmanfm-qt_en", u"Files of type:"_s, u"Save as type:"_s}, {"pcmanfm-qt_en_GB", u"Files of type:"_s, u"Save as type:"_s},
                              {"pcmanfm-qt_pt_BR", u"Tipo:"_s, u"Tipo:"_s}, {"pcmanfm-qt_de", u"Dateityp:"_s, u"Dateityp:"_s}, {"", u"Tipo:"_s, u"Tipo:"_s}};
        for(const Lang& l : langs) {
            QTranslator qm;
            if(*l.qm) {
                QVERIFY2(qm.load(QString::fromLatin1(l.qm), QStringLiteral(EXPLORER_QM_DIR)), l.qm);
                QVERIFY(QCoreApplication::installTranslator(&qm));
            }
            auto open = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
            auto save = make(FileMode::AnyFile, AcceptMode::AcceptSave);
            QVERIFY(open && save);
            QVERIFY2(labelOf(*open, l.open), l.qm);
            QVERIFY2(labelOf(*save, l.save), qPrintable(QString::fromLatin1(l.qm) + u" save"_s));
            QCoreApplication::removeTranslator(&qm);
        }
    }
    void callerLabelsAreShownAsPlainText() {
        auto f = make(FileMode::ExistingFiles, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->setLabelText(QFileDialog::Accept, u"Importar"_s);
        f->setLabelText(QFileDialog::Reject, u"Voltar"_s);
        f->setLabelText(QFileDialog::FileName, u"<b>Arquivo</b>:"_s);
        QCOMPARE(f->acceptButton()->text(), u"Importar"_s);
        QCOMPARE(f->cancelButton()->text(), u"Voltar"_s);
        QLabel* l = labelOf(*f, u"<b>Arquivo</b>:"_s);
        QVERIFY(l);
        QCOMPARE(l->textFormat(), Qt::PlainText);
    }

    // ---- pixels (measured colours) -----------------------------------------------------------------------------------------------------
    void lightPixelsMatchTheMeasuredFooter() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->typeCombo()->setFocus();   // so the name field shows its idle border too
        QTest::qWait(30);
        const QImage img = f->grab().toImage();
        const double dpr = img.devicePixelRatio();
        auto px = [&](double x, double y) { return QColor(img.pixel(int((x + 0.5) * dpr), int((y + 0.5) * dpr))); };
        QCOMPARE(hex(px(5, 5)), u"#F0F0F0"_s);                       // strip
        QCOMPARE(hex(px(f->width() - 3, f->height() - 3)), u"#F0F0F0"_s);
        const QRect ok = rel(*f, f->acceptButton());
        QCOMPARE(hex(px(ok.x() + 4, ok.y() + 13)), u"#FDFDFD"_s);   // body of the button (the 86 x 24 inside the 88 x 26 slot)
        QCOMPARE(hex(px(ok.x() + 1, ok.y() + 1 + 12)).size(), 7);
        if(dpr == 1.0) {
            QCOMPARE(hex(px(ok.x(), ok.y() + 12)), u"#F0F0F0"_s);       // the 1 px of the slot around the visible button
            QCOMPARE(hex(px(ok.x() + 1, ok.y() + 12)), u"#0078D4"_s);    // default button: 1 px #0078D4
            QCOMPARE(hex(px(ok.x() + 40, ok.y() + 1)), u"#0078D4"_s);
            QCOMPARE(hex(px(ok.x() + 40, ok.y() + 24)), u"#006BBE"_s);   // lower edge #006BBE
            const QRect cancel = rel(*f, f->cancelButton());
            QCOMPARE(hex(px(cancel.x() + 1, cancel.y() + 12)), u"#D0D0D0"_s);
            QCOMPARE(hex(px(cancel.x() + 40, cancel.y() + 24)), u"#BABABA"_s);
            QCOMPARE(hex(px(cancel.x() + 4, cancel.y() + 13)), u"#FDFDFD"_s);   // left of the caption, whatever the font
            const QRect type = rel(*f, f->typeCombo());
            QCOMPARE(hex(px(type.x(), type.y() + 10)), u"#D2D2D2"_s);
            QCOMPARE(hex(px(type.x() + 60, type.bottom())), u"#BCBCBC"_s);
            QCOMPARE(hex(px(type.x() + 60, type.y() + 2)), u"#FDFDFD"_s);
            const QRect name = rel(*f, f->nameCombo());
            QCOMPARE(hex(px(name.x() + 100, name.y() + 12)), u"#FFFFFF"_s);   // the field is white
        }
    }
    void nameFieldShowsTheBlueFocusBorderAtDpr1() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->nameCombo()->lineEdit()->setFocus();
        QTest::qWait(30);
        const QImage img = f->grab().toImage();
        if(img.devicePixelRatio() != 1.0) QSKIP("exact pixel rows are asserted at DPR 1 only");
        const QRect name = rel(*f, f->nameCombo());
        QCOMPARE(hex(QColor(img.pixel(name.x(), name.y() + 12))), u"#0078D4"_s);
        QCOMPARE(hex(QColor(img.pixel(name.x() + 100, name.y()))), u"#0078D4"_s);
        QCOMPARE(hex(QColor(img.pixel(name.x() + 100, name.bottom()))), u"#0078D4"_s);
    }
    void darkPixelsMatchTheMeasuredFooter() {
        QApplication::setPalette(makePalette(true));
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->typeCombo()->setFocus();
        QTest::qWait(30);
        const QImage img = f->grab().toImage();
        const double dpr = img.devicePixelRatio();
        auto px = [&](double x, double y) { return QColor(img.pixel(int((x + 0.5) * dpr), int((y + 0.5) * dpr))); };
        QCOMPARE(hex(px(5, 5)), u"#383838"_s);
        {   // the name field is a plain fill drawn by the footer, whatever the palette's Base is (#202020 here)
            const QRect nm = rel(*f, f->nameCombo());
            QCOMPARE(hex(px(nm.x() + 100, nm.y() + 12)), u"#333333"_s);          // idle (INFERRED: the combos' fill)
            f->nameCombo()->lineEdit()->setFocus();
            QTest::qWait(30);
            const QImage focused = f->grab().toImage();
            QCOMPARE(hex(QColor(focused.pixel(int((nm.x() + 100.5) * dpr), int((nm.y() + 12.5) * dpr)))), u"#383838"_s);   // measured
            f->typeCombo()->setFocus();
            QTest::qWait(30);
        }
        const QRect ok = rel(*f, f->acceptButton());
        QCOMPARE(hex(px(ok.x() + 4, ok.y() + 13)), u"#333333"_s);
        if(dpr == 1.0) {
            QCOMPARE(hex(px(ok.x() + 1, ok.y() + 12)), u"#FFFFFF"_s);    // default button: white border in dark
            const QRect type = rel(*f, f->typeCombo());
            QCOMPARE(hex(px(type.x(), type.y() + 10)), u"#9B9B9B"_s);
            QCOMPARE(hex(px(type.x() + 60, type.y() + 2)), u"#333333"_s);
            const QRect cancel = rel(*f, f->cancelButton());
            QCOMPARE(hex(px(cancel.x() + 1, cancel.y() + 12)), u"#9B9B9B"_s);
        }
    }
    void saveFooterBlocksAreMeasured() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        const QImage img = f->grab().toImage();
        const double dpr = img.devicePixelRatio();
        auto px = [&](double x, double y) { return QColor(img.pixel(int((x + 0.5) * dpr), int((y + 0.5) * dpr))); };
        QCOMPARE(hex(px(60, 60)), u"#F9F9F9"_s);    // upper block with the Name / Type rows
        QCOMPARE(hex(px(60, 145)), u"#F0F0F0"_s);   // button strip (below the \"Ocultar pastas\" link, which has x 10..109, y 116..138)
        QCOMPARE(hex(px(300, 130)), u"#F0F0F0"_s);
        QApplication::setPalette(makePalette(true));
        QTRY_COMPARE(hex(QColor(f->grab().toImage().pixel(int(60.5 * dpr), int(60.5 * dpr)))), u"#383838"_s);   // the live theme switch
    }
    void liveThemeSwitchRepaintsTheFooter() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        auto bg = [&] { const QImage img = f->grab().toImage(); return QColor(img.pixel(int(5.5 * img.devicePixelRatio()), int(5.5 * img.devicePixelRatio()))); };
        QCOMPARE(hex(bg()), u"#F0F0F0"_s);
        QApplication::setPalette(makePalette(true));
        QTRY_COMPARE(hex(bg()), u"#383838"_s);
        QApplication::setPalette(makePalette(false));
        QTRY_COMPARE(hex(bg()), u"#F0F0F0"_s);
    }

    // ---- focus, Tab, mnemonics ---------------------------------------------------------------------------------------------------------
    void tabOrderIsNameTypeAcceptCancel() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QLineEdit* le = f->nameCombo()->lineEdit();
        QVERIFY(le->hasFocus());
        QTest::keyClick(le, Qt::Key_Tab);
        QCOMPARE(f->focusWidget(), static_cast<QWidget*>(f->typeCombo()));
        QTest::keyClick(f->focusWidget(), Qt::Key_Tab);
        QCOMPARE(f->focusWidget(), static_cast<QWidget*>(f->acceptButton()));
        QTest::keyClick(f->focusWidget(), Qt::Key_Tab);
        QCOMPARE(f->focusWidget(), static_cast<QWidget*>(f->cancelButton()));
        QTest::keyClick(f->focusWidget(), Qt::Key_Tab, Qt::ShiftModifier);
        QCOMPARE(f->focusWidget(), static_cast<QWidget*>(f->acceptButton()));
    }
    void mnemonicsNameTypeAndAccept() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->cancelButton()->setFocus();
        QTest::keyClick(f.get(), Qt::Key_T, Qt::AltModifier);
        QCOMPARE(f->focusWidget(), static_cast<QWidget*>(f->typeCombo()));   // measured: Alt+T works in Open (the combo has no visible label)
        QTest::keyClick(f.get(), Qt::Key_N, Qt::AltModifier);
        QVERIFY(f->nameCombo()->lineEdit()->hasFocus());
        QString accept = f->acceptButton()->text();
        QVERIFY(accept.contains(u'&'));   // Alt+A
        QCOMPARE(QKeySequence::mnemonic(accept), QKeySequence(Qt::ALT | Qt::Key_A));
        auto s = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(s);
        QCOMPARE(QKeySequence::mnemonic(s->acceptButton()->text()), QKeySequence(Qt::ALT | Qt::Key_S));
        s->cancelButton()->setFocus();
        QTest::keyClick(s.get(), Qt::Key_T, Qt::AltModifier);
        QCOMPARE(s->focusWidget(), static_cast<QWidget*>(s->typeCombo()));
    }
    void escapeClosesTheDialogFromTheFieldAndTheTypeComboButNotFromAnOpenPopup() {
        QDialog dlg;
        auto* lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(0, 0, 0, 0);
        auto* f = new ExplorerFdFooter(&dlg);
        lay->addWidget(f);
        f->setFileMode(FileMode::ExistingFile);
        f->setAcceptMode(AcceptMode::AcceptOpen);
        f->setDirectory(dir_.path());
        f->setNameFilters(filters());
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        dlg.activateWindow();
        // measured: Esc with the focus on the Type combo CLOSES the dialog (it is not consumed by the footer)
        f->typeCombo()->setFocus();
        QTest::keyClick(f->typeCombo(), Qt::Key_Escape);
        QCOMPARE(dlg.result(), int(QDialog::Rejected));
        QVERIFY(!dlg.isVisible());
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        dlg.activateWindow();
        QLineEdit* le = f->nameCombo()->lineEdit();
        le->setFocus();
        QTest::keyClicks(le, u"l"_s);
        QTRY_VERIFY(f->suggestionsOpen());
        QTest::keyClick(le, Qt::Key_Escape);   // the popup only
        QVERIFY(!f->suggestionsOpen());
        QVERIFY(dlg.isVisible());
        QTest::keyClick(le, Qt::Key_Escape);   // no popup: the dialog goes
        QVERIFY(!dlg.isVisible());
    }
    void enterOnTheTypeComboOrAnEmptyFieldActsLikeTheDefaultButtonAndNeverBlocks() {
        QDialog dlg;
        auto* lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(0, 0, 0, 0);
        auto* f = new ExplorerFdFooter(&dlg);
        lay->addWidget(f);
        f->setFileMode(FileMode::ExistingFile);
        f->setAcceptMode(AcceptMode::AcceptOpen);
        f->setDirectory(dir_.path());
        f->setNameFilters(filters());
        QSignalSpy accepted(f, &ExplorerFdFooter::acceptRequested);
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        dlg.activateWindow();
        f->nameCombo()->lineEdit()->setText(u"a.txt"_s);
        f->typeCombo()->setFocus();
        QTest::keyClick(f->typeCombo(), Qt::Key_Return);   // the accept button is the default
        QCOMPARE(accepted.count(), 1);
        f->cancelButton()->setFocus(Qt::TabFocusReason);
        QSignalSpy rejected(f, &ExplorerFdFooter::rejectRequested);
        QTest::keyClick(f->cancelButton(), Qt::Key_Return);   // Enter acts on the button that has the focus
        QCOMPARE(rejected.count(), 1);
        QCOMPARE(accepted.count(), 1);
    }
    void theDialogSkinDoesNotMoveOrRepaintTheFooter() {
        ExplorerDialogSkin::install(qApp);
        QDialog dlg;
        auto* lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(0, 0, 0, 0);
        auto* f = new ExplorerFdFooter(&dlg);
        lay->addWidget(f);
        f->setFileMode(FileMode::ExistingFile);
        f->setAcceptMode(AcceptMode::AcceptOpen);
        f->setDirectory(dir_.path());
        f->setNameFilters(filters());
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        QTest::qWait(100);   // the skin dresses the dialog in its first turns
        QCOMPARE(f->height(), 81);
        QCOMPARE(f->nameCombo()->height(), 24);
        QCOMPARE(f->typeCombo()->size(), QSize(188, 23));
        QCOMPARE(f->acceptButton()->size(), QSize(88, 26));
        QCOMPARE(f->cancelButton()->size(), QSize(88, 26));
        QCOMPARE(f->nameCombo()->lineEdit()->frameGeometry().height() > 10, true);
        const QImage img = f->grab().toImage();
        QCOMPARE(hex(QColor(img.pixel(int(5.5 * img.devicePixelRatio()), int(5.5 * img.devicePixelRatio())))), u"#F0F0F0"_s);
        QCOMPARE(f->nameCombo()->lineEdit()->styleSheet(), QString());
    }
    void saveSelectsTheWholeInitialNameIncludingTheExtension() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        f->setFileName(u"relatorio-novo.txt"_s);
        QCOMPARE(f->nameCombo()->lineEdit()->text(), u"relatorio-novo.txt"_s);
        QCOMPARE(f->nameCombo()->lineEdit()->selectedText(), u"relatorio-novo.txt"_s);
    }
    void typeComboChoiceEmitsFilterChanged() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QCOMPARE(f->typeCombo()->count(), 2);
        QCOMPARE(f->typeCombo()->itemText(0), u"Documentos de Texto (*.txt)"_s);
        QSignalSpy spy(f.get(), &ExplorerFdFooter::filterChanged);
        f->setCurrentFilter(1);                     // programmatic: silent
        QCOMPARE(spy.count(), 0);
        QCOMPARE(f->currentFilter(), 1);
        f->typeCombo()->setFocus();
        QTest::keyClick(f->typeCombo(), Qt::Key_Up);   // a user choice
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toInt(), 0);
    }

    // ---- the field filled from the view ---------------------------------------------------------------------------------------------
    void severalSelectedNamesAreShownBetweenQuotes() {
        auto f = make(FileMode::ExistingFiles, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->setSelectionFromView({p(u"b.log"_s), p(u"a.txt"_s), p(u"leia-me.txt"_s)});
        QCOMPARE(f->fileName(), u"\"b.log\" \"a.txt\" \"leia-me.txt\""_s);   // measured: quoted, in the view's order, the item with focus first
        f->setSelectionFromView({p(u"a.txt"_s)});
        QCOMPARE(f->fileName(), u"a.txt"_s);
    }
    void hostileNamesAreCleanedOnlyForDisplayAndTheRealOneIsReturned() {
        const QString evil = u"x\u202Eexe.txt"_s;   // right-to-left override
        touchFile(evil);
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->setSelectionFromView({p(evil)});
        QVERIFY(!f->fileName().contains(QChar(0x202E)));
        QVERIFY(f->fileName().contains(QChar(0xFFFD)));
        QSignalSpy spy(f.get(), &ExplorerFdFooter::acceptRequested);
        f->submit();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toStringList(), QStringList{p(evil)});   // the REAL name
        QFile::remove(p(evil));
    }
    void aNameWithQuotesSurvivesTheRoundTrip() {
        const QString q = u"q\"uote one.txt"_s;
        touchFile(q);
        touchFile(u"plain.txt"_s);
        auto f = make(FileMode::ExistingFiles, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->setSelectionFromView({p(q), p(u"plain.txt"_s)});
        QSignalSpy spy(f.get(), &ExplorerFdFooter::acceptRequested);
        f->submit();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toStringList(), (QStringList{p(q), p(u"plain.txt"_s)}));
        QFile::remove(p(q));
        QFile::remove(p(u"plain.txt"_s));
    }

    // ---- autocomplete ---------------------------------------------------------------------------------------------------------------------
    void typingOpensThePrefixListWithFilesAndFoldersIgnoringTheTypeFilter() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);   // the type filter is *.txt
        QLineEdit* le = f->nameCombo()->lineEdit();
        QTest::keyClicks(le, u"l"_s);
        QTRY_VERIFY(f->suggestionsOpen());
        QCOMPARE(f->suggestions(), (QStringList{u"leia-me.txt"_s, u"lista.txt"_s, u"Livros"_s}));   // measured: alphabetical, no grouping
        QTest::keyClicks(le, u"e"_s);
        QTRY_COMPARE(f->suggestions(), QStringList{u"leia-me.txt"_s});
        le->clear();
        QTest::keyClicks(le, u"D"_s);   // a folder and a file that the *.txt filter hides, case-insensitive
        QTRY_COMPARE(f->suggestions(), (QStringList{u"dados.csv"_s, u"Documentos"_s}));
        le->clear();
        QTest::keyClicks(le, u"zz"_s);
        QTest::qWait(150);
        QVERIFY(!f->suggestionsOpen());   // no match: no popup
    }
    void popupGeometryIsMeasured() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QLineEdit* le = f->nameCombo()->lineEdit();
        QTest::keyClicks(le, u"l"_s);
        QTRY_VERIFY(f->suggestionsOpen());
        QWidget* pop = f->suggestionPopup();
        QVERIFY(pop && pop->isVisible());
        QCOMPARE(pop->width(), 292);
        QCOMPARE(pop->height(), 1 + 3 * 19 + 19 + 1);   // 3 rows of 19 px + the 21 px of border / resize grip: 78
        const QPoint topLeft = f->nameCombo()->mapToGlobal(QPoint(0, 0));
        QCOMPARE(pop->mapToGlobal(QPoint(0, 0)).x(), topLeft.x() + 4);
        QCOMPARE(pop->mapToGlobal(QPoint(0, 0)).y(), topLeft.y() + 24 - 4);   // the top edge is 4 px above the combo's bottom edge
        QTest::keyClicks(le, u"e"_s);
        QTRY_COMPARE(pop->height(), 40);   // 1 row: 1 + 19 + 19 + 1 (2 rows measured: 59)
    }
    void popupColoursAreMeasuredInDark() {
        QApplication::setPalette(makePalette(true));
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QLineEdit* le = f->nameCombo()->lineEdit();
        QTest::keyClicks(le, u"l"_s);
        QTRY_VERIFY(f->suggestionsOpen());
        QTest::keyClick(le, Qt::Key_Down);
        QCOMPARE(f->suggestionRow(), 0);
        const QImage img = f->suggestionPopup()->grab().toImage();
        const double dpr = img.devicePixelRatio();
        auto px = [&](int x, int y) { return QColor(img.pixel(int((x + 0.5) * dpr), int((y + 0.5) * dpr))); };
        QCOMPARE(hex(px(0, 40)), u"#646464"_s);        // 1 px border
        QCOMPARE(hex(px(100, 1 + 19 + 9)), u"#383838"_s);   // an idle row
        QCOMPARE(hex(px(250, 1 + 9)), u"#0078D4"_s);   // the highlighted row, 19 px tall
        QCOMPARE(hex(px(250, 1 + 18)), u"#0078D4"_s);
        QCOMPARE(hex(px(250, 1 + 19 + 1)), u"#383838"_s);
    }
    void arrowKeysEscTabAndEnterInThePopup() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QLineEdit* le = f->nameCombo()->lineEdit();
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        QSignalSpy typed(f.get(), &ExplorerFdFooter::typedTextChanged);
        QTest::keyClicks(le, u"l"_s);
        QTRY_VERIFY(f->suggestionsOpen());
        QCOMPARE(typed.count(), 1);
        QTest::keyClick(le, Qt::Key_Down);
        QCOMPARE(le->text(), u"leia-me.txt"_s);     // down copies the row into the field...
        QCOMPARE(typed.count(), 1);                  // ...without being a typed change (no new list)
        QVERIFY(le->hasFocus());                     // the focus stays in the field
        QTest::keyClick(le, Qt::Key_Down);
        QCOMPARE(le->text(), u"lista.txt"_s);
        QTest::keyClick(le, Qt::Key_Up);
        QTest::keyClick(le, Qt::Key_Up);
        QCOMPARE(le->text(), u"l"_s);                // back to the field: the original text returns
        QCOMPARE(f->suggestionRow(), -1);
        QTest::keyClick(le, Qt::Key_Down);
        QTest::keyClick(le, Qt::Key_Escape);         // closes ONLY the popup
        QVERIFY(!f->suggestionsOpen());
        QVERIFY(le->hasFocus());
        QCOMPARE(accepted.count(), 0);
        le->clear();
        QTest::keyClicks(le, u"li"_s);               // reopen (the text after Esc stays as the row left it)
        QTRY_VERIFY(f->suggestionsOpen());
        QTest::keyClick(le, Qt::Key_Tab);            // Tab: the popup closes and the focus moves on to the type combo
        QVERIFY(!f->suggestionsOpen());
        QCOMPARE(f->focusWidget(), static_cast<QWidget*>(f->typeCombo()));
    }
    void enterOnAHighlightedRowAcceptsTheFileAtOnce() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QLineEdit* le = f->nameCombo()->lineEdit();
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        QTest::keyClicks(le, u"le"_s);
        QTRY_VERIFY(f->suggestionsOpen());
        QTest::keyClick(le, Qt::Key_Down);
        QTest::keyClick(le, Qt::Key_Return);        // no "second Enter"
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(accepted.at(0).at(0).toStringList(), QStringList{p(u"leia-me.txt"_s)});
        QVERIFY(!f->suggestionsOpen());
    }
    void aFolderWith50000EntriesNeverBlocksTheGuiThread() {
        static ListFs fs;
        fs.onList = [](const QString&, int) {
            ExplorerFd::Listing l;
            for(int i = 0; i < 50000; ++i) l.names << QStringLiteral("arquivo-%1.txt").arg(i, 5, 10, QLatin1Char('0'));
            l.names << u"zebra.txt"_s << u"Zulu"_s;
            return l;
        };
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->setFs(&fs);
        QLineEdit* le = f->nameCombo()->lineEdit();
        double best = 1e9;
        for(int round = 0; round < 3; ++round) {
            le->clear();
            f->setDirectory(dir_.path() + u"/"_s);   // a "new" folder: the cache is dropped
            f->setDirectory(dir_.path());
            const double t0 = cpuMs();
            QTest::keyClicks(le, u"arq"_s);
            QTRY_VERIFY_WITH_TIMEOUT(f->suggestionsOpen(), 20000);
            QCOMPARE(f->suggestions().first(), u"arquivo-00000.txt"_s);
            QVERIFY(f->suggestions().size() <= 200);   // bounded, however many match
            QTest::keyClicks(le, u"u"_s);
            QTest::keyClick(le, Qt::Key_Down);
            best = std::min(best, cpuMs() - t0);   // the CPU of the GUI thread only: the worker's sort is not counted
        }
        QVERIFY2(best < 250.0, qPrintable(u"GUI thread CPU "_s + QString::number(best) + u" ms"_s));
        le->clear();
        QTest::keyClicks(le, u"zu"_s);
        QTRY_COMPARE(f->suggestions(), QStringList{u"Zulu"_s});
    }
    void aSlowListingDoesNotDelayTypingOrTheKeys() {
        static ListFs slow;
        slow.onList = [](const QString&, int) {
            QThread::msleep(600);   // the listing itself is slow: a GUI-thread listing would hold every key for this long
            ExplorerFd::Listing l;
            l.names << u"abacate.txt"_s << u"abril.txt"_s << u"zebra.txt"_s;
            return l;
        };
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        f->setFs(&slow);
        QLineEdit* le = f->nameCombo()->lineEdit();
        QElapsedTimer wall;
        wall.start();
        QTest::keyClicks(le, u"ab"_s);
        QVERIFY2(wall.elapsed() < 300, qPrintable(u"typing waited "_s + QString::number(wall.elapsed()) + u" ms for the listing"_s));
        QVERIFY(!f->suggestionsOpen());   // nothing yet: the answer is still on its way
        QTRY_COMPARE_WITH_TIMEOUT(f->suggestions(), (QStringList{u"abacate.txt"_s, u"abril.txt"_s}), 5000);
    }
    void aFolderThatNeverListsDoesNotFreezeTheDialog() {
        static ListFs hung;
        static QSemaphore release;
        hung.onList = [](const QString&, int) { release.acquire(); return ExplorerFd::Listing(); };
        ExplorerFdFooter::setCompletionTimeoutMsForTesting(300);
        {
            auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
            QVERIFY(f);
            f->setFs(&hung);
            QLineEdit* le = f->nameCombo()->lineEdit();
            QElapsedTimer wall;
            wall.start();
            const double t0 = cpuMs();
            QTest::keyClicks(le, u"abcdef"_s);
            QVERIFY2(wall.elapsed() < 250, "typing waited for the folder");
            QCOMPARE(le->text(), u"abcdef"_s);
            QTest::qWait(700);   // past the deadline: given up, no popup, still responsive
            QVERIFY(!f->suggestionsOpen());
            QTest::keyClicks(le, u"g"_s);
            QCOMPARE(le->text(), u"abcdefg"_s);
            QVERIFY(cpuMs() - t0 < 300.0);
        }
        ExplorerFdFooter::setCompletionTimeoutMsForTesting(4000);
        release.release(1);   // let the abandoned worker go
        QTest::qWait(100);
    }
    void typingAPathOfAnotherFolderCompletesThere() {
        QDir().mkpath(p(u"Livros/sub"_s));
        touchFile(u"Livros/capa.txt"_s);
        touchFile(u"Livros/caderno.txt"_s);
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QLineEdit* le = f->nameCombo()->lineEdit();
        QTest::keyClicks(le, u"Livros/ca"_s);
        QTRY_COMPARE(f->suggestions(), (QStringList{u"caderno.txt"_s, u"capa.txt"_s}));   // names only
        QTest::keyClick(le, Qt::Key_Down);
        QCOMPARE(le->text(), u"Livros/caderno.txt"_s);   // the field gets the folder part back
    }

    // ---- what Enter does with what was typed (the core decides, the footer asks / navigates / accepts) -----------------------------------
    void openAnExistingFileAccepts() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"a.txt"_s);
        QTest::keyClick(f->nameCombo()->lineEdit(), Qt::Key_Return);
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(accepted.at(0).at(0).toStringList(), QStringList{p(u"a.txt"_s)});
    }
    void openEmptyDoesNothingAndAnotherFolderNavigates() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        QSignalSpy nav(f.get(), &ExplorerFdFooter::directoryChanged);
        f->submit();
        QCOMPARE(accepted.count(), 0);
        QCOMPARE(nav.count(), 0);
        f->nameCombo()->lineEdit()->setText(u"Documentos"_s);
        f->submit();
        QCOMPARE(accepted.count(), 0);
        QCOMPARE(nav.count(), 1);
        QCOMPARE(nav.at(0).at(0).toString(), p(u"Documentos"_s));
        QCOMPARE(f->fileName(), QString());   // measured: the field is cleared
    }
    void aTypedWildcardFiltersInsteadOfFailing() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QSignalSpy wild(f.get(), &ExplorerFdFooter::wildcardApplied);
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"*.log"_s);
        f->submit();
        QCOMPARE(accepted.count(), 0);
        QCOMPARE(wild.count(), 1);
        QCOMPARE(wild.at(0).at(0).toString(), u"*.log"_s);
        QCOMPARE(f->typedFilter(), u"*.log"_s);
        QCOMPARE(f->nameCombo()->lineEdit()->selectedText(), u"*.log"_s);   // measured: the text stays, selected
    }
    void openAMissingFileShowsTheMeasuredBox() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        BoxDriver driver([](ExplorerMessageBox* b, int) { enterOn(b); });
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"naoexiste.txt"_s);
        f->submit();
        QCOMPARE(accepted.count(), 0);
        QCOMPARE(driver.seen.size(), 1);
        const BoxRecord& r = driver.seen.first();
        QCOMPARE(r.title, u"Abrir"_s);
        QCOMPARE(r.text, u"naoexiste.txt\nArquivo não encontrado.\nVerifique o nome do arquivo e tente novamente."_s);
        QCOMPARE(r.buttons, QStringList{u"OK"_s});
        QCOMPARE(r.format, Qt::PlainText);
        QCOMPARE(r.profile, ExplorerMessageBoxSpec::Profile::Win32);   // light even in a dark app, like the measured TaskDialog
        if(r.fitsScreen) QVERIFY2((r.center - f->mapToGlobal(f->rect().center())).manhattanLength() <= 3, "the box is centred over the dialog");
        QCOMPARE(f->nameCombo()->lineEdit()->text(), u"naoexiste.txt"_s);   // text kept
        QTRY_VERIFY(f->nameCombo()->lineEdit()->hasFocus());                // the focus returns to the field
    }
    void openALastComponentOnlyAndAMissingFolderPath() {
        auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
        QVERIFY(f);
        BoxDriver driver([](ExplorerMessageBox* b, int) { enterOn(b); });
        f->nameCombo()->lineEdit()->setText(u"Documentos/naoexiste.txt"_s);   // folder exists, file does not: last component only
        f->submit();
        f->nameCombo()->lineEdit()->setText(u"naoexiste/sub"_s);              // folder does not exist
        f->submit();
        f->nameCombo()->lineEdit()->setText(u"\"a.txt\" \"b.log\""_s);          // quotes, dialog without multi-selection: one name
        f->submit();
        QCOMPARE(driver.seen.size(), 3);
        QCOMPARE(driver.seen[0].text, u"naoexiste.txt\nArquivo não encontrado.\nVerifique o nome do arquivo e tente novamente."_s);
        QCOMPARE(driver.seen[1].text, u"naoexiste/sub\nO caminho não existe.\nVerifique o caminho e tente novamente."_s);
        QCOMPARE(driver.seen[2].text, u"\"a.txt\" \"b.log\"\nArquivo não encontrado.\nVerifique o nome do arquivo e tente novamente."_s);
    }
    void severalTypedNamesInMultiSelectAccept() {
        auto f = make(FileMode::ExistingFiles, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"\"b.log\" \"a.txt\""_s);
        f->submit();
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(accepted.at(0).at(0).toStringList(), (QStringList{p(u"b.log"_s), p(u"a.txt"_s)}));   // the typed order
    }
    void invalidAndTooLongNamesShowTheMeasuredTexts() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        BoxDriver driver([](ExplorerMessageBox* b, int) { enterOn(b); });
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"a/b\\c/../x"_s);
        f->nameCombo()->lineEdit()->setText(u"x/y.txt"_s);   // folder "x" does not exist
        f->submit();
        f->nameCombo()->lineEdit()->setText(QString(256, u'a') + u".txt"_s);
        f->submit();
        QCOMPARE(accepted.count(), 0);
        QCOMPARE(driver.seen.size(), 2);
        QCOMPARE(driver.seen[0].title, u"Salvar como"_s);
        QCOMPARE(driver.seen[0].text, u"x/y.txt\nO caminho não existe.\nVerifique o caminho e tente novamente."_s);
        const QStringList lines = driver.seen[1].text.split(u'\n');
        QCOMPARE(lines.size(), 2);
        QVERIFY2(lines[0].endsWith(u"…"_s) && lines[0].size() < 100, qPrintable(lines[0]));   // measured: shortened with an ellipsis
        QCOMPARE(lines[1], u"A sintaxe do nome do arquivo, do nome do diretório ou do rótulo do volume está incorreta."_s);
    }
    void a255ByteNameIsAcceptedAnd256IsNot() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        BoxDriver driver([](ExplorerMessageBox* b, int) { enterOn(b); });
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(QString(251, u'a') + u".txt"_s);
        f->submit();
        QCOMPARE(accepted.count(), 1);
        f->nameCombo()->lineEdit()->setText(QString(252, u'a') + u".txt"_s);
        f->submit();
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(driver.seen.size(), 1);
    }
    void directoryModeAcceptsTheTypedFolderAndTheCurrentOneWhenEmpty() {
        auto f = make(FileMode::Directory, AcceptMode::AcceptOpen);
        QVERIFY(f);
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"Documentos"_s);
        f->submit();
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(accepted.at(0).at(0).toStringList(), QStringList{p(u"Documentos"_s)});
        f->nameCombo()->lineEdit()->clear();
        f->submit();   // measured: the button stays enabled with the field empty: it selects the folder being shown
        QCOMPARE(accepted.count(), 2);
        QCOMPARE(accepted.at(1).at(0).toStringList(), QStringList{dir_.path()});
    }

    // ---- Save: default suffix and the overwrite confirmation (RED by mutation: no box / wrong default) -------------------------------------
    void saveNewNameGetsTheDefaultSuffixAndNoQuestion() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        f->setDefaultSuffix(u"txt"_s);
        BoxDriver driver([](ExplorerMessageBox* b, int) { enterOn(b); });
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"novo-sem-ext"_s);
        f->submit();
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(accepted.at(0).at(0).toStringList(), QStringList{p(u"novo-sem-ext.txt"_s)});
        QCOMPARE(driver.seen.size(), 0);
    }
    void saveFolderNameNavigatesInsteadOfGettingTheSuffix() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        f->setDefaultSuffix(u"txt"_s);
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        QSignalSpy nav(f.get(), &ExplorerFdFooter::directoryChanged);
        f->nameCombo()->lineEdit()->setText(u"Documentos"_s);
        f->submit();
        QCOMPARE(accepted.count(), 0);
        QCOMPARE(nav.count(), 1);
    }
    void overwriteBoxIsTheMeasuredOneAndNoIsTheDefault() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        BoxDriver driver([](ExplorerMessageBox* b, int) { enterOn(b); });   // Enter = the default button
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"relatorio.txt"_s);
        f->submit();
        QCOMPARE(driver.seen.size(), 1);
        const BoxRecord& r = driver.seen.first();
        QCOMPARE(r.title, u"Confirmar Salvar como"_s);
        QCOMPARE(r.text, u"relatorio.txt já existe.\nDeseja substituí-lo?"_s);
        QCOMPARE(r.buttons, (QStringList{u"Sim"_s, u"Não"_s}));
        QCOMPARE(r.defaultButton, u"Não"_s);
        QCOMPARE(r.format, Qt::PlainText);
        QCOMPARE(r.profile, ExplorerMessageBoxSpec::Profile::Win32);
        QCOMPARE(accepted.count(), 0);                      // Enter answered "Não": nothing is accepted
        QTRY_VERIFY(f->nameCombo()->lineEdit()->hasFocus());
        QCOMPARE(f->fileName(), u"relatorio.txt"_s);
    }
    void escapeOnTheOverwriteBoxDoesNotConfirm() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        BoxDriver driver([](ExplorerMessageBox* b, int) { QTest::keyClick(b, Qt::Key_Escape); });
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"relatorio.txt"_s);
        f->submit();
        QCOMPARE(driver.seen.size(), 1);
        QCOMPARE(accepted.count(), 0);
    }
    void yesOnTheOverwriteBoxAccepts() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        BoxDriver driver([](ExplorerMessageBox* b, int) { clickBoxButton(b, u"Sim"_s); });
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"relatorio.txt"_s);
        f->submit();
        QCOMPARE(driver.seen.size(), 1);
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(accepted.at(0).at(0).toStringList(), QStringList{p(u"relatorio.txt"_s)});
    }
    void noQuestionWhenOverwriteConfirmationIsOff() {
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        f->setConfirmOverwrite(false);
        BoxDriver driver([](ExplorerMessageBox* b, int) { enterOn(b); });
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        f->nameCombo()->lineEdit()->setText(u"relatorio.txt"_s);
        f->submit();
        QCOMPARE(driver.seen.size(), 0);
        QCOMPARE(accepted.count(), 1);
    }
    void theFileChangingAfterTheYesIsAskedAgain() {
        touchFile(u"troca.txt"_s, "um");
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        BoxDriver driver([this](ExplorerMessageBox* b, int index) {
            if(index == 0) {   // between the question and the answer: the file is replaced by another one (the original is kept aside)
                QVERIFY(QFile::rename(p(u"troca.txt"_s), p(u"troca.aside"_s)));
                touchFile(u"troca.txt"_s, "dois, outro arquivo");
            }
            clickBoxButton(b, u"Sim"_s);
        });
        f->nameCombo()->lineEdit()->setText(u"troca.txt"_s);
        f->submit();
        QCOMPARE(driver.seen.size(), 2);                    // asked again about the NEW file
        QCOMPARE(accepted.count(), 1);
        QFile::remove(p(u"troca.txt"_s));
        QFile::remove(p(u"troca.aside"_s));
    }
    void theFileChangingAfterTheYesAndThenNoAcceptsNothing() {
        touchFile(u"troca2.txt"_s, "um");
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        BoxDriver driver([this](ExplorerMessageBox* b, int index) {
            if(index == 0) {
                QVERIFY(QFile::rename(p(u"troca2.txt"_s), p(u"troca2.aside"_s)));
                touchFile(u"troca2.txt"_s, "dois, outro arquivo");
                clickBoxButton(b, u"Sim"_s);
            } else {
                enterOn(b);   // default = Não
            }
        });
        f->nameCombo()->lineEdit()->setText(u"troca2.txt"_s);
        f->submit();
        QCOMPARE(driver.seen.size(), 2);
        QCOMPARE(accepted.count(), 0);
        QFile::remove(p(u"troca2.txt"_s));
        QFile::remove(p(u"troca2.aside"_s));
    }
    void aHostileNameInTheBoxesIsPlainAndCleaned() {
        const QString evil = u"<b>x&amp;\u202Eexe.txt"_s;
        touchFile(evil);
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        BoxDriver driver([](ExplorerMessageBox* b, int) { enterOn(b); });
        f->setSelectionFromView({p(evil)});
        f->submit();
        QCOMPARE(driver.seen.size(), 1);
        QCOMPARE(driver.seen[0].format, Qt::PlainText);
        QVERIFY(!driver.seen[0].text.contains(QChar(0x202E)));
        QVERIFY(driver.seen[0].text.contains(u"<b>x&amp;"_s));   // shown literally (PlainText), not interpreted
        QFile::remove(p(evil));
    }
    void theBoxIgnoresInputForTheFirst400Ms() {
        ExplorerFdFooter::setBoxShieldMsForTesting(400);
        QCOMPARE(ExplorerFdFooter::boxShieldMs(), 400);
        auto f = make(FileMode::AnyFile, AcceptMode::AcceptSave);
        QVERIFY(f);
        QSignalSpy accepted(f.get(), &ExplorerFdFooter::acceptRequested);
        // keys that arrive at once (a repeated Enter, the "s" of the next word) must not answer "Sim"; later ones do
        BoxDriver driver([](ExplorerMessageBox* b, int) {
            QTest::keyClick(b, Qt::Key_S);                       // mnemonic of "Sim": swallowed by the shield
            QTest::keyClick(b->button(QMessageBox::Yes), Qt::Key_Space);
            QTRY_VERIFY(b->isVisible());
            QTest::qWait(450);
            clickBoxButton(b, u"Sim"_s);
        });
        f->nameCombo()->lineEdit()->setText(u"relatorio.txt"_s);
        QElapsedTimer t;
        t.start();
        f->submit();
        QVERIFY2(t.elapsed() >= 400, "an early key answered the box");
        QCOMPARE(accepted.count(), 1);
    }
    void captureForReview() {   // FDFOOTER_SHOTS=<dir>: PNGs of the footer in every mode / theme, for the visual review against the VM captures
        const QString out = qEnvironmentVariable("FDFOOTER_SHOTS");
        if(out.isEmpty()) QSKIP("set FDFOOTER_SHOTS to write the captures");
        QDir().mkpath(out);
        struct Case { const char* name; FileMode fm; AcceptMode am; bool dark; bool popup; };
        for(const Case c : {Case{"open-light", FileMode::ExistingFile, AcceptMode::AcceptOpen, false, false}, Case{"open-dark", FileMode::ExistingFile, AcceptMode::AcceptOpen, true, false},
                            Case{"save-light", FileMode::AnyFile, AcceptMode::AcceptSave, false, false}, Case{"save-dark", FileMode::AnyFile, AcceptMode::AcceptSave, true, false},
                            Case{"folder-light", FileMode::Directory, AcceptMode::AcceptOpen, false, false}, Case{"open-dark-popup", FileMode::ExistingFile, AcceptMode::AcceptOpen, true, true}}) {
            QApplication::setPalette(makePalette(c.dark));
            auto f = make(c.fm, c.am);
            QVERIFY(f);
            if(c.popup) {
                QTest::keyClicks(f->nameCombo()->lineEdit(), u"l"_s);
                QTRY_VERIFY(f->suggestionsOpen());
                QTest::keyClick(f->nameCombo()->lineEdit(), Qt::Key_Down);
            }
            if(c.am == AcceptMode::AcceptSave) f->setFileName(u"relatorio-novo.txt"_s);
            QTest::qWait(60);
            QImage img = f->grab().toImage();
            if(c.popup) {
                QImage pop = f->suggestionPopup()->grab().toImage();
                QImage both(img.width(), img.height() + pop.height(), QImage::Format_ARGB32);
                both.fill(Qt::white);
                QPainter p(&both);
                p.drawImage(0, 0, img);
                p.drawImage(int(4 * img.devicePixelRatio()), int(img.height() * 0.0 + 28 * img.devicePixelRatio()), pop);
                p.end();
                img = both;
            }
            QVERIFY(img.save(out + u"/"_s + QString::fromLatin1(c.name) + u".png"_s));
        }
    }
    void noHistoryIsWrittenAnywhere() {
        auto snapshot = [] {
            QStringList all;
            for(const QString& root : {QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation),
                                       QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)}) {
                QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
                int n = 0;
                while(it.hasNext() && n++ < 5000) { it.next(); all << it.filePath() + u"|"_s + QString::number(it.fileInfo().lastModified().toMSecsSinceEpoch()); }
            }
            all.sort();
            return all;
        };
        const QStringList before = snapshot();
        {
            auto f = make(FileMode::ExistingFile, AcceptMode::AcceptOpen);
            QVERIFY(f);
            f->nameCombo()->lineEdit()->setText(u"a.txt"_s);
            f->submit();
            QCOMPARE(f->nameCombo()->count(), 0);   // no list of recent names (decision: not in this phase)
        }
        QCOMPARE(snapshot(), before);
    }
};

QTEST_MAIN(TstFdFooter)
#include "tst_fdfooter.moc"
