// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Windows 11 frame + controls for the generic dialogs (pcmanfm/explorerdialogskin.*, docs/fidelity/dialog-skin.md): the frame on plain and on
// the application's own QDialog subclasses, Esc / Alt+F4 / X, tab order and initial focus, modality and owner, legibility measured on pixels in a
// light and a dark application WITH the real main-window style sheet, DPR 1 / 1.5 / 2 (QT_SCALE_FACTOR), text fit (TEXTFIT_FONT_SCALE),
// the off switch, and the dialogs that must be left alone. Captures go to $DIALOGSKIN_SHOTS.
#include "application.h"
#include "bulkrename.h"
#include "connectserverdialog.h"
#include "desktopentrydialog.h"
#include "explorerchrome.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorermessagebox.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "textfit.h"
#include "ui_shortcuts.h"

#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/editbookmarksdialog.h>
#include <libfm-qt6/filesearchdialog.h>

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include "explorerfiledialog.h"
#include <QFontDialog>
#include <QGroupBox>
#include <QHeaderView>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWindow>
#include <QTranslator>
#include <QtTest>
#include <cmath>
#include <functional>

namespace {
qreal dprNow() { return qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble(); }
qreal fontScaleNow() { return qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(); }

double linear(double c) { c /= 255.0; return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor& c) { return 0.2126 * linear(c.red()) + 0.7152 * linear(c.green()) + 0.0722 * linear(c.blue()); }
double contrastOf(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
bool near(const QColor& a, const QColor& b, int tol = 8) {
    return std::abs(a.red() - b.red()) <= tol && std::abs(a.green() - b.green()) <= tol && std::abs(a.blue() - b.blue()) <= tol;
}

struct Ink { QColor bg, fg; double ratio = 0; };
// The background of a logical rect of a grab (its commonest colour) and the ink on it (the pixel farthest from the background).
Ink inkOf(const QImage& img, qreal dpr, QRect logical) {
    const QRect r = QRect(QPoint(int(std::floor(logical.left() * dpr)), int(std::floor(logical.top() * dpr))),
                          QPoint(int(std::ceil((logical.right() + 1) * dpr)) - 1, int(std::ceil((logical.bottom() + 1) * dpr)) - 1)).intersected(img.rect());
    QHash<QRgb, int> hist;
    for(int y = r.top(); y <= r.bottom(); ++y)
        for(int x = r.left(); x <= r.right(); ++x) ++hist[img.pixel(x, y)];
    Ink ink;
    int best = -1;
    for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) if(it.value() > best) { best = it.value(); ink.bg = QColor::fromRgba(it.key()); }
    ink.fg = ink.bg;
    for(auto it = hist.constBegin(); it != hist.constEnd(); ++it) {
        const double c = contrastOf(QColor::fromRgba(it.key()), ink.bg);
        if(c > ink.ratio) { ink.ratio = c; ink.fg = QColor::fromRgba(it.key()); }
    }
    return ink;
}
QColor pixelAt(const QImage& img, qreal dpr, qreal x, qreal y) {
    return QColor::fromRgba(img.pixel(qBound(0, int(std::floor(x * dpr)), img.width() - 1), qBound(0, int(std::floor(y * dpr)), img.height() - 1)));
}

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

bool showAndWait(QWidget* w) {
    w->show();
    const bool ok = QTest::qWaitForWindowExposed(w);
    QCoreApplication::processEvents();
    return ok;
}

// A plain dialog with one of everything a form has.
class GenericDialog : public QDialog {
public:
    explicit GenericDialog(QWidget* parent = nullptr) : QDialog(parent) {
        setObjectName(QStringLiteral("GenericDialog"));
        setWindowTitle(QStringLiteral("Diálogo de teste"));
        auto* l = new QVBoxLayout(this);
        auto* name = new QLabel(QStringLiteral("Nome do item:"));
        edit = new QLineEdit(QStringLiteral("valor digitado"));
        edit->setObjectName(QStringLiteral("edit"));
        name->setBuddy(edit);
        l->addWidget(name);
        l->addWidget(edit);
        check = new QCheckBox(QStringLiteral("Caixa de seleção marcada"));
        check->setChecked(true);
        radio = new QRadioButton(QStringLiteral("Botão de opção"));
        radio->setChecked(true);
        combo = new QComboBox;
        combo->addItems({QStringLiteral("Primeira opção"), QStringLiteral("Segunda opção")});
        list = new QListWidget;
        list->addItems({QStringLiteral("Item da lista um"), QStringLiteral("Item da lista dois"), QStringLiteral("Item da lista três")});
        list->setCurrentRow(1);
        tabs = new QTabWidget;
        auto* page = new QWidget;
        auto* pl = new QVBoxLayout(page);
        pl->addWidget(new QLabel(QStringLiteral("Conteúdo da primeira aba")));
        tabs->addTab(page, QStringLiteral("Geral"));
        tabs->addTab(new QLabel(QStringLiteral("Segunda aba")), QStringLiteral("Avançado"));
        auto* group = new QGroupBox(QStringLiteral("Grupo de campos"));
        auto* gl = new QVBoxLayout(group);
        auto* spin = new QSpinBox;
        spin->setValue(42);
        gl->addWidget(spin);
        for(QWidget* w : {static_cast<QWidget*>(check), static_cast<QWidget*>(radio), static_cast<QWidget*>(combo), static_cast<QWidget*>(list),
                          static_cast<QWidget*>(tabs), static_cast<QWidget*>(group)})
            l->addWidget(w);
        box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        l->addWidget(box);
        connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    }
    QLineEdit* edit; QCheckBox* check; QRadioButton* radio; QComboBox* combo; QListWidget* list; QTabWidget* tabs; QDialogButtonBox* box;
};

// A fixed-size dialog (the kind that calls setFixedSize()).
class FixedDialog : public QDialog {
public:
    FixedDialog() {
        auto* l = new QVBoxLayout(this);
        l->addWidget(new QLabel(QStringLiteral("Janela de tamanho fixo")));
        auto* box = new QDialogButtonBox(QDialogButtonBox::Close);
        l->addWidget(box);
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
        setFixedSize(300, 120);
    }
};

QString idOf(QWidget* w) {
    if(!w) return QStringLiteral("(none)");
    QString text;
    if(auto* b = qobject_cast<QAbstractButton*>(w)) text = b->text();
    return QStringLiteral("%1#%2|%3").arg(QString::fromLatin1(w->metaObject()->className()), w->objectName(), text);
}
}  // namespace

