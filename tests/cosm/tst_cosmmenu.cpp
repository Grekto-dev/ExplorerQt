// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The background menu of a folder and of the Recycle Bin: libfm builds it with English labels ("Empty Trash", "Create &New", "Sorting", ...); the app
// relabels what it identifies by pointer (the entries libfm exposes) or by the exact libfm label (the items of the sort submenu), with the
// Windows wording of the language: pt-BR "Esvaziar Lixeira", en-US "Empty Recycle Bin", in the Windows 11 and in the classic layout alike.
#include "application.h"
#include "explorerfileprompts.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/proxyfoldermodel.h>

#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <QtTest>
#include <gio/gio.h>
#include <functional>

using namespace PCManFM;

namespace {
bool g_privateSession = false;

void rightClickBackground(MainWindow& w, const std::function<void(QMenu*)>& inspect) {
    auto* fv = w.currentPage()->folderView();
    auto* cv = fv->childView();
    cv->clearSelection();
    const QPoint vp(cv->viewport()->width() - 6, cv->viewport()->height() - 6);
    bool got = false;
    QTimer poll; poll.setInterval(10);
    QObject::connect(&poll, &QTimer::timeout, [&] {
        auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if(!m || !m->isVisible()) return;
        poll.stop(); got = true;
        inspect(m);
        if(m->isVisible()) m->close();
    });
    QTimer guard; guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, [&] { if(auto* m = QApplication::activePopupWidget()) m->close(); });
    guard.start(8000);
    poll.start();
    const QPoint pos = cv->viewport()->mapTo(fv, vp);
    QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, fv->mapToGlobal(pos));
    QApplication::sendEvent(fv, &ev);
    QVERIFY2(got, "no popup menu appeared on right click");
}
QString plain(QString s) { return s.remove(QLatin1Char('&')); }
void collect(QMenu* m, QStringList& out) {
    for(QAction* a : m->actions()) {
        if(a->isSeparator()) continue;
        out << plain(a->text());
        if(a->menu()) collect(a->menu(), out);
    }
}
// Every label libfm gives the background menu of a folder (Fm::FolderMenu, upstream sources).
const QStringList& libfmEnglish() {
    static const QStringList l = [] {
        QStringList out;
        for(const char* t : {"Empty Trash", "Create &New", "&Paste", "Select &All", "Sorting", "Show Hidden", "Folder Pr&operties", "By File Name",
                             "By Modification Time", "By Creation Time", "By Deletion Time", "By File Size", "By File Type", "By File Owner", "By File Group",
                             "Ascending", "Descending", "Folder First", "Hidden Last", "Case Sensitive"})
            out << QString::fromLatin1(t);
        return out;
    }();
    return l;
}
struct Wording { QString create, paste, selectAll, sort, showHidden, properties, empty; QStringList sortItems; };
}  // namespace

class TstCosmMenu : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    QTranslator* translator_ = nullptr;
    QLocale before_;
    bool trashed_ = false;       // did the private session accept the file for its Recycle Bin (initTestCase)? the Recycle Bin rows below need it
    QString trashError_;

    void useLanguage(bool english) {
        if(translator_) { QCoreApplication::removeTranslator(translator_); delete translator_; translator_ = nullptr; }
        QLocale::setDefault(english ? QLocale(QLocale::English, QLocale::UnitedStates) : QLocale::c());
        if(!english) return;
        translator_ = new QTranslator(this);
        QVERIFY2(translator_->load(QStringLiteral("pcmanfm-qt_en"), QStringLiteral(EXPLORER_QM_DIR)), "en .qm not built");
        QCoreApplication::installTranslator(translator_);
    }
