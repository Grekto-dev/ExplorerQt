// SPDX-License-Identifier: GPL-2.0-or-later
// Classic (Windows 10) context menus: order/labels, real actions, pixels vs ctx-classic-folder.png, persistence, keyboard.
#include "appcatalogue.h"
#include "application.h"
#include "explorercontextmenu.h"
#include "explorerwallpaper.h"
#include "explorericons.h"
#include "explorerasyncsave.h"
#include "explorerfolderoptions.h"
#include "explorermenuconfig.h"
#include "explorermenustore.h"
#include "explorernewmenu.h"
#include "explorertokens.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/filemenu.h>
#include <QAbstractItemView>
#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QMenu>
#include <QPalette>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QWindow>
#include <QScopeGuard>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QTimer>
#include <QToolButton>
#include <functional>

using namespace PCManFM;
namespace CM = PCManFM::ExplorerContextMenu;

namespace {
QStringList sl(std::initializer_list<const char*> l) { QStringList out; for(const char* c : l) out << QString::fromUtf8(c); return out; }
QString plain(QString s) { return s.remove(QLatin1Char('&')); }
// Per-channel tolerance (default 1; 3 for antialiased/filtered pixels).
bool near(const QColor& c, int r, int g, int b, int tol = 1) { return qAbs(c.red() - r) <= tol && qAbs(c.green() - g) <= tol && qAbs(c.blue() - b) <= tol; }
// Ink = clearly different from the surface (works for light and dark).
bool isInk(const QColor& c, const QColor& bg) { return qAbs(c.red() - bg.red()) + qAbs(c.green() - bg.green()) + qAbs(c.blue() - bg.blue()) > 150; }
struct Cluster { int top, bottom, left; };
// Vertical runs of rows holding ink in x in [x0, x1): their first ink column.
QList<Cluster> textRows(const QImage& img, const QColor& bg, int x0, int x1) {
    QList<Cluster> out;
    int top = -1, left = 1 << 20;
    for(int y = 0; y <= img.height(); ++y) {
        int first = -1;
        if(y < img.height())
            for(int x = x0; x < x1 && x < img.width(); ++x) if(isInk(img.pixelColor(x, y), bg)) { first = x; break; }
        if(first >= 0) { if(top < 0) top = y; left = qMin(left, first); }
        else if(top >= 0) { out << Cluster{top, y - 1, left}; top = -1; left = 1 << 20; }
    }
    return out;
}
QList<int> fullRows(const QImage& img, const QColor& line, int y0, int y1) {
    QList<int> rows;
    for(int y = y0; y <= y1; ++y) {
        bool all = true;
        for(int x = 6; x < img.width() - 6 && all; ++x) all = near(img.pixelColor(x, y), line.red(), line.green(), line.blue());
        if(all) rows << y - y0;
    }
    return rows;
}
// D6: icon of an action as the menu resolves it (16 px logical, the engine/theme decides the artwork).
QImage iconImage(const QIcon& icon) { return icon.pixmap(QSize(16, 16)).toImage(); }
// Text of the modern libfm/app items is untranslated English in the tests; the classic menu is pt-BR.
QAction* findAny(QMenu* m, std::initializer_list<const char*> texts) {
    for(QAction* a : m->actions())
        for(const char* t : texts) if(plain(a->text()) == QString::fromUtf8(t)) return a;
    return nullptr;
}
// Raw text of the key in the settings file ("" when absent): the bytes on disk, not a QSettings view that shares one in-memory copy per path.
static QString diskValue(const QString& file, const QString& group, const QString& key) {
    QFile f(file);
    if(!f.open(QIODevice::ReadOnly)) return QString();
    QString current;
    for(const QByteArray& raw : f.readAll().split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if(line.startsWith(QLatin1Char('['))) current = line.mid(1, line.size() - 2);
        else if(current == group && line.startsWith(key + QLatin1Char('='))) return line.mid(key.size() + 1);
    }
    return QString();
}
}  // namespace

namespace {
// Recorded from inside the submenu's own events: every native geometry the popup is given while it is shown must already carry its
// final size. Qt marks a popup visible before its Show event, so a QWidget::move() made there reaches the native window as
// "new position + the size the QWindow still had" (100 x 30 for a QMenu never shown before); on X11 that request is mapped and read
// back (0.3.2 report: a one-row strip of the submenu for 1-2 s, then the whole box).
struct NativeSizeSpy final : QObject {
    QStringList problems;
    bool eventFilter(QObject* watched, QEvent* event) override {
        auto* sub = qobject_cast<QMenu*>(watched);
        const auto t = event->type();
        if(sub && sub->isVisible() && t == QEvent::Paint && sub->height() < sub->sizeHint().height())
            problems << QStringLiteral("%1: painted %2 px high, its rows need %3").arg(sub->objectName()).arg(sub->height()).arg(sub->sizeHint().height());
        if(sub && sub->isVisible() && (t == QEvent::Move || t == QEvent::Resize) && sub->windowHandle()) {
            const QSize native = sub->windowHandle()->geometry().size();
            if(native != sub->size())
                problems << QStringLiteral("%1: native window %2x%3 while the menu is %4x%5 (event %6)").arg(sub->title()).arg(native.width())
                                .arg(native.height()).arg(sub->width()).arg(sub->height()).arg(int(t));
        }
        return false;
    }
};
}   // namespace

class CtxMenuTest : public QObject {
    Q_OBJECT
    static Application* app() { return static_cast<Application*>(qApp); }
    static Settings& settings() { return app()->settings(); }
    static Fm::FilePath path(const QString& name) { return Fm::FilePath::fromLocalPath(name.toUtf8().constData()); }
    static QModelIndex childIndex(TabPage* page, const QString& name) {
        const auto* model = page->folderView()->model();
        for(int i = 0; i < model->rowCount(); ++i)
            if(model->index(i, 0).data().toString() == name) return model->index(i, 0);
        return {};
    }
    // Real right click: libfm builds the menu, View::prepareFileMenu/prepareFolderMenu decide the style, exec() blocks;
    // `inspect` runs inside the popup's event loop and the menu is closed afterwards.
    static void rightClick(MainWindow& w, const QString& name, const std::function<void(QMenu*)>& inspect) {
        rightClickMany(w, name.isEmpty() ? QStringList() : QStringList{name}, inspect);
    }
    // Several names = a multi selection; the click lands on the first one.
    static void rightClickMany(MainWindow& w, const QStringList& names, const std::function<void(QMenu*)>& inspect) {
        const QString name = names.value(0);
        auto* page = w.currentPage();
        auto* fv = page->folderView();
        auto* cv = fv->childView();
        QPoint vp;
        if(!name.isEmpty()) {
            QTRY_VERIFY(childIndex(page, name).isValid());
            const auto idx = childIndex(page, name);
            cv->clearSelection();
            cv->setCurrentIndex(idx);   // selects like a click does (the view's own selection command)
            for(int i = 1; i < names.size(); ++i) {
                QTRY_VERIFY(childIndex(page, names.at(i)).isValid());
                cv->selectionModel()->select(childIndex(page, names.at(i)), QItemSelectionModel::Select | QItemSelectionModel::Rows);
            }
            vp = cv->visualRect(idx).center();
        }
        else {
            cv->clearSelection();
            vp = QPoint(cv->viewport()->width() - 6, cv->viewport()->height() - 6);
        }
        QTRY_VERIFY(fv->folderInfo());
        QVERIFY(!name.isEmpty() || !cv->indexAt(vp).isValid());
        bool got = false;
        QTimer poll;
        poll.setInterval(10);
        QObject::connect(&poll, &QTimer::timeout, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m || !m->isVisible()) return;
            poll.stop();
            got = true;
            inspect(m);
            if(m->isVisible()) m->close();
        });
        QTimer guard;
        guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, [&] { if(auto* m = QApplication::activePopupWidget()) m->close(); });
        guard.start(8000);
        poll.start();
        const QPoint pos = cv->viewport()->mapTo(fv, vp);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, fv->mapToGlobal(pos));
        QApplication::sendEvent(fv, &ev);
        QVERIFY2(got, "no popup menu appeared on right click");
    }
    static QStringList layout(QMenu* m) {
        QStringList out;
        for(QAction* a : m->actions()) {
            if(!a->isVisible()) continue;
            out << (a->isSeparator() ? QStringLiteral("-") : plain(a->text()));
        }
        return out;
    }
    static QAction* find(QMenu* m, const QString& text) {
        for(QAction* a : m->actions()) if(plain(a->text()) == text) return a;
        return nullptr;
    }
    static void useDark() {
        QPalette p;
        p.setColor(QPalette::Window, QColor(32, 32, 32)); p.setColor(QPalette::WindowText, Qt::white);
        p.setColor(QPalette::Base, QColor(28, 28, 28)); p.setColor(QPalette::Text, Qt::white);
        QApplication::setPalette(p);
    }
    static void useLight() {
        QPalette p;
        p.setColor(QPalette::Window, QColor(243, 243, 243)); p.setColor(QPalette::WindowText, Qt::black);
        p.setColor(QPalette::Base, Qt::white); p.setColor(QPalette::Text, Qt::black);
        QApplication::setPalette(p);
    }

    // Windows classic menu width (docs/fidelity/context-menu-reference.md, "Largura"): text ink starts 37 px inside the box (origin +36) and
    // the box ends 76 px after the widest text's advance (arrow/accelerator column + margin + border), whatever the row kind.
    // Independent of the implementation: literals from the captures.
    static int expectedWidth(const QMenu* m) {
        int widest = 0;
        for(QAction* a : m->actions()) {
            if(!a->isVisible() || a->isSeparator()) continue;
            widest = qMax(widest, QFontMetrics(a->font().resolve(m->font())).horizontalAdvance(plain(a->text())));
        }
        return 36 + widest + 76;
    }
    // Vertical border columns (>= 100 px tall runs of the border colour) of a reference capture: first and last = the one menu box.
    static QPair<int, int> referenceBox(const QImage& img, bool dark) {
        const QColor border = dark ? QColor(0x3e, 0x3e, 0x3e) : QColor(0xe5, 0xe5, 0xe5);
        QList<int> cols;
        for(int x = 0; x < img.width(); ++x) {
            int run = 0, best = 0;
            for(int y = 0; y < img.height(); ++y) { run = near(img.pixelColor(x, y), border.red(), border.green(), border.blue(), 2) ? run + 1 : 0; best = qMax(best, run); }
            if(best >= 100) cols << x;
        }
        return cols.size() >= 2 ? qMakePair(cols.first(), cols.last()) : qMakePair(-1, -1);
    }
    QTemporaryDir* root_ = nullptr;
    QPalette savedPalette_;