using PCManFM::ConnectServerDialog;

class DialogSkinTest : public QObject {
    Q_OBJECT
    QString shotDir_;
    QTemporaryDir home_;
    QPalette oldPalette_;

    void save(const QImage& img, const QString& name) {
        if(shotDir_.isEmpty()) return;
        img.save(QStringLiteral("%1/%2-dpr%3.png").arg(shotDir_, name).arg(dprNow()));
    }
    // The dialogs the sweeps look at, each built with the application's real stylesheet on an owner (what the app does).
    struct Case { QString name; std::function<QDialog*(QWidget* owner)> make; };
    QList<Case> cases() {
        return {
            {QStringLiteral("generic"), [](QWidget* o) -> QDialog* { return new GenericDialog(o); }},
            {QStringLiteral("connect"), [](QWidget* o) -> QDialog* { return new ConnectServerDialog(o); }},
            {QStringLiteral("bulkrename"), [](QWidget* o) -> QDialog* { return new PCManFM::BulkRenameDialog(o); }},
            {QStringLiteral("launcher"), [](QWidget* o) -> QDialog* { return new PCManFM::DesktopEntryDialog(o); }},
            {QStringLiteral("preferences"), [](QWidget* o) -> QDialog* { return new PCManFM::PreferencesDialog(QString(), o); }},
            {QStringLiteral("shortcuts"), [](QWidget* o) -> QDialog* {
                auto* d = new QDialog(o);
                Ui::HiddenShortcutsDialog ui;
                ui.setupUi(d);
                ui.treeWidget->resizeColumnToContents(0);   // what MainWindow does before it shows the real one
                ui.treeWidget->setColumnWidth(0, ui.treeWidget->columnWidth(0) + 8);
                return d;
            }},
            {QStringLiteral("bookmarks"), [](QWidget* o) -> QDialog* { return new Fm::EditBookmarksDialog(Fm::Bookmarks::globalInstance(), o); }},
            {QStringLiteral("search"), [](QWidget* o) -> QDialog* { return new Fm::FileSearchDialog(QStringList(), o); }},
            {QStringLiteral("input"), [](QWidget* o) -> QDialog* {
                auto* d = new QInputDialog(o);
                d->setLabelText(QStringLiteral("Digite um nome:"));
                d->setTextValue(QStringLiteral("texto"));
                d->setWindowTitle(QStringLiteral("Entrada"));
                return d;
            }},
            {QStringLiteral("color"), [](QWidget* o) -> QDialog* {
                auto* d = new QColorDialog(QColor(0x20, 0x80, 0xc0), o);
                d->setOption(QColorDialog::DontUseNativeDialog);
                return d;
            }},
            {QStringLiteral("font"), [](QWidget* o) -> QDialog* {
                auto* d = new QFontDialog(o);
                d->setOption(QFontDialog::DontUseNativeDialog);
                return d;
            }},
            {QStringLiteral("filedialog"), [this](QWidget* o) -> QDialog* {
                auto* d = new QFileDialog(o, QStringLiteral("Abrir"), QDir::rootPath());
                d->setOption(QFileDialog::DontUseNativeDialog);
                return d;
            }},
            {QStringLiteral("savedialog"), [this](QWidget* o) -> QDialog* {
                auto* d = new QFileDialog(o, QStringLiteral("Salvar como"), QDir::rootPath());
                d->setAcceptMode(QFileDialog::AcceptSave);
                d->setOption(QFileDialog::DontUseNativeDialog);
                return d;
            }},
            {QStringLiteral("explorerfd"), [](QWidget* o) -> QDialog* {   // the app's own common dialog (FD-3): a plain QDialog dressed by its property
                auto* d = new ExplorerFileDialog(o, QStringLiteral("Abrir"), QDir::rootPath());
                d->setFileMode(QFileDialog::ExistingFile);
                return d;
            }},
            {QStringLiteral("explorerfd-save"), [](QWidget* o) -> QDialog* {
                auto* d = new ExplorerFileDialog(o, QStringLiteral("Salvar como"), QDir::rootPath());
                d->setAcceptMode(QFileDialog::AcceptSave);
                return d;
            }},
            {QStringLiteral("progress"), [](QWidget* o) -> QDialog* {
                auto* d = new QProgressDialog(QStringLiteral("Renomeando arquivos..."), QStringLiteral("Abortar"), 0, 10, o);
                d->setMinimumDuration(0);
                d->setValue(3);
                return d;
            }},
        };
    }