private Q_SLOTS:
    void initTestCase() {
        before_ = QLocale();
        QVERIFY(dir_.isValid());
        QFile f(dir_.filePath(QStringLiteral("a.txt")));
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        if(g_privateSession) {
            GFile* g = g_file_new_for_path(QFile::encodeName(dir_.filePath(QStringLiteral("a.txt"))).constData());
            GError* error = nullptr;
            trashed_ = g_file_trash(g, nullptr, &error);
            if(!trashed_) trashError_ = QString::fromUtf8(error ? error->message : "no reason given");
            if(error) g_error_free(error);
            g_object_unref(g);
        }
    }
    void cleanupTestCase() { if(translator_) QCoreApplication::removeTranslator(translator_); QLocale::setDefault(before_); }

    void backgroundMenuHasTheWindowsWordingAndNoLibfmEnglish_data() {
        QTest::addColumn<bool>("english");
        QTest::addColumn<bool>("classic");
        QTest::addColumn<bool>("trash");
        for(const bool english : {false, true})
            for(const bool classic : {false, true})
                for(const bool trash : {false, true})
                    QTest::newRow(qPrintable(QStringLiteral("%1 %2 %3").arg(QLatin1String(english ? "en_US" : "pt_BR"), QLatin1String(classic ? "classic" : "win11"),
                                                                           QLatin1String(trash ? "lixeira" : "folder"))))
                        << english << classic << trash;
    }
    void backgroundMenuHasTheWindowsWordingAndNoLibfmEnglish() {
        QFETCH(bool, english);
        QFETCH(bool, classic);
        QFETCH(bool, trash);
        if(trash && !g_privateSession) QSKIP("not an isolated session (private HOME / XDG_DATA_HOME / dbus): the real Recycle Bin is not touched");
        useLanguage(english);
        static_cast<Application*>(qApp)->settings().setClassicContextMenu(classic);
        const Wording w = english
            ? Wording{QStringLiteral("New"), QStringLiteral("Paste"), QStringLiteral("Select all"), QStringLiteral("Sort by"), QStringLiteral("Show hidden files and folders"),
                      QStringLiteral("Properties"), QStringLiteral("Empty Recycle Bin"),
                      {QStringLiteral("Name"), QStringLiteral("Date modified"), QStringLiteral("Date created"), QStringLiteral("Date deleted"), QStringLiteral("Size"), QStringLiteral("Type"),
                       QStringLiteral("Owner"), QStringLiteral("Group"), QStringLiteral("Ascending"), QStringLiteral("Descending"), QStringLiteral("Folders first"),
                       QStringLiteral("Hidden last"), QStringLiteral("Case-sensitive")}}
            : Wording{QStringLiteral("Novo"), QStringLiteral("Colar"), QStringLiteral("Selecionar tudo"), QStringLiteral("Classificar por"), QStringLiteral("Mostrar arquivos ocultos"),
                      QStringLiteral("Propriedades"), QStringLiteral("Esvaziar Lixeira"),
                      {QStringLiteral("Nome"), QStringLiteral("Data de modificação"), QStringLiteral("Data de criação"), QStringLiteral("Data de exclusão"), QStringLiteral("Tamanho"),
                       QStringLiteral("Tipo"), QStringLiteral("Proprietário"), QStringLiteral("Grupo"), QStringLiteral("Crescente"), QStringLiteral("Decrescente"),
                       QStringLiteral("Pastas primeiro"), QStringLiteral("Ocultos por último"), QStringLiteral("Diferenciar maiúsculas e minúsculas")}};
        MainWindow win(trash ? Fm::FilePath::fromUri("trash:///") : Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData()));
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        if(trash) {
            QVERIFY2(trashed_, qPrintable(QStringLiteral("the session could not trash the test file in initTestCase: %1").arg(trashError_)));
            QTRY_VERIFY2_WITH_TIMEOUT(win.currentPage()->folderView()->model()->rowCount() >= 1, "the Lixeira listed no item within 8 s although the file was trashed (gvfsd-trash slow or unreachable)", 8000);
        }
        else QTRY_VERIFY(win.currentPage()->folderView()->folderInfo());
        QStringList all, problems;
        bool inspected = false;
        rightClickBackground(win, [&](QMenu* m) {
            auto* fm = qobject_cast<Fm::FolderMenu*>(m);
            if(!fm) return;
            inspected = true;
            collect(m, all);
            const auto expect = [&](const char* what, QAction* a, const QString& text) {
                if(!a) { if(!trash || QByteArray(what) != "create") problems << QStringLiteral("%1: no action").arg(QLatin1String(what)); return; }
                if(plain(a->text()) != text) problems << QStringLiteral("%1: '%2' instead of '%3'").arg(QLatin1String(what), plain(a->text()), text);
            };
            expect("selectAll", fm->selectAllAction(), w.selectAll);
            expect("sort", fm->sortAction(), w.sort);
            expect("showHidden", fm->showHiddenAction(), w.showHidden);
            expect("properties", fm->propertiesAction(), w.properties);
            if(!trash) { expect("create", fm->createAction(), w.create); expect("paste", fm->pasteAction(), w.paste); }
            if(trash) {
                QAction* empty = nullptr;
                for(QAction* a : fm->actions()) if(a->property("explorerEmptyIntercepted").toBool()) empty = a;
                if(!empty) problems << QStringLiteral("the Lixeira menu has no Esvaziar entry"); else expect("empty", empty, w.empty);
            }
            QStringList sortTexts;
            if(fm->sortAction() && fm->sortAction()->menu()) for(QAction* a : fm->sortAction()->menu()->actions()) if(!a->isSeparator()) sortTexts << plain(a->text());
            for(const QString& item : sortTexts) if(!w.sortItems.contains(item)) problems << QStringLiteral("sort item '%1' is not in the Windows wording").arg(item);
            if(sortTexts.size() < 10) problems << QStringLiteral("the sort submenu has only %1 items").arg(sortTexts.size());
        });
        QVERIFY2(inspected, "the popup is not a Fm::FolderMenu");
        for(const QString& libfm : libfmEnglish()) {
            const QString text = plain(libfm);
            const QStringList windowsWords = QStringList{w.create, w.paste, w.selectAll, w.sort, w.showHidden, w.properties, w.empty} + w.sortItems;   // "Paste" is the same word
            if(all.contains(text) && !windowsWords.contains(text)) problems << QStringLiteral("libfm label left as is: '%1'").arg(text);
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; ")) + QStringLiteral("  |  menu: ") + all.join(QStringLiteral(" | "))));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    const QByteArray origHome = qgetenv("HOME"), origData = qgetenv("XDG_DATA_HOME");
    g_privateSession = !origHome.isEmpty() && !origData.isEmpty() && !origData.startsWith(QByteArray(origHome + QByteArray("/.local"))) && qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    if(!g_privateSession) qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("cosm-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    TstCosmMenu t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_cosmmenu.moc"
