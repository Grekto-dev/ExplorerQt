// SPDX-License-Identifier: GPL-2.0-or-later
// Item 9 (phase 8): no text may be cut in any dialog the app can reach. Every text-bearing widget of Properties (file, folder,
// several items, Security/Details, Permissions, Open with), Folder Options, About and the standard prompts is measured against
// the geometry it really has (tests/textfit/textfit.h) for 7 locales x light/dark; the process-wide DPR (QT_SCALE_FACTOR) and
// font scale (TEXTFIT_FONT_SCALE) come from CTest, so the same binary runs the DPR 1/1.5/2 x font 100/120/150 % matrix.
#include "application.h"
#include "explorerfolderoptions.h"
#include "explorermenueditor.h"
#include "explorermenustore.h"
#include "explorerconflictdialog.h"
#include "explorerproperties.h"
#include "explorertransferdialog.h"
#include "mainwindow.h"
#include "textfit.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QGroupBox>
#include <QHeaderView>
#include <QRadioButton>
#include <QStandardItemModel>
#include <QTableView>
#include <QTabBar>
#include <QTreeView>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLibraryInfo>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QStackedWidget>
#include <QTabWidget>
#include <QRandomGenerator>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <QTest>
#include <gio/gio.h>

using namespace PCManFM;
using namespace PCManFM::ExplorerProps;

namespace {

struct Condition {
    const char* name;
    QLocale::Language language;
    QLocale::Country country;
    const char* qm;   // suffix of pcmanfm-qt_<qm>.qm / qtbase_<qm>.qm
};
// The 8 languages the shipped translations cover that matter for width: Portuguese (source), English, Spanish, French,
// German (long words), Russian (Cyrillic, wide), Japanese (CJK, tall) and Arabic (right to left).
const Condition kConditions[] = {
    {"pt_BR", QLocale::Portuguese, QLocale::Brazil, "pt_BR"}, {"en_US", QLocale::English, QLocale::UnitedStates, "en"},
    {"es_ES", QLocale::Spanish, QLocale::Spain, "es"},        {"fr_FR", QLocale::French, QLocale::France, "fr"},
    {"de_DE", QLocale::German, QLocale::Germany, "de"},       {"ru_RU", QLocale::Russian, QLocale::Russia, "ru"},
    {"ja_JP", QLocale::Japanese, QLocale::Japan, "ja"},
    {"ar_EG", QLocale::Arabic, QLocale::Egypt, "ar"},   // right to left (qtbase_ar mirrors the windows)
};

std::shared_ptr<const Fm::FileInfo> infoFor(const QString& path) {
    GFile* gf = g_file_new_for_path(QFile::encodeName(path).constData());
    GFileInfo* gi = g_file_query_info(gf, "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
    Fm::GFileInfoPtr ptr{gi, false};
    auto fi = std::make_shared<Fm::FileInfo>(ptr, Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData()));
    g_object_unref(gf);
    return fi;
}
bool touch(const QString& path, const QByteArray& data = {}) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
QDialog* open(const QStringList& paths) {
    Fm::FileInfoList list;
    for(const auto& p : paths) list.push_back(infoFor(p));
    return showExplorerProperties(list, nullptr);
}

QPalette darkPalette() {
    QPalette dark;
    dark.setColor(QPalette::Window, QColor(32, 32, 32));
    dark.setColor(QPalette::WindowText, Qt::white);
    dark.setColor(QPalette::Base, QColor(28, 28, 28));
    dark.setColor(QPalette::Text, Qt::white);
    dark.setColor(QPalette::Button, QColor(45, 45, 45));
    dark.setColor(QPalette::ButtonText, Qt::white);
    return dark;
}

// The widget the next step of a sweep must inspect: the application-modal one, or the application chooser (a flyout that is NOT modal since the
// click-outside change: ExplorerChooser::choose() shows it and waits with a local loop, so activeModalWidget() never sees it).
QWidget* modalOrChooser() {
    if(QWidget* m = QApplication::activeModalWidget()) return m;
    for(QWidget* w : QApplication::topLevelWidgets())
        if(w->isVisible() && QByteArrayView(w->metaObject()->className()) == "ExplorerAppChooser") return w;
    return nullptr;
}

// Runs `inspect` on the application-modal widget (or the non-modal application chooser) as soon as it shows up (the call that opens it blocks the caller).
void withModal(const std::function<void(QWidget*)>& inspect, const std::function<void()>& trigger) {
    bool seen = false;
    QTimer poll;
    poll.setInterval(10);
    QObject::connect(&poll, &QTimer::timeout, [&] {
        QWidget* modal = modalOrChooser();
        if(!modal || !modal->isVisible()) return;
        poll.stop();
        seen = true;
        inspect(modal);
        if(auto* d = qobject_cast<QDialog*>(modal)) d->reject(); else modal->close();
    });
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, [] { if(auto* m = modalOrChooser()) m->close(); });
    guard.start(8000);
    poll.start();
    trigger();
    QVERIFY2(seen, "o diálogo modal não apareceu");
}

// Text-fit failures that are accepted ONLY because the window already fills the virtual screen. The sweep runs on a 1920x1080 (logical)
// screen (tests/textfit/CMakeLists.txt), where nothing may be screen-limited: the list is empty and the ceiling is 0. A real case must be
// added here by name ("Widget#objectName|text") with a reason, and counts against the ceiling; anything else fails the test.
QStringList screenLimitNamed() { return {}; }
int screenLimitCap() { return 0; }

// A widget that paints its own text and publishes it (the contract of pcmanfm/explorertextfit.h), for the synthetic cases.
class SyntheticCells : public QWidget, public TextFitProvider {
public:
    explicit SyntheticCells(QList<TextFitCell> cells, QWidget* parent) : QWidget(parent), cells_(std::move(cells)) {}
    QList<TextFitCell> textFitCells() const override { return cells_; }
private:
    QList<TextFitCell> cells_;
};