    // Legibility of every text the dialog shows, on the pixels of its grab (>= 4.5:1; the X >= 3:1).
    void legibility(QDialog* d, const QString& tag, QStringList* problems, int* measured) {
        if(!ExplorerDialogSkin::chromeOf(d)) { *problems << tag + QStringLiteral(": not dressed"); return; }
        const QImage img = d->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        const qreal dpr = d->grab().devicePixelRatio();
        auto check = [&](const QString& what, const QRect& r, double min) {
            if(r.width() < 6 || r.height() < 6) return;
            const Ink i = inkOf(img, dpr, r);
            ++*measured;
            if(i.ratio < min) *problems << QStringLiteral("%1 %2: %3 on %4 = %5:1 < %6").arg(tag, what, i.fg.name(), i.bg.name()).arg(i.ratio, 0, 'f', 2).arg(min);
        };
        auto rectOf = [&](QWidget* w, QMargins m = {}) { return QRect(w->mapTo(d, QPoint(0, 0)), w->size()).marginsRemoved(m); };
        ExplorerDialogChrome* chrome = ExplorerDialogSkin::chromeOf(d);
        if(chrome) {
            const QRect fr = chrome->frameRect();
            if(!d->windowTitle().isEmpty()) check(QStringLiteral("title"), QRect(fr.x() + 8, fr.y() + 6, 60, 18), 4.5);
            check(QStringLiteral("close X"), chrome->closeButton()->geometry().adjusted(10, 8, -10, -8), 3.0);
        }
        for(QWidget* w : d->findChildren<QWidget*>()) {
            if(!w->isVisibleTo(d) || !w->isEnabled() || w->objectName() == QLatin1String("explorerDialogUnderlay")) continue;
            if(w == chrome->closeButton() || w->parentWidget() == chrome->closeButton()) continue;
            const QString what = TextFit::nameOf(w);
            if(auto* b = qobject_cast<QAbstractButton*>(w)) {
                if(b->text().isEmpty() || b->parentWidget() == d->findChild<QTabBar*>()) continue;
                const bool indicator = qobject_cast<QCheckBox*>(b) || qobject_cast<QRadioButton*>(b);
                check(what + QStringLiteral(" \"%1\"").arg(b->text()), rectOf(b, indicator ? QMargins(24, 3, 2, 3) : QMargins(5, 4, 5, 4)), 4.5);
            } else if(auto* l = qobject_cast<QLabel*>(w)) {
                if(l->text().trimmed().isEmpty() || l->pixmap().isNull() == false) continue;
                check(what + QStringLiteral(" \"%1\"").arg(l->text().left(30)), rectOf(l), 4.5);
            } else if(auto* e = qobject_cast<QLineEdit*>(w)) {
                if(e->text().isEmpty() || e->parentWidget()->inherits("QAbstractSpinBox") || e->parentWidget()->inherits("QComboBox")) continue;
                check(what + QStringLiteral(" \"%1\"").arg(e->text().left(20)), rectOf(e, QMargins(5, 4, 5, 4)), 4.5);
            } else if(auto* c = qobject_cast<QComboBox*>(w)) {
                if(c->currentText().isEmpty()) continue;
                check(what + QStringLiteral(" \"%1\"").arg(c->currentText()), rectOf(c, QMargins(5, 4, 28, 4)), 4.5);
            } else if(auto* g = qobject_cast<QGroupBox*>(w)) {
                const QFontMetrics fm(g->font());
                check(what + QStringLiteral(" title"), QRect(w->mapTo(d, QPoint(10, 0)), QSize(fm.horizontalAdvance(g->title()) + 4, fm.height())), 4.5);
            } else if(auto* tb = qobject_cast<QTabBar*>(w)) {
                for(int i = 0; i < tb->count(); ++i) check(what + QStringLiteral(" tab \"%1\"").arg(tb->tabText(i)), QRect(tb->mapTo(d, tb->tabRect(i).topLeft()), tb->tabRect(i).size()).adjusted(5, 4, -5, -4), 4.5);
            } else if(auto* v = qobject_cast<QAbstractItemView*>(w)) {
                QAbstractItemModel* m = v->model();
                for(int r = 0; m && r < std::min(m->rowCount(v->rootIndex()), 8); ++r) {
                    const QModelIndex ix = m->index(r, 0, v->rootIndex());
                    const QString text = ix.data(Qt::DisplayRole).toString();
                    if(text.trimmed().isEmpty()) continue;
                    const QRect ir = v->visualRect(ix);
                    if(!v->viewport()->rect().contains(ir)) continue;
                    const int left = ix.data(Qt::DecorationRole).isNull() ? 4 : 26;
                    check(what + QStringLiteral(" row \"%1\"").arg(text.left(24)), QRect(v->viewport()->mapTo(d, ir.topLeft()), ir.size()).adjusted(left, 2, -4, -2), 4.5);
                }
            }
        }
    }

private Q_SLOTS:
    void initTestCase() {
        ExplorerFileDialog::setInputShieldMsForTesting(0);   // the common dialog swallows a press / Enter in the first 400 ms: the sweeps click right after the show
        QVERIFY(home_.isValid());
        shotDir_ = qEnvironmentVariable("DIALOGSKIN_SHOTS");
        if(!shotDir_.isEmpty()) QDir().mkpath(shotDir_);
        qputenv("EXPLORER_DIALOG_CHROME", "translucent");
        qputenv("EXPLORER_DIALOG_SHADOW", "0");
        oldPalette_ = QApplication::palette();
    }
    void init() { ExplorerDialogSkin::setEnabled(true); qputenv("EXPLORER_DIALOG_SHADOW", "0"); QApplication::setPalette(appPalette(true)); }
    void cleanup() {
        QApplication::setPalette(oldPalette_);
        for(QWidget* w : QApplication::topLevelWidgets()) if(w->isVisible() && qobject_cast<QDialog*>(w)) w->hide();
    }

    // ---- the frame ------------------------------------------------------------------------------------------------------------
    void aGenericDialogGetsTheWindows11Frame() {
        GenericDialog d;
        QVERIFY(showAndWait(&d));
        QVERIFY2(ExplorerDialogSkin::isDressed(&d), qPrintable(ExplorerDialogSkin::notDressedReason(&d)));
        QVERIFY(d.windowFlags() & Qt::FramelessWindowHint);   // no window-manager frame
        QVERIFY(d.testAttribute(Qt::WA_TranslucentBackground));
        ExplorerDialogChrome* c = ExplorerDialogSkin::chromeOf(&d);
        QVERIFY(c);
        QVERIFY(c->closeButton() && c->closeButton()->isVisible());
        QVERIFY(!c->minimizeButton()->isVisible());   // only the X, like a Windows dialog
        QCOMPARE(c->caption(), ExplorerDialogChrome::Caption::CloseOnly);
        QCOMPARE(c->theme().dark, true);
        // the content sits inside the frame, below the 30 px strip
        QVERIFY(d.edit->mapTo(&d, QPoint(0, 0)).y() >= ExplorerDialogChrome::kTitleHeight);
        QVERIFY(d.edit->mapTo(&d, QPoint(0, 0)).x() >= 1);
        // the pixels: rounded corner, strip, border, body
        const QPixmap pm = d.grab();
        const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        const qreal dpr = pm.devicePixelRatio();
        save(img, QStringLiteral("generic-dark"));
        QVERIFY2(pixelAt(img, dpr, 0, 0).alpha() < 255, "corner must be cut by the radius");
        const ExplorerDialogTheme t = ExplorerDialogTheme::of(true);
        QVERIFY2(near(pixelAt(img, dpr, 80, 12), t.titleBar), qPrintable(pixelAt(img, dpr, 80, 12).name()));
        QVERIFY2(near(pixelAt(img, dpr, 3, 120), t.body), qPrintable(pixelAt(img, dpr, 3, 120).name()));
        QVERIFY2(near(pixelAt(img, dpr, 0, 120), t.border, 12), qPrintable(pixelAt(img, dpr, 0, 120).name()));
        QCOMPARE(d.windowTitle(), QStringLiteral("Diálogo de teste"));
    }