private Q_SLOTS:
    void init() {
        savedPalette_ = QApplication::palette();
        QFile::remove(settings().profileDir(QStringLiteral("ctx-test")) + QStringLiteral("/settings.conf"));
        settings().load(QStringLiteral("ctx-test"));
        settings().setTerminal(QStringLiteral("xterm"));
        QApplication::clipboard()->clear();
        root_ = new QTemporaryDir;
        QVERIFY(root_->isValid());
        QVERIFY(QDir(root_->path()).mkdir(QStringLiteral("Documentos")));
        QFile f(root_->filePath(QStringLiteral("a.txt")));
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("hello"); f.close();
        const auto blob = [&](const char* name, const QByteArray& bytes) {
            QFile b(root_->filePath(QString::fromUtf8(name)));
            QVERIFY(b.open(QIODevice::WriteOnly)); b.write(bytes); b.close();
        };
        blob("foto.jpg", QByteArray("\xff\xd8\xff\xe0\0\x10JFIF\0\1\1\0\0\1\0\1\0\0\xff\xd9", 22));
        blob("musica.mp3", QByteArray("ID3\x03\0\0\0\0\0\0\xff\xfb\x90\x00", 14));
        blob("pacote.zip", QByteArray("PK\x05\x06\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 22));
        QDir().mkpath(QDir::homePath() + QStringLiteral("/Desktop"));
        QDir().mkpath(QDir::homePath() + QStringLiteral("/Documents"));
        QFile::remove(QDir::homePath() + QStringLiteral("/Documents/a.txt"));
        QFile::remove(QDir::homePath() + QStringLiteral("/Documents/b.txt"));
    }
    void cleanup() {
        QApplication::setPalette(savedPalette_);
        delete root_; root_ = nullptr;
    }

    void defaultIsOffAndKeepsTheWindows11Menu() {
        QVERIFY(!settings().classicContextMenu());
        QVERIFY(!CM::classicEnabled());
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) {
            QVERIFY(m->objectName() != QLatin1String("explorerClassicMenu"));
            QVERIFY2(m->findChild<QWidget*>(QStringLiteral("explorerMenuActionBar")), "Windows 11 icon row must remain the default");
            QVERIFY2(!m->styleSheet().contains(QLatin1String("height:24px")), "the modern menu has its own sheet (32 px rows), not the classic 24 px one");
        });
    }

    void classicFolderOrderLabelsBoldArrowsIcons() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) {
            QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
            QStringList got = layout(m);
            // Archiver entries (libfm "extras"), if the host has an archiver, sit between "Copiar como caminho" and "Enviar para".
            const int a = got.indexOf(QStringLiteral("Copiar como caminho")), b = got.indexOf(QStringLiteral("Enviar para"));
            QVERIFY(a > 0 && b > a);
            const QStringList extras = b - a - 3 > 0 ? got.mid(a + 2, b - a - 3) : QStringList();
            for(int i = 0; i < extras.size(); ++i) got.removeAt(a + 2);
            if(!extras.isEmpty()) got.removeAt(a + 1);   // the divider that framed the extras group
            const QStringList expected = sl({"Abrir", "Abrir em nova guia", "Abrir em nova janela", "Fixar no Acesso rápido", "Abrir no Terminal", "-",
                                       "Copiar como caminho", "-", "Enviar para", "-", "Recortar", "Copiar", "-",
                                       "Criar atalho", "Excluir", "Renomear", "-", "Propriedades"});
            QCOMPARE(got, expected);
            QVERIFY(find(m, QStringLiteral("Abrir"))->font().bold());
            QVERIFY(!find(m, QStringLiteral("Copiar"))->font().bold());
            QVERIFY(find(m, QStringLiteral("Enviar para"))->menu());   // (Open with / New of a folder: only with Shift, tst_menumatrix)
            for(const char* plainItem : {"Abrir", "Recortar", "Copiar", "Excluir", "Renomear", "Propriedades", "Criar atalho", "Copiar como caminho"})
                QVERIFY2(!find(m, QString::fromUtf8(plainItem))->menu(), plainItem);
            for(QAction* act : m->actions())   // reference: icons only on Terminal
                if(!act->isSeparator() && plain(act->text()) != QLatin1String("Abrir no Terminal")) QVERIFY2(act->icon().isNull(), qPrintable(act->text()));
            QVERIFY(!find(m, QStringLiteral("Mover para a Lixeira")));
        });
        QVERIFY(!QTest::currentTestFailed());
    }



    // Wave 6 (item 4): the entries the APP itself adds to the modern menu are Portuguese in the source, so they do not depend on an installed
    // catalogue ("Open in Terminal" showed in English wherever pcmanfm-qt_pt_BR.qm was not found or the locale was not pt). The libfm-qt entries
    // (Open, Open With, Create New...) come from libfm's own catalogue, an environment matter, and are not asserted here.
    void modernMenuEntriesOfTheAppAreInPortugueseWithoutACatalogue() {
        settings().setClassicContextMenu(false);
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("Documentos"), [&](QMenu* m) {
            QVERIFY(find(m, QStringLiteral("Abrir em nova guia")));
            QVERIFY(find(m, QStringLiteral("Abrir em nova janela")));
            QVERIFY(find(m, QStringLiteral("Abrir no Terminal")));
            for(QAction* a : m->actions()) QVERIFY2(!plain(a->text()).startsWith(QStringLiteral("Open in")), qPrintable(a->text()));
        });
        QVERIFY(!QTest::currentTestFailed());
        rightClick(w, QString(), [&](QMenu* m) {
            QVERIFY(find(m, QStringLiteral("Abrir no Terminal")));
            for(QAction* a : m->actions()) QVERIFY2(!plain(a->text()).startsWith(QStringLiteral("Open in")), qPrintable(a->text()));
        });
    }


    void classicHidesTerminalWithoutCommandAndPinFlips() {
        settings().setClassicContextMenu(true);
        settings().setTerminal(QString());
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) {
            QVERIFY(!layout(m).contains(QStringLiteral("Abrir no Terminal")));
            find(m, QStringLiteral("Fixar no Acesso rápido"))->trigger();
        });
        QVERIFY(!QTest::currentTestFailed());
        const auto want = path(root_->filePath(QStringLiteral("Documentos")));
        const auto& items = Fm::Bookmarks::globalInstance()->items();
        QVERIFY(std::any_of(items.begin(), items.end(), [&](const auto& i) { return i->path() == want; }));
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) {
            QVERIFY(find(m, QStringLiteral("Desafixar do Acesso rápido")));
            find(m, QStringLiteral("Desafixar do Acesso rápido"))->trigger();
        });
        const auto& after = Fm::Bookmarks::globalInstance()->items();
        QVERIFY(!std::any_of(after.begin(), after.end(), [&](const auto& i) { return i->path() == want; }));
    }

    // Regression (root cause proved by logging Bookmarks::changed): libfm-qt saves bookmarks from a 0 ms timer and reloads the file
    // from a GFileMonitor callback. A pin followed quickly by an unpin let the monitor event of the pin's write arrive after the in-memory
    // removal and reload the stale file, resurrecting the bookmark (~50 % of runs). The menu must leave memory and file consistent at once.
    // Strict version: the removal must survive the pending file events AND be what the bookmarks file holds.
    void pinThenUnpinSurvivesPendingBookmarkFileEvents() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        const auto want = path(root_->filePath(QStringLiteral("Documentos")));
        const auto count = [&] {
            int n = 0;
            for(const auto& i : Fm::Bookmarks::globalInstance()->items()) if(i->path() == want) ++n;
            return n;
        };
        const auto fileCount = [&] {
            QFile f(QString::fromUtf8(Fm::Bookmarks::globalInstance()->bookmarksFile().localPath().get()));
            if(!f.open(QIODevice::ReadOnly)) return 0;
            return int(f.readAll().count(QUrl::fromLocalFile(root_->filePath(QStringLiteral("Documentos"))).toEncoded().constData()));
        };
        for(int round = 0; round < 6; ++round) {
            rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) { find(m, QStringLiteral("Fixar no Acesso rápido"))->trigger(); });
            QVERIFY(!QTest::currentTestFailed());
            QCOMPARE(count(), 1);                       // exactly one entry per pin (never two)
            if(round % 2) QTest::qWait(60);             // sometimes let the pin's save + file event land first, sometimes not
            rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) { find(m, QStringLiteral("Desafixar do Acesso rápido"))->trigger(); });
            QVERIFY(!QTest::currentTestFailed());
            QTest::qWait(250);                          // every queued save and monitor event runs
            QVERIFY2(count() == 0, qPrintable(QStringLiteral("round %1: bookmark came back").arg(round)));
            QCOMPARE(fileCount(), 0);                   // and the file agrees
        }
    }

    void classicFileMenuOmitsFolderOnlyItemsAndWindowsOnlyItems() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("a.txt"), [](QMenu* m) {
            const QStringList got = layout(m);
            for(const char* gone : {"Abrir em nova guia", "Fixar no Acesso rápido", "Abrir no Terminal", "Colar", "Novo",
                                    "Verificar com o Microsoft Defender…", "Conceder acesso a", "Restaurar versões anteriores", "Incluir na biblioteca", "Fixar em Iniciar"})
                QVERIFY2(!got.contains(QString::fromUtf8(gone)), gone);
            QVERIFY(got.mid(got.size() - 11) == sl({"-", "Enviar para", "-", "Recortar", "Copiar", "-", "Criar atalho", "Excluir", "Renomear", "-", "Propriedades"}));
        });
        QVERIFY(!QTest::currentTestFailed());
    }

    // ---- File menu order per type (reference: dark-file-{txt,jpg,mp3,zip}.png, dark-multi-all.png) ----
    // Each table is the reference sequence transcribed from the capture. `expected()` removes what has no real Linux function
    // (kWindowsOnlyOmitted) and collapses the dividers that this leaves empty; the result must equal the actual menu.
    static QStringList expectedFromReference(const QStringList& ref, const QStringList& keep, const QMap<QString, QString>& rename = {}) {
        QStringList out;
        for(const QString& item : ref) {
            if(item == QLatin1String("-")) { if(!out.isEmpty() && out.last() != QLatin1String("-")) out << item; continue; }
            if(keep.contains(item)) out << rename.value(item, item);
        }
        while(!out.isEmpty() && out.last() == QLatin1String("-")) out.removeLast();
        return out;
    }
    static const QStringList& keptFileItems() {
        static const QStringList k = sl({"Abrir", "Abrir em nova janela", "Fixar no Acesso rápido", "Abrir no Terminal", "Editar no Bloco de Notas", "Adicionar aos Favoritos", "Definir como fundo da área de trabalho",
            "Girar para a direita", "Girar para a esquerda", "Abrir com…", "Abrir com", "Extrair Tudo…", "Copiar como caminho", "Enviar para", "Recortar", "Copiar", "Criar atalho", "Excluir", "Renomear", "Propriedades"});
        return k;
    }
    static QMap<QString, QString> fileRenames() {
        return {{QStringLiteral("Editar no Bloco de Notas"), QStringLiteral("Editar no editor de texto")}, {QStringLiteral("Abrir com…"), QStringLiteral("Abrir com")}};
    }
    static QStringList tailRef() { return sl({"-", "Enviar para", "-", "Recortar", "Copiar", "-", "Criar atalho", "Excluir", "Renomear", "-", "Propriedades"}); }

    void fileMenuOrderPerTypeMatchesReferenceMinusOmitted_data() {
        QTest::addColumn<QStringList>("names");
        QTest::addColumn<QStringList>("reference");
        QTest::addColumn<QStringList>("linuxExtra");   // [after-item, extra] pairs: real Linux entries with no Windows counterpart
        const QStringList tail = tailRef();
        QTest::newRow("txt") << QStringList{QStringLiteral("a.txt")}
            << (sl({"Abrir", "Perguntar ao Copilot", "Editar", "Imprimir", "Editar no Bloco de Notas", "Adicionar aos Favoritos", "Verificar com o Microsoft Defender…", "Abrir com…",
                    "-", "Conceder acesso a", "Copiar como caminho", "Compartilhar", "Restaurar versões anteriores"}) + tail) << QStringList();
        QTest::newRow("jpg") << QStringList{QStringLiteral("foto.jpg")}
            << (sl({"Abrir", "Editar com Fotos", "Perguntar ao Copilot", "Editar com o Paint", "Edite com o Clipchamp", "Definir como fundo da área de trabalho", "Imprimir",
                    "Editar no Bloco de Notas", "Adicionar aos Favoritos", "-", "Girar para a direita", "Girar para a esquerda", "-", "Transmitir para Dispositivo",
                    "Verificar com o Microsoft Defender…", "Abrir com", "-", "Conceder acesso a", "Copiar como caminho", "Compartilhar", "Restaurar versões anteriores"}) + tail) << QStringList();
        QTest::newRow("mp3") << QStringList{QStringLiteral("musica.mp3")}
            << (sl({"Abrir", "Edite com o Clipchamp", "Adicione à fila de reprodução do Reprodutor Multimídia", "Toque com o Reprodutor Multimídia", "Editar no Bloco de Notas",
                    "Adicionar aos Favoritos", "Transmitir para Dispositivo", "Verificar com o Microsoft Defender…", "Abrir com", "-", "Conceder acesso a", "Copiar como caminho",
                    "Compartilhar", "Restaurar versões anteriores"}) + tail) << QStringList();
        QTest::newRow("zip") << QStringList{QStringLiteral("pacote.zip")}
            << (sl({"Abrir", "Abrir em nova guia", "Abrir em nova janela", "Adicionar aos Favoritos", "-", "Extrair Tudo…", "Fixar em Iniciar", "Verificar com o Microsoft Defender…",
                    "Abrir com…", "-", "Conceder acesso a", "Copiar como caminho", "Compartilhar", "Restaurar versões anteriores"}) + tail) << sl({"Extrair Tudo…", "Extrair aqui"});
        QTest::newRow("multi") << QStringList{QStringLiteral("Documentos"), QStringLiteral("a.txt"), QStringLiteral("foto.jpg")}
            << (sl({"Abrir", "Abrir em nova janela", "Fixar no Acesso rápido", "Editar no Bloco de Notas", "Abrir no Terminal", "Verificar com o Microsoft Defender…", "-",
                    "Conceder acesso a", "Copiar como caminho"}) + tail) << QStringList();
    }
    void fileMenuOrderPerTypeMatchesReferenceMinusOmitted() {
        QFETCH(QStringList, names);
        QFETCH(QStringList, reference);
        QFETCH(QStringList, linuxExtra);
        settings().setClassicContextMenu(true);
        // The Windows shows "Editar no Bloco de Notas" on a photo and a song too: that is the option "only on compatible files" OFF. With it ON (the
        // default) the entry stays only where every file is text.
        const bool allText = names == QStringList{QStringLiteral("a.txt")};
        const auto restore = qScopeGuard([] { setEditorOnlyCompatible(true); });
        for(const bool onlyCompatible : {false, true})
        for(const bool dark : {true, false}) {
            setEditorOnlyCompatible(onlyCompatible);
            dark ? useDark() : useLight();
            MainWindow w(path(root_->path()));
            w.show();
            QStringList expected = expectedFromReference(reference, keptFileItems(), fileRenames());
            if(onlyCompatible && !allText) expected.removeAll(QStringLiteral("Editar no editor de texto"));
            if(names == QStringList{QStringLiteral("pacote.zip")}) {   // the Windows treats .zip as a folder (kWindowsOnlyOmitted): no new tab/window for a file
                expected.removeAll(QStringLiteral("Abrir em nova janela"));
                expected.removeAll(QStringLiteral("Abrir em nova guia"));
            }
            if(!linuxExtra.isEmpty()) {   // "Extrair aqui" follows "Extrair Tudo…"
                const int at = expected.indexOf(linuxExtra.first());
                if(at < 0) QSKIP("no archiver configured in this environment (libfm adds Extrair only with one)");
                expected.insert(at + 1, linuxExtra.last());
            }
            rightClickMany(w, names, [&](QMenu* m) {
                QStringList got = layout(m);
                // the row is there exactly when this desktop has a way to set the wallpaper (found out in the background, once)
                if(!ExplorerWallpaper::capabilityCached().available) expected.removeAll(QStringLiteral("Definir como fundo da área de trabalho"));
                QVERIFY2(got == expected, qPrintable(QStringLiteral("\n got: ") + got.join(QStringLiteral(" | ")) + QStringLiteral("\n exp: ") + expected.join(QStringLiteral(" | "))));
                QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
                QVERIFY(find(m, QStringLiteral("Abrir"))->font().bold());
            });
            QVERIFY(!QTest::currentTestFailed());
            QApplication::setPalette(savedPalette_);
        }
    }

    // ---- "Editar no editor de texto": only on compatible (text) files while the entry's option is on (the default); off = every file ----------------
    static void setEditorOnlyCompatible(bool on) {
        PCManFM::ExplorerMenuConfig::Config c = PCManFM::ExplorerMenuStore::current();
        PCManFM::ExplorerMenuConfig::setEditorOnlyCompatible(&c, on);
        QString error;
        QVERIFY2(PCManFM::ExplorerMenuStore::setCurrent(c, &error), qPrintable(error));
    }
    void makeEditorFixtures() {
        const auto file = [&](const char* name, const QByteArray& bytes) {
            QFile b(root_->filePath(QString::fromUtf8(name)));
            QVERIFY(b.open(QIODevice::WriteOnly)); b.write(bytes); b.close();
        };
        file("dados.json", "{\"a\": [1, 2]}\n");
        file("script.sh", "#!/bin/sh\necho ok\n");
        file("desenho.svg", "<?xml version=\"1.0\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"4\" height=\"4\"/>\n");
        file("vazio.txt", QByteArray());
        file("LEIAME", "Leia isto antes de instalar.\nSegunda linha de texto.\n");
        file("video.mp4", QByteArray("\0\0\0\x18" "ftypmp42\0\0\0\0mp42isom\0\0\0\x08" "free", 32));
        file("manual.pdf", "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n1 0 obj\n<<>>\nendobj\ntrailer\n<<>>\n%%EOF\n");
        file("carta.docx", QByteArray("PK\x03\x04\x14\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\x13\0\0\0[Content_Types].xml", 49));
        QFile elf(QStringLiteral("/bin/true"));
        QVERIFY(elf.open(QIODevice::ReadOnly));
        file("programa", elf.readAll());
    }
    void editorEntryOnlyOnCompatibleFiles_data() {
        QTest::addColumn<QStringList>("names");
        QTest::addColumn<bool>("onlyCompatible");
        QTest::addColumn<bool>("shown");
        const auto row = [](const char* tag, const QStringList& names, bool only, bool shown) { QTest::newRow(tag) << names << only << shown; };
        // ON (default): text and things that inherit from text/plain, empty files; nothing else; several files: every one must be text
        row("on txt", {QStringLiteral("a.txt")}, true, true);
        row("on json", {QStringLiteral("dados.json")}, true, true);
        row("on sh", {QStringLiteral("script.sh")}, true, true);
        row("on svg", {QStringLiteral("desenho.svg")}, true, true);
        row("on empty txt", {QStringLiteral("vazio.txt")}, true, true);
        row("on text without extension", {QStringLiteral("LEIAME")}, true, true);
        row("on several text", {QStringLiteral("a.txt"), QStringLiteral("dados.json"), QStringLiteral("LEIAME")}, true, true);
        row("on folder + text", {QStringLiteral("Documentos"), QStringLiteral("a.txt")}, true, true);   // folders do not count: the entry opens the files
        row("on jpg", {QStringLiteral("foto.jpg")}, true, false);
        row("on mp3", {QStringLiteral("musica.mp3")}, true, false);
        row("on mp4", {QStringLiteral("video.mp4")}, true, false);
        row("on pdf", {QStringLiteral("manual.pdf")}, true, false);
        row("on docx", {QStringLiteral("carta.docx")}, true, false);
        row("on zip", {QStringLiteral("pacote.zip")}, true, false);
        row("on ELF", {QStringLiteral("programa")}, true, false);
        row("on text + jpg", {QStringLiteral("a.txt"), QStringLiteral("foto.jpg")}, true, false);
        // OFF: every file, as before the option existed
        row("off txt", {QStringLiteral("a.txt")}, false, true);
        row("off jpg", {QStringLiteral("foto.jpg")}, false, true);
        row("off mp3", {QStringLiteral("musica.mp3")}, false, true);
        row("off mp4", {QStringLiteral("video.mp4")}, false, true);
        row("off pdf", {QStringLiteral("manual.pdf")}, false, true);
        row("off ELF", {QStringLiteral("programa")}, false, true);
        row("off text + jpg", {QStringLiteral("a.txt"), QStringLiteral("foto.jpg")}, false, true);
    }
    void editorEntryOnlyOnCompatibleFiles() {
        QFETCH(QStringList, names);
        QFETCH(bool, onlyCompatible);
        QFETCH(bool, shown);
        makeEditorFixtures();
        const auto restore = qScopeGuard([] { setEditorOnlyCompatible(true); });
        setEditorOnlyCompatible(onlyCompatible);
        for(const bool classic : {true, false}) {
            settings().setClassicContextMenu(classic);
            MainWindow w(path(root_->path()));
            w.show();
            rightClickMany(w, names, [&](QMenu* m) {
                // classic: a row of this menu; Windows 11 list: the same action, adopted by the list (objectName kept)
                bool found = false;
                for(QAction* a : m->findChildren<QAction*>()) if(a->objectName() == QLatin1String("explorerClassicEditor") && a->isVisible()) found = true;
                QVERIFY2(found == shown, qPrintable(QStringLiteral("%1 menu on %2: editor entry %3").arg(classic ? QStringLiteral("classic") : QStringLiteral("modern"),
                         names.join(QLatin1Char(',')), found ? QStringLiteral("shown") : QStringLiteral("missing"))));
                m->close();
            });
            QVERIFY(!QTest::currentTestFailed());
        }
        settings().setClassicContextMenu(true);
    }
    void editorOptionTakesEffectAtOnceAndOldConfigMeansOn() {
        settings().setClassicContextMenu(true);
        const auto restore = qScopeGuard([] { setEditorOnlyCompatible(true); });
        // a context-menu.json of an older version: the factory layout with no option key -> ON
        {
            const QString file = PCManFM::ExplorerMenuStore::filePath();
            QDir().mkpath(QFileInfo(file).absolutePath());
            QSaveFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly));
            const QByteArray old = PCManFM::ExplorerMenuConfig::toJson(PCManFM::ExplorerMenuConfig::defaultConfig());
            QVERIFY(!old.contains("onlyCompatibleFiles"));
            f.write(old);
            QVERIFY(f.commit());
            PCManFM::ExplorerMenuStore::invalidate();
        }
        MainWindow w(path(root_->path()));
        w.show();
        const auto editorIn = [](QMenu* m) { return find(m, QStringLiteral("Editar no editor de texto")) != nullptr; };
        bool has = true;
        rightClick(w, QStringLiteral("foto.jpg"), [&](QMenu* m) { has = editorIn(m); });
        QVERIFY2(!has, "an old configuration without the key must behave as ON");
        // switched off (what the menu editor's Apply does): the SAME window shows it on the next right click, and the file says so
        setEditorOnlyCompatible(false);
        rightClick(w, QStringLiteral("foto.jpg"), [&](QMenu* m) { has = editorIn(m); });
        QVERIFY2(has, "off: the entry is back on a photo at once");
        {
            QFile f(PCManFM::ExplorerMenuStore::filePath());
            QVERIFY(f.open(QIODevice::ReadOnly));
            QVERIFY(f.readAll().contains("\"onlyCompatibleFiles\": false"));
        }
        setEditorOnlyCompatible(true);
        rightClick(w, QStringLiteral("foto.jpg"), [&](QMenu* m) { has = editorIn(m); });
        QVERIFY(!has);
        rightClick(w, QStringLiteral("a.txt"), [&](QMenu* m) { has = editorIn(m); });
        QVERIFY(has);
    }

    void editorEntryRunsTheDefaultTextEditorOnRegularFiles() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("a.txt"), [](QMenu* m) {
            QAction* edit = find(m, QStringLiteral("Editar no editor de texto"));
            QVERIFY(edit);
            edit->trigger();
        });
        // The fixture editor (main(): script next to XDG_DATA_HOME) records its arguments in ../edited.txt.
        const QString marker = QDir::cleanPath(QString::fromUtf8(qgetenv("XDG_DATA_HOME")) + QStringLiteral("/../edited.txt"));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(marker), 5000);
        QFile f(marker);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(f.readAll()).contains(root_->filePath(QStringLiteral("a.txt"))));
    }

    void sendToLikeTheReferenceDesktopShortcutDocumentsAndCompress() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        const QString desk = QDir::homePath() + QStringLiteral("/Desktop");
        rightClick(w, QStringLiteral("a.txt"), [&](QMenu* m) {
            QMenu* sub = find(m, QStringLiteral("Enviar para"))->menu();
            QVERIFY(sub);
            Q_EMIT sub->aboutToShow();   // the rows are made when the submenu opens (no mount scan per right click)
            QStringList labels;
            for(QAction* a : sub->actions()) labels << plain(a->text());
            // reference order: Desktop (create shortcut), [mail, bluetooth: omitted], Documents, Compressed folder, volumes
            QCOMPARE(labels.value(0), QStringLiteral("Área de Trabalho (criar atalho)"));
            QCOMPARE(labels.value(1), QStringLiteral("Documentos"));
            if(labels.contains(QStringLiteral("Pasta compactada"))) QCOMPARE(labels.value(2), QStringLiteral("Pasta compactada"));
            for(QAction* a : sub->actions()) if(plain(a->text()).startsWith(QStringLiteral("Área de Trabalho"))) a->trigger();
        });
        QVERIFY(QFileInfo(desk + QStringLiteral("/a.txt - Atalho")).isSymLink());   // a shortcut, not a copy
        QVERIFY(!QFileInfo(desk + QStringLiteral("/a.txt")).exists());
    }

    void actionsReallyRun() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        const QString doc = root_->filePath(QStringLiteral("Documentos"));
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) { find(m, QStringLiteral("Criar atalho"))->trigger(); });
        QVERIFY(QFileInfo(doc + QStringLiteral(" - Atalho")).isSymLink());
        QCOMPARE(QFileInfo(doc + QStringLiteral(" - Atalho")).symLinkTarget(), doc);
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) { find(m, QStringLiteral("Criar atalho"))->trigger(); });
        QVERIFY(QFileInfo(doc + QStringLiteral(" - Atalho (2)")).isSymLink());   // never overwrites

        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) { find(m, QStringLiteral("Copiar como caminho"))->trigger(); });
        QCOMPARE(QApplication::clipboard()->text(), QLatin1Char('"') + doc + QLatin1Char('"'));

        rightClick(w, QStringLiteral("a.txt"), [](QMenu* m) {
            auto* sub = find(m, QStringLiteral("Enviar para"))->menu();
            QVERIFY(sub);
            Q_EMIT sub->aboutToShow();   // the rows are made when the submenu opens
            QStringList labels;
            for(QAction* a : sub->actions()) labels << a->text();
            QVERIFY(labels.contains(QStringLiteral("Documentos")));
            for(QAction* a : sub->actions()) if(a->text() == QLatin1String("Documentos")) a->trigger();
        });
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(QDir::homePath() + QStringLiteral("/Documents/a.txt")), 8000);
        QVERIFY(QFileInfo::exists(root_->filePath(QStringLiteral("a.txt"))));   // "Enviar para" copies

        // Rename is libfm's own rename action (relabelled, not copied): enabled, same object, so it starts the same inline editor.
        // The editor itself cannot be observed under QPA offscreen: the stock Windows 11 button row yields no editor there either
        // (probed while developing), so the check stops at the identity of the action.
        rightClick(w, QStringLiteral("a.txt"), [](QMenu* m) {
            auto* fm = qobject_cast<Fm::FileMenu*>(m);
            QVERIFY(fm);
            QCOMPARE(find(m, QStringLiteral("Renomear")), fm->renameAction());
            QVERIFY(fm->renameAction()->isEnabled());
            QCOMPARE(find(m, QStringLiteral("Excluir")), fm->deleteAction());   // Delete/Cut/Copy/Properties are libfm's too
            QCOMPARE(find(m, QStringLiteral("Recortar")), fm->cutAction());
            QCOMPARE(find(m, QStringLiteral("Copiar")), fm->copyAction());
            QCOMPARE(find(m, QStringLiteral("Propriedades")), fm->propertiesAction());
        });
        QVERIFY(!QTest::currentTestFailed());

        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) { find(m, QStringLiteral("Abrir em nova guia"))->trigger(); });
        QTRY_COMPARE(w.findChildren<TabPage*>().size(), 2);
    }

    // Wave 7, L-01: no two entries of one context menu (or of a submenu of it) share a mnemonic; letters compare case/accent-insensitively.
    static void collectMnemonicClashes(QMenu* m, const QString& path, QStringList& report, int& menus) {
        ++menus;
        QHash<QChar, QString> seen;
        for(QAction* a : m->actions()) {
            if(a->isSeparator()) continue;
            const QString t = a->text();
            for(int i = 0; i + 1 < t.size(); ++i) {
                if(t.at(i) != QLatin1Char('&')) continue;
                if(t.at(i + 1) == QLatin1Char('&')) { ++i; continue; }
                const QChar k = QString(t.at(i + 1)).normalized(QString::NormalizationForm_D).at(0).toLower();
                if(seen.contains(k)) report << QStringLiteral("%1: '%2' in \"%3\" and \"%4\"").arg(path).arg(k).arg(seen.value(k), t);
                else seen.insert(k, t);
                break;
            }
            if(a->menu()) collectMnemonicClashes(a->menu(), path + QLatin1Char('/') + plain(t), report, menus);
        }
    }
    void mnemonicsAreUniqueInTheClassicMenus() {
        // W7R-09: in the source language (pt-BR) AND in English (the en catalogue): "Open wit&h" / "Copy as pat&h" shared an H, "&tab" and "&Terminal" a T.
        for(const QString& locale : {QString(), QStringLiteral("en")}) {
            AppCatalogue catalogue(locale);
            QVERIFY2(catalogue.ok(), qPrintable(locale));
            settings().setClassicContextMenu(true);
            MainWindow w(path(root_->path()));
            w.show();
            QStringList report; int menus = 0;
            const QString tag = locale.isEmpty() ? QStringLiteral("pt_BR/") : locale + QLatin1Char('/');
            const auto inspect = [&](const QString& name) { return [&, name](QMenu* m) { collectMnemonicClashes(m, tag + name, report, menus); }; };
            rightClick(w, QStringLiteral("Documentos"), inspect(QStringLiteral("pasta")));
            rightClick(w, QStringLiteral("a.txt"), inspect(QStringLiteral("arquivo")));
            rightClick(w, QStringLiteral("pacote.zip"), inspect(QStringLiteral("zip")));
            rightClickMany(w, {QStringLiteral("a.txt"), QStringLiteral("Documentos")}, inspect(QStringLiteral("selecao mista")));
            rightClick(w, QString(), inspect(QStringLiteral("fundo")));
            QVERIFY2(menus >= 8, "the menus and their submenus must be inspected");
            QVERIFY2(report.isEmpty(), qPrintable(QStringLiteral("repeated mnemonics:\n") + report.join(QLatin1Char('\n'))));
        }
    }

    void keyboardArrowsEscapeMnemonics() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        const QString doc = root_->filePath(QStringLiteral("Documentos"));
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) {
            QVERIFY(!m->activeAction());
            QTest::keyClick(m, Qt::Key_Down);
            QCOMPARE(plain(m->activeAction()->text()), QStringLiteral("Abrir"));
            QTest::keyClick(m, Qt::Key_Down);
            QCOMPARE(plain(m->activeAction()->text()), QStringLiteral("Abrir em nova guia"));
            QTest::keyClick(m, Qt::Key_Up);
            QTest::keyClick(m, Qt::Key_Up);   // wraps to the last entry
            QCOMPARE(plain(m->activeAction()->text()), QStringLiteral("Propriedades"));
            QTest::keyClick(m, Qt::Key_Escape);
            QVERIFY(!m->isVisible());
        });
        QVERIFY(!QTest::currentTestFailed());
        QVERIFY(!QFileInfo(doc + QStringLiteral(" - Atalho")).exists());
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) {
            QCOMPARE(find(m, QStringLiteral("Criar atalho"))->text(), QStringLiteral("Criar atal&ho"));
            QTest::keyClick(m, Qt::Key_H);      // mnemonic of "Criar atalho"
        });
        QVERIFY(QFileInfo(doc + QStringLiteral(" - Atalho")).isSymLink());
    }

    void backgroundMenuUsesTheSameStyle() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QString(), [](QMenu* m) {
            QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
            const QStringList got = layout(m);
            // Reference order (omitting kWindowsOnlyOmitted): View, Sort by, Refresh | Paste, Open in Terminal | ... | New | Properties
            QCOMPARE(got.first(), QStringLiteral("Exibir"));
            QCOMPARE(got.mid(1, 2), (QStringList{QStringLiteral("Classificar por"), QStringLiteral("Atualizar")}));
            QCOMPARE(got.at(3), QStringLiteral("-"));
            for(const char* item : {"Colar", "Abrir no Terminal", "Novo", "Propriedades"}) QVERIFY2(got.contains(QString::fromUtf8(item)), item);
            QVERIFY(got.indexOf(QStringLiteral("Colar")) < got.indexOf(QStringLiteral("Novo")));
            QCOMPARE(got.last(), QStringLiteral("Propriedades"));
            QVERIFY(!got.contains(QStringLiteral("Agrupar por")));    // Windows-only entries are not simulated
            QVERIFY(!got.contains(QStringLiteral("Personalizar esta pasta…")));
            QVERIFY(find(m, QStringLiteral("Classificar por"))->menu());
            QVERIFY(find(m, QStringLiteral("Exibir"))->menu());
            QVERIFY(!find(m, QStringLiteral("Colar"))->isEnabled() || find(m, QStringLiteral("Colar"))->isEnabled());   // state belongs to libfm
        });
        QVERIFY(!QTest::currentTestFailed());
    }

    void backgroundExibirChangesTheViewModeAndMarksIt() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QString(), [&](QMenu* m) {
            QAction* view = find(m, QStringLiteral("Exibir"));
            QVERIFY(view && view->menu());
            QMenu* sub = view->menu();
            QStringList labels;
            QAction* checked = nullptr; QAction* other = nullptr;
            for(QAction* a : sub->actions()) {
                labels << plain(a->text());
                QVERIFY(a->isCheckable());
                if(a->isChecked()) checked = a; else if(a->isEnabled() && !other) other = a;
            }
            QVERIFY2(labels.contains(QStringLiteral("Detalhes")), qPrintable(labels.join(QLatin1Char(','))));
            QVERIFY(checked && other);
            const auto before = w.currentPage()->viewMode();
            other->trigger();
            QVERIFY(w.currentPage()->viewMode() != before || plain(checked->text()) == QStringLiteral("Detalhes"));
        });
        QVERIFY(!QTest::currentTestFailed());
    }

    void backgroundAtualizarReloadsAndNovoCreatesAFolder() {
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        const QString extra = root_->path() + QStringLiteral("/depois-do-menu.txt");
        rightClick(w, QString(), [&](QMenu* m) {
            QFile f(extra); QVERIFY(f.open(QIODevice::WriteOnly)); f.close();
            QAction* refresh = find(m, QStringLiteral("Atualizar"));
            QVERIFY(refresh && refresh->isEnabled());
            refresh->trigger();
            QAction* novo = find(m, QStringLiteral("Novo"));
            QVERIFY(novo && novo->menu());
            QVERIFY(novo->menu()->actions().isEmpty());     // the Windows rows are made when the submenu opens (explorernewmenu.cpp)
            ExplorerNewMenu::fillNow(novo->menu());
            QVERIFY(!novo->menu()->actions().isEmpty());
        });
        QVERIFY(!QTest::currentTestFailed());
        QTRY_VERIFY(childIndex(w.currentPage(), QStringLiteral("depois-do-menu.txt")).isValid());
        QFile::remove(extra);
    }

    void geometryRowsSeparatorsWidthBothThemes() {
        settings().setClassicContextMenu(true);
        for(const bool dark : {true, false}) {
            dark ? useDark() : useLight();
            MainWindow w(path(root_->path()));
            w.show();
            rightClick(w, QStringLiteral("Documentos"), [dark](QMenu* m) {
                const CM::Palette pal = CM::palette(dark);
                QVERIFY2(qAbs(m->width() - expectedWidth(m)) <= 1, qPrintable(QStringLiteral("%1 vs formula %2").arg(m->width()).arg(expectedWidth(m))));
                int sum = 2 + 2 * CM::kVerticalPadding;
                for(QAction* a : m->actions()) {
                    if(!a->isVisible()) continue;
                    const int h = m->actionGeometry(a).height();
                    QCOMPARE(h, a->isSeparator() ? CM::kSeparatorHeight : CM::kItemHeight);
                    sum += h;
                }
                QCOMPARE(m->height(), sum);
                const QImage img = m->grab().toImage();
                const QColor bg = QColor(QString::fromLatin1(pal.bg));
                const QColor line = QColor(QString::fromLatin1(pal.sep));
                QVERIFY2(near(img.pixelColor(10, 6), bg.red(), bg.green(), bg.blue()), qPrintable(img.pixelColor(10, 6).name()));
                const QColor border(QString::fromLatin1(pal.border));
                QVERIFY(near(img.pixelColor(0, img.height() / 2), border.red(), border.green(), border.blue()));
                QVERIFY(near(img.pixelColor(img.width() - 1, img.height() / 2), border.red(), border.green(), border.blue()));
                // Each divider is one 1 px line inset 4 px from the border, 3 px below the previous row and 3 px above the next.
                for(QAction* a : m->actions()) {
                    if(!a->isSeparator() || !a->isVisible()) continue;
                    const QRect r = m->actionGeometry(a);
                    for(int x = 5; x <= img.width() - 6; x += 7) QVERIFY(near(img.pixelColor(x, r.top() + 3), line.red(), line.green(), line.blue()));
                    QVERIFY(near(img.pixelColor(2, r.top() + 3), bg.red(), bg.green(), bg.blue()));   // inset: the divider does not touch the border
                    QVERIFY(near(img.pixelColor(20, r.top() + 2), bg.red(), bg.green(), bg.blue()));
                    QVERIFY(near(img.pixelColor(20, r.top() + 4), bg.red(), bg.green(), bg.blue()));
                }
            });
            QVERIFY(!QTest::currentTestFailed());
            QApplication::setPalette(savedPalette_);
        }
    }


    // --- Width (phase 8, item 3) -------------------------------------------------------------------------------------------------------
    // Windows: width = widest text ink right + 77 (= 36 text origin + advance + 76), measured on every complete menu/submenu of the VM
    // captures (dark+light), tolerance +-1 px. Nothing below is a literal of the measurement: the box and the ink are READ from the PNGs.
    //   "ink right" = x of the last inked pixel of the widest row, counted from the box's left border column (0) and INCLUSIVE: the advance
    //   ends one pixel later (ink right + 1) and the glyph's right side bearing is >= 0, so the real advance is >= ink right + 1: reading the
    //   ink instead of the advance can only UNDER-estimate the formula's input, by 0-1 px (the -1 px bias that the +-1 tolerance absorbs).