struct Family { const char* cls; std::function<QWidget*(QWidget*, bool)> make; };   // (host, broken) -> widget
static QList<Family> families() {
    return {
        {"QComboBox", [](QWidget* h, bool broken) -> QWidget* {
            auto* c = new QComboBox(h);
            c->addItem(QStringLiteral("Uma opção de texto bastante comprida"));
            c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            c->setMinimumContentsLength(2);
            if(broken) c->setFixedWidth(70); else c->setFixedWidth(260);
            c->move(10, 10);
            return c; }},
        {"QCheckBox", [](QWidget* h, bool broken) -> QWidget* {
            auto* c = new QCheckBox(QStringLiteral("Uma caixa de seleção com legenda longa"), h);
            c->setFixedWidth(broken ? 60 : c->sizeHint().width() + 4);
            c->move(10, 40);
            return c; }},
        {"QRadioButton", [](QWidget* h, bool broken) -> QWidget* {
            auto* c = new QRadioButton(QStringLiteral("Um botão de opção com legenda longa"), h);
            c->setFixedWidth(broken ? 60 : c->sizeHint().width() + 4);
            c->move(10, 70);
            return c; }},
        {"QTabBar", [](QWidget* h, bool broken) -> QWidget* {
            auto* b = new QTabBar(h);
            b->addTab(QStringLiteral("Propriedades avançadas do sistema"));
            b->setUsesScrollButtons(false);
            b->setElideMode(Qt::ElideNone);
            b->setFixedWidth(broken ? 90 : 400);
            b->move(10, 100);
            return b; }},
        {"QGroupBox", [](QWidget* h, bool broken) -> QWidget* {
            auto* g = new QGroupBox(QStringLiteral("Um título de grupo bem comprido"), h);
            g->setGeometry(10, 140, broken ? 70 : 280, 40);
            return g; }},
        {"QHeaderView", [](QWidget* h, bool broken) -> QWidget* {
            auto* m = new QStandardItemModel(1, 1, h);
            m->setHorizontalHeaderLabels({QStringLiteral("Data de modificação")});
            auto* v = new QHeaderView(Qt::Horizontal, h);
            v->setModel(m);
            v->setGeometry(10, 190, 280, 24);
            v->setSectionResizeMode(QHeaderView::Fixed);
            v->resizeSection(0, broken ? 40 : 200);
            return v; }},
        {"QLineEdit", [](QWidget* h, bool broken) -> QWidget* {
            auto* e = new QLineEdit(QStringLiteral("um texto somente leitura bem longo"), h);
            e->setReadOnly(true);
            e->setGeometry(10, 220, broken ? 60 : 280, 24);
            return e; }},
        {"QTableView", [](QWidget* h, bool broken) -> QWidget* {
            auto* m = new QStandardItemModel(1, 1, h);
            m->setItem(0, 0, new QStandardItem(QStringLiteral("Uma célula de tabela com texto comprido")));
            auto* v = new QTableView(h);   // (a QListView never cuts: its items grow to their text and the view scrolls)
            v->setModel(m);
            v->horizontalHeader()->hide();
            v->horizontalHeader()->setStretchLastSection(false);
            v->setGeometry(10, 250, 280, 40);
            v->setColumnWidth(0, broken ? 70 : 275);
            return v; }},
        {"QTreeView", [](QWidget* h, bool broken) -> QWidget* {
            auto* m = new QStandardItemModel(1, 1, h);
            m->setItem(0, 0, new QStandardItem(QStringLiteral("Um item de árvore com texto comprido")));
            auto* v = new QTreeView(h);
            v->setModel(m);
            v->setHeaderHidden(true);
            v->header()->setStretchLastSection(false);
            v->setGeometry(10, 300, 280, 40);
            v->setColumnWidth(0, broken ? 60 : 270);
            return v; }},
        {"TextFitProvider", [](QWidget* h, bool broken) -> QWidget* {
            QList<TextFitCell> cells;
            TextFitCell a; a.text = QStringLiteral("Texto pintado pelo próprio widget"); a.rect = QRectF(4, 4, broken ? 50 : 270, 20);
            cells << a;
            auto* w = new SyntheticCells(cells, h);
            w->setGeometry(10, 350, 280, 28);
            return w; }},
        {"TextFitProvider (elisão sem tooltip)", [](QWidget* h, bool broken) -> QWidget* {
            TextFitCell a; a.text = QStringLiteral("/home/ab…yz/arquivo"); a.fullText = QStringLiteral("/home/abcdefghijklmnopqrstuvwxyz/arquivo");
            a.rect = QRectF(4, 4, 270, 20);
            auto* w = new SyntheticCells({a}, h);
            w->setGeometry(10, 380, 280, 28);
            if(!broken) w->setToolTip(a.fullText);   // declared elision must carry the whole text as its tooltip
            return w; }},
    };
}

}   // namespace

class TextFitTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    QList<QTranslator*> translators_;
    QPalette lightPalette_;
    Prompts defaults_;
    QString p(const QString& rel) const { return dir_.filePath(rel); }

    void apply(const Condition& c, bool dark) {
        currentRow_ = QStringLiteral("%1 %2").arg(QLatin1String(c.name), dark ? QStringLiteral("escuro") : QStringLiteral("claro"));
        for(auto* t : translators_) { QCoreApplication::removeTranslator(t); delete t; }
        translators_.clear();
        const QLocale locale(c.language, c.country);
        QLocale::setDefault(locale);
        const QString suffix = QString::fromLatin1(c.qm);
        for(const auto& spec : {std::pair<QString, QString>{QStringLiteral("pcmanfm-qt_") + suffix, QStringLiteral(EXPLORER_QM_DIR)},
                                {QStringLiteral("qtbase_") + suffix, QLibraryInfo::path(QLibraryInfo::TranslationsPath)}}) {
            auto* t = new QTranslator(this);
            if(t->load(spec.first, spec.second)) { QCoreApplication::installTranslator(t); translators_ << t; } else delete t;
        }
        QApplication::setPalette(dark ? darkPalette() : lightPalette_);
    }
    // TEXTFIT_CAPTURE_DIR: save what was audited (one condition only, set by the caller through TEXTFIT_CAPTURE_ONLY="pt_BR claro").
    QString currentRow_;
    void capture(QWidget* w, const QString& label, const QString& suffix) {
        const QByteArray dir = qgetenv("TEXTFIT_CAPTURE_DIR");
        if(dir.isEmpty() || (qEnvironmentVariableIsSet("TEXTFIT_CAPTURE_ONLY") && currentRow_ != qEnvironmentVariable("TEXTFIT_CAPTURE_ONLY"))) return;
        QString name = label + suffix;
        name.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9]+")), QStringLiteral("_"));
        QDir().mkpath(QString::fromUtf8(dir));
        w->grab().save(QStringLiteral("%1/%2_%3.png").arg(QString::fromUtf8(dir), name, QString(currentRow_).replace(QLatin1Char(' '), QLatin1Char('_'))));
    }
    // Audits the window as it is, then every tab of any QTabWidget / the Properties tab strip.
    int screenLimited_ = 0;
    QStringList audit(QWidget* w, const QString& label, int* count = nullptr) {
        w->show();
        QTest::qWaitForWindowExposed(w);
        QCoreApplication::processEvents();
        QStringList out;
        auto once = [&](const QString& tag) {
            QCoreApplication::processEvents();
            TextFit::Audit a(label + tag);
            a.run(w);
            for(const auto& i : a.issues()) out << i.str();
            out += TextFit::screenLimitProblems(a.limited(), screenLimitNamed(), screenLimitCap());   // never dropped: named, capped, or a failure
            if(count) *count += a.checked();
            screenLimited_ += a.screenLimited();
        };
        once(QString());
        capture(w, label, QString());
        if(auto* strip = w->findChild<QWidget*>(QStringLiteral("propsTabs"))) {
            if(auto* provider = dynamic_cast<TextFitProvider*>(strip)) {
                const auto cells = provider->textFitCells();
                for(int i = 1; i < cells.size(); ++i) {
                    QTest::mouseClick(strip, Qt::LeftButton, {}, cells[i].rect.center().toPoint());
                    once(QStringLiteral(" aba %1 (%2)").arg(i).arg(cells[i].text));
                    capture(w, label, QStringLiteral("-aba%1").arg(i));
                }
            }
        }
        for(auto* tabs : w->findChildren<QTabWidget*>()) {
            for(int i = 1; i < tabs->count(); ++i) {
                tabs->setCurrentIndex(i);
                once(QStringLiteral(" aba %1 (%2)").arg(i).arg(tabs->tabText(i)));
                capture(w, label, QStringLiteral("-aba%1").arg(i));
            }
        }
        for(auto* stack : w->findChildren<QStackedWidget*>()) {
            if(qobject_cast<QTabWidget*>(stack->parentWidget())) continue;   // QTabWidget's own pages are cycled above
            for(int i = 1; i < stack->count(); ++i) {
                stack->setCurrentIndex(i);
                once(QStringLiteral(" página %1").arg(i));
                capture(w, label, QStringLiteral("-pagina%1").arg(i));
            }
        }
        return out;
    }
    static void verify(const QStringList& problems, int count) {
        QVERIFY2(count > 0, "a auditoria não mediu nenhum widget");
        QVERIFY2(problems.isEmpty(), qPrintable(QStringLiteral("%1 texto(s) cortado(s):\n  %2").arg(problems.size()).arg(problems.join(QStringLiteral("\n  ")))));
    }
    void data() {
        QTest::addColumn<int>("condition");
        QTest::addColumn<bool>("dark");
        for(int i = 0; i < int(std::size(kConditions)); ++i)
            for(bool dark : {false, true}) QTest::newRow(qPrintable(QStringLiteral("%1 %2").arg(QLatin1String(kConditions[i].name), dark ? QStringLiteral("escuro") : QStringLiteral("claro")))) << i << dark;
    }
    // the synthetic cases are written for 12px text whatever font scale the CTest entry runs with
    static QFont syntheticFont() { QFont f = QApplication::font(); f.setPixelSize(12); return f; }
    void closeAll() {
        for(auto* w : QApplication::topLevelWidgets()) {
            const QString n = w->objectName();
            if(n == QLatin1String("explorerProperties") || n == QLatin1String("explorerFolderOptions") || n == QLatin1String("explorerMenuEditor")) delete w;
        }
    }