    void appSubclassesAreDressedToo() {
        QWidget owner;
        QStringList missing;
        for(const Case& c : cases()) {
            QDialog* d = c.make(&owner);
            d->setAttribute(Qt::WA_DeleteOnClose, false);
            if(!showAndWait(d)) { missing << c.name + QStringLiteral(" not exposed"); delete d; continue; }
            if(!ExplorerDialogSkin::isDressed(d)) missing << c.name + QStringLiteral(": ") + ExplorerDialogSkin::notDressedReason(d);
            else if(!(d->windowFlags() & Qt::FramelessWindowHint)) missing << c.name + QStringLiteral(": not frameless");
            delete d;
        }
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QLatin1Char('\n'))));
    }

    // ---- keys and the X ------------------------------------------------------------------------------------------------------
    void escapeAltF4AndTheXCloseEveryDressedDialog() {
        QWidget owner;
        QStringList problems;
        for(const Case& c : cases()) {
            for(const QString how : {QStringLiteral("esc"), QStringLiteral("altf4"), QStringLiteral("x")}) {
                QPointer<QDialog> d = c.make(&owner);   // the preferences window deletes itself on close
                if(!showAndWait(d)) { problems << c.name + QStringLiteral(" not exposed"); delete d; continue; }
                if(how == QLatin1String("esc")) {
                    QTest::keyClick(d->focusWidget() ? d->focusWidget() : d, Qt::Key_Escape);
                } else if(how == QLatin1String("altf4")) {
                    // The window manager's close request: spontaneous, through the platform window (what Alt+F4 sends).
                    if(!d->windowHandle() || !d->windowHandle()->close()) problems << c.name + QStringLiteral(": windowHandle()->close() refused");
                } else {
                    ExplorerDialogChrome* ch = ExplorerDialogSkin::chromeOf(d);
                    if(!ch) { problems << c.name + QStringLiteral(": no chrome"); delete d; continue; }
                    QTest::mouseClick(ch->closeButton(), Qt::LeftButton);
                }
                QCoreApplication::processEvents();
                if(d && d->isVisible()) problems << QStringLiteral("%1: still open after %2").arg(c.name, how);
                delete d;
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    // ---- focus ---------------------------------------------------------------------------------------------------------------
    void tabOrderAndInitialFocusAreTheOriginals() {
        QStringList problems;
        QWidget owner;
        for(const Case& c : cases()) {
            if(c.name == QLatin1String("progress")) continue;   // no focus chain worth comparing (one button)
            QStringList chains[2];
            for(int pass = 0; pass < 2; ++pass) {
                ExplorerDialogSkin::setEnabled(pass == 1);
                QPointer<QDialog> d = c.make(&owner);
                showAndWait(d);
                if(pass == 1 && !ExplorerDialogSkin::isDressed(d)) problems << c.name + QStringLiteral(": not dressed");
                QWidget* f = d->focusWidget();
                chains[pass] << idOf(f);
                for(int i = 0; i < 14; ++i) {
                    QTest::keyClick(d->focusWidget() ? d->focusWidget() : d, Qt::Key_Tab);
                    chains[pass] << idOf(d->focusWidget());
                }
                delete d;
            }
            if(chains[0] != chains[1]) problems << QStringLiteral("%1: focus chain differs\n  original: %2\n  dressed:  %3").arg(c.name, chains[0].join(QStringLiteral(" > ")), chains[1].join(QStringLiteral(" > ")));
            if(chains[0].value(0) == QLatin1String("(none)")) problems << c.name + QStringLiteral(": no initial focus (original)");
        }
        ExplorerDialogSkin::setEnabled(true);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    // ---- modality and owner --------------------------------------------------------------------------------------------------
    void modalityAndOwnerSurvive() {
        QWidget owner;
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        GenericDialog d(&owner);
        d.setWindowModality(Qt::WindowModal);
        d.ensurePolished();
        QVERIFY(ExplorerDialogSkin::isDressed(&d));
        QCOMPARE(d.parentWidget(), &owner);
        QCOMPARE(d.windowModality(), Qt::WindowModal);
        QTimer::singleShot(100, &d, [&] {
            QCOMPARE(QApplication::activeModalWidget(), &d);
            QVERIFY(d.isModal());
            QVERIFY(d.windowHandle()->transientParent() == owner.windowHandle());   // the owner is still the transient parent
            d.accept();
        });
        QCOMPARE(d.exec(), int(QDialog::Accepted));
        // exec() on a non-modal-by-default dialog: application modal and the result codes
        GenericDialog e(&owner);
        QTimer::singleShot(100, &e, [&] { QVERIFY(e.isModal()); e.reject(); });
        QCOMPARE(e.exec(), int(QDialog::Rejected));
        QVERIFY(ExplorerDialogSkin::isDressed(&e));
    }

    // ---- legibility with the application's real sheet ----------------------------------------------------------------------
    void everyTextIsLegibleInALightAndADarkApplication() {
        QStringList problems;
        int measured = 0;
        for(bool darkApp : {true, false}) {
            QApplication::setPalette(appPalette(darkApp));
            QWidget owner;
            owner.setStyleSheet(PCManFM::explorerStyleSheet(darkApp));   // `QWidget { color: ... }` cascades into every child window
            owner.show();
            for(const Case& c : cases()) {
                QDialog* d = c.make(&owner);
                const QString tag = QStringLiteral("%1 app=%2").arg(c.name, darkApp ? QStringLiteral("dark") : QStringLiteral("light"));
                if(!showAndWait(d)) { problems << tag + QStringLiteral(" not exposed"); delete d; continue; }
                if(!ExplorerDialogSkin::isDressed(d)) { problems << tag + QStringLiteral(" not dressed: ") + ExplorerDialogSkin::notDressedReason(d); delete d; continue; }
                save(d->grab().toImage(), QStringLiteral("%1-%2").arg(c.name, darkApp ? QStringLiteral("dark") : QStringLiteral("light")));
                legibility(d, tag, &problems, &measured);
                delete d;
            }
        }
        QVERIFY(measured > 150);
        QVERIFY2(problems.isEmpty(), qPrintable(QStringLiteral("%1 measurements, %2 illegible:\n").arg(measured).arg(problems.size()) + problems.join(QLatin1Char('\n'))));
    }

    // The palette fallback alone is not enough: a dialog WITHOUT an owner (the application's sheet is not inherited) must read the same.
    void aDialogWithoutAnOwnerIsLegibleToo() {
        QStringList problems;
        int measured = 0;
        for(bool darkApp : {true, false}) {
            QApplication::setPalette(appPalette(darkApp));
            GenericDialog d;
            QVERIFY(showAndWait(&d));
            legibility(&d, darkApp ? QStringLiteral("dark") : QStringLiteral("light"), &problems, &measured);
        }
        QVERIFY(measured > 20);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    void everyDialogFollowsADarkApplication() {   // w19: Preferências, Conectar and the launcher were light-only
        QApplication::setPalette(appPalette(true));
        for(const char* name : {"connect", "preferences", "launcher"}) {
            QWidget owner;
            for(const Case& c : cases()) {
                if(c.name != QLatin1String(name)) continue;
                QDialog* d = c.make(&owner);
                QVERIFY(showAndWait(d));
                QVERIFY(ExplorerDialogSkin::isDressed(d));
                QVERIFY2(ExplorerDialogSkin::darkOf(d), name);
                const QImage img = d->grab().toImage().convertToFormat(QImage::Format_ARGB32);
                QVERIFY2(luminance(pixelAt(img, d->grab().devicePixelRatio(), 3, 120)) < 0.12, name);
                delete d;
            }
        }
        // the ones that follow the application go dark
        GenericDialog g;
        QVERIFY(showAndWait(&g));
        QVERIFY(ExplorerDialogSkin::darkOf(&g));
    }

    void followsTheApplicationWhenItsPaletteChanges() {
        QApplication::setPalette(appPalette(true));
        GenericDialog d;
        QVERIFY(showAndWait(&d));
        QVERIFY(ExplorerDialogSkin::darkOf(&d));
        QApplication::setPalette(appPalette(false));
        QCoreApplication::processEvents();
        QVERIFY(!ExplorerDialogSkin::darkOf(&d));
        const QImage img = d.grab().toImage().convertToFormat(QImage::Format_ARGB32);
        QVERIFY(near(pixelAt(img, d.grab().devicePixelRatio(), 3, 120), QColor(255, 255, 255)));
    }

    // ---- the button strip and the controls' measured look --------------------------------------------------------------------
    void theLightButtonStripAndTheDefaultButtonFollowTheMeasuredValues() {
        QApplication::setPalette(appPalette(false));
        GenericDialog d;
        QVERIFY(showAndWait(&d));
        const QPixmap pm = d.grab();
        const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        const qreal dpr = pm.devicePixelRatio();
        const QPoint boxPos = d.box->mapTo(&d, QPoint(0, 0));
        // under the buttons: the Windows strip #F0F0F0; above them: the white body
        QVERIFY2(near(pixelAt(img, dpr, 3, boxPos.y() + d.box->height() - 2), QColor(0xf0, 0xf0, 0xf0), 4), qPrintable(pixelAt(img, dpr, 3, boxPos.y() + d.box->height() - 2).name()));
        QVERIFY2(near(pixelAt(img, dpr, 3, boxPos.y() - 40), QColor(255, 255, 255), 4), qPrintable(pixelAt(img, dpr, 3, boxPos.y() - 40).name()));
        // a push button is at least the Windows 75 x 23
        QPushButton* ok = d.box->button(QDialogButtonBox::Ok);
        QVERIFY2(ok->width() >= 75 && ok->width() <= 78, qPrintable(QString::number(ok->width())));   // Win32 button: 75 x 23
        // the height follows the font (padding 2 + border 1, no min-height that would squeeze the text at 150 %): 23 at the measured 100 %
        QVERIFY2(std::abs(ok->height() - (QFontMetrics(ok->font()).height() + 6)) <= 1, qPrintable(QString::number(ok->height())));
        if(fontScaleNow() == 1.0) QVERIFY2(ok->height() >= 22 && ok->height() <= 25, qPrintable(QString::number(ok->height())));
        QVERIFY(ok->isDefault());
        const QPoint op = ok->mapTo(&d, QPoint(0, 0));
        bool accent = false;   // the 1 px border may sit on a fractional logical row at 150 %: look at the rows around the top edge
        for(qreal y = op.y() - 1; y <= op.y() + 3 && !accent; y += 0.25) accent = near(pixelAt(img, dpr, op.x() + ok->width() / 2, y), QColor(0x00, 0x78, 0xd4), 10);
        QVERIFY2(accent, qPrintable(pixelAt(img, dpr, op.x() + ok->width() / 2, op.y()).name()));
    }

    // ---- resizing ----------------------------------------------------------------------------------------------------------
    void resizableDialogsStayResizableAndFixedOnesFixed() {
        GenericDialog g;
        QVERIFY(showAndWait(&g));
        QVERIFY(ExplorerDialogSkin::resizableOf(&g));
        QVERIFY(g.minimumSize() != g.maximumSize());
        const QSize before = g.size();
        g.resize(before + QSize(120, 80));
        QCoreApplication::processEvents();
        QCOMPARE(g.size(), before + QSize(120, 80));
        ExplorerDialogChrome* c = ExplorerDialogSkin::chromeOf(&g);
        QVERIFY(c);
        QCOMPARE(c->visibleSize(), g.size() - QSize(2 * c->margin(), 2 * c->margin()));
        // the frame edges are grabbable and show a resize cursor; the middle is not
        const QRect fr = c->frameRect();
        QCOMPARE(ExplorerDialogSkin::edgesAt(&g, QPoint(fr.left() + 1, fr.center().y())), Qt::Edges(Qt::LeftEdge));
        QCOMPARE(ExplorerDialogSkin::edgesAt(&g, QPoint(fr.right() - 1, fr.center().y())), Qt::Edges(Qt::RightEdge));
        QCOMPARE(ExplorerDialogSkin::edgesAt(&g, QPoint(fr.center().x(), fr.bottom() - 1)), Qt::Edges(Qt::BottomEdge));
        QCOMPARE(ExplorerDialogSkin::edgesAt(&g, QPoint(fr.right() - 1, fr.bottom() - 1)), Qt::Edges(Qt::RightEdge | Qt::BottomEdge));
        QCOMPARE(ExplorerDialogSkin::edgesAt(&g, fr.center()), Qt::Edges());
        QTest::mouseMove(&g, QPoint(fr.right() - 1, fr.center().y()));
        QCOMPARE(g.cursor().shape(), Qt::SizeHorCursor);
        QTest::mouseMove(&g, QPoint(fr.center().x(), fr.top() + 40));
        QVERIFY(g.cursor().shape() != Qt::SizeHorCursor);

        FixedDialog f;
        QVERIFY(showAndWait(&f));
        QVERIFY(ExplorerDialogSkin::isDressed(&f));
        QVERIFY(!ExplorerDialogSkin::resizableOf(&f));
        QCOMPARE(f.minimumSize(), f.maximumSize());   // still fixed ...
        QVERIFY(f.width() >= 300 && f.height() >= 120);   // ... and big enough for its content plus the frame
        QCOMPARE(ExplorerDialogSkin::edgesAt(&f, QPoint(2, 60)), Qt::Edges());
        QVERIFY(f.findChild<QLabel*>()->geometry().top() >= ExplorerDialogChrome::kTitleHeight);
        QVERIFY(f.findChild<QDialogButtonBox*>()->geometry().bottom() < f.height());
    }

    void theFileDialogFollowsTheMeasuredCommonDialog() {
        for(bool darkApp : {false, true}) {
            QApplication::setPalette(appPalette(darkApp));
            QFileDialog f(nullptr, QStringLiteral("Abrir"), QDir::rootPath());
            f.setOption(QFileDialog::DontUseNativeDialog);
            QVERIFY(showAndWait(&f));
            ExplorerDialogChrome* c = ExplorerDialogSkin::chromeOf(&f);
            QVERIFY(c);
            // M-E: frame 981 x 690 (the user's capture; 706 x 473 measured on Windows); buttons 86 x 24 (the visible size of the frame, without the shadow margin)
            QCOMPARE(c->visibleSize(), QSize(981, 690));
            QDialogButtonBox* box = f.findChild<QDialogButtonBox*>();
            QVERIFY(box);
            QPushButton* open = box->button(QDialogButtonBox::Open);
            QVERIFY(open);
            QVERIFY2(open->width() >= 86 && open->width() <= 88 && std::abs(open->height() - (QFontMetrics(open->font()).height() + 8)) <= 1, qPrintable(QStringLiteral("%1x%2").arg(open->width()).arg(open->height())));
            if(fontScaleNow() == 1.0) QVERIFY2(open->height() >= 23 && open->height() <= 25, qPrintable(QString::number(open->height())));   // M-E: 86 x 24
            if(darkApp) {   // the dark list is #191919
                auto* tv = f.findChild<QTreeView*>(QStringLiteral("treeView"));
                QVERIFY(tv);
                const QPixmap pm = f.grab();
                const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
                const Ink list = inkOf(img, pm.devicePixelRatio(), QRect(tv->viewport()->mapTo(&f, QPoint(0, 0)), tv->viewport()->size()));   // its commonest colour = the list background
                QVERIFY2(near(list.bg, QColor(0x19, 0x19, 0x19), 4), qPrintable(list.bg.name()));
            }
        }
    }

    void theAppsCommonDialogIsDressedWithoutTheToolkitClass() {
        QTranslator english;   // the measured 706x473 / 611x299 is the English dialog (a pt-BR pane is wider and the window grows with it: tst_fdlook)
        QVERIFY(english.load(QStringLiteral("pcmanfm-qt_en"), QStringLiteral(EXPLORER_QM_DIR)));
        QVERIFY(QCoreApplication::installTranslator(&english));
        struct Remove { QTranslator* t; ~Remove() { QCoreApplication::removeTranslator(t); } } removeEnglish{&english};
        for(bool darkApp : {false, true}) {
            QApplication::setPalette(appPalette(darkApp));
            ExplorerFileDialog f(nullptr, QStringLiteral("Abrir"), QDir::rootPath());
            QVERIFY(!qobject_cast<QFileDialog*>(&f));   // not the toolkit's dialog: dressed by its property
            QVERIFY(f.property("explorerFileDialog").toBool());
            QVERIFY(showAndWait(&f));
            QVERIFY(ExplorerDialogSkin::isDressed(&f));
            QVERIFY(ExplorerDialogSkin::resizableOf(&f));
            ExplorerDialogChrome* c = ExplorerDialogSkin::chromeOf(&f);
            QVERIFY(c);
            QCOMPARE(c->visibleSize(), QSize(981, 690));          // M-E: set by the dialog itself
            QCOMPARE(c->theme().dark, darkApp);
            QVERIFY(c->closeButton()->isVisible());              // only the X (measured), no minimise / maximise
            QCOMPARE(f.minimumSize(), QSize(611 + 2 * c->margin(), 299 + 2 * c->margin()));
            QCOMPARE(ExplorerDialogSkin::darkOf(&f), darkApp);
            if(darkApp) QCOMPARE(c->theme().footer, QColor(0x38, 0x38, 0x38));   // the measured dark band
            f.hide();
        }
        // and the toolkit's one still works when the way back is asked for (EXPLORER_FILE_DIALOG=qt)
        QFileDialog q(nullptr, QStringLiteral("Abrir"), QDir::rootPath());
        q.setOption(QFileDialog::DontUseNativeDialog);
        QVERIFY(showAndWait(&q));
        QVERIFY(ExplorerDialogSkin::isDressed(&q));
        QCOMPARE(ExplorerDialogSkin::chromeOf(&q)->visibleSize(), QSize(981, 690));
    }

    void theShadowMarginMovesTheContentAndTheEdges() {
        qputenv("EXPLORER_DIALOG_SHADOW", "1");
        GenericDialog g;
        QVERIFY(showAndWait(&g));
        ExplorerDialogChrome* c = ExplorerDialogSkin::chromeOf(&g);
        QVERIFY(c);
        QCOMPARE(c->margin(), ExplorerDialogChrome::kShadowMargin);
        QVERIFY(g.edit->mapTo(&g, QPoint(0, 0)).x() > c->margin());
        QVERIFY(g.edit->mapTo(&g, QPoint(0, 0)).y() > c->margin() + 30);
        QVERIFY(g.box->mapTo(&g, QPoint(0, 0)).y() + g.box->height() < g.height() - c->margin());
        // the grab zone reaches 6 px outside the visible frame, into the (transparent) margin
        QVERIFY(ExplorerDialogSkin::edgesAt(&g, QPoint(c->margin() - 3, g.height() / 2)) & Qt::LeftEdge);
        QVERIFY(!ExplorerDialogSkin::edgesAt(&g, QPoint(c->margin() - 12, g.height() / 2)));
        QCOMPARE(g.minimumSizeHint().width() >= 2 * c->margin() + 2, true);
        qputenv("EXPLORER_DIALOG_SHADOW", "0");
    }

    // ---- the standard Qt dialogs ---------------------------------------------------------------------------------------------
    void qtStandardDialogsAreDressedAndWork() {
        QWidget owner;
        // QProgressDialog lays out by hand: its label, bar and button must sit inside the frame, below the strip
        {
            QProgressDialog p(QStringLiteral("Renomeando arquivos..."), QStringLiteral("Abortar"), 0, 10, &owner);
            p.setMinimumDuration(0);
            p.setValue(2);
            QVERIFY(showAndWait(&p));
            QVERIFY2(ExplorerDialogSkin::isDressed(&p), qPrintable(ExplorerDialogSkin::notDressedReason(&p)));
            QTest::qWait(60);   // the relayout is queued
            QRect inner = p.contentsRect();
            for(QWidget* w : p.findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
                if(!w->isVisible() || w->objectName() == QLatin1String("explorerDialogUnderlay") || w == ExplorerDialogSkin::chromeOf(&p)->closeButton()) continue;
                QVERIFY2(inner.contains(w->geometry()), qPrintable(TextFit::nameOf(w) + QStringLiteral(" ") + QString::number(w->geometry().top()) + QStringLiteral(" outside ") + QString::number(inner.top())));
            }
            p.setLabelText(QStringLiteral("Um texto bem mais comprido para o rótulo do progresso, que muda depois da abertura."));
            QTest::qWait(60);
            inner = p.contentsRect();
            QVERIFY2(inner.contains(p.findChild<QLabel*>()->geometry()), qPrintable(QStringLiteral("%1 in %2").arg(p.findChild<QLabel*>()->geometry().x()).arg(inner.x())));
            QVERIFY(inner.contains(p.findChild<QProgressBar*>()->geometry()));
            // cancel still works: the button and the X
            bool canceled = false;
            QObject::connect(&p, &QProgressDialog::canceled, [&] { canceled = true; });
            QTest::mouseClick(p.findChild<QPushButton*>(), Qt::LeftButton);
            QVERIFY(canceled);
        }
        // a dialog the platform shows natively (QFileDialog::setVisible sets WA_DontShowOnScreen) is not touched
        {
            GenericDialog f(&owner);
            f.setAttribute(Qt::WA_DontShowOnScreen);
            f.show();
            QVERIFY(!ExplorerDialogSkin::isDressed(&f));
            QVERIFY(ExplorerDialogSkin::notDressedReason(&f).contains(QStringLiteral("natively")));
            QVERIFY(!(f.windowFlags() & Qt::FramelessWindowHint));
        }
        // the widget file dialog (no native theme offscreen) is dressed, its date column fits, and the native-capable one is a platform decision
        {
            QFileDialog f(&owner, QStringLiteral("Abrir"), QDir::rootPath());
            QVERIFY(showAndWait(&f));
            QVERIFY2(ExplorerDialogSkin::isDressed(&f) || ExplorerDialogSkin::notDressedReason(&f).contains(QStringLiteral("natively")), qPrintable(ExplorerDialogSkin::notDressedReason(&f)));
            QFileDialog sub(&owner);   // an explicit opt-out is the widget dialog whatever the platform says
            sub.setOption(QFileDialog::DontUseNativeDialog);
            QVERIFY(showAndWait(&sub));
            QVERIFY(ExplorerDialogSkin::isDressed(&sub));
            QTest::qWait(80);
            auto* tv = sub.findChild<QTreeView*>(QStringLiteral("treeView"));
            QVERIFY(tv);
            int widest = 0;
            for(int r = 0; r < tv->model()->rowCount(tv->rootIndex()); ++r) widest = std::max(widest, QFontMetrics(tv->font()).horizontalAdvance(tv->model()->index(r, 3, tv->rootIndex()).data().toString()));
            QVERIFY(widest > 60);
            QVERIFY2(tv->header()->sectionSize(3) >= widest + 8, qPrintable(QString::number(tv->header()->sectionSize(3)) + QStringLiteral(" < ") + QString::number(widest)));
        }
    }

    // ---- what must NOT be dressed ------------------------------------------------------------------------------------------
    void ownChromeMessageBoxesAndOptOutsAreLeftAlone() {
        QMessageBox mb(QMessageBox::Information, QStringLiteral("Aviso"), QStringLiteral("Texto"), QMessageBox::Ok);
        mb.ensurePolished();
        QVERIFY(!ExplorerDialogSkin::isDressed(&mb));
        QVERIFY(ExplorerDialogSkin::notDressedReason(&mb).contains(QStringLiteral("QMessageBox")));

        QDialog own;
        own.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);   // a window that draws its own chrome
        new QVBoxLayout(&own);
        own.ensurePolished();
        QVERIFY(!ExplorerDialogSkin::isDressed(&own));
        QVERIFY(ExplorerDialogSkin::notDressedReason(&own).contains(QStringLiteral("frameless")));

        GenericDialog optOut;
        optOut.setProperty("explorerNativeDialog", true);
        optOut.ensurePolished();
        QVERIFY(!ExplorerDialogSkin::isDressed(&optOut));
        QVERIFY(!(optOut.windowFlags() & Qt::FramelessWindowHint));

        QDialog noLayout;   // manual geometry: nothing to move inside the frame
        noLayout.ensurePolished();
        QVERIFY(!ExplorerDialogSkin::isDressed(&noLayout));

        // the L1 dressing of a QMessageBox is still there next to the skin
        ExplorerMessageBox box;
        box.setTitle(QStringLiteral("t"));
        box.setText(QStringLiteral("x"));
        box.ensureBuilt();
        QVERIFY(!ExplorerDialogSkin::isDressed(&box));
    }

    void theOffSwitchGivesBackTheOriginalDialog() {
        // 1. setEnabled(false)
        ExplorerDialogSkin::setEnabled(false);
        {
            GenericDialog d;
            const QMargins before = d.contentsMargins();
            QVERIFY(showAndWait(&d));
            QVERIFY(!ExplorerDialogSkin::isDressed(&d));
            QVERIFY(!(d.windowFlags() & Qt::FramelessWindowHint));
            QCOMPARE(d.contentsMargins(), before);
            QVERIFY(!d.findChild<QWidget*>(QStringLiteral("explorerDialogUnderlay")));
            QVERIFY(d.styleSheet().isEmpty());
            QCOMPARE(d.minimumSize(), d.minimumSizeHint());   // only the layout's own constraint
        }
        // 2. EXPLORER_DIALOG_SKIN=0 wins over setEnabled(true)
        ExplorerDialogSkin::setEnabled(true);
        qputenv("EXPLORER_DIALOG_SKIN", "0");
        QVERIFY(!ExplorerDialogSkin::enabled());
        {
            GenericDialog d;
            QVERIFY(showAndWait(&d));
            QVERIFY(!ExplorerDialogSkin::isDressed(&d));
            QVERIFY(!(d.windowFlags() & Qt::FramelessWindowHint));
            QVERIFY(d.styleSheet().isEmpty());
        }
        qputenv("EXPLORER_DIALOG_SKIN", "1");
        ExplorerDialogSkin::setEnabled(false);
        QVERIFY(ExplorerDialogSkin::enabled());   // =1 forces it on
        ExplorerDialogSkin::setEnabled(true);
    }

    // ---- text fit (DPR x font scale: see CMake) ----------------------------------------------------------------------------
    void textFitMatrix() {
        QStringList problems;
        for(bool darkApp : {true, false}) {
            QApplication::setPalette(appPalette(darkApp));
            QWidget owner;
            owner.setStyleSheet(PCManFM::explorerStyleSheet(darkApp));
            owner.show();
            for(const Case& c : cases()) {
                if(c.name == QLatin1String("color") || c.name == QLatin1String("font") || c.name == QLatin1String("filedialog") || c.name == QLatin1String("savedialog")) {
                    // Qt's own dialogs: audited too, but they are Qt's text (not translated by the app)
                }
                QDialog* d = c.make(&owner);
                const QString tag = QStringLiteral("%1 %2").arg(c.name, darkApp ? QStringLiteral("dark") : QStringLiteral("light"));
                if(!showAndWait(d)) { problems << tag + QStringLiteral(" not exposed"); delete d; continue; }
                QTest::qWait(30);
                TextFit::Audit a(tag);
                a.run(d);
                for(const auto& i : a.issues()) problems << i.str();
                // the dressed frame itself stays on the screen
                const QScreen* s = d->screen();
                if(s && !s->availableGeometry().adjusted(-4, -4, 4, 4).contains(d->frameGeometry().adjusted(ExplorerDialogSkin::chromeOf(d) ? ExplorerDialogSkin::chromeOf(d)->margin() : 0, 0, 0, 0).topLeft()))
                    problems << tag + QStringLiteral(": starts off the screen");
                delete d;
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    // ---- DPR ---------------------------------------------------------------------------------------------------------------
    void theFrameStaysSharpAtEveryDpr() {
        GenericDialog d;
        QVERIFY(showAndWait(&d));
        const QPixmap pm = d.grab();
        QCOMPARE(pm.devicePixelRatio(), dprNow());
        const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        const qreal dpr = pm.devicePixelRatio();
        // the 1 px border is ONE device pixel wide at 100 / 150 / 200 %: the pixel next to it is body or strip
        const ExplorerDialogTheme t = ExplorerDialogTheme::of(true);
        const int y = int(150 * dpr);
        QVERIFY2(near(QColor::fromRgba(img.pixel(0, y)), t.border, 14), qPrintable(QColor::fromRgba(img.pixel(0, y)).name()));
        QVERIFY2(near(QColor::fromRgba(img.pixel(int(std::ceil(dpr)) + 1, y)), t.body, 6), qPrintable(QColor::fromRgba(img.pixel(int(std::ceil(dpr)) + 1, y)).name()));
        // close X reachable: 32 x 30 logical target at the top right
        ExplorerDialogChrome* c = ExplorerDialogSkin::chromeOf(&d);
        QVERIFY(c);
        QVERIFY(c->closeButton()->width() >= 30 && c->closeButton()->height() >= 28);
        QCOMPARE(c->closeButton()->geometry().right() + 2, d.width());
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
    app.settings().load(QStringLiteral("dialogskin-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    DialogSkinTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_dialogskin.moc"