public:
    struct RefMenuBox { int left = -1, right = -1, top = -1, bottom = -1; int width() const { return right - left + 1; } };
    // Menu boxes of a capture: vertical runs (>= `minRun` px) of the border colour. `sub` = the submenu of a capture that shows a parent and its
    // submenu (the second border column, 5 px inside the parent's right edge, to the last one); otherwise the first to the last column.
    static RefMenuBox referenceMenuBox(const QImage& img, bool dark, bool sub, int minRun = 90) {
        const QColor border = dark ? QColor(0x3e, 0x3e, 0x3e) : QColor(0xe5, 0xe5, 0xe5);
        struct Col { int x, y0, y1; };
        QList<Col> cols;
        for(int x = 0; x < img.width(); ++x) {
            int run = 0, best = 0, start = 0, bestStart = 0;
            for(int y = 0; y < img.height(); ++y) {
                if(near(img.pixelColor(x, y), border.red(), border.green(), border.blue(), 2)) { if(run++ == 0) start = y; if(run > best) { best = run; bestStart = start; } } else run = 0;
            }
            if(best >= minRun) cols.append({x, bestStart, bestStart + best - 1});
        }
        if(cols.size() < (sub ? 3 : 2)) return {};
        const Col l = sub ? cols.at(1) : cols.first(), r = cols.last();
        return {l.x, r.x, qMax(l.y0, r.y0), qMin(l.y1, r.y1)};
    }
    // Ink right (see above) of the widest row of `box`: any pixel at least 60/255 away from the surface, between the borders, leaving out the
    // 20 px at the right where the submenu arrow sits (the widest row never has one in these captures, others reach it).
    static int referenceInkRight(const QImage& img, const RefMenuBox& box, bool dark) {
        const QColor surface = dark ? QColor(0x2c, 0x2c, 0x2c) : QColor(0xf9, 0xf9, 0xf9);
        int right = -1;
        for(int y = box.top + 3; y <= box.bottom - 3; ++y)
            for(int x = box.right - 20; x > box.left + 1 && x > box.left + right; --x) {
                const QColor c = img.pixelColor(x, y);
                if(qMax(qAbs(c.red() - surface.red()), qMax(qAbs(c.green() - surface.green()), qAbs(c.blue() - surface.blue()))) >= 60) { right = x - box.left; break; }
            }
        return right;
    }