private Q_SLOTS:
    void initTestCase() {
        ExplorerTransferDialog::setExtraShowDelayMs(0);   // the audits / captures show the delete windows at once (the real app waits 200 ms more, w17)
        QVERIFY(dir_.isValid());
        lightPalette_ = QApplication::palette();
        qInfo("condição: DPR %.2f, fonte do app %d px (%.1f pt), escala de fonte pedida %s", QGuiApplication::primaryScreen()->devicePixelRatio(), QFontInfo(QApplication::font()).pixelSize(),
              QApplication::font().pointSizeF(), qPrintable(qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1"))));
        defaults_ = prompts();
        prompts().error = [](QWidget*, const QString&) {};
        QVERIFY(QDir().mkpath(p(QStringLiteral("muitos/niveis/de/pastas/para/deixar/o/caminho/da/localizacao/bem/comprido/Documentos de Trabalho"))));
        QVERIFY(touch(p(QStringLiteral("muitos/niveis/de/pastas/para/deixar/o/caminho/da/localizacao/bem/comprido/relatorio-trimestral-final-revisado-2026-versao-definitiva.txt")), QByteArray(4500, 'x')));
        QImage img(40, 30, QImage::Format_RGB32);
        img.fill(Qt::red);
        img.setDotsPerMeterX(3780); img.setDotsPerMeterY(3780);
        QVERIFY(img.save(p(QStringLiteral("foto-de-ferias-na-praia.png"))));
        QVERIFY(QDir().mkpath(p(QStringLiteral("Pasta Com Nome Longo/sub"))));
        QVERIFY(touch(p(QStringLiteral("Pasta Com Nome Longo/a.txt")), "a") && touch(p(QStringLiteral("Pasta Com Nome Longo/sub/b.bin")), "bb"));
    }
    void cleanup() { closeAll(); }
    void cleanupTestCase() {
        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
        qInfo("casos limitados pela tela (%dx%d lógicos): %d (teto %d)", screen.width(), screen.height(), screenLimited_, screenLimitCap());
        QVERIFY2(screenLimited_ <= screenLimitCap(), "mais casos limitados pela tela que o teto declarado");
    }

    // ---- the audit itself must see what it is for (otherwise a green sweep means nothing)
    void auditSeesClippedText() {
        QWidget host;
        host.setFont(syntheticFont());
        host.resize(300, 200);
        auto* clipped = new QLabel(QStringLiteral("Acessado em: uma legenda que não cabe de jeito nenhum"), &host);
        clipped->setGeometry(10, 10, 80, 16);
        auto* tall = new QLabel(QStringLiteral("quebra em varias linhas porque a coluna e estreita demais"), &host);
        tall->setWordWrap(true);
        tall->setGeometry(10, 40, 80, 16);
        auto* button = new QPushButton(QStringLiteral("Cancelar tudo agora"), &host);
        button->setFixedSize(60, 23);
        button->move(10, 80);
        auto* undeclared = new QLabel(QStringLiteral("/home/ab…yz/arquivo"), &host);
        undeclared->setGeometry(10, 110, 250, 16);
        auto* overflow = new QLabel(QStringLiteral("filho"), &host);
        overflow->setGeometry(240, 150, 100, 16);   // sticks out of the 300px parent
        host.show();
        QTest::qWaitForWindowExposed(&host);
        TextFit::Audit audit(QStringLiteral("sintético"));
        audit.run(&host);
        QStringList text;
        for(const auto& i : audit.issues()) text << i.str();
        const QString all = text.join(QLatin1Char('\n'));
        QVERIFY2(all.contains(QStringLiteral("QLabel")) && all.contains(QStringLiteral("não cabe")), qPrintable(all));
        QVERIFY2(all.contains(QStringLiteral("quebra em")), qPrintable(all));
        QVERIFY2(all.contains(QStringLiteral("QPushButton")), qPrintable(all));
        QVERIFY2(all.contains(QStringLiteral("elisão não declarada")), qPrintable(all));
        QVERIFY2(all.contains(QStringLiteral("cortado pela geometria do ancestral")), qPrintable(all));
        QCOMPARE(audit.issues().size(), 6);   // the fixed-size button is reported by two rules (6px of air, and the caption itself)
    }
    void auditAcceptsFittingText() {
        QWidget host;
        host.setFont(syntheticFont());
        host.resize(300, 200);
        auto* ok = new QLabel(QStringLiteral("Tamanho:"), &host);
        ok->setGeometry(10, 10, ok->sizeHint().width(), ok->sizeHint().height());
        auto* wrapped = new QLabel(QStringLiteral("duas linhas de texto cabem aqui dentro"), &host);
        wrapped->setWordWrap(true);
        wrapped->setGeometry(10, 40, 80, wrapped->heightForWidth(80));
        host.show();
        QTest::qWaitForWindowExposed(&host);
        TextFit::Audit audit(QStringLiteral("sintético"));
        audit.run(&host);
        QStringList text;
        for(const auto& i : audit.issues()) text << i.str();
        QVERIFY2(audit.issues().isEmpty(), qPrintable(text.join(QLatin1Char('\n'))));
        QCOMPARE(audit.checked(), 2);
    }


    // ---- one defect per widget family the audit claims to cover (each must be reported, and the same widget made to fit must not be)
    void auditSeesAClippedTextInEveryWidgetFamily_data() {
        QTest::addColumn<int>("family");
        const auto fams = families();
        for(int i = 0; i < fams.size(); ++i) QTest::newRow(fams[i].cls) << i;
    }
    void auditSeesAClippedTextInEveryWidgetFamily() {
        QFETCH(int, family);
        const Family f = families()[family];
        for(const bool broken : {true, false}) {
            QWidget host;
            host.setFont(syntheticFont());
            host.resize(320, 420);
            f.make(&host, broken);
            host.show();
            QTest::qWaitForWindowExposed(&host);
            QCoreApplication::processEvents();
            TextFit::Audit audit(QStringLiteral("sintético"));
            audit.run(&host);
            QStringList text;
            for(const auto& i : audit.issues()) text << i.str();
            const QString all = text.join(QLatin1Char('\n'));
            QVERIFY2(audit.checked() >= 1, f.cls);   // the audit looked at it at all
            if(broken) QVERIFY2(!audit.issues().isEmpty() && audit.limited().isEmpty(), qPrintable(QStringLiteral("%1 defeituoso passou sem aviso").arg(QLatin1String(f.cls))));
            else QVERIFY2(audit.issues().isEmpty() && audit.limited().isEmpty(), qPrintable(QStringLiteral("%1 que cabe foi reprovado:\n%2").arg(QLatin1String(f.cls), all)));
        }
    }
    // A case limited by the screen is never waved through: it is reported with its problem, it must be named, and the named ones are capped.
    void auditReportsAScreenLimitedCaseAndFailsUnlessItIsNamed() {
        QWidget host;
        host.setFont(syntheticFont());
        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
        host.resize(screen.width(), 100);
        auto* button = new QPushButton(QStringLiteral("Uma legenda de botão bem comprida"), &host);
        button->setMinimumWidth(10);
        button->setMaximumWidth(60);   // not "fixed": the window could have grown it were it not as wide as the screen
        button->setGeometry(10, 10, 60, 23);
        host.show();
        QTest::qWaitForWindowExposed(&host);
        if(host.width() + 8 < screen.width()) QSKIP("o servidor de janelas não deu a largura da tela à janela sintética");
        TextFit::Audit audit(QStringLiteral("sintético"));
        audit.run(&host);
        QCOMPARE(audit.limited().size(), 1);
        QVERIFY(audit.issues().isEmpty());
        QVERIFY2(audit.limited().first().problem.contains(QStringLiteral("legenda")), qPrintable(audit.limited().first().problem));
        // 1. not named: a failure carrying the whole problem
        const QStringList unnamed = TextFit::screenLimitProblems(audit.limited(), {}, 5);
        QCOMPARE(unnamed.size(), 1);
        QVERIFY(unnamed.first().contains(QStringLiteral("limitado pela tela e não declarado")));
        // 2. named, but over the ceiling: still a failure
        const QStringList named = {audit.limited().first().key()};
        QVERIFY(TextFit::screenLimitProblems(audit.limited(), named, 1).isEmpty());
        const QStringList over = TextFit::screenLimitProblems(audit.limited(), named, 0);
        QCOMPARE(over.size(), 1);
        QVERIFY2(over.first().contains(QStringLiteral("teto")), qPrintable(over.first()));
        // the sweep's own list is empty and its ceiling zero on the virtual screen: nothing is screen-limited there
        QVERIFY(screenLimitNamed().isEmpty());
        QCOMPARE(screenLimitCap(), 0);
    }
    void theSweepScreenIsAsBigAsARealOne() {
        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();   // logical px
        QVERIFY2(screen.width() >= 1366 && screen.height() >= 700, qPrintable(QStringLiteral("a tela virtual da varredura é %1x%2").arg(screen.width()).arg(screen.height())));
    }

    // ---- Copy/move dialog (Fewer/More details, long names, many items, conflict and error), light and dark
    void transferDialog_data() { data(); }
    void transferDialog() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        qputenv("EXPLORER_TRANSFER_THEME", dark ? "dark" : "light");
        int count = 0;
        QStringList problems;
        QTemporaryDir dir;
        const QString longName = QStringLiteral("relatorio-trimestral-final-revisado-2026-versao-definitiva-com-nome-muito-comprido.txt");
        QDir().mkpath(dir.filePath(QStringLiteral("origem/subpasta-com-um-nome-bem-comprido-para-testar-o-corte")));
        QDir().mkpath(dir.filePath(QStringLiteral("destino")));
        QFile f(dir.filePath(QStringLiteral("origem/subpasta-com-um-nome-bem-comprido-para-testar-o-corte/") + longName));
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        const Fm::FilePathList list{Fm::FilePath::fromLocalPath(f.fileName().toLocal8Bit().constData())};
        for(const bool expanded : {false, true}) {
            Fm::FileOperation op(Fm::FileOperation::Copy, list);
            std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
            QVERIFY(d);
            d->setDarkTheme(dark);
            d->setSourceFiles(list);
            d->setDestPath(Fm::FilePath::fromLocalPath(dir.filePath(QStringLiteral("destino")).toLocal8Bit().constData()));
            d->setCurFile(f.fileName());
            d->setFilesProcessed(0, 1234567);
            d->setDataTransferred(1ULL << 40, 3ULL << 40);
            d->setPercent(33);
            d->setRemainingTime(7260);
            d->setDetailsExpanded(expanded, false);
            problems += audit(d.get(), QStringLiteral("Transferência(%1)").arg(expanded ? QStringLiteral("mais detalhes") : QStringLiteral("menos detalhes")), &count);
        }
        const QString link = QStringLiteral("Copiando 1.234.567 itens de origem-c…ido para destin…bem");   // as ExplorerTransferDialog::summaryHtml elides it
        ExplorerConflictDialog::FileFacts a{longName, QStringLiteral("origem"), 2684354560ULL, QDateTime::currentDateTime()};
        std::unique_ptr<ExplorerConflictDialog> one(ExplorerConflictDialog::single(link, a, a));
        problems += audit(one.get(), QStringLiteral("Conflito(um arquivo)"), &count);
        std::unique_ptr<ExplorerConflictDialog> many(ExplorerConflictDialog::multiple(link, 1234567));
        problems += audit(many.get(), QStringLiteral("Conflito(vários)"), &count);
        std::unique_ptr<ExplorerConflictDialog> atLeast(ExplorerConflictDialog::multiple(link, 20000, nullptr, true));   // the walk's own limit: "pelo menos 20.000"
        problems += audit(atLeast.get(), QStringLiteral("Conflito(pelo menos N)"), &count);
        {   // the comparison list: 12 rows (the VM's), one with a very long name, folders with long names, then the one-row page
            QVector<ExplorerConflictDialog::ConflictItem> rows;
            for(int i = 0; i < 12; ++i) {
                ExplorerConflictDialog::ConflictItem it;
                it.key = QStringLiteral("/d/%1").arg(i);
                const QString n = i == 1 ? longName : QStringLiteral("arq-%1.dat").arg(i, 2, 10, QLatin1Char('0'));
                it.source = {n, QStringLiteral("origem-com-nome-bem-comprido-para-testar-o-corte"), quint64(2684354560ULL) + quint64(i), QDateTime(QDate(2026, 11, 25), QTime(11, 14))};
                it.dest = {n, QStringLiteral("destino-com-nome-ainda-mais-comprido-para-o-corte"), quint64(1100) * i, QDateTime(QDate(2026, 12, 31), QTime(23, 59))};
                rows << it;
            }
            ExplorerConflictListDialog list(rows);
            list.show();
            list.hoverRowForTesting(1);   // the elided long name carries its tooltip (what the pointer does)
            problems += audit(&list, QStringLiteral("Conflito(lista de 12)"), &count);
            list.setIgnoreIdentical(false);
            list.scrollTo(104);
            list.hoverRowForTesting(1);
            problems += audit(&list, QStringLiteral("Conflito(lista rolada)"), &count);
            ExplorerConflictListDialog onlyOne({rows.first()});
            onlyOne.show();
            problems += audit(&onlyOne, QStringLiteral("Conflito(lista de 1)"), &count);
        }
        for(const auto type : {Fm::FileOperation::Trash, Fm::FileOperation::Delete}) {   // recycle / delete: items per second
            for(const bool expanded : {false, true}) {
                Fm::FileOperation op(type, list);
                std::unique_ptr<ExplorerTransferDialog> d(qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&op)));
                QVERIFY(d);
                d->setDarkTheme(dark);
                d->setSourceFiles(list);
                d->setCurFile(f.fileName());
                d->setFilesProcessed(0, 1234567);
                qint64 now = 0;
                d->setClockForTesting([&now] { return now; });
                for(int i = 1; i <= 5; ++i) { now += 1000; d->setFilesProcessed(quint64(i) * 12345678, 1234567890123ULL); }
                d->setPercent(33);
                d->setRemainingTime(8700);
                d->setDetailsExpanded(expanded, false);
                problems += audit(d.get(), QStringLiteral("%1(%2)").arg(type == Fm::FileOperation::Trash ? QStringLiteral("Reciclar") : QStringLiteral("Excluir"),
                                                                       expanded ? QStringLiteral("mais detalhes") : QStringLiteral("menos detalhes")), &count);
            }
        }
        std::unique_ptr<ExplorerConflictDialog> err(ExplorerConflictDialog::error(QStringLiteral("Arquivo em Uso"),
            QStringLiteral("A ação não pode ser concluída porque o arquivo está aberto em outro programa. Feche o arquivo e tente novamente."), a));
        problems += audit(err.get(), QStringLiteral("Erro(arquivo em uso)"), &count);
        std::unique_ptr<ExplorerConflictDialog> errSkip(ExplorerConflictDialog::error(QStringLiteral("Erro"),
            QStringLiteral("Você precisa de permissão para executar esta ação.\nPermissão negada ao abrir o arquivo."), a, nullptr,
            ExplorerConflictDialog::ErrorChoices::RetrySkipCancel));
        problems += audit(errSkip.get(), QStringLiteral("Erro(tentar/ignorar/cancelar)"), &count);
        std::unique_ptr<ExplorerConflictDialog> errNoRetry(ExplorerConflictDialog::error(QStringLiteral("Erro"),
            QStringLiteral("Cannot copy a directory into itself!"), a, nullptr, ExplorerConflictDialog::ErrorChoices::SkipCancel));
        problems += audit(errNoRetry.get(), QStringLiteral("Erro(ignorar/cancelar)"), &count);
        std::unique_ptr<ExplorerConflictDialog> errOk(ExplorerConflictDialog::error(QStringLiteral("Erro"),
            QStringLiteral("A operação não pôde ser concluída."), a, nullptr, ExplorerConflictDialog::ErrorChoices::OkOnly));
        problems += audit(errOk.get(), QStringLiteral("Erro(crítico, só OK)"), &count);
        qputenv("EXPLORER_TRANSFER_THEME", "dark");
        verify(problems, count);
    }

    // ---- Properties
    void propertiesFile_data() { data(); }
    void propertiesFile() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        int count = 0;
        QStringList problems;
        for(const char* rel : {"muitos/niveis/de/pastas/para/deixar/o/caminho/da/localizacao/bem/comprido/relatorio-trimestral-final-revisado-2026-versao-definitiva.txt",
                               "foto-de-ferias-na-praia.png"}) {
            auto* d = open({p(QString::fromLatin1(rel))});
            QVERIFY(d);
            problems += audit(d, QStringLiteral("Propriedades(arquivo %1)").arg(QFileInfo(QString::fromLatin1(rel)).suffix()), &count);
            delete d;
        }
        verify(problems, count);
    }
    // The "Local" value of Properties is middle-elided to its column. Qt lays the two halves of a middle elision out apart, so for ~1 name in
    // 10000 (and a fractional DPR) the joined text came out up to 5 px wider than asked, and the sweep above failed depending on the RANDOM name
    // of its temporary directory (a flake that vanished on rerun). This one is deterministic: a seeded sweep of temp-dir-like names (random
    // scratch + random leaf, the shape that exposed it) x widths, through the real label of the real dialog; every shown text must fit by the
    // metrics the audit uses, and the sweep must really elide.
    void elidedLocationNeverOverflowsItsColumnWhateverTheName() {
        apply(kConditions[0], false);
        auto* d = open({p(QStringLiteral("foto-de-ferias-na-praia.png"))});
        QVERIFY(d);
        d->show();
        QVERIFY(QTest::qWaitForWindowExposed(d));
        auto* label = d->findChild<QLabel*>(QStringLiteral("propsLocation"));
        auto* provider = dynamic_cast<TextFitProvider*>(label);
        QVERIFY(label && provider);
        label->setMinimumWidth(0);
        static const char alpha[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
        QRandomGenerator rng(4242);
        const QFontMetricsF fm(label->font(), label);
        int checked = 0, elided = 0;
        QStringList bad;
        const double sampleWidth = fm.horizontalAdvance(QStringLiteral("/home/pedro/.hermes/cache/scratch/w5s-ct.abcdef/t/explorerqt-abcdef"));
        for(int step = 0; step < 400; ++step) {
            label->setFixedWidth(qRound(sampleWidth * (0.45 + 0.5 * step / 400.0)));   // always narrower than the text: it is always elided
            QCoreApplication::processEvents();
            for(int k = 0; k < 75; ++k) {
                QString leaf, scratch;
                for(int i = 0; i < 6; ++i) { leaf += QLatin1Char(alpha[rng.bounded(62)]); scratch += QLatin1Char(alpha[rng.bounded(62)]); }
                const QString full = QStringLiteral("/home/pedro/.hermes/cache/scratch/w5s-ct.%1/t/explorerqt-%2").arg(scratch, leaf);
                label->setText(full);
                const TextFitCell cell = provider->textFitCells().first();
                ++checked;
                if(cell.text != full) ++elided;
                const double need = fm.horizontalAdvance(cell.text);
                if(need > cell.rect.width() + 0.5 && bad.size() < 5) bad << QStringLiteral("%1 -> %2: %3px in %4px").arg(full, cell.text).arg(need, 0, 'f', 1).arg(cell.rect.width());
            }
        }
        QVERIFY2(bad.isEmpty(), qPrintable(QStringLiteral("%1 of %2 elided names overflow:\n  %3").arg(bad.size()).arg(checked).arg(bad.join(QStringLiteral("\n  ")))));
        QVERIFY2(elided > checked * 9 / 10, "the sweep must exercise the elision");
        delete d;
    }
    void propertiesFolder_data() { data(); }
    void propertiesFolder() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        auto* d = open({p(QStringLiteral("Pasta Com Nome Longo"))});
        QVERIFY(d);
        d->show();
        QTRY_VERIFY(!d->findChild<QLabel*>(QStringLiteral("propsContains"))->text().contains(QStringLiteral("Calculando")));
        int count = 0;
        const QStringList problems = audit(d, QStringLiteral("Propriedades(pasta)"), &count);
        verify(problems, count);
    }
    void propertiesMultiple_data() { data(); }
    void propertiesMultiple() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        auto* d = open({p(QStringLiteral("Pasta Com Nome Longo")), p(QStringLiteral("foto-de-ferias-na-praia.png")),
                        p(QStringLiteral("muitos/niveis/de/pastas/para/deixar/o/caminho/da/localizacao/bem/comprido/relatorio-trimestral-final-revisado-2026-versao-definitiva.txt"))});
        QVERIFY(d);
        d->show();
        QTRY_VERIFY(!d->findChild<QLabel*>(QStringLiteral("propsContains"))->text().contains(QStringLiteral("Calculando")));
        int count = 0;
        const QStringList problems = audit(d, QStringLiteral("Propriedades(vários)"), &count);
        verify(problems, count);
    }
    // Wave 5 / item A: the "Executar" group of Security (file, folder = disabled, several items = tri-state): the audit above measures the
    // texts; this one also proves the wrapped check box has the room of ALL its lines and lies inside the page, in every condition.
    void propertiesExecuteGroup_data() { data(); }
    void propertiesExecuteGroup() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        const QString longFile = p(QStringLiteral("muitos/niveis/de/pastas/para/deixar/o/caminho/da/localizacao/bem/comprido/relatorio-trimestral-final-revisado-2026-versao-definitiva.txt"));
        const QList<QStringList> selections{{longFile}, {p(QStringLiteral("Pasta Com Nome Longo"))}, {p(QStringLiteral("foto-de-ferias-na-praia.png")), longFile}};
        int index = 0;
        for(const QStringList& selection : selections) {
            ++index;
            auto* d = open(selection);
            QVERIFY(d);
            d->show();
            QTest::qWaitForWindowExposed(d);
            auto* strip = d->findChild<QWidget*>(QStringLiteral("propsTabs"));
            auto* provider = dynamic_cast<TextFitProvider*>(strip);
            QVERIFY(provider);
            for(const auto& cell : provider->textFitCells()) {
                if(cell.text == QCoreApplication::translate("PCManFM::ExplorerProperties", "Segurança")) QTest::mouseClick(strip, Qt::LeftButton, {}, cell.rect.center().toPoint());
            }
            QCoreApplication::processEvents();
            auto* box = d->findChild<QCheckBox*>(QStringLiteral("propsExecute"));
            auto* caption = d->findChild<QLabel*>(QStringLiteral("propsExecuteCaption"));
            QVERIFY2(box && caption, qPrintable(QStringLiteral("selection %1: the Executar group is missing").arg(index)));
            QVERIFY2(box->isVisible() && caption->isVisible(), "the group is not on the page of the Segurança tab");
            QCOMPARE(box->text(), QCoreApplication::translate("PCManFM::ExplorerProperties", "Permitir execução do arquivo como um programa"));   // the session language
            QCOMPARE(box->isEnabled(), index != 2);                                  // a folder: disabled, with the reason as tooltip
            if(index == 2) QCOMPARE(box->toolTip(), QCoreApplication::translate("PCManFM::ExplorerProperties", "Pastas não são executadas como programa. Para uma pasta, a execução do sistema é o acesso a ela (Editar…)."));
            // every line of the wrapped caption has room (the box's own width minus the 19 px box + text gap, scaled like the dialog)
            const double k = qMax(1.0, QFontInfo(QApplication::font()).pixelSize() / 12.0);
            const QFontMetricsF fm(box->font(), box);
            const double need = fm.boundingRect(QRectF(0, 0, box->width() - qRound(19 * k) - 2, 1e5), Qt::TextWordWrap, box->text()).height();
            QVERIFY2(box->height() + 0.5 >= need, qPrintable(QStringLiteral("selection %1: caption needs %2 px, box has %3").arg(index).arg(need).arg(box->height())));
            QVERIFY2(box->sizeHint().width() <= box->width(), "the box is narrower than its own size hint");
            // inside the page body (which scrolls when the window is capped; here nothing is capped)
            QWidget* body = box->parentWidget();
            QVERIFY2(box->geometry().bottom() < body->height() && box->geometry().right() < body->width(), qPrintable(QStringLiteral("selection %1: sticks out of the page").arg(index)));
            QVERIFY(caption->geometry().bottom() < box->geometry().top());
            QVERIFY2(caption->sizeHint().width() <= caption->width() + 1, "caption \"Executar\" is clipped");
            // no overlap with the content above it
            for(auto* sibling : body->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
                if(sibling == box || sibling == caption || !sibling->isVisibleTo(body) || sibling->objectName() == QLatin1String("propsExecuteRule")) continue;
                if(sibling->geometry().top() >= caption->geometry().top() - 1) QVERIFY2(!sibling->geometry().intersects(box->geometry()), qPrintable(sibling->objectName()));
            }
            capture(d, QStringLiteral("Executar"), QStringLiteral("-sel%1").arg(index));
            delete d;
        }
    }
    void propertiesSubdialogs_data() { data(); }
    void propertiesSubdialogs() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        auto* d = open({p(QStringLiteral("muitos/niveis/de/pastas/para/deixar/o/caminho/da/localizacao/bem/comprido/relatorio-trimestral-final-revisado-2026-versao-definitiva.txt"))});
        QVERIFY(d);
        d->show();
        QStringList problems;
        int count = 0;
        // Permissions (Editar…) lives on the Security tab
        auto* strip = d->findChild<QWidget*>(QStringLiteral("propsTabs"));
        auto* provider = dynamic_cast<TextFitProvider*>(strip);
        QVERIFY(provider);
        QTest::mouseClick(strip, Qt::LeftButton, {}, provider->textFitCells().at(1).rect.center().toPoint());
        auto* edit = d->findChild<QPushButton*>(QStringLiteral("propsEditPermissions"));
        QVERIFY(edit && edit->isEnabled());
        withModal([&](QWidget* m) { problems += audit(m, QStringLiteral("Permissões"), &count); }, [&] { edit->click(); });
        // Open with → Alterar… (General tab)
        QTest::mouseClick(strip, Qt::LeftButton, {}, provider->textFitCells().at(0).rect.center().toPoint());
        auto* change = d->findChild<QPushButton*>(QStringLiteral("propsChange"));
        QVERIFY(change);
        bool chooser = false;
        withModal([&](QWidget* m) { chooser = true; problems += audit(m, QStringLiteral("Abrir com"), &count); }, [&] { change->click(); });
        QVERIFY2(chooser, "o seletor Abrir com não abriu (aplicativo falso não foi encontrado pelo GIO)");
        verify(problems, count);
    }

    // ---- Folder Options
    void folderOptions_data() { data(); }
    void folderOptions() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        showExplorerFolderOptions(&window);
        auto* d = window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(d);
        int count = 0;
        const QStringList problems = audit(d, QStringLiteral("Opções de Pasta"), &count);
        d->close();
        verify(problems, count);
    }

    // ---- Customize context menu (dedicated window + import confirmation)
    void menuEditor_data() { data(); }
    void menuEditor() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        namespace EMC = PCManFM::ExplorerMenuConfig;
        ExplorerMenuStore::setFilePathOverride(p(QStringLiteral("menu-editor/context-menu.json")));
        EMC::Config seed = EMC::defaultConfig();
        EMC::Entry sh;
        sh.id = QStringLiteral("custom.sh"); sh.kind = EMC::Kind::Custom;
        sh.label = QStringLiteral("Converter a seleção para PNG com um rótulo bem comprido para testar o corte do texto");
        sh.command.program = QStringLiteral("convert \"$1\" \"$1.png\""); sh.command.useShell = true; sh.command.args = {QStringLiteral("%f")};
        sh.filter.include = {QStringLiteral("*.jpg"), QStringLiteral("image/*")};
        EMC::Entry sub;
        sub.id = QStringLiteral("custom.sub"); sub.kind = EMC::Kind::Submenu; sub.label = QStringLiteral("Mais ações"); sub.children = {sh};
        seed.item.insert(3, sub);
        seed.background.insert(1, sh);
        seed.background[1].id = QStringLiteral("custom.bg");
        QVERIFY(ExplorerMenuStore::setCurrent(seed));
        auto* ed = ExplorerMenuEditor::showFor(nullptr);
        QVERIFY(ed);
        int count = 0;
        QStringList problems = audit(ed, QStringLiteral("Editor do menu de contexto"), &count);   // standard entry selected: note only
        ed->selectEntry(QStringLiteral("custom.sh"));
        problems += audit(ed, QStringLiteral("Editor do menu de contexto (comando, shell)"), &count);
        ed->setSurface(EMC::Surface::Background);
        ed->selectEntry(QStringLiteral("custom.bg"));
        problems += audit(ed, QStringLiteral("Editor do menu de contexto (fundo)"), &count);
        ed->setSurface(EMC::Surface::Item);
        const QString file = p(QStringLiteral("menu-editor/import.json"));
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(EMC::toJson(seed));
        f.close();
        auto* review = ed->importFile(file);
        QVERIFY(review);
        problems += audit(review, QStringLiteral("Importar menu de contexto"), &count);
        review->reject();
        ed->setAttribute(Qt::WA_DeleteOnClose, false);
        ed->setConfig(EMC::defaultConfig());   // nothing pending: no discard prompt
        delete ed;
        ExplorerMenuStore::setFilePathOverride(QString());
        verify(problems, count);
    }

    // ---- Sobre
    void about_data() { data(); }
    void about() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        auto* action = window.findChild<QAction*>(QStringLiteral("actionAbout"));
        QVERIFY(action);
        QStringList problems;
        int count = 0;
        withModal([&](QWidget* m) { problems += audit(m, QStringLiteral("Sobre"), &count); }, [&] { action->trigger(); });
        verify(problems, count);
    }


    // ---- inherited dialogs the app still reaches: Preferences (⌄ menu), Connect to server, hidden shortcuts
    void upstreamDialogs_data() { data(); }
    void upstreamDialogs() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        QStringList problems;
        int count = 0;
        auto* app = static_cast<Application*>(qApp);
        app->preferences(QString());
        QPointer<QWidget> prefs;
        for(auto* w : QApplication::topLevelWidgets()) if(w->isVisible() && w->inherits("PCManFM::PreferencesDialog")) prefs = w;
        QVERIFY2(prefs, "a janela de Preferências não abriu");
        problems += audit(prefs, QStringLiteral("Preferências"), &count);
        prefs->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   // the dialog deletes itself on close: the next row must build a fresh one
        QVERIFY(!prefs);
        {   // the Folders page has a longer note while "remember each folder's view settings" is off
            app->settings().setRememberFolderViews(false);
            const auto restore = qScopeGuard([app] { app->settings().setRememberFolderViews(true); });
            app->preferences(QStringLiteral("folders"));
            for(auto* w : QApplication::topLevelWidgets()) if(w->isVisible() && w->inherits("PCManFM::PreferencesDialog")) prefs = w;
            QVERIFY(prefs && prefs->findChild<QWidget*>(QStringLiteral("foldersPage"))->isVisible());
            QTest::qWait(20);
            TextFit::Audit off(QStringLiteral("Preferências, Pastas"));
            off.run(prefs);
            for(const auto& i : off.issues()) problems << i.str();
            problems += TextFit::screenLimitProblems(off.limited(), screenLimitNamed(), screenLimitCap());
            count += off.checked();
            prefs->close();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        app->connectToServer();
        QPointer<QWidget> connect;
        for(auto* w : QApplication::topLevelWidgets()) if(w->isVisible() && w->inherits("PCManFM::ConnectServerDialog")) connect = w;
        QVERIFY2(connect, "Conectar ao servidor não abriu");
        problems += audit(connect, QStringLiteral("Conectar ao servidor"), &count);
        connect->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto* shortcuts = window.findChild<QAction*>(QStringLiteral("actionHiddenShortcuts"));
        QVERIFY(shortcuts);
        withModal([&](QWidget* m) { problems += audit(m, QStringLiteral("Atalhos ocultos"), &count); }, [&] { shortcuts->trigger(); });
        verify(problems, count);
    }

    // ---- standard notices (confirm, recursive choice, error) of Properties
    void standardPrompts_data() { data(); }
    void standardPrompts() {
        QFETCH(int, condition);
        QFETCH(bool, dark);
        apply(kConditions[condition], dark);
        QStringList problems;
        int count = 0;
        const QString name = QStringLiteral("relatorio-trimestral-final-revisado-2026-versao-definitiva.txt");
        withModal([&](QWidget* m) { problems += audit(m, QStringLiteral("Confirmar"), &count); },
                  [&] { defaults_.confirm(nullptr, QStringLiteral("Alterar permissões"), QStringLiteral("Alterar as permissões de “%1” de 644 para 600?").arg(name)); });
        withModal([&](QWidget* m) { problems += audit(m, QStringLiteral("Atributos"), &count); }, [&] { defaults_.recursiveChoice(nullptr, true); });
        withModal([&](QWidget* m) { problems += audit(m, QStringLiteral("Erro"), &count); },
                  [&] { defaults_.error(nullptr, QStringLiteral("%1: não é possível alterar permissões (link simbólico ou inexistente)").arg(name)); });
        verify(problems, count);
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
    // A text/plain handler so Properties → Open with → Alterar… has something to list (GIO reads mimeinfo.cache).
    const QString apps = isolated.filePath(QStringLiteral("data/applications"));
    QDir().mkpath(apps);
    touch(apps + QStringLiteral("/textfit-fake.desktop"),
          "[Desktop Entry]\nType=Application\nName=Editor de Texto de Teste com um Nome Bastante Comprido\nExec=true %f\nMimeType=text/plain;\n");
    touch(apps + QStringLiteral("/mimeinfo.cache"), "[MIME Cache]\ntext/plain=textfit-fake.desktop;\n");
    qputenv("XDG_DATA_DIRS", isolated.filePath(QStringLiteral("data")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=" + isolated.filePath(QStringLiteral("no-bus")).toUtf8()));
    // CTest passes "offscreen:configfile=..." (the virtual 1920x1080 screen); a bare run still gets the plain offscreen plugin.
    if(!qEnvironmentVariable("QT_QPA_PLATFORM").startsWith(QLatin1String("offscreen"))) qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("EXPLORER_ICON_SET");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qunsetenv("LANGUAGE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {   // what a 120 % / 150 % system font setting does to the application font
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale));
        else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    TextFitTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_textfit.moc"
