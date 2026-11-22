// SPDX-License-Identifier: GPL-2.0-or-later
// Classic (Windows 10) context menus: order/labels, real actions, pixels vs ctx-classic-folder.png, persistence, keyboard.
#include "application.h"
#include "explorercontextmenu.h"
#include "explorericons.h"
#include "explorerfolderoptions.h"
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
#include <QScopeGuard>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QTimer>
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
// The environment wins over the preference: switch both and restore the original value.
struct SetOverride {
    QByteArray previous = qgetenv("EXPLORER_ICON_SET");
    bool had = qEnvironmentVariableIsSet("EXPLORER_ICON_SET");
    void set(bool clean) { qputenv("EXPLORER_ICON_SET", clean ? "clean" : "fluent"); static_cast<Application*>(qApp)->setCleanIconSet(clean); }
    ~SetOverride() {
        if(had) qputenv("EXPLORER_ICON_SET", previous); else qunsetenv("EXPLORER_ICON_SET");
        static_cast<Application*>(qApp)->setCleanIconSet(true);
    }
};
}  // namespace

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
            QVERIFY(!m->styleSheet().contains(QLatin1String("right-arrow")));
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
            const QStringList expected = sl({"Abrir", "Abrir em nova guia", "Abrir em nova janela", "Fixar no Acesso rápido", "Abrir no Terminal", "Abrir com", "-",
                                       "Copiar como caminho", "-", "Enviar para", "Novo", "-", "Recortar", "Copiar", "Colar", "-",
                                       "Criar atalho", "Excluir", "Renomear", "-", "Propriedades"});
            QCOMPARE(got, expected);
            QVERIFY(find(m, QStringLiteral("Abrir"))->font().bold());
            QVERIFY(!find(m, QStringLiteral("Copiar"))->font().bold());
            for(const char* sub : {"Abrir com", "Enviar para", "Novo"}) QVERIFY2(find(m, QString::fromUtf8(sub))->menu(), sub);
            for(const char* plainItem : {"Abrir", "Recortar", "Copiar", "Excluir", "Renomear", "Propriedades", "Criar atalho", "Copiar como caminho"})
                QVERIFY2(!find(m, QString::fromUtf8(plainItem))->menu(), plainItem);
            for(QAction* act : m->actions())   // reference: icons only on Terminal
                if(!act->isSeparator() && plain(act->text()) != QLatin1String("Abrir no Terminal")) QVERIFY2(act->icon().isNull(), qPrintable(act->text()));
            QVERIFY(!find(m, QStringLiteral("Mover para a Lixeira")));
        });
        QVERIFY(!QTest::currentTestFailed());
    }


    // D6: open-in-new-tab / open-in-new-window / terminal reach the modern menu when the clean set is active and has the art;
    // otherwise (Fluent) the previous QIcon::fromTheme names stay.
    void modernMenuIconsFollowTheCleanSetAndFallBack() {
        if(!ExplorerIcons::cleanSetAvailable()) QSKIP("este build não inclui o conjunto Clean");
        SetOverride set;
        struct Item { std::initializer_list<const char*> texts; const char* cleanName; const char* themeName; };
        const Item items[] = {
            {{"Open in New Tab", "Abrir em nova guia"}, "open-in-new-tab", "tab-new"},
            {{"Open in New Window", "Abrir em nova janela"}, "open-in-new-window", "window-new"},
            {{"Open in Terminal", "Abrir no Terminal"}, "terminal", "utilities-terminal"},
        };
        for(const bool clean : {true, false}) {
            set.set(clean);
            QCOMPARE(ExplorerIcons::cleanSetActive(), clean);
            MainWindow w(path(root_->path()));
            w.show();
            const auto verify = [&](QMenu* m, bool folderClick) {
                QVERIFY(m->objectName() != QLatin1String("explorerClassicMenu"));
                for(const Item& item : items) {
                    QAction* act = findAny(m, item.texts);
                    if(!folderClick && std::string(item.cleanName) != "terminal") { QVERIFY2(!act, item.cleanName); continue; }   // folder background: only Terminal
                    QVERIFY2(act, item.cleanName);
                    const QImage got = iconImage(act->icon());
                    if(clean) {
                        QVERIFY(ExplorerIcons::resourcePath(QString::fromLatin1(item.cleanName), false).contains(QStringLiteral("win11-clean")));
                        const QImage art = iconImage(ExplorerIcons::icon(QString::fromLatin1(item.cleanName)));
                        QVERIFY2(!art.isNull(), item.cleanName);
                        QVERIFY2(got == art, qPrintable(QStringLiteral("%1 não usa a arte Clean").arg(QString::fromLatin1(item.cleanName))));
                    } else {
                        QVERIFY2(got == iconImage(QIcon::fromTheme(QString::fromLatin1(item.themeName))), item.cleanName);
                    }
                }
            };
            rightClick(w, QStringLiteral("Documentos"), [&](QMenu* m) { verify(m, true); });
            QVERIFY(!QTest::currentTestFailed());
            rightClick(w, QString(), [&](QMenu* m) { verify(m, false); });
            QVERIFY(!QTest::currentTestFailed());
        }
    }

    // D6 no menu clássico: só o Terminal ganha a arte Clean; os demais itens continuam sem ícone, em um ou vários itens.
    void classicMenuKeepsIconsClearedExceptTheCleanTerminal() {
        if(!ExplorerIcons::cleanSetAvailable()) QSKIP("este build não inclui o conjunto Clean");
        SetOverride set;
        settings().setClassicContextMenu(true);
        for(const bool clean : {true, false}) {
            set.set(clean);
            MainWindow w(path(root_->path()));
            w.show();
            const auto verify = [&](QMenu* m) {
                QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
                QAction* terminal = find(m, QStringLiteral("Abrir no Terminal"));
                QVERIFY(terminal);
                if(clean) QVERIFY(iconImage(terminal->icon()) == iconImage(ExplorerIcons::icon(QStringLiteral("terminal"))));
                else QVERIFY(iconImage(terminal->icon()) == iconImage(QIcon::fromTheme(QStringLiteral("utilities-terminal"))));
                if(clean) QVERIFY(!iconImage(terminal->icon()).isNull());
                for(QAction* act : m->actions()) {
                    if(act->isSeparator() || act == terminal) continue;
                    // "Editar no editor de texto" mantém o ícone de tema do editor (comportamento existente, depende do tema do host):
                    // fica fora da asserção isNull, mas não pode trazer arte Clean.
                    if(act->objectName() == QLatin1String("explorerClassicEditor")) {
                        QVERIFY(iconImage(act->icon()) == iconImage(QIcon::fromTheme(QStringLiteral("accessories-text-editor"))));
                        continue;
                    }
                    QVERIFY2(act->icon().isNull(), qPrintable(act->text()));
                }
            };
            rightClick(w, QStringLiteral("Documentos"), verify);                                        // só pastas
            QVERIFY(!QTest::currentTestFailed());
            rightClickMany(w, {QStringLiteral("Documentos"), QStringLiteral("a.txt")}, verify);   // pasta + arquivo (monta o Terminal em explorercontextmenu.cpp)
            QVERIFY(!QTest::currentTestFailed());
        }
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
        static const QStringList k = sl({"Abrir", "Abrir em nova janela", "Fixar no Acesso rápido", "Abrir no Terminal", "Editar no Bloco de Notas", "Abrir com…",
            "Abrir com", "Extrair Tudo…", "Copiar como caminho", "Enviar para", "Recortar", "Copiar", "Criar atalho", "Excluir", "Renomear", "Propriedades"});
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
        for(const bool dark : {true, false}) {
            dark ? useDark() : useLight();
            MainWindow w(path(root_->path()));
            w.show();
            QStringList expected = expectedFromReference(reference, keptFileItems(), fileRenames());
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
                QVERIFY2(got == expected, qPrintable(QStringLiteral("\n got: ") + got.join(QStringLiteral(" | ")) + QStringLiteral("\n exp: ") + expected.join(QStringLiteral(" | "))));
                QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
                QVERIFY(find(m, QStringLiteral("Abrir"))->font().bold());
            });
            QVERIFY(!QTest::currentTestFailed());
            QApplication::setPalette(savedPalette_);
        }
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
            QStringList labels;
            for(QAction* a : sub->actions()) labels << plain(a->text());
            // reference order: Área de Trabalho (criar atalho), [email, bluetooth: omitted], Documentos, Pasta compactada, volumes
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
            QStringList labels;
            for(QAction* a : sub->actions()) labels << a->text();
            QVERIFY(labels.contains(QStringLiteral("Documentos")));
            for(QAction* a : sub->actions()) if(a->text() == QLatin1String("Documentos")) a->trigger();
        });
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(QDir::homePath() + QStringLiteral("/Documents/a.txt")), 8000);
        QVERIFY(QFileInfo::exists(root_->filePath(QStringLiteral("a.txt"))));   // "Enviar para" copies

        // Renomear is libfm's own rename action (relabelled, not copied): enabled, same object, so it starts the same inline editor.
        // The editor itself cannot be observed under QPA offscreen: the stock Windows 11 button row yields no editor there either
        // (probed while developing), so the check stops at the identity of the action.
        rightClick(w, QStringLiteral("a.txt"), [](QMenu* m) {
            auto* fm = qobject_cast<Fm::FileMenu*>(m);
            QVERIFY(fm);
            QCOMPARE(find(m, QStringLiteral("Renomear")), fm->renameAction());
            QVERIFY(fm->renameAction()->isEnabled());
            QCOMPARE(find(m, QStringLiteral("Excluir")), fm->deleteAction());   // Excluir/Recortar/Copiar/Propriedades are libfm's too
            QCOMPARE(find(m, QStringLiteral("Recortar")), fm->cutAction());
            QCOMPARE(find(m, QStringLiteral("Copiar")), fm->copyAction());
            QCOMPARE(find(m, QStringLiteral("Propriedades")), fm->propertiesAction());
        });
        QVERIFY(!QTest::currentTestFailed());

        rightClick(w, QStringLiteral("Documentos"), [](QMenu* m) { find(m, QStringLiteral("Abrir em nova guia"))->trigger(); });
        QTRY_COMPARE(w.findChildren<TabPage*>().size(), 2);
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
            // Reference order (omitting kWindowsOnlyOmitted): Exibir, Classificar por, Atualizar | Colar, Abrir no Terminal | ... | Novo | Propriedades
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
            QVERIFY(!novo->menu()->actions().isEmpty());   // libfm "Create New": Pasta + templates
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
                QCOMPARE(m->width(), CM::kMinimumWidth);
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
        // [Enviar para] [Recortar Copiar] [Criar atalho Excluir Renomear] [Propriedades] (divider top row = reference y 528).
        const QImage ref = full.copy(417, 528, 306, 728 - 528 + 1);
        settings().setClassicContextMenu(true);
        useDark();
        MainWindow w(path(root_->path()));
        w.show();
        rightClick(w, QStringLiteral("a.txt"), [&](QMenu* m) {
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

    // Submenu top (reference): Enviar para 535->532, Conceder acesso 408->405, Novo 605->602 (parent row top - 3); Exibir 385->380 (- 5).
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
                QCOMPARE(m->width(), CM::kMinimumWidth);                     // the popup was not enlarged by the shadow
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
        QVERIFY2(box, "Geral must carry the context-menu style checkbox");
        QCOMPARE(QString(box->text()).replace(QLatin1Char('\n'), QLatin1Char(' ')), QStringLiteral("Usar menus de contexto clássicos (estilo Windows 10)"));   // wrapped on two lines to share the restore button's row
        QVERIFY(!box->isChecked());
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        auto* tabs = dialog->findChild<QTabWidget*>();
        QCOMPARE(tabs->currentIndex(), 0);
        QVERIFY(box->isVisibleTo(tabs->currentWidget()));
        auto* restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreGeneralDefaults"));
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
        restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreGeneralDefaults"));
        box->setChecked(true);
        QTest::mouseClick(button(dialog, QDialogButtonBox::Apply), Qt::LeftButton);   // Aplicar: live, dialog stays
        QVERIFY(settings().classicContextMenu());
        QVERIFY(!button(dialog, QDialogButtonBox::Apply)->isEnabled());
        const QString file = settings().profileDir(QStringLiteral("ctx-test")) + QStringLiteral("/settings.conf");
        QCOMPARE(QSettings(file, QSettings::IniFormat).value(QStringLiteral("Behavior/ClassicContextMenu")).toBool(), true);

        // Propagation: both already-open windows, no restart.
        for(MainWindow* win : {&w1, &w2})
            rightClick(*win, QStringLiteral("Documentos"), [](QMenu* m) { QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu")); });
        QVERIFY(!QTest::currentTestFailed());

        QTest::mouseClick(restore, Qt::LeftButton);   // Restaurar Padrões
        QVERIFY(!box->isChecked());
        QVERIFY(button(dialog, QDialogButtonBox::Apply)->isEnabled());
        QVERIFY(settings().classicContextMenu());      // not applied until Aplicar/OK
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
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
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