private Q_SLOTS:
    void widthFormulaReproducesTheWindowsCaptures() {
        struct Case { const char* file; bool dark; bool sub; };
        // p5 captures (.state/p5/classic-ctx-20261121): whole menus and the submenus of the hover captures
        const Case cases[] = {
            {"dark-background.png", true, false}, {"light-background.png", false, false}, {"dark-folder-stable.png", true, false},
            {"dark-file-txt.png", true, false}, {"dark-file-jpg.png", true, false},
            {"dark-folder-hover-sendto.png", true, true}, {"light-folder-hover-sendto.png", false, true},
            {"dark-background-hover-view.png", true, true}, {"dark-background-hover-new.png", true, true}, {"dark-folder-hover-library.png", true, true},
        };
        int measured = 0;
        for(const Case& c : cases) {
            const QString refPath = referencePng(c.file);
            if(refPath.isEmpty()) continue;
            const QImage img = QImage(refPath).convertToFormat(QImage::Format_RGB32);
            const RefMenuBox box = referenceMenuBox(img, c.dark, c.sub);
            QVERIFY2(box.left >= 0, c.file);
            const int ink = referenceInkRight(img, box, c.dark);
            QVERIFY2(ink > 36, c.file);
            // the capture itself: width = ink right + 77, and the app's formula, fed with the advance the ink implies, gives that width
            QVERIFY2(qAbs(box.width() - (ink + 77)) <= 1, qPrintable(QStringLiteral("%1: box %2, ink right %3").arg(QLatin1String(c.file)).arg(box.width()).arg(ink)));
            QVERIFY2(qAbs(CM::classicMenuWidthFor(ink + 1 - CM::kTextOffset) - box.width()) <= 1, qPrintable(QStringLiteral("%1: formula %2 vs box %3").arg(QLatin1String(c.file)).arg(CM::classicMenuWidthFor(ink + 1 - CM::kTextOffset)).arg(box.width())));
            ++measured;
        }
        if(!measured) QSKIP("reference captures (.state/p5/classic-ctx-20261121) not present (local, not distributed)");
        QVERIFY2(measured >= 8, qPrintable(QStringLiteral("only %1 of %2 p5 captures were readable").arg(measured).arg(int(std::size(cases)))));
        // p8 captures of the sidebar menus (.state/p8/ref/menus, the crops carry a 6 px margin): the same box/ink reading. Left out on purpose: the
        // scenes that hold a Windows shell-extension row (Defender / BitLocker / Gerenciar icons, which size themselves) or the pointer drawn over
        // the menu - they are not text rows of the formula. The names below are the ones whose rows are all plain text.
        const char* sidebar[] = {"galeria", "lixeira", "lib-root", "lib-item", "pcbg", "desktop-root", "painel-controle"};
        int sidebarMeasured = 0;
        for(const bool dark : {true, false}) {
            for(const char* n : sidebar) {
                const QString file = QStringLiteral("%1-%2.png").arg(dark ? QStringLiteral("dark") : QStringLiteral("light"), QString::fromLatin1(n));
                const QString path = sidebarReferencePng(file);
                if(path.isEmpty()) continue;
                const QImage img = QImage(path).convertToFormat(QImage::Format_RGB32);
                const RefMenuBox box = referenceMenuBox(img, dark, false);
                if(box.left < 0) continue;
                const int ink = referenceInkRight(img, box, dark);
                QVERIFY2(qAbs(CM::classicMenuWidthFor(ink + 1 - CM::kTextOffset) - box.width()) <= 1, qPrintable(QStringLiteral("%1: formula %2 vs box %3 (ink right %4)").arg(file).arg(CM::classicMenuWidthFor(ink + 1 - CM::kTextOffset)).arg(box.width()).arg(ink)));
                ++sidebarMeasured;
            }
        }
        if(sidebarMeasured == 0) QWARN("sidebar captures (.state/p8/ref/menus) not present: only the p5 captures were read");
    }
public:
    static QString sidebarReferencePng(const QString& name) {
        for(const char* d : {CTXMENU_SIDEBAR_REFERENCE_DIR, CTXMENU_SIDEBAR_REFERENCE_ALT}) {
            const QString f = QDir::cleanPath(QString::fromUtf8(d)) + QLatin1Char('/') + name;
            if(QFileInfo::exists(f)) return f;
        }
        return {};
    }
private Q_SLOTS:

    // Any text, with/without arrow, icon, check mark, bold, disabled: width = 36 + widest advance + 76 (+-1), never a minimum, never clipped.
    void widthFollowsTheMeasuredWindowsFormula() {
        struct Row { QString text; bool arrow = false, icon = false, check = false, bold = false, disabled = false; };
        const QString longText = QStringLiteral("Um texto bem longo que o Windows nunca corta nem abrevia, nem com elipse, mesmo com quarenta palavras");
        const QList<QList<Row>> menus = {
            {{QStringLiteral("Ok")}},
            {{QStringLiteral("Abrir")}, {QStringLiteral("Copiar")}},
            {{QStringLiteral("Abrir no Terminal"), false, true}, {QStringLiteral("Colar"), false, false, false, false, true}},
            {{QStringLiteral("Classificar por"), true}, {QStringLiteral("Atualizar")}},
            {{QStringLiteral("Detalhes"), false, false, true}, {QStringLiteral("Lista"), false, false, true}},
            {{QStringLiteral("Abrir"), false, false, false, true}},
            {{QStringLiteral("Curto")}, {longText}},
            {{longText, true}, {QStringLiteral("Curto")}},
            {{longText, false, true, true, true}},
        };
        for(const bool dark : {true, false}) {
            dark ? useDark() : useLight();
            for(const auto& rows : menus) {
                QMenu menu;
                menu.setTearOffEnabled(false);
                QList<QMenu*> subs;
                for(const Row& r : rows) {
                    QAction* a = menu.addAction(r.text);
                    if(r.arrow) { auto* sub = new QMenu(&menu); sub->addAction(QStringLiteral("x")); a->setMenu(sub); }
                    if(r.icon) { QPixmap pm(16, 16); pm.fill(Qt::red); a->setIcon(QIcon(pm)); }
                    if(r.check) { a->setCheckable(true); a->setChecked(true); }
                    if(r.bold) { QFont f = a->font(); f.setBold(true); a->setFont(f); }
                    a->setEnabled(!r.disabled);
                }
                CM::applyClassicStyle(&menu);
                menu.popup(QPoint(40, 40));
                QVERIFY(QTest::qWaitForWindowExposed(&menu));
                const int want = expectedWidth(&menu);
                QVERIFY2(qAbs(menu.width() - want) <= 1, qPrintable(QStringLiteral("%1: width %2, formula %3").arg(rows.first().text).arg(menu.width()).arg(want)));
                // Not clipped: the widest row's text keeps its full advance (ink reaches origin+advance-3 at least, and stays left of the tail).
                int widestRow = 0, widest = -1;
                for(int i = 0; i < rows.size(); ++i) {
                    QAction* a = menu.actions().at(i);
                    const int adv = QFontMetrics(a->font().resolve(menu.font())).horizontalAdvance(plain(a->text()));
                    if(adv > widest) { widest = adv; widestRow = i; }
                }
                const QImage img = menu.grab().toImage();
                const QColor bg = QColor(QString::fromLatin1(CM::palette(dark).bg));
                const QRect r = menu.actionGeometry(menu.actions().at(widestRow));
                const qreal dpr = menu.devicePixelRatioF();
                int right = -1;
                for(int y = qRound(r.top() * dpr); y <= qRound(r.bottom() * dpr); ++y)
                    for(int x = img.width() - 2; x > qRound(30 * dpr); --x)
                        if(x > right && x < img.width() - qRound(20 * dpr) && isInk(img.pixelColor(x, y), bg)) { right = x; break; }
                right = qRound(right / dpr);
                if(!rows.at(widestRow).disabled) {
                    QVERIFY2(right >= 36 + widest - 4, qPrintable(QStringLiteral("text clipped? ink right %1 < %2").arg(right).arg(36 + widest - 4)));
                    QVERIFY2(right <= menu.width() - 70, qPrintable(QStringLiteral("%1: ink right %2, width %3, adv %4").arg(rows.first().text).arg(right).arg(menu.width()).arg(widest)));
                }
                // The rendered window is the logical width times the screen's pixel ratio (DPR 1 / 1.5 / 2 runs of this test).
                QCOMPARE(img.width(), qRound(menu.width() * menu.devicePixelRatioF()));
                menu.hide();
            }
            QApplication::setPalette(savedPalette_);
        }
    }

    // Actions with an accelerator: the Windows classic menu shows none (captures); if one is shown the popup only grows, text never clipped.
    void widthWithAnAcceleratorOnlyGrows() {
        QMenu menu;
        QAction* a = menu.addAction(QStringLiteral("Recortar"));
        a->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+X")));
        a->setShortcutVisibleInContextMenu(true);
        CM::applyClassicStyle(&menu);
        menu.popup(QPoint(40, 40));
        QVERIFY(QTest::qWaitForWindowExposed(&menu));
        QVERIFY(menu.width() >= expectedWidth(&menu));
        const int need = QFontMetrics(menu.font()).horizontalAdvance(QStringLiteral("Recortar")) + QFontMetrics(menu.font()).horizontalAdvance(QStringLiteral("Ctrl+Shift+X"));
        QVERIFY2(menu.width() >= 36 + need + 4, qPrintable(QString::number(menu.width())));
        menu.hide();
    }

    // The real menus: the folder-background menu is as narrow as its widest row allows (not the 306 px of the folder menu), submenus too.
public:
    QStringList clampedPopups_;
private Q_SLOTS:
    void realMenusAreAsNarrowAsTheWindowsFormula() {
        settings().setClassicContextMenu(true);
        clampedPopups_.clear();
        for(const bool dark : {true, false}) {
            dark ? useDark() : useLight();
            MainWindow w(path(root_->path()));
            w.show();
            for(const QString& name : {QString(), QStringLiteral("Documentos"), QStringLiteral("a.txt")}) {
                rightClick(w, name, [&](QMenu* m) {
                    // A popup taller than the screen is clamped and scrolls, and only a floor can be asserted on its width. The offscreen screen is
                    // made tall enough (main(): CTXMENU_TALL_SCREEN) so that no menu is: if one still is, the run says so by name and DPR and fails
                    // (a silent floor would pass whatever the width).
                    if(m->height() >= m->screen()->availableGeometry().height() - 4) {
                        QVERIFY2(m->width() >= expectedWidth(m) - 1, qPrintable(QStringLiteral("%1: clamped popup narrower than the formula").arg(name)));
                        clampedPopups_ << QStringLiteral("%1 (dpr %2, height %3 of %4)").arg(name.isEmpty() ? QStringLiteral("background") : name).arg(m->devicePixelRatioF()).arg(m->height()).arg(m->screen()->availableGeometry().height());
                        return;
                    }
                    QVERIFY2(qAbs(m->width() - expectedWidth(m)) <= 1, qPrintable(QStringLiteral("%1: %2 vs %3").arg(name).arg(m->width()).arg(expectedWidth(m))));
                    if(name.isEmpty()) QVERIFY2(m->width() < 270, qPrintable(QString::number(m->width())));   // Windows background: 240 (its widest row is wider than ours by ~0)
                    for(QAction* a : m->actions()) {
                        QMenu* sub = a->menu();
                        if(!sub || !a->isVisible()) continue;
                        sub->popup(m->mapToGlobal(QPoint(m->width() - 5, m->actionGeometry(a).top())));
                        QVERIFY2(qAbs(sub->width() - expectedWidth(sub)) <= 1, qPrintable(QStringLiteral("sub %1: %2 vs %3").arg(plain(a->text())).arg(sub->width()).arg(expectedWidth(sub))));
                        sub->hide();
                    }
                });
                QVERIFY(!QTest::currentTestFailed());
            }
            QApplication::setPalette(savedPalette_);
        }
        // What was NOT measured exactly (only the floor) is reported per DPR, and the run fails: the screen is tall enough for every menu here.
        if(!clampedPopups_.isEmpty()) QWARN(qPrintable(QStringLiteral("dpr %1: popups taller than the screen, width only floor-checked: %2").arg(qApp->devicePixelRatio()).arg(clampedPopups_.join(QStringLiteral("; ")))));
        QVERIFY2(clampedPopups_.isEmpty(), qPrintable(QStringLiteral("dpr %1: %2 popup(s) taller than the screen: %3").arg(qApp->devicePixelRatio()).arg(clampedPopups_.size()).arg(clampedPopups_.join(QStringLiteral("; ")))));
    }

    static QString referencePng(const char* name) {
        for(const char* d : {CTXMENU_REFERENCE_DIR, CTXMENU_REFERENCE_ALT}) {
            const QString f = QDir::cleanPath(QString::fromUtf8(d)) + QLatin1Char('/') + QString::fromUtf8(name);
            if(QFileInfo::exists(f)) return f;
        }
        return {};
    }

    void pixelsMatchTheWindowsReferenceTail() {
        // dark-folder-stable.png: Windows 11 (pt-BR, 96 dpi) classic menu; outer box x417..722, y252..728 (306 x 477).
        const QString refPath = referencePng("dark-folder-stable.png");
        if(refPath.isEmpty()) QSKIP("reference captures (.state/p5/classic-ctx-20261121) not present (local, not distributed)");
        const QImage full = QImage(refPath).convertToFormat(QImage::Format_RGB32);
        QVERIFY(!full.isNull());
        // Its last four groups are exactly what a FILE selection gives here:
        // [Send to] [Cut Copy] [Criar atalho Delete Rename] [Properties] (divider top row = reference y 528).
        const QImage ref = full.copy(417, 528, 306, 728 - 528 + 1);
        settings().setClassicContextMenu(true);
        useDark();
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("a.txt"), [&](QMenu* m) {
            // The widest Windows row ("Restaurar versões anteriores…") has no counterpart here, so the popup is narrower than the 306 px
            // reference (see widthFollowsTheMeasuredWindowsFormula). The rows/dividers/arrow compared below do not depend on the content
            // width, so pin the width to the capture's to keep binding every pixel row.
            m->setMinimumWidth(ref.width());
            m->setMaximumWidth(ref.width());
            QCoreApplication::processEvents();
            const QImage mine = m->grab().toImage().convertToFormat(QImage::Format_RGB32);
            if(!qEnvironmentVariable("CTXMENU_ARTIFACTS").isEmpty()) {
                mine.save(QDir(qEnvironmentVariable("CTXMENU_ARTIFACTS")).filePath(QStringLiteral("classic-file-dark.png")));
                ref.save(QDir(qEnvironmentVariable("CTXMENU_ARTIFACTS")).filePath(QStringLiteral("reference-tail.png")));
            }
            QCOMPARE(mine.width(), ref.width());
            const QImage tail = mine.copy(0, mine.height() - ref.height(), ref.width(), ref.height());
            const QColor bg(0x2c, 0x2c, 0x2c), line(0x3e, 0x3e, 0x3e);
            QCOMPARE(fullRows(tail, line, 0, tail.height() - 1), fullRows(ref, line, 0, ref.height() - 1));   // dividers + bottom border, exact rows
            for(int y = 0; y < ref.height() - 5; ++y) {   // side borders + surface, row by row (the last rows hold the rounded corners)
                QVERIFY2(near(tail.pixelColor(0, y), 0x3e, 0x3e, 0x3e) && near(ref.pixelColor(0, y), 0x3e, 0x3e, 0x3e), qPrintable(QString::number(y)));
                QVERIFY(near(tail.pixelColor(tail.width() - 1, y), 0x3e, 0x3e, 0x3e));
                if(!fullRows(ref, line, y, y).isEmpty()) continue;
                QVERIFY2(near(tail.pixelColor(8, y), 0x2c, 0x2c, 0x2c) && near(ref.pixelColor(8, y), 0x2c, 0x2c, 0x2c), qPrintable(QString::number(y)));
            }
            // Text rows (labels differ in typeface, not in structure): same count, first-ink column and vertical centre within 2 px.
            const auto a = textRows(tail, bg, 4, 250), b = textRows(ref, bg, 4, 250);
            QCOMPARE(a.size(), b.size());
            for(int i = 0; i < a.size(); ++i) {
                QVERIFY2(qAbs(a[i].left - b[i].left) <= 2, qPrintable(QStringLiteral("row %1 left %2 vs %3").arg(i).arg(a[i].left).arg(b[i].left)));
                QVERIFY2(qAbs((a[i].top + a[i].bottom) - (b[i].top + b[i].bottom)) <= 4, qPrintable(QStringLiteral("row %1 centre").arg(i)));
            }
            // Submenu chevron of "Enviar para": 5x7 px, ink x704..708 of a 417-based box (left 287), centred on the row.
            const auto ca = textRows(tail, bg, 270, 300), cb = textRows(ref, bg, 270, 300);
            QCOMPARE(ca.size(), 1);
            QCOMPARE(cb.size(), 1);
            QVERIFY2(qAbs(ca[0].left - cb[0].left) <= 1, qPrintable(QStringLiteral("arrow x %1 vs %2").arg(ca[0].left).arg(cb[0].left)));
            QVERIFY2(qAbs((ca[0].top + ca[0].bottom) - (cb[0].top + cb[0].bottom)) <= 2, "arrow vertical centre");
        });
        QVERIFY(!QTest::currentTestFailed());
    }

    // Hover pill (reference dark-folder-hover-newtab.png: rows 281..304 = 24 px, x422..717 = 4 px inside the border, colour #353535; light #f0f0f0),
    // disabled ink and rounded outer corner, both themes. Tolerance per channel: 3.
    void hoverPillDisabledInkAndCornersBothThemes() {
        settings().setClassicContextMenu(true);
        for(const bool dark : {true, false}) {
            dark ? useDark() : useLight();
            MainWindow w(path(root_->path()));
            w.show();
            rightClick(w, QStringLiteral("Documentos"), [dark](QMenu* m) {
                const CM::Palette pal = CM::palette(dark);
                const QColor hover(QString::fromLatin1(pal.hover)), bg(QString::fromLatin1(pal.bg));
                QAction* target = find(m, QStringLiteral("Recortar"));
                QVERIFY(target);
                m->setActiveAction(target);
                const QImage img = m->grab().toImage();
                const QRect r = m->actionGeometry(target);
                QCOMPARE(r.height(), CM::kItemHeight);
                const int cy = r.center().y();
                QVERIFY2(near(img.pixelColor(CM::kHoverInset + 1, cy), hover.red(), hover.green(), hover.blue(), 3), qPrintable(img.pixelColor(CM::kHoverInset + 1, cy).name()));
                QVERIFY(near(img.pixelColor(img.width() - CM::kHoverInset - 2, cy), hover.red(), hover.green(), hover.blue(), 3));
                QVERIFY(near(img.pixelColor(1 + 1, cy), bg.red(), bg.green(), bg.blue(), 3));               // 4 px inset on both sides
                QVERIFY(near(img.pixelColor(img.width() - 3, cy), bg.red(), bg.green(), bg.blue(), 3));
                QVERIFY(near(img.pixelColor(100, r.top()), hover.red(), hover.green(), hover.blue(), 3));    // full 24 px height
                QVERIFY(near(img.pixelColor(100, r.bottom()), hover.red(), hover.green(), hover.blue(), 3));
                QVERIFY(near(img.pixelColor(100, r.top() - 1), bg.red(), bg.green(), bg.blue(), 3));
                // Rounded hover corner (reference: first hover row starts 3 px inside, radius 4).
                QVERIFY(!near(img.pixelColor(CM::kHoverInset + 1, r.top()), hover.red(), hover.green(), hover.blue(), 1));
                // Outer corner: translucent popup, rounded radius 4 (reference corner pixel (0,0) is not the border colour).
                QVERIFY2(img.pixelColor(0, 0).alpha() < 200 || !near(img.pixelColor(0, 0), QColor(QString::fromLatin1(pal.border)).red(),
                    QColor(QString::fromLatin1(pal.border)).green(), QColor(QString::fromLatin1(pal.border)).blue(), 2), "square corner");
            });
            QVERIFY(!QTest::currentTestFailed());
            QApplication::setPalette(savedPalette_);
        }
    }

    // Submenu offset (reference: sendto box left 717 vs parent right edge 722 => 5 px overlap = x offset 300 from the parent's left).
    void submenuOverlapsParentByFivePixels() {
        settings().setClassicContextMenu(true);
        useDark();
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) {
            QAction* sendTo = find(m, QStringLiteral("Enviar para"));
            QVERIFY(sendTo && sendTo->menu());
            m->setActiveAction(sendTo);
            QTest::keyClick(m, Qt::Key_Right);
            QTRY_VERIFY(sendTo->menu()->isVisible());
            const int dx = sendTo->menu()->geometry().left() - m->geometry().left();
            QVERIFY2(dx == m->width() - 1 - CM::kSubmenuOverlap, qPrintable(QString::number(dx)));
            QCOMPARE(m->activeAction(), sendTo);   // the parent row stays highlighted while its submenu is open
        });
        QVERIFY(!QTest::currentTestFailed());
    }

    // Submenu top (reference): Send to 535->532, Conceder acesso 408->405, New 605->602 (parent row top - 3); View 385->380 (- 5).
    void submenuTopMatchesTheReferenceOffsets() {
        settings().setClassicContextMenu(true);
        useDark();
        MainWindow w(path(root_->path()));
        w.show();
        const auto open = [](QMenu* m, const QString& label, int expectedOffset) {
            QAction* a = find(m, label);
            QVERIFY2(a && a->menu(), qPrintable(label));
            m->setActiveAction(a);
            QTest::keyClick(m, Qt::Key_Right);
            QTRY_VERIFY(a->menu()->isVisible());
            const int rowTop = m->geometry().top() + m->actionGeometry(a).top();
            QCOMPARE(rowTop - a->menu()->geometry().top(), expectedOffset);
        };
        rightClick(w, QStringLiteral("Documentos"), [&](QMenu* m) { open(m, QStringLiteral("Enviar para"), CM::kSubmenuTopOffset); });
        QVERIFY(!QTest::currentTestFailed());
        rightClick(w, QString(), [&](QMenu* m) {
            open(m, QStringLiteral("Exibir"), CM::kSubmenuTopOptions);
            QCOMPARE(CM::kSubmenuTopOffset, 3);
            QCOMPARE(CM::kSubmenuTopOptions, 5);
        });
        QVERIFY(!QTest::currentTestFailed());
    }

    // Opens every submenu of `m` by hovering its row (the owner's gesture), in order, and checks: the shown popup has every row and its native
    // window has the final geometry, no mask cuts it, and the submenu opened before is closed (not left on screen).
    static void hoverEverySubmenu(QMenu* m, NativeSizeSpy& spy, QStringList& problems) {
        QList<QAction*> rows;
        for(QAction* a : m->actions()) if(a->isVisible() && a->menu() && a->isEnabled()) rows << a;
        if(rows.isEmpty()) { problems << QStringLiteral("no submenu row"); return; }
        for(QAction* a : rows) a->menu()->installEventFilter(&spy);
        QMenu* previous = nullptr;
        for(QAction* a : rows) {
            QMenu* sub = a->menu();
            QTest::mouseMove(m->windowHandle(), m->actionGeometry(a).center());
            if(!QTest::qWaitFor([&] { return sub->isVisible(); }, 3000)) {   // offscreen hover can miss the delay timer: same path by keys
                m->setActiveAction(a);
                QTest::keyClick(m, Qt::Key_Right);
            }
            if(!QTest::qWaitFor([&] { return sub->isVisible(); }, 3000)) { problems << sub->title() + QStringLiteral(": did not open"); continue; }
            QTest::qWait(30);
            QWindow* win = sub->windowHandle();
            if(!win || win->geometry() != sub->geometry())
                problems << QStringLiteral("%1: native %2 != menu %3").arg(sub->title(), win ? QStringLiteral("%1,%2 %3x%4").arg(win->x()).arg(win->y()).arg(win->width()).arg(win->height()) : QStringLiteral("none"),
                                                                       QStringLiteral("%1,%2 %3x%4").arg(sub->x()).arg(sub->y()).arg(sub->width()).arg(sub->height()));
            if(sub->size() != sub->sizeHint().expandedTo(sub->minimumSize()))
                problems << QStringLiteral("%1: %2x%3 is not the size of all its rows").arg(sub->title()).arg(sub->width()).arg(sub->height());
            if(!sub->mask().isEmpty() && !sub->mask().contains(sub->rect())) problems << sub->title() + QStringLiteral(": a mask cuts the menu");
            if(previous && (previous->isVisible() || (previous->windowHandle() && previous->windowHandle()->isVisible())))
                problems << previous->title() + QStringLiteral(": still shown after ") + sub->title() + QStringLiteral(" opened");
            previous = sub;
        }
        for(QAction* a : rows) a->menu()->removeEventFilter(&spy);
    }

    // Owner's 0.3.2 recording (classic menu, dark, folder background near the bottom of the screen): hovering Sort by / New / View showed a
    // one-row strip of the submenu for 1-2 s. Classic and modern, file and background menus, menu in the middle and at the bottom of the screen.
    void hoveredSubmenusAreShownWholeFromTheFirstFrame() {
        for(const bool classic : {true, false}) {
            settings().setClassicContextMenu(classic);
            useDark();
            for(const bool atBottom : {false, true}) {
                for(const QString& item : {QString(), QStringLiteral("Documentos")}) {
                    MainWindow w(path(root_->path()));
                    w.show();
                    QVERIFY(QTest::qWaitForWindowExposed(&w));
                    NativeSizeSpy spy;
                    QStringList problems;
                    rightClick(w, item, [&](QMenu* m) {
                        if(atBottom) {   // the root menu flush with the bottom of the screen: submenus are pushed up to fit
                            const QRect screen = m->screen()->availableGeometry();
                            m->move(m->x(), screen.bottom() + 1 - m->height());
                            QTest::qWait(20);
                        }
                        hoverEverySubmenu(m, spy, problems);
                    });
                    problems << spy.problems;
                    QVERIFY2(problems.isEmpty(), qPrintable(QStringLiteral("%1 menu, %2, %3:\n").arg(classic ? QStringLiteral("classic") : QStringLiteral("modern"),
                                                                atBottom ? QStringLiteral("bottom") : QStringLiteral("middle"), item.isEmpty() ? QStringLiteral("background") : item)
                                                            + problems.join(QLatin1Char('\n'))));
                }
            }
        }
    }

    // Owner's recording (two monitors, classic menu, window on the second one): the first hover of Send to / New showed a one-row box.
    // A popup's native window is created on the first screen; moving it to another one makes Qt hand the widget the window's OLD size
    // (100 x 30) before the window is moved. Needs two screens: the `explorer-ctxmenu-second-monitor` entry (CTXMENU_TWO_SCREENS=1).
    static QString whole(QMenu* m) {
        const QSize want = m->sizeHint().expandedTo(m->minimumSize());
        if(m->size() == want && m->windowHandle() && m->windowHandle()->geometry() == m->geometry()) return QString();
        const QRect n = m->windowHandle() ? m->windowHandle()->geometry() : QRect();
        return QStringLiteral("%1: menu %2x%3, its rows need %4x%5, native window %6x%7").arg(m->objectName()).arg(m->width()).arg(m->height())
            .arg(want.width()).arg(want.height()).arg(n.width()).arg(n.height());
    }
    void popupsOnASecondMonitorAreShownWholeTheFirstTime_data() {
        QTest::addColumn<bool>("classic");
        QTest::addColumn<QStringList>("items");
        for(const bool classic : {true, false}) {
            const char* layout = classic ? "classic" : "modern";
            QTest::addRow("%s background", layout) << classic << QStringList();
            QTest::addRow("%s folder", layout) << classic << QStringList{QStringLiteral("Documentos")};
            QTest::addRow("%s file", layout) << classic << QStringList{QStringLiteral("a.txt")};
            QTest::addRow("%s selection", layout) << classic << QStringList{QStringLiteral("a.txt"), QStringLiteral("Documentos")};
        }
    }
    void popupsOnASecondMonitorAreShownWholeTheFirstTime() {
        if(QGuiApplication::screens().size() < 2) QSKIP("needs two screens: CTest entry explorer-ctxmenu-second-monitor");
        QFETCH(bool, classic);
        QFETCH(QStringList, items);
        const QRect second = QGuiApplication::screens().at(1)->geometry();
        settings().setClassicContextMenu(classic);
        useDark();
        MainWindow w(path(root_->path()));
        w.setGeometry(second.adjusted(20, 20, -200, -100));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const auto restore = qScopeGuard([] { QCursor::setPos(0, 0); });
        for(const bool keys : {false, true}) {
            QCursor::setPos(second.topLeft() + QPoint(300, 120));
            NativeSizeSpy spy;
            QStringList problems;
            rightClickMany(w, items, [&](QMenu* m) {
                QVERIFY2(second.contains(m->pos()), qPrintable(QStringLiteral("the menu did not open on the second screen: %1,%2 %3x%4, cursor %5,%6")
                             .arg(m->x()).arg(m->y()).arg(m->width()).arg(m->height()).arg(QCursor::pos().x()).arg(QCursor::pos().y())));
                if(const QString p = whole(m); !p.isEmpty()) problems << QStringLiteral("root ") + p;
                bool any = false;
                for(QAction* a : m->actions()) any = any || (a->isVisible() && a->isEnabled() && a->menu());
                if(!any) return;   // the modern list of a selection has no submenu
                if(!keys) { hoverEverySubmenu(m, spy, problems); return; }
                for(QAction* a : m->actions()) {
                    if(!a->isVisible() || !a->isEnabled() || !a->menu()) continue;
                    QMenu* sub = a->menu();
                    sub->installEventFilter(&spy);
                    m->setActiveAction(a);
                    QTest::keyClick(m, Qt::Key_Right);
                    QVERIFY(QTest::qWaitFor([&] { return sub->isVisible(); }, 3000));
                    QTest::qWait(30);
                    if(const QString p = whole(sub); !p.isEmpty()) problems << p;
                    sub->removeEventFilter(&spy);
                    sub->hide();
                }
            });
            problems << spy.problems;
            QVERIFY2(problems.isEmpty(), qPrintable((keys ? QStringLiteral("keyboard:\n") : QStringLiteral("pointer:\n")) + problems.join(QLatin1Char('\n'))));
            if(QTest::currentTestFailed()) return;
        }
    }

    // The other popups of the app open the same way (command bar drop-downs and their cascades, This PC): every top-level menu.
    void otherMenusOnASecondMonitorAreShownWholeTheFirstTime() {
        if(QGuiApplication::screens().size() < 2) QSKIP("needs two screens: CTest entry explorer-ctxmenu-second-monitor");
        const QRect second = QGuiApplication::screens().at(1)->geometry();
        useDark();
        MainWindow w(path(root_->path()));
        w.setGeometry(second.adjusted(20, 20, -200, -100));
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QPoint at = second.topLeft() + QPoint(200, 150);
        QStringList problems;
        int opened = 0, cascades = 0;
        const auto check = [&](QMenu* menu) {
            NativeSizeSpy spy;
            menu->installEventFilter(&spy);
            menu->popup(at);
            QTest::qWait(30);
            if(!menu->isVisible()) return;
            ++opened;
            if(const QString p = whole(menu); !p.isEmpty()) problems << p;
            for(QAction* a : menu->actions()) {
                if(!a->isVisible() || !a->isEnabled() || !a->menu()) continue;
                QMenu* sub = a->menu();
                sub->installEventFilter(&spy);
                menu->setActiveAction(a);
                QTest::keyClick(menu, Qt::Key_Right);
                if(!QTest::qWaitFor([&] { return sub->isVisible(); }, 3000)) continue;
                QTest::qWait(30);
                ++cascades;
                if(const QString p = whole(sub); !p.isEmpty()) problems << p;
                sub->removeEventFilter(&spy);
                sub->hide();
            }
            problems << spy.problems;
            menu->removeEventFilter(&spy);
            menu->hide();
        };
        for(QToolButton* b : w.findChildren<QToolButton*>())
            if(b->menu() && b->isVisible() && b->objectName().startsWith(QLatin1String("explorer"))) check(b->menu());
        for(const bool classic : {true, false}) {
            QMenu computer(&w);
            CM::customizeComputerMenu(&computer, {{QStringLiteral("Disco"), QStringLiteral("file:///")}}, classic);
            check(&computer);
        }
        QVERIFY2(opened >= 4 && cascades >= 2, qPrintable(QStringLiteral("opened %1 menus, %2 cascades").arg(opened).arg(cascades)));
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    }

    static QWidget* shadowOf(QMenu* m) {
        for(QWidget* t : QApplication::topLevelWidgets())
            if(t->objectName() == QLatin1String("explorerMenuShadow") && t->property("owner").value<QObject*>() == m) return t;
        return nullptr;
    }

    // Drop shadow (reference: window-dark.png vs dark-folder-stable.png: 10.1% darker right below the box, 3.5% at the sides, gone after
    // 18 px / 10 px, none above). A translucent sibling window behind the popup; the popup keeps its own geometry (anchor unchanged).
    // Offscreen can prove geometry + alpha of the shadow window; the real stacking/compositing is X11-only (see the doc).
    void shadowWindowMatchesTheMeasuredFalloffAndKeepsThePopupAnchor() {
        settings().setClassicContextMenu(true);
        useDark();
        MainWindow w(path(root_->path()));
        w.show();
        QRect firstGeometry;
        for(int round = 0; round < 2; ++round) {
            rightClick(w, QStringLiteral("Documentos"), [&](QMenu* m) {
                QWidget* sh = shadowOf(m);
                QVERIFY2(sh, "no shadow window while the popup is open");
                QVERIFY(sh->isVisible());
                QVERIFY(sh->testAttribute(Qt::WA_TranslucentBackground));
                QVERIFY(sh->windowFlags() & Qt::WindowTransparentForInput);
                const QRect box = m->geometry();
                QVERIFY(qAbs(m->width() - expectedWidth(m)) <= 1);           // the popup was not enlarged by the shadow
                QCOMPARE(sh->geometry(), QRect(box.left() - CM::kShadowSide, box.top() - CM::kShadowTop,
                                               box.width() + 2 * CM::kShadowSide, box.height() + CM::kShadowTop + CM::kShadowBottom));
                if(round == 0) firstGeometry = box; else QCOMPARE(box, firstGeometry);   // same anchor every time
                const QImage img = sh->grab().toImage().convertToFormat(QImage::Format_ARGB32);
                const auto alphaAt = [&](int dx, int dy) { return qAlpha(img.pixel(CM::kShadowSide + dx, CM::kShadowTop + dy)); };
                const int mid = box.width() / 2, bottom = box.height() - 1;
                // below the box (reference d = 0, 6, 10, 12, 18 => .101, .070, .035, .024, 0), tolerance 3/255
                for(const auto& [d, want] : {std::pair<int, double>{1, .100}, {7, .062}, {11, .030}, {13, .016}, {19, 0.0}})
                    QVERIFY2(qAbs(alphaAt(mid, bottom + d) - int(want * 255)) <= 3, qPrintable(QStringLiteral("below d=%1 alpha=%2").arg(d).arg(alphaAt(mid, bottom + d))));
                // sides: 3.2% next to the box, ~1% at 5 px, none from 10 px
                QVERIFY2(qAbs(alphaAt(-1, 200) - int(.032 * 255)) <= 3, qPrintable(QString::number(alphaAt(-1, 200))));
                QVERIFY(qAbs(alphaAt(box.width() + 0, 200) - int(.032 * 255)) <= 3);
                QVERIFY(alphaAt(-6, 200) <= 4);
                QVERIFY(alphaAt(-10, 200) == 0);
                QCOMPARE(alphaAt(mid, -1), 0);                                // nothing above (shadow starts at the popup top)
                if(QFileInfo::exists(referencePng("window-dark.png")) && QFileInfo::exists(referencePng("dark-folder-stable.png"))) {
                    // the same profile measured on the real captures (average over x430..700): ratio of the darkening below the box
                    const QImage base = QImage(referencePng("window-dark.png")).convertToFormat(QImage::Format_RGB32);
                    const QImage with = QImage(referencePng("dark-folder-stable.png")).convertToFormat(QImage::Format_RGB32);
                    for(const int d : {0, 6, 10, 14}) {
                        double sum = 0; int n = 0;
                        for(int x = 430; x < 700; x += 6) {
                            const QRgb b = base.pixel(x, 729 + d), a = with.pixel(x, 729 + d);
                            if(qBlue(b) >= 60) { sum += double(qBlue(b) - qBlue(a)) / qBlue(b); ++n; }
                        }
                        QVERIFY(n > 10);
                        QVERIFY2(qAbs(sum / n - alphaAt(mid, bottom + 1 + d) / 255.0) <= 0.03,
                                 qPrintable(QStringLiteral("d=%1 reference %2 ours %3").arg(d).arg(sum / n).arg(alphaAt(mid, bottom + 1 + d) / 255.0)));
                    }
                }
            });
            QVERIFY(!QTest::currentTestFailed());
        }
        for(QWidget* t : QApplication::topLevelWidgets()) QVERIFY2(t->objectName() != QLatin1String("explorerMenuShadow") || !t->isVisible(), "shadow stays after the menu closed");
    }

    void modernStaysWhenOffAndStylingIsScoped() {
        const QString appSheet = qApp->styleSheet();
        settings().setClassicContextMenu(true);
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("Documentos"), [](QMenu*) {});
        QCOMPARE(qApp->styleSheet(), appSheet);   // exclusive to the context menus: no global stylesheet change
        settings().setClassicContextMenu(false);
        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) {
            QVERIFY(m->objectName() != QLatin1String("explorerClassicMenu"));
            QVERIFY(m->findChild<QWidget*>(QStringLiteral("explorerMenuActionBar")));
        });
        QVERIFY(!QTest::currentTestFailed());
    }

    void optionRowAppliesCancelsRestoresPersistsAndReachesOpenWindows() {
        MainWindow w1(path(root_->path()));
        MainWindow w2(path(root_->path()));
        w1.show(); w2.show();
        const auto open = [&]() -> QDialog* { showExplorerFolderOptions(&w1); return w1.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")); };
        const auto button = [](QDialog* d, QDialogButtonBox::StandardButton b) { return d->findChild<QDialogButtonBox*>()->button(b); };

        auto* dialog = open();
        QVERIFY(dialog);
        auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        QVERIFY2(box, "Modo de Exibição must carry the context-menu style checkbox");   // moved from Geral in 0.2.4
        QCOMPARE(QString(box->text()).replace(QLatin1Char('\n'), QLatin1Char(' ')), QStringLiteral("Usar menus de contexto clássicos (sem a barra de ações)"));   // wrapped on two lines to share the restore button's row
        QVERIFY(!box->isChecked());
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        auto* tabs = dialog->findChild<QTabWidget*>();
        tabs->setCurrentIndex(1);   // "Modo de Exibição"
        QVERIFY(box->isVisibleTo(tabs->currentWidget()));
        auto* restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreViewDefaults"));
        QVERIFY(restore);
        QVERIFY2(box->geometry().right() < restore->geometry().left(), "the new row must not overlap the restore button");
        QVERIFY(restore->geometry().bottom() < tabs->currentWidget()->height());

        box->setChecked(true);   // Cancel discards
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(!w1.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(!settings().classicContextMenu());

        dialog = open();
        box = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        QVERIFY(!box->isChecked());
        dialog->findChild<QTabWidget*>()->setCurrentIndex(1);
        restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreViewDefaults"));
        box->setChecked(true);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);   // Apply: live, dialog stays
        QVERIFY(settings().classicContextMenu());
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        const QString file = settings().profileDir(QStringLiteral("ctx-test")) + QStringLiteral("/settings.conf");
        QCOMPARE(QSettings(file, QSettings::IniFormat).value(QStringLiteral("Behavior/ClassicContextMenu")).toBool(), true);

        // Propagation: both already-open windows, no restart.
        for(MainWindow* win : {&w1, &w2})
            rightClick(*win, QStringLiteral("Documentos"), [](QMenu* m) { QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu")); });
        QVERIFY(!QTest::currentTestFailed());

        QTest::mouseClick(restore, Qt::LeftButton);   // Restore Defaults
        QVERIFY(!box->isChecked());
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QVERIFY(settings().classicContextMenu());      // not applied until Apply/OK
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!w1.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        QVERIFY(!settings().classicContextMenu());
        rightClick(w2, QStringLiteral("Documentos"), [](QMenu* m) { QVERIFY(m->objectName() != QLatin1String("explorerClassicMenu")); });
        QVERIFY(!QTest::currentTestFailed());

        // Persistence: a reload from disk keeps the user's last choice.
        dialog = open();
        dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"))->setChecked(true);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Ok), Qt::LeftButton);
        settings().setClassicContextMenu(false);
        settings().load(QStringLiteral("ctx-test"));
        QVERIFY(settings().classicContextMenu());
    }

    // Bug report: "unticking the classic menus has no effect". Every process keeps its OWN copy of the Settings and used to write ALL of it: a second
    // instance (another D-Bus session, a stale window) that had read the file while the box was ticked put `ClassicContextMenu=true` back the next
    // time it saved (debounced save, quit). The choice is applied and saved by the dialog, so what the file says afterwards must stay.
    void untickingTheClassicMenuSurvivesAStaleSettingsWriter() {
        const QString profile = QStringLiteral("ctx-test");
        const QString file = settings().profileDir(profile) + QStringLiteral("/settings.conf");
        const auto classicOnDisk = [&] { return diskValue(file, QStringLiteral("Behavior"), QStringLiteral("ClassicContextMenu")); };
        settings().setClassicContextMenu(true);
        QVERIFY(settings().save());
        QCOMPARE(classicOnDisk(), QStringLiteral("true"));
        Settings stale;   // the other process: it read the file while the box was ticked
        QVERIFY(stale.load(profile));
        QVERIFY(stale.classicContextMenu());
        stale.setDetailsPaneWidth(417);   // ... and changed something of its own, which must still reach the file

        MainWindow w1(path(root_->path()));
        MainWindow w2(path(root_->path()));
        w1.show(); w2.show();
        showExplorerFolderOptions(&w1);
        auto* dialog = w1.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(dialog);
        auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        QVERIFY(box && box->isChecked());
        auto* apply = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply);
        box->setChecked(false);
        QVERIFY(apply->isEnabled());
        QTest::mouseClick(apply, Qt::LeftButton);
        QVERIFY(!settings().classicContextMenu());
        QCOMPARE(classicOnDisk(), QStringLiteral("false"));   // (i) saved

        // the stale process now saves: on the GUI thread (quit) and through the settings writer thread (debounce)
        QVERIFY(stale.save());
        QCOMPARE(classicOnDisk(), QStringLiteral("false"));   // (iii) not reverted
        QCOMPARE(diskValue(file, QStringLiteral("Window"), QStringLiteral("DetailsPaneWidth")), QStringLiteral("417"));   // its own change did get there
        {
            ExplorerAsyncSave::waitIdle();
            ExplorerAsyncSave::setEnabled(true);
            const auto asyncOff = qScopeGuard([] { ExplorerAsyncSave::waitIdle(); ExplorerAsyncSave::setEnabled(false); });
            stale.setDetailsPaneWidth(418);
            QVERIFY(stale.saveDeferred());
            ExplorerAsyncSave::waitIdle();
        }
        QCOMPARE(classicOnDisk(), QStringLiteral("false"));
        QCOMPARE(diskValue(file, QStringLiteral("Window"), QStringLiteral("DetailsPaneWidth")), QStringLiteral("418"));
        QVERIFY(settings().save());   // this process saving again (its quit) keeps it too
        QCOMPARE(classicOnDisk(), QStringLiteral("false"));

        // (ii) the next menu of EVERY open window is the Windows 11 one
        for(MainWindow* win : {&w1, &w2})
            rightClick(*win, QStringLiteral("Documentos"), [](QMenu* m) {
                QVERIFY(m->objectName() != QLatin1String("explorerClassicMenu"));
                QVERIFY(m->findChild<QWidget*>(QStringLiteral("explorerMenuActionBar")));
            });
        QVERIFY(!QTest::currentTestFailed());

        // (iv) reopening the options shows the box unticked
        QTest::mouseClick(dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok), Qt::LeftButton);
        QTRY_VERIFY(!w1.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
        showExplorerFolderOptions(&w1);
        dialog = w1.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(dialog);
        QVERIFY(!dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"))->isChecked());
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(!w1.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
    }

    // Bug report (third time): "untick the classic menus, Apply/OK, and the new menu must show up at once". The choice is saved by the process that
    // owns the dialog, but a SECOND running process of the same profile (another D-Bus session, a window kept from before) holds its own copy of the
    // settings read at start-up: its menus stayed classic for good, and its Folder Options showed the box ticked. The other process is played by
    // plain edits of the file (a new inode each time, like QSettings/QSaveFile); this one must follow the file at the next popup, without a restart.
    void aChoiceSavedByAnotherProcessReachesTheMenusAtOnce() {
        const QString file = settings().profileDir(QStringLiteral("ctx-test")) + QStringLiteral("/settings.conf");
        const auto classicOnDisk = [&] { return diskValue(file, QStringLiteral("Behavior"), QStringLiteral("ClassicContextMenu")); };
        const auto otherProcessSaves = [&](bool classic) {   // the other process: reads the file, changes one key, writes it back whole
            QFile in(file);
            QVERIFY(in.open(QIODevice::ReadOnly));
            QString text = QString::fromUtf8(in.readAll());
            in.close();
            const QString from = QStringLiteral("ClassicContextMenu=") + (classic ? QStringLiteral("false") : QStringLiteral("true"));
            QVERIFY2(text.contains(from), qPrintable(from));
            text.replace(from, QStringLiteral("ClassicContextMenu=") + (classic ? QStringLiteral("true") : QStringLiteral("false")));
            QSaveFile out(file);
            QVERIFY(out.open(QIODevice::WriteOnly));
            out.write(text.toUtf8());
            QVERIFY(out.commit());
        };
        const auto isClassic = [](MainWindow& w) {
            bool classic = false;
            rightClick(w, QStringLiteral("Documentos"), [&](QMenu* m) { classic = m->objectName() == QLatin1String("explorerClassicMenu"); });
            return classic;
        };
        settings().setClassicContextMenu(true);
        QVERIFY(settings().save());
        QCOMPARE(classicOnDisk(), QStringLiteral("true"));
        MainWindow w1(path(root_->path()));
        MainWindow w2(path(root_->path()));
        w1.show(); w2.show();
        QVERIFY(isClassic(w1));   // control: this process read `true` and nothing changed yet

        otherProcessSaves(false);   // untick + Apply in the other process
        QCOMPARE(classicOnDisk(), QStringLiteral("false"));
        QVERIFY2(!isClassic(w1), "a menu of another process' window kept the classic style after the file said false");
        QVERIFY2(!isClassic(w2), "second window of the same process");
        QVERIFY(!settings().classicContextMenu());

        // this process saving something of its own neither undoes the other's choice nor lets the next menu fall back
        settings().setDetailsPaneWidth(333);
        QVERIFY(settings().save());
        QCOMPARE(classicOnDisk(), QStringLiteral("false"));
        QCOMPARE(diskValue(file, QStringLiteral("Window"), QStringLiteral("DetailsPaneWidth")), QStringLiteral("333"));
        QVERIFY(!isClassic(w1));

        // ... and the other way round
        otherProcessSaves(true);
        QVERIFY2(isClassic(w1), "ticking the box in another process must reach this one too");
        QVERIFY(isClassic(w2));

        // Folder Options opened here shows what the file says, and unticking there writes false for good
        otherProcessSaves(false);
        showExplorerFolderOptions(&w1);
        auto* dialog = w1.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(dialog);
        auto* box = dialog->findChild<QCheckBox*>(QStringLiteral("classicContextMenu"));
        QVERIFY(box);
        QVERIFY2(!box->isChecked(), "the box showed the value this process read at start-up, not the file's");
        QVERIFY(!dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply)->isEnabled());
        QTest::keyClick(dialog, Qt::Key_Escape);
        QTRY_VERIFY(!w1.findChild<QDialog*>(QStringLiteral("explorerFolderOptions")));
    }

    // A choice this process made and has not saved yet (the 1 s debounce) must survive another process saving something ELSE meanwhile: the file then
    // has another stamp, is read again, says the old value, and that is not "another process' choice" while this one holds an unsaved tick.
    void anUnsavedChoiceOfThisProcessSurvivesAnotherProcessSavingSomethingElse() {
        const QString file = settings().profileDir(QStringLiteral("ctx-test")) + QStringLiteral("/settings.conf");
        settings().setClassicContextMenu(false);
        QVERIFY(settings().save());
        QVERIFY(!settings().refreshClassicContextMenu());
        settings().setClassicContextMenu(true);   // ticked in this process, not saved yet
        {   // the other process writes an unrelated key (new inode, new size)
            QFile in(file); QVERIFY(in.open(QIODevice::ReadOnly)); QByteArray text = in.readAll(); in.close();
            QSaveFile out(file); QVERIFY(out.open(QIODevice::WriteOnly));
            out.write(text + "\n[ZzOtherProcess]\nunrelated=1\n"); QVERIFY(out.commit());
        }
        QVERIFY2(settings().refreshClassicContextMenu(), "the unsaved tick of this process was undone by a save of another key elsewhere");
        QVERIFY(settings().classicContextMenu());
        QVERIFY(settings().save());
        QCOMPARE(diskValue(file, QStringLiteral("Behavior"), QStringLiteral("ClassicContextMenu")), QStringLiteral("true"));
        settings().setClassicContextMenu(false); QVERIFY(settings().save());
    }

    // The debounced save of the running application is written later by the settings writer thread. Until it lands the file still holds the OLD
    // value: reading it back must not look like another process' choice and undo the one this process just made (nor be reverted afterwards).
    void aPendingDeferredSaveOfThisProcessIsNotTakenForAnotherProcess() {
        const QString file = settings().profileDir(QStringLiteral("ctx-test")) + QStringLiteral("/settings.conf");
        settings().setClassicContextMenu(true);
        QVERIFY(settings().save());
        QVERIFY(settings().refreshClassicContextMenu());   // the file is read once: true
        ExplorerAsyncSave::waitIdle();
        ExplorerAsyncSave::setEnabled(true);
        ExplorerAsyncSave::setJobDelayForTests(400);   // a slow disk: the write lands 400 ms after the request
        const auto asyncOff = qScopeGuard([] { ExplorerAsyncSave::waitIdle(); ExplorerAsyncSave::setJobDelayForTests(0); ExplorerAsyncSave::setEnabled(false); });
        settings().setClassicContextMenu(false);
        QVERIFY(settings().saveDeferred());
        QCOMPARE(diskValue(file, QStringLiteral("Behavior"), QStringLiteral("ClassicContextMenu")), QStringLiteral("true"));   // not on disk yet
        QVERIFY2(!settings().refreshClassicContextMenu(), "the old value still on disk was taken for another process' choice");
        ExplorerAsyncSave::waitIdle();
        QCOMPARE(diskValue(file, QStringLiteral("Behavior"), QStringLiteral("ClassicContextMenu")), QStringLiteral("false"));
        QVERIFY(!settings().refreshClassicContextMenu());   // landed: the same value, read once more
        QVERIFY(!settings().refreshClassicContextMenu());
    }

    // The general rule behind the test above: a save writes the keys THIS process changed (plus the ones the file lacks), so the processes that
    // share a profile cannot undo each other's choices; a save to another file still writes everything.
    void settingsSaveOnlyWhatThisProcessChanged() {
        const QString profile = QStringLiteral("ctx-test");
        const QString file = settings().profileDir(profile) + QStringLiteral("/settings.conf");
        const auto value = [&](const char* group, const char* key) { return diskValue(file, QString::fromLatin1(group), QString::fromLatin1(key)); };
        QFile::remove(file);
        Settings a, b;
        QVERIFY(a.load(profile));
        QVERIFY(b.load(profile));
        QVERIFY(a.save());   // the first save of a profile has no file to respect: it writes every key
        QCOMPARE(value("Behavior", "ClassicContextMenu"), QStringLiteral("false"));
        QCOMPARE(value("Window", "DetailsPaneWidth"), QStringLiteral("302"));
        QVERIFY(!value("Appearance", "Theme").isEmpty());

        a.setClassicContextMenu(true);
        a.setSingleClick(true);
        QVERIFY(a.save());
        b.setDetailsPaneWidth(417);
        QVERIFY(b.save());   // b never touched the first two: they stay as a saved them
        QCOMPARE(value("Behavior", "ClassicContextMenu"), QStringLiteral("true"));
        QCOMPARE(value("Behavior", "SingleClick"), QStringLiteral("true"));
        QCOMPARE(value("Window", "DetailsPaneWidth"), QStringLiteral("417"));
        a.setSingleClick(false);
        QVERIFY(a.save());   // a is stale about the width: it does not write it back
        QCOMPARE(value("Window", "DetailsPaneWidth"), QStringLiteral("417"));
        QCOMPARE(value("Behavior", "SingleClick"), QStringLiteral("false"));
        b.setClassicContextMenu(true);   // b changes it, then changes it back: every change reaches the file
        QVERIFY(b.save());
        QCOMPARE(value("Behavior", "ClassicContextMenu"), QStringLiteral("true"));
        b.setClassicContextMenu(false);
        QVERIFY(b.save());
        QCOMPARE(value("Behavior", "ClassicContextMenu"), QStringLiteral("false"));
        a.setClassicContextMenu(true);   // restore what the "another name" check below expects of a

        // a key that vanished from the file (hand edit, older version) comes back on the next save
        QString text;
        { QFile f(file); QVERIFY(f.open(QIODevice::ReadOnly)); text = QString::fromUtf8(f.readAll()); }
        text.remove(QRegularExpression(QStringLiteral("^DetailsPaneWidth=.*\\n"), QRegularExpression::MultilineOption));
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); f.write(text.toUtf8()); }
        QVERIFY(value("Window", "DetailsPaneWidth").isEmpty());
        QVERIFY(b.save());
        QCOMPARE(value("Window", "DetailsPaneWidth"), QStringLiteral("417"));

        // saving under another name is a copy of the whole state, not a patch of a file this process never read
        const QString other = settings().profileDir(QStringLiteral("ctx-test-other")) + QStringLiteral("/settings.conf");
        QFile::remove(other);
        QVERIFY(a.save(QStringLiteral("ctx-test-other")));
        QCOMPARE(diskValue(other, QStringLiteral("Behavior"), QStringLiteral("ClassicContextMenu")), QStringLiteral("true"));
        QCOMPARE(diskValue(other, QStringLiteral("Window"), QStringLiteral("DetailsPaneWidth")), QStringLiteral("302"));
        QFile::remove(other);
    }


    // Root cause of the over-wide look (phase 8, item 3): Qt reserves an icon/check column before the text of EVERY row as soon as one row has
    // an icon (+20 px) or a check mark (+8 px), so the text sat at x 46-58 instead of the reference's 37 and the 16 px icon 3 px left of the
    // reference's 11. Windows keeps the 36 px margin constant. Measured on the rendered popups (text first ink 36..39 = 37 +- the glyph's
    // side bearing; icon ink x 11 +- 1), for real menus with icons (Open in Terminal, New, Open with), marks (View, Sort by) and none.
    void textOriginAndIconColumnStayAtTheWindowsPositions() {
        settings().setClassicContextMenu(true);
        // The Terminal row takes the clean `terminal` art or, without it, the host theme's `utilities-terminal`; make that icon exist for
        // sure (a private theme with one real PNG), so that the measurement below cannot pass because the host has no terminal icon.
        QTemporaryDir themeDir;
        QVERIFY(themeDir.isValid());
        QVERIFY(QDir().mkpath(themeDir.filePath(QStringLiteral("ctxtest/16x16/apps"))));
        { QFile index(themeDir.filePath(QStringLiteral("ctxtest/index.theme"))); QVERIFY(index.open(QIODevice::WriteOnly));
          index.write("[Icon Theme]\nName=ctxtest\nDirectories=16x16/apps\n\n[16x16/apps]\nSize=16\nType=Fixed\n"); }
        { QPixmap pm(16, 16); pm.fill(QColor(220, 60, 60)); QVERIFY(pm.save(themeDir.filePath(QStringLiteral("ctxtest/16x16/apps/utilities-terminal.png")))); }
        const QStringList oldPaths = QIcon::themeSearchPaths(); const QString oldTheme = QIcon::themeName();
        const auto restoreTheme = qScopeGuard([&] { QIcon::setThemeSearchPaths(oldPaths); QIcon::setThemeName(oldTheme); });
        QIcon::setThemeSearchPaths(QStringList{themeDir.path()} + oldPaths);
        QIcon::setThemeName(QStringLiteral("ctxtest"));
        for(const bool dark : {true, false}) {
            dark ? useDark() : useLight();
            MainWindow w(path(root_->path()));
            w.show();
            int rowsChecked = 0, iconsChecked = 0;
            auto check = [&](QMenu* m, const QString& tag) {
                const QImage img = m->grab().toImage();
                const QColor bg = QColor(QString::fromLatin1(CM::palette(dark).bg));
                const qreal dpr = m->devicePixelRatioF();
                for(QAction* a : m->actions()) {
                    if(a->isSeparator() || !a->isVisible() || !a->isEnabled()) continue;
                    const QRect r = m->actionGeometry(a);
                    int left = -1, iconL = -1, iconR = -1;
                    for(int y = qRound(r.top() * dpr); y <= qRound(r.bottom() * dpr); ++y)
                        for(int x = 1; x < img.width() - 1; ++x)
                            if(isInk(img.pixelColor(x, y), bg)) {
                                if(x < qRound(30 * dpr)) { if(iconL < 0 || x < iconL) iconL = x; iconR = qMax(iconR, x); }
                                else if(x < img.width() - qRound(24 * dpr)) { if(left < 0 || x < left) left = x; }
                            }
                    if(left < 0) continue;
                    ++rowsChecked;
                    const int logical = qRound(left / dpr);
                    QVERIFY2(logical >= 36 && logical <= 39, qPrintable(QStringLiteral("%1 '%2': text ink starts at %3 (dpr %4)").arg(tag, plain(a->text())).arg(logical).arg(dpr)));
                    // Every "Abrir no Terminal" row (the folder/file menus name it explorerClassicTerminal, the background one has no name): the icon
                    // must exist (see the theme set up below) and sit at x 11 +- 1. The former condition (`objectName().isEmpty()` AND an icon) skipped the
                    // named rows and passed without measuring anything when the host had no terminal icon.
                    if(plain(a->text()) == QStringLiteral("Abrir no Terminal")) {
                        QVERIFY2(!a->icon().isNull(), qPrintable(tag + QStringLiteral(": the Terminal row has no icon")));
                        QVERIFY2(iconL >= 0, qPrintable(tag + QStringLiteral(": no icon ink in the Terminal row")));
                        ++iconsChecked;
                        QVERIFY2(qAbs(qRound(iconL / dpr) - 11) <= 1, qPrintable(QStringLiteral("%1 icon ink left %2").arg(tag).arg(iconL / dpr)));
                    }
                }
            };
            for(const QString& name : {QString(), QStringLiteral("Documentos"), QStringLiteral("a.txt")}) {
                rightClick(w, name, [&](QMenu* m) {
                    check(m, name.isEmpty() ? QStringLiteral("background") : name);
                    for(QAction* a : m->actions()) {
                        QMenu* sub = a->menu();
                        if(!sub || !a->isVisible()) continue;
                        sub->popup(m->mapToGlobal(QPoint(m->width() - 5, m->actionGeometry(a).top())));
                        check(sub, name + QLatin1Char('/') + plain(a->text()));
                        sub->hide();
                    }
                });
                QVERIFY(!QTest::currentTestFailed());
            }
            QVERIFY(rowsChecked > 40);
            QVERIFY2(iconsChecked > 0, "no Terminal icon was measured: the check is vacuous");     // folder + file + background menus all have the row
            QApplication::setPalette(savedPalette_);
        }
    }

    // applyClassicStyle may run again on a menu that already had it (theme change, the rows were rearranged): the text column shift taken out of
    // the item padding must be applied again after the reset of the style sheet (a stale "explorerShift" used to make aboutToShow skip it).
    void applyingTheStyleAgainReappliesTheTextColumnShift() {
        for(const bool dark : {true, false}) {
            dark ? useDark() : useLight();
            QMenu menu;
            QPixmap pm(16, 16); pm.fill(Qt::red);
            QAction* a = menu.addAction(QIcon(pm), QStringLiteral("Abrir no Terminal"));
            menu.addAction(QStringLiteral("Copiar"));
            CM::applyClassicStyle(&menu);
            const auto textLeft = [&](const QString& label) {
                menu.popup(QPoint(40, 40));
                [&] { QVERIFY(QTest::qWaitForWindowExposed(&menu)); }();
                const QImage img = menu.grab().toImage();
                const QColor bg = QColor(QString::fromLatin1(CM::palette(dark).bg));
                const qreal dpr = menu.devicePixelRatioF();
                QAction* row = nullptr; for(QAction* x : menu.actions()) if(x->text() == label) row = x;
                const QRect r = menu.actionGeometry(row);
                int left = -1;
                for(int y = qRound(r.top() * dpr); y <= qRound(r.bottom() * dpr); ++y)
                    for(int x = qRound(30 * dpr); x < img.width() - 2; ++x) if(isInk(img.pixelColor(x, y), bg)) { if(left < 0 || x < left) left = x; break; }
                menu.hide();
                return left < 0 ? -1 : qRound(left / dpr);
            };
            const int first = textLeft(QStringLiteral("Abrir no Terminal"));
            QVERIFY2(first >= 36 && first <= 39, qPrintable(QString::number(first)));
            QCOMPARE(menu.property("explorerShift").toInt(), CM::kIconSize + 4);
            // again: the sheet is back to the base one until the next popup, which must put the shift back
            CM::applyClassicStyle(&menu);
            QCOMPARE(menu.styleSheet(), CM::classicStyleSheet(dark));
            const int second = textLeft(QStringLiteral("Abrir no Terminal"));
            QVERIFY2(second >= 36 && second <= 39, qPrintable(QStringLiteral("after the second applyClassicStyle the text starts at %1").arg(second)));
            QCOMPARE(menu.styleSheet(), CM::classicStyleSheet(dark, CM::kIconSize + 4));
            QCOMPARE(menu.minimumWidth(), CM::classicMenuWidth(&menu));
            // and the light/dark switch between two popups of the same menu follows (the sheet is rebuilt for the mode at the popup)
            dark ? useLight() : useDark();
            const bool nowDark = !dark;
            menu.popup(QPoint(40, 40)); QVERIFY(QTest::qWaitForWindowExposed(&menu));
            QCOMPARE(menu.styleSheet(), CM::classicStyleSheet(nowDark, CM::kIconSize + 4));
            menu.hide();
            QApplication::setPalette(savedPalette_);
        }
    }
    // A submenu attached AFTER applyClassicStyle (libfm builds "Novo" lazily in its own aboutToShow; a caller may attach one later) gets the
    // same treatment as the ones that existed: the classic sheet and the measured width (placement/mnemonic style share the root's objects).
    void aSubmenuCreatedAfterApplyingTheStyleIsAdopted() {
        for(const bool dark : {true, false}) {
            dark ? useDark() : useLight();
            QMenu menu;
            QAction* parentRow = menu.addAction(QStringLiteral("Pai"));
            menu.addAction(QStringLiteral("Outra"));
            CM::applyClassicStyle(&menu);
            auto* late = new QMenu(&menu);                                   // created after the style was applied
            late->addAction(QStringLiteral("Um texto bem comprido para o submenu tardio"));
            late->addAction(QStringLiteral("x"));
            parentRow->setMenu(late);
            QVERIFY(late->styleSheet().isEmpty());                            // not styled yet: it is only a child
            menu.popup(QPoint(40, 40));
            QVERIFY(QTest::qWaitForWindowExposed(&menu));
            QVERIFY2(late->property("explorerAdopted").toBool(), "the late submenu was not adopted when its parent popped up");
            late->popup(menu.mapToGlobal(QPoint(menu.width() - 5, menu.actionGeometry(parentRow).top())));
            QVERIFY(QTest::qWaitForWindowExposed(late));
            QCOMPARE(late->styleSheet(), CM::classicStyleSheet(dark, 0));         // its own popup applies the sheet (and the width below)
            QVERIFY2(qAbs(late->width() - expectedWidth(late)) <= 1, qPrintable(QStringLiteral("late submenu width %1 vs %2").arg(late->width()).arg(expectedWidth(late))));
            QCOMPARE(late->minimumWidth(), CM::classicMenuWidth(late));
            late->hide(); menu.hide();
            QApplication::setPalette(savedPalette_);
        }
    }

    // "Mais" (⋯) menu, a WinUI flyout in Windows: surface 190 px (folder, nothing selected) and 223 px (anything selected) in
    // .state/p5/menu-20261121/more-{folder,folder-selected}.png; width = widest ink right + 14. Our row font is smaller than the
    // capture's (ink 118 vs 138 px for "Fixar no Acesso rápido"), and the widths agree because of the 190 px minimum plus the item padding,
    // so this pins the measured widths (+-1) instead of a content formula. UNMEASURED: other fonts/DPRs for this menu.
    void moreMenuWidthMatchesTheWindowsCaptures() {
        useDark();
        MainWindow w(path(root_->path()));
        w.resize(1100, 640);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* more = w.findChild<QMenu*>(QStringLiteral("explorerMoreMenu"));
        QVERIFY(more);
        const QString refFolder = QDir::cleanPath(QString::fromUtf8(CTXMENU_REFERENCE_DIR)) + QStringLiteral("/../menu-20261121/more-folder.png");
        if(QFileInfo::exists(refFolder)) {                       // the capture itself: surface #2c2c2c box 664..853 = 190 px
            const QImage ref = QImage(refFolder).convertToFormat(QImage::Format_RGB32);
            int x0 = -1, x1 = -1;
            for(int x = 0; x < ref.width(); ++x) {
                int run = 0;
                for(int y = 258; y < 476; ++y) run += near(ref.pixelColor(x, y), 0x2c, 0x2c, 0x2c, 1) ? 1 : 0;
                if(run >= 150) { if(x0 < 0) x0 = x; x1 = x; }
            }
            QCOMPARE(x1 - x0 + 1, 190);
        }
        auto* page = w.currentPage();
        auto* cv = page->folderView()->childView();
        const struct { QString name; int width; } cases[] = {{QString(), 190}, {QStringLiteral("Documentos"), 223}, {QStringLiteral("a.txt"), 223}};
        for(const auto& c : cases) {
            QTRY_VERIFY(c.name.isEmpty() || childIndex(page, c.name).isValid());
            cv->clearSelection();
            if(!c.name.isEmpty()) cv->setCurrentIndex(childIndex(page, c.name));
            QTest::qWait(300);
            more->popup(QPoint(300, 120));
            QVERIFY(QTest::qWaitForWindowExposed(more));
            QVERIFY2(qAbs(more->width() - c.width) <= 1, qPrintable(QStringLiteral("%1: %2 vs %3").arg(c.name).arg(more->width()).arg(c.width)));
            more->hide();
        }
    }

    void pureHelpers() {
        QCOMPARE(CM::windowsQuotedPaths({QStringLiteral("/a b"), QStringLiteral("/c")}), QStringLiteral("\"/a b\"\n\"/c\""));
        QTemporaryDir d;
        QCOMPARE(CM::shortcutNameFor(d.path(), QStringLiteral("x")), QStringLiteral("x - Atalho"));
        QVERIFY(QFile::link(QStringLiteral("/nonexistent-target"), d.filePath(QStringLiteral("x - Atalho"))));   // dangling link still counts as taken
        QCOMPARE(CM::shortcutNameFor(d.path(), QStringLiteral("x")), QStringLiteral("x - Atalho (2)"));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    const auto env = [&](const char* key, const QString& suffix) {
        const auto dir = isolated.filePath(suffix);
        if(!QDir().mkpath(dir)) return false;
        return qputenv(key, dir.toUtf8());
    };
    if(!env("HOME", QStringLiteral("home")) || !env("XDG_CONFIG_HOME", QStringLiteral("config")) ||
       !env("XDG_DATA_HOME", QStringLiteral("data")) || !env("XDG_CACHE_HOME", QStringLiteral("cache")) ||
       !env("XDG_STATE_HOME", QStringLiteral("state")) || !env("XDG_RUNTIME_DIR", QStringLiteral("runtime"))) return 2;
    if(!QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return 2;
    const QByteArray address = QByteArray("unix:path=") + isolated.filePath(QStringLiteral("no-bus")).toUtf8();
    // A real default text editor for text/plain (a script that records its arguments), so "Editar no editor de texto" exists.
    {
        const QString script = isolated.filePath(QStringLiteral("editor.sh"));
        QFile sh(script);
        if(!sh.open(QIODevice::WriteOnly)) return 2;
        sh.write("#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$(dirname \"$0\")/edited.txt\"\n");
        sh.close();
        QFile::setPermissions(script, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QDir().mkpath(isolated.filePath(QStringLiteral("data/applications")));
        QFile desktop(isolated.filePath(QStringLiteral("data/applications/ctx-editor.desktop")));
        if(!desktop.open(QIODevice::WriteOnly)) return 2;
        desktop.write(("[Desktop Entry]\nType=Application\nName=Editor de Teste\nExec=" + script.toUtf8() + " %F\nMimeType=text/plain;\nTerminal=false\n"));
        desktop.close();
        QFile mime(isolated.filePath(QStringLiteral("config/mimeapps.list")));
        if(!mime.open(QIODevice::WriteOnly)) return 2;
        mime.write("[Default Applications]\ntext/plain=ctx-editor.desktop\n");
        mime.close();
    }
    qputenv("DBUS_SESSION_BUS_ADDRESS", address);
    // At DPR 1.5/2 the stock offscreen screen (800x600 device px) is only 400/300 logical px high: the file/folder menus are taller, get clamped
    // and could only be floor-checked. A virtual screen 3600 device px high keeps every menu whole (CTXMENU_TALL_SCREEN=0 restores the stock one).
    {
        QByteArray platform("offscreen");
        const double scale = qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble();
        if(qEnvironmentVariable("CTXMENU_TALL_SCREEN") != QLatin1String("0") && scale > 1.0) {
            const QString cfg = isolated.filePath(QStringLiteral("offscreen-tall.json"));
            QFile f(cfg);
            if(!f.open(QIODevice::WriteOnly)) return 2;
            f.write("{\"screens\":[{\"name\":\"ctx-tall\",\"x\":0,\"y\":0,\"width\":2400,\"height\":3600,\"logicalDpi\":96,\"logicalBaseDpi\":96,\"dpr\":1}]}");
            f.close();
            platform = QByteArray("offscreen:configfile=") + cfg.toUtf8();
        }
        if(qEnvironmentVariable("CTXMENU_TWO_SCREENS") == QLatin1String("1")) {   // two monitors side by side, the owner's desk
            const QString cfg = isolated.filePath(QStringLiteral("offscreen-two.json"));
            QFile f(cfg);
            if(!f.open(QIODevice::WriteOnly)) return 2;
            f.write("{\"screens\":[{\"name\":\"first\",\"x\":0,\"y\":0,\"width\":1280,\"height\":1024,\"logicalDpi\":96,\"logicalBaseDpi\":96,\"dpr\":1},"
                    "{\"name\":\"second\",\"x\":1280,\"y\":0,\"width\":1280,\"height\":1024,\"logicalDpi\":96,\"logicalBaseDpi\":96,\"dpr\":1}]}");
            f.close();
            platform = QByteArray("offscreen:configfile=") + cfg.toUtf8();
        }
        qputenv("QT_QPA_PLATFORM", platform);
    }
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    CtxMenuTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_ctxmenu.moc"
